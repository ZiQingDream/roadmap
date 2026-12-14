#include "presenter.hpp"
#include "qt_values.hpp"

using namespace display;

QString WorkbenchPresenter::createPlan(const QString &name, QString *error) {
    auto result = session_->plans().createPlan(name.toStdString());
    return succeeded(result.error, error) ? text(result.value) : QString();
}

void WorkbenchPresenter::setMaxTaskDepth(int limit) {
    if (session_->setMaxTaskDepth(limit ? std::optional<int>(limit) : std::nullopt)) maxDepth_ = limit;
}

QString WorkbenchPresenter::creationError(const QString &parent) const {
    if (!maxDepth_ || parent.isEmpty() || hasScope(parent)) return {};
    QString error;
    splitImpact(parent, {}, &error);
    return error;
}

std::optional<WorkbenchPresenter::SplitImpact> WorkbenchPresenter::splitImpact(const QString &parent,
                                                                              const QString &moving, QString *error) const {
    if (parent.isEmpty() || hasScope(parent)) return {};
    std::optional<roadmap::TaskId> branch;
    if (!moving.isEmpty()) branch = task(moving);
    auto result = session_->tasks().splitImpact(task(parent), branch);
    if (!result) {
        if (error) {
            *error = text(result.error.diagnostic);
            if (const auto violation = result.error.depth) {
                *error = QStringLiteral("最大任务层级为 %1，预计最深为第 %2 层。可在「编辑 → 设置 → 任务与层级」调整。")
                    .arg(violation->limit).arg(violation->projected);
                if (!branch) error->prepend(QStringLiteral("父任务在第 %1 层。").arg(violation->projected - 1));
            }
        }
        return {};
    }
    const auto &impact = result.value;
    if (!impact) return {};
    return SplitImpact{status(impact->parentStatus), strings(impact->waiting), strings(impact->completed), impact->token};
}

QString WorkbenchPresenter::createNode(const QString &name, const QString &kind, const QString &planId,
                                       const QString &parent, const QPointF &position, QString *error,
                                       const Edit *defaults, const std::string &confirmation) {
    roadmap::CreateTask request{plan(planId), name.toStdString()};
    request.milestone = kind == QLatin1String("milestone");
    if (!parent.isEmpty()) request.parent = task(parent);
    request.position = point(position);
    if (defaults) {
        request.owner = defaults->owner.toStdString();
        request.endDate.emplace(date(defaults->endDate));
    }
    request.confirmation = confirmation;
    auto result = session_->tasks().createTask(request);
    if (!succeeded(result.error, error)) return {};
    const auto id = text(result.value);
    const auto destination = canvasOf(id);
    if (destination == canvas()) {
        setSelectedId(id);
    } else {
        auto next = view_;
        next.selections[layer(destination)] = {result.value, {result.value}};
        if (session_->view().setState(next)) view_ = std::move(next);
    }
    return id;
}

bool WorkbenchPresenter::moveBranch(const QString &id, const QString &target, const QPointF &position,
                                   QString *error, std::optional<ListMoveState> folds, const std::string &confirmation) {
    roadmap::MoveBranch request{task(id), plan(scope())};
    if (!hasScope(target)) request.parent = task(target);
    else request.plan = plan(target);
    request.position = point(position);
    request.navigate = !folds;
    request.confirmation = confirmation;
    if (folds) {
        request.listMove = roadmap::ListMove{tasks(folds->before.collapsed), tasks(folds->after.collapsed), ++nextMove_};
        // The session owns normal folds. Only an active filter has extra UI state to replay.
        if (folds->before.filterSession) {
            folds->before.collapsed.clear();
            folds->after.collapsed.clear();
            listMoves_.insert(nextMove_, std::move(*folds));
        }
    }
    auto result = session_->tasks().moveBranch(request);
    if (!result && request.listMove) listMoves_.remove(request.listMove->replayId);
    return succeeded(result.error, error);
}

bool WorkbenchPresenter::editNode(const QString &id, const Edit &edit, QString *error, ConfirmRisk confirm, QString *field) {
    roadmap::EditTask request{task(id), edit.title.toStdString(), edit.owner.toStdString(), edit.notes.toStdString(),
                              date(edit.originalDue), date(edit.startDate), date(edit.endDate), date(edit.followUp), edit.milestone};
    if (!edit.status.isEmpty()) {
        request.status = edit.status == QLatin1String("done") ? roadmap::Status::Done :
                         edit.status == QLatin1String("doing") ? roadmap::Status::Doing : roadmap::Status::Todo;
    }
    auto result = session_->tasks().editTask(request);
    while (!result && result.error.impact && confirm) {
        const auto &impact = *result.error.impact;
        if (!confirm(impact.blockers)) return false;
        request.confirmation = impact.token;
        result = session_->tasks().editTask(request);
    }
    if (field) *field = text(result.error.field);
    return succeeded(result.error, error);
}

bool WorkbenchPresenter::setMilestone(const QString &id, bool marked, QString *error) {
    return succeeded(session_->tasks().setMilestone(task(id), marked).error, error);
}

WorkbenchPresenter::DependencyRejection WorkbenchPresenter::checkDependency(const QString &from, const QString &to) const {
    const auto result = session_->dependencies().checkDependency({task(from), task(to)});
    return {QByteArray::fromStdString(result.error.reason), text(result.error.diagnostic)};
}

bool WorkbenchPresenter::addEdge(const QString &from, const QString &to, QString *error) {
    return succeeded(session_->dependencies().addDependency({task(from), task(to)}).error, error);
}

bool WorkbenchPresenter::removeEdge(const QString &from, const QString &to, QString *error) {
    return succeeded(session_->dependencies().removeDependency({task(from), task(to)}).error, error);
}

bool WorkbenchPresenter::recordFollowUp(const QString &id, const QString &result, const QDate &next, bool clearNext,
                                       const QDate &effortDate, double days, QString *error) {
    roadmap::RecordFollowUp request{task(id), result.toStdString(), clearNext ? std::nullopt : date(next), clearNext};
    if (days != 0) request.effort = roadmap::Effort{date(effortDate).value_or(roadmap::Date{}), days};
    return succeeded(session_->followUps().recordFollowUp(request).error, error);
}

QPointF WorkbenchPresenter::position(const QString &id) const {
    return point(session_->layout().position(task(id)).value);
}

std::optional<QPointF> WorkbenchPresenter::samplePosition(const QString &id) const {
    const auto pos = session_->layout().samplePosition(task(id));
    return pos ? std::make_optional(point(*pos)) : std::nullopt;
}

void WorkbenchPresenter::moveNodes(const QHash<QString, QPointF> &positions, roadmap::LayoutAction action) {
    std::vector<roadmap::Placement> moves;
    for (auto it = positions.cbegin(); it != positions.cend(); ++it)
        moves.push_back({task(it.key()), point(it.value())});
    (void)session_->layout().moveNodes(moves, action);
}

namespace {
QString undoLabel(const std::optional<roadmap::UndoStep> &step) {
    if (!step) return {};
    using K = roadmap::ChangeKind;
    switch (step->kind) {
    case K::TaskCreated: return QStringLiteral("新建 %1").arg(text(step->title));
    case K::TaskEdited: return QStringLiteral("编辑 %1").arg(text(step->title));
    case K::BranchMoved: return QStringLiteral("移动任务分支");
    case K::DependencyAdded: return QStringLiteral("新增依赖");
    case K::DependencyRemoved: return QStringLiteral("删除依赖");
    case K::Layout:
        switch (step->action) {
        case roadmap::LayoutAction::Move: return QStringLiteral("移动节点");
        case roadmap::LayoutAction::Align: return QStringLiteral("对齐节点");
        case roadmap::LayoutAction::Distribute: return QStringLiteral("等距分布");
        case roadmap::LayoutAction::Reflow: return QStringLiteral("重新布局");
        case roadmap::LayoutAction::RestoreSample: return QStringLiteral("恢复示例布局");
        }
        break;
    default: break;
    }
    return {};
}
}  // namespace

QString WorkbenchPresenter::undoText() const { return undoLabel(session_->undoService().undoStep()); }
QString WorkbenchPresenter::redoText() const { return undoLabel(session_->undoService().redoStep()); }

bool WorkbenchPresenter::undo(QString *error) {
    return succeeded(session_->undoService().undo().error, error);
}
bool WorkbenchPresenter::redo(QString *error) {
    return succeeded(session_->undoService().redo().error, error);
}
