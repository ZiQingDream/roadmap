#pragma once

#include <roadmap/snapshots.hpp>
#include <QDate>
#include <QStringList>
#include <QVector>

QString historyText(const roadmap::History &entry);

struct FollowRow {
    QString id;
    roadmap::FollowUpGroup group;
    QStringList reasons;
    QDate date;
};
QVector<FollowRow> displayFollowUps(const std::vector<roadmap::FollowUp> &items);
