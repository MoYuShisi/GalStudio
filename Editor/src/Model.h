#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <QMap>
#include <QColor>
#include <QPointF>
#include <QJsonObject>
#include <QJsonValue>

// ============================================================
//  .gal 工程数据模型（纯数据，不依赖界面）
// ============================================================

struct GalAction {
    QString type = QStringLiteral("none"); // none/start/continue/goto/url/quit/save/load/settings
    QString sceneId;
    QString targetId;
    QString url;
    QString assetId; // 可为空
};

// 转场（画面切换效果）：可用于场景/章节/句子切换
struct GalTransition {
    QString id;
    QString name = QStringLiteral("新转场");
    QString type = QStringLiteral("fade"); // none/fade/dissolve/slideLeft/slideRight/slideUp/slideDown/zoomIn/zoomOut/circle/wipeLeft/wipeRight
    int duration = 450;
    QString ease = QStringLiteral("ease-in-out");
    QString color = QStringLiteral("#000000");
};

struct GalKey {
    double t = 0.0; // 0..1
    double v = 0.0;
};

struct GalAnimCfg {
    QString preset = QStringLiteral("none");
    int duration = 700;
    int delay = 0;
    bool loop = false;
    QString ease = QStringLiteral("ease-out");
    QMap<QString, QVector<GalKey>> keys; // x/y/w/h/opacity/rotation/scale
};

struct GalElement {
    QString id;
    QString type = QStringLiteral("shape"); // image/text/shape/draw/dialogue/video
    QString name;

    double x = 0, y = 0, w = 300, h = 200;
    double rotation = 0, opacity = 1;
    bool visible = true, locked = false;

    QString fillType = QStringLiteral("solid"); // solid/gradient/none
    QString fill = QStringLiteral("#eef2ff");
    QString gradientFrom = QStringLiteral("#dbe4ff");
    QString gradientTo = QStringLiteral("#ffe4f3");
    double gradientAngle = 135;

    QString stroke = QStringLiteral("#4f6bfa");
    double strokeWidth = 0;
    double radius = 16;

    bool shadowOn = false;
    QString shadowColor = QStringLiteral("#1b2233");
    double shadowBlur = 24, shadowX = 0, shadowY = 10;

    double blur = 0;

    QString text;
    QString font = QStringLiteral("sans"); // sans/serif/mono/自定义字体名
    double fontSize = 32;
    int weight = 600;
    bool italic = false;
    QString color = QStringLiteral("#1b2233");
    QString align = QStringLiteral("left"); // left/center/right
    double lineHeight = 1.6;
    double letterSpacing = 0;
    bool textShadow = false;
    double textStrokeWidth = 0;
    QString textStrokeColor = QStringLiteral("#1b2233");

    QString bgColor = QStringLiteral("transparent");
    double paddingX = 0, paddingY = 0;

    QString assetId;
    QString fit = QStringLiteral("contain"); // contain/cover/fill/stretch
    bool flipX = false, flipY = false;
    QString mask = QStringLiteral("soft"); // none/soft

    bool videoLoop = true, autoplay = true, muted = true;
    double playbackRate = 1;

    QString shape = QStringLiteral("rect"); // rect/ellipse/line/triangle/star/polygon
    QVector<QPointF> points;                 // 归一化 0..1（相对元素宽高）
    QString brush = QStringLiteral("pen");   // pen/marker/highlighter

    GalAction action;
    QString anim = QStringLiteral("none");
    GalAnimCfg animCfg;
    QString animOut = QStringLiteral("none");
    bool startHidden = false;
    QString bind; // dialogue 表示与台词框绑定
};

struct GalChoice {
    QString id;
    QString text;
    QString gotoScene;
};

struct GalLine {
    QString id;
    QString speaker;
    QString text;
    QString gotoScene;
    QString voice;      // 语音素材 id
    QString sfx;        // 音效素材 id
    QString bgm;        // 背景音乐素材 id（空 = 不改变）
    bool hasBgmVol = false;
    double bgmVol = 1.0;
    int bgmFade = 600;
    int duck = -1;      // -1 跟随工程设置，0 不闪避，1 闪避
    QString showEl;     // 逗号分隔元素 id
    QString hideEl;
    QString transition; // 本句切换效果（空 = 跟随工程默认）
    QVector<GalChoice> choices;
};

struct GalBackground {
    QString type = QStringLiteral("image"); // image/color/gradient/video
    QString color = QStringLiteral("#f7e9df");
    QString from = QStringLiteral("#ffd8b8");
    QString to = QStringLiteral("#8d9be8");
    double angle = 160;
    QString assetId;
    QString fit = QStringLiteral("cover");
    double dim = 0.04;
    double blur = 0;
    bool muted = true, loop = true;
};

struct GalScene {
    QString id;
    QString name;
    GalBackground bg;
    QString transition = QStringLiteral("fade");
    QString bgm;
    bool hasBgmVolume = false;
    double bgmVolume = 1.0;
    QString next;
    double flowX = -99999; // 节点流程图位置（-99999 = 自动布局）
    double flowY = -99999;
    QVector<GalElement> elements;
    QVector<GalLine> lines;
};

struct GalComponent {
    QString id;
    QString name;
    QVector<GalElement> elements;
};

struct GalAsset {
    QString id;
    QString name;
    QString type; // image/audio/video/font
    QString data; // data:<mime>;base64,...
};

struct GalSettings {
    double textSpeed = 28;
    QString accent = QStringLiteral("#5b78ff");
    bool vignette = true;
    bool showHud = true;
    double voice = 0.9;
    double bgmVolume = 0.65;
    double seVolume = 0.8;
    bool autoDuck = true;
    double duckLevel = 0.35;
    int duckFade = 450;
};

struct GalProject {
    QString format = QStringLiteral("galstudio");
    int version = 1;
    QString id;
    QString name = QStringLiteral("未命名工程");
    QString author;
    int stageW = 1920, stageH = 1080;
    QString coverAssetId;
    QString startSceneId;
    QString titleSceneId;
    QString endingSceneId;
    GalSettings settings;
    QVector<GalComponent> components;
    QVector<GalAsset> assets;
    QVector<GalScene> scenes;
    QVector<GalTransition> transitions;
    QString defaultSceneTransition = QStringLiteral("builtin:fade");
    QString defaultLineTransition = QStringLiteral("builtin:none");
    QString defaultChapterTransition = QStringLiteral("builtin:fade");

    // ---- 查询 ----
    GalScene *scene(const QString &id);
    const GalScene *scene(const QString &id) const;
    GalAsset *asset(const QString &id);
    const GalAsset *asset(const QString &id) const;
    GalElement *element(const QString &sceneId, const QString &elementId);
    QVector<GalElement *> elementsOf(GalScene &sc);
    int sceneIndex(const QString &id) const;

    // ---- 结构维护 ----
    static QString newId(const QString &prefix);
    void ensureIds();
    QString uniqueSceneName(const QString &base) const;
};

// ---- 序列化 ----
QJsonObject elementToJson(const GalElement &e);
GalElement elementFromJson(const QJsonObject &o);

QJsonObject lineToJson(const GalLine &l);
GalLine lineFromJson(const QJsonObject &o);

QJsonObject sceneToJson(const GalScene &s);
GalScene sceneFromJson(const QJsonObject &o);

QJsonObject assetToJson(const GalAsset &a);
GalAsset assetFromJson(const QJsonObject &o);

QJsonObject componentToJson(const GalComponent &c);
GalComponent componentFromJson(const QJsonObject &o);

QJsonObject projectToJson(const GalProject &p);
GalProject projectFromJson(const QJsonObject &o);

QByteArray projectToBytes(const GalProject &p);
bool projectFromBytes(const QByteArray &bytes, GalProject &out, QString *error = nullptr);
bool projectLoad(const QString &path, GalProject &out, QString *error = nullptr);
bool projectSave(const QString &path, const GalProject &p, QString *error = nullptr);

// 转场：内置列表与解析
QVector<GalTransition> builtinTransitions();
QString transitionDisplayType(const QString &type);
struct GalTransitionSpec {
    QString type = QStringLiteral("none");
    int duration = 450;
    QString ease = QStringLiteral("ease-in-out");
    QColor color = QColor(0, 0, 0);
    QString name;
};
GalTransitionSpec resolveTransition(const GalProject &p, const QString &ref);

// 资源辅助
QString assetDataUrlFromFile(const QString &path, const QString &type);
QByteArray assetBytes(const GalAsset &a);
QString assetMime(const GalAsset &a);
QString assetExtension(const GalAsset &a);
bool assetIsImage(const GalAsset &a);
bool assetIsAudio(const GalAsset &a);
bool assetIsVideo(const GalAsset &a);
