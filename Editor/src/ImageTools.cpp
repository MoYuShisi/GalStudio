#include "ImageTools.h"

#include "ProjectStore.h"
#include "Theme.h"

#include <QBuffer>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QQueue>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

// ============================================================
//  预览画布
// ============================================================
ImagePreviewCanvas::ImagePreviewCanvas(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(480, 360);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
}

void ImagePreviewCanvas::setImage(const QImage &img)
{
    m_image = img;
    m_crop = QRectF();
    updateTransform();
    update();
}

QRect ImagePreviewCanvas::cropRect() const
{
    return m_crop.normalized().toRect();
}

void ImagePreviewCanvas::setCropRect(const QRect &r)
{
    m_crop = r;
    update();
}

void ImagePreviewCanvas::clearCrop()
{
    m_crop = QRectF();
    update();
}

void ImagePreviewCanvas::setMode(Mode m)
{
    m_mode = m;
    setCursor(m == CropMode ? Qt::CrossCursor : Qt::PointingHandCursor);
}

void ImagePreviewCanvas::updateTransform()
{
    if (m_image.isNull()) {
        m_scale = 1;
        m_offset = QPointF(0, 0);
        return;
    }
    m_scale = std::min((width() - 24.0) / m_image.width(), (height() - 24.0) / m_image.height());
    m_scale = qMax(0.02, m_scale);
    m_offset = QPointF((width() - m_image.width() * m_scale) / 2.0,
                       (height() - m_image.height() * m_scale) / 2.0);
}

void ImagePreviewCanvas::resizeEvent(QResizeEvent *)
{
    updateTransform();
}

QPoint ImagePreviewCanvas::mapToImage(const QPointF &v) const
{
    return QPoint(int((v.x() - m_offset.x()) / m_scale), int((v.y() - m_offset.y()) / m_scale));
}

void ImagePreviewCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(0x1c, 0x1c, 0x1c));
    if (m_image.isNull())
        return;
    updateTransform();
    const QRectF target(m_offset.x(), m_offset.y(), m_image.width() * m_scale,
                        m_image.height() * m_scale);
    // 棋盘格底
    const int cell = 12;
    for (int y = 0; y < target.height(); y += cell) {
        for (int x = 0; x < target.width(); x += cell) {
            const bool alt = ((x / cell) + (y / cell)) % 2 == 0;
            p.fillRect(QRectF(target.left() + x, target.top() + y, cell, cell),
                       alt ? QColor(0x3a, 0x3a, 0x3a) : QColor(0x2e, 0x2e, 0x2e));
        }
    }
    p.drawImage(target, m_image);
    p.setPen(QColor(0x55, 0x55, 0x55));
    p.setBrush(Qt::NoBrush);
    p.drawRect(target);

    if (!m_crop.isEmpty()) {
        const QRectF view(m_offset.x() + m_crop.x() * m_scale, m_offset.y() + m_crop.y() * m_scale,
                          m_crop.width() * m_scale, m_crop.height() * m_scale);
        QPainterPath outside;
        outside.addRect(rect());
        QPainterPath inner;
        inner.addRect(view);
        p.fillPath(outside.subtracted(inner), QColor(0, 0, 0, 110));
        p.setPen(QPen(QColor(255, 255, 255), 1, Qt::DashLine));
        p.drawRect(view);
    }
}

void ImagePreviewCanvas::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_image.isNull())
        return;
    if (m_mode == CropMode) {
        m_dragging = true;
        m_dragStart = event->position();
        m_dragCurrent = event->position();
        m_crop = QRectF(m_dragStart, m_dragCurrent).normalized();
        update();
        return;
    }
    const QPoint imgPos = mapToImage(event->position());
    if (imgPos.x() >= 0 && imgPos.y() >= 0 && imgPos.x() < m_image.width()
        && imgPos.y() < m_image.height())
        emit pixelClicked(imgPos);
}

void ImagePreviewCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging)
        return;
    m_dragCurrent = event->position();
    QRectF r = QRectF(m_dragStart, m_dragCurrent).normalized();
    const QRectF target(m_offset.x(), m_offset.y(), m_image.width() * m_scale,
                        m_image.height() * m_scale);
    r = r.intersected(target);
    m_crop = QRectF((r.x() - m_offset.x()) / m_scale, (r.y() - m_offset.y()) / m_scale,
                    r.width() / m_scale, r.height() / m_scale);
    update();
}

void ImagePreviewCanvas::mouseReleaseEvent(QMouseEvent *)
{
    if (!m_dragging)
        return;
    m_dragging = false;
    emit cropChanged(cropRect());
}

// ============================================================
//  处理工具
// ============================================================
namespace {

int colorDistance(QRgb a, QRgb b)
{
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)),
                     std::abs(qBlue(a) - qBlue(b))});
}

QImage applyAdjustments(const QImage &src, int brightness, int contrast, int saturation, int hue)
{
    QImage out = src.convertToFormat(QImage::Format_ARGB32);
    const double b = brightness * 2.55;
    const double c = (259.0 * (contrast + 255.0)) / (255.0 * (259.0 - contrast));
    for (int y = 0; y < out.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x) {
            QColor col = QColor::fromRgba(line[x]);
            if (col.alpha() == 0)
                continue;
            double r = c * (col.red() - 128) + 128 + b;
            double g = c * (col.green() - 128) + 128 + b;
            double bl = c * (col.blue() - 128) + 128 + b;
            const double gray = 0.299 * r + 0.587 * g + 0.114 * bl;
            const double sat = 1.0 + saturation / 100.0;
            r = gray + (r - gray) * sat;
            g = gray + (g - gray) * sat;
            bl = gray + (bl - gray) * sat;
            QColor tmp(qBound(0, int(std::lround(r)), 255), qBound(0, int(std::lround(g)), 255),
                       qBound(0, int(std::lround(bl)), 255));
            if (hue != 0) {
                int h, s, v;
                tmp.getHsv(&h, &s, &v);
                tmp.setHsv((h + hue + 360) % 360, s, v);
            }
            tmp.setAlpha(col.alpha());
            line[x] = tmp.rgba();
        }
    }
    return out;
}

void blurAlpha(QImage &img, int radius)
{
    if (radius <= 0)
        return;
    img = img.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width();
    const int h = img.height();
    QVector<int> alpha(w * h);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x)
            alpha[y * w + x] = qAlpha(line[x]);
    }
    QVector<int> tmp(w * h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int sum = 0, count = 0;
            for (int d = -radius; d <= radius; ++d) {
                const int xx = x + d;
                if (xx < 0 || xx >= w)
                    continue;
                sum += alpha[y * w + xx];
                ++count;
            }
            tmp[y * w + x] = count ? sum / count : 0;
        }
    }
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y) {
            int sum = 0, count = 0;
            for (int d = -radius; d <= radius; ++d) {
                const int yy = y + d;
                if (yy < 0 || yy >= h)
                    continue;
                sum += tmp[yy * w + x];
                ++count;
            }
            alpha[y * w + x] = count ? sum / count : 0;
        }
    }
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb c = line[x];
            line[x] = qRgba(qRed(c), qGreen(c), qBlue(c), alpha[y * w + x]);
        }
    }
}

QString imageToDataUrl(const QImage &img)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    img.save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,%1").arg(QString::fromLatin1(bytes.toBase64()));
}

} // namespace

// ============================================================
//  图片编辑对话框
// ============================================================
ImageEditDialog::ImageEditDialog(ProjectStore *store, const QString &assetId, QWidget *parent)
    : QDialog(parent), m_store(store), m_assetId(assetId)
{
    setWindowTitle(QStringLiteral("图片编辑 - 裁剪 / 抠图 / 调色"));
    resize(1180, 760);
    setModal(true);

    const GalAsset *asset = store->project.asset(assetId);
    m_original = store->image(assetId);
    m_image = m_original;

    auto *mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(8);

    m_preview = new ImagePreviewCanvas(this);
    m_preview->setImage(m_image);
    mainLayout->addWidget(m_preview, 1);

    auto *side = new QWidget(this);
    side->setFixedWidth(300);    auto *sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->setSpacing(6);

    m_sizeLabel = new QLabel(side);
    m_sizeLabel->setStyleSheet(QStringLiteral("color:#9aa4b8;"));
    sideLayout->addWidget(m_sizeLabel);

    // 裁剪
    {
        auto *box = new QGroupBox(QStringLiteral("裁剪"), side);
        auto *layout = new QVBoxLayout(box);
        auto *hint = new QLabel(QStringLiteral("在左侧图片上拖动选择裁剪区域"), box);
        hint->setWordWrap(true);
        hint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
        layout->addWidget(hint);
        auto *row = new QHBoxLayout;
        auto *apply = new QPushButton(QStringLiteral("应用裁剪"), box);
        auto *clear = new QPushButton(QStringLiteral("清除选区"), box);
        row->addWidget(apply);
        row->addWidget(clear);
        layout->addLayout(row);
        sideLayout->addWidget(box);
        connect(apply, &QPushButton::clicked, this, &ImageEditDialog::applyCrop);
        connect(clear, &QPushButton::clicked, this, [this] { m_preview->clearCrop(); });
        connect(m_preview, &ImagePreviewCanvas::cropChanged, this, [this](const QRect &) {
            refreshInfo();
        });
    }

    // 抠图
    {
        auto *box = new QGroupBox(QStringLiteral("抠图 / 去背"), side);
        auto *form = new QFormLayout(box);
        auto *mode = new QComboBox(box);
        mode->addItem(QStringLiteral("魔棒点选（点击图片）"), 0);
        mode->addItem(QStringLiteral("颜色抠图（吸取颜色）"), 1);
        form->addRow(QStringLiteral("方式"), mode);
        m_tolerance = new QSpinBox(box);
        m_tolerance->setRange(0, 200);
        m_tolerance->setValue(28);
        form->addRow(QStringLiteral("容差"), m_tolerance);
        m_colorSwatch = new QLabel(box);
        m_colorSwatch->setFixedHeight(20);
        m_colorSwatch->setStyleSheet(QStringLiteral("background:#ffffff;border:1px solid #1a1a1a;"));
        form->addRow(QStringLiteral("吸取颜色"), m_colorSwatch);
        auto *applyColor = new QPushButton(QStringLiteral("应用颜色抠图"), box);
        form->addRow(applyColor);
        m_feather = new QSpinBox(box);
        m_feather->setRange(0, 24);
        m_feather->setValue(2);
        auto *featherRow = new QWidget(box);
        auto *fr = new QHBoxLayout(featherRow);
        fr->setContentsMargins(0, 0, 0, 0);
        fr->addWidget(m_feather);
        auto *featherBtn = new QPushButton(QStringLiteral("羽化边缘"), featherRow);
        fr->addWidget(featherBtn);
        form->addRow(QStringLiteral("边缘"), featherRow);
        sideLayout->addWidget(box);

        connect(mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, mode](int) {
            m_preview->setMode(mode->currentIndex() == 0 ? ImagePreviewCanvas::WandMode
                                                          : ImagePreviewCanvas::PickMode);
        });
        m_preview->setMode(ImagePreviewCanvas::WandMode);
        connect(m_preview, &ImagePreviewCanvas::pixelClicked, this,
                [this, mode](const QPoint &pos) {
                    if (mode->currentIndex() == 0) {
                        applyWand(pos);
                    } else {
                        if (m_image.valid(pos.x(), pos.y())) {
                            m_pickedColor = m_image.pixelColor(pos);
                            m_colorSwatch->setStyleSheet(
                                QStringLiteral("background:%1;border:1px solid #1a1a1a;")
                                    .arg(m_pickedColor.name()));
                        }
                    }
                });
        connect(applyColor, &QPushButton::clicked, this, &ImageEditDialog::applyChroma);
        connect(featherBtn, &QPushButton::clicked, this, &ImageEditDialog::applyFeather);
    }

    // 调色
    {
        auto *box = new QGroupBox(QStringLiteral("调色"), side);
        auto *form = new QFormLayout(box);
        auto makeSlider = [box, form](const QString &label, int lo, int hi) {
            auto *slider = new QSlider(Qt::Horizontal, box);
            slider->setRange(lo, hi);
            slider->setValue(0);
            form->addRow(label, slider);
            return slider;
        };
        m_brightness = makeSlider(QStringLiteral("亮度"), -100, 100);
        m_contrast = makeSlider(QStringLiteral("对比度"), -100, 100);
        m_saturation = makeSlider(QStringLiteral("饱和度"), -100, 100);
        m_hue = makeSlider(QStringLiteral("色相"), -180, 180);
        auto *apply = new QPushButton(QStringLiteral("应用调色"), box);
        form->addRow(apply);
        sideLayout->addWidget(box);
        connect(apply, &QPushButton::clicked, this, &ImageEditDialog::applyAdjust);
    }

    // 缩放
    {
        auto *box = new QGroupBox(QStringLiteral("缩放"), side);
        auto *form = new QFormLayout(box);
        m_width = new QSpinBox(box);
        m_width->setRange(1, 8192);
        m_width->setValue(m_image.width());
        m_height = new QSpinBox(box);
        m_height->setRange(1, 8192);
        m_height->setValue(m_image.height());
        form->addRow(QStringLiteral("宽"), m_width);
        form->addRow(QStringLiteral("高"), m_height);
        auto *keep = new QCheckBox(QStringLiteral("保持比例"), box);
        keep->setChecked(true);
        form->addRow(keep);
        auto *apply = new QPushButton(QStringLiteral("应用缩放"), box);
        form->addRow(apply);
        sideLayout->addWidget(box);
        connect(m_width, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, keep](int v) {
            if (keep->isChecked() && m_image.width() > 0) {
                const double ratio = double(m_image.height()) / m_image.width();
                m_height->blockSignals(true);
                m_height->setValue(qMax(1, int(v * ratio)));
                m_height->blockSignals(false);
            }
        });
        connect(m_height, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, keep](int v) {
            if (keep->isChecked() && m_image.height() > 0) {
                const double ratio = double(m_image.width()) / m_image.height();
                m_width->blockSignals(true);
                m_width->setValue(qMax(1, int(v * ratio)));
                m_width->blockSignals(false);
            }
        });
        connect(apply, &QPushButton::clicked, this, &ImageEditDialog::applyResize);
    }

    auto *undoBtn = new QPushButton(QStringLiteral("撤销上一步"), side);
    auto *resetBtn = new QPushButton(QStringLiteral("恢复原图"), side);
    sideLayout->addWidget(undoBtn);
    sideLayout->addWidget(resetBtn);
    connect(undoBtn, &QPushButton::clicked, this, &ImageEditDialog::undo);
    connect(resetBtn, &QPushButton::clicked, this, [this] {
        pushHistory();
        m_image = m_original;
        m_preview->setImage(m_image);
        refreshInfo();
    });
    sideLayout->addStretch(1);

    auto *sideScroll = new QScrollArea(this);
    sideScroll->setWidgetResizable(true);
    sideScroll->setFixedWidth(326);
    sideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sideScroll->setWidget(side);
    mainLayout->addWidget(sideScroll);

    // 底部按钮改为纵向排列在右侧最下方
    auto *saveNew = new QPushButton(QStringLiteral("保存为新素材"), side);
    saveNew->setStyleSheet(QStringLiteral("background:#1f66ad;border:1px solid #2d8ceb;padding:6px;"));
    auto *overwriteBtn = new QPushButton(QStringLiteral("覆盖原素材"), side);
    auto *cancelBtn = new QPushButton(QStringLiteral("取消"), side);
    sideLayout->addWidget(saveNew);
    sideLayout->addWidget(overwriteBtn);
    sideLayout->addWidget(cancelBtn);
    connect(saveNew, &QPushButton::clicked, this, &ImageEditDialog::saveAsNew);
    connect(overwriteBtn, &QPushButton::clicked, this, &ImageEditDialog::overwrite);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    setWindowTitle(QStringLiteral("图片编辑 - %1").arg(asset ? asset->name : QString()));
    refreshInfo();
}

void ImageEditDialog::refreshInfo()
{
    const QRect crop = m_preview->cropRect();
    QString text = QStringLiteral("当前图片 %1 × %2").arg(m_image.width()).arg(m_image.height());
    if (crop.width() > 0 && crop.height() > 0)
        text += QStringLiteral("    选区 %1 × %2").arg(crop.width()).arg(crop.height());
    m_sizeLabel->setText(text);
    if (m_width && m_height) {
        m_width->blockSignals(true);
        m_height->blockSignals(true);
        m_width->setValue(m_image.width());
        m_height->setValue(m_image.height());
        m_width->blockSignals(false);
        m_height->blockSignals(false);
    }
}

void ImageEditDialog::pushHistory()
{
    m_history.append(m_image);
    if (m_history.size() > 24)
        m_history.removeFirst();
}

void ImageEditDialog::undo()
{
    if (m_history.isEmpty())
        return;
    m_image = m_history.takeLast();
    m_preview->setImage(m_image);
    m_preview->setMode(ImagePreviewCanvas::WandMode);
    refreshInfo();
}

void ImageEditDialog::applyCrop()
{
    const QRect r = m_preview->cropRect();
    if (r.width() < 2 || r.height() < 2)
        return;
    pushHistory();
    m_image = m_image.copy(r.intersected(m_image.rect()));
    m_preview->setImage(m_image);
    m_preview->setMode(ImagePreviewCanvas::WandMode);
    refreshInfo();
}

void ImageEditDialog::applyWand(const QPoint &pos)
{
    if (!m_image.valid(pos.x(), pos.y()))
        return;
    pushHistory();
    QImage img = m_image.convertToFormat(QImage::Format_ARGB32);
    const QRgb seed = img.pixel(pos);
    const int tol = m_tolerance->value();
    const int w = img.width();
    const int h = img.height();
    QVector<bool> visited(w * h, false);
    QQueue<QPoint> queue;
    queue.enqueue(pos);
    visited[pos.y() * w + pos.x()] = true;
    while (!queue.isEmpty()) {
        const QPoint p = queue.dequeue();
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(p.y()));
        if (colorDistance(line[p.x()], seed) > tol)
            continue;
        line[p.x()] = qRgba(qRed(line[p.x()]), qGreen(line[p.x()]), qBlue(line[p.x()]), 0);
        const QPoint neighbors[4] = {QPoint(p.x() + 1, p.y()), QPoint(p.x() - 1, p.y()),
                                     QPoint(p.x(), p.y() + 1), QPoint(p.x(), p.y() - 1)};
        for (const QPoint &n : neighbors) {
            if (n.x() < 0 || n.y() < 0 || n.x() >= w || n.y() >= h)
                continue;
            const size_t idx = size_t(n.y()) * w + n.x();
            if (visited[idx])
                continue;
            visited[idx] = true;
            queue.enqueue(n);
        }
    }
    m_image = img;
    m_preview->setImage(m_image);
    m_preview->setMode(ImagePreviewCanvas::WandMode);
    refreshInfo();
}

void ImageEditDialog::applyChroma()
{
    pushHistory();
    QImage img = m_image.convertToFormat(QImage::Format_ARGB32);
    const QRgb key = m_pickedColor.rgb();
    const int tol = m_tolerance->value();
    for (int y = 0; y < img.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(line[x]) == 0)
                continue;
            if (colorDistance(line[x], key) <= tol)
                line[x] = qRgba(qRed(line[x]), qGreen(line[x]), qBlue(line[x]), 0);
        }
    }
    m_image = img;
    m_preview->setImage(m_image);
    m_preview->setMode(ImagePreviewCanvas::WandMode);
    refreshInfo();
}

void ImageEditDialog::applyFeather()
{
    const int radius = m_feather->value();
    if (radius <= 0)
        return;
    pushHistory();
    blurAlpha(m_image, radius);
    m_preview->setImage(m_image);
    m_preview->setMode(ImagePreviewCanvas::WandMode);
    refreshInfo();
}

void ImageEditDialog::applyAdjust()
{
    pushHistory();
    m_image = applyAdjustments(m_image, m_brightness->value(), m_contrast->value(),
                               m_saturation->value(), m_hue->value());
    m_brightness->setValue(0);
    m_contrast->setValue(0);
    m_saturation->setValue(0);
    m_hue->setValue(0);
    m_preview->setImage(m_image);
    m_preview->setMode(ImagePreviewCanvas::WandMode);
    refreshInfo();
}

void ImageEditDialog::applyResize()
{
    const int w = m_width->value();
    const int h = m_height->value();
    if (w <= 0 || h <= 0)
        return;
    pushHistory();
    m_image = m_image.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    m_preview->setImage(m_image);
    m_preview->setMode(ImagePreviewCanvas::WandMode);
    refreshInfo();
}

void ImageEditDialog::saveAsNew()
{
    const GalAsset *asset = m_store->project.asset(m_assetId);
    const QString base = asset ? asset->name : QStringLiteral("图片");
    m_store->pushUndo();
    m_newAssetId = m_store->addAsset(base + QStringLiteral(" 处理"), "image",
                                     imageToDataUrl(m_image));
    accept();
}

void ImageEditDialog::overwrite()
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    m_image.save(&buffer, "PNG");
    m_store->pushUndo();
    m_store->replaceAssetData(m_assetId, bytes, "image/png");
    accept();
}
