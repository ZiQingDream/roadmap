#include "graphview.hpp"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include "graphview.hpp"
#include "mainwindow.hpp"
#include "dialogs.hpp"
#include "panels.hpp"
#include "theme.hpp"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDateEdit>
#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QTreeWidget>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsView>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QWheelEvent>
#include <QtTest>

#include <memory>

namespace {

QPushButton *button(QWidget &scope, const QString &name) {
    for (auto *candidate : scope.findChildren<QPushButton *>()) {
        if (!candidate->isVisible()) continue;
        const auto label = candidate->accessibleName();
        if (candidate->text() == name || label == name || label.startsWith(name + QStringLiteral("，")))
            return candidate;
    }
    return nullptr;
}

QPushButton *visiblePlan(MainWindow &window, const QString &name) {
    auto *plan = button(window, name);
    if (!plan || plan->objectName() != QStringLiteral("planButton")) return nullptr;
    const QPoint center = plan->rect().center();
    return window.childAt(plan->mapTo(&window, center)) == plan ? plan : nullptr;
}

void triggerCommand(MainWindow &window, const QKeySequence &shortcut) {
    for (auto *action : window.actions()) {
        if (!action->shortcuts().contains(shortcut)) continue;
        QVERIFY2(action->isEnabled(), qPrintable(action->text()));
        action->trigger();
        return;
    }
    QFAIL(qPrintable(shortcut.toString()));
}

void click(QWidget &scope, const QString &name) {
    auto *target = button(scope, name);
    QVERIFY2(target && target->isEnabled(), qPrintable(name));
    QTest::mouseClick(target, Qt::LeftButton);
}

void clickMenuAction(QMenu &menu, const QString &name) {
    for (auto *action : menu.actions()) {
        if (action->text() != name) continue;
        QTest::mouseClick(&menu, Qt::LeftButton, Qt::NoModifier, menu.actionGeometry(action).center());
        return;
    }
    menu.close();
    QFAIL(qPrintable(name));
}

void clickFileAction(MainWindow &window, const QString &name) {
    auto *bar = window.menuBar();
    QVERIFY(bar->isVisible());
    for (auto *action : bar->actions()) {
        if (action->text() != QStringLiteral("文件")) continue;
        auto *menu = action->menu();
        QVERIFY(menu);
        QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, bar->actionGeometry(action).center());
        QVERIFY(menu->isVisible());
        clickMenuAction(*menu, name);
        return;
    }
    QFAIL("File menu is missing");
}

template <class Dialog = QDialog, class Open, class Interact>
void withDialog(const QString &title, Open open, Interact interact) {
    bool handled = false;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &timeout, [] {
        if (auto *active = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            const QString title = active->windowTitle();
            active->reject();
            QFAIL(qPrintable(QStringLiteral("Unexpected modal dialog: %1").arg(title)));
        }
    });
    timeout.start(6000);
    QTimer driver;
    QObject::connect(&driver, &QTimer::timeout, &driver, [&] {
        auto *active = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!active) return;
        driver.stop();
        auto *dialog = qobject_cast<Dialog *>(active);
        if (!dialog || active->windowTitle() != title) {
            const auto unexpected = active->windowTitle();
            active->reject();
            QFAIL(qPrintable(QStringLiteral("Expected dialog %1, got %2").arg(title, unexpected)));
        }
        handled = true;
        QPointer<Dialog> guard(dialog);
        interact(*dialog);
        if (guard && guard->isVisible()) {
            guard->reject();
            QFAIL(qPrintable(QStringLiteral("Dialog stayed open: %1").arg(title)));
        }
    });
    // The driver also runs inside the modal dialog's nested event loop.
    driver.start(1);
    open();
    QTRY_VERIFY_WITH_TIMEOUT(handled, 1000);
    QApplication::processEvents();
}

template <class Field>
Field *field(QDialog &dialog, const QString &label) {
    for (auto *caption : dialog.findChildren<QLabel *>()) {
        if (caption->text() == label)
            return qobject_cast<Field *>(caption->buddy());
    }
    return nullptr;
}

void typeName(QDialog &dialog, const QString &name) {
    auto *input = field<QLineEdit>(dialog, QStringLiteral("名称"));
    QVERIFY(input);
    QTest::keyClick(input, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(input, name);
}

void choose(QComboBox &combo, const QString &option) {
    const int index = combo.findText(option);
    QVERIFY2(index >= 0, qPrintable(option));
    QTest::keyClick(&combo, Qt::Key_Home);
    for (int i = 0; i < index; ++i) QTest::keyClick(&combo, Qt::Key_Down);
    QCOMPARE(combo.currentText(), option);
}

void show(MainWindow &window) {
    window.show();
    window.activateWindow();
    QTRY_VERIFY(window.isActiveWindow());
    QApplication::processEvents();
}

void createFromToolbar(MainWindow &window, const QString &kind, const QString &name, bool child = false) {
    auto *create = button(window, QStringLiteral("新建"));
    QVERIFY(create && create->menu());
    auto *menu = create->menu();
    withDialog(child ? QStringLiteral("新建子任务") : QStringLiteral("新建任务"), [&] {
        QTimer::singleShot(0, menu, [menu, kind] { clickMenuAction(*menu, kind + QStringLiteral("…")); });
        QTest::mouseClick(create, Qt::LeftButton);
    }, [&](QDialog &dialog) {
        auto *planField = field<QComboBox>(dialog, QStringLiteral("所属计划"));
        QVERIFY(planField);
        QVERIFY(!planField->isEnabled());
        const auto *marked = dialog.findChild<QCheckBox *>();
        QVERIFY(marked);
        QCOMPARE(marked->isChecked(), kind == QStringLiteral("里程碑"));
        typeName(dialog, name);
        click(dialog, QStringLiteral("创建"));
    });
}

int rowFor(const QAbstractItemView &table, const QString &titleOrPath) {
    for (int row = 0; row < table.model()->rowCount(); ++row) {
        const auto index = table.model()->index(row, 0);
        if (index.data(Qt::ToolTipRole).toString() == titleOrPath || index.data().toString() == titleOrPath)
            return row;
    }
    return -1;
}

void selectRow(QAbstractItemView &table, const QString &name) {
    const int row = rowFor(table, name);
    QVERIFY2(row >= 0, qPrintable(name));
    const auto index = table.model()->index(row, 0);
    table.scrollTo(index);
    QTest::mouseClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, table.visualRect(index).center());
    QCOMPARE(table.currentIndex().row(), row);
}

QString cellFor(const QAbstractItemView &table, const QString &name, int column) {
    const int row = rowFor(table, name);
    return table.model()->index(row, column).data().toString();
}

template <class T>
T *propertyField(QWidget &window, const QString &name) {
    auto *detail = window.findChild<DetailPanel *>();
    for (auto *field : detail->findChildren<T *>())
        if (field->accessibleName() == name) return field;
    return nullptr;
}

void editSelectedTask(MainWindow &window, const char *name, const char *owner) {
    auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
    auto *ownerField = propertyField<QLineEdit>(window, QStringLiteral("跟进人"));
    QVERIFY(title && title->isVisible() && ownerField && ownerField->isVisible());
    title->setText(QString::fromLatin1(name));
    ownerField->setText(QString::fromLatin1(owner));
    click(window, QStringLiteral("保存修改"));
}

void selectTask(QTreeWidget *tree, const QString &title) {
    const auto found = tree->findItems(title, Qt::MatchExactly | Qt::MatchRecursive);
    QCOMPARE(found.size(), 1);
    tree->scrollToItem(found.first());
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualItemRect(found.first()).center());
    QCOMPARE(tree->currentItem(), found.first());
}

QMenu *taskMenu(QAbstractItemView &table, const QString &name) {
    const auto index = table.model()->index(rowFor(table, name), 0);
    if (!index.isValid()) return nullptr;
    table.scrollTo(index);
    QTest::mouseClick(table.viewport(), Qt::RightButton, Qt::NoModifier, table.visualRect(index).center());
    return qobject_cast<QMenu *>(QApplication::activePopupWidget());
}

void addDependency(MainWindow &window, const QString &from, const QString &to, bool expectCycle = false) {
    withDialog(QStringLiteral("新增依赖"), [&] { click(window, QStringLiteral("新增依赖")); }, [&](QDialog &dialog) {
        const auto endpoints = dialog.findChildren<QTreeWidget *>();
        QCOMPARE(endpoints.size(), 2);
        selectTask(endpoints[0], from);
        selectTask(endpoints[1], to);
        click(dialog, QStringLiteral("添加依赖"));
        if (expectCycle) {
            auto *error = dialog.findChild<QLabel *>(QStringLiteral("formError"));
            QVERIFY(error && error->isVisible());
            QVERIFY2(error->text().contains(QStringLiteral("循环")), qPrintable(error->text()));
            click(dialog, QStringLiteral("取消"));
        }
    });
}

void choosePath(QFileDialog &dialog, const QString &path) {
    // A previously opened file can still be selected when the dialog driver runs.
    for (auto *view : dialog.findChildren<QAbstractItemView *>()) {
        if (view->objectName() == "listView" || view->objectName() == "treeView") view->clearSelection();
    }
    auto *name = dialog.findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
    QVERIFY(name);
    name->setText(path);
    QCOMPARE(dialog.selectedFiles().value(0), path);
    QTest::keyClick(name, Qt::Key_Return);
}

void canvasFileDialog(MainWindow &window, bool save, const QString &path) {
    withDialog<QFileDialog>(save ? QStringLiteral("保存画布") : QStringLiteral("打开画布"), [&] {
        clickFileAction(window, save ? QStringLiteral("保存画布") : QStringLiteral("打开画布…"));
    }, [&](QFileDialog &dialog) {
        choosePath(dialog, path);
    });
}

bool updateStatus(WorkbenchPresenter &project, const QString &id, const QString &status) {
    const auto *n = project.node(id);
    if (!n) return false;
    return project.editNode(id, {n->title, n->owner, n->notes, n->originalDue, n->startDate, n->endDate,
                                 n->followUp, n->milestone, status}, nullptr);
}

struct SavedWorkspace {
    std::unique_ptr<WorkbenchPresenter> project;
    WorkbenchPresenter::Cameras cameras;
    WorkbenchPresenter::ListFolds listFolds;
};

SavedWorkspace openSaved(const QString &path, QString *error) {
    auto file = WorkbenchPresenter::open(path, error);
    if (!file) return {};
    auto p = std::make_unique<WorkbenchPresenter>(std::move(file));
    auto cameras = p->cameras();
    auto folds = p->listFolds();
    return {std::move(p), std::move(cameras), std::move(folds)};
}

void writeEmptyCanvasFixture(const QString &path) {
    QString error;
    WorkbenchPresenter empty;
    QVERIFY2(empty.save(path, true, {}, {}, &error), qPrintable(error));
}

}  // namespace

class WorkbenchE2E : public QObject {
    Q_OBJECT

private:
#include "inspector_slots.inc"
#include "list_slots.inc"
#include "list_file_slots.inc"

private slots:
    Q_SLOT void nonGraphicalEditorPreservesWorkbenchContext() {
        QTemporaryDir dir;
        const auto file = dir.filePath("shared.json");
        WorkbenchPresenter sample(WorkbenchPresenter::InitialContent::Sample);
        QPointF savedCenter;
        {
            MainWindow window(WorkbenchPresenter::InitialContent::Sample);
            show(window);
            auto *graph = window.findChild<GraphView *>();
            const QPointF offset(60, 40);
            const auto parent = graph->mapFromScene(sample.position("T-PACK") + offset);
            QTest::mouseDClick(graph->viewport(), Qt::LeftButton, Qt::NoModifier, parent);
            QTRY_COMPARE(graph->nodeCount(), 3);
            const auto child = graph->mapFromScene(sample.position("T-CHECK") + offset);
            QTest::mouseClick(graph->viewport(), Qt::LeftButton, Qt::NoModifier, child);
            QTRY_VERIFY(window.findChild<DetailPanel *>()->isVisible());
            graph->restoreCamera(QTransform::fromScale(1.25, 1.25), {240, 188});
            savedCenter = graph->cameraCenter();
            click(window, QStringLiteral("任务清单"));
            auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
            QVERIFY(table);
            clickListArrow(*table, QStringLiteral("发布准备"));
            QCOMPARE(rowFor(*table, QStringLiteral("核对交付清单")), -1);
            canvasFileDialog(window, true, file);
            QVERIFY(window.close());
        }

        {
            auto app = roadmap::makeApplication();
            auto opened = app->openProject(file.toStdString());
            QVERIFY2(opened, opened.error.diagnostic.c_str());
            auto &session = *opened.value;
            const auto platform = roadmap::PlanId{"platform"};
            auto added = session.tasks().createTask({platform, "跨界面验证"});
            QVERIFY(added);
            const auto pos = session.layout().position(added.value);
            QVERIFY(pos);
            for (const auto &id : {"T-SEC", "T-MATERIAL"}) {
                const auto existing = session.layout().position({id});
                QVERIFY(existing);
                QVERIFY(qAbs(pos.value.x - existing.value.x) >= 220 || qAbs(pos.value.y - existing.value.y) >= 145);
            }
            QVERIFY(session.dependencies().addDependency({{"T-SEC"}, added.value}));
            QVERIFY(session.followUps().recordFollowUp({added.value, "确认已到达", {}, true}));
            QVERIFY(session.save());
        }

        MainWindow restored;
        show(restored);
        canvasFileDialog(restored, false, file);
        auto *graph = restored.findChild<GraphView *>();
        QCOMPARE(graph->nodeCount(), 3);
        QCOMPARE(graph->selectionCount(), 1);
        QCOMPARE(graph->transform().m11(), 1.25);
        QVERIFY(QLineF(graph->cameraCenter(), savedCenter).length() < 2);
        QTest::keyClick(graph, Qt::Key_F2);
        auto *title = propertyField<QLineEdit>(restored, QStringLiteral("名称"));
        QVERIFY(title && title->isVisible());
        QCOMPARE(title->text(), QStringLiteral("核对交付清单"));
        click(restored, QStringLiteral("任务清单"));
        auto *list = restored.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        QVERIFY(rowFor(*list, QStringLiteral("发布准备")) >= 0);
        QCOMPARE(rowFor(*list, QStringLiteral("核对交付清单")), -1);
        click(restored, QStringLiteral("平台计划"));
        QVERIFY(rowFor(*list, QStringLiteral("跨界面验证")) >= 0);
        QVERIFY(cellFor(*list, QStringLiteral("跨界面验证"), 2).contains(QStringLiteral("等待")));
        selectRow(*list, QStringLiteral("跨界面验证"));
        auto *tabs = restored.findChild<DetailPanel *>()->findChild<QTabBar *>();
        QVERIFY(tabs);
        QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(2).center());
        QApplication::processEvents();
        bool found = false;
        for (auto *label : restored.findChild<DetailPanel *>()->findChildren<QLabel *>())
            if (label->isVisible() && label->text().contains(QStringLiteral("确认已到达"))) found = true;
        QVERIFY(found);
        QVERIFY(restored.close());
    }

    void savesVersionTwoAndRejectsOtherVersions() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString path = temp.filePath("canvas.json");
        WorkbenchPresenter project(WorkbenchPresenter::InitialContent::Sample);
        QString error;
        QVERIFY2(project.save(path, true, {}, {}, &error), qPrintable(error));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        auto root = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        QCOMPARE(root.value("version").toInt(), 2);
        for (int badVersion : {1, 99}) {
            root["version"] = badVersion;
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QJsonDocument(root).toJson());
            file.close();
            QVERIFY(!openSaved(path, &error).project);
            QVERIFY(error.contains(QStringLiteral("版本")));
        }
    }

    void resetAndRejectInvalidOpenWithoutLosingEdits() {
        MainWindow window;
        show(window);
        auto *graph = window.findChild<GraphView *>();
        const auto reset = [&] { click(window, QStringLiteral("重置示例")); };
        withDialog(QStringLiteral("重置示例"), reset, [](QDialog &dialog) { click(dialog, QStringLiteral("取消")); });
        QVERIFY(button(window, QStringLiteral("新建计划")));
        QTest::ignoreMessage(QtInfoMsg, "operation=project.reset result=success");
        withDialog(QStringLiteral("重置示例"), reset, [](QDialog &dialog) { click(dialog, QStringLiteral("确认重置")); });
        QCOMPARE(graph->nodeCount(), 4);
        QTemporaryDir temp;
        const auto path = temp.filePath("current.json");
        canvasFileDialog(window, true, path);
        QFile bad(temp.filePath("invalid.json"));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("{");
        bad.close();
        QTest::keyClick(graph, Qt::Key_F2);
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title && title->isVisible());
        title->setText("Keep this draft");
        bool rejected = false;
        QTimer notice;
        connect(&notice, &QTimer::timeout, &notice, [&] {
            auto *box = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!box || qobject_cast<QFileDialog *>(box)) return;
            rejected = box->windowTitle() == QStringLiteral("无法打开画布");
            box->reject();
        });
        notice.start(10);
        canvasFileDialog(window, false, bad.fileName());
        notice.stop();
        QVERIFY(rejected);
        QCOMPARE(title->text(), QStringLiteral("Keep this draft"));
        triggerCommand(window, QKeySequence::Save);
        QString error;
        const auto saved = openSaved(path, &error);
        QVERIFY2(saved.project, qPrintable(error));
        QCOMPARE(saved.project->node("M-RELEASE")->title, title->text());
        QVERIFY(bad.open(QIODevice::ReadOnly));
        QCOMPARE(bad.readAll(), QByteArray("{"));
        QVERIFY(window.close());
    }

    void openingAProjectSavedOverTheCandidateLoadsTheNewContents() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        QTemporaryDir temp;
        const auto candidate = temp.filePath("candidate.json");
        writeEmptyCanvasFixture(candidate);
        auto *graph = window.findChild<GraphView *>();
        QTest::keyClick(graph, Qt::Key_F2);
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title && title->isVisible());
        title->setText("New release");

        QStringList prompts;
        QTimer driver;
        connect(&driver, &QTimer::timeout, &driver, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || dialog->windowTitle() == QStringLiteral("打开画布")) return;
            prompts << dialog->windowTitle();
            if (auto *save = qobject_cast<QFileDialog *>(dialog)) {
                save->setOption(QFileDialog::DontConfirmOverwrite);
                choosePath(*save, candidate);
            } else if (button(*dialog, QStringLiteral("保存"))) {
                click(*dialog, QStringLiteral("保存"));
            } else {
                dialog->reject();
            }
        });
        driver.start(10);
        canvasFileDialog(window, false, candidate);
        driver.stop();
        QCOMPARE(prompts, QStringList({QStringLiteral("未保存的属性"), QStringLiteral("保存画布"), QStringLiteral("保存画布")}));
        QCOMPARE(graph->nodeCount(), 4);
        QTest::keyClick(graph, Qt::Key_F2);
        QTRY_VERIFY(title->isVisible());
        QCOMPARE(title->text(), QStringLiteral("New release"));
        QVERIFY(window.close());
    }

    void movingANodeAlonePromptsOnClose() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        auto *graph = window.findChild<GraphView *>();
        WorkbenchPresenter sample(WorkbenchPresenter::InitialContent::Sample);
        auto point = graph->mapFromScene(sample.position("T-PACK") + QPointF(60, 40));
        QTest::mousePress(graph->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QTest::mouseRelease(graph->viewport(), Qt::LeftButton, Qt::NoModifier, point + QPoint(0, 60));
        withDialog(QStringLiteral("保存画布"), [&] { window.close(); }, [](QDialog &dialog) {
            click(dialog, QStringLiteral("取消"));
        });
        QVERIFY(window.isVisible());
        triggerCommand(window, QKeySequence::Undo);
        QVERIFY(window.close());
    }

    void enterAndReturnWithMouse() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        auto *graph = window.findChild<GraphView *>();
        QVERIFY(graph);
        WorkbenchPresenter sample(WorkbenchPresenter::InitialContent::Sample);
        const auto point = graph->mapFromScene(sample.position("T-PACK") + QPointF(60, 40));
        QVERIFY(graph->viewport()->rect().contains(point));
        QTest::mouseDClick(graph->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QTRY_VERIFY(button(window, QStringLiteral("返回上级")));
        QCOMPARE(graph->nodeCount(), 3);
        click(window, QStringLiteral("返回上级"));
        QTRY_VERIFY(!button(window, QStringLiteral("返回上级")));
    }

    void startsWithEmptyCanvas() {
        MainWindow window;
        show(window);
        QCOMPARE(window.windowTitle(), QStringLiteral("未命名项目 — 项目路线图工作台"));
        auto *sidebar = window.findChild<QScrollArea *>(QStringLiteral("planScroll"));
        QVERIFY(sidebar && sidebar->widget()->findChildren<QPushButton *>().isEmpty());
        const auto newPlan = QStringLiteral("新建计划");
        QVERIFY(button(window, newPlan));

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("empty.json"));
        canvasFileDialog(window, true, path);
        QString error;
        const auto saved = openSaved(path, &error);
        QVERIFY2(saved.project, qPrintable(error));
        QVERIFY(saved.project->plans().isEmpty());
        QVERIFY(saved.project->listIds(QStringLiteral("all")).isEmpty());
        QVERIFY(saved.project->scope().isEmpty());
        QVERIFY(saved.project->selectedId().isEmpty());
        QVERIFY(saved.cameras.isEmpty());

        withDialog(newPlan, [&] { click(window, newPlan); }, [](QDialog &dialog) {
            typeName(dialog, "First plan");
            click(dialog, QStringLiteral("创建"));
        });
        QTRY_VERIFY(visiblePlan(window, QStringLiteral("First plan")));
        createFromToolbar(window, QStringLiteral("任务"), "First task");
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<QTableWidget *>();
        QVERIFY(table);
        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(cellFor(*table, QStringLiteral("First task"), 1), QStringLiteral("First plan"));
    }

    void createFromCanvasContextMenu() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        auto *canvas = window.findChild<QGraphicsView *>();
        QVERIFY(canvas && canvas->isVisible());
        QTest::mouseClick(canvas->viewport(), Qt::RightButton, Qt::NoModifier, QPoint(12, 12));
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(menu && menu->isVisible());
        withDialog(QStringLiteral("新建任务"), [&] {
            clickMenuAction(*menu, QStringLiteral("新建任务…"));
        }, [](QDialog &dialog) {
            typeName(dialog, "Context menu task");
            click(dialog, QStringLiteral("创建"));
        });
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<QTableWidget *>();
        QVERIFY(table && table->isVisible());
        QCOMPARE(cellFor(*table, QStringLiteral("Context menu task"), 1), QStringLiteral("发布计划"));
    }

    void createEditUndoAndRedoTask() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        const auto task = QStringLiteral("Release checklist");
        const auto renamed = QStringLiteral("Updated checklist");
        createFromToolbar(window, QStringLiteral("任务"), "Release checklist");
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<QTableWidget *>();
        QVERIFY(table && table->isVisible());
        QCOMPARE(cellFor(*table, task, 1), QStringLiteral("发布计划"));

        triggerCommand(window, QKeySequence(QKeySequence::Undo));
        QCOMPARE(rowFor(*table, task), -1);
        triggerCommand(window, QKeySequence(Qt::CTRL | Qt::Key_Y));
        QVERIFY(rowFor(*table, task) >= 0);

        selectRow(*table, task);
        editSelectedTask(window, "Updated checklist", "QA");
        QCOMPARE(rowFor(*table, task), -1);
        QCOMPARE(cellFor(*table, renamed, 3), QStringLiteral("QA"));

        click(window, QStringLiteral("平台计划"));
        createFromToolbar(window, QStringLiteral("任务"), "Platform checklist");
        click(window, QStringLiteral("任务清单"));
        QCOMPARE(cellFor(*table, QStringLiteral("Platform checklist"), 1), QStringLiteral("平台计划"));
    }

    void inspectAnotherLayerWithoutNavigatingOrLosingMultiSelection() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        auto *graph = window.findChild<GraphView *>();
        WorkbenchPresenter sample(WorkbenchPresenter::InitialContent::Sample);
        const auto card = graph->mapFromScene(sample.position("T-PACK") + QPointF(60, 40));
        QTest::mouseClick(graph->viewport(), Qt::LeftButton, Qt::ControlModifier, card);
        QCOMPARE(graph->selectionCount(), 2);
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<QTableWidget *>();
        selectRow(*table, QStringLiteral("核对交付清单"));
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title && title->isVisible());
        QCOMPARE(title->text(), QStringLiteral("核对交付清单"));
        const auto camera = graph->cameraCenter();
        click(window, QStringLiteral("父任务"));
        QCOMPARE(title->text(), QStringLiteral("发布准备"));
        QVERIFY(table->isVisible());
        QCOMPARE(graph->selectionCount(), 2);
        QCOMPARE(graph->cameraCenter(), camera);
        selectRow(*table, QStringLiteral("核对交付清单"));
        click(window, QStringLiteral("画布"));
        QCOMPARE(graph->nodeCount(), 4);
        QCOMPARE(graph->selectionCount(), 2);
        QVERIFY(!button(window, QStringLiteral("后退")));
        click(window, QStringLiteral("在图中定位"));
        QCOMPARE(graph->nodeCount(), 3);
        click(window, QStringLiteral("后退"));
        QCOMPARE(graph->selectionCount(), 2);
        click(window, QStringLiteral("平台计划"));
        click(window, QStringLiteral("发布计划"));
        QCOMPARE(graph->selectionCount(), 2);
        QTemporaryDir dir;
        const auto path = dir.filePath("selection.json");
        canvasFileDialog(window, true, path);
        QVERIFY(window.close());
        MainWindow reopened;
        show(reopened);
        canvasFileDialog(reopened, false, path);
        QCOMPARE(reopened.findChild<GraphView *>()->selectionCount(), 2);
    }

    void searchDefaultsToTheOriginatingViewAndAllowsAnExplicitDestination() {
        ReleaseTasks tasks;
        tasks.populate();
        QTemporaryDir directory;
        const auto path = directory.filePath("release.json");
        QVERIFY2(tasks.project.save(path, true, {}, {}, &tasks.error), qPrintable(tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        auto *graph = window.findChild<GraphView *>();
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        const auto backend = QStringLiteral("发布计划 / 软件开发 / 后端开发 / 联调");
        enum class Action { FieldReturn, ResultReturn, DoubleClick, List, Canvas };
        const auto search = [&](Action action, QWidget *destination) {
            withDialog(QStringLiteral("搜索任务"), [&] { click(window, QStringLiteral("搜索节点")); }, [&](QDialog &dialog) {
                auto *input = dialog.findChild<QLineEdit *>();
                auto *tree = dialog.findChild<QTreeWidget *>();
                QVERIFY(input && tree);
                input->setText(QStringLiteral("联调"));
                QCOMPARE(tree->topLevelItemCount(), 2);
                selectTask(tree, backend);
                if (action == Action::List) click(dialog, QStringLiteral("在清单中定位"));
                else if (action == Action::Canvas) click(dialog, QStringLiteral("在图中定位"));
                else if (action == Action::DoubleClick) {
                    const auto point = tree->visualItemRect(tree->currentItem()).center();
                    QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, point);
                } else if (action == Action::ResultReturn) QTest::keyClick(tree, Qt::Key_Return);
                else {
                    input->setFocus();
                    QTest::keyClick(input, Qt::Key_Return);
                }
            });
            QVERIFY(destination->isVisible());
            auto *link = button(window, QStringLiteral("父任务"));
            QVERIFY(link);
            QCOMPARE(link->toolTip(), backend);
            if (destination == table) QCOMPARE(table->currentIndex().row(), rowFor(*table, backend));
            else QCOMPARE(graph->nodeCount(), 3);
        };
        click(window, QStringLiteral("任务清单"));
        search(Action::FieldReturn, table);
        search(Action::DoubleClick, table);
        search(Action::ResultReturn, table);
        search(Action::Canvas, graph);
        search(Action::DoubleClick, graph);
        search(Action::ResultReturn, graph);
        search(Action::List, table);
        click(window, QStringLiteral("甘特图"));
        search(Action::FieldReturn, graph);
        click(window, QStringLiteral("甘特图"));
        search(Action::DoubleClick, graph);
        click(window, QStringLiteral("甘特图"));
        search(Action::List, table);
    }

    void locateHiddenTaskExpandsAndScrollsOnlyWithinTheActiveBranch() {
        ReleaseTasks tasks;
        tasks.populate();
        auto &project = tasks.project;
        for (int i = 0; i < 20; ++i)
            project.createNode(QString::number(i), "task", tasks.plan, tasks.frontend, {}, &tasks.error);
        project.setCanvas(tasks.frontend);
        QTemporaryDir directory;
        const auto path = directory.filePath("scroll.json");
        QVERIFY2(project.save(path, true, {}, {}, &tasks.error), qPrintable(tasks.error));
        MainWindow window;
        window.resize(1024, 680);
        show(window);
        canvasFileDialog(window, false, path);
        click(window, QStringLiteral("任务清单"));
        auto *list = window.findChild<TaskListPanel *>();
        auto *table = list->findChild<QAbstractItemView *>();
        auto *scope = list->findChild<QComboBox *>();
        click(*list, QStringLiteral("全部折叠"));
        choose(*scope, QStringLiteral("当前分支"));
        QCOMPARE(table->model()->rowCount(), 1);
        table->horizontalScrollBar()->setValue(table->horizontalScrollBar()->maximum());
        withDialog(QStringLiteral("搜索任务"), [&] { click(window, QStringLiteral("搜索节点")); }, [](QDialog &dialog) {
            auto *input = dialog.findChild<QLineEdit *>();
            input->setText("19");
            QTest::keyClick(input, Qt::Key_Return);
        });
        QCOMPARE(scope->currentText(), QStringLiteral("当前分支"));
        QCOMPARE(table->currentIndex().data().toString(), QStringLiteral("19"));
        QVERIFY(table->selectionModel()->isSelected(table->currentIndex()));
        QTRY_VERIFY(table->viewport()->rect().contains(table->visualRect(table->currentIndex()).center()));
        QCOMPARE(propertyField<QLineEdit>(window, QStringLiteral("名称"))->text(), QStringLiteral("19"));
        choose(*scope, QStringLiteral("整个计划"));
        QCOMPARE(table->model()->rowCount(), 2);
    }

    void listLocationRelaxesOnlyFiltersThatExcludeTheTarget() {
        ReleaseTasks tasks;
        tasks.populate();
        tasks.project.setCanvas(tasks.frontend);
        QTemporaryDir directory;
        const auto path = directory.filePath("filtered.json");
        QVERIFY2(tasks.project.save(path, true, {}, {}, &tasks.error), qPrintable(tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        click(window, QStringLiteral("任务清单"));
        auto *list = window.findChild<TaskListPanel *>();
        auto *table = list->findChild<QAbstractItemView *>();
        auto *scope = list->findChild<QComboBox *>();
        auto *filter = list->findChild<QCheckBox *>();
        const auto branch = QStringLiteral("当前分支");
        const auto plan = QStringLiteral("整个计划");
        const auto frontend = QStringLiteral("前端开发");
        const auto backend = QStringLiteral("后端开发");
        const auto search = [&](const QString &query, const QString &target) {
            withDialog(QStringLiteral("搜索任务"), [&] { click(window, QStringLiteral("搜索节点")); }, [&](QDialog &dialog) {
                dialog.findChild<QLineEdit *>()->setText(query);
                selectTask(dialog.findChild<QTreeWidget *>(), target);
                click(dialog, QStringLiteral("在清单中定位"));
            });
            QCOMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(), target);
            QVERIFY(table->selectionModel()->isSelected(table->currentIndex()));
        };
        const auto integration = QStringLiteral("发布计划 / 软件开发 / 后端开发 / 联调");
        selectRow(*table, integration);
        click(*list, QStringLiteral("全部折叠"));
        choose(*scope, branch);
        QTest::keyClick(filter, Qt::Key_Space);
        clickListArrow(*table, frontend);
        auto *detail = window.findChild<DetailPanel *>();
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        title->clear();
        for (const auto &choice : {QStringLiteral("取消"), QStringLiteral("保存")}) {
            withDialog(QStringLiteral("未保存的属性"), [&] { click(*detail, QStringLiteral("在清单中定位")); },
                       [&](QDialog &dialog) { click(dialog, choice); });
            QVERIFY(title->text().isEmpty() && detail->hasDraft());
            QCOMPARE(scope->currentText(), branch);
            QVERIFY(filter->isChecked());
            QCOMPARE(table->model()->rowCount(), 1);
            QVERIFY(table->selectionModel()->selectedRows().isEmpty());
        }
        click(*detail, QStringLiteral("取消"));
        search(frontend, QStringLiteral("发布计划 / 软件开发 / 前端开发"));
        QCOMPARE(scope->currentText(), branch);
        QVERIFY(filter->isChecked());
        QCOMPARE(table->model()->rowCount(), 1);
        search(QStringLiteral("前端验收"), QStringLiteral("发布计划 / 软件开发 / 前端开发 / 前端验收"));
        QCOMPARE(scope->currentText(), branch);
        QVERIFY(filter->isChecked());
        search(backend, QStringLiteral("发布计划 / 软件开发 / 后端开发"));
        QCOMPARE(scope->currentText(), plan);
        QVERIFY(filter->isChecked());
        choose(*scope, branch);
        search(QStringLiteral("联调"), integration);
        QCOMPARE(scope->currentText(), plan);
        QVERIFY(!filter->isChecked());
        QCOMPARE(rowFor(*table, QStringLiteral("页面设计")), -1);
        QCOMPARE(rowFor(*table, QStringLiteral("系统验证")), -1);
        click(window, QStringLiteral("画布"));
        QCOMPARE(window.findChild<GraphView *>()->nodeCount(), 3);
        click(window, QStringLiteral("任务清单"));
        choose(*scope, branch);
        QCOMPARE(rowFor(*table, frontend), 0);
        QCOMPARE(rowFor(*table, backend), -1);
    }

    void locateInspectedParentFromGanttAndEnterItsSubtaskCanvas() {
        WorkbenchPresenter project(WorkbenchPresenter::InitialContent::Sample);
        const auto child = QStringLiteral("核对交付清单");
        const auto childId = project.search(child).value(0);
        const auto parentId = project.canvasOf(childId);
        QVERIFY(!childId.isEmpty() && !parentId.isEmpty());
        project.moveNodes({{parentId, {79, 165}}}, roadmap::LayoutAction::Move);
        project.moveNodes({{childId, {36, 121}}}, roadmap::LayoutAction::Move);
        QTemporaryDir directory;
        const auto path = directory.filePath("positions.json");
        QString error;
        QVERIFY2(project.save(path, true, {}, {}, &error), qPrintable(error));
        MainWindow window;
        window.resize(1024, 680);
        show(window);
        canvasFileDialog(window, false, path);
        auto *detail = window.findChild<DetailPanel *>();
        auto *graph = window.findChild<GraphView *>();
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        const auto parent = QStringLiteral("发布准备");
        click(window, QStringLiteral("任务清单"));
        selectRow(*table, child);
        click(*detail, QStringLiteral("父任务"));
        click(window, QStringLiteral("甘特图"));
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QCOMPARE(title->text(), parent);
        QVERIFY(!title->isEnabled());
        auto *scroll = detail->findChild<QScrollArea *>();
        QVERIFY(scroll);
        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
        QApplication::processEvents();
        QCOMPARE(window.size(), QSize(1024, 680));
        for (const auto &label : {QStringLiteral("在清单中定位"), QStringLiteral("在图中定位")}) {
            auto *target = button(*detail, label);
            QVERIFY(target && target->visibleRegion().contains(target->rect().center()));
        }
        click(*detail, QStringLiteral("在清单中定位"));
        QVERIFY(table->isVisible() && title->isEnabled());
        QCOMPARE(table->currentIndex().row(), rowFor(*table, parent));
        triggerCommand(window, QKeySequence::Save);
        auto saved = openSaved(path, &error);
        QVERIFY2(saved.project, qPrintable(error));
        QCOMPARE(saved.project->position(parentId), QPointF(79, 165));
        QCOMPARE(saved.project->position(childId), QPointF(36, 121));
        click(window, QStringLiteral("甘特图"));
        click(*detail, QStringLiteral("在图中定位"));
        QVERIFY(graph->isVisible() && title->isEnabled());
        QCOMPARE(title->text(), parent);
        QCOMPARE(graph->selectionCount(), 1);
        QCOMPARE(graph->nodeCount(), 4);
        click(*detail, QStringLiteral("进入子任务"));
        QCOMPARE(graph->nodeCount(), 3);
    }

    void protectDraftWhenLocatingTheSameTaskFromDetails() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        auto *detail = window.findChild<DetailPanel *>();
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        auto *graph = window.findChild<GraphView *>();
        click(window, QStringLiteral("任务清单"));
        const auto child = QStringLiteral("核对交付清单");
        selectRow(*table, child);
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        for (const auto &action : {QStringLiteral("在图中定位"), QStringLiteral("在清单中定位")}) {
            const bool fromList = table->isVisible();
            const auto locate = [&](const QString &answer) {
                withDialog(QStringLiteral("未保存的属性"), [&] { click(*detail, action); },
                           [&](QDialog &dialog) { click(dialog, answer); });
            };
            const auto camera = graph->cameraCenter();
            title->setText("Draft");
            locate(QStringLiteral("取消"));
            QCOMPARE(title->text(), QStringLiteral("Draft"));
            QCOMPARE(table->isVisible(), fromList);
            QCOMPARE(graph->cameraCenter(), camera);
            title->clear();
            locate(QStringLiteral("保存"));
            QVERIFY(title->isVisible() && title->text().isEmpty() && detail->hasDraft());
            QCOMPARE(table->isVisible(), fromList);
            QCOMPARE(graph->cameraCenter(), camera);
            title->setText(fromList ? "Revised" : "Discarded");
            locate(fromList ? QStringLiteral("保存") : QStringLiteral("放弃修改"));
            QCOMPARE(title->text(), QStringLiteral("Revised"));
            QVERIFY(!detail->hasDraft());
            QCOMPARE(table->isVisible(), !fromList);
        }
        QCOMPARE(table->currentIndex().row(), rowFor(*table, "Revised"));
        triggerCommand(window, QKeySequence::Undo);
        QVERIFY(rowFor(*table, child) >= 0);
    }

    void browseParentsOutsideTheCurrentBranchAndInReadOnlyGantt() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan("Release", &error);
        const auto root = project.createNode("Development", "task", plan, {}, {}, &error);
        const auto front = project.createNode("Frontend", "task", plan, root, {}, &error);
        for (int i = 0; i < 20; ++i)
            project.createNode(QString::number(i), "task", plan, front, {}, &error);
        project.createNode("Integration", "task", plan, front, {}, &error);
        project.setCanvas(front);
        QTemporaryDir directory;
        const auto path = directory.filePath("branch.json");
        QVERIFY2(project.save(path, true, {}, {}, &error), qPrintable(error));

        MainWindow window;
        window.resize(1024, 680);
        show(window);
        canvasFileDialog(window, false, path);
        click(window, QStringLiteral("任务清单"));
        auto *list = window.findChild<TaskListPanel *>();
        auto *scope = list->findChild<QComboBox *>();
        auto *table = list->findChild<QAbstractItemView *>();
        choose(*scope, QStringLiteral("当前分支"));
        selectRow(*table, "Integration");
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        auto *detail = window.findChild<DetailPanel *>();
        QApplication::processEvents();
        const auto offset = table->verticalScrollBar()->value();
        QVERIFY(offset > 0);
        for (const auto &name : {QStringLiteral("Frontend"), QStringLiteral("Development")}) {
            click(*detail, QStringLiteral("父任务"));
            QApplication::processEvents();
            QCOMPARE(title->text(), name);
            QVERIFY(table->isVisible());
            QCOMPARE(scope->currentText(), QStringLiteral("当前分支"));
            QCOMPARE(rowFor(*table, "Development"), -1);
        }
        const auto afterBrowsing = table->verticalScrollBar()->value();
        QVERIFY(!button(*detail, QStringLiteral("父任务")));
        selectRow(*table, "Integration");
        click(window, QStringLiteral("甘特图"));
        click(*detail, QStringLiteral("父任务"));
        QCOMPARE(title->text(), QStringLiteral("Frontend"));
        QVERIFY(title->isVisible() && !title->isEnabled());
        QVERIFY(!button(*detail, QStringLiteral("保存修改")));
        QVERIFY(window.findChild<TimelinePanel *>()->isVisible());
        QCOMPARE(afterBrowsing, offset);
    }

    void resolveDraftBeforeBrowsingParent() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        auto *detail = window.findChild<DetailPanel *>();
        const auto child = QStringLiteral("核对交付清单");
        const auto parent = QStringLiteral("发布准备");
        selectRow(*table, child);
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        const auto browse = [&](const QString &answer) {
            withDialog(QStringLiteral("未保存的属性"), [&] { click(*detail, QStringLiteral("父任务")); },
                       [&](QDialog &dialog) { click(dialog, answer); });
            QVERIFY(table->isVisible());
        };
        title->setText("Draft");
        browse(QStringLiteral("取消"));
        QCOMPARE(title->text(), QStringLiteral("Draft"));
        QCOMPARE(table->currentIndex().row(), rowFor(*table, child));
        title->clear();
        browse(QStringLiteral("保存"));
        QVERIFY(title->isVisible() && title->text().isEmpty() && detail->hasDraft());
        QCOMPARE(table->currentIndex().row(), rowFor(*table, child));
        title->setText("Revised");
        browse(QStringLiteral("保存"));
        QCOMPARE(title->text(), parent);
        selectRow(*table, "Revised");
        title->setText("Discarded");
        browse(QStringLiteral("放弃修改"));
        QCOMPARE(title->text(), parent);
        QVERIFY(rowFor(*table, "Revised") >= 0);
        triggerCommand(window, QKeySequence::Undo);
        QVERIFY(rowFor(*table, child) >= 0);
    }

    void dependenciesAndSearchStayInPlan() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        const auto rollback = QStringLiteral("验证回滚步骤");
        const auto milestone = QStringLiteral("发布验收");
        addDependency(window, rollback, milestone);
        addDependency(window, milestone, rollback, true);
        auto *graph = window.findChild<GraphView *>();
        QCOMPARE(graph->nodeCount(), 4);
        const auto camera = graph->cameraCenter();
        withDialog(QStringLiteral("搜索任务"), [&] { click(window, QStringLiteral("搜索节点")); }, [&](QDialog &dialog) {
            auto *query = dialog.findChild<QLineEdit *>();
            auto *tree = dialog.findChild<QTreeWidget *>();
            QVERIFY(query && tree);
            query->setText(QStringLiteral("安全评审"));
            QCOMPARE(tree->topLevelItemCount(), 0);
            query->setText(rollback);
            QCOMPARE(tree->topLevelItemCount(), 1);
            QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("发布计划 / 发布准备 / 验证回滚步骤"));
            QCOMPARE(graph->nodeCount(), 4);
            click(dialog, QStringLiteral("在图中定位"));
        });
        QCOMPARE(graph->nodeCount(), 3);
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title && title->isVisible());
        QCOMPARE(title->text(), rollback);
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        QTest::keyClick(graph, Qt::Key_Left, Qt::AltModifier);
        QTRY_COMPARE(graph->nodeCount(), 4);
        QVERIFY(QLineF(graph->cameraCenter(), camera).length() < 4.0);
        QTest::keyClick(graph, Qt::Key_Right, Qt::AltModifier);
        QTRY_COMPARE(graph->nodeCount(), 3);
        click(window, QStringLiteral("平台计划"));
        QCOMPARE(graph->nodeCount(), 2);
        click(window, QStringLiteral("发布计划"));
        QCOMPARE(graph->nodeCount(), 3);
    }

    void saveReopenAndContinueEditing() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("workspace.json"));
        const auto task = QStringLiteral("Saved task");
        const auto milestone = QStringLiteral("Saved milestone");

        {
            MainWindow window(WorkbenchPresenter::InitialContent::Sample);
            show(window);
            createFromToolbar(window, QStringLiteral("任务"), "Saved task");
            createFromToolbar(window, QStringLiteral("里程碑"), "Saved milestone");
            addDependency(window, task, milestone);
            canvasFileDialog(window, true, path);
            QVERIFY(QFileInfo(path).size() > 0);
            QVERIFY(window.close());
        }

        MainWindow reopened;
        show(reopened);
        canvasFileDialog(reopened, false, path);
        click(reopened, QStringLiteral("任务清单"));
        auto *table = reopened.findChild<QTableWidget *>();
        QVERIFY(table && table->isVisible());
        QCOMPARE(cellFor(*table, task, 1), QStringLiteral("发布计划"));
        QVERIFY(cellFor(*table, milestone, 2).contains(QStringLiteral("等待")));
        selectRow(*table, task);
        editSelectedTask(reopened, "Restored and editable", "QA");
        QCOMPARE(cellFor(*table, QStringLiteral("Restored and editable"), 3), QStringLiteral("QA"));
        auto *detail = reopened.findChild<QDockWidget *>(QStringLiteral("detailDock"));
        QVERIFY(detail);
        auto *status = propertyField<QComboBox>(reopened, QStringLiteral("状态"));
        QVERIFY(status);
        choose(*status, QStringLiteral("已完成"));
        click(*detail, QStringLiteral("保存修改"));
        QVERIFY(!cellFor(*table, milestone, 2).contains(QStringLiteral("等待")));
    }

    void listMenuFoldsOnlyTheClickedBranchDuringEditing() {
        ReleaseTasks tasks;
        tasks.populate();
        QTemporaryDir dir;
        const auto path = dir.filePath("branch.json");
        QVERIFY(tasks.project.save(path, true, {}, {}, &tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        window.setPage(1);
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        selectRow(*table, QStringLiteral("页面设计"));
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title);
        title->setText("Draft");
        auto *menu = taskMenu(*table, QStringLiteral("后端开发"));
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("折叠全部下级"));
        QTRY_COMPARE_WITH_TIMEOUT(rowFor(*table, QStringLiteral("接口实现")), -1, 500);
        QVERIFY(rowFor(*table, QStringLiteral("页面设计")) >= 0);
        QCOMPARE(title->text(), QStringLiteral("Draft"));
        menu = taskMenu(*table, QStringLiteral("后端开发"));
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("展开全部下级"));
        QTRY_COMPARE_WITH_TIMEOUT(table->model()->rowCount(), 11, 500);
        QCOMPARE(title->text(), QStringLiteral("Draft"));
    }

    void listMenuTargetsTheClickedRowWithoutDiscardingAnotherDraft() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        window.setPage(1);
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        selectRow(*table, QStringLiteral("发布准备"));
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title);
        auto *menu = taskMenu(*table, QStringLiteral("上线准备"));
        QVERIFY(menu && menu->isVisible());
        QCOMPARE(table->currentIndex().row(), rowFor(*table, QStringLiteral("发布准备")));
        title->setText("Pending");
        QStringList labels;
        for (auto *action : menu->actions()) if (!action->isSeparator()) labels.append(action->text());
        for (const auto &label : {"编辑任务", "新建子任务", "进入子任务画布", "在图中定位", "移动到…",
                                  "提升到上一级", "移动到计划顶层", "标记为里程碑", "记录跟进"})
            QVERIFY2(labels.contains(QString::fromUtf8(label)), label);
        withDialog(QStringLiteral("未保存的属性"), [&] { clickMenuAction(*menu, QStringLiteral("编辑任务")); },
                   [](QDialog &dialog) { click(dialog, QStringLiteral("取消")); });
        QCOMPARE(title->text(), QStringLiteral("Pending"));
        title->setText(QStringLiteral("发布准备"));
        menu = taskMenu(*table, QStringLiteral("上线准备"));
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("编辑任务"));
        QTRY_COMPARE(title->text(), QStringLiteral("上线准备"));
        QTRY_COMPARE_WITH_TIMEOUT(window.focusWidget(), static_cast<QWidget *>(title), 500);
        selectRow(*table, QStringLiteral("发布准备"));
        menu = taskMenu(*table, QStringLiteral("上线准备"));
        QVERIFY(menu);
        withDialog(QStringLiteral("新建子任务"), [&] { clickMenuAction(*menu, QStringLiteral("新建子任务")); },
                   [](QDialog &dialog) { typeName(dialog, "Build"); click(dialog, QStringLiteral("创建")); });
        QVERIFY(table->isVisible());
        QCOMPARE(rowFor(*table, QStringLiteral("发布计划 / 上线准备 / Build")), table->currentIndex().row());
        QCOMPARE(title->text(), QStringLiteral("Build"));
        menu = taskMenu(*table, QStringLiteral("上线准备"));
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("进入子任务画布"));
        auto *graph = window.findChild<GraphView *>();
        QTRY_VERIFY(graph->isVisible());
        QCOMPARE(graph->nodeCount(), 1);
    }

    void markingFromMenuSavesMatchingDraftOnlyOnce() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        const auto name = QStringLiteral("上线准备");
        selectRow(*table, name);
        auto *marker = window.findChild<DetailPanel *>()->findChild<QCheckBox *>();
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(marker && title && !marker->isChecked());
        title->setText("Launch");
        QTest::keyClick(marker, Qt::Key_Space);
        auto *menu = taskMenu(*table, name);
        QVERIFY(menu);
        withDialog(QStringLiteral("未保存的属性"), [&] { clickMenuAction(*menu, QStringLiteral("标记为里程碑")); },
                   [](QDialog &dialog) { click(dialog, QStringLiteral("保存")); });
        QVERIFY(marker->isChecked());
        QVERIFY(rowFor(*table, "Launch") >= 0);
        triggerCommand(window, QKeySequence::Undo);
        QVERIFY(!marker->isChecked());
        QVERIFY(rowFor(*table, name) >= 0);
    }

    void listMenuMarksFollowsAndLocatesTheClickedTask() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        auto *filter = window.findChild<TaskListPanel *>()->findChild<QCheckBox *>();
        const auto selected = QStringLiteral("发布验收");
        const auto target = QStringLiteral("核对交付清单");
        selectRow(*table, selected);
        auto *menu = taskMenu(*table, target);
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("标记为里程碑"));
        QApplication::processEvents();
        QTest::keyClick(filter, Qt::Key_Space);
        QCOMPARE(rowFor(*table, target), 1);
        menu = taskMenu(*table, target);
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("取消里程碑标记"));
        QTRY_COMPARE(rowFor(*table, target), -1);
        QVERIFY(filter->isChecked());
        QCOMPARE(table->currentIndex().data().toString(), selected);
        QTest::keyClick(filter, Qt::Key_Space);
        menu = taskMenu(*table, target);
        QVERIFY(menu);
        withDialog(QStringLiteral("记录跟进"), [&] { clickMenuAction(*menu, QStringLiteral("记录跟进")); },
                   [](QDialog &dialog) {
            auto *text = dialog.findChild<QPlainTextEdit *>();
            QVERIFY(text);
            text->setPlainText("Checklist approved");
            click(dialog, QStringLiteral("保存跟进"));
        });
        QCOMPARE(table->currentIndex().data().toString(), selected);
        menu = taskMenu(*table, target);
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("在图中定位"));
        auto *graph = window.findChild<GraphView *>();
        QTRY_VERIFY(graph->isVisible());
        QCOMPARE(graph->nodeCount(), 3);
        QCOMPARE(propertyField<QLineEdit>(window, QStringLiteral("名称"))->text(), target);
        auto *detail = window.findChild<DetailPanel *>();
        auto *tabs = detail->findChild<QTabBar *>();
        QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(2).center());
        QApplication::processEvents();
        QCOMPARE(tabs->currentIndex(), 2);
        for (auto *label : detail->findChildren<QLabel *>())
            if (label->isVisible() && label->text().contains("Checklist approved")) return;
        QFAIL("Follow-up missing from the clicked task's history");
    }

    void creatingFromHiddenDetailsRevealsOnlySuccessfulTasks() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        auto *filter = window.findChild<TaskListPanel *>()->findChild<QCheckBox *>();
        auto *detail = window.findChild<DetailPanel *>();
        const auto parent = QStringLiteral("核对交付清单");
        const auto root = QStringLiteral("发布准备");
        selectRow(*table, parent);
        auto *menu = taskMenu(*table, parent);
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("标记为里程碑"));
        QApplication::processEvents();
        clickListArrow(*table, root);
        QTest::keyClick(filter, Qt::Key_Space);
        clickListArrow(*table, root);
        const auto split = [&](bool accept) {
            withDialog(QStringLiteral("新建子任务"), [&] { click(*detail, QStringLiteral("新建子任务")); },
                       [&](QDialog &dialog) {
                QVERIFY(button(dialog, QStringLiteral("确认拆分")));
                QCOMPARE(field<QLineEdit>(dialog, QStringLiteral("跟进人"))->text(), QStringLiteral("陈晨"));
                typeName(dialog, "Approval");
                QTest::keyClick(dialog.findChild<QCheckBox *>(), Qt::Key_Space);
                click(dialog, accept ? QStringLiteral("确认拆分") : QStringLiteral("取消"));
            });
        };
        split(false);
        QVERIFY(filter->isChecked());
        QCOMPARE(table->model()->rowCount(), 3);
        QCOMPARE(propertyField<QLineEdit>(window, QStringLiteral("名称"))->text(), parent);
        split(true);
        QVERIFY(table->isVisible() && filter->isChecked());
        QCOMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(),
                 QStringLiteral("发布计划 / 发布准备 / 核对交付清单 / Approval"));
        QCOMPARE(propertyField<QLineEdit>(window, QStringLiteral("名称"))->text(), QStringLiteral("Approval"));
        triggerCommand(window, QKeySequence(QKeySequence::Undo));
        QCOMPARE(table->model()->rowCount(), 4);
        QCOMPARE(rowFor(*table, "Approval"), -1);
        createFromToolbar(window, QStringLiteral("任务"), "Ordinary");
        QVERIFY(table->isVisible() && !filter->isChecked());
        QCOMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(), QStringLiteral("发布计划 / Ordinary"));
        QCOMPARE(rowFor(*table, parent), -1);
    }

    void taskCreationUsesListScopeAndPreservesTheOpenCanvas() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        auto *graph = window.findChild<GraphView *>();
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        auto *scope = window.findChild<TaskListPanel *>()->findChild<QComboBox *>();
        window.setPage(1);
        selectRow(*table, QStringLiteral("发布准备"));
        click(window, QStringLiteral("进入子任务"));
        QCOMPARE(graph->nodeCount(), 3);
        window.setPage(1);
        selectRow(*table, QStringLiteral("上线准备"));
        createFromToolbar(window, QStringLiteral("任务"), "Top");
        QVERIFY(table->isVisible());
        QCOMPARE(table->currentIndex().row(), rowFor(*table, "Top"));
        QVERIFY(!button(window, QStringLiteral("父任务")));
        QCOMPARE(scope->count(), 2);
        choose(*scope, QStringLiteral("当前分支"));
        QCOMPARE(rowFor(*table, "Top"), -1);
        createFromToolbar(window, QStringLiteral("任务"), "Nested", true);
        QVERIFY(table->isVisible());
        QCOMPARE(scope->currentText(), QStringLiteral("当前分支"));
        QCOMPARE(table->currentIndex().row(), rowFor(*table, "Nested"));
        auto *parent = button(window, QStringLiteral("父任务"));
        QVERIFY(parent);
        QCOMPARE(parent->text(), QStringLiteral("发布准备"));
        window.setPage(0);
        QCOMPARE(graph->nodeCount(), 4);
        createFromToolbar(window, QStringLiteral("任务"), "Canvas child", true);
        QCOMPARE(graph->nodeCount(), 5);
        parent = button(window, QStringLiteral("父任务"));
        QVERIFY(parent);
        QCOMPARE(parent->text(), QStringLiteral("发布准备"));
    }

    void depthLimitAfterOpenAndMove() {
        QTemporaryDir dir;
        auto path = dir.filePath("deep.json");
        auto prefs = dir.filePath("preferences.json");
        Preferences limited, saved;
        limited.maxDepth = 3;
        Shortcuts::assign(limited.shortcuts, "task", {"Ctrl+N", {}});
        QVERIFY(PreferenceStore(prefs).save({}, limited, saved).isEmpty());
        auto session = roadmap::makeApplication()->createProject().value;
        const auto plan = session->plans().createPlan("发布").value;
        const auto add = [&](std::string title, std::optional<roadmap::TaskId> parent = {}) {
            return session->tasks().createTask({plan, title, parent}).value;
        };
        auto a = add("A"), b = add("B", a), c = add("C", b), d = add("D", c);
        add("E", d);
        auto r1 = add("R1"), r2 = add("R2", r1), r3 = add("R3", r2);
        add("R4", r3);
        auto p = add("P");
        add("P1", p);
        auto leaf = add("已完成", b);
        QVERIFY(session->tasks().setStatus(leaf, roadmap::Status::Done));
        QVERIFY(session->plans().createPlan("其他"));
        auto state = session->view().state();
        state.activePlan = plan;
        QVERIFY(session->view().setState(state));
        QVERIFY(session->saveAs(path.toStdString()));
        MainWindow window(WorkbenchPresenter::InitialContent::Empty, nullptr, prefs);
        show(window);
        canvasFileDialog(window, false, path);
        window.setPage(1);
        auto *table = window.findChild<TaskListPanel *>()->findChild<QTableWidget *>();
        selectRow(*table, "已完成");
        auto *detail = window.findChild<DetailPanel *>();
        QVERIFY(!button(*detail, "新建子任务")->isEnabled());
        auto *menu = taskMenu(*table, "已完成");
        QVERIFY(menu);
        bool found = false;
        for (auto *item : menu->actions()) {
            if (item->text() != "新建子任务") continue;
            found = true;
            QVERIFY(!item->isEnabled() && item->toolTip().contains("第 4 层"));
        }
        QVERIFY(found);
        menu->close();
        click(*detail, "进入子任务");
        auto *graph = window.findChild<GraphView *>();
        QCOMPARE(graph->nodeCount(), 0);
        QVERIFY(!button(window, "新建子任务")->isEnabled());
        QVERIFY(!window.findChild<QAction *>("command_milestone")->isEnabled());
        QTest::keyClick(graph, Qt::Key_N, Qt::ControlModifier);
        QCOMPARE(graph->nodeCount(), 0);
        window.setPage(1);
        withDialog("设置", [&] { triggerCommand(window, QKeySequence("Ctrl+,")); }, [](QDialog &dialog) {
            QVERIFY(dialog.findChild<QLabel *>("depthImpact")->text().contains("超限"));
            bool deepest = false;
            for (auto *label : dialog.findChildren<QLabel *>()) deepest |= label->text().contains("5 层");
            QVERIFY(deepest);
            click(dialog, "取消");
        });
        selectRow(*table, "P");
        auto *title = propertyField<QLineEdit>(window, "名称");
        title->setText("Draft");
        const auto move = [&](QString source, QString target, int rejectedDepth) {
            auto *popup = taskMenu(*table, source);
            QVERIFY(popup);
            withDialog("移动到", [&] { clickMenuAction(*popup, "移动到…"); }, [&](QDialog &picker) {
                selectTask(picker.findChild<QTreeWidget *>(), target);
                click(picker, "确认移动");
                if (rejectedDepth) {
                    auto *error = picker.findChild<QLabel *>("formError");
                    QVERIFY(error && error->text().contains("层级为 3"));
                    QVERIFY(error->text().contains(QStringLiteral("第 %1 层").arg(rejectedDepth)));
                    picker.reject();
                }
            });
        };
        move("P", "R2", 4);
        QCOMPARE(title->text(), QString("Draft"));
        QVERIFY(detail->hasDraft());
        detail->discard();
        move("D", "R3", 5);
        move("D", "R4", 6);
        QVERIFY(!window.findChild<QAction *>("command_undo")->isEnabled());
        move("D", "R2", 0);
        QVERIFY(rowFor(*table, "发布 / R1 / R2 / D / E") >= 0);
        triggerCommand(window, QKeySequence::Undo);
        QVERIFY(rowFor(*table, "发布 / A / B / C / D / E") >= 0);
        triggerCommand(window, QKeySequence("Ctrl+Y"));
        QVERIFY(rowFor(*table, "发布 / R1 / R2 / D / E") >= 0);
    }

    void exportWithLongLabels() {
        QTemporaryDir dir;
        auto path = dir.filePath("long.json");
        auto session = roadmap::makeApplication()->createProject().value;
        auto plan = session->plans().createPlan("发布").value;
        roadmap::CreateTask longTask{plan, "研发平台交付前的多轮中文需求核查与验收准备工作"};
        longTask.owner = "用户体验研究与开发质量保障工作组";
        longTask.endDate.emplace(roadmap::Date{2027, 12, 31});
        longTask.position = roadmap::Point{0, 0};
        auto task = session->tasks().createTask(longTask);
        QVERIFY(task);
        longTask.milestone = true;
        longTask.position = roadmap::Point{185, 0};
        auto parent = session->tasks().createTask(longTask);
        QVERIFY(parent);
        auto id = parent.value;
        for (int i = 0; i < 18; ++i)
            id = session->tasks().createTask({plan, "子任务", id}).value;
        auto state = session->view().state();
        state.activePlan = plan;
        QVERIFY(session->view().setState(state));
        QVERIFY(session->saveAs(path.toStdString()));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        auto *graph = window.findChild<GraphView *>();
        QCOMPARE(graph->nodeCount(), 2);
        QImage last;
        for (int theme : {0, 1}) {
            withDialog("设置", [&] { triggerCommand(window, QKeySequence("Ctrl+,")); }, [&](QDialog &dialog) {
                dialog.findChild<QComboBox *>("theme")->setCurrentIndex(theme);
                dialog.findChild<QComboBox *>("fontScale")->setCurrentIndex(theme ? 3 : 1);
                click(dialog, "确定");
            });
            graph->zoomBy(.3);
            auto png = dir.filePath(QString("export-%1.png").arg(theme));
            withDialog<QFileDialog>("导出画布图片", [&] { clickFileAction(window, "导出图片（PNG）…"); },
                                    [&](QFileDialog &dialog) { choosePath(dialog, png); });
            QImage image(png);
            QVERIFY(!image.isNull() && image != last);
            QCOMPARE(image, graph->renderCanvas());
            const auto out = qEnvironmentVariable("ROADMAP_SETTINGS_SCREENSHOTS");
            if (!out.isEmpty()) QVERIFY(image.save(out + QString("/long-%1.png").arg(theme)));
            last = image;
        }
        window.setPage(1);
        auto *table = window.findChild<TaskListPanel *>()->findChild<QTableWidget *>();
        QCOMPARE(table->rowCount(), 20);
        QVERIFY(table->item(0, 0)->toolTip().contains(QString::fromStdString(longTask.title)));
        QVERIFY(window.close());
    }

    void createThreeLevelsAndSaveAnEmptyLayer() {
        MainWindow window;
        show(window);
        withDialog(QStringLiteral("新建计划"), [&] { click(window, QStringLiteral("新建计划")); }, [](QDialog &dialog) {
            typeName(dialog, "Roadmap");
            click(dialog, QStringLiteral("创建"));
        });
        createFromToolbar(window, QStringLiteral("任务"), "Development");
        auto *graph = window.findChild<GraphView *>();
        for (const auto &name : {"Frontend", "Integration"}) {
            QCOMPARE(graph->nodeCount(), 1);
            click(window, QStringLiteral("进入子任务"));
            QCOMPARE(graph->nodeCount(), 0);
            withDialog(QStringLiteral("新建子任务"), [&] { click(window, QStringLiteral("新建子任务")); }, [&](QDialog &dialog) {
                typeName(dialog, QString::fromLatin1(name));
                click(dialog, QStringLiteral("创建"));
            });
        }
        click(window, QStringLiteral("进入子任务"));
        QCOMPARE(graph->nodeCount(), 0);
        QTemporaryDir directory;
        const QString path = directory.filePath("empty-layer.json");
        canvasFileDialog(window, true, path);
        QString error;
        const auto saved = openSaved(path, &error);
        QVERIFY2(saved.project, qPrintable(error));
        QCOMPARE(saved.project->path(saved.project->canvas()), QStringLiteral("Roadmap / Development / Frontend / Integration"));
        QCOMPARE(saved.project->metrics("all").completeTotal, 1);
        for (int level = 0; level < 3; ++level) {
            click(window, QStringLiteral("返回上级"));
            QCOMPARE(graph->nodeCount(), 1);
        }
        QVERIFY(!button(window, QStringLiteral("返回上级")));
        QVERIFY(window.close());
    }

    void protectDraftBeforeLeavingAndSaveWithShortcuts() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        auto *graph = window.findChild<GraphView *>();
        auto *detail = window.findChild<DetailPanel *>();
        QVERIFY(graph && detail && !detail->isVisible());
        WorkbenchPresenter sample(WorkbenchPresenter::InitialContent::Sample);
        const auto point = graph->mapFromScene(sample.position("T-PACK") + QPointF(60, 40));
        const auto camera = graph->cameraCenter();
        QTest::mouseClick(graph->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QTRY_VERIFY(detail->isVisible());
        QVERIFY(QLineF(camera, graph->cameraCenter()).length() < 4.0);
        QTRY_VERIFY(graph->hasFocus());
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_F2);
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title && title->hasFocus());
        title->clear();
        const auto enter = [&] { click(*detail, QStringLiteral("进入子任务")); };
        withDialog(QStringLiteral("未保存的属性"), enter, [](QDialog &dialog) { click(dialog, QStringLiteral("保存")); });
        QCOMPARE(graph->nodeCount(), 4);
        QVERIFY(detail->hasDraft() && title->text().isEmpty());
        withDialog(QStringLiteral("未保存的属性"), enter, [](QDialog &dialog) { click(dialog, QStringLiteral("取消")); });
        QVERIFY(detail->hasDraft() && title->isVisible());
        withDialog(QStringLiteral("未保存的属性"), enter, [](QDialog &dialog) { click(dialog, QStringLiteral("放弃修改")); });
        QCOMPARE(graph->nodeCount(), 3);
        QVERIFY(!detail->isVisible());
        click(window, QStringLiteral("返回上级"));
        QCOMPARE(window.focusWidget(), static_cast<QWidget *>(graph));
        QTest::keyClick(window.focusWidget(), Qt::Key_F2);
        QTRY_VERIFY(title->isVisible());
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("first.json");
        const QString second = dir.filePath("second.json");
        const auto saveAs = [&](const QString &target, Qt::KeyboardModifiers modifiers) {
            window.activateWindow();
            QTRY_VERIFY(window.isActiveWindow());
            withDialog<QFileDialog>(QStringLiteral("保存画布"), [&] { QTest::keyClick(title, Qt::Key_S, modifiers); },
                [&](QFileDialog &dialog) {
                    choosePath(dialog, target);
                });
        };
        title->setText("Published");
        saveAs(path, Qt::ControlModifier);
        QString error;
        auto first = openSaved(path, &error);
        QVERIFY2(first.project, qPrintable(error));
        QCOMPARE(first.project->node("T-PACK")->title, QStringLiteral("Published"));
        const int count = int(first.project->history("T-PACK").size());
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        title->clear();
        QTest::keyClick(title, Qt::Key_S, Qt::ControlModifier);
        QVERIFY(detail->hasDraft() && title->text().isEmpty());
        title->setText("Revised");
        saveAs(second, Qt::ControlModifier | Qt::ShiftModifier);
        auto copy = openSaved(second, &error);
        QVERIFY2(copy.project, qPrintable(error));
        QCOMPARE(copy.project->node("T-PACK")->title, QStringLiteral("Revised"));
        QCOMPARE(int(copy.project->history("T-PACK").size()), count + 1);
        auto original = openSaved(path, &error);
        QVERIFY2(original.project, qPrintable(error));
        QCOMPARE(original.project->node("T-PACK")->title, QStringLiteral("Published"));
        QVERIFY(window.close());
    }

    void cancellingDockResetKeepsFloatingDraftVisible() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        auto *dock = window.findChild<QDockWidget *>(QStringLiteral("detailDock"));
        QVERIFY(dock && QApplication::focusWidget());
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_F2);
        QTRY_VERIFY(dock->isVisible());
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title && title->hasFocus());
        dock->setFloating(true);
        QVERIFY(title && title->isVisible());
        title->setText("Draft");
        QAction *reset = nullptr;
        for (auto *action : window.actions())
            if (action->text() == QStringLiteral("复位停靠")) reset = action;
        QVERIFY(reset);
        withDialog(QStringLiteral("未保存的属性"), [=] { reset->trigger(); },
                   [](QDialog &dialog) { click(dialog, QStringLiteral("取消")); });
        QVERIFY(dock->isFloating() && title->isVisible());
        QCOMPARE(title->text(), QStringLiteral("Draft"));
        withDialog(QStringLiteral("未保存的属性"), [=] { reset->trigger(); },
                   [](QDialog &dialog) { click(dialog, QStringLiteral("放弃修改")); });
        QVERIFY(!dock->isFloating());
        QVERIFY(!window.findChild<DetailPanel *>()->hasDraft());
    }

    void retryAfterWriteFailureAndExplicitlySaveView() {
        QTemporaryDir dir;
        const auto preferences = dir.filePath("preferences.json");
        MainWindow window(WorkbenchPresenter::InitialContent::Sample, nullptr, preferences);
        show(window);
        window.resize(1220, 760);
        QDir root(dir.path());
        QVERIFY(root.mkdir("target"));
        const auto path = dir.filePath("target/retry.json");
        canvasFileDialog(window, true, path);
        auto *graph = window.findChild<GraphView *>();
        QTest::keyClick(graph, Qt::Key_F2);
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title && title->isVisible());
        title->setText("Persist after retry");
        QVERIFY(root.rename("target", "unavailable"));
        withDialog(QStringLiteral("无法保存画布"), [&] { triggerCommand(window, QKeySequence::Save); },
                   [](QDialog &dialog) { dialog.accept(); });
        QStringList stages;
        QTimer driver;
        connect(&driver, &QTimer::timeout, &driver, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            stages.append(dialog->windowTitle());
            if (dialog->windowTitle() == "保存画布") click(*dialog, "保存");
            else dialog->reject();
        });
        driver.start(10);
        QVERIFY(!window.close());
        driver.stop();
        QCOMPARE(stages, QStringList({"保存画布", "无法保存画布"}));
        QVERIFY(window.isVisible() && !QFile::exists(preferences));
        QVERIFY(root.rename("unavailable", "target"));
        QString error;
        auto before = openSaved(path, &error);
        QVERIFY2(before.project, qPrintable(error));
        const auto *task = before.project->node("M-RELEASE");
        QVERIFY(task && task->title != title->text());
        const int count = int(before.project->history("M-RELEASE").size());
        withDialog(QStringLiteral("保存画布"), [&] { window.close(); }, [](QDialog &dialog) {
            click(dialog, QStringLiteral("取消"));
        });
        QVERIFY(window.isVisible());
        QVERIFY(!QFile::exists(preferences));
        triggerCommand(window, QKeySequence::Save);
        auto retried = openSaved(path, &error);
        QVERIFY2(retried.project, qPrintable(error));
        QCOMPARE(retried.project->node("M-RELEASE")->title, title->text());
        QCOMPARE(int(retried.project->history("M-RELEASE").size()), count + 1);
        const auto read = [&] {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const auto bytes = read();
        click(window, QStringLiteral("进入子任务"));
        graph->zoomBy(1.12);
        QVERIFY(window.close());
        QCOMPARE(read(), bytes);
        MainWindow restored;
        show(restored);
        canvasFileDialog(restored, false, path);
        graph = restored.findChild<GraphView *>();
        QCOMPARE(graph->nodeCount(), 4);
        QCOMPARE(restored.focusWidget(), static_cast<QWidget *>(graph));
        QTest::keyClick(restored.focusWidget(), Qt::Key_F2);
        click(restored, QStringLiteral("进入子任务"));
        graph->zoomBy(1.12);
        triggerCommand(restored, QKeySequence::Save);
        auto saved = openSaved(path, &error);
        QVERIFY2(saved.project, qPrintable(error));
        QCOMPARE(saved.project->canvas(), QStringLiteral("M-RELEASE"));
        QCOMPARE(saved.cameras.value("M-RELEASE").scale, graph->transform().m11());
        QVERIFY(restored.close());
    }

    void promoteAndMoveToPlanUseTheListTaskEvenWithAnotherCanvasOpen() {
        ReleaseTasks tasks;
        tasks.populate();
        tasks.project.setCanvas(tasks.testing);
        QTemporaryDir dir;
        const auto path = dir.filePath("promote.json");
        QVERIFY(tasks.project.save(path, true, {}, {}, &tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        window.setPage(1);
        auto *list = window.findChild<TaskListPanel *>();
        auto *table = list->findChild<QAbstractItemView *>();
        auto *scope = list->findChild<QComboBox *>();
        QVERIFY(table && scope);
        auto *menu = taskMenu(*table, QStringLiteral("页面设计"));
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("提升到上一级"));
        QTRY_COMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(),
                     QStringLiteral("发布计划 / 软件开发 / 页面设计"));
        auto *parent = button(window, QStringLiteral("父任务"));
        QVERIFY(parent);
        QCOMPARE(parent->text(), QStringLiteral("软件开发"));

        menu = taskMenu(*table, QStringLiteral("页面设计"));
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("移动到计划顶层"));
        QTRY_COMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(), QStringLiteral("发布计划 / 页面设计"));

        choose(*scope, QStringLiteral("当前分支"));
        QCOMPARE(table->model()->rowCount(), 2);
        menu = taskMenu(*table, QStringLiteral("系统验证"));
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("移动到计划顶层"));
        QTRY_COMPARE_WITH_TIMEOUT(scope->currentText(), QStringLiteral("整个计划"), 500);
        QCOMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(), QStringLiteral("发布计划 / 系统验证"));
        QVERIFY(!button(window, QStringLiteral("父任务")));
        const auto testing = QStringLiteral("软件测试");
        const auto progress = [&] {
            return table->model()->index(rowFor(*table, testing), 0).data(Qt::AccessibleDescriptionRole).toString();
        };
        QVERIFY(progress().isEmpty());
        triggerCommand(window, QKeySequence::Undo);
        QCOMPARE(progress(), QStringLiteral("0/1"));
        QCOMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(), tasks.project.path(tasks.validation));
        triggerCommand(window, QKeySequence(Qt::CTRL | Qt::Key_Y));
        QCOMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(), QStringLiteral("发布计划 / 系统验证"));
        QVERIFY(progress().isEmpty());
    }

    void aFormerLeafDoesNotRecoverItsOldFoldWhenItGetsAChildAgain() {
        ReleaseTasks tasks;
        tasks.populate();
        const auto validation = QStringLiteral("系统验证");
        const auto testing = QStringLiteral("软件测试");
        WorkbenchPresenter::Edit marker;
        marker.title = validation;
        marker.milestone = true;
        QVERIFY(tasks.project.editNode(tasks.validation, marker, &tasks.error));
        QTemporaryDir dir;
        const auto path = dir.filePath("last-child.json");
        QVERIFY(tasks.project.save(path, true, {}, {}, &tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        window.setPage(1);
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        auto *filter = window.findChild<TaskListPanel *>()->findChild<QCheckBox *>();
        clickListArrow(*table, testing);
        QTest::keyClick(filter, Qt::Key_Space);
        auto *menu = taskMenu(*table, validation);
        QVERIFY(menu);
        clickMenuAction(*menu, QStringLiteral("移动到计划顶层"));
        QTRY_COMPARE_WITH_TIMEOUT(rowFor(*table, testing), -1, 500);
        menu = taskMenu(*table, validation);
        QVERIFY(menu);
        withDialog(QStringLiteral("移动到"), [&] { clickMenuAction(*menu, QStringLiteral("移动到…")); }, [&](QDialog &dialog) {
            selectTask(dialog.findChild<QTreeWidget *>(), testing);
            click(dialog, QStringLiteral("确认移动"));
        });
        QVERIFY(filter->isChecked());
        QTest::keyClick(filter, Qt::Key_Space);
        QCOMPARE(rowFor(*table, tasks.project.path(tasks.validation)), rowFor(*table, testing) + 1);
    }

    void cancelledListMoveKeepsTheBranchAndItsFolds() {
        ReleaseTasks tasks;
        tasks.populate();
        QTemporaryDir dir;
        const auto path = dir.filePath("cancel-move.json");
        QVERIFY(tasks.project.save(path, true, {}, {}, &tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        window.setPage(1);
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        const auto testing = QStringLiteral("软件测试");
        selectRow(*table, QStringLiteral("前端开发"));
        clickListArrow(*table, testing);
        auto *menu = taskMenu(*table, testing);
        QVERIFY(menu);
        withDialog(QStringLiteral("移动到"), [&] { clickMenuAction(*menu, QStringLiteral("移动到…")); }, [&](QDialog &picker) {
            auto *tree = picker.findChild<QTreeWidget *>();
            const auto match = Qt::MatchExactly | Qt::MatchRecursive;
            const auto children = tree->findItems(QStringLiteral("系统验证"), match);
            QCOMPARE(children.size(), 1);
            QVERIFY(children.first()->isDisabled());
            QCOMPARE(tree->findItems(QStringLiteral("软件开发"), match).size(), 1);
            selectTask(tree, QStringLiteral("页面设计"));
            withDialog(QStringLiteral("确认拆分"), [&] { click(picker, QStringLiteral("确认移动")); },
                       [](QDialog &warning) { click(warning, QStringLiteral("取消")); });
        });
        QCOMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(), tasks.project.path(tasks.frontend));
        QCOMPARE(rowFor(*table, tasks.project.path(tasks.testing)), 9);
        QCOMPARE(rowFor(*table, QStringLiteral("系统验证")), -1);
        for (auto *action : window.actions())
            if (action->shortcuts().contains(QKeySequence::Undo)) QVERIFY(!action->isEnabled());
        QVERIFY(window.close());
    }

    void undoListMoveRestoresTemporaryFoldsWithoutChangingNormalFolds() {
        ReleaseTasks tasks;
        tasks.populate();
        QTemporaryDir dir;
        const auto path = dir.filePath("filtered-move.json");
        QVERIFY(tasks.project.save(path, true, {}, {}, &tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        window.setPage(1);
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        auto *filter = window.findChild<TaskListPanel *>()->findChild<QCheckBox *>();
        clickListArrow(*table, QStringLiteral("软件开发"));
        QTest::keyClick(filter, Qt::Key_Space);
        clickListArrow(*table, QStringLiteral("后端开发"), 1);
        QCOMPARE(table->model()->rowCount(), 4);
        auto *menu = taskMenu(*table, QStringLiteral("前端开发"));
        QVERIFY(menu);
        withDialog(QStringLiteral("移动到"), [&] { clickMenuAction(*menu, QStringLiteral("移动到…")); }, [&](QDialog &dialog) {
            selectTask(dialog.findChild<QTreeWidget *>(), QStringLiteral("后端开发"));
            click(dialog, QStringLiteral("确认移动"));
        });
        QCOMPARE(table->model()->rowCount(), 5);
        QVERIFY(filter->isChecked());
        triggerCommand(window, QKeySequence::Undo);
        QCOMPARE(rowFor(*table, QStringLiteral("后端验收")), -1);
        QCOMPARE(rowFor(*table, tasks.project.path(tasks.frontend)), 1);
        triggerCommand(window, QKeySequence(Qt::CTRL | Qt::Key_Y));
        QCOMPARE(table->model()->rowCount(), 5);
        QCOMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(),
                 QStringLiteral("发布计划 / 软件开发 / 后端开发 / 前端开发"));
        triggerCommand(window, QKeySequence::Undo);
        QTest::keyClick(filter, Qt::Key_Space);
        QCOMPARE(rowFor(*table, QStringLiteral("后端开发")), -1);
        triggerCommand(window, QKeySequence(Qt::CTRL | Qt::Key_Y));
        QVERIFY(!filter->isChecked());
        QCOMPARE(rowFor(*table, QStringLiteral("后端开发")), -1);
        triggerCommand(window, QKeySequence::Save);
        auto saved = openSaved(path, &tasks.error);
        QVERIFY2(saved.project, qPrintable(tasks.error));
        QCOMPARE(saved.listFolds.value(tasks.plan), QSet<QString>{tasks.development});

        QTest::keyClick(filter, Qt::Key_Space);
        clickListArrow(*table, QStringLiteral("前端开发"), 2);
        triggerCommand(window, QKeySequence::Undo);
        QVERIFY(filter->isChecked());
        QVERIFY(rowFor(*table, QStringLiteral("后端验收")) >= 0);
        QCOMPARE(rowFor(*table, QStringLiteral("前端验收")), -1);
        triggerCommand(window, QKeySequence(Qt::CTRL | Qt::Key_Y));
        QVERIFY(filter->isChecked());
        QCOMPARE(rowFor(*table, QStringLiteral("前端验收")), -1);
    }

    void listMoveReplayDoesNotReplaceAnotherPlansFolds() {
        ReleaseTasks tasks;
        tasks.populate();
        auto &project = tasks.project;
        TaskListPanel list(&project);
        connect(&project, &WorkbenchPresenter::changed, &list, &TaskListPanel::sync);
        list.restoreListFolds({{tasks.plan, {tasks.testing}}, {tasks.platform, {tasks.platformDevelopment}}});
        list.sync();
        auto *table = list.findChild<QAbstractItemView *>();
        QVERIFY(table);
        QCOMPARE(rowFor(*table, QStringLiteral("系统验证")), -1);
        const auto move = list.moveState(tasks.frontend, tasks.testing);
        QVERIFY2(project.moveBranch(tasks.frontend, tasks.testing, {}, &tasks.error, move), qPrintable(tasks.error));
        list.reveal(tasks.frontend);
        QVERIFY(rowFor(*table, QStringLiteral("系统验证")) >= 0);
        project.setScope(tasks.platform);
        QCOMPARE(table->model()->rowCount(), 1);
        QVERIFY(project.undo(&tasks.error));
        QCOMPARE(project.scope(), tasks.platform);
        QCOMPARE(table->model()->rowCount(), 1);
        QCOMPARE(list.listFolds().value(tasks.plan), QSet<QString>{tasks.testing});
        QVERIFY(project.redo(&tasks.error));
        QCOMPARE(project.scope(), tasks.platform);
        QCOMPARE(table->model()->rowCount(), 1);
        QVERIFY(list.listFolds().value(tasks.plan).isEmpty());
    }

    void listMovesRestoreTheBranchAndItsFoldsOnReplay() {
        ReleaseTasks tasks;
        tasks.populate();
        tasks.project.setCanvas(tasks.backend);
        QTemporaryDir dir;
        const auto path = dir.filePath("move.json");
        QVERIFY(tasks.project.save(path, true, {}, {}, &tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        window.setPage(1);
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        const auto branch = QStringLiteral("前端开发");
        const auto target = QStringLiteral("软件测试");
        const auto child = QStringLiteral("页面设计");
        const auto sibling = QStringLiteral("系统验证");
        const auto originalPath = tasks.project.path(tasks.frontend);
        const auto movedPath = QStringLiteral("发布计划 / 软件测试 / 前端开发");
        clickListArrow(*table, branch, 1);
        clickListArrow(*table, target);
        QCOMPARE(rowFor(*table, sibling), -1);
        auto *menu = taskMenu(*table, branch);
        QVERIFY(menu);
        withDialog(QStringLiteral("移动到"), [&] { clickMenuAction(*menu, QStringLiteral("移动到…")); }, [&](QDialog &dialog) {
            selectTask(dialog.findChild<QTreeWidget *>(), target);
            click(dialog, QStringLiteral("确认移动"));
        });
        const auto verifyMoved = [&] {
            QVERIFY(table->isVisible());
            QVERIFY(rowFor(*table, movedPath) >= 0);
            QCOMPARE(table->currentIndex().row(), rowFor(*table, movedPath));
            QCOMPARE(rowFor(*table, child), -1);
            QVERIFY(rowFor(*table, sibling) >= 0);
            auto *parent = button(window, QStringLiteral("父任务"));
            QVERIFY(parent);
            QCOMPARE(parent->text(), target);
            QCOMPARE(parent->toolTip(), movedPath);
            QCOMPARE(table->model()->index(0, 0).data(Qt::AccessibleDescriptionRole).toString(), QStringLiteral("1/3"));
        };
        verifyMoved();
        triggerCommand(window, QKeySequence::Undo);
        QCOMPARE(rowFor(*table, originalPath), 1);
        QCOMPARE(rowFor(*table, child), -1);
        QCOMPARE(rowFor(*table, sibling), -1);
        QCOMPARE(table->model()->index(0, 0).data(Qt::AccessibleDescriptionRole).toString(), QStringLiteral("3/6"));
        triggerCommand(window, QKeySequence(Qt::CTRL | Qt::Key_Y));
        verifyMoved();
        window.setPage(0);
        QCOMPARE(window.findChild<GraphView *>()->nodeCount(), 3);
    }

    void moveBranchFromContextMenuAndUndoAcrossHistory() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        createFromToolbar(window, QStringLiteral("任务"), "Group");
        auto *graph = window.findChild<GraphView *>();
        graph->centerOnId("T-PACK");
        WorkbenchPresenter sample(WorkbenchPresenter::InitialContent::Sample);
        const auto point = graph->mapFromScene(sample.position("T-PACK") + QPointF(60, 40));
        QTest::mouseClick(graph->viewport(), Qt::RightButton, Qt::NoModifier, point);
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(menu && menu->isVisible());
        withDialog(QStringLiteral("移动到"), [&] { clickMenuAction(*menu, QStringLiteral("移动到…")); },
                   [](QDialog &dialog) {
            auto *tree = dialog.findChild<QTreeWidget *>();
            auto *search = dialog.findChild<QLineEdit *>();
            QVERIFY(tree && search);
            QVERIFY(tree->findItems(QStringLiteral("安全评审"), Qt::MatchRecursive | Qt::MatchExactly).isEmpty());
            search->setText("Group");
            selectTask(tree, QStringLiteral("发布计划 / Group"));
            click(dialog, QStringLiteral("确认移动"));
        });
        QTRY_COMPARE(graph->nodeCount(), 1);
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(title && title->isVisible());
        QCOMPARE(title->text(), QStringLiteral("发布准备"));
        click(window, QStringLiteral("后退"));
        QCOMPARE(graph->nodeCount(), 4);
        triggerCommand(window, QKeySequence::Undo);
        QCOMPARE(graph->nodeCount(), 5);
        triggerCommand(window, QKeySequence(Qt::CTRL | Qt::Key_Y));
        QCOMPARE(graph->nodeCount(), 1);
        QTest::keyClick(graph, Qt::Key_F2);
        click(window, QStringLiteral("进入子任务"));
        QCOMPARE(graph->nodeCount(), 3);
    }

    void movingIntoCompletedLeafShowsSplitImpactBeforeChangingTheBranch() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        addDependency(window, QStringLiteral("验证回滚步骤"), QStringLiteral("客户签收"));
        auto *graph = window.findChild<GraphView *>();
        QTest::keyClick(graph, Qt::Key_F2);
        auto *status = propertyField<QComboBox>(window, QStringLiteral("状态"));
        QVERIFY(status && status->isVisible());
        choose(*status, QStringLiteral("进行中"));
        click(window, QStringLiteral("保存修改"));
        const auto move = [&](const QString &answer) {
            WorkbenchPresenter sample(WorkbenchPresenter::InitialContent::Sample);
            graph->centerOnId("M-RELEASE");
            const auto point = graph->mapFromScene(sample.position("M-RELEASE") + QPointF(60, 40));
            QTest::mouseClick(graph->viewport(), Qt::RightButton, Qt::NoModifier, point);
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(menu && menu->isVisible());
            withDialog(QStringLiteral("移动到"), [&] { clickMenuAction(*menu, QStringLiteral("移动到…")); },
                       [&](QDialog &picker) {
                selectTask(picker.findChild<QTreeWidget *>(), QStringLiteral("验证回滚步骤"));
                withDialog(QStringLiteral("确认拆分"), [&] { click(picker, QStringLiteral("确认移动")); },
                           [&](QDialog &warning) {
                    QString text;
                    for (const auto *label : warning.findChildren<QLabel *>()) text += label->text();
                    QVERIFY(text.contains(QStringLiteral("发布计划 / 发布准备 / 验证回滚步骤")));
                    QVERIFY(text.contains(QStringLiteral("进行中")));
                    QVERIFY(text.contains(QStringLiteral("发布计划 / 客户签收")));
                    click(warning, answer);
                });
            });
        };
        move(QStringLiteral("取消"));
        QCOMPARE(graph->nodeCount(), 4);
        move(QStringLiteral("确认拆分"));
        QCOMPARE(graph->nodeCount(), 1);
        triggerCommand(window, QKeySequence::Undo);
        QCOMPARE(graph->nodeCount(), 4);
    }

    void ganttDisablesEditingWithoutLosingUndoOrRedo() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        createFromToolbar(window, QStringLiteral("任务"), "First");
        createFromToolbar(window, QStringLiteral("任务"), "Second");
        triggerCommand(window, QKeySequence::Undo);
        const auto checkActions = [&](bool editable) {
            int edits = 0;
            for (auto *action : window.actions()) {
                if (action->text().startsWith(QStringLiteral("撤销")) ||
                    action->text().startsWith(QStringLiteral("重做")) || action->text() == QStringLiteral("删除依赖…")) {
                    QCOMPARE(action->isEnabled(), editable);
                    ++edits;
                }
                if (action->text() == QStringLiteral("新建计划…") || action->shortcuts().contains(QKeySequence::Save))
                    QVERIFY(action->isEnabled());
            }
            QCOMPARE(edits, 3);
        };
        checkActions(true);
        click(window, QStringLiteral("甘特图"));
        checkActions(false);
        click(window, QStringLiteral("画布"));
        checkActions(true);
        triggerCommand(window, QKeySequence(Qt::CTRL | Qt::Key_Y));
        QCOMPARE(window.findChild<GraphView *>()->nodeCount(), 6);
    }

    void createPlansThroughBothMenus() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("plans.json"));
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        auto *bar = window.menuBar();
        QVERIFY(bar->isVisible());
        QStringList menus;
        for (const auto *action : bar->actions()) menus.append(action->text());
        QCOMPARE(menus, (QStringList{QStringLiteral("文件"), QStringLiteral("编辑"),
                                    QStringLiteral("视图"), QStringLiteral("帮助")}));
        QVERIFY(!button(window, QStringLiteral("总图")));
        QVERIFY(!button(window, QStringLiteral("工作台菜单")));
        const auto newPlan = QStringLiteral("新建计划…");
        auto *file = bar->actions().first()->menu();
        QVERIFY(file);
        withDialog(QStringLiteral("新建计划"), [&] {
            QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, bar->actionGeometry(file->menuAction()).center());
            clickMenuAction(*file, newPlan);
        }, [&](QDialog &dialog) {
            const auto submit = QStringLiteral("创建");
            auto *error = dialog.findChild<QLabel *>(QStringLiteral("formError"));
            QVERIFY(error);
            click(dialog, submit);
            QCOMPARE(error->text(), QStringLiteral("请输入计划名称。"));
            auto *input = field<QLineEdit>(dialog, QStringLiteral("名称"));
            QVERIFY(input);
            input->setText(QStringLiteral(" 发布计划 "));
            click(dialog, submit);
            QCOMPARE(error->text(), QStringLiteral("已有同名计划，请使用其他名称。"));
            input->setText(QStringLiteral("  QA  "));
            QTest::keyClick(input, Qt::Key_Return);
        });
        QTRY_VERIFY2(visiblePlan(window, QStringLiteral("QA")), "New plan QA is clipped in the sidebar");
        auto *qa = visiblePlan(window, QStringLiteral("QA"));
        QVERIFY(qa && qa->isChecked());
        QCOMPARE(qa->accessibleName(), QStringLiteral("QA，0 个节点"));

        click(window, QStringLiteral("甘特图"));
        auto *create = button(window, QStringLiteral("新建"));
        QVERIFY(create && create->menu());
        auto *menu = create->menu();
        withDialog(QStringLiteral("新建计划"), [&] {
            QTimer::singleShot(0, menu, [=] { clickMenuAction(*menu, newPlan); });
            QTest::mouseClick(create, Qt::LeftButton);
        }, [](QDialog &dialog) {
            typeName(dialog, "Support");
            click(dialog, QStringLiteral("创建"));
        });
        QTRY_VERIFY2(visiblePlan(window, QStringLiteral("Support")), "New plan Support is clipped in the sidebar");
        auto *support = visiblePlan(window, QStringLiteral("Support"));
        QVERIFY(support && support->isChecked());
        QVERIFY(button(window, QStringLiteral("画布"))->isChecked());
        canvasFileDialog(window, true, path);
        QVERIFY(window.close());

        MainWindow restored;
        show(restored);
        canvasFileDialog(restored, false, path);
        QTRY_VERIFY(button(restored, QStringLiteral("Support")));
        support = button(restored, QStringLiteral("Support"));
        QVERIFY(support && support->isChecked());
        QCOMPARE(support->accessibleName(), QStringLiteral("Support，0 个节点"));
        qa = button(restored, QStringLiteral("QA"));
        QVERIFY(qa && qa->geometry().top() < support->geometry().top());
        createFromToolbar(restored, QStringLiteral("任务"), "Support checklist");
        click(restored, QStringLiteral("任务清单"));
        auto *table = restored.findChild<QTableWidget *>();
        QVERIFY(table);
        QCOMPARE(cellFor(*table, QStringLiteral("Support checklist"), 1), QStringLiteral("Support"));
    }

    void canvasStoresOnlyLiveParentsOfEachPlan() {
        ReleaseTasks tasks;
        tasks.populate();
        auto &project = tasks.project;
        const auto group = project.createNode("Build", "task", tasks.plan, tasks.development, {}, nullptr);
        const auto work = project.createNode("Compile", "task", tasks.plan, group, {}, nullptr);
        QVERIFY(!work.isEmpty());
        const WorkbenchPresenter::ListFolds folds{{tasks.plan, {tasks.development, group}}, {tasks.platform, {tasks.platformDevelopment}}};
        QTemporaryDir dir;
        const auto path = dir.filePath("list.json");
        QString error;
        QVERIFY2(project.save(path, true, {}, folds, &error), qPrintable(error));
        auto file = openSaved(path, &error);
        QVERIFY2(file.project, qPrintable(error));
        QCOMPARE(file.listFolds, folds);
        QVERIFY(project.moveBranch(work, tasks.plan, {}, &error));
        QVERIFY2(project.save(path, true, {}, folds, &error), qPrintable(error));
        file = openSaved(path, &error);
        QVERIFY2(file.project, qPrintable(error));
        QCOMPARE(file.listFolds.value(tasks.plan), QSet<QString>{tasks.development});
        QCOMPARE(file.listFolds.value(tasks.platform), QSet<QString>{tasks.platformDevelopment});
    }

    void rejectsInvalidListFoldReferences() {
        ReleaseTasks tasks;
        tasks.populate();
        auto &project = tasks.project;
        QTemporaryDir dir;
        const auto path = dir.filePath("list.json");
        QString error;
        QVERIFY2(project.save(path, true, {}, {}, &error), qPrintable(error));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        auto root = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        auto view = root.value("view").toObject();
        const QJsonArray parent{tasks.development};
        for (const auto &bad : {QJsonObject{{"unknown", parent}}, QJsonObject{{tasks.platform, parent}},
                                QJsonObject{{tasks.plan, QJsonArray{"unknown"}}},
                                QJsonObject{{tasks.plan, QJsonArray{tasks.design}}},
                                QJsonObject{{tasks.plan, QJsonArray{tasks.development, tasks.development}}},
                                QJsonObject{{tasks.plan, tasks.development}}}) {
            view["listFolds"] = bad;
            root["view"] = view;
            const auto bytes = QJsonDocument(root).toJson();
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(bytes), qint64(bytes.size()));
            file.close();
            error.clear();
            QVERIFY(!openSaved(path, &error).project);
            QVERIFY2(error.contains(QStringLiteral("折叠")), qPrintable(error));
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), bytes);
            file.close();
        }
    }

    void saveLayerViewsAndRejectBrokenReferences() {
        WorkbenchPresenter project(WorkbenchPresenter::InitialContent::Sample);
        project.setSelectedId("T-PACK");
        project.setCanvas("T-PACK");
        project.setSelectedId("T-CHECK");
        project.moveNodes({{"T-CHECK", {33, 44}}}, roadmap::LayoutAction::Move);
        QVERIFY(project.recordFollowUp("T-CHECK", "Follow-up record", project.today().addDays(2),
                                       false, project.today(), 0.5, nullptr));
        const auto archived = project.createNode("Archive me", "task", "release", "T-PACK", {64, 93}, nullptr);
        QVERIFY(!archived.isEmpty());
        QVERIFY(project.undo(nullptr));
        project.setSelectedId("T-CHECK");
        QTemporaryDir dir;
        const auto path = dir.filePath("views.json");
        QString error;
        QVERIFY(project.save(path, true, {}, {}, &error));
        QVERIFY(!project.dirty());
        project.setScope("platform");
        project.setScope("release");
        QCOMPARE(project.canvas(), QStringLiteral("T-PACK"));
        QCOMPARE(project.selectedId(), QStringLiteral("T-CHECK"));
        QVERIFY(!project.dirty());
        QHash<QString, GraphView::Camera> cameras{{"release", {0.74, {18, 42}}}, {"T-PACK", {1.15, {300, 217}}}};
        QVERIFY2(project.save(path, true, cameras, {}, &error), qPrintable(error));
        auto loaded = openSaved(path, &error);
        QVERIFY2(loaded.project, qPrintable(error));
        QVERIFY(!loaded.project->dirty());
        QCOMPARE(loaded.project->metrics("release").effort, 0.5);
        QVERIFY(loaded.project->node(archived)->archived);
        QVERIFY(loaded.project->node("M-RELEASE")->milestone);
        QCOMPARE(loaded.project->predecessors("M-RELEASE"), QStringList{"T-CHECK"});
        QCOMPARE(loaded.project->canvas(), QStringLiteral("T-PACK"));
        QCOMPARE(loaded.project->selectedId(), QStringLiteral("T-CHECK"));
        QCOMPARE(loaded.project->position("T-CHECK"), QPointF(33, 44));
        QCOMPARE(loaded.cameras.value("T-PACK").center, QPointF(300, 217));
        loaded.project->setCanvas("release");
        QCOMPARE(loaded.project->selectedId(), QStringLiteral("T-PACK"));
        QCOMPARE(loaded.cameras.value("release").scale, 0.74);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto original = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        for (const auto &key : {"lastCanvas", "selections", "cameras"}) {
            auto root = original;
            auto view = root.value("view").toObject();
            if (QLatin1String(key) == QLatin1String("selections")) {
                const QJsonObject foreign{{"primary", "T-SEC"}, {"ids", QJsonArray{"T-SEC"}}};
                view[key] = QJsonObject{{"release", foreign}};
            } else if (QLatin1String(key) == QLatin1String("cameras")) {
                const auto camera = view.value(key).toObject().value("release");
                view[key] = QJsonObject{{"unknown", camera}};
            } else {
                view[key] = QJsonObject{{"release", "T-SEC"}};
            }
            root["view"] = view;
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QJsonDocument(root).toJson());
            file.close();
            QVERIFY(!openSaved(path, &error).project);
        }
        auto data = original.value("project").toObject();
        auto nodes = data.value("nodes").toArray();
        for (int i = 0; i < nodes.size(); ++i) {
            auto node = nodes.at(i).toObject();
            if (node.value("id").toString() == "T-PACK") {
                node["parentId"] = "T-CHECK";
                nodes.replace(i, node);
            }
        }
        data["nodes"] = nodes;
        auto broken = original;
        broken["project"] = data;
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(broken).toJson());
        file.close();
        QVERIFY(!openSaved(path, &error).project);
    }

    void createFirstPlanInEmptyProject() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("empty.json"));
        writeEmptyCanvasFixture(path);

        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        const auto newPlan = QStringLiteral("新建计划");
        QVERIFY(button(window, newPlan));
        withDialog(newPlan, [&] { click(window, newPlan); }, [](QDialog &dialog) {
            typeName(dialog, "First plan");
            click(dialog, QStringLiteral("创建"));
        });
        QVERIFY(!button(window, newPlan));
        QTRY_VERIFY2_WITH_TIMEOUT(visiblePlan(window, QStringLiteral("First plan")), "First plan is clipped in the sidebar", 1000);
        auto *plan = visiblePlan(window, QStringLiteral("First plan"));
        QVERIFY(plan && plan->isChecked());
        QVERIFY(window.findChild<QGraphicsView *>()->isVisible());
    }

    void saveAndReloadFiveIndependentPlans() {
        constexpr int planCount = 5;
        constexpr int taskCount = 21;
        constexpr int milestoneCount = 6;
        constexpr int nodeCount = taskCount + milestoneCount;
        const auto task = QStringLiteral("任务");
        const auto milestone = QStringLiteral("里程碑");
        const auto nodeTitle = [](int plan, const QString &kind, int index) {
            return QStringLiteral("Plan %1 %2 %3").arg(plan).arg(kind).arg(index);
        };

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto savedPath = directory.filePath(QStringLiteral("five-plans.json"));
        writeEmptyCanvasFixture(savedPath);
        auto window = std::make_unique<MainWindow>();
        show(*window);
        canvasFileDialog(*window, false, savedPath);

        QStringList plans;
        for (int round = 1; round <= planCount; ++round) {
            const auto name = QStringLiteral("Delivery plan %1").arg(round);
            withDialog(QStringLiteral("新建计划"), [&] {
                clickFileAction(*window, QStringLiteral("新建计划…"));
            }, [&](QDialog &dialog) {
                typeName(dialog, name);
                click(dialog, QStringLiteral("创建"));
            });
            QTRY_VERIFY2(visiblePlan(*window, name), qPrintable(name + QStringLiteral(" is clipped after creation")));
            QVERIFY(visiblePlan(*window, name)->isChecked());
            const auto *canvasButton = button(*window, QStringLiteral("画布"));
            QVERIFY(canvasButton && canvasButton->isChecked());
            plans.append(name);

            for (int index = 1; index <= taskCount; ++index)
                createFromToolbar(*window, task, nodeTitle(round, QStringLiteral("task"), index));
            for (int index = 1; index <= milestoneCount; ++index)
                createFromToolbar(*window, milestone, nodeTitle(round, QStringLiteral("milestone"), index));

            clickFileAction(*window, QStringLiteral("保存画布"));
            auto *status = window->findChild<QStatusBar *>();
            QVERIFY(status);
            QCOMPARE(status->currentMessage(), QStringLiteral("已保存画布 five-plans.json"));
            clickFileAction(*window, QStringLiteral("退出"));
            QVERIFY(!window->isVisible());

            window = std::make_unique<MainWindow>();
            show(*window);
            canvasFileDialog(*window, false, savedPath);
            QTRY_VERIFY2(visiblePlan(*window, name), qPrintable(name + QStringLiteral(" is clipped after reopening")));
            QVERIFY(visiblePlan(*window, name)->isChecked());
            status = window->findChild<QStatusBar *>();
            auto *sidebar = window->findChild<QScrollArea *>(QStringLiteral("planScroll"));
            auto *canvas = window->findChild<QGraphicsView *>();
            auto *table = window->findChild<QTableWidget *>();
            QVERIFY(status && sidebar && canvas && table);
            QCOMPARE(sidebar->widget()->findChildren<QPushButton *>().size(), round);
            QApplication::processEvents();

            for (int plan = 1; plan <= round; ++plan) {
                const auto &planName = plans.at(plan - 1);
                auto *target = button(*window, planName);
                QVERIFY2(target, qPrintable(planName));
                if (!visiblePlan(*window, planName)) {
                    auto *viewport = sidebar->viewport();
                    const QPoint center = viewport->rect().center();
                    const QPoint buttonCenter = target->mapTo(viewport, target->rect().center());
                    const int delta = buttonCenter.y() < 0 ? 120 : -120;
                    QWheelEvent wheel(center, viewport->mapToGlobal(center), {}, {0, delta},
                                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                    QApplication::sendEvent(viewport, &wheel);
                }
                QTRY_VERIFY2(visiblePlan(*window, planName), qPrintable(planName + QStringLiteral(" cannot be reached in the sidebar")));
                QTest::mouseClick(window->windowHandle(), Qt::LeftButton, Qt::NoModifier,
                                  target->mapTo(window.get(), target->rect().center()));
                QVERIFY(target->isChecked());

                click(*window, QStringLiteral("画布"));
                QVERIFY(canvas->isVisible());
                const auto summary = QStringLiteral("%1 个可见节点 · 0 条依赖").arg(nodeCount);
                QVERIFY2(status->currentMessage().startsWith(summary), qPrintable(planName));

                click(*window, QStringLiteral("任务清单"));
                QVERIFY(table->isVisible());
                QCOMPARE(table->rowCount(), nodeCount);
                for (int index = 1; index <= taskCount; ++index) {
                    const auto title = nodeTitle(plan, QStringLiteral("task"), index);
                    QCOMPARE(cellFor(*table, title, 1), planName);
                    QCOMPARE(cellFor(*table, title, 2), QStringLiteral("可开始"));
                }
                for (int index = 1; index <= milestoneCount; ++index) {
                    const auto title = nodeTitle(plan, QStringLiteral("milestone"), index);
                    QCOMPARE(cellFor(*table, title, 1), planName);
                    QCOMPARE(cellFor(*table, title, 2), QStringLiteral("可开始"));
                }
            }
        }
    }
};

int main(int argc, char **argv) {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    app.setStyle(QStringLiteral("Fusion"));
    app.setFont(appFont(12));
    WorkbenchE2E suite;
    return QTest::qExec(&suite, argc, argv);
}

#include "workbench_e2e.moc"
