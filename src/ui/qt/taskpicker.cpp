#include "taskpicker.hpp"

#include "dialogs.hpp"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

// Stable IDs are the only values passed to the model. Paths can change or be identical.
class TaskTree : public QWidget {
public:
    TaskTree(WorkbenchPresenter *project, const QString &label, QWidget *parent, const QString &moving = {})
        : QWidget(parent), project_(project), moving_(moving) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *caption = new QLabel(label, this);
        caption->setFont(appFont(11, QFont::Medium));
        auto *search = new QLineEdit(this);
        search->setPlaceholderText(QStringLiteral("搜索名称、跟进人或备注"));
        search->setClearButtonEnabled(true);
        caption->setBuddy(search);
        tree_ = new QTreeWidget(this);
        tree_->setHeaderHidden(true);
        tree_->setAccessibleName(label);
        tree_->setMinimumSize(290, 240);
        tree_->setIndentation(16);
        tree_->setExpandsOnDoubleClick(false);
        preview_ = new QLabel(this);
        preview_->setTextFormat(Qt::PlainText);
        preview_->setWordWrap(true);
        preview_->setMinimumHeight(50);
        preview_->setProperty("role", "muted");
        layout->addWidget(caption);
        layout->addWidget(search);
        layout->addWidget(tree_, 1);
        layout->addWidget(preview_);
        connect(search, &QLineEdit::textChanged, this, &TaskTree::populate);
        connect(tree_, &QTreeWidget::currentItemChanged, this, [this] {
            const auto selected = id();
            const auto *node = project_->node(selected);
            QString description = project_->path(selected);
            if (node) description += QStringLiteral("\n%1 · %2").arg(project_->statusLabel(selected),
                node->owner.isEmpty() ? QStringLiteral("未指定跟进人") : node->owner);
            preview_->setText(description);
        });
        populate({});
    }

    QString id() const {
        const auto *item = tree_->currentItem();
        return item && !item->isDisabled() ? item->data(0, Qt::UserRole).toString() : QString();
    }

    void select(const QString &id) { tree_->setCurrentItem(items_.value(id)); }
    QTreeWidget *tree() const { return tree_; }

private:
    void populate(const QString &text) {
        tree_->clear();
        items_.clear();
        const bool searching = !text.trimmed().isEmpty();
        const auto plan = project_->scope();
        const auto ids = searching ? project_->search(text) : project_->listIds(plan);
        auto add = [this](const QString &id, const QString &title) {
            auto *item = new QTreeWidgetItem(QStringList{title});
            item->setData(0, Qt::UserRole, id);
            item->setToolTip(0, project_->path(id));
            items_.insert(id, item);
            return item;
        };
        if (!moving_.isEmpty() && (!searching || project_->scopeTitle().contains(text.trimmed(), Qt::CaseInsensitive))) {
            tree_->addTopLevelItem(add(plan, project_->scopeTitle() + QStringLiteral("（计划顶层）")));
        }
        for (const auto &id : ids)
            add(id, searching ? project_->path(id) : project_->node(id)->title);

        // Moves may put a task under a later entry in storage order.
        for (const auto &id : ids) {
            auto *item = items_.value(id);
            auto *parent = searching ? nullptr : items_.value(project_->canvasOf(id));
            if (parent) parent->addChild(item);
            else tree_->addTopLevelItem(item);
        }
        if (!moving_.isEmpty()) {
            for (const auto &id : ids) {
                for (QString ancestor = id; !ancestor.isEmpty(); ancestor = project_->canvasOf(ancestor)) {
                    if (ancestor != moving_) continue;
                    items_.value(id)->setDisabled(true);
                    break;
                }
            }
        }
        tree_->expandAll();
        if (searching && !ids.isEmpty()) select(ids.first());
    }

    WorkbenchPresenter *project_;
    QString moving_;
    QTreeWidget *tree_;
    QLabel *preview_;
    QHash<QString, QTreeWidgetItem *> items_;
};

class PickerDialog : public QDialog {
public:
    PickerDialog(QWidget *parent, const QString &title, const QString &action) : QDialog(parent) {
        setWindowTitle(title);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(18, 16, 18, 16);
        fields = new QHBoxLayout;
        fields->setSpacing(14);
        layout->addLayout(fields, 1);
        error = new QLabel(this);
        error->setObjectName(QStringLiteral("formError"));
        error->setTextFormat(Qt::PlainText);
        error->setWordWrap(true);
        error->hide();
        layout->addWidget(error);
        buttons = new QDialogButtonBox(this);
        confirm = makeButton(action, QStringLiteral("primary"), buttons);
        buttons->addButton(confirm, QDialogButtonBox::AcceptRole);
        buttons->addButton(makeButton(QStringLiteral("取消"), QStringLiteral("quiet"), buttons),
                           QDialogButtonBox::RejectRole);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        confirm->setDefault(true);
        layout->addWidget(buttons);
    }

    void finish(bool ok, const QString &message) {
        if (ok) accept();
        else {
            error->setText(message);
            error->show();
        }
    }

    QHBoxLayout *fields;
    QDialogButtonBox *buttons;
    QPushButton *confirm;
    QLabel *error;
};

}  // namespace

SearchResult searchNodesDialog(QWidget *parent, WorkbenchPresenter *project, SearchTarget defaultTarget) {
    const auto list = QStringLiteral("在清单中定位");
    const auto canvas = QStringLiteral("在图中定位");
    const bool fromList = defaultTarget == SearchTarget::TaskList;
    PickerDialog dialog(parent, QStringLiteral("搜索任务"), fromList ? list : canvas);
    auto *selector = new TaskTree(project, QStringLiteral("当前计划 · %1").arg(project->scopeTitle()), &dialog);
    dialog.fields->addWidget(selector);
    auto *alternate = makeButton(fromList ? canvas : list, QStringLiteral("secondary"), dialog.buttons);
    dialog.buttons->addButton(alternate, QDialogButtonBox::ActionRole);
    SearchResult result{{}, defaultTarget};
    const auto choose = [&](SearchTarget target) {
        result = {selector->id(), target};
        dialog.finish(!result.id.isEmpty(), QStringLiteral("请选择有效的目标。"));
    };
    QObject::connect(dialog.confirm, &QPushButton::clicked, &dialog, [&] { choose(defaultTarget); });
    QObject::connect(alternate, &QPushButton::clicked, &dialog, [&] {
        choose(fromList ? SearchTarget::Canvas : SearchTarget::TaskList);
    });
    QObject::connect(selector->tree(), &QTreeWidget::itemDoubleClicked, dialog.confirm, &QPushButton::click);
    dialog.resize(510, 510);
    if (dialog.exec() != QDialog::Accepted) result.id.clear();
    return result;
}

QString chooseMoveTarget(QWidget *parent, WorkbenchPresenter *project, const QString &id, std::string &confirmation) {
    PickerDialog dialog(parent, QStringLiteral("移动到"), QStringLiteral("确认移动"));
    auto *selector = new TaskTree(project, QStringLiteral("将「%1」移至").arg(project->node(id)->title), &dialog, id);
    dialog.fields->addWidget(selector);
    QObject::connect(dialog.confirm, &QPushButton::clicked, &dialog, [&] {
        QString error;
        if (!confirmMoveSplit(&dialog, *project, selector->id(), id, confirmation, error)) {
            if (error.isEmpty()) dialog.reject();
            else dialog.finish(false, error);
            return;
        }
        dialog.finish(!selector->id().isEmpty(), QStringLiteral("请选择有效的目标。"));
    });
    dialog.resize(510, 510);
    return dialog.exec() == QDialog::Accepted ? selector->id() : QString();
}

void dependencyDialog(QWidget *parent, WorkbenchPresenter *project, const QString &target) {
    PickerDialog dialog(parent, QStringLiteral("新增依赖"), QStringLiteral("添加依赖"));
    auto *from = new TaskTree(project, QStringLiteral("前置任务"), &dialog);
    auto *to = new TaskTree(project, QStringLiteral("后续任务"), &dialog);
    dialog.fields->addWidget(from);
    dialog.fields->addWidget(to);
    to->select(target.isEmpty() ? project->selectedId() : target);
    to->setEnabled(target.isEmpty());
    QObject::connect(dialog.confirm, &QPushButton::clicked, &dialog, [&] {
        QString error;
        if (from->id().isEmpty() || to->id().isEmpty()) {
            dialog.finish(false, QStringLiteral("请选择前置任务和后续任务。"));
            return;
        }
        const bool ok = project->addEdge(from->id(), to->id(), &error);
        dialog.finish(ok, error);
    });
    dialog.resize(800, 520);
    dialog.exec();
}

void removeDependencyDialog(QWidget *parent, WorkbenchPresenter *project, const QString &from, const QString &to) {
    PickerDialog dialog(parent, QStringLiteral("删除依赖"), QStringLiteral("删除依赖"));
    auto *edges = new QComboBox(&dialog);
    for (const auto &source : project->listIds(project->scope())) {
        if (!from.isEmpty() && from != source) continue;
        for (const auto &target : project->successors(source)) {
            if (!to.isEmpty() && to != target) continue;
            edges->addItem(project->path(source) + QStringLiteral(" → ") + project->path(target),
                           QStringList{source, target});
        }
    }
    if (!edges->count()) {
        edges->addItem(QStringLiteral("当前计划没有可删除的依赖"));
        dialog.confirm->setEnabled(false);
    }
    dialog.fields->addWidget(edges);
    QObject::connect(dialog.confirm, &QPushButton::clicked, &dialog, [&] {
        const auto pair = edges->currentData().toStringList();
        QString error;
        const bool ok = project->removeEdge(pair.first(), pair.last(), &error);
        dialog.finish(ok, error);
    });
    dialog.resize(550, 130);
    dialog.exec();
}
