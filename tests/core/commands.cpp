#include <roadmap/application.hpp>
#include <algorithm>
#include <thread>
#include <iostream>
#include <stdexcept>

using namespace roadmap;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

void childDefaultsAndSplit() {
    auto session = makeMemoryApplication()->createProject().value;
    auto &tasks = session->tasks();
    auto plan = session->plans().createPlan("发布").value;
    const Date limit{2026, 12, 31};
    CreateTask root{plan, "  开发  "};
    root.endDate.emplace(limit);
    root.owner = " 王 ";
    root.notes = "  备注  ";
    root.startDate = Date{2026, 10, 1};
    root.originalDue = root.followUp = root.startDate;
    root.milestone = true;
    const auto parent = tasks.createTask(root).value;
    auto added = session->query().task(parent).value;
    CHECK(added.title == "开发" && added.owner == "王" && added.notes == root.notes && added.milestone);
    CHECK(added.startDate == root.startDate && added.followUp == root.followUp && added.originalDue == root.originalDue);
    const auto next = tasks.createTask({plan, "交付"}).value;
    CHECK(session->dependencies().addDependency({parent, next}));
    CHECK(tasks.setStatus(parent, Status::Done));
    CHECK(session->saveAs("split-test.json"));
    unsigned count = 0;
    auto observer = session->changes().subscribe([&](const Change &) { ++count; });
    CreateTask child{plan, "默认", parent};
    auto pending = tasks.createTask(child);
    CHECK(!pending && pending.error.impact);
    auto impact = tasks.splitImpact(parent).value;
    CHECK(impact && impact->token == pending.error.impact->token);
    CHECK(impact->parentStatus == Status::Todo && impact->waiting == std::vector<TaskId>{next});
    CHECK(!count && !session->dirty());
    child.confirmation = impact->token;
    auto created = tasks.createTask(child);
    CHECK(created && count == 1);
    auto inherited = session->query().task(created.value).value;
    CHECK(inherited.endDate == limit && inherited.owner == "王" && inherited.parent == parent);
    CHECK(inherited.notes.empty() && !inherited.followUp && !inherited.startDate && !inherited.milestone);
    child.owner = "";
    child.endDate.emplace();
    const auto cleared = session->query().task(tasks.createTask(child).value).value;
    CHECK(!cleared.endDate && cleared.owner.empty());
    child.startDate = Date{2026, 2, 29};
    CHECK(tasks.createTask(child).error.field == "startDate");
    child.startDate = Date{2027, 1, 1};
    child.endDate.reset();
    CHECK(tasks.createTask(child).error.reason == "invalid_date_range");
    CHECK(count == 2);
    child.startDate.reset();
    child.owner = "李";
    const Date earlier{2026, 11, 30};
    child.endDate.emplace(earlier);
    const auto overridden = tasks.createTask(child);
    CHECK(overridden && tasks.editTask({parent, "开发", "赵"}));
    auto stored = session->query().task(overridden.value).value;
    CHECK(stored.endDate == earlier && stored.owner == "李");
    auto original = session->query().task(created.value).value;
    CHECK(original.endDate == limit && original.owner == "王");
}

void directAndInheritedWaitingAreIndependent() {
    auto session = makeMemoryApplication()->createProject().value;
    auto &tasks = session->tasks();
    auto &edges = session->dependencies();
    const auto plan = session->plans().createPlan("发布").value;
    const auto front = tasks.createTask({plan, "前端"}).value;
    const auto child = tasks.createTask({plan, "联调", front}).value;
    const auto api = tasks.createTask({plan, "接口"}).value;
    const auto current = [&] { return session->query().task(child).value.analysis; };
    CHECK(edges.addDependency({api, front}) && edges.addDependency({api, child}));
    CHECK(edges.removeDependency({api, child}));
    CHECK(current().blockers == std::vector<TaskId>{api});
    CHECK(edges.removeDependency({api, front}));
    CHECK(current().blockers.empty());
    CHECK(session->undoService().undo());
    auto preview = tasks.setStatus(child, Status::Done);
    CHECK(!preview && preview.error.impact && preview.error.impact->blockers.size() == 1);
    CHECK(preview.error.impact->blockers.front().declaredOn == front);
    CHECK(current().status == Status::Todo);
    CHECK(tasks.setStatus(child, Status::Done, preview.error.impact->token));
    CHECK(current().risk && tasks.setStatus(api, Status::Done));
    CHECK(current().status == Status::Done && current().blockers.empty() && !current().risk);
}

void inheritedConfirmationAndNotifications() {
    auto session = makeMemoryApplication()->createProject().value;
    const auto plan = session->plans().createPlan("计划").value;
    auto &tasks = session->tasks();
    auto &edges = session->dependencies();
    const auto front = tasks.createTask({plan, "前端"}).value;
    const auto child = tasks.createTask({plan, "联调", front}).value;
    const auto api = tasks.createTask({plan, "接口"}).value;
    CHECK(edges.addDependency({api, front}));
    CHECK(edges.addDependency({api, child}));
    CHECK(session->saveAs("project"));
    unsigned notifications = 0;
    const auto thread = std::this_thread::get_id();
    auto watch = session->changes().subscribe([&](const Change &change) {
        CHECK(std::this_thread::get_id() == thread);
        CHECK(std::find(change.tasks.begin(), change.tasks.end(), child) != change.tasks.end());
        CHECK(change.plans == std::vector<PlanId>{plan});
        if (!notifications) {
            CHECK(session->query().task(front).value.analysis.done == 1);
            CHECK(session->query().task(child).value.analysis.risk);
        }
        ++notifications;
    });
    EditTask edit{child, "联调完成"};
    edit.status = Status::Done;
    auto result = tasks.editTask(edit);
    CHECK(!result && result.error.impact && result.error.impact->blockers.size() == 2);
    CHECK(result.error.impact->blockers[0].declaredOn == child);
    CHECK(result.error.impact->blockers[1].declaredOn == front);
    CHECK(session->query().task(child).value.title == "联调");
    CHECK(!tasks.setStatus(child, Status::Done, result.error.impact->token));
    CHECK(tasks.setMilestone(front, false));
    CHECK(!session->dirty() && !notifications);
    edit.confirmation = result.error.impact->token;
    CHECK(tasks.editTask(edit));
    CHECK(tasks.editTask(edit));
    CHECK(notifications == 1);
    CHECK(tasks.setMilestone(front, true));
    CHECK(tasks.setMilestone(front, true));
    CHECK(notifications == 2);
    CHECK(tasks.setStatus(front, Status::Todo).error.reason == "derived_status");
    CHECK(edges.removeDependency({api, child}));
    CHECK(!edges.removeDependency({api, child}));
    CHECK(session->query().task(child).value.analysis.risk);
    CHECK(edges.removeDependency({api, front}));
    CHECK(!session->query().task(child).value.analysis.risk);
    CHECK(notifications == 4);
    watch.reset();
    CHECK(tasks.setStatus(child, Status::Doing));
    CHECK(notifications == 4);
}

void branchAndDependencyFailuresLeaveNoTraces() {
    auto session = makeMemoryApplication()->createProject().value;
    auto &tasks = session->tasks();
    auto &edges = session->dependencies();
    const auto plan = session->plans().createPlan("计划").value;
    const auto other = session->plans().createPlan("其他").value;
    const auto front = tasks.createTask({plan, "前端"}).value;
    const auto child = tasks.createTask({plan, "联调", front}).value;
    const auto back = tasks.createTask({plan, "后端"}).value;
    const auto api = tasks.createTask({plan, "接口", back}).value;
    CHECK(edges.addDependency({api, front}));
    CHECK(tasks.setStatus(api, Status::Done));
    CHECK(session->saveAs("test"));
    auto cycle = edges.addDependency({child, back});
    CHECK(!cycle && cycle.error.reason == "cycle" && !cycle.error.conflictPath.empty());
    CHECK(edges.addDependency({api, front}).error.reason == "duplicate");
    CHECK(tasks.moveBranch({child, other}).error.reason == "cross_plan");
    CHECK(tasks.moveBranch({front, plan, child}).error.reason == "descendant");
    CHECK(tasks.moveBranch({front, plan, api}).error.reason == "ancestor");
    MoveBranch move{child, plan, api};
    auto warning = tasks.moveBranch(move);
    CHECK(!warning && warning.error.impact);
    CHECK(warning.error.impact->waiting == std::vector<TaskId>{front});
    CHECK(!session->dirty() && session->query().task(child).value.parent == front);
    CHECK(session->query().history(child).value.size() == 1);
    move.confirmation = warning.error.impact->token;
    CHECK(tasks.moveBranch(move));
    CHECK(session->query().task(child).value.parent == api);
    CHECK(session->query().task(front).value.analysis.leaf);
    CHECK(session->query().task(front).value.analysis.blockers == std::vector<TaskId>{api});
    CHECK(session->undoService().undo());
    CHECK(session->query().task(child).value.parent == front);
    CHECK(session->query().task(api).value.analysis.status == Status::Done);
    CHECK(session->query().task(child).value.analysis.blockers.empty());
}

void invalidInputAndFollowUps() {
    auto app = makeMemoryApplication();
    auto session = app->createProject().value;
    const auto plan = session->plans().createPlan("发布").value;
    const auto task = session->tasks().createTask({plan, "跟进"}).value;
    CHECK(session->saveAs("project"));
    auto &follow = session->followUps();
    auto today = session->query().project().today;
    RecordFollowUp request{task, "   记录跟进：原始内容   "};
    CHECK(follow.recordFollowUp(request).error.reason == "missing_next_date");
    request.clearNext = true;
    request.effort = Effort{{}, 0.5};
    CHECK(follow.recordFollowUp(request).error.field == "effort.date");
    request.effort = Effort{today, 0.25};
    CHECK(follow.recordFollowUp(request).error.field == "effort.days");
    const std::string bad(1, char(0xff));
    CHECK(session->plans().createPlan(bad).error.reason == "invalid_utf8");
    CHECK(session->tasks().createTask({plan, bad}).error.reason == "invalid_utf8");
    CHECK(follow.recordFollowUp({task, bad, {}, true}).error.reason == "invalid_utf8");
    CHECK(!session->dirty());
    request.effort->days = 0.5;
    CHECK(follow.recordFollowUp(request));
    CHECK(session->save());
    auto reopened = app->openProject("project").value;
    CHECK(reopened && reopened->analysis().metrics(Scope::project()).value.effort == 0.5);
    auto history = reopened->query().history(task).value;
    CHECK(history.at(1).type == HistoryType::FollowUpRecorded && history.at(1).text == request.text);
    CHECK(history.at(1).recordedOn == today);
}

// The same confirmation cannot authorize an additional source of waiting.
int staleRiskConfirmation() {
    auto session = makeApplication()->createProject(InitialContent::Sample).value;
    auto &tasks = session->tasks();
    auto &edges = session->dependencies();
    const TaskId launch{"T-LAUNCH"};
    const auto request = tasks.setStatus(launch, Status::Done);
    if (request.error.code != ErrorCode::ConfirmationRequired || !request.error.impact ||
        request.error.impact->blockers.size() != 1 || session->dirty()) {
        std::cerr << "Expected a risk preview without mutation, got " << request.error.reason;
        return 1;
    }
    auto added = tasks.createTask({{"release"}, "临时复核"});
    if (!added || !edges.addDependency({added.value, launch})) return 2;
    unsigned changes = 0;
    auto watch = session->changes().subscribe([&](const auto &) { ++changes; });
    auto stale = tasks.setStatus(launch, Status::Done, request.error.impact->token);
    if (stale || !stale.error.impact || stale.error.impact->blockers.size() != 2 || changes) return 3;
    auto accepted = tasks.setStatus(launch, Status::Done, stale.error.impact->token);
    if (!accepted || changes != 1 || !session->query().task(launch).value.analysis.risk) return 4;
    return 0;
}

int main() {
    try {
        childDefaultsAndSplit();
        directAndInheritedWaitingAreIndependent();
        inheritedConfirmationAndNotifications();
        branchAndDependencyFailuresLeaveNoTraces();
        invalidInputAndFollowUps();
        return staleRiskConfirmation();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
