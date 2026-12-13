#include "canvasfile.hpp"
#include "mainwindow.hpp"
#include "theme.hpp"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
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

void createFromToolbar(MainWindow &window, const QString &kind, const QString &name) {
    auto *create = button(window, QStringLiteral("新建"));
    QVERIFY(create && create->menu());
    auto *menu = create->menu();
    withDialog(QStringLiteral("新建") + kind, [&] {
        QTimer::singleShot(0, menu, [menu, kind] { clickMenuAction(*menu, kind + QStringLiteral("…")); });
        QTest::mouseClick(create, Qt::LeftButton);
    }, [&](QDialog &dialog) {
        auto *planField = field<QComboBox>(dialog, QStringLiteral("所属计划"));
        QVERIFY(planField);
        QVERIFY(!planField->isEnabled());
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
        clickFileAction(window, save ? QStringLiteral("保存画布") : QStringLiteral("打开画布…"));
    }, [&](QFileDialog &dialog) {
        auto *name = dialog.findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        QVERIFY(name);
        name->setText(path);
        QTest::keyClick(name, Qt::Key_Return);
    });
}

void writeEmptyCanvasFixture(const QString &path, const QString &activeScope) {
    const QJsonObject project{{"title", "Empty"}, {"plans", QJsonArray{}}, {"nodes", QJsonArray{}},
        {"dependencies", QJsonArray{}}, {"efforts", QJsonArray{}}, {"expanded", QJsonArray{}},
        {"positions", QJsonObject{}}};
    const QJsonObject root{{"format", "roadmap-canvas"}, {"version", 1}, {"project", project},
        {"view", QJsonObject{{"activeScope", activeScope}, {"selectedId", ""}, {"cameras", QJsonObject{}}}}};
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    const auto content = QJsonDocument(root).toJson();
    QCOMPARE(file.write(content), qint64(content.size()));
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

        click(window, QStringLiteral("平台计划"));
        createFromToolbar(window, QStringLiteral("任务"), "Platform checklist");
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
        click(window, QStringLiteral("平台计划"));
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

        click(window, QStringLiteral("发布计划"));
        selectRow(*table, milestone);
        auto *confirm = button(*detail, QStringLiteral("确认里程碑"));
        QVERIFY(confirm && !confirm->isEnabled());
        QVERIFY(cellFor(*table, launch, 2).contains(QStringLiteral("等待")));

        click(window, QStringLiteral("平台计划"));
        selectRow(*table, review);
        click(*detail, QStringLiteral("完成任务"));
        QVERIFY(cellFor(*table, review, 2).contains(QStringLiteral("已完成")));
        click(window, QStringLiteral("发布计划"));
        selectRow(*table, milestone);
        click(*detail, QStringLiteral("确认里程碑"));
        QCOMPARE(cellFor(*table, milestone, 2), QStringLiteral("已确认"));
        QCOMPARE(cellFor(*table, launch, 2), QStringLiteral("可开始"));

        click(window, QStringLiteral("平台计划"));
        selectRow(*table, review);
        click(*detail, QStringLiteral("重开任务"));
        click(window, QStringLiteral("发布计划"));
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

    void createPlansThroughBothMenus() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("plans.json"));
        MainWindow window(Project::InitialContent::Sample);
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

    void openLegacyOverview() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("legacy.json"));
        Project sample(Project::InitialContent::Sample);
        sample.setPosition(QStringLiteral("platform"), QStringLiteral("T-SEC"), QPointF(123, 456));
        auto project = sample.toJson();
        auto positions = project.value("positions").toObject();
        positions.insert("all", QJsonObject{{"T-SEC", QJsonObject{{"x", 9}, {"y", 8}}}});
        project.insert("positions", positions);
        const QJsonObject camera{{"scale", 1.1}, {"center", QJsonObject{{"x", 10}, {"y", 20}}}};
        const auto write = [&](const QJsonObject &data, const QString &selection) {
            const QJsonObject root{{"format", "roadmap-canvas"}, {"version", 1}, {"project", data},
                {"view", QJsonObject{{"activeScope", "all"}, {"selectedId", selection},
                    {"cameras", QJsonObject{{"all", camera}, {"platform", camera}}}}}};
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QVERIFY(file.write(QJsonDocument(root).toJson()) > 0);
        };
        const auto security = QStringLiteral("T-SEC");
        const auto platform = QStringLiteral("platform");
        write(project, security);
        QString error;
        auto loaded = CanvasFile::open(path, &error);
        QVERIFY2(loaded.project, qPrintable(error));
        QCOMPARE(loaded.project->scope(), platform);
        QCOMPARE(loaded.project->selectedId(), security);
        QCOMPARE(loaded.project->toJson(), sample.toJson());
        QCOMPARE(loaded.cameras.keys(), (QList<QString>{platform}));
        QCOMPARE(loaded.cameras.value(platform).center, QPointF(10, 20));
        const auto upgraded = directory.filePath(QStringLiteral("upgraded.json"));
        QVERIFY2(CanvasFile::save(upgraded, *loaded.project, loaded.cameras, &error), qPrintable(error));
        QFile file(upgraded);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto saved = QJsonDocument::fromJson(file.readAll()).object();
        QVERIFY(!saved.value("project").toObject().value("positions").toObject().contains("all"));
        QVERIFY(!saved.value("view").toObject().value("cameras").toObject().contains("all"));

        write(project, QString());
        loaded = CanvasFile::open(path, &error);
        QVERIFY2(loaded.project, qPrintable(error));
        QCOMPARE(loaded.project->scope(), QStringLiteral("release"));
    }

    void createFirstPlanInLegacyEmptyProject() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("empty.json"));
        writeEmptyCanvasFixture(path, QStringLiteral("all"));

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
        writeEmptyCanvasFixture(savedPath, QString());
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
                    QCOMPARE(cellFor(*table, title, 2), QStringLiteral("待确认"));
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
