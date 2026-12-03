#include "panels.hpp"

#include "compat.hpp"

#include <QButtonGroup>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QKeyEvent>
#include <QLocale>
#include <QScrollBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QProgressBar>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QShortcut>
#include <QTableWidget>
#include <QTabBar>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>
#include <algorithm>

namespace {

QLabel *textLabel(const QString &text, qreal size, int weight, const QString &role = {}) {
    auto *label = new QLabel(text);
    label->setFont(appFont(size, weight));
    label->setTextFormat(Qt::PlainText);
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
    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(QStringLiteral("inspectorScroll"));
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *host = new QWidget;
    layout_ = new QVBoxLayout(host);
    layout_->setContentsMargins(4, 5, 4, 8);
    layout_->setSpacing(3);
    scroll_->setWidget(host);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(19, 1, 19, 0);
    outer->addWidget(scroll_);
}

void FollowPanel::setTheme(const Theme &theme) { theme_ = theme; sync(); }

void FollowPanel::setReadOnly(bool readOnly) {
    if (readOnly_ == readOnly) return;
    readOnly_ = readOnly;
    sync();
}

void FollowPanel::updateSelection() {
    for (auto *button : findChildren<QPushButton *>()) {
        if (button->property("followId").isValid())
            button->setChecked(button->property("followId").toString() == project_->selectedId());
    }
}

void FollowPanel::sync() {
    const int previous = scroll_->verticalScrollBar()->value();
    while (QLayoutItem *item = layout_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const auto rows = project_->followUps(project_->scope());
    if (rows.isEmpty())
        layout_->addWidget(textLabel(QStringLiteral("当前范围没有近期跟进事项"), 10, QFont::Normal, QStringLiteral("muted")));
    const QStringList groups = {QStringLiteral("已逾期"), QStringLiteral("今日"), QStringLiteral("即将到期")};
    for (const QString &group : groups) {
        const auto count = std::count_if(rows.cbegin(), rows.cend(), [&](const Project::FollowRow &row) { return row.group == group; });
        if (!count) continue;
        const bool overdue = group == QStringLiteral("已逾期");
        auto *heading = textLabel(QStringLiteral("%1 · %2").arg(group).arg(count), 9.5, QFont::Medium,
                                  overdue ? QStringLiteral("danger") : QStringLiteral("muted"));
        heading->setContentsMargins(0, 4, 0, 0);
        layout_->addWidget(heading);
        for (const auto &row : rows) {
            if (row.group != group) continue;
            const auto *node = project_->node(row.id);
            auto *line = new QWidget;
            auto *rowLayout = new QHBoxLayout(line);
            rowLayout->setContentsMargins(0, 0, 0, 0);
            rowLayout->setSpacing(3);
            auto *summary = makeButton({}, QStringLiteral("follow"), line);
            summary->setProperty("followId", row.id);
            summary->setCheckable(true);
            auto *contents = new QGridLayout(summary);
            contents->setContentsMargins(3, 2, 3, 4);
            contents->setHorizontalSpacing(5);
            contents->setVerticalSpacing(0);
            auto *dot = textLabel(overdue ? QStringLiteral("●") : QStringLiteral("○"), 8.5, QFont::Normal,
                                  overdue ? QStringLiteral("danger") : QStringLiteral("muted"));
            contents->addWidget(dot, 0, 0, Qt::AlignTop);
            contents->addWidget(textLabel(node->title, 10.5, QFont::Medium), 0, 1);
            auto *date = textLabel(shortDateText(row.date), 9, QFont::Normal, QStringLiteral("muted"));
            date->setWordWrap(false);
            contents->addWidget(date, 0, 2, Qt::AlignRight | Qt::AlignTop);
            QStringList meta;
            meta << (node->owner.isEmpty() ? QStringLiteral("未分配") : node->owner);
            if (project_->scope() == QLatin1String("all")) meta << project_->planName(node->planId);
            meta << row.reasons;
            contents->addWidget(textLabel(meta.join(QStringLiteral(" · ")), 8.5, QFont::Normal, QStringLiteral("muted")), 1, 1, 1, 2);
            contents->setColumnStretch(1, 1);
            summary->setAccessibleName(QStringLiteral("%1，%2，%3").arg(node->title, dateText(row.date), meta.join(QStringLiteral("，"))));
            for (auto *label : summary->findChildren<QLabel *>()) label->setAttribute(Qt::WA_TransparentForMouseEvents);
            rowLayout->addWidget(summary, 1);
            connect(summary, &QPushButton::clicked, this, [this, id = row.id] {
                emit openRequested(id);
                updateSelection();
            });
            if (!readOnly_) {
                auto *record = makeButton({}, QStringLiteral("quiet"), line);
                record->setFixedSize(27, 30);
                record->setIcon(sketchIcon(SketchIcon::Edit, theme_.interactive));
                record->setIconSize(QSize(15, 15));
                record->setAccessibleName(QStringLiteral("记录跟进：%1").arg(node->title));
                record->setToolTip(record->accessibleName());
                rowLayout->addWidget(record, 0, Qt::AlignTop);
                connect(record, &QPushButton::clicked, this, [this, id = row.id] {
                    emit openRequested(id);
                    emit recordRequested(id);
                });
            }
            layout_->addWidget(line);
        }
    }
    layout_->addStretch();
    updateSelection();
    scroll_->verticalScrollBar()->setValue(previous);
}

DetailPanel::DetailPanel(Project *project, QWidget *parent) : QWidget(parent), project_(project), theme_(Theme::light()) {
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(21, 8, 21, 2);
    outer->setSpacing(4);
    kind_ = textLabel({}, 9.5, QFont::Medium, QStringLiteral("accent"));
    title_ = textLabel({}, 19, QFont::Bold);
    title_->setFont(displayFont(19));
    badges_ = new QLabel(this);
    badges_->setTextFormat(Qt::RichText);
    badges_->setWordWrap(true);
    badges_->setFont(appFont(9.5));
    badges_->setContentsMargins(0, 2, 0, 3);
    outer->addWidget(kind_);
    outer->addWidget(title_);
    outer->addWidget(badges_);
    tabs_ = new QTabBar(this);
    tabs_->setObjectName(QStringLiteral("detailTabs"));
    tabs_->setAccessibleName(QStringLiteral("详情视图"));
    tabs_->setExpanding(false);
    tabs_->addTab(QStringLiteral("概览"));
    tabs_->addTab(QStringLiteral("依赖与归属"));
    tabs_->addTab(QStringLiteral("历史"));
    outer->addWidget(tabs_);
    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(QStringLiteral("inspectorScroll"));
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll_, 1);
    connect(tabs_, &QTabBar::currentChanged, this, [this] { sync(true); });
}

void DetailPanel::setTheme(const Theme &theme) { theme_ = theme; sync(false); }

void DetailPanel::setReadOnly(bool readOnly) {
    if (readOnly_ == readOnly) return;
    readOnly_ = readOnly;
    sync(false);
}

void DetailPanel::sync(bool resetScroll) {
    const int previous = resetScroll ? 0 : scroll_->verticalScrollBar()->value();
    const bool restoreFocus = scroll_->widget() && scroll_->widget()->isAncestorOf(QApplication::focusWidget());
    if (lastNode_ != project_->selectedId()) {
        lastNode_ = project_->selectedId();
        QSignalBlocker blocker(tabs_);
        tabs_->setCurrentIndex(0);
    }
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 6, 2, 7);
    layout->setSpacing(8);
    const auto *node = project_->node(project_->selectedId());
    for (auto *widget : {static_cast<QWidget *>(kind_), static_cast<QWidget *>(title_),
                         static_cast<QWidget *>(badges_), static_cast<QWidget *>(tabs_)}) widget->setVisible(node);
    if (!node) {
        layout->addWidget(textLabel(QStringLiteral("选择节点查看状态与依赖。"), 10.5, QFont::Normal, QStringLiteral("muted")));
        layout->addStretch();
        scroll_->setWidget(page);
        return;
    }
    const QString id = node->id;
    const Project::Analysis info = project_->analysisOf(id);
    const bool milestone = node->kind == QLatin1String("milestone");
    const bool external = project_->isExternal(project_->scope(), id);
    const QString type = milestone ? QStringLiteral("里程碑") : info.leaf ? QStringLiteral("任务") : QStringLiteral("父任务");
    kind_->setText(project_->planName(node->planId) + QStringLiteral(" · ") + type);
    title_->setText(node->title);
    const auto statuses = project_->statusBadges(id);
    QStringList rich;
    QStringList statusLabels;
    for (const auto &badge : statuses) {
        const QString display = badge.startsWith(QStringLiteral("等待")) ? QStringLiteral("等待") : badge;
        statusLabels << display;
        const QColor ink = statusInk(badge, theme_);
        const QColor fill = ink == theme_.danger ? theme_.dangerSoft : ink == theme_.warning ? theme_.warningSoft
                            : ink == theme_.success ? theme_.successSoft : ink == theme_.interactive ? theme_.soft : theme_.surface;
        rich << QStringLiteral("<span style='color:%1; background-color:%2'>&nbsp;◦ %3&nbsp;</span>")
                    .arg(ink.name(), fill.name(), display.toHtmlEscaped());
    }
    badges_->setText(rich.join(QStringLiteral(" ")));
    badges_->setAccessibleName(statusLabels.join(QStringLiteral("，")));
    badges_->setToolTip(statuses.join(QStringLiteral(" · ")));

    auto linkRows = [&](QVBoxLayout *container, const QStringList &ids) {
        if (ids.isEmpty()) container->addWidget(textLabel(QStringLiteral("无"), 9.5, QFont::Normal, QStringLiteral("muted")));
        for (const QString &otherId : ids) {
            const auto *other = project_->node(otherId);
            if (!other) continue;
            auto *row = new QHBoxLayout;
            row->setSpacing(4);
            auto *link = makeButton(other->title, QStringLiteral("link"), page);
            link->setMinimumHeight(27);
            link->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            link->setToolTip(other->title);
            connect(link, &QPushButton::clicked, this, [this, otherId] { emit selectRequested(otherId); });
            row->addWidget(link, 1);
            auto *owner = textLabel(other->owner.isEmpty() ? QStringLiteral("未分配") : other->owner, 9, QFont::Normal, QStringLiteral("muted"));
            owner->setMaximumWidth(90);
            owner->setWordWrap(false);
            row->addWidget(owner);
            container->addLayout(row);
        }
    };
    auto section = [&](const QString &heading, const QStringList &ids) {
        layout->addWidget(textLabel(heading, 10.5, QFont::Medium));
        linkRows(layout, ids);
    };

    if (tabs_->currentIndex() == 0) {
        if (milestone || !info.leaf) {
            const QString progressTitle = milestone ? QStringLiteral("里程碑归属进度") : QStringLiteral("子任务完成进度");
            auto *caption = new QHBoxLayout;
            caption->addWidget(textLabel(progressTitle, 10, QFont::Medium), 1);
            const QString progress = info.total ? QStringLiteral("%1 / %2").arg(info.done).arg(info.total) : QStringLiteral("暂无归属任务");
            auto *value = textLabel(progress, 9.5, QFont::Normal, QStringLiteral("accent"));
            if (info.total) value->setFont(numberFont(13));
            caption->addWidget(value);
            layout->addLayout(caption);
            if (info.total) {
                auto *bar = makeProgressBar(page);
                bar->setAccessibleName(progressTitle);
                bar->setRange(0, info.total);
                bar->setValue(info.done);
                layout->addWidget(bar);
            }
        }
        if (!info.blockers.isEmpty()) {
            auto *note = new QFrame(page);
            note->setObjectName(QStringLiteral("blockerNote"));
            auto *box = new QVBoxLayout(note);
            box->setContentsMargins(7, 5, 7, 4);
            box->setSpacing(1);
            auto *noteTitle = new QHBoxLayout;
            noteTitle->setSpacing(5);
            auto *icon = new QLabel(note);
            icon->setPixmap(sketchIcon(SketchIcon::Alert, theme_.danger).pixmap(14, 14));
            noteTitle->addWidget(icon);
            noteTitle->addWidget(textLabel(QStringLiteral("阻塞者"), 9.5, QFont::Medium, QStringLiteral("danger")), 1);
            box->addLayout(noteTitle);
            linkRows(box, info.blockers);
            layout->addWidget(note);
        } else if (milestone && info.done != info.total) {
            layout->addWidget(textLabel(QStringLiteral("还有归属任务待完成。"), 9.5, QFont::Normal, QStringLiteral("muted")));
        }
        if (!info.riskSources.isEmpty()) section(QStringLiteral("风险来源"), info.riskSources);

        auto *facts = new QGridLayout;
        facts->setSpacing(7);
        facts->setColumnStretch(0, 1);
        facts->setColumnStretch(1, 1);
        const auto fact = [&](int row, int column, const QString &name, const QString &value, int span = 1) {
            auto *field = new QVBoxLayout;
            field->setSpacing(1);
            field->addWidget(textLabel(name, 9, QFont::Normal, QStringLiteral("muted")));
            field->addWidget(textLabel(value, 10, QFont::Normal));
            facts->addLayout(field, row, column, 1, span);
        };
        fact(0, 0, QStringLiteral("跟进人"), node->owner.isEmpty() ? QStringLiteral("未分配") : node->owner);
        fact(0, 1, QStringLiteral("当前日期区间"), shortDateRangeText(node->startDate, node->endDate));
        fact(1, 0, QStringLiteral("原定截止日"), shortDateText(node->originalDue));
        fact(1, 1, QStringLiteral("下次跟进日"), shortDateText(node->followUp));
        if (const auto *memberOf = project_->node(node->milestoneId))
            fact(2, 0, QStringLiteral("所属里程碑"), memberOf->title, 2);
        if (!node->notes.isEmpty()) fact(3, 0, QStringLiteral("备注"), node->notes, 2);
        layout->addLayout(facts);
    } else if (tabs_->currentIndex() == 1) {
        section(QStringLiteral("前置节点"), project_->predecessors(id));
        section(QStringLiteral("后续节点"), project_->successors(id));
        if (milestone) section(QStringLiteral("归属任务"), info.members);
        if (!info.children.isEmpty()) section(QStringLiteral("子任务"), info.children);
    } else {
        QVector<Project::History> records = node->history;
        std::stable_sort(records.begin(), records.end(), [](const auto &a, const auto &b) { return a.at > b.at; });
        if (records.isEmpty()) layout->addWidget(textLabel(QStringLiteral("暂无历史记录。"), 10, QFont::Normal, QStringLiteral("muted")));
        for (const auto &record : records) {
            auto *entry = new QVBoxLayout;
            entry->setSpacing(2);
            entry->addWidget(textLabel(record.message, 10.5, QFont::Normal));
            entry->addWidget(textLabel(QLocale().toString(record.at, QLocale::ShortFormat), 9, QFont::Normal, QStringLiteral("muted")));
            layout->addLayout(entry);
        }
    }

    auto *actions = new QGridLayout;
    actions->setSpacing(4);
    int actionIndex = 0;
    auto add = [&](const QString &label, const QString &role, auto handler) {
        auto *button = makeButton(label, role, page);
        button->setMinimumHeight(32);
        actions->addWidget(button, actionIndex / 2, actionIndex % 2, Qt::AlignLeft);
        ++actionIndex;
        connect(button, &QPushButton::clicked, this, handler);
        return button;
    };
    if (!readOnly_ && milestone && info.status != QLatin1String("confirmed")) {
        add(QStringLiteral("确认里程碑"), QStringLiteral("primary"), [this, id] { emit confirmRequested(id); })->setEnabled(info.canConfirm);
    } else if (!readOnly_ && !milestone && info.leaf && info.status != QLatin1String("done")) {
        add(QStringLiteral("完成任务"), QStringLiteral("primary"), [this, id] { emit statusRequested(id, QStringLiteral("done")); });
    }
    add(QStringLiteral("在图中定位"), QStringLiteral("secondary"), [this, id] { emit locateRequested(id); });
    if (external) add(QStringLiteral("前往所属计划"), QStringLiteral("secondary"), [this, id] { emit openPlanRequested(id); });
    if (!readOnly_ && !milestone && info.leaf) {
        if (info.status != QLatin1String("todo")) {
            add(info.status == QLatin1String("done") ? QStringLiteral("重开任务") : QStringLiteral("标为未开始"),
                QStringLiteral("quiet"), [this, id] { emit statusRequested(id, QStringLiteral("todo")); });
        }
        if (info.status != QLatin1String("doing")) {
            add(info.status == QLatin1String("todo") ? QStringLiteral("开始任务") : QStringLiteral("标为进行中"),
                QStringLiteral("quiet"), [this, id] { emit statusRequested(id, QStringLiteral("doing")); });
        }
    }
    if (milestone) add(QStringLiteral("查看完成比例"), QStringLiteral("quiet"), [this, id] { emit metricsRequested(id); });
    if (!readOnly_) {
        add(QStringLiteral("记录跟进"), QStringLiteral("quiet"), [this, id] { emit followRequested(id); });
        if (!milestone && !external)
            add(QStringLiteral("新建子任务"), QStringLiteral("quiet"), [this, id] { emit subtaskRequested(id); });
    }
    layout->addLayout(actions);
    layout->addStretch();
    scroll_->setWidget(page);
    scroll_->verticalScrollBar()->setValue(previous);
    if (restoreFocus) tabs_->setFocus(Qt::OtherFocusReason);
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

void MetricsPanel::followScope(const QString &scope, bool resetPin) {
    if (pinnedMilestone_ && !resetPin) return;
    pinnedMilestone_ = false;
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
    for (const QString &id : project_->listIds(QStringLiteral("all"))) {
        const auto *node = project_->node(id);
        if (node->kind == QLatin1String("milestone")) range_->addItem(node->title, id);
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
    table_->setAccessibleName(QStringLiteral("任务清单"));
    setFocusProxy(table_);
    table_->setColumnCount(6);
    table_->setHorizontalHeaderLabels({QStringLiteral("节点名称"), QStringLiteral("计划"), QStringLiteral("状态"),
                                       QStringLiteral("跟进人"), QStringLiteral("当前日期区间"), QStringLiteral("原定截止日")});
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setShowGrid(false);
    table_->setTextElideMode(Qt::ElideRight);
    auto *header = table_->horizontalHeader();
    header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    header->setMinimumSectionSize(65);
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->setColumnWidth(1, 87);
    table_->setColumnWidth(2, 121);
    table_->setColumnWidth(3, 69);
    table_->setColumnWidth(4, 125);
    table_->setColumnWidth(5, 105);
    table_->setFont(appFont(10));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(table_);
    connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
        if (guard_) return;
        const auto selected = table_->selectedItems();
        if (!selected.isEmpty()) emit openRequested(selected.first()->data(Qt::UserRole).toString());
    });
    const auto edit = [this](int row, int) {
        if (const auto *item = table_->item(row, 0)) emit editRequested(item->data(Qt::UserRole).toString());
    };
    connect(table_, &QTableWidget::cellDoubleClicked, this, edit);
    auto *editShortcut = new QShortcut(QKeySequence(Qt::Key_F2), table_);
    editShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(editShortcut, &QShortcut::activated, this, [this, edit] { edit(table_->currentRow(), 0); });
}

void TaskListPanel::setTheme(const Theme &theme) {
    theme_ = theme;
    sync();
}

void TaskListPanel::sync() {
    guard_ = true;
    table_->setRowCount(0);
    int row = 0;
    for (const QString &id : project_->listIds(project_->scope())) {
        const auto *node = project_->node(id);
        const auto info = project_->analysisOf(id);
        const auto icon = node->kind == QLatin1String("milestone") ? SketchIcon::Diamond
                        : info.leaf ? SketchIcon::Task : SketchIcon::Folder;
        table_->insertRow(row);
        table_->setRowHeight(row, 45);
        auto *name = new QTableWidgetItem(sketchIcon(icon, theme_.interactive), node->title);
        name->setFont(appFont(10, QFont::Medium));
        table_->setItem(row, 0, name);
        table_->setItem(row, 1, new QTableWidgetItem(project_->planName(node->planId)));
        auto badges = project_->statusBadges(id);
        const QString fullBadges = badges.join(QStringLiteral(" · "));
        for (auto &badge : badges) {
            if (badge.startsWith(QStringLiteral("等待"))) badge = QStringLiteral("等待");
        }
        auto *status = new QTableWidgetItem(badges.join(QStringLiteral(" · ")));
        if (!badges.isEmpty()) status->setForeground(statusInk(badges.first(), theme_));
        table_->setItem(row, 2, status);
        table_->setItem(row, 3, new QTableWidgetItem(node->owner.isEmpty() ? QStringLiteral("—") : node->owner));
        table_->setItem(row, 4, new QTableWidgetItem(shortDateRangeText(node->startDate, node->endDate)));
        table_->setItem(row, 5, new QTableWidgetItem(shortDateText(node->originalDue)));
        for (int column = 0; column < table_->columnCount(); ++column) {
            auto *item = table_->item(row, column);
            item->setData(Qt::UserRole, id);
            item->setToolTip(item->text());
        }
        status->setToolTip(fullBadges);
        table_->item(row, 4)->setToolTip(dateRangeText(node->startDate, node->endDate));
        table_->item(row, 5)->setToolTip(dateText(node->originalDue));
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

namespace {

constexpr int ganttHeaderHeight = 44;
constexpr int ganttRowHeight = 64;
constexpr int ganttPadding = 30;
constexpr qreal ganttDayWidth = 36;

QString ganttDate(const QDate &date) {
    return date.isValid() ? QLocale().toString(date, QStringLiteral("yyyy-MM-dd")) : QStringLiteral("—");
}

void drawGanttDependency(QPainter &painter, const QPointF &from, const QPointF &to,
                         const QColor &color, bool crossingPlans, bool conflict) {
    constexpr qreal gap = 12;
    QPainterPath path(from);
    if (to.x() - from.x() >= 2 * gap) {
        const qreal bend = (from.x() + to.x()) / 2;
        path.lineTo(bend, from.y());
        path.lineTo(bend, to.y());
    } else {
        const qreal lane = ganttRowHeight / 2 - 5;
        const qreal y = to.y() + (from.y() < to.y() ? -lane : lane);
        path.lineTo(from.x() + gap, from.y());
        path.lineTo(from.x() + gap, y);
        path.lineTo(to.x() - gap, y);
        path.lineTo(to.x() - gap, to.y());
    }
    path.lineTo(to);
    QPen pen(color, conflict ? 2 : 1.5, crossingPlans ? Qt::DashLine : Qt::SolidLine,
             Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    QPolygonF arrow;
    arrow << to << to + QPointF(-8, -4) << to + QPointF(-8, 4);
    painter.drawPolygon(arrow);
}

void drawGanttLegend(QPainter &painter, const QRect &bounds, const Theme &theme) {
    const struct {
        QString name;
        QPen pen;
    } items[] = {
        {QStringLiteral("依赖"), QPen(theme.link, 1.5)},
        {QStringLiteral("跨计划"), QPen(theme.cross, 1.5, Qt::DashLine)},
        {QStringLiteral("日期冲突"), QPen(theme.conflict, 2)},
    };
    const QFontMetrics metrics = painter.fontMetrics();
    int width = 0;
    for (const auto &item : items) width += metrics.horizontalAdvance(item.name) + 38;
    if (width > bounds.width()) return;

    int x = bounds.right() - width;
    for (const auto &item : items) {
        const int textWidth = metrics.horizontalAdvance(item.name);
        painter.setPen(item.pen);
        painter.drawLine(x, bounds.center().y(), x + 16, bounds.center().y());
        painter.setPen(theme.muted);
        painter.drawText(QRect(x + 22, bounds.top(), textWidth, bounds.height()), Qt::AlignVCenter, item.name);
        x += textWidth + 38;
    }
}

}  // namespace

TimelinePanel::TimelinePanel(Project *project, QWidget *parent)
    : QWidget(parent), project_(project), theme_(Theme::light()) {
    setAccessibleName(QStringLiteral("甘特图"));
    setAccessibleDescription(QStringLiteral("方向键选择节点，滚轮滚动，Ctrl+滚轮缩放日期轴。"));
    setFocusPolicy(Qt::StrongFocus);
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
    const auto fitDates = [this] { fitPending_ = true; update(); };
    connect(currentButton_, &QPushButton::clicked, this, [this, fitDates] {
        if (!original_) return;
        original_ = false;
        fitDates();
    });
    connect(originalButton_, &QPushButton::clicked, this, [this, fitDates] {
        if (original_) return;
        original_ = true;
        fitDates();
    });
    connect(filterBox_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, fitDates] {
        filter_ = filterBox_->currentData().toString();
        fitDates();
    });
    connect(fit, &QPushButton::clicked, this, fitDates);
}

void TimelinePanel::setTheme(const Theme &theme) { theme_ = theme; update(); }

void TimelinePanel::sync() {
    QSignalBlocker blocker(filterBox_);
    filterBox_->clear();
    filterBox_->addItem(QStringLiteral("当前范围"), QString());
    for (const auto &plan : project_->plans()) filterBox_->addItem(plan.second, plan.first);
    filterBox_->addItem(QStringLiteral("整个项目"), QStringLiteral("all"));
    const int index = filterBox_->findData(filter_);
    if (index < 0) filter_.clear();
    filterBox_->setCurrentIndex(qMax(0, index));
    const QString scope = filter_.isEmpty() ? project_->scope() : filter_;
    if (displayedScope_ != scope) fitPending_ = true;
    displayedScope_ = scope;
    update();
}

QRect TimelinePanel::plot() const {
    return rect().adjusted(0, 52, 0, 0);
}

void TimelinePanel::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), theme_.surface);
    painter.fillRect(QRect(0, 0, width(), 52), theme_.surface);
    const QRect area = plot();
    const int rail = qMin(216, width() / 2);
    const QRect body = area.adjusted(0, ganttHeaderHeight, 0, 0);
    const QRect chart = body.adjusted(rail, 0, 0, 0);
    rows_.clear();
    if (chart.isEmpty()) return;

    const QString scope = filter_.isEmpty() ? project_->scope() : filter_;
    const QVector<QString> ids = project_->timelineIds(scope);
    QDate minDate;
    QDate maxDate;
    struct Mark {
        const Project::Node *node;
        QDate start;
        QDate end;
        Project::Analysis info;
        QRectF shape;
        QPointF startPoint;
        QPointF endPoint;

        bool milestone() const { return node->kind == QLatin1String("milestone"); }
        bool pending() const { return milestone() && info.status == QLatin1String("pending"); }
    };
    QVector<Mark> marks;
    marks.reserve(ids.size());
    for (const QString &id : ids) {
        const Project::Node *node = project_->node(id);
        const QDate start = original_ ? QDate() : node->startDate;
        const QDate end = original_ ? node->originalDue : node->endDate;
        if (!start.isValid() && !end.isValid()) continue;
        const QDate first = start.isValid() ? start : end;
        const QDate last = end.isValid() ? end : start;
        if (!minDate.isValid() || first < minDate) minDate = first;
        if (!maxDate.isValid() || last > maxDate) maxDate = last;
        marks.push_back({node, start, end, project_->analysisOf(id), {}, {}, {}});
    }

    painter.fillRect(QRect(0, body.top(), rail, body.height()), theme_.sidebar);
    painter.fillRect(QRect(0, area.top(), width(), ganttHeaderHeight), theme_.surface);
    const int dateColumn = (rail - 24) / 2;
    const int startColumn = 12;
    const int endColumn = startColumn + dateColumn;
    painter.setFont(appFont(10.5, QFont::Medium));
    painter.setPen(theme_.text);
    painter.drawText(QRect(12, area.top() + 4, rail - 24, 18), Qt::AlignVCenter, QStringLiteral("任务 / 里程碑"));
    painter.setFont(appFont(10.5));
    painter.setPen(theme_.muted);
    painter.drawText(QRect(startColumn, area.top() + 22, rail - 24, 18), Qt::AlignVCenter,
                     original_ ? QStringLiteral("原定截止日") : QStringLiteral("起始日期"));
    if (!original_) {
        painter.drawText(QRect(endColumn, area.top() + 22, dateColumn, 18), Qt::AlignVCenter, QStringLiteral("终止日期"));
    }
    painter.setPen(theme_.hairline);
    painter.drawLine(rail, area.top(), rail, height());
    painter.drawLine(0, body.top(), width(), body.top());
    if (marks.isEmpty()) {
        painter.setPen(theme_.muted);
        painter.drawText(chart, Qt::AlignCenter, QStringLiteral("当前范围暂无日期"));
        return;
    }

    const qint64 span = minDate.daysTo(maxDate);
    if (fitPending_) {
        zoom_ = qMin<qreal>(1, qMax(1, chart.width() - 2 * ganttPadding) / (ganttDayWidth * qMax<qint64>(1, span)));
        origin_ = {};
        fitPending_ = false;
    }
    const qreal dayWidth = ganttDayWidth * zoom_;
    origin_.setX(qBound(0, origin_.x(), qMax(0, qCeil(span * dayWidth + 2 * ganttPadding - chart.width()))));
    origin_.setY(qBound(0, origin_.y(), qMax(0, int(marks.size()) * ganttRowHeight - body.height())));
    const qreal axisLeft = chart.left() + ganttPadding - origin_.x();
    const auto xFor = [&](const QDate &date) { return axisLeft + minDate.daysTo(date) * dayWidth; };

    painter.save();
    painter.setClipRect(body);
    QHash<QString, qsizetype> byId;
    for (qsizetype index = 0; index < marks.size(); ++index) {
        auto &mark = marks[index];
        const qreal top = body.top() + index * ganttRowHeight - origin_.y();
        const qreal center = top + ganttRowHeight / 2.0;
        const qreal start = xFor(mark.start.isValid() ? mark.start : mark.end);
        const qreal end = xFor(mark.end.isValid() ? mark.end : mark.start);
        mark.startPoint = QPointF(start, center);
        mark.endPoint = QPointF(end, center);
        mark.shape = QRectF(start, center - 7, end - start, 14);
        if (start == end) mark.shape.adjust(-7, 0, 7, 0);
        else if (mark.milestone()) mark.shape.adjust(0, 0, 7, 0);
        const QRectF label(0, top, rail, ganttRowHeight);
        rows_.append({mark.node->id, label.intersected(body), mark.shape.adjusted(-6, -7, 6, 7).intersected(chart)});
        byId.insert(mark.node->id, index);
        if (!label.intersects(body)) continue;

        if (mark.node->id == project_->selectedId()) {
            painter.fillRect(QRectF(0, top, width(), ganttRowHeight), theme_.soft);
            painter.fillRect(QRectF(0, top, 3, ganttRowHeight), theme_.interactive);
        }
        painter.setPen(theme_.hairline);
        painter.drawLine(QPointF(0, label.bottom()), QPointF(width(), label.bottom()));
        painter.setPen(theme_.text);
        painter.setFont(appFont(12, QFont::Medium));
        painter.drawText(QRectF(12, top + 4, rail - 24, 20), Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(mark.node->title, Qt::ElideRight, rail - 24));
        QStringList metadata;
        const QString owner = scope == QLatin1String("all") || mark.node->planId != scope
            ? project_->planName(mark.node->planId) : mark.node->owner;
        if (!owner.isEmpty()) metadata << owner;
        if (mark.pending()) metadata << QStringLiteral("待确认");
        if (mark.info.overdue) metadata << QStringLiteral("已逾期");
        if (mark.info.conflict) metadata << QStringLiteral("日期冲突");
        painter.setFont(appFont(10.5));
        painter.setPen(theme_.muted);
        painter.drawText(QRectF(12, top + 24, rail - 24, 17), Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(metadata.join(QStringLiteral(" · ")), Qt::ElideRight, rail - 24));
        painter.setPen(theme_.text);
        painter.drawText(QRectF(startColumn, top + 42, dateColumn, 17), Qt::AlignVCenter,
                         ganttDate(original_ ? mark.end : mark.start));
        if (!original_) {
            painter.drawText(QRectF(endColumn, top + 42, dateColumn, 17), Qt::AlignVCenter, ganttDate(mark.end));
        }
    }
    painter.restore();

    painter.save();
    painter.setClipRect(area.adjusted(rail, 0, 0, 0));
    const bool showYear = minDate.year() != maxDate.year() || minDate.year() != project_->today().year();
    const QString dateFormat = showYear ? QStringLiteral("yyyy/M/d") : QStringLiteral("M/d");
    const int tickWidth = painter.fontMetrics().horizontalAdvance(QLocale().toString(maxDate, dateFormat)) + 12;
    const qint64 labelStep = qMax<qint64>(1, qCeil(tickWidth / dayWidth));
    const qint64 gridStep = dayWidth >= 10 ? 1 : labelStep;
    const qint64 from = qMax<qint64>(-gridStep, qFloor((chart.left() - axisLeft) / dayWidth));
    const qint64 to = qMin<qint64>(span + labelStep, qCeil((chart.right() - axisLeft) / dayWidth));
    drawGanttLegend(painter, QRect(chart.left() + 12, area.top() + 2, chart.width() - 24, 18), theme_);
    int lastLabelRight = chart.left();
    for (qint64 day = qFloor(qreal(from) / gridStep) * gridStep; day <= to; day += gridStep) {
        const QDate date = minDate.addDays(day);
        const qreal x = xFor(date);
        if (x < chart.left() || x > chart.right()) continue;
        painter.setPen(theme_.hairline);
        painter.drawLine(QPointF(x, body.top()), QPointF(x, height()));
        if (day % labelStep != 0) continue;
        const QString label = QLocale().toString(date, dateFormat);
        const int labelWidth = painter.fontMetrics().horizontalAdvance(label);
        if (labelWidth + 8 >= chart.width()) continue;
        const int left = qBound(chart.left() + 4, qRound(x - labelWidth / 2.0), chart.right() - labelWidth - 4);
        if (left < lastLabelRight) continue;
        const bool today = date == project_->today();
        if (today) painter.fillRect(QRectF(left - 3, area.top() + 22, labelWidth + 6, 18), theme_.soft);
        painter.setPen(today ? theme_.interactive : theme_.muted);
        painter.drawText(QRectF(left, area.top() + 22, labelWidth, 18), Qt::AlignVCenter, label);
        lastLabelRight = left + labelWidth + 8;
    }
    painter.restore();

    painter.setClipRect(chart);
    const qreal todayX = xFor(project_->today());
    if (todayX >= chart.left() && todayX <= chart.right()) {
        painter.setPen(QPen(theme_.danger, 1.4, Qt::DashLine));
        painter.drawLine(QPointF(todayX, body.top()), QPointF(todayX, height()));
    }
    for (const Mark &mark : marks) {
        const QPointF source(mark.shape.right(), mark.endPoint.y());
        for (const QString &next : project_->successors(mark.node->id)) {
            const auto it = byId.constFind(next);
            if (it == byId.cend()) continue;
            const auto &target = marks.at(it.value());
            const bool cross = mark.node->planId != target.node->planId;
            const bool conflict = project_->edgeConflict(mark.node->id, next);
            const QColor color = conflict ? theme_.conflict : cross ? theme_.cross : theme_.link;
            drawGanttDependency(painter, source, QPointF(target.shape.left(), target.startPoint.y()), color, cross, conflict);
        }
    }
    for (const Mark &mark : marks) {
        if (!mark.shape.adjusted(-24, -24, 24, 8).intersects(chart)) continue;
        const QColor color = mark.info.conflict ? theme_.conflict : mark.info.overdue ? theme_.danger
                            : mark.pending() ? theme_.warning : mark.info.status == QLatin1String("done")
                            ? theme_.success : theme_.focus;
        painter.setPen(QPen(color, 2));
        painter.setBrush(color);
        const bool singleDate = !mark.start.isValid() || !mark.end.isValid();
        if (mark.milestone()) {
            if (mark.startPoint != mark.endPoint) {
                painter.drawLine(mark.startPoint, mark.endPoint);
                painter.drawLine(mark.startPoint - QPointF(0, 5), mark.startPoint + QPointF(0, 5));
            }
            if (mark.pending()) painter.setBrush(theme_.warningSoft);
            const QPointF center = mark.endPoint;
            QPolygonF diamond;
            diamond << center + QPointF(0, -7) << center + QPointF(7, 0)
                    << center + QPointF(0, 7) << center + QPointF(-7, 0);
            painter.drawPolygon(diamond);
        } else if (singleDate) {
            if (mark.start.isValid()) painter.setBrush(theme_.surface);
            painter.drawEllipse(mark.endPoint, 6, 6);
        } else {
            const QRectF visible = mark.shape.intersected(QRectF(chart).adjusted(-8, 0, 8, 0));
            painter.setPen(QPen(color, 1));
            painter.setBrush(mark.info.overdue ? theme_.dangerSoft : mark.info.status == QLatin1String("done")
                              ? theme_.successSoft : theme_.soft);
            painter.drawRoundedRect(visible, 3, 3);
            painter.setPen(QPen(color, .7, Qt::DashLine));
            painter.drawLine(QPointF(visible.left() + 3, visible.center().y()),
                             QPointF(visible.right() - 3, visible.center().y()));
        }
        if (!original_ && singleDate && (!mark.milestone() || mark.start.isValid())) {
            painter.setFont(appFont(10.5));
            painter.setPen(theme_.muted);
            painter.drawText(QRectF(mark.endPoint.x() - 25, mark.endPoint.y() - 27, 50, 17), Qt::AlignCenter,
                             mark.start.isValid() ? QStringLiteral("起始") : QStringLiteral("终止"));
        }
    }
}

void TimelinePanel::mousePressEvent(QMouseEvent *event) {
    const QPoint point = eventPos(event);
    for (const auto &row : rows_) {
        if (row.labelArea.contains(point) || row.markerArea.contains(point)) {
            emit openRequested(row.id);
            return;
        }
    }
}

void TimelinePanel::keyPressEvent(QKeyEvent *event) {
    if (rows_.isEmpty() || (event->key() != Qt::Key_Up && event->key() != Qt::Key_Down &&
        event->key() != Qt::Key_Home && event->key() != Qt::Key_End)) {
        QWidget::keyPressEvent(event);
        return;
    }
    const auto selected = std::find_if(rows_.cbegin(), rows_.cend(), [this](const Row &row) {
        return row.id == project_->selectedId();
    });
    const int last = int(rows_.size()) - 1;
    int index = 0;
    if (event->key() == Qt::Key_End) index = last;
    else if (event->key() != Qt::Key_Home && selected != rows_.cend())
        index = qBound(0, int(selected - rows_.cbegin()) + (event->key() == Qt::Key_Down ? 1 : -1), last);
    const int bodyHeight = qMax(ganttRowHeight, plot().height() - ganttHeaderHeight);
    origin_.setY(qBound(qMax(0, (index + 1) * ganttRowHeight - bodyHeight),
                      origin_.y(), index * ganttRowHeight));
    emit openRequested(rows_.at(index).id);
    update();
    event->accept();
}

void TimelinePanel::wheelEvent(QWheelEvent *event) {
    if (event->modifiers() & Qt::ControlModifier) {
        zoom_ = qBound(qMin<qreal>(0.4, zoom_), zoom_ * (event->angleDelta().y() > 0 ? 1.1 : 0.9), 2.5);
    } else if (event->angleDelta().x() != 0 || event->modifiers() & Qt::ShiftModifier) {
        origin_.rx() -= event->angleDelta().x() != 0 ? event->angleDelta().x() : event->angleDelta().y();
    } else {
        origin_.ry() -= event->angleDelta().y();
    }
    origin_.setX(qMax(0, origin_.x()));
    origin_.setY(qMax(0, origin_.y()));
    update();
}
