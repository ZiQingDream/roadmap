#pragma once

#include "project.hpp"
#include "theme.hpp"

#include <QWidget>

QString createPlanDialog(QWidget *parent, Project *project);
void createNodeDialog(QWidget *parent, Project *project, const QString &kind, const QString &parentId,
                      const QPointF &position);
QString searchNodesDialog(QWidget *parent, Project *project);
void editNodeDialog(QWidget *parent, Project *project, const QString &id);
void dependencyDialog(QWidget *parent, Project *project);
void removeDependencyDialog(QWidget *parent, Project *project, const QString &from = {}, const QString &to = {});
void followDialog(QWidget *parent, Project *project, const QString &id);
void riskDialog(QWidget *parent, Project *project, const QString &id, const QStringList &blockers);
