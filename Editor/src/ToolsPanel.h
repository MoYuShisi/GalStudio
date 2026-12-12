#pragma once

#include <QWidget>

class ProjectStore;
class StageCanvas;
class StoryPanel;
class QComboBox;
class QButtonGroup;
class QToolButton;

// 右侧「工具」面板：绘图工具、画笔参数、素材插入、音频绑定、动画与保存
class ToolsPanel : public QWidget
{
    Q_OBJECT
public:
    ToolsPanel(ProjectStore *store, StageCanvas *canvas, StoryPanel *story,
               QWidget *parent = nullptr);

    void setScene(const QString &sceneId);
    void refreshAudio();

signals:
    void requestInsert(const QString &type);
    void requestTts();
    void requestTimeline();
    void requestComponentLibrary();
    void requestSaveProject();
    void sceneEdited();
    void componentsChanged();

private:
    void bindBgm();
    void bindLine(bool sfx);
    void saveComponent();
    void exportScenePng();

    ProjectStore *m_store;
    StageCanvas *m_canvas;
    StoryPanel *m_story;
    QString m_sceneId;
    QComboBox *m_audioCombo = nullptr;
    QButtonGroup *m_toolGroup = nullptr;
};
