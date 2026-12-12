#include "Icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>

namespace {

QPixmap basePixmap()
{
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    return pm;
}

QPen iconPen(const QColor &color = QColor("#ececec"))
{
    QPen pen(color, 1.7);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    return pen;
}

} // namespace

QIcon galIcon(const QString &name)
{
    QPixmap pm = basePixmap();
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    if (name == "select") {
        QPolygonF arrow;
        arrow << QPointF(6, 3) << QPointF(6, 18) << QPointF(10.2, 14.2)
              << QPointF(13, 20.5) << QPointF(15.4, 19.4) << QPointF(12.7, 13.2)
              << QPointF(18, 13);
        p.setPen(iconPen());
        p.setBrush(QColor("#ececec"));
        p.drawPolygon(arrow);
    } else if (name == "hand") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(8, 9.5, 8.5, 9.5), 3, 3);
        p.drawLine(QPointF(9, 10), QPointF(9, 5.5));
        p.drawLine(QPointF(11.6, 9.5), QPointF(11.6, 4.5));
        p.drawLine(QPointF(14.2, 9.5), QPointF(14.2, 5.5));
        p.drawLine(QPointF(16.5, 10.5), QPointF(18.5, 8));
    } else if (name == "brush") {
        p.setPen(iconPen());
        QPainterPath path;
        path.moveTo(4.5, 19.5);
        path.cubicTo(8, 13, 11, 11, 15.5, 5.5);
        p.drawPath(path);
        p.setBrush(QColor("#d7d7d7"));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(4.8, 19.2), 1.8, 1.8);
    } else if (name == "rect") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(4, 6, 16, 12), 2, 2);
    } else if (name == "ellipse") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QRectF(4, 6, 16, 12));
    } else if (name == "line") {
        p.setPen(iconPen());
        p.drawLine(QPointF(5, 18.5), QPointF(19, 5.5));
        p.setBrush(QColor("#d7d7d7"));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(5, 18.5), 1.6, 1.6);
        p.drawEllipse(QPointF(19, 5.5), 1.6, 1.6);
    } else if (name == "text") {
        QFont f(QStringLiteral("Consolas"));
        f.setPixelSize(17);
        f.setBold(true);
        p.setFont(f);
        p.setPen(iconPen());
        p.drawText(QRectF(0, 0, 24, 24), Qt::AlignCenter, QStringLiteral("T"));
    } else if (name == "dialogue") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(3, 5, 18, 13), 3, 3);
        p.setPen(QPen(QColor("#9fb6e0"), 1.4));
        p.drawLine(QPointF(6.5, 10), QPointF(17.5, 10));
        p.drawLine(QPointF(6.5, 13.5), QPointF(13.5, 13.5));
    } else if (name == "image") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(3.5, 5, 17, 14), 2, 2);
        p.setPen(QPen(QColor("#9fb6e0"), 1.4));
        QPainterPath path;
        path.moveTo(5, 16.5);
        path.lineTo(9.5, 11.5);
        path.lineTo(12.5, 14.5);
        path.lineTo(15, 11);
        path.lineTo(19, 16.5);
        p.drawPath(path);
        p.setBrush(QColor("#9fb6e0"));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(15.5, 9), 1.4, 1.4);
    } else if (name == "video") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(3.5, 5, 17, 14), 2, 2);
        QPolygonF tri;
        tri << QPointF(10, 8.5) << QPointF(16, 12) << QPointF(10, 15.5);
        p.setBrush(QColor("#d7d7d7"));
        p.setPen(Qt::NoPen);
        p.drawPolygon(tri);
    } else if (name == "audio") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(14.5, 5), QPointF(14.5, 16));
        p.drawLine(QPointF(14.5, 5), QPointF(19, 7));
        p.setBrush(QColor("#d7d7d7"));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(11.2, 16.5), 3.2, 2.4);
    } else if (name == "font") {
        QFont f(QStringLiteral("Microsoft YaHei UI"));
        f.setPixelSize(13);
        f.setBold(true);
        p.setFont(f);
        p.setPen(iconPen());
        p.drawText(QRectF(1, 2, 22, 20), Qt::AlignCenter, QStringLiteral("Aa"));
    } else if (name == "save") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(4, 3.5, 16, 17), 2, 2);
        p.drawRect(QRectF(8, 3.5, 8, 5));
        p.drawRoundedRect(QRectF(7, 12, 10, 8), 1, 1);
    } else if (name == "component") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(4, 4, 11, 11), 2, 2);
        p.drawLine(QPointF(17.5, 12), QPointF(17.5, 20));
        p.drawLine(QPointF(13.5, 16), QPointF(21.5, 16));
    } else if (name == "anim") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QRectF(3, 6, 12, 12));
        QPolygonF tri;
        tri << QPointF(8, 9) << QPointF(13.5, 12) << QPointF(8, 15);
        p.setBrush(QColor("#d7d7d7"));
        p.setPen(Qt::NoPen);
        p.drawPolygon(tri);
        p.setPen(iconPen(QColor("#e8c46a")));
        p.drawLine(QPointF(19, 5), QPointF(19, 9));
        p.drawLine(QPointF(17, 7), QPointF(21, 7));
    } else if (name == "preview") {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#8fd0a0"));
        QPolygonF tri;
        tri << QPointF(7, 4.5) << QPointF(19.5, 12) << QPointF(7, 19.5);
        p.drawPolygon(tri);
    } else if (name == "export") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(12, 3.5), QPointF(12, 14));
        p.drawLine(QPointF(8, 10), QPointF(12, 14));
        p.drawLine(QPointF(16, 10), QPointF(12, 14));
        p.drawLine(QPointF(5, 16.5), QPointF(5, 20));
        p.drawLine(QPointF(19, 16.5), QPointF(19, 20));
        p.drawLine(QPointF(5, 20), QPointF(19, 20));
    } else if (name == "fit") {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4, 4, 16, 16));
        p.drawLine(QPointF(8, 8), QPointF(8, 12));
        p.drawLine(QPointF(8, 8), QPointF(12, 8));
        p.drawLine(QPointF(16, 16), QPointF(16, 12));
        p.drawLine(QPointF(16, 16), QPointF(12, 16));
    } else {
        p.setPen(iconPen());
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(4, 4, 16, 16), 3, 3);
    }
    p.end();
    return QIcon(pm);
}
