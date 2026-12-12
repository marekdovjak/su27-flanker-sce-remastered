#pragma once

#include <windows.h>

#include <cstdint>
#include <vector>

// Renderer switching (F12, Shift+F12) and the prototype of the new renderer (phase 9).
//
// Renderers:
//   Software the game's 8-bit software driver
//   OpenGL   the game's Smooth Shading driver (only if driver::HasOpenGl)
//   New      polygons and lines are drawn by the shim with OpenGL at the
//            window's resolution. The game's rasterizer still draws the
//            polygons into the 8-bit frame, but in a key colour; everything
//            else (the cockpit) stays in the 8-bit frame and is laid over the
//            polygons, key colour transparent. The drawing order of the game
//            is kept that way. Lines, symbols and text (the HUD) are also
//            drawn sharp: over the cockpit those that come after it, the
//            others only where they lie on polygons.
//            Styles: flat (what the software driver draws), smooth (what the
//            OpenGL driver draws, with its colour transitions); for testing
//            grey, wireframe, flat + edges. For smooth the game runs its OpenGL
//            driver with the "software output" flag (0x8 at 0x47E2DC, which it
//            uses itself for the cockpit): that one then draws through the
//            functions of the software driver.
//
// The 8-bit frame is then always shown through OpenGL (gl_present); in a
// software game the shim creates its own OpenGL context for the window the
// first time it is needed.
namespace renderer {

enum class Kind { OpenGL, Software, New };
enum class Style { Flat, Smooth, Grey, Wireframe, Edges };

void Init();

// F12: next renderer / style, back: the previous one. Each original is followed
// by its new version: software, new flat, OpenGL, new smooth. The next mission
// starts with it. Returns false if switching is not possible yet.
bool Cycle(bool back);
// Ctrl+F12: the finer scene of [Display] SubPixel and FinePositions off and on
// again, to compare. Returns 1 if it is on now, -1 if off, 0 if there is
// nothing to switch.
int ToggleFiner();
// How many times finer than the game's pixels the scene being drawn is
// projected; 1 outside of it.
int SubPixel();
Kind Current();
Style CurrentStyle();
const char* Name();

// The shim shows the 8-bit frames through OpenGL (own context if needed).
bool WantsGlPresentation();

// A frame that goes into the window without OpenGL. A high-res renderer left
// only its key colour where its polygons are: returns the frame with what the
// game would have drawn there instead. noOpenGl: there will be no OpenGL output
// either (no context, no framebuffer objects), so it goes back to the original,
// and F12 no longer offers the high-res renderers.
const void* SoftwareFrame(const void* bits, const BITMAPINFO* bi, bool noOpenGl);

// Polygons and lines recorded for the current frame, in 640x480 screen pixels.
struct Poly {
  uint32_t first;  // index of the first point in Frame::points (x, y pairs)
  uint32_t count;  // 2: a line
  short clip[4];   // x1, y1, x2, y2 inclusive, screen pixels
  uint8_t colour, colour2;  // palette indices (DIB colour table)
  bool twoColours;  // pattern of both: colour where its bits are set (fire)
  bool holes;       // the pixels without a bit are left as they are (shadows, smoke)
  bool triangles;   // three points each: a symbol or letter
  bool glass;       // the status line of the OpenGL driver: the scene shows through it
  bool puff;        // of smoke: solid in the middle, nothing left at the edge
  bool over;        // on the cockpit (instruments, HUD), not behind it
  uint8_t alpha;    // not 0: the scene shows through it, instead of a pattern
  bool smooth;      // a colour for each point: Frame::colours from colours on
  uint32_t colours;
  uint8_t pattern[8];
  uint32_t model;   // not 0: a 3D model in place of the game's one, Frame::models[model - 1]
  float depth;      // not 0: how far it is, as the 3D model before it sees it (ModelDraw)
};
// A 3D model of ours (models.h) where the game drew one of its own.
struct ModelDraw {
  int mesh;
  float rotation[9];  // camera x = r0*x + r3*y + r6*z of the model, y: r1, r4, r7; z: r2, r5, r8
  float origin[3];    // the model's origin relative to the camera
  float a, b;         // pixels: screen x = centreX + a * x / z, y = centreY + b * y / z
  float centreX, centreY;  // set by RecordModel
};
struct Frame {
  std::vector<Poly> polys;
  std::vector<float> points;
  std::vector<uint8_t> colours;  // palette indices
  std::vector<ModelDraw> models;
  int extra = 0;                 // widescreen: pixels the scene goes on for, left and right of the 640
  bool cockpit = false;          // widescreen: so does the cockpit, see WideCockpit
};
// The frame being recorded, or the last one shown if it has none yet.
const Frame& CurrentFrame();
void FrameShown();  // the frame is on the screen, recording starts again
void ClearFrame();  // forget everything

// While a model of the game is replaced: only its shadow is drawn.
void HideModel(bool hide);
// Ours in its place, drawn in the order of everything else.
bool RecordModel(const ModelDraw& m);  // false: not now
// Another mesh for the model recorded last (its landing gear turned out down).
void SetModelMesh(int mesh);
// What is recorded from now on is hidden where that model is nearer than z
// (0: drawn over it, as usual). Returns the one before.
float SetDepth(float z);

// Palette index the game's rasterizer draws the replaced polygons with.
uint8_t KeyColour();
// Widescreen: the 8-bit frame with the cockpit, CurrentFrame().extra pixels more
// on each side (if it has a cockpit). Only these sides are to be used.
const uint8_t* WideCockpit();
// 640x480 palette indices, valid where the frame has the key colour: the
// replaced polygons as the game would have drawn them.
const uint8_t* Under();

}  // namespace renderer
