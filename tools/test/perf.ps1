# Use of the GPU and the CPU and the memory of the simulator while it runs a recorded flight:
#   tools\test\perf.ps1 -Mission CAS_1.TRK -Keys "F12,25s" -Tag a
param([string]$Keys="F12,25s",[string]$Mission="CAS_1.TRK",[string]$Tag="a")
$began=Get-Date
$w=Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList "-NoProfile","-ExecutionPolicy","Bypass","-File","`"$PSScriptRoot\run.ps1`"","-Out","perf$Tag","-NoBuild","-Mission",$Mission,"-Keys","`"$Keys`""
Start-Sleep 12
$p=Get-Process FSIM.LBB -ErrorAction SilentlyContinue | ? { $_.StartTime -ge $began } | select -First 1
if(-not $p){ "no game"; exit }
$c0=$p.TotalProcessorTime.TotalSeconds
$g=(Get-Counter "\GPU Engine(pid_$($p.Id)_*engtype_3D)\Utilization Percentage" -SampleInterval 2 -MaxSamples 4 -ErrorAction SilentlyContinue).CounterSamples | % CookedValue
$p.Refresh(); $c1=$p.TotalProcessorTime.TotalSeconds
"$Tag GPU " + (($g | % { [math]::Round($_,1) }) -join " ") + " CPU s/8s: " + [math]::Round($c1-$c0,2) + " mem MB " + [math]::Round($p.WorkingSet64/1MB)
$w.WaitForExit(60000) | Out-Null
