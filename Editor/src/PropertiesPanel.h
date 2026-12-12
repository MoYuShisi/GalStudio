#pragma once

#include "Model.h"

#include <QWidget>

class ProjectStore;
class QVBoxLayout;

// 右侧属性面板：未选中显示工程设置，单选显示元素属性，多选显示对齐工具
class PropertiesPanel : public QWidget
{
    Q_OBJECT
public:
    explicit PropertiesPanel(ProjectStore *store, QWidget *parent = nullptr);

    void setScene(const QString &sceneId);
    void setSelection(const QVector<QString> &ids);
    void refresh();

signals:
    void changed();
    void sceneStructureChanged();
    void requestTimeline();
    void requestImageEdit(const QString &assetId);
    void requestAlign(const QString &mode);

private:
    void buildProjectUi();
    void buildElementUi(GalElement &e);
    void buildMultiUi();
    void clearBody();
    void addGroup(const QString &title);

    ProjectStore *m_store;
    QString m_sceneId;
    QVector<QString> m_selection;
    QWidget *m_body = nullptr;
    QVBoxLayout *m_bodyLayout = nullptr;
    class QFormLayout *m_currentForm = nullptr;
    bool m_updating = false;
};
