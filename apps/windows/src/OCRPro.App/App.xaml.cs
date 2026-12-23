using Microsoft.UI.Xaml;
using OCRPro.App.Services;

namespace OCRPro.App;

public partial class App : Application
{
    private Window? _window;

    public App()
    {
        InitializeComponent();
        // Stage 7: local-only crash log (never uploaded) under %LOCALAPPDATA%\OCRPro\logs.
        UnhandledException += (_, e) => WriteCrash(e.Exception);
        AppDomain.CurrentDomain.UnhandledException += (_, e) =>
        {
            if (e.ExceptionObject is Exception ex) WriteCrash(ex);
        };
        TaskScheduler.UnobservedTaskException += (_, e) => WriteCrash(e.Exception);
    }

    private static void WriteCrash(Exception exception)
    {
        try
        {
            var dir = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "OCRPro", "logs");
            Directory.CreateDirectory(dir);
            var line = $"=== {DateTimeOffset.Now:O} ==={Environment.NewLine}{exception}{Environment.NewLine}";
            File.AppendAllText(Path.Combine(dir, "crash.log"), line);
        }
        catch
        {
            // Diagnostics must never crash the app.
        }
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        var argv = Environment.GetCommandLineArgs();
        var selfTestIndex = Array.IndexOf(argv, "--self-test");
        if (selfTestIndex >= 0)
        {
            // Headless acceptance self-test (scripts/acceptance/windows_acceptance.ps1).
            var code = SelfTest.Run(argv, selfTestIndex + 1);
            Environment.Exit(code);
            return;
        }
        _window = new MainWindow();
        _window.Activate();
    }
}
