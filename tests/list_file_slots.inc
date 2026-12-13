    Q_SLOT void listFoldsAreWrittenOnlyOnSaveAndSaveAs() {
        QTemporaryDir dir;
        const auto original = dir.filePath("original.json");
        const auto copy = dir.filePath("copy.json");
        const auto parent = QStringLiteral("发布准备");
        const auto child = QStringLiteral("核对交付清单");
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        canvasFileDialog(window, true, original);
        QFile file(original);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto bytes = file.readAll();
        file.close();
        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        QVERIFY(table);
        clickListArrow(*table, parent);
        QCOMPARE(rowFor(*table, child), -1);
        QTimer guard;
        connect(&guard, &QTimer::timeout, &guard, [] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                dialog->reject();
                QFAIL("Folding alone should not prompt to save");
            }
        });
        guard.start(10);
        QVERIFY(window.close());
        guard.stop();
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), bytes);
        file.close();

        MainWindow restored;
        show(restored);
        table = restored.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        const auto reopen = [&](const QString &path) {
            canvasFileDialog(restored, false, path);
            click(restored, QStringLiteral("任务清单"));
        };
        reopen(original);
        QVERIFY(rowFor(*table, child) >= 0);
        clickListArrow(*table, parent);
        triggerCommand(restored, QKeySequence::Save);
        clickListArrow(*table, parent);
        withDialog<QFileDialog>(QStringLiteral("保存画布"), [&] {
            clickFileAction(restored, QStringLiteral("画布另存为…"));
        }, [&](QFileDialog &dialog) { choosePath(dialog, copy); });
        reopen(original);
        QCOMPARE(rowFor(*table, child), -1);
        reopen(copy);
        QVERIFY(rowFor(*table, child) >= 0);
        QVERIFY(restored.close());
    }

    Q_SLOT void resettingTheSampleClearsItsListFoldsAndFilter() {
        MainWindow window(WorkbenchPresenter::InitialContent::Sample);
        show(window);
        click(window, QStringLiteral("任务清单"));
        auto *list = window.findChild<TaskListPanel *>();
        auto *table = list->findChild<QAbstractItemView *>();
        auto *filter = list->findChild<QCheckBox *>();
        QVERIFY(table && filter);
        clickListArrow(*table, QStringLiteral("发布准备"));
        filter->click();
        QVERIFY(filter->isChecked());
        withDialog(QStringLiteral("重置示例"), [&] {
            clickFileAction(window, QStringLiteral("重置示例"));
        }, [](QDialog &dialog) { click(dialog, QStringLiteral("确认重置")); });
        click(window, QStringLiteral("任务清单"));
        QVERIFY(!filter->isChecked());
        QVERIFY(rowFor(*table, QStringLiteral("核对交付清单")) >= 0);
    }

    Q_SLOT void invalidListFoldsKeepTheDraftViewAndSavePath() {
        QTemporaryDir dir;
        const auto path = dir.filePath("current.json");
        QFile candidate(dir.filePath("invalid.json"));
        ReleaseTasks tasks;
        tasks.populate();
        QVERIFY2(tasks.project.save(path, true, {}, {}, &tasks.error), qPrintable(tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        QFile original(path);
        QVERIFY(original.open(QIODevice::ReadOnly));
        const auto bytes = original.readAll();
        original.close();
        auto root = QJsonDocument::fromJson(bytes).object();
        auto view = root.value("view").toObject();

        click(window, QStringLiteral("任务清单"));
        auto *table = window.findChild<TaskListPanel *>()->findChild<QAbstractItemView *>();
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(table && title);
        const auto child = QStringLiteral("页面设计");
        selectRow(*table, child);
        title->setText("Pending");
        clickListArrow(*table, QStringLiteral("软件开发"));

        QString error;
        QTimer notice;
        connect(&notice, &QTimer::timeout, &notice, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || qobject_cast<QFileDialog *>(dialog)) return;
            if (dialog->windowTitle() == QStringLiteral("无法打开画布"))
                error = dialog->findChild<QLabel *>()->text();
            dialog->reject();
        });
        const QJsonArray parent{tasks.development};
        for (const auto &bad : {QJsonObject{{"unknown", parent}}, QJsonObject{{tasks.plan, QJsonArray{"missing"}}},
                                QJsonObject{{tasks.platform, parent}}}) {
            view["listFolds"] = bad;
            root["view"] = view;
            const auto invalid = QJsonDocument(root).toJson();
            QVERIFY(candidate.open(QIODevice::WriteOnly));
            QCOMPARE(candidate.write(invalid), qint64(invalid.size()));
            candidate.close();
            error.clear();
            notice.start(10);
            canvasFileDialog(window, false, candidate.fileName());
            notice.stop();
            QVERIFY2(error.contains(QStringLiteral("折叠")), qPrintable(error));
            QVERIFY(title->isVisible() && window.findChild<DetailPanel *>()->hasDraft());
            QCOMPARE(title->text(), QStringLiteral("Pending"));
            QVERIFY(table->isVisible());
            QCOMPARE(rowFor(*table, child), -1);
            QVERIFY(candidate.open(QIODevice::ReadOnly));
            QCOMPARE(candidate.readAll(), invalid);
            candidate.close();
        }
        QVERIFY(original.open(QIODevice::ReadOnly));
        QCOMPARE(original.readAll(), bytes);
        original.close();
        triggerCommand(window, QKeySequence::Save);
        canvasFileDialog(window, false, path);
        click(window, QStringLiteral("任务清单"));
        clickListArrow(*table, QStringLiteral("软件开发"));
        QVERIFY(rowFor(*table, QStringLiteral("Pending")) >= 0);
    }

    Q_SLOT void savingDuringMilestoneFilteringRestoresOnlyNormalPlanFolds() {
        ReleaseTasks tasks;
        tasks.populate();
        QVERIFY(!tasks.project.createPlan(QStringLiteral("空计划"), &tasks.error).isEmpty());
        QTemporaryDir dir;
        const auto path = dir.filePath("tasks.json");
        const auto copy = dir.filePath("filtered.json");
        QVERIFY2(tasks.project.save(path, true, {}, {}, &tasks.error), qPrintable(tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        click(window, QStringLiteral("任务清单"));
        auto *list = window.findChild<TaskListPanel *>();
        auto *table = list->findChild<QAbstractItemView *>();
        auto *filter = list->findChild<QCheckBox *>();
        QVERIFY(table && filter);
        const auto development = QStringLiteral("软件开发");
        clickListArrow(*table, QStringLiteral("后端开发"), 1);
        clickListArrow(*table, development);
        QTest::keyClick(filter, Qt::Key_Space);
        clickListArrow(*table, QStringLiteral("前端开发"), 1);
        QCOMPARE(rowFor(*table, QStringLiteral("前端验收")), -1);
        QVERIFY(rowFor(*table, QStringLiteral("后端验收")) >= 0);
        withDialog<QFileDialog>(QStringLiteral("保存画布"), [&] {
            clickFileAction(window, QStringLiteral("画布另存为…"));
        }, [&](QFileDialog &dialog) { choosePath(dialog, copy); });

        canvasFileDialog(window, false, copy);
        click(window, QStringLiteral("任务清单"));
        QVERIFY(!filter->isChecked());
        QCOMPARE(table->model()->rowCount(), 3);
        clickListArrow(*table, development);
        QVERIFY(rowFor(*table, QStringLiteral("前端验收")) >= 0);
        QCOMPARE(rowFor(*table, QStringLiteral("后端验收")), -1);
        QTest::keyClick(filter, Qt::Key_Space);
        QCOMPARE(table->model()->rowCount(), 5);
        QTest::keyClick(filter, Qt::Key_Space);
        click(window, QStringLiteral("平台计划"));
        QCOMPARE(rowFor(*table, QStringLiteral("平台计划 / 软件开发 / 联调")), 1);
        click(window, QStringLiteral("空计划"));
        QCOMPARE(table->model()->rowCount(), 0);
    }
