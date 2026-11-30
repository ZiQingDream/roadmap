#pragma once

#include "project.hpp"
#include "theme.hpp"

#include <QHash>
#include <QWidget>

class FollowPanel : public QWidget {
    Q_OBJECT
public:
    explicit FollowPanel(Project *project, QWidget *parent = nullptr);
    void setTheme(const Theme &theme);
    void sync();

signals:
    void openRequested(const QString &id);
    void recordRequested(const QString &id);

private:
    Project *project_;
    Theme theme_;
    class QVBoxLayout *layout_ = nullptr;
    int scroll_ = 0;
};

class DetailPanel : public QWidget {
    Q_OBJECT
public:
    explicit DetailPanel(Project *project, QWidget *parent = nullptr);
    void setTheme(const Theme &theme);
    void setReadOnly(bool readOnly);
    void sync(bool resetScroll);

signals:
    void locateRequested(const QString &id);
    void openPlanRequested(const QString &id);
    void editRequested(const QString &id);
    void followRequested(const QString &id);
    void confirmRequested(const QString &id);
    void statusRequested(const QString &id, const QString &status);
    void metricsRequested(const QString &id);
    void selectRequested(const QString &id);
    void closed();

private:
    Project *project_;
    Theme theme_;
    bool readOnly_ = false;
    class QScrollArea *scroll_ = nullptr;
};

class MetricsPanel : public QWidget {
    Q_OBJECT
public:
    explicit MetricsPanel(Project *project, QWidget *parent = nullptr);
    void setTheme(const Theme &theme);
    void followScope(const QString &scope, bool resetPin = false);
    void showMilestone(const QString &id);
    void sync();

private:
    Project *project_;
    Theme theme_;
    QString scope_;
    bool pinnedMilestone_ = false;
    class QComboBox *range_ = nullptr;
    class QVBoxLayout *body_ = nullptr;
};

class TaskListPanel : public QWidget {
    Q_OBJECT
public:
    explicit TaskListPanel(Project *project, QWidget *parent = nullptr);
    void sync();
    void updateSelection();

signals:
    void openRequested(const QString &id);
    void editRequested(const QString &id);

private:
    Project *project_;
    class QTableWidget *table_ = nullptr;
    bool guard_ = false;
};

class TimelinePanel : public QWidget {
    Q_OBJECT
public:
    explicit TimelinePanel(Project *project, QWidget *parent = nullptr);
    void setTheme(const Theme &theme);
    void sync();

signals:
    void openRequested(const QString &id);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    struct Row { QString id; QRectF labelArea; QRectF markerArea; };
    QRect plot() const;

    Project *project_;
    Theme theme_;
    bool original_ = false;
    bool fitPending_ = true;
    qreal zoom_ = 1;
    QPoint origin_;
    QString filter_;
    QVector<Row> rows_;
    class QComboBox *filterBox_ = nullptr;
    class QPushButton *currentButton_ = nullptr;
    class QPushButton *originalButton_ = nullptr;
};
