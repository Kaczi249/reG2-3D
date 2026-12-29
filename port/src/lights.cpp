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
// REG2_3D_NEONDBG: the classifications and the counts, as they happen (the tile signs are classified during the
// world draw, the sprite signs and the counts in NeonLights).
const bool sNeonDbg = getenv("REG2_3D_NEONDBG") != NULL;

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

// World-tile neon (the rat port's gbh.c neon_classify, only 64 x 64 tiles): a bright saturated texel (max >= 0.5 and
// max - min >= 0.55 * max) on a dark ground. A sign has 12..55 % glowing texels, a quarter dark and at most 45 % mid
// tones, the glowing ones bright on average (mean max channel >= 0.6). The colour is the mean of the glowing texels
// over ALL opaque texels, so the light is as weak as the sign's lit share says.
struct NeonTile
{
    const void* mpPixels;
    const void* mpPalette;
    bool mNeon;
    f32 mR, mG, mB;
};
NeonTile sNeonTileTex[4096];

bool NeonTileTexture(const STexture* pTex, f32* pRgb)
{
    if (!pTex || !pTex->field_14_original_pixel_data_ptr || !pTex->field_18_pPaltData ||
        pTex->field_E_width != 64 || pTex->field_10_height != 64)
    {
        return false;
    }
    NeonTile& c = sNeonTileTex[(static_cast<u32>(reinterpret_cast<uintptr_t>(pTex->field_14_original_pixel_data_ptr) >> 4) ^
                                static_cast<u32>(reinterpret_cast<uintptr_t>(pTex->field_18_pPaltData) >> 6)) %
                               4096];
    if (c.mpPixels != pTex->field_14_original_pixel_data_ptr || c.mpPalette != pTex->field_18_pPaltData)
    {
        const u32* pPal = reinterpret_cast<const u32*>(pTex->field_18_pPaltData) + 256;
        s32 opaque = 0, lit = 0, dark = 0, mid = 0;
        f32 sr = 0.0f, sg = 0.0f, sb = 0.0f, sm = 0.0f;
        for (s32 y = 0; y < 64; y++)
        {
            const u8* pRow = pTex->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
            for (s32 x = 0; x < 64; x++)
            {
                const u8 idx = pRow[x];
                if (!idx)
                {
                    continue;
                }
                opaque++;
                const u32 v = pPal[idx];
                const f32 r = static_cast<f32>(v & 0xFF) / 255.0f;
                const f32 g = static_cast<f32>((v >> 8) & 0xFF) / 255.0f;
                const f32 b = static_cast<f32>((v >> 16) & 0xFF) / 255.0f;
                const f32 mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
                const f32 mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
                if (mx < 0.2f)
                {
                    dark++;
                }
                if (mx >= 0.5f && mx - mn >= 0.55f * mx)
                {
                    lit++;
                    sm += mx;
                    sr += r;
                    sg += g;
                    sb += b;
                }
                else if (mx >= 0.2f)
                {
                    mid++;
                }
            }
        }
        c.mpPixels = pTex->field_14_original_pixel_data_ptr;
        c.mpPalette = pTex->field_18_pPaltData;
        c.mNeon = opaque >= 256 && lit * 100 >= opaque * 12 && lit * 100 <= opaque * 55 && dark * 4 >= opaque &&
                  mid * 100 <= opaque * 45 && sm >= 0.6f * static_cast<f32>(lit);
        c.mR = opaque ? sr / static_cast<f32>(opaque) : 0.0f;
        c.mG = opaque ? sg / static_cast<f32>(opaque) : 0.0f;
        c.mB = opaque ? sb / static_cast<f32>(opaque) : 0.0f;
        if (sNeonDbg)
        {
            fprintf(stderr, "[neon] tile 64x64 opaque %d lit %d dark %d mid %d -> %s colour %.2f %.2f %.2f\n", opaque, lit,
                    dark, mid, c.mNeon ? "NEON" : "-", c.mR, c.mG, c.mB);
        }
    }
    pRgb[0] = c.mR;
    pRgb[1] = c.mG;
    pRgb[2] = c.mB;
    return c.mNeon;
}

// One light per sign: a sign spans several tiles, and the faces of one are merged while they are recorded (the rat
// port's neon_add: within 1.1 blocks, weighted by area). mR/mG/mB are the glowing texels' shares summed over faces.
struct NeonFace
{
    f32 mX, mY, mZ;
    f32 mR, mG, mB;
    f32 mArea;
};
const s32 kMaxNeonTiles = 512;
NeonFace sTileNeon[2][96]; // the top-down draw's own tiles, double buffered (last frame's, as the rat's g_neon)
s32 sTileNeonCount[2];
s32 sTileNeonCur;
NeonFace sTileNeonBaked[kMaxNeonTiles]; // the 3D world bake's, kept for the whole session
s32 sTileNeonBakedCount;

void NeonFaceAdd(NeonFace* pList, s32& count, s32 max, const NeonFace& f)
{
    for (s32 i = 0; i < count; i++)
    {
        const f32 dx = pList[i].mX - f.mX, dy = pList[i].mY - f.mY, dz = pList[i].mZ - f.mZ;
        if (dx * dx + dy * dy + dz * dz < 1.1f * 1.1f)
        {
            const f32 k = pList[i].mArea / (pList[i].mArea + f.mArea);
            pList[i].mX = pList[i].mX * k + f.mX * (1.0f - k);
            pList[i].mY = pList[i].mY * k + f.mY * (1.0f - k);
            pList[i].mZ = pList[i].mZ * k + f.mZ * (1.0f - k);
            pList[i].mR += f.mR;
            pList[i].mG += f.mG;
            pList[i].mB += f.mB;
            pList[i].mArea += f.mArea;
            return;
        }
    }
    if (count < max)
    {
        pList[count++] = f;
    }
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

// reG2-3D: a lit world-tile face of the top-down draw (`world` its corners, the game's own gTileVerts[4..7]): its
// centre, a light 0.45 blocks out of the face (above a lid, off a wall on the camera's side).
void NeonTileFace(const void* pTexture, const f32 world[4][3])
{
    f32 rgb[3];
    if (!NeonTileTexture(static_cast<const STexture*>(pTexture), rgb))
    {
        return;
    }
    f32 cx = 0.0f, cy = 0.0f, cz = 0.0f;
    for (s32 i = 0; i < 4; i++)
    {
        cx += world[i][0];
        cy += world[i][1];
        cz += world[i][2];
    }
    cx *= 0.25f, cy *= 0.25f, cz *= 0.25f;
    const f32 ax = world[1][0] - world[0][0], ay = world[1][1] - world[0][1], az = world[1][2] - world[0][2];
    const f32 bx = world[3][0] - world[0][0], by = world[3][1] - world[0][1], bz = world[3][2] - world[0][2];
    f32 nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
    const f32 nl = sqrtf(nx * nx + ny * ny + nz * nz);
    if (!(nl > 1e-6f) || cx < 0.0f || cy < 0.0f || cx > 256.0f || cy > 256.0f)
    {
        return;
    }
    const f32 area = nl;
    nx /= nl, ny /= nl, nz /= nl;
    NeonFace f;
    if (fabsf(nz) > 0.7f)
    {
        f.mX = cx, f.mY = cy, f.mZ = cz + 0.45f;
    }
    else
    {
        // A wall is seen from the camera's side; the top-down camera sits at the middle of the view it asked for.
        const f32 vx = (sMinX + sMaxX) * 0.5f - cx, vy = (sMinY + sMaxY) * 0.5f - cy;
        if (nx * vx + ny * vy < 0.0f)
        {
            nx = -nx, ny = -ny;
        }
        f.mX = cx + nx * 0.45f, f.mY = cy + ny * 0.45f, f.mZ = cz;
    }
    f.mR = rgb[0] * area, f.mG = rgb[1] * area, f.mB = rgb[2] * area, f.mArea = area;
    NeonFaceAdd(sTileNeon[sTileNeonCur], sTileNeonCount[sTileNeonCur], 96, f);
}

// reG2-3D: a lit tile triangle of the 3D world bake (`port/3D/world3d.cpp` CaptureTriangle): half a face, merged
// with the other half and with the sign's other tiles. No camera here, so the wall light keeps the triangle's own
// normal (0.45 blocks is small against the light's reach).
void NeonTileTriangle(const void* pTexture, const f32 world[3][3])
{
    f32 rgb[3];
    if (!NeonTileTexture(static_cast<const STexture*>(pTexture), rgb))
    {
        return;
    }
    const f32 cx = (world[0][0] + world[1][0] + world[2][0]) / 3.0f;
    const f32 cy = (world[0][1] + world[1][1] + world[2][1]) / 3.0f;
    const f32 cz = (world[0][2] + world[1][2] + world[2][2]) / 3.0f;
    if (cx < 0.0f || cy < 0.0f || cx > 256.0f || cy > 256.0f)
    {
        return;
    }
    const f32 ax = world[1][0] - world[0][0], ay = world[1][1] - world[0][1], az = world[1][2] - world[0][2];
    const f32 bx = world[2][0] - world[0][0], by = world[2][1] - world[0][1], bz = world[2][2] - world[0][2];
    f32 nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
    const f32 nl = sqrtf(nx * nx + ny * ny + nz * nz);
    if (!(nl > 1e-6f))
    {
        return;
    }
    const f32 area = 0.5f * nl;
    nx /= nl, ny /= nl, nz /= nl;
    NeonFace f;
    if (fabsf(nz) > 0.7f)
    {
        f.mX = cx, f.mY = cy, f.mZ = cz + 0.45f;
    }
    else
    {
        f.mX = cx + nx * 0.45f, f.mY = cy + ny * 0.45f, f.mZ = cz;
    }
    f.mR = rgb[0] * area, f.mG = rgb[1] * area, f.mB = rgb[2] * area, f.mArea = area;
    NeonFaceAdd(sTileNeonBaked, sTileNeonBakedCount, kMaxNeonTiles, f);
}

// reG2-3D (turn 1060): whether a tile is a lit sign, for the bake's list of them, and a sum of their lights.
bool IsNeonTile(const void* pTexture)
{
    f32 rgb[3];
    return NeonTileTexture(static_cast<const STexture*>(pTexture), rgb);
}

unsigned long long NeonTilesSum()
{
    unsigned long long sum = static_cast<unsigned long long>(sTileNeonBakedCount);
    const u8* pBytes = reinterpret_cast<const u8*>(sTileNeonBaked);
    for (size_t i = 0; i < static_cast<size_t>(sTileNeonBakedCount) * sizeof(NeonFace); i++)
    {
        sum = (sum ^ pBytes[i]) * 1099511628211ull;
    }
    return sum;
}

// reG2-3D: the world bake starts over (a district's own tiles replaced the old set).
void ResetNeonTiles()
{
    sTileNeonBakedCount = 0;
    sTileNeonCount[0] = sTileNeonCount[1] = 0;
}

// reG2-3D: the neon signs within [min, max] — the map objects' lit sprites and the lit world tiles: x, y, z, r, g, b
// (0..1), radius in blocks, intensity (0..1).
s32 NeonLights(s32 min_x, s32 min_y, s32 max_x, s32 max_y, f32 (*pOut)[8], s32 max)
{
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
        o[7] = 105.0f / 255.0f;
    }
    // The lit world tiles: the bake's lights when the 3D world was built, else the tiles the top-down draw saw last
    // frame (the rat port's g_neon). Brighter and further for a big sign (area in blocks squared, the lit share
    // already in r/g/b), as its gbh_synth_add does: in 0.35 + m * 1.2 (0.8 at most), radius 1.3 + 0.6 * sqrt(area)
    // (2.6 at most).
    const NeonFace* pFaces = sTileNeonBakedCount ? sTileNeonBaked : sTileNeon[sTileNeonCur];
    const s32 faces = sTileNeonBakedCount ? sTileNeonBakedCount : sTileNeonCount[sTileNeonCur];
    for (s32 i = 0; i < faces && n < max; i++)
    {
        const NeonFace& f = pFaces[i];
        if (f.mX < min_x - 1.5f || f.mX > max_x + 1.5f || f.mY < min_y - 1.5f || f.mY > max_y + 1.5f)
        {
            continue;
        }
        const f32 m = f.mR > f.mG ? (f.mR > f.mB ? f.mR : f.mB) : (f.mG > f.mB ? f.mG : f.mB);
        if (!(m > 0.0f))
        {
            continue;
        }
        f32 rad = 1.3f + sqrtf(f.mArea) * 0.6f;
        if (rad > 2.6f)
        {
            rad = 2.6f;
        }
        f32 inten = 0.35f + m * 1.2f;
        if (inten > 0.8f)
        {
            inten = 0.8f;
        }
        f32* o = pOut[n++];
        o[0] = f.mX, o[1] = f.mY, o[2] = f.mZ;
        o[3] = f.mR / m, o[4] = f.mG / m, o[5] = f.mB / m;
        o[6] = rad, o[7] = inten;
    }
    if (sNeonDbg)
    {
        static s32 sDbgCount;
        if ((sDbgCount++ % 300) == 0)
        {
            fprintf(stderr, "[neon] objects %d with texture %d, %d tile signs (baked %d), %d signs; first at %.1f,%.1f,%.1f\n",
                    objects, textures, faces, sTileNeonBakedCount, n, faces ? pFaces[0].mX : 0.0f, faces ? pFaces[0].mY : 0.0f,
                    faces ? pFaces[0].mZ : 0.0f);
        }
    }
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

// reG2-3D (turn 609): the body of Submit, with the neon signs optional. The 3D view submits for itself (Submit3D) and reads
// the neon signs itself (NeonLights, with its own score priority), so SubmitLights(false, ...) leaves them out
// there instead of lighting every sign twice.
static void SubmitLights(bool withNeon, s32 min_x, s32 min_y, s32 max_x, s32 max_y)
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
    // reG2-3D NEON SIGNS: a lit sprite or world tile gets a light in its own colour at it.
    if (withNeon)
    {
        f32 neon[96][8];
        const s32 neonCount = NeonLights(static_cast<s32>(sMinX), static_cast<s32>(sMinY), static_cast<s32>(sMaxX),
                                         static_cast<s32>(sMaxY), neon, 96);
        for (s32 i = 0; i < neonCount; i++)
        {
            const u32 colour = (static_cast<u32>(neon[i][3] * 255.0f + 0.5f) & 0xFF) << 16 |
                               (static_cast<u32>(neon[i][4] * 255.0f + 0.5f) & 0xFF) << 8 |
                               (static_cast<u32>(neon[i][5] * 255.0f + 0.5f) & 0xFF);
            AddLight(neon[i][0], neon[i][1], neon[i][2], neon[i][6], static_cast<s32>(neon[i][7] * 255.0f + 0.5f),
                     0xFF000000u | colour);
        }
    }
    // The tiles this frame's draw records go into the other buffer (the rat port's g_neon flips after its draw).
    sTileNeonCur ^= 1;
    sTileNeonCount[sTileNeonCur] = 0;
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

void Submit(s32 min_x, s32 min_y, s32 max_x, s32 max_y)
{
    SubmitLights(true, min_x, min_y, max_x, max_y);
}

// reG2-3D (turn 609): the 3D view's own submission. The game's 2D renderer — MapRenderer::Draw, where Submit ran next to the
// tiles — draws nothing while the 3D view is on (PortFrame3D::SkipsWorld2D), so the renderer's light list
// (port_FrameLights, the 3D view's `submitted` lights) held nothing at all: no car headlight, brake light, fire,
// explosion, muzzle flash, flamethrower or burning ped ever reached the 3D lighting. Refill it here for the area
// around the character — the same reach the game's own renderer uses (8 to 12 blocks) — without the neon signs
// (the 3D view reads those itself). Called from frame3d.cpp GatherFrameLights every 3D frame.
void Submit3D(f32 focusX, f32 focusY)
{
    static const f32 kArea = 10.0f;
    pgbh_ResetLights();
    // REG2_3D_SUBMIT3D=0: the list stays empty (the level's grid lights and the neon signs only), for an A/B.
    if (const char* pSwitch = getenv("REG2_3D_SUBMIT3D"))
    {
        if (atoi(pSwitch) == 0)
        {
            return;
        }
    }
    const s32 min_x = static_cast<s32>(focusX - kArea), min_y = static_cast<s32>(focusY - kArea);
    const s32 max_x = static_cast<s32>(focusX + kArea), max_y = static_cast<s32>(focusY + kArea);
    // reG2-3D: gbh_AddLight drops what lies outside the area named last, by MapRenderer::Draw before the 3D pipeline took over.
    pgbh_SetCamera(static_cast<f32>(min_x), static_cast<f32>(min_y), static_cast<f32>(max_x), static_cast<f32>(max_y));
    SubmitLights(false, min_x, min_y, max_x, max_y);
}

void Reset()
{
    memset(sLampCentres, 0, sizeof(sLampCentres));
    memset(sNeonTex, 0, sizeof(sNeonTex));          // reG2-3D: the neon texture cache
    memset(sNeonTileTex, 0, sizeof(sNeonTileTex));  // reG2-3D: the tile signs' cache and lights
    ResetNeonTiles();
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
