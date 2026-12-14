#pragma once
#include "shortcuts.hpp"

#include "presenter.hpp"
#include "theme.hpp"

#include <QHash>
#include <QWidget>

class FollowPanel : public QWidget {
    Q_OBJECT
public:
    explicit FollowPanel(WorkbenchPresenter *project, QWidget *parent = nullptr);
    void setTheme(const Theme &theme);
    void setReadOnly(bool readOnly);
    void sync();
    void updateSelection();

signals:
    void openRequested(const QString &id);
    void recordRequested(const QString &id);

private:
    WorkbenchPresenter *project_;
    Theme theme_;
    bool readOnly_ = false;
    class QVBoxLayout *layout_ = nullptr;
    class QScrollArea *scroll_ = nullptr;
};

class DetailPanel : public QWidget {
    Q_OBJECT
public:
    explicit DetailPanel(WorkbenchPresenter *project, QWidget *parent = nullptr);
    void setTheme(const Theme &theme);
    void setReadOnly(bool readOnly);
    void sync(bool resetScroll);
    bool hasDraft() const;
    bool submit();
    void discard();
    void focusName();

signals:
    void parentRequested();
    void locateInListRequested(const QString &id);
    void locateRequested(const QString &id);
    void enterRequested(const QString &id);
    void followRequested(const QString &id);
    void subtaskRequested(const QString &id);
    void addDependencyRequested(const QString &id);
    void removeDependencyRequested(const QString &from, const QString &to);
    void selectRequested(const QString &id);

private:
    void showRelations(class QVBoxLayout *layout, const WorkbenchPresenter::Analysis &info);
    void showHistory(class QVBoxLayout *layout, const WorkbenchPresenter::Node &node);

    WorkbenchPresenter *project_;
    Theme theme_;
    bool readOnly_ = false;
    class QScrollArea *scroll_ = nullptr;
    class QLabel *kind_ = nullptr;
    class QLabel *title_ = nullptr;
    class QLabel *plan_ = nullptr;
    class QWidget *parentRow_ = nullptr;
    class ParentTaskLink *parentLink_ = nullptr;
    class QLabel *badges_ = nullptr;
    class QTabBar *tabs_ = nullptr;
    class TaskForm *form_ = nullptr;
    class QLabel *error_ = nullptr;
    class QVBoxLayout *page_ = nullptr;
    class QWidget *actions_ = nullptr;
    QPushButton *create_ = nullptr;
    QPushButton *record_ = nullptr;
    class QWidget *buttons_ = nullptr;
    QString lastNode_;
};

class MetricsPanel : public QWidget {
    Q_OBJECT
public:
    explicit MetricsPanel(WorkbenchPresenter *project, QWidget *parent = nullptr);
    void setTheme(const Theme &theme);
    void followScope(const QString &scope, bool resetPin = false);
    void sync();

private:
    WorkbenchPresenter *project_;
    Theme theme_;
    QString scope_;
    class QComboBox *range_ = nullptr;
    class QVBoxLayout *body_ = nullptr;
};

class TaskListPanel : public QWidget {
    Q_OBJECT
public:
    explicit TaskListPanel(WorkbenchPresenter *project, QWidget *parent = nullptr);
    QString scope() const;
    void setBindings(const Shortcuts::Bindings &bindings);
    WorkbenchPresenter::ListMoveState moveState(const QString &id, const QString &target) const;
    const WorkbenchPresenter::ListFolds &listFolds() const { return collapsedByPlan_; }
    void restoreListFolds(WorkbenchPresenter::ListFolds folds);
    void setTheme(const Theme &theme);
    void sync();
    void updateSelection();
    void reveal(const QString &id);
    void setBranchCollapsed(const QString &id, bool collapsed);
    bool matchesMilestoneFilter(const QString &id) const;

signals:
    void openRequested(const QString &id);
    void editRequested(const QString &id);
    void scopeChanged();
    void menuRequested(const QString &id, const QPoint &globalPosition);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QSet<QString> ancestorsInScope(const QString &id, const QString &parent) const;
    QSet<QString> &collapsedTasks();
    QStringList matchingChildren(const WorkbenchPresenter::Analysis &info) const;
    void toggleTask(const QString &id);

    WorkbenchPresenter *project_;
    Theme theme_ = Theme::light();
    class TaskFilter *filter_ = nullptr;
    QList<class QShortcut *> editShortcuts_;
    class QTableWidget *table_ = nullptr;
    WorkbenchPresenter::ListFolds collapsedByPlan_;
    QSet<QString> filteredCollapsed_;
    QSet<QString> milestonePathIds_;
    bool scrollToMovedTask_ = false;
    int minimumNameWidth_ = 0;
    bool guard_ = false;
};

class TimelinePanel : public QWidget {
    Q_OBJECT
public:
    explicit TimelinePanel(WorkbenchPresenter *project, QWidget *parent = nullptr);
    void setTheme(const Theme &theme);
    void sync();

signals:
    void openRequested(const QString &id);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool event(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    struct Row { QString id; QRectF labelArea; QRectF markerArea; };
    QRect plot() const;

    WorkbenchPresenter *project_;
    Theme theme_;
    bool original_ = false;
    bool fitPending_ = true;
    qreal zoom_ = 1;
    QPoint origin_;
    QString displayedScope_;
    QVector<Row> rows_;
    class TaskFilter *filter_ = nullptr;
    class QPushButton *currentButton_ = nullptr;
    class QPushButton *originalButton_ = nullptr;
};
