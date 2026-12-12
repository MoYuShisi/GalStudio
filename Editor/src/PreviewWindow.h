#pragma once

#include "Model.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QVector>

class ProjectStore;
class QMediaPlayer;
class QAudioOutput;
class QVideoSink;
class QTimer;

// 游戏预览：完整播放场景、台词打字、分支、动画、音频、视频
class PreviewWindow : public QDialog
{
    Q_OBJECT
public:
    explicit PreviewWindow(ProjectStore *store, const QString &startSceneId,
                           QWidget *parent = nullptr);

public slots:
    void startPreview();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void loadScene(const QString &sceneId);
    void navigateScene(const QString &sceneId);
    void beginLineTransition(int nextIndex);
    void advance();
    void applyLine();
    void setupVideo();
    void stopVideo();
    void executeAction(const GalAction &action);
    void tick();
    void updateLayout();
    double elementOffset(const GalElement &e, const QString &prop, qint64 now) const;
    double elementScale(const GalElement &e, qint64 now) const;
    double elementOpacity(const GalElement &e, qint64 now) const;
    double elementRotation(const GalElement &e, qint64 now) const;
    bool isVisible(const QString &id) const;
    void showElements(const QString &ids);
    void hideElements(const QString &ids);
    QString dialogueText() const;

    ProjectStore *m_store;
    QString m_sceneId;
    QString m_initialScene;
    int m_lineIndex = -1;
    bool m_finished = false;

    double m_scale = 1.0;
    double m_offsetX = 0, m_offsetY = 0;

    QTimer *m_timer = nullptr;
    QElapsedTimer m_clock;
    qint64 m_sceneStart = 0;

    // 转场
    GalTransitionSpec m_transition;
    bool m_transitioning = false;
    bool m_transitionApplied = false;
    qint64 m_transitionStart = 0;
    QString m_pendingScene;
    int m_pendingLine = -1;

    QHash<QString, bool> m_visible;
    QHash<QString, qint64> m_shownAt;
    QHash<QString, qint64> m_hidingSince;

    double m_revealed = 0;
    QVector<QRectF> m_choiceRects; // 视图坐标
    QVector<QString> m_choiceTargets;

    QMediaPlayer *m_bgm = nullptr;
    QAudioOutput *m_bgmAudio = nullptr;
    QMediaPlayer *m_voice = nullptr;
    QAudioOutput *m_voiceAudio = nullptr;
    QMediaPlayer *m_sfx = nullptr;
    QAudioOutput *m_sfxAudio = nullptr;

    QMediaPlayer *m_video = nullptr;
    QVideoSink *m_videoSink = nullptr;
    QString m_videoAsset;
    QHash<QString, QImage> m_frames;

    double m_bgmBase = 0.7;
    double m_bgmCurrent = 0.0;
    double m_bgmTarget = 0.0;
    QString m_currentBgm;
};
