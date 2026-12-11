#pragma once
#include <windows.h>

#include <cstdint>
#include <vector>

// Screenshots of the simulator (PrtScn): the next picture shown,
// as large as it is in the window (without the black bars), as a PNG file in
// [Capture] Folder, by default Pictures\Flanker.
//
// Windows 11 opens its Snipping Tool on PrtScn. A low-level keyboard hook (on a
// thread of its own) takes the key away from it while the simulator's window
// is in front and no Win, Alt, Ctrl or Shift is held; otherwise it does nothing.
namespace capture {

// Simulator only: the keyboard hook.
void Init();
// PrtScn was pressed.
void Request();
// Is a picture wanted? The places that put one on the screen then hand it over
// before they show it.
bool Wanted();
// pixels: BGRA, w x h, rows from the bottom if bottomUp. Written in the
// background.
void Save(std::vector<uint32_t> pixels, int w, int h, bool bottomUp);
// An 8-bit frame of the game, shown without OpenGL: 640x480 with its colours.
void SaveDib(const void* bits, const BITMAPINFO* bi);

}  // namespace capture
