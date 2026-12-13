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
