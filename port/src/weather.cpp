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
#include "map_0x370.hpp"
#include "net_hooks.hpp"
#include "blastextras.hpp"
#include "fire_smoke.hpp"
#include "settings.hpp"
#include "sound_obj.hpp"
#include "sprite.hpp"
#include "winmain.hpp"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
#include "../3D/frame3d.hpp"
#include "../3D/models3d_draw.hpp"
// reG2-3D (turn 637): the shared effect particle layer (PortParticles) - one quad list for both views.
#include "particles.hpp"
#include "pause_menu.hpp"
#include "../3D/pass3d.hpp"
// The weather's own sounds in the mixer (compat/src/miles.cpp): looping WAVs (rain) and one-shot WAVs (thunder)
// under the runtime's assets/audio.
const int kWeatherLoops = 4; // port_platform.hpp
bool port_WeatherLoop(int layer, const char* name, int volume);
bool port_WeatherPlay(const char* name, int volume);
#endif

// port/3D/frame3d.cpp / port/renderer/gbh_api.cpp: the port's own interface quads on a texture uploaded by version.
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
// and back), and every change blends the whole vector
// from the old stage to the new one over tens of seconds. The weather is therefore always one thing: the sun never
// shines through rain, rain arrives only after the sky has clouded over, and thunder only in a storm. Rain comes in
// intensities from a fine drizzle (a few faint, short streaks, hardly any splash) through light rain and rain up to
// a driving storm (dense, long, wind-slanted streaks, big splashes), and every wet visit draws its own intensity
// inside its stage's range. Fog is no stage of its own: it lies over whatever the sky does, as thick as the hour and
// that weather make it (FogTarget), or as the FOG setting has it while DYNAMIC WEATHER is off.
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
    kStageCount
};

const char* const kStageNames[kStageCount] = {"clear", "partly cloudy", "overcast", "drizzle", "light rain", "rain", "storm"};

struct WeatherVec
{
    f32 mSun;        // what the pass keeps of the sun (1 full sun .. 0.12 storm)
    f32 mAmbient;    // the pass's ambient scale
    f32 mFog3D;      // the pass's world fog density (SceneFog)
    f32 mCloud;      // cloud cover, 0..1
    f32 mRain;       // rain intensity, 0..1
    f32 mStorm;      // thunderstorm intensity, 0..1 (the lightning)
    f32 mTop[3];     // sky zenith colour
    f32 mHorizon[3]; // sky horizon colour
    f32 mMist;       // the fog this weather brings at any hour, as a density of the 2D wisps (0..kMaxDensity)
    f32 mDawn;       // and what comes on top of it at dawn
    f32 mFog;        // the fog there is (WithFog), 0 in the stages' own
};

struct StageDef
{
    WeatherVec mVec;
    f32 mDurLo, mDurHi; // how long the stage holds before the next one is picked, seconds
};

// The stages, each a complete and consistent weather picture. The rain stages draw their own mRain per visit (StageVec),
// so the wet stages cover the whole scale from drizzle to a storm. The mRain column here is the stage's midpoint (what
// REG2_3D_WET=<stage> shows). The last two columns are its fog: at any hour, and at dawn.
// turn 920: the holds are about a third of what they were (they were 90..300 s for a clear sky and 35..240 s for the
// others with a 20..110 s blend on top, so a player could sit through a whole visit without the sky ever changing).
// Now a stage lasts some 20..110 s and the blend into the next one at most 48 s: a clear sky clouds over, rains and
// clears again inside a few minutes of play.
const StageDef kStages[kStageCount] = {
    {{1.00f, 1.00f, 0.0024f, 0.18f, 0.00f, 0.00f, {0.42f, 0.52f, 0.67f}, {0.75f, 0.80f, 0.86f}, 0.00f, 2.00f}, 45.0f, 150.0f},
    {{0.85f, 0.94f, 0.0030f, 0.45f, 0.00f, 0.00f, {0.44f, 0.53f, 0.68f}, {0.74f, 0.79f, 0.85f}, 0.00f, 1.70f}, 30.0f, 100.0f},
    {{0.45f, 0.80f, 0.0060f, 0.88f, 0.00f, 0.00f, {0.52f, 0.54f, 0.56f}, {0.62f, 0.63f, 0.64f}, 0.15f, 1.70f}, 30.0f, 100.0f},
    {{0.36f, 0.76f, 0.0066f, 0.93f, 0.15f, 0.00f, {0.45f, 0.48f, 0.53f}, {0.57f, 0.60f, 0.65f}, 0.70f, 2.00f}, 25.0f, 70.0f},
    {{0.30f, 0.72f, 0.0072f, 0.97f, 0.35f, 0.00f, {0.40f, 0.43f, 0.48f}, {0.52f, 0.55f, 0.60f}, 0.55f, 1.40f}, 22.0f, 65.0f},
    {{0.20f, 0.60f, 0.0100f, 1.00f, 0.72f, 0.00f, {0.34f, 0.37f, 0.42f}, {0.44f, 0.47f, 0.52f}, 0.45f, 0.90f}, 22.0f, 75.0f},
    {{0.12f, 0.52f, 0.0140f, 1.00f, 1.00f, 1.00f, {0.20f, 0.23f, 0.29f}, {0.30f, 0.33f, 0.38f}, 0.30f, 0.50f}, 18.0f, 50.0f},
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

f32 SmoothF(f32 a, f32 b, f32 x)
{
    const f32 t = ClampF((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The hour's distance from `peak` on the 24 h clock: 0 at the peak, 12 at the opposite hour. Wraps through
// midnight, so a curve peaked in the evening or before dawn has no discontinuity.
f32 HourDistance(f32 hour, f32 peak)
{
    f32 d = fabsf(hour - peak);
    return d > 12.0f ? 24.0f - d : d;
}

// How much of the dawn's fog lies at this hour: it gathers after midnight, is thickest from 3:00 to 7:00 and has lifted
// by 11:00. Smooth in the hour, so it comes and goes with the clock.
f32 DawnShare()
{
    if (!PortSettings::DayNightCycle())
    {
        return 0.30f; // no day-night cycle: a little of it at any time
    }
    return 1.0f - SmoothF(2.0f, 6.0f, HourDistance(PortDayNight::Hour(), 5.0f));
}

// How likely a storm is to grow out of rain: most in the warm afternoon and evening (peaked at 18:00, full from
// noon to midnight), least around dawn. Smooth in the hour for the same reason as the fog.
f32 StormLikelihood()
{
    if (!PortSettings::DayNightCycle())
    {
        return 0.80f;
    }
    return 0.45f + 0.55f * (1.0f - SmoothF(6.0f, 10.0f, HourDistance(PortDayNight::Hour(), 18.0f)));
}

WeatherVec LerpVec(const WeatherVec& a, const WeatherVec& b, f32 t)
{
    WeatherVec v;
    v.mSun = a.mSun + (b.mSun - a.mSun) * t;
    v.mAmbient = a.mAmbient + (b.mAmbient - a.mAmbient) * t;
    v.mFog3D = a.mFog3D + (b.mFog3D - a.mFog3D) * t;
    v.mMist = a.mMist + (b.mMist - a.mMist) * t;
    v.mDawn = a.mDawn + (b.mDawn - a.mDawn) * t;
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
    for (s32 i = 0; i < 3; i++)
    {
        d = fmaxf(d, fabsf(a.mTop[i] - b.mTop[i]) * 2.0f);
        d = fmaxf(d, fabsf(a.mHorizon[i] - b.mHorizon[i]) * 2.0f);
    }
    return d;
}

// How tired the weather is of its own wet spell, 0..1: after a while in the rain the front moves on and the sky
// dries out instead of bouncing between rain and storm forever. A wet spell therefore has an arc — it builds, rains
// (with a storm or two), and then clears. turn 920: the clock follows the shorter holds (the wet stages now run
// 22..75 s each), so the arc is spent in about a minute and a half of rain instead of four.
f32 WetFatigue()
{
    return ClampF((sWetClock - 45.0f) / 90.0f, 0.0f, 1.0f);
}

// The next stage from `from`: only logical neighbours, weighted by the time of day (storms in the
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
    const f32 storm = StormLikelihood();
    const f32 tired = WetFatigue();
    switch (from)
    {
        case kClear:
            c[n++] = {kPartlyCloudy, 0.78f};
            break;
        case kPartlyCloudy:
            c[n++] = {kClear, 0.40f};
            c[n++] = {kOvercast, 0.45f};
            break;
        case kOvercast:
            c[n++] = {kPartlyCloudy, 0.28f};
            c[n++] = {kDrizzle, 0.30f};
            c[n++] = {kLightRain, 0.30f};
            break;
        case kDrizzle:
            // A drizzle either settles back into cloud or builds into a real rain; the more tired the wet spell is,
            // the more it gives up and clears.
            c[n++] = {kOvercast, 0.46f + 0.30f * tired};
            c[n++] = {kLightRain, 0.42f * (1.0f - 0.55f * tired)};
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
        default:
            return kClear;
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

// The stage a fresh simulation begins in.
s32 PickStart()
{
    const f32 r = Rnd();
    return r < 0.45f ? kClear : (r < 0.85f ? kPartlyCloudy : kOvercast);
}

f32 StageHold(s32 stage)
{
    return kStages[stage].mDurLo + (kStages[stage].mDurHi - kStages[stage].mDurLo) * Rnd();
}

// The target vector of a stage: the rain intensity of the wet stages is drawn afresh for each visit — one visit is a thin drizzle, the next a downpour, and a storm draws between a
// steady heavy rain and a full squall. The sky colours follow the intensity a little so the downpour is darker.
WeatherVec StageVec(s32 stage)
{
    WeatherVec v = kStages[stage].mVec;
    if (stage == kDrizzle || stage == kLightRain || stage == kRain || stage == kStorm)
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
    // turn 920: the blend was 20..110 s (18 + 55·distance + 12·random) — with the holds shortened the fronts have to
    // come in at a speed a player can watch: 10..48 s, still longer for a bigger change of sky.
    sBlendDur = ClampF(8.0f + 24.0f * VecDistance(sFrom, sTo) + 6.0f * Rnd(), 10.0f, 48.0f);
    sBlending = true;
    if (Debug())
    {
        fprintf(stderr, "[weather] -> %s (blend %.0f s)\n", kStageNames[to], static_cast<double>(sBlendDur));
    }
}

// One advance of the simulation by `dt` (seconds of the world clock). With DYNAMIC WEATHER off the sky goes over to the
// stage `fixed` (no snap) and stays there; with it on the stages follow each other by PickNext().
void TickWeather(f32 dt, bool on, s32 fixed)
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
        sStage = on ? PickStart() : fixed;
        sToStage = sStage;
        sNow = on ? StageVec(sStage) : kStages[sStage].mVec;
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
        // The player chose this weather in the menu and looks for it as he leaves that: it comes in a few seconds.
        if (sSimOn || sToStage != fixed)
        {
            sSimOn = false;
            sFrom = sNow;
            sToStage = fixed;
            sTo = kStages[fixed].mVec;
            sBlendT = 0.0f;
            sBlendDur = 5.0f;
            sBlending = true;
            if (Debug())
            {
                fprintf(stderr, "[weather] fixed: %s\n", kStageNames[fixed]);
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
        // turn 920: a little of the plain ramp under the smoothstep (0.30·u + 0.70·u²(3−2u)): a pure smoothstep
        // barely leaves its start, so the first few seconds of a change looked like nothing happening and then the
        // sky moved at once. Still eases out softly into the new stage, and still ends at exactly 1.
        const f32 w = 0.30f * u + 0.70f * u * u * (3.0f - 2.0f * u);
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

f32 sStreets = -1.0f; // the streets' wetness of the save just loaded, until the first frame takes it
f32 sFog; // the fog's density now
f32 sFogLuck = 0.7f; // how much of a fog this day's dawn has: some mornings are nearly clear
bool sFogNoon; // it has been drawn for the dawn to come

f32 DrawFogLuck()
{
    return Rnd() < 0.25f ? 0.15f : 0.45f + 0.55f * Rnd();
}

// The fog's density for this hour and this weather; with DYNAMIC WEATHER off the FOG setting's own (`share`, 0..1).
f32 FogTarget(bool on, f32 share)
{
    return on ? sNow.mMist + sNow.mDawn * DawnShare() * sFogLuck : 2.6f * share;
}

void TickFog(f32 dt, bool on, f32 share, bool start)
{
    const bool noon = HourDistance(PortDayNight::Hour(), 14.0f) < 2.0f;
    if (start || (noon && !sFogNoon))
    {
        sFogLuck = DrawFogLuck();
    }
    sFogNoon = noon;
    const f32 to = ClampF(FogTarget(on, share), 0.0f, kMaxDensity);
    // What the player sets he sees as he leaves the menu; the weather's own fog gathers and thins slowly.
    sFog = start ? to : sFog + (to - sFog) * (1.0f - expf(-dt / (on ? 10.0f : 1.5f)));
    if (Debug())
    {
        static f32 sTold = -1.0f;
        if (fabsf(sFog - sTold) > 0.25f || start)
        {
            sTold = sFog;
            fprintf(stderr, "[weather] fog %.2f at %.1f h, %s, luck %.2f\n", static_cast<double>(sFog),
                    static_cast<double>(PortDayNight::Hour()), kStageNames[sToStage], static_cast<double>(sFogLuck));
        }
    }
}

// A weather with fog of this density over it: the haze thickens, the sun and the sky go pale, as bright as that weather is.
WeatherVec WithFog(const WeatherVec& in, f32 density)
{
    WeatherVec v = in;
    v.mFog = density;
    if (density < 0.01f)
    {
        return v;
    }
    const f32 k = ClampF(density / 2.6f, 0.0f, 1.0f), veil = ClampF(density / 0.9f, 0.0f, 1.0f);
    const f32 pale[2][3] = {{0.68f, 0.69f, 0.70f}, {0.78f, 0.79f, 0.79f}};
    v.mFog3D += fmaxf(0.0100f + 0.0042f * density + 0.0102f * density * density - v.mFog3D, 0.0f) * veil;
    v.mSun *= 1.0f - 0.90f * k; // turn 1162: the light comes from the whole sky, a shadow is hardly one
    v.mAmbient *= 1.0f - 0.25f * k;
    v.mCloud += fmaxf(0.80f - v.mCloud, 0.0f) * k;
    for (s32 i = 0; i < 3; i++)
    {
        v.mTop[i] += (pale[0][i] * in.mAmbient - v.mTop[i]) * 0.85f * k;
        v.mHorizon[i] += (pale[1][i] * in.mAmbient - v.mHorizon[i]) * 0.85f * k;
    }
    return v;
}

// The state the visuals read: the blended vector with a slow breathing of the cloud cover and the fog, so a
// settled stage still moves a little instead of standing still.
WeatherVec Current()
{
    WeatherVec v = sNow;
    v.mCloud = ClampF(v.mCloud + 0.04f * sinf(sClock * 0.11f), 0.0f, 1.0f);
    if (v.mRain > 0.01f)
    {
        // the rain eases and gathers again while a stage holds (a shower comes in waves)
        v.mRain = ClampF(v.mRain * (1.0f + 0.10f * sinf(sClock * 0.041f + 1.1f)), 0.0f, 1.0f);
    }
    return WithFog(v, ClampF(sFog * (1.0f + 0.16f * sinf(sClock * 0.053f)), 0.0f, kMaxDensity));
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
// The wisps (the rat port's gta2_fog.c): soft drifting patches of haze around the camera.
// reG2-3D (turn 643): a wisp is a shared effect particle (PortParticles, the smoke texture 0) in every view - the
// classic top-down frame drew them from its own atlas of the style's cloud sprites (kFrames, make_wisp's blur) up
// to this turn; the atlas, its white veil cell and the cloud frames are gone with it.
// -------------------------------------------------------------------------------------------------------------------
const s32 kMaxWisps = 160; // reG2-3D (turn 643): the atlas' kFrames/kCell/kCols/kRows/kAtlasW/kVeilCell are gone
// The wisps and the veil at 0 (none), 1 LIGHT .. 3 THICK, interpolated in between. Their shape follows the rat
// port's table, its numbers scaled down for our top-down view, which shows a dozen cells across (the rat view is
// narrower, so the same count and veil washed our whole screen white).
const s32 kCount[4] = {0, 20, 36, 60};
const f32 kVeil[4] = {0.0f, 0.035f, 0.075f, 0.14f};
const f32 kAlpha[4] = {0.0f, 0.28f, 0.40f, 0.52f};
// reG2-3D (turn 643): the cloud-frame atlas (kFrames, kCell, the atlas' white veil cell) is gone - a wisp is a
// PortParticles quad of the shared smoke texture 0 and the veil is an untextured quad.

struct Wisp
{
    f32 mX, mY, mZ, mSize, mRot, mVRot, mVx, mVy;
    f32 mOx, mOy, mOvx, mOvy; // pushed by a blast: the offset and its speed, back to 0 (the rat port's fog)
    f32 mAge, mLife; // seconds
}; // reG2-3D (turn 643): no mPic any more - every wisp is the same shared smoke texture

Wisp sWisps[kMaxWisps];
s32 sNumWisps;
u32 sPushedId; // the last blast the wisps have been pushed by (the rat port's fog)
// reG2-3D (turn 643): the wisp atlas (sAspect, sAtlas, MakeAtlas, SpriteIndex) is gone with it.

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
    p.mOx = p.mOy = p.mOvx = p.mOvy = 0.0f; // reG2-3D (turn 643): no mPic - the shared smoke puff is the wisp's shape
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

// The mixer plays the weather's sounds as they are, so the SOUND EFFECTS setting comes in here, as sound_obj does it for
// its own. Turn 1162: no weather is heard in the pause and in its menu (half as loud up to then).
bool SoundsHeld()
{
    return gSound_obj.mIsPaused || PortPauseMenu::IsOpen();
}
s32 SfxVolume(f32 volume)
{
    return SoundsHeld() ? 0 : static_cast<s32>(volume * gSound_obj.mSfxVol / 127.0f);
}

f32 Ramp01(f32 from, f32 to, f32 v)
{
    const f32 t = ClampF((v - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The rain's sound (turn 1034): four recordings over one another, each with its own share by how hard it rains. Their
// lengths have no common measure (41, 37, 23 and 31 s) and each swells and sinks slowly in its own time, so the mixture
// does not come round again. All four are equally loud as files.
const char* const kRainLoops[kWeatherLoops] = {"rain_light.wav", "rain_street.wav", "rain_heavy.wav", "rain_gutter.wav"};

void RainLoops(f32 rain)
{
    // A fine drizzle is barely a hiss, a storm a full roar: the volume grows a little faster than the rain itself.
    const f32 vol = rain > 0.01f ? ClampF(powf(ClampF(rain, 0.0f, 1.0f), 0.9f) * 112.0f, 6.0f, 118.0f) : 0.0f;
    f32 share[kWeatherLoops] = {
        1.0f - 0.55f * Ramp01(0.35f, 0.90f, rain), // drops near by
        0.95f * Ramp01(0.12f, 0.55f, rain),        // the rain over the whole street
        1.10f * Ramp01(0.45f, 0.95f, rain),        // a downpour
        0.55f * Ramp01(0.22f, 0.70f, rain),        // the gutters
    };
    f32 power = 0.0f;
    for (s32 i = 0; i < kWeatherLoops; i++)
    {
        const f32 t = sClock * (0.050f + 0.013f * static_cast<f32>(i)) + 1.9f * static_cast<f32>(i);
        share[i] *= 1.0f + 0.22f * sinf(t) + 0.12f * sinf(t * 2.7f + 0.8f);
        power += share[i] * share[i];
    }
    for (s32 i = 0; i < kWeatherLoops; i++)
    {
        const f32 v = share[i] > 0.02f ? vol * share[i] / sqrtf(power) : 0.0f;
        port_WeatherLoop(i, kRainLoops[i], SfxVolume(v));
    }
}

// The weather's sounds: the rain's loops, and the storm's thunder claps as the 3D pass releases them after their
// distance delay. Both views call this (Add3D in 3D, DrawTopDown in 2D).
void UpdateWeatherAudio()
{
    RainLoops(EffectiveRain());
    f32 strength = 0.0f;
    s32 variant = 0;
    while (PortPass3D::TakeThunder(&strength, &variant))
    {
        char name[32];
        snprintf(name, sizeof(name), "thunder_%d.wav", (variant % 3) + 1);
        port_WeatherPlay(name, SfxVolume(ClampF(strength, 0.0f, 1.0f) * 118.0f));
        if (Debug())
        {
            fprintf(stderr, "[weather] thunder %s strength %.2f\n", name, static_cast<double>(strength));
        }
    }
}

// The 3D rain: additive streak billboards (effect slot 8) in a box around the view, falling at a slant with the
// wind. A drop that reaches the street goes back to the top of the box and one that leaves it at a side comes in at the
// other, so the camera never leaves the rain behind; the count follows the intensity.
// Turn 1034: single drops only near the eye; farther off sheets (kRainSheet), a dozen thin streaks to a quad, which
// make the rain dense without a draw for each drop.
#if defined(__ANDROID__)
const s32 kMaxDrops = 170;
const s32 kMaxSheets = 110;
const f32 kSplashRate = 280.0f;
#else
const s32 kMaxDrops = 420;
const s32 kMaxSheets = 330;
const f32 kSplashRate = 850.0f; // a second, in the heaviest rain
#endif
const f32 kDropHalf = 7.5f;
const f32 kSheetHalf = 17.0f;
struct Drop
{
    f32 mX, mY, mZ;
    f32 mSpeed;
    f32 mLen;
    f32 mWidth;
    f32 mEnd;   // the height it ends at: the street or a roof where it comes down
    f32 mAlpha;
};
Drop sDrops[kMaxDrops];
s32 sNumDrops;
Drop sSheets[kMaxSheets];
s32 sNumSheets;
f32 sSplashDue;
f32 sRainFocus[3], sRainMove[3]; // the followed character's last place and speed: rain leans against a drive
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

// The splashes: where drops strike, a short-lived ring spreads on the ground (effect slot 9) and, near the eye, a little
// water jumps up (kCrown), so the rain visibly lands instead of only falling.
const s32 kMaxSplashes = 260;
struct Splash
{
    f32 mX, mY, mZ;
    f32 mAge, mLife, mSize;
    bool mCrown;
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
    s.mLife = 0.18f + 0.14f * DropRnd();
    s.mSize = (0.07f + 0.08f * DropRnd()) * (0.75f + 0.35f * rain);
    s.mCrown = DropRnd() < 0.55f;
}

// The box the drops live in: the street rectangle their landing points cover around (mCx, mCy), the street's z,
// and how high above it they start. In the 3D view that is a box around a point ahead of the camera. In the top-down view the camera looks straight down (mFromAbove): the drops only
// need the street its lens sees, and they start just under the eye — a drop above the eye is behind the camera.
struct RainVolume
{
    f32 mCx, mCy, mGround;
    f32 mHalfX, mHalfY, mTop;
    bool mFromAbove;
    f32 mEyeX, mEyeY, mEyeZ;
};

// Where a drop at this place ends: the highest ground of the square the wind carries it to.
void FindEnd(Drop& d, const RainVolume& v, f32 windX, f32 windY)
{
    const f32 fall = fmaxf(d.mZ - v.mGround, 0.0f) / d.mSpeed;
    d.mEnd = fmaxf(v.mGround - 3.0f,
                   gMap_0x370->FindGroundZForCoord(Fix16(d.mX + windX * fall), Fix16(d.mY + windY * fall)).ToFloat());
}

// The drops follow the rain's intensity: a drizzle is fine, slow and short, a storm a long fast streak.
void SpawnDrop(Drop& d, const RainVolume& v, bool anywhere, f32 rain, f32 windX, f32 windY, bool sheet)
{
    d.mX = v.mCx + (DropRnd() * 2.0f - 1.0f) * v.mHalfX;
    d.mY = v.mCy + (DropRnd() * 2.0f - 1.0f) * v.mHalfY;
    d.mZ = v.mGround + (anywhere ? DropRnd() : 0.80f + 0.20f * DropRnd()) * v.mTop;
    d.mSpeed = 13.0f + 9.0f * rain + 8.0f * DropRnd();
    if (sheet)
    {
        d.mLen = (1.9f + 0.9f * rain) * (0.80f + 0.40f * DropRnd());
        d.mWidth = 1.9f * (0.80f + 0.40f * DropRnd());
    }
    else
    {
        d.mLen = (0.36f + 0.50f * rain) * (0.70f + 0.60f * DropRnd());
        d.mWidth = (0.026f + 0.020f * rain) * (0.80f + 0.50f * DropRnd());
    }
    d.mAlpha = 0.55f + 0.45f * DropRnd();
    FindEnd(d, v, windX, windY);
}

// Lets one drop fall for dt; it starts again from the top once it has landed and wraps round at the box's sides.
void MoveDrop(Drop& d, const RainVolume& v, f32 dt, f32 rain, f32 windX, f32 windY, bool sheet)
{
    d.mZ -= d.mSpeed * dt;
    d.mX += windX * dt;
    d.mY += windY * dt;
    const f32 dx = d.mX - v.mCx, dy = d.mY - v.mCy;
    if (fabsf(dx) > v.mHalfX || fabsf(dy) > v.mHalfY)
    {
        if (fabsf(dx) > v.mHalfX * 2.5f || fabsf(dy) > v.mHalfY * 2.5f)
        {
            SpawnDrop(d, v, true, rain, windX, windY, sheet); // another place altogether
            return;
        }
        d.mX -= dx > v.mHalfX ? 2.0f * v.mHalfX : (dx < -v.mHalfX ? -2.0f * v.mHalfX : 0.0f);
        d.mY -= dy > v.mHalfY ? 2.0f * v.mHalfY : (dy < -v.mHalfY ? -2.0f * v.mHalfY : 0.0f);
        FindEnd(d, v, windX, windY);
    }
    if (d.mZ < d.mEnd || d.mZ > v.mGround + v.mTop * 1.3f)
    {
        SpawnDrop(d, v, false, rain, windX, windY, sheet);
    }
}

// The rain's own light plus what the lamps and headlights add where the drop is.
void DropColour(const f32* pBase, f32 x, f32 y, f32 z, f32* pOut)
{
    const PortPass3D::Vec3 lamp = PortPass3D::LightInAir(x, y, z);
    pOut[0] = pBase[0] + fminf(lamp.mX * 0.55f, 1.2f);
    pOut[1] = pBase[1] + fminf(lamp.mY * 0.55f, 1.2f);
    pOut[2] = pBase[2] + fminf(lamp.mZ * 0.55f, 1.2f);
}

// A streak or a sheet as the camera sees it: along the drop's way past the eye (its fall, the wind and the character's own
// speed), in perspective, so the rain falls in towards the picture's middle when the view looks down and comes at the
// windscreen of a moving car. alpha is what is left of it at this distance.
void DrawDrop(const Drop& d, const PortPass3D::Camera& cam, f32 windX, f32 windY, const f32* pBase, f32 alpha, bool sheet)
{
    const f32 rx = d.mX - cam.mEye.mX, ry = d.mY - cam.mEye.mY, rz = d.mZ - cam.mEye.mZ;
    const f32 depth = rx * cam.mFwd.mX + ry * cam.mFwd.mY + rz * cam.mFwd.mZ;
    if (depth < (sheet ? 2.5f : 0.5f))
    {
        return;
    }
    const f32 sideways = rx * cam.mRight.mX + ry * cam.mRight.mY + rz * cam.mRight.mZ;
    const f32 upward = rx * cam.mUp.mX + ry * cam.mUp.mY + rz * cam.mUp.mZ;
    const f32 halfV = depth * cam.mTanHalfFov;
    if (fabsf(upward) > halfV + d.mLen || fabsf(sideways) > halfV * cam.mAspect + d.mLen)
    {
        return; // out of the picture
    }
    const f32 vx = sRainMove[0] - windX, vy = sRainMove[1] - windY, vz = d.mSpeed; // up the streak, to its tail
    const f32 k = d.mLen * 0.5f / sqrtf(vx * vx + vy * vy + vz * vz);
    const f32 u = (vx * cam.mRight.mX + vy * cam.mRight.mY + vz * cam.mRight.mZ) * k;
    const f32 v = (vx * cam.mUp.mX + vy * cam.mUp.mY + vz * cam.mUp.mZ) * k;
    const f32 w = (vx * cam.mFwd.mX + vy * cam.mFwd.mY + vz * cam.mFwd.mZ) * k;
    const f32 tail = depth / fmaxf(depth + w, 0.35f), head = depth / fmaxf(depth - w, 0.35f);
    const f32 du = (sideways + u) * tail - (sideways - u) * head;
    const f32 dv = (upward + v) * tail - (upward - v) * head;
    const f32 length = sqrtf(du * du + dv * dv);
    if (length < 1e-3f)
    {
        return;
    }
    const f32 dist = sqrtf(rx * rx + ry * ry + rz * rz);
    if (sheet)
    {
        alpha *= Ramp01(2.5f, 6.0f, dist) * (1.0f - 0.60f * Ramp01(9.0f, 24.0f, dist));
    }
    // It thins out over the last of its way instead of vanishing at the ground.
    alpha *= d.mAlpha * ClampF((d.mZ - d.mEnd) / (d.mLen * 0.5f), 0.0f, 1.0f);
    if (alpha < 0.01f)
    {
        return;
    }
    PortParticles::Quad q;
    q.mX = d.mX;
    q.mY = d.mY;
    q.mZ = d.mZ;
    // A drop is well under a pixel of the picture a dozen cells off, and the streak vanished: the width grows with the
    // distance (at 1080p a cell is about 935 / distance pixels across).
    q.mWidth = sheet ? d.mWidth : fmaxf(d.mWidth, dist * 0.0034f);
    q.mHeight = fminf(length, d.mLen * 3.0f);
    q.mAngle = atan2f(-du, dv);
    DropColour(pBase, d.mX, d.mY, d.mZ, q.mColour);
    q.mColour[3] = alpha;
    q.mTexture = sheet ? static_cast<u8>(PortParticles::kRainSheet) : 8;
    q.mAdditive = true;
    q.mFlat = false;
    q.mNoDepth = false;
    PortParticles::Emit(q);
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
    const f32 nearness = ClampF((v.mEyeZ - d.mZ - 0.45f) / 2.2f, 0.0f, 1.0f);
    if (nearness <= 0.01f)
    {
        return;
    }
    const f32 width = fminf(d.mWidth * (ka + kb) * 0.5f, 0.40f);
    // reG2-3D (turn 637): models_sprite.vert.glsl's flat quad: local +y (the streak's length) runs along (-sin, -cos)
    // in the map.
    const f32 angle = atan2f(-dx, -dy);
    // reG2-3D (turn 637): the streak is a PortParticles quad (shared rain-streak texture 8) in every view.
    PortParticles::Quad q;
    q.mX = (gax + gbx) * 0.5f;
    q.mY = (gay + gby) * 0.5f;
    q.mZ = v.mGround + 0.02f;
    q.mWidth = width;
    q.mHeight = len;
    q.mAngle = angle;
    q.mColour[0] = col[0];
    q.mColour[1] = col[1];
    q.mColour[2] = col[2];
    q.mColour[3] = col[3] * nearness;
    q.mTexture = 8;
    q.mAdditive = true;
    q.mFlat = true;
    q.mNoDepth = true;
    PortParticles::Emit(q);
}

void AdvanceRain(const f32* pEye, const f32* pFwd, const f32* pFocus, f32 tanHalfFov, f32 aspect)
{
    const f32 rain = EffectiveRain();
    const f64 now = PortFrameLoop::WorldSeconds();
    const f32 dt = sDropTime >= 0.0 ? ClampF(static_cast<f32>(now - sDropTime), 0.0f, 0.1f) : 0.0f;
    sDropTime = now;
    // The character's speed; a jump of several cells in a frame is a teleport or a cut, not a drive.
    if (dt > 0.0001f)
    {
        f32 step[3];
        f32 farthest = 0.0f;
        for (s32 i = 0; i < 3; i++)
        {
            step[i] = pFocus[i] - sRainFocus[i];
            farthest = fmaxf(farthest, fabsf(step[i]));
            sRainFocus[i] = pFocus[i];
        }
        const f32 blend = 1.0f - expf(-dt * 8.0f);
        for (s32 i = 0; i < 3; i++)
        {
            const f32 speed = farthest < 2.0f ? ClampF(step[i] / dt, -20.0f, 20.0f) : 0.0f;
            sRainMove[i] += (speed - sRainMove[i]) * blend;
        }
    }
    const PortDayNight::LevelLighting light = PortDayNight::Lighting();
    const f32 amb = ClampF((light.mAmbientR + light.mAmbientG + light.mAmbientB) / 3.0f, 0.0f, 1.0f);
    const f32 flash = PortPass3D::WeatherFlash();
    // Rain has no light of its own: grey as the sky by day, dim at night but for the lamps (DropColour).
    const f32 bright = (0.26f + 0.78f * amb) * (1.0f + 1.8f * flash);
    const f32 base[3] = {0.72f * bright, 0.77f * bright, 0.86f * bright};
    const f32 ground = pFocus[2] - 0.46f; // the feet: frame3d.cpp's kFocusHeight
    const bool fromAbove = pFwd[2] < -0.95f; // the camera looks straight down: the top-down view (and the audit camera)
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
        const f32 size = s.mSize * (0.40f + 1.10f * u);
        const f32 fade = (1.0f - u) * (1.0f - u);
        // reG2-3D (turn 637): the splash ring is a PortParticles quad (shared splash-ring texture 9) in every view.
        PortParticles::Quad q;
        q.mX = s.mX;
        q.mY = s.mY;
        q.mZ = s.mZ;
        q.mWidth = size;
        q.mHeight = size;
        q.mAngle = s.mSize * 60.0f; // the ring's uneven side somewhere else each time
        DropColour(base, s.mX, s.mY, s.mZ, q.mColour);
        q.mColour[3] = fade * (0.26f + 0.24f * rain);
        q.mTexture = 9;
        q.mAdditive = true;
        q.mFlat = true;
        q.mNoDepth = false;
        PortParticles::Emit(q);
        const f32 ex = s.mX - pEye[0], ey = s.mY - pEye[1], ez = s.mZ - pEye[2];
        if (s.mCrown && !fromAbove && ex * ex + ey * ey + ez * ez < 9.0f * 9.0f)
        {
            // The water that jumps: up quickly, then thinner.
            const f32 h = s.mSize * (0.22f + 0.36f * sinf(u * 3.14159f));
            q.mWidth = s.mSize * (0.42f + 0.50f * u);
            q.mHeight = h;
            q.mZ = s.mZ + h * 0.44f;
            q.mAngle = 0.0f;
            q.mColour[3] = fade * (0.34f + 0.22f * rain);
            q.mTexture = PortParticles::kCrown;
            q.mFlat = false;
            PortParticles::Emit(q);
        }
        i++;
    }
    if (rain <= 0.001f)
    {
        sNumDrops = sNumSheets = 0; // no fresh drops
        sSplashDue = 0.0f;
        return;
    }
    const f32 ri = ClampF(rain, 0.0f, 1.0f);
    f32 windX, windY;
    Wind(&windX, &windY, ri);
    RainVolume vol;
    vol.mGround = ground;
    vol.mFromAbove = fromAbove;
    vol.mEyeX = pEye[0];
    vol.mEyeY = pEye[1];
    vol.mEyeZ = pEye[2];
    if (fromAbove)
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
        sNumSheets = 0;
    }
    else
    {
        vol.mCx = pEye[0] + pFwd[0] * 5.0f;
        vol.mCy = pEye[1] + pFwd[1] * 5.0f;
        vol.mHalfX = kDropHalf;
        vol.mHalfY = kDropHalf;
        vol.mTop = fmaxf(pEye[2] - ground + 4.0f, 7.0f);
    }
    // Finer drops than the falloff of the count: a drizzle still has many small streaks, a storm the full set.
    const s32 want = static_cast<s32>(static_cast<f32>(kMaxDrops) * powf(ri, 0.62f));
    sNumDrops = sNumDrops > want ? want : sNumDrops;
    while (sNumDrops < want)
    {
        SpawnDrop(sDrops[sNumDrops++], vol, true, ri, windX, windY, false);
    }
    const PortPass3D::Camera cam = PortPass3D::GetCamera();
    // A drizzle's streaks are faint, a storm's bright.
    const f32 alpha = 0.50f * (0.66f + 0.34f * ri);
    for (s32 i = 0; i < sNumDrops; i++)
    {
        Drop& d = sDrops[i];
        MoveDrop(d, vol, dt, ri, windX, windY, false);
        if (fromAbove)
        {
            f32 col[4];
            DropColour(base, d.mX, d.mY, d.mZ, col);
            col[3] = alpha * d.mAlpha;
            DrawDropFromAbove(d, vol, windX, windY, col);
        }
        else
        {
            DrawDrop(d, cam, windX, windY, base, alpha, false);
        }
    }
    RainVolume splash = vol;
    if (!fromAbove)
    {
        RainVolume wide = vol;
        wide.mCx = pEye[0] + pFwd[0] * 13.0f;
        wide.mCy = pEye[1] + pFwd[1] * 13.0f;
        wide.mHalfX = wide.mHalfY = kSheetHalf;
        wide.mTop = fmaxf(pEye[2] - ground + 9.0f, 13.0f);
        const s32 sheets = static_cast<s32>(static_cast<f32>(kMaxSheets) * powf(ri, 0.85f));
        sNumSheets = sNumSheets > sheets ? sheets : sNumSheets;
        while (sNumSheets < sheets)
        {
            SpawnDrop(sSheets[sNumSheets++], wide, true, ri, windX, windY, true);
        }
        for (s32 i = 0; i < sNumSheets; i++)
        {
            MoveDrop(sSheets[i], wide, dt, ri, windX, windY, true);
            DrawDrop(sSheets[i], cam, windX, windY, base, 0.42f * (0.66f + 0.34f * ri), true);
        }
        splash.mCx = pEye[0] + pFwd[0] * 7.0f;
        splash.mCy = pEye[1] + pFwd[1] * 7.0f;
    }
    // The splashes: thicker towards the middle of the view, where they are large enough to be seen.
    sSplashDue += kSplashRate * powf(ri, 1.2f) * dt;
    for (; sSplashDue >= 1.0f; sSplashDue -= 1.0f)
    {
        f32 x, y;
        if (fromAbove)
        {
            x = vol.mCx + (DropRnd() * 2.0f - 1.0f) * vol.mHalfX;
            y = vol.mCy + (DropRnd() * 2.0f - 1.0f) * vol.mHalfY;
        }
        else
        {
            const f32 a = DropRnd() * 6.2831853f, r = 9.0f * powf(DropRnd(), 0.62f);
            x = splash.mCx + cosf(a) * r;
            y = splash.mCy + sinf(a) * r;
        }
        // The ring lies on what the drop hit, a roof or a lower street too: at the player's height it hung in the air.
        const f32 hit = gMap_0x370->FindGroundZForCoord(Fix16(x), Fix16(y)).ToFloat();
        if (hit < pEye[2])
        {
            SpawnSplash(x, y, hit + 0.02f, ri);
        }
    }
}

// reG2-3D (turn 637): the classic top-down view's rain - the same simulation the 3D views run (AdvanceRain), driven from this
// view's own camera — the game's straight-down projection, the eye mCurPos.mZ + 8 over the street it frames — so the
// drops and their splash rings are the same world-space particles, emitted as PortParticles quads and drawn with the
// shared rain-streak and splash-ring textures by Flush2D. Up to turn 637 this view had its own screen-space,
// hash-placed rain (a streak and a ring per screen slot on a separate atlas).
void AdvanceRainFromTopDown(const Camera* pCam)
{
    // reG2-3D (turn 637): the eye and the focus in this view's own projection (PortView: d = mZ - z + 8).
    if (!pCam)
    {
        return;
    }
    const f32 camX = pCam->mCurPos.mX.ToFloat(), camY = pCam->mCurPos.mY.ToFloat(); // reG2-3D (turn 637)
    const f32 ground = pCam->mCurPos.mZ.ToFloat(); // the projection's own level: the camera sits "8" above it
    const f32 eye[3] = {camX, camY, ground + 8.0f};
    const f32 fwd[3] = {0.0f, 0.0f, -1.0f};
    const f32 focus[3] = {camX, camY, ground + 0.46f}; // AdvanceRain's ground is focus z - 0.46 (kFocusHeight)
    const f32 scale = pCam->mScreenScale.x.ToFloat();
    const f32 cy = static_cast<f32>(pCam->mScreenPxCenterY);
    // Half the view's height in cells at the ground is cy * 8 / scale (PortView: d = mZ - z + 8); AdvanceRain widens
    // its own half by 1.10, so the tangent it takes is that height over the eye height, divided by 1.10.
    const f32 tanHalf = scale > 0.0f ? (cy * 8.0f / scale) / 8.0f / 1.10f : 0.6f;
    const f32 aspect = pCam->mScreenPxHeight > 0
                           ? static_cast<f32>(pCam->mScreenPxWidth) / static_cast<f32>(pCam->mScreenPxHeight)
                           : 1.333f;
    AdvanceRain(eye, fwd, focus, tanHalf, aspect);
}
#endif
} // namespace

void Start()
{
    sStarted = false;
    sStreets = -1.0f;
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
    sNumSheets = 0;
    sNumSplashes = 0;
    sDropTime = -1.0;
#endif
    static const char sSeedAnchor = 0;
    sRng = (static_cast<u32>(reinterpret_cast<uintptr_t>(&sSeedAnchor)) * 2654435761u) ^
               (static_cast<u32>(PortFrameLoop::StepCount()) * 40503u) |
           1u;
}

namespace
{
struct Kept
{
    u32 mDynamic; // DYNAMIC WEATHER was on
    s32 mStage, mToStage;
    u32 mBlending;
    f32 mBlendT, mBlendDur, mHold, mClock, mWetClock, mFog, mFogLuck, mStreets;
    u32 mFogNoon;
    WeatherVec mNow, mFrom, mTo;
};
static_assert(sizeof(Kept) <= kKeptBytes, "the save's part for the weather holds it");

bool Within(f32 v, f32 lo, f32 hi)
{
    return v >= lo && v <= hi; // false for a number that is none
}

bool Sound(const WeatherVec& v)
{
    bool sound = Within(v.mSun, 0.0f, 2.0f) && Within(v.mAmbient, 0.0f, 2.0f) && Within(v.mFog3D, 0.0f, 1.0f) &&
        Within(v.mCloud, 0.0f, 1.0f) && Within(v.mRain, 0.0f, 1.0f) && Within(v.mStorm, 0.0f, 1.0f) &&
        Within(v.mMist, 0.0f, kMaxDensity) && Within(v.mDawn, 0.0f, kMaxDensity) && Within(v.mFog, 0.0f, kMaxDensity);
    for (s32 i = 0; i < 3; i++)
    {
        sound = sound && Within(v.mTop[i], 0.0f, 2.0f) && Within(v.mHorizon[i], 0.0f, 2.0f);
    }
    return sound;
}
} // namespace

void Keep(u8* pOut)
{
    memset(pOut, 0, kKeptBytes);
    Kept kept = {};
    kept.mDynamic = sStarted && sSimOn ? 1 : 0;
    kept.mStage = sStage;
    kept.mToStage = sToStage;
    kept.mBlending = sBlending ? 1 : 0;
    kept.mBlendT = sBlendT;
    kept.mBlendDur = sBlendDur;
    kept.mHold = sHold;
    kept.mClock = sClock;
    kept.mWetClock = sWetClock;
    kept.mFog = sFog;
    kept.mFogLuck = sFogLuck;
    kept.mFogNoon = sFogNoon ? 1 : 0;
#if defined(GTA2_PORT_SDL)
    kept.mStreets = PortPass3D::WeatherWet();
#endif
    kept.mNow = sNow;
    kept.mFrom = sFrom;
    kept.mTo = sTo;
    memcpy(pOut, &kept, sizeof(kept));
}

void Restore(const u8* pIn)
{
    Kept kept;
    memcpy(&kept, pIn, sizeof(kept));
    const f32 kDay = 86400.0f;
    if (kept.mDynamic != 1 || !PortSettings::Weather() || kept.mStage < 0 || kept.mStage >= kStageCount || kept.mToStage < 0 ||
        kept.mToStage >= kStageCount || kept.mBlending > 1 || kept.mFogNoon > 1 || !Within(kept.mBlendT, 0.0f, kDay) ||
        !Within(kept.mBlendDur, kept.mBlending ? 0.1f : 0.0f, kDay) || !Within(kept.mHold, -kDay, kDay) ||
        !Within(kept.mClock, 0.0f, 1.0e7f) || !Within(kept.mWetClock, 0.0f, 1.0e7f) || !Within(kept.mFog, 0.0f, kMaxDensity) ||
        !Within(kept.mFogLuck, 0.0f, 1.0f) || !Within(kept.mStreets, 0.0f, 1.0f) || !Sound(kept.mNow) || !Sound(kept.mFrom) ||
        !Sound(kept.mTo))
    {
        return;
    }
    sStarted = true;
    sSimOn = true;
    sStage = kept.mStage;
    sToStage = kept.mToStage;
    sBlending = kept.mBlending != 0;
    sBlendT = kept.mBlendT;
    sBlendDur = kept.mBlendDur;
    sHold = kept.mHold;
    sClock = kept.mClock;
    sWetClock = kept.mWetClock;
    sFog = kept.mFog;
    sFogLuck = kept.mFogLuck;
    sFogNoon = kept.mFogNoon != 0;
    sStreets = kept.mStreets;
    sNow = kept.mNow;
    sFrom = kept.mFrom;
    sTo = kept.mTo;
    sLastRun = PortFrameLoop::WorldSeconds();
    if (Debug())
    {
        fprintf(stderr, "[weather] from the save: %s%s%s, rain %.2f, cloud %.2f, fog %.2f, streets %.2f\n", kStageNames[sStage],
                sBlending ? " -> " : "", sBlending ? kStageNames[sToStage] : "", static_cast<double>(sNow.mRain),
                static_cast<double>(sNow.mCloud), static_cast<double>(sFog), static_cast<double>(sStreets));
    }
}

void HoldSounds()
{
#if defined(GTA2_PORT_SDL)
    const bool held = SoundsHeld();
    static bool sHeld;
    if (held != sHeld && Debug())
    {
        fprintf(stderr, "[weather] sounds %s\n", held ? "off: the pause" : "on");
    }
    sHeld = held;
    for (s32 i = 0; held && i < kWeatherLoops; i++)
    {
        port_WeatherLoop(i, kRainLoops[i], 0);
    }
#endif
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
    sNumSheets = 0;
    sNumSplashes = 0;
    sDropTime = -1.0;
    for (s32 i = 0; i < kWeatherLoops; i++)
    {
        port_WeatherLoop(i, kRainLoops[i], 0);
    }
#endif
}

f32 Density()
{
    const bool on = PortSettings::Weather();
    const s32 fixed = PortSettings::WeatherKind();
    const f32 fog = static_cast<f32>(PortSettings::WeatherFog()) / 100.0f;
    const f64 now = PortFrameLoop::WorldSeconds();
#if defined(GTA2_PORT_SDL)
    if (sStreets >= 0.0f)
    {
        PortPass3D::SetWeatherWet(sStreets);
        sStreets = -1.0f;
    }
#endif
    if (!sStarted)
    {
        sLastRun = now;
        TickWeather(0.0f, on, fixed);
        TickFog(0.0f, on, fog, true);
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
        TickWeather(static_cast<f32>(dt), on, fixed);
        TickFog(static_cast<f32>(dt), on, fog, false);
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
    s32 count = 0; // reG2-3D (turn 643): no MakeAtlas gate any more - the fog needs no art of its own
    f32 veil = 0.0f, alpha = 0.0f;
    if (dens > 0.001f)
    {
        DensityLevels(dens, &count, &veil, &alpha);
    }
    const Camera* pCam = gViewCamera;
    const f32 camZ = pCam->mCurPos.mZ.ToFloat();
    const f32 ground = camZ; // the projection's own level: the camera sits "8" above the ground it frames
    const f32 scale = pCam->mScreenScale.x.ToFloat();
    const f32 camX = pCam->mCurPos.mX.ToFloat(), camY = pCam->mCurPos.mY.ToFloat(); // reG2-3D (turn 637)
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
    const u32 fogB = static_cast<u32>(fog[2] * 255.0f) & 0xFF; // reG2-3D (turn 643): no cellU/cellV - no atlas
    port_AddMinimap(false);

    // The veil first: one quad over the whole frame (reG2-3D turn 643: untextured - the white patch of the fog atlas
    // is gone, port_DrawMinimap slot -1 draws the colour as it is).
    if (veil > 0.002f)
    {
        const f32 sw = static_cast<f32>(pCam->mScreenPxWidth), sh = static_cast<f32>(pCam->mScreenPxHeight); // reG2-3D (turn 643)
        const f32 qx[4] = {0.0f, sw, sw, 0.0f}, qy[4] = {0.0f, 0.0f, sh, sh};
        static const s32 kOrder[6] = {0, 1, 2, 0, 2, 3};
        f32 xyuv[24];
        u32 colours[6];
        const u32 col = Rgba(fogR, fogG, fogB, static_cast<u32>(ClampF(veil, 0.0f, 1.0f) * 255.0f));
        for (s32 i = 0; i < 6; i++)
        {
            xyuv[i * 4] = qx[kOrder[i]];
            xyuv[i * 4 + 1] = qy[kOrder[i]];
            xyuv[i * 4 + 2] = 0.0f; // reG2-3D (turn 643): untextured veil
            xyuv[i * 4 + 3] = 0.0f;
            colours[i] = col;
        }
        port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, 6); // reG2-3D (turn 643): slot -1 = untextured
    }

    // reG2-3D (turn 643): the wisps are PortParticles quads of the shared smoke texture 0 here too - the same ones
    // Add3D emits in the 3D views - the lower ones first, the higher ones (nearer the lens) over them; Flush2D draws
    // them over the map after this call.
    for (s32 pass = 0; pass < 2; pass++) // reG2-3D (turn 643): the wisps' two height passes
    {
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
            const f32 a = ClampF(alpha * WispFade(p) * (1.0f - heat) * 0.40f, 0.0f, 1.0f); // reG2-3D (turn 643)
            if (a < 0.004f)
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
            // Smaller than the 3D view's (Add3D): this view's camera is 8 cells above the street and shows only a
            // dozen cells, so a wisp has to be a patch of haze in it, not half the screen.
            const f32 size = p.mSize * 0.80f; // reG2-3D (turn 643): the shared smoke quad, projected per layer
            PortParticles::Quad q;
            q.mX = wispX;
            q.mY = wispY;
            q.mZ = p.mZ;
            q.mWidth = size;
            q.mHeight = size;
            q.mAngle = p.mRot;
            q.mColour[0] = fr;
            q.mColour[1] = fg;
            q.mColour[2] = fb;
            q.mColour[3] = a;
            q.mTexture = 0;
            q.mAdditive = false;
            q.mFlat = false;
            q.mNoDepth = false;
            PortParticles::Emit(q);
        }
    }
#if defined(GTA2_PORT_SDL)
    // reG2-3D (turn 637): the classic top-down view's rain is the same simulation the 3D views run (AdvanceRainFromTopDown):
    // its drops and splash rings are PortParticles quads, drawn by Flush2D after the map.
    AdvanceRainFromTopDown(pCam);
    // The storm's lightning in the top-down view: the game's own tile shader does not take the weather's sun, so
    // the flash is a cool veil over the frame (the 3D view gets the same flash from EffectiveSun and the sky).
    const f32 flash = PortPass3D::WeatherFlash();
    if (flash > 0.001f)
    {
        const f32 sw = static_cast<f32>(pCam->mScreenPxWidth), sh = static_cast<f32>(pCam->mScreenPxHeight); // reG2-3D (turn 643)
        const f32 qx[4] = {0.0f, sw, sw, 0.0f}, qy[4] = {0.0f, 0.0f, sh, sh};
        static const s32 kOrder[6] = {0, 1, 2, 0, 2, 3};
        f32 xyuv[24];
        u32 colours[6];
        const u32 col = Rgba(215, 228, 255, static_cast<u32>(ClampF(flash * 0.42f, 0.0f, 1.0f) * 255.0f));
        for (s32 i = 0; i < 6; i++)
        {
            xyuv[i * 4] = qx[kOrder[i]];
            xyuv[i * 4 + 1] = qy[kOrder[i]];
            xyuv[i * 4 + 2] = 0.0f; // reG2-3D (turn 643): untextured (the fog atlas is gone)
            xyuv[i * 4 + 3] = 0.0f;
            colours[i] = col;
        }
        port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, 6); // reG2-3D (turn 643): slot -1 = untextured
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
    // Turn 1159: from above every wisp lies between the eye and the street, so a thick fog stays thin enough to play in.
    const bool above = !PortFrame3D::TppActive();
    DensityLevels(above ? dens / (1.0f + 0.45f * dens) : dens, &count, &veil, &alpha);
    alpha *= above ? 1.0f / (1.0f + 0.8f * dens) : 1.0f;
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
        // reG2-3D (turn 643): the same quad the classic top-down frame emits (DrawTopDown) - one description of a
        // wisp for both views.
        const f32 col[4] = {fr, fg, fb, a};
        PortParticles::Quad q;
        q.mX = wispX;
        q.mY = wispY;
        q.mZ = p.mZ;
        q.mWidth = size;
        q.mHeight = size;
        q.mAngle = p.mRot;
        q.mColour[0] = col[0];
        q.mColour[1] = col[1];
        q.mColour[2] = col[2];
        q.mColour[3] = col[3];
        q.mTexture = 0;
        q.mAdditive = false;
        q.mFlat = false;
        q.mNoDepth = false;
        PortParticles::Emit(q);
    }
#else
    (void)pEye;
    (void)pFwd;
    (void)pFocus;
#endif
}
} // namespace PortWeather
