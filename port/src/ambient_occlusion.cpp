#include "ambient_occlusion.hpp"
#include "Globals.hpp"
#include "block_face.hpp"
#include "gbh_graphics.hpp"
#include "map_0x370.hpp"
#include "settings.hpp"
// reG2-3D: for the sky's share at a point, below
#include <math.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
void port_SetOcclusion(const u8* pCells, s32 width, s32 height, s32 depth, f32 strength);
void port_UpdateOcclusion(s32 x0, s32 y0, s32 x1, s32 y1); // reG2-3D: only the cells of a box changed
void port_SetGameVerts(const void* pTileVerts, const void* pSpriteVerts, const void* pScreenVerts);
const void* port_ScreenQuadVerts();
#endif
EXTERN_GLOBAL_ARRAY(Vert, gTileVerts, 8);
EXTERN_GLOBAL_ARRAY(Vert, gSpriteVerts, 8);

namespace PortAmbientOcclusion
{
namespace
{
// The map's 8 levels, then empty sky up to a power of two.
const s32 kSize = 256;
const s32 kLevels = 8;
const s32 kDepth = 16;
// Rows of columns classified again per frame, to follow the blocks scripts change (the map in about 2 seconds).
const s32 kRowsPerFrame = 2;

// How much of the ambient light the most occluded surfaces lose.
const f32 kStrength = 0.6f;

u8 sCells[kDepth][kSize][kSize];
u8 sRow[kDepth][kSize];
const void* spBlocks;
s32 sNextRow;
bool sOn; // the renderer has the map's volume

bool HasFace(u16 word)
{
    return (word & block_face::tile_idx_mask) != 0 && (word & block_face::flat) == 0;
}

// One column into rows[z][x]: 255 solid, a fraction for diagonal and part filled blocks.
// Building interiors are empty blocks under a roof with no lid below; under a bridge or in a tunnel,
// the ground's lid is below. A block with walls on all four sides is a pillar.
void ClassifyColumn(s32 x, s32 y, u8 (*pRows)[kSize])
{
    gmp_block_info* pBlocks[kLevels];
    bool lid[kLevels];
    for (s32 z = 0; z < kLevels; z++)
    {
        pBlocks[z] = gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(z));
        lid[z] = pBlocks[z] && HasFace(pBlocks[z]->mLid);
    }
    for (s32 z = 0; z < kLevels; z++)
    {
        bool lidAbove = false;
        bool lidBelow = false;
        for (s32 k = z + 1; k < kLevels; k++)
        {
            lidAbove |= lid[k];
        }
        for (s32 k = 0; k < z; k++)
        {
            lidBelow |= lid[k];
        }
        bool solid = lid[z] || (lidAbove && !lidBelow);
        u8 value = solid ? 255 : 0;
        const gmp_block_info* pBlock = pBlocks[z];
        if (pBlock)
        {
            const s32 walls = HasFace(pBlock->mLeft) + HasFace(pBlock->mRight) + HasFace(pBlock->mTop) + HasFace(pBlock->mBottom);
            if (walls == 4)
            {
                solid = true;
                value = 255;
            }
            const u8 slope = GET_SLOPE_BITS(pBlock->mSlopeType);
            if (IS_GRADIENT_SLOPE(pBlock->mSlopeType))
            {
                // Ramps and pitched roofs would shade their own surface: they occlude nothing.
                value = 0;
            }
            else if (slope >= DIAGONAL_WALL_UP_LEFT && slope <= TRIANGULAR_SIDES_DIAGONAL_DOWN_RIGHT)
            {
                value = walls || lid[z] ? 128 : 0;
            }
            else if (IS_PARTIAL_BLOCK(slope))
            {
                value = walls || lid[z] ? (slope == PARTIAL_CENTRE_BLOCK ? 64 : 96) : 0;
            }
        }
        pRows[z][x] = value;
    }
}

void ClassifyRow(s32 y, u8 (*pRows)[kSize])
{
    for (s32 x = 0; x < kSize; x++)
    {
        ClassifyColumn(x, y, pRows);
    }
}
} // namespace

// reG2-3D: the tiles' baked sky and ambient occlusion worked out for one point, so that a car in
// the 3D view stands in the light the ground under it has (turn 1059, port/3D/frame3d.cpp).
namespace
{
// How solid the map is at a point, trilinear between block centres: the bake shader's Solid (kAoBakeFS in
// port/renderer/gl_renderer.cpp), clamped at the volume's edges as its texture is.
f32 SolidAt(f32 x, f32 y, f32 z)
{
    const f32 at[3] = {x - 0.5f, y - 0.5f, z - 0.5f};
    const s32 size[3] = {kSize, kSize, kDepth};
    s32 lo[3], hi[3];
    f32 t[3];
    for (s32 i = 0; i < 3; i++)
    {
        const f32 f = floorf(at[i]);
        t[i] = at[i] - f;
        lo[i] = static_cast<s32>(f);
        hi[i] = lo[i] + 1;
        lo[i] = lo[i] < 0 ? 0 : (lo[i] >= size[i] ? size[i] - 1 : lo[i]);
        hi[i] = hi[i] < 0 ? 0 : (hi[i] >= size[i] ? size[i] - 1 : hi[i]);
    }
    f32 sum = 0.0f;
    for (s32 c = 0; c < 8; c++)
    {
        const s32 cx = (c & 1) ? hi[0] : lo[0], cy = (c & 2) ? hi[1] : lo[1], cz = (c & 4) ? hi[2] : lo[2];
        const f32 w = ((c & 1) ? t[0] : 1.0f - t[0]) * ((c & 2) ? t[1] : 1.0f - t[1]) * ((c & 4) ? t[2] : 1.0f - t[2]);
        sum += w * static_cast<f32>(sCells[cz][cy][cx]);
    }
    return sum / 255.0f;
}

f32 Smoothstep(f32 lo, f32 hi, f32 v)
{
    const f32 t = v <= lo ? 0.0f : (v >= hi ? 1.0f : (v - lo) / (hi - lo));
    return t * t * (3.0f - 2.0f * t);
}

// RayOpen of the bake shader: the product of what is not solid along a ray.
f32 RayOpen(f32 x, f32 y, f32 z, f32 dx, f32 dy, f32 dz)
{
    f32 open = 1.0f;
    f32 t = 0.4f;
    for (s32 s = 0; s < 12; s++)
    {
        open *= 1.0f - Smoothstep(0.35f, 0.65f, SolidAt(x + dx * t, y + dy * t, z + dz * t));
        if (open < 0.01f)
        {
            break;
        }
        t += 0.45f + 0.12f * t;
    }
    return open;
}
} // namespace

// SkyOpen of the bake shader: eight azimuths, three elevation bands.
f32 SkyOpenAt(f32 x, f32 y, f32 z)
{
    if (!sOn)
    {
        return 1.0f;
    }
    f32 sum = 0.0f;
    for (s32 k = 0; k < 8; k++)
    {
        const f32 a = (static_cast<f32>(k) + 0.5f) * 0.78539816f;
        const f32 cx = cosf(a), cy = sinf(a);
        sum += 0.22f * RayOpen(x, y, z, cx * 0.9703f, cy * 0.9703f, 0.2419f);
        sum += 0.50f * RayOpen(x, y, z, cx * 0.6820f, cy * 0.6820f, 0.7314f);
        sum += 0.28f * RayOpen(x, y, z, cx * 0.2756f, cy * 0.2756f, 0.9613f);
    }
    return sum * 0.125f;
}

// Occlusion of the bake shader for the facing up (a ring of half a block, half a block over the point), times the
// strength the renderer darkens with.
f32 UpOcclusionAt(f32 x, f32 y, f32 z)
{
    if (!sOn)
    {
        return 0.0f;
    }
    static const f32 kRing[8][2] = {{0.92388f, 0.38268f},   {0.38268f, 0.92388f},   {-0.38268f, 0.92388f},
                                    {-0.92388f, 0.38268f},  {-0.92388f, -0.38268f}, {-0.38268f, -0.92388f},
                                    {0.38268f, -0.92388f},  {0.92388f, -0.38268f}};
    f32 sum = 0.0f;
    for (s32 k = 0; k < 8; k++)
    {
        sum += SolidAt(x + kRing[k][0] * 0.5f, y + kRing[k][1] * 0.5f, z + 0.5f);
    }
    return sum * 0.125f * kStrength;
}

// reG2-3D: `count` rows of columns from `first` on, classified again; the renderer works out anew what the changed ones
// reach. A block changed by a script had the whole map's volumes worked out for it, and again for every two rows of a
// building.
static void UpdateRows(s32 first, s32 count)
{
    s32 box[4] = {kSize, kSize, -1, -1};
    for (s32 i = 0; i < count; i++)
    {
        const s32 y = (first + i) % kSize;
        ClassifyRow(y, sRow);
        for (s32 z = 0; z < kLevels; z++)
        {
            for (s32 x = 0; memcmp(sCells[z][y], sRow[z], kSize) && x < kSize; x++)
            {
                if (sCells[z][y][x] != sRow[z][x])
                {
                    sCells[z][y][x] = sRow[z][x];
                    box[0] = x < box[0] ? x : box[0];
                    box[1] = y < box[1] ? y : box[1];
                    box[2] = x > box[2] ? x : box[2];
                    box[3] = y > box[3] ? y : box[3];
                }
            }
        }
    }
#if defined(GTA2_PORT_SDL)
    if (box[2] >= 0)
    {
        port_UpdateOcclusion(box[0], box[1], box[2], box[3]);
    }
#endif
}

void BlocksChanged()
{
    if (sOn && gMap_0x370 && gMap_0x370->mpDmap && spBlocks == gMap_0x370->mpDmap->mBlock)
    {
        UpdateRows(0, kSize);
    }
}

void ReadAgain()
{
    spBlocks = NULL;
}

void Update()
{
    if (!PortSettings::AmbientOcclusion())
    {
        // Off: the volume is read again from the map when it is turned back on.
        if (sOn)
        {
            sOn = false;
            spBlocks = NULL;
#if defined(GTA2_PORT_SDL)
            port_SetOcclusion(NULL, 0, 0, 0, 0.0f);
#endif
        }
        return;
    }
    if (!gMap_0x370 || !gMap_0x370->mpDmap || !gMap_0x370->mpDmap->mBlock)
    {
        return;
    }
    bool changed = false;
    if (spBlocks != gMap_0x370->mpDmap->mBlock)
    {
        spBlocks = gMap_0x370->mpDmap->mBlock;
        for (s32 y = 0; y < kSize; y++)
        {
            ClassifyRow(y, sRow);
            for (s32 z = 0; z < kDepth; z++)
            {
                memcpy(sCells[z][y], sRow[z], kSize);
            }
        }
        sNextRow = 0;
        changed = true;
    }
    else
    {
        // reG2-3D: by UpdateRows
        UpdateRows(sNextRow, kRowsPerFrame);
        sNextRow = (sNextRow + kRowsPerFrame) % kSize;
    }
#if defined(GTA2_PORT_SDL)
    if (changed)
    {
        // The renderer knows the map's tiles and the sprites by these arrays when LIGHTING (NOON) flags none of them.
        port_SetGameVerts(gTileVerts, gSpriteVerts, port_ScreenQuadVerts());
        port_SetOcclusion(&sCells[0][0][0], kSize, kSize, kDepth, kStrength);
        sOn = true;
    }
#else
    (void)changed;
#endif
}
} // namespace PortAmbientOcclusion
