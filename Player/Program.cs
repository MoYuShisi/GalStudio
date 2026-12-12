using System;
using System.IO;
using Avalonia;

namespace GalPlayer;

internal static class Program
{
    [STAThread]
    public static void Main(string[] args)
    {
        App.AutoStart = Array.Exists(args, a => a == "--start");
        AppDomain.CurrentDomain.UnhandledException += (_, e) => Log(e.ExceptionObject?.ToString() ?? "unknown");
        System.Threading.Tasks.TaskScheduler.UnobservedTaskException += (_, e) => Log(e.Exception.ToString());
        try
        {
            BuildAvaloniaApp().StartWithClassicDesktopLifetime(args);
        }
        catch (Exception ex)
        {
            Log(ex.ToString());
            throw;
        }
    }

    private static void Log(string text)
    {
        try
        {
            File.AppendAllText(Path.Combine(AppContext.BaseDirectory, "crash.log"),
                $"[{DateTime.Now:HH:mm:ss}] {text}\n");
        }
        catch
        {
        }
    }

    public static AppBuilder BuildAvaloniaApp() =>
        AppBuilder.Configure<App>()
            .UsePlatformDetect()
            .LogToTrace();
}
