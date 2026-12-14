#pragma once

#include "presenter.hpp"
#include "theme.hpp"

#include <QWidget>

class DateField : public QWidget {
public:
    DateField(const QString &label, const QDate &date, QWidget *parent);
    QDate date() const;
    void setDate(const QDate &date);

private:
    class QDateEdit *edit_;
    QPushButton *toggle_;
    bool active_ = false;
};

QString createPlanDialog(QWidget *parent, WorkbenchPresenter *project);
bool confirmMoveSplit(QWidget *parent, const WorkbenchPresenter &project, const QString &target, const QString &moving, std::string &confirmation, QString &error);
QString createNodeDialog(QWidget *parent, WorkbenchPresenter *project, const QString &kind, const QString &parentId,
                         const QPointF &position);
enum class SearchTarget { Canvas, TaskList };
struct SearchResult {
    QString id;
    SearchTarget target;
};
SearchResult searchNodesDialog(QWidget *parent, WorkbenchPresenter *project, SearchTarget defaultTarget);
void dependencyDialog(QWidget *parent, WorkbenchPresenter *project, const QString &target = {});
void removeDependencyDialog(QWidget *parent, WorkbenchPresenter *project, const QString &from = {}, const QString &to = {});
void followDialog(QWidget *parent, WorkbenchPresenter *project, const QString &id);
bool riskDialog(QWidget *parent, WorkbenchPresenter *project, const QString &id, const std::vector<roadmap::Source> &blockers);
