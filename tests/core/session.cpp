#include <roadmap/application.hpp>

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <random>
#include <stdexcept>

using namespace roadmap;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

void independentSessions() {
    auto app = makeApplication();
    auto a = app->createProject();
    auto b = app->createProject();
    CHECK(a && b);
    CHECK(!a.value->dirty() && !b.value->dirty());
    auto plan = a.value->plans().createPlan(" 发布计划 ");
    CHECK(plan);
    CHECK(a.value->dirty() && a.value->query().project().plans.front().name == "发布计划");
    CHECK(!b.value->dirty() && b.value->query().project().plans.empty());
}

// AC-04–07, 09 and 17 use the same identities across two open sessions.
void twoPlansAndTwoSessions(IRoadmapApplication &app, const std::string &path) {
    auto first = app.createProject().value;
    const auto release = first->plans().createPlan("发布计划").value;
    const auto platform = first->plans().createPlan("平台计划").value;
    const auto add = [&](const CreateTask &request) {
        const auto task = first->tasks().createTask(request);
        CHECK(task);
        return task.value;
    };
    const auto front = add({release, "前端"});
    const auto joint = add({release, "联调", front});
    const auto back = add({release, "后端"});
    const auto api = add({release, "接口", back});
    const auto other = add({release, "联调", back});
    const auto platformFront = add({platform, "前端"});
    const auto outside = add({platform, "联调", platformFront});
    CHECK(first->dependencies().addDependency({api, front}));
    auto view = first->view().state();
    view.activePlan = release;
    view.lastCanvas[release] = front;
    view.lastCanvas[platform] = outside;  // A leaf has a valid, empty subtask canvas.
    view.listFolds[release] = {back};
    view.listFolds[platform] = {platformFront};
    view.selections[front] = {joint, {joint}};
    view.cameras[front] = {{50, 75}, 1.25};
    CHECK(first->view().setState(view));
    CHECK(first->saveAs(path));
    auto second = app.openProject(path).value;
    CHECK(second);
    CHECK(second->view().state().lastCanvas.at(platform) == Canvas{outside});
    const auto empty = second->query().list(Scope::children(outside));
    CHECK(empty && empty.value.empty());
    const auto &query = first->query();
    const auto &analysis = first->analysis();
    auto copy = query.task(joint).value;
    copy.title = "仅在本地修改";
    CHECK(query.task(joint).value.title == "联调");
    const auto hits = query.search(release, "联调").value;
    CHECK(hits.size() == 2 && hits.front().path != hits.back().path);
    CHECK(query.search(platform, "联调").value.at(0).id == outside);
    CHECK(query.list(Scope::plan(release)).value.size() == 5);
    CHECK((query.taskIds(Scope::branch(back)).value == std::vector<TaskId>{back, api, other}));
    CHECK(query.taskIds(Scope::children(front)).value == std::vector<TaskId>{joint});
    CHECK(analysis.metrics(Scope::project()).value.completeTotal == 4);
    CHECK(analysis.recentFollowUps(release).value.empty());
    CHECK(first->view().state().lastCanvas.at(release) == Canvas{front});
    unsigned events = 0, unrelated = 0;
    auto watch = first->changes().subscribe([&](const Change &change) {
        if (++events != 1) return;
        for (const auto &id : {api, back, front, joint})
            CHECK(std::find(change.tasks.begin(), change.tasks.end(), id) != change.tasks.end());
        auto state = query.task(back).value.analysis;
        CHECK(state.done == 1 && state.total == 2);
        CHECK(query.task(joint).value.analysis.blockers.empty());
    });
    auto quiet = second->changes().subscribe([&](const Change &) { ++unrelated; });
    const auto progress = [&] {
        auto value = analysis.metrics(Scope::plan(release)).value;
        CHECK(value.completeTotal == 3);
        return value.completeDone;
    };
    CHECK(first->tasks().setStatus(api, Status::Done));
    CHECK(events == 1 && progress() == 1);
    CHECK(first->tasks().setMilestone(front, true));
    CHECK(first->tasks().setMilestone(api, true));
    CHECK(progress() == 1);
    CHECK(first->tasks().setStatus(api, Status::Todo) && progress() == 0);
    CHECK(first->tasks().editTask({joint, "前端验收"}));
    CHECK(first->tasks().moveBranch({joint, release, back}));
    CHECK(query.path(joint).value == "发布计划 / 后端 / 前端验收");
    CHECK(first->undoService().undo() && query.task(joint).value.parent == front);
    CHECK(first->saveAs(path + ".copy"));
    CHECK(!unrelated && second->filePath() == path && !second->dirty());
    CHECK(!second->undoService().undoStep() && second->query().task(joint).value.title == "联调");
    auto snapshot = query.task(joint).value;
    first.reset();
    auto reopened = app.openProject(path + ".copy").value;
    CHECK(reopened && !reopened->undoService().undoStep());
    CHECK(reopened->tasks().editTask({joint, "复测"}));
    CHECK(events == 7 && snapshot.title == "前端验收" && snapshot.parent == front);
}

void saveAndReopen(IRoadmapApplication &app, const std::string &path) {
    auto created = app.createProject();
    CHECK(created);
    auto &session = *created.value;
    CHECK(session.filePath().empty());
    CHECK(session.save().error.code == ErrorCode::InvalidArgument);
    CHECK(session.saveAs(path));
    auto empty = app.openProject(path);
    CHECK(empty && empty.value->query().project().plans.empty());
    auto plan = session.plans().createPlan("空计划");
    CHECK(plan && session.dirty());
    CHECK(session.save() && !session.dirty());
    auto opened = app.openProject(path);
    CHECK(opened && !opened.value->dirty());
    CHECK(opened.value->filePath() == path);
    CHECK(opened.value->query().project().plans.at(0).id == plan.value);
    CHECK(opened.value->query().taskIds(Scope::plan(plan.value)).value.empty());
    CHECK(empty.value->query().project().plans.empty());
}

void scopedSnapshots(IRoadmapApplication &app, const std::string &path) {
    auto created = app.createProject(InitialContent::Sample);
    CHECK(created);
    auto &session = *created.value;
    const auto root = TaskId{"T-PACK"};
    const auto top = session.query().list(Scope::children(PlanId{"release"}));
    CHECK(top && top.value.size() == 4);
    const auto branch = session.query().list(Scope::branch(root));
    CHECK(branch && branch.value.size() == 4 && branch.value.front().id == root);
    CHECK(session.query().list(Scope::children(root)).value.size() == 3);
    CHECK(session.query().search({"release"}, "联调").value.empty());
    CHECK(session.query().search({"platform"}, "安全").value.at(0).path == "平台计划 / 安全评审");
    CHECK(session.query().relations({"M-RELEASE"}).value.predecessors.at(0).value == "T-CHECK");
    CHECK(session.analysis().metrics(Scope::branch(root)).value.completeDone == 3);
    CHECK(session.query().task({"missing"}).error.code == ErrorCode::NotFound);
    CHECK(session.query().list(Scope::plan(PlanId{"T-PACK"})).error.code == ErrorCode::NotFound);
    CHECK(!session.dirty() && session.saveAs(path));
    auto copy = session.query().task(root);
    created.value.reset();
    copy.value.title = "本地修改";
    CHECK(copy.value.analysis.done == 3);
    auto opened = app.openProject(path);
    CHECK(opened && opened.value->query().task(root).value.title == "发布准备");
}

void typedFollowUpOverridesMessageLanguage(const std::filesystem::path &file) {
    const std::string fixture = R"({
        "format":"roadmap-canvas","version":2,
        "project":{"title":"Project","plans":[{"id":"p","name":"Plan"}],
            "nodes":[
                {"id":"a","title":"A","planId":"p","parentId":"","owner":"","notes":"",
                 "status":"todo","milestone":false,"archived":false,"riskAccepted":false,
                 "originalDue":null,"startDate":null,"endDate":null,"followUp":"2021-01-10","completedOn":null,
                 "history":[{"type":"follow_up_recorded","at":"2021-01-11T05:00:00.000Z",
                             "payload":{"text":"  Meeting  ","recordedOn":"2021-01-10"}}]},
                {"id":"b","title":"B","planId":"p","parentId":"","owner":"","notes":"",
                 "status":"todo","milestone":false,"archived":false,"riskAccepted":false,
                 "originalDue":null,"startDate":null,"endDate":null,"followUp":"2021-01-10","completedOn":null,
                 "history":[{"type":"notes_changed","at":"2021-01-10T05:00:00.000Z",
                             "payload":{"before":"","after":"记录跟进"}}]}
            ],"dependencies":[],"efforts":[],"positions":{"p":{"a":{"x":0,"y":0},"b":{"x":300,"y":0}}}},
        "view":{"activeScope":"p","lastCanvas":{"p":"p"},"selections":{},"listFolds":{},"cameras":{}}
    })";
    auto app = makeApplication();
    const auto rejects = [&](const std::string &field, const std::string &malformed) {
        auto candidate = fixture;
        candidate.replace(candidate.find(field), field.size(), malformed);
        std::ofstream(file) << candidate;
        CHECK(app->openProject(file.u8string()).error.code == ErrorCode::InvalidDocument);
    };
    rejects("2021-01-10T05:00:00.000Z", "invalid");
    rejects(R"("followUp":"2021-01-10")", R"("followUp":"2021-01-10T05:00:00.000Z")");
    rejects(R"("followUp":"2021-01-10")", R"("followUp":"0000-01-01")");
    rejects("2021-01-10T05:00:00.000Z", "2021-01-10T24:00:00.000Z");
    // Nanosecond system_clock implementations end well before 9999.
    constexpr auto year9999 = std::chrono::milliseconds(253370764800000LL);
    if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::duration::max()) < year9999)
        rejects("2021-01-10T05:00:00.000Z", "9999-01-01T00:00:00.000Z");
    rejects("follow_up_recorded", "unknown");
    rejects(R"("recordedOn":"2021-01-10")", R"("recordedOn":"2021-02-30")");
    rejects(R"("efforts":[])", R"("efforts":[{"nodeId":"a","date":"2021-01-10","days":0.25}])");
    std::ofstream(file) << fixture;
    for (int pass = 0; pass < 2; ++pass) {
        auto opened = app->openProject(file.u8string());
        CHECK(opened);
        auto rows = opened.value->analysis().recentFollowUps({"p"});
        CHECK(rows && rows.value.size() == 1 && rows.value.front().id.value == "b");
        CHECK(rows.value.front().reasons == std::vector<FollowUpReason>{FollowUpReason::Missed});
        auto history = opened.value->query().history({"a"});
        CHECK(history && history.value.size() == 1);
        CHECK(history.value.front().type == HistoryType::FollowUpRecorded);
        CHECK(history.value.front().text == "  Meeting  ");
        CHECK((history.value.front().recordedOn == Date{2021, 1, 10}));
        CHECK(opened.value->save());
    }
}

void failedSaveAndInvalidCandidate(const std::filesystem::path &file) {
    auto app = makeApplication();
    auto opened = app->openProject(file.u8string());
    CHECK(opened);
    auto &session = *opened.value;
    CHECK(session.plans().createPlan("新增"));
    const auto invalid = file.parent_path() / "invalid.json";
    CHECK(app->openProject(invalid.u8string()).error.code == ErrorCode::IoError);
    CHECK(session.saveAs((invalid / "missing.json").u8string()).error.code == ErrorCode::IoError);
    CHECK(session.dirty() && session.filePath() == file.u8string());
    CHECK(app->openProject(file.u8string()).value->query().project().plans.size() == 1);
    std::ofstream(invalid) << R"({"format":"roadmap-canvas","version":1})";
    auto rejected = app->openProject(invalid.u8string());
    CHECK(rejected.error.code == ErrorCode::InvalidDocument && rejected.error.reason == "unsupported_version");
    CHECK(session.query().project().plans.size() == 2);
    CHECK(session.save() && !session.dirty());
    CHECK(app->openProject(file.u8string()).value->query().project().plans.size() == 2);
    CHECK(session.saveAs(file.u8string() + std::string(1, '\0') + "truncated").error.code == ErrorCode::InvalidArgument);
    CHECK(session.filePath() == file.u8string());
    std::filesystem::remove(invalid);
}

void depthPolicy(IRoadmapApplication &app, const std::string &file) {
    auto s = app.createProject().value;
    CHECK(!s->maxTaskDepth() && s->deepestTaskDepth() == 0);
    auto plan = s->plans().createPlan("发布").value;
    const auto add = [&](std::string title, std::optional<TaskId> parent = {}) {
        auto result = s->tasks().createTask({plan, title, parent});
        CHECK(result);
        return result.value;
    };
    CHECK(s->setMaxTaskDepth(1));
    auto a = add("A");
    CHECK(!s->tasks().createTask({plan, "B", a}));
    CHECK(s->setMaxTaskDepth({}));
    auto b = add("B", a), c = add("C", b), d = add("D", c), e = add("E", d);
    auto r1 = add("R1"), r2 = add("R2", r1), r3 = add("R3", r2), r4 = add("R4", r3);
    auto p = add("P"), child = add("P1", p), leaf = add("已完成", child);
    CHECK(s->tasks().setStatus(leaf, Status::Done));
    auto x = add("X");
    CHECK(s->dependencies().addDependency({x, a}));
    CHECK(s->saveAs(file));
    auto other = app.openProject(file).value;
    auto preview = s->tasks().splitImpact(leaf);
    CHECK(preview && preview.value);
    int events = 0;
    auto watch = s->changes().subscribe([&](const Change &) { ++events; });
    CHECK(s->setMaxTaskDepth(3));
    CHECK(!s->setMaxTaskDepth(0) && s->maxTaskDepth() == 3);
    CHECK(!other->maxTaskDepth() && other->tasks().createTask({plan, "第四层", c}));
    CreateTask extra{plan, "里程碑", leaf};
    extra.milestone = true;
    extra.confirmation = preview.value->token;
    auto rejected = s->tasks().createTask(extra);
    CHECK(!rejected && rejected.error.depth && rejected.error.depth->projected == 4);
    CHECK(rejected.error.depth->limit == 3 && !s->tasks().splitImpact(leaf));
    CHECK(s->deepestTaskDepth() == 5 && s->query().task(a).value.analysis.total == 1);
    CHECK(s->query().task(e).value.analysis.blockers == std::vector<TaskId>{x});
    for (const auto &target : {r3, r4}) {
        const int depth = target == r3 ? 5 : 6;
        CHECK(s->tasks().splitImpact(target, d).error.depth->projected == depth);
        CHECK(s->tasks().moveBranch({d, plan, target}).error.depth->projected == depth);
    }
    CHECK(s->tasks().moveBranch({child, plan, r2}).error.depth->projected == 4);
    CHECK(events == 0 && !s->dirty());
    for (const auto &target : {r1, r2}) {
        CHECK(s->tasks().moveBranch({d, plan, target}));
        CHECK(s->undoService().undo() && s->deepestTaskDepth() == 5);
    }
    CHECK(!s->dependencies().addDependency({e, a}));
    CHECK(s->tasks().editTask({e, "深层修改"}));
    CHECK(s->followUps().recordFollowUp({e, "跟进", {}, true}));
    CHECK(s->tasks().setStatus(e, Status::Doing));
    CHECK(s->save() && app.openProject(file).value->query().task(e).value.title == "深层修改");
    CHECK(s->setMaxTaskDepth({}));
    auto newId = add("第四层", c);
    CHECK(s->undoService().undo() && s->setMaxTaskDepth(3));
    CHECK(s->undoService().redo() && s->query().task(newId));
}

int main() {
    try {
        independentSessions();
        auto memory = makeMemoryApplication();
        twoPlansAndTwoSessions(*memory, "plans");
        saveAndReopen(*memory, "canvas");
        scopedSnapshots(*memory, "sample");
        CHECK(makeMemoryApplication()->openProject("canvas").error.code == ErrorCode::IoError);
        const auto directory = std::filesystem::current_path() /
            ("roadmap-core-" + std::to_string(std::random_device{}()));
        CHECK(std::filesystem::create_directory(directory));
        const auto file = directory / std::filesystem::u8path("画布.json");
        depthPolicy(*makeApplication(), file.u8string());
        twoPlansAndTwoSessions(*makeApplication(), file.u8string());
        std::filesystem::remove(std::filesystem::u8path(file.u8string() + ".copy"));
        saveAndReopen(*makeApplication(), file.u8string());
        failedSaveAndInvalidCandidate(file);
        scopedSnapshots(*makeApplication(), file.u8string());
        typedFollowUpOverridesMessageLanguage(file);
        std::filesystem::remove(file);
        std::filesystem::remove(directory);
    } catch (const std::exception &e) {
        std::cerr << "Failure: " << e.what() << '\n';
        return 1;
    }
}
