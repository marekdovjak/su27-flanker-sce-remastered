#include "iat.h"

#include <cstring>

namespace iat {

int Hook(HMODULE module, const char* dll, const char* func, void* hook, void** original) {
  HMODULE target = GetModuleHandleA(dll);
  if (!target) return 0;
  void* real = reinterpret_cast<void*>(GetProcAddress(target, func));
  if (!real) return 0;
  if (original && !*original) *original = real;

  auto* base = reinterpret_cast<BYTE*>(module);
  auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
  const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if (!dir.VirtualAddress) return 0;

  int patched = 0;
  for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; ++d) {
    if (_stricmp(reinterpret_cast<const char*>(base + d->Name), dll) != 0) continue;
    // Match by address: the loader has already bound the IAT to the real functions.
    for (auto* slot = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->FirstThunk); slot->u1.Function; ++slot) {
      if (reinterpret_cast<void*>(slot->u1.Function) != real) continue;
      DWORD old;
      if (!VirtualProtect(&slot->u1.Function, sizeof(slot->u1.Function), PAGE_READWRITE, &old)) continue;
      slot->u1.Function = reinterpret_cast<ULONG_PTR>(hook);
      VirtualProtect(&slot->u1.Function, sizeof(slot->u1.Function), old, &old);
      ++patched;
    }
  }
  return patched;
}

}  // namespace iat
