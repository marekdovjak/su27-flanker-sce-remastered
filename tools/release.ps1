# Builds Release and packs the zip for a GitHub release into out\release\:
#   su27-flanker-sce-remastered-<version>.zip
#     Flanker.exe, flanker_shim.dll, README.md, LICENSE,
#     tools\install.py, tools\is3extract.py
# The version comes from src\common\version.h. No game file goes into the zip.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File tools\release.ps1 [-NoBuild]
param([switch]$NoBuild)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$h = Get-Content "$root\src\common\version.h" -Raw
if ($h -notmatch '#define FLANKER_VERSION_STRING "([^"]+)"') { throw "no FLANKER_VERSION_STRING in version.h" }
$version = $Matches[1]
$name = "su27-flanker-sce-remastered-$version"

if (-not $NoBuild) {
  & "$root\build.cmd" Release Rebuild
  if ($LASTEXITCODE -ne 0) { throw "build failed" }
}

foreach ($f in 'Flanker.exe', 'flanker_shim.dll') {
  $v = (Get-Item "$root\build\Release\$f").VersionInfo.ProductVersion
  if ($v -ne $version) { throw "$f has version $v, version.h says $version" }
}

$stage = "$root\out\release\$name"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory "$stage\tools" | Out-Null
Copy-Item "$root\build\Release\Flanker.exe", "$root\build\Release\flanker_shim.dll", "$root\README.md", "$root\LICENSE" $stage
Copy-Item "$root\tools\install.py", "$root\tools\is3extract.py" "$stage\tools"

$zip = "$root\out\release\$name.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path "$stage\*" -DestinationPath $zip
Get-ChildItem $stage -Recurse -File | ForEach-Object { $_.FullName.Substring($stage.Length + 1) }
$z = Get-Item $zip
"{0}  {1:N0} kB" -f $z.FullName, ($z.Length / 1kB)
"SHA-256 {0}" -f (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
