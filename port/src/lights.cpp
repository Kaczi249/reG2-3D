#include "lights.hpp"
#include "Car.hpp"
#include "CarInfoTable.hpp"
#include "Char_Pool.hpp"
#include "Explosion.hpp"
#include "Fix16_Point.hpp"
#include "Globals.hpp"
#include "Object_5C.hpp"
#include "ObjectPool.hpp"
#include "Ped.hpp"
#include "char.hpp"
#include "ParticleManager.hpp"
#include "ang16.hpp"
#include "enums.hpp"
#include "explosion_type.hpp"
#include "frame_loop.hpp"
#include "gbh_graphics.hpp"
#include "gtx_0x106C.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include "TextureCache.hpp"  // reG2-3D: NEON SIGNS read the sprite textures' pixels through it
#include "3rdParty/GTA2Hax/d3ddll/d3ddll.hpp"
#include <stdio.h>  // reG2-3D: the REG2_3D_NEONDBG log
#include <stdlib.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
void port_LampLight(f32 dx, f32 dy, f32 width);
void port_AddSmokeLight(SLight* pLight);
#endif

namespace PortLights
{
namespace
{
// A car sprite's delta 6 is its lit headlight, set as delta bit 6 and, mirrored, bit 23 (Car::SetHeadlightDeltas);
// delta 5 its brake light, bits 5 and 22. Damage on a corner clears them (Car::DamageArea).
// The deltas apply to rows of 256 pixels, as for the sprite masks.
const u8 kHeadlightDelta = 6;
const u8 kBrakeLightDelta = 5;
const u32 kHalogen = 0xFFFFDCA0;
const u32 kRed = 0xFFFF5038;
const u32 kFire = 0xFFFF9030;
const u32 kElectric = 0xFF5080FF;
const u32 kExhaust = 0xFFFFD8A0;
u8 sPixels[256 * 256];
f32 sMinX, sMinY, sMaxX, sMaxY;
// SmokeLights: AddLight's lights go to the smoke only, their intensity times this; 0 for the world's.
f32 sSmokeScale;

// Lamp centres in sprite pixels by delta, as LampPosition finds them; the delta's data identifies it.
struct LampCentre
{
    const void* mpData;
    u16 mLen;
    bool mMirrored;
    bool mFound;
    s8 mX;
    s8 mY;
};
LampCentre sLampCentres[512];

bool FindLampCentre(const sprite_delta* pDelta, const sprite_index* pIndex, bool mirrored, s8& px, s8& py)
{
    LampCentre& c = sLampCentres[((uintptr_t)pDelta->mpData / 4 * 2 + mirrored) % 512];
    if (c.mpData != pDelta->mpData || c.mLen != pDelta->mLen || c.mMirrored != mirrored)
    {
        const s32 size = 256 * pIndex->mHeight;
        memset(sPixels, 0, size);
        sprite_delta* pApply = const_cast<sprite_delta*>(pDelta);
        mirrored ? pApply->ApplyMirroredToPixels(sPixels, pIndex->mWidth) : pApply->ApplyToPixels(sPixels);
        s32 sumX = 0;
        s32 sumY = 0;
        s32 count = 0;
        for (s32 i = 0; i < size; i++)
        {
            if (sPixels[i])
            {
                sumX += i & 0xFF;
                sumY += i >> 8;
                count++;
            }
        }
        c.mpData = pDelta->mpData;
        c.mLen = pDelta->mLen;
        c.mMirrored = mirrored;
        c.mFound = count != 0;
        c.mX = count ? static_cast<s8>(sumX / count - pIndex->mWidth / 2) : 0;
        c.mY = count ? static_cast<s8>(sumY / count - pIndex->mHeight / 2) : 0;
    }
    px = c.mX;
    py = c.mY;
    return c.mFound;
}

// A lit lamp's centre on the ground in world units, from the pixels the game's delta draws on the sprite.
bool LampPosition(Sprite* pSprite, u8 delta, bool mirrored, f32& x, f32& y)
{
    const u16 spriteIdx = gGtx_0x106C->GetSpriteTrueIndex(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx);
    sprite_delta* pDelta = gGtx_0x106C->get_delta(spriteIdx, delta);
    const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(spriteIdx);
    s8 px;
    s8 py;
    if (!pDelta || !FindLampCentre(pDelta, pIndex, mirrored, px, py))
    {
        return false;
    }
    // From the sprite's centre to the world, as Car::GetDoorWorldPos places a door.
    Fix16_Point_POD offset;
    offset.SetXY(gPixelsToFix16.SignedPixelsToFix16(px), gPixelsToFix16.SignedPixelsToFix16(py));
    offset.RotateByAngle(pSprite->mRotation);
    x = (pSprite->mXy.x + offset.x).ToFloat();
    y = (pSprite->mXy.y + offset.y).ToFloat();
    return true;
}
// One light as Light.cpp submits the game's: bit 16 on, radius in blocks * 32, intensity. A beam along
// (dx, dy) of that length when width > 0 (port_LampLight).
void AddLight(f32 x, f32 y, f32 z, f32 radius, s32 intensity, u32 colour, f32 dx = 0.0f, f32 dy = 0.0f, f32 width = 0.0f)
{
    if (intensity <= 0 || x < sMinX || x > sMaxX || y < sMinY || y > sMaxY)
    {
        return;
    }
    if (sSmokeScale > 0.0f)
    {
        intensity = static_cast<s32>(intensity * sSmokeScale);
    }
    // The radius has 8 bits: a large blast's 8.7 blocks would wrap to under one.
    const u32 radius32 = radius * 32 > 255.0f ? 255 : static_cast<u32>(radius * 32);
    SLight light;
    light.field_0 = 0x10000 | radius32 << 8 | (intensity > 255 ? 255 : intensity);
    light.field_4_x = x;
    light.field_8_y = y;
    light.field_C_z = z;
    light.field_10_colour = colour;
#if defined(GTA2_PORT_SDL)
    if (sSmokeScale > 0.0f)
    {
        port_AddSmokeLight(&light);
        return;
    }
    pgbh_AddLight(&light);
    // Only lamps (headlights, brake lights: beams) stop just above themselves; flames and blasts light upward too.
    if (width > 0.0f)
    {
        port_LampLight(dx, dy, width);
    }
#else
    // The original renderer has no beams: a point light a third of the range ahead.
    light.field_4_x += dx * radius / 3;
    light.field_8_y += dy * radius / 3;
    pgbh_AddLight(&light);
#endif
}

void CarLights(Car* pCar)
{
    Sprite* pSprite = pCar->mCarSprite;
    if (!pSprite || pSprite->mZoom)
    {
        return;
    }
    // Lamps are on the car's sprite, well within two blocks of its centre.
    const f32 cx = pSprite->mXy.x.ToFloat();
    const f32 cy = pSprite->mXy.y.ToFloat();
    if (cx < sMinX - 2.0f || cx > sMaxX + 2.0f || cy < sMinY - 2.0f || cy > sMaxY + 2.0f)
    {
        return;
    }
    // The sprite's rows run from the car's back to its front: forward is (0, 1) turned as RotateByAngle.
    const f32 fx = Ang16::sine(pSprite->mRotation).ToFloat();
    const f32 fy = Ang16::cosine(pSprite->mRotation).ToFloat();
    const f32 z = pSprite->mZpos.ToFloat();
    BitSet32& bits = pCar->mDamagedAreas;
    const s32 kHead[2] = {CarDeltaBitsEnum::FrontRightHeadlight_6, CarDeltaBitsEnum::FrontLeftHeadlight_23};
    const s32 kBrake[2] = {CarDeltaBitsEnum::BackRightBrakeLight_5, CarDeltaBitsEnum::BackLeftBrakeLight_22};
    for (s32 i = 0; i < 2; i++)
    {
        f32 x;
        f32 y;
        if (bits.mask_bit(kHead[i]) && LampPosition(pSprite, kHeadlightDelta, i == 1, x, y))
        {
            AddLight(x, y, z, 1.2f, 110, kHalogen, fx, fy, 0.06f);
        }
        // A small red glow behind a brake light while the game shows it lit (Car::UpdateBrakeLights).
        if (bits.mask_bit(kBrake[i]) && LampPosition(pSprite, kBrakeLightDelta, i == 1, x, y))
        {
            AddLight(x, y, z, 0.45f, 105, kRed, -fx, -fy, 0.06f);
        }
    }
}

// ---- reG2-3D NEON SIGNS (docs-3d/PLAN-GTA2-RECOMPILED.md, docs/re/lighting.md, the rat port's heuristic): a
// sprite whose texture has many bright saturated texels, many dark ones and few mid tones is a lit sign — a
// coloured light in front of it, its colour the mean of the bright texels. Both views read the port's lights (the
// renderer's list feeds the 3D pass too).
struct NeonTex
{
    const void* mpPixels;
    const void* mpPalette;
    bool mNeon;
    u32 mColour; // 0x00RRGGBB, R in bits 16..23 (the way AddLight packs it)
};
NeonTex sNeonTex[512];
bool sNeonDbg = false;

// Classified once per texture (keyed by its pixel and palette pointers).
bool NeonTexture(const STexture* pTex, u32* pColour)
{
    *pColour = 0;
    if (!pTex || !pTex->field_14_original_pixel_data_ptr || !pTex->field_18_pPaltData)
    {
        return false;
    }
    const s32 w = pTex->field_E_width, h = pTex->field_10_height;
    if (w <= 0 || h <= 0 || w > 256 || h > 256)
    {
        return false;
    }
    NeonTex& c = sNeonTex[(static_cast<u32>(reinterpret_cast<uintptr_t>(pTex->field_14_original_pixel_data_ptr) >> 4) ^
                           static_cast<u32>(reinterpret_cast<uintptr_t>(pTex->field_18_pPaltData) >> 6)) %
                          512];
    if (c.mpPixels != pTex->field_14_original_pixel_data_ptr || c.mpPalette != pTex->field_18_pPaltData)
    {
        // field_18_pPaltData points at the palette's 512 m565 words; the opaque RGBA palette follows them.
        const u32* pPal = reinterpret_cast<const u32*>(pTex->field_18_pPaltData) + 256;
        s32 opaque = 0, bright = 0, dark = 0, mid = 0;
        f32 sr = 0.0f, sg = 0.0f, sb = 0.0f;
        for (s32 y = 0; y < h; y++)
        {
            const u8* pRow = pTex->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
            for (s32 x = 0; x < w; x++)
            {
                const u8 idx = pRow[x];
                if (!idx)
                {
                    continue;
                }
                opaque++;
                const u32 v = pPal[idx];
                const f32 r = static_cast<f32>(v & 0xFF), g = static_cast<f32>((v >> 8) & 0xFF), b = static_cast<f32>((v >> 16) & 0xFF);
                const f32 lum = (0.30f * r + 0.59f * g + 0.11f * b) / 255.0f;
                const f32 cmax = r > g ? (r > b ? r : b) : (g > b ? g : b);
                const f32 cmin = r < g ? (r < b ? r : b) : (g < b ? g : b);
                const f32 sat = cmax > 1.0f ? (cmax - cmin) / cmax : 0.0f;
                if (lum >= 0.5f && sat >= 0.45f)
                {
                    bright++;
                    sr += r;
                    sg += g;
                    sb += b;
                }
                else if (lum <= 0.22f)
                {
                    dark++;
                }
                else
                {
                    mid++;
                }
            }
        }
        c.mpPixels = pTex->field_14_original_pixel_data_ptr;
        c.mpPalette = pTex->field_18_pPaltData;
        // Many bright saturated, many dark, few mid tones.
        c.mNeon = opaque >= 40 && bright * 100 >= opaque * 12 && dark * 100 >= opaque * 30 && mid * 100 <= opaque * 35;
        c.mColour = bright ? ((static_cast<u32>(sr / bright + 0.5f) & 0xFF) << 16) |
                                 ((static_cast<u32>(sg / bright + 0.5f) & 0xFF) << 8) |
                                 (static_cast<u32>(sb / bright + 0.5f) & 0xFF)
                           : 0;
        if (sNeonDbg)
        {
            fprintf(stderr, "[neon] %dx%d opaque %d bright %d dark %d mid %d -> %s colour %06x\n", w, h, opaque, bright, dark,
                    mid, c.mNeon ? "NEON" : "-", c.mColour);
        }
    }
    *pColour = c.mColour;
    return c.mNeon;
}

// Hashed value in [0, 1] for lattice point i of a noise.
f32 Hash(u32 seed, u32 i)
{
    u32 h = seed * 0x9E3779B1u ^ i * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return (h & 0xFFFF) / 65535.0f;
}

// Smooth value noise in [0, 1] along t.
f32 Noise(u32 seed, f32 t)
{
    const u32 i = static_cast<u32>(t);
    const f32 f = t - i;
    const f32 a = Hash(seed, i);
    return a + (Hash(seed, i + 1) - a) * f * f * (3.0f - 2.0f * f);
}

// A flame's brightness at a logic step, 1 on average: slow and quick noises, now and then a dip or a flare.
f32 Flame(u32 seed, u32 step)
{
    f32 v = 0.5f * Noise(seed, step / 9.0f) + 0.3f * Noise(seed + 1, step / 4.0f) + 0.2f * Noise(seed + 2, step / 1.7f);
    const f32 event = Noise(seed + 3, step / 2.5f);
    v += event > 0.88f ? (event - 0.88f) * 4.0f : (event < 0.1f ? (event - 0.1f) * 4.0f : 0.0f);
    return 0.6f + 0.8f * v;
}

// Flame() between the last two logic steps, as the sprites are drawn.
f32 FlameNow(u32 seed)
{
    const f64 steps = PortFrameLoop::WorldSeconds() / 0.033;
    const u32 step = static_cast<u32>(steps);
    const f32 prev = Flame(seed, step - 1);
    return prev + (Flame(seed, step) - prev) * static_cast<f32>(steps - step);
}

// Blasts flash over their first steps (the countdown starts at 100); fires glow while they burn. Molotov
// flames carry a light of the game's own (Weapon::throwable).
void ExplosionLight(const Explosion& explosion)
{
    if (!explosion.mpObj2C || !explosion.mpObj2C->mSprite)
    {
        return;
    }
    const Sprite* pSprite = explosion.mpObj2C->mSprite;
    const f32 x = pSprite->mXy.x.ToFloat();
    const f32 y = pSprite->mXy.y.ToFloat();
    const f32 z = pSprite->mZpos.ToFloat();
    switch (explosion.mType)
    {
        case explosion_type::fire_3:
        case explosion_type::car_fire_4:
        case explosion_type::car_fire_level1_12:
        case explosion_type::car_fire_level2_13:
        case explosion_type::car_fire_level3_14:
        {
            // Brightness, size, a little drift and orange to yellow, each on its own noise.
            const u32 seed = static_cast<u16>(explosion.mId) * 8u;
            const f32 k = FlameNow(seed);
            const f32 yellow = FlameNow(seed + 4) - 0.6f;
            const u32 colour = 0xFFFF0000u | static_cast<u32>(0x80 + 0x38 * yellow) << 8 | static_cast<u32>(0x20 + 0x18 * yellow);
            AddLight(x + (FlameNow(seed + 5) - 1.0f) * 0.3f, y + (FlameNow(seed + 6) - 1.0f) * 0.3f, z, 2.3f + 0.3f * k,
                     static_cast<s32>(160 * k), colour);
            break;
        }
        case explosion_type::small_18:
        case explosion_type::item_19:
        case explosion_type::large_20:
        case explosion_type::building_45_22:
        case explosion_type::building_225_23:
        case explosion_type::building_135_24:
        case explosion_type::building_315_25:
        case explosion_type::no_ring_32:
        case explosion_type::small_33:
        {
            // As big as the blast (Explosion::GetBlastRadius: half a block for grenades, rockets and molotov bursts, a
            // block for a car's, two for the large ones): its light reaches further and is brighter.
            const f32 size = 0.55f + 0.45f * explosion.GetBlastRadius().ToFloat();
            AddLight(x, y, z, 6.0f * size,
                     static_cast<s32>((explosion.mTimer - 25) * 255 / 60 * (0.8f + 0.2f * FlameNow(explosion.mId)) * size), kFire);
            break;
        }
        default:
            break;
    }
}
} // namespace

// reG2-3D: the neon signs among the map objects within [min, max]: x, y, z, r, g, b (0..1), radius in blocks.
s32 NeonLights(s32 min_x, s32 min_y, s32 max_x, s32 max_y, f32 (*pOut)[7], s32 max)
{
    static const bool sNeonDbgEnv = getenv("REG2_3D_NEONDBG") != NULL;
    sNeonDbg = sNeonDbgEnv;
    s32 n = 0, objects = 0, textures = 0;
    for (Object* pObj = gObject_2C_Pool ? gObject_2C_Pool->GetFirstUsed() : NULL; pObj && n < max; pObj = pObj->mpNext)
    {
        const Sprite* pSprite = pObj->mSprite;
        if (!pSprite || !gTextureCache_15D8)
        {
            continue;
        }
        const f32 x = pSprite->mXy.x.ToFloat(), y = pSprite->mXy.y.ToFloat();
        if (x < min_x || x > max_x || y < min_y || y > max_y)
        {
            continue;
        }
        objects++;
        const STexture* pTex = gTextureCache_15D8->GetSpriteTexture(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx,
                                                                    pSprite->mPaletteType, pSprite->mRemap);
        u32 colour = 0;
        if (pTex)
        {
            textures++;
        }
        if (!NeonTexture(pTex, &colour))
        {
            continue;
        }
        f32* o = pOut[n++];
        o[0] = x;
        o[1] = y;
        o[2] = pSprite->mZpos.ToFloat();
        o[3] = static_cast<f32>((colour >> 16) & 0xFF) / 255.0f;
        o[4] = static_cast<f32>((colour >> 8) & 0xFF) / 255.0f;
        o[5] = static_cast<f32>(colour & 0xFF) / 255.0f;
        o[6] = 1.9f;
    }
    if (sNeonDbgEnv)
    {
        static s32 sDbgCount;
        if ((sDbgCount++ % 300) == 0)
        {
            fprintf(stderr, "[neon] objects %d with texture %d, %d signs\n", objects, textures, n);
        }
    }
    sNeonDbg = false;
    return n;
}

void SmokeLights(f32 scale)
{
    if (scale <= 0.0f || !PortSettings::LightEffects())
    {
        return;
    }
    // Every fire and blast in the map: there are few, and the smoke can be seen far from them.
    sMinX = sMinY = -8.0f, sMaxX = sMaxY = 264.0f;
    sSmokeScale = scale;
    for (s32 i = 0; gExplosionPool_7A8 && i < 40; i++)
    {
        if (gExplosionPool_7A8->mbUsed[i])
        {
            ExplosionLight(gExplosionPool_7A8->mExplosions[i]);
        }
    }
    for (s32 i = 0; gExplosionPool_3D4 && i < 20; i++)
    {
        if (gExplosionPool_3D4->mbUsed[i])
        {
            ExplosionLight(gExplosionPool_3D4->mExplosions[i]);
        }
    }
    sSmokeScale = 0.0f;
}

void Submit(s32 min_x, s32 min_y, s32 max_x, s32 max_y)
{
    const bool headlights = PortSettings::Headlights();
    const bool effects = PortSettings::LightEffects();
    if (!gGtx_0x106C || (!headlights && !effects))
    {
        return;
    }
    sMinX = min_x - 6.0f, sMinY = min_y - 6.0f, sMaxX = max_x + 6.0f, sMaxY = max_y + 6.0f;
    for (Car* pCar = headlights && gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : NULL; pCar; pCar = pCar->mpNext)
    {
        CarLights(pCar);
    }
    if (!effects)
    {
        return;
    }
    for (s32 i = 0; gExplosionPool_7A8 && i < 40; i++)
    {
        if (gExplosionPool_7A8->mbUsed[i])
        {
            ExplosionLight(gExplosionPool_7A8->mExplosions[i]);
        }
    }
    for (s32 i = 0; gExplosionPool_3D4 && i < 20; i++)
    {
        if (gExplosionPool_3D4->mbUsed[i])
        {
            ExplosionLight(gExplosionPool_3D4->mExplosions[i]);
        }
    }
    // Muzzle flashes (ParticleManager::GunMuzzelFlash): states 40 and 41, mSubState counting their few steps.
    // Flamethrower flames (ParticleManager::EmitFlameStreamSegment): state 31, a dim flickering light each.
    // Electro gun arcs (ParticleManager::EmitElectricArcParticle): state 37, fading with mCounter.
    for (Particle_4C* p = gParticle_4C_Pool ? gParticle_4C_Pool->GetFirstUsed() : NULL; p; p = p->mpNext)
    {
        const Sprite* pSprite = p->mpOwnSprite;
        if (!pSprite)
        {
            continue;
        }
        if (p->mState == 40 || p->mState == 41)
        {
            AddLight(pSprite->mXy.x.ToFloat(), pSprite->mXy.y.ToFloat(), pSprite->mZpos.ToFloat(), 2.0f,
                     220 - 45 * p->mSubState, kFire);
        }
        else if (p->mState == 31)
        {
            AddLight(pSprite->mXy.x.ToFloat(), pSprite->mXy.y.ToFloat(), pSprite->mZpos.ToFloat(), 1.2f,
                     static_cast<s32>(25 * FlameNow(p->mId * 8u)), kFire);
        }
        else if (p->mState == 37 && p->mInitialCounter)
        {
            AddLight(pSprite->mXy.x.ToFloat(), pSprite->mXy.y.ToFloat(), pSprite->mZpos.ToFloat(), 1.2f,
                     static_cast<s32>(30 * FlameNow(p->mId * 8u) * p->mCounter / p->mInitialCounter), kElectric);
        }
    }
    // reG2-3D: rockets in flight; thrown molotovs carry a game light already (Weapon::throwable).
    for (Object* pObj = gObject_2C_Pool ? gObject_2C_Pool->GetFirstUsed() : NULL; pObj; pObj = pObj->mpNext)
    {
        const Sprite* pSprite = pObj->mSprite;
        if (!pSprite)
        {
            continue;  // reG2-3D: a sprite-less object shines nowhere
        }
        if (pObj->mModel == objects::rocket_bullet_128)
        {
            AddLight(pSprite->mXy.x.ToFloat(), pSprite->mXy.y.ToFloat(), pSprite->mZpos.ToFloat(), 1.3f,
                     static_cast<s32>(90 * FlameNow(pObj->mId * 8u)), kExhaust);
        }
    }
    // reG2-3D NEON SIGNS: a map object whose sprite texture is a lit sign gets a light in its own colour at it.
    f32 neon[96][7];
    const s32 neonCount = NeonLights(static_cast<s32>(sMinX), static_cast<s32>(sMinY), static_cast<s32>(sMaxX),
                                     static_cast<s32>(sMaxY), neon, 96);
    for (s32 i = 0; i < neonCount; i++)
    {
        const u32 colour = (static_cast<u32>(neon[i][3] * 255.0f + 0.5f) & 0xFF) << 16 |
                           (static_cast<u32>(neon[i][4] * 255.0f + 0.5f) & 0xFF) << 8 |
                           (static_cast<u32>(neon[i][5] * 255.0f + 0.5f) & 0xFF);
        AddLight(neon[i][0], neon[i][1], neon[i][2], neon[i][6], 105, 0xFF000000u | colour);
    }
    // Burning peds (Ped::SetOnFire attaches a fire_197 object, without a light).
    for (Ped* pPed = gPedPool ? gPedPool->mPool.GetFirstUsed() : NULL; pPed; pPed = pPed->mpNext)
    {
        const Sprite* pSprite = pPed->mGameObject ? pPed->mGameObject->mSpritePtr : NULL;
        if (pPed->IsOnFire() && pSprite)
        {
            AddLight(pSprite->mXy.x.ToFloat(), pSprite->mXy.y.ToFloat(), pSprite->mZpos.ToFloat(), 1.4f,
                     static_cast<s32>(70 * FlameNow(pPed->mId * 8u + 3)), kFire);
        }
    }
}

void Reset()
{
    memset(sLampCentres, 0, sizeof(sLampCentres));
    memset(sNeonTex, 0, sizeof(sNeonTex));  // reG2-3D: the neon texture cache
}
} // namespace PortLights
// reG2-3D (docs-3d/UPSTREAM-3D.md): the car lamp pixel the 3D models place their lamps from

namespace PortLights
{
// Outside the anonymous namespace on purpose: the function is part of the header's interface.
bool LampPixel(s32 spriteIdx, u8 delta, bool mirrored, s8& px, s8& py)
{
    if (!gGtx_0x106C)
    {
        return false;
    }
    const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::car_2, spriteIdx);
    sprite_delta* pDelta = gGtx_0x106C->get_delta(trueIdx, delta);
    const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(trueIdx);
    return pDelta && pIndex && FindLampCentre(pDelta, pIndex, mirrored, px, py);
}
} // namespace PortLights
