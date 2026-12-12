#include "canvasfile.hpp"
#include "logging.hpp"
#include "project.hpp"

#include <QFile>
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

    void taskStatusAndMilestoneReversion() {
        Project project(Project::InitialContent::Sample);
        const QString task = QStringLiteral("T-SEC");
        const QString milestone = QStringLiteral("M-RELEASE");
        QVERIFY(project.setStatus(task, QStringLiteral("done"), false, nullptr, nullptr) == Project::StatusResult::Ok);
        QVERIFY(project.confirmMilestone(milestone, nullptr));
        QVERIFY(project.setStatus(task, QStringLiteral("doing"), false, nullptr, nullptr) == Project::StatusResult::Ok);
        QCOMPARE(project.node(milestone)->status, QStringLiteral("pending"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.status.change", "result=success", "node_id=T-SEC"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=milestone.confirm", "result=success", "node_id=M-RELEASE"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=task.reopen", "result=success", "node_id=T-SEC"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=milestone.revert", "result=success", "node_id=M-RELEASE"));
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

    void dependencyPreviewAndOtherNoOpsStayQuiet() {
        Project project(Project::InitialContent::Sample);
        QVERIFY(!project.dependencyError(QStringLiteral("M-RELEASE"), QStringLiteral("T-SEC")).isEmpty());
        QVERIFY(!project.undo(nullptr));
        QVERIFY(!project.redo(nullptr));
        QVERIFY(project.setStatus(QStringLiteral("T-SEC"), QStringLiteral("doing"), false, nullptr, nullptr) ==
                Project::StatusResult::Ok);
        QVERIFY(entries.isEmpty());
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

        QCOMPARE(project.setStatus(QStringLiteral("T-SEC"), done, false, nullptr, nullptr), Project::StatusResult::Ok);
        QVERIFY(project.confirmMilestone(milestone, nullptr));
        const auto milestoneHistory = project.node(milestone)->history.size();
        entries.clear();
        QVERIFY(project.confirmMilestone(milestone, nullptr));
        QCOMPARE(project.node(milestone)->history.size(), milestoneHistory + 1);
        QVERIFY(entries.isEmpty());
    }

    void dependencyRejectionAndCommandReplay() {
        Project project(Project::InitialContent::Sample);
        const QString from = QStringLiteral("T-ROLL");
        const QString to = QStringLiteral("T-SEC");
        QVERIFY(project.addEdge(from, to, nullptr));
        QString error;
        QVERIFY(!project.addEdge(QStringLiteral("M-RELEASE"), to, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(project.undo(nullptr));
        QVERIFY(!project.successors(from).contains(to));
        QVERIFY(project.redo(nullptr));
        QVERIFY(project.successors(from).contains(to));
        QVERIFY(project.removeEdge(from, to, nullptr));
        QVERIFY(hasEntry(QtInfoMsg, "operation=dependency.add", "result=success", "from_id=T-ROLL to_id=T-SEC"));
        QVERIFY(hasEntry(QtWarningMsg, "operation=dependency.add", "result=rejected", "reason=cycle"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=dependency.remove", "result=success", "from_id=T-ROLL to_id=T-SEC"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=project.undo", "result=success", "command=dependency.add"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=project.redo", "result=success", "command=dependency.add"));
        for (const auto &entry : entries) QVERIFY(!entry.message.contains(QStringLiteral("发布验收")));
    }

    void redoLogsMilestoneReversionAndRiskClear() {
        Project project(Project::InitialContent::Sample);
        const QString blocker = QStringLiteral("T-SEC");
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

        QCOMPARE(project.setStatus(blocker, QStringLiteral("done"), false, nullptr, nullptr), Project::StatusResult::Ok);
        QVERIFY(project.confirmMilestone(milestone, nullptr));
        const QString newBlocker = project.createNode(QStringLiteral("additional prerequisite"), QStringLiteral("task"),
                                                      QStringLiteral("platform"), {}, QStringLiteral("platform"),
                                                      QPointF(40, 60), nullptr);
        QVERIFY(!newBlocker.isEmpty());
        QVERIFY(project.addEdge(newBlocker, milestone, nullptr));
        QVERIFY(project.undo(nullptr));
        QCOMPARE(project.node(milestone)->status, QStringLiteral("confirmed"));
        entries.clear();
        QVERIFY(project.redo(nullptr));
        QCOMPARE(project.node(milestone)->status, QStringLiteral("pending"));
        QVERIFY(hasEntry(QtInfoMsg, "operation=milestone.revert", "result=success", "node_id=M-RELEASE"));
    }

    void undoRejectionAndReset() {
        Project project(Project::InitialContent::Sample);
        const QString milestone = project.createNode(QStringLiteral("private-milestone"), QStringLiteral("milestone"),
                                                     QStringLiteral("release"), {}, QStringLiteral("release"),
                                                     QPointF(40, 60), nullptr);
        QVERIFY(!milestone.isEmpty());
        const QString task = QStringLiteral("T-ROLL");
        Project::Edit edit;
        edit.title = project.node(task)->title;
        edit.milestoneEditable = true;
        edit.milestoneId = milestone;
        QVERIFY(project.editNode(task, edit, nullptr));
        QVERIFY(!project.undo(nullptr));
        QVERIFY(!project.node(milestone)->archived);
        QVERIFY(hasEntry(QtWarningMsg, "operation=project.undo", "result=rejected", "reason=node_has_dependents"));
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
        QCOMPARE(document.object().value(QStringLiteral("version")).toInt(), 1);

        logging.configure(settings);
        auto reopened = CanvasFile::open(alias, &error);
        QVERIFY2(reopened.project, qPrintable(error));
        QCOMPARE(reopened.project->toJson(), project.toJson());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
    }

private:
    QtMessageHandler previousHandler_ = nullptr;
};

QTEST_GUILESS_MAIN(ProjectLoggingTest)

#include "project_logging.moc"
