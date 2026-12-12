#include "window.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "log.h"
#include "shim.h"

namespace window {
namespace {

bool g_active = false;
HWND g_top = nullptr;    // the game's top-level "Flanker" window
HWND g_child = nullptr;  // its 640x480 drawing child "SU27"
WNDPROC g_gameTopProc = nullptr;
int g_gameCursor = 0;  // ShowCursor counter as the game sees it

bool g_fullscreen = false;
WINDOWPLACEMENT g_placement{sizeof(WINDOWPLACEMENT)};  // normal placement while in full screen

constexpr DWORD kTopStyle = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
constexpr int kMinWidth = kGameWidth / 2, kMinHeight = kGameHeight / 2;

bool IsGameClass(HWND hwnd) {
  char cls[32] = "";
  return hwnd && GetClassNameA(hwnd, cls, sizeof(cls)) && std::strcmp(cls, "Flanker") == 0;
}

bool IsTop(HWND hwnd) {
  if (!hwnd) return false;
  if (hwnd == g_top) return true;
  // Also during CreateWindowEx (WM_CREATE), before g_top is known.
  return IsGameClass(hwnd) && !(GetWindowLongA(hwnd, GWL_STYLE) & WS_CHILD);
}

UINT DpiOf(HWND hwnd) {
  using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
  using GetDpiForSystemFn = UINT(WINAPI*)();
  static auto forWindow =
      reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(GetModuleHandleA("user32.dll"), "GetDpiForWindow"));
  static auto forSystem =
      reinterpret_cast<GetDpiForSystemFn>(GetProcAddress(GetModuleHandleA("user32.dll"), "GetDpiForSystem"));
  if (hwnd && forWindow) return forWindow(hwnd);
  return forSystem ? forSystem() : 96;
}

// Window size for a client area of w x h.
SIZE FrameSize(int w, int h, DWORD style, DWORD exStyle, UINT dpi) {
  RECT r{0, 0, w, h};
  using AdjustForDpiFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
  static auto adjust =
      reinterpret_cast<AdjustForDpiFn>(GetProcAddress(GetModuleHandleA("user32.dll"), "AdjustWindowRectExForDpi"));
  if (adjust)
    adjust(&r, style, FALSE, exStyle, dpi);
  else
    AdjustWindowRectEx(&r, style, FALSE, exStyle);
  return SIZE{r.right - r.left, r.bottom - r.top};
}

// Initial window: the saved one if it is still on a monitor, otherwise the
// largest whole multiple of 640x480 that fits the primary work area, centred.
RECT InitialRect(DWORD style, DWORD exStyle) {
  const UINT dpi = DpiOf(nullptr);
  const Config& c = shim::config;
  if (c.winWidth >= kMinWidth && c.winHeight >= kMinHeight) {
    const SIZE s = FrameSize(c.winWidth, c.winHeight, style, exStyle, dpi);
    RECT r{c.winX, c.winY, c.winX + s.cx, c.winY + s.cy};
    if (MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) return r;
  }
  RECT work{};
  SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
  int scale = 1;
  for (int k = 2; k <= 8; ++k) {
    const SIZE s = FrameSize(kGameWidth * k, kGameHeight * k, style, exStyle, dpi);
    if (s.cx > work.right - work.left || s.cy > work.bottom - work.top) break;
    scale = k;
  }
  const SIZE s = FrameSize(kGameWidth * scale, kGameHeight * scale, style, exStyle, dpi);
  const int x = work.left + ((work.right - work.left) - s.cx) / 2;
  const int y = work.top + ((work.bottom - work.top) - s.cy) / 2;
  return RECT{x, y, x + s.cx, y + s.cy};
}

void FillChild() {
  if (!g_top || !g_child) return;
  RECT rc;
  GetClientRect(g_top, &rc);
  ::MoveWindow(g_child, 0, 0, rc.right, rc.bottom, TRUE);
}

void SetFullscreen(bool on) {
  if (on == g_fullscreen || !g_top) return;
  if (on) {
    g_placement.length = sizeof(g_placement);
    GetWindowPlacement(g_top, &g_placement);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoA(MonitorFromWindow(g_top, MONITOR_DEFAULTTONEAREST), &mi);
    const LONG style = GetWindowLongA(g_top, GWL_STYLE);
    SetWindowLongA(g_top, GWL_STYLE, (style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
    g_fullscreen = true;
    ::SetWindowPos(g_top, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                   mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
  } else {
    const LONG style = GetWindowLongA(g_top, GWL_STYLE);
    SetWindowLongA(g_top, GWL_STYLE, (style & ~WS_POPUP) | kTopStyle);
    g_fullscreen = false;
    SetWindowPlacement(g_top, &g_placement);
    ::SetWindowPos(g_top, nullptr, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
  }
  LOG("display: %s", on ? "full screen (Alt+Enter)" : "windowed (Alt+Enter)");
}

void SaveWindow() {
  WINDOWPLACEMENT wp{sizeof(wp)};
  if (g_fullscreen)
    wp = g_placement;
  else
    GetWindowPlacement(g_top, &wp);
  // rcNormalPosition is the frame in workspace coordinates; store the client size.
  const RECT& n = wp.rcNormalPosition;
  RECT frame{0, 0, 0, 0};
  const LONG style = g_fullscreen ? static_cast<LONG>(kTopStyle) : GetWindowLongA(g_top, GWL_STYLE);
  using AdjustForDpiFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
  static auto adjust =
      reinterpret_cast<AdjustForDpiFn>(GetProcAddress(GetModuleHandleA("user32.dll"), "AdjustWindowRectExForDpi"));
  if (adjust) adjust(&frame, style & ~WS_POPUP, FALSE, 0, DpiOf(g_top));
  Config& c = shim::config;
  c.winX = n.left;
  c.winY = n.top;
  c.winWidth = (n.right - n.left) - (frame.right - frame.left);
  c.winHeight = (n.bottom - n.top) - (frame.bottom - frame.top);
  c.winMaximized = wp.showCmd == SW_SHOWMAXIMIZED;
  c.winFullscreen = g_fullscreen;
  config::SaveWindow(shim::gameDir + "flanker.ini", c);
  LOG("display: window saved %dx%d at %d,%d%s%s", c.winWidth, c.winHeight, c.winX, c.winY,
      c.winMaximized ? " maximized" : "", c.winFullscreen ? " fullscreen" : "");
}

// Subclass of the game's top-level window procedure.
LRESULT CALLBACK TopProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_SIZE: {
      LRESULT r = CallWindowProcA(g_gameTopProc, hwnd, msg, wp, lp);
      FillChild();
      return r;
    }
    case WM_GETMINMAXINFO: {
      auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
      const SIZE s = FrameSize(kMinWidth, kMinHeight, GetWindowLongA(hwnd, GWL_STYLE),
                               GetWindowLongA(hwnd, GWL_EXSTYLE), DpiOf(hwnd));
      mm->ptMinTrackSize.x = s.cx;
      mm->ptMinTrackSize.y = s.cy;
      return 0;
    }
    case WM_DPICHANGED: {  // moved to a monitor with another scale: take the suggested size
      const RECT* r = reinterpret_cast<const RECT*>(lp);
      ::SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_SYSKEYDOWN:
      if (wp == VK_RETURN && (lp & (1 << 29)) && !(lp & (1 << 30))) {  // Alt+Enter, not auto-repeat
        SetFullscreen(!g_fullscreen);
        return 0;
      }
      break;
    case WM_SYSCOMMAND:
      // F10 and a lone Alt would open the (invisible) window menu and freeze the game.
      if ((wp & 0xFFF0) == SC_KEYMENU) return 0;
      break;
    case WM_SETCURSOR:
      // The game hides the cursor; keep it hidden only over the picture.
      if (LOWORD(lp) == HTCLIENT && g_gameCursor < 0) {
        SetCursor(nullptr);
        return TRUE;
      }
      if (LOWORD(lp) == HTCLIENT) {
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
        return TRUE;
      }
      return DefWindowProcA(hwnd, msg, wp, lp);
    case WM_DESTROY:
      SaveWindow();
      break;
  }
  return CallWindowProcA(g_gameTopProc, hwnd, msg, wp, lp);
}

}  // namespace

void Init() {
  if (shim::config.dpiAware) {
    using SetCtxFn = BOOL(WINAPI*)(HANDLE);
    auto set = reinterpret_cast<SetCtxFn>(
        GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDpiAwarenessContext"));
    // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 == (HANDLE)-4
    const BOOL ok = set && set(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)));
    LOG("display: per-monitor DPI aware %s (system DPI %u)", ok ? "on" : "FAILED", DpiOf(nullptr));
  } else {
    LOG("display: DPI awareness off ([Display] DpiAware=0)");
  }
  g_active = shim::config.windowed;
  static const char* kScaling[] = {"fit", "stretch", "integer"};
  if (g_active)
    LOG("display: resizable window, scaling=%s filter=%s", kScaling[int(shim::config.scaling)],
        shim::config.linearFilter ? "linear" : "nearest");
  else
    LOG("display: original full-screen ([Display] Windowed=0)");
}

bool Active() { return g_active; }

bool IsGameChild(HWND hwnd) {
  if (!hwnd) return false;
  if (hwnd == g_child) return true;
  return IsGameClass(hwnd) && (GetWindowLongA(hwnd, GWL_STYLE) & WS_CHILD);
}

int WideExtra() {
  constexpr int kMost = kGameWidth / 2;  // 8:3
  RECT rc{};
  if (!shim::config.widescreen || !g_child || !GetClientRect(g_child, &rc) || rc.bottom <= 0) return 0;
  int wide = rc.right * kGameHeight / rc.bottom;
  if (shim::config.scaling == Scaling::Integer) {
    const int k = std::min(rc.right / kGameWidth, rc.bottom / kGameHeight);
    if (k >= 1) wide = rc.right / k;  // less than 1x: as fit, see ViewRect
  }
  return std::clamp((wide - kGameWidth) / 2, 0, kMost);
}

RECT ViewRect(int cw, int ch, int gameWidth) {
  if (cw <= 0 || ch <= 0) return RECT{0, 0, gameWidth, kGameHeight};
  int w = cw, h = ch;
  Scaling scaling = shim::config.scaling;
  // Not even 1x fits (the window can be as small as 320x240): the whole picture
  // smaller, not its middle at 1x.
  if (scaling == Scaling::Integer && (cw < gameWidth || ch < kGameHeight)) scaling = Scaling::Fit;
  switch (scaling) {
    case Scaling::Stretch:
      break;
    case Scaling::Fit:
      if (cw * kGameHeight > ch * gameWidth) w = ch * gameWidth / kGameHeight;
      else h = cw * kGameHeight / gameWidth;
      // WideExtra is in whole pixels of the game: no thin bars for the rest.
      if (gameWidth > kGameWidth && cw - w <= 2 * ch / kGameHeight + 2) w = cw;
      break;
    case Scaling::Integer: {
      const int k = std::min(cw / gameWidth, ch / kGameHeight);
      w = gameWidth * k;
      h = kGameHeight * k;
      break;
    }
  }
  const int x = (cw - w) / 2, y = (ch - h) / 2;
  return RECT{x, y, x + w, y + h};
}

void AdjustCreate(LPCSTR cls, DWORD& exStyle, DWORD& style, int& x, int& y, int& w, int& h, HWND parent) {
  if (!g_active || parent || !cls || IS_INTRESOURCE(cls) || std::strcmp(cls, "Flanker") != 0) return;
  const DWORD oldStyle = style;
  style = kTopStyle | (style & WS_VISIBLE);
  exStyle &= ~WS_EX_TOPMOST;
  const RECT r = InitialRect(style, exStyle);
  x = r.left;
  y = r.top;
  w = r.right - r.left;
  h = r.bottom - r.top;
  LOG("display: top window style %#lx -> %#lx, %dx%d at %d,%d", oldStyle, style, w, h, x, y);
}

void AfterCreate(HWND hwnd) {
  if (!g_active || !hwnd) return;
  if (!g_top && IsTop(hwnd)) {
    g_top = hwnd;
    g_gameTopProc = reinterpret_cast<WNDPROC>(
        SetWindowLongA(hwnd, GWL_WNDPROC, static_cast<LONG>(reinterpret_cast<LONG_PTR>(&TopProc))));
    if (shim::config.winMaximized) ::ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    if (shim::config.winFullscreen) {
      ::ShowWindow(hwnd, SW_SHOW);
      SetFullscreen(true);
    }
  } else if (!g_child && IsGameChild(hwnd) && GetParent(hwnd) == g_top) {
    g_child = hwnd;
    FillChild();
  }
}

bool MoveWindow(HWND hwnd, int x, int y, int w, int h, BOOL repaint, BOOL& result) {
  if (!g_active) return false;
  if (IsTop(hwnd)) {
    result = TRUE;  // the window keeps its frame, size and the user's position
    return true;
  }
  if (IsGameChild(hwnd)) {  // the drawing window always fills the client area
    RECT rc{0, 0, w, h};
    if (HWND parent = GetParent(hwnd)) GetClientRect(parent, &rc);
    result = ::MoveWindow(hwnd, 0, 0, rc.right, rc.bottom, repaint);
    (void)x, (void)y;
    return true;
  }
  return false;
}

bool SetWindowPos(HWND hwnd, HWND after, int x, int y, int w, int h, UINT flags, BOOL& result) {
  if (!g_active) return false;
  if (IsTop(hwnd)) {
    // Allow show/hide and other flags, but no move, resize or always-on-top.
    flags |= SWP_NOMOVE | SWP_NOSIZE;
    if (after == HWND_TOPMOST) flags |= SWP_NOZORDER;
    result = ::SetWindowPos(hwnd, after, x, y, w, h, flags);
    return true;
  }
  if (IsGameChild(hwnd) && !((flags & SWP_NOMOVE) && (flags & SWP_NOSIZE))) {
    RECT rc{0, 0, w, h};
    if (HWND parent = GetParent(hwnd)) GetClientRect(parent, &rc);
    result = ::SetWindowPos(hwnd, after, 0, 0, rc.right, rc.bottom, flags & ~(SWP_NOMOVE | SWP_NOSIZE));
    return true;
  }
  return false;
}

int ShowCommand(HWND hwnd, int cmd) {
  // SW_MAXIMIZE / SW_SHOWDEFAULT from the game would undo the user's window state.
  if (g_active && IsTop(hwnd) && (cmd == SW_MAXIMIZE || cmd == SW_SHOWDEFAULT || cmd == SW_SHOWNORMAL))
    return SW_SHOW;
  return cmd;
}

bool SystemMetrics(int index, int& result) {
  if (!g_active) return false;
  if (index == SM_CXSCREEN) result = kGameWidth;
  else if (index == SM_CYSCREEN) result = kGameHeight;
  else return false;
  return true;
}

bool DeviceCaps(int index, int& result) {
  if (!g_active) return false;
  if (index == HORZRES) result = kGameWidth;
  else if (index == VERTRES) result = kGameHeight;
  else return false;
  return true;
}

bool ShowCursor(BOOL show, int& result) {
  if (!g_active) return false;
  // Not passed to Windows: hiding the real cursor would also hide it over the
  // frame. WM_SETCURSOR (TopProc) hides it over the picture instead.
  result = show ? ++g_gameCursor : --g_gameCursor;
  return true;
}

namespace {
std::string g_title;              // what ShowRenderer made of it, empty: the game's own
std::mutex g_noteLock;
std::string g_note;               // to be shown, empty: none
ULONGLONG g_noteUntil = 0;        // GetTickCount64 when the title goes back
}  // namespace

void ShowRenderer(const char* name) {
  if (!g_top) return;
  char title[200];
  std::snprintf(title, sizeof(title), "Flanker  -  %s  (F12: next renderer, Shift+F12: previous, PrtScn: screenshot)",
                name);
  g_title = title;
  if (!g_noteUntil) SetWindowTextA(g_top, title);
}

void ShowNote(const char* text) {
  std::lock_guard<std::mutex> lock(g_noteLock);
  g_note = text;
}

void Tick() {
  if (!g_top) return;
  std::string note;
  {
    std::lock_guard<std::mutex> lock(g_noteLock);
    note.swap(g_note);
  }
  if (!note.empty()) {
    if (!g_noteUntil && g_title.empty()) {
      char own[200] = {};
      GetWindowTextA(g_top, own, sizeof(own));
      g_title = own;
    }
    SetWindowTextA(g_top, ("Flanker  -  " + note).c_str());
    g_noteUntil = GetTickCount64() + 4000;
  } else if (g_noteUntil && GetTickCount64() > g_noteUntil) {
    g_noteUntil = 0;
    SetWindowTextA(g_top, g_title.c_str());
  }
}

}  // namespace window
