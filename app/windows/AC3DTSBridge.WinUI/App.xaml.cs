using Microsoft.UI.Xaml;
using System.Threading;
namespace Ac3DtsBridge;
public partial class App : Application
{
    private Window? window;
    private Mutex? instance;
    private EventWaitHandle? showWindow;
    private RegisteredWaitHandle? showRegistration;
    public App() { InitializeComponent(); UnhandledException += (_, e) => Diagnostics.Log(e.Message + Environment.NewLine + e.Exception); }
    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        var arguments = Environment.GetCommandLineArgs();
        instance = new Mutex(true, @"Local\AC3DTSBridge.GUI." + PipeClient.UserKey, out bool first);
        if (!first) { if (Array.IndexOf(arguments, "--login") < 0 && EventWaitHandle.TryOpenExisting(@"Local\AC3DTSBridge.Show." + PipeClient.UserKey, out var existing)) { using (existing) existing.Set(); } Exit(); return; }
        int smokeIndex = Array.IndexOf(arguments, "--smoke-test");
        bool smoke = smokeIndex >= 0, login = Array.IndexOf(arguments, "--login") >= 0;
        int pipeIndex = Array.IndexOf(arguments, "--test-pipe");
        string? testPipe = smoke && pipeIndex >= 0 && pipeIndex + 1 < arguments.Length ? arguments[pipeIndex + 1] : null;
        var policy = StartupPolicy.Resolve(Settings.Load(), login, smoke);
        int settingsIndex = Array.IndexOf(arguments, "--test-settings");
        var main = new MainWindow(smoke, login, testPipe, testPipe is not null && settingsIndex >= 0 && settingsIndex + 1 < arguments.Length ? arguments[settingsIndex + 1] : null);
        window = main;
        showWindow = new EventWaitHandle(false, EventResetMode.AutoReset, @"Local\AC3DTSBridge.Show." + PipeClient.UserKey);
        showRegistration = ThreadPool.RegisterWaitForSingleObject(showWindow, (_, _) => main.DispatcherQueue.TryEnqueue(main.RestoreWindow), null, Timeout.Infinite, false);
        window.Closed += (_, _) => { showRegistration?.Unregister(null); showWindow?.Dispose(); instance?.ReleaseMutex(); instance?.Dispose(); instance = null; };
        if (policy.Minimized || smoke && Array.IndexOf(arguments, "--test-minimized") >= 0) main.ShowMinimized();
        else window.Activate();
        if (smoke && smokeIndex + 1 < arguments.Length) _ = main.SaveSmokeEvidence(arguments[smokeIndex + 1], testPipe is not null && Array.IndexOf(arguments, "--test-switch") >= 0);
    }
}
