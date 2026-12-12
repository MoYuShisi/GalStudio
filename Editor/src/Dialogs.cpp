#include "Dialogs.h"

#include "ProjectStore.h"
#include "Theme.h"

#include <QAbstractItemView>
#include <QAudioOutput>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMediaPlayer>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QColor colorFromString(const QString &s, const QColor &def = QColor("#ffffff"))
{
    if (s.isEmpty() || s == QLatin1String("transparent"))
        return def;
    if (s.startsWith(QLatin1Char('#')) && s.size() == 9) {
        return QColor(s.mid(1, 2).toInt(nullptr, 16), s.mid(3, 2).toInt(nullptr, 16),
                      s.mid(5, 2).toInt(nullptr, 16), s.mid(7, 2).toInt(nullptr, 16));
    }
    const QColor c(s);
    return c.isValid() ? c : def;
}

QString colorToString(const QColor &c)
{
    if (c.alpha() == 255)
        return c.name(QColor::HexRgb);
    return QStringLiteral("#%1%2%3%4")
        .arg(c.red(), 2, 16, QLatin1Char('0'))
        .arg(c.green(), 2, 16, QLatin1Char('0'))
        .arg(c.blue(), 2, 16, QLatin1Char('0'))
        .arg(c.alpha(), 2, 16, QLatin1Char('0'));
}

QPushButton *makeColorButton(QWidget *parent, const QString &initial)
{
    auto *btn = new QPushButton(parent);
    btn->setText(initial.isEmpty() ? QStringLiteral("透明") : initial);
    const QColor c = colorFromString(initial, Qt::transparent);
    btn->setStyleSheet(QStringLiteral("background-color:%1; color:%2;")
                           .arg(c.name(QColor::HexArgb),
                                c.lightness() > 128 ? QStringLiteral("#101010")
                                                    : QStringLiteral("#f0f0f0")));
    btn->setProperty("galColor", initial);
    QObject::connect(btn, &QPushButton::clicked, parent, [btn, parent] {
        const QColor cur = colorFromString(btn->property("galColor").toString(), Qt::white);
        const QColor picked = QColorDialog::getColor(cur, parent, QStringLiteral("选择颜色"),
                                                     QColorDialog::ShowAlphaChannel);
        if (!picked.isValid())
            return;
        const QString css = colorToString(picked);
        btn->setText(css);
        btn->setProperty("galColor", css);
        btn->setStyleSheet(QStringLiteral("background-color:%1; color:%2;")
                               .arg(picked.name(QColor::HexArgb),
                                    picked.lightness() > 128 ? QStringLiteral("#101010")
                                                             : QStringLiteral("#f0f0f0")));
    });
    return btn;
}

void fillAssetCombo(QComboBox *combo, ProjectStore *store, const QString &type,
                    const QString &currentId, bool allowNone = true)
{
    combo->clear();
    if (allowNone)
        combo->addItem(QStringLiteral("（无）"), QString());
    int select = 0;
    for (const GalAsset &a : store->project.assets) {
        bool match = false;
        if (type == "audio")
            match = assetIsAudio(a);
        else if (type == "video")
            match = assetIsVideo(a);
        else if (type == "font")
            match = a.type == "font";
        else
            match = assetIsImage(a);
        if (!match)
            continue;
        combo->addItem(a.name, a.id);
        if (a.id == currentId)
            select = combo->count() - 1;
    }
    combo->setCurrentIndex(select);
}

void fillSceneCombo(QComboBox *combo, ProjectStore *store, const QString &currentId,
                    bool allowNone = true)
{
    combo->clear();
    if (allowNone)
        combo->addItem(QStringLiteral("（无）"), QString());
    int select = 0;
    for (const GalScene &s : store->project.scenes) {
        combo->addItem(s.name, s.id);
        if (s.id == currentId)
            select = combo->count() - 1;
    }
    combo->setCurrentIndex(select);
}

void fillTransitionCombo(QComboBox *combo, ProjectStore *store, const QString &current,
                         bool allowFollow)
{
    combo->clear();
    if (allowFollow)
        combo->addItem(QStringLiteral("（跟随工程默认）"), QString());
    combo->addItem(QStringLiteral("无"), QStringLiteral("builtin:none"));
    for (const GalTransition &t : builtinTransitions()) {
        if (t.type == "none")
            continue;
        combo->addItem(QStringLiteral("内置 · %1").arg(t.name), t.id);
    }
    if (!store->project.transitions.isEmpty())
        combo->addItem(QStringLiteral("—— 自定义 ——"), QString());
    for (const GalTransition &t : store->project.transitions)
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

namespace GalDialogs {

QString pickAsset(QWidget *parent, ProjectStore *store, const QString &type,
                  const QString &currentId, const QString &title)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.resize(680, 460);
    auto *layout = new QVBoxLayout(&dlg);

    auto *list = new QListWidget(&dlg);
    list->setViewMode(QListView::IconMode);
    list->setIconSize(QSize(88, 88));
    list->setGridSize(QSize(104, 112));
    list->setResizeMode(QListView::Adjust);
    list->setMovement(QListView::Static);
    list->setWordWrap(true);
    for (const GalAsset &a : store->project.assets) {
        bool match = type == "audio" ? assetIsAudio(a)
                     : type == "video" ? assetIsVideo(a)
                     : type == "font"  ? a.type == "font"
                                       : assetIsImage(a);
        if (!match)
            continue;
        QIcon icon;
        if (assetIsImage(a))
            icon = QIcon(store->thumbnail(a.id, 88));
        auto *item = new QListWidgetItem(icon, a.name, list);
        item->setData(Qt::UserRole, a.id);
        if (a.id == currentId)
            list->setCurrentItem(item);
    }
    layout->addWidget(list, 1);

    auto *btns = new QHBoxLayout;
    auto *clearBtn = new QPushButton(QStringLiteral("清除"), &dlg);
    auto *okBtn = new QPushButton(QStringLiteral("确定"), &dlg);
    auto *cancelBtn = new QPushButton(QStringLiteral("取消"), &dlg);
    okBtn->setDefault(true);
    btns->addWidget(clearBtn);
    btns->addStretch(1);
    btns->addWidget(okBtn);
    btns->addWidget(cancelBtn);
    layout->addLayout(btns);

    QString result = currentId;
    bool cleared = false;
    QObject::connect(okBtn, &QPushButton::clicked, &dlg, [&] {
        if (auto *it = list->currentItem())
            result = it->data(Qt::UserRole).toString();
        dlg.accept();
    });
    QObject::connect(clearBtn, &QPushButton::clicked, &dlg, [&] {
        result.clear();
        cleared = true;
        dlg.accept();
    });
    QObject::connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &dlg, [&] {
        if (auto *it = list->currentItem())
            result = it->data(Qt::UserRole).toString();
        dlg.accept();
    });

    if (dlg.exec() != QDialog::Accepted)
        return currentId;
    Q_UNUSED(cleared);
    return result;
}

bool editText(QWidget *parent, QString &text, const QString &title)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.resize(640, 360);
    auto *layout = new QVBoxLayout(&dlg);
    auto *edit = new QPlainTextEdit(&dlg);
    edit->setPlainText(text);
    edit->setStyleSheet(QStringLiteral("font-size:14px;"));
    layout->addWidget(edit, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    edit->setFocus();
    if (dlg.exec() != QDialog::Accepted)
        return false;
    text = edit->toPlainText();
    return true;
}

bool editChoices(QWidget *parent, ProjectStore *store, QVector<GalChoice> &choices)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QStringLiteral("分支选项"));
    dlg.resize(640, 420);
    auto *layout = new QVBoxLayout(&dlg);
    auto *table = new QTableWidget(&dlg);
    table->setColumnCount(2);
    table->setHorizontalHeaderLabels({QStringLiteral("选项文字"), QStringLiteral("跳转场景")});
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->setColumnWidth(1, 220);
    table->verticalHeader()->setVisible(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    layout->addWidget(table, 1);

    auto addRow = [table, store](const GalChoice &c) {
        const int row = table->rowCount();
        table->insertRow(row);
        auto *textItem = new QTableWidgetItem(c.text);
        table->setItem(row, 0, textItem);
        auto *combo = new QComboBox(table);
        fillSceneCombo(combo, store, c.gotoScene, true);
        table->setCellWidget(row, 1, combo);
    };
    for (const GalChoice &c : choices)
        addRow(c);

    auto *tools = new QHBoxLayout;
    auto *addBtn = new QPushButton(QStringLiteral("添加选项"), &dlg);
    auto *delBtn = new QPushButton(QStringLiteral("删除选中"), &dlg);
    tools->addWidget(addBtn);
    tools->addWidget(delBtn);
    tools->addStretch(1);
    layout->addLayout(tools);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);

    QObject::connect(addBtn, &QPushButton::clicked, &dlg, [addRow] {
        GalChoice c;
        c.id = GalProject::newId("ch_");
        c.text = QStringLiteral("新的选项");
        addRow(c);
    });
    QObject::connect(delBtn, &QPushButton::clicked, &dlg, [table] {
        const int row = table->currentRow();
        if (row >= 0)
            table->removeRow(row);
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted)
        return false;
    QVector<GalChoice> result;
    for (int row = 0; row < table->rowCount(); ++row) {
        GalChoice c;
        c.id = GalProject::newId("ch_");
        auto *textItem = table->item(row, 0);
        c.text = textItem ? textItem->text() : QString();
        if (auto *combo = qobject_cast<QComboBox *>(table->cellWidget(row, 1)))
            c.gotoScene = combo->currentData().toString();
        result.append(c);
    }
    choices = result;
    return true;
}

bool editScene(QWidget *parent, ProjectStore *store, GalScene &scene)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QStringLiteral("场景设置"));
    dlg.resize(520, 640);
    auto *outer = new QVBoxLayout(&dlg);
    auto *scroll = new QScrollArea(&dlg);
    scroll->setWidgetResizable(true);
    auto *body = new QWidget(scroll);
    auto *form = new QFormLayout(body);
    form->setContentsMargins(10, 10, 10, 10);
    form->setSpacing(7);
    scroll->setWidget(body);
    outer->addWidget(scroll, 1);

    auto *nameEdit = new QLineEdit(scene.name, body);
    form->addRow(QStringLiteral("场景名称"), nameEdit);

    auto *typeCombo = new QComboBox(body);
    typeCombo->addItem(QStringLiteral("图片"), QStringLiteral("image"));
    typeCombo->addItem(QStringLiteral("纯色"), QStringLiteral("color"));
    typeCombo->addItem(QStringLiteral("渐变"), QStringLiteral("gradient"));
    typeCombo->addItem(QStringLiteral("视频"), QStringLiteral("video"));
    for (int i = 0; i < typeCombo->count(); ++i) {
        if (typeCombo->itemData(i).toString() == scene.bg.type) {
            typeCombo->setCurrentIndex(i);
            break;
        }
    }
    form->addRow(QStringLiteral("背景类型"), typeCombo);

    auto *assetCombo = new QComboBox(body);
    fillAssetCombo(assetCombo, store, scene.bg.type == "video" ? "video" : "image",
                   scene.bg.assetId, true);
    form->addRow(QStringLiteral("背景素材"), assetCombo);

    auto *colorBtn = makeColorButton(body, scene.bg.color);
    form->addRow(QStringLiteral("纯色"), colorBtn);
    auto *gradFromBtn = makeColorButton(body, scene.bg.from);
    form->addRow(QStringLiteral("渐变起点"), gradFromBtn);
    auto *gradToBtn = makeColorButton(body, scene.bg.to);
    form->addRow(QStringLiteral("渐变终点"), gradToBtn);
    auto *angleSpin = new QDoubleSpinBox(body);
    angleSpin->setRange(0, 360);
    angleSpin->setValue(scene.bg.angle);
    form->addRow(QStringLiteral("渐变角度"), angleSpin);

    auto *fitCombo = new QComboBox(body);
    fitCombo->addItem(QStringLiteral("裁切填充 cover"), QStringLiteral("cover"));
    fitCombo->addItem(QStringLiteral("完整显示 contain"), QStringLiteral("contain"));
    fitCombo->addItem(QStringLiteral("拉伸 fill"), QStringLiteral("fill"));
    for (int i = 0; i < fitCombo->count(); ++i) {
        if (fitCombo->itemData(i).toString() == scene.bg.fit) {
            fitCombo->setCurrentIndex(i);
            break;
        }
    }
    form->addRow(QStringLiteral("适配方式"), fitCombo);

    auto *dimSpin = new QDoubleSpinBox(body);
    dimSpin->setRange(0, 1);
    dimSpin->setSingleStep(0.02);
    dimSpin->setValue(scene.bg.dim);
    form->addRow(QStringLiteral("变暗程度"), dimSpin);

    auto *blurSpin = new QDoubleSpinBox(body);
    blurSpin->setRange(0, 60);
    blurSpin->setValue(scene.bg.blur);
    form->addRow(QStringLiteral("背景模糊"), blurSpin);

    auto *mutedCombo = new QComboBox(body);
    mutedCombo->addItem(QStringLiteral("静音"), 1);
    mutedCombo->addItem(QStringLiteral("播放声音"), 0);
    mutedCombo->setCurrentIndex(scene.bg.muted ? 0 : 1);
    form->addRow(QStringLiteral("视频声音"), mutedCombo);

    auto *loopCombo = new QComboBox(body);
    loopCombo->addItem(QStringLiteral("循环"), 1);
    loopCombo->addItem(QStringLiteral("播放一次"), 0);
    loopCombo->setCurrentIndex(scene.bg.loop ? 0 : 1);
    form->addRow(QStringLiteral("视频循环"), loopCombo);

    auto *bgmCombo = new QComboBox(body);
    fillAssetCombo(bgmCombo, store, "audio", scene.bgm, true);
    form->addRow(QStringLiteral("场景 BGM"), bgmCombo);

    auto *bgmVolSpin = new QDoubleSpinBox(body);
    bgmVolSpin->setRange(0, 1);
    bgmVolSpin->setSingleStep(0.05);
    bgmVolSpin->setValue(scene.hasBgmVolume ? scene.bgmVolume : 1.0);
    form->addRow(QStringLiteral("BGM 音量"), bgmVolSpin);

    auto *transitionCombo = new QComboBox(body);
    fillTransitionCombo(transitionCombo, store, scene.transition, true);
    form->addRow(QStringLiteral("进入转场"), transitionCombo);

    auto *nextCombo = new QComboBox(body);
    fillSceneCombo(nextCombo, store, scene.next, true);
    form->addRow(QStringLiteral("播完跳转"), nextCombo);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    outer->addWidget(buttons);

    auto refreshAssetCombo = [assetCombo, store, typeCombo] {
        const QString type = typeCombo->currentData().toString();
        fillAssetCombo(assetCombo, store, type == "video" ? "video" : "image",
                       assetCombo->currentData().toString(), true);
    };
    QObject::connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg,
                     [refreshAssetCombo](int) { refreshAssetCombo(); });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted)
        return false;

    scene.name = nameEdit->text().trimmed().isEmpty() ? scene.name : nameEdit->text().trimmed();
    scene.bg.type = typeCombo->currentData().toString();
    scene.bg.assetId = assetCombo->currentData().toString();
    scene.bg.color = colorBtn->property("galColor").toString();
    scene.bg.from = gradFromBtn->property("galColor").toString();
    scene.bg.to = gradToBtn->property("galColor").toString();
    scene.bg.angle = angleSpin->value();
    scene.bg.fit = fitCombo->currentData().toString();
    scene.bg.dim = dimSpin->value();
    scene.bg.blur = blurSpin->value();
    scene.bg.muted = mutedCombo->currentData().toInt() == 1;
    scene.bg.loop = loopCombo->currentData().toInt() == 1;
    scene.bgm = bgmCombo->currentData().toString();
    scene.hasBgmVolume = true;
    scene.bgmVolume = bgmVolSpin->value();
    scene.transition = transitionCombo->currentData().toString();
    scene.next = nextCombo->currentData().toString();
    return true;
}

bool editLineDetail(QWidget *parent, ProjectStore *store, GalLine &line, int index)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QStringLiteral("台词详情 #%1").arg(index + 1));
    dlg.resize(600, 620);
    auto *outer = new QVBoxLayout(&dlg);
    auto *scroll = new QScrollArea(&dlg);
    scroll->setWidgetResizable(true);
    auto *body = new QWidget(scroll);
    auto *form = new QFormLayout(body);
    form->setContentsMargins(10, 10, 10, 10);
    form->setSpacing(7);
    scroll->setWidget(body);
    outer->addWidget(scroll, 1);

    auto *speakerEdit = new QLineEdit(line.speaker, body);
    form->addRow(QStringLiteral("说话人"), speakerEdit);
    auto *textEdit = new QPlainTextEdit(line.text, body);
    textEdit->setMinimumHeight(110);
    form->addRow(QStringLiteral("台词"), textEdit);

    auto *gotoCombo = new QComboBox(body);
    fillSceneCombo(gotoCombo, store, line.gotoScene, true);
    form->addRow(QStringLiteral("跳转场景"), gotoCombo);

    auto *voiceCombo = new QComboBox(body);
    fillAssetCombo(voiceCombo, store, "audio", line.voice, true);
    auto *voiceRow = new QWidget(body);
    auto *voiceLayout = new QHBoxLayout(voiceRow);
    voiceLayout->setContentsMargins(0, 0, 0, 0);
    voiceLayout->addWidget(voiceCombo, 1);
    auto *voicePlay = new QToolButton(voiceRow);
    voicePlay->setText(QStringLiteral("▶"));
    voiceLayout->addWidget(voicePlay);
    form->addRow(QStringLiteral("语音"), voiceRow);

    auto *sfxCombo = new QComboBox(body);
    fillAssetCombo(sfxCombo, store, "audio", line.sfx, true);
    auto *sfxRow = new QWidget(body);
    auto *sfxLayout = new QHBoxLayout(sfxRow);
    sfxLayout->setContentsMargins(0, 0, 0, 0);
    sfxLayout->addWidget(sfxCombo, 1);
    auto *sfxPlay = new QToolButton(sfxRow);
    sfxPlay->setText(QStringLiteral("▶"));
    sfxLayout->addWidget(sfxPlay);
    form->addRow(QStringLiteral("音效"), sfxRow);

    auto *bgmCombo = new QComboBox(body);
    fillAssetCombo(bgmCombo, store, "audio", line.bgm, true);
    form->addRow(QStringLiteral("切换 BGM"), bgmCombo);

    auto *bgmVolSpin = new QDoubleSpinBox(body);
    bgmVolSpin->setRange(0, 1);
    bgmVolSpin->setSingleStep(0.05);
    bgmVolSpin->setValue(line.hasBgmVol ? line.bgmVol : 1.0);
    form->addRow(QStringLiteral("BGM 音量"), bgmVolSpin);

    auto *fadeSpin = new QSpinBox(body);
    fadeSpin->setRange(0, 20000);
    fadeSpin->setValue(line.bgmFade);
    fadeSpin->setSuffix(QStringLiteral(" ms"));
    form->addRow(QStringLiteral("淡入淡出"), fadeSpin);

    auto *duckCombo = new QComboBox(body);
    duckCombo->addItem(QStringLiteral("跟随工程设置"), -1);
    duckCombo->addItem(QStringLiteral("说话时压低 BGM"), 1);
    duckCombo->addItem(QStringLiteral("不闪避"), 0);
    duckCombo->setCurrentIndex(line.duck < 0 ? 0 : (line.duck == 1 ? 1 : 2));
    form->addRow(QStringLiteral("闪避"), duckCombo);

    auto *showEdit = new QLineEdit(line.showEl, body);
    showEdit->setPlaceholderText(QStringLiteral("元素 id，多个用英文逗号分隔"));
    form->addRow(QStringLiteral("显示元素"), showEdit);
    auto *hideEdit = new QLineEdit(line.hideEl, body);
    hideEdit->setPlaceholderText(QStringLiteral("元素 id，多个用英文逗号分隔"));
    form->addRow(QStringLiteral("隐藏元素"), hideEdit);

    auto *lineTransCombo = new QComboBox(body);
    fillTransitionCombo(lineTransCombo, store, line.transition, true);
    form->addRow(QStringLiteral("句子切换"), lineTransCombo);

    auto *choicesBtn = new QPushButton(QStringLiteral("编辑分支选项（%1 个）").arg(line.choices.size()), body);
    form->addRow(QStringLiteral("分支"), choicesBtn);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    outer->addWidget(buttons);

    auto *player = new QMediaPlayer(&dlg);
    auto *audio = new QAudioOutput(&dlg);
    audio->setVolume(1.0);
    player->setAudioOutput(audio);
    auto playAsset = [player, store](const QString &id) {
        if (id.isEmpty())
            return;
        const QString path = store->mediaPath(id);
        if (path.isEmpty())
            return;
        player->setSource(QUrl::fromLocalFile(path));
        player->play();
    };
    QObject::connect(voicePlay, &QToolButton::clicked, &dlg, [voiceCombo, playAsset] {
        playAsset(voiceCombo->currentData().toString());
    });
    QObject::connect(sfxPlay, &QToolButton::clicked, &dlg, [sfxCombo, playAsset] {
        playAsset(sfxCombo->currentData().toString());
    });

    QVector<GalChoice> choices = line.choices;
    QObject::connect(choicesBtn, &QPushButton::clicked, &dlg, [&dlg, store, &choices, choicesBtn] {
        if (editChoices(&dlg, store, choices))
            choicesBtn->setText(QStringLiteral("编辑分支选项（%1 个）").arg(choices.size()));
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted)
        return false;

    line.speaker = speakerEdit->text();
    line.text = textEdit->toPlainText();
    line.gotoScene = gotoCombo->currentData().toString();
    line.voice = voiceCombo->currentData().toString();
    line.sfx = sfxCombo->currentData().toString();
    line.bgm = bgmCombo->currentData().toString();
    line.hasBgmVol = true;
    line.bgmVol = bgmVolSpin->value();
    line.bgmFade = fadeSpin->value();
    line.duck = duckCombo->currentData().toInt();
    line.showEl = showEdit->text();
    line.hideEl = hideEdit->text();
    line.transition = lineTransCombo->currentData().toString();
    line.choices = choices;
    return true;
}

bool editTransition(QWidget *parent, const GalTransition &input, GalTransition &output)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QStringLiteral("转场设置"));
    dlg.resize(420, 320);
    auto *form = new QFormLayout(&dlg);
    form->setContentsMargins(14, 14, 14, 10);
    form->setSpacing(8);

    auto *name = new QLineEdit(input.name, &dlg);
    form->addRow(QStringLiteral("名称"), name);

    auto *type = new QComboBox(&dlg);
    for (const GalTransition &t : builtinTransitions()) {
        if (t.type == "none")
            continue;
        type->addItem(t.name, t.type);
    }
    for (int i = 0; i < type->count(); ++i) {
        if (type->itemData(i).toString() == input.type) {
            type->setCurrentIndex(i);
            break;
        }
    }
    form->addRow(QStringLiteral("类型"), type);

    auto *duration = new QSpinBox(&dlg);
    duration->setRange(0, 20000);
    duration->setSingleStep(50);
    duration->setSuffix(QStringLiteral(" ms"));
    duration->setValue(input.duration);
    form->addRow(QStringLiteral("时长"), duration);

    auto *ease = new QComboBox(&dlg);
    ease->addItem(QStringLiteral("缓入缓出"), "ease-in-out");
    ease->addItem(QStringLiteral("线性"), "linear");
    ease->addItem(QStringLiteral("缓出"), "ease-out");
    ease->addItem(QStringLiteral("缓入"), "ease-in");
    for (int i = 0; i < ease->count(); ++i) {
        if (ease->itemData(i).toString() == input.ease) {
            ease->setCurrentIndex(i);
            break;
        }
    }
    form->addRow(QStringLiteral("缓动"), ease);

    QPushButton *colorBtn = makeColorButton(&dlg, input.color);
    form->addRow(QStringLiteral("遮罩颜色"), colorBtn);

    auto *hint = new QLabel(QStringLiteral("转场可用于场景、章节和句子切换；内置效果在无自定义参数时也可直接选用。"), &dlg);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#8a8a96;"));
    form->addRow(hint);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted)
        return false;
    output = input;
    output.name = name->text().trimmed().isEmpty() ? QStringLiteral("转场") : name->text().trimmed();
    output.type = type->currentData().toString();
    output.duration = duration->value();
    output.ease = ease->currentData().toString();
    output.color = colorBtn->property("galColor").toString();
    return true;
}

} // namespace GalDialogs
