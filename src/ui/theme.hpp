#pragma once

#include <QApplication>
#include <QColor>
#include <QDate>
#include <QFont>
#include <QIcon>
#include <QPushButton>
#include <QString>

struct Theme {
    bool dark = false;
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
    QColor dot;
    QColor disabledBg;
    QColor disabledText;
    QColor shadow;

    static Theme light();
    static Theme darkTheme();

    QString styleSheet() const;
    void apply(QApplication *app) const;
};

enum class SketchIcon {
    Brand, Canvas, List, Gantt, Search, Plus, Minus, Folder, Page, Grid, Moon, Sun,
    Link, Align, Diamond, Task, Arrow, Back, External, Fold, Focus, Fit, Edit, Alert,
    Clock, Close, Reset, More
};

class QPainter;
class QProgressBar;

void drawSketchIcon(QPainter &painter, SketchIcon icon, const QRectF &rect, const QColor &color);
QIcon sketchIcon(SketchIcon icon, const QColor &color);
QProgressBar *makeProgressBar(QWidget *parent = nullptr);
QFont displayFont(qreal pointSize, bool handwritten = false);
QFont numberFont(qreal pointSize);
QColor statusInk(const QString &status, const Theme &theme);
QFont appFont(qreal pointSize, int weight = -1);
QPushButton *makeButton(const QString &text, const QString &role, QWidget *parent = nullptr);
QString dateText(const QDate &date);
QString dateRangeText(const QDate &start, const QDate &end);
QString shortDateText(const QDate &date);
QString shortDateRangeText(const QDate &start, const QDate &end);
