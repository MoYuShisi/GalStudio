#include "TransitionsPanel.h"

#include "Dialogs.h"
#include "ProjectStore.h"
#include "Theme.h"
#include "TransitionUtil.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLinearGradient>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

// ============================================================
//  转场预览
// ============================================================
TransitionPreviewDialog::TransitionPreviewDialog(const GalTransitionSpec &spec, QWidget *parent)
    : QDialog(parent), m_spec(spec)
{
    setWindowTitle(QStringLiteral("转场预览 · %1").arg(spec.name));
    resize(760, 430);
    setModal(true);
    setStyleSheet(QStringLiteral("background:#101014;"));
    setCursor(Qt::PointingHandCursor);
    m_clock = new QElapsedTimer;
    m_clock->start();
    m_timer = new QTimer(this);
    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, [this] { update(); });
    m_timer->start();
}

void TransitionPreviewDialog::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF r = rect();
    // 假画面
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0, QColor("#1b2440"));
    g.setColorAt(1, QColor("#0d1020"));
    p.fillRect(r, g);
    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPixelSize(34);
    p.setFont(f);
    p.setPen(QColor("#dfe6ff"));
    p.drawText(r.adjusted(0, 0, 0, -60), Qt::AlignCenter,
               QStringLiteral("转场预览 · %1").arg(m_spec.name));
    f.setPixelSize(16);
    p.setFont(f);
    p.setPen(QColor("#8a94b0"));
    p.drawText(r.adjusted(0, 90, 0, 0), Qt::AlignCenter,
               QStringLiteral("点击重播 · Esc 关闭"));

    const double duration = qMax(1.0, double(m_spec.duration));
    const double cycle = duration + 650.0;
    const double elapsed = double(m_clock->elapsed() % int(cycle));
    double progress = 1.0;
    if (elapsed < duration)
        progress = elapsed / duration;
    // 结束后保留一小段无遮罩画面
    paintTransitionOverlay(p, r, m_spec, progress);
}

void TransitionPreviewDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape)
        close();
    QDialog::keyPressEvent(event);
}

void TransitionPreviewDialog::mousePressEvent(QMouseEvent *)
{
    m_clock->restart();
    update();
}

// ============================================================
//  转场库
// ============================================================
TransitionsPanel::TransitionsPanel(ProjectStore *store, QWidget *parent)
    : QWidget(parent), m_store(store)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto *row = new QHBoxLayout;
    row->setSpacing(3);
    auto *newBtn = new QToolButton(this);
    newBtn->setText(QStringLiteral("＋ 新建"));
    auto *editBtn = new QToolButton(this);
    editBtn->setText(QStringLiteral("编辑"));
    auto *dupBtn = new QToolButton(this);
    dupBtn->setText(QStringLiteral("复制"));
    auto *delBtn = new QToolButton(this);
    delBtn->setText(QStringLiteral("删除"));
    auto *previewBtn = new QToolButton(this);
    previewBtn->setText(QStringLiteral("▶ 预览"));
    row->addWidget(newBtn);
    row->addWidget(editBtn);
    row->addWidget(dupBtn);
    row->addWidget(delBtn);
    row->addStretch(1);
    row->addWidget(previewBtn);
    layout->addLayout(row);

    m_list = new QListWidget(this);
    m_list->setAlternatingRowColors(true);
    layout->addWidget(m_list, 1);

    auto *hint = new QLabel(QStringLiteral("转场可用于「场景/章节切换」与「句子切换」，可在属性 → 工程 → 默认转场里设置默认效果。"), this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
    layout->addWidget(hint);

    connect(newBtn, &QToolButton::clicked, this, &TransitionsPanel::createTransition);
    connect(editBtn, &QToolButton::clicked, this, &TransitionsPanel::editCurrent);
    connect(dupBtn, &QToolButton::clicked, this, &TransitionsPanel::duplicateCurrent);
    connect(delBtn, &QToolButton::clicked, this, &TransitionsPanel::deleteCurrent);
    connect(previewBtn, &QToolButton::clicked, this, &TransitionsPanel::previewCurrent);
    connect(m_list, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem *cur, QListWidgetItem *) {
                if (cur)
                    m_currentRef = cur->data(Qt::UserRole).toString();
            });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        m_currentRef = item->data(Qt::UserRole).toString();
        if (item->data(Qt::UserRole + 1).toBool())
            previewCurrent();
        else
            editCurrent();
    });

    refresh();
}

GalTransition *TransitionsPanel::findTransition(const QString &id)
{
    for (GalTransition &t : m_store->project.transitions) {
        if (t.id == id)
            return &t;
    }
    return nullptr;
}

GalTransitionSpec TransitionsPanel::specFor(const QString &ref)
{
    return resolveTransition(m_store->project, ref);
}

void TransitionsPanel::refresh()
{
    const QString keep = m_currentRef;
    m_list->clear();
    auto addHeader = [this](const QString &text) {
        auto *item = new QListWidgetItem(text, m_list);
        item->setFlags(Qt::NoItemFlags);
        QFont f = item->font();
        f.setBold(true);
        item->setFont(f);
        item->setForeground(QColor("#8fa8d8"));
        item->setData(Qt::UserRole, QString());
    };
    addHeader(QStringLiteral("自定义转场"));
    for (const GalTransition &t : m_store->project.transitions) {
        auto *item = new QListWidgetItem(
            QStringLiteral("%1    [%2 · %3ms]").arg(t.name, transitionDisplayType(t.type)).arg(t.duration),
            m_list);
        item->setData(Qt::UserRole, t.id);
        item->setData(Qt::UserRole + 1, false);
        if (t.id == keep)
            m_list->setCurrentItem(item);
    }
    if (m_store->project.transitions.isEmpty()) {
        auto *item = new QListWidgetItem(QStringLiteral("（暂无自定义转场，点击「新建」创建）"), m_list);
        item->setFlags(Qt::NoItemFlags);
        item->setForeground(QColor("#777777"));
    }
    addHeader(QStringLiteral("内置转场（默认可用）"));
    for (const GalTransition &t : builtinTransitions()) {
        if (t.type == "none")
            continue;
        auto *item = new QListWidgetItem(
            QStringLiteral("%1    [%2]").arg(t.name, QStringLiteral("内置")), m_list);
        item->setData(Qt::UserRole, t.id);
        item->setData(Qt::UserRole + 1, true);
        if (t.id == keep)
            m_list->setCurrentItem(item);
    }
}

void TransitionsPanel::createTransition()
{
    GalTransition t;
    t.id = GalProject::newId("tr_");
    t.name = QStringLiteral("新转场");
    t.type = "fade";
    t.duration = 450;
    GalTransition edited = t;
    if (!GalDialogs::editTransition(this, t, edited)) {
        refresh();
        return;
    }
    m_store->pushUndo();
    m_store->project.transitions.append(edited);
    m_store->markModified();
    m_currentRef = edited.id;
    refresh();
    emit transitionsChanged();
}

void TransitionsPanel::editCurrent()
{
    const QString ref = m_currentRef;
    GalTransition *t = findTransition(ref);
    if (!t) {
        if (ref.startsWith(QLatin1String("builtin:"))) {
            duplicateCurrent();
            return;
        }
        QMessageBox::information(this, QStringLiteral("转场库"),
                                 QStringLiteral("请先选择一个自定义转场。"));
        return;
    }
    GalTransition edited = *t;
    if (!GalDialogs::editTransition(this, *t, edited))
        return;
    m_store->pushUndo();
    *t = edited;
    m_store->markModified();
    refresh();
    emit transitionsChanged();
}

void TransitionsPanel::duplicateCurrent()
{
    GalTransitionSpec spec = specFor(m_currentRef);
    if (spec.type == "none" && m_currentRef.isEmpty())
        return;
    m_store->pushUndo();
    GalTransition t;
    t.id = GalProject::newId("tr_");
    t.name = QStringLiteral("%1 副本").arg(spec.name.isEmpty() ? QStringLiteral("转场") : spec.name);
    t.type = spec.type;
    t.duration = spec.duration;
    t.ease = spec.ease;
    t.color = spec.color.name();
    m_store->project.transitions.append(t);
    m_store->markModified();
    m_currentRef = t.id;
    refresh();
    emit transitionsChanged();
}

void TransitionsPanel::deleteCurrent()
{
    GalTransition *t = findTransition(m_currentRef);
    if (!t)
        return;
    if (QMessageBox::question(this, QStringLiteral("删除转场"),
                              QStringLiteral("确定删除转场「%1」？").arg(t->name))
        != QMessageBox::Yes)
        return;
    m_store->pushUndo();
    for (int i = 0; i < m_store->project.transitions.size(); ++i) {
        if (m_store->project.transitions[i].id == m_currentRef) {
            m_store->project.transitions.removeAt(i);
            break;
        }
    }
    // 清理引用
    if (m_store->project.defaultSceneTransition == m_currentRef)
        m_store->project.defaultSceneTransition = "builtin:fade";
    if (m_store->project.defaultLineTransition == m_currentRef)
        m_store->project.defaultLineTransition = "builtin:none";
    if (m_store->project.defaultChapterTransition == m_currentRef)
        m_store->project.defaultChapterTransition = "builtin:fade";
    for (GalScene &s : m_store->project.scenes) {
        if (s.transition == m_currentRef)
            s.transition.clear();
        for (GalLine &l : s.lines) {
            if (l.transition == m_currentRef)
                l.transition.clear();
        }
    }
    m_store->markModified();
    m_currentRef.clear();
    refresh();
    emit transitionsChanged();
}

void TransitionsPanel::previewCurrent()
{
    if (m_currentRef.isEmpty())
        return;
    GalTransitionSpec spec = specFor(m_currentRef);
    if (spec.type == "none") {
        QMessageBox::information(this, QStringLiteral("转场"), QStringLiteral("这是「无转场」效果。"));
        return;
    }
    spec.color = QColor(spec.color.isValid() ? spec.color.name() : QStringLiteral("#000000"));
    TransitionPreviewDialog dlg(spec, this);
    dlg.exec();
}
