#include "config.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace config {
namespace {

constexpr char kDefaultIni[] =
    "; Su-27 Flanker SCE for Windows 11 - settings of flanker_shim.dll\r\n"
    "; 1 = on, 0 = off. Changes apply at the next start of the game.\r\n"
    "\r\n"
    "[CD]\r\n"
    "; Pretend the Flanker CD is in a drive; its files are read from game\\cd.\r\n"
    "Emulate=1\r\n"
    "\r\n"
    "[Display]\r\n"
    "; Simulator in a normal, resizable window instead of a black full-screen backdrop.\r\n"
    "; In the window: Alt+Enter switches to borderless full screen and back.\r\n"
    "; 0 = the original full screen, with only the original renderers (high-res needs the window).\r\n"
    "Windowed=1\r\n"
    "; Tell Windows the simulator handles display scaling, so the picture is not blurred.\r\n"
    "DpiAware=1\r\n"
    "; How the 640x480 picture fills the window:\r\n"
    ";   fit     = as large as possible, 4:3, black bars\r\n"
    ";   stretch = fill the whole window\r\n"
    ";   integer = only whole multiples (2x, 3x...), sharpest pixels\r\n"
    "Scaling=fit\r\n"
    "; nearest = sharp pixels, linear = smooth\r\n"
    "Filter=nearest\r\n"
    "; Smooth Shading: show the letters of on-screen text the right way round\r\n"
    "; (today's OpenGL drivers draw them mirrored; 0 = original behaviour).\r\n"
    "FixMirroredText=1\r\n"
    "; The original Smooth Shading (OpenGL) views:\r\n"
    ";   640x480 = original 640x480 picture, enlarged like the software mode\r\n"
    ";   native  = polygons drawn sharp at the window's resolution\r\n"
    "OpenGL=640x480\r\n"
    "; Edge smoothing at the window's resolution: 0 = off, 2, 4 or 8 samples.\r\n"
    "Antialiasing=4\r\n"
    "; How a mission starts: original-flat, high-res-flat, original-smooth, high-res-smooth;\r\n"
    "; empty = as the editor's Smooth Shading says. F12 changes it, and the choice is kept here.\r\n"
    "Renderer=high-res-smooth\r\n"
    "; F12 can switch to Smooth Shading even if the mission was started without it.\r\n"
    "SmoothShading=1\r\n"
    "; Letters in the high-res pictures: a font of Windows; empty = the game's own.\r\n"
    "Font=Consolas\r\n"
    "; The cockpit in the high-res pictures: 1 = smooth edges, 0 = the original's pixels.\r\n"
    "SmoothCockpit=1\r\n"
    "; The high-res pictures show more of the world left and right in a wide window; 0 = always 4:3.\r\n"
    "Widescreen=1\r\n"
    "; The high-res pictures place the 3D world this many times finer than the game's own\r\n"
    "; 640x480 pixels: distant objects and terrain are exact; 1 = as the original, up to 8.\r\n"
    "; Ctrl+F12 switches between this and 1 while flying.\r\n"
    "SubPixel=4\r\n"
    "; The high-res pictures place the 3D world before the camera more precisely: near ground and\r\n"
    "; objects move smoothly (taxiing); 0 = in the game's own steps. Ctrl+F12 switches it too.\r\n"
    "FinePositions=1\r\n"
    "; Pictures per second in the simulator, 32 to 250 (the original has 32); 0 = original.\r\n"
    "FrameRate=60\r\n"
    "\r\n"
    "[Capture]\r\n"
    "; Where PrtScn puts screenshots of the simulator; empty = Pictures\\Flanker.\r\n"
    "Folder=\r\n"
    "\r\n"
    "[Joystick]\r\n"
    "; Keys the simulator gets from the joystick's hat and buttons, as if pressed on the keyboard.\r\n"
    "; A key: A..Z, 0..9, F1..F12, Num0..Num9, NumPlus, NumMinus, NumMultiply, NumDivide, NumDot,\r\n"
    "; NumEnter, Space, Enter, Backspace, Tab, Esc, CapsLock, Up, Down, Left, Right, Home, End, PageUp,\r\n"
    "; PageDown, Insert, Delete or one of ` - = [ ] ; ' \\ , . /  (where they are on a US keyboard, as\r\n"
    "; in the game's manual, whatever the layout); Ctrl+ before it holds Ctrl. Empty = nothing.\r\n"
    "; The hat looks around as in 1996 (the keypad's 8 6 2 4) and repeats while held.\r\n"
    "HatUp=Num8\r\n"
    "HatRight=Num6\r\n"
    "HatDown=Num2\r\n"
    "HatLeft=Num4\r\n"
    "; Buttons 1 to 4 already do the game's own: fire (Space), weapon (Backspace), cannon (C),\r\n"
    "; air brake (B) - when the editor's joystick is on; a key here would come on top.\r\n"
    "Button1=\r\n"
    "Button2=\r\n"
    "Button3=\r\n"
    "Button4=\r\n"
    "; lock the radar on a target\r\n"
    "Button5=Tab\r\n"
    "; next target / waypoint\r\n"
    "Button6=`\r\n"
    "; chaff and flares\r\n"
    "Button7=Q\r\n"
    "; jammer (ECM)\r\n"
    "Button8=E\r\n"
    "; radar on/off\r\n"
    "Button9=I\r\n"
    "; optical sight (EOS) on/off\r\n"
    "Button10=O\r\n"
    "; landing gear\r\n"
    "Button11=G\r\n"
    "; flaps\r\n"
    "Button12=F\r\n"
    "; wheel brakes\r\n"
    "Button13=W\r\n"
    "; brake chute\r\n"
    "Button14=P\r\n"
    "; look straight ahead\r\n"
    "Button15=Num5\r\n"
    "; close air combat mode\r\n"
    "Button16=3\r\n"
    "\r\n"
    "[Window]\r\n"
    "; Last position and size of the simulator window, saved when the simulator closes.\r\n"
    "; Width/Height 0 = the largest whole multiple of 640x480 that fits, in the middle.\r\n"
    "X=0\r\n"
    "Y=0\r\n"
    "Width=0\r\n"
    "Height=0\r\n"
    "Maximized=0\r\n"
    "Fullscreen=0\r\n"
    "\r\n"
    "[Debug]\r\n"
    "; For development; all 0 for playing.\r\n"
    "; F12 also has grey, wireframe and flat with edges.\r\n"
    "AllStyles=0\r\n"
    "; Log what the game draws into shim_FSIM.log (large).\r\n"
    "TraceDriver=0\r\n"
    "; Log the 3D models the game draws and write them to models\\dump.\r\n"
    "TraceModels=0\r\n"
    "; Models from models\\<name>\\replace.ini in place of the game's (an experiment).\r\n"
    "ReplaceModels=0\r\n";

// Every key with its default: added to a file that lacks it (made by an older
// version), so that the file always shows all settings.
struct Key {
  const char* section;
  const char* key;
  const char* value;
};
constexpr Key kKeys[] = {
    {"CD", "Emulate", "1"},
    {"Display", "Windowed", "1"},
    {"Display", "DpiAware", "1"},
    {"Display", "Scaling", "fit"},
    {"Display", "Filter", "nearest"},
    {"Display", "FixMirroredText", "1"},
    {"Display", "OpenGL", "640x480"},
    {"Display", "Antialiasing", "4"},
    {"Display", "Renderer", "high-res-smooth"},
    {"Display", "SmoothShading", "1"},
    {"Display", "Font", "Consolas"},
    {"Display", "SmoothCockpit", "1"},
    {"Display", "Widescreen", "1"},
    {"Display", "SubPixel", "4"},
    {"Display", "FinePositions", "1"},
    {"Display", "FrameRate", "60"},
    {"Capture", "Folder", ""},
    {"Joystick", "HatUp", "Num8"},
    {"Joystick", "HatRight", "Num6"},
    {"Joystick", "HatDown", "Num2"},
    {"Joystick", "HatLeft", "Num4"},
    {"Joystick", "Button1", ""},
    {"Joystick", "Button2", ""},
    {"Joystick", "Button3", ""},
    {"Joystick", "Button4", ""},
    {"Joystick", "Button5", "Tab"},
    {"Joystick", "Button6", "`"},
    {"Joystick", "Button7", "Q"},
    {"Joystick", "Button8", "E"},
    {"Joystick", "Button9", "I"},
    {"Joystick", "Button10", "O"},
    {"Joystick", "Button11", "G"},
    {"Joystick", "Button12", "F"},
    {"Joystick", "Button13", "W"},
    {"Joystick", "Button14", "P"},
    {"Joystick", "Button15", "Num5"},
    {"Joystick", "Button16", "3"},
    {"Window", "X", "0"},
    {"Window", "Y", "0"},
    {"Window", "Width", "0"},
    {"Window", "Height", "0"},
    {"Window", "Maximized", "0"},
    {"Window", "Fullscreen", "0"},
    {"Debug", "AllStyles", "0"},
    {"Debug", "TraceDriver", "0"},
    {"Debug", "TraceModels", "0"},
    {"Debug", "ReplaceModels", "0"},
};

bool GetBool(const std::string& ini, const char* section, const char* key, bool def) {
  return GetPrivateProfileIntA(section, key, def ? 1 : 0, ini.c_str()) != 0;
}

int GetInt(const std::string& ini, const char* section, const char* key, int def) {
  return static_cast<int>(GetPrivateProfileIntA(section, key, def, ini.c_str()));
}

std::string GetStr(const std::string& ini, const char* section, const char* key, const char* def) {
  char buf[MAX_PATH];
  GetPrivateProfileStringA(section, key, def, buf, sizeof(buf), ini.c_str());
  return buf;
}

void SetInt(const std::string& ini, const char* section, const char* key, int value) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%d", value);
  WritePrivateProfileStringA(section, key, buf, ini.c_str());
}

}  // namespace

const char* const kJoyInputs[20] = {"Button1",  "Button2",  "Button3",  "Button4",  "Button5", "Button6",  "Button7",
                                    "Button8",  "Button9",  "Button10", "Button11", "Button12", "Button13", "Button14",
                                    "Button15", "Button16", "HatUp",    "HatRight", "HatDown",  "HatLeft"};

Config Load(const std::string& iniPath) {
  if (GetFileAttributesA(iniPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
    if (FILE* f = std::fopen(iniPath.c_str(), "wb")) {
      std::fwrite(kDefaultIni, 1, sizeof(kDefaultIni) - 1, f);
      std::fclose(f);
    }
  }
  // A file of an older version: add the keys it lacks, with their defaults.
  constexpr char kMissing[] = "\x01";
  for (const Key& k : kKeys)
    if (GetStr(iniPath, k.section, k.key, kMissing) == kMissing)
      WritePrivateProfileStringA(k.section, k.key, k.value, iniPath.c_str());

  Config c;
  c.cdEmulate = GetBool(iniPath, "CD", "Emulate", c.cdEmulate);
  c.windowed = GetBool(iniPath, "Display", "Windowed", c.windowed);
  c.dpiAware = GetBool(iniPath, "Display", "DpiAware", c.dpiAware);

  const std::string scaling = GetStr(iniPath, "Display", "Scaling", "fit");
  if (_stricmp(scaling.c_str(), "stretch") == 0) c.scaling = Scaling::Stretch;
  else if (_stricmp(scaling.c_str(), "integer") == 0) c.scaling = Scaling::Integer;
  c.linearFilter = _stricmp(GetStr(iniPath, "Display", "Filter", "nearest").c_str(), "linear") == 0;
  c.fixMirroredText = GetBool(iniPath, "Display", "FixMirroredText", c.fixMirroredText);
  c.glNative = _stricmp(GetStr(iniPath, "Display", "OpenGL", "640x480").c_str(), "native") == 0;
  c.smoothShading = GetBool(iniPath, "Display", "SmoothShading", c.smoothShading);
  c.renderer = GetStr(iniPath, "Display", "Renderer", "high-res-smooth");
  c.allStyles = GetBool(iniPath, "Debug", "AllStyles", c.allStyles);
  c.font = GetStr(iniPath, "Display", "Font", c.font.c_str());
  c.smoothCockpit = GetBool(iniPath, "Display", "SmoothCockpit", c.smoothCockpit);
  c.widescreen = GetBool(iniPath, "Display", "Widescreen", c.widescreen);
  c.frameRate = GetInt(iniPath, "Display", "FrameRate", c.frameRate);
  c.antialiasing = GetInt(iniPath, "Display", "Antialiasing", c.antialiasing);
  c.captureFolder = GetStr(iniPath, "Capture", "Folder", "");
  for (int i = 0; i < 20; ++i) c.joyKeys[i] = GetStr(iniPath, "Joystick", kJoyInputs[i], "");
  c.traceModels = GetBool(iniPath, "Debug", "TraceModels", false);
  c.replaceModels = GetBool(iniPath, "Debug", "ReplaceModels", false);
  c.traceDriver = GetBool(iniPath, "Debug", "TraceDriver", false);
  c.subPixel = std::clamp(GetInt(iniPath, "Display", "SubPixel", c.subPixel), 1, 8);
  c.finePositions = GetBool(iniPath, "Display", "FinePositions", c.finePositions);

  c.winX = GetInt(iniPath, "Window", "X", 0);
  c.winY = GetInt(iniPath, "Window", "Y", 0);
  c.winWidth = GetInt(iniPath, "Window", "Width", 0);
  c.winHeight = GetInt(iniPath, "Window", "Height", 0);
  c.winMaximized = GetBool(iniPath, "Window", "Maximized", false);
  c.winFullscreen = GetBool(iniPath, "Window", "Fullscreen", false);
  return c;
}

void SaveWindow(const std::string& iniPath, const Config& c) {
  SetInt(iniPath, "Window", "X", c.winX);
  SetInt(iniPath, "Window", "Y", c.winY);
  SetInt(iniPath, "Window", "Width", c.winWidth);
  SetInt(iniPath, "Window", "Height", c.winHeight);
  SetInt(iniPath, "Window", "Maximized", c.winMaximized ? 1 : 0);
  SetInt(iniPath, "Window", "Fullscreen", c.winFullscreen ? 1 : 0);
}

void SaveRenderer(const std::string& iniPath, const char* name) {
  WritePrivateProfileStringA("Display", "Renderer", name, iniPath.c_str());
}

}  // namespace config
