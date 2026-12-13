#include "presenter.hpp"
#include "qt_values.hpp"

#include <algorithm>

using namespace display;

namespace {
WorkbenchPresenter::Node snapshot(const roadmap::TaskSummary &t) {
    const auto &a = t.analysis;
    return {text(t.id), text(t.title), text(t.plan), text(t.owner), text(t.notes),
            t.parent ? text(*t.parent) : QString(), t.milestone, day(t.originalDue), day(t.startDate),
            day(t.endDate), day(t.followUp), day(t.completedOn), t.riskAccepted, t.archived,
            {status(a.status), a.risk, a.derivedRisk, strings(a.blockers), strings(a.riskSources),
             strings(a.children), a.done, a.total, a.overdue, a.conflict, a.leaf}};
}

}  // namespace

void WorkbenchPresenter::refreshProject() {
    auto project = session_->query().project();
    title_ = text(project.title);
    today_ = day(project.today);
    plans_.clear();
    for (const auto &p : project.plans) plans_.append({text(p.id), text(p.name)});
    nodes_.clear();
    cachedLists_.clear();
    relations_.clear();
}

bool WorkbenchPresenter::hasScope(const QString &id) const {
    return std::any_of(plans_.cbegin(), plans_.cend(), [&](const auto &p){ return p.first == id; });
}

QString WorkbenchPresenter::planName(const QString &id) const {
    for (const auto &p : plans_) if (p.first == id) return p.second;
    return id;
}

const WorkbenchPresenter::Node *WorkbenchPresenter::node(const QString &id) const {
    if (id.isEmpty() || hasScope(id)) return nullptr;
    const auto it = nodes_.find(id);
    if (it != nodes_.end()) return &it->second;
    const auto result = session_->query().task(task(id));
    if (!result) return nullptr;
    return &nodes_.emplace(id, snapshot(result.value)).first->second;
}

WorkbenchPresenter::Analysis WorkbenchPresenter::analysisOf(const QString &id) const {
    const auto *item = node(id);
    return item ? item->analysis : Analysis{};
}

QString WorkbenchPresenter::statusLabel(const QString &id) const {
    const auto *item = node(id);
    if (!item) return {};
    const auto &a = item->analysis;
    if (a.risk) return a.derivedRisk ? QStringLiteral("风险完成（派生）") : QStringLiteral("风险完成");
    if (a.status == QLatin1String("done")) return QStringLiteral("已完成");
    if (a.status == QLatin1String("doing")) return QStringLiteral("进行中");
    return a.blockers.isEmpty() ? QStringLiteral("可开始") : QStringLiteral("未开始");
}

StatusTone WorkbenchPresenter::tone(const QString &id) const {
    const auto info = analysisOf(id);
    if (info.risk) return StatusTone::Danger;
    if (info.status == QLatin1String("done")) return StatusTone::Success;
    if (info.status == QLatin1String("doing") || info.blockers.isEmpty()) return StatusTone::Interactive;
    return StatusTone::Muted;
}

QStringList WorkbenchPresenter::statusBadges(const QString &id, bool compact) const {
    QStringList badges{statusLabel(id)};
    const auto a = analysisOf(id);
    if (a.overdue) badges << QStringLiteral("已逾期");
    if (a.conflict) badges << QStringLiteral("日期冲突");
    if (!a.blockers.isEmpty() && a.status != QLatin1String("done")) {
        if (const auto *blocker = node(a.blockers.first()))
            badges << (compact ? QStringLiteral("等待") : QStringLiteral("等待%1").arg(blocker->title));
    } else if (!a.riskSources.isEmpty() && !a.risk) {
        badges << QStringLiteral("上游为风险完成");
    }
    return badges;
}

std::vector<roadmap::History> WorkbenchPresenter::history(const QString &id) const {
    return session_->query().history(task(id)).value;
}

QString WorkbenchPresenter::path(const QString &id) const {
    return hasScope(id) ? planName(id) : text(session_->query().path(task(id)).value);
}

QVector<QString> WorkbenchPresenter::search(const QString &query) const {
    QVector<QString> matches;
    const auto results = session_->query().search(plan(scope()), query.toStdString());
    for (const auto &hit : results.value) matches.append(text(hit.id));
    return matches;
}

roadmap::Scope WorkbenchPresenter::queryScope(const QString &id) const {
    if (id == QLatin1String("all")) return roadmap::Scope::project();
    return hasScope(id) ? roadmap::Scope::plan(plan(id)) : roadmap::Scope::branch(task(id));
}

void WorkbenchPresenter::prepareList(const QString &id) const {
    if (id.isEmpty() || cachedLists_.contains(id)) return;
    auto rows = session_->query().list(queryScope(id));
    if (!rows) return;
    for (const auto &item : rows.value) {
        const auto key = text(item.id);
        if (!nodes_.count(key)) nodes_.emplace(key, snapshot(item));
    }
    cachedLists_.insert(id);
}

QVector<QString> WorkbenchPresenter::listIds(const QString &id) const {
    if (id.isEmpty()) return {};
    const auto keys = session_->query().taskIds(queryScope(id));
    return strings(keys.value).toVector();
}

QVector<QString> WorkbenchPresenter::canvasIds(const QString &id) const {
    if (id.isEmpty()) return {};
    const auto children = hasScope(id) ? roadmap::Scope::children(plan(id)) : roadmap::Scope::children(task(id));
    const auto keys = session_->query().taskIds(children);
    return strings(keys.value).toVector();
}

QVector<QString> WorkbenchPresenter::timelineIds(const QString &id) const {
    return strings(session_->query().timeline(queryScope(id)).value).toVector();
}

const roadmap::Relations &WorkbenchPresenter::relations(const QString &id) const {
    auto it = relations_.find(id);
    if (it == relations_.end())
        it = relations_.emplace(id, session_->query().relations(task(id)).value).first;
    return it->second;
}

QStringList WorkbenchPresenter::predecessors(const QString &id) const {
    return strings(relations(id).predecessors);
}

QStringList WorkbenchPresenter::successors(const QString &id) const {
    return strings(relations(id).successors);
}

QStringList WorkbenchPresenter::explicitNeighbors(const QString &id) const {
    return predecessors(id) + successors(id);
}

QVector<QPair<QString, QString>> WorkbenchPresenter::inheritedPredecessors(const QString &id) const {
    QVector<QPair<QString, QString>> result;
    for (const auto &source : relations(id).inherited)
        result.append({text(source.prerequisite), text(source.declaredOn)});
    return result;
}

bool WorkbenchPresenter::edgeConflict(const QString &from, const QString &to) const {
    for (const auto &edge : relations(from).conflicts)
        if (text(edge.from) == from && text(edge.to) == to) return true;
    return false;
}

std::vector<roadmap::FollowUp> WorkbenchPresenter::followUps(const QString &id) const {
    return session_->analysis().recentFollowUps(plan(id)).value;
}

WorkbenchPresenter::Metrics WorkbenchPresenter::metrics(const QString &id) const {
    const auto m = session_->analysis().metrics(queryScope(id)).value;
    return {m.completeDone, m.completeTotal, m.lateDone, m.lateTotal, m.effort, day(m.periodStart),
            day(m.periodEnd), day(m.weekStart), day(m.observed), text(m.scopeTitle)};
}

QString WorkbenchPresenter::focusMilestone(const QString &id) const {
    const auto result = session_->analysis().focusMilestone(plan(id));
    return result.value ? text(*result.value) : QString();
}
