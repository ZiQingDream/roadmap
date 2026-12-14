#include "shortcuteditor.hpp"
#include "theme.hpp"

#include <QDialog>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
class Capture : public QDialog {
public:
    explicit Capture(QWidget *parent) : QDialog(parent) {
        setWindowTitle("录入快捷键");
        auto *box = new QVBoxLayout(this);
        help = new QLabel("按功能键或含 Ctrl、Alt、Meta 的组合键。Esc 取消。", this);
        box->addWidget(help);
        setMinimumSize(460, 88);
    }
    QString resultKey;
private:
    QLabel *help;
    bool event(QEvent *event) override {
        if (event->type() == QEvent::ShortcutOverride) {
            event->accept();
            return true;
        }
        if (event->type() != QEvent::KeyPress) return QDialog::event(event);
        const auto *press = static_cast<QKeyEvent *>(event);
        if (press->key() == Qt::Key_Escape) { reject(); return true; }
        if (press->isAutoRepeat() || (press->key() >= Qt::Key_Shift && press->key() <= Qt::Key_Alt)) return true;
        QKeySequence sequence(int(press->modifiers()) | press->key());
        if (!Shortcuts::valid(sequence)) {
            help->setText("该键保留或无效。请换一个组合键，或按 Esc 取消。");
            return true;
        }
        resultKey = Shortcuts::portable(sequence);
        accept();
        return true;
    }
};

QString describe(const Shortcuts::Conflict &conflict) {
    return QStringLiteral("%1 同时用于「%2」和「%3」").arg(conflict.key,
        Shortcuts::name(conflict.first), Shortcuts::name(conflict.second));
}
}

ShortcutEditor::ShortcutEditor(const QJsonObject &keys, QWidget *parent) : QWidget(parent), custom_(keys) {
    auto *layout = new QVBoxLayout(this);
    search_ = new QLineEdit(this);
    search_->setObjectName("shortcutSearch");
    search_->setPlaceholderText("搜索命令或按键");
    search_->setClearButtonEnabled(true);
    layout->addWidget(search_);
    table_ = new QTableWidget(Shortcuts::catalog().size(), 4, this);
    table_->setObjectName("shortcutTable");
    table_->setHorizontalHeaderLabels({"命令", "主键位", "备用键位", "来源"});
    table_->verticalHeader()->hide();
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table_->verticalHeader()->setDefaultSectionSize(qMax(34, fontMetrics().height() + 10));
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(table_);
    message_ = new QLabel(this);
    message_->setWordWrap(true);
    layout->addWidget(message_);
    auto *tools = new QHBoxLayout;
    layout->addLayout(tools);
    auto button = [&](const QString &label, auto action) {
        auto *b = makeButton(label, "secondary", this);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, action);
        tools->addWidget(b);
        return b;
    };
    button("录入主键", [this] { change(0, false); });
    button("清除主键", [this] { change(0, true); });
    button("录入备用", [this] { change(1, false); });
    button("清除备用", [this] { change(1, true); });
    button("恢复单项", [this] {
        auto id = selected();
        if (id.isEmpty()) return;
        auto candidate = custom_;
        candidate.remove(id);
        propose(id, candidate);
    });
    transfer_ = button("转给当前命令", [this] {
        Shortcuts::transfer(custom_, selected());
        render();
    });
    connect(search_, &QLineEdit::textChanged, this, &ShortcutEditor::filter);
    connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int, int col) { change(col == 2, false); });
    render();
    table_->setCurrentCell(0, 0);
}

QString ShortcutEditor::selected() const {
    const int row = table_->currentRow();
    return row < 0 || table_->isRowHidden(row) ? QString() : Shortcuts::catalog().at(row).id;
}

void ShortcutEditor::filter() {
    int first = -1;
    for (int row = 0; row < table_->rowCount(); ++row) {
        bool found = false;
        for (int col = 0; col < 3; ++col)
            found |= table_->item(row, col)->text().contains(search_->text().trimmed(), Qt::CaseInsensitive);
        table_->setRowHidden(row, !found);
        if (found && first < 0) first = row;
    }
    if (selected().isEmpty()) table_->setCurrentCell(first, 0);
}

void ShortcutEditor::render() {
    const auto bindings = Shortcuts::resolve(custom_);
    int row = 0;
    for (const auto &cmd : Shortcuts::catalog()) {
        auto keys = bindings.keys.value(cmd.id);
        QString source = !custom_.contains(cmd.id) ? "默认" :
            keys == Shortcuts::Pair{} ? "已清空" : "自定义";
        int col = 0;
        for (const auto &text : {cmd.name, keys[0], keys[1], source}) {
            auto *item = new QTableWidgetItem(text.isEmpty() ? QStringLiteral("—") : text);
            item->setToolTip(item->text());
            table_->setItem(row, col++, item);
        }
        ++row;
    }
    transfer_->setVisible(!bindings.conflicts.isEmpty());
    message_->setText(bindings.conflicts.isEmpty() ? "双击键位可重新录入。清除后保留为空，恢复单项将跟随默认值。" :
                      describe(bindings.conflicts.first()));
    filter();
}

void ShortcutEditor::rebase(const QJsonObject &merged) {
    custom_ = merged;
    search_->clear();
    render();
}

void ShortcutEditor::reset() {
    for (const auto &cmd : Shortcuts::catalog()) custom_.remove(cmd.id);
    search_->clear();
    render();
}

void ShortcutEditor::change(int column, bool clear) {
    const auto id = selected();
    if (id.isEmpty()) return;
    auto pair = Shortcuts::resolve(custom_).keys.value(id);
    if (clear) pair[column].clear();
    else {
        Capture capture(this);
        if (capture.exec() != QDialog::Accepted) return;
        pair[column] = capture.resultKey;
    }
    auto candidate = custom_;
    Shortcuts::assign(candidate, id, pair);
    propose(id, candidate);
}

void ShortcutEditor::propose(const QString &id, QJsonObject candidate) {
    QStringList problems;
    const auto bindings = Shortcuts::resolve(candidate);
    for (const auto &conflict : bindings.conflicts) {
        if (conflict.first != id && conflict.second != id) continue;
        if (conflict.first == conflict.second) {
            message_->setText("主键位与备用键位不能相同，已保留原绑定。");
            return;
        }
        problems << describe(conflict);
    }
    if (!problems.isEmpty()) {
        QDialog box(this);
        box.setWindowTitle("快捷键已占用");
        auto *layout = new QVBoxLayout(&box);
        auto *message = new QLabel(problems.join("\n"), &box);
        message->setTextFormat(Qt::PlainText);
        layout->addWidget(message);
        auto *buttons = new QDialogButtonBox(&box);
        auto *keep = buttons->addButton("保留原绑定", QDialogButtonBox::RejectRole);
        buttons->addButton("转给当前命令", QDialogButtonBox::AcceptRole);
        layout->addWidget(buttons);
        keep->setDefault(true);
        keep->setFocus();
        connect(buttons, &QDialogButtonBox::accepted, &box, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &box, &QDialog::reject);
        box.adjustSize();
        if (box.exec() != QDialog::Accepted) return;
        Shortcuts::transfer(candidate, id);
    }
    custom_ = candidate;
    render();
}
