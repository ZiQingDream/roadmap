#include "graphview.hpp"

#include <QMenu>
#include <QtTest>

namespace {
struct Canvas {
    Project project;
    QString error;
    const QString plan = project.createPlan("Release", &error);
    const QString first = project.createNode("Build", "task", plan, {}, plan, {0, 0}, &error);
    const QString second = project.createNode("Ship", "task", plan, {}, plan, {300, 0}, &error);
    GraphView view{&project};
    QSignalSpy selected{&view, &GraphView::nodeSelected};
    QSignalSpy edit{&view, &GraphView::nodeEditRequested};
    QSignalSpy enter{&view, &GraphView::enterRequested};

    Canvas() {
        project.setSelectedId({});
        QObject::connect(&project, &Project::changed, &view, &GraphView::sync);
        QObject::connect(&project, &Project::selectionChanged, &view, &GraphView::setSelected);
        QObject::connect(&view, &GraphView::nodeSelected, &project, &Project::setSelectedId);
        view.resize(800, 500);
        view.show();
        view.sync();
        view.showReady();
    }
};
}

class GraphGestures : public QObject {
    Q_OBJECT

private slots:
    void doubleClickNeverOpensProperties() {
        Canvas c;
        QVERIFY2(!c.first.isEmpty(), qPrintable(c.error));
        const auto body = c.view.mapFromScene(QPointF(80, 45));
        QTest::mouseClick(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, body);
        QTest::mouseDClick(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, body);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        QCOMPARE(c.selected.count(), 0);
        QCOMPARE(c.edit.count(), 0);
        QCOMPARE(c.enter.count(), 1);
        QCOMPARE(c.enter.first().first().toString(), c.first);
    }

    void clickOpensPropertiesButMultiSelectionDoesNot() {
        Canvas c;
        const auto center = c.view.cameraCenter();
        QTest::mouseClick(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, c.view.mapFromScene(80, 45));
        QCOMPARE(c.selected.count(), 0);
        QTRY_COMPARE(c.selected.count(), 1);
        QCOMPARE(c.project.selectedId(), c.first);
        QCOMPARE(c.view.cameraCenter(), center);
        QTest::keyClick(&c.view, Qt::Key_F2);
        QCOMPARE(c.edit.count(), 1);
        QCOMPARE(c.edit.first().first().toString(), c.first);
        QTest::mouseClick(c.view.viewport(), Qt::LeftButton, Qt::ControlModifier, c.view.mapFromScene(380, 45));
        QCOMPARE(c.view.selectionCount(), 2);
        QCOMPARE(c.selected.count(), 1);
        QTest::mouseClick(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
        QCOMPARE(c.view.selectionCount(), 0);
        QCOMPARE(c.selected.count(), 2);
        QVERIFY(c.project.selectedId().isEmpty());
    }

    void cancelledSelectionKeepsFocusAndCamera() {
        Canvas c;
        c.project.setSelectedId(c.first);
        const auto center = c.view.cameraCenter();
        c.view.allowChange = [] { return false; };
        QTest::mouseClick(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, c.view.mapFromScene(380, 45));
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        QTest::keyClick(&c.view, Qt::Key_Right);
        QTest::mouseClick(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
        QCOMPARE(c.view.selectionCount(), 1);
        QCOMPARE(c.project.selectedId(), c.first);
        QCOMPARE(c.selected.count(), 0);
        QCOMPARE(c.view.cameraCenter(), center);
        QTest::keyClick(&c.view, Qt::Key_F2);
        QCOMPARE(c.edit.count(), 1);
        QCOMPARE(c.edit.first().first().toString(), c.first);
    }

    void chevronEntersLeafWithoutEditing() {
        Canvas c;
        QTest::mouseClick(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, c.view.mapFromScene(157, 17));
        QCOMPARE(c.enter.count(), 1);
        QCOMPARE(c.enter.first().first().toString(), c.first);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        QCOMPARE(c.selected.count(), 0);
        QCOMPARE(c.edit.count(), 0);
    }

    void taskMenuTargetsBranchWithoutEditing() {
        Canvas c;
        QSignalSpy move(&c.view, &GraphView::moveRequested);
        QTest::mouseClick(c.view.viewport(), Qt::RightButton, Qt::NoModifier, c.view.mapFromScene(80, 45));
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(menu);
        QHash<QString, QAction *> actions;
        for (auto *action : menu->actions()) actions.insert(action->text(), action);
        QVERIFY(actions.contains(QStringLiteral("标记为里程碑")));
        QVERIFY(actions.contains(QStringLiteral("新建子任务…")));
        QVERIFY(actions.contains(QStringLiteral("移动到计划顶层")));
        QVERIFY(!actions.value(QStringLiteral("移动到计划顶层"))->isEnabled());
        QVERIFY(actions.contains(QStringLiteral("提升到上一级")));
        QVERIFY(!actions.value(QStringLiteral("提升到上一级"))->isEnabled());
        auto *choose = actions.value(QStringLiteral("移动到…"));
        QVERIFY(choose);
        QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(choose).center());
        QTRY_COMPARE(move.count(), 1);
        QCOMPARE(move.first()[0].toString(), c.first);
        QCOMPARE(move.first()[1].toString(), QStringLiteral("choose"));
        QCOMPARE(c.selected.count(), 0);
    }

    void dragAndConnectDoNotEditOrEnter() {
        Canvas c;
        c.project.setSelectedId(c.second);
        QSignalSpy connectTasks(&c.view, &GraphView::dependencyAddRequested);
        const auto drag = [&](QPointF from, QPointF to) {
            QTest::mousePress(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, c.view.mapFromScene(from));
            QTest::mouseRelease(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, c.view.mapFromScene(to));
        };
        drag({80, 45}, {80, 125});
        QCOMPARE(c.project.position(c.plan, c.first), QPointF(0, 80));
        drag({174, 132}, {300, 52});
        QCOMPARE(connectTasks.count(), 1);
        QCOMPARE(connectTasks.first()[0].toString(), c.first);
        QCOMPARE(connectTasks.first()[1].toString(), c.second);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        QCOMPARE(c.project.selectedId(), c.second);
        QCOMPARE(c.selected.count(), 0);
        QCOMPARE(c.edit.count(), 0);
        QCOMPARE(c.enter.count(), 0);
    }
};

QTEST_MAIN(GraphGestures)
#include "graph_gestures.moc"
