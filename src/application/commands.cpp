#include "session.hpp"
#include "effort.hpp"

#include <QLoggingCategory>
#include <string_view>

namespace roadmap::detail {
namespace {

Q_LOGGING_CATEGORY(commandLog, "roadmap.project")

// Diagnostics and submitted values may contain private user text. Log only
// identifiers chosen by the application and stable validation codes.
Error rejected(const char *operation, Error error) {
    qCWarning(commandLog, "operation=%s result=rejected reason=%s", operation, error.reason.c_str());
    return error;
}

// Derived progress, inherited waits and paths can propagate to an entire connected
// branch. Bound the refresh to connected tasks, keeping the operation's targets first.
Change affected(const Project &model, ChangeKind kind, QStringList targets) {
    const auto *task = model.node(targets.first());
    QSet<QString> seen(targets.cbegin(), targets.cend());
    const auto add = [&](const QString &id) {
        if (id.isEmpty() || seen.contains(id)) return;
        seen.insert(id);
        targets.append(id);
    };
    for (int i = 0; i < targets.size(); ++i) {
        const QString key = targets.at(i);
        add(model.node(key)->parentId);
        for (const auto &child : model.childIds(key)) add(child);
        for (const auto &next : model.successors(key)) add(next);
        for (const auto &before : model.predecessors(key)) add(before);
    }
    const bool hierarchy = kind == ChangeKind::TaskCreated || kind == ChangeKind::BranchMoved;
    return {kind, {{task->planId.toStdString()}}, ids(targets), hierarchy, true};
}

Result<void> dependencyError(const Project::DependencyRejection &rejected, const Dependency &edge) {
    if (!rejected) return {};
    const std::string reason = rejected.reason;
    const auto code = reason == "invalid_endpoint" ? ErrorCode::NotFound :
                      reason == "missing_endpoint" ? ErrorCode::InvalidArgument : ErrorCode::RuleViolation;
    return {{code, reason, "dependency", rejected.message.toStdString(), {edge.from, edge.to}, {}, ids(rejected.path)}};
}

QString statusKey(Status s) {
    switch (s) {
    case Status::Todo: return QStringLiteral("todo");
    case Status::Doing: return QStringLiteral("doing");
    case Status::Done: return QStringLiteral("done");
    }
    return {};
}

bool validDay(const std::optional<Date> &day) {
    return !day || (day->year > 0 && day->year <= 9999 && qt(*day).isValid());
}

Error validateFields(const EditTask &fields) {
    if (qt(fields.title).trimmed().isEmpty())
        return {ErrorCode::InvalidArgument, "empty_title", "title", "名称不能为空。"};
    for (const auto &value : {std::make_pair("title", &fields.title), {"owner", &fields.owner}, {"notes", &fields.notes}})
        if (qt(*value.second).toStdString() != *value.second)
            return {ErrorCode::InvalidArgument, "invalid_utf8", value.first, "文本编码无效。"};
    for (const auto &value : {std::make_pair("originalDue", fields.originalDue), {"startDate", fields.startDate},
                              {"endDate", fields.endDate}, {"followUp", fields.followUp}})
        if (!validDay(value.second))
            return {ErrorCode::InvalidArgument, "invalid_date", value.first, "日期无效。"};
    if (fields.startDate && fields.endDate && qt(fields.startDate) > qt(fields.endDate))
        return {ErrorCode::InvalidArgument, "invalid_date_range", "startDate", "起始日期不能晚于终止日期。"};
    if (fields.status && statusKey(*fields.status).isEmpty())
        return {ErrorCode::InvalidArgument, "invalid_status", "status", "请选择有效的任务状态。"};
    return {};
}

Project::Edit editFields(const EditTask &request, bool confirmed = false) {
    return {qt(request.title), qt(request.owner), qt(request.notes), qt(request.originalDue), qt(request.startDate),
            qt(request.endDate), qt(request.followUp), request.milestone,
            request.status ? statusKey(*request.status) : QString{}, confirmed};
}

int taskDepth(const Project &project, const QString &id) {
    int depth = 0;
    for (auto task = project.node(id); task; task = project.node(task->parentId)) ++depth;
    return depth;
}

// Count active levels below a plan or task without recursion, even for imported deep plans.
int descendantLevels(const Project &project, const QString &root) {
    QVector<QString> level{root};
    int depth = 0;
    while (!level.isEmpty()) {
        QVector<QString> next;
        for (const auto &id : level) next += project.childIds(id);
        if (!next.isEmpty()) ++depth;
        level.swap(next);
    }
    return depth;
}

}  // namespace

Result<void> ProjectSession::setMaxTaskDepth(std::optional<int> limit) {
    if (limit && *limit < 1)
        return {{ErrorCode::InvalidArgument, "invalid_depth", "maxTaskDepth", "最大任务层级必须为正整数。"}};
    depthLimit_ = limit;
    return {};
}

int ProjectSession::deepestTaskDepth() const {
    int deepest = 0;
    for (const auto &plan : model_.plans())
        deepest = qMax(deepest, descendantLevels(model_, plan.first));
    return deepest;
}

Error ProjectSession::checkDepth(const TaskId &parent, std::optional<TaskId> moving) const {
    if (!depthLimit_) return {};
    const int root = taskDepth(model_, qt(parent)) + 1;
    // Moving upwards reduces the depth of every descendant, including over-limit ones.
    if (moving && root < taskDepth(model_, qt(*moving))) return {};
    const int projected = root + (moving ? descendantLevels(model_, qt(*moving)) : 0);
    if (projected <= *depthLimit_) return {};
    Error error{ErrorCode::RuleViolation, "task_depth_limit", "parent",
                QStringLiteral("最大任务层级为 %1，预计最深为第 %2 层。").arg(*depthLimit_).arg(projected).toStdString(),
                {parent}};
    if (moving) error.tasks.push_back(*moving);
    error.depth = Error::DepthViolation{*depthLimit_, projected};
    return error;
}

Result<std::optional<Impact>> ProjectSession::splitImpact(const TaskId &parent, std::optional<TaskId> moving) const {
    const auto *item = model_.node(qt(parent));
    if (!item || item->archived) return {{}, missing(parent)};
    if (moving) {
        const auto *source = model_.node(qt(*moving));
        if (!source || source->archived) return {{}, missing(*moving)};
        const auto problem = model_.checkBranchMove(qt(*moving), qt(parent));
        if (problem) return {{}, {ErrorCode::RuleViolation, problem.reason, "parent", problem.message.toStdString(),
                                  {*moving, parent}, {}, ids(problem.path)}};
    }
    if (auto error = checkDepth(parent, moving); error.depth) return {{}, error};
    return {confirmations_.split(model_, parent, moving)};
}

Result<TaskId> ProjectSession::createTask(const CreateTask &request) {
    const auto plan = qt(request.plan);
    if (!model_.hasScope(plan)) return {{}, rejected("node.create", missing(request.plan))};
    const auto parentId = request.parent ? qt(*request.parent) : QString{};
    const auto *parent = model_.node(parentId);
    if (request.parent && (!parent || parent->archived))
        return {{}, rejected("node.create", {ErrorCode::NotFound, "invalid_parent", "parent",
                                              "父任务不存在。", {*request.parent}, {request.plan}})};
    if (parent && parent->planId != plan)
        return {{}, rejected("node.create", {ErrorCode::RuleViolation, "cross_plan", "parent",
                                              "父任务属于其他计划。", {*request.parent}, {request.plan}})};
    if (request.parent) {
        if (auto error = checkDepth(*request.parent); error.depth) return {{}, rejected("node.create", error)};
    }
    EditTask fields{{}, request.title,
                    request.owner.value_or(parent ? parent->owner.toStdString() : std::string{}),
                    request.notes, request.originalDue, request.startDate,
                    request.endDate.value_or(parent ? optionalDate(parent->endDate) : std::nullopt),
                    request.followUp, request.milestone};
    if (auto error = validateFields(fields); error.code != ErrorCode::Ok) {
        error.plans = {request.plan};
        if (request.parent) error.tasks = {*request.parent};
        return {{}, rejected("node.create", std::move(error))};
    }
    const auto canvas = parent ? parentId : plan;
    auto location = placement(canvas, request.position);
    if (!location) return {{}, rejected("node.create", location.error)};
    if (request.parent) {
        auto split = confirmations_.split(model_, *request.parent, {});
        if (split && split->token != request.confirmation) return {{}, Confirmations::required(*split)};
    }
    const auto defaults = editFields(fields);
    QString diagnostic;
    Project::Reversal reversal;
    const auto id = model_.createNode(defaults, plan, parentId, reversal, &diagnostic);
    if (id.isEmpty()) return {{}, {ErrorCode::RuleViolation, "invalid_relations", "parent", diagnostic.toStdString()}};
    document_.layout.place(id, location.value);
    commit(affected(model_, ChangeKind::TaskCreated, {id}), std::move(reversal));
    return {{id.toStdString()}};
}

Result<void> ProjectSession::setStatus(const TaskId &id, Status desired, const std::string &confirmation) {
    const auto *task = model_.node(qt(id));
    if (!task || task->archived) return {rejected("task.status.change", missing(id))};
    return submitEdit({id, task->title.toStdString(), task->owner.toStdString(), task->notes.toStdString(),
                       optionalDate(task->originalDue), optionalDate(task->startDate), optionalDate(task->endDate),
                       optionalDate(task->followUp), task->milestone, desired, confirmation}, "status");
}

Result<void> ProjectSession::editTask(const EditTask &request) {
    return submitEdit(request, "edit");
}

Result<void> ProjectSession::submitEdit(const EditTask &request, const char *operation) {
    const auto logKey = std::string_view(operation) == "status" ? "task.status.change" : "node.edit";
    const auto &id = request.id;
    const auto key = qt(id);
    const auto *item = model_.node(key);
    if (!item || item->archived) return {rejected(logKey, missing(id))};
    if (auto error = validateFields(request); error.code != ErrorCode::Ok) {
        error.tasks = {id};
        return {rejected(logKey, std::move(error))};
    }
    if (request.status && !model_.analysisOf(key).leaf)
        return {rejected(logKey, {ErrorCode::RuleViolation, "derived_status", "status", "父任务状态由子任务汇总。", {id}})};
    const auto impact = request.status == Status::Done ? confirmations_.completion(model_, id, operation) : std::nullopt;
    if (impact && impact->token != request.confirmation) return {rejected(logKey, Confirmations::required(*impact))};
    Project::Reversal reversal;
    QString error;
    if (!model_.editNode(key, editFields(request, impact.has_value()), reversal, &error))
        return {{ErrorCode::RuleViolation, "invalid_edit", "task", error.toStdString(), {id}}};
    if (reversal.apply) commit(affected(model_, ChangeKind::TaskEdited, {key}), std::move(reversal));
    return {};
}

Result<void> ProjectSession::setMilestone(const TaskId &id, bool marked) {
    const auto key = qt(id);
    const auto *item = model_.node(key);
    if (!item || item->archived) return {rejected("node.edit", missing(id))};
    if (item->milestone == marked) return {};
    QString error;
    Project::Reversal reversal;
    if (!model_.setMilestone(key, marked, reversal, &error))
        return {{ErrorCode::RuleViolation, "invalid_edit", "milestone", error.toStdString(), {id}}};
    commit(affected(model_, ChangeKind::TaskEdited, {key}), std::move(reversal));
    return {};
}

Result<void> ProjectSession::checkDependency(const Dependency &edge) const {
    return dependencyError(model_.checkDependency(qt(edge.from), qt(edge.to)), edge);
}

Result<void> ProjectSession::addDependency(const Dependency &edge) {
    const auto from = qt(edge.from);
    const auto to = qt(edge.to);
    Project::Reversal reversal;
    if (!model_.addEdge(from, to, reversal, nullptr)) return checkDependency(edge);
    commit(affected(model_, ChangeKind::DependencyAdded, {from, to}), std::move(reversal));
    return {};
}

Result<void> ProjectSession::removeDependency(const Dependency &edge) {
    const auto from = qt(edge.from);
    const auto to = qt(edge.to);
    QString error;
    Project::Reversal reversal;
    if (!model_.removeEdge(from, to, reversal, &error))
        return {{ErrorCode::NotFound, "dependency_not_found", "dependency", error.toStdString(), {edge.from, edge.to}}};
    commit(affected(model_, ChangeKind::DependencyRemoved, {from, to}), std::move(reversal));
    return {};
}

Result<void> ProjectSession::moveBranch(const MoveBranch &request) {
    const auto key = qt(request.id);
    const auto *item = model_.node(key);
    if (!item || item->archived) return {rejected("branch.move", missing(request.id))};
    const auto plan = qt(request.plan);
    if (!model_.hasScope(plan)) return {rejected("branch.move", missing(request.plan))};
    if (item->planId != plan)
        return {rejected("branch.move", {ErrorCode::RuleViolation, "cross_plan", "plan",
                                          "不能跨计划移动任务。", {request.id}, {request.plan}})};
    const auto target = request.parent ? qt(*request.parent) : plan;
    if (request.parent && !model_.node(target))
        return {rejected("branch.move", {ErrorCode::NotFound, "invalid_parent", "parent", "父任务不存在。", {*request.parent}})};
    const auto conflict = model_.checkBranchMove(key, target);
    if (conflict) {
        Error error{ErrorCode::RuleViolation, conflict.reason, "parent", conflict.message.toStdString(),
                    {request.id}, {request.plan}, ids(conflict.path)};
        if (request.parent) error.tasks.push_back(*request.parent);
        return {rejected("branch.move", std::move(error))};
    }
    if (request.parent) {
        if (auto error = checkDepth(*request.parent, request.id); error.depth) return {rejected("branch.move", error)};
    }
    auto location = placement(target, request.position);
    if (!location) return {rejected("branch.move", location.error)};
    if (request.parent) {
        auto split = confirmations_.split(model_, *request.parent, request.id);
        if (split && split->token != request.confirmation) return {Confirmations::required(*split)};
    }
    QStringList roots{key};
    if (!item->parentId.isEmpty()) roots.append(item->parentId);
    Project::Reversal reversal;
    auto result = applyMove(request, target, location.value, reversal);
    if (!result) return result;
    auto change = affected(model_, ChangeKind::BranchMoved, roots);
    if (request.listMove) change.replayId = request.listMove->replayId;
    commit(std::move(change), std::move(reversal), request.listMove);
    return {};
}

Result<void> ProjectSession::recordFollowUp(const RecordFollowUp &request) {
    const auto key = qt(request.id);
    const auto *item = model_.node(key);
    if (!item || item->archived) return {rejected("follow_up.record", missing(request.id))};
    const auto invalid = [&](const char *reason, const char *field, const char *message) -> Result<void> {
        return {rejected("follow_up.record", {ErrorCode::InvalidArgument, reason, field, message, {request.id}})};
    };
    const auto text = qt(request.text);
    if (text.toStdString() != request.text) return invalid("invalid_utf8", "text", "文本编码无效。");
    if (text.trimmed().isEmpty()) return invalid("empty_result", "text", "请填写本次跟进结果。");
    if (!request.clearNext && !request.next)
        return invalid("missing_next_date", "next", "请填写下次跟进日，或选择暂不安排。");
    if (request.next && (request.clearNext || !validDay(request.next)))
        return invalid("invalid_next_date", "next", "下次跟进安排无效。");
    if (request.effort) {
        if (!validDay(request.effort->date))
            return invalid("missing_effort_date", "effort.date", "填写投入天数时需要实际发生日。");
        const auto days = request.effort->days;
        if (!validEffortDays(days))
            return invalid("invalid_effort_increment", "effort.days", "投入以 0.5 天为最小单位。");
    }
    const auto effort = request.effort.value_or(Effort{});
    const PlanId plan{item->planId.toStdString()};
    QString diagnostic;
    if (!model_.recordFollowUp(key, text, qt(request.next), request.clearNext, qt(effort.date), effort.days, &diagnostic))
        return {{ErrorCode::RuleViolation, "invalid_follow_up", "text", diagnostic.toStdString(), {request.id}}};
    publish({ChangeKind::FollowUpRecorded, {plan}, {request.id}, false, request.effort.has_value()});
    return {};
}

}  // namespace roadmap::detail
