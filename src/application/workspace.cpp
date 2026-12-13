#include "session.hpp"
#include "convert.hpp"

#include <algorithm>

namespace roadmap::detail {

namespace {
Canvas canvasId(const Project &model, const QString &key) {
    if (model.hasScope(key)) return PlanId{key.toStdString()};
    return TaskId{key.toStdString()};
}

QString canvasKey(const Canvas &canvas) {
    return std::visit([](const auto &id) { return qt(id); }, canvas);
}

QString canvasPlan(const Project &model, const Canvas &canvas) {
    if (const auto *root = std::get_if<PlanId>(&canvas))
        return model.hasScope(qt(*root)) ? qt(*root) : QString{};
    const auto *task = model.node(canvasKey(canvas));
    return task && !task->archived ? task->planId : QString{};
}

Result<void> invalidView(const char *field) {
    return {{ErrorCode::InvalidArgument, "invalid_view", field, "浏览状态中有无效的画布、任务或视角。"}};
}

std::vector<TaskId> ordered(const QSet<QString> &set) {
    auto result = ids(set);
    std::sort(result.begin(), result.end());
    return result;
}
}  // namespace

ViewState ProjectSession::state() const {
    ViewState view;
    const auto &browsing = model_.browsing();
    if (!browsing.activePlan.isEmpty()) view.activePlan = PlanId{browsing.activePlan.toStdString()};
    for (const auto &plan : model_.plans()) {
        const auto key = browsing.lastCanvas.value(plan.first, plan.first);
        view.lastCanvas[{plan.first.toStdString()}] = canvasId(model_, key);
    }
    for (auto it = browsing.selections.cbegin(); it != browsing.selections.cend(); ++it)
        view.selections[canvasId(model_, it.key())] = {{it->primary.toStdString()}, ordered(it->ids)};
    for (auto it = document_.cameras.cbegin(); it != document_.cameras.cend(); ++it)
        view.cameras[canvasId(model_, it.key())] = {{it->center.x(), it->center.y()}, it->scale};
    for (auto it = document_.listFolds.cbegin(); it != document_.listFolds.cend(); ++it)
        view.listFolds[{it.key().toStdString()}] = ordered(it.value());
    return view;
}

Result<void> ProjectSession::setState(const ViewState &view) {
    Browsing next;
    if (view.activePlan) {
        next.activePlan = qt(*view.activePlan);
        if (!model_.hasScope(next.activePlan)) return invalidView("activePlan");
    } else if (!model_.plans().isEmpty()) return invalidView("activePlan");
    for (const auto &[plan, canvas] : view.lastCanvas) {
        if (!model_.hasScope(qt(plan)) || canvasPlan(model_, canvas) != qt(plan)) return invalidView("lastCanvas");
        next.lastCanvas[qt(plan)] = canvasKey(canvas);
    }
    for (const auto &[canvas, selected] : view.selections) {
        if (canvasPlan(model_, canvas).isEmpty()) return invalidView("selections");
        auto &entry = next.selections[canvasKey(canvas)];
        entry.primary = qt(selected.primary);
        for (const auto &id : selected.ids) {
            if (!model_.visibleOnCanvas(canvasKey(canvas), qt(id)) || entry.ids.contains(qt(id)))
                return invalidView("selections");
            entry.ids.insert(qt(id));
        }
        if (!entry.ids.contains(entry.primary)) return invalidView("selections");
    }
    QHash<QString, CanvasCamera> cameras;
    for (const auto &[canvas, camera] : view.cameras) {
        const QPointF center{camera.center.x, camera.center.y};
        if (canvasPlan(model_, canvas).isEmpty() || !validScale(camera.scale) || !validPoint(center))
            return invalidView("cameras");
        cameras[canvasKey(canvas)] = {camera.scale, center};
    }
    Project::ListFolds folds;
    for (const auto &[plan, collapsed] : view.listFolds) {
        if (!model_.hasScope(qt(plan))) return invalidView("listFolds");
        for (const auto &id : collapsed) {
            const auto *task = model_.node(qt(id));
            if (!task || task->archived || task->planId != qt(plan) || model_.analysisOf(qt(id)).leaf ||
                folds[qt(plan)].contains(qt(id))) return invalidView("listFolds");
            folds[qt(plan)].insert(qt(id));
        }
    }
    model_.browsing() = std::move(next);
    document_.cameras = std::move(cameras);
    document_.listFolds = std::move(folds);
    return {};
}

Result<Point> ProjectSession::position(const TaskId &id) const {
    const auto *node = model_.node(qt(id));
    if (!node || node->archived) return {{}, missing(id)};
    const auto point = model_.position(node->containingCanvas(), node->id);
    return {{point.x(), point.y()}};
}

std::optional<Point> ProjectSession::samplePosition(const TaskId &id) const {
    const auto *node = model_.node(qt(id));
    if (!node || node->archived) return {};
    auto result = model_.samplePosition(node->containingCanvas(), node->id);
    if (!result) return {};
    return Point{result->x(), result->y()};
}

Result<QPointF> ProjectSession::placement(const QString &canvas, const std::optional<Point> &requested) const {
    const QPointF pos = requested ? QPointF(requested->x, requested->y) : model_.freePosition(canvas);
    if (!validPoint(pos)) return {{}, {ErrorCode::InvalidArgument, "invalid_position", "position", "画布坐标无效。"}};
    return {pos};
}

Result<void> ProjectSession::moveNodes(const std::vector<Placement> &positions, LayoutAction action) {
    if (action < LayoutAction::Move || action > LayoutAction::RestoreSample)
        return {{ErrorCode::InvalidArgument, "invalid_layout_action", "action"}};
    Change change{ChangeKind::Layout};
    QSet<QString> seen;
    QHash<QString, QPointF> points;
    for (const auto &move : positions) {
        const auto *node = model_.node(qt(move.id));
        if (!node || node->archived) return {missing(move.id)};
        if (seen.contains(node->id))
            return {{ErrorCode::InvalidArgument, "duplicate_task", "id", "同一任务提供了多个坐标。", {move.id}}};
        seen.insert(node->id);
        const QPointF point{move.position.x, move.position.y};
        if (!validPoint(point))
            return {{ErrorCode::InvalidArgument, "invalid_position", "position", "画布坐标无效。", {move.id}}};
        if (point == model_.position(node->containingCanvas(), node->id)) continue;
        points.insert(node->id, point);
        const PlanId plan{node->planId.toStdString()};
        if (std::find(change.plans.begin(), change.plans.end(), plan) == change.plans.end())
            change.plans.push_back(plan);
        change.tasks.push_back(move.id);
    }
    if (points.isEmpty()) return {};
    model_.moveNodes({}, points, {});
    model_.commands().next(true)->step.action = action;
    publish(std::move(change));
    return {};
}

namespace {
void restoreFolds(Project::ListFolds &folds, const QString &plan, const std::vector<TaskId> &collapsed) {
    folds.remove(plan);
    for (const auto &id : collapsed) folds[plan].insert(qt(id));
}
}  // namespace

Result<void> ProjectSession::applyMove(const MoveBranch &request, const QString &target, const QPointF &point) {
    if (request.listMove) {
        // The caller's regular folds can still contain a parent about to become
        // a leaf. Clean those references after recomputation, never during preview.
        for (const auto *folds : {&request.listMove->before, &request.listMove->after}) {
            QSet<QString> seen;
            for (const auto &id : *folds) {
                const auto *task = model_.node(qt(id));
                if (!task || task->archived || task->planId != qt(request.plan) || seen.contains(qt(id)) ||
                    (model_.analysisOf(qt(id)).leaf && (folds == &request.listMove->before || qt(id) != target)))
                    return invalidView("listMove");
                seen.insert(qt(id));
            }
        }
    }
    QString error;
    if (!model_.moveBranch(qt(request.id), target, point, &error, std::nullopt, request.navigate && !request.listMove))
        return {{ErrorCode::RuleViolation, "invalid_relations", "parent", error.toStdString(), {request.id}}};
    if (request.listMove) {
        model_.commands().next(true)->list = request.listMove;
        restoreFolds(document_.listFolds, qt(request.plan), request.listMove->after);
    }
    return {};
}

void ProjectSession::finishWorkspace(const Change &change) {
    if (change.hierarchy) {
        for (auto it = document_.cameras.begin(); it != document_.cameras.end();) {
            const auto *task = model_.node(it.key());
            if (task && task->archived) it = document_.cameras.erase(it);
            else ++it;
        }
        for (const auto &plan : change.plans) {
            auto it = document_.listFolds.find(qt(plan));
            if (it == document_.listFolds.end()) continue;
            for (auto id = it->begin(); id != it->end();) {
                const auto *task = model_.node(*id);
                if (!task || task->archived || model_.analysisOf(*id).leaf) id = it->erase(id);
                else ++id;
            }
            if (it->isEmpty()) document_.listFolds.erase(it);
        }
    }
    if (change.replay != Replay::None || change.kind == ChangeKind::PlanCreated ||
        change.kind == ChangeKind::FollowUpRecorded) return;
    auto *command = model_.commands().next(true);
    if (!command || command->change) return;
    command->step.kind = change.kind;
    if ((change.kind == ChangeKind::TaskCreated || change.kind == ChangeKind::TaskEdited) && !change.tasks.empty()) {
        if (const auto *task = model_.node(qt(change.tasks.front())))
            command->step.title = task->title.toStdString();
    }
    command->change = change;
}

std::optional<UndoStep> ProjectSession::undoStep() const {
    const auto *command = model_.commands().next(true);
    return command ? std::make_optional(command->step) : std::nullopt;
}

std::optional<UndoStep> ProjectSession::redoStep() const {
    const auto *command = model_.commands().next(false);
    return command ? std::make_optional(command->step) : std::nullopt;
}

Result<void> ProjectSession::undo() { return replay(true); }
Result<void> ProjectSession::redo() { return replay(false); }

Result<void> ProjectSession::replay(bool undoing) {
    const auto *command = model_.commands().next(undoing);
    if (!command || !command->change)
        return {{ErrorCode::RuleViolation, undoing ? "nothing_to_undo" : "nothing_to_redo"}};
    QString error;
    if (!(undoing ? model_.undo(&error) : model_.redo(&error)))
        return {{ErrorCode::RuleViolation, "replay_rejected", {}, error.toStdString(),
                 command->change->tasks, command->change->plans}};
    auto change = *command->change;
    if (command->list)
        restoreFolds(document_.listFolds, qt(change.plans.front()), undoing ? command->list->before : command->list->after);
    change.replay = undoing ? Replay::Undo : Replay::Redo;
    publish(std::move(change));
    return {};
}

}  // namespace roadmap::detail
