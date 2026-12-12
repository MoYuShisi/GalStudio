using System;
using System.IO;
using System.Linq;
using System.Text.Json;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Styling;
using Avalonia.Themes.Fluent;
using LibVLCSharp.Shared;
namespace GalPlayer;

public class App : Application
{
    public static LibVLC? Vlc;
    public static bool AutoStart;

    public override void Initialize()
    {
        RequestedThemeVariant = ThemeVariant.Dark;
        Styles.Add(new FluentTheme());
    }

    public override void OnFrameworkInitializationCompleted()
    {
        if (ApplicationLifetime is IClassicDesktopStyleApplicationLifetime desktop)
        {
            try
            {
                InitLibVlc();
                var project = LoadProject();
                var window = new GameWindow(project);
                desktop.MainWindow = window;
                desktop.ShutdownMode = ShutdownMode.OnMainWindowClose;
                window.Show();
            }
            catch (Exception ex)
            {
                File.AppendAllText(Path.Combine(AppContext.BaseDirectory, "crash.log"),
                    $"[{DateTime.Now:HH:mm:ss}] init: {ex}\n");
                throw;
            }
        }
        base.OnFrameworkInitializationCompleted();
    }

    private static void InitLibVlc()
    {
        try
        {
            var native = Path.Combine(AppContext.BaseDirectory, "libvlc", "win-x64");
            if (Directory.Exists(native))
                Core.Initialize(native);
            else
                Core.Initialize();
            Vlc = new LibVLC("--no-video-title-show", "--quiet");
        }
        catch (Exception ex)
        {
            File.WriteAllText(Path.Combine(AppContext.BaseDirectory, "player.log"), ex.ToString());
        }
    }

    private static GalProject LoadProject()
    {
        try
        {
            var gal = Directory.GetFiles(AppContext.BaseDirectory, "*.gal")
                .OrderBy(f => f).FirstOrDefault();
            if (gal != null)
            {
                var json = File.ReadAllText(gal);
                var project = JsonSerializer.Deserialize<GalProject>(json, SaveManager.JsonOptions);
                if (project != null && project.scenes.Count > 0)
                    return project;
            }
        }
        catch (Exception ex)
        {
            File.WriteAllText(Path.Combine(AppContext.BaseDirectory, "player.log"), ex.ToString());
        }
        return FallbackProject();
    }

    private static GalProject FallbackProject()
    {
        var project = new GalProject { name = "GalStudio Game" };
        var scene = new GalScene { id = "sc_fallback", name = "启动" };
        scene.bg.type = "color";
        scene.bg.color = "#101018";
        var text = new GalElement
        {
            id = "el_fallback",
            type = "text",
            name = "提示",
            x = 260, y = 420, w = 1400, h = 240,
            text = "未找到 .gal 工程文件\n请把游戏 exe 与 .gal 放在同一目录",
            fontSize = 48, color = "#e8e8f0", align = "center", fillType = "none"
        };
        scene.elements.Add(text);
        var line = new GalLine { id = "ln_fallback", text = "未找到 .gal 工程文件。" };
        scene.lines.Add(line);
        project.scenes.Add(scene);
        project.titleSceneId = scene.id;
        project.startSceneId = scene.id;
        return project;
    }
}
