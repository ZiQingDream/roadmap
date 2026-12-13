#include "canvasfile.hpp"
#include "panels.hpp"

#include <QApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QFile>
#include <QElapsedTimer>
#include <cstdio>
#include <cstdlib>
#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

namespace {

void require(bool ok, const QString &reason) {
    if (!ok) throw reason;
}

void recordMemory(QJsonObject &report, const char *name) {
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS counters{};
    require(GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)), "working set");
    report.insert(name, counters.WorkingSetSize / 1048576.0);
#else
    report.insert(name, QJsonValue::Null);
#endif
}

QString key(int index) { return QString::number(index); }

struct Sample {
    const char *name;
    int tasks;
    int dependencies;
    bool chain;
    int history;
};

constexpr Sample samples[] = {
    {"daily", 100, 0, false, 0},
    {"graph", 2000, 3997, false, 0},
    {"large", 10000, 0, false, 0},
    {"deep", 2500, 0, true, 0},
    {"history", 100, 0, false, 100000}
};

QJsonObject fixture(const Sample &sample) {
    QJsonArray tasks, dependencies, history;
    for (int n = 0; n < sample.history; ++n)
        history.append(QJsonObject{{"type", "follow_up_recorded"}, {"at", "2026-01-01T05:00:00.000Z"},
                                   {"payload", QJsonObject{{"text", QStringLiteral("Progress %1").arg(n)},
                                                           {"recordedOn", "2026-01-01"}}}});
    QJsonObject positions, layouts;
    const auto today = QDate::currentDate().toString(Qt::ISODate);
    for (int i = 1; i <= sample.tasks; ++i) {
        const QString parent = sample.chain && i > 1 ? key(i - 1) : QString{};
        tasks.append(QJsonObject{
            {"id", key(i)}, {"title", "Task " + key(i)}, {"planId", "plan"},
            {"parentId", parent}, {"owner", "Team"}, {"notes", ""}, {"status", "todo"},
            {"followUp", today}, {"originalDue", {}}, {"startDate", {}}, {"endDate", {}},
            {"completedOn", {}}, {"milestone", false}, {"riskAccepted", false},
            {"archived", false}, {"history", i == 1 ? history : QJsonArray{}}});
        if (sample.dependencies) {
            for (int distance : {1, 2})
                if (i > distance) dependencies.append(QJsonObject{{"from", key(i - distance)}, {"to", key(i)}});
        }
        if (parent.isEmpty())
            positions.insert(key(i), QJsonObject{{"x", ((i - 1) % 100) * 320}, {"y", ((i - 1) / 100) * 220}});
        else layouts.insert(parent, QJsonObject{{key(i), QJsonObject{{"x", 0}, {"y", 0}}}});
    }
    layouts.insert("plan", positions);
    const QJsonArray plans{QJsonObject{{"id", "plan"}, {"name", "Plan"}}};
    const QJsonObject project{{"title", "Benchmark"}, {"plans", plans}, {"nodes", tasks},
                              {"positions", layouts}, {"dependencies", dependencies}, {"efforts", QJsonArray{}}};
    const QJsonObject view{{"activeScope", "plan"}, {"lastCanvas", QJsonObject{{"plan", "plan"}}},
                           {"selections", QJsonObject{}}, {"listFolds", QJsonObject{}}, {"cameras", QJsonObject{}}};
    return {{"format", "roadmap-canvas"}, {"version", 2}, {"project", project}, {"view", view}};
}

void generate(const Sample &sample, const QString &path) {
    QFile input(path);
    const auto bytes = QJsonDocument(fixture(sample)).toJson();
    require(input.open(QIODevice::WriteOnly) && input.write(bytes) == bytes.size(), "fixture");
    input.close();
}

QJsonObject run(const Sample &sample) {
    QTemporaryDir dir;
    require(dir.isValid(), "temporary directory");
    const QString input = dir.filePath("input.json"), output = dir.filePath("output.json");
    generate(sample, input);
    QJsonObject report{{"sample", sample.name}, {"tasks", sample.tasks}, {"edges", sample.dependencies},
                       {"events", sample.history}, {"qt", qVersion()}};
    const auto measure = [&](const char *name, auto action) {
        QElapsedTimer timer;
        timer.start();
        action();
        report.insert(name, timer.nsecsElapsed() / 1000000.0);
    };

    QString error;
    CanvasFile file;
    measure("load", [&] { file = CanvasFile::open(input, &error); });
    require(file.project != nullptr, error);
    recordMemory(report, "loaded_mib");
    const auto &project = *file.project;
    bool saved = false;
    measure("save", [&] { saved = CanvasFile::save(output, project, {}, &error); });
    require(saved, error);
    report.insert("bytes", double(QFile(output).size()));

    QVector<QString> queries;
    for (int i = 0; i < 1000; ++i) queries.append(key(1 + (i * 7937) % sample.tasks));
    int hits = 0;
    measure("lookup", [&] {
        for (const auto &id : queries) {
            const auto *task = project.node(id);
            if (task && task->id == id && !task->title.isEmpty()) ++hits;
        }
    });
    require(hits == 1000, "lookup");
    int todo = 0;
    measure("list", [&] {
        for (const auto &id : project.listIds("plan")) {
            if (!project.node(id)->title.isEmpty() && project.analysisOf(id).status == "todo") ++todo;
        }
    });
    require(todo == sample.tasks, "task count/status");

    const int total = sample.chain ? 1 : sample.tasks;
    Project::Metrics before;
    measure("metrics", [&] { before = project.metrics("plan"); });
    require(!before.completeDone && before.completeTotal == total, "initial progress");
    int follows = 0;
    measure("follow", [&] { follows = project.followUps("plan").size(); });
    require(follows == sample.tasks, "follow-ups");
    if (sample.dependencies) {
        int edges = 0;
        for (const auto &id : project.listIds("plan")) edges += project.predecessors(id).size();
        require(edges == sample.dependencies, "edge count");
        Project::DependencyRejection rejected;
        measure("validate", [&] { rejected = project.checkDependency("1", key(sample.tasks)); });
        require(!rejected && project.analysisOf("2").blockers.contains("1"), "legal edge/blocker");
    }
    if (sample.chain) {
        QString path;
        measure("path", [&] { path = project.path(key(sample.tasks)); });
        require(path.count(" / ") == 2500, "task depth");
        int branch = 0;
        measure("branch", [&] { branch = project.listIds("1251").size(); });
        require(branch == 1250, "branch size");
    }
    if (sample.history) {
        int count = 0;
        measure("history", [&] {
            for (const auto &event : project.node("1")->history)
                if (event.type == roadmap::HistoryType::FollowUpRecorded && !event.text.empty()) ++count;
        });
        require(count == 100000, "history count");
    }

    const auto id = sample.chain ? key(sample.tasks) : key(1);
    Project::StatusResult changed;
    measure("complete", [&] { changed = file.project->setStatus(id, "done", false, nullptr, &error); });
    require(changed == Project::StatusResult::Ok, "completion");
    const auto after = project.metrics("plan");
    require(after.completeDone == 1 && after.completeTotal == total, "updated progress");
    report.insert("done", after.completeDone);
    require(project.analysisOf("1").status == "done", "propagation to root");
    if (sample.dependencies) require(project.analysisOf("2").blockers.isEmpty(), "blocker cleared");

    TaskListPanel list(file.project.get());
    list.sync();
    measure("refresh", [&] { list.sync(); });
    const auto *table = list.findChild<QTableWidget *>();
    require(table && table->rowCount() == sample.tasks, "list rows");
    report.insert("list_rows", table->rowCount());
    recordMemory(report, "refreshed_mib");
    return report;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        for (const auto &sample : samples) {
            if (argc != 2 || QLatin1String(sample.name) != QString::fromLocal8Bit(argv[1])) continue;
            std::puts(QJsonDocument(run(sample)).toJson(QJsonDocument::Compact).constData());
            return EXIT_SUCCESS;
        }
        std::fprintf(stderr, "Pass one of daily, graph, large, deep, history\n");
    } catch (const QString &reason) {
        std::fprintf(stderr, "Benchmark check failed: %s\n", qPrintable(reason));
    }
    return EXIT_FAILURE;
}
