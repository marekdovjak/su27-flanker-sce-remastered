# Test helper for the simulator window: starts FSIM.LBB through the launcher,
# optionally resizes its window to given client sizes, saves a PNG of the window
# after each step, then stops the simulator it started.
#
# Usage (from the repository root):
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\wintest.ps1 -OutDir <dir> [-Gl] [-Sizes 1280x960,1600x900] [-Keys F1,F2] [-Wait 2] [-KeyWait 0.4]
# -Keys posts each key (WM_KEYDOWN/WM_KEYUP to the game's window, so nothing
# else on the desktop receives it) and saves a PNG after each one. Shift+F12 and
# the like work too (also Ctrl+): the modifier is held down only in the game's own
# keyboard state. Left@1.5 holds the key down for 1.5 s (in the cockpit the arrow
# keys turn the pilot's head, not the aircraft).
# In between, 5s waits for 5 seconds, 1600x900 resizes the window (client size) and
# Alt+Enter goes to full screen and back (a PNG then shows the picture from before:
# the graphics driver shows full screen past the desktop, DXGI desktop duplication
# sees it).
# -Mission: a file in game\MISSION or a full path. A .TRK (recorded flight, the
# game's demos) plays by itself.
param(
    [Parameter(Mandatory = $true)][string]$OutDir,
    [switch]$Gl,
    [string[]]$Sizes = @(),
    [double]$Wait = 2.0,    # seconds until the first picture (the simulator is up in about 1 s)
    [double]$KeyWait = 0.4, # seconds after each key
    [string]$Mission = "t_freef.mis",
    [string[]]$Keys = @(),
    [int]$Shots = 0,  # extra PNGs (2 s apart) after the last key
    [switch]$Joystick # fly with the joystick (the editor's "j"), calibrated in game\joywin.ini
)

$root = Split-Path -Parent $PSScriptRoot
$game = Join-Path $root "game"
New-Item -ItemType Directory -Force $OutDir | Out-Null

Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class FW {
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  [DllImport("user32.dll")] public static extern IntPtr FindWindow(string c, string t);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, string t);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint c, uint t);
  [DllImport("user32.dll")] static extern bool AttachThreadInput(uint a, uint b, bool on);
  [DllImport("user32.dll")] static extern bool GetKeyboardState(byte[] s);
  [DllImport("user32.dll")] static extern bool SetKeyboardState(byte[] s);
  [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
  // Detaching resets the state, so stay attached while Shift (or Ctrl) is down.
  public static bool Shift(IntPtr h, bool down, int vk = 0x10, int left = 0xA0) {
    uint pid, t = GetWindowThreadProcessId(h, out pid), me = GetCurrentThreadId();
    if (down && !AttachThreadInput(me, t, true)) return false;
    byte[] s = new byte[256];
    bool ok = GetKeyboardState(s);
    s[vk] = s[left] = (byte)(down ? 0x80 : 0);
    ok = ok && SetKeyboardState(s);
    if (!down) AttachThreadInput(me, t, false);
    return ok;
  }
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int hh, uint f);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
[FW]::SetProcessDpiAwarenessContext([IntPtr](-4)) | Out-Null

function Save-Window([IntPtr]$h, [string]$name) {
    $r = New-Object FW+RECT; [FW]::GetWindowRect($h, [ref]$r) | Out-Null
    $c = New-Object FW+RECT; [FW]::GetClientRect($h, [ref]$c) | Out-Null
    $bmp = New-Object Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
    $g = [Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
    [FW]::PrintWindow($h, $dc, 2) | Out-Null
    $g.ReleaseHdc($dc); $g.Dispose()
    $file = Join-Path $OutDir "$name.png"
    $bmp.Save($file); $bmp.Dispose()
    "  $name : window $($r.R - $r.L)x$($r.B - $r.T), client $($c.R)x$($c.B) -> $file"
}

$mis = if ([IO.Path]::IsPathRooted($Mission)) { $Mission } else { Join-Path $game "mission\$Mission" }
$how = if ($mis -like "*.trk") { "p" } else { "m" }  # play the recorded flight / fly the mission
$args = "--fsim $(if ($Joystick) {'j '})$(if ($Gl) {'g '})s0 d0 $how`"$mis`""
$began = Get-Date
Start-Process -FilePath (Join-Path $game "Flanker.exe") -ArgumentList $args -WorkingDirectory $game
Start-Sleep -Milliseconds ([int]($Wait * 1000))
$p = Get-Process -Name "FSIM.LBB" -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -ge $began } | Select-Object -First 1
if (-not $p) { "simulator not running"; exit 1 }
"simulator pid $($p.Id) ($(if ($Gl) {'OpenGL'} else {'software'}))"
try {
    # the simulator's own top window (another copy of the game may be running)
    $h = [IntPtr]::Zero
    do {
        $h = [FW]::FindWindowEx([IntPtr]::Zero, $h, "Flanker", [NullString]::Value)
        $owner = 0; if ($h -ne [IntPtr]::Zero) { [FW]::GetWindowThreadProcessId($h, [ref]$owner) | Out-Null }
    } while ($h -ne [IntPtr]::Zero -and $owner -ne $p.Id)
    if ($h -eq [IntPtr]::Zero) { "simulator window not found" ; return }
    Save-Window $h "start"
    function Set-Client([string]$s) {
        $w, $hh = $s -split "x" | ForEach-Object { [int]$_ }
        [FW]::ShowWindow($h, 4) | Out-Null  # SW_SHOWNOACTIVATE: not maximized
        # client size -> window size: add the current frame
        $r = New-Object FW+RECT; [FW]::GetWindowRect($h, [ref]$r) | Out-Null
        $c = New-Object FW+RECT; [FW]::GetClientRect($h, [ref]$c) | Out-Null
        $fw = ($r.R - $r.L) - $c.R; $fh = ($r.B - $r.T) - $c.B
        [FW]::SetWindowPos($h, [IntPtr]::Zero, 100, 100, $w + $fw, $hh + $fh, 0x14) | Out-Null  # NOZORDER|NOACTIVATE
    }
    foreach ($s in $Sizes) {
        Set-Client $s
        Start-Sleep -Seconds 2
        Save-Window $h "client_$s"
    }
    $n = 0
    foreach ($k in $Keys) {
        if ($k -match '^[\d.]+s$') { Start-Sleep -Milliseconds ([int]([double]($k.TrimEnd('s')) * 1000)); continue }
        $n++
        if ($k -match '^\d+x\d+$' -or $k -eq 'Alt+Enter') {
            if ($k -eq 'Alt+Enter') { [FW]::PostMessage($h, 0x104, [IntPtr]13, [IntPtr]0x201C0001) | Out-Null } else { Set-Client $k }
            Start-Sleep -Milliseconds ([int]($KeyWait * 1000 + 500))
            Save-Window $h ("key{0}_{1}" -f $n, $k)
            continue
        }
        $hold = 0.15
        if ($k -match '^(.+)@([\d.]+)$') { $k = $Matches[1]; $hold = [double]$Matches[2] }
        $shift = $k -like "Shift+*" -or $k -like "Ctrl+*"
        $mod = if ($k -like "Ctrl+*") { @(0x11, 0xA2) } else { @(0x10, 0xA0) }
        $vk = [uint32][System.Windows.Forms.Keys]($k -replace "^(Shift|Ctrl)\+", "")
        $scan = [FW]::MapVirtualKey($vk, 0)
        $target = [FW]::FindWindowEx($h, [IntPtr]::Zero, $null, "SU27")
        if ($target -eq [IntPtr]::Zero) { $target = $h }
        if ($shift -and -not [FW]::Shift($target, $true, $mod[0], $mod[1])) { "  $k : the modifier could not be set" }
        [FW]::PostMessage($target, 0x100, [IntPtr]$vk, [IntPtr](1 -bor ($scan -shl 16))) | Out-Null
        Start-Sleep -Milliseconds ([int]($hold * 1000))
        [FW]::PostMessage($target, 0x101, [IntPtr]$vk, [IntPtr]((1 -bor ($scan -shl 16)) -bor 0xC0000000)) | Out-Null
        if ($shift) { [FW]::Shift($target, $false, $mod[0], $mod[1]) | Out-Null }
        Start-Sleep -Milliseconds ([int]($KeyWait * 1000))
        Save-Window $h ("key{0}_{1}" -f $n, $k)
    }
    for ($i = 1; $i -le $Shots; $i++) { Start-Sleep -Seconds 2; Save-Window $h "after_$i" }
} finally {
    Stop-Process -Id $p.Id -Force
    "stopped pid $($p.Id)"
}
