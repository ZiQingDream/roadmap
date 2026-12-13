    struct ReleaseTasks {
        Project project;
        QString error;
        QString plan, development, testing, frontend, backend, design, frontMilestone, frontIntegration;
        QString backIntegration, api, backMilestone, validation, platform, platformDevelopment, platformIntegration;

        void populate() {
            if (plan.isEmpty()) plan = project.createPlan(QStringLiteral("发布计划"), &error);
            const auto add = [&](const QString &title, const QString &parent = {}, bool milestone = false) {
                return project.createNode(title, milestone ? "milestone" : "task", plan, parent,
                                          parent.isEmpty() ? plan : parent, {}, &error);
            };
            development = add(QStringLiteral("软件开发"));
            testing = add(QStringLiteral("软件测试"));
            frontend = add(QStringLiteral("前端开发"), development);
            backend = add(QStringLiteral("后端开发"), development);
            design = add(QStringLiteral("页面设计"), frontend);
            frontMilestone = add(QStringLiteral("前端验收"), frontend, true);
            frontIntegration = add(QStringLiteral("联调"), frontend);
            backIntegration = add(QStringLiteral("联调"), backend);
            api = add(QStringLiteral("接口实现"), backend);
            backMilestone = add(QStringLiteral("后端验收"), backend, true);
            validation = add(QStringLiteral("系统验证"), testing);
            for (const auto &id : {design, frontMilestone, backIntegration})
                QCOMPARE(project.setStatus(id, "done", false, nullptr, &error), Project::StatusResult::Ok);
            platform = project.createPlan(QStringLiteral("平台计划"), &error);
            platformDevelopment = project.createNode(QStringLiteral("软件开发"), "task", platform, {}, platform, {}, &error);
            platformIntegration = project.createNode(QStringLiteral("联调"), "task", platform, platformDevelopment,
                                                     platformDevelopment, {}, &error);
            QVERIFY2(error.isEmpty(), qPrintable(error));
        }
    };

    Q_SLOT void taskListKeepsInterleavedBranchesTogether() {
        ReleaseTasks tasks;
        TaskListPanel list(&tasks.project);
        list.sync();
        list.show();
        auto *table = list.findChild<QAbstractItemView *>();
        QVERIFY(table);
        QCOMPARE(table->model()->rowCount(), 0);
        tasks.plan = tasks.project.createPlan(QStringLiteral("发布计划"), &tasks.error);
        list.sync();
        QCOMPARE(table->model()->rowCount(), 0);
        tasks.populate();
        list.sync();
        const QStringList expected = {QStringLiteral("软件开发"), QStringLiteral("前端开发"), QStringLiteral("页面设计"),
                                      QStringLiteral("前端验收"), QStringLiteral("联调"), QStringLiteral("后端开发"),
                                      QStringLiteral("联调"), QStringLiteral("接口实现"), QStringLiteral("后端验收"),
                                      QStringLiteral("软件测试"), QStringLiteral("系统验证")};
        QCOMPARE(table->model()->rowCount(), expected.size());
        for (int i = 0; i < expected.size(); ++i)
            QCOMPARE(table->model()->index(i, 0).data().toString(), expected.at(i));
        connect(&list, &TaskListPanel::openRequested, &tasks.project, &Project::inspectTask);
        selectRow(*table, QStringLiteral("发布计划 / 软件开发 / 前端开发 / 联调"));
        QCOMPARE(tasks.project.inspectedId(), tasks.frontIntegration);
        selectRow(*table, QStringLiteral("发布计划 / 软件开发 / 后端开发 / 联调"));
        QCOMPARE(tasks.project.inspectedId(), tasks.backIntegration);
        tasks.project.setScope(tasks.platform);
        list.sync();
        QCOMPARE(table->model()->rowCount(), 2);
        QCOMPARE(rowFor(*table, QStringLiteral("平台计划 / 软件开发 / 联调")), 1);
    }

    Q_SLOT void taskListShowsLeafProgressEvenForMilestoneParents() {
        ReleaseTasks tasks;
        tasks.populate();
        Project::Edit edit;
        edit.title = QStringLiteral("软件开发");
        edit.milestone = true;
        auto &project = tasks.project;
        QString error;
        QVERIFY2(project.editNode(tasks.development, edit, &error), qPrintable(error));
        project.setCanvas(tasks.frontend);
        TaskListPanel list(&project);
        connect(&project, &Project::changed, &list, &TaskListPanel::sync);
        list.sync();
        list.show();
        auto *table = list.findChild<QAbstractItemView *>();
        QVERIFY(table);
        const auto progress = [&](const QString &title) {
            return table->model()->index(rowFor(*table, title), 0).data(Qt::AccessibleDescriptionRole).toString();
        };
        QCOMPARE(progress(edit.title), QStringLiteral("3/6"));
        QCOMPARE(project.setStatus(tasks.design, "todo", false, nullptr, &error), Project::StatusResult::Ok);
        QCOMPARE(progress(edit.title), QStringLiteral("2/6"));
        QCOMPARE(project.setStatus(tasks.design, "done", false, nullptr, &error), Project::StatusResult::Ok);
        QCOMPARE(progress(edit.title), QStringLiteral("3/6"));
        QVERIFY(!project.createNode("New", "task", tasks.plan, tasks.frontend, tasks.frontend, {}, &error).isEmpty());
        QCOMPARE(progress(edit.title), QStringLiteral("3/7"));
        QVERIFY(project.undo(&error));
        QCOMPARE(progress(edit.title), QStringLiteral("3/6"));
        auto *scope = list.findChild<QComboBox *>();
        QVERIFY(scope);
        choose(*scope, QStringLiteral("当前分支"));
        QCOMPARE(table->model()->rowCount(), 4);
        QCOMPARE(rowFor(*table, QStringLiteral("发布计划 / 软件开发 / 前端开发")), 0);
        QCOMPARE(progress(QStringLiteral("前端开发")), QStringLiteral("2/3"));
        QVERIFY(progress(QStringLiteral("页面设计")).isEmpty());
        choose(*scope, QStringLiteral("整个计划"));
        QCOMPARE(rowFor(*table, QStringLiteral("发布计划 / 软件开发 / 前端开发")), 1);
        QCOMPARE(progress(edit.title), QStringLiteral("3/6"));
    }

    Q_SLOT void deepTaskListAllowsColumnResizingAndScrolling() {
        Project project;
        QString error;
        const auto plan = project.createPlan(QStringLiteral("发布计划"), &error);
        QString parent, branch;
        QString path = QStringLiteral("发布计划");
        for (int i = 1; i <= 7; ++i) {
            const auto title = QStringLiteral("第%1层很长的任务名称，悬停可查看完整路径").arg(i);
            path += QStringLiteral(" / ") + title;
            parent = project.createNode(title, "task", plan, parent, parent.isEmpty() ? plan : parent, {}, &error);
            QVERIFY2(!parent.isEmpty(), qPrintable(error));
            if (i == 6) branch = parent;
        }
        project.setCanvas(branch);
        TaskListPanel list(&project);
        list.resize(560, 420);
        list.sync();
        list.show();
        auto *table = list.findChild<QAbstractItemView *>();
        QVERIFY(table);
        QCOMPARE(table->model()->columnCount(), 6);
        QCOMPARE(rowFor(*table, path), 6);
        QHeaderView *header = nullptr;
        for (auto *candidate : table->findChildren<QHeaderView *>())
            if (candidate->orientation() == Qt::Horizontal) header = candidate;
        QVERIFY(header);
        QTRY_VERIFY(table->horizontalScrollBar()->isVisible());
        QCOMPARE(header->sectionResizeMode(0), QHeaderView::Interactive);
        header->resizeSection(0, 100);
        const auto deepWidth = header->sectionSize(0);
        QVERIFY(deepWidth >= 270);
        header->resizeSection(0, deepWidth + 80);
        QCOMPARE(header->sectionSize(0), deepWidth + 80);
        QApplication::processEvents();
        table->horizontalScrollBar()->setValue(table->horizontalScrollBar()->maximum());
        QVERIFY(table->viewport()->rect().contains(table->visualRect(table->model()->index(0, 5)).center()));
        auto *scope = list.findChild<QComboBox *>();
        QVERIFY(scope);
        choose(*scope, QStringLiteral("当前分支"));
        QCOMPARE(rowFor(*table, path), 1);
        header->resizeSection(0, 100);
        QVERIFY(header->sectionSize(0) >= 150);
        QCOMPARE(deepWidth - header->sectionSize(0), 100);
    }

    Q_SLOT void browsingParentsKeepsTheListPosition() {
        ReleaseTasks tasks;
        tasks.populate();
        TaskListPanel list(&tasks.project);
        list.resize(440, 240);
        list.sync();
        list.show();
        auto *table = list.findChild<QAbstractItemView *>();
        QVERIFY(table);
        auto *vertical = table->verticalScrollBar();
        auto *horizontal = table->horizontalScrollBar();
        QTRY_VERIFY(vertical->maximum() > 0 && horizontal->maximum() > 0);
        vertical->setValue(vertical->maximum());
        horizontal->setValue(horizontal->maximum());
        const QPoint end(horizontal->value(), vertical->value());
        tasks.project.inspectTask(tasks.development);
        list.updateSelection();
        QCOMPARE(QPoint(horizontal->value(), vertical->value()), end);
        list.sync();
        QApplication::processEvents();
        QCOMPARE(QPoint(horizontal->value(), vertical->value()), end);
    }

    static void clickListArrow(QAbstractItemView &table, const QString &titleOrPath, int depth = 0) {
        const int row = rowFor(table, titleOrPath);
        QVERIFY2(row >= 0, qPrintable(titleOrPath));
        const auto index = table.model()->index(row, 0);
        table.scrollTo(index);
        const auto cell = table.visualRect(index);
        const QPoint arrow(cell.left() + 14 + 20 * depth, cell.center().y());
        QVERIFY(table.viewport()->rect().contains(arrow));
        QTest::mouseClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, arrow);
    }

    Q_SLOT void taskListArrowsPreserveNestedFoldsAndSelection() {
        ReleaseTasks tasks;
        tasks.populate();
        TaskListPanel list(&tasks.project);
        connect(&list, &TaskListPanel::openRequested, &tasks.project, &Project::inspectTask);
        list.sync();
        list.show();
        auto *table = list.findChild<QAbstractItemView *>();
        QVERIFY(table);
        const auto undo = tasks.project.undoText();
        selectRow(*table, QStringLiteral("页面设计"));
        clickListArrow(*table, QStringLiteral("后端开发"), 1);
        QCOMPARE(table->model()->rowCount(), 8);
        QCOMPARE(tasks.project.inspectedId(), tasks.design);
        clickListArrow(*table, QStringLiteral("软件开发"));
        QCOMPARE(table->model()->rowCount(), 3);
        QCOMPARE(tasks.project.inspectedId(), tasks.design);
        QVERIFY(table->selectionModel()->selectedRows().isEmpty());
        QCOMPARE(table->model()->index(0, 0).data(Qt::AccessibleDescriptionRole).toString(), QStringLiteral("3/6"));
        clickListArrow(*table, QStringLiteral("软件开发"));
        QCOMPARE(table->model()->rowCount(), 8);
        QCOMPARE(table->currentIndex().data().toString(), QStringLiteral("页面设计"));
        QCOMPARE(rowFor(*table, QStringLiteral("接口实现")), -1);
        QCOMPARE(tasks.project.undoText(), undo);
    }

    Q_SLOT void bulkFoldingRespectsScopePlanAndHiddenDescendants() {
        ReleaseTasks tasks;
        tasks.populate();
        auto &project = tasks.project;
        project.setCanvas(tasks.development);
        TaskListPanel list(&project);
        connect(&project, &Project::changed, &list, &TaskListPanel::sync);
        list.sync();
        list.show();
        auto *table = list.findChild<QAbstractItemView *>();
        auto *scope = list.findChild<QComboBox *>();
        QVERIFY(table && scope);
        clickListArrow(*table, QStringLiteral("软件开发"));
        click(list, QStringLiteral("全部折叠"));
        QCOMPARE(table->model()->rowCount(), 2);
        clickListArrow(*table, QStringLiteral("软件开发"));
        QCOMPARE(table->model()->rowCount(), 4);
        click(list, QStringLiteral("全部展开"));
        QCOMPARE(table->model()->rowCount(), 11);
        clickListArrow(*table, QStringLiteral("软件测试"));
        choose(*scope, QStringLiteral("当前分支"));
        click(list, QStringLiteral("全部折叠"));
        QCOMPARE(table->model()->rowCount(), 1);
        choose(*scope, QStringLiteral("整个计划"));
        QCOMPARE(table->model()->rowCount(), 2);
        project.setScope(tasks.platform);
        QCOMPARE(table->model()->rowCount(), 2);
        QCOMPARE(rowFor(*table, QStringLiteral("平台计划 / 软件开发 / 联调")), 1);
        project.setScope(tasks.plan);
        QCOMPARE(table->model()->rowCount(), 2);
        Project::Edit edit;
        edit.title = QStringLiteral("重命名的开发");
        QString error;
        QVERIFY(project.editNode(tasks.development, edit, &error));
        QCOMPARE(table->model()->rowCount(), 2);
        clickListArrow(*table, edit.title);
        QCOMPARE(table->model()->rowCount(), 4);
        choose(*scope, QStringLiteral("当前分支"));
        click(list, QStringLiteral("全部展开"));
        choose(*scope, QStringLiteral("整个计划"));
        QCOMPARE(table->model()->rowCount(), 10);
        QCOMPARE(rowFor(*table, QStringLiteral("系统验证")), -1);
    }

    Q_SLOT void listArrowKeysNavigateOnlyWithinScopeAndEditingKeepsFolds() {
        MainWindow window(Project::InitialContent::Sample);
        show(window);
        click(window, QStringLiteral("任务清单"));
        auto *list = window.findChild<TaskListPanel *>();
        auto *table = list->findChild<QAbstractItemView *>();
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(table && title);
        const auto parent = QStringLiteral("发布准备");
        const auto child = QStringLiteral("核对交付清单");
        selectRow(*table, child);
        QCOMPARE(title->text(), child);
        QTRY_VERIFY(table->hasFocus());
        QTest::keyClick(table, Qt::Key_Left);
        QCOMPARE(title->text(), parent);
        QCOMPARE(table->currentIndex().data().toString(), parent);
        QTest::keyClick(table, Qt::Key_Left);
        QCOMPARE(rowFor(*table, child), -1);
        QTest::keyClick(table, Qt::Key_Left);
        QCOMPARE(title->text(), parent);
        QTest::keyClick(table, Qt::Key_F2);
        QTRY_VERIFY(title->hasFocus());
        QTest::keyClick(title, Qt::Key_Home);
        QTest::keyClick(title, Qt::Key_Right);
        QCOMPARE(title->cursorPosition(), 1);
        QCOMPARE(rowFor(*table, child), -1);
        click(window, QStringLiteral("画布"));
        click(window, QStringLiteral("任务清单"));
        QCOMPARE(rowFor(*table, child), -1);
        selectRow(*table, parent);
        QTest::mouseDClick(table->viewport(), Qt::LeftButton, Qt::NoModifier,
                           table->visualRect(table->currentIndex()).center());
        QTRY_VERIFY(title->hasFocus());
        QCOMPARE(rowFor(*table, child), -1);
        selectRow(*table, parent);
        QTest::keyClick(table, Qt::Key_Right);
        QVERIFY(rowFor(*table, child) >= 0);
        QCOMPARE(title->text(), parent);
    }

    Q_SLOT void hidingADraftKeepsTheInspectorAndRestoresTheRow() {
        ReleaseTasks tasks;
        tasks.populate();
        tasks.project.setCanvas(tasks.frontend);
        QTemporaryDir directory;
        const auto path = directory.filePath("list.json");
        QVERIFY2(CanvasFile::save(path, tasks.project, {}, &tasks.error), qPrintable(tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        click(window, QStringLiteral("任务清单"));
        auto *list = window.findChild<TaskListPanel *>();
        auto *table = list->findChild<QAbstractItemView *>();
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        auto *detail = window.findChild<DetailPanel *>();
        auto *scope = list->findChild<QComboBox *>();
        QVERIFY(table && title && detail && scope);
        const auto front = QStringLiteral("前端开发");
        const auto integration = QStringLiteral("发布计划 / 软件开发 / 前端开发 / 联调");
        selectRow(*table, integration);
        title->setText("Pending");
        QTimer guard;
        connect(&guard, &QTimer::timeout, this, [] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                dialog->reject();
                QFAIL("Hiding a task should not prompt to leave the inspector");
            }
        });
        guard.start(10);
        clickListArrow(*table, QStringLiteral("软件开发"));
        QCOMPARE(rowFor(*table, integration), -1);
        QVERIFY(title->isVisible() && detail->hasDraft());
        QCOMPARE(title->text(), QStringLiteral("Pending"));
        clickListArrow(*table, QStringLiteral("软件开发"));
        QCOMPARE(table->selectionModel()->selectedRows().size(), 1);
        QCOMPARE(table->currentIndex().data(Qt::ToolTipRole).toString(), integration);
        QCOMPARE(title->text(), QStringLiteral("Pending"));
        QVERIFY(detail->hasDraft());
        guard.stop();
        click(*detail, QStringLiteral("取消"));
        choose(*scope, QStringLiteral("当前分支"));
        selectRow(*table, front);
        QTest::keyClick(table, Qt::Key_Left);
        QCOMPARE(table->model()->rowCount(), 1);
        QTest::keyClick(table, Qt::Key_Left);
        QCOMPARE(title->text(), front);
        QCOMPARE(table->currentIndex().row(), 0);
    }

    Q_SLOT void editHiddenLeafAndFilteredAncestorWithoutChangingProgressScope() {
        ReleaseTasks tasks;
        tasks.populate();
        QTemporaryDir directory;
        const auto path = directory.filePath("leaf.json");
        QVERIFY2(CanvasFile::save(path, tasks.project, {}, &tasks.error), qPrintable(tasks.error));
        MainWindow window;
        show(window);
        canvasFileDialog(window, false, path);
        click(window, QStringLiteral("任务清单"));
        auto *list = window.findChild<TaskListPanel *>();
        auto *table = list->findChild<QAbstractItemView *>();
        auto *detail = window.findChild<DetailPanel *>();
        auto *marker = detail->findChild<QCheckBox *>();
        auto *status = propertyField<QComboBox>(window, QStringLiteral("状态"));
        const auto development = QStringLiteral("软件开发");
        const auto design = QStringLiteral("页面设计");
        const auto progress = [&] {
            return table->model()->index(rowFor(*table, development), 0).data(Qt::AccessibleDescriptionRole).toString();
        };
        const auto toggleMilestone = [&] {
            selectRow(*table, development);
            QTest::keyClick(marker, Qt::Key_Space);
            click(*detail, QStringLiteral("保存修改"));
        };
        toggleMilestone();
        QVERIFY(marker->isChecked());
        selectRow(*table, design);
        clickListArrow(*table, development);
        QCOMPARE(progress(), QStringLiteral("3/6"));
        choose(*status, QStringLiteral("未开始"));
        click(*detail, QStringLiteral("保存修改"));
        QCOMPARE(rowFor(*table, design), -1);
        QCOMPARE(progress(), QStringLiteral("2/6"));
        choose(*status, QStringLiteral("已完成"));
        click(*detail, QStringLiteral("保存修改"));
        QCOMPARE(progress(), QStringLiteral("3/6"));
        toggleMilestone();
        QVERIFY(!marker->isChecked());
        QTest::keyClick(list->findChild<QCheckBox *>(), Qt::Key_Space);
        const auto frontend = QStringLiteral("前端开发");
        selectRow(*table, frontend);
        propertyField<QLineEdit>(window, QStringLiteral("跟进人"))->setText("Alex");
        click(*detail, QStringLiteral("保存修改"));
        QCOMPARE(cellFor(*table, frontend, 3), QStringLiteral("Alex"));
        QCOMPARE(table->model()->rowCount(), 5);
        QCOMPARE(progress(), QStringLiteral("3/6"));
    }

    Q_SLOT void milestonePathsUseTemporaryFoldsAndFullProgress() {
        ReleaseTasks tasks;
        tasks.populate();
        auto &project = tasks.project;
        project.setCanvas(tasks.testing);
        TaskListPanel list(&project);
        connect(&project, &Project::changed, &list, &TaskListPanel::sync);
        connect(&list, &TaskListPanel::openRequested, &project, &Project::inspectTask);
        list.sync();
        list.show();
        auto *table = list.findChild<QAbstractItemView *>();
        auto *scope = list.findChild<QComboBox *>();
        auto *filter = list.findChild<QCheckBox *>();
        QVERIFY(table && scope && filter);
        const auto root = QStringLiteral("软件开发");
        const auto front = QStringLiteral("前端开发");
        const auto toggle = [&] { QTest::keyClick(filter, Qt::Key_Space); };
        clickListArrow(*table, root);
        toggle();
        const QStringList names{root, front, QStringLiteral("前端验收"), QStringLiteral("后端开发"), QStringLiteral("后端验收")};
        QCOMPARE(table->model()->rowCount(), names.size());
        for (int i = 0; i < names.size(); ++i) QCOMPARE(rowFor(*table, names.at(i)), i);
        QCOMPARE(table->model()->index(0, 0).data(Qt::AccessibleDescriptionRole).toString(), QStringLiteral("3/6"));
        selectRow(*table, front);
        QCOMPARE(project.inspectedId(), tasks.frontend);
        clickListArrow(*table, front, 1);
        QCOMPARE(rowFor(*table, QStringLiteral("前端验收")), -1);
        QCOMPARE(table->model()->rowCount(), 4);
        toggle();
        QCOMPARE(table->model()->rowCount(), 3);
        clickListArrow(*table, root);
        QCOMPARE(table->model()->rowCount(), 11);
        toggle();
        QCOMPARE(table->model()->rowCount(), 5);
        choose(*scope, QStringLiteral("当前分支"));
        QCOMPARE(table->model()->rowCount(), 0);
        QVERIFY(filter->isVisible() && filter->isEnabled());
        toggle();
        QCOMPARE(table->model()->rowCount(), 2);
    }

    Q_SLOT void changingMilestonesUpdatesAncestorsWithoutDiscardingTheInspectedTask() {
        ReleaseTasks tasks;
        tasks.populate();
        QTemporaryDir directory;
        const auto path = directory.filePath("milestones.json");
        QVERIFY2(CanvasFile::save(path, tasks.project, {}, &tasks.error), qPrintable(tasks.error));
        MainWindow window;
        window.resize(1024, 680);
        show(window);
        canvasFileDialog(window, false, path);
        click(window, QStringLiteral("任务清单"));
        auto *list = window.findChild<TaskListPanel *>();
        auto *table = list->findChild<QAbstractItemView *>();
        auto *filter = list->findChild<QCheckBox *>();
        auto *detail = window.findChild<DetailPanel *>();
        auto *marker = detail->findChild<QCheckBox *>();
        auto *title = propertyField<QLineEdit>(window, QStringLiteral("名称"));
        QVERIFY(table && filter && marker && title);
        const auto toggleMarker = [&] {
            QTest::keyClick(marker, Qt::Key_Space);
            click(*detail, QStringLiteral("保存修改"));
        };
        const auto front = QStringLiteral("前端开发");
        const auto acceptance = QStringLiteral("前端验收");
        const auto design = QStringLiteral("页面设计");
        selectRow(*table, front);
        toggleMarker();
        QTest::keyClick(filter, Qt::Key_Space);
        QCOMPARE(table->model()->rowCount(), 5);
        QCOMPARE(rowFor(*table, design), -1);
        toggleMarker();
        QVERIFY(filter->isChecked());
        QCOMPARE(table->model()->rowCount(), 5);
        QCOMPARE(rowFor(*table, front), 1);
        selectRow(*table, acceptance);
        toggleMarker();
        QVERIFY(filter->isChecked());
        QCOMPARE(table->model()->rowCount(), 3);
        QCOMPARE(rowFor(*table, front), -1);
        QCOMPARE(rowFor(*table, acceptance), -1);
        QVERIFY(title->isVisible());
        QCOMPARE(title->text(), acceptance);
        QTest::keyClick(filter, Qt::Key_Space);
        selectRow(*table, design);
        title->setText("Draft");
        QTest::keyClick(filter, Qt::Key_Space);
        QCOMPARE(rowFor(*table, design), -1);
        QVERIFY(title->isVisible() && detail->hasDraft());
        QCOMPARE(title->text(), QStringLiteral("Draft"));
        QTest::keyClick(filter, Qt::Key_Space);
        QCOMPARE(table->currentIndex().data().toString(), design);
        QCOMPARE(title->text(), QStringLiteral("Draft"));
    }
