#pragma once

#include <cstdint>
#include <vector>

// Small one-colour pictures of the game (HUD symbols, letters) as shapes that
// can be drawn sharp at any size.
namespace glyph {

// bits: h rows of stride bytes, the lowest bit of a byte is the leftmost pixel.
// Triangles, x and y of each corner; pixel centres are whole numbers, the top
// left one is 0, 0, y goes down. The result stays valid until the next call.
const std::vector<float>& Triangles(const uint8_t* bits, int stride, int w, int h);

// The same for a letter: from a font of Windows (shim::config.font), as high and
// wide as the letters of the game's font. font: words ?, width, height, 256
// bitmaps of one byte per row; codePage of its letters. nullptr: no such letter,
// or no such font.
const std::vector<float>* Letter(const uint8_t* font, uint8_t letter, unsigned codePage);

}  // namespace glyph
