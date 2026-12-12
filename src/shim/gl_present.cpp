#include "gl_present.h"

#include <GL/gl.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <vector>

#include "capture.h"
#include "log.h"
#include "models.h"
#include "renderer.h"
#include "shim.h"
#include "smooth_pixels.h"
#include "window.h"

namespace glpresent {
namespace {

// From glext.h (OpenGL 3.0 / ARB_framebuffer_object).
constexpr GLenum kFramebuffer = 0x8D40;
constexpr GLenum kReadFramebuffer = 0x8CA8;
constexpr GLenum kDrawFramebuffer = 0x8CA9;
constexpr GLenum kRenderbuffer = 0x8D41;
constexpr GLenum kColorAttachment0 = 0x8CE0;
constexpr GLenum kFramebufferComplete = 0x8CD5;
constexpr GLenum kMaxSamples = 0x8D57;
constexpr GLenum kRgba8 = 0x8058;
constexpr GLenum kClampToEdge = 0x812F;
constexpr GLenum kBgra = 0x80E1;
constexpr GLenum kFragmentShader = 0x8B30;
constexpr GLenum kLinkStatus = 0x8B82;
constexpr GLenum kDepthComponent24 = 0x81A6;
constexpr GLenum kDepthAttachment = 0x8D00;
constexpr GLenum kGenerateMipmap = 0x8191;

constexpr int kW = window::kGameWidth, kH = window::kGameHeight;

// ------------------------------------------------------------ functions ---
// opengl32.dll entry points, looked up at run time: the shim does not link
// opengl32, and these are the real functions (the hooks only patch the game).
struct Gl {
  PROC(WINAPI* getProcAddress)(LPCSTR);
  const GLubyte*(APIENTRY* getString)(GLenum);
  void(APIENTRY* clear)(GLbitfield);
  void(APIENTRY* clearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
  void(APIENTRY* getFloatv)(GLenum, GLfloat*);
  void(APIENTRY* getIntegerv)(GLenum, GLint*);
  GLboolean(APIENTRY* isEnabled)(GLenum);
  void(APIENTRY* enable)(GLenum);
  void(APIENTRY* disable)(GLenum);
  void(APIENTRY* viewport)(GLint, GLint, GLsizei, GLsizei);
  void(APIENTRY* scissor)(GLint, GLint, GLsizei, GLsizei);
  void(APIENTRY* lineWidth)(GLfloat);
  void(APIENTRY* pointSize)(GLfloat);
  void(APIENTRY* pushAttrib)(GLbitfield);
  void(APIENTRY* popAttrib)();
  void(APIENTRY* matrixMode)(GLenum);
  void(APIENTRY* pushMatrix)();
  void(APIENTRY* popMatrix)();
  void(APIENTRY* loadIdentity)();
  void(APIENTRY* ortho)(GLdouble, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble);
  void(APIENTRY* genTextures)(GLsizei, GLuint*);
  void(APIENTRY* deleteTextures)(GLsizei, const GLuint*);
  void(APIENTRY* bindTexture)(GLenum, GLuint);
  void(APIENTRY* texImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const GLvoid*);
  void(APIENTRY* texSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const GLvoid*);
  void(APIENTRY* texParameteri)(GLenum, GLenum, GLint);
  void(APIENTRY* texEnvi)(GLenum, GLenum, GLint);
  void(APIENTRY* blendFunc)(GLenum, GLenum);
  void(APIENTRY* polygonMode)(GLenum, GLenum);
  void(APIENTRY* shadeModel)(GLenum);
  void(APIENTRY* polygonStipple)(const GLubyte*);
  void(APIENTRY* pixelStorei)(GLenum, GLint);
  void(APIENTRY* readPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, GLvoid*);
  void(APIENTRY* color4f)(GLfloat, GLfloat, GLfloat, GLfloat);
  void(APIENTRY* begin)(GLenum);
  void(APIENTRY* end)();
  void(APIENTRY* texCoord2f)(GLfloat, GLfloat);
  void(APIENTRY* vertex2f)(GLfloat, GLfloat);
  void(APIENTRY* loadMatrixf)(const GLfloat*);
  void(APIENTRY* depthFunc)(GLenum);
  void(APIENTRY* depthMask)(GLboolean);
  void(APIENTRY* depthRange)(GLdouble, GLdouble);
  void(APIENTRY* alphaFunc)(GLenum, GLclampf);
  void(APIENTRY* lightfv)(GLenum, GLenum, const GLfloat*);
  void(APIENTRY* lightModelfv)(GLenum, const GLfloat*);
  void(APIENTRY* enableClientState)(GLenum);
  void(APIENTRY* disableClientState)(GLenum);
  void(APIENTRY* vertexPointer)(GLint, GLenum, GLsizei, const GLvoid*);
  void(APIENTRY* normalPointer)(GLenum, GLsizei, const GLvoid*);
  void(APIENTRY* texCoordPointer)(GLint, GLenum, GLsizei, const GLvoid*);
  void(APIENTRY* drawArrays)(GLenum, GLint, GLsizei);
  // context-dependent (GL 3.0 / EXT)
  void(APIENTRY* genFramebuffers)(GLsizei, GLuint*);
  void(APIENTRY* deleteFramebuffers)(GLsizei, const GLuint*);
  void(APIENTRY* bindFramebuffer)(GLenum, GLuint);
  void(APIENTRY* genRenderbuffers)(GLsizei, GLuint*);
  void(APIENTRY* deleteRenderbuffers)(GLsizei, const GLuint*);
  void(APIENTRY* bindRenderbuffer)(GLenum, GLuint);
  void(APIENTRY* renderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
  void(APIENTRY* renderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
  void(APIENTRY* framebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
  void(APIENTRY* framebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
  GLenum(APIENTRY* checkFramebufferStatus)(GLenum);
  void(APIENTRY* blitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
  // shaders (GL 2.0)
  GLuint(APIENTRY* createShader)(GLenum);
  void(APIENTRY* shaderSource)(GLuint, GLsizei, const char* const*, const GLint*);
  void(APIENTRY* compileShader)(GLuint);
  void(APIENTRY* getShaderInfoLog)(GLuint, GLsizei, GLsizei*, char*);
  GLuint(APIENTRY* createProgram)();
  void(APIENTRY* attachShader)(GLuint, GLuint);
  void(APIENTRY* linkProgram)(GLuint);
  void(APIENTRY* getProgramiv)(GLuint, GLenum, GLint*);
  void(APIENTRY* useProgram)(GLuint);
  GLint(APIENTRY* getUniformLocation)(GLuint, const char*);
  void(APIENTRY* uniform2f)(GLint, GLfloat, GLfloat);
};
Gl g{};

template <typename T>
bool Base(T& fn, HMODULE m, const char* name) {
  fn = reinterpret_cast<T>(GetProcAddress(m, name));
  return fn != nullptr;
}

// wglGetProcAddress: some drivers return 1, 2, 3 or -1 instead of NULL for a
// function they do not have (Khronos OpenGL wiki, "Load OpenGL Functions").
template <typename T>
T Proc(const char* name) {
  const auto p = reinterpret_cast<intptr_t>(g.getProcAddress(name));
  return p == 0 || p == 1 || p == 2 || p == 3 || p == -1 ? nullptr : reinterpret_cast<T>(p);
}

template <typename T>
bool Ext(T& fn, const char* name) {
  fn = Proc<T>(name);
  if (!fn) {
    char ext[64];
    wsprintfA(ext, "%sEXT", name);
    fn = Proc<T>(ext);
  }
  return fn != nullptr;
}

bool LoadFunctions() {
  HMODULE m = GetModuleHandleA("opengl32.dll");
  if (!m) return false;
  bool ok = Base(g.getProcAddress, m, "wglGetProcAddress") && Base(g.getString, m, "glGetString") &&
            Base(g.clear, m, "glClear") && Base(g.clearColor, m, "glClearColor") &&
            Base(g.getFloatv, m, "glGetFloatv") && Base(g.getIntegerv, m, "glGetIntegerv") &&
            Base(g.isEnabled, m, "glIsEnabled") && Base(g.enable, m, "glEnable") && Base(g.disable, m, "glDisable") &&
            Base(g.viewport, m, "glViewport") && Base(g.scissor, m, "glScissor") &&
            Base(g.lineWidth, m, "glLineWidth") && Base(g.pointSize, m, "glPointSize") &&
            Base(g.pushAttrib, m, "glPushAttrib") && Base(g.popAttrib, m, "glPopAttrib") &&
            Base(g.matrixMode, m, "glMatrixMode") && Base(g.pushMatrix, m, "glPushMatrix") &&
            Base(g.popMatrix, m, "glPopMatrix") && Base(g.loadIdentity, m, "glLoadIdentity") &&
            Base(g.ortho, m, "glOrtho") && Base(g.genTextures, m, "glGenTextures") &&
            Base(g.deleteTextures, m, "glDeleteTextures") && Base(g.bindTexture, m, "glBindTexture") && Base(g.texImage2D, m, "glTexImage2D") &&
            Base(g.texSubImage2D, m, "glTexSubImage2D") &&
            Base(g.texParameteri, m, "glTexParameteri") && Base(g.texEnvi, m, "glTexEnvi") &&
            Base(g.blendFunc, m, "glBlendFunc") && Base(g.polygonMode, m, "glPolygonMode") &&
            Base(g.polygonStipple, m, "glPolygonStipple") && Base(g.shadeModel, m, "glShadeModel") &&
            Base(g.pixelStorei, m, "glPixelStorei") && Base(g.readPixels, m, "glReadPixels") &&
            Base(g.color4f, m, "glColor4f") && Base(g.begin, m, "glBegin") && Base(g.end, m, "glEnd") &&
            Base(g.texCoord2f, m, "glTexCoord2f") && Base(g.vertex2f, m, "glVertex2f") &&
            Base(g.loadMatrixf, m, "glLoadMatrixf") && Base(g.depthFunc, m, "glDepthFunc") &&
            Base(g.depthMask, m, "glDepthMask") && Base(g.depthRange, m, "glDepthRange") && Base(g.alphaFunc, m, "glAlphaFunc") && Base(g.lightfv, m, "glLightfv") &&
            Base(g.lightModelfv, m, "glLightModelfv") && Base(g.enableClientState, m, "glEnableClientState") &&
            Base(g.disableClientState, m, "glDisableClientState") && Base(g.vertexPointer, m, "glVertexPointer") &&
            Base(g.normalPointer, m, "glNormalPointer") && Base(g.texCoordPointer, m, "glTexCoordPointer") &&
            Base(g.drawArrays, m, "glDrawArrays");
  ok = ok && Ext(g.genFramebuffers, "glGenFramebuffers") && Ext(g.deleteFramebuffers, "glDeleteFramebuffers") &&
       Ext(g.bindFramebuffer, "glBindFramebuffer") && Ext(g.genRenderbuffers, "glGenRenderbuffers") &&
       Ext(g.deleteRenderbuffers, "glDeleteRenderbuffers") && Ext(g.bindRenderbuffer, "glBindRenderbuffer") &&
       Ext(g.renderbufferStorage, "glRenderbufferStorage") &&
       Ext(g.framebufferRenderbuffer, "glFramebufferRenderbuffer") &&
       Ext(g.framebufferTexture2D, "glFramebufferTexture2D") &&
       Ext(g.checkFramebufferStatus, "glCheckFramebufferStatus") && Ext(g.blitFramebuffer, "glBlitFramebuffer");
  Ext(g.renderbufferStorageMultisample, "glRenderbufferStorageMultisample");  // optional (MSAA)
  return ok;
}

// ---------------------------------------------------------------- state ---

struct Box {
  int x, y, w, h;
};

// What the game set (in its 640x480 space).
struct GameState {
  Box viewport{0, 0, kW, kH};
  Box scissor{0, 0, kW, kH};
  float lineWidth = 1, pointSize = 1;
};

enum class Target { Scene, Overlay };

HGLRC g_rc = nullptr;
HWND g_hwnd = nullptr;  // window of the context (from SwapBuffers)
bool g_failed = false;  // no framebuffer objects: present unscaled
bool g_native = false;  // [Display] OpenGL=native
int g_samples = 0;      // MSAA samples actually used

GameState g_game;
Target g_target = Target::Scene;
int g_sceneW = kW, g_sceneH = kH;  // size of the scene buffer
GLuint g_sceneFbo = 0, g_sceneColor = 0;  // single-sampled scene (blit source)
GLuint g_msFbo = 0, g_msColor = 0;        // multisampled scene (drawn into), 0 without MSAA
GLuint g_overlayFbo = 0, g_overlayTex = 0;
GLuint g_dibTex = 0;               // software frames shown through OpenGL
GLuint g_underTex = 0;             // new renderer: the picture under its polygons
// New renderer (renderer.h): its own buffers at the size of the picture.
struct NewTarget {
  GLuint fbo = 0, color = 0, msFbo = 0, msColor = 0;
  GLuint depth = 0, msDepth = 0;  // for 3D models (models.h)
  GLuint smoothFbo = 0, smoothTex = 0;  // the 8-bit frame (the cockpit) with smooth edges
  int smoothW = 0;
  int w = 0, h = 0, samples = 0;
} g_new;
SIZE g_newFailed{};                // the size its buffers could not be made at: not every frame again
std::vector<uint32_t> g_smoothedFrom;  // the g_dibPixels smoothTex was made from
GLuint g_smoothPixels = 0;         // its program for the cockpit (smooth_pixels.h), 0: none
bool g_ownContext = false;         // the shim created the context (software game)
bool g_noContext = false;          // ... or could not
ULONGLONG g_lastGameSwap = 0;      // GetTickCount64 of the game's last SwapBuffers
std::vector<uint32_t> g_dibPixels;  // BGRA, g_dibW x 480
std::vector<uint32_t> g_underPixels;  // likewise
int g_dibW = kW;                    // of them and their textures: 640, more in widescreen

float ScaleX() { return float(g_sceneW) / kW; }
float ScaleY() { return float(g_sceneH) / kH; }
float ScaleLine() { return std::min(ScaleX(), ScaleY()); }

Box Scaled(const Box& b) {
  const float sx = ScaleX(), sy = ScaleY();
  const int x0 = int(std::lround(b.x * sx)), y0 = int(std::lround(b.y * sy));
  const int x1 = int(std::lround((b.x + b.w) * sx)), y1 = int(std::lround((b.y + b.h) * sy));
  return Box{x0, y0, x1 - x0, y1 - y0};
}

GLuint DrawSceneFbo() { return g_msFbo ? g_msFbo : g_sceneFbo; }

// Applies the game's resolution-dependent state for the current target.
void ApplyState() {
  const bool scene = g_target == Target::Scene;
  const Box v = scene ? Scaled(g_game.viewport) : g_game.viewport;
  const Box s = scene ? Scaled(g_game.scissor) : g_game.scissor;
  g.viewport(v.x, v.y, v.w, v.h);
  g.scissor(s.x, s.y, s.w, s.h);
  g.lineWidth(scene ? g_game.lineWidth * ScaleLine() : g_game.lineWidth);
  g.pointSize(scene ? g_game.pointSize * ScaleLine() : g_game.pointSize);
}

void SetTarget(Target t) {
  g_target = t;
  g.bindFramebuffer(kFramebuffer, t == Target::Scene ? DrawSceneFbo() : g_overlayFbo);
  ApplyState();
}

bool Complete(const char* what) {
  const GLenum status = g.checkFramebufferStatus(kFramebuffer);
  if (status == kFramebufferComplete) return true;
  LOG("gl: %s buffer incomplete (%#x)", what, status);
  return false;
}

void DeleteScene() {
  if (g_sceneFbo) g.deleteFramebuffers(1, &g_sceneFbo);
  if (g_sceneColor) g.deleteRenderbuffers(1, &g_sceneColor);
  if (g_msFbo) g.deleteFramebuffers(1, &g_msFbo);
  if (g_msColor) g.deleteRenderbuffers(1, &g_msColor);
  g_sceneFbo = g_sceneColor = g_msFbo = g_msColor = 0;
}

// (Re)creates the scene buffer(s) at w x h.
bool CreateScene(int w, int h) {
  DeleteScene();
  g_sceneW = w;
  g_sceneH = h;
  g.genRenderbuffers(1, &g_sceneColor);
  g.bindRenderbuffer(kRenderbuffer, g_sceneColor);
  g.renderbufferStorage(kRenderbuffer, kRgba8, w, h);
  g.genFramebuffers(1, &g_sceneFbo);
  g.bindFramebuffer(kFramebuffer, g_sceneFbo);
  g.framebufferRenderbuffer(kFramebuffer, kColorAttachment0, kRenderbuffer, g_sceneColor);
  if (!Complete("scene")) return false;
  if (g_samples > 1) {
    g.genRenderbuffers(1, &g_msColor);
    g.bindRenderbuffer(kRenderbuffer, g_msColor);
    g.renderbufferStorageMultisample(kRenderbuffer, g_samples, kRgba8, w, h);
    g.genFramebuffers(1, &g_msFbo);
    g.bindFramebuffer(kFramebuffer, g_msFbo);
    g.framebufferRenderbuffer(kFramebuffer, kColorAttachment0, kRenderbuffer, g_msColor);
    if (!Complete("multisampled scene")) {
      g.deleteFramebuffers(1, &g_msFbo);
      g.deleteRenderbuffers(1, &g_msColor);
      g_msFbo = g_msColor = 0;
      g_samples = 0;
    }
  }
  return true;
}

// A w x 480 RGBA texture, filtered as [Display] Filter says.
GLuint CreateTexture(int w = kW) {
  GLuint tex = 0;
  g.genTextures(1, &tex);
  g.bindTexture(GL_TEXTURE_2D, tex);
  const GLint filter = shim::config.linearFilter ? GL_LINEAR : GL_NEAREST;
  g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kClampToEdge);
  g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kClampToEdge);
  g.texImage2D(GL_TEXTURE_2D, 0, kRgba8, w, kH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  g.bindTexture(GL_TEXTURE_2D, 0);
  return tex;
}

bool CreateOverlay() {
  g_overlayTex = CreateTexture();
  g.genFramebuffers(1, &g_overlayFbo);
  g.bindFramebuffer(kFramebuffer, g_overlayFbo);
  g.framebufferTexture2D(kFramebuffer, kColorAttachment0, GL_TEXTURE_2D, g_overlayTex, 0);
  return Complete("overlay");
}

void ClearOverlay() {
  GLfloat c[4];
  g.getFloatv(GL_COLOR_CLEAR_VALUE, c);
  const GLboolean scissor = g.isEnabled(GL_SCISSOR_TEST);
  g.disable(GL_SCISSOR_TEST);
  g.bindFramebuffer(kFramebuffer, g_overlayFbo);
  g.clearColor(0, 0, 0, 0);
  g.clear(GL_COLOR_BUFFER_BIT);
  g.clearColor(c[0], c[1], c[2], c[3]);
  if (scissor) g.enable(GL_SCISSOR_TEST);
}

RECT ViewOf(HWND hwnd) {
  RECT rc{0, 0, kW, kH};
  if (hwnd) GetClientRect(hwnd, &rc);
  return window::ViewRect(rc.right, rc.bottom);
}

// Start of a frame: buffers at the right size, overlay cleared, scene bound.
void BeginFrame() {
  if (g_native) {
    const RECT v = ViewOf(g_hwnd);
    const int w = std::max<int>(1, v.right - v.left), h = std::max<int>(1, v.bottom - v.top);
    if (w != g_sceneW || h != g_sceneH) {
      if (!CreateScene(w, h)) {
        g_failed = true;
        g.bindFramebuffer(kFramebuffer, 0);
        return;
      }
      LOG("gl: scene %dx%d%s", w, h, g_msFbo ? " with MSAA" : "");
    }
    ClearOverlay();
  }
  SetTarget(Target::Scene);
}

void CreateSmoothPixels() {
  g_smoothPixels = 0;
  if (!shim::config.smoothCockpit) return;
  const bool ok = Ext(g.createShader, "glCreateShader") && Ext(g.shaderSource, "glShaderSource") &&
                  Ext(g.compileShader, "glCompileShader") && Ext(g.getShaderInfoLog, "glGetShaderInfoLog") &&
                  Ext(g.createProgram, "glCreateProgram") && Ext(g.attachShader, "glAttachShader") &&
                  Ext(g.linkProgram, "glLinkProgram") && Ext(g.getProgramiv, "glGetProgramiv") &&
                  Ext(g.useProgram, "glUseProgram") && Ext(g.getUniformLocation, "glGetUniformLocation") &&
                  Ext(g.uniform2f, "glUniform2f");
  if (!ok) {
    LOG("gl: no shaders, the cockpit keeps its pixels");
    return;
  }
  const char* source = smooth_pixels::kFragment;
  const GLuint shader = g.createShader(kFragmentShader);
  g.shaderSource(shader, 1, &source, nullptr);
  g.compileShader(shader);
  const GLuint program = g.createProgram();
  g.attachShader(program, shader);
  g.linkProgram(program);
  GLint linked = 0;
  g.getProgramiv(program, kLinkStatus, &linked);
  if (!linked) {
    char log[512] = "";
    g.getShaderInfoLog(shader, sizeof(log), nullptr, log);
    LOG("gl: the shader for the cockpit does not work, it keeps its pixels: %s", log);
    return;
  }
  g_smoothPixels = program;
}

void Create(HGLRC rc) {
  g_rc = rc;
  g_failed = false;
  g_sceneFbo = g_sceneColor = g_msFbo = g_msColor = g_overlayFbo = g_overlayTex = g_dibTex = g_underTex = 0;
  g_new = NewTarget{};
  g_newFailed = SIZE{};
  g_sceneW = kW;
  g_sceneH = kH;
  if (!LoadFunctions()) {
    g_failed = true;
    LOG("gl: no framebuffer objects, the picture stays 640x480 (not scaled)");
    return;
  }
  auto str = [](GLenum e) {
    const GLubyte* s = g.getString(e);
    return s ? reinterpret_cast<const char*>(s) : "?";
  };
  LOG("gl: %s / %s / OpenGL %s", str(GL_VENDOR), str(GL_RENDERER), str(GL_VERSION));
  if (shim::config.frameRate > 0) {  // every picture as long on the screen as the others
    using SwapInterval = BOOL(WINAPI*)(int);
    const auto swapInterval = Proc<SwapInterval>("wglSwapIntervalEXT");
    LOG("gl: pictures in step with the monitor: %s", swapInterval && swapInterval(1) ? "yes" : "no");
  }

  CreateSmoothPixels();

  g_native = shim::config.glNative;
  g_samples = 0;
  if (g_native && shim::config.antialiasing > 1 && g.renderbufferStorageMultisample) {
    GLint max = 0;
    g.getIntegerv(kMaxSamples, &max);
    g_samples = std::min(shim::config.antialiasing, int(max));
  }
  if (!CreateScene(kW, kH) || (g_native && !CreateOverlay())) {
    g_failed = true;
    g.bindFramebuffer(kFramebuffer, 0);
    LOG("gl: offscreen buffers failed, the picture stays 640x480");
    return;
  }
  if (g_native)
    LOG("gl: native resolution: scene at the window's resolution%s, text/pixels in a 640x480 overlay",
        g_samples > 1 ? " with MSAA" : "");
  else
    LOG("gl: game renders into an offscreen 640x480 buffer, scaled into the window");
  BeginFrame();
}

enum class Blend { None, Alpha, Premultiplied };

// Draws a w x 480 texture into the view rectangle (default framebuffer bound).
// Texture row 0 is the top of the picture if topDown, else the bottom. parts:
// not all of it, only these (its pixels, from the top left); program: a shader.
void DrawTexture(GLuint tex, Blend blend, bool topDown, const RECT& v, int clientH, int w = kW,
                 const std::vector<Box>& parts = {{0, 0, INT_MAX, kH}}, GLuint program = 0) {
  g.pushAttrib(GL_ALL_ATTRIB_BITS);
  g.viewport(v.left, clientH - v.bottom, v.right - v.left, v.bottom - v.top);
  g.disable(GL_SCISSOR_TEST);
  g.disable(GL_ALPHA_TEST);
  g.disable(GL_DEPTH_TEST);
  g.disable(GL_CULL_FACE);
  g.disable(GL_LIGHTING);
  g.disable(GL_FOG);
  g.disable(GL_POLYGON_STIPPLE);
  g.disable(GL_DITHER);
  g.polygonMode(GL_FRONT_AND_BACK, GL_FILL);
  if (blend != Blend::None) {
    g.enable(GL_BLEND);
    g.blendFunc(blend == Blend::Alpha ? GL_SRC_ALPHA : GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  } else {
    g.disable(GL_BLEND);
  }
  if (program) {
    g.useProgram(program);
    g.uniform2f(g.getUniformLocation(program, "size"), float(w), float(kH));
    g.uniform2f(g.getUniformLocation(program, "scale"), float(v.right - v.left) / w, float(v.bottom - v.top) / kH);
  }
  g.enable(GL_TEXTURE_2D);
  g.bindTexture(GL_TEXTURE_2D, tex);
  g.texEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
  g.matrixMode(GL_PROJECTION);
  g.pushMatrix();
  g.loadIdentity();
  g.ortho(0, w, kH, 0, -1, 1);
  g.matrixMode(GL_MODELVIEW);
  g.pushMatrix();
  g.loadIdentity();
  g.color4f(1, 1, 1, 1);
  g.begin(GL_QUADS);
  auto corner = [topDown, w](int x, int y) {
    const float down = float(y) / kH;
    g.texCoord2f(float(x) / w, topDown ? down : 1 - down);
    g.vertex2f(float(x), float(y));
  };
  for (Box b : parts) {
    b.w = std::min(b.w, w - b.x);
    corner(b.x, b.y);
    corner(b.x, b.y + b.h);
    corner(b.x + b.w, b.y + b.h);
    corner(b.x + b.w, b.y);
  }
  g.end();
  if (program) g.useProgram(0);
  g.popMatrix();
  g.matrixMode(GL_PROJECTION);
  g.popMatrix();
  g.matrixMode(GL_MODELVIEW);
  g.bindTexture(GL_TEXTURE_2D, 0);
  g.popAttrib();
}

// Plain memory layout for pictures handed to OpenGL, the game's one afterwards.
class PlainUnpack {
 public:
  PlainUnpack() {
    for (int i = 0; i < kCount; ++i) {
      g.getIntegerv(kNames[i], &saved_[i]);
      g.pixelStorei(kNames[i], kNames[i] == GL_UNPACK_ALIGNMENT ? 4 : 0);
    }
  }
  ~PlainUnpack() {
    for (int i = 0; i < kCount; ++i) g.pixelStorei(kNames[i], saved_[i]);
  }
  PlainUnpack(const PlainUnpack&) = delete;
  PlainUnpack& operator=(const PlainUnpack&) = delete;

 private:
  static constexpr int kCount = 5;
  static constexpr GLenum kNames[kCount] = {GL_UNPACK_ROW_LENGTH, GL_UNPACK_ALIGNMENT, GL_UNPACK_SKIP_ROWS,
                                            GL_UNPACK_SKIP_PIXELS, GL_UNPACK_LSB_FIRST};
  GLint saved_[kCount] = {};
};

// pixels (g_dibW x 480) into a texture (created the first time).
void UploadPixels(GLuint& tex, const std::vector<uint32_t>& pixels) {
  if (!tex) tex = CreateTexture(g_dibW);
  const PlainUnpack plain;
  g.bindTexture(GL_TEXTURE_2D, tex);
  g.texSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g_dibW, kH, kBgra, GL_UNSIGNED_BYTE, pixels.data());
  g.bindTexture(GL_TEXTURE_2D, 0);
}

// The picture in the view rectangle of the back buffer, for a screenshot.
void Capture(const RECT& v, int clientH) {
  if (!capture::Wanted()) return;
  const int w = v.right - v.left, h = v.bottom - v.top;
  if (w <= 0 || h <= 0) return;
  std::vector<uint32_t> pixels(size_t(w) * h);
  constexpr GLenum kNames[] = {GL_PACK_ROW_LENGTH, GL_PACK_ALIGNMENT, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS,
                               GL_PACK_LSB_FIRST, GL_PACK_SWAP_BYTES};
  GLint saved[std::size(kNames)];
  for (size_t i = 0; i < std::size(kNames); ++i) {
    g.getIntegerv(kNames[i], &saved[i]);
    g.pixelStorei(kNames[i], kNames[i] == GL_PACK_ALIGNMENT ? 4 : 0);
  }
  g.readPixels(v.left, clientH - v.bottom, w, h, kBgra, GL_UNSIGNED_BYTE, pixels.data());
  for (size_t i = 0; i < std::size(kNames); ++i) g.pixelStorei(kNames[i], saved[i]);
  capture::Save(std::move(pixels), w, h, true);
}

// ---------------------------------------------------------- new renderer ---

float Grey(float r, float gr, float b) { return 0.30f * r + 0.59f * gr + 0.11f * b; }

// The 8-bit frame with the polygons as the game would have drawn them: the
// lowest layer, seen where the sharp polygons leave a pixel of the game's open.
void UploadUnder(const uint8_t* src, const uint32_t* lut) {
  uint32_t under[256];
  for (int i = 0; i < 256; ++i) {
    under[i] = lut[i] | 0xFF000000u;
    if (renderer::CurrentStyle() == renderer::Style::Grey) {
      const uint32_t c = lut[i];
      const auto y = uint32_t(Grey(float((c >> 16) & 0xFF), float((c >> 8) & 0xFF), float(c & 0xFF)));
      under[i] = 0xFF000000u | y << 16 | y << 8 | y;
    }
  }
  const uint8_t* poly = renderer::Under();
  const uint8_t key = renderer::KeyColour();
  g_underPixels.resize(g_dibPixels.size());
  const int extra = (g_dibW - kW) / 2;
  for (int y = 0; y < kH; ++y) {
    uint32_t* to = &g_underPixels[size_t(y) * g_dibW];
    for (int x = 0; x < extra; ++x) to[x] = to[extra + kW + x] = 0xFF000000u;
    for (int x = 0; x < kW; ++x) {
      const size_t i = size_t(y) * kW + x;
      to[extra + x] = src[i] == key ? under[poly[i]] : lut[src[i]];
    }
  }
  UploadPixels(g_underTex, g_underPixels);
}

void DeleteNew() {
  if (g_new.fbo) g.deleteFramebuffers(1, &g_new.fbo);
  if (g_new.color) g.deleteRenderbuffers(1, &g_new.color);
  if (g_new.msFbo) g.deleteFramebuffers(1, &g_new.msFbo);
  if (g_new.msColor) g.deleteRenderbuffers(1, &g_new.msColor);
  if (g_new.depth) g.deleteRenderbuffers(1, &g_new.depth);
  if (g_new.msDepth) g.deleteRenderbuffers(1, &g_new.msDepth);
  if (g_new.smoothFbo) g.deleteFramebuffers(1, &g_new.smoothFbo);
  if (g_new.smoothTex) g.deleteTextures(1, &g_new.smoothTex);
  g_new = NewTarget{};
}

// The buffer for the cockpit with smooth edges, w pixels wide, as high as the
// whole picture.
bool EnsureSmoothed(int w) {
  if (g_new.smoothFbo && g_new.smoothW == w) return true;
  if (g_new.smoothFbo) g.deleteFramebuffers(1, &g_new.smoothFbo);
  if (g_new.smoothTex) g.deleteTextures(1, &g_new.smoothTex);
  g_new.smoothW = w;
  g_smoothedFrom.clear();
  g.genTextures(1, &g_new.smoothTex);
  g.bindTexture(GL_TEXTURE_2D, g_new.smoothTex);
  g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kClampToEdge);
  g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kClampToEdge);
  g.texImage2D(GL_TEXTURE_2D, 0, kRgba8, w, g_new.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  g.bindTexture(GL_TEXTURE_2D, 0);
  g.genFramebuffers(1, &g_new.smoothFbo);
  g.bindFramebuffer(kFramebuffer, g_new.smoothFbo);
  g.framebufferTexture2D(kFramebuffer, kColorAttachment0, GL_TEXTURE_2D, g_new.smoothTex, 0);
  if (Complete("cockpit")) return true;
  g_smoothPixels = 0;  // not again
  g.bindFramebuffer(kFramebuffer, g_new.msFbo ? g_new.msFbo : g_new.fbo);
  return false;
}

// Draws g_dibPixels (in g_dibTex) into it. The shader is slow, but the cockpit
// hardly changes: only the tiles that do, and those around them, whose edges
// may lead there.
void UpdateSmoothed(bool topDown) {
  constexpr int kTile = smooth_pixels::kReach, kRows = kH / kTile;
  static_assert(kRows * kTile == kH);
  const int columns = (g_dibW + kTile - 1) / kTile;
  static std::vector<char> dirty;
  dirty.assign(size_t(kRows) * columns, false);
  auto touch = [columns](int row, int column) {
    for (int r = std::max(row - 1, 0); r <= std::min(row + 1, kRows - 1); ++r)
      for (int c = std::max(column - 1, 0); c <= std::min(column + 1, columns - 1); ++c) dirty[size_t(r) * columns + c] = true;
  };
  const bool all = g_smoothedFrom.size() != g_dibPixels.size();
  if (all) g_smoothedFrom.resize(g_dibPixels.size());
  for (int y = 0; y < kH; ++y) {
    for (int c = 0; c < columns; ++c) {
      const size_t first = size_t(y) * g_dibW + size_t(c) * kTile;
      const size_t bytes = size_t(std::min(kTile, g_dibW - c * kTile)) * sizeof(uint32_t);
      if (!all && std::memcmp(&g_smoothedFrom[first], &g_dibPixels[first], bytes) == 0) continue;
      std::memcpy(&g_smoothedFrom[first], &g_dibPixels[first], bytes);
      touch(y / kTile, c);
    }
  }
  static std::vector<Box> parts;
  parts.clear();
  for (int r = 0; r < kRows; ++r)
    for (int c = 0; c < columns; ++c)
      if (dirty[size_t(r) * columns + c]) parts.push_back(Box{c * kTile, (topDown ? r : kRows - 1 - r) * kTile, kTile, kTile});
  if (parts.empty()) return;
  g.bindFramebuffer(kFramebuffer, g_new.smoothFbo);
  DrawTexture(g_dibTex, Blend::None, topDown, RECT{0, 0, g_new.smoothW, g_new.h}, g_new.h, g_dibW, parts,
              g_smoothPixels);
}

bool EnsureNew(int w, int h) {
  if (g_new.fbo && g_new.w == w && g_new.h == h) return true;
  if (g_newFailed.cx == w && g_newFailed.cy == h) return false;
  DeleteNew();
  g_new.w = w;
  g_new.h = h;
  g.genRenderbuffers(1, &g_new.color);
  g.bindRenderbuffer(kRenderbuffer, g_new.color);
  g.renderbufferStorage(kRenderbuffer, kRgba8, w, h);
  g.genFramebuffers(1, &g_new.fbo);
  g.bindFramebuffer(kFramebuffer, g_new.fbo);
  g.framebufferRenderbuffer(kFramebuffer, kColorAttachment0, kRenderbuffer, g_new.color);
  g.genRenderbuffers(1, &g_new.depth);
  g.bindRenderbuffer(kRenderbuffer, g_new.depth);
  g.renderbufferStorage(kRenderbuffer, kDepthComponent24, w, h);
  g.framebufferRenderbuffer(kFramebuffer, kDepthAttachment, kRenderbuffer, g_new.depth);
  if (!Complete("new renderer")) {
    // Forget it, or the next frame of this size would draw into it.
    DeleteNew();
    g.bindFramebuffer(kFramebuffer, 0);
    g_newFailed = SIZE{w, h};
    return false;
  }
  g_newFailed = SIZE{};
  if (shim::config.antialiasing > 1 && g.renderbufferStorageMultisample) {
    GLint max = 0;
    g.getIntegerv(kMaxSamples, &max);
    g_new.samples = std::min(shim::config.antialiasing, int(max));
    g.genRenderbuffers(1, &g_new.msColor);
    g.bindRenderbuffer(kRenderbuffer, g_new.msColor);
    g.renderbufferStorageMultisample(kRenderbuffer, g_new.samples, kRgba8, w, h);
    g.genFramebuffers(1, &g_new.msFbo);
    g.bindFramebuffer(kFramebuffer, g_new.msFbo);
    g.framebufferRenderbuffer(kFramebuffer, kColorAttachment0, kRenderbuffer, g_new.msColor);
    g.genRenderbuffers(1, &g_new.msDepth);
    g.bindRenderbuffer(kRenderbuffer, g_new.msDepth);
    g.renderbufferStorageMultisample(kRenderbuffer, g_new.samples, kDepthComponent24, w, h);
    g.framebufferRenderbuffer(kFramebuffer, kDepthAttachment, kRenderbuffer, g_new.msDepth);
    if (!Complete("new renderer MSAA")) {
      g.deleteFramebuffers(1, &g_new.msFbo);
      g.deleteRenderbuffers(1, &g_new.msColor);
      g.deleteRenderbuffers(1, &g_new.msDepth);
      g_new.msFbo = g_new.msColor = g_new.msDepth = 0;
      g_new.samples = 0;
    }
  }
  LOG("gl: new renderer %dx%d, MSAA %d", w, h, g_new.samples);
  return true;
}

struct Rgb {
  float r, g, b;
  static Rgb From(uint32_t bgra) {
    return {float((bgra >> 16) & 0xFF) / 255, float((bgra >> 8) & 0xFF) / 255, float(bgra & 0xFF) / 255};
  }
};
Rgb Mix(const Rgb& a, const Rgb& b, float t) {
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

// Fills a polygon of any shape the way the game's rasterizer does: in every
// horizontal band between two vertices the space between edges 1-2, 3-4...
// The game fills the pixels its edges run through too: grow 0.5 adds their
// outer halves, sideways along the edges and up / down where the shape ends.
// Parts without height stay empty, as in the game. colours: one for each point,
// the space between blends them.
void FillBands(const float* pt, int n, float grow, const Rgb* colours = nullptr) {
  static std::vector<float> ys;
  struct Edge {
    float top, bottom, mid;  // x
    Rgb topColour, bottomColour;
  };
  struct Quad {
    float y0, y1, l0, r0, l1, r1;
    Rgb cl0, cr0, cl1, cr1;
  };
  static std::vector<Edge> edges;
  static std::vector<Quad> quads;
  ys.clear();
  quads.clear();
  for (int i = 0; i < n; ++i) ys.push_back(pt[i * 2 + 1]);
  // Also where edges cross: far away coasts are so thin that they do.
  for (int i = 0; i < n; ++i) {
    const float* a = pt + i * 2;
    const float* b = pt + (i + 1) % n * 2;
    for (int k = i + 2; k < n; ++k) {
      const float* c = pt + k * 2;
      const float* d = pt + (k + 1) % n * 2;
      const float ux = b[0] - a[0], uy = b[1] - a[1], vx = d[0] - c[0], vy = d[1] - c[1];
      const float cross = ux * vy - uy * vx;
      if (cross == 0) continue;
      const float t = ((c[0] - a[0]) * vy - (c[1] - a[1]) * vx) / cross;
      const float u = ((c[0] - a[0]) * uy - (c[1] - a[1]) * ux) / cross;
      if (t > 0 && t < 1 && u > 0 && u < 1) ys.push_back(a[1] + t * uy);
    }
  }
  std::sort(ys.begin(), ys.end());
  ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
  for (size_t k = 0; k + 1 < ys.size(); ++k) {
    const float y0 = ys[k], y1 = ys[k + 1];
    edges.clear();
    for (int i = 0; i < n; ++i) {
      int ia = i, ib = (i + 1) % n;
      if (pt[ia * 2 + 1] > pt[ib * 2 + 1]) std::swap(ia, ib);
      const float* a = pt + ia * 2;
      const float* b = pt + ib * 2;
      if (a[1] > y0 || b[1] < y1 || a[1] == b[1]) continue;
      const float slope = (b[0] - a[0]) / (b[1] - a[1]);
      const float top = a[0] + (y0 - a[1]) * slope, bottom = a[0] + (y1 - a[1]) * slope;
      Edge e{top, bottom, (top + bottom) / 2, {}, {}};
      if (colours) {
        e.topColour = Mix(colours[ia], colours[ib], (y0 - a[1]) / (b[1] - a[1]));
        e.bottomColour = Mix(colours[ia], colours[ib], (y1 - a[1]) / (b[1] - a[1]));
      }
      edges.push_back(e);
    }
    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.mid < b.mid; });
    for (size_t i = 0; i + 1 < edges.size(); i += 2)  // rounding apart, no edges cross inside a band
      quads.push_back(Quad{y0, y1, edges[i].top - grow, edges[i + 1].top + grow, edges[i].bottom - grow,
                           edges[i + 1].bottom + grow, edges[i].topColour, edges[i + 1].topColour,
                           edges[i].bottomColour, edges[i + 1].bottomColour});
  }
  g.begin(GL_QUADS);
  // The end of the shape at y, from l to r there, by dy further. The edges go on
  // by dl and dr, but not outwards, and inwards only up to the vertex: another
  // polygon may start there.
  auto vertex = [colours](const Rgb& c, float x, float y) {
    if (colours) g.color4f(c.r, c.g, c.b, 1);
    g.vertex2f(x, y);
  };
  auto cap = [&](float l, float r, float y, float dy, float dl, float dr, const Rgb& cl, const Rgb& cr) {
    dl = std::clamp(dl, 0.0f, grow);
    dr = std::clamp(dr, -grow, 0.0f);
    if (r <= l) return;
    const float closing = dl - dr;
    const float part = closing > r - l ? (r - l) / closing : 1.0f;  // they meet before
    vertex(cl, l, y);
    vertex(cr, r, y);
    vertex(cr, r + dr * part, y + dy * part);
    vertex(cl, l + dl * part, y + dy * part);
  };
  for (const Quad& q : quads) {
    vertex(q.cl0, q.l0, q.y0);
    vertex(q.cr0, q.r0, q.y0);
    vertex(q.cr1, q.r1, q.y1);
    vertex(q.cl1, q.l1, q.y1);
    if (grow == 0) continue;
    bool above = false, below = false;
    for (const Quad& o : quads) {
      above |= o.y1 == q.y0 && o.l1 < q.r0 && o.r1 > q.l0;
      below |= o.y0 == q.y1 && o.l0 < q.r1 && o.r0 > q.l1;
    }
    const float k = grow / (q.y1 - q.y0);
    if (!above) cap(q.l0, q.r0, q.y0, -grow, (q.l0 - q.l1) * k, (q.r0 - q.r1) * k, q.cl0, q.cr0);
    if (!below) cap(q.l1, q.r1, q.y1, grow, (q.l1 - q.l0) * k, (q.r1 - q.r0) * k, q.cl1, q.cr1);
  }
  g.end();
}

// A line as wide as the game's, which fills one pixel per column or row and
// both end points.
void DrawLine(const float* pt) {
  float dx = pt[2] - pt[0], dy = pt[3] - pt[1];
  const float length = std::hypot(dx, dy);
  if (length == 0) {
    dx = 1;
  } else {
    dx /= length;
    dy /= length;
  }
  const float half = 0.5f * std::max(std::fabs(dx), std::fabs(dy));
  const float ex = dx * 0.5f, ey = dy * 0.5f, nx = -dy * half, ny = dx * half;
  g.begin(GL_QUADS);
  g.vertex2f(pt[0] - ex + nx, pt[1] - ey + ny);
  g.vertex2f(pt[2] + ex + nx, pt[3] + ey + ny);
  g.vertex2f(pt[2] + ex - nx, pt[3] + ey - ny);
  g.vertex2f(pt[0] - ex - nx, pt[1] - ey - ny);
  g.end();
}

// Roads far away: thinner than a pixel of the game, which draws some of their
// pixels and leaves others out. Not what has no height at all: the game draws
// nothing of it.
bool Thin(const float* pt, int n) {
  float area = 0, length = 0;
  bool flat = true;
  for (int i = 1; i < n; ++i) flat &= pt[i * 2 + 1] == pt[1];
  if (flat) return false;
  for (int i = 0; i < n; ++i) {
    const float* a = pt + i * 2;
    const float* b = pt + (i + 1) % n * 2;
    area += a[0] * b[1] - b[0] * a[1];
    length += std::hypot(b[0] - a[0], b[1] - a[1]);
  }
  return std::fabs(area) < length * 0.5f;  // half the area / half the length: the mean width
}

// The recorded polygons of the frame, those behind or those on the cockpit, w x
// h buffer bound. lut: BGRA per index.
// The depth range of the 3D models, in the game's units.
constexpr float kNear = 32, kFar = 1 << 20;
// The depth buffer's value for z.
double WindowDepth(float z) {
  const double ndc = (kFar + kNear) / (kFar - kNear) - 2.0 * kFar * kNear / ((kFar - kNear) * std::max(z, kNear));
  return std::min(1.0, (ndc + 1) / 2);
}

uint32_t g_palette[256] = {};  // see Palette

// Textures of the 3D models, made the first time they are drawn.
std::vector<std::vector<GLuint>> g_meshTextures;

// A 3D model of ours in place of the game's (models.h), in the scissor
// rectangle of its poly. It is drawn in the order of the game's polygons, so
// the depth buffer is only for the model itself.
void DrawModel(const renderer::ModelDraw& d, int extra) {
  const models::Mesh* mesh = models::GetMesh(d.mesh);
  if (!mesh || mesh->vertices.empty()) return;
  if (g_meshTextures.size() <= size_t(d.mesh)) g_meshTextures.resize(size_t(d.mesh) + 1);
  std::vector<GLuint>& textures = g_meshTextures[size_t(d.mesh)];
  if (textures.empty()) {
    for (const models::Image& image : mesh->images) {
      GLuint tex = 0;
      g.genTextures(1, &tex);
      g.bindTexture(GL_TEXTURE_2D, tex);
      g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
      g.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      g.texParameteri(GL_TEXTURE_2D, kGenerateMipmap, GL_TRUE);
      const PlainUnpack plain;
      g.texImage2D(GL_TEXTURE_2D, 0, kRgba8, image.w, image.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.rgba.data());
      textures.push_back(tex);
    }
    if (textures.empty()) textures.push_back(0);
  }
  // The game's projection, then its 640x480 pixels (as in DrawPolys) to OpenGL's.
  const float left = -0.5f - extra, right = kW - 0.5f + extra, top = -0.5f, bottom = kH - 0.5f;
  const float nearZ = kNear, farZ = kFar;
  const float sx = 2 / (right - left), sy = 2 / (bottom - top);
  // column-major
  const GLfloat projection[16] = {d.a * sx, 0, 0, 0,
                                  0, -d.b * sy, 0, 0,
                                  (d.centreX - left) * sx - 1, 1 - (d.centreY - top) * sy, (farZ + nearZ) / (farZ - nearZ), 1,
                                  0, 0, -2 * farZ * nearZ / (farZ - nearZ), 0};
  const float* r = d.rotation;
  const GLfloat modelView[16] = {r[0], r[1], r[2], 0, r[3], r[4], r[5], 0, r[6], r[7], r[8], 0,
                                 d.origin[0], d.origin[1], d.origin[2], 1};
  g.matrixMode(GL_PROJECTION);
  g.pushMatrix();
  g.loadMatrixf(projection);
  g.matrixMode(GL_MODELVIEW);
  g.pushMatrix();
  g.loadIdentity();
  // Light from above and a little from the front, in the camera's axes (y down).
  const GLfloat light[4] = {0.3f, -1.0f, -0.4f, 0}, ambient[4] = {0.45f, 0.45f, 0.45f, 1},
                diffuse[4] = {0.75f, 0.75f, 0.75f, 1}, none[4] = {0, 0, 0, 1};
  g.lightfv(GL_LIGHT0, GL_POSITION, light);
  g.lightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
  g.lightfv(GL_LIGHT0, GL_AMBIENT, none);
  g.lightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
  // Lit on both sides: a face wound the wrong way round (as in models made by
  // other tools) is lit with its normal turned towards the viewer, not dark.
  const GLfloat twoSided[1] = {1};
  g.lightModelfv(GL_LIGHT_MODEL_TWO_SIDE, twoSided);
  g.loadMatrixf(modelView);
  g.enable(GL_LIGHTING);
  g.enable(GL_LIGHT0);
  g.enable(GL_COLOR_MATERIAL);
  g.enable(GL_NORMALIZE);
  g.enable(GL_DEPTH_TEST);
  g.depthFunc(GL_LEQUAL);
  g.depthMask(GL_TRUE);
  g.clear(GL_DEPTH_BUFFER_BIT);  // in the scissor rectangle
  g.texEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
  g.enableClientState(GL_VERTEX_ARRAY);
  g.enableClientState(GL_NORMAL_ARRAY);
  g.enableClientState(GL_TEXTURE_COORD_ARRAY);
  const float* v = mesh->vertices.data();
  g.vertexPointer(3, GL_FLOAT, 8 * sizeof(float), v);
  g.normalPointer(GL_FLOAT, 8 * sizeof(float), v + 3);
  g.texCoordPointer(2, GL_FLOAT, 8 * sizeof(float), v + 6);
  // What is seen through comes last, over all the rest; cut-outs of textures
  // (numbers, stars) are cut out.
  g.alphaFunc(GL_GREATER, 0.5f);
  g.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  for (int pass = 0; pass < 2; ++pass) {
    const bool through = pass == 1;
    if (through) {
      g.disable(GL_ALPHA_TEST);
      g.enable(GL_BLEND);
      g.depthMask(GL_FALSE);
    } else {
      g.enable(GL_ALPHA_TEST);
    }
    for (const models::Mesh::Part& part : mesh->parts) {
      if ((part.alpha < 1) != through) continue;
      const bool textured = part.image >= 0 && size_t(part.image) < textures.size() && textures[size_t(part.image)];
      if (textured) {
        g.enable(GL_TEXTURE_2D);
        g.bindTexture(GL_TEXTURE_2D, textures[size_t(part.image)]);
        g.color4f(1, 1, 1, part.alpha);
      } else {
        g.disable(GL_TEXTURE_2D);
        g.color4f(part.colour[0], part.colour[1], part.colour[2], part.alpha);
      }
      g.drawArrays(GL_TRIANGLES, GLint(part.first), GLsizei(part.count));
    }
  }
  g.disable(GL_ALPHA_TEST);
  g.disable(GL_BLEND);
  g.depthMask(GL_TRUE);
  g.disableClientState(GL_VERTEX_ARRAY);
  g.disableClientState(GL_NORMAL_ARRAY);
  g.disableClientState(GL_TEXTURE_COORD_ARRAY);
  g.bindTexture(GL_TEXTURE_2D, 0);
  g.disable(GL_TEXTURE_2D);
  g.disable(GL_DEPTH_TEST);
  g.disable(GL_LIGHTING);
  g.disable(GL_COLOR_MATERIAL);
  g.disable(GL_NORMALIZE);
  const GLfloat oneSided[1] = {0};
  g.lightModelfv(GL_LIGHT_MODEL_TWO_SIDE, oneSided);
  g.popMatrix();
  g.matrixMode(GL_PROJECTION);
  g.popMatrix();
  g.matrixMode(GL_MODELVIEW);
}

void DrawPolys(int w, int h, const uint32_t* lut, bool over) {
  const renderer::Frame& f = renderer::CurrentFrame();
  const renderer::Style style = renderer::CurrentStyle();
  g.pushAttrib(GL_ALL_ATTRIB_BITS);
  g.viewport(0, 0, w, h);
  g.disable(GL_TEXTURE_2D);
  g.disable(GL_BLEND);
  g.disable(GL_ALPHA_TEST);
  g.disable(GL_DEPTH_TEST);
  g.disable(GL_CULL_FACE);
  g.disable(GL_LIGHTING);
  g.disable(GL_FOG);
  g.disable(GL_POLYGON_STIPPLE);
  g.shadeModel(GL_SMOOTH);
  g.enable(GL_SCISSOR_TEST);
  g.matrixMode(GL_PROJECTION);
  g.pushMatrix();
  g.loadIdentity();
  g.ortho(-0.5 - f.extra, kW - 0.5 + f.extra, kH - 0.5, -0.5, -1, 1);  // the game's pixels, y down; whole numbers are pixel centres
  g.matrixMode(GL_MODELVIEW);
  g.pushMatrix();
  g.loadIdentity();
  const float sx = float(w) / float(kW + 2 * f.extra), sy = float(h) / kH;
  const float pixel = std::min(sx, sy);  // size of a game pixel
  const PlainUnpack plain;               // for the patterns
  for (int pass = 0; pass < 2; ++pass) {
    const bool lines = style == renderer::Style::Wireframe || (pass == 1 && style == renderer::Style::Edges);
    if (pass == 1 && style != renderer::Style::Edges) break;
    g.polygonMode(GL_FRONT_AND_BACK, GL_FILL);
    for (const renderer::Poly& p : f.polys) {
      if (p.over != over) continue;
      const int x0 = int((p.clip[0] + f.extra) * sx), x1 = int(std::ceil((p.clip[2] + f.extra + 1) * sx));
      const int y0 = int(p.clip[1] * sy), y1 = int(std::ceil((p.clip[3] + 1) * sy));
      g.scissor(x0, h - y1, std::max(0, x1 - x0), std::max(0, y1 - y0));
      if (p.model) {
        if (pass == 0) DrawModel(f.models[p.model - 1], f.extra);
        continue;
      }
      if (p.depth > 0) {  // behind or in front of the model before it
        const double d = WindowDepth(p.depth);
        g.enable(GL_DEPTH_TEST);
        g.depthFunc(GL_LEQUAL);
        g.depthMask(GL_FALSE);
        g.depthRange(d, d);
      }
      struct DepthOff {
        bool on;
        ~DepthOff() {
          if (!on) return;
          g.disable(GL_DEPTH_TEST);
          g.depthRange(0, 1);
        }
      } depthOff{p.depth > 0};
      if (lines && p.holes) continue;  // no outlines of shadows
      auto colour = [&](uint8_t index) {
        auto [r, gr, b] = Rgb::From(lut[index]);
        if (style == renderer::Style::Grey) r = gr = b = Grey(r, gr, b);
        if (pass == 1) r = gr = b = 0.0f;  // edges: dark outline
        g.color4f(r, gr, b, 1);
      };
      colour(p.colour);
      const float* pt = &f.points[size_t(p.first) * 2];
      if (p.triangles || p.count == 2) {
        if (pass != 0) continue;
        if (p.triangles) {
          g.begin(GL_TRIANGLES);
          for (uint32_t i = 0; i < p.count; ++i) g.vertex2f(pt[i * 2], pt[i * 2 + 1]);
          g.end();
        } else {
          DrawLine(pt);
        }
        continue;
      }
      static std::vector<Rgb> colours;  // of the points, if p.smooth
      colours.clear();
      if (p.smooth)
        for (uint32_t i = 0; i < p.count; ++i) colours.push_back(Rgb::From(lut[f.colours[p.colours + i]]));
      auto loop = [&](float width) {
        g.lineWidth(std::max(1.0f, width));
        g.begin(GL_LINE_LOOP);
        for (uint32_t i = 0; i < p.count; ++i) {
          if (p.smooth) g.color4f(colours[i].r, colours[i].g, colours[i].b, 1);
          g.vertex2f(pt[i * 2], pt[i * 2 + 1]);
        }
        g.end();
      };
      if (lines) {
        loop(pixel * (pass == 1 ? 0.75f : 1.0f));
        continue;
      }
      // Patterns stay patterns, of the window's pixels: fire has one of two
      // colours and another one over it that replaces just one of them.
      const bool pattern = p.twoColours || p.holes;
      if (p.twoColours) {
        colour(p.colour2);
        FillBands(pt, int(p.count), 0.5f);
        colour(p.colour);
      }
      if (pattern) {
        GLubyte mask[32 * 4];
        for (int i = 0; i < 32 * 4; ++i) mask[i] = p.pattern[(i / 4) & 7];
        g.polygonStipple(mask);
        g.enable(GL_POLYGON_STIPPLE);
      }
      if (p.smooth) {
        FillBands(pt, int(p.count), 0.5f, colours.data());
      } else if (p.puff) {  // as 0x43DC78
        const auto [r, gr, b] = Rgb::From(lut[p.colour]);
        float left = pt[0], right = left, top = pt[1], bottom = top;
        for (uint32_t i = 1; i < p.count; ++i) {
          left = std::min(left, pt[i * 2]);
          right = std::max(right, pt[i * 2]);
          top = std::min(top, pt[i * 2 + 1]);
          bottom = std::max(bottom, pt[i * 2 + 1]);
        }
        g.enable(GL_BLEND);
        g.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        g.begin(GL_TRIANGLE_FAN);
        g.color4f(r, gr, b, 1);
        g.vertex2f((left + right) / 2, (top + bottom) / 2);
        g.color4f(r, gr, b, 0);
        for (uint32_t i = 0; i <= p.count; ++i) g.vertex2f(pt[i % p.count * 2], pt[i % p.count * 2 + 1]);
        g.end();
        g.disable(GL_BLEND);
      } else if (p.alpha) {
        const auto [r, gr, b] = Rgb::From(lut[p.colour]);
        g.enable(GL_BLEND);
        g.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        g.color4f(r, gr, b, p.alpha / 255.0f);
        FillBands(pt, int(p.count), 0);  // no wider: where two meet it would show
        g.disable(GL_BLEND);
      } else if (p.glass) {
        g.enable(GL_BLEND);
        g.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        g.color4f(0.8f, 0.8f, 0.8f, 0.3f);  // as in the game's OpenGL driver, 0x43F79D
        FillBands(pt, int(p.count), 0.5f);
        g.disable(GL_BLEND);
      } else {
        FillBands(pt, int(p.count), 0.5f);
      }
      if (pattern)
        g.disable(GL_POLYGON_STIPPLE);
      else if (!p.puff && !p.alpha && Thin(pt, int(p.count)))
        loop(pixel * 0.5f);
    }
  }
  g.popMatrix();
  g.matrixMode(GL_PROJECTION);
  g.popMatrix();
  g.matrixMode(GL_MODELVIEW);
  g.popAttrib();
}

// Software game: an OpenGL context of our own for the game's window.
bool CreateOwnContext(HDC gameDc) {
  HWND hwnd = WindowFromDC(gameDc);
  HMODULE gl = LoadLibraryA("opengl32.dll");
  if (!hwnd || !gl) return false;
  using CreateFn = HGLRC(WINAPI*)(HDC);
  using MakeFn = BOOL(WINAPI*)(HDC, HGLRC);
  auto create = reinterpret_cast<CreateFn>(GetProcAddress(gl, "wglCreateContext"));
  auto make = reinterpret_cast<MakeFn>(GetProcAddress(gl, "wglMakeCurrent"));
  HDC dc = GetDC(hwnd);  // kept for the life of the window
  PIXELFORMATDESCRIPTOR pfd{};
  pfd.nSize = sizeof(pfd);
  pfd.nVersion = 1;
  pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
  pfd.iPixelType = PFD_TYPE_RGBA;
  pfd.cColorBits = 24;
  const int format = ChoosePixelFormat(dc, &pfd);
  HGLRC rc = nullptr;
  if (format && SetPixelFormat(dc, format, &pfd) && create && make) {
    rc = create(dc);
    if (rc && !make(dc, rc)) rc = nullptr;
  }
  if (!rc) {
    LOG("gl: could not create an OpenGL context for the new renderer");
    g_noContext = true;
    return false;
  }
  g_ownContext = true;
  g_hwnd = hwnd;
  LOG("gl: own OpenGL context for the software game (format %d)", format);
  Create(rc);
  return !g_failed;
}

}  // namespace

void AfterMakeCurrent(HDC dc, HGLRC rc) {
  if (!window::Active() || !rc) return;
  if (!g_hwnd) g_hwnd = WindowFromDC(dc);
  if (rc != g_rc)
    Create(rc);
  else if (!g_failed)
    SetTarget(g_target);
}

void BeforeDeleteContext(HGLRC rc) {
  if (rc != g_rc) return;
  // The objects die with the context; only forget them.
  g_rc = nullptr;
  g_sceneFbo = g_sceneColor = g_msFbo = g_msColor = g_overlayFbo = g_overlayTex = g_dibTex = g_underTex = 0;
  g_new = NewTarget{};
  g_smoothPixels = 0;
  g_meshTextures.clear();
}

void BeforeSwap(HDC dc) {
  if (!g_rc || g_failed) return;
  if (HWND hwnd = WindowFromDC(dc)) g_hwnd = hwnd;
  RECT rc{0, 0, kW, kH};
  if (g_hwnd) GetClientRect(g_hwnd, &rc);
  const RECT v = window::ViewRect(rc.right, rc.bottom);

  const GLboolean scissor = g.isEnabled(GL_SCISSOR_TEST);
  GLfloat clear[4];
  g.getFloatv(GL_COLOR_CLEAR_VALUE, clear);
  g.disable(GL_SCISSOR_TEST);

  if (g_msFbo) {  // resolve MSAA
    g.bindFramebuffer(kReadFramebuffer, g_msFbo);
    g.bindFramebuffer(kDrawFramebuffer, g_sceneFbo);
    g.blitFramebuffer(0, 0, g_sceneW, g_sceneH, 0, 0, g_sceneW, g_sceneH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  }
  g.bindFramebuffer(kReadFramebuffer, g_sceneFbo);
  g.bindFramebuffer(kDrawFramebuffer, 0);
  g.clearColor(0, 0, 0, 1);
  g.clear(GL_COLOR_BUFFER_BIT);
  // Window coordinates of OpenGL start at the bottom left.
  const GLenum filter = shim::config.linearFilter && !g_native ? GL_LINEAR : GL_NEAREST;
  g.blitFramebuffer(0, 0, g_sceneW, g_sceneH, v.left, rc.bottom - v.bottom, v.right, rc.bottom - v.top,
                    GL_COLOR_BUFFER_BIT, filter);
  g.bindFramebuffer(kFramebuffer, 0);
  if (g_native) DrawTexture(g_overlayTex, Blend::Alpha, false, v, rc.bottom);
  Capture(v, rc.bottom);

  g.clearColor(clear[0], clear[1], clear[2], clear[3]);
  if (scissor) g.enable(GL_SCISSOR_TEST);
}

void AfterSwap() {
  g_lastGameSwap = GetTickCount64();
  if (g_rc && !g_failed) BeginFrame();
}

bool Viewport(int x, int y, int w, int h) {
  g_game.viewport = Box{x, y, w, h};
  if (!g_rc || g_failed || !g_native) return false;
  ApplyState();
  return true;
}

bool Scissor(int x, int y, int w, int h) {
  g_game.scissor = Box{x, y, w, h};
  if (!g_rc || g_failed || !g_native) return false;
  ApplyState();
  return true;
}

bool LineWidth(float w) {
  g_game.lineWidth = w;
  if (!g_rc || g_failed || !g_native) return false;
  g.lineWidth(g_target == Target::Scene ? w * ScaleLine() : w);
  return true;
}

bool PointSize(float s) {
  g_game.pointSize = s;
  if (!g_rc || g_failed || !g_native) return false;
  g.pointSize(g_target == Target::Scene ? s * ScaleLine() : s);
  return true;
}

void BeforePixels() {
  if (g_native && g_rc && !g_failed && g_target != Target::Overlay) SetTarget(Target::Overlay);
}

void BeforeGeometry() {
  if (g_native && g_rc && !g_failed && g_target != Target::Scene) SetTarget(Target::Scene);
}

const uint32_t* Palette() { return g_palette; }

bool Broken() { return g_failed || g_noContext; }

bool PresentDib(HDC dc, const void* bits, const BITMAPINFO* bi) {
  static bool ownTried = false;
  if (!g_rc && !ownTried && renderer::WantsGlPresentation()) {
    ownTried = true;
    CreateOwnContext(dc);
  }
  if (!g_rc || g_failed || !bits || !bi) return false;
  const BITMAPINFOHEADER& h = bi->bmiHeader;
  if (h.biBitCount != 8 || h.biCompression != BI_RGB || h.biWidth != kW || (h.biHeight != kH && h.biHeight != -kH))
    return false;
  HWND hwnd = WindowFromDC(dc);
  if (g_hwnd && hwnd != g_hwnd) return false;
  if (!g_hwnd) g_hwnd = hwnd;
  // While the game presents OpenGL frames itself (outside views) it still puts
  // its stale software frame into the window now and then; on the original
  // drivers that never showed. Drop it. The high-res renderers have the game
  // draw everything in software (it swaps no more), so their first frames
  // after a switch from an OpenGL view are new ones.
  if (renderer::Current() != renderer::Kind::New && GetTickCount64() - g_lastGameSwap < 250) {
    renderer::ClearFrame();
    return true;
  }
  // Present through the device context the context is current on: a swap
  // through another DC of the same window makes the driver hide the game's own
  // later swaps.
  using GetCurrentDC = HDC(WINAPI*)();
  static GetCurrentDC currentDc =
      reinterpret_cast<GetCurrentDC>(GetProcAddress(GetModuleHandleA("opengl32.dll"), "wglGetCurrentDC"));
  HDC glDc = currentDc ? currentDc() : nullptr;
  if (!glDc) glDc = dc;

  static bool logged = false;
  if (!logged) {
    logged = true;
    LOG("gl: software frames (StretchDIBits) shown through OpenGL");
  }
  // 8-bit indices -> BGRA through the DIB's color table
  uint32_t lut[256] = {};
  const int colors = h.biClrUsed ? std::min<int>(h.biClrUsed, 256) : 256;
  for (int i = 0; i < colors; ++i) {
    const RGBQUAD& q = bi->bmiColors[i];
    lut[i] = uint32_t(q.rgbBlue) | uint32_t(q.rgbGreen) << 8 | uint32_t(q.rgbRed) << 16 | 0xFF000000u;
  }
  const bool newRenderer = renderer::Current() == renderer::Kind::New;
  std::copy_n(lut, 256, g_palette);
  if (newRenderer) lut[renderer::KeyColour()] = 0;  // the new renderer's polygons show through
  const renderer::Frame& frame = renderer::CurrentFrame();
  const int extra = newRenderer ? frame.extra : 0;
  if (g_dibW != kW + 2 * extra) {
    g_dibW = kW + 2 * extra;
    for (GLuint* tex : {&g_dibTex, &g_underTex}) {
      if (*tex) g.deleteTextures(1, tex);
      *tex = 0;
    }
  }
  g_dibPixels.resize(size_t(g_dibW) * kH);
  const auto* src = static_cast<const uint8_t*>(bits);  // rows of 640 bytes (already 4-aligned)
  // The key colour must be one the game never draws with: the reserved system
  // colours (0..9, 246..255) it does use, each logged once.
  static bool used[256] = {};
  if (!newRenderer) {
    for (size_t i = 0; i < size_t(kW) * kH; ++i) {
      const uint8_t c = src[i];
      if ((c < 10 || c > 245) && !used[c]) {
        used[c] = true;
        LOG("gl: the game draws with the reserved colour %d", c);
      }
    }
  }
  for (int y = 0; y < kH; ++y) {
    uint32_t* to = &g_dibPixels[size_t(y) * g_dibW];
    const uint8_t* wide = frame.cockpit ? renderer::WideCockpit() + size_t(y) * g_dibW : nullptr;
    for (int x = 0; x < extra; ++x) {
      to[x] = wide ? lut[wide[x]] : 0;
      to[extra + kW + x] = wide ? lut[wide[extra + kW + x]] : 0;
    }
    for (int x = 0; x < kW; ++x) to[extra + x] = lut[src[size_t(y) * kW + x]];
  }
  UploadPixels(g_dibTex, g_dibPixels);

  RECT rc{0, 0, kW, kH};
  if (g_hwnd) GetClientRect(g_hwnd, &rc);
  const RECT v = window::ViewRect(rc.right, rc.bottom, g_dibW);
  const GLboolean scissor = g.isEnabled(GL_SCISSOR_TEST);
  GLfloat clear[4];
  g.getFloatv(GL_COLOR_CLEAR_VALUE, clear);
  g.disable(GL_SCISSOR_TEST);
  const int vw = std::max<int>(1, v.right - v.left), vh = std::max<int>(1, v.bottom - v.top);
  if (newRenderer && EnsureNew(vw, vh)) {
    // polygons at the picture's resolution, the 8-bit frame over them
    g.bindFramebuffer(kFramebuffer, g_new.msFbo ? g_new.msFbo : g_new.fbo);
    g.viewport(0, 0, vw, vh);
    g.clearColor(0, 0, 0, 1);
    g.clear(GL_COLOR_BUFFER_BIT);
    const RECT full{0, 0, vw, vh};
    if (renderer::CurrentStyle() != renderer::Style::Wireframe) {
      UploadUnder(src, lut);
      DrawTexture(g_underTex, Blend::None, h.biHeight < 0, full, vh, g_dibW);
    }
    DrawPolys(vw, vh, lut, false);
    if (g_smoothPixels && EnsureSmoothed(vw)) {
      UpdateSmoothed(h.biHeight < 0);
      g.bindFramebuffer(kFramebuffer, g_new.msFbo ? g_new.msFbo : g_new.fbo);
      DrawTexture(g_new.smoothTex, Blend::Premultiplied, false, full, vh, g_dibW);
    } else {
      DrawTexture(g_dibTex, Blend::Alpha, h.biHeight < 0, full, vh, g_dibW);
    }
    DrawPolys(vw, vh, lut, true);
    if (g_new.msFbo) {
      g.bindFramebuffer(kReadFramebuffer, g_new.msFbo);
      g.bindFramebuffer(kDrawFramebuffer, g_new.fbo);
      g.blitFramebuffer(0, 0, vw, vh, 0, 0, vw, vh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    g.bindFramebuffer(kReadFramebuffer, g_new.fbo);
    g.bindFramebuffer(kDrawFramebuffer, 0);
    g.clearColor(0, 0, 0, 1);
    g.clear(GL_COLOR_BUFFER_BIT);
    g.blitFramebuffer(0, 0, vw, vh, v.left, rc.bottom - v.bottom, v.right, rc.bottom - v.top, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    g.bindFramebuffer(kFramebuffer, 0);
    Capture(v, rc.bottom);
  } else {
    g.bindFramebuffer(kFramebuffer, 0);
    g.clearColor(0, 0, 0, 1);
    g.clear(GL_COLOR_BUFFER_BIT);
    if (newRenderer) {  // no buffer for its polygons: the picture as the game would have drawn it
      UploadUnder(src, lut);
      DrawTexture(g_underTex, Blend::None, h.biHeight < 0, v, rc.bottom, g_dibW);
    } else {
      DrawTexture(g_dibTex, Blend::None, h.biHeight < 0, v, rc.bottom, g_dibW);
    }
    Capture(v, rc.bottom);
  }
  renderer::FrameShown();
  g.clearColor(clear[0], clear[1], clear[2], clear[3]);
  if (scissor) g.enable(GL_SCISSOR_TEST);
  ::SwapBuffers(glDc);  // the shim's own call, not the game's (no hook)
  BeginFrame();
  return true;
}

}  // namespace glpresent
