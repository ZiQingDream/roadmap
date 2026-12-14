#include <roadmap/application.hpp>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>
#include <utility>

using namespace roadmap;

namespace {

const PlanId release{"release"}, platform{"platform"};
const TaskId pack{"T-PACK"}, check{"T-CHECK"}, launch{"T-LAUNCH"}, milestone{"M-RELEASE"};

struct LogEntry {
    QtMsgType level;
    QString message;
};

QList<LogEntry> entries;
bool failedAtCommit = false;

void capture(QtMsgType level, const QMessageLogContext &context, const QString &message) {
    if (qstrcmp(context.category, "roadmap.project") == 0) entries.append({level, message});
    if (qstrcmp(context.category, "roadmap.canvas") == 0 && message.contains("phase=commit"))
        failedAtCommit = true;
}

bool hasEntry(QtMsgType level, const char *operation, const char *result, const char *context = "") {
    return std::any_of(entries.cbegin(), entries.cend(), [=](const LogEntry &entry) {
        return entry.level == level && entry.message.contains(QLatin1String(operation)) &&
               entry.message.contains(QLatin1String(result)) && entry.message.contains(QLatin1String(context));
    });
}

template<class T>
T require(Result<T> result) {
    if (!result) throw std::runtime_error(result.error.reason + " " + result.error.diagnostic);
    return std::move(result.value);
}

bool contains(const std::vector<TaskId> &ids, TaskId id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

struct Document {
    QTemporaryDir folder;
    const QString fileName = folder.filePath("test.json");
    const std::string path = fileName.toStdString();

    Document() {
        if (!folder.isValid()) throw std::runtime_error("Cannot create test directory");
    }

    QJsonObject read() const {
        QFile file(fileName);
        if (!file.open(QIODevice::ReadOnly)) throw std::runtime_error("Cannot open test document");
        const auto doc = QJsonDocument::fromJson(file.readAll());
        if (!doc.isObject()) throw std::runtime_error("Invalid JSON");
        return doc.object();
    }

    void write(const QJsonObject &root) const {
        QFile file(fileName);
        const auto data = QJsonDocument(root).toJson();
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.flush())
            throw std::runtime_error("Cannot write test document");
    }
};

struct Fixture {
    explicit Fixture(InitialContent content = InitialContent::Empty)
        : session(require(app->createProject(content))) {}

    std::unique_ptr<IRoadmapApplication> app = makeApplication();
    Session session;

    PlanId plan(const std::string &name = "发布") { return require(session->plans().createPlan(name)); }

    TaskId add(PlanId plan, std::string title, std::optional<TaskId> parent = {},
               std::optional<Point> point = {}, bool milestone = false) {
        CreateTask request{plan, title, parent};
        request.position = point;
        request.milestone = milestone;
        return require(session->tasks().createTask(request));
    }

    TaskSummary task(TaskId id) const { return require(session->query().task(id)); }
    std::vector<TaskId> ids(Scope scope) const { return require(session->query().taskIds(scope)); }
    std::vector<History> history(TaskId id) const { return require(session->query().history(id)); }
    Relations relations(TaskId id) const { return require(session->query().relations(id)); }
    Metrics metrics(Scope scope) const { return require(session->analysis().metrics(scope)); }

    bool at(TaskId id, Point point) const {
        const auto pos = require(session->layout().position(id));
        return pos.x == point.x && pos.y == point.y;
    }
};

}  // namespace

class ProjectLoggingTest : public QObject {
    Q_OBJECT

private slots:
    void init() {
        entries.clear();
        previousHandler_ = qInstallMessageHandler(capture);
    }

    void cleanup() { qInstallMessageHandler(previousHandler_); }

    void followUpDocumentKeepsVerbatimTextAndObservationDay() {
        Fixture f;
        const auto plan = f.plan("Plan");
        const auto id = f.add(plan, "Task");
        const auto today = f.session->query().project().today;
        const std::string text = "  A different language  ";
        const Date next{2027, 1, 1};
        QVERIFY(f.session->followUps().recordFollowUp({id, text, next, false, Effort{today, 0.5}}));
        const auto step = f.session->undoService().undoStep();
        QVERIFY(step && step->kind == ChangeKind::TaskCreated);
        Document doc;
        QVERIFY(f.session->saveAs(doc.path));
        const auto before = doc.read();
        f.session = require(f.app->openProject(doc.path));
        QVERIFY(!f.session->undoService().undoStep());
        QVERIFY(f.task(id).followUp == next);
        int records = 0, efforts = 0;
        for (const auto &event : f.history(id)) {
            if (event.type == HistoryType::FollowUpRecorded) {
                ++records;
                const auto instant = std::chrono::duration_cast<std::chrono::milliseconds>(event.at.time_since_epoch());
                const auto day = QDateTime::fromMSecsSinceEpoch(instant.count()).date();
                const Date recorded{day.year(), day.month(), day.day()};
                QVERIFY(event.text == text && event.recordedOn == recorded);
            } else if (event.type == HistoryType::EffortRecorded) {
                ++efforts;
                QVERIFY(event.effort && event.effort->date == today && event.effort->days == 0.5);
            }
        }
        QCOMPARE(records, 1);
        QCOMPARE(efforts, 1);
        QCOMPARE(f.metrics(Scope::plan(plan)).effort, 0.5);
        QVERIFY(f.session->save());
        QCOMPARE(doc.read(), before);
        for (const auto &entry : entries) QVERIFY(!entry.message.contains("different language"));
    }

    void historyPreservesChangeValuesAfterReplayAndReopening() {
        Fixture f;
        const auto plan = f.plan("Plan");
        const auto parent = f.add(plan, "Parent");
        const auto id = f.add(plan, "Task");
        EditTask edit{id, "Renamed"};
        edit.endDate = Date{2027, 1, 3};
        edit.status = Status::Done;
        QVERIFY(f.session->tasks().editTask(edit));
        edit.endDate.reset();
        edit.status = Status::Todo;
        QVERIFY(f.session->tasks().editTask(edit));
        QVERIFY(f.session->tasks().moveBranch({id, plan, parent}));
        QVERIFY(f.session->undoService().undo());
        QVERIFY(f.session->undoService().redo());
        QVERIFY(f.session->tasks().editTask({parent, "Changed"}));
        Document doc;
        QVERIFY(f.session->saveAs(doc.path));
        const auto before = doc.read();
        const auto original = f.history(id);
        f.session = require(f.app->openProject(doc.path));
        QVERIFY(f.session->save());
        QCOMPARE(doc.read(), before);
        const auto events = f.history(id);
        QVERIFY(!events.empty() && events.front().type == HistoryType::Created);
        QCOMPARE(events.size(), original.size());
        int dates = 0, statuses = 0, moves = 0;
        for (size_t i = 0; i < events.size(); ++i) {
            const auto &event = events[i];
            QVERIFY(event.task == id && event.at == original[i].at);
            if (event.type == HistoryType::EndDateChanged) {
                const auto &setDate = dates == 0 ? event.after : event.before;
                QVERIFY((std::get<Date>(setDate) == Date{2027, 1, 3}));
                QVERIFY(std::holds_alternative<std::monostate>(dates == 0 ? event.before : event.after));
                ++dates;
            } else if (event.type == HistoryType::StatusChanged) {
                QVERIFY(std::get<Status>(event.before) == (statuses == 0 ? Status::Todo : Status::Done));
                QVERIFY(std::get<Status>(event.after) == (statuses == 0 ? Status::Done : Status::Todo));
                ++statuses;
            } else if (event.type == HistoryType::Moved) {
                QVERIFY(event.replay == (moves == 0 ? Replay::None : moves == 1 ? Replay::Undo : Replay::Redo));
                const auto &to = std::get<Location>(moves == 1 ? event.before : event.after);
                QVERIFY(to.parent == parent && to.plan == plan && to.path == "Plan / Parent");
                QVERIFY(!std::get<Location>(moves == 1 ? event.after : event.before).parent);
                ++moves;
            }
        }
        QCOMPARE(dates, 2);
        QCOMPARE(statuses, 2);
        QCOMPARE(moves, 3);
    }

    void recursiveProgressCountsOnlyLeaves() {
        Fixture f;
        const auto plan = f.plan();
        const auto development = f.add(plan, "开发");
        const auto frontend = f.add(plan, "前端", development);
        const auto backend = f.add(plan, "后端", development);
        std::vector<TaskId> tasks;
        for (int i = 0; i < 5; ++i) tasks.push_back(f.add(plan, std::to_string(i), frontend));
        tasks.push_back(f.add(plan, "接口", backend));
        QVERIFY(f.task(development).analysis.status == Status::Todo);
        QVERIFY(f.session->tasks().setStatus(tasks.front(), Status::Doing));
        QVERIFY(f.task(development).analysis.status == Status::Doing);
        for (size_t i = 0; i < tasks.size(); ++i) {
            QVERIFY(f.session->tasks().setStatus(tasks[i], Status::Done));
            if (i == 3) {
                const auto info = f.task(development).analysis;
                QCOMPARE(int(info.children.size()), 2);
                QCOMPARE(info.done, 4);
                QCOMPARE(info.total, 6);
                QCOMPARE(f.metrics(Scope::plan(plan)).completeDone, 4);
                QCOMPARE(f.metrics(Scope::project()).completeTotal, 6);
                QCOMPARE(f.metrics(Scope::branch(frontend)).completeTotal, 5);
            }
        }
        QVERIFY(f.task(development).analysis.status == Status::Done);
        QVERIFY(f.session->tasks().setStatus(tasks.front(), Status::Todo));
        QVERIFY(f.task(development).analysis.status == Status::Doing);
        QVERIFY(f.session->tasks().setStatus(frontend, Status::Done).error.reason == "derived_status");
    }

    void loadDeepHierarchyWithoutDependingOnThreadStackSize() {
        Fixture f;
        const auto plan = f.plan("Plan");
        f.add(plan, "Task");
        Document doc;
        QVERIFY(f.session->saveAs(doc.path));
        auto root = doc.read();
        auto data = root["project"].toObject();
        auto task = data.value("nodes").toArray().first().toObject();
        task["history"] = QJsonArray{};
        QJsonArray nodes;
        QJsonObject positions;
        QString parent;
        constexpr int depth = 2500;
        for (int i = 0; i < depth; ++i) {
            const QString id = QString::number(i);
            task["id"] = id;
            task["parentId"] = parent;
            if (i == depth - 1) task["status"] = "doing";
            nodes.append(task);
            positions[parent.isEmpty() ? QString::fromStdString(plan.value) : parent] =
                QJsonObject{{id, QJsonObject{{"x", 1}, {"y", 2}}}};
            parent = id;
        }
        data["nodes"] = nodes;
        data["positions"] = positions;
        root["project"] = data;
        doc.write(root);
        f.session = require(f.app->openProject(doc.path));
        const auto top = f.task({"0"}).analysis;
        QVERIFY(top.status == Status::Doing);
        QCOMPARE(top.total, 1);
        QCOMPARE(int(f.ids(Scope::plan(plan)).size()), depth);
        QCOMPARE(f.session->deepestTaskDepth(), depth);
        QVERIFY(f.session->tasks().editTask({{"2499"}, "Deep edit"}));
        QVERIFY(f.session->save());
        f.session = require(f.app->openProject(doc.path));
        QCOMPARE(f.session->deepestTaskDepth(), depth);
        QVERIFY(f.task({"2499"}).title == "Deep edit");
    }

    void identicalTitlesStayInTheirOwnPlans() {
        Fixture f;
        const auto first = f.plan("Frontend");
        const auto second = f.plan("Backend");
        const auto a = f.add(first, "Integration");
        const auto b = f.add(second, "Integration");
        QVERIFY(a != b);
        auto view = f.session->view().state();
        view.activePlan = first;
        view.selections[first] = {a, {a}};
        view.selections[second] = {b, {b}};
        QVERIFY(f.session->view().setState(view));
        const auto matches = [&](const PlanId &plan, const TaskId &id) {
            const auto hits = require(f.session->query().search(plan, "Integration"));
            QVERIFY(hits.size() == 1 && hits.front().id == id);
        };
        matches(first, a);
        matches(second, b);
        QVERIFY(f.session->view().state().activePlan == first);
        QVERIFY(f.session->view().state().selections.at(first).primary == a);
        view.activePlan = second;
        QVERIFY(f.session->view().setState(view));
        matches(second, b);
        QVERIFY(f.session->view().state().selections.at(second).primary == b);
        QCOMPARE(f.metrics(Scope::plan(second)).completeTotal, 1);
        QCOMPARE(f.metrics(Scope::project()).completeTotal, 2);
        Document doc;
        QVERIFY(f.session->saveAs(doc.path));
        const auto original = doc.read();
        QVERIFY(f.session->dependencies().addDependency({a, b}).error.reason == "cross_plan");
        QVERIFY(f.session->tasks().moveBranch({b, first, a}).error.reason == "cross_plan");
        QVERIFY(!f.session->dirty() && f.session->save());
        QCOMPARE(doc.read(), original);
        view.activePlan = first;
        QVERIFY(f.session->view().setState(view));
        QVERIFY(f.session->view().state().selections.at(first).primary == a);
    }

    void eachCanvasOwnsItsSelectionAndPosition() {
        Fixture f(InitialContent::Sample);
        auto view = f.session->view().state();
        QVERIFY(view.activePlan == release && view.lastCanvas.at(release) == Canvas{release});
        QVERIFY(contains(f.ids(Scope::children(release)), pack));
        QVERIFY(!contains(f.ids(Scope::children(release)), check));
        QVERIFY(f.task(check).parent == pack);
        QVERIFY(require(f.session->query().path(check)) == "发布计划 / 发布准备 / 核对交付清单");
        view.selections[release] = {pack, {pack}};
        view.lastCanvas[release] = pack;
        QVERIFY(f.session->view().setState(view));
        QVERIFY(!f.session->view().state().selections.count(pack));
        QCOMPARE(int(f.ids(Scope::children(pack)).size()), 3);
        QCOMPARE(int(f.ids(Scope::branch(pack)).size()), 4);
        QCOMPARE(int(require(f.session->query().timeline(Scope::branch(pack))).size()), 4);
        view.selections[pack] = {check, {check}};
        view.lastCanvas[release] = check;
        QVERIFY(f.session->view().setState(view));
        QVERIFY(f.ids(Scope::children(check)).empty());
        QVERIFY(f.task(check).analysis.leaf && f.task(check).analysis.status == Status::Done);
        view.activePlan = platform;
        QVERIFY(f.session->view().setState(view));
        QVERIFY(require(f.session->query().search(platform, "核对")).empty());
        view = f.session->view().state();
        view.activePlan = release;
        QVERIFY(f.session->view().setState(view));
        const auto restored = f.session->view().state();
        QVERIFY(restored.lastCanvas.at(release) == Canvas{check});
        QVERIFY(restored.selections.at(pack).primary == check);
        QVERIFY(require(f.session->query().search(release, "核对")).at(0).id == check);
        QVERIFY(restored.selections.at(release).primary == pack);
        QVERIFY(!f.session->undoService().undoStep() && !f.session->dirty());
    }

    void editChangesSeveralFieldsAsOneCommand() {
        Fixture f(InitialContent::Sample);
        const auto old = f.task(check);
        EditTask edit{check, "新名称", "新负责人"};
        edit.status = Status::Doing;
        edit.milestone = true;
        edit.startDate = Date{2027, 1, 2};
        edit.endDate = Date{2027, 1, 1};
        const auto invalid = f.session->tasks().editTask(edit);
        QVERIFY(!invalid && invalid.error.field == "startDate" && invalid.error.tasks == std::vector<TaskId>{check});
        QVERIFY(!f.session->undoService().undoStep() && !f.session->dirty());
        edit.endDate = Date{2027, 1, 5};
        QVERIFY(f.session->tasks().editTask(edit));
        QCOMPARE(f.task(pack).analysis.done, 2);
        QVERIFY(f.task(check).title == edit.title && f.task(check).owner == edit.owner);
        QVERIFY(f.task(check).milestone);
        QVERIFY(f.session->undoService().undo());
        QVERIFY(!f.session->undoService().undoStep());
        QVERIFY(f.task(check).title == old.title && f.task(check).completedOn == old.completedOn);
        QVERIFY(f.task(check).endDate == old.endDate && !f.task(check).milestone);
        QCOMPARE(f.task(pack).analysis.done, 3);
        QVERIFY(f.session->undoService().redo());
        QCOMPARE(f.task(pack).analysis.done, 2);
        QVERIFY(f.task(check).endDate == edit.endDate);
        QVERIFY(contains(f.relations(check).successors, milestone));
        edit.id = pack;
        edit.status.reset();
        QVERIFY(f.session->tasks().editTask(edit));
        QVERIFY(f.task(pack).milestone);
        QCOMPARE(f.task(pack).analysis.done, 2);
        QCOMPARE(f.task(pack).analysis.total, 3);
    }

    void splittingACompletedLeafAndUndoPreserveItsHistory() {
        Fixture f(InitialContent::Sample);
        auto &tasks = f.session->tasks();
        QVERIFY(tasks.setStatus(milestone, Status::Done));
        const auto old = f.task(check);
        const auto historySize = f.history(milestone).size();
        CreateTask request{release, " 子项 ", check};
        request.position = Point{101, 72};
        const auto preview = tasks.createTask(request);
        QVERIFY(!preview && preview.error.impact && contains(preview.error.impact->completed, milestone));
        QVERIFY(f.task(check).analysis.leaf && !f.task(milestone).analysis.risk);
        request.confirmation = preview.error.impact->token;
        const auto child = require(tasks.createTask(request));
        QVERIFY(f.at(child, {101, 72}));
        const auto created = f.task(child);
        QVERIFY(created.title == "子项" && created.owner == old.owner && created.endDate == old.endDate);
        QVERIFY(!created.startDate && !created.originalDue && !created.followUp && !created.milestone);
        QVERIFY(f.task(check).analysis.status == Status::Todo);
        const auto downstream = f.task(milestone).analysis;
        QVERIFY(downstream.status == Status::Done && downstream.risk);
        QVERIFY(downstream.blockers == std::vector<TaskId>{check});
        QVERIFY(f.history(milestone).size() > historySize);
        QVERIFY(f.session->undoService().undo());
        QVERIFY(f.task(check).analysis.leaf && f.task(check).analysis.status == Status::Done);
        QVERIFY(f.task(check).completedOn == old.completedOn && !f.task(milestone).analysis.risk);
        QVERIFY(f.session->undoService().redo());
        QVERIFY(!f.task(check).analysis.leaf);
        EditTask edit{check, old.title, "另一位"};
        edit.endDate = f.session->query().project().today;
        QVERIFY(tasks.editTask(edit));
        QVERIFY(f.task(child).owner == old.owner && f.task(child).endDate == old.endDate);
    }

    void archivedLeavesDoNotCountButTheirParentsMustRemainValid() {
        Fixture f(InitialContent::Sample);
        const auto id = f.add(release, "第四项", pack);
        QCOMPARE(f.task(pack).analysis.total, 4);
        QVERIFY(f.session->undoService().undo());
        QVERIFY(f.task(id).archived && !f.session->layout().position(id));
        QVERIFY(require(f.session->query().search(release, "第四项")).empty());
        QCOMPARE(f.task(pack).analysis.total, 3);
        QCOMPARE(f.metrics(Scope::plan(release)).completeTotal, 6);
        Document doc;
        QVERIFY(f.session->saveAs(doc.path));
        QVERIFY(f.app->openProject(doc.path));
        auto root = doc.read();
        auto data = root["project"].toObject();
        auto nodes = data["nodes"].toArray();
        auto archived = nodes.last().toObject();
        QCOMPARE(archived["id"].toString().toStdString(), id.value);
        archived["parentId"] = archived.value("id");
        nodes[nodes.size() - 1] = archived;
        data["nodes"] = nodes;
        root["project"] = data;
        doc.write(root);
        const auto rejected = f.app->openProject(doc.path);
        QVERIFY(!rejected && rejected.error.code == ErrorCode::InvalidDocument);
        QVERIFY(!f.session->dirty() && f.session->undoService().redo());
        QCOMPARE(f.task(pack).analysis.total, 4);
    }

    void milestoneMarksAnOrdinaryTask() {
        Fixture f(InitialContent::Sample);
        QVERIFY(f.task(milestone).milestone);
        QVERIFY(f.session->tasks().setStatus(milestone, Status::Done));
        QVERIFY(f.task(launch).analysis.blockers.empty());
        QVERIFY(f.session->tasks().setStatus(milestone, Status::Doing));
        QVERIFY(f.task(launch).analysis.blockers == std::vector<TaskId>{milestone});
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.status.change", "result=success", "node_id=M-RELEASE"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.reopen", "result=success", "node_id=M-RELEASE"));
    }

    void nodeEditsAndFollowUpsKeepTextInTheProject() {
        Fixture f(InitialContent::Sample);
        const std::string title = "private-title-c69e";
        const auto id = f.add(release, title, {}, Point{40, 60});
        EditTask edit{id, title, "private-owner-3c27", "private-notes-65a8"};
        QVERIFY(f.session->tasks().editTask(edit));
        const std::string text = "private-follow-up-f403";
        const auto today = f.session->query().project().today;
        QVERIFY(!f.session->followUps().recordFollowUp({id, text}));
        QVERIFY(f.session->followUps().recordFollowUp({id, text, {}, true, Effort{today, 0.5}}));
        QVERIFY(f.task(id).notes == edit.notes);
        QCOMPARE(f.metrics(Scope::plan(release)).effort, 0.5);
        QVERIFY(hasEntry(QtInfoMsg, "operation=node.create", "result=success", "kind=task"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=node.edit", "result=success"));
        QVERIFY(hasEntry(QtWarningMsg, "operation=follow_up.record", "result=rejected", "reason=missing_next_date"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=follow_up.record", "result=success"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=effort.record", "result=success", "days=0.5"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains("private-"));
    }

    void eachAncestorContributesItsOwnPrerequisites() {
        Fixture f;
        const auto plan = f.plan();
        const auto frontend = f.add(plan, "前端");
        const auto page = f.add(plan, "页面", frontend);
        const auto integration = f.add(plan, "联调", page);
        const auto api = f.add(plan, "接口");
        auto &edges = f.session->dependencies();
        auto &tasks = f.session->tasks();
        QVERIFY(edges.addDependency({api, frontend}));
        QVERIFY(edges.addDependency({api, page}));
        QVERIFY(edges.addDependency({api, integration}));
        QVERIFY(f.relations(integration).predecessors == std::vector<TaskId>{api});
        const auto inherited = f.relations(integration).inherited;
        QCOMPARE(int(inherited.size()), 2);
        std::set<TaskId> sources;
        for (const auto &source : inherited) {
            QVERIFY(source.prerequisite == api);
            sources.insert(source.declaredOn);
        }
        QVERIFY(sources.count(frontend) && sources.count(page));
        QVERIFY(f.task(integration).analysis.blockers == std::vector<TaskId>{api});
        QVERIFY(edges.removeDependency({api, integration}));
        QVERIFY(edges.removeDependency({api, page}));
        QVERIFY(f.relations(integration).predecessors.empty());
        QVERIFY(f.task(integration).analysis.blockers == std::vector<TaskId>{api});
        const auto first = tasks.setStatus(integration, Status::Done);
        QVERIFY(!first && first.error.impact && first.error.impact->blockers.size() == 1);
        const auto &source = first.error.impact->blockers.front();
        QVERIFY(source.prerequisite == api && source.declaredOn == frontend);
        EditTask edit{integration, "联调"};
        edit.status = Status::Done;
        const auto pending = tasks.editTask(edit);
        QVERIFY(!pending && pending.error.impact);
        edit.confirmation = pending.error.impact->token;
        QVERIFY(tasks.editTask(edit));
        QVERIFY(f.task(integration).analysis.risk && f.task(frontend).analysis.risk);
        QVERIFY(edges.removeDependency({api, frontend}));
        QVERIFY(f.task(integration).analysis.blockers.empty() && !f.task(integration).riskAccepted);
        QVERIFY(f.session->undoService().undo());
        QVERIFY(f.task(integration).riskAccepted);
        QVERIFY(tasks.setStatus(api, Status::Done));
        QVERIFY(!f.task(integration).analysis.risk && !f.task(integration).riskAccepted);
        QCOMPARE(int(f.relations(integration).inherited.size()), 1);
    }

    void riskHistoryPreservesBlockersAndTheirSourcesAfterRemovingDependencies() {
        Fixture f;
        const auto plan = f.plan("private-plan");
        const auto frontend = f.add(plan, "前端");
        const auto page = f.add(plan, "页面", frontend);
        const auto integration = f.add(plan, "联调", page);
        const auto api = f.add(plan, "接口");
        const auto design = f.add(plan, "设计");
        const auto ready = f.add(plan, "文档");
        auto &edges = f.session->dependencies();
        auto &tasks = f.session->tasks();
        QVERIFY(tasks.setStatus(ready, Status::Done));
        QVERIFY(edges.addDependency({api, frontend}));
        QVERIFY(edges.addDependency({api, page}));
        QVERIFY(edges.addDependency({design, integration}));
        QVERIFY(edges.addDependency({ready, integration}));
        EditTask edit{integration, "联调"};
        edit.status = Status::Done;
        const auto preview = tasks.editTask(edit);
        QVERIFY(!preview && preview.error.impact);
        edit.confirmation = preview.error.impact->token;
        QVERIFY(tasks.editTask(edit));
        QVERIFY(edges.removeDependency({api, frontend}));
        const auto reduced = f.history(integration).back();
        QVERIFY(reduced.type == HistoryType::RiskChanged);
        QCOMPARE(int(reduced.sources.size()), 2);
        for (const auto &entry : reduced.sources)
            QVERIFY(entry.source.declaredOn != frontend);
        QVERIFY(edges.removeDependency({api, page}));
        QVERIFY(edges.removeDependency({design, integration}));
        QVERIFY(!f.task(integration).analysis.risk);
        const auto history = f.history(integration);
        const auto risk = std::find_if(history.cbegin(), history.cend(), [](const auto &event) {
            return event.type == HistoryType::RiskAccepted;
        });
        QVERIFY(risk != history.cend());
        QCOMPARE(int(risk->sources.size()), 3);
        std::set<TaskId> owners;
        for (const auto &entry : risk->sources) {
            const auto id = entry.source.prerequisite;
            QVERIFY(id == api || id == design);
            QVERIFY(entry.prerequisitePath == require(f.session->query().path(id)));
            const auto owner = entry.source.declaredOn;
            QVERIFY(entry.declaredOnPath == require(f.session->query().path(owner)));
            owners.insert(owner);
        }
        QVERIFY(owners.count(frontend) && owners.count(page) && owners.count(integration));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains("private-plan"));
    }

    void rejectInheritedCycleEvenWhenBothLeavesAreDone() {
        Fixture f;
        const auto plan = f.plan();
        const auto frontend = f.add(plan, "前端");
        const auto backend = f.add(plan, "后端");
        const auto integration = f.add(plan, "联调", frontend);
        const auto api = f.add(plan, "接口", backend);
        auto &edges = f.session->dependencies();
        QVERIFY(edges.addDependency({api, frontend}));
        for (int pass = 0; pass < 2; ++pass) {
            const auto history = f.history(backend);
            if (pass) {
                const auto &derived = history.back();
                QVERIFY(derived.type == HistoryType::StatusChanged && derived.derived);
            }
            const auto conflict = edges.checkDependency({integration, backend});
            const auto &path = conflict.error.conflictPath;
            QVERIFY(!conflict && conflict.error.reason == "cycle");
            QVERIFY(contains(path, integration) && contains(path, api));
            QVERIFY(path.front() == path.back());
            const auto rejected = edges.addDependency({integration, backend});
            QVERIFY(!rejected && rejected.error.reason == "cycle" && rejected.error.conflictPath == path);
            QVERIFY(f.relations(backend).predecessors.empty());
            QCOMPARE(f.history(backend).size(), history.size());
            QVERIFY(f.relations(frontend).predecessors == std::vector<TaskId>{api});
            QVERIFY(f.session->tasks().setStatus(api, Status::Done));
            QVERIFY(f.session->tasks().setStatus(integration, Status::Done));
        }
        QVERIFY(!edges.addDependency({api, backend}));
        QVERIFY(!edges.addDependency({backend, api}));
        QVERIFY(!edges.addDependency({api, frontend}));
        QVERIFY(!edges.addDependency({api, api}));
        QVERIFY(!edges.addDependency({api, {"missing"}}));
        auto &undo = f.session->undoService();
        QVERIFY(undo.undo() && undo.undo());  // Completion of the two leaves.
        QVERIFY(undo.undoStep() && undo.undoStep()->kind == ChangeKind::DependencyAdded);
        QVERIFY(undo.undo());
        QVERIFY(f.relations(frontend).predecessors.empty());
        QVERIFY(undo.redo());
        QVERIFY(f.relations(frontend).predecessors == std::vector<TaskId>{api});
    }

    void branchTraversalKeepsSiblingOrderAcrossMovesReplayAndReload() {
        Fixture f;
        const auto plan = f.plan("Release");
        const auto a = f.add(plan, "A");
        const auto b = f.add(plan, "B");
        const auto child = f.add(plan, "Integration", a);
        const auto api = f.add(plan, "API", b);
        QVERIFY(f.session->dependencies().addDependency({api, child}));
        const auto verify = [&](const TaskId &owner, const std::string &title = "Integration") {
            const auto order = f.ids(Scope::plan(plan));
            const std::vector<TaskId> expected{a, owner == a ? child : b, owner == a ? b : child, api};
            QVERIFY(order == expected);
            QVERIFY(f.ids(Scope::branch(owner)).at(1) == child);
            QVERIFY(f.ids(Scope::children(owner)).at(0) == child);
            QVERIFY(!contains(f.ids(Scope::children(owner == a ? b : a)), child));
            QVERIFY(f.task(child).parent == owner);
            QVERIFY(f.relations(child).predecessors == std::vector<TaskId>{api});
            QVERIFY(f.relations(api).successors == std::vector<TaskId>{child});
            QVERIFY(f.task(child).analysis.blockers == std::vector<TaskId>{api});
            const auto matches = require(f.session->query().search(plan, title));
            QVERIFY(matches.size() == 1 && matches.front().id == child);
            QVERIFY(matches.front().path == require(f.session->query().path(owner)) + " / " + title);
            const auto oldTitle = title == "Integration" ? "联调" : "Integration";
            QVERIFY(require(f.session->query().search(plan, oldTitle)).empty());
        };
        verify(a);
        QVERIFY(!f.session->tasks().moveBranch({child, plan, api}));
        verify(a);
        QVERIFY(f.session->tasks().moveBranch({child, plan, b}));
        verify(b);
        QVERIFY(f.session->undoService().undo());
        verify(a);
        QVERIFY(f.session->undoService().redo());
        verify(b);
        QVERIFY(f.session->tasks().editTask({child, "联调"}));
        verify(b, "联调");
        QVERIFY(f.session->undoService().undo());
        verify(b);
        QVERIFY(f.session->undoService().redo());
        verify(b, "联调");
        Document doc;
        QVERIFY(f.session->saveAs(doc.path));
        f.session = require(f.app->openProject(doc.path));
        QVERIFY(!f.session->query().task(pack));
        verify(b, "联调");
    }

    void movingABranchIsOneUndoableChange() {
        Fixture f;
        const auto plan = f.plan();
        const auto feature = f.add(plan, "开发");
        const auto stage = f.add(plan, "交付", {}, Point{50, 60});
        const auto branch = f.add(plan, "前端", feature, Point{53, 81}, true);
        const auto leaf = f.add(plan, "联调", branch, Point{110, 220});
        const auto api = f.add(plan, "接口", {}, Point{100, 10});
        QVERIFY(f.session->dependencies().addDependency({api, stage}));
        QVERIFY(f.session->tasks().setStatus(leaf, Status::Done));
        const auto today = f.session->query().project().today;
        QVERIFY(f.session->followUps().recordFollowUp({branch, "工作记录", {}, true, Effort{today, 0.5}}));
        const auto firstRecord = f.history(branch).at(0);
        const Point targetPosition{341, 170};
        auto view = f.session->view().state();
        view.lastCanvas[plan] = feature;
        view.selections[feature] = {branch, {branch}};
        QVERIFY(f.session->view().setState(view));
        QVERIFY(f.session->tasks().moveBranch({branch, plan, stage, targetPosition, true}));
        const auto verifyMoved = [&]() {
            const auto moved = f.session->view().state();
            QVERIFY(moved.lastCanvas.at(plan) == Canvas{stage});
            QVERIFY(moved.selections.at(stage).primary == branch);
            QVERIFY(!moved.selections.count(feature));
            QVERIFY(f.at(branch, targetPosition));
            QVERIFY(f.at(leaf, {110, 220}));
            QVERIFY(f.at(stage, {50, 60}));
        };
        verifyMoved();
        const auto preserved = f.history(branch).at(0);
        QVERIFY(preserved.type == firstRecord.type && preserved.task == firstRecord.task &&
                preserved.text == firstRecord.text && preserved.at == firstRecord.at);
        QCOMPARE(f.metrics(Scope::branch(stage)).effort, 0.5);
        QVERIFY(f.task(branch).milestone);
        QVERIFY(f.task(feature).analysis.leaf && f.task(feature).analysis.status == Status::Todo);
        QCOMPARE(f.task(stage).analysis.done, 1);
        QVERIFY(f.task(leaf).analysis.blockers == std::vector<TaskId>{api});
        QVERIFY(f.task(leaf).analysis.risk);
        view = f.session->view().state();
        view.lastCanvas[plan] = feature;
        QVERIFY(f.session->view().setState(view));
        QVERIFY(f.session->undoService().undo());
        const auto restored = f.session->view().state();
        QVERIFY(restored.lastCanvas.at(plan) == Canvas{feature});
        QVERIFY(restored.selections.at(feature).primary == branch);
        QVERIFY(f.at(branch, {53, 81}));
        QCOMPARE(f.metrics(Scope::branch(feature)).effort, 0.5);
        QVERIFY(f.task(feature).analysis.status == Status::Done && !f.task(leaf).analysis.risk);
        QVERIFY(f.session->undoService().redo());
        verifyMoved();
        QVERIFY(hasEntry(QtInfoMsg, "operation=branch.move", "result=success"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains(QStringLiteral("前端")));
    }

    void movingFromTheListKeepsTheCanvasAcrossUndoAndRedo() {
        Fixture f;
        const auto plan = f.plan("Release");
        const auto source = f.add(plan, "Source");
        const auto target = f.add(plan, "Target");
        const Point original{27, 36}, destination{93, 52};
        const auto task = f.add(plan, "Task", source, original);
        auto view = f.session->view().state();
        view.lastCanvas[plan] = plan;
        view.selections[plan] = {source, {source}};
        QVERIFY(f.session->view().setState(view));
        std::vector<Change> changes;
        auto observer = f.session->changes().subscribe([&](const Change &change) { changes.push_back(change); });
        QVERIFY(f.session->tasks().moveBranch({task, plan, target, destination, false, ListMove{{}, {}, 12}}));
        const auto verify = [&](TaskId parent, Point position, Replay replay) {
            const auto state = f.session->view().state();
            QVERIFY(state.lastCanvas.at(plan) == Canvas{plan});
            QVERIFY(state.selections.at(plan).primary == source);
            QVERIFY(!changes.empty() && changes.back().tasks.at(0) == task);
            QVERIFY(changes.back().replay == replay && changes.back().replayId == 12);
            QVERIFY(f.task(task).parent == parent && f.at(task, position));
        };
        verify(target, destination, Replay::None);
        QVERIFY(f.session->undoService().undo());
        verify(source, original, Replay::Undo);
        QVERIFY(f.session->undoService().redo());
        verify(target, destination, Replay::Redo);
        QCOMPARE(int(changes.size()), 3);
    }

    void invalidBranchMovesLeaveTheProjectUntouched() {
        Fixture f(InitialContent::Sample);
        auto &tasks = f.session->tasks();
        const auto historySize = f.history(check).size();
        const auto oldPosition = require(f.session->layout().position(check));
        const auto oldSelection = f.session->view().state().selections;
        QVERIFY(tasks.moveBranch({check, release, milestone}).error.reason == "ancestor");
        QVERIFY(tasks.moveBranch({check, platform}).error.reason == "cross_plan");
        QVERIFY(tasks.moveBranch({pack, release, check}).error.reason == "descendant");
        QVERIFY(tasks.moveBranch({pack, release, pack}).error.reason == "descendant");
        QVERIFY(tasks.moveBranch({check, release, pack}).error.reason == "same_canvas");
        QVERIFY(f.at(check, oldPosition));
        QVERIFY(f.task(check).parent == pack);
        QCOMPARE(f.history(check).size(), historySize);
        QCOMPARE(f.task(pack).analysis.done, 3);
        QVERIFY(f.relations(milestone).predecessors == std::vector<TaskId>{check});
        const auto selections = f.session->view().state().selections;
        QCOMPARE(selections.size(), oldSelection.size());
        for (const auto &[canvas, selected] : oldSelection)
            QVERIFY(selections.at(canvas).primary == selected.primary && selections.at(canvas).ids == selected.ids);
        QVERIFY(!f.session->undoService().undoStep() && !f.session->dirty());

        const auto api = f.add(release, "接口");
        const auto backend = f.add(release, "后端");
        QVERIFY(f.session->dependencies().addDependency({api, pack}));
        QVERIFY(f.session->dependencies().addDependency({check, backend}));
        const auto conflict = tasks.splitImpact(backend, api);
        QVERIFY(!conflict && contains(conflict.error.conflictPath, api) && contains(conflict.error.conflictPath, check));
        QVERIFY(!f.task(api).parent && contains(f.ids(Scope::children(release)), api));
        QVERIFY(f.ids(Scope::children(backend)).empty());
        const auto invalid = tasks.moveBranch({api, release, backend});
        QVERIFY(!invalid && invalid.error.reason == "cycle" && invalid.error.conflictPath == conflict.error.conflictPath);
        QVERIFY(!f.task(api).parent && f.task(backend).analysis.leaf);
        QVERIFY(tasks.moveBranch({check, release, {}, Point{900, 100}}));
        QVERIFY(!f.task(check).parent && f.task(check).analysis.blockers.empty());
        QCOMPARE(f.task(pack).analysis.total, 2);
        QVERIFY(f.session->undoService().undo());
        QVERIFY(f.task(check).analysis.blockers == std::vector<TaskId>{api});
    }

    void dependencyPreviewAndOtherNoOpsStayQuiet() {
        Fixture f(InitialContent::Sample);
        QVERIFY(!f.session->dependencies().checkDependency({milestone, {"T-SEC"}}));
        QVERIFY(!f.session->undoService().undo());
        QVERIFY(!f.session->undoService().redo());
        QVERIFY(f.session->tasks().setStatus({"T-SEC"}, Status::Doing));
        QVERIFY(entries.isEmpty());
    }

    void rejectedStatusAndCreationLogOnlyValidationCodes() {
        Fixture f(InitialContent::Sample);
        auto &tasks = f.session->tasks();
        const auto status = tasks.setStatus({"T-ROLL"}, static_cast<Status>(-1));
        QVERIFY(!status && status.error.reason == "invalid_status");
        const auto create = tasks.createTask({release, "private-task", TaskId{"private-missing-parent"}});
        QVERIFY(!create && create.error.reason == "invalid_parent");
        QVERIFY(hasEntry(QtWarningMsg, "operation=task.status.change", "result=rejected", "reason=invalid_status"));
        QVERIFY(hasEntry(QtWarningMsg, "operation=node.create", "result=rejected", "reason=invalid_parent"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains("private-"));
    }

    void duplicateStatusRequestsKeepExistingResultsAndHistoryWithoutLogs() {
        Fixture f(InitialContent::Sample);
        auto &tasks = f.session->tasks();
        const auto preview = tasks.setStatus(launch, Status::Done);
        QVERIFY(!preview && preview.error.impact);
        QVERIFY(tasks.setStatus(launch, Status::Done, preview.error.impact->token));
        const auto riskHistory = f.history(launch).size();
        entries.clear();
        QVERIFY(tasks.setStatus(launch, Status::Done));
        QVERIFY(f.task(launch).riskAccepted);
        QCOMPARE(f.history(launch).size(), riskHistory);
        QVERIFY(entries.isEmpty());

        QVERIFY(tasks.setStatus(milestone, Status::Done));
        const auto milestoneHistory = f.history(milestone).size();
        entries.clear();
        QVERIFY(tasks.setStatus(milestone, Status::Done));
        QCOMPARE(f.history(milestone).size(), milestoneHistory);
        QVERIFY(entries.isEmpty());
    }

    void dependencyRejectionAndCommandReplay() {
        Fixture f(InitialContent::Sample);
        const TaskId from{"T-ROLL"};
        auto &edges = f.session->dependencies();
        QVERIFY(edges.addDependency({from, milestone}));
        const auto cycle = edges.addDependency({milestone, from});
        QVERIFY(!cycle && cycle.error.reason == "cycle");
        QVERIFY(f.session->undoService().undo());
        QVERIFY(!contains(f.relations(from).successors, milestone));
        QVERIFY(f.session->undoService().redo());
        QVERIFY(contains(f.relations(from).successors, milestone));
        QVERIFY(edges.removeDependency({from, milestone}));
        QVERIFY(hasEntry(QtInfoMsg, "operation=dependency.add", "result=success", "from_id=T-ROLL to_id=M-RELEASE"));
        QVERIFY(hasEntry(QtWarningMsg, "operation=dependency.add", "result=rejected", "reason=cycle"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=dependency.remove", "result=success", "from_id=T-ROLL to_id=M-RELEASE"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=project.undo", "result=success", "command=dependency.add"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=project.redo", "result=success", "command=dependency.add"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains(QStringLiteral("发布验收")));
    }

    void redoLogsRiskClear() {
        Fixture f(InitialContent::Sample);
        const auto pending = f.session->tasks().setStatus(launch, Status::Done);
        QVERIFY(!pending && pending.error.impact);
        QVERIFY(f.session->tasks().setStatus(launch, Status::Done, pending.error.impact->token));
        QVERIFY(hasEntry(QtWarningMsg, "operation=task.status.change", "result=rejected", "reason=blocked"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.risk.complete", "result=success", "node_id=T-LAUNCH"));
        QVERIFY(f.session->dependencies().removeDependency({milestone, launch}));
        QVERIFY(f.session->undoService().undo());
        QVERIFY(f.task(launch).riskAccepted);
        entries.clear();
        QVERIFY(f.session->undoService().redo());
        QVERIFY(!f.task(launch).riskAccepted);
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.risk.clear", "result=success", "node_id=T-LAUNCH"));
    }

    void undoCreateAndRestart() {
        Fixture f(InitialContent::Sample);
        const auto id = f.add(release, "private-milestone", {}, Point{40, 60}, true);
        QVERIFY(f.task(id).milestone);
        QVERIFY(f.session->undoService().undo());
        QVERIFY(f.task(id).archived);
        QVERIFY(hasEntry(QtInfoMsg, "operation=project.undo", "result=success", "command=node.create"));
        f.session = require(f.app->createProject(InitialContent::Sample));
        QVERIFY(!f.session->query().task(id));
        QVERIFY(!f.session->undoService().undoStep() && !f.session->undoService().redoStep());
        for (const auto &entry : entries) QVERIFY(!entry.message.contains("private-milestone"));
    }

    void historicalReferencesMustBelongToTheOriginalPlan() {
        Fixture f;
        const auto plan = f.plan();
        const auto parent = f.add(plan, "父任务");
        const auto task = f.add(plan, "联调", parent);
        const auto before = f.add(plan, "接口");
        const auto foreign = f.add(f.plan("平台"), "接口");
        QVERIFY(f.session->dependencies().addDependency({before, task}));
        auto risk = f.session->tasks().setStatus(task, Status::Done);
        QVERIFY(risk.error.impact);
        QVERIFY(f.session->tasks().setStatus(task, Status::Done, risk.error.impact->token));
        QVERIFY(f.session->dependencies().removeDependency({before, task}));
        QVERIFY(f.session->tasks().moveBranch({task, plan}));
        Document file;
        QVERIFY(f.session->saveAs(file.path));
        QVERIFY(f.app->openProject(file.path));
        const auto saved = QJsonDocument(file.read()).toJson(QJsonDocument::Compact);
        const auto corrupt = [&](QByteArray key, TaskId id, TaskId replacement) {
            auto content = saved;
            const auto field = "\"" + key + "\":\"";
            content.replace(field + QByteArray::fromStdString(id.value) + '"',
                            field + QByteArray::fromStdString(replacement.value) + '"');
            QVERIFY(content != saved);
            file.write(QJsonDocument::fromJson(content).object());
            const auto opened = f.app->openProject(file.path);
            QVERIFY(!opened && opened.error.code == ErrorCode::InvalidDocument);
        };
        corrupt("from", before, {"missing"});
        corrupt("prerequisite", before, foreign);
        corrupt("declaredOn", task, {"missing"});
        corrupt("parent", parent, foreign);
    }

    void failureKeepsTheSavedFileAndInMemoryChanges() {
        Fixture f(InitialContent::Sample);
        Document original, candidate;
        QVERIFY(f.session->saveAs(original.path));
        const auto before = original.read();
        const auto added = f.add(release, "待保存");
        unsigned changes = 0;
        auto observer = f.session->changes().subscribe([&](const Change &) { ++changes; });
        auto &undo = f.session->undoService();
        const auto verify = [&]() {
            QVERIFY(f.session->dirty() && f.session->filePath() == original.path);
            QVERIFY(f.task(added).title == "待保存");
            QVERIFY(undo.undoStep() && undo.undoStep()->kind == ChangeKind::TaskCreated && !undo.redoStep());
            QCOMPARE(original.read(), before);
            QCOMPARE(changes, 0u);
        };
        QVERIFY(f.app->openProject(candidate.path).error.code == ErrorCode::IoError);
        verify();
        auto invalid = before;
        auto view = invalid["view"].toObject();
        auto layers = view["lastCanvas"].toObject();
        layers["platform"] = "T-PACK";
        view["lastCanvas"] = layers;
        invalid["view"] = view;
        candidate.write(invalid);
        const auto badView = f.app->openProject(candidate.path);
        QVERIFY(!badView && badView.error.code == ErrorCode::InvalidDocument);
        verify();
        QCOMPARE(candidate.read(), invalid);
        const auto failed = f.session->saveAs(candidate.path + "/nested.json");
        QVERIFY(!failed && failed.error.code == ErrorCode::IoError);
        verify();
        QCOMPARE(candidate.read(), invalid);
#ifdef Q_OS_WIN
        // A Windows file handle without delete sharing permits the temporary
        // write, but prevents the final atomic replacement of the candidate.
        {
            std::ifstream reader(std::filesystem::u8path(candidate.path));
            QVERIFY(reader.is_open());
            failedAtCommit = false;
            const auto commit = f.session->saveAs(candidate.path);
            QVERIFY(!commit && commit.error.code == ErrorCode::IoError);
            QVERIFY(failedAtCommit);
            verify();
            QCOMPARE(candidate.read(), invalid);
        }
#endif
        QVERIFY(f.session->saveAs(candidate.path));
        QVERIFY(!f.session->dirty() && f.session->filePath() == candidate.path);
        QCOMPARE(original.read(), before);
        auto opened = require(f.app->openProject(candidate.path));
        QVERIFY(require(opened->query().task(added)).title == "待保存");
        QVERIFY(!opened->undoService().undoStep());
        QVERIFY(undo.undo() && f.task(added).archived);
        QCOMPARE(changes, 1u);
    }

private:
    QtMessageHandler previousHandler_ = nullptr;
};

QTEST_GUILESS_MAIN(ProjectLoggingTest)

#include "project_logging.moc"
