#include "mainwindow.hpp"
#include "project.hpp"

#include <QApplication>
#include <QTimer>
#include <cstdio>

int main(int argc, char *argv[]) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication app(argc, argv);
    QFont font = appFont(12);
    app.setFont(font);
    app.setApplicationName(QStringLiteral("项目路线图工作台"));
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
    if (check) {
        Project project;
        const auto release = project.metrics(QStringLiteral("release"));
        const auto platform = project.metrics(QStringLiteral("platform"));
        const auto all = project.metrics(QStringLiteral("all"));
        const auto follows = project.followUps(QStringLiteral("platform"));
        std::fprintf(stdout, "release %d/%d late %d/%d\n", release.completeDone, release.completeTotal, release.lateDone, release.lateTotal);
        std::fprintf(stdout, "platform %d/%d late %d/%d\n", platform.completeDone, platform.completeTotal, platform.lateDone, platform.lateTotal);
        std::fprintf(stdout, "project %d/%d late %d/%d\n", all.completeDone, all.completeTotal, all.lateDone, all.lateTotal);
        std::fprintf(stdout, "focus %s\n", project.focusMilestone(QStringLiteral("release")).toUtf8().constData());
        std::fprintf(stdout, "platform-follow %d %s\n", int(follows.size()),
                     follows.isEmpty() ? "" : follows.first().reasons.join(QStringLiteral(",")).toUtf8().constData());
        const auto canvas = project.canvasIds(QStringLiteral("release"));
        std::fprintf(stdout, "release-canvas %d\n", int(canvas.size()));
        return 0;
    }

    MainWindow window;
    if (!scope.isEmpty()) window.openScope(scope);
    if (page != 0) window.setPage(page);
    window.show();
    if (!grabPath.isEmpty()) {
        QTimer::singleShot(700, &window, [&window, grabPath] {
            const bool saved = window.grab().save(grabPath);
            std::fprintf(stdout, "grab %s %s\n", saved ? "ok" : "fail", grabPath.toUtf8().constData());
            QApplication::quit();
        });
    }
    return app.exec();
}
