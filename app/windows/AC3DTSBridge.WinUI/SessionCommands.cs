namespace Ac3DtsBridge;
// Wait for the engine's actual stopped status before reopening exclusive output.
public sealed class SessionCommands(Func<string, object?, Task> send)
{
    private bool active;
    private TaskCompletionSource? stopped;
    public void Status(bool isActive)
    {
        active = isActive;
        if (!active) stopped?.TrySetResult();
    }
    public void Disconnected() { active = false; stopped?.TrySetException(new IOException("引擎已断开，无法切换编码格式")); }
    public async Task StopAsync()
    {
        if (!active) return;
        if (stopped is not null) throw new InvalidOperationException("正在停止当前音频会话");
        var completion = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        stopped = completion;
        try { await send("stop", null); await completion.Task.WaitAsync(TimeSpan.FromSeconds(8)); }
        finally { stopped = null; }
    }
}
