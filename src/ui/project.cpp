#include "project.hpp"

#include "theme.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

bool doneStatus(const QString &status) {
    return status == QLatin1String("done") || status == QLatin1String("confirmed");
}

QString pairKey(const QString &from, const QString &to) {
    return from + QLatin1Char('>') + to;
}

}  // namespace

Project::Project(QObject *parent) : QObject(parent) {
    loadSample();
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
         {}, {}, {}, QStringLiteral("task"), QStringLiteral("todo"), {}, {}, {}, {}, {}, false, false, {}});
    add({QStringLiteral("T-CHECK"), QStringLiteral("核对交付清单"), QStringLiteral("release"), QStringLiteral("陈晨"),
         {}, QStringLiteral("T-PACK"), QStringLiteral("M-RELEASE"), QStringLiteral("task"), QStringLiteral("done"),
         day(-3), {}, day(-3), {}, day(-4), false, false, {}});
    add({QStringLiteral("T-ROLL"), QStringLiteral("验证回滚步骤"), QStringLiteral("release"), QStringLiteral("李明"),
         {}, QStringLiteral("T-PACK"), QStringLiteral("M-RELEASE"), QStringLiteral("task"), QStringLiteral("done"),
         day(-2), {}, day(-2), {}, day(-2), false, false, {}});
    add({QStringLiteral("T-NOTE"), QStringLiteral("整理发布说明"), QStringLiteral("release"), QStringLiteral("周岚"),
         {}, QStringLiteral("T-PACK"), QStringLiteral("M-RELEASE"), QStringLiteral("task"), QStringLiteral("done"),
         day(-1), {}, day(-1), {}, day(-1), false, false, {}});
    add({QStringLiteral("M-RELEASE"), QStringLiteral("发布验收"), QStringLiteral("release"), QStringLiteral("周岚"),
         {}, {}, {}, QStringLiteral("milestone"), QStringLiteral("pending"), day(1), {}, day(1), {}, {}, false, false, {}});
    add({QStringLiteral("T-LAUNCH"), QStringLiteral("上线准备"), QStringLiteral("release"), QStringLiteral("李明"),
         {}, {}, {}, QStringLiteral("task"), QStringLiteral("todo"), day(2), {}, day(2), {}, {}, false, false, {}});
    add({QStringLiteral("M-SIGN"), QStringLiteral("客户签收"), QStringLiteral("release"), QStringLiteral("周岚"),
         {}, {}, {}, QStringLiteral("milestone"), QStringLiteral("pending"), day(4), {}, day(4), {}, {}, false, false, {}});
    add({QStringLiteral("T-MATERIAL"), QStringLiteral("提交评审材料"), QStringLiteral("platform"), QStringLiteral("王宇"),
         {}, {}, {}, QStringLiteral("task"), QStringLiteral("done"), day(-3), {}, day(-3), {}, day(-3), false, false, {}});
    add({QStringLiteral("T-SEC"), QStringLiteral("安全评审"), QStringLiteral("platform"), QStringLiteral("王宇"),
         {}, {}, {}, QStringLiteral("task"), QStringLiteral("doing"), day(-2), {}, day(-1), day(-1), {}, false, false, {}});

    edges_ = {{QStringLiteral("T-MATERIAL"), QStringLiteral("T-SEC")},
              {QStringLiteral("T-SEC"), QStringLiteral("M-RELEASE")},
              {QStringLiteral("M-RELEASE"), QStringLiteral("T-LAUNCH")},
              {QStringLiteral("T-LAUNCH"), QStringLiteral("M-SIGN")}};
    selectedId_ = QStringLiteral("M-RELEASE");
    rebuild();
}

void Project::reset() {
    loadSample();
    emit changed();
    emit selectionChanged(selectedId_);
}

QString Project::scopeTitle() const {
    if (scope_ == QLatin1String("all")) return QStringLiteral("总图");
    return planName(scope_);
}

void Project::setScope(const QString &scope) {
    if (scope_ == scope) return;
    scope_ = scope;
    emit changed();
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
    if (item.archived) return false;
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
        if (!item.parentId.isEmpty() && folded(item.parentId) && !blockingChildren.contains(item.id)) continue;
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
    const qreal col = 280;
    const qreal row = 156;
    if (scope == QLatin1String("all")) {
        const QHash<QString, QPointF> placed = {
            {QStringLiteral("T-PACK"), {48, 72}},
            {QStringLiteral("T-CHECK"), {328, 72}},
            {QStringLiteral("T-ROLL"), {328, 72 + row}},
            {QStringLiteral("T-NOTE"), {328, 72 + row * 2}},
            {QStringLiteral("M-RELEASE"), {48, 72 + row * 3 + 24}},
            {QStringLiteral("T-LAUNCH"), {48 + col, 72 + row * 3 + 24}},
            {QStringLiteral("M-SIGN"), {48 + col * 2, 72 + row * 3 + 24}},
            {QStringLiteral("T-MATERIAL"), {980, 72}},
            {QStringLiteral("T-SEC"), {980 + col, 72}},
        };
        return placed.value(id, QPointF(48, 72));
    }
    if (scope == QLatin1String("release")) {
        const QHash<QString, QPointF> placed = {
            {QStringLiteral("T-PACK"), {36, 28}},
            {QStringLiteral("T-CHECK"), {316, 28}},
            {QStringLiteral("T-ROLL"), {316, 28 + row}},
            {QStringLiteral("T-NOTE"), {316, 28 + row * 2}},
            {QStringLiteral("T-SEC"), {36, 220}},
            {QStringLiteral("M-RELEASE"), {36 + col, 220}},
            {QStringLiteral("T-LAUNCH"), {36 + col * 2, 220}},
            {QStringLiteral("M-SIGN"), {36 + col * 3, 220}},
        };
        return placed.value(id, QPointF(36, 220));
    }
    const QHash<QString, QPointF> placed = {
        {QStringLiteral("T-MATERIAL"), {48, 160}},
        {QStringLiteral("T-SEC"), {48 + col, 160}},
        {QStringLiteral("M-RELEASE"), {48 + col * 2, 160}},
    };
    return placed.value(id, QPointF(48, 160));
}

void Project::setPosition(const QString &scope, const QString &id, const QPointF &pos) {
    positions_.insert(layoutKey(scope, id), pos);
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
    QSet<QString> ids;
    for (const QString &id : canvasIds(scope)) ids.insert(id);
    if (scope != QLatin1String("all")) {
        for (const auto &item : nodes_)
            if (item.planId == scope && !item.archived) ids.insert(item.id);
    }
    QVector<QString> ordered;
    for (const QString &id : ids) {
        const Node *item = node(id);
        if (item && (item->startDate.isValid() || item->endDate.isValid() || item->originalDue.isValid())) ordered.push_back(id);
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
    for (const auto &item : nodes_) {
        if (item.archived) continue;
        if (!item.parentId.isEmpty()) edges.push_back({item.id, item.parentId});
        const bool leaf = analysisOf(item.id).leaf && item.kind == QLatin1String("task");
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
    Node *item = node(id);
    if (!item) return false;
    if (edit.title.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("名称不能为空。");
        return false;
    }
    if (edit.startDate.isValid() && edit.endDate.isValid() && edit.startDate > edit.endDate) {
        if (error) *error = QStringLiteral("起始日期不能晚于终止日期。");
        return false;
    }
    if (edit.milestoneEditable && edit.milestoneId != item->milestoneId) {
        QStringList cycle;
        if (introducesCycle(constraintEdges(id, edit.milestoneId), &cycle)) {
            QStringList names;
            for (const QString &step : cycle) names << (node(step) ? node(step)->title : step);
            if (error) *error = QStringLiteral("所属里程碑会形成循环：%1。改动未保存。").arg(names.join(QStringLiteral(" → ")));
            return false;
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
    emit changed();
    return true;
}

bool Project::addEdge(const QString &from, const QString &to, QString *error) {
    if (from.isEmpty() || to.isEmpty()) {
        if (error) *error = QStringLiteral("请选择前置节点和后续节点。");
        return false;
    }
    const Node *source = node(from);
    const Node *target = node(to);
    if (!source || !target || source->archived || target->archived) {
        if (error) *error = QStringLiteral("请选择有效的前置节点和后续节点。");
        return false;
    }
    if (from == to) {
        if (error) *error = QStringLiteral("节点不能依赖自己。");
        return false;
    }
    for (const auto &edge : edges_) {
        if (edge.first == from && edge.second == to) {
            if (error) *error = QStringLiteral("这条依赖已经存在。");
            return false;
        }
    }
    auto edges = constraintEdges({}, {});
    edges.push_back({from, to});
    QStringList cycle;
    if (introducesCycle(edges, &cycle)) {
        QStringList names;
        for (const QString &step : cycle) names << (node(step) ? node(step)->title : step);
        if (error) *error = QStringLiteral("这条依赖会形成循环：%1。原有依赖未改动。").arg(names.join(QStringLiteral(" → ")));
        return false;
    }
    edges_.push_back({from, to});
    remember(to, QStringLiteral("新增依赖：%1 → %2").arg(source->title, target->title));
    normalize();
    emit changed();
    return true;
}

bool Project::removeEdge(const QString &from, const QString &to, QString *error) {
    const auto edge = std::find(edges_.begin(), edges_.end(), qMakePair(from, to));
    if (edge == edges_.end()) {
        if (error) *error = QStringLiteral("这条依赖已不存在。");
        return false;
    }
    const Node *source = node(from);
    const Node *target = node(to);
    edges_.erase(edge);
    remember(to, QStringLiteral("删除依赖：%1 → %2").arg(source ? source->title : from, target ? target->title : to));
    normalize();
    emit changed();
    return true;
}

Project::StatusResult Project::setStatus(const QString &id, const QString &status, bool force, QStringList *blockers, QString *error) {
    Node *item = node(id);
    if (!item) return StatusResult::Rejected;
    const Analysis info = analysisOf(id);
    if (item->kind == QLatin1String("milestone") || !info.leaf) {
        if (error) *error = QStringLiteral("由子任务汇总。");
        return StatusResult::Rejected;
    }
    if (status == QLatin1String("done") && !info.blockers.isEmpty() && !force) {
        if (blockers) *blockers = info.blockers;
        return StatusResult::Blocked;
    }
    const QString previous = item->status;
    if (previous == status && !(status == QLatin1String("done") && force && !item->riskAccepted)) return StatusResult::Ok;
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
    emit changed();
    return StatusResult::Ok;
}

bool Project::confirmMilestone(const QString &id, QString *error) {
    Node *item = node(id);
    const Analysis info = analysisOf(id);
    if (!item || item->kind != QLatin1String("milestone")) return false;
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
        return false;
    }
    item->status = QStringLiteral("confirmed");
    remember(id, QStringLiteral("确认里程碑"));
    normalize();
    emit changed();
    return true;
}

bool Project::recordFollowUp(const QString &id, const QString &result, const QDate &next, bool clearNext,
                             const QDate &effortDate, double effortDays, QString *error) {
    Node *item = node(id);
    if (!item) return false;
    if (result.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("请填写本次跟进结果。");
        return false;
    }
    if (!clearNext && !next.isValid()) {
        if (error) *error = QStringLiteral("请填写下次跟进日，或选择暂不安排。");
        return false;
    }
    if (effortDays > 0 && !effortDate.isValid()) {
        if (error) *error = QStringLiteral("填写投入天数时需要实际发生日。");
        return false;
    }
    if (effortDays > 0 && std::abs(effortDays * 2 - std::round(effortDays * 2)) > 0.01) {
        if (error) *error = QStringLiteral("投入以 0.5 天为最小单位。");
        return false;
    }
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
    emit changed();
    return true;
}

void Project::remember(const QString &id, const QString &message) {
    Node *item = node(id);
    if (!item) return;
    item->history.push_back({message, QDateTime::currentDateTime()});
}

void Project::normalize() {
    rebuild();
    for (auto &item : nodes_) {
        const Analysis info = analysis_.value(item.id);
        if (item.kind == QLatin1String("milestone") && item.status == QLatin1String("confirmed") && !info.canConfirm) {
            item.status = QStringLiteral("pending");
            item.history.push_back({QStringLiteral("里程碑退回待确认"), QDateTime::currentDateTime()});
        }
        if (item.riskAccepted && (info.blockers.isEmpty() || info.status != QLatin1String("done"))) {
            item.riskAccepted = false;
            item.history.push_back({QStringLiteral("风险标记解除"), QDateTime::currentDateTime()});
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
