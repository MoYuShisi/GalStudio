#pragma once

#include <QKeySequence>
#include <QMainWindow>
#include <QString>
#include <QVector>

#include <functional>

class ProjectStore;
class StageCanvas;
class ScenesPanel;
class AssetsPanel;
class LayersPanel;
class StoryPanel;
class TimelinePanel;
class PropertiesPanel;
class FlowPanel;
class TransitionsPanel;
class ToolsPanel;
class TtsService;
class QAction;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QComboBox;
class QTabWidget;
class QMediaPlayer;
class QAudioOutput;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow();
    void openFile(const QString &path);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildUi();
    void buildMenus();
    void buildToolbar();
    void buildDocks();
    void buildStatusBar();
    void connectSignals();

    QAction *makeAction(const QString &text, const QKeySequence &shortcut,
                        const std::function<void()> &fn);
    void updateWindowTitle();
    void updateStatus();
    void setCurrentScene(const QString &sceneId);
    void refreshPanels();
    void refreshComponents();

    void newProject();
    void openProject();
    void openSample();
    bool saveProject();
    bool saveProjectAs();
    void exportGame();
    void openSceneSettings();
    void openSceneSettingsFor(const QString &sceneId);
    void insertAssetDialog(const QString &type);
    void openImageEdit(const QString &assetId);
    void openTts(const QString &text, const QString &speaker, int lineIndex);
    void showCommandPalette();
    void showShortcutsHelp();
    void showProjectInfo();
    bool confirmDiscardChanges();
    bool promptSaveOnClose();

    ProjectStore *m_store = nullptr;
    StageCanvas *m_canvas = nullptr;
    ScenesPanel *m_scenes = nullptr;
    AssetsPanel *m_assets = nullptr;
    LayersPanel *m_layers = nullptr;
    StoryPanel *m_story = nullptr;
    TimelinePanel *m_timeline = nullptr;
    PropertiesPanel *m_properties = nullptr;
    FlowPanel *m_flow = nullptr;
    TransitionsPanel *m_transitions = nullptr;
    ToolsPanel *m_tools = nullptr;
    QListWidget *m_components = nullptr;
    QTabWidget *m_bottomTabs = nullptr;
    QComboBox *m_zoomCombo = nullptr;

    QAction *m_undoAct = nullptr;
    QAction *m_redoAct = nullptr;
    QAction *m_saveAct = nullptr;
    QAction *m_previewAct = nullptr;
    QAction *m_gridAct = nullptr;
    QAction *m_snapAct = nullptr;

    QLabel *m_statusScene = nullptr;
    QLabel *m_statusSelection = nullptr;
    QLabel *m_statusZoom = nullptr;

    TtsService *m_tts = nullptr;
    QMediaPlayer *m_audioPreview = nullptr;
    QAudioOutput *m_audioPreviewOut = nullptr;
    QString m_playingAsset;

    QString m_sceneId;
    bool m_syncing = false;
};
