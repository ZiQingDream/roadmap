#include "historytext.hpp"
#include "theme.hpp"

namespace {
using namespace roadmap;

QString text(const std::string &value) { return QString::fromStdString(value); }
QDate day(Date value) { return {value.year, value.month, value.day}; }

QString format(const HistoryValue &value) {
    if (const auto *p = std::get_if<Location>(&value)) return text(p->path);
    if (const auto *s = std::get_if<std::string>(&value)) return text(*s);
    if (const auto *d = std::get_if<Date>(&value)) return dateText(day(*d));
    if (const auto *s = std::get_if<Status>(&value)) {
        if (*s == Status::Done) return QStringLiteral("已完成");
        if (*s == Status::Doing) return QStringLiteral("进行中");
        return QStringLiteral("未开始");
    }
    return QStringLiteral("—");
}

QString description(const History &entry) {
    using E = HistoryType;
    const auto before = format(entry.before);
    const auto after = format(entry.after);
    const auto changed = [&](const QString &label) {
        return QStringLiteral("%1从 %2 改为 %3").arg(label, before, after);
    };
    switch (entry.type) {
    case E::Created: return QStringLiteral("新建节点「%1」于「%2」").arg(text(entry.text), after);
    case E::Archived: return QStringLiteral("归档新建节点");
    case E::Restored: return QStringLiteral("恢复新建节点");
    case E::Moved: return QStringLiteral("从「%1」移至「%2」").arg(before, after);
    case E::Split: return QStringLiteral("拆分为子任务，状态改为自动汇总（%1 → %2）").arg(before, after);
    case E::BecameLeaf: return QStringLiteral("已无子任务，状态为%1").arg(after);
    case E::TitleChanged: return QStringLiteral("名称从「%1」改为「%2」").arg(before, after);
    case E::OwnerChanged:
        return QStringLiteral("跟进人从「%1」改为「%2」").arg(before.isEmpty() ? QStringLiteral("未分配") : before,
                                                          after.isEmpty() ? QStringLiteral("未分配") : after);
    case E::NotesChanged: return QStringLiteral("修改备注");
    case E::MilestoneChanged:
        return std::get<bool>(entry.after) ? QStringLiteral("标记为里程碑") : QStringLiteral("取消里程碑标记");
    case E::OriginalDueChanged: return changed(QStringLiteral("原定截止日"));
    case E::StartDateChanged: return changed(QStringLiteral("起始日期"));
    case E::EndDateChanged: return changed(QStringLiteral("终止日期"));
    case E::FollowUpChanged:
        return std::holds_alternative<std::monostate>(entry.after) ? QStringLiteral("下次跟进暂不安排")
                                                                 : changed(QStringLiteral("下次跟进日"));
    case E::StatusChanged: {
        const auto action = entry.derived ? QStringLiteral("自动汇总") :
                            std::get<Status>(entry.after) == Status::Done ? QStringLiteral("完成任务") :
                            std::get<Status>(entry.before) == Status::Done ? QStringLiteral("重开任务") : QStringLiteral("状态变更");
        return QStringLiteral("%1（%2 → %3）").arg(action, before, after);
    }
    case E::RiskAccepted:
    case E::RiskChanged: {
        QStringList sources;
        for (const auto &source : entry.sources) {
            if (source.source.declaredOn == entry.task)
                sources << QStringLiteral("自身前置「%1」").arg(text(source.prerequisitePath));
            else
                sources << QStringLiteral("前置「%1」继承自「%2」").arg(text(source.prerequisitePath), text(source.declaredOnPath));
        }
        const auto action = entry.type == E::RiskAccepted ? QStringLiteral("风险完成") : QStringLiteral("风险来源变更");
        return action + QStringLiteral("，") + sources.join(QStringLiteral("，"));
    }
    case E::RiskCleared: return QStringLiteral("风险标记解除");
    case E::DependencyAdded:
    case E::DependencyRemoved:
        return QStringLiteral("%1：%2 → %3").arg(entry.type == E::DependencyAdded ? QStringLiteral("新增依赖") : QStringLiteral("删除依赖"),
                                                text(entry.fromTitle), text(entry.toTitle));
    case E::FollowUpRecorded: return QStringLiteral("记录跟进：%1").arg(text(entry.text));
    case E::EffortRecorded:
        return QStringLiteral("投入 %1 天（%2）").arg(QString::number(entry.effort->days, 'f', 1), dateText(day(entry.effort->date)));
    }
    return {};
}

QString group(FollowUpGroup g) {
    if (g == FollowUpGroup::Overdue) return QStringLiteral("已逾期");
    if (g == FollowUpGroup::Today) return QStringLiteral("今日");
    return QStringLiteral("即将到期");
}

QString reason(FollowUpReason r) {
    using R = FollowUpReason;
    switch (r) {
    case R::Overdue: return QStringLiteral("截止逾期");
    case R::DueToday: return QStringLiteral("今日截止");
    case R::DueSoon: return QStringLiteral("即将截止");
    case R::Missed: return QStringLiteral("漏跟进");
    case R::FollowUpToday: return QStringLiteral("今日跟进");
    case R::FollowUpSoon: return QStringLiteral("即将跟进");
    }
    return {};
}
}  // namespace

QString historyText(const roadmap::History &entry) {
    const auto value = description(entry);
    switch (entry.replay) {
    case roadmap::Replay::Undo: return QStringLiteral("撤销 · ") + value;
    case roadmap::Replay::Redo: return QStringLiteral("重做 · ") + value;
    default: return value;
    }
}

QVector<FollowRow> displayFollowUps(const std::vector<roadmap::FollowUp> &items) {
    QVector<FollowRow> rows;
    rows.reserve(static_cast<int>(items.size()));
    for (const auto &item : items) {
        FollowRow row{text(item.id.value), group(item.group), {}, day(item.date)};
        for (auto r : item.reasons) row.reasons << reason(r);
        rows.push_back(std::move(row));
    }
    return rows;
}
