#pragma once

#include <QString>
#include <string>

class QWidget;
class WorkbenchPresenter;

QString chooseMoveTarget(QWidget *parent, WorkbenchPresenter *project, const QString &id, std::string &confirmation);
