#include "project.hpp"

#include <chrono>
#include <QLoggingCategory>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

Q_LOGGING_CATEGORY(projectLog, "roadmap.project")

roadmap::Date date(const QDate &value) {
    return {value.year(), value.month(), value.day()};
}

roadmap::HistoryValue dateValue(const QDate &value) {
    if (!value.isValid()) return {};
    return date(value);
}

roadmap::Status statusValue(const QString &status) {
    if (status == QLatin1String("done")) return roadmap::Status::Done;
    if (status == QLatin1String("doing")) return roadmap::Status::Doing;
    return roadmap::Status::Todo;
}

bool doneStatus(const QString &status) {
    return status == QLatin1String("done");
}

QString pairKey(const QString &from, const QString &to) {
    return from + QLatin1Char('>') + to;
}

QString logStatus(const QString &status) {
    if (status == QLatin1String("todo") || status == QLatin1String("doing") || status == QLatin1String("done"))
        return status;
    return QStringLiteral("other");
}

using Edge = QPair<QString, QString>;

// Expand only for analysis and validation. The stored edges remain the user's explicit dependencies.
QVector<Edge> waitingEdges(const QVector<Project::Node> &tasks, const QVector<Edge> &edges) {
    QHash<QString, QStringList> children;
    for (const auto &item : tasks)
        if (!item.archived && !item.parentId.isEmpty()) children[item.parentId].append(item.id);
    QVector<Edge> result = edges;
    QSet<Edge> seen(edges.cbegin(), edges.cend());
    for (int i = 0; i < result.size(); ++i) {
        const auto edge = result.at(i);
        for (const auto &child : children.value(edge.second)) {
            const Edge inherited{edge.first, child};
            if (seen.contains(inherited)) continue;
            seen.insert(inherited);
            result.append(inherited);
        }
    }
    return result;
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
    lastCanvas_.clear();
    selections_.clear();
    positions_.clear();

    const auto day = [this](int offset) { return today_.addDays(offset); };
    auto add = [this](Node node) { nodes_.push_back(std::move(node)); };

    add({QStringLiteral("T-PACK"), QStringLiteral("发布准备"), QStringLiteral("release"), QStringLiteral("陈晨"),
         {}, {}, {}, QStringLiteral("todo"), {}, day(-7), {}, {}, {}, false, false, {}});
    add({QStringLiteral("T-CHECK"), QStringLiteral("核对交付清单"), QStringLiteral("release"), QStringLiteral("陈晨"),
         {}, QStringLiteral("T-PACK"), false, QStringLiteral("done"),
         day(-3), day(-7), day(-3), {}, day(-4), false, false, {}});
    add({QStringLiteral("T-ROLL"), QStringLiteral("验证回滚步骤"), QStringLiteral("release"), QStringLiteral("李明"),
         {}, QStringLiteral("T-PACK"), false, QStringLiteral("done"),
         day(-2), day(-2), day(-2), {}, day(-2), false, false, {}});
    add({QStringLiteral("T-NOTE"), QStringLiteral("整理发布说明"), QStringLiteral("release"), QStringLiteral("周岚"),
         {}, QStringLiteral("T-PACK"), false, QStringLiteral("done"),
         day(-1), {}, day(-1), {}, day(-1), false, false, {}});
    add({QStringLiteral("M-RELEASE"), QStringLiteral("发布验收"), QStringLiteral("release"), QStringLiteral("周岚"),
         {}, {}, true, QStringLiteral("todo"), day(1), {}, day(1), {}, {}, false, false, {}});
    add({QStringLiteral("T-LAUNCH"), QStringLiteral("上线准备"), QStringLiteral("release"), QStringLiteral("李明"),
         {}, {}, {}, QStringLiteral("todo"), day(2), day(1), day(2), {}, {}, false, false, {}});
    add({QStringLiteral("M-SIGN"), QStringLiteral("客户签收"), QStringLiteral("release"), QStringLiteral("周岚"),
         {}, {}, true, QStringLiteral("todo"), day(4), {}, day(4), {}, {}, false, false, {}});
    add({QStringLiteral("T-MATERIAL"), QStringLiteral("提交评审材料"), QStringLiteral("platform"), QStringLiteral("王宇"),
         {}, {}, {}, QStringLiteral("done"), day(-3), day(-5), day(-3), {}, day(-3), false, false, {}});
    add({QStringLiteral("T-SEC"), QStringLiteral("安全评审"), QStringLiteral("platform"), QStringLiteral("王宇"),
         {}, {}, {}, QStringLiteral("doing"), day(-2), day(-2), day(-1), day(-1), {}, false, false, {}});

    edges_ = {{QStringLiteral("T-MATERIAL"), QStringLiteral("T-SEC")},
              {QStringLiteral("T-CHECK"), QStringLiteral("M-RELEASE")},
              {QStringLiteral("M-RELEASE"), QStringLiteral("T-LAUNCH")},
              {QStringLiteral("T-LAUNCH"), QStringLiteral("M-SIGN")}};
    inspectedId_.clear();
    const auto selected = QStringLiteral("M-RELEASE");
    selections_.insert(scope_, {selected, {selected}});
    reindex();
    rebuild();
}

void Project::reset() {
    commands_.clear();
    commandIndex_ = 0;
    emit undoStateChanged();
    loadSample();
    qCInfo(projectLog) << "operation=project.reset result=success";
    emit changed();
    emit selectionChanged(selectedId());
}

QString Project::scopeTitle() const {
    return planName(scope_);
}

bool Project::hasScope(const QString &scope) const {
    return index_.planNames.contains(scope);
}

void Project::setScope(const QString &scope) {
    if (hasScope(scope)) setCanvas(lastCanvas_.value(scope, scope));
}

void Project::setCanvas(const QString &target) {
    if (target == canvas()) return;
    const Node *owner = node(target);
    if (owner ? owner->archived : !hasScope(target)) return;
    scope_ = owner ? owner->planId : target;
    lastCanvas_.insert(scope_, target);
    inspectedId_.clear();
    emit changed();
    emit selectionChanged(selectedId());
}

QString Project::canvasOf(const QString &id) const {
    const Node *item = node(id);
    if (!item) return {};
    return item->containingCanvas();
}

QString Project::path(const QString &id) const {
    if (hasScope(id)) return planName(id);
    const auto *item = node(id);
    if (!item) return {};
    QStringList parts;
    const QString plan = planName(item->planId);
    for (; item; item = node(item->parentId)) parts.prepend(item->title);
    parts.prepend(plan);
    return parts.join(QStringLiteral(" / "));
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
    index_.planNames.insert(id, title);
    if (scope_.isEmpty()) scope_ = id;
    qCInfo(projectLog).noquote() << QStringLiteral("operation=plan.create result=success plan_id=%1").arg(id);
    emit changed();
    return id;
}

void Project::replaceWith(Project &&project) {
    title_ = std::move(project.title_);
    today_ = project.today_;
    scope_ = std::move(project.scope_);
    inspectedId_.clear();
    plans_ = std::move(project.plans_);
    nodes_ = std::move(project.nodes_);
    edges_ = std::move(project.edges_);
    efforts_ = std::move(project.efforts_);
    index_ = std::move(project.index_);
    lastCanvas_ = std::move(project.lastCanvas_);
    selections_ = std::move(project.selections_);
    positions_ = std::move(project.positions_);
    analysis_ = std::move(project.analysis_);
    conflictEdges_ = std::move(project.conflictEdges_);
    commands_.clear();
    commandIndex_ = 0;
    emit undoStateChanged();
    emit changed();
    emit selectionChanged(selectedId());
}

void Project::inspectTask(const QString &id) {
    if (id.isEmpty() || visibleOnCanvas(canvas(), id)) {
        setSelectedId(id);
        return;
    }
    previewTask(id);
}

// Browsing a parent preserves the canvas selection even if its card is visible.
void Project::previewTask(const QString &id) {
    const auto *task = node(id);
    if (!task || task->archived || task->planId != scope_ || inspectedId_ == id) return;
    inspectedId_ = id;
    emit selectionChanged(selectedId());
}

void Project::setSelectedId(const QString &id) {
    if (!id.isEmpty() && !visibleOnCanvas(canvas(), id)) return;
    setSelection(id.isEmpty() ? Selection{} : Selection{id, {id}});
}

void Project::setSelection(Selection next) {
    const auto layer = canvas();
    for (auto it = next.ids.begin(); it != next.ids.end();) {
        if (visibleOnCanvas(layer, *it)) ++it;
        else it = next.ids.erase(it);
    }
    if (!next.ids.contains(next.primary))
        next.primary = next.ids.isEmpty() ? QString() : *std::min_element(next.ids.cbegin(), next.ids.cend());
    const auto current = selection();
    if (inspectedId_.isEmpty() && current.primary == next.primary && current.ids == next.ids) return;
    inspectedId_.clear();
    if (next.ids.isEmpty()) selections_.remove(layer);
    else selections_.insert(layer, std::move(next));
    emit selectionChanged(selectedId());
}

void Project::forgetSelection(const QString &layer, const QString &id) {
    if (inspectedId_ == id) inspectedId_.clear();
    auto it = selections_.find(layer);
    if (it == selections_.end() || !it->ids.remove(id)) return;
    if (it->ids.isEmpty()) selections_.erase(it);
    else if (it->primary == id) it->primary = *std::min_element(it->ids.cbegin(), it->ids.cend());
}

void Project::reindex() {
    index_ = {};
    for (const auto &plan : std::as_const(plans_)) index_.planNames.insert(plan.first, plan.second);
    index_.rows.reserve(nodes_.size());
    for (int row = 0; row < nodes_.size(); ++row) {
        const auto &item = nodes_.at(row);
        index_.rows.insert(item.id, row);
        if (!item.archived) index_.children[item.containingCanvas()].append(item.id);
    }
    for (const auto &edge : std::as_const(edges_)) {
        index_.successors[edge.first].append(edge.second);
        index_.predecessors[edge.second].append(edge.first);
    }
}

const Project::Node *Project::node(const QString &id) const {
    const int row = index_.rows.value(id, -1);
    return row < 0 ? nullptr : &nodes_.at(row);
}

Project::Node *Project::node(const QString &id) {
    const int row = index_.rows.value(id, -1);
    return row < 0 ? nullptr : &nodes_[row];
}

Project::Analysis Project::analysisOf(const QString &id) const {
    return analysis_.value(id);
}

QString Project::planName(const QString &planId) const {
    return index_.planNames.value(planId, planId);
}

QString Project::statusLabel(const QString &id) const {
    const Analysis info = analysisOf(id);
    const Node *item = node(id);
    if (!item) return {};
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
    for (const Node *task = &item; task; task = node(task->parentId))
        if (task->id == scope) return true;
    return false;
}

QString Project::layoutKey(const QString &scope, const QString &id) const {
    return scope + QLatin1Char('|') + id;
}

QVector<QString> Project::canvasIds(const QString &scope) const {
    return index_.children.value(scope);
}

bool Project::isExternal(const QString &scope, const QString &id) const {
    return canvasOf(id) != scope;
}

bool Project::visibleOnCanvas(const QString &scope, const QString &id) const {
    const auto *item = node(id);
    return item && !item->archived && !isExternal(scope, id);
}

QPointF Project::position(const QString &scope, const QString &id) const {
    const auto saved = positions_.constFind(layoutKey(scope, id));
    return saved == positions_.cend() ? defaultPosition(scope, id) : saved.value();
}

QPointF Project::defaultPosition(const QString &scope, const QString &id) const {
    const QPointF fallback = scope == QLatin1String("release") ? QPointF(36, 220) : QPointF(48, 160);
    return samplePosition(scope, id).value_or(fallback);
}

std::optional<QPointF> Project::samplePosition(const QString &scope, const QString &id) const {
    static const QHash<QString, QPointF> release = {
        {QStringLiteral("M-RELEASE"), {325, 122}},
        {QStringLiteral("T-LAUNCH"), {573, 269}}, {QStringLiteral("M-SIGN"), {561, 431}},
        {QStringLiteral("T-PACK"), {57, 180}},
    };
    static const QHash<QString, QPointF> pack = {
        {QStringLiteral("T-CHECK"), {57, 135}}, {QStringLiteral("T-ROLL"), {320, 135}},
        {QStringLiteral("T-NOTE"), {583, 135}},
    };
    static const QHash<QString, QPointF> platform = {
        {QStringLiteral("T-MATERIAL"), {56, 192}}, {QStringLiteral("T-SEC"), {309, 181}},
    };
    const auto *positions = scope == QLatin1String("release") ? &release
                            : scope == QLatin1String("T-PACK") ? &pack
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
    const QString previousCanvas = canvas();
    const auto previousSelection = selection();
    const auto previousInspection = inspectedId();
    const auto action = undoing ? QLatin1String("project.undo") : QLatin1String("project.redo");
    const auto operation = QLatin1String(command.operation);
    const QString context = command.context;
    if (const char *reason = validateRelations(error) ? command.replay(undoing, error) : "invalid_relations") {
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=%1 result=rejected command=%2 %3 reason=%4")
                   .arg(action, operation, context, QLatin1String(reason));
        return false;
    }
    commandIndex_ += undoing ? -1 : 1;
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=%1 result=success command=%2 %3").arg(action, operation, context);
    emit changed();
    if (canvas() != previousCanvas || inspectedId() != previousInspection || selection().ids != previousSelection.ids)
        emit selectionChanged(selectedId());
    emit undoStateChanged();
    return true;
}

void Project::copyGraphTo(Project &preview) const {
    preview.today_ = today_;
    preview.plans_ = plans_;
    preview.nodes_ = nodes_;
    preview.edges_ = edges_;
    preview.index_ = index_;
}

Project::DependencyRejection Project::checkBranchMove(const QString &id, const QString &target) const {
    Project preview;
    copyGraphTo(preview);
    return preview.reparent(id, target);
}

Project::DependencyRejection Project::reparent(const QString &id, const QString &target) {
    auto *item = node(id);
    const auto *owner = node(target);
    if (!item || item->archived || (owner ? owner->archived : !hasScope(target)))
        return {"invalid_target", QStringLiteral("任务或目标画布不存在或已归档。")};
    if ((owner ? owner->planId : target) != item->planId)
        return {"cross_plan", QStringLiteral("不能跨计划移动任务：%1 → %2。").arg(path(id), path(target))};
    if (owner && inScope(*owner, id))
        return {"descendant", QStringLiteral("不能将任务移入自身或后代：%1 → %2。").arg(path(id), path(target))};
    if (item->containingCanvas() == target)
        return {"same_canvas", QStringLiteral("任务已在该画布中。")};

    const QString oldParent = item->parentId;
    item->parentId = owner ? target : QString();
    if (const auto conflict = checkRelations(edges_)) {
        item->parentId = oldParent;
        return conflict;
    }
    reindex();
    return {};
}

std::optional<Project::SplitImpact> Project::splitImpact(const QString &parentId, const QString &movingId) const {
    const auto *target = node(parentId);
    if (!target || target->archived) return std::nullopt;
    const auto parent = analysisOf(parentId);
    if (!parent.leaf || !doneStatus(parent.status)) return std::nullopt;

    // Reuse progress and dependency analysis without recording a command or changing the live project.
    Project preview;
    copyGraphTo(preview);
    if (movingId.isEmpty()) {
        // A new first child always gives its parent the child's initial status.
        preview.node(parentId)->status = QStringLiteral("todo");
    } else if (preview.reparent(movingId, parentId)) return std::nullopt;
    preview.rebuild();
    SplitImpact impact;
    impact.parentStatus = preview.analysisOf(parentId).status;
    for (const auto &item : nodes_) {
        if (item.archived) continue;
        const auto after = preview.analysisOf(item.id);
        const auto before = analysisOf(item.id).blockers;
        for (const auto &blocker : after.blockers) {
            if (before.contains(blocker)) continue;
            if (doneStatus(after.status)) impact.completed << item.id;
            else impact.waiting << item.id;
            break;
        }
    }
    return impact;
}

bool Project::moveBranch(const QString &id, const QString &destinationCanvas, const QPointF &targetPosition,
                         QString *error, std::optional<ListMoveState> listState) {
    const QString sourceCanvas = canvasOf(id);
    const QPointF sourcePosition = position(sourceCanvas, id);
    const QString context = QStringLiteral("node_id=%1 from_id=%2 to_id=%3").arg(id, sourceCanvas, destinationCanvas);
    auto apply = [this, id, fromList = listState.has_value(), changes = StateChanges{}](const QString &target, const QPointF &point,
                                                     Replay replay, QString *failure) mutable -> const char * {
        const QString previous = canvasOf(id);
        if (const auto rejection = reparent(id, target)) {
            if (failure) *failure = rejection.message;
            return rejection.reason;
        }
        const auto *item = node(id);
        positions_.remove(layoutKey(previous, id));
        setPosition(target, id, point);
        remember(id, Event::Moved, replay, location(previous), location(target));
        normalizeCommand(changes, replay);
        forgetSelection(previous, id);
        scope_ = item->planId;
        // A list move can affect a different layer from the one open in the graph.
        if (!fromList) lastCanvas_.insert(scope_, target);
        if (canvas() == target) {
            inspectedId_.clear();
            selections_.insert(target, {id, {id}});
        } else {
            inspectedId_ = id;
        }
        return nullptr;
    };
    if (const char *reason = apply(destinationCanvas, targetPosition, {}, error)) {
        qCWarning(projectLog).noquote() << QStringLiteral("operation=branch.move result=rejected %1 reason=%2")
                                              .arg(context, QLatin1String(reason));
        return false;
    }
    recordCommand(QStringLiteral("移动任务分支"), "branch.move", context,
                  [this, apply = std::move(apply), sourceCanvas, sourcePosition, destinationCanvas, targetPosition,
                   listState = std::move(listState)](bool undoing, QString *failure) mutable {
        const auto *reason = undoing ? apply(sourceCanvas, sourcePosition, Replay::Undo, failure)
                                    : apply(destinationCanvas, targetPosition, Replay::Redo, failure);
        if (!reason && listState) emit listMoveReplayed(undoing ? listState->before : listState->after);
        return reason;
    });
    qCInfo(projectLog).noquote() << QStringLiteral("operation=branch.move result=success %1").arg(context);
    emit changed();
    emit selectionChanged(selectedId());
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

QVector<QString> Project::search(const QString &query, const QString &plan) const {
    const QString term = query.trimmed();
    QVector<QString> matches;
    if (term.isEmpty() || !hasScope(plan)) return matches;
    for (const auto &item : nodes_) {
        if (item.archived || item.planId != plan) continue;
        if (item.title.contains(term, Qt::CaseInsensitive) || item.notes.contains(term, Qt::CaseInsensitive) ||
            item.owner.contains(term, Qt::CaseInsensitive)) matches.append(item.id);
    }
    return matches;
}

QStringList Project::explicitNeighbors(const QString &id) const {
    return predecessors(id) + successors(id);
}

QStringList Project::predecessors(const QString &id) const {
    return index_.predecessors.value(id);
}

QVector<QPair<QString, QString>> Project::inheritedPredecessors(const QString &id) const {
    QVector<QPair<QString, QString>> sources;
    const auto *task = node(id);
    while (task && !task->parentId.isEmpty()) {
        for (const auto &from : predecessors(task->parentId)) sources.append({from, task->parentId});
        task = node(task->parentId);
    }
    return sources;
}

QStringList Project::successors(const QString &id) const {
    return index_.successors.value(id);
}

bool Project::edgeConflict(const QString &from, const QString &to) const {
    return conflictEdges_.contains(pairKey(from, to));
}

std::vector<roadmap::FollowUp> Project::followUps(const QString &scope) const {
    using Group = roadmap::FollowUpGroup;
    using Reason = roadmap::FollowUpReason;
    struct Row {
        const Node *item;
        QDate date;
        std::vector<Reason> reasons;
    };
    const QDate end = today_.addDays(6);
    std::vector<Row> rows;
    for (const auto &item : nodes_) {
        if (!inScope(item, scope) || doneStatus(analysisOf(item.id).status)) continue;
        Row row{&item};
        if (item.endDate.isValid() && item.endDate <= end) {
            row.reasons.push_back(item.endDate < today_ ? Reason::Overdue
                                  : item.endDate == today_ ? Reason::DueToday : Reason::DueSoon);
            row.date = item.endDate;
        }
        if (item.followUp.isValid() && item.followUp <= end) {
            const bool recorded = item.followUp < today_ &&
                std::any_of(item.history.crbegin(), item.history.crend(), [&](const History &entry) {
                    return entry.type == Event::FollowUpRecorded && entry.recordedOn == date(item.followUp);
                });
            if (!recorded) {
                row.reasons.push_back(item.followUp < today_ ? Reason::Missed
                                      : item.followUp == today_ ? Reason::FollowUpToday : Reason::FollowUpSoon);
                if (!row.date.isValid() || item.followUp < row.date) row.date = item.followUp;
            }
        }
        if (row.date.isValid()) rows.push_back(std::move(row));
    }
    std::sort(rows.begin(), rows.end(), [](const Row &left, const Row &right) {
        if (left.date != right.date) return left.date < right.date;
        if (left.item->endDate != right.item->endDate) return left.item->endDate < right.item->endDate;
        return left.item->id < right.item->id;
    });
    std::vector<roadmap::FollowUp> result;
    result.reserve(rows.size());
    for (auto &row : rows) {
        const auto group = row.date < today_ ? Group::Overdue : row.date == today_ ? Group::Today : Group::Upcoming;
        result.push_back({{row.item->id.toStdString()}, group, std::move(row.reasons), date(row.date)});
    }
    return result;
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
        if (!inScope(item, scope) || !info.leaf) continue;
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
    QVector<QString> pending;
    const auto pushChildren = [&](const QString &parent) {
        const auto children = canvasIds(parent);
        for (auto it = children.crbegin(); it != children.crend(); ++it) pending.append(*it);
    };
    if (scope == QLatin1String("all")) {
        for (auto it = plans_.crbegin(); it != plans_.crend(); ++it) pushChildren(it->first);
    } else if (hasScope(scope)) {
        pushChildren(scope);
    } else if (const auto *root = node(scope); root && !root->archived) {
        pending.append(scope);
    }
    while (!pending.isEmpty()) {
        ids.append(pending.takeLast());
        pushChildren(ids.last());
    }
    return ids;
}

QVector<QString> Project::timelineIds(const QString &scope) const {
    const auto ids = listIds(scope);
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
        if (item.planId != planId || !item.milestone || item.archived) continue;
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

bool Project::validateRelations(QString *error) const {
    const auto rejection = checkRelations(edges_);
    if (rejection && error) *error = rejection.message;
    return !rejection;
}

Project::DependencyRejection Project::checkRelations(const QVector<QPair<QString, QString>> &edges) const {
    QHash<QString, const Node *> index;
    for (const auto &item : nodes_) index.insert(item.id, &item);
    QVector<QPair<QString, QString>> constraints;
    for (const auto &item : nodes_) {
        if (item.parentId.isEmpty()) continue;
        const auto *parent = index.value(item.parentId);
        if (!parent || (parent->archived && !item.archived) || item.planId != parent->planId)
            return {"invalid_parent", QStringLiteral("「%1」的父任务不存在、已归档或属于其他计划。").arg(item.title)};
        constraints.append({item.id, item.parentId});
    }
    QStringList cycle;
    if (introducesCycle(constraints, &cycle)) {
        QStringList names;
        for (const auto &id : cycle) names << index.value(id)->title;
        return {"cycle", QStringLiteral("任务层级形成循环：%1。").arg(names.join(QStringLiteral(" → "))), cycle};
    }
    const auto isAncestor = [&index](const Node *ancestor, const Node *task) {
        for (auto *parent = index.value(task->parentId); parent; parent = index.value(parent->parentId))
            if (parent == ancestor) return true;
        return false;
    };
    QSet<Edge> seen;
    for (const auto &edge : edges) {
        const auto *from = index.value(edge.first);
        const auto *to = index.value(edge.second);
        if (!from || !to || from->archived || to->archived)
            return {"invalid_endpoint", QStringLiteral("依赖引用了不存在或已归档的任务（%1 → %2）。")
                                            .arg(from ? path(edge.first) : edge.first, to ? path(edge.second) : edge.second)};
        if (from == to) return {"self_dependency", QStringLiteral("「%1」不能依赖自己。").arg(path(edge.first))};
        if (from->planId != to->planId)
            return {"cross_plan", QStringLiteral("「%1」和「%2」属于不同的计划。").arg(path(edge.first), path(edge.second))};
        if (seen.contains(edge))
            return {"duplicate", QStringLiteral("依赖「%1 → %2」已存在。").arg(path(edge.first), path(edge.second))};
        if (isAncestor(from, to) || isAncestor(to, from))
            return {"ancestor", QStringLiteral("祖先与后代之间不能建立依赖：%1 → %2。").arg(path(edge.first), path(edge.second))};
        seen.insert(edge);
    }
    constraints += waitingEdges(nodes_, edges);
    if (introducesCycle(constraints, &cycle)) {
        QStringList names;
        for (const auto &id : cycle) names << path(id);
        return {"cycle", QStringLiteral("依赖与继承的前置约束形成循环：%1。").arg(names.join(QStringLiteral(" → "))), cycle};
    }
    return {};
}

bool Project::introducesCycle(const QVector<QPair<QString, QString>> &edges, QStringList *path) const {
    QHash<QString, QStringList> outgoing;
    for (const auto &edge : edges) outgoing[edge.first].append(edge.second);
    QSet<QString> finished;
    QSet<QString> visiting;
    QStringList stack;
    // Iterative DFS keeps both file loading and dependency previews independent of call-stack depth.
    for (const auto &edge : edges) {
        if (finished.contains(edge.first)) continue;
        stack.append(edge.first);
        visiting.insert(edge.first);
        while (!stack.isEmpty()) {
            const QString id = stack.last();
            auto &next = outgoing[id];
            if (next.isEmpty()) {
                stack.removeLast();
                visiting.remove(id);
                finished.insert(id);
                continue;
            }
            const QString child = next.takeLast();
            if (finished.contains(child)) continue;
            if (visiting.contains(child)) {
                if (path) {
                    *path = stack.mid(stack.indexOf(child));
                    path->append(child);
                }
                return true;
            }
            visiting.insert(child);
            stack.append(child);
        }
    }
    return false;
}

bool Project::setMilestone(const QString &id, bool marked, QString *error) {
    const auto *task = node(id);
    if (!task || task->archived) {
        if (error) *error = QStringLiteral("任务不存在或已归档。");
        return false;
    }
    if (task->milestone == marked) return true;
    return editNode(id, {task->title, task->owner, task->notes, task->originalDue, task->startDate,
                         task->endDate, task->followUp, marked}, error);
}

bool Project::editNode(const QString &id, const Edit &edit, QString *error) {
    const auto reject = [&](QLatin1String reason, const QString &message = {}) {
        if (error && !message.isEmpty()) *error = message;
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=node.edit result=rejected node_id=%1 reason=%2").arg(id, reason);
        return false;
    };
    Node *item = node(id);
    if (!item || item->archived) return reject(QLatin1String("node_not_found"));
    if (edit.title.trimmed().isEmpty())
        return reject(QLatin1String("empty_title"), QStringLiteral("名称不能为空。"));
    if (edit.startDate.isValid() && edit.endDate.isValid() && edit.startDate > edit.endDate)
        return reject(QLatin1String("invalid_date_range"), QStringLiteral("起始日期不能晚于终止日期。"));
    const auto info = analysisOf(id);
    const bool changeStatus = !edit.status.isEmpty() && info.status != edit.status;
    if (changeStatus && !info.leaf)
        return reject(QLatin1String("derived_status"), QStringLiteral("父任务状态由子任务汇总。"));
    if (changeStatus && logStatus(edit.status) == QLatin1String("other"))
        return reject(QLatin1String("invalid_status"), QStringLiteral("请选择有效的任务状态。"));
    const bool risk = changeStatus && doneStatus(edit.status) && !info.blockers.isEmpty();
    if (risk && !edit.force)
        return reject(QLatin1String("blocked"), QStringLiteral("前置尚未完成，请确认是否风险完成。"));

    Node before = *item;
    before.history.clear();
    const int historySize = item->history.size();
    item->title = edit.title.trimmed();
    item->owner = edit.owner.trimmed();
    item->originalDue = edit.originalDue;
    item->startDate = edit.startDate;
    item->endDate = edit.endDate;
    item->followUp = edit.followUp;
    item->notes = edit.notes;
    item->milestone = edit.milestone;
    rememberEdits(before, *item, Replay::None);
    if (changeStatus) applyStatus(*item, edit.status, risk);
    if (!changeStatus && historySize == item->history.size()) return true;
    StateChanges changes;
    normalizeCommand(changes);
    Node after = *item;
    after.history.clear();
    recordCommand(QStringLiteral("编辑 %1").arg(item->title), "node.edit", QStringLiteral("node_id=%1").arg(id),
                  [this, id, before, after, changes = std::move(changes)](bool undoing, QString *) mutable -> const char * {
        auto *current = node(id);
        if (!current || current->archived) return "node_not_found";
        const auto &target = undoing ? before : after;
        const auto &previous = undoing ? after : before;
        const auto old = *current;
        // Follow-up records are independent of property edits and can update the same date later.
        if (current->followUp == previous.followUp) current->followUp = target.followUp;
        current->title = target.title;
        current->owner = target.owner;
        current->notes = target.notes;
        current->startDate = target.startDate;
        current->endDate = target.endDate;
        current->originalDue = target.originalDue;
        current->milestone = target.milestone;
        if (before.status != after.status) {
            current->status = target.status;
            current->completedOn = target.completedOn;
            current->riskAccepted = target.riskAccepted;
        }
        const Replay replay = undoing ? Replay::Undo : Replay::Redo;
        rememberEdits(old, *current, replay);
        normalizeCommand(changes, replay);
        return nullptr;
    });
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=node.edit result=success node_id=%1").arg(id);
    emit changed();
    return true;
}

QString Project::createNode(const QString &title, const QString &kind, const QString &plan, const QString &parent,
                            const QString &canvas, const QPointF &point, QString *error, const Edit *defaults) {
    const Node *parentNode = node(parent);
    const char *reason = nullptr;
    if (title.trimmed().isEmpty()) reason = "empty_title";
    else if (!hasScope(plan)) reason = "invalid_plan";
    else if (canvas != (parent.isEmpty() ? plan : parent)) reason = "invalid_scope";
    else if (kind != QLatin1String("task") && kind != QLatin1String("milestone")) reason = "invalid_node_kind";
    else if (!parent.isEmpty() && (!parentNode || parentNode->archived || parentNode->planId != plan))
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
    item.milestone = kind == QLatin1String("milestone");
    item.planId = plan;
    item.parentId = parent;
    if (defaults) {
        item.owner = defaults->owner.trimmed();
        item.notes = defaults->notes;
        item.originalDue = defaults->originalDue;
        item.startDate = defaults->startDate;
        item.endDate = defaults->endDate;
        item.followUp = defaults->followUp;
    } else if (parentNode) {
        item.owner = parentNode->owner;
        item.endDate = parentNode->endDate;
    }
    item.status = QStringLiteral("todo");
    setPosition(canvas, item.id, point);
    const QString id = item.id;
    nodes_.append(std::move(item));
    reindex();
    if (!validateRelations(error)) {
        nodes_.removeLast();
        reindex();
        positions_.remove(layoutKey(canvas, id));
        qCWarning(projectLog) << "operation=node.create result=rejected reason=invalid_relations";
        return {};
    }
    remember(id, Event::Created, Replay::None, {}, location(canvas)).text = title.trimmed().toStdString();
    StateChanges changes;
    normalizeCommand(changes);
    recordCommand(QStringLiteral("新建 %1").arg(title.trimmed()), "node.create", QStringLiteral("node_id=%1").arg(id),
                  [this, id, changes = std::move(changes)](bool undoing, QString *error) mutable -> const char * {
        Node *item = node(id);
        if (undoing && (!explicitNeighbors(id).isEmpty() || !canvasIds(id).isEmpty())) {
            if (error) *error = QStringLiteral("此节点仍有依赖或子任务，无法撤销新建。");
            return "node_has_dependents";
        }
        const bool wasArchived = item->archived;
        item->archived = undoing;
        if (!validateRelations(error)) {
            item->archived = wasArchived;
            return "invalid_relations";
        }
        reindex();
        const Replay replay = undoing ? Replay::Undo : Replay::Redo;
        const auto place = location(canvasOf(id));
        if (undoing) remember(id, Event::Archived, replay, place);
        else remember(id, Event::Restored, replay, {}, place);
        normalizeCommand(changes, replay);
        const QString container = canvasOf(id);
        if (undoing) {
            forgetSelection(container, id);
            if (this->canvas() == id) setCanvas(container);
            if (lastCanvas_.value(item->planId) == id) lastCanvas_.insert(item->planId, container);
        } else if (this->canvas() == container) {
            setSelectedId(id);
        } else {
            selections_.insert(container, {id, {id}});
        }
        return nullptr;
    });
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=node.create result=success node_id=%1 kind=%2 plan_id=%3").arg(id, kind, plan);
    emit changed();
    if (canvas == this->canvas()) setSelectedId(id);
    else selections_.insert(canvas, {id, {id}});
    return id;
}

Project::DependencyRejection Project::checkDependency(const QString &from, const QString &to) const {
    if (from.isEmpty() || to.isEmpty())
        return {"missing_endpoint", QStringLiteral("请选择前置节点和后续节点。")};
    auto candidate = edges_;
    candidate.append({from, to});
    return checkRelations(candidate);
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
                 (bool add, Replay replay, QString *failure) mutable -> const char * {
        const auto &from = edge.first;
        const auto &to = edge.second;
        DependencyRejection rejection;
        if (add) {
            rejection = checkDependency(from, to);
        } else {
            auto candidate = edges_;
            if (!candidate.removeOne(edge))
                rejection = {"dependency_not_found", QStringLiteral("这条依赖已不存在。")};
            else
                rejection = checkRelations(candidate);
        }
        if (rejection) {
            if (failure) *failure = rejection.message;
            return rejection.reason;
        }

        if (add) edges_.append(edge);
        else edges_.removeOne(edge);
        reindex();
        auto &event = remember(to, add ? Event::DependencyAdded : Event::DependencyRemoved, replay);
        event.dependency = roadmap::Dependency{{from.toStdString()}, {to.toStdString()}};
        event.fromTitle = node(from)->title.toStdString();
        event.toTitle = node(to)->title.toStdString();
        normalizeCommand(changes, replay);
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
            return apply(undoing ? !present : present, undoing ? Replay::Undo : Replay::Redo, failure);
        });
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=%1 result=success %2").arg(QLatin1String(operation), context);
    emit changed();
    return true;
}

Project::StatusResult Project::setStatus(const QString &id, const QString &status, bool force, QStringList *blockers, QString *error) {
    Node *item = node(id);
    if (!item || item->archived) {
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=task.status.change result=rejected node_id=%1 reason=node_not_found").arg(id);
        return StatusResult::Rejected;
    }
    if (logStatus(status) == QLatin1String("other")) {
        if (error) *error = QStringLiteral("请选择有效的任务状态。");
        qCWarning(projectLog).noquote()
            << QStringLiteral("operation=task.status.change result=rejected node_id=%1 reason=invalid_status").arg(id);
        return StatusResult::Rejected;
    }
    const Analysis info = analysisOf(id);
    if (!info.leaf) {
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
    const bool risk = force && doneStatus(status) && !info.blockers.isEmpty();
    if (item->status == status && item->riskAccepted == risk) return StatusResult::Ok;
    applyStatus(*item, status, risk);
    normalize();
    emit changed();
    return StatusResult::Ok;
}

void Project::applyStatus(Node &item, const QString &status, bool risk) {
    const QString previous = item.status;
    const bool previouslyRiskAccepted = item.riskAccepted;
    item.status = status;
    item.riskAccepted = risk;
    item.completedOn = doneStatus(status) ? today_ : QDate();
    const auto operation = risk ? QLatin1String("task.risk.complete")
        : doneStatus(previous) && status != previous ? QLatin1String("task.reopen")
        : QLatin1String("task.status.change");
    qCInfo(projectLog).noquote()
        << QStringLiteral("operation=%1 result=success node_id=%2 previous=%3 status=%4")
               .arg(operation, item.id, logStatus(previous), logStatus(status));
    if (previouslyRiskAccepted && !doneStatus(status)) {
        qCInfo(projectLog).noquote()
            << QStringLiteral("operation=task.risk.clear result=success node_id=%1 reason=task_reopened").arg(item.id);
    }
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
    if (!item || item->archived) return reject(QLatin1String("node_not_found"));
    if (result.trimmed().isEmpty())
        return reject(QLatin1String("empty_result"), QStringLiteral("请填写本次跟进结果。"));
    if (!clearNext && !next.isValid())
        return reject(QLatin1String("missing_next_date"), QStringLiteral("请填写下次跟进日，或选择暂不安排。"));
    if (effortDays > 0 && !effortDate.isValid())
        return reject(QLatin1String("missing_effort_date"), QStringLiteral("填写投入天数时需要实际发生日。"));
    if (!std::isfinite(effortDays) || effortDays < 0 || std::fmod(effortDays, 0.5) != 0)
        return reject(QLatin1String("invalid_effort_increment"), QStringLiteral("投入以 0.5 天为最小单位。"));
    auto &entry = remember(id, Event::FollowUpRecorded);
    entry.text = result.toStdString();
    entry.recordedOn = date(today_);
    const auto scheduled = clearNext ? QDate() : next;
    if (clearNext || item->followUp != scheduled) {
        remember(id, Event::FollowUpChanged, Replay::None, dateValue(item->followUp), dateValue(scheduled));
        item->followUp = scheduled;
    }
    if (effortDays > 0) {
        efforts_.push_back({id, effortDate, effortDays});
        remember(id, Event::EffortRecorded).effort = roadmap::Effort{date(effortDate), effortDays};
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

Project::History &Project::remember(const QString &id, Event type, Replay replay,
                                   roadmap::HistoryValue before, roadmap::HistoryValue after) {
    auto &history = node(id)->history;
    const auto at = std::chrono::time_point_cast<std::chrono::milliseconds>(std::chrono::system_clock::now());
    history.push_back({type, at, {id.toStdString()}, replay, std::move(before), std::move(after)});
    return history.last();
}

roadmap::Location Project::location(const QString &canvas) const {
    const auto *parent = node(canvas);
    roadmap::Location place;
    place.plan = {(parent ? parent->planId : canvas).toStdString()};
    if (parent) place.parent = roadmap::TaskId{canvas.toStdString()};
    place.path = path(canvas).toStdString();
    return place;
}

void Project::rememberEdits(const Node &before, const Node &after, Replay replay) {
    const auto text = [&](Event field, const QString &a, const QString &b) {
        if (a != b) remember(after.id, field, replay, a.toStdString(), b.toStdString());
    };
    const auto day = [&](Event field, const QDate &a, const QDate &b) {
        if (a != b) remember(after.id, field, replay, dateValue(a), dateValue(b));
    };
    text(Event::TitleChanged, before.title, after.title);
    text(Event::OwnerChanged, before.owner, after.owner);
    text(Event::NotesChanged, before.notes, after.notes);
    day(Event::OriginalDueChanged, before.originalDue, after.originalDue);
    day(Event::StartDateChanged, before.startDate, after.startDate);
    day(Event::EndDateChanged, before.endDate, after.endDate);
    day(Event::FollowUpChanged, before.followUp, after.followUp);
    if (before.milestone != after.milestone)
        remember(after.id, Event::MilestoneChanged, replay, before.milestone, after.milestone);
}

std::vector<roadmap::HistorySource> Project::riskSources(const QString &id, const QStringList &blockers) const {
    std::vector<roadmap::HistorySource> sources;
    const auto append = [&](const QString &before, const QString &owner) {
        if (blockers.contains(before))
            sources.push_back({{{before.toStdString()}, {owner.toStdString()}},
                               path(before).toStdString(), path(owner).toStdString()});
    };
    for (const auto &before : predecessors(id)) append(before, id);
    for (const auto &source : inheritedPredecessors(id)) append(source.first, source.second);
    return sources;
}

void Project::normalizeCommand(StateChanges &changes, Replay replay) {
    QHash<QString, NodeState> previous;
    for (auto &item : nodes_) {
        const NodeState current{item.status, item.riskAccepted, item.completedOn};
        previous.insert(item.id, current);
        // Preserve later edits to fields that the previous application of this command changed.
        const auto change = changes.constFind(item.id);
        if (change != changes.cend() && current == change->second) {
            item.status = change->first.status;
            item.completedOn = change->first.completedOn;
            item.riskAccepted = change->first.riskAccepted;
        }
    }
    normalize(&previous, replay);

    changes.clear();
    for (const auto &item : nodes_) {
        const NodeState after{item.status, item.riskAccepted, item.completedOn};
        const NodeState before = previous.value(item.id);
        if (before == after) continue;
        changes.insert(item.id, qMakePair(before, after));
    }
}

void Project::normalize(const QHash<QString, NodeState> *beforeCommand, Replay replay) {
    const auto previous = analysis_;
    rebuild();
    for (auto &item : nodes_) {
        const Analysis info = analysis_.value(item.id);
        const Analysis old = previous.value(item.id);
        if (!info.leaf) {
            // Only leaves store a manual status. Restoring a split also restores the previous completion date.
            item.status = QStringLiteral("todo");
            item.completedOn = {};
        }
        if (old.leaf != info.leaf) {
            auto &entry = remember(item.id, info.leaf ? Event::BecameLeaf : Event::Split, replay,
                                   statusValue(old.status), statusValue(info.status));
            entry.derived = true;
        } else if (!old.status.isEmpty() && old.status != info.status) {
            auto &entry = remember(item.id, Event::StatusChanged, replay,
                                   statusValue(old.status), statusValue(info.status));
            entry.derived = !info.leaf;
        }
        const bool sameBlockers = std::equal(old.blockers.cbegin(), old.blockers.cend(),
                                             info.blockers.cbegin(), info.blockers.cend());
        if (info.risk && (!old.risk || !sameBlockers || info.derivedRisk != old.derivedRisk)) {
            const bool accepted = item.riskAccepted && (!old.risk || old.derivedRisk);
            auto &entry = remember(item.id, accepted ? Event::RiskAccepted : Event::RiskChanged, replay,
                                   old.risk, info.risk);
            entry.derived = !accepted;
            entry.sources = riskSources(item.id, info.blockers);
        } else if (!info.risk && old.risk) {
            const auto &history = std::as_const(item.history);
            auto previousRisk = std::find_if(history.crbegin(), history.crend(), [](const auto &entry) {
                return entry.type == Event::RiskAccepted || entry.type == Event::RiskChanged;
            });
            auto sources = previousRisk != history.crend() ? previousRisk->sources : std::vector<roadmap::HistorySource>{};
            auto &entry = remember(item.id, Event::RiskCleared, replay, true, false);
            entry.sources = std::move(sources);
            entry.derived = true;
        }
        const NodeState before = beforeCommand ? beforeCommand->value(item.id) : NodeState{item.status, item.riskAccepted, item.completedOn};
        if (item.riskAccepted && (info.blockers.isEmpty() || info.status != QLatin1String("done"))) {
            item.riskAccepted = false;
        }
        if (before.riskAccepted && !item.riskAccepted) {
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
    QHash<QString, const Node *> tasks;
    QHash<QString, QStringList> incoming, dependents;
    QSet<QString> conflicts;
    for (const auto &item : nodes_) {
        tasks.insert(item.id, &item);
        analysis_.insert(item.id, {});
    }
    for (const auto &item : nodes_) {
        if (item.archived || item.parentId.isEmpty()) continue;
        analysis_[item.parentId].children.append(item.id);
        dependents[item.id].append(item.parentId);
    }
    for (const auto &edge : waitingEdges(nodes_, edges_)) {
        incoming[edge.second].append(edge.first);
        dependents[edge.first].append(edge.second);
    }
    for (const auto &edge : edges_) {
        const auto *from = tasks.value(edge.first);
        const auto *to = tasks.value(edge.second);
        if (from->endDate.isValid() && to->endDate.isValid() && from->endDate > to->endDate) {
            conflictEdges_.insert(pairKey(edge.first, edge.second));
            conflicts.insert(edge.first);
            conflicts.insert(edge.second);
        }
    }

    // Validation guarantees a DAG. Evaluate each task once, after all children and
    // prerequisites, without putting the whole branch on the GUI thread's stack.
    QHash<QString, int> pending;
    QVector<QString> ready;
    for (const auto &item : nodes_) {
        const int count = analysis_.value(item.id).children.size() + incoming.value(item.id).size();
        if (count) pending.insert(item.id, count);
        else ready.append(item.id);
    }
    while (!ready.isEmpty()) {
        const auto id = ready.takeLast();
        const auto *item = tasks.value(id);
        auto &info = analysis_[id];
        info.leaf = info.children.isEmpty();
        bool anyStarted = false;
        for (const auto &child : info.children) {
            const auto &subtask = analysis_.constFind(child).value();
            info.total += subtask.leaf ? 1 : subtask.total;
            info.done += subtask.leaf ? int(doneStatus(subtask.status)) : subtask.done;
            if (subtask.status != QLatin1String("todo")) anyStarted = true;
        }
        if (info.leaf) info.status = item->status;
        else if (info.done == info.total) info.status = QStringLiteral("done");
        else info.status = anyStarted ? QStringLiteral("doing") : QStringLiteral("todo");

        for (const auto &before : incoming.value(id)) {
            const auto &prerequisite = analysis_.constFind(before).value();
            if (!doneStatus(prerequisite.status)) info.blockers.append(before);
            if (prerequisite.risk && !info.riskSources.contains(before)) info.riskSources.append(before);
            for (const auto &source : prerequisite.riskSources)
                if (!info.riskSources.contains(source)) info.riskSources.append(source);
        }
        info.overdue = !item->archived && item->endDate.isValid() && item->endDate < today_ && !doneStatus(info.status);
        info.conflict = conflicts.contains(id);
        info.derivedRisk = !info.leaf || !item->riskAccepted;
        info.risk = !item->archived && doneStatus(info.status) && !info.blockers.isEmpty();
        for (const auto &next : dependents.value(id)) {
            if (--pending[next] == 0) ready.append(next);
        }
    }
}
