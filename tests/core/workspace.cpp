#include <roadmap/application.hpp>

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
}  // namespace

int main() {
    try {
        restoresViewsWithoutDirtyingOrNotifying();
        rejectsInvalidViewAtomically();
        layoutMovesAreOneStepAndRestoreTheSavedBaseline();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
