#pragma once
#include <string>

enum class Scaling { Fit, Stretch, Integer };

// Settings from game\flanker.ini (created with defaults on the first start).
struct Config {
  bool cdEmulate = true;  // [CD] Emulate: fake Flanker CD drive backed by game\cd
  bool windowed = true;   // [Display] Windowed: simulator in a normal window
  bool dpiAware = true;   // [Display] DpiAware: no blurry DPI scaling by Windows
  Scaling scaling = Scaling::Fit;  // [Display] Scaling: fit | stretch | integer
  bool linearFilter = false;       // [Display] Filter: nearest | linear
  bool fixMirroredText = true;     // [Display] FixMirroredText: OpenGL text bit order
  bool glNative = false;           // [Display] OpenGL: native | 640x480
  bool smoothShading = true;       // [Display] SmoothShading: F12 also has it in a game started without it
  std::string renderer = "high-res-smooth";  // [Display] Renderer: how a mission starts, F12 keeps its choice here; empty: as the mission is started
  bool allStyles = false;          // [Debug] AllStyles: F12 also has grey, wireframe, edges
  bool traceModels = false;        // [Debug] TraceModels: log the 3D models drawn, dump them to game\models
  bool replaceModels = false;      // [Debug] ReplaceModels: Flanker 2.5 models from game\models (tried, not used)
  bool traceDriver = false;        // [Debug] TraceDriver: log the render driver calls (phase 7)
  int subPixel = 4;                // [Display] SubPixel: the high-res renderers project the 3D scene this many times finer, 1..8
  bool finePositions = true;       // [Display] FinePositions: the high-res renderers place the 3D world before the camera more precisely
  std::string font = "Consolas";   // [Display] Font: letters of the high-res renderers, empty: the game's
  bool smoothCockpit = true;       // [Display] SmoothCockpit: its edges in the high-res renderers
  bool widescreen = true;          // [Display] Widescreen: the high-res renderers fill a wide window
  int frameRate = 60;              // [Display] FrameRate: pictures per second, 0: the game's own 32
  int antialiasing = 4;            // [Display] Antialiasing: 0, 2, 4, 8 (MSAA, OpenGL native only)

  std::string captureFolder;       // [Capture] Folder: for screenshots (PrtScn), empty: Pictures\Flanker

  // [Joystick] keys the simulator gets for the hat and the buttons (key names,
  // see joystick.cpp); empty: nothing. Index: config::kJoyInputs.
  std::string joyKeys[20];

  // [Window] last placement of the simulator window (client size in pixels);
  // written by the shim when the simulator closes. width 0 = not saved yet.
  int winX = 0, winY = 0, winWidth = 0, winHeight = 0;
  bool winMaximized = false, winFullscreen = false;
};

namespace config {

// The [Joystick] keys, in the order of Config::joyKeys.
extern const char* const kJoyInputs[20];

Config Load(const std::string& iniPath);
void SaveWindow(const std::string& iniPath, const Config& c);
void SaveRenderer(const std::string& iniPath, const char* name);

}  // namespace config
