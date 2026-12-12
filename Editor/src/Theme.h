#pragma once

#include <QColor>
#include <QString>

class QApplication;

// 扁平纯色主题（对标 Photoshop 深灰），不使用渐变与圆角特效
namespace Theme {

inline const QColor WindowBg(0x32, 0x32, 0x32);
inline const QColor PanelBg(0x2b, 0x2b, 0x2b);
inline const QColor PanelDeep(0x25, 0x25, 0x25);
inline const QColor HeaderBg(0x3a, 0x3a, 0x3a);
inline const QColor Border(0x1a, 0x1a, 0x1a);
inline const QColor BorderLight(0x4a, 0x4a, 0x4a);
inline const QColor Text(0xd7, 0xd7, 0xd7);
inline const QColor TextDim(0x96, 0x96, 0x96);
inline const QColor Accent(0x2d, 0x8c, 0xeb);
inline const QColor AccentDark(0x1f, 0x66, 0xad);
inline const QColor CanvasBg(0x1e, 0x1e, 0x1e);
inline const QColor Selection(0x2d, 0x8c, 0xeb);

void apply(QApplication &app);
QString styleSheet();

} // namespace Theme
