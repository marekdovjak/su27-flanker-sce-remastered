# Start a program, wait, and report what windows (and dialog texts) it shows,
# then stop only that process. Used for baseline checks of the original game.
#
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File tools\probe.ps1 <exe> [seconds] [workdir] [-Watch <exe>]
#   -Watch: inspect (and stop) this program instead, e.g. SU27.EXE when <exe> is the
#           launcher Flanker.exe, which starts SU27.EXE and exits. Only an instance
#           started after the probe began is touched.
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [int]$Seconds = 8,
    [string]$WorkDir = (Split-Path -Parent $Exe),
    [string]$Watch = "",
    [string]$Arguments = ""
)

Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class Win {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    static string Text(IntPtr h) { var s = new StringBuilder(1024); GetWindowText(h, s, 1024); return s.ToString(); }
    static string Cls(IntPtr h) { var s = new StringBuilder(256); GetClassName(h, s, 256); return s.ToString(); }
    public static List<string> Describe(uint pid) {
        var o = new List<string>();
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p != pid || !IsWindowVisible(h)) return true;
            RECT r; GetWindowRect(h, out r);
            RECT c0; GetClientRect(h, out c0);
            o.Add(string.Format("window [{0}] '{1}' {2}x{3} at {4},{5} (client {6}x{7})", Cls(h), Text(h), r.R - r.L, r.B - r.T, r.L, r.T, c0.R, c0.B));
            EnumChildWindows(h, (c, l2) => {
                var t = Text(c);
                RECT cr; GetWindowRect(c, out cr);
                if (t.Length > 0) o.Add(string.Format("   child [{0}] '{1}' {2}x{3} at {4},{5}", Cls(c), t, cr.R - cr.L, cr.B - cr.T, cr.L - r.L, cr.T - r.T));
                return true;
            }, IntPtr.Zero);
            return true;
        }, IntPtr.Zero);
        return o;
    }
}
"@

$began = Get-Date
if ($Arguments) {
    $p = Start-Process -FilePath $Exe -ArgumentList $Arguments -WorkingDirectory $WorkDir -PassThru
} else {
    $p = Start-Process -FilePath $Exe -WorkingDirectory $WorkDir -PassThru
}
"started pid $($p.Id): $Exe"
Start-Sleep -Seconds $Seconds
if ($Watch) {
    # Windows names the process "SU27" for SU27.EXE but "FSIM.LBB" for FSIM.LBB.
    $names = @($Watch, [IO.Path]::GetFileNameWithoutExtension($Watch))
    $w = Get-Process -Name $names -ErrorAction SilentlyContinue |
        Where-Object { $_.StartTime -ge $began } | Select-Object -First 1
    if (-not $w) { "no new $Watch process found"; exit }
    "watching pid $($w.Id): $($w.Path)"
    $p = $w
}
$p.Refresh()
if ($p.HasExited) {
    "process exited with code $($p.ExitCode)"
} else {
    [Win]::Describe([uint32]$p.Id) | ForEach-Object { $_ }
    Stop-Process -Id $p.Id -Force
    "stopped pid $($p.Id)"
}
