#pragma once

#include "presenter.hpp"
#include "theme.hpp"
#include "preferences.hpp"
#include "shortcuts.hpp"

#include <QMainWindow>
#include <QTransform>

class GraphView;
enum class MoveTarget;
class FollowPanel;
class DetailPanel;
class MetricsPanel;
class TaskListPanel;
class TimelinePanel;
class QLabel;
class QStackedWidget;
class QButtonGroup;
class QActionGroup;
class QDockWidget;
class QPushButton;
class QProgressBar;
class QStatusBar;
class QVBoxLayout;

class ThemeHook : public QWidget {
    Q_OBJECT

public:
    explicit ThemeHook(QWidget *parent = nullptr) : QWidget(parent) {}
    virtual void apply(const Theme &theme) = 0;
};

class MainWindow : public QMainWindow, private WorkbenchPresenter::Editor {
    Q_OBJECT

public:
    explicit MainWindow(WorkbenchPresenter::InitialContent content = WorkbenchPresenter::InitialContent::Empty, QWidget *parent = nullptr,
                        const QString &preferencePath = {});
    void setPage(int index);
    void openScope(const QString &scope);

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    static constexpr int TaskListPage = 1;
    PreferenceStore store_;
    Preferences preferences_;
    QMap<QString, QAction *> commands_;
    Shortcuts::Bindings bindings_;
    QPushButton *searchButton_ = nullptr;
    QPushButton *fitButton_ = nullptr;
    void openSettings(bool shortcuts = false);
    void changeTheme(bool dark);
    void applyPreferences(const Preferences &preferences);
    void updateShortcuts();
    void updateCreation();
    void buildToolbar();
    void buildDocks();
    void rebuildPlanButtons();
    void showMetrics();
    void revealMetrics();
    void applyTheme(const Theme &theme);
    void refreshChrome();
    void refreshStatus();
    void refreshDetailActions();
    void fitDockWidths();
    void locate(const QString &id);
    void locateInList(const QString &id);
    void openSearch();
    bool resolveDraft() { return project_.resolveDraft(*this); }
    bool hasDraft() const override;
    WorkbenchPresenter::Decision askAboutDraft() override;
    bool submitDraft() override;
    void discardDraft() override;
    WorkbenchPresenter::Decision askAboutProject() override;
    void createTask(const QString &kind, const QString &parent, const QPointF &point);
    void showListMenu(const QString &id, const QPoint &position);
    void setMilestone(const QString &id, bool marked);
    void recordFollow(const QString &id);
    void moveTask(const QString &id, MoveTarget action);
    void inspect(const QString &id, bool focusName = false);
    void navigate(const QString &canvas);
    void refreshPath();
    void visitHistory(bool forward);
    void createPlan();
    void openCanvas();
    bool saveCanvas(bool choosePath) override;
    void exportCanvas();

    struct CanvasLocation {
        QString canvas;
        int page;
        WorkbenchPresenter::Selection selection;
        QTransform transform;
        QPointF center;
        QStringList highlight;
    };
    CanvasLocation currentLocation() const;
    void rememberLocation();
    QVector<CanvasLocation> canvasHistory_;
    QVector<CanvasLocation> forwardHistory_;
    QStringList ancestors_;
    QPushButton *forwardButton_ = nullptr;
    QPushButton *upButton_ = nullptr;
    QPushButton *addChild_ = nullptr;

    WorkbenchPresenter project_;
    Theme theme_ = Theme::light();
    GraphView *graph_ = nullptr;
    FollowPanel *follow_ = nullptr;
    DetailPanel *detail_ = nullptr;
    MetricsPanel *metrics_ = nullptr;
    TaskListPanel *list_ = nullptr;
    TimelinePanel *timeline_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    QWidget *emptyPage_ = nullptr;
    QDockWidget *planDock_ = nullptr;
    QDockWidget *followDock_ = nullptr;
    QDockWidget *detailDock_ = nullptr;
    QDockWidget *metricsDock_ = nullptr;
    QLabel *projectTitle_ = nullptr;
    QLabel *pageTitle_ = nullptr;
    QLabel *pageLabel_ = nullptr;
    QLabel *progressTitle_ = nullptr;
    QLabel *progressValue_ = nullptr;
    QLabel *observationDate_ = nullptr;
    QProgressBar *progressBar_ = nullptr;
    QStatusBar *status_ = nullptr;
    QAction *lightAction_ = nullptr;
    QAction *darkAction_ = nullptr;
    QAction *resetAction_ = nullptr;
    QAction *createPlanAction_ = nullptr;
    QAction *createTaskAction_ = nullptr;
    QAction *createMilestoneAction_ = nullptr;
    QAction *exportAction_ = nullptr;
    QActionGroup *editActions_ = nullptr;
    QPushButton *createButton_ = nullptr;
    QPushButton *themeButton_ = nullptr;
    QPushButton *followDockButton_ = nullptr;
    QWidget *graphActions_ = nullptr;
    QPushButton *zoomButton_ = nullptr;
    QPushButton *backButton_ = nullptr;
    ThemeHook *brand_ = nullptr;
    ThemeHook *legend_ = nullptr;
    QButtonGroup *pages_ = nullptr;
    QButtonGroup *plans_ = nullptr;
    QVBoxLayout *planLayout_ = nullptr;
    void restoreDocks(const QByteArray &state);
    void captureDocks();
    void initializeLayouts();
    bool persistLayouts();
    QByteArray defaultDocks_, initialGeometry_, entryDocks_;
    QMap<int, QByteArray> viewDocks_, changedDocks_;
    bool restoring_ = false;
    bool laidOut_ = false;
    bool compact_ = false;
    int page_ = 0;
};
