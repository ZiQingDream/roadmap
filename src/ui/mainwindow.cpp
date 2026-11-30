#include "mainwindow.hpp"

#include "canvasfile.hpp"
#include "dialogs.hpp"
#include "graphview.hpp"
#include "panels.hpp"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QImageWriter>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QSaveFile>
#include <QShortcut>
#include <QShowEvent>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

namespace {

class BrandMark : public ThemeHook {
public:
    explicit BrandMark(QWidget *parent = nullptr) : ThemeHook(parent) { setFixedSize(34, 34); }
    void apply(const Theme &theme) override { color_ = theme.interactive; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color_);
        painter.drawRoundedRect(rect(), 8, 8);
        painter.setPen(QPen(Qt::white, 1.4));
        painter.setBrush(color_);
        painter.drawRect(QRectF(8, 8, 6, 6));
        painter.drawRect(QRectF(20, 8, 6, 6));
        painter.drawRect(QRectF(20, 20, 6, 6));
        painter.drawLine(QPointF(14, 11), QPointF(20, 11));
        painter.drawLine(QPointF(23, 14), QPointF(23, 20));
    }

private:
    QColor color_ = QColor("#234CC6");
};

class LegendBar : public ThemeHook {
public:
    explicit LegendBar(QWidget *parent = nullptr) : ThemeHook(parent) {
        setFixedHeight(40);
        setToolTip(QStringLiteral("任务、里程碑、引用节点／跨计划后续、依赖、跨计划依赖"));
    }
    void apply(const Theme &theme) override { theme_ = theme; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), theme_.surface);
        painter.setFont(appFont(10.5));
        int x = 16;
        auto key = [&](const QString &label, auto draw) {
            painter.setFont(appFont(10.5));
            const int textWidth = painter.fontMetrics().horizontalAdvance(label);
            if (x + 22 + textWidth > width()) {
                x = width();
                return;
            }
            draw(x + 8, 20);
            painter.setPen(theme_.muted);
            painter.drawText(x + 22, 14, textWidth + 2, 16, Qt::AlignVCenter, label);
            x += 22 + textWidth + 18;
        };
        key(QStringLiteral("任务"), [&](int cx, int cy) {
            painter.setPen(QPen(theme_.outline, 1));
            painter.setBrush(theme_.surface);
            painter.drawRoundedRect(QRectF(cx - 7, cy - 5, 14, 10), 2, 2);
        });
        key(QStringLiteral("里程碑"), [&](int cx, int cy) {
            painter.setPen(QPen(theme_.focus, 1));
            painter.setBrush(theme_.soft);
            QPolygonF diamond;
            diamond << QPointF(cx, cy - 6) << QPointF(cx + 6, cy) << QPointF(cx, cy + 6) << QPointF(cx - 6, cy);
            painter.drawPolygon(diamond);
        });
        key(QStringLiteral("引用节点 / 跨计划后续"), [&](int cx, int cy) {
            painter.setPen(QPen(theme_.cross, 1, Qt::DashLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(cx - 7, cy - 5, 14, 10), 2, 2);
        });
        key(QStringLiteral("依赖"), [&](int cx, int cy) {
            painter.setPen(QPen(theme_.link, 1.4));
            painter.drawLine(cx - 8, cy, cx + 6, cy);
        });
        key(QStringLiteral("跨计划"), [&](int cx, int cy) {
            painter.setPen(QPen(theme_.cross, 1.4, Qt::DashLine));
            painter.drawLine(cx - 8, cy, cx + 6, cy);
        });
    }

private:
    Theme theme_ = Theme::light();
};

QFrame *bar(const QString &name) {
    auto *frame = new QFrame;
    frame->setObjectName(name);
    frame->setFixedHeight(name == QLatin1String("legendBar") ? 40 : 52);
    return frame;
}

QString chooseSavePath(QWidget *parent, const QString &title, const QString &suggestion,
                       const QString &filter, const QString &suffix) {
    QFileDialog dialog(parent, title);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilter(filter);
    dialog.setDefaultSuffix(suffix);
    dialog.selectFile(suggestion);
    return dialog.exec() == QDialog::Accepted ? dialog.selectedFiles().value(0) : QString();
}

}  // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), savedProject_(project_.toJson()) {
    setWindowTitle(QStringLiteral("产品发布 — 发布计划 — 项目路线图工作台"));
    resize(1440, 900);
    setMinimumSize(1024, 680);
    buildToolbar();
    buildDocks();

    auto *graphPage = new QWidget(this);
    auto *graphLayout = new QVBoxLayout(graphPage);
    graphLayout->setContentsMargins(0, 0, 0, 0);
    graphLayout->setSpacing(0);
    auto *header = bar(QStringLiteral("headerBar"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(16, 0, 12, 0);
    pageTitle_ = new QLabel(QStringLiteral("发布计划"), header);
    pageTitle_->setTextFormat(Qt::PlainText);
    pageTitle_->setFont(appFont(13.5, QFont::Medium));
    graph_ = new GraphView(&project_, graphPage);
    backButton_ = makeButton(QStringLiteral("返回"), QStringLiteral("quiet"), header);
    backButton_->setToolTip(QStringLiteral("返回原画布和视角（Alt+←）"));
    backButton_->hide();
    connect(backButton_, &QPushButton::clicked, this, &MainWindow::returnToCanvas);
    auto *search = makeButton(QStringLiteral("搜索"), QStringLiteral("quiet"), header);
    search->setToolTip(QStringLiteral("跨计划搜索（Ctrl+F）"));
    connect(search, &QPushButton::clicked, this, &MainWindow::openSearch);
    auto *create = makeButton(QStringLiteral("新建"), QStringLiteral("secondary"), header);
    auto *createMenu = new QMenu(create);
    create->setMenu(createMenu);
    createMenu->addAction(QStringLiteral("任务…"), this, [this] {
        createNodeDialog(this, &project_, QStringLiteral("task"), {}, graph_->newNodePosition());
    });
    createMenu->addAction(QStringLiteral("里程碑…"), this, [this] {
        createNodeDialog(this, &project_, QStringLiteral("milestone"), {}, graph_->newNodePosition());
    });
    auto *addEdge = makeButton(QStringLiteral("新增依赖"), QStringLiteral("secondary"), header);
    addEdge->setToolTip(QStringLiteral("可在图中拖动右侧连接点到后续节点的左侧连接点，或在表单中选择节点"));
    auto *layoutButton = makeButton(QStringLiteral("布局"), QStringLiteral("quiet"), header);
    auto *layoutMenu = new QMenu(layoutButton);
    layoutButton->setMenu(layoutMenu);
    auto *alignLeft = layoutMenu->addAction(QStringLiteral("左对齐"), graph_, [this] { graph_->arrangeSelection(Qt::Horizontal, false); });
    auto *alignTop = layoutMenu->addAction(QStringLiteral("顶端对齐"), graph_, [this] { graph_->arrangeSelection(Qt::Vertical, false); });
    auto *spaceHorizontal = layoutMenu->addAction(QStringLiteral("水平等距分布"), graph_, [this] { graph_->arrangeSelection(Qt::Horizontal, true); });
    auto *spaceVertical = layoutMenu->addAction(QStringLiteral("垂直等距分布"), graph_, [this] { graph_->arrangeSelection(Qt::Vertical, true); });
    layoutMenu->addSeparator();
    layoutMenu->addAction(QStringLiteral("重新布局当前画布"), graph_, &GraphView::relayout);
    connect(layoutMenu, &QMenu::aboutToShow, this, [=] {
        const int count = graph_->movableSelectionCount();
        alignLeft->setEnabled(count >= 2);
        alignTop->setEnabled(count >= 2);
        spaceHorizontal->setEnabled(count >= 3);
        spaceVertical->setEnabled(count >= 3);
    });
    headerLayout->addWidget(pageTitle_);
    headerLayout->addStretch();
    headerLayout->addWidget(backButton_);
    headerLayout->addWidget(search);
    headerLayout->addWidget(create);
    headerLayout->addWidget(addEdge);
    headerLayout->addWidget(layoutButton);
    legend_ = new LegendBar(graphPage);
    auto *legend = static_cast<LegendBar *>(legend_);
    auto *legendHost = bar(QStringLiteral("legendBar"));
    auto *legendLayout = new QHBoxLayout(legendHost);
    legendLayout->setContentsMargins(0, 0, 8, 0);
    legend->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    zoomButton_ = makeButton(QStringLiteral("100%"), QStringLiteral("quiet"), legendHost);
    zoomButton_->setToolTip(QStringLiteral("恢复到 100% 缩放"));
    zoomButton_->setAccessibleDescription(QStringLiteral("显示当前缩放比例，按下恢复到 100%"));
    zoomButton_->setMinimumWidth(56);
    auto *zoomOut = makeButton(QStringLiteral("−"), QStringLiteral("quiet"), legendHost);
    auto *zoomIn = makeButton(QStringLiteral("+"), QStringLiteral("quiet"), legendHost);
    auto *fit = makeButton(QStringLiteral("适配全部"), QStringLiteral("quiet"), legendHost);
    fit->setToolTip(QStringLiteral("适配全部（Ctrl+0）"));
    auto *fitSelection = makeButton(QStringLiteral("聚焦所选"), QStringLiteral("quiet"), legendHost);
    zoomOut->setAccessibleName(QStringLiteral("缩小"));
    zoomIn->setAccessibleName(QStringLiteral("放大"));
    legendLayout->addWidget(legend, 1);
    legendLayout->addWidget(zoomOut);
    legendLayout->addWidget(zoomButton_);
    legendLayout->addWidget(zoomIn);
    legendLayout->addWidget(fitSelection);
    legendLayout->addWidget(fit);
    graphLayout->addWidget(header);
    graphLayout->addWidget(graph_, 1);
    graphLayout->addWidget(legendHost);

    list_ = new TaskListPanel(&project_, this);
    timeline_ = new TimelinePanel(&project_, this);
    stack_ = new QStackedWidget(this);
    stack_->addWidget(graphPage);
    stack_->addWidget(list_);
    stack_->addWidget(timeline_);
    setCentralWidget(stack_);

    connect(&project_, &Project::changed, this, [this, legend] {
        refreshChrome();
        graph_->sync();
        follow_->sync();
        detail_->setReadOnly(page_ == 2);
        detail_->sync(false);
        list_->sync();
        timeline_->sync();
        metrics_->followScope(project_.scope());
        legend->apply(theme_);
        refreshStatus();
    });
    connect(&project_, &Project::selectionChanged, this, [this] {
        graph_->setSelected(project_.selectedId());
        follow_->sync();
        detail_->sync(true);
        list_->updateSelection();
        timeline_->sync();
        refreshStatus();
    });
    connect(graph_, &GraphView::nodeSelected, &project_, &Project::setSelectedId);
    connect(graph_, &GraphView::selectionCountChanged, this, [this, fitSelection] {
        fitSelection->setEnabled(graph_->selectionCount() > 0);
        refreshStatus();
    });
    connect(graph_, &GraphView::nodeCreateRequested, this, [this](const QString &kind, const QString &parent, const QPointF &point) {
        createNodeDialog(this, &project_, kind, parent, point);
    });
    connect(graph_, &GraphView::followRequested, this, [this](const QString &id) { followDialog(this, &project_, id); });
    connect(graph_, &GraphView::locateRequested, this, &MainWindow::locate);
    connect(graph_, &GraphView::interactionMessage, this, [this](const QString &message) {
        statusBar()->showMessage(message, 5000);
    });
    const auto editNode = [this](const QString &id) {
        project_.setSelectedId(id);
        editNodeDialog(this, &project_, id);
    };
    connect(graph_, &GraphView::nodeEditRequested, this, editNode);
    connect(graph_, &GraphView::dependencyAddRequested, this, [this](const QString &from, const QString &to) {
        QString error;
        if (project_.addEdge(from, to, &error))
            statusBar()->showMessage(QStringLiteral("依赖已添加，可撤销"), 5000);
        else
            statusBar()->showMessage(error, 5000);
    });
    connect(graph_, &GraphView::dependencyRemoveRequested, this, [this](const QString &from, const QString &to) {
        removeDependencyDialog(this, &project_, from, to);
    });
    connect(graph_, &GraphView::zoomChanged, this, [this](qreal scale) {
        zoomButton_->setText(QStringLiteral("%1%").arg(qRound(scale * 100)));
        refreshStatus();
    });
    connect(addEdge, &QPushButton::clicked, this, [this] { dependencyDialog(this, &project_); });
    connect(zoomIn, &QPushButton::clicked, this, [this] { graph_->zoomBy(1.12); });
    connect(zoomOut, &QPushButton::clicked, this, [this] { graph_->zoomBy(1 / 1.12); });
    connect(fit, &QPushButton::clicked, graph_, &GraphView::fitAll);
    connect(fitSelection, &QPushButton::clicked, graph_, &GraphView::fitSelection);
    connect(zoomButton_, &QPushButton::clicked, graph_, &GraphView::resetZoom);

    connect(follow_, &FollowPanel::openRequested, &project_, &Project::setSelectedId);
    connect(follow_, &FollowPanel::recordRequested, this, [this](const QString &id) { followDialog(this, &project_, id); });
    connect(detail_, &DetailPanel::locateRequested, this, [this](const QString &id) { locate(id, false); });
    connect(detail_, &DetailPanel::openPlanRequested, this, [this](const QString &id) { locate(id, true); });
    connect(detail_, &DetailPanel::editRequested, this, editNode);
    connect(detail_, &DetailPanel::followRequested, this, [this](const QString &id) { followDialog(this, &project_, id); });
    connect(detail_, &DetailPanel::confirmRequested, this, [this](const QString &id) {
        QString error;
        if (!project_.confirmMilestone(id, &error) && !error.isEmpty())
            QMessageBox::information(this, QStringLiteral("还不能确认"), error);
    });
    connect(detail_, &DetailPanel::statusRequested, this, [this](const QString &id, const QString &status) {
        QStringList blockers;
        QString error;
        const auto result = project_.setStatus(id, status, false, &blockers, &error);
        if (result == Project::StatusResult::Blocked) riskDialog(this, &project_, id, blockers);
        else if (result == Project::StatusResult::Rejected) QMessageBox::warning(this, QStringLiteral("无法保存改动"), error);
    });
    connect(detail_, &DetailPanel::metricsRequested, this, [this](const QString &id) {
        metrics_->showMilestone(id);
        metricsDock_->show();
        metricsDock_->raise();
    });
    connect(detail_, &DetailPanel::selectRequested, &project_, &Project::setSelectedId);
    connect(detail_, &DetailPanel::closed, this, [this] { project_.setSelectedId(QString()); });
    connect(list_, &TaskListPanel::openRequested, &project_, &Project::setSelectedId);
    connect(list_, &TaskListPanel::editRequested, this, editNode);
    connect(timeline_, &TimelinePanel::openRequested, &project_, &Project::setSelectedId);

    auto *searchShortcut = new QShortcut(QKeySequence::Find, this);
    connect(searchShortcut, &QShortcut::activated, this, &MainWindow::openSearch);
    auto *backShortcut = new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Left), this);
    connect(backShortcut, &QShortcut::activated, this, &MainWindow::returnToCanvas);
    auto *locateShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_L), this);
    connect(locateShortcut, &QShortcut::activated, this, [this] {
        if (!project_.selectedId().isEmpty()) locate(project_.selectedId(), false);
    });
    auto *fitShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_0), this);
    connect(fitShortcut, &QShortcut::activated, graph_, &GraphView::fitAll);
    new QShortcut(QKeySequence(Qt::Key_F6), this, [this] {
        QWidget *center = page_ == 0 ? static_cast<QWidget *>(graph_) : stack_->currentWidget();
        QWidget *panes[] = {planDock_, center, followDock_, detailDock_};
        QWidget *focus = QApplication::focusWidget();
        int index = 0;
        for (int i = 0; i < 4; ++i) {
            if (panes[i]->isAncestorOf(focus) || panes[i] == focus) index = (i + 1) % 4;
        }
        panes[index]->setFocus(Qt::TabFocusReason);
    });

    connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString &message) {
        if (message.isEmpty()) refreshStatus();
    });
    applyTheme(theme_);
    refreshChrome();
    graph_->sync();
    graph_->setSelected(project_.selectedId());
    follow_->sync();
    detail_->sync(true);
    list_->sync();
    timeline_->sync();
    metrics_->followScope(project_.scope());
    refreshStatus();
}

void MainWindow::buildToolbar() {
    auto *file = menuBar()->addMenu(QStringLiteral("文件"));
    file->addAction(QStringLiteral("打开画布…"), this, &MainWindow::openCanvas)->setShortcut(QKeySequence::Open);
    file->addAction(QStringLiteral("保存画布"), this, [this] { saveCanvas(false); })->setShortcut(QKeySequence::Save);
    file->addAction(QStringLiteral("画布另存为…"), this, [this] { saveCanvas(true); })->setShortcut(QKeySequence::SaveAs);
    file->addAction(QStringLiteral("导出图片（PNG）…"), this, &MainWindow::exportCanvas);
    file->addSeparator();
    file->addAction(QStringLiteral("重置示例"), this, [this] {
        auto box = new QMessageBox(QMessageBox::Warning, QStringLiteral("重置示例"),
                                   QStringLiteral("将打开内置示例。尚未保存的任务修改、跟进与投入记录以及画布布局将被清除。"),
                                   QMessageBox::Cancel, this);
        auto *confirm = box->addButton(QStringLiteral("确认重置"), QMessageBox::AcceptRole);
        box->button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
        box->setDefaultButton(qobject_cast<QPushButton *>(box->button(QMessageBox::Cancel)));
        box->exec();
        const bool accepted = box->clickedButton() == confirm;
        delete box;
        if (accepted) {
            canvasHistory_.clear();
            backButton_->hide();
            canvasPath_.clear();
            project_.reset();
            rebuildPlanButtons();
            metrics_->followScope(project_.scope(), true);
            setPage(0);
            graph_->restoreCameras({});
            savedProject_ = project_.toJson();
        }
    });
    file->addSeparator();
    file->addAction(QStringLiteral("退出"), this, &QWidget::close);

    auto *edit = menuBar()->addMenu(QStringLiteral("编辑"));
    auto *undo = edit->addAction(QStringLiteral("撤销"));
    undo->setShortcut(QKeySequence::Undo);
    undo->setEnabled(false);
    auto *redo = edit->addAction(QStringLiteral("重做"));
    auto redoKeys = QKeySequence::keyBindings(QKeySequence::Redo);
    const QKeySequence ctrlY(Qt::CTRL | Qt::Key_Y);
    if (!redoKeys.contains(ctrlY)) redoKeys.append(ctrlY);
    redo->setShortcuts(redoKeys);
    redo->setEnabled(false);
    auto replay = [this](bool undoing) {
        QString error;
        const bool applied = undoing ? project_.undo(&error) : project_.redo(&error);
        if (!applied && !error.isEmpty()) statusBar()->showMessage(error, 5000);
    };
    connect(undo, &QAction::triggered, this, [replay] { replay(true); });
    connect(redo, &QAction::triggered, this, [replay] { replay(false); });
    connect(&project_, &Project::undoStateChanged, this, [this, undo, redo] {
        const QString undoText = project_.undoText();
        const QString redoText = project_.redoText();
        undo->setEnabled(!undoText.isEmpty());
        redo->setEnabled(!redoText.isEmpty());
        undo->setText(undoText.isEmpty() ? QStringLiteral("撤销") : QStringLiteral("撤销 %1").arg(undoText));
        redo->setText(redoText.isEmpty() ? QStringLiteral("重做") : QStringLiteral("重做 %1").arg(redoText));
    });
    edit->addSeparator();
    edit->addAction(QStringLiteral("删除依赖…"), this, [this] { removeDependencyDialog(this, &project_); });

    auto *view = menuBar()->addMenu(QStringLiteral("视图"));
    auto *appearance = new QActionGroup(this);
    auto *light = view->addAction(QStringLiteral("浅色"));
    auto *dark = view->addAction(QStringLiteral("深色"));
    light->setCheckable(true);
    dark->setCheckable(true);
    light->setChecked(true);
    appearance->addAction(light);
    appearance->addAction(dark);
    connect(light, &QAction::triggered, this, [this] { applyTheme(Theme::light()); });
    connect(dark, &QAction::triggered, this, [this] { applyTheme(Theme::darkTheme()); });
    view->addSeparator();
    auto *archived = view->addAction(QStringLiteral("显示归档"));
    archived->setCheckable(true);
    view->addAction(QStringLiteral("停靠近期跟进"), this, [this] {
        followDock_->setFloating(false);
        followDock_->show();
    });
    view->addAction(QStringLiteral("复位停靠"), this, [this] {
        if (!defaultDocks_.isEmpty()) restoreState(defaultDocks_);
    });

    auto *help = menuBar()->addMenu(QStringLiteral("帮助"));
    help->addAction(QStringLiteral("画布操作"), this, [this] {
        QMessageBox::information(this, QStringLiteral("画布操作"),
            QStringLiteral("左键点击选择节点，Ctrl+单击增减选区，空白处左键拖动框选。\n"
                           "右键长按后拖动平移，短按打开菜单。滚轮围绕指针缩放。\n"
                           "方向键选择节点，F2 编辑，回车定位，Shift+F10 打开节点菜单。\n"
                           "Ctrl+F 搜索，Ctrl+0 适配全部，Alt+← 返回跳转前的视角。"));
    });
    help->addAction(QStringLiteral("关于"), this, [this] {
        QMessageBox::information(this, QStringLiteral("项目路线图工作台"),
                                 QStringLiteral("当前项目为「%1」。").arg(project_.title()));
    });

    auto *toolbar = addToolBar(QStringLiteral("主工具栏"));
    toolbar->setObjectName(QStringLiteral("mainToolbar"));
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    brand_ = new BrandMark(toolbar);
    auto *brand = static_cast<BrandMark *>(brand_);
    auto *identity = new QWidget(toolbar);
    auto *identityLayout = new QVBoxLayout(identity);
    identityLayout->setContentsMargins(0, 0, 0, 0);
    identityLayout->setSpacing(0);
    projectTitle_ = new QLabel(project_.title(), identity);
    projectTitle_->setTextFormat(Qt::PlainText);
    projectTitle_->setFont(appFont(15, QFont::Medium));
    scopeLabel_ = new QLabel(QStringLiteral("发布计划"), identity);
    scopeLabel_->setTextFormat(Qt::PlainText);
    scopeLabel_->setFont(appFont(10.5));
    scopeLabel_->setProperty("role", "muted");
    identityLayout->addWidget(projectTitle_);
    identityLayout->addWidget(scopeLabel_);
    identity->setMinimumWidth(220);
    toolbar->addWidget(brand);
    toolbar->addWidget(identity);

    auto *leftGap = new QWidget(toolbar);
    leftGap->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(leftGap);
    auto *switcher = new QFrame(toolbar);
    switcher->setObjectName(QStringLiteral("switcher"));
    auto *switchLayout = new QHBoxLayout(switcher);
    switchLayout->setContentsMargins(3, 3, 3, 3);
    switchLayout->setSpacing(2);
    pages_ = new QButtonGroup(this);
    const QStringList names = {QStringLiteral("画布"), QStringLiteral("任务清单"), QStringLiteral("甘特图")};
    for (int index = 0; index < names.size(); ++index) {
        auto *button = makeButton(names.at(index), QStringLiteral("segment"), switcher);
        button->setCheckable(true);
        if (index == 0) button->setChecked(true);
        pages_->addButton(button, index);
        switchLayout->addWidget(button);
        view->addAction(names.at(index), this, [this, index] { setPage(index); })->setShortcut(QKeySequence(Qt::CTRL | (Qt::Key_1 + index)));
    }
    connect(pages_, &QButtonGroup::idClicked, this, [this](int id) { setPage(id); });
    toolbar->addWidget(switcher);
    auto *rightGap = new QWidget(toolbar);
    rightGap->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(rightGap);
    auto *metricsButton = makeButton(QStringLiteral("指标"), QStringLiteral("secondary"), toolbar);
    toolbar->addWidget(metricsButton);
    connect(metricsButton, &QPushButton::clicked, this, [this] {
        metrics_->followScope(project_.scope());
        metricsDock_->show();
        metricsDock_->raise();
    });
}

void MainWindow::buildDocks() {
    planDock_ = new QDockWidget(QStringLiteral("项目计划"), this);
    planDock_->setObjectName(QStringLiteral("planDock"));
    auto *planBody = new QWidget(planDock_);
    planLayout_ = new QVBoxLayout(planBody);
    planLayout_->setContentsMargins(12, 12, 12, 12);
    planLayout_->setSpacing(6);
    plans_ = new QButtonGroup(this);
    plans_->setExclusive(true);
    planDock_->setWidget(planBody);
    planDock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    rebuildPlanButtons();

    follow_ = new FollowPanel(&project_, this);
    followDock_ = new QDockWidget(QStringLiteral("近期跟进"), this);
    followDock_->setObjectName(QStringLiteral("followDock"));
    followDock_->setWidget(follow_);
    followDock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    detail_ = new DetailPanel(&project_, this);
    detailDock_ = new QDockWidget(QStringLiteral("节点详情"), this);
    detailDock_->setObjectName(QStringLiteral("detailDock"));
    detailDock_->setWidget(detail_);
    detailDock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    metrics_ = new MetricsPanel(&project_, this);
    metricsDock_ = new QDockWidget(QStringLiteral("指标"), this);
    metricsDock_->setObjectName(QStringLiteral("metricsDock"));
    metricsDock_->setWidget(metrics_);
    metricsDock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);

    addDockWidget(Qt::LeftDockWidgetArea, planDock_);
    addDockWidget(Qt::RightDockWidgetArea, followDock_);
    splitDockWidget(followDock_, detailDock_, Qt::Vertical);
    addDockWidget(Qt::BottomDockWidgetArea, metricsDock_);
    metricsDock_->hide();
    setDockNestingEnabled(true);
}

void MainWindow::rebuildPlanButtons() {
    while (QLayoutItem *item = planLayout_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const auto add = [this](const QString &id, const QString &name) {
        auto *button = new QPushButton(name, planDock_->widget());
        button->setObjectName(QStringLiteral("planButton"));
        button->setCheckable(true);
        button->setProperty("scope", id);
        button->setCursor(Qt::PointingHandCursor);
        button->setFont(appFont(12, QFont::Medium));
        plans_->addButton(button);
        planLayout_->addWidget(button);
        button->setChecked(id == project_.scope());
        connect(button, &QPushButton::clicked, this, [this, id] { project_.setScope(id); });
    };
    for (const auto &plan : project_.plans()) add(plan.first, plan.second);
    planLayout_->addSpacing(8);
    add(QStringLiteral("all"), QStringLiteral("总图"));
    planLayout_->addStretch();
}

void MainWindow::applyTheme(const Theme &theme) {
    theme_ = theme;
    theme_.apply(qApp);
    if (brand_) brand_->apply(theme_);
    if (legend_) legend_->apply(theme_);
    graph_->setTheme(theme_);
    follow_->setTheme(theme_);
    detail_->setTheme(theme_);
    metrics_->setTheme(theme_);
    timeline_->setTheme(theme_);
}

void MainWindow::refreshChrome() {
    const QString scope = project_.scopeTitle();
    projectTitle_->setText(project_.title());
    scopeLabel_->setText(scope);
    if (pageTitle_) {
        const QString page = page_ == 1 ? QStringLiteral("任务清单") : page_ == 2 ? QStringLiteral("甘特图") : scope;
        pageTitle_->setText(page);
    }
    setWindowTitle(QStringLiteral("%1 — %2 — 项目路线图工作台").arg(project_.title(), scope));
    for (auto *button : plans_->buttons()) button->setChecked(button->property("scope").toString() == project_.scope());
    if (QAbstractButton *page = pages_->button(page_)) page->setChecked(true);
}

void MainWindow::refreshStatus() {
    const Project::Node *node = project_.node(project_.selectedId());
    const int count = graph_ ? graph_->selectionCount() : 0;
    const QString name = page_ == 0 && count > 1 ? QStringLiteral("已选 %1 个节点").arg(count)
                                                 : node ? node->title : QStringLiteral("未选择");
    const QString message = page_ == 0
        ? QStringLiteral("%1 · %2 · 左键框选，右键长按拖动平移 · 观察日 %3")
              .arg(zoomButton_->text(), name, dateText(project_.today()))
        : QStringLiteral("%1 · %2 · 观察日 %3").arg(project_.scopeTitle(), name, dateText(project_.today()));
    statusBar()->showMessage(message);
}

void MainWindow::openCanvas() {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("打开画布"), canvasPath_,
                                                      QStringLiteral("画布文件 (*.json)"));
    if (path.isEmpty() || !confirmSaveChanges()) return;

    QString error;
    auto file = CanvasFile::open(path, &error);
    if (!file.project) {
        QMessageBox::warning(this, QStringLiteral("无法打开画布"), QStringLiteral("%1\n%2").arg(path, error));
        return;
    }
    canvasHistory_.clear();
    backButton_->hide();
    canvasPath_ = path;
    project_.replaceWith(std::move(*file.project));
    rebuildPlanButtons();
    metrics_->followScope(project_.scope(), true);
    setPage(0);
    graph_->restoreCameras(std::move(file.cameras));
    savedProject_ = project_.toJson();
    statusBar()->showMessage(QStringLiteral("已打开画布 %1").arg(QFileInfo(path).fileName()), 5000);
}

bool MainWindow::saveCanvas(bool choosePath) {
    QString path = canvasPath_;
    if (choosePath || path.isEmpty()) {
        const QString suggestion = path.isEmpty() ? project_.title() + QStringLiteral(".json") : path;
        path = chooseSavePath(this, QStringLiteral("保存画布"), suggestion,
                              QStringLiteral("画布文件 (*.json)"), QStringLiteral("json"));
    }
    if (path.isEmpty()) return false;
    QString error;
    if (!CanvasFile::save(path, project_, graph_->cameras(), &error)) {
        QMessageBox::warning(this, QStringLiteral("无法保存画布"), QStringLiteral("%1\n%2").arg(path, error));
        return false;
    }
    canvasPath_ = path;
    savedProject_ = project_.toJson();
    statusBar()->showMessage(QStringLiteral("已保存画布 %1").arg(QFileInfo(path).fileName()), 5000);
    return true;
}

void MainWindow::exportCanvas() {
    const QString name = QStringLiteral("%1 - %2.png").arg(project_.title(), project_.scopeTitle());
    const QString suggestion = canvasPath_.isEmpty() ? name : QFileInfo(canvasPath_).dir().filePath(name);
    const QString path = chooseSavePath(this, QStringLiteral("导出画布图片"), suggestion,
                                       QStringLiteral("PNG 图片 (*.png)"), QStringLiteral("png"));
    if (path.isEmpty()) return;
    const QImage image = graph_->renderCanvas();
    QString error;
    if (image.isNull()) {
        error = QStringLiteral("无法分配画布图片所需的内存。");
    } else {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            error = file.errorString();
        } else {
            QImageWriter writer(&file, "png");
            if (!writer.write(image)) error = writer.errorString();
            else if (!file.commit()) error = file.errorString();
        }
    }
    if (!error.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("无法导出图片"), QStringLiteral("%1\n%2").arg(path, error));
        return;
    }
    statusBar()->showMessage(QStringLiteral("已导出图片 %1").arg(QFileInfo(path).fileName()), 5000);
}

bool MainWindow::confirmSaveChanges() {
    if (savedProject_ == project_.toJson()) return true;
    QMessageBox box(QMessageBox::Question, QStringLiteral("保存画布"),
                    QStringLiteral("项目数据或布局有未保存的修改。要先保存画布吗？"),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    box.button(QMessageBox::Save)->setText(QStringLiteral("保存"));
    box.button(QMessageBox::Discard)->setText(QStringLiteral("放弃更改"));
    box.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
    box.setDefaultButton(QMessageBox::Save);
    const int choice = box.exec();
    return choice == QMessageBox::Discard || (choice == QMessageBox::Save && saveCanvas(false));
}

void MainWindow::locate(const QString &id, bool switchPlan) {
    const Project::Node *node = project_.node(id);
    if (!node || node->archived) return;
    if (switchPlan && node->planId != project_.scope()) {
        canvasHistory_.append({project_.scope(), project_.selectedId(), graph_->transform(),
                              graph_->cameraCenter(), graph_->highlightedIds()});
        backButton_->show();
    }
    project_.reveal(id);
    if (switchPlan || !project_.visibleOnCanvas(project_.scope(), id)) project_.setScope(node->planId);
    setPage(0);
    project_.setSelectedId(id);
    graph_->setSelected(id);
    graph_->setHighlight(project_.explicitNeighbors(id));
    graph_->centerOnId(id);
    graph_->setFocus(Qt::OtherFocusReason);
}

void MainWindow::openSearch() {
    const QString id = searchNodesDialog(this, &project_);
    if (!id.isEmpty()) locate(id, false);
}

void MainWindow::returnToCanvas() {
    if (canvasHistory_.isEmpty()) return;
    const CanvasLocation location = canvasHistory_.takeLast();
    backButton_->setVisible(!canvasHistory_.isEmpty());
    project_.setScope(location.scope);
    setPage(0);
    const auto *node = project_.node(location.id);
    project_.setSelectedId(node && !node->archived ? location.id : QString());
    graph_->setSelected(project_.selectedId());
    graph_->setHighlight(location.highlight);
    graph_->restoreCamera(location.transform, location.center);
    graph_->setFocus(Qt::OtherFocusReason);
}

void MainWindow::openScope(const QString &scope) {
    if (!scope.isEmpty()) project_.setScope(scope);
}

void MainWindow::setPage(int index) {
    page_ = index;
    stack_->setCurrentIndex(index);
    if (index == 0) graph_->showReady();
    detail_->setReadOnly(index == 2);
    detail_->sync(false);
    refreshChrome();
    refreshStatus();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (!confirmSaveChanges()) {
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);
    if (laidOut_) return;
    laidOut_ = true;
    resizeDocks({planDock_}, {220}, Qt::Horizontal);
    resizeDocks({followDock_}, {360}, Qt::Horizontal);
    resizeDocks({followDock_, detailDock_}, {280, 420}, Qt::Vertical);
    QTimer::singleShot(0, this, [this] {
        graph_->showReady();
        defaultDocks_ = saveState();
    });
}
