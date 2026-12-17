using System.Diagnostics;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
static void Check(bool condition,string message) { if(!condition)throw new Exception(message); }
if(args.Length!=2)throw new ArgumentException("GuiContract <app.exe> <evidence directory>");
string exe=Path.GetFullPath(args[0]),folder=Path.GetFullPath(args[1]);Directory.CreateDirectory(folder);
string name="AC3Bridge.gui.test."+Guid.NewGuid().ToString("N"),image=Path.Combine(folder,"compact-gui.png"),settings=Path.Combine(folder,"settings.json");
File.Delete(image);File.Delete(image+".json");
File.WriteAllText(settings,JsonSerializer.Serialize(new {schemaVersion=2,codec="ac3",inputId="test-input",outputId="test-output",mapping=new[]{0,1,2,3,4,5},minimizeOnLogin=true}));
using var server=new NamedPipeServerStream(name,PipeDirection.InOut,1,PipeTransmissionMode.Byte,PipeOptions.Asynchronous,4096,4096);
var start=new ProcessStartInfo(exe){UseShellExecute=false};
foreach(string value in new[]{"--smoke-test",image,"--test-pipe",name,"--test-settings",settings,"--login","--test-minimized","--test-switch"})start.ArgumentList.Add(value);
using var app=Process.Start(start) ?? throw new Exception("GUI launch failed");
using var cancel=new CancellationTokenSource(TimeSpan.FromSeconds(35));
bool active=false;string codec="ac3";var commands=new List<string>();var writes=new SemaphoreSlim(1);
double[] gainDb=new double[6];uint soloMask=0,clips=0;bool mixed=false,cleared=false,injected=false;
Task? heartbeat=null,stopAck=null;
try {
 await server.WaitForConnectionAsync(cancel.Token);
 var reader=new StreamReader(server,Encoding.UTF8,false,4096,true);
 var writer=new StreamWriter(server,new UTF8Encoding(false),4096,true){AutoFlush=true};
 async Task Send(object value) {
  await writes.WaitAsync(cancel.Token);
  try {await writer.WriteLineAsync(JsonSerializer.Serialize(value));}finally{writes.Release();}
 }
 Task Status()=>Send(new {version=2,state=active?3:0,active,mode=active?"start":"",codec,peaks=new[]{-12,-18,-24,-30,-36,-42},outputPeaks=new[]{-60,-60,-60,-60,-60,-60},outputClips=clips,gainDb,soloMask,error="",ac3Available=true,dtsAvailable=true});
 await Status();
 heartbeat=Task.Run(async()=>{while(!cancel.IsCancellationRequested){await Task.Delay(150,cancel.Token);await Status();}},cancel.Token);
 var restored=Task.Run(async()=>{
  IntPtr hwnd=IntPtr.Zero;
  for(int i=0;i<40 && hwnd==IntPtr.Zero;i++){await Task.Delay(50);app.Refresh();hwnd=app.MainWindowHandle;}
  Check(hwnd!=IntPtr.Zero && Native.IsIconic(hwnd),"Startup briefly showed a normal window or failed to minimize");
  var loginAgain=new ProcessStartInfo(exe){UseShellExecute=false};loginAgain.ArgumentList.Add("--login");
  using(var repeatedLogin=Process.Start(loginAgain)!){await repeatedLogin.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(5));}
  Check(Native.IsIconic(hwnd),"Repeated login launch unexpectedly restored the window");
  using var duplicate=Process.Start(new ProcessStartInfo(exe){UseShellExecute=false})!;
  await duplicate.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(5));
  await Task.Delay(250);
  Check(!Native.IsIconic(hwnd),"Second launch did not restore minimized instance");
 });
 while(!cancel.IsCancellationRequested) {
  var line=await reader.ReadLineAsync(cancel.Token);if(line is null)break;
  using var message=JsonDocument.Parse(line);string command=message.RootElement.GetProperty("command").GetString()!;
  if(command=="devices") {
   await Send(new {version=2,type="devices",inputs=new[]{new{id="test-input",name="多声道输入（模拟引擎）",channels=6,rate=48000,loopback=false,mapping=new[]{0,1,2,3,4,5},problem=""}},outputs=new[]{new{id="test-output",name="数字输出（模拟引擎）",channels=2,rate=48000,ac3=true,dts=true,problem=""}}});
  } else if(command=="info")await Send(new{version=2,type="info",engine="GUI contract mock: no hardware audio"});
  else if(command=="mix") {
   gainDb=message.RootElement.GetProperty("gainDb").EnumerateArray().Select(x=>x.GetDouble()).ToArray();soloMask=message.RootElement.GetProperty("soloMask").GetUInt32();
   if(gainDb[0]==6 && soloMask==1){mixed=true;if(!injected){clips|=1;injected=true;}}
   await Status();
  } else if(command=="clear-clips") {var mask=message.RootElement.GetProperty("mask").GetUInt32();Check(mask==1,"Clip reset targeted the wrong channel");clips&=~mask;cleared=true;await Status();}
  else if(command=="start") {
   Check(!active,"New codec started before old session released output");
   codec=message.RootElement.GetProperty("codec").GetString()!;commands.Add("start:"+codec);active=true;await Status();
  } else if(command=="stop") {
   commands.Add("stop");
   stopAck=Task.Run(async()=>{await Task.Delay(200,cancel.Token);active=false;await Status();});
  } else if(command=="shutdown") {commands.Add("shutdown");active=false;break;}
 }
 await restored;
 cancel.Cancel();if(heartbeat is not null)try{await heartbeat;}catch(OperationCanceledException){}
 if(stopAck is not null)await stopAck;
 writer.Dispose();reader.Dispose();server.Dispose();
 await app.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(10));
 Check(app.ExitCode==0 && File.Exists(image+".json"),"GUI smoke evidence missing");
 using var evidence=JsonDocument.Parse(File.ReadAllText(image+".json"));var result=evidence.RootElement;
 Check(result.GetProperty("connected").GetBoolean() && result.GetProperty("startupMinimized").GetBoolean() && result.GetProperty("autoStartedBeforeExercise").GetBoolean() && result.GetProperty("switchVerified").GetBoolean() && result.GetProperty("mixerVerified").GetBoolean(),"Minimized login, live codec switch or mixer UI failed");
 Check(mixed && cleared && soloMask==0 && gainDb.All(x=>x==0),"Mixer messages, clip clear or center reset failed");
 Check(result.GetProperty("height").GetDouble()<700,"Window is not compact");
 Check(commands.SequenceEqual(new[]{"start:ac3","stop","start:dts","stop","start:ac3","shutdown"}),"Unexpected session command order: "+string.Join(",",commands));
 File.WriteAllText(Path.Combine(folder,"gui-contract-result.txt"),"PASS: minimized login auto-start, manual restore, compact layout, bidirectional codec switching, live gain/solo, input/output view, clip hold/click reset, no hardware audio.\n"+string.Join(",",commands));
 Console.WriteLine(File.ReadAllText(Path.Combine(folder,"gui-contract-result.txt")));
} finally {
 cancel.Cancel();if(!app.HasExited){app.Kill();await app.WaitForExitAsync();}
}
static class Native {
 [DllImport("user32.dll")][return:MarshalAs(UnmanagedType.Bool)]public static extern bool IsIconic(IntPtr hwnd);
}
