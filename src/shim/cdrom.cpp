#include "cdrom.h"

#include <cctype>
#include <cstring>

#include "log.h"
#include "shim.h"

namespace cdrom {
namespace {

char g_letter = 0;   // upper case, 0 = not active
std::string g_root;  // <game>\cd\  (stands for "<letter>:\")

bool IsFakeDrive(const char* p) {
  return g_letter && p && std::toupper(static_cast<unsigned char>(p[0])) == g_letter && p[1] == ':' &&
         (p[2] == '\\' || p[2] == '/' || p[2] == 0);
}

void Copy(LPSTR dst, DWORD size, const char* src) {
  if (dst && size) {
    std::strncpy(dst, src, size - 1);
    dst[size - 1] = 0;
  }
}

}  // namespace

void Init() {
  if (!shim::config.cdEmulate) {
    LOG("cd: emulation off ([CD] Emulate=0)");
    return;
  }
  g_root = shim::gameDir + "cd\\";
  if (GetFileAttributesA((g_root + "su27\\cd").c_str()) == INVALID_FILE_ATTRIBUTES) {
    LOG("cd: emulation off, %ssu27\\cd is missing (run tools/install.py)", g_root.c_str());
    return;
  }
  // The highest free letter: the editor scans from c: upwards, so a real Flanker
  // disc (mounted ISO) would still be found first, and a new drive is unlikely
  // to take this letter while the game runs.
  const DWORD used = GetLogicalDrives();
  for (char c = 'Z'; c >= 'D'; --c) {
    if (!(used & (1u << (c - 'A')))) {
      g_letter = c;
      break;
    }
  }
  if (g_letter)
    LOG("cd: emulated Flanker CD as %c: -> %s", g_letter, g_root.c_str());
  else
    LOG("cd: emulation off, no free drive letter");
}

bool Active() { return g_letter != 0; }

bool FakeVolume(LPCSTR root, LPSTR name, DWORD nameSize, LPDWORD serial, LPDWORD maxLen, LPDWORD flags, LPSTR fs,
                DWORD fsSize) {
  if (!IsFakeDrive(root)) return false;
  Copy(name, nameSize, "Flanker");
  Copy(fs, fsSize, "CDFS");
  if (serial) *serial = 0x19971001;
  if (maxLen) *maxLen = 110;
  if (flags) *flags = FILE_READ_ONLY_VOLUME | FILE_CASE_PRESERVED_NAMES;
  return true;
}

bool Redirect(LPCSTR path, std::string& out) {
  if (!IsFakeDrive(path)) return false;
  const char* rest = path + 2;
  while (*rest == '\\' || *rest == '/') ++rest;
  out = g_root + rest;
  return true;
}

bool RedirectInText(LPCSTR text, std::string& out) {
  if (!g_letter || !text) return false;
  bool changed = false;
  std::string s;
  for (const char* p = text; *p;) {
    const bool boundary = p == text || !std::isalnum(static_cast<unsigned char>(p[-1]));
    if (boundary && IsFakeDrive(p) && p[2]) {
      s += g_root;
      p += 3;
      changed = true;
    } else {
      s += *p++;
    }
  }
  if (changed) out = s;
  return changed;
}

}  // namespace cdrom
