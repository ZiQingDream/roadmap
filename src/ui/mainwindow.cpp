#include "mainwindow.hpp"

#include "dialogs.hpp"
#include "graphview.hpp"
#include "panels.hpp"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QDockWidget>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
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
    explicit LegendBar(QWidget *parent = nullptr) : ThemeHook(parent) { setFixedHeight(40); }
    void apply(const Theme &theme) override { theme_ = theme; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), theme_.surface);
        painter.setFont(appFont(10.5));
        int x = 16;
        auto key = [&](const QString &label, auto draw) {
            draw(x + 8, 20);
            painter.setPen(theme_.muted);
            painter.setFont(appFont(10.5));
            const int textWidth = painter.fontMetrics().horizontalAdvance(label);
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

}  // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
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
    pageTitle_->setFont(appFont(13.5, QFont::Medium));
    auto *addEdge = makeButton(QStringLiteral("新增依赖"), QStringLiteral("secondary"), header);
    addEdge->setToolTip(QStringLiteral("可在图中拖动右侧连接点到后续节点的左侧连接点，或在表单中选择节点"));
    headerLayout->addWidget(pageTitle_);
    headerLayout->addStretch();
    headerLayout->addWidget(addEdge);
    graph_ = new GraphView(&project_, graphPage);
    legend_ = new LegendBar(graphPage);
    auto *legend = static_cast<LegendBar *>(legend_);
    auto *legendHost = bar(QStringLiteral("legendBar"));
    auto *legendLayout = new QHBoxLayout(legendHost);
    legendLayout->setContentsMargins(0, 0, 8, 0);
    legend->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    zoomLabel_ = new QLabel(QStringLiteral("100%"), legendHost);
    zoomLabel_->setFont(appFont(10.5));
    zoomLabel_->setProperty("role", "muted");
    zoomLabel_->setMinimumWidth(48);
    zoomLabel_->setAlignment(Qt::AlignCenter);
    auto *zoomOut = makeButton(QStringLiteral("−"), QStringLiteral("quiet"), legendHost);
    auto *zoomIn = makeButton(QStringLiteral("+"), QStringLiteral("quiet"), legendHost);
    auto *fit = makeButton(QStringLiteral("适配"), QStringLiteral("quiet"), legendHost);
    legendLayout->addWidget(legend, 1);
    legendLayout->addWidget(zoomOut);
    legendLayout->addWidget(zoomLabel_);
    legendLayout->addWidget(zoomIn);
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
        graph_->setSelected(project_.selectedId());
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
    connect(graph_, &GraphView::nodeSelected, this, [this](const QString &id) {
        graph_->clearHighlight();
        project_.setSelectedId(id);
    });
    const auto editNode = [this](const QString &id) {
        project_.setSelectedId(id);
        editNodeDialog(this, &project_, id);
    };
    connect(graph_, &GraphView::nodeEditRequested, this, editNode);
    connect(graph_, &GraphView::dependencyAddRequested, this, [this](const QString &from, const QString &to) {
        QString error;
        if (!project_.addEdge(from, to, &error))
            QMessageBox::warning(this, QStringLiteral("无法新增依赖"), error);
    });
    connect(graph_, &GraphView::dependencyRemoveRequested, this, [this](const QString &from, const QString &to) {
        removeDependencyDialog(this, &project_, from, to);
    });
    connect(graph_, &GraphView::zoomChanged, this, [this](qreal scale) {
        zoomLabel_->setText(QStringLiteral("%1%").arg(qRound(scale * 100)));
        refreshStatus();
    });
    connect(addEdge, &QPushButton::clicked, this, [this] { dependencyDialog(this, &project_); });
    connect(zoomIn, &QPushButton::clicked, this, [this] { graph_->zoomBy(1.12); });
    connect(zoomOut, &QPushButton::clicked, this, [this] { graph_->zoomBy(1 / 1.12); });
    connect(fit, &QPushButton::clicked, this, [this] { graph_->fitAll(); });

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

    auto *locateShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_L), this);
    connect(locateShortcut, &QShortcut::activated, this, [this] {
        if (!project_.selectedId().isEmpty()) locate(project_.selectedId(), false);
    });
    auto *fitShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_0), this);
    connect(fitShortcut, &QShortcut::activated, graph_, &GraphView::fitAll);
    new QShortcut(QKeySequence(Qt::Key_F6), this, [this] {
        QWidget *panes[] = {planDock_, stack_, followDock_, detailDock_};
        QWidget *focus = QApplication::focusWidget();
        int index = 0;
        for (int i = 0; i < 4; ++i) {
            if (panes[i]->isAncestorOf(focus) || panes[i] == focus) index = (i + 1) % 4;
        }
        panes[index]->setFocus(Qt::TabFocusReason);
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
    file->addAction(QStringLiteral("重置示例"), this, [this] {
        auto box = new QMessageBox(QMessageBox::Warning, QStringLiteral("重置示例"),
                                   QStringLiteral("重置将清除任务修改、跟进与投入记录，以及各画布的试用布局。"),
                                   QMessageBox::Cancel, this);
        auto *confirm = box->addButton(QStringLiteral("确认重置"), QMessageBox::AcceptRole);
        box->button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
        box->setDefaultButton(qobject_cast<QPushButton *>(box->button(QMessageBox::Cancel)));
        box->exec();
        const bool accepted = box->clickedButton() == confirm;
        delete box;
        if (accepted) project_.reset();
    });
    file->addSeparator();
    file->addAction(QStringLiteral("退出"), this, &QWidget::close);

    auto *edit = menuBar()->addMenu(QStringLiteral("编辑"));
    auto *undo = edit->addAction(QStringLiteral("撤销"));
    undo->setShortcut(QKeySequence::Undo);
    undo->setEnabled(false);
    auto *redo = edit->addAction(QStringLiteral("重做"));
    redo->setShortcut(QKeySequence::Redo);
    redo->setEnabled(false);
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
    help->addAction(QStringLiteral("关于"), this, [this] {
        QMessageBox::information(this, QStringLiteral("项目路线图工作台"),
                                 QStringLiteral("桌面工作台界面。当前打开的是内置示例「产品发布」。"));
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
    auto *title = new QLabel(QStringLiteral("产品发布"), identity);
    title->setFont(appFont(15, QFont::Medium));
    scopeLabel_ = new QLabel(QStringLiteral("发布计划"), identity);
    scopeLabel_->setFont(appFont(10.5));
    scopeLabel_->setProperty("role", "muted");
    identityLayout->addWidget(title);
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
    const QStringList names = {QStringLiteral("画布"), QStringLiteral("任务清单"), QStringLiteral("时间轴")};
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
    auto *planLayout = new QVBoxLayout(planBody);
    planLayout->setContentsMargins(12, 12, 12, 12);
    planLayout->setSpacing(6);
    plans_ = new QButtonGroup(this);
    plans_->setExclusive(true);
    for (const auto &plan : project_.plans()) {
        auto *button = new QPushButton(plan.second, planBody);
        button->setObjectName(QStringLiteral("planButton"));
        button->setCheckable(true);
        button->setProperty("scope", plan.first);
        button->setCursor(Qt::PointingHandCursor);
        button->setFont(appFont(12, QFont::Medium));
        plans_->addButton(button);
        planLayout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, id = plan.first] { project_.setScope(id); });
    }
    planLayout->addSpacing(8);
    auto *overview = new QPushButton(QStringLiteral("总图"), planBody);
    overview->setObjectName(QStringLiteral("planButton"));
    overview->setCheckable(true);
    overview->setProperty("scope", QStringLiteral("all"));
    overview->setCursor(Qt::PointingHandCursor);
    overview->setFont(appFont(12, QFont::Medium));
    plans_->addButton(overview);
    planLayout->addWidget(overview);
    planLayout->addStretch();
    connect(overview, &QPushButton::clicked, this, [this] { project_.setScope(QStringLiteral("all")); });
    planDock_->setWidget(planBody);
    planDock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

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
    scopeLabel_->setText(scope);
    if (pageTitle_) {
        const QString page = page_ == 1 ? QStringLiteral("任务清单") : page_ == 2 ? QStringLiteral("时间轴") : scope;
        pageTitle_->setText(page);
    }
    setWindowTitle(QStringLiteral("%1 — %2 — 项目路线图工作台").arg(project_.title(), scope));
    for (auto *button : plans_->buttons()) button->setChecked(button->property("scope").toString() == project_.scope());
    if (QAbstractButton *page = pages_->button(page_)) page->setChecked(true);
}

void MainWindow::refreshStatus() {
    const Project::Node *node = project_.node(project_.selectedId());
    const QString name = node ? node->title : QStringLiteral("未选择");
    statusBar()->showMessage(QStringLiteral("示例会话 · %1 · %2 · 观察日 %3")
                                 .arg(zoomLabel_ ? zoomLabel_->text() : QStringLiteral("100%"), name, dateText(project_.today())));
}

void MainWindow::locate(const QString &id, bool switchPlan) {
    const Project::Node *node = project_.node(id);
    if (!node) return;
    project_.reveal(id);
    if (switchPlan || !project_.visibleOnCanvas(project_.scope(), id)) project_.setScope(node->planId);
    setPage(0);
    project_.setSelectedId(id);
    graph_->setHighlight(project_.explicitNeighbors(id));
    graph_->centerOnId(id);
}

void MainWindow::openScope(const QString &scope) {
    if (!scope.isEmpty()) project_.setScope(scope);
}

void MainWindow::setPage(int index) {
    page_ = index;
    stack_->setCurrentIndex(index);
    detail_->setReadOnly(index == 2);
    detail_->sync(false);
    refreshChrome();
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
