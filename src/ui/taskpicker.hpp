#pragma once

#include <QString>

class QWidget;
class Project;

QString chooseMoveTarget(QWidget *parent, Project *project, const QString &id);
