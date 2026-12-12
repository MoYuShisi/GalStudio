#include "Canvas.h"
#include "Theme.h"

#include <QApplication>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QLineF>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QBuffer>
#include <QPainterPath>
#include <QShowEvent>
#include <QTextLayout>
#include <QTextOption>
#include <QTimer>
#include <QWheelEvent>

#include <QMediaPlayer>
#include <QVideoFrame>
#include <QVideoSink>

#include <cmath>

// ============================================================
//  颜色 / 渐变 / 文字等绘制辅助
// ============================================================
namespace {

QColor parseColor(const QString &s, const QColor &def = Qt::transparent)
{
    if (s.isEmpty())
        return def;
    if (s == QLatin1String("transparent"))
        return Qt::transparent;
    if (s.startsWith(QLatin1Char('#'))) {
        // #RRGGBBAA
        if (s.size() == 9) {
            bool ok = false;
            const int r = s.mid(1, 2).toInt(&ok, 16);
            const int g = s.mid(3, 2).toInt(&ok, 16);
            const int b = s.mid(5, 2).toInt(&ok, 16);
            const int a = s.mid(7, 2).toInt(&ok, 16);
            return QColor(r, g, b, a);
        }
        const QColor c(s);
        if (c.isValid())
            return c;
    }
    const QColor c(s);
    return c.isValid() ? c : def;
}

QString fontFamilyFor(const GalElement &e, ProjectStore *store)
{
    if (e.font.startsWith(QLatin1String("as_")) && store) {
        const QString fam = store->fontFamily(e.font);
        if (!fam.isEmpty())
            return fam;
    }
    if (e.font == QLatin1String("serif"))
        return QStringLiteral("SimSun");
    if (e.font == QLatin1String("mono"))
        return QStringLiteral("Consolas");
    if (e.font == QLatin1String("sans"))
        return QStringLiteral("Microsoft YaHei UI");
    return e.font;
}

QFont fontFor(const GalElement &e, ProjectStore *store, double scale = 1.0)
{
    QFont f(fontFamilyFor(e, store));
    f.setPixelSize(qMax(1, int(std::lround(e.fontSize * scale))));
    f.setWeight(QFont::Weight(qBound(1, e.weight, 1000)));
    f.setItalic(e.italic);
    if (e.letterSpacing != 0)
        f.setLetterSpacing(QFont::AbsoluteSpacing, e.letterSpacing * scale);
    return f;
}

QLinearGradient gradientFor(const QRectF &r, const QColor &from, const QColor &to, double angleDeg)
{
    const double rad = angleDeg * M_PI / 180.0;
    const QPointF c = r.center();
    const double len = std::max(r.width(), r.height()) * 0.5;
    const QPointF dir(std::cos(rad), std::sin(rad));
    QLinearGradient g(c - dir * len, c + dir * len);
    g.setColorAt(0, from);
    g.setColorAt(1, to);
    return g;
}

QPainterPath shapePath(const GalElement &e)
{
    QPainterPath path;
    const QRectF r(0, 0, e.w, e.h);
    if (e.shape == QLatin1String("ellipse")) {
        path.addEllipse(r);
        return path;
    }
    if (e.shape == QLatin1String("triangle")) {
        QPolygonF poly;
        poly << QPointF(e.w / 2, 0) << QPointF(e.w, e.h) << QPointF(0, e.h);
        path.addPolygon(poly);
        path.closeSubpath();
        return path;
    }
    if (e.shape == QLatin1String("star")) {
        QPolygonF poly;
        const QPointF c(e.w / 2, e.h / 2);
        const double rout = std::min(e.w, e.h) / 2;
        const double rin = rout * 0.45;
        for (int i = 0; i < 10; ++i) {
            const double a = -M_PI / 2 + i * M_PI / 5;
            const double rr = (i % 2 == 0) ? rout : rin;
            poly << QPointF(c.x() + std::cos(a) * rr, c.y() + std::sin(a) * rr);
        }
        path.addPolygon(poly);
        path.closeSubpath();
        return path;
    }
    if (e.shape == QLatin1String("polygon") && e.points.size() >= 2) {
        QPolygonF poly;
        for (const QPointF &p : e.points)
            poly << QPointF(p.x() * e.w, p.y() * e.h);
        path.addPolygon(poly);
        path.closeSubpath();
        return path;
    }
    if (e.shape == QLatin1String("line") && e.points.size() >= 2) {
        path.moveTo(e.points.first().x() * e.w, e.points.first().y() * e.h);
        for (int i = 1; i < e.points.size(); ++i)
            path.lineTo(e.points[i].x() * e.w, e.points[i].y() * e.h);
        return path;
    }
    if (e.radius > 0.5) {
        path.addRoundedRect(r, e.radius, e.radius);
    } else {
        path.addRect(r);
    }
    return path;
}

void drawTextLayout(QPainter &p, const QString &text, const QRectF &rect, const QFont &font,
                    const QColor &color, const QString &align, double lineHeight,
                    bool shadow, const QColor &shadowColor, double strokeW, const QColor &strokeColor)
{
    if (text.isEmpty())
        return;
    p.save();
    p.setFont(font);
    const QFontMetricsF fm(font);
    const double lineH = font.pixelSize() * qMax(0.7, lineHeight);
    const Qt::Alignment al = align == QLatin1String("center") ? Qt::AlignHCenter
                             : align == QLatin1String("right") ? Qt::AlignRight
                                                               : Qt::AlignLeft;

    QVector<QTextLayout *> layouts;
    double y = 0;
    const QStringList paras = text.split(QLatin1Char('\n'));
    for (const QString &para : paras) {
        auto *layout = new QTextLayout(para, font);
        QTextOption opt;
        opt.setAlignment(al);
        opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout->setTextOption(opt);
        layout->beginLayout();
        while (true) {
            QTextLine line = layout->createLine();
            if (!line.isValid())
                break;
            line.setLineWidth(qMax(1.0, rect.width()));
            line.setPosition(QPointF(0, y));
            y += lineH;
        }
        layout->endLayout();
        layouts.append(layout);
    }

    auto drawAll = [&](const QPointF &off) {
        for (QTextLayout *layout : layouts)
            layout->draw(&p, rect.topLeft() + off);
    };

    if (shadow) {
        QColor sc = shadowColor;
        if (sc.alpha() == 255)
            sc.setAlpha(120);
        p.setPen(sc);
        drawAll(QPointF(2, 2));
    }
    if (strokeW > 0.1) {
        p.setPen(QPen(strokeColor, strokeW, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const double o = strokeW * 0.9;
        drawAll(QPointF(o, 0));
        drawAll(QPointF(-o, 0));
        drawAll(QPointF(0, o));
        drawAll(QPointF(0, -o));
        drawAll(QPointF(o, o));
        drawAll(QPointF(-o, -o));
        drawAll(QPointF(o, -o));
        drawAll(QPointF(-o, o));
    }
    p.setPen(color);
    drawAll(QPointF(0, 0));

    qDeleteAll(layouts);
    p.restore();
}

// 边缘羽化（mask = soft）
QImage featheredImage(const QImage &src, double edgeRatio)
{
    if (src.isNull())
        return src;
    QImage out = src.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int w = out.width();
    const int h = out.height();
    const int edgeX = qMax(1, int(w * edgeRatio));
    const int edgeY = qMax(1, int(h * edgeRatio));
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        double fy = 1.0;
        if (y < edgeY)
            fy = double(y) / edgeY;
        else if (y > h - edgeY)
            fy = double(h - 1 - y) / edgeY;
        if (fy >= 0.999)
            continue;
        for (int x = 0; x < w; ++x) {
            double fx = 1.0;
            if (x < edgeX)
                fx = double(x) / edgeX;
            else if (x > w - edgeX)
                fx = double(w - 1 - x) / edgeX;
            const double f = std::min(fx, fy);
            if (f >= 0.999)
                continue;
            const int a = int(qAlpha(line[x]) * f);
            line[x] = qRgba(qRed(line[x]), qGreen(line[x]), qBlue(line[x]), a);
        }
    }
    return out;
}

QImage scaledFit(const QImage &img, const QRectF &target, const QString &fit)
{
    if (img.isNull())
        return img;
    const double iw = img.width();
    const double ih = img.height();
    double dw = target.width();
    double dh = target.height();
    double sx = dw / iw;
    double sy = dh / ih;
    if (fit == QLatin1String("cover")) {
        const double s = std::max(sx, sy);
        dw = iw * s;
        dh = ih * s;
    } else if (fit == QLatin1String("contain")) {
        const double s = std::min(sx, sy);
        dw = iw * s;
        dh = ih * s;
    } else if (fit == QLatin1String("fill") || fit == QLatin1String("stretch")) {
        // 拉伸
    } else {
        const double s = std::min(sx, sy);
        dw = iw * s;
        dh = ih * s;
    }
    QImage scaled = img;
    const int maxSide = 2048;
    if (dw > maxSide || dh > maxSide) {
        const double s = maxSide / std::max(dw, dh);
        dw *= s;
        dh *= s;
    }
    scaled = img.scaled(qMax(1, int(dw)), qMax(1, int(dh)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return scaled;
}

// 缓存放大后的图片，避免每帧重复缩放
QImage cachedImage(const QString &assetId, const QImage &base, const QSize &size,
                   const QString &fit, const QString &mask, double blur)
{
    static QHash<QString, QImage> cache;
    const QString key = QStringLiteral("%1|%2x%3|%4|%5|%6")
                            .arg(assetId)
                            .arg(size.width())
                            .arg(size.height())
                            .arg(fit)
                            .arg(mask)
                            .arg(int(blur));
    if (cache.contains(key))
        return cache.value(key);
    QImage img = scaledFit(base, QRectF(QPointF(0, 0), QSizeF(size)), fit);
    if (blur > 0.5) {
        const int f = qBound(1, int(blur / 3.0), 24);
        img = img.scaled(qMax(1, img.width() / f), qMax(1, img.height() / f),
                         Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                  .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (mask == QLatin1String("soft"))
        img = featheredImage(img, 0.06);
    if (cache.size() > 32)
        cache.clear();
    cache.insert(key, img);
    return img;
}

} // namespace

// ============================================================
//  构造
// ============================================================
StageCanvas::StageCanvas(ProjectStore *store, QWidget *parent)
    : QWidget(parent), m_store(store)
{
    setMouseTracking(true);
    setAcceptDrops(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    if (m_store && !m_store->project.scenes.isEmpty())
        m_sceneId = m_store->project.scenes.first().id;
    m_zoom = 0.4;
}

GalScene *StageCanvas::currentScene()
{
    if (!m_store)
        return nullptr;
    return m_store->project.scene(m_sceneId);
}

void StageCanvas::setScene(const QString &sceneId)
{
    m_sceneId = sceneId;
    m_selection.clear();
    emit selectionChanged();
    refresh();
}

void StageCanvas::setSelection(const QVector<QString> &ids)
{
    m_selection = ids;
    emit selectionChanged();
    update();
}

void StageCanvas::selectOnly(const QString &id)
{
    m_selection.clear();
    if (!id.isEmpty())
        m_selection.append(id);
    emit selectionChanged();
    update();
}

void StageCanvas::setTool(Tool t)
{
    m_tool = t;
    switch (t) {
    case Hand:
        setCursor(Qt::OpenHandCursor);
        break;
    case Select:
        setCursor(Qt::ArrowCursor);
        break;
    default:
        setCursor(Qt::CrossCursor);
        break;
    }
    emit toolChanged(t);
    if (t == Brush)
        emit statusMessage(QStringLiteral("画笔：在右侧「工具」面板设置颜色/粗细/样式，按住左键在画布上拖动绘制"));
    else if (t == Hand)
        emit statusMessage(QStringLiteral("手：拖动平移画布，Ctrl+滚轮缩放"));
    update();
}

void StageCanvas::setZoom(double z)
{
    const double old = m_zoom;
    m_zoom = qBound(0.05, z, 8.0);
    if (!qFuzzyCompare(old, m_zoom))
        emit zoomChanged(m_zoom);
    update();
}

void StageCanvas::zoomBy(double factor, QPoint viewAnchor)
{
    const QPointF before = viewAnchor.x() < 0
                               ? QPointF(width() / 2.0, height() / 2.0)
                               : QPointF(viewAnchor);
    const QPointF stage = viewToStage(before);
    setZoom(m_zoom * factor);
    const QRectF r = stageRect();
    const QPointF after(stage.x() * m_zoom + r.left(), stage.y() * m_zoom + r.top());
    m_pan += before - after;
    update();
}

void StageCanvas::zoomToFit()
{
    if (!m_store)
        return;
    const double sx = (width() - 80.0) / m_store->project.stageW;
    const double sy = (height() - 80.0) / m_store->project.stageH;
    m_pan = QPointF(0, 0);
    setZoom(qBound(0.05, std::min(sx, sy), 4.0));
    update();
}

void StageCanvas::resetView()
{
    m_pan = QPointF(0, 0);
    setZoom(1.0);
}

void StageCanvas::refresh()
{
    update();
}

// ============================================================
//  坐标变换
// ============================================================
QRectF StageCanvas::stageRect() const
{
    if (!m_store)
        return QRectF();
    const double w = m_store->project.stageW * m_zoom;
    const double h = m_store->project.stageH * m_zoom;
    return QRectF((width() - w) / 2.0 + m_pan.x(), (height() - h) / 2.0 + m_pan.y(), w, h);
}

QPointF StageCanvas::viewToStage(const QPointF &v) const
{
    const QRectF r = stageRect();
    return QPointF((v.x() - r.left()) / m_zoom, (v.y() - r.top()) / m_zoom);
}

QPointF StageCanvas::stageToView(const QPointF &s) const
{
    const QRectF r = stageRect();
    return QPointF(r.left() + s.x() * m_zoom, r.top() + s.y() * m_zoom);
}

QRectF StageCanvas::elementStageRect(const GalElement &e) const
{
    return QRectF(e.x, e.y, e.w, e.h);
}

QPointF StageCanvas::elementCenterStage(const GalElement &e) const
{
    return QPointF(e.x + e.w / 2.0, e.y + e.h / 2.0);
}

static QPointF rotatePoint(const QPointF &p, const QPointF &center, double deg)
{
    const double rad = deg * M_PI / 180.0;
    const double c = std::cos(rad), s = std::sin(rad);
    const QPointF d = p - center;
    return center + QPointF(d.x() * c - d.y() * s, d.x() * s + d.y() * c);
}

static QPointF elementLocalToStage(const GalElement &e, const QPointF &local)
{
    const QPointF c(e.x + e.w / 2.0, e.y + e.h / 2.0);
    return rotatePoint(QPointF(e.x + local.x(), e.y + local.y()), c, e.rotation);
}

QPolygonF StageCanvas::elementViewCorners(const GalElement &e) const
{
    QPolygonF poly;
    poly << stageToView(elementLocalToStage(e, QPointF(0, 0)))
         << stageToView(elementLocalToStage(e, QPointF(e.w, 0)))
         << stageToView(elementLocalToStage(e, QPointF(e.w, e.h)))
         << stageToView(elementLocalToStage(e, QPointF(0, e.h)));
    return poly;
}

QVector<QPointF> StageCanvas::handlePointsView(const GalElement &e) const
{
    const double w = e.w, h = e.h;
    const QVector<QPointF> locals = {
        {0, 0}, {w / 2, 0}, {w, 0}, {w, h / 2},
        {w, h}, {w / 2, h}, {0, h}, {0, h / 2}
    };
    QVector<QPointF> out;
    for (const QPointF &l : locals)
        out.append(stageToView(elementLocalToStage(e, l)));
    return out;
}

int StageCanvas::handleAt(const QPointF &viewPos, const GalElement &e) const
{
    const QVector<QPointF> pts = handlePointsView(e);
    for (int i = 0; i < pts.size(); ++i) {
        if (QLineF(pts[i], viewPos).length() <= 6.0)
            return i;
    }
    return -1;
}

bool StageCanvas::rotateHandleAt(const QPointF &viewPos, const GalElement &e) const
{
    const QPointF topMid = stageToView(elementLocalToStage(e, QPointF(e.w / 2, 0)));
    const QPointF topCenter = elementCenterStage(e);
    QPointF dir = topMid - stageToView(topCenter);
    const double len = std::hypot(dir.x(), dir.y());
    if (len < 0.001)
        return false;
    dir /= len;
    const QPointF handle = topMid + dir * 22.0;
    return QLineF(handle, viewPos).length() <= 8.0;
}

QString StageCanvas::hitElementId(const QPointF &stagePos) const
{
    GalScene *sc = const_cast<StageCanvas *>(this)->currentScene();
    if (!sc)
        return QString();
    for (int i = sc->elements.size() - 1; i >= 0; --i) {
        const GalElement &e = sc->elements[i];
        if (!e.visible || e.locked)
            continue;
        const QPointF local = rotatePoint(stagePos, elementCenterStage(e), -e.rotation);
        if (QRectF(e.x, e.y, e.w, e.h).contains(local))
            return e.id;
    }
    return QString();
}

// ============================================================
//  绘制
// ============================================================
void StageCanvas::paintBackground(QPainter &p, const GalScene &scene, ProjectStore *store,
                                  const QRectF &r, const QImage *videoFrame)
{
    p.save();
    p.setClipRect(r);
    const GalBackground &bg = scene.bg;
    if (bg.type == QLatin1String("color")) {
        p.fillRect(r, parseColor(bg.color, QColor("#101018")));
    } else if (bg.type == QLatin1String("gradient")) {
        p.fillRect(r, gradientFor(r, parseColor(bg.from, QColor("#1b2438")),
                                  parseColor(bg.to, QColor("#0d1120")), bg.angle));
    } else if (bg.type == QLatin1String("video")) {
        if (videoFrame && !videoFrame->isNull()) {
            const QImage img = scaledFit(*videoFrame, r, bg.fit);
            p.drawImage(QPointF(r.center().x() - img.width() / 2.0,
                                r.center().y() - img.height() / 2.0), img);
        } else {
            p.fillRect(r, QColor("#0b0b12"));
            p.setPen(QColor("#6f7a95"));
            QFont f(QStringLiteral("Microsoft YaHei UI"));
            f.setPixelSize(qMax(10, int(r.height() * 0.03)));
            p.setFont(f);
            p.drawText(r, Qt::AlignCenter, QStringLiteral("视频背景"));
        }
    } else {
        QImage img = store ? store->image(bg.assetId) : QImage();
        if (img.isNull()) {
            p.fillRect(r, parseColor(bg.color, QColor("#141420")));
        } else {
            if (bg.blur > 0.5) {
                const int f = qBound(1, int(bg.blur / 3.0), 30);
                img = img.scaled(qMax(1, img.width() / f), qMax(1, img.height() / f),
                                 Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            }
            const QImage scaled = scaledFit(img, r, bg.fit);
            p.drawImage(QPointF(r.center().x() - scaled.width() / 2.0,
                                r.center().y() - scaled.height() / 2.0), scaled);
        }
    }
    if (bg.dim > 0.001) {
        QColor dim(0, 0, 0);
        dim.setAlphaF(qBound(0.0, bg.dim, 1.0));
        p.fillRect(r, dim);
    }
    p.restore();
}

void StageCanvas::paintElement(QPainter &p, const GalElement &e, RenderContext &ctx)
{
    if (e.type == QLatin1String("video")) {
        QImage frame;
        if (ctx.videoFrames && ctx.videoFrames->contains(e.assetId))
            frame = ctx.videoFrames->value(e.assetId);
        else if (ctx.store)
            frame = ctx.store->videoPoster(e.assetId);
        p.save();
        p.setOpacity(p.opacity() * e.opacity);
        if (!frame.isNull()) {
            const QImage img = cachedImage(e.assetId, frame, QSize(int(e.w), int(e.h)), e.fit,
                                           QStringLiteral("none"), e.blur);
            if (e.flipX || e.flipY) {
                p.translate(e.flipX ? e.w : 0, e.flipY ? e.h : 0);
                p.scale(e.flipX ? -1 : 1, e.flipY ? -1 : 1);
            }
            p.drawImage(QPointF(qMax(0.0, (e.w - img.width()) / 2.0),
                                qMax(0.0, (e.h - img.height()) / 2.0)), img);
        } else {
            p.fillRect(QRectF(0, 0, e.w, e.h), QColor(12, 12, 20, 220));
            p.setPen(QColor("#7e8bb0"));
            QFont f(QStringLiteral("Microsoft YaHei UI"));
            f.setPixelSize(qMax(10, int(e.h * 0.08)));
            p.setFont(f);
            p.drawText(QRectF(0, 0, e.w, e.h), Qt::AlignCenter, QStringLiteral("▶  视频"));
        }
        if (e.strokeWidth > 0) {
            p.setPen(QPen(parseColor(e.stroke), e.strokeWidth));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(0, 0, e.w, e.h));
        }
        p.restore();
        return;
    }

    if (e.type == QLatin1String("draw")) {
        p.save();
        p.setOpacity(p.opacity() * e.opacity);
        QPainterPath path;
        if (e.points.size() >= 2) {
            path.moveTo(e.points.first().x() * e.w, e.points.first().y() * e.h);
            for (int i = 1; i < e.points.size(); ++i)
                path.lineTo(e.points[i].x() * e.w, e.points[i].y() * e.h);
        }
        QColor col = parseColor(e.stroke, QColor("#eef2ff"));
        double width = qMax(0.5, e.strokeWidth);
        if (e.brush == QLatin1String("marker")) {
            col.setAlpha(150);
            width = qMax(2.0, e.strokeWidth * 2.0);
        } else if (e.brush == QLatin1String("highlighter")) {
            col.setAlpha(70);
            width = qMax(6.0, e.strokeWidth * 4.0);
        }
        QPen pen(col, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.restore();
        return;
    }

    if (e.type == QLatin1String("name")) {
        p.save();
        p.setOpacity(p.opacity() * e.opacity);
        const QPainterPath path = shapePath(e);
        const QImage skin = (!e.assetId.isEmpty() && ctx.store) ? ctx.store->image(e.assetId)
                                                               : QImage();
        if (!skin.isNull()) {
            const QImage img = cachedImage(e.assetId, skin, QSize(int(e.w), int(e.h)), e.fit,
                                           QStringLiteral("none"), 0);
            p.save();
            p.setClipPath(path);
            p.drawImage(QPointF((e.w - img.width()) / 2.0, (e.h - img.height()) / 2.0), img);
            p.restore();
            if (e.strokeWidth > 0) {
                p.setPen(QPen(parseColor(e.stroke), e.strokeWidth));
                p.setBrush(Qt::NoBrush);
                p.drawPath(path);
            }
        } else {
            p.setPen(e.strokeWidth > 0 ? QPen(parseColor(e.stroke), e.strokeWidth) : Qt::NoPen);
            p.setBrush(parseColor(e.fill, QColor(238, 242, 255, 235)));
            p.drawPath(path);
        }
        GalElement nameEl = e;
        nameEl.align = "center";
        nameEl.lineHeight = 1.1;
        const QString shown = ctx.nameSpeaker.isEmpty()
                                  ? (e.text.isEmpty() ? QStringLiteral("名字") : e.text)
                                  : ctx.nameSpeaker;
        drawTextLayout(p, shown,
                       QRectF(e.paddingX + 10, e.paddingY,
                              qMax(10.0, e.w - e.paddingX * 2 - 20),
                              qMax(10.0, e.h - e.paddingY * 2)),
                       fontFor(nameEl, ctx.store), parseColor(e.color, QColor("#28314a")),
                       QStringLiteral("center"), 1.1, false, Qt::black, 0, Qt::black);
        p.restore();
        return;
    }

    if (e.type == QLatin1String("dialogue")) {
        p.save();
        p.setOpacity(p.opacity() * e.opacity);
        const QRectF r(0, 0, e.w, e.h);
        QPainterPath path = shapePath(e);
        const QImage skin = (!e.assetId.isEmpty() && ctx.store) ? ctx.store->image(e.assetId)
                                                               : QImage();
        if (!skin.isNull()) {
            // 外部皮肤图片作为对话框外观
            const QImage img = cachedImage(e.assetId, skin, QSize(int(e.w), int(e.h)), e.fit,
                                           QStringLiteral("none"), 0);
            p.save();
            p.setClipPath(path);
            p.drawImage(QPointF((e.w - img.width()) / 2.0, (e.h - img.height()) / 2.0), img);
            p.restore();
            if (e.strokeWidth > 0) {
                p.setPen(QPen(parseColor(e.stroke), e.strokeWidth));
                p.setBrush(Qt::NoBrush);
                p.drawPath(path);
            }
        } else {
            // 阴影
            if (e.shadowOn) {
                QColor sc = parseColor(e.shadowColor, QColor(0, 0, 0, 160));
                for (int i = 1; i <= 6; ++i) {
                    QColor c = sc;
                    c.setAlphaF(0.05);
                    p.setPen(QPen(c, e.shadowBlur * i / 6.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.setBrush(Qt::NoBrush);
                    p.drawPath(path.translated(e.shadowX, e.shadowY));
                }
            }
            p.setPen(e.strokeWidth > 0 ? QPen(parseColor(e.stroke), e.strokeWidth) : Qt::NoPen);
            p.setBrush(parseColor(e.fill, QColor(20, 20, 28, 220)));
            p.drawPath(path);
        }

        const double padX = 30 + e.paddingX;
        const double padY = 22 + e.paddingY;
        double top = padY;
        const QColor txtCol = parseColor(e.color, QColor("#e8e8f0"));
        if (!ctx.speaker.isEmpty()) {
            GalElement nameEl = e;
            nameEl.fontSize = e.fontSize * 0.68;
            nameEl.weight = 700;
            nameEl.italic = false;
            nameEl.letterSpacing = 1.0;
            drawTextLayout(p, ctx.speaker, QRectF(padX, top, e.w - padX * 2, nameEl.fontSize * 1.6),
                           fontFor(nameEl, ctx.store), QColor("#9fc0f0"), e.align, 1.2,
                           false, Qt::black, 0, Qt::black);
            top += nameEl.fontSize * 1.7;
        }
        const QString shown = ctx.dialogueText.isEmpty() ? e.text : ctx.dialogueText;
        drawTextLayout(p, shown, QRectF(padX, top, qMax(10.0, e.w - padX * 2),
                                        qMax(10.0, e.h - top - padY)),
                       fontFor(e, ctx.store), txtCol, e.align, e.lineHeight,
                       e.textShadow, parseColor(e.textStrokeColor, QColor(0, 0, 0, 120)),
                       e.textStrokeWidth, parseColor(e.textStrokeColor, QColor("#1b2233")));
        p.restore();
        return;
    }

    if (e.type == QLatin1String("text")) {
        p.save();
        p.setOpacity(p.opacity() * e.opacity);
        const QImage skin = (!e.assetId.isEmpty() && ctx.store) ? ctx.store->image(e.assetId)
                                                               : QImage();
        if (!skin.isNull()) {
            const QImage img = cachedImage(e.assetId, skin, QSize(int(e.w), int(e.h)), e.fit,
                                           QStringLiteral("none"), 0);
            p.drawImage(QPointF((e.w - img.width()) / 2.0, (e.h - img.height()) / 2.0), img);
        } else {
            const QColor bg = parseColor(e.bgColor);
            if (bg.alpha() > 0)
                p.fillRect(QRectF(0, 0, e.w, e.h), bg);
        }
        const QColor col = parseColor(e.color, QColor("#1b2233"));
        drawTextLayout(p, e.text, QRectF(e.paddingX, e.paddingY,
                                         std::max(10.0, e.w - e.paddingX * 2),
                                         std::max(10.0, e.h - e.paddingY * 2)),
                       fontFor(e, ctx.store), col, e.align, e.lineHeight,
                       e.textShadow, parseColor(e.textStrokeColor, QColor(0, 0, 0, 120)),
                       e.textStrokeWidth, parseColor(e.textStrokeColor, QColor("#1b2233")));
        p.restore();
        return;
    }

    if (e.type == QLatin1String("image")) {
        const QImage img = ctx.store ? ctx.store->image(e.assetId) : QImage();
        p.save();
        p.setOpacity(p.opacity() * e.opacity);
        if (img.isNull()) {
            p.fillRect(QRectF(0, 0, e.w, e.h), QColor(40, 40, 48, 180));
            p.setPen(QColor("#8a8a96"));
            QFont f = fontFor(e, ctx.store, 0.5);
            p.setFont(f);
            p.drawText(QRectF(0, 0, e.w, e.h), Qt::AlignCenter, QStringLiteral("无图片"));
        } else {
            const QImage scaled = cachedImage(e.assetId, img, QSize(int(e.w), int(e.h)), e.fit,
                                              e.mask, e.blur);
            if (e.flipX || e.flipY) {
                p.translate(e.flipX ? e.w : 0, e.flipY ? e.h : 0);
                p.scale(e.flipX ? -1 : 1, e.flipY ? -1 : 1);
            }
            p.drawImage(QPointF((e.w - scaled.width()) / 2.0, (e.h - scaled.height()) / 2.0),
                        scaled);
        }
        if (e.strokeWidth > 0) {
            p.setPen(QPen(parseColor(e.stroke), e.strokeWidth));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(0, 0, e.w, e.h));
        }
        p.restore();
        return;
    }

    // shape
    p.save();
    p.setOpacity(p.opacity() * e.opacity);
    const QPainterPath path = shapePath(e);
    const QImage skin = (!e.assetId.isEmpty() && ctx.store) ? ctx.store->image(e.assetId)
                                                           : QImage();
    if (!skin.isNull()) {
        const QImage img = cachedImage(e.assetId, skin, QSize(int(e.w), int(e.h)), e.fit,
                                       QStringLiteral("none"), 0);
        p.save();
        p.setClipPath(path);
        p.drawImage(QPointF((e.w - img.width()) / 2.0, (e.h - img.height()) / 2.0), img);
        p.restore();
        p.setBrush(Qt::NoBrush);
    } else if (e.fillType == QLatin1String("gradient")) {
        QLinearGradient g = gradientFor(QRectF(0, 0, e.w, e.h), parseColor(e.gradientFrom),
                                        parseColor(e.gradientTo), e.gradientAngle);
        p.setBrush(g);
    } else if (e.fillType == QLatin1String("none")) {
        p.setBrush(Qt::NoBrush);
    } else {
        p.setBrush(parseColor(e.fill));
    }
    p.setPen(e.strokeWidth > 0 ? QPen(parseColor(e.stroke), e.strokeWidth, Qt::SolidLine,
                                      Qt::RoundCap, Qt::RoundJoin)
                               : Qt::NoPen);
    p.drawPath(path);
    p.restore();
}

void StageCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Theme::CanvasBg);
    if (!m_store)
        return;

    const QRectF sr = stageRect();
    p.fillRect(sr.translated(4, 4), QColor(0, 0, 0, 120));

    GalScene *sc = currentScene();
    if (!sc) {
        p.setPen(Theme::TextDim);
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("没有场景"));
        return;
    }

    // 场景背景
    p.fillRect(sr, Qt::black);
    paintBackground(p, *sc, m_store, sr);

    // 网格
    if (m_grid) {
        p.save();
        p.setClipRect(sr);
        p.setPen(QPen(QColor(255, 255, 255, 14), 1));
        const double g = m_gridSize * m_zoom;
        if (g > 3) {
            for (double x = sr.left(); x < sr.right(); x += g)
                p.drawLine(QPointF(x, sr.top()), QPointF(x, sr.bottom()));
            for (double y = sr.top(); y < sr.bottom(); y += g)
                p.drawLine(QPointF(sr.left(), y), QPointF(sr.right(), y));
        }
        p.restore();
    }

    // 元素
    RenderContext ctx;
    ctx.store = m_store;
    ctx.editorMode = true;
    GalLine *firstLine = sc->lines.isEmpty() ? nullptr : &sc->lines.first();
    if (firstLine)
        ctx.dialogueText = firstLine->text;
    for (GalElement &e : sc->elements) {
        if (e.type == QLatin1String("video") && m_store->videoPoster(e.assetId).isNull())
            ensureVideoPoster(e.assetId);
        if (!e.visible)
            continue;
        p.save();
        p.setClipRect(sr);
        const QPointF center = elementCenterStage(e);
        p.translate(stageToView(center));
        p.rotate(e.rotation);
        p.scale(m_zoom, m_zoom);
        p.translate(-e.w / 2.0, -e.h / 2.0);
        if (e.startHidden) {
            p.setOpacity(0.32);
        }
        paintElement(p, e, ctx);
        p.restore();
    }

    // 选中框
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (!e)
            continue;
        const QPolygonF poly = elementViewCorners(*e);
        p.save();
        p.setClipRect(sr.adjusted(-2000, -2000, 2000, 2000));
        if (e->startHidden) {
            QPen pen(QColor(255, 255, 255, 70), 1, Qt::DashLine);
            p.setPen(pen);
        } else {
            p.setPen(QPen(Theme::Accent, 1.2));
        }
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(poly);
        p.restore();
    }

    if (m_selection.size() == 1) {
        GalElement *e = m_store->project.element(m_sceneId, m_selection.first());
        if (e && !e->locked) {
            const QVector<QPointF> handles = handlePointsView(*e);
            p.setPen(QPen(Theme::Accent, 1));
            p.setBrush(Qt::white);
            for (const QPointF &h : handles)
                p.drawRect(QRectF(h.x() - 4, h.y() - 4, 8, 8));
            // 旋转手柄
            const QPointF topMid = handles[1];
            const QPointF centerV = stageToView(elementCenterStage(*e));
            QPointF dir = topMid - centerV;
            const double len = std::hypot(dir.x(), dir.y());
            if (len > 0.001) {
                dir /= len;
                const QPointF rot = topMid + dir * 22.0;
                p.drawLine(topMid, rot);
                p.setBrush(QColor(255, 255, 255));
                p.drawEllipse(rot, 5, 5);
            }
        }
    }

    // 创建预览
    if (m_creating) {
        p.save();
        p.setClipRect(sr);
        QRectF r = QRectF(stageToView(m_createStart), stageToView(m_createEnd)).normalized();
        p.setPen(QPen(Theme::Accent, 1, Qt::DashLine));
        p.setBrush(QColor(45, 140, 235, 30));
        if (m_createType == QLatin1String("ellipse"))
            p.drawEllipse(r);
        else if (m_createType == QLatin1String("line"))
            p.drawLine(stageToView(m_createStart), stageToView(m_createEnd));
        else if (m_createType == QLatin1String("brush")) {
            QPainterPath path;
            if (!m_brushPoints.isEmpty()) {
                path.moveTo(stageToView(m_brushPoints.first()));
                for (const QPointF &pt : m_brushPoints)
                    path.lineTo(stageToView(pt));
            }
            p.setPen(QPen(QColor(220, 228, 255), qMax(1.0, m_brushWidth * m_zoom),
                          Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        } else {
            p.drawRect(r);
        }
        p.restore();
    }

    // 框选
    if (m_marquee) {
        p.save();
        p.setPen(QPen(Theme::Accent, 1, Qt::DashLine));
        p.setBrush(QColor(45, 140, 235, 26));
        p.drawRect(m_marqueeRect.normalized());
        p.restore();
    }

    // 吸附参考线
    p.save();
    p.setClipRect(sr);
    p.setPen(QPen(QColor(255, 70, 190), 1));
    for (double g : m_guidesV) {
        const double x = sr.left() + g * m_zoom;
        p.drawLine(QPointF(x, sr.top()), QPointF(x, sr.bottom()));
    }
    for (double g : m_guidesH) {
        const double y = sr.top() + g * m_zoom;
        p.drawLine(QPointF(sr.left(), y), QPointF(sr.right(), y));
    }
    p.restore();

    // 舞台边框
    p.setPen(QPen(QColor(0, 0, 0), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(sr);
}

// ============================================================
//  交互
// ============================================================
void StageCanvas::beginMutation()
{
    if (!m_mutated) {
        m_store->pushUndo();
        m_mutated = true;
    }
}

void StageCanvas::endMutation()
{
    if (m_mutated) {
        m_store->markModified();
        emit elementsChanged();
        emit sceneEdited();
    }
    m_mutated = false;
}

void StageCanvas::notifyChanged()
{
    emit elementsChanged();
    update();
}

void StageCanvas::snapMove(double &dx, double &dy)
{
    m_guidesV.clear();
    m_guidesH.clear();
    if (!m_snap || m_selection.isEmpty())
        return;
    GalScene *sc = currentScene();
    if (!sc)
        return;
    const double threshold = 7.0 / m_zoom;

    // 选择区域包围盒
    QRectF bounds;
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (!e)
            continue;
        bounds = bounds.isNull() ? QRectF(e->x, e->y, e->w, e->h)
                                 : bounds.united(QRectF(e->x, e->y, e->w, e->h));
    }
    if (bounds.isNull())
        return;

    // 候选线
    QVector<double> vlines = {0.0, m_store->project.stageW / 2.0, double(m_store->project.stageW)};
    QVector<double> hlines = {0.0, m_store->project.stageH / 2.0, double(m_store->project.stageH)};
    for (const GalElement &e : sc->elements) {
        if (m_selection.contains(e.id) || !e.visible)
            continue;
        vlines << e.x << e.x + e.w / 2.0 << e.x + e.w;
        hlines << e.y << e.y + e.h / 2.0 << e.y + e.h;
    }

    const double edgesX[3] = {bounds.left() + dx, bounds.center().x() + dx, bounds.right() + dx};
    const double edgesY[3] = {bounds.top() + dy, bounds.center().y() + dy, bounds.bottom() + dy};

    double bestX = threshold, bestY = threshold, adjX = 0, adjY = 0;
    double lineX = 0, lineY = 0;
    bool gotX = false, gotY = false;
    for (double c : vlines) {
        for (double e : edgesX) {
            const double diff = c - e;
            if (std::abs(diff) < bestX) {
                bestX = std::abs(diff);
                adjX = diff;
                lineX = c;
                gotX = true;
            }
        }
    }
    for (double c : hlines) {
        for (double e : edgesY) {
            const double diff = c - e;
            if (std::abs(diff) < bestY) {
                bestY = std::abs(diff);
                adjY = diff;
                lineY = c;
                gotY = true;
            }
        }
    }
    if (gotX) {
        dx += adjX;
        m_guidesV.append(lineX);
    }
    if (gotY) {
        dy += adjY;
        m_guidesH.append(lineY);
    }
}

void StageCanvas::mousePressEvent(QMouseEvent *event)
{
    setFocus();
    if (!m_store)
        return;
    m_lastMouse = event->position();
    if (event->button() == Qt::MiddleButton || m_spaceDown || m_tool == Hand) {
        m_panning = true;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;

    const QPointF stage = viewToStage(event->position());
    m_dragStartStage = stage;
    m_dragStartView = event->position();
    m_mutated = false;

    if (m_tool == Select) {
        GalScene *sc = currentScene();
        if (!sc)
            return;
        if (m_selection.size() == 1) {
            GalElement *e = m_store->project.element(m_sceneId, m_selection.first());
            if (e && !e->locked) {
                if (rotateHandleAt(event->position(), *e)) {
                    beginMutation();
                    m_rotating = true;
                    m_activeElementId = e->id;
                    const QPointF c = stageToView(elementCenterStage(*e));
                    m_rotateStartAngle = std::atan2(event->position().y() - c.y(),
                                                    event->position().x() - c.x()) * 180.0 / M_PI;
                    m_rotateOriginal = e->rotation;
                    return;
                }
                const int handle = handleAt(event->position(), *e);
                if (handle >= 0) {
                    beginMutation();
                    m_activeHandle = handle;
                    m_activeElementId = e->id;
                    m_startPositions = {QPointF(e->x, e->y), QPointF(e->w, e->h)};
                    return;
                }
            }
        }

        const QString hit = hitElementId(stage);
        if (!hit.isEmpty()) {
            if (event->modifiers() & Qt::ControlModifier) {
                if (m_selection.contains(hit))
                    m_selection.removeOne(hit);
                else
                    m_selection.append(hit);
            } else if (!m_selection.contains(hit)) {
                m_selection = {hit};
            }
            emit selectionChanged();
            if (m_selection.contains(hit)) {
                m_activeElementId = hit;
                m_moving = true;
                beginMutation();
                m_startPositions.clear();
                for (const QString &id : m_selection) {
                    GalElement *e = m_store->project.element(m_sceneId, id);
                    m_startPositions.append(e ? QPointF(e->x, e->y) : QPointF(0, 0));
                }
            }
            update();
            return;
        }
        // 空白处框选
        if (!(event->modifiers() & Qt::ControlModifier))
            m_selection.clear();
        emit selectionChanged();
        m_marquee = true;
        m_marqueeRect = QRectF(event->position(), event->position());
        update();
        return;
    }

    if (m_tool == TextTool) {
        addTextElement(stage);
        return;
    }
    if (m_tool == Brush) {
        m_creating = true;
        m_createType = "brush";
        m_createStart = stage;
        m_createEnd = stage;
        m_brushPoints = {stage};
        update();
        return;
    }
    if (m_tool == Rect || m_tool == Ellipse || m_tool == Line) {
        m_creating = true;
        m_createType = m_tool == Rect ? "rect" : m_tool == Ellipse ? "ellipse" : "line";
        m_createStart = stage;
        m_createEnd = stage;
        update();
    }
}

void StageCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_store)
        return;
    const QPointF delta = event->position() - m_lastMouse;
    m_lastMouse = event->position();

    if (m_panning) {
        m_pan += delta;
        update();
        return;
    }

    const QPointF stage = viewToStage(event->position());

    if (m_rotating) {
        GalElement *e = m_store->project.element(m_sceneId, m_activeElementId);
        if (e) {
            const QPointF c = stageToView(elementCenterStage(*e));
            const double angle = std::atan2(event->position().y() - c.y(),
                                            event->position().x() - c.x()) * 180.0 / M_PI;
            double rot = m_rotateOriginal + (angle - m_rotateStartAngle);
            if (event->modifiers() & Qt::ShiftModifier)
                rot = std::round(rot / 15.0) * 15.0;
            e->rotation = rot;
            notifyChanged();
        }
        return;
    }

    if (m_activeHandle >= 0) {
        GalElement *e = m_store->project.element(m_sceneId, m_activeElementId);
        if (e) {
            double ddx = (event->position().x() - m_dragStartView.x()) / m_zoom;
            double ddy = (event->position().y() - m_dragStartView.y()) / m_zoom;
            const double rad = -e->rotation * M_PI / 180.0;
            const double lx = ddx * std::cos(rad) - ddy * std::sin(rad);
            const double ly = ddx * std::sin(rad) + ddy * std::cos(rad);
            const QPointF startPos = m_startPositions.value(0);
            const QPointF startSize = m_startPositions.value(1);
            double x = startPos.x(), y = startPos.y(), w = startSize.x(), h = startSize.y();
            switch (m_activeHandle) {
            case 0: x += lx; y += ly; w -= lx; h -= ly; break;
            case 1: y += ly; h -= ly; break;
            case 2: y += ly; w += lx; h -= ly; break;
            case 3: w += lx; break;
            case 4: w += lx; h += ly; break;
            case 5: h += ly; break;
            case 6: x += lx; w -= lx; h += ly; break;
            case 7: x += lx; w -= lx; break;
            default: break;
            }
            if (w < 8) {
                if (m_activeHandle == 0 || m_activeHandle == 6 || m_activeHandle == 7)
                    x = startPos.x() + startSize.x() - 8;
                w = 8;
            }
            if (h < 8) {
                if (m_activeHandle == 0 || m_activeHandle == 1 || m_activeHandle == 2)
                    y = startPos.y() + startSize.y() - 8;
                h = 8;
            }
            e->x = x;
            e->y = y;
            e->w = w;
            e->h = h;
            notifyChanged();
        }
        return;
    }

    if (m_moving) {
        double dx = (event->position().x() - m_dragStartView.x()) / m_zoom;
        double dy = (event->position().y() - m_dragStartView.y()) / m_zoom;
        snapMove(dx, dy);
        int i = 0;
        for (const QString &id : m_selection) {
            GalElement *e = m_store->project.element(m_sceneId, id);
            if (e && i < m_startPositions.size()) {
                e->x = m_startPositions[i].x() + dx;
                e->y = m_startPositions[i].y() + dy;
            }
            ++i;
        }
        notifyChanged();
        return;
    }

    if (m_creating) {
        m_createEnd = stage;
        if (m_createType == "brush") {
            if (m_brushPoints.isEmpty()
                || QLineF(m_brushPoints.last(), stage).length() > 1.5 / m_zoom)
                m_brushPoints.append(stage);
        }
        update();
        return;
    }

    if (m_marquee) {
        m_marqueeRect = QRectF(m_dragStartView, event->position());
        update();
        return;
    }

    updateCursor(event->position());
}

void StageCanvas::updateCursor(const QPointF &viewPos)
{
    if (m_tool != Select || m_spaceDown) {
        if (m_tool == Select)
            setCursor(Qt::ArrowCursor);
        return;
    }
    if (m_selection.size() == 1) {
        GalElement *e = m_store->project.element(m_sceneId, m_selection.first());
        if (e && !e->locked) {
            if (rotateHandleAt(viewPos, *e)) {
                setCursor(Qt::CrossCursor);
                return;
            }
            const int h = handleAt(viewPos, *e);
            if (h == 0 || h == 4)
                setCursor(Qt::SizeFDiagCursor);
            else if (h == 2 || h == 6)
                setCursor(Qt::SizeBDiagCursor);
            else if (h == 1 || h == 5)
                setCursor(Qt::SizeVerCursor);
            else if (h == 3 || h == 7)
                setCursor(Qt::SizeHorCursor);
            else
                setCursor(Qt::ArrowCursor);
            return;
        }
    }
    setCursor(Qt::ArrowCursor);
}

void StageCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::MiddleButton || m_panning) {
        m_panning = false;
        setCursor(m_tool == Hand ? Qt::OpenHandCursor : Qt::ArrowCursor);
        return;
    }
    if (!m_store)
        return;

    if (m_rotating) {
        m_rotating = false;
        m_activeElementId.clear();
        endMutation();
        return;
    }
    if (m_activeHandle >= 0) {
        m_activeHandle = -1;
        m_activeElementId.clear();
        endMutation();
        return;
    }
    if (m_moving) {
        m_moving = false;
        m_activeElementId.clear();
        m_guidesV.clear();
        m_guidesH.clear();
        endMutation();
        update();
        return;
    }
    if (m_marquee) {
        m_marquee = false;
        GalScene *sc = currentScene();
        const QRectF stageSel(viewToStage(m_marqueeRect.normalized().topLeft()),
                              viewToStage(m_marqueeRect.normalized().bottomRight()));
        if (sc) {
            for (const GalElement &e : sc->elements) {
                if (!e.visible || e.locked)
                    continue;
                if (stageSel.intersects(QRectF(e.x, e.y, e.w, e.h)) && !m_selection.contains(e.id))
                    m_selection.append(e.id);
            }
        }
        emit selectionChanged();
        update();
        return;
    }
    if (m_creating) {
        m_creating = false;
        GalScene *sc = currentScene();
        if (sc) {
            beginMutation();
            GalElement e;
            e.id = GalProject::newId("el_");
            if (m_createType == "brush") {
                // 计算包围盒
                QRectF bbox;
                for (const QPointF &p : m_brushPoints) {
                    if (bbox.isNull())
                        bbox = QRectF(p, QSizeF(0, 0));
                    else
                        bbox = bbox.united(QRectF(p, QSizeF(0, 0)));
                }
                const double pad = m_brushWidth;
                bbox = bbox.adjusted(-pad, -pad, pad, pad);
                if (bbox.width() < 2 || bbox.height() < 2)
                    bbox = QRectF(m_brushPoints.value(0), QSizeF(2, 2));
                e.type = "draw";
                e.name = QStringLiteral("画笔");
                e.x = bbox.x();
                e.y = bbox.y();
                e.w = bbox.width();
                e.h = bbox.height();
                e.fillType = "none";
                e.stroke = m_brushColor.alpha() == 255
                               ? m_brushColor.name()
                               : QStringLiteral("#%1%2%3%4")
                                     .arg(m_brushColor.red(), 2, 16, QLatin1Char('0'))
                                     .arg(m_brushColor.green(), 2, 16, QLatin1Char('0'))
                                     .arg(m_brushColor.blue(), 2, 16, QLatin1Char('0'))
                                     .arg(m_brushColor.alpha(), 2, 16, QLatin1Char('0'));
                e.strokeWidth = m_brushWidth;
                e.brush = m_brushStyle;
                for (const QPointF &p : m_brushPoints)
                    e.points.append(QPointF((p.x() - bbox.x()) / bbox.width(),
                                            (p.y() - bbox.y()) / bbox.height()));
            } else if (m_createType == "line") {
                e.type = "shape";
                e.shape = "line";
                e.name = QStringLiteral("直线");
                const double x1 = m_createStart.x(), y1 = m_createStart.y();
                const double x2 = m_createEnd.x(), y2 = m_createEnd.y();
                const double bx = std::min(x1, x2), by = std::min(y1, y2);
                const double bw = std::max(4.0, std::abs(x2 - x1));
                const double bh = std::max(4.0, std::abs(y2 - y1));
                e.x = bx;
                e.y = by;
                e.w = bw;
                e.h = bh;
                e.fillType = "none";
                e.stroke = "#eef2ff";
                e.strokeWidth = 4;
                e.points = {QPointF((x1 - bx) / bw, (y1 - by) / bh),
                            QPointF((x2 - bx) / bw, (y2 - by) / bh)};
            } else {
                const QRectF r = QRectF(m_createStart, m_createEnd).normalized();
                e.type = "shape";
                e.shape = m_createType == "ellipse" ? "ellipse" : "rect";
                e.name = m_createType == "ellipse" ? QStringLiteral("椭圆") : QStringLiteral("矩形");
                e.x = r.x();
                e.y = r.y();
                e.w = std::max(8.0, r.width());
                e.h = std::max(8.0, r.height());
                e.fill = "#eef2ff";
                e.stroke = "#4f6bfa";
                e.strokeWidth = 2;
                e.radius = m_createType == "rect" ? 8 : 0;
            }
            sc->elements.append(e);
            m_selection = {e.id};
            m_brushPoints.clear();
            endMutation();
            emit selectionChanged();
        }
        update();
        return;
    }
    updateCursor(event->position());
}

void StageCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (!m_store || event->button() != Qt::LeftButton)
        return;
    const QString id = hitElementId(viewToStage(event->position()));
    if (id.isEmpty())
        return;
    GalElement *e = m_store->project.element(m_sceneId, id);
    if (!e)
        return;
    selectOnly(id);
    if (e->type == "text" || e->type == "dialogue")
        emit requestEditText(id);
    else if (e->type == "image")
        emit requestImageEdit(e->assetId);
}

void StageCanvas::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        const double factor = event->angleDelta().y() > 0 ? 1.12 : 1.0 / 1.12;
        zoomBy(factor, event->position().toPoint());
        event->accept();
        return;
    }
    if (event->modifiers() & Qt::ShiftModifier)
        m_pan += QPointF(event->angleDelta().y() / 2.0, 0);
    else
        m_pan += QPointF(0, event->angleDelta().y() / 2.0);
    update();
    event->accept();
}

void StageCanvas::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Space) {
        m_spaceDown = true;
        setCursor(Qt::OpenHandCursor);
        return;
    }
    if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right
        || event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) {
        const int step = (event->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        if (event->key() == Qt::Key_Left)
            nudgeSelection(-step, 0);
        else if (event->key() == Qt::Key_Right)
            nudgeSelection(step, 0);
        else if (event->key() == Qt::Key_Up)
            nudgeSelection(0, -step);
        else
            nudgeSelection(0, step);
        return;
    }
    QWidget::keyPressEvent(event);
}

void StageCanvas::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Space) {
        m_spaceDown = false;
        if (!m_panning)
            setCursor(m_tool == Hand ? Qt::OpenHandCursor : Qt::ArrowCursor);
        return;
    }
    QWidget::keyReleaseEvent(event);
}

void StageCanvas::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat(QStringLiteral("application/x-galstudio-anim"))
        || event->mimeData()->hasFormat(QStringLiteral("application/x-galstudio-asset"))
        || event->mimeData()->hasFormat(QStringLiteral("application/x-galstudio-component"))
        || event->mimeData()->hasFormat(QStringLiteral("application/x-galstudio-template")))
        event->acceptProposedAction();
}

void StageCanvas::dropEvent(QDropEvent *event)
{
    const QPointF stage = viewToStage(event->position());
    if (event->mimeData()->hasFormat(QStringLiteral("application/x-galstudio-anim"))) {
        const QString preset = QString::fromUtf8(
            event->mimeData()->data(QStringLiteral("application/x-galstudio-anim")));
        const QString id = hitElementId(stage);
        if (id.isEmpty()) {
            emit statusMessage(QStringLiteral("请把动画拖到画布中的元素上"));
            event->ignore();
            return;
        }
        GalElement *el = m_store->project.element(m_sceneId, id);
        const QString name = el ? el->name : QStringLiteral("元素");
        m_selection = {id};
        emit selectionChanged();
        applyAnimationPreset(preset);
        emit statusMessage(QStringLiteral("已给「%1」添加动画，可在底部关键帧面板修改").arg(name));
        event->acceptProposedAction();
        return;
    }
    if (event->mimeData()->hasFormat(QStringLiteral("application/x-galstudio-component"))) {
        const QString id = QString::fromUtf8(
            event->mimeData()->data(QStringLiteral("application/x-galstudio-component")));
        insertComponentAt(id, stage);
        event->acceptProposedAction();
        return;
    }
    if (event->mimeData()->hasFormat(QStringLiteral("application/x-galstudio-template"))) {
        const QString kind = QString::fromUtf8(
            event->mimeData()->data(QStringLiteral("application/x-galstudio-template")));
        if (kind == "dialogue")
            addDialogueElement(stage);
        else if (kind == "name")
            addNameElement(stage);
        else if (kind == "button")
            addButtonElement(stage);
        else if (kind == "frame")
            addFrameElement(stage);
        event->acceptProposedAction();
        return;
    }
    const QByteArray data = event->mimeData()->data(QStringLiteral("application/x-galstudio-asset"));
    if (data.isEmpty())
        return;
    const QString assetId = QString::fromUtf8(data);
    GalAsset *a = m_store->project.asset(assetId);
    if (!a)
        return;
    if (assetIsVideo(*a))
        addVideoAsset(assetId, stage);
    else if (assetIsImage(*a))
        addImageAsset(assetId, stage);
    event->acceptProposedAction();
}

void StageCanvas::leaveEvent(QEvent *)
{
    m_spaceDown = false;
    m_guidesV.clear();
    m_guidesH.clear();
}

void StageCanvas::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_firstShow) {
        m_firstShow = false;
        QTimer::singleShot(0, this, [this] { zoomToFit(); });
    }
}

void StageCanvas::setBrushColor(const QColor &color)
{
    m_brushColor = color;
}

void StageCanvas::setBrushWidth(int width)
{
    m_brushWidth = qBound(1, width, 200);
}

void StageCanvas::setBrushStyle(const QString &style)
{
    m_brushStyle = style;
}

void StageCanvas::applyAnimationPreset(const QString &preset)
{
    if (m_selection.isEmpty())
        return;
    GalScene *sc = currentScene();
    if (!sc)
        return;
    m_store->pushUndo();
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (!e)
            continue;
        e->anim = preset;
        e->animCfg.preset = preset;
        e->animCfg.keys.clear();
        auto add = [e](const QString &prop, double t0, double v0, double t1, double v1) {
            GalKey a;
            a.t = t0;
            a.v = v0;
            GalKey b;
            b.t = t1;
            b.v = v1;
            e->animCfg.keys[prop] = QVector<GalKey>{a, b};
        };
        if (preset == "fadeIn") {
            add("opacity", 0, 0, 1, 1);
        } else if (preset == "rise") {
            add("y", 0, 60, 1, 0);
            add("opacity", 0, 0, 1, 1);
        } else if (preset == "drop") {
            add("y", 0, -60, 1, 0);
            add("opacity", 0, 0, 1, 1);
        } else if (preset == "slideLeft") {
            add("x", 0, -220, 1, 0);
            add("opacity", 0, 0, 1, 1);
        } else if (preset == "slideRight") {
            add("x", 0, 220, 1, 0);
            add("opacity", 0, 0, 1, 1);
        } else if (preset == "zoomIn") {
            add("scale", 0, 0.85, 1, 1);
            add("opacity", 0, 0, 1, 1);
        } else if (preset == "pop") {
            add("scale", 0, 0.6, 1, 1);
            add("opacity", 0, 0, 1, 1);
        }
        if (e->animCfg.duration <= 0)
            e->animCfg.duration = 700;
    }
    m_store->markModified();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::mergeSelection()
{
    GalScene *sc = currentScene();
    if (!sc || m_selection.size() < 2) {
        emit statusMessage(QStringLiteral("请先选中至少两个元素再合并"));
        return;
    }
    // 计算所选元素的舞台包围盒（考虑旋转）
    QRectF bbox;
    bool first = true;
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (!e)
            continue;
        QPolygonF poly;
        for (const QPointF &local : {QPointF(0, 0), QPointF(e->w, 0),
                                     QPointF(e->w, e->h), QPointF(0, e->h)}) {
            poly << rotatePoint(QPointF(e->x + local.x(), e->y + local.y()),
                                QPointF(e->x + e->w / 2.0, e->y + e->h / 2.0), e->rotation);
        }
        const QRectF r = poly.boundingRect();
        bbox = first ? r : bbox.united(r);
        first = false;
    }
    if (bbox.isEmpty()) {
        emit statusMessage(QStringLiteral("所选元素无效，无法合并"));
        return;
    }
    const QRect br = bbox.toAlignedRect();
    QImage img(br.width(), br.height(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(-br.x(), -br.y());
    RenderContext ctx;
    ctx.store = m_store;
    ctx.editorMode = false;
    if (!sc->lines.isEmpty()) {
        ctx.dialogueText = sc->lines.first().text;
        ctx.speaker = sc->lines.first().speaker;
    }
    for (const GalElement &e : sc->elements) {
        if (!m_selection.contains(e.id) || !e.visible)
            continue;
        p.save();
        p.translate(e.x + e.w / 2.0, e.y + e.h / 2.0);
        p.rotate(e.rotation);
        p.translate(-e.w / 2.0, -e.h / 2.0);
        paintElement(p, e, ctx);
        p.restore();
    }
    p.end();

    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    buf.close();
    const QString dataUrl = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());

    m_store->pushUndo();
    const int mergedCount = m_selection.size();
    const QString assetId = m_store->addAsset(QStringLiteral("合并图层"), QStringLiteral("image"), dataUrl);
    int insertAt = 0;
    QVector<GalElement> keep;
    for (const GalElement &e : sc->elements) {
        if (m_selection.contains(e.id))
            insertAt = keep.size();
        else
            keep.append(e);
    }
    GalElement merged;
    merged.id = GalProject::newId("el_");
    merged.type = "image";
    merged.name = QStringLiteral("合并图层");
    merged.assetId = assetId;
    merged.x = br.x();
    merged.y = br.y();
    merged.w = br.width();
    merged.h = br.height();
    merged.fit = "stretch";
    merged.mask = "none";
    merged.fillType = "none";
    keep.insert(qBound(0, insertAt, keep.size()), merged);
    sc->elements = keep;
    m_selection = {merged.id};
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    emit statusMessage(QStringLiteral("已合并 %1 个元素为一张图片").arg(mergedCount));
    update();
}

// 键盘松开恢复（QWidget 无 keyRelease 声明在头文件，这里用事件过滤器替代——简化为
// 在 mousePress 时检测 Space 状态，见 keyPressEvent）

// ============================================================
//  编辑操作
// ============================================================
void StageCanvas::deleteSelection()
{
    GalScene *sc = currentScene();
    if (!sc || m_selection.isEmpty())
        return;
    m_store->pushUndo();
    for (const QString &id : m_selection) {
        for (int i = 0; i < sc->elements.size(); ++i) {
            if (sc->elements[i].id == id) {
                sc->elements.removeAt(i);
                break;
            }
        }
    }
    m_selection.clear();
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::copySelection()
{
    m_clipboard.clear();
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (e)
            m_clipboard.append(*e);
    }
}

void StageCanvas::cutSelection()
{
    copySelection();
    deleteSelection();
}

bool StageCanvas::hasClipboard() const
{
    return !m_clipboard.isEmpty();
}

void StageCanvas::pasteClipboard()
{
    GalScene *sc = currentScene();
    if (!sc || m_clipboard.isEmpty())
        return;
    m_store->pushUndo();
    m_selection.clear();
    for (GalElement e : m_clipboard) {
        e.id = GalProject::newId("el_");
        e.x += 24;
        e.y += 24;
        e.name += QStringLiteral(" 副本");
        sc->elements.append(e);
        m_selection.append(e.id);
    }
    // 让再次粘贴继续偏移
    for (GalElement &e : m_clipboard) {
        e.x += 24;
        e.y += 24;
    }
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::duplicateSelection()
{
    copySelection();
    pasteClipboard();
}

void StageCanvas::bringToFront()
{
    GalScene *sc = currentScene();
    if (!sc || m_selection.isEmpty())
        return;
    m_store->pushUndo();
    QVector<GalElement> moved;
    for (int i = sc->elements.size() - 1; i >= 0; --i) {
        if (m_selection.contains(sc->elements[i].id)) {
            moved.prepend(sc->elements[i]);
            sc->elements.removeAt(i);
        }
    }
    for (const GalElement &e : moved)
        sc->elements.append(e);
    m_store->markModified();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::sendToBack()
{
    GalScene *sc = currentScene();
    if (!sc || m_selection.isEmpty())
        return;
    m_store->pushUndo();
    QVector<GalElement> moved;
    for (int i = sc->elements.size() - 1; i >= 0; --i) {
        if (m_selection.contains(sc->elements[i].id)) {
            moved.prepend(sc->elements[i]);
            sc->elements.removeAt(i);
        }
    }
    for (int i = moved.size() - 1; i >= 0; --i)
        sc->elements.prepend(moved[i]);
    m_store->markModified();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::bringForward()
{
    GalScene *sc = currentScene();
    if (!sc || m_selection.isEmpty())
        return;
    m_store->pushUndo();
    for (int i = sc->elements.size() - 2; i >= 0; --i) {
        if (m_selection.contains(sc->elements[i].id)
            && !m_selection.contains(sc->elements[i + 1].id)) {
            std::swap(sc->elements[i], sc->elements[i + 1]);
        }
    }
    m_store->markModified();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::sendBackward()
{
    GalScene *sc = currentScene();
    if (!sc || m_selection.isEmpty())
        return;
    m_store->pushUndo();
    for (int i = 1; i < sc->elements.size(); ++i) {
        if (m_selection.contains(sc->elements[i].id)
            && !m_selection.contains(sc->elements[i - 1].id)) {
            std::swap(sc->elements[i], sc->elements[i - 1]);
        }
    }
    m_store->markModified();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::alignSelection(const QString &mode)
{
    GalScene *sc = currentScene();
    if (!sc || m_selection.isEmpty())
        return;
    m_store->pushUndo();
    QRectF bounds;
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (!e)
            continue;
        bounds = bounds.isNull() ? QRectF(e->x, e->y, e->w, e->h)
                                 : bounds.united(QRectF(e->x, e->y, e->w, e->h));
    }
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (!e)
            continue;
        if (mode == "left")
            e->x = bounds.left();
        else if (mode == "hcenter")
            e->x = bounds.center().x() - e->w / 2.0;
        else if (mode == "right")
            e->x = bounds.right() - e->w;
        else if (mode == "top")
            e->y = bounds.top();
        else if (mode == "vcenter")
            e->y = bounds.center().y() - e->h / 2.0;
        else if (mode == "bottom")
            e->y = bounds.bottom() - e->h;
        else if (mode == "stage-hcenter")
            e->x = (m_store->project.stageW - e->w) / 2.0;
        else if (mode == "stage-vcenter")
            e->y = (m_store->project.stageH - e->h) / 2.0;
    }
    m_store->markModified();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::nudgeSelection(int dx, int dy)
{
    if (m_selection.isEmpty())
        return;
    m_store->pushUndo();
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (e) {
            e->x += dx;
            e->y += dy;
        }
    }
    m_store->markModified();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

// ============================================================
//  新建元素
// ============================================================
void StageCanvas::addTextElement(const QPointF &stagePos)
{
    GalScene *sc = currentScene();
    if (!sc)
        return;
    m_store->pushUndo();
    GalElement e;
    e.id = GalProject::newId("el_");
    e.type = "text";
    e.name = QStringLiteral("文本");
    e.w = 600;
    e.h = 120;
    e.x = stagePos.x() - e.w / 2.0;
    e.y = stagePos.y() - e.h / 2.0;
    e.text = QStringLiteral("双击编辑文字");
    e.fontSize = 48;
    e.weight = 600;
    e.color = "#ffffff";
    e.fillType = "none";
    e.paddingX = 8;
    e.paddingY = 8;
    sc->elements.append(e);
    m_selection = {e.id};
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::addDialogueElement(const QPointF &stagePos)
{
    GalScene *sc = currentScene();
    if (!sc)
        return;
    m_store->pushUndo();
    GalElement e;
    e.id = GalProject::newId("el_");
    e.type = "dialogue";
    e.name = QStringLiteral("台词框");
    e.w = qMin(1500.0, double(m_store->project.stageW) * 0.78);
    e.h = 190;
    e.x = stagePos.x() < 0 ? (m_store->project.stageW - e.w) / 2.0 : stagePos.x();
    e.y = stagePos.y() < 0 ? m_store->project.stageH - e.h - 50 : stagePos.y();
    e.radius = 8;
    e.fill = "#14141cf0";
    e.stroke = "#3a3a4a";
    e.strokeWidth = 1;
    e.color = "#e8e8f0";
    e.fontSize = 34;
    e.lineHeight = 1.7;
    e.text = QStringLiteral("……");
    e.bind = "dialogue";
    sc->elements.append(e);
    m_selection = {e.id};
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::addNameElement(const QPointF &stagePos)
{
    GalScene *sc = currentScene();
    if (!sc)
        return;
    m_store->pushUndo();
    GalElement e;
    e.id = GalProject::newId("el_");
    e.type = "name";
    e.name = QStringLiteral("名字牌");
    e.w = 300;
    e.h = 70;
    e.x = stagePos.x() < 0 ? 200 : stagePos.x();
    e.y = stagePos.y() < 0 ? m_store->project.stageH - 300 : stagePos.y();
    e.radius = 6;
    e.fill = "#eef2ff";
    e.color = "#28314a";
    e.fontSize = 30;
    e.weight = 600;
    e.text = QStringLiteral("角色名");
    e.paddingX = 10;
    e.paddingY = 8;
    sc->elements.append(e);
    m_selection = {e.id};
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::addButtonElement(const QPointF &stagePos)
{
    GalScene *sc = currentScene();
    if (!sc)
        return;
    m_store->pushUndo();
    GalElement bg;
    bg.id = GalProject::newId("el_");
    bg.type = "shape";
    bg.name = QStringLiteral("按钮底");
    bg.w = 320;
    bg.h = 84;
    bg.x = stagePos.x() < 0 ? (m_store->project.stageW - bg.w) / 2.0 : stagePos.x();
    bg.y = stagePos.y() < 0 ? (m_store->project.stageH - bg.h) / 2.0 : stagePos.y();
    bg.radius = 8;
    bg.fill = "#2d8ceb";
    bg.stroke = "#5aa8f0";
    bg.strokeWidth = 1;

    GalElement text;
    text.id = GalProject::newId("el_");
    text.type = "text";
    text.name = QStringLiteral("按钮文字");
    text.x = bg.x;
    text.y = bg.y;
    text.w = bg.w;
    text.h = bg.h;
    text.text = QStringLiteral("按钮");
    text.color = "#ffffff";
    text.fontSize = 28;
    text.weight = 600;
    text.align = "center";
    text.fillType = "none";
    text.paddingY = 20;

    sc->elements.append(bg);
    sc->elements.append(text);
    m_selection = {bg.id, text.id};
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::addFrameElement(const QPointF &stagePos)
{
    GalScene *sc = currentScene();
    if (!sc)
        return;
    m_store->pushUndo();
    GalElement e;
    e.id = GalProject::newId("el_");
    e.type = "shape";
    e.name = QStringLiteral("边框");
    e.w = 620;
    e.h = 360;
    e.x = stagePos.x() < 0 ? (m_store->project.stageW - e.w) / 2.0 : stagePos.x() - e.w / 2.0;
    e.y = stagePos.y() < 0 ? (m_store->project.stageH - e.h) / 2.0 : stagePos.y() - e.h / 2.0;
    e.radius = 10;
    e.fillType = "none";
    e.stroke = "#8fa8d8";
    e.strokeWidth = 3;
    sc->elements.append(e);
    m_selection = {e.id};
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::addImageAsset(const QString &assetId, QPointF stagePos)
{
    GalScene *sc = currentScene();
    if (!sc)
        return;
    const QImage img = m_store->image(assetId);
    if (img.isNull())
        return;
    m_store->pushUndo();
    GalElement e;
    e.id = GalProject::newId("el_");
    e.type = "image";
    const GalAsset *a = m_store->project.asset(assetId);
    e.name = a ? a->name : QStringLiteral("图片");
    e.assetId = assetId;
    const double maxW = m_store->project.stageW * 0.6;
    const double maxH = m_store->project.stageH * 0.8;
    double w = img.width(), h = img.height();
    const double s = std::min(maxW / w, maxH / h);
    if (s < 1.0) {
        w *= s;
        h *= s;
    }
    e.w = w;
    e.h = h;
    if (stagePos.x() < 0) {
        e.x = (m_store->project.stageW - w) / 2.0;
        e.y = (m_store->project.stageH - h) / 2.0;
    } else {
        e.x = stagePos.x() - w / 2.0;
        e.y = stagePos.y() - h / 2.0;
    }
    e.mask = "none";
    e.fillType = "none";
    sc->elements.append(e);
    m_selection = {e.id};
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::addVideoAsset(const QString &assetId, QPointF stagePos)
{
    GalScene *sc = currentScene();
    if (!sc)
        return;
    m_store->pushUndo();
    GalElement e;
    e.id = GalProject::newId("el_");
    e.type = "video";
    const GalAsset *a = m_store->project.asset(assetId);
    e.name = a ? a->name : QStringLiteral("视频");
    e.assetId = assetId;
    e.w = m_store->project.stageW * 0.5;
    e.h = e.w * 9.0 / 16.0;
    if (stagePos.x() < 0) {
        e.x = (m_store->project.stageW - e.w) / 2.0;
        e.y = (m_store->project.stageH - e.h) / 2.0;
    } else {
        e.x = stagePos.x() - e.w / 2.0;
        e.y = stagePos.y() - e.h / 2.0;
    }
    e.fillType = "none";
    e.fit = "cover";
    sc->elements.append(e);
    m_selection = {e.id};
    m_store->markModified();
    ensureVideoPoster(assetId);
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::addShapeElement(const QString &shape)
{
    GalScene *sc = currentScene();
    if (!sc)
        return;
    m_store->pushUndo();
    GalElement e;
    e.id = GalProject::newId("el_");
    e.type = "shape";
    e.shape = shape;
    e.name = shape == "ellipse" ? QStringLiteral("椭圆")
             : shape == "triangle" ? QStringLiteral("三角形")
             : shape == "star" ? QStringLiteral("星形")
             : shape == "line" ? QStringLiteral("直线")
                               : QStringLiteral("矩形");
    e.w = 420;
    e.h = shape == "line" ? 8 : 280;
    e.x = (m_store->project.stageW - e.w) / 2.0;
    e.y = (m_store->project.stageH - e.h) / 2.0;
    e.fillType = shape == "line" ? "none" : "solid";
    e.fill = "#3a3f52";
    e.stroke = "#8fa8d8";
    e.strokeWidth = shape == "line" ? 4 : 2;
    e.radius = shape == "rect" ? 8 : 0;
    if (shape == "line")
        e.points = {QPointF(0, 0.5), QPointF(1, 0.5)};
    sc->elements.append(e);
    m_selection = {e.id};
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::insertComponent(const QString &componentId)
{
    insertComponentAt(componentId,
                      QPointF(m_store->project.stageW / 2.0, m_store->project.stageH / 2.0));
}

void StageCanvas::insertComponentAt(const QString &componentId, const QPointF &stagePos)
{
    GalScene *sc = currentScene();
    if (!sc)
        return;
    const GalComponent *comp = nullptr;
    for (const GalComponent &c : m_store->project.components) {
        if (c.id == componentId) {
            comp = &c;
            break;
        }
    }
    if (!comp || comp->elements.isEmpty())
        return;
    m_store->pushUndo();
    QRectF bounds;
    for (const GalElement &e : comp->elements) {
        const QRectF r(e.x, e.y, e.w, e.h);
        bounds = bounds.isNull() ? r : bounds.united(r);
    }
    const double dx = stagePos.x() - bounds.center().x();
    const double dy = stagePos.y() - bounds.center().y();
    m_selection.clear();
    for (GalElement e : comp->elements) {
        e.id = GalProject::newId("el_");
        e.x += dx;
        e.y += dy;
        sc->elements.append(e);
        m_selection.append(e.id);
    }
    m_store->markModified();
    emit selectionChanged();
    emit elementsChanged();
    emit sceneEdited();
    update();
}

void StageCanvas::saveSelectionAsComponent(const QString &name)
{
    if (m_selection.isEmpty())
        return;
    GalScene *sc = currentScene();
    if (!sc)
        return;
    GalComponent comp;
    comp.id = GalProject::newId("cp_");
    comp.name = name.isEmpty() ? QStringLiteral("组件") : name;
    QRectF bounds;
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (!e)
            continue;
        bounds = bounds.isNull() ? QRectF(e->x, e->y, e->w, e->h)
                                 : bounds.united(QRectF(e->x, e->y, e->w, e->h));
    }
    for (const QString &id : m_selection) {
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (!e)
            continue;
        GalElement copy = *e;
        copy.x -= bounds.x();
        copy.y -= bounds.y();
        comp.elements.append(copy);
    }
    m_store->project.components.append(comp);
    m_store->markModified();
    emit elementsChanged();
}

// ============================================================
//  视频首帧
// ============================================================
void StageCanvas::ensureVideoPoster(const QString &assetId)
{
    if (assetId.isEmpty() || !m_store)
        return;
    if (!m_store->videoPoster(assetId).isNull())
        return;
    if (m_grabbingAsset == assetId || m_grabQueue.contains(assetId))
        return;
    m_grabQueue.append(assetId);
    if (!m_grabPlayer) {
        m_grabPlayer = new QMediaPlayer(this);
        m_grabSink = new QVideoSink(this);
        m_grabPlayer->setVideoSink(m_grabSink);
        connect(m_grabSink, &QVideoSink::videoFrameChanged, this,
                [this](const QVideoFrame &frame) {
                    if (m_grabbingAsset.isEmpty())
                        return;
                    const QImage img = frame.toImage();
                    if (img.isNull())
                        return;
                    m_store->setVideoPoster(m_grabbingAsset, img);
                    m_grabbingAsset.clear();
                    if (m_grabPlayer)
                        m_grabPlayer->stop();
                    QTimer::singleShot(60, this, [this] { queuePosterGrab(); });
                    update();
                });
    }
    queuePosterGrab();
}

QImage StageCanvas::renderSceneImage() const
{
    if (!m_store)
        return QImage();
    GalScene *sc = const_cast<StageCanvas *>(this)->currentScene();
    if (!sc)
        return QImage();
    const int W = m_store->project.stageW;
    const int H = m_store->project.stageH;
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    paintBackground(p, *sc, m_store, QRectF(0, 0, W, H));
    RenderContext ctx;
    ctx.store = m_store;
    ctx.editorMode = false;
    if (!sc->lines.isEmpty()) {
        ctx.dialogueText = sc->lines.first().text;
        ctx.speaker = sc->lines.first().speaker;
    }
    for (const GalElement &e : sc->elements) {
        if (!e.visible)
            continue;
        p.save();
        p.translate(e.x + e.w / 2.0, e.y + e.h / 2.0);
        p.rotate(e.rotation);
        p.translate(-e.w / 2.0, -e.h / 2.0);
        paintElement(p, e, ctx);
        p.restore();
    }
    return img;
}

void StageCanvas::queuePosterGrab()
{
    if (!m_grabPlayer || !m_grabbingAsset.isEmpty())
        return;
    while (!m_grabQueue.isEmpty()) {
        const QString id = m_grabQueue.takeFirst();
        const GalAsset *a = m_store->project.asset(id);
        if (!a || !assetIsVideo(*a))
            continue;
        const QString path = m_store->mediaPath(id);
        if (path.isEmpty())
            continue;
        m_grabbingAsset = id;
        m_grabPlayer->setSource(QUrl::fromLocalFile(path));
        m_grabPlayer->play();
        return;
    }
}
