#include "frame_rate.h"

#include <windows.h>

#include <timeapi.h>

#include <algorithm>

#include "log.h"
#include "shim.h"

#pragma comment(lib, "winmm.lib")

namespace frame_rate {
namespace {

// What the game chooses from by how fast it manages to draw.
struct Level {
  int period;  // ms from one picture to the next
  int spare;   // back to the level before if more ms than this are left...
  int times;   // ...so many times in a row
};
constexpr DWORD kLevels = 0x462BB0;
constexpr int kCount = 18;

}  // namespace

void Init() {
  if (shim::program != shim::Program::Simulator || shim::config.frameRate <= 0) return;
  auto* levels = reinterpret_cast<Level*>(kLevels);
  if (levels[0].period != 31 || levels[1].period != 39) {
    LOG("frame rate: unexpected data at %#lx, left as it is", kLevels);
    return;
  }
  const int period = std::clamp(1000 / shim::config.frameRate, 4, 31);
  // The same one in all of them: a late picture does not slow the next ones
  // down, the simulation just takes a longer step.
  for (int i = 0; i < kCount; ++i) levels[i].period = period;
  timeBeginPeriod(1);  // else Sleep and timeGetTime go by 15.6 ms
  LOG("frame rate: a picture every %d ms", period);
}

}  // namespace frame_rate
