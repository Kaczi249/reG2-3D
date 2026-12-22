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
// the stage graph only joins neighbours (clear -> partly cloudy -> overcast -> light rain -> rain -> storm and back;
// fog forms from a calm sky at night or dawn and lifts again), and every change blends the whole vector from the
// old stage to the new one over tens of seconds. The weather is therefore always one thing: the sun never shines
// through rain, rain arrives only after the sky has clouded over, and thunder only in a storm.
// -------------------------------------------------------------------------------------------------------------------
const f32 kMaxDensity = 3.0f; // the 2D fog wisps' density, 0 none .. 3 thick

enum Stage
{
    kClear,
    kPartlyCloudy,
    kOvercast,
    kLightRain,
    kRain,
    kStorm,
    kFog,
    kStageCount
};

const char* const kStageNames[kStageCount] = {"clear", "partly cloudy", "overcast", "light rain", "rain", "storm", "fog"};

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
// (0.9..2.6) and its 3D haze follows that thickness, so one fog is a thin mist and the next a thick bank.
const StageDef kStages[kStageCount] = {
    {{1.00f, 1.00f, 0.0024f, 0.0f, 0.18f, 0.00f, 0.00f, {0.42f, 0.52f, 0.67f}, {0.75f, 0.80f, 0.86f}}, 90.0f, 300.0f},
    {{0.85f, 0.94f, 0.0030f, 0.0f, 0.45f, 0.00f, 0.00f, {0.44f, 0.53f, 0.68f}, {0.74f, 0.79f, 0.85f}}, 60.0f, 240.0f},
    {{0.45f, 0.80f, 0.0060f, 0.0f, 0.88f, 0.00f, 0.00f, {0.52f, 0.54f, 0.56f}, {0.62f, 0.63f, 0.64f}}, 60.0f, 240.0f},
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

// The next stage from `from`: only logical neighbours, weighted by the time of day (fog at night, storms in the
// afternoon). There is no way straight from clear to rain: the sky clouds over first.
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
            c[n++] = {kPartlyCloudy, 0.30f};
            c[n++] = {kLightRain, 0.42f};
            c[n++] = {kFog, 0.28f * fog};
            break;
        case kLightRain:
            c[n++] = {kOvercast, 0.32f};
            c[n++] = {kRain, 0.50f};
            c[n++] = {kStorm, 0.18f * storm};
            break;
        case kRain:
            c[n++] = {kLightRain, 0.30f};
            c[n++] = {kOvercast, 0.28f};
            c[n++] = {kStorm, 0.42f * storm};
            break;
        case kStorm:
            c[n++] = {kRain, 0.60f};
            c[n++] = {kOvercast, 0.40f};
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

// The target vector of a stage: the Fog stage's density is drawn afresh for each visit.
WeatherVec StageVec(s32 stage)
{
    WeatherVec v = kStages[stage].mVec;
    if (stage == kFog)
    {
        const f32 peak = 0.9f + 1.7f * Rnd(); // LIGHT .. THICK
        v.mFog = peak;
        v.mFog3D = 0.0100f + 0.0042f * peak;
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
// rims vanish), a box blur twice, white with that alpha; and one opaque white cell for the veil. Rebuilt when the
// style's sprites change.
bool MakeAtlas()
{
    if (!gGtx_0x106C || !gObjectDefinitions)
    {
        return false;
    }
    const s32 base = gObjectDefinitions->mDef112BaseSpriteIdx;
    const sprite_index* pFirst = SpriteIndex(sprite_types_enum::code_obj2_8, static_cast<s16>(base + kFrames[0]));
    if (!pFirst || !pFirst->mpData)
    {
        return false;
    }
    if (pFirst->mpData == sAtlasSource)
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
            sAspect[f] = 1.0f;
            continue;
        }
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
    u32 version = 2166136261u;
    for (s32 i = 0; i < kAtlasW * kAtlasH; i += 7)
    {
        version = (version ^ sAtlas[i]) * 16777619u;
    }
    sAtlasVersion = version;
    sAtlasSource = pFirst->mpData;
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
    const s32 vol = rain > 0.01f ? static_cast<s32>(ClampF(rain * 105.0f, 12.0f, 115.0f)) : 0;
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
const f32 kWindX = 2.2f;
const f32 kWindY = 0.7f;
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

void SpawnDrop(Drop& d, f32 cx, f32 cy, f32 ground, bool anywhere)
{
    d.mX = cx + (DropRnd() * 2.0f - 1.0f) * kDropHalf;
    d.mY = cy + (DropRnd() * 2.0f - 1.0f) * kDropHalf;
    d.mZ = ground + (anywhere ? DropRnd() : 0.78f + 0.22f * DropRnd()) * kDropTop;
    d.mSpeed = 18.0f + 10.0f * DropRnd();
    d.mLen = 0.75f + 0.75f * DropRnd();
    d.mWidth = 0.055f + 0.035f * DropRnd();
}

void AdvanceRain(const f32* pEye, const f32* pFwd, const f32* pFocus)
{
    (void)pEye;
    const f32 rain = EffectiveRain();
    if (rain <= 0.001f)
    {
        sNumDrops = 0;
        sDropTime = -1.0;
        return;
    }
    const f32 ground = pFocus[2] - 0.46f; // the feet: frame3d.cpp's kFocusHeight
    const f32 cx = pFocus[0] + pFwd[0] * 5.0f, cy = pFocus[1] + pFwd[1] * 5.0f;
    const f64 now = PortFrameLoop::WorldSeconds();
    f32 dt = sDropTime >= 0.0 ? static_cast<f32>(now - sDropTime) : 0.0f;
    sDropTime = now;
    if (dt < 0.0f)
    {
        dt = 0.0f;
    }
    if (dt > 0.1f)
    {
        dt = 0.1f;
    }
    const s32 want = static_cast<s32>(static_cast<f32>(kMaxDrops) * ClampF(rain, 0.0f, 1.0f));
    if (sNumDrops > want)
    {
        sNumDrops = want;
    }
    while (sNumDrops < want)
    {
        SpawnDrop(sDrops[sNumDrops++], cx, cy, ground, true);
    }
    const PortDayNight::LevelLighting light = PortDayNight::Lighting();
    const f32 amb = ClampF((light.mAmbientR + light.mAmbientG + light.mAmbientB) / 3.0f, 0.0f, 1.0f);
    const f32 flash = PortPass3D::WeatherFlash();
    const f32 bright = (0.40f + 0.70f * amb) * (1.0f + 1.8f * flash);
    // Screen-space slant from the wind across the camera's right axis (worldUp x fwd = (-fy, fx, 0)).
    const f32 rlen = sqrtf(pFwd[0] * pFwd[0] + pFwd[1] * pFwd[1]);
    f32 windRight = 0.0f;
    if (rlen > 1e-4f)
    {
        windRight = (kWindX * (-pFwd[1]) + kWindY * pFwd[0]) / rlen;
    }
    const f32 slant = windRight / 24.0f;
    const f32 col[4] = {0.64f * bright, 0.74f * bright, 0.95f * bright, 0.55f};
    for (s32 i = 0; i < sNumDrops; i++)
    {
        Drop& d = sDrops[i];
        d.mZ -= d.mSpeed * dt;
        d.mX += kWindX * dt;
        d.mY += kWindY * dt;
        if (d.mZ < ground || fabsf(d.mX - cx) > kDropHalf + 2.0f || fabsf(d.mY - cy) > kDropHalf + 2.0f)
        {
            SpawnDrop(d, cx, cy, ground, false);
        }
        PortModels3DDraw::AddEffect(8, d.mX, d.mY, d.mZ, d.mWidth, d.mLen, slant, col, true);
    }
}

// The top-down rain: slanted streaks over the frame on the atlas's opaque white cell, falling with the same world
// clock as the 3D drops (so a paused game holds them still).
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
    const s32 count = static_cast<s32>(ClampF(rain, 0.0f, 1.0f) * 150.0f);
    if (count <= 0)
    {
        return;
    }
    const f32 sw = static_cast<f32>(pCam->mScreenPxWidth), sh = static_cast<f32>(pCam->mScreenPxHeight);
    const f32 cellU = 1.0f / static_cast<f32>(kCols), cellV = 1.0f / static_cast<f32>(kRows);
    const f32 u = ((kVeilCell % kCols) + 0.5f) * cellU, v = ((kVeilCell / kCols) + 0.5f) * cellV;
    const f32 t = static_cast<f32>(PortFrameLoop::WorldSeconds());
    const f32 unit = sh / 1080.0f;
    const f32 r = ClampF(fog[0] * 1.25f + 0.10f, 0.0f, 1.0f);
    const f32 g = ClampF(fog[1] * 1.25f + 0.10f, 0.0f, 1.0f);
    const f32 b = ClampF(fog[2] * 1.25f + 0.10f, 0.0f, 1.0f);
    const u32 col = Rgba(static_cast<u32>(r * 255.0f), static_cast<u32>(g * 255.0f), static_cast<u32>(b * 255.0f),
                         static_cast<u32>(ClampF(0.10f + 0.22f * rain, 0.0f, 1.0f) * 255.0f));
    static f32 sXyuv[kMaxRainQuads * 6 * 4];
    static u32 sColours[kMaxRainQuads * 6];
    static const s32 kOrder[6] = {0, 1, 2, 0, 2, 3};
    s32 n = 0;
    for (s32 i = 0; i < count && i < kMaxRainQuads; i++)
    {
        const f32 r1 = RainHash(static_cast<u32>(i) * 3u + 1u);
        const f32 r2 = RainHash(static_cast<u32>(i) * 3u + 2u);
        const f32 r3 = RainHash(static_cast<u32>(i) * 3u + 3u);
        const f32 speed = (700.0f + 700.0f * r3) * unit;
        const f32 len = (30.0f + 34.0f * r2) * unit * (0.6f + 0.4f * rain);
        const f32 wid = 1.5f * unit;
        const f32 x = r1 * (sw + len * 0.25f) - len * 0.25f;
        const f32 y = fmodf(r2 * sh + t * speed, sh + len) - len;
        const f32 dx = len * 0.22f;
        const f32 qx[4] = {x, x + wid, x + wid + dx, x + dx};
        const f32 qy[4] = {y, y, y + len, y + len};
        for (s32 k = 0; k < 6; k++)
        {
            const s32 c = kOrder[k];
            sXyuv[n * 4] = qx[c];
            sXyuv[n * 4 + 1] = qy[c];
            sXyuv[n * 4 + 2] = u;
            sXyuv[n * 4 + 3] = v;
            sColours[n] = col;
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
    sLastRun = 0.0;
    sNow = kStages[kClear].mVec;
    sFrom = sNow;
    sTo = sNow;
    sNumWisps = 0;
    sPushedId = 0;
#if defined(GTA2_PORT_SDL)
    sNumDrops = 0;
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
    sHold = 0.0f;
    sNow = kStages[kClear].mVec;
#if defined(GTA2_PORT_SDL)
    sNumDrops = 0;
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
    if (PortFrame3D::TppActive())
    {
        return; // the 3D view draws its own fog (Add3D); the 2D frame under it is not seen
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

void Add3D(const f32* pEye, const f32* pFwd, const f32* pFocus)
{
#if defined(GTA2_PORT_SDL)
    if (!pEye || !pFwd || !pFocus || !PortFrame3D::TppActive())
    {
        return;
    }
    const f32 dens = Density();
    // The simulation hands the pass its blended state (sun, haze, cloud cover, rain, storm, sky colours), unless
    // REG2_3D_WEATHER fixes the pass's preset. The shared shader core makes the fog a volume (SceneFog in
    // core.glsl): a ground layer, drifting banks and the sun's glow in it.
    PushPass3D();
    UpdateWeatherAudio();
    AdvanceRain(pEye, pFwd, pFocus);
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
