#include "log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace slog {
namespace {

HANDLE g_file = INVALID_HANDLE_VALUE;
CRITICAL_SECTION g_lock;
LARGE_INTEGER g_start, g_freq;

}  // namespace

void Init(const char* path) {
  InitializeCriticalSection(&g_lock);
  QueryPerformanceFrequency(&g_freq);
  QueryPerformanceCounter(&g_start);
  // Keep the log of the previous run as <name>.prev.log.
  char prev[MAX_PATH];
  std::snprintf(prev, sizeof(prev), "%s", path);
  if (char* dot = std::strrchr(prev, '.')) std::snprintf(dot, sizeof(prev) - (dot - prev), ".prev.log");
  MoveFileExA(path, prev, MOVEFILE_REPLACE_EXISTING);
  g_file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (g_file == INVALID_HANDLE_VALUE) {
    // Another copy of the program still holds the log: <name>.<pid>.log
    char own[MAX_PATH];
    std::snprintf(own, sizeof(own), "%s", path);
    if (char* dot = std::strrchr(own, '.'))
      std::snprintf(dot, sizeof(own) - (dot - own), ".%lu.log", GetCurrentProcessId());
    g_file = CreateFileA(own, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  }
}

void Close() {
  if (g_file == INVALID_HANDLE_VALUE) return;
  EnterCriticalSection(&g_lock);
  CloseHandle(g_file);
  g_file = INVALID_HANDLE_VALUE;
  LeaveCriticalSection(&g_lock);
}

void Write(const char* fmt, ...) {
  if (g_file == INVALID_HANDLE_VALUE) return;
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  const double t = double(now.QuadPart - g_start.QuadPart) / double(g_freq.QuadPart);

  char buf[2048];
  int n = std::snprintf(buf, sizeof(buf), "[%9.3f] T%05lu ", t, GetCurrentThreadId());
  va_list ap;
  va_start(ap, fmt);
  int m = std::vsnprintf(buf + n, sizeof(buf) - n - 2, fmt, ap);
  va_end(ap);
  n = (m < 0 || n + m > int(sizeof(buf)) - 3) ? int(sizeof(buf)) - 3 : n + m;
  buf[n++] = '\r';
  buf[n++] = '\n';

  EnterCriticalSection(&g_lock);
  if (g_file != INVALID_HANDLE_VALUE) {
    DWORD w;
    WriteFile(g_file, buf, DWORD(n), &w, nullptr);
  }
  LeaveCriticalSection(&g_lock);
}

}  // namespace slog
