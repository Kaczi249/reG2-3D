// reG2-3D (turn 520): a style font written out as a TrueType face inside the game (port/src/font_face.cpp) — the
// same reconstruction tools/fonts/sty_to_ttf.py does, so a glyph's outline comes from a real vector font even where
// no .ttf file is installed (a fresh profile, a checkout without data/fonts).
//
// The glyphs are the style font's own art: an 8-bit palette-index cell (256-byte rows), the ink its non-zero
// indices. Each glyph's ink is traced on the pixel-corner lattice, the trace simplified (Douglas-Peucker) and every
// corner rounded with a quadratic curve, the shape tools/fonts/sty_to_ttf.py gives the .ttf files.
#pragma once

#include "types.hpp"
#include <vector>

namespace PortFontFace
{
struct Glyph
{
    u32 mCode; // the Unicode code point the face knows the glyph by
    s32 mWidth;
    s32 mHeight;
    const u8* mpRows; // mHeight rows of 256 bytes (the style's sprite page stride)
};

// Builds the face: unitsPerEm = ascent * 64 (64 font units to an art pixel, the ascent line the cell's top, the
// baseline its bottom), a glyph's advance is its cell width, "space" is spaceWidth wide; pName names the family.
bool Build(const Glyph* pGlyphs, s32 count, s32 ascent, s32 spaceWidth, const char* pName, std::vector<u8>& out);
} // namespace PortFontFace
