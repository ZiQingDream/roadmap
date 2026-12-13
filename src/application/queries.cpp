#include "queries.hpp"
#include "convert.hpp"
#include "project.hpp"

namespace roadmap::detail {
namespace {

TaskSummary summary(const Project::Node &n, const Project::Analysis &a) {
    TaskSummary result;
    result.id = {n.id.toStdString()};
    result.plan = {n.planId.toStdString()};
    if (!n.parentId.isEmpty()) result.parent = TaskId{n.parentId.toStdString()};
    result.title = n.title.toStdString();
    result.owner = n.owner.toStdString();
    result.notes = n.notes.toStdString();
    result.milestone = n.milestone;
    result.originalDue = optionalDate(n.originalDue);
    result.startDate = optionalDate(n.startDate);
    result.endDate = optionalDate(n.endDate);
    result.followUp = optionalDate(n.followUp);
    result.completedOn = optionalDate(n.completedOn);
    result.riskAccepted = n.riskAccepted;
    result.archived = n.archived;
    result.analysis = {status(a.status), a.risk, a.derivedRisk, ids(a.blockers), ids(a.riskSources),
                       ids(a.children), a.done, a.total, a.overdue, a.conflict, a.leaf};
    return result;
}

}  // namespace

ProjectSummary Queries::project() const {
    ProjectSummary result{model_.title().toStdString(), date(model_.today())};
    for (const auto &p : model_.plans())
        result.plans.push_back({{p.first.toStdString()}, p.second.toStdString()});
    return result;
}

Result<TaskSummary> Queries::task(const TaskId &id) const {
    const auto *n = model_.node(qt(id));
    if (!n) return {{}, missing(id)};
    return {summary(*n, model_.analysisOf(n->id))};
}

Result<std::string> Queries::path(const TaskId &id) const {
    if (!model_.node(qt(id))) return {{}, missing(id)};
    return {model_.path(qt(id)).toStdString()};
}

Result<Relations> Queries::relations(const TaskId &id) const {
    const auto key = qt(id);
    if (!model_.node(key)) return {{}, missing(id)};
    Relations out;
    out.predecessors = ids(model_.predecessors(key));
    out.successors = ids(model_.successors(key));
    for (const auto &pair : model_.inheritedPredecessors(key))
        out.inherited.push_back({{pair.first.toStdString()}, {pair.second.toStdString()}});
    for (const auto &before : out.predecessors)
        if (model_.edgeConflict(qt(before), key)) out.conflicts.push_back({before, id});
    for (const auto &after : out.successors)
        if (model_.edgeConflict(key, qt(after))) out.conflicts.push_back({id, after});
    return {std::move(out)};
}

Result<std::vector<History>> Queries::history(const TaskId &id) const {
    const auto *n = model_.node(qt(id));
    if (!n) return {{}, missing(id)};
    return {{}, {ErrorCode::RuleViolation, "history_pending"}};
}

Result<QString> Queries::resolve(const Scope &scope) const {
    const bool plan = !scope.planId.value.empty();
    const bool task = !scope.taskId.value.empty();
    using Kind = Scope::Kind;
    if (scope.kind == Kind::Project && !plan && !task) return {QStringLiteral("all")};
    if ((scope.kind == Kind::Plan || scope.kind == Kind::Children) && !task) {
        if (!model_.hasScope(qt(scope.planId))) return {{}, missing(scope.planId)};
        return {qt(scope.planId)};
    }
    if ((scope.kind == Kind::Branch || scope.kind == Kind::Children) && !plan) {
        const auto *root = model_.node(qt(scope.taskId));
        if (!root || root->archived) return {{}, missing(scope.taskId)};
        return {root->id};
    }
    return {{}, {ErrorCode::InvalidArgument, "invalid_scope", "scope"}};
}

Result<std::vector<TaskId>> Queries::taskIds(const Scope &scope) const {
    const auto key = resolve(scope);
    if (!key) return {{}, key.error};
    if (scope.kind == Scope::Kind::Children) return {ids(model_.canvasIds(key.value))};
    return {ids(model_.listIds(key.value))};
}

Result<std::vector<TaskSummary>> Queries::list(const Scope &scope) const {
    const auto keys = taskIds(scope);
    if (!keys) return {{}, keys.error};
    std::vector<TaskSummary> rows;
    rows.reserve(keys.value.size());
    for (const auto &id : keys.value) rows.push_back(task(id).value);
    return {std::move(rows)};
}

Result<std::vector<TaskId>> Queries::timeline(const Scope &scope) const {
    const auto key = resolve(scope);
    if (!key) return {{}, key.error};
    if (scope.kind == Scope::Kind::Children)
        return {{}, {ErrorCode::InvalidArgument, "invalid_scope", "scope"}};
    return {ids(model_.timelineIds(key.value))};
}

Result<std::vector<SearchHit>> Queries::search(const PlanId &plan, const std::string &text) const {
    if (!model_.hasScope(qt(plan))) return {{}, missing(plan)};
    std::vector<SearchHit> hits;
    for (const auto &id : model_.search(qt(text), qt(plan)))
        hits.push_back({{id.toStdString()}, model_.path(id).toStdString()});
    return {std::move(hits)};
}

Result<Metrics> Queries::metrics(const Scope &scope) const {
    const auto key = resolve(scope);
    if (!key) return {{}, key.error};
    if (scope.kind == Scope::Kind::Children)
        return {{}, {ErrorCode::InvalidArgument, "invalid_scope", "scope"}};
    const auto m = model_.metrics(key.value);
    return {{m.completeDone, m.completeTotal, m.lateDone, m.lateTotal, m.effort, date(m.periodStart),
             date(m.periodEnd), date(m.weekStart), date(m.observed), m.scopeTitle.toStdString()}};
}

Result<std::vector<FollowUp>> Queries::recentFollowUps(const PlanId &plan) const {
    if (!model_.hasScope(qt(plan))) return {{}, missing(plan)};
    return {{}, {ErrorCode::RuleViolation, "follow_ups_pending"}};
}

Result<std::optional<TaskId>> Queries::focusMilestone(const PlanId &plan) const {
    if (!model_.hasScope(qt(plan))) return {{}, missing(plan)};
    const auto id = model_.focusMilestone(qt(plan));
    if (id.isEmpty()) return {};
    return {TaskId{id.toStdString()}};
}

}  // namespace roadmap::detail
