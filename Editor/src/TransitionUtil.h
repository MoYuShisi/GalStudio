#pragma once

#include "Model.h"

#include <QColor>
#include <QRectF>

class QPainter;

// 转场绘制与缓动（编辑器预览、转场库预览共用）
double transitionEase(const QString &ease, double t);

// progress 0..1（0 与 1 都是完全无遮罩，中点覆盖全屏）
void paintTransitionOverlay(QPainter &p, const QRectF &rect, const GalTransitionSpec &spec,
                            double progress);
