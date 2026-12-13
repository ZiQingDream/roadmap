#include "dialogs.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

DateField::DateField(const QString &label, const QDate &date, QWidget *parent) : QWidget(parent) {
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    edit_ = new QDateEdit(this);
    edit_->setCalendarPopup(true);
    edit_->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    edit_->setAccessibleName(label);
    setFocusProxy(edit_);
    toggle_ = makeButton({}, QStringLiteral("quiet"), this);
    toggle_->setMinimumHeight(32);
    toggle_->setAutoDefault(false);
    layout->addWidget(edit_, 1);
    layout->addWidget(toggle_);
    connect(toggle_, &QPushButton::clicked, this, [this] {
        setDate(active_ ? QDate() : QDate::currentDate());
        if (active_) edit_->setFocus();
    });
    setDate(date);
}

QDate DateField::date() const {
    return active_ ? edit_->date() : QDate();
}

void DateField::setDate(const QDate &date) {
    active_ = date.isValid();
    edit_->setEnabled(active_);
    edit_->setSpecialValueText(active_ ? QString() : QStringLiteral("未设置"));
    edit_->setDate(active_ ? date : edit_->minimumDate());
    toggle_->setText(active_ ? QStringLiteral("清除") : QStringLiteral("设置"));
    toggle_->setAccessibleName(toggle_->text() + edit_->accessibleName());
}

namespace {

struct DialogParts {
    QDialog *dialog = nullptr;
    QPushButton *accept = nullptr;
};

DialogParts formDialog(QWidget *parent, const QString &title, QWidget *body, const QString &acceptLabel, bool acceptIsDefault) {
    auto *dialog = new QDialog(parent);
    dialog->setWindowTitle(title);
    dialog->setMinimumWidth(480);
    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(16, 13, 16, 14);
    layout->setSpacing(10);
    auto *heading = new QLabel(title, dialog);
    heading->setFont(displayFont(17));
    layout->addWidget(heading);
    layout->addWidget(body);
    auto *error = new QLabel(dialog);
    error->setObjectName(QStringLiteral("formError"));
    error->setWordWrap(true);
    error->hide();
    layout->addWidget(error);
    auto *buttons = new QDialogButtonBox(dialog);
    auto *cancel = makeButton(QStringLiteral("取消"), QStringLiteral("quiet"), buttons);
    auto *accept = makeButton(acceptLabel, QStringLiteral("primary"), buttons);
    buttons->addButton(cancel, QDialogButtonBox::RejectRole);
    buttons->addButton(accept, QDialogButtonBox::AcceptRole);
    cancel->setFont(appFont(12, QFont::Medium));
    accept->setFont(appFont(12, QFont::Medium));
    cancel->setMinimumHeight(36);
    accept->setMinimumHeight(36);
    cancel->setAutoDefault(!acceptIsDefault);
    cancel->setDefault(!acceptIsDefault);
    accept->setAutoDefault(acceptIsDefault);
    accept->setDefault(acceptIsDefault);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return {dialog, accept};
}

void showError(QDialog *dialog, const QString &message) {
    auto *error = dialog->findChild<QLabel *>(QStringLiteral("formError"));
    if (!error) return;
    error->setText(message);
    error->show();
    error->setFocus();
}

}  // namespace

QString createPlanDialog(QWidget *parent, Project *project) {
    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *name = new QLineEdit(body);
    auto *label = new QLabel(QStringLiteral("名称"), body);
    label->setBuddy(name);
    form->addWidget(label);
    form->addWidget(name);
    const DialogParts parts = formDialog(parent, QStringLiteral("新建计划"), body, QStringLiteral("创建"), true);
    QString id;
    name->setFocus();
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, [&] {
        QString error;
        id = project->createPlan(name->text(), &error);
        if (id.isEmpty()) showError(parts.dialog, error);
        else parts.dialog->accept();
    });
    parts.dialog->exec();
    delete parts.dialog;
    return id;
}

QString createNodeDialog(QWidget *parent, Project *project, const QString &kind, const QString &parentId,
                         const QPointF &position) {
    const Project::Node *parentNode = project->node(parentId);
    const QString canvas = parentNode ? parentId : project->canvas();
    const QString heading = parentNode ? QStringLiteral("新建子任务") : QStringLiteral("新建任务");
    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *title = new QLineEdit(body);
    auto *name = new QLabel(QStringLiteral("名称"), body);
    name->setBuddy(title);
    form->addWidget(name);
    form->addWidget(title);
    auto *milestone = new QCheckBox(QStringLiteral("标记为里程碑"), body);
    milestone->setChecked(kind == QLatin1String("milestone"));
    form->addWidget(milestone);
    auto *plan = new QComboBox(body);
    for (const auto &item : project->plans()) plan->addItem(item.second, item.first);
    const QString planId = parentNode ? parentNode->planId : project->scope();
    plan->setCurrentIndex(plan->findData(planId));
    plan->setEnabled(false);
    auto *planLabel = new QLabel(QStringLiteral("所属计划"), body);
    planLabel->setBuddy(plan);
    form->addWidget(planLabel);
    form->addWidget(plan);
    if (parentNode) {
        auto *parentLabel = new QLabel(QStringLiteral("父任务 · %1").arg(project->path(parentId)), body);
        parentLabel->setTextFormat(Qt::PlainText);
        parentLabel->setWordWrap(true);
        form->addWidget(parentLabel);
    }
    auto *owner = new QLineEdit(parentNode ? parentNode->owner : QString(), body);
    auto *ownerLabel = new QLabel(QStringLiteral("跟进人"), body);
    ownerLabel->setBuddy(owner);
    form->addWidget(ownerLabel);
    form->addWidget(owner);
    auto *endDate = new DateField(QStringLiteral("终止日期"), parentNode ? parentNode->endDate : QDate(), body);
    auto *endLabel = new QLabel(QStringLiteral("终止日期"), body);
    endLabel->setBuddy(endDate);
    form->addWidget(endLabel);
    form->addWidget(endDate);

    const auto info = project->analysisOf(parentId);
    const bool splitting = parentNode && info.leaf && info.status == QLatin1String("done");
    if (splitting) {
        auto *warning = new QLabel(QStringLiteral("拆分后，父任务将从已完成变为未开始，原完成历史保留。"), body);
        warning->setProperty("role", "danger");
        warning->setWordWrap(true);
        form->addWidget(warning);
        // A completed ancestor may also reopen. Its successors' descendants inherit that dependency.
        QSet<QString> seen;
        QStringList impact;
        for (const auto *source = parentNode; source && project->analysisOf(source->id).status == QLatin1String("done");
             source = project->node(source->parentId)) {
            for (const auto &next : project->successors(source->id)) {
                for (const auto &affected : project->listIds(next)) {
                    if (seen.contains(affected)) continue;
                    seen.insert(affected);
                    const auto state = project->analysisOf(affected).status;
                    impact << (state == QLatin1String("done") ? QStringLiteral("保留完成记录，提示依赖变化 · ")
                                                              : QStringLiteral("将重新等待 · ")) + project->path(affected);
                }
            }
        }
        if (!impact.isEmpty()) {
            auto *list = new QScrollArea(body);
            list->setWidgetResizable(true);
            list->setFixedHeight(96);
            auto *summary = new QLabel(impact.join(QLatin1Char('\n')));
            summary->setAlignment(Qt::AlignLeft | Qt::AlignTop);
            summary->setTextFormat(Qt::PlainText);
            summary->setWordWrap(true);
            list->setWidget(summary);
            form->addWidget(list);
        }
    }
    const auto accept = splitting ? QStringLiteral("确认拆分") : QStringLiteral("创建");
    const DialogParts parts = formDialog(parent, heading, body, accept, !splitting);
    QString id;
    title->setFocus();
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, [&] {
        QString error;
        Project::Edit defaults;
        defaults.owner = owner->text();
        defaults.endDate = endDate->date();
        const auto preset = milestone->isChecked() ? QStringLiteral("milestone") : QStringLiteral("task");
        id = project->createNode(title->text(), preset, planId, parentId, canvas, position, &error, &defaults);
        if (!id.isEmpty()) parts.dialog->accept();
        else showError(parts.dialog, error);
    });
    parts.dialog->exec();
    delete parts.dialog;
    return id;
}

void followDialog(QWidget *parent, Project *project, const QString &id) {
    const Project::Node *node = project->node(id);
    if (!node) return;
    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *who = new QLabel(node->title, body);
    who->setProperty("role", "muted");
    auto *result = new QPlainTextEdit(body);
    result->setPlaceholderText(QStringLiteral("本次跟进结果"));
    result->setMinimumHeight(72);
    auto *next = new QDateEdit(node->followUp.isValid() ? node->followUp : project->today().addDays(1), body);
    next->setCalendarPopup(true);
    next->setDisplayFormat(QLocale().dateFormat(QLocale::ShortFormat));
    auto *clear = new QCheckBox(QStringLiteral("暂不安排"), body);
    auto *effortDate = new QDateEdit(project->today(), body);
    effortDate->setCalendarPopup(true);
    effortDate->setDisplayFormat(QLocale().dateFormat(QLocale::ShortFormat));
    auto *effort = new QDoubleSpinBox(body);
    effort->setRange(0, 40);
    effort->setSingleStep(0.5);
    effort->setDecimals(1);
    effort->setSpecialValueText(QStringLiteral("不记投入"));
    QObject::connect(clear, &QCheckBox::toggled, next, &QWidget::setDisabled);
    form->addWidget(who);
    form->addWidget(new QLabel(QStringLiteral("本次跟进结果"), body));
    form->addWidget(result);
    form->addWidget(new QLabel(QStringLiteral("下次跟进日"), body));
    form->addWidget(next);
    form->addWidget(clear);
    auto *effortRow = new QHBoxLayout;
    auto *dateColumn = new QVBoxLayout;
    dateColumn->addWidget(new QLabel(QStringLiteral("投入实际发生日"), body));
    dateColumn->addWidget(effortDate);
    auto *dayColumn = new QVBoxLayout;
    dayColumn->addWidget(new QLabel(QStringLiteral("投入天数"), body));
    dayColumn->addWidget(effort);
    effortRow->addLayout(dateColumn);
    effortRow->addLayout(dayColumn);
    form->addLayout(effortRow);
    const DialogParts parts = formDialog(parent, QStringLiteral("记录跟进"), body, QStringLiteral("保存跟进"), true);
    result->setFocus();
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, [=] {
        QString error;
        if (project->recordFollowUp(id, result->toPlainText(), next->date(), clear->isChecked(), effortDate->date(), effort->value(), &error))
            parts.dialog->accept();
        else showError(parts.dialog, error);
    });
    parts.dialog->exec();
    delete parts.dialog;
}

bool riskDialog(QWidget *parent, Project *project, const QString &id, const QStringList &blockers) {
    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *copy = new QLabel(QStringLiteral("「%1」仍在等待以下前置任务。提前完成将放行后续任务，并记录风险来源。")
                                .arg(project->path(id)), body);
    copy->setTextFormat(Qt::PlainText);
    copy->setWordWrap(true);
    form->addWidget(copy);
    for (const QString &blockerId : blockers) {
        const auto *blocker = project->node(blockerId);
        if (!blocker) continue;
        auto *row = new QLabel(QStringLiteral("%1 · %2").arg(project->path(blockerId),
                               blocker->owner.isEmpty() ? QStringLiteral("未分配跟进人") : blocker->owner), body);
        row->setTextFormat(Qt::PlainText);
        row->setWordWrap(true);
        form->addWidget(row);
    }
    const DialogParts parts = formDialog(parent, QStringLiteral("确认风险完成"), body, QStringLiteral("确认风险完成"), false);
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, &QDialog::accept);
    const bool accepted = parts.dialog->exec() == QDialog::Accepted;
    delete parts.dialog;
    return accepted;
}
