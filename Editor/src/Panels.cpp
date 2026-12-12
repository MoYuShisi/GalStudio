#include "Panels.h"

#include "Dialogs.h"
#include "ProjectStore.h"
#include "Theme.h"

#include <QAbstractItemView>
#include <QAudioOutput>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDropEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaPlayer>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>

#include <algorithm>
#include <functional>
#include <QToolButton>
#include <QVBoxLayout>

// ============================================================
//  场景面板
// ============================================================
ScenesPanel::ScenesPanel(ProjectStore *store, QWidget *parent)
    : QWidget(parent), m_store(store)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto *btns = new QHBoxLayout;
    btns->setSpacing(3);
    auto *addBtn = new QToolButton(this);
    addBtn->setText(QStringLiteral("＋"));
    addBtn->setToolTip(QStringLiteral("新建场景"));
    auto *dupBtn = new QToolButton(this);
    dupBtn->setText(QStringLiteral("⧉"));
    dupBtn->setToolTip(QStringLiteral("复制场景"));
    auto *delBtn = new QToolButton(this);
    delBtn->setText(QStringLiteral("－"));
    delBtn->setToolTip(QStringLiteral("删除场景"));
    auto *upBtn = new QToolButton(this);
    upBtn->setText(QStringLiteral("↑"));
    upBtn->setToolTip(QStringLiteral("上移"));
    auto *downBtn = new QToolButton(this);
    downBtn->setText(QStringLiteral("↓"));
    downBtn->setToolTip(QStringLiteral("下移"));
    auto *bgBtn = new QToolButton(this);
    bgBtn->setText(QStringLiteral("场景设置"));
    btns->addWidget(addBtn);
    btns->addWidget(dupBtn);
    btns->addWidget(delBtn);
    btns->addWidget(upBtn);
    btns->addWidget(downBtn);
    btns->addStretch(1);
    btns->addWidget(bgBtn);
    layout->addLayout(btns);

    m_list = new QListWidget(this);
    m_list->setAlternatingRowColors(true);
    m_list->setUniformItemSizes(true);
    layout->addWidget(m_list, 1);

    connect(addBtn, &QToolButton::clicked, this, [this] {
        m_store->pushUndo();
        GalScene s;
        s.id = GalProject::newId("sc_");
        s.name = m_store->project.uniqueSceneName(QStringLiteral("新场景"));
        GalElement d;
        d.id = GalProject::newId("el_");
        d.type = "dialogue";
        d.name = QStringLiteral("台词");
        d.w = qMin(1500.0, double(m_store->project.stageW) * 0.78);
        d.h = 190;
        d.x = (m_store->project.stageW - d.w) / 2.0;
        d.y = m_store->project.stageH - d.h - 50;
        d.fill = "#14141cf0";
        d.stroke = "#3a3a4a";
        d.strokeWidth = 1;
        d.color = "#e8e8f0";
        d.fontSize = 34;
        d.bind = "dialogue";
        d.text = QStringLiteral("……");
        s.elements.append(d);
        GalLine l;
        l.id = GalProject::newId("ln_");
        l.text = QStringLiteral("新的台词。");
        s.lines.append(l);
        m_store->project.scenes.append(s);
        m_store->markModified();
        refresh();
        setCurrentScene(s.id);
        emit sceneActivated(s.id);
        emit sceneListModified();
    });

    connect(dupBtn, &QToolButton::clicked, this, [this] {
        const QString id = currentSceneId();
        const int idx = m_store->project.sceneIndex(id);
        if (idx < 0)
            return;
        m_store->pushUndo();
        GalScene copy = m_store->project.scenes[idx];
        copy.id = GalProject::newId("sc_");
        copy.name = m_store->project.uniqueSceneName(copy.name + QStringLiteral(" 副本"));
        for (GalElement &e : copy.elements)
            e.id = GalProject::newId("el_");
        for (GalLine &l : copy.lines) {
            l.id = GalProject::newId("ln_");
            for (GalChoice &c : l.choices)
                c.id = GalProject::newId("ch_");
        }
        m_store->project.scenes.insert(idx + 1, copy);
        m_store->markModified();
        refresh();
        setCurrentScene(copy.id);
        emit sceneActivated(copy.id);
        emit sceneListModified();
    });

    connect(delBtn, &QToolButton::clicked, this, [this] {
        if (m_store->project.scenes.size() <= 1)
            return;
        const int idx = m_store->project.sceneIndex(currentSceneId());
        if (idx < 0)
            return;
        if (QMessageBox::question(this, QStringLiteral("删除场景"),
                                  QStringLiteral("确定删除场景「%1」？")
                                      .arg(m_store->project.scenes[idx].name))
            != QMessageBox::Yes)
            return;
        m_store->pushUndo();
        const QString removedId = m_store->project.scenes[idx].id;
        m_store->project.scenes.removeAt(idx);
        if (m_store->project.startSceneId == removedId)
            m_store->project.startSceneId = m_store->project.scenes.first().id;
        if (m_store->project.titleSceneId == removedId)
            m_store->project.titleSceneId = m_store->project.scenes.first().id;
        if (m_store->project.endingSceneId == removedId)
            m_store->project.endingSceneId.clear();
        for (GalScene &s : m_store->project.scenes) {
            if (s.next == removedId)
                s.next.clear();
            for (GalLine &l : s.lines) {
                if (l.gotoScene == removedId)
                    l.gotoScene.clear();
                for (GalChoice &c : l.choices)
                    if (c.gotoScene == removedId)
                        c.gotoScene.clear();
            }
        }
        m_store->markModified();
        refresh();
        setCurrentScene(m_store->project.scenes[qMax(0, idx - 1)].id);
        emit sceneActivated(currentSceneId());
        emit sceneListModified();
    });

    connect(upBtn, &QToolButton::clicked, this, [this] {
        const int idx = m_store->project.sceneIndex(currentSceneId());
        if (idx <= 0)
            return;
        m_store->pushUndo();
        m_store->project.scenes.move(idx, idx - 1);
        m_store->markModified();
        refresh();
        setCurrentScene(currentSceneId());
        emit sceneListModified();
    });

    connect(downBtn, &QToolButton::clicked, this, [this] {
        const int idx = m_store->project.sceneIndex(currentSceneId());
        if (idx < 0 || idx >= m_store->project.scenes.size() - 1)
            return;
        m_store->pushUndo();
        m_store->project.scenes.move(idx, idx + 1);
        m_store->markModified();
        refresh();
        setCurrentScene(currentSceneId());
        emit sceneListModified();
    });

    connect(bgBtn, &QToolButton::clicked, this, [this] {
        const QString id = currentSceneId();
        if (!id.isEmpty())
            emit sceneSettingsRequested(id);
    });

    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_filling || row < 0)
            return;
        const QString id = m_list->item(row)->data(Qt::UserRole).toString();
        emit sceneActivated(id);
    });

    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        const QString id = item->data(Qt::UserRole).toString();
        emit sceneSettingsRequested(id);
    });

    refresh();
}

void ScenesPanel::refresh()
{
    if (!m_store)
        return;
    const QString current = currentSceneId();
    m_filling = true;
    m_list->clear();
    for (const GalScene &s : m_store->project.scenes) {
        QString label = s.name;
        if (s.id == m_store->project.titleSceneId)
            label += QStringLiteral("   [标题]");
        if (s.id == m_store->project.startSceneId)
            label += QStringLiteral("   [开始]");
        if (s.id == m_store->project.endingSceneId)
            label += QStringLiteral("   [结尾]");
        auto *item = new QListWidgetItem(label, m_list);
        item->setData(Qt::UserRole, s.id);
    }
    m_filling = false;
    if (!current.isEmpty())
        setCurrentScene(current);
    else if (m_list->count() > 0)
        m_list->setCurrentRow(0);
}

void ScenesPanel::setCurrentScene(const QString &id)
{
    m_filling = true;
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->data(Qt::UserRole).toString() == id) {
            m_list->setCurrentRow(i);
            break;
        }
    }
    m_filling = false;
}

QString ScenesPanel::currentSceneId() const
{
    auto *item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

// ============================================================
//  素材库
// ============================================================
AssetListWidget::AssetListWidget(QWidget *parent) : QListWidget(parent)
{
    setViewMode(QListView::IconMode);
    setIconSize(QSize(84, 84));
    setGridSize(QSize(100, 108));
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setWordWrap(true);
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setTextElideMode(Qt::ElideMiddle);
}

QMimeData *AssetListWidget::mimeData(const QList<QListWidgetItem *> &items) const
{
    if (items.isEmpty())
        return nullptr;
    auto *mime = new QMimeData;
    mime->setData(QStringLiteral("application/x-galstudio-asset"),
                  items.first()->data(Qt::UserRole).toString().toUtf8());
    return mime;
}

static QPixmap assetPlaceholder(const QString &type, const QString &name)
{
    QPixmap pm(84, 84);
    pm.fill(QColor(0x2a, 0x2a, 0x30));
    QPainter p(&pm);
    p.setPen(QColor(0x88, 0x90, 0xa8));
    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPixelSize(26);
    p.setFont(f);
    const QString glyph = type == "audio" ? QStringLiteral("♪")
                         : type == "video" ? QStringLiteral("▶")
                         : type == "font" ? QStringLiteral("Aa")
                                          : QStringLiteral("?");
    p.drawText(QRect(0, 12, 84, 34), Qt::AlignCenter, glyph);
    f.setPixelSize(9);
    p.setFont(f);
    p.setPen(QColor(0x9a, 0x9a, 0xa6));
    p.drawText(QRect(2, 54, 80, 26), Qt::AlignCenter | Qt::TextWordWrap,
               name.left(14));
    p.end();
    return pm;
}

AssetsPanel::AssetsPanel(ProjectStore *store, QWidget *parent)
    : QWidget(parent), m_store(store)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto *row1 = new QHBoxLayout;
    row1->setSpacing(3);
    const QStringList labels = {QStringLiteral("图片"), QStringLiteral("音频"),
                                QStringLiteral("视频"), QStringLiteral("字体")};
    const QStringList types = {"image", "audio", "video", "font"};
    for (int i = 0; i < labels.size(); ++i) {
        auto *btn = new QToolButton(this);
        btn->setText(QStringLiteral("＋") + labels[i]);
        btn->setToolTip(QStringLiteral("导入%1素材").arg(labels[i]));
        const QString type = types[i];
        connect(btn, &QToolButton::clicked, this, [this, type] { importFiles(type); });
        row1->addWidget(btn);
    }
    layout->addLayout(row1);

    auto *row2 = new QHBoxLayout;
    row2->setSpacing(3);
    auto *editBtn = new QToolButton(this);
    editBtn->setText(QStringLiteral("图片编辑"));
    editBtn->setToolTip(QStringLiteral("裁剪 / 抠图 / 调色"));
    auto *renameBtn = new QToolButton(this);
    renameBtn->setText(QStringLiteral("重命名"));
    auto *delBtn = new QToolButton(this);
    delBtn->setText(QStringLiteral("删除"));
    auto *coverBtn = new QToolButton(this);
    coverBtn->setText(QStringLiteral("设为封面"));
    row2->addWidget(editBtn);
    row2->addWidget(renameBtn);
    row2->addWidget(delBtn);
    row2->addWidget(coverBtn);
    row2->addStretch(1);
    layout->addLayout(row2);

    m_list = new AssetListWidget(this);
    layout->addWidget(m_list, 1);

    connect(editBtn, &QToolButton::clicked, this, [this] {
        const QString id = selectedAsset();
        if (id.isEmpty())
            return;
        const GalAsset *a = m_store->project.asset(id);
        if (a && assetIsImage(*a))
            emit requestImageEdit(id);
    });
    connect(renameBtn, &QToolButton::clicked, this, &AssetsPanel::renameSelected);
    connect(delBtn, &QToolButton::clicked, this, &AssetsPanel::deleteSelected);
    connect(coverBtn, &QToolButton::clicked, this, &AssetsPanel::setCover);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        emit assetActivated(item->data(Qt::UserRole).toString());
    });
    connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QListWidgetItem *item = m_list->itemAt(pos);
        if (!item)
            return;
        m_list->setCurrentItem(item);
        QMenu menu(this);
        QAction *editAct = menu.addAction(QStringLiteral("图片编辑（裁剪/抠图/调色）"));
        menu.addSeparator();
        QAction *renameAct = menu.addAction(QStringLiteral("重命名"));
        QAction *delAct = menu.addAction(QStringLiteral("删除"));
        QAction *coverAct = menu.addAction(QStringLiteral("设为封面"));
        QAction *chosen = menu.exec(m_list->viewport()->mapToGlobal(pos));
        if (chosen == editAct && !selectedAsset().isEmpty())
            emit requestImageEdit(selectedAsset());
        else if (chosen == renameAct)
            renameSelected();
        else if (chosen == delAct)
            deleteSelected();
        else if (chosen == coverAct)
            setCover();
    });
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);

    refresh();
}

void AssetsPanel::refresh()
{
    if (!m_store)
        return;
    const QString keep = selectedAsset();
    m_filling = true;
    m_list->clear();
    for (const GalAsset &a : m_store->project.assets) {
        QIcon icon;
        if (assetIsImage(a)) {
            const QPixmap pm = m_store->thumbnail(a.id, 84);
            icon = pm.isNull() ? QIcon(assetPlaceholder(a.type, a.name)) : QIcon(pm);
        } else {
            icon = QIcon(assetPlaceholder(a.type, a.name));
        }
        auto *item = new QListWidgetItem(icon, a.name, m_list);
        item->setData(Qt::UserRole, a.id);
        item->setToolTip(QStringLiteral("%1\n%2").arg(a.name, a.type));
    }
    m_filling = false;
    if (!keep.isEmpty()) {
        for (int i = 0; i < m_list->count(); ++i) {
            if (m_list->item(i)->data(Qt::UserRole).toString() == keep) {
                m_list->setCurrentRow(i);
                break;
            }
        }
    }
}

QString AssetsPanel::selectedAsset() const
{
    auto *item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void AssetsPanel::importFiles(const QString &typeHint)
{
    QString filter;
    if (typeHint == "image")
        filter = QStringLiteral("图片 (*.png *.jpg *.jpeg *.gif *.webp *.bmp);;所有文件 (*.*)");
    else if (typeHint == "audio")
        filter = QStringLiteral("音频 (*.mp3 *.wav *.ogg *.flac *.m4a *.aac);;所有文件 (*.*)");
    else if (typeHint == "video")
        filter = QStringLiteral("视频 (*.mp4 *.webm *.mov *.mkv);;所有文件 (*.*)");
    else
        filter = QStringLiteral("字体 (*.ttf *.otf);;所有文件 (*.*)");
    const QStringList paths = QFileDialog::getOpenFileNames(this, QStringLiteral("导入素材"), QString(), filter);
    if (paths.isEmpty())
        return;
    for (const QString &path : paths) {
        const QString id = m_store->importAssetFile(path, typeHint);
        if (id.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("导入失败"),
                                 QStringLiteral("无法导入：%1").arg(path));
        }
    }
    refresh();
    emit assetsModified();
}

void AssetsPanel::deleteSelected()
{
    const QString id = selectedAsset();
    if (id.isEmpty())
        return;
    const GalAsset *a = m_store->project.asset(id);
    if (!a)
        return;
    if (QMessageBox::question(this, QStringLiteral("删除素材"),
                              QStringLiteral("确定删除素材「%1」？引用它的元素与台词会被清空。").arg(a->name))
        != QMessageBox::Yes)
        return;
    m_store->pushUndo();
    m_store->removeAsset(id);
    refresh();
    emit assetsModified();
}

void AssetsPanel::renameSelected()
{
    const QString id = selectedAsset();
    GalAsset *a = m_store->project.asset(id);
    if (!a)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("重命名素材"),
                                               QStringLiteral("名称："), QLineEdit::Normal, a->name, &ok);
    if (!ok || name.trimmed().isEmpty())
        return;
    m_store->pushUndo();
    a->name = name.trimmed();
    m_store->markModified();
    refresh();
    emit assetsModified();
}

void AssetsPanel::setCover()
{
    const QString id = selectedAsset();
    const GalAsset *a = m_store->project.asset(id);
    if (!a || !assetIsImage(*a))
        return;
    m_store->pushUndo();
    m_store->project.coverAssetId = id;
    m_store->markModified();
    emit assetsModified();
}

// ============================================================
//  图层面板
// ============================================================
namespace {

// 支持拖动排序的图层表格
class LayerTable : public QTableWidget
{
public:
    explicit LayerTable(QWidget *parent = nullptr) : QTableWidget(parent)
    {
        setDragEnabled(true);
        setAcceptDrops(true);
        setDragDropMode(QAbstractItemView::InternalMove);
        setDefaultDropAction(Qt::MoveAction);
        setDropIndicatorShown(true);
        setDragDropOverwriteMode(false);
    }

    std::function<void(int, int)> onReorder;

protected:
    void dropEvent(QDropEvent *event) override
    {
        const int from = currentRow();
        int to = rowAt(event->position().toPoint().y());
        if (to < 0)
            to = rowCount() - 1;
        if (onReorder)
            onReorder(from, to);
        event->setDropAction(Qt::MoveAction);
        event->accept();
    }
};

} // namespace

LayersPanel::LayersPanel(ProjectStore *store, QWidget *parent)
    : QWidget(parent), m_store(store)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto *btns = new QHBoxLayout;
    btns->setSpacing(3);
    auto *topBtn = new QToolButton(this);
    topBtn->setText(QStringLiteral("置顶"));
    topBtn->setToolTip(QStringLiteral("移到最上层（对话框前）"));
    auto *upBtn = new QToolButton(this);
    upBtn->setText(QStringLiteral("上移"));
    upBtn->setToolTip(QStringLiteral("上移一层"));
    auto *downBtn = new QToolButton(this);
    downBtn->setText(QStringLiteral("下移"));
    downBtn->setToolTip(QStringLiteral("下移一层（可把人物移到对话框后面）"));
    auto *bottomBtn = new QToolButton(this);
    bottomBtn->setText(QStringLiteral("置底"));
    bottomBtn->setToolTip(QStringLiteral("移到最下层"));
    btns->addWidget(topBtn);
    btns->addWidget(upBtn);
    btns->addWidget(downBtn);
    btns->addWidget(bottomBtn);
    btns->addStretch(1);
    layout->addLayout(btns);

    auto *dragHint = new QLabel(QStringLiteral("可直接按住图层上下拖动排序"), this);
    dragHint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
    layout->addWidget(dragHint);

    auto *layerTable = new LayerTable(this);
    layerTable->onReorder = [this](int from, int to) { reorderRows(from, to); };
    m_table = layerTable;
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({QStringLiteral("图层"), QStringLiteral("显示"),
                                        QStringLiteral("锁定")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    m_table->setColumnWidth(1, 44);
    m_table->setColumnWidth(2, 44);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked);
    m_table->setAlternatingRowColors(true);
    layout->addWidget(m_table, 1);

    connect(m_table, &QTableWidget::itemChanged, this, &LayersPanel::onItemChanged);
    connect(topBtn, &QToolButton::clicked, this, [this] { moveSelection(0); });
    connect(upBtn, &QToolButton::clicked, this, [this] { moveSelection(1); });
    connect(downBtn, &QToolButton::clicked, this, [this] { moveSelection(2); });
    connect(bottomBtn, &QToolButton::clicked, this, [this] { moveSelection(3); });
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table, &QTableWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (m_table->itemAt(pos))
            m_table->setCurrentCell(m_table->rowAt(pos.y()), 0);
        QMenu menu(this);
        QAction *top = menu.addAction(QStringLiteral("置顶（最上层）"));
        QAction *up = menu.addAction(QStringLiteral("上移一层"));
        QAction *down = menu.addAction(QStringLiteral("下移一层"));
        QAction *bottom = menu.addAction(QStringLiteral("置底（最下层）"));
        QAction *chosen = menu.exec(m_table->viewport()->mapToGlobal(pos));
        if (chosen == top)
            moveSelection(0);
        else if (chosen == up)
            moveSelection(1);
        else if (chosen == down)
            moveSelection(2);
        else if (chosen == bottom)
            moveSelection(3);
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this] {
        if (m_filling)
            return;
        QVector<QString> ids;
        const auto rows = m_table->selectionModel()->selectedRows();
        for (const QModelIndex &idx : rows) {
            auto *item = m_table->item(idx.row(), 0);
            if (item)
                ids.append(item->data(Qt::UserRole).toString());
        }
        emit selectionChanged(ids);
    });
}

void LayersPanel::setScene(const QString &sceneId)
{
    m_sceneId = sceneId;
    refresh();
}

void LayersPanel::refresh()
{
    if (!m_store)
        return;
    m_filling = true;
    m_table->setRowCount(0);
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (sc) {
        for (int i = sc->elements.size() - 1; i >= 0; --i) {
            const GalElement &e = sc->elements[i];
            const int row = m_table->rowCount();
            m_table->insertRow(row);
            auto *nameItem = new QTableWidgetItem(e.name);
            nameItem->setData(Qt::UserRole, e.id);
            nameItem->setFlags(nameItem->flags() | Qt::ItemIsEditable);
            QString icon = e.type == "text" ? QStringLiteral("T")
                           : e.type == "image" ? QStringLiteral("▣")
                           : e.type == "video" ? QStringLiteral("▶")
                           : e.type == "dialogue" ? QStringLiteral("▤")
                           : e.type == "draw" ? QStringLiteral("✎")
                                              : QStringLiteral("◻");
            nameItem->setText(QStringLiteral("%1  %2").arg(icon, e.name));
            m_table->setItem(row, 0, nameItem);

            auto *visItem = new QTableWidgetItem;
            visItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            visItem->setCheckState(e.visible ? Qt::Checked : Qt::Unchecked);
            visItem->setData(Qt::UserRole, e.id);
            m_table->setItem(row, 1, visItem);

            auto *lockItem = new QTableWidgetItem;
            lockItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            lockItem->setCheckState(e.locked ? Qt::Checked : Qt::Unchecked);
            lockItem->setData(Qt::UserRole, e.id);
            m_table->setItem(row, 2, lockItem);
        }
    }
    m_filling = false;
}

void LayersPanel::setSelection(const QVector<QString> &ids)
{
    m_filling = true;
    m_table->clearSelection();
    for (int r = 0; r < m_table->rowCount(); ++r) {
        auto *item = m_table->item(r, 0);
        if (item && ids.contains(item->data(Qt::UserRole).toString())) {
            m_table->selectRow(r);
            m_table->scrollToItem(item);
            break;
        }
    }
    m_filling = false;
}

void LayersPanel::onItemChanged(QTableWidgetItem *item)
{
    if (m_filling || !m_store)
        return;
    const int row = item->row();
    auto *nameItem = m_table->item(row, 0);
    if (!nameItem)
        return;
    const QString id = nameItem->data(Qt::UserRole).toString();
    GalElement *e = m_store->project.element(m_sceneId, id);
    if (!e)
        return;
    if (item->column() == 1) {
        e->visible = item->checkState() == Qt::Checked;
    } else if (item->column() == 2) {
        e->locked = item->checkState() == Qt::Checked;
    } else if (item->column() == 0) {
        QString text = item->text();
        const int space = text.indexOf(QStringLiteral("  "));
        e->name = space >= 0 ? text.mid(space + 2) : text;
    }
    m_store->markModified();
    emit layersModified();
}

void LayersPanel::moveSelection(int mode)
{
    if (!m_store)
        return;
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc)
        return;
    QSet<QString> selected;
    const auto rows = m_table->selectionModel()->selectedRows();
    for (const QModelIndex &idx : rows) {
        auto *item = m_table->item(idx.row(), 0);
        if (item)
            selected.insert(item->data(Qt::UserRole).toString());
    }
    if (selected.isEmpty())
        return;

    auto isSel = [&selected](const GalElement &e) { return selected.contains(e.id); };

    m_store->pushUndo();
    if (mode == 0 || mode == 3) {
        QVector<GalElement> moved;
        for (int i = sc->elements.size() - 1; i >= 0; --i) {
            if (isSel(sc->elements[i])) {
                moved.prepend(sc->elements[i]);
                sc->elements.removeAt(i);
            }
        }
        if (mode == 0) {
            for (const GalElement &e : moved)
                sc->elements.append(e);
        } else {
            for (int i = 0; i < moved.size(); ++i)
                sc->elements.insert(i, moved[i]);
        }
    } else if (mode == 1) {
        // 上移一层：向数组末尾移动（更靠上层）
        for (int i = sc->elements.size() - 2; i >= 0; --i) {
            if (isSel(sc->elements[i]) && !isSel(sc->elements[i + 1]))
                std::swap(sc->elements[i], sc->elements[i + 1]);
        }
    } else {
        for (int i = 1; i < sc->elements.size(); ++i) {
            if (isSel(sc->elements[i]) && !isSel(sc->elements[i - 1]))
                std::swap(sc->elements[i], sc->elements[i - 1]);
        }
    }
    m_store->markModified();
    refresh();
    QVector<QString> ids(selected.begin(), selected.end());
    setSelection(ids);
    emit layersModified();
}

void LayersPanel::reorderRows(int fromRow, int toRow)
{
    if (!m_store)
        return;
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc || fromRow < 0 || fromRow >= m_table->rowCount())
        return;
    QStringList ids;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        auto *item = m_table->item(r, 0);
        ids << (item ? item->data(Qt::UserRole).toString() : QString());
    }
    if (ids.isEmpty())
        return;
    if (toRow < 0)
        toRow = ids.size() - 1;
    if (toRow >= ids.size())
        toRow = ids.size() - 1;
    if (fromRow == toRow)
        return;
    // 先验证所有 id 都能找到，避免半途失败
    if (ids.size() != sc->elements.size())
        return;
    ids.move(fromRow, toRow);
    QVector<GalElement> ordered;
    ordered.reserve(sc->elements.size());
    for (int i = ids.size() - 1; i >= 0; --i) {
        bool found = false;
        for (const GalElement &e : sc->elements) {
            if (e.id == ids[i]) {
                ordered.append(e);
                found = true;
                break;
            }
        }
        if (!found)
            return;
    }
    m_store->pushUndo();
    sc->elements = ordered;
    m_store->markModified();
    refresh();
    setSelection({ids[toRow]});
    emit layersModified();
}

// ============================================================
//  剧情面板
// ============================================================
StoryPanel::StoryPanel(ProjectStore *store, QWidget *parent)
    : QWidget(parent), m_store(store)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto *tools = new QHBoxLayout;
    tools->setSpacing(3);
    auto *addBtn = new QToolButton(this);
    addBtn->setText(QStringLiteral("＋ 台词"));
    auto *delBtn = new QToolButton(this);
    delBtn->setText(QStringLiteral("－ 删除"));
    auto *upBtn = new QToolButton(this);
    upBtn->setText(QStringLiteral("↑"));
    auto *downBtn = new QToolButton(this);
    downBtn->setText(QStringLiteral("↓"));
    auto *detailBtn = new QToolButton(this);
    detailBtn->setText(QStringLiteral("台词详情"));
    auto *branchBtn = new QToolButton(this);
    branchBtn->setText(QStringLiteral("编辑分支…"));
    branchBtn->setToolTip(QStringLiteral("编辑当前这句的选择分支（选项）"));
    auto *ttsBtn = new QToolButton(this);
    ttsBtn->setText(QStringLiteral("生成语音"));
    auto *playBtn = new QToolButton(this);
    playBtn->setText(QStringLiteral("试听"));
    tools->addWidget(addBtn);
    tools->addWidget(delBtn);
    tools->addWidget(upBtn);
    tools->addWidget(downBtn);
    tools->addWidget(detailBtn);
    tools->addWidget(branchBtn);
    tools->addWidget(ttsBtn);
    tools->addWidget(playBtn);
    tools->addStretch(1);
    layout->addLayout(tools);

    m_table = new QTableWidget(this);
    m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_table->setMinimumWidth(280);
    m_table->setColumnCount(10);
    m_table->setHorizontalHeaderLabels({QStringLiteral("#"), QStringLiteral("说话人"),
                                        QStringLiteral("台词"), QStringLiteral("语音"),
                                        QStringLiteral("音效"), QStringLiteral("BGM"),
                                        QStringLiteral("跳转"), QStringLiteral("分支"),
                                        QStringLiteral("显示元素"), QStringLiteral("隐藏元素")});
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->setColumnWidth(0, 36);
    m_table->setColumnWidth(1, 90);
    for (int c = 3; c <= 5; ++c)
        m_table->setColumnWidth(c, 120);
    m_table->setColumnWidth(6, 110);
    m_table->setColumnWidth(7, 70);
    m_table->setColumnWidth(8, 110);
    m_table->setColumnWidth(9, 110);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    layout->addWidget(m_table, 1);

    m_audio = new QAudioOutput(this);
    m_audio->setVolume(1.0);
    m_player = new QMediaPlayer(this);
    m_player->setAudioOutput(m_audio);

    connect(m_table, &QTableWidget::cellChanged, this, &StoryPanel::onCellChanged);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &StoryPanel::onCellDoubleClicked);
    connect(m_table, &QTableWidget::cellClicked, this, [this](int row, int col) {
        if (m_filling || col != 6)
            return;
        GalScene *sc = m_store->project.scene(m_sceneId);
        if (!sc || row < 0 || row >= sc->lines.size())
            return;
        const QString target = sc->lines[row].gotoScene;
        if (!target.isEmpty())
            emit sceneJumpRequested(target);
    });
    connect(m_table, &QTableWidget::currentCellChanged, this,
            [this](int row, int, int, int) {
                if (m_filling || row < 0)
                    return;
                emit lineSelected(row);
            });
    connect(addBtn, &QToolButton::clicked, this, &StoryPanel::addLine);
    connect(delBtn, &QToolButton::clicked, this, &StoryPanel::removeLine);
    connect(upBtn, &QToolButton::clicked, this, [this] { moveLine(-1); });
    connect(downBtn, &QToolButton::clicked, this, [this] { moveLine(1); });
    connect(detailBtn, &QToolButton::clicked, this, [this] {
        const int row = currentLine();
        if (row >= 0)
            emit requestLineDetail(row);
    });
    connect(branchBtn, &QToolButton::clicked, this, [this] {
        GalScene *sc = m_store->project.scene(m_sceneId);
        const int row = currentLine();
        if (!sc || row < 0 || row >= sc->lines.size()) {
            QMessageBox::information(this, QStringLiteral("分支选项"),
                                     QStringLiteral("请先在剧情表中点选一句台词。"));
            return;
        }
        QVector<GalChoice> choices = sc->lines[row].choices;
        if (!GalDialogs::editChoices(this, m_store, choices))
            return;
        m_store->pushUndo();
        sc->lines[row].choices = choices;
        m_store->markModified();
        updateRow(row);
        emit linesModified();
    });
    connect(ttsBtn, &QToolButton::clicked, this, [this] {
        const int row = currentLine();
        if (row >= 0)
            emit requestTts(row);
    });
    connect(playBtn, &QToolButton::clicked, this, [this] {
        GalScene *sc = m_store->project.scene(m_sceneId);
        const int row = currentLine();
        if (!sc || row < 0 || row >= sc->lines.size())
            return;
        const GalLine &l = sc->lines[row];
        if (!l.voice.isEmpty())
            playAsset(l.voice);
        else if (!l.sfx.isEmpty())
            playAsset(l.sfx);
    });
}

void StoryPanel::setScene(const QString &sceneId)
{
    m_sceneId = sceneId;
    refresh();
}

int StoryPanel::currentLine() const
{
    return m_table->currentRow() >= 0 ? m_table->currentRow() : -1;
}

void StoryPanel::selectLine(int index)
{
    if (index >= 0 && index < m_table->rowCount())
        m_table->selectRow(index);
}

void StoryPanel::refresh()
{
    if (!m_store)
        return;
    m_filling = true;
    m_table->setRowCount(0);
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (sc) {
        for (int i = 0; i < sc->lines.size(); ++i) {
            m_table->insertRow(i);
            auto *idxItem = new QTableWidgetItem(QString::number(i + 1));
            idxItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            m_table->setItem(i, 0, idxItem);

            auto *sp = new QTableWidgetItem(sc->lines[i].speaker);
            m_table->setItem(i, 1, sp);

            auto *tx = new QTableWidgetItem(sc->lines[i].text);
            m_table->setItem(i, 2, tx);

            for (int c = 3; c <= 9; ++c) {
                auto *it = new QTableWidgetItem;
                it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                m_table->setItem(i, c, it);
            }
            m_table->item(i, 8)->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
            m_table->item(i, 9)->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
            updateRow(i);
        }
    }
    m_filling = false;
}

void StoryPanel::updateRow(int row)
{
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc || row < 0 || row >= sc->lines.size())
        return;
    const GalLine &l = sc->lines[row];
    const bool guard = m_filling;
    m_filling = true;

    auto nameOf = [this](const QString &id) {
        const GalAsset *a = m_store->project.asset(id);
        return a ? a->name : (id.isEmpty() ? QStringLiteral("—") : id);
    };
    m_table->item(row, 3)->setText(l.voice.isEmpty() ? QStringLiteral("—") : nameOf(l.voice));
    m_table->item(row, 4)->setText(l.sfx.isEmpty() ? QStringLiteral("—") : nameOf(l.sfx));
    m_table->item(row, 5)->setText(l.bgm.isEmpty() ? QStringLiteral("—") : nameOf(l.bgm));
    if (l.gotoScene.isEmpty()) {
        m_table->item(row, 6)->setText(QStringLiteral("—"));
    } else {
        const GalScene *target = m_store->project.scene(l.gotoScene);
        m_table->item(row, 6)->setText(target ? target->name : l.gotoScene);
    }
    m_table->item(row, 7)->setText(l.choices.isEmpty()
                                       ? QStringLiteral("—")
                                       : QStringLiteral("%1 个").arg(l.choices.size()));
    if (m_table->item(row, 8)->text() != l.showEl)
        m_table->item(row, 8)->setText(l.showEl);
    if (m_table->item(row, 9)->text() != l.hideEl)
        m_table->item(row, 9)->setText(l.hideEl);
    m_table->item(row, 3)->setToolTip(l.voice);
    m_table->item(row, 4)->setToolTip(l.sfx);
    m_table->item(row, 5)->setToolTip(l.bgm);
    m_filling = guard;
}

void StoryPanel::onCellChanged(int row, int col)
{
    if (m_filling || !m_store)
        return;
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc || row < 0 || row >= sc->lines.size())
        return;
    GalLine &l = sc->lines[row];
    auto *item = m_table->item(row, col);
    if (!item)
        return;
    if (col == 1)
        l.speaker = item->text();
    else if (col == 2)
        l.text = item->text();
    else if (col == 8)
        l.showEl = item->text();
    else if (col == 9)
        l.hideEl = item->text();
    else
        return;
    m_store->markModified();
    emit linesModified();
}

void StoryPanel::onCellDoubleClicked(int row, int col)
{
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc || row < 0 || row >= sc->lines.size())
        return;
    GalLine &l = sc->lines[row];
    if (col == 3 || col == 4 || col == 5) {
        m_store->pushUndo();
        const QString current = col == 3 ? l.voice : col == 4 ? l.sfx : l.bgm;
        const QString id = GalDialogs::pickAsset(this, m_store, QStringLiteral("audio"), current,
                                                 QStringLiteral("选择音频素材"));
        if (col == 3)
            l.voice = id;
        else if (col == 4)
            l.sfx = id;
        else
            l.bgm = id;
        m_store->markModified();
        updateRow(row);
        emit linesModified();
    } else if (col == 6) {
        QStringList names{QStringLiteral("（不跳转）")};
        for (const GalScene &s : m_store->project.scenes)
            names << s.name;
        bool ok = false;
        const GalScene *cur = m_store->project.scene(l.gotoScene);
        const QString curName = cur ? cur->name : names.first();
        const QString chosen = QInputDialog::getItem(this, QStringLiteral("跳转场景"),
                                                     QStringLiteral("播放完本句后跳转到："),
                                                     names, names.indexOf(curName), false, &ok);
        if (!ok)
            return;
        m_store->pushUndo();
        const int idx = names.indexOf(chosen) - 1;
        l.gotoScene = idx >= 0 ? m_store->project.scenes[idx].id : QString();
        m_store->markModified();
        updateRow(row);
        emit linesModified();
    } else if (col == 7) {
        GalDialogs::editChoices(this, m_store, l.choices);
        m_store->markModified();
        updateRow(row);
        emit linesModified();
    }
}

void StoryPanel::addLine()
{
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc)
        return;
    m_store->pushUndo();
    GalLine l;
    l.id = GalProject::newId("ln_");
    l.text = QStringLiteral("新台词");
    const int row = currentLine();
    const int at = row >= 0 ? row + 1 : sc->lines.size();
    sc->lines.insert(at, l);
    m_store->markModified();
    refresh();
    selectLine(at);
    emit linesModified();
}

void StoryPanel::removeLine()
{
    GalScene *sc = m_store->project.scene(m_sceneId);
    const int row = currentLine();
    if (!sc || row < 0 || row >= sc->lines.size())
        return;
    m_store->pushUndo();
    sc->lines.removeAt(row);
    m_store->markModified();
    refresh();
    if (m_table->rowCount() > 0)
        selectLine(qMin(row, m_table->rowCount() - 1));
    emit linesModified();
}

void StoryPanel::moveLine(int delta)
{
    GalScene *sc = m_store->project.scene(m_sceneId);
    const int row = currentLine();
    if (!sc || row < 0 || row + delta < 0 || row + delta >= sc->lines.size())
        return;
    m_store->pushUndo();
    sc->lines.move(row, row + delta);
    m_store->markModified();
    refresh();
    selectLine(row + delta);
    emit linesModified();
}

void StoryPanel::playAsset(const QString &assetId)
{
    if (assetId.isEmpty())
        return;
    if (m_playingAsset == assetId) {
        m_player->stop();
        m_playingAsset.clear();
        return;
    }
    const QString path = m_store->mediaPath(assetId);
    if (path.isEmpty())
        return;
    m_playingAsset = assetId;
    m_player->setSource(QUrl::fromLocalFile(path));
    m_player->play();
}
