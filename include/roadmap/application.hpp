#pragma once

#include "commands.hpp"
#include "snapshots.hpp"
#include "workspace.hpp"

namespace roadmap {

struct IPlanService {
    virtual ~IPlanService() = default;
    virtual Result<PlanId> createPlan(const std::string &name) = 0;
};

struct ITaskService {
    virtual ~ITaskService() = default;
    virtual Result<std::optional<Impact>> splitImpact(const TaskId &parent,
                                                      std::optional<TaskId> moving = {}) const = 0;
    virtual Result<TaskId> createTask(const CreateTask &request) = 0;
    virtual Result<void> editTask(const EditTask &request) = 0;
    virtual Result<void> moveBranch(const MoveBranch &request) = 0;
    virtual Result<void> setStatus(const TaskId &id, Status status, const std::string &confirmation = {}) = 0;
    virtual Result<void> setMilestone(const TaskId &id, bool marked) = 0;
};

struct IDependencyService {
    virtual ~IDependencyService() = default;
    virtual Result<void> checkDependency(const Dependency &edge) const = 0;
    virtual Result<void> addDependency(const Dependency &edge) = 0;
    virtual Result<void> removeDependency(const Dependency &edge) = 0;
};

struct IFollowUpService {
    virtual ~IFollowUpService() = default;
    virtual Result<void> recordFollowUp(const RecordFollowUp &request) = 0;
};

struct IProjectQuery {
    virtual ~IProjectQuery() = default;
    virtual ProjectSummary project() const = 0;
    virtual Result<TaskSummary> task(const TaskId &id) const = 0;
    virtual Result<std::string> path(const TaskId &id) const = 0;
    virtual Result<Relations> relations(const TaskId &id) const = 0;
    virtual Result<std::vector<History>> history(const TaskId &id) const = 0;
    virtual Result<std::vector<TaskId>> taskIds(const Scope &scope) const = 0;
    virtual Result<std::vector<TaskSummary>> list(const Scope &scope) const = 0;
    virtual Result<std::vector<TaskId>> timeline(const Scope &scope) const = 0;
    virtual Result<std::vector<SearchHit>> search(const PlanId &plan, const std::string &text) const = 0;
};

struct IAnalysisService {
    virtual ~IAnalysisService() = default;
    virtual Result<Metrics> metrics(const Scope &scope) const = 0;
    virtual Result<std::vector<FollowUp>> recentFollowUps(const PlanId &plan) const = 0;
    virtual Result<std::optional<TaskId>> focusMilestone(const PlanId &plan) const = 0;
};

// Service references expire with the session. Value snapshots remain usable.
struct IProjectSession {
    virtual ~IProjectSession() = default;
    virtual std::string filePath() const = 0;
    virtual bool dirty() const = 0;
    virtual Result<void> save() = 0;
    virtual Result<void> saveAs(const std::string &path) = 0;

    // Session policy only. nullopt removes the limit. Top-level tasks are at depth 1.
    virtual Result<void> setMaxTaskDepth(std::optional<int> limit) = 0;
    virtual std::optional<int> maxTaskDepth() const = 0;
    virtual int deepestTaskDepth() const = 0;

    virtual IPlanService &plans() = 0;
    virtual ITaskService &tasks() = 0;
    virtual IDependencyService &dependencies() = 0;
    virtual IFollowUpService &followUps() = 0;
    virtual const IProjectQuery &query() const = 0;
    virtual const IAnalysisService &analysis() const = 0;
    virtual IUndoService &undoService() = 0;
    virtual IChangeNotifier &changes() = 0;
    virtual ILayoutService &layout() = 0;
    virtual IViewStateService &view() = 0;
};

enum class InitialContent { Empty, Sample };
using Session = std::unique_ptr<IProjectSession>;

struct IRoadmapApplication {
    virtual ~IRoadmapApplication() = default;
    virtual Result<Session> createProject(InitialContent content = InitialContent::Empty) = 0;
    virtual Result<Session> openProject(const std::string &path) = 0;
};

std::unique_ptr<IRoadmapApplication> makeApplication();
std::unique_ptr<IRoadmapApplication> makeMemoryApplication();

// Reserve an export destination against rotating logs before writing to it.
void protectFile(const std::string &path);

}  // namespace roadmap
