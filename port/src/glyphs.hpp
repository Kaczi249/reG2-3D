// The letters of the port's languages the styles' fonts lack (PortGlyphPaint, PortGlyphCompose), each built at its
// first use.
// In text they have glyph codes of their own: 0xE000 plus the letter's code point, in Unicode's private use area.
#pragma once

#include "types.hpp"

class gtx_0x106C;
struct sprite_index;
struct STexture;
struct TextureCache;

namespace PortGlyphs
{
// The glyph code of a letter built at run time, 0 for any other code point.
u16 FromUnicode(u32 code_point);
bool IsGlyph(u16 glyph_code);
// A built letter's upper case glyph code, or glyph_code itself.
u16 ToUpper(u16 glyph_code);

// The built letter's sprite in the style's font, NULL where the glyph code is not one or the font has no base letter.
sprite_index* Find(const gtx_0x106C* pStyle, u16 font_type, u16 glyph_code);
// The style is freed.
void Forget(const gtx_0x106C* pStyle);

// The texture for DrawString's palette, NULL if the letter has none.
STexture* GetTexture(TextureCache* pCache, u16 font_type, u16 glyph_code, s32 palette_type, s16 remap);

// reG2-3D (turn 478): the style's rebuilt .ttf faces (tools/fonts/sty_to_ttf.py). The style's file
// (gtx_0x106C::LoadSty) names them; the faces are looked for next to it (data/fonts, data, REG2_3D_FONTDIR,
// assets/fonts) at the first glyph marked.
void NoteStyleFile(const gtx_0x106C* pStyle, const char* pStyPath);
// The Unicode character a style font glyph code draws (TextTable.cpp's extended character map), 0 if none.
u16 UnicodeFromGlyphCode(u16 glyph_code);
// Marks a style font glyph for the renderer's high-resolution build: its outline from the rebuilt face of that
// style font, its colours from the style's own palette art (unicode 0: the art's shape too).
void MarkStyleFontGlyph(STexture* pTexture, s32 font_index, u32 unicode);
// reG2-3D (turn 520): a letter was built at run time in that style font: its face is written again by the engine with
// the letter in it (the engine's face carries the letters built at run time).
void InvalidateEngineFace(s32 font_index);

// reG2-3D (turn 532): the HUD and score digit strips (TextureCache::RegisterDigits, GetDigitTexture) are the last
// text drawn from sprites: a face is written from the strip's rows (row r shows '0' + (10 - r)) and a texture showing
// one whole digit cell is marked with its glyph, so the clock, money, lives and multiplier digits rasterise from a
// vector outline like the style fonts; a rolling slice (a part of a cell) is unmarked and keeps the sprite path.
void NoteDigitStrip(const u8* pStrip, s32 sprite_index, s32 width, s32 height);
void MarkDigitTexture(STexture* pTexture, const u8* pStrip, s32 row_offset, s32 height);
} // namespace PortGlyphs
