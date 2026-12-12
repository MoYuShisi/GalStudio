#include "TransitionUtil.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

double transitionEase(const QString &ease, double t)
{
    t = qBound(0.0, t, 1.0);
    if (ease == QLatin1String("linear"))
        return t;
    if (ease == QLatin1String("ease-in"))
        return t * t;
    if (ease == QLatin1String("ease-out"))
        return 1 - (1 - t) * (1 - t);
    return t < 0.5 ? 2 * t * t : 1 - std::pow(-2 * t + 2, 2) / 2.0;
}

void paintTransitionOverlay(QPainter &p, const QRectF &rect, const GalTransitionSpec &spec,
                            double progress)
{
    if (spec.type == QLatin1String("none") || spec.duration <= 0)
        return;
    const double tProg = qBound(0.0, progress, 1.0);
    const double a = std::sin(M_PI * tProg); // 0 → 1 → 0
    if (a <= 0.001)
        return;

    QColor color = spec.color.isValid() ? spec.color : QColor(0, 0, 0);
    p.save();
    p.setClipRect(rect);
    p.setPen(Qt::NoPen);

    if (spec.type == QLatin1String("fade")) {
        color.setAlphaF(a);
        p.setBrush(color);
        p.drawRect(rect);
    } else if (spec.type == QLatin1String("dissolve")) {
        const double cell = 48.0;
        color.setAlphaF(1.0);
        p.setBrush(color);
        const int cols = int(std::ceil(rect.width() / cell));
        const int rows = int(std::ceil(rect.height() / cell));
        for (int y = 0; y < rows; ++y) {
            for (int x = 0; x < cols; ++x) {
                const quint32 h = quint32(x * 73856093u) ^ quint32(y * 19349663u);
                const double r = double(h % 1000u) / 1000.0;
                if (r < a)
                    p.drawRect(QRectF(rect.left() + x * cell, rect.top() + y * cell, cell, cell));
            }
        }
    } else if (spec.type == QLatin1String("slideLeft")) {
        color.setAlphaF(1.0);
        p.setBrush(color);
        const double left = rect.left() + rect.width() * (1.0 - a);
        p.drawRect(QRectF(left, rect.top(), rect.right() - left, rect.height()));
    } else if (spec.type == QLatin1String("slideRight")) {
        color.setAlphaF(1.0);
        p.setBrush(color);
        p.drawRect(QRectF(rect.left(), rect.top(), rect.width() * a, rect.height()));
    } else if (spec.type == QLatin1String("slideUp")) {
        color.setAlphaF(1.0);
        p.setBrush(color);
        const double top = rect.top() + rect.height() * (1.0 - a);
        p.drawRect(QRectF(rect.left(), top, rect.width(), rect.bottom() - top));
    } else if (spec.type == QLatin1String("slideDown")) {
        color.setAlphaF(1.0);
        p.setBrush(color);
        p.drawRect(QRectF(rect.left(), rect.top(), rect.width(), rect.height() * a));
    } else if (spec.type == QLatin1String("zoomIn") || spec.type == QLatin1String("zoomOut")) {
        color.setAlphaF(1.0);
        p.setBrush(color);
        const double w = rect.width() * a;
        const double h = rect.height() * a;
        p.drawRect(QRectF(rect.center().x() - w / 2, rect.center().y() - h / 2, w, h));
    } else if (spec.type == QLatin1String("circle")) {
        color.setAlphaF(1.0);
        p.setBrush(color);
        const double radius = std::hypot(rect.width(), rect.height()) * 0.5 * a;
        p.drawEllipse(rect.center(), radius, radius);
    } else if (spec.type == QLatin1String("wipeLeft") || spec.type == QLatin1String("wipeRight")) {
        color.setAlphaF(1.0);
        p.setBrush(color);
        const int bars = 14;
        const double bw = rect.width() / bars;
        for (int i = 0; i < bars; ++i) {
            const double threshold = double(i + 1) / bars;
            if (threshold > a + 0.001)
                continue;
            const double x = spec.type == QLatin1String("wipeLeft")
                                 ? rect.left() + i * bw
                                 : rect.right() - (i + 1) * bw;
            p.drawRect(QRectF(x, rect.top(), bw + 0.5, rect.height()));
        }
    } else {
        // 未知类型按淡入淡出处理
        color.setAlphaF(a);
        p.setBrush(color);
        p.drawRect(rect);
    }
    p.restore();
}
