#include "canvasfile.hpp"
#include "mainwindow.hpp"
#include "theme.hpp"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QTabBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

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

template <class Dialog = QDialog, class Open, class Interact>
void withDialog(const QString &title, Open open, Interact interact) {
    bool handled = false;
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
}

template <class Field>
Field *field(QDialog &dialog, const QString &label) {
    for (auto *caption : dialog.findChildren<QLabel *>()) {
        if (caption->text() == label)
            return qobject_cast<Field *>(caption->buddy());
    }
    return nullptr;
}

void typeName(QDialog &dialog, const char *name) {
    auto *input = field<QLineEdit>(dialog, QStringLiteral("名称"));
    QVERIFY(input);
    QTest::keyClick(input, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(input, QString::fromLatin1(name));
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

void createFromToolbar(MainWindow &window, const QString &kind, const char *name, const QString &plan = {}) {
    auto *create = button(window, QStringLiteral("新建"));
    QVERIFY(create && create->menu());
    auto *menu = create->menu();
    withDialog(QStringLiteral("新建") + kind, [&] {
        QTimer::singleShot(0, menu, [menu, kind] { clickMenuAction(*menu, kind + QStringLiteral("…")); });
        QTest::mouseClick(create, Qt::LeftButton);
    }, [&](QDialog &dialog) {
        auto *planField = field<QComboBox>(dialog, QStringLiteral("所属计划"));
        QVERIFY(planField);
        QCOMPARE(planField->isEnabled(), !plan.isEmpty());
        if (!plan.isEmpty()) choose(*planField, plan);
        typeName(dialog, name);
        click(dialog, QStringLiteral("创建"));
    });
}

int rowFor(const QTableWidget &table, const QString &name) {
    for (int row = 0; row < table.rowCount(); ++row) {
        if (table.item(row, 0)->text() == name) return row;
    }
    return -1;
}

void selectRow(QTableWidget &table, const QString &name) {
    const int row = rowFor(table, name);
    QVERIFY2(row >= 0, qPrintable(name));
    auto *item = table.item(row, 0);
    table.scrollToItem(item);
    QTest::mouseClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, table.visualItemRect(item).center());
    QCOMPARE(table.currentRow(), row);
}

QString cellFor(const QTableWidget &table, const QString &name, int column) {
    const int row = rowFor(table, name);
    return row < 0 ? QString() : table.item(row, column)->text();
}

void editSelectedTask(MainWindow &window, const char *name, const char *owner) {
    withDialog(QStringLiteral("编辑节点"), [&] { click(window, QStringLiteral("编辑节点")); }, [&](QDialog &dialog) {
        typeName(dialog, name);
        auto *ownerField = field<QLineEdit>(dialog, QStringLiteral("跟进人"));
        QVERIFY(ownerField);
        QTest::keyClick(ownerField, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClicks(ownerField, QString::fromLatin1(owner));
        click(dialog, QStringLiteral("保存修改"));
    });
}

void addDependency(MainWindow &window, const QString &from, const QString &to, bool expectCycle = false) {
    withDialog(QStringLiteral("新增依赖"), [&] { click(window, QStringLiteral("新增依赖")); }, [&](QDialog &dialog) {
        const auto endpoints = dialog.findChildren<QComboBox *>();
        QCOMPARE(endpoints.size(), 2);
        choose(*endpoints[0], from);
        choose(*endpoints[1], to);
        click(dialog, QStringLiteral("添加依赖"));
        if (expectCycle) {
            auto *error = dialog.findChild<QLabel *>(QStringLiteral("formError"));
            QVERIFY(error && error->isVisible());
            QVERIFY2(error->text().contains(QStringLiteral("形成循环")), qPrintable(error->text()));
            click(dialog, QStringLiteral("取消"));
        }
    });
}

void canvasFileDialog(MainWindow &window, bool save, const QString &path) {
    withDialog<QFileDialog>(save ? QStringLiteral("保存画布") : QStringLiteral("打开画布"), [&] {
        triggerCommand(window, QKeySequence(save ? QKeySequence::Save : QKeySequence::Open));
    }, [&](QFileDialog &dialog) {
        auto *name = dialog.findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        QVERIFY(name);
        name->setText(path);
        QTest::keyClick(name, Qt::Key_Return);
    });
}

}  // namespace

class WorkbenchE2E : public QObject {
    Q_OBJECT

private slots:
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
        const auto saved = CanvasFile::open(path, &error);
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
        MainWindow window(Project::InitialContent::Sample);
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
        MainWindow window(Project::InitialContent::Sample);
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

        click(window, QStringLiteral("总图"));
        createFromToolbar(window, QStringLiteral("任务"), "Platform checklist", QStringLiteral("平台计划"));
        click(window, QStringLiteral("任务清单"));
        QCOMPARE(cellFor(*table, QStringLiteral("Platform checklist"), 1), QStringLiteral("平台计划"));
    }

    void crossPlanDependencyAndMilestone() {
        MainWindow window(Project::InitialContent::Sample);
        show(window);
        const auto review = QStringLiteral("安全评审");
        const auto milestone = QStringLiteral("发布验收");
        const auto launch = QStringLiteral("上线准备");
        const auto rollbackChoice = QStringLiteral("验证回滚步骤 · 发布计划");
        const auto reviewChoice = QStringLiteral("安全评审 · 平台计划");

        addDependency(window, rollbackChoice, reviewChoice);
        addDependency(window, reviewChoice, rollbackChoice, true);
        click(window, QStringLiteral("总图"));
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<QTableWidget *>();
        auto *detail = window.findChild<QDockWidget *>(QStringLiteral("detailDock"));
        QVERIFY(table && detail);

        selectRow(*table, review);
        auto *tabs = detail->findChild<QTabBar *>(QStringLiteral("detailTabs"));
        QVERIFY(tabs);
        QCOMPARE(tabs->tabText(1), QStringLiteral("依赖与归属"));
        QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(1).center());
        QVERIFY(button(*detail, QStringLiteral("验证回滚步骤")));

        selectRow(*table, milestone);
        auto *confirm = button(*detail, QStringLiteral("确认里程碑"));
        QVERIFY(confirm && !confirm->isEnabled());
        QVERIFY(cellFor(*table, launch, 2).contains(QStringLiteral("等待")));

        selectRow(*table, review);
        click(*detail, QStringLiteral("完成任务"));
        QVERIFY(cellFor(*table, review, 2).contains(QStringLiteral("已完成")));
        selectRow(*table, milestone);
        click(*detail, QStringLiteral("确认里程碑"));
        QCOMPARE(cellFor(*table, milestone, 2), QStringLiteral("已确认"));
        QCOMPARE(cellFor(*table, launch, 2), QStringLiteral("可开始"));

        selectRow(*table, review);
        click(*detail, QStringLiteral("重开任务"));
        QVERIFY(cellFor(*table, milestone, 2).contains(QStringLiteral("待确认")));
        QVERIFY(cellFor(*table, launch, 2).contains(QStringLiteral("等待")));
    }

    void saveReopenAndContinueEditing() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("workspace.json"));
        const auto task = QStringLiteral("Saved task");
        const auto milestone = QStringLiteral("Saved milestone");

        {
            MainWindow window(Project::InitialContent::Sample);
            show(window);
            createFromToolbar(window, QStringLiteral("任务"), "Saved task");
            createFromToolbar(window, QStringLiteral("里程碑"), "Saved milestone");
            addDependency(window, QStringLiteral("Saved task · 发布计划"),
                          QStringLiteral("Saved milestone · 发布计划"));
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
        click(*detail, QStringLiteral("完成任务"));
        QVERIFY(!cellFor(*table, milestone, 2).contains(QStringLiteral("等待")));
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
