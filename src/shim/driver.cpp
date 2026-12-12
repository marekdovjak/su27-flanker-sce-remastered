#include "driver.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "log.h"
#include "shim.h"

namespace driver {
namespace {

constexpr DWORD kTable = 0x482D68;        // 24 x code*
constexpr DWORD kSetDriver = 0x43AF19;    // void __cdecl FUN_0043af19(short mode)
constexpr DWORD kModeVar = 0x465654;      // WORD: the mode; the engine chooses what to draw by it
constexpr int kPrologue = 6;              // push ebp; mov ebp,esp; sub esp,4
constexpr BYTE kExpected[kPrologue] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x04};

// Preliminary names (docs/fsim-renderer.md), index = (address - 0x482D68) / 4.
const char* const kNames[kSlots] = {
    "present",      "line",        "polyline",   "point",       "callStatic", "text",
    "thickLine",    "line2",       "marker",     "helper8C",    "shutdown",   "smoothPoly",
    "glyph",       "clipRect",    "setView",      "polygon",     "span",       "endListAC",
    "textBox",      "beginRecord", "image",      "endRecord",   "helperC0",   "beginListC4"};


int g_mode = 0;
int g_chosen = 0;
bool g_hasOpenGl = false;
bool g_trace = false;
void* g_override[kSlots] = {};
long g_frame = 0;
int g_detailFrames = 0;      // log every call while > 0
long g_counts[kSlots] = {};  // calls in the current frame
ULONGLONG g_lastSummary = 0;
ULONGLONG g_lastDetail = 0;  // one detailed frame every 10 s
long g_detailLines = 0;      // safety cap

using SetDriverFn = void(__cdecl*)(int);
SetDriverFn g_setDriverTrampoline = nullptr;

bool Readable(const void* p, size_t n) {
  MEMORY_BASIC_INFORMATION mbi;
  if (!p || !VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return false;
  if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
  return static_cast<const BYTE*>(p) + n <= static_cast<const BYTE*>(mbi.BaseAddress) + mbi.RegionSize;
}

std::string Points(int n, const short* pts) {
  std::string s;
  if (n <= 0 || n > 64 || !Readable(pts, size_t(n) * 4)) return " (?)";
  char b[32];
  for (int i = 0; i < n && i < 12; ++i) {
    std::snprintf(b, sizeof(b), " %d,%d", pts[i * 2], pts[i * 2 + 1]);
    s += b;
  }
  if (n > 12) s += " ...";
  return s;
}

std::string Text(const char* t, int len = -1) {
  if (!Readable(t, 1)) return "?";
  std::string s;
  for (int i = 0; (len < 0 || i < len) && i < 80 && Readable(t + i, 1) && t[i]; ++i)
    s += (t[i] >= 32 && t[i] < 127) ? t[i] : '.';
  return "'" + s + "'";
}

void Detail(int slot, const int* a, DWORD ret) {
  char head[96];
  std::snprintf(head, sizeof(head), "  drv %-11s from %06lx:", kNames[slot], ret);
  std::string extra;
  switch (slot) {
    case 15:  // polygon (n, short* xy)
      extra = " n=" + std::to_string(a[0]) + Points(a[0], reinterpret_cast<const short*>(a[1]));
      break;
    case 2:  // polyline (n, short* xy, color)
      extra = " n=" + std::to_string(a[0]) + " c=" + std::to_string(a[2]) +
              Points(a[0], reinterpret_cast<const short*>(a[1]));
      break;
    case 5:  // text (char*)
      extra = " " + Text(reinterpret_cast<const char*>(a[0]));
      break;
    case 18:  // textBox (x, y, char*, len)
      extra = " " + std::to_string(a[0]) + "," + std::to_string(a[1]) + " " +
              Text(reinterpret_cast<const char*>(a[2]), a[3]);
      break;
    default:
      break;
  }
  LOG("%s args %d %d %d %d %d (%#x %#x)%s", head, a[0], a[1], a[2], a[3], a[4], a[0], a[1], extra.c_str());
}

void EndFrame() {
  ++g_frame;
  const ULONGLONG now = GetTickCount64();
  if (g_detailFrames > 0 || now - g_lastSummary >= 5000) {
    g_lastSummary = now;
    std::string s;
    char b[48];
    for (int i = 0; i < kSlots; ++i)
      if (g_counts[i]) {
        std::snprintf(b, sizeof(b), " %s=%ld", kNames[i], g_counts[i]);
        s += b;
      }
    LOG("drv frame %ld (driver %d):%s", g_frame, g_mode, s.c_str());
  }
  memset(g_counts, 0, sizeof(g_counts));
  if (g_detailFrames > 0 && --g_detailFrames == 0) LOG("drv (detail off)");
  if (g_detailFrames == 0 && now - g_lastDetail >= 10000) {
    g_lastDetail = now;
    g_detailFrames = 1;
    LOG("drv (detail of the next frame, flags 0x47e2dc=%#x)", *reinterpret_cast<const unsigned short*>(0x47E2DC));
  }
}

}  // namespace

// The game's functions, and where each slot leads (override or the game's).
DWORD g_driverOrig[kSlots] = {};
DWORD g_driverTarget[kSlots] = {};  // named from inline assembly

// Called by the thunks: slot index and the caller's stack (return address,
// then the arguments). Must not change anything.
void __cdecl DriverCall(int slot, const DWORD* stack) {
  const DWORD ret = stack[0];
  const int* args = reinterpret_cast<const int*>(stack + 1);
  ++g_counts[slot];
  if (g_detailFrames > 0 && g_detailLines < 20000) {
    ++g_detailLines;
    Detail(slot, args, ret);
  }
  if (slot == 0) EndFrame();
}

// thunk N: push N; jmp common. common saves the registers, calls DriverCall,
// restores them, drops N and jumps to g_driverTarget[N] with the stack exactly as
// the game left it (cdecl: arguments are only on the stack).
__declspec(naked) static void ThunkCommon() {
  __asm {
    push ebp
    mov ebp, esp            ; [ebp+4] = slot, [ebp+8] = return address
    pushad
    pushfd
    lea eax, [ebp + 8]
    push eax
    push dword ptr [ebp + 4]
    call DriverCall
    add esp, 8
    popfd
    popad
    pop ebp
    pop eax                 ; slot (eax is free at a cdecl call)
    jmp dword ptr [g_driverTarget + eax * 4]
  }
}

#define THUNK(n) \
  __declspec(naked) static void Thunk##n() { __asm push n __asm jmp ThunkCommon }
THUNK(0) THUNK(1) THUNK(2) THUNK(3) THUNK(4) THUNK(5) THUNK(6) THUNK(7) THUNK(8) THUNK(9) THUNK(10)
THUNK(11) THUNK(12) THUNK(13) THUNK(14) THUNK(15) THUNK(16) THUNK(17) THUNK(18) THUNK(19) THUNK(20)
THUNK(21) THUNK(22) THUNK(23)
#undef THUNK

namespace {

void (*const kThunks[kSlots])() = {Thunk0,  Thunk1,  Thunk2,  Thunk3,  Thunk4,  Thunk5,  Thunk6,  Thunk7,
                                   Thunk8,  Thunk9,  Thunk10, Thunk11, Thunk12, Thunk13, Thunk14, Thunk15,
                                   Thunk16, Thunk17, Thunk18, Thunk19, Thunk20, Thunk21, Thunk22, Thunk23};

// Points table slot i at the thunk (trace) or straight at its target.
void Route(int i) {
  g_driverTarget[i] = g_override[i] ? reinterpret_cast<DWORD>(g_override[i]) : g_driverOrig[i];
  reinterpret_cast<DWORD*>(kTable)[i] = g_trace ? reinterpret_cast<DWORD>(kThunks[i]) : g_driverTarget[i];
}

// The map loader (FUN_0043d130) cuts polygons into convex ones only if the mode
// is not 1 now, when it loads; OpenGL needs that, the software driver does not
// mind. The map must not depend on which one is on at that moment.
void AlwaysConvex() {
  constexpr BYTE kCompare[] = {0x66, 0x83, 0x3D, 0x54, 0x56, 0x46, 0x00, 0x01};  // cmp word ptr [kModeVar], 1
  auto* code = reinterpret_cast<BYTE*>(0x43D1AF);
  if (memcmp(code, kCompare, sizeof(kCompare)) != 0) {
    LOG("drv: unexpected code at 0x43D1AF");
    return;
  }
  DWORD old;
  if (!VirtualProtect(code, sizeof(kCompare), PAGE_EXECUTE_READWRITE, &old)) {
    LOG("drv: 0x43D1AF cannot be written (error %lu)", GetLastError());
    return;
  }
  code[sizeof(kCompare) - 1] = 0x7F;  // a mode that does not exist
  VirtualProtect(code, sizeof(kCompare), old, &old);
  FlushInstructionCache(GetCurrentProcess(), code, sizeof(kCompare));
}

void __cdecl My_SetDriver(int mode) {
  if (!g_chosen) {  // the simulator starts (FUN_0041ca30): it initializes the driver afterwards
    g_chosen = static_cast<short>(mode);
    if (g_chosen == 1 && shim::config.smoothShading) {
      mode = 8;
      *reinterpret_cast<WORD*>(kModeVar) = 8;
      LOG("drv: started with the OpenGL driver as well");
    }
    g_hasOpenGl = static_cast<short>(mode) == 8;
    if (g_hasOpenGl) AlwaysConvex();
  }
  g_setDriverTrampoline(mode);
  auto* table = reinterpret_cast<DWORD*>(kTable);
  std::string list;
  char b[24];
  for (int i = 0; i < kSlots; ++i) {
    g_driverOrig[i] = table[i];
    Route(i);
    std::snprintf(b, sizeof(b), " %06lx", g_driverOrig[i]);
    list += b;
  }
  const short m = static_cast<short>(mode);
  if (g_trace || m != g_mode) LOG("drv driver %d -> %d (frame %ld), functions:%s", g_mode, m, g_frame, list.c_str());
  g_mode = m;
  g_detailFrames = g_trace ? 2 : 0;
}

}  // namespace

void SetOverride(int slot, void* fn) {
  if (slot < 0 || slot >= kSlots) return;
  g_override[slot] = fn;
  if (g_mode) Route(slot);
}

void* Original(int slot) { return reinterpret_cast<void*>(g_driverOrig[slot]); }

int Mode() { return g_mode; }
bool HasOpenGl() { return g_hasOpenGl; }
int Chosen() { return g_chosen; }

void Select(int mode) {
  if (!g_hasOpenGl) return;
  *reinterpret_cast<WORD*>(kModeVar) = static_cast<WORD>(mode);
  if (mode != g_mode) My_SetDriver(mode);
}

void Init() {
  if (shim::program != shim::Program::Simulator) return;
  g_trace = shim::config.traceDriver;
  auto* code = reinterpret_cast<BYTE*>(kSetDriver);
  if (memcmp(code, kExpected, kPrologue) != 0) {
    LOG("drv: unexpected code at 0x43AF19, driver trace off");
    return;
  }
  // trampoline: the 6 prologue bytes, then jmp back to 0x43AF1F
  auto* tramp = static_cast<BYTE*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  DWORD old;
  if (!tramp || !VirtualProtect(code, kPrologue, PAGE_EXECUTE_READWRITE, &old)) {
    LOG("drv: FUN_0043af19 cannot be hooked (error %lu), the game's drivers stay as they are", GetLastError());
    if (tramp) VirtualFree(tramp, 0, MEM_RELEASE);
    return;
  }
  memcpy(tramp, code, kPrologue);
  tramp[kPrologue] = 0xE9;
  *reinterpret_cast<DWORD*>(tramp + kPrologue + 1) =
      DWORD(kSetDriver + kPrologue) - DWORD(reinterpret_cast<DWORD>(tramp) + kPrologue + 5);
  g_setDriverTrampoline = reinterpret_cast<SetDriverFn>(tramp);

  code[0] = 0xE9;
  *reinterpret_cast<DWORD*>(code + 1) = reinterpret_cast<DWORD>(&My_SetDriver) - (kSetDriver + 5);
  code[5] = 0x90;
  VirtualProtect(code, kPrologue, old, &old);
  FlushInstructionCache(GetCurrentProcess(), code, kPrologue);
  LOG("drv: FUN_0043af19 hooked%s", g_trace ? ", driver trace on" : "");
}

}  // namespace driver
