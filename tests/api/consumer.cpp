// Compile-only consumer. This target has no Qt (including Qt Core) on its include path.
#include <roadmap/application.hpp>

#include <type_traits>

using namespace roadmap;

static_assert(!std::is_convertible_v<TaskId, PlanId>);
static_assert(!std::is_convertible_v<PlanId, TaskId>);
static_assert(!std::is_convertible_v<std::string, TaskId>);

Result<void> configureDepth(IProjectSession &session, std::optional<int> limit) {
    if (session.maxTaskDepth() == limit) return {};
    return session.setMaxTaskDepth(limit);
}

Scope branchOf(TaskId task) {
    return Scope::branch(task);
}

std::optional<Date> previousDeadline(const History &event) {
    if (event.type == HistoryType::EndDateChanged) {
        if (auto date = std::get_if<Date>(&event.before)) return *date;
    }
    return std::nullopt;
}

Result<TaskId> addTask(IProjectSession &session, PlanId plan, std::optional<TaskId> parent) {
    CreateTask request{plan, "Review", parent};
    request.owner = "";  // Explicitly clear instead of inheriting.
    request.endDate = Date{2027, 1, 1};
    auto added = session.tasks().createTask(request);
    if (!added && added.error.code == ErrorCode::ConfirmationRequired && added.error.impact) {
        // Example caller policy. Only approve a split with no affected downstream tasks.
        const auto &impact = *added.error.impact;
        if (impact.waiting.empty() && impact.completed.empty()) {
            request.confirmation = impact.token;
            return session.tasks().createTask(request);
        }
    }
    return added;
}

std::vector<TaskId> waitingFor(const IProjectSession &session, TaskId id) {
    auto item = session.query().task(id);
    if (item) return item.value.analysis.blockers;
    return {};
}

std::vector<TaskSummary> childrenOf(const IProjectSession &session, TaskId parent) {
    return session.query().list(Scope::children(parent)).value;
}

Result<void> place(IProjectSession &session, TaskId id) {
    if (!session.view().state().activePlan) return {{ErrorCode::NotFound, "no_plan"}};
    auto subscription = session.changes().subscribe([&session](const Change &change) {
        if (change.kind == ChangeKind::Layout) (void)session.undoService().undoStep();
    });
    return session.layout().moveNodes({{id, {12, 24}}});
}

// Minimal application client. The independent executable example links roadmap-core.
int createExample(const std::string &path) {
    auto app = makeApplication();
    auto created = app->createProject();
    if (!created) return 1;
    auto &project = *created.value;
    auto plan = project.plans().createPlan("Release");
    if (!plan) return 2;
    auto root = addTask(project, plan.value, std::nullopt);
    if (!root || !project.saveAs(path)) return 3;
    auto reopened = app->openProject(path);
    return reopened && reopened.value->query().task(root.value) ? 0 : 4;
}
