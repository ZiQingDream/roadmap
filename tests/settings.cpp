#include "preferences.hpp"
#include "mainwindow.hpp"
#include "panels.hpp"
#include "graphview.hpp"
#include "settingsdialog.hpp"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QFontDatabase>
#include <QLabel>
#include <QLineEdit>
#include <QScreen>
#include <QProcess>
#include <QPlainTextEdit>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include "shortcuts.hpp"

#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>
#include <future>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
using Initial = WorkbenchPresenter::InitialContent;

QPushButton *button(QWidget &scope, const QString &label) {
    for (auto *b : scope.findChildren<QPushButton *>())
        if (b->isVisible() && b->text() == label) return b;
    return nullptr;
}

void click(QWidget &scope, const QString &label) {
    auto *b = button(scope, label);
    QVERIFY2(b && b->isEnabled(), qPrintable(label));
    QTest::mouseClick(b, Qt::LeftButton);
}

template<class Open, class Operate>
void modal(QString title, Open open, Operate operate) {
    QTimer timer;
    bool handled = false;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        handled = true;
        if (dialog->windowTitle() == title) operate(*dialog);
        else QTest::qFail(qPrintable("Unexpected dialog " + dialog->windowTitle()), __FILE__, __LINE__);
        if (dialog->isVisible()) dialog->reject();
    });
    timer.start(50);
    open();
    QTRY_VERIFY_WITH_TIMEOUT(handled, 1500);
}

QAction *action(MainWindow &window, const QString &id) {
    return window.findChild<QAction *>("command_" + id);
}

void showWindow(MainWindow &window) {
    window.show();
    QTest::qWait(40);
    window.activateWindow();
    QTRY_VERIFY(window.isActiveWindow());
    QTest::qWait(60);
}

void settings(MainWindow &window, std::function<void(QDialog &)> operate) {
    modal("设置", [&] { action(window, "settings")->trigger(); }, operate);
}

void setDepth(QDialog &dialog, const QString &depth) {
    dialog.findChild<QCheckBox *>("unlimited")->setChecked(false);
    dialog.findChild<QLineEdit *>("maxTaskDepth")->setText(depth);
}

void setScale(QDialog &dialog, int size) {
    auto *scale = dialog.findChild<QComboBox *>("fontScale");
    scale->setCurrentIndex(scale->findData(size));
}

void selectCommand(QDialog &dialog, const QString &id) {
    dialog.findChild<QTabWidget *>()->setCurrentIndex(3);
    auto *table = dialog.findChild<QTableWidget *>("shortcutTable");
    const auto matches = table->findItems(Shortcuts::name(id), Qt::MatchExactly);
    QVERIFY(!matches.isEmpty());
    table->setCurrentCell(matches.first()->row(), 0);
}

void capture(QDialog &dialog, Qt::Key key, Qt::KeyboardModifiers mods = Qt::NoModifier,
             const QString &label = "录入主键") {
    modal("录入快捷键", [&] { click(dialog, label); },
          [&](QDialog &keyDialog) { QTest::keyClick(&keyDialog, key, mods); });
}

QByteArray read(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}
void write(const QString &path, const QByteArray &bytes) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), qint64(bytes.size()));
}
}

class SettingsTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QApplication::setStyle("Fusion");
        qInfo() << QGuiApplication::platformName() << qVersion() << QGuiApplication::screens();
        for (auto *screen : QGuiApplication::screens())
            qInfo() << screen->availableGeometry() << screen->logicalDotsPerInch() << screen->devicePixelRatio();
    }

    void storeRecovery() {
        QTemporaryDir dir;
        QString path = dir.filePath("preferences.json");
        PreferenceStore store(path);
        auto base = store.load();
        QVERIFY(base.rememberDocks && base.rememberWindow && base.scale == 100);
        write(path, R"({"version":1,"dark":true,"maxTaskDepth":3,"scale":112})");
        base = store.load();
        QVERIFY(base.dark && base.maxDepth == 3 && base.scale == 100);
        auto draft = base;
        draft.scale = 125;
        Preferences saved;
        const auto before = read(path);
        QVERIFY(!store.save(base, draft, saved, [](auto, auto) { return "failed"; }).isEmpty());
        QCOMPARE(read(path), before);
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
        QVERIFY(!store.save(base, draft, saved).isEmpty());
        QCOMPARE(read(path), before);
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));
#ifdef Q_OS_WIN
        // Permit reading, deny replacement of this file while QSaveFile is committing.
        const auto handle = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        QVERIFY(handle != INVALID_HANDLE_VALUE);
        const auto failure = store.save(base, draft, saved);
        CloseHandle(handle);
        QVERIFY(!failure.isEmpty());
        QCOMPARE(read(path), before);
#endif
        QVERIFY(store.save(base, draft, saved).isEmpty());
        QCOMPARE(store.load().scale, 125);
        write(path, R"({"version":7,"dark":true})");
        QVERIFY(!store.load().dark && store.load().protectedFile);
        QVERIFY(!store.save(base, draft, saved).isEmpty());
        QVERIFY(store.saveLayout(base, "new", {}).isEmpty());
        QCOMPARE(read(path), QByteArray(R"({"version":7,"dark":true})"));
        write(path, "{broken");
        QVERIFY(!store.load().warning.isEmpty());
        QVERIFY(store.saveLayout(base, "new", {}).isEmpty());
        write(path + ".backups", "x");
        QVERIFY(!store.save(base, draft, saved).isEmpty());
        QCOMPARE(read(path), QByteArray("{broken"));
        QVERIFY(QFile::remove(path + ".backups"));
        QVERIFY(store.save(base, draft, saved).isEmpty());
        QDir backups(path + ".backups");
        QCOMPARE(read(backups.filePath(backups.entryList(QDir::Files).value(0))), QByteArray("{broken"));
        QCOMPARE(store.load().scale, 125);
    }

    void concurrentWrites() {
        QTemporaryDir dir;
        PreferenceStore a(dir.filePath("preferences.json")), b(a);
        Preferences base, x, y, saved;
        x.maxDepth = 3;
        x.dark = true;
        y.scale = 90;
        auto other = std::async(std::launch::async, [&] {
            Preferences out;
            return a.save(base, x, out);
        });
        QVERIFY(b.save(base, y, saved).isEmpty());
        QVERIFY(other.get().isEmpty());
        auto merged = a.load();
        QVERIFY(merged.dark && merged.scale == 90 && merged.maxDepth == 3);
        x.scale = 125;
        QVERIFY(a.save(base, x, saved).isEmpty());
        QVERIFY(b.saveLayout(base, "window", {}).isEmpty());
        QCOMPARE(a.load().scale, 125);
        QCOMPARE(a.load().geometry, QByteArray("window"));
    }

    void bindings() {
        using namespace Shortcuts;
        QCOMPARE(catalog().size(), 19);
        QVERIFY(resolve({}).conflicts.isEmpty());
        for (auto text : {"F2", "Ctrl+,", "Alt+Left", "Alt+Right", "Ctrl+Shift+T"}) {
            auto key = QKeySequence::fromString(text);
            QVERIFY(valid(key));
            QCOMPARE(portable(key), QString(text));
        }
        for (auto text : {"A", "Shift+A", "Shift+F10", "Tab", "Shift+Tab", "Home", "End", "Return",
                          "Menu", "Esc", "Left", "Ctrl+X, Ctrl+S"}) QVERIFY(!valid(QKeySequence::fromString(text)));
        QVector<Command> table{{"a", "A", {"F2", {}}, Canvas}, {"b", "B", {"F2", {}}, List}};
        QVERIFY(resolve({}, false, table).conflicts.isEmpty());
        table[1].scope = Everywhere;
        QCOMPARE(resolve({}, false, table).conflicts.first().scope, int(Canvas));
        QJsonObject custom;
        assign(custom, "edit", {"F4", "F4"});
        QVERIFY(!resolve(custom).conflicts.isEmpty());
        assign(custom, "edit", {"", "F4"});
        assign(custom, "task", {"F4", "F2"});
        transfer(custom, "task");
        QVERIFY(resolve(custom).keys["edit"] == Pair{});
        custom.remove("edit");
        QVERIFY(!resolve(custom).conflicts.isEmpty());
        transfer(custom, "edit");
        QCOMPARE(resolve(custom).keys["task"][0], QString("F4"));
        QVERIFY(resolve(custom).keys["task"][1].isEmpty());
        QVERIFY(resolve({}).keys["task"] == Pair{});
    }

    void recoveryAndMerge() {
        QTemporaryDir dir;
        auto path = dir.filePath("prefs.json");
        PreferenceStore store(path);
        using namespace Shortcuts;
        Preferences base, a, b, saved;
        assign(a.shortcuts, "task", {"Ctrl+N", "F3"});
        assign(b.shortcuts, "milestone", {"Ctrl+N", {}});
        b.scale = 125;
        QVERIFY(store.save(base, a, saved).isEmpty());
        const auto validate = [](auto merged, auto) {
            return resolve(merged).conflicts.isEmpty() ? QString() : QString("conflict");
        };
        QCOMPARE(store.save(base, b, saved, validate), QString("conflict"));
        QCOMPARE(store.load().scale, 100);
        base = store.load();
        b.shortcuts["task"] = base.shortcuts["task"];
        transfer(b.shortcuts, "milestone");
        QVERIFY(store.save(base, b, saved, validate).isEmpty());
        QCOMPARE(resolve(saved.shortcuts).keys["task"][1], QString("F3"));
        QCOMPARE(saved.scale, 125);
        assign(a.shortcuts, "task", {"F4", "F5"});
        QVERIFY(store.save(base, a, saved, validate).isEmpty());
        QCOMPARE(resolve(saved.shortcuts).keys["task"][1], QString("F5"));
        QJsonObject keys;
        assign(keys, "task", {"Ctrl+S", "F3"});
        keys["save"] = "bad";
        auto recovered = resolve(keys, true);
        QCOMPARE(recovered.keys["task"][0], QString("Ctrl+S"));
        QVERIFY(recovered.keys["save"][0].isEmpty());
        assign(keys, "save", {"Ctrl+S", "F4"});
        recovered = resolve(keys, true);
        QVERIFY(recovered.keys["task"][0].isEmpty() && recovered.keys["save"][0].isEmpty());
        QCOMPARE(recovered.keys["task"][1], QString("F3"));
        QCOMPARE(recovered.keys["save"][1], QString("F4"));
        auto before = saved;
        before.shortcuts = keys;
        QVERIFY(store.save(saved, before, a).isEmpty());
        before.dark = true;
        QVERIFY(store.save(a, before, saved).isEmpty());
        QVERIFY(store.saveLayout(saved, "geometry", {}).isEmpty());
        QVERIFY(store.load().shortcuts == keys);
    }

    void layoutGenerations() {
        for (bool window : {true, false}) {
            QTemporaryDir dir;
            auto path = dir.filePath("prefs.json");
            PreferenceStore store(path);
            Preferences original, now;
            QVERIFY(store.saveLayout(original, "A", {{0, "B"}, {1, "C"}}).isEmpty());
            original = store.load();
            auto disabled = original;
            if (window) disabled.rememberWindow = false;
            else disabled.rememberDocks = false;
            QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
            QVERIFY(!store.saveLayout(original, "new", {{0, "new"}}).isEmpty());
            QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));
            QVERIFY(store.save(original, disabled, now).isEmpty());
            QVERIFY(store.saveLayout(original, "new", {{0, "new"}}).isEmpty());
            auto latest = store.load();
            QCOMPARE(latest.geometry, window ? QByteArray() : QByteArray("new"));
            QCOMPARE(latest.docks.value(0), window ? QByteArray("new") : QByteArray());
            QCOMPARE(latest.docks.value(1), window ? QByteArray("C") : QByteArray());
            QVERIFY(store.save(now, original, latest).isEmpty());
            QVERIFY(store.saveLayout(original, "old", {{0, "old"}}).isEmpty());
            QCOMPARE(store.load().geometry, window ? QByteArray() : QByteArray("old"));
            QCOMPARE(store.load().docks.value(0), window ? QByteArray("old") : QByteArray());
            QVERIFY(store.saveLayout(latest, "fresh", {{1, "fresh"}}).isEmpty());
            QCOMPARE(store.load().geometry, QByteArray("fresh"));
            QCOMPARE(store.load().docks.value(1), QByteArray("fresh"));
        }
    }

    void dialogTransaction() {
        QTemporaryDir dir;
        const auto path = dir.filePath("preferences.json");
        PreferenceStore store(path);
        MainWindow window(Initial::Empty, nullptr, path);
        showWindow(window);
        QVERIFY(action(window, "settings")->isEnabled());
        QVERIFY(!action(window, "task")->isEnabled());
        modal("设置", [&] { QTest::keyClick(&window, Qt::Key_Comma, Qt::ControlModifier); }, [&](QDialog &d) {
            auto *tabs = d.findChild<QTabWidget *>();
            QCOMPARE(tabs->count(), 4);
            QVERIFY(d.findChild<QCheckBox *>("unlimited")->isChecked());
            d.findChild<QCheckBox *>("rememberWindow")->setChecked(false);
            tabs->setCurrentIndex(2);
            setScale(d, 125);
            click(d, "恢复本页默认");
            QCOMPARE(d.findChild<QComboBox *>("fontScale")->currentData().toInt(), 100);
            QVERIFY(!d.findChild<QCheckBox *>("rememberWindow")->isChecked());
            click(d, "取消");
        });
        QVERIFY(!QFile::exists(path));
        window.setPage(2);
        settings(window, [&](QDialog &d) {
            for (const QString &invalid : {"0", "-3", "1.25", ""}) {
                setDepth(d, invalid);
                click(d, "确定");
                QVERIFY(d.isVisible());
            }
            setDepth(d, "3");
            d.findChild<QCheckBox *>("rememberWindow")->setChecked(false);
            d.findChild<QComboBox *>("theme")->setCurrentIndex(1);
            setScale(d, 125);
            write(path, R"({"version":42})");
            click(d, "确定");
            QVERIFY(d.isVisible() && d.findChild<QLabel *>("settingsError")->isVisible());
            QCOMPARE(qApp->font().pointSizeF(), 12.);
            QVERIFY(QFile::remove(path));
            click(d, "确定");
        });
        QVERIFY(!store.load().rememberWindow && store.load().dark);
        QCOMPARE(store.load().maxDepth, 3);
        QCOMPARE(qApp->font().pointSizeF(), 15.);
        settings(window, [&](QDialog &d) { setScale(d, 90); d.close(); });
        QCOMPARE(store.load().scale, 125);
        QVERIFY(window.close());
    }

    void rebindAndUndoText() {
        QTemporaryDir dir;
        const auto path = dir.filePath("preferences.json");
        MainWindow window(Initial::Sample, nullptr, path);
        showWindow(window);
        auto *graph = window.findChild<GraphView *>();
        auto *detail = window.findChild<DetailPanel *>();
        settings(window, [&](QDialog &d) {
            selectCommand(d, "edit");
            capture(d, Qt::Key_Escape);
            capture(d, Qt::Key_F4, Qt::ControlModifier);
            capture(d, Qt::Key_F3, Qt::NoModifier, "录入备用");
            auto *search = d.findChild<QLineEdit *>("shortcutSearch");
            search->setText("F4");
            auto *table = d.findChild<QTableWidget *>("shortcutTable");
            QVERIFY(table->isRowHidden(0) && !table->isRowHidden(table->currentRow()));
            search->clear();
            selectCommand(d, "task");
            capture(d, Qt::Key_N, Qt::ControlModifier);
            selectCommand(d, "milestone");
            capture(d, Qt::Key_M, Qt::ControlModifier);
            click(d, "确定");
        });
        QTRY_VERIFY(window.isActiveWindow());
        QVERIFY(graph->accessibleDescription().contains("F4"));
        QTest::keyClick(graph, Qt::Key_F2);
        QVERIFY(!detail->isVisible());
        WorkbenchPresenter sample(Initial::Sample);
        graph->centerOnId("T-PACK");
        QTest::mouseClick(graph->viewport(), Qt::LeftButton, Qt::NoModifier,
            graph->mapFromScene(sample.position("T-PACK") + QPointF(60, 40)));
        QTest::keyClick(graph, Qt::Key_F4, Qt::ControlModifier);
        QTRY_VERIFY(detail->isVisible());
        QTRY_VERIFY(qobject_cast<QLineEdit *>(QApplication::focusWidget()));
        auto *title = qobject_cast<QLineEdit *>(QApplication::focusWidget());
        QVERIFY(title);
        QCOMPARE(title->text(), sample.node("T-PACK")->title);
        auto initial = title->text();
        QTest::keyClicks(title, "Draft");
        QTest::keyClick(title, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(title->text(), initial);
        QTest::keyClick(title, Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(title->text(), QString("Draft"));
        if (QGuiApplication::platformName() == "offscreen") { // Isolate clipboard operations from the desktop.
            QTest::keyClick(title, Qt::Key_A, Qt::ControlModifier);
            QTest::keyClick(title, Qt::Key_C, Qt::ControlModifier);
            QTest::keyClick(title, Qt::Key_End);
            QTest::keyClick(title, Qt::Key_V, Qt::ControlModifier);
            QCOMPARE(title->text(), QString("DraftDraft"));
            QTest::keyClick(title, Qt::Key_Left);
            QCOMPARE(title->cursorPosition(), 9);
            QTest::keyClick(title, Qt::Key_Z, Qt::ControlModifier);
        }
        QVERIFY(!action(window, "undo")->isEnabled());
        auto *dock = window.findChild<QDockWidget *>("detailDock");
        dock->setFloating(true);
        dock->activateWindow();
        title->setFocus();
        QTest::qWait(50);
        auto *notes = detail->findChild<QPlainTextEdit *>();
        notes->setPlainText("未提交的中文备注");
        title->setFocus();
        const auto center = graph->cameraCenter();
        const auto transform = graph->transform();
        modal("设置", [&] { QTest::keyClick(title, Qt::Key_Comma, Qt::ControlModifier); }, [&](QDialog &d) {
            setDepth(d, "1");
            d.findChild<QComboBox *>("theme")->setCurrentIndex(1);
            setScale(d, 110);
            click(d, "确定");
        });
        QCOMPARE(title->text(), QString("Draft"));
        QCOMPARE(notes->toPlainText(), QString("未提交的中文备注"));
        QVERIFY(detail->hasDraft() && dock->isFloating());
        QTRY_VERIFY_WITH_TIMEOUT(title->hasFocus(), 1500);
        QCOMPARE(graph->transform(), transform);
        QVERIFY(QLineF(center, graph->cameraCenter()).length() < 4);
        QVERIFY(!button(*detail, "新建子任务")->isEnabled());
        detail->discard();
        click(*detail, "进入子任务");
        QTRY_VERIFY(!action(window, "task")->isEnabled());
        QVERIFY(action(window, "task")->toolTip().contains("第 2 层"));
        window.activateWindow();
        QTest::qWait(60);
        QTest::keyClick(graph, Qt::Key_N, Qt::ControlModifier);
        QVERIFY(!QApplication::activeModalWidget());
        window.setPage(1);
        QVERIFY(action(window, "task")->isEnabled());
        auto *table = window.findChild<TaskListPanel *>()->findChild<QTableWidget *>();
        table->setCurrentCell(0, 0);
        table->setFocus();
        QTest::keyClick(table, Qt::Key_F3);
        QTRY_VERIFY(qobject_cast<QLineEdit *>(QApplication::focusWidget()));
        const auto camera = graph->transform();
        QTest::keyClick(table, Qt::Key_0, Qt::ControlModifier);
        QCOMPARE(graph->transform(), camera);
        window.setPage(2);
        QVERIFY(!action(window, "task")->isEnabled() && !action(window, "milestone")->isEnabled());
    }


    void conflictDialogAndRetry() {
        QTemporaryDir dir;
        const auto path = dir.filePath("prefs.json");
        PreferenceStore store(path);
        MainWindow window(Initial::Sample, nullptr, path);
        showWindow(window);
        Preferences first, saved;
        Shortcuts::assign(first.shortcuts, "task", {"Ctrl+N", "F3"});
        QVERIFY(store.save({}, first, saved).isEmpty());
        settings(window, [&](QDialog &d) {
            selectCommand(d, "milestone");
            capture(d, Qt::Key_N, Qt::ControlModifier);
            setScale(d, 125);
            click(d, "确定");
            QVERIFY(d.isVisible());
            QCOMPARE(store.load().scale, 100);
            QCOMPARE(qApp->font().pointSizeF(), 12.);
            QCOMPARE(d.findChild<QComboBox *>("fontScale")->currentData().toInt(), 125);
            selectCommand(d, "milestone");
            click(d, "转给当前命令");
            click(d, "确定");
        });
        QCOMPARE(store.load().scale, 125);
        QCOMPARE(action(window, "task")->shortcut(), QKeySequence("F3"));
        QCOMPARE(action(window, "milestone")->shortcut(), QKeySequence("Ctrl+N"));
        settings(window, [&](QDialog &d) {
            selectCommand(d, "settings");
            click(d, "清除主键");
            selectCommand(d, "milestone");
            click(d, "清除主键");
            click(d, "确定");
        });
        QVERIFY(action(window, "settings")->shortcut().isEmpty());
        MainWindow reopened(Initial::Empty, nullptr, path);
        showWindow(reopened);
        QVERIFY(action(reopened, "settings")->shortcut().isEmpty());
        QVERIFY(action(reopened, "milestone")->shortcut().isEmpty());
        settings(reopened, [&](QDialog &d) {
            selectCommand(d, "settings");
            click(d, "恢复本页默认");
            click(d, "取消");
        });
        QVERIFY(action(reopened, "settings")->shortcut().isEmpty());
        settings(reopened, [&](QDialog &d) {
            selectCommand(d, "settings");
            click(d, "恢复本页默认");
            click(d, "确定");
        });
        QCOMPARE(action(reopened, "settings")->shortcut(), QKeySequence("Ctrl+,"));
        QVERIFY(store.load().shortcuts.isEmpty());
    }

    void layoutRoundTrip() {
        QTemporaryDir dir;
        const auto path = dir.filePath("prefs.json");
        PreferenceStore store(path);
        MainWindow window(Initial::Sample, nullptr, path);
        showWindow(window);
        auto *follow = window.findChild<QDockWidget *>("followDock");
        auto *metrics = window.findChild<QDockWidget *>("metricsDock");
        window.resize(1200, 780);
        follow->setFloating(true);
        follow->move(20000, 20000);
        window.setPage(1);
        QVERIFY(!follow->isFloating());
        metrics->show();
        window.setPage(2);
        QVERIFY(!metrics->isVisible());
        follow->hide();
        window.setPage(0);
        QVERIFY(follow->isFloating() && follow->isVisible());
        QVERIFY(QGuiApplication::screenAt(follow->frameGeometry().topLeft()));
        QVERIFY(window.close());
        QVERIFY(!store.load().geometry.isEmpty());
        QCOMPARE(store.load().docks.size(), 3);
        MainWindow next(Initial::Empty, nullptr, path);
        showWindow(next);
        auto *other = next.findChild<QDockWidget *>("followDock");
        QVERIFY(other->isFloating());
        QVERIFY(!next.findChild<QDockWidget *>("detailDock")->isVisible());
        next.setPage(1);
        QVERIFY(!other->isFloating() && next.findChild<QDockWidget *>("metricsDock")->isVisible());
        next.setPage(2);
        QVERIFY(!other->isVisible());
        settings(next, [&](QDialog &d) {
            d.findChild<QCheckBox *>("rememberDocks")->setChecked(false);
            click(d, "确定");
        });
        QVERIFY(!other->isVisible());
        QVERIFY(store.load().docks.isEmpty());
        next.setPage(0);
        QVERIFY(other->isFloating());
        QVERIFY(next.close());
        QVERIFY(store.load().docks.isEmpty());
        MainWindow fresh(Initial::Sample, nullptr, path);
        showWindow(fresh);
        QVERIFY(!fresh.findChild<QDockWidget *>("followDock")->isFloating());
    }

    void layoutWriteFailure() {
        for (bool retry : {false, true}) {
            QTemporaryDir dir;
            const auto path = dir.filePath("prefs.json");
            write(path, R"({"version":1,"scale":110})");
            MainWindow window(Initial::Empty, nullptr, path);
            showWindow(window);
            window.resize(1210, 740);
            QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
            modal("无法保存窗口布局", [&] { QVERIFY(window.close()); }, [&](QDialog &d) {
                QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));
                click(d, retry ? "重试" : "继续退出");
            });
            auto prefs = PreferenceStore(path).load();
            QCOMPARE(!prefs.geometry.isEmpty(), retry);
            QCOMPARE(prefs.scale, 110);
        }
    }

    void createKeysAndScope() {
        QTemporaryDir dir;
        auto path = dir.filePath("prefs.json");
        Preferences keys, saved;
        Shortcuts::assign(keys.shortcuts, "task", {"Ctrl+N", {}});
        Shortcuts::assign(keys.shortcuts, "milestone", {"Ctrl+M", {}});
        Shortcuts::assign(keys.shortcuts, "plan", {"Ctrl+Shift+N", {}});
        QVERIFY(PreferenceStore(path).save({}, keys, saved).isEmpty());
        MainWindow window(Initial::Sample, nullptr, path);
        showWindow(window);
        auto *graph = window.findChild<GraphView *>();
        const auto check = [&](QString title, Qt::Key key, Qt::KeyboardModifiers mods = Qt::ControlModifier) {
            window.activateWindow();
            QTRY_VERIFY(window.isActiveWindow());
            modal(title, [&] { QTest::keyClick(&window, key, mods); }, [](QDialog &dialog) { dialog.reject(); });
        };
        check("新建计划", Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier);
        check("新建任务", Qt::Key_N);
        check("新建任务", Qt::Key_M);
        QTest::keyClick(graph, Qt::Key_F2);
        click(window, "进入子任务");
        check("新建子任务", Qt::Key_N);
        window.setPage(1);
        auto *list = window.findChild<TaskListPanel *>();
        list->findChild<QTableWidget *>()->setCurrentCell(0, 0);
        check("新建任务", Qt::Key_M);
        list->findChild<QComboBox *>()->setCurrentIndex(1);
        check("新建子任务", Qt::Key_M);
        settings(window, [&](QDialog &d) { setDepth(d, "1"); click(d, "确定"); });
        QVERIFY(!action(window, "task")->isEnabled());
        list->findChild<QComboBox *>()->setCurrentIndex(0);
        QVERIFY(action(window, "task")->isEnabled());
        window.setPage(2);
        QTest::keyClick(&window, Qt::Key_N, Qt::ControlModifier);
        QVERIFY(!QApplication::activeModalWidget());
    }

    void appearanceMatrix() {
        QTemporaryDir dir;
        auto path = dir.filePath("prefs.json");
        const auto out = qEnvironmentVariable("ROADMAP_SETTINGS_SCREENSHOTS");
        MainWindow window(Initial::Sample, nullptr, path);
        showWindow(window);
        auto *graph = window.findChild<GraphView *>();
        auto *table = window.findChild<TaskListPanel *>()->findChild<QTableWidget *>();
        auto font = QFontDatabase().families().contains("Microsoft YaHei") ? QString("Microsoft YaHei") : qApp->font().defaultFamily();
        qInfo() << "Font" << font;
        WorkbenchPresenter sample(Initial::Sample);
        graph->centerOnId("T-PACK");
        QTest::mouseClick(graph->viewport(), Qt::LeftButton, Qt::NoModifier,
            graph->mapFromScene(sample.position("T-PACK") + QPointF(60, 40)));
        QTest::keyClick(graph, Qt::Key_F2);
        auto *detail = window.findChild<DetailPanel *>();
        for (auto *field : detail->findChildren<QLineEdit *>()) {
            if (field->accessibleName() == "名称") field->setText("研发平台交付前的多轮中文需求核查与验收准备工作");
            if (field->accessibleName() == "跟进人") field->setText("集成交付与质量保障工作组");
        }
        detail->findChild<QCheckBox *>()->setChecked(true);
        click(*detail, "保存修改");
        window.findChild<QDockWidget *>("detailDock")->hide();
        int cases = 0;
        for (auto size : {QSize(1100, 740), QSize(1440, 900)}) {
            window.resize(size);
            for (int theme : {0, 1}) {
                QImage previous;
                for (int ratio : {90, 100, 110, 125}) {
                    window.setPage(0);
                    auto prefix = QString("%1/%2-%3-%4").arg(out).arg(size.width()).arg(theme).arg(ratio);
                    graph->fitAll();
                    const auto transform = graph->transform();
                    settings(window, [&](QDialog &d) {
                        auto *tabs = d.findChild<QTabWidget *>();
                        tabs->setCurrentIndex(2);
                        auto *fonts = d.findChild<QComboBox *>("fontFamily");
                        fonts->setCurrentIndex(fonts->findData(font));
                        d.findChild<QComboBox *>("theme")->setCurrentIndex(theme);
                        setScale(d, ratio);
                        auto *preview = d.findChild<QLabel *>("fontPreview");
                        QVERIFY(preview->text().contains("Roadmap") && preview->text().contains("发布计划"));
                        if (!out.isEmpty() && ratio == 125) {
                            QVERIFY(d.grab().save(prefix + "-dialog.png"));
                            tabs->setCurrentIndex(3);
                            QVERIFY(d.grab().save(prefix + "-keys.png"));
                        }
                        click(d, "确定");
                    });
                    QTest::qWait(20);
                    QCOMPARE(qApp->font().pointSizeF(), 12. * ratio / 100);
                    QCOMPARE(graph->transform(), transform);
                    QCOMPARE(table->font().pointSizeF(), 10. * ratio / 100);
                    QCOMPARE(table->font().family(), font);
                    for (auto *heading : window.findChildren<QLabel *>()) {
                        if (heading->property("designPoints").toInt() != 32) continue;
                        QCOMPARE(heading->font().pointSizeF(), 32. * ratio / 100);
                        QVERIFY(heading->font().families().contains(font));
                    }
                    auto image = graph->renderCanvas();
                    QVERIFY(!image.isNull());
                    QVERIFY(previous.isNull() || image != previous);
                    previous = image;
                    if (!out.isEmpty() && ratio == 125) QVERIFY(image.save(prefix + "-export.png"));
                    for (int page : {0, 1, 2}) {
                        window.setPage(page);
                        QTest::qWait(20);
                        if (page == 1) {
                            QVERIFY(table->isVisible() && table->rowCount() > 0);
                            QVERIFY(table->rowHeight(0) >= table->fontMetrics().height());
                            QVERIFY(table->item(0, 0)->toolTip().contains("验收准备工作"));
                        }
                        auto snapshot = window.grab();
                        QVERIFY(!snapshot.isNull());
                        if (!out.isEmpty()) QVERIFY(snapshot.save(prefix + "-" + QString::number(page) + ".png"));
                    }
                    ++cases;
                    qInfo() << "Appearance" << size << theme << ratio << window.size();
                }
            }
        }
        QCOMPARE(cases, 16);
    }


    void monitorRestore() {
        QTemporaryDir dir;
        auto path = dir.filePath("prefs.json");
        auto *screen = QGuiApplication::screens().last();
        const auto area = screen->availableGeometry();
        MainWindow first(Initial::Sample, nullptr, path);
        showWindow(first);
        first.resize(1180, 750);
        first.move(area.topLeft() + QPoint(60, 40));
        auto *dock = first.findChild<QDockWidget *>("followDock");
        dock->setFloating(true);
        dock->move(area.topLeft() + QPoint(100, 80));
        QTest::qWait(100);
        QVERIFY(first.close());
        MainWindow second(Initial::Sample, nullptr, path);
        showWindow(second);
        auto *restored = second.findChild<QDockWidget *>("followDock");
        QVERIFY(restored->isFloating());
        if (area.width() > 1200) {
            QCOMPARE(second.size(), QSize(1180, 750));
            QVERIFY(area.contains(second.frameGeometry().center()));
            QVERIFY(area.contains(restored->frameGeometry().center()));
        }
        second.showMaximized();
        QTest::qWait(100);
        QVERIFY(second.close());
        MainWindow third(Initial::Sample, nullptr, path);
        showWindow(third);
        QVERIFY(third.isMaximized());
        third.showNormal();
        third.move(30000, 30000);
        third.findChild<QDockWidget *>("followDock")->move(-30000, -30000);
        QTest::qWait(100);
        QVERIFY(third.close());
        MainWindow last(Initial::Sample, nullptr, path);
        showWindow(last);
        QVERIFY(QGuiApplication::screenAt(last.frameGeometry().topLeft()));
        QVERIFY(QGuiApplication::screenAt(last.findChild<QDockWidget *>("followDock")->frameGeometry().topLeft()));
    }

    void themeAndRecovery() {
        QTemporaryDir dir;
        const auto path = dir.filePath("prefs.json");
        write(path, R"({"version":1,"font":"NoRoadmapFont99","shortcuts":{"task":["Ctrl+S","F4"],"save":false}})");
        PreferenceStore store(path);
        auto keys = store.load().shortcuts;
        MainWindow window(Initial::Sample, nullptr, path);
        modal("工作台偏好", [&] { window.show(); }, [&](QDialog &d) {
            QString message;
            for (auto *label : d.findChildren<QLabel *>()) message += label->text();
            QVERIFY(message.contains("NoRoadmapFont99") && message.contains("保存画布"));
            click(d, "取消");
        });
        auto *save = action(window, "save");
        QVERIFY(save->isEnabled() && save->shortcut().isEmpty());
        QCOMPARE(action(window, "task")->shortcut(), QKeySequence("Ctrl+S"));
        QAction *light = nullptr, *dark = nullptr;
        for (auto *item : window.actions()) {
            if (item->text() == "浅色") light = item;
            if (item->text() == "深色") dark = item;
        }
        QVERIFY(light && dark && light->isChecked());
        QPushButton *toolbar = nullptr;
        for (auto *b : window.findChildren<QPushButton *>())
            if (b->accessibleName() == "切换深色") toolbar = b;
        QVERIFY(toolbar);
        toolbar->click();
        QVERIFY(dark->isChecked() && store.load().dark);
        QCOMPARE(store.load().font, QString("NoRoadmapFont99"));
        QVERIFY(store.load().shortcuts == keys);
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
        modal("无法保存主题", [&] { light->trigger(); }, [](QDialog &d) { click(d, "确定"); });
        QVERIFY(dark->isChecked() && store.load().dark);
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));
        light->trigger();
        QVERIFY(!store.load().dark);
        window.resize(1250, 800);
        QVERIFY(window.close());
        QVERIFY(store.load().shortcuts == keys);

        // Exercise the same family disappearing and returning without installing system fonts.
        const auto file = qEnvironmentVariable("ROADMAP_SETTINGS_TEST_FONT");
        if (file.isEmpty()) return;
        int handle = QFontDatabase::addApplicationFont(file);
        QVERIFY(handle >= 0);
        auto family = QFontDatabase::applicationFontFamilies(handle).value(0);
        QVERIFY(!family.isEmpty());
        QVERIFY(QFontDatabase::removeApplicationFont(handle));
        QVERIFY(!QFontDatabase().families().contains(family));
        Preferences font, saved;
        font.font = family;
        QVERIFY(store.save(store.load(), font, saved).isEmpty());
        {
            MainWindow missing(Initial::Empty, nullptr, path);
            modal("工作台偏好", [&] { missing.show(); }, [](QDialog &d) { click(d, "确定"); });
            QVERIFY(appFont(12).family() != family);
            settings(missing, [&](QDialog &d) {
                setDepth(d, "2");
                click(d, "确定");
            });
            QCOMPARE(store.load().font, family);
            QVERIFY(missing.close());
        }
        handle = QFontDatabase::addApplicationFont(file);
        QVERIFY(handle >= 0);
        {
            MainWindow available(Initial::Empty, nullptr, path);
            QCOMPARE(appFont(12).family(), family);
            qInfo() << "Restored font" << family;
        }
        QVERIFY(QFontDatabase::removeApplicationFont(handle));
    }

    void startupAndRepair() {
        QTemporaryDir dir;
        auto path = dir.filePath("prefs.json");
        write(path, R"({"version":1,"shortcuts":{"task":["F4","F7"],"milestone":["F4","F8"]}})");
        MainWindow window(Initial::Sample, nullptr, path);
        modal("工作台偏好", [&] { window.show(); }, [&](QDialog &d) { click(d, "取消"); });
        QCOMPARE(action(window, "task")->shortcut(), QKeySequence("F7"));
        QCOMPARE(action(window, "milestone")->shortcut(), QKeySequence("F8"));
        settings(window, [&](QDialog &d) {
            selectCommand(d, "milestone");
            click(d, "清除主键");
            click(d, "确定");
        });
        MainWindow reopened(Initial::Sample, nullptr, path);
        showWindow(reopened);
        QCOMPARE(action(reopened, "task")->shortcut(), QKeySequence("F4"));
        QCOMPARE(action(reopened, "milestone")->shortcut(), QKeySequence("F8"));
    }


    void independentProcesses() {
        const auto role = qEnvironmentVariable("ROADMAP_PREFERENCE_TEST_WRITER");
        if (!role.isEmpty()) {
            PreferenceStore store("preferences.json");
            auto initial = store.load();
            auto next = initial;
            write(role + ".ready", "ready");
            QTRY_VERIFY_WITH_TIMEOUT(QFile::exists("go"), 6000);
            if (role == "a") next.maxDepth = 5;
            else next.scale = 110;
            Preferences saved;
            QVERIFY(store.save(initial, next, saved).isEmpty());
            return;
        }
        QTemporaryDir dir;
        QProcess writers[2];
        for (int i = 0; i < 2; ++i) {
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("ROADMAP_PREFERENCE_TEST_WRITER", i ? "b" : "a");
            env.insert("QT_QPA_PLATFORM", "offscreen");
            writers[i].setWorkingDirectory(dir.path());
            writers[i].setProcessEnvironment(env);
            writers[i].start(QCoreApplication::applicationFilePath(), QStringList{"independentProcesses"});
        }
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dir.filePath("a.ready")) && QFile::exists(dir.filePath("b.ready")), 6000);
        write(dir.filePath("go"), "start");
        for (auto &writer : writers) {
            QVERIFY(writer.state() == QProcess::NotRunning || writer.waitForFinished(8000));
            QCOMPARE(writer.exitCode(), 0);
        }
        const auto result = PreferenceStore(dir.filePath("preferences.json")).load();
        QVERIFY(result.maxDepth == 5 && result.scale == 110);
    }

    void singleKeyTransfer() {
        MainWindow window(Initial::Sample);
        showWindow(window);
        settings(window, [&](QDialog &d) {
            selectCommand(d, "task");
            const auto takeKey = [&](const QString &answer) {
                modal("快捷键已占用", [&] {
                    QTimer::singleShot(0, &d, [] {
                        auto *capture = QApplication::activeModalWidget();
                        QTest::keyClick(capture, Qt::Key_F2);
                    });
                    click(d, "录入主键");
                }, [&](QDialog &box) { click(box, answer); });
            };
            takeKey("保留原绑定");
            auto *table = d.findChild<QTableWidget *>("shortcutTable");
            QCOMPARE(table->item(table->currentRow(), 1)->text(), QString("—"));
            takeKey("转给当前命令");
            QCOMPARE(table->item(table->currentRow(), 1)->text(), QString("F2"));
            selectCommand(d, "edit");
            modal("快捷键已占用", [&] { click(d, "恢复单项"); }, [](QDialog &box) { click(box, "转给当前命令"); });
            click(d, "确定");
        });
        QVERIFY(action(window, "task")->shortcut().isEmpty());
        QVERIFY(window.findChild<GraphView *>()->accessibleDescription().contains("F2"));
    }

    void layoutChangesAfterNewGeneration() {
        QTemporaryDir dir;
        auto path = dir.filePath("prefs.json");
        PreferenceStore store(path);
        Preferences current, saved;
        MainWindow old(Initial::Sample, nullptr, path);
        showWindow(old);
        auto *dock = old.findChild<QDockWidget *>("followDock");
        dock->setFloating(true);
        old.resize(1200, 800);
        const auto cycle = [&] {
            auto off = current;
            off.rememberWindow = off.rememberDocks = false;
            QVERIFY(store.save(current, off, saved).isEmpty());
            QVERIFY(store.save(saved, current, current).isEmpty());
        };
        cycle();
        settings(old, [](QDialog &d) { click(d, "确定"); });
        QVERIFY(dock->isFloating());
        QTest::qWait(50);
        QVERIFY(old.close());
        QVERIFY(store.load().geometry.isEmpty());
        QVERIFY(store.load().docks.isEmpty());
        MainWindow next(Initial::Sample, nullptr, path);
        showWindow(next);
        cycle();
        settings(next, [](QDialog &d) { click(d, "确定"); });
        next.resize(1230, 820);
        next.findChild<QDockWidget *>("followDock")->setFloating(true);
        QVERIFY(next.close());
        QVERIFY(!store.load().geometry.isEmpty());
        QVERIFY(!store.load().docks.isEmpty());
    }


    void limitSurvivesReset() {
        QTemporaryDir dir;
        const auto path = dir.filePath("prefs.json");
        MainWindow window(Initial::Empty, nullptr, path);
        showWindow(window);
        settings(window, [&](QDialog &d) {
            setDepth(d, "1");
            click(d, "确定");
        });
        QAction *reset = nullptr;
        for (auto *item : window.actions()) if (item->text() == "重置示例") reset = item;
        QVERIFY(reset);
        modal("重置示例", [&] { reset->trigger(); }, [](QDialog &d) { click(d, "确认重置"); });
        auto *graph = window.findChild<GraphView *>();
        QVERIFY(action(window, "task")->isEnabled());
        QTest::keyClick(graph, Qt::Key_F2);
        auto *detail = window.findChild<DetailPanel *>();
        QVERIFY(!button(*detail, "新建子任务")->isEnabled());
        click(*detail, "进入子任务");
        QCOMPARE(graph->nodeCount(), 0);
        QVERIFY(!action(window, "task")->isEnabled());
        QVERIFY(!action(window, "milestone")->isEnabled());
        settings(window, [&](QDialog &d) {
            setDepth(d, "2");
            click(d, "确定");
        });
        QVERIFY(action(window, "task")->isEnabled());
        QVERIFY(window.close());
    }

};
QTEST_MAIN(SettingsTest)
#include "settings.moc"
