#include "session.hpp"

#include <QLoggingCategory>
#include <cmath>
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
        for (const auto &child : model.canvasIds(key)) add(child);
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

}  // namespace

// Temporary placement and navigation hooks, removed on integrating the workspace.
Result<QPointF> ProjectSession::placement(const QString &, const std::optional<Point> &requested) const {
    return {requested ? QPointF(requested->x, requested->y) : QPointF{}};
}
Result<void> ProjectSession::applyMove(const MoveBranch &request, const QString &target, const QPointF &point) {
    QString error;
    if (!model_.moveBranch(qt(request.id), target, point, &error))
        return {{ErrorCode::RuleViolation, "invalid_relations", "parent", error.toStdString(), {request.id}}};
    return {};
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
    const auto id = model_.createNode(defaults.title, request.milestone ? "milestone" : "task",
                                      plan, parentId, canvas, location.value, &diagnostic, &defaults);
    if (id.isEmpty()) return {{}, {ErrorCode::RuleViolation, "invalid_relations", "parent", diagnostic.toStdString()}};
    publish(affected(model_, ChangeKind::TaskCreated, {id}));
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
    const auto before = item->history.size();
    QString error;
    if (!model_.editNode(key, editFields(request, impact.has_value()), &error))
        return {{ErrorCode::RuleViolation, "invalid_edit", "task", error.toStdString(), {id}}};
    if (before != model_.node(key)->history.size()) publish(affected(model_, ChangeKind::TaskEdited, {key}));
    return {};
}

Result<void> ProjectSession::setMilestone(const TaskId &id, bool marked) {
    const auto key = qt(id);
    const auto *item = model_.node(key);
    if (!item || item->archived) return {rejected("node.edit", missing(id))};
    if (item->milestone == marked) return {};
    QString error;
    if (!model_.setMilestone(key, marked, &error))
        return {{ErrorCode::RuleViolation, "invalid_edit", "milestone", error.toStdString(), {id}}};
    publish(affected(model_, ChangeKind::TaskEdited, {key}));
    return {};
}

Result<void> ProjectSession::checkDependency(const Dependency &edge) const {
    return dependencyError(model_.checkDependency(qt(edge.from), qt(edge.to)), edge);
}

Result<void> ProjectSession::addDependency(const Dependency &edge) {
    const auto from = qt(edge.from);
    const auto to = qt(edge.to);
    if (!model_.addEdge(from, to, nullptr)) return checkDependency(edge);
    publish(affected(model_, ChangeKind::DependencyAdded, {from, to}));
    return {};
}

Result<void> ProjectSession::removeDependency(const Dependency &edge) {
    const auto from = qt(edge.from);
    const auto to = qt(edge.to);
    QString error;
    if (!model_.removeEdge(from, to, &error))
        return {{ErrorCode::NotFound, "dependency_not_found", "dependency", error.toStdString(), {edge.from, edge.to}}};
    publish(affected(model_, ChangeKind::DependencyRemoved, {from, to}));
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
    auto location = placement(target, request.position);
    if (!location) return {rejected("branch.move", location.error)};
    if (request.parent) {
        auto split = confirmations_.split(model_, *request.parent, request.id);
        if (split && split->token != request.confirmation) return {Confirmations::required(*split)};
    }
    QStringList roots{key};
    if (!item->parentId.isEmpty()) roots.append(item->parentId);
    auto result = applyMove(request, target, location.value);
    if (!result) return result;
    auto change = affected(model_, ChangeKind::BranchMoved, roots);
    if (request.listMove) change.replayId = request.listMove->replayId;
    publish(std::move(change));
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
        if (!std::isfinite(days) || days <= 0 || std::fmod(days, 0.5) != 0)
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
