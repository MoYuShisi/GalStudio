using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Threading;
using LibVLCSharp.Shared;

namespace GalPlayer;

// 游戏画面：场景、元素、动画、台词、分支、音频、视频全部在这里呈现
public sealed class GameView : Control
{
    private readonly GalProject _project;
    private readonly AssetStore _assets;
    private readonly SaveManager _saves;
    private readonly AudioManager _audio;
    private readonly LibVLC _libvlc;
    private readonly DispatcherTimer _timer;
    private readonly Stopwatch _clock = Stopwatch.StartNew();

    private string _sceneId = "";
    private int _lineIndex = -1;
    private bool _finished;
    private double _revealed;
    private double _fadeStart;
    private double _lastTick;

    private readonly Dictionary<string, bool> _visible = new();
    private readonly Dictionary<string, double> _shownAt = new();
    private readonly Dictionary<string, double> _hidingSince = new();
    private readonly List<(Rect rect, string? target)> _choiceRects = new();
    private readonly Dictionary<string, VideoPlayer> _videos = new();

    private double _scale = 1;
    private double _offX;
    private double _offY;
    private bool _hasNamePlate;

    private TransitionSpec? _transSpec;
    private bool _transitioning;
    private bool _transApplied;
    private double _transStart;
    private string? _pendingScene;
    private int _pendingLine = -1;

    public event Action? MenuRequested;
    public event Action? ExitRequested;
    public event Action? FullscreenRequested;

    public GameView(GalProject project, AssetStore assets, SaveManager saves, AudioManager audio, LibVLC libvlc)
    {
        _project = project;
        _assets = assets;
        _saves = saves;
        _audio = audio;
        _libvlc = libvlc;
        Focusable = true;
        ClipToBounds = true;
        _timer = new DispatcherTimer(TimeSpan.FromMilliseconds(16), DispatcherPriority.Render, (_, _) => Tick());
        _lastTick = _clock.Elapsed.TotalMilliseconds;
    }

    public string SceneId => _sceneId;
    public int LineIndex => _lineIndex;

    public void Start()
    {
        var start = App.AutoStart
            ? _project.startSceneId
            : (!string.IsNullOrEmpty(_project.titleSceneId) ? _project.titleSceneId : _project.startSceneId);
        LoadScene(start);
        _timer.Start();
        InvalidateVisual();
    }

    public void Dispose()
    {
        _timer.Stop();
        foreach (var v in _videos.Values)
            v.Dispose();
        _videos.Clear();
    }

    private GalScene? CurrentScene() => _project.Scene(_sceneId);

    private GalElement? Element(string id)
    {
        var sc = CurrentScene();
        return sc?.elements.FirstOrDefault(e => e.id == id);
    }

    // ============================================================
    //  场景与台词
    // ============================================================
    private void LoadScene(string sceneId)
    {
        var sc = _project.Scene(sceneId);
        if (sc == null)
            return;
        _sceneId = sceneId;
        _lineIndex = -1;
        _finished = false;
        _revealed = 0;
        _choiceRects.Clear();
        var now = _clock.Elapsed.TotalMilliseconds;
        _fadeStart = now;

        _visible.Clear();
        _shownAt.Clear();
        _hidingSince.Clear();
        foreach (var e in sc.elements)
        {
            _visible[e.id] = !e.startHidden;
            _shownAt[e.id] = now;
        }

        CleanupVideos();
        SetupVideos(sc);

        _audio.AutoDuck = _project.settings.autoDuck;
        _audio.DuckLevel = _project.settings.duckLevel;
        _audio.DuckFadeSeconds = _project.settings.duckFade / 1000.0;
        _audio.VoiceVolume = _project.settings.voice;
        _audio.SeVolume = _project.settings.seVolume;
        var baseVolume = _project.settings.bgmVolume * (sc.bgmVolume ?? 1.0);
        if (!string.IsNullOrEmpty(sc.bgm))
        {
            var path = _assets.MediaPath(sc.bgm);
            if (path != null)
                _audio.PlayBgm(path, sc.bgm, baseVolume);
        }
        else
        {
            _audio.StopBgm();
        }

        if (sc.lines.Count > 0)
        {
            _lineIndex = 0;
            ApplyLine();
        }
        InvalidateVisual();
    }

    private void ApplyLine()
    {
        var sc = CurrentScene();
        if (sc == null || _lineIndex < 0 || _lineIndex >= sc.lines.Count)
            return;
        var line = sc.lines[_lineIndex];
        if (!string.IsNullOrWhiteSpace(line.showEl))
            ShowElements(line.showEl);
        if (!string.IsNullOrWhiteSpace(line.hideEl))
            HideElements(line.hideEl);

        if (!string.IsNullOrEmpty(line.sfx))
        {
            var path = _assets.MediaPath(line.sfx);
            if (path != null)
                _audio.PlaySfx(path);
        }
        if (!string.IsNullOrEmpty(line.voice))
        {
            var path = _assets.MediaPath(line.voice);
            if (path != null)
                _audio.PlayVoice(path);
        }
        if (!string.IsNullOrEmpty(line.bgm))
        {
            var path = _assets.MediaPath(line.bgm);
            if (path != null)
            {
                var vol = _project.settings.bgmVolume * (line.bgmVol ?? 1.0);
                _audio.PlayBgm(path, line.bgm, vol);
            }
        }
        else if (line.bgmVol.HasValue && _audio.CurrentBgmId != null)
        {
            _audio.BgmBase = _project.settings.bgmVolume * line.bgmVol.Value;
        }
        _revealed = 0;
        _choiceRects.Clear();
    }

    private void ShowElements(string ids)
    {
        var now = _clock.Elapsed.TotalMilliseconds;
        foreach (var raw in ids.Split(',', StringSplitOptions.RemoveEmptyEntries))
        {
            var id = raw.Trim();
            if (id.Length == 0)
                continue;
            _visible[id] = true;
            _shownAt[id] = now;
            _hidingSince.Remove(id);
        }
    }

    private void HideElements(string ids)
    {
        var now = _clock.Elapsed.TotalMilliseconds;
        foreach (var raw in ids.Split(',', StringSplitOptions.RemoveEmptyEntries))
        {
            var id = raw.Trim();
            if (id.Length == 0)
                continue;
            var e = Element(id);
            if (e != null && e.animOut != "none")
                _hidingSince[id] = now;
            else
                _visible[id] = false;
        }
    }

    private bool IsVisible(string id)
    {
        if (_hidingSince.ContainsKey(id))
            return true;
        return _visible.TryGetValue(id, out var v) && v;
    }

    private string DialogueText()
    {
        var sc = CurrentScene();
        if (sc == null || _lineIndex < 0 || _lineIndex >= sc.lines.Count)
            return "";
        var text = sc.lines[_lineIndex].text;
        return _revealed >= text.Length ? text : text.Substring(0, Math.Max(0, (int)_revealed));
    }

    private void Advance()
    {
        if (_transitioning)
            return;
        var sc = CurrentScene();
        if (sc == null)
            return;
        if (_finished)
        {
            Navigate(string.IsNullOrEmpty(_project.titleSceneId) ? _project.startSceneId : _project.titleSceneId);
            return;
        }
        if (_lineIndex >= 0 && _lineIndex < sc.lines.Count)
        {
            var full = sc.lines[_lineIndex].text;
            if (_revealed < full.Length)
            {
                _revealed = full.Length;
                return;
            }
            var line = sc.lines[_lineIndex];
            if (line.choices.Count > 0)
                return;
            if (!string.IsNullOrEmpty(line.Goto))
            {
                Navigate(line.Goto);
                return;
            }
        }
        if (_lineIndex + 1 < sc.lines.Count)
        {
            BeginLineTransition(_lineIndex + 1);
            return;
        }
        if (!string.IsNullOrEmpty(sc.next))
        {
            Navigate(sc.next);
            return;
        }
        if (sc.lines.Count == 0 && _sceneId == _project.titleSceneId)
            return;
        _finished = true;
    }

    private void ExecuteAction(GalAction action)
    {
        switch (action.type)
        {
            case "start":
                if (!string.IsNullOrEmpty(_project.startSceneId))
                    Navigate(_project.startSceneId);
                break;
            case "continue":
            {
                var latest = _saves.LoadLatest();
                if (latest != null)
                    RestoreState(latest);
                else if (!string.IsNullOrEmpty(_project.startSceneId))
                    Navigate(_project.startSceneId);
                break;
            }
            case "goto":
                if (!string.IsNullOrEmpty(action.sceneId))
                    Navigate(action.sceneId);
                break;
            case "url":
                if (!string.IsNullOrEmpty(action.url))
                {
                    try
                    {
                        Process.Start(new ProcessStartInfo(action.url) { UseShellExecute = true });
                    }
                    catch
                    {
                    }
                }
                break;
            case "quit":
                ExitRequested?.Invoke();
                break;
        }
    }

    // ============================================================
    //  转场
    // ============================================================
    private TransitionSpec? ResolveTransition(string? refId)
    {
        if (string.IsNullOrEmpty(refId) || refId == "none" || refId == "builtin:none")
            return null;
        var type = refId;
        var duration = 450;
        var color = Colors.Black;
        if (refId.StartsWith("builtin:", StringComparison.Ordinal))
        {
            type = refId.Substring(8);
        }
        else if (refId == "fade")
        {
            type = "fade";
        }
        else
        {
            var custom = _project.transitions.FirstOrDefault(t => t.id == refId);
            if (custom != null)
            {
                type = custom.type;
                duration = custom.duration;
                color = ParseColor(custom.color, Colors.Black);
            }
        }
        if (type == "none" || duration <= 0)
            return null;
        return new TransitionSpec { type = type, duration = duration, color = color };
    }

    private void Navigate(string sceneId)
    {
        var target = _project.Scene(sceneId);
        if (target == null)
            return;
        var refId = string.IsNullOrEmpty(target.transition)
            ? _project.defaultChapterTransition
            : target.transition;
        var spec = ResolveTransition(refId);
        if (spec == null)
        {
            LoadScene(sceneId);
            return;
        }
        _transSpec = spec;
        _transitioning = true;
        _transApplied = false;
        _transStart = Now;
        _pendingScene = sceneId;
        _pendingLine = -1;
        InvalidateVisual();
    }

    private void BeginLineTransition(int nextIndex)
    {
        var sc = CurrentScene();
        if (sc == null || nextIndex < 0 || nextIndex >= sc.lines.Count)
            return;
        var refId = string.IsNullOrEmpty(sc.lines[nextIndex].transition)
            ? _project.defaultLineTransition
            : sc.lines[nextIndex].transition;
        var spec = ResolveTransition(refId);
        if (spec == null)
        {
            _lineIndex = nextIndex;
            ApplyLine();
            return;
        }
        _transSpec = spec;
        _transitioning = true;
        _transApplied = false;
        _transStart = Now;
        _pendingLine = nextIndex;
        _pendingScene = null;
        InvalidateVisual();
    }

    private static void DrawTransition(DrawingContext ctx, Rect rect, TransitionSpec spec,
        double progress)
    {
        var t = Math.Clamp(progress, 0, 1);
        var a = Math.Sin(Math.PI * t);
        if (a <= 0.001)
            return;
        var color = spec.color;
        byte Alpha(double v) => (byte)Math.Clamp((int)(255 * v), 0, 255);
        IBrush Brush(double v) => new SolidColorBrush(Color.FromArgb(Alpha(v), color.R, color.G, color.B));

        switch (spec.type)
        {
            case "dissolve":
            {
                const double cell = 48;
                var cols = (int)Math.Ceiling(rect.Width / cell);
                var rows = (int)Math.Ceiling(rect.Height / cell);
                for (var y = 0; y < rows; y++)
                {
                    for (var x = 0; x < cols; x++)
                    {
                        var h = (uint)(x * 73856093) ^ (uint)(y * 19349663);
                        var r = h % 1000 / 1000.0;
                        if (r < a)
                            ctx.FillRectangle(Brush(1), new Rect(rect.X + x * cell, rect.Y + y * cell, cell, cell));
                    }
                }
                break;
            }
            case "slideLeft":
            {
                var left = rect.X + rect.Width * (1 - a);
                ctx.FillRectangle(Brush(1), new Rect(left, rect.Y, rect.Right - left, rect.Height));
                break;
            }
            case "slideRight":
                ctx.FillRectangle(Brush(1), new Rect(rect.X, rect.Y, rect.Width * a, rect.Height));
                break;
            case "slideUp":
            {
                var top = rect.Y + rect.Height * (1 - a);
                ctx.FillRectangle(Brush(1), new Rect(rect.X, top, rect.Width, rect.Bottom - top));
                break;
            }
            case "slideDown":
                ctx.FillRectangle(Brush(1), new Rect(rect.X, rect.Y, rect.Width, rect.Height * a));
                break;
            case "zoomIn":
            case "zoomOut":
            {
                var w = rect.Width * a;
                var h = rect.Height * a;
                ctx.FillRectangle(Brush(1),
                    new Rect(rect.Center.X - w / 2, rect.Center.Y - h / 2, w, h));
                break;
            }
            case "circle":
            {
                var radius = Math.Sqrt(rect.Width * rect.Width + rect.Height * rect.Height) * 0.5 * a;
                ctx.DrawEllipse(Brush(1), null, rect.Center, radius, radius);
                break;
            }
            case "wipeLeft":
            case "wipeRight":
            {
                const int bars = 14;
                var bw = rect.Width / bars;
                for (var i = 0; i < bars; i++)
                {
                    var threshold = (i + 1) / (double)bars;
                    if (threshold > a + 0.001)
                        continue;
                    var x = spec.type == "wipeLeft"
                        ? rect.X + i * bw
                        : rect.Right - (i + 1) * bw;
                    ctx.FillRectangle(Brush(1), new Rect(x, rect.Y, bw + 0.5, rect.Height));
                }
                break;
            }
            default:
                ctx.FillRectangle(Brush(a), rect);
                break;
        }
    }

    // ============================================================
    //  存档
    // ============================================================
    public SaveData CaptureState()
    {
        var data = new SaveData
        {
            sceneId = _sceneId,
            lineIndex = _lineIndex,
            bgm = _audio.CurrentBgmId,
            bgmVolume = _audio.BgmBase
        };
        foreach (var kv in _visible)
            data.visible[kv.Key] = kv.Value;
        return data;
    }

    public void RestoreState(SaveData data)
    {
        if (_project.Scene(data.sceneId) == null)
            return;
        LoadScene(data.sceneId);
        foreach (var kv in data.visible)
            _visible[kv.Key] = kv.Value;
        _hidingSince.Clear();
        _lineIndex = data.lineIndex;
        _revealed = 0;
        if (_lineIndex >= 0)
            ApplyLine();
        foreach (var kv in data.visible)
            _visible[kv.Key] = kv.Value;
        if (!string.IsNullOrEmpty(data.bgm) && data.bgm != _audio.CurrentBgmId)
        {
            var path = _assets.MediaPath(data.bgm);
            if (path != null)
                _audio.PlayBgm(path, data.bgm, data.bgmVolume);
        }
        _finished = false;
        InvalidateVisual();
    }

    public void ReturnToTitle()
    {
        var title = string.IsNullOrEmpty(_project.titleSceneId) ? _project.startSceneId : _project.titleSceneId;
        LoadScene(title);
    }

    // ============================================================
    //  视频
    // ============================================================
    private void SetupVideos(GalScene scene)
    {
        if (scene.bg.type == "video" && !string.IsNullOrEmpty(scene.bg.assetId))
            EnsureVideo(scene.bg.assetId);
        foreach (var e in scene.elements)
        {
            if (e.type == "video" && !string.IsNullOrEmpty(e.assetId))
                EnsureVideo(e.assetId);
        }
    }

    private void EnsureVideo(string assetId)
    {
        if (_videos.ContainsKey(assetId))
            return;
        var path = _assets.MediaPath(assetId);
        if (path == null)
            return;
        try
        {
            var player = new VideoPlayer(_libvlc, path);
            player.FrameReady += () => Dispatcher.UIThread.Post(InvalidateVisual);
            _videos[assetId] = player;
        }
        catch
        {
        }
    }

    private void CleanupVideos()
    {
        foreach (var v in _videos.Values)
            v.Dispose();
        _videos.Clear();
    }

    // ============================================================
    //  渲染
    // ============================================================
    private void Tick()
    {
        var now = _clock.Elapsed.TotalMilliseconds;
        var dt = Math.Max(0.001, (now - _lastTick) / 1000.0);
        _lastTick = now;

        if (_transitioning && _transSpec != null)
        {
            var dur = Math.Max(1, _transSpec.duration);
            var progress = (now - _transStart) / dur;
            if (!_transApplied && progress >= 0.5)
            {
                _transApplied = true;
                if (_pendingScene != null)
                {
                    var id = _pendingScene;
                    _pendingScene = null;
                    LoadScene(id);
                }
                else if (_pendingLine >= 0)
                {
                    var line = _pendingLine;
                    _pendingLine = -1;
                    _lineIndex = line;
                    ApplyLine();
                }
            }
            if (progress >= 1.0)
            {
                _transitioning = false;
                _transSpec = null;
                _pendingScene = null;
                _pendingLine = -1;
            }
        }

        var sc = CurrentScene();
        if (!_transitioning && sc != null && _lineIndex >= 0 && _lineIndex < sc.lines.Count)
        {
            var full = sc.lines[_lineIndex].text;
            if (_revealed < full.Length)
                _revealed = Math.Min(full.Length, _revealed + _project.settings.textSpeed * dt);
        }

        foreach (var id in _hidingSince.Keys.ToList())
        {
            var e = Element(id);
            var duration = e != null && e.animCfg.duration > 0 ? e.animCfg.duration : 700;
            if (e == null || now - _hidingSince[id] > duration)
            {
                _visible[id] = false;
                _hidingSince.Remove(id);
            }
        }

        _audio.AutoDuck = _project.settings.autoDuck;
        _audio.DuckLevel = _project.settings.duckLevel;
        _audio.Tick(dt);

        InvalidateVisual();
    }

    private double Now => _clock.Elapsed.TotalMilliseconds;

    private static double Ease(string ease, double t)
    {
        t = Math.Clamp(t, 0, 1);
        return ease switch
        {
            "linear" => t,
            "ease-in" => t * t,
            "ease-in-out" => t < 0.5 ? 2 * t * t : 1 - Math.Pow(-2 * t + 2, 2) / 2,
            _ => 1 - (1 - t) * (1 - t)
        };
    }

    private static double SampleKeys(List<GalKey> keys, double t)
    {
        if (keys.Count == 0)
            return 0;
        var sorted = keys.OrderBy(k => k.t).ToList();
        if (t <= sorted[0].t)
            return sorted[0].v;
        if (t >= sorted[^1].t)
            return sorted[^1].v;
        for (var i = 1; i < sorted.Count; i++)
        {
            if (t <= sorted[i].t)
            {
                var a = sorted[i - 1];
                var b = sorted[i];
                var span = Math.Max(0.0001, b.t - a.t);
                return a.v + (b.v - a.v) * Math.Clamp((t - a.t) / span, 0, 1);
            }
        }
        return sorted[^1].v;
    }

    private (double dx, double dy, double scale, double rot, double opacity) ComputeAnim(GalElement e)
    {
        var hiding = _hidingSince.TryGetValue(e.id, out var hideStart);
        if (!hiding && e.anim == "none" && e.animCfg.keys.Count == 0)
            return (0, 0, 1, 0, 1);
        if (hiding && e.animOut == "none")
            return (0, 0, 1, 0, 1);

        var duration = e.animCfg.duration > 0 ? e.animCfg.duration : 700;
        var now = Now;
        var shown = _shownAt.TryGetValue(e.id, out var s) ? s : Now;
        var elapsed = hiding ? now - hideStart : now - shown - e.animCfg.delay;
        elapsed = Math.Max(0, elapsed);
        double p = 1;
        if (elapsed < duration)
            p = elapsed / duration;
        else if (!hiding && e.animCfg.loop)
            p = (elapsed % duration) / duration;
        p = Math.Clamp(p, 0, 1);
        var eased = Ease(e.animCfg.ease, p);

        var preset = hiding ? e.animOut : (string.IsNullOrEmpty(e.animCfg.preset) ? e.anim : e.animCfg.preset);
        double dx = 0, dy = 0, scale = 1, opacity = 1, rot = 0;
        if (hiding)
        {
            switch (preset)
            {
                case "fadeOut": opacity = 1 - eased; break;
                case "riseOut": dy = -60 * eased; opacity = 1 - eased; break;
                case "dropOut": dy = 60 * eased; opacity = 1 - eased; break;
                case "zoomOut": scale = 1 - 0.3 * eased; opacity = 1 - eased; break;
                default: opacity = 1 - eased; break;
            }
        }
        else
        {
            switch (preset)
            {
                case "fadeIn":
                case "fade":
                    opacity = eased;
                    break;
                case "rise": dy = 46 * (1 - eased); opacity = eased; break;
                case "drop": dy = -46 * (1 - eased); opacity = eased; break;
                case "slideLeft": dx = -220 * (1 - eased); opacity = eased; break;
                case "slideRight": dx = 220 * (1 - eased); opacity = eased; break;
                case "zoomIn": scale = 0.85 + 0.15 * eased; opacity = eased; break;
                case "pop": scale = 0.6 + 0.4 * eased; opacity = eased; break;
            }
        }

        if (!hiding && e.animCfg.keys.TryGetValue("x", out var kx))
            dx += SampleKeys(kx, eased);
        if (!hiding && e.animCfg.keys.TryGetValue("y", out var ky))
            dy += SampleKeys(ky, eased);
        if (!hiding && e.animCfg.keys.TryGetValue("opacity", out var ko))
            opacity = SampleKeys(ko, eased);
        if (!hiding && e.animCfg.keys.TryGetValue("scale", out var ks))
            scale = SampleKeys(ks, eased);
        if (!hiding && e.animCfg.keys.TryGetValue("rotation", out var kr))
            rot = SampleKeys(kr, eased);
        return (dx, dy, scale, rot, Math.Clamp(opacity, 0, 1));
    }

    private static Color ParseColor(string? s, Color fallback)
    {
        if (string.IsNullOrEmpty(s) || s == "transparent")
            return Colors.Transparent;
        var hex = s.TrimStart('#');
        try
        {
            if (hex.Length == 8)
            {
                var r = Convert.ToByte(hex.Substring(0, 2), 16);
                var g = Convert.ToByte(hex.Substring(2, 2), 16);
                var b = Convert.ToByte(hex.Substring(4, 2), 16);
                var a = Convert.ToByte(hex.Substring(6, 2), 16);
                return Color.FromArgb(a, r, g, b);
            }
            if (Color.TryParse(s, out var c))
                return c;
        }
        catch
        {
        }
        return fallback;
    }

    private static FontWeight WeightOf(int w) =>
        w >= 700 ? FontWeight.Bold :
        w >= 600 ? FontWeight.SemiBold :
        w >= 500 ? FontWeight.Medium :
        w <= 300 ? FontWeight.Light : FontWeight.Normal;

    private static FontFamily FamilyOf(GalElement e) =>
        e.font == "serif" ? new FontFamily("SimSun") :
        e.font == "mono" ? new FontFamily("Consolas") :
        new FontFamily("Microsoft YaHei UI");

    private static IBrush? SolidOrNull(Color c) => c.A == 0 ? null : new SolidColorBrush(c);

    private static IBrush Gradient(Color a, Color b, double angle, Rect r)
    {
        var rad = angle * Math.PI / 180;
        var sx = 0.5 - Math.Cos(rad) / 2;
        var sy = 0.5 - Math.Sin(rad) / 2;
        return new LinearGradientBrush
        {
            StartPoint = new RelativePoint(sx, sy, RelativeUnit.Relative),
            EndPoint = new RelativePoint(1 - sx, 1 - sy, RelativeUnit.Relative),
            GradientStops =
            {
                new GradientStop(a, 0),
                new GradientStop(b, 1)
            }
        };
    }

    private static Rect FitRect(Size image, Rect target, string fit)
    {
        if (image.Width <= 0 || image.Height <= 0)
            return target;
        double sx = target.Width / image.Width;
        double sy = target.Height / image.Height;
        double dw = target.Width, dh = target.Height;
        if (fit == "cover")
        {
            var s = Math.Max(sx, sy);
            dw = image.Width * s;
            dh = image.Height * s;
        }
        else if (fit == "contain")
        {
            var s = Math.Min(sx, sy);
            dw = image.Width * s;
            dh = image.Height * s;
        }
        return new Rect(target.X + (target.Width - dw) / 2, target.Y + (target.Height - dh) / 2, dw, dh);
    }

    private void DrawTextBlock(DrawingContext ctx, string text, Rect rect, GalElement e, Color color,
                               bool isSpeaker = false)
    {
        if (string.IsNullOrEmpty(text))
            return;
        var typeface = new Typeface(FamilyOf(e), e.italic ? FontStyle.Italic : FontStyle.Normal,
            WeightOf(isSpeaker ? 700 : e.weight));
        var brush = new SolidColorBrush(color);
        FormattedText Make(IBrush b, double size)
        {
            var ft = new FormattedText(text, CultureInfo.CurrentCulture, FlowDirection.LeftToRight,
                typeface, size, b)
            {
                MaxTextWidth = Math.Max(10, rect.Width),
                TextAlignment = e.align == "center" ? TextAlignment.Center :
                    e.align == "right" ? TextAlignment.Right : TextAlignment.Left
            };
            if (e.lineHeight > 0)
                ft.LineHeight = size * e.lineHeight;
            return ft;
        }
        if (e.textShadow)
        {
            var shadow = Make(new SolidColorBrush(Color.FromArgb(120, 0, 0, 0)), e.fontSize);
            ctx.DrawText(shadow, new Point(rect.X + 2, rect.Y + 2));
        }
        var main = Make(brush, e.fontSize);
        if (e.textStrokeWidth > 0.1)
        {
            var geo = main.BuildGeometry(rect.TopLeft);
            if (geo != null)
            {
                var pen = new Pen(new SolidColorBrush(ParseColor(e.textStrokeColor, Colors.Black)),
                    e.textStrokeWidth);
                ctx.DrawGeometry(null, pen, geo);
            }
        }
        ctx.DrawText(main, rect.TopLeft);
    }

    private Geometry? ShapeGeometry(GalElement e)
    {
        var rect = new Rect(0, 0, e.w, e.h);
        var radius = Math.Min(e.radius, Math.Min(e.w, e.h) / 2);
        switch (e.shape)
        {
            case "ellipse":
                return new EllipseGeometry(rect);
            case "triangle":
                return new PolylineGeometry(new[]
                {
                    new Point(e.w / 2, 0), new Point(e.w, e.h), new Point(0, e.h)
                }, true);
            case "star":
            {
                var pts = new List<Point>();
                var cx = e.w / 2;
                var cy = e.h / 2;
                var rout = Math.Min(e.w, e.h) / 2;
                var rin = rout * 0.45;
                for (var i = 0; i < 10; i++)
                {
                    var ang = -Math.PI / 2 + i * Math.PI / 5;
                    var rr = i % 2 == 0 ? rout : rin;
                    pts.Add(new Point(cx + Math.Cos(ang) * rr, cy + Math.Sin(ang) * rr));
                }
                return new PolylineGeometry(pts, true);
            }
            case "polygon":
            case "line":
            {
                if (e.points.Count < 2)
                    return new RectangleGeometry(rect);
                var pts = e.points.Select(p => new Point(p.x * e.w, p.y * e.h)).ToList();
                return new PolylineGeometry(pts, e.shape == "polygon");
            }
            default:
                return new RectangleGeometry(rect, radius, radius);
        }
    }

    private void DrawElement(DrawingContext ctx, GalElement e, bool editorMode, string dialogueText, string speaker)
    {
        var state = ComputeAnim(e);
        if (state.opacity <= 0.001)
            return;

        var matrix = Matrix.CreateTranslation(-e.w / 2, -e.h / 2)
                     * Matrix.CreateScale(state.scale, state.scale)
                     * Matrix.CreateRotation((e.rotation + state.rot) * Math.PI / 180)
                     * Matrix.CreateTranslation(e.x + e.w / 2 + state.dx, e.y + e.h / 2 + state.dy);

        using (ctx.PushOpacity(Math.Clamp(e.opacity * state.opacity, 0, 1)))
        using (ctx.PushTransform(matrix))
        {
            DrawLocal(ctx, e, dialogueText, speaker);
        }
    }

    private void DrawLocal(DrawingContext ctx, GalElement e, string dialogueText, string speaker)
    {
        var rect = new Rect(0, 0, e.w, e.h);
        Bitmap? skin = (e.type == "dialogue" || e.type == "name" || e.type == "shape"
                        || e.type == "text")
            ? _assets.Image(e.assetId)
            : null;
        switch (e.type)
        {
            case "video":
            {
                Bitmap? bmp = null;
                if (e.assetId != null && _videos.TryGetValue(e.assetId, out var player))
                    bmp = player.Bitmap;
                if (bmp != null)
                {
                    var dest = FitRect(new Size(bmp.PixelSize.Width, bmp.PixelSize.Height), rect, e.fit);
                    DrawBitmapFlipped(ctx, bmp, dest, e);
                }
                else
                {
                    ctx.FillRectangle(new SolidColorBrush(Color.FromArgb(220, 12, 12, 20)), rect);
                    DrawTextBlock(ctx, "▶ 视频", new Rect(0, 0, e.w, e.h), e, Color.Parse("#7e8bb0"));
                }
                if (e.strokeWidth > 0)
                    ctx.DrawRectangle(null, new Pen(new SolidColorBrush(ParseColor(e.stroke, Colors.White)),
                        e.strokeWidth), rect);
                break;
            }
            case "draw":
            {
                if (e.points.Count < 2)
                    break;
                var pts = e.points.Select(p => new Point(p.x * e.w, p.y * e.h)).ToList();
                var brush = ParseColor(e.stroke, Color.Parse("#eef2ff"));
                var width = Math.Max(0.5, e.strokeWidth);
                if (e.brush == "marker")
                {
                    brush = Color.FromArgb(150, brush.R, brush.G, brush.B);
                    width = Math.Max(2, e.strokeWidth * 2);
                }
                else if (e.brush == "highlighter")
                {
                    brush = Color.FromArgb(70, brush.R, brush.G, brush.B);
                    width = Math.Max(6, e.strokeWidth * 4);
                }
                var pen = new Pen(new SolidColorBrush(brush), width, lineCap: PenLineCap.Round,
                    lineJoin: PenLineJoin.Round);
                ctx.DrawGeometry(null, pen, new PolylineGeometry(pts, false));
                break;
            }
            case "dialogue":
            {
                var fill = ParseColor(e.fill, Color.FromArgb(220, 20, 20, 28));
                if (fill.A == 0)
                    fill = Color.FromArgb(220, 20, 20, 28);
                IBrush? brush = skin == null ? new SolidColorBrush(fill) : null;
                if (skin != null)
                    ctx.DrawImage(skin, FitRect(new Size(skin.PixelSize.Width, skin.PixelSize.Height),
                        rect, e.fit));
                IPen? pen = e.strokeWidth > 0
                    ? new Pen(new SolidColorBrush(ParseColor(e.stroke, Colors.Gray)), e.strokeWidth)
                    : null;
                var radius = Math.Min(e.radius, Math.Min(e.w, e.h) / 2);
                if (radius > 0.5)
                    ctx.DrawRectangle(brush, pen, new RoundedRect(rect, radius, radius));
                else
                    ctx.DrawRectangle(brush, pen, rect);

                var padX = 30 + e.paddingX;
                var padY = 22 + e.paddingY;
                var top = padY;
                var textColor = ParseColor(e.color, Color.Parse("#e8e8f0"));
                var speakerText = _hasNamePlate ? "" : speaker;
                if (!string.IsNullOrEmpty(speakerText))
                {
                    var nameEl = CloneForText(e);
                    nameEl.fontSize = e.fontSize * 0.68;
                    nameEl.textShadow = false;
                    nameEl.textStrokeWidth = 0;
                    DrawTextBlock(ctx, speakerText,
                        new Rect(padX, top, Math.Max(10, e.w - padX * 2), nameEl.fontSize * 1.6),
                        nameEl, Color.Parse("#9fc0f0"), true);
                    top += nameEl.fontSize * 1.7;
                }
                DrawTextBlock(ctx, string.IsNullOrEmpty(dialogueText) ? e.text : dialogueText,
                    new Rect(padX, top, Math.Max(10, e.w - padX * 2), Math.Max(10, e.h - top - padY)),
                    e, textColor);
                break;
            }
            case "name":
            {
                var fill = ParseColor(e.fill, Color.FromArgb(235, 238, 242, 255));
                if (fill.A == 0)
                    fill = Color.FromArgb(235, 238, 242, 255);
                if (skin != null)
                    ctx.DrawImage(skin, FitRect(new Size(skin.PixelSize.Width, skin.PixelSize.Height),
                        rect, e.fit));
                var radius = Math.Min(e.radius, Math.Min(e.w, e.h) / 2);
                if (skin == null)
                {
                    if (radius > 0.5)
                        ctx.DrawRectangle(new SolidColorBrush(fill), null, new RoundedRect(rect, radius, radius));
                    else
                        ctx.DrawRectangle(new SolidColorBrush(fill), null, rect);
                }
                var nameEl = CloneForText(e);
                nameEl.align = "center";
                nameEl.lineHeight = 1.1;
                DrawTextBlock(ctx, string.IsNullOrEmpty(speaker) ? e.text : speaker,
                    new Rect(e.paddingX + 10, e.paddingY, Math.Max(10, e.w - e.paddingX * 2 - 20),
                        Math.Max(10, e.h - e.paddingY * 2)),
                    nameEl, ParseColor(e.color, Color.Parse("#28314a")));
                break;
            }
            case "text":
            {
                if (skin != null)
                    ctx.DrawImage(skin, FitRect(new Size(skin.PixelSize.Width, skin.PixelSize.Height),
                        rect, e.fit));
                else
                {
                    var bg = ParseColor(e.bgColor, Colors.Transparent);
                    if (bg.A > 0)
                        ctx.FillRectangle(new SolidColorBrush(bg), rect);
                }
                DrawTextBlock(ctx, e.text,
                    new Rect(e.paddingX, e.paddingY, Math.Max(10, e.w - e.paddingX * 2),
                        Math.Max(10, e.h - e.paddingY * 2)),
                    e, ParseColor(e.color, Colors.Black));
                break;
            }
            case "image":
            {
                var bmp = _assets.Image(e.assetId);
                if (bmp == null)
                {
                    ctx.FillRectangle(new SolidColorBrush(Color.FromArgb(180, 40, 40, 48)), rect);
                    break;
                }
                var dest = FitRect(new Size(bmp.PixelSize.Width, bmp.PixelSize.Height), rect, e.fit);
                DrawBitmapFlipped(ctx, bmp, dest, e);
                if (e.strokeWidth > 0)
                    ctx.DrawRectangle(null, new Pen(new SolidColorBrush(ParseColor(e.stroke, Colors.White)),
                        e.strokeWidth), rect);
                break;
            }
            default:
            {
                var geo = ShapeGeometry(e);
                if (geo == null)
                    break;
                IBrush? fill = null;
                if (skin != null)
                {
                    ctx.DrawImage(skin, FitRect(new Size(skin.PixelSize.Width, skin.PixelSize.Height),
                        rect, e.fit));
                }
                else if (e.fillType == "gradient")
                    fill = Gradient(ParseColor(e.gradientFrom, Color.Parse("#dbe4ff")),
                        ParseColor(e.gradientTo, Color.Parse("#ffe4f3")), e.gradientAngle, rect);
                else if (e.fillType != "none")
                {
                    var c = ParseColor(e.fill, Colors.Transparent);
                    if (c.A > 0)
                        fill = new SolidColorBrush(c);
                }
                IPen? pen = e.strokeWidth > 0
                    ? new Pen(new SolidColorBrush(ParseColor(e.stroke, Colors.Transparent)),
                        e.strokeWidth, lineCap: PenLineCap.Round, lineJoin: PenLineJoin.Round)
                    : null;
                if (e.shadowOn)
                {
                    var sc = ParseColor(e.shadowColor, Color.FromArgb(160, 0, 0, 0));
                    var shadowBrush = new SolidColorBrush(Color.FromArgb(45, sc.R, sc.G, sc.B));
                    using (ctx.PushTransform(Matrix.CreateTranslation(e.shadowX, e.shadowY)))
                        ctx.DrawGeometry(shadowBrush,
                            new Pen(new SolidColorBrush(Color.FromArgb(18, sc.R, sc.G, sc.B)),
                                Math.Max(1, e.shadowBlur)), geo);
                }
                ctx.DrawGeometry(fill, pen, geo);
                break;
            }
        }
    }

    private static GalElement CloneForText(GalElement e) => new()
    {
        font = e.font, fontSize = e.fontSize, weight = e.weight, italic = e.italic,
        color = e.color, align = e.align, lineHeight = 1.2, textShadow = false,
        textStrokeWidth = 0, paddingX = 0, paddingY = 0
    };

    private static void DrawBitmapFlipped(DrawingContext ctx, Bitmap bmp, Rect dest, GalElement e)
    {
        if (!e.flipX && !e.flipY)
        {
            ctx.DrawImage(bmp, dest);
            return;
        }
        var sx = e.flipX ? -1 : 1;
        var sy = e.flipY ? -1 : 1;
        var cx = e.flipX ? e.w : 0;
        var cy = e.flipY ? e.h : 0;
        using (ctx.PushTransform(Matrix.CreateTranslation(cx, cy) * Matrix.CreateScale(sx, sy)))
            ctx.DrawImage(bmp, dest);
    }

    private void DrawBackground(DrawingContext ctx, GalScene sc, double w, double h)
    {
        var rect = new Rect(0, 0, w, h);
        switch (sc.bg.type)
        {
            case "color":
                ctx.FillRectangle(new SolidColorBrush(ParseColor(sc.bg.color, Color.Parse("#101018"))), rect);
                break;
            case "gradient":
                ctx.FillRectangle(Gradient(ParseColor(sc.bg.from, Color.Parse("#1b2438")),
                    ParseColor(sc.bg.to, Color.Parse("#0d1120")), sc.bg.angle, rect), rect);
                break;
            case "video":
            {
                if (!string.IsNullOrEmpty(sc.bg.assetId) && _videos.TryGetValue(sc.bg.assetId, out var vp) &&
                    vp.Bitmap != null)
                {
                    var dest = FitRect(new Size(vp.Bitmap.PixelSize.Width, vp.Bitmap.PixelSize.Height),
                        rect, sc.bg.fit);
                    ctx.DrawImage(vp.Bitmap, dest);
                }
                else
                {
                    ctx.FillRectangle(new SolidColorBrush(Color.Parse("#0b0b12")), rect);
                }
                break;
            }
            default:
            {
                var bmp = _assets.Image(sc.bg.assetId);
                if (bmp != null)
                {
                    var dest = FitRect(new Size(bmp.PixelSize.Width, bmp.PixelSize.Height), rect, sc.bg.fit);
                    ctx.DrawImage(bmp, dest);
                }
                else
                {
                    ctx.FillRectangle(new SolidColorBrush(ParseColor(sc.bg.color, Color.Parse("#141420"))), rect);
                }
                break;
            }
        }
        if (sc.bg.dim > 0.001)
            ctx.FillRectangle(new SolidColorBrush(Color.FromArgb((byte)(Math.Clamp(sc.bg.dim, 0, 1) * 255), 0, 0, 0)), rect);
    }

    public override void Render(DrawingContext context)
    {
        base.Render(context);
        var bounds = Bounds;
        context.FillRectangle(Brushes.Black, new Rect(bounds.Size));
        var sc = CurrentScene();
        if (sc == null)
            return;
        double w = _project.stage.w, h = _project.stage.h;
        // Avalonia 的绘制坐标已经是逻辑像素，不能再除以 RenderScaling，
        // 否则高 DPI 屏幕上画面会被整体缩小，四周露出一圈黑边。
        _scale = Math.Min(bounds.Width / w, bounds.Height / h);
        if (_scale <= 0)
            _scale = 1;
        _offX = (bounds.Width - w * _scale) / 2;
        _offY = (bounds.Height - h * _scale) / 2;

        using (context.PushTransform(Matrix.CreateTranslation(_offX, _offY) * Matrix.CreateScale(_scale, _scale)))
        using (context.PushClip(new Rect(0, 0, w, h)))
        {
            var now = Now;
            DrawBackground(context, sc, w, h);

            var line = _lineIndex >= 0 && _lineIndex < sc.lines.Count ? sc.lines[_lineIndex] : null;
            _hasNamePlate = sc.elements.Any(e => e.type == "name" && IsVisible(e.id));
            foreach (var e in sc.elements)
            {
                if (!IsVisible(e.id))
                    continue;
                var anim = ComputeAnim(e);
                if (anim.opacity <= 0.001)
                    continue;
                DrawElement(context, e, false, DialogueText(), line?.speaker ?? "");
            }

            // 分支
            _choiceRects.Clear();
            if (line != null && line.choices.Count > 0 && _revealed >= line.text.Length)
            {
                double bottom = h * 0.55;
                var dialog = sc.elements.FirstOrDefault(e => e.bind == "dialogue" && IsVisible(e.id));
                if (dialog != null)
                    bottom = dialog.y - 30;
                const double bh = 78, gap = 16;
                var bw = w * 0.56;
                var n = line.choices.Count;
                var top = Math.Max(80, bottom - n * bh - (n - 1) * gap);
                for (var i = 0; i < n; i++)
                {
                    var r = new Rect((w - bw) / 2, top + i * (bh + gap), bw, bh);
                    context.DrawRectangle(new SolidColorBrush(Color.FromArgb(235, 20, 28, 44)),
                        new Pen(new SolidColorBrush(Color.Parse("#6f9fe0")), 2),
                        new RoundedRect(r, 6, 6));
                    var ft = new FormattedText(line.choices[i].text, CultureInfo.CurrentCulture,
                        FlowDirection.LeftToRight,
                        new Typeface(new FontFamily("Microsoft YaHei UI"), FontStyle.Normal, FontWeight.Normal),
                        30, new SolidColorBrush(Color.Parse("#e8eefc")))
                    {
                        MaxTextWidth = r.Width - 40,
                        TextAlignment = TextAlignment.Center
                    };
                    context.DrawText(ft, new Point(r.X + 20, r.Y + (bh - ft.Height) / 2));
                    _choiceRects.Add((r, line.choices[i].Goto));
                }
            }

            // 暗角
            if (_project.settings.vignette)
            {
                var brush = new RadialGradientBrush
                {
                    Center = new RelativePoint(0.5, 0.5, RelativeUnit.Relative),
                    GradientOrigin = new RelativePoint(0.5, 0.5, RelativeUnit.Relative),
                    Radius = 0.75,
                    GradientStops =
                    {
                        new GradientStop(Color.FromArgb(0, 0, 0, 0), 0.55),
                        new GradientStop(Color.FromArgb(150, 0, 0, 0), 1)
                    }
                };
                context.DrawRectangle(brush, null, new Rect(0, 0, w, h));
            }

            // 淡入
            if (sc.transition == "fade")
            {
                var fadeElapsed = now - _fadeStart;
                if (fadeElapsed < 450)
                {
                    var alpha = (byte)(255 * (1 - fadeElapsed / 450));
                    context.FillRectangle(new SolidColorBrush(Color.FromArgb(alpha, 0, 0, 0)),
                        new Rect(0, 0, w, h));
                }
            }

            if (_finished)
            {
                context.FillRectangle(new SolidColorBrush(Color.FromArgb(170, 0, 0, 0)),
                    new Rect(0, 0, w, h));
                var title = new FormattedText("—— 完 ——", CultureInfo.CurrentCulture,
                    FlowDirection.LeftToRight,
                    new Typeface(new FontFamily("Microsoft YaHei UI"), FontStyle.Normal, FontWeight.Normal),
                    54, Brushes.WhiteSmoke);
                context.DrawText(title, new Point((w - title.Width) / 2, h / 2 - 100));
                var hint = new FormattedText("点击返回标题画面", CultureInfo.CurrentCulture,
                    FlowDirection.LeftToRight,
                    new Typeface(new FontFamily("Microsoft YaHei UI"), FontStyle.Normal, FontWeight.Normal),
                    24, new SolidColorBrush(Color.Parse("#9aa4b8")));
                context.DrawText(hint, new Point((w - hint.Width) / 2, h / 2 + 20));
            }

            var tip = new FormattedText("点击 / 空格：继续    Esc：菜单    F11：全屏", CultureInfo.CurrentCulture,
                FlowDirection.LeftToRight,
                new Typeface(new FontFamily("Microsoft YaHei UI"), FontStyle.Normal, FontWeight.Normal),
                18, new SolidColorBrush(Color.FromArgb(110, 255, 255, 255)));
            context.DrawText(tip, new Point(w - tip.Width - 24, h - tip.Height - 16));

            if (_transitioning && _transSpec != null)
            {
                var progress = Math.Clamp((now - _transStart) / Math.Max(1, _transSpec.duration), 0, 1);
                DrawTransition(context, new Rect(0, 0, w, h), _transSpec, progress);
            }
        }
    }

    // ============================================================
    //  输入
    // ============================================================
    protected override void OnPointerPressed(PointerPressedEventArgs e)
    {
        base.OnPointerPressed(e);
        if (!e.GetCurrentPoint(this).Properties.IsLeftButtonPressed)
            return;
        if (_transitioning)
        {
            e.Handled = true;
            return;
        }
        Focus();
        var p = e.GetPosition(this);
        var stagePoint = new Point((p.X - _offX) / _scale, (p.Y - _offY) / _scale);

        foreach (var (rect, target) in _choiceRects)
        {
            if (rect.Contains(stagePoint))
            {
                if (!string.IsNullOrEmpty(target))
                    LoadScene(target);
                e.Handled = true;
                return;
            }
        }

        var sc = CurrentScene();
        if (sc != null)
        {
            for (var i = sc.elements.Count - 1; i >= 0; i--)
            {
                var el = sc.elements[i];
                if (!IsVisible(el.id) || el.action.type == "none" || el.locked)
                    continue;
                if (new Rect(el.x, el.y, el.w, el.h).Contains(stagePoint))
                {
                    ExecuteAction(el.action);
                    e.Handled = true;
                    return;
                }
            }
        }
        Advance();
        e.Handled = true;
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        base.OnKeyDown(e);
        // 切换全屏必须在最前面处理，避免被转场/其他按键逻辑吞掉
        if (e.Key == Key.F11 ||
            (e.Key == Key.Enter && (e.KeyModifiers & KeyModifiers.Alt) == KeyModifiers.Alt))
        {
            FullscreenRequested?.Invoke();
            e.Handled = true;
            return;
        }
        if (_transitioning && e.Key != Key.Escape)
        {
            e.Handled = true;
            return;
        }
        if (e.Key == Key.Space || e.Key == Key.Enter)
        {
            var sc = CurrentScene();
            if (sc != null && _lineIndex >= 0 && _lineIndex < sc.lines.Count)
            {
                var full = sc.lines[_lineIndex].text;
                if (_revealed < full.Length)
                {
                    _revealed = full.Length;
                    e.Handled = true;
                    return;
                }
                if (sc.lines[_lineIndex].choices.Count > 0)
                {
                    e.Handled = true;
                    return;
                }
            }
            Advance();
            e.Handled = true;
        }
        else if (e.Key == Key.Escape)
        {
            MenuRequested?.Invoke();
            e.Handled = true;
        }
        else if (e.Key == Key.Space && CurrentScene()?.lines.Count == 0 && !_finished)
        {
            // 标题画面：空格开始游戏
            if (!string.IsNullOrEmpty(_project.startSceneId))
                Navigate(_project.startSceneId);
            e.Handled = true;
        }
    }
}

public sealed class TransitionSpec
{
    public string type { get; set; } = "fade";
    public int duration { get; set; } = 450;
    public Color color { get; set; } = Colors.Black;
}
