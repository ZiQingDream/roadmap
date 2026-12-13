#include <roadmap/application.hpp>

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

int main() {
    try {
        independentSessions();
        auto memory = makeMemoryApplication();
        saveAndReopen(*memory, "canvas");
        scopedSnapshots(*memory, "sample");
        CHECK(makeMemoryApplication()->openProject("canvas").error.code == ErrorCode::IoError);
        const auto directory = std::filesystem::current_path() /
            ("roadmap-core-" + std::to_string(std::random_device{}()));
        CHECK(std::filesystem::create_directory(directory));
        const auto file = directory / std::filesystem::u8path("画布.json");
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
