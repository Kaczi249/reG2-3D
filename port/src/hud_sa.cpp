// The GTA San Andreas style HUD (HUD STYLE: NEW), after gennariarmando/classic-hud's SA layout: the weapon frame and
// its ammo to the left of the clock, the clock, the armor and health bars and the green cash in the top right corner,
// built from the game's own sprites and digit art (hud_sa.hpp). The radar stays the game's own.
#include "../3D/frame3d.hpp" // reG2-3D (PLAN-VR): what is aimed at
#include "hud_sa.hpp"

#if defined(GTA2_PORT)

#include "Camera.hpp"
#include "Car.hpp"
#include "Draw.hpp"
#include "enums.hpp"
#include "Frontend.hpp"
#include "Game.hpp"
#include "gtx_0x106C.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "RollingDigitCounter.hpp"
#include "Gang.hpp"
#include "Weapon.hpp"
#include "rng.hpp"
#include "day_night.hpp"
#include "settings.hpp"
#include "TextureCache.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the WEAPON WHEEL's weapon wanted while a network game's switch walks
#include "weapon_wheel.hpp"
#include "winmain.hpp"
#if defined(GTA2_PORT_SDL)
#include "minimap_internal.hpp"
#include <SDL3/SDL.h>
#endif
#if defined(GTA2_TOUCH_CONTROLS)
#include "touch_controls.hpp"
#endif
#include "../vr/vr_play.hpp" // reG2-3D (PLAN-VR)
#include "../vr/xr_session.hpp"
#if defined(REG2_VR)
#include "minimap.hpp"
#include "pause_menu.hpp"
#endif
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

namespace PortHudSa
{
namespace
{
// The 640x480 layout: the top right group's right edge and its measurements — the whole group (lives, multiplier,
// cash, clock, bars, weapon, wanted heads, power-ups and the bottom names) is about 17 % bigger than the small
// 0.7x/0.36x layout. The game's 11x20 digit art at 0.82x (9x16.4) for the clock and the cash; the lives and the
// multiplier counters (9x13 digit art) are drawn at kCounterScale, the ammo digits at kAmmoScale and the bottom names
// at kNameScale. The lives and the multiplier sit beside the weapon frame, on its left.
const f32 kHudScale = 0.42f;
const f32 kCounterScale = 1.05f;
const f32 kAmmoScale = 0.64f;
const f32 kNameScale = 0.62f;
const f32 kRight = 624.0f;
const f32 kMarginBottom = 10.0f;
const f32 kDigitScale = 0.82f;
const f32 kColonWidth = 4.6f;
const f32 kClockGlyphTop = 6.0f;
const f32 kMoneyDollarTop = 52.0f;
const f32 kMoneyDigitTop = 52.8f;
const f32 kArmorTop = 27.0f;
const f32 kHealthTop = 38.0f;
const f32 kBarWidth = 41.0f;
const f32 kBarHeight = 7.0f;
const f32 kBarBorder = 1.7f;
const f32 kWeaponSize = 35.0f;
const f32 kWeaponTop = 6.0f;
const f32 kWeaponGap = 9.0f;
const f32 kWeaponIconSize = 28.0f;
const f32 kClockWidth = 4.0f * 11.0f * kDigitScale + kColonWidth;
const f32 kWeaponRight = kRight - kClockWidth - kWeaponGap;
const f32 kWeaponLeft = kWeaponRight - kWeaponSize;
const f32 kWantedTop = 76.0f;
const f32 kCopHeadSize = 17.0f;
const f32 kCopHeadPitch = 23.0f;
const f32 kLivesTop = 8.0f;
const f32 kMultTop = 25.0f;
const f32 kLivesRight = kWeaponLeft - 6.0f;
const f32 kPowerUpsTop = 99.0f;
const f32 kPowerUpSize = 9.5f;
const f32 kPowerUpPitch = 11.5f;
// The gang respect bars, pinned to the screen's top left corner like the classic ones: one row per gang with the
// gang's emblem and a tube 62x9 in the gang's colour. The classic layout is 71 wide with the blocks every 5 px; here
// the same proportions at 62/71: a block every 4.4 px (each block 20 respect), the sign badge 8.6 px in each end.
// Turn 929: the emblem is centred on the tube's own midline (kGangBarTop + kGangBarHeight / 2), not on the row — the
// classic HUD draws the emblem and the tube at the same y (DrawFigure ypos + 2 for both), and centring on the row
// (which includes the dashes under the tube) left the emblem hanging three pixels below the bar.
const f32 kGangLeft = 10.0f;
const f32 kGangTop = 8.0f;
const f32 kGangRow = 21.0f;
const f32 kGangIcon = 16.0f;
const f32 kGangBarLeft = 29.0f;
const f32 kGangBarTop = 3.0f;
const f32 kGangBarWidth = 62.0f;
const f32 kGangBarHeight = 9.0f;
const f32 kGangBarBorder = 1.5f;
const f32 kGangBlockPitch = 4.4f;
const f32 kGangBlockWidth = 2.6f;
const f32 kGangBlockHeight = 6.4f;
const f32 kGangSignSize = 8.6f;
const f32 kGangSignInset = 4.8f;
const f32 kGangDashWidth = 4.0f;
const f32 kGangDashHeight = 1.8f;
const f32 kPi = 3.14159265f;

// Screen pixels of a layout position: the top right group anchored to the right edge and the top, the bottom right
// names to the bottom, so every group stays together on any screen shape and with HUD SCALE.
struct Canvas
{
    f32 mUi;
    f32 mRight;
    f32 mTop;
    f32 mBottom;

    f32 X(f32 layoutX) const
    {
        return mRight - (kRight - layoutX) * mUi;
    }
    f32 Y(f32 layoutY) const
    {
        return mTop + layoutY * mUi;
    }
};

Canvas MakeCanvas()
{
    Canvas c;
    c.mUi = gViewCamera->mUiScale.ToFloat();
    c.mRight = UI_X(Fix16(kRight)).ToFloat();
    c.mTop = UI_Y(Fix16(0)).ToFloat();
    c.mBottom = UI_Y(Fix16(480)).ToFloat();
    return c;
}

// reG2-3D (turn 843): the top right group — weapon and ammo, clock, armor and health bars, cash, wanted heads, the
// lives and multiplier counters and the power-ups — a tenth larger again (turn 411 grew it about 17 %), anchored at
// the corner; the bottom names and the speedometer keep the canvas of their own.
const f32 kGroupScale = 1.10f;

Canvas MakeGroupCanvas()
{
    Canvas c = MakeCanvas();
    c.mUi *= kGroupScale;
    return c;
}

// A canvas anchored to the screen's top left corner (the safe area's left and top, where the classic gang respect
// bars sit), so its layout x and y count from there instead of from the top right group's right edge.
Canvas MakeCornerCanvas()
{
    Canvas c;
    c.mUi = gViewCamera->mUiScale.ToFloat();
    c.mRight = UI_X(Fix16(0)).ToFloat() + kRight * c.mUi;
    c.mTop = UI_Y(Fix16(0)).ToFloat();
    c.mBottom = UI_Y(Fix16(480)).ToFloat();
    return c;
}

bool SpriteSize(s16 sprite, s32* pWidth, s32* pHeight)
{
    if (!gGtx_0x106C || sprite < 0 || sprite >= gGtx_0x106C->GetSpriteBaseOfType(sprite_types_enum::user_6))
    {
        return false;
    }
    const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::user_6, sprite));
    if (!pIndex || !pIndex->mWidth || !pIndex->mHeight)
    {
        return false;
    }
    *pWidth = pIndex->mWidth;
    *pHeight = pIndex->mHeight;
    return true;
}

// A user sprite centred at a layout position, its larger side size layout pixels.
void DrawSprite(const Canvas& c, s16 sprite, f32 layoutX, f32 layoutY, f32 size, s32 paletteType, s16 remap, f32 alpha = 1.0f)
{
    s32 width = 0, height = 0;
    if (!SpriteSize(sprite, &width, &height))
    {
        return;
    }
    const s32 texels = width > height ? width : height;
    const bool faded = alpha < 0.99f;
    DrawFigure(sprite_types_enum::user_6, sprite, Fix16(c.X(layoutX)), Fix16(c.Y(layoutY)), Ang16(0),
               Fix16(size * c.mUi / static_cast<f32>(texels)), paletteType, remap, faded ? 1 : 0,
               faded ? static_cast<u8>(alpha * 31.0f + 0.5f) : 0, false);
}

// A RollingDigitCounter's digits right aligned at a layout position, drawn at the canvas's anchors (the game's
// DrawDigitsRightAligned takes the layout's own screen anchoring); returns the left edge of its leftmost digit.
f32 DrawCounterRight(const Canvas& c, const RollingDigitCounter& counter, f32 layoutRight, f32 layoutTop, f32 scale)
{
    if (!gTextureCache_15D8 || counter.mSpriteW == 0xFF)
    {
        return layoutRight;
    }
    const s32 spriteW = counter.mSpriteW;
    const s32 spriteH = counter.mSpriteHCalc;
    const f32 digitW = static_cast<f32>(spriteW) * scale;
    const f32 ui = c.mUi * scale;
    f32 left = layoutRight;
    bool first = true;
    const f32 yDefault = layoutTop + static_cast<f32>(spriteH) * scale * 0.5f;
    for (s32 idx = counter.mNonUsedDigits; idx < RollingDigitCounter::kNumDigits; idx++)
    {
        const s32 offset = counter.mScrollOffsets[idx];
        const wchar_t shown = counter.mShownDigits[idx];
        if (first && shown == '0' && idx != RollingDigitCounter::kNumDigits - 1 && !offset)
        {
            continue;
        }
        const f32 centre = layoutRight - (static_cast<f32>(RollingDigitCounter::kNumDigits - 1 - idx) + 0.5f) * digitW;
        const u16 v = static_cast<u16>(spriteH * (RollingDigitCounter::kDigitAfterNine - shown) - offset);
        if (first)
        {
            u8 height;
            if (shown != '0' || idx == RollingDigitCounter::kNumDigits - 1)
            {
                height = static_cast<u8>(spriteH);
            }
            else
            {
                height = static_cast<u8>(counter.mScrollOffsets[idx]);
            }
            const f32 y = layoutTop + static_cast<f32>(height) * scale * 0.5f;
            STexture* pTexture = gTextureCache_15D8->GetDigitTexture(idx + counter.mFirstDigitTextureIdx - counter.mNonUsedDigits, v, height);
            DrawTexture(pTexture, Fix16(c.X(centre)), Fix16(c.Y(y)), static_cast<u8>(spriteW), height, Ang16(0), Fix16(ui), 0, 0);
            left = centre - digitW * 0.5f;
            first = false;
        }
        else
        {
            STexture* pTexture = gTextureCache_15D8->GetDigitTexture(idx + counter.mFirstDigitTextureIdx - counter.mNonUsedDigits, v,
                                                                       static_cast<u16>(spriteH));
            DrawTexture(pTexture, Fix16(c.X(centre)), Fix16(c.Y(yDefault)), static_cast<u8>(spriteW), static_cast<u8>(spriteH), Ang16(0),
                        Fix16(ui), 0, 0);
        }
    }
    return left;
}

// Text right aligned at a screen position, its top at screenTop, at the HUD scale. alphaMode is CalcQuadFlags' mode:
// 0 opaque, 1 blended with the 31 step alpha value.
void DrawTextScreen(f32 screenRight, f32 screenTop, const wchar_t* pText, s16 font, f32 ui, s32 paletteType, s16 palette,
                    bool alphaMode = false, u8 alpha = 0)
{
    if (!pText || !*pText)
    {
        return;
    }
    const f32 width = static_cast<f32>(Frontend::GetMaxTextWidth(const_cast<wchar_t*>(pText), static_cast<u16>(font))) * ui;
    DrawString(pText, Fix16(screenRight - width), Fix16(screenTop), static_cast<u16>(font), Fix16(ui), paletteType, palette,
               alphaMode ? 1 : 0, alpha);
}

// The same at a layout position of the canvas's top right group.
void DrawTextRight(const Canvas& c, const wchar_t* pText, f32 layoutRight, f32 layoutTop, s16 font, s32 paletteType, s16 palette,
                   bool alphaMode = false, u8 alpha = 0)
{
    DrawTextScreen(c.X(layoutRight), c.Y(layoutTop), pText, font, c.mUi, paletteType, palette, alphaMode, alpha);
}

#if defined(GTA2_PORT_SDL)
// A user sprite's 8-bit art and palette, for the HUD pieces the game has no draw for.
struct SpriteArt
{
    const u8* mpData;
    s32 mWidth;
    s32 mHeight;
    const u32* mpPalette;
};

bool UserSpriteArt(s16 sprite, SpriteArt* pOut)
{
    if (!gGtx_0x106C)
    {
        return false;
    }
    const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::user_6, sprite);
    const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(trueIdx);
    if (!pIndex || !pIndex->mpData || !pIndex->mWidth || !pIndex->mHeight)
    {
        return false;
    }
    const u16 truePal = gGtx_0x106C->GetTruePalette(palette_types_enum::sprites_2, trueIdx);
    const u16 physPal = gGtx_0x106C->get_phys_pal(truePal);
    pOut->mpData = pIndex->mpData;
    pOut->mWidth = pIndex->mWidth;
    pOut->mHeight = pIndex->mHeight;
    pOut->mpPalette = reinterpret_cast<const u32*>(gGtx_0x106C->GetPalData(physPal));
    return true;
}

// A rectangle of the layout given in layout coordinates.
void LayoutRect(const Canvas& c, f32 left, f32 top, f32 right, f32 bottom, u32 rgba)
{
    PortMinimap::DrawRect(c.X(left), c.Y(top), c.X(right), c.Y(bottom), rgba);
}

// reG2-3D (turn 532): a digit cell of the game's digit strip (user sprite 158: rows 1..10 are the digits 9 down to 0,
// 20 art rows each) drawn through TextureCache::GetDigitTexture, so the renderer builds it from the strip's vector
// face (port/src/glyphs.cpp, port/src/font_face.cpp) at the screen's scale, in the palette the counter gave it —
// what the classic HUD's clock and cash already do, and the lives / multiplier counters here do (DrawCounterRight).
void DrawStripDigit(const Canvas& c, s16 slot, s32 digit, f32 layoutLeft, f32 layoutTop, f32 scale)
{
    if (!gTextureCache_15D8 || slot < 0 || digit < 0 || digit > 9)
    {
        return;
    }
    const s32 rowHeight = 20;
    STexture* pTexture = gTextureCache_15D8->GetDigitTexture(static_cast<u16>(slot), static_cast<u16>((10 - digit) * rowHeight), rowHeight);
    const f32 w = 11.0f * scale;
    const f32 h = static_cast<f32>(rowHeight) * scale;
    DrawTexture(pTexture, Fix16(c.X(layoutLeft) + w * 0.5f * c.mUi), Fix16(c.Y(layoutTop) + h * 0.5f * c.mUi),
                static_cast<u8>(11), static_cast<u8>(rowHeight), Ang16(0), Fix16(c.mUi * scale), 0, 0);
}

// reG2-3D (turn 532): the SA HUD's digit colours — a pale white for the clock, a green for the cash — are a recolour
// of the strip's art (the game's palettes have neither at those brightnesses), so the port registers palettes of its
// own, the sprite's colours put through that recolour, and hands them to the strip's digit textures: the glyphs are
// still built from the strip's face (port/src/glyphs.cpp), in these colours.
u32 RecolouredColour(bool green, u32 colour)
{
    const f32 r = static_cast<f32>((colour >> 16) & 0xFF);
    const f32 g = static_cast<f32>((colour >> 8) & 0xFF);
    const f32 b = static_cast<f32>(colour & 0xFF);
    const f32 lum = 0.299f * r + 0.587f * g + 0.114f * b;
    if (lum < 80.0f)
    {
        return 0;
    }
    f32 t = (lum - 100.0f) / 100.0f;
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    if (green)
    {
        return (static_cast<u32>(48.0f + 24.0f * t) << 16) | (static_cast<u32>(108.0f + 32.0f * t) << 8) | static_cast<u32>(38.0f + 20.0f * t);
    }
    const u32 v = static_cast<u32>(230.0f + 25.0f * t);
    return (v << 16) | (v << 8) | v;
}

// The palette ids of RecolourPaletteId sit above the game's physical palettes (the renderer's own table).
const s32 kRecolourPaletteBase = 16000;

// The palette id of a recolour of one of the game's sprites, registered once.
s32 RecolourPaletteId(s16 sprite, bool green)
{
    static s32 sSprite[4] = {-1, -1, -1, -1};
    static bool sGreen[4];
    static s32 sPaletteId[4];
    static u32 sPalette[256 * 64];
    s32 slot = -1;
    for (s32 i = 0; i < 4 && slot < 0; i++)
    {
        if (sSprite[i] == sprite && sGreen[i] == green)
        {
            return sPaletteId[i];
        }
        if (sSprite[i] < 0)
        {
            slot = i;
        }
    }
    if (slot < 0 || !gGtx_0x106C)
    {
        return -1;
    }
    const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::user_6, sprite);
    const u8* pBgraPal =
        gGtx_0x106C->GetPalData(gGtx_0x106C->get_phys_pal(gGtx_0x106C->GetTruePalette(palette_types_enum::sprites_2, trueIdx)));
    for (s32 i = 0; i < 256 * 64; i++)
    {
        sPalette[i] = 0;
    }
    for (s32 i = 1; i < 256; i++)
    {
        // A page's palettes are 64 dwords apart: entry i of the sprite's palette is 256 bytes on.
        const u8* pBgra = pBgraPal + 256 * i;
        const u32 colour = (static_cast<u32>(pBgra[2]) << 16) | (static_cast<u32>(pBgra[1]) << 8) | pBgra[0];
        sPalette[i * 64] = RecolouredColour(green, colour);
    }
    sPaletteId[slot] = kRecolourPaletteBase + slot;
    if (!pgbh_RegisterPalette(sPaletteId[slot], reinterpret_cast<DWORD*>(sPalette)))
    {
        return -1;
    }
    sSprite[slot] = sprite;
    sGreen[slot] = green;
    return sPaletteId[slot];
}

// Gives a range of the cache's digit textures that palette, so the strip's cells draw in the HUD's own colour.
void AssignDigitPalette(s16 firstSlot, s32 count, s16 sprite, bool green)
{
    const s32 palId = RecolourPaletteId(sprite, green);
    if (palId < 0 || !gTextureCache_15D8)
    {
        return;
    }
    for (s32 i = 0; i < count; i++)
    {
        STexture* pTexture = gTextureCache_15D8->mDigitTextures[firstSlot + i].mpTexture;
        if (pTexture)
        {
            pgbh_AssignPalette(pTexture, palId);
        }
    }
}

// The cash sign's sprite: the '$' of the shared sprite sheet (12 x 22 art pixels).
const s16 kDollarSprite = 16;

// The cash sign as a texture in the HUD's green, drawn like the digits at the digit scale.
STexture* CashDollarTexture(s32 palId, f32* pLayoutW, f32* pLayoutH)
{
    static STexture* sTexture;
    s32 width = 0, height = 0;
    if (palId < 0 || !SpriteSize(kDollarSprite, &width, &height))
    {
        return NULL;
    }
    const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::user_6, kDollarSprite);
    const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(trueIdx);
    if (!pIndex || !pIndex->mpData)
    {
        return NULL;
    }
    // Every level loads the sprite pages anew, and an option change converts the texture from its page again.
    if (sTexture && sTexture->field_14_original_pixel_data_ptr != pIndex->mpData)
    {
        pgbh_FreeTexture(sTexture);
        sTexture = NULL;
    }
    if (!sTexture)
    {
        // The sprite's own page data reads at the 256 pixel page stride the renderer uses; the alpha variant keeps its
        // index 0 transparent.
        sTexture = pgbh_RegisterTexture(width, height, pIndex->mpData, palId, 1);
    }
    *pLayoutW = static_cast<f32>(width) * kDigitScale;
    *pLayoutH = static_cast<f32>(height) * kDigitScale;
    return sTexture;
}

// A bar with a black border, like the classic-hud one: the trough is the colour at 150/255 over black, the fill the
// colour itself.
void DrawBar(const Canvas& c, f32 left, f32 top, f32 width, f32 height, f32 frac, u32 front, u32 back, f32 border)
{
    LayoutRect(c, left - border, top - border, left + width + border, top + height + border, PortMinimap::Rgba(0, 0, 0, 1));
    if (frac < 1.0f)
    {
        LayoutRect(c, left, top, left + width, top + height, back);
    }
    if (frac > 0.0f)
    {
        const f32 f = frac > 1.0f ? 1.0f : frac;
        LayoutRect(c, left, top, left + width * f, top + height, front);
    }
}

// A rounded rectangle outline (the weapon frame): its sides and four quarter-ring corners, in screen pixels.
void DrawRoundedFrame(const Canvas& c, f32 left, f32 top, f32 right, f32 bottom, f32 thick, f32 radius, u32 rgba)
{
    const f32 L = c.X(left), R = c.X(right), T = c.Y(top), B = c.Y(bottom);
    const f32 t = thick * c.mUi, rad = radius * c.mUi;
    PortMinimap::DrawRect(L + rad, T, R - rad, T + t, rgba);
    PortMinimap::DrawRect(L + rad, B - t, R - rad, B, rgba);
    PortMinimap::DrawRect(L, T + rad, L + t, B - rad, rgba);
    PortMinimap::DrawRect(R - t, T + rad, R, B - rad, rgba);
    const f32 inner = rad - t > 0.0f ? rad - t : 0.0f;
    const f32 cx[4] = {L + rad, R - rad, R - rad, L + rad};
    const f32 cy[4] = {T + rad, T + rad, B - rad, B - rad};
    const f32 a0[4] = {kPi, 1.5f * kPi, 0.0f, 0.5f * kPi};
    const s32 steps = 6;
    f32 xyuv[4 * 6 * 6 * 4];
    u32 colours[4 * 6 * 6];
    s32 n = 0;
    for (s32 corner = 0; corner < 4; corner++)
    {
        for (s32 i = 0; i < steps; i++)
        {
            const f32 s0 = a0[corner] + (kPi * 0.5f) * static_cast<f32>(i) / static_cast<f32>(steps);
            const f32 s1 = a0[corner] + (kPi * 0.5f) * static_cast<f32>(i + 1) / static_cast<f32>(steps);
            const f32 ox0 = cx[corner] + cosf(s0) * rad, oy0 = cy[corner] + sinf(s0) * rad;
            const f32 ox1 = cx[corner] + cosf(s1) * rad, oy1 = cy[corner] + sinf(s1) * rad;
            const f32 ix0 = cx[corner] + cosf(s0) * inner, iy0 = cy[corner] + sinf(s0) * inner;
            const f32 ix1 = cx[corner] + cosf(s1) * inner, iy1 = cy[corner] + sinf(s1) * inner;
            const f32 tri[6][2] = {{ox0, oy0}, {ox1, oy1}, {ix1, iy1}, {ox0, oy0}, {ix1, iy1}, {ix0, iy0}};
            for (s32 v = 0; v < 6; v++)
            {
                xyuv[n * 4 + 0] = tri[v][0];
                xyuv[n * 4 + 1] = tri[v][1];
                xyuv[n * 4 + 2] = 0.0f;
                xyuv[n * 4 + 3] = 0.0f;
                colours[n] = rgba;
                n++;
            }
        }
    }
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, n);
}

#if defined(GTA2_PORT_SDL)
// A filled rounded rectangle in screen pixels (the gang bars' tube, blocks and sign badges), from the canvas's layout
// coordinates.
void DrawRoundedFill(const Canvas& c, f32 left, f32 top, f32 right, f32 bottom, f32 radius, u32 rgba)
{
    const f32 L = c.X(left), R = c.X(right), T = c.Y(top), B = c.Y(bottom);
    f32 rad = radius * c.mUi;
    const f32 halfW = (R - L) * 0.5f, halfH = (B - T) * 0.5f;
    const f32 maxRad = halfW < halfH ? halfW : halfH;
    rad = rad > maxRad ? maxRad : (rad < 0.0f ? 0.0f : rad);
    const f32 midX = (L + R) * 0.5f, midY = (T + B) * 0.5f;
    const f32 cx[4] = {R - rad, R - rad, L + rad, L + rad};
    const f32 cy[4] = {T + rad, B - rad, B - rad, T + rad};
    const f32 a0[4] = {-0.5f * kPi, 0.0f, 0.5f * kPi, kPi};
    const s32 steps = 4;
    f32 px[4 * (steps + 1)];
    f32 py[4 * (steps + 1)];
    s32 count = 0;
    for (s32 corner = 0; corner < 4; corner++)
    {
        for (s32 i = 0; i <= steps; i++)
        {
            const f32 a = a0[corner] + (kPi * 0.5f) * static_cast<f32>(i) / static_cast<f32>(steps);
            px[count] = cx[corner] + cosf(a) * rad;
            py[count] = cy[corner] + sinf(a) * rad;
            count++;
        }
    }
    f32 xyuv[4 * (steps + 1) * 3 * 4];
    u32 colours[4 * (steps + 1) * 3];
    s32 n = 0;
    for (s32 i = 0; i < count; i++)
    {
        const s32 j = (i + 1) % count;
        const f32 tri[3][2] = {{midX, midY}, {px[i], py[i]}, {px[j], py[j]}};
        for (s32 v = 0; v < 3; v++)
        {
            xyuv[n * 4 + 0] = tri[v][0];
            xyuv[n * 4 + 1] = tri[v][1];
            xyuv[n * 4 + 2] = 0.0f;
            xyuv[n * 4 + 3] = 0.0f;
            colours[n] = rgba;
            n++;
        }
    }
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, n);
}

// The gang colours come from the game's own bar art: the brightest pixel of the gang's respect block sprite (user
// sprites 71..77, one per arrow colour 1..7). The tube, the lit blocks, the sign badge and its glyph are all shades of
// that colour, as on the classic sprites 78..84 (tube), 71..77 (lit block) and 50..63 (sign).
struct GangColours
{
    f32 mR;
    f32 mG;
    f32 mB;
};

GangColours sGangColours[7];
const gtx_0x106C* spGangColoursFor;

void EnsureGangColours()
{
    if (spGangColoursFor == gGtx_0x106C)
    {
        return;
    }
    spGangColoursFor = gGtx_0x106C;
    for (s32 i = 0; i < 7; i++)
    {
        sGangColours[i].mR = 1.0f;
        sGangColours[i].mG = 1.0f;
        sGangColours[i].mB = 1.0f;
        SpriteArt art;
        if (!UserSpriteArt(static_cast<s16>(71 + i), &art))
        {
            continue;
        }
        u32 best = 0;
        f32 bestLum = -1.0f;
        for (s32 y = 0; y < art.mHeight; y++)
        {
            for (s32 x = 0; x < art.mWidth; x++)
            {
                const u8 index = art.mpData[y * 256 + x];
                if (!index)
                {
                    continue;
                }
                const u32 colour = art.mpPalette[static_cast<s32>(index) * 64];
                const f32 lum = 0.299f * static_cast<f32>((colour >> 16) & 0xFF) + 0.587f * static_cast<f32>((colour >> 8) & 0xFF) +
                                0.114f * static_cast<f32>(colour & 0xFF);
                if (lum > bestLum)
                {
                    bestLum = lum;
                    best = colour;
                }
            }
        }
        if (bestLum < 0.0f)
        {
            continue;
        }
        sGangColours[i].mR = static_cast<f32>((best >> 16) & 0xFF) / 255.0f;
        sGangColours[i].mG = static_cast<f32>((best >> 8) & 0xFF) / 255.0f;
        sGangColours[i].mB = static_cast<f32>(best & 0xFF) / 255.0f;
    }
}

u32 GangShade(const GangColours& gc, f32 k, f32 alpha = 1.0f)
{
    return PortMinimap::Rgba(gc.mR * k, gc.mG * k, gc.mB * k, alpha);
}

// The gang respect bars, after Hud_GangRespectBars::DrawGangRespectBars in Hud.cpp, redrawn as smooth shapes: the
// gang's emblem, the tube in the gang's colour with a block lit every 20 respect either side of the always-lit centre
// block (the respect runs -100..100), the plus sign in the tube's right end while respect is not hostile (-19 and up)
// and the minus sign in its left end while it is (below -19), the sign blinking at the extremes (-100 and 100), and
// the mission respect dashes under the tube once reached: green at zero, yellow at 40, red at 80.
void DrawGangRespectSa(const Canvas* pPlace = NULL)
{
    if (!gGangPool_CA8 || !gGame_0x40 || !gpRng)
    {
        return;
    }
    EnsureGangColours();
    const Canvas corner = pPlace ? *pPlace : MakeCornerCanvas();
    const u8 playerIdx = gGame_0x40->mLocalPlayer->get_idx();
    const bool blink = (gpRng->get_cur_rng() & 0xF) > 7;
    f32 rowTop = kGangTop;
    for (Gang* pGang = gGangPool_CA8->FirstGang(); pGang; pGang = gGangPool_CA8->NextGang(), rowTop += kGangRow)
    {
        const s32 colourIdx = static_cast<s32>(pGang->mArrowColour) - 1;
        if (colourIdx < 0 || colourIdx >= 7)
        {
            continue;
        }
        const s32 respect = pGang->GetRespectForPlayer(playerIdx);
        const GangColours& gc = sGangColours[colourIdx];
        DrawSprite(corner, static_cast<s16>(colourIdx + 64), kGangLeft + kGangIcon * 0.5f,
                   rowTop + kGangBarTop + kGangBarHeight * 0.5f, kGangIcon, palette_types_enum::sprites_2, 0);

        const f32 left = kGangBarLeft, right = left + kGangBarWidth;
        const f32 top = rowTop + kGangBarTop, bottom = top + kGangBarHeight;
        const f32 midY = (top + bottom) * 0.5f;
        const f32 centre = (left + right) * 0.5f;

        // The tube: black outline, body, a highlight along the top and a shadow along the bottom.
        DrawRoundedFill(corner, left - kGangBarBorder, top - kGangBarBorder, right + kGangBarBorder, bottom + kGangBarBorder,
                        kGangBarHeight * 0.5f + kGangBarBorder, PortMinimap::Rgba(0, 0, 0, 1));
        DrawRoundedFill(corner, left, top, right, bottom, kGangBarHeight * 0.5f, GangShade(gc, 0.42f));
        DrawRoundedFill(corner, left + 1.5f, top + 0.8f, right - 1.5f, top + 2.6f, 0.9f, GangShade(gc, 0.62f));
        DrawRoundedFill(corner, left + 1.5f, bottom - 2.4f, right - 1.5f, bottom - 0.8f, 0.9f, GangShade(gc, 0.26f));

        // The blocks: the centre one always lit, then one more for each 20 respect either way (right for positive,
        // left for negative); the unlit ones leave the rib of the classic tube art.
        for (s32 k = -4; k <= 4; k++)
        {
            const f32 x = centre + static_cast<f32>(k) * kGangBlockPitch;
            if (k == 0 || (k > 0 ? respect >= k * 20 : respect <= k * 20))
            {
                DrawRoundedFill(corner, x - kGangBlockWidth * 0.5f, midY - kGangBlockHeight * 0.5f, x + kGangBlockWidth * 0.5f,
                                midY + kGangBlockHeight * 0.5f, 0.9f, GangShade(gc, 1.0f));
            }
            else
            {
                LayoutRect(corner, x - 0.4f, top + 1.2f, x + 0.4f, bottom - 1.2f, PortMinimap::Rgba(0, 0, 0, 0.22f));
            }
        }

        // The sign: minus in the tube's left end when respect is hostile (below -19), plus in the right end otherwise;
        // at the extremes (-100, 100) it blinks with the game's random nibble, as the classic one does.
        const bool hostile = respect < -19;
        if (!(blink && (respect >= 100 || respect <= -100)))
        {
            const f32 signX = hostile ? left + kGangSignInset : right - kGangSignInset;
            DrawRoundedFill(corner, signX - kGangSignSize * 0.5f, midY - kGangSignSize * 0.5f, signX + kGangSignSize * 0.5f,
                            midY + kGangSignSize * 0.5f, 3.2f, GangShade(gc, 0.85f));
            const u32 glyph = GangShade(gc, 0.12f);
            const f32 arm = 2.3f, thick = 0.7f;
            LayoutRect(corner, signX - arm, midY - thick, signX + arm, midY + thick, glyph);
            if (!hostile)
            {
                LayoutRect(corner, signX - thick, midY - arm, signX + thick, midY + arm, glyph);
            }
        }

        // The mission respect dashes under the tube: dim marks always (they are part of the classic tube art), lit once
        // reached: green at zero (-19 and up), yellow at 40, red at 80.
        const f32 dashY = bottom + 1.2f;
        const f32 dashX[3] = {centre, centre + 2.0f * kGangBlockPitch, centre + 4.0f * kGangBlockPitch};
        const f32 dashColour[3][3] = {{107.0f, 199.0f, 0.0f}, {255.0f, 179.0f, 0.0f}, {255.0f, 15.0f, 0.0f}};
        const bool dashLit[3] = {respect >= -19, respect >= 40, respect >= 80};
        for (s32 i = 0; i < 3; i++)
        {
            const f32 k = dashLit[i] ? 1.0f : 0.32f;
            LayoutRect(corner, dashX[i] - kGangDashWidth * 0.5f, dashY, dashX[i] + kGangDashWidth * 0.5f, dashY + kGangDashHeight,
                       PortMinimap::Rgba(dashColour[i][0] * k / 255.0f, dashColour[i][1] * k / 255.0f, dashColour[i][2] * k / 255.0f, 1.0f));
        }
    }
}
#endif // GTA2_PORT_SDL

void DrawColonDot(const Canvas& c, f32 centreX, f32 centreY, f32 outer, f32 inner)
{
    const f32 o = outer * 0.5f, i = inner * 0.5f;
    LayoutRect(c, centreX - o, centreY - o, centreX + o, centreY + o, PortMinimap::Rgba(0, 0, 0, 1));
    LayoutRect(c, centreX - i, centreY - i, centreX + i, centreY + i, PortMinimap::Rgba(1, 1, 1, 1));
}

// The digit strip's sprite in the user_6 sheet (the clock's and the cash's 11 x 20 digits) and the cells the SA HUD
// takes from it for its clock and its cash.
const s16 kDigitStripSprite = 158;
const s32 kClockSlots = 4;
const s32 kCashSlots = 9; // the score goes up to 999,999,999

void DrawClockSa(const Canvas& c)
{
    if (!PortSettings::Clock() || !gTextureCache_15D8)
    {
        return;
    }
    // reG2-3D (turn 532): the clock's four digit cells of a strip of its own, drawn from the digit face (as the
    // classic HUD's clock does); the cache is new with each level.
    static TextureCache* sClockCache;
    static s16 sClockSlot = -1;
    if (sClockCache != gTextureCache_15D8 || sClockSlot < 0 || gTextureCache_15D8->mNextDigitIdx < sClockSlot + kClockSlots)
    {
        if (gTextureCache_15D8->mNextDigitIdx + kClockSlots > static_cast<s16>(GTA2_COUNTOF(gTextureCache_15D8->mDigitTextures)))
        {
            return;
        }
        sClockSlot = gTextureCache_15D8->RegisterDigits(kClockSlots, kDigitStripSprite);
        sClockCache = gTextureCache_15D8;
        AssignDigitPalette(sClockSlot, kClockSlots, kDigitStripSprite, false);
    }
    const u16 minute = PortDayNight::Minute();
    const s32 hour = (minute / 60) % 24;
    const s32 mins = minute % 60;
    const s32 digits[4] = {hour / 10, hour % 10, mins / 10, mins % 10};
    const f32 digitW = 11.0f * kDigitScale;
    const f32 totalW = 4.0f * digitW + kColonWidth;
    f32 x = kRight - totalW;
    for (s32 i = 0; i < 4; i++)
    {
        if (i == 2)
        {
            const f32 colonX = x + kColonWidth * 0.5f;
            DrawColonDot(c, colonX, kClockGlyphTop + 4.6f, 5.0f, 2.8f);
            DrawColonDot(c, colonX, kClockGlyphTop + 11.5f, 5.0f, 2.8f);
            x += kColonWidth;
        }
        DrawStripDigit(c, static_cast<s16>(sClockSlot + i), digits[i], x, kClockGlyphTop, kDigitScale);
        x += digitW;
    }
}

void DrawMoneySa(const Canvas& c, Player* pPlayer)
{
    const s32 raw = pPlayer->mScores.GetScore();
    const s32 money = raw < 0 ? 0 : raw;
    wchar_t text[16];
    swprintf(text, L"%08d", money);
    s32 count = 0;
    while (text[count])
    {
        count++;
    }
    const f32 digitW = 11.0f * kDigitScale;
    // reG2-3D (turn 532): the cash sign is the game's '$' sprite in the HUD's green and the digits are the cells of a
    // strip of the cash's own, green too, built from the strip's vector face like the clock's (a level with no room
    // left in the cache falls back to the money counter's cells in the counter's colour).
    f32 dollarW = 0.0f, dollarH = 0.0f;
    const s32 dollarPalette = RecolourPaletteId(kDollarSprite, true);
    STexture* pDollar = CashDollarTexture(dollarPalette, &dollarW, &dollarH);
    const f32 totalW = dollarW + static_cast<f32>(count) * digitW;
    f32 x = kRight - totalW;
    if (pDollar)
    {
        DrawTexture(pDollar, Fix16(c.X(x + dollarW * 0.5f)), Fix16(c.Y(kMoneyDollarTop + dollarH * 0.5f)),
                    static_cast<u8>(dollarW / kDigitScale + 0.5f), static_cast<u8>(dollarH / kDigitScale + 0.5f), Ang16(0),
                    Fix16(c.mUi * kDigitScale), 0, 0);
    }
    x += dollarW;
    static TextureCache* sCashCache;
    static s16 sCashSlot = -1;
    if (sCashCache != gTextureCache_15D8 || (sCashSlot >= 0 && gTextureCache_15D8->mNextDigitIdx < sCashSlot + kCashSlots))
    {
        sCashSlot = -1;
        sCashCache = gTextureCache_15D8;
        if (gTextureCache_15D8->mNextDigitIdx + kCashSlots <= static_cast<s16>(GTA2_COUNTOF(gTextureCache_15D8->mDigitTextures)))
        {
            sCashSlot = gTextureCache_15D8->RegisterDigits(kCashSlots, kDigitStripSprite);
            AssignDigitPalette(sCashSlot, kCashSlots, kDigitStripSprite, true);
        }
    }
    const RollingDigitCounter& counter = *pPlayer->mScores.GetScoreDigits();
    const s16 first = sCashSlot >= 0 ? sCashSlot : counter.mFirstDigitTextureIdx;
    const s32 slots = sCashSlot >= 0 ? kCashSlots : counter.mMaxNumOfDigits;
    // The counter's textures are handed out for the tallest value it holds: its last `slots` cells are the digits.
    const s32 shown = slots < count ? slots : count;
    for (s32 i = 0; i < count; i++)
    {
        const s32 d = text[i] >= L'0' && text[i] <= L'9' ? text[i] - L'0' : 0;
        if (i >= count - shown)
        {
            DrawStripDigit(c, static_cast<s16>(first + i - (count - shown)), d, x, kMoneyDigitTop, kDigitScale);
        }
        x += digitW;
    }
}

void DrawBarsSa(const Canvas& c, Player* pPlayer)
{
    Ped* pPed = pPlayer->GetPlayerPed();
    if (!pPed)
    {
        return;
    }
    const f32 left = kRight - kBarWidth;
    const u16 armor = pPlayer->mPowerUpTimers[power_up_indices::Armor_3];
    if (armor)
    {
        const f32 frac = armor >= 10 ? 1.0f : static_cast<f32>(armor) / 10.0f;
        DrawBar(c, left, kArmorTop, kBarWidth, kBarHeight, frac, PortMinimap::Rgba(1, 1, 1, 1), PortMinimap::Rgba(1, 1, 1, 150.0f / 255.0f),
                kBarBorder);
    }
    const s32 health = pPed->get_health();
    const f32 frac = health <= 0 ? 0.0f : (health >= 100 ? 1.0f : static_cast<f32>(health) / 100.0f);
    const f32 redR = 191.0f / 255.0f, redG = 36.0f / 255.0f, redB = 42.0f / 255.0f;
    DrawBar(c, left, kHealthTop, kBarWidth, kBarHeight, frac, PortMinimap::Rgba(redR, redG, redB, 1), PortMinimap::Rgba(redR, redG, redB, 150.0f / 255.0f),
            kBarBorder);
}

void DrawWeaponSa(const Canvas& c, Player* pPlayer, s16 textFont)
{
    // The frame is always there, empty when no weapon is selected (the clock and bars keep their place).
    const f32 boxRight = kWeaponRight;
    const f32 boxLeft = kWeaponLeft;
    DrawRoundedFrame(c, boxLeft, kWeaponTop, boxRight, kWeaponTop + kWeaponSize, 2.3f, 7.0f, PortMinimap::Rgba(0, 0, 0, 1));
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a network game's WEAPON WHEEL switch shows the weapon wanted
    const s16 ammoIdx = PortWeaponWheel::HudWeapon(pPlayer->mCurrWeaponIdx);
    if (ammoIdx < 0 || ammoIdx >= 28 || !pPlayer->mWeapons[ammoIdx])
    {
        return;
    }
    DrawSprite(c, static_cast<s16>(ammoIdx + 85), boxLeft + kWeaponSize * 0.5f, kWeaponTop + kWeaponSize * 0.5f, kWeaponIconSize,
               palette_types_enum::sprites_2, 0);
    if (ammoIdx == 20 || ammoIdx == 21)
    {
        return;
    }
    const u8 ammo = pPlayer->mWeapons[ammoIdx]->get_ammo_clips();
    const f32 centreX = boxLeft + kWeaponSize * 0.5f;
    const f32 rowCentre = kWeaponTop + kWeaponSize;
    // reG2-3D (turn 532): the ammo count is drawn as font text (as the classic HUD's DrawAmmo does), so the digits
    // come from the style font's face instead of the strip's atlas cells.
    const wchar_t* kFree = L"K.F.";
    wchar_t text[8];
    const wchar_t* pText = kFree;
    if (ammo != 0xFF)
    {
        swprintf(text, L"%d", static_cast<s32>(ammo));
        pText = text;
    }
    const f32 scale = kAmmoScale;
    const f32 width = static_cast<f32>(Frontend::GetMaxTextWidth(const_cast<wchar_t*>(pText), static_cast<u16>(textFont))) * scale;
    const f32 line = static_cast<f32>(GetLineSpacingFromFontType_5D7700_inlined(static_cast<u16>(textFont))) * scale;
    DrawString(pText, Fix16(c.X(centreX - width * 0.5f)), Fix16(c.Y(rowCentre) - line * 0.5f * c.mUi), static_cast<u16>(textFont),
               Fix16(scale * c.mUi), palette_types_enum::font_remaps_8, 6, 0, 0);
}

void DrawWantedSa(const Canvas& c)
{
    const s32 level = gHud_2B00->mWantedLevel.mCopLevel;
    if (level <= 0)
    {
        return;
    }
    const s32 count = level > 6 ? 6 : level;
    for (s32 i = 0; i < count; i++)
    {
        const Hud_CopHead& head = gHud_2B00->mWantedLevel.mCopHeads[i];
        const f32 x = kRight - kCopHeadSize * 0.5f - static_cast<f32>(count - 1 - i) * kCopHeadPitch;
        DrawSprite(c, static_cast<s16>(head.mFrame + 14), x, kWantedTop + kCopHeadSize * 0.5f + static_cast<f32>(head.mHeight) * kHudScale,
                   kCopHeadSize, palette_types_enum::sprites_2, 0);
    }
}

void DrawLivesSa(const Canvas& c, Player* pPlayer)
{
    const f32 livesLeft = DrawCounterRight(c, pPlayer->mLives, kLivesRight, kLivesTop, kCounterScale);
    DrawSprite(c, 17, livesLeft - 6.4f, kLivesTop + 6.4f, 10.5f, palette_types_enum::sprites_2, 0);
    const f32 multLeft = DrawCounterRight(c, pPlayer->mMultipliers, kLivesRight, kMultTop, kCounterScale);
    DrawSprite(c, 18, multLeft - 6.4f, kMultTop + 6.4f, 10.5f, palette_types_enum::sprites_2, 0);
}

void DrawPowerUpsSa(const Canvas& c, Player* pPlayer)
{
    s32 count = 0;
    for (s32 i = 0; i < 17; i++)
    {
        if (i != power_up_indices::Armor_3 && pPlayer->mPowerUpTimers[i])
        {
            count++;
        }
    }
    if (!count)
    {
        return;
    }
    s32 slot = 0;
    for (s32 i = 0; i < 17; i++)
    {
        if (i == power_up_indices::Armor_3 || !pPlayer->mPowerUpTimers[i])
        {
            continue;
        }
        DrawSprite(c, static_cast<s16>(i + 141), kRight - kPowerUpSize * 0.5f - static_cast<f32>(slot) * kPowerUpPitch,
                   kPowerUpsTop + kPowerUpSize * 0.5f, kPowerUpSize, palette_types_enum::sprites_2, 0);
        slot++;
    }
}
#else // !GTA2_PORT_SDL
// The DirectX build has no port RGBA pictures: the same elements with the game's own draws and fonts.
void DrawFallback(const Canvas& c, Player* pPlayer, s16 textFont)
{
    const f32 cashLeft = DrawCounterRight(c, *pPlayer->mScores.GetScoreDigits(), kRight, kMoneyDigitTop, kHudScale);
    DrawSprite(c, 16, cashLeft - 9.0f * kHudScale, kMoneyDigitTop + 10.0f * kHudScale, 22.0f * kHudScale, palette_types_enum::user_remaps_7, 10);
    wchar_t clock[16];
    const u16 minute = PortDayNight::Minute();
    swprintf(clock, L"%02d:%02d", (minute / 60) % 24, minute % 60);
    DrawTextRight(c, clock, kRight, kClockGlyphTop, textFont, palette_types_enum::sprites_2, 0);
    Ped* pPed = pPlayer->GetPlayerPed();
    if (pPed)
    {
        wchar_t health[16];
        swprintf(health, L"%d%%", pPed->get_health());
        DrawTextRight(c, health, kRight, kHealthTop, textFont, palette_types_enum::sprites_2, 0);
    }
    const s16 ammoIdx = pPlayer->mCurrWeaponIdx;
    if (ammoIdx >= 0 && ammoIdx < 28 && pPlayer->mWeapons[ammoIdx])
    {
        DrawSprite(c, static_cast<s16>(ammoIdx + 85), kRight - 70.0f * kHudScale, kWeaponTop + 36.0f * kHudScale,
                   kWeaponIconSize, palette_types_enum::sprites_2, 0);
        if (ammoIdx != 20 && ammoIdx != 21)
        {
            wchar_t ammo[16];
            const u8 clips = pPlayer->mWeapons[ammoIdx]->get_ammo_clips();
            if (clips == 0xFF)
            {
                wcscpy(ammo, L"K.F.");
            }
            else
            {
                swprintf(ammo, L"%d", static_cast<s32>(clips));
            }
            DrawTextRight(c, ammo, kRight - 110.0f * kHudScale, kWeaponTop + 30.0f * kHudScale, textFont, palette_types_enum::font_remaps_8, 6);
        }
    }
    const s32 level = gHud_2B00->mWantedLevel.mCopLevel;
    for (s32 i = 0; i < (level > 6 ? 6 : level); i++)
    {
        const Hud_CopHead& head = gHud_2B00->mWantedLevel.mCopHeads[i];
        DrawSprite(c, static_cast<s16>(head.mFrame + 14), kRight - kCopHeadSize * 0.5f - static_cast<f32>(i) * kCopHeadPitch,
                   kWantedTop + kCopHeadSize * 0.5f, kCopHeadSize, palette_types_enum::sprites_2, 0);
    }
    const f32 livesLeft = DrawCounterRight(c, pPlayer->mLives, kLivesRight, kLivesTop, kCounterScale);
    DrawSprite(c, 17, livesLeft - 6.4f, kLivesTop + 6.4f, 10.5f, palette_types_enum::sprites_2, 0);
    const f32 multLeft = DrawCounterRight(c, pPlayer->mMultipliers, kLivesRight, kMultTop, kCounterScale);
    DrawSprite(c, 18, multLeft - 6.4f, kMultTop + 6.4f, 10.5f, palette_types_enum::sprites_2, 0);
}
#endif

// The right edge of the texts at the bottom right: left of the touch controls' buttons, which would cover them.
f32 BottomRight(const Canvas& c, f32 right)
{
#if defined(GTA2_TOUCH_CONTROLS)
    return fminf(right, PortTouch::GameButtonsLeft() - 6.0f * c.mUi);
#else
    (void)c;
    return right;
#endif
}

void DrawBottomNames(const Canvas& c, s16 zoneFont, s16 carFont)
{
    const Hud_MapZone& zone = gHud_2B00->mZoneName;
    const Hud_CarName& car = gHud_2B00->mCarName;
    const bool zoneShown = zone.mTimer != 0 && zone.mWstr[0];
    const bool carShown = car.mDisplayTime > 0 && car.mCarName[0];
    if (!zoneShown && !carShown)
    {
        return;
    }
    const f32 nameUi = c.mUi * kNameScale;
    const f32 zoneLine = static_cast<f32>(GetLineSpacingFromFontType_5D7700_inlined(static_cast<u16>(zoneFont))) * nameUi;
    const f32 carLine = static_cast<f32>(GetLineSpacingFromFontType_5D7700_inlined(static_cast<u16>(carFont))) * nameUi;
    // Stacked up from the bottom right corner of the safe area.
    const f32 right = BottomRight(c, c.mRight);
    f32 y = c.mBottom - kMarginBottom * c.mUi;
    if (carShown)
    {
        y -= carLine;
        s32 t = car.mDisplayTime;
        s32 a = 31;
        if (t > 100)
        {
            a = (120 - t) * 31 / 20;
        }
        else if (t < 40)
        {
            a = t * 31 / 40;
        }
        a = a < 0 ? 0 : (a > 31 ? 31 : a);
        DrawTextScreen(right, y, car.mCarName, carFont, nameUi, palette_types_enum::sprites_2, 0, a < 31, static_cast<u8>(a));
        y -= 2.0f * c.mUi;
    }
    if (zoneShown)
    {
        y -= zoneLine;
        DrawTextScreen(right, y, zone.mWstr, zoneFont, nameUi, palette_types_enum::sprites_2, 0, zone.mAlphaFlag != 0,
                       static_cast<u8>(zone.mTransparency));
    }
}
#if defined(GTA2_PORT_SDL)
// reG2-3D: GitHub #218 — SPEEDOMETER: the speed of the player's vehicle in km/h. The game's velocity is in cells per
// logic step (30 a second); a cell is about kCellMetres long. Smoothed so the digits do not flicker frame to frame.
const f32 kSpeedCellMetres = 2.2f;
const f32 kSpeedTick = 1.0f / 30.0f;

void DrawSpeedometer(const Canvas& c, Player* pPlayer, s16 textFont, f32 dt)
{
    static f32 sShown;
    // A remote-controlled car has a driver of its own
    Ped* pPed = pPlayer->IsRemoteControlActive() ? pPlayer->GetActivePed() : pPlayer->GetPlayerPed();
    Car* pCar = pPed ? pPed->mCar : NULL;
    // GetVelocity stays 0 for a train's carriage, the lead car moves it
    const Fix16 velocity = !pCar ? Fix16(0) : pCar->IsTrainModel() ? pCar->GetCarLinearSpeed() : pCar->GetVelocity();
    f32 kmh = velocity.ToFloat() / kSpeedTick * kSpeedCellMetres * 3.6f;
    // REG2_3D_SPEEDTEST=<km/h>: the speedometer shows that value even on foot (a test switch, like the other ones).
    const char* pTest = getenv("REG2_3D_SPEEDTEST");
    if (!pCar && pTest && *pTest)
    {
        kmh = static_cast<f32>(atof(pTest));
    }
    else if (!pCar)
    {
        sShown = 0.0f;
        return;
    }
    const f32 k = dt > 0.0f ? 1.0f - expf(-dt / 0.12f) : 1.0f;
    sShown += (kmh - sShown) * k;
    if (getenv("REG2_HUDDBG"))
    {
        static int sN;
        if ((sN++ % 30) == 0)
        {
            fprintf(stderr, "[hud] inCar %d velocity %.4f -> %.1f km/h (shown %.1f)\n", pCar ? 1 : 0,
                    velocity.ToFloat(), kmh, sShown);
        }
    }
    wchar_t text[24];
    swprintf(text, L"%d KM/H", static_cast<s32>(sShown + 0.5f));
    const f32 ui = c.mUi * kNameScale;
    const f32 right = BottomRight(c, c.X(kRight));
    // Above both names of DrawBottomNames and a mission text of two lines
    f32 top = c.mBottom - (kMarginBottom + 58.0f) * c.mUi;
    const Hud_Brief& brief = gHud_2B00->mBrief;
    if (brief.mCurrBriefs)
    {
        // Above a longer one too, where its lines reach this corner (a narrow screen, a large HUD SCALE)
        PortUiCentred centred;
        const f32 left = right - static_cast<f32>(Frontend::GetMaxTextWidth(text, static_cast<u16>(textFont))) * ui;
        if (UI_X(Fix16(640)).ToFloat() > left)
        {
            const f32 line = static_cast<f32>(GetLineSpacingFromFontType_5D7700_inlined(static_cast<u16>(textFont)));
            top = fminf(top, c.mBottom - ((static_cast<f32>(brief.mNumLines) + kNameScale) * line + 2.0f) * c.mUi);
        }
    }
    DrawTextScreen(right, top, text, textFont, ui, palette_types_enum::sprites_2, 0);
}

// reG2-3D: GitHub #161 — DAMAGE FLASH: a red pulse at the screen's edges when the player's health drops.
void DrawDamageEdge(f32 alpha)
{
    const f32 w = static_cast<f32>(gViewCamera->mScreenPxWidth);
    const f32 h = static_cast<f32>(gViewCamera->mScreenPxHeight);
    const f32 t = (w < h ? w : h) * 0.16f;
    const u32 strong = PortMinimap::Rgba(0.85f, 0.06f, 0.06f, alpha);
    const u32 none = PortMinimap::Rgba(0.85f, 0.06f, 0.06f, 0.0f);
    // four strips: x0, y0, x1, y1, x2, y2, x3, y3, outer colour, inner colour
    const f32 strips[4][8] = {
        {0, 0, w, 0, w, t, 0, t},
        {0, h, w, h, w, h - t, 0, h - t},
        {0, 0, 0, h, t, h, t, 0},
        {w, 0, w, h, w - t, h, w - t, 0},
    };
    f32 xyuv[4 * 6 * 4];
    u32 colours[4 * 6];
    s32 n = 0;
    for (s32 i = 0; i < 4; i++)
    {
        const f32* r = strips[i];
        const s32 order[6] = {0, 1, 2, 0, 2, 3};
        const u32 edge[4] = {strong, strong, none, none};
        for (s32 v = 0; v < 6; v++)
        {
            const s32 c = order[v];
            xyuv[n * 4 + 0] = r[c * 2 + 0];
            xyuv[n * 4 + 1] = r[c * 2 + 1];
            xyuv[n * 4 + 2] = 0.0f;
            xyuv[n * 4 + 3] = 0.0f;
            colours[n] = edge[c];
            n++;
        }
    }
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, n);
}

void DrawDamageFlash()
{
    static const Player* sPlayer;
    static s16 sLastHealth = -1;
    static f32 sFlash;
    static unsigned sLastMs;
    const unsigned now = SDL_GetTicks();
    const f32 dt = sLastMs ? (now - sLastMs) / 1000.0f : 0.0f;
    sLastMs = now;
    Player* pPlayer = gGame_0x40->mLocalPlayer;
    Ped* pPed = pPlayer ? pPlayer->GetPlayerPed() : NULL;
    const s16 health = pPed ? static_cast<s16>(pPed->get_health()) : 0;
    if (pPlayer != sPlayer || sLastHealth < 0 || health > sLastHealth + 50)
    {
        sPlayer = pPlayer;
        sLastHealth = health;
        sFlash = 0.0f;
    }
    if (health < sLastHealth)
    {
        sFlash += static_cast<f32>(sLastHealth - health) / 100.0f * 1.2f + 0.12f;
        if (sFlash > 1.0f)
        {
            sFlash = 1.0f;
        }
    }
    sLastHealth = health;
    if (sFlash > 0.0f)
    {
        sFlash -= dt * 1.6f;
        if (sFlash < 0.0f)
        {
            sFlash = 0.0f;
        }
    }
    // REG2_3D_FLASHTEST=<0..1>: the flash at that strength, to look at it without being shot (a test switch).
    if (const char* pTest = getenv("REG2_3D_FLASHTEST"))
    {
        sFlash = static_cast<f32>(atof(pTest));
    }
    if (!PortSettings::DamageFlash() || sFlash <= 0.01f || !gViewCamera)
    {
        return;
    }
    // reG2-3D (PLAN-VR): the HUD hangs in the headset as a sheet, and its edges are not the view's: the eyes redden.
    if (PortVR::EyesReady())
    {
        PortVR::SetHurt(sFlash);
        return;
    }
    DrawDamageEdge(0.55f * sFlash);
}
#else
void DrawSpeedometer(const Canvas&, Player*, s16, f32)
{
}

void DrawDamageFlash()
{
}
#endif
} // namespace

#if defined(REG2_VR)
#include "../vr/vr_wrist.inl"
#endif

bool Active()
{
    if (PortVRPlay::WristHud()) // reG2-3D (PLAN-VR): the wrists have the numbers, whatever HUD STYLE says
    {
        return gGame_0x40 && gGame_0x40->mLocalPlayer;
    }
    return PortSettings::HudStyleNew() && gGame_0x40 && gGame_0x40->mLocalPlayer && !bStartNetworkGame;
}

void Draw(s16 textFont, s16 zoneFont, s16 carFont)
{
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    if (!Active() || !pPlayer || !gHud_2B00 || !gViewCamera || !gGtx_0x106C || !gTextureCache_15D8)
    {
        return;
    }
#if defined(REG2_VR)
    if (PortVRPlay::WristHud()) // reG2-3D (PLAN-VR)
    {
        sWristFont = textFont;
        DrawBottomNames(MakeCanvas(), zoneFont, carFont);
        DrawWristHint();
        return;
    }
#endif
    // reG2-3D (turn 843): the top right group at the group's own scale, the bottom names at the HUD's
    const Canvas c = MakeGroupCanvas();
#if defined(GTA2_PORT_SDL)
    DrawWeaponSa(c, pPlayer, textFont);
    DrawClockSa(c);
    DrawMoneySa(c, pPlayer);
    DrawBarsSa(c, pPlayer);
    DrawWantedSa(c);
    DrawLivesSa(c, pPlayer);
    DrawPowerUpsSa(c, pPlayer);
    DrawGangRespectSa();
#else
    DrawFallback(c, pPlayer, textFont);
#endif
    DrawBottomNames(MakeCanvas(), zoneFont, carFont);
}

// reG2-3D: the port's own HUD overlays in both HUD styles (GitHub #218 SPEEDOMETER, #161 DAMAGE FLASH).
void DrawOverlays(s16 textFont)
{
#if defined(GTA2_PORT_SDL)
    if (!gGame_0x40 || !gGame_0x40->mLocalPlayer)
    {
        return;
    }
    Player* pPlayer = gGame_0x40->mLocalPlayer;
    DrawDamageFlash(); // reG2-3D: GitHub #161
    if (PortSettings::Speedometer() && gViewCamera && !PortVRPlay::WristHud()) // reG2-3D: GitHub #218
    {
        static unsigned sLastMs;
        const unsigned now = SDL_GetTicks();
        const f32 dt = sLastMs ? (now - sLastMs) / 1000.0f : 0.0f;
        sLastMs = now;
        DrawSpeedometer(MakeCanvas(), pPlayer, textFont, dt);
    }
#else
    (void)textFont;
#endif
}

} // namespace PortHudSa

#endif
