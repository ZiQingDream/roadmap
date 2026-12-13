#include "canvasfile.hpp"
#include "logging.hpp"
#include "project.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>

namespace {

struct LogEntry {
    QtMsgType level;
    QString message;
};

QList<LogEntry> entries;

void capture(QtMsgType level, const QMessageLogContext &context, const QString &message) {
    if (qstrcmp(context.category, "roadmap.project") == 0) entries.append({level, message});
}

bool hasEntry(QtMsgType level, const char *operation, const char *result, const char *context = "") {
    return std::any_of(entries.cbegin(), entries.cend(), [=](const LogEntry &entry) {
        return entry.level == level && entry.message.contains(QLatin1String(operation)) &&
               entry.message.contains(QLatin1String(result)) && entry.message.contains(QLatin1String(context));
    });
}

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
        Project project;
        const auto plan = project.createPlan("Plan", nullptr);
        const auto id = project.createNode("Task", "task", plan, {}, plan, {}, nullptr);
        QVERIFY(project.recordFollowUp(id, "  A different language  ", {}, true, project.today(), 0.5, nullptr));
        const auto doc = CanvasFile::encodeProject(project);
        const auto records = doc["nodes"].toArray().first().toObject()["history"].toArray();
        bool found = false;
        for (const auto &entry : records) {
            auto event = entry.toObject();
            if (event["type"] != QLatin1String("follow_up_recorded")) continue;
            found = true;
            const auto payload = event["payload"].toObject();
            QCOMPARE(payload["text"].toString(), QString("  A different language  "));
            QCOMPARE(payload["recordedOn"].toString(), project.today().toString(Qt::ISODate));
        }
        QVERIFY(found);
        QString error;
        auto reopened = CanvasFile::decodeProject(doc, &error);
        QVERIFY2(reopened, qPrintable(error));
        QCOMPARE(reopened->metrics(plan).effort, 0.5);
        QCOMPARE(CanvasFile::encodeProject(*reopened), doc);
    }

    void historyPreservesChangeValuesAfterReplayAndReopening() {
        using namespace roadmap;
        Project project;
        const auto plan = project.createPlan("Plan", nullptr);
        const auto parent = project.createNode("Parent", "task", plan, {}, plan, {}, nullptr);
        const auto id = project.createNode("Task", "task", plan, {}, plan, {}, nullptr);
        Project::Edit edit;
        edit.title = "Renamed";
        edit.endDate = QDate(2027, 1, 3);
        edit.status = "done";
        QVERIFY(project.editNode(id, edit, nullptr));
        edit.endDate = {};
        edit.status = "todo";
        QVERIFY(project.editNode(id, edit, nullptr));
        QVERIFY(project.moveBranch(id, parent, {}, nullptr));
        QVERIFY(project.undo(nullptr));
        QVERIFY(project.redo(nullptr));
        edit.title = "Changed";
        edit.status.clear();
        QVERIFY(project.editNode(parent, edit, nullptr));
        QString error;
        const auto doc = CanvasFile::encodeProject(project);
        auto opened = CanvasFile::decodeProject(doc, &error);
        QVERIFY2(opened, qPrintable(error));
        QCOMPARE(CanvasFile::encodeProject(*opened), doc);
        const auto &events = opened->node(id)->history;
        QVERIFY(events.first().type == HistoryType::Created);
        int dates = 0, statuses = 0, moves = 0;
        for (const auto &event : events) {
            QVERIFY(event.task.value == id.toStdString());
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
                QVERIFY(to.parent && to.parent->value == parent.toStdString());
                QVERIFY(to.path == "Plan / Parent");
                QVERIFY(!std::get<Location>(moves == 1 ? event.after : event.before).parent);
                ++moves;
            }
        }
        QCOMPARE(dates, 2);
        QCOMPARE(statuses, 2);
        QCOMPARE(moves, 3);
    }

    void recursiveProgressCountsOnlyLeaves() {
        Project project;
        const auto plan = project.createPlan(QStringLiteral("发布"), nullptr);
        const auto add = [&](const QString &title, const QString &parent) {
            return project.createNode(title, QStringLiteral("task"), plan, parent,
                                      parent.isEmpty() ? plan : parent, {}, nullptr);
        };
        const auto development = add(QStringLiteral("开发"), {});
        const auto frontend = add(QStringLiteral("前端"), development);
        const auto backend = add(QStringLiteral("后端"), development);
        QVERIFY(!frontend.isEmpty() && !backend.isEmpty());
        QStringList tasks;
        for (int i = 0; i < 5; ++i) tasks << add(QString::number(i), frontend);
        tasks << add(QStringLiteral("接口"), backend);
        QCOMPARE(project.analysisOf(development).status, QStringLiteral("todo"));
        QCOMPARE(project.setStatus(tasks.first(), QStringLiteral("doing"), false, nullptr, nullptr), Project::StatusResult::Ok);
        QCOMPARE(project.analysisOf(development).status, QStringLiteral("doing"));
        for (int i = 0; i < tasks.size(); ++i) {
            QCOMPARE(project.setStatus(tasks[i], QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Ok);
            if (i == 3) {
                const auto info = project.analysisOf(development);
                QCOMPARE(info.children.size(), 2);
                QCOMPARE(info.done, 4);
                QCOMPARE(info.total, 6);
                QCOMPARE(project.metrics(plan).completeDone, 4);
                QCOMPARE(project.metrics(QStringLiteral("all")).completeTotal, 6);
                QCOMPARE(project.metrics(frontend).completeTotal, 5);
            }
        }
        QCOMPARE(project.analysisOf(development).status, QStringLiteral("done"));
        QCOMPARE(project.setStatus(tasks.first(), QStringLiteral("todo"), false, nullptr, nullptr), Project::StatusResult::Ok);
        QCOMPARE(project.analysisOf(development).status, QStringLiteral("doing"));
        QCOMPARE(project.setStatus(frontend, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Rejected);
    }

    void loadDeepHierarchyWithoutDependingOnThreadStackSize() {
        Project project;
        const auto plan = project.createPlan("Plan", nullptr);
        project.createNode("Task", "task", plan, {}, plan, {}, nullptr);
        auto data = CanvasFile::encodeProject(project);
        auto task = data.value("nodes").toArray().first().toObject();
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
            positions[parent.isEmpty() ? plan : parent] = QJsonObject{{id, QJsonObject{{"x", 1}, {"y", 2}}}};
            parent = id;
        }
        data["nodes"] = nodes;
        data["positions"] = positions;
        QString error;
        const auto loaded = CanvasFile::decodeProject(data, &error);
        QVERIFY2(loaded, qPrintable(error));
        QCOMPARE(loaded->analysisOf("0").status, QStringLiteral("doing"));
        QCOMPARE(loaded->analysisOf("0").total, 1);
    }

    void identicalTitlesStayInTheirOwnPlans() {
        Project project;
        const auto first = project.createPlan("Frontend", nullptr);
        const auto second = project.createPlan("Backend", nullptr);
        const auto a = project.createNode("Integration", "task", first, {}, first, {}, nullptr);
        const auto b = project.createNode("Integration", "task", second, {}, second, {}, nullptr);
        QVERIFY(!a.isEmpty() && !b.isEmpty() && a != b);
        QCOMPARE(project.search("Integration", project.scope()).size(), 1);
        QCOMPARE(project.search("Integration", project.scope()).first(), a);
        QCOMPARE(project.search("Integration", second).size(), 1);
        QCOMPARE(project.search("Integration", second).first(), b);
        QCOMPARE(project.scope(), first);
        QCOMPARE(project.selectedId(), a);
        project.setScope(second);
        QCOMPARE(project.search("Integration", project.scope()).size(), 1);
        QCOMPARE(project.search("Integration", project.scope()).first(), b);
        QCOMPARE(project.selectedId(), b);
        QCOMPARE(project.metrics(second).completeTotal, 1);
        QCOMPARE(project.metrics("all").completeTotal, 2);
        const auto original = CanvasFile::encodeProject(project);
        QVERIFY(!project.addEdge(a, b, nullptr));
        QVERIFY(!project.moveBranch(b, a, {}, nullptr));
        QCOMPARE(CanvasFile::encodeProject(project), original);
        project.setScope(first);
        QCOMPARE(project.selectedId(), a);
    }

    void eachCanvasOwnsItsSelectionAndPosition() {
        Project project(Project::InitialContent::Sample);
        const auto plan = QStringLiteral("release");
        const auto pack = QStringLiteral("T-PACK");
        const auto check = QStringLiteral("T-CHECK");
        const auto platform = QStringLiteral("platform");
        QCOMPARE(project.canvas(), plan);
        QVERIFY(project.canvasIds(plan).contains(pack));
        QVERIFY(!project.canvasIds(plan).contains(check));
        QCOMPARE(project.canvasOf(check), pack);
        QCOMPARE(project.path(check), QStringLiteral("发布计划 / 发布准备 / 核对交付清单"));
        project.setSelectedId(pack);
        project.setCanvas(pack);
        QVERIFY(project.selectedId().isEmpty());
        QCOMPARE(project.canvasIds(pack).size(), 3);
        QCOMPARE(project.listIds(pack).size(), 4);
        QCOMPARE(project.timelineIds(pack).size(), 4);
        project.setSelectedId(check);
        project.setCanvas(check);
        QVERIFY(project.canvasIds(check).isEmpty());
        QVERIFY(project.analysisOf(check).leaf);
        QCOMPARE(project.analysisOf(check).status, QStringLiteral("done"));
        project.setScope(platform);
        QVERIFY(project.search(QStringLiteral("核对"), project.scope()).isEmpty());
        project.setScope(plan);
        QCOMPARE(project.canvas(), check);
        project.setCanvas(pack);
        QCOMPARE(project.selectedId(), check);
        QCOMPARE(project.search(QStringLiteral("核对"), project.scope()).value(0), check);
        project.setCanvas(plan);
        QCOMPARE(project.selectedId(), pack);
        QVERIFY(project.undoText().isEmpty());
    }

    void editChangesSeveralFieldsAsOneCommand() {
        Project project(Project::InitialContent::Sample);
        const auto pack = QStringLiteral("T-PACK");
        const auto check = QStringLiteral("T-CHECK");
        const auto old = *project.node(check);
        Project::Edit edit;
        edit.title = QStringLiteral("新名称");
        edit.owner = QStringLiteral("新负责人");
        edit.status = QStringLiteral("doing");
        edit.milestone = true;
        edit.startDate = project.today();
        edit.endDate = project.today().addDays(-1);
        QVERIFY(!project.editNode(check, edit, nullptr));
        QVERIFY(project.undoText().isEmpty());
        edit.endDate = project.today().addDays(3);
        QVERIFY(project.editNode(check, edit, nullptr));
        QCOMPARE(project.analysisOf(pack).done, 2);
        QCOMPARE(project.node(check)->title, edit.title);
        QCOMPARE(project.node(check)->owner, edit.owner);
        QVERIFY(project.node(check)->milestone);
        QVERIFY(project.undo(nullptr));
        QVERIFY(project.undoText().isEmpty());
        QCOMPARE(project.node(check)->title, old.title);
        QCOMPARE(project.node(check)->completedOn, old.completedOn);
        QCOMPARE(project.node(check)->endDate, old.endDate);
        QVERIFY(!project.node(check)->milestone);
        QCOMPARE(project.analysisOf(pack).done, 3);
        QVERIFY(project.redo(nullptr));
        QCOMPARE(project.analysisOf(pack).done, 2);
        QCOMPARE(project.node(check)->endDate, edit.endDate);
        QVERIFY(project.successors(check).contains(QStringLiteral("M-RELEASE")));
        edit.status.clear();
        QVERIFY(project.editNode(pack, edit, nullptr));
        QVERIFY(project.node(pack)->milestone);
        QCOMPARE(project.analysisOf(pack).done, 2);
        QCOMPARE(project.analysisOf(pack).total, 3);
    }

    void splittingACompletedLeafAndUndoPreserveItsHistory() {
        Project project(Project::InitialContent::Sample);
        const auto check = QStringLiteral("T-CHECK");
        const auto release = QStringLiteral("M-RELEASE");
        QCOMPARE(project.setStatus(release, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Ok);
        const auto old = *project.node(check);
        const auto historySize = project.node(release)->history.size();
        const auto child = project.createNode(QStringLiteral(" 子项 "), QStringLiteral("task"), project.scope(),
                                              check, check, QPointF(101, 72), nullptr);
        QVERIFY(!child.isEmpty());
        QCOMPARE(project.position(check, child), QPointF(101, 72));
        QCOMPARE(project.node(child)->title, QStringLiteral("子项"));
        QCOMPARE(project.node(child)->owner, old.owner);
        QCOMPARE(project.node(child)->endDate, old.endDate);
        QVERIFY(!project.node(child)->startDate.isValid());
        QVERIFY(!project.node(child)->originalDue.isValid());
        QVERIFY(!project.node(child)->followUp.isValid());
        QVERIFY(!project.node(child)->milestone);
        QCOMPARE(project.analysisOf(check).status, QStringLiteral("todo"));
        QCOMPARE(project.analysisOf(release).status, QStringLiteral("done"));
        QCOMPARE(project.analysisOf(release).blockers, QStringList{check});
        QVERIFY(project.analysisOf(release).risk);
        QVERIFY(project.node(release)->history.size() > historySize);
        QVERIFY(project.undo(nullptr));
        QVERIFY(project.analysisOf(check).leaf);
        QCOMPARE(project.analysisOf(check).status, QStringLiteral("done"));
        QCOMPARE(project.node(check)->completedOn, old.completedOn);
        QVERIFY(!project.analysisOf(release).risk);
        QVERIFY(project.redo(nullptr));
        QVERIFY(!project.analysisOf(check).leaf);
        Project::Edit edit;
        edit.title = old.title;
        edit.owner = QStringLiteral("另一位");
        edit.endDate = project.today();
        QVERIFY(project.editNode(check, edit, nullptr));
        QCOMPARE(project.node(child)->owner, old.owner);
        QCOMPARE(project.node(child)->endDate, old.endDate);
    }

    void archivedLeavesDoNotCountButTheirParentsMustRemainValid() {
        Project project(Project::InitialContent::Sample);
        const auto pack = QStringLiteral("T-PACK");
        auto id = project.createNode(QStringLiteral("第四项"), QStringLiteral("task"), project.scope(),
                                     pack, pack, {}, nullptr);
        QCOMPARE(project.analysisOf(pack).total, 4);
        QVERIFY(project.undo(nullptr));
        QVERIFY(project.node(id)->archived);
        QCOMPARE(project.analysisOf(pack).total, 3);
        QCOMPARE(project.metrics(project.scope()).completeTotal, 6);
        QVERIFY(project.validateRelations(nullptr));
        project.node(id)->parentId = id;
        QString error;
        QVERIFY(!project.validateRelations(&error));
        QVERIFY(!error.isEmpty());
    }

    void milestoneMarksAnOrdinaryTask() {
        Project project(Project::InitialContent::Sample);
        const auto milestone = QStringLiteral("M-RELEASE");
        QVERIFY(project.node(milestone)->milestone);
        QCOMPARE(project.setStatus(milestone, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Ok);
        QVERIFY(project.analysisOf(QStringLiteral("T-LAUNCH")).blockers.isEmpty());
        QCOMPARE(project.setStatus(milestone, QStringLiteral("doing"), false, nullptr, nullptr), Project::StatusResult::Ok);
        QCOMPARE(project.analysisOf(QStringLiteral("T-LAUNCH")).blockers, QStringList{milestone});
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.status.change", "result=success", "node_id=M-RELEASE"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.reopen", "result=success", "node_id=M-RELEASE"));
    }

    void nodeEditsAndFollowUpsKeepTextInTheProject() {
        Project project(Project::InitialContent::Sample);
        const QString title = QStringLiteral("private-title-c69e");
        const QString id = project.createNode(title, QStringLiteral("task"), QStringLiteral("release"), {},
                                              QStringLiteral("release"), QPointF(40, 60), nullptr);
        QVERIFY(!id.isEmpty());
        Project::Edit edit;
        edit.title = title;
        edit.owner = QStringLiteral("private-owner-3c27");
        edit.notes = QStringLiteral("private-notes-65a8");
        QVERIFY(project.editNode(id, edit, nullptr));
        const QString followUp = QStringLiteral("private-follow-up-f403");
        QVERIFY(!project.recordFollowUp(id, followUp, {}, false, {}, 0, nullptr));
        QVERIFY(project.recordFollowUp(id, followUp, {}, true, project.today(), 0.5, nullptr));
        QCOMPARE(project.node(id)->notes, edit.notes);
        QCOMPARE(project.metrics(QStringLiteral("release")).effort, 0.5);
        QVERIFY(hasEntry(QtInfoMsg, "operation=node.create", "result=success", "kind=task"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=node.edit", "result=success"));
        QVERIFY(hasEntry(QtWarningMsg, "operation=follow_up.record", "result=rejected", "reason=missing_next_date"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=follow_up.record", "result=success"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=effort.record", "result=success", "days=0.5"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains(QStringLiteral("private-")));
    }

    void eachAncestorContributesItsOwnPrerequisites() {
        Project project;
        const auto plan = project.createPlan(QStringLiteral("发布"), nullptr);
        const auto frontend = project.createNode(QStringLiteral("前端"), QStringLiteral("task"), plan, {}, plan, {}, nullptr);
        const auto page = project.createNode(QStringLiteral("页面"), QStringLiteral("task"), plan, frontend, frontend, {}, nullptr);
        const auto integration = project.createNode(QStringLiteral("联调"), QStringLiteral("task"), plan, page, page, {}, nullptr);
        const auto api = project.createNode(QStringLiteral("接口"), QStringLiteral("task"), plan, {}, plan, {}, nullptr);
        QVERIFY(project.addEdge(api, frontend, nullptr));
        QVERIFY(project.addEdge(api, page, nullptr));
        QVERIFY(project.addEdge(api, integration, nullptr));
        QCOMPARE(project.predecessors(integration), QStringList{api});
        const auto inherited = project.inheritedPredecessors(integration);
        QCOMPARE(inherited.size(), 2);
        QVERIFY(inherited.contains(qMakePair(api, frontend)));
        QVERIFY(inherited.contains(qMakePair(api, page)));
        QCOMPARE(project.analysisOf(integration).blockers, QStringList{api});
        QVERIFY(project.removeEdge(api, integration, nullptr));
        QVERIFY(project.removeEdge(api, page, nullptr));
        QVERIFY(project.predecessors(integration).isEmpty());
        QCOMPARE(project.analysisOf(integration).blockers, QStringList{api});
        QStringList blockers;
        QCOMPARE(project.setStatus(integration, QStringLiteral("done"), false, &blockers, nullptr), Project::StatusResult::Blocked);
        QCOMPARE(blockers, QStringList{api});
        Project::Edit edit;
        edit.title = project.node(integration)->title;
        edit.status = QStringLiteral("done");
        QVERIFY(!project.editNode(integration, edit, nullptr));
        edit.force = true;
        QVERIFY(project.editNode(integration, edit, nullptr));
        QVERIFY(project.analysisOf(integration).risk);
        QVERIFY(project.analysisOf(frontend).risk);
        QVERIFY(project.removeEdge(api, frontend, nullptr));
        QVERIFY(project.analysisOf(integration).blockers.isEmpty());
        QVERIFY(!project.node(integration)->riskAccepted);
        QVERIFY(project.undo(nullptr));
        QVERIFY(project.node(integration)->riskAccepted);
        QCOMPARE(project.setStatus(api, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Ok);
        QVERIFY(!project.analysisOf(integration).risk);
        QVERIFY(!project.node(integration)->riskAccepted);
        QCOMPARE(project.inheritedPredecessors(integration).size(), 1);
    }

    void riskHistoryPreservesBlockersAndTheirSourcesAfterRemovingDependencies() {
        Project project;
        const auto plan = project.createPlan(QStringLiteral("private-plan"), nullptr);
        const auto add = [&](const QString &title, const QString &parent = {}) {
            return project.createNode(title, QStringLiteral("task"), plan, parent,
                                      parent.isEmpty() ? plan : parent, {}, nullptr);
        };
        const auto frontend = add(QStringLiteral("前端"));
        const auto page = add(QStringLiteral("页面"), frontend);
        const auto integration = add(QStringLiteral("联调"), page);
        const auto api = add(QStringLiteral("接口"));
        const auto design = add(QStringLiteral("设计"));
        const auto ready = add(QStringLiteral("文档"));
        QCOMPARE(project.setStatus(ready, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Ok);
        QVERIFY(project.addEdge(api, frontend, nullptr));
        QVERIFY(project.addEdge(api, page, nullptr));
        QVERIFY(project.addEdge(design, integration, nullptr));
        QVERIFY(project.addEdge(ready, integration, nullptr));
        Project::Edit edit;
        edit.title = project.node(integration)->title;
        edit.status = QStringLiteral("done");
        edit.force = true;
        QVERIFY(project.editNode(integration, edit, nullptr));
        QVERIFY(project.removeEdge(api, frontend, nullptr));
        QVERIFY(project.removeEdge(api, page, nullptr));
        QVERIFY(project.removeEdge(design, integration, nullptr));
        QVERIFY(!project.analysisOf(integration).risk);
        const auto &history = project.node(integration)->history;
        const auto risk = std::find_if(history.cbegin(), history.cend(), [](const auto &event) {
            return event.type == roadmap::HistoryType::RiskAccepted;
        });
        QVERIFY(risk != history.cend());
        QCOMPARE(int(risk->sources.size()), 3);
        QSet<QString> owners;
        for (const auto &entry : risk->sources) {
            const auto id = QString::fromStdString(entry.source.prerequisite.value);
            QVERIFY(id == api || id == design);
            QCOMPARE(QString::fromStdString(entry.prerequisitePath), project.path(id));
            const auto owner = QString::fromStdString(entry.source.declaredOn.value);
            QCOMPARE(QString::fromStdString(entry.declaredOnPath), project.path(owner));
            owners.insert(owner);
        }
        QVERIFY(owners.contains(frontend) && owners.contains(page) && owners.contains(integration));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains(QStringLiteral("private-plan")));
    }

    void rejectInheritedCycleEvenWhenBothLeavesAreDone() {
        Project project;
        const auto plan = project.createPlan(QStringLiteral("发布"), nullptr);
        const auto frontend = project.createNode(QStringLiteral("前端"), QStringLiteral("task"), plan, {}, plan, {}, nullptr);
        const auto backend = project.createNode(QStringLiteral("后端"), QStringLiteral("task"), plan, {}, plan, {}, nullptr);
        const auto integration = project.createNode(QStringLiteral("联调"), QStringLiteral("task"), plan, frontend, frontend, {}, nullptr);
        const auto api = project.createNode(QStringLiteral("接口"), QStringLiteral("task"), plan, backend, backend, {}, nullptr);
        QVERIFY(project.addEdge(api, frontend, nullptr));
        for (int pass = 0; pass < 2; ++pass) {
            // Completing the child on the previous iteration records a derived status change.
            const auto historySize = project.node(backend)->history.size();
            if (pass) {
                const auto &derived = project.node(backend)->history.last();
                QVERIFY(derived.type == roadmap::HistoryType::StatusChanged && derived.derived);
            }
            QString error;
            const auto conflict = project.checkDependency(integration, backend);
            QVERIFY(conflict.path.contains(integration));
            QVERIFY(conflict.path.contains(api));
            QCOMPARE(conflict.path.first(), conflict.path.last());
            QVERIFY(!project.addEdge(integration, backend, &error));
            QVERIFY(error.contains(QStringLiteral("循环")));
            QVERIFY(error.contains(project.path(integration)));
            QVERIFY(error.contains(project.path(api)));
            QVERIFY(project.predecessors(backend).isEmpty());
            QCOMPARE(project.node(backend)->history.size(), historySize);
            QCOMPARE(project.predecessors(frontend), QStringList{api});
            QCOMPARE(project.setStatus(api, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Ok);
            QCOMPARE(project.setStatus(integration, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Ok);
        }
        QVERIFY(!project.addEdge(api, backend, nullptr));
        QVERIFY(!project.addEdge(backend, api, nullptr));
        QVERIFY(!project.addEdge(api, frontend, nullptr));
        QVERIFY(!project.addEdge(api, api, nullptr));
        QVERIFY(!project.addEdge(api, QStringLiteral("missing"), nullptr));
        QVERIFY(project.undo(nullptr));
        QVERIFY(project.predecessors(frontend).isEmpty());
        QVERIFY(project.redo(nullptr));
        QCOMPARE(project.predecessors(frontend), QStringList{api});
    }

    void branchTraversalKeepsSiblingOrderAcrossMovesReplayAndReload() {
        Project project;
        const auto plan = project.createPlan("Release", nullptr);
        const auto a = project.createNode("A", "task", plan, {}, plan, {}, nullptr);
        const auto b = project.createNode("B", "task", plan, {}, plan, {}, nullptr);
        const auto child = project.createNode("Integration", "task", plan, a, a, {}, nullptr);
        const auto api = project.createNode("API", "task", plan, b, b, {}, nullptr);
        QVERIFY(project.addEdge(api, child, nullptr));
        const auto check = [&](const Project &model, const QString &owner) {
            const auto order = model.listIds(plan);
            QCOMPARE(order.size(), 4);
            QCOMPARE(order.at(0), a);
            QCOMPARE(order.at(1), owner == a ? child : b);
            QCOMPARE(order.at(2), owner == a ? b : child);
            QCOMPARE(order.at(3), api);
            QCOMPARE(model.listIds(owner).at(1), child);
            QCOMPARE(model.canvasIds(owner).first(), child);
            QVERIFY(!model.canvasIds(owner == a ? b : a).contains(child));
            QCOMPARE(model.node(child)->parentId, owner);
            QCOMPARE(model.predecessors(child), QStringList{api});
            QCOMPARE(model.successors(api), QStringList{child});
            QCOMPARE(model.analysisOf(child).blockers, QStringList{api});
            QCOMPARE(model.search("Integration", plan).value(0), child);
        };
        check(project, a);
        QVERIFY(!project.moveBranch(child, api, {}, nullptr));
        check(project, a);
        QVERIFY(project.moveBranch(child, b, {}, nullptr));
        check(project, b);
        QVERIFY(project.undo(nullptr));
        check(project, a);
        QVERIFY(project.redo(nullptr));
        check(project, b);
        QTemporaryDir folder;
        const auto fileName = folder.filePath("indexed.json");
        QString error;
        QVERIFY2(CanvasFile::save(fileName, project, {}, &error), qPrintable(error));
        auto file = CanvasFile::open(fileName, &error);
        QVERIFY2(file.project, qPrintable(error));
        Project opened(Project::InitialContent::Sample);
        opened.replaceWith(std::move(*file.project));
        QVERIFY(!opened.node("T-PACK"));
        check(opened, b);
    }

    void movingABranchIsOneUndoableChange() {
        Project project;
        const auto plan = project.createPlan(QStringLiteral("发布"), nullptr);
        const auto feature = project.createNode(QStringLiteral("开发"), QStringLiteral("task"), plan, {}, plan, {}, nullptr);
        const auto stage = project.createNode(QStringLiteral("交付"), QStringLiteral("task"), plan, {}, plan, {50, 60}, nullptr);
        const auto branch = project.createNode(QStringLiteral("前端"), QStringLiteral("milestone"), plan, feature, feature,
                                               {53, 81}, nullptr);
        const auto leaf = project.createNode(QStringLiteral("联调"), QStringLiteral("task"), plan, branch, branch,
                                             {110, 220}, nullptr);
        const auto api = project.createNode(QStringLiteral("接口"), QStringLiteral("task"), plan, {}, plan, {100, 10}, nullptr);
        QVERIFY(project.addEdge(api, stage, nullptr));
        QCOMPARE(project.setStatus(leaf, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Ok);
        QVERIFY(project.recordFollowUp(branch, QStringLiteral("工作记录"), {}, true, project.today(), 0.5, nullptr));
        const auto firstRecord = project.node(branch)->history.first();
        const auto targetPosition = QPointF(341, 170);
        project.setCanvas(feature);
        QString error;
        QVERIFY2(project.moveBranch(branch, stage, targetPosition, &error), qPrintable(error));
        QCOMPARE(project.canvas(), stage);
        QCOMPARE(project.selectedId(), branch);
        QCOMPARE(project.position(stage, branch), targetPosition);
        QCOMPARE(project.position(branch, leaf), QPointF(110, 220));
        QCOMPARE(project.position(plan, stage), QPointF(50, 60));
        const auto &preserved = project.node(branch)->history.first();
        QVERIFY(preserved.type == firstRecord.type && preserved.task == firstRecord.task &&
                preserved.text == firstRecord.text && preserved.at == firstRecord.at);
        QCOMPARE(project.metrics(stage).effort, 0.5);
        QVERIFY(project.node(branch)->milestone);
        QVERIFY(project.analysisOf(feature).leaf);
        QCOMPARE(project.analysisOf(feature).status, QStringLiteral("todo"));
        QCOMPARE(project.analysisOf(stage).done, 1);
        QCOMPARE(project.analysisOf(leaf).blockers, QStringList{api});
        QVERIFY(project.analysisOf(leaf).risk);
        project.setCanvas(feature);
        QVERIFY(project.selectedId().isEmpty());
        QVERIFY(project.undo(nullptr));
        QCOMPARE(project.canvas(), feature);
        QCOMPARE(project.selectedId(), branch);
        QCOMPARE(project.position(feature, branch), QPointF(53, 81));
        QCOMPARE(project.metrics(feature).effort, 0.5);
        QCOMPARE(project.analysisOf(feature).status, QStringLiteral("done"));
        QVERIFY(!project.analysisOf(leaf).risk);
        QVERIFY(project.redo(nullptr));
        QCOMPARE(project.canvas(), stage);
        QCOMPARE(project.selectedId(), branch);
        QCOMPARE(project.position(stage, branch), targetPosition);
        QCOMPARE(project.position(branch, leaf), QPointF(110, 220));
        QVERIFY(hasEntry(QtInfoMsg, "operation=branch.move", "result=success"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains(QStringLiteral("前端")));
    }

    void movingFromTheListKeepsTheCanvasAcrossUndoAndRedo() {
        Project project;
        QString error;
        const auto plan = project.createPlan("Release", &error);
        const auto source = project.createNode("Source", "task", plan, {}, plan, {}, &error);
        const auto target = project.createNode("Target", "task", plan, {}, plan, {}, &error);
        const QPointF original(27, 36);
        const auto task = project.createNode("Task", "task", plan, source, source, original, &error);
        project.setCanvas(plan);
        project.setSelectedId(source);
        const QPointF destination(93, 52);
        QVERIFY2(project.moveBranch(task, target, destination, &error, Project::ListMoveState{}), qPrintable(error));
        const auto check = [&](const QString &parent, const QPointF &position) {
            QCOMPARE(project.canvas(), plan);
            QCOMPARE(project.selectedId(), source);
            QCOMPARE(project.inspectedId(), task);
            QCOMPARE(project.canvasOf(task), parent);
            QCOMPARE(project.position(parent, task), position);
        };
        check(target, destination);
        QVERIFY(project.undo(&error));
        check(source, original);
        QVERIFY(project.redo(&error));
        check(target, destination);
    }

    void invalidBranchMovesLeaveTheProjectUntouched() {
        Project project(Project::InitialContent::Sample);
        const auto pack = QStringLiteral("T-PACK");
        const auto check = QStringLiteral("T-CHECK");
        const auto milestone = QStringLiteral("M-RELEASE");
        const auto historySize = project.node(check)->history.size();
        const auto oldPosition = project.position(pack, check);
        const auto oldSelection = project.selectedId();
        QString error;
        QVERIFY(!project.moveBranch(check, milestone, {}, &error));
        QVERIFY(error.contains(QStringLiteral("祖先")));
        QVERIFY(!project.moveBranch(check, QStringLiteral("platform"), {}, &error));
        QVERIFY(!project.moveBranch(pack, check, {}, &error));
        QVERIFY(error.contains(QStringLiteral("后代")));
        QVERIFY(!project.moveBranch(pack, pack, {}, &error));
        QVERIFY(!project.moveBranch(check, pack, {}, &error));
        QCOMPARE(project.position(pack, check), oldPosition);
        QCOMPARE(project.node(check)->parentId, pack);
        QCOMPARE(project.node(check)->history.size(), historySize);
        QCOMPARE(project.analysisOf(pack).done, 3);
        QCOMPARE(project.predecessors(milestone), QStringList{check});
        QCOMPARE(project.selectedId(), oldSelection);
        QVERIFY(project.undoText().isEmpty());

        const auto plan = project.scope();
        const auto api = project.createNode(QStringLiteral("接口"), QStringLiteral("task"), plan, {}, plan, {}, nullptr);
        const auto backend = project.createNode(QStringLiteral("后端"), QStringLiteral("task"), plan, {}, plan, {}, nullptr);
        QVERIFY(project.addEdge(api, pack, nullptr));
        QVERIFY(project.addEdge(check, backend, nullptr));
        const auto conflict = project.checkBranchMove(api, backend);
        QVERIFY(conflict.path.contains(api));
        QVERIFY(conflict.path.contains(check));
        QCOMPARE(project.canvasOf(api), plan);
        QVERIFY(project.canvasIds(plan).contains(api));
        QVERIFY(project.canvasIds(backend).isEmpty());
        QVERIFY(!project.moveBranch(api, backend, {}, &error));
        QVERIFY(error.contains(QStringLiteral("循环")));
        QCOMPARE(project.canvasOf(api), plan);
        QVERIFY(project.analysisOf(backend).leaf);
        QVERIFY(project.moveBranch(check, plan, {900, 100}, &error));
        QCOMPARE(project.canvasOf(check), plan);
        QVERIFY(project.analysisOf(check).blockers.isEmpty());
        QCOMPARE(project.analysisOf(pack).total, 2);
        QVERIFY(project.undo(nullptr));
        QCOMPARE(project.analysisOf(check).blockers, QStringList{api});
    }

    void replayRejectsInvalidRelationsBeforeChangingLayout() {
        Project project(Project::InitialContent::Sample);
        const auto pack = QStringLiteral("T-PACK");
        const auto check = QStringLiteral("T-CHECK");
        const auto moved = QPointF(300, 310);
        project.moveNodes(project.scope(), {{pack, moved}}, QStringLiteral("移动"));
        project.node(pack)->parentId = check;
        QString error;
        QVERIFY(!project.undo(&error));
        QVERIFY(error.contains(QStringLiteral("循环")));
        QCOMPARE(project.position(project.scope(), pack), moved);
        project.node(pack)->parentId.clear();
        QVERIFY(project.undo(nullptr));
    }

    void dependencyPreviewAndOtherNoOpsStayQuiet() {
        Project project(Project::InitialContent::Sample);
        QVERIFY(!project.dependencyError(QStringLiteral("M-RELEASE"), QStringLiteral("T-SEC")).isEmpty());
        QVERIFY(!project.undo(nullptr));
        QVERIFY(!project.redo(nullptr));
        QVERIFY(project.setStatus(QStringLiteral("T-SEC"), QStringLiteral("doing"), false, nullptr, nullptr) ==
                Project::StatusResult::Ok);
        QVERIFY(entries.isEmpty());
    }

    void rejectedStatusAndCreationLogOnlyValidationCodes() {
        Project project(Project::InitialContent::Sample);
        const auto id = QStringLiteral("T-ROLL");
        QCOMPARE(project.setStatus(id, QStringLiteral("private-status"), false, nullptr, nullptr),
                 Project::StatusResult::Rejected);
        // Simulate invalid data at the command boundary, as in the replay validation test.
        project.node(id)->parentId = QStringLiteral("private-missing-parent");
        QVERIFY(project.createNode(QStringLiteral("private-task"), QStringLiteral("task"), project.scope(), {},
                                   project.scope(), {}, nullptr).isEmpty());
        QVERIFY(hasEntry(QtWarningMsg, "operation=task.status.change", "result=rejected", "reason=invalid_status"));
        QVERIFY(hasEntry(QtWarningMsg, "operation=node.create", "result=rejected", "reason=invalid_relations"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains(QStringLiteral("private-")));
    }

    void duplicateStatusRequestsKeepExistingResultsAndHistoryWithoutLogs() {
        Project project(Project::InitialContent::Sample);
        const QString launch = QStringLiteral("T-LAUNCH");
        const QString milestone = QStringLiteral("M-RELEASE");
        const QString done = QStringLiteral("done");
        QCOMPARE(project.setStatus(launch, done, true, nullptr, nullptr), Project::StatusResult::Ok);
        const auto riskHistory = project.node(launch)->history.size();
        entries.clear();
        QCOMPARE(project.setStatus(launch, done, false, nullptr, nullptr), Project::StatusResult::Blocked);
        QCOMPARE(project.node(launch)->history.size(), riskHistory);
        QVERIFY(entries.isEmpty());

        QCOMPARE(project.setStatus(milestone, done, false, nullptr, nullptr), Project::StatusResult::Ok);
        const auto milestoneHistory = project.node(milestone)->history.size();
        entries.clear();
        QCOMPARE(project.setStatus(milestone, done, false, nullptr, nullptr), Project::StatusResult::Ok);
        QCOMPARE(project.node(milestone)->history.size(), milestoneHistory);
        QVERIFY(entries.isEmpty());
    }

    void dependencyRejectionAndCommandReplay() {
        Project project(Project::InitialContent::Sample);
        const QString from = QStringLiteral("T-ROLL");
        const QString to = QStringLiteral("M-RELEASE");
        QVERIFY(project.addEdge(from, to, nullptr));
        QString error;
        QVERIFY(!project.addEdge(to, from, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(project.undo(nullptr));
        QVERIFY(!project.successors(from).contains(to));
        QVERIFY(project.redo(nullptr));
        QVERIFY(project.successors(from).contains(to));
        QVERIFY(project.removeEdge(from, to, nullptr));
        QVERIFY(hasEntry(QtInfoMsg, "operation=dependency.add", "result=success", "from_id=T-ROLL to_id=M-RELEASE"));
        QVERIFY(hasEntry(QtWarningMsg, "operation=dependency.add", "result=rejected", "reason=cycle"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=dependency.remove", "result=success", "from_id=T-ROLL to_id=M-RELEASE"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=project.undo", "result=success", "command=dependency.add"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=project.redo", "result=success", "command=dependency.add"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains(QStringLiteral("发布验收")));
    }

    void redoLogsRiskClear() {
        Project project(Project::InitialContent::Sample);
        const QString milestone = QStringLiteral("M-RELEASE");
        const QString launch = QStringLiteral("T-LAUNCH");
        QCOMPARE(project.setStatus(launch, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Blocked);
        QCOMPARE(project.setStatus(launch, QStringLiteral("done"), true, nullptr, nullptr), Project::StatusResult::Ok);
        QVERIFY(hasEntry(QtWarningMsg, "operation=task.status.change", "result=rejected", "reason=blocked"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.risk.complete", "result=success", "node_id=T-LAUNCH"));
        QVERIFY(project.removeEdge(milestone, launch, nullptr));
        QVERIFY(project.undo(nullptr));
        QVERIFY(project.node(launch)->riskAccepted);
        entries.clear();
        QVERIFY(project.redo(nullptr));
        QVERIFY(!project.node(launch)->riskAccepted);
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.risk.clear", "result=success", "node_id=T-LAUNCH"));
    }

    void undoCreateAndReset() {
        Project project(Project::InitialContent::Sample);
        const QString milestone = project.createNode(QStringLiteral("private-milestone"), QStringLiteral("milestone"),
                                                     QStringLiteral("release"), {}, QStringLiteral("release"),
                                                     QPointF(40, 60), nullptr);
        QVERIFY(!milestone.isEmpty());
        QVERIFY(project.node(milestone)->milestone);
        QVERIFY(project.undo(nullptr));
        QVERIFY(project.node(milestone)->archived);
        QVERIFY(hasEntry(QtInfoMsg, "operation=project.undo", "result=success", "command=node.create"));
        project.reset();
        QVERIFY(!project.node(milestone));
        QVERIFY(hasEntry(QtInfoMsg, "operation=project.reset", "result=success"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains(QStringLiteral("private-milestone")));
    }

    void canvasSaveAndOpenProtectTheDestinationFromTheLog() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto active = directory.filePath(QStringLiteral("canvas.json"));
        const auto alias = directory.filePath(QStringLiteral("./canvas.json"));
        Project project;
        LogSettings settings;
        settings.filePath = active;
        LoggingSession logging;
        logging.configure(settings);

        QString error;
        QVERIFY2(CanvasFile::save(alias, project, {}, &error), qPrintable(error));
        QFile file(active);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto original = file.readAll();
        file.close();
        const auto document = QJsonDocument::fromJson(original);
        QCOMPARE(document.object().value(QStringLiteral("version")).toInt(), 2);

        logging.configure(settings);
        auto reopened = CanvasFile::open(alias, &error);
        QVERIFY2(reopened.project, qPrintable(error));
        QCOMPARE(CanvasFile::encodeProject(*reopened.project), CanvasFile::encodeProject(project));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
    }

private:
    QtMessageHandler previousHandler_ = nullptr;
};

QTEST_GUILESS_MAIN(ProjectLoggingTest)

#include "project_logging.moc"
