# Phase 7: reverse engineering helper (Ghidra headless).
#
# Ghidra and the JDK live in tools\_re (not in git): Ghidra 12.2 needs Java 25.
#   tools\_re\ghidra_12.2_PUBLIC   https://github.com/NationalSecurityAgency/ghidra/releases
#   tools\_re\jdk-25.*             https://adoptium.net (Temurin 25, zip)
# The Ghidra project goes to re\ghidra (not in git), exports to re\out.
#
# Usage (from the repository root):
#   & .\tools\re.ps1 -Import          # import + auto-analysis of game\FSIM.LBB (once, takes minutes)
#   & .\tools\re.ps1 -Script ExportGraphics.java
#   & .\tools\re.ps1 -Gui             # open the Ghidra user interface
#   & .\tools\re.ps1 -Query refs:00482d68-00482dc8,dec:0043af19 -QueryOut re\out\q.txt
param(
    [switch]$Import,
    [string]$Script = "",
    [string[]]$Query = @(),
    [string]$QueryOut = "",
    [string]$Binary = "FSIM.LBB",
    [switch]$Gui
)

$root = Split-Path -Parent $PSScriptRoot
$re = Join-Path $root "tools\_re"
$ghidra = Get-ChildItem $re -Directory -Filter "ghidra_*" | Select-Object -First 1
$jdk = Get-ChildItem $re -Directory -Filter "jdk-25*" | Select-Object -First 1
if (-not $ghidra -or -not $jdk) { throw "Ghidra or JDK 25 missing in $re" }
$env:JAVA_HOME = $jdk.FullName
$env:PATH = "$($jdk.FullName)\bin;$env:PATH"

$proj = Join-Path $root "re\ghidra"
$out = Join-Path $root "re\out"
# Ghidra's settings and cache next to the project: in the app-private
# %APPDATA%/%LOCALAPPDATA% of a packaged host its OSGi framework fails
# ("The data file must be inside the data dir").
$env:XDG_CONFIG_HOME = Join-Path $root "re\home\config"
$env:XDG_CACHE_HOME = Join-Path $root "re\home\cache"
New-Item -ItemType Directory -Force $proj, $out, $env:XDG_CONFIG_HOME, $env:XDG_CACHE_HOME | Out-Null
$headless = Join-Path $ghidra.FullName "support\analyzeHeadless.bat"

if ($Gui) {
    & (Join-Path $ghidra.FullName "ghidraRun.bat")
    return
}
if ($Import) {
    & $headless $proj Flanker -import (Join-Path $root "game\$Binary") -overwrite -analysisTimeoutPerFile 3600
}
if ($Query.Count -gt 0) {
    if (-not $QueryOut) { $QueryOut = Join-Path $out "query.txt" }
    & $headless $proj Flanker -process $Binary -noanalysis -readOnly `
        -scriptPath (Join-Path $root "tools\ghidra_scripts") -postScript Query.java $QueryOut @Query
}
if ($Script) {
    & $headless $proj Flanker -process $Binary -noanalysis -readOnly `
        -scriptPath (Join-Path $root "tools\ghidra_scripts") -postScript $Script $out
}
