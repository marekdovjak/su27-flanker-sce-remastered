#pragma once

// How many pictures per second the simulator draws.
//
// Before each picture the game waits (FUN_00436750) until it is due: 31 ms after
// the last one, i.e. 32 per second. If it is late, it goes over to 39, 47, ... ms
// and back after a while. The simulation does not depend on that: it runs in
// steps of 1/16 s with 8 steps of the flight model in each, as many as the time
// that passed takes (FUN_004381d0).
//
// [Display] FrameRate: pictures per second, at most as many as the monitor shows;
// 0 leaves the game as it is.
namespace frame_rate {

void Init();

}  // namespace frame_rate
