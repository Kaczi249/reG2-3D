#include "glyphs.hpp"
#include "TextureCache.hpp"
#include "enums.hpp"
#include "gbh_graphics.hpp"
#include "glyph_compose.hpp"
#include "glyph_paint.hpp"
// reG2-3D (turn 520): the engine writes the style faces itself (port/src/font_face.cpp) where no .ttf file is installed.
#include "font_face.hpp"
#include "asset_pack.hpp" // reG2-3D: the fonts of the asset pack
// reG2-3D (turn 471): the built letters draw with the font's high-resolution glyphs (port/renderer/gbh_api.cpp).
// reG2-3D (turn 478): the style's own glyphs draw from its rebuilt .ttf faces (port_SetFontFace).
void port_MarkFontTexture(STexture* pTexture, const char* pFaceKey, s32 unicode);
void port_UnmarkFontTexture(STexture* pTexture);
void port_SetFontFace(const char* pKey, const void* pData, s32 size);
// reG2-3D (turn 820): the face loaded under the key maps that character — the shipped faces carry the letters built
// for the port's languages (port/tools/font_face_build.cpp), so no face has to be written by the engine for them.
bool port_FontFaceHasGlyph(const char* pKey, s32 unicode);
#include "gtx_0x106C.hpp"
#include "crt_stubs.hpp"
#include "memory.hpp"
// reG2-3D (turn 478): SDL_GetBasePath for the rebuilt .ttf faces in the executable's assets/fonts.
#include <SDL3/SDL.h>
#include <deque>
#include <map>
#include <memory>
// reG2-3D (turn 478): reading the .ttf faces (stdio), $REG2_3D_FONTDIR (stdlib), their keys (string).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string> // reG2-3D (turn 478): the faces' keys
#include <vector>

namespace PortGlyphs
{
namespace
{
const u16 kFirst = 0xE000;

struct Built
{
    sprite_index mSprite; // its pixels in one of Style::mPages, 256 bytes a row as the style's pages
    s16 mBasePalette; // the physical palette of the font's base letter
    u16 mCode; // reG2-3D (turn 520): the glyph code it was built for (U+E000 + the code point)
    u16 mFont; // reG2-3D (turn 520): the style font it was built for
};

// A style's letters, each built at its first use.
struct Style
{
    std::vector<std::unique_ptr<u8[]>> mPages; // 256 x 256, letters on shelves
    s32 mX = 256, mY = 0, mShelf = 0;
    std::deque<Built> mBuilt; // stable: Find hands out pointers into it
    std::vector<s32> mIndex; // font * kLetterCount + letter: into mBuilt, -1 if it cannot be built, -2 if not tried
};

std::map<const gtx_0x106C*, std::unique_ptr<Style>> sStyles;
// reG2-3D: the file each style was read from: the pause menu's is loaded beside the level's.
std::map<const gtx_0x106C*, std::string> sStyleFiles;

struct FontContext
{
    const gtx_0x106C* mpStyle;
    u16 mFont;
    s32 mCount;
};

s32 FontCount(const gtx_0x106C* pStyle, u16 font)
{
    const font_base* pBase = pStyle->mFontBase;
    const s32 end = font + 1 < pBase->mFontCount ? pBase->mBase[font + 1] : pStyle->mFontBaseTotal;
    return end - pBase->mBase[font];
}

bool GetGlyph(void* pContext, u16 code, PortGlyphCompose::View* pOut)
{
    const FontContext& c = *static_cast<FontContext*>(pContext);
    const s32 off = code - 33;
    if (off < 0 || off >= c.mCount)
    {
        return false;
    }
    const sprite_index* pSprite = &c.mpStyle->mSpriteIndex[c.mpStyle->mSpriteBase2->mFont + c.mpStyle->mFontBase->mBase[c.mFont] + off];
    *pOut = {pSprite->mWidth, pSprite->mHeight, 256, pSprite->mpData};
    return true;
}

s32 LetterIndex(u16 glyph_code)
{
    // By code point: the built letters are all below U+0500.
    static const std::vector<s16> sIndex = []()
    {
        std::vector<s16> index(0x500, -1);
        for (s32 i = 0; i < PortGlyphCompose::kLetterCount; i++)
        {
            index[PortGlyphCompose::kLetters[i]] = static_cast<s16>(i);
        }
        return index;
    }();
    const u32 c = static_cast<u32>(glyph_code) - kFirst;
    return glyph_code >= kFirst && c < sIndex.size() ? sIndex[c] : -1;
}

u8* Place(Style& style, s32 w, s32 h)
{
    if (style.mX + w > 256)
    {
        style.mX = 0;
        style.mY += style.mShelf;
        style.mShelf = 0;
    }
    if (style.mPages.empty() || style.mY + h > 256)
    {
        style.mPages.emplace_back(new u8[256 * 256]());
        style.mX = style.mY = 0;
    }
    u8* p = style.mPages.back().get() + style.mY * 256 + style.mX;
    style.mX += w;
    style.mShelf = h > style.mShelf ? h : style.mShelf;
    return p;
}

const Built* FindBuilt(const gtx_0x106C* pStyle, u16 font_type, u16 glyph_code, s32* pIndex)
{
    const s32 letter = LetterIndex(glyph_code);
    if (letter < 0 || !pStyle || !pStyle->mFontBase || font_type >= pStyle->mFontBase->mFontCount)
    {
        return NULL;
    }
    std::unique_ptr<Style>& pEntry = sStyles[pStyle];
    if (!pEntry)
    {
        pEntry.reset(new Style());
        pEntry->mIndex.assign(static_cast<size_t>(pStyle->mFontBase->mFontCount) * PortGlyphCompose::kLetterCount, -2);
    }
    Style& style = *pEntry;
    s32& index = style.mIndex[font_type * PortGlyphCompose::kLetterCount + letter];
    if (index == -2)
    {
        index = -1;
        FontContext context = {pStyle, font_type, FontCount(pStyle, font_type)};
        PortGlyphCompose::View base;
        PortGlyphCompose::Canvas c;
        const u16 code = PortGlyphCompose::kLetters[letter];
        if (GetGlyph(&context, 'A', &base) &&
            (PortGlyphPaint::Paint(GetGlyph, &context, code, &c) || PortGlyphCompose::Compose(GetGlyph, &context, code, &c)) &&
            c.mWidth <= 255 && c.mHeight <= 255)
        {
            u8* pPixels = Place(style, c.mWidth, c.mHeight);
            for (s32 row = 0; row < c.mHeight; row++)
            {
                memcpy(pPixels + row * 256, &c.mPixels[row * c.mWidth], c.mWidth);
            }
            const u16 sprite = pStyle->mSpriteBase2->mFont + pStyle->mFontBase->mBase[font_type] + 'A' - 33;
            const s16 palette = pStyle->get_phys_pal(pStyle->GetTruePalette(palette_types_enum::sprites_2, sprite));
            // reG2-3D (turn 520): the built letter keeps its glyph code and font, for its face (a .ttf of the slots).
            style.mBuilt.push_back({{pPixels, static_cast<u8>(c.mWidth), static_cast<u8>(c.mHeight), 0}, palette,
                                     static_cast<u16>(kFirst + code), font_type});
            index = static_cast<s32>(style.mBuilt.size()) - 1;
        }
    }
    *pIndex = index;
    return index < 0 ? NULL : &style.mBuilt[index];
}
} // namespace

u16 FromUnicode(u32 code_point)
{
    return code_point < 0x500 && LetterIndex(static_cast<u16>(kFirst + code_point)) >= 0 ? static_cast<u16>(kFirst + code_point) : 0;
}

bool IsGlyph(u16 glyph_code)
{
    return LetterIndex(glyph_code) >= 0;
}

u16 ToUpper(u16 glyph_code)
{
    if (!IsGlyph(glyph_code))
    {
        return glyph_code;
    }
    const u16 c = glyph_code - kFirst;
    if (c == 0x0131)
    {
        // Turkish dotless ı: I.
        return 'I';
    }
    // Latin-1's lower case letters are 0x20 above their capitals; Latin Extended-A's pairs are capital then lower case
    // (Ł/ł and Ź/ź to Ž/ž at an odd code point); Cyrillic а to я 0x20 above, ё to џ 0x50, ґ after Ґ.
    u16 upper;
    if (c >= 0x0430 && c <= 0x044F)
    {
        upper = c - 0x20;
    }
    else if (c >= 0x0450 && c <= 0x045F)
    {
        upper = c - 0x50;
    }
    else if (c >= 0x0400)
    {
        upper = c >= 0x0490 && (c & 1) ? c - 1 : c;
    }
    else
    {
        upper = c < 0x100 ? (c >= 0xE0 ? c - 0x20 : c) : ((c >= 0x139 && c <= 0x148) || c >= 0x179 ? (c & 1 ? c : c - 1) : (c & 1 ? c - 1 : c));
    }
    return IsGlyph(kFirst + upper) ? kFirst + upper : glyph_code;
}

sprite_index* Find(const gtx_0x106C* pStyle, u16 font_type, u16 glyph_code)
{
    s32 index;
    const Built* pBuilt = FindBuilt(pStyle, font_type, glyph_code, &index);
    return pBuilt ? const_cast<sprite_index*>(&pBuilt->mSprite) : NULL;
}

void Forget(const gtx_0x106C* pStyle)
{
    sStyles.erase(pStyle);
    sStyleFiles.erase(pStyle); // reG2-3D
}

// reG2-3D (turn 520): declared here for the growth loop below (it marks each new letter's textures).
void MarkStyleFontGlyph(STexture* pTexture, s32 font_index, u32 unicode);
// reG2-3D (turn 820): the style font's face (the file or the engine's) and its key, for the growth loop below —
// the same unnamed namespace the definitions sit in further down the file.
namespace
{
std::string FaceKey(s32 font_index);
bool EnsureFace(s32 font_index);
} // namespace

STexture* GetTexture(TextureCache* pCache, u16 font_type, u16 glyph_code, s32 palette_type, s16 remap)
{
    s32 index;
    const Built* pBuilt = FindBuilt(gGtx_0x106C, font_type, glyph_code, &index);
    if (!pBuilt)
    {
        return NULL;
    }
    // The cache's set holds the textures of the style's letters 0 to n - 1 in the base and font remap palettes; it
    // grows to the letter's.
    RemapTextureSet& set = pCache->mPortGlyphs;
    const s32 perLetter = 1 + gGtx_0x106C->GetPaletteBaseOfType(palette_types_enum::font_remaps_8);
    const s32 have = set.mpTextures ? set.mTextureCount / perLetter : 0;
    if (index >= have)
    {
        const Style& style = *sStyles[gGtx_0x106C];
        STexture** ppTextures = static_cast<STexture**>(Memory::Checked_malloc(sizeof(STexture*) * (index + 1) * perLetter));
        for (s32 i = 0; i < have * perLetter; i++)
        {
            ppTextures[i] = set.mpTextures[i];
        }
        // reG2-3D (turn 520): an engine-built face of these fonts gets the new letters too.
        // reG2-3D (turn 820): a face file that already carries the built letter (its glyph code U+E000 + the code
        // point, port/tools/font_face_build.cpp) stays: the engine writes the face only where the file lacks it.
        for (s32 i = have; i <= index; i++)
        {
            const s32 fontIndex = style.mBuilt[i].mFont;
            const u16 code = style.mBuilt[i].mCode;
            bool inFile = false;
            if (EnsureFace(fontIndex))
            {
                const std::string key = FaceKey(fontIndex);
                inFile = !key.empty() && port_FontFaceHasGlyph(key.c_str(), static_cast<s32>(code));
            }
            if (!inFile)
            {
                InvalidateEngineFace(fontIndex);
            }
        }
        for (s32 i = have; i <= index; i++)
        {
            const sprite_index& sprite = style.mBuilt[i].mSprite;
            ppTextures[i * perLetter] = pgbh_RegisterTexture(sprite.mWidth, sprite.mHeight, sprite.mpData, style.mBuilt[i].mBasePalette, 0);
            for (s32 r = 1; r < perLetter; r++)
            {
                const u16 palette = gGtx_0x106C->get_phys_pal(gGtx_0x106C->GetTruePalette(palette_types_enum::font_remaps_8, r - 1));
                ppTextures[i * perLetter + r] = pgbh_RegisterTexture(sprite.mWidth, sprite.mHeight, sprite.mpData, palette, 1);
            }
            // reG2-3D (turn 471): a letter built at run time is a font glyph like the style's own. Turn 502: its
            // outline comes from its font's face too (the engine-built one carries the built letters; a face read
            // from a file does not have them, and the glyph is then built from its own art).
            for (s32 r = 0; r < perLetter; r++)
            {
                MarkStyleFontGlyph(ppTextures[i * perLetter + r], style.mBuilt[i].mFont, style.mBuilt[i].mCode);
            }
        }
        crt::free(set.mpTextures);
        set.mpTextures = ppTextures;
        set.mTextureCount = static_cast<u16>((index + 1) * perLetter);
        set.mRemapsPerSprite = static_cast<u16>(perLetter);
        set.mbDoFree = true;
    }
    const s32 slot = palette_type == palette_types_enum::font_remaps_8 && remap >= 0 && remap + 1 < perLetter ? remap + 1 : 0;
    return set.mpTextures[index * perLetter + slot];
}

// reG2-3D (turn 478): the style's rebuilt .ttf faces (tools/fonts/sty_to_ttf.py --style <style> --all --install).
// The game's glyph art is 8-bit palette index; the face gives the renderer the glyph's outline at any size and the
// style's own art still colours it, so gradients, outlines, shadows and the font remap palettes stay as they were.
// reG2-3D (turn 520): where no .ttf file is installed the engine writes the face itself (port/src/font_face.cpp)
// from the style's font tables and the letters built at run time, so every letter draws from a vector outline on
// any machine; a file of the same name (the tool's, or one put beside the style) still wins.
namespace
{
// By face key: 0 the build failed, 1 a .ttf file was read, 2 the engine built it (rebuilt when a new letter is built).
std::map<std::string, s32> sFacesTried;
// Faces the engine has to write even when a .ttf file exists: the font got letters built at run time, which a file
// of the game's slots cannot have.
std::map<std::string, bool> sFacesFromEngine;
bool sNoFaceLogged;

std::string SlashPath(const char* pPath)
{
    std::string path = pPath ? pPath : "";
    for (char& c : path)
    {
        if (c == '\\')
        {
            c = '/';
        }
    }
    return path;
}

bool ReadWholeFile(const std::string& path, std::vector<u8>& out)
{
    FILE* pFile = fopen(path.c_str(), "rb");
    if (!pFile)
    {
        return false;
    }
    fseek(pFile, 0, SEEK_END);
    const long size = ftell(pFile);
    fseek(pFile, 0, SEEK_SET);
    if (size <= 0)
    {
        fclose(pFile);
        return false;
    }
    out.resize(static_cast<size_t>(size));
    const size_t got = fread(&out[0], 1, static_cast<size_t>(size), pFile);
    fclose(pFile);
    return got == static_cast<size_t>(size);
}

// The style file's name without folder and extension ("bil" from "data\bil.sty").
std::string StyleBaseName()
{
    const std::string path = SlashPath(sStyleFiles[gGtx_0x106C].c_str());
    const size_t slash = path.find_last_of('/');
    const std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = file.find_last_of('.');
    return dot == std::string::npos ? file : file.substr(0, dot);
}

// The face key is the face's file name without the extension: "<style>_f<font>", from the style file's own name.
std::string FaceKey(s32 font_index)
{
    const std::string base = StyleBaseName();
    if (base.empty())
    {
        return std::string();
    }
    char key[64];
    snprintf(key, sizeof(key), "%s_f%d", base.c_str(), static_cast<int>(font_index));
    return key;
}

// REG2_3D_FONTDUMP=<folder>: writes each face the engine builds or reads out as <key>.ttf (fontTools can check it).
void DumpFace(const std::string& key, const std::vector<u8>& bytes)
{
    const char* pDir = getenv("REG2_3D_FONTDUMP");
    if (!pDir || !*pDir || bytes.empty())
    {
        return;
    }
    const std::string path = SlashPath(pDir) + "/" + key + ".ttf";
    FILE* pFile = fopen(path.c_str(), "wb");
    if (!pFile)
    {
        return;
    }
    fwrite(&bytes[0], 1, bytes.size(), pFile);
    fclose(pFile);
}

// reG2-3D (turn 520): the style font's face written in the engine: the font's glyph slots (their Unicode through the
// game's extended character map) and the letters built at run time for it (their glyph code, U+E000 + the code
// point), each glyph the art cell's smooth outline (port/src/font_face.cpp).
bool BuildEngineFace(s32 font_index, std::vector<u8>& out, s32* pGlyphCount)
{
    *pGlyphCount = 0;
    gtx_0x106C* pStyle = gGtx_0x106C;
    if (!pStyle || !pStyle->mFontBase || !pStyle->mSpriteBase2 || !pStyle->mSpriteIndex || font_index < 0 ||
        font_index >= static_cast<s32>(pStyle->mFontBase->mFontCount))
    {
        return false;
    }
    const font_base* pBase = pStyle->mFontBase;
    const s32 begin = pBase->mBase[font_index];
    const s32 end = font_index + 1 < pBase->mFontCount ? pBase->mBase[font_index + 1] : pStyle->mFontBaseTotal;
    const s32 slots = end - begin;
    if (slots <= 32)
    {
        return false; // a kanji placeholder: no glyph art of its own
    }
    const u16 fontType = static_cast<u16>(font_index);
    const s32 ascent = pStyle->GetLineSpacing(&fontType);
    const s32 spaceWidth = pStyle->GetSpaceCharWidth(&fontType);
    if (ascent <= 0)
    {
        return false;
    }
    std::vector<PortFontFace::Glyph> glyphs;
    glyphs.reserve(static_cast<size_t>(slots) + 16);
    const s32 spriteStart = pStyle->mSpriteBase2->mFont + begin;
    for (s32 slot = 0; slot < slots; slot++)
    {
        const u32 unicode = UnicodeFromGlyphCode(static_cast<u16>(slot + 33));
        if (unicode == 0)
        {
            continue;
        }
        const sprite_index& sprite = pStyle->mSpriteIndex[spriteStart + slot];
        if (!sprite.mpData || sprite.mWidth == 0 || sprite.mHeight == 0)
        {
            continue;
        }
        PortFontFace::Glyph glyph = {unicode, sprite.mWidth, sprite.mHeight, sprite.mpData};
        glyphs.push_back(glyph);
    }
    const std::map<const gtx_0x106C*, std::unique_ptr<Style>>::const_iterator found = sStyles.find(pStyle);
    if (found != sStyles.end() && found->second)
    {
        const Style& style = *found->second;
        const s32 base = font_index * PortGlyphCompose::kLetterCount;
        if (base + PortGlyphCompose::kLetterCount <= static_cast<s32>(style.mIndex.size()))
        {
            for (s32 letter = 0; letter < PortGlyphCompose::kLetterCount; letter++)
            {
                const s32 index = style.mIndex[base + letter];
                if (index < 0 || index >= static_cast<s32>(style.mBuilt.size()))
                {
                    continue;
                }
                const sprite_index& sprite = style.mBuilt[index].mSprite;
                PortFontFace::Glyph glyph = {static_cast<u32>(kFirst + PortGlyphCompose::kLetters[letter]), sprite.mWidth,
                                             sprite.mHeight, sprite.mpData};
                glyphs.push_back(glyph);
            }
        }
    }
    char name[96];
    snprintf(name, sizeof(name), "GTA2 %s f%d", StyleBaseName().c_str(), static_cast<int>(font_index));
    if (!PortFontFace::Build(glyphs.empty() ? 0 : &glyphs[0], static_cast<s32>(glyphs.size()), ascent, spaceWidth, name, out))
    {
        return false;
    }
    *pGlyphCount = static_cast<s32>(glyphs.size());
    return true;
}

bool EnsureFace(s32 font_index)
{
    const std::string key = FaceKey(font_index);
    if (key.empty())
    {
        return false;
    }
    const std::map<std::string, s32>::const_iterator found = sFacesTried.find(key);
    if (found != sFacesTried.end())
    {
        return found->second != 0;
    }
    const std::string name = key + ".ttf";
    const std::string stylePath = SlashPath(sStyleFiles[gGtx_0x106C].c_str());
    const size_t slash = stylePath.find_last_of('/');
    const std::string styleDir = slash == std::string::npos ? std::string(".") : stylePath.substr(0, slash);
    std::vector<std::string> dirs;
    if (const char* pEnv = getenv("REG2_3D_FONTDIR"))
    {
        if (*pEnv)
        {
            dirs.push_back(SlashPath(pEnv));
        }
    }
    dirs.push_back(styleDir + "/fonts");
    dirs.push_back(styleDir);
    dirs.push_back(std::string(PortAssetPack::kRoot) + "/fonts"); // reG2-3D: the asset pack before the loose folder
    dirs.push_back("assets/fonts");
    if (const char* pBase = SDL_GetBasePath())
    {
        if (*pBase)
        {
            dirs.push_back(SlashPath(pBase) + "assets/fonts");
        }
    }
    s32 kind = 0;
    std::vector<u8> bytes;
    const bool fromEngineOnly = sFacesFromEngine.find(key) != sFacesFromEngine.end();
    for (size_t i = 0; i < dirs.size() && kind == 0 && !fromEngineOnly; i++)
    {
        const std::string path = dirs[i] + "/" + name;
        // reG2-3D: "pak:" is the asset pack beside the binary (port/3D/asset_pack.hpp).
        const unsigned char* pPacked = NULL;
        size_t packedBytes = 0;
        const bool inPack = PortAssetPack::IsPackPath(path.c_str()) && PortAssetPack::Find(path.c_str(), &pPacked, &packedBytes) &&
                            packedBytes > 0;
        if (inPack)
        {
            bytes.assign(pPacked, pPacked + packedBytes);
        }
        if (inPack || (!PortAssetPack::IsPackPath(path.c_str()) && ReadWholeFile(path, bytes)))
        {
            port_SetFontFace(key.c_str(), &bytes[0], static_cast<s32>(bytes.size()));
            fprintf(stderr, "[font] %s: %s\n", key.c_str(), path.c_str());
            DumpFace(key, bytes);
            kind = 1;
        }
    }
    if (kind == 0)
    {
        s32 glyphCount = 0;
        if (BuildEngineFace(font_index, bytes, &glyphCount))
        {
            port_SetFontFace(key.c_str(), &bytes[0], static_cast<s32>(bytes.size()));
            fprintf(stderr, "[font] %s: written by the engine (%d glyphs, %d bytes)\n", key.c_str(), static_cast<int>(glyphCount),
                    static_cast<int>(bytes.size()));
            DumpFace(key, bytes);
            kind = 2;
        }
    }
    if (kind == 0 && !sNoFaceLogged)
    {
        sNoFaceLogged = true;
        fprintf(stderr, "[font] %s: no .ttf file and the engine could not write the face: style glyphs stay built from "
                        "the .sty art\n",
                key.c_str());
    }
    sFacesTried[key] = kind;
    return kind != 0;
}
} // namespace

namespace
{
// reG2-3D (turn 532): drops the digit strips noted for the style being replaced (defined below with them).
void ClearDigitStrips();
} // namespace

void NoteStyleFile(const gtx_0x106C* pStyle, const char* pStyPath)
{
    sStyleFiles[pStyle] = pStyPath;
    sNoFaceLogged = false;
    ClearDigitStrips();
}

void InvalidateEngineFace(s32 font_index)
{
    const std::string key = FaceKey(font_index);
    if (key.empty())
    {
        return;
    }
    sFacesFromEngine[key] = true;
    const std::map<std::string, s32>::iterator found = sFacesTried.find(key);
    if (found != sFacesTried.end())
    {
        sFacesTried.erase(found);
    }
}

void MarkStyleFontGlyph(STexture* pTexture, s32 font_index, u32 unicode)
{
    if (unicode == 0 || !EnsureFace(font_index))
    {
        port_MarkFontTexture(pTexture, 0, 0);
        return;
    }
    port_MarkFontTexture(pTexture, FaceKey(font_index).c_str(), static_cast<s32>(unicode));
}

// reG2-3D (turn 532): the digit strips (port/src/glyphs.hpp). A strip is eleven art rows of the same height: row 0 a
// copy of '0' (the wrap-around row a roll comes in through), rows 1..10 the digits '9' down to '0'. The face is written
// on the first whole-cell draw, the strip's rows as the glyphs; the palette remap the counter gave the texture still
// colours them (port/renderer/gbh_api.cpp takes the colour from the texture's palette).
namespace
{
struct DigitStrip
{
    const u8* mBase;
    s32 mSpriteIndex;
    s32 mWidth;
    s32 mRowHeight;
    std::string mKey;
    bool mFaceBuilt;
};
std::map<const u8*, DigitStrip> sDigitStrips;

void ClearDigitStrips()
{
    sDigitStrips.clear();
}

bool BuildDigitFace(DigitStrip& strip)
{
    if (strip.mFaceBuilt)
    {
        return true;
    }
    std::vector<PortFontFace::Glyph> glyphs;
    for (s32 row = 1; row <= 10; row++)
    {
        PortFontFace::Glyph glyph = {static_cast<u32>('0' + (10 - row)), strip.mWidth, strip.mRowHeight,
                                     strip.mBase + static_cast<size_t>(256) * row * strip.mRowHeight};
        glyphs.push_back(glyph);
    }
    char name[96];
    snprintf(name, sizeof(name), "GTA2 digits f%d", static_cast<int>(strip.mSpriteIndex));
    std::vector<u8> bytes;
    if (!PortFontFace::Build(&glyphs[0], static_cast<s32>(glyphs.size()), strip.mRowHeight, strip.mWidth, name, bytes))
    {
        return false;
    }
    port_SetFontFace(strip.mKey.c_str(), &bytes[0], static_cast<s32>(bytes.size()));
    fprintf(stderr, "[font] %s: written by the engine (%d digit glyphs, %d bytes)\n", strip.mKey.c_str(), 10,
            static_cast<int>(bytes.size()));
    strip.mFaceBuilt = true;
    return true;
}
} // namespace

void NoteDigitStrip(const u8* pStrip, s32 sprite_index, s32 width, s32 height)
{
    if (!pStrip || width <= 0 || height < 11 || sDigitStrips.find(pStrip) != sDigitStrips.end())
    {
        return;
    }
    DigitStrip strip;
    strip.mBase = pStrip;
    strip.mSpriteIndex = sprite_index;
    strip.mWidth = width;
    strip.mRowHeight = height / 11;
    char key[64];
    snprintf(key, sizeof(key), "digits_%d", static_cast<int>(sprite_index));
    strip.mKey = key;
    strip.mFaceBuilt = false;
    if (strip.mRowHeight > 0)
    {
        sDigitStrips[pStrip] = strip;
    }
}

void MarkDigitTexture(STexture* pTexture, const u8* pStrip, s32 row_offset, s32 height)
{
    if (!pTexture || !pStrip)
    {
        return;
    }
    const std::map<const u8*, DigitStrip>::iterator found = sDigitStrips.find(pStrip);
    if (found == sDigitStrips.end())
    {
        return;
    }
    DigitStrip& strip = found->second;
    const s32 row_height = strip.mRowHeight;
    if (height == row_height && row_offset >= 0 && row_offset % row_height == 0)
    {
        const s32 row = row_offset / row_height;
        // row 0 is the copy of '0': the face's '0' glyph is row 10's art (the same shape).
        if (row >= 0 && row <= 10 && BuildDigitFace(strip))
        {
            const u32 code = static_cast<u32>('0' + (row == 0 ? 0 : 10 - row));
            port_MarkFontTexture(pTexture, strip.mKey.c_str(), static_cast<s32>(code));
            return;
        }
    }
    // A rolling slice (part of a cell), the colon dots cut from '0', or a strip the engine could not write.
    port_UnmarkFontTexture(pTexture);
}
} // namespace PortGlyphs
