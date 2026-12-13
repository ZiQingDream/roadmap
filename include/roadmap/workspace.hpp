#pragma once

#include "commands.hpp"

#include <functional>
#include <map>
#include <memory>

namespace roadmap {

// The root canvas is identified by its plan, a subtask canvas by its parent task.
using Canvas = std::variant<PlanId, TaskId>;

struct Selection {
    TaskId primary;
    std::vector<TaskId> ids;
};

struct Camera {
    Point center;
    double scale = 1;
};

struct ViewState {
    std::optional<PlanId> activePlan;
    std::map<PlanId, Canvas> lastCanvas;
    std::map<Canvas, Camera> cameras;
    std::map<Canvas, Selection> selections;
    std::map<PlanId, std::vector<TaskId>> listFolds;
};

struct IViewStateService {
    virtual ~IViewStateService() = default;
    virtual ViewState state() const = 0;
    virtual Result<void> setState(const ViewState &view) = 0;
};

struct Placement {
    TaskId id;
    Point position;
};

enum class LayoutAction { Move, Align, Distribute, Reflow, RestoreSample };

struct ILayoutService {
    virtual ~ILayoutService() = default;
    virtual Result<Point> position(const TaskId &id) const = 0;
    virtual std::optional<Point> samplePosition(const TaskId &id) const = 0;
    virtual Result<void> moveNodes(const std::vector<Placement> &positions,
                                   LayoutAction action = LayoutAction::Move) = 0;
};

enum class ChangeKind {
    PlanCreated, TaskCreated, TaskEdited, BranchMoved, DependencyAdded, DependencyRemoved,
    FollowUpRecorded, Layout
};

struct UndoStep {
    ChangeKind kind;
    std::string title;
    LayoutAction action = LayoutAction::Move;
};

struct IUndoService {
    virtual ~IUndoService() = default;
    virtual std::optional<UndoStep> undoStep() const = 0;
    virtual std::optional<UndoStep> redoStep() const = 0;
    virtual Result<void> undo() = 0;
    virtual Result<void> redo() = 0;
};

struct Change {
    ChangeKind kind;
    std::vector<PlanId> plans;
    std::vector<TaskId> tasks;
    bool hierarchy = false;
    bool statistics = false;
    Replay replay = Replay::None;
    std::uint64_t replayId = 0;
};

struct ISubscription {
    virtual ~ISubscription() = default;
};

struct IChangeNotifier {
    virtual ~IChangeNotifier() = default;
    // Synchronous delivery on the calling thread. Release the handle to unsubscribe.
    [[nodiscard]] virtual std::unique_ptr<ISubscription> subscribe(
        std::function<void(const Change &)> callback) = 0;
};

}  // namespace roadmap
