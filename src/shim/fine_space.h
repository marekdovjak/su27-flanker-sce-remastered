#pragma once

// [Display] FinePositions: the 3D world placed before the camera more precisely.
//
// The game puts vertices into camera space as 16-bit numbers in units of
// 2^shift game units divided by the camera's scale (FUN_00427220 prepares the
// transform, 0x44ADD1 and 0x44B000 apply it). A terrain tile is up to kilometres
// wide, so its unit is coarse: the tile under the runway has 8 units / scale,
// 15 to 30 units of the game (25 to 50 cm), and the offset from the camera is
// rounded to that, so the runway moves in such steps while taxiing.
//
// In the high-res renderers the shim does this transformation itself for the
// terrain's polygons (the call in FUN_00427530) and for the models' vertices
// (FUN_00450010): exactly, from the unrounded offset (+0x12) and matrix, and
// in the finest unit in which that call's vertices still fit. The clipping and
// the projection after it compare x and y with z only, so each call may have
// its own unit.
namespace fine_space {

void Init();

// On while the high-res renderers draw the scene (renderer.cpp, My_Scene).
void SetActive(bool on);

// [Display] FinePositions is on and the game's code is as expected.
bool Available();

}  // namespace fine_space
