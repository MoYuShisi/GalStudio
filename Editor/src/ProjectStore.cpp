#include "ProjectStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>

namespace {
const int kUndoLimit = 40;
}

ProjectStore::ProjectStore(QObject *parent)
    : QObject(parent)
{
}

QString ProjectStore::cacheDir() const
{
    const QString dir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cache"));
    QDir().mkpath(dir);
    return dir;
}

void ProjectStore::reset(const GalProject &p, const QString &path)
{
    project = p;
    project.ensureIds();
    filePath = path;
    modified = false;
    m_undo.clear();
    m_redo.clear();
    m_images.clear();
    m_thumbs.clear();
    m_media.clear();
    m_fonts.clear();
    m_posters.clear();
    for (const GalAsset &a : project.assets) {
        if (a.type == "font")
            ensureFontLoaded(a.id);
    }
    emit projectReloaded();
    emit sceneListChanged();
    emit assetsChanged();
    emit modifiedChanged(false);
}

bool ProjectStore::loadFile(const QString &path, QString *error)
{
    GalProject p;
    if (!projectLoad(path, p, error))
        return false;
    reset(p, path);
    return true;
}

bool ProjectStore::saveFile(const QString &path, QString *error)
{
    if (!projectSave(path, project, error))
        return false;
    filePath = path;
    modified = false;
    emit modifiedChanged(false);
    return true;
}

void ProjectStore::markModified()
{
    if (!modified) {
        modified = true;
        emit modifiedChanged(true);
    }
}

void ProjectStore::pushUndo()
{
    const QByteArray bytes = qCompress(QJsonDocument(projectToJson(project)).toJson(QJsonDocument::Compact), 6);
    m_undo.append(bytes);
    while (m_undo.size() > kUndoLimit)
        m_undo.removeFirst();
    m_redo.clear();
}

bool ProjectStore::undo()
{
    if (m_undo.isEmpty())
        return false;
    const QByteArray current = qCompress(QJsonDocument(projectToJson(project)).toJson(QJsonDocument::Compact), 6);
    m_redo.append(current);
    const QByteArray bytes = m_undo.takeLast();
    GalProject p;
    QString err;
    if (!projectFromBytes(qUncompress(bytes), p, &err))
        return false;
    project = p;
    m_images.clear();
    m_thumbs.clear();
    m_media.clear();
    m_posters.clear();
    modified = true;
    emit projectReloaded();
    emit sceneListChanged();
    emit assetsChanged();
    emit modifiedChanged(true);
    return true;
}

bool ProjectStore::redo()
{
    if (m_redo.isEmpty())
        return false;
    const QByteArray current = qCompress(QJsonDocument(projectToJson(project)).toJson(QJsonDocument::Compact), 6);
    m_undo.append(current);
    const QByteArray bytes = m_redo.takeLast();
    GalProject p;
    QString err;
    if (!projectFromBytes(qUncompress(bytes), p, &err))
        return false;
    project = p;
    m_images.clear();
    m_thumbs.clear();
    m_media.clear();
    m_posters.clear();
    modified = true;
    emit projectReloaded();
    emit sceneListChanged();
    emit assetsChanged();
    emit modifiedChanged(true);
    return true;
}

QString ProjectStore::importAssetFile(const QString &path, const QString &typeHint)
{
    const QFileInfo fi(path);
    if (!fi.exists())
        return QString();
    const QString suffix = fi.suffix().toLower();
    QString type = typeHint;
    if (type.isEmpty()) {
        static const QStringList imageExt = {"png", "jpg", "jpeg", "gif", "webp", "bmp"};
        static const QStringList audioExt = {"mp3", "wav", "ogg", "oga", "flac", "m4a", "aac"};
        static const QStringList videoExt = {"mp4", "webm", "mov", "mkv"};
        static const QStringList fontExt = {"ttf", "otf"};
        if (imageExt.contains(suffix))
            type = "image";
        else if (audioExt.contains(suffix))
            type = "audio";
        else if (videoExt.contains(suffix))
            type = "video";
        else if (fontExt.contains(suffix))
            type = "font";
        else
            return QString();
    }
    const QString data = assetDataUrlFromFile(path, type);
    if (data.isEmpty())
        return QString();
    const QString id = addAsset(fi.fileName(), type, data);
    if (type == "font")
        ensureFontLoaded(id);
    return id;
}

QString ProjectStore::addAsset(const QString &name, const QString &type, const QString &dataUrl)
{
    GalAsset a;
    a.id = GalProject::newId("as_");
    QString base = name;
    if (base.isEmpty())
        base = QStringLiteral("素材");
    // 名称去重
    QHash<QString, int> used;
    for (const GalAsset &x : project.assets)
        used[x.name] = 1;
    if (used.contains(base)) {
        const QFileInfo fi(base);
        const QString stem = fi.completeBaseName();
        const QString ext = fi.suffix().isEmpty() ? QString() : QStringLiteral(".") + fi.suffix();
        for (int i = 2; i < 999; ++i) {
            const QString cand = QStringLiteral("%1 %2%3").arg(stem).arg(i).arg(ext);
            if (!used.contains(cand)) {
                base = cand;
                break;
            }
        }
    }
    a.name = base;
    a.type = type;
    a.data = dataUrl;
    project.assets.append(a);
    emit assetsChanged();
    markModified();
    return a.id;
}

void ProjectStore::removeAsset(const QString &assetId)
{
    for (int i = 0; i < project.assets.size(); ++i) {
        if (project.assets[i].id == assetId) {
            project.assets.removeAt(i);
            break;
        }
    }
    // 清理引用
    for (GalScene &s : project.scenes) {
        if (s.bg.assetId == assetId)
            s.bg.assetId.clear();
        if (s.bgm == assetId)
            s.bgm.clear();
        for (GalElement &e : s.elements) {
            if (e.assetId == assetId)
                e.assetId.clear();
            if (e.action.assetId == assetId)
                e.action.assetId.clear();
        }
        for (GalLine &l : s.lines) {
            if (l.voice == assetId)
                l.voice.clear();
            if (l.sfx == assetId)
                l.sfx.clear();
            if (l.bgm == assetId)
                l.bgm.clear();
        }
    }
    if (project.coverAssetId == assetId)
        project.coverAssetId.clear();
    invalidateAsset(assetId);
    emit assetsChanged();
    markModified();
}

void ProjectStore::replaceAssetData(const QString &assetId, const QByteArray &bytes,
                                    const QString &mime, const QString &newName)
{
    GalAsset *a = project.asset(assetId);
    if (!a)
        return;
    a->data = QStringLiteral("data:%1;base64,%2")
                  .arg(mime, QString::fromLatin1(bytes.toBase64()));
    if (!newName.isEmpty())
        a->name = newName;
    invalidateAsset(assetId);
    emit assetsChanged();
    markModified();
}

void ProjectStore::invalidateAsset(const QString &assetId)
{
    m_images.remove(assetId);
    m_thumbs.remove(assetId);
    m_media.remove(assetId);
    m_posters.remove(assetId);
}

QImage ProjectStore::image(const QString &assetId)
{
    if (m_images.contains(assetId))
        return m_images.value(assetId);
    const GalAsset *a = project.asset(assetId);
    if (!a)
        return QImage();
    QImage img;
    img.loadFromData(assetBytes(*a));
    m_images.insert(assetId, img);
    return img;
}

QPixmap ProjectStore::thumbnail(const QString &assetId, int size)
{
    const QString key = QStringLiteral("%1@%2").arg(assetId).arg(size);
    if (m_thumbs.contains(key))
        return m_thumbs.value(key);
    const QImage img = image(assetId);
    if (img.isNull())
        return QPixmap();
    const QPixmap pm = QPixmap::fromImage(
        img.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    m_thumbs.insert(key, pm);
    return pm;
}

QString ProjectStore::mediaPath(const QString &assetId)
{
    if (m_media.contains(assetId))
        return m_media.value(assetId);
    const GalAsset *a = project.asset(assetId);
    if (!a)
        return QString();
    const QByteArray bytes = assetBytes(*a);
    if (bytes.isEmpty())
        return QString();
    const QString dir = QDir(cacheDir()).filePath(QStringLiteral("media"));
    QDir().mkpath(dir);
    const QString path = QDir(dir).filePath(assetId + QLatin1Char('.') + assetExtension(*a));
    QFile f(path);
    if (!f.exists() || f.size() != bytes.size()) {
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return QString();
        f.write(bytes);
        f.close();
    }
    m_media.insert(assetId, path);
    return path;
}

void ProjectStore::ensureFontLoaded(const QString &assetId)
{
    if (m_fonts.contains(assetId))
        return;
    const GalAsset *a = project.asset(assetId);
    if (!a)
        return;
    const QByteArray bytes = assetBytes(*a);
    if (bytes.isEmpty())
        return;
    const QString dir = QDir(cacheDir()).filePath(QStringLiteral("fonts"));
    QDir().mkpath(dir);
    const QString path = QDir(dir).filePath(assetId + QLatin1Char('.') + assetExtension(*a));
    QFile f(path);
    if (!f.exists()) {
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return;
        f.write(bytes);
        f.close();
    }
    const int id = QFontDatabase::addApplicationFont(path);
    if (id >= 0) {
        const QStringList families = QFontDatabase::applicationFontFamilies(id);
        if (!families.isEmpty())
            m_fonts.insert(assetId, families.first());
    }
}

QString ProjectStore::fontFamily(const QString &assetId)
{
    ensureFontLoaded(assetId);
    return m_fonts.value(assetId);
}

QImage ProjectStore::videoPoster(const QString &assetId)
{
    return m_posters.value(assetId);
}

void ProjectStore::setVideoPoster(const QString &assetId, const QImage &image)
{
    m_posters.insert(assetId, image);
}

GalProject ProjectStore::createDefaultProject()
{
    GalProject p;
    p.ensureIds();
    p.name = QStringLiteral("未命名工程");

    GalScene title;
    title.id = GalProject::newId("sc_");
    title.name = QStringLiteral("标题画面");
    title.bg.type = "gradient";
    title.bg.from = "#1b2438";
    title.bg.to = "#0d1120";
    title.bg.angle = 160;

    GalElement t;
    t.id = GalProject::newId("el_");
    t.type = "text";
    t.name = QStringLiteral("主标题");
    t.x = 560;
    t.y = 360;
    t.w = 800;
    t.h = 120;
    t.text = QStringLiteral("未命名物语");
    t.fontSize = 84;
    t.weight = 700;
    t.color = "#f2f4ff";
    t.align = "center";
    t.fillType = "none";
    title.elements.append(t);

    GalElement btnBg;
    btnBg.id = GalProject::newId("el_");
    btnBg.type = "shape";
    btnBg.name = QStringLiteral("开始按钮");
    btnBg.x = 810;
    btnBg.y = 620;
    btnBg.w = 300;
    btnBg.h = 68;
    btnBg.radius = 6;
    btnBg.fill = "#2d8ceb";
    btnBg.strokeWidth = 0;
    btnBg.action.type = "start";
    title.elements.append(btnBg);

    GalElement btnText;
    btnText.id = GalProject::newId("el_");
    btnText.type = "text";
    btnText.name = QStringLiteral("开始文字");
    btnText.x = 810;
    btnText.y = 620;
    btnText.w = 300;
    btnText.h = 68;
    btnText.text = QStringLiteral("开始游戏");
    btnText.fontSize = 28;
    btnText.weight = 600;
    btnText.color = "#ffffff";
    btnText.align = "center";
    btnText.fillType = "none";
    btnText.action.type = "start";
    title.elements.append(btnText);

    GalScene s1;
    s1.id = GalProject::newId("sc_");
    s1.name = QStringLiteral("场景 1");
    s1.bg.type = "color";
    s1.bg.color = "#101018";

    GalElement d;
    d.id = GalProject::newId("el_");
    d.type = "dialogue";
    d.name = QStringLiteral("台词");
    d.x = 210;
    d.y = 840;
    d.w = 1500;
    d.h = 190;
    d.radius = 8;
    d.fill = "#14141cf0";
    d.stroke = "#3a3a4a";
    d.strokeWidth = 1;
    d.text = QStringLiteral("……");
    d.color = "#e8e8f0";
    d.fontSize = 34;
    d.lineHeight = 1.7;
    d.bind = "dialogue";
    s1.elements.append(d);

    GalLine l;
    l.id = GalProject::newId("ln_");
    l.text = QStringLiteral("第一句台词。在下方剧情栏编辑。");
    s1.lines.append(l);

    p.scenes.append(title);
    p.scenes.append(s1);
    p.titleSceneId = title.id;
    p.startSceneId = s1.id;

    GalTransition tBlack;
    tBlack.id = GalProject::newId("tr_");
    tBlack.name = QStringLiteral("黑场淡入");
    tBlack.type = "fade";
    tBlack.duration = 500;
    p.transitions.append(tBlack);

    GalTransition tWhite;
    tWhite.id = GalProject::newId("tr_");
    tWhite.name = QStringLiteral("白闪");
    tWhite.type = "fade";
    tWhite.duration = 260;
    tWhite.color = "#ffffff";
    p.transitions.append(tWhite);

    GalTransition tCircle;
    tCircle.id = GalProject::newId("tr_");
    tCircle.name = QStringLiteral("圆形展开");
    tCircle.type = "circle";
    tCircle.duration = 600;
    p.transitions.append(tCircle);

    p.defaultSceneTransition = "builtin:fade";
    p.defaultLineTransition = "builtin:none";
    p.defaultChapterTransition = "builtin:fade";
    return p;
}
