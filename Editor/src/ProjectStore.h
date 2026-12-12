#pragma once

#include "Model.h"

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QPixmap>
#include <QString>

// 管理当前工程、撤销栈、素材缓存、媒体临时文件
class ProjectStore : public QObject
{
    Q_OBJECT
public:
    explicit ProjectStore(QObject *parent = nullptr);

    GalProject project;
    QString filePath;
    bool modified = false;

    void reset(const GalProject &p, const QString &path = QString());
    bool loadFile(const QString &path, QString *error = nullptr);
    bool saveFile(const QString &path, QString *error = nullptr);
    void markModified();

    // 撤销 / 重做（快照式）
    void pushUndo();
    bool undo();
    bool redo();
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

    // 素材
    QString importAssetFile(const QString &path, const QString &typeHint = QString());
    QString addAsset(const QString &name, const QString &type, const QString &dataUrl);
    void removeAsset(const QString &assetId);
    void replaceAssetData(const QString &assetId, const QByteArray &bytes, const QString &mime,
                          const QString &newName = QString());
    QImage image(const QString &assetId);           // 解码并缓存
    QPixmap thumbnail(const QString &assetId, int size);
    QString mediaPath(const QString &assetId);      // 音频/视频导出到缓存目录
    QString fontFamily(const QString &assetId);     // 注册字体并返回字体族名
    QImage videoPoster(const QString &assetId);     // 视频首帧（异步抓取，可能暂为空）
    void setVideoPoster(const QString &assetId, const QImage &image);
    bool hasVideoPoster(const QString &assetId) const { return m_posters.contains(assetId); }

    QString cacheDir() const;
    void invalidateAsset(const QString &assetId);

    // 默认工程
    static GalProject createDefaultProject();

signals:
    void projectReloaded();   // 整体替换（打开/新建/撤销）
    void sceneListChanged();
    void assetsChanged();
    void modifiedChanged(bool modified);

private:
    void ensureFontLoaded(const QString &assetId);

    QVector<QByteArray> m_undo;
    QVector<QByteArray> m_redo;
    QHash<QString, QImage> m_images;
    QHash<QString, QPixmap> m_thumbs;
    QHash<QString, QString> m_media;
    QHash<QString, QString> m_fonts;
    QHash<QString, QImage> m_posters;
};
