#include "panels.hpp"

#include <QButtonGroup>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QScrollBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>
#include <algorithm>

namespace {

QLabel *textLabel(const QString &text, qreal size, int weight, const QString &role = {}) {
    auto *label = new QLabel(text);
    label->setFont(appFont(size, weight));
    label->setWordWrap(true);
    if (!role.isEmpty()) label->setProperty("role", role);
    return label;
}

QString ratioText(int done, int total) {
    if (total == 0) return QStringLiteral("—（无样本）");
    return QStringLiteral("%1/%2").arg(done).arg(total);
}

}  // namespace

FollowPanel::FollowPanel(Project *project, QWidget *parent) : QWidget(parent), project_(project), theme_(Theme::light()) {
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *host = new QWidget;
    layout_ = new QVBoxLayout(host);
    layout_->setContentsMargins(12, 8, 12, 12);
    layout_->setSpacing(8);
    scroll->setWidget(host);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);
}

void FollowPanel::setTheme(const Theme &theme) { theme_ = theme; sync(); }

void FollowPanel::sync() {
    auto *scroll = findChild<QScrollArea *>();
    scroll_ = scroll && scroll->widget() ? scroll->verticalScrollBar()->value() : 0;
    while (QLayoutItem *item = layout_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const auto rows = project_->followUps(project_->scope());
    if (rows.isEmpty()) {
        layout_->addWidget(textLabel(QStringLiteral("当前范围没有近期跟进事项"), 12, QFont::Normal, QStringLiteral("muted")));
        layout_->addStretch();
        return;
    }
    const QStringList groups = {QStringLiteral("已逾期"), QStringLiteral("今日"), QStringLiteral("即将到期")};
    for (const QString &group : groups) {
        QVector<Project::FollowRow> matching;
        for (const auto &row : rows)
            if (row.group == group) matching.push_back(row);
        if (matching.isEmpty()) continue;
        auto *heading = textLabel(QStringLiteral("%1  %2").arg(group).arg(matching.size()), 12, QFont::Medium);
        layout_->addWidget(heading);
        for (const auto &row : matching) {
            const Project::Node *node = project_->node(row.id);
            if (!node) continue;
            auto *line = new QWidget;
            auto *rowLayout = new QHBoxLayout(line);
            rowLayout->setContentsMargins(8, 6, 4, 6);
            auto *summary = new QPushButton(line);
            summary->setProperty("role", "quiet");
            summary->setCursor(Qt::PointingHandCursor);
            summary->setStyleSheet(node->id == project_->selectedId()
                                       ? QStringLiteral("QPushButton { background: %1; text-align: left; }").arg(theme_.soft.name())
                                       : QStringLiteral("text-align: left;"));
            auto *text = new QVBoxLayout(summary);
            text->setContentsMargins(4, 2, 4, 2);
            text->addWidget(textLabel(node->title, 12, QFont::Medium));
            QStringList meta;
            if (!node->owner.isEmpty()) meta << node->owner;
            if (project_->scope() == QLatin1String("all")) meta << project_->planName(node->planId);
            meta << dateText(row.date);
            text->addWidget(textLabel(meta.join(QStringLiteral(" · ")), 10.5, QFont::Normal, QStringLiteral("muted")));
            text->addWidget(textLabel(row.reasons.join(QStringLiteral(" · ")), 10.5, QFont::Medium));
            for (auto *label : summary->findChildren<QLabel *>()) label->setAttribute(Qt::WA_TransparentForMouseEvents);
            summary->setMinimumHeight(68);
            auto *record = makeButton(QStringLiteral("记录跟进"), QStringLiteral("quiet"), line);
            record->setMinimumHeight(28);
            rowLayout->addWidget(summary, 1);
            rowLayout->addWidget(record, 0, Qt::AlignTop);
            layout_->addWidget(line);
            connect(summary, &QPushButton::clicked, this, [this, id = row.id] { emit openRequested(id); });
            connect(record, &QPushButton::clicked, this, [this, id = row.id] {
                emit openRequested(id);
                emit recordRequested(id);
            });
        }
    }
    layout_->addStretch();
    if (scroll && scroll->widget()) scroll->verticalScrollBar()->setValue(scroll_);
}

DetailPanel::DetailPanel(Project *project, QWidget *parent) : QWidget(parent), project_(project), theme_(Theme::light()) {
    scroll_ = new QScrollArea(this);
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll_);
}

void DetailPanel::setTheme(const Theme &theme) { theme_ = theme; sync(false); }
void DetailPanel::setReadOnly(bool readOnly) { readOnly_ = readOnly; sync(false); }

void DetailPanel::sync(bool resetScroll) {
    const int scroll = resetScroll ? 0 : scroll_->verticalScrollBar()->value();
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 12, 16, 20);
    layout->setSpacing(8);
    const Project::Node *node = project_->node(project_->selectedId());
    if (!node) {
        layout->addWidget(textLabel(QStringLiteral("选择一个节点，查看状态、阻塞者和跟进人。"), 12, QFont::Normal, QStringLiteral("muted")));
        layout->addStretch();
        scroll_->setWidget(page);
        return;
    }
    const Project::Analysis info = project_->analysisOf(node->id);
    const QString type = node->kind == QLatin1String("milestone") ? QStringLiteral("里程碑") : info.leaf ? QStringLiteral("任务") : QStringLiteral("父任务");
    layout->addWidget(textLabel(project_->planName(node->planId) + QStringLiteral(" · ") + type, 10.5, QFont::Normal, QStringLiteral("muted")));
    layout->addWidget(textLabel(node->title, 13.5, QFont::Medium));
    layout->addWidget(textLabel(project_->statusBadges(node->id).join(QStringLiteral("  ·  ")), 10.5, QFont::Medium));

    auto *actions = new QGridLayout;
    actions->setSpacing(6);
    actions->setColumnStretch(2, 1);
    int actionIndex = 0;
    auto add = [&](const QString &label, const QString &role, auto handler) {
        auto *button = makeButton(label, role, page);
        actions->addWidget(button, actionIndex / 2, actionIndex % 2, Qt::AlignLeft);
        ++actionIndex;
        connect(button, &QPushButton::clicked, this, handler);
    };
    add(QStringLiteral("在图中定位"), QStringLiteral("secondary"), [this, id = node->id] { emit locateRequested(id); });
    add(QStringLiteral("关闭详情"), QStringLiteral("quiet"), [this] { emit closed(); });
    if (project_->scope() != QLatin1String("all") && node->planId != project_->scope())
        add(QStringLiteral("前往所属计划"), QStringLiteral("secondary"), [this, id = node->id] { emit openPlanRequested(id); });
    if (!readOnly_) {
        add(QStringLiteral("编辑"), QStringLiteral("quiet"), [this, id = node->id] { emit editRequested(id); });
        add(QStringLiteral("记录跟进"), QStringLiteral("quiet"), [this, id = node->id] { emit followRequested(id); });
    }
    layout->addLayout(actions);

    if (node->kind == QLatin1String("milestone")) {
        auto *box = new QFrame;
        box->setStyleSheet(QStringLiteral("QFrame { background: %1; border: 1px solid %2; border-radius: 7px; }")
                               .arg(theme_.sidebar.name(), theme_.hairline.name()));
        auto *grid = new QGridLayout(box);
        grid->addWidget(textLabel(QStringLiteral("里程碑归属进度"), 10.5, QFont::Normal, QStringLiteral("muted")), 0, 0);
        const QString progress = info.total ? QStringLiteral("%1/%2").arg(info.done).arg(info.total) : QStringLiteral("暂无归属任务");
        auto *value = textLabel(progress, 13.5, QFont::Medium);
        value->setAlignment(Qt::AlignRight);
        grid->addWidget(value, 0, 1);
        auto *ratio = makeButton(QStringLiteral("查看完成比例"), QStringLiteral("quiet"), box);
        grid->addWidget(ratio, 1, 0);
        connect(ratio, &QPushButton::clicked, this, [this, id = node->id] { emit metricsRequested(id); });
        if (!readOnly_ && info.status != QLatin1String("confirmed")) {
            auto *confirm = makeButton(QStringLiteral("确认里程碑"), QStringLiteral("primary"), box);
            confirm->setEnabled(info.canConfirm);
            grid->addWidget(confirm, 1, 1);
            connect(confirm, &QPushButton::clicked, this, [this, id = node->id] { emit confirmRequested(id); });
            if (!info.canConfirm && !info.blockers.isEmpty()) {
                const Project::Node *blocker = project_->node(info.blockers.first());
                const QString reason = blocker ? QStringLiteral("等待%1 · %2").arg(blocker->title, blocker->owner.isEmpty() ? QStringLiteral("未分配跟进人") : blocker->owner)
                                               : QStringLiteral("还有未完成的归属任务");
                grid->addWidget(textLabel(reason, 10.5, QFont::Normal, QStringLiteral("muted")), 2, 0, 1, 2);
            }
        }
        layout->addWidget(box);
    } else if (!info.leaf) {
        layout->addWidget(textLabel(QStringLiteral("子任务已完成 %1/%2").arg(info.done).arg(info.total), 12, QFont::Normal, QStringLiteral("muted")));
    } else if (!readOnly_) {
        auto *states = new QHBoxLayout;
        const QHash<QString, QString> labels = {
            {QStringLiteral("todo"), info.status == QLatin1String("done") ? QStringLiteral("重开任务") : QStringLiteral("标为未开始")},
            {QStringLiteral("doing"), info.status == QLatin1String("todo") ? QStringLiteral("开始任务") : QStringLiteral("标为进行中")},
            {QStringLiteral("done"), QStringLiteral("完成任务")},
        };
        for (const QString &status : {QStringLiteral("todo"), QStringLiteral("doing"), QStringLiteral("done")}) {
            if (status == info.status) continue;
            auto *button = makeButton(labels.value(status), status == QLatin1String("done") ? QStringLiteral("primary") : QStringLiteral("secondary"), page);
            states->addWidget(button);
            connect(button, &QPushButton::clicked, this, [this, id = node->id, status] { emit statusRequested(id, status); });
        }
        states->addStretch();
        layout->addLayout(states);
    }

    auto section = [&](const QString &title, QWidget *body) {
        layout->addSpacing(8);
        layout->addWidget(textLabel(title, 12, QFont::Medium));
        layout->addWidget(body);
    };
    auto links = [&](const QStringList &ids, const QString &empty) {
        auto *host = new QWidget;
        auto *list = new QVBoxLayout(host);
        list->setContentsMargins(0, 0, 0, 0);
        list->setSpacing(2);
        if (ids.isEmpty()) list->addWidget(textLabel(empty, 10.5, QFont::Normal, QStringLiteral("muted")));
        for (const QString &id : ids) {
            const Project::Node *other = project_->node(id);
            if (!other) continue;
            auto *row = new QHBoxLayout;
            auto *link = makeButton(other->title, QStringLiteral("quiet"), host);
            link->setStyleSheet(QStringLiteral("text-align: left; color: %1;").arg(theme_.interactive.name()));
            connect(link, &QPushButton::clicked, this, [this, id] { emit selectRequested(id); });
            row->addWidget(link, 1);
            row->addWidget(textLabel(other->owner.isEmpty() ? QStringLiteral("未分配跟进人") : other->owner, 10.5, QFont::Normal, QStringLiteral("muted")));
            list->addLayout(row);
        }
        return host;
    };
    if (!info.blockers.isEmpty() || node->kind == QLatin1String("milestone"))
        section(QStringLiteral("阻塞者"), links(info.blockers, QStringLiteral("没有未完成的阻塞者")));
    if (!info.riskSources.isEmpty()) section(QStringLiteral("风险来源"), links(info.riskSources, QString()));

    auto *facts = new QWidget;
    auto *factGrid = new QGridLayout(facts);
    factGrid->setContentsMargins(0, 0, 0, 0);
    factGrid->addWidget(textLabel(QStringLiteral("当前日期区间"), 10.5, QFont::Normal, QStringLiteral("muted")), 0, 0, 1, 2);
    factGrid->addWidget(textLabel(dateRangeText(node->startDate, node->endDate), 12, QFont::Normal), 1, 0, 1, 2);
    const QList<QPair<QString, QString>> entries = {
        {QStringLiteral("跟进人"), node->owner.isEmpty() ? QStringLiteral("—") : node->owner},
        {QStringLiteral("下次跟进日"), dateText(node->followUp)},
        {QStringLiteral("原定截止日"), dateText(node->originalDue)},
    };
    int index = 2;
    for (const auto &entry : entries) {
        factGrid->addWidget(textLabel(entry.first, 10.5, QFont::Normal, QStringLiteral("muted")), index / 2 * 2, index % 2);
        factGrid->addWidget(textLabel(entry.second, 12, QFont::Normal), index / 2 * 2 + 1, index % 2);
        ++index;
    }
    if (!node->milestoneId.isEmpty()) {
        const Project::Node *milestone = project_->node(node->milestoneId);
        factGrid->addWidget(textLabel(QStringLiteral("所属里程碑"), 10.5, QFont::Normal, QStringLiteral("muted")), 4, 1);
        factGrid->addWidget(textLabel(milestone ? milestone->title : node->milestoneId, 12, QFont::Normal), 5, 1);
    }
    section(QStringLiteral("任务信息"), facts);
    if (!node->notes.isEmpty()) section(QStringLiteral("备注"), textLabel(node->notes, 12, QFont::Normal));
    if (!project_->predecessors(node->id).isEmpty() || !project_->successors(node->id).isEmpty()) {
        auto *deps = new QWidget;
        auto *depLayout = new QVBoxLayout(deps);
        depLayout->setContentsMargins(0, 0, 0, 0);
        if (!project_->predecessors(node->id).isEmpty()) {
            depLayout->addWidget(textLabel(QStringLiteral("前置"), 10.5, QFont::Normal, QStringLiteral("muted")));
            depLayout->addWidget(links(project_->predecessors(node->id), QString()));
        }
        if (!project_->successors(node->id).isEmpty()) {
            depLayout->addWidget(textLabel(QStringLiteral("后续"), 10.5, QFont::Normal, QStringLiteral("muted")));
            depLayout->addWidget(links(project_->successors(node->id), QString()));
        }
        section(QStringLiteral("显式依赖"), deps);
    }
    auto *history = new QWidget;
    auto *historyLayout = new QVBoxLayout(history);
    historyLayout->setContentsMargins(0, 0, 0, 0);
    if (node->history.isEmpty()) historyLayout->addWidget(textLabel(QStringLiteral("暂无历史记录"), 10.5, QFont::Normal, QStringLiteral("muted")));
    QVector<Project::History> records = node->history;
    std::sort(records.begin(), records.end(), [](const Project::History &a, const Project::History &b) { return a.at > b.at; });
    for (const auto &record : records) {
        historyLayout->addWidget(textLabel(record.message, 12, QFont::Normal));
        historyLayout->addWidget(textLabel(QLocale().toString(record.at, QLocale::ShortFormat), 10.5, QFont::Normal, QStringLiteral("muted")));
    }
    section(QStringLiteral("历史"), history);
    layout->addStretch();
    scroll_->setWidget(page);
    scroll_->verticalScrollBar()->setValue(scroll);
}

MetricsPanel::MetricsPanel(Project *project, QWidget *parent) : QWidget(parent), project_(project), theme_(Theme::light()) {
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 12, 16, 16);
    range_ = new QComboBox(this);
    outer->addWidget(range_);
    body_ = new QVBoxLayout;
    outer->addLayout(body_);
    outer->addStretch();
    connect(range_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        scope_ = range_->currentData().toString();
        pinnedMilestone_ = project_->node(scope_) && project_->node(scope_)->kind == QLatin1String("milestone");
        sync();
    });
}

void MetricsPanel::setTheme(const Theme &theme) { theme_ = theme; sync(); }

void MetricsPanel::followScope(const QString &scope) {
    if (pinnedMilestone_) return;
    scope_ = scope;
    sync();
}

void MetricsPanel::showMilestone(const QString &id) {
    scope_ = id;
    pinnedMilestone_ = true;
    sync();
}

void MetricsPanel::sync() {
    if (scope_.isEmpty()) scope_ = project_->scope();
    QSignalBlocker blocker(range_);
    range_->clear();
    range_->addItem(QStringLiteral("整个项目"), QStringLiteral("all"));
    for (const auto &plan : project_->plans()) range_->addItem(plan.second, plan.first);
    for (const auto &node : {QStringLiteral("M-RELEASE"), QStringLiteral("M-SIGN")}) {
        if (const Project::Node *item = project_->node(node)) range_->addItem(item->title, item->id);
    }
    const int index = range_->findData(scope_);
    range_->setCurrentIndex(index < 0 ? 0 : index);
    if (index < 0) scope_ = QStringLiteral("all");

    while (QLayoutItem *item = body_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const Project::Metrics metrics = project_->metrics(scope_);
    body_->addWidget(textLabel(QStringLiteral("%1 · %2").arg(metrics.scopeTitle, dateText(metrics.observed)), 10.5, QFont::Normal, QStringLiteral("muted")));
    auto card = [&](const QString &label, const QString &value, const QString &note) {
        auto *row = new QWidget;
        auto *grid = new QGridLayout(row);
        grid->setContentsMargins(0, 8, 0, 8);
        grid->addWidget(textLabel(label, 12, QFont::Medium), 0, 0);
        auto *number = textLabel(value, 13.5, QFont::Medium);
        number->setAlignment(Qt::AlignRight);
        grid->addWidget(number, 0, 1);
        grid->addWidget(textLabel(note, 10.5, QFont::Normal, QStringLiteral("muted")), 1, 0, 1, 2);
        body_->addWidget(row);
    };
    const bool milestone = project_->node(scope_) && project_->node(scope_)->kind == QLatin1String("milestone");
    card(QStringLiteral("任务完成比例"), ratioText(metrics.completeDone, metrics.completeTotal),
         QStringLiteral("已完成 %1 项 · 样本 %2 项").arg(metrics.completeDone).arg(metrics.completeTotal));
    if (!milestone) {
        card(QStringLiteral("延期率"), ratioText(metrics.lateDone, metrics.lateTotal),
             QStringLiteral("%1 至 %2 · 终止日期").arg(dateText(metrics.periodStart), dateText(metrics.periodEnd)));
        card(QStringLiteral("本周投入"), QStringLiteral("%1 天").arg(QString::number(metrics.effort, 'f', metrics.effort == 0 ? 0 : 1)),
             QStringLiteral("%1 起 · 按实际发生日 · 周一起").arg(dateText(metrics.weekStart)));
    }
}

TaskListPanel::TaskListPanel(Project *project, QWidget *parent) : QWidget(parent), project_(project) {
    table_ = new QTableWidget(this);
    table_->setColumnCount(6);
    table_->setHorizontalHeaderLabels({QStringLiteral("名称"), QStringLiteral("状态"), QStringLiteral("跟进人"),
                                       QStringLiteral("原定截止日"), QStringLiteral("当前日期区间"), QStringLiteral("操作")});
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setShowGrid(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    table_->setFont(appFont(12));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(table_);
    connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
        if (guard_) return;
        const auto selected = table_->selectedItems();
        if (selected.isEmpty()) return;
        emit openRequested(selected.first()->data(Qt::UserRole).toString());
    });
}

void TaskListPanel::sync() {
    guard_ = true;
    table_->setRowCount(0);
    int row = 0;
    for (const QString &id : project_->listIds(project_->scope())) {
        const Project::Node *node = project_->node(id);
        if (!node) continue;
        table_->insertRow(row);
        table_->setRowHeight(row, 44);
        auto name = new QTableWidgetItem(node->title);
        name->setData(Qt::UserRole, id);
        name->setFont(appFont(12, QFont::Medium));
        if (project_->scope() == QLatin1String("all")) name->setToolTip(project_->planName(node->planId));
        table_->setItem(row, 0, name);
        table_->setItem(row, 1, new QTableWidgetItem(project_->statusBadges(id).join(QStringLiteral(" · "))));
        table_->setItem(row, 2, new QTableWidgetItem(node->owner.isEmpty() ? QStringLiteral("—") : node->owner));
        table_->setItem(row, 3, new QTableWidgetItem(dateText(node->originalDue)));
        table_->setItem(row, 4, new QTableWidgetItem(dateRangeText(node->startDate, node->endDate)));
        for (int column = 0; column < 5; ++column) table_->item(row, column)->setData(Qt::UserRole, id);
        auto *edit = makeButton(QStringLiteral("编辑"), QStringLiteral("quiet"), table_);
        edit->setMinimumHeight(32);
        table_->setCellWidget(row, 5, edit);
        connect(edit, &QPushButton::clicked, this, [this, id] {
            emit openRequested(id);
            emit editRequested(id);
        });
        ++row;
    }
    guard_ = false;
    updateSelection();
}

void TaskListPanel::updateSelection() {
    guard_ = true;
    table_->clearSelection();
    for (int row = 0; row < table_->rowCount(); ++row) {
        if (table_->item(row, 0)->data(Qt::UserRole).toString() == project_->selectedId()) {
            table_->selectRow(row);
            break;
        }
    }
    guard_ = false;
}

TimelinePanel::TimelinePanel(Project *project, QWidget *parent)
    : QWidget(parent), project_(project), theme_(Theme::light()) {
    setMouseTracking(true);
    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(12, 8, 12, 8);
    currentButton_ = makeButton(QStringLiteral("当前日期区间"), QStringLiteral("segment"), this);
    originalButton_ = makeButton(QStringLiteral("原定截止日"), QStringLiteral("segment"), this);
    currentButton_->setCheckable(true);
    originalButton_->setCheckable(true);
    currentButton_->setChecked(true);
    auto *modes = new QButtonGroup(this);
    modes->setExclusive(true);
    modes->addButton(currentButton_);
    modes->addButton(originalButton_);
    filterBox_ = new QComboBox(this);
    filterBox_->addItem(QStringLiteral("当前范围"), QStringLiteral("scope"));
    filterBox_->addItem(QStringLiteral("发布计划"), QStringLiteral("release"));
    filterBox_->addItem(QStringLiteral("平台计划"), QStringLiteral("platform"));
    filterBox_->addItem(QStringLiteral("整个项目"), QStringLiteral("all"));
    auto *fit = makeButton(QStringLiteral("适配"), QStringLiteral("quiet"), this);
    bar->addWidget(currentButton_);
    bar->addWidget(originalButton_);
    bar->addSpacing(12);
    bar->addWidget(filterBox_);
    bar->addStretch();
    bar->addWidget(fit);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(bar);
    layout->addStretch();
    connect(currentButton_, &QPushButton::clicked, this, [this] { original_ = false; update(); });
    connect(originalButton_, &QPushButton::clicked, this, [this] { original_ = true; update(); });
    connect(filterBox_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { filter_ = filterBox_->currentData().toString(); update(); });
    connect(fit, &QPushButton::clicked, this, [this] { zoom_ = 1; origin_ = {}; update(); });
}

void TimelinePanel::setTheme(const Theme &theme) { theme_ = theme; update(); }

void TimelinePanel::sync() { update(); }

QRect TimelinePanel::plot() const {
    return rect().adjusted(0, 52, 0, 0);
}

void TimelinePanel::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), theme_.canvas);
    painter.fillRect(QRect(0, 0, width(), 52), theme_.surface);
    const QRect area = plot();
    const int rail = 200;
    const int axis = 36;
    QString scope = filter_ == QLatin1String("scope") ? project_->scope() : filter_;
    const QVector<QString> ids = project_->timelineIds(scope);
    QDate minDate = project_->today();
    QDate maxDate = project_->today();
    struct Mark {
        QString id;
        QDate start;
        QDate date;
        QString title;
        QString meta;
        bool milestone;
        bool overdue;
        bool conflict;
        bool pending;
    };
    QVector<Mark> marks;
    for (const QString &id : ids) {
        const Project::Node *node = project_->node(id);
        if (!node) continue;
        const QDate start = original_ ? QDate() : node->startDate;
        const QDate end = original_ ? node->originalDue : node->endDate;
        const QDate date = end.isValid() ? end : start;
        if (!date.isValid()) continue;
        minDate = std::min(minDate, start.isValid() ? start : date);
        maxDate = std::max(maxDate, date);
        const Project::Analysis info = project_->analysisOf(id);
        marks.push_back({id, start, date, node->title,
                         project_->scope() == QLatin1String("all") ? project_->planName(node->planId) : node->owner,
                         node->kind == QLatin1String("milestone"), info.overdue, info.conflict, info.status == QLatin1String("pending")});
    }
    minDate = minDate.addDays(-2);
    maxDate = maxDate.addDays(2);
    const qreal dayWidth = 36 * zoom_;
    const int rowHeight = 56;
    painter.setPen(theme_.hairline);
    painter.drawLine(rail, area.top() + axis, width(), area.top() + axis);
    painter.drawLine(rail, area.top(), rail, height());
    painter.setFont(appFont(10.5));
    painter.setPen(theme_.muted);
    painter.drawText(QRect(12, area.top(), rail - 16, axis), Qt::AlignVCenter,
                     original_ ? QStringLiteral("原定截止日") : QStringLiteral("当前日期区间"));
    rows_.clear();
    auto xFor = [&](const QDate &date) { return rail + 24 + int(minDate.daysTo(date) * dayWidth) - origin_.x(); };
    int lastLabelRight = rail;
    const auto firstVisibleDay = qMax<qint64>(0, (origin_.x() - 44) / dayWidth);
    const auto lastVisibleDay = qMin<qint64>(minDate.daysTo(maxDate), (width() - rail + origin_.x() + 16) / dayWidth);
    for (qint64 day = firstVisibleDay; day <= lastVisibleDay; ++day) {
        const QDate date = minDate.addDays(day);
        const int x = xFor(date);
        if (x < rail - 20 || x > width() + 40) continue;
        painter.setPen(QPen(theme_.hairline, date == project_->today() ? 1.6 : 1));
        painter.drawLine(x, area.top() + (date == project_->today() ? 0 : axis), x, height());
        const QString label = QLocale().toString(date, QStringLiteral("M/d"));
        const int labelWidth = painter.fontMetrics().horizontalAdvance(label) + 10;
        if (x < lastLabelRight) continue;
        painter.setPen(date == project_->today() ? theme_.interactive : theme_.muted);
        painter.drawText(QRect(x + 4, area.top(), labelWidth, axis), Qt::AlignVCenter, label);
        lastLabelRight = x + labelWidth;
    }
    const int todayX = xFor(project_->today());
    painter.setPen(QPen(theme_.interactive, 1.4));
    painter.drawLine(todayX, area.top() + axis, todayX, height());
    int y = area.top() + axis - origin_.y();
    for (const Mark &mark : marks) {
        y += rowHeight;
        const bool selected = mark.id == project_->selectedId();
        if (selected) {
            painter.fillRect(QRect(0, y - rowHeight + 8, rail, rowHeight), theme_.soft);
            painter.fillRect(QRect(0, y - rowHeight + 8, 3, rowHeight), theme_.interactive);
        }
        painter.setPen(theme_.text);
        painter.setFont(appFont(12, QFont::Medium));
        painter.drawText(QRect(16, y - rowHeight + 12, rail - 28, 22), Qt::AlignLeft, painter.fontMetrics().elidedText(mark.title, Qt::ElideRight, rail - 28));
        painter.setPen(theme_.muted);
        painter.setFont(appFont(10.5));
        painter.drawText(QRect(16, y - rowHeight + 32, rail - 28, 16), Qt::AlignLeft, mark.meta);
        const int x = xFor(mark.date);
        QColor color = mark.conflict ? theme_.conflict : mark.overdue ? theme_.danger : mark.pending ? theme_.warning : theme_.focus;
        painter.setPen(QPen(color, 2));
        painter.setBrush(mark.pending ? QBrush(Qt::NoBrush) : QBrush(color));
        QRect marker(x - 7, y - rowHeight / 2 - 7, 14, 14);
        QRect hitArea = marker.adjusted(-8, -8, 8, 8);
        painter.save();
        painter.setClipRect(QRect(rail, area.top() + axis, width() - rail, height() - area.top() - axis));
        if (mark.start.isValid() && mark.start < mark.date) {
            const int startX = xFor(mark.start);
            const int centerY = marker.center().y();
            painter.drawRoundedRect(QRect(startX, centerY - 4, x - startX, 8), 3, 3);
            hitArea.setLeft(startX - 8);
        }
        if (mark.milestone) {
            QPolygonF diamond;
            const QPoint c = marker.center();
            diamond << QPointF(c.x(), c.y() - 8) << QPointF(c.x() + 8, c.y()) << QPointF(c.x(), c.y() + 8) << QPointF(c.x() - 8, c.y());
            painter.drawPolygon(diamond);
        } else if (mark.overdue) {
            QPolygonF triangle;
            const QPoint c = marker.center();
            triangle << QPointF(c.x(), c.y() - 8) << QPointF(c.x() + 8, c.y() + 7) << QPointF(c.x() - 8, c.y() + 7);
            painter.drawPolygon(triangle);
        } else {
            painter.drawEllipse(marker);
        }
        painter.restore();
        rows_.push_back({mark.id, marker.center(), hitArea});
    }
    painter.setClipRect(QRect(rail, area.top() + axis, width() - rail, height() - area.top() - axis));
    painter.setPen(theme_.link);
    for (const auto &row : rows_) {
        for (const QString &next : project_->successors(row.id)) {
            const auto target = std::find_if(rows_.begin(), rows_.end(), [&](const Row &item) { return item.id == next; });
            if (target == rows_.end()) continue;
            painter.drawLine(row.anchor, target->anchor);
        }
    }
}

void TimelinePanel::mousePressEvent(QMouseEvent *event) {
    const int rail = 200;
    const QRect area = plot();
    if (event->pos().y() < area.top() + 36) return;
    if (event->pos().x() >= rail) {
        for (const auto &row : rows_) {
            if (row.hitArea.contains(event->pos())) {
                emit openRequested(row.id);
                return;
            }
        }
    } else {
        int y = area.top() + 36 - origin_.y();
        for (const auto &row : rows_) {
            y += 56;
            if (event->pos().y() < y && event->pos().y() > y - 56) {
                emit openRequested(row.id);
                return;
            }
        }
    }
}

void TimelinePanel::wheelEvent(QWheelEvent *event) {
    if (event->modifiers() & Qt::ControlModifier) {
        zoom_ = qBound(0.4, zoom_ * (event->angleDelta().y() > 0 ? 1.1 : 0.9), 2.5);
    } else if (event->angleDelta().x() != 0 || event->modifiers() & Qt::ShiftModifier) {
        origin_.rx() -= event->angleDelta().x() != 0 ? event->angleDelta().x() : event->angleDelta().y();
    } else {
        origin_.ry() -= event->angleDelta().y();
    }
    origin_.setX(qMax(0, origin_.x()));
    origin_.setY(qMax(0, origin_.y()));
    update();
}
