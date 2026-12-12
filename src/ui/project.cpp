#include "project.hpp"

#include "theme.hpp"

#include <QLoggingCategory>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace {

Q_LOGGING_CATEGORY(projectLog, "roadmap.project")

bool doneStatus(const QString &status) {
    return status == QLatin1String("done") || status == QLatin1String("confirmed");
}

QString pairKey(const QString &from, const QString &to) {
    return from + QLatin1Char('>') + to;
}

QString logStatus(const QString &status) {
    if (status == QLatin1String("todo") || status == QLatin1String("doing") || status == QLatin1String("done"))
        return status;
    return QStringLiteral("other");
}

}  // namespace

Project::Project(InitialContent content, QObject *parent) : QObject(parent) {
    if (content == InitialContent::Sample) loadSample();
    else today_ = QDate::currentDate();
}

void Project::loadSample() {
    today_ = QDate::currentDate();
    title_ = QStringLiteral("产品发布");
    scope_ = QStringLiteral("release");
    plans_ = {{QStringLiteral("release"), QStringLiteral("发布计划")},
              {QStringLiteral("platform"), QStringLiteral("平台计划")}};
    nodes_.clear();
    edges_.clear();
    efforts_.clear();
    expanded_.clear();
    positions_.clear();

    const auto day = [this](int offset) { return today_.addDays(offset); };
    auto add = [this](Node node) { nodes_.push_back(std::move(node)); };

    add({QStringLiteral("T-PACK"), QStringLiteral("发布准备"), QStringLiteral("release"), QStringLiteral("陈晨"),
         {}, {}, {}, QStringLiteral("task"), QStringLiteral("todo"), {}, day(-7), {}, {}, {}, false, false, {}});
    add({QStringLiteral("T-CHECK"), QStringLiteral("核对交付清单"), QStringLiteral("release"), QStringLiteral("陈晨"),
         {}, QStringLiteral("T-PACK"), QStringLiteral("M-RELEASE"), QStringLiteral("task"), QStringLiteral("done"),
         day(-3), day(-7), day(-3), {}, day(-4), false, false, {}});
    add({QStringLiteral("T-ROLL"), QStringLiteral("验证回滚步骤"), QStringLiteral("release"), QStringLiteral("李明"),
         {}, QStringLiteral("T-PACK"), QStringLiteral("M-RELEASE"), QStringLiteral("task"), QStringLiteral("done"),
         day(-2), day(-2), day(-2), {}, day(-2), false, false, {}});
    add({QStringLiteral("T-NOTE"), QStringLiteral("整理发布说明"), QStringLiteral("release"), QStringLiteral("周岚"),
         {}, QStringLiteral("T-PACK"), QStringLiteral("M-RELEASE"), QStringLiteral("task"), QStringLiteral("done"),
         day(-1), {}, day(-1), {}, day(-1), false, false, {}});
    add({QStringLiteral("M-RELEASE"), QStringLiteral("发布验收"), QStringLiteral("release"), QStringLiteral("周岚"),
         {}, {}, {}, QStringLiteral("milestone"), QStringLiteral("pending"), day(1), {}, day(1), {}, {}, false, false, {}});
    add({QStringLiteral("T-LAUNCH"), QStringLiteral("上线准备"), QStringLiteral("release"), QStringLiteral("李明"),
         {}, {}, {}, QStringLiteral("task"), QStringLiteral("todo"), day(2), day(1), day(2), {}, {}, false, false, {}});
    add({QStringLiteral("M-SIGN"), QStringLiteral("客户签收"), QStringLiteral("release"), QStringLiteral("周岚"),
         {}, {}, {}, QStringLiteral("milestone"), QStringLiteral("pending"), day(4), {}, day(4), {}, {}, false, false, {}});
    add({QStringLiteral("T-MATERIAL"), QStringLiteral("提交评审材料"), QStringLiteral("platform"), QStringLiteral("王宇"),
         {}, {}, {}, QStringLiteral("task"), QStringLiteral("done"), day(-3), day(-5), day(-3), {}, day(-3), false, false, {}});
    add({QStringLiteral("T-SEC"), QStringLiteral("安全评审"), QStringLiteral("platform"), QStringLiteral("王宇"),
         {}, {}, {}, QStringLiteral("task"), QStringLiteral("doing"), day(-2), day(-2), day(-1), day(-1), {}, false, false, {}});

    edges_ = {{QStringLiteral("T-MATERIAL"), QStringLiteral("T-SEC")},
              {QStringLiteral("T-SEC"), QStringLiteral("M-RELEASE")},
              {QStringLiteral("M-RELEASE"), QStringLiteral("T-LAUNCH")},
              {QStringLiteral("T-LAUNCH"), QStringLiteral("M-SIGN")}};
    selectedId_ = QStringLiteral("M-RELEASE");
    rebuild();
}

void Project::reset() {
    commands_.clear();
    commandIndex_ = 0;
    emit undoStateChanged();
    loadSample();
    qCInfo(projectLog) << "operation=project.reset result=success";
    emit changed();
    emit selectionChanged(selectedId_);
}

QString Project::scopeTitle() const {
    if (scope_ == QLatin1String("all")) return QStringLiteral("总图");
    return planName(scope_);
}

bool Project::hasScope(const QString &scope) const {
    return scope == QLatin1String("all") || std::any_of(plans_.cbegin(), plans_.cend(), [&](const auto &plan) {
        return plan.first == scope;
    });
}

void Project::setScope(const QString &scope) {
    if (scope_ == scope || !hasScope(scope)) return;
    scope_ = scope;
    emit changed();
}

QString Project::createPlan(const QString &name, QString *error) {
    const QString title = name.trimmed();
    if (title.isEmpty()) {
        if (error) *error = QStringLiteral("请输入计划名称。");
        qCWarning(projectLog) << "operation=plan.create result=rejected reason=empty_name";
        return {};
    }
    const bool duplicate = std::any_of(plans_.cbegin(), plans_.cend(), [&](const auto &plan) {
        return plan.second.trimmed() == title;
    });
    if (duplicate) {
        if (error) *error = QStringLiteral("已有同名计划，请使用其他名称。");
        qCWarning(projectLog) << "operation=plan.create result=rejected reason=duplicate_name";
        return {};
    }
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    plans_.append({id, title});
    if (scope_.isEmpty()) scope_ = id;
    qCInfo(projectLog).noquote() << QStringLiteral("operation=plan.create result=success plan_id=%1").arg(id);
    emit changed();
    return id;
}

void Project::replaceWith(Project &&project) {
    title_ = std::move(project.title_);
    today_ = project.today_;
    scope_ = std::move(project.scope_);
    selectedId_ = std::move(project.selectedId_);
    plans_ = std::move(project.plans_);
    nodes_ = std::move(project.nodes_);
    edges_ = std::move(project.edges_);
    efforts_ = std::move(project.efforts_);
    expanded_ = std::move(project.expanded_);
    positions_ = std::move(project.positions_);
    analysis_ = std::move(project.analysis_);
    conflictEdges_ = std::move(project.conflictEdges_);
    commands_.clear();
    commandIndex_ = 0;
    emit undoStateChanged();
    emit changed();
    emit selectionChanged(selectedId_);
}

void Project::setSelectedId(const QString &id) {
    if (selectedId_ == id) return;
    selectedId_ = id;
    emit selectionChanged(selectedId_);
}

const Project::Node *Project::node(const QString &id) const {
    for (const auto &item : nodes_)
        if (item.id == id) return &item;
    return nullptr;
}

Project::Node *Project::node(const QString &id) {
    for (auto &item : nodes_)
        if (item.id == id) return &item;
    return nullptr;
}

Project::Analysis Project::analysisOf(const QString &id) const {
    return analysis_.value(id);
}

QString Project::planName(const QString &planId) const {
    for (const auto &plan : plans_)
        if (plan.first == planId) return plan.second;
    return planId;
}

QString Project::statusLabel(const QString &id) const {
    const Analysis info = analysisOf(id);
    const Node *item = node(id);
    if (!item) return {};
    if (item->kind == QLatin1String("milestone"))
        return info.status == QLatin1String("confirmed") ? QStringLiteral("已确认") : QStringLiteral("待确认");
    if (info.risk) return info.derivedRisk ? QStringLiteral("风险完成（派生）") : QStringLiteral("风险完成");
    if (info.status == QLatin1String("done")) return QStringLiteral("已完成");
    if (info.status == QLatin1String("doing")) return QStringLiteral("进行中");
    if (info.blockers.isEmpty()) return QStringLiteral("可开始");
    return QStringLiteral("未开始");
}

QStringList Project::statusBadges(const QString &id) const {
    QStringList badges;
    badges << statusLabel(id);
    const Analysis info = analysisOf(id);
    if (info.overdue) badges << QStringLiteral("已逾期");
    if (info.conflict) badges << QStringLiteral("日期冲突");
    if (!info.blockers.isEmpty() && !doneStatus(info.status)) {
        const Node *blocker = node(info.blockers.first());
        if (blocker) badges << QStringLiteral("等待%1").arg(blocker->title);
    } else if (!info.riskSources.isEmpty() && !info.risk) {
        badges << QStringLiteral("上游为风险完成");
    }
    return badges;
}

bool Project::inScope(const Node &item, const QString &scope) const {
    if (item.archived || scope.isEmpty()) return false;
    if (scope == QLatin1String("all")) return true;
    if (scope == item.planId) return true;
    if (item.milestoneId == scope) return true;
    return false;
}

QString Project::layoutKey(const QString &scope, const QString &id) const {
    return scope + QLatin1Char('|') + id;
}

QVector<QString> Project::canvasIds(const QString &scope) const {
    QVector<QString> ids;
    if (scope == QLatin1String("all")) {
        for (const auto &item : nodes_)
            if (!item.archived) ids.push_back(item.id);
        return ids;
    }

    const QString focus = focusMilestone(scope);
    QSet<QString> blockingChildren;
    if (!focus.isEmpty()) {
        for (const QString &blocker : analysisOf(focus).blockers) {
            const Node *item = node(blocker);
            if (item && !item->parentId.isEmpty() && item->planId == scope) blockingChildren.insert(blocker);
        }
    }

    QVector<QString> local;
    for (const auto &item : nodes_) {
        if (item.archived || item.planId != scope) continue;
        bool hidden = false;
        for (const Node *ancestor = node(item.parentId); ancestor; ancestor = node(ancestor->parentId)) {
            if (!folded(ancestor->id)) continue;
            hidden = true;
            break;
        }
        if (hidden && !blockingChildren.contains(item.id)) continue;
        local.push_back(item.id);
    }
    ids = local;
    QSet<QString> seen(local.begin(), local.end());
    for (const QString &id : local) {
        for (const QString &neighbor : explicitNeighbors(id)) {
            const Node *item = node(neighbor);
            if (!item || item->archived || item->planId == scope || seen.contains(neighbor)) continue;
            seen.insert(neighbor);
            ids.push_back(neighbor);
        }
    }
    return ids;
}

bool Project::isExternal(const QString &scope, const QString &id) const {
    const Node *item = node(id);
    return item && scope != QLatin1String("all") && item->planId != scope;
}

bool Project::visibleOnCanvas(const QString &scope, const QString &id) const {
    return canvasIds(scope).contains(id);
}

QPointF Project::position(const QString &scope, const QString &id) const {
    const auto saved = positions_.constFind(layoutKey(scope, id));
    return saved == positions_.cend() ? defaultPosition(scope, id) : saved.value();
}

QPointF Project::defaultPosition(const QString &scope, const QString &id) const {
    const QPointF fallback = scope == QLatin1String("all") ? QPointF(48, 72)
                             : scope == QLatin1String("release") ? QPointF(36, 220) : QPointF(48, 160);
    return samplePosition(scope, id).value_or(fallback);
}

std::optional<QPointF> Project::samplePosition(const QString &scope, const QString &id) const {
    static const QHash<QString, QPointF> overview = {
        {QStringLiteral("T-PACK"), {40, 90}}, {QStringLiteral("T-CHECK"), {249, 90}},
        {QStringLiteral("T-ROLL"), {457, 90}}, {QStringLiteral("T-NOTE"), {666, 90}},
        {QStringLiteral("M-RELEASE"), {242, 238}}, {QStringLiteral("T-LAUNCH"), {457, 238}},
        {QStringLiteral("M-SIGN"), {660, 238}}, {QStringLiteral("T-MATERIAL"), {40, 449}},
        {QStringLiteral("T-SEC"), {249, 449}},
    };
    static const QHash<QString, QPointF> release = {
        {QStringLiteral("T-SEC"), {51, 132}}, {QStringLiteral("M-RELEASE"), {325, 122}},
        {QStringLiteral("T-LAUNCH"), {573, 269}}, {QStringLiteral("M-SIGN"), {561, 431}},
        {QStringLiteral("T-PACK"), {57, 360}}, {QStringLiteral("T-CHECK"), {260, 319}},
        {QStringLiteral("T-ROLL"), {260, 444}}, {QStringLiteral("T-NOTE"), {260, 567}},
    };
    static const QHash<QString, QPointF> platform = {
        {QStringLiteral("T-MATERIAL"), {56, 192}}, {QStringLiteral("T-SEC"), {309, 181}},
        {QStringLiteral("M-RELEASE"), {568, 260}},
    };
    const auto *positions = scope == QLatin1String("all") ? &overview : scope == QLatin1String("release") ? &release
                            : scope == QLatin1String("platform") ? &platform : nullptr;
    if (!positions) return std::nullopt;
    const auto position = positions->constFind(id);
    return position == positions->cend() ? std::optional<QPointF>() : std::optional<QPointF>(position.value());
}

void Project::setPosition(const QString &scope, const QString &id, const QPointF &pos) {
    positions_.insert(layoutKey(scope, id), pos);
}

void Project::recordCommand(const QString &label, const char *operation, const QString &context, CommandReplay replay) {
    commands_.resize(commandIndex_);
    commands_.append({label, operation, context, std::move(replay)});
    ++commandIndex_;
    emit undoStateChanged();
}

QString Project::undoText() const {
    return commandIndex_ > 0 ? commands_.at(commandIndex_ - 1).label : QString();
}

QString Project::redoText() const {
    return commandIndex_ < commands_.size() ? commands_.at(commandIndex_).label : QString();
}

bool Project::undo(QString *error) {
    return replayCommand(true, error);
}

bool Project::redo(QString *error) {
    return replayCommand(false, error);
}

bool Project::replayCommand(bool undoing, QString *error) {
    const int index = undoing ? commandIndex_ - 1 : commandIndex_;
    if (index < 0 || index >= commands_.size()) return false;
    auto &command = commands_[index];
    const auto action = undoing ? QLatin1String("project.undo") : QLatin1String("project.redo");
    const auto operation = QLatin1String(command.operation);
    const QString context = command.context;
    if (const char *reason = command.replay(undoing, error)) {
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=%1 result=rejected command=%2 %3 reason=%4")
                   .arg(action, operation, context, QLatin1String(reason));
        return false;
    }
    commandIndex_ += undoing ? -1 : 1;
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=%1 result=success command=%2 %3").arg(action, operation, context);
    emit changed();
    emit undoStateChanged();
    return true;
}

void Project::moveNodes(const QString &scope, const QHash<QString, QPointF> &positions, const QString &label) {
    QHash<QString, QPointF> before;
    QHash<QString, QPointF> after;
    for (auto it = positions.cbegin(); it != positions.cend(); ++it) {
        const Node *item = node(it.key());
        if (!item || item->archived || isExternal(scope, item->id) || position(scope, item->id) == it.value()) continue;
        before.insert(item->id, position(scope, item->id));
        after.insert(item->id, it.value());
        setPosition(scope, item->id, it.value());
    }
    if (after.isEmpty()) return;
    const QString context = QStringLiteral("scope_id=%1 node_count=%2").arg(scope, QString::number(after.size()));
    recordCommand(label, "layout.move", context, [this, scope, before, after](bool undoing, QString *) {
        const auto &coordinates = undoing ? before : after;
        for (auto it = coordinates.cbegin(); it != coordinates.cend(); ++it) setPosition(scope, it.key(), it.value());
        return nullptr;
    });
    qCDebug(projectLog).noquote()
        << QStringLiteral("operation=layout.move result=success %1").arg(context);
    emit changed();
}

QVector<QString> Project::search(const QString &query) const {
    const QString term = query.trimmed();
    QVector<QString> matches;
    if (term.isEmpty()) return matches;
    for (const auto &item : nodes_) {
        if (item.archived) continue;
        if (item.title.contains(term, Qt::CaseInsensitive) || item.notes.contains(term, Qt::CaseInsensitive) ||
            item.owner.contains(term, Qt::CaseInsensitive)) matches.append(item.id);
    }
    return matches;
}

QStringList Project::explicitNeighbors(const QString &id) const {
    QStringList ids;
    for (const auto &edge : edges_) {
        if (edge.first == id) ids << edge.second;
        else if (edge.second == id) ids << edge.first;
    }
    return ids;
}

QStringList Project::predecessors(const QString &id) const {
    QStringList ids;
    for (const auto &edge : edges_)
        if (edge.second == id) ids << edge.first;
    return ids;
}

QStringList Project::successors(const QString &id) const {
    QStringList ids;
    for (const auto &edge : edges_)
        if (edge.first == id) ids << edge.second;
    return ids;
}

bool Project::edgeConflict(const QString &from, const QString &to) const {
    return conflictEdges_.contains(pairKey(from, to));
}

QVector<Project::FollowRow> Project::followUps(const QString &scope) const {
    const QDate end = today_.addDays(6);
    QSet<QString> recorded;
    for (const auto &item : nodes_) {
        for (const auto &entry : item.history) {
            if (entry.message.startsWith(QStringLiteral("记录跟进")))
                recorded.insert(item.id + QLatin1Char(':') + entry.at.date().toString(Qt::ISODate));
        }
    }
    QVector<FollowRow> rows;
    for (const auto &item : nodes_) {
        if (!inScope(item, scope) || doneStatus(analysisOf(item.id).status)) continue;
        QStringList reasons;
        QDate date;
        if (item.endDate.isValid() && item.endDate <= end) {
            reasons << (item.endDate < today_ ? QStringLiteral("截止逾期")
                        : item.endDate == today_ ? QStringLiteral("今日截止")
                                             : QStringLiteral("即将截止"));
            date = item.endDate;
        }
        if (item.followUp.isValid() && item.followUp <= end &&
            (item.followUp >= today_ || !recorded.contains(item.id + QLatin1Char(':') + item.followUp.toString(Qt::ISODate)))) {
            reasons << (item.followUp < today_ ? QStringLiteral("漏跟进")
                        : item.followUp == today_ ? QStringLiteral("今日跟进")
                                                  : QStringLiteral("即将跟进"));
            if (!date.isValid() || item.followUp < date) date = item.followUp;
        }
        if (!date.isValid()) continue;
        const QString group = date < today_ ? QStringLiteral("已逾期")
                              : date == today_ ? QStringLiteral("今日")
                                               : QStringLiteral("即将到期");
        rows.push_back({item.id, group, reasons, date});
    }
    std::sort(rows.begin(), rows.end(), [this](const FollowRow &left, const FollowRow &right) {
        if (left.date != right.date) return left.date < right.date;
        const QDate leftDue = node(left.id) ? node(left.id)->endDate : QDate();
        const QDate rightDue = node(right.id) ? node(right.id)->endDate : QDate();
        if (leftDue != rightDue) return leftDue < rightDue;
        return left.id < right.id;
    });
    return rows;
}

Project::Metrics Project::metrics(const QString &scope) const {
    Metrics result;
    result.observed = today_;
    result.periodEnd = today_;
    result.periodStart = today_.addDays(-6);
    result.weekStart = today_.addDays(-((today_.dayOfWeek() + 6) % 7));
    if (scope == QLatin1String("all")) result.scopeTitle = title_;
    else if (planName(scope) != scope) result.scopeTitle = planName(scope);
    else if (const Node *item = node(scope)) result.scopeTitle = item->title;
    else result.scopeTitle = scopeTitle();

    for (const auto &item : nodes_) {
        const Analysis info = analysisOf(item.id);
        if (!inScope(item, scope) || item.kind != QLatin1String("task") || !info.leaf) continue;
        ++result.completeTotal;
        if (info.status == QLatin1String("done")) ++result.completeDone;
        if (item.endDate.isValid() && item.endDate >= result.periodStart && item.endDate <= today_) {
            ++result.lateTotal;
            const bool late = info.status == QLatin1String("done") ? item.completedOn.isValid() && item.completedOn > item.endDate
                                                                    : today_ > item.endDate;
            if (late) ++result.lateDone;
        }
    }
    for (const auto &effort : efforts_) {
        const Node *item = node(effort.nodeId);
        if (!item || !inScope(*item, scope)) continue;
        if (effort.date >= result.weekStart && effort.date <= today_) result.effort += effort.days;
    }
    return result;
}

QVector<QString> Project::listIds(const QString &scope) const {
    QVector<QString> ids;
    for (const auto &item : nodes_) {
        if (item.archived) continue;
        if (scope != QLatin1String("all") && item.planId != scope) continue;
        ids.push_back(item.id);
    }
    return ids;
}

QVector<QString> Project::timelineIds(const QString &scope) const {
    const auto local = listIds(scope);
    const QSet<QString> localIds(local.cbegin(), local.cend());
    QSet<QString> ids = localIds;
    if (scope != QLatin1String("all")) {
        for (const auto &edge : edges_) {
            if (localIds.contains(edge.first)) ids.insert(edge.second);
            if (localIds.contains(edge.second)) ids.insert(edge.first);
        }
    }
    QVector<QString> ordered;
    for (const QString &id : ids) {
        const Node *item = node(id);
        if (item && !item->archived && (item->startDate.isValid() || item->endDate.isValid() || item->originalDue.isValid()))
            ordered.push_back(id);
    }
    const auto firstDate = [this](const QString &id) {
        const Node &item = *node(id);
        if (item.startDate.isValid()) return item.startDate;
        if (item.endDate.isValid()) return item.endDate;
        return item.originalDue;
    };
    std::sort(ordered.begin(), ordered.end(), [&](const QString &left, const QString &right) {
        const QDate ad = firstDate(left);
        const QDate bd = firstDate(right);
        if (ad != bd) return ad < bd;
        return left < right;
    });
    return ordered;
}

QString Project::focusMilestone(const QString &planId) const {
    const Node *best = nullptr;
    for (const auto &item : nodes_) {
        if (item.planId != planId || item.kind != QLatin1String("milestone") || item.archived) continue;
        if (doneStatus(analysisOf(item.id).status) || !item.endDate.isValid()) continue;
        if (!best) {
            best = &item;
            continue;
        }
        const bool overdue = item.endDate < today_;
        const bool bestOverdue = best->endDate < today_;
        const int distance = std::abs(int(today_.daysTo(item.endDate)));
        const int bestDistance = std::abs(int(today_.daysTo(best->endDate)));
        if (overdue != bestOverdue) {
            if (overdue) best = &item;
        } else if (distance < bestDistance) {
            best = &item;
        }
    }
    return best ? best->id : QString();
}

void Project::toggleFold(const QString &id) {
    if (expanded_.contains(id)) expanded_.remove(id);
    else expanded_.insert(id);
    qCDebug(projectLog).noquote()
        << QStringLiteral("operation=layout.fold result=success node_id=%1 folded=%2")
               .arg(id, folded(id) ? QLatin1String("true") : QLatin1String("false"));
    emit changed();
}

void Project::reveal(const QString &id) {
    bool opened = false;
    const Node *item = node(id);
    while (item && !item->parentId.isEmpty()) {
        if (!expanded_.contains(item->parentId)) {
            expanded_.insert(item->parentId);
            opened = true;
        }
        item = node(item->parentId);
    }
    if (opened) emit changed();
}

QVector<QPair<QString, QString>> Project::constraintEdges(const QString &overrideId, const QString &overrideMilestone) const {
    QVector<QPair<QString, QString>> edges = edges_;
    QSet<QString> parents;
    for (const auto &item : nodes_) {
        if (item.archived || item.parentId.isEmpty()) continue;
        parents.insert(item.parentId);
        edges.push_back({item.id, item.parentId});
    }
    for (const auto &item : nodes_) {
        if (item.archived) continue;
        const bool leaf = item.kind == QLatin1String("task") && !parents.contains(item.id);
        QString milestone = item.milestoneId;
        if (item.id == overrideId) milestone = overrideMilestone;
        if (leaf && !milestone.isEmpty()) edges.push_back({item.id, milestone});
    }
    return edges;
}

bool Project::introducesCycle(const QVector<QPair<QString, QString>> &edges, QStringList *path) const {
    QHash<QString, QStringList> outgoing;
    QSet<QString> nodes;
    for (const auto &edge : edges) {
        outgoing[edge.first].push_back(edge.second);
        nodes.insert(edge.first);
        nodes.insert(edge.second);
    }
    QHash<QString, int> color;
    QHash<QString, QString> previous;
    QString closedFrom;
    QString closedTo;
    std::function<bool(const QString &)> visit = [&](const QString &id) {
        color[id] = 1;
        for (const QString &next : outgoing.value(id)) {
            if (color.value(next) == 0) {
                previous.insert(next, id);
                if (visit(next)) return true;
            } else if (color.value(next) == 1) {
                closedFrom = id;
                closedTo = next;
                return true;
            }
        }
        color[id] = 2;
        return false;
    };
    for (const QString &id : nodes) {
        if (color.value(id) == 0 && visit(id)) {
            if (path) {
                QStringList chain;
                chain << closedTo;
                QString cursor = closedFrom;
                chain.push_front(cursor);
                while (cursor != closedTo && previous.contains(cursor)) {
                    cursor = previous.value(cursor);
                    chain.push_front(cursor);
                    if (chain.size() > nodes.size() + 1) break;
                }
                *path = chain;
            }
            return true;
        }
    }
    return false;
}

bool Project::editNode(const QString &id, const Edit &edit, QString *error) {
    const auto reject = [&](QLatin1String reason, const QString &message = {}) {
        if (error && !message.isEmpty()) *error = message;
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=node.edit result=rejected node_id=%1 reason=%2").arg(id, reason);
        return false;
    };
    Node *item = node(id);
    if (!item) return reject(QLatin1String("node_not_found"));
    if (edit.title.trimmed().isEmpty())
        return reject(QLatin1String("empty_title"), QStringLiteral("名称不能为空。"));
    if (edit.startDate.isValid() && edit.endDate.isValid() && edit.startDate > edit.endDate)
        return reject(QLatin1String("invalid_date_range"), QStringLiteral("起始日期不能晚于终止日期。"));
    if (edit.milestoneEditable && edit.milestoneId != item->milestoneId) {
        QStringList cycle;
        if (introducesCycle(constraintEdges(id, edit.milestoneId), &cycle)) {
            QStringList names;
            for (const QString &step : cycle) names << (node(step) ? node(step)->title : step);
            return reject(QLatin1String("membership_cycle"),
                          QStringLiteral("所属里程碑会形成循环：%1。改动未保存。").arg(names.join(QStringLiteral(" → "))));
        }
    }
    auto dateChange = [&](const QString &label, const QDate &before, const QDate &after) {
        if (before == after) return;
        remember(id, QStringLiteral("%1从 %2 改为 %3").arg(label, dateText(before), dateText(after)));
    };
    if (item->title != edit.title.trimmed()) {
        remember(id, QStringLiteral("名称从「%1」改为「%2」").arg(item->title, edit.title.trimmed()));
        item->title = edit.title.trimmed();
    }
    if (item->owner != edit.owner.trimmed()) {
        remember(id, QStringLiteral("跟进人从「%1」改为「%2」").arg(item->owner.isEmpty() ? QStringLiteral("未分配") : item->owner,
                                                           edit.owner.trimmed().isEmpty() ? QStringLiteral("未分配") : edit.owner.trimmed()));
        item->owner = edit.owner.trimmed();
    }
    dateChange(QStringLiteral("原定截止日"), item->originalDue, edit.originalDue);
    dateChange(QStringLiteral("起始日期"), item->startDate, edit.startDate);
    dateChange(QStringLiteral("终止日期"), item->endDate, edit.endDate);
    dateChange(QStringLiteral("下次跟进日"), item->followUp, edit.followUp);
    item->originalDue = edit.originalDue;
    item->startDate = edit.startDate;
    item->endDate = edit.endDate;
    item->followUp = edit.followUp;
    item->notes = edit.notes;
    if (edit.milestoneEditable && edit.milestoneId != item->milestoneId) {
        const QString before = item->milestoneId.isEmpty() || !node(item->milestoneId) ? QStringLiteral("无归属") : node(item->milestoneId)->title;
        const QString after = edit.milestoneId.isEmpty() || !node(edit.milestoneId) ? QStringLiteral("无归属") : node(edit.milestoneId)->title;
        item->milestoneId = edit.milestoneId;
        remember(id, QStringLiteral("所属里程碑从「%1」改为「%2」").arg(before, after));
    }
    normalize();
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=node.edit result=success node_id=%1").arg(id);
    emit changed();
    return true;
}

QPointF Project::freePosition(const QString &scope, const QString &plan, const QPointF &start) const {
    constexpr qreal width = 232;
    constexpr qreal height = 156;
    QVector<QRectF> occupied;
    for (const auto &item : nodes_) {
        if (item.archived || (scope != QLatin1String("all") && item.planId != plan)) continue;
        occupied.append(QRectF(position(scope, item.id), QSizeF(width, height)));
    }
    QPointF position = start;
    while (std::any_of(occupied.cbegin(), occupied.cend(), [&](const QRectF &area) {
        return area.intersects(QRectF(position, QSizeF(width, height)));
    })) position.ry() += height;
    return position;
}

QString Project::createNode(const QString &title, const QString &kind, const QString &plan, const QString &parent,
                            const QString &canvas, const QPointF &point, QString *error) {
    const Node *parentNode = node(parent);
    const bool validPlan = std::any_of(plans_.cbegin(), plans_.cend(), [&](const auto &entry) {
        return entry.first == plan;
    });
    const char *reason = nullptr;
    if (title.trimmed().isEmpty()) reason = "empty_title";
    else if (!validPlan) reason = "invalid_plan";
    else if (canvas != QLatin1String("all") && canvas != plan) reason = "invalid_scope";
    else if (kind != QLatin1String("task") && kind != QLatin1String("milestone")) reason = "invalid_node_kind";
    else if (!parent.isEmpty() && (!parentNode || parentNode->archived || parentNode->planId != plan ||
                                 parentNode->kind != QLatin1String("task") || kind != QLatin1String("task")))
        reason = "invalid_parent";
    if (reason) {
        if (error) *error = QStringLiteral("请填写名称并选择有效的所属计划和父任务。");
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=node.create result=rejected reason=%1").arg(QLatin1String(reason));
        return {};
    }

    Node item;
    item.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    item.title = title.trimmed();
    item.kind = kind;
    item.planId = plan;
    item.parentId = parent;
    item.status = kind == QLatin1String("milestone") ? QStringLiteral("pending") : QStringLiteral("todo");
    auto initialPosition = [&](const QString &scope) {
        if (scope == canvas) return point;
        QPointF start = scope == QLatin1String("all") ? QPointF(48, 72) : QPointF(36, 28);
        if (parentNode) start = position(scope, parent) + QPointF(280, 0);
        else if (scope == QLatin1String("all")) {
            for (const auto &other : nodes_) {
                if (!other.archived && other.planId == plan) {
                    start = position(scope, other.id) + QPointF(0, 156);
                    break;
                }
            }
        }
        return freePosition(scope, plan, start);
    };
    setPosition(plan, item.id, initialPosition(plan));
    setPosition(QStringLiteral("all"), item.id, initialPosition(QStringLiteral("all")));
    const QString id = item.id;
    nodes_.append(std::move(item));
    for (const Node *ancestor = node(parent); ancestor; ancestor = node(ancestor->parentId)) expanded_.insert(ancestor->id);
    remember(id, QStringLiteral("新建节点"));
    StateChanges changes;
    normalizeCommand(changes);
    recordCommand(QStringLiteral("新建 %1").arg(title.trimmed()), "node.create", QStringLiteral("node_id=%1").arg(id),
                  [this, id, changes = std::move(changes)](bool undoing, QString *error) mutable -> const char * {
        Node *item = node(id);
        if (undoing && (!explicitNeighbors(id).isEmpty() || std::any_of(nodes_.cbegin(), nodes_.cend(), [&](const Node &other) {
            return !other.archived && (other.parentId == id || other.milestoneId == id);
        }))) {
            if (error) *error = QStringLiteral("此节点仍有依赖、子任务或归属任务，无法撤销新建。");
            return "node_has_dependents";
        }
        const bool wasArchived = item->archived;
        item->archived = undoing;
        if (introducesCycle(constraintEdges({}, {}), nullptr)) {
            item->archived = wasArchived;
            if (error) *error = QStringLiteral("当前的依赖或里程碑归属会形成循环，无法应用此操作。");
            return "cycle";
        }
        const QString prefix = undoing ? QStringLiteral("撤销 · ") : QStringLiteral("重做 · ");
        remember(id, prefix + (undoing ? QStringLiteral("归档新建节点") : QStringLiteral("恢复新建节点")));
        normalizeCommand(changes, prefix);
        if (undoing && selectedId_ == id) setSelectedId({});
        if (!undoing && (scope_ == QLatin1String("all") || scope_ == item->planId)) setSelectedId(id);
        return nullptr;
    });
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=node.create result=success node_id=%1 kind=%2 plan_id=%3").arg(id, kind, plan);
    emit changed();
    setSelectedId(id);
    return id;
}

Project::DependencyRejection Project::checkDependency(const QString &from, const QString &to) const {
    if (from.isEmpty() || to.isEmpty())
        return {"missing_endpoint", QStringLiteral("请选择前置节点和后续节点。")};
    const Node *source = node(from);
    const Node *target = node(to);
    if (!source || !target || source->archived || target->archived)
        return {"invalid_endpoint", QStringLiteral("请选择有效的前置节点和后续节点。")};
    if (from == to) return {"self_dependency", QStringLiteral("节点不能依赖自己。")};
    if (edges_.contains(qMakePair(from, to))) return {"duplicate", QStringLiteral("这条依赖已经存在。")};

    auto edges = constraintEdges({}, {});
    edges.push_back({from, to});
    QStringList cycle;
    if (!introducesCycle(edges, &cycle)) return {};

    QStringList names;
    for (const QString &step : cycle) names << (node(step) ? node(step)->title : step);
    return {"cycle", QStringLiteral("这条依赖会形成循环：%1。").arg(names.join(QStringLiteral(" → ")))};
}

bool Project::addEdge(const QString &from, const QString &to, QString *error) {
    return changeDependency(from, to, true, error);
}

bool Project::removeEdge(const QString &from, const QString &to, QString *error) {
    return changeDependency(from, to, false, error);
}

bool Project::changeDependency(const QString &from, const QString &to, bool present, QString *error) {
    const auto edge = qMakePair(from, to);
    auto apply = [this, edge, changes = StateChanges{}]
                 (bool add, const QString &prefix, QString *failure) mutable -> const char * {
        const auto &from = edge.first;
        const auto &to = edge.second;
        DependencyRejection rejection;
        if (add) {
            rejection = checkDependency(from, to);
        } else if (!edges_.contains(edge)) {
            rejection = {"dependency_not_found", QStringLiteral("这条依赖已不存在。")};
        }
        if (rejection) {
            if (failure) *failure = rejection.message;
            return rejection.reason;
        }

        if (add) edges_.append(edge);
        else edges_.removeOne(edge);
        const QString action = add ? QStringLiteral("新增依赖：%1 → %2") : QStringLiteral("删除依赖：%1 → %2");
        remember(to, prefix + action.arg(node(from)->title, node(to)->title));
        normalizeCommand(changes, prefix);
        return nullptr;
    };

    const auto operation = present ? "dependency.add" : "dependency.remove";
    const QString context = QStringLiteral("from_id=%1 to_id=%2").arg(from, to);
    if (const char *reason = apply(present, {}, error)) {
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=%1 result=rejected %2 reason=%3")
                   .arg(QLatin1String(operation), context, QLatin1String(reason));
        return false;
    }
    recordCommand(present ? QStringLiteral("新增依赖") : QStringLiteral("删除依赖"), operation, context,
        [apply = std::move(apply), present](bool undoing, QString *failure) mutable {
            return apply(undoing ? !present : present, undoing ? QStringLiteral("撤销 · ") : QStringLiteral("重做 · "), failure);
        });
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=%1 result=success %2").arg(QLatin1String(operation), context);
    emit changed();
    return true;
}

Project::StatusResult Project::setStatus(const QString &id, const QString &status, bool force, QStringList *blockers, QString *error) {
    Node *item = node(id);
    if (!item) {
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=task.status.change result=rejected node_id=%1 reason=node_not_found").arg(id);
        return StatusResult::Rejected;
    }
    const Analysis info = analysisOf(id);
    if (item->kind == QLatin1String("milestone") || !info.leaf) {
        if (error) *error = QStringLiteral("由子任务汇总。");
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=task.status.change result=rejected node_id=%1 reason=derived_status").arg(id);
        return StatusResult::Rejected;
    }
    if (status == QLatin1String("done") && !info.blockers.isEmpty() && !force) {
        if (blockers) *blockers = info.blockers;
        if (item->status != status) {
            qCWarning(projectLog).noquote()
                << QStringLiteral("operation=task.status.change result=rejected node_id=%1 reason=blocked blocker_count=%2")
                       .arg(id, QString::number(info.blockers.size()));
        }
        return StatusResult::Blocked;
    }
    const QString previous = item->status;
    if (previous == status && !(status == QLatin1String("done") && force && !item->riskAccepted)) return StatusResult::Ok;
    const bool previouslyRiskAccepted = item->riskAccepted;
    item->status = status;
    if (status == QLatin1String("done")) {
        item->completedOn = today_;
        item->riskAccepted = force && !info.blockers.isEmpty();
        remember(id, item->riskAccepted ? QStringLiteral("风险完成") : QStringLiteral("完成任务"));
    } else {
        item->completedOn = {};
        item->riskAccepted = false;
        remember(id, previous == QLatin1String("done") ? QStringLiteral("重开任务")
                       : status == QLatin1String("doing") ? QStringLiteral("标为进行中")
                                                          : QStringLiteral("标为未开始"));
    }
    normalize();
    const auto operation = item->riskAccepted ? QLatin1String("task.risk.complete")
        : previous == QLatin1String("done") && status != previous ? QLatin1String("task.reopen")
        : QLatin1String("task.status.change");
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=%1 result=success node_id=%2 previous=%3 status=%4")
               .arg(operation, id, logStatus(previous), logStatus(status));
    if (previouslyRiskAccepted && status != QLatin1String("done")) {
        qCInfo(projectLog).noquote()
            << QStringLiteral("operation=task.risk.clear result=success node_id=%1 reason=task_reopened").arg(id);
    }
    emit changed();
    return StatusResult::Ok;
}

bool Project::confirmMilestone(const QString &id, QString *error) {
    Node *item = node(id);
    const Analysis info = analysisOf(id);
    if (!item || item->kind != QLatin1String("milestone")) {
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=milestone.confirm result=rejected node_id=%1 reason=invalid_milestone").arg(id);
        return false;
    }
    if (!info.canConfirm) {
        if (error) {
            if (!info.blockers.isEmpty()) {
                const Node *blocker = node(info.blockers.first());
                *error = QStringLiteral("等待%1%2")
                             .arg(blocker ? blocker->title : info.blockers.first(),
                                  blocker && !blocker->owner.isEmpty() ? QStringLiteral(" · %1").arg(blocker->owner) : QString());
            } else {
                *error = QStringLiteral("还有未完成的归属任务。");
            }
        }
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=milestone.confirm result=rejected node_id=%1 reason=%2 blocker_count=%3")
                   .arg(id, info.blockers.isEmpty() ? QLatin1String("incomplete_members") : QLatin1String("blocked"),
                        QString::number(info.blockers.size()));
        return false;
    }
    const bool statusChanged = item->status != QLatin1String("confirmed");
    item->status = QStringLiteral("confirmed");
    remember(id, QStringLiteral("确认里程碑"));
    normalize();
    if (statusChanged) {
        qCInfo(projectLog).noquote()
            << QStringLiteral("operation=milestone.confirm result=success node_id=%1").arg(id);
    }
    emit changed();
    return true;
}

bool Project::recordFollowUp(const QString &id, const QString &result, const QDate &next, bool clearNext,
                             const QDate &effortDate, double effortDays, QString *error) {
    const auto reject = [&](QLatin1String reason, const QString &message = {}) {
        if (error && !message.isEmpty()) *error = message;
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=follow_up.record result=rejected node_id=%1 reason=%2").arg(id, reason);
        return false;
    };
    Node *item = node(id);
    if (!item) return reject(QLatin1String("node_not_found"));
    if (result.trimmed().isEmpty())
        return reject(QLatin1String("empty_result"), QStringLiteral("请填写本次跟进结果。"));
    if (!clearNext && !next.isValid())
        return reject(QLatin1String("missing_next_date"), QStringLiteral("请填写下次跟进日，或选择暂不安排。"));
    if (effortDays > 0 && !effortDate.isValid())
        return reject(QLatin1String("missing_effort_date"), QStringLiteral("填写投入天数时需要实际发生日。"));
    if (effortDays > 0 && std::abs(effortDays * 2 - std::round(effortDays * 2)) > 0.01)
        return reject(QLatin1String("invalid_effort_increment"), QStringLiteral("投入以 0.5 天为最小单位。"));
    remember(id, QStringLiteral("记录跟进：%1").arg(result.trimmed()));
    if (clearNext) {
        item->followUp = {};
        remember(id, QStringLiteral("下次跟进暂不安排"));
    } else if (item->followUp != next) {
        remember(id, QStringLiteral("下次跟进日从 %1 改为 %2").arg(dateText(item->followUp), dateText(next)));
        item->followUp = next;
    }
    if (effortDays > 0) {
        efforts_.push_back({id, effortDate, effortDays});
        remember(id, QStringLiteral("投入 %1 天（%2）").arg(QString::number(effortDays, 'f', 1), dateText(effortDate)));
    }
    normalize();
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=follow_up.record result=success node_id=%1").arg(id);
    if (effortDays > 0) {
        qCInfo(projectLog).noquote()
            << QStringLiteral("operation=effort.record result=success node_id=%1 days=%2")
                   .arg(id, QString::number(effortDays));
    }
    emit changed();
    return true;
}

void Project::remember(const QString &id, const QString &message) {
    Node *item = node(id);
    if (!item) return;
    item->history.push_back({message, QDateTime::currentDateTime()});
}

void Project::normalizeCommand(StateChanges &changes, const QString &prefix) {
    QHash<QString, NodeState> previous;
    for (auto &item : nodes_) {
        const NodeState current{item.status, item.riskAccepted};
        previous.insert(item.id, current);
        // Preserve later edits to fields that the previous application of this command changed.
        const auto change = changes.constFind(item.id);
        if (change != changes.cend() && current == change->second) {
            item.status = change->first.first;
            item.riskAccepted = change->first.second;
        }
    }
    normalize(&previous);

    changes.clear();
    for (const auto &item : nodes_) {
        const NodeState after{item.status, item.riskAccepted};
        const NodeState before = previous.value(item.id);
        if (before == after) continue;
        changes.insert(item.id, qMakePair(before, after));
        if (prefix.isEmpty()) continue;
        if (before.first != after.first)
            remember(item.id, prefix + QStringLiteral("状态变更：%1").arg(statusLabel(item.id)));
        if (before.second != after.second)
            remember(item.id, prefix + (after.second ? QStringLiteral("恢复风险标记") : QStringLiteral("解除风险标记")));
    }
}

void Project::normalize(const QHash<QString, NodeState> *beforeCommand) {
    rebuild();
    for (auto &item : nodes_) {
        const Analysis info = analysis_.value(item.id);
        const NodeState before = beforeCommand ? beforeCommand->value(item.id) : NodeState{item.status, item.riskAccepted};
        if (item.kind == QLatin1String("milestone") && item.status == QLatin1String("confirmed") && !info.canConfirm) {
            item.status = QStringLiteral("pending");
            item.history.push_back({QStringLiteral("里程碑退回待确认"), QDateTime::currentDateTime()});
        }
        if (item.riskAccepted && (info.blockers.isEmpty() || info.status != QLatin1String("done"))) {
            item.riskAccepted = false;
            item.history.push_back({QStringLiteral("风险标记解除"), QDateTime::currentDateTime()});
        }
        if (item.kind == QLatin1String("milestone") && before.first == QLatin1String("confirmed") &&
            item.status == QLatin1String("pending")) {
            const auto reason = !info.blockers.isEmpty() ? QLatin1String("blocked")
                : !info.canConfirm ? QLatin1String("confirmation_requirements_unmet") : QLatin1String("command_replay");
            qCInfo(projectLog).noquote()
                << QStringLiteral("operation=milestone.revert result=success node_id=%1 reason=%2")
                       .arg(item.id, reason);
        }
        if (before.second && !item.riskAccepted) {
            const auto reason = info.blockers.isEmpty() ? QLatin1String("blockers_cleared")
                : info.status != QLatin1String("done") ? QLatin1String("task_not_done") : QLatin1String("command_replay");
            qCInfo(projectLog).noquote()
                << QStringLiteral("operation=task.risk.clear result=success node_id=%1 reason=%2")
                       .arg(item.id, reason);
        }
    }
    rebuild();
}

void Project::rebuild() {
    analysis_.clear();
    conflictEdges_.clear();
    QHash<QString, QStringList> incoming;
    QHash<QString, QStringList> children;
    for (const auto &item : nodes_) incoming.insert(item.id, {});
    for (const auto &item : nodes_) {
        if (!item.archived && !item.parentId.isEmpty()) children[item.parentId].push_back(item.id);
    }
    for (const auto &edge : edges_) incoming[edge.second].push_back(edge.first);

    for (const auto &edge : edges_) {
        const Node *from = node(edge.first);
        const Node *to = node(edge.second);
        if (!from || !to || !from->endDate.isValid() || !to->endDate.isValid()) continue;
        if (from->endDate > to->endDate) conflictEdges_.insert(pairKey(edge.first, edge.second));
    }

    QHash<QString, int> state;
    std::function<Analysis(const QString &)> evaluate = [&](const QString &id) {
        if (state.value(id) == 2) return analysis_.value(id);
        if (state.value(id) == 1) return Analysis{};
        state[id] = 1;
        const Node *item = node(id);
        Analysis info;
        if (!item) return info;
        info.children = children.value(id);
        info.leaf = info.children.isEmpty();
        QStringList progressIds;
        if (item->kind == QLatin1String("milestone")) {
            for (const auto &other : nodes_) {
                if (other.archived || other.milestoneId != id || other.kind != QLatin1String("task")) continue;
                if (!children.value(other.id).isEmpty()) continue;
                progressIds.push_back(other.id);
            }
        } else {
            progressIds = info.children;
        }
        if (item->kind == QLatin1String("milestone")) info.members = progressIds;
        int finished = 0;
        bool anyStarted = false;
        for (const QString &child : progressIds) {
            const Analysis childInfo = evaluate(child);
            if (doneStatus(childInfo.status)) ++finished;
            if (childInfo.status != QLatin1String("todo")) anyStarted = true;
        }
        info.done = finished;
        info.total = progressIds.size();
        for (const QString &before : incoming.value(id)) {
            if (!doneStatus(evaluate(before).status)) info.blockers.push_back(before);
        }
        info.canConfirm = item->kind == QLatin1String("milestone") && !item->archived && info.done == info.total && info.blockers.isEmpty();
        if (item->kind == QLatin1String("milestone"))
            info.status = item->status == QLatin1String("confirmed") && info.canConfirm ? QStringLiteral("confirmed") : QStringLiteral("pending");
        else if (!info.leaf) {
            if (info.done == info.total) info.status = QStringLiteral("done");
            else if (anyStarted) info.status = QStringLiteral("doing");
            else info.status = QStringLiteral("todo");
        } else {
            info.status = item->status;
        }
        info.overdue = !item->archived && item->endDate.isValid() && item->endDate < today_ && !doneStatus(info.status);
        info.conflict = false;
        for (const QString &edge : conflictEdges_) {
            const QStringList parts = edge.split(QLatin1Char('>'));
            if (parts.size() == 2 && (parts[0] == id || parts[1] == id)) info.conflict = true;
        }
        info.derivedRisk = !info.leaf;
        info.risk = !item->archived && info.status == QLatin1String("done") && !info.blockers.isEmpty() &&
                    (!info.leaf || item->riskAccepted);
        analysis_.insert(id, info);
        state[id] = 2;
        return info;
    };
    for (const auto &item : nodes_) evaluate(item.id);

    QHash<QString, QStringList> sources;
    for (int pass = 0; pass < nodes_.size(); ++pass) {
        for (const auto &edge : edges_) {
            if (analysis_.value(edge.first).risk && !sources[edge.second].contains(edge.first))
                sources[edge.second].push_back(edge.first);
            for (const QString &source : sources.value(edge.first))
                if (!sources[edge.second].contains(source)) sources[edge.second].push_back(source);
        }
    }
    for (auto it = sources.cbegin(); it != sources.cend(); ++it) {
        Analysis info = analysis_.value(it.key());
        info.riskSources = it.value();
        analysis_.insert(it.key(), info);
    }
}
