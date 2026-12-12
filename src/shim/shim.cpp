// flanker_shim.dll: loaded into SU27.EXE and FSIM.LBB as an extra import (see
// src/common/inject.cpp). On load it hooks the game's Windows API imports.
#include <windows.h>

#include <cstdio>
#include <cstring>

#include "shim.h"

#include "capture.h"
#include "cdrom.h"
#include "driver.h"
#include "editor_map.h"
#include "fine_space.h"
#include "frame_rate.h"
#include "joystick.h"
#include "renderer.h"
#include "hooks.h"
#include "log.h"
#include "models.h"
#include "version.h"
#include "window.h"

#define SHIM_VERSION FLANKER_VERSION_STRING

namespace shim {
Program program = Program::Other;
std::string gameDir;
Config config;
}  // namespace shim

// Ordinal 1: the import entry added by the launcher points here. The function
// is never called; it only has to exist for the loader.
extern "C" void ShimAttach() {}

namespace {

std::string ModuleDir(HMODULE m) {
  char p[MAX_PATH];
  DWORD n = GetModuleFileNameA(m, p, MAX_PATH);
  std::string s(p, n);
  return s.substr(0, s.find_last_of("\\/") + 1);
}

// Is this the simulator the shim is made for (Su-27 Flanker SCE 1.5, FSIM.LBB
// with SHA-256 bb4725ce...)? Its code and data are changed at fixed addresses,
// which mean something else in another version (the CD has 1.1 and 1.2 too).
bool KnownSimulator() {
  const auto* base = reinterpret_cast<const BYTE*>(GetModuleHandleA(nullptr));
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(
      base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
  return nt->FileHeader.TimeDateStamp == 0x33969070 && nt->OptionalHeader.SizeOfImage == 0x12A000;
}

void Start(HMODULE self) {
  char exe[MAX_PATH];
  GetModuleFileNameA(nullptr, exe, MAX_PATH);
  char* slash = std::strrchr(exe, '\\');
  const char* file = slash ? slash + 1 : exe;

  // shim_<exe name without extension>.log next to the executable
  char base[MAX_PATH];
  std::snprintf(base, sizeof(base), "%s", file);
  if (char* dot = std::strrchr(base, '.')) *dot = 0;
  char path[MAX_PATH];
  std::snprintf(path, sizeof(path), "%.*sshim_%s.log", int(slash ? slash + 1 - exe : 0), exe, base);

  slog::Init(path);
  LOG("flanker_shim %s in %s (pid %lu)", SHIM_VERSION, exe, GetCurrentProcessId());
  char cwd[MAX_PATH] = "";
  GetCurrentDirectoryA(MAX_PATH, cwd);
  LOG("command line: %s", GetCommandLineA());
  LOG("current directory: %s", cwd);

  DEVMODEA dm{};
  dm.dmSize = sizeof(dm);
  if (EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &dm))
    LOG("desktop: %lux%lu %lu bpp %lu Hz", dm.dmPelsWidth, dm.dmPelsHeight, dm.dmBitsPerPel, dm.dmDisplayFrequency);

  if (_stricmp(file, "SU27.EXE") == 0) shim::program = shim::Program::Editor;
  else if (_stricmp(file, "FSIM.LBB") == 0) shim::program = shim::Program::Simulator;
  shim::gameDir = ModuleDir(self);
  shim::config = config::Load(shim::gameDir + "flanker.ini");
  LOG("settings: %sflanker.ini  CD.Emulate=%d Display.Windowed=%d Display.DpiAware=%d window=%dx%d at %d,%d%s%s",
      shim::gameDir.c_str(), shim::config.cdEmulate, shim::config.windowed, shim::config.dpiAware,
      shim::config.winWidth, shim::config.winHeight, shim::config.winX, shim::config.winY,
      shim::config.winMaximized ? " maximized" : "", shim::config.winFullscreen ? " fullscreen" : "");

  if (shim::program == shim::Program::Editor) {
    cdrom::Init();
    // The map's fields and functions are at fixed addresses of SCE 1.5's editor.
    if (editor_map::KnownEditor()) editor_map::Init();
    else LOG("unexpected SU27.EXE, not the one of Su-27 Flanker SCE 1.5: its map keeps only its own controls");
  }
  if (shim::program == shim::Program::Simulator) window::Init();

  // Another simulator: its code and data are left alone. The fixes that only use
  // Windows and OpenGL calls (window, sound, screenshots) stay.
  const bool known = shim::program != shim::Program::Simulator || KnownSimulator();
  if (!known) LOG("unexpected FSIM.LBB, not the one of Su-27 Flanker SCE 1.5: its code and data are left as they are");
  if (known) {
    driver::Init();
    renderer::Init();
    frame_rate::Init();
  }
  joystick::Init(known);
  if (shim::program == shim::Program::Simulator) capture::Init();
  if (known && shim::program == shim::Program::Simulator) {
    fine_space::Init();
    models::Init();
  }
  hooks::Install(GetModuleHandleA(nullptr));
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(inst);
    Start(inst);
  } else if (reason == DLL_PROCESS_DETACH) {
    hooks::LogSummary();
    LOG("process exit%s", reserved ? "" : " (FreeLibrary)");
    slog::Close();
  }
  return TRUE;
}
