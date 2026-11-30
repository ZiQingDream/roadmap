#pragma once

#include <QApplication>
#include <QColor>
#include <QDate>
#include <QFont>
#include <QPushButton>
#include <QString>

struct Theme {
    bool dark = false;
    QColor canvas;
    QColor surface;
    QColor sidebar;
    QColor text;
    QColor muted;
    QColor hairline;
    QColor outline;
    QColor interactive;
    QColor interactiveHover;
    QColor soft;
    QColor onInteractive;
    QColor success;
    QColor successSoft;
    QColor warning;
    QColor warningSoft;
    QColor danger;
    QColor dangerSoft;
    QColor link;
    QColor cross;
    QColor focus;
    QColor conflict;
    QColor reference;
    QColor zone;
    QColor zoneAlt;
    QColor zoneText;
    QColor zoneTextAlt;
    QColor dot;
    QColor disabledBg;
    QColor disabledText;

    static Theme light();
    static Theme darkTheme();

    QString styleSheet() const;
    void apply(QApplication *app) const;
};

QFont appFont(qreal pointSize, int weight = -1);
QPushButton *makeButton(const QString &text, const QString &role, QWidget *parent = nullptr);
QString dateText(const QDate &date);
QString dateRangeText(const QDate &start, const QDate &end);
