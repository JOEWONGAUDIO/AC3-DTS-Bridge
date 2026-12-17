using System.Diagnostics;
using System.IO.Pipes;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Text;
using System.Text.Json;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;
namespace Ac3DtsBridge;
public sealed class PipeClient : IAsyncDisposable
{
    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetNamedPipeServerProcessId(SafePipeHandle pipe, out uint processId);
    [DllImport("advapi32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool OpenProcessToken(IntPtr process, uint access, out SafeAccessTokenHandle token);
    private static void VerifyServerUser(NamedPipeClientStream stream)
    {
        if (!GetNamedPipeServerProcessId(stream.SafePipeHandle, out uint processId)) throw new IOException("无法验证引擎进程");
        using var process = Process.GetProcessById(checked((int)processId));
        if (!OpenProcessToken(process.Handle, 8, out var token)) throw new IOException("无法验证引擎用户");
        using (token)
        using (var identity = new WindowsIdentity(token.DangerousGetHandle()))
        using (var current = WindowsIdentity.GetCurrent())
            if (identity.User != current.User) throw new IOException("引擎不属于当前用户");
    }
    public static string UserKey => Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(WindowsIdentity.GetCurrent().User?.Value ?? throw new InvalidOperationException("无法取得用户 SID")))).ToLowerInvariant()[..16];
    public static string PipeName => "AC3DTSBridge.windows.v2." + UserKey;
    private readonly string name;
    private readonly Action<string> log;
    public PipeClient(string? pipeName = null, Action<string>? logger = null) { name = pipeName ?? PipeName; log = logger ?? Diagnostics.Log; }
    private readonly CancellationTokenSource lifetime = new();
    private readonly SemaphoreSlim writes = new(1, 1);
    private NamedPipeClientStream? pipe;
    private Task? loop;
    private long lastLaunch;
    public event Action<JsonElement>? Message;
    public event Action<bool>? ConnectionChanged;
    public event Action<string>? Error;
    public void Start() => loop ??= RunAsync(lifetime.Token);
    public async Task SendAsync(string command, object? payload = null)
    {
        await writes.WaitAsync(lifetime.Token);
        try
        {
            var current = pipe;
            if (current is null || !current.IsConnected) throw new IOException("引擎未连接");
            var fields = payload is null ? new Dictionary<string, JsonElement>() : JsonSerializer.Deserialize<Dictionary<string, JsonElement>>(JsonSerializer.Serialize(payload))!;
            fields["version"] = JsonSerializer.SerializeToElement(2); fields["command"] = JsonSerializer.SerializeToElement(command);
            var bytes = Encoding.UTF8.GetBytes(JsonSerializer.Serialize(fields) + "\n");
            using var timeout = CancellationTokenSource.CreateLinkedTokenSource(lifetime.Token); timeout.CancelAfter(2000);
            await current.WriteAsync(bytes, timeout.Token); await current.FlushAsync(timeout.Token);
        }
        finally { writes.Release(); }
    }
    public async Task ShutdownAsync()
    {
        var ended = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        void Changed(bool value) { if (!value) ended.TrySetResult(); }
        ConnectionChanged += Changed;
        try { await SendAsync("shutdown"); await ended.Task.WaitAsync(TimeSpan.FromSeconds(5)); }
        finally { ConnectionChanged -= Changed; }
    }
    private void LaunchEngine()
    {
        if (Environment.TickCount64 - lastLaunch < 5000) return;
        lastLaunch = Environment.TickCount64;
        string path = Path.Combine(AppContext.BaseDirectory, "AC3DTSBridgeEngine.exe");
        if (!File.Exists(path)) throw new FileNotFoundException("缺少 AC3DTSBridgeEngine.exe，请使用完整发布目录", path);
        Process.Start(new ProcessStartInfo(path, "--serve") { UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = AppContext.BaseDirectory })?.Dispose();
    }
    private async Task RunAsync(CancellationToken cancel)
    {
        while (!cancel.IsCancellationRequested)
        {
            NamedPipeClientStream? candidate = null;
            try
            {
                candidate = new NamedPipeClientStream(".", name, PipeDirection.InOut, PipeOptions.Asynchronous);
                try { await candidate.ConnectAsync(800, cancel); }
                catch (TimeoutException) { LaunchEngine(); await candidate.ConnectAsync(5000, cancel); }
                VerifyServerUser(candidate);
                pipe = candidate; ConnectionChanged?.Invoke(true);
                await SendAsync("devices"); await SendAsync("info");
                byte[] block = new byte[4096]; using var line = new MemoryStream();
                while (!cancel.IsCancellationRequested)
                {
                    using var timeout = CancellationTokenSource.CreateLinkedTokenSource(cancel); timeout.CancelAfter(4000);
                    int count = await candidate.ReadAsync(block, timeout.Token); if (count == 0) throw new IOException("引擎已断开");
                    for (int i = 0; i < count; i++)
                    {
                        if (block[i] == 10)
                        {
                            using var doc = JsonDocument.Parse(line.ToArray());
                            if (!doc.RootElement.TryGetProperty("version", out var version) || version.GetInt32() != 2) throw new IOException("引擎协议不兼容");
                            Message?.Invoke(doc.RootElement.Clone()); line.SetLength(0);
                        }
                        else { if (line.Length >= 65536) throw new IOException("引擎消息过大"); line.WriteByte(block[i]); }
                    }
                }
            }
            catch (Exception e) when (e is not OutOfMemoryException)
            { if (!cancel.IsCancellationRequested) { log(e.Message); Error?.Invoke(e.Message); } }
            finally
            {
                await writes.WaitAsync(); try { if (ReferenceEquals(pipe, candidate)) pipe = null; candidate?.Dispose(); } finally { writes.Release(); }
                ConnectionChanged?.Invoke(false);
            }
            try { await Task.Delay(1000, cancel); } catch (OperationCanceledException) { }
        }
    }
    public async ValueTask DisposeAsync()
    {
        lifetime.Cancel(); if (loop is not null) await loop; lifetime.Dispose(); writes.Dispose();
    }
}
