#include "Model.h"

#include <QColor>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QRandomGenerator>
#include <QSet>

// ============================================================
//  JSON 读取辅助
// ============================================================
namespace {

QString jstr(const QJsonObject &o, const char *k, const QString &def = QString())
{
    const QJsonValue v = o.value(QLatin1String(k));
    return v.isString() ? v.toString() : def;
}

double jnum(const QJsonObject &o, const char *k, double def)
{
    const QJsonValue v = o.value(QLatin1String(k));
    return v.isDouble() ? v.toDouble() : def;
}

int jint(const QJsonObject &o, const char *k, int def)
{
    const QJsonValue v = o.value(QLatin1String(k));
    return v.isDouble() ? int(v.toDouble()) : def;
}

bool jbool(const QJsonObject &o, const char *k, bool def)
{
    const QJsonValue v = o.value(QLatin1String(k));
    return v.isBool() ? v.toBool() : def;
}

QString jstrOrEmpty(const QJsonObject &o, const char *k)
{
    const QJsonValue v = o.value(QLatin1String(k));
    return v.isString() ? v.toString() : QString();
}

} // namespace

// ============================================================
//  元素
// ============================================================
QJsonObject elementToJson(const GalElement &e)
{
    QJsonObject o;
    o["id"] = e.id;
    o["type"] = e.type;
    o["name"] = e.name;
    o["x"] = e.x;
    o["y"] = e.y;
    o["w"] = e.w;
    o["h"] = e.h;
    o["rotation"] = e.rotation;
    o["opacity"] = e.opacity;
    o["visible"] = e.visible;
    o["locked"] = e.locked;
    o["fillType"] = e.fillType;
    o["fill"] = e.fill;
    o["gradientFrom"] = e.gradientFrom;
    o["gradientTo"] = e.gradientTo;
    o["gradientAngle"] = e.gradientAngle;
    o["stroke"] = e.stroke;
    o["strokeWidth"] = e.strokeWidth;
    o["radius"] = e.radius;
    o["shadowOn"] = e.shadowOn;
    o["shadowColor"] = e.shadowColor;
    o["shadowBlur"] = e.shadowBlur;
    o["shadowX"] = e.shadowX;
    o["shadowY"] = e.shadowY;
    o["blur"] = e.blur;
    o["text"] = e.text;
    o["font"] = e.font;
    o["fontSize"] = e.fontSize;
    o["weight"] = e.weight;
    o["italic"] = e.italic;
    o["color"] = e.color;
    o["align"] = e.align;
    o["lineHeight"] = e.lineHeight;
    o["letterSpacing"] = e.letterSpacing;
    o["textShadow"] = e.textShadow;
    o["textStrokeWidth"] = e.textStrokeWidth;
    o["textStrokeColor"] = e.textStrokeColor;
    o["bgColor"] = e.bgColor;
    o["paddingX"] = e.paddingX;
    o["paddingY"] = e.paddingY;
    o["assetId"] = e.assetId.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(e.assetId);
    o["fit"] = e.fit;
    o["flipX"] = e.flipX;
    o["flipY"] = e.flipY;
    o["mask"] = e.mask;
    o["videoLoop"] = e.videoLoop;
    o["autoplay"] = e.autoplay;
    o["muted"] = e.muted;
    o["playbackRate"] = e.playbackRate;
    o["shape"] = e.shape;
    QJsonArray pts;
    for (const QPointF &p : e.points) {
        QJsonObject po;
        po["x"] = p.x();
        po["y"] = p.y();
        pts.append(po);
    }
    o["points"] = pts;
    o["brush"] = e.brush;

    QJsonObject act;
    act["type"] = e.action.type;
    act["sceneId"] = e.action.sceneId;
    act["targetId"] = e.action.targetId;
    act["assetId"] = e.action.assetId.isEmpty() ? QJsonValue(QJsonValue::Null)
                                                : QJsonValue(e.action.assetId);
    act["url"] = e.action.url;
    o["action"] = act;

    o["anim"] = e.anim;
    QJsonObject cfg;
    cfg["preset"] = e.animCfg.preset;
    cfg["duration"] = e.animCfg.duration;
    cfg["delay"] = e.animCfg.delay;
    cfg["loop"] = e.animCfg.loop;
    cfg["ease"] = e.animCfg.ease;
    QJsonObject keys;
    for (auto it = e.animCfg.keys.constBegin(); it != e.animCfg.keys.constEnd(); ++it) {
        QJsonArray arr;
        for (const GalKey &k : it.value()) {
            QJsonObject ko;
            ko["t"] = k.t;
            ko["v"] = k.v;
            arr.append(ko);
        }
        keys[it.key()] = arr;
    }
    cfg["keys"] = keys;
    o["animCfg"] = cfg;
    o["animOut"] = e.animOut;
    o["startHidden"] = e.startHidden;
    o["bind"] = e.bind;
    return o;
}

GalElement elementFromJson(const QJsonObject &o)
{
    GalElement e;
    e.id = jstr(o, "id");
    e.type = jstr(o, "type", "shape");
    if (e.type.isEmpty())
        e.type = "shape";
    e.name = jstr(o, "name");
    e.x = jnum(o, "x", 0);
    e.y = jnum(o, "y", 0);
    e.w = jnum(o, "w", 300);
    e.h = jnum(o, "h", 200);
    e.rotation = jnum(o, "rotation", 0);
    e.opacity = jnum(o, "opacity", 1);
    e.visible = jbool(o, "visible", true);
    e.locked = jbool(o, "locked", false);
    e.fillType = jstr(o, "fillType", "solid");
    e.fill = jstr(o, "fill", "#eef2ff");
    e.gradientFrom = jstr(o, "gradientFrom", "#dbe4ff");
    e.gradientTo = jstr(o, "gradientTo", "#ffe4f3");
    e.gradientAngle = jnum(o, "gradientAngle", 135);
    e.stroke = jstr(o, "stroke", "#4f6bfa");
    e.strokeWidth = jnum(o, "strokeWidth", 0);
    e.radius = jnum(o, "radius", 16);
    e.shadowOn = jbool(o, "shadowOn", false);
    e.shadowColor = jstr(o, "shadowColor", "#1b2233");
    e.shadowBlur = jnum(o, "shadowBlur", 24);
    e.shadowX = jnum(o, "shadowX", 0);
    e.shadowY = jnum(o, "shadowY", 10);
    e.blur = jnum(o, "blur", 0);
    e.text = jstr(o, "text");
    e.font = jstr(o, "font", "sans");
    e.fontSize = jnum(o, "fontSize", 32);
    e.weight = jint(o, "weight", 600);
    e.italic = jbool(o, "italic", false);
    e.color = jstr(o, "color", "#1b2233");
    e.align = jstr(o, "align", "left");
    e.lineHeight = jnum(o, "lineHeight", 1.6);
    e.letterSpacing = jnum(o, "letterSpacing", 0);
    e.textShadow = jbool(o, "textShadow", false);
    e.textStrokeWidth = jnum(o, "textStrokeWidth", 0);
    e.textStrokeColor = jstr(o, "textStrokeColor", "#1b2233");
    e.bgColor = jstr(o, "bgColor", "transparent");
    e.paddingX = jnum(o, "paddingX", 0);
    e.paddingY = jnum(o, "paddingY", 0);
    e.assetId = jstrOrEmpty(o, "assetId");
    e.fit = jstr(o, "fit", "contain");
    e.flipX = jbool(o, "flipX", false);
    e.flipY = jbool(o, "flipY", false);
    e.mask = jstr(o, "mask", "soft");
    e.videoLoop = jbool(o, "videoLoop", true);
    e.autoplay = jbool(o, "autoplay", true);
    e.muted = jbool(o, "muted", true);
    e.playbackRate = jnum(o, "playbackRate", 1);
    e.shape = jstr(o, "shape", "rect");
    const QJsonArray pts = o.value("points").toArray();
    for (const QJsonValue &pv : pts) {
        const QJsonObject po = pv.toObject();
        e.points.append(QPointF(jnum(po, "x", 0), jnum(po, "y", 0)));
    }
    e.brush = jstr(o, "brush", "pen");

    const QJsonObject act = o.value("action").toObject();
    if (!act.isEmpty()) {
        e.action.type = jstr(act, "type", "none");
        e.action.sceneId = jstr(act, "sceneId");
        e.action.targetId = jstr(act, "targetId");
        e.action.assetId = jstrOrEmpty(act, "assetId");
        e.action.url = jstr(act, "url");
    }

    e.anim = jstr(o, "anim", "none");
    const QJsonObject cfg = o.value("animCfg").toObject();
    if (!cfg.isEmpty()) {
        e.animCfg.preset = jstr(cfg, "preset", "none");
        e.animCfg.duration = jint(cfg, "duration", 700);
        e.animCfg.delay = jint(cfg, "delay", 0);
        e.animCfg.loop = jbool(cfg, "loop", false);
        e.animCfg.ease = jstr(cfg, "ease", "ease-out");
        const QJsonObject keys = cfg.value("keys").toObject();
        for (auto it = keys.constBegin(); it != keys.constEnd(); ++it) {
            QVector<GalKey> arr;
            for (const QJsonValue &kv : it.value().toArray()) {
                const QJsonObject ko = kv.toObject();
                GalKey k;
                k.t = jnum(ko, "t", 0);
                k.v = jnum(ko, "v", 0);
                arr.append(k);
            }
            if (!arr.isEmpty())
                e.animCfg.keys.insert(it.key(), arr);
        }
    }
    e.animOut = jstr(o, "animOut", "none");
    e.startHidden = jbool(o, "startHidden", false);
    e.bind = jstr(o, "bind");
    return e;
}

// ============================================================
//  台词
// ============================================================
QJsonObject lineToJson(const GalLine &l)
{
    QJsonObject o;
    o["id"] = l.id;
    o["speaker"] = l.speaker;
    o["text"] = l.text;
    o["goto"] = l.gotoScene;
    o["voice"] = l.voice.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(l.voice);
    o["sfx"] = l.sfx.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(l.sfx);
    o["bgm"] = l.bgm;
    o["bgmVol"] = l.hasBgmVol ? QJsonValue(l.bgmVol) : QJsonValue(QJsonValue::Null);
    o["bgmFade"] = l.bgmFade;
    o["duck"] = l.duck < 0 ? QJsonValue(QJsonValue::Null) : QJsonValue(l.duck == 1);
    o["showEl"] = l.showEl;
    o["hideEl"] = l.hideEl;
    o["transition"] = l.transition;
    QJsonArray chs;
    for (const GalChoice &c : l.choices) {
        QJsonObject co;
        co["id"] = c.id;
        co["text"] = c.text;
        co["goto"] = c.gotoScene;
        chs.append(co);
    }
    o["choices"] = chs;
    return o;
}

GalLine lineFromJson(const QJsonObject &o)
{
    GalLine l;
    l.id = jstr(o, "id");
    l.speaker = jstr(o, "speaker");
    l.text = jstr(o, "text");
    l.gotoScene = jstr(o, "goto");
    l.voice = jstrOrEmpty(o, "voice");
    l.sfx = jstrOrEmpty(o, "sfx");
    l.bgm = jstr(o, "bgm");
    const QJsonValue vol = o.value("bgmVol");
    l.hasBgmVol = vol.isDouble();
    l.bgmVol = vol.isDouble() ? vol.toDouble() : 1.0;
    l.bgmFade = jint(o, "bgmFade", 600);
    const QJsonValue duck = o.value("duck");
    l.duck = duck.isBool() ? (duck.toBool() ? 1 : 0) : -1;
    l.showEl = jstr(o, "showEl");
    l.hideEl = jstr(o, "hideEl");
    l.transition = jstr(o, "transition");
    for (const QJsonValue &cv : o.value("choices").toArray()) {
        const QJsonObject co = cv.toObject();
        GalChoice c;
        c.id = jstr(co, "id");
        c.text = jstr(co, "text");
        c.gotoScene = jstr(co, "goto");
        l.choices.append(c);
    }
    return l;
}

// ============================================================
//  场景
// ============================================================
QJsonObject sceneToJson(const GalScene &s)
{
    QJsonObject o;
    o["id"] = s.id;
    o["name"] = s.name;
    QJsonObject bg;
    bg["type"] = s.bg.type;
    bg["color"] = s.bg.color;
    bg["from"] = s.bg.from;
    bg["to"] = s.bg.to;
    bg["angle"] = s.bg.angle;
    bg["assetId"] = s.bg.assetId.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(s.bg.assetId);
    bg["fit"] = s.bg.fit;
    bg["dim"] = s.bg.dim;
    bg["blur"] = s.bg.blur;
    bg["muted"] = s.bg.muted;
    bg["loop"] = s.bg.loop;
    o["bg"] = bg;
    o["transition"] = s.transition;
    o["bgm"] = s.bgm.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(s.bgm);
    o["bgmVolume"] = s.hasBgmVolume ? QJsonValue(s.bgmVolume) : QJsonValue(QJsonValue::Null);
    o["next"] = s.next;
    o["flowX"] = s.flowX;
    o["flowY"] = s.flowY;
    QJsonArray els;
    for (const GalElement &e : s.elements)
        els.append(elementToJson(e));
    o["elements"] = els;
    QJsonArray lns;
    for (const GalLine &l : s.lines)
        lns.append(lineToJson(l));
    o["lines"] = lns;
    return o;
}

GalScene sceneFromJson(const QJsonObject &o)
{
    GalScene s;
    s.id = jstr(o, "id");
    s.name = jstr(o, "name");
    const QJsonObject bg = o.value("bg").toObject();
    if (!bg.isEmpty()) {
        s.bg.type = jstr(bg, "type", "image");
        s.bg.color = jstr(bg, "color", "#f7e9df");
        s.bg.from = jstr(bg, "from", "#ffd8b8");
        s.bg.to = jstr(bg, "to", "#8d9be8");
        s.bg.angle = jnum(bg, "angle", 160);
        s.bg.assetId = jstrOrEmpty(bg, "assetId");
        s.bg.fit = jstr(bg, "fit", "cover");
        s.bg.dim = jnum(bg, "dim", 0.04);
        s.bg.blur = jnum(bg, "blur", 0);
        s.bg.muted = jbool(bg, "muted", true);
        s.bg.loop = jbool(bg, "loop", true);
    }
    s.transition = jstr(o, "transition", "fade");
    s.bgm = jstrOrEmpty(o, "bgm");
    const QJsonValue vol = o.value("bgmVolume");
    s.hasBgmVolume = vol.isDouble();
    s.bgmVolume = vol.isDouble() ? vol.toDouble() : 1.0;
    s.next = jstr(o, "next");
    s.flowX = jnum(o, "flowX", -99999);
    s.flowY = jnum(o, "flowY", -99999);
    for (const QJsonValue &ev : o.value("elements").toArray())
        s.elements.append(elementFromJson(ev.toObject()));
    for (const QJsonValue &lv : o.value("lines").toArray())
        s.lines.append(lineFromJson(lv.toObject()));
    return s;
}

// ============================================================
//  素材 / 组件 / 工程
// ============================================================
QJsonObject assetToJson(const GalAsset &a)
{
    QJsonObject o;
    o["id"] = a.id;
    o["name"] = a.name;
    o["type"] = a.type;
    o["data"] = a.data;
    return o;
}

GalAsset assetFromJson(const QJsonObject &o)
{
    GalAsset a;
    a.id = jstr(o, "id");
    a.name = jstr(o, "name");
    a.type = jstr(o, "type", "image");
    a.data = jstr(o, "data");
    return a;
}

QJsonObject componentToJson(const GalComponent &c)
{
    QJsonObject o;
    o["id"] = c.id;
    o["name"] = c.name;
    QJsonArray els;
    for (const GalElement &e : c.elements)
        els.append(elementToJson(e));
    o["elements"] = els;
    return o;
}

GalComponent componentFromJson(const QJsonObject &o)
{
    GalComponent c;
    c.id = jstr(o, "id");
    c.name = jstr(o, "name");
    for (const QJsonValue &ev : o.value("elements").toArray())
        c.elements.append(elementFromJson(ev.toObject()));
    return c;
}

QJsonObject projectToJson(const GalProject &p)
{
    QJsonObject o;
    o["format"] = p.format;
    o["version"] = p.version;
    o["id"] = p.id;
    o["name"] = p.name;
    o["author"] = p.author;

    QJsonObject stage;
    stage["w"] = p.stageW;
    stage["h"] = p.stageH;
    o["stage"] = stage;

    o["coverAssetId"] = p.coverAssetId.isEmpty() ? QJsonValue(QJsonValue::Null)
                                                 : QJsonValue(p.coverAssetId);
    o["startSceneId"] = p.startSceneId;
    o["titleSceneId"] = p.titleSceneId;
    o["endingSceneId"] = p.endingSceneId;

    QJsonObject st;
    st["textSpeed"] = p.settings.textSpeed;
    st["accent"] = p.settings.accent;
    st["vignette"] = p.settings.vignette;
    st["showHud"] = p.settings.showHud;
    st["voice"] = p.settings.voice;
    st["bgmVolume"] = p.settings.bgmVolume;
    st["seVolume"] = p.settings.seVolume;
    st["autoDuck"] = p.settings.autoDuck;
    st["duckLevel"] = p.settings.duckLevel;
    st["duckFade"] = p.settings.duckFade;
    o["settings"] = st;

    QJsonArray trs;
    for (const GalTransition &t : p.transitions) {
        QJsonObject to;
        to["id"] = t.id;
        to["name"] = t.name;
        to["type"] = t.type;
        to["duration"] = t.duration;
        to["ease"] = t.ease;
        to["color"] = t.color;
        trs.append(to);
    }
    o["transitions"] = trs;
    o["defaultSceneTransition"] = p.defaultSceneTransition;
    o["defaultLineTransition"] = p.defaultLineTransition;
    o["defaultChapterTransition"] = p.defaultChapterTransition;

    QJsonArray comps;
    for (const GalComponent &c : p.components)
        comps.append(componentToJson(c));
    o["components"] = comps;

    QJsonArray assets;
    for (const GalAsset &a : p.assets)
        assets.append(assetToJson(a));
    o["assets"] = assets;

    QJsonArray scenes;
    for (const GalScene &s : p.scenes)
        scenes.append(sceneToJson(s));
    o["scenes"] = scenes;
    return o;
}

GalProject projectFromJson(const QJsonObject &o)
{
    GalProject p;
    p.format = jstr(o, "format", "galstudio");
    p.version = jint(o, "version", 1);
    p.id = jstr(o, "id");
    p.name = jstr(o, "name", "未命名工程");
    p.author = jstr(o, "author");
    const QJsonObject stage = o.value("stage").toObject();
    p.stageW = jint(stage, "w", 1920);
    p.stageH = jint(stage, "h", 1080);
    p.coverAssetId = jstrOrEmpty(o, "coverAssetId");
    p.startSceneId = jstr(o, "startSceneId");
    p.titleSceneId = jstr(o, "titleSceneId");
    p.endingSceneId = jstr(o, "endingSceneId");

    const QJsonObject st = o.value("settings").toObject();
    if (!st.isEmpty()) {
        p.settings.textSpeed = jnum(st, "textSpeed", 28);
        p.settings.accent = jstr(st, "accent", "#5b78ff");
        p.settings.vignette = jbool(st, "vignette", true);
        p.settings.showHud = jbool(st, "showHud", true);
        p.settings.voice = jnum(st, "voice", 0.9);
        p.settings.bgmVolume = jnum(st, "bgmVolume", 0.65);
        p.settings.seVolume = jnum(st, "seVolume", 0.8);
        p.settings.autoDuck = jbool(st, "autoDuck", true);
        p.settings.duckLevel = jnum(st, "duckLevel", 0.35);
        p.settings.duckFade = jint(st, "duckFade", 450);
    }

    for (const QJsonValue &tv : o.value("transitions").toArray()) {
        const QJsonObject to = tv.toObject();
        GalTransition t;
        t.id = jstr(to, "id");
        t.name = jstr(to, "name", "转场");
        t.type = jstr(to, "type", "fade");
        t.duration = jint(to, "duration", 450);
        t.ease = jstr(to, "ease", "ease-in-out");
        t.color = jstr(to, "color", "#000000");
        p.transitions.append(t);
    }
    p.defaultSceneTransition = jstr(o, "defaultSceneTransition", "builtin:fade");
    p.defaultLineTransition = jstr(o, "defaultLineTransition", "builtin:none");
    p.defaultChapterTransition = jstr(o, "defaultChapterTransition", "builtin:fade");

    for (const QJsonValue &cv : o.value("components").toArray())
        p.components.append(componentFromJson(cv.toObject()));
    const QJsonValue assetsVal = o.value("assets");
    if (assetsVal.isArray()) {
        for (const QJsonValue &av : assetsVal.toArray())
            p.assets.append(assetFromJson(av.toObject()));
    } else if (assetsVal.isObject()) {
        // 兼容旧版工程的 { "as_xxx": { ... } } 结构
        const QJsonObject assetsObj = assetsVal.toObject();
        for (auto it = assetsObj.constBegin(); it != assetsObj.constEnd(); ++it) {
            GalAsset a = assetFromJson(it.value().toObject());
            if (a.id.isEmpty())
                a.id = it.key();
            p.assets.append(a);
        }
    }
    const QJsonValue scenesVal = o.value("scenes");
    if (scenesVal.isArray()) {
        for (const QJsonValue &sv : scenesVal.toArray())
            p.scenes.append(sceneFromJson(sv.toObject()));
    } else if (scenesVal.isObject()) {
        const QJsonObject scenesObj = scenesVal.toObject();
        for (auto it = scenesObj.constBegin(); it != scenesObj.constEnd(); ++it) {
            GalScene s = sceneFromJson(it.value().toObject());
            if (s.id.isEmpty())
                s.id = it.key();
            p.scenes.append(s);
        }
    }
    return p;
}

QByteArray projectToBytes(const GalProject &p)
{
    return QJsonDocument(projectToJson(p)).toJson(QJsonDocument::Indented);
}

bool projectFromBytes(const QByteArray &bytes, GalProject &out, QString *error)
{
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError) {
        if (error)
            *error = QStringLiteral("JSON 解析失败：%1（位置 %2）").arg(err.errorString()).arg(err.offset);
        return false;
    }
    if (!doc.isObject()) {
        if (error)
            *error = QStringLiteral("工程文件格式不正确：根节点不是对象");
        return false;
    }
    out = projectFromJson(doc.object());
    out.ensureIds();
    return true;
}

bool projectLoad(const QString &path, GalProject &out, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开文件：%1").arg(f.errorString());
        return false;
    }
    return projectFromBytes(f.readAll(), out, error);
}

bool projectSave(const QString &path, const GalProject &p, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("无法写入文件：%1").arg(f.errorString());
        return false;
    }
    const QByteArray bytes = projectToBytes(p);
    if (f.write(bytes) != bytes.size()) {
        if (error)
            *error = QStringLiteral("写入不完整：%1").arg(f.errorString());
        return false;
    }
    f.close();
    return true;
}

// ============================================================
//  GalProject 查询与维护
// ============================================================
QString GalProject::newId(const QString &prefix)
{
    static const char *alphabet = "0123456789abcdefghijklmnopqrstuvwxyz";
    QString s = prefix;
    for (int i = 0; i < 9; ++i)
        s += QLatin1Char(alphabet[QRandomGenerator::global()->bounded(36)]);
    return s;
}

GalScene *GalProject::scene(const QString &id)
{
    for (GalScene &s : scenes)
        if (s.id == id)
            return &s;
    return nullptr;
}

const GalScene *GalProject::scene(const QString &id) const
{
    for (const GalScene &s : scenes)
        if (s.id == id)
            return &s;
    return nullptr;
}

GalAsset *GalProject::asset(const QString &id)
{
    for (GalAsset &a : assets)
        if (a.id == id)
            return &a;
    return nullptr;
}

const GalAsset *GalProject::asset(const QString &id) const
{
    for (const GalAsset &a : assets)
        if (a.id == id)
            return &a;
    return nullptr;
}

GalElement *GalProject::element(const QString &sceneId, const QString &elementId)
{
    GalScene *s = scene(sceneId);
    if (!s)
        return nullptr;
    for (GalElement &e : s->elements)
        if (e.id == elementId)
            return &e;
    return nullptr;
}

QVector<GalElement *> GalProject::elementsOf(GalScene &sc)
{
    QVector<GalElement *> out;
    out.reserve(sc.elements.size());
    for (GalElement &e : sc.elements)
        out.append(&e);
    return out;
}

int GalProject::sceneIndex(const QString &id) const
{
    for (int i = 0; i < scenes.size(); ++i)
        if (scenes[i].id == id)
            return i;
    return -1;
}

QString GalProject::uniqueSceneName(const QString &base) const
{
    QSet<QString> used;
    for (const GalScene &s : scenes)
        used.insert(s.name);
    if (!used.contains(base))
        return base;
    for (int i = 2; i < 999; ++i) {
        const QString cand = QStringLiteral("%1 %2").arg(base).arg(i);
        if (!used.contains(cand))
            return cand;
    }
    return base;
}

void GalProject::ensureIds()
{
    if (id.isEmpty())
        id = newId("pj_");
    if (scenes.isEmpty()) {
        GalScene s;
        s.id = newId("sc_");
        s.name = QStringLiteral("场景 1");
        scenes.append(s);
    }
    QSet<QString> ids;
    for (GalScene &s : scenes) {
        if (s.id.isEmpty() || ids.contains(s.id))
            s.id = newId("sc_");
        ids.insert(s.id);
        for (GalElement &e : s.elements) {
            if (e.id.isEmpty() || ids.contains(e.id))
                e.id = newId("el_");
            ids.insert(e.id);
        }
        for (GalLine &l : s.lines) {
            if (l.id.isEmpty() || ids.contains(l.id))
                l.id = newId("ln_");
            ids.insert(l.id);
            for (GalChoice &c : l.choices) {
                if (c.id.isEmpty() || ids.contains(c.id))
                    c.id = newId("ch_");
                ids.insert(c.id);
            }
        }
    }
    for (GalAsset &a : assets) {
        if (a.id.isEmpty() || ids.contains(a.id))
            a.id = newId("as_");
        ids.insert(a.id);
    }
    for (GalComponent &c : components) {
        if (c.id.isEmpty() || ids.contains(c.id))
            c.id = newId("cp_");
        ids.insert(c.id);
        for (GalElement &e : c.elements) {
            if (e.id.isEmpty())
                e.id = newId("el_");
        }
    }
    for (GalTransition &t : transitions) {
        if (t.id.isEmpty() || ids.contains(t.id))
            t.id = newId("tr_");
        ids.insert(t.id);
    }
    if (titleSceneId.isEmpty() || !scene(titleSceneId))
        titleSceneId = scenes.first().id;
    if (startSceneId.isEmpty() || !scene(startSceneId))
        startSceneId = scenes.first().id;
    if (!endingSceneId.isEmpty() && !scene(endingSceneId))
        endingSceneId.clear();
    if (!coverAssetId.isEmpty() && !asset(coverAssetId))
        coverAssetId.clear();
}

// ============================================================
//  转场
// ============================================================
QString transitionDisplayType(const QString &type)
{
    if (type == "fade")
        return QStringLiteral("淡入淡出");
    if (type == "dissolve")
        return QStringLiteral("溶解");
    if (type == "slideLeft")
        return QStringLiteral("向左滑动");
    if (type == "slideRight")
        return QStringLiteral("向右滑动");
    if (type == "slideUp")
        return QStringLiteral("向上滑动");
    if (type == "slideDown")
        return QStringLiteral("向下滑动");
    if (type == "zoomIn")
        return QStringLiteral("放大切入");
    if (type == "zoomOut")
        return QStringLiteral("缩小切入");
    if (type == "circle")
        return QStringLiteral("圆形展开");
    if (type == "wipeLeft")
        return QStringLiteral("左擦除");
    if (type == "wipeRight")
        return QStringLiteral("右擦除");
    return QStringLiteral("无");
}

QVector<GalTransition> builtinTransitions()
{
    const QStringList types = {"none",      "fade",       "dissolve",  "slideLeft",
                               "slideRight", "slideUp",    "slideDown", "zoomIn",
                               "zoomOut",   "circle",     "wipeLeft",  "wipeRight"};
    QVector<GalTransition> out;
    for (const QString &type : types) {
        GalTransition t;
        t.id = QStringLiteral("builtin:") + type;
        t.type = type;
        t.name = transitionDisplayType(type);
        t.duration = type == "none" ? 0 : 450;
        out.append(t);
    }
    return out;
}

GalTransitionSpec resolveTransition(const GalProject &p, const QString &ref)
{
    GalTransitionSpec spec;
    if (ref.isEmpty() || ref == "none" || ref == "builtin:none")
        return spec;
    QString type = ref;
    if (ref.startsWith(QLatin1String("builtin:")))
        type = ref.mid(8);
    else if (ref == "fade") {
        type = "fade";
    } else {
        for (const GalTransition &t : p.transitions) {
            if (t.id == ref) {
                spec.type = t.type;
                spec.duration = qMax(0, t.duration);
                spec.ease = t.ease;
                spec.color = QColor(t.color);
                spec.name = t.name;
                return spec;
            }
        }
        // 未知引用：按内置类型名处理
    }
    if (type == "none")
        return spec;
    spec.type = type;
    spec.duration = 450;
    spec.name = transitionDisplayType(type);
    return spec;
}

// ============================================================
//  素材数据
// ============================================================
QString assetDataUrlFromFile(const QString &path, const QString &type)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    const QByteArray bytes = f.readAll();
    const QFileInfo fi(path);
    QString mime;
    const QString suffix = fi.suffix().toLower();
    if (type == "image") {
        if (suffix == "png")
            mime = "image/png";
        else if (suffix == "gif")
            mime = "image/gif";
        else if (suffix == "webp")
            mime = "image/webp";
        else if (suffix == "bmp")
            mime = "image/bmp";
        else
            mime = "image/jpeg";
    } else if (type == "audio") {
        if (suffix == "wav")
            mime = "audio/wav";
        else if (suffix == "ogg" || suffix == "oga")
            mime = "audio/ogg";
        else if (suffix == "flac")
            mime = "audio/flac";
        else if (suffix == "m4a" || suffix == "aac")
            mime = "audio/mp4";
        else
            mime = "audio/mpeg";
    } else if (type == "video") {
        if (suffix == "webm")
            mime = "video/webm";
        else if (suffix == "mov")
            mime = "video/quicktime";
        else
            mime = "video/mp4";
    } else if (type == "font") {
        if (suffix == "otf")
            mime = "font/otf";
        else
            mime = "font/ttf";
    } else {
        mime = "application/octet-stream";
    }
    return QStringLiteral("data:%1;base64,%2")
        .arg(mime, QString::fromLatin1(bytes.toBase64()));
}

QByteArray assetBytes(const GalAsset &a)
{
    const int comma = a.data.indexOf(QLatin1Char(','));
    if (comma < 0)
        return QByteArray();
    return QByteArray::fromBase64(a.data.mid(comma + 1).toLatin1());
}

QString assetMime(const GalAsset &a)
{
    // data:image/png;base64,....
    if (!a.data.startsWith(QLatin1String("data:")))
        return QString();
    const int semi = a.data.indexOf(QLatin1Char(';'));
    if (semi < 0)
        return QString();
    return a.data.mid(5, semi - 5);
}

QString assetExtension(const GalAsset &a)
{
    const QString mime = assetMime(a).toLower();
    if (mime.contains("png"))
        return "png";
    if (mime.contains("gif"))
        return "gif";
    if (mime.contains("webp"))
        return "webp";
    if (mime.contains("bmp"))
        return "bmp";
    if (mime.contains("jpeg") || mime.contains("jpg"))
        return "jpg";
    if (mime.contains("wav"))
        return "wav";
    if (mime.contains("ogg"))
        return "ogg";
    if (mime.contains("flac"))
        return "flac";
    if (mime.contains("mp4") || mime.contains("m4a") || mime.contains("aac"))
        return "m4a";
    if (mime.contains("audio/mpeg"))
        return "mp3";
    if (mime.contains("webm"))
        return "webm";
    if (mime.contains("quicktime"))
        return "mov";
    if (mime.startsWith("video/"))
        return "mp4";
    if (mime.contains("otf"))
        return "otf";
    if (mime.contains("ttf"))
        return "ttf";
    return "bin";
}

bool assetIsImage(const GalAsset &a)
{
    return a.type == "image" || assetMime(a).startsWith(QLatin1String("image/"));
}

bool assetIsAudio(const GalAsset &a)
{
    return a.type == "audio" || assetMime(a).startsWith(QLatin1String("audio/"));
}

bool assetIsVideo(const GalAsset &a)
{
    return a.type == "video" || assetMime(a).startsWith(QLatin1String("video/"));
}
