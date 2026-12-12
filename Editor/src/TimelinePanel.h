#pragma once

#include "Model.h"

#include <QWidget>

class ProjectStore;
class QComboBox;
class QTableWidget;
class QLabel;
class QDoubleSpinBox;

// 关键帧时间轴（针对当前选中元素的动画）
class TimelinePanel : public QWidget
{
    Q_OBJECT
public:
    explicit TimelinePanel(ProjectStore *store, QWidget *parent = nullptr);

    void setScene(const QString &sceneId);
    void setSelection(const QVector<QString> &ids);
    void refresh();

signals:
    void changed();

private:
    GalElement *currentElement();
    void rebuildTable();
    void addKey();
    void removeKey();
    void applyPreset(const QString &preset);
    void onCellChanged(int row, int col);

    ProjectStore *m_store;
    QString m_sceneId;
    QString m_elementId;
    QComboBox *m_propCombo = nullptr;
    QDoubleSpinBox *m_timeSpin = nullptr;
    QDoubleSpinBox *m_valueSpin = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_title = nullptr;
    bool m_filling = false;
};
