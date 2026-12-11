#include "inject.h"

#include <winternl.h>

#include <cstring>
#include <vector>

namespace inject {
namespace {

using NtQueryInformationProcessFn = LONG(NTAPI*)(HANDLE, PROCESSINFOCLASS, PVOID, ULONG, PULONG);

bool Read(HANDLE p, DWORD addr, void* out, size_t size) {
  SIZE_T got = 0;
  return ReadProcessMemory(p, reinterpret_cast<LPCVOID>(static_cast<UINT_PTR>(addr)), out, size, &got) && got == size;
}

bool Write(HANDLE p, DWORD addr, const void* data, size_t size) {
  SIZE_T put = 0;
  return WriteProcessMemory(p, reinterpret_cast<LPVOID>(static_cast<UINT_PTR>(addr)), data, size, &put) && put == size;
}

// Base address of the main executable, from the target's PEB (PEB+8 on x86).
bool ImageBase(HANDLE p, DWORD* base) {
  auto query = reinterpret_cast<NtQueryInformationProcessFn>(
      GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationProcess"));
  if (!query) return false;
  PROCESS_BASIC_INFORMATION pbi{};
  if (query(p, ProcessBasicInformation, &pbi, sizeof(pbi), nullptr) != 0) return false;
  DWORD peb = static_cast<DWORD>(reinterpret_cast<UINT_PTR>(pbi.PebBaseAddress));
  return Read(p, peb + 8, base, sizeof(*base));
}

// Reserves memory above the image so the new import data is addressable by a
// positive RVA (as the loader expects), trying a few 64 KB steps.
DWORD AllocAbove(HANDLE p, DWORD base, DWORD imageSize, DWORD size) {
  DWORD addr = (base + imageSize + 0xFFFF) & ~0xFFFFu;
  for (int i = 0; i < 4096; ++i, addr += 0x10000) {
    void* m = VirtualAllocEx(p, reinterpret_cast<LPVOID>(static_cast<UINT_PTR>(addr)), size,
                             MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (m) return static_cast<DWORD>(reinterpret_cast<UINT_PTR>(m));
  }
  return 0;
}

}  // namespace

bool AddShimImport(HANDLE p, const char** error) {
  auto fail = [error](const char* why) {
    if (error) *error = why;
    return false;
  };

  DWORD base = 0;
  if (!ImageBase(p, &base)) return fail("cannot read the process PEB");

  IMAGE_DOS_HEADER dos{};
  if (!Read(p, base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) return fail("no MZ header");
  const DWORD ntAddr = base + dos.e_lfanew;
  IMAGE_NT_HEADERS32 nt{};
  if (!Read(p, ntAddr, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE ||
      nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
    return fail("not a 32-bit PE image");

  // Existing import descriptors (terminated by an all-zero entry).
  std::vector<IMAGE_IMPORT_DESCRIPTOR> imports;
  const IMAGE_DATA_DIRECTORY oldDir = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  for (DWORD a = base + oldDir.VirtualAddress; oldDir.VirtualAddress; a += sizeof(IMAGE_IMPORT_DESCRIPTOR)) {
    IMAGE_IMPORT_DESCRIPTOR d{};
    if (!Read(p, a, &d, sizeof(d))) return fail("cannot read the import table");
    if (d.Name == 0 && d.FirstThunk == 0) break;
    imports.push_back(d);
  }

  // New block: [descriptors..., shim, zero] [INT: ordinal 1, 0] [IAT: ordinal 1, 0] [name]
  const DWORD descBytes = static_cast<DWORD>((imports.size() + 2) * sizeof(IMAGE_IMPORT_DESCRIPTOR));
  const DWORD intOff = descBytes;
  const DWORD iatOff = intOff + 8;
  const DWORD nameOff = iatOff + 8;
  const DWORD total = nameOff + sizeof(kShimDll);

  const DWORD block = AllocAbove(p, base, nt.OptionalHeader.SizeOfImage, total);
  if (!block) return fail("cannot allocate memory in the process");
  const DWORD rva = block - base;

  std::vector<BYTE> buf(total, 0);
  IMAGE_IMPORT_DESCRIPTOR shim{};
  shim.OriginalFirstThunk = rva + intOff;
  shim.Name = rva + nameOff;
  shim.FirstThunk = rva + iatOff;
  // The shim goes last, so the game's own imports keep their original order.
  imports.push_back(shim);
  std::memcpy(buf.data(), imports.data(), imports.size() * sizeof(IMAGE_IMPORT_DESCRIPTOR));
  const DWORD byOrdinal1 = IMAGE_ORDINAL_FLAG32 | 1;
  std::memcpy(&buf[intOff], &byOrdinal1, 4);
  std::memcpy(&buf[iatOff], &byOrdinal1, 4);
  std::memcpy(&buf[nameOff], kShimDll, sizeof(kShimDll));
  if (!Write(p, block, buf.data(), buf.size())) return fail("cannot write the new import table");

  // Point the header at the new table; drop bound imports (they would describe the old one).
  nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT] = {rva, descBytes};
  nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT] = {0, 0};
  DWORD oldProtect = 0;
  if (!VirtualProtectEx(p, reinterpret_cast<LPVOID>(static_cast<UINT_PTR>(ntAddr)), sizeof(nt), PAGE_READWRITE,
                        &oldProtect))
    return fail("cannot unprotect the PE header");
  const bool ok = Write(p, ntAddr, &nt, sizeof(nt));
  VirtualProtectEx(p, reinterpret_cast<LPVOID>(static_cast<UINT_PTR>(ntAddr)), sizeof(nt), oldProtect, &oldProtect);
  return ok ? true : fail("cannot write the PE header");
}

}  // namespace inject
