using Microsoft.UI;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text.Json;
using Windows.ApplicationModel.DataTransfer;
using Windows.Graphics;
namespace Ac3DtsBridge;
public sealed class Endpoint
{
    public string Id { get; set; } = "";
    public string Name { get; set; } = "";
    public int Channels { get; set; }
    public int Rate { get; set; }
    public bool Loopback { get; set; }
    public bool Ac3 { get; set; }
    public bool Dts { get; set; }
    public int[] Mapping { get; set; } = [0, 1, 2, 3, 4, 5];
    public string Problem { get; set; } = "";
}
public sealed partial class MainWindow : Window
{
    private readonly PipeClient engine;
    private readonly SessionCommands sessions;
    private readonly Settings settings;
    private readonly DispatcherTimer meterTimer = new() { Interval = TimeSpan.FromMilliseconds(33) };
    private readonly double[] target = [-60, -60, -60, -60, -60, -60], shown = [-60, -60, -60, -60, -60, -60];
    private readonly double[] outputTarget = [-60,-60,-60,-60,-60,-60], outputShown = [-60,-60,-60,-60,-60,-60];
    private uint soloMask, outputClips;
    private bool outputView, mixInitialized, mixDirty, mixSending, mixSavePending;
    private readonly SemaphoreSlim mixWrites = new(1,1);
    private long mixChangedAt;
    private ChannelMeter[] Meters => [FL,FR,Center,Lfe,SL,SR];
    private readonly bool smoke;
    private readonly bool autoEncode;
    private bool transitioning;
    private bool shutdownInProgress;
    private TrayIcon? tray;
    private bool connected, active, syncing, pending, closing, dtsAvailable, ac3Available, autoAttempted;
    private int state;
    private string mode = "", currentCodec = "", engineInfo = "", lastError = "", runtimeStats = "";
    private long lastState, requestedAt;
    private double latencyMs = -1;
    private bool ac3GamingRequested, ac3GamingActive;
    private bool engineSupportsAc3Game;
    private Endpoint? Input => InputBox.SelectedItem as Endpoint;
    private Endpoint? Output => OutputBox.SelectedItem as Endpoint;
    private bool CanUseCodec(string codec) => connected && Input is { Rate: 48000, Channels: >= 6, Problem: "" } input && Output is { } output && (!input.Loopback || input.Id != output.Id) && settings.Mapping.All(x => x < input.Channels) && (codec == "ac3" ? ac3Available && output.Ac3 : dtsAvailable && output.Dts);
    private bool CanStart => !active && !pending && !transitioning && CanUseCodec(settings.Codec) && (!settings.Ac3Gaming || settings.Codec != "ac3" || engineInfo.Length > 0);
    public MainWindow(bool smokeTest = false, bool login = false, string? pipeName = null, string? testSettingsPath = null)
    {
        smoke = smokeTest;
        settings = Settings.Load(smoke ? testSettingsPath ?? Path.Combine(Path.GetTempPath(), "ac3bridge-smoke-" + Guid.NewGuid() + ".json") : null);
        engine = new PipeClient(pipeName);
        sessions = new SessionCommands(engine.SendAsync);
        // Only an explicitly isolated mock pipe may exercise login auto-start
        // during smoke tests. Ordinary validation never starts hardware audio.
        autoEncode = StartupPolicy.Resolve(settings, login, smoke && pipeName is null).AutoEncode;
        InitializeComponent(); AppWindow.SetIcon(Path.Combine(AppContext.BaseDirectory, "Assets", "Bridge.ico")); ExtendsContentIntoTitleBar = true; SetTitleBar(DragRegion);
        outputView = settings.OutputMeter;
        foreach (var meter in Meters)
        {
            meter.GainDb = settings.GainDb[Array.IndexOf(Meters,meter)];
            meter.GainChanged += MixerGainChanged;
            meter.SoloChanged += MixerSoloChanged;
            meter.ClipClearRequested += ClearOutputClip;
        }
        var area = DisplayArea.GetFromWindowId(AppWindow.Id, DisplayAreaFallback.Primary).WorkArea;
        double scale = GetDpiForWindow(WinRT.Interop.WindowNative.GetWindowHandle(this)) / 96.0;
        AppWindow.Resize(new SizeInt32(Math.Min((int)(1160 * scale), area.Width - 32), Math.Min((int)(650 * scale), area.Height - 48)));
        if (AppWindow.Presenter is OverlappedPresenter presenter) presenter.IsMaximizable = true;
        AppWindow.TitleBar.ButtonBackgroundColor = Colors.Transparent;
        AppWindow.TitleBar.ButtonInactiveBackgroundColor = Colors.Transparent;
        AppWindow.TitleBar.ButtonForegroundColor = Microsoft.UI.ColorHelper.FromArgb(255, 240, 243, 251);
        engine.ConnectionChanged += value => DispatcherQueue.TryEnqueue(() => { if (shutdownInProgress) return; connected = value; if (!value) { sessions.Disconnected(); active = false; pending = false; mixInitialized = false; Array.Fill(target, -60); Array.Fill(outputTarget,-60); } Render(); });
        engine.Message += message => DispatcherQueue.TryEnqueue(() => OnMessage(message));
        engine.Error += message => DispatcherQueue.TryEnqueue(() => ShowError(message));
        meterTimer.Tick += (_, _) =>
        {
            if (Environment.TickCount64 - lastState > 1000) { Array.Fill(target, -60); Array.Fill(outputTarget,-60); }
            for (int i = 0; i < 6; i++) { shown[i] = Math.Max(target[i], shown[i] - 1.8); outputShown[i] = Math.Max(outputTarget[i], outputShown[i] - 1.8); }
            RenderMeters();
            if (mixDirty && !mixSending && connected && mixInitialized) _ = SendMixerAsync();
            if (mixSavePending && Environment.TickCount64 - mixChangedAt > 300) { mixSavePending = false; Save(); }
            if (pending && !transitioning && Environment.TickCount64 - requestedAt > 5000) { pending = false; Render(); }
        };
        if (!smoke)
        {
            try
            {
                tray = new TrayIcon(WinRT.Interop.WindowNative.GetWindowHandle(this), Path.Combine(AppContext.BaseDirectory, "Assets", "Bridge.ico"),
                    () => DispatcherQueue.TryEnqueue(RestoreWindow), () => DispatcherQueue.TryEnqueue(() => _ = ShutdownAndClose()));
            }
            catch (Exception e) { Diagnostics.Log("Tray initialization: " + e); ShowError("系统托盘不可用，将保留任务栏入口：" + e.Message); }
        }
        meterTimer.Start(); AppWindow.Closing += OnClosing; Render();
        if (settings.LoadError.Length > 0) ShowError(settings.LoadError);
        engine.Start();
    }
    private void OnMessage(JsonElement message)
    {
        if (shutdownInProgress) return;
        try
        {
            if (message.TryGetProperty("type", out var type))
            {
                if (type.GetString() == "devices")
                {
                    var options = new JsonSerializerOptions { PropertyNameCaseInsensitive = true };
                    var inputs = message.GetProperty("inputs").Deserialize<List<Endpoint>>(options) ?? [];
                    var outputs = message.GetProperty("outputs").Deserialize<List<Endpoint>>(options) ?? [];
                    syncing = true;
                    InputBox.ItemsSource = inputs; OutputBox.ItemsSource = outputs;
                    InputBox.SelectedItem = inputs.Find(x => x.Id == settings.InputId && x.Loopback == settings.Loopback);
                    OutputBox.SelectedItem = outputs.Find(x => x.Id == settings.OutputId);
                    syncing = false;
                    if (settings.InputId.Length > 0 && Input is null) ShowError("保存的输入设备当前不可用，请重新选择；不会自动切换设备。");
                    if (settings.OutputId.Length > 0 && Output is null) ShowError("保存的输出设备当前不可用，请重新选择。");
                }
                else if (type.GetString() == "info") { engineInfo = message.ToString(); engineSupportsAc3Game = message.TryGetProperty("ac3GameQueueVersion", out var gameVersion) && gameVersion.GetInt32() >= 1; Diagnostics.Log("Engine runtime: " + engineInfo); }
            }
            else if (message.TryGetProperty("state", out var s))
            {
                runtimeStats = message.ToString(); lastState = Environment.TickCount64; state = s.GetInt32(); active = message.GetProperty("active").GetBoolean();
                latencyMs = message.TryGetProperty("latencyMs", out var delay) && delay.TryGetDouble(out var measured) && double.IsFinite(measured) && measured >= 0 ? measured : -1;
                ac3GamingRequested = message.TryGetProperty("ac3GamingRequested", out var gamingRequested) && gamingRequested.GetBoolean();
                ac3GamingActive = message.TryGetProperty("ac3GamingActive", out var gamingActive) && gamingActive.GetBoolean();
                sessions.Status(active);
                mode = message.GetProperty("mode").GetString() ?? "";
                if (message.TryGetProperty("codec", out var codec) && codec.GetString() is "ac3" or "dts")
                {
                    currentCodec = codec.GetString()!;
                    if (active && mode == "start" && !transitioning) settings.Codec = currentCodec;
                }
                dtsAvailable = message.GetProperty("dtsAvailable").GetBoolean(); ac3Available = message.GetProperty("ac3Available").GetBoolean();
                var peaks = message.GetProperty("peaks").EnumerateArray().ToArray();
                if (peaks.Length == 6) for (int i = 0; i < 6; i++) target[i] = peaks[i].GetDouble();
                if (message.TryGetProperty("outputPeaks",out var output)) { var values = output.EnumerateArray().ToArray(); if(values.Length==6)for(int i=0;i<6;i++)outputTarget[i]=values[i].GetDouble(); }
                if (message.TryGetProperty("outputClips",out var clips))outputClips=clips.GetUInt32();
                if (!mixInitialized)
                {
                    if(active && message.TryGetProperty("gainDb",out var gains) && gains.GetArrayLength()==6)
                    {
                        settings.GainDb=gains.EnumerateArray().Select(x=>x.GetDouble()).ToArray();
                        soloMask=message.TryGetProperty("soloMask",out var solo)?solo.GetUInt32():0;
                        for(int i=0;i<6;i++){Meters[i].GainDb=settings.GainDb[i];Meters[i].IsSolo=(soloMask&(1u<<i))!=0;}
                    }
                    else mixDirty=true;
                    mixInitialized=true;
                }
                if (active || state == 4) pending = false;
                if (active) autoAttempted = true;
                string error = message.GetProperty("error").GetString() ?? "";
                if (error.Length > 0) ShowError(error);
            }
            else if (message.TryGetProperty("error", out var error)) { pending = false; ShowError(error.GetString() ?? "引擎请求失败"); }
            Render();
            if (autoEncode && !autoAttempted && CanStart)
            { autoAttempted = true; _ = StartSession(false); }
        }
        catch (Exception e) { syncing = false; Diagnostics.Log(e.ToString()); ShowError("引擎响应无法解析：" + e.Message); }
    }
    private void Render()
    {
        syncing = true;
        StateLabel.Text = !connected ? "连接引擎…" : state switch { 1 => "正在启动", 2 => "监听中", 3 => "直通中", 4 => "错误", 5 => "重新连接", _ => "待机" };
        if (connected && state == 3) StateLabel.Text += latencyMs >= 0 ? $" · 延迟 ≈ {latencyMs:0.0} ms" : " · 延迟 --";
        if (connected && state == 3 && currentCodec == "ac3" && ac3GamingRequested) StateLabel.Text += ac3GamingActive ? " · 游戏档" : " · 稳定档";
        StartLabel.Text = transitioning ? "请稍候…" : active && mode == "start" ? "停止直通" : "开始直通";
        ActionIcon.Glyph = active && mode == "start" ? "\uE71A" : "\uE768";
        StartButton.IsEnabled = connected && !pending && !transitioning && (active && mode == "start" || CanUseCodec(settings.Codec));
        StartButton.Background = Brush(active && mode == "start" ? "#D5164544" : "#B52A3544");
        StartButton.BorderBrush = Brush(active && mode == "start" ? "#8181EDCB" : "#204F5E70");
        SettingsButton.IsEnabled = !transitioning && !pending;
        InputBox.IsEnabled = OutputBox.IsEnabled = RefreshButton.IsEnabled = connected && !active && !pending && !transitioning;
        Ac3Button.IsEnabled = connected && ac3Available && !pending && !transitioning && (!active || mode == "start" && CanUseCodec("ac3"));
        DtsButton.IsEnabled = connected && dtsAvailable && !pending && !transitioning && (!active || mode == "start" && CanUseCodec("dts"));
        Ac3Button.Background = Brush(settings.Codec == "ac3" ? "#D5164544" : "#503C4857");
        DtsButton.Background = Brush(settings.Codec == "dts" ? "#D5164544" : "#503C4857");
        Ac3Button.BorderBrush = Brush(settings.Codec == "ac3" ? "#8181EDCB" : "#204F5E70");
        DtsButton.BorderBrush = Brush(settings.Codec == "dts" ? "#8181EDCB" : "#204F5E70");
        InputInfo.Text = Input is { } input ? $"{input.Channels} 声道 · {input.Rate / 1000.0:0.#} kHz" + (input.Problem.Length > 0 ? " · " + input.Problem : "") : "选择虚拟多声道输入或渲染端点回环";
        OutputInfo.Text = Output is { } output ? $"AC-3 {(output.Ac3 ? "✓" : "—")} / DTS {(output.Dts ? "✓" : "—")}" : "请选择数字输出";
        MonitorButton.Content = active && mode == "monitor" ? "停止监听" : "监听电平";
        MonitorButton.IsEnabled = connected && !pending && !transitioning && (active && mode == "monitor" || !active && Input is { Rate: 48000, Problem: "" });
        DetailLabel.Text = !connected ? "正在连接音频引擎…" : active ? state switch { 1 => "正在启动音频设备…", 5 => "正在重新连接原设备…", 2 => "仅监听输入电平", _ => settings.Codec == "ac3" ? "正在输出 AC-3" : "正在输出 DTS Core 5.1" } : CanUseCodec(settings.Codec) ? "设备就绪，点击开始" : "请选择可用的输入与数字输出";
        syncing = false;
        RenderMeters();
    }
    private void RenderMeters()
    {
        MeterTitle.Text = outputView ? "输出电平" : "输入电平";
        MeterView.Content = outputView ? "查看输入" : "查看输出";
        ToolTipService.SetToolTip(MeterTitle, outputView ? "增益与 Solo 后、编码前的输出 PCM 电平（dBFS）；红线为保持的过载记录" : "增益与 Solo 处理前的输入电平（dBFS）");
        var meters=Meters;
        for(int i=0;i<6;i++){meters[i].SetLevel(outputView?outputShown[i]:shown[i]);meters[i].SetOverload((outputClips&(1u<<i))!=0,outputView);}
    }
    private void MixerGainChanged(ChannelMeter sender)
    {
        settings.GainDb=Meters.Select(x=>x.GainDb).ToArray();
        mixDirty=true;mixSavePending=true;mixChangedAt=Environment.TickCount64;
    }
    private void MixerSoloChanged(ChannelMeter sender)
    {
        var meters=Meters;
        if(sender.IsSolo)foreach(var meter in meters)if(meter!=sender)meter.IsSolo=false;
        soloMask=0;for(int i=0;i<6;i++)if(meters[i].IsSolo)soloMask|=1u<<i;
        mixDirty=true;
    }
    private async Task SendMixerAsync()
    {
        await mixWrites.WaitAsync();
        mixDirty=false;mixSending=true;
        try { await engine.SendAsync("mix",new {gainDb=settings.GainDb.ToArray(),soloMask}); }
        catch(Exception ex){ShowError("声道控制失败："+ex.Message);}
        finally{mixSending=false;mixWrites.Release();}
    }
    private async void ClearOutputClip(ChannelMeter sender)
    {
        int channel=Array.IndexOf(Meters,sender);if(channel<0)return;
        await Command("clear-clips",new {mask=1u<<channel});
    }
    private void ToggleMeterView(object sender,RoutedEventArgs args)
    {
        outputView=!outputView;settings.OutputMeter=outputView;Save();RenderMeters();
    }
    [DllImport("user32.dll")] private static extern uint GetDpiForWindow(IntPtr window);
    [DllImport("user32.dll")] private static extern bool ShowWindow(IntPtr window, int command);
    [DllImport("user32.dll")] private static extern bool IsIconic(IntPtr window);
    public void ShowMinimized()
    {
        if (!smoke && tray is not null) AppWindow.Hide();
        else ShowWindow(WinRT.Interop.WindowNative.GetWindowHandle(this), 7);
    }
    public void RestoreWindow() { if (shutdownInProgress) return; AppWindow.Show(); ShowWindow(WinRT.Interop.WindowNative.GetWindowHandle(this), 9); Activate(); }
    private static SolidColorBrush Brush(string hex)
    {
        uint n = Convert.ToUInt32(hex[1..], 16); return new SolidColorBrush(Microsoft.UI.ColorHelper.FromArgb((byte)(n >> 24), (byte)(n >> 16), (byte)(n >> 8), (byte)n));
    }
    private void ShowError(string message) { if (shutdownInProgress || message == lastError) return; lastError = message; ErrorBar.Message = message; ErrorBar.Visibility = Visibility.Visible; ErrorBar.IsOpen = true; }
    private void ErrorClosed(InfoBar sender, InfoBarClosedEventArgs args) => ErrorBar.Visibility = Visibility.Collapsed;
    private void Save() { try { settings.Save(); } catch (Exception e) { ShowError("保存设置失败：" + e.Message); } }
    private async Task Command(string command, object? payload = null)
    { try { await engine.SendAsync(command, payload); } catch (Exception e) { pending = false; ShowError(e.Message); Render(); } }
    private async Task StartSession(bool monitor)
    {
        if (Input is not { } input || !monitor && !CanStart) return;
        if (!monitor && settings.Codec == "ac3" && settings.Ac3Gaming && !engineSupportsAc3Game) { ShowError("当前引擎不支持游戏档，请从系统托盘退出旧版，再重新启动新版程序。"); return; }
        lastError = ""; pending = true; requestedAt = Environment.TickCount64; Render();
        await SendMixerAsync();
        await Command(monitor ? "monitor" : "start", new { inputId = input.Id, outputId = Output?.Id ?? "", loopback = input.Loopback, codec = settings.Codec, mapping = settings.Mapping, reconnect = settings.Reconnect, ac3Gaming = settings.Ac3Gaming });
    }
    private void InputChanged(object sender, SelectionChangedEventArgs args)
    {
        if (syncing || Input is not { } input) return;
        autoAttempted = true; settings.InputId = input.Id; settings.Loopback = input.Loopback;
        if (input.Mapping.Length == 6 && input.Mapping.All(x => x >= 0) && input.Mapping.Distinct().Count() == 6) settings.Mapping = [.. input.Mapping];
        Save(); Render();
    }
    private void OutputChanged(object sender, SelectionChangedEventArgs args) { if (syncing || Output is not { } output) return; autoAttempted = true; settings.OutputId = output.Id; Save(); Render(); }
    private async void ChooseAc3(object sender, RoutedEventArgs e) => await SelectCodecAsync("ac3");
    private async void ChooseDts(object sender, RoutedEventArgs e) => await SelectCodecAsync("dts");
    private async Task SelectCodecAsync(string codec)
    {
        if (codec == settings.Codec || transitioning || pending) return;
        autoAttempted = true;
        if (!active) { settings.Codec = codec; Save(); Render(); return; }
        if (mode != "start" || !CanUseCodec(codec)) { ShowError("当前输出设备不支持所选格式"); return; }
        transitioning = true; pending = true; Render();
        try
        {
            await sessions.StopAsync();
            settings.Codec = codec; Save();
            transitioning = false; pending = false;
            await StartSession(false);
        }
        catch (Exception ex) { pending = false; ShowError("切换格式失败：" + ex.Message); }
        finally { transitioning = false; Render(); }
    }
    private async void RefreshDevices(object sender, RoutedEventArgs e) => await Command("devices");
    private async void ToggleStart(object sender, RoutedEventArgs e)
    {
        if (syncing || transitioning || pending) return;
        autoAttempted = true;
        if (active)
        {
            bool resume = mode == "monitor"; transitioning = true; pending = true; Render();
            try { await sessions.StopAsync(); transitioning = false; pending = false; if (resume) await StartSession(false); }
            catch (Exception ex) { pending = false; ShowError(ex.Message); }
            finally { transitioning = false; if (!resume) pending = false; Render(); }
        }
        else await StartSession(false);
    }
    private async void Monitor(object sender, RoutedEventArgs e)
    { if (active) await Command("stop"); else await StartSession(true); }
    private async void OpenSettings(object sender, RoutedEventArgs e)
    {
        try
        {
            var panel = new StackPanel { Spacing = 18, MinWidth = 480 };
            panel.Children.Add(new TextBlock { Text = "启动与连接", Foreground = Brush("#FF81EDCB"), FontSize = 16 });
            var login = new ToggleSwitch { Header = "登录时启动", IsOn = LoginStartup.Enabled };
            var minimized = new ToggleSwitch { Header = "登录时仅托盘启动并自动直通", IsOn = settings.MinimizeOnLogin, IsEnabled = login.IsOn };
            login.Toggled += (_, _) => minimized.IsEnabled = login.IsOn;
            var auto = new ToggleSwitch { Header = "启动后自动开启直通", IsOn = settings.AutoEncode };
            var reconnect = new ToggleSwitch { Header = "设备中断后尝试重新连接", IsOn = settings.Reconnect };
            panel.Children.Add(login);
            panel.Children.Add(minimized);
            panel.Children.Add(new TextBlock { Text = "开启后，登录时不弹出主界面，使用已保存的设备和格式自动直通；可从系统托盘恢复窗口。", TextWrapping = TextWrapping.Wrap, MaxWidth = 520, Foreground = Brush("#FF9BA9BF") });
            var startupSettings = new Button { Content = "管理 Windows 登录启动" }; startupSettings.Click += (_, _) => Open("ms-settings:startupapps"); panel.Children.Add(startupSettings);
            panel.Children.Add(auto); panel.Children.Add(reconnect);
            panel.Children.Add(new TextBlock { Text = "游戏延迟", FontSize = 16, Foreground = Brush("#FF81EDCB") });
            var gaming = new ToggleSwitch { Header = "AC3 游戏低延迟（实验）", IsOn = settings.Ac3Gaming, IsEnabled = !active };
            panel.Children.Add(gaming);
            panel.Children.Add(new TextBlock { Text = "停止直通后可切换，下次开始生效。减少预填等待，编码音质参数不变；重负载时更容易断音。出现欠载后，本次会话自动用稳定档恢复。仅支持小缓冲录制输入；首次会先发送静音预热，实际降幅以顶部数值为准。", TextWrapping = TextWrapping.Wrap, MaxWidth = 520, Foreground = Brush("#FF9BA9BF") });
            panel.Children.Add(new TextBlock { Text = "多声道输入", FontSize = 16, Foreground = Brush("#FF81EDCB") });
            panel.Children.Add(new TextBlock { Text = "5.1 编码需要至少六声道、48 kHz 的输入设备。可选择虚拟音频录制端点或多声道渲染端点的 Loopback。普通双声道 VB-CABLE 无法提供独立 5.1。", TextWrapping = TextWrapping.Wrap, MaxWidth = 520, Foreground = Brush("#FF9BA9BF") });
            var sound = new Button { Content = "打开 Windows 声音设置" }; sound.Click += (_, _) => Open("ms-settings:sound"); panel.Children.Add(sound);
            panel.Children.Add(new TextBlock { Text = "输入声道映射", FontSize = 16, Foreground = Brush("#FF81EDCB") });
            var channels = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8 };
            string[] labels = ["FL", "FR", "C", "LFE", "SL", "SR"]; var numbers = new NumberBox[6];
            for (int i = 0; i < 6; i++) { numbers[i] = new NumberBox { Header = labels[i], Value = settings.Mapping[i] + 1, Minimum = 1, Maximum = 32, Width = 76, IsEnabled = !active, SpinButtonPlacementMode = NumberBoxSpinButtonPlacementMode.Hidden }; channels.Children.Add(numbers[i]); }
            panel.Children.Add(channels);
            panel.Children.Add(new TextBlock { Text = "诊断", FontSize = 16, Foreground = Brush("#FF81EDCB") });
            panel.Children.Add(new TextBlock { Text = "AC-3 / DTS 都有编码及设备缓冲延迟，不承诺 10 ms 内。DTS 使用 C2 编码器；HDMI / S/PDIF 的驱动及功放兼容性需实机验证。", TextWrapping = TextWrapping.Wrap, MaxWidth = 520, Foreground = Brush("#FF9BA9BF") });
            var tools = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8 };
            var copy = new Button { Content = "复制诊断" }; copy.Click += (_, _) => { var data = new DataPackage(); data.SetText($"AC3-DTS Bridge Windows 0.1.8 C2\n{Environment.OSVersion}\nState={state}; connected={connected}; input={settings.InputId}; output={settings.OutputId}\n{engineInfo}\n{runtimeStats}"); Clipboard.SetContent(data); };
            var logs = new Button { Content = "日志文件夹" }; logs.Click += (_, _) => { Directory.CreateDirectory(Path.Combine(Diagnostics.Root, "logs")); Open(Path.Combine(Diagnostics.Root, "logs")); };
            tools.Children.Add(copy); tools.Children.Add(logs); panel.Children.Add(tools);
            var note = new TextBlock { Foreground = Brush("#FFE9C778"), TextWrapping = TextWrapping.Wrap }; panel.Children.Add(note);
            var dialog = new ContentDialog { XamlRoot = Root.XamlRoot, RequestedTheme = ElementTheme.Dark, Title = "设置", PrimaryButtonText = "保存", CloseButtonText = "取消", DefaultButton = ContentDialogButton.Primary, Content = new ScrollViewer { Content = panel, MaxHeight = 620, VerticalScrollBarVisibility = ScrollBarVisibility.Auto } };
            dialog.PrimaryButtonClick += (_, args) =>
            {
                var values = numbers.Select(x => x.Value).ToArray();
                if (values.Any(x => !double.IsFinite(x) || x != Math.Truncate(x) || x < 1 || x > 32) || values.Distinct().Count() != 6) { note.Text = "请输入六个不同的整数声道编号。"; args.Cancel = true; return; }
                try { autoAttempted = true; if (login.IsOn != LoginStartup.Enabled) LoginStartup.Set(login.IsOn); settings.AutoEncode = auto.IsOn; settings.MinimizeOnLogin = minimized.IsOn; settings.Reconnect = reconnect.IsOn; settings.Ac3Gaming = gaming.IsOn; settings.Mapping = values.Select(x => (int)x - 1).ToArray(); settings.Save(); }
                catch (Exception ex) { note.Text = ex.Message; args.Cancel = true; }
            };
            await dialog.ShowAsync(); Render();
        }
        catch (Exception ex) { ShowError(ex.Message); }
    }
    private static void Open(string path) { try { Process.Start(new ProcessStartInfo(path) { UseShellExecute = true }); } catch (Exception e) { Diagnostics.Log(e.Message); } }
    public async Task SaveSmokeEvidence(string path, bool exerciseSwitch = false)
    {
        bool startupMinimized = IsIconic(WinRT.Interop.WindowNative.GetWindowHandle(this)), switchVerified = false, autoStartedBeforeExercise = false, mixerVerified = false;
        try
        {
            await Task.Delay(6000);
            if (startupMinimized) { RestoreWindow(); await Task.Delay(500); }
            if (exerciseSwitch)
            {
                autoStartedBeforeExercise = active && state == 3;
                if (autoEncode && !autoStartedBeforeExercise) throw new InvalidOperationException("Minimized login did not auto-start the mock session");
                if (!active) await StartSession(false);
                await WaitForState(() => active && state == 3);
                var desired = settings.Codec == "ac3" ? "dts" : "ac3";
                await SelectCodecAsync(desired);
                await WaitForState(() => active && state == 3 && currentCodec == desired && !pending);
                var original = desired == "ac3" ? "dts" : "ac3";
                await SelectCodecAsync(original);
                await WaitForState(() => active && state == 3 && currentCodec == original && !pending);
                switchVerified = true;
                FL.TestGain(6);FL.TestSolo(true);
                if(!outputView)ToggleMeterView(MeterView,new RoutedEventArgs());
                await WaitForState(()=>!mixDirty && !mixSending && (outputClips&1)!=0);
                await Task.Delay(350);
                if((outputClips&1)==0)throw new InvalidOperationException("Output clip did not hold after the peak");
                await SaveWindowImage(path+".overload.png");
                FL.TestClearClip();
                await WaitForState(()=>(outputClips&1)==0);
                mixerVerified=true;
                FL.TestGain(0);FL.TestSolo(false);
                await WaitForState(()=>!mixDirty && !mixSending);
                if(outputView)ToggleMeterView(MeterView,new RoutedEventArgs());
                await Task.Delay(300);
            }
            await SaveWindowImage(path);
            File.WriteAllText(Path.GetFullPath(path) + ".json", JsonSerializer.Serialize(new { connected, xamlLoaded = true, state, autoEncodeSuppressed = smoke && !autoEncode, startupMinimized, autoStartedBeforeExercise, switchVerified, mixerVerified, width = Root.ActualWidth, height = Root.ActualHeight }));
        }
        catch (Exception e) { Diagnostics.Log(e.ToString()); }
        finally { await ShutdownAndClose(); }
    }
    private async Task SaveWindowImage(string path)
    {
            var bitmap = new Microsoft.UI.Xaml.Media.Imaging.RenderTargetBitmap();
            await bitmap.RenderAsync(Root);
            var pixels = await bitmap.GetPixelsAsync();
            using var reader = Windows.Storage.Streams.DataReader.FromBuffer(pixels);
            var bytes = new byte[pixels.Length]; reader.ReadBytes(bytes);
            string full = Path.GetFullPath(path); Directory.CreateDirectory(Path.GetDirectoryName(full)!);
            var folder = await Windows.Storage.StorageFolder.GetFolderFromPathAsync(Path.GetDirectoryName(full)!);
            var file = await folder.CreateFileAsync(Path.GetFileName(full), Windows.Storage.CreationCollisionOption.ReplaceExisting);
            using var stream = await file.OpenAsync(Windows.Storage.FileAccessMode.ReadWrite);
            var encoder = await Windows.Graphics.Imaging.BitmapEncoder.CreateAsync(Windows.Graphics.Imaging.BitmapEncoder.PngEncoderId, stream);
            encoder.SetPixelData(Windows.Graphics.Imaging.BitmapPixelFormat.Bgra8, Windows.Graphics.Imaging.BitmapAlphaMode.Premultiplied, (uint)bitmap.PixelWidth, (uint)bitmap.PixelHeight, 96, 96, bytes);
            await encoder.FlushAsync();
    }
    private static async Task WaitForState(Func<bool> ready)
    {
        var deadline = Environment.TickCount64 + 8000;
        while (!ready()) { if (Environment.TickCount64 > deadline) throw new TimeoutException("GUI session transition timed out"); await Task.Delay(25); }
    }
    private async void OnClosing(AppWindow sender, AppWindowClosingEventArgs args)
    {
        if (closing) return;
        args.Cancel = true;
        if (smoke) await ShutdownAndClose();
        else ShowMinimized();
    }
    private async Task ShutdownAndClose()
    {
        if (shutdownInProgress) return;
        shutdownInProgress = true; meterTimer.Stop();
        if(mixSavePending)
        {
            mixSavePending=false;
            try { Save(); } catch (Exception e) { Diagnostics.Log("Save on exit: " + e); }
        }
        try { await engine.ShutdownAsync(); } catch (Exception e) { Diagnostics.Log("Shutdown: " + e.Message); }
        try { await engine.DisposeAsync(); }
        catch (Exception e) { Diagnostics.Log("Engine dispose: " + e); }
        finally
        {
            tray?.Dispose(); tray = null;
            closing = true; Close();
        }
    }
}

