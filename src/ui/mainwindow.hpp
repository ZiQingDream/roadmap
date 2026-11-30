#pragma once

#include "project.hpp"
#include "theme.hpp"

#include <QJsonObject>
#include <QMainWindow>
#include <QTransform>

class GraphView;
class FollowPanel;
class DetailPanel;
class MetricsPanel;
class TaskListPanel;
class TimelinePanel;
class QLabel;
class QStackedWidget;
class QButtonGroup;
class QDockWidget;
class QPushButton;
class QVBoxLayout;

class ThemeHook : public QWidget {
    Q_OBJECT

public:
    explicit ThemeHook(QWidget *parent = nullptr) : QWidget(parent) {}
    virtual void apply(const Theme &theme) = 0;
};

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    void setPage(int index);
    void openScope(const QString &scope);

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void buildToolbar();
    void buildDocks();
    void rebuildPlanButtons();
    void applyTheme(const Theme &theme);
    void refreshChrome();
    void refreshStatus();
    void locate(const QString &id, bool switchPlan);
    void openSearch();
    void returnToCanvas();
    void openCanvas();
    bool saveCanvas(bool choosePath);
    void exportCanvas();
    bool confirmSaveChanges();

    struct CanvasLocation {
        QString scope;
        QString id;
        QTransform transform;
        QPointF center;
        QStringList highlight;
    };
    QVector<CanvasLocation> canvasHistory_;

    Project project_;
    QString canvasPath_;
    QJsonObject savedProject_;
    Theme theme_ = Theme::light();
    GraphView *graph_ = nullptr;
    FollowPanel *follow_ = nullptr;
    DetailPanel *detail_ = nullptr;
    MetricsPanel *metrics_ = nullptr;
    TaskListPanel *list_ = nullptr;
    TimelinePanel *timeline_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    QDockWidget *planDock_ = nullptr;
    QDockWidget *followDock_ = nullptr;
    QDockWidget *detailDock_ = nullptr;
    QDockWidget *metricsDock_ = nullptr;
    QLabel *projectTitle_ = nullptr;
    QLabel *scopeLabel_ = nullptr;
    QLabel *pageTitle_ = nullptr;
    QPushButton *zoomButton_ = nullptr;
    QPushButton *backButton_ = nullptr;
    ThemeHook *brand_ = nullptr;
    ThemeHook *legend_ = nullptr;
    QButtonGroup *pages_ = nullptr;
    QButtonGroup *plans_ = nullptr;
    QVBoxLayout *planLayout_ = nullptr;
    QByteArray defaultDocks_;
    bool laidOut_ = false;
    int page_ = 0;
};
