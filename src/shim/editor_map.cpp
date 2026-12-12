// The editor's map with the mouse wheel and dragging (knowledge base 5.21).
//
// The editor (MFC) gives the mouse messages of its map window CMapeWinView to
// its map object, which knows only clicks for the current tool. Zoom In and
// Zoom Out halve or double the scale around the centre, Pan moves the map only
// when the button is let go. The shim watches the messages of the editor's
// thread before MFC gets them (WH_GETMESSAGE) and takes the wheel, the middle
// button and dragging with the right one; it moves the map with the editor's
// own fields and functions, so the scroll bars, the toolbar and Previous Scale
// stay as the editor keeps them.
#include "editor_map.h"

#include <cmath>
#include <cstdlib>

#include "log.h"

namespace editor_map {
namespace {

// ------------------------------------------------- the editor (SU27.EXE) ---

// The map object (FUN_0040b41f makes it). Packed: fields at odd offsets.
BYTE* Map() { return *reinterpret_cast<BYTE**>(0x453134); }
short& Width(BYTE* m) { return *reinterpret_cast<short*>(m + 0x04); }    // of the map window
short& Height(BYTE* m) { return *reinterpret_cast<short*>(m + 0x06); }
int& North(BYTE* m) { return *reinterpret_cast<int*>(m + 0x12); }        // centre, -3200000..3200000
int& Scale(BYTE* m) { return *reinterpret_cast<int*>(m + 0x16); }        // 0xC80..16000000 (whole map)
int& East(BYTE* m) { return *reinterpret_cast<int*>(m + 0x1A); }         // centre, -6400000..6400000
int& Changed(BYTE* m) { return *reinterpret_cast<int*>(m + 0x22); }      // the next drawing recomputes

constexpr int kMinScale = 0xC80;
constexpr int kWholeMap = 16000000;
constexpr int kMaxNorth = 3200000;  // as the scroll bars (FUN_00419952)
constexpr int kMaxEast = 6400000;

// The map window: the CMapeWinView, an MFC CWnd with m_hWnd at +0x20.
HWND View() {
  BYTE* view = *reinterpret_cast<BYTE**>(0x45E110);
  return view ? *reinterpret_cast<HWND*>(view + 0x20) : nullptr;
}

// FUN_0041c020: the point of the map under a pixel of the window (x | y << 16);
// 0 when there is none.
using ScreenToMapFn = int(__thiscall*)(BYTE* map, int* east, int* north, DWORD point);
const auto ScreenToMap = reinterpret_cast<ScreenToMapFn>(0x41C020);
// FUN_0042e710: keeps the scale within its limits, remembers the view for
// Previous Scale, updates the scroll bars and the toolbar, draws if asked to.
using SetViewFn = void(__thiscall*)(BYTE* map, int draw);
const auto SetView = reinterpret_cast<SetViewFn>(0x42E710);
// FUN_004071c7: draws the map.
using DrawFn = void(__fastcall*)(BYTE* map);
const auto Draw = reinterpret_cast<DrawFn>(0x4071C7);
// FUN_00419c5c: the scroll bars after the centre or the scale changed.
using ScrollBarsFn = void(__cdecl*)();
const auto ScrollBars = reinterpret_cast<ScrollBarsFn>(0x419C5C);

// ------------------------------------------------------------- helpers ---

// Where a pixel of the window is on the map, relative to the centre. Depends
// only on the scale and the window's size, not on the centre.
bool Offset(BYTE* m, POINT p, int& east, int& north) {
  int e, n;
  if (!ScreenToMap(m, &e, &n, DWORD(WORD(p.x)) | DWORD(WORD(p.y)) << 16)) return false;
  east = e - East(m);
  north = n - North(m);
  return true;
}

int Clamp(int v, int limit) { return v < -limit ? -limit : v > limit ? limit : v; }

// ---------------------------------------------------------------- zoom ---

int g_wheel = 0;  // the part of a notch not used yet (touchpads, fine wheels)

// Each notch: the scale by the square root of 2, the point under the cursor
// stays where it is. Out to the whole map it is centred, as Entire Map does:
// the editor cannot move it there (no scroll bars).
void Zoom(BYTE* m, POINT p, int notches) {
  const int before = Scale(m);
  double s = before * std::pow(2.0, -notches / 2.0);
  const int after = s < kMinScale ? kMinScale : s > kWholeMap ? kWholeMap : int(s + 0.5);
  if (after == before) return;
  int e = 0, n = 0;
  if (after != kWholeMap && Offset(m, p, e, n)) {
    // the point under the cursor: centre + offset; its offset scales with the map
    const double k = double(after) / before;
    East(m) = Clamp(East(m) + e - int(std::lround(e * k)), kMaxEast);
    North(m) = Clamp(North(m) + n - int(std::lround(n * k)), kMaxNorth);
  } else if (after == kWholeMap) {
    East(m) = 0;
    North(m) = 0;
  }
  Scale(m) = after;
  SetView(m, 1);
}

// ---------------------------------------------------------------- drag ---

enum class Drag { None, Waiting, Moving };

struct {
  Drag state = Drag::None;
  UINT button = 0;     // MK_MBUTTON or MK_RBUTTON
  POINT start{};       // where the button went down
  MSG down{};          // the right button's press, for the editor if it was a click
  int east = 0, north = 0;        // the centre then
  int offEast = 0, offNorth = 0;  // the point under the cursor then, from the centre
} g_drag;

HCURSOR g_hand = nullptr;

bool StartMoving(BYTE* m) {
  if (Scale(m) >= kWholeMap) return false;  // nothing to move, as the editor's scroll bars
  if (!Offset(m, g_drag.start, g_drag.offEast, g_drag.offNorth)) return false;
  g_drag.east = East(m);
  g_drag.north = North(m);
  g_drag.state = Drag::Moving;
  SetCursor(g_hand);
  return true;
}

// The point that was under the cursor when the button went down goes under it again.
void MoveTo(BYTE* m, POINT p) {
  int e, n;
  if (!Offset(m, p, e, n)) return;
  const int east = Clamp(g_drag.east - (e - g_drag.offEast), kMaxEast);
  const int north = Clamp(g_drag.north - (n - g_drag.offNorth), kMaxNorth);
  if (east == East(m) && north == North(m)) return;
  East(m) = east;
  North(m) = north;
  Changed(m) = 1;
  ScrollBars();
  Draw(m);
}

void EndDrag(BYTE* m) {
  // Remembered once for Previous Scale, not for each picture of the drag.
  if (g_drag.state == Drag::Moving && m) SetView(m, 0);
  g_drag.state = Drag::None;
  if (GetCapture() == View()) ReleaseCapture();
}

bool Button(UINT msg, UINT& button, bool& down) {
  switch (msg) {
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: button = MK_MBUTTON; down = true; return true;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: button = MK_RBUTTON; down = true; return true;
    case WM_MBUTTONUP: button = MK_MBUTTON; down = false; return true;
    case WM_RBUTTONUP: button = MK_RBUTTON; down = false; return true;
  }
  return false;
}

// ------------------------------------------------------------- messages ---

POINT ClientPoint(LPARAM lp) { return {short(LOWORD(lp)), short(HIWORD(lp))}; }

// true: the message is the shim's, the editor gets WM_NULL in its place.
bool Handle(MSG& msg) {
  BYTE* m = Map();
  HWND view = View();
  if (!m || !view) return false;

  if (msg.message == WM_MOUSEWHEEL) {
    POINT p = ClientPoint(msg.lParam);  // screen coordinates
    if (WindowFromPoint(p) != view) return false;
    // not while the editor drags something with the left button
    if (GetCapture() && GetCapture() != view) return false;
    if (g_drag.state != Drag::None || (GET_KEYSTATE_WPARAM(msg.wParam) & MK_LBUTTON)) return true;
    ScreenToClient(view, &p);
    g_wheel += GET_WHEEL_DELTA_WPARAM(msg.wParam);
    const int notches = g_wheel / WHEEL_DELTA;
    g_wheel %= WHEEL_DELTA;
    if (notches) Zoom(m, p, notches);
    return true;
  }

  if (g_drag.state != Drag::None) {
    // The capture went elsewhere (Alt+Tab, a dialog): the drag ends there.
    if (GetCapture() != view) {
      EndDrag(m);
      return false;
    }
    if (msg.hwnd != view) return false;
    UINT button;
    bool down;
    if (msg.message == WM_MOUSEMOVE) {
      const POINT p = ClientPoint(msg.lParam);
      if (!(msg.wParam & g_drag.button)) {  // let go where the shim did not see it
        EndDrag(m);
        return true;
      }
      if (g_drag.state == Drag::Waiting &&
          (std::abs(p.x - g_drag.start.x) > GetSystemMetrics(SM_CXDRAG) ||
           std::abs(p.y - g_drag.start.y) > GetSystemMetrics(SM_CYDRAG)) &&
          !StartMoving(m)) {
        // cannot be moved: the editor gets the right click after all
        g_drag.state = Drag::None;
        ReleaseCapture();
        msg = g_drag.down;
        return false;
      }
      if (g_drag.state == Drag::Moving) MoveTo(m, p);
      return true;
    }
    if (Button(msg.message, button, down) && button == g_drag.button && !down) {
      if (g_drag.state == Drag::Waiting) {
        // A right click without moving: the editor gets it now (its menus open
        // on the press, the release it does not use).
        g_drag.state = Drag::None;
        ReleaseCapture();
        msg = g_drag.down;
        return false;
      }
      EndDrag(m);
      return true;
    }
    return msg.message >= WM_MOUSEFIRST && msg.message <= WM_MOUSELAST;  // other buttons wait
  }

  if (msg.hwnd != view) return false;
  UINT button;
  bool down;
  if (!Button(msg.message, button, down) || !down) return false;
  if (msg.wParam & MK_LBUTTON) return false;  // the editor is dragging with the left button
  g_drag.button = button;
  g_drag.start = ClientPoint(msg.lParam);
  g_drag.down = msg;
  g_drag.down.message = button == MK_RBUTTON ? WM_RBUTTONDOWN : msg.message;
  SetCapture(view);
  if (button == MK_MBUTTON) {
    // the middle button means nothing to the editor
    if (!StartMoving(m)) {
      ReleaseCapture();
      g_drag.state = Drag::None;
    }
    return true;
  }
  g_drag.state = Drag::Waiting;  // a click or a drag: known when the mouse moves
  return true;
}

HHOOK g_hook = nullptr;

LRESULT CALLBACK GetMsgHook(int code, WPARAM wp, LPARAM lp) {
  if (code == HC_ACTION && wp == PM_REMOVE) {
    MSG& msg = *reinterpret_cast<MSG*>(lp);
    const UINT what = msg.message;
    if ((what == WM_MOUSEWHEEL || (what >= WM_MOUSEFIRST && what <= WM_MOUSELAST)) && Handle(msg))
      msg.message = WM_NULL;
  }
  return CallNextHookEx(g_hook, code, wp, lp);
}

}  // namespace

bool KnownEditor() {
  const auto* base = reinterpret_cast<const BYTE*>(GetModuleHandleA(nullptr));
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(
      base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
  return nt->FileHeader.TimeDateStamp == 0x3395920E && nt->OptionalHeader.SizeOfImage == 0x8B000;
}

void Init() {
  g_hand = LoadCursor(nullptr, IDC_SIZEALL);
  g_hook = SetWindowsHookExA(WH_GETMESSAGE, GetMsgHook, nullptr, GetCurrentThreadId());
  if (g_hook)
    LOG("editor map: the wheel zooms, the middle or right button drags the map");
  else
    LOG("editor map: SetWindowsHookExA failed (%lu), the map has only the editor's own controls",
        GetLastError());
}

}  // namespace editor_map
