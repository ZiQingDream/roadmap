#pragma once

#include "shortcuts.hpp"
#include <QWidget>

class QLineEdit;
class QTableWidget;
class QLabel;
class QPushButton;

class ShortcutEditor : public QWidget {
public:
    ShortcutEditor(const QJsonObject &keys, QWidget *parent);
    QJsonObject value() const { return custom_; }
    void rebase(const QJsonObject &merged);
    void reset();
private:
    void render();
    void filter();
    void change(int column, bool clear);
    void propose(const QString &id, QJsonObject candidate);
    QString selected() const;
    QLineEdit *search_;
    QTableWidget *table_;
    QLabel *message_;
    QPushButton *transfer_;
    QJsonObject custom_;
};
