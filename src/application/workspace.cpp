#include "session.hpp"
#include "convert.hpp"

#include <algorithm>

namespace roadmap::detail {

// Replaced by the workspace slice.
static const Error pending{ErrorCode::RuleViolation, "workspace_pending"};
std::optional<UndoStep> ProjectSession::undoStep() const { return {}; }
std::optional<UndoStep> ProjectSession::redoStep() const { return {}; }
Result<void> ProjectSession::undo() { return {pending}; }
Result<void> ProjectSession::redo() { return {pending}; }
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

Result<Point> ProjectSession::position(const TaskId &) const { return {{}, pending}; }
std::optional<Point> ProjectSession::samplePosition(const TaskId &) const { return {}; }
Result<void> ProjectSession::moveNodes(const std::vector<Placement> &, LayoutAction) { return {pending}; }

}  // namespace roadmap::detail
