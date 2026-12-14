#pragma once

#include "queries.hpp"
#include "repository.hpp"
#include "confirmation.hpp"
#include "commands.hpp"

namespace roadmap::detail {

class ProjectSession final : public IProjectSession, private IPlanService, private ITaskService,
                             private IDependencyService, private IFollowUpService, private IUndoService,
                             private IChangeNotifier, private ILayoutService, private IViewStateService {
public:
    ProjectSession(std::shared_ptr<IProjectRepository> repository, ProjectDocument document, std::string path);
    std::string filePath() const override { return path_; }
    bool dirty() const override;
    Result<void> save() override;
    Result<void> saveAs(const std::string &path) override;
    Result<void> setMaxTaskDepth(std::optional<int> limit) override;
    std::optional<int> maxTaskDepth() const override { return depthLimit_; }
    int deepestTaskDepth() const override;
    IPlanService &plans() override { return *this; }
    ITaskService &tasks() override { return *this; }
    IDependencyService &dependencies() override { return *this; }
    IFollowUpService &followUps() override { return *this; }
    const IProjectQuery &query() const override { return queries_; }
    const IAnalysisService &analysis() const override { return queries_; }
    IUndoService &undoService() override { return *this; }
    IChangeNotifier &changes() override { return *this; }
    ILayoutService &layout() override { return *this; }
    IViewStateService &view() override { return *this; }

private:
    std::optional<int> depthLimit_;
    Error checkDepth(const TaskId &parent, std::optional<TaskId> moving = {}) const;
    Result<void> write(const std::string &path, bool saveAs);
    QHash<QString, QPointF> positions() const;
    void publish(Change change);
    void commit(Change change, Project::Reversal reversal, std::optional<ListMove> list = {},
                LayoutAction action = LayoutAction::Move);
    std::unique_ptr<ISubscription> subscribe(std::function<void(const Change &)> callback) override;
    Result<PlanId> createPlan(const std::string &name) override;

    Result<std::optional<Impact>> splitImpact(const TaskId &parent, std::optional<TaskId> moving) const override;
    Result<TaskId> createTask(const CreateTask &request) override;
    Result<void> editTask(const EditTask &request) override;
    Result<void> submitEdit(const EditTask &request, const char *operation);
    Result<void> moveBranch(const MoveBranch &request) override;
    Result<void> setStatus(const TaskId &id, Status status, const std::string &confirmation) override;
    Result<void> setMilestone(const TaskId &id, bool marked) override;
    Result<void> checkDependency(const Dependency &edge) const override;
    Result<void> addDependency(const Dependency &edge) override;
    Result<void> removeDependency(const Dependency &edge) override;
    Result<void> recordFollowUp(const RecordFollowUp &request) override;

    std::optional<UndoStep> undoStep() const override;
    std::optional<UndoStep> redoStep() const override;
    Result<void> undo() override;
    Result<void> redo() override;
    ViewState state() const override;
    Result<void> setState(const ViewState &view) override;
    Result<Point> position(const TaskId &id) const override;
    std::optional<Point> samplePosition(const TaskId &id) const override;
    Result<void> moveNodes(const std::vector<Placement> &positions, LayoutAction action) override;
    Result<QPointF> placement(const QString &canvas, const std::optional<Point> &requested) const;
    Result<void> applyMove(const MoveBranch &request, const QString &target, const QPointF &point,
                           Project::Reversal &reversal);
    Result<void> replay(bool undoing);
    void finishWorkspace(const Change &change);

    std::shared_ptr<IProjectRepository> repository_;
    ProjectDocument document_;
    Project &model_;
    CommandHistory commands_;
    Queries queries_;
    Confirmations confirmations_;
    std::string path_;
    bool businessChanged_ = false;
    QHash<QString, QPointF> savedPositions_;
    using Observer = std::function<void(const Change &)>;
    std::vector<std::weak_ptr<Observer>> observers_;
};

std::unique_ptr<IRoadmapApplication> application(std::shared_ptr<IProjectRepository> repository);

}  // namespace roadmap::detail
