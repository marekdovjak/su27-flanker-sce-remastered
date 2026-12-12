#pragma once
#include <windows.h>

#include <cstdint>

// OpenGL ("Smooth Shading") presentation in the resizable window.
//
// The game projects its 3D world itself and sends OpenGL integer 2D
// coordinates in a 640x480 space (glOrtho(-320,319,239,-240), glVertex2i/2s).
// It never calls glClear, glDrawBuffer, glReadBuffer or glReadPixels (checked
// in its import table), so its drawing can be redirected into offscreen
// framebuffer objects:
//
// [Display] OpenGL=native (phase 4b)
//   Scene: polygons go into a buffer as large as the picture in the window;
//   glViewport/glScissor/glLineWidth/glPointSize of the game are scaled, so
//   edges are sharp at the window's resolution. Optional MSAA ([Display]
//   Antialiasing). Pixel operations (glRasterPos + glBitmap text,
//   glDrawPixels) go into a transparent 640x480 overlay instead, which is laid
//   over the scene, scaled with the chosen filter, so text keeps its size.
//
// [Display] OpenGL=640x480 (default)
//   Everything goes into one 640x480 buffer, scaled into the window (phase 4).
//
// If the driver offers no framebuffer objects, the picture stays unscaled.
namespace glpresent {

void AfterMakeCurrent(HDC dc, HGLRC rc);
void BeforeDeleteContext(HGLRC rc);
void BeforeSwap(HDC dc);
void AfterSwap();

// Game state that depends on the resolution. Each returns true if it called
// OpenGL itself (the hook must then not forward the call).
bool Viewport(int x, int y, int w, int h);
bool Scissor(int x, int y, int w, int h);
bool LineWidth(float w);
bool PointSize(float s);
// Before glRasterPos* (2D pixel drawing follows) and before glBegin/glRectf
// (polygons follow).
void BeforePixels();
void BeforeGeometry();

// Even in Smooth Shading the game draws some views (the cockpit) with its
// software renderer and puts the 640x480 8-bit frame into the same window
// with StretchDIBits. Once a window has shown an OpenGL frame, today's drivers
// no longer show GDI drawing in it, so the picture would freeze. If an OpenGL
// context of the game is active, this shows the frame through OpenGL instead
// (texture, scaled into the window, SwapBuffers) and returns true.
bool PresentDib(HDC dc, const void* bits, const BITMAPINFO* bi);

// There is no OpenGL output for the 8-bit frames, and there will be none: no
// framebuffer objects, or no context could be created for them.
bool Broken();

// The palette of the last 8-bit frame (BGRA), for the model exporter (models.h).
const uint32_t* Palette();

}  // namespace glpresent
