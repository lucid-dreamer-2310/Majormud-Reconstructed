using System.IO;
using System.Windows;
using Wayfarer.Wpf;

namespace Wayfarer.Verify;

public static class Program
{
    [STAThread]
    public static int Main(string[] args)
    {
        int result = 0;
        System.Windows.Media.RenderOptions.ProcessRenderMode = System.Windows.Interop.RenderMode.SoftwareOnly;
        var app = new App { VerificationMode = true, ShutdownMode = ShutdownMode.OnExplicitShutdown }; app.InitializeComponent();
        app.Startup += async (_, _) =>
        {
            try
            {
                string root = App.FindRoot();
                if (args.Contains("--profiles")) ProfileVerification.Run(root);
                else if (args.Contains("--live")) await LiveVerification.RunAsync(root);
                else await UnitTests.RunAsync(root);
            }
            catch (Exception error) { Console.Error.WriteLine(error); result = 1; }
            finally { app.Shutdown(result); }
        };
        app.Run(); return result;
    }
}
