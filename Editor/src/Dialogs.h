#pragma once

#include "Model.h"

#include <QString>

class QWidget;
class ProjectStore;

// 通用对话框
namespace GalDialogs {

QString pickAsset(QWidget *parent, ProjectStore *store, const QString &type,
                  const QString &currentId, const QString &title);

bool editText(QWidget *parent, QString &text, const QString &title);

bool editChoices(QWidget *parent, ProjectStore *store, QVector<GalChoice> &choices);

bool editScene(QWidget *parent, ProjectStore *store, GalScene &scene);

bool editLineDetail(QWidget *parent, ProjectStore *store, GalLine &line, int index);

bool editTransition(QWidget *parent, const GalTransition &input, GalTransition &output);

} // namespace GalDialogs
