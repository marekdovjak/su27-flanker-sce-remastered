# Starts a mission, waits, reads the simulator's memory with a script, stops it. E.g. the
# drawing functions of the terrain's tile objects:
#   tools\test\peek.ps1 -Mission T_FTOFF.MIS -Wait 8 -Read '$p=[M]::D(0x465744); "{0:x}" -f $p'
# In -Read: [M]::D(addr) dword, [M]::S(addr) short, [M]::B(addr, n) bytes.
param([string]$Mission = "T_FTOFF.MIS", [double]$Wait = 8, [Parameter(Mandatory = $true)][string]$Read)
if (Get-Process | Where-Object { $_.ProcessName -match '^(SU27|FSIM|Flanker)' }) { "GAME RUNNING"; exit 1 }
if (-not ("M" -as [type])) {
    Add-Type @"
using System; using System.Runtime.InteropServices;
public static class M {
  [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint a, bool b, int p);
  [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr h, IntPtr a, byte[] b, int n, out IntPtr g);
  static IntPtr h;
  public static void Open(int p) { h = OpenProcess(0x410, false, p); }
  public static byte[] B(long a, int n) { var b = new byte[n]; IntPtr g; ReadProcessMemory(h, (IntPtr)a, b, n, out g); return b; }
  public static uint D(long a) { return BitConverter.ToUInt32(B(a, 4), 0); }
  public static short S(long a) { return BitConverter.ToInt16(B(a, 2), 0); }
}
"@
}
$g = "$(Split-Path -Parent (Split-Path -Parent $PSScriptRoot))\game"; $began = Get-Date
$mis = if ([IO.Path]::IsPathRooted($Mission)) { $Mission } else { Join-Path $g "mission\$Mission" }
$how = if ($mis -like "*.trk") { "p" } else { "m" }
Start-Process "$g\Flanker.exe" -ArgumentList "--fsim s0 d0 $how`"$mis`"" -WorkingDirectory $g
Start-Sleep -Milliseconds ([int]($Wait * 1000))
$p = Get-Process FSIM.LBB -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -ge $began } | Select-Object -First 1
if (-not $p) { "simulator not running"; exit 1 }
[M]::Open($p.Id)
try { & ([scriptblock]::Create($Read)) } finally { Stop-Process -Id $p.Id -Force; "stopped $($p.Id)" }
