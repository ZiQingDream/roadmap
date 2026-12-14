#include "graphview.hpp"

#include <QHelpEvent>
#include <QMenu>
#include <QToolTip>
#include <QtTest>

namespace {
struct Canvas {
    WorkbenchPresenter project;
    QString error;
    const QString plan = project.createPlan("Release", &error);
    const QString first = project.createNode("Build", "task", plan, {}, {0, 0}, &error);
    const QString second = project.createNode("Ship", "task", plan, {}, {300, 0}, &error);
    GraphView view{&project};
    QSignalSpy selected{&view, &GraphView::nodeSelected};
    QSignalSpy edit{&view, &GraphView::nodeEditRequested};
    QSignalSpy enter{&view, &GraphView::enterRequested};

    Canvas() {
        project.setSelectedId({});
        QObject::connect(&project, &WorkbenchPresenter::changed, &view, &GraphView::sync);
        QObject::connect(&project, &WorkbenchPresenter::selectionChanged, &view, &GraphView::setSelected);
        QObject::connect(&view, &GraphView::nodeSelected, &project, &WorkbenchPresenter::setSelectedId);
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
    void scaledCardInteractions() {
        Canvas c;
        const auto before = c.project.position(c.first);
        const auto center = c.view.cameraCenter();
        const auto original = c.view.renderCanvas();
        applyFonts({}, 125);
        c.view.setTheme(Theme::darkTheme());
        QCOMPARE(c.project.position(c.first), before);
        QCOMPARE(c.view.cameraCenter(), center);
        const auto normal = c.view.renderCanvas();
        QCOMPARE(original.size(), normal.size());
        QVERIFY(original != normal);
        c.view.zoomBy(.3);
        QCOMPARE(c.view.renderCanvas(), normal);
        c.view.resetZoom();
        QTest::mouseClick(c.view.viewport(), Qt::LeftButton, Qt::NoModifier, c.view.mapFromScene(157, 17));
        QCOMPARE(c.enter.count(), 1);
        dragAndConnectDoNotEditOrEnter();
        applyFonts({}, 100);
    }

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
        qRegisterMetaType<MoveTarget>();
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
        QCOMPARE(move.first()[1].value<MoveTarget>(), MoveTarget::Choose);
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
        QCOMPARE(c.project.position(c.first), QPointF(0, 80));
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

    void canvasesRememberTheirOwnCameraAndChildren_data() {
        QTest::addColumn<QSize>("size");
        QTest::newRow("even viewport") << QSize(800, 500);
        QTest::newRow("odd viewport") << QSize(801, 501);
    }

    void canvasesRememberTheirOwnCameraAndChildren() {
        QFETCH(QSize, size);
        Canvas c;
        c.view.resize(size);
        const QString child = c.project.createNode("Unit", "task", c.plan, c.first, {42, 30}, &c.error);
        QVERIFY2(!child.isEmpty(), qPrintable(c.error));
        c.project.setSelectedId(c.second);
        c.view.restoreCamera(QTransform::fromScale(1.2, 1.2), QPointF(321, 220));
        const auto planCenter = c.view.cameraCenter();
        QCOMPARE(c.view.nodeCount(), 2);
        c.project.setCanvas(c.first);
        QCOMPARE(c.view.nodeCount(), 1);
        QCOMPARE(c.project.selectedId(), child);
        c.view.restoreCamera(QTransform::fromScale(.75, .75), QPointF(110, 97));
        const auto childCenter = c.view.cameraCenter();
        c.project.setCanvas(child);
        QCOMPARE(c.view.nodeCount(), 0);
        QCOMPARE(c.view.selectionCount(), 0);
        c.project.setCanvas(c.plan);
        QCOMPARE(c.view.nodeCount(), 2);
        QCOMPARE(c.view.transform().m11(), 1.2);
        QVERIFY(QLineF(c.view.cameraCenter(), planCenter).length() < 1.5);
        QCOMPARE(c.project.selectedId(), c.second);
        c.project.setCanvas(c.first);
        QCOMPARE(c.view.transform().m11(), .75);
        QVERIFY(QLineF(c.view.cameraCenter(), childCenter).length() < 2);
        QCOMPARE(c.view.cameras().size(), 3);
        for (int i = 0; i < 10; ++i) {
            c.project.setCanvas(c.plan);
            c.project.setCanvas(c.first);
        }
        QCOMPARE(c.view.cameraCenter(), childCenter);
    }

    void newPositionUsesDestinationCanvasEvenBeforeEnteringIt() {
        Canvas c;
        const auto initial = c.view.newNodePosition(c.first);
        const auto child = c.project.createNode("Unit", "task", c.plan, c.first, initial, &c.error);
        QVERIFY2(!child.isEmpty(), qPrintable(c.error));
        const auto next = c.view.newNodePosition(c.first);
        const QRectF occupied(initial, QSizeF(174, 105));
        QVERIFY(!occupied.intersects(QRectF(next, QSizeF(188, 112))));
        QCOMPARE(c.project.position(child), initial);
        QCOMPARE(c.project.canvas(), c.plan);
        c.project.setCanvas(c.first);
        QVERIFY(!occupied.intersects(QRectF(c.view.newNodePosition(), QSizeF(188, 112))));
    }

    void onlyLocalEdgesAreDrawnAndCardsExplainCrossCanvasLinks() {
        Canvas c;
        const auto child = c.project.createNode("Unit", "task", c.plan, c.first, {}, &c.error);
        QVERIFY2(c.project.addEdge(child, c.second, &c.error), qPrintable(c.error));
        QVERIFY2(c.project.addEdge(c.first, c.second, &c.error), qPrintable(c.error));
        WorkbenchPresenter::Edit edit;
        edit.title = "Build";
        edit.milestone = true;
        QVERIFY2(c.project.editNode(c.first, edit, &c.error), qPrintable(c.error));
        QCOMPARE(c.view.nodeCount(), 2);
        QCOMPARE(c.view.edgeCount(), 1);
        const auto tooltip = [&](const QPointF &point) {
            const auto pos = c.view.mapFromScene(point);
            QHelpEvent event(QEvent::ToolTip, pos, c.view.viewport()->mapToGlobal(pos));
            QApplication::sendEvent(c.view.viewport(), &event);
            return QToolTip::text();
        };
        const QString parent = tooltip({80, 45});
        QVERIFY(parent.contains(QStringLiteral("里程碑")));
        QVERIFY(parent.contains(QStringLiteral("直接子任务 1")));
        QVERIFY(parent.contains(QStringLiteral("叶子进度 0/1")));
        QVERIFY(tooltip({380, 45}).contains(QStringLiteral("跨画布前置 1")));
        c.project.setCanvas(c.first);
        QCOMPARE(c.view.nodeCount(), 1);
        QCOMPARE(c.view.edgeCount(), 0);
        QVERIFY(tooltip({80, 45}).contains(QStringLiteral("跨画布后续 1")));
        QToolTip::hideText();
    }
};

QTEST_MAIN(GraphGestures)
#include "graph_gestures.moc"
