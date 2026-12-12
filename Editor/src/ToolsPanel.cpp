#include "ToolsPanel.h"

#include "Canvas.h"
#include "Icons.h"
#include "Panels.h"
#include "ProjectStore.h"
#include "Theme.h"

#include <QButtonGroup>
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDrag>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QListWidget>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// 可拖到画布元素上的动画列表
class AnimList : public QListWidget
{
public:
    explicit AnimList(QWidget *parent = nullptr) : QListWidget(parent)
    {
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setSelectionMode(QAbstractItemView::SingleSelection);
        setAlternatingRowColors(false);
    }

protected:
    QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override
    {
        if (items.isEmpty())
            return nullptr;
        auto *mime = new QMimeData;
        mime->setData(QStringLiteral("application/x-galstudio-anim"),
                      items.first()->data(Qt::UserRole).toString().toUtf8());
        return mime;
    }
};

// 可拖到画布上的界面模板按钮
class DragToolButton : public QToolButton
{
public:
    explicit DragToolButton(const QString &kind, QWidget *parent = nullptr)
        : QToolButton(parent), m_kind(kind)
    {
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        m_pressPos = event->position().toPoint();
        QToolButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!(event->buttons() & Qt::LeftButton))
            return;
        if ((event->position().toPoint() - m_pressPos).manhattanLength()
            < QApplication::startDragDistance())
            return;
        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        mime->setData(QStringLiteral("application/x-galstudio-template"), m_kind.toUtf8());
        drag->setMimeData(mime);
        drag->exec(Qt::CopyAction);
    }

private:
    QPoint m_pressPos;
    QString m_kind;
};

} // namespace

ToolsPanel::ToolsPanel(ProjectStore *store, StageCanvas *canvas, StoryPanel *story, QWidget *parent)
    : QWidget(parent), m_store(store), m_canvas(canvas), m_story(story)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll);

    auto *body = new QWidget(scroll);
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    // ---------- 绘图工具 ----------
    {
        auto *box = new QGroupBox(QStringLiteral("绘图工具"), body);
        auto *grid = new QGridLayout(box);
        grid->setContentsMargins(6, 8, 6, 6);
        grid->setSpacing(3);
        m_toolGroup = new QButtonGroup(box);
        m_toolGroup->setExclusive(true);

        struct ToolDef {
            QString icon;
            QString tip;
            int id;
        };
        const QList<ToolDef> tools = {
            {QStringLiteral("select"), QStringLiteral("选择 / 移动 / 缩放 / 旋转 (V)"), StageCanvas::Select},
            {QStringLiteral("hand"), QStringLiteral("平移画布 (H)"), StageCanvas::Hand},
            {QStringLiteral("brush"), QStringLiteral("画笔 (B)"), StageCanvas::Brush},
            {QStringLiteral("rect"), QStringLiteral("矩形 (U)"), StageCanvas::Rect},
            {QStringLiteral("ellipse"), QStringLiteral("椭圆 (O)"), StageCanvas::Ellipse},
            {QStringLiteral("line"), QStringLiteral("直线 (L)"), StageCanvas::Line},
            {QStringLiteral("text"), QStringLiteral("文本 (T)"), StageCanvas::TextTool},
        };
        int index = 0;
        for (const ToolDef &def : tools) {
            auto *btn = new QToolButton(box);
            btn->setIcon(galIcon(def.icon));
            btn->setIconSize(QSize(22, 22));
            btn->setToolTip(def.tip);
            btn->setCheckable(true);
            btn->setFixedSize(38, 32);
            if (def.id == StageCanvas::Select)
                btn->setChecked(true);
            m_toolGroup->addButton(btn, def.id);
            grid->addWidget(btn, index / 4, index % 4);
            ++index;
        }
        auto *dialogBtn = new QToolButton(box);
        dialogBtn->setIcon(galIcon(QStringLiteral("dialogue")));
        dialogBtn->setIconSize(QSize(22, 22));
        dialogBtn->setToolTip(QStringLiteral("插入台词框"));
        dialogBtn->setFixedSize(38, 32);
        grid->addWidget(dialogBtn, index / 4, index % 4);

        connect(m_toolGroup, &QButtonGroup::idClicked, this, [this](int id) {
            m_canvas->setTool(StageCanvas::Tool(id));
        });
        connect(dialogBtn, &QToolButton::clicked, this,
                [this] { m_canvas->addDialogueElement(QPointF(-1, -1)); });
        connect(m_canvas, &StageCanvas::toolChanged, this, [this](StageCanvas::Tool tool) {
            if (auto *btn = m_toolGroup->button(int(tool)))
                btn->setChecked(true);
        });
        layout->addWidget(box);
    }

    // ---------- 界面模板 ----------
    {
        auto *box = new QGroupBox(QStringLiteral("界面模板"), body);
        auto *grid = new QGridLayout(box);
        grid->setContentsMargins(6, 8, 6, 6);
        grid->setSpacing(3);
        struct Tpl {
            QString text;
            QString tip;
            QString kind;
        };
        const QList<Tpl> tpls = {
            {QStringLiteral("对话框"), QStringLiteral("插入对话框（可拖到画布指定位置）"), "dialogue"},
            {QStringLiteral("名字牌"), QStringLiteral("插入角色名字牌（可拖动）"), "name"},
            {QStringLiteral("按钮"), QStringLiteral("插入按钮，可拖动（形状 + 文字）"), "button"},
            {QStringLiteral("边框"), QStringLiteral("插入空心边框（可拖动）"), "frame"}};
        int ti = 0;
        for (const Tpl &tpl : tpls) {
            auto *btn = new DragToolButton(tpl.kind, box);
            btn->setText(tpl.text);
            btn->setToolTip(tpl.tip);
            btn->setFixedHeight(28);
            const int kind = ti;
            connect(btn, &QToolButton::clicked, this, [this, kind] {
                switch (kind) {
                case 0:
                    m_canvas->addDialogueElement(QPointF(-1, -1));
                    break;
                case 1:
                    m_canvas->addNameElement(QPointF(-1, -1));
                    break;
                case 2:
                    m_canvas->addButtonElement(QPointF(-1, -1));
                    break;
                default:
                    m_canvas->addFrameElement(QPointF(-1, -1));
                    break;
                }
            });
            grid->addWidget(btn, ti / 2, ti % 2);
            ++ti;
        }
        layout->addWidget(box);
    }

    // ---------- 画笔设置 ----------
    {
        auto *box = new QGroupBox(QStringLiteral("画笔设置"), body);
        auto *form = new QFormLayout(box);
        form->setContentsMargins(8, 8, 8, 6);
        form->setSpacing(5);

        auto *colorBtn = new QPushButton(box);
        colorBtn->setText(QStringLiteral("颜色"));
        colorBtn->setStyleSheet(QStringLiteral("background:%1;color:#101010;")
                                    .arg(m_canvas->brushColor().name()));
        form->addRow(QStringLiteral("颜色"), colorBtn);
        connect(colorBtn, &QPushButton::clicked, this, [this, colorBtn] {
            const QColor picked = QColorDialog::getColor(m_canvas->brushColor(), this,
                                                         QStringLiteral("画笔颜色"),
                                                         QColorDialog::ShowAlphaChannel);
            if (!picked.isValid())
                return;
            m_canvas->setBrushColor(picked);
            colorBtn->setText(picked.name());
            colorBtn->setStyleSheet(QStringLiteral("background:%1;color:%2;")
                                        .arg(picked.name(QColor::HexArgb),
                                             picked.lightness() > 128 ? QStringLiteral("#101010")
                                                                      : QStringLiteral("#f0f0f0")));
        });

        auto *width = new QSpinBox(box);
        width->setRange(1, 200);
        width->setValue(m_canvas->brushWidth());
        form->addRow(QStringLiteral("粗细"), width);
        connect(width, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [this](int v) { m_canvas->setBrushWidth(v); });

        auto *style = new QComboBox(box);
        style->addItem(QStringLiteral("钢笔"), "pen");
        style->addItem(QStringLiteral("马克笔"), "marker");
        style->addItem(QStringLiteral("荧光笔"), "highlighter");
        for (int i = 0; i < style->count(); ++i) {
            if (style->itemData(i).toString() == m_canvas->brushStyle()) {
                style->setCurrentIndex(i);
                break;
            }
        }
        form->addRow(QStringLiteral("样式"), style);
        connect(style, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this, style](int) { m_canvas->setBrushStyle(style->currentData().toString()); });
        layout->addWidget(box);
    }

    // ---------- 插入素材 ----------
    {
        auto *box = new QGroupBox(QStringLiteral("插入素材"), body);
        auto *grid = new QGridLayout(box);
        grid->setContentsMargins(6, 8, 6, 6);
        grid->setSpacing(3);
        struct Ins {
            QString icon;
            QString text;
            QString type;
        };
        const QList<Ins> list = {
            {QStringLiteral("image"), QStringLiteral("图片"), "image"},
            {QStringLiteral("video"), QStringLiteral("视频"), "video"},
            {QStringLiteral("audio"), QStringLiteral("音频"), "audio"},
            {QStringLiteral("font"), QStringLiteral("字体"), "font"}};
        int i = 0;
        for (const Ins &ins : list) {
            auto *btn = new QToolButton(box);
            btn->setIcon(galIcon(ins.icon));
            btn->setIconSize(QSize(20, 20));
            btn->setText(ins.text);
            btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            btn->setToolTip(QStringLiteral("导入%1素材").arg(ins.text));
            const QString type = ins.type;
            connect(btn, &QToolButton::clicked, this, [this, type] { emit requestInsert(type); });
            grid->addWidget(btn, i / 2, i % 2);
            ++i;
        }
        layout->addWidget(box);
    }

    // ---------- 音频 / 语音 ----------
    {
        auto *box = new QGroupBox(QStringLiteral("音频 / 语音"), body);
        auto *v = new QVBoxLayout(box);
        v->setContentsMargins(8, 8, 8, 6);
        v->setSpacing(4);
        m_audioCombo = new QComboBox(box);
        m_audioCombo->setToolTip(QStringLiteral("选择已导入的音频素材，再绑定到场景或台词"));
        v->addWidget(m_audioCombo);

        auto *row1 = new QHBoxLayout;
        auto *bgmBtn = new QPushButton(QStringLiteral("设为场景BGM"), box);
        auto *voiceBtn = new QPushButton(QStringLiteral("台词语音"), box);
        row1->addWidget(bgmBtn);
        row1->addWidget(voiceBtn);
        v->addLayout(row1);

        auto *row2 = new QHBoxLayout;
        auto *sfxBtn = new QPushButton(QStringLiteral("台词音效"), box);
        auto *ttsBtn = new QPushButton(QStringLiteral("合成语音…"), box);
        row2->addWidget(sfxBtn);
        row2->addWidget(ttsBtn);
        v->addLayout(row2);

        auto *hint = new QLabel(QStringLiteral("先导入音频，选好素材，再点按钮绑定；绑定对象由底部剧情表当前选中的台词决定。"), box);
        hint->setWordWrap(true);
        hint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
        v->addWidget(hint);

        connect(bgmBtn, &QPushButton::clicked, this, &ToolsPanel::bindBgm);
        connect(voiceBtn, &QPushButton::clicked, this, [this] { bindLine(false); });
        connect(sfxBtn, &QPushButton::clicked, this, [this] { bindLine(true); });
        connect(ttsBtn, &QPushButton::clicked, this, [this] { emit requestTts(); });
        layout->addWidget(box);
    }

    // ---------- 动画 ----------
    {
        auto *box = new QGroupBox(QStringLiteral("动画库（拖到画布元素上）"), body);
        auto *v = new QVBoxLayout(box);
        v->setContentsMargins(6, 8, 6, 6);
        v->setSpacing(4);
        auto *hint = new QLabel(
            QStringLiteral("按住动画拖到某个元素上即可添加；双击可加到当前选中元素"), box);
        hint->setWordWrap(true);
        hint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
        v->addWidget(hint);

        auto *list = new AnimList(box);
        list->setMinimumHeight(150);
        const QList<QPair<QString, QString>> presets = {
            {QStringLiteral("淡入"), "fadeIn"},   {QStringLiteral("上升"), "rise"},
            {QStringLiteral("下落"), "drop"},     {QStringLiteral("左滑入"), "slideLeft"},
            {QStringLiteral("右滑入"), "slideRight"}, {QStringLiteral("放大"), "zoomIn"},
            {QStringLiteral("弹出"), "pop"}};
        for (const auto &preset : presets) {
            auto *item = new QListWidgetItem(preset.first, list);
            item->setData(Qt::UserRole, preset.second);
            item->setToolTip(QStringLiteral("拖到画布中的元素上即可应用"));
        }
        v->addWidget(list);

        auto applyToSelection = [this](const QString &key) {
            if (m_canvas->selection().isEmpty()) {
                QMessageBox::information(this, QStringLiteral("动画"),
                                         QStringLiteral("请先在画布上选中元素。"));
                return;
            }
            m_canvas->applyAnimationPreset(key);
            emit sceneEdited();
        };
        connect(list, &QListWidget::itemDoubleClicked, this,
                [applyToSelection](QListWidgetItem *item) {
                    if (item)
                        applyToSelection(item->data(Qt::UserRole).toString());
                });

        auto *timelineBtn = new QPushButton(QStringLiteral("打开关键帧时间轴"), box);
        connect(timelineBtn, &QPushButton::clicked, this, [this] { emit requestTimeline(); });
        v->addWidget(timelineBtn);
        layout->addWidget(box);
    }

    // ---------- 保存 / 库 ----------
    {
        auto *box = new QGroupBox(QStringLiteral("保存与库"), body);
        auto *v = new QVBoxLayout(box);
        v->setContentsMargins(8, 8, 8, 6);
        v->setSpacing(4);
        auto *saveProjectBtn = new QPushButton(galIcon(QStringLiteral("save")),
                                               QStringLiteral("保存工程"), box);
        auto *saveCompBtn = new QPushButton(galIcon(QStringLiteral("component")),
                                            QStringLiteral("保存所选到组件库"), box);
        auto *openCompBtn = new QPushButton(galIcon(QStringLiteral("component")),
                                            QStringLiteral("打开组件库"), box);
        auto *pngBtn = new QPushButton(galIcon(QStringLiteral("export")),
                                       QStringLiteral("导出当前场景 PNG"), box);
        v->addWidget(saveProjectBtn);
        v->addWidget(saveCompBtn);
        v->addWidget(openCompBtn);
        v->addWidget(pngBtn);
        auto *hint = new QLabel(QStringLiteral("画好的内容：① Ctrl+S 保存整个工程；② 选中后存入组件库，下次从组件库插入复用。"), box);
        hint->setWordWrap(true);
        hint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
        v->addWidget(hint);

        connect(saveProjectBtn, &QPushButton::clicked, this, [this] { emit requestSaveProject(); });
        connect(saveCompBtn, &QPushButton::clicked, this, &ToolsPanel::saveComponent);
        connect(openCompBtn, &QPushButton::clicked, this,
                [this] { emit requestComponentLibrary(); });
        connect(pngBtn, &QPushButton::clicked, this, &ToolsPanel::exportScenePng);
        layout->addWidget(box);
    }

    layout->addStretch(1);
    scroll->setWidget(body);

    refreshAudio();
}

void ToolsPanel::setScene(const QString &sceneId)
{
    m_sceneId = sceneId;
}

void ToolsPanel::refreshAudio()
{
    if (!m_audioCombo)
        return;
    const QString keep = m_audioCombo->currentData().toString();
    m_audioCombo->clear();
    m_audioCombo->addItem(QStringLiteral("（选择音频素材）"), QString());
    for (const GalAsset &a : m_store->project.assets) {
        if (assetIsAudio(a))
            m_audioCombo->addItem(a.name, a.id);
    }
    for (int i = 0; i < m_audioCombo->count(); ++i) {
        if (m_audioCombo->itemData(i).toString() == keep) {
            m_audioCombo->setCurrentIndex(i);
            break;
        }
    }
}

void ToolsPanel::bindBgm()
{
    const QString id = m_audioCombo->currentData().toString();
    if (id.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("音频"), QStringLiteral("请先选择音频素材。"));
        return;
    }
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc)
        return;
    m_store->pushUndo();
    sc->bgm = id;
    m_store->markModified();
    emit sceneEdited();
    QMessageBox::information(this, QStringLiteral("音频"),
                             QStringLiteral("已设为当前场景的背景音乐。"));
}

void ToolsPanel::bindLine(bool sfx)
{
    const QString id = m_audioCombo->currentData().toString();
    if (id.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("音频"), QStringLiteral("请先选择音频素材。"));
        return;
    }
    GalScene *sc = m_store->project.scene(m_sceneId);
    const int row = m_story ? m_story->currentLine() : -1;
    if (!sc || row < 0 || row >= sc->lines.size()) {
        QMessageBox::information(this, QStringLiteral("音频"),
                                 QStringLiteral("请先在底部「剧情」表中点选一句台词。"));
        return;
    }
    m_store->pushUndo();
    if (sfx)
        sc->lines[row].sfx = id;
    else
        sc->lines[row].voice = id;
    m_store->markModified();
    emit sceneEdited();
    QMessageBox::information(this, QStringLiteral("音频"),
                             QStringLiteral("已绑定到第 %1 句台词的%2。")
                                 .arg(row + 1)
                                 .arg(sfx ? QStringLiteral("音效") : QStringLiteral("语音")));
}

void ToolsPanel::saveComponent()
{
    if (m_canvas->selection().isEmpty()) {
        QMessageBox::information(this, QStringLiteral("组件库"),
                                 QStringLiteral("请先在画布上选中要保存的元素（可框选多个）。"));
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("保存到组件库"),
                                               QStringLiteral("组件名称："), QLineEdit::Normal,
                                               QStringLiteral("我的组件"), &ok);
    if (!ok || name.trimmed().isEmpty())
        return;
    m_canvas->saveSelectionAsComponent(name.trimmed());
    emit componentsChanged();
    QMessageBox::information(this, QStringLiteral("组件库"),
                             QStringLiteral("已保存到组件库，可在「组件库」面板中插入复用。"));
}

void ToolsPanel::exportScenePng()
{
    const QImage img = m_canvas->renderSceneImage();
    if (img.isNull()) {
        QMessageBox::information(this, QStringLiteral("导出 PNG"), QStringLiteral("当前场景为空。"));
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出场景 PNG"),
                                                      QStringLiteral("scene.png"),
                                                      QStringLiteral("PNG 图片 (*.png)"));
    if (path.isEmpty())
        return;
    if (!img.save(path, "PNG"))
        QMessageBox::warning(this, QStringLiteral("导出失败"), QStringLiteral("无法写入文件。"));
    else
        QMessageBox::information(this, QStringLiteral("导出完成"), path);
}
