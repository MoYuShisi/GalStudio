#pragma once

#include "Model.h"

#include <QListWidget>
#include <QWidget>

class ProjectStore;
class QTableWidget;
class QTableWidgetItem;
class QListWidget;
class QLabel;
class QMediaPlayer;
class QAudioOutput;

// 场景列表
class ScenesPanel : public QWidget
{
    Q_OBJECT
public:
    explicit ScenesPanel(ProjectStore *store, QWidget *parent = nullptr);
    void refresh();
    void setCurrentScene(const QString &id);
    QString currentSceneId() const;

signals:
    void sceneActivated(const QString &id);
    void sceneSettingsRequested(const QString &id);
    void sceneListModified();

private:
    ProjectStore *m_store;
    QListWidget *m_list;
    bool m_filling = false;
};

// 素材库（可拖拽到画布）
class AssetListWidget : public QListWidget
{
    Q_OBJECT
public:
    explicit AssetListWidget(QWidget *parent = nullptr);

protected:
    QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override;
};

class AssetsPanel : public QWidget
{
    Q_OBJECT
public:
    explicit AssetsPanel(ProjectStore *store, QWidget *parent = nullptr);
    void refresh();
    QString selectedAsset() const;

signals:
    void assetActivated(const QString &assetId);
    void requestImageEdit(const QString &assetId);
    void assetsModified();

private:
    void importFiles(const QString &typeHint);
    void deleteSelected();
    void renameSelected();
    void setCover();

    ProjectStore *m_store;
    AssetListWidget *m_list;
    bool m_filling = false;
};

// 图层
class LayersPanel : public QWidget
{
    Q_OBJECT
public:
    explicit LayersPanel(ProjectStore *store, QWidget *parent = nullptr);
    void setScene(const QString &sceneId);
    void setSelection(const QVector<QString> &ids);
    void refresh();

signals:
    void selectionChanged(const QVector<QString> &ids);
    void layersModified();

private:
    void onItemChanged(QTableWidgetItem *item);
    void moveSelection(int mode); // 0 顶层 1 上移 2 下移 3 底层
    void reorderRows(int fromRow, int toRow);

    ProjectStore *m_store;
    QString m_sceneId;
    QTableWidget *m_table;
    bool m_filling = false;
};

// 剧情 / 台词
class StoryPanel : public QWidget
{
    Q_OBJECT
public:
    explicit StoryPanel(ProjectStore *store, QWidget *parent = nullptr);
    void setScene(const QString &sceneId);
    void refresh();
    int currentLine() const;
    void selectLine(int index);

signals:
    void linesModified();
    void requestTts(int lineIndex);
    void requestLineDetail(int lineIndex);
    void lineSelected(int lineIndex);
    void sceneJumpRequested(const QString &sceneId);

private:
    void onCellChanged(int row, int col);
    void onCellDoubleClicked(int row, int col);
    void addLine();
    void removeLine();
    void moveLine(int delta);
    void playAsset(const QString &assetId);
    void updateRow(int row);

    ProjectStore *m_store;
    QString m_sceneId;
    QTableWidget *m_table;
    QLabel *m_hint;
    bool m_filling = false;
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audio = nullptr;
    QString m_playingAsset;
};
