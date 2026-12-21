// The GTA San Andreas style HUD (HUD STYLE: NEW), after gennariarmando/classic-hud's SA layout: the weapon frame and
// its ammo to the left of the clock, the clock, the armor and health bars and the green cash in the top right corner,
// built from the game's own sprites and digit art (hud_sa.hpp). The radar stays the game's own.
#include "hud_sa.hpp"

#if defined(GTA2_PORT)

#include "Camera.hpp"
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
// The digit atlas: digits 0-9 from user sprite 158's rows at 11x20 each and the $ from sprite 16 at 12x22, recoloured
// white or green with a black outline (the 8-bit art has the outline as its darkest palette entries).
const s32 kAtlasW = 122;
const s32 kAtlasH = 22;

u32 Recolour(bool green, u32 colour)
{
    const f32 r = static_cast<f32>((colour >> 16) & 0xFF);
    const f32 g = static_cast<f32>((colour >> 8) & 0xFF);
    const f32 b = static_cast<f32>(colour & 0xFF);
    const f32 lum = 0.299f * r + 0.587f * g + 0.114f * b;
    if (lum < 80.0f)
    {
        return PortMinimap::Rgba(0.0f, 0.0f, 0.0f, 1.0f);
    }
    f32 t = (lum - 100.0f) / 100.0f;
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    if (green)
    {
        return PortMinimap::Rgba((48.0f + 24.0f * t) / 255.0f, (108.0f + 32.0f * t) / 255.0f, (38.0f + 20.0f * t) / 255.0f, 1.0f);
    }
    const f32 v = (230.0f + 25.0f * t) / 255.0f;
    return PortMinimap::Rgba(v, v, v, 1.0f);
}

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

void BlitRecoloured(const SpriteArt& src, s32 sx, s32 sy, s32 w, s32 h, std::vector<u32>& dst, s32 dstW, s32 dstH, s32 dstX, s32 dstY,
                    s32 scale, bool green)
{
    for (s32 y = 0; y < h; y++)
    {
        for (s32 x = 0; x < w; x++)
        {
            const s32 px = sx + x, py = sy + y;
            if (px < 0 || py < 0 || px >= src.mWidth || py >= src.mHeight)
            {
                continue;
            }
            // Sprite pages are 256 pixels wide.
            const u8 index = src.mpData[py * 256 + px];
            const u32 colour = index ? Recolour(green, src.mpPalette[static_cast<s32>(index) * 64]) : 0u;
            for (s32 dy = 0; dy < scale; dy++)
            {
                for (s32 dx = 0; dx < scale; dx++)
                {
                    const s32 ox = dstX + x * scale + dx, oy = dstY + y * scale + dy;
                    if (ox >= 0 && oy >= 0 && ox < dstW && oy < dstH)
                    {
                        dst[static_cast<size_t>(oy) * dstW + ox] = colour;
                    }
                }
            }
        }
    }
}

void BuildDigitPictures(PortMinimap::Slot slot, bool green)
{
    SpriteArt digits, dollar;
    if (!UserSpriteArt(158, &digits) || !UserSpriteArt(16, &dollar))
    {
        return;
    }
    const s32 dollarW = dollar.mWidth < 12 ? dollar.mWidth : 12;
    const s32 dollarH = dollar.mHeight < 22 ? dollar.mHeight : 22;
    for (s32 s = 0; s < 2; s++)
    {
        const s32 scale = s + 1;
        PortMinimap::Picture& p = PortMinimap::sPictures[slot][s];
        p.mWidth = kAtlasW * scale;
        p.mHeight = kAtlasH * scale;
        p.mPixels.assign(static_cast<size_t>(p.mWidth) * p.mHeight, 0u);
        for (s32 d = 0; d < 10; d++)
        {
            // The strip holds the digits 9 down to 0 in rows 1 to 10, 20 rows each.
            const s32 srcY = 20 * (10 - d);
            BlitRecoloured(digits, 0, srcY, 11, 20, p.mPixels, p.mWidth, p.mHeight, d * 11 * scale, 1 * scale, scale, green);
        }
        BlitRecoloured(dollar, 0, 0, dollarW, dollarH, p.mPixels, p.mWidth, p.mHeight, 110 * scale, 0, scale, green);
        p.mVersion++;
    }
}

void EnsureDigitPictures()
{
    static const gtx_0x106C* spBuiltFor;
    if (spBuiltFor == gGtx_0x106C && PortMinimap::sPictures[PortMinimap::kHudDigitsWhiteSlot][0].mWidth)
    {
        return;
    }
    spBuiltFor = gGtx_0x106C;
    BuildDigitPictures(PortMinimap::kHudDigitsWhiteSlot, false);
    BuildDigitPictures(PortMinimap::kHudDigitsGreenSlot, true);
}

// A rectangle of the layout given in layout coordinates.
void LayoutRect(const Canvas& c, f32 left, f32 top, f32 right, f32 bottom, u32 rgba)
{
    PortMinimap::DrawRect(c.X(left), c.Y(top), c.X(right), c.Y(bottom), rgba);
}

// A slice of the digit atlas in layout coordinates, scale layout pixels to a source pixel (2 for the big digits).
void DrawAtlasGlyph(const Canvas& c, PortMinimap::Slot slot, s32 atlasX, s32 atlasY, s32 glyphW, s32 glyphH, f32 layoutLeft,
                    f32 layoutTop, f32 scale)
{
    const s32 pScale = c.mUi >= 1.5f ? 1 : 0;
    const PortMinimap::Picture& p = PortMinimap::sPictures[slot][pScale];
    if (p.mWidth <= 0 || p.mHeight <= 0)
    {
        return;
    }
    const f32 u0 = static_cast<f32>(atlasX) / static_cast<f32>(kAtlasW);
    const f32 v0 = static_cast<f32>(atlasY) / static_cast<f32>(kAtlasH);
    const f32 u1 = static_cast<f32>(atlasX + glyphW) / static_cast<f32>(kAtlasW);
    const f32 v1 = static_cast<f32>(atlasY + glyphH) / static_cast<f32>(kAtlasH);
    const f32 l = c.X(layoutLeft), t = c.Y(layoutTop);
    const f32 w = glyphW * scale * c.mUi, h = glyphH * scale * c.mUi;
    const f32 xyuv[24] = {l, t, u0, v0, l + w, t, u1, v0, l + w, t + h, u1, v1,
                          l, t, u0, v0, l + w, t + h, u1, v1, l, t + h, u0, v1};
    const u32 white = PortMinimap::Rgba(1.0f, 1.0f, 1.0f, 1.0f);
    const u32 colours[6] = {white, white, white, white, white, white};
    PortMinimap::DrawPicture(slot, pScale, xyuv, colours, 6);
}

void DrawDigitGlyph(const Canvas& c, PortMinimap::Slot slot, s32 digit, f32 layoutLeft, f32 layoutTop, f32 scale)
{
    if (digit < 0 || digit > 9)
    {
        return;
    }
    DrawAtlasGlyph(c, slot, digit * 11, 1, 11, 20, layoutLeft, layoutTop, scale);
}

void DrawDollar(const Canvas& c, PortMinimap::Slot slot, f32 layoutLeft, f32 layoutTop, f32 scale)
{
    DrawAtlasGlyph(c, slot, 110, 0, 12, 22, layoutLeft, layoutTop, scale);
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
void DrawGangRespectSa()
{
    if (!gGangPool_CA8 || !gGame_0x40 || !gpRng)
    {
        return;
    }
    EnsureGangColours();
    const Canvas corner = MakeCornerCanvas();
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
        DrawSprite(corner, static_cast<s16>(colourIdx + 64), kGangLeft + kGangIcon * 0.5f, rowTop + kGangRow * 0.5f, kGangIcon,
                   palette_types_enum::sprites_2, 0);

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

void DrawClockSa(const Canvas& c)
{
    if (!PortSettings::Clock())
    {
        return;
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
        DrawDigitGlyph(c, PortMinimap::kHudDigitsWhiteSlot, digits[i], x, kClockGlyphTop, kDigitScale);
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
    const f32 dollarW = 12.0f * kDigitScale;
    const f32 totalW = dollarW + static_cast<f32>(count) * digitW;
    f32 x = kRight - totalW;
    DrawDollar(c, PortMinimap::kHudDigitsGreenSlot, x, kMoneyDollarTop, kDigitScale);
    x += dollarW;
    for (s32 i = 0; i < count; i++)
    {
        const s32 d = text[i] >= L'0' && text[i] <= L'9' ? text[i] - L'0' : 0;
        DrawDigitGlyph(c, PortMinimap::kHudDigitsGreenSlot, d, x, kMoneyDigitTop, kDigitScale);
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
    if (ammo == 0xFF)
    {
        const wchar_t* kFree = L"K.F.";
        const f32 scale = kAmmoScale;
        const f32 width = static_cast<f32>(Frontend::GetMaxTextWidth(const_cast<wchar_t*>(kFree), static_cast<u16>(textFont))) * scale;
        const f32 line = static_cast<f32>(GetLineSpacingFromFontType_5D7700_inlined(static_cast<u16>(textFont))) * scale;
        DrawString(kFree, Fix16(c.X(centreX - width * 0.5f)), Fix16(c.Y(rowCentre) - line * 0.5f * c.mUi), static_cast<u16>(textFont),
                   Fix16(scale * c.mUi), palette_types_enum::font_remaps_8, 8, 0, 0);
        return;
    }
    wchar_t text[8];
    swprintf(text, L"%d", static_cast<s32>(ammo));
    s32 count = 0;
    while (text[count])
    {
        count++;
    }
    const f32 digitW = 11.0f * kAmmoScale;
    f32 x = centreX - static_cast<f32>(count) * digitW * 0.5f;
    const f32 top = rowCentre - 10.0f * kAmmoScale;
    for (s32 i = 0; i < count; i++)
    {
        const s32 d = text[i] >= L'0' && text[i] <= L'9' ? text[i] - L'0' : 0;
        DrawDigitGlyph(c, PortMinimap::kHudDigitsWhiteSlot, d, x, top, kAmmoScale);
        x += digitW;
    }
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
        DrawTextScreen(c.mRight, y, car.mCarName, carFont, nameUi, palette_types_enum::sprites_2, 0, a < 31, static_cast<u8>(a));
        y -= 2.0f * c.mUi;
    }
    if (zoneShown)
    {
        y -= zoneLine;
        DrawTextScreen(c.mRight, y, zone.mWstr, zoneFont, nameUi, palette_types_enum::sprites_2, 0, zone.mAlphaFlag != 0,
                       static_cast<u8>(zone.mTransparency));
    }
}
} // namespace

bool Active()
{
    return PortSettings::HudStyleNew() && gGame_0x40 && gGame_0x40->mLocalPlayer && !bStartNetworkGame;
}

void Draw(s16 textFont, s16 zoneFont, s16 carFont)
{
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    if (!Active() || !pPlayer || !gHud_2B00 || !gViewCamera || !gGtx_0x106C || !gTextureCache_15D8)
    {
        return;
    }
    const Canvas c = MakeCanvas();
#if defined(GTA2_PORT_SDL)
    EnsureDigitPictures();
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
    DrawBottomNames(c, zoneFont, carFont);
}

} // namespace PortHudSa

#endif
