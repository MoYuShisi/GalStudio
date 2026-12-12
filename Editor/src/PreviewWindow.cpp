#include "PreviewWindow.h"

#include "Canvas.h"
#include "ProjectStore.h"
#include "TransitionUtil.h"

#include <QAudioOutput>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMediaPlayer>
#include <QMouseEvent>
#include <QPainter>
#include <QRadialGradient>
#include <QScreen>
#include <QTimer>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoSink>

#include <algorithm>
#include <cmath>

namespace {

double easeValue(const QString &ease, double t)
{
    t = qBound(0.0, t, 1.0);
    if (ease == QLatin1String("linear"))
        return t;
    if (ease == QLatin1String("ease-in"))
        return t * t;
    if (ease == QLatin1String("ease-in-out"))
        return t < 0.5 ? 2 * t * t : 1 - std::pow(-2 * t + 2, 2) / 2.0;
    return 1 - (1 - t) * (1 - t); // ease-out
}

double sampleKeys(const QVector<GalKey> &keys, double t, const QString &ease)
{
    if (keys.isEmpty())
        return 0.0;
    QVector<GalKey> sorted = keys;
    std::sort(sorted.begin(), sorted.end(),
              [](const GalKey &a, const GalKey &b) { return a.t < b.t; });
    if (t <= sorted.first().t)
        return sorted.first().v;
    if (t >= sorted.last().t)
        return sorted.last().v;
    for (int i = 1; i < sorted.size(); ++i) {
        if (t <= sorted[i].t) {
            const GalKey &a = sorted[i - 1];
            const GalKey &b = sorted[i];
            const double span = qMax(0.0001, b.t - a.t);
            const double local = easeValue(ease, (t - a.t) / span);
            return a.v + (b.v - a.v) * local;
        }
    }
    return sorted.last().v;
}

struct AnimValues {
    double dx = 0, dy = 0, scale = 1, rot = 0, opacity = 1;
};

AnimValues computeAnim(const GalElement &e, qint64 now, qint64 shownAt, qint64 hidingSince)
{
    AnimValues out;
    const bool hiding = hidingSince >= 0;
    if (!hiding && e.anim == QLatin1String("none") && e.animCfg.keys.isEmpty())
        return out;
    if (hiding && e.animOut == QLatin1String("none"))
        return out;

    const int duration = e.animCfg.duration > 0 ? e.animCfg.duration : 700;
    qint64 elapsed = hiding ? (now - hidingSince)
                            : (now - shownAt - e.animCfg.delay);
    if (elapsed < 0)
        elapsed = 0;
    double p = 1.0;
    if (elapsed < duration) {
        p = double(elapsed) / double(duration);
    } else if (!hiding && e.animCfg.loop) {
        p = double(elapsed % duration) / double(duration);
    }
    p = qBound(0.0, p, 1.0);
    const double eased = easeValue(e.animCfg.ease, p);

    QString preset = hiding ? e.animOut : e.animCfg.preset;
    if (preset == QLatin1String("none") || preset.isEmpty())
        preset = hiding ? e.animOut : e.anim;

    const auto hasKey = [&e](const QString &prop) { return e.animCfg.keys.contains(prop); };
    Q_UNUSED(hasKey);

    if (hiding) {
        if (preset == "fadeOut") {
            out.opacity = 1.0 - eased;
        } else if (preset == "riseOut") {
            out.dy = -60.0 * eased;
            out.opacity = 1.0 - eased;
        } else if (preset == "dropOut") {
            out.dy = 60.0 * eased;
            out.opacity = 1.0 - eased;
        } else if (preset == "zoomOut") {
            out.scale = 1.0 - 0.3 * eased;
            out.opacity = 1.0 - eased;
        } else {
            out.opacity = 1.0 - eased;
        }
    } else {
        if (preset == "fadeIn") {
            out.opacity = eased;
        } else if (preset == "rise") {
            out.dy = 46.0 * (1.0 - eased);
            out.opacity = eased;
        } else if (preset == "drop") {
            out.dy = -46.0 * (1.0 - eased);
            out.opacity = eased;
        } else if (preset == "slideLeft") {
            out.dx = -220.0 * (1.0 - eased);
            out.opacity = eased;
        } else if (preset == "slideRight") {
            out.dx = 220.0 * (1.0 - eased);
            out.opacity = eased;
        } else if (preset == "zoomIn") {
            out.scale = 0.85 + 0.15 * eased;
            out.opacity = eased;
        } else if (preset == "pop") {
            out.scale = 0.6 + 0.4 * eased;
            out.opacity = eased;
        }
    }

    // 关键帧覆盖（仅入场）
    if (!hiding && e.animCfg.keys.contains("x"))
        out.dx += sampleKeys(e.animCfg.keys.value("x"), eased, "linear");
    if (!hiding && e.animCfg.keys.contains("y"))
        out.dy += sampleKeys(e.animCfg.keys.value("y"), eased, "linear");
    if (!hiding && e.animCfg.keys.contains("opacity"))
        out.opacity = sampleKeys(e.animCfg.keys.value("opacity"), eased, "linear");
    if (!hiding && e.animCfg.keys.contains("scale"))
        out.scale = sampleKeys(e.animCfg.keys.value("scale"), eased, "linear");
    if (!hiding && e.animCfg.keys.contains("rotation"))
        out.rot = sampleKeys(e.animCfg.keys.value("rotation"), eased, "linear");
    out.opacity = qBound(0.0, out.opacity, 1.0);
    return out;
}

} // namespace

PreviewWindow::PreviewWindow(ProjectStore *store, const QString &startSceneId, QWidget *parent)
    : QDialog(parent), m_store(store), m_initialScene(startSceneId)
{
    setWindowTitle(QStringLiteral("预览 - %1").arg(store->project.name));
    setWindowFlag(Qt::Window);
    setAttribute(Qt::WA_DeleteOnClose);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setStyleSheet(QStringLiteral("background:#000000;"));

    m_bgmAudio = new QAudioOutput(this);
    m_bgm = new QMediaPlayer(this);
    m_bgm->setAudioOutput(m_bgmAudio);
    m_bgm->setLoops(QMediaPlayer::Infinite);
    m_voiceAudio = new QAudioOutput(this);
    m_voice = new QMediaPlayer(this);
    m_voice->setAudioOutput(m_voiceAudio);
    m_sfxAudio = new QAudioOutput(this);
    m_sfx = new QMediaPlayer(this);
    m_sfx->setAudioOutput(m_sfxAudio);

    m_timer = new QTimer(this);
    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, &PreviewWindow::tick);

    m_clock.start();
    // 默认按屏幕大小打开，避免预览窗过小
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        const double W = m_store->project.stageW;
        const double H = m_store->project.stageH;
        const double s = std::min((avail.width() - 60.0) / W, (avail.height() - 90.0) / H);
        setMinimumSize(640, 360);
        resize(qMax(640, int(W * s)), qMax(360, int(H * s)));
        move(avail.x() + (avail.width() - width()) / 2,
             avail.y() + (avail.height() - height()) / 2);
    }
    updateLayout();
    startPreview();
    m_timer->start();
}

void PreviewWindow::updateLayout()
{
    if (!m_store)
        return;
    const double W = m_store->project.stageW;
    const double H = m_store->project.stageH;
    if (width() <= 10 || height() <= 10) {
        QScreen *screen = QGuiApplication::primaryScreen();
        const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 720);
        const double s = std::min(avail.width() * 0.9 / W, avail.height() * 0.88 / H);
        resize(int(W * s), int(H * s));
    }
    m_scale = std::min(width() / W, height() / H);
    m_offsetX = (width() - W * m_scale) / 2.0;
    m_offsetY = (height() - H * m_scale) / 2.0;
}

void PreviewWindow::startPreview()
{
    QString start = m_initialScene;
    if (start.isEmpty() || !m_store->project.scene(start))
        start = m_store->project.titleSceneId;
    if (start.isEmpty() || !m_store->project.scene(start))
        start = m_store->project.startSceneId;
    loadScene(start);
    update();
}

void PreviewWindow::resizeEvent(QResizeEvent *)
{
    updateLayout();
}

void PreviewWindow::stopVideo()
{
    if (m_video) {
        m_video->stop();
        m_video->setSource(QUrl());
    }
    m_videoAsset.clear();
}

void PreviewWindow::setupVideo()
{
    stopVideo();
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc)
        return;
    QString assetId;
    bool loop = true;
    if (sc->bg.type == "video" && !sc->bg.assetId.isEmpty()) {
        assetId = sc->bg.assetId;
        loop = sc->bg.loop;
    }
    if (assetId.isEmpty()) {
        for (const GalElement &e : sc->elements) {
            if (e.type == "video" && !e.assetId.isEmpty() && !e.startHidden) {
                assetId = e.assetId;
                loop = e.videoLoop;
                break;
            }
        }
    }
    if (assetId.isEmpty())
        return;
    const QString path = m_store->mediaPath(assetId);
    if (path.isEmpty())
        return;
    if (!m_video) {
        m_video = new QMediaPlayer(this);
        m_videoSink = new QVideoSink(this);
        m_video->setVideoSink(m_videoSink);
        connect(m_videoSink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
            if (m_videoAsset.isEmpty())
                return;
            QImage img = frame.toImage();
            if (img.isNull())
                return;
            m_frames.insert(m_videoAsset, img);
            update();
        });
    }
    m_videoAsset = assetId;
    m_video->setSource(QUrl::fromLocalFile(path));
    m_video->setLoops(loop ? QMediaPlayer::Infinite : 1);
    m_video->play();
}

void PreviewWindow::loadScene(const QString &sceneId)
{
    GalScene *sc = m_store->project.scene(sceneId);
    if (!sc)
        return;
    m_sceneId = sceneId;
    m_lineIndex = -1;
    m_finished = false;
    m_revealed = 0;
    m_choiceRects.clear();
    m_choiceTargets.clear();
    m_sceneStart = m_clock.elapsed();

    m_visible.clear();
    m_shownAt.clear();
    m_hidingSince.clear();
    for (const GalElement &e : sc->elements) {
        m_visible.insert(e.id, !e.startHidden);
        m_shownAt.insert(e.id, m_sceneStart);
    }

    // BGM
    m_bgmBase = m_store->project.settings.bgmVolume * (sc->hasBgmVolume ? sc->bgmVolume : 1.0);
    if (!sc->bgm.isEmpty()) {
        if (m_currentBgm != sc->bgm) {
            const QString path = m_store->mediaPath(sc->bgm);
            if (!path.isEmpty()) {
                m_bgm->setSource(QUrl::fromLocalFile(path));
                m_currentBgm = sc->bgm;
                m_bgmCurrent = 0.0;
                m_bgm->play();
            }
        }
    } else {
        m_bgm->stop();
        m_currentBgm.clear();
    }
    m_bgmTarget = m_bgmBase;

    setupVideo();

    if (!sc->lines.isEmpty()) {
        m_lineIndex = 0;
        applyLine();
    }
    update();
}

// 带转场地切换场景
void PreviewWindow::navigateScene(const QString &sceneId)
{
    GalScene *target = m_store->project.scene(sceneId);
    if (!target)
        return;
    QString ref = target->transition;
    if (ref.isEmpty())
        ref = m_store->project.defaultChapterTransition;
    const GalTransitionSpec spec = resolveTransition(m_store->project, ref);
    if (spec.type == QLatin1String("none") || spec.duration <= 0) {
        loadScene(sceneId);
        return;
    }
    m_transition = spec;
    m_transitioning = true;
    m_transitionApplied = false;
    m_transitionStart = m_clock.elapsed();
    m_pendingScene = sceneId;
    m_pendingLine = -1;
    update();
}

// 句子之间的切换效果
void PreviewWindow::beginLineTransition(int nextIndex)
{
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc || nextIndex < 0 || nextIndex >= sc->lines.size())
        return;
    const QString ref = sc->lines[nextIndex].transition.isEmpty()
                            ? m_store->project.defaultLineTransition
                            : sc->lines[nextIndex].transition;
    const GalTransitionSpec spec = resolveTransition(m_store->project, ref);
    if (spec.type == QLatin1String("none") || spec.duration <= 0) {
        m_lineIndex = nextIndex;
        applyLine();
        return;
    }
    m_transition = spec;
    m_transitioning = true;
    m_transitionApplied = false;
    m_transitionStart = m_clock.elapsed();
    m_pendingLine = nextIndex;
    m_pendingScene.clear();
    update();
}

void PreviewWindow::applyLine()
{
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc || m_lineIndex < 0 || m_lineIndex >= sc->lines.size())
        return;
    const GalLine &l = sc->lines[m_lineIndex];
    if (!l.showEl.trimmed().isEmpty())
        showElements(l.showEl);
    if (!l.hideEl.trimmed().isEmpty())
        hideElements(l.hideEl);

    if (!l.sfx.isEmpty()) {
        const QString path = m_store->mediaPath(l.sfx);
        if (!path.isEmpty()) {
            m_sfx->setSource(QUrl::fromLocalFile(path));
            m_sfxAudio->setVolume(m_store->project.settings.seVolume);
            m_sfx->play();
        }
    }
    if (!l.voice.isEmpty()) {
        const QString path = m_store->mediaPath(l.voice);
        if (!path.isEmpty()) {
            m_voice->setSource(QUrl::fromLocalFile(path));
            m_voiceAudio->setVolume(m_store->project.settings.voice);
            m_voice->play();
        }
    }
    if (!l.bgm.isEmpty() && l.bgm != m_currentBgm) {
        const QString path = m_store->mediaPath(l.bgm);
        if (!path.isEmpty()) {
            m_bgm->setSource(QUrl::fromLocalFile(path));
            m_currentBgm = l.bgm;
            m_bgmCurrent = 0.0;
            m_bgmBase = m_store->project.settings.bgmVolume * (l.hasBgmVol ? l.bgmVol : 1.0);
            m_bgm->play();
        }
    } else if (l.hasBgmVol && !m_currentBgm.isEmpty()) {
        m_bgmBase = m_store->project.settings.bgmVolume * l.bgmVol;
    }
    m_revealed = 0;
    m_choiceRects.clear();
    m_choiceTargets.clear();
}

void PreviewWindow::showElements(const QString &ids)
{
    const QStringList list = ids.split(QLatin1Char(','), Qt::SkipEmptyParts);
    const qint64 now = m_clock.elapsed();
    for (const QString &raw : list) {
        const QString id = raw.trimmed();
        if (id.isEmpty())
            continue;
        m_visible.insert(id, true);
        m_shownAt.insert(id, now);
        m_hidingSince.remove(id);
    }
}

void PreviewWindow::hideElements(const QString &ids)
{
    const QStringList list = ids.split(QLatin1Char(','), Qt::SkipEmptyParts);
    const qint64 now = m_clock.elapsed();
    for (const QString &raw : list) {
        const QString id = raw.trimmed();
        if (id.isEmpty())
            continue;
        GalElement *e = m_store->project.element(m_sceneId, id);
        if (e && e->animOut != QLatin1String("none")) {
            m_hidingSince.insert(id, now);
        } else {
            m_visible.insert(id, false);
        }
    }
}

bool PreviewWindow::isVisible(const QString &id) const
{
    if (m_hidingSince.contains(id))
        return true;
    return m_visible.value(id, false);
}

QString PreviewWindow::dialogueText() const
{
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc || m_lineIndex < 0 || m_lineIndex >= sc->lines.size())
        return QString();
    const QString text = sc->lines[m_lineIndex].text;
    if (m_revealed >= text.size())
        return text;
    return text.left(int(m_revealed));
}

double PreviewWindow::elementOffset(const GalElement &e, const QString &prop, qint64 now) const
{
    const AnimValues v = computeAnim(e, now, m_shownAt.value(e.id, m_sceneStart),
                                     m_hidingSince.value(e.id, -1));
    return prop == QLatin1String("x") ? v.dx : v.dy;
}

double PreviewWindow::elementScale(const GalElement &e, qint64 now) const
{
    return computeAnim(e, now, m_shownAt.value(e.id, m_sceneStart),
                       m_hidingSince.value(e.id, -1)).scale;
}

double PreviewWindow::elementOpacity(const GalElement &e, qint64 now) const
{
    return computeAnim(e, now, m_shownAt.value(e.id, m_sceneStart),
                       m_hidingSince.value(e.id, -1)).opacity;
}

double PreviewWindow::elementRotation(const GalElement &e, qint64 now) const
{
    return computeAnim(e, now, m_shownAt.value(e.id, m_sceneStart),
                       m_hidingSince.value(e.id, -1)).rot;
}

void PreviewWindow::executeAction(const GalAction &action)
{
    if (action.type == "start" || action.type == "continue") {
        const QString id = m_store->project.startSceneId;
        if (!id.isEmpty())
            navigateScene(id);
    } else if (action.type == "goto") {
        if (!action.sceneId.isEmpty())
            navigateScene(action.sceneId);
    } else if (action.type == "url") {
        if (!action.url.isEmpty())
            QDesktopServices::openUrl(QUrl(action.url));
    } else if (action.type == "quit") {
        close();
    }
}

void PreviewWindow::tick()
{
    const qint64 now = m_clock.elapsed();
    const double dt = m_timer->interval() / 1000.0;

    if (m_transitioning) {
        const double dur = qMax(1, m_transition.duration);
        const double progress = double(now - m_transitionStart) / dur;
        if (!m_transitionApplied && progress >= 0.5) {
            m_transitionApplied = true;
            if (!m_pendingScene.isEmpty()) {
                const QString id = m_pendingScene;
                m_pendingScene.clear();
                loadScene(id);
            } else if (m_pendingLine >= 0) {
                const int line = m_pendingLine;
                m_pendingLine = -1;
                m_lineIndex = line;
                applyLine();
            }
        }
        if (progress >= 1.0) {
            m_transitioning = false;
            m_pendingScene.clear();
            m_pendingLine = -1;
        }
    }

    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!m_transitioning && sc && m_lineIndex >= 0 && m_lineIndex < sc->lines.size()) {
        const QString full = sc->lines[m_lineIndex].text;
        if (m_revealed < full.size()) {
            m_revealed += m_store->project.settings.textSpeed * dt;
            if (m_revealed > full.size())
                m_revealed = full.size();
        }
    }

    // 出场动画结束
    bool changed = false;
    for (auto it = m_hidingSince.begin(); it != m_hidingSince.end();) {
        GalElement *e = m_store->project.element(m_sceneId, it.key());
        const int dur = (e && e->animCfg.duration > 0) ? e->animCfg.duration : 700;
        if (!e || now - it.value() > dur) {
            m_visible.insert(it.key(), false);
            it = m_hidingSince.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    Q_UNUSED(changed);

    // BGM 音量闪避与渐变
    const bool voicePlaying = m_voice->playbackState() == QMediaPlayer::PlayingState;
    const bool duck = m_store->project.settings.autoDuck && voicePlaying;
    const double target = duck ? m_bgmBase * m_store->project.settings.duckLevel : m_bgmBase;
    m_bgmTarget = target;
    const double fadeSec = qMax(0.05, m_store->project.settings.duckFade / 1000.0);
    const double step = dt / fadeSec;
    if (m_bgmCurrent < m_bgmTarget)
        m_bgmCurrent = std::min(m_bgmTarget, m_bgmCurrent + step);
    else if (m_bgmCurrent > m_bgmTarget)
        m_bgmCurrent = std::max(m_bgmTarget, m_bgmCurrent - step);
    m_bgmAudio->setVolume(m_bgmCurrent);

    update();
}

void PreviewWindow::advance()
{
    if (m_transitioning)
        return;
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc)
        return;
    if (m_finished) {
        const QString title = m_store->project.titleSceneId;
        if (!title.isEmpty())
            navigateScene(title);
        return;
    }
    // 打字未完成 → 立即显示全句
    if (m_lineIndex >= 0 && m_lineIndex < sc->lines.size()) {
        const QString full = sc->lines[m_lineIndex].text;
        if (m_revealed < full.size()) {
            m_revealed = full.size();
            return;
        }
        if (!sc->lines[m_lineIndex].choices.isEmpty())
            return; // 等待选择
        if (!sc->lines[m_lineIndex].gotoScene.isEmpty()) {
            navigateScene(sc->lines[m_lineIndex].gotoScene);
            return;
        }
    }
    if (m_lineIndex + 1 < sc->lines.size()) {
        beginLineTransition(m_lineIndex + 1);
        return;
    }
    if (!sc->next.isEmpty()) {
        navigateScene(sc->next);
        return;
    }
    if (sc->lines.isEmpty() && m_sceneId == m_store->project.titleSceneId)
        return;
    m_finished = true;
}

void PreviewWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_transitioning)
        return;
    const QPointF pos = event->position();

    // 选择分支
    for (int i = 0; i < m_choiceRects.size(); ++i) {
        if (m_choiceRects[i].contains(pos)) {
            if (!m_choiceTargets[i].isEmpty())
                navigateScene(m_choiceTargets[i]);
            return;
        }
    }

    const double sx = (pos.x() - m_offsetX) / m_scale;
    const double sy = (pos.y() - m_offsetY) / m_scale;

    // 标题按钮等交互元素
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (sc) {
        for (int i = sc->elements.size() - 1; i >= 0; --i) {
            const GalElement &e = sc->elements[i];
            if (!isVisible(e.id) || e.action.type == QLatin1String("none"))
                continue;
            if (QRectF(e.x, e.y, e.w, e.h).contains(sx, sy)) {
                executeAction(e.action);
                return;
            }
        }
    }
    advance();
}

void PreviewWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    if (m_transitioning)
        return;
    if (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return
        || event->key() == Qt::Key_Enter) {
        // 完整显示 / 继续
        GalScene *sc = m_store->project.scene(m_sceneId);
        if (sc && m_lineIndex >= 0 && m_lineIndex < sc->lines.size()) {
            const QString full = sc->lines[m_lineIndex].text;
            if (m_revealed < full.size()) {
                m_revealed = full.size();
                return;
            }
            if (!sc->lines[m_lineIndex].choices.isEmpty())
                return;
        }
        advance();
        return;
    }
    QDialog::keyPressEvent(event);
}

void PreviewWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    if (!m_store)
        return;
    GalScene *sc = m_store->project.scene(m_sceneId);
    if (!sc)
        return;

    const double W = m_store->project.stageW;
    const double H = m_store->project.stageH;
    const QRectF stageRect(0, 0, W, H);
    const qint64 now = m_clock.elapsed();

    p.save();
    p.translate(m_offsetX, m_offsetY);
    p.scale(m_scale, m_scale);
    p.setClipRect(stageRect);

    const QImage bgFrame = m_frames.value(sc->bg.assetId);
    StageCanvas::paintBackground(p, *sc, m_store, stageRect,
                                 bgFrame.isNull() ? nullptr : &bgFrame);

    RenderContext ctx;
    ctx.store = m_store;
    ctx.editorMode = false;
    ctx.videoFrames = &m_frames;
    if (sc && m_lineIndex >= 0 && m_lineIndex < sc->lines.size()) {
        ctx.speaker = sc->lines[m_lineIndex].speaker;
        ctx.dialogueText = dialogueText();
        bool hasNamePlate = false;
        for (const GalElement &e : sc->elements) {
            if (e.type == QLatin1String("name") && isVisible(e.id)) {
                hasNamePlate = true;
                break;
            }
        }
        ctx.nameSpeaker = ctx.speaker;
        if (hasNamePlate)
            ctx.speaker.clear();
    }

    for (const GalElement &e : sc->elements) {
        if (!isVisible(e.id))
            continue;
        const double op = elementOpacity(e, now);
        if (op <= 0.001)
            continue;
        const double dx = elementOffset(e, QLatin1String("x"), now);
        const double dy = elementOffset(e, QLatin1String("y"), now);
        const double sca = elementScale(e, now);
        const double rot = elementRotation(e, now);
        const QPointF center(e.x + e.w / 2.0 + dx, e.y + e.h / 2.0 + dy);
        p.save();
        p.setOpacity(op);
        p.translate(center);
        p.rotate(e.rotation + rot);
        p.scale(sca, sca);
        p.translate(-e.w / 2.0, -e.h / 2.0);
        StageCanvas::paintElement(p, e, ctx);
        p.restore();
    }

    // 分支按钮
    m_choiceRects.clear();
    m_choiceTargets.clear();
    if (sc && m_lineIndex >= 0 && m_lineIndex < sc->lines.size()) {
        const GalLine &l = sc->lines[m_lineIndex];
        const bool textDone = m_revealed >= l.text.size();
        if (textDone && !l.choices.isEmpty()) {
            double bottom = H * 0.55;
            for (const GalElement &e : sc->elements) {
                if (e.bind == QLatin1String("dialogue") && isVisible(e.id)) {
                    bottom = e.y - 30;
                    break;
                }
            }
            const double bw = W * 0.56;
            const double bh = 78;
            const double gap = 16;
            const int n = l.choices.size();
            double top = bottom - n * bh - (n - 1) * gap;
            top = qMax(80.0, top);
            QFont font(QStringLiteral("Microsoft YaHei UI"));
            font.setPixelSize(30);
            for (int i = 0; i < n; ++i) {
                const QRectF r((W - bw) / 2.0, top + i * (bh + gap), bw, bh);
                p.setPen(QPen(QColor(0x6f, 0x9f, 0xe0), 2));
                p.setBrush(QColor(0x14, 0x1c, 0x2c, 235));
                p.drawRoundedRect(r, 6, 6);
                p.setFont(font);
                p.setPen(QColor("#e8eefc"));
                p.drawText(r, Qt::AlignCenter, l.choices[i].text);
                m_choiceRects.append(
                    QRectF(m_offsetX + r.x() * m_scale, m_offsetY + r.y() * m_scale,
                           r.width() * m_scale, r.height() * m_scale));
                m_choiceTargets.append(l.choices[i].gotoScene);
            }
        }
    }

    // 暗角
    if (m_store->project.settings.vignette) {
        QRadialGradient g(stageRect.center(), std::max(W, H) * 0.72);
        g.setColorAt(0.55, QColor(0, 0, 0, 0));
        g.setColorAt(1.0, QColor(0, 0, 0, 150));
        p.fillRect(stageRect, g);
    }

    // 转场
    if (m_transitioning) {
        const double progress = qBound(
            0.0, double(now - m_transitionStart) / qMax(1, m_transition.duration), 1.0);
        paintTransitionOverlay(p, stageRect, m_transition, progress);
    }

    // 结束提示
    if (m_finished) {
        p.fillRect(stageRect, QColor(0, 0, 0, 170));
        QFont f(QStringLiteral("Microsoft YaHei UI"));
        f.setPixelSize(54);
        p.setFont(f);
        p.setPen(QColor("#e8e8f0"));
        p.drawText(stageRect.adjusted(0, -60, 0, 0), Qt::AlignCenter, QStringLiteral("—— 完 ——"));
        f.setPixelSize(24);
        p.setFont(f);
        p.setPen(QColor("#9aa4b8"));
        p.drawText(stageRect.adjusted(0, 60, 0, 0), Qt::AlignCenter,
                   QStringLiteral("点击返回标题画面"));
    }

    // 操作提示
    {
        QFont f(QStringLiteral("Microsoft YaHei UI"));
        f.setPixelSize(20);
        p.setFont(f);
        p.setPen(QColor(255, 255, 255, 110));
        p.drawText(stageRect.adjusted(24, 0, -24, -18),
                   Qt::AlignRight | Qt::AlignBottom,
                   QStringLiteral("点击 / 空格：继续    Esc：退出预览"));
    }
    p.restore();
}
