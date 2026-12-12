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
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>

namespace {

class DateField : public QWidget {
public:
    DateField(const QString &label, const QDate &date, QWidget *parent = nullptr) : QWidget(parent) {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        edit_ = new QDateEdit(date.isValid() ? date : QDate::currentDate(), this);
        edit_->setCalendarPopup(true);
        edit_->setDisplayFormat(QLocale().dateFormat(QLocale::ShortFormat));
        edit_->setAccessibleName(label);
        clear_ = makeButton(QStringLiteral("清除"), QStringLiteral("quiet"), this);
        clear_->setMinimumHeight(32);
        layout->addWidget(edit_, 1);
        layout->addWidget(clear_);
        enabled_ = date.isValid();
        auto refresh = [this, label] {
            const QString action = enabled_ ? QStringLiteral("清除") : QStringLiteral("设置");
            edit_->setEnabled(enabled_);
            clear_->setText(action);
            clear_->setAccessibleName(action + label);
        };
        connect(clear_, &QPushButton::clicked, this, [this, refresh] {
            enabled_ = !enabled_;
            refresh();
            if (enabled_) edit_->setFocus();
        });
        refresh();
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

void createNodeDialog(QWidget *parent, Project *project, const QString &kind, const QString &parentId,
                      const QPointF &position) {
    const QString canvas = project->scope();
    const Project::Node *parentNode = project->node(parentId);
    const QString heading = parentNode ? QStringLiteral("新建子任务") : kind == QLatin1String("milestone")
                                ? QStringLiteral("新建里程碑") : QStringLiteral("新建任务");
    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *title = new QLineEdit(body);
    auto *name = new QLabel(QStringLiteral("名称"), body);
    name->setBuddy(title);
    form->addWidget(name);
    form->addWidget(title);
    auto *plan = new QComboBox(body);
    if (canvas == QLatin1String("all") && !parentNode)
        plan->addItem(QStringLiteral("选择计划"), QString());
    for (const auto &item : project->plans()) plan->addItem(item.second, item.first);
    const QString planId = parentNode ? parentNode->planId : canvas;
    plan->setCurrentIndex(qMax(0, plan->findData(planId)));
    plan->setEnabled(canvas == QLatin1String("all") && !parentNode);
    auto *planLabel = new QLabel(QStringLiteral("所属计划"), body);
    planLabel->setBuddy(plan);
    form->addWidget(planLabel);
    form->addWidget(plan);
    if (parentNode) {
        auto *parentLabel = new QLabel(QStringLiteral("父任务 · %1").arg(parentNode->title), body);
        parentLabel->setTextFormat(Qt::PlainText);
        form->addWidget(parentLabel);
    }
    const DialogParts parts = formDialog(parent, heading, body, QStringLiteral("创建"), true);
    title->setFocus();
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, [=] {
        QString error;
        const QString id = project->createNode(title->text(), kind, plan->currentData().toString(),
                                               parentId, canvas, position, &error);
        if (!id.isEmpty()) parts.dialog->accept();
        else showError(parts.dialog, error);
    });
    parts.dialog->exec();
    delete parts.dialog;
}

QString searchNodesDialog(QWidget *parent, Project *project) {
    auto *body = new QWidget;
    auto *layout = new QVBoxLayout(body);
    auto *search = new QLineEdit(body);
    const QString prompt = QStringLiteral("搜索节点名称、备注或跟进人");
    search->setPlaceholderText(prompt);
    search->setAccessibleName(prompt);
    search->setClearButtonEnabled(true);
    auto *results = new QListWidget(body);
    results->setAccessibleName(QStringLiteral("跨计划搜索结果"));
    auto *summary = new QLabel(QStringLiteral("输入关键词，在所有计划中搜索。"), body);
    summary->setWordWrap(true);
    layout->addWidget(search);
    layout->addWidget(summary);
    layout->addWidget(results);
    const DialogParts parts = formDialog(parent, QStringLiteral("搜索节点"), body, QStringLiteral("在图中定位"), true);
    parts.accept->setEnabled(false);
    QObject::connect(search, &QLineEdit::textChanged, parts.dialog, [=](const QString &text) {
        results->clear();
        for (const QString &id : project->search(text)) {
            const auto *node = project->node(id);
            QStringList labels{node->title, project->planName(node->planId)};
            if (!node->owner.isEmpty()) labels.append(node->owner);
            auto *item = new QListWidgetItem(labels.join(QStringLiteral(" · ")), results);
            item->setData(Qt::UserRole, id);
        }
        summary->setText(text.trimmed().isEmpty() ? QStringLiteral("输入关键词，在所有计划中搜索。")
                         : results->count() ? QStringLiteral("%1 个结果。选择结果可查看详情。").arg(results->count())
                                            : QStringLiteral("没有匹配的节点。"));
    });
    QObject::connect(results, &QListWidget::currentItemChanged, parts.dialog, [=](QListWidgetItem *item) {
        parts.accept->setEnabled(item != nullptr);
        if (item) project->setSelectedId(item->data(Qt::UserRole).toString());
    });
    auto *down = new QShortcut(QKeySequence(Qt::Key_Down), search);
    down->setContext(Qt::WidgetShortcut);
    QObject::connect(down, &QShortcut::activated, results, [=] {
        if (!results->count()) return;
        results->setFocus();
        if (results->currentRow() < 0) results->setCurrentRow(0);
    });
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, &QDialog::accept);
    QObject::connect(results, &QListWidget::itemActivated, parts.dialog, &QDialog::accept);
    search->setFocus();
    QString id;
    if (parts.dialog->exec() == QDialog::Accepted && results->currentItem())
        id = results->currentItem()->data(Qt::UserRole).toString();
    delete parts.dialog;
    return id;
}

void editNodeDialog(QWidget *parent, Project *project, const QString &id) {
    const Project::Node *node = project->node(id);
    if (!node) return;
    const Project::Analysis info = project->analysisOf(id);
    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *title = new QLineEdit(node->title, body);
    auto *owner = new QLineEdit(node->owner, body);
    QComboBox *milestone = nullptr;
    const bool milestoneEditable = node->kind == QLatin1String("task") && info.leaf;
    auto field = [&](QVBoxLayout *layout, const QString &label, QWidget *widget) {
        auto *caption = new QLabel(label, body);
        caption->setBuddy(widget);
        layout->addWidget(caption);
        layout->addWidget(widget);
    };
    auto dateField = [&](QVBoxLayout *layout, const QString &label, const QDate &date) {
        auto *input = new DateField(label, date, body);
        field(layout, label, input);
        return input;
    };
    field(form, QStringLiteral("名称"), title);
    field(form, QStringLiteral("跟进人"), owner);
    auto *range = new QHBoxLayout;
    auto *startColumn = new QVBoxLayout;
    auto *endColumn = new QVBoxLayout;
    range->addLayout(startColumn, 1);
    range->addLayout(endColumn, 1);
    form->addLayout(range);
    auto *startDate = dateField(startColumn, QStringLiteral("起始日期"), node->startDate);
    auto *endDate = dateField(endColumn, QStringLiteral("终止日期"), node->endDate);
    auto *original = dateField(form, QStringLiteral("原定截止日"), node->originalDue);
    auto *follow = dateField(form, QStringLiteral("下次跟进日"), node->followUp);
    if (milestoneEditable) {
        milestone = new QComboBox(body);
        milestone->addItem(QStringLiteral("无归属"), QString());
        for (const QString &candidate : project->listIds(QStringLiteral("all"))) {
            const Project::Node *item = project->node(candidate);
            if (item->kind == QLatin1String("milestone"))
                milestone->addItem(item->title + QStringLiteral(" · ") + project->planName(item->planId), item->id);
        }
        const int index = milestone->findData(node->milestoneId);
        milestone->setCurrentIndex(index < 0 ? 0 : index);
        field(form, QStringLiteral("所属里程碑"), milestone);
    }
    auto *notes = new QPlainTextEdit(node->notes, body);
    notes->setMinimumHeight(72);
    field(form, QStringLiteral("备注"), notes);
    const QString milestoneId = node->milestoneId;
    const DialogParts parts = formDialog(parent, QStringLiteral("编辑节点"), body, QStringLiteral("保存修改"), true);
    title->setFocus();
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, [=] {
        Project::Edit edit;
        edit.title = title->text();
        edit.owner = owner->text();
        edit.notes = notes->toPlainText();
        edit.originalDue = original->date();
        edit.startDate = startDate->date();
        edit.endDate = endDate->date();
        edit.followUp = follow->date();
        edit.milestoneEditable = milestoneEditable;
        edit.milestoneId = milestone ? milestone->currentData().toString() : milestoneId;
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

void removeDependencyDialog(QWidget *parent, Project *project, const QString &from, const QString &to) {
    const auto label = [project](const QString &source, const QString &target) {
        return QStringLiteral("%1 → %2").arg(project->node(source)->title, project->node(target)->title);
    };
    QVector<QPair<QString, QString>> edges;
    if (from.isEmpty()) {
        for (const auto &source : project->listIds(QStringLiteral("all"))) {
            for (const auto &target : project->successors(source)) edges.append(qMakePair(source, target));
        }
    } else if (project->successors(from).contains(to)) {
        edges.append(qMakePair(from, to));
    }
    if (edges.isEmpty()) {
        QMessageBox::information(parent, QStringLiteral("删除依赖"), QStringLiteral("没有可删除的依赖。"));
        return;
    }

    auto *body = new QWidget;
    auto *form = new QVBoxLayout(body);
    auto *prompt = new QLabel(body);
    prompt->setTextFormat(Qt::PlainText);
    prompt->setWordWrap(true);
    form->addWidget(prompt);
    QComboBox *selection = nullptr;
    if (from.isEmpty()) {
        selection = new QComboBox(body);
        for (const auto &edge : edges) selection->addItem(label(edge.first, edge.second));
        prompt->setText(QStringLiteral("选择要删除的依赖。"));
        prompt->setBuddy(selection);
        form->addWidget(selection);
    } else {
        prompt->setText(QStringLiteral("确认删除依赖「%1」？").arg(label(from, to)));
    }
    const DialogParts parts = formDialog(parent, QStringLiteral("删除依赖"), body, QStringLiteral("确认删除"), false);
    QObject::connect(parts.accept, &QPushButton::clicked, parts.dialog, [=] {
        const auto &edge = edges.at(selection ? selection->currentIndex() : 0);
        QString error;
        if (project->removeEdge(edge.first, edge.second, &error)) parts.dialog->accept();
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
