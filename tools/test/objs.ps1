# Reads the simulator's memory while a mission runs: the cockpit's origin and lists of the
# objects drawn (used for the widescreen cockpit).
param([string]$Mission="T_FREEF.MIS")
if (Get-Process | ? { $_.ProcessName -match '^(SU27|FSIM|Flanker)' }) { "GAME RUNNING"; exit }
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class M { [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint a,bool b,int p); [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr h,IntPtr a,byte[] b,int n,out IntPtr g);
 static IntPtr h; public static void Open(int p){ h=OpenProcess(0x410,false,p); } public static byte[] B(long a,int n){ var b=new byte[n]; IntPtr g; ReadProcessMemory(h,(IntPtr)a,b,n,out g); return b; } public static uint D(long a){ return BitConverter.ToUInt32(B(a,4),0);} public static short S(long a){ return BitConverter.ToInt16(B(a,2),0);} }
"@
$g="$(Split-Path -Parent (Split-Path -Parent $PSScriptRoot))\game"; $began=Get-Date
Start-Process "$g\Flanker.exe" -ArgumentList "--fsim s0 d0 m`"$g\mission\$Mission`"" -WorkingDirectory $g
Start-Sleep 4; $p=Get-Process FSIM.LBB -ErrorAction SilentlyContinue | ? { $_.StartTime -ge $began } | select -First 1
if(-not $p){ "not running"; exit }
[M]::Open($p.Id)
"origin463190=$([M]::S(0x463190)),$([M]::S(0x463192)) yawrows=" + ((0..7 | % { [M]::S(0x4631b8+$_*2) }) -join ",") + " flags4631b4=" + [M]::D(0x4631b4).ToString("x") + " camrect=" + ((0..7 | % { [M]::S(0x51aed4+$_*2) }) -join ",")
foreach($L in 0x4631f0,0x463220){ "list $($L.ToString('x'))"; for($q=$L;;$q+=4){ $o=[M]::D($q); if($o -eq 0){break}; $vt=[M]::D($o); "{0:x} vt {1:x} vis {2:x} draw {3:x} shorts {4}" -f $o,$vt,[M]::D($vt),[M]::D($vt+4),((0..9 | % { [M]::S($o+4+$_*2) }) -join ",") } }
"active: " + ((0..40 | % { $x=[M]::D(0x481648+$_*4); $x.ToString('x') }) -join " ")
Stop-Process -Id $p.Id -Force; "stopped $($p.Id)"
