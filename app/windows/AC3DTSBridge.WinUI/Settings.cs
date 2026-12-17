using System.Text.Json;
using System.Text.Json.Serialization;
using Microsoft.Win32;
namespace Ac3DtsBridge;
public sealed class Settings
{
    public int SchemaVersion { get; set; } = 2;
    public string Codec { get; set; } = "ac3";
    public string InputId { get; set; } = "";
    public string OutputId { get; set; } = "";
    public bool Loopback { get; set; }
    public bool AutoEncode { get; set; }
    public bool MinimizeOnLogin { get; set; }
    public bool Ac3Gaming { get; set; }
    public double[] GainDb { get; set; } = [0,0,0,0,0,0];
    public bool OutputMeter { get; set; }
    public bool Reconnect { get; set; } = true;
    public int[] Mapping { get; set; } = [0, 1, 2, 3, 4, 5];
    private static readonly JsonSerializerOptions Json = new() { PropertyNameCaseInsensitive = true, PropertyNamingPolicy = JsonNamingPolicy.CamelCase, WriteIndented = true };
    private static string PathName => Path.Combine(Diagnostics.Root, "windows-settings.json");
    private bool writable = true;
    private string filePath = PathName;
    [JsonIgnore]
    public string LoadError { get; private set; } = "";
    public static Settings Load(string? path = null)
    {
        path ??= PathName;
        try
        {
            if (!File.Exists(path)) return new() { filePath = path };
            var value = JsonSerializer.Deserialize<Settings>(File.ReadAllText(path), Json) ?? throw new InvalidDataException("配置为空");
            value.filePath = path; Validate(value); return value;
        }
        catch (Exception e) { return new Settings { writable = false, filePath = path, LoadError = "配置无法读取，已保留原文件：" + e.Message }; }
    }
    public static void Validate(Settings value)
    {
        if (value.SchemaVersion != 2 || value.Codec is not ("ac3" or "dts") || value.Mapping is null || value.Mapping.Length != 6 || value.Mapping.Any(x => x < 0 || x >= 32) || value.Mapping.Distinct().Count() != 6 || value.GainDb is null || value.GainDb.Length != 6 || value.GainDb.Any(x => !double.IsFinite(x) || x < -12 || x > 12))
            throw new InvalidDataException("配置版本、编码格式或声道映射无效");
    }
    public void Save()
    {
        if (!writable) return;
        Validate(this); Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(filePath))!);
        string temporary = filePath + ".tmp";
        File.WriteAllText(temporary, JsonSerializer.Serialize(this, Json));
        File.Move(temporary, filePath, true);
    }
}
public readonly record struct StartupPolicy(bool Minimized, bool AutoEncode)
{
    public static StartupPolicy Resolve(Settings settings, bool login, bool smoke) =>
        new(!smoke && login && settings.MinimizeOnLogin,
            !smoke && (settings.AutoEncode || login && settings.MinimizeOnLogin));
}
public static class LoginStartup
{
    private const string Run = @"Software\Microsoft\Windows\CurrentVersion\Run";
    private const string Name = "AC3-DTS Bridge";
    private static string Command => "\"" + Environment.ProcessPath + "\" --login";
    public static bool Enabled
    {
        get { using var key = Registry.CurrentUser.OpenSubKey(Run); return key?.GetValue(Name) is string value && !string.IsNullOrWhiteSpace(value); }
    }
    public static void Set(bool enabled)
    {
        using var key = Registry.CurrentUser.CreateSubKey(Run, true) ?? throw new IOException("无法写入当前用户登录启动设置");
        if (enabled) key.SetValue(Name, Command, RegistryValueKind.String);
        else key.DeleteValue(Name, false);
    }
}
public static class Diagnostics
{
    public static string Root => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "AC3-DTS Bridge");
    public static void Log(string message)
    {
        try { Directory.CreateDirectory(Path.Combine(Root, "logs")); string path = Path.Combine(Root, "logs", "WinUI.log"); if (File.Exists(path) && new FileInfo(path).Length > 2_000_000) File.Move(path, path + ".previous", true); File.AppendAllText(path, DateTimeOffset.Now + " " + message + Environment.NewLine); } catch { }
    }
}
