#include <roadmap/application.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace roadmap;

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

namespace {
const PlanId release{"release"};
const TaskId pack{"T-PACK"}, check{"T-CHECK"}, launch{"T-LAUNCH"};

void restoresViewsWithoutDirtyingOrNotifying() {
    auto app = makeMemoryApplication();
    auto session = app->createProject(InitialContent::Sample).value;
    int notifications = 0;
    auto subscription = session->changes().subscribe([&](const Change &) { ++notifications; });
    auto view = session->view().state();
    CHECK(view.activePlan == release);
    view.lastCanvas[release] = pack;
    view.selections[pack] = {check, {check}};
    view.cameras[pack] = {{45, 80}, 1.3};
    view.listFolds[release] = {pack};
    CHECK(session->view().setState(view));
    CHECK(!session->dirty() && !session->undoService().undoStep() && notifications == 0);
    CHECK(session->saveAs("views"));
    auto opened = app->openProject("views");
    CHECK(opened);
    const auto saved = opened.value->view().state();
    CHECK(saved.activePlan == release && saved.lastCanvas.at(release) == Canvas{pack});
    CHECK(saved.selections.at(pack).primary == check);
    CHECK(saved.cameras.at(pack).center.x == 45 && saved.cameras.at(pack).scale == 1.3);
    CHECK(saved.listFolds.at(release) == std::vector<TaskId>{pack});
}

void rejectsInvalidViewAtomically() {
    auto session = makeApplication()->createProject(InitialContent::Sample).value;
    const auto original = session->view().state();
    const auto reject = [&](auto change) {
        auto view = original;
        view.activePlan = PlanId{"platform"};
        change(view);
        auto result = session->view().setState(view);
        CHECK(!result && !result.error.field.empty());
        CHECK(session->view().state().activePlan == release && !session->dirty());
    };
    reject([](auto &v) { v.lastCanvas[release] = TaskId{"T-SEC"}; });
    reject([](auto &v) { v.cameras[TaskId{"release"}] = {}; });
    reject([](auto &v) { v.selections[pack] = {check, {check, launch}}; });
    reject([](auto &v) { v.cameras[pack] = {{0, 0}, 0}; });
    reject([](auto &v) { v.cameras[pack] = {{std::numeric_limits<double>::infinity(), 0}, 1}; });
    reject([](auto &v) { v.listFolds[release] = {pack, pack}; });
    reject([](auto &v) { v.listFolds[release] = {launch}; });
}
void layoutMovesAreOneStepAndRestoreTheSavedBaseline() {
    auto session = makeApplication()->createProject(InitialContent::Sample).value;
    auto &layout = session->layout();
    auto &stack = session->undoService();
    std::vector<Change> changes;
    auto subscription = session->changes().subscribe([&](const Change &c) {
        changes.push_back(c);
        CHECK(layout.position(pack).value.x == (c.replay == Replay::Undo ? 57 : 700));
    });
    CHECK(layout.position(pack) && layout.position(pack).value.x == 57);
    CHECK(layout.samplePosition(pack)->y == 180);
    CHECK(layout.moveNodes({{pack, {700, 300}}, {launch, {700, 600}}}, LayoutAction::Align));
    CHECK(changes.size() == 1 && changes.front().kind == ChangeKind::Layout);
    CHECK(stack.undoStep()->action == LayoutAction::Align && session->dirty());
    CHECK(stack.undo() && !session->dirty());
    CHECK(changes.size() == 2 && changes.back().replay == Replay::Undo);
    CHECK(!stack.undoStep() && stack.redoStep()->kind == ChangeKind::Layout);
    CHECK(layout.position(launch).value.y == 269);
    CHECK(stack.redo() && session->dirty() && layout.position(launch).value.y == 600);
    CHECK(layout.moveNodes({{pack, {700, 300}}}));
    CHECK(changes.size() == 3 && changes.back().replay == Replay::Redo);
    CHECK(!layout.moveNodes({{pack, {0, 0}}, {TaskId{"unknown"}, {0, 0}}}));
    CHECK(!layout.moveNodes({{pack, {0, 0}}, {pack, {1, 2}}}));
    CHECK(!layout.moveNodes({{pack, {0, std::numeric_limits<double>::quiet_NaN()}}}));
    CHECK(changes.size() == 3 && layout.position(pack).value.x == 700);
    CHECK(stack.undo() && !stack.undo() && !session->dirty() && changes.size() == 4);
}
void editingAnotherPlanPreservesCurrentWorkspace() {
    auto app = makeMemoryApplication();
    auto s = app->createProject(InitialContent::Sample).value;
    auto view = s->view().state();
    view.lastCanvas[release] = pack;
    view.selections[pack] = {check, {check}};
    view.cameras[pack] = {{11, 45}, 0.75};
    view.listFolds[release] = {pack};
    const PlanId other{"platform"};
    const TaskId review{"T-SEC"};
    view.selections[other] = {review, {review}};
    CHECK(s->view().setState(view));
    auto created = s->tasks().createTask({other, "新任务"});
    CHECK(created);
    const auto pos = s->layout().position(created.value);
    CHECK(pos);
    for (const auto &existing : {review, TaskId{"T-MATERIAL"}}) {
        const auto p = s->layout().position(existing).value;
        CHECK(std::abs(p.x - pos.value.x) >= 220 || std::abs(p.y - pos.value.y) >= 145);
    }
    CHECK(s->undoService().undoStep()->title == "新任务");
    CHECK(s->undoService().undo() && s->undoService().redo());
    CHECK(s->dependencies().addDependency({review, created.value}));
    CHECK(s->followUps().recordFollowUp({created.value, "确认", {}, true}));
    CHECK(s->saveAs("shared"));
    auto loaded = app->openProject("shared");
    CHECK(loaded);
    const auto saved = loaded.value->view().state();
    CHECK(saved.activePlan == release && saved.lastCanvas.at(release) == Canvas{pack});
    CHECK(saved.selections.at(pack).primary == check && saved.selections.at(other).primary == review);
    CHECK(saved.cameras.at(pack).center.x == 11 && saved.cameras.at(pack).scale == 0.75);
    CHECK(saved.listFolds.at(release) == std::vector<TaskId>{pack});
    CHECK(loaded.value->query().relations(created.value).value.predecessors == std::vector<TaskId>{review});
    CHECK(!loaded.value->undoService().undoStep());
}
void listMoveRestoresOnlyTheRelatedFolds() {
    auto app = makeMemoryApplication();
    auto s = app->createProject(InitialContent::Sample).value;
    const auto add = [&](std::string title, std::optional<TaskId> parent = {}) {
        auto result = s->tasks().createTask({release, std::move(title), parent});
        CHECK(result);
        return result.value;
    };
    const auto a = add("前端");
    const auto b = add("后端");
    const auto branch = add("联调", a);
    const auto leaf = add("联调详情", branch);
    const auto other = add("接口", b);
    auto view = s->view().state();
    view.lastCanvas[release] = branch;
    view.selections[branch] = {leaf, {leaf}};
    view.selections[a] = {branch, {branch}};
    view.listFolds[release] = {a, b, branch};
    CHECK(s->view().setState(view));
    CHECK(s->saveAs("before"));
    const auto initialX = s->layout().position(branch).value.x;
    const auto inner = s->layout().position(leaf).value;
    std::vector<Change> changes;
    auto sub = s->changes().subscribe([&](const Change &c) { changes.push_back(c); });
    MoveBranch move{branch, release, b};
    move.listMove = ListMove{{a, b, branch}, {a, branch}, 47};
    auto bad = move;
    bad.listMove->before.push_back(TaskId{"T-SEC"});
    CHECK(!s->tasks().moveBranch(bad));
    CHECK(!s->dirty() && changes.empty());
    CHECK(s->tasks().moveBranch(move));
    const auto moved = s->view().state();
    CHECK(moved.lastCanvas.at(release) == Canvas{branch});
    CHECK(moved.selections.count(a) == 0 && moved.selections.at(branch).primary == leaf);
    CHECK(moved.listFolds.at(release) == std::vector<TaskId>{branch});
    CHECK(s->query().task(a).value.analysis.leaf);
    const auto pos = s->layout().position(branch).value;
    const auto occupied = s->layout().position(other).value;
    CHECK(std::abs(pos.x - occupied.x) >= 220 || std::abs(pos.y - occupied.y) >= 145);
    CHECK(s->layout().position(leaf).value.x == inner.x && s->layout().position(leaf).value.y == inner.y);
    auto away = moved;
    away.activePlan = PlanId{"platform"};
    CHECK(s->view().setState(away));
    CHECK(s->undoService().undo());
    CHECK(s->query().task(branch).value.parent == a && s->layout().position(branch).value.x == initialX);
    CHECK(s->view().state().activePlan == away.activePlan && s->view().state().listFolds.at(release).size() == 3);
    CHECK(s->undoService().redo());
    CHECK(s->view().state().activePlan == away.activePlan && s->view().state().listFolds == moved.listFolds);
    CHECK(s->layout().position(branch).value.x == pos.x);
    CHECK(changes.size() == 3 && changes.back().replay == Replay::Redo && changes.back().replayId == 47);
    CHECK(s->save() && app->openProject("before"));
}
void creatingDraggingRenamingAndMovingFollowOneTimeline() {
    auto app = makeMemoryApplication();
    auto s = app->createProject().value;
    const auto plan = s->plans().createPlan("计划").value;
    CHECK(!s->undoService().undoStep());
    const auto root = s->tasks().createTask({plan, "父任务"}).value;
    CHECK(s->saveAs("timeline"));
    s = app->openProject("timeline").value;
    auto &stack = s->undoService();
    auto &tasks = s->tasks();
    auto &layout = s->layout();
    const auto id = tasks.createTask({plan, "初始名称"}).value;
    auto item = [&] { return s->query().task(id).value; };
    const auto original = layout.position(id).value;
    CHECK(layout.moveNodes({{id, {526, 340}}}));
    CHECK(tasks.editTask({id, "变更名称"}));
    MoveBranch move{id, plan, root, Point{44, 82}};
    move.navigate = true;
    CHECK(tasks.moveBranch(move));
    CHECK(s->view().state().lastCanvas.at(plan) == Canvas{root});
    CHECK(item().parent == root && layout.position(id).value.x == 44);
    CHECK(s->followUps().recordFollowUp({id, "不增撤销步骤", {}, true}));
    CHECK(stack.undoStep()->kind == ChangeKind::BranchMoved);
    CHECK(stack.undo() && !item().parent && layout.position(id).value.x == 526);
    CHECK(s->view().state().lastCanvas.at(plan) == Canvas{plan});
    CHECK(stack.undoStep()->title == "变更名称");
    CHECK(stack.undo() && item().title == "初始名称");
    CHECK(stack.undo() && layout.position(id).value.x == original.x);
    auto view = s->view().state();
    view.lastCanvas[plan] = id;
    view.cameras[id] = {{10, 20}, 1.25};
    CHECK(s->view().setState(view));
    CHECK(stack.undo() && item().archived && !stack.undoStep() && s->dirty());
    CHECK(s->view().state().cameras.count(id) == 0 && s->view().state().lastCanvas.at(plan) == Canvas{plan});
    CHECK(stack.redo() && !item().archived && item().title == "初始名称");
    CHECK(stack.redo() && layout.position(id).value.x == 526);
    CHECK(stack.redo() && item().title == "变更名称");
    CHECK(stack.redo() && item().parent == root && layout.position(id).value.x == 44);
    CHECK(!stack.redoStep() && s->save());
    auto read = app->openProject("timeline");
    CHECK(read && !read.value->undoService().undoStep());
    const auto history = read.value->query().history(id).value;
    CHECK(history.at(0).type == HistoryType::Created && history.back().replay == Replay::Redo);
    CHECK(std::count_if(history.begin(), history.end(), [](const auto &entry) {
        return entry.type == HistoryType::FollowUpRecorded && entry.text == "不增撤销步骤";
    }) == 1);
}
}  // namespace

int main() {
    try {
        restoresViewsWithoutDirtyingOrNotifying();
        rejectsInvalidViewAtomically();
        layoutMovesAreOneStepAndRestoreTheSavedBaseline();
        editingAnotherPlanPreservesCurrentWorkspace();
        listMoveRestoresOnlyTheRelatedFolds();
        creatingDraggingRenamingAndMovingFollowOneTimeline();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
