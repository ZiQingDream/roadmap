#pragma once

#include "project.hpp"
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

QString createPlanDialog(QWidget *parent, Project *project);
bool confirmMoveSplit(QWidget *parent, const Project &project, const QString &target, const QString &moving);
QString createNodeDialog(QWidget *parent, Project *project, const QString &kind, const QString &parentId,
                         const QPointF &position);
enum class SearchTarget { Canvas, TaskList };
struct SearchResult {
    QString id;
    SearchTarget target;
};
SearchResult searchNodesDialog(QWidget *parent, Project *project, SearchTarget defaultTarget);
void dependencyDialog(QWidget *parent, Project *project, const QString &target = {});
void removeDependencyDialog(QWidget *parent, Project *project, const QString &from = {}, const QString &to = {});
void followDialog(QWidget *parent, Project *project, const QString &id);
bool riskDialog(QWidget *parent, Project *project, const QString &id, const QStringList &blockers);
