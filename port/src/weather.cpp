#include "weather.hpp"
#include "Camera.hpp"
#include "Function.hpp"
#include "Game.hpp"
#include "ObjectDefinitions.hpp"
#include "TextureCache.hpp"
#include "day_night.hpp"
#include "debug.hpp"
#include "enums.hpp"
#include "frame_loop.hpp"
#include "gbh_graphics.hpp"
#include "gtx_0x106C.hpp"
#include "net_hooks.hpp"
#include "blastextras.hpp"
#include "fire_smoke.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include "winmain.hpp"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
#include "../../Source/3D/frame3d.hpp"
#include "../../Source/3D/models3d_draw.hpp"
#include "../../Source/3D/pass3d.hpp"
// The weather's own sounds in the mixer (compat/src/miles.cpp): a looping WAV (rain) and one-shot WAVs (thunder)
// under the runtime's assets/audio.
bool port_WeatherLoop(const char* name, int volume);
bool port_WeatherPlay(const char* name, int volume);
#endif

// Source/3D/frame3d.cpp / port/renderer/gbh_api.cpp: the port's own interface quads on a texture uploaded by version.
void port_DrawMinimap(s32 slot, s32 width, s32 height, const u32* pRgba, u32 version, const f32* pXyuv,
                      const u32* pColours, s32 count);
void port_AddMinimap(bool add);

namespace PortWeather
{
namespace
{
// -------------------------------------------------------------------------------------------------------------------
// The weather simulation: one continuous state — how much sun gets through, the ambient, the 3D haze, the 2D fog
// wisps, cloud cover, rain, thunderstorm and the two sky colours — that wanders through logical stages. A stage is
// a complete, consistent picture (clear sun and blue sky, overcast without rain, rain under full cloud, a storm),
// the stage graph only joins neighbours (clear -> partly cloudy -> overcast -> drizzle -> light rain -> rain -> storm
// and back; fog forms from a calm sky at night or dawn and lifts again), and every change blends the whole vector
// from the old stage to the new one over tens of seconds. The weather is therefore always one thing: the sun never
// shines through rain, rain arrives only after the sky has clouded over, and thunder only in a storm. Rain comes in
// intensities from a fine drizzle (a few faint, short streaks, hardly any splash) through light rain and rain up to
// a driving storm (dense, long, wind-slanted streaks, big splashes), and every wet visit draws its own intensity
// inside its stage's range.
// -------------------------------------------------------------------------------------------------------------------
const f32 kMaxDensity = 3.0f; // the 2D fog wisps' density, 0 none .. 3 thick

enum Stage
{
    kClear,
    kPartlyCloudy,
    kOvercast,
    kDrizzle,
    kLightRain,
    kRain,
    kStorm,
    kFog,
    kStageCount
};

const char* const kStageNames[kStageCount] = {"clear", "partly cloudy", "overcast", "drizzle", "light rain", "rain", "storm",
                                              "fog"};

struct WeatherVec
{
    f32 mSun;        // what the pass keeps of the sun (1 full sun .. 0.12 storm)
    f32 mAmbient;    // the pass's ambient scale
    f32 mFog3D;      // the pass's world fog density (SceneFog)
    f32 mFog;        // the 2D fog wisps' density, 0..kMaxDensity
    f32 mCloud;      // cloud cover, 0..1
    f32 mRain;       // rain intensity, 0..1
    f32 mStorm;      // thunderstorm intensity, 0..1 (the lightning)
    f32 mTop[3];     // sky zenith colour
    f32 mHorizon[3]; // sky horizon colour
};

struct StageDef
{
    WeatherVec mVec;
    f32 mDurLo, mDurHi; // how long the stage holds before the next one is picked, seconds
};

// The stages, each a complete and consistent weather picture. The Fog stage's density is picked per visit
// (0.9..2.6) and its 3D haze follows that thickness, so one fog is a thin mist and the next a thick bank; the rain
// stages draw their own mRain per visit too (StageVec), so the wet stages cover the whole scale from drizzle to a
// storm. The mRain column here is the stage's midpoint (what REG2_3D_WET=<stage> shows).
const StageDef kStages[kStageCount] = {
    {{1.00f, 1.00f, 0.0024f, 0.0f, 0.18f, 0.00f, 0.00f, {0.42f, 0.52f, 0.67f}, {0.75f, 0.80f, 0.86f}}, 90.0f, 300.0f},
    {{0.85f, 0.94f, 0.0030f, 0.0f, 0.45f, 0.00f, 0.00f, {0.44f, 0.53f, 0.68f}, {0.74f, 0.79f, 0.85f}}, 60.0f, 240.0f},
    {{0.45f, 0.80f, 0.0060f, 0.0f, 0.88f, 0.00f, 0.00f, {0.52f, 0.54f, 0.56f}, {0.62f, 0.63f, 0.64f}}, 60.0f, 240.0f},
    {{0.36f, 0.76f, 0.0066f, 0.0f, 0.93f, 0.15f, 0.00f, {0.45f, 0.48f, 0.53f}, {0.57f, 0.60f, 0.65f}}, 60.0f, 180.0f},
    {{0.30f, 0.72f, 0.0072f, 0.0f, 0.97f, 0.35f, 0.00f, {0.40f, 0.43f, 0.48f}, {0.52f, 0.55f, 0.60f}}, 40.0f, 120.0f},
    {{0.20f, 0.60f, 0.0100f, 0.0f, 1.00f, 0.72f, 0.00f, {0.34f, 0.37f, 0.42f}, {0.44f, 0.47f, 0.52f}}, 40.0f, 150.0f},
    {{0.12f, 0.52f, 0.0140f, 0.0f, 1.00f, 1.00f, 1.00f, {0.20f, 0.23f, 0.29f}, {0.30f, 0.33f, 0.38f}}, 35.0f, 100.0f},
    {{0.30f, 0.70f, 0.0200f, 1.8f, 0.80f, 0.00f, 0.00f, {0.68f, 0.69f, 0.70f}, {0.78f, 0.79f, 0.79f}}, 60.0f, 240.0f},
};

u32 sRng = 0x2545F491u;
f64 sLastRun; // WorldSeconds at the last advance
bool sStarted; // the simulation has its state
bool sSimOn; // the WEATHER setting was on at the last advance
s32 sStage = kClear; // the stage being shown
s32 sToStage = kClear; // the stage being blended towards
bool sBlending;
f32 sBlendT;
f32 sBlendDur;
f32 sHold; // seconds left in the current stage
WeatherVec sNow; // the blended state the visuals read
WeatherVec sFrom;
WeatherVec sTo;
f32 sClock; // seconds since the level started, for the slow breathing of cloud and fog
f32 sWetClock; // seconds the weather has been wet (light rain, rain, storm) without settling back to a dry stage

f32 ClampF(f32 v, f32 lo, f32 hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

f32 Rnd()
{
    sRng ^= sRng << 13;
    sRng ^= sRng >> 17;
    sRng ^= sRng << 5;
    return static_cast<f32>(sRng >> 8) / 16777216.0f;
}

bool Debug()
{
    static const bool sDebug = getenv("REG2_3D_WEATHERDBG") != NULL;
    return sDebug;
}

// 0 DAY, 1 SUNSET, 2 NIGHT, 3 SUNRISE; -1 without the day-night cycle.
s32 Phase()
{
    if (!PortSettings::DayNightCycle())
    {
        return -1;
    }
    const f32 h = PortDayNight::Hour();
    return h >= 8.0f && h < 17.0f ? 0 : (h >= 17.0f && h < 21.0f ? 1 : (h >= 21.0f || h < 4.5f ? 2 : 3));
}

// How likely fog is to form: radiation fog at night and dawn, rare in the afternoon sun.
f32 FogLikelihood()
{
    const s32 p = Phase();
    if (p < 0)
    {
        return 0.30f; // no day-night cycle: any time
    }
    return p == 2 || p == 3 ? 1.0f : (p == 1 ? 0.45f : 0.06f);
}

// How likely a storm is to grow out of rain: most in the warm afternoon and evening.
f32 StormLikelihood()
{
    if (!PortSettings::DayNightCycle())
    {
        return 0.80f;
    }
    const f32 h = PortDayNight::Hour();
    return h >= 12.0f && h < 21.0f ? 1.0f : ((h >= 21.0f || h < 5.0f) ? 0.65f : 0.45f);
}

WeatherVec LerpVec(const WeatherVec& a, const WeatherVec& b, f32 t)
{
    WeatherVec v;
    v.mSun = a.mSun + (b.mSun - a.mSun) * t;
    v.mAmbient = a.mAmbient + (b.mAmbient - a.mAmbient) * t;
    v.mFog3D = a.mFog3D + (b.mFog3D - a.mFog3D) * t;
    v.mFog = a.mFog + (b.mFog - a.mFog) * t;
    v.mCloud = a.mCloud + (b.mCloud - a.mCloud) * t;
    v.mRain = a.mRain + (b.mRain - a.mRain) * t;
    v.mStorm = a.mStorm + (b.mStorm - a.mStorm) * t;
    for (s32 i = 0; i < 3; i++)
    {
        v.mTop[i] = a.mTop[i] + (b.mTop[i] - a.mTop[i]) * t;
        v.mHorizon[i] = a.mHorizon[i] + (b.mHorizon[i] - a.mHorizon[i]) * t;
    }
    return v;
}

// How different two states are: a transition takes longer the more changes, so a sky turning into a storm plays
// out over most of a minute while the thin cloud of a fair day passes quickly.
f32 VecDistance(const WeatherVec& a, const WeatherVec& b)
{
    f32 d = fabsf(a.mSun - b.mSun);
    d = fmaxf(d, fabsf(a.mAmbient - b.mAmbient));
    d = fmaxf(d, fabsf(a.mCloud - b.mCloud));
    d = fmaxf(d, fabsf(a.mRain - b.mRain));
    d = fmaxf(d, fabsf(a.mStorm - b.mStorm));
    d = fmaxf(d, fabsf(a.mFog - b.mFog) / kMaxDensity);
    for (s32 i = 0; i < 3; i++)
    {
        d = fmaxf(d, fabsf(a.mTop[i] - b.mTop[i]) * 2.0f);
        d = fmaxf(d, fabsf(a.mHorizon[i] - b.mHorizon[i]) * 2.0f);
    }
    return d;
}

// How tired the weather is of its own wet spell, 0..1: after a minute and a half of rain the front moves on and
// the sky dries out instead of bouncing between rain and storm forever. A wet spell therefore has an arc — it
// builds, rains (with a storm or two), and then clears.
f32 WetFatigue()
{
    return ClampF((sWetClock - 90.0f) / 150.0f, 0.0f, 1.0f);
}

// The next stage from `from`: only logical neighbours, weighted by the time of day (fog at night, storms in the
// afternoon) and by how long the current wet spell has lasted. There is no way straight from clear to rain: the
// sky clouds over first.
s32 PickNext(s32 from)
{
    struct Choice
    {
        s32 mStage;
        f32 mWeight;
    };
    Choice c[4];
    s32 n = 0;
    const f32 fog = FogLikelihood();
    const f32 storm = StormLikelihood();
    const f32 tired = WetFatigue();
    switch (from)
    {
        case kClear:
            c[n++] = {kPartlyCloudy, 0.78f};
            c[n++] = {kFog, 0.22f * fog};
            break;
        case kPartlyCloudy:
            c[n++] = {kClear, 0.40f};
            c[n++] = {kOvercast, 0.45f};
            c[n++] = {kFog, 0.15f * fog};
            break;
        case kOvercast:
            c[n++] = {kPartlyCloudy, 0.28f};
            c[n++] = {kDrizzle, 0.30f};
            c[n++] = {kLightRain, 0.30f};
            c[n++] = {kFog, 0.26f * fog};
            break;
        case kDrizzle:
            // A drizzle either settles back into cloud or builds into a real rain; the more tired the wet spell is,
            // the more it gives up and clears.
            c[n++] = {kOvercast, 0.46f + 0.30f * tired};
            c[n++] = {kLightRain, 0.42f * (1.0f - 0.55f * tired)};
            c[n++] = {kFog, 0.10f * fog};
            break;
        case kLightRain:
            c[n++] = {kDrizzle, 0.22f};
            c[n++] = {kOvercast, 0.30f + 0.30f * tired};
            c[n++] = {kRain, 0.46f * (1.0f - 0.45f * tired)};
            c[n++] = {kStorm, 0.18f * storm * (1.0f - 0.60f * tired)};
            break;
        case kRain:
            c[n++] = {kLightRain, 0.28f};
            c[n++] = {kOvercast, 0.28f + 0.50f * tired};
            c[n++] = {kStorm, 0.42f * storm * (1.0f - 0.85f * tired)};
            break;
        case kStorm:
            c[n++] = {kRain, 0.55f};
            c[n++] = {kOvercast, 0.45f};
            break;
        default: // kFog
            c[n++] = {kClear, 0.30f};
            c[n++] = {kPartlyCloudy, 0.40f};
            c[n++] = {kOvercast, 0.30f};
            break;
    }
    f32 total = 0.0f;
    for (s32 i = 0; i < n; i++)
    {
        total += c[i].mWeight;
    }
    f32 r = Rnd() * total;
    for (s32 i = 0; i < n; i++)
    {
        r -= c[i].mWeight;
        if (r <= 0.0f)
        {
            return c[i].mStage;
        }
    }
    return c[n - 1].mStage;
}

// The stage a fresh simulation begins in at this hour.
s32 PickStart()
{
    if (Rnd() < 0.35f * FogLikelihood())
    {
        return kFog;
    }
    const f32 r = Rnd();
    return r < 0.45f ? kClear : (r < 0.85f ? kPartlyCloudy : kOvercast);
}

f32 StageHold(s32 stage)
{
    return kStages[stage].mDurLo + (kStages[stage].mDurHi - kStages[stage].mDurLo) * Rnd();
}

// The target vector of a stage: the Fog stage's density is drawn afresh for each visit, and so is the rain
// intensity of the wet stages — one visit is a thin drizzle, the next a downpour, and a storm draws between a
// steady heavy rain and a full squall. The sky colours follow the intensity a little so the downpour is darker.
WeatherVec StageVec(s32 stage)
{
    WeatherVec v = kStages[stage].mVec;
    if (stage == kFog)
    {
        const f32 peak = 0.9f + 1.7f * Rnd(); // LIGHT .. THICK
        v.mFog = peak;
        v.mFog3D = 0.0100f + 0.0042f * peak;
    }
    else if (stage == kDrizzle || stage == kLightRain || stage == kRain || stage == kStorm)
    {
        f32 lo = 0.0f, hi = 0.0f;
        switch (stage)
        {
            case kDrizzle:
                lo = 0.09f;
                hi = 0.22f;
                break;
            case kLightRain:
                lo = 0.24f;
                hi = 0.44f;
                break;
            case kRain:
                lo = 0.56f;
                hi = 0.84f;
                break;
            default: // kStorm
                lo = 0.86f;
                hi = 1.00f;
                break;
        }
        v.mRain = lo + (hi - lo) * Rnd();
        if (stage == kStorm)
        {
            v.mStorm = 0.80f + 0.20f * Rnd(); // a weaker storm still throws a bolt, a full one throws more
            v.mSun = 0.12f - 0.04f * (v.mRain - 0.86f) / 0.14f;
        }
        else
        {
            v.mSun *= 1.0f - 0.22f * (v.mRain - lo) / (hi - lo);
            v.mCloud = fminf(1.0f, v.mCloud + 0.05f * (v.mRain - lo) / (hi - lo));
        }
    }
    return v;
}

// Starts the smooth change from the state now to stage `to`: the blend time grows with how much changes and never
// falls under 20 seconds, so even a fast storm build-up takes half a minute to arrive.
void BeginChange(s32 to)
{
    sFrom = sNow;
    sToStage = to;
    sTo = StageVec(to);
    sBlendT = 0.0f;
    sBlendDur = ClampF(18.0f + 55.0f * VecDistance(sFrom, sTo) + 12.0f * Rnd(), 20.0f, 110.0f);
    sBlending = true;
    if (Debug())
    {
        fprintf(stderr, "[weather] -> %s (blend %.0f s)\n", kStageNames[to], static_cast<double>(sBlendDur));
    }
}

// One advance of the simulation by `dt` (seconds of the world clock). With the weather off the sky only fades back
// to clear (no snap) and nothing new is chosen; with it on the stages follow each other by PickNext().
void TickWeather(f32 dt, bool on)
{
    sClock += dt;
    if (sNow.mRain > 0.05f)
    {
        sWetClock += dt;
    }
    else
    {
        sWetClock = 0.0f;
    }
    if (!sStarted)
    {
        sStarted = true;
        sSimOn = on;
        sStage = on ? PickStart() : kClear;
        sNow = StageVec(sStage);
        sBlending = false;
        sHold = StageHold(sStage);
        if (Debug())
        {
            fprintf(stderr, "[weather] %s: starts %s\n", on ? "on" : "off", kStageNames[sStage]);
        }
        return;
    }
    if (!on)
    {
        // WEATHER off: fade the whole sky back to clear and stop choosing stages
        if (sSimOn)
        {
            sSimOn = false;
            sFrom = sNow;
            sToStage = kClear;
            sTo = kStages[kClear].mVec;
            sBlendT = 0.0f;
            sBlendDur = ClampF(16.0f + 45.0f * VecDistance(sFrom, sTo), 18.0f, 80.0f);
            sBlending = true;
            if (Debug())
            {
                fprintf(stderr, "[weather] off: clearing in %.0f s\n", static_cast<double>(sBlendDur));
            }
        }
    }
    else if (!sSimOn)
    {
        // WEATHER on: the sky may be anywhere (it was fading out); blend from there to a stage it should be in
        sSimOn = true;
        BeginChange(PickStart());
    }
    else if (!sBlending)
    {
        sHold -= dt;
        if (sHold <= 0.0f)
        {
            BeginChange(PickNext(sStage));
        }
    }
    if (sBlending)
    {
        sBlendT += dt;
        const f32 u = sBlendT >= sBlendDur ? 1.0f : sBlendT / sBlendDur;
        const f32 w = u * u * (3.0f - 2.0f * u);
        sNow = LerpVec(sFrom, sTo, w);
        if (u >= 1.0f)
        {
            sBlending = false;
            sNow = sTo;
            sStage = sToStage;
            sHold = StageHold(sStage);
            if (Debug())
            {
                fprintf(stderr, "[weather] %s, holds %.0f s\n", kStageNames[sStage], static_cast<double>(sHold));
            }
        }
    }
}

// The state the visuals read: the blended vector with a slow breathing of the cloud cover and the fog, so a
// settled stage still moves a little instead of standing still.
WeatherVec Current()
{
    WeatherVec v = sNow;
    v.mCloud = ClampF(v.mCloud + 0.04f * sinf(sClock * 0.11f), 0.0f, 1.0f);
    if (v.mFog > 0.01f)
    {
        v.mFog = ClampF(v.mFog * (1.0f + 0.16f * sinf(sClock * 0.053f)), 0.0f, kMaxDensity);
    }
    if (v.mRain > 0.01f)
    {
        // the rain eases and gathers again while a stage holds (a shower comes in waves)
        v.mRain = ClampF(v.mRain * (1.0f + 0.10f * sinf(sClock * 0.041f + 1.1f)), 0.0f, 1.0f);
    }
    return v;
}

// The simulation state as the visuals see it. The test switches REG2_3D_FOG (a fixed 2D fog density) and
// REG2_3D_WET (a fixed rain/storm stage) override it for measurements and pull the rest of the vector along so the
// picture stays logical; with REG2_3D_WEATHER set an env preset drives the 3D pass directly and its state is what
// everything follows.
WeatherVec EffectiveVec()
{
#if defined(GTA2_PORT_SDL)
    if (getenv("REG2_3D_WEATHER") != NULL)
    {
        const PortPass3D::WeatherState s = PortPass3D::GetWeather();
        WeatherVec v = {};
        v.mSun = s.mSunScale;
        v.mAmbient = s.mAmbientScale;
        v.mFog3D = s.mFogDensity;
        v.mFog = s.mFogDensity > 0.015f ? ClampF((s.mFogDensity - 0.012f) * 250.0f, 0.0f, kMaxDensity) : 0.0f;
        v.mCloud = s.mCloudCover;
        v.mRain = s.mRain;
        v.mStorm = s.mStorm;
        v.mTop[0] = s.mSkyTop.mX;
        v.mTop[1] = s.mSkyTop.mY;
        v.mTop[2] = s.mSkyTop.mZ;
        v.mHorizon[0] = s.mSkyHorizon.mX;
        v.mHorizon[1] = s.mSkyHorizon.mY;
        v.mHorizon[2] = s.mSkyHorizon.mZ;
        return v;
    }
#endif
    WeatherVec v = Current();
#if defined(GTA2_PORT_SDL)
    if (const char* pWet = getenv("REG2_3D_WET"))
    {
        if (*pWet)
        {
            if (strcmp(pWet, "storm") == 0)
            {
                v = kStages[kStorm].mVec;
            }
            else if (strcmp(pWet, "rain") == 0)
            {
                v = kStages[kRain].mVec;
            }
            else if (strcmp(pWet, "light") == 0 || strcmp(pWet, "light rain") == 0)
            {
                v = kStages[kLightRain].mVec;
            }
            else if (strcmp(pWet, "drizzle") == 0)
            {
                v = kStages[kDrizzle].mVec;
            }
            else
            {
                v = LerpVec(kStages[kClear].mVec, kStages[kRain].mVec,
                            ClampF(static_cast<f32>(atof(pWet)), 0.0f, 1.0f));
            }
        }
    }
    if (const char* pFog = getenv("REG2_3D_FOG"))
    {
        if (*pFog)
        {
            const f32 d = ClampF(static_cast<f32>(atof(pFog)), 0.0f, kMaxDensity);
            v.mFog = d;
            v.mFog3D = 0.0024f + 0.0060f * d;
            if (d > 0.01f)
            {
                v.mCloud = fmaxf(v.mCloud, 0.40f + 0.15f * d);
                v.mSun = fminf(v.mSun, 0.85f - 0.25f * d);
                v.mAmbient = fminf(v.mAmbient, 0.95f - 0.12f * d);
            }
        }
    }
#endif
    return v;
}

// -------------------------------------------------------------------------------------------------------------------
// The wisps (the rat port's gta2_fog.c): the style's cloud and dust sprites, upscaled 4x, alpha from brightness,
// blurred into soft haze (make_wisp), drifting and fading.
// -------------------------------------------------------------------------------------------------------------------
const s32 kFrames[] = {438, 439, 440, 441, 442, 443, 444, 445, 319, 320, 410, 411};
const s32 kNumPics = static_cast<s32>(sizeof(kFrames) / sizeof(kFrames[0]));
const s32 kMaxWisps = 160;
const s32 kCell = 128; // a picture's cell in the atlas: the sprite, upscaled and softened, with a clear border
const s32 kCols = 4, kRows = 4;
const s32 kAtlasW = kCell * kCols, kAtlasH = kCell * kRows; // 512 x 512; cell kNumPics holds the veil's white patch
const s32 kVeilCell = kNumPics;
const s32 kRippleCell = kNumPics + 1; // the top-down rain's splash ring (the 3D splash's slot 9 in 2D)
// The wisps and the veil at 0 (none), 1 LIGHT .. 3 THICK, interpolated in between. Their shape follows the rat
// port's table, its numbers scaled down for our top-down view, which shows a dozen cells across (the rat view is
// narrower, so the same count and veil washed our whole screen white).
const s32 kCount[4] = {0, 20, 36, 60};
const f32 kVeil[4] = {0.0f, 0.035f, 0.075f, 0.14f};
const f32 kAlpha[4] = {0.0f, 0.28f, 0.40f, 0.52f};
// The minimap's texture slots (port_DrawMinimap's ids): the minimap uses 0..53 (kNumSlots 27, 2 scales each); the
// weather's soft fog atlas takes the last one.
const s32 kAtlasSlot = 63;

struct Wisp
{
    f32 mX, mY, mZ, mSize, mRot, mVRot, mVx, mVy;
    f32 mOx, mOy, mOvx, mOvy; // pushed by a blast: the offset and its speed, back to 0 (the rat port's fog)
    f32 mAge, mLife; // seconds
    u8 mPic;
};

Wisp sWisps[kMaxWisps];
s32 sNumWisps;
u32 sPushedId; // the last blast the wisps have been pushed by (the rat port's fog)
f32 sAspect[kNumPics]; // height / width, the sprite's own
u32 sAtlas[kAtlasW * kAtlasH];
u32 sAtlasVersion;
const void* sAtlasSource;

const sprite_index* SpriteIndex(s32 type, s16 idx)
{
    return gGtx_0x106C->get_sprite_index(gGtx_0x106C->GetSpriteTrueIndex(type, idx));
}

// The fog atlas: every cloud frame fitted into its cell, bilinear 4x upscaled with the brightness as alpha (the dark
// rims vanish), a box blur twice, white with that alpha; and an opaque white cell for the veil and the rain's
// ripple. Rebuilt when the style's sprites change. A style that carries no cloud frames gets a soft procedural
// puff in each cell instead, so the 2D fog, the rain streaks and the splashes still draw in every level.
const char sAtlasProcedural = 0;
bool MakeAtlas()
{
    if (!gGtx_0x106C || !gObjectDefinitions)
    {
        return false;
    }
    const s32 base = gObjectDefinitions->mDef112BaseSpriteIdx;
    const sprite_index* pFirst = SpriteIndex(sprite_types_enum::code_obj2_8, static_cast<s16>(base + kFrames[0]));
    const void* pSource = pFirst && pFirst->mpData ? static_cast<const void*>(pFirst->mpData) : &sAtlasProcedural;
    if (pSource == sAtlasSource)
    {
        return true;
    }
    static f32 a[kCell * kCell], b[kCell * kCell];
    memset(sAtlas, 0, sizeof(sAtlas));
    for (s32 f = 0; f < kNumPics; f++)
    {
        const s16 sprite = static_cast<s16>(base + kFrames[f]);
        const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::code_obj2_8, sprite);
        const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(trueIdx);
        const u8* pPal =
            gGtx_0x106C->GetPalData(gGtx_0x106C->get_phys_pal(gGtx_0x106C->GetTruePalette(palette_types_enum::sprites_2, trueIdx)));
        if (!pIndex || !pIndex->mpData || !pPal)
        {
            // No cloud art in this style: a soft lumpy puff, built from a few sines so it reads as a wisp of haze.
            sAspect[f] = 0.8f;
            for (s32 y = 0; y < kCell; y++)
            {
                for (s32 x = 0; x < kCell; x++)
                {
                    const f32 nx = (static_cast<f32>(x) + 0.5f) / static_cast<f32>(kCell) * 2.0f - 1.0f;
                    const f32 ny = (static_cast<f32>(y) + 0.5f) / static_cast<f32>(kCell) * 2.0f - 1.0f;
                    const f32 r = sqrtf(nx * nx + ny * ny);
                    const f32 lump = 0.62f + 0.24f * sinf(nx * 5.3f + 1.7f) * cosf(ny * 4.1f + 0.6f) +
                                     0.14f * sinf((nx + ny) * 7.9f + static_cast<f32>(f));
                    a[y * kCell + x] = ClampF(1.0f - r * 1.05f, 0.0f, 1.0f) * ClampF(lump, 0.0f, 1.0f);
                }
            }
        }
        else
        {
        const f32 sw = static_cast<f32>(pIndex->mWidth), sh = static_cast<f32>(pIndex->mHeight);
        sAspect[f] = sw > 0.0f ? sh / sw : 1.0f;
        // Fit the sprite into the cell less a border for the blur (aspect kept).
        const f32 inner = static_cast<f32>(kCell - 48);
        const f32 k = sw > sh ? inner / sw : inner / sh;
        const f32 dw = sw * k, dh = sh * k;
        const f32 ox = (kCell - dw) * 0.5f, oy = (kCell - dh) * 0.5f;
        memset(a, 0, sizeof(a));
        for (s32 y = 0; y < kCell; y++)
        {
            for (s32 x = 0; x < kCell; x++)
            {
                const f32 fx = (static_cast<f32>(x) + 0.5f - ox) / k - 0.5f, fy = (static_cast<f32>(y) + 0.5f - oy) / k - 0.5f;
                const s32 x0 = static_cast<s32>(floorf(fx)), y0 = static_cast<s32>(floorf(fy));
                const f32 tx = fx - static_cast<f32>(x0), ty = fy - static_cast<f32>(y0);
                f32 v = 0.0f;
                for (s32 j = 0; j < 2; j++)
                {
                    for (s32 i = 0; i < 2; i++)
                    {
                        const s32 sx = x0 + i, sy = y0 + j;
                        f32 l = 0.0f;
                        if (sx >= 0 && sy >= 0 && sx < pIndex->mWidth && sy < pIndex->mHeight)
                        {
                            const u8 c = pIndex->mpData[sy * 256 + sx];
                            if (c)
                            {
                                u32 rgb;
                                memcpy(&rgb, pPal + c * 256, 4);
                                // The palette is 0x00RRGGBB: brightness is what the alpha becomes.
                                l = (0.30f * static_cast<f32>((rgb >> 16) & 0xFF) + 0.55f * static_cast<f32>((rgb >> 8) & 0xFF) +
                                     0.15f * static_cast<f32>(rgb & 0xFF)) / 255.0f;
                            }
                        }
                        v += l * (i ? tx : 1.0f - tx) * (j ? ty : 1.0f - ty);
                    }
                }
                a[y * kCell + x] = v;
            }
        }
        }
        // A box blur twice (radius 8), the cell's border zero so the haze fades out before its edge.
        for (s32 pass = 0; pass < 2; pass++)
        {
            const s32 r = 8;
            for (s32 y = 0; y < kCell; y++)
            {
                for (s32 x = 0; x < kCell; x++)
                {
                    f32 sum = 0.0f;
                    s32 n = 0;
                    for (s32 i = -r; i <= r; i++)
                    {
                        const s32 xx = x + i;
                        if (xx >= 0 && xx < kCell)
                        {
                            sum += a[y * kCell + xx];
                            n++;
                        }
                    }
                    b[y * kCell + x] = sum / static_cast<f32>(n);
                }
            }
            for (s32 y = 0; y < kCell; y++)
            {
                for (s32 x = 0; x < kCell; x++)
                {
                    f32 sum = 0.0f;
                    s32 n = 0;
                    for (s32 i = -r; i <= r; i++)
                    {
                        const s32 yy = y + i;
                        if (yy >= 0 && yy < kCell)
                        {
                            sum += b[yy * kCell + x];
                            n++;
                        }
                    }
                    a[y * kCell + x] = sum / static_cast<f32>(n);
                }
            }
        }
        const s32 cx = (f % kCols) * kCell, cy = (f / kCols) * kCell;
        for (s32 y = 0; y < kCell; y++)
        {
            for (s32 x = 0; x < kCell; x++)
            {
                // A window in to the cell's rim: the blur still leaves a little haze at the border, and bilinear
                // filtering the quad there would draw its outline.
                const s32 ex = x < kCell - 1 - x ? x : kCell - 1 - x;
                const s32 ey = y < kCell - 1 - y ? y : kCell - 1 - y;
                const s32 edge = ex < ey ? ex : ey;
                f32 v = a[y * kCell + x] * 1.4f;
                if (edge < 14)
                {
                    const f32 w = static_cast<f32>(edge) / 14.0f;
                    v *= w * w * (3.0f - 2.0f * w);
                }
                v = v > 1.0f ? 1.0f : v;
                sAtlas[(cy + y) * kAtlasW + cx + x] = static_cast<u32>(v * 255.0f + 0.5f) << 24 | 0xFFFFFFu;
            }
        }
    }
    // The veil's patch: opaque white.
    {
        const s32 cx = (kVeilCell % kCols) * kCell, cy = (kVeilCell / kCols) * kCell;
        for (s32 y = 0; y < kCell; y++)
        {
            for (s32 x = 0; x < kCell; x++)
            {
                sAtlas[(cy + y) * kAtlasW + cx + x] = 0xFFFFFFFFu;
            }
        }
    }
    // The ripple: the splash ring a drop leaves on the street in the top-down view, the same pattern the 3D
    // splash quotes (effect slot 9): a soft thin annulus with a fainter second ripple inside it.
    {
        const s32 cx = (kRippleCell % kCols) * kCell, cy = (kRippleCell / kCols) * kCell;
        for (s32 y = 0; y < kCell; y++)
        {
            for (s32 x = 0; x < kCell; x++)
            {
                const f32 nx = (static_cast<f32>(x) + 0.5f) / static_cast<f32>(kCell) * 2.0f - 1.0f;
                const f32 ny = (static_cast<f32>(y) + 0.5f) / static_cast<f32>(kCell) * 2.0f - 1.0f;
                const f32 r = sqrtf(nx * nx + ny * ny);
                const f32 ring = expf(-powf((r - 0.66f) / 0.15f, 2.0f));
                const f32 inner = 0.45f * expf(-powf((r - 0.34f) / 0.12f, 2.0f));
                f32 v = (ring + inner) * ClampF((0.97f - r) * 9.0f, 0.0f, 1.0f);
                v = v > 1.0f ? 1.0f : v;
                sAtlas[(cy + y) * kAtlasW + cx + x] = static_cast<u32>(v * 255.0f + 0.5f) << 24 | 0xFFFFFFu;
            }
        }
    }
    u32 version = 2166136261u;
    for (s32 i = 0; i < kAtlasW * kAtlasH; i += 7)
    {
        version = (version ^ sAtlas[i]) * 16777619u;
    }
    sAtlasVersion = version;
    sAtlasSource = pSource;
    return true;
}

void SpawnWisp(Wisp& p, f32 x0, f32 y0, f32 x1, f32 y1, f32 ground, f32 camZ, bool anywhere)
{
    p.mX = x0 + (x1 - x0) * Rnd();
    p.mY = y0 + (y1 - y0) * Rnd();
    f32 hi = camZ - 2.0f;
    if (hi > ground + 3.5f)
    {
        hi = ground + 3.5f;
    }
    if (hi < ground + 0.6f)
    {
        hi = ground + 0.6f;
    }
    p.mZ = ground + 0.3f + (hi - ground - 0.3f) * Rnd();
    p.mSize = 2.5f + 3.5f * Rnd();
    p.mRot = Rnd() * 6.2832f;
    p.mVRot = (Rnd() - 0.5f) * 0.06f; // radians a second
    p.mVx = 0.18f + 0.18f * Rnd(); // a slow breeze, blocks a second
    p.mVy = 0.06f * (Rnd() - 0.5f);
    p.mLife = 20.0f + 30.0f * Rnd();
    p.mAge = anywhere ? Rnd() * p.mLife : 0.0f;
    p.mPic = static_cast<u8>(Rnd() * (kNumPics - 0.01f));
    p.mOx = p.mOy = p.mOvx = p.mOvy = 0.0f;
}

// Moves the wisps of the view (its footprint on the ground, the ground's height, the camera's height) and lets it
// breathe: as many as the density asks, those that fade out or drift off the view replaced.
void AdvanceWisps(f32 x0, f32 y0, f32 x1, f32 y1, f32 ground, f32 camZ, s32 want)
{
    static f64 sLast;
    static bool sStarted;
    const f64 now = PortFrameLoop::WorldSeconds();
    f64 dt = sStarted ? now - sLast : 0.0;
    if (dt < 0.0)
    {
        dt = 0.0;
    }
    if (dt > 0.25)
    {
        dt = 0.25;
    }
    sLast = now;
    sStarted = true;
    const f32 dtf = static_cast<f32>(dt);
    while (sNumWisps < want)
    {
        SpawnWisp(sWisps[sNumWisps++], x0, y0, x1, y1, ground, camZ, true);
    }
    if (sNumWisps > want)
    {
        sNumWisps = want;
    }
    // A new blast throws the wisps within seven blocks out, and they drift back (the rat port's fog: a spring).
    f32 blasts[16][5];
    const s32 numBlasts = PortBlastExtras::RecentBlasts(blasts, 16);
    for (s32 b = 0; b < numBlasts; b++)
    {
        const u32 id = static_cast<u32>(blasts[b][4]);
        if (id <= sPushedId)
        {
            continue;
        }
        if (id > sPushedId)
        {
            sPushedId = id;
        }
        for (s32 i = 0; i < sNumWisps; i++)
        {
            Wisp& p = sWisps[i];
            const f32 dx = p.mX + p.mOx - blasts[b][0], dy = p.mY + p.mOy - blasts[b][1];
            const f32 d = sqrtf(dx * dx + dy * dy);
            if (d > 7.0f)
            {
                continue;
            }
            const f32 k = 0.22f * (1.0f - d / 7.0f) / (d > 0.3f ? d : 0.3f);
            p.mOvx += dx * k;
            p.mOvy += dy * k;
        }
    }
    // The push's spring, in the rat port's ticks (30 a second): fast out, slowed, pulled back over a few seconds.
    s32 pushSteps = static_cast<s32>(dtf * 30.0f + 0.5f);
    pushSteps = pushSteps < 1 ? 1 : (pushSteps > 8 ? 8 : pushSteps);
    const f32 pushH = dtf * 30.0f / static_cast<f32>(pushSteps);
    const f32 pushDamp = powf(0.88f, pushH);
    for (s32 i = 0; i < sNumWisps; i++)
    {
        Wisp& p = sWisps[i];
        p.mX += p.mVx * dtf;
        p.mY += p.mVy * dtf;
        p.mRot += p.mVRot * dtf;
        p.mAge += dtf;
        for (s32 k = 0; k < pushSteps; k++)
        {
            p.mOx += p.mOvx * pushH;
            p.mOy += p.mOvy * pushH;
            p.mOvx = p.mOvx * pushDamp - p.mOx * 0.004f * pushH;
            p.mOvy = p.mOvy * pushDamp - p.mOy * 0.004f * pushH;
        }
        if (p.mAge >= p.mLife || p.mX < x0 || p.mX > x1 || p.mY < y0 || p.mY > y1)
        {
            SpawnWisp(p, x0, y0, x1, y1, ground, camZ, p.mAge < p.mLife);
        }
    }
}

void DensityLevels(f32 dens, s32* pCount, f32* pVeil, f32* pAlpha)
{
    const s32 lo = dens < 1.0f ? 0 : (dens >= 3.0f ? 2 : static_cast<s32>(dens));
    const s32 hi = lo + 1;
    const f32 t = dens - static_cast<f32>(lo);
    f32 count = static_cast<f32>(kCount[lo]) + (static_cast<f32>(kCount[hi]) - static_cast<f32>(kCount[lo])) * t;
    const f32 veil = kVeil[lo] + (kVeil[hi] - kVeil[lo]) * t;
    f32 alpha = kAlpha[lo] + (kAlpha[hi] - kAlpha[lo]) * t;
    if (dens < 1.0f) // LIGHT's wisps, fainter
    {
        count = static_cast<f32>(kCount[1]);
        alpha = kAlpha[1] * dens;
    }
    *pCount = static_cast<s32>(count + 0.5f);
    *pVeil = veil;
    *pAlpha = alpha;
}

// A cool grey-white fog colour in the world's light: the top-down ambient of the level, so it darkens with the night.
void FogColour(f32* pCol)
{
    const PortDayNight::LevelLighting light = PortDayNight::Lighting();
    const f32 amb = ClampF((light.mAmbientR + light.mAmbientG + light.mAmbientB) / 3.0f, 0.0f, 1.0f);
    const f32 lit = 0.18f + 0.82f * amb;
    pCol[0] = 0.80f * lit;
    pCol[1] = 0.84f * lit;
    pCol[2] = 0.86f * lit;
}

// A wisp's share of the fires' and blasts' light (toward orange) and of the fires' heat (thinning it), as the rat
// port's fog has it: the burning fires from FIRE SMOKE's emitters, the blasts from EXPLOSION EXTRAS.
void Warmth(f32 x, f32 y, f32* pGlow, f32* pHeat)
{
    f32 glow = 0.0f, heat = 0.0f;
    f32 fires[24][5];
    const s32 numFires = PortFireSmoke::Haze(fires, 24);
    for (s32 k = 0; k < numFires; k++)
    {
        const f32 dx = x - fires[k][0], dy = y - fires[k][1], d = sqrtf(dx * dx + dy * dy);
        const f32 reach = fires[k][3] + 3.0f, s = fires[k][4] > 1.0f ? 1.0f : fires[k][4];
        if (d < reach)
        {
            const f32 w = (1.0f - d / reach) * s;
            glow += 0.55f * w;
            heat += 0.5f * w;
        }
    }
    f32 blasts[16][5];
    const s32 numBlasts = PortBlastExtras::RecentBlasts(blasts, 16);
    for (s32 k = 0; k < numBlasts; k++)
    {
        const f32 age = blasts[k][3];
        if (age > 1.5f)
        {
            continue; // a blast's flash, a second and a half
        }
        const f32 dx = x - blasts[k][0], dy = y - blasts[k][1], d = sqrtf(dx * dx + dy * dy);
        if (d < 8.0f)
        {
            glow += (1.0f - age / 1.5f) * (1.0f - d / 8.0f);
        }
    }
    *pGlow = glow > 0.8f ? 0.8f : glow;
    *pHeat = heat > 0.6f ? 0.6f : heat;
    if (Debug() && (*pGlow > 0.1f || *pHeat > 0.1f))
    {
        static s32 sLogged;
        if ((sLogged++ % 90) == 0)
        {
            fprintf(stderr, "[weather] wisp at %.1f,%.1f: glow %.2f heat %.2f (fires %d blasts %d)\n", x, y, *pGlow, *pHeat,
                    numFires, numBlasts);
        }
    }
}

// A wisp's fade: in over the first fifth of its life, out over the last quarter.
f32 WispFade(const Wisp& p)
{
    const f32 a = p.mAge / p.mLife;
    return a < 0.2f ? a / 0.2f : (a > 0.75f ? (1.0f - a) / 0.25f : 1.0f);
}

// The port's interface colour packing: bytes r, g, b, a.
u32 Rgba(u32 r, u32 g, u32 b, u32 a)
{
    return (r & 0xFF) | (g & 0xFF) << 8 | (b & 0xFF) << 16 | (a & 0xFF) << 24;
}

#if defined(GTA2_PORT_SDL)
// Hands the 3D pass the simulation's own blended state: the sun, haze, cloud cover, rain, storm and sky colours
// from the one vector, so the sky and the weather always agree. With REG2_3D_WEATHER set the pass is driven by the
// env preset instead and is left alone.
void PushPass3D()
{
    if (getenv("REG2_3D_WEATHER") != NULL)
    {
        return;
    }
    const WeatherVec v = EffectiveVec();
    PortPass3D::WeatherState s = {};
    s.mSunScale = v.mSun;
    s.mAmbientScale = v.mAmbient;
    s.mFogDensity = v.mFog3D;
    s.mCloudCover = v.mCloud;
    s.mSkyTop = {v.mTop[0], v.mTop[1], v.mTop[2]};
    s.mSkyHorizon = {v.mHorizon[0], v.mHorizon[1], v.mHorizon[2]};
    s.mRain = v.mRain;
    s.mStorm = v.mStorm;
    PortPass3D::SetWeatherState(s);
    PortPass3D::SetFogScale(1.0f);
}

// The rain actually falling: the port's own wet spell, or the 3D pass's rain preset when REG2_3D_WEATHER drives it.
f32 EffectiveRain()
{
    const f32 pass = PortPass3D::WeatherRain();
    const f32 own = EffectiveVec().mRain;
    return pass > own ? pass : own;
}

// The weather's sounds: a looping WAV whose volume follows the rain, and the storm's thunder claps as the 3D pass
// releases them after their distance delay. Both views call this (Add3D in 3D, DrawTopDown in 2D).
void UpdateWeatherAudio()
{
    const f32 rain = EffectiveRain();
    // A fine drizzle is barely a hiss, a storm a full roar: the volume grows a little faster than the rain itself.
    const s32 vol = rain > 0.01f ? static_cast<s32>(ClampF(powf(ClampF(rain, 0.0f, 1.0f), 0.9f) * 112.0f, 6.0f, 118.0f)) : 0;
    port_WeatherLoop("rain_loop.wav", vol);
    f32 strength = 0.0f;
    s32 variant = 0;
    while (PortPass3D::TakeThunder(&strength, &variant))
    {
        char name[32];
        snprintf(name, sizeof(name), "thunder_%d.wav", (variant % 3) + 1);
        port_WeatherPlay(name, static_cast<s32>(ClampF(strength, 0.0f, 1.0f) * 118.0f));
        if (Debug())
        {
            fprintf(stderr, "[weather] thunder %s strength %.2f\n", name, static_cast<double>(strength));
        }
    }
}

// The 3D rain: additive streak billboards (effect slot 8) in a box around the view, falling at a slant with the
// wind. A drop that reaches the street or leaves the box goes back to the top of it, so the camera never leaves
// the rain behind; the count follows the intensity.
const s32 kMaxDrops = 280;
const f32 kDropHalf = 11.0f;
const f32 kDropTop = 11.0f;
struct Drop
{
    f32 mX, mY, mZ;
    f32 mSpeed;
    f32 mLen;
    f32 mWidth;
};
Drop sDrops[kMaxDrops];
s32 sNumDrops;
f64 sDropTime = -1.0;
u32 sDropRng = 0x1B873593u;

f32 DropRnd()
{
    sDropRng ^= sDropRng << 13;
    sDropRng ^= sDropRng >> 17;
    sDropRng ^= sDropRng << 5;
    return static_cast<f32>(sDropRng >> 8) / 16777216.0f;
}

// The wind the rain falls in: a slow breeze that turns and strengthens now and then, and blows harder the heavier
// the rain is — a drizzle falls nearly straight down, a storm drives the drops across the street. One vector for
// the drops' drift and their slant on screen, so the streaks always lean the way the drops travel.
void Wind(f32* pX, f32* pY, f32 rain)
{
    const f32 t = sClock;
    const f32 strength = (1.0f + 0.30f * sinf(t * 0.031f) + 0.18f * sinf(t * 0.077f + 1.3f)) * (0.30f + 1.00f * rain);
    const f32 turn = 0.42f * sinf(t * 0.019f + 0.7f);
    const f32 c = cosf(turn), sn = sinf(turn);
    *pX = (2.2f * c - 0.7f * sn) * strength;
    *pY = (2.2f * sn + 0.7f * c) * strength;
}

// The splashes: a drop reaching the street throws up a short-lived ring on the ground (effect slot 9), so the rain
// visibly lands instead of only falling. The rings spread and fade over a third of a second.
const s32 kMaxSplashes = 120;
struct Splash
{
    f32 mX, mY, mZ;
    f32 mAge, mLife, mSize;
};
Splash sSplashes[kMaxSplashes];
s32 sNumSplashes;

// A ring is a raindrop's splash, so it stays small: a drizzle's is a pinprick ripple, a storm's a little wider.
void SpawnSplash(f32 x, f32 y, f32 z, f32 rain)
{
    if (sNumSplashes >= kMaxSplashes)
    {
        return;
    }
    Splash& s = sSplashes[sNumSplashes++];
    s.mX = x;
    s.mY = y;
    s.mZ = z;
    s.mAge = 0.0f;
    s.mLife = 0.22f + 0.12f * DropRnd();
    s.mSize = (0.12f + 0.09f * DropRnd()) * (0.75f + 0.35f * rain);
}

// The box the drops live in: the street rectangle their landing points cover around (mCx, mCy), the street's z,
// and how high above it they start. In the 3D view that is a box ±kDropHalf cells wide around the point ahead of
// the camera, kDropTop cells high. In the top-down view the camera looks straight down (mFromAbove): the drops only
// need the street its lens sees, and they start just under the eye — a drop above the eye is behind the camera.
struct RainVolume
{
    f32 mCx, mCy, mGround;
    f32 mHalfX, mHalfY, mTop;
    bool mFromAbove;
    f32 mEyeX, mEyeY, mEyeZ;
};

// The drops follow the rain's intensity: a drizzle is fine, slow and short, a storm a long fast streak.
void SpawnDrop(Drop& d, const RainVolume& v, bool anywhere, f32 rain)
{
    d.mX = v.mCx + (DropRnd() * 2.0f - 1.0f) * v.mHalfX;
    d.mY = v.mCy + (DropRnd() * 2.0f - 1.0f) * v.mHalfY;
    d.mZ = v.mGround + (anywhere ? DropRnd() : 0.78f + 0.22f * DropRnd()) * v.mTop;
    d.mSpeed = 13.0f + 9.0f * rain + 8.0f * DropRnd();
    d.mLen = (0.62f + 0.72f * rain) * (0.70f + 0.60f * DropRnd());
    d.mWidth = (0.040f + 0.045f * rain) * (0.80f + 0.50f * DropRnd());
}

// One drop seen from straight above: the camera faces the street, so a camera-facing billboard would lie flat in the
// screen plane and read as a dash sliding over the picture (uRight/uUp of a camera looking down are the screen's own
// axes). The streak is drawn the way the real drop projects instead — a quad on the street plane, between the
// points where the eye's rays through the drop's two ends meet the street: a radial streak that starts long and far
// out (close to the eye) and slides along its own line into the spot it lands on, so the rain visibly falls from
// the camera down onto the road. Wind is part of the drop's velocity, so a slanted drop draws a slanted streak.
void DrawDropFromAbove(const Drop& d, const RainVolume& v, f32 windX, f32 windY, const f32* col)
{
    const f32 height = v.mEyeZ - v.mGround;
    if (height < 1.0f)
    {
        return;
    }
    // The drop's own velocity: the streak spans half its length either side of it, along that line.
    const f32 vz = d.mSpeed;
    const f32 vlen = sqrtf(windX * windX + windY * windY + vz * vz);
    const f32 k = vlen > 1e-4f ? d.mLen * 0.5f / vlen : 0.0f;
    const f32 ax = d.mX - windX * k, ay = d.mY - windY * k; // the tail (upstream, higher)
    const f32 bx = d.mX + windX * k, by = d.mY + windY * k; // the head (lower)
    // The ends are kept between the street and just under the eye: at the eye the projection stretches without bound.
    const f32 top = v.mEyeZ - 0.45f;
    const f32 az = fmaxf(v.mGround, fminf(d.mZ + vz * k, top));
    const f32 bz = fmaxf(v.mGround, fminf(d.mZ - vz * k, top));
    const f32 ka = height / fmaxf(v.mEyeZ - az, 0.20f);
    const f32 kb = height / fmaxf(v.mEyeZ - bz, 0.20f);
    const f32 gax = v.mEyeX + (ax - v.mEyeX) * ka, gay = v.mEyeY + (ay - v.mEyeY) * ka;
    const f32 gbx = v.mEyeX + (bx - v.mEyeX) * kb, gby = v.mEyeY + (by - v.mEyeY) * kb;
    const f32 dx = gbx - gax, dy = gby - gay;
    const f32 len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-4f)
    {
        return;
    }
    // Drops passing right under the eye are faded out: there the projection stretches the streak across the picture.
    const f32 near = ClampF((v.mEyeZ - d.mZ - 0.45f) / 2.2f, 0.0f, 1.0f);
    if (near <= 0.01f)
    {
        return;
    }
    const f32 width = fminf(d.mWidth * (ka + kb) * 0.5f, 0.40f);
    const f32 c2[4] = {col[0], col[1], col[2], col[3] * near};
    // models_sprite.vert.glsl's flat quad: local +y (the streak's length) runs along (-sin, -cos) in the map.
    const f32 angle = atan2f(-dx, -dy);
    PortModels3DDraw::AddEffect(8, (gax + gbx) * 0.5f, (gay + gby) * 0.5f, v.mGround + 0.02f, width, len, angle, c2, true, true,
                                true);
}

void AdvanceRain(const f32* pEye, const f32* pFwd, const f32* pFocus, f32 tanHalfFov, f32 aspect)
{
    const f32 rain = EffectiveRain();
    const f64 now = PortFrameLoop::WorldSeconds();
    f32 dt = sDropTime >= 0.0 ? static_cast<f32>(now - sDropTime) : 0.0f;
    if (rain <= 0.001f)
    {
        // no fresh drops: the streaks already gone, the last splashes still fade out over their own life
        sNumDrops = 0;
        sDropTime = now;
    }
    else
    {
        sDropTime = now;
    }
    if (dt < 0.0f)
    {
        dt = 0.0f;
    }
    if (dt > 0.1f)
    {
        dt = 0.1f;
    }
    const PortDayNight::LevelLighting light = PortDayNight::Lighting();
    const f32 amb = ClampF((light.mAmbientR + light.mAmbientG + light.mAmbientB) / 3.0f, 0.0f, 1.0f);
    const f32 flash = PortPass3D::WeatherFlash();
    const f32 bright = (0.40f + 0.70f * amb) * (1.0f + 1.8f * flash);
    const f32 ground = pFocus[2] - 0.46f; // the feet: frame3d.cpp's kFocusHeight
    // The splashes on the street carry on even after the rain has stopped (they fade out by themselves).
    for (s32 i = 0; i < sNumSplashes;)
    {
        Splash& s = sSplashes[i];
        s.mAge += dt;
        if (s.mAge >= s.mLife)
        {
            sSplashes[i] = sSplashes[--sNumSplashes];
            continue;
        }
        const f32 u = s.mAge / s.mLife;
        const f32 size = s.mSize * (0.50f + 1.10f * u);
        const f32 fade = (1.0f - u) * (1.0f - u);
        const f32 a = fade * (0.28f + 0.52f * rain);
        const f32 sc[4] = {0.62f * bright, 0.72f * bright, 0.94f * bright, a};
        PortModels3DDraw::AddEffect(9, s.mX, s.mY, s.mZ, size, size, 0.0f, sc, true, true);
        i++;
    }
    if (rain <= 0.001f)
    {
        return;
    }
    const f32 ri = ClampF(rain, 0.0f, 1.0f);
    RainVolume vol;
    vol.mGround = ground;
    vol.mFromAbove = pFwd[2] < -0.95f; // the camera looks straight down: the top-down view (and the audit camera)
    if (vol.mFromAbove)
    {
        // The street the lens sees: the eye h·tan(halfFov) wide either way (the aspect makes it wider across). A
        // drop lands inside that rectangle — falling, its projection only moves inward from the eye, so a drop that
        // lands outside the view is never seen.
        const f32 h = pEye[2] - ground;
        const f32 halfV = h * tanHalfFov * 1.10f;
        vol.mCx = pEye[0];
        vol.mCy = pEye[1];
        vol.mHalfX = halfV * (aspect > 1.0f ? aspect : 1.0f);
        vol.mHalfY = halfV;
        vol.mTop = fmaxf(h - 0.6f, 1.0f);
        vol.mEyeX = pEye[0];
        vol.mEyeY = pEye[1];
        vol.mEyeZ = pEye[2];
    }
    else
    {
        vol.mCx = pFocus[0] + pFwd[0] * 5.0f;
        vol.mCy = pFocus[1] + pFwd[1] * 5.0f;
        vol.mHalfX = kDropHalf;
        vol.mHalfY = kDropHalf;
        vol.mTop = kDropTop;
        vol.mEyeX = pEye[0];
        vol.mEyeY = pEye[1];
        vol.mEyeZ = pEye[2];
    }
    // Finer drops than the falloff of the count: a drizzle still has many small streaks, a storm the full set.
    const s32 want = static_cast<s32>(static_cast<f32>(kMaxDrops) * powf(ri, 0.62f));
    if (sNumDrops > want)
    {
        sNumDrops = want;
    }
    while (sNumDrops < want)
    {
        SpawnDrop(sDrops[sNumDrops++], vol, true, ri);
    }
    f32 windX, windY;
    Wind(&windX, &windY, ClampF(rain, 0.0f, 1.0f));
    // Screen-space slant from the wind across the camera's right axis (worldUp x fwd = (-fy, fx, 0)).
    const f32 rlen = sqrtf(pFwd[0] * pFwd[0] + pFwd[1] * pFwd[1]);
    f32 windRight = 0.0f;
    if (rlen > 1e-4f)
    {
        windRight = (windX * (-pFwd[1]) + windY * pFwd[0]) / rlen;
    }
    const f32 slant = windRight / 24.0f;
    // A drizzle's streaks are faint, a storm's bright.
    const f32 col[4] = {0.64f * bright, 0.74f * bright, 0.95f * bright, 0.55f * (0.52f + 0.48f * ClampF(rain, 0.0f, 1.0f))};
    const f32 splashChance = 0.06f + 0.26f * ClampF(rain, 0.0f, 1.0f);
    for (s32 i = 0; i < sNumDrops; i++)
    {
        Drop& d = sDrops[i];
        d.mZ -= d.mSpeed * dt;
        d.mX += windX * dt;
        d.mY += windY * dt;
        if (d.mZ < ground || fabsf(d.mX - vol.mCx) > vol.mHalfX + 2.0f || fabsf(d.mY - vol.mCy) > vol.mHalfY + 2.0f)
        {
            if (d.mZ < ground && DropRnd() < splashChance)
            {
                SpawnSplash(d.mX, d.mY, ground + 0.02f, ri);
            }
            SpawnDrop(d, vol, false, ri);
        }
        if (vol.mFromAbove)
        {
            DrawDropFromAbove(d, vol, windX, windY, col);
        }
        else
        {
            PortModels3DDraw::AddEffect(8, d.mX, d.mY, d.mZ, d.mWidth, d.mLen, slant, col, true);
        }
    }
}

// The top-down rain in the classic 2D frame (`REG2_3D_TD2D`): the game's own straight-down projection — the eye
// mCurPos.mZ + 8 over the street (the street sits at z = 2, the camera one level below it: 7 cells up) — so a drop
// falling at height z' is drawn at its landing point scaled out from the screen centre by h/(h − z'). That is the
// same radial streak the 3D top-down view draws: it starts long and far out near the eye and slides along its own
// line into the spot it lands on, instead of a dash sliding across the picture. Same world clock as the 3D drops,
// so a paused game holds them still.
const s32 kMaxRainQuads = 160;
f32 RainHash(u32 n)
{
    u32 x = n * 747796405u + 2891336453u;
    x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
    return static_cast<f32>((x >> 22u) ^ x) / 4294967295.0f;
}

void DrawTopDownRain(const Camera* pCam, const f32* fog)
{
    const f32 rain = EffectiveRain();
    const f32 ri = ClampF(rain, 0.0f, 1.0f);
    const s32 count = static_cast<s32>(powf(ri, 0.62f) * 150.0f);
    if (count <= 0)
    {
        return;
    }
    const f32 sw = static_cast<f32>(pCam->mScreenPxWidth), sh = static_cast<f32>(pCam->mScreenPxHeight);
    const f32 scrCx = static_cast<f32>(pCam->mScreenPxCenterX), scrCy = static_cast<f32>(pCam->mScreenPxCenterY);
    const f32 cellU = 1.0f / static_cast<f32>(kCols), cellV = 1.0f / static_cast<f32>(kRows);
    const f32 u = ((kVeilCell % kCols) + 0.5f) * cellU, v = ((kVeilCell / kCols) + 0.5f) * cellV;
    const f32 t = static_cast<f32>(PortFrameLoop::WorldSeconds());
    const f32 unit = sh / 1080.0f;
    // The eye's height over the street in the game's top-down projection (mCurPos.mZ + 8 over the street at z = 2).
    const f32 eyeH = ClampF(pCam->mCurPos.mZ.ToFloat() + 6.0f, 4.0f, 12.0f);
    const f32 alpha0 = ClampF(0.08f + 0.26f * ri, 0.0f, 1.0f);
    const f32 r = ClampF(fog[0] * 1.25f + 0.10f, 0.0f, 1.0f);
    const f32 g = ClampF(fog[1] * 1.25f + 0.10f, 0.0f, 1.0f);
    const f32 b = ClampF(fog[2] * 1.25f + 0.10f, 0.0f, 1.0f);
    const u32 col = Rgba(static_cast<u32>(r * 255.0f), static_cast<u32>(g * 255.0f), static_cast<u32>(b * 255.0f),
                         static_cast<u32>(ClampF(0.08f + 0.26f * ri, 0.0f, 1.0f) * 255.0f));
    static f32 sXyuv[kMaxRainQuads * 6 * 4];
    static u32 sColours[kMaxRainQuads * 6];
    static const s32 kOrder[6] = {0, 1, 2, 0, 2, 3};
    s32 n = 0;
    for (s32 i = 0; i < count && n + 6 <= kMaxRainQuads * 6; i++)
    {
        const f32 r1 = RainHash(static_cast<u32>(i) * 3u + 1u);
        const f32 r2 = RainHash(static_cast<u32>(i) * 3u + 2u);
        const f32 r3 = RainHash(static_cast<u32>(i) * 3u + 3u);
        const f32 lampX = r1 * sw, lampY = r2 * sh; // where the drop lands, on the screen
        const f32 fall = 0.34f + 0.20f * r3; // seconds from the eye to the street
        const f32 ph = fmodf(t / fall + r1 * 7.0f, 1.0f); // 0 at the top of the fall .. 1 landed
        const f32 z = (1.0f - ph) * (eyeH - 0.45f); // the head's height above the street
        const f32 near = ClampF((eyeH - z - 0.45f) / 2.2f, 0.0f, 1.0f);
        if (near <= 0.01f)
        {
            continue;
        }
        const f32 lenW = (0.62f + 0.72f * ri) * (0.70f + 0.60f * r2); // the streak's length, world cells
        const f32 zt = fminf(z + lenW, eyeH - 0.45f);
        const f32 k0 = eyeH / fmaxf(eyeH - z, 0.25f), k1 = eyeH / fmaxf(eyeH - zt, 0.25f);
        const f32 hx = scrCx + (lampX - scrCx) * k0, hy = scrCy + (lampY - scrCy) * k0;
        const f32 tx = scrCx + (lampX - scrCx) * k1, ty = scrCy + (lampY - scrCy) * k1;
        const f32 dx = tx - hx, dy = ty - hy;
        const f32 len = sqrtf(dx * dx + dy * dy);
        if (len < 0.05f * unit)
        {
            continue;
        }
        const f32 wid = fminf(1.5f * unit * (0.70f + 0.50f * ri) * k0, 26.0f * unit);
        const f32 nx = -dy / len * wid * 0.5f, ny = dx / len * wid * 0.5f;
        const f32 qx[4] = {hx - nx, hx + nx, tx + nx, tx - nx};
        const f32 qy[4] = {hy - ny, hy + ny, ty + ny, ty - ny};
        const u32 c = Rgba(static_cast<u32>(r * 255.0f), static_cast<u32>(g * 255.0f), static_cast<u32>(b * 255.0f),
                           static_cast<u32>(ClampF(alpha0 * near, 0.0f, 1.0f) * 255.0f));
        for (s32 k = 0; k < 6; k++)
        {
            const s32 ci = kOrder[k];
            sXyuv[n * 4] = qx[ci];
            sXyuv[n * 4 + 1] = qy[ci];
            sXyuv[n * 4 + 2] = u;
            sXyuv[n * 4 + 3] = v;
            sColours[n] = c;
            n++;
        }
    }
    // The splashes: a few rings on the ground, each spreading and fading over its own short cycle at a hash-placed
    // spot (fixed spots, so they glisten on the street instead of travelling with the falling streaks).
    const s32 rings = static_cast<s32>(powf(ri, 0.62f) * 26.0f);
    const f32 ru = ((kRippleCell % kCols) + 0.5f) * cellU, rv = ((kRippleCell / kCols) + 0.5f) * cellV;
    const f32 qu = cellU * 0.48f, qv = cellV * 0.48f;
    for (s32 i = 0; i < rings && n + 6 <= kMaxRainQuads * 6; i++)
    {
        const f32 h1 = RainHash(static_cast<u32>(i) * 7u + 101u);
        const f32 h2 = RainHash(static_cast<u32>(i) * 7u + 202u);
        const f32 h3 = RainHash(static_cast<u32>(i) * 7u + 303u);
        const f32 cyc = 0.30f + 0.22f * h3;
        const f32 ph = fmodf(t / cyc + h1 * 7.0f, 1.0f);
        const f32 half = (2.4f + 4.2f * h2) * unit * (0.70f + 0.40f * ri) * (0.55f + 1.0f * ph);
        const f32 sxq = h1 * sw, syq = h2 * sh;
        const f32 fade = (1.0f - ph) * (1.0f - ph);
        const u32 rcol = Rgba(static_cast<u32>(r * 255.0f), static_cast<u32>(g * 255.0f), static_cast<u32>(b * 255.0f),
                              static_cast<u32>(ClampF(fade * (0.12f + 0.30f * rain), 0.0f, 1.0f) * 255.0f));
        const f32 qx[4] = {sxq - half, sxq + half, sxq + half, sxq - half};
        const f32 qy[4] = {syq - half, syq - half, syq + half, syq + half};
        const f32 uu[4] = {ru - qu, ru + qu, ru + qu, ru - qu};
        const f32 vv[4] = {rv - qv, rv - qv, rv + qv, rv + qv};
        for (s32 k = 0; k < 6; k++)
        {
            const s32 c = kOrder[k];
            sXyuv[n * 4] = qx[c];
            sXyuv[n * 4 + 1] = qy[c];
            sXyuv[n * 4 + 2] = uu[c];
            sXyuv[n * 4 + 3] = vv[c];
            sColours[n] = rcol;
            n++;
        }
    }
    if (n > 0)
    {
        port_DrawMinimap(kAtlasSlot, kAtlasW, kAtlasH, sAtlas, sAtlasVersion, sXyuv, sColours, n);
    }
}
#endif
} // namespace

void Start()
{
    sStarted = false;
    sSimOn = false;
    sBlending = false;
    sBlendT = 0.0f;
    sBlendDur = 0.0f;
    sHold = 0.0f;
    sStage = kClear;
    sToStage = kClear;
    sClock = 0.0f;
    sWetClock = 0.0f;
    sLastRun = 0.0;
    sNow = kStages[kClear].mVec;
    sFrom = sNow;
    sTo = sNow;
    sNumWisps = 0;
    sPushedId = 0;
#if defined(GTA2_PORT_SDL)
    sNumDrops = 0;
    sNumSplashes = 0;
    sDropTime = -1.0;
#endif
    static const char sSeedAnchor = 0;
    sRng = (static_cast<u32>(reinterpret_cast<uintptr_t>(&sSeedAnchor)) * 2654435761u) ^
               (static_cast<u32>(PortFrameLoop::StepCount()) * 40503u) |
           1u;
}

void Reset()
{
    sNumWisps = 0;
    sPushedId = 0;
    sStarted = false;
    sSimOn = false;
    sBlending = false;
    sLastRun = 0.0;
    sClock = 0.0f;
    sWetClock = 0.0f;
    sHold = 0.0f;
    sNow = kStages[kClear].mVec;
#if defined(GTA2_PORT_SDL)
    sNumDrops = 0;
    sNumSplashes = 0;
    sDropTime = -1.0;
    port_WeatherLoop("rain_loop.wav", 0);
#endif
}

f32 Density()
{
    const bool on = PortSettings::Weather();
    const f64 now = PortFrameLoop::WorldSeconds();
    if (!sStarted)
    {
        sLastRun = now;
        TickWeather(0.0f, on);
    }
    else
    {
        f64 dt = now - sLastRun;
        sLastRun = now;
        if (dt < 0.0)
        {
            dt = 0.0;
        }
        if (dt > 1.0)
        {
            dt = 1.0;
        }
        TickWeather(static_cast<f32>(dt), on);
    }
    return EffectiveVec().mFog;
}

void DrawTopDown()
{
    if (gPortNoDraw || !gViewCamera)
    {
        return;
    }
#if defined(GTA2_PORT_SDL)
    if (PortFrame3D::TppActive() || PortFrame3D::TopDown3D())
    {
        // The 3D pipeline draws the frame (the 3D view, or the top-down view it also draws since turn 486): the
        // weather's fog, wisps, rain and flashes come from Add3D and the pass, and this 2D layer is not seen.
        return;
    }
#endif
    const f32 dens = Density();
#if defined(GTA2_PORT_SDL)
    UpdateWeatherAudio();
    // The top-down view hands the pass the same simulated state as the 3D one (and gets the storm's lightning
    // through EffectiveSun and WeatherFlash), so the two views show the same weather.
    PushPass3D();
#endif
    if (dens <= 0.001f && EffectiveRain() <= 0.001f)
    {
        sNumWisps = 0;
        return;
    }
    if (!MakeAtlas())
    {
        if (Debug())
        {
            static s32 sWarned;
            if ((sWarned++ % 120) == 0)
            {
                fprintf(stderr, "[weather] 2d: no fog atlas (no style cloud art)\n");
            }
        }
        return;
    }
    s32 count = 0;
    f32 veil = 0.0f, alpha = 0.0f;
    if (dens > 0.001f)
    {
        DensityLevels(dens, &count, &veil, &alpha);
    }
    const Camera* pCam = gViewCamera;
    const f32 camZ = pCam->mCurPos.mZ.ToFloat();
    const f32 ground = camZ; // the projection's own level: the camera sits "8" above the ground it frames
    const f32 scale = pCam->mScreenScale.x.ToFloat();
    const f32 camX = pCam->mCurPos.mX.ToFloat(), camY = pCam->mCurPos.mY.ToFloat();
    const f32 cx = static_cast<f32>(pCam->mScreenPxCenterX), cy = static_cast<f32>(pCam->mScreenPxCenterY);
    const f32 d = 8.0f;
    const f32 halfW = cx * d / scale, halfH = cy * d / scale;
    const f32 mx = halfW * 2.0f * 0.25f + 3.0f, my = halfH * 2.0f * 0.25f + 3.0f;
    const f32 x0 = camX - halfW - mx, x1 = camX + halfW + mx;
    const f32 y0 = camY - halfH - my, y1 = camY + halfH + my;
    AdvanceWisps(x0, y0, x1, y1, ground, camZ + 8.0f, count);

    f32 fog[3];
    FogColour(fog);
    const u32 fogR = static_cast<u32>(fog[0] * 255.0f) & 0xFF;
    const u32 fogG = static_cast<u32>(fog[1] * 255.0f) & 0xFF;
    const u32 fogB = static_cast<u32>(fog[2] * 255.0f) & 0xFF;
    const f32 cellU = 1.0f / static_cast<f32>(kCols), cellV = 1.0f / static_cast<f32>(kRows);
    port_AddMinimap(false);

    // The veil first: one quad over the whole frame on the atlas's opaque white cell.
    if (veil > 0.002f)
    {
        const f32 sw = static_cast<f32>(pCam->mScreenPxWidth), sh = static_cast<f32>(pCam->mScreenPxHeight);
        const f32 u = ((kVeilCell % kCols) + 0.5f) * cellU, v = ((kVeilCell / kCols) + 0.5f) * cellV;
        const f32 qx[4] = {0.0f, sw, sw, 0.0f}, qy[4] = {0.0f, 0.0f, sh, sh};
        static const s32 kOrder[6] = {0, 1, 2, 0, 2, 3};
        f32 xyuv[24];
        u32 colours[6];
        const u32 col = Rgba(fogR, fogG, fogB, static_cast<u32>(ClampF(veil, 0.0f, 1.0f) * 255.0f));
        for (s32 i = 0; i < 6; i++)
        {
            xyuv[i * 4] = qx[kOrder[i]];
            xyuv[i * 4 + 1] = qy[kOrder[i]];
            xyuv[i * 4 + 2] = u;
            xyuv[i * 4 + 3] = v;
            colours[i] = col;
        }
        port_DrawMinimap(kAtlasSlot, kAtlasW, kAtlasH, sAtlas, sAtlasVersion, xyuv, colours, 6);
    }

    // The wisps: the lower ones first, the higher ones (nearer the lens) over them, all in one call a pass.
    static f32 sXyuv[kMaxWisps * 6 * 4];
    static u32 sColours[kMaxWisps * 6];
    static const s32 kOrder[6] = {0, 1, 2, 0, 2, 3};
    for (s32 pass = 0; pass < 2; pass++)
    {
        s32 n = 0;
        for (s32 i = 0; i < sNumWisps; i++)
        {
            const Wisp& p = sWisps[i];
            if ((p.mZ > ground + 1.8f) != (pass == 1))
            {
                continue;
            }
            const f32 wispX = p.mX + p.mOx, wispY = p.mY + p.mOy;
            f32 glow = 0.0f, heat = 0.0f;
            Warmth(wispX, wispY, &glow, &heat);
            const u32 a = static_cast<u32>(ClampF(alpha * WispFade(p) * (1.0f - heat), 0.0f, 1.0f) * 255.0f);
            if (a == 0)
            {
                continue;
            }
            // Near a fire or a blast the grey haze takes a glowing orange, whatever the world's light.
            f32 fr = fog[0], fg = fog[1], fb = fog[2];
            if (glow > 0.0f)
            {
                fr += (1.00f - fr) * glow;
                fg += (0.55f - fg) * glow;
                fb += (0.22f - fb) * glow;
            }
            const u32 col = Rgba(static_cast<u32>(fr * 255.0f), static_cast<u32>(fg * 255.0f),
                                 static_cast<u32>(fb * 255.0f), a);
            // Smaller than the 3D view's (Add3D): the top-down view shows a dozen cells, a wisp has to be a patch
            // of haze in it, not half the screen.
            const f32 sw = p.mSize * 0.80f, sh = sw * sAspect[p.mPic];
            const f32 cs = cosf(p.mRot), sn = sinf(p.mRot);
            const f32 rhw = 1.0f / (camZ + (8.0f - p.mZ));
            const f32 cu0 = (p.mPic % kCols) * cellU, cv0 = (p.mPic / kCols) * cellV;
            f32 sx[4], sy[4], su[4], sv[4];
            for (s32 c = 0; c < 4; c++)
            {
                const f32 lx = (c == 1 || c == 2) ? sw * 0.5f : -sw * 0.5f;
                const f32 ly = (c >= 2) ? sh * 0.5f : -sh * 0.5f;
                const f32 wx = wispX + lx * cs - ly * sn, wy = wispY + lx * sn + ly * cs;
                sx[c] = scale * (wx - camX) * rhw + cx;
                sy[c] = scale * (wy - camY) * rhw + cy;
                su[c] = cu0 + ((c == 1 || c == 2) ? cellU : 0.0f);
                sv[c] = cv0 + ((c >= 2) ? cellV : 0.0f);
            }
            for (s32 k = 0; k < 6; k++)
            {
                const s32 c = kOrder[k];
                f32* pDst = &sXyuv[n * 4];
                pDst[0] = sx[c];
                pDst[1] = sy[c];
                pDst[2] = su[c];
                pDst[3] = sv[c];
                sColours[n] = col;
                n++;
            }
        }
        if (n > 0)
        {
            port_DrawMinimap(kAtlasSlot, kAtlasW, kAtlasH, sAtlas, sAtlasVersion, sXyuv, sColours, n);
        }
    }
#if defined(GTA2_PORT_SDL)
    if (EffectiveRain() > 0.001f)
    {
        DrawTopDownRain(pCam, fog);
    }
    // The storm's lightning in the top-down view: the game's own tile shader does not take the weather's sun, so
    // the flash is a cool veil over the frame (the 3D view gets the same flash from EffectiveSun and the sky).
    const f32 flash = PortPass3D::WeatherFlash();
    if (flash > 0.001f)
    {
        const f32 sw = static_cast<f32>(pCam->mScreenPxWidth), sh = static_cast<f32>(pCam->mScreenPxHeight);
        const f32 u = ((kVeilCell % kCols) + 0.5f) * cellU, v = ((kVeilCell / kCols) + 0.5f) * cellV;
        const f32 qx[4] = {0.0f, sw, sw, 0.0f}, qy[4] = {0.0f, 0.0f, sh, sh};
        static const s32 kOrder[6] = {0, 1, 2, 0, 2, 3};
        f32 xyuv[24];
        u32 colours[6];
        const u32 col = Rgba(215, 228, 255, static_cast<u32>(ClampF(flash * 0.42f, 0.0f, 1.0f) * 255.0f));
        for (s32 i = 0; i < 6; i++)
        {
            xyuv[i * 4] = qx[kOrder[i]];
            xyuv[i * 4 + 1] = qy[kOrder[i]];
            xyuv[i * 4 + 2] = u;
            xyuv[i * 4 + 3] = v;
            colours[i] = col;
        }
        port_DrawMinimap(kAtlasSlot, kAtlasW, kAtlasH, sAtlas, sAtlasVersion, xyuv, colours, 6);
    }
#endif
}

void Add3D(const f32* pEye, const f32* pFwd, const f32* pFocus, f32 tanHalfFov, f32 aspect)
{
#if defined(GTA2_PORT_SDL)
    if (!pEye || !pFwd || !pFocus || !(PortFrame3D::TppActive() || PortFrame3D::TopDown3D()))
    {
        return;
    }
    const f32 dens = Density();
    // The simulation hands the pass its blended state (sun, haze, cloud cover, rain, storm, sky colours), unless
    // REG2_3D_WEATHER fixes the pass's preset. The shared shader core makes the fog a volume (SceneFog in
    // core.glsl): a ground layer, drifting banks and the sun's glow in it.
    PushPass3D();
    UpdateWeatherAudio();
    AdvanceRain(pEye, pFwd, pFocus, tanHalfFov, aspect);
    if (dens <= 0.001f)
    {
        sNumWisps = 0;
        return;
    }
    s32 count = 0;
    f32 veil = 0.0f, alpha = 0.0f;
    DensityLevels(dens, &count, &veil, &alpha);
    const f32 ground = pFocus[2] - 0.46f; // the feet: frame3d.cpp's kFocusHeight
    const f32 camZ = pEye[2];
    const f32 cx = pFocus[0] + pFwd[0] * 5.0f, cy = pFocus[1] + pFwd[1] * 5.0f;
    const f32 half = 20.0f;
    const f32 x0 = cx - half, x1 = cx + half, y0 = cy - half, y1 = cy + half;
    AdvanceWisps(x0, y0, x1, y1, ground, camZ, count * 2);
    f32 fog[3];
    FogColour(fog);
    for (s32 i = 0; i < sNumWisps; i++)
    {
        const Wisp& p = sWisps[i];
        const f32 wispX = p.mX + p.mOx, wispY = p.mY + p.mOy;
        f32 glow = 0.0f, heat = 0.0f;
        Warmth(wispX, wispY, &glow, &heat);
        const f32 a = ClampF(alpha * WispFade(p) * (1.0f - heat) * 0.40f, 0.0f, 1.0f);
        if (a < 0.004f)
        {
            continue;
        }
        // Big soft volumes around the character (the smoke puff's soft billboard, slot 0), low alpha so they add
        // up into air rather than cloth: the layer the shader's height fog cannot draw by itself.
        const f32 size = p.mSize * 2.2f;
        f32 fr = fog[0], fg = fog[1], fb = fog[2];
        if (glow > 0.0f)
        {
            fr += (1.00f - fr) * glow;
            fg += (0.55f - fg) * glow;
            fb += (0.22f - fb) * glow;
        }
        const f32 col[4] = {fr, fg, fb, a};
        PortModels3DDraw::AddEffect(0, wispX, wispY, p.mZ, size, size, p.mRot, col, false);
    }
#else
    (void)pEye;
    (void)pFwd;
    (void)pFocus;
#endif
}
} // namespace PortWeather
