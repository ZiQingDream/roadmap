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
#include <QVBoxLayout>

namespace {

class DateField : public QWidget {
public:
    explicit DateField(const QDate &date, QWidget *parent = nullptr) : QWidget(parent) {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        edit_ = new QDateEdit(date.isValid() ? date : QDate::currentDate(), this);
        edit_->setCalendarPopup(true);
        edit_->setDisplayFormat(QLocale().dateFormat(QLocale::ShortFormat));
        clear_ = makeButton(QStringLiteral("清除"), QStringLiteral("quiet"), this);
        clear_->setMinimumHeight(32);
        layout->addWidget(edit_, 1);
        layout->addWidget(clear_);
        enabled_ = date.isValid();
        edit_->setEnabled(enabled_);
        connect(clear_, &QPushButton::clicked, this, [this] {
            enabled_ = !enabled_;
            edit_->setEnabled(enabled_);
            clear_->setText(enabled_ ? QStringLiteral("清除") : QStringLiteral("设置"));
        });
        if (!enabled_) clear_->setText(QStringLiteral("设置"));
    }
    QDate date() const { return enabled_ ? edit_->date() : QDate(); }

private:
    QDateEdit *edit_ = nullptr;
    QPushButton *clear_ = nullptr;
    bool enabled_ = true;
};

struct DialogParts {
    QDialog *dialog = nullptr;
    QPushButton *accept = nullptr;
};

DialogParts formDialog(QWidget *parent, const QString &title, QWidget *body, const QString &acceptLabel, bool acceptIsDefault) {
    auto *dialog = new QDialog(parent);
    dialog->setWindowTitle(title);
    dialog->setMinimumWidth(480);
    auto *layout = new QVBoxLayout(dialog);
    auto *heading = new QLabel(title, dialog);
    heading->setFont(appFont(13.5, QFont::Medium));
    layout->addWidget(heading);
    layout->addWidget(body);
    auto *error = new QLabel(dialog);
    error->setObjectName(QStringLiteral("formError"));
    error->setWordWrap(true);
    error->setProperty("role", "muted");
    error->hide();
    layout->addWidget(error);
    auto *buttons = new QDialogButtonBox(dialog);
    auto *cancel = buttons->addButton(QStringLiteral("取消"), QDialogButtonBox::RejectRole);
    auto *accept = buttons->addButton(acceptLabel, QDialogButtonBox::AcceptRole);
    cancel->setProperty("role", "quiet");
    accept->setProperty("role", "primary");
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
    error->setStyleSheet(QStringLiteral("background: #FCECEF; color: #8B2936; border-radius: 6px; padding: 8px;"));
    error->show();
    error->setFocus();
}

}  // namespace

void editNodeDialog(QWidget *parent, Project *project, const QString &id) {
    const Project::Node *node = project->node(id);
    if (!node) return;
    const Project::Analysis info = project->analysisOf(id);
    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *title = new QLineEdit(node->title, body);
    auto *owner = new QLineEdit(node->owner, body);
    auto *original = new DateField(node->originalDue, body);
    auto *due = new DateField(node->due, body);
    auto *follow = new DateField(node->followUp, body);
    auto *notes = new QPlainTextEdit(node->notes, body);
    notes->setMinimumHeight(72);
    QComboBox *milestone = nullptr;
    const bool milestoneEditable = node->kind == QLatin1String("task") && info.leaf;
    auto field = [&](const QString &label, QWidget *widget) {
        form->addWidget(new QLabel(label, body));
        form->addWidget(widget);
    };
    field(QStringLiteral("名称"), title);
    field(QStringLiteral("跟进人"), owner);
    field(QStringLiteral("原定截止日"), original);
    field(QStringLiteral("当前截止日"), due);
    field(QStringLiteral("下次跟进日"), follow);
    if (milestoneEditable) {
        milestone = new QComboBox(body);
        milestone->addItem(QStringLiteral("无归属"), QString());
        for (const QString &candidate : {QStringLiteral("M-RELEASE"), QStringLiteral("M-SIGN")}) {
            const Project::Node *item = project->node(candidate);
            if (item) milestone->addItem(item->title + QStringLiteral(" · ") + project->planName(item->planId), item->id);
        }
        const int index = milestone->findData(node->milestoneId);
        milestone->setCurrentIndex(index < 0 ? 0 : index);
        field(QStringLiteral("所属里程碑"), milestone);
    }
    field(QStringLiteral("备注"), notes);
    const DialogParts parts = formDialog(parent, QStringLiteral("编辑节点"), body, QStringLiteral("保存修改"), true);
    title->setFocus();
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, [=] {
        Project::Edit edit;
        edit.title = title->text();
        edit.owner = owner->text();
        edit.notes = notes->toPlainText();
        edit.originalDue = original->date();
        edit.due = due->date();
        edit.followUp = follow->date();
        edit.milestoneEditable = milestoneEditable;
        edit.milestoneId = milestone ? milestone->currentData().toString() : node->milestoneId;
        QString error;
        if (project->editNode(id, edit, &error)) parts.dialog->accept();
        else showError(parts.dialog, error);
    });
    parts.dialog->exec();
    delete parts.dialog;
}

void dependencyDialog(QWidget *parent, Project *project) {
    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *from = new QComboBox(body);
    auto *to = new QComboBox(body);
    from->addItem(QStringLiteral("选择节点"), QString());
    to->addItem(QStringLiteral("选择节点"), QString());
    for (const auto &node : project->listIds(QStringLiteral("all"))) {
        const Project::Node *item = project->node(node);
        if (!item) continue;
        const QString label = item->title + QStringLiteral(" · ") + project->planName(item->planId);
        from->addItem(label, item->id);
        to->addItem(label, item->id);
    }
    auto *preview = new QLabel(body);
    preview->setProperty("role", "muted");
    preview->setWordWrap(true);
    auto refresh = [=] {
        const QString left = from->currentIndex() <= 0 ? QStringLiteral("前置节点") : from->currentText().section(QStringLiteral(" · "), 0, 0);
        const QString right = to->currentIndex() <= 0 ? QStringLiteral("后续节点") : to->currentText().section(QStringLiteral(" · "), 0, 0);
        preview->setText(left + QStringLiteral(" → ") + right);
    };
    QObject::connect(from, qOverload<int>(&QComboBox::currentIndexChanged), preview, refresh);
    QObject::connect(to, qOverload<int>(&QComboBox::currentIndexChanged), preview, refresh);
    refresh();
    form->addWidget(new QLabel(QStringLiteral("前置节点"), body));
    form->addWidget(from);
    form->addWidget(new QLabel(QStringLiteral("后续节点"), body));
    form->addWidget(to);
    form->addWidget(preview);
    const DialogParts parts = formDialog(parent, QStringLiteral("新增依赖"), body, QStringLiteral("添加依赖"), true);
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, [=] {
        QString error;
        if (project->addEdge(from->currentData().toString(), to->currentData().toString(), &error)) parts.dialog->accept();
        else showError(parts.dialog, error);
    });
    parts.dialog->exec();
    delete parts.dialog;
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

void riskDialog(QWidget *parent, Project *project, const QString &id, const QStringList &blockers) {
    const Project::Node *node = project->node(id);
    if (!node) return;
    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *copy = new QLabel(QStringLiteral("%1仍在等待以下阻塞者。确认后，下游可继续，并会显示该任务为风险来源。").arg(node->title), body);
    copy->setWordWrap(true);
    form->addWidget(copy);
    for (const QString &blockerId : blockers) {
        const Project::Node *blocker = project->node(blockerId);
        if (!blocker) continue;
        form->addWidget(new QLabel(blocker->title + QStringLiteral(" · ") + (blocker->owner.isEmpty() ? QStringLiteral("未分配跟进人") : blocker->owner), body));
    }
    const DialogParts parts = formDialog(parent, QStringLiteral("确认风险完成"), body, QStringLiteral("确认风险完成"), false);
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, [=] {
        QString error;
        project->setStatus(id, QStringLiteral("done"), true, nullptr, &error);
        parts.dialog->accept();
    });
    parts.dialog->exec();
    delete parts.dialog;
}
