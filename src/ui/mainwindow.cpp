#include "mainwindow.hpp"
#include "../logging.hpp"

#include "canvasfile.hpp"
#include "dialogs.hpp"
#include "graphview.hpp"
#include "panels.hpp"
#include "taskpicker.hpp"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageWriter>
#include <QLabel>
#include <QLoggingCategory>
#include <QMenu>
#include <QMenuBar>
#include <QDialog>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
#include <QShortcut>
#include <QShowEvent>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyleOptionButton>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

#include <optional>

namespace {

Q_LOGGING_CATEGORY(canvasExportLog, "roadmap.canvas.export")

class BrandMark : public ThemeHook {
public:
    explicit BrandMark(QWidget *parent = nullptr) : ThemeHook(parent) { setFixedSize(49, 49); }
    void apply(const Theme &theme) override { theme_ = theme; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(23, 23);
        painter.rotate(-6);
        const QRectF frame(-19, -19, 39, 39);
        painter.setPen(Qt::NoPen);
        painter.setBrush(theme_.shadow);
        painter.drawRoundedRect(frame.translated(2, 2), 5, 5);
        painter.setPen(QPen(theme_.focus, 1.3));
        painter.setBrush(theme_.soft);
        painter.drawRoundedRect(frame, 5, 5);
        painter.rotate(5);
        drawSketchIcon(painter, SketchIcon::Brand, QRectF(-13, -13, 27, 27), theme_.interactive);
    }

private:
    Theme theme_ = Theme::light();
};

class SketchTitle : public QLabel {
public:
    using QLabel::QLabel;

protected:
    void paintEvent(QPaintEvent *event) override {
        QLabel::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const int end = qMin(width() - 1, fontMetrics().horizontalAdvance(text()) + 11);
        const int y = height() - 3;
        QPainterPath stroke(QPointF(2, y));
        stroke.quadTo(end * .46, y - 4, end, y - 3);
        painter.setPen(QPen(palette().color(QPalette::Link), 1.6, Qt::SolidLine, Qt::RoundCap));
        painter.drawPath(stroke);
        painter.setOpacity(.55);
        painter.setPen(QPen(palette().color(QPalette::Link), .8));
        painter.drawPath(stroke.translated(2, 2));
    }
};

class ProgressNote : public QFrame {
public:
    using QFrame::QFrame;

    void setTheme(const Theme &theme) { theme_ = theme; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(theme_.outline, 1));
        painter.setBrush(theme_.warningSoft);
        painter.drawRoundedRect(QRectF(rect()).adjusted(.5, 6, -.5, -.5), 4, 4);
        painter.translate(width() / 2.0, 7);
        painter.rotate(-7);
        const QPolygonF tape(QVector<QPointF>{{-22,-5}, {20,-6}, {23,5}, {-21,6}, {-20,1}});
        painter.setPen(Qt::NoPen);
        painter.setBrush(theme_.warningSoft);
        painter.drawPolygon(tape);
        QPainterPath mask;
        mask.addPolygon(tape);
        painter.setClipPath(mask);
        painter.setPen(QPen(theme_.shadow, .8));
        for (int x = -22; x < 24; x += 4) painter.drawLine(x, -6, x, 6);
    }

private:
    Theme theme_ = Theme::light();
};

class PlanButton final : public QPushButton {
public:
    PlanButton(const QString &name, QWidget *parent) : QPushButton(parent), name_(name) {
        setObjectName(QStringLiteral("planButton"));
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFont(appFont(10.5, QFont::Medium));
        setMinimumHeight(42);
    }

    void setCount(int count) {
        count_ = QString::number(count);
        setAccessibleName(QStringLiteral("%1，%2 个节点").arg(name_, count_));
        setToolTip(accessibleName());
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QStyleOptionButton option;
        initStyleOption(&option);
        option.icon = {};
        QPainter painter(this);
        style()->drawControl(QStyle::CE_PushButton, &option, &painter, this);
        const auto mode = isChecked() ? QIcon::Selected : QIcon::Normal;
        icon().paint(&painter, QRect(9, (height() - 17) / 2, 17, 17), Qt::AlignCenter, mode);
        const QFont countFont = numberFont(10.5);
        const int countWidth = QFontMetrics(countFont).horizontalAdvance(count_);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.setFont(countFont);
        painter.drawText(QRect(width() - countWidth - 10, 0, countWidth, height()), Qt::AlignVCenter, count_);
        painter.setFont(font());
        if (isChecked()) painter.setPen(palette().color(QPalette::Link));
        const int available = qMax(0, width() - 47 - countWidth);
        painter.drawText(QRect(34, 0, available, height()), Qt::AlignVCenter,
                         fontMetrics().elidedText(name_, Qt::ElideRight, available));
    }

private:
    QString name_;
    QString count_;
};

class LegendBar : public ThemeHook {
public:
    explicit LegendBar(QWidget *parent = nullptr) : ThemeHook(parent) {
        setFixedHeight(44);
        setToolTip(QStringLiteral("任务、里程碑、同一画布上的依赖"));
    }
    void apply(const Theme &theme) override { theme_ = theme; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setFont(appFont(9.5));
        int x = 10;
        auto key = [&](const QString &label, auto draw) {
            painter.setFont(appFont(9.5));
            const int textWidth = painter.fontMetrics().horizontalAdvance(label);
            if (x + 18 + textWidth > width()) {
                x = width();
                return;
            }
            draw(x + 7, 22);
            painter.setPen(theme_.muted);
            painter.drawText(x + 18, 14, textWidth + 2, 17, Qt::AlignVCenter, label);
            x += 18 + textWidth + 11;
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
        key(QStringLiteral("依赖"), [&](int cx, int cy) {
            painter.setPen(QPen(theme_.link, 1.4));
            painter.drawLine(cx - 8, cy, cx + 6, cy);
        });
    }

private:
    Theme theme_ = Theme::light();
};

void bindIcon(QPushButton *button, SketchIcon icon, int size = 17) {
    button->setProperty("sketchIcon", int(icon));
    button->setIconSize(QSize(size, size));
}

QPushButton *iconButton(const QString &label, SketchIcon icon, QWidget *parent, int width = 34) {
    auto *button = makeButton({}, QStringLiteral("quiet"), parent);
    button->setFixedWidth(width);
    button->setAccessibleName(label);
    button->setToolTip(label);
    bindIcon(button, icon);
    return button;
}

void paperShadow(QWidget *widget, const Theme &theme) {
    auto *shadow = new QGraphicsDropShadowEffect(widget);
    shadow->setBlurRadius(1);
    shadow->setOffset(2, 3);
    shadow->setColor(theme.shadow);
    widget->setGraphicsEffect(shadow);
}

QHBoxLayout *dockHeading(QDockWidget *dock, SketchIcon icon) {
    auto *host = new QWidget(dock);
    auto *outer = new QVBoxLayout(host);
    outer->setContentsMargins(20, icon == SketchIcon::Page ? 17 : 0, 20, 0);
    auto *title = new QFrame(host);
    title->setObjectName(QStringLiteral("dockHeading"));
    outer->addWidget(title);
    auto *layout = new QHBoxLayout(title);
    layout->setContentsMargins(2, 2, 2, 4);
    layout->setSpacing(7);
    auto *symbol = new QLabel(title);
    symbol->setProperty("sketchIcon", int(icon));
    symbol->setFixedSize(18, 18);
    layout->addWidget(symbol);
    auto *label = new QLabel(dock->windowTitle(), title);
    label->setFont(appFont(10.5, QFont::DemiBold));
    layout->addWidget(label, 1);
    dock->setTitleBarWidget(host);
    return layout;
}

enum class Decision { Cancel, Accept, Discard };

Decision prompt(QWidget *parent, const QString &title, const QString &message,
                const QString &accept = {}, const QString &discard = {}) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(420);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(18);
    auto *body = new QLabel(message, &dialog);
    body->setTextFormat(Qt::PlainText);
    body->setWordWrap(true);
    body->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(body);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    layout->addLayout(buttons);
    const auto add = [&](const QString &text, const QString &role, Decision result) {
        auto *button = makeButton(text, role, &dialog);
        buttons->addWidget(button);
        QObject::connect(button, &QPushButton::clicked, &dialog, [&dialog, result] { dialog.done(int(result)); });
        return button;
    };
    auto *confirm = add(accept.isEmpty() ? QStringLiteral("确定") : accept, QStringLiteral("primary"), Decision::Accept);
    if (!discard.isEmpty()) add(discard, QStringLiteral("secondary"), Decision::Discard);
    if (!accept.isEmpty()) {
        auto *cancel = add(QStringLiteral("取消"), QStringLiteral("quiet"), Decision::Cancel);
        auto *safe = discard.isEmpty() ? cancel : confirm;
        safe->setDefault(true);
        safe->setFocus();
    }
    return static_cast<Decision>(dialog.exec());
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

MainWindow::MainWindow(Project::InitialContent content, QWidget *parent)
    : QMainWindow(parent), project_(content), savedProject_(CanvasFile::encodeProject(project_)) {
    resize(1440, 900);
    setMinimumSize(1024, 680);
    buildToolbar();
    buildDocks();

    auto *workspace = new QWidget(this);
    auto *workspaceLayout = new QVBoxLayout(workspace);
    workspaceLayout->setContentsMargins(25, 20, 25, 7);
    workspaceLayout->setSpacing(12);
    auto *header = new QWidget(workspace);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(1, 0, 0, 2);
    headerLayout->setSpacing(6);
    auto *heading = new QVBoxLayout;
    heading->setSpacing(0);
    pageLabel_ = new QLabel(header);
    pageLabel_->setFont(appFont(9));
    pageLabel_->setProperty("role", "muted");
    pageTitle_ = new SketchTitle(header);
    pageTitle_->setTextFormat(Qt::PlainText);
    pageTitle_->setFont(displayFont(32, true));
    pageTitle_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    pageTitle_->setContentsMargins(0, 0, 9, 6);
    heading->addWidget(pageLabel_);
    heading->addWidget(pageTitle_);
    headerLayout->addLayout(heading, 1);
    pageLabel_->setTextFormat(Qt::RichText);
    pageLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    pageLabel_->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    connect(pageLabel_, &QLabel::linkActivated, this, [this](const QString &index) {
        if (index == QStringLiteral("more")) {
            QMenu menu(this);
            for (const auto &id : ancestors_)
                menu.addAction(project_.path(id), this, [this, id] { navigate(id); });
            menu.exec(pageLabel_->mapToGlobal(pageLabel_->rect().bottomLeft()));
        } else {
            navigate(ancestors_.value(index.toInt()));
        }
    });
    backButton_ = iconButton(QStringLiteral("后退"), SketchIcon::Back, header);
    backButton_->setToolTip(QStringLiteral("返回原画布和视角（Alt+←）"));
    forwardButton_ = iconButton(QStringLiteral("前进"), SketchIcon::Arrow, header);
    forwardButton_->setToolTip(QStringLiteral("前进（Alt+→）"));
    upButton_ = makeButton(QStringLiteral("上级"), QStringLiteral("quiet"), header);
    upButton_->setAccessibleName(QStringLiteral("返回上级"));
    upButton_->setToolTip(QStringLiteral("返回上级画布"));
    headerLayout->addWidget(backButton_);
    headerLayout->addWidget(forwardButton_);
    headerLayout->addWidget(upButton_);
    connect(backButton_, &QPushButton::clicked, this, [this] { visitHistory(false); });
    connect(forwardButton_, &QPushButton::clicked, this, [this] { visitHistory(true); });
    connect(upButton_, &QPushButton::clicked, this, [this] { navigate(project_.canvasOf(project_.canvas())); });

    graphActions_ = new QWidget(header);
    auto *graphActions = new QHBoxLayout(graphActions_);
    graphActions->setContentsMargins(0, 0, 0, 0);
    graphActions->setSpacing(7);
    headerLayout->addWidget(graphActions_);
    workspaceLayout->addWidget(header);

    auto *board = new QFrame(workspace);
    board->setObjectName(QStringLiteral("board"));
    auto *boardLayout = new QVBoxLayout(board);
    boardLayout->setContentsMargins(2, 2, 2, 2);
    boardLayout->setSpacing(0);
    auto *graphPage = new QWidget(board);
    auto *graphLayout = new QVBoxLayout(graphPage);
    graphLayout->setContentsMargins(0, 0, 0, 0);
    graphLayout->setSpacing(0);
    graph_ = new GraphView(&project_, graphPage);
    auto *overlay = new QVBoxLayout(graph_->viewport());
    addChild_ = makeButton(QStringLiteral("新建子任务"), QStringLiteral("primary"), graph_->viewport());
    bindIcon(addChild_, SketchIcon::Plus);
    overlay->addWidget(addChild_, 0, Qt::AlignCenter);
    auto *createMenu = new QMenu(createButton_);
    createButton_->setMenu(createMenu);
    const auto createHere = [this](const QString &kind) {
        const auto scope = page_ == TaskListPage ? list_->scope() : project_.canvas();
        createTask(kind, scope == project_.scope() ? QString() : scope, graph_->newNodePosition(scope));
    };
    createTaskAction_ = createMenu->addAction(QStringLiteral("任务…"), this, [createHere] { createHere("task"); });
    createMilestoneAction_ = createMenu->addAction(QStringLiteral("里程碑…"), this, [createHere] { createHere("milestone"); });
    connect(addChild_, &QPushButton::clicked, createTaskAction_, &QAction::trigger);
    createMenu->addSeparator();
    createMenu->addAction(createPlanAction_);
    auto *addEdge = makeButton(QStringLiteral("新增依赖"), QStringLiteral("secondary"), graphActions_);
    bindIcon(addEdge, SketchIcon::Link);
    addEdge->setToolTip(QStringLiteral("可在图中拖动右侧连接点到后续节点的左侧连接点，或在表单中选择节点"));
    auto *layoutButton = makeButton(QStringLiteral("布局"), QStringLiteral("secondary"), graphActions_);
    bindIcon(layoutButton, SketchIcon::Align);
    auto *layoutMenu = new QMenu(layoutButton);
    layoutButton->setMenu(layoutMenu);
    auto *alignLeft = layoutMenu->addAction(QStringLiteral("左对齐"), graph_, [this] { graph_->arrangeSelection(Qt::Horizontal, false); });
    auto *alignTop = layoutMenu->addAction(QStringLiteral("顶端对齐"), graph_, [this] { graph_->arrangeSelection(Qt::Vertical, false); });
    auto *spaceHorizontal = layoutMenu->addAction(QStringLiteral("水平等距分布"), graph_, [this] { graph_->arrangeSelection(Qt::Horizontal, true); });
    auto *spaceVertical = layoutMenu->addAction(QStringLiteral("垂直等距分布"), graph_, [this] { graph_->arrangeSelection(Qt::Vertical, true); });
    layoutMenu->addSeparator();
    layoutMenu->addAction(QStringLiteral("重新布局当前画布"), graph_, &GraphView::relayout);
    auto *sampleLayout = layoutMenu->addAction(QStringLiteral("恢复示例布局并适配"), graph_, &GraphView::restoreSampleLayout);
    connect(layoutMenu, &QMenu::aboutToShow, this, [=] {
        sampleLayout->setVisible(graph_->hasSampleLayout());
        const int count = graph_->movableSelectionCount();
        alignLeft->setEnabled(count >= 2);
        alignTop->setEnabled(count >= 2);
        spaceHorizontal->setEnabled(count >= 3);
        spaceVertical->setEnabled(count >= 3);
    });
    graphActions->addWidget(addEdge);
    graphActions->addWidget(layoutButton);
    legend_ = new LegendBar(graphPage);
    auto *legend = static_cast<LegendBar *>(legend_);
    auto *legendHost = new QWidget(graphPage);
    legendHost->setObjectName(QStringLiteral("legendBar"));
    auto *legendLayout = new QHBoxLayout(legendHost);
    legendLayout->setContentsMargins(0, 1, 7, 0);
    legendLayout->setSpacing(1);
    legend->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    zoomButton_ = makeButton(QStringLiteral("100%"), QStringLiteral("quiet"), legendHost);
    zoomButton_->setToolTip(QStringLiteral("恢复到 100% 缩放"));
    zoomButton_->setAccessibleDescription(QStringLiteral("显示当前缩放比例，按下恢复到 100%"));
    zoomButton_->setMinimumWidth(56);
    auto *zoomOut = iconButton(QStringLiteral("缩小"), SketchIcon::Minus, legendHost, 29);
    auto *zoomIn = iconButton(QStringLiteral("放大"), SketchIcon::Plus, legendHost, 29);
    auto *fit = iconButton(QStringLiteral("适配全部"), SketchIcon::Fit, legendHost);
    fit->setToolTip(QStringLiteral("适配全部（Ctrl+0）"));
    auto *fitSelection = iconButton(QStringLiteral("聚焦所选"), SketchIcon::Focus, legendHost);
    legendLayout->addWidget(legend, 1);
    legendLayout->addWidget(zoomOut);
    legendLayout->addWidget(zoomButton_);
    legendLayout->addWidget(zoomIn);
    legendLayout->addWidget(fitSelection);
    legendLayout->addWidget(fit);
    fitSelection->setEnabled(false);
    graphLayout->addWidget(graph_, 1);
    graphLayout->addWidget(legendHost);

    list_ = new TaskListPanel(&project_, this);
    timeline_ = new TimelinePanel(&project_, this);
    stack_ = new QStackedWidget(this);
    stack_->addWidget(graphPage);
    stack_->addWidget(list_);
    stack_->addWidget(timeline_);
    emptyPage_ = new QWidget(stack_);
    auto *emptyLayout = new QVBoxLayout(emptyPage_);
    auto *emptyMessage = new QLabel(QStringLiteral("当前项目还没有计划"), emptyPage_);
    emptyMessage->setFont(appFont(12));
    auto *firstPlan = makeButton(QStringLiteral("新建计划"), QStringLiteral("primary"), emptyPage_);
    connect(firstPlan, &QPushButton::clicked, createPlanAction_, &QAction::trigger);
    emptyLayout->addStretch();
    emptyLayout->addWidget(emptyMessage, 0, Qt::AlignHCenter);
    emptyLayout->addWidget(firstPlan, 0, Qt::AlignHCenter);
    emptyLayout->addStretch();
    stack_->addWidget(emptyPage_);
    boardLayout->addWidget(stack_);
    workspaceLayout->addWidget(board, 1);
    status_ = new QStatusBar(workspace);
    status_->setSizeGripEnabled(false);
    status_->setFont(appFont(9));
    workspaceLayout->addWidget(status_);
    setCentralWidget(workspace);

    connect(&project_, &Project::changed, this, [this, legend] {
        refreshChrome();
        graph_->sync();
        follow_->sync();
        detail_->sync(false);
        list_->sync();
        timeline_->sync();
        metrics_->followScope(project_.scope());
        legend->apply(theme_);
        refreshStatus();
    });
    connect(&project_, &Project::selectionChanged, this, [this] {
        graph_->setSelected(project_.selectedId());
        follow_->updateSelection();
        refreshDetailActions();
        detail_->sync(true);
        list_->updateSelection();
        timeline_->update();
        refreshStatus();
    });
    graph_->allowChange = [this] { return resolveDraft(); };
    connect(graph_, &GraphView::nodeSelected, this, [this](const QString &id) { inspect(id); });
    connect(graph_, &GraphView::enterRequested, this, &MainWindow::navigate);
    connect(graph_, &GraphView::moveRequested, this, &MainWindow::moveTask);
    connect(graph_, &GraphView::milestoneRequested, this, &MainWindow::setMilestone);
    connect(graph_, &GraphView::selectionCountChanged, this, [this, fitSelection] {
        fitSelection->setEnabled(graph_->selectionCount() > 0);
        refreshStatus();
    });
    connect(graph_, &GraphView::nodeCreateRequested, this, &MainWindow::createTask);
    connect(graph_, &GraphView::followRequested, this, &MainWindow::recordFollow);
    connect(graph_, &GraphView::locateRequested, this, &MainWindow::locate);
    connect(graph_, &GraphView::interactionMessage, this, [this](const QString &message) {
        status_->showMessage(message, 5000);
    });
    const auto editNode = [this](const QString &id) { inspect(id, true); };
    connect(graph_, &GraphView::nodeEditRequested, this, editNode);
    connect(graph_, &GraphView::dependencyAddRequested, this, [this](const QString &from, const QString &to) {
        if (!resolveDraft()) return;
        QString error;
        if (project_.addEdge(from, to, &error))
            status_->showMessage(QStringLiteral("依赖已添加，可撤销"), 5000);
        else
            status_->showMessage(error, 5000);
    });
    const auto removeEdge = [this](const QString &from, const QString &to) {
        if (resolveDraft()) removeDependencyDialog(this, &project_, from, to);
    };
    connect(graph_, &GraphView::dependencyRemoveRequested, this, removeEdge);
    connect(graph_, &GraphView::zoomChanged, this, [this](qreal scale) {
        zoomButton_->setText(QStringLiteral("%1%").arg(qRound(scale * 100)));
        refreshStatus();
    });
    connect(addEdge, &QPushButton::clicked, this, [this] { if (resolveDraft()) dependencyDialog(this, &project_); });
    connect(zoomIn, &QPushButton::clicked, this, [this] { graph_->zoomBy(1.12); });
    connect(zoomOut, &QPushButton::clicked, this, [this] { graph_->zoomBy(1 / 1.12); });
    connect(fit, &QPushButton::clicked, graph_, &GraphView::fitAll);
    connect(fitSelection, &QPushButton::clicked, graph_, &GraphView::fitSelection);
    connect(zoomButton_, &QPushButton::clicked, graph_, &GraphView::resetZoom);

    const auto selectTask = [this](const QString &id) { inspect(id); };
    connect(follow_, &FollowPanel::openRequested, this, selectTask);
    connect(follow_, &FollowPanel::recordRequested, this, &MainWindow::recordFollow);
    connect(detail_, &DetailPanel::subtaskRequested, this, [this](const QString &id) {
        createTask(QStringLiteral("task"), id, graph_->newNodePosition(id));
    });
    connect(detail_, &DetailPanel::enterRequested, this, &MainWindow::navigate);
    connect(detail_, &DetailPanel::parentRequested, this, [this] {
        if (!resolveDraft()) return;
        if (const auto *task = project_.node(project_.inspectedId()))
            project_.previewTask(task->parentId);
    });
    connect(detail_, &DetailPanel::locateInListRequested, this, &MainWindow::locateInList);
    connect(detail_, &DetailPanel::locateRequested, this, &MainWindow::locate);
    connect(detail_, &DetailPanel::followRequested, this, &MainWindow::recordFollow);
    connect(detail_, &DetailPanel::addDependencyRequested, this, [this](const QString &id) {
        if (resolveDraft()) dependencyDialog(this, &project_, id);
    });
    connect(detail_, &DetailPanel::removeDependencyRequested, this, removeEdge);
    connect(detail_, &DetailPanel::selectRequested, this, &MainWindow::locate);
    connect(list_, &TaskListPanel::menuRequested, this, &MainWindow::showListMenu);
    connect(list_, &TaskListPanel::openRequested, this, selectTask);
    connect(list_, &TaskListPanel::editRequested, this, editNode);
    connect(timeline_, &TimelinePanel::openRequested, this, selectTask);

    auto *searchShortcut = new QShortcut(QKeySequence::Find, this);
    connect(searchShortcut, &QShortcut::activated, this, &MainWindow::openSearch);
    auto *backShortcut = new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Left), this);
    connect(backShortcut, &QShortcut::activated, this, [this] { visitHistory(false); });
    auto *forwardShortcut = new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Right), this);
    connect(forwardShortcut, &QShortcut::activated, this, [this] { visitHistory(true); });
    auto *locateShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_L), this);
    connect(locateShortcut, &QShortcut::activated, this, [this] {
        if (!project_.inspectedId().isEmpty()) locate(project_.inspectedId());
    });
    auto *fitShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_0), this);
    connect(fitShortcut, &QShortcut::activated, graph_, &GraphView::fitAll);
    auto *focusShortcut = new QShortcut(QKeySequence(Qt::Key_F6), this);
    connect(focusShortcut, &QShortcut::activated, this, [this] {
        QWidget *center = page_ == 0 ? static_cast<QWidget *>(graph_) : stack_->currentWidget();
        QWidget *panes[] = {planDock_, center, followDock_, detailDock_};
        QWidget *focus = QApplication::focusWidget();
        int index = 0;
        for (int i = 0; i < 4; ++i) {
            if (panes[i]->isAncestorOf(focus) || panes[i] == focus) index = (i + 1) % 4;
        }
        panes[index]->setFocus(Qt::TabFocusReason);
    });

    connect(status_, &QStatusBar::messageChanged, this, [this](const QString &message) {
        if (message.isEmpty()) refreshStatus();
    });
    applyTheme(theme_);
    refreshChrome();
    timeline_->sync();
    refreshStatus();
}

void MainWindow::buildToolbar() {
    auto *menu = menuBar();
    menu->setNativeMenuBar(false);
    auto *file = menu->addMenu(QStringLiteral("文件"));
    createPlanAction_ = file->addAction(QStringLiteral("新建计划…"), this, &MainWindow::createPlan);
    file->addSeparator();
    file->addAction(QStringLiteral("打开画布…"), this, &MainWindow::openCanvas)->setShortcut(QKeySequence::Open);
    file->addAction(QStringLiteral("保存画布"), this, [this] { saveCanvas(false); })->setShortcut(QKeySequence::Save);
    file->addAction(QStringLiteral("画布另存为…"), this, [this] { saveCanvas(true); })->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    exportAction_ = file->addAction(QStringLiteral("导出图片（PNG）…"), this, &MainWindow::exportCanvas);
    file->addSeparator();
    resetAction_ = file->addAction(QStringLiteral("重置示例"), this, [this] {
        if (!confirmSaveChanges()) return;
        if (prompt(this, QStringLiteral("重置示例"), QStringLiteral("将关闭当前项目，打开内置的产品发布示例。"),
                   QStringLiteral("确认重置")) == Decision::Accept) {
            canvasHistory_.clear();
            forwardHistory_.clear();
            canvasPath_.clear();
            detailDock_->hide();
            list_->restoreListFolds({});
            project_.reset();
            rebuildPlanButtons();
            metrics_->followScope(project_.scope(), true);
            setPage(0);
            graph_->restoreCameras({});
            savedProject_ = CanvasFile::encodeProject(project_);
        }
    });
    file->addSeparator();
    file->addAction(QStringLiteral("退出"), this, &QWidget::close);

    auto *edit = menu->addMenu(QStringLiteral("编辑"));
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
        if (!resolveDraft()) return;
        QString error;
        const bool applied = undoing ? project_.undo(&error) : project_.redo(&error);
        if (!applied && !error.isEmpty()) status_->showMessage(error, 5000);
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
    edit->addAction(QStringLiteral("删除依赖…"), this, [this] { if (resolveDraft()) removeDependencyDialog(this, &project_); });
    editActions_ = new QActionGroup(this);
    editActions_->setExclusive(false);
    for (auto *action : edit->actions()) editActions_->addAction(action);

    auto *view = menu->addMenu(QStringLiteral("视图"));
    auto *appearance = new QActionGroup(this);
    auto *light = lightAction_ = view->addAction(QStringLiteral("浅色"));
    auto *dark = darkAction_ = view->addAction(QStringLiteral("深色"));
    light->setCheckable(true);
    dark->setCheckable(true);
    light->setChecked(true);
    appearance->addAction(light);
    appearance->addAction(dark);
    connect(light, &QAction::triggered, this, [this] { applyTheme(Theme::light()); });
    connect(dark, &QAction::triggered, this, [this] { applyTheme(Theme::darkTheme()); });
    view->addSeparator();
    view->addAction(QStringLiteral("停靠近期跟进"), this, [this] {
        followDock_->setFloating(false);
        followDock_->show();
    });
    view->addAction(QStringLiteral("复位停靠"), this, [this] {
        if (!defaultDocks_.isEmpty() && resolveDraft()) restoreState(defaultDocks_);
    });

    auto *help = menu->addMenu(QStringLiteral("帮助"));
    help->addAction(QStringLiteral("画布操作"), this, [this] {
        prompt(this, QStringLiteral("画布操作"),
            QStringLiteral("单击打开属性，双击或点击 › 进入子任务，Ctrl+单击增减选区，Ctrl+拖动空白处框选。\n"
                           "拖动空白处平移，右键打开菜单。滚轮围绕指针缩放。\n"
                           "方向键选择节点，F2 编辑，回车定位，Shift+F10 打开节点菜单。\n"
                           "Ctrl+F 搜索，Ctrl+0 适配全部，Alt+← / → 后退或前进。"));
    });
    help->addAction(QStringLiteral("关于"), this, [this] {
        prompt(this, QStringLiteral("项目路线图工作台"),
                                 QStringLiteral("当前项目为「%1」。").arg(project_.title()));
    });

    auto *toolbar = new QToolBar(QStringLiteral("工作台工具栏"), this);
    toolbar->setObjectName(QStringLiteral("workbenchToolbar"));
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    auto *top = new QFrame(toolbar);
    top->setObjectName(QStringLiteral("topBar"));
    top->setMinimumHeight(82);
    top->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto *topLayout = new QGridLayout(top);
    topLayout->setContentsMargins(23, 10, 21, 10);
    topLayout->setHorizontalSpacing(10);
    topLayout->setColumnStretch(0, 1);
    topLayout->setColumnStretch(2, 1);
    toolbar->addWidget(top);
    addToolBar(Qt::TopToolBarArea, toolbar);

    auto *identity = new QWidget(top);
    auto *identityLayout = new QHBoxLayout(identity);
    identityLayout->setContentsMargins(0, 0, 0, 0);
    identityLayout->setSpacing(8);
    brand_ = new BrandMark(identity);
    identityLayout->addWidget(brand_);
    auto *brandLabels = new QVBoxLayout;
    brandLabels->setSpacing(3);
    auto *brandTitle = new QLabel(QStringLiteral("路线图工作台"), identity);
    brandTitle->setFont(displayFont(15));
    projectTitle_ = new QLabel(project_.title(), identity);
    projectTitle_->setTextFormat(Qt::PlainText);
    projectTitle_->setFont(appFont(9.5));
    projectTitle_->setProperty("role", "muted");
    projectTitle_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    brandLabels->addWidget(brandTitle);
    brandLabels->addWidget(projectTitle_);
    identityLayout->addLayout(brandLabels);
    topLayout->addWidget(identity, 0, 0);

    auto *switcher = new QWidget(top);
    auto *switchLayout = new QHBoxLayout(switcher);
    switchLayout->setContentsMargins(0, 0, 0, 0);
    switchLayout->setSpacing(8);
    pages_ = new QButtonGroup(this);
    const QStringList names = {QStringLiteral("画布"), QStringLiteral("任务清单"), QStringLiteral("甘特图")};
    const SketchIcon icons[] = {SketchIcon::Canvas, SketchIcon::List, SketchIcon::Gantt};
    for (int index = 0; index < names.size(); ++index) {
        auto *button = makeButton(names.at(index), QStringLiteral("segment"), switcher);
        bindIcon(button, icons[index]);
        button->setCheckable(true);
        button->setChecked(index == 0);
        pages_->addButton(button, index);
        connect(button, &QPushButton::clicked, this, [this, index] { setPage(index); });
        switchLayout->addWidget(button);
        view->addAction(names.at(index), this, [this, index] { setPage(index); })->setShortcut(QKeySequence(Qt::CTRL | (Qt::Key_1 + index)));
    }
    topLayout->addWidget(switcher, 0, 1);

    auto *actions = new QWidget(top);
    auto *buttons = new QHBoxLayout(actions);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(6);
    buttons->addStretch();
    auto *search = makeButton(QStringLiteral("搜索  Ctrl+F"), QStringLiteral("quiet"), actions);
    search->setAccessibleName(QStringLiteral("搜索节点"));
    bindIcon(search, SketchIcon::Search);
    connect(search, &QPushButton::clicked, this, &MainWindow::openSearch);
    buttons->addWidget(search);
    themeButton_ = iconButton(QStringLiteral("切换深色"), SketchIcon::Moon, actions);
    connect(themeButton_, &QPushButton::clicked, this, [this] {
        (theme_.dark ? lightAction_ : darkAction_)->trigger();
    });
    buttons->addWidget(themeButton_);
    createButton_ = makeButton(QStringLiteral("新建"), QStringLiteral("primary"), actions);
    bindIcon(createButton_, SketchIcon::Plus);
    buttons->addWidget(createButton_);
    topLayout->addWidget(actions, 0, 2);
    for (auto *submenu : {file, edit, view, help}) addActions(submenu->actions());
}

void MainWindow::buildDocks() {
    planDock_ = new QDockWidget(QStringLiteral("项目计划"), this);
    planDock_->setObjectName(QStringLiteral("planDock"));
    planDock_->setTitleBarWidget(new QWidget(planDock_));
    auto *planBody = new QWidget(planDock_);
    auto *navigation = new QVBoxLayout(planBody);
    navigation->setContentsMargins(21, 24, 20, 12);
    navigation->setSpacing(0);
    auto *plansHeading = new QHBoxLayout;
    plansHeading->setSpacing(8);
    auto *folder = new QLabel(planBody);
    folder->setFixedSize(18, 18);
    folder->setProperty("sketchIcon", int(SketchIcon::Folder));
    plansHeading->addWidget(folder);
    auto *planLabel = new QLabel(QStringLiteral("项目计划"), planBody);
    planLabel->setFont(appFont(10.5, QFont::DemiBold));
    plansHeading->addWidget(planLabel, 1);
    navigation->addLayout(plansHeading);
    navigation->addSpacing(13);

    auto *scroll = new QScrollArea(planBody);
    scroll->setObjectName(QStringLiteral("planScroll"));
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto *planList = new QWidget;
    planLayout_ = new QVBoxLayout(planList);
    planLayout_->setContentsMargins(0, 0, 0, 2);
    planLayout_->setSpacing(5);
    scroll->setWidget(planList);
    navigation->addWidget(scroll);
    navigation->addSpacing(22);

    auto *note = new ProgressNote(planBody);
    note->setObjectName(QStringLiteral("progressNote"));
    auto *noteLayout = new QVBoxLayout(note);
    noteLayout->setContentsMargins(10, 17, 10, 6);
    noteLayout->setSpacing(5);
    progressTitle_ = new QLabel(note);
    progressTitle_->setProperty("role", "muted");
    progressTitle_->setFont(appFont(9, QFont::Medium));
    noteLayout->addWidget(progressTitle_);
    auto *measures = new QHBoxLayout;
    measures->setSpacing(5);
    progressValue_ = new QLabel(note);
    progressValue_->setFont(numberFont(21));
    measures->addWidget(progressValue_);
    auto *unit = new QLabel(QStringLiteral("任务完成"), note);
    unit->setProperty("role", "muted");
    unit->setFont(appFont(8.5));
    measures->addWidget(unit, 1, Qt::AlignBottom);
    noteLayout->addLayout(measures);
    progressBar_ = makeProgressBar(note);
    progressBar_->setAccessibleName(QStringLiteral("任务完成比例"));
    noteLayout->addWidget(progressBar_);
    auto *metrics = makeButton(QStringLiteral("查看指标"), QStringLiteral("link"), note);
    bindIcon(metrics, SketchIcon::Arrow, 14);
    metrics->setMinimumHeight(30);
    connect(metrics, &QPushButton::clicked, this, &MainWindow::showMetrics);
    noteLayout->addWidget(metrics, 0, Qt::AlignLeft);
    navigation->addWidget(note);
    navigation->addStretch();

    auto *footer = new QFrame(planBody);
    footer->setObjectName(QStringLiteral("planFooter"));
    auto *foot = new QVBoxLayout(footer);
    foot->setContentsMargins(3, 8, 0, 0);
    foot->setSpacing(3);
    observationDate_ = new QLabel(footer);
    observationDate_->setProperty("role", "muted");
    observationDate_->setFont(appFont(9));
    foot->addWidget(observationDate_);
    auto *reset = makeButton(QStringLiteral("重置示例"), QStringLiteral("quiet"), footer);
    bindIcon(reset, SketchIcon::Reset, 16);
    connect(reset, &QPushButton::clicked, resetAction_, &QAction::trigger);
    foot->addWidget(reset, 0, Qt::AlignLeft);
    navigation->addWidget(footer);

    plans_ = new QButtonGroup(this);
    plans_->setExclusive(true);
    planDock_->setWidget(planBody);
    planDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);
    rebuildPlanButtons();

    detail_ = new DetailPanel(&project_, this);
    detailDock_ = new QDockWidget(QStringLiteral("节点详情"), this);
    detailDock_->setObjectName(QStringLiteral("detailDock"));
    detailDock_->setWidget(detail_);
    detailDock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    auto *detailTitle = dockHeading(detailDock_, SketchIcon::Page);
    auto *close = iconButton(QStringLiteral("关闭详情"), SketchIcon::Close, detailDock_, 27);
    close->setMinimumHeight(28);
    detailTitle->addWidget(close);
    connect(close, &QPushButton::clicked, this, [this] { inspect({}); });
    detailDock_->hide();

    follow_ = new FollowPanel(&project_, this);
    followDock_ = new QDockWidget(QStringLiteral("近期跟进"), this);
    followDock_->setObjectName(QStringLiteral("followDock"));
    followDock_->setWidget(follow_);
    followDock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    auto *followTitle = dockHeading(followDock_, SketchIcon::Clock);
    followDockButton_ = iconButton(QStringLiteral("浮动近期跟进"), SketchIcon::External, followDock_, 28);
    followDockButton_->setMinimumHeight(28);
    followTitle->addWidget(followDockButton_);
    connect(followDockButton_, &QPushButton::clicked, this, [this] {
        followDock_->setFloating(!followDock_->isFloating());
        followDock_->raise();
    });
    connect(followDock_, &QDockWidget::topLevelChanged, this, [this](bool floating) {
        const auto label = floating ? QStringLiteral("停靠近期跟进") : QStringLiteral("浮动近期跟进");
        followDockButton_->setAccessibleName(label);
        followDockButton_->setToolTip(label);
        const auto icon = floating ? SketchIcon::Back : SketchIcon::External;
        bindIcon(followDockButton_, icon);
        followDockButton_->setIcon(sketchIcon(icon, theme_.interactive));
    });

    metrics_ = new MetricsPanel(&project_, this);
    metricsDock_ = new QDockWidget(QStringLiteral("指标"), this);
    metricsDock_->setObjectName(QStringLiteral("metricsDock"));
    metricsDock_->setWidget(metrics_);
    metricsDock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);

    detailDock_->setMinimumWidth(250);
    followDock_->setMinimumHeight(160);
    addDockWidget(Qt::LeftDockWidgetArea, planDock_);
    addDockWidget(Qt::RightDockWidgetArea, detailDock_);
    splitDockWidget(detailDock_, followDock_, Qt::Vertical);
    addDockWidget(Qt::BottomDockWidgetArea, metricsDock_);
    metricsDock_->hide();
    setDockNestingEnabled(true);
}

void MainWindow::rebuildPlanButtons() {
    while (QLayoutItem *item = planLayout_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    PlanButton *active = nullptr;
    for (const auto &plan : project_.plans()) {
        const QString &id = plan.first;
        auto *button = new PlanButton(plan.second, planDock_);
        button->setProperty("scope", id);
        bindIcon(button, SketchIcon::Page);
        button->setIcon(sketchIcon(SketchIcon::Page, theme_.interactive));
        button->setCount(project_.listIds(id).size());
        plans_->addButton(button);
        planLayout_->addWidget(button);
        // Include the button in the layout size hint before resizing the scroll area.
        button->show();
        if (id == project_.scope()) {
            button->setChecked(true);
            active = button;
        }
        connect(button, &QPushButton::clicked, this, [this, id] { openScope(id); });
    }
    auto *scroll = planDock_->findChild<QScrollArea *>(QStringLiteral("planScroll"));
    scroll->setFixedHeight(qMin(210, planLayout_->sizeHint().height()));
    if (active) QTimer::singleShot(0, active, [scroll, active] { scroll->ensureWidgetVisible(active, 0, 0); });
}

void MainWindow::showMetrics() {
    metrics_->followScope(project_.scope(), true);
    revealMetrics();
}

void MainWindow::revealMetrics() {
    if (!metricsDock_->isVisible()) {
        metricsDock_->setFloating(true);
        metricsDock_->resize(390, metrics_->sizeHint().height() + 28);
        metricsDock_->move(frameGeometry().center() - QPoint(metricsDock_->width() / 2, metricsDock_->height() / 2));
    }
    metricsDock_->show();
    metricsDock_->raise();
}

void MainWindow::applyTheme(const Theme &theme) {
    theme_ = theme;
    theme_.apply(qApp);
    if (brand_) brand_->apply(theme_);
    const SketchIcon themeIcon = theme_.dark ? SketchIcon::Sun : SketchIcon::Moon;
    const auto themeTip = theme_.dark ? QStringLiteral("切换浅色") : QStringLiteral("切换深色");
    bindIcon(themeButton_, themeIcon);
    themeButton_->setAccessibleName(themeTip);
    themeButton_->setToolTip(themeTip);
    for (auto *button : findChildren<QPushButton *>()) {
        if (!button->property("sketchIcon").isValid()) continue;
        const auto icon = static_cast<SketchIcon>(button->property("sketchIcon").toInt());
        button->setIcon(sketchIcon(icon, button == createButton_ ? theme_.onInteractive : theme_.interactive));
    }
    for (auto *label : findChildren<QLabel *>()) {
        if (!label->property("sketchIcon").isValid()) continue;
        const auto icon = static_cast<SketchIcon>(label->property("sketchIcon").toInt());
        label->setPixmap(sketchIcon(icon, theme_.interactive).pixmap(label->size()));
    }
    paperShadow(findChild<QFrame *>(QStringLiteral("board")), theme_);
    auto *note = static_cast<ProgressNote *>(findChild<QFrame *>(QStringLiteral("progressNote")));
    note->setTheme(theme_);
    paperShadow(note, theme_);
    if (legend_) legend_->apply(theme_);
    graph_->setTheme(theme_);
    follow_->setTheme(theme_);
    detail_->setTheme(theme_);
    list_->setTheme(theme_);
    metrics_->setTheme(theme_);
    timeline_->setTheme(theme_);
}

void MainWindow::refreshChrome() {
    const QString scope = project_.scopeTitle();
    const bool hasPlan = !project_.scope().isEmpty();
    projectTitle_->setText(project_.title());
    projectTitle_->setToolTip(project_.title());
    refreshPath();
    setWindowTitle(QStringLiteral("%1 — 项目路线图工作台")
                       .arg(hasPlan ? project_.title() + QStringLiteral(" — ") + scope : project_.title()));
    for (auto *button : plans_->buttons()) {
        const auto id = button->property("scope").toString();
        button->setChecked(id == project_.scope());
        static_cast<PlanButton *>(button)->setCount(project_.listIds(id).size());
    }
    if (QAbstractButton *page = pages_->button(page_)) page->setChecked(true);
    stack_->setCurrentWidget(page_ == 0 && !hasPlan ? emptyPage_ : stack_->widget(page_));
    createTaskAction_->setEnabled(hasPlan && page_ != 2);
    createMilestoneAction_->setEnabled(hasPlan && page_ != 2);
    editActions_->setEnabled(hasPlan && page_ != 2);
    exportAction_->setEnabled(hasPlan);
    graphActions_->setVisible(page_ == 0 && hasPlan);
    const auto summary = project_.metrics(project_.scope());
    progressTitle_->setText(QStringLiteral("计划进度"));
    progressValue_->setText(summary.completeTotal
        ? QStringLiteral("%1 / %2").arg(summary.completeDone).arg(summary.completeTotal) : QStringLiteral("—"));
    progressBar_->setVisible(summary.completeTotal > 0);
    progressBar_->setRange(0, summary.completeTotal);
    progressBar_->setValue(summary.completeDone);
    observationDate_->setText(QStringLiteral("观察日 · %1").arg(shortDateText(project_.today())));
    observationDate_->setToolTip(dateText(project_.today()));
    refreshDetailActions();
}

void MainWindow::refreshDetailActions() {
    if (project_.inspectedId().isEmpty()) detailDock_->hide();
}

void MainWindow::refreshStatus() {
    const int selected = graph_ ? graph_->selectionCount() : 0;
    QString message;
    if (page_ == 0 && project_.scope().isEmpty()) {
        message.clear();
    } else if (page_ == 0) {
        message = QStringLiteral("%1 个可见节点 · %2 条依赖").arg(graph_->nodeCount()).arg(graph_->edgeCount());
        if (selected > 1) message += QStringLiteral(" · 已选 %1 个节点").arg(selected);
        message += QStringLiteral("    拖动空白平移 · Ctrl+拖动框选 · 滚轮缩放");
    } else if (page_ == TaskListPage) {
        message = QStringLiteral("%1 个节点    双击节点名称可编辑").arg(project_.listIds(project_.scope()).size());
    } else {
        message = QStringLiteral("只读 · 点选节点查看详情");
    }
    status_->showMessage(message);
}

void MainWindow::createPlan() {
    if (!resolveDraft()) return;
    const QString id = createPlanDialog(this, &project_);
    if (id.isEmpty()) return;
    openScope(id);
    rebuildPlanButtons();
    setPage(0);
}

void MainWindow::openCanvas() {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("打开画布"), canvasPath_,
                                                      QStringLiteral("画布文件 (*.json)"));
    if (path.isEmpty()) return;

    // Validate the candidate before asking the user to give up any unsaved work.
    QString error;
    auto file = CanvasFile::open(path, &error);
    if (!file.project) {
        prompt(this, QStringLiteral("无法打开画布"), QStringLiteral("%1\n%2").arg(path, error));
        return;
    }
    const bool maySave = detail_->hasDraft() || savedProject_ != CanvasFile::encodeProject(project_);
    if (!confirmSaveChanges()) return;
    // The user may have just saved into the very file they asked to open.
    if (maySave && QFileInfo(canvasPath_) == QFileInfo(path)) {
        file = CanvasFile::open(path, &error);
        if (!file.project) {
            prompt(this, QStringLiteral("无法打开画布"), QStringLiteral("%1\n%2").arg(path, error));
            return;
        }
    }
    canvasHistory_.clear();
    forwardHistory_.clear();
    canvasPath_ = path;
    detailDock_->hide();
    list_->restoreListFolds(std::move(file.listFolds));
    project_.replaceWith(std::move(*file.project));
    rebuildPlanButtons();
    metrics_->followScope(project_.scope(), true);
    setPage(0);
    graph_->restoreCameras(std::move(file.cameras));
    savedProject_ = CanvasFile::encodeProject(project_);
    status_->showMessage(QStringLiteral("已打开画布 %1").arg(QFileInfo(path).fileName()), 5000);
}

bool MainWindow::saveCanvas(bool choosePath) {
    if (detail_->hasDraft() && !detail_->submit()) return false;
    QString path = canvasPath_;
    if (choosePath || path.isEmpty()) {
        const QString suggestion = path.isEmpty() ? project_.title() + QStringLiteral(".json") : path;
        path = chooseSavePath(this, QStringLiteral("保存画布"), suggestion,
                              QStringLiteral("画布文件 (*.json)"), QStringLiteral("json"));
    }
    if (path.isEmpty()) return false;
    QString error;
    const auto mode = choosePath ? CanvasFile::SaveMode::SaveAs : CanvasFile::SaveMode::Save;
    if (!CanvasFile::save(path, project_, graph_->cameras(), &error, mode, list_->listFolds())) {
        prompt(this, QStringLiteral("无法保存画布"), QStringLiteral("%1\n%2").arg(path, error));
        return false;
    }
    canvasPath_ = path;
    savedProject_ = CanvasFile::encodeProject(project_);
    status_->showMessage(QStringLiteral("已保存画布 %1").arg(QFileInfo(path).fileName()), 5000);
    return true;
}

void MainWindow::exportCanvas() {
    const QString name = QStringLiteral("%1 - %2.png").arg(project_.title(), project_.scopeTitle());
    const QString suggestion = canvasPath_.isEmpty() ? name : QFileInfo(canvasPath_).dir().filePath(name);
    const QString path = chooseSavePath(this, QStringLiteral("导出画布图片"), suggestion,
                                       QStringLiteral("PNG 图片 (*.png)"), QStringLiteral("png"));
    if (path.isEmpty()) return;
    LoggingSession::protectFile(path);
    const QImage image = graph_->renderCanvas();
    std::optional<QString> error;
    if (image.isNull()) {
        qCCritical(canvasExportLog, "operation=canvas.export_png result=failed phase=render reason=image_allocation_failed");
        error = QStringLiteral("无法分配画布图片所需的内存。");
    } else {
        QSaveFile file(path);
        const auto ioFailure = [&](const char *phase) {
            qCCritical(canvasExportLog, "operation=canvas.export_png result=failed phase=%s reason=device_error qt_file_error=%d",
                       phase, file.error());
            error = file.errorString();
        };
        if (!file.open(QIODevice::WriteOnly)) {
            ioFailure("open");
        } else {
            QImageWriter writer(&file, "png");
            if (!writer.write(image)) {
                const bool deviceError = writer.error() == QImageWriter::DeviceError || file.error() != QFileDevice::NoError;
                qCCritical(canvasExportLog,
                           "operation=canvas.export_png result=failed phase=%s reason=image_writer_error qt_image_error=%d qt_file_error=%d",
                           deviceError ? "write" : "encode", writer.error(), file.error());
                error = writer.errorString();
            } else if (!file.commit()) {
                ioFailure("commit");
            }
        }
    }
    if (error) {
        prompt(this, QStringLiteral("无法导出图片"), QStringLiteral("%1\n%2").arg(path, *error));
        return;
    }
    qCInfo(canvasExportLog, "operation=canvas.export_png result=success");
    status_->showMessage(QStringLiteral("已导出图片 %1").arg(QFileInfo(path).fileName()), 5000);
}

bool MainWindow::confirmSaveChanges() {
    if (!resolveDraft()) return false;
    if (savedProject_ == CanvasFile::encodeProject(project_)) return true;
    const auto choice = prompt(this, QStringLiteral("保存画布"), QStringLiteral("项目数据或布局有未保存的修改。要先保存画布吗？"),
                               QStringLiteral("保存"), QStringLiteral("放弃更改"));
    return choice == Decision::Discard || (choice == Decision::Accept && saveCanvas(false));
}

bool MainWindow::resolveDraft() {
    if (!detail_->hasDraft()) return true;
    const auto choice = prompt(this, QStringLiteral("未保存的属性"), QStringLiteral("当前任务有尚未提交的修改。要保存这些属性吗？"),
                               QStringLiteral("保存"), QStringLiteral("放弃修改"));
    if (choice == Decision::Accept) return detail_->submit();
    if (choice != Decision::Discard) return false;
    detail_->discard();
    return true;
}

void MainWindow::createTask(const QString &kind, const QString &parent, const QPointF &point) {
    if (!resolveDraft()) return;
    const auto id = createNodeDialog(this, &project_, kind, parent, point);
    if (id.isEmpty()) return;
    if (page_ == TaskListPage) {
        locateInList(id);
        return;
    }
    const QString canvas = project_.canvasOf(id);
    if (canvas != project_.canvas()) navigate(canvas);
    inspect(id);
    if (page_ == 0) graph_->centerOnId(id);
}

void MainWindow::setMilestone(const QString &id, bool marked) {
    if (!resolveDraft()) return;
    QString error;
    if (!project_.setMilestone(id, marked, &error)) status_->showMessage(error, 5000);
}

void MainWindow::recordFollow(const QString &id) {
    if (resolveDraft()) followDialog(this, &project_, id);
}

void MainWindow::showListMenu(const QString &id, const QPoint &position) {
    const auto *task = project_.node(id);
    if (!task) return;
    auto *menu = new QMenu(list_);
    connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    // Finish handling the popup before a command can start a nested dialog loop.
    const auto add = [this, menu](const QString &label, auto command) {
        auto *action = menu->addAction(label);
        connect(action, &QAction::triggered, this, command, Qt::QueuedConnection);
        return action;
    };
    add(QStringLiteral("编辑任务"), [this, id] { inspect(id, true); });
    add(QStringLiteral("新建子任务"), [this, id] { createTask("task", id, graph_->newNodePosition(id)); });
    add(QStringLiteral("进入子任务画布"), [this, id] { navigate(id); });
    add(QStringLiteral("在图中定位"), [this, id] { locate(id); });
    menu->addSeparator();
    const bool branch = !project_.analysisOf(id).leaf;
    add(QStringLiteral("展开全部下级"), [this, id] { list_->setBranchCollapsed(id, false); })->setEnabled(branch);
    add(QStringLiteral("折叠全部下级"), [this, id] { list_->setBranchCollapsed(id, true); })->setEnabled(branch);
    menu->addSeparator();
    const bool nested = !task->parentId.isEmpty();
    add(QStringLiteral("移动到…"), [this, id] { moveTask(id, MoveTarget::Choose); });
    add(QStringLiteral("提升到上一级"), [this, id] { moveTask(id, MoveTarget::Up); })->setEnabled(nested);
    add(QStringLiteral("移动到计划顶层"), [this, id] { moveTask(id, MoveTarget::Root); })->setEnabled(nested);
    menu->addSeparator();
    add(task->milestone ? QStringLiteral("取消里程碑标记") : QStringLiteral("标记为里程碑"),
        [this, id, marked = !task->milestone] { setMilestone(id, marked); });
    add(QStringLiteral("记录跟进"), [this, id] { recordFollow(id); });
    menu->popup(position);
}

void MainWindow::moveTask(const QString &id, MoveTarget action) {
    if (!resolveDraft()) return;
    QString target;
    if (action == MoveTarget::Choose) target = chooseMoveTarget(this, &project_, id);
    else if (action == MoveTarget::Up) target = project_.canvasOf(project_.canvasOf(id));
    else if (action == MoveTarget::Root) target = project_.scope();
    if (target.isEmpty()) return;
    const auto original = currentLocation();
    QString error;
    const auto listState = page_ == TaskListPage ? std::make_optional(list_->moveState(id, target)) : std::nullopt;
    if (!project_.moveBranch(id, target, graph_->newNodePosition(target), &error, listState)) {
        prompt(this, QStringLiteral("无法移动任务"), error);
        return;
    }
    if (listState) {
        inspect(id);
        list_->reveal(id);
    } else {
        canvasHistory_.append(original);
        forwardHistory_.clear();
        project_.setCanvas(target);
        inspect(id);
        graph_->centerOnId(id);
        refreshPath();
    }
    status_->showMessage(QStringLiteral("已移动到 %1，可撤销").arg(project_.path(target)), 5000);
}

void MainWindow::inspect(const QString &id, bool focusName) {
    if (id != project_.inspectedId() && !resolveDraft()) {
        list_->updateSelection();
        follow_->updateSelection();
        return;
    }
    project_.inspectTask(id);
    if (id.isEmpty()) {
        detailDock_->hide();
        return;
    }
    const bool opening = detailDock_->isHidden();
    detailDock_->show();
    if (opening && !detailDock_->isFloating()) {
        resizeDocks({detailDock_, followDock_}, {550, 240}, Qt::Vertical);
    }
    if (focusName) detail_->focusName();
}

MainWindow::CanvasLocation MainWindow::currentLocation() const {
    return {project_.canvas(), page_, project_.selection(), graph_->transform(),
            graph_->cameraCenter(), graph_->highlightedIds()};
}

void MainWindow::rememberLocation() {
    if (!project_.canvas().isEmpty()) canvasHistory_.append(currentLocation());
    forwardHistory_.clear();
}

void MainWindow::refreshPath() {
    const QString canvas = project_.canvas();
    const auto *owner = project_.node(canvas);
    const bool inside = page_ == 0 && owner;
    backButton_->setVisible(!canvasHistory_.isEmpty());
    forwardButton_->setVisible(!forwardHistory_.isEmpty());
    upButton_->setVisible(inside);
    addChild_->setVisible(inside && project_.canvasIds(canvas).isEmpty());
    pageTitle_->setText(inside ? owner->title : canvas.isEmpty() ? project_.title() : project_.scopeTitle());
    pageTitle_->setToolTip(project_.path(canvas));
    ancestors_.clear();
    if (!inside) {
        pageLabel_->setText(page_ == TaskListPage ? QStringLiteral("任务清单") : page_ == 2 ? QStringLiteral("甘特图")
                             : QStringLiteral("计划图"));
        pageLabel_->setToolTip({});
        return;
    }
    for (auto id = project_.canvasOf(canvas); !id.isEmpty(); id = project_.canvasOf(id))
        ancestors_.prepend(id);
    QStringList links;
    for (int i = 0; i < ancestors_.size(); ++i) {
        if (i > 0 && i + 1 < ancestors_.size()) {
            if (i == 1) links << QStringLiteral("<a href='more'>…</a>");
            continue;
        }
        const auto *task = project_.node(ancestors_[i]);
        const auto title = task ? task->title : project_.scopeTitle();
        links << QStringLiteral("<a href='%1'>%2</a>").arg(i)
                     .arg(pageLabel_->fontMetrics().elidedText(title, Qt::ElideRight, compact_ ? 65 : 125).toHtmlEscaped());
    }
    pageLabel_->setText(links.join(QStringLiteral(" / ")));
    pageLabel_->setToolTip(project_.path(canvas));
}

void MainWindow::navigate(const QString &canvas) {
    if (canvas.isEmpty() || !resolveDraft()) return;
    if (canvas != project_.canvas() || page_ != 0) rememberLocation();
    detailDock_->hide();
    project_.setCanvas(canvas);
    setPage(0);
}

void MainWindow::locate(const QString &id) {
    const auto *node = project_.node(id);
    if (!node || node->archived || !resolveDraft()) return;
    if (project_.canvasOf(id) != project_.canvas() || page_ != 0) rememberLocation();
    project_.setCanvas(project_.canvasOf(id));
    setPage(0);
    inspect(id);
    graph_->setSelected(id);
    graph_->setHighlight(project_.explicitNeighbors(id));
    graph_->centerOnId(id);
    graph_->setFocus(Qt::OtherFocusReason);
}

void MainWindow::locateInList(const QString &id) {
    const auto *node = project_.node(id);
    if (!node || node->archived || node->planId != project_.scope() || !resolveDraft()) return;
    setPage(TaskListPage);
    inspect(id);
    list_->reveal(id);
}

void MainWindow::openSearch() {
    const auto result = searchNodesDialog(this, &project_, page_ == TaskListPage ? SearchTarget::TaskList : SearchTarget::Canvas);
    if (result.id.isEmpty()) return;
    if (result.target == SearchTarget::TaskList) locateInList(result.id);
    else locate(result.id);
}

void MainWindow::visitHistory(bool forward) {
    auto &source = forward ? forwardHistory_ : canvasHistory_;
    auto &destination = forward ? canvasHistory_ : forwardHistory_;
    if (source.isEmpty() || !resolveDraft()) return;
    while (!source.isEmpty()) {
        const auto location = source.takeLast();
        const auto *owner = project_.node(location.canvas);
        if (!project_.hasScope(location.canvas) && (!owner || owner->archived)) continue;
        destination.append(currentLocation());
        detailDock_->hide();
        project_.setCanvas(location.canvas);
        project_.setSelection(location.selection);
        setPage(location.page);
        graph_->setSelected(project_.selectedId());
        graph_->setHighlight(location.highlight);
        graph_->restoreCamera(location.transform, location.center);
        if (page_ != 0) stack_->currentWidget()->setFocus(Qt::OtherFocusReason);
        break;
    }
    refreshPath();
}

void MainWindow::openScope(const QString &scope) {
    if (!project_.hasScope(scope) || scope == project_.scope()) return;
    if (!resolveDraft()) {
        refreshChrome();
        return;
    }
    rememberLocation();
    detailDock_->hide();
    project_.setScope(scope);
    if (page_ == 0) graph_->setFocus(Qt::OtherFocusReason);
}

void MainWindow::setPage(int index) {
    if (!pages_->button(index)) return;
    if (index != page_ && !resolveDraft()) {
        pages_->button(page_)->setChecked(true);
        return;
    }
    if (index == TaskListPage && page_ != index) list_->sync();
    if (index == 2 && page_ != index) timeline_->sync();
    page_ = index;
    detail_->setReadOnly(index == 2);
    follow_->setReadOnly(index == 2);
    refreshChrome();
    if (index == 0 && !project_.scope().isEmpty()) {
        graph_->showReady();
        graph_->setFocus(Qt::OtherFocusReason);
    }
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
    fitDockWidths();
    resizeDocks({detailDock_, followDock_}, {550, 260}, Qt::Vertical);
    if (page_ == 0 && !project_.scope().isEmpty()) graph_->setFocus(Qt::OtherFocusReason);
    QTimer::singleShot(0, this, [this] {
        graph_->showReady();
        defaultDocks_ = saveState();
    });
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    QMainWindow::resizeEvent(event);
    if (laidOut_ && compact_ != (event->size().width() < 1150)) fitDockWidths();
}

void MainWindow::fitDockWidths() {
    compact_ = width() < 1150;
    const int inset = compact_ ? 13 : 21;
    planDock_->widget()->layout()->setContentsMargins(inset, 24, inset - 1, 12);
    auto *workspace = centralWidget()->layout();
    const int margin = compact_ ? 15 : 25;
    workspace->setContentsMargins(margin, 20, margin, 7);
    for (auto *dock : {detailDock_, followDock_}) {
        const bool detail = dock == detailDock_;
        dock->titleBarWidget()->layout()->setContentsMargins(inset, detail ? 17 : 0, inset, 0);
        dock->widget()->layout()->setContentsMargins(inset, detail ? 8 : 1, inset, detail ? 2 : 0);
    }
    resizeDocks({planDock_}, {compact_ ? 161 : 195}, Qt::Horizontal);
    if (!followDock_->isFloating()) resizeDocks({followDock_}, {compact_ ? 290 : 335}, Qt::Horizontal);
}
