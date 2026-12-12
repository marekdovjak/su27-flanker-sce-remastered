# Builds (unless -NoBuild), starts a mission or a recorded flight in the window, presses keys,
# saves a picture after each (tools\wintest.ps1), then prints the matching lines of the log.
#   tools\test\run.ps1 -Out t1 -Mission T_FREEF.MIS -Keys "F2,Multiply,2s" -Log "models:"
# Pictures go to out\test\<Out> (or -OutRoot). Keys: names of System.Windows.Forms.Keys,
# "Shift+"/"Ctrl+" before them, "<seconds>s" waits. A test that presses F12 changes
# [Display] Renderer in game\flanker.ini: back it up first.
param([Parameter(Mandatory=$true)][string]$Out,[string]$OutRoot="",[string]$Mission="AIR1.MIS",[string]$Keys="F12",[switch]$Gl,[switch]$Joystick,[double]$Wait=2,[string]$Log="unexpected|shader",[switch]$NoBuild,[double]$KeyWait=0.4)
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$d = if ($OutRoot) { $OutRoot } else { "$root\out\test" }
Set-Location $root
if (Get-Process | ? { $_.ProcessName -match '^(SU27|FSIM|Flanker)' }) { "GAME RUNNING"; exit 1 }
if(-not $NoBuild){ $b = cmd /c ".\build.cmd Release"; $b | Select-String "error|warning C" | ForEach-Object Line; if($LASTEXITCODE){ "BUILD FAILED"; exit 1 } }
$h=@{OutDir="$d\$Out";Mission=$Mission;Keys=@($Keys -split "," | Where-Object {$_});Wait=$Wait;KeyWait=$KeyWait}
if($Gl){$h.Gl=$true}
if($Joystick){$h.Joystick=$true}
& "$root\tools\wintest.ps1" @h | ? { $_ -notmatch ' : window ' }
Select-String -Path "$root\game\shim_fsim.log" -Pattern $Log | Select-Object -Last 60 | ForEach-Object { $_.Line }
