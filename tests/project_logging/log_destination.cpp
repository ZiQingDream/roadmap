#include "logging.hpp"
#include <roadmap/application.hpp>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

// Configuring the actual file logger belongs to infrastructure. All document
// operations still run through the same interface as an external consumer.
class LogDestinationTest : public QObject {
    Q_OBJECT
private slots:
    void canvasSaveAndOpenProtectTheDestinationFromTheLog() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto active = directory.filePath("canvas.json");
        const auto alias = directory.filePath("./canvas.json").toStdString();
        LogSettings settings;
        settings.filePath = active;
        LoggingSession logging;
        logging.configure(settings);

        auto app = roadmap::makeApplication();
        auto session = app->createProject();
        QVERIFY(session && session.value->saveAs(alias));
        QFile file(active);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto original = file.readAll();
        file.close();
        const auto root = QJsonDocument::fromJson(original).object();
        QCOMPARE(root.value("version").toInt(), 2);
        QCOMPARE(root.value("format").toString(), QStringLiteral("roadmap-canvas"));

        logging.configure(settings);
        auto reopened = app->openProject(alias);
        QVERIFY(reopened && reopened.value->query().project().plans.empty());
        QVERIFY(reopened.value->query().project().title == session.value->query().project().title);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
    }
};

QTEST_GUILESS_MAIN(LogDestinationTest)

#include "log_destination.moc"
