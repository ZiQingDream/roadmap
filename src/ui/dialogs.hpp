#pragma once

#include "project.hpp"
#include "theme.hpp"

#include <QWidget>

void editNodeDialog(QWidget *parent, Project *project, const QString &id);
void dependencyDialog(QWidget *parent, Project *project);
void followDialog(QWidget *parent, Project *project, const QString &id);
void riskDialog(QWidget *parent, Project *project, const QString &id, const QStringList &blockers);
