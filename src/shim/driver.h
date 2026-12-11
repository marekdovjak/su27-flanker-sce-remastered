#pragma once

#include <windows.h>

// The simulator's render driver table (docs/fsim-renderer.md): FSIM.LBB draws
// everything through 24 function pointers at 0x482D68, filled by
// FUN_0043af19(mode) with the software (1) or OpenGL (8) driver.
//
// The shim hooks FUN_0043af19 (5-byte jump + trampoline of its 6-byte
// prologue). After every call it remembers the game's functions and puts its
// own into the table:
//   - an override, if one is registered for the slot (the new renderer),
//   - with [Debug] TraceDriver=1 a thunk in front of every slot that logs the
//     call (per-frame counts every ~5 s, one detailed frame every 10 s).
namespace driver {

enum Slot {
  kPresent = 0,      // int ()                      end of frame; 0 = show the 8-bit frame
  kLine = 1,         // (x1, y1, x2, y2)
  kPolyline = 2,     // (n, short* xy, colour)
  kSmoothPoly = 11,  // (n, short* xy, BYTE* colour per point)
  kClipRect = 13,    // (x1, y1, x2, y2)            relative to the view centre
  kSetView = 14,     // (ptr)
  kPolygon = 15,     // (n, short* xy)              colour: byte at 0x47E2AE
  kSlots = 24
};

// Game memory used by the drivers.
inline BYTE& Colour() { return *reinterpret_cast<BYTE*>(0x47E2AE); }       // palette index
inline BYTE& Colour2() { return *reinterpret_cast<BYTE*>(0x47E2AF); }      // second colour of a pattern
inline const BYTE* Pattern() { return *reinterpret_cast<BYTE**>(0x47E2B4); }  // 8 bytes, see FillMode
// & 7: 0 solid, 1 / 4 pattern of two colours (bit set: Colour), 2 / 5 pattern
// with holes, 3 replaces Colour2 by Colour. 1 and 2 use a 4x4 pattern: the low
// halves of 4 bytes; 4 and 5 all 8x8 bits.
inline BYTE& FillMode() { return *reinterpret_cast<BYTE*>(0x47E2B2); }
inline short& ViewX() { return *reinterpret_cast<short*>(0x47E2A2); }      // view centre, pixels
inline short& ViewY() { return *reinterpret_cast<short*>(0x47E2A4); }
inline short* Clip() { return reinterpret_cast<short*>(0x47E2A6); }  // x1, y1, x2, y2 incl., pixels
inline BYTE ColourBase() { return *reinterpret_cast<BYTE*>(0x47E35C); }    // palette index of the engine's colour 0
inline BYTE*& Target() { return *reinterpret_cast<BYTE**>(0x47E290); }     // where the software driver draws, 8 bit
inline WORD& Stride() { return *reinterpret_cast<WORD*>(0x47E298); }       // of Target, bytes
inline BYTE* ScreenBits() { return *reinterpret_cast<BYTE**>(0x465084); }  // the 640x480 frame StretchDIBits shows
inline void*& GetPixelPtr() { return *reinterpret_cast<void**>(0x47E2E8); }  // (x, y) -> colour index, read from Target
// The software driver's polygon rasterizer: the models call it through this
// pointer, past the driver table.
inline void*& SoftPolygon() { return *reinterpret_cast<void**>(0x47E318); }
// Likewise for lines, (x1, y1, x2, y2). In a software game also slot 1.
inline void*& SoftLine() { return *reinterpret_cast<void**>(0x47E314); }
// One-colour bitmaps (symbol, x, y) and text (x, y, chars, count).
inline void*& SoftSymbol() { return *reinterpret_cast<void**>(0x47E31C); }
inline void*& SoftText() { return *reinterpret_cast<void**>(0x47E320); }
// A picture with transparent pixels, drawn at the view centre: the cockpit.
inline void*& SoftImage() { return *reinterpret_cast<void**>(0x47E324); }
// The font: words ?, width, height, then 256 bitmaps.
inline const BYTE* Font() { return *reinterpret_cast<const BYTE**>(0x47E2B8); }
// Of the two fonts 8x16 and the 8x8 one this one has Western letters (code page
// 1252), the others Russian ones (866).
inline const BYTE* WesternFont() { return *reinterpret_cast<const BYTE**>(0x462D18); }
// & 0xC: 0 draws only the set bits of symbols and text.
inline BYTE BitmapMode() { return *reinterpret_cast<BYTE*>(0x47E2B0); }
// Steps of the simulator's start (FUN_0040f200), 7: the mission runs. The
// OpenGL context and the fonts are made before that.
inline bool MissionRuns() { return *reinterpret_cast<int*>(0x4629F4) >= 7; }
// 0x8: software output, 0x10: the next polygon is a puff of smoke (0x454830)
inline WORD& Flags() { return *reinterpret_cast<WORD*>(0x47E2DC); }

void Init();

// Registers fn for a slot; takes effect at the next driver install (and now,
// if a driver is installed). nullptr removes it.
void SetOverride(int slot, void* fn);
// The game's function for a slot in the installed driver.
void* Original(int slot);
// Driver installed last (1 software, 8 OpenGL, 0 none yet).
int Mode();
// Did the simulator start with the OpenGL driver? It then has the software one
// ready as well. A simulator that is told to start with the software driver is
// made to start with OpenGL too, unless [Display] SmoothShading=0.
bool HasOpenGl();
// The driver the simulator was told to start with, 1 or 8.
int Chosen();
// Switches to the other driver (only if HasOpenGl). Also what the game then
// draws is what it draws in a game started with that driver.
void Select(int mode);

}  // namespace driver
