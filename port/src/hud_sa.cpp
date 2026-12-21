// The GTA San Andreas style HUD (HUD STYLE: NEW): the clock, cash, wanted level, health and armor bars, the weapon
// with its ammo, the lives and the multiplier in the top right, and the area and car names in the bottom right, all
// built from the game's own fonts and sprites (hud_sa.hpp). The radar stays the game's own (MINIMAP, MINIMAP STYLE).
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
#include "settings.hpp"
#include "TextureCache.hpp"
#include "Weapon.hpp"
#include "winmain.hpp"
#if defined(GTA2_PORT_SDL)
#include "minimap_internal.hpp"
#endif
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace PortHudSa
{
namespace
{
// The top right group's right edge and margins, in the 640x480 HUD layout.
const f32 kRight = 632.0f;
const f32 kMarginBottom = 10.0f;
// The cash's dollar and digits are tinted with the green user remap palette (user_remaps_7), as the player's
// score digits use the look's palette otherwise.
const s16 kMoneyGreen = 10;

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
f32 DrawCounterRight(const Canvas& c, const RollingDigitCounter& counter, f32 layoutRight, f32 layoutTop)
{
    if (!gTextureCache_15D8 || counter.mSpriteW == 0xFF)
    {
        return layoutRight;
    }
    const s32 spriteW = counter.mSpriteW;
    const s32 spriteH = counter.mSpriteHCalc;
    const s16 baseX = static_cast<s16>(layoutRight);
    const s16 baseY = static_cast<s16>(layoutTop);
    f32 currX = layoutRight;
    bool first = true;
    const f32 yDefault = layoutTop + static_cast<f32>(spriteH >> 1);
    for (s32 idx = counter.mNonUsedDigits; idx < RollingDigitCounter::kNumDigits; idx++)
    {
        const s32 offset = counter.mScrollOffsets[idx];
        const wchar_t shown = counter.mShownDigits[idx];
        if (first)
        {
            if (shown == '0' && idx != RollingDigitCounter::kNumDigits - 1 && !offset)
            {
                continue;
            }
            u8 height;
            if (shown != '0' || idx == RollingDigitCounter::kNumDigits - 1)
            {
                height = static_cast<u8>(spriteH);
            }
            else
            {
                height = static_cast<u8>(counter.mScrollOffsets[idx]);
            }
            const u16 v = static_cast<u16>(spriteH * (RollingDigitCounter::kDigitAfterNine - shown) - offset);
            currX = static_cast<f32>((spriteW >> 1) - spriteW * (RollingDigitCounter::kNumDigits - idx) + baseX);
            const f32 y = static_cast<f32>(baseY + static_cast<s8>(height) / 2);
            STexture* pTexture = gTextureCache_15D8->GetDigitTexture(idx + counter.mFirstDigitTextureIdx - counter.mNonUsedDigits, v, height);
            DrawTexture(pTexture, Fix16(c.X(currX)), Fix16(c.Y(y)), static_cast<u8>(spriteW), height, Ang16(0), Fix16(c.mUi), 0, 0);
            first = false;
        }
        else
        {
            const u16 v = static_cast<u16>(spriteH * (RollingDigitCounter::kDigitAfterNine - shown) - offset);
            const f32 x = static_cast<f32>((spriteW >> 1) - spriteW * (RollingDigitCounter::kNumDigits - idx) + baseX);
            STexture* pTexture = gTextureCache_15D8->GetDigitTexture(idx + counter.mFirstDigitTextureIdx - counter.mNonUsedDigits, v,
                                                                       static_cast<u16>(spriteH));
            DrawTexture(pTexture, Fix16(c.X(x)), Fix16(c.Y(yDefault)), static_cast<u8>(spriteW), static_cast<u8>(spriteH), Ang16(0),
                        Fix16(c.mUi), 0, 0);
        }
    }
    return currX - (spriteW >> 1);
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
// A SA style bar: black border, dark trough and a fill taking frac of its width, in layout coordinates.
void DrawBar(const Canvas& c, f32 layoutLeft, f32 layoutTop, f32 layoutWidth, f32 layoutHeight, f32 frac, f32 r, f32 g, f32 b)
{
    const f32 left = c.X(layoutLeft), right = c.X(layoutLeft + layoutWidth);
    const f32 top = c.Y(layoutTop), bottom = c.Y(layoutTop + layoutHeight);
    const f32 border = c.mUi;
    PortMinimap::DrawRect(left - border, top - border, right + border, bottom + border, PortMinimap::Rgba(0, 0, 0, 1.0f));
    PortMinimap::DrawRect(left, top, right, bottom, PortMinimap::Rgba(0.08f, 0.08f, 0.08f, 0.75f));
    if (frac > 0.0f)
    {
        if (frac > 1.0f)
        {
            frac = 1.0f;
        }
        PortMinimap::DrawRect(left, top, left + (right - left) * frac, bottom, PortMinimap::Rgba(r, g, b, 1.0f));
    }
}
#endif

// Puts the cash's digits in the SA green while the new HUD draws, and the player's own colour back afterwards (the
// level starts each digit counter's textures again, so the pointer to the cache is watched too).
void ApplyMoneyColour(Player* pPlayer, bool active)
{
    static bool sColoured;
    static Player* spColoured;
    static TextureCache* spCache;
    if (!pPlayer)
    {
        return;
    }
    if (active)
    {
        if (!sColoured || spColoured != pPlayer || spCache != gTextureCache_15D8)
        {
            pPlayer->mScores.GetScoreDigits()->ColorDigits(palette_types_enum::user_remaps_7, kMoneyGreen);
            sColoured = true;
            spColoured = pPlayer;
            spCache = gTextureCache_15D8;
        }
        return;
    }
    if (sColoured)
    {
        if (spColoured == pPlayer)
        {
            pPlayer->mScores.GetScoreDigits()->ColorDigits(pPlayer->mHudPaletteType, pPlayer->mHudPalette);
        }
        sColoured = false;
        spColoured = NULL;
        spCache = NULL;
    }
}

void DrawWanted(const Canvas& c)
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
        const f32 x = kRight - 7.5f - static_cast<f32>(count - 1 - i) * 17.0f;
        DrawSprite(c, static_cast<s16>(head.mFrame + 14), x, 63.0f + static_cast<f32>(head.mHeight), 17.0f,
                   palette_types_enum::sprites_2, 0);
    }
}

void DrawCash(const Canvas& c, Player* pPlayer)
{
    const f32 left = DrawCounterRight(c, *pPlayer->mScores.GetScoreDigits(), kRight, 28.0f);
    DrawSprite(c, 16, left - 9.0f, 38.0f, 22.0f, palette_types_enum::user_remaps_7, kMoneyGreen);
}

void DrawStats(const Canvas& c, Player* pPlayer)
{
    const f32 kBarLeft = kRight - 90.0f;
    const f32 kBarWidth = 90.0f;
    const f32 kBarHeight = 6.0f;
    Ped* pPed = pPlayer->GetPlayerPed();
    if (pPed)
    {
        DrawSprite(c, 113, kBarLeft - 9.0f, 81.0f, 14.0f, palette_types_enum::sprites_2, 0);
        const s32 health = pPed->get_health();
        const f32 frac = health <= 0 ? 0.0f : (health >= 100 ? 1.0f : static_cast<f32>(health) / 100.0f);
#if defined(GTA2_PORT_SDL)
        DrawBar(c, kBarLeft, 78.0f, kBarWidth, kBarHeight, frac, 0.86f, 0.12f, 0.10f);
#endif
    }
    const u16 armor = pPlayer->mPowerUpTimers[power_up_indices::Armor_3];
    if (armor)
    {
        DrawSprite(c, 144, kBarLeft - 9.0f, 91.0f, 14.0f, palette_types_enum::sprites_2, 0);
        const f32 frac = armor >= 10 ? 1.0f : static_cast<f32>(armor) / 10.0f;
#if defined(GTA2_PORT_SDL)
        DrawBar(c, kBarLeft, 88.0f, kBarWidth, kBarHeight, frac, 0.80f, 0.82f, 0.86f);
#endif
    }
}

void DrawWeapon(const Canvas& c, Player* pPlayer, s16 textFont)
{
    const s16 ammoIdx = pPlayer->mCurrWeaponIdx;
    if (ammoIdx < 0 || ammoIdx >= 28 || !pPlayer->mWeapons[ammoIdx])
    {
        return;
    }
    const s16 sprite = static_cast<s16>(ammoIdx + 85);
    s32 width = 0, height = 0;
    if (!SpriteSize(sprite, &width, &height))
    {
        return;
    }
    // As tall as the largest weapon icon, keeping the icon's shape.
    const f32 size = 40.0f;
    const f32 drawnWidth = static_cast<f32>(width) * size / static_cast<f32>(width > height ? width : height);
    const f32 centreY = 120.0f;
    DrawSprite(c, sprite, kRight - drawnWidth * 0.5f, centreY, size, palette_types_enum::sprites_2, 0);
    if (ammoIdx == 20 || ammoIdx == 21)
    {
        return;
    }
    const u8 ammo = pPlayer->mWeapons[ammoIdx]->get_ammo_clips();
    wchar_t text[16];
    if (ammo == 0xFF)
    {
        wcscpy(text, L"K.F.");
    }
    else
    {
        swprintf(text, L"%d", ammo);
    }
    const f32 line = static_cast<f32>(GetLineSpacingFromFontType_5D7700_inlined(static_cast<u16>(textFont))) * c.mUi;
    DrawTextRight(c, text, kRight - drawnWidth - 6.0f, centreY - line * 0.5f / c.mUi, textFont, palette_types_enum::font_remaps_8, 6);
}

void DrawLives(const Canvas& c, Player* pPlayer)
{
    const f32 livesLeft = DrawCounterRight(c, pPlayer->mLives, kRight, 146.0f);
    DrawSprite(c, 17, livesLeft - 7.0f, 152.0f, 10.0f, palette_types_enum::sprites_2, 0);
    const f32 multLeft = DrawCounterRight(c, pPlayer->mMultipliers, kRight, 162.0f);
    DrawSprite(c, 18, multLeft - 7.0f, 168.0f, 10.0f, palette_types_enum::sprites_2, 0);
}

void DrawPowerUps(const Canvas& c, Player* pPlayer)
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
        DrawSprite(c, static_cast<s16>(i + 141), kRight - 8.0f - static_cast<f32>(slot) * 18.0f, 184.0f, 16.0f,
                   palette_types_enum::sprites_2, 0);
        slot++;
    }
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
    const f32 zoneLine = static_cast<f32>(GetLineSpacingFromFontType_5D7700_inlined(static_cast<u16>(zoneFont))) * c.mUi;
    const f32 carLine = static_cast<f32>(GetLineSpacingFromFontType_5D7700_inlined(static_cast<u16>(carFont))) * c.mUi;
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
        DrawTextScreen(c.mRight, y, car.mCarName, carFont, c.mUi, palette_types_enum::sprites_2, 0, a < 31, static_cast<u8>(a));
        y -= 2.0f * c.mUi;
    }
    if (zoneShown)
    {
        y -= zoneLine;
        DrawTextScreen(c.mRight, y, zone.mWstr, zoneFont, c.mUi, palette_types_enum::sprites_2, 0, zone.mAlphaFlag != 0,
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
    const bool active = Active();
    ApplyMoneyColour(pPlayer, active);
    if (!active || !pPlayer || !gHud_2B00 || !gViewCamera || !gGtx_0x106C || !gTextureCache_15D8)
    {
        return;
    }
    const Canvas c = MakeCanvas();
    DrawWanted(c);
    DrawCash(c, pPlayer);
    DrawStats(c, pPlayer);
    DrawWeapon(c, pPlayer, textFont);
    DrawLives(c, pPlayer);
    DrawPowerUps(c, pPlayer);
    DrawBottomNames(c, zoneFont, carFont);
}

} // namespace PortHudSa

#endif
