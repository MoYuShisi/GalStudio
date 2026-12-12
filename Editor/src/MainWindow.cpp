#include "MainWindow.h"

#include "Canvas.h"
#include "Dialogs.h"
#include "Exporter.h"
#include "FlowPanel.h"
#include "Icons.h"
#include "ImageTools.h"
#include "Panels.h"
#include "PreviewWindow.h"
#include "ProjectStore.h"
#include "PropertiesPanel.h"
#include "Theme.h"
#include "TimelinePanel.h"
#include "ToolsPanel.h"
#include "TransitionsPanel.h"
#include "Tts.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QAudioOutput>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaPlayer>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#endif

namespace {

// Qt 的音频后端在部分机器上打不开默认输出设备（AUDCLNT_E_DEVICE_IN_USE），
// WAV 优先交给系统 PlaySound 播放，失败再退回 QMediaPlayer。
bool playAudioFile(const QString &path, QMediaPlayer *player)
{
#ifdef Q_OS_WIN
    if (PlaySoundW(reinterpret_cast<const wchar_t *>(path.utf16()), nullptr,
                   SND_FILENAME | SND_ASYNC | SND_NODEFAULT)) {
        if (player)
            player->stop();
        return true;
    }
#endif
    if (!player)
        return false;
    player->setSource(QUrl::fromLocalFile(path));
    player->play();
    return true;
}

void stopAudioFile(QMediaPlayer *player)
{
#ifdef Q_OS_WIN
    PlaySoundW(nullptr, nullptr, 0);
#endif
    if (player)
        player->stop();
}

QString settingsPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("settings.ini"));
}

void rememberProject(const QString &path)
{
    if (path.isEmpty())
        return;
    QSettings settings(settingsPath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("lastProject"), path);
    QStringList recent = settings.value(QStringLiteral("recentProjects")).toStringList();
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > 5)
        recent.removeLast();
    settings.setValue(QStringLiteral("recentProjects"), recent);
}

// 组件库列表：支持拖到画布指定位置插入
class ComponentListWidget : public QListWidget
{
public:
    explicit ComponentListWidget(QWidget *parent = nullptr) : QListWidget(parent)
    {
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
    }

protected:
    QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override
    {
        if (items.isEmpty())
            return nullptr;
        auto *mime = new QMimeData;
        mime->setData(QStringLiteral("application/x-galstudio-component"),
                      items.first()->data(Qt::UserRole).toString().toUtf8());
        return mime;
    }
};

QString rootDir()
{
    return QFileInfo(QCoreApplication::applicationDirPath()).absolutePath();
}

} // namespace

MainWindow::MainWindow()
{
    setWindowTitle(QStringLiteral("GalStudio"));
    setWindowIcon(QIcon(QDir(rootDir()).filePath(QStringLiteral("Resources/icon.png"))));
    setMinimumSize(1280, 800);

    m_store = new ProjectStore(this);
    m_store->reset(ProjectStore::createDefaultProject());

    m_tts = new TtsService(this);
    m_audioPreview = new QMediaPlayer(this);
    m_audioPreviewOut = new QAudioOutput(this);
    m_audioPreview->setAudioOutput(m_audioPreviewOut);
    m_audioPreviewOut->setVolume(0.9);

    buildUi();
    connectSignals();

    if (!m_store->project.scenes.isEmpty())
        setCurrentScene(m_store->project.scenes.first().id);
    m_canvas->zoomToFit();

    resize(1680, 1000);
    QSettings settings(settingsPath(), QSettings::IniFormat);
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    restoreState(settings.value(QStringLiteral("window/state")).toByteArray());
    {
        if (windowState() & Qt::WindowMaximized)
            showNormal();
        const int w = qBound(1000, width(), 1280);
        const int h = qBound(600, height(), 760);
        resize(w, h);
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            const QRect avail = screen->availableGeometry();
            move(avail.x() + qMax(0, (avail.width() - w) / 2),
                 avail.y() + qMax(0, (avail.height() - h) / 2));
        }
    }
    updateWindowTitle();
    updateStatus();

    QTimer::singleShot(0, this, [this] { m_canvas->zoomToFit(); });
    QTimer::singleShot(120, this, [this] {
        if (auto *tools = findChild<QDockWidget *>(QStringLiteral("dockTools")))
            tools->raise();
        m_canvas->zoomToFit();
    });
    QSettings startupSettings(settingsPath(), QSettings::IniFormat);
    const QString lastProject = startupSettings.value(QStringLiteral("lastProject")).toString();
    if (!lastProject.isEmpty() && QFileInfo::exists(lastProject))
        QTimer::singleShot(60, this, [this, lastProject] {
            openFile(lastProject);
            statusBar()->showMessage(
                QStringLiteral("已恢复上次打开的工程：%1（Ctrl+S 保存）").arg(lastProject), 8000);
        });
}

QAction *MainWindow::makeAction(const QString &text, const QKeySequence &shortcut,
                                const std::function<void()> &fn)
{
    auto *act = new QAction(text, this);
    if (!shortcut.isEmpty())
        act->setShortcut(shortcut);
    connect(act, &QAction::triggered, this, [fn] { fn(); });
    return act;
}

void MainWindow::buildUi()
{
    m_canvas = new StageCanvas(m_store, this);
    setCentralWidget(m_canvas);

    m_scenes = new ScenesPanel(m_store, this);
    m_assets = new AssetsPanel(m_store, this);
    m_layers = new LayersPanel(m_store, this);
    m_story = new StoryPanel(m_store, this);
    m_timeline = new TimelinePanel(m_store, this);
    m_properties = new PropertiesPanel(m_store, this);
    m_flow = new FlowPanel(m_store, this);
    m_transitions = new TransitionsPanel(m_store, this);
    m_tools = new ToolsPanel(m_store, m_canvas, m_story, this);

    buildDocks();
    buildMenus();
    buildToolbar();
    buildStatusBar();
}

void MainWindow::buildDocks()
{
    auto makeDock = [this](const QString &title, QWidget *w, const QString &name) {
        auto *dock = new QDockWidget(title, this);
        dock->setObjectName(name);
        dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable
                          | QDockWidget::DockWidgetClosable);
        dock->setWidget(w);
        return dock;
    };

    auto *scenesDock = makeDock(QStringLiteral("场景"), m_scenes, QStringLiteral("dockScenes"));
    scenesDock->setMinimumWidth(220);
    addDockWidget(Qt::LeftDockWidgetArea, scenesDock);

    auto *assetsDock = makeDock(QStringLiteral("素材库"), m_assets, QStringLiteral("dockAssets"));
    assetsDock->setMinimumWidth(220);
    splitDockWidget(scenesDock, assetsDock, Qt::Vertical);

    auto *propDock = makeDock(QStringLiteral("属性"), m_properties, QStringLiteral("dockProperties"));
    propDock->setMinimumWidth(290);
    addDockWidget(Qt::RightDockWidgetArea, propDock);

    auto *compWidget = new QWidget(this);
    auto *compLayout = new QVBoxLayout(compWidget);
    compLayout->setContentsMargins(4, 4, 4, 4);
    compLayout->setSpacing(4);
    m_components = new ComponentListWidget(compWidget);
    compLayout->addWidget(m_components, 1);
    auto *compHint = new QLabel(QStringLiteral("拖动组件到画布上的指定位置即可插入"), compWidget);
    compHint->setWordWrap(true);
    compHint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
    compLayout->addWidget(compHint);
    auto *compRow = new QHBoxLayout;
    compRow->setSpacing(3);
    auto *insertBtn = new QToolButton(compWidget);
    insertBtn->setText(QStringLiteral("插入组件"));
    auto *saveBtn = new QToolButton(compWidget);
    saveBtn->setText(QStringLiteral("保存所选"));
    auto *renameBtn = new QToolButton(compWidget);
    renameBtn->setText(QStringLiteral("重命名"));
    auto *delBtn = new QToolButton(compWidget);
    delBtn->setText(QStringLiteral("删除"));
    compRow->addWidget(insertBtn);
    compRow->addWidget(saveBtn);
    compRow->addWidget(renameBtn);
    compRow->addWidget(delBtn);
    compRow->addStretch(1);
    compLayout->addLayout(compRow);
    auto *compDock = makeDock(QStringLiteral("组件库"), compWidget, QStringLiteral("dockComponents"));
    addDockWidget(Qt::RightDockWidgetArea, compDock);
    tabifyDockWidget(propDock, compDock);

    auto *transDock = makeDock(QStringLiteral("转场库"), m_transitions,
                               QStringLiteral("dockTransitions"));
    addDockWidget(Qt::RightDockWidgetArea, transDock);
    tabifyDockWidget(propDock, transDock);

    auto *toolsDock = makeDock(QStringLiteral("工具"), m_tools, QStringLiteral("dockTools"));
    addDockWidget(Qt::RightDockWidgetArea, toolsDock);
    tabifyDockWidget(propDock, toolsDock);
    toolsDock->raise();

    auto *layersDock = makeDock(QStringLiteral("图层"), m_layers, QStringLiteral("dockLayers"));
    addDockWidget(Qt::RightDockWidgetArea, layersDock);
    splitDockWidget(propDock, layersDock, Qt::Vertical);

    m_bottomTabs = new QTabWidget(this);
    m_bottomTabs->addTab(m_story, QStringLiteral("剧情"));
    m_bottomTabs->addTab(m_timeline, QStringLiteral("关键帧"));
    m_bottomTabs->addTab(m_flow, QStringLiteral("流程"));
    auto *bottomDock = new QDockWidget(QStringLiteral("剧情 / 动画"), this);
    bottomDock->setObjectName(QStringLiteral("dockBottom"));
    bottomDock->setWidget(m_bottomTabs);
    addDockWidget(Qt::BottomDockWidgetArea, bottomDock);

    resizeDocks({scenesDock, assetsDock}, {300, 360}, Qt::Vertical);
    resizeDocks({propDock, layersDock}, {380, 200}, Qt::Vertical);
    resizeDocks({bottomDock}, {200}, Qt::Vertical);

    connect(insertBtn, &QToolButton::clicked, this, [this] {
        auto *item = m_components->currentItem();
        if (!item)
            return;
        m_canvas->insertComponent(item->data(Qt::UserRole).toString());
    });
    connect(saveBtn, &QToolButton::clicked, this, [this] {
        const auto sel = m_canvas->selection();
        if (sel.isEmpty()) {
            QMessageBox::information(this, QStringLiteral("组件库"),
                                     QStringLiteral("请先在画布上选择要保存为组件的元素。"));
            return;
        }
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("保存为组件"),
                                                   QStringLiteral("组件名称："), QLineEdit::Normal,
                                                   QStringLiteral("新组件"), &ok);
        if (!ok || name.trimmed().isEmpty())
            return;
        m_canvas->saveSelectionAsComponent(name.trimmed());
        refreshComponents();
    });
    connect(renameBtn, &QToolButton::clicked, this, [this] {
        auto *item = m_components->currentItem();
        if (!item)
            return;
        const QString id = item->data(Qt::UserRole).toString();
        for (GalComponent &c : m_store->project.components) {
            if (c.id == id) {
                bool ok = false;
                const QString name = QInputDialog::getText(this, QStringLiteral("重命名组件"),
                                                           QStringLiteral("名称："),
                                                           QLineEdit::Normal, c.name, &ok);
                if (ok && !name.trimmed().isEmpty()) {
                    m_store->pushUndo();
                    c.name = name.trimmed();
                    m_store->markModified();
                    refreshComponents();
                }
                break;
            }
        }
    });
    connect(delBtn, &QToolButton::clicked, this, [this] {
        auto *item = m_components->currentItem();
        if (!item)
            return;
        const QString id = item->data(Qt::UserRole).toString();
        if (QMessageBox::question(this, QStringLiteral("删除组件"),
                                  QStringLiteral("确定删除组件「%1」？").arg(item->text()))
            != QMessageBox::Yes)
            return;
        m_store->pushUndo();
        for (int i = 0; i < m_store->project.components.size(); ++i) {
            if (m_store->project.components[i].id == id) {
                m_store->project.components.removeAt(i);
                break;
            }
        }
        m_store->markModified();
        refreshComponents();
    });
    connect(m_components, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        m_canvas->insertComponent(item->data(Qt::UserRole).toString());
    });

    // 切到「流程」时自动加高底部面板
    connect(m_bottomTabs, &QTabWidget::currentChanged, this, [this](int) {
        auto *dock = findChild<QDockWidget *>(QStringLiteral("dockBottom"));
        if (!dock)
            return;
        const bool flow = m_bottomTabs->currentWidget() == m_flow;
        resizeDocks({dock}, {flow ? int(height() * 0.55) : 260}, Qt::Vertical);
    });

    refreshComponents();
}

void MainWindow::buildMenus()
{
    // 文件
    QMenu *fileMenu = menuBar()->addMenu(QStringLiteral("文件"));
    fileMenu->addAction(makeAction(QStringLiteral("新建工程"), QKeySequence::New,
                                   [this] { newProject(); }));
    fileMenu->addAction(makeAction(QStringLiteral("打开工程（.gal）…"), QKeySequence::Open,
                                   [this] { openProject(); }));
    fileMenu->addAction(makeAction(QStringLiteral("继续上次工程"), QKeySequence(), [this] {
        QSettings s(settingsPath(), QSettings::IniFormat);
        const QString p = s.value(QStringLiteral("lastProject")).toString();
        if (p.isEmpty() || !QFileInfo::exists(p)) {
            QMessageBox::information(this, QStringLiteral("继续上次工程"),
                                     QStringLiteral("还没有上次编辑的工程，请使用「打开工程」选择 .gal 文件。"));
            return;
        }
        openFile(p);
    }));
    fileMenu->addAction(makeAction(QStringLiteral("打开示例工程「星屑之夏」"), QKeySequence(),
                                   [this] { openSample(); }));
    QMenu *recentMenu = fileMenu->addMenu(QStringLiteral("最近工程"));
    connect(recentMenu, &QMenu::aboutToShow, this, [this, recentMenu] {
        recentMenu->clear();
        QSettings s(settingsPath(), QSettings::IniFormat);
        const QStringList list = s.value(QStringLiteral("recentProjects")).toStringList();
        if (list.isEmpty()) {
            QAction *empty = recentMenu->addAction(QStringLiteral("（暂无最近工程）"));
            empty->setEnabled(false);
            return;
        }
        for (const QString &path : list) {
            QAction *act = recentMenu->addAction(QFileInfo(path).fileName());
            act->setToolTip(path);
            connect(act, &QAction::triggered, this, [this, path] { openFile(path); });
        }
    });
    fileMenu->addSeparator();
    m_saveAct = makeAction(QStringLiteral("保存"), QKeySequence::Save, [this] { saveProject(); });
    fileMenu->addAction(m_saveAct);
    fileMenu->addAction(makeAction(QStringLiteral("另存为…"), QKeySequence::SaveAs,
                                   [this] { saveProjectAs(); }));
    fileMenu->addSeparator();
    fileMenu->addAction(makeAction(QStringLiteral("导入素材（图片/音频/视频/字体）…"),
                                   QKeySequence(QStringLiteral("Ctrl+I")),
                                   [this] { insertAssetDialog(QStringLiteral("image")); }));
    fileMenu->addSeparator();
    fileMenu->addAction(makeAction(QStringLiteral("导出游戏…"), QKeySequence(QStringLiteral("Ctrl+E")),
                                   [this] { exportGame(); }));
    fileMenu->addSeparator();
    fileMenu->addAction(makeAction(QStringLiteral("退出"), QKeySequence::Quit, [this] { close(); }));

    // 编辑
    QMenu *editMenu = menuBar()->addMenu(QStringLiteral("编辑"));
    m_undoAct = makeAction(QStringLiteral("撤销"), QKeySequence::Undo, [this] {
        m_store->undo();
        refreshPanels();
    });
    m_redoAct = makeAction(QStringLiteral("重做"), QKeySequence(QStringLiteral("Ctrl+Y")), [this] {
        m_store->redo();
        refreshPanels();
    });
    m_undoAct->setEnabled(false);
    m_redoAct->setEnabled(false);
    editMenu->addAction(m_undoAct);
    editMenu->addAction(m_redoAct);
    editMenu->addSeparator();
    editMenu->addAction(makeAction(QStringLiteral("剪切"), QKeySequence::Cut,
                                   [this] { m_canvas->cutSelection(); }));
    editMenu->addAction(makeAction(QStringLiteral("复制"), QKeySequence::Copy,
                                   [this] { m_canvas->copySelection(); }));
    editMenu->addAction(makeAction(QStringLiteral("粘贴"), QKeySequence::Paste,
                                   [this] { m_canvas->pasteClipboard(); }));
    editMenu->addAction(makeAction(QStringLiteral("再制"), QKeySequence(QStringLiteral("Ctrl+D")),
                                   [this] { m_canvas->duplicateSelection(); }));
    editMenu->addAction(makeAction(QStringLiteral("合并所选图层"),
                                   QKeySequence(QStringLiteral("Ctrl+M")),
                                   [this] { m_canvas->mergeSelection(); }));
    editMenu->addAction(makeAction(QStringLiteral("删除"), QKeySequence(QStringLiteral("Delete")),
                                   [this] { m_canvas->deleteSelection(); }));
    editMenu->addAction(makeAction(QStringLiteral("全选"), QKeySequence::SelectAll, [this] {
        QVector<QString> ids;
        if (GalScene *sc = m_store->project.scene(m_sceneId)) {
            for (const GalElement &e : sc->elements) {
                if (!e.locked)
                    ids.append(e.id);
            }
        }
        m_canvas->setSelection(ids);
    }));
    editMenu->addSeparator();
    QMenu *alignMenu = editMenu->addMenu(QStringLiteral("对齐"));
    const QList<QPair<QString, QString>> aligns = {
        {QStringLiteral("左对齐"), QStringLiteral("left")},
        {QStringLiteral("水平居中"), QStringLiteral("hcenter")},
        {QStringLiteral("右对齐"), QStringLiteral("right")},
        {QStringLiteral("顶对齐"), QStringLiteral("top")},
        {QStringLiteral("垂直居中"), QStringLiteral("vcenter")},
        {QStringLiteral("底对齐"), QStringLiteral("bottom")},
        {QStringLiteral("舞台水平居中"), QStringLiteral("stage-hcenter")},
        {QStringLiteral("舞台垂直居中"), QStringLiteral("stage-vcenter")}};
    for (const auto &a : aligns) {
        const QString mode = a.second;
        alignMenu->addAction(makeAction(a.first, QKeySequence(),
                                        [this, mode] { m_canvas->alignSelection(mode); }));
    }
    QMenu *layerMenu = editMenu->addMenu(QStringLiteral("层级"));
    layerMenu->addAction(makeAction(QStringLiteral("置于顶层"),
                                    QKeySequence(QStringLiteral("Ctrl+Shift+]")),
                                    [this] { m_canvas->bringToFront(); }));
    layerMenu->addAction(makeAction(QStringLiteral("上移一层"), QKeySequence(QStringLiteral("Ctrl+]")),
                                    [this] { m_canvas->bringForward(); }));
    layerMenu->addAction(makeAction(QStringLiteral("下移一层"),
                                    QKeySequence(QStringLiteral("Ctrl+[")),
                                    [this] { m_canvas->sendBackward(); }));
    layerMenu->addAction(makeAction(QStringLiteral("置于底层"),
                                    QKeySequence(QStringLiteral("Ctrl+Shift+[")),
                                    [this] { m_canvas->sendToBack(); }));
    editMenu->addSeparator();
    editMenu->addAction(makeAction(QStringLiteral("命令面板…"), QKeySequence(QStringLiteral("Ctrl+P")),
                                   [this] { showCommandPalette(); }));

    // 插入
    QMenu *insertMenu = menuBar()->addMenu(QStringLiteral("插入"));
    insertMenu->addAction(makeAction(QStringLiteral("文本"), QKeySequence(QStringLiteral("T")),
                                     [this] {
                                         m_canvas->addTextElement(
                                             QPointF(m_store->project.stageW / 2.0,
                                                     m_store->project.stageH / 2.0));
                                     }));
    insertMenu->addAction(makeAction(QStringLiteral("台词框"), QKeySequence(),
                                     [this] { m_canvas->addDialogueElement(QPointF(-1, -1)); }));
    insertMenu->addSeparator();
    insertMenu->addAction(makeAction(QStringLiteral("矩形"), QKeySequence(QStringLiteral("U")),
                                     [this] { m_canvas->addShapeElement(QStringLiteral("rect")); }));
    insertMenu->addAction(makeAction(QStringLiteral("椭圆"), QKeySequence(QStringLiteral("O")),
                                     [this] { m_canvas->addShapeElement(QStringLiteral("ellipse")); }));
    insertMenu->addAction(makeAction(QStringLiteral("直线"), QKeySequence(QStringLiteral("L")),
                                     [this] { m_canvas->addShapeElement(QStringLiteral("line")); }));
    insertMenu->addAction(makeAction(QStringLiteral("三角形"), QKeySequence(),
                                     [this] { m_canvas->addShapeElement(QStringLiteral("triangle")); }));
    insertMenu->addAction(makeAction(QStringLiteral("星形"), QKeySequence(),
                                     [this] { m_canvas->addShapeElement(QStringLiteral("star")); }));
    insertMenu->addSeparator();
    insertMenu->addAction(makeAction(QStringLiteral("图片素材…"), QKeySequence(),
                                     [this] { insertAssetDialog(QStringLiteral("image")); }));
    insertMenu->addAction(makeAction(QStringLiteral("视频素材…"), QKeySequence(),
                                     [this] { insertAssetDialog(QStringLiteral("video")); }));

    // 场景
    QMenu *sceneMenu = menuBar()->addMenu(QStringLiteral("场景"));
    sceneMenu->addAction(makeAction(QStringLiteral("场景设置…"),
                                    QKeySequence(QStringLiteral("Ctrl+Shift+B")),
                                    [this] { openSceneSettings(); }));
    sceneMenu->addAction(makeAction(QStringLiteral("节点流程"), QKeySequence(),
                                    [this] {
                                        m_bottomTabs->setCurrentWidget(m_flow);
                                        if (auto *dock = findChild<QDockWidget *>(QStringLiteral("dockBottom")))
                                            dock->raise();
                                    }));
    sceneMenu->addSeparator();
    sceneMenu->addAction(makeAction(QStringLiteral("设为标题画面"), QKeySequence(), [this] {
        m_store->pushUndo();
        m_store->project.titleSceneId = m_sceneId;
        m_store->markModified();
        m_scenes->refresh();
    }));
    sceneMenu->addAction(makeAction(QStringLiteral("设为开始场景"), QKeySequence(), [this] {
        m_store->pushUndo();
        m_store->project.startSceneId = m_sceneId;
        m_store->markModified();
        m_scenes->refresh();
    }));
    sceneMenu->addAction(makeAction(QStringLiteral("设为结尾画面"), QKeySequence(), [this] {
        m_store->pushUndo();
        m_store->project.endingSceneId = m_sceneId;
        m_store->markModified();
        m_scenes->refresh();
    }));
    sceneMenu->addSeparator();
    m_previewAct = makeAction(QStringLiteral("预览当前场景"), QKeySequence(QStringLiteral("F5")),
                              [this] {
                                  auto *win = new PreviewWindow(m_store, m_sceneId, this);
                                  win->show();
                              });
    sceneMenu->addAction(m_previewAct);

    // 动画
    QMenu *animMenu = menuBar()->addMenu(QStringLiteral("动画"));
    animMenu->addAction(makeAction(QStringLiteral("打开关键帧时间轴"), QKeySequence(), [this] {
        m_bottomTabs->setCurrentWidget(m_timeline);
        auto *dock = findChild<QDockWidget *>(QStringLiteral("dockBottom"));
        if (dock)
            dock->raise();
    }));
    animMenu->addAction(makeAction(QStringLiteral("转场库"), QKeySequence(), [this] {
        if (auto *dock = findChild<QDockWidget *>(QStringLiteral("dockTransitions")))
            dock->raise();
    }));
    animMenu->addAction(makeAction(QStringLiteral("选择工具"), QKeySequence(QStringLiteral("V")),
                                   [this] { m_canvas->setTool(StageCanvas::Select); }));
    animMenu->addAction(makeAction(QStringLiteral("画笔工具"), QKeySequence(QStringLiteral("B")),
                                   [this] { m_canvas->setTool(StageCanvas::Brush); }));

    // 音频
    QMenu *audioMenu = menuBar()->addMenu(QStringLiteral("音频"));
    audioMenu->addAction(makeAction(QStringLiteral("语音合成（Breeze TTS）…"),
                                    QKeySequence(QStringLiteral("Ctrl+Shift+V")), [this] {
                                        const int row = m_story->currentLine();
                                        QString text, speaker;
                                        if (GalScene *sc = m_store->project.scene(m_sceneId)) {
                                            if (row >= 0 && row < sc->lines.size()) {
                                                text = sc->lines[row].text;
                                                speaker = sc->lines[row].speaker;
                                            }
                                        }
                                        openTts(text, speaker, row);
                                    }));
    audioMenu->addAction(makeAction(QStringLiteral("导入音频素材…"), QKeySequence(), [this] {
        insertAssetDialog(QStringLiteral("audio"));
    }));
    audioMenu->addAction(makeAction(QStringLiteral("导入视频素材…"), QKeySequence(), [this] {
        insertAssetDialog(QStringLiteral("video"));
    }));

    // 视图
    QMenu *viewMenu = menuBar()->addMenu(QStringLiteral("视图"));
    viewMenu->addAction(makeAction(QStringLiteral("放大"), QKeySequence(QStringLiteral("Ctrl+=")),
                                   [this] { m_canvas->zoomBy(1.15); }));
    viewMenu->addAction(makeAction(QStringLiteral("缩小"), QKeySequence(QStringLiteral("Ctrl+-")),
                                   [this] { m_canvas->zoomBy(1.0 / 1.15); }));
    viewMenu->addAction(makeAction(QStringLiteral("适应窗口"),
                                   QKeySequence(QStringLiteral("Ctrl+0")),
                                   [this] { m_canvas->zoomToFit(); }));
    viewMenu->addAction(makeAction(QStringLiteral("实际大小 100%"),
                                   QKeySequence(QStringLiteral("Ctrl+1")),
                                   [this] { m_canvas->setZoom(1.0); }));
    viewMenu->addSeparator();
    m_gridAct = makeAction(QStringLiteral("显示网格"), QKeySequence(QStringLiteral("G")), [this] {
        m_canvas->setGridVisible(!m_canvas->gridVisible());
        m_gridAct->setChecked(m_canvas->gridVisible());
    });
    m_gridAct->setCheckable(true);
    viewMenu->addAction(m_gridAct);
    m_snapAct = makeAction(QStringLiteral("吸附对齐"), QKeySequence(QStringLiteral("S")), [this] {
        m_canvas->setSnapEnabled(!m_canvas->snapEnabled());
        m_snapAct->setChecked(m_canvas->snapEnabled());
    });
    m_snapAct->setCheckable(true);
    m_snapAct->setChecked(true);
    viewMenu->addAction(m_snapAct);
    viewMenu->addSeparator();
    for (QDockWidget *dock : findChildren<QDockWidget *>())
        viewMenu->addAction(dock->toggleViewAction());
    viewMenu->addSeparator();
    viewMenu->addAction(makeAction(QStringLiteral("属性面板（浮动）"),
                                   QKeySequence(QStringLiteral("F3")), [this] {
        auto *dock = findChild<QDockWidget *>(QStringLiteral("dockProperties"));
        if (!dock)
            return;
        dock->setFloating(true);
        dock->resize(340, 640);
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            const QRect avail = screen->availableGeometry();
            dock->move(avail.x() + qMax(0, avail.width() - 700), avail.y() + 60);
        }
        dock->show();
        dock->raise();
    }));
    viewMenu->addAction(makeAction(QStringLiteral("图层面板（浮动）"),
                                   QKeySequence(QStringLiteral("F4")), [this] {
        auto *dock = findChild<QDockWidget *>(QStringLiteral("dockLayers"));
        if (!dock)
            return;
        dock->setFloating(true);
        dock->resize(360, 520);
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            const QRect avail = screen->availableGeometry();
            dock->move(avail.x() + qMax(0, avail.width() - 700), avail.y() + 120);
        }
        dock->show();
        dock->raise();
    }));
    viewMenu->addAction(makeAction(QStringLiteral("工具面板（浮动）"),
                                   QKeySequence(QStringLiteral("F2")), [this] {
        auto *dock = findChild<QDockWidget *>(QStringLiteral("dockTools"));
        if (!dock)
            return;
        dock->setFloating(true);
        dock->resize(330, 640);
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            const QRect avail = screen->availableGeometry();
            dock->move(avail.x() + qMax(0, avail.width() - 370), avail.y() + 60);
        }
        dock->show();
        dock->raise();
    }));
    viewMenu->addAction(makeAction(QStringLiteral("命令面板…"), QKeySequence(),
                                   [this] { showCommandPalette(); }));

    // 帮助
    QMenu *helpMenu = menuBar()->addMenu(QStringLiteral("帮助"));
    helpMenu->addAction(makeAction(QStringLiteral("快捷键一览"), QKeySequence(QStringLiteral("F1")),
                                   [this] { showShortcutsHelp(); }));
    helpMenu->addAction(makeAction(QStringLiteral("工程信息"), QKeySequence(), [this] {
        showProjectInfo();
    }));
}

void MainWindow::buildToolbar()
{
    auto *bar = addToolBar(QStringLiteral("主工具栏"));
    bar->setObjectName(QStringLiteral("mainToolbar"));
    bar->setMovable(false);

    auto *tools = new QActionGroup(this);
    tools->setExclusive(true);
    auto addTool = [this, bar, tools](const QString &icon, const QString &tip,
                                      const QKeySequence &seq, StageCanvas::Tool tool,
                                      bool checked = false) {
        auto *act = new QAction(this);
        act->setIcon(galIcon(icon));
        act->setToolTip(QStringLiteral("%1 (%2)").arg(tip, seq.toString()));
        act->setShortcut(seq);
        act->setCheckable(true);
        act->setChecked(checked);
        tools->addAction(act);
        connect(act, &QAction::triggered, this, [this, tool] { m_canvas->setTool(tool); });
        bar->addAction(act);
        return act;
    };
    addTool(QStringLiteral("select"), QStringLiteral("选择/移动/缩放/旋转"), QKeySequence(QStringLiteral("V")),
            StageCanvas::Select, true);
    addTool(QStringLiteral("hand"), QStringLiteral("平移画布"), QKeySequence(QStringLiteral("H")),
            StageCanvas::Hand);
    addTool(QStringLiteral("brush"), QStringLiteral("自由画笔"), QKeySequence(QStringLiteral("B")),
            StageCanvas::Brush);
    addTool(QStringLiteral("rect"), QStringLiteral("矩形"), QKeySequence(QStringLiteral("U")),
            StageCanvas::Rect);
    addTool(QStringLiteral("ellipse"), QStringLiteral("椭圆"), QKeySequence(QStringLiteral("O")),
            StageCanvas::Ellipse);
    addTool(QStringLiteral("line"), QStringLiteral("直线"), QKeySequence(QStringLiteral("L")),
            StageCanvas::Line);
    addTool(QStringLiteral("text"), QStringLiteral("文本"), QKeySequence(QStringLiteral("T")),
            StageCanvas::TextTool);

    bar->addSeparator();
    bar->addAction(m_undoAct);
    bar->addAction(m_redoAct);
    bar->addSeparator();

    m_zoomCombo = new QComboBox(bar);
    m_zoomCombo->setEditable(true);
    m_zoomCombo->addItems({QStringLiteral("25%"), QStringLiteral("50%"), QStringLiteral("75%"),
                           QStringLiteral("100%"), QStringLiteral("150%"), QStringLiteral("200%")});
    m_zoomCombo->setFixedWidth(72);
    bar->addWidget(m_zoomCombo);
    connect(m_zoomCombo, &QComboBox::textActivated, this, [this](const QString &text) {
        QString t = text;
        t.remove(QLatin1Char('%'));
        bool ok = false;
        const double v = t.toDouble(&ok);
        if (ok && v > 0)
            m_canvas->setZoom(v / 100.0);
    });
    auto *fitAct = makeAction(QStringLiteral("适应"), QKeySequence(),
                              [this] { m_canvas->zoomToFit(); });
    fitAct->setIcon(galIcon(QStringLiteral("fit")));
    fitAct->setToolTip(QStringLiteral("适应窗口"));
    bar->addAction(fitAct);

    auto *spacer = new QWidget(bar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(spacer);
    auto *previewAct = makeAction(QStringLiteral("预览"), QKeySequence(), [this] {
        auto *win = new PreviewWindow(m_store, m_sceneId, this);
        win->show();
    });
    previewAct->setIcon(galIcon(QStringLiteral("preview")));
    previewAct->setToolTip(QStringLiteral("预览当前场景 (F5)"));
    bar->addAction(previewAct);
    auto *exportAct = makeAction(QStringLiteral("导出"), QKeySequence(), [this] { exportGame(); });
    exportAct->setIcon(galIcon(QStringLiteral("export")));
    exportAct->setToolTip(QStringLiteral("导出游戏 (Ctrl+E)"));
    bar->addAction(exportAct);
}

void MainWindow::buildStatusBar()
{
    m_statusScene = new QLabel(this);
    m_statusSelection = new QLabel(this);
    m_statusZoom = new QLabel(this);
    statusBar()->addPermanentWidget(m_statusScene);
    statusBar()->addPermanentWidget(m_statusSelection);
    statusBar()->addPermanentWidget(m_statusZoom);
    statusBar()->showMessage(QStringLiteral("就绪"));
}

void MainWindow::connectSignals()
{
    connect(m_store, &ProjectStore::projectReloaded, this, [this] {
        refreshPanels();
        m_transitions->refresh();
        m_canvas->refresh();
        if (!m_store->project.scene(m_sceneId) && !m_store->project.scenes.isEmpty())
            setCurrentScene(m_store->project.scenes.first().id);
        m_layers->setScene(m_sceneId);
        m_story->setScene(m_sceneId);
        m_timeline->setScene(m_sceneId);
        m_properties->setScene(m_sceneId);
        m_properties->setSelection({});
        m_layers->setSelection({});
        m_flow->setCurrentScene(m_sceneId);
        m_flow->refresh();
        m_tools->setScene(m_sceneId);
        m_tools->refreshAudio();
        updateWindowTitle();
        updateStatus();
    });
    connect(m_store, &ProjectStore::sceneListChanged, this, [this] {
        m_scenes->refresh();
        m_properties->refresh();
        m_flow->refresh();
        updateStatus();
    });
    connect(m_store, &ProjectStore::assetsChanged, this, [this] {
        m_assets->refresh();
        m_properties->refresh();
        if (m_tools)
            m_tools->refreshAudio();
    });
    connect(m_store, &ProjectStore::modifiedChanged, this, [this](bool) { updateWindowTitle(); });

    connect(m_canvas, &StageCanvas::selectionChanged, this, [this] {
        const auto sel = m_canvas->selection();
        m_layers->setSelection(sel);
        m_properties->setSelection(sel);
        m_timeline->setSelection(sel);
        if (!sel.isEmpty()) {
            if (auto *dock = findChild<QDockWidget *>(QStringLiteral("dockProperties")))
                dock->raise();
        }
        updateStatus();
    });
    connect(m_canvas, &StageCanvas::elementsChanged, this, [this] {
        m_layers->refresh();
        m_layers->setSelection(m_canvas->selection());
        m_properties->refresh();
        m_timeline->refresh();
        updateStatus();
    });
    connect(m_canvas, &StageCanvas::sceneEdited, this, [this] { updateStatus(); });
    connect(m_canvas, &StageCanvas::zoomChanged, this, [this](double zoom) {
        if (m_zoomCombo) {
            m_zoomCombo->blockSignals(true);
            m_zoomCombo->setCurrentText(QStringLiteral("%1%").arg(int(zoom * 100)));
            m_zoomCombo->blockSignals(false);
        }
        updateStatus();
    });
    connect(m_canvas, &StageCanvas::statusMessage, this,
            [this](const QString &text) { statusBar()->showMessage(text, 4000); });
    connect(m_canvas, &StageCanvas::requestPreview, this, [this] {
        auto *win = new PreviewWindow(m_store, m_sceneId, this);
        win->show();
    });
    connect(m_canvas, &StageCanvas::requestImageEdit, this,
            [this](const QString &id) { openImageEdit(id); });
    connect(m_canvas, &StageCanvas::requestEditText, this, [this](const QString &id) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (!e)
            return;
        QString text = e->text;
        if (!GalDialogs::editText(this, text, QStringLiteral("编辑文字")))
            return;
        m_store->pushUndo();
        e->text = text;
        m_store->markModified();
        m_canvas->refresh();
        m_properties->refresh();
    });
    connect(m_canvas, &StageCanvas::requestContextMenu, this, [this](const QPoint &pos) {
        QMenu menu(this);
        menu.addAction(QStringLiteral("剪切"), this, [this] { m_canvas->cutSelection(); });
        menu.addAction(QStringLiteral("复制"), this, [this] { m_canvas->copySelection(); });
        menu.addAction(QStringLiteral("合并所选图层"), this, [this] { m_canvas->mergeSelection(); });
        QAction *paste = menu.addAction(QStringLiteral("粘贴"), this,
                                        [this] { m_canvas->pasteClipboard(); });
        paste->setEnabled(m_canvas->hasClipboard());
        menu.addAction(QStringLiteral("再制"), this, [this] { m_canvas->duplicateSelection(); });
        menu.addAction(QStringLiteral("删除"), this, [this] { m_canvas->deleteSelection(); });
        menu.addSeparator();
        menu.addAction(QStringLiteral("置于顶层"), this, [this] { m_canvas->bringToFront(); });
        menu.addAction(QStringLiteral("上移一层"), this, [this] { m_canvas->bringForward(); });
        menu.addAction(QStringLiteral("下移一层"), this, [this] { m_canvas->sendBackward(); });
        menu.addAction(QStringLiteral("置于底层"), this, [this] { m_canvas->sendToBack(); });
        menu.addSeparator();
        QAction *lock = menu.addAction(QStringLiteral("锁定/解锁"), this, [this] {
            for (const QString &id : m_canvas->selection()) {
                GalElement *e = m_store->project.element(m_sceneId, id);
                if (e)
                    e->locked = !e->locked;
            }
            m_store->markModified();
            m_canvas->refresh();
            m_layers->refresh();
        });
        Q_UNUSED(lock);
        menu.addAction(QStringLiteral("预览当前场景"), this, [this] {
            auto *win = new PreviewWindow(m_store, m_sceneId, this);
            win->show();
        });
        menu.exec(pos);
    });

    connect(m_scenes, &ScenesPanel::sceneActivated, this,
            [this](const QString &id) { setCurrentScene(id); });
    connect(m_scenes, &ScenesPanel::sceneSettingsRequested, this,
            [this](const QString &) { openSceneSettings(); });
    connect(m_scenes, &ScenesPanel::sceneListModified, this, [this] {
        m_properties->refresh();
        m_scenes->refresh();
    });

    connect(m_assets, &AssetsPanel::assetActivated, this, [this](const QString &id) {
        const GalAsset *a = m_store->project.asset(id);
        if (!a)
            return;
        if (assetIsImage(*a))
            m_canvas->addImageAsset(id);
        else if (assetIsVideo(*a))
            m_canvas->addVideoAsset(id);
        else if (assetIsAudio(*a)) {
            if (m_playingAsset == id) {
                stopAudioFile(m_audioPreview);
                m_playingAsset.clear();
                return;
            }
            const QString path = m_store->mediaPath(id);
            if (!path.isEmpty() && playAudioFile(path, m_audioPreview))
                m_playingAsset = id;
        }
    });
    connect(m_assets, &AssetsPanel::requestImageEdit, this,
            [this](const QString &id) { openImageEdit(id); });
    connect(m_assets, &AssetsPanel::assetsModified, this, [this] {
        m_canvas->refresh();
        updateStatus();
    });

    connect(m_layers, &LayersPanel::selectionChanged, this,
            [this](const QVector<QString> &ids) { m_canvas->setSelection(ids); });
    connect(m_layers, &LayersPanel::layersModified, this, [this] {
        m_canvas->refresh();
        m_properties->refresh();
    });

    connect(m_story, &StoryPanel::linesModified, this, [this] {
        m_canvas->refresh();
        updateStatus();
    });
    connect(m_story, &StoryPanel::sceneJumpRequested, this, [this](const QString &sceneId) {
        if (m_store->project.scene(sceneId)) {
            setCurrentScene(sceneId);
            statusBar()->showMessage(QStringLiteral("已跳转到台词指定的场景"), 4000);
        }
    });
    connect(m_story, &StoryPanel::lineSelected, this, [this](int row) {
        GalScene *sc = m_store->project.scene(m_sceneId);
        if (!sc || row < 0 || row >= sc->lines.size())
            return;
        // 点选台词 → 定位到画布上的台词框元素，并切到属性页
        for (const GalElement &e : sc->elements) {
            if (e.bind == QLatin1String("dialogue")) {
                m_canvas->selectOnly(e.id);
                break;
            }
        }
        if (auto *dock = findChild<QDockWidget *>(QStringLiteral("dockProperties")))
            dock->raise();
        statusBar()->showMessage(QStringLiteral("已定位第 %1 句台词（右侧属性可修改台词框样式）").arg(row + 1), 4000);
    });
    connect(m_story, &StoryPanel::requestTts, this, [this](int row) {
        GalScene *sc = m_store->project.scene(m_sceneId);
        if (!sc || row < 0 || row >= sc->lines.size())
            return;
        openTts(sc->lines[row].text, sc->lines[row].speaker, row);
    });
    connect(m_story, &StoryPanel::requestLineDetail, this, [this](int row) {
        GalScene *sc = m_store->project.scene(m_sceneId);
        if (!sc || row < 0 || row >= sc->lines.size())
            return;
        GalLine copy = sc->lines[row];
        if (!GalDialogs::editLineDetail(this, m_store, copy, row))
            return;
        m_store->pushUndo();
        sc->lines[row] = copy;
        m_store->markModified();
        m_story->refresh();
        m_canvas->refresh();
        updateStatus();
    });

    connect(m_properties, &PropertiesPanel::changed, this, [this] {
        m_canvas->refresh();
        m_layers->refresh();
        m_layers->setSelection(m_canvas->selection());
        m_timeline->refresh();
        updateStatus();
    });
    connect(m_properties, &PropertiesPanel::sceneStructureChanged, this, [this] {
        m_scenes->refresh();
        m_canvas->refresh();
        updateWindowTitle();
    });
    connect(m_properties, &PropertiesPanel::requestTimeline, this, [this] {
        m_bottomTabs->setCurrentWidget(m_timeline);
    });
    connect(m_properties, &PropertiesPanel::requestImageEdit, this,
            [this](const QString &id) { openImageEdit(id); });
    connect(m_properties, &PropertiesPanel::requestAlign, this,
            [this](const QString &mode) { m_canvas->alignSelection(mode); });

    connect(m_timeline, &TimelinePanel::changed, this, [this] {
        m_canvas->refresh();
        m_properties->refresh();
    });

    connect(m_flow, &FlowPanel::sceneActivated, this,
            [this](const QString &id) { setCurrentScene(id); });
    connect(m_flow, &FlowPanel::sceneSettingsRequested, this,
            [this](const QString &id) { openSceneSettingsFor(id); });
    connect(m_flow, &FlowPanel::sceneListModified, this, [this] {
        m_scenes->refresh();
        m_properties->refresh();
        updateStatus();
    });
    connect(m_transitions, &TransitionsPanel::transitionsChanged, this, [this] {
        m_properties->refresh();
        m_flow->refresh();
    });
    connect(m_tools, &ToolsPanel::requestInsert, this,
            [this](const QString &type) { insertAssetDialog(type); });
    connect(m_tools, &ToolsPanel::requestTts, this, [this] {
        const int row = m_story->currentLine();
        QString text, speaker;
        if (GalScene *sc = m_store->project.scene(m_sceneId)) {
            if (row >= 0 && row < sc->lines.size()) {
                text = sc->lines[row].text;
                speaker = sc->lines[row].speaker;
            }
        }
        openTts(text, speaker, row);
    });
    connect(m_tools, &ToolsPanel::requestTimeline, this, [this] {
        m_bottomTabs->setCurrentWidget(m_timeline);
        if (auto *dock = findChild<QDockWidget *>(QStringLiteral("dockBottom")))
            dock->raise();
    });
    connect(m_tools, &ToolsPanel::requestComponentLibrary, this, [this] {
        if (auto *dock = findChild<QDockWidget *>(QStringLiteral("dockComponents")))
            dock->raise();
    });
    connect(m_tools, &ToolsPanel::requestSaveProject, this, [this] { saveProject(); });
    connect(m_tools, &ToolsPanel::sceneEdited, this, [this] {
        m_canvas->refresh();
        m_scenes->refresh();
        m_story->refresh();
        m_properties->refresh();
        m_flow->refresh();
        updateStatus();
    });
    connect(m_tools, &ToolsPanel::componentsChanged, this,
            [this] { refreshComponents(); });

    connect(m_tts, &TtsService::status, this,
            [this](const QString &text) { statusBar()->showMessage(text, 6000); });
}

void MainWindow::refreshPanels()
{
    m_scenes->refresh();
    m_assets->refresh();
    refreshComponents();
}

void MainWindow::refreshComponents()
{
    if (!m_components)
        return;
    m_components->clear();
    for (const GalComponent &c : m_store->project.components) {
        auto *item = new QListWidgetItem(
            QStringLiteral("%1  (%2 个元素)").arg(c.name).arg(c.elements.size()), m_components);
        item->setData(Qt::UserRole, c.id);
    }
}

void MainWindow::updateWindowTitle()
{
    const QString star = m_store->modified ? QStringLiteral(" *") : QString();
    const QString file = m_store->filePath.isEmpty() ? QStringLiteral("未保存")
                                                     : QFileInfo(m_store->filePath).fileName();
    setWindowTitle(QStringLiteral("GalStudio — %1%2 [%3]").arg(m_store->project.name, star, file));
    if (m_undoAct)
        m_undoAct->setEnabled(m_store->canUndo());
    if (m_redoAct)
        m_redoAct->setEnabled(m_store->canRedo());
}

void MainWindow::updateStatus()
{
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (m_statusScene)
        m_statusScene->setText(QStringLiteral("场景：%1").arg(sc ? sc->name : QStringLiteral("—")));
    if (m_statusSelection) {
        const int n = m_canvas ? m_canvas->selection().size() : 0;
        m_statusSelection->setText(n == 0 ? QStringLiteral("未选择元素")
                                          : QStringLiteral("已选择 %1 个元素").arg(n));
    }
    if (m_statusZoom && m_canvas)
        m_statusZoom->setText(QStringLiteral("缩放 %1%").arg(int(m_canvas->zoom() * 100)));
}

void MainWindow::setCurrentScene(const QString &sceneId)
{
    if (!m_store->project.scene(sceneId))
        return;
    m_sceneId = sceneId;
    m_canvas->setScene(sceneId);
    m_layers->setScene(sceneId);
    m_story->setScene(sceneId);
    m_timeline->setScene(sceneId);
    m_properties->setScene(sceneId);
    m_properties->setSelection({});
    m_scenes->setCurrentScene(sceneId);
    m_flow->setCurrentScene(sceneId);
    m_tools->setScene(sceneId);
    updateStatus();
}

// ============================================================
//  文件操作
// ============================================================
bool MainWindow::confirmDiscardChanges()
{
    if (!m_store->modified)
        return true;
    const auto ret = QMessageBox::question(
        this, QStringLiteral("未保存的修改"),
        QStringLiteral("工程「%1」有未保存的修改，是否保存？").arg(m_store->project.name),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (ret == QMessageBox::Cancel)
        return false;
    if (ret == QMessageBox::Save) {
        if (m_store->filePath.isEmpty())
            saveProjectAs();
        else
            saveProject();
        return !m_store->modified;
    }
    return true;
}

void MainWindow::newProject()
{
    if (!confirmDiscardChanges())
        return;
    m_store->reset(ProjectStore::createDefaultProject());
    if (!m_store->project.scenes.isEmpty())
        setCurrentScene(m_store->project.scenes.first().id);
    m_canvas->zoomToFit();
    updateWindowTitle();
}

void MainWindow::openProject()
{
    if (!confirmDiscardChanges())
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("打开工程"), QString(),
        QStringLiteral("GalStudio 工程 (*.gal);;所有文件 (*.*)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!m_store->loadFile(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("打开失败"), error);
        return;
    }
    rememberProject(path);
    if (!m_store->project.scenes.isEmpty())
        setCurrentScene(m_store->project.scenes.first().id);
    m_canvas->zoomToFit();
    updateWindowTitle();
    updateStatus();
    statusBar()->showMessage(QStringLiteral("已打开：%1").arg(path), 5000);
}

void MainWindow::openSample()
{
    const QString path = QDir(rootDir()).filePath(QStringLiteral("Samples/星屑之夏.gal"));
    if (!QFileInfo::exists(path)) {
        QMessageBox::information(this, QStringLiteral("示例工程"),
                                 QStringLiteral("未找到示例工程：%1").arg(path));
        return;
    }
    if (!confirmDiscardChanges())
        return;
    QString error;
    if (!m_store->loadFile(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("打开失败"), error);
        return;
    }
    if (!m_store->project.scenes.isEmpty())
        setCurrentScene(m_store->project.scenes.first().id);
    m_canvas->zoomToFit();
    updateWindowTitle();
}

bool MainWindow::saveProject()
{
    if (m_store->filePath.isEmpty())
        return saveProjectAs();
    QString error;
    if (!m_store->saveFile(m_store->filePath, &error)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), error);
        return false;
    }
    rememberProject(m_store->filePath);
    updateWindowTitle();
    statusBar()->showMessage(QStringLiteral("已保存：%1").arg(m_store->filePath), 4000);
    return true;
}

bool MainWindow::saveProjectAs()
{
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("保存工程"),
        QDir(rootDir()).filePath(m_store->project.name + QStringLiteral(".gal")),
        QStringLiteral("GalStudio 工程 (*.gal)"));
    if (path.isEmpty())
        return false;
    if (!path.endsWith(QStringLiteral(".gal"), Qt::CaseInsensitive))
        path += QStringLiteral(".gal");
    QString error;
    if (!m_store->saveFile(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), error);
        return false;
    }
    rememberProject(path);
    updateWindowTitle();
    statusBar()->showMessage(QStringLiteral("已保存：%1").arg(path), 4000);
    return true;
}

void MainWindow::exportGame()
{
    if (m_store->modified && !m_store->filePath.isEmpty()) {
        if (QMessageBox::question(this, QStringLiteral("导出游戏"),
                                  QStringLiteral("工程有未保存的修改，是否先保存？"))
            == QMessageBox::Yes) {
            if (!saveProject())
                return;
        }
    }
    QString outDir;
    QString error;
    if (!GalExporter::exportGame(this, m_store, &outDir, &error)) {
        if (!error.isEmpty())
            QMessageBox::warning(this, QStringLiteral("导出失败"), error);
        return;
    }
    QMessageBox::information(this, QStringLiteral("导出完成"),
                             QStringLiteral("游戏已导出到：\n%1\n\n双击其中的 exe 即可运行。")
                                 .arg(QDir::toNativeSeparators(outDir)));
}

void MainWindow::openSceneSettings()
{
    openSceneSettingsFor(m_sceneId);
}

void MainWindow::openSceneSettingsFor(const QString &sceneId)
{
    GalScene *sc = m_store->project.scene(sceneId);
    if (!sc)
        return;
    GalScene copy = *sc;
    if (!GalDialogs::editScene(this, m_store, copy))
        return;
    m_store->pushUndo();
    *sc = copy;
    m_store->markModified();
    m_canvas->refresh();
    m_scenes->refresh();
    m_story->refresh();
    m_properties->refresh();
    m_flow->refresh();
    updateStatus();
}

void MainWindow::insertAssetDialog(const QString &type)
{
    QString filter;
    if (type == "image")
        filter = QStringLiteral("图片 (*.png *.jpg *.jpeg *.gif *.webp *.bmp)");
    else if (type == "audio")
        filter = QStringLiteral("音频 (*.mp3 *.wav *.ogg *.flac *.m4a *.aac)");
    else if (type == "video")
        filter = QStringLiteral("视频 (*.mp4 *.webm *.mov *.mkv)");
    else
        filter = QStringLiteral("字体 (*.ttf *.otf)");
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("导入素材"), QString(),
                                                      filter + QStringLiteral(";;所有文件 (*.*)"));
    if (path.isEmpty())
        return;
    const QString id = m_store->importAssetFile(path, type);
    if (id.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("导入失败"),
                             QStringLiteral("无法导入文件：\n%1").arg(path));
        return;
    }
    m_assets->refresh();
    if (type == "image")
        m_canvas->addImageAsset(id);
    else if (type == "video")
        m_canvas->addVideoAsset(id);
    statusBar()->showMessage(QStringLiteral("素材已导入：%1").arg(QFileInfo(path).fileName()), 4000);
}

void MainWindow::openImageEdit(const QString &assetId)
{
    const GalAsset *asset = m_store->project.asset(assetId);
    if (!asset || !assetIsImage(*asset))
        return;
    ImageEditDialog dlg(m_store, assetId, this);
    dlg.exec();
    m_assets->refresh();
    m_canvas->refresh();
    m_properties->refresh();
    updateStatus();
}

void MainWindow::openTts(const QString &text, const QString &speaker, int lineIndex)
{
    TtsDialog dlg(m_tts, text, speaker, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QByteArray wav = dlg.audio();
    if (wav.isEmpty())
        return;
    const QString dataUrl = QStringLiteral("data:audio/wav;base64,%1")
                                .arg(QString::fromLatin1(wav.toBase64()));
    m_store->pushUndo();
    const QString name = QStringLiteral("语音 - %1")
                             .arg(speaker.isEmpty() ? QStringLiteral("旁白") : speaker);
    const QString id = m_store->addAsset(name, "audio", dataUrl);
    if (lineIndex >= 0) {
        if (GalScene *sc = m_store->project.scene(m_sceneId)) {
            if (lineIndex < sc->lines.size()) {
                sc->lines[lineIndex].voice = id;
                m_store->markModified();
                m_story->refresh();
                m_story->selectLine(lineIndex);
            }
        }
    }
    m_assets->refresh();
    statusBar()->showMessage(QStringLiteral("语音已合成并绑定到台词"), 5000);
}

// ============================================================
//  命令面板 / 帮助
// ============================================================
void MainWindow::openFile(const QString &path)
{
    QString error;
    if (!m_store->loadFile(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("打开失败"), error);
        return;
    }
    rememberProject(path);
    if (!m_store->project.scenes.isEmpty())
        setCurrentScene(m_store->project.scenes.first().id);
    m_canvas->zoomToFit();
    updateWindowTitle();
    updateStatus();
    statusBar()->showMessage(QStringLiteral("已打开：%1（Ctrl+S 保存）").arg(path), 5000);
}

void MainWindow::showCommandPalette()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("命令面板"));
    dlg.resize(600, 460);
    auto *layout = new QVBoxLayout(&dlg);
    auto *search = new QLineEdit(&dlg);
    search->setPlaceholderText(QStringLiteral("输入命令名称或快捷键…"));
    layout->addWidget(search);
    auto *list = new QListWidget(&dlg);
    layout->addWidget(list, 1);

    QVector<QAction *> actions;
    for (QAction *a : findChildren<QAction *>()) {
        if (a->text().isEmpty() || a->isSeparator() || !a->isEnabled())
            continue;
        actions.append(a);
        QString label = a->text();
        if (!a->shortcut().isEmpty())
            label += QStringLiteral("        ") + a->shortcut().toString();
        auto *item = new QListWidgetItem(label, list);
        item->setData(Qt::UserRole, actions.size() - 1);
    }
    if (list->count() > 0)
        list->setCurrentRow(0);

    auto filter = [list](const QString &text) {
        for (int i = 0; i < list->count(); ++i) {
            auto *item = list->item(i);
            item->setHidden(!text.isEmpty()
                            && !item->text().contains(text, Qt::CaseInsensitive));
        }
        for (int i = 0; i < list->count(); ++i) {
            if (!list->item(i)->isHidden()) {
                list->setCurrentRow(i);
                break;
            }
        }
    };
    connect(search, &QLineEdit::textChanged, &dlg, filter);

    QAction *chosen = nullptr;
    connect(list, &QListWidget::itemActivated, &dlg, [&] {
        if (auto *item = list->currentItem())
            chosen = actions[item->data(Qt::UserRole).toInt()];
        dlg.accept();
    });
    connect(search, &QLineEdit::returnPressed, &dlg, [&] {
        if (auto *item = list->currentItem())
            chosen = actions[item->data(Qt::UserRole).toInt()];
        dlg.accept();
    });

    search->setFocus();
    dlg.exec();
    if (chosen)
        chosen->trigger();
}

void MainWindow::showShortcutsHelp()
{
    const QString text = QStringLiteral(
        "文件\n"
        "  Ctrl+N  新建工程        Ctrl+O  打开工程\n"
        "  Ctrl+S  保存            Ctrl+Shift+S  另存为\n"
        "  Ctrl+I  导入素材        Ctrl+E  导出游戏\n"
        "\n"
        "编辑\n"
        "  Ctrl+Z / Ctrl+Y  撤销 / 重做\n"
        "  Ctrl+X / C / V   剪切 / 复制 / 粘贴\n"
        "  Ctrl+D  再制            Delete  删除\n"
        "  Ctrl+A  全选            Ctrl+P  命令面板\n"
        "  Ctrl+] / Ctrl+[  上移 / 下移一层\n"
        "  Ctrl+Shift+] / [  置顶 / 置底\n"
        "\n"
        "工具\n"
        "  V 选择   H 平移   B 画笔   U 矩形   O 椭圆   L 直线   T 文本\n"
        "  空格+拖动 平移画布     Ctrl+滚轮 缩放画布\n"
        "  方向键 微调元素（Shift 加速）\n"
        "\n"
        "视图 / 场景\n"
        "  Ctrl+= / Ctrl+-  放大 / 缩小\n"
        "  Ctrl+0 适应窗口        Ctrl+1 实际大小\n"
        "  G 网格   S 吸附\n"
        "  F5 预览当前场景        Ctrl+Shift+B 场景设置\n"
        "  Ctrl+Shift+V 语音合成  F1 快捷键\n"
        "\n"
        "提示：双击文本元素直接编辑文字；双击图片元素打开裁剪/抠图/调色。");
    QMessageBox::information(this, QStringLiteral("快捷键一览"), text);
}

void MainWindow::showProjectInfo()
{
    const QString text = QStringLiteral(
                             "工程名称：%1\n作者：%2\n舞台尺寸：%3 × %4\n场景数：%5\n素材数：%6\n组件数：%7\n\n保存位置：%8")
                             .arg(m_store->project.name, m_store->project.author)
                             .arg(m_store->project.stageW)
                             .arg(m_store->project.stageH)
                             .arg(m_store->project.scenes.size())
                             .arg(m_store->project.assets.size())
                             .arg(m_store->project.components.size())
                             .arg(m_store->filePath.isEmpty() ? QStringLiteral("未保存")
                                                              : m_store->filePath);
    QMessageBox::information(this, QStringLiteral("工程信息"), text);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!promptSaveOnClose()) {
        event->ignore();
        return;
    }
    if (!m_store->filePath.isEmpty())
        rememberProject(m_store->filePath);
    QSettings settings(settingsPath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/state"), saveState());
    event->accept();
}

bool MainWindow::promptSaveOnClose()
{
    if (!m_store->modified)
        return true;
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("退出 GalStudio"));
    box.setIcon(QMessageBox::Warning);
    box.setText(QStringLiteral("工程「%1」有未保存的修改。").arg(m_store->project.name));
    box.setInformativeText(QStringLiteral("关闭前是否保存？"));
    QPushButton *saveBtn = box.addButton(QStringLiteral("保存"), QMessageBox::AcceptRole);
    QPushButton *discardBtn = box.addButton(QStringLiteral("不保存"), QMessageBox::DestructiveRole);
    QPushButton *cancelBtn = box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(saveBtn);
    box.setEscapeButton(cancelBtn);
    box.exec();
    if (box.clickedButton() == cancelBtn)
        return false;
    if (box.clickedButton() == discardBtn)
        return true;
    if (m_store->filePath.isEmpty()) {
        if (!saveProjectAs())
            return false;
    } else if (!saveProject()) {
        return false;
    }
    return !m_store->modified;
}
