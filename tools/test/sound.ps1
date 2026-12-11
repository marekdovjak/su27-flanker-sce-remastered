# Is there sound? Starts a mission and prints twice a second the peak level of the simulator's
# audio session (AudioMeter.cs) with the state of the game's sound buffers.
#   tools\test\sound.ps1 -Mission AIR1.MIS -Sec 10
param([string]$Mission="AIR1.MIS",[int]$Sec=10,[string]$Keys="")
if (Get-Process | ? { $_.ProcessName -match '^(SU27|FSIM|Flanker)' }) { "GAME RUNNING"; exit }
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class M { [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint a,bool b,int p); [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr h,IntPtr a,byte[] b,int n,out IntPtr g);
 static IntPtr h; public static void Open(int p){ h=OpenProcess(0x410,false,p); } public static string R(int a,int n){ var b=new byte[n*4]; IntPtr g; if(!ReadProcessMemory(h,(IntPtr)a,b,b.Length,out g)) return "?"; var s=""; for(int i=0;i<n;i++) s+=BitConverter.ToUInt32(b,i*4).ToString("x")+" "; return s; } }
"@
Add-Type -TypeDefinition (Get-Content "$PSScriptRoot\AudioMeter.cs" -Raw)
$root=Split-Path -Parent (Split-Path -Parent $PSScriptRoot); $g="$root\game"; $began=Get-Date
Start-Process "$g\Flanker.exe" -ArgumentList "--fsim s0 d0 $(if($Mission -like "*.TRK"){"p"}else{"m"})`"$g\mission\$Mission`"" -WorkingDirectory $g
Start-Sleep -Milliseconds 1500; $p=Get-Process FSIM.LBB -ErrorAction SilentlyContinue | ? { $_.StartTime -ge $began } | select -First 1
if(-not $p){ "not running"; exit }
[M]::Open($p.Id)
for($i=0;$i -lt $Sec*2;$i++){ "$([Meter]::Peak([uint32]$p.Id)) t=$([math]::Round(((Get-Date)-$began).TotalSeconds,1)) flags462cc0=$([M]::R(0x462cc0,1)) hwo=$([M]::R(0x4647c8,1)) idx=$([M]::R(0x4647d4,1)) pos=$([M]::R(0x4828b0,2)) hdrflags=$([M]::R(0x4828d0,1))/$([M]::R(0x4828f0,1))/$([M]::R(0x482910,1))/$([M]::R(0x482930,1))"; Start-Sleep -Milliseconds 500 }
Stop-Process -Id $p.Id -Force; "stopped $($p.Id)"

