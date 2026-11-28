#pragma once

#include <QMouseEvent>
#include <QWheelEvent>
#include <QtGlobal>

inline QPoint eventPos(const QMouseEvent *event) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->position().toPoint();
#else
    return event->pos();
#endif
}

inline QPoint eventPos(const QWheelEvent *event) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    return event->position().toPoint();
#else
    return event->pos();
#endif
}
