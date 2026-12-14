#include "appconfig.hpp"
#include "historytext.hpp"
#include "logging.hpp"
#include "mainwindow.hpp"
#include "presenter.hpp"

#include <QApplication>
#include <QDebug>
#include <QImageWriter>
#include <QLoggingCategory>
#include <QPixmap>
#include <QTimer>
#include <cstdio>

Q_LOGGING_CATEGORY(appLog, "roadmap.app")

int main(int argc, char *argv[]) {
    if (argc == 2 && qstrcmp(argv[1], "--version") == 0) {
        std::puts(ROADMAP_VERSION);
        return 0;
    }
    LoggingSession logging;
    ConfigError error;
    const auto config = loadConfig(argc, argv, error);
    if (!config) {
        const auto location = error.path.isEmpty() ? QString() : QStringLiteral(" path=%1").arg(error.path);
        qCCritical(appLog).noquote().nospace() << "operation=config.load result=failed" << location << ' ' << error.detail;
        return 1;
    }
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication app(argc, argv);
    QFont font = appFont(12);
    app.setFont(font);
    app.setApplicationName(QStringLiteral("项目路线图工作台"));
    app.setApplicationVersion(QStringLiteral(ROADMAP_VERSION));
    app.setStyle(QStringLiteral("Fusion"));

    QString grabPath;
    QString scope;
    int page = 0;
    bool check = false;
    for (int index = 1; index < argc; ++index) {
        const QString arg = QString::fromLocal8Bit(argv[index]);
        if (arg == QLatin1String("--grab") && index + 1 < argc) grabPath = QString::fromLocal8Bit(argv[++index]);
        else if (arg == QLatin1String("--scope") && index + 1 < argc) scope = QString::fromLocal8Bit(argv[++index]);
        else if (arg == QLatin1String("--page") && index + 1 < argc) page = QString::fromLocal8Bit(argv[++index]).toInt();
        else if (arg == QLatin1String("--check")) check = true;
    }
    const auto preferences = PreferenceStore::defaultPath();
    logging.configure(config->logging, {config->path, check ? QString() : grabPath, preferences, preferences + ".lock"});
    qCDebug(appLog, "operation=config.load result=success source=%s", config->source);
    qCInfo(appLog, "operation=app.start result=success");
    if (check) {
        WorkbenchPresenter project(WorkbenchPresenter::InitialContent::Sample);
        const auto release = project.metrics(QStringLiteral("release"));
        const auto platform = project.metrics(QStringLiteral("platform"));
        const auto all = project.metrics(QStringLiteral("all"));
        const auto follows = displayFollowUps(project.followUps(QStringLiteral("platform")));
        std::fprintf(stdout, "release %d/%d late %d/%d\n", release.completeDone, release.completeTotal, release.lateDone, release.lateTotal);
        std::fprintf(stdout, "platform %d/%d late %d/%d\n", platform.completeDone, platform.completeTotal, platform.lateDone, platform.lateTotal);
        std::fprintf(stdout, "project %d/%d late %d/%d\n", all.completeDone, all.completeTotal, all.lateDone, all.lateTotal);
        std::fprintf(stdout, "focus %s\n", project.focusMilestone(QStringLiteral("release")).toUtf8().constData());
        std::fprintf(stdout, "platform-follow %d %s\n", int(follows.size()),
                     follows.isEmpty() ? "" : follows.first().reasons.join(QStringLiteral(",")).toUtf8().constData());
        const auto canvas = project.canvasIds(QStringLiteral("release"));
        std::fprintf(stdout, "release-canvas %d\n", int(canvas.size()));
        const auto preparation = project.analysisOf(QStringLiteral("T-PACK"));
        std::fprintf(stdout, "release-subtasks %d complete %d/%d\n",
                     int(project.canvasIds(QStringLiteral("T-PACK")).size()), preparation.done, preparation.total);
        qCInfo(appLog, "operation=app.check result=success");
        qCInfo(appLog, "operation=app.exit result=success code=0");
        return 0;
    }

    MainWindow window(scope.isEmpty() ? WorkbenchPresenter::InitialContent::Empty : WorkbenchPresenter::InitialContent::Sample,
                      nullptr, grabPath.isEmpty() ? preferences : QString());
    if (!scope.isEmpty()) window.openScope(scope);
    if (page != 0) window.setPage(page);
    window.show();
    if (!grabPath.isEmpty()) {
        QTimer::singleShot(700, &window, [&window, grabPath] {
            const auto screenshot = window.grab();
            QImageWriter writer(grabPath);
            const bool saved = !screenshot.isNull() && writer.write(screenshot.toImage());
            std::fprintf(stdout, "grab %s %s\n", saved ? "ok" : "fail", grabPath.toUtf8().constData());
            if (saved) qCInfo(appLog, "operation=app.grab result=success");
            else if (screenshot.isNull()) qCCritical(appLog, "operation=app.grab result=failed stage=render reason=null_image");
            else qCCritical(appLog, "operation=app.grab result=failed stage=%s reason=image_writer_error_%d",
                            writer.error() == QImageWriter::DeviceError ? "write" : "encode", int(writer.error()));
            QApplication::quit();
        });
    }
    const int code = app.exec();
    if (code == 0) qCInfo(appLog, "operation=app.exit result=success code=0");
    else qCCritical(appLog, "operation=app.exit result=failed code=%d", code);
    return code;
}
