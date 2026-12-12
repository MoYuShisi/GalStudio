using System;
using System.Collections.Generic;
using System.IO;
using System.Text.Json;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Threading;

namespace GalPlayer;

public class GameWindow : Window
{
    private readonly GalProject _project;
    private readonly AssetStore _assets;
    private readonly SaveManager _saves;
    private readonly AudioManager _audio;
    private readonly GameView _view;
    private readonly Border _overlay;
    private readonly StackPanel _panel;
    private bool _menuVisible;

    private readonly string _settingsPath;
    private bool _fullscreen = true;
    private bool _hasBounds;
    private int _bx, _by;
    private double _bw = 1280, _bh = 720;
    private double _defW = 1366, _defH = 768;

    private void LoadUserSettings()
    {
        try
        {
            if (!File.Exists(_settingsPath))
                return;
            using var doc = JsonDocument.Parse(File.ReadAllText(_settingsPath));
            var root = doc.RootElement;
            if (root.TryGetProperty("fullscreen", out var f))
                _fullscreen = f.GetBoolean();
            if (root.TryGetProperty("bgmVolume", out var b))
                _project.settings.bgmVolume = b.GetDouble();
            if (root.TryGetProperty("voice", out var v))
                _project.settings.voice = v.GetDouble();
            if (root.TryGetProperty("seVolume", out var s))
                _project.settings.seVolume = s.GetDouble();
            if (root.TryGetProperty("textSpeed", out var t))
                _project.settings.textSpeed = t.GetDouble();
            if (root.TryGetProperty("width", out var w) && root.TryGetProperty("height", out var h))
            {
                _bw = w.GetDouble();
                _bh = h.GetDouble();
                _hasBounds = true;
            }
            if (root.TryGetProperty("x", out var x) && root.TryGetProperty("y", out var y))
            {
                _bx = x.GetInt32();
                _by = y.GetInt32();
            }
        }
        catch
        {
        }
    }

    private void SaveUserSettings()
    {
        try
        {
            var data = new Dictionary<string, object?>
            {
                ["fullscreen"] = _fullscreen,
                ["bgmVolume"] = _project.settings.bgmVolume,
                ["voice"] = _project.settings.voice,
                ["seVolume"] = _project.settings.seVolume,
                ["textSpeed"] = _project.settings.textSpeed
            };
            if (_hasBounds)
            {
                data["width"] = _bw;
                data["height"] = _bh;
                data["x"] = _bx;
                data["y"] = _by;
            }
            File.WriteAllText(_settingsPath, JsonSerializer.Serialize(data, new JsonSerializerOptions { WriteIndented = true }));
        }
        catch
        {
        }
    }

    // 只在窗口处于普通状态时记录几何信息，全屏/刚切换时的临时值不会污染记忆
    private void CaptureNormalBounds()
    {
        if (_fullscreen || WindowState != WindowState.Normal)
            return;
        var b = Bounds;
        if (b.Width < 320 || b.Height < 240)
            return;
        _bw = b.Width;
        _bh = b.Height;
        _bx = Position.X;
        _by = Position.Y;
        _hasBounds = true;
    }

    private void ToggleFullscreen()
    {
        _fullscreen = !_fullscreen;
        if (_fullscreen)
        {
            // 进入全屏前记住普通窗口的位置和大小，退出时原样恢复
            CaptureNormalBounds();
            WindowState = WindowState.FullScreen;
        }
        else
        {
            WindowState = WindowState.Normal;
            RestoreWindowBounds();
        }
        SaveUserSettings();
        // 切换窗口状态后焦点会跑到窗口本身，必须交还给画面，否则键盘全部失效
        Dispatcher.UIThread.Post(() => _view.Focus(), DispatcherPriority.Input);
    }

    private void RestoreWindowBounds()
    {
        if (_hasBounds && _bw > 320 && _bh > 240)
        {
            Width = _bw;
            Height = _bh;
        }
        else
        {
            // 没有可信的历史位置时，用按画面比例算出的默认大小并居中
            Width = _defW;
            Height = _defH;
            var screen = Screens.ScreenFromWindow(this) ?? Screens.Primary;
            if (screen != null)
            {
                var s = screen.Scaling <= 0 ? 1 : screen.Scaling;
                var area = screen.WorkingArea;
                _bx = area.X + (int)((area.Width - _defW * s) / 2);
                _by = area.Y + (int)((area.Height - _defH * s) / 2);
                _hasBounds = true;
            }
        }
        // 部分系统从全屏切回普通窗口需要等一帧布局完成，再摆位置
        Dispatcher.UIThread.Post(() =>
        {
            if (WindowState == WindowState.Normal && _hasBounds)
                Position = new PixelPoint(_bx, _by);
        }, DispatcherPriority.Background);
    }

    public GameWindow(GalProject project)
    {
        _project = project;
        _settingsPath = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "GalStudio",
            Path.GetFileNameWithoutExtension(Environment.ProcessPath ?? "GalGame")
                + "-settings.json");
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(_settingsPath)!);
        }
        catch
        {
        }
        LoadUserSettings();
        Title = string.IsNullOrEmpty(project.name) ? "GalStudio" : project.name;
        double aspect = project.stage.w > 0 && project.stage.h > 0
            ? project.stage.w / (double)project.stage.h
            : 16.0 / 9.0;
        MinWidth = 900;
        MinHeight = 560;
        var defW = 1366.0;
        var defH = defW / aspect;
        var screen = Screens.Primary;
        if (screen != null)
        {
            var scaling = screen.Scaling <= 0 ? 1 : screen.Scaling;
            var availW = screen.WorkingArea.Width / scaling * 0.94;
            var availH = screen.WorkingArea.Height / scaling * 0.92;
            // 窗口大小按画面比例计算，窗口和画面比例一致才不会出现黑边
            var winW = Math.Max(900, Math.Min(availW, availH * aspect));
            var winH = winW / aspect;
            if (winH < 560)
            {
                winH = 560;
                winW = winH * aspect;
            }
            defW = winW;
            defH = winH;
        }
        _defW = defW;
        _defH = defH;
        Width = defW;
        Height = defH;
        WindowStartupLocation = WindowStartupLocation.CenterScreen;
        Background = Brushes.Black;

        _assets = new AssetStore(project);
        _saves = new SaveManager(project);
        _audio = new AudioManager(App.Vlc!);
        _view = new GameView(project, _assets, _saves, _audio, App.Vlc!);

        var grid = new Grid();
        grid.Children.Add(_view);
        _panel = new StackPanel
        {
            Spacing = 10,
            Width = 320,
            HorizontalAlignment = HorizontalAlignment.Center,
            VerticalAlignment = VerticalAlignment.Center
        };
        _overlay = new Border
        {
            Background = new SolidColorBrush(Color.Parse("#e6060a10")),
            IsVisible = false,
            Child = _panel
        };
        grid.Children.Add(_overlay);
        Content = grid;

        _view.MenuRequested += ToggleMenu;
        _view.ExitRequested += Close;
        _view.FullscreenRequested += () =>
        {
            ToggleFullscreen();
            HideMenu();
        };

        // 用隧道阶段捕获按键：无论焦点在画面还是按钮上，F11 / Alt+Enter 都能切回窗口
        AddHandler(KeyDownEvent, (_, e) =>
        {
            if (e.Key == Key.F11 ||
                (e.Key == Key.Enter && (e.KeyModifiers & KeyModifiers.Alt) == KeyModifiers.Alt))
            {
                ToggleFullscreen();
                e.Handled = true;
                return;
            }
            if (e.Key == Key.Escape)
            {
                ToggleMenu();
                e.Handled = true;
            }
        }, RoutingStrategies.Tunnel);

        Closed += (_, _) =>
        {
            CaptureNormalBounds();
            SaveUserSettings();
            _view.Dispose();
            _audio.Dispose();
            _assets.Dispose();
        };

        BuildMainMenu();
        _view.Start();
        _view.Focus();

        Opened += (_, _) =>
        {
            if (_fullscreen)
            {
                WindowState = WindowState.FullScreen;
            }
            else if (_hasBounds)
            {
                Width = _bw;
                Height = _bh;
                Position = new PixelPoint(_bx, _by);
            }
            // 没有记住的窗口位置时，保持构造时按画面比例算出的窗口大小，避免最大化导致黑边
        };
    }

    private static Button MakeButton(string text, Action action)
    {
        var btn = new Button
        {
            Content = text,
            HorizontalAlignment = HorizontalAlignment.Stretch,
            HorizontalContentAlignment = HorizontalAlignment.Center,
            Padding = new Thickness(12, 9),
            Background = new SolidColorBrush(Color.Parse("#1d2432")),
            Foreground = new SolidColorBrush(Color.Parse("#e6e9f2")),
            BorderBrush = new SolidColorBrush(Color.Parse("#3d5273")),
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(4),
            FontSize = 15
        };
        btn.Click += (_, _) => action();
        return btn;
    }

    private static TextBlock Header(string text) => new()
    {
        Text = text,
        FontSize = 22,
        FontWeight = FontWeight.SemiBold,
        Foreground = new SolidColorBrush(Color.Parse("#f0f3fa")),
        HorizontalAlignment = HorizontalAlignment.Center,
        Margin = new Thickness(0, 0, 0, 6)
    };

    private void ToggleMenu()
    {
        if (_menuVisible)
            HideMenu();
        else
            ShowMenu();
    }

    private void ShowMenu()
    {
        BuildMainMenu();
        _menuVisible = true;
        _overlay.IsVisible = true;
    }

    private void HideMenu()
    {
        _menuVisible = false;
        _overlay.IsVisible = false;
        _view.Focus();
    }

    private void BuildMainMenu()
    {
        _panel.Children.Clear();
        _panel.Children.Add(Header(_project.name));
        _panel.Children.Add(MakeButton("继续游戏", HideMenu));
        _panel.Children.Add(MakeButton("存档", () => ShowSlots(true)));
        _panel.Children.Add(MakeButton("读档", () => ShowSlots(false)));
        _panel.Children.Add(MakeButton("设置", ShowSettings));
        _panel.Children.Add(MakeButton(_fullscreen ? "退出全屏（F11）" : "进入全屏（F11）", () =>
        {
            ToggleFullscreen();
            HideMenu();
        }));
        _panel.Children.Add(MakeButton("回到标题", () =>
        {
            _view.ReturnToTitle();
            HideMenu();
        }));
        _panel.Children.Add(MakeButton("退出游戏", Close));
    }

    private void ShowSlots(bool save)
    {
        _panel.Children.Clear();
        _panel.Children.Add(Header(save ? "存档" : "读档"));
        for (var i = 1; i <= 3; i++)
        {
            var slot = i;
            var label = $"{i}  {_saves.Describe(i)}";
            _panel.Children.Add(MakeButton(label, () =>
            {
                if (save)
                {
                    _saves.Save(slot, _view.CaptureState());
                    BuildMainMenu();
                }
                else
                {
                    var data = _saves.Load(slot);
                    if (data != null)
                    {
                        _view.RestoreState(data);
                        HideMenu();
                    }
                }
            }));
        }
        _panel.Children.Add(MakeButton("返回", BuildMainMenu));
    }

    private void ShowSettings()
    {
        _panel.Children.Clear();
        _panel.Children.Add(Header("设置"));

        AddSlider("BGM 音量", 0, 1, _project.settings.bgmVolume, v =>
        {
            _project.settings.bgmVolume = v;
            _audio.BgmBase = v;
        });
        AddSlider("语音音量", 0, 1, _project.settings.voice, v =>
        {
            _project.settings.voice = v;
            _audio.VoiceVolume = v;
        });
        AddSlider("音效音量", 0, 1, _project.settings.seVolume, v =>
        {
            _project.settings.seVolume = v;
            _audio.SeVolume = v;
        });
        AddSlider("文字速度", 5, 120, _project.settings.textSpeed,
            v => _project.settings.textSpeed = v);

        _panel.Children.Add(MakeButton(_fullscreen ? "退出全屏（F11）" : "进入全屏（F11）", () =>
        {
            ToggleFullscreen();
            HideMenu();
        }));
        _panel.Children.Add(MakeButton("关闭", BuildMainMenu));
    }

    private void AddSlider(string label, double min, double max, double value, Action<double> onChange)
    {
        var text = new TextBlock
        {
            Text = $"{label}：{value:0.00}",
            Foreground = new SolidColorBrush(Color.Parse("#b9c2d6")),
            FontSize = 13
        };
        var slider = new Slider
        {
            Minimum = min,
            Maximum = max,
            Value = value,
            Height = 28
        };
        slider.PropertyChanged += (_, e) =>
        {
            if (e.Property == Slider.ValueProperty)
            {
                onChange(slider.Value);
                text.Text = $"{label}：{slider.Value:0.00}";
            }
        };
        _panel.Children.Add(text);
        _panel.Children.Add(slider);
    }
}
