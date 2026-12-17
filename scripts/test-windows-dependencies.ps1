[CmdletBinding()]
param([Parameter(Mandatory)][string]$AppDirectory)
$ErrorActionPreference = 'Stop'
$AppDirectory = (Resolve-Path $AppDirectory).Path
$unresolved = [System.Collections.Generic.List[string]]::new()
$count = 0
foreach ($file in (Get-ChildItem $AppDirectory -Recurse -File | Where-Object { $_.Extension -in '.exe','.dll' })) {
 $output = & dumpbin.exe /nologo /dependents $file.FullName 2>&1
 if ($LASTEXITCODE -ne 0) { throw "Cannot inspect PE dependencies: $($file.FullName)" }
 $count++
 foreach ($line in $output) {
  $text = "$line".Trim()
  if ($text -notmatch '^[A-Za-z0-9_.-]+\.dll$' -or $text -match '^(api|ext)-ms-') { continue }
  if ((Test-Path (Join-Path $file.DirectoryName $text)) -or (Test-Path (Join-Path $AppDirectory $text)) -or (Test-Path (Join-Path "$env:SystemRoot/System32" $text))) { continue }
  $unresolved.Add("$($file.Name) -> $text")
 }
}
if ($unresolved.Count) { throw ('Unresolved non-system DLL dependencies: ' + ($unresolved -join '; ')) }
Write-Output "PASS: $count PE files; imported DLLs resolve in app directory or Windows System32/API sets."
