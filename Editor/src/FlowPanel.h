#pragma once

#include "Model.h"

#include <QWidget>

class ProjectStore;
class QGraphicsScene;
class QGraphicsView;
class QLabel;

// 节点流程：场景作为节点，next / 跳转 / 分支作为连线
class FlowPanel : public QWidget
{
    Q_OBJECT
public:
    explicit FlowPanel(ProjectStore *store, QWidget *parent = nullptr);

    void setCurrentScene(const QString &sceneId);
    void refresh();

    // 供节点项调用
    void activateScene(const QString &sceneId);
    void openSceneSettings(const QString &sceneId);
    void showSceneMenu(const QString &sceneId, const QPoint &globalPos);
    void commitNodePosition(const QString &sceneId, const QPointF &pos);
    void beginNodeDrag();

signals:
    void sceneActivated(const QString &sceneId);
    void sceneSettingsRequested(const QString &sceneId);
    void sceneListModified();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void rebuild();
    void autoLayout();
    void fitView();
    QPointF autoPositionFor(int index, int &col, int &row) const;

    ProjectStore *m_store;
    QGraphicsScene *m_scene = nullptr;
    QGraphicsView *m_view = nullptr;
    QLabel *m_hint = nullptr;
    QString m_currentScene;
    bool m_dragSnapshot = false;
};
