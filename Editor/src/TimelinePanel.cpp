#include "TimelinePanel.h"

#include "ProjectStore.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

TimelinePanel::TimelinePanel(ProjectStore *store, QWidget *parent)
    : QWidget(parent), m_store(store)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(5);

    m_title = new QLabel(QStringLiteral("未选择元素"), this);
    m_title->setStyleSheet(QStringLiteral("color:#a8b6d0;"));
    layout->addWidget(m_title);

    auto *row = new QHBoxLayout;
    row->setSpacing(4);
    m_propCombo = new QComboBox(this);
    m_propCombo->addItem(QStringLiteral("X 位移"), "x");
    m_propCombo->addItem(QStringLiteral("Y 位移"), "y");
    m_propCombo->addItem(QStringLiteral("宽度"), "w");
    m_propCombo->addItem(QStringLiteral("高度"), "h");
    m_propCombo->addItem(QStringLiteral("透明度"), "opacity");
    m_propCombo->addItem(QStringLiteral("旋转"), "rotation");
    m_propCombo->addItem(QStringLiteral("缩放"), "scale");
    row->addWidget(m_propCombo);

    m_timeSpin = new QDoubleSpinBox(this);
    m_timeSpin->setRange(0, 1);
    m_timeSpin->setSingleStep(0.05);
    m_timeSpin->setDecimals(2);
    m_timeSpin->setValue(0);
    m_timeSpin->setPrefix(QStringLiteral("t "));
    row->addWidget(m_timeSpin);

    m_valueSpin = new QDoubleSpinBox(this);
    m_valueSpin->setRange(-5000, 5000);
    m_valueSpin->setDecimals(2);
    m_valueSpin->setValue(0);
    m_valueSpin->setPrefix(QStringLiteral("v "));
    row->addWidget(m_valueSpin);

    auto *addBtn = new QPushButton(QStringLiteral("添加/更新关键帧"), this);
    row->addWidget(addBtn);
    auto *delBtn = new QPushButton(QStringLiteral("删除选中"), this);
    row->addWidget(delBtn);
    layout->addLayout(row);

    auto *presets = new QHBoxLayout;
    presets->setSpacing(4);
    presets->addWidget(new QLabel(QStringLiteral("快捷动画："), this));
    const QList<QPair<QString, QString>> list = {
        {QStringLiteral("淡入"), "fadeIn"},   {QStringLiteral("上升"), "rise"},
        {QStringLiteral("下落"), "drop"},     {QStringLiteral("左滑入"), "slideLeft"},
        {QStringLiteral("右滑入"), "slideRight"}, {QStringLiteral("放大"), "zoomIn"},
        {QStringLiteral("弹出"), "pop"}};
    for (const auto &p : list) {
        auto *btn = new QToolButton(this);
        btn->setText(p.first);
        const QString preset = p.second;
        QObject::connect(btn, &QToolButton::clicked, this, [this, preset] { applyPreset(preset); });
        presets->addWidget(btn);
    }
    presets->addStretch(1);
    layout->addLayout(presets);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({QStringLiteral("时间 t (0-1)"), QStringLiteral("值"),
                                        QStringLiteral("说明")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setAlternatingRowColors(true);
    layout->addWidget(m_table, 1);

    QObject::connect(m_propCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                     [this](int) { rebuildTable(); });
    QObject::connect(addBtn, &QPushButton::clicked, this, &TimelinePanel::addKey);
    QObject::connect(delBtn, &QPushButton::clicked, this, &TimelinePanel::removeKey);
    QObject::connect(m_table, &QTableWidget::cellChanged, this, &TimelinePanel::onCellChanged);

    rebuildTable();
}

void TimelinePanel::setScene(const QString &sceneId)
{
    m_sceneId = sceneId;
    refresh();
}

void TimelinePanel::setSelection(const QVector<QString> &ids)
{
    m_elementId = ids.size() == 1 ? ids.first() : QString();
    refresh();
}

GalElement *TimelinePanel::currentElement()
{
    if (!m_store || m_elementId.isEmpty())
        return nullptr;
    return m_store->project.element(m_sceneId, m_elementId);
}

void TimelinePanel::refresh()
{
    GalElement *e = currentElement();
    m_title->setText(e ? QStringLiteral("元素：%1").arg(e->name)
                       : QStringLiteral("未选择元素（在画布或图层中选择一个元素）"));
    rebuildTable();
}

void TimelinePanel::rebuildTable()
{
    m_filling = true;
    m_table->setRowCount(0);
    GalElement *e = currentElement();
    if (!e) {
        m_filling = false;
        return;
    }
    const QString prop = m_propCombo->currentData().toString();
    const QVector<GalKey> keys = e->animCfg.keys.value(prop);
    for (int i = 0; i < keys.size(); ++i) {
        m_table->insertRow(i);
        auto *tItem = new QTableWidgetItem(QString::number(keys[i].t, 'f', 2));
        auto *vItem = new QTableWidgetItem(QString::number(keys[i].v, 'f', 2));
        auto *hItem = new QTableWidgetItem;
        hItem->setFlags(Qt::ItemIsEnabled);
        hItem->setText(keys[i].t <= 0.001 ? QStringLiteral("起始")
                      : keys[i].t >= 0.999 ? QStringLiteral("结束")
                                           : QStringLiteral("中间"));
        m_table->setItem(i, 0, tItem);
        m_table->setItem(i, 1, vItem);
        m_table->setItem(i, 2, hItem);
    }
    m_filling = false;
}

void TimelinePanel::addKey()
{
    GalElement *e = currentElement();
    if (!e)
        return;
    m_store->pushUndo();
    const QString prop = m_propCombo->currentData().toString();
    QVector<GalKey> &keys = e->animCfg.keys[prop];
    const double t = m_timeSpin->value();
    const double v = m_valueSpin->value();
    bool replaced = false;
    for (GalKey &k : keys) {
        if (std::abs(k.t - t) < 0.001) {
            k.v = v;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        GalKey k;
        k.t = t;
        k.v = v;
        keys.append(k);
    }
    std::sort(keys.begin(), keys.end(), [](const GalKey &a, const GalKey &b) { return a.t < b.t; });
    if (e->anim == QLatin1String("none"))
        e->anim = QStringLiteral("custom");
    e->animCfg.preset = QStringLiteral("custom");
    m_store->markModified();
    rebuildTable();
    emit changed();
}

void TimelinePanel::removeKey()
{
    GalElement *e = currentElement();
    if (!e)
        return;
    const int row = m_table->currentRow();
    if (row < 0)
        return;
    m_store->pushUndo();
    const QString prop = m_propCombo->currentData().toString();
    QVector<GalKey> &keys = e->animCfg.keys[prop];
    if (row < keys.size())
        keys.removeAt(row);
    m_store->markModified();
    rebuildTable();
    emit changed();
}

void TimelinePanel::applyPreset(const QString &preset)
{
    GalElement *e = currentElement();
    if (!e)
        return;
    m_store->pushUndo();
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
    m_store->markModified();
    rebuildTable();
    emit changed();
}

void TimelinePanel::onCellChanged(int row, int col)
{
    if (m_filling)
        return;
    GalElement *e = currentElement();
    if (!e)
        return;
    const QString prop = m_propCombo->currentData().toString();
    QVector<GalKey> &keys = e->animCfg.keys[prop];
    if (row < 0 || row >= keys.size())
        return;
    auto *item = m_table->item(row, col);
    if (!item)
        return;
    bool ok = false;
    const double v = item->text().toDouble(&ok);
    if (!ok)
        return;
    m_store->pushUndo();
    if (col == 0)
        keys[row].t = qBound(0.0, v, 1.0);
    else if (col == 1)
        keys[row].v = v;
    std::sort(keys.begin(), keys.end(), [](const GalKey &a, const GalKey &b) { return a.t < b.t; });
    m_store->markModified();
    m_filling = true;
    rebuildTable();
    m_filling = false;
    emit changed();
}
