#include "fine_space.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "config.h"
#include "log.h"
#include "shim.h"

namespace fine_space {
namespace {

// The transform FUN_00427220 prepares (offsets from its start):
//   +0x00 short r[9]   model to camera, 0x4000 = 1 (x: r0 r3 r6, y: r1 r4 r7, z: r2 r5 r8)
//   +0x12 int t[3]     the model's origin relative to the camera, game units
//   +0x1E int          1: the projection is in the matrix (FUN_00427480), not for us
//   +0x24 camera*      its scale at +0x1A, +0x1C, +0x1E (0x4000 = 1)
//   +0x4A short m[9], int o[3]  what the vertex functions get: r and t times the scale,
//                      in units of 2^+0x69 game units
//   +0x68 byte         the model's shift: its vertices are in units of 2^this
//   +0x69 byte         the unit of camera space
//   +0x71, +0x75       its vertex functions for 2 and 3 coordinates
constexpr int kR = 0x00, kT = 0x12, kProjected = 0x1E, kCamera = 0x24, kMatrix = 0x4A, kShift = 0x68, kUnit = 0x69,
              kVertices3 = 0x75;
constexpr int kScale = 0x1A;  // in the camera

constexpr DWORD kCallTerrain = 0x42756B;  // in FUN_00427530: CALL 0x44ADD1 (out, matrix, vertices, count)
constexpr DWORD kTerrainVertices = 0x44ADD1;
constexpr DWORD kModelVertices = 0x450010;  // FUN_00450010(out, vertices, count), __thiscall: the transform
constexpr DWORD kGameVertices3 = 0x44B000;

// The game's clipping (0x410B6C) works in 16 bits with sums of two coordinates of
// two vertices, e.g. (z0 - x0) - (z1 - x1): with every coordinate below 8,000 that
// stays below 32,000. The game's own coarse coordinates were small enough; with
// 16,000 the runway's polygon under the camera overflowed (a wrong triangle).
constexpr double kLimit = 8000.0;
constexpr int kFinest = -4;  // 1/16 of the game's unit

// cdecl (out, matrix = transform + 0x4A, vertices, count): 4 shorts per vertex out
// (x, y, z, flags); returns in AH the flags all of them have.
using VerticesFn = int(__cdecl*)(short*, BYTE*, const short*, int);

bool g_active = false;
bool g_hooked = false;
std::vector<double> g_exact;

// The vertices in camera space, as the game's vertex function would compute
// them, but exactly and in the finest unit they fit in. dims: 2 (terrain, the
// third coordinate 0) or 3.
int Transform(short* out, BYTE* x, const short* v, int count, int dims) {
  const BYTE* camera = *reinterpret_cast<BYTE* const*>(x + kCamera);
  double scale[3], r[9], t[3];
  for (int i = 0; i < 3; ++i) scale[i] = *reinterpret_cast<const short*>(camera + kScale + 2 * i) / 16384.0;
  const double unitIn = std::ldexp(1.0 / 16384.0, x[kShift]);  // r * vertex -> game units
  for (int i = 0; i < 9; ++i) r[i] = *reinterpret_cast<const short*>(x + kR + 2 * i) * unitIn;
  for (int i = 0; i < 3; ++i) t[i] = *reinterpret_cast<const int*>(x + kT + 4 * i);
  g_exact.resize(size_t(count) * 3);
  double most = 0;
  for (int k = 0; k < count; ++k, v += dims) {
    const double a = v[0], b = v[1], c = dims == 3 ? v[2] : 0.0;
    for (int i = 0; i < 3; ++i) {
      const double e = (r[i] * a + r[i + 3] * b + r[i + 6] * c + t[i]) * scale[i];
      g_exact[size_t(k) * 3 + i] = e;
      most = std::fmax(most, std::fabs(e));
    }
  }
  // The finest unit they fit in, never coarser than the game's.
  int unit = kFinest;
  while (unit < x[kUnit] && most >= std::ldexp(kLimit, unit)) ++unit;
  const double toUnit = std::ldexp(1.0, -unit);
  int all = 0xFF00;
  for (int k = 0; k < count; ++k, out += 4) {
    short c[3];
    for (int i = 0; i < 3; ++i) {
      const double e = std::nearbyint(g_exact[size_t(k) * 3 + i] * toUnit);
      c[i] = short(std::fmax(-32768.0, std::fmin(32767.0, e)));
    }
    // As 0x44ADD1 / 0x44B000: behind, and outside of the view x = +-z, y = +-z.
    int flags = 0;
    if (c[2] <= 1) flags |= 0x10;
    if (c[2] <= c[0]) flags |= 0x2;
    if (c[2] <= c[1]) flags |= 0x8;
    if (short(-c[2]) >= c[0]) flags |= 0x1;
    if (short(-c[2]) >= c[1]) flags |= 0x4;
    out[0] = c[0];
    out[1] = c[1];
    out[2] = c[2];
    out[3] = short(flags);
    all |= flags;
    all &= (flags << 8) | 0xFF;
  }
  return all & 0xFFFF;
}

int __cdecl My_TerrainVertices(short* out, BYTE* matrix, const short* v, int count) {
  BYTE* x = matrix - kMatrix;
  if (!g_active || count <= 0 || *reinterpret_cast<int*>(x + kProjected) != 0)
    return reinterpret_cast<VerticesFn>(kTerrainVertices)(out, matrix, v, count);
  return Transform(out, x, v, count, 2);
}

int __fastcall My_ModelVertices(BYTE* x, void*, short* out, const short* v, int count) {
  const auto game = *reinterpret_cast<VerticesFn*>(x + kVertices3);
  if (!g_active || count <= 0 || *reinterpret_cast<int*>(x + kProjected) != 0 ||
      reinterpret_cast<DWORD>(game) != kGameVertices3)
    return game(out, x + kMatrix, v, count);
  return Transform(out, x, v, count, 3);
}

bool Write(DWORD at, const BYTE* bytes, size_t n) {
  DWORD old;
  if (!VirtualProtect(reinterpret_cast<void*>(at), n, PAGE_EXECUTE_READWRITE, &old)) return false;
  std::memcpy(reinterpret_cast<void*>(at), bytes, n);
  VirtualProtect(reinterpret_cast<void*>(at), n, old, &old);
  FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), n);
  return true;
}

// E8/E9 rel32 from `at` to `to`.
void Rel32(BYTE* code, DWORD at, BYTE op, const void* to) {
  code[0] = op;
  *reinterpret_cast<DWORD*>(code + 1) = reinterpret_cast<DWORD>(to) - (at + 5);
}

}  // namespace

void SetActive(bool on) { g_active = on && g_hooked; }
bool Available() { return g_hooked; }

void Init() {
  if (shim::program != shim::Program::Simulator || !shim::config.finePositions) return;
  BYTE call[5];
  Rel32(call, kCallTerrain, 0xE8, reinterpret_cast<const void*>(kTerrainVertices));
  constexpr BYTE kModelStart[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x04};  // push ebp; mov ebp,esp; sub esp,4
  if (std::memcmp(reinterpret_cast<void*>(kCallTerrain), call, sizeof(call)) != 0 ||
      std::memcmp(reinterpret_cast<void*>(kModelVertices), kModelStart, sizeof(kModelStart)) != 0) {
    LOG("fine positions: unexpected code at %#lx or %#lx, positions as the game has them", kCallTerrain,
        kModelVertices);
    return;
  }
  Rel32(call, kCallTerrain, 0xE8, reinterpret_cast<const void*>(&My_TerrainVertices));
  BYTE jump[5];
  Rel32(jump, kModelVertices, 0xE9, reinterpret_cast<const void*>(&My_ModelVertices));
  if (!Write(kCallTerrain, call, sizeof(call)) || !Write(kModelVertices, jump, sizeof(jump))) {
    LOG("fine positions: the code cannot be written");
    return;
  }
  g_hooked = true;
  LOG("fine positions: on");
}

}  // namespace fine_space
