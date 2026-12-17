using Ac3DtsBridge;
using System.IO.Pipes;
using System.Text;
using System.Text.Json;
static void Check(bool pass, string message) { if (!pass) throw new Exception(message); }
var root = Path.Combine(Path.GetTempPath(), "ac3bridge-settings-" + Guid.NewGuid()); Directory.CreateDirectory(root);
try
{
    string path = Path.Combine(root, "settings.json"); var settings = Settings.Load(path);
    Check(!settings.AutoEncode && settings.Mapping.Length == 6, "Unsafe defaults");
    Check(!settings.MinimizeOnLogin, "Minimized login must default off");
    Check(!settings.Ac3Gaming, "Experimental queue profile must default off");
    Check(settings.GainDb.SequenceEqual(new double[6]) && !settings.OutputMeter,"Faders must default to center and input metering");
    settings.GainDb=[6,-6,0,1.5,-12,12];settings.OutputMeter=true;
    settings.MinimizeOnLogin = true;
    settings.Ac3Gaming = true;
    Check(StartupPolicy.Resolve(settings, true, false) == new StartupPolicy(true, true), "Minimized login must encode without an extra toggle");
    Check(StartupPolicy.Resolve(settings, false, false) == new StartupPolicy(false, false), "Manual launch must remain visible");
    Check(StartupPolicy.Resolve(settings, true, true) == new StartupPolicy(false, false), "Smoke must not start audio");
    settings.Codec = "dts"; settings.InputId = "输入-id"; settings.OutputId = "output-id"; settings.Loopback = true; settings.Save();
    var copy = Settings.Load(path); Check(copy.Codec == "dts" && copy.InputId == settings.InputId && copy.OutputId == settings.OutputId && copy.Loopback, "Endpoint/codec round-trip failed");
    Check(copy.MinimizeOnLogin, "Minimized login preference was not persisted");
    Check(copy.Ac3Gaming, "AC3 gaming queue preference was not persisted");
    Check(copy.GainDb.SequenceEqual(settings.GainDb) && copy.OutputMeter,"Mixer gain/view preferences were not persisted");
    SessionCommands? session = null;
    var commands = new List<string>();
    session = new SessionCommands((command, payload) => { commands.Add(command); return Task.CompletedTask; });
    session.Status(true);
    var stopping = session.StopAsync();
    Check(!stopping.IsCompleted && commands.SequenceEqual(new[] { "stop" }), "Switch did not wait for actual stopped state");
    session.Status(true); Check(!stopping.IsCompleted, "Active state incorrectly acknowledged stop");
    session.Status(false); await stopping; commands.Add("start:dts");
    Check(commands.SequenceEqual(new[] { "stop", "start:dts" }), "Codec transition order incorrect");
    session.Status(true); var disconnectedStop = session.StopAsync(); session.Disconnected();
    bool disconnectedRejected = false; try { await disconnectedStop; } catch (IOException) { disconnectedRejected = true; }
    Check(disconnectedRejected, "Disconnected stop must prevent restart");
    Console.WriteLine("PASS: minimized login/manual/smoke policies, preference persistence, stop acknowledgement and disconnect safety");
    copy.Mapping = [0, 0, 2, 3, 4, 5]; bool rejected = false; try { copy.Save(); } catch (InvalidDataException) { rejected = true; } Check(rejected, "Duplicate mapping accepted");
    foreach (string malformed in new[] { "not-json", "{\"SchemaVersion\":99}", "{\"SchemaVersion\":2,\"Codec\":\"unexpected\"}", "{\"schemaVersion\":2,\"gainDb\":[13,0,0,0,0,0]}", "{\"schemaVersion\":2,\"gainDb\":null}" })
    {
        File.WriteAllText(path, malformed); var invalid = Settings.Load(path); invalid.Save();
        Check(File.ReadAllText(path) == malformed && invalid.LoadError.Length > 0, "Invalid/future config was overwritten");
    }
    Console.WriteLine("PASS: DTS/Unicode endpoint persistence, safe defaults, duplicated mapping rejection, corrupt/future settings preservation");
    string name = "bc" + Guid.NewGuid().ToString("N")[..10];
    using var server = new NamedPipeServerStream(name, PipeDirection.InOut, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous);
    await using var client = new PipeClient(name, _ => { });
    var received = new TaskCompletionSource<JsonElement>(TaskCreationOptions.RunContinuationsAsynchronously);
    var overflow = new TaskCompletionSource<string>(TaskCreationOptions.RunContinuationsAsynchronously);
    client.Message += value => received.TrySetResult(value);
    client.Error += value => overflow.TrySetResult(value);
    client.Start(); await server.WaitForConnectionAsync().WaitAsync(TimeSpan.FromSeconds(3));
    using var reader = new StreamReader(server, Encoding.UTF8, false, 4096, true);
    var first = await reader.ReadLineAsync().WaitAsync(TimeSpan.FromSeconds(3));
    var second = await reader.ReadLineAsync().WaitAsync(TimeSpan.FromSeconds(3));
    Check(first!.Contains("devices") && second!.Contains("info"), "Connection handshake failed");
    await server.WriteAsync(Encoding.UTF8.GetBytes("{\"version\":2,"));
    await server.WriteAsync(Encoding.UTF8.GetBytes("\"state\":0,\"peaks\":[-60,-60,-60,-60,-60,-60]}\n"));
    var status = await received.Task.WaitAsync(TimeSpan.FromSeconds(3)); Check(status.GetProperty("peaks").GetArrayLength() == 6, "Fragmented message framing failed");
    var stopRead = reader.ReadLineAsync();
    await client.SendAsync("stop"); var stop = await stopRead.WaitAsync(TimeSpan.FromSeconds(3)); Check(stop!.Contains("stop"), "Command framing failed");
    await server.WriteAsync(Enumerable.Repeat((byte)'x', 65537).ToArray());
    Check((await overflow.Task.WaitAsync(TimeSpan.FromSeconds(3))).Contains("过大"), "Oversized message not rejected");
    Console.WriteLine("PASS: pipe handshake, fragmented JSON, command framing, bounded messages and cancellation (host-native .NET pipe transport)");
}
finally { Directory.Delete(root, true); }
