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
namespace PortPass3D
{
// Source/3D/pass3d.cpp: the 3D pass's weather preset (clear, overcast, fog, rain) — blended in over a few seconds —
// and the multiplier of its fog density (FOG STRENGTH inside the preset).
void SetWeather(const char* pName);
void SetFogScale(float scale);
}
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
// The state machine (the rat port's gta2_weather.c, its numbers): density units per second, spell lengths in seconds.
// -------------------------------------------------------------------------------------------------------------------
const f32 kMaxDensity = 3.0f;

f32 sDensity = -1.0f; // < 0: not started
f32 sTarget; // where the density is heading
f32 sRate; // density units a second
f32 sNext; // seconds to the next target
f32 sLeft; // RANDOM without the day-night cycle: seconds left in this spell
s32 sFog; // RANDOM: in a fog spell
f64 sLastRun; // WorldSeconds at the last advance
s32 sMode = -1; // 0 WEATHER off, 1 ALWAYS, 2 RANDOM, 3 NIGHT
s32 sNightFog = -1; // NIGHT: was the fog wanted at the last call
f64 sHour, sHours, sRollAt, sEndAt; // RANDOM with the day-night cycle
f32 sReal; // seconds the fog has run (RANDOM with the cycle)
u32 sRng = 0x2545F491u;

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

// Heads for `to` in about `secs`.
void Go(f32 to, f32 secs)
{
    sTarget = to;
    sRate = fabsf(to - (sDensity < 0.0f ? 0.0f : sDensity)) / (secs > 1.0f ? secs : 1.0f);
    if (sRate < 0.002f)
    {
        sRate = 0.002f;
    }
}

// A new density inside a fog: mostly slow drifts, now and then a fast one (a thick bank rolling in, a sudden
// thinning).
void Wander(f32 lo, f32 hi)
{
    const f32 r = Rnd();
    if (r < 0.15f)
    {
        Go(hi, 15.0f + 10.0f * Rnd());
    }
    else if (r < 0.25f)
    {
        Go(lo, 15.0f + 10.0f * Rnd());
    }
    else
    {
        Go(lo + (hi - lo) * Rnd(), 60.0f + 90.0f * Rnd());
    }
    sNext = 45.0f + 105.0f * Rnd();
}

void SpellClear()
{
    sFog = 0;
    sLeft = 60.0f * (4.0f + 6.0f * Rnd());
    if (Debug())
    {
        fprintf(stderr, "[weather] clear for %.1f min\n", static_cast<double>(sLeft / 60.0f));
    }
}

void SpellFog(f32 hi, bool atOnce)
{
    sFog = 1;
    sLeft = 60.0f * (5.0f + 7.0f * Rnd());
    const f32 to = 0.6f + (hi - 0.6f) * Rnd();
    if (atOnce)
    {
        sDensity = to;
    }
    if (Rnd() < 0.3f)
    {
        Go(to, 20.0f + 10.0f * Rnd()); // a bank rolls in
    }
    else
    {
        Go(to, 120.0f + 60.0f * Rnd()); // it forms slowly
    }
    sNext = 60.0f + 90.0f * Rnd();
    if (Debug())
    {
        fprintf(stderr, "[weather] fog forms (%s)\n", sRate > 0.02f ? "a bank" : "slowly");
    }
}

// RANDOM with the day-night cycle: the clock decides. At NIGHT and SUNRISE every 1.5..3 game hours a 15 % chance that
// fog forms; it lasts 2..6 game hours, at least 3 real minutes, and may form again the same night; at DAY it burns off,
// at SUNSET it lifts.
void RandomClock(f32 dt, f32 hi)
{
    const f64 h = PortDayNight::Hour();
    f64 dh = h - sHour;
    if (dh < 0.0)
    {
        dh += 24.0;
    }
    if (dh > 6.0) // a jump (a loaded game): no catching up
    {
        dh = 0.0;
    }
    sHour = h;
    sHours += dh;
    const s32 p = Phase();
    if (!sFog)
    {
        if ((p == 2 || p == 3) && sHours >= sRollAt)
        {
            sRollAt = sHours + 1.5 + 1.5 * Rnd();
            if (Rnd() < 0.15f)
            {
                SpellFog(hi, false);
                sEndAt = sHours + 2.0 + 4.0 * Rnd();
                sReal = 0.0f;
            }
        }
        return;
    }
    sReal += dt;
    if (sTarget > 0.0f && ((sHours >= sEndAt && sReal > 180.0f) || p == 1 || (p == 0 && sReal > 60.0f)))
    {
        Go(0.0f, 90.0f + 60.0f * Rnd()); // it lifts; at DAY the sun burns it off
        sNext = 1e9f;
        if (Debug())
        {
            fprintf(stderr, "[weather] the fog lifts\n");
        }
    }
    if (sTarget <= 0.0f && sDensity <= 0.0f)
    {
        sFog = 0;
        sRollAt = sHours + 1.0 + 1.0 * Rnd();
        return;
    }
    if (sTarget > 0.0f && (sNext -= dt) <= 0.0f)
    {
        Wander(0.4f, hi);
    }
}

// RANDOM without the cycle: real minutes - clear 4..10, fog (40 % of the changes) 5..12.
void RandomTick(f32 dt, f32 hi)
{
    if (Phase() >= 0)
    {
        RandomClock(dt, hi);
        return;
    }
    if (!sFog)
    {
        sLeft -= dt;
        if (sLeft <= 0.0f)
        {
            if (Rnd() < 0.4f)
            {
                SpellFog(hi, false);
            }
            else
            {
                SpellClear();
            }
        }
        return;
    }
    sLeft -= dt;
    if (sTarget > 0.0f && sLeft <= 0.0f)
    {
        Go(0.0f, 90.0f + 90.0f * Rnd());
        sNext = 1e9f;
    }
    if (sTarget <= 0.0f && sDensity <= 0.0f)
    {
        SpellClear();
        return;
    }
    if (sTarget > 0.0f && (sNext -= dt) <= 0.0f)
    {
        Wander(0.4f, hi);
    }
}

// NIGHT: fog at night and sunrise, clear by day (with the cycle off it behaves as RANDOM does without it).
void NightTick(f32 dt, f32 hi)
{
    const s32 p = Phase();
    if (p < 0)
    {
        RandomTick(dt, hi);
        return;
    }
    const bool want = p == 2 || p == 3;
    if (static_cast<s32>(want) != sNightFog)
    {
        const f32 to = ClampF(hi - 0.3f, 0.4f, kMaxDensity);
        if (want)
        {
            if (sNightFog < 0)
            {
                sDensity = to; // the game starts in it
            }
            Go(to, 120.0f);
            sNext = 60.0f + 90.0f * Rnd();
        }
        else
        {
            Go(0.0f, sNightFog < 0 ? 1.0f : 150.0f);
        }
        sNightFog = want ? 1 : 0;
    }
    if (want && (sNext -= dt) <= 0.0f)
    {
        Wander(ClampF(hi - 0.8f, 0.4f, kMaxDensity), ClampF(hi + 0.5f, 0.4f, kMaxDensity));
    }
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
} // namespace

void Start()
{
    sDensity = -1.0f;
    sTarget = 0.0f;
    sRate = 0.0f;
    sNext = 0.0f;
    sLeft = 0.0f;
    sFog = 0;
    sMode = -1;
    sNightFog = -1;
    sNumWisps = 0;
    sPushedId = 0;
    static const char sSeedAnchor = 0;
    sRng = (static_cast<u32>(reinterpret_cast<uintptr_t>(&sSeedAnchor)) * 2654435761u) ^
               (static_cast<u32>(PortFrameLoop::StepCount()) * 40503u) |
           1u;
}

void Reset()
{
    sNumWisps = 0;
    sPushedId = 0;
    sDensity = -1.0f;
}

f32 Density()
{
#if defined(GTA2_PORT_SDL)
    // REG2_3D_FOG=<0..3>: a fixed density for a measurement (as GTA2_FOG in the rat port)
    if (const char* pFixed = getenv("REG2_3D_FOG"))
    {
        if (*pFixed)
        {
            return ClampF(static_cast<f32>(atof(pFixed)), 0.0f, kMaxDensity);
        }
    }
#endif
    const bool on = PortSettings::Weather();
    const s32 mode = on ? PortSettings::WeatherMode() + 1 : 0; // 1 ALWAYS, 2 RANDOM, 3 NIGHT
    const f32 hi = static_cast<f32>(PortSettings::FogStrength() + 1); // 1 LIGHT .. 3 THICK
    const f64 now = PortFrameLoop::WorldSeconds();
    const bool fresh = sDensity < 0.0f || mode != sMode;
    if (fresh)
    {
        sMode = mode;
        sLastRun = now;
        sDensity = 0.0f;
        sTarget = 0.0f;
        sNightFog = -1;
        sFog = 0;
        if (mode == 1)
        {
            sDensity = ClampF(hi - 0.3f, 0.4f, kMaxDensity);
            Go(sDensity, 1.0f);
            sNext = 60.0f + 90.0f * Rnd();
        }
        else if (mode == 2)
        {
            const s32 p = Phase();
            sHour = p >= 0 ? PortDayNight::Hour() : 0.0;
            sHours = 0.0;
            sRollAt = 0.0;
            if ((p < 0 || p == 2 || p == 3) && Rnd() < 0.4f) // the game may start in fog
            {
                SpellFog(hi, true);
                sEndAt = 2.0 + 4.0 * Rnd();
                sReal = 0.0f;
                sRollAt = 1.5;
            }
            else if (p < 0)
            {
                SpellClear();
            }
        }
    }
    if (Debug())
    {
        static s32 sLoggedMode = -1;
        if (sLoggedMode != mode)
        {
            sLoggedMode = mode;
            fprintf(stderr, "[weather] mode %d (0 off, 1 always, 2 random, 3 night), strength %.0f\n", mode, hi);
        }
    }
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
    const f32 dtf = static_cast<f32>(dt);
    switch (mode)
    {
        case 1: // ALWAYS: around FOG STRENGTH
            if ((sNext -= dtf) <= 0.0f)
            {
                Wander(ClampF(hi - 0.8f, 0.4f, kMaxDensity), ClampF(hi + 0.5f, 0.4f, kMaxDensity));
            }
            break;
        case 2: // RANDOM
            RandomTick(dtf, hi);
            break;
        case 3: // NIGHT
            NightTick(dtf, hi);
            break;
        default:
            sDensity = 0.0f;
            sTarget = 0.0f;
            return 0.0f;
    }
    if (sDensity < sTarget)
    {
        sDensity = sDensity + sRate * dtf > sTarget ? sTarget : sDensity + sRate * dtf;
    }
    else if (sDensity > sTarget)
    {
        sDensity = sDensity - sRate * dtf < sTarget ? sTarget : sDensity - sRate * dtf;
    }
    return sDensity;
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
    if (dens <= 0.001f)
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
    DensityLevels(dens, &count, &veil, &alpha);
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
}

void Add3D(const f32* pEye, const f32* pFwd, const f32* pFocus)
{
#if defined(GTA2_PORT_SDL)
    if (!pEye || !pFwd || !pFocus || !PortFrame3D::TppActive())
    {
        return;
    }
    const f32 dens = Density();
    // The 3D pass's own air follows the weather: the preset brings the sky, the sun and the haze's colour, and the
    // density scales that preset's fog (LIGHT 1 .. THICK 3 -> 0.5 .. 1.5 of it), unless REG2_3D_WEATHER fixes the
    // sky itself. The shared shader core makes the fog a volume (SceneFog in core.glsl): a ground layer, drifting
    // banks and the sun's glow in it.
    static bool sHadControl;
    if (getenv("REG2_3D_WEATHER") == NULL)
    {
        if (dens > 0.001f)
        {
            static s32 sLastPreset = -1;
            const s32 preset = dens >= 1.7f ? 2 : 1; // 1 overcast, 2 fog
            if (sLastPreset != preset || !sHadControl)
            {
                sLastPreset = preset;
                PortPass3D::SetWeather(preset == 2 ? "fog" : "overcast");
            }
            PortPass3D::SetFogScale(ClampF(dens / 2.0f, 0.35f, 1.9f));
            if (Debug())
            {
                static s32 sLoggedPreset = -1;
                if (sLoggedPreset != preset)
                {
                    sLoggedPreset = preset;
                    fprintf(stderr, "[weather] 3D air: preset %s, fog scale %.2f\n",
                            preset == 2 ? "fog" : "overcast", static_cast<double>(ClampF(dens / 2.0f, 0.35f, 1.9f)));
                }
            }
            sHadControl = true;
        }
        else if (sHadControl)
        {
            sHadControl = false;
            PortPass3D::SetWeather("clear");
            PortPass3D::SetFogScale(1.0f);
        }
    }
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
