    Q_SLOT void planAndDirectParentStayAboveAllDetailTabs() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan(QStringLiteral("发布计划"), &error);
        const auto root = project.createNode("Development", "task", plan, {}, {}, &error);
        const auto front = project.createNode("Frontend", "task", plan, root, {}, &error);
        const auto back = project.createNode("Backend", "task", plan, root, {}, &error);
        const auto first = project.createNode("Integration", "task", plan, front, {}, &error);
        const auto second = project.createNode("Integration", "task", plan, back, {}, &error);
        project.setCanvas(front);
        DetailPanel panel(&project);
        panel.resize(300, 400);
        panel.show();
        auto *tabs = panel.findChild<QTabBar *>();
        QVERIFY(tabs);
        const auto checkHeader = [&](const QString &task, const QString &parent, const QString &path) {
            project.inspectTask(task);
            panel.sync(true);
            for (int tab = 0; tab < 3; ++tab) {
                tabs->setCurrentIndex(tab);
                QApplication::processEvents();
                int plans = 0;
                for (auto *label : panel.findChildren<QLabel *>()) {
                    if (label->isVisible() && label->mapTo(&panel, QPoint()).y() < tabs->y()
                        && label->text().contains(QStringLiteral("发布计划"))) ++plans;
                }
                QCOMPARE(plans, 1);
                auto *link = button(panel, QStringLiteral("父任务"));
                if (parent.isEmpty()) {
                    QVERIFY(!link);
                } else {
                    QVERIFY(link && link->isEnabled() && link->mapTo(&panel, QPoint()).y() < tabs->y());
                    QCOMPARE(link->text(), parent);
                    QCOMPARE(link->toolTip(), path);
                }
            }
        };
        checkHeader(first, "Frontend", QStringLiteral("发布计划 / Development / Frontend / Integration"));
        checkHeader(second, "Backend", QStringLiteral("发布计划 / Development / Backend / Integration"));
        checkHeader(front, "Development", QStringLiteral("发布计划 / Development / Frontend"));
        checkHeader(root, {}, {});
    }

    Q_SLOT void longParentLinkFitsTheInspectorWithoutLosingItsNameOrPath() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan("Release", &error);
        const auto name = QStringLiteral("Development and integration testing for the next release");
        const auto parent = project.createNode(name, "task", plan, {}, {}, &error);
        const auto child = project.createNode("Review", "task", plan, parent, {}, &error);
        project.inspectTask(child);
        DetailPanel panel(&project);
        panel.resize(280, 400);
        panel.sync(true);
        panel.show();
        auto *link = button(panel, QStringLiteral("父任务"));
        QVERIFY(link);
        QVERIFY(link->text().endsWith(QStringLiteral("…")));
        QVERIFY(link->accessibleName().contains(name));
        QCOMPARE(link->toolTip(), QStringLiteral("Release / %1 / Review").arg(name));
        panel.resize(900, 400);
        QTRY_COMPARE(link->text(), name);
        panel.resize(280, 400);
        QTRY_VERIFY(link->text().endsWith(QStringLiteral("…")));
    }

    Q_SLOT void parentDetailsFollowRenameMoveAndReplay() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan("Release", &error);
        const auto parent = project.createNode("Development", "task", plan, {}, {}, &error);
        const auto child = project.createNode("Review", "task", plan, parent, {}, &error);
        project.inspectTask(child);
        DetailPanel panel(&project);
        connect(&project, &WorkbenchPresenter::changed, &panel, [&] { panel.sync(false); });
        panel.sync(true);
        panel.show();
        WorkbenchPresenter::Edit edit;
        edit.title = "Engineering";
        QVERIFY(project.editNode(parent, edit, &error));
        auto *link = button(panel, QStringLiteral("父任务"));
        QVERIFY(link);
        QCOMPARE(link->text(), QStringLiteral("Engineering"));
        QCOMPARE(link->toolTip(), QStringLiteral("Release / Engineering / Review"));
        QVERIFY(project.moveBranch(child, plan, {}, &error));
        QVERIFY(!button(panel, QStringLiteral("父任务")));
        QVERIFY(project.undo(&error));
        link = button(panel, QStringLiteral("父任务"));
        QVERIFY(link);
        QCOMPARE(link->toolTip(), QStringLiteral("Release / Engineering / Review"));
        QVERIFY(project.redo(&error));
        QVERIFY(!button(panel, QStringLiteral("父任务")));
    }

    Q_SLOT void taskDraftSurvivesTabChangesAndCommitsTogether() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan(QStringLiteral("开发"), &error);
        const auto id = project.createNode("Frontend", "task", plan, {}, {}, &error);
        QVERIFY2(!id.isEmpty(), qPrintable(error));
        project.setSelectedId(id);
        DetailPanel panel(&project);
        connect(&project, &WorkbenchPresenter::changed, &panel, [&] { panel.sync(false); });
        panel.sync(true);
        panel.show();
        auto *tabs = panel.findChild<QTabBar *>();
        QVERIFY(tabs);
        QCOMPARE(tabs->tabText(0), QStringLiteral("属性"));
        QCOMPARE(tabs->tabText(1), QStringLiteral("依赖与子任务"));
        QCOMPARE(tabs->tabText(2), QStringLiteral("历史"));
        QLineEdit *title = nullptr;
        for (auto *edit : panel.findChildren<QLineEdit *>())
            if (edit->accessibleName() == QStringLiteral("名称")) title = edit;
        QVERIFY(title);
        QTest::keyClick(title, Qt::Key_End);
        QTest::keyClicks(title, "-v2");
        auto *status = panel.findChild<QComboBox *>();
        QVERIFY(status && status->isEnabled());
        choose(*status, QStringLiteral("进行中"));
        QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(2).center());
        QCOMPARE(tabs->currentIndex(), 2);
        QCOMPARE(project.node(id)->title, QStringLiteral("Frontend"));
        panel.sync(false);
        QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(0).center());
        click(panel, QStringLiteral("保存修改"));
        QCOMPARE(project.node(id)->title, QStringLiteral("Frontend-v2"));
        QCOMPARE(project.analysisOf(id).status, QStringLiteral("doing"));
        QVERIFY(project.undo(&error));
        QCOMPARE(project.node(id)->title, QStringLiteral("Frontend"));
        QCOMPARE(project.analysisOf(id).status, QStringLiteral("todo"));
        QVERIFY(project.redo(&error));
        QCOMPARE(project.node(id)->title, QStringLiteral("Frontend-v2"));
        QCOMPARE(project.analysisOf(id).status, QStringLiteral("doing"));
    }

    Q_SLOT void splittingShowsAffectedTasksAndCopiesOnlyOwnerAndEndDate() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan("Plan", &error);
        const auto parent = project.createNode("Parent", "task", plan, {}, {}, &error);
        const auto next = project.createNode("Delivery", "task", plan, {}, {}, &error);
        QVERIFY(project.addEdge(parent, next, &error));
        WorkbenchPresenter::Edit edit;
        edit.title = "Parent";
        edit.owner = "Bob";
        edit.endDate = project.today().addDays(7);
        edit.startDate = project.today();
        edit.followUp = project.today();
        edit.originalDue = project.today();
        edit.notes = "Parent notes";
        edit.milestone = true;
        edit.status = "done";
        QVERIFY2(project.editNode(parent, edit, &error), qPrintable(error));
        const auto open = [&] { createNodeDialog(nullptr, &project, "task", parent, {}); };
        withDialog(QStringLiteral("新建子任务"), open, [&](QDialog &dialog) {
            auto *owner = field<QLineEdit>(dialog, QStringLiteral("跟进人"));
            QVERIFY(owner);
            QCOMPARE(owner->text(), QStringLiteral("Bob"));
            auto *end = dialog.findChild<QDateEdit *>();
            QVERIFY(end);
            QCOMPARE(end->date(), edit.endDate);
            bool warned = false;
            for (auto *label : dialog.findChildren<QLabel *>())
                if (label->text().contains(project.path(next))) warned = true;
            QVERIFY(warned);
            click(dialog, QStringLiteral("取消"));
        });
        QVERIFY(project.analysisOf(parent).leaf);
        QCOMPARE(project.analysisOf(parent).status, QStringLiteral("done"));
        withDialog(QStringLiteral("新建子任务"), open, [](QDialog &dialog) {
            typeName(dialog, "Child");
            auto *owner = field<QLineEdit>(dialog, QStringLiteral("跟进人"));
            QVERIFY(owner);
            owner->setText("Alice");
            click(dialog, QStringLiteral("清除终止日期"));
            click(dialog, QStringLiteral("确认拆分"));
        });
        const auto info = project.analysisOf(parent);
        QCOMPARE(info.children.size(), 1);
        const auto *child = project.node(info.children.first());
        QVERIFY(child);
        QCOMPARE(child->owner, QStringLiteral("Alice"));
        QVERIFY(!child->milestone && child->notes.isEmpty());
        QVERIFY(!child->endDate.isValid() && !child->startDate.isValid());
        QVERIFY(!child->originalDue.isValid() && !child->followUp.isValid());
        QCOMPARE(project.analysisOf(next).blockers, QStringList{parent});
        QVERIFY(project.undo(&error));
        QVERIFY(project.analysisOf(parent).leaf);
        QCOMPARE(project.analysisOf(parent).status, QStringLiteral("done"));
        QVERIFY(project.analysisOf(next).blockers.isEmpty());
    }

    Q_SLOT void invalidDatesAndCancelledRiskLeaveTheDraftIntact() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan("Plan", &error);
        const auto gate = project.createNode("API", "task", plan, {}, {}, &error);
        const auto parent = project.createNode("Parent", "task", plan, {}, {}, &error);
        const auto task = project.createNode("Test", "task", plan, parent, {}, &error);
        QVERIFY(project.addEdge(gate, parent, &error));
        QVERIFY(project.addEdge(gate, task, &error));
        project.setCanvas(parent);
        project.setSelectedId(task);
        DetailPanel panel(&project);
        panel.sync(true);
        panel.show();
        auto *status = panel.findChild<QComboBox *>();
        QVERIFY(status);
        choose(*status, QStringLiteral("已完成"));
        click(panel, QStringLiteral("设置起始日期"));
        click(panel, QStringLiteral("设置终止日期"));
        QDateEdit *end = nullptr;
        for (auto *edit : panel.findChildren<QDateEdit *>())
            if (edit->accessibleName() == QStringLiteral("终止日期")) end = edit;
        QVERIFY(end);
        end->setDate(project.today().addDays(-1));
        const auto save = [&] { click(panel, QStringLiteral("保存修改")); };
        save();
        auto *message = panel.findChild<QLabel *>(QStringLiteral("formError"));
        QVERIFY(message && message->isVisible() && message->text().contains(QStringLiteral("起始日期")));
        QCOMPARE(end->date(), project.today().addDays(-1));
        QVERIFY(!project.node(task)->endDate.isValid());
        end->setDate(project.today().addDays(1));
        QString details;
        withDialog(QStringLiteral("确认风险完成"), save, [&](QDialog &dialog) {
            for (auto *label : dialog.findChildren<QLabel *>()) details += label->text();
            click(dialog, QStringLiteral("取消"));
        });
        QVERIFY(details.contains(QStringLiteral("直接前置")));
        QVERIFY(details.contains(QStringLiteral("继承自 Plan / Parent")));
        QVERIFY(panel.hasDraft());
        QCOMPARE(project.analysisOf(task).status, QStringLiteral("todo"));
        QVERIFY(!project.node(task)->endDate.isValid());
        withDialog(QStringLiteral("确认风险完成"), save, [](QDialog &dialog) { click(dialog, QStringLiteral("确认风险完成")); });
        QVERIFY(!panel.hasDraft());
        QCOMPARE(project.node(task)->endDate, project.today().addDays(1));
        QVERIFY(project.analysisOf(task).risk);
        QVERIFY(project.undo(&error));
        QCOMPARE(project.analysisOf(task).status, QStringLiteral("todo"));
        QVERIFY(!project.node(task)->endDate.isValid());
    }

    Q_SLOT void listScopeAndMilestonesDoNotRestrictPlanFollowUps() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan("Release", &error);
        const auto branch = project.createNode("Frontend", "task", plan, {}, {}, &error);
        const auto child = project.createNode("Screen", "milestone", plan, branch, {}, &error);
        const auto other = project.createNode("Backend", "task", plan, {}, {}, &error);
        WorkbenchPresenter::Edit edit;
        edit.title = "Backend";
        edit.endDate = project.today().addDays(-1);
        QVERIFY(project.editNode(other, edit, &error));
        project.setCanvas(branch);
        TaskListPanel list(&project);
        list.sync();
        list.show();
        auto *table = list.findChild<QAbstractItemView *>();
        QVERIFY(table);
        QCOMPARE(table->model()->rowCount(), 3);
        auto *scope = list.findChild<QComboBox *>();
        QVERIFY(scope);
        choose(*scope, QStringLiteral("当前分支"));
        QCOMPARE(table->model()->rowCount(), 2);
        auto *milestones = list.findChild<QCheckBox *>();
        QVERIFY(milestones);
        QTest::keyClick(milestones, Qt::Key_Space);
        QCOMPARE(table->model()->rowCount(), 2);
        QCOMPARE(rowFor(*table, QStringLiteral("Release / Frontend")), 0);
        QCOMPARE(rowFor(*table, QStringLiteral("Release / Frontend / Screen")), 1);
        QCOMPARE(table->model()->index(1, 0).data().toString(), project.node(child)->title);

        FollowPanel follow(&project);
        follow.sync();
        follow.show();
        QVERIFY(button(follow, QStringLiteral("Backend")));
        QCOMPARE(project.canvas(), branch);
    }

    Q_SLOT void timelineFiltersDatedTasksWithoutChangingThem() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan("Release", &error);
        WorkbenchPresenter::Edit dates;
        dates.endDate = project.today();
        const auto branch = project.createNode("Frontend", "task", plan, {}, {}, &error, &dates);
        dates.endDate = project.today().addDays(1);
        const auto child = project.createNode("Screen", "milestone", plan, branch, {}, &error, &dates);
        dates.endDate = project.today().addDays(2);
        const auto outside = project.createNode("Backend", "milestone", plan, {}, {}, &error, &dates);
        project.setCanvas(branch);
        TimelinePanel timeline(&project);
        timeline.resize(900, 560);
        timeline.sync();
        timeline.show();
        QSignalSpy opened(&timeline, &TimelinePanel::openRequested);
        QSignalSpy changed(&project, &WorkbenchPresenter::changed);
        const auto expectRow = [&](Qt::Key key, const QString &id) {
            timeline.repaint();
            QApplication::processEvents();
            QTest::keyClick(&timeline, key);
            QCOMPARE(opened.size(), 1);
            QCOMPARE(opened.takeFirst().first().toString(), id);
        };
        expectRow(Qt::Key_End, outside);
        auto *scope = timeline.findChild<QComboBox *>();
        QVERIFY(scope);
        choose(*scope, QStringLiteral("当前分支"));
        expectRow(Qt::Key_Home, branch);
        expectRow(Qt::Key_End, child);
        auto *milestones = timeline.findChild<QCheckBox *>();
        QVERIFY(milestones);
        QTest::keyClick(milestones, Qt::Key_Space);
        expectRow(Qt::Key_Home, child);
        QCOMPARE(changed.size(), 0);
        QCOMPARE(project.canvas(), branch);
    }

    Q_SLOT void dependenciesShowBothSourcesAndLocateThePrerequisiteById() {
        WorkbenchPresenter project;
        QString error;
        const auto plan = project.createPlan("Plan", &error);
        const auto parent = project.createNode("Frontend", "task", plan, {}, {}, &error);
        const auto task = project.createNode("Test", "task", plan, parent, {}, &error);
        const auto other = project.createNode("Backend", "task", plan, {}, {}, &error);
        WorkbenchPresenter::Edit defaults;
        defaults.owner = "Bob";
        const auto api = project.createNode("API", "task", plan, other, {}, &error, &defaults);
        QVERIFY(project.addEdge(api, task, &error));
        QVERIFY(project.addEdge(api, parent, &error));
        project.setCanvas(parent);
        project.setSelectedId(task);
        DetailPanel panel(&project);
        panel.sync(true);
        panel.show();
        auto *tabs = panel.findChild<QTabBar *>();
        QVERIFY(tabs);
        QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(1).center());
        QCOMPARE(tabs->currentIndex(), 1);
        QApplication::processEvents();
        int paths = 0;
        bool source = false;
        bool ownerAndStatus = false;
        for (auto *label : panel.findChildren<QLabel *>()) {
            if (!label->isVisible()) continue;
            if (label->text() == project.path(api)) ++paths;
            if (label->text().contains(project.path(parent)) && label->text().contains(QStringLiteral("继承自"))) source = true;
            if (label->text().contains("Bob") && label->text().contains(project.statusLabel(api))) ownerAndStatus = true;
        }
        QCOMPARE(paths, 2);
        QVERIFY(source && ownerAndStatus);
        QSignalSpy located(&panel, &DetailPanel::selectRequested);
        click(panel, QStringLiteral("定位，") + project.path(api));
        QCOMPARE(located.size(), 1);
        QCOMPARE(located.first().first().toString(), api);
        QSignalSpy removed(&panel, &DetailPanel::removeDependencyRequested);
        click(panel, QStringLiteral("解除依赖，") + project.path(api) + QStringLiteral(" → ") + project.path(parent));
        QCOMPARE(removed.size(), 1);
        QCOMPARE(removed.first().at(0).toString(), api);
        QCOMPARE(removed.first().at(1).toString(), parent);
    }
