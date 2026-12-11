#include "smooth_pixels.h"

namespace smooth_pixels {

const char kFragment[] = R"(#version 120
uniform sampler2D picture;
uniform vec2 size;
uniform vec2 scale;

vec4 at(vec2 pixel) { return texture2D(picture, (pixel + 0.5) / size); }
float diff(vec4 a, vec4 b) { return dot(abs(a - b), vec4(0.299, 0.587, 0.114, 1.0)); }

// Is the pixel rather a than b?
bool rather(vec4 pixel, vec4 a, vec4 b) { return diff(pixel, a) < diff(pixel, b); }

// The pixel (its colour) blended with those around the place that look much like
// it: shades, not edges.
vec4 blended(vec4 pixel, vec2 place) {
  vec2 p = floor(place - 0.5), part = place - 0.5 - p;
  vec4 sum = vec4(0.0);
  float weights = 0.0;
  for (int i = 0; i <= 1; ++i)
    for (int j = 0; j <= 1; ++j) {
      vec2 o = vec2(float(i), float(j));
      vec4 c = at(p + o);
      vec2 w = mix(1.0 - part, part, o);
      float weight = w.x * w.y * (1.0 - smoothstep(0.06, 0.16, diff(c, pixel)));
      sum += weight * c;
      weights += weight;
    }
  return weights > 0.001 ? sum / weights : pixel;
}

// Follows the edge between e (at p) and n (at p + over) in the direction along.
// x: how many more pixels it goes on. y: if there is a step of one pixel into
// the side of e, how many the edge goes on behind it, else 0.
vec2 follow(vec4 e, vec4 n, vec2 p, vec2 along, vec2 over) {
  for (int k = 1; k <= 20; ++k) {
    vec2 q = p + float(k) * along;
    vec4 here = at(q), beyond = at(q + over);
    bool sameSide = rather(here, e, n);
    if (sameSide && rather(beyond, n, e)) continue;
    bool stair = !sameSide && 2.0 * diff(here, at(q - over)) > diff(e, n);
    if (stair && rather(beyond, e, n)) {
      // Two pixels of each, crosswise. The ones there are fewer of around are a
      // line, the others what is behind it; only the latter lose their corner.
      float more = 0.0;
      for (int i = -2; i <= 1; ++i)
        for (int j = -1; j <= 2; ++j) {
          vec4 c = at(q + float(i) * along + float(j) * over);
          more += sign(diff(c, n) - diff(c, e));
        }
      stair = more > 0.5;
    }
    float next = 0.0;
    if (stair)
      for (next = 1.0; next < 10.0; ++next) {
        vec2 r = q + next * along;
        if (rather(at(r), e, n) || rather(at(r - over), n, e)) break;
      }
    return vec2(float(k - 1), next);
  }
  return vec2(20.0, 0.0);
}

// colour with n, which lies over the edge of e (at p) in the direction over,
// where it reaches into e. x: the place in the pixel along the edge, y: from it.
vec4 smoothed(vec4 colour, vec4 e, vec4 n, vec2 p, vec2 along, vec2 over, float x, float y) {
  if (diff(e, n) < 0.06) return colour;
  vec2 a = follow(e, n, p, -along, over), b = follow(e, n, p, along, over);
  a.x += x;
  b.x += 1.0 - x;
  vec2 end = a.x < b.x ? a : b;
  // A long stair beside a short one is a corner, not a slope.
  float half_ = min(0.5 * (a.x + b.x), end.y);
  if (end.x >= half_) return colour;
  float pixels = (0.5 - 0.5 * end.x / half_ - y) * min(scale.x, scale.y) / sqrt(1.0 + 0.25 / (half_ * half_));
  return mix(colour, blended(n, gl_TexCoord[0].xy * size), clamp(pixels + 0.5, 0.0, 1.0));
}

void main() {
  vec2 place = gl_TexCoord[0].xy * size;
  vec2 p = floor(place), inside = place - p;
  vec2 side = vec2(inside.x < 0.5 ? -1.0 : 1.0, inside.y < 0.5 ? -1.0 : 1.0);
  vec4 e = at(p), besideX = at(p + vec2(side.x, 0.0)), besideY = at(p + vec2(0.0, side.y));
  if (e.a + besideX.a + besideY.a == 0.0) {
    gl_FragColor = vec4(0.0);
    return;
  }
  vec4 colour = blended(e, place);
  vec2 far = 0.5 - abs(inside - 0.5);  // from the nearer edges
  colour = smoothed(colour, e, besideY, p, vec2(1.0, 0.0), vec2(0.0, side.y), inside.x, far.y);
  colour = smoothed(colour, e, besideX, p, vec2(0.0, 1.0), vec2(side.x, 0.0), inside.y, far.x);
  gl_FragColor = colour;
}
)";

}  // namespace smooth_pixels
