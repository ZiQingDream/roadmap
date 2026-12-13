#pragma once

#include <roadmap/types.hpp>

#include <QJsonObject>

namespace historycodec {

QJsonObject encode(const roadmap::History &event);
std::optional<roadmap::History> decode(const QJsonObject &event, const QString &task);

}  // namespace historycodec
