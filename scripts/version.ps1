# Shared version helpers.
# The single source of truth is the VERSION field of
# project(AC3DTSBridge VERSION x.y.z LANGUAGES CXX) in CMakeLists.txt.
function Get-BridgeVersion {
 param([Parameter(Mandatory)][string]$ProjectRoot)
 $cmakeFile = Join-Path $ProjectRoot 'CMakeLists.txt'
 if (-not (Test-Path -LiteralPath $cmakeFile)) { throw "CMakeLists.txt not found: $cmakeFile" }
 $line = Select-String -LiteralPath $cmakeFile -Pattern '^\s*project\s*\(\s*AC3DTSBridge\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)\b' | Select-Object -First 1
 if (-not $line) { throw "Cannot read AC3DTSBridge VERSION from $cmakeFile" }
 return $line.Matches[0].Groups[1].Value
}

function Get-BridgeDistRelativePath {
 param([Parameter(Mandatory)][string]$Version)
 return "dist/windows/AC3-DTS Bridge $Version"
}

function Get-BridgeDistDirectory {
 param([Parameter(Mandatory)][string]$ProjectRoot, [Parameter(Mandatory)][string]$Version)
 return [System.IO.Path]::GetFullPath((Join-Path $ProjectRoot (Get-BridgeDistRelativePath -Version $Version)))
}

function Write-GitHubOutput {
 param([Parameter(Mandatory)][string]$Name, [Parameter(Mandatory)][string]$Value)
 if (-not $env:GITHUB_OUTPUT) { return }
 $encoding = New-Object System.Text.UTF8Encoding($false)
 [System.IO.File]::AppendAllText($env:GITHUB_OUTPUT, "$Name=$Value`n", $encoding)
}
