#include "PropertiesPanel.h"

#include "Dialogs.h"
#include "ProjectStore.h"
#include "Theme.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

namespace {

QColor propColor(const QString &s, const QColor &def = QColor("#ffffff"))
{
    if (s.isEmpty() || s == QLatin1String("transparent"))
        return QColor(0, 0, 0, 0);
    if (s.startsWith(QLatin1Char('#')) && s.size() == 9)
        return QColor(s.mid(1, 2).toInt(nullptr, 16), s.mid(3, 2).toInt(nullptr, 16),
                      s.mid(5, 2).toInt(nullptr, 16), s.mid(7, 2).toInt(nullptr, 16));
    const QColor c(s);
    return c.isValid() ? c : def;
}

QString colorCss(const QColor &c)
{
    if (c.alpha() == 255)
        return c.name(QColor::HexRgb);
    return QStringLiteral("#%1%2%3%4")
        .arg(c.red(), 2, 16, QLatin1Char('0'))
        .arg(c.green(), 2, 16, QLatin1Char('0'))
        .arg(c.blue(), 2, 16, QLatin1Char('0'))
        .arg(c.alpha(), 2, 16, QLatin1Char('0'));
}

void styleColorButton(QPushButton *btn, const QColor &c)
{
    const QColor bg = c.alpha() == 0 ? QColor(0x26, 0x26, 0x26) : c;
    btn->setStyleSheet(QStringLiteral("background-color:%1; color:%2; border:1px solid #1a1a1a;")
                           .arg(bg.name(QColor::HexArgb),
                                c.lightness() > 128 ? QStringLiteral("#101010")
                                                    : QStringLiteral("#f0f0f0")));
    btn->setText(c.alpha() == 0 ? QStringLiteral("透明") : colorCss(c));
}

QPushButton *colorRow(QWidget *parent, QFormLayout *form, const QString &label,
                      const QString &value, const std::function<void(const QString &)> &setter)
{
    auto *btn = new QPushButton(parent);
    styleColorButton(btn, propColor(value));
    form->addRow(label, btn);
    QObject::connect(btn, &QPushButton::clicked, parent, [btn, value, setter, parent] {
        Q_UNUSED(value);
        const QColor cur = propColor(btn->text());
        const QColor picked = QColorDialog::getColor(cur, parent, QStringLiteral("选择颜色"),
                                                     QColorDialog::ShowAlphaChannel);
        if (!picked.isValid())
            return;
        styleColorButton(btn, picked);
        setter(colorCss(picked));
    });
    return btn;
}

void fillTransitionCombo(QComboBox *combo, const GalProject &project, const QString &current)
{
    combo->clear();
    combo->addItem(QStringLiteral("无"), QStringLiteral("builtin:none"));
    for (const GalTransition &t : builtinTransitions()) {
        if (t.type == "none")
            continue;
        combo->addItem(QStringLiteral("内置 · %1").arg(t.name), t.id);
    }
    if (!project.transitions.isEmpty())
        combo->addItem(QStringLiteral("—— 自定义 ——"), QString());
    for (const GalTransition &t : project.transitions)
        combo->addItem(t.name, t.id);
    int select = 0;
    for (int i = 0; i < combo->count(); ++i) {
        if (combo->itemData(i).toString() == current) {
            select = i;
            break;
        }
    }
    combo->setCurrentIndex(select);
}

} // namespace

PropertiesPanel::PropertiesPanel(ProjectStore *store, QWidget *parent)
    : QWidget(parent), m_store(store)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scroll);

    m_body = new QWidget(scroll);
    m_bodyLayout = new QVBoxLayout(m_body);
    m_bodyLayout->setContentsMargins(6, 6, 6, 6);
    m_bodyLayout->setSpacing(6);
    m_bodyLayout->addStretch(1);
    scroll->setWidget(m_body);

    refresh();
}

void PropertiesPanel::setScene(const QString &sceneId)
{
    m_sceneId = sceneId;
    refresh();
}

void PropertiesPanel::setSelection(const QVector<QString> &ids)
{
    m_selection = ids;
    refresh();
}

void PropertiesPanel::clearBody()
{
    auto *scroll = findChild<QScrollArea *>();
    m_body = new QWidget(scroll);
    m_bodyLayout = new QVBoxLayout(m_body);
    m_bodyLayout->setContentsMargins(6, 6, 6, 6);
    m_bodyLayout->setSpacing(6);
    m_bodyLayout->addStretch(1);
    scroll->setWidget(m_body);
    m_currentForm = nullptr;
}

void PropertiesPanel::addGroup(const QString &title)
{
    auto *box = new QGroupBox(title, m_body);
    auto *form = new QFormLayout(box);
    form->setContentsMargins(8, 8, 8, 8);
    form->setSpacing(5);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_bodyLayout->addWidget(box);
    m_currentForm = form;
}

void PropertiesPanel::refresh()
{
    m_updating = true;
    clearBody();
    if (!m_store) {
        m_updating = false;
        return;
    }
    if (m_selection.size() == 1) {
        GalElement *e = m_store->project.element(m_sceneId, m_selection.first());
        if (e)
            buildElementUi(*e);
        else
            buildProjectUi();
    } else if (m_selection.size() > 1) {
        buildMultiUi();
    } else {
        buildProjectUi();
    }
    m_updating = false;
}

void PropertiesPanel::buildProjectUi()
{
    const auto mark = [this] {
        if (m_updating)
            return;
        m_store->markModified();
        emit changed();
    };
    const auto snapshot = [this] {
        if (!m_updating)
            m_store->pushUndo();
    };

    addGroup(QStringLiteral("工程"));
    {
        QFormLayout *f = m_currentForm;
        auto *name = new QLineEdit(m_store->project.name, m_body);
        f->addRow(QStringLiteral("名称"), name);
        QObject::connect(name, &QLineEdit::editingFinished, this, [this, name, mark, snapshot] {
            snapshot();
            m_store->project.name = name->text();
            mark();
            emit sceneStructureChanged();
        });
        auto *author = new QLineEdit(m_store->project.author, m_body);
        f->addRow(QStringLiteral("作者"), author);
        QObject::connect(author, &QLineEdit::editingFinished, this, [this, author, mark, snapshot] {
            snapshot();
            m_store->project.author = author->text();
            mark();
        });
        auto *w = new QSpinBox(m_body);
        w->setRange(320, 7680);
        w->setValue(m_store->project.stageW);
        f->addRow(QStringLiteral("舞台宽"), w);
        auto *h = new QSpinBox(m_body);
        h->setRange(240, 4320);
        h->setValue(m_store->project.stageH);
        f->addRow(QStringLiteral("舞台高"), h);
        auto applySize = [this, w, h, mark, snapshot] {
            snapshot();
            m_store->project.stageW = w->value();
            m_store->project.stageH = h->value();
            mark();
            emit sceneStructureChanged();
        };
        QObject::connect(w, QOverload<int>::of(&QSpinBox::valueChanged), this,
                         [applySize](int) { applySize(); });
        QObject::connect(h, QOverload<int>::of(&QSpinBox::valueChanged), this,
                         [applySize](int) { applySize(); });

        auto *cover = new QPushButton(m_body);
        const GalAsset *ca = m_store->project.asset(m_store->project.coverAssetId);
        cover->setText(ca ? ca->name : QStringLiteral("（无）"));
        f->addRow(QStringLiteral("封面"), cover);
        QObject::connect(cover, &QPushButton::clicked, this, [this, cover, mark, snapshot] {
            const QString id = GalDialogs::pickAsset(this, m_store, "image",
                                                     m_store->project.coverAssetId,
                                                     QStringLiteral("选择封面"));
            snapshot();
            m_store->project.coverAssetId = id;
            const GalAsset *a = m_store->project.asset(id);
            cover->setText(a ? a->name : QStringLiteral("（无）"));
            mark();
        });
    }

    addGroup(QStringLiteral("场景结构"));
    {
        QFormLayout *f = m_currentForm;
        auto addSceneRow = [this, f](const QString &label, const QString &currentValue,
                                     const std::function<void(const QString &)> &setter) {
            auto *combo = new QComboBox(m_body);
            for (const GalScene &s : m_store->project.scenes)
                combo->addItem(s.name, s.id);
            for (int i = 0; i < combo->count(); ++i) {
                if (combo->itemData(i).toString() == currentValue) {
                    combo->setCurrentIndex(i);
                    break;
                }
            }
            f->addRow(label, combo);
            QObject::connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                             [this, combo, setter](int) {
                                 if (m_updating)
                                     return;
                                 m_store->pushUndo();
                                 setter(combo->currentData().toString());
                                 m_store->markModified();
                                 emit changed();
                                 emit sceneStructureChanged();
                             });
        };
        addSceneRow(QStringLiteral("标题画面"), m_store->project.titleSceneId,
                    [this](const QString &v) { m_store->project.titleSceneId = v; });
        addSceneRow(QStringLiteral("开始场景"), m_store->project.startSceneId,
                    [this](const QString &v) { m_store->project.startSceneId = v; });
        addSceneRow(QStringLiteral("结尾画面"), m_store->project.endingSceneId,
                    [this](const QString &v) { m_store->project.endingSceneId = v; });
    }

    addGroup(QStringLiteral("运行设置"));
    {
        QFormLayout *f = m_currentForm;
        auto addSpeed = [this, f](const QString &label, double &value, double lo, double hi,
                                  double step, const std::function<void(double)> &extra = {}) {
            auto *spin = new QDoubleSpinBox(m_body);
            spin->setRange(lo, hi);
            spin->setSingleStep(step);
            spin->setValue(value);
            f->addRow(label, spin);
            QObject::connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                             [this, spin, &value, extra](double v) {
                                 if (m_updating)
                                     return;
                                 m_store->pushUndo();
                                 value = v;
                                 m_store->markModified();
                                 if (extra)
                                     extra(v);
                                 emit changed();
                             });
        };
        addSpeed(QStringLiteral("文字速度(字/秒)"), m_store->project.settings.textSpeed, 1, 200, 1);
        addSpeed(QStringLiteral("语音音量"), m_store->project.settings.voice, 0, 1, 0.05);
        addSpeed(QStringLiteral("BGM 音量"), m_store->project.settings.bgmVolume, 0, 1, 0.05);
        addSpeed(QStringLiteral("音效音量"), m_store->project.settings.seVolume, 0, 1, 0.05);
        addSpeed(QStringLiteral("闪避后音量"), m_store->project.settings.duckLevel, 0, 1, 0.05);

        auto *duck = new QCheckBox(QStringLiteral("说话时自动压低 BGM"), m_body);
        duck->setChecked(m_store->project.settings.autoDuck);
        f->addRow(QStringLiteral("自动闪避"), duck);
        QObject::connect(duck, &QCheckBox::toggled, this, [this](bool on) {
            if (m_updating)
                return;
            m_store->pushUndo();
            m_store->project.settings.autoDuck = on;
            m_store->markModified();
            emit changed();
        });

        auto *duckFade = new QSpinBox(m_body);
        duckFade->setRange(0, 5000);
        duckFade->setSuffix(QStringLiteral(" ms"));
        duckFade->setValue(m_store->project.settings.duckFade);
        f->addRow(QStringLiteral("闪避渐变"), duckFade);
        QObject::connect(duckFade, QOverload<int>::of(&QSpinBox::valueChanged), this,
                         [this](int v) {
                             if (m_updating)
                                 return;
                             m_store->pushUndo();
                             m_store->project.settings.duckFade = v;
                             m_store->markModified();
                             emit changed();
                         });

        auto *hud = new QCheckBox(QStringLiteral("显示 HUD"), m_body);
        hud->setChecked(m_store->project.settings.showHud);
        f->addRow(QStringLiteral("HUD"), hud);
        QObject::connect(hud, &QCheckBox::toggled, this, [this](bool on) {
            if (m_updating)
                return;
            m_store->pushUndo();
            m_store->project.settings.showHud = on;
            m_store->markModified();
            emit changed();
        });

        auto *vignette = new QCheckBox(QStringLiteral("画面暗角"), m_body);
        vignette->setChecked(m_store->project.settings.vignette);
        f->addRow(QStringLiteral("暗角"), vignette);
        QObject::connect(vignette, &QCheckBox::toggled, this, [this](bool on) {
            if (m_updating)
                return;
            m_store->pushUndo();
            m_store->project.settings.vignette = on;
            m_store->markModified();
            emit changed();
        });

        colorRow(m_body, f, QStringLiteral("主色调"), m_store->project.settings.accent,
                 [this](const QString &css) {
                     m_store->pushUndo();
                     m_store->project.settings.accent = css;
                     m_store->markModified();
                     emit changed();
                 });
    }

    addGroup(QStringLiteral("默认转场"));
    {
        QFormLayout *f = m_currentForm;
        auto addTransitionRow = [this, f](const QString &label, const QString &current,
                                          const std::function<void(const QString &)> &setter) {
            auto *combo = new QComboBox(m_body);
            fillTransitionCombo(combo, m_store->project, current);
            f->addRow(label, combo);
            QObject::connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                             [this, combo, setter](int) {
                                 if (m_updating)
                                     return;
                                 const QString value = combo->currentData().toString();
                                 if (value.isEmpty())
                                     return;
                                 m_store->pushUndo();
                                 setter(value);
                                 m_store->markModified();
                                 emit changed();
                             });
        };
        addTransitionRow(QStringLiteral("场景切换"), m_store->project.defaultSceneTransition,
                         [this](const QString &v) { m_store->project.defaultSceneTransition = v; });
        addTransitionRow(QStringLiteral("章节切换"), m_store->project.defaultChapterTransition,
                         [this](const QString &v) { m_store->project.defaultChapterTransition = v; });
        addTransitionRow(QStringLiteral("下一句"), m_store->project.defaultLineTransition,
                         [this](const QString &v) { m_store->project.defaultLineTransition = v; });
        auto *hint = new QLabel(QStringLiteral("在右侧「转场库」中新建自定义转场；场景可在场景设置里单独指定进入转场。"), m_body);
        hint->setWordWrap(true);
        hint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
        f->addRow(hint);
    }
}

void PropertiesPanel::buildMultiUi()
{
    addGroup(QStringLiteral("多选"));
    auto *label = new QLabel(QStringLiteral("已选择 %1 个元素").arg(m_selection.size()), m_body);
    m_currentForm->addRow(label);

    auto *grid = new QWidget(m_body);
    auto *gl = new QHBoxLayout(grid);
    gl->setContentsMargins(0, 0, 0, 0);
    gl->setSpacing(3);
    const QList<QPair<QString, QString>> aligns = {
        {QStringLiteral("左对齐"), QStringLiteral("left")},
        {QStringLiteral("水平居中"), QStringLiteral("hcenter")},
        {QStringLiteral("右对齐"), QStringLiteral("right")},
        {QStringLiteral("顶对齐"), QStringLiteral("top")},
        {QStringLiteral("垂直居中"), QStringLiteral("vcenter")},
        {QStringLiteral("底对齐"), QStringLiteral("bottom")}};
    for (const auto &a : aligns) {
        auto *btn = new QToolButton(grid);
        btn->setText(a.first);
        const QString mode = a.second;
        QObject::connect(btn, &QToolButton::clicked, this,
                         [this, mode] { emit requestAlign(mode); });
        gl->addWidget(btn);
    }
    m_currentForm->addRow(grid);

    auto *stageRow = new QWidget(m_body);
    auto *sl = new QHBoxLayout(stageRow);
    sl->setContentsMargins(0, 0, 0, 0);
    auto *hBtn = new QToolButton(stageRow);
    hBtn->setText(QStringLiteral("舞台水平居中"));
    auto *vBtn = new QToolButton(stageRow);
    vBtn->setText(QStringLiteral("舞台垂直居中"));
    sl->addWidget(hBtn);
    sl->addWidget(vBtn);
    m_currentForm->addRow(stageRow);
    QObject::connect(hBtn, &QToolButton::clicked, this,
                     [this] { emit requestAlign(QStringLiteral("stage-hcenter")); });
    QObject::connect(vBtn, &QToolButton::clicked, this,
                     [this] { emit requestAlign(QStringLiteral("stage-vcenter")); });

    auto *hint = new QLabel(QStringLiteral("提示：使用工具栏的对齐按钮可直接对齐所选元素。"), m_body);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
    m_currentForm->addRow(hint);
}

void PropertiesPanel::buildElementUi(GalElement &e)
{
    const QString sceneId = m_sceneId;
    const QString elementId = e.id;

    // 每次修改都重新取元素指针，避免撤销后悬空
    auto withElement = [this, sceneId, elementId](const std::function<void(GalElement &)> &fn) {
        if (m_updating)
            return;
        GalElement *el = m_store->project.element(sceneId, elementId);
        if (!el)
            return;
        m_store->pushUndo();
        fn(*el);
        m_store->markModified();
        emit changed();
    };

    addGroup(QStringLiteral("基础"));
    {
        QFormLayout *f = m_currentForm;
        auto *name = new QLineEdit(e.name, m_body);
        f->addRow(QStringLiteral("名称"), name);
        QObject::connect(name, &QLineEdit::editingFinished, this, [name, withElement] {
            const QString v = name->text();
            withElement([v](GalElement &el) { el.name = v; });
        });
        const QString typeName = e.type == "image" ? QStringLiteral("图片")
                               : e.type == "text" ? QStringLiteral("文本")
                               : e.type == "video" ? QStringLiteral("视频")
                               : e.type == "dialogue" ? QStringLiteral("台词框")
                               : e.type == "draw" ? QStringLiteral("画笔")
                                                  : QStringLiteral("形状");
        f->addRow(QStringLiteral("类型"), new QLabel(typeName, m_body));

        auto addDSpin = [this, f, withElement](const QString &label, double value, double lo,
                                               double hi, double step,
                                               std::function<void(GalElement &, double)> setter) {
            auto *spin = new QDoubleSpinBox(m_body);
            spin->setRange(lo, hi);
            spin->setSingleStep(step);
            spin->setDecimals(step < 1 ? 2 : 1);
            spin->setValue(value);
            f->addRow(label, spin);
            QObject::connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), spin,
                             [spin, setter, withElement](double v) {
                                 withElement([v, setter](GalElement &el) { setter(el, v); });
                             });
        };
        addDSpin(QStringLiteral("X"), e.x, -20000, 20000, 1,
                 [](GalElement &el, double v) { el.x = v; });
        addDSpin(QStringLiteral("Y"), e.y, -20000, 20000, 1,
                 [](GalElement &el, double v) { el.y = v; });
        addDSpin(QStringLiteral("宽"), e.w, 1, 20000, 1,
                 [](GalElement &el, double v) { el.w = v; });
        addDSpin(QStringLiteral("高"), e.h, 1, 20000, 1,
                 [](GalElement &el, double v) { el.h = v; });
        addDSpin(QStringLiteral("旋转"), e.rotation, -3600, 3600, 1,
                 [](GalElement &el, double v) { el.rotation = v; });
        addDSpin(QStringLiteral("透明度"), e.opacity, 0, 1, 0.05,
                 [](GalElement &el, double v) { el.opacity = v; });

        auto *vis = new QCheckBox(QStringLiteral("可见"), m_body);
        vis->setChecked(e.visible);
        f->addRow(QStringLiteral("可见"), vis);
        QObject::connect(vis, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.visible = on; });
        });
        auto *lock = new QCheckBox(QStringLiteral("锁定"), m_body);
        lock->setChecked(e.locked);
        f->addRow(QStringLiteral("锁定"), lock);
        QObject::connect(lock, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.locked = on; });
        });
        auto *hidden = new QCheckBox(QStringLiteral("初始隐藏（由台词显示）"), m_body);
        hidden->setChecked(e.startHidden);
        f->addRow(QStringLiteral("初始隐藏"), hidden);
        QObject::connect(hidden, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.startHidden = on; });
        });
    }

    // 文本
    if (e.type == "text" || e.type == "dialogue") {
        addGroup(QStringLiteral("文本"));
        QFormLayout *f = m_currentForm;
        auto *editBtn = new QPushButton(QStringLiteral("编辑文字…"), m_body);
        f->addRow(QStringLiteral("内容"), editBtn);
        QObject::connect(editBtn, &QPushButton::clicked, this, [this, sceneId, elementId] {
            GalElement *el = m_store->project.element(sceneId, elementId);
            if (!el)
                return;
            QString text = el->text;
            if (!GalDialogs::editText(this, text, QStringLiteral("编辑文字")))
                return;
            m_store->pushUndo();
            el->text = text;
            m_store->markModified();
            emit changed();
            refresh();
        });

        auto *fontCombo = new QComboBox(m_body);
        fontCombo->addItem(QStringLiteral("黑体（默认）"), "sans");
        fontCombo->addItem(QStringLiteral("宋体"), "serif");
        fontCombo->addItem(QStringLiteral("等宽"), "mono");
        for (const GalAsset &a : m_store->project.assets) {
            if (a.type == "font")
                fontCombo->addItem(a.name, a.id);
        }
        for (int i = 0; i < fontCombo->count(); ++i) {
            if (fontCombo->itemData(i).toString() == e.font) {
                fontCombo->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("字体"), fontCombo);
        QObject::connect(fontCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [fontCombo, withElement](int) {
                             const QString v = fontCombo->currentData().toString();
                             withElement([v](GalElement &el) { el.font = v; });
                         });

        auto *size = new QDoubleSpinBox(m_body);
        size->setRange(4, 800);
        size->setValue(e.fontSize);
        f->addRow(QStringLiteral("字号"), size);
        QObject::connect(size, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.fontSize = v; });
                         });

        auto *weight = new QComboBox(m_body);
        const QList<int> weights = {200, 300, 400, 500, 600, 700, 800, 900};
        for (int w : weights)
            weight->addItem(QString::number(w), w);
        weight->setCurrentIndex(qMax(0, weights.indexOf(e.weight)));
        f->addRow(QStringLiteral("字重"), weight);
        QObject::connect(weight, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [weight, withElement](int) {
                             const int v = weight->currentData().toInt();
                             withElement([v](GalElement &el) { el.weight = v; });
                         });

        auto *italic = new QCheckBox(QStringLiteral("斜体"), m_body);
        italic->setChecked(e.italic);
        f->addRow(QStringLiteral("斜体"), italic);
        QObject::connect(italic, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.italic = on; });
        });

        colorRow(m_body, f, QStringLiteral("文字颜色"), e.color, [withElement](const QString &css) {
            withElement([css](GalElement &el) { el.color = css; });
        });

        auto *align = new QComboBox(m_body);
        align->addItem(QStringLiteral("左对齐"), "left");
        align->addItem(QStringLiteral("居中"), "center");
        align->addItem(QStringLiteral("右对齐"), "right");
        for (int i = 0; i < align->count(); ++i) {
            if (align->itemData(i).toString() == e.align) {
                align->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("对齐"), align);
        QObject::connect(align, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [align, withElement](int) {
                             const QString v = align->currentData().toString();
                             withElement([v](GalElement &el) { el.align = v; });
                         });

        auto *lineHeight = new QDoubleSpinBox(m_body);
        lineHeight->setRange(0.6, 5);
        lineHeight->setSingleStep(0.1);
        lineHeight->setValue(e.lineHeight);
        f->addRow(QStringLiteral("行高"), lineHeight);
        QObject::connect(lineHeight, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.lineHeight = v; });
                         });

        auto *spacing = new QDoubleSpinBox(m_body);
        spacing->setRange(-20, 60);
        spacing->setValue(e.letterSpacing);
        f->addRow(QStringLiteral("字距"), spacing);
        QObject::connect(spacing, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.letterSpacing = v; });
                         });

        auto *textShadow = new QCheckBox(QStringLiteral("文字阴影"), m_body);
        textShadow->setChecked(e.textShadow);
        f->addRow(QStringLiteral("阴影"), textShadow);
        QObject::connect(textShadow, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.textShadow = on; });
        });

        auto *strokeW = new QDoubleSpinBox(m_body);
        strokeW->setRange(0, 30);
        strokeW->setValue(e.textStrokeWidth);
        f->addRow(QStringLiteral("描边宽度"), strokeW);
        QObject::connect(strokeW, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.textStrokeWidth = v; });
                         });
        colorRow(m_body, f, QStringLiteral("描边颜色"), e.textStrokeColor,
                 [withElement](const QString &css) {
                     withElement([css](GalElement &el) { el.textStrokeColor = css; });
                 });
        colorRow(m_body, f, QStringLiteral("背景色"), e.bgColor,
                 [withElement](const QString &css) {
                     withElement([css](GalElement &el) { el.bgColor = css; });
                 });
    }

    // 外观
    if (e.type == "shape" || e.type == "dialogue" || e.type == "text") {
        addGroup(QStringLiteral("外观"));
        QFormLayout *f = m_currentForm;
        auto *fillType = new QComboBox(m_body);
        fillType->addItem(QStringLiteral("纯色"), "solid");
        fillType->addItem(QStringLiteral("渐变"), "gradient");
        fillType->addItem(QStringLiteral("无填充"), "none");
        for (int i = 0; i < fillType->count(); ++i) {
            if (fillType->itemData(i).toString() == e.fillType) {
                fillType->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("填充"), fillType);
        QObject::connect(fillType, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [fillType, withElement](int) {
                             const QString v = fillType->currentData().toString();
                             withElement([v](GalElement &el) { el.fillType = v; });
                         });
        colorRow(m_body, f, QStringLiteral("填充色"), e.fill, [withElement](const QString &css) {
            withElement([css](GalElement &el) { el.fill = css; });
        });
        colorRow(m_body, f, QStringLiteral("渐变起点"), e.gradientFrom,
                 [withElement](const QString &css) {
                     withElement([css](GalElement &el) { el.gradientFrom = css; });
                 });
        colorRow(m_body, f, QStringLiteral("渐变终点"), e.gradientTo,
                 [withElement](const QString &css) {
                     withElement([css](GalElement &el) { el.gradientTo = css; });
                 });
        auto *angle = new QDoubleSpinBox(m_body);
        angle->setRange(0, 360);
        angle->setValue(e.gradientAngle);
        f->addRow(QStringLiteral("渐变角度"), angle);
        QObject::connect(angle, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.gradientAngle = v; });
                         });
        auto *radius = new QDoubleSpinBox(m_body);
        radius->setRange(0, 500);
        radius->setValue(e.radius);
        f->addRow(QStringLiteral("圆角"), radius);
        QObject::connect(radius, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.radius = v; });
                         });
        colorRow(m_body, f, QStringLiteral("描边颜色"), e.stroke,
                 [withElement](const QString &css) {
                     withElement([css](GalElement &el) { el.stroke = css; });
                 });
        auto *strokeW = new QDoubleSpinBox(m_body);
        strokeW->setRange(0, 60);
        strokeW->setValue(e.strokeWidth);
        f->addRow(QStringLiteral("描边宽度"), strokeW);
        QObject::connect(strokeW, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.strokeWidth = v; });
                         });
        auto *shadow = new QCheckBox(QStringLiteral("开启阴影"), m_body);
        shadow->setChecked(e.shadowOn);
        f->addRow(QStringLiteral("阴影"), shadow);
        QObject::connect(shadow, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.shadowOn = on; });
        });
        colorRow(m_body, f, QStringLiteral("阴影颜色"), e.shadowColor,
                 [withElement](const QString &css) {
                     withElement([css](GalElement &el) { el.shadowColor = css; });
                 });
        auto *blur = new QDoubleSpinBox(m_body);
        blur->setRange(0, 120);
        blur->setValue(e.shadowBlur);
        f->addRow(QStringLiteral("阴影模糊"), blur);
        QObject::connect(blur, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.shadowBlur = v; });
                         });
        auto *sx = new QDoubleSpinBox(m_body);
        sx->setRange(-200, 200);
        sx->setValue(e.shadowX);
        f->addRow(QStringLiteral("阴影 X"), sx);
        QObject::connect(sx, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.shadowX = v; });
                         });
        auto *sy = new QDoubleSpinBox(m_body);
        sy->setRange(-200, 200);
        sy->setValue(e.shadowY);
        f->addRow(QStringLiteral("阴影 Y"), sy);
        QObject::connect(sy, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.shadowY = v; });
                         });
        auto *elBlur = new QDoubleSpinBox(m_body);
        elBlur->setRange(0, 60);
        elBlur->setValue(e.blur);
        f->addRow(QStringLiteral("图片模糊"), elBlur);
        QObject::connect(elBlur, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.blur = v; });
                         });
    }

    // 外部外观（皮肤图片）
    if (e.type == "dialogue" || e.type == "name" || e.type == "shape" || e.type == "text") {
        addGroup(QStringLiteral("外部外观（皮肤图片）"));
        QFormLayout *f = m_currentForm;
        auto *pickBtn = new QPushButton(m_body);
        const GalAsset *skinAsset = m_store->project.asset(e.assetId);
        pickBtn->setText(skinAsset ? skinAsset->name : QStringLiteral("选择图片作为外观…"));
        f->addRow(QStringLiteral("皮肤"), pickBtn);
        QObject::connect(pickBtn, &QPushButton::clicked, this,
                         [this, sceneId, elementId, pickBtn] {
                             GalElement *el = m_store->project.element(sceneId, elementId);
                             if (!el)
                                 return;
                             const QString id = GalDialogs::pickAsset(
                                 this, m_store, QStringLiteral("image"), el->assetId,
                                 QStringLiteral("选择对话框/按钮/边框的外观图片"));
                             m_store->pushUndo();
                             el->assetId = id;
                             const GalAsset *a = m_store->project.asset(id);
                             pickBtn->setText(a ? a->name : QStringLiteral("选择图片作为外观…"));
                             m_store->markModified();
                             emit changed();
                         });
        auto *clearBtn = new QPushButton(QStringLiteral("清除皮肤"), m_body);
        f->addRow(QString(), clearBtn);
        QObject::connect(clearBtn, &QPushButton::clicked, this,
                         [this, sceneId, elementId, pickBtn] {
                             GalElement *el = m_store->project.element(sceneId, elementId);
                             if (!el)
                                 return;
                             m_store->pushUndo();
                             el->assetId.clear();
                             pickBtn->setText(QStringLiteral("选择图片作为外观…"));
                             m_store->markModified();
                             emit changed();
                         });
        auto *skinFit = new QComboBox(m_body);
        skinFit->addItem(QStringLiteral("裁切填充 cover"), "cover");
        skinFit->addItem(QStringLiteral("完整显示 contain"), "contain");
        skinFit->addItem(QStringLiteral("拉伸 fill"), "fill");
        for (int i = 0; i < skinFit->count(); ++i) {
            if (skinFit->itemData(i).toString() == e.fit) {
                skinFit->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("外观适配"), skinFit);
        QObject::connect(skinFit, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [skinFit, withElement](int) {
                             const QString v = skinFit->currentData().toString();
                             withElement([v](GalElement &el) { el.fit = v; });
                         });
        auto *skinHint = new QLabel(QStringLiteral("可以先用「图片编辑」做九宫格底图，再在这里指定为对话框/按钮/边框的外观，文字保持不变。"), m_body);
        skinHint->setWordWrap(true);
        skinHint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
        f->addRow(skinHint);
    }

    // 素材
    if (e.type == "image" || e.type == "video") {
        addGroup(QStringLiteral("素材"));
        QFormLayout *f = m_currentForm;
        auto *pickBtn = new QPushButton(m_body);
        const GalAsset *a = m_store->project.asset(e.assetId);
        pickBtn->setText(a ? a->name : QStringLiteral("选择素材…"));
        f->addRow(QStringLiteral("素材"), pickBtn);
        QObject::connect(pickBtn, &QPushButton::clicked, this, [this, sceneId, elementId, pickBtn] {
            GalElement *el = m_store->project.element(sceneId, elementId);
            if (!el)
                return;
            const QString id = GalDialogs::pickAsset(
                this, m_store, el->type == "video" ? "video" : "image", el->assetId,
                QStringLiteral("选择素材"));
            if (id == el->assetId)
                return;
            m_store->pushUndo();
            el->assetId = id;
            const GalAsset *asset = m_store->project.asset(id);
            pickBtn->setText(asset ? asset->name : QStringLiteral("选择素材…"));
            m_store->markModified();
            emit changed();
        });
        auto *fit = new QComboBox(m_body);
        fit->addItem(QStringLiteral("完整显示 contain"), "contain");
        fit->addItem(QStringLiteral("裁切填充 cover"), "cover");
        fit->addItem(QStringLiteral("拉伸 fill"), "fill");
        for (int i = 0; i < fit->count(); ++i) {
            if (fit->itemData(i).toString() == e.fit) {
                fit->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("适配"), fit);
        QObject::connect(fit, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [fit, withElement](int) {
                             const QString v = fit->currentData().toString();
                             withElement([v](GalElement &el) { el.fit = v; });
                         });
        auto *flipX = new QCheckBox(QStringLiteral("水平翻转"), m_body);
        flipX->setChecked(e.flipX);
        f->addRow(QStringLiteral("翻转"), flipX);
        QObject::connect(flipX, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.flipX = on; });
        });
        auto *flipY = new QCheckBox(QStringLiteral("垂直翻转"), m_body);
        flipY->setChecked(e.flipY);
        f->addRow(QString(), flipY);
        QObject::connect(flipY, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.flipY = on; });
        });
        if (e.type == "image") {
            auto *mask = new QComboBox(m_body);
            mask->addItem(QStringLiteral("无"), "none");
            mask->addItem(QStringLiteral("边缘羽化"), "soft");
            for (int i = 0; i < mask->count(); ++i) {
                if (mask->itemData(i).toString() == e.mask) {
                    mask->setCurrentIndex(i);
                    break;
                }
            }
            f->addRow(QStringLiteral("遮罩"), mask);
            QObject::connect(mask, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                             [mask, withElement](int) {
                                 const QString v = mask->currentData().toString();
                                 withElement([v](GalElement &el) { el.mask = v; });
                             });
            auto *editImg = new QPushButton(QStringLiteral("裁剪 / 抠图 / 调色…"), m_body);
            const QString assetId = e.assetId;
            f->addRow(editImg);
            QObject::connect(editImg, &QPushButton::clicked, this, [this, assetId] {
                if (!assetId.isEmpty())
                    emit requestImageEdit(assetId);
            });
        }
    }

    if (e.type == "video") {
        addGroup(QStringLiteral("视频"));
        QFormLayout *f = m_currentForm;
        auto *loop = new QCheckBox(QStringLiteral("循环播放"), m_body);
        loop->setChecked(e.videoLoop);
        f->addRow(QStringLiteral("循环"), loop);
        QObject::connect(loop, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.videoLoop = on; });
        });
        auto *autoPlay = new QCheckBox(QStringLiteral("自动播放"), m_body);
        autoPlay->setChecked(e.autoplay);
        f->addRow(QStringLiteral("自动播放"), autoPlay);
        QObject::connect(autoPlay, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.autoplay = on; });
        });
        auto *muted = new QCheckBox(QStringLiteral("静音"), m_body);
        muted->setChecked(e.muted);
        f->addRow(QStringLiteral("静音"), muted);
        QObject::connect(muted, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.muted = on; });
        });
        auto *rate = new QDoubleSpinBox(m_body);
        rate->setRange(0.1, 4);
        rate->setSingleStep(0.1);
        rate->setValue(e.playbackRate);
        f->addRow(QStringLiteral("倍速"), rate);
        QObject::connect(rate, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                         [withElement](double v) {
                             withElement([v](GalElement &el) { el.playbackRate = v; });
                         });
    }

    // 交互
    addGroup(QStringLiteral("交互"));
    {
        QFormLayout *f = m_currentForm;
        auto *action = new QComboBox(m_body);
        action->addItem(QStringLiteral("无"), "none");
        action->addItem(QStringLiteral("开始游戏"), "start");
        action->addItem(QStringLiteral("继续游戏"), "continue");
        action->addItem(QStringLiteral("跳转场景"), "goto");
        action->addItem(QStringLiteral("打开网址"), "url");
        action->addItem(QStringLiteral("退出游戏"), "quit");
        action->addItem(QStringLiteral("存档"), "save");
        action->addItem(QStringLiteral("读档"), "load");
        action->addItem(QStringLiteral("设置"), "settings");
        for (int i = 0; i < action->count(); ++i) {
            if (action->itemData(i).toString() == e.action.type) {
                action->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("点击动作"), action);
        QObject::connect(action, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [action, withElement](int) {
                             const QString v = action->currentData().toString();
                             withElement([v](GalElement &el) { el.action.type = v; });
                         });
        auto *sceneCombo = new QComboBox(m_body);
        sceneCombo->addItem(QStringLiteral("（无）"), QString());
        for (const GalScene &s : m_store->project.scenes)
            sceneCombo->addItem(s.name, s.id);
        for (int i = 0; i < sceneCombo->count(); ++i) {
            if (sceneCombo->itemData(i).toString() == e.action.sceneId) {
                sceneCombo->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("目标场景"), sceneCombo);
        QObject::connect(sceneCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [sceneCombo, withElement](int) {
                             const QString v = sceneCombo->currentData().toString();
                             withElement([v](GalElement &el) { el.action.sceneId = v; });
                         });
        auto *target = new QLineEdit(e.action.targetId, m_body);
        f->addRow(QStringLiteral("目标元素"), target);
        QObject::connect(target, &QLineEdit::editingFinished, this, [target, withElement] {
            const QString v = target->text();
            withElement([v](GalElement &el) { el.action.targetId = v; });
        });
        auto *url = new QLineEdit(e.action.url, m_body);
        f->addRow(QStringLiteral("网址"), url);
        QObject::connect(url, &QLineEdit::editingFinished, this, [url, withElement] {
            const QString v = url->text();
            withElement([v](GalElement &el) { el.action.url = v; });
        });
        auto *bind = new QLineEdit(e.bind, m_body);
        bind->setPlaceholderText(QStringLiteral("dialogue 表示台词框"));
        f->addRow(QStringLiteral("绑定"), bind);
        QObject::connect(bind, &QLineEdit::editingFinished, this, [bind, withElement] {
            const QString v = bind->text();
            withElement([v](GalElement &el) { el.bind = v; });
        });
    }

    // 动画
    addGroup(QStringLiteral("动画"));
    {
        QFormLayout *f = m_currentForm;
        auto *anim = new QComboBox(m_body);
        anim->addItem(QStringLiteral("无"), "none");
        anim->addItem(QStringLiteral("淡入"), "fadeIn");
        anim->addItem(QStringLiteral("上升"), "rise");
        anim->addItem(QStringLiteral("下落"), "drop");
        anim->addItem(QStringLiteral("左滑入"), "slideLeft");
        anim->addItem(QStringLiteral("右滑入"), "slideRight");
        anim->addItem(QStringLiteral("放大"), "zoomIn");
        anim->addItem(QStringLiteral("弹出"), "pop");
        for (int i = 0; i < anim->count(); ++i) {
            if (anim->itemData(i).toString() == e.anim) {
                anim->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("入场动画"), anim);
        QObject::connect(anim, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [anim, withElement](int) {
                             const QString v = anim->currentData().toString();
                             withElement([v](GalElement &el) {
                                 el.anim = v;
                                 el.animCfg.preset = v;
                             });
                         });
        auto *duration = new QSpinBox(m_body);
        duration->setRange(0, 20000);
        duration->setSuffix(QStringLiteral(" ms"));
        duration->setValue(e.animCfg.duration);
        f->addRow(QStringLiteral("动画时长"), duration);
        QObject::connect(duration, QOverload<int>::of(&QSpinBox::valueChanged), this,
                         [withElement](int v) {
                             withElement([v](GalElement &el) { el.animCfg.duration = v; });
                         });
        auto *delay = new QSpinBox(m_body);
        delay->setRange(0, 20000);
        delay->setSuffix(QStringLiteral(" ms"));
        delay->setValue(e.animCfg.delay);
        f->addRow(QStringLiteral("动画延迟"), delay);
        QObject::connect(delay, QOverload<int>::of(&QSpinBox::valueChanged), this,
                         [withElement](int v) {
                             withElement([v](GalElement &el) { el.animCfg.delay = v; });
                         });
        auto *loop = new QCheckBox(QStringLiteral("循环"), m_body);
        loop->setChecked(e.animCfg.loop);
        f->addRow(QStringLiteral("循环"), loop);
        QObject::connect(loop, &QCheckBox::toggled, this, [withElement](bool on) {
            withElement([on](GalElement &el) { el.animCfg.loop = on; });
        });
        auto *ease = new QComboBox(m_body);
        ease->addItem(QStringLiteral("缓出"), "ease-out");
        ease->addItem(QStringLiteral("线性"), "linear");
        ease->addItem(QStringLiteral("缓入"), "ease-in");
        ease->addItem(QStringLiteral("缓入缓出"), "ease-in-out");
        for (int i = 0; i < ease->count(); ++i) {
            if (ease->itemData(i).toString() == e.animCfg.ease) {
                ease->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("缓动"), ease);
        QObject::connect(ease, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [ease, withElement](int) {
                             const QString v = ease->currentData().toString();
                             withElement([v](GalElement &el) { el.animCfg.ease = v; });
                         });
        auto *out = new QComboBox(m_body);
        out->addItem(QStringLiteral("无"), "none");
        out->addItem(QStringLiteral("淡出"), "fadeOut");
        out->addItem(QStringLiteral("上升消失"), "riseOut");
        out->addItem(QStringLiteral("下落消失"), "dropOut");
        out->addItem(QStringLiteral("缩小"), "zoomOut");
        for (int i = 0; i < out->count(); ++i) {
            if (out->itemData(i).toString() == e.animOut) {
                out->setCurrentIndex(i);
                break;
            }
        }
        f->addRow(QStringLiteral("出场动画"), out);
        QObject::connect(out, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                         [out, withElement](int) {
                             const QString v = out->currentData().toString();
                             withElement([v](GalElement &el) { el.animOut = v; });
                         });
        auto *timeline = new QPushButton(QStringLiteral("打开关键帧时间轴"), m_body);
        f->addRow(timeline);
        QObject::connect(timeline, &QPushButton::clicked, this, [this] { emit requestTimeline(); });
    }
}
