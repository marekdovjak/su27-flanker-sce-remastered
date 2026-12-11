// Flanker.exe: starts the original SU27.EXE (mission editor) with the shim loaded.
// It must sit in the game folder, next to SU27.EXE and flanker_shim.dll.
// Command line arguments are passed on to SU27.EXE (e.g. a mission file).
//
// For testing: "Flanker.exe --fsim <arguments>" starts the simulator FSIM.LBB
// directly, the way the editor does, e.g.
//   Flanker.exe --fsim s0 d0 m"C:\...\game\mission\t_freef.mis"      (software)
//   Flanker.exe --fsim g s0 d0 m"C:\...\game\mission\t_freef.mis"    (Smooth Shading)
#include <windows.h>

#include <string>

#include "inject.h"

namespace {

std::wstring ExeDir() {
  wchar_t path[MAX_PATH];
  DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
  std::wstring s(path, n);
  return s.substr(0, s.find_last_of(L"\\/") + 1);
}

int Fail(const std::wstring& msg) {
  MessageBoxW(nullptr, msg.c_str(), L"Flanker launcher", MB_ICONERROR);
  return 1;
}

std::wstring Widen(const char* s) {
  std::wstring w;
  while (*s) w += static_cast<wchar_t>(*s++);
  return w;
}

// Everything after argv[0] of our own command line.
std::wstring PassThroughArgs() {
  const wchar_t* c = GetCommandLineW();
  if (*c == L'"') {
    ++c;
    while (*c && *c != L'"') ++c;
    if (*c) ++c;
  } else {
    while (*c && *c != L' ' && *c != L'\t') ++c;
  }
  while (*c == L' ' || *c == L'\t') ++c;
  return c;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  const std::wstring dir = ExeDir();
  std::wstring args = PassThroughArgs();
  std::wstring name = L"SU27.EXE";
  if (args.rfind(L"--fsim", 0) == 0) {
    name = L"FSIM.LBB";
    args = args.substr(6);
    while (!args.empty() && args[0] == L' ') args.erase(0, 1);
  }
  const std::wstring exe = dir + name;
  const std::wstring shim = dir + Widen(inject::kShimDll);

  if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES)
    return Fail(name + L" not found next to Flanker.exe:\n" + dir);
  if (GetFileAttributesW(shim.c_str()) == INVALID_FILE_ATTRIBUTES)
    return Fail(L"flanker_shim.dll not found next to Flanker.exe:\n" + dir);

  // The editor starts the simulator as "fsim.lbb <args>"; keep the same argv[0].
  std::wstring cmd = name == L"SU27.EXE" ? L"\"" + exe + L"\"" : L"fsim.lbb";
  if (!args.empty()) cmd += L" " + args;

  STARTUPINFOW si{sizeof(si)};
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, dir.c_str(), &si,
                      &pi))
    return Fail(L"Cannot start " + name + L" (error " + std::to_wstring(GetLastError()) + L").");

  const char* why = nullptr;
  if (!inject::AddShimImport(pi.hProcess, &why)) {
    TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return Fail(L"Cannot load the shim into " + name + L": " + Widen(why));
  }

  ResumeThread(pi.hThread);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return 0;
}
