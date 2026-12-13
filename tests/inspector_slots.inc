    Q_SLOT void taskDraftSurvivesTabChangesAndCommitsTogether() {
        Project project;
        QString error;
        const auto plan = project.createPlan(QStringLiteral("开发"), &error);
        const auto id = project.createNode("Frontend", "task", plan, {}, plan, {}, &error);
        QVERIFY2(!id.isEmpty(), qPrintable(error));
        project.setSelectedId(id);
        DetailPanel panel(&project);
        connect(&project, &Project::changed, &panel, [&] { panel.sync(false); });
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
        Project project;
        QString error;
        const auto plan = project.createPlan("Plan", &error);
        const auto parent = project.createNode("Parent", "task", plan, {}, plan, {}, &error);
        const auto next = project.createNode("Delivery", "task", plan, {}, plan, {}, &error);
        QVERIFY(project.addEdge(parent, next, &error));
        Project::Edit edit;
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
        Project project;
        QString error;
        const auto plan = project.createPlan("Plan", &error);
        const auto gate = project.createNode("API", "task", plan, {}, plan, {}, &error);
        const auto task = project.createNode("Test", "task", plan, {}, plan, {}, &error);
        QVERIFY(project.addEdge(gate, task, &error));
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
        withDialog(QStringLiteral("确认风险完成"), save, [](QDialog &dialog) { click(dialog, QStringLiteral("取消")); });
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
