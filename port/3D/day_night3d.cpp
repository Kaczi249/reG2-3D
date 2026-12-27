// reG2-3D: the level's lighting as the 3D view needs it.
//
// The 3D view does not keep a clock or a sun of its own: it asks for the numbers the top-down view has this frame
// (the ambient its tiles are multiplied by, how much of that is daylight, how much of the level's own lights shows)
// and builds its light from them, so the two views cannot show different times of day. The cycle's curve and the
// level's ambient stay in day_night.cpp; this is only the arithmetic that combines them for the 3D side.
//
// Turn 851: with MODERN LIGHTING on (the shader), the level's own ambient — MapRenderer::mAmbient, what a map's
// script sets with SET_AMBIENT — is the original renderer's light and is not read any more: the ambient is ours
// (OwnAmbient), a white noon, the low sun's warm half-light and a cool moonlit night at our own level
// (REG2_3D_NIGHTAMBIENT), and both the 3D frame (uAmbientLight) and the top-down scene (uAmbient) are built from
// it, so the two views stay one picture. REG2_3D_OWNLIGHT=0 returns the level's ambient for an A/B; with the
// shader off the original's lighting is untouched.

#include "day_night.hpp"
#include "lighting3d.hpp"
#include "rng.hpp"
#include "settings.hpp"
#include "winmain.hpp"

#include <stdlib.h>

namespace PortDayNight
{
namespace
{
// Our own night brightness (the map's own night level is not read under the shader): REG2_3D_NIGHTAMBIENT
// overrides it. Turn 973: 0.30 -> 0.20. The user's "the nights should be darker", and the concept art says the
// same: the Anywhere City night street (Artwork-AnywhereCity-GTA2) is mostly dark, its lamps and windows are what
// carries a street, not a moonlit floor everywhere. 0.20 is a fifth of the noon ambient — the lamps and their
// pools are unchanged, so the street reads as dark with bright pools instead of an evenly grey-lit one. Both views
// read this number (OwnAmbient), so the top-down view dims with the 3D one.
f32 NightAmbient()
{
    static const f32 sLevel = [] {
        const char* pSwitch = getenv("REG2_3D_NIGHTAMBIENT");
        const f32 value = pSwitch && *pSwitch ? static_cast<f32>(atof(pSwitch)) : 0.20f;
        return value < 0.02f ? 0.02f : (value > 1.0f ? 1.0f : value);
    }();
    return sLevel;
}
} // namespace

bool OwnAmbientOn()
{
    if (!PortLighting::Modern())
    {
        return false;
    }
    const char* pSwitch = getenv("REG2_3D_OWNLIGHT");
    return !(pSwitch && *pSwitch == '0');
}

void OwnAmbient(f32 day, f32* pR, f32* pG, f32* pB)
{
    day = day < 0.0f ? 0.0f : (day > 1.0f ? 1.0f : day);
    const f32 night = 1.0f - day;
    const f32 warm = 4.0f * day * night;
    const f32 level = NightAmbient() * night + day;
    // White day, cool moonlit night, the low sun's half-light — the tints turn 831 gave the 3D ambient; turn 973
    // takes the half-light from amber to the magenta of the dusk-race render (ConceptArt-GTA2-Render-Race: the lit
    // street #784D6F, R/B 1.08, G/B 0.70 — red the strongest, green the weakest, so a pink-violet glow, not orange).
    const f32 nightTint[3] = {0.90f, 0.99f, 1.18f};
    const f32 duskTint[3] = {1.10f, 0.90f, 1.00f};
    const f32 duskMix = (warm > 1.0f ? 1.0f : warm) * 0.55f;
    f32* pOut[3] = {pR, pG, pB};
    for (int c = 0; c < 3; c++)
    {
        const f32 base = nightTint[c] + (1.0f - nightTint[c]) * day;
        if (pOut[c])
        {
            *pOut[c] = level * (base + (duskTint[c] - base) * duskMix);
        }
    }
}

LevelLighting LightingAtHour(f32 hour)
{
    LevelLighting out;
    // NOON (LIGHTING off in the options): the original draws the level with no lighting at all, so the tiles come
    // out as they are — the ambient is the whole light and there is no night to dim it or lamps to add to it.
    if (!gLighting)
    {
        out.mAmbientR = out.mAmbientG = out.mAmbientB = 1.0f;
        out.mDay = 1.0f;
        out.mLights = 0.0f;
        return out;
    }
    // DUSK (or a network game): the level's ambient and its lights at full strength, as the original has them —
    // our own ambient under the shader.
    if (!PortSettings::DayNightCycle() || !gpRng || bStartNetworkGame)
    {
        if (OwnAmbientOn())
        {
            OwnAmbient(0.0f, &out.mAmbientR, &out.mAmbientG, &out.mAmbientB);
        }
        else
        {
            out.mAmbientR = out.mAmbientG = out.mAmbientB = AmbientLevel();
        }
        out.mDay = 0.0f;
        out.mLights = 1.0f;
        return out;
    }
    // The cycle, with the same tint SetAmbient puts on the top-down ambient — one formula, so the 3D view and the
    // game cannot drift apart as the clock runs. Under the shader the ambient is our own (OwnAmbient), the level's
    // own ambient no longer read.
    const f32 day = DaylightAt(hour);
    const f32 night = 1.0f - day;
    if (OwnAmbientOn())
    {
        OwnAmbient(day, &out.mAmbientR, &out.mAmbientG, &out.mAmbientB);
    }
    else
    {
        const f32 warm = 4.0f * day * night;
        const f32 level = AmbientLevel() * night + day;
        out.mAmbientR = level * (1.0f + 0.10f * warm - 0.05f * night);
        out.mAmbientG = level * (1.0f - 0.01f * warm - 0.02f * night);
        out.mAmbientB = level * (1.0f - 0.12f * warm + 0.06f * night);
    }
    out.mDay = day;
    out.mLights = night;
    return out;
}

LevelLighting Lighting()
{
    return LightingAtHour(gpRng ? Hour() : 0.0f);
}
} // namespace PortDayNight
