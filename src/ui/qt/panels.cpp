#include "panels.hpp"
#include "historytext.hpp"

#include "compat.hpp"
#include "dialogs.hpp"

#include <QBitArray>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLocale>
#include <QScrollBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QProgressBar>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QShortcut>
#include <QHelpEvent>
#include <QToolTip>
#include <QStyledItemDelegate>
#include <QStyleOptionButton>
#include <QTableWidget>
#include <QTabBar>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>
#include <algorithm>

namespace {

QLabel *textLabel(const QString &text, qreal size, int weight, const QString &role = {}) {
    auto *label = new QLabel(text);
    setUiFont(label, size, weight);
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

FollowPanel::FollowPanel(WorkbenchPresenter *project, QWidget *parent) : QWidget(parent), project_(project), theme_(Theme::light()) {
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
            button->setChecked(button->property("followId").toString() == project_->inspectedId());
    }
}

void FollowPanel::sync() {
    const int previous = scroll_->verticalScrollBar()->value();
    while (QLayoutItem *item = layout_->takeAt(0)) {
        if (auto *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    const auto rows = displayFollowUps(project_->followUps(project_->scope()));
    if (rows.isEmpty())
        layout_->addWidget(textLabel(QStringLiteral("当前范围没有近期跟进事项"), 10, QFont::Normal, QStringLiteral("muted")));
    using Group = roadmap::FollowUpGroup;
    const std::pair<Group, QString> groups[] = {{Group::Overdue, QStringLiteral("已逾期")},
                                                {Group::Today, QStringLiteral("今日")},
                                                {Group::Upcoming, QStringLiteral("即将到期")}};
    for (const auto &section : groups) {
        const auto group = section.first;
        const auto count = std::count_if(rows.cbegin(), rows.cend(), [&](const FollowRow &row) { return row.group == group; });
        if (!count) continue;
        const bool overdue = group == Group::Overdue;
        auto *heading = textLabel(QStringLiteral("%1 · %2").arg(section.second).arg(count), 9.5, QFont::Medium,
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
            meta << row.reasons;
            contents->addWidget(textLabel(meta.join(QStringLiteral(" · ")), 8.5, QFont::Normal, QStringLiteral("muted")), 1, 1, 1, 2);
            contents->setColumnStretch(1, 1);
            summary->setAccessibleName(QStringLiteral("%1，%2，%3").arg(node->title, dateText(row.date), meta.join(QStringLiteral("，"))));
            summary->setToolTip(project_->path(row.id) + "\n" + meta.join(" · "));
            summary->setMinimumHeight(contents->sizeHint().height() + 4);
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
                    if (project_->inspectedId() == id) emit recordRequested(id);
                });
            }
            layout_->addWidget(line);
        }
    }
    layout_->addStretch();
    updateSelection();
    scroll_->verticalScrollBar()->setValue(previous);
}

class TaskForm : public QWidget {
public:
    explicit TaskForm(QWidget *parent) : QWidget(parent) {
        auto *layout = new QFormLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setRowWrapPolicy(QFormLayout::WrapLongRows);
        layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        layout->setSpacing(7);
        const auto field = [layout](const QString &text, QWidget *input) {
            auto *label = textLabel(text, 10, QFont::Normal, QStringLiteral("muted"));
            label->setWordWrap(false);
            label->setBuddy(input);
            input->setAccessibleName(text);
            layout->addRow(label, input);
        };
        const auto dateField = [&](const QString &text) {
            auto *input = new DateField(text, {}, this);
            field(text, input);
            return input;
        };
        title = new QLineEdit(this);
        field(QStringLiteral("名称"), title);
        milestone = new QCheckBox(QStringLiteral("标记为里程碑"), this);
        layout->addRow(QString(), milestone);
        status = new QComboBox(this);
        status->addItem(QStringLiteral("未开始"), QStringLiteral("todo"));
        status->addItem(QStringLiteral("进行中"), QStringLiteral("doing"));
        status->addItem(QStringLiteral("已完成"), QStringLiteral("done"));
        field(QStringLiteral("状态"), status);
        owner = new QLineEdit(this);
        field(QStringLiteral("跟进人"), owner);
        start = dateField(QStringLiteral("起始日期"));
        end = dateField(QStringLiteral("终止日期"));
        original = dateField(QStringLiteral("原定截止日"));
        followUp = dateField(QStringLiteral("下次跟进日"));
        notes = new QPlainTextEdit(this);
        notes->setFixedHeight(94);
        notes->setTabChangesFocus(true);
        field(QStringLiteral("备注"), notes);
    }

    WorkbenchPresenter::Edit values() const {
        WorkbenchPresenter::Edit edit;
        edit.title = title->text().trimmed();
        edit.owner = owner->text().trimmed();
        edit.milestone = milestone->isChecked();
        edit.status = status->currentData().toString();
        edit.startDate = start->date();
        edit.endDate = end->date();
        edit.originalDue = original->date();
        edit.followUp = followUp->date();
        edit.notes = notes->toPlainText();
        return edit;
    }

    bool modified() const {
        const auto edit = values();
        return edit.title != saved.title || edit.owner != saved.owner || edit.milestone != saved.milestone ||
               edit.status != saved.status || edit.startDate != saved.startDate || edit.endDate != saved.endDate ||
               edit.originalDue != saved.originalDue || edit.followUp != saved.followUp || edit.notes != saved.notes;
    }

    void load(const WorkbenchPresenter::Node &node, const WorkbenchPresenter::Analysis &info, bool reset) {
        // Refresh unchanged fields only. For example a follow-up can change its date while the name is being edited.
        const auto edit = values();
        if (reset || edit.title == saved.title) title->setText(node.title);
        if (reset || edit.owner == saved.owner) owner->setText(node.owner);
        if (reset || edit.milestone == saved.milestone) milestone->setChecked(node.milestone);
        if (reset || edit.status == saved.status || !info.leaf) status->setCurrentIndex(status->findData(info.status));
        status->setEnabled(info.leaf);
        status->setToolTip(info.leaf ? QString() : QStringLiteral("父任务的状态由子任务自动汇总"));
        if (reset || edit.startDate == saved.startDate) start->setDate(node.startDate);
        if (reset || edit.endDate == saved.endDate) end->setDate(node.endDate);
        if (reset || edit.originalDue == saved.originalDue) original->setDate(node.originalDue);
        if (reset || edit.followUp == saved.followUp) followUp->setDate(node.followUp);
        if (reset || edit.notes == saved.notes) notes->setPlainText(node.notes);
        saved.title = node.title.trimmed();
        saved.owner = node.owner.trimmed();
        saved.milestone = node.milestone;
        saved.status = info.status;
        saved.startDate = node.startDate;
        saved.endDate = node.endDate;
        saved.originalDue = node.originalDue;
        saved.followUp = node.followUp;
        saved.notes = node.notes;
    }

    QLineEdit *title;
    DateField *start;
private:
    WorkbenchPresenter::Edit saved;
    QLineEdit *owner;
    QCheckBox *milestone;
    QComboBox *status;
    DateField *end;
    DateField *original;
    DateField *followUp;
    QPlainTextEdit *notes;
};

class ParentTaskLink final : public QPushButton {
public:
    explicit ParentTaskLink(QWidget *parent) : QPushButton(parent) {
        setProperty("role", QStringLiteral("link"));
        setCursor(Qt::PointingHandCursor);
        setUiFont(this, 10.5, QFont::Medium);
        setMinimumHeight(24);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }

    void setTitle(const QString &title) {
        title_ = title;
        setAccessibleName(QStringLiteral("父任务，%1").arg(title));
        refreshText();
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QPushButton::resizeEvent(event);
        refreshText();
    }

private:
    void refreshText() {
        QStyleOptionButton option;
        initStyleOption(&option);
        const int available = style()->subElementRect(QStyle::SE_PushButtonContents, &option, this).width();
        setText(fontMetrics().elidedText(title_, Qt::ElideRight, available).replace('&', "&&"));
    }

    QString title_;
};

DetailPanel::DetailPanel(WorkbenchPresenter *project, QWidget *parent) : QWidget(parent), project_(project), theme_(Theme::light()) {
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(14, 4, 14, 8);
    outer->setSpacing(4);
    kind_ = textLabel({}, 9.5, QFont::Medium, QStringLiteral("accent"));
    title_ = textLabel({}, 17, QFont::Bold);
    setUiFont(title_, 17, -1, Face::Heading);
    title_->setMaximumHeight(title_->fontMetrics().lineSpacing() * 2);
    plan_ = textLabel({}, 10, QFont::Normal, QStringLiteral("muted"));
    plan_->setWordWrap(false);
    plan_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    parentRow_ = new QWidget(this);
    auto *parentLayout = new QHBoxLayout(parentRow_);
    parentLayout->setContentsMargins(0, 0, 0, 0);
    parentLayout->setSpacing(4);
    auto *caption = textLabel(QStringLiteral("父任务"), 10, QFont::Normal, QStringLiteral("muted"));
    caption->setWordWrap(false);
    parentLayout->addWidget(caption);
    parentLink_ = new ParentTaskLink(parentRow_);
    parentLayout->addWidget(parentLink_, 1);
    connect(parentLink_, &QPushButton::clicked, this, &DetailPanel::parentRequested);
    badges_ = new QLabel(this);
    badges_->setTextFormat(Qt::RichText);
    badges_->setWordWrap(true);
    setUiFont(badges_, 9.5);
    badges_->setContentsMargins(0, 2, 0, 3);
    outer->addWidget(kind_);
    outer->addWidget(title_);
    outer->addWidget(plan_);
    outer->addWidget(parentRow_);
    outer->addWidget(badges_);
    tabs_ = new QTabBar(this);
    tabs_->setObjectName(QStringLiteral("detailTabs"));
    tabs_->setAccessibleName(QStringLiteral("任务详情"));
    tabs_->setExpanding(false);
    tabs_->addTab(QStringLiteral("属性"));
    tabs_->addTab(QStringLiteral("依赖与子任务"));
    tabs_->addTab(QStringLiteral("历史"));
    outer->addWidget(tabs_);
    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(QStringLiteral("inspectorScroll"));
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    auto *body = new QVBoxLayout(content);
    body->setContentsMargins(0, 6, 3, 7);
    body->setSpacing(7);
    form_ = new TaskForm(content);
    body->addWidget(form_);
    page_ = new QVBoxLayout;
    body->addLayout(page_);

    actions_ = new QWidget(content);
    auto *actions = new QGridLayout(actions_);
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(4);
    const auto action = [&](int row, int column, const QString &label, auto request, int span = 1) {
        auto *button = makeButton(label, QStringLiteral("quiet"), actions_);
        actions->addWidget(button, row, column, 1, span);
        connect(button, &QPushButton::clicked, this, [this, request] {
            const auto id = lastNode_;
            emit (this->*request)(id);
        });
        return button;
    };
    action(0, 0, QStringLiteral("在清单中定位"), &DetailPanel::locateInListRequested);
    action(0, 1, QStringLiteral("在图中定位"), &DetailPanel::locateRequested);
    action(1, 0, QStringLiteral("进入子任务"), &DetailPanel::enterRequested, 2);
    create_ = action(2, 0, QStringLiteral("新建子任务"), &DetailPanel::subtaskRequested);
    record_ = action(2, 1, QStringLiteral("记录跟进"), &DetailPanel::followRequested);
    body->addWidget(actions_);
    body->addStretch();
    scroll_->setWidget(content);
    outer->addWidget(scroll_, 1);

    error_ = textLabel({}, 10, QFont::Medium, QStringLiteral("danger"));
    error_->setObjectName(QStringLiteral("formError"));
    error_->hide();
    outer->addWidget(error_);
    buttons_ = new QWidget(this);
    auto *buttons = new QHBoxLayout(buttons_);
    buttons->setContentsMargins(0, 0, 0, 0);
    auto *cancel = makeButton(QStringLiteral("取消"), QStringLiteral("quiet"), buttons_);
    auto *save = makeButton(QStringLiteral("保存修改"), QStringLiteral("primary"), buttons_);
    save->setObjectName("submitDraft");
    buttons->addWidget(cancel);
    buttons->addWidget(save, 1);
    outer->addWidget(buttons_);
    connect(cancel, &QPushButton::clicked, this, &DetailPanel::discard);
    connect(save, &QPushButton::clicked, this, &DetailPanel::submit);
    connect(tabs_, &QTabBar::currentChanged, this, [this] { sync(true); });
}

void DetailPanel::setTheme(const Theme &theme) { theme_ = theme; sync(false); }

void DetailPanel::setReadOnly(bool readOnly) {
    if (readOnly_ == readOnly) return;
    readOnly_ = readOnly;
    sync(false);
}

bool DetailPanel::hasDraft() const {
    return !lastNode_.isEmpty() && form_->modified();
}

void DetailPanel::discard() {
    error_->hide();
    if (const auto *node = project_->node(lastNode_))
        form_->load(*node, project_->analysisOf(lastNode_), true);
}

void DetailPanel::focusName() {
    tabs_->setCurrentIndex(0);
    form_->title->setFocus(Qt::ShortcutFocusReason);
    form_->title->selectAll();
    scroll_->ensureWidgetVisible(form_->title);
}

bool DetailPanel::submit() {
    error_->hide();
    if (!hasDraft()) return true;
    auto edit = form_->values();
    const auto info = project_->analysisOf(lastNode_);
    if (!info.leaf || edit.status == info.status) edit.status.clear();
    QString message, invalidField;
    const auto confirm = [this](const std::vector<roadmap::Source> &blockers) { return riskDialog(this, project_, lastNode_, blockers); };
    if (!project_->editNode(lastNode_, edit, &message, confirm, &invalidField)) {
        if (message.isEmpty()) return false;
        tabs_->setCurrentIndex(0);
        error_->setText(message);
        error_->show();
        QWidget *field = invalidField == QLatin1String("title") ? static_cast<QWidget *>(form_->title) : form_->start;
        field->setFocus();
        scroll_->ensureWidgetVisible(field);
        return false;
    }
    discard();
    return true;
}

void DetailPanel::sync(bool resetScroll) {
    const auto *node = project_->node(project_->inspectedId());
    const bool switched = lastNode_ != project_->inspectedId();
    if (switched) {
        lastNode_ = project_->inspectedId();
        error_->hide();
        QSignalBlocker blocker(tabs_);
        tabs_->setCurrentIndex(0);
    }
    while (auto *item = page_->takeAt(0)) {
        item->widget()->hide();
        item->widget()->deleteLater();
        delete item;
    }
    for (QWidget *widget : QList<QWidget *>{title_, plan_, badges_, tabs_, actions_}) widget->setVisible(node);
    const auto *parent = node ? project_->node(node->parentId) : nullptr;
    parentRow_->setVisible(parent);
    form_->setVisible(node && tabs_->currentIndex() == 0);
    form_->setEnabled(!readOnly_);
    buttons_->setVisible(node && !readOnly_);
    create_->setVisible(!readOnly_);
    const auto reason = project_->creationError(lastNode_);
    create_->setEnabled(reason.isEmpty());
    create_->setToolTip(reason);
    record_->setVisible(!readOnly_);
    if (resetScroll || switched) scroll_->verticalScrollBar()->setValue(0);
    if (!node) {
        kind_->hide();
        page_->addWidget(textLabel(QStringLiteral("选择任务查看属性与依赖。"), 10.5, QFont::Normal, QStringLiteral("muted")));
        return;
    }
    const QString id = node->id;
    const WorkbenchPresenter::Analysis info = project_->analysisOf(id);
    form_->load(*node, info, switched);
    QStringList labels;
    if (node->milestone) labels << QStringLiteral("◇ 里程碑");
    if (!info.leaf) labels << QStringLiteral("%1 个直接子任务 · 叶子进度 %2")
                                  .arg(info.children.size()).arg(ratioText(info.done, info.total));
    kind_->setText(labels.join(QStringLiteral(" · ")));
    kind_->setVisible(!labels.isEmpty());
    title_->setText(node->title);
    const auto path = project_->path(id);
    title_->setToolTip(path);
    plan_->setText(QStringLiteral("所属计划　%1").arg(project_->planName(node->planId)));
    plan_->setToolTip(path);
    if (parent) {
        parentLink_->setTitle(parent->title);
        parentLink_->setToolTip(path);
    }
    const auto statuses = project_->statusBadges(id);
    QStringList rich;
    QStringList statusLabels;
    for (const auto &badge : project_->statusBadges(id, true)) {
        const QString display = badge;
        statusLabels << display;
        const QColor ink = statusInk(statusLabels.size() == 1 ? project_->tone(id) : StatusTone::Danger, theme_);
        const QColor fill = ink == theme_.danger ? theme_.dangerSoft : ink == theme_.warning ? theme_.warningSoft
                            : ink == theme_.success ? theme_.successSoft : ink == theme_.interactive ? theme_.soft : theme_.surface;
        rich << QStringLiteral("<span style='color:%1; background-color:%2'>&nbsp;◦ %3&nbsp;</span>")
                    .arg(ink.name(), fill.name(), display.toHtmlEscaped());
    }
    badges_->setText(rich.join(QStringLiteral(" ")));
    badges_->setAccessibleName(statusLabels.join(QStringLiteral("，")));
    badges_->setToolTip(statuses.join(QStringLiteral(" · ")));
    if (tabs_->currentIndex() == 1) showRelations(page_, info);
    if (tabs_->currentIndex() == 2) showHistory(page_, *node);
}

void DetailPanel::showHistory(QVBoxLayout *layout, const WorkbenchPresenter::Node &node) {
    auto records = project_->history(node.id);
    std::stable_sort(records.begin(), records.end(), [](const auto &a, const auto &b) { return a.at > b.at; });
    if (records.empty()) layout->addWidget(textLabel(QStringLiteral("暂无历史记录。"), 10, QFont::Normal, QStringLiteral("muted")));
    for (const auto &record : records) {
        layout->addWidget(textLabel(historyText(record), 10.5, QFont::Normal));
        const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(record.at.time_since_epoch()).count();
        layout->addWidget(textLabel(QLocale().toString(QDateTime::fromMSecsSinceEpoch(millis), QLocale::ShortFormat), 9, QFont::Normal, QStringLiteral("muted")));
    }
}

void DetailPanel::showRelations(QVBoxLayout *layout, const WorkbenchPresenter::Analysis &info) {
    const auto id = lastNode_;
    if (!readOnly_) {
        auto *add = makeButton(QStringLiteral("添加前置"), QStringLiteral("secondary"), this);
        connect(add, &QPushButton::clicked, this, [this, id] { emit addDependencyRequested(id); });
        layout->addWidget(add);
    }

    const auto section = [layout](const QString &heading, int count) {
        layout->addWidget(textLabel(QStringLiteral("%1 · %2").arg(heading).arg(count), 11, QFont::Medium));
    };
    const auto row = [&](const QString &otherId, const QString &from = {}, const QString &to = {}) {
        const auto *other = project_->node(otherId);
        if (!other || other->archived) return;
        const auto path = project_->path(otherId);
        const auto state = project_->analysisOf(otherId);
        const bool inherited = !to.isEmpty() && to != id && from != id;
        auto *group = new QWidget;
        auto *fields = new QVBoxLayout(group);
        fields->setContentsMargins(5, 0, 0, 4);
        fields->setSpacing(2);
        fields->addWidget(textLabel(path, 10.5, QFont::Medium));
        QStringList summary{project_->statusLabel(otherId), other->owner.isEmpty() ? QStringLiteral("未分配") : other->owner};
        if (!state.leaf) summary << ratioText(state.done, state.total);
        if (info.blockers.contains(otherId)) summary << QStringLiteral("阻塞者");
        fields->addWidget(textLabel(summary.join(QStringLiteral(" · ")), 10, QFont::Normal,
                                    info.blockers.contains(otherId) ? QStringLiteral("danger") : QStringLiteral("muted")));
        if (inherited) {
            fields->addWidget(textLabel(QStringLiteral("继承自 · %1").arg(project_->path(to)),
                                        9.5, QFont::Normal, QStringLiteral("muted")));
        }
        auto *buttons = new QHBoxLayout;
        const auto locate = [&](const QString &label, const QString &target) {
            auto *button = makeButton(label, QStringLiteral("link"), group);
            button->setMinimumHeight(25);
            button->setAccessibleName(label + QStringLiteral("，") + project_->path(target));
            connect(button, &QPushButton::clicked, this, [this, target] { emit selectRequested(target); });
            buttons->addWidget(button);
        };
        locate(QStringLiteral("定位"), otherId);
        if (inherited) locate(QStringLiteral("定位来源"), to);
        buttons->addStretch();
        if (!from.isEmpty() && !readOnly_) {
            auto *remove = makeButton(QStringLiteral("解除依赖"), QStringLiteral("quiet"), group);
            remove->setMinimumHeight(25);
            remove->setAccessibleName(QStringLiteral("解除依赖，%1 → %2").arg(project_->path(from), project_->path(to)));
            remove->setToolTip(remove->accessibleName());
            connect(remove, &QPushButton::clicked, this, [this, from, to] { emit removeDependencyRequested(from, to); });
            buttons->addWidget(remove);
        }
        fields->addLayout(buttons);
        layout->addWidget(group);
    };
    const auto own = project_->predecessors(id);
    section(QStringLiteral("自身前置"), own.size());
    for (const auto &from : own) row(from, from, id);
    const auto inherited = project_->inheritedPredecessors(id);
    section(QStringLiteral("继承的前置"), inherited.size());
    for (const auto &source : inherited) row(source.first, source.first, source.second);
    const auto next = project_->successors(id);
    section(QStringLiteral("后续"), next.size());
    for (const auto &to : next) row(to, id, to);
    section(QStringLiteral("直接子任务"), info.children.size());
    for (const auto &child : info.children) row(child);
    if (!info.riskSources.isEmpty()) {
        section(QStringLiteral("风险来源"), info.riskSources.size());
        for (const auto &source : info.riskSources) row(source);
    }
}

MetricsPanel::MetricsPanel(WorkbenchPresenter *project, QWidget *parent) : QWidget(parent), project_(project), theme_(Theme::light()) {
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 12, 16, 16);
    range_ = new QComboBox(this);
    outer->addWidget(range_);
    body_ = new QVBoxLayout;
    outer->addLayout(body_);
    outer->addStretch();
    connect(range_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        scope_ = range_->currentData().toString();
        sync();
    });
}

void MetricsPanel::setTheme(const Theme &theme) { theme_ = theme; sync(); }

void MetricsPanel::followScope(const QString &scope, bool resetPin) {
    if (resetPin || scope_ != QLatin1String("all")) scope_ = scope;
    sync();
}

void MetricsPanel::sync() {
    if (scope_.isEmpty()) scope_ = project_->scope();
    QSignalBlocker blocker(range_);
    range_->clear();
    range_->addItem(QStringLiteral("整个项目"), QStringLiteral("all"));
    if (project_->hasScope(project_->scope())) range_->addItem(project_->scopeTitle(), project_->scope());
    const int index = range_->findData(scope_);
    range_->setCurrentIndex(index < 0 ? 0 : index);
    if (index < 0) scope_ = QStringLiteral("all");

    while (QLayoutItem *item = body_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const WorkbenchPresenter::Metrics metrics = project_->metrics(scope_);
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
    card(QStringLiteral("任务完成比例"), ratioText(metrics.completeDone, metrics.completeTotal),
         QStringLiteral("已完成 %1 项 · 叶子任务 %2 项").arg(metrics.completeDone).arg(metrics.completeTotal));
    card(QStringLiteral("延期率"), ratioText(metrics.lateDone, metrics.lateTotal),
         QStringLiteral("%1 至 %2 · 终止日期").arg(dateText(metrics.periodStart), dateText(metrics.periodEnd)));
    card(QStringLiteral("本周投入"), QStringLiteral("%1 天").arg(QString::number(metrics.effort, 'f', metrics.effort == 0 ? 0 : 1)),
         QStringLiteral("%1 起 · 按实际发生日 · 周一起").arg(dateText(metrics.weekStart)));
}

class TaskFilter : public QWidget {
public:
    TaskFilter(WorkbenchPresenter *project, const QString &label, QWidget *parent, std::function<void()> refresh)
        : QWidget(parent), project_(project) {
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(12);
        scope_ = new QComboBox(this);
        scope_->setAccessibleName(label);
        scope_->addItem(QStringLiteral("整个计划"));
        milestones_ = new QCheckBox(QStringLiteral("仅里程碑"), this);
        row->addWidget(scope_);
        row->addWidget(milestones_);
        connect(scope_, qOverload<int>(&QComboBox::currentIndexChanged), this, refresh);
        connect(milestones_, &QCheckBox::toggled, this, [this, refresh](bool checked) {
            if (checked) ++filterSession_;
            refresh();
        });
    }

    void reset() {
        QSignalBlocker scopeBlocker(scope_);
        QSignalBlocker markerBlocker(milestones_);
        scope_->setCurrentIndex(0);
        milestones_->setChecked(false);
    }

    void sync() {
        if (canvas_ == project_->canvas()) {
            scope_->setToolTip(project_->path(canvas_));
            return;
        }
        canvas_ = project_->canvas();
        reset();
        if (scope_->count() > 1) scope_->removeItem(1);
        if (project_->node(canvas_)) scope_->addItem(QStringLiteral("当前分支"));
        scope_->setToolTip(project_->path(canvas_));
    }

    QString scope() const {
        return scope_->currentIndex() == 1 ? canvas_ : project_->scope();
    }

    bool milestonesOnly() const { return milestones_->isChecked(); }
    quint64 filterSession() const { return milestonesOnly() ? filterSession_ : 0; }

    void includeTarget(bool inScope, bool matchesMilestones) {
        // The caller refreshes once after expanding the path in the resulting view.
        QSignalBlocker scopeBlocker(scope_);
        QSignalBlocker markerBlocker(milestones_);
        if (!inScope) scope_->setCurrentIndex(0);
        if (!matchesMilestones) milestones_->setChecked(false);
    }

    bool accepts(const WorkbenchPresenter::Node &node) const {
        return !milestonesOnly() || node.milestone;
    }

private:
    WorkbenchPresenter *project_;
    QComboBox *scope_;
    QCheckBox *milestones_;
    quint64 filterSession_ = 0;
    QString canvas_;
};

namespace {

constexpr int taskIndent = 20;
constexpr int branchLinesRole = Qt::UserRole + 1;
constexpr int collapsedRole = Qt::UserRole + 2;  // Only set for expandable rows.

QRect taskArrowRect(const QRect &cell, int depth) {
    return {cell.left() + 4 + depth * taskIndent, cell.center().y() - 10, 20, 20};
}

void drawTaskBranch(QPainter &painter, const QRect &cell, const QBitArray &lines, const QVariant &collapsed,
                    const Theme &theme) {
    const int depth = lines.size();
    const auto arrow = taskArrowRect(cell, depth);
    const qreal y = cell.center().y();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(theme.hairline, 1, Qt::SolidLine, Qt::RoundCap));
    for (int level = 0; level < depth; ++level) {
        const qreal x = taskArrowRect(cell, level).center().x() + .5;
        if (lines.testBit(level))
            painter.drawLine(QPointF(x, cell.top()), QPointF(x + .3, cell.bottom() + 1));
        if (level == depth - 1) {
            QPainterPath joint(QPointF(x, lines.testBit(level) ? y - 3 : cell.top()));
            joint.lineTo(x, y - 3);
            joint.quadTo(x, y, x + 3, y);
            joint.lineTo(collapsed.isValid() ? arrow.left() : arrow.right(), y + .4);
            painter.drawPath(joint);
        }
    }
    if (collapsed.isValid()) {
        painter.save();
        if (collapsed.toBool()) {
            painter.translate(arrow.center());
            painter.rotate(-90);
            painter.translate(-arrow.center());
        } else {
            const qreal x = arrow.center().x() + .5;
            painter.drawLine(QPointF(x, y + 6), QPointF(x + .3, cell.bottom() + 1));
        }
        drawSketchIcon(painter, SketchIcon::Fold, arrow, theme.interactive);
        painter.restore();
    }
}

class TaskNameDelegate : public QStyledItemDelegate {
public:
    TaskNameDelegate(const Theme &theme, QObject *parent) : QStyledItemDelegate(parent), theme_(theme) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        QStyleOptionViewItem cell(option);
        initStyleOption(&cell, index);
        const auto title = cell.text;
        const auto icon = cell.icon;
        cell.text.clear();
        cell.icon = {};
        option.widget->style()->drawControl(QStyle::CE_ItemViewItem, &cell, painter, option.widget);

        painter->save();
        painter->setClipRect(cell.rect, Qt::IntersectClip);
        const auto progress = index.data(Qt::AccessibleDescriptionRole).toString();
        const auto lines = index.data(branchLinesRole).toBitArray();
        drawTaskBranch(*painter, cell.rect, lines, index.data(collapsedRole), theme_);
        const auto marker = taskArrowRect(cell.rect, lines.size()).translated(taskIndent, 0);
        icon.paint(painter, marker);
        painter->setFont(cell.font);
        const int progressWidth = progress.isEmpty() ? 0 : cell.fontMetrics.horizontalAdvance(progress) + 10;
        const auto text = cell.rect.adjusted(marker.right() + 6 - cell.rect.left(), 0, -8, 0);
        const QString visible = cell.fontMetrics.elidedText(title, Qt::ElideRight, text.width() - progressWidth);
        painter->setPen(cell.state & QStyle::State_Selected ? theme_.text : cell.palette.color(QPalette::Text));
        painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter, visible);
        if (!progress.isEmpty()) {
            painter->setPen(theme_.muted);
            painter->drawText(text.adjusted(cell.fontMetrics.horizontalAdvance(visible) + 10, 0, 0, 0),
                              Qt::AlignLeft | Qt::AlignVCenter, progress);
        }
        painter->restore();
    }

private:
    const Theme &theme_;
};

}  // namespace

TaskListPanel::TaskListPanel(WorkbenchPresenter *project, QWidget *parent) : QWidget(parent), project_(project) {
    table_ = new QTableWidget(this);
    table_->setAccessibleName(QStringLiteral("任务清单"));
    connect(project_, &WorkbenchPresenter::listMoveReplayed, this,
            [this](const QString &plan, const WorkbenchPresenter::ListFoldState &folds) {
        collapsedByPlan_[plan] = folds.collapsed;
        if (plan != project_->scope()) return;
        // Temporary folds belong only to the uninterrupted filter session that made the move.
        if (folds.filterSession && folds.filterSession == filter_->filterSession())
            filteredCollapsed_ = folds.filteredCollapsed;
        scrollToMovedTask_ = true;
    });
    table_->installEventFilter(this);
    table_->viewport()->installEventFilter(this);
    setFocusProxy(table_);
    table_->setColumnCount(6);
    table_->setItemDelegateForColumn(0, new TaskNameDelegate(theme_, table_));
    table_->setHorizontalHeaderLabels({QStringLiteral("任务名称"), QStringLiteral("计划"), QStringLiteral("状态"),
                                       QStringLiteral("跟进人"), QStringLiteral("当前日期区间"), QStringLiteral("原定截止日")});
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setShowGrid(false);
    table_->setTextElideMode(Qt::ElideRight);
    table_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    auto *header = table_->horizontalHeader();
    header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    header->setMinimumSectionSize(65);
    header->setSectionResizeMode(QHeaderView::Interactive);
    connect(header, &QHeaderView::sectionResized, this, [this](int column, int, int width) {
        if (column == 0 && width < minimumNameWidth_) table_->setColumnWidth(0, minimumNameWidth_);
    });
    table_->setColumnWidth(0, 320);
    table_->setColumnWidth(1, 87);
    table_->setColumnWidth(2, 121);
    table_->setColumnWidth(3, 69);
    table_->setColumnWidth(4, 125);
    table_->setColumnWidth(5, 105);
    setUiFont(table_, 10);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    filter_ = new TaskFilter(project_, QStringLiteral("清单范围"), this, [this] { sync(); emit scopeChanged(); });
    auto *tools = new QHBoxLayout;
    tools->setContentsMargins(12, 8, 12, 0);
    tools->addWidget(filter_);
    tools->addStretch();
    auto *expand = makeButton(QStringLiteral("全部展开"), "link", this);
    auto *collapse = makeButton(QStringLiteral("全部折叠"), "link", this);
    tools->addWidget(expand);
    tools->addWidget(collapse);
    connect(expand, &QPushButton::clicked, this, [this] { setBranchCollapsed(filter_->scope(), false); });
    connect(collapse, &QPushButton::clicked, this, [this] { setBranchCollapsed(filter_->scope(), true); });
    layout->addLayout(tools);
    layout->addWidget(table_);
    connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
        if (guard_) return;
        const auto selected = table_->selectedItems();
        if (selected.isEmpty()) return;
        const auto id = selected.first()->data(Qt::UserRole).toString();
        if (id != project_->inspectedId()) emit openRequested(id);
        if (id != project_->inspectedId()) updateSelection();
    });
    // Clicking an already selected row should reopen the inspector after undo, navigation or file load.
    connect(table_, &QTableWidget::cellClicked, this, [this](int row, int) {
        const auto *item = table_->item(row, 0);
        if (item && item->isSelected() && item->data(Qt::UserRole).toString() == project_->inspectedId())
            emit openRequested(project_->inspectedId());
    });
    const auto edit = [this](int row, int column) {
        const auto *item = table_->item(row, 0);
        if (column == 0 && item && item->isSelected()) emit editRequested(item->data(Qt::UserRole).toString());
    };
    connect(table_, &QTableWidget::cellDoubleClicked, this, edit);
}

void TaskListPanel::setBindings(const Shortcuts::Bindings &bindings) {
    qDeleteAll(editShortcuts_);
    editShortcuts_.clear();
    table_->setAccessibleDescription(bindings.hint("edit", "编辑任务"));
    for (const auto &key : bindings.keys.value("edit")) {
        if (key.isEmpty()) continue;
        auto *shortcut = new QShortcut(QKeySequence::fromString(key), table_);
        editShortcuts_.append(shortcut);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, [this] {
            const auto *item = table_->item(table_->currentRow(), 0);
            if (item && item->isSelected()) emit editRequested(item->data(Qt::UserRole).toString());
        });
    }
}

WorkbenchPresenter::ListMoveState TaskListPanel::moveState(const QString &id, const QString &target) const {
    WorkbenchPresenter::ListFoldState before{collapsedByPlan_.value(project_->scope()), filteredCollapsed_, filter_->filterSession()};
    auto after = before;
    auto &folds = after.filterSession ? after.filteredCollapsed : after.collapsed;
    folds.subtract(ancestorsInScope(id, target));
    return {before, after};
}

QString TaskListPanel::scope() const { return filter_->scope(); }

void TaskListPanel::restoreListFolds(WorkbenchPresenter::ListFolds folds) {
    collapsedByPlan_ = std::move(folds);
    filter_->reset();
}

QSet<QString> &TaskListPanel::collapsedTasks() {
    return filter_->milestonesOnly() ? filteredCollapsed_ : collapsedByPlan_[project_->scope()];
}

bool TaskListPanel::matchesMilestoneFilter(const QString &id) const {
    return !filter_->milestonesOnly() || milestonePathIds_.contains(id);
}

QStringList TaskListPanel::matchingChildren(const WorkbenchPresenter::Analysis &info) const {
    if (!filter_->milestonesOnly()) return info.children;
    QStringList children;
    for (const auto &child : info.children)
        if (matchesMilestoneFilter(child)) children.append(child);
    return children;
}

QSet<QString> TaskListPanel::ancestorsInScope(const QString &id, const QString &parent) const {
    QSet<QString> ancestors;
    const auto scope = filter_->scope();
    if (id == scope) return ancestors;
    for (auto *task = project_->node(parent); task; task = project_->node(task->parentId)) {
        ancestors.insert(task->id);
        if (task->id == scope) break;
    }
    return ancestors;
}

void TaskListPanel::reveal(const QString &id) {
    const auto *task = project_->node(id);
    if (!task || task->archived || task->planId != project_->scope()) return;
    const auto scope = filter_->scope();
    const auto ancestors = ancestorsInScope(id, task->parentId);
    filter_->includeTarget(scope == project_->scope() || scope == id || ancestors.contains(scope), matchesMilestoneFilter(id));
    collapsedTasks().subtract(ancestors);
    sync();
    table_->scrollToItem(table_->currentItem(), QAbstractItemView::PositionAtCenter);
}

void TaskListPanel::toggleTask(const QString &id) {
    auto &folds = collapsedTasks();
    if (!folds.remove(id)) folds.insert(id);
    sync();
}

void TaskListPanel::setBranchCollapsed(const QString &id, bool collapsed) {
    if (id.isEmpty()) return;
    if (id != filter_->scope()) {
        const auto *target = project_->node(id);
        if (!target || target->archived || target->planId != project_->scope()) return;
    }
    auto &folds = collapsedTasks();
    // Include descendants already hidden by an ancestor.
    const auto branch = project_->listIds(id);
    for (const auto &task : branch) {
        if (collapsed && !matchingChildren(project_->analysisOf(task)).isEmpty()) folds.insert(task);
        else folds.remove(task);
    }
    sync();
}

bool TaskListPanel::eventFilter(QObject *watched, QEvent *event) {
    if (watched == table_ && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        const bool left = key->key() == Qt::Key_Left;
        if (key->modifiers() == Qt::NoModifier && (left || key->key() == Qt::Key_Right)) {
            const auto *item = table_->item(table_->currentRow(), 0);
            if (!item || !item->isSelected()) return true;
            const auto id = item->data(Qt::UserRole).toString();
            const auto collapsed = item->data(collapsedRole);
            if (collapsed.isValid() && collapsed.toBool() != left) {
                toggleTask(id);
            } else if (left) {
                const auto parent = project_->canvasOf(id);
                for (int row = table_->currentRow() - 1; row >= 0; --row) {
                    if (table_->item(row, 0)->data(Qt::UserRole).toString() == parent) {
                        table_->selectRow(row);
                        break;
                    }
                }
            }
            return true;
        }
    }
    if (watched == table_->viewport() && (event->type() == QEvent::MouseButtonPress ||
                                         event->type() == QEvent::MouseButtonRelease ||
                                         event->type() == QEvent::MouseButtonDblClick)) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        const auto index = table_->indexAt(mouse->pos());
        if (mouse->button() == Qt::RightButton) {
            // Opening or dismissing the menu must not change the current draft.
            if (event->type() == QEvent::MouseButtonRelease && index.isValid())
                emit menuRequested(index.data(Qt::UserRole).toString(), table_->viewport()->mapToGlobal(mouse->pos()));
            return true;
        }
        if (mouse->button() == Qt::LeftButton && index.column() == 0 && index.data(collapsedRole).isValid()) {
            const auto arrow = taskArrowRect(table_->visualRect(index), index.data(branchLinesRole).toBitArray().size());
            if (arrow.contains(mouse->pos())) {
                if (event->type() == QEvent::MouseButtonPress) toggleTask(index.data(Qt::UserRole).toString());
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TaskListPanel::setTheme(const Theme &theme) {
    theme_ = theme;
    sync();
}

void TaskListPanel::sync() {
    filter_->sync();
    project_->prepareList(project_->scope());
    // A filtered move can remove the last child of a normally collapsed parent.
    for (auto *folds : {&collapsedByPlan_[project_->scope()], &filteredCollapsed_}) {
        QMutableSetIterator<QString> it(*folds);
        while (it.hasNext())
            if (project_->analysisOf(it.next()).leaf) it.remove();
    }
    // Match across the plan so a task can be located even outside the visible branch.
    milestonePathIds_.clear();
    if (!filter_->milestonesOnly()) {
        filteredCollapsed_.clear();
    } else {
        const auto ids = project_->listIds(project_->scope());
        for (const auto &id : ids) {
            const auto *task = project_->node(id);
            if (!task->milestone) continue;
            while (task && !milestonePathIds_.contains(task->id)) {
                milestonePathIds_.insert(task->id);
                task = project_->node(task->parentId);
            }
        }
    }
    guard_ = true;
    table_->setRowCount(0);
    int row = 0;
    int maxDepth = 0;
    // A bit at each ancestor level indicates the branch continues below this subtree.
    struct Entry { QString id; QBitArray lines; QString parentPath; };
    QVector<Entry> pending;
    const auto scope = filter_->scope();
    const auto roots = project_->node(scope) ? QVector<QString>{scope} : project_->canvasIds(scope);
    for (auto it = roots.crbegin(); it != roots.crend(); ++it)
        if (matchesMilestoneFilter(*it)) pending.append(Entry{*it, {}, {}});
    while (!pending.isEmpty()) {
        const auto entry = pending.takeLast();
        const auto &id = entry.id;
        const auto *node = project_->node(id);
        const auto info = project_->analysisOf(id);
        // Resolve the true root path once, even when the list starts inside a branch.
        const auto path = entry.parentPath.isEmpty() ? project_->path(id)
                                                     : entry.parentPath + QStringLiteral(" / ") + node->title;
        const auto children = matchingChildren(info);
        const bool collapsed = !children.isEmpty() && collapsedTasks().contains(id);
        const int depth = entry.lines.size();
        for (int i = collapsed ? -1 : children.size() - 1; i >= 0; --i) {
            auto lines = entry.lines;
            lines.resize(depth + 1);
            lines.setBit(depth, i + 1 < children.size());
            pending.append(Entry{children.at(i), lines, path});
        }
        maxDepth = std::max(maxDepth, depth);
        const bool ancestor = filter_->milestonesOnly() && !node->milestone;
        const auto icon = node->milestone ? SketchIcon::Diamond
                        : info.leaf ? SketchIcon::Task : SketchIcon::Folder;
        table_->insertRow(row);
        table_->setRowHeight(row, qMax(45, table_->fontMetrics().height() + 14));
        auto *name = new QTableWidgetItem(sketchIcon(icon, ancestor ? theme_.muted : theme_.interactive), node->title);
        name->setData(branchLinesRole, entry.lines);
        if (!info.leaf) name->setData(Qt::AccessibleDescriptionRole, ratioText(info.done, info.total));
        if (!children.isEmpty()) name->setData(collapsedRole, collapsed);
        name->setFont(appFont(10, ancestor ? QFont::Normal : QFont::Medium));
        table_->setItem(row, 0, name);
        table_->setItem(row, 1, new QTableWidgetItem(project_->planName(node->planId)));
        auto badges = project_->statusBadges(id);
        const QString fullBadges = badges.join(QStringLiteral(" · "));
        badges = project_->statusBadges(id, true);
        auto *status = new QTableWidgetItem(badges.join(QStringLiteral(" · ")));
        if (!badges.isEmpty()) status->setForeground(statusInk(project_->tone(id), theme_));
        table_->setItem(row, 2, status);
        table_->setItem(row, 3, new QTableWidgetItem(node->owner.isEmpty() ? QStringLiteral("—") : node->owner));
        table_->setItem(row, 4, new QTableWidgetItem(shortDateRangeText(node->startDate, node->endDate)));
        table_->setItem(row, 5, new QTableWidgetItem(shortDateText(node->originalDue)));
        for (int column = 0; column < table_->columnCount(); ++column) {
            auto *item = table_->item(row, column);
            if (ancestor) item->setForeground(theme_.muted);
            item->setData(Qt::UserRole, id);
            item->setToolTip(item->text());
        }
        status->setToolTip(fullBadges);
        name->setToolTip(path);
        table_->item(row, 4)->setToolTip(dateRangeText(node->startDate, node->endDate));
        table_->item(row, 5)->setToolTip(dateText(node->originalDue));
        ++row;
    }
    minimumNameWidth_ = 180 + taskIndent * maxDepth;
    if (table_->columnWidth(0) < minimumNameWidth_) table_->setColumnWidth(0, minimumNameWidth_);
    guard_ = false;
    updateSelection();
    if (scrollToMovedTask_) {
        scrollToMovedTask_ = false;
        if (auto *item = table_->currentItem(); item && item->isSelected())
            table_->scrollToItem(item, QAbstractItemView::PositionAtCenter);
    }
}

void TaskListPanel::updateSelection() {
    guard_ = true;
    // Inspector navigation follows the selection without seeking to that row.
    table_->setAutoScroll(false);
    table_->clearSelection();
    for (int row = 0; row < table_->rowCount(); ++row) {
        if (table_->item(row, 0)->data(Qt::UserRole).toString() == project_->inspectedId()) {
            table_->selectRow(row);
            break;
        }
    }
    table_->setAutoScroll(true);
    guard_ = false;
}

namespace {

int ganttLine() { return qMax(18, QFontMetrics(appFont(10.5)).height()); }
int ganttTitle() { return qMax(20, QFontMetrics(appFont(12, QFont::Medium)).height()); }
int ganttHeader() { return 8 + 2 * ganttLine(); }
int ganttRow() { return 8 + ganttTitle() + 2 * ganttLine(); }
constexpr int ganttPadding = 30;
constexpr qreal ganttDayWidth = 36;

QString ganttDate(const QDate &date) {
    return date.isValid() ? QLocale().toString(date, QStringLiteral("yyyy-MM-dd")) : QStringLiteral("—");
}

void drawGanttDependency(QPainter &painter, const QPointF &from, const QPointF &to,
                         const QColor &color, bool conflict) {
    constexpr qreal gap = 12;
    QPainterPath path(from);
    if (to.x() - from.x() >= 2 * gap) {
        const qreal bend = (from.x() + to.x()) / 2;
        path.lineTo(bend, from.y());
        path.lineTo(bend, to.y());
    } else {
        const qreal lane = ganttRow() / 2 - 5;
        const qreal y = to.y() + (from.y() < to.y() ? -lane : lane);
        path.lineTo(from.x() + gap, from.y());
        path.lineTo(from.x() + gap, y);
        path.lineTo(to.x() - gap, y);
        path.lineTo(to.x() - gap, to.y());
    }
    path.lineTo(to);
    QPen pen(color, conflict ? 2 : 1.5, Qt::SolidLine,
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

TimelinePanel::TimelinePanel(WorkbenchPresenter *project, QWidget *parent)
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
    const auto fitDates = [this] { fitPending_ = true; update(); };
    filter_ = new TaskFilter(project_, QStringLiteral("甘特图范围"), this, fitDates);
    auto *fit = makeButton(QStringLiteral("适配"), QStringLiteral("quiet"), this);
    bar->addWidget(currentButton_);
    bar->addWidget(originalButton_);
    bar->addSpacing(12);
    bar->addWidget(filter_);
    bar->addStretch();
    bar->addWidget(fit);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(bar);
    layout->addStretch();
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
    connect(fit, &QPushButton::clicked, this, fitDates);
}

void TimelinePanel::setTheme(const Theme &theme) { theme_ = theme; update(); }

void TimelinePanel::sync() {
    filter_->sync();
    const QString scope = filter_->scope();
    if (displayedScope_ != scope) fitPending_ = true;
    displayedScope_ = scope;
    update();
}

QRect TimelinePanel::plot() const {
    return rect().adjusted(0, qMax(52, currentButton_->geometry().bottom() + 9), 0, 0);
}

void TimelinePanel::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), theme_.surface);
    painter.fillRect(QRect(0, 0, width(), 52), theme_.surface);
    const QRect area = plot();
    const int dateWidth = QFontMetrics(appFont(10.5)).horizontalAdvance("2026-12-30") + 6;
    const int rail = qMin(qMax(216, 24 + dateWidth * 2), width() / 2);
    const int line = ganttLine();
    const int titleHeight = ganttTitle();
    const QRect body = area.adjusted(0, ganttHeader(), 0, 0);
    const QRect chart = body.adjusted(rail, 0, 0, 0);
    rows_.clear();
    if (chart.isEmpty()) return;

    const QVector<QString> ids = project_->timelineIds(filter_->scope());
    QDate minDate;
    QDate maxDate;
    struct Mark {
        const WorkbenchPresenter::Node *node;
        QDate start;
        QDate end;
        WorkbenchPresenter::Analysis info;
        QRectF shape;
        QPointF startPoint;
        QPointF endPoint;

        bool milestone() const { return node->milestone; }
    };
    QVector<Mark> marks;
    marks.reserve(ids.size());
    for (const QString &id : ids) {
        const WorkbenchPresenter::Node *node = project_->node(id);
        if (!filter_->accepts(*node)) continue;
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
    painter.fillRect(QRect(0, area.top(), width(), ganttHeader()), theme_.surface);
    const int dateColumn = (rail - 24) / 2;
    const int startColumn = 12;
    const int endColumn = startColumn + dateColumn;
    painter.setFont(appFont(10.5, QFont::Medium));
    painter.setPen(theme_.text);
    painter.drawText(QRect(12, area.top() + 4, rail - 24, line), Qt::AlignVCenter, QStringLiteral("任务 / 里程碑"));
    painter.setFont(appFont(10.5));
    painter.setPen(theme_.muted);
    painter.drawText(QRect(startColumn, area.top() + 4 + line, rail - 24, line), Qt::AlignVCenter,
                     original_ ? QStringLiteral("原定截止日") : QStringLiteral("起始日期"));
    if (!original_) {
        painter.drawText(QRect(endColumn, area.top() + 4 + line, dateColumn, line), Qt::AlignVCenter, QStringLiteral("终止日期"));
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
    origin_.setY(qBound(0, origin_.y(), qMax(0, int(marks.size()) * ganttRow() - body.height())));
    const qreal axisLeft = chart.left() + ganttPadding - origin_.x();
    const auto xFor = [&](const QDate &date) { return axisLeft + minDate.daysTo(date) * dayWidth; };

    painter.save();
    painter.setClipRect(body);
    QHash<QString, qsizetype> byId;
    for (qsizetype index = 0; index < marks.size(); ++index) {
        auto &mark = marks[index];
        const qreal top = body.top() + index * ganttRow() - origin_.y();
        const qreal center = top + ganttRow() / 2.0;
        const qreal start = xFor(mark.start.isValid() ? mark.start : mark.end);
        const qreal end = xFor(mark.end.isValid() ? mark.end : mark.start);
        mark.startPoint = QPointF(start, center);
        mark.endPoint = QPointF(end, center);
        mark.shape = QRectF(start, center - 7, end - start, 14);
        if (start == end) mark.shape.adjust(-7, 0, 7, 0);
        else if (mark.milestone()) mark.shape.adjust(0, 0, 7, 0);
        const QRectF label(0, top, rail, ganttRow());
        rows_.append({mark.node->id, label.intersected(body), mark.shape.adjusted(-6, -7, 6, 7).intersected(chart)});
        byId.insert(mark.node->id, index);
        if (!label.intersects(body)) continue;

        if (mark.node->id == project_->inspectedId()) {
            painter.fillRect(QRectF(0, top, width(), ganttRow()), theme_.soft);
            painter.fillRect(QRectF(0, top, 3, ganttRow()), theme_.interactive);
        }
        painter.setPen(theme_.hairline);
        painter.drawLine(QPointF(0, label.bottom()), QPointF(width(), label.bottom()));
        painter.setPen(theme_.text);
        painter.setFont(appFont(12, QFont::Medium));
        painter.drawText(QRectF(12, top + 4, rail - 24, titleHeight), Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(mark.node->title, Qt::ElideRight, rail - 24));
        QStringList metadata;
        if (!mark.node->owner.isEmpty()) metadata << mark.node->owner;
        if (!mark.info.leaf) metadata << ratioText(mark.info.done, mark.info.total);
        if (mark.info.overdue) metadata << QStringLiteral("已逾期");
        if (mark.info.conflict) metadata << QStringLiteral("日期冲突");
        painter.setFont(appFont(10.5));
        painter.setPen(theme_.muted);
        painter.drawText(QRectF(12, top + 4 + titleHeight, rail - 24, line), Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(metadata.join(QStringLiteral(" · ")), Qt::ElideRight, rail - 24));
        painter.setPen(theme_.text);
        painter.drawText(QRectF(startColumn, top + 4 + titleHeight + line, dateColumn, line), Qt::AlignVCenter,
                         ganttDate(original_ ? mark.end : mark.start));
        if (!original_) {
            painter.drawText(QRectF(endColumn, top + 4 + titleHeight + line, dateColumn, line), Qt::AlignVCenter, ganttDate(mark.end));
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
    drawGanttLegend(painter, QRect(chart.left() + 12, area.top() + 2, chart.width() - 24, line), theme_);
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
        if (today) painter.fillRect(QRectF(left - 3, area.top() + 4 + line, labelWidth + 6, line), theme_.soft);
        painter.setPen(today ? theme_.interactive : theme_.muted);
        painter.drawText(QRectF(left, area.top() + 4 + line, labelWidth, line), Qt::AlignVCenter, label);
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
            const bool conflict = project_->edgeConflict(mark.node->id, next);
            const QColor color = conflict ? theme_.conflict : theme_.link;
            drawGanttDependency(painter, source, QPointF(target.shape.left(), target.startPoint.y()), color, conflict);
        }
    }
    for (const Mark &mark : marks) {
        if (!mark.shape.adjusted(-24, -24, 24, 8).intersects(chart)) continue;
        const QColor color = mark.info.conflict ? theme_.conflict : mark.info.overdue ? theme_.danger
                            : mark.info.status == QLatin1String("done")
                            ? theme_.success : theme_.focus;
        painter.setPen(QPen(color, 2));
        painter.setBrush(color);
        const bool singleDate = !mark.start.isValid() || !mark.end.isValid();
        if (mark.milestone()) {
            if (mark.startPoint != mark.endPoint) {
                painter.drawLine(mark.startPoint, mark.endPoint);
                painter.drawLine(mark.startPoint - QPointF(0, 5), mark.startPoint + QPointF(0, 5));
            }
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
            painter.drawText(QRectF(mark.endPoint.x() - 25, mark.endPoint.y() - 10 - line, 50, line), Qt::AlignCenter,
                             mark.start.isValid() ? QStringLiteral("起始") : QStringLiteral("终止"));
        }
    }
}

bool TimelinePanel::event(QEvent *event) {
    if (event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        for (const auto &row : rows_) {
            if (!row.labelArea.contains(help->pos()) && !row.markerArea.contains(help->pos())) continue;
            if (const auto *task = project_->node(row.id)) {
                QToolTip::showText(help->globalPos(), project_->path(row.id) + "\n" + task->owner, this);
                return true;
            }
        }
    }
    return QWidget::event(event);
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
        return row.id == project_->inspectedId();
    });
    const int last = int(rows_.size()) - 1;
    int index = 0;
    if (event->key() == Qt::Key_End) index = last;
    else if (event->key() != Qt::Key_Home && selected != rows_.cend())
        index = qBound(0, int(selected - rows_.cbegin()) + (event->key() == Qt::Key_Down ? 1 : -1), last);
    const int bodyHeight = qMax(ganttRow(), plot().height() - ganttHeader());
    origin_.setY(qBound(qMax(0, (index + 1) * ganttRow() - bodyHeight),
                      origin_.y(), index * ganttRow()));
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
