using System.IO;
using System.Windows;

namespace Wayfarer.Wpf;

public partial class App : Application
{
    public bool VerificationMode { get; set; }
    public static string FindRoot()
    {
        foreach (string start in new[] { Environment.CurrentDirectory, AppContext.BaseDirectory })
        {
            var dir = new DirectoryInfo(start);
            while (dir is not null)
            {
                bool sourceCheckout = Directory.Exists(Path.Combine(dir.FullName, "server")) &&
                                      File.Exists(Path.Combine(dir.FullName, "REBUILD_AND_RELEASE.md"));
                bool releaseArchive = File.Exists(Path.Combine(dir.FullName, "wgserver.exe")) &&
                                      Directory.Exists(Path.Combine(dir.FullName, "dats", "v1.11p"));
                if (sourceCheckout || releaseArchive)
                {
                    return dir.FullName;
                }
                dir = dir.Parent;
            }
        }
        return AppContext.BaseDirectory;
    }
    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);
        if (VerificationMode) return;
        string? Value(string name) { int index = Array.IndexOf(e.Args, name); return index >= 0 && index + 1 < e.Args.Length ? e.Args[index + 1] : null; }
        string root = FindRoot();
        bool sourceCheckout = Directory.Exists(Path.Combine(root, "server"));
        string state = Value("--state-dir") ??
            (sourceCheckout ? Path.Combine(root, "state", "client") :
             Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Wayfarer"));
        string defaultDataDirectory = sourceCheckout ? Path.Combine(root, "server", "dats", "v1.11p") :
                                                    Path.Combine(root, "dats", "v1.11p");
        try
        {
            MainWindow = new MainWindow(state,
                Value("--data-dir") ?? defaultDataDirectory);
            MainWindow.Show();
        }
        catch (Exception error) { MessageBox.Show(error.Message, "Wayfarer could not start", MessageBoxButton.OK, MessageBoxImage.Error); Shutdown(1); }
    }
}
