#pragma once

#include "Model.h"

#include <QDialog>
#include <QWidget>

class ProjectStore;
class QListWidget;
class QListWidgetItem;
class QElapsedTimer;
class QTimer;

// 转场效果预览（循环播放）
class TransitionPreviewDialog : public QDialog
{
    Q_OBJECT
public:
    TransitionPreviewDialog(const GalTransitionSpec &spec, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    GalTransitionSpec m_spec;
    QElapsedTimer *m_clock = nullptr;
    QTimer *m_timer = nullptr;
};

// 转场库面板
class TransitionsPanel : public QWidget
{
    Q_OBJECT
public:
    explicit TransitionsPanel(ProjectStore *store, QWidget *parent = nullptr);

    void refresh();
    void previewCurrent();

signals:
    void transitionsChanged();

private:
    GalTransition *findTransition(const QString &id);
    GalTransitionSpec specFor(const QString &ref);
    void createTransition();
    void editCurrent();
    void duplicateCurrent();
    void deleteCurrent();

    ProjectStore *m_store;
    QListWidget *m_list;
    QString m_currentRef;
};
