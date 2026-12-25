// reG2-3D (turn 820): the style fonts' TrueType faces with every letter the port builds for its languages, written
// for the shipped `assets/fonts/<style>_f<N>.ttf` (before this the engine had to write the face itself as soon as the
// first diacritic of a language was drawn — a face read from a file carries only the game's own glyph slots).
//
// The face is the one port/src/glyphs.cpp BuildEngineFace writes at run time (port/src/font_face.cpp, the same
// outline trace as tools/fonts/sty_to_ttf.py): the font's own slots, together with the letters PortGlyphCompose and
// PortGlyphPaint build (Polish Ą Ć Ę Ł Ń Ś Ź Ż, Portuguese Ã Õ, Turkish İ ı Ğ ğ Ş ş, Cyrillic) under their glyph
// codes U+E000 + the code point. The game's own `.sty` art is the source; nothing derived from it is written into the
// repository unless the output folder points there.
//
//   clang++ -std=c++20 -Wno-c23-extensions -I Source port/tools/font_face_build.cpp port/src/glyph_compose.cpp \
//     port/src/glyph_paint.cpp port/src/font_face.cpp -o build/font_face_build
//   build/font_face_build data/bil.sty assets/fonts        # the shipped faces (the whole style)
//   build/font_face_build data/fstyle.sty assets/fonts 4 5  # only the named fonts

#include "../src/font_face.hpp"
#include "../src/glyph_compose.hpp"
#include "../src/glyph_paint.hpp"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using namespace PortGlyphCompose;

namespace
{
// The game's own map for the western accented letters (Source/TextTable.cpp kExtendedWesternCharMap): the character
// 128 + i is drawn with the style font's glyph slot `code` (0: the font has none for it).
const u16 kExtendedWesternCharMap[128] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 176, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 175,
    128, 129, 130, 0, 131, 0, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141,
    0, 173, 142, 143, 144, 0, 145, 0, 0, 146, 147, 148, 149, 0, 0, 150,
    151, 152, 153, 0, 154, 0, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164,
    0, 174, 165, 166, 167, 0, 168, 0, 0, 169, 170, 171, 172, 0, 0, 0
};

// The Unicode character a font glyph slot (33..) shows: ASCII directly, else the inverse of the map above (0 none).
u32 UnicodeFromCode(u16 code)
{
    if (code < 128)
    {
        return code >= 33 ? code : 0;
    }
    for (u16 ch = 128; ch < 256; ch++)
    {
        if (kExtendedWesternCharMap[ch - 128] == code)
        {
            return ch;
        }
    }
    return 0;
}

struct Style
{
    std::vector<u8> mSprx, mSprg, mPalx, mPpal, mFonb;
    u16 mSpriteBase[6], mPaletteBase[8];
};

bool Load(const char* pPath, Style* pStyle)
{
    FILE* pFile = fopen(pPath, "rb");
    if (!pFile)
    {
        return false;
    }
    std::vector<u8> data;
    u8 buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), pFile)) > 0)
    {
        data.insert(data.end(), buf, buf + n);
    }
    fclose(pFile);
    std::vector<u8> sprb, palb;
    for (size_t off = 6; off + 8 <= data.size();)
    {
        const std::string type(reinterpret_cast<const char*>(&data[off]), 4);
        u32 size;
        memcpy(&size, &data[off + 4], 4);
        std::vector<u8> chunk(data.begin() + off + 8, data.begin() + off + 8 + size);
        if (type == "SPRX") pStyle->mSprx = chunk;
        if (type == "SPRG") pStyle->mSprg = chunk;
        if (type == "PALX") pStyle->mPalx = chunk;
        if (type == "PPAL") pStyle->mPpal = chunk;
        if (type == "FONB") pStyle->mFonb = chunk;
        if (type == "SPRB") sprb = chunk;
        if (type == "PALB") palb = chunk;
        off += 8 + size;
    }
    u16 sum = 0;
    for (s32 i = 0; i < 6; i++)
    {
        pStyle->mSpriteBase[i] = sum;
        sum += sprb[i * 2] | sprb[i * 2 + 1] << 8;
    }
    sum = 0;
    for (s32 i = 0; i < 8; i++)
    {
        pStyle->mPaletteBase[i] = sum;
        sum += palb[i * 2] | palb[i * 2 + 1] << 8;
    }
    return true;
}

u16 Word(const std::vector<u8>& v, size_t i)
{
    return v[i * 2] | v[i * 2 + 1] << 8;
}

struct Font
{
    const Style* mpStyle;
    s32 mFirst; // sprite index of glyph 33
    s32 mCount;
};

bool GetGlyph(void* pContext, u16 code, View* pOut)
{
    const Font& f = *static_cast<Font*>(pContext);
    const s32 off = code - 33;
    if (off < 0 || off >= f.mCount)
    {
        return false;
    }
    const u8* e = &f.mpStyle->mSprx[(f.mFirst + off) * 8];
    u32 ptr;
    memcpy(&ptr, e, 4);
    *pOut = {e[4], e[5], 256, &f.mpStyle->mSprg[ptr]};
    return true;
}

bool HasInk(const View& v)
{
    for (s32 y = 0; y < v.mHeight; y++)
    {
        for (s32 x = 0; x < v.mWidth; x++)
        {
            if (v.mpPixels[y * v.mStride + x])
            {
                return true;
            }
        }
    }
    return false;
}

struct FaceGlyph
{
    u32 mCode;
    std::vector<u8> mRows; // mHeight rows of 256 bytes
    s32 mWidth, mHeight;
};

// A character of the two Latin blocks that is lower case (Python's chr.islower() over Latin-1), and its capital:
// 0 where it has none of one character (ß is "SS"), as tools/fonts/sty_to_ttf.py's fallback sees it.
bool IsLowerChar(s32 ch)
{
    return (ch >= 'a' && ch <= 'z') || ch == 0xDF || (ch >= 0xE0 && ch <= 0xFE && ch != 0xF7);
}

s32 UpperChar(s32 ch)
{
    if (ch >= 'a' && ch <= 'z')
    {
        return ch - 32;
    }
    if (ch >= 0xE0 && ch <= 0xFE && ch != 0xF7)
    {
        return ch - 0x20;
    }
    return 0;
}

std::string BaseName(const char* pPath)
{
    std::string path(pPath);
    const size_t slash = path.find_last_of("/\\");
    std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = file.find_last_of('.');
    return dot == std::string::npos ? file : file.substr(0, dot);
}

bool WriteFile(const std::string& path, const std::vector<u8>& bytes)
{
    FILE* pFile = fopen(path.c_str(), "wb");
    if (!pFile)
    {
        return false;
    }
    const size_t n = fwrite(&bytes[0], 1, bytes.size(), pFile);
    fclose(pFile);
    return n == bytes.size();
}

// The font's face: its own slots (lower case falling back to the capital where the font has only capitals, as
// tools/fonts/sty_to_ttf.py does) and the letters built for the port's languages.
bool BuildFace(const Style& s, const Font& font, s32 fontIndex, const std::string& base, const std::string& outDir)
{
    View ref;
    if (!GetGlyph(const_cast<Font*>(&font), 'A', &ref))
    {
        return false;
    }
    const s32 ascent = ref.mHeight;
    View space;
    const s32 spaceWidth = GetGlyph(const_cast<Font*>(&font), static_cast<u16>(110), &space) ? space.mWidth : 16;
    // Slot of every character the game's own map knows; the ink of each slot (a font may have capitals only).
    std::vector<s32> charSlot(256, -1);
    std::vector<s32> slotInk(static_cast<size_t>(font.mCount), 0);
    for (s32 ch = 33; ch < 127; ch++)
    {
        charSlot[ch] = ch - 33 < font.mCount ? ch - 33 : -1;
    }
    for (s32 ch = 128; ch < 256; ch++)
    {
        const u16 code = kExtendedWesternCharMap[ch - 128];
        const s32 slot = code ? code - 33 : -1;
        charSlot[ch] = slot >= 0 && slot < font.mCount ? slot : -1;
    }
    for (s32 ch = 33; ch < 256; ch++)
    {
        const s32 slot = charSlot[ch];
        View v;
        if (slot >= 0 && !slotInk[slot] && GetGlyph(const_cast<Font*>(&font), static_cast<u16>(33 + slot), &v) && HasInk(v))
        {
            slotInk[slot] = 1;
        }
    }
    const s32 lowerA = charSlot['a'];
    const bool hasLower = lowerA >= 0 && slotInk[lowerA] != 0;

    std::vector<FaceGlyph> face;
    face.reserve(256 + kLetterCount);
    std::vector<s32> usedSlot(256, 0); // the slot a character's glyph came from
    for (s32 ch = 33; ch < 256; ch++)
    {
        s32 slot = charSlot[ch];
        if (slot < 0)
        {
            continue;
        }
        const bool lower = IsLowerChar(ch);
        if (lower && !hasLower)
        {
            slot = -1; // no lower case in this font: the capital's glyph stands in for it
        }
        if (slot < 0 || !slotInk[slot])
        {
            const s32 upper = lower ? UpperChar(ch) : 0;
            const s32 up = upper ? charSlot[upper] : -1;
            slot = up >= 0 && slotInk[up] ? up : -1;
        }
        if (slot < 0)
        {
            continue;
        }
        View v;
        if (!GetGlyph(const_cast<Font*>(&font), static_cast<u16>(33 + slot), &v) || !v.mpPixels)
        {
            continue;
        }
        FaceGlyph g;
        g.mCode = static_cast<u32>(ch);
        g.mWidth = v.mWidth;
        g.mHeight = v.mHeight;
        g.mRows.assign(static_cast<size_t>(v.mHeight) * 256, 0);
        for (s32 y = 0; y < v.mHeight; y++)
        {
            memcpy(&g.mRows[static_cast<size_t>(y) * 256], v.mpPixels + y * v.mStride, static_cast<size_t>(v.mWidth));
        }
        face.push_back(g);
    }
    // The letters the port builds: their glyph code is U+E000 + the code point (port/src/glyphs.cpp).
    for (s32 i = 0; i < kLetterCount; i++)
    {
        Font f = font;
        View baseView;
        if (!GetGlyph(&f, 'A', &baseView))
        {
            continue;
        }
        Canvas c;
        if (!(PortGlyphPaint::Paint(GetGlyph, &f, kLetters[i], &c) || Compose(GetGlyph, &f, kLetters[i], &c)) || c.mWidth <= 0 ||
            c.mWidth > 255 || c.mHeight <= 0 || c.mHeight > 255)
        {
            continue;
        }
        FaceGlyph g;
        g.mCode = 0xE000u + kLetters[i];
        g.mWidth = c.mWidth;
        g.mHeight = c.mHeight;
        g.mRows.assign(static_cast<size_t>(c.mHeight) * 256, 0);
        for (s32 y = 0; y < c.mHeight; y++)
        {
            memcpy(&g.mRows[static_cast<size_t>(y) * 256], &c.mPixels[static_cast<size_t>(y) * c.mWidth], static_cast<size_t>(c.mWidth));
        }
        face.push_back(g);
    }
    std::vector<PortFontFace::Glyph> glyphs;
    glyphs.reserve(face.size());
    for (const FaceGlyph& g : face)
    {
        PortFontFace::Glyph p = {g.mCode, g.mWidth, g.mHeight, g.mRows.empty() ? 0 : &g.mRows[0]};
        glyphs.push_back(p);
    }
    char name[96];
    snprintf(name, sizeof(name), "GTA2 %s f%d", base.c_str(), static_cast<int>(fontIndex));
    std::vector<u8> bytes;
    if (!PortFontFace::Build(glyphs.empty() ? 0 : &glyphs[0], static_cast<s32>(glyphs.size()), ascent, spaceWidth, name, bytes))
    {
        fprintf(stderr, "%s_f%d: the face could not be built\n", base.c_str(), static_cast<int>(fontIndex));
        return false;
    }
    char file[128];
    snprintf(file, sizeof(file), "%s/%s_f%d.ttf", outDir.c_str(), base.c_str(), static_cast<int>(fontIndex));
    if (!WriteFile(file, bytes))
    {
        fprintf(stderr, "%s: cannot write\n", file);
        return false;
    }
    printf("%s: %d glyphs, %d bytes\n", file, static_cast<int>(glyphs.size()), static_cast<int>(bytes.size()));
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        fprintf(stderr, "usage: font_face_build <style.sty> <out dir> [font ...]\n");
        return 1;
    }
    Style s;
    if (!Load(argv[1], &s))
    {
        fprintf(stderr, "cannot read %s\n", argv[1]);
        return 1;
    }
    const std::string base = BaseName(argv[1]);
    const u16 fontCount = Word(s.mFonb, 0);
    s32 first = s.mSpriteBase[5];
    s32 built = 0, failed = 0;
    for (s32 f = 0; f < fontCount; f++)
    {
        const s32 count = Word(s.mFonb, f + 1);
        Font font = {&s, first, count};
        first += count;
        if (count <= 32)
        {
            continue; // a kanji placeholder: no face of its own
        }
        bool wanted = argc <= 3;
        for (s32 i = 3; i < argc; i++)
        {
            wanted = wanted || atoi(argv[i]) == f;
        }
        if (!wanted)
        {
            continue;
        }
        if (BuildFace(s, font, f, base, argv[2]))
        {
            built++;
        }
        else
        {
            failed++;
        }
    }
    printf("%s: %d faces built, %d failed\n", base.c_str(), built, failed);
    return failed ? 1 : 0;
}
