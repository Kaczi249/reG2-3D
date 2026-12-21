#include "day_night.hpp"
#include "explored.hpp"
#include "saves.hpp"
#include "Camera.hpp"
#include "Draw.hpp"
#include "TextureCache.hpp"
#include "gbh_graphics.hpp"
#include "gtx_0x106C.hpp"
#include "rng.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include "winmain.hpp"

#if defined(GTA2_PORT_SDL)
void port_SetAmbient(f32 r, f32 g, f32 b, f32 lights);
#endif

namespace PortDayNight
{
namespace
{
// Ticks of 33 ms.
const u32 kTicksPerMinute = 60000 / 33;

// 1 by day, 0 by night, as of the frame's SetAmbient.
f32 sDay;
// The share of their light the lights give, as of the frame's SetAmbient.
f32 sLights;
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D lighting reads the level's clock and ambient
// The level's own ambient, as MapRenderer hands it in: what the top-down tiles are multiplied by at full darkness.
f32 sAmbient;

f32 SmoothStep(f32 from, f32 to, f32 x)
{
    f32 t = (x - from) / (to - from);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

// The hour the level started at, in minutes from midnight; -1 for START TIME.
s32 sSavedMinute = -1;

// The time of day in [0, 1).
f32 DayFraction(u32* pMinute = NULL)
{
    const u32 dayTicks = PortSettings::DayLength() * kTicksPerMinute;
    const u32 startMinute = sSavedMinute >= 0 ? sSavedMinute : PortSettings::StartTime() * 60;
    const u32 tick = (static_cast<u32>(gpRng->get_cur_rng()) + startMinute * dayTicks / 1440) % dayTicks;
    if (pMinute)
    {
        *pMinute = tick * 1440 / dayTicks;
    }
    return static_cast<f32>(tick) / dayTicks;
}

// Dawn from 5 to 7, dusk from 18 to 20; exactly 1 by day and 0 by night.
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D lighting reads the level's clock and ambient
f32 DaylightAtHour(f32 hour)
{
    return SmoothStep(5.0f, 7.0f, hour) - SmoothStep(18.0f, 20.0f, hour);
}

f32 Daylight()
{
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D lighting reads the level's clock and ambient
    return DaylightAtHour(24.0f * DayFraction());
}

// The clock: the money's digits (user sprite 158, rows 9 to 0 under a blank one) at 3/4 of their size,
// left of the money, its colon two squares cut from the 0's left side. reG2-3D: the GTA San Andreas HUD
// (HUD STYLE: NEW) puts it in the top right corner instead.
const s16 kMoneyDigits = 158;
const f32 kClockScale = 0.75f;
const f32 kClockRight = 484.0f;
const f32 kClockY = 14.0f;
// reG2-3D: HUD STYLE NEW's clock position in the top right corner.
const f32 kClockSaRight = 632.0f;
const f32 kClockSaY = 15.0f;
const s32 kClockSlots = 5;
TextureCache* spClockCache;
s16 sClockSlot;

// reG2-3D: in the layout's coordinates, its right edge anchored to screenRight for the whole group (rightLayout is
// that edge's layout x), so the clock keeps its distance from the right edge on any screen shape.
void DrawGlyph(s32 slot, s32 row, s32 width, s32 height, f32 x, f32 y, f32 screenRight, f32 rightLayout)
{
    STexture* pTexture = gTextureCache_15D8->GetDigitTexture(sClockSlot + slot, row, height);
    // reG2-3D: anchored to the group's right edge.
    const Fix16 screenX = Fix16(screenRight - (rightLayout - x) * gViewCamera->mUiScale.ToFloat());
    DrawTexture(pTexture, screenX, UI_Y(Fix16(y)), width, height, Ang16(0), gViewCamera->mUiScale * Fix16(kClockScale), 0, 0);
}

// A car's sprite masks are cached by its delta flags only, with or without its lights apart (Lit), so
// they are built again when that changes, as the game does when LIGHTING changes.
void SetDay(f32 day)
{
    if ((day < 1.0f) != (sDay < 1.0f) && gSpriteMaskCache)
    {
        gSpriteMaskCache->InvalidateAllMasks();
    }
    sDay = day;
}
} // namespace

// reG2-3D: the level's clock as an hour in [0, 24), for the 3D lighting and the water.
f32 Hour()
{
    return 24.0f * DayFraction();
}

// reG2-3D: the level's own ambient and the cycle's daylight curve, for the 3D lighting (day_night3d.cpp), which is
// computed from these so the two views cannot drift apart.
f32 AmbientLevel()
{
    return sAmbient;
}

f32 DaylightAt(f32 hour)
{
    return DaylightAtHour(hour);
}

void Start(const char_type* pSaveName)
{
    sSavedMinute = -1;
    struct
    {
        u8 mExplored[PortExplored::kBytes];
        u16 mMinute;
    } extra;
    if (pSaveName && *pSaveName && PortSaves::IsValid(pSaveName) &&
        PortSaves::ReadExtra(pSaveName, &extra, PortExplored::kBytes + sizeof(extra.mMinute)) ==
            PortExplored::kBytes + sizeof(extra.mMinute) &&
        extra.mMinute < 1440)
    {
        sSavedMinute = extra.mMinute;
    }
}

void ForgetSavedHour()
{
    sSavedMinute = -1;
}

u16 Minute()
{
    if (!gpRng)
    {
        return static_cast<u16>(sSavedMinute >= 0 ? sSavedMinute : PortSettings::StartTime() * 60);
    }
    u32 minute;
    DayFraction(&minute);
    return static_cast<u16>(minute);
}

void SetAmbient(f32 ambient)
{
#if defined(GTA2_PORT_SDL)
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D lighting reads the level's clock and ambient
    sAmbient = ambient;
    // A network game: the original's lighting, not each player's own cycle (some at night, some by day)
    if (!PortSettings::DayNightCycle() || !gpRng || bStartNetworkGame)
    {
        // reG2-3D (turn 371): NOON (gLighting off) is full day, not full night: its tile shader takes the face shade through
        // the unlit ambient term (1 - lights), the same way the cycle's midday does (night = 0), so the modern
        // top-down pass matches the 3D view's flat ambient. DUSK keeps its lights at full strength.
        SetDay(0.0f);
        sLights = gLighting ? 1.0f : 0.0f; // reG2-3D (turn 371): NOON is day (0), DUSK full lights (1)
        port_SetAmbient(ambient, ambient, ambient, sLights);
        return;
    }
    SetDay(Daylight());
    const f32 night = 1.0f - sDay;
    sLights = night;
    const f32 warm = 4.0f * sDay * night;
    const f32 level = ambient * night + sDay;
    port_SetAmbient(level * (1.0f + 0.10f * warm - 0.05f * night), level * (1.0f - 0.01f * warm - 0.02f * night),
                    level * (1.0f - 0.12f * warm + 0.06f * night), night);
#else
    pgbh_SetAmbient(ambient);
#endif
}

void DrawClock()
{
    if (!PortSettings::Clock() || !gpRng || !gTextureCache_15D8 || bStartNetworkGame)
    {
        return;
    }
    // The cache is new with each level, and its digit textures are handed out in turn.
    if (spClockCache != gTextureCache_15D8 || gTextureCache_15D8->mNextDigitIdx != sClockSlot + kClockSlots)
    {
        if (gTextureCache_15D8->mNextDigitIdx + kClockSlots > GTA2_COUNTOF(gTextureCache_15D8->mDigitTextures))
        {
            return;
        }
        sClockSlot = gTextureCache_15D8->RegisterDigits(kClockSlots, kMoneyDigits);
        spClockCache = gTextureCache_15D8;
    }
    const sprite_index* pSprite = gGtx_0x106C->get_sprite_index(gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::user_6, kMoneyDigits));
    const s32 w = pSprite->mWidth;
    const s32 h = pSprite->mHeight / 11;
    const s32 dot = (w + 2) / 3;
    u32 minute;
    DayFraction(&minute);
    const s32 digits[4] = {static_cast<s32>(minute / 600), static_cast<s32>(minute / 60 % 10), static_cast<s32>(minute % 60 / 10),
                           static_cast<s32>(minute % 10)};
    const f32 k = kClockScale;
    // reG2-3D: HUD STYLE NEW puts the clock in the top right corner.
    const bool saHud = PortSettings::HudStyleNew();
    const f32 rightLayout = saHud ? kClockSaRight : kClockRight;
    const f32 clockY = saHud ? kClockSaY : kClockY;
    const f32 screenRight = saHud ? UI_X(Fix16(kClockSaRight)).ToFloat() : UI_X(Fix16(640)).ToFloat();
    f32 x = rightLayout - k * (4 * w + 2 * dot);
    for (s32 i = 0; i < 4; i++)
    {
        if (i == 2)
        {
            const s32 row = 10 * h + (h - dot) / 2;
            // reG2-3D: HUD STYLE NEW's clock position.
            DrawGlyph(4, row, dot, dot, x + k * dot, clockY - k * dot, screenRight, rightLayout);
            DrawGlyph(4, row, dot, dot, x + k * dot, clockY + k * dot, screenRight, rightLayout);
            x += k * 2 * dot;
        }
        // reG2-3D: HUD STYLE NEW's clock position.
        DrawGlyph(i, ('9' + 1 - '0' - digits[i]) * h, w, h, x + k * w / 2, clockY, screenRight, rightLayout);
        x += k * w;
    }
}

f32 LightsShare()
{
    return gLighting ? sLights : 0.0f;
}

bool Lit()
{
    return gLighting && sDay < 1.0f;
}
} // namespace PortDayNight
