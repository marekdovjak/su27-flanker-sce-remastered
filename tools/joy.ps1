# What winmm reports about the joysticks: the same calls the game makes
# (joyGetDevCaps, joyGetPosEx, joySetCapture). For finding out why the game
# does not see or misreads a joystick.
#
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File tools\joy.ps1 [-Watch seconds]
#   -Watch: print the position of every joystick that answers, 10 times a second.
#   -Flags: dwFlags for joyGetPosEx; the game uses 0x18F (X Y Z R buttons, JOY_RETURNRAWDATA).
#   -Capture: call joySetCapture and joyReleaseCapture on joystick 0 so many times,
#           each with a new window, as the editor does when its joystick dialog opens.
# Run it as a 32-bit process to see what the game sees:
#   C:\Windows\SysWOW64\WindowsPowerShell\v1.0\powershell.exe -File tools\joy.ps1
param([int]$Watch = 0, [string]$Flags = '0xFF', [int]$Capture = 0)

Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Joy {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Ansi)]
    public struct CAPS {
        public ushort wMid, wPid;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string szPname;
        public uint wXmin, wXmax, wYmin, wYmax, wZmin, wZmax, wNumButtons, wPeriodMin, wPeriodMax;
        public uint wRmin, wRmax, wUmin, wUmax, wVmin, wVmax, wCaps, wMaxAxes, wNumAxes, wMaxButtons;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string szRegKey;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string szOEMVxD;
    }
    [StructLayout(LayoutKind.Sequential)]
    public struct INFOEX {
        public uint dwSize, dwFlags, dwXpos, dwYpos, dwZpos, dwRpos, dwUpos, dwVpos, dwButtons, dwButtonNumber, dwPOV, dwReserved1, dwReserved2;
    }
    [DllImport("winmm.dll")] public static extern uint joyGetNumDevs();
    [DllImport("winmm.dll")] public static extern uint joySetCapture(IntPtr hwnd, uint id, uint period, bool changed);
    [DllImport("winmm.dll")] public static extern uint joyReleaseCapture(uint id);
    [DllImport("winmm.dll", CharSet = CharSet.Ansi)] public static extern uint joyGetDevCapsA(UIntPtr id, ref CAPS c, uint size);
    [DllImport("winmm.dll")] public static extern uint joyGetPosEx(uint id, ref INFOEX i);
    public static uint Caps(uint id, out CAPS c) { c = new CAPS(); return joyGetDevCapsA((UIntPtr)id, ref c, (uint)Marshal.SizeOf(typeof(CAPS))); }
    public static uint Pos(uint id, out INFOEX i) { i = new INFOEX(); i.dwSize = (uint)Marshal.SizeOf(typeof(INFOEX)); i.dwFlags = PosFlags; return joyGetPosEx(id, ref i); }
    public static uint PosFlags = 0xFF; public static CAPS LastCaps; public static INFOEX LastPos;
    public static uint Caps(uint id) { return Caps(id, out LastCaps); }
    public static uint Pos(uint id) { return Pos(id, out LastPos); }
}
"@

[Joy]::PosFlags = [Convert]::ToUInt32($Flags, 16)
"process: {0} bit, joyGetPosEx flags 0x{1:X}" -f ([IntPtr]::Size * 8), [Joy]::PosFlags
$n = [Joy]::joyGetNumDevs()
"joyGetNumDevs = $n"
$live = @()
for ($id = 0; $id -lt [Math]::Min($n, 16); $id++) {
    $rc = [Joy]::Caps($id); $c = [Joy]::LastCaps
    $rp = [Joy]::Pos($id); $i = [Joy]::LastPos
    if ($rc -eq 0) {
        "id {0}: caps ok '{1}' axes {2} buttons {3} X {4}..{5} Y {6}..{7} | pos -> {8}" -f $id, $c.szPname, $c.wNumAxes, $c.wNumButtons, $c.wXmin, $c.wXmax, $c.wYmin, $c.wYmax, $rp
    } elseif ($rp -eq 0 -or $id -lt 2) {
        "id {0}: caps -> {1} | pos -> {2}" -f $id, $rc, $rp
    }
    if ($rp -eq 0) {
        "        X {0} Y {1} Z {2} R {3} U {4} V {5} buttons {6:X} POV {7}" -f $i.dwXpos, $i.dwYpos, $i.dwZpos, $i.dwRpos, $i.dwUpos, $i.dwVpos, $i.dwButtons, $i.dwPOV
        $live += $id
    }
}
if ($Watch -gt 0) {
    $end = (Get-Date).AddSeconds($Watch)
    while ((Get-Date) -lt $end) {
        foreach ($id in $live) {
            $r = [Joy]::Pos($id); $i = [Joy]::LastPos
            "id {0} -> {1}  X {2,5} Y {3,5} Z {4,5} R {5,5} buttons {6:X}" -f $id, $r, $i.dwXpos, $i.dwYpos, $i.dwZpos, $i.dwRpos, $i.dwButtons
        }
        Start-Sleep -Milliseconds 100
    }
}
if ($Capture -gt 0) {
    Add-Type -AssemblyName System.Windows.Forms
    for ($k = 1; $k -le $Capture; $k++) {
        $f = New-Object System.Windows.Forms.Form
        $set = [Joy]::joySetCapture($f.Handle, 0, 100, $false)
        $rel = [Joy]::joyReleaseCapture(0)
        $f.Dispose()
        "capture {0}: joySetCapture -> {1}, joyReleaseCapture -> {2}" -f $k, $set, $rel
    }
}
