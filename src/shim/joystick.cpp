#include "joystick.h"

#include <cstdio>
#include <cstring>

#include "log.h"
#include "shim.h"

#pragma comment(lib, "winmm.lib")

namespace joystick {
namespace {

// ------------------------------------------------------------- capture ---

// The window that holds each joystick, as winmm would remember it.
HWND g_capture[16] = {};

// ------------------------------------------------- what the log shows ---

// FSIM.LBB of SCE 1.5 (5.19):
// The contents of joywin.ini, read by FUN_00411500: byte 1 which axes are used
// (1 X, 2 Y, 4 rudder, 8 throttle), 16 words for the buttons, then for X, Y and
// the rudder {centre, dead zone, below, above} in raw units; the centre is set
// again from the stick's position when a flight starts (FUN_004115e0).
constexpr DWORD kJoywin = 0x47E930;
constexpr int kJoywinSize = 0x56;
// What the stick gives the flight model, -0x1000..0x1000, keyboard trim included.
constexpr DWORD kPitch = 0x462A34;     // from Y
constexpr DWORD kRoll = 0x462A36;      // from X
constexpr DWORD kRudder = 0x462A38;    // from R
constexpr DWORD kThrottle = 0x462A3A;  // from Z, 0..0x1000
// How the controls are read every frame: 0x411280 joystick, 0x411770 keyboard.
constexpr DWORD kReader = 0x462A48;
constexpr DWORD kReaderJoystick = 0x411280;

bool g_known = false;
MMRESULT(WINAPI* g_real)(UINT, LPJOYINFOEX) = nullptr;

constexpr int kMaxLines = 400;    // then the changes are no longer logged
constexpr DWORD kEveryMs = 200;   // at most so often while the stick moves
int g_lines = 0;
DWORD g_lastLog = 0;
JOYINFOEX g_last = {};
MMRESULT g_lastResult = 0xFFFFFFFF;
unsigned char g_joywin[kJoywinSize] = {};
int g_joywinLogs = 0;
DWORD g_reader = 0;
short g_controls[4] = {};

short Word(DWORD a) { return *reinterpret_cast<const short*>(a); }

void LogJoywin() {
  const auto* p = reinterpret_cast<const unsigned char*>(kJoywin);
  if (std::memcmp(p, g_joywin, kJoywinSize) == 0 || g_joywinLogs >= 10) return;
  std::memcpy(g_joywin, p, kJoywinSize);
  ++g_joywinLogs;
  // centre, dead zone, below, above; after loading, below and above are
  // distances from the centre
  auto axis = [](DWORD a, char (&b)[48]) {
    std::snprintf(b, sizeof(b), "%d/%d/%d/%d", Word(a), Word(a + 2), Word(a + 4), Word(a + 6));
    return b;
  };
  char x[48], y[48], r[48];
  LOG("joystick: joywin axes=%#x X %s Y %s R %s (centre/dead/below/above) throttle table %d: %d->%d %d->%d",
      p[1], axis(kJoywin + 0x22, x), axis(kJoywin + 0x2A, y), axis(kJoywin + 0x32, r), Word(kJoywin + 0x3C),
      Word(kJoywin + 0x3E), Word(kJoywin + 0x40), Word(kJoywin + 0x42), Word(kJoywin + 0x44));
}

MMRESULT WINAPI MyGetPosEx(UINT id, LPJOYINFOEX ji) {
  const MMRESULT r = g_real(id, ji);
  const DWORD reader = g_known ? *reinterpret_cast<const DWORD*>(kReader) : 0;
  if (reader != g_reader && g_known) {
    g_reader = reader;
    LOG("joystick: the flight model reads %s (%#lx)", reader == kReaderJoystick ? "the joystick" : "the keyboard", reader);
  }
  const bool sim = reader == kReaderJoystick;
  if (sim) LogJoywin();
  if (g_lines >= kMaxLines || !ji) return r;
  // what the flight model got from the last reading (the game converts it after this call)
  const short controls[4] = {Word(kRoll), Word(kPitch), Word(kRudder), Word(kThrottle)};
  const bool controlsChanged = sim && std::memcmp(controls, g_controls, sizeof(controls)) != 0;
  const bool changed = r != g_lastResult || controlsChanged ||
                       (r == JOYERR_NOERROR &&
                        (ji->dwXpos != g_last.dwXpos || ji->dwYpos != g_last.dwYpos || ji->dwZpos != g_last.dwZpos ||
                         ji->dwRpos != g_last.dwRpos || ji->dwButtons != g_last.dwButtons));
  const DWORD now = GetTickCount();
  if (!changed || (r == g_lastResult && now - g_lastLog < kEveryMs)) return r;
  g_lastResult = r;
  g_lastLog = now;
  if (r == JOYERR_NOERROR) g_last = *ji;
  char out[96] = "";
  if (sim) {
    std::memcpy(g_controls, controls, sizeof(controls));
    std::snprintf(out, sizeof(out), " | before: roll %d pitch %d rudder %d throttle %d", controls[0], controls[1],
                  controls[2], controls[3]);
  }
  LOG("joyGetPosEx(%u flags=%#lx) -> %u X %lu Y %lu Z %lu R %lu buttons %#lx%s", id, ji->dwFlags, r, ji->dwXpos,
      ji->dwYpos, ji->dwZpos, ji->dwRpos, ji->dwButtons, out);
  if (++g_lines == kMaxLines) LOG("  (further joystick positions are not logged)");
  return r;
}

}  // namespace

void Init(bool knownSimulator) { g_known = knownSimulator && shim::program == shim::Program::Simulator; }

MMRESULT SetCapture(HWND hwnd, UINT id, UINT, BOOL) {
  // The capture's only use in the game is this answer; its timer and the
  // MM_JOY* messages it would post are not needed.
  if (!hwnd || !IsWindow(hwnd) || id >= 16) return JOYERR_PARMS;
  if (g_capture[id] && g_capture[id] != hwnd && IsWindow(g_capture[id])) return JOYERR_NOCANDO;
  JOYCAPSA caps;
  if (joyGetDevCapsA(id, &caps, sizeof(caps)) != JOYERR_NOERROR) return MMSYSERR_NODRIVER;
  JOYINFO pos;
  const MMRESULT r = joyGetPos(id, &pos);
  if (r != JOYERR_NOERROR) return r;
  if (!g_capture[id]) LOG("joystick %u: '%s', %u axes, %u buttons", id, caps.szPname, caps.wNumAxes, caps.wNumButtons);
  g_capture[id] = hwnd;
  return JOYERR_NOERROR;
}

MMRESULT ReleaseCapture(UINT id) {
  if (id >= 16) return JOYERR_PARMS;
  if (!g_capture[id]) return MMSYSERR_INVALPARAM;
  g_capture[id] = nullptr;
  return JOYERR_NOERROR;
}

FARPROC GetPosEx(FARPROC real) {
  if (!real) return real;
  g_real = reinterpret_cast<MMRESULT(WINAPI*)(UINT, LPJOYINFOEX)>(real);
  return reinterpret_cast<FARPROC>(&MyGetPosEx);
}

}  // namespace joystick
