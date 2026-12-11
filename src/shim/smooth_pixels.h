#pragma once

// A shader that enlarges a small picture with smooth edges in place of steps:
// the cockpit of the high-res renderers, which the game has only in 640x480.
namespace smooth_pixels {

// GLSL 1.20, texture coordinates as in the fixed pipeline. Uniforms: picture
// (the texture unit), size (of the picture, pixels), scale (pixels of the
// window per pixel of the picture). The picture's transparent pixels must be
// black; the result is premultiplied with its alpha. It depends on the pixels up
// to kReach away.
//
// How: an edge that is not quite level (or upright) is a staircase in the
// picture. Each of its stairs is replaced by a slope from the middle of the
// step at one end to the middle of the step at the other one. These slopes join
// to a straight line. An end without a step, or with one of more than a pixel
// (a corner), stays as it is. Neighbours of nearly the same colour are no edge:
// they blend into each other.
extern const char kFragment[];
constexpr int kReach = 32;

}  // namespace smooth_pixels
