#pragma once

#include <QString>

class ProjectStore;
class QWidget;

// 导出独立游戏（C# Avalonia 播放器 + .gal 工程）
namespace GalExporter {
bool exportGame(QWidget *parent, ProjectStore *store, QString *outDir, QString *error);
}
