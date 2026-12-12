#pragma once

#include "Model.h"
#include "ProjectStore.h"

#include <QImage>
#include <QColor>
#include <QPointF>
#include <QVector>
#include <QWidget>

class QMediaPlayer;
class QVideoSink;

// 元素渲染上下文（编辑器画布与预览共用）
struct RenderContext {
    ProjectStore *store = nullptr;
    QString dialogueText;                  // 台词框显示文本
    QString speaker;                       // 台词框说话人
    QString nameSpeaker;                   // 名字牌显示文本
    QHash<QString, QImage> *videoFrames = nullptr; // 视频元素实时帧
    bool editorMode = true;
};

// 舞台画布：绘制、选择、拖拽、缩放、旋转、画笔、形状创建
class StageCanvas : public QWidget
{
    Q_OBJECT
public:
    enum Tool { Select, Hand, Brush, Rect, Ellipse, Line, TextTool };

    explicit StageCanvas(ProjectStore *store, QWidget *parent = nullptr);

    void setScene(const QString &sceneId);
    QString sceneId() const { return m_sceneId; }

    QVector<QString> selection() const { return m_selection; }
    void setSelection(const QVector<QString> &ids);
    void selectOnly(const QString &id);

    void setTool(Tool t);
    Tool tool() const { return m_tool; }

    void setZoom(double z);
    double zoom() const { return m_zoom; }
    void zoomBy(double factor, QPoint viewAnchor = QPoint(-1, -1));
    void zoomToFit();
    void resetView();
    void setSnapEnabled(bool on) { m_snap = on; }
    bool snapEnabled() const { return m_snap; }
    void setGridVisible(bool on) { m_grid = on; update(); }
    bool gridVisible() const { return m_grid; }
    void setSnapGridSize(int px) { m_gridSize = qMax(2, px); }

    // 编辑操作
    void deleteSelection();
    void duplicateSelection();
    void copySelection();
    void cutSelection();
    void pasteClipboard();
    bool hasClipboard() const;
    void bringToFront();
    void sendToBack();
    void bringForward();
    void sendBackward();
    void alignSelection(const QString &mode); // left/hcenter/right/top/vcenter/bottom
    void nudgeSelection(int dx, int dy);
    QString hitElementId(const QPointF &stagePos) const;

    // 新建元素
    void addTextElement(const QPointF &stagePos);
    void addDialogueElement(const QPointF &stagePos);
    void addNameElement(const QPointF &stagePos);
    void addButtonElement(const QPointF &stagePos);
    void addFrameElement(const QPointF &stagePos);
    void addImageAsset(const QString &assetId, QPointF stagePos = QPointF(-1, -1));
    void addVideoAsset(const QString &assetId, QPointF stagePos = QPointF(-1, -1));
    void addShapeElement(const QString &shape);
    void insertComponent(const QString &componentId);
    void insertComponentAt(const QString &componentId, const QPointF &stagePos);
    void saveSelectionAsComponent(const QString &name);

    // 画笔设置
    void setBrushColor(const QColor &color);
    void setBrushWidth(int width);
    void setBrushStyle(const QString &style);
    QColor brushColor() const { return m_brushColor; }
    int brushWidth() const { return m_brushWidth; }
    QString brushStyle() const { return m_brushStyle; }

    // 为选中元素套用入场动画预设
    void applyAnimationPreset(const QString &preset);
    // 合并所选图层为一张图片元素
    void mergeSelection();
    QImage renderSceneImage() const;

    void refresh();
    void ensureVideoPoster(const QString &assetId);

    static void paintElement(QPainter &p, const GalElement &e, RenderContext &ctx);
    static void paintBackground(QPainter &p, const GalScene &scene, ProjectStore *store,
                                const QRectF &stageRect, const QImage *videoFrame = nullptr);

signals:
    void selectionChanged();
    void elementsChanged();
    void sceneEdited();
    void zoomChanged(double zoom);
    void toolChanged(Tool tool);
    void statusMessage(const QString &text);
    void requestEditText(const QString &elementId);
    void requestImageEdit(const QString &assetId);
    void requestContextMenu(const QPoint &globalPos);
    void requestPreview();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    GalScene *currentScene();
    QPointF viewToStage(const QPointF &v) const;
    QPointF stageToView(const QPointF &s) const;
    QRectF stageRect() const;
    QRectF elementStageRect(const GalElement &e) const;
    QPolygonF elementViewCorners(const GalElement &e) const;
    QPointF elementCenterStage(const GalElement &e) const;
    QVector<QPointF> handlePointsView(const GalElement &e) const;
    int handleAt(const QPointF &viewPos, const GalElement &e) const;
    bool rotateHandleAt(const QPointF &viewPos, const GalElement &e) const;

    void beginMutation();
    void endMutation();
    void notifyChanged();
    void snapMove(double &dx, double &dy);
    void updateCursor(const QPointF &viewPos);
    void queuePosterGrab();
    void computeRevealRect(const QPointF &a, const QPointF &b);

    ProjectStore *m_store = nullptr;
    QString m_sceneId;
    QVector<QString> m_selection;
    QVector<GalElement> m_clipboard;
    Tool m_tool = Select;

    double m_zoom = 0.4;
    QPointF m_pan = QPointF(0, 0);
    bool m_snap = true;
    bool m_grid = false;
    int m_gridSize = 20;

    // 交互状态
    bool m_spaceDown = false;
    bool m_mutated = false;
    bool m_panning = false;
    QPointF m_lastMouse;
    QPointF m_dragStartStage;
    QPointF m_dragStartView;
    int m_activeHandle = -1;
    bool m_rotating = false;
    double m_rotateStart = 0;
    double m_rotateOriginal = 0;
    bool m_moving = false;
    QVector<QPointF> m_startPositions;
    bool m_marquee = false;
    QRectF m_marqueeRect;
    QPointF m_createStart;
    QPointF m_createEnd;
    bool m_creating = false;
    QString m_createType; // rect/ellipse/line/brush
    QVector<QPointF> m_brushPoints;
    QString m_activeElementId;
    double m_rotateStartAngle = 0;

    QVector<double> m_guidesV;
    QVector<double> m_guidesH;

    int m_brushWidth = 6;
    QString m_brushStyle = QStringLiteral("pen");
    QColor m_brushColor = QColor("#dfe6ff");
    bool m_firstShow = true;

    // 视频首帧抓取
    QMediaPlayer *m_grabPlayer = nullptr;
    QVideoSink *m_grabSink = nullptr;
    QString m_grabbingAsset;
    QStringList m_grabQueue;
    QHash<QString, QImage> m_videoFrames;
};
