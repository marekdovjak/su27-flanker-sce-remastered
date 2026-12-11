#pragma once
#include <windows.h>

// The simulator in a normal, resizable desktop window (phases 3 and 4).
//
// Original behaviour (from the logs): FSIM.LBB creates a WS_POPUP window of
// class "Flanker" covering the screen (sized from GetSystemMetrics), maximizes
// it, and puts a WS_CHILD window "SU27" of exactly 640x480 in its centre. All
// drawing goes into the child.
//
// Windowed mode:
// - The screen is reported as 640x480, so the game itself places the child at
//   0,0 and never asks for more than 640x480.
// - The top-level window gets a normal resizable frame; the game may no longer
//   move, resize or maximize it. The child always fills the client area.
// - The game keeps drawing a 640x480 picture; the presentation (present_gdi in
//   hooks.cpp, gl_present.cpp) scales it into ViewRect() of the child.
// - Alt+Enter toggles borderless full screen; F10/Alt no longer open the
//   window menu (the game uses those keys); the cursor shows on the frame
//   even while the game hides it over the picture.
namespace window {

constexpr int kGameWidth = 640;
constexpr int kGameHeight = 480;

// Call once at startup (simulator only): DPI awareness.
void Init();
bool Active();

bool IsGameChild(HWND hwnd);
// Where the picture of 480 rows goes inside a client area of the given size.
RECT ViewRect(int clientWidth, int clientHeight, int gameWidth = kGameWidth);
// Widescreen: how many of the game's pixels fit into the window on each side of
// its 640.
int WideExtra();

// Shows the active renderer in the title of the simulator window.
void ShowRenderer(const char* name);
// Shows a note there for a few seconds instead (from any thread).
void ShowNote(const char* text);
// The simulator's thread: puts a note into the title, and the title back.
void Tick();

// Hook helpers. Each returns true if it handled the call (result set).
void AdjustCreate(LPCSTR cls, DWORD& exStyle, DWORD& style, int& x, int& y, int& w, int& h, HWND parent);
void AfterCreate(HWND hwnd);
bool MoveWindow(HWND hwnd, int x, int y, int w, int h, BOOL repaint, BOOL& result);
bool SetWindowPos(HWND hwnd, HWND after, int x, int y, int w, int h, UINT flags, BOOL& result);
int ShowCommand(HWND hwnd, int cmd);
bool SystemMetrics(int index, int& result);
bool DeviceCaps(int index, int& result);
bool ShowCursor(BOOL show, int& result);

}  // namespace window
