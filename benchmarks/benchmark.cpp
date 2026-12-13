#include <roadmap/application.hpp>
#include "panels.hpp"
#include "presenter.hpp"

#include <QApplication>
#include <QDate>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QFile>
#include <QElapsedTimer>
#include <cstdio>
#include <cstdlib>
#include <type_traits>
#include <utility>
#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

namespace {

void require(bool ok, const QString &reason) {
    if (!ok) throw reason;
}

template<class T>
T checked(roadmap::Result<T> result) {
    if (!result) throw QString::fromStdString(result.error.reason + " " + result.error.diagnostic);
    if constexpr (!std::is_void_v<T>) return std::move(result.value);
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

void checkHistory(const roadmap::IProjectQuery &query, int count, bool replayed) {
    const auto events = checked(query.history({"1"}));
    require(events.size() == count + (replayed ? 3 : 0), "history length");
    for (int i = 0; i < count; ++i) {
        const auto &event = events[i];
        require(event.type == roadmap::HistoryType::FollowUpRecorded &&
                event.recordedOn == roadmap::Date{2026, 1, 1} &&
                event.text == "Progress " + std::to_string(i), "history text/date");
    }
    if (replayed) {
        require(events[count].type == roadmap::HistoryType::StatusChanged &&
                events[count + 1].replay == roadmap::Replay::Undo &&
                events[count + 2].replay == roadmap::Replay::Redo, "history replay");
    }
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

    const auto app = roadmap::makeApplication();
    roadmap::Session session;
    measure("load", [&] { session = checked(app->openProject(input.toStdString())); });
    recordMemory(report, "loaded_mib");
    measure("save", [&] { checked(session->saveAs(output.toStdString())); });
    report.insert("bytes", double(QFile(output).size()));

    const auto &query = session->query();
    const auto &analysis = session->analysis();
    const roadmap::PlanId plan{"plan"};
    const auto scope = roadmap::Scope::plan(plan);
    const roadmap::TaskId first{"1"}, second{"2"}, last{std::to_string(sample.tasks)};
    std::vector<roadmap::TaskId> queries;
    for (int i = 0; i < 1000; ++i) queries.push_back({std::to_string(1 + (i * 7937) % sample.tasks)});
    int hits = 0;
    measure("lookup", [&] {
        for (const auto &id : queries) {
            const auto task = checked(query.task(id));
            if (task.id == id && !task.title.empty()) ++hits;
        }
    });
    require(hits == 1000, "lookup");
    int todo = 0;
    measure("list", [&] {
        for (const auto &task : checked(query.list(scope)))
            if (!task.title.empty() && task.analysis.status == roadmap::Status::Todo) ++todo;
    });
    require(todo == sample.tasks, "task count/status");

    const int total = sample.chain ? 1 : sample.tasks;
    roadmap::Metrics before;
    measure("metrics", [&] { before = checked(analysis.metrics(scope)); });
    require(!before.completeDone && before.completeTotal == total, "initial progress");
    size_t follows = 0;
    measure("follow", [&] { follows = checked(analysis.recentFollowUps(plan)).size(); });
    require(follows == sample.tasks, "follow-ups");
    if (sample.dependencies) {
        size_t edges = 0;
        for (const auto &id : checked(query.taskIds(scope))) edges += checked(query.relations(id)).predecessors.size();
        require(edges == sample.dependencies, "edge count");
        measure("validate", [&] { checked(session->dependencies().checkDependency({first, last})); });
        require(checked(query.task(second)).analysis.blockers == std::vector<roadmap::TaskId>{first}, "blocker");
    }
    if (sample.chain) {
        std::string path;
        measure("path", [&] { path = checked(query.path(last)); });
        require(QString::fromStdString(path).count(" / ") == 2500, "task depth");
        size_t branch = 0;
        measure("branch", [&] { branch = checked(query.taskIds(roadmap::Scope::branch({"1251"}))).size(); });
        require(branch == 1250, "branch size");
    }
    if (sample.history) {
        const auto stamp = std::chrono::system_clock::from_time_t(1767243600);  // 2026-01-01 05:00 UTC
        int count = 0;
        measure("history", [&] {
            for (const auto &event : checked(query.history(first)))
                if (event.type == roadmap::HistoryType::FollowUpRecorded && event.at == stamp && !event.text.empty()) ++count;
        });
        require(count == 100000, "history count");
    }

    const auto id = sample.chain ? last : first;
    measure("complete", [&] { checked(session->tasks().setStatus(id, roadmap::Status::Done)); });
    const auto after = checked(analysis.metrics(scope));
    require(after.completeDone == 1 && after.completeTotal == total, "updated progress");
    report.insert("done", after.completeDone);
    require(checked(query.task(first)).analysis.status == roadmap::Status::Done, "propagation to root");
    if (sample.dependencies) require(checked(query.task(second)).analysis.blockers.empty(), "blocker cleared");

    auto &undo = session->undoService();
    WorkbenchPresenter presenter(std::move(session));
    TaskListPanel list(&presenter);
    list.sync();
    measure("refresh", [&] { list.sync(); });
    const auto *table = list.findChild<QTableWidget *>();
    require(table && table->rowCount() == sample.tasks, "list rows");
    report.insert("list_rows", table->rowCount());
    recordMemory(report, "refreshed_mib");

    // Verify persisted data and long-history replay outside the timing and working-set samples.
    const auto reopened = checked(app->openProject(output.toStdString()));
    require(checked(reopened->query().taskIds(scope)).size() == sample.tasks, "saved task count");
    if (sample.history) {
        checkHistory(reopened->query(), sample.history, false);
        checked(undo.undo());
        require(checked(query.task(first)).analysis.status == roadmap::Status::Todo, "undo completion");
        checked(undo.redo());
        require(checked(query.task(first)).analysis.status == roadmap::Status::Done, "redo completion");
        checkHistory(query, sample.history, true);
    }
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
