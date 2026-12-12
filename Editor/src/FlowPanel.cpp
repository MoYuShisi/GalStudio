#include "FlowPanel.h"

#include "ProjectStore.h"
#include "Theme.h"

#include <QFontMetrics>
#include <QGraphicsItem>
#include <QGraphicsPathItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsScene>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QQueue>
#include <QSet>
#include <QSizeF>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {

constexpr double kNodeW = 250.0;
constexpr double kNodeH = 104.0;

QString bgLabel(const GalBackground &bg)
{
    if (bg.type == "color")
        return QStringLiteral("纯色背景");
    if (bg.type == "gradient")
        return QStringLiteral("渐变背景");
    if (bg.type == "video")
        return QStringLiteral("视频背景");
    return QStringLiteral("图片背景");
}

QColor edgeColor(const QString &kind)
{
    if (kind == "next")
        return QColor(0x6a, 0x86, 0xb8);
    if (kind == "goto")
        return QColor(0x8a, 0x8a, 0xa0);
    return QColor(0xd0, 0x8a, 0x4a);
}

class FlowEdgeItem : public QGraphicsItem
{
public:
    FlowEdgeItem(QPointF from, QPointF to, const QColor &color, bool dashed, const QString &label)
        : m_color(color), m_dashed(dashed), m_label(label)
    {
        QPainterPath path(from);
        double c1x = from.x() + 90;
        double c2x = to.x() - 90;
        if (to.x() < from.x()) {
            const double midY = (from.y() + to.y()) / 2.0;
            path.cubicTo(QPointF(from.x() + 70, midY - 70), QPointF(to.x() - 70, midY + 70), to);
        } else {
            path.cubicTo(QPointF(c1x, from.y()), QPointF(c2x, to.y()), to);
        }
        m_path = path;
        QPolygonF arrow;
        arrow << to << QPointF(to.x() - 13, to.y() - 6) << QPointF(to.x() - 13, to.y() + 6);
        m_arrow = arrow;
        m_labelPos = path.pointAtPercent(0.5) + QPointF(-10, -20);
        setZValue(-1);
    }

    QRectF boundingRect() const override
    {
        QRectF r = m_path.boundingRect().united(m_arrow.boundingRect());
        if (!m_label.isEmpty())
            r = r.united(QRectF(m_labelPos, QSizeF(120, 22)));
        return r.adjusted(-16, -16, 16, 16);
    }

    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        p->setRenderHint(QPainter::Antialiasing, true);
        QPen pen(m_color, 1.6);
        if (m_dashed)
            pen.setStyle(Qt::DashLine);
        p->setPen(pen);
        p->setBrush(Qt::NoBrush);
        p->drawPath(m_path);
        p->setPen(Qt::NoPen);
        p->setBrush(m_color);
        p->drawPolygon(m_arrow);
        if (!m_label.isEmpty()) {
            QFont f(QStringLiteral("Microsoft YaHei UI"));
            f.setPixelSize(10);
            p->setFont(f);
            const QFontMetrics fm(f);
            const QString elided = fm.elidedText(m_label, Qt::ElideRight, 130);
            const QRectF box(m_labelPos, QSizeF(fm.horizontalAdvance(elided) + 10, 18));
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(0x1c, 0x1e, 0x24, 230));
            p->drawRoundedRect(box, 3, 3);
            p->setPen(QColor("#d8b07a"));
            p->drawText(box, Qt::AlignCenter, elided);
        }
    }

private:
    QPainterPath m_path;
    QPolygonF m_arrow;
    QColor m_color;
    bool m_dashed;
    QString m_label;
    QPointF m_labelPos;
};

class FlowNodeItem : public QGraphicsItem
{
public:
    FlowNodeItem(FlowPanel *panel, const GalScene &scene, bool current, bool isTitle, bool isStart,
                 bool isEnd)
        : m_panel(panel), m_sceneId(scene.id), m_name(scene.name), m_lines(scene.lines.size()),
          m_bg(bgLabel(scene.bg)), m_current(current), m_title(isTitle), m_start(isStart),
          m_end(isEnd)
    {
        setFlags(QGraphicsItem::ItemIsMovable | QGraphicsItem::ItemIsSelectable
                 | QGraphicsItem::ItemSendsGeometryChanges);
        setAcceptHoverEvents(true);
        setCursor(Qt::PointingHandCursor);
        setToolTip(QStringLiteral("%1\n%2 句台词\n双击：打开场景\n右键：更多操作").arg(scene.name).arg(scene.lines.size()));
    }

    QRectF boundingRect() const override { return QRectF(0, 0, kNodeW, kNodeH); }
    QString sceneId() const { return m_sceneId; }

    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        p->setRenderHint(QPainter::Antialiasing, true);
        const QRectF r(0, 0, kNodeW, kNodeH);
        QPainterPath path;
        path.addRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);

        QColor fill = m_current ? QColor(0x2d, 0x3b, 0x54) : QColor(0x26, 0x28, 0x30);
        if (isSelected())
            fill = QColor(0x32, 0x40, 0x58);
        p->setBrush(fill);
        QPen pen(m_current ? QColor(0x2d, 0x8c, 0xeb) : QColor(0x3d, 0x42, 0x4f), m_current ? 2.0 : 1.0);
        p->setPen(pen);
        p->drawPath(path);

        // 标记条
        double badgeX = kNodeW - 10;
        auto drawBadge = [&](const QString &text, const QColor &color) {
            QFont f(QStringLiteral("Microsoft YaHei UI"));
            f.setPixelSize(10);
            p->setFont(f);
            const QFontMetrics fm(f);
            const double w = fm.horizontalAdvance(text) + 10;
            badgeX -= w + 4;
            const QRectF box(badgeX, 8, w, 17);
            p->setPen(Qt::NoPen);
            p->setBrush(color);
            p->drawRoundedRect(box, 3, 3);
            p->setPen(Qt::white);
            p->drawText(box, Qt::AlignCenter, text);
        };
        if (m_title)
            drawBadge(QStringLiteral("标题"), QColor(0xb0, 0x8a, 0x2a));
        if (m_start)
            drawBadge(QStringLiteral("开始"), QColor(0x2a, 0x8a, 0x50));
        if (m_end)
            drawBadge(QStringLiteral("结尾"), QColor(0x7a, 0x4a, 0xb0));

        QFont titleFont(QStringLiteral("Microsoft YaHei UI"));
        titleFont.setPixelSize(14);
        titleFont.setBold(true);
        p->setFont(titleFont);
        const QFontMetrics tfm(titleFont);
        p->setPen(QColor("#eef1f8"));
        p->drawText(QRectF(12, 12, kNodeW - 24, 24), Qt::AlignLeft | Qt::AlignVCenter,
                    tfm.elidedText(m_name, Qt::ElideRight, int(kNodeW - 24)));

        QFont subFont(QStringLiteral("Microsoft YaHei UI"));
        subFont.setPixelSize(11);
        p->setFont(subFont);
        p->setPen(QColor("#9aa2b5"));
        p->drawText(QRectF(12, 42, kNodeW - 24, 20), Qt::AlignLeft | Qt::AlignVCenter,
                    QStringLiteral("%1 句台词 · %2").arg(m_lines).arg(m_bg));
        p->setPen(QColor("#6f778a"));
        p->drawText(QRectF(12, kNodeH - 26, kNodeW - 24, 18), Qt::AlignLeft | Qt::AlignVCenter,
                    m_sceneId);
    }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override
    {
        m_panel->beginNodeDrag();
        QGraphicsItem::mousePressEvent(event);
    }

    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override
    {
        QGraphicsItem::mouseReleaseEvent(event);
        m_panel->commitNodePosition(m_sceneId, pos());
    }

    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override
    {
        Q_UNUSED(event);
        m_panel->activateScene(m_sceneId);
    }

    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override
    {
        m_panel->showSceneMenu(m_sceneId, event->screenPos());
        event->accept();
    }

private:
    FlowPanel *m_panel;
    QString m_sceneId;
    QString m_name;
    int m_lines;
    QString m_bg;
    bool m_current;
    bool m_title;
    bool m_start;
    bool m_end;
};

class FlowView : public QGraphicsView
{
public:
    explicit FlowView(QGraphicsScene *scene, QWidget *parent = nullptr) : QGraphicsView(scene, parent)
    {
        setRenderHint(QPainter::Antialiasing, true);
        setRenderHint(QPainter::TextAntialiasing, true);
        setDragMode(QGraphicsView::NoDrag);
        setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
        setBackgroundBrush(QColor(0x1e, 0x1e, 0x22));
        setFrameShape(QFrame::NoFrame);
    }

protected:
    void wheelEvent(QWheelEvent *event) override
    {
        if (event->modifiers() & Qt::ControlModifier) {
            const double f = event->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15;
            scale(f, f);
            event->accept();
            return;
        }
        QGraphicsView::wheelEvent(event);
    }
};

} // namespace

FlowPanel::FlowPanel(ProjectStore *store, QWidget *parent) : QWidget(parent), m_store(store)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto *row = new QHBoxLayout;
    row->setSpacing(3);
    auto *autoBtn = new QToolButton(this);
    autoBtn->setText(QStringLiteral("自动布局"));
    auto *fitBtn = new QToolButton(this);
    fitBtn->setText(QStringLiteral("适应窗口"));
    auto *refreshBtn = new QToolButton(this);
    refreshBtn->setText(QStringLiteral("刷新"));
    row->addWidget(autoBtn);
    row->addWidget(fitBtn);
    row->addWidget(refreshBtn);
    row->addStretch(1);
    m_hint = new QLabel(QStringLiteral("拖动节点排版 · 双击打开场景 · 右键设置跳转"), this);
    m_hint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
    m_hint->setWordWrap(false);
    m_hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_hint->setToolTip(QStringLiteral("拖动节点排版；双击节点打开场景；右键设置开始/标题/结尾与场景跳转"));
    row->addWidget(m_hint);
    layout->addLayout(row);

    m_scene = new QGraphicsScene(this);
    m_scene->setSceneRect(-100, -100, 1400, 800);
    m_view = new FlowView(m_scene, this);
    m_view->setMinimumHeight(260);
    layout->addWidget(m_view, 1);

    connect(autoBtn, &QToolButton::clicked, this, [this] { autoLayout(); });
    connect(fitBtn, &QToolButton::clicked, this, [this] { fitView(); });
    connect(refreshBtn, &QToolButton::clicked, this, [this] { refresh(); });

    refresh();
}

void FlowPanel::setCurrentScene(const QString &sceneId)
{
    if (m_currentScene == sceneId)
        return;
    m_currentScene = sceneId;
    refresh();
}

void FlowPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, [this] { fitView(); });
}

void FlowPanel::refresh()
{
    rebuild();
}

void FlowPanel::rebuild()
{
    m_scene->clear();
    if (!m_store)
        return;

    // 计算位置：已有布局优先，否则网格
    struct Placed {
        QString id;
        QPointF pos;
    };
    QVector<Placed> placed;
    int index = 0;
    for (const GalScene &s : m_store->project.scenes) {
        QPointF pos;
        if (s.flowX > -90000 && s.flowY > -90000) {
            pos = QPointF(s.flowX, s.flowY);
        } else {
            const int col = index % 3;
            const int row = index / 3;
            pos = QPointF(60 + col * 330, 60 + row * 160);
        }
        placed.append({s.id, pos});
        ++index;
    }

    // 节点
    for (const GalScene &s : m_store->project.scenes) {
        bool isTitle = s.id == m_store->project.titleSceneId;
        bool isStart = s.id == m_store->project.startSceneId;
        bool isEnd = s.id == m_store->project.endingSceneId;
        auto *item = new FlowNodeItem(this, s, s.id == m_currentScene, isTitle, isStart, isEnd);
        for (const Placed &p : placed) {
            if (p.id == s.id) {
                item->setPos(p.pos);
                break;
            }
        }
        m_scene->addItem(item);
    }

    // 连线
    auto addEdge = [this](const QString &fromId, const QString &toId, const QString &kind,
                          const QString &label) {
        if (fromId.isEmpty() || toId.isEmpty() || fromId == toId)
            return;
        QRectF a, b;
        for (QGraphicsItem *item : m_scene->items()) {
            if (auto *node = dynamic_cast<FlowNodeItem *>(item)) {
                if (node->sceneId() == fromId)
                    a = QRectF(node->pos(), QSizeF(kNodeW, kNodeH));
                else if (node->sceneId() == toId)
                    b = QRectF(node->pos(), QSizeF(kNodeW, kNodeH));
            }
        }
        if (a.isNull() || b.isNull())
            return;
        const QPointF from(a.right(), a.center().y());
        const QPointF to(b.left(), b.center().y());
        auto *edge = new FlowEdgeItem(from, to, edgeColor(kind), kind != "next", label);
        m_scene->addItem(edge);
    };

    for (const GalScene &s : m_store->project.scenes) {
        if (!s.next.isEmpty())
            addEdge(s.id, s.next, QStringLiteral("next"), QStringLiteral("场景结束"));
        for (const GalLine &l : s.lines) {
            if (!l.gotoScene.isEmpty())
                addEdge(s.id, l.gotoScene, QStringLiteral("goto"), QStringLiteral("跳转"));
            for (const GalChoice &c : l.choices) {
                if (c.gotoScene.isEmpty())
                    continue;
                addEdge(s.id, c.gotoScene, QStringLiteral("choice"), c.text.left(14));
            }
        }
    }

    m_scene->setSceneRect(m_scene->itemsBoundingRect().adjusted(-80, -80, 80, 80));
}

void FlowPanel::autoLayout()
{
    if (!m_store || m_store->project.scenes.isEmpty())
        return;

    QHash<QString, int> depth;
    QQueue<QString> queue;
    auto seed = [&](const QString &id) {
        if (!id.isEmpty() && m_store->project.scene(id) && !depth.contains(id)) {
            depth.insert(id, 0);
            queue.enqueue(id);
        }
    };
    seed(m_store->project.titleSceneId);
    seed(m_store->project.startSceneId);

    while (!queue.isEmpty()) {
        const QString id = queue.dequeue();
        const int d = depth.value(id);
        const GalScene *s = m_store->project.scene(id);
        if (!s)
            continue;
        auto visit = [&](const QString &target) {
            if (target.isEmpty() || !m_store->project.scene(target))
                return;
            if (!depth.contains(target) || depth.value(target) < d + 1) {
                depth.insert(target, d + 1);
                queue.enqueue(target);
            }
        };
        visit(s->next);
        for (const GalLine &l : s->lines) {
            visit(l.gotoScene);
            for (const GalChoice &c : l.choices)
                visit(c.gotoScene);
        }
    }

    int maxDepth = 0;
    for (auto it = depth.constBegin(); it != depth.constEnd(); ++it)
        maxDepth = qMax(maxDepth, it.value());
    int orphanRow = 0;
    for (const GalScene &s : m_store->project.scenes) {
        if (!depth.contains(s.id))
            depth.insert(s.id, maxDepth + 1 + orphanRow++ / 3);
    }

    m_store->pushUndo();
    QHash<QString, int> rowUsed;
    for (GalScene &s : m_store->project.scenes) {
        const int d = depth.value(s.id, 0);
        const int row = rowUsed.value(QString::number(d), 0);
        rowUsed[QString::number(d)] = row + 1;
        s.flowX = 60 + d * 340;
        s.flowY = 60 + row * 170;
    }
    m_store->markModified();
    rebuild();
    fitView();
    emit sceneListModified();
}

void FlowPanel::fitView()
{
    if (m_scene->items().isEmpty())
        return;
    m_view->fitInView(m_scene->itemsBoundingRect().adjusted(-40, -40, 40, 40),
                      Qt::KeepAspectRatio);
}

void FlowPanel::activateScene(const QString &sceneId)
{
    emit sceneActivated(sceneId);
}

void FlowPanel::openSceneSettings(const QString &sceneId)
{
    emit sceneSettingsRequested(sceneId);
}

void FlowPanel::beginNodeDrag()
{
    if (m_dragSnapshot)
        return;
    m_store->pushUndo();
    m_dragSnapshot = true;
}

void FlowPanel::commitNodePosition(const QString &sceneId, const QPointF &pos)
{
    const bool hadSnapshot = m_dragSnapshot;
    m_dragSnapshot = false;
    GalScene *s = m_store->project.scene(sceneId);
    if (!s)
        return;
    if (qAbs(s->flowX - pos.x()) < 0.5 && qAbs(s->flowY - pos.y()) < 0.5)
        return;
    if (!hadSnapshot)
        m_store->pushUndo();
    s->flowX = pos.x();
    s->flowY = pos.y();
    m_store->markModified();
    QTimer::singleShot(10, this, [this] { rebuild(); });
    emit sceneListModified();
}

void FlowPanel::showSceneMenu(const QString &sceneId, const QPoint &globalPos)
{
    GalScene *s = m_store->project.scene(sceneId);
    if (!s)
        return;
    QMenu menu(this);
    QAction *open = menu.addAction(QStringLiteral("打开场景"));
    QAction *settings = menu.addAction(QStringLiteral("场景设置…"));
    menu.addSeparator();
    QAction *asTitle = menu.addAction(QStringLiteral("设为标题画面"));
    QAction *asStart = menu.addAction(QStringLiteral("设为开始场景"));
    QAction *asEnd = menu.addAction(QStringLiteral("设为结尾画面"));
    menu.addSeparator();
    QMenu *nextMenu = menu.addMenu(QStringLiteral("场景结束跳转"));
    QAction *noneAct = nextMenu->addAction(QStringLiteral("（无）"));
    QList<QAction *> sceneActs;
    for (const GalScene &target : m_store->project.scenes) {
        if (target.id == sceneId)
            continue;
        sceneActs.append(nextMenu->addAction(target.name));
    }
    menu.addSeparator();
    QAction *create = menu.addAction(QStringLiteral("新建场景"));

    QAction *chosen = menu.exec(globalPos);
    if (!chosen)
        return;
    if (chosen == open) {
        activateScene(sceneId);
    } else if (chosen == settings) {
        openSceneSettings(sceneId);
    } else if (chosen == asTitle || chosen == asStart || chosen == asEnd) {
        m_store->pushUndo();
        if (chosen == asTitle)
            m_store->project.titleSceneId = sceneId;
        else if (chosen == asStart)
            m_store->project.startSceneId = sceneId;
        else
            m_store->project.endingSceneId = sceneId;
        m_store->markModified();
        rebuild();
        emit sceneListModified();
    } else if (chosen == noneAct) {
        m_store->pushUndo();
        s->next.clear();
        m_store->markModified();
        rebuild();
        emit sceneListModified();
    } else if (sceneActs.contains(chosen)) {
        const int idx = sceneActs.indexOf(chosen);
        int count = 0;
        for (const GalScene &target : m_store->project.scenes) {
            if (target.id == sceneId)
                continue;
            if (count++ == idx) {
                m_store->pushUndo();
                s->next = target.id;
                m_store->markModified();
                rebuild();
                emit sceneListModified();
                break;
            }
        }
    } else if (chosen == create) {
        m_store->pushUndo();
        GalScene ns;
        ns.id = GalProject::newId("sc_");
        ns.name = m_store->project.uniqueSceneName(QStringLiteral("新场景"));
        GalLine l;
        l.id = GalProject::newId("ln_");
        l.text = QStringLiteral("新的台词。");
        ns.lines.append(l);
        ns.flowX = s->flowX + 320;
        ns.flowY = s->flowY + 40;
        m_store->project.scenes.append(ns);
        m_store->markModified();
        rebuild();
        emit sceneListModified();
        emit sceneActivated(ns.id);
    }
}
