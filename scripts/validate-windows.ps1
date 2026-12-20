[CmdletBinding()]
param([string]$AppDirectory, [switch]$SkipGui)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'version.ps1')
$projectRoot = Split-Path $PSScriptRoot -Parent
$version = Get-BridgeVersion -ProjectRoot $projectRoot
if ([string]::IsNullOrWhiteSpace($AppDirectory)) {
 $AppDirectory = Get-BridgeDistDirectory -ProjectRoot $projectRoot -Version $version
}
if (-not (Test-Path -LiteralPath $AppDirectory)) {
 throw "App directory not found: $AppDirectory. Expected the staged output for version $version from CMakeLists.txt; run scripts/build-windows.ps1 first."
}
$AppDirectory = (Resolve-Path -LiteralPath $AppDirectory).Path
$evidence = Join-Path $AppDirectory 'validation'; New-Item -ItemType Directory -Force $evidence | Out-Null
$name = 'AC3DTSBridge.windows.test.' + [guid]::NewGuid().ToString('N')
$process = Start-Process -FilePath (Join-Path $AppDirectory 'AC3DTSBridgeEngine.exe') -ArgumentList @('--serve','--ipc-name',$name) -PassThru -WindowStyle Hidden
$pipe = [System.IO.Pipes.NamedPipeClientStream]::new('.', $name, [System.IO.Pipes.PipeDirection]::InOut, [System.IO.Pipes.PipeOptions]::Asynchronous)
try {
 $pipe.Connect(10000)
 $reader = [System.IO.StreamReader]::new($pipe, [System.Text.Encoding]::UTF8, $false, 4096, $true)
 $writer = [System.IO.StreamWriter]::new($pipe, [System.Text.UTF8Encoding]::new($false), 4096, $true); $writer.AutoFlush = $true
 $stage = 'initial status'
 function Receive-Until([scriptblock]$Predicate) {
  for ($n=0; $n -lt 150; $n++) {
   $task = $reader.ReadLineAsync()
   if (-not $task.Wait(5000)) { throw "IPC read timed out during $stage" }
   if ($null -eq $task.Result) { throw 'IPC disconnected' }
   $value = $task.Result | ConvertFrom-Json
   if (& $Predicate $value) { return $value }
  }
  throw 'Expected IPC response was not received'
 }
 $status = Receive-Until { param($m) $null -ne $m.state }
 if ($status.version -ne 2 -or $status.active -or $status.peaks.Count -ne 6 -or @($status.peaks | Where-Object { $_ -ne -60 }).Count) { throw 'Invalid initial engine state' }
 if ($status.latencyMs -ne -1 -or $status.latencyScope -ne 'capture-to-iec-output') { throw 'Idle latency must be unavailable with an explicit measurement scope' }
 if ($status.latencyBreakdown.available -ne $false -or $status.capturePacketMaxFrames -ne 0 -or $status.primeSourceFrames -ne 0) { throw 'Idle latency detail must be unavailable without retained stream counters' }
 if ($status.ac3GamingRequested -or $status.ac3GamingActive) { throw 'Experimental gaming profile must default off' }
 $stage = 'reject malformed gaming profile before opening audio'
 $writer.WriteLine('{"version":2,"command":"start","codec":"ac3","inputId":"test","outputId":"test","ac3Gaming":"yes","mapping":[0,1,2,3,4,5]}')
 $null = Receive-Until { param($m) $m.error -like '*must be boolean*' }
 $stage = '{"version":2,"command":"mix","gainDb":[6,-6,0,1.5,-12,12],"soloMask":1}'
 $writer.WriteLine('{"version":2,"command":"mix","gainDb":[6,-6,0,1.5,-12,12],"soloMask":1}')
 $mixed = Receive-Until { param($m) $m.soloMask -eq 1 -and $m.gainDb[0] -eq 6 }
 if ($mixed.outputPeaks.Count -ne 6 -or $mixed.outputClips -ne 0) { throw 'Output meter/clip initial state invalid' }
 $stage = '{"version":2,"command":"mix","gainDb":[13,0,0,0,0,0],"soloMask":0}'
 $writer.WriteLine('{"version":2,"command":"mix","gainDb":[13,0,0,0,0,0],"soloMask":0}')
 $null = Receive-Until { param($m) $m.error -and $null -eq $m.state }
 $stage = '{"version":2,"command":"status"}'
 $writer.WriteLine('{"version":2,"command":"status"}')
 $null = Receive-Until { param($m) $m.soloMask -eq 1 -and $m.gainDb[0] -eq 6 }
 $stage = '{"version":2,"command":"clear-clips","mask":1}'
 $writer.WriteLine('{"version":2,"command":"clear-clips","mask":1}')
 $null = Receive-Until { param($m) $null -ne $m.state -and $m.outputClips -eq 0 }
 $stage = '{"version":2,"command":"mix","gainDb":[0,0,0,0,0,0],"soloMask":0}'
 $writer.WriteLine('{"version":2,"command":"mix","gainDb":[0,0,0,0,0,0],"soloMask":0}')
 $null = Receive-Until { param($m) $m.soloMask -eq 0 -and $m.gainDb[0] -eq 0 }
 $stage = '{"version":999,"command":"status"}'
 $writer.WriteLine('{"version":999,"command":"status"}')
 $reply = Receive-Until { param($m) $m.error -and $null -eq $m.state }
 if ($reply.error -notmatch 'protocol') { throw 'Protocol version rejection failed' }
 $stage = 'not-json'
 $writer.WriteLine('not-json')
 $null = Receive-Until { param($m) $m.error -and $null -eq $m.state }
 $stage = '{"version":2,"command":"start","inputId":"","outputId":""}'
 $writer.WriteLine('{"version":2,"command":"start","inputId":"","outputId":""}')
 $null = Receive-Until { param($m) $m.error -and $null -eq $m.state }
 $stage = '{"version":2,"command":"info"}'
 $writer.WriteLine('{"version":2,"command":"info"}')
 $info = Receive-Until { param($m) $m.type -eq 'info' }
 $info | ConvertTo-Json -Depth 6 | Set-Content (Join-Path $evidence 'engine-info.json') -Encoding UTF8
 $stage = '{"version":2,"command":"shutdown"}'
 $writer.WriteLine('{"version":2,"command":"shutdown"}')
 if (-not $process.WaitForExit(10000) -or $process.ExitCode -ne 0) { throw 'Engine shutdown failed' }
 'PASS: per-user named-pipe IPC, real silent meters, malformed JSON/version/no-device rejection, engine shutdown' | Set-Content (Join-Path $evidence 'ipc-result.txt')
} finally { $pipe.Dispose(); if (-not $process.HasExited) { $process.Kill(); $process.WaitForExit() }; $process.Dispose() }
if ($SkipGui) {
 'NOT RUN: GUI skipped explicitly; no GUI or GUI/engine acceptance is claimed.' | Set-Content (Join-Path $evidence 'gui-result.txt')
 Write-Host "PASS: engine IPC only. GUI/hardware validation NOT RUN. Evidence: $evidence"
 return
}
$image = Join-Path $evidence 'gui.png' 
foreach ($old in @($image, ($image + '.json'))) { if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old } }
$gui = Start-Process -FilePath (Join-Path $AppDirectory 'AC3DTSBridge.exe') -ArgumentList @('--smoke-test', ('"' + $image + '"')) -PassThru
if (-not $gui.WaitForExit(30000)) { $gui.Kill(); throw 'GUI smoke run timed out; close existing app instances first' }
if ($gui.ExitCode -ne 0 -or -not (Test-Path ($image + '.json'))) { throw 'GUI did not produce launch evidence' }
$result = Get-Content ($image + '.json') -Raw | ConvertFrom-Json
if (-not $result.connected -or -not $result.nativeUiLoaded -or -not (Test-Path $image)) { throw 'GUI/engine connection or native UI render failed' }
Write-Host "PASS: native GUI launch, own-window render and GUI/engine connection. Evidence: $evidence"
Write-Host 'Hardware playback, receiver lock, reconnect and login/reboot still require manual verification.'
