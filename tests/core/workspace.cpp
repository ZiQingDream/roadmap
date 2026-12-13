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
}  // namespace

int main() {
    try {
        restoresViewsWithoutDirtyingOrNotifying();
        rejectsInvalidViewAtomically();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
