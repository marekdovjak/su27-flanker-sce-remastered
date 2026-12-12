#include "joystick.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "log.h"
#include "shim.h"

#pragma comment(lib, "winmm.lib")

namespace joystick {
namespace {

// ------------------------------------------------------------- capture ---

// The window that holds each joystick, as winmm would remember it.
HWND g_capture[16] = {};

// ------------------------------------------- hat and buttons as keys ---

// A key as the keyboard would send it: virtual key, scan code, extended.
struct Key {
  UINT vk = 0;
  UINT scan = 0;
  bool extended = false;
  bool ctrl = false;
  bool Valid() const { return scan != 0; }
};

// The game takes the scan code, i.e. where the key is on the keyboard, not its
// letter (FUN_004041d0): the keys of its manual are those of a US keyboard, the
// same on any layout (a Slovak one has Y and Z swapped). So the names give US
// scan codes; the virtual key goes along only for completeness.
struct Named {
  const char* name;
  UINT vk;
  UINT scan;  // + 0x100: extended
};
constexpr Named kNamed[] = {
    {"Space", VK_SPACE, 0x39},        {"Enter", VK_RETURN, 0x1C},      {"Backspace", VK_BACK, 0x0E},
    {"Tab", VK_TAB, 0x0F},            {"Esc", VK_ESCAPE, 0x01},        {"CapsLock", VK_CAPITAL, 0x3A},
    {"Up", VK_UP, 0x148},             {"Down", VK_DOWN, 0x150},        {"Left", VK_LEFT, 0x14B},
    {"Right", VK_RIGHT, 0x14D},       {"Home", VK_HOME, 0x147},        {"End", VK_END, 0x14F},
    {"PageUp", VK_PRIOR, 0x149},      {"PageDown", VK_NEXT, 0x151},    {"Insert", VK_INSERT, 0x152},
    {"Delete", VK_DELETE, 0x153},     {"NumPlus", VK_ADD, 0x4E},       {"NumMinus", VK_SUBTRACT, 0x4A},
    {"NumMultiply", VK_MULTIPLY, 0x37}, {"NumDivide", VK_DIVIDE, 0x135}, {"NumDot", VK_DECIMAL, 0x53},
    {"NumEnter", VK_RETURN, 0x11C},   {"Num0", VK_NUMPAD0, 0x52},      {"Num1", VK_NUMPAD1, 0x4F},
    {"Num2", VK_NUMPAD2, 0x50},       {"Num3", VK_NUMPAD3, 0x51},      {"Num4", VK_NUMPAD4, 0x4B},
    {"Num5", VK_NUMPAD5, 0x4C},       {"Num6", VK_NUMPAD6, 0x4D},      {"Num7", VK_NUMPAD7, 0x47},
    {"Num8", VK_NUMPAD8, 0x48},       {"Num9", VK_NUMPAD9, 0x49},      {"F11", VK_F11, 0x57},
    {"F12", VK_F12, 0x58},
    // one character: where it is on a US keyboard
    {"`", VK_OEM_3, 0x29},  {"~", VK_OEM_3, 0x29},  {"-", VK_OEM_MINUS, 0x0C}, {"=", VK_OEM_PLUS, 0x0D},
    {"[", VK_OEM_4, 0x1A},  {"]", VK_OEM_6, 0x1B},  {";", VK_OEM_1, 0x27},     {"'", VK_OEM_7, 0x28},
    {"\\", VK_OEM_5, 0x2B}, {",", VK_OEM_COMMA, 0x33}, {".", VK_OEM_PERIOD, 0x34}, {"/", VK_OEM_2, 0x35},
};

// US scan codes of A..Z and of 1..9, 0.
constexpr UINT kLetterScan[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                  0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C};

Key Parse(std::string text) {
  Key k;
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.erase(0, 1);
  if (_strnicmp(text.c_str(), "Ctrl+", 5) == 0) {
    k.ctrl = true;
    text.erase(0, 5);
  }
  if (text.empty()) return Key{};
  UINT scan = 0;
  for (const Named& n : kNamed)
    if (_stricmp(text.c_str(), n.name) == 0) {
      k.vk = n.vk;
      scan = n.scan;
    }
  const unsigned char c = static_cast<unsigned char>(text[0]);
  if (!scan && text.size() == 1 && std::isalpha(c)) {
    k.vk = std::toupper(c);
    scan = kLetterScan[std::toupper(c) - 'A'];
  }
  if (!scan && text.size() == 1 && std::isdigit(c)) {
    k.vk = c;
    scan = c == '0' ? 0x0B : 0x02 + (c - '1');
  }
  if (!scan && (c == 'F' || c == 'f') && text.size() > 1 && std::isdigit(static_cast<unsigned char>(text[1]))) {
    const int n = std::atoi(text.c_str() + 1);
    if (n >= 1 && n <= 10) {
      k.vk = VK_F1 + n - 1;
      scan = 0x3B + n - 1;
    }
  }
  if (!scan) return Key{};
  k.scan = scan & 0xFF;
  k.extended = scan > 0xFF;
  return k;
}

Key g_keys[20];          // Config::joyKeys parsed
bool g_down[20] = {};    // which of them are held
bool g_mapping = false;  // any key at all
UINT g_joyId = 0;        // the game reads joystick 0
DWORD g_lastPoll = 0;
HWND g_target = nullptr;  // where the held keys went
int g_pressLogs = 0;

DWORD g_repeatAt[20] = {};  // when a held hat key repeats next, as the keyboard's do
DWORD g_repeatDelay = 500, g_repeatPeriod = 33;

void Send(HWND to, const Key& k, bool down, bool repeat = false) {
  LPARAM l = 1 | (static_cast<LPARAM>(k.scan) << 16) | (k.extended ? (1 << 24) : 0);
  if (!down) l |= 0xC0000000;
  if (repeat) {  // only the key itself, Ctrl stays down
    PostMessageA(to, WM_KEYDOWN, k.vk, l | 0x40000000);
    return;
  }
  const UINT msg = down ? WM_KEYDOWN : WM_KEYUP;
  constexpr UINT ctrlScan = 0x1D;
  if (k.ctrl && down) PostMessageA(to, WM_KEYDOWN, VK_CONTROL, 1 | (static_cast<LPARAM>(ctrlScan) << 16));
  PostMessageA(to, msg, k.vk, l);
  if (k.ctrl && !down)
    PostMessageA(to, WM_KEYUP, VK_CONTROL, 1 | (static_cast<LPARAM>(ctrlScan) << 16) | 0xC0000000);
}

// The hat's direction (hundredths of a degree, clockwise from up) as up, right,
// down, left; a diagonal holds two.
void HatDirections(DWORD pov, bool (&dir)[4]) {
  dir[0] = dir[1] = dir[2] = dir[3] = false;
  if (pov > 35999) return;  // centred (JOY_POVCENTERED)
  dir[0] = pov <= 6750 || pov >= 29250;
  dir[1] = pov >= 2250 && pov <= 15750;
  dir[2] = pov >= 11250 && pov <= 24750;
  dir[3] = pov >= 20250 && pov <= 33750;
}

void ReleaseAll() {
  for (int i = 0; i < 20; ++i)
    if (g_down[i]) {
      if (g_target && IsWindow(g_target)) Send(g_target, g_keys[i], false);
      g_down[i] = false;
    }
  g_target = nullptr;
}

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

void Init(bool knownSimulator) {
  g_known = knownSimulator && shim::program == shim::Program::Simulator;
  if (shim::program != shim::Program::Simulator) return;
  std::string list;
  for (int i = 0; i < 20; ++i) {
    const std::string& text = shim::config.joyKeys[i];
    if (text.empty()) continue;
    g_keys[i] = Parse(text);
    if (!g_keys[i].Valid()) {
      LOG("joystick: [Joystick] %s=%s is not a key I know, left out", config::kJoyInputs[i], text.c_str());
      continue;
    }
    g_mapping = true;
    list += std::string(" ") + config::kJoyInputs[i] + "=" + text;
  }
  if (!g_mapping) return;
  // the hat's keys repeat while held as the keyboard's do (Settings: Keyboard)
  UINT delay = 1, speed = 31;
  SystemParametersInfoA(SPI_GETKEYBOARDDELAY, 0, &delay, 0);
  SystemParametersInfoA(SPI_GETKEYBOARDSPEED, 0, &speed, 0);
  g_repeatDelay = (delay + 1) * 250;
  g_repeatPeriod = static_cast<DWORD>(1000.0 / (2.5 + speed * 27.5 / 31));
  LOG("joystick: keys for the hat and buttons:%s; the hat's keys repeat while held, after %lu ms every %lu ms", list.c_str(),
      g_repeatDelay, g_repeatPeriod);
}

void Poll() {
  if (!g_mapping) return;
  const DWORD now = GetTickCount();
  if (now - g_lastPoll < 10) return;
  g_lastPoll = now;
  // Only while the simulator has the keyboard, as with the keyboard itself.
  HWND focus = GetFocus();
  if (!focus) {
    ReleaseAll();
    return;
  }
  // With JOY_RETURNRAWDATA as the game's own calls (0x18F): winmm keeps one mode
  // per joystick and switches the DirectInput device over (unacquire, set
  // DIPROP_CALIBRATIONMODE, acquire) whenever a call asks for the other one.
  // Without it, the switching every few ms left the game's axes at the centre.
  // The hat is the same in both modes.
  JOYINFOEX ji = {sizeof(ji), JOY_RETURNPOV | JOY_RETURNBUTTONS | JOY_RETURNRAWDATA};
  if (joyGetPosEx(g_joyId, &ji) != JOYERR_NOERROR) {
    ReleaseAll();
    return;
  }
  bool want[20];
  for (int i = 0; i < 16; ++i) want[i] = (ji.dwButtons >> i) & 1;
  bool hat[4];
  HatDirections(ji.dwPOV, hat);
  for (int i = 0; i < 4; ++i) want[16 + i] = hat[i];
  if (g_target && g_target != focus) ReleaseAll();
  for (int i = 0; i < 20; ++i) {
    if (!g_keys[i].Valid()) continue;
    if (want[i] == g_down[i]) {
      // Only the hat repeats, to keep turning the view; a button held a little
      // long must not switch the gear or the flaps twice.
      if (g_down[i] && i >= 16 && static_cast<LONG>(now - g_repeatAt[i]) >= 0) {
        Send(focus, g_keys[i], true, true);
        g_repeatAt[i] = now + g_repeatPeriod;
      }
      continue;
    }
    g_down[i] = want[i];
    g_target = focus;
    g_repeatAt[i] = now + g_repeatDelay;
    Send(focus, g_keys[i], want[i]);
    if (want[i] && g_pressLogs < 50) {
      ++g_pressLogs;
      LOG("joystick: %s -> %s%s", config::kJoyInputs[i], shim::config.joyKeys[i].c_str(),
          g_pressLogs == 50 ? " (further presses are not logged)" : "");
    }
  }
}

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
