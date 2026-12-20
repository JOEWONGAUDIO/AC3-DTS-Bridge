[CmdletBinding()]
param(
 [Parameter(Mandatory)][string]$QtRoot,
 [Parameter(Mandatory)][string]$FFmpegRoot,
 [Parameter(Mandatory)][string]$VcpkgRoot,
 [string]$Configuration = 'Release'
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'version.ps1')
$projectRoot = Split-Path $PSScriptRoot -Parent
$version = Get-BridgeVersion -ProjectRoot $projectRoot
$distRelative = Get-BridgeDistRelativePath -Version $version
$buildDir = Join-Path $projectRoot 'build/windows-native'
$destination = Join-Path $projectRoot $distRelative
function Invoke-Checked([string]$Program, [string[]]$Arguments) {
 & $Program @Arguments
 if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}
if (-not [Environment]::Is64BitOperatingSystem -or -not $IsWindows -and $PSVersionTable.PSEdition -eq 'Core') { throw 'Run on Windows x64 in a Visual Studio 2022 developer shell.' }
foreach ($entry in @("$QtRoot/bin/windeployqt.exe", "$FFmpegRoot/include/libavcodec/avcodec.h", "$VcpkgRoot/scripts/buildsystems/vcpkg.cmake")) {
 if (-not (Test-Path $entry)) { throw "Required dependency missing: $entry" }
}
$c2MetadataPath = Join-Path $FFmpegRoot 'share/bridge/dts-c2-fir.json'
$c2DllHashPath = Join-Path $FFmpegRoot 'share/bridge/avcodec-61.sha256'
if (-not (Test-Path $c2MetadataPath) -or -not (Test-Path $c2DllHashPath)) {
 throw 'This source requires the C2 FFmpeg SDK. Build it with scripts/build-windows-ffmpeg.sh before packaging; an old B-current DLL must not be reused.'
}
$expectedFir = Get-Content (Join-Path $projectRoot 'third_party/patches/dts-c2-fir.json') -Raw | ConvertFrom-Json
$sdkFir = Get-Content $c2MetadataPath -Raw | ConvertFrom-Json
function Get-NormalizedPatchSha256([string]$Path) {
 $text = [System.IO.File]::ReadAllText($Path, [System.Text.Encoding]::UTF8).Replace("`r`n", "`n")
 $hasher = [System.Security.Cryptography.SHA256]::Create()
 try { ([System.BitConverter]::ToString($hasher.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($text))) -replace '-', '').ToLowerInvariant() } finally { $hasher.Dispose() }
}
$patchPath = Join-Path $projectRoot 'third_party/patches/ffmpeg-7.1.2-dca-c2-lfe-analysis.patch'
$patchHash = Get-NormalizedPatchSha256 $patchPath
$ratePatchPath = Join-Path $projectRoot ("third_party/patches/" + $expectedFir.rate_fix_patch)
if (-not (Test-Path $ratePatchPath)) { throw "Missing DTS RATE consistency patch: $ratePatchPath" }
$ratePatchHash = Get-NormalizedPatchSha256 $ratePatchPath
$codecHash = (Get-FileHash (Join-Path $FFmpegRoot 'bin/avcodec-61.dll') -Algorithm SHA256).Hash.ToLowerInvariant()
if ($sdkFir.fir -ne 'C2' -or $sdkFir.coefficients_sha256 -ne $expectedFir.coefficients_sha256 -or
    $sdkFir.patch_sha256 -ne $patchHash -or $expectedFir.patch_sha256 -ne $patchHash -or
    -not $sdkFir.rate_fix -or $expectedFir.rate_fix -ne $true -or
    $expectedFir.rate_fix_patch_sha256 -ne $ratePatchHash -or $sdkFir.rate_fix_patch_sha256 -ne $ratePatchHash -or
    $codecHash -ne (Get-Content $c2DllHashPath -Raw).Trim()) {
 throw 'FFmpeg C2/RATE source/DLL fingerprint mismatch. Rebuild the FFmpeg SDK with scripts/build-windows-ffmpeg.sh before packaging.'
}
$env:PATH = "$QtRoot/bin;$FFmpegRoot/bin;" + $env:PATH
New-Item -ItemType Directory -Force $buildDir | Out-Null
Start-Transcript -Path (Join-Path $buildDir 'build-transcript.log') -Force
try {
 Invoke-Checked 'cmake' @('-S', $projectRoot, '-B', $buildDir, '-G', 'Visual Studio 17 2022', '-A', 'x64', "-DCMAKE_PREFIX_PATH=$QtRoot", "-DFFMPEG_ROOT=$FFmpegRoot", "-DCMAKE_TOOLCHAIN_FILE=$VcpkgRoot/scripts/buildsystems/vcpkg.cmake", '-DVCPKG_TARGET_TRIPLET=x64-windows', '-DBRIDGE_BUILD_LEGACY_QT_GUI=OFF', '-DBUILD_TESTING=ON')
 Invoke-Checked 'cmake' @('--build', $buildDir, '--config', $Configuration, '--parallel', '4')
 Invoke-Checked 'ctest' @('--test-dir', $buildDir, '-C', $Configuration, '--output-on-failure')
 $nativeDir = Join-Path $buildDir $Configuration
 Invoke-Checked 'dotnet' @('run', '--project', (Join-Path $projectRoot 'tests/windows/GuiContract/GuiContract.csproj'), '-c', $Configuration, '--', (Join-Path $nativeDir 'AC3DTSBridge.exe'), (Join-Path $buildDir 'gui-contract'))
 New-Item -ItemType Directory -Force $destination | Out-Null
 Copy-Item (Join-Path $nativeDir 'AC3DTSBridge.exe') $destination -Force
 Copy-Item (Join-Path $nativeDir 'AC3DTSBridgeEngine.exe') $destination -Force
 Copy-Item (Join-Path $projectRoot 'app/windows/native/assets') (Join-Path $destination 'Assets') -Recurse -Force
 Get-ChildItem $nativeDir -Filter '*.dll' | Copy-Item -Destination $destination -Force
 Invoke-Checked "$QtRoot/bin/windeployqt.exe" @('--release', '--no-translations', '--no-compiler-runtime', (Join-Path $destination 'AC3DTSBridgeEngine.exe'))
 # Stage imported non-Qt DLLs independently of IDE app-local deployment behavior.
 foreach ($pattern in @('avcodec-*.dll','avformat-*.dll','avutil-*.dll','swresample-*.dll')) { Get-ChildItem "$FFmpegRoot/bin" -Filter $pattern | Copy-Item -Destination $destination -Force }
 $installed = Join-Path $buildDir 'vcpkg_installed/x64-windows/bin'
 if (Test-Path $installed) { Get-ChildItem $installed -Filter '*.dll' | Copy-Item -Destination $destination -Force }
 # Include the MSVC runtime as DLLs; do not install or invoke a redistributable installer.
 $crtDirectory = if ($env:VCToolsRedistDir) { Get-ChildItem (Join-Path $env:VCToolsRedistDir 'x64') -Directory -Filter 'Microsoft.VC*.CRT' | Select-Object -First 1 } else { $null }
 if (-not $crtDirectory) { throw 'MSVC CRT redistributable directory unavailable. Use VS 2022 x64 Developer PowerShell.' }
 Get-ChildItem $crtDirectory.FullName -Filter '*.dll' | Copy-Item -Destination $destination -Force
 & (Join-Path $PSScriptRoot 'test-windows-dependencies.ps1') -AppDirectory $destination
 $licenses = Join-Path $destination 'licenses'; New-Item -ItemType Directory -Force $licenses | Out-Null
 Copy-Item "$projectRoot/third_party/licenses/*.txt" $licenses
 Copy-Item "$projectRoot/third_party/patches/ffmpeg-7.1.2-dca-*.patch" $licenses
 Copy-Item "$projectRoot/third_party/patches/dts-c2-fir.json" $licenses
 Copy-Item "$projectRoot/LICENSE", "$projectRoot/THIRD_PARTY_NOTICES.md", "$projectRoot/docs/WINDOWS-NATIVE-APP.md" $licenses
 # Preserve notices from resolved vcpkg packages.
 $share = Join-Path $buildDir 'vcpkg_installed/x64-windows/share'
 if (Test-Path $share) {
  Get-ChildItem $share -Recurse -File -Filter copyright | ForEach-Object { Copy-Item $_.FullName (Join-Path $licenses ($_.Directory.Name + '-copyright.txt')) }
 }
 $runtimeInfo = (& (Join-Path $destination 'AC3DTSBridgeEngine.exe') --dependency-info | ConvertFrom-Json)
 if ((Get-FileHash (Join-Path $destination 'avcodec-61.dll') -Algorithm SHA256).Hash.ToLowerInvariant() -ne $codecHash) { throw 'Packaged avcodec DLL does not match the verified C2 SDK.' }
 if ($LASTEXITCODE -ne 0 -or $runtimeInfo.ffmpegLicense -notmatch 'LGPL') { throw 'Expected a working LGPL shared FFmpeg runtime; dependency validation failed.' }
 $statusFile = Join-Path $buildDir 'vcpkg_installed/vcpkg/status'
 if (Test-Path $statusFile) { Copy-Item $statusFile (Join-Path $licenses 'vcpkg-status.txt') }
 $vcpkgCommit = 'unavailable'
 if (Get-Command git -ErrorAction SilentlyContinue) { $vcpkgCommit = (& git -C $VcpkgRoot rev-parse HEAD) }
 $versions = [ordered]@{
  generatedAt = (Get-Date).ToString('o'); windows = [Environment]::OSVersion.VersionString
  cmake = (& cmake --version | Select-Object -First 1); dotnet = (& dotnet --version)
  qt = (& "$QtRoot/bin/qmake.exe" -query QT_VERSION); ffmpegHeader = (Get-Content "$FFmpegRoot/include/libavutil/ffversion.h" -ErrorAction SilentlyContinue | Out-String).Trim()
  vcpkgCommit = $vcpkgCommit
  msvc = $env:VCToolsVersion; windowsSdk = $env:WindowsSDKVersion; runtimeInfo = $runtimeInfo
  ffmpegPatches = @('ffmpeg-7.1.2-dca-lfe-history.patch (upstream DTS LFE history fix)', 'ffmpeg-7.1.2-dca-c2-lfe-analysis.patch (tested C2 coefficients; int64 accumulation and saturation)', 'ffmpeg-7.1.2-dca-rate-consistency.patch (declared RATE covers actual frame rate)')
  dtsFir = $sdkFir; avcodecSha256 = $codecHash
  nativeUi = 'Win32 / Direct2D / DirectWrite / DWM / DirectComposition (C++20, no .NET or WinUI runtime)'
  validation = 'Build, CTest and native GUI contract executed by this script; GUI/IPC/hardware results require validate-windows.ps1 and manual hardware testing.'
 }
 $versions | ConvertTo-Json -Depth 6 | Set-Content (Join-Path $destination 'dependency-versions.json') -Encoding UTF8
 Get-ChildItem $destination -File -Recurse | Get-FileHash -Algorithm SHA256 | Select-Object Path,Hash | ConvertTo-Json | Set-Content (Join-Path $buildDir 'artifact-hashes.json') -Encoding UTF8
 Write-GitHubOutput -Name 'version' -Value $version
 Write-GitHubOutput -Name 'app_directory' -Value $distRelative
 Write-Host "Version: $version"
 Write-Host "Native Win32 app: $destination"
 Write-Host 'Next: scripts/validate-windows.ps1 (defaults to the staged directory for this version)'
} finally { Stop-Transcript }
