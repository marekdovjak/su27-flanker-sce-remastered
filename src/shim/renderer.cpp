#include "renderer.h"

#include <intrin.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "config.h"
#include "driver.h"
#include "fine_space.h"
#include "glyph.h"
#include "log.h"
#include "shim.h"
#include "window.h"

namespace renderer {

// The game's rasterizer (named from inline assembly). It is hand-written and
// does not keep EBX, which compiled code relies on: never call it directly.
void* g_softPolygon = nullptr;
void* g_softLine = nullptr;    // likewise
void* g_softSymbol = nullptr;  // likewise
void* g_softText = nullptr;    // likewise
void* g_softPoint = nullptr;   // likewise

__declspec(naked) static void __cdecl SoftPoint(int, int, int) {
  __asm {
    push ebx
    push esi
    push edi
    push ebp
    push dword ptr [esp + 28]   ; colour
    push dword ptr [esp + 28]   ; y
    push dword ptr [esp + 28]   ; x
    call dword ptr [g_softPoint]
    add esp, 12
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
  }
}

__declspec(naked) static void __cdecl SoftPolygon(int, short*) {
  __asm {
    push ebx
    push esi
    push edi
    push ebp
    push dword ptr [esp + 24]   ; xy
    push dword ptr [esp + 24]   ; n
    call dword ptr [g_softPolygon]
    add esp, 8
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
  }
}

__declspec(naked) static void __cdecl SoftSymbol(const WORD*, int, int) {
  __asm {
    push ebx
    push esi
    push edi
    push ebp
    push dword ptr [esp + 28]   ; y
    push dword ptr [esp + 28]   ; x
    push dword ptr [esp + 28]   ; symbol
    call dword ptr [g_softSymbol]
    add esp, 12
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
  }
}

__declspec(naked) static void __cdecl SoftText(int, int, const BYTE*, int) {
  __asm {
    push ebx
    push esi
    push edi
    push ebp
    push dword ptr [esp + 32]   ; n
    push dword ptr [esp + 32]   ; text
    push dword ptr [esp + 32]   ; y
    push dword ptr [esp + 32]   ; x
    call dword ptr [g_softText]
    add esp, 16
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
  }
}

__declspec(naked) static void __cdecl SoftLine(int, int, int, int) {
  __asm {
    push ebx
    push esi
    push edi
    push ebp
    push dword ptr [esp + 32]   ; y2
    push dword ptr [esp + 32]   ; x2
    push dword ptr [esp + 32]   ; y1
    push dword ptr [esp + 32]   ; x1
    call dword ptr [g_softLine]
    add esp, 16
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
  }
}

// What the game's picture function holds, and did it draw the cockpit into the
// frame being drawn (named from inline assembly).
void* g_softImage = nullptr;
int g_cockpit = 0;

// Replaces the function for pictures. The cockpit is one picture or, if the
// pilot looks to a side, two (FUN_0040453d); instruments and HUD come after it.
__declspec(naked) static void My_Image() {
  __asm {
    cmp dword ptr [esp], 0x40455F
    jne other
    mov dword ptr [g_cockpit], 1
  other:
    jmp dword ptr [g_softImage]
  }
}

namespace {

Kind g_kind = Kind::Software;
Style g_style = Style::Flat;
bool g_started = false;      // the mission runs
bool g_glPresent = false;    // 8-bit frames go through OpenGL from now on
bool g_noHighRes = false;    // its pictures could not be shown, see SoftwareFrame
Frame g_frame;  // being recorded
Frame g_shown;  // the last one shown: a repaint of the window brings no new polygons

// What the game would have drawn where its frame has the key colour.
constexpr size_t kPixels = size_t(window::kGameWidth) * window::kGameHeight;
std::vector<uint8_t> g_under(kPixels);
std::vector<uint8_t> g_aside(kPixels);  // scratch, see DrawOntoFrame
bool g_hideModel = false;  // see HideModel
float g_depth = 0;          // see SetDepth
const BYTE* g_smoothColours = nullptr;  // of its points, if the polygon comes from the driver's smoothPoly

constexpr DWORD kSoftPolygon = 0x45BEB8;  // FUN_0045beb8, what driver::SoftPolygon() holds
constexpr DWORD kSoftLine = 0x45BEEB;     // FUN_0045beeb, what driver::SoftLine() holds
constexpr DWORD kSoftSymbol = 0x45BEC5;   // FUN_0045bec5, what driver::SoftSymbol() holds
constexpr DWORD kSoftText = 0x45BED6;     // FUN_0045bed6, what driver::SoftText() holds
constexpr DWORD kSoftImage = 0x45BB6B;    // FUN_0045bb6b, what driver::SoftImage() holds
constexpr DWORD kRectangle = 0x45B8A8;    // in FUN_0045b85b(x1, y1, x2, y2), behind its polygon call
constexpr DWORD kGetPixel = 0x45BE96;     // FUN_0045be96, what driver::GetPixelPtr() holds
constexpr DWORD kSoftPoint = 0x45BE85;    // FUN_0045be85(x, y, colour), what 0x47E310 holds (the driver's "span")
constexpr DWORD kScene = 0x4504D7;        // FUN_004504d7(camera), draws the 3D scene
constexpr DWORD kCockpit = 0x425534;      // FUN_00425534(view), draws the scene and the cockpit
constexpr DWORD kCockpitPtr = 0x45EB1C;   // where the view's table of functions holds it
constexpr DWORD kMainCamera = 0x51AED0;

// One of the reserved system colours: the game's own ones are 10 to 245. Not 0
// or 7, the game draws distant objects with them (0x40ADF0). gl_present logs
// which of the reserved ones it uses.
constexpr uint8_t kKey = 250;

using PresentFn = int(__cdecl*)();
using SmoothFn = void(__cdecl*)(int, short*, BYTE*);

void Clear(Frame& f) {
  f.polys.clear();
  f.points.clear();
  f.colours.clear();
  f.models.clear();
  f.extra = 0;
  f.cockpit = false;
}

// Leaving the new renderer: parts of the frame the game does not redraw every
// time must not keep the key colour.
void RemoveKey() {
  BYTE* screen = driver::ScreenBits();
  if (!screen) return;
  for (size_t i = 0; i < kPixels; ++i)
    if (screen[i] == kKey) screen[i] = g_under[i];
}

bool Smooth() { return g_kind == Kind::OpenGL || (g_kind == Kind::New && g_style == Style::Smooth); }

void Select(Kind kind, Style style) {
  const bool wasNew = g_kind == Kind::New;
  g_kind = kind;
  g_style = style;
  driver::Select(Smooth() ? 8 : 1);
  if (kind == Kind::New && style == Style::Smooth) driver::Flags() |= 0x8;
  else driver::Flags() = WORD(driver::Flags() & ~0x8);
  if (kind != Kind::OpenGL) g_glPresent = true;
  if (kind != Kind::New) {
    if (wasNew) RemoveKey();
    ClearFrame();
  }
}

// ---- widescreen ----

// The camera (0x51AED0 and others) as FUN_00402d20 computes it.
#pragma pack(push, 1)
struct Camera {
  BYTE unknown0[8];
  short width, height;  // of its picture, pixels
  short left, top;
  BYTE unknown1[10];
  short scaleX, scaleY, scaleZ;  // of the world, 0x4000 = 1: what is seen is within x = +-z, y = +-z then
  short halfWidth, halfHeight;   // pixels from the middle of the picture to where x = z, y = z
  BYTE unknown2[0xC1];
  // The view's half width and half height at the distance viewZ: 10000, 7500 and
  // 17320 (60 degrees across). The sky and the ground (FUN_0042d9a0) reckon with
  // these where the corners of the picture are, not with scaleX.
  short viewX, viewY, viewZ;
};
#pragma pack(pop)
static_assert(offsetof(Camera, scaleX) == 0x1A && offsetof(Camera, halfWidth) == 0x20 &&
              offsetof(Camera, viewX) == 0xE5);

using SceneFn = void(__fastcall*)(Camera*);
SceneFn g_scene = nullptr;
int g_wide = 0;  // the scene is being drawn wider by this on each side
// [Display] SubPixel: the scene being drawn is projected this many times finer
// than the game's pixels (a larger picture for the same view, see My_Scene).
// What it draws is recorded that precisely; the game's own functions (its
// rasterizer for the key colour, the layer under, GetPixel) get its pixels.
int g_sub = 1;
bool g_subOn = true;  // Ctrl+F12

// A coordinate of the scene in the game's pixels (rounded).
int Coarse(int v) {
  if (g_sub == 1) return v;
  return v >= 0 ? (v + g_sub / 2) / g_sub : -((-v + g_sub / 2) / g_sub);
}

// The cockpit is several pictures side by side, the view centre is where the
// pilot looks. With a wider frame to draw into the game shows more of them.
using CockpitFn = void(__fastcall*)(void*);
bool g_inCockpit = false;            // the game is in its cockpit function
int g_shift = 0;                     // it draws into g_wideFrame, and all that much further right
std::vector<uint8_t> g_wideFrame;    // 640 + 2 * extra pixels per row
std::vector<uint8_t> g_wideScratch;  // as large
short g_clipBefore[4];
inline short& CockpitX() { return *reinterpret_cast<short*>(0x463190); }       // the view centre for it
inline BYTE& CockpitState() { return *reinterpret_cast<BYTE*>(0x4631B4); }     // & 0x30: look for what is in sight

void BeginCockpit(int extra) {
  static int before = 0;
  if (extra != before) CockpitState() |= 0x10;
  before = extra;
  BYTE* const screen = driver::ScreenBits();
  if (extra == 0 || !screen || driver::Target() != screen || driver::Stride() != window::kGameWidth) return;
  const int width = window::kGameWidth + 2 * extra;
  g_wideFrame.resize(size_t(width) * window::kGameHeight);
  g_wideScratch.resize(g_wideFrame.size());
  for (int y = 0; y < window::kGameHeight; ++y) {
    uint8_t* row = &g_wideFrame[size_t(y) * width];
    std::memset(row, kKey, size_t(width));
    std::memcpy(row + extra, screen + size_t(y) * window::kGameWidth, window::kGameWidth);
  }
  driver::Target() = g_wideFrame.data();
  driver::Stride() = WORD(width);
  short* clip = driver::Clip();
  std::copy_n(clip, 4, g_clipBefore);
  if (clip[0] <= 0 && clip[2] >= window::kGameWidth - 1) {
    clip[0] = 0;
    clip[2] = short(width - 1);
  }
  CockpitX() = short(CockpitX() + extra);
  g_shift = extra;
  g_cockpit = 1;
  g_frame.cockpit = true;
}

void EndCockpit() {
  if (!g_shift) return;
  BYTE* const screen = driver::ScreenBits();
  const int width = window::kGameWidth + 2 * g_shift;
  for (int y = 0; y < window::kGameHeight; ++y)
    std::memcpy(screen + size_t(y) * window::kGameWidth, &g_wideFrame[size_t(y) * width + g_shift], window::kGameWidth);
  driver::Target() = screen;
  driver::Stride() = WORD(window::kGameWidth);
  std::copy_n(g_clipBefore, 4, driver::Clip());
  CockpitX() = short(CockpitX() - g_shift);
  g_shift = 0;
}

void __fastcall My_Cockpit(void* view) {
  g_inCockpit = true;
  reinterpret_cast<CockpitFn>(kCockpit)(view);
  g_inCockpit = false;
  EndCockpit();
}

// The game sees as far to the left and right as its 640 pixels reach. A smaller
// scale and more pixels, and everything stays where it was, but the game goes on
// beyond them. Its own drawing still ends at the clipping rectangle.
// SubPixel: a picture this many times larger, the same view. The game then
// projects the scene onto its finer pixels by itself (all of its culling, level
// of detail and clipping come out the same, verified polygon by polygon), and
// the functions it draws with divide them again (Coarse, Record).
void __fastcall My_Scene(Camera* camera) {
  const bool whole = camera->width == window::kGameWidth && camera->left == 0;
  const bool high = g_kind == Kind::New && g_started && whole;
  const int extra = high ? window::WideExtra() : 0;
  const int sub = high && g_subOn ? shim::config.subPixel : 1;
  const bool cockpit = g_inCockpit && reinterpret_cast<DWORD>(camera) == kMainCamera;
  struct Fine {  // [Display] FinePositions, while the scene is drawn
    explicit Fine(bool on) { fine_space::SetActive(on); }
    ~Fine() { fine_space::SetActive(false); }
  } fine(high && g_subOn);
  if (extra == 0 && sub == 1) {
    g_scene(camera);
    if (cockpit) BeginCockpit(0);
    return;
  }
  const Camera saved = *camera;
  constexpr int kHalf = window::kGameWidth / 2;
  camera->scaleX = short(saved.scaleX * kHalf / (kHalf + extra));
  camera->viewX = short(saved.viewX * (kHalf + extra) / kHalf);  // else the horizon is wrong in a bank
  camera->halfWidth = short(saved.halfWidth * (kHalf + extra) / kHalf * sub);
  camera->halfHeight = short(saved.halfHeight * sub);
  camera->width = short((saved.width + 2 * extra) * sub);  // the sky and the ground
  camera->height = short(saved.height * sub);
  g_wide = g_frame.extra = extra;
  g_sub = sub;
  g_scene(camera);
  g_sub = 1;
  g_wide = 0;
  camera->scaleX = saved.scaleX;
  camera->viewX = saved.viewX;
  camera->halfWidth = saved.halfWidth;
  camera->halfHeight = saved.halfHeight;
  camera->width = saved.width;
  camera->height = saved.height;
  if (cockpit) BeginCockpit(extra);
}

void HookScene() {
  constexpr BYTE kExpected[] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};
  auto* code = reinterpret_cast<BYTE*>(kScene);
  if (std::memcmp(code, kExpected, sizeof(kExpected)) != 0) {
    LOG("renderer: unexpected code at %#lx, no widescreen", kScene);
    return;
  }
  auto* tramp = static_cast<BYTE*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (!tramp) return;
  auto jump = [](BYTE* at, DWORD to) {
    at[0] = 0xE9;
    *reinterpret_cast<DWORD*>(at + 1) = to - (reinterpret_cast<DWORD>(at) + 5);
  };
  std::memcpy(tramp, code, sizeof(kExpected));
  jump(tramp + sizeof(kExpected), kScene + sizeof(kExpected));
  g_scene = reinterpret_cast<SceneFn>(tramp);
  DWORD old;
  if (!VirtualProtect(code, sizeof(kExpected), PAGE_EXECUTE_READWRITE, &old)) {
    LOG("renderer: %#lx cannot be written, no widescreen", kScene);
    return;
  }
  jump(code, reinterpret_cast<DWORD>(&My_Scene));
  VirtualProtect(code, sizeof(kExpected), old, &old);
  FlushInstructionCache(GetCurrentProcess(), code, sizeof(kExpected));
  auto* pointer = reinterpret_cast<DWORD*>(kCockpitPtr);
  if (*pointer != kCockpit) {
    LOG("renderer: unexpected cockpit function %#lx, it is not for wide screens", *pointer);
    return;
  }
  if (!VirtualProtect(pointer, sizeof(*pointer), PAGE_READWRITE, &old)) {
    LOG("renderer: %#lx cannot be written, the cockpit is not for wide screens", kCockpitPtr);
    return;
  }
  *pointer = reinterpret_cast<DWORD>(&My_Cockpit);
  VirtualProtect(pointer, sizeof(*pointer), old, &old);
}

// ---- switching ----

struct Step {
  Kind kind;
  Style style;
  const char* key;  // in flanker.ini, nullptr: it is not remembered
};

// The high-res pictures are shown through OpenGL in the shim's window: not in
// the original full screen ([Display] Windowed=0), nor once that did not work.
bool HighRes() { return window::Active() && !g_noHighRes; }

// What F12 goes through.
std::vector<Step> Steps() {
  std::vector<Step> steps{{Kind::Software, Style::Flat, "original-flat"}};
  if (HighRes()) steps.push_back({Kind::New, Style::Flat, "high-res-flat"});
  if (driver::HasOpenGl()) {
    steps.push_back({Kind::OpenGL, Style::Flat, "original-smooth"});
    if (HighRes()) steps.push_back({Kind::New, Style::Smooth, "high-res-smooth"});
  }
  if (HighRes() && shim::config.allStyles)
    for (Style style : {Style::Grey, Style::Wireframe, Style::Edges}) steps.push_back({Kind::New, style, nullptr});
  return steps;
}

// The mission begins: as [Display] Renderer says (high-res smooth, or what F12
// chose last), else as it was started.
void Start() {
  g_started = true;
  g_kind = driver::Mode() == 8 ? Kind::OpenGL : Kind::Software;
  std::string last = shim::config.renderer;
  if (last == "high-res-smooth" && !driver::HasOpenGl()) last = "high-res-flat";
  // The simulator has both drivers, but runs with the OpenGL one.
  Kind kind = driver::HasOpenGl() && driver::Chosen() == 1 ? Kind::Software : g_kind;
  Style style = Style::Flat;
  for (const Step& step : Steps()) {
    if (!step.key || last != step.key) continue;
    kind = step.kind;
    style = step.style;
  }
  if (!HighRes() && last.rfind("high-res", 0) == 0)
    LOG("renderer: %s needs the window ([Display] Windowed=1), the mission stays as it was started", last.c_str());
  if (kind != g_kind) Select(kind, style);
}

// ---- driver overrides (cdecl, same signatures as the game's functions) ----

int __cdecl My_Present() {
  const int r = reinterpret_cast<PresentFn>(driver::Original(driver::kPresent))();
  g_cockpit = 0;
  if (!g_started && driver::MissionRuns()) {
    Start();
    LOG("renderer: %s", Name());
  }
  // The software output flag is cleared by the OpenGL driver's present; set it
  // again for the next frame.
  if (g_kind == Kind::New && g_style == Style::Smooth) driver::Flags() |= 0x8;
  return r;
}

void __cdecl My_SmoothPoly(int n, short* xy, BYTE* colours) {
  g_smoothColours = colours;
  reinterpret_cast<SmoothFn>(driver::Original(driver::kSmoothPoly))(n, xy, colours);
  g_smoothColours = nullptr;
}

// Is this drawn by the new renderer? Not what the game draws into pictures
// other than the frame.
bool OnScreen() {
  return g_kind == Kind::New && driver::Target() == (g_shift ? g_wideFrame.data() : driver::ScreenBits());
}

// Something that leaves pixels between its own as they are (a polygon with
// holes, a line) into the 8-bit frame: only onto what the game draws there
// itself. On the key colour its sharp version does it, and on the cockpit too.
// top, bottom: the rows it can reach, relative to the view centre.
template <typename Draw>
void DrawOntoFrame(int top, int bottom, Draw draw) {
  if (g_cockpit) return;
  top += driver::ViewY();
  bottom += driver::ViewY();
  top = std::max(top, 0);
  bottom = std::min(bottom, window::kGameHeight - 1);
  if (top > bottom) return;
  const size_t first = size_t(top) * window::kGameWidth, last = size_t(bottom + 1) * window::kGameWidth;
  BYTE* const screen = driver::Target();
  std::memcpy(&g_aside[first], screen + first, last - first);
  driver::Target() = g_aside.data();
  draw();
  driver::Target() = screen;
  for (size_t i = first; i < last; ++i)
    if (screen[i] != kKey) screen[i] = g_aside[i];
}

// What the game would have drawn: for My_GetPixel, RemoveKey and where the sharp
// polygon does not cover all of the pixels the game's one does.
template <typename Draw>
void DrawUnder(Draw draw) {
  BYTE* const screen = driver::Target();
  driver::Target() = g_shift ? g_wideScratch.data() : g_under.data();
  draw();
  driver::Target() = screen;
}

// The clipping rectangle, as wide as the scene.
void ClipInto(short* clip) {
  std::copy_n(driver::Clip(), 4, clip);
  clip[0] = short(clip[0] - g_shift);
  clip[2] = short(clip[2] - g_shift);
  if (g_wide && clip[0] <= 0 && clip[2] >= window::kGameWidth - 1) {
    clip[0] = short(-g_wide);
    clip[2] = short(window::kGameWidth - 1 + g_wide);
  }
}

// Adds p, its colours and points to the frame being recorded. xy: in the
// scene's finer pixels while it is drawn (g_sub).
void Record(Poly& p, int n, const short* xy) {
  p.first = uint32_t(g_frame.points.size() / 2);
  p.count = uint32_t(n);
  p.colour = driver::Colour();
  p.colour2 = driver::Colour2();
  p.over = g_cockpit != 0;
  if (!p.model) p.depth = g_depth;
  ClipInto(p.clip);
  // The scene ends above the status line (0x44B744); with the OpenGL driver it
  // is seen through it.
  if (g_style == Style::Smooth && p.clip[3] == 461) p.clip[3] = 479;
  // It also ends where the cockpit begins, but not left and right of that.
  if (g_wide && g_inCockpit) p.clip[3] = window::kGameHeight - 1;
  const float cx = float(driver::ViewX() - g_shift), cy = driver::ViewY(), unit = 1.0f / float(g_sub);
  for (int i = 0; i < n; ++i) {
    g_frame.points.push_back(xy[i * 2] * unit + cx);
    g_frame.points.push_back(xy[i * 2 + 1] * unit + cy);
  }
  g_frame.polys.push_back(p);
}

// Replaces the software line function: all lines end there.
void __cdecl My_Line(int x1, int y1, int x2, int y2) {
  if (g_hideModel) return;
  short xy[4] = {short(x1), short(y1), short(x2), short(y2)};  // finer in the scene (g_sub)
  x1 = Coarse(x1);
  y1 = Coarse(y1);
  x2 = Coarse(x2);
  y2 = Coarse(y2);
  if (!OnScreen()) {
    SoftLine(x1, y1, x2, y2);
    return;
  }
  // All across the screen, above the status line: above all of the wide one.
  const int extra = g_frame.extra;
  const bool across = extra && !g_cockpit && y1 == y2 && std::min(x1, x2) + driver::ViewX() <= 0 &&
                      std::max(x1, x2) + driver::ViewX() >= window::kGameWidth - 1;
  if (across) {
    xy[0] = short(x1 < x2 ? xy[0] - extra * g_sub : xy[0] + extra * g_sub);
    xy[2] = short(x1 < x2 ? xy[2] + extra * g_sub : xy[2] - extra * g_sub);
    g_wide = extra;
  }
  Poly p{};
  Record(p, 2, xy);
  if (across) g_wide = 0;
  auto draw = [&] { SoftLine(x1, y1, x2, y2); };
  DrawOntoFrame(std::min(y1, y2), std::max(y1, y2), draw);
  DrawUnder(draw);
}

// A shape about w x h pixels large, top left one x, y relative to the view centre.
void RecordShape(const std::vector<float>& triangles, int w, int h, float x, float y) {
  x += driver::ViewX() - g_shift;
  y += driver::ViewY();
  short clip[4];
  ClipInto(clip);
  if (triangles.empty() || x > clip[2] || y > clip[3] || x + w <= clip[0] || y + h <= clip[1]) return;
  Poly p{};
  p.triangles = true;
  Record(p, 0, nullptr);
  g_frame.polys.back().count = uint32_t(triangles.size() / 2);
  for (size_t i = 0; i < triangles.size(); i += 2) {
    g_frame.points.push_back(triangles[i] + x);
    g_frame.points.push_back(triangles[i + 1] + y);
  }
}

void RecordBitmap(const BYTE* bits, int stride, int w, int h, float x, float y) {
  if (w > 0 && h > 0 && w <= stride * 8) RecordShape(glyph::Triangles(bits, stride, w, h), w, h, x, y);
}

// symbol: words width, height (0x8000: the bits of the bytes are in the right
// order), x and y of the pixel that belongs to x, y, bytes per row; then the
// rows.
void DrawSymbol(const WORD* symbol, int x, int y) {
  if (g_hideModel) return;
  const float fineX = short(x) / float(g_sub), fineY = short(y) / float(g_sub);
  x = Coarse(short(x));
  y = Coarse(short(y));
  if (!OnScreen() || (driver::BitmapMode() & 0xC)) {
    SoftSymbol(symbol, x, y);
    return;
  }
  const int w = symbol[0], h = symbol[1] & 0x7FFF;
  const int top = short(y) - short(symbol[3]);
  auto draw = [&] { SoftSymbol(symbol, x, y); };
  DrawUnder(draw);  // also puts the bits into the right order
  DrawOntoFrame(top, top + h - 1, draw);
  RecordBitmap(reinterpret_cast<const BYTE*>(symbol + 5), symbol[4], w, h, fineX - short(symbol[2]),
               fineY - short(symbol[3]));
}

// Replaces the software function for one-colour bitmaps.
void __cdecl My_Symbol(WORD* symbol, int x, int y) {
  // The OpenGL driver keeps the number of a display list in the upper byte of
  // "bytes per row".
  const WORD perRow = symbol[4];
  symbol[4] &= 0xFF;
  DrawSymbol(symbol, x, y);
  symbol[4] = perRow;
}

// Replaces the software function for text.
void __cdecl My_Text(int x, int y, const BYTE* text, int n) {
  x = Coarse(short(x));
  y = Coarse(short(y));
  const BYTE* font = driver::Font();
  if (!OnScreen() || !font || (driver::BitmapMode() & 0xC)) {
    SoftText(x, y, text, n);
    return;
  }
  const int w = reinterpret_cast<const WORD*>(font)[1], h = reinterpret_cast<const WORD*>(font)[2];
  const int stride = (w + 7) / 8;
  auto draw = [&] { SoftText(x, y, text, n); };
  DrawOntoFrame(short(y), short(y) + h - 1, draw);
  const unsigned codePage = font == driver::WesternFont() ? 1252 : 866;
  for (int i = 0; i < n; ++i) {
    const float left = float(short(x) + i * w), top = short(y);
    const std::vector<float>* letter = w == 8 ? glyph::Letter(font, text[i], codePage) : nullptr;
    if (letter) RecordShape(*letter, w, h, left, top);
    else RecordBitmap(font + 6 + text[i] * stride * h, stride, w, h, left, top);
  }
  DrawUnder(draw);
}

// Replaces the software rasterizer itself, not the driver table entry: the 3D
// models and the smooth polygons call it directly (0x44FA92, 0x43AD10).
void __cdecl My_Polygon(int n, short* xy) {
  // In the scene its points are finer (g_sub): the game gets them in its pixels.
  const short* const fine = xy;
  static std::vector<short> coarse;  // nothing below calls back in here
  if (g_sub > 1 && n > 0) {
    coarse.resize(size_t(n) * 2);
    for (int i = 0; i < n * 2; ++i) coarse[size_t(i)] = short(Coarse(xy[i]));
    xy = coarse.data();
  }
  const BYTE gameFill = driver::FillMode();
  BYTE fill = gameFill & 7;
  // For the OpenGL driver the game uses 6, which the software rasterizer does not
  // know (it fills solid), for two things: what smoothPoly draws, and shadows,
  // for which it otherwise uses 2 (0x44E65C).
  const bool shadow = fill == 6 && !g_smoothColours;
  if (g_hideModel && !shadow && fill != 2) return;
  if (fill == 6 && g_kind == Kind::New) fill = g_smoothColours ? 0 : 2;
  driver::FillMode() = fill;
  // Only the OpenGL driver looks at it, and clears it.
  const bool puff = driver::Flags() & 0x10;
  if (g_kind == Kind::New) driver::Flags() = WORD(driver::Flags() & ~0x10);
  // What the OpenGL driver blends instead of drawing it with a pattern (0x43DF07).
  const bool blended = g_style == Style::Smooth && !shadow && (puff || fill != 0);

  // Not the rectangles of the instruments, but the status line at the bottom,
  // all across the screen. 3 depends on the pixels that are there already.
  bool rectangle = reinterpret_cast<DWORD>(_ReturnAddress()) == kRectangle;
  const bool statusLine =
      rectangle && !g_shift && xy[0] + driver::ViewX() <= 0 && xy[2] + driver::ViewX() >= window::kGameWidth - 1;
  if (statusLine) rectangle = false;
  // Instruments: what they cover is in the 8-bit frame, or recorded before them.
  if (g_cockpit && OnScreen()) {
    SoftPolygon(n, xy);
    if (n >= 3 && n <= 128 && fill == 0) {
      Poly p{};
      Record(p, n, xy);
    }
    driver::FillMode() = gameFill;
    return;
  }
  if (!OnScreen() || rectangle || n < 3 || n > 128 || (fill == 3 && !blended)) {
    SoftPolygon(n, xy);
    driver::FillMode() = gameFill;
    return;
  }
  short wider[8];
  const int extra = g_frame.extra;
  if (statusLine && extra && n == 4) {  // below all of the wide scene
    for (int i = 0; i < 8; ++i) wider[i] = short(i % 2 ? xy[i] : xy[i] + driver::ViewX() <= 0 ? xy[i] - extra : xy[i] + extra);
    xy = wider;
    g_wide = extra;
  }
  Poly p{};
  p.twoColours = !blended && (fill == 1 || fill == 4);
  p.holes = !blended && (fill == 2 || fill == 5);
  if (blended) {
    p.puff = puff;
    p.alpha = BYTE(std::clamp(0x11 * std::popcount(*reinterpret_cast<const WORD*>(driver::Pattern())), 1, 255));
  }
  p.glass = statusLine && g_style == Style::Smooth;
  short glass[8];
  if (p.glass && n == 4) {  // it also covers the black line above it
    std::copy_n(xy, 8, glass);
    const int top = std::min({glass[1], glass[3], glass[5], glass[7]});
    for (int i = 1; i < 8; i += 2)
      if (glass[i] == top) --glass[i];
    xy = glass;
  }
  if (p.twoColours || p.holes) {
    const BYTE* pattern = driver::Pattern();
    const bool small = fill == 1 || fill == 2;
    for (int i = 0; i < 8; ++i) p.pattern[i] = small ? BYTE((pattern[i & 3] & 0x0F) * 0x11) : pattern[i];
  }
  if (g_smoothColours && fill == 0) {
    p.smooth = true;
    p.colours = uint32_t(g_frame.colours.size());
    for (int i = 0; i < n; ++i) g_frame.colours.push_back(BYTE(g_smoothColours[i] + driver::ColourBase()));
  }
  Record(p, n, g_sub > 1 ? fine : xy);
  if (statusLine) g_wide = 0;
  if (p.holes || blended) {
    int top = xy[1], bottom = xy[1];
    for (int i = 1; i < n; ++i) {
      top = std::min<int>(top, xy[i * 2 + 1]);
      bottom = std::max<int>(bottom, xy[i * 2 + 1]);
    }
    DrawOntoFrame(top, bottom, [&] { SoftPolygon(n, xy); });
  } else {
    // The game's rasterizer marks the polygon's pixels with the key colour, so
    // later 2D drawing still covers it and the polygon still covers earlier one.
    const BYTE colour = driver::Colour();
    driver::Colour() = kKey;
    driver::FillMode() = 0;
    SoftPolygon(n, xy);
    driver::FillMode() = fill;
    driver::Colour() = colour;
  }
  DrawUnder([&] { SoftPolygon(n, xy); });
  driver::FillMode() = gameFill;
}

// Distant objects are dots, black or light by the ground they lie on
// (0x40ADF0). x, y relative to the view centre.
int __cdecl My_GetPixel(int x, int y) {
  x = Coarse(short(x)) + driver::ViewX();
  y = Coarse(short(y)) + driver::ViewY();
  const short* clip = driver::Clip();
  if (x < clip[0] || x > clip[2] || y < clip[1] || y > clip[3]) return 0;
  const size_t i = size_t(y) * driver::Stride() + size_t(x);
  const BYTE c = driver::Target()[i];
  return c == kKey && driver::Target() == driver::ScreenBits() ? g_under[i] : c;
}

// Replaces the software function for one pixel (the driver's "span" slot), the
// dots of distant objects (0x40AEA8). colour: the frame's own index, 0 or 7.
// In the finer scene a pixel of the game at its exact place, like a line
// without length; elsewhere the game's pixel as before.
void __cdecl My_Point(int x, int y, int colour) {
  const short xy[4] = {short(x), short(y), short(x), short(y)};
  x = Coarse(short(x));
  y = Coarse(short(y));
  auto draw = [&] { SoftPoint(x, y, colour); };
  if (g_sub == 1 || !OnScreen()) return draw();
  DrawUnder(draw);
  Poly p{};
  Record(p, 2, xy);
  g_frame.polys.back().colour = BYTE(colour);
}

void Apply() {
  driver::SetOverride(driver::kPresent, reinterpret_cast<void*>(&My_Present));
  driver::SetOverride(driver::kSmoothPoly, reinterpret_cast<void*>(&My_SmoothPoly));
  void*& soft = driver::SoftPolygon();
  if (reinterpret_cast<DWORD>(soft) != kSoftPolygon) {
    LOG("renderer: unexpected polygon function %p, the new renderer has no polygons", soft);
    return;
  }
  g_softPolygon = soft;
  soft = reinterpret_cast<void*>(&My_Polygon);
  auto replace = [](const char* what, void*& pointer, DWORD expected, void*& original, void* mine) {
    if (reinterpret_cast<DWORD>(pointer) == expected) {
      original = pointer;
      pointer = mine;
    } else {
      LOG("renderer: unexpected %s function %p, it stays 640x480", what, pointer);
    }
  };
  replace("line", driver::SoftLine(), kSoftLine, g_softLine, reinterpret_cast<void*>(&My_Line));
  replace("symbol", driver::SoftSymbol(), kSoftSymbol, g_softSymbol, reinterpret_cast<void*>(&My_Symbol));
  replace("text", driver::SoftText(), kSoftText, g_softText, reinterpret_cast<void*>(&My_Text));
  replace("picture", driver::SoftImage(), kSoftImage, g_softImage, reinterpret_cast<void*>(&My_Image));
  replace("point", *reinterpret_cast<void**>(0x47E310), kSoftPoint, g_softPoint, reinterpret_cast<void*>(&My_Point));
  void*& getPixel = driver::GetPixelPtr();
  if (reinterpret_cast<DWORD>(getPixel) == kGetPixel) getPixel = reinterpret_cast<void*>(&My_GetPixel);
  HookScene();
}

}  // namespace

void Init() {
  if (shim::program != shim::Program::Simulator) return;
  Apply();
}

const char* Name() {
  switch (g_kind) {
    case Kind::OpenGL: return "original: smooth";
    case Kind::Software: return "original: flat";
    case Kind::New:
      switch (g_style) {
        case Style::Flat: return "high-res: flat";
        case Style::Smooth: return "high-res: smooth";
        case Style::Grey: return "high-res: grey";
        case Style::Wireframe: return "high-res: wireframe";
        case Style::Edges: return "high-res: flat + edges";
        default: break;
      }
  }
  return "?";
}

bool Cycle(bool back) {
  if (!g_started) return false;
  const std::vector<Step> steps = Steps();
  size_t now = 0;
  for (size_t i = 0; i < steps.size(); ++i)
    if (steps[i].kind == g_kind && (g_kind != Kind::New || steps[i].style == g_style)) now = i;
  const Step& next = steps[(now + (back ? steps.size() - 1 : 1)) % steps.size()];
  Select(next.kind, next.style);
  if (next.key) config::SaveRenderer(shim::gameDir + "flanker.ini", next.key);
  LOG("renderer: %s", Name());
  return true;
}

int ToggleFiner() {
  if ((shim::config.subPixel <= 1 && !fine_space::Available()) || g_kind != Kind::New) return 0;
  g_subOn = !g_subOn;
  LOG("renderer: the scene %d times finer, fine positions %s", g_subOn ? shim::config.subPixel : 1,
      g_subOn && fine_space::Available() ? "on" : "off");
  return g_subOn ? 1 : -1;
}

int SubPixel() { return g_sub; }

Kind Current() { return g_kind; }
Style CurrentStyle() { return g_style; }
bool WantsGlPresentation() { return g_glPresent; }
const Frame& CurrentFrame() { return g_frame.polys.empty() ? g_shown : g_frame; }

void FrameShown() {
  // Nothing recorded: a repaint, or a view without polygons. Keeping the old
  // ones is right for both, the second has no key colour to show them through.
  if (g_frame.polys.empty()) return;
  std::swap(g_frame, g_shown);
  Clear(g_frame);
}

void ClearFrame() {
  Clear(g_frame);
  Clear(g_shown);
}

const void* SoftwareFrame(const void* bits, const BITMAPINFO* bi, bool noOpenGl) {
  if (g_kind != Kind::New) return bits;
  // Its polygons are only key colour in the frame: show what the game would have
  // drawn there instead (close, if not exact over the cockpit; for one frame, or
  // while the OpenGL output is away).
  const BITMAPINFOHEADER& h = bi->bmiHeader;
  if (bits && h.biBitCount == 8 && h.biCompression == BI_RGB && h.biWidth == window::kGameWidth &&
      (h.biHeight == window::kGameHeight || h.biHeight == -window::kGameHeight)) {
    static std::vector<uint8_t> frame(kPixels);
    const auto* src = static_cast<const uint8_t*>(bits);
    for (size_t i = 0; i < kPixels; ++i) frame[i] = src[i] == kKey ? g_under[i] : src[i];
    bits = frame.data();
  }
  if (noOpenGl) {
    g_noHighRes = true;
    Select(g_style == Style::Smooth && driver::HasOpenGl() ? Kind::OpenGL : Kind::Software, Style::Flat);
    LOG("renderer: no OpenGL output for the high-res pictures, back to %s", Name());
    window::ShowNote("high-res needs OpenGL, back to the original (see shim_FSIM.log)");
  }
  return bits;
}

uint8_t KeyColour() { return kKey; }
void HideModel(bool hide) { g_hideModel = hide; }

void SetModelMesh(int mesh) {
  if (!g_frame.models.empty()) g_frame.models.back().mesh = mesh;
}

float SetDepth(float z) {
  const float before = g_depth;
  g_depth = z;
  return before;
}

bool RecordModel(const ModelDraw& m) {
  if (!OnScreen()) return false;
  Poly p{};
  p.model = uint32_t(g_frame.models.size() + 1);
  g_frame.models.push_back(m);
  g_frame.models.back().centreX = float(driver::ViewX() - g_shift);
  g_frame.models.back().centreY = driver::ViewY();
  Record(p, 0, nullptr);
  return true;
}

const uint8_t* WideCockpit() { return g_wideFrame.data(); }
const uint8_t* Under() { return g_under.data(); }

}  // namespace renderer
