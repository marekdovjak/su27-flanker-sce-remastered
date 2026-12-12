// Hooks of the game's Windows API imports. Every hook logs the call; frequent
// (per-frame) calls are only counted. Behaviour changes live in their own
// modules and are called from here:
//   cdrom       - emulated Flanker CD (editor)
//   window      - simulator in a normal, resizable window, DPI, cursor
//   gl_present  - OpenGL frames rendered offscreen and scaled into the window
//   ScaleIntoWindow (below) - the same for the software renderer
#include "hooks.h"

#include <GL/gl.h>
#include <mmsystem.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

#include "capture.h"
#include "cdrom.h"
#include "gl_present.h"
#include "iat.h"
#include "inject.h"
#include "joystick.h"
#include "log.h"
#include "renderer.h"
#include "shim.h"
#include "window.h"

namespace hooks {
namespace {

// ------------------------------------------------------------- helpers ---

const char* Str(const char* s) { return s ? s : "(null)"; }

// Class names / resource names may be atoms or integers.
const char* Name(const char* s, char (&buf)[16]) {
  if (!s) return "(null)";
  if (IS_INTRESOURCE(s)) {
    std::snprintf(buf, sizeof(buf), "#%u", unsigned(reinterpret_cast<UINT_PTR>(s)));
    return buf;
  }
  return s;
}

// Logs the first `limit` calls of a function, then only counts them.
struct Limited {
  std::atomic<long> calls{0};
  long limit;
  explicit Limited(long l) : limit(l) {}
  bool Next() {
    long n = ++calls;
    if (n == limit + 1) LOG("  (further calls are only counted)");
    return n <= limit;
  }
};

// Per-frame functions: count and log the rate every 5 s.
struct Rate {
  const char* name;
  std::atomic<long> total{0};
  long sinceLog = 0;
  DWORD lastTick = 0;
  explicit Rate(const char* n) : name(n) {}
  void Tick(const char* detail) {
    long n = ++total;
    DWORD now = GetTickCount();
    ++sinceLog;
    if (n == 1) {
      lastTick = now;
      LOG("%s: first call %s", name, detail);
    } else if (now - lastTick >= 5000) {
      LOG("%s: %.1f/s (total %ld) last %s", name, sinceLog * 1000.0 / (now - lastTick), n, detail);
      lastTick = now;
      sinceLog = 0;
    }
  }
};

#define REAL(fn) static decltype(&::fn) Real_##fn = nullptr

// ---------------------------------------------------------------- USER32 ---

REAL(RegisterClassA);
ATOM WINAPI My_RegisterClassA(const WNDCLASSA* wc) {
  char b[16];
  ATOM a = Real_RegisterClassA(wc);
  LOG("RegisterClassA(class='%s' style=%#x wndproc=%p) -> %u", Name(wc->lpszClassName, b), wc->style,
      reinterpret_cast<void*>(wc->lpfnWndProc), a);
  return a;
}

REAL(CreateWindowExA);
HWND WINAPI My_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h,
                               HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
  char b[16];
  LOG("CreateWindowExA(ex=%#x class='%s' title='%s' style=%#x pos=%d,%d size=%dx%d parent=%p)", ex, Name(cls, b),
      Str(title), style, x, y, w, h, parent);
  window::AdjustCreate(cls, ex, style, x, y, w, h, parent);
  HWND r = Real_CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
  window::AfterCreate(r);
  LOG("  CreateWindowExA -> %p", r);
  return r;
}

REAL(ChangeDisplaySettingsA);
LONG WINAPI My_ChangeDisplaySettingsA(DEVMODEA* dm, DWORD flags) {
  LONG r = Real_ChangeDisplaySettingsA(dm, flags);
  if (dm)
    LOG("ChangeDisplaySettingsA(%lux%lu %lu bpp %lu Hz fields=%#lx, flags=%#lx) -> %ld", dm->dmPelsWidth,
        dm->dmPelsHeight, dm->dmBitsPerPel, dm->dmDisplayFrequency, dm->dmFields, flags, r);
  else
    LOG("ChangeDisplaySettingsA(NULL = restore, flags=%#lx) -> %ld", flags, r);
  return r;
}

REAL(SetWindowPos);
BOOL WINAPI My_SetWindowPos(HWND hwnd, HWND after, int x, int y, int w, int h, UINT flags) {
  BOOL r;
  const bool changed = window::SetWindowPos(hwnd, after, x, y, w, h, flags, r);
  if (!changed) r = Real_SetWindowPos(hwnd, after, x, y, w, h, flags);
  LOG("SetWindowPos(%p after=%p pos=%d,%d size=%dx%d flags=%#x) -> %d%s", hwnd, after, x, y, w, h, flags, r,
      changed ? " [windowed]" : "");
  return r;
}

REAL(MoveWindow);
BOOL WINAPI My_MoveWindow(HWND hwnd, int x, int y, int w, int h, BOOL repaint) {
  BOOL r;
  const bool changed = window::MoveWindow(hwnd, x, y, w, h, repaint, r);
  if (!changed) r = Real_MoveWindow(hwnd, x, y, w, h, repaint);
  LOG("MoveWindow(%p pos=%d,%d size=%dx%d) -> %d%s", hwnd, x, y, w, h, r, changed ? " [windowed]" : "");
  return r;
}

REAL(ShowWindow);
BOOL WINAPI My_ShowWindow(HWND hwnd, int cmd) {
  const int used = window::ShowCommand(hwnd, cmd);
  BOOL r = Real_ShowWindow(hwnd, used);
  if (used != cmd)
    LOG("ShowWindow(%p, %d -> %d [windowed]) -> %d", hwnd, cmd, used, r);
  else
    LOG("ShowWindow(%p, %d) -> %d", hwnd, cmd, r);
  return r;
}

Limited g_metrics(60);
REAL(GetSystemMetrics);
int WINAPI My_GetSystemMetrics(int index) {
  int r = Real_GetSystemMetrics(index);
  const int real = r;
  const bool changed = window::SystemMetrics(index, r);
  if (g_metrics.Next()) {
    if (changed)
      LOG("GetSystemMetrics(%d) -> %d (real %d) [windowed]", index, r, real);
    else
      LOG("GetSystemMetrics(%d) -> %d", index, r);
  }
  return r;
}

Limited g_showCursor(30);
// F12 switches to the next renderer, Shift+F12 to the previous one, Ctrl+F12
// the finer scene off and on (simulator). The key never reaches the game.
REAL(PeekMessageA);
BOOL WINAPI My_PeekMessageA(LPMSG m, HWND hwnd, UINT first, UINT last, UINT remove) {
  const BOOL r = Real_PeekMessageA(m, hwnd, first, last, remove);
  if (shim::program != shim::Program::Simulator) return r;
  window::Tick();
  joystick::Poll();
  if (r && m->wParam == VK_F12 && (m->message == WM_KEYDOWN || m->message == WM_KEYUP)) {
    const bool press = m->message == WM_KEYDOWN && !(m->lParam & 0x40000000) && (remove & PM_REMOVE);  // not auto-repeat
    if (press && GetKeyState(VK_CONTROL) < 0) {  // [Display] SubPixel off and on
      if (const int sub = renderer::ToggleSubPixel()) {
        char note[80];
        std::snprintf(note, sizeof(note), sub > 1 ? "3D scene %d times finer (Ctrl+F12)" : "3D scene in the game's pixels (Ctrl+F12)", sub);
        window::ShowNote(note);
      }
    } else if (press && renderer::Cycle(GetKeyState(VK_SHIFT) < 0)) {
      window::ShowRenderer(renderer::Name());
    }
    m->message = WM_NULL;
  }
  return r;
}

REAL(ShowCursor);
int WINAPI My_ShowCursor(BOOL show) {
  int r;
  const bool changed = window::ShowCursor(show, r);
  if (!changed) r = Real_ShowCursor(show);
  if (g_showCursor.Next()) LOG("ShowCursor(%d) -> %d%s", show, r, changed ? " [windowed]" : "");
  return r;
}

Limited g_setCursor(20);
REAL(SetCursorPos);
BOOL WINAPI My_SetCursorPos(int x, int y) {
  BOOL r = Real_SetCursorPos(x, y);
  if (g_setCursor.Next()) LOG("SetCursorPos(%d,%d) -> %d", x, y, r);
  return r;
}

REAL(MessageBoxA);
int WINAPI My_MessageBoxA(HWND hwnd, LPCSTR text, LPCSTR caption, UINT type) {
  LOG("MessageBoxA('%s', '%s', %#x)", Str(caption), Str(text), type);
  int r = Real_MessageBoxA(hwnd, text, caption, type);
  LOG("  MessageBoxA -> %d", r);
  return r;
}

REAL(DialogBoxParamA);
INT_PTR WINAPI My_DialogBoxParamA(HINSTANCE inst, LPCSTR tmpl, HWND parent, DLGPROC proc, LPARAM lp) {
  char b[16];
  LOG("DialogBoxParamA(template=%s)", Name(tmpl, b));
  INT_PTR r = Real_DialogBoxParamA(inst, tmpl, parent, proc, lp);
  LOG("  DialogBoxParamA -> %d", int(r));
  return r;
}

REAL(FindWindowA);
HWND WINAPI My_FindWindowA(LPCSTR cls, LPCSTR title) {
  char b[16];
  HWND r = Real_FindWindowA(cls, title);
  LOG("FindWindowA(class='%s' title='%s') -> %p", Name(cls, b), Str(title), r);
  return r;
}

// ----------------------------------------------------------------- GDI32 ---

Limited g_devcaps(80);
REAL(GetDeviceCaps);
int WINAPI My_GetDeviceCaps(HDC dc, int index) {
  int r = Real_GetDeviceCaps(dc, index);
  const int real = r;
  const bool changed = window::DeviceCaps(index, r);
  if (g_devcaps.Next()) {
    if (changed)
      LOG("GetDeviceCaps(%d) -> %d (real %d) [windowed]", index, r, real);
    else
      LOG("GetDeviceCaps(%d) -> %d", index, r);
  }
  return r;
}

REAL(CreateDIBSection);
HBITMAP WINAPI My_CreateDIBSection(HDC dc, const BITMAPINFO* bi, UINT usage, VOID** bits, HANDLE sec, DWORD off) {
  HBITMAP r = Real_CreateDIBSection(dc, bi, usage, bits, sec, off);
  const BITMAPINFOHEADER& h = bi->bmiHeader;
  LOG("CreateDIBSection(%ldx%ld %u bpp compr=%lu clrUsed=%lu usage=%u) -> %p bits=%p", h.biWidth, h.biHeight,
      h.biBitCount, h.biCompression, h.biClrUsed, usage, r, bits ? *bits : nullptr);
  return r;
}

Rate g_stretch("StretchDIBits");
REAL(StretchDIBits);

// Software renderer presentation (phase 4): the game blits its 640x480 frame
// 1:1 into the child window; scale it into the view rectangle instead and
// paint the bars around it black.
bool ScaleIntoWindow(HDC dc, int& dx, int& dy, int& dw, int& dh) {
  if (!window::Active() || dx != 0 || dy != 0 || dw != window::kGameWidth || dh != window::kGameHeight) return false;
  HWND hwnd = WindowFromDC(dc);
  if (!window::IsGameChild(hwnd)) return false;
  RECT rc;
  GetClientRect(hwnd, &rc);
  const RECT v = window::ViewRect(rc.right, rc.bottom);
  if (v.left == 0 && v.top == 0 && v.right == dw && v.bottom == dh) return false;  // 1:1 anyway
  HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
  const RECT bars[] = {{0, 0, rc.right, v.top}, {0, v.bottom, rc.right, rc.bottom},
                       {0, v.top, v.left, v.bottom}, {v.right, v.top, rc.right, v.bottom}};
  for (const RECT& b : bars)
    if (b.right > b.left && b.bottom > b.top) FillRect(dc, &b, black);
  if (shim::config.linearFilter) {
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
  } else {
    SetStretchBltMode(dc, COLORONCOLOR);
  }
  dx = v.left;
  dy = v.top;
  dw = v.right - v.left;
  dh = v.bottom - v.top;
  return true;
}

int WINAPI My_StretchDIBits(HDC dc, int dx, int dy, int dw, int dh, int sx, int sy, int sw, int sh, const VOID* bits,
                            const BITMAPINFO* bi, UINT usage, DWORD rop) {
  // Smooth Shading, software-drawn view (cockpit): show it through OpenGL.
  const bool fullFrame = dx == 0 && dy == 0 && dw == window::kGameWidth && dh == window::kGameHeight && sx == 0 &&
                         sy == 0 && sw == window::kGameWidth && sh == window::kGameHeight &&
                         usage == DIB_RGB_COLORS && rop == SRCCOPY;
  if (fullFrame && window::Active() && window::IsGameChild(WindowFromDC(dc)) && glpresent::PresentDib(dc, bits, bi)) {
    g_stretch.Tick("shown through OpenGL");
    return sh;
  }
  if (fullFrame) {
    bits = renderer::SoftwareFrame(bits, bi, !window::Active() || glpresent::Broken());
    renderer::ClearFrame();  // not shown through OpenGL: drop the recorded polygons
    capture::SaveDib(bits, bi);
  }
  ScaleIntoWindow(dc, dx, dy, dw, dh);
  int r = Real_StretchDIBits(dc, dx, dy, dw, dh, sx, sy, sw, sh, bits, bi, usage, rop);
  char d[200];
  std::snprintf(d, sizeof(d), "dst=%d,%d %dx%d src=%d,%d %dx%d dib=%ldx%ld %ubpp usage=%u rop=%#lx -> %d", dx, dy,
                dw, dh, sx, sy, sw, sh, bi->bmiHeader.biWidth, bi->bmiHeader.biHeight, bi->bmiHeader.biBitCount, usage,
                rop, r);
  g_stretch.Tick(d);
  return r;
}

REAL(CreatePalette);
HPALETTE WINAPI My_CreatePalette(const LOGPALETTE* lp) {
  HPALETTE r = Real_CreatePalette(lp);
  LOG("CreatePalette(entries=%u flags[0]=%#x) -> %p", lp->palNumEntries, lp->palNumEntries ? lp->palPalEntry[0].peFlags : 0,
      r);
  return r;
}

Rate g_animate("AnimatePalette");
REAL(AnimatePalette);
BOOL WINAPI My_AnimatePalette(HPALETTE pal, UINT start, UINT count, const PALETTEENTRY* e) {
  BOOL r = Real_AnimatePalette(pal, start, count, e);
  char d[80];
  std::snprintf(d, sizeof(d), "pal=%p start=%u count=%u -> %d", pal, start, count, r);
  g_animate.Tick(d);
  return r;
}

Limited g_realize(20);
REAL(RealizePalette);
UINT WINAPI My_RealizePalette(HDC dc) {
  UINT r = Real_RealizePalette(dc);
  if (g_realize.Next()) LOG("RealizePalette -> %u", r);
  return r;
}

Limited g_select(20);
REAL(SelectPalette);
HPALETTE WINAPI My_SelectPalette(HDC dc, HPALETTE pal, BOOL bg) {
  HPALETTE r = Real_SelectPalette(dc, pal, bg);
  if (g_select.Next()) LOG("SelectPalette(%p bg=%d) -> %p", pal, bg, r);
  return r;
}

REAL(SetSystemPaletteUse);
UINT WINAPI My_SetSystemPaletteUse(HDC dc, UINT use) {
  UINT r = Real_SetSystemPaletteUse(dc, use);
  LOG("SetSystemPaletteUse(%u) -> %u", use, r);
  return r;
}

Limited g_sysPal(10);
REAL(GetSystemPaletteEntries);
UINT WINAPI My_GetSystemPaletteEntries(HDC dc, UINT start, UINT n, LPPALETTEENTRY e) {
  UINT r = Real_GetSystemPaletteEntries(dc, start, n, e);
  if (g_sysPal.Next()) LOG("GetSystemPaletteEntries(start=%u n=%u) -> %u", start, n, r);
  return r;
}

REAL(ChoosePixelFormat);
int WINAPI My_ChoosePixelFormat(HDC dc, const PIXELFORMATDESCRIPTOR* p) {
  int r = Real_ChoosePixelFormat(dc, p);
  LOG("ChoosePixelFormat(flags=%#lx type=%u color=%u alpha=%u depth=%u stencil=%u) -> %d", p->dwFlags, p->iPixelType,
      p->cColorBits, p->cAlphaBits, p->cDepthBits, p->cStencilBits, r);
  return r;
}

REAL(SetPixelFormat);
BOOL WINAPI My_SetPixelFormat(HDC dc, int fmt, const PIXELFORMATDESCRIPTOR* p) {
  BOOL r = Real_SetPixelFormat(dc, fmt, p);
  LOG("SetPixelFormat(%d) -> %d", fmt, r);
  return r;
}

Rate g_swap("SwapBuffers");
REAL(SwapBuffers);
BOOL WINAPI My_SwapBuffers(HDC dc) {
  glpresent::BeforeSwap(dc);
  BOOL r = Real_SwapBuffers(dc);
  glpresent::AfterSwap();
  g_swap.Tick(r ? "ok" : "FAILED");
  return r;
}

// -------------------------------------------------------------- OPENGL32 ---
// (prototypes from GL/gl.h; the shim itself does not link opengl32)

static HGLRC(WINAPI* Real_wglCreateContext)(HDC) = nullptr;
HGLRC WINAPI My_wglCreateContext(HDC dc) {
  HGLRC r = Real_wglCreateContext(dc);
  LOG("wglCreateContext -> %p", r);
  return r;
}

static BOOL(WINAPI* Real_wglMakeCurrent)(HDC, HGLRC) = nullptr;
BOOL WINAPI My_wglMakeCurrent(HDC dc, HGLRC rc) {
  BOOL r = Real_wglMakeCurrent(dc, rc);
  LOG("wglMakeCurrent(rc=%p) -> %d", rc, r);
  if (r) glpresent::AfterMakeCurrent(dc, rc);
  return r;
}

static BOOL(WINAPI* Real_wglDeleteContext)(HGLRC) = nullptr;
BOOL WINAPI My_wglDeleteContext(HGLRC rc) {
  glpresent::BeforeDeleteContext(rc);
  BOOL r = Real_wglDeleteContext(rc);
  LOG("wglDeleteContext(%p) -> %d", rc, r);
  return r;
}

// Mirrored text in Smooth Shading: the game's 8x8 font (glBitmap, compiled into
// display lists) is stored least significant bit first and the game sets
// GL_UNPACK_LSB_FIRST = 1 for it. Today's drivers (seen on AMD) ignore that
// flag for glBitmap, so every letter comes out mirrored. With FixMirroredText
// the shim keeps the driver at LSB_FIRST = 0 and reverses the bits itself
// whenever the game asked for LSB_FIRST (glBitmap and glPolygonStipple).
struct Unpack {
  GLint lsbFirst = 0, rowLength = 0, alignment = 4;
} g_unpack;

Limited g_pixelStore(30);
static void(APIENTRY* Real_glPixelStorei)(GLenum, GLint) = nullptr;
void APIENTRY My_glPixelStorei(GLenum p, GLint v) {
  if (p == GL_UNPACK_LSB_FIRST) g_unpack.lsbFirst = v;
  if (p == GL_UNPACK_ROW_LENGTH) g_unpack.rowLength = v;
  if (p == GL_UNPACK_ALIGNMENT) g_unpack.alignment = v;
  const bool fix = p == GL_UNPACK_LSB_FIRST && v != 0 && shim::config.fixMirroredText;
  if (g_pixelStore.Next()) LOG("glPixelStorei(%#x, %d)%s", p, v, fix ? " [bits reversed by the shim]" : "");
  Real_glPixelStorei(p, fix ? 0 : v);
}

BYTE ReverseBits(BYTE b) {
  b = BYTE((b & 0xF0) >> 4 | (b & 0x0F) << 4);
  b = BYTE((b & 0xCC) >> 2 | (b & 0x33) << 2);
  return BYTE((b & 0xAA) >> 1 | (b & 0x55) << 1);
}

// Copy of a 1-bit image of w x h pixels with the bits of every byte reversed,
// laid out as the current unpack state says; empty if no reversal is needed.
std::basic_string<BYTE> ReversedBitmap(GLsizei w, GLsizei h, const GLubyte* data) {
  if (!shim::config.fixMirroredText || !g_unpack.lsbFirst || !data || w <= 0 || h <= 0) return {};
  const GLint pixels = g_unpack.rowLength > 0 ? g_unpack.rowLength : w;
  const GLint a = g_unpack.alignment > 0 ? g_unpack.alignment : 1;
  const size_t stride = size_t((((pixels + 7) / 8) + a - 1) / a * a);
  std::basic_string<BYTE> out(data, data + stride * size_t(h));
  for (BYTE& b : out) b = ReverseBits(b);
  return out;
}

Limited g_pixelZoom(30);
static void(APIENTRY* Real_glPixelZoom)(GLfloat, GLfloat) = nullptr;
void APIENTRY My_glPixelZoom(GLfloat x, GLfloat y) {
  if (g_pixelZoom.Next()) LOG("glPixelZoom(%g, %g)", x, y);
  Real_glPixelZoom(x, y);
}

Limited g_rasterPos(40);
static void(APIENTRY* Real_glRasterPos2i)(GLint, GLint) = nullptr;
void APIENTRY My_glRasterPos2i(GLint x, GLint y) {
  if (g_rasterPos.Next()) LOG("glRasterPos2i(%d, %d)", x, y);
  glpresent::BeforePixels();
  Real_glRasterPos2i(x, y);
}
static void(APIENTRY* Real_glRasterPos2f)(GLfloat, GLfloat) = nullptr;
void APIENTRY My_glRasterPos2f(GLfloat x, GLfloat y) {
  if (g_rasterPos.Next()) LOG("glRasterPos2f(%g, %g)", x, y);
  glpresent::BeforePixels();
  Real_glRasterPos2f(x, y);
}
static void(APIENTRY* Real_glRasterPos2d)(GLdouble, GLdouble) = nullptr;
void APIENTRY My_glRasterPos2d(GLdouble x, GLdouble y) {
  if (g_rasterPos.Next()) LOG("glRasterPos2d(%g, %g)", x, y);
  glpresent::BeforePixels();
  Real_glRasterPos2d(x, y);
}

// Resolution-dependent OpenGL state goes through gl_present (native resolution).
Limited g_viewport(40);
static void(APIENTRY* Real_glViewport)(GLint, GLint, GLsizei, GLsizei) = nullptr;
void APIENTRY My_glViewport(GLint x, GLint y, GLsizei w, GLsizei h) {
  if (g_viewport.Next()) LOG("glViewport(%d,%d %dx%d)", x, y, w, h);
  if (!glpresent::Viewport(x, y, w, h)) Real_glViewport(x, y, w, h);
}

Limited g_lineWidth(20);
static void(APIENTRY* Real_glLineWidth)(GLfloat) = nullptr;
void APIENTRY My_glLineWidth(GLfloat w) {
  if (g_lineWidth.Next()) LOG("glLineWidth(%g)", w);
  if (!glpresent::LineWidth(w)) Real_glLineWidth(w);
}

Limited g_pointSize(20);
static void(APIENTRY* Real_glPointSize)(GLfloat) = nullptr;
void APIENTRY My_glPointSize(GLfloat s) {
  if (g_pointSize.Next()) LOG("glPointSize(%g)", s);
  if (!glpresent::PointSize(s)) Real_glPointSize(s);
}

static void(APIENTRY* Real_glBegin)(GLenum) = nullptr;
void APIENTRY My_glBegin(GLenum mode) {
  glpresent::BeforeGeometry();
  Real_glBegin(mode);
}

static void(APIENTRY* Real_glRectf)(GLfloat, GLfloat, GLfloat, GLfloat) = nullptr;
void APIENTRY My_glRectf(GLfloat x1, GLfloat y1, GLfloat x2, GLfloat y2) {
  glpresent::BeforeGeometry();
  Real_glRectf(x1, y1, x2, y2);
}

Limited g_ortho(40);
static void(APIENTRY* Real_glOrtho)(GLdouble, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble) = nullptr;
void APIENTRY My_glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
  if (g_ortho.Next()) LOG("glOrtho(%g %g %g %g %g %g)", l, r, b, t, n, f);
  Real_glOrtho(l, r, b, t, n, f);
}

Rate g_drawPixels("glDrawPixels");
static void(APIENTRY* Real_glDrawPixels)(GLsizei, GLsizei, GLenum, GLenum, const GLvoid*) = nullptr;
void APIENTRY My_glDrawPixels(GLsizei w, GLsizei h, GLenum format, GLenum type, const GLvoid* p) {
  char d[80];
  std::snprintf(d, sizeof(d), "%dx%d format=%#x type=%#x", w, h, format, type);
  g_drawPixels.Tick(d);
  Real_glDrawPixels(w, h, format, type, p);
}

Rate g_bitmap("glBitmap");
Limited g_bitmapDetail(40);
static void(APIENTRY* Real_glBitmap)(GLsizei, GLsizei, GLfloat, GLfloat, GLfloat, GLfloat, const GLubyte*) = nullptr;
void APIENTRY My_glBitmap(GLsizei w, GLsizei h, GLfloat xo, GLfloat yo, GLfloat xm, GLfloat ym, const GLubyte* b) {
  char d[80];
  std::snprintf(d, sizeof(d), "%dx%d", w, h);
  g_bitmap.Tick(d);
  if (g_bitmapDetail.Next())
    LOG("glBitmap(%dx%d orig=%g,%g move=%g,%g first bytes %02x %02x %02x)", w, h, xo, yo, xm, ym, b ? b[0] : 0,
        b ? b[1] : 0, b ? b[2] : 0);
  const auto reversed = ReversedBitmap(w, h, b);
  Real_glBitmap(w, h, xo, yo, xm, ym, reversed.empty() ? b : reversed.data());
}

static void(APIENTRY* Real_glPolygonStipple)(const GLubyte*) = nullptr;
void APIENTRY My_glPolygonStipple(const GLubyte* mask) {
  const auto reversed = ReversedBitmap(32, 32, mask);
  Real_glPolygonStipple(reversed.empty() ? mask : reversed.data());
}

Limited g_scissor(20);
static void(APIENTRY* Real_glScissor)(GLint, GLint, GLsizei, GLsizei) = nullptr;
void APIENTRY My_glScissor(GLint x, GLint y, GLsizei w, GLsizei h) {
  if (g_scissor.Next()) LOG("glScissor(%d,%d %dx%d)", x, y, w, h);
  if (!glpresent::Scissor(x, y, w, h)) Real_glScissor(x, y, w, h);
}

// -------------------------------------------------------------- KERNEL32 ---

REAL(GetVolumeInformationA);
BOOL WINAPI My_GetVolumeInformationA(LPCSTR root, LPSTR name, DWORD nameSize, LPDWORD serial, LPDWORD maxLen,
                                     LPDWORD flags, LPSTR fs, DWORD fsSize) {
  if (cdrom::FakeVolume(root, name, nameSize, serial, maxLen, flags, fs, fsSize)) {
    LOG("GetVolumeInformationA('%s') -> 1 label='Flanker' [emulated CD]", Str(root));
    return TRUE;
  }
  BOOL r = Real_GetVolumeInformationA(root, name, nameSize, serial, maxLen, flags, fs, fsSize);
  LOG("GetVolumeInformationA('%s') -> %d label='%s' fs='%s'", Str(root), r, (r && name) ? name : "",
      (r && fs) ? fs : "");
  return r;
}

// Paths on the emulated CD drive are redirected into game\cd.
struct Path {
  LPCSTR used;
  std::string redirected;
  explicit Path(LPCSTR p) : used(p) {
    if (cdrom::Redirect(p, redirected)) used = redirected.c_str();
  }
  bool Changed() const { return !redirected.empty(); }
  const char* Note() const { return Changed() ? " [CD]" : ""; }
};

Limited g_createFile(400);
REAL(CreateFileA);
HANDLE WINAPI My_CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD attr,
                             HANDLE tmpl) {
  const Path p(path);
  HANDLE r = Real_CreateFileA(p.used, access, share, sa, disp, attr, tmpl);
  DWORD err = GetLastError();
  if (g_createFile.Next())
    LOG("CreateFileA('%s' access=%#lx disp=%lu) -> %s (err %lu)%s", Str(p.used), access, disp,
        r == INVALID_HANDLE_VALUE ? "FAILED" : "ok", r == INVALID_HANDLE_VALUE ? err : 0, p.Note());
  SetLastError(err);
  return r;
}

REAL(FindFirstFileA);
HANDLE WINAPI My_FindFirstFileA(LPCSTR pattern, LPWIN32_FIND_DATAA fd) {
  const Path p(pattern);
  HANDLE r = Real_FindFirstFileA(p.used, fd);
  DWORD err = GetLastError();
  LOG("FindFirstFileA('%s') -> %s%s", Str(p.used), r == INVALID_HANDLE_VALUE ? "none" : fd->cFileName, p.Note());
  SetLastError(err);
  return r;
}

Limited g_attrs(200);
REAL(GetFileAttributesA);
DWORD WINAPI My_GetFileAttributesA(LPCSTR path) {
  const Path p(path);
  DWORD r = Real_GetFileAttributesA(p.used);
  DWORD err = GetLastError();
  if (g_attrs.Next()) LOG("GetFileAttributesA('%s') -> %#lx%s", Str(p.used), r, p.Note());
  SetLastError(err);
  return r;
}

REAL(SetCurrentDirectoryA);
BOOL WINAPI My_SetCurrentDirectoryA(LPCSTR path) {
  const Path p(path);
  BOOL r = Real_SetCurrentDirectoryA(p.used);
  LOG("SetCurrentDirectoryA('%s') -> %d%s", Str(p.used), r, p.Note());
  return r;
}

REAL(LoadLibraryA);
HMODULE WINAPI My_LoadLibraryA(LPCSTR name) {
  HMODULE r = Real_LoadLibraryA(name);
  LOG("LoadLibraryA('%s') -> %p", Str(name), r);
  return r;
}

REAL(GetProcAddress);
FARPROC WINAPI My_GetProcAddress(HMODULE mod, LPCSTR name) {
  char b[16], m[MAX_PATH] = "?";
  GetModuleFileNameA(mod, m, MAX_PATH);
  FARPROC r = Real_GetProcAddress(mod, name);
  LOG("GetProcAddress(%s, %s) -> %p", m, Name(name, b), reinterpret_cast<void*>(r));
  if (!IS_INTRESOURCE(name) && std::strcmp(name, "joyGetPosEx") == 0) return joystick::GetPosEx(r);
  return r;
}

bool IsSimulator(LPCSTR app, LPSTR cmd) {
  char buf[1024] = "";
  std::snprintf(buf, sizeof(buf), "%s %s", app ? app : "", cmd ? cmd : "");
  _strlwr(buf);
  return std::strstr(buf, "fsim") != nullptr;
}

REAL(CreateProcessA);
BOOL WINAPI My_CreateProcessA(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL inherit,
                              DWORD flags, LPVOID env, LPCSTR dir, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi) {
  const bool sim = IsSimulator(app, cmd);
  // e.g. "mplayer /play /close "<cd>:\su27\cd\video\intro.avi"" or "winhlp32 <cd>:\su27\cd\help\flanker.hlp"
  std::string redirected;
  if (cdrom::RedirectInText(cmd, redirected)) cmd = redirected.data();
  LOG("CreateProcessA(app='%s' cmd='%s' flags=%#lx dir='%s')%s%s", Str(app), Str(cmd), flags, Str(dir),
      redirected.empty() ? "" : " [CD]", sim ? " -> simulator, loading the shim into it" : "");
  if (!sim) {
    BOOL r = Real_CreateProcessA(app, cmd, pa, ta, inherit, flags, env, dir, si, pi);
    LOG("  CreateProcessA -> %d (err %lu)", r, r ? 0 : GetLastError());
    return r;
  }
  BOOL r = Real_CreateProcessA(app, cmd, pa, ta, inherit, flags | CREATE_SUSPENDED, env, dir, si, pi);
  if (!r) {
    LOG("  CreateProcessA FAILED (err %lu)", GetLastError());
    return r;
  }
  const char* why = nullptr;
  if (inject::AddShimImport(pi->hProcess, &why))
    LOG("  shim import added to pid %lu", pi->dwProcessId);
  else
    LOG("  could not add the shim to pid %lu: %s (the simulator runs without it)", pi->dwProcessId, why);
  if (!(flags & CREATE_SUSPENDED)) ResumeThread(pi->hThread);
  return r;
}

// ----------------------------------------------------------------- WINMM ---

REAL(mciSendStringA);
MCIERROR WINAPI My_mciSendStringA(LPCSTR cmd, LPSTR ret, UINT retLen, HWND cb) {
  std::string redirected;
  if (cdrom::RedirectInText(cmd, redirected)) cmd = redirected.c_str();
  MCIERROR r = Real_mciSendStringA(cmd, ret, retLen, cb);
  LOG("mciSendStringA('%s') -> %lu%s", Str(cmd), r, redirected.empty() ? "" : " [CD]");
  return r;
}

REAL(waveOutOpen);
MMRESULT WINAPI My_waveOutOpen(LPHWAVEOUT out, UINT device, LPCWAVEFORMATEX f, DWORD_PTR callback, DWORD_PTR instance,
                               DWORD flags) {
  MMRESULT r = Real_waveOutOpen(out, device, f, callback, instance, flags);
  LOG("waveOutOpen(%lu Hz, %u bit, %u channel) -> %u", f ? f->nSamplesPerSec : 0, f ? f->wBitsPerSample : 0,
      f ? f->nChannels : 0, r);
  return r;
}

// The game plays its sound with 4 buffers in a circle and, when one has been
// played, zeroes all of its flags (0x4346CA) instead of just WHDR_DONE. Windows
// 95 did not mind; today's refuses a buffer without WHDR_PREPARED, and the game
// waits for it forever: silence after the first 1.5 seconds. The buffer
// still is prepared, only the flag is missing.
REAL(waveOutWrite);
MMRESULT WINAPI My_waveOutWrite(HWAVEOUT out, LPWAVEHDR h, UINT size) {
  static Limited lim(1);
  if (h && !(h->dwFlags & (WHDR_PREPARED | WHDR_INQUEUE))) h->dwFlags |= WHDR_PREPARED;
  MMRESULT r = Real_waveOutWrite(out, h, size);
  if (r != MMSYSERR_NOERROR && lim.Next()) LOG("waveOutWrite -> %u", r);
  return r;
}

// Not winmm's: see joystick.h.
REAL(joySetCapture);
MMRESULT WINAPI My_joySetCapture(HWND hwnd, UINT id, UINT period, BOOL changed) {
  MMRESULT r = joystick::SetCapture(hwnd, id, period, changed);
  LOG("joySetCapture(id=%u period=%u) -> %u [shim]", id, period, r);
  return r;
}

REAL(joyReleaseCapture);
MMRESULT WINAPI My_joyReleaseCapture(UINT id) {
  MMRESULT r = joystick::ReleaseCapture(id);
  LOG("joyReleaseCapture(id=%u) -> %u [shim]", id, r);
  return r;
}

// -------------------------------------------------------------- ADVAPI32 ---

REAL(RegCreateKeyExA);
LSTATUS WINAPI My_RegCreateKeyExA(HKEY key, LPCSTR sub, DWORD res, LPSTR cls, DWORD opt, REGSAM sam,
                                  const LPSECURITY_ATTRIBUTES sa, PHKEY out, LPDWORD disp) {
  LSTATUS r = Real_RegCreateKeyExA(key, sub, res, cls, opt, sam, sa, out, disp);
  LOG("RegCreateKeyExA(%p '%s') -> %ld", key, Str(sub), r);
  return r;
}

REAL(RegSetValueExA);
LSTATUS WINAPI My_RegSetValueExA(HKEY key, LPCSTR name, DWORD res, DWORD type, const BYTE* data, DWORD size) {
  LSTATUS r = Real_RegSetValueExA(key, name, res, type, data, size);
  LOG("RegSetValueExA('%s' type=%lu size=%lu) -> %ld", Str(name), type, size, r);
  return r;
}

// ------------------------------------------------------------- the table ---

struct Entry {
  const char* dll;
  const char* name;
  void* hook;
  void** real;
};

#define E(dll, fn) {dll, #fn, reinterpret_cast<void*>(&My_##fn), reinterpret_cast<void**>(&Real_##fn)}

const Entry kHooks[] = {
    E("USER32.dll", RegisterClassA),
    E("USER32.dll", CreateWindowExA),
    E("USER32.dll", ChangeDisplaySettingsA),
    E("USER32.dll", SetWindowPos),
    E("USER32.dll", MoveWindow),
    E("USER32.dll", ShowWindow),
    E("USER32.dll", GetSystemMetrics),
    E("USER32.dll", ShowCursor),
    E("USER32.dll", PeekMessageA),
    E("USER32.dll", SetCursorPos),
    E("USER32.dll", MessageBoxA),
    E("USER32.dll", DialogBoxParamA),
    E("USER32.dll", FindWindowA),
    E("GDI32.dll", GetDeviceCaps),
    E("GDI32.dll", CreateDIBSection),
    E("GDI32.dll", StretchDIBits),
    E("GDI32.dll", CreatePalette),
    E("GDI32.dll", AnimatePalette),
    E("GDI32.dll", RealizePalette),
    E("GDI32.dll", SelectPalette),
    E("GDI32.dll", SetSystemPaletteUse),
    E("GDI32.dll", GetSystemPaletteEntries),
    E("GDI32.dll", ChoosePixelFormat),
    E("GDI32.dll", SetPixelFormat),
    E("GDI32.dll", SwapBuffers),
    E("OPENGL32.dll", wglCreateContext),
    E("OPENGL32.dll", wglMakeCurrent),
    E("OPENGL32.dll", wglDeleteContext),
    E("OPENGL32.dll", glPixelStorei),
    E("OPENGL32.dll", glPixelZoom),
    E("OPENGL32.dll", glRasterPos2i),
    E("OPENGL32.dll", glRasterPos2f),
    E("OPENGL32.dll", glRasterPos2d),
    E("OPENGL32.dll", glViewport),
    E("OPENGL32.dll", glLineWidth),
    E("OPENGL32.dll", glPointSize),
    E("OPENGL32.dll", glBegin),
    E("OPENGL32.dll", glRectf),
    E("OPENGL32.dll", glOrtho),
    E("OPENGL32.dll", glDrawPixels),
    E("OPENGL32.dll", glBitmap),
    E("OPENGL32.dll", glPolygonStipple),
    E("OPENGL32.dll", glScissor),
    E("KERNEL32.dll", GetVolumeInformationA),
    E("KERNEL32.dll", CreateFileA),
    E("KERNEL32.dll", FindFirstFileA),
    E("KERNEL32.dll", GetFileAttributesA),
    E("KERNEL32.dll", SetCurrentDirectoryA),
    E("KERNEL32.dll", LoadLibraryA),
    E("KERNEL32.dll", GetProcAddress),
    E("KERNEL32.dll", CreateProcessA),
    E("WINMM.dll", mciSendStringA),
    E("WINMM.dll", waveOutOpen),
    E("WINMM.dll", waveOutWrite),
    E("WINMM.dll", joySetCapture),
    E("WINMM.dll", joyReleaseCapture),
    E("ADVAPI32.dll", RegCreateKeyExA),
    E("ADVAPI32.dll", RegSetValueExA),
};

}  // namespace

void Install(HMODULE exe) {
  int total = 0;
  for (const Entry& e : kHooks) {
    int n = iat::Hook(exe, e.dll, e.name, e.hook, e.real);
    if (n) {
      LOG("hook %s!%s (%d slot%s)", e.dll, e.name, n, n == 1 ? "" : "s");
      total += n;
    }
  }
  LOG("%d import slots hooked", total);
}

void LogSummary() {
  LOG("summary: StretchDIBits=%ld SwapBuffers=%ld AnimatePalette=%ld glDrawPixels=%ld glBitmap=%ld "
      "GetDeviceCaps=%ld GetSystemMetrics=%ld CreateFileA=%ld",
      g_stretch.total.load(), g_swap.total.load(), g_animate.total.load(), g_drawPixels.total.load(),
      g_bitmap.total.load(), g_devcaps.calls.load(), g_metrics.calls.load(), g_createFile.calls.load());
}

}  // namespace hooks
