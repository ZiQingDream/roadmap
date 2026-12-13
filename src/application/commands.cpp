#include "session.hpp"

namespace roadmap::detail {
namespace {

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

Result<TaskId> ProjectSession::createTask(const CreateTask &request) {
    const auto plan = qt(request.plan);
    if (!model_.hasScope(plan)) return {{}, missing(request.plan)};
    auto location = placement(plan, request.position);
    if (!location) return {{}, location.error};
    QString diagnostic;
    const auto id = model_.createNode(qt(request.title), "task", plan, {}, plan, location.value, &diagnostic);
    if (id.isEmpty()) return {{}, {ErrorCode::InvalidArgument, "empty_title", "title", diagnostic.toStdString()}};
    publish(affected(model_, ChangeKind::TaskCreated, {id}));
    return {{id.toStdString()}};
}

Result<void> ProjectSession::setStatus(const TaskId &id, Status desired, const std::string &confirmation) {
    const auto key = qt(id);
    const auto *item = model_.node(key);
    if (!item || item->archived) return {missing(id)};
    const auto state = statusKey(desired);
    if (state.isEmpty())
        return {{ErrorCode::InvalidArgument, "invalid_status", "status", "请选择有效的任务状态。", {id}}};
    const auto analysis = model_.analysisOf(key);
    if (!analysis.leaf)
        return {{ErrorCode::RuleViolation, "derived_status", "status", "父任务状态由子任务汇总。", {id}}};
    if (analysis.status == state) return {};
    const auto impact = desired == Status::Done ? confirmations_.completion(model_, id, "status") : std::nullopt;
    if (impact && impact->token != confirmation) return {Confirmations::required(*impact)};
    Project::Edit edit{item->title, item->owner, item->notes, item->originalDue, item->startDate, item->endDate,
                       item->followUp, item->milestone, state, impact.has_value()};
    QString error;
    if (!model_.editNode(key, edit, &error))
        return {{ErrorCode::RuleViolation, "invalid_status", "status", error.toStdString(), {id}}};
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

static const Error pending{ErrorCode::RuleViolation, "commands_pending"};
Result<std::optional<Impact>> ProjectSession::splitImpact(const TaskId &, std::optional<TaskId>) const { return {{}, pending}; }
Result<void> ProjectSession::editTask(const EditTask &) { return {pending}; }
Result<void> ProjectSession::moveBranch(const MoveBranch &) { return {pending}; }
Result<void> ProjectSession::setMilestone(const TaskId &, bool) { return {pending}; }
Result<void> ProjectSession::removeDependency(const Dependency &) { return {pending}; }
Result<void> ProjectSession::recordFollowUp(const RecordFollowUp &) { return {pending}; }

}  // namespace roadmap::detail
