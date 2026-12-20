[CmdletBinding()]
param([string]$ISCC)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'version.ps1')
$projectRoot = Split-Path $PSScriptRoot -Parent
$version = Get-BridgeVersion -ProjectRoot $projectRoot
$distRelative = Get-BridgeDistRelativePath -Version $version
$distDirectory = Join-Path $projectRoot $distRelative
if (-not (Test-Path -LiteralPath (Join-Path $distDirectory 'AC3DTSBridge.exe'))) {
 throw "Staged application not found: $distDirectory. Run scripts/build-windows.ps1 first."
}
$candidates = [System.Collections.Generic.List[string]]::new()
if ($ISCC) { [void]$candidates.Add($ISCC) }
if (${env:ProgramFiles(x86)}) { [void]$candidates.Add((Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6/ISCC.exe')) }
if ($env:ProgramFiles) { [void]$candidates.Add((Join-Path $env:ProgramFiles 'Inno Setup 6/ISCC.exe')) }
if ($env:LOCALAPPDATA) { [void]$candidates.Add((Join-Path $env:LOCALAPPDATA 'Programs/Inno Setup 6/ISCC.exe')) }
$isccPath = $null
foreach ($candidate in $candidates) {
 if (Test-Path -LiteralPath $candidate) { $isccPath = (Resolve-Path -LiteralPath $candidate).Path; break }
}
if (-not $isccPath) {
 $command = Get-Command ISCC.exe -ErrorAction SilentlyContinue
 if ($command) { $isccPath = $command.Source }
}
if (-not $isccPath) { throw 'Inno Setup ISCC.exe not found. Install Inno Setup 6 or pass -ISCC <path>.' }
$installerScript = Join-Path $projectRoot 'installer/windows.iss'
& $isccPath "/DAppVersion=$version" $installerScript
if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE" }
# installer/windows.iss uses OutputDir=..\..\..\output relative to installer/, i.e. two levels above the project root.
$workspaceRoot = Split-Path -Parent (Split-Path -Parent $projectRoot)
$outputDirectory = Join-Path $workspaceRoot 'output'
$setupPath = Join-Path $outputDirectory "AC3-DTS-Bridge-$version-Windows-x64-Setup.exe"
if (-not (Test-Path -LiteralPath $setupPath)) { throw "Installer was not produced: $setupPath" }
$hash = (Get-FileHash -LiteralPath $setupPath -Algorithm SHA256).Hash.ToLowerInvariant()
$hashFile = Join-Path $outputDirectory "AC3-DTS-Bridge-$version-SHA256.txt"
Set-Content -LiteralPath $hashFile -Value ($hash + '  ' + (Split-Path -Leaf $setupPath)) -Encoding ASCII
Write-Host "Version: $version"
Write-Host "Installer: $setupPath"
Write-Host "SHA256: $hash"
