#include "shortcuts.hpp"

#include <QJsonArray>
#include <QSet>

namespace Shortcuts {
QString portable(const QKeySequence &sequence) {
    return sequence.toString(QKeySequence::PortableText);
}

bool valid(const QKeySequence &sequence) {
    if (sequence.count() != 1) return false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const int combined = sequence[0].toCombined();
#else
    const int combined = sequence[0];
#endif
    const int key = combined & ~int(Qt::KeyboardModifierMask);
    const int mods = combined & int(Qt::KeyboardModifierMask);
    if (!key || key == Qt::Key_unknown || key == Qt::Key_Escape || key == Qt::Key_Menu ||
        key == Qt::Key_Tab || key == Qt::Key_Backtab || key == Qt::Key_Return || key == Qt::Key_Enter ||
        (key >= Qt::Key_Shift && key <= Qt::Key_Alt) || (key == Qt::Key_F10 && mods == Qt::SHIFT)) return false;
    return (key >= Qt::Key_F1 && key <= Qt::Key_F35) || (mods & (Qt::CTRL | Qt::ALT | Qt::META));
}

const QVector<Command> &catalog() {
    static const auto commands = [] {
        auto redo = portable(QKeySequence::Redo);
        QString alternate = QStringLiteral("Ctrl+Y");
        if (redo == alternate) {
            alternate.clear();
            for (const auto &key : QKeySequence::keyBindings(QKeySequence::Redo))
                if (valid(key) && portable(key) != redo) { alternate = portable(key); break; }
        }
        return QVector<Command>{
            {"open", "打开画布", {portable(QKeySequence::Open), {}}},
            {"save", "保存画布", {portable(QKeySequence::Save), {}}},
            {"saveAs", "画布另存为", {"Ctrl+Shift+S", {}}},
            {"plan", "新建计划", {}},
            {"task", "新建任务", {}, Canvas | List},
            {"milestone", "新建里程碑", {}, Canvas | List},
            {"undo", "撤销", {portable(QKeySequence::Undo), {}}, Canvas | List},
            {"redo", "重做", {redo, alternate}, Canvas | List},
            {"edit", "编辑任务", {"F2", {}}, Canvas | List},
            {"search", "搜索", {portable(QKeySequence::Find), {}}},
            {"back", "后退", {"Alt+Left", {}}},
            {"forward", "前进", {"Alt+Right", {}}},
            {"locate", "定位当前任务", {"Ctrl+L", {}}},
            {"canvas", "画布", {"Ctrl+1", {}}},
            {"list", "任务清单", {"Ctrl+2", {}}},
            {"gantt", "甘特图", {"Ctrl+3", {}}},
            {"fit", "适配全部", {"Ctrl+0", {}}, Canvas},
            {"focus", "切换焦点", {"F6", {}}},
            {"settings", "打开设置", {"Ctrl+,", {}}}
        };
    }();
    return commands;
}

QString name(const QString &id) {
    for (const auto &cmd : catalog()) if (cmd.id == id) return cmd.name;
    return id;
}

QString Bindings::label(const QString &id) const {
    QStringList parts;
    for (const auto &key : keys.value(id))
        if (!key.isEmpty()) parts << QKeySequence::fromString(key).toString(QKeySequence::NativeText);
    return parts.join(" / ");
}

QString Bindings::hint(const QString &id, const QString &text) const {
    const auto keysText = label(id);
    return keysText.isEmpty() ? text : text + QStringLiteral("（%1）").arg(keysText);
}

Bindings resolve(const QJsonObject &custom, bool recover, const QVector<Command> &commands) {
    Bindings result;
    QSet<QString> explicitKeys;
    struct Slot { QString id; int scope; };
    QMap<QString, QVector<Slot>> owners;
    for (const auto &cmd : commands) {
        auto pair = cmd.defaults;
        auto array = custom.value(cmd.id).toArray();
        bool ok = array.size() == 2;
        for (int i = 0; i < 2 && ok; ++i) {
            auto raw = array.at(i).toString();
            const auto key = QKeySequence::fromString(raw, QKeySequence::PortableText);
            ok = array.at(i).isString() && (raw.isEmpty() || (valid(key) && portable(key) == raw));
        }
        if (ok) {
            pair = {array.at(0).toString(), array.at(1).toString()};
            explicitKeys.insert(cmd.id);
        }
        result.keys[cmd.id] = pair;
        for (const auto &key : pair) {
            if (key.isEmpty()) continue;
            auto &previous = owners[key];
            for (const auto &slot : previous)
                if (slot.scope & cmd.scope)
                    result.conflicts.append(Conflict{slot.id, cmd.id, key, slot.scope & cmd.scope});
            previous.append(Slot{cmd.id, cmd.scope});
        }
    }
    if (recover) {
        for (const auto &conflict : result.conflicts) {
            const auto disable = [&](const QString &id, const QString &other) {
                if (explicitKeys.contains(id) && !explicitKeys.contains(other)) return;
                for (auto &slot : result.keys[id]) if (slot == conflict.key) slot.clear();
                result.suspended << name(id) + " " + conflict.key;
            };
            disable(conflict.first, conflict.second);
            disable(conflict.second, conflict.first);
        }
        result.suspended.removeDuplicates();
    }
    return result;
}

void assign(QJsonObject &custom, const QString &id, const Pair &keys) {
    custom[id] = QJsonArray{keys[0], keys[1]};
}

void transfer(QJsonObject &custom, const QString &id) {
    auto bindings = resolve(custom);
    for (const auto &conflict : bindings.conflicts) {
        if (conflict.first != id && conflict.second != id) continue;
        const auto other = conflict.first == id ? conflict.second : conflict.first;
        if (other == id) continue;
        auto &pair = bindings.keys[other];
        for (auto &slot : pair) if (slot == conflict.key) slot.clear();
        assign(custom, other, pair);
    }
}
}
