#pragma once

#include <QDialog>
#include <QImage>
#include <QVector>

class ProjectStore;
class ImagePreviewCanvas;
class QLabel;
class QSpinBox;
class QDoubleSpinBox;
class QSlider;
class QComboBox;
class QCheckBox;

// 图片预览 / 裁剪框选择
class ImagePreviewCanvas : public QWidget
{
    Q_OBJECT
public:
    enum Mode { CropMode, WandMode, PickMode };
    explicit ImagePreviewCanvas(QWidget *parent = nullptr);

    void setImage(const QImage &img);
    QImage image() const { return m_image; }
    QRect cropRect() const;
    void setCropRect(const QRect &r);
    void setMode(Mode m);
    void clearCrop();

signals:
    void cropChanged(const QRect &rect);
    void pixelClicked(const QPoint &imagePos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QPoint mapToImage(const QPointF &v) const;
    void updateTransform();

    QImage m_image;
    QRectF m_crop;
    Mode m_mode = CropMode;
    QPointF m_dragStart;
    QPointF m_dragCurrent;
    bool m_dragging = false;
    double m_scale = 1;
    QPointF m_offset;
};

// 图片处理：裁剪 / 抠图 / 调色 / 缩放
class ImageEditDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ImageEditDialog(ProjectStore *store, const QString &assetId, QWidget *parent = nullptr);

    QString newAssetId() const { return m_newAssetId; }

private:
    void applyCrop();
    void applyWand(const QPoint &pos);
    void applyChroma();
    void applyFeather();
    void applyAdjust();
    void applyResize();
    void pushHistory();
    void undo();
    void saveAsNew();
    void overwrite();
    void refreshInfo();

    ProjectStore *m_store;
    QString m_assetId;
    QImage m_original;
    QImage m_image;
    QVector<QImage> m_history;
    QColor m_pickedColor = QColor("#ffffff");
    QString m_newAssetId;
    bool m_keepAspect = true;

    ImagePreviewCanvas *m_preview = nullptr;
    QLabel *m_sizeLabel = nullptr;
    QLabel *m_colorSwatch = nullptr;
    QSpinBox *m_tolerance = nullptr;
    QSpinBox *m_feather = nullptr;
    QSlider *m_brightness = nullptr;
    QSlider *m_contrast = nullptr;
    QSlider *m_saturation = nullptr;
    QSlider *m_hue = nullptr;
    QSpinBox *m_width = nullptr;
    QSpinBox *m_height = nullptr;
};
