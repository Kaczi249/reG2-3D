#include "world3d_bake.hpp"

#include "TextureCache.hpp"

// First, and alone with it: MapRenderer.hpp brings the d3ddll structures, which the renderer's own headers mirror.
#include "MapRenderer.hpp"

#include "Camera.hpp"

#include "world3d_capture.hpp"

#include "block_face.hpp"

// Turn 295: the game's per-face tile shade (MapRenderer::set_shading_lev) — the top-down view's own face colours,
// read here where MapRenderer.hpp is already the first include.
namespace PortPass3D
{
bool FaceShadeGroups(float pGroups[8])
{
    for (int i = 0; i < 8; i++)
    {
        pGroups[i] = 1.0f;
    }
    if (!gpMapRenderer)
    {
        return false;
    }
    pGroups[0] = gpMapRenderer->mColourT1 / 255.0f;          // the -x (left on screen) face
    pGroups[1] = gpMapRenderer->mRightColour / 255.0f;       // the +x face
    pGroups[2] = gpMapRenderer->mColourT2 / 255.0f;          // the +y (bottom on screen) face
    pGroups[3] = gpMapRenderer->mColourT3 / 255.0f;          // the -y (top) face
    pGroups[4] = gpMapRenderer->mDcolour / 255.0f;           // the lid (and the diagonal /mColor faces)
    pGroups[5] = gpMapRenderer->mDiagUpRightColour / 255.0f; // the diagonal up-right face (also a west slope)
    pGroups[6] = gpMapRenderer->mSlopeSouthColour / 255.0f;  // a south slope (also a tri-diagonal down-right face)
    pGroups[7] = gpMapRenderer->mSlopeEastColour / 255.0f;   // an east slope
    return true;
}
} // namespace PortPass3D
#include "gtx_0x106C.hpp"
#include "map_0x370.hpp"
#include "TileAnimManager.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): NEON SIGNS — the baked world's lit tile faces
#include "lights.hpp"

#include <cstdio>
#include <cstring>
#include <map>
#include <algorithm>

namespace PortWorldBake
{
namespace
{
// The resolved tile numbers (the index gTextureCache_15D8->GetTexture takes) whose textures are water right now.
std::vector<u16> sWaterNumbers;

// Fills the renderer's water texture list from the tile table as it is now. Called by the bake and again every frame:
// the game reloads its tile textures when the district/style changes, and a list of STexture pointers captured once
// then points at the old objects — the top-down water flag then misses almost every water tile (the world's own
// batches keep the flag they were built with, so only the 2D view went flat). Returns how many textures are water.
int CollectWaterTextures(bool verbose)
{
    sWaterNumbers.clear();
    if (!gGtx_0x106C || !gTextureCache_15D8)
    {
        return 0;
    }
    PortWorld3D::ClearWaterTextures();
    std::vector<u16> waterIdx;
    for (u32 t = 1; t < block_face::tile_idx_mask + 1; t++)
    {
        if (gGtx_0x106C->IsWaterTile(static_cast<u16>(t)))
        {
            waterIdx.push_back(static_cast<u16>(t));
        }
    }
    // A water tile is usually animated: the block stores the base tile and TileAnimManager remaps it to one of its
    // frame tiles every frame rate, so the texture the map draws changes with the animation. Every frame tile of an
    // animation whose base is water is a water texture too, not only whichever frame happens to show right now.
    int animations = 0;
    if (gTileAnimPool)
    {
        for (TileAnim* pAnim = gTileAnimPool->mPool.GetFirstUsed(); pAnim; pAnim = pAnim->mpNext)
        {
            if (!pAnim->mPtr || !gGtx_0x106C->IsWaterTile(pAnim->mPtr->mBase))
            {
                continue;
            }
            animations++;
            for (int f = 0; f < pAnim->mPtr->mAnimLength; f++)
            {
                const u16 frame = pAnim->mPtr->mTiles[f];
                if (frame)
                {
                    waterIdx.push_back(frame);
                }
            }
        }
    }
    int count = 0;
    for (size_t i = 0; i < waterIdx.size(); i++)
    {
        const u16 tile = static_cast<u16>(gGtx_0x106C->GetTile(waterIdx[i]));
        if (!tile || std::find(sWaterNumbers.begin(), sWaterNumbers.end(), tile) != sWaterNumbers.end())
        {
            continue;
        }
        const STexture* pTex = gTextureCache_15D8->GetTexture(tile);
        if (pTex && pTex->field_14_original_pixel_data_ptr && pTex->field_18_pPaltData)
        {
            PortWorld3D::AddWaterTexture(pTex);
            sWaterNumbers.push_back(tile);
            count++;
            if (verbose)
            {
                fprintf(stderr, "[waterdbg] water tex %p tile %u\n", static_cast<const void*>(pTex), (unsigned)tile);
            }
        }
    }
    if (verbose)
    {
        fprintf(stderr, "[waterdbg] %zu water tiles, %d water animations -> %d frame textures\n", waterIdx.size(),
                animations, count);
    }
    return count;
}
} // namespace
// How far the carriageway sits under the pavement. One cell is a storey, a ped is 0.31 of one, so 0.03 puts the kerb
// at about a knee height in the 3D view without the map's own heights changing by a single unit.
static float sKerbDrop = 0.0f;
static const float kKerbDrop = 0.03f;

float KerbDrop()
{
    return sKerbDrop;
}

bool RoadCell(int x, int y, int level)
{
    if (!gMap_0x370 || x < 0 || y < 0 || x > 255 || y > 255 || level < 0 || level > 7)
    {
        return false;
    }
    const gmp_block_info* pB =
        gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
    if (!pB || pB->mArrows == 0)
    {
        return false;
    }
    // A ramp is a road too, but its top is a slope the game builds out of several quads: lowering those would carve a
    // step into it, so only a flat block is carriageway the kerb can drop.
    const u8 slopeBits = GET_SLOPE_BITS(pB->mSlopeType);
    if (slopeBits != 0 && slopeBits != 0xFC)
    {
        return false;
    }
    // A carriageway that joins a ramp is part of the ramp's run: the ramp's end is drawn at the level's own height,
    // and lowering the flat road beside it opens the 3 cm seam the eye follows straight up the ramp. The same holds
    // for the road at the foot of the ramp, one level down.
    static const int kDx[4] = {-1, 1, 0, 0};
    static const int kDy[4] = {0, 0, -1, 1};
    for (int i = 0; i < 4; i++)
    {
        const int nx = x + kDx[i];
        const int ny = y + kDy[i];
        if (nx < 0 || ny < 0 || nx > 255 || ny > 255)
        {
            continue;
        }
        for (int l = level; l <= level + 1 && l <= 7; l++)
        {
            const gmp_block_info* pN =
                gMap_0x370->GetBlockOrNull(static_cast<u8>(nx), static_cast<u8>(ny), static_cast<u8>(l));
            if (!pN)
            {
                continue;
            }
            const u8 nearbyBits = GET_SLOPE_BITS(pN->mSlopeType);
            if (nearbyBits != 0 && nearbyBits != 0xFC)
            {
                return false;
            }
        }
    }
    return true;
}

// The three bits of a face word in 0xE000 are the tile's own mirror and rotation, the number
// `MapRenderer::TransformTriangleUVs` switches on: bit 0x2000 mirrors the art across u, and the two bits above it
// turn it a quarter turn at a time, clockwise. The game's renderer applies them to the vertex uvs of the tile it
// draws; the faces this bake has to draw itself never went through it, so they were laid flat and every repair of a
// rotated tile showed the right tile the wrong way round. Worked out from the game's seven cases: mirror first,
// then the quarter turns.
void TileUv(int mode, float& u, float& v)
{
    const float kTile = 63.999901f;
    if (mode & 1)
    {
        u = kTile - u;
    }
    for (int turn = 0; turn < (mode >> 1); turn++)
    {
        const float wasU = u;
        u = v;
        v = kTile - wasU;
    }
}

// How the game's own renderer turns a tile's three mode bits into a picture on a face. The bits are not a free
// mirror and rotation: MapRenderer picks an entry of a table that belongs to the side the face is (kLeftSideFlags,
// kRightSideFlags, kTopSideFlags, kBottomSideFlags for a lid), and gbh_DrawTile (DrawTileImpl in
// port/renderer/gbh_api.cpp) applies the entry: a rotation from the 0x60 bits, then the flips (0x08: u, 0x10: v;
// entry 0x40 is a half turn done as both flips). For the same three bits a top face and a bottom face come out
// turned differently (- kTopSideFlags[0] = 0x41, kBottomSideFlags[0] = 0x02), so a repair that only mirrors u for bit
// 0x2000 draws a wall the way the top-down view never does: the stained glass of the church (65,133) was two halves
// of the same window mirrored against each other.
static const u8 kTileFlagsSide[4][8] = {
    {0x23, 0x33, 0x43, 0x53, 0x63, 0x73, 0x03, 0x13}, // left   - MapRenderer::kLeftSideFlags
    {0x64, 0x74, 0x04, 0x14, 0x24, 0x34, 0x44, 0x54}, // right  - MapRenderer::kRightSideFlags
    {0x41, 0x49, 0x61, 0x69, 0x01, 0x09, 0x21, 0x29}, // top    - MapRenderer::kTopSideFlags
    {0x02, 0x0A, 0x22, 0x2A, 0x42, 0x4A, 0x62, 0x6A}, // bottom - MapRenderer::kBottomSideFlags
};
static const u8 kTileFlagsLid[8] = {0x00, 0x08, 0x20, 0x28, 0x40, 0x48, 0x60, 0x68}; // MapRenderer::kLidFlags
// The two tables MapRenderer::DrawDiagonal*Face uses on the slanted quad; the vertex order is the order the
// game projects its corners in, so the same base square and driver transform as a flat wall apply.
static const u8 kTileFlagsDiagLeft[8] = {0x25, 0x35, 0x45, 0x55, 0x65, 0x75, 0x05, 0x15};  // kDiagonalLeftFlags
static const u8 kTileFlagsDiagRight[8] = {0x65, 0x75, 0x05, 0x15, 0x25, 0x35, 0x45, 0x55}; // kDiagonalRightFlags

// The driver's transform over the four corners' uvs (corner order: the game's own for that face).
void ApplyTileFlags(u16 flags, float uv[4][2])
{
    static const u8 kRot[4][4] = {{0, 1, 2, 3}, {3, 0, 1, 2}, {0, 1, 2, 3}, {1, 2, 3, 0}};
    const u8* pRot = kRot[(flags & 0x60) >> 5];
    const u16 drawFlags = (flags & 0x60) == 0x40 ? static_cast<u16>(flags ^ 0x18) : flags;
    const int flip = ((drawFlags & 8) ? 1 : 0) ^ ((drawFlags & 0x10) ? 3 : 0);
    float src[4][2];
    memcpy(src, uv, sizeof(src));
    for (int i = 0; i < 4; i++)
    {
        const int k = pRot[i ^ flip];
        uv[i][0] = src[k][0];
        uv[i][1] = src[k][1];
    }
}

// The uv of the four corners of a face as the game draws it: the word's mode bits select the side's table entry and
// the driver's transform turns the plain 0.5..63.5 square. side: 0 left, 1 right, 2 top, 3 bottom, 4 lid.
void TileFaceUv(int side, u16 word, float uv[4][2])
{
    static const float kBase[4][2] = {{0.5f, 0.5f}, {63.5f, 0.5f}, {63.5f, 63.5f}, {0.5f, 63.5f}};
    memcpy(uv, kBase, sizeof(kBase));
    const u16 mode = static_cast<u16>((word >> 13) & 7);
    u16 flags = side < 4 ? kTileFlagsSide[side][mode] : kTileFlagsLid[mode];
    if ((word & block_face::flat) != 0)
    {
        flags = static_cast<u16>(flags | 0x80);
    }
    ApplyTileFlags(flags, uv);
}

// The game's own UV mapping for a partial block face: MapRenderer::SetUVCorners turns the side table entry into
// a corner and two edge vectors, and Set_UV samples a sub-rectangle of that square by fractional coordinates.
// A partial block's wall is only part of the cell side (three eighths, five eighths, or a quarter), so its art has
// to be cropped in exactly the same way; a full square stretched over the piece shows the wrong part of the tile.
struct PartialUvBasis
{
    float mCorner[2];
    float mEdge01[2];
    float mEdge03[2];
};

void PartialUvBasisFor(u16 flags, PartialUvBasis& basis)
{
    const float kMax = 63.999901f;
    float corner[4][2];
    switch (flags & 0x60)
    {
        case 0x20:
            corner[0][0] = 0.0f;    corner[0][1] = kMax;
            corner[1][0] = 0.0f;    corner[1][1] = 0.0f;
            corner[2][0] = kMax;    corner[2][1] = 0.0f;
            corner[3][0] = kMax;    corner[3][1] = kMax;
            break;
        case 0x60:
            corner[0][0] = kMax;    corner[0][1] = 0.0f;
            corner[1][0] = kMax;    corner[1][1] = kMax;
            corner[2][0] = 0.0f;    corner[2][1] = kMax;
            corner[3][0] = 0.0f;    corner[3][1] = 0.0f;
            break;
        case 0x40:
            flags = static_cast<u16>(flags ^ 0x18);
            // fallthrough
        default:
            corner[0][0] = 0.0f;    corner[0][1] = 0.0f;
            corner[1][0] = kMax;    corner[1][1] = 0.0f;
            corner[2][0] = kMax;    corner[2][1] = kMax;
            corner[3][0] = 0.0f;    corner[3][1] = kMax;
            break;
    }
    if ((flags & 0x8) != 0)
    {
        for (int a = 0; a < 2; a++)
        {
            const float tmp = corner[0][a]; corner[0][a] = corner[1][a]; corner[1][a] = tmp;
            const float tmp2 = corner[3][a]; corner[3][a] = corner[2][a]; corner[2][a] = tmp2;
        }
    }
    if ((flags & 0x10) != 0)
    {
        for (int a = 0; a < 2; a++)
        {
            const float tmp = corner[0][a]; corner[0][a] = corner[3][a]; corner[3][a] = tmp;
            const float tmp2 = corner[1][a]; corner[1][a] = corner[2][a]; corner[2][a] = tmp2;
        }
    }
    basis.mCorner[0] = corner[0][0];
    basis.mCorner[1] = corner[0][1];
    basis.mEdge01[0] = corner[1][0] - corner[0][0];
    basis.mEdge01[1] = corner[1][1] - corner[0][1];
    basis.mEdge03[0] = corner[3][0] - corner[0][0];
    basis.mEdge03[1] = corner[3][1] - corner[0][1];
}

// The footprint of the nine partial block shapes, from MapRenderer::DrawPartialBlock*: x/y ranges inside the cell.
bool PartialShapeBounds(u8 shapeBits, float& x0, float& x1, float& y0, float& y1)
{
    const float e = 0.375f, f = 0.625f, o = 1.0f;
    switch (shapeBits)
    {
        case 0xD4: x0 = 0.0f; x1 = e; y0 = 0.0f; y1 = o; return true;    // left
        case 0xD8: x0 = f; x1 = o; y0 = 0.0f; y1 = o; return true;       // right
        case 0xDC: x0 = 0.0f; x1 = o; y0 = 0.0f; y1 = e; return true;    // top
        case 0xE0: x0 = 0.0f; x1 = o; y0 = f; y1 = o; return true;       // bottom
        case 0xE4: x0 = 0.0f; x1 = e; y0 = 0.0f; y1 = e; return true;    // top-left
        case 0xE8: x0 = f; x1 = o; y0 = 0.0f; y1 = e; return true;       // top-right
        case 0xEC: x0 = f; x1 = o; y0 = f; y1 = o; return true;          // bottom-right
        case 0xF0: x0 = 0.0f; x1 = e; y0 = f; y1 = o; return true;       // bottom-left
        case 0xF4: x0 = e; x1 = f; y0 = e; y1 = f; return true;          // centre
        default: return false;
    }
}

// The vertical sides MapRenderer::DrawDiagonalWall* draws for the four diagonal wall shapes: up-left keeps its
// right and bottom sides, up-right its left and bottom, down-left its right and top, down-right its left and top.
// The diagonal's own word is the slanted face: left for the up-left/down-left shapes, right for the other two.
bool DiagonalWallSideFace(u8 shapeBits, int face)
{
    switch (shapeBits)
    {
        case DIAGONAL_WALL_UP_LEFT: return face == 1 || face == 3;
        case DIAGONAL_WALL_UP_RIGHT: return face == 0 || face == 3;
        case DIAGONAL_WALL_DOWN_LEFT: return face == 1 || face == 2;
        case DIAGONAL_WALL_DOWN_RIGHT: return face == 0 || face == 2;
        default: return false;
    }
}

bool Bake()
{
    sKerbDrop = 0.0f;
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the baked NEON SIGNS are collected again with this bake (cleared in
    // PortWorld3D::BeginCapture).
    if (!gpMapRenderer || !gMap_0x370)
    {
        return false;
    }
    // REG2_3D_MAPOBJS=1: the map's own object list — how many, of which type, and where the first few of each stand.
    // Trees and bushes are placed by the level and not by the script, so this is the only complete list of them.
    if (getenv("REG2_3D_MAPOBJS"))
    {
        static int sTypeCount[256];
        memset(sTypeCount, 0, sizeof(sTypeCount));
        const int count = gMap_0x370->mMapObjectCount;
        for (int i = 0; i < count; i++)
        {
            const gmp_map_object& object = gMap_0x370->mpMapObjects[i];
            sTypeCount[object.mObjectType & 0xFF]++;
        }
        int types = 0;
        for (int t = 0; t < 256; t++)
        {
            if (sTypeCount[t])
            {
                types++;
                fprintf(stderr, "[mapobjs] type %d: %d placed\n", t, sTypeCount[t]);
            }
        }
        fprintf(stderr, "[mapobjs] %d objects of %d types\n", count, types);
        // The map object definitions themselves — the list a tree or a bench has to be identified in. `mModel` is the
        // sprite index in the map_obj set the first frame of that object lives at, `mSprites` how many frames it has.
        if (gGtx_0x106C)
        {
            s16 spriteBase = 0;
            for (u16 i = 0; i < gGtx_0x106C->mMapObjectInfoLen; i++)
            {
                const object_info* pInfo = gGtx_0x106C->get_map_object_info(i);
                if (!pInfo)
                {
                    break;
                }
                float width = 0.0f, height = 0.0f;
                if (gTextureCache_15D8 && pInfo->mSprites)
                {
                    const STexture* pTex = gTextureCache_15D8->GetSpriteTexture(
                        sprite_types_enum::map_obj_5, static_cast<s32>(spriteBase), palette_types_enum::sprites_2, 0);
                    if (pTex && pTex->field_E_width > 0 && pTex->field_10_height > 0)
                    {
                        // The sprite's pixel size over the tile size is what the game turns into cell dimensions.
                        width = static_cast<float>(pTex->field_E_width) / 64.0f;
                        height = static_cast<float>(pTex->field_10_height) / 64.0f;
                    }
                }
                fprintf(stderr, "[mapobjinfo] %u: sprite %d, %d frames, %.2f x %.2f cells\n", i, static_cast<int>(spriteBase),
                        static_cast<int>(pInfo->mSprites), width, height);
                spriteBase += pInfo->mSprites;
            }
        }
    }
    // REG2_3D_OPENSTEP=<n>: the cells a top-down audit can compare. A picture taken from straight above a character
    // standing indoors shows the roof, while the game's own view of the same spot shows the room — so the audit
    // needs cells with ground at level 1 and nothing above it. Printed as "x y" pairs, one per line.
    if (const char* pStepText = getenv("REG2_3D_OPENSTEP"))
    {
        const int step = atoi(pStepText) > 0 ? atoi(pStepText) : 32;
        int open = 0;
        for (int y = step / 2; y < 256; y += step)
        {
            for (int x = step / 2; x < 256; x += step)
            {
                const gmp_block_info* pGround =
                    gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), 1);
                if (!pGround || (pGround->mLid & block_face::tile_idx_mask) == 0)
                {
                    continue;
                }
                bool roofed = false;
                for (u32 level = 2; level < 8 && !roofed; level++)
                {
                    const gmp_block_info* pUp =
                        gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                    roofed = pUp &&
                             (pUp->mLid || pUp->mLeft || pUp->mRight || pUp->mTop || pUp->mBottom);
                }
                if (!roofed)
                {
                    fprintf(stderr, "[opencell] %d %d\n", x, y);
                    open++;
                }
            }
        }
        fprintf(stderr, "[opencell] %d open cells of a %d step\n", open, step);
    }
    // REG2_3D_BLOCKDUMP=<csv>: every map block that carries anything, for offline analysis of the level data
    // (bridges over roads, ramps, blocks with no tile). The same block table the bake walks, written once per map.
    if (const char* pBlockDump = getenv("REG2_3D_BLOCKDUMP"))
    {
        if (*pBlockDump)
        {
            FILE* pFile = fopen(pBlockDump, "w");
            if (pFile)
            {
                fprintf(pFile, "x,y,level,lid,left,right,top,bottom,arrows,slope\n");
                int rows = 0;
                for (s32 y = 0; y < 256; y++)
                {
                    for (s32 x = 0; x < 256; x++)
                    {
                        for (u32 level = 0; level < 8; level++)
                        {
                            const gmp_block_info* pB = gMap_0x370->GetBlockOrNull(static_cast<u8>(x),
                                                                                  static_cast<u8>(y),
                                                                                  static_cast<u8>(level));
                            if (!pB ||
                                !(pB->mLid | pB->mLeft | pB->mRight | pB->mTop | pB->mBottom | pB->mArrows |
                                  pB->mSlopeType))
                            {
                                continue;
                            }
                            fprintf(pFile, "%d,%d,%u,%04x,%04x,%04x,%04x,%04x,%02x,%02x\n", x, y, level, pB->mLid,
                                    pB->mLeft, pB->mRight, pB->mTop, pB->mBottom, pB->mArrows, pB->mSlopeType);
                            rows++;
                        }
                    }
                }
                fclose(pFile);
                fprintf(stderr, "[render3d] block dump: %d blocks to %s\n", rows, pBlockDump);
            }
        }
    }
    // REG2_3D_MAPDBG=x0,y0,x1,y1: the blocks of a patch of the map, level by level. The 3D view and the map data
    // disagree only in ways a screenshot cannot settle, so the agent gets the data itself.
    if (const char* pMapDbg = getenv("REG2_3D_MAPDBG"))
    {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (sscanf(pMapDbg, "%d,%d,%d,%d", &x0, &y0, &x1, &y1) == 4)
        {
            for (int level = 0; level < 8; level++)
            {
                for (int y = y0; y <= y1; y++)
                {
                    for (int x = x0; x <= x1; x++)
                    {
                        const gmp_block_info* pB = gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y),
                                                                             static_cast<u8>(level));
                        if (!pB)
                        {
                            fprintf(stderr, "[mapdbg] %d,%d level %d: no block\n", x, y, level);
                            continue;
                        }
                        fprintf(stderr,
                                "[mapdbg] %d,%d level %d: lid %04x L %04x R %04x T %04x B %04x slope %02x arrows %02x\n", x,
                                y, level, pB->mLid, pB->mLeft, pB->mRight, pB->mTop, pB->mBottom, pB->mSlopeType,
                                pB->mArrows);
                    }
                }
            }
        }
    }
    // REG2_3D_GROUNDDBG=x0,y0,x1,y1: the ground the game's own query gives at each cell's centre, with the block it
    // came from and that block's slope table entry. The 3D bake reads the same blocks, so a height that disagrees
    // with the collision is settled here rather than by looking at a screenshot.
    if (const char* pGroundDbg = getenv("REG2_3D_GROUNDDBG"))
    {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (sscanf(pGroundDbg, "%d,%d,%d,%d", &x0, &y0, &x1, &y1) == 4)
        {
            for (int y = y0; y <= y1; y++)
            {
                for (int x = x0; x <= x1; x++)
                {
                    int highest = -1;
                    const gmp_block_info* pTop = NULL;
                    for (int level = 7; level >= 0 && !pTop; level--)
                    {
                        const gmp_block_info* pB =
                            gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                        if (pB)
                        {
                            pTop = pB;
                            highest = level;
                        }
                    }
                    const Fix16 gz = gMap_0x370->FindGroundZForCoord(Fix16(static_cast<float>(x) + 0.5f),
                                                                     Fix16(static_cast<float>(y) + 0.5f));
                    fprintf(stderr, "[grounddbg] %d,%d: highest %d ground %.2f", x, y, highest, gz.ToFloat());
                    if (pTop)
                    {
                        const gmp_map_slope& slope = gGmpSlopes[GET_SLOPE_IDX(pTop->mSlopeType)];
                        fprintf(stderr, " slope %02x (bits %02x idx %d dir %d size %d level %d z %.2f..%.2f) lid %04x",
                                pTop->mSlopeType, GET_SLOPE_BITS(pTop->mSlopeType), GET_SLOPE_IDX(pTop->mSlopeType),
                                slope.mGradientDirection, slope.mGradientSize, slope.mGradientLevel,
                                slope.mZposLower.ToFloat(), slope.mZposHigher.ToFloat(), pTop->mLid);
                    }
                    fprintf(stderr, "\n");
                }
            }
        }
    }
    const u32 savedZ = gZCoord;
    // The geometry check: a block that carries a lid must give at least one triangle. A lidded cell without geometry
    // would be a hole in the level that no amount of texture work could fill, and the count says whether the bake is
    // complete at all. The first few offenders are named, so a hole can be looked at instead of guessed about.
    // The solid cells go to the renderer as a bit grid, so the draw can walk a sight line without the game's headers.
    static unsigned char sSolidBits[256 * 256 * 8 / 8];
    memset(sSolidBits, 0, sizeof(sSolidBits));
    // The cells that block the player but have nothing drawn in them; the debug view draws them as boxes.
    static unsigned char sHoleBits[256 * 256 * 8 / 8];
    memset(sHoleBits, 0, sizeof(sHoleBits));
    int lidded = 0;
    int liddedWithoutGeometry = 0;
    int blanksWithoutGeometry = 0;
    int exempt = 0;
    int repairedFaces = 0;
    int repairedCells = 0;
    int repairedWalls = 0;
    int repairedLids = 0;
    int liddedFlat = 0;
    int liddedSloped = 0;
    int liddedFlatMissing = 0;
    int wallsOnSloped = 0;
    int wallsNoTile = 0;
    int lidsNoTile = 0;
    int wallsBorrowed = 0;
    int lidsBorrowed = 0;
    int lidsCeiling = 0;
    int lidsCeilingBorrowed = 0;
    int undersides = 0;
    // Collision walls the map leaves without art: a side word with the wall or bullet-wall bit and tile 0 is
    // invisible in the original top-down view (MapRenderer::draw_triangle skips texture_idx 0) and the player can
    // still walk or shoot into it; in 3D it is a black hole. The repair below dresses those faces and never writes
    // anything back to the map. REG2_3D_COLLISIONWALLS=0 turns the repair off (A/B switch; default on).
    static const bool sCollisionWallFill = []() -> bool {
        const char* pValue = getenv("REG2_3D_COLLISIONWALLS");
        return pValue == NULL || atoi(pValue) != 0;
    }();
    const auto faceCollides = [](u16 word) -> bool {
        return (word & (block_face::wall | block_face::bullet_wall)) != 0 && (word & block_face::flat) == 0;
    };
    // Turn 612: a face with a tile of its own and no collision bit (a decoration, a `flat` panel) is drawn by the
    // top-down view from the side its camera faces; the bake never rebuilt it, so the 3D camera looking from the
    // other side saw through the wall. Rebuild those too, in the map's own tile and mode, on flat blocks with an
    // open neighbour. REG2_3D_DECOWALLS=0 turns it off (A/B switch; default on).
    static const bool sDecoWalls = []() -> bool {
        const char* pValue = getenv("REG2_3D_DECOWALLS");
        return pValue == NULL || atoi(pValue) != 0;
    }();
    int decoWallsFilled = 0;
    // Turn 615: the same rebuild for a face whose tile is cut-out object art (a bridge railing, a fence, a sign, a
    // lamp) — the top-down view draws those too, and the bake used to leave them out of the 3D mesh altogether
    // (the audit's `deco skip-object` rows: bil 6 142, ste 4 516 uncovered faces). Drawn as a cut-out quad with the
    // renderer's own alpha test, the way the game draws them. REG2_3D_DECOOBJECTS=0 turns this part off (A/B).
    static const bool sDecoObjects = []() -> bool {
        const char* pValue = getenv("REG2_3D_DECOOBJECTS");
        return pValue == NULL || atoi(pValue) != 0;
    }();
    int decoObjectFaces = 0;
    // REG2_3D_FACEDUMP=<csv>: the bake's verdict for every side of every flat block, so a cell-by-cell audit
    // (tools/audit/audit_map_cells.py) can tell a face skipped on purpose (a solid neighbour, object art, a shape's
    // own geometry) from one that should be in the mesh and is not. One row per side, written as the loop leaves it.
    static FILE* sFaceDump = NULL;
    static bool sFaceDumpTried = false;
    if (!sFaceDumpTried)
    {
        sFaceDumpTried = true;
        if (const char* pFacePath = getenv("REG2_3D_FACEDUMP"))
        {
            if (*pFacePath && (sFaceDump = fopen(pFacePath, "w")) != NULL)
            {
                setvbuf(sFaceDump, NULL, _IOLBF, 0);
                fprintf(sFaceDump, "x,y,level,side,word,slope,neighbour_lid,decision\n");
            }
        }
    }
    int collisionWallsFilled = 0;
    int collisionWallsSameBlock = 0;
    int collisionWallsNeighbour = 0;
    int collisionWallsFallback = 0;
    // Turn 561: the bake's added walls are faceCollides(word) && tile 0 only. Every other patch this bake used
    // to invent (facade gaps, undersides, hole boxes, per-cell paving, fallback floor) is a diagnostic opt-in, off
    // by default; REG2_3D_NOGAP=1 / REG2_3D_NOPAVECELLS=1 still force their patch off.
    const auto envOn = [](const char* pName) -> bool {
        const char* pValue = getenv(pName);
        return pValue != NULL && *pValue != '\0' && atoi(pValue) != 0;
    };
    const bool sGapFill = envOn("REG2_3D_GAPFILL") && getenv("REG2_3D_NOGAP") == NULL;
    const bool sHoleDress = envOn("REG2_3D_HOLEDRESS");
    const bool sUnderSides = envOn("REG2_3D_UNDERSIDES");
    const bool sPaveCells = envOn("REG2_3D_PAVECELLS") && getenv("REG2_3D_NOPAVECELLS") == NULL;
    const bool sFallbackFloor = envOn("REG2_3D_FALLBACKFLOOR");
    // Turn 562: a carriageway over a passage is a lid-only block (a road plane at z1 with no block volume under
    // it); the 3D camera looking up sees its cut-out lid from below or straight through the cell. Give such a
    // road plane a slab: a side skirt on every open edge and an underside a little below z1, with the passage
    // underneath left clear. REG2_3D_ROADSLAB=0 turns it off (default on).
    const bool sRoadSlab = getenv("REG2_3D_ROADSLAB") == NULL || atoi(getenv("REG2_3D_ROADSLAB")) != 0;
    // Turn 618: a cut-out lid standing on a cell that says "slope in the block above" (slope 0xFC) is the map's
    // grating deck — the truss bridges' approaches (bil's tile 245 ramps at 79..87,63 level 3). The car drives on
    // the grating and the map paints nothing under it, so from the street the sky showed through the holes and
    // through the truss above it. Each of these cells gets an opaque underside at its own bottom, in the deck's
    // material. REG2_3D_GRATEDECKS=0 turns it off (default on).
    const bool sGrateDecks = getenv("REG2_3D_GRATEDECKS") == NULL || atoi(getenv("REG2_3D_GRATEDECKS")) != 0;
    int grateDeckCells = 0;
    int grateDeckUndersides = 0;
    int roadSlabCandidates = 0;
    int roadSlabWallCells = 0;
    int roadSlabCells = 0;
    int roadSlabUndersides = 0;
    int roadSlabSkirts = 0;
    int roadSlabTriangles = 0;
    // A tile word to the texture it names, with the same validity test the repair uses below.
    const auto resolveTile = [](u16 word) -> const STexture* {
        if (!gGtx_0x106C || !gTextureCache_15D8)
        {
            return NULL;
        }
        const u16 tile = static_cast<u16>(gGtx_0x106C->GetTile(word & block_face::tile_idx_mask));
        const STexture* pTile = tile ? gTextureCache_15D8->GetTexture(tile) : NULL;
        if (!pTile || !pTile->field_14_original_pixel_data_ptr || !pTile->field_18_pPaltData ||
            pTile->field_E_width <= 0 || pTile->field_10_height <= 0)
        {
            return NULL;
        }
        return pTile;
    };
    // REG2_3D_TILESHOT=<tile[,tile...]>: the tile art itself as PPM files next to the map data, so "why does this
    // tile look cut" is answered from the picture rather than from a screenshot.
    if (const char* pTiles = getenv("REG2_3D_TILESHOT"))
    {
        if (gGtx_0x106C && gTextureCache_15D8)
        {
            for (const char* p = pTiles; p && *p;)
            {
                const int number = atoi(p);
                while (*p && *p != ',')
                {
                    p++;
                }
                if (*p == ',')
                {
                    p++;
                }
                const u16 tileIdx = static_cast<u16>(gGtx_0x106C->GetTile(static_cast<u16>(number)));
                const STexture* pTile = tileIdx ? gTextureCache_15D8->GetTexture(tileIdx) : NULL;
                if (!pTile || !pTile->field_14_original_pixel_data_ptr || !pTile->field_18_pPaltData)
                {
                    continue;
                }
                // PalEntry: u16 m565[512], u32 mRgba[2][256], then the game's own u32 mRaw[256] (0x00RRGGBB).
                const u32* pPal = reinterpret_cast<const u32*>(pTile->field_18_pPaltData) + (512 / 2) + 512;
                char name[128];
                snprintf(name, sizeof(name), "tile_%03d.ppm", number);
                if (FILE* pFile = fopen(name, "wb"))
                {
                    const int w = pTile->field_E_width;
                    const int h = pTile->field_10_height;
                    fprintf(pFile, "P6\n%d %d\n255\n", w, h);
                    int transparent = 0;
                    for (int y = 0; y < h; y++)
                    {
                        const u8* pSrc = pTile->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
                        for (int x = 0; x < w; x++)
                        {
                            const unsigned int c = pPal[pSrc[x]];
                            if (pSrc[x] == 0)
                            {
                                transparent++;
                            }
                            const unsigned char rgb[3] = {static_cast<unsigned char>((c >> 16) & 0xFF),
                                                          static_cast<unsigned char>((c >> 8) & 0xFF),
                                                          static_cast<unsigned char>(c & 0xFF)};
                            fwrite(rgb, 1, 3, pFile);
                        }
                    }
                    fclose(pFile);
                    fprintf(stderr, "[render3d] tile %d: %dx%d, %d pixels of palette index 0 -> %s\n", number, w, h,
                            transparent, name);
                }
            }
        }
    }
    // REG2_3D_TILEATLAS=<file.rgba>: the whole tile set as one 2048x2048 RGBA image (32 columns of 64x64 tiles, tile
    // number t at column t % 32, row t / 32), palette index 0 transparent. The map editor (tools/editor3d) opens the
    // map's data without the game and needs every tile the faces can name as one picture.
    if (const char* pAtlas = getenv("REG2_3D_TILEATLAS"))
    {
        if (gGtx_0x106C && gTextureCache_15D8)
        {
            const int kTilePx = 64, kCols = 32;
            const int atlasW = kCols * kTilePx, atlasH = kCols * kTilePx;
            std::vector<unsigned char> pixels(static_cast<size_t>(atlasW) * atlasH * 4, 0);
            int atlased = 0;
            for (u32 t = 1; t < block_face::tile_idx_mask + 1; t++)
            {
                const u16 tileIdx = static_cast<u16>(gGtx_0x106C->GetTile(static_cast<u16>(t)));
                const STexture* pTile = tileIdx ? gTextureCache_15D8->GetTexture(tileIdx) : NULL;
                if (!pTile || !pTile->field_14_original_pixel_data_ptr || !pTile->field_18_pPaltData ||
                    pTile->field_E_width <= 0 || pTile->field_10_height <= 0)
                {
                    continue;
                }
                const u32* pPal = reinterpret_cast<const u32*>(pTile->field_18_pPaltData) + (512 / 2) + 512;
                const int tx = static_cast<int>(t % kCols) * kTilePx;
                const int ty = static_cast<int>(t / kCols) * kTilePx;
                for (int py = 0; py < pTile->field_10_height && py < kTilePx; py++)
                {
                    const u8* pSrc = pTile->field_14_original_pixel_data_ptr + static_cast<size_t>(py) * 256;
                    for (int px = 0; px < pTile->field_E_width && px < kTilePx; px++)
                    {
                        if (pSrc[px] == 0)
                        {
                            continue;  // palette index 0 is the game's own colour key
                        }
                        const unsigned int c = pPal[pSrc[px]];
                        unsigned char* pDst = &pixels[(static_cast<size_t>(ty + py) * atlasW + tx + px) * 4];
                        pDst[0] = static_cast<unsigned char>((c >> 16) & 0xFF);
                        pDst[1] = static_cast<unsigned char>((c >> 8) & 0xFF);
                        pDst[2] = static_cast<unsigned char>(c & 0xFF);
                        pDst[3] = 0xFF;
                    }
                }
                atlased++;
            }
            if (FILE* pFile = fopen(pAtlas, "wb"))
            {
                fwrite(pixels.data(), 1, pixels.size(), pFile);
                fclose(pFile);
                fprintf(stderr, "[render3d] tile atlas: %dx%d, %d tiles -> %s\n", atlasW, atlasH, atlased, pAtlas);
            }
        }
    }
    // Every tile number the map can name, so a texture the pick reports comes back as the number the map data and
    // the tile dumps use. The district's tile remapping is the game's own (Gtx::GetTile), so this is exactly the
    // table the faces were resolved through.    if (gGtx_0x106C && gTextureCache_15D8)
    {
        int numbered = 0;
        for (u32 t = 1; t < block_face::tile_idx_mask + 1; t++)
        {
            const u16 tile = static_cast<u16>(gGtx_0x106C->GetTile(static_cast<u16>(t)));
            const STexture* pTile = tile ? gTextureCache_15D8->GetTexture(tile) : NULL;
            if (pTile)
            {
                PortWorld3D::RegisterTileNumber(pTile, static_cast<int>(t));
                numbered++;
            }
        }
        fprintf(stderr, "[render3d] tile numbers: %d of %d resolve to a texture\n", numbered,
                static_cast<int>(block_face::tile_idx_mask));
    }
    // A tile the game draws with a colour key — a fence, a lamp post, scaffolding, a sign — has palette index 0 in the
    // pixels it does not cover, and that index is the only one with no alpha (the renderer's palette copy). The game's
    // own capture flags those tiles, and a face this bake builds itself has to carry the same flag: a repaired wall or
    // a closed gap drawn without it turns the transparent part of the art into a solid slab of its background colour,
    // which is what a black rectangle in front of a fence looks like.
    // Per-bake caches: the keys are the level's STexture objects, and the game reloads the tile set when the district
    // or style changes, freeing the old textures and allocating the new ones at the same addresses. A cache kept in a
    // static map would then answer for the previous district's art (a bil tree tile pointing at a ste roof tile).
    std::map<const STexture*, bool> sCutOut;
    int sCutOutFaces = 0;
    const auto tileCutOut = [&sCutOut, &sCutOutFaces](const void* pKey) -> bool {
        const STexture* pTile = static_cast<const STexture*>(pKey);
        if (!pTile || !pTile->field_14_original_pixel_data_ptr)
        {
            return false;
        }
        std::map<const STexture*, bool>::const_iterator it = sCutOut.find(pTile);
        if (it != sCutOut.end())
        {
            return it->second;
        }
        bool cut = false;
        const int width = pTile->field_E_width;
        const int height = pTile->field_10_height;
        for (int y = 0; y < height && !cut; y++)
        {
            // A tile page is 256 pixels wide whatever the tile's own width.
            const u8* pSrc = pTile->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
            for (int x = 0; x < width; x++)
            {
                if (pSrc[x] == 0)
                {
                    cut = true;
                    break;
                }
            }
        }
        sCutOut[pTile] = cut;
        if (cut)
        {
            sCutOutFaces++;
        }
        return cut;
    };
    // A tile that is a picture of an object — a hanging lamp, an awning, a street sign, a ladder — is cut out and
    // mostly a hole. It is decoration, not mass: the top-down view can treat it as an ordinary lid or panel because
    // nothing is ever seen behind it, but in 3D a wall behind it is still visible and the cell it sits on is not
    // part of the building. Everything that asks "is this cell solid" or "is there a wall here" has to say no.
    std::map<const STexture*, bool> sObjectArt;
    const auto tileIsObject = [&tileCutOut, &sObjectArt](const void* pKey) -> bool {
        const STexture* pTile = static_cast<const STexture*>(pKey);
        if (!pTile || !pTile->field_14_original_pixel_data_ptr || !tileCutOut(pKey))
        {
            return false;
        }
        std::map<const STexture*, bool>::const_iterator it = sObjectArt.find(pTile);
        if (it != sObjectArt.end())
        {
            return it->second;
        }
        int opaque = 0;
        int total = 0;
        const int width = pTile->field_E_width;
        const int height = pTile->field_10_height;
        for (int y = 0; y < height; y++)
        {
            const u8* pSrc = pTile->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
            for (int x = 0; x < width; x++)
            {
                total++;
                if (pSrc[x] != 0)
                {
                    opaque++;
                }
            }
        }
        // A truss or balcony rail can be mostly dark solid pixels with a fifth of the tile cut away; the cell
        // is still decoration, not mass, and must not hide the facade wall behind it.
        const bool object = total > 0 && opaque * 5 < total * 4;
        sObjectArt[pTile] = object;
        return object;
    };
    // A tree the map paints as a cut-out lid tile: olive-green branch art on a mostly transparent tile, laid at a level
    // above the ground. The original top-down view reads that picture as the tree's crown; in 3D a flat cut-out (or
    // one stood up on a neighbouring wall) reads as a levitating clump of branches. Those cells are dropped from the
    // world geometry here and handed to the renderer as tree models standing on the ground under them — the 2D view
    // keeps its own tile. The palette is the same one the tile dump reads: mRaw at the end of PalEntry.
    std::map<const STexture*, bool> sFoliageArt;
    const auto tileIsFoliage = [&tileCutOut, &sFoliageArt](const void* pKey) -> bool {
        const STexture* pTile = static_cast<const STexture*>(pKey);
        if (!pTile || !pTile->field_14_original_pixel_data_ptr || !pTile->field_18_pPaltData || !tileCutOut(pKey))
        {
            return false;
        }
        std::map<const STexture*, bool>::const_iterator it = sFoliageArt.find(pTile);
        if (it != sFoliageArt.end())
        {
            return it->second;
        }
        const u32* pPal = reinterpret_cast<const u32*>(pTile->field_18_pPaltData) + (512 / 2) + 512;
        const int width = pTile->field_E_width;
        const int height = pTile->field_10_height;
        int total = 0, opaque = 0;
        double sumR = 0.0, sumG = 0.0, sumB = 0.0;
        for (int y = 0; y < height; y++)
        {
            const u8* pSrc = pTile->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
            for (int x = 0; x < width; x++)
            {
                total++;
                if (pSrc[x] == 0)
                {
                    continue;
                }
                opaque++;
                const u32 c = pPal[pSrc[x]];
                sumR += static_cast<double>((c >> 16) & 0xFF);
                sumG += static_cast<double>((c >> 8) & 0xFF);
                sumB += static_cast<double>(c & 0xFF);
            }
        }
        bool foliage = false;
        // A canopy fills a good part of its cut-out tile (the tree tiles are about 28 % opaque). A green roof trim
        // (ste tiles 335-337, under 10 % opaque) is cut out too and averages the same dark olive, but it is a strip,
        // not a tree: requiring a fifth of the tile keeps it out.
        if (opaque > 0 && total > 0 && opaque * 5 >= total && opaque * 2 < total)
        {
            const double r = sumR / opaque, g = sumG / opaque, b = sumB / opaque;
            // Dark olive green: brighter than a black grille, greener than wood or a pipe (which are grey/tan), and
            // not the flat saturated green of a painted awning or a neon sign (bil tile 404: g - b = 70, b = 8).
            foliage = (r + g + b) / 3.0 < 60.0 && g >= r && g - b >= 15.0 && g - b <= 40.0 && g - r <= 15.0;
        }
        sFoliageArt[pTile] = foliage;
        return foliage;
    };
    // REG2_3D_FOLIAGEDBG=1: every map tile the foliage rule accepts, with its opaque coverage and mean palette
    // colour, so a district's tree tiles can be checked against the tile art itself.
    if (getenv("REG2_3D_FOLIAGEDBG") && gGtx_0x106C && gTextureCache_15D8)
    {
        for (u32 t = 1; t < block_face::tile_idx_mask + 1; t++)
        {
            const u16 tile = static_cast<u16>(gGtx_0x106C->GetTile(static_cast<u16>(t)));
            const STexture* pTile = tile ? gTextureCache_15D8->GetTexture(tile) : NULL;
            if (pTile && pTile->field_14_original_pixel_data_ptr && pTile->field_18_pPaltData && tileCutOut(pTile) &&
                tileIsFoliage(pTile))
            {
                const u32* pPal = reinterpret_cast<const u32*>(pTile->field_18_pPaltData) + (512 / 2) + 512;
                int total = 0, opaque = 0;
                double sumR = 0.0, sumG = 0.0, sumB = 0.0;
                for (int y = 0; y < pTile->field_10_height; y++)
                {
                    const u8* pSrc = pTile->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
                    for (int x = 0; x < pTile->field_E_width; x++)
                    {
                        total++;
                        if (pSrc[x] == 0) continue;
                        opaque++;
                        const u32 c = pPal[pSrc[x]];
                        sumR += static_cast<double>((c >> 16) & 0xFF);
                        sumG += static_cast<double>((c >> 8) & 0xFF);
                        sumB += static_cast<double>(c & 0xFF);
                    }
                }
                fprintf(stderr, "[render3d] foliage tile %u: %d/%d opaque, rgb %.1f %.1f %.1f\n",
                        static_cast<unsigned>(t), opaque, total, sumR / opaque, sumG / opaque, sumB / opaque);
            }
        }
    }
    const auto faceTexture = [](u16 face) -> const STexture* {
        if (!gGtx_0x106C || !gTextureCache_15D8)
        {
            return NULL;
        }
        const u16 tile = static_cast<u16>(gGtx_0x106C->GetTile(face & block_face::tile_idx_mask));
        const STexture* pTile = tile ? gTextureCache_15D8->GetTexture(tile) : NULL;
        if (!pTile || !pTile->field_14_original_pixel_data_ptr || !pTile->field_18_pPaltData ||
            pTile->field_E_width <= 0 || pTile->field_10_height <= 0)
        {
            return NULL;
        }
        return pTile;
    };
    // A tree the map builds as a small volume of blocks: a 2x2 footprint of flat canopy lids carrying foliage art
    // and, at the level above, sloped blocks whose side walls carry the same cut-out foliage picture (the map's way
    // of giving a tree a rounded crown). Any block touching that art belongs to the tree and is replaced as a whole.
    const auto faceIsFoliage = [&faceTexture, &tileIsFoliage](u16 word) -> bool {
        if ((word & block_face::tile_idx_mask) == 0)
        {
            return false;
        }
        const STexture* pTex = faceTexture(word);
        return pTex && tileIsFoliage(pTex);
    };
    const auto blockIsTree = [&faceIsFoliage](const gmp_block_info* pB) -> bool {
        if (!pB)
        {
            return false;
        }
        return faceIsFoliage(pB->mLid) || faceIsFoliage(pB->mLeft) || faceIsFoliage(pB->mRight) ||
               faceIsFoliage(pB->mTop) || faceIsFoliage(pB->mBottom);
    };
    // The map's own most common wall and lid tile: the last resort for a surface neither its own block nor any
    // neighbour in four cells can dress. Leaving such a face undrawn is what put black rectangles in the middle of a
    // street — the camera saw straight into the level's void — so it gets the most ordinary tile this very map uses.
    // Nothing is invented, and nothing is written back to the map data.
    // The water: the tile indices the tile set marks as water, resolved to their textures and handed to the renderer,
    // which ripples anything drawn with them. The tile is the level's own; nothing about the map changes.
    if (gGtx_0x106C && gTextureCache_15D8)
    {
        const int waterTiles = CollectWaterTextures(getenv("REG2_3D_WATERDBG") != NULL);
        // How many cells the map paints as water and where the first one is: the ripple of a water surface cannot
        // be looked at in the game without a cell to walk to, and the number says whether a district has any.
        int waterCells = 0;
        int waterAt[3] = {0, 0, 0};
        int waterMin[2] = {255, 255}, waterMax[2] = {0, 0};
        int waterBlock[8][8] = {{0}};
        int waterLevels[8] = {0};
        // Coarse blocks of four cells: what the frame's water question (PortWorld3D::WaterInView) tests against the
        // view, so the water's mirror is not rendered for a frame with no water on the screen at all.
        unsigned char waterBits[64 * 64 / 8] = {0};
        FILE* pWaterDump = getenv("REG2_3D_WATERDUMP") ? fopen(getenv("REG2_3D_WATERDUMP"), "w") : NULL;
        for (int level = 0; level < 8 && !sWaterNumbers.empty(); level++)
        {
            for (int y = 0; y < 256; y++)
            {
                for (int x = 0; x < 256; x++)
                {
                    const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(
                        static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                    if (!pBlock || !pBlock->mLid)
                    {
                        continue;
                    }
                    // The lid word carries flags (flat, rotation) above the ten-bit tile number. The tile spec says
                    // whether the stored tile is water and does not change with the tile animation's current frame,
                    // which is why the cell count goes by the tile itself; the resolved texture is only a fallback
                    // for a tile that animates into water without a water spec of its own.
                    const u16 lidTile = static_cast<u16>(pBlock->mLid & block_face::tile_idx_mask);
                    bool isWater = lidTile && gGtx_0x106C->IsWaterTile(lidTile);
                    if (!isWater && lidTile)
                    {
                        const u16 lidResolved = static_cast<u16>(gGtx_0x106C->GetTile(lidTile));
                        for (size_t w = 0; w < sWaterNumbers.size(); w++)
                        {
                            if (sWaterNumbers[w] == lidResolved)
                            {
                                isWater = true;
                                break;
                            }
                        }
                    }
                    if (isWater)
                    {
                        if (waterCells == 0)
                            {
                                waterAt[0] = x;
                                waterAt[1] = y;
                                waterAt[2] = level;
                            }
                            if (getenv("REG2_3D_WATERDBG") && (waterCells % 150) == 0)
                            {
                                fprintf(stderr, "[waterdbg] cell %d,%d lvl %d\n", x, y, level);
                            }
                            if (x < waterMin[0]) waterMin[0] = x;
                            if (y < waterMin[1]) waterMin[1] = y;
                            if (x > waterMax[0]) waterMax[0] = x;
                            if (y > waterMax[1]) waterMax[1] = y;
                            waterBlock[y / 32][x / 32]++;
                            waterLevels[level]++;
                            waterCells++;
                            {
                                const int block = (y / 4) * 64 + (x / 4);
                                waterBits[block / 8] |= static_cast<unsigned char>(1 << (block % 8));
                            }
                        if (pWaterDump)
                        {
                            int top = level;
                            for (int up = level + 1; up < 8; up++)
                            {
                                const gmp_block_info* pUp = gMap_0x370->GetBlockOrNull(
                                    static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(up));
                                if (pUp && (pUp->mLid || pUp->mLeft || pUp->mRight || pUp->mTop || pUp->mBottom))
                                {
                                    top = up;
                                }
                            }
                            fprintf(pWaterDump, "%d %d %d %d\n", x, y, level, top);
                        }
                    }
                }
            }
        }
        fprintf(stderr, "[render3d] water: %d tile textures, %d cells (first %d,%d lvl %d)\n", waterTiles, waterCells,
                waterAt[0], waterAt[1], waterAt[2]);
        if (pWaterDump)
        {
            fclose(pWaterDump);
        }
        // The top of the water cells is the mirror plane for the water reflection: a lid at block level L sits at
        // z = L + 1.
        PortWorld3D::SetWaterSurfaceZ(waterCells > 0 ? static_cast<float>(waterAt[2] + 1) : -1000.0f);
        PortWorld3D::SetWaterBits(waterBits, sizeof(waterBits));
        if (getenv("REG2_3D_WATERDBG"))
        {
            fprintf(stderr, "[waterdbg] bbox x %d..%d y %d..%d, levels %d %d %d %d %d %d %d %d\n", waterMin[0],
                    waterMax[0], waterMin[1], waterMax[1], waterLevels[0], waterLevels[1], waterLevels[2],
                    waterLevels[3], waterLevels[4], waterLevels[5], waterLevels[6], waterLevels[7]);
            for (int by = 0; by < 8; by++)
            {
                for (int bx = 0; bx < 8; bx++)
                {
                    if (waterBlock[by][bx] >= 48)
                    {
                        fprintf(stderr, "[waterdbg] block %d,%d (cells %d..%d, %d..%d): %d water cells\n", bx * 32,
                                by * 32, bx * 32, bx * 32 + 31, by * 32, by * 32 + 31, waterBlock[by][bx]);
                    }
                }
            }
        }
        // Grass and dirt floors: the tile set's own `grass_dirt_floor` spec. The world shader gives these textures
        // their grain and their wind, so a park is not the same 64-pixel tile repeated like wallpaper.
        int grassTiles = 0;
        for (u32 t = 1; t < block_face::tile_idx_mask + 1; t++)
        {
            if (gGtx_0x106C->mSpec[t] != tile_spec::grass_dirt_floor)
            {
                continue;
            }
            const u16 tile = static_cast<u16>(gGtx_0x106C->GetTile(static_cast<u16>(t)));
            const STexture* pTex = tile ? gTextureCache_15D8->GetTexture(tile) : NULL;
            if (pTex && pTex->field_14_original_pixel_data_ptr && pTex->field_18_pPaltData)
            {
                PortWorld3D::AddGrassTexture(pTex);
                grassTiles++;
            }
        }
        // Where the grass actually is: REG2_3D_GRASSDBG prints the first cells, so the shader can be looked at on
        // real ground instead of hunted for by driving around.
        int grassCells = 0;
        const bool grassDbg = getenv("REG2_3D_GRASSDBG") != NULL;
        for (s32 y = 0; y < 256; y++)
        {
            for (s32 x = 0; x < 256; x++)
            {
                for (u32 level = 0; level < 8; level++)
                {
                    const gmp_block_info* pB =
                        gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                    if (!pB || (pB->mLid & block_face::tile_idx_mask) == 0)
                    {
                        continue;
                    }
                    const STexture* pTex = resolveTile(pB->mLid);
                    if (!pTex)
                    {
                        continue;
                    }
                    bool isGrass = false;
                    for (u32 t = 1; t < block_face::tile_idx_mask + 1 && !isGrass; t++)
                    {
                        if (gGtx_0x106C->mSpec[t] != tile_spec::grass_dirt_floor)
                        {
                            continue;
                        }
                        const u16 tile = static_cast<u16>(gGtx_0x106C->GetTile(static_cast<u16>(t)));
                        const STexture* pGrass = tile ? gTextureCache_15D8->GetTexture(tile) : NULL;
                        isGrass = pGrass && pGrass == pTex;
                    }
                    if (isGrass)
                    {
                        grassCells++;
                        if (grassDbg && grassCells <= 8)
                        {
                            fprintf(stderr, "[grassdbg] cell %d,%d level %u (lid %04x)\n", x, y, level, pB->mLid);
                        }
                    }
                }
            }
        }
        fprintf(stderr, "[render3d] grass: %d tile textures, %d cells\n", grassTiles, grassCells);
        // The carriageway's own tile textures: the lids of the flat cells the map marks with traffic arrows. The
        // shader gives them a damp sheen, which is a surface effect only — the road stays where the map put it.
        int roadTiles = 0;
        for (s32 y = 0; y < 256; y++)
        {
            for (s32 x = 0; x < 256; x++)
            {
                for (u32 level = 0; level < 8; level++)
                {
                    const gmp_block_info* pB =
                        gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                    if (!pB || pB->mArrows == 0 || (pB->mLid & block_face::tile_idx_mask) == 0)
                    {
                        continue;
                    }
                    const STexture* pTex = resolveTile(pB->mLid);
                    if (pTex)
                    {
                        PortWorld3D::AddRoadTexture(pTex);
                    }
                }
            }
        }
        {
            // Counted back from what the renderer kept, so the log cannot claim a number the shader does not use.
            roadTiles = PortWorld3D::RoadTextureCount();
        }
        fprintf(stderr, "[render3d] road: %d tile textures\n", roadTiles);
        // Turn 611: the tile set's own `road_junction_special` spec is carriageway art too (a junction's yellow
        // edge, stop lines, a zebra crossing — bil's tile 990), what the arrow-lid list above misses. Kept in a
        // list of its own: the relief exemption reads both, the wet sheen keeps the arrow list alone.
        for (u32 t = 1; t < block_face::tile_idx_mask + 1; t++)
        {
            if (gGtx_0x106C->mSpec[t] != tile_spec::road_junction_special)
            {
                continue;
            }
            const u16 tile = static_cast<u16>(gGtx_0x106C->GetTile(static_cast<u16>(t)));
            const STexture* pTex = tile ? gTextureCache_15D8->GetTexture(tile) : NULL;
            if (pTex)
            {
                PortWorld3D::AddRoadJunctionTexture(pTex);
            }
        }
        fprintf(stderr, "[render3d] road junctions for the relief: %d tile textures\n",
                PortWorld3D::RoadJunctionTextureCount());
    }
    const STexture* pFallbackWall = NULL;
    const STexture* pFallbackLid = NULL;
    {
        const int kTileCount = block_face::tile_idx_mask + 1;
        static int sWallTileUse[kTileCount];
        static int sLidTileUse[kTileCount];
        memset(sWallTileUse, 0, sizeof(sWallTileUse));
        memset(sLidTileUse, 0, sizeof(sLidTileUse));
        for (s32 y = 0; y < 256; y++)
        {
            for (s32 x = 0; x < 256; x++)
            {
                for (u32 level = 0; level < 8; level++)
                {
                    const gmp_block_info* pB =
                        gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                    if (!pB)
                    {
                        continue;
                    }
                    if ((pB->mLid & block_face::tile_idx_mask) != 0)
                    {
                        sLidTileUse[pB->mLid & block_face::tile_idx_mask]++;
                    }
                    const u16 words[4] = {pB->mLeft, pB->mRight, pB->mTop, pB->mBottom};
                    for (int f = 0; f < 4; f++)
                    {
                        if ((words[f] & (block_face::wall | block_face::bullet_wall)) != 0 &&
                            (words[f] & block_face::tile_idx_mask) != 0)
                        {
                            sWallTileUse[words[f] & block_face::tile_idx_mask]++;
                        }
                    }
                }
            }
        }
        int bestWall = 0, bestLid = 0;
        for (int i = 1; i < kTileCount; i++)
        {
            if (sWallTileUse[i] > sWallTileUse[bestWall])
            {
                bestWall = i;
            }
            if (sLidTileUse[i] > sLidTileUse[bestLid])
            {
                bestLid = i;
            }
        }
        if (bestWall)
        {
            pFallbackWall = resolveTile(static_cast<u16>(bestWall));
        }
        if (bestLid)
        {
            pFallbackLid = resolveTile(static_cast<u16>(bestLid));
        }
        fprintf(stderr, "[render3d] fallback tiles: wall %d (%d cells), lid %d (%d cells)\n", bestWall,
                sWallTileUse[bestWall], bestLid, sLidTileUse[bestLid]);
    }
    int wallsFallback = 0;
    int lidsFallback = 0;
    int wallsGap = 0;
    // REG2_3D_TILEDUMP=<csv>: every surface this bake had to dress itself, because the game's own renderer did not
    // draw it. The map's face word carries the tile number in 0x3FF and, in 0xE000, the flip and the rotation the
    // art is meant to lie at — `MapRenderer::TransformTriangleUVs` switches on exactly that number. A texture the
    // 3D view is missing has to be listed with that number, or the fix puts the tile up the wrong way round.
    struct DressedFace
    {
        u16 mX, mY, mWord;
        u8 mLevel, mSide, mReason;
    };
    std::vector<DressedFace> dressed;
    const auto recordDressed = [&dressed](int x, int y, int level, int side, u16 word, int reason) {
        if (dressed.size() >= 200000u)
        {
            return;
        }
        DressedFace face;
        face.mX = static_cast<u16>(x);
        face.mY = static_cast<u16>(y);
        face.mWord = word;
        face.mLevel = static_cast<u8>(level);
        face.mSide = static_cast<u8>(side);
        face.mReason = static_cast<u8>(reason);
        dressed.push_back(face);
    };

    // The tree blocks the bake drops from the world mesh, collected in one pass and turned into tree models after
    // the loop (see blockIsTree).
    struct TreeCell
    {
        int mX, mY, mLevel;
    };
    std::vector<TreeCell> treeCells;

    // Road planes the slab pass extrudes into a thin plate (turn 563, rebuilt thin in turn 571): carried as cells,
    // the pass reads the block data again.
    struct RoadSlabCell
    {
        int mX, mY, mLevel;
    };
    std::vector<RoadSlabCell> roadSlabList;
    // Turn 618: road planes that carry their own side walls (a bridge's parapets) and stand on open space. They
    // are not decks of their own: each takes the ceiling material of the deck it touches, so the bridge stays
    // one surface, and the deck votes are exactly the turn-613 ones.
    std::vector<RoadSlabCell> roadSlabExtra;
    // Turn 618: the grating decks (cut-out lid over an air block), collected for the slab section's underside pass.
    std::vector<RoadSlabCell> grateDeckList;

    // The game's own per-layer setup is restored with the level loop's last state; a real frame re-sets it anyway.
    PortWorld3D::BeginCapture();
    for (u32 level = 0; level < 8; level++)
    {
        const int levelStart = PortWorld3D::CapturedCount();
        const void* prevTexture = NULL;
        int paved = 0;
        gpMapRenderer->PortBeginLayer(level);
        for (s32 y = 0; y < 256; y++)
        {
            for (s32 x = 0; x < 256; x++)
            {
                const gmp_block_info* pBlock =
                    gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                const int before = PortWorld3D::CapturedCount();
                s32 px = x;
                s32 py = y;
                if (gViewCamera)
                {
                    // The game's renderer drops a face whose projection points away from the screen centre: the two
                    // sides of a block each show only on one side of the player's 2D camera (a ramp's far flank, a wall
                    // of a block north of the camera, a lid, ...). The bake runs once, wherever the player happens to
                    // be, so a single camera left half the faces out of the capture — the repair then dressed them
                    // from a neighbour's tile (the wrong stair texture) or skipped them outright (a hole in a wall).
                    // Drawing the block from two opposite sides puts every face in the capture; the copies the two
                    // passes share are dropped right after.
                    // The two camera positions sit off the block's diagonals on purpose: a diagonal wall's face
                    // (DrawDiagonal*Face) is drawn only when the block lies inside a half plane of the screen, and on
                    // the diagonal itself (x-64, y-64) the angle is exactly the boundary — the DOWN_LEFT and UP_RIGHT
                    // chamfer walls never made it into the capture and the roof behind them showed through instead.
                    // A 2:1 offset puts one pass in the open half of each diagonal test, and still on opposite sides
                    // of the block for the four axis-aligned walls (left/right, top/bottom).
                    const Fix16 keepX = gViewCamera->mCurPos.mX;
                    const Fix16 keepY = gViewCamera->mCurPos.mY;
                    gViewCamera->mCurPos.mX = Fix16(x - 64);
                    gViewCamera->mCurPos.mY = Fix16(y - 32);
                    gpMapRenderer->RenderBlockAt(px, py);
                    gViewCamera->mCurPos.mX = Fix16(x + 65);
                    gViewCamera->mCurPos.mY = Fix16(y + 32);
                    gpMapRenderer->RenderBlockAt(px, py);
                    gViewCamera->mCurPos.mX = keepX;
                    gViewCamera->mCurPos.mY = keepY;
                    if (pBlock)
                    {
                        PortWorld3D::DedupeCapturedFrom(before);
                    }
                    else
                    {
                        PortWorld3D::TruncateCapture(before);
                    }
                }
                else
                {
                    gpMapRenderer->RenderBlockAt(px, py);
                }
                const int after = PortWorld3D::CapturedCount();
                if (!pBlock)
                {
                    continue;
                }
                // A map tree is a little volume of foliage blocks: its whole geometry (the canopy lids and the sloped
                // crown walls) is dropped here and one tree model takes its place after the bake. The block's own
                // captured triangles are discarded, and no repaired face is built for it either.
                if (blockIsTree(pBlock))
                {
                    PortWorld3D::TruncateCapture(before);
                    TreeCell cell;
                    cell.mX = x;
                    cell.mY = y;
                    cell.mLevel = static_cast<int>(level);
                    treeCells.push_back(cell);
                    continue;
                }
                if (sRoadSlab && level > 1 && pBlock->mArrows != 0 &&
                    (pBlock->mLid & block_face::tile_idx_mask) != 0)
                {
                    const u8 slabShape = GET_SLOPE_BITS(pBlock->mSlopeType);
                    if (slabShape == 0 || slabShape == 0xFC)
                    {
                        const float slabFx = static_cast<float>(x), slabFy = static_cast<float>(y);
                        const float slabZ0 = static_cast<float>(level), slabZ1 = slabZ0 + 1.0f;
                        const float sideBoxes[4][4] = {
                            {slabFx - 0.05f, slabFx + 0.05f, slabFy, slabFy + 1.0f},
                            {slabFx + 0.95f, slabFx + 1.05f, slabFy, slabFy + 1.0f},
                            {slabFx, slabFx + 1.0f, slabFy - 0.05f, slabFy + 0.05f},
                            {slabFx, slabFx + 1.0f, slabFy + 0.95f, slabFy + 1.05f}};
                        bool hasWalls = false;
                        for (int f = 0; f < 4 && !hasWalls; f++)
                        {
                            hasWalls = PortWorld3D::CoveredBox(before, after, sideBoxes[f][0], sideBoxes[f][1],
                                                               sideBoxes[f][2], sideBoxes[f][3], slabZ0 + 0.05f,
                                                               slabZ1 - 0.05f);
                        }
                        const gmp_block_info* pSlabBelow =
                            level > 0 ? gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y),
                                                                   static_cast<u8>(level - 1))
                                      : NULL;
                        const bool fullSupport =
                            pSlabBelow != NULL && (pSlabBelow->mLid & block_face::tile_idx_mask) != 0 &&
                            ((pSlabBelow->mLeft | pSlabBelow->mRight | pSlabBelow->mTop | pSlabBelow->mBottom) &
                             block_face::wall) != 0;
                        // Turn 618: a road plane with its own side walls is still a road plane. Turn 563 skipped
                        // every cell whose sides the game drew (`hasWalls`), which left the parapet rows of every
                        // bridge without a ceiling — a see-through strip along both edges of the deck (bil: 798
                        // road-plane cells with side walls, the steel railings 0x0d36 and kerb 0x0cf0). Only a
                        // cell that stands on a solid storey (`fullSupport`: a lid and a wall bit below) keeps
                        // its underside out: there the space under it is already closed by the storey's roof.
                        if (!fullSupport)
                        {
                            RoadSlabCell cell;
                            cell.mX = x;
                            cell.mY = y;
                            cell.mLevel = static_cast<int>(level);
                            if (hasWalls)
                            {
                                roadSlabExtra.push_back(cell);
                                roadSlabWallCells++;
                            }
                            else
                            {
                                roadSlabList.push_back(cell);
                            }
                            if (sFaceDump)
                            {
                                // side 4: a road-plane the slab pass gives a ceiling, so the audit checks the
                                // cells the pass really slabs and not every road plane.
                                fprintf(sFaceDump, "%d,%d,%u,4,%04x,%02x,0000,slab\n", x, y, level, pBlock->mLid,
                                        pBlock->mSlopeType);
                            }
                        }
                    }
                }
                if (sGrateDecks && level > 1 && (pBlock->mLid & block_face::tile_idx_mask) != 0)
                {
                    // Turn 618: a cut-out lid on a cell whose storey below says "the slope is in the block above"
                    // (slope 0xFC, no lid) is a grating deck hanging over open air: the truss bridges' ramps. An
                    // overlay (the overhead wires, a hanging sign) stands on no block at all and is left alone.
                    // Ramps and flat blocks only: a diagonal or partial shape's lid is not the cell square.
                    const u8 grateShape = GET_SLOPE_BITS(pBlock->mSlopeType);
                    const gmp_block_info* pGrateBelow = gMap_0x370->GetBlockOrNull(
                        static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level - 1));
                    if (pGrateBelow && pGrateBelow->mLid == 0 &&
                        GET_SLOPE_BITS(pGrateBelow->mSlopeType) == 0xFC &&
                        (grateShape == 0 || IS_GRADIENT_SLOPE(pBlock->mSlopeType)))
                    {
                        const STexture* pGrate = faceTexture(pBlock->mLid);
                        if (pGrate && tileCutOut(reinterpret_cast<const void*>(pGrate)))
                        {
                            RoadSlabCell cell;
                            cell.mX = x;
                            cell.mY = y;
                            cell.mLevel = static_cast<int>(level);
                            grateDeckList.push_back(cell);
                        }
                    }
                }
                if (pBlock->mLid && pBlock->mLid < 1024 && after != before && gTextureCache_15D8)
                {
                    const STexture* pTile = gTextureCache_15D8->GetTexture(pBlock->mLid);
                    if (pTile && pTile->field_14_original_pixel_data_ptr && pTile->field_18_pPaltData &&
                        pTile->field_E_width > 0 && pTile->field_10_height > 0)
                    {
                        prevTexture = pTile;
                    }
                }
                const gmp_block_info* pBelow =
                    level > 0 ? gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y),
                                                           static_cast<u8>(level - 1))
                              : NULL;
                // The game's renderer draws a block the way its isometric camera sees it, and a face that points away
                // from that camera returns before it draws anything. Its projection is not this one's, so those faces
                // are walls the player walks round and finds missing. A block that produced no geometry at all yet
                // names a face with a real tile is exactly that case, and the block's own face words say what belongs
                // there: a vertical quad on the cell's boundary, one tile, the level's own height.
                    // The neighbour on that side, at this level: a face between two solid blocks is inside the level
                    // and does not need a wall of its own.
                    // A lid says the cell has a top, not that the volume under it is solid: an awning or a canopy
                    // block is a roof whose own faces are pictures of an object (mostly a hole), and the wall of the
                    // building behind it is still owed from the neighbour's own word. Taking such a block for mass
                    // skipped that wall — the wall at x=125 next to the awning at (124,120) level 2 was left out and
                    // the awning's cut-out showed the sky through it.
                    const auto faceIsObject = [&tileIsObject, &resolveTile](u16 word) -> bool {
                        if ((word & block_face::tile_idx_mask) == 0)
                        {
                            return false;
                        }
                        const STexture* pTex = resolveTile(static_cast<u16>(word & block_face::tile_idx_mask));
                        return pTex && tileIsObject(reinterpret_cast<const void*>(pTex));
                    };
                    const auto solidAt = [&](int nx, int ny) -> bool {
                        if (nx < 0 || ny < 0 || nx > 255 || ny > 255)
                        {
                            return true;
                        }
                        const gmp_block_info* pNeighbour = gMap_0x370->GetBlockOrNull(
                            static_cast<u8>(nx), static_cast<u8>(ny), static_cast<u8>(level));
                        if (!pNeighbour || pNeighbour->mLid == 0)
                        {
                            return false;
                        }
                        // A lid that is a picture of an object is decoration: the cell it sits on is not mass.
                        if (tileIsObject(reinterpret_cast<const void*>(resolveTile(static_cast<u16>(pNeighbour->mLid)))))
                        {
                            return false;
                        }
                        return !faceIsObject(pNeighbour->mLeft) && !faceIsObject(pNeighbour->mRight) &&
                               !faceIsObject(pNeighbour->mTop) && !faceIsObject(pNeighbour->mBottom);
                    };
                // A surface the map gives no tile at all is one the original never drew: an invisible wall or lid, put
                // there for the collision only. In the top-down view nobody ever sees it, but the 3D camera walks
                // around them and finds a wall-shaped hole. Filling them from the neighbours that do have a tile
                // keeps the picture closed without touching the map data.
                const auto neighbourFaceTexture = [&](int direction) -> const STexture* {
                    for (int radius = 1; radius <= 4; radius++)
                    {
                        for (int dy = -radius; dy <= radius; dy++)
                        {
                            for (int dx = -radius; dx <= radius; dx++)
                            {
                                if (dx != -radius && dx != radius && dy != -radius && dy != radius)
                                {
                                    continue;
                                }
                                const int nx = x + dx, ny = y + dy;
                                if (nx < 0 || ny < 0 || nx > 255 || ny > 255)
                                {
                                    continue;
                                }
                                const gmp_block_info* pN = gMap_0x370->GetBlockOrNull(
                                    static_cast<u8>(nx), static_cast<u8>(ny), static_cast<u8>(level));
                                if (!pN)
                                {
                                    continue;
                                }
                                const u16 word = direction == 0   ? pN->mLeft
                                                 : direction == 1 ? pN->mRight
                                                 : direction == 2 ? pN->mTop
                                                                  : pN->mBottom;
                                if ((word & (block_face::wall | block_face::bullet_wall)) != 0 &&
                                    (word & block_face::tile_idx_mask) != 0)
                                {
                                    if (const STexture* pTex = faceTexture(word))
                                    {
                                        return pTex;
                                    }
                                }
                            }
                        }
                    }
                    return NULL;
                };
                // Option B: before a tile comes from a neighbour, borrow one from another wall of this same block.
                // An invisible collision side usually sits on a block whose visible sides carry the facade's own
                // tile, so the block itself is the closest art there is. The lid is the last resort of the same
                // block (it has no wall bit); a tree or object picture is never borrowed as a facade.
                const auto sameBlockFaceTexture = [&](int face) -> const STexture* {
                    const u16 sideWords[4] = {pBlock->mLeft, pBlock->mRight, pBlock->mTop, pBlock->mBottom};
                    for (int k = 0; k < 4; k++)
                    {
                        if (k == face)
                        {
                            continue;
                        }
                        const u16 other = sideWords[k];
                        if ((other & (block_face::wall | block_face::bullet_wall)) != 0 &&
                            (other & block_face::tile_idx_mask) != 0)
                        {
                            if (const STexture* pTex = faceTexture(other))
                            {
                                return pTex;
                            }
                        }
                    }
                    if ((pBlock->mLid & block_face::tile_idx_mask) != 0)
                    {
                        if (const STexture* pTex = faceTexture(pBlock->mLid))
                        {
                            if (!tileIsFoliage(reinterpret_cast<const void*>(pTex)) &&
                                !tileIsObject(reinterpret_cast<const void*>(pTex)))
                            {
                                return pTex;
                            }
                        }
                    }
                    return NULL;
                };
                // `roadOnly` asks for a neighbour that carries traffic arrows first: the lid under a bridge is a
                // carriageway, and its nearest tiled neighbour is usually the pavement along its side.
                const auto neighbourLidTexture = [&](bool roadOnly) -> const STexture* {
                    for (int pass = 0; pass < 2; pass++)
                    {
                        const bool needRoad = roadOnly && pass == 0;
                        for (int radius = 1; radius <= 4; radius++)
                        {
                            for (int dy = -radius; dy <= radius; dy++)
                            {
                                for (int dx = -radius; dx <= radius; dx++)
                                {
                                    if (dx != -radius && dx != radius && dy != -radius && dy != radius)
                                    {
                                        continue;
                                    }
                                    const int nx = x + dx, ny = y + dy;
                                    if (nx < 0 || ny < 0 || nx > 255 || ny > 255)
                                    {
                                        continue;
                                    }
                                    const gmp_block_info* pN = gMap_0x370->GetBlockOrNull(
                                        static_cast<u8>(nx), static_cast<u8>(ny), static_cast<u8>(level));
                                    if (pN && (pN->mLid & block_face::tile_idx_mask) != 0 &&
                                        (!needRoad || pN->mArrows != 0))
                                    {
                                        if (const STexture* pTex = faceTexture(pN->mLid))
                                        {
                                            if (!tileIsFoliage(pTex))
                                            {
                                                return pTex;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    return NULL;
                };
                const float z0 = static_cast<float>(level);
                const float z1 = z0 + 1.0f;
                const float fx = static_cast<float>(x);
                const float fy = static_cast<float>(y);
                const int repairedBefore = repairedFaces;
                // A block whose top is a slope draws that slope, not a horizontal lid: the game's own renderer builds
                // a ramp out of several quads at several heights, so a flat quad at the level's top is a second
                // layer laid over the ramp. Repaired only when the block is flat.
                const u8 slopeBits = GET_SLOPE_BITS(pBlock->mSlopeType);
                const bool flatBlock = slopeBits == 0 || slopeBits == 0xFC;
                // A gradient ramp is a height field over its own cell: it rises from mZposLower to mZposHigher.
                // Its sides are trapezoids at that height, not the level's full storey, and the game's renderer only
                // draws the ones its isometric camera can see — which is why ramp sides came out as black wedges.
                const bool gradientSlope = slopeBits > 0 && slopeBits < 0xB4;
                float partX0 = 0.0f, partX1 = 1.0f, partY0 = 0.0f, partY1 = 1.0f;
                const bool partialShape = PartialShapeBounds(slopeBits, partX0, partX1, partY0, partY1);
                float cornerH[2][2] = {{1.0f, 1.0f}, {1.0f, 1.0f}};  // [iy][ix], fraction of a storey above z0
                if (gradientSlope)
                {
                    const gmp_map_slope& slope = gGmpSlopes[GET_SLOPE_IDX(pBlock->mSlopeType)];
                    const float lo = slope.mZposLower.ToFloat();
                    const float hi = slope.mZposHigher.ToFloat();
                    for (int iy = 0; iy < 2; iy++)
                    {
                        for (int ix = 0; ix < 2; ix++)
                        {
                            // The slope's direction is low to high: north and west climb towards the low coordinate.
                            const bool high = slope.mGradientDirection == 1   ? iy == 0
                                              : slope.mGradientDirection == 2 ? iy == 1
                                              : slope.mGradientDirection == 3 ? ix == 0
                                                                              : ix == 1;
                            cornerH[iy][ix] = high ? hi : lo;
                        }
                    }
                }
                if (pBlock->mLid)
                {
                    flatBlock ? liddedFlat++ : liddedSloped++;
                }
                // Face order and plane follow the renderer's own: left is the x face, right the x+1 one, top the
                // y face and bottom the y+1 one. u runs along the face, v from its top down, as a drawn wall's UVs
                // do (0.5 at the near edge, 63.5 at the far one).
                struct FaceSpec
                {
                    u16 mWord;
                    int mNeighbourX;
                    int mNeighbourY;
                    float mCorner[4][3];
                    float mBoxMin[3];
                    float mBoxMax[3];
                };
                // The corners are in the game's own order for each side (MapRenderer::DrawLeftSide, DrawRightSide,
                // DrawTopSide, draw_bottom's flat branches): the per-side uv transform above is defined on that
                // order, so a repaired wall takes its tile exactly as the top-down view draws that face.
                FaceSpec faces[4] = {
                    {pBlock->mLeft, x - 1, y,
                     {{fx, fy, z0}, {fx, fy, z1}, {fx, fy + 1.0f, z1}, {fx, fy + 1.0f, z0}},
                     {fx - 0.05f, fy, z0 - 0.02f},
                     {fx + 0.05f, fy + 1.0f, z1 + 0.02f}},
                    {pBlock->mRight, x + 1, y,
                     {{fx + 1.0f, fy, z1}, {fx + 1.0f, fy, z0}, {fx + 1.0f, fy + 1.0f, z0},
                      {fx + 1.0f, fy + 1.0f, z1}},
                     {fx + 0.95f, fy, z0 - 0.02f},
                     {fx + 1.05f, fy + 1.0f, z1 + 0.02f}},
                    {pBlock->mTop, x, y - 1,
                     {{fx, fy, z0}, {fx + 1.0f, fy, z0}, {fx + 1.0f, fy, z1}, {fx, fy, z1}},
                     {fx, fy - 0.05f, z0 - 0.02f},
                     {fx + 1.0f, fy + 0.05f, z1 + 0.02f}},
                    {pBlock->mBottom, x, y + 1,
                     {{fx, fy + 1.0f, z1}, {fx + 1.0f, fy + 1.0f, z1}, {fx + 1.0f, fy + 1.0f, z0},
                      {fx, fy + 1.0f, z0}},
                     {fx, fy + 0.95f, z0 - 0.02f},
                     {fx + 1.0f, fy + 1.05f, z1 + 0.02f}},
                };
                const int cornerIndex[2][3] = {{0, 1, 2}, {0, 2, 3}};
                const bool hasTop = pBlock->mLid != 0 || gradientSlope;
                for (int f = 0; f < 4; f++)
                {
                    u16 word = faces[f].mWord;
                    const int nx = faces[f].mNeighbourX;
                    const int ny = faces[f].mNeighbourY;
                    const gmp_block_info* pNext0 = (nx < 0 || ny < 0 || nx > 255 || ny > 255)
                                                       ? NULL
                                                       : gMap_0x370->GetBlockOrNull(static_cast<u8>(nx),
                                                                                    static_cast<u8>(ny),
                                                                                    static_cast<u8>(level));
                    // The verdict this side ends with, written when the iteration leaves the loop (however it
                    // leaves it): "wall", "deco", "nofill" for a face built here, "skip-<why>" for one left out.
                    struct FaceLog
                    {
                        FILE* mFile;
                        int mX, mY, mLevel, mSide;
                        u16 mWord;
                        u8 mSlope;
                        u16 mNeighbourLid;
                        const char* mDecision;
                        ~FaceLog()
                        {
                            if (mFile)
                            {
                                fprintf(mFile, "%d,%d,%d,%d,%04x,%02x,%04x,%s\n", mX, mY, mLevel, mSide, mWord,
                                        mSlope, mNeighbourLid, mDecision);
                            }
                        }
                    };
                    FaceLog faceLog = {sFaceDump,
                                       x,
                                       y,
                                       static_cast<int>(level),
                                       f,
                                       word,
                                       pBlock->mSlopeType,
                                       pNext0 ? static_cast<u16>(pNext0->mLid) : static_cast<u16>(0),
                                       partialShape ? "skip-partial" : "skip"};
                    if (partialShape)
                    {
                        // The game's own partial block geometry: the face sits on the shape's footprint, not on
                        // the whole cell side, and its UVs are the corresponding sub-rectangle of the tile. The
                        // capture holds only the faces the 2D projection saw; rebuild the missing ones here.
                        if ((word & (block_face::wall | block_face::bullet_wall)) == 0)
                        {
                            continue;
                        }
                        const bool noTile = (word & block_face::tile_idx_mask) == 0;
                        if (noTile && (!sCollisionWallFill || !faceCollides(word)))
                        {
                            continue;
                        }
                        const bool onBoundary =
                            (f == 0 && partX0 <= 1e-4f) || (f == 1 && partX1 >= 1.0f - 1e-4f) ||
                            (f == 2 && partY0 <= 1e-4f) || (f == 3 && partY1 >= 1.0f - 1e-4f);
                        if (onBoundary && solidAt(nx, ny))
                        {
                            continue;
                        }
                        if (noTile && (x == 0 || y == 0 || x == 255 || y == 255))
                        {
                            continue;
                        }
                        const STexture* pFace = noTile ? NULL : faceTexture(word);
                        if (noTile)
                        {
                            pFace = sameBlockFaceTexture(f);
                            if (pFace)
                            {
                                collisionWallsSameBlock++;
                                recordDressed(x, y, static_cast<int>(level), f, word, 7);
                            }
                            else if ((pFace = neighbourFaceTexture(f)) != NULL)
                            {
                                wallsBorrowed++;
                                collisionWallsNeighbour++;
                                recordDressed(x, y, static_cast<int>(level), f, word, 3);
                            }
                            else if (pFallbackWall)
                            {
                                pFace = pFallbackWall;
                                wallsFallback++;
                                collisionWallsFallback++;
                                recordDressed(x, y, static_cast<int>(level), f, word, 4);
                            }
                            if (!pFace)
                            {
                                continue;
                            }
                            collisionWallsFilled++;
                        }
                        else if (!pFace)
                        {
                            continue;
                        }
                        float normal[3] = {0.0f, 0.0f, 0.0f};
                        float world[4][3];
                        float f1[4], f3[4];
                        if (f == 0)
                        {
                            normal[0] = -1.0f;
                            world[0][0] = fx + partX0; world[0][1] = fy + partY0; world[0][2] = z0;
                            world[1][0] = fx + partX0; world[1][1] = fy + partY0; world[1][2] = z1;
                            world[2][0] = fx + partX0; world[2][1] = fy + partY1; world[2][2] = z1;
                            world[3][0] = fx + partX0; world[3][1] = fy + partY1; world[3][2] = z0;
                            f1[0] = 0.0f; f1[1] = 1.0f; f1[2] = 1.0f; f1[3] = 0.0f;
                            f3[0] = partY0; f3[1] = partY0; f3[2] = partY1; f3[3] = partY1;
                        }
                        else if (f == 1)
                        {
                            normal[0] = 1.0f;
                            world[0][0] = fx + partX1; world[0][1] = fy + partY0; world[0][2] = z1;
                            world[1][0] = fx + partX1; world[1][1] = fy + partY0; world[1][2] = z0;
                            world[2][0] = fx + partX1; world[2][1] = fy + partY1; world[2][2] = z0;
                            world[3][0] = fx + partX1; world[3][1] = fy + partY1; world[3][2] = z1;
                            f1[0] = 0.0f; f1[1] = 1.0f; f1[2] = 1.0f; f1[3] = 0.0f;
                            f3[0] = partY0; f3[1] = partY0; f3[2] = partY1; f3[3] = partY1;
                        }
                        else if (f == 2)
                        {
                            normal[1] = -1.0f;
                            world[0][0] = fx + partX0; world[0][1] = fy + partY0; world[0][2] = z0;
                            world[1][0] = fx + partX1; world[1][1] = fy + partY0; world[1][2] = z0;
                            world[2][0] = fx + partX1; world[2][1] = fy + partY0; world[2][2] = z1;
                            world[3][0] = fx + partX0; world[3][1] = fy + partY0; world[3][2] = z1;
                            f1[0] = partX0; f1[1] = partX1; f1[2] = partX1; f1[3] = partX0;
                            f3[0] = 0.0f; f3[1] = 0.0f; f3[2] = 1.0f; f3[3] = 1.0f;
                        }
                        else
                        {
                            normal[1] = 1.0f;
                            world[0][0] = fx + partX0; world[0][1] = fy + partY1; world[0][2] = z1;
                            world[1][0] = fx + partX1; world[1][1] = fy + partY1; world[1][2] = z1;
                            world[2][0] = fx + partX1; world[2][1] = fy + partY1; world[2][2] = z0;
                            world[3][0] = fx + partX0; world[3][1] = fy + partY1; world[3][2] = z0;
                            f1[0] = partX0; f1[1] = partX1; f1[2] = partX1; f1[3] = partX0;
                            f3[0] = 0.0f; f3[1] = 0.0f; f3[2] = 1.0f; f3[3] = 1.0f;
                        }
                        float boxMin[3], boxMax[3];
                        if (f < 2)
                        {
                            boxMin[0] = fx + (f == 0 ? partX0 : partX1) - 0.04f;
                            boxMax[0] = boxMin[0] + 0.08f;
                            boxMin[1] = fy + partY0; boxMax[1] = fy + partY1;
                        }
                        else
                        {
                            boxMin[1] = fy + (f == 2 ? partY0 : partY1) - 0.04f;
                            boxMax[1] = boxMin[1] + 0.08f;
                            boxMin[0] = fx + partX0; boxMax[0] = fx + partX1;
                        }
                        boxMin[2] = z0 - 0.02f;
                        boxMax[2] = z1 + 0.02f;
                        const int covered = PortWorld3D::CoveredBoxFacing(
                            before, after, boxMin[0], boxMax[0], boxMin[1], boxMax[1], boxMin[2], boxMax[2],
                            normal[0], normal[1], normal[2]);
                        if (covered & 1)
                        {
                            continue;
                        }
                        if (covered & 2)
                        {
                            // A thin shaped block can draw both sides on one plane; lift the rebuilt side a hair
                            // towards its own outward normal so the two do not z-fight.
                            for (int k = 0; k < 4; k++)
                            {
                                world[k][0] += normal[0] * 0.002f;
                                world[k][1] += normal[1] * 0.002f;
                            }
                        }
                        PartialUvBasis basis;
                        u16 uvFlags = kTileFlagsSide[f][noTile ? 0 : ((word >> 13) & 7)];
                        if ((word & block_face::flat) != 0)
                        {
                            uvFlags = static_cast<u16>(uvFlags | 0x80);
                        }
                        PartialUvBasisFor(uvFlags, basis);
                        float faceUv[4][2];
                        for (int k = 0; k < 4; k++)
                        {
                            faceUv[k][0] = basis.mCorner[0] + basis.mEdge01[0] * f1[k] + basis.mEdge03[0] * f3[k];
                            faceUv[k][1] = basis.mCorner[1] + basis.mEdge01[1] * f1[k] + basis.mEdge03[1] * f3[k];
                        }
                        for (int t = 0; t < 2; t++)
                        {
                            float triWorld[3][3];
                            float triUv[3][2];
                            for (int c = 0; c < 3; c++)
                            {
                                const int corner = cornerIndex[t][c];
                                for (int a = 0; a < 3; a++)
                                {
                                    triWorld[c][a] = world[corner][a];
                                }
                                triUv[c][0] = faceUv[corner][0];
                                triUv[c][1] = faceUv[corner][1];
                            }
                            const float ax = triWorld[1][0] - triWorld[0][0];
                            const float ay = triWorld[1][1] - triWorld[0][1];
                            const float az = triWorld[1][2] - triWorld[0][2];
                            const float bx = triWorld[2][0] - triWorld[0][0];
                            const float by = triWorld[2][1] - triWorld[0][1];
                            const float bz = triWorld[2][2] - triWorld[0][2];
                            const float cx = ay * bz - az * by;
                            const float cy = az * bx - ax * bz;
                            const float cz = ax * by - ay * bx;
                            if (cx * cx + cy * cy + cz * cz < 1e-8f)
                            {
                                continue;
                            }
                            PortWorld3D::SetCaptureFromBake(true);
                            PortWorld3D::CaptureTriangle(pFace, triWorld, triUv, tileCutOut(pFace));
                            PortWorld3D::SetCaptureFromBake(false);
                            repairedFaces++;
                            repairedWalls++;
                        }
                        continue;
                    }
                    bool wordWall = faceCollides(word);
                    const gmp_block_info* pNext =
                        (nx < 0 || ny < 0 || nx > 255 || ny > 255)
                            ? NULL
                            : gMap_0x370->GetBlockOrNull(static_cast<u8>(nx), static_cast<u8>(ny),
                                                         static_cast<u8>(level));
                    // The rule for a wall the game's renderer did not draw: the top-down view is the single source of
                    // truth, and the 3D view may only add a surface where the game has collision. A side whose own
                    // word carries no wall bit is walkable air as far as the map is concerned — the 2D view draws
                    // nothing there and the player walks (or drives) through — so nothing is built for it. That is
                    // what a gap fill on a bridge deck or a roof was doing wrong: the deck's lidded blocks have no
                    // face words, and borrowing a wall from the pillar beside them put a textured wall across the
                    // sidewalk and the roadway under the bridge.
                    //
                    // Collision lives on both sides of a boundary, though (Map_0x370::IsTileBlockedForSprite tests
                    // the cell's own face and the neighbour's opposite one), so a boundary whose *facing* neighbour
                    // names a wall is solid even when this block's word is blank. That is the one case the 2D view
                    // can leave blank and the 3D camera walk into from the other side: the wall exists, its art is
                    // the neighbour's word, and the face is built here with that word's tile — the same tile the
                    // 2D view draws on the neighbour's side, which the isometric camera culled from this side.
                    // Off by default since turn 561 (diagnostic opt-in REG2_3D_GAPFILL=1): a gap fill adds a wall
                    // face the block's own word does not carry a collision bit for.
                    bool gapFace = false;
                    if (sGapFill && !wordWall && (word & block_face::tile_idx_mask) == 0 && pBlock->mLid != 0 &&
                        pBlock->mArrows == 0 && !solidAt(nx, ny) &&
                        !tileIsObject(reinterpret_cast<const void*>(resolveTile(static_cast<u16>(pBlock->mLid)))))
                    {
                        const u16 facing = pNext == NULL   ? 0
                                           : f == 0        ? pNext->mRight
                                           : f == 1        ? pNext->mLeft
                                           : f == 2        ? pNext->mBottom
                                                           : pNext->mTop;
                        if ((facing & block_face::wall) != 0 && (facing & block_face::tile_idx_mask) != 0 &&
                            faceTexture(facing))
                        {
                            word = facing;
                            wordWall = true;
                            gapFace = true;
                        }
                    }
                    bool decoAccepted = false;
                    if (!wordWall)
                    {
                        // A wall the map paints (a tile of its own) but gives no collision bit: the top-down view
                        // draws it wherever its camera faces that side. Rebuild it on a flat block with an open
                        // neighbour and a solid tile (object art and foliage stay decoration, not a wall); a face
                        // the finished mesh already covers is skipped by CoveredBox below. The map's own tile and
                        // flip/rotation bits are used, so the face reads the way the 2D view draws it.
                        const STexture* pDeco =
                            (word & block_face::tile_idx_mask) != 0 ? faceTexture(word) : NULL;
                        {
                            if ((word & block_face::tile_idx_mask) == 0)
                            {
                                faceLog.mDecision = "skip-notile";
                            }
                            else if (!flatBlock)
                            {
                                faceLog.mDecision = "skip-shaped";
                            }
                            else if (pDeco == NULL)
                            {
                                faceLog.mDecision = "skip-nores";
                            }
                            else if (tileIsObject(reinterpret_cast<const void*>(pDeco)) && !sDecoObjects)
                            {
                                faceLog.mDecision = "skip-object";
                            }
                            else if (tileIsObject(reinterpret_cast<const void*>(pDeco)) && !sDecoWalls)
                            {
                                faceLog.mDecision = "skip-deco-off";
                            }
                            else if (tileIsFoliage(pDeco))
                            {
                                faceLog.mDecision = "skip-foliage";
                            }
                            else if (!sDecoWalls)
                            {
                                faceLog.mDecision = "skip-deco-off";
                            }
                            else if (solidAt(nx, ny))
                            {
                                faceLog.mDecision = "skip-solid";
                            }
                        }
                        const bool decoObject = tileIsObject(reinterpret_cast<const void*>(pDeco));
                        const bool decoFace = sDecoWalls && flatBlock && pDeco != NULL &&
                                              (!decoObject || sDecoObjects) && !tileIsFoliage(pDeco) &&
                                              !solidAt(nx, ny);
                        if (!decoFace)
                        {
                            continue;
                        }
                        wordWall = true;
                        decoAccepted = true;
                        if (decoObject)
                        {
                            decoObjectFaces++;
                        }
                        else
                        {
                            decoWallsFilled++;
                        }
                    }
                    const bool noTile = (word & block_face::tile_idx_mask) == 0;
                    if (noTile)
                    {
                        wallsNoTile++;
                        if (!sCollisionWallFill)
                        {
                            continue;
                        }
                    }
                    if (gapFace)
                    {
                        wallsGap++;
                        recordDressed(x, y, static_cast<int>(level), f, word, 6);
                    }
                    if (wordWall)
                    {
                        // A neighbour with a flat lid fills the whole side, but a ramp or a part beside it only fills the
                        // part of the cell its own shape covers: the wall behind the rest is still in the open. A ramp
                        // is one of the gradient shapes (below 0xB4), a part is any other shape (up to 0xFB, 0xFC being
                        // "the slope is in the block above"). The balcony at (157,161) level 2 is such a part — its lid
                        // is a quarter of the cell — and the game's renderer culled the facade behind it as hidden, so
                        // the 3D view looked through a black rectangle at the sky under the balcony.
                        const u8 nbBits = pNext ? GET_SLOPE_BITS(pNext->mSlopeType) : 0;
                        const bool neighbourPartial = nbBits > 0 && nbBits < 0xFC;
                        if (solidAt(nx, ny) && !neighbourPartial)
                        {
                            faceLog.mDecision = "skip-solid";
                            continue;
                        }
                    }
                    // A shaped block that is not one of the nine partial shapes draws its walls as diagonals or
                    // trapezoids of its own; a flat wall here would be a second layer over the shape the game
                    // already made. A gradient ramp is the exception: its sides are built below from the slope.
                    // A diagonal wall's two vertical sides are ordinary flat walls and are rebuilt like one; its
                    // slanted face is handled after the side loop.
                    const bool diagWallBlock =
                        slopeBits >= DIAGONAL_WALL_UP_LEFT && slopeBits <= DIAGONAL_WALL_DOWN_RIGHT;
                    const bool diagSideFace = DiagonalWallSideFace(slopeBits, f);
                    if (!flatBlock && !gradientSlope)
                    {
                        faceLog.mDecision = "skip-shaped";
                        if (diagWallBlock && !diagSideFace)
                        {
                            continue;
                        }
                        if (after != before && !diagSideFace)
                        {
                            wallsOnSloped++;
                            continue;
                        }
                    }
                    // Per face, not per block: a block that drew its lid and lost one of its walls is a wall the
                    // player walks into with nothing to see either.
                    if (PortWorld3D::CoveredBox(before, after, faces[f].mBoxMin[0], faces[f].mBoxMax[0],
                                                faces[f].mBoxMin[1], faces[f].mBoxMax[1], faces[f].mBoxMin[2],
                                                faces[f].mBoxMax[2]))
                    {
                        faceLog.mDecision = "skip-covered";
                        continue;
                    }
                    // Each corner's height above the cell floor: a flat wall is full height at its top corners and at
                    // the floor at the bottom ones, a ramp side is the ramp's own height at that corner.
                    float cornerHOfFace[4];
                    for (int k = 0; k < 4; k++)
                    {
                        const float* corner = faces[f].mCorner[k];
                        const bool atTop = corner[2] >= z1 - 1e-4f;
                        cornerHOfFace[k] =
                            atTop ? cornerH[corner[1] > fy + 0.5f ? 1 : 0][corner[0] > fx + 0.5f ? 1 : 0] : 0.0f;
                    }
                    const float hTop[2] = {cornerHOfFace[0], cornerHOfFace[1]};
                    if (const char* pWallDbg = getenv("REG2_3D_WALLDBG"))
                    {
                        // REG2_3D_WALLDBG=x0,y0,x1,y1: what the capture held and whether the bake is about to add
                        // this wall face, so "this wall is drawn twice / clipped" is settled by numbers.
                        int dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;
                        if (sscanf(pWallDbg, "%d,%d,%d,%d", &dx0, &dy0, &dx1, &dy1) == 4 && x >= dx0 && x <= dx1 &&
                            y >= dy0 && y <= dy1)
                        {
                            fprintf(stderr, "[walldbg] %d,%d lvl %u side %d word %04x tile %u mode %d slope %02x "
                                    "captured %d covered %d after-before %d\n",
                                    x, y, static_cast<unsigned>(level), f, word, word & block_face::tile_idx_mask,
                                    (word >> 13) & 7, pBlock->mSlopeType, PortWorld3D::CapturedCount(),
                                    (int)PortWorld3D::CoveredBox(before, after, faces[f].mBoxMin[0],
                                                                 faces[f].mBoxMax[0], faces[f].mBoxMin[1],
                                                                 faces[f].mBoxMax[1], faces[f].mBoxMin[2],
                                                                 faces[f].mBoxMax[2]),
                                    after - before);
                        }
                    }
                    if (gradientSlope && cornerHOfFace[0] < 0.02f && cornerHOfFace[1] < 0.02f &&
                        cornerHOfFace[2] < 0.02f && cornerHOfFace[3] < 0.02f)
                    {
                        continue;  // the ramp meets the cell floor along this side: nothing to close
                    }
                    // Only a face the map gives a tile of its own has a mode to obey: with tile 0 the three bits
                    // are not a rotation of anything, and the tile borrowed from the neighbour comes round the
                    // way that neighbour put it.
                    int faceMode = (word & block_face::tile_idx_mask) != 0 ? ((word >> 13) & 7) : 0;
                    const STexture* pFace = (word & block_face::tile_idx_mask) != 0 ? faceTexture(word) : NULL;
                    // A wall word with no tile is the map's invisible collision wall: the original draws nothing
                    // there (a top-down view never sees a wall face anyway), and the fill below borrows a tile for
                    // it so the 3D camera does not look through a hole. Along the outermost ring of the map that
                    // fill builds a wall right round the world, which the top-down view never had: the border cells
                    // (water, a cell wide) carry exactly such a wall word all the way round (turn 259). Beyond the
                    // ring there is nothing to see through, so these stay invisible.
                    if (!pFace && (x == 0 || y == 0 || x == 255 || y == 255))
                    {
                        faceLog.mDecision = "skip-border";
                        continue;
                    }
                    // A ramp side the ramp itself has no word for is stored on the cell beside it, as that cell's
                    // face pointing back at the ramp: same plane, and the tile and its rotation come from there.
                    // A collision face with no tile first borrows from another wall of its own block (option B);
                    // the neighbour and then the map's most common wall tile stand behind it.
                    if (!pFace)
                    {
                        bool collisionFace = false;
                        if (noTile)
                        {
                            pFace = sameBlockFaceTexture(f);
                            if (pFace)
                            {
                                collisionWallsSameBlock++;
                                collisionFace = true;
                                recordDressed(x, y, static_cast<int>(level), f, word, 7);
                            }
                        }
                        if (!pFace)
                        {
                            pFace = neighbourFaceTexture(f);
                            if (pFace)
                            {
                                wallsBorrowed++;
                                if (noTile)
                                {
                                    collisionWallsNeighbour++;
                                    collisionFace = true;
                                }
                                recordDressed(x, y, static_cast<int>(level), f, word, 3);
                            }
                            else if (pFallbackWall)
                            {
                                pFace = pFallbackWall;
                                wallsFallback++;
                                if (noTile)
                                {
                                    collisionWallsFallback++;
                                    collisionFace = true;
                                }
                                recordDressed(x, y, static_cast<int>(level), f, word, 4);
                            }
                            else
                            {
                                faceLog.mDecision = "skip-noart";
                                continue;
                            }
                        }
                        if (collisionFace)
                        {
                            collisionWallsFilled++;
                        }
                    }
                    // A flat wall takes the tile exactly the way the game draws that face: its side's flag table and
                    // the driver's transform over the game's corner order (TileFaceUv). A ramp side has no such
                    // picture to copy — its tile is stretched over a trapezoid — so it keeps the height-based v.
                    float faceUvAll[4][2];
                    if (flatBlock || diagSideFace)
                    {
                        // A word without a tile of its own has no mode to obey: the tile this face borrows comes
                        // round unrotated, as it always did.
                        TileFaceUv(f, (word & block_face::tile_idx_mask) != 0 ? word : static_cast<u16>(0), faceUvAll);
                    }
                    else
                    {
                        static const float kBase[4][2] = {{0.5f, 0.5f}, {63.5f, 0.5f}, {63.5f, 63.5f}, {0.5f, 63.5f}};
                        for (int k = 0; k < 4; k++)
                        {
                            faceUvAll[k][0] = kBase[k][0];
                            faceUvAll[k][1] = 63.5f - cornerHOfFace[k] * 63.0f;
                            TileUv(faceMode, faceUvAll[k][0], faceUvAll[k][1]);
                        }
                    }
                    // A gap face the collision asked for: remembered so the collision gaps can be settled against the
                    // whole capture once the level loop is done (the neighbour that owns this boundary may be visited
                    // later and draw it itself).
                    const int gapTriFrom = gapFace ? PortWorld3D::CapturedCount() : -1;
                    for (int t = 0; t < 2; t++)
                    {
                        float world[3][3];
                        float faceUv[3][2];
                        for (int c = 0; c < 3; c++)
                        {
                            const int corner = cornerIndex[t][c];
                            for (int a = 0; a < 3; a++)
                            {
                                world[c][a] = faces[f].mCorner[corner][a];
                            }
                            world[c][2] = z0 + cornerHOfFace[corner];
                            faceUv[c][0] = faceUvAll[corner][0];
                            faceUv[c][1] = faceUvAll[corner][1];
                        }
                        // A ramp side that reaches the floor at one corner is a triangle: the other half of the
                        // quad has no area, and a zero triangle is dropped by the mesh builder anyway.
                        const float e1[3] = {world[1][0] - world[0][0], world[1][1] - world[0][1],
                                             world[1][2] - world[0][2]};
                        const float e2[3] = {world[2][0] - world[0][0], world[2][1] - world[0][1],
                                             world[2][2] - world[0][2]};
                        const float cx = e1[1] * e2[2] - e1[2] * e2[1];
                        const float cy = e1[2] * e2[0] - e1[0] * e2[2];
                        const float cz = e1[0] * e2[1] - e1[1] * e2[0];
                        if (cx * cx + cy * cy + cz * cz < 1e-8f)
                        {
                            continue;
                        }
                        PortWorld3D::SetCaptureFromBake(true);
                        PortWorld3D::CaptureTriangle(pFace, world, faceUv, tileCutOut(pFace));
                        PortWorld3D::SetCaptureFromBake(false);
                        repairedFaces++;
                        repairedWalls++;
                        faceLog.mDecision = noTile ? "nofill" : (decoAccepted ? "deco" : "wall");
                    }
                    if (gapFace && PortWorld3D::CapturedCount() > gapTriFrom)
                    {
                        const int axis = f < 2 ? 0 : 1;
                        const int plane = f == 0 ? x : f == 1 ? x + 1 : f == 2 ? y : y + 1;
                        const int along = f < 2 ? y : x;
                        PortWorld3D::AddGapRange(gapTriFrom, PortWorld3D::CapturedCount(), axis, plane, along,
                                                 static_cast<int>(level));
                    }
                }
                // The slanted face of a diagonal wall block (0xB4..0xC0): MapRenderer::DrawDiagonal*Face draws one
                // vertical quad along the cell's diagonal, from the left word (up-left, down-left) or the right
                // word (up-right, down-right), and draws nothing when that word has tile 0. A collision word with
                // no tile is dressed here like a flat wall, with the diagonal's own UV table and corner order.
                if (sCollisionWallFill && slopeBits >= DIAGONAL_WALL_UP_LEFT &&
                    slopeBits <= DIAGONAL_WALL_DOWN_RIGHT)
                {
                    const bool leftDiag =
                        slopeBits == DIAGONAL_WALL_UP_LEFT || slopeBits == DIAGONAL_WALL_DOWN_LEFT;
                    const u16 diagWord = leftDiag ? pBlock->mLeft : pBlock->mRight;
                    if (faceCollides(diagWord) && (diagWord & block_face::tile_idx_mask) == 0 &&
                        !(x == 0 || y == 0 || x == 255 || y == 255))
                    {
                        const int diagSide = leftDiag ? 0 : 1;
                        const STexture* pFace = sameBlockFaceTexture(diagSide);
                        int reason = 7;
                        if (pFace)
                        {
                            collisionWallsSameBlock++;
                        }
                        else if ((pFace = neighbourFaceTexture(diagSide)) != NULL)
                        {
                            wallsBorrowed++;
                            collisionWallsNeighbour++;
                            reason = 3;
                        }
                        else if (pFallbackWall)
                        {
                            pFace = pFallbackWall;
                            wallsFallback++;
                            collisionWallsFallback++;
                            reason = 4;
                        }
                        if (pFace)
                        {
                            collisionWallsFilled++;
                            recordDressed(x, y, static_cast<int>(level), 4, diagWord, reason);
                            float uv[4][2] = {{0.5f, 0.5f}, {63.5f, 0.5f}, {63.5f, 63.5f}, {0.5f, 63.5f}};
                            ApplyTileFlags(leftDiag ? kTileFlagsDiagLeft[0] : kTileFlagsDiagRight[0], uv);
                            // Corner order is the game's own: the order each DrawDiagonal*Face projects them in.
                            float world[4][3];
                            if (slopeBits == DIAGONAL_WALL_UP_LEFT)
                            {
                                world[0][0] = fx + 1.0f; world[0][1] = fy;        world[0][2] = z0;
                                world[1][0] = fx + 1.0f; world[1][1] = fy;        world[1][2] = z1;
                                world[2][0] = fx;        world[2][1] = fy + 1.0f; world[2][2] = z1;
                                world[3][0] = fx;        world[3][1] = fy + 1.0f; world[3][2] = z0;
                            }
                            else if (slopeBits == DIAGONAL_WALL_UP_RIGHT)
                            {
                                world[0][0] = fx;        world[0][1] = fy;        world[0][2] = z1;
                                world[1][0] = fx;        world[1][1] = fy;        world[1][2] = z0;
                                world[2][0] = fx + 1.0f; world[2][1] = fy + 1.0f; world[2][2] = z0;
                                world[3][0] = fx + 1.0f; world[3][1] = fy + 1.0f; world[3][2] = z1;
                            }
                            else if (slopeBits == DIAGONAL_WALL_DOWN_LEFT)
                            {
                                world[0][0] = fx;        world[0][1] = fy;        world[0][2] = z0;
                                world[1][0] = fx;        world[1][1] = fy;        world[1][2] = z1;
                                world[2][0] = fx + 1.0f; world[2][1] = fy + 1.0f; world[2][2] = z1;
                                world[3][0] = fx + 1.0f; world[3][1] = fy + 1.0f; world[3][2] = z0;
                            }
                            else
                            {
                                world[0][0] = fx + 1.0f; world[0][1] = fy;        world[0][2] = z1;
                                world[1][0] = fx + 1.0f; world[1][1] = fy;        world[1][2] = z0;
                                world[2][0] = fx;        world[2][1] = fy + 1.0f; world[2][2] = z0;
                                world[3][0] = fx;        world[3][1] = fy + 1.0f; world[3][2] = z1;
                            }
                            static const int kDiagTri[2][3] = {{0, 1, 2}, {0, 2, 3}};
                            for (int t = 0; t < 2; t++)
                            {
                                float triWorld[3][3];
                                float triUv[3][2];
                                for (int c = 0; c < 3; c++)
                                {
                                    const int corner = kDiagTri[t][c];
                                    for (int a = 0; a < 3; a++)
                                    {
                                        triWorld[c][a] = world[corner][a];
                                    }
                                    triUv[c][0] = uv[corner][0];
                                    triUv[c][1] = uv[corner][1];
                                }
                                PortWorld3D::SetCaptureFromBake(true);
                                PortWorld3D::CaptureTriangle(pFace, triWorld, triUv, tileCutOut(pFace));
                                PortWorld3D::SetCaptureFromBake(false);
                                repairedFaces++;
                                repairedWalls++;
                            }
                        }
                    }
                }
                // The lid as well, and only for a flat block: the game's renderer drops the tops its own projection
                // cannot see, cell by cell, so a street can lose single cells while its neighbours are drawn.
                if (pBlock->mLid && (pBlock->mLid & block_face::tile_idx_mask) == 0)
                {
                    lidsNoTile++;
                }
                const bool lidHasTile = (pBlock->mLid & block_face::tile_idx_mask) != 0;
                // An invisible lid standing on a solid block, or lying under another block (the road under a
                // bridge, hidden from the top-down camera that never saw it), is a floor the map left undrawn; one
                // floating in the air is a blocker the original never showed, and giving it a tile puts a roof over
                // a courtyard. Only the first two kinds borrow a tile from their neighbours.
                const gmp_block_info* pAbove =
                    level < 7 ? gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y),
                                                           static_cast<u8>(level + 1))
                              : NULL;
                const bool covered = pAbove && (pAbove->mLid || pAbove->mLeft || pAbove->mRight || pAbove->mTop ||
                                                pAbove->mBottom || GET_SLOPE_BITS(pAbove->mSlopeType) != 0);
                const bool lidBorrows = pBlock->mLid != 0 && !lidHasTile && flatBlock &&
                                        ((pBelow && pBelow->mLid != 0) || covered);
                // A solid ground block the map gives no lid word at all: the top-down view paints nothing there (a
                // connector under a bridge or through a building has no tile of its own in the 2D map), yet the
                // block is walkable ground, so in 3D it is a hole in the floor. Its tile comes from the ceiling
                // above: the first block over it that does have a lid tile — the deck or the roof that hides the
                // connector from the original camera in the first place.
                const bool groundNoLid =
                    flatBlock && pBlock->mLid == 0 && GET_BLOCK_TYPE(pBlock->mSlopeType) != AIR;
                // A block without a lid word that sits *inside* a deck — an AIR-type cell of a connector or a bridge
                // whose floor the original map never paints, because the top-down camera cannot see it under the
                // deck — is a hole in that floor in 3D. The tile is copied from the ceiling above (the block that
                // hides it from the camera), one level below it, exactly as for a lidless ground block.
                bool deckNoLid = false;
                if (!groundNoLid && flatBlock && pBlock->mLid == 0 && GET_BLOCK_TYPE(pBlock->mSlopeType) == AIR)
                {
                    const gmp_block_info* pLeft = x > 0 ? gMap_0x370->GetBlockOrNull(static_cast<u8>(x - 1),
                                                                                      static_cast<u8>(y),
                                                                                      static_cast<u8>(level))
                                                        : NULL;
                    const gmp_block_info* pRight = x < 255 ? gMap_0x370->GetBlockOrNull(static_cast<u8>(x + 1),
                                                                                         static_cast<u8>(y),
                                                                                         static_cast<u8>(level))
                                                           : NULL;
                    const gmp_block_info* pUp2 = y > 0 ? gMap_0x370->GetBlockOrNull(static_cast<u8>(x),
                                                                                    static_cast<u8>(y - 1),
                                                                                    static_cast<u8>(level))
                                                       : NULL;
                    const gmp_block_info* pDown = y < 255 ? gMap_0x370->GetBlockOrNull(static_cast<u8>(x),
                                                                                       static_cast<u8>(y + 1),
                                                                                       static_cast<u8>(level))
                                                          : NULL;
                    const int deckNeighbours =
                        (pLeft && (pLeft->mLid & block_face::tile_idx_mask) != 0) +
                        (pRight && (pRight->mLid & block_face::tile_idx_mask) != 0) +
                        (pUp2 && (pUp2->mLid & block_face::tile_idx_mask) != 0) +
                        (pDown && (pDown->mLid & block_face::tile_idx_mask) != 0);
                    const bool walls = (pBlock->mLeft | pBlock->mRight | pBlock->mTop | pBlock->mBottom) != 0;
                    deckNoLid = walls && deckNeighbours >= 2 &&
                                !PortWorld3D::CoveredBox(before, after, fx, fx + 1.0f, fy, fy + 1.0f, z1 - 0.03f,
                                                         z1 + 0.03f);
                }
                const gmp_block_info* pCeiling = NULL;
                if (groundNoLid || deckNoLid)
                {
                    for (u32 up = level + 1; up < 8 && pCeiling == NULL; up++)
                    {
                        const gmp_block_info* pUp = gMap_0x370->GetBlockOrNull(
                            static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(up));
                        if (pUp && (pUp->mLid & block_face::tile_idx_mask) != 0)
                        {
                            const STexture* pUpLid = faceTexture(pUp->mLid);
                            if (pUpLid && !tileIsFoliage(pUpLid))
                            {
                                pCeiling = pUp;
                            }
                        }
                    }
                }
                const bool lidFromCeiling = (groundNoLid || deckNoLid) && pCeiling != NULL;
                // side 5 in REG2_3D_FACEDUMP: a flat block with a lid tile — "lid" when this bake added the top,
                // "skip-lid" when it did not (the game's own capture drew it, or the block is shaped).
                struct LidLog
                {
                    FILE* mFile;
                    int mX, mY, mLevel;
                    u16 mWord;
                    u8 mSlope;
                    const char* mDecision;
                    ~LidLog()
                    {
                        if (mFile)
                        {
                            fprintf(mFile, "%d,%d,%d,5,%04x,%02x,0000,%s\n", mX, mY, mLevel, mWord, mSlope,
                                    mDecision);
                        }
                    }
                };
                LidLog lidLog = {sFaceDump != NULL && flatBlock && lidHasTile ? sFaceDump : NULL,
                                 x,
                                 y,
                                 static_cast<int>(level),
                                 pBlock->mLid,
                                 pBlock->mSlopeType,
                                 "skip-lid"};
                if ((lidHasTile || lidBorrows || lidFromCeiling) && flatBlock &&
                    !PortWorld3D::CoveredBox(before, after, fx, fx + 1.0f, fy, fy + 1.0f, z1 - 0.03f, z1 + 0.03f))
                {
                    liddedFlatMissing++;
                    lidLog.mDecision = "lid";
                    const STexture* pLid =
                        lidHasTile ? faceTexture(pBlock->mLid)
                                   : (lidFromCeiling ? faceTexture(pCeiling->mLid)
                                                     : neighbourLidTexture(pBlock->mArrows != 0));
                    if (pLid && lidFromCeiling)
                    {
                        lidsCeiling++;
                        recordDressed(x, y, static_cast<int>(level), 4, pCeiling->mLid, 5);
                    }
                    else if (!pLid && lidFromCeiling)
                    {
                        pLid = neighbourLidTexture(pBlock->mArrows != 0);
                        if (pLid)
                        {
                            lidsCeilingBorrowed++;
                            recordDressed(x, y, static_cast<int>(level), 4, pCeiling->mLid, 3);
                        }
                        else
                        {
                            pLid = pFallbackLid;
                            if (pLid)
                            {
                                lidsCeilingBorrowed++;
                                recordDressed(x, y, static_cast<int>(level), 4, pCeiling->mLid, 4);
                            }
                        }
                    }
                    else if (pLid && !lidHasTile)
                    {
                        lidsBorrowed++;
                        recordDressed(x, y, static_cast<int>(level), 4, pBlock->mLid, 3);
                    }
                    else if (!pLid && lidBorrows)
                    {
                        pLid = pFallbackLid;
                        if (pLid)
                        {
                            lidsFallback++;
                            recordDressed(x, y, static_cast<int>(level), 4, pBlock->mLid, 4);
                        }
                    }
                    else if (!pLid && !lidBorrows)
                    {
                        // A lid tile the map names but the texture cache cannot give: the map's own tile, unresolved.
                        recordDressed(x, y, static_cast<int>(level), 4, pBlock->mLid, 2);
                    }
                    if (pLid)
                    {
                        // A lid borrows the neighbour's tile when it has none of its own, and then its mode is not a
                        // rotation of anything: the plain square, as before.
                        const u16 lidWord = lidHasTile ? pBlock->mLid : static_cast<u16>(0);
                        float lidUvAll[4][2];
                        TileFaceUv(4, lidWord, lidUvAll);
                        const float lidWorld[2][3][3] = {{{fx, fy, z1}, {fx + 1.0f, fy, z1}, {fx + 1.0f, fy + 1.0f, z1}},
                                                         {{fx, fy, z1}, {fx + 1.0f, fy + 1.0f, z1}, {fx, fy + 1.0f, z1}}};
                        const int lidCorner[2][3] = {{0, 1, 2}, {0, 2, 3}};
                        for (int t = 0; t < 2; t++)
                        {
                            float lidUv[3][2];
                            for (int c = 0; c < 3; c++)
                            {
                                lidUv[c][0] = lidUvAll[lidCorner[t][c]][0];
                                lidUv[c][1] = lidUvAll[lidCorner[t][c]][1];
                            }
                            PortWorld3D::CaptureTriangle(pLid, lidWorld[t], lidUv, tileCutOut(pLid));
                            repairedFaces++;
                            repairedLids++;
                        }
                    }
                }
                // Every lid is a floor the top-down view paints from above; the map stores no bottom face for it,
                // so seen from below the block shows its back or nothing at all. The bake gives each lid an inverted
                // copy of itself at the block's own bottom (z0), drawn with the lid's own tile — the ceiling over
                // whatever the space under it is. The three narrow rules this replaces (an overhang with floors
                // around it, a deck whose column reaches the ground, the lid-only middle of a deck over a passage)
                // missed everything else: the closed walkway of wil at 202..207,157..162 hangs two storeys over a
                // gap the map has no ground in, so no "ground under the column" test can find the street it spans,
                // and from below it was open to the sky.
                // The only question left is whether there is room right under the block: a lid or a ramp on the
                // storey below is a floor at the same height (stacked storeys have no space between them), anything
                // else — a wall storey, an air block, the map's void over the canal — leaves room under the lid.
                // A lid whose tile is object art (the overhead wires, a hanging lamp, a sign) is an overlay, not
                // mass: the block is not a ceiling and has no underside. Giving it one put a second copy of the
                // wire tile on a downward quad at the block's bottom — seen from the street as loose scraps of
                // cable floating in the air, while the top-down view never shows the bottom of a cell at all.
                const bool lidIsObject =
                    (pBlock->mLid & block_face::tile_idx_mask) != 0 && tileIsObject(faceTexture(pBlock->mLid));
                const bool openUnder =
                    pBelow == NULL || (pBelow->mLid == 0 && !IS_GRADIENT_SLOPE(pBelow->mSlopeType));
                const bool diagonalShape = slopeBits >= DIAGONAL_WALL_UP_LEFT && slopeBits < PARTIAL_BLOCK_LEFT;
                const float underX0 = partialShape ? partX0 : 0.0f;
                const float underX1 = partialShape ? partX1 : 1.0f;
                const float underY0 = partialShape ? partY0 : 0.0f;
                const float underY1 = partialShape ? partY1 : 1.0f;
                // Off by default since turn 561 (diagnostic opt-in REG2_3D_UNDERSIDES=1): a lid is a one-sided
                // surface the map does not give a floor face on the block below.
                if (sUnderSides && !lidIsObject && hasTop && level > 1 && openUnder &&
                    !PortWorld3D::CoveredBox(before, after, fx + underX0, fx + underX1, fy + underY0, fy + underY1,
                                             z0 - 0.03f, z0 + 0.03f))
                {
                    const STexture* pUnder =
                        (pBlock->mLid & block_face::tile_idx_mask) != 0 ? faceTexture(pBlock->mLid) : NULL;
                    if (!pUnder)
                    {
                        pUnder = neighbourLidTexture(false);
                    }
                    if (!pUnder)
                    {
                        pUnder = pFallbackLid;
                    }
                    if (pUnder)
                    {
                        const int underMode =
                            (pBlock->mLid & block_face::tile_idx_mask) != 0 ? ((pBlock->mLid >> 13) & 7) : 0;
                        // The underside covers the block's own footprint — the whole cell for an ordinary block, the
                        // partial shape's rectangle for a shaped one — and samples the lid tile over the same
                        // sub-rectangle the lid would, so a sign slab's soffit is the size of the slab and not the
                        // whole cell.
                        const float ux0 = fx + underX0, ux1 = fx + underX1;
                        const float uy0 = fy + underY0, uy1 = fy + underY1;
                        const float u0 = 0.5f + underX0 * 63.0f, u1 = 0.5f + underX1 * 63.0f;
                        const float v0 = 0.5f + underY0 * 63.0f, v1 = 0.5f + underY1 * 63.0f;
                        // Corners in the order a down-facing winding runs: (x0,y0), (x0,y1), (x1,y1), (x1,y0).
                        const float underCorner[4][3] = {
                            {ux0, uy0, z0}, {ux0, uy1, z0}, {ux1, uy1, z0}, {ux1, uy0, z0}};
                        const float underUvFull[4][2] = {{u0, v0}, {u0, v1}, {u1, v1}, {u1, v0}};
                        // A diagonal block's lid is not the cell square: the game draws the half its diagonal keeps
                        // (MapRenderer::draw_lid's sDiagonalLidType — up-right keeps (x0,y0)(x1,y1)(x0,y1), down-left
                        // (x0,y0)(x1,y0)(x1,y1), down-right (x0,y1)(x0,y0)(x1,y0), up-left the whole cell). The
                        // underside is the same half facing down: a square quad under a diagonal shape hung out of
                        // the shape on two sides.
                        int underTri[2][3] = {{0, 1, 2}, {0, 2, 3}};
                        int underTriCount = 2;
                        if (diagonalShape)
                        {
                            switch (slopeBits)
                            {
                                case DIAGONAL_WALL_UP_RIGHT:
                                case TRIANGULAR_SIDES_DIAGONAL_UP_RIGHT:
                                    underTriCount = 1;
                                    underTri[0][0] = 0, underTri[0][1] = 1, underTri[0][2] = 2;
                                    break;
                                case DIAGONAL_WALL_DOWN_LEFT:
                                case TRIANGULAR_SIDES_DIAGONAL_DOWN_LEFT:
                                    underTriCount = 1;
                                    underTri[0][0] = 0, underTri[0][1] = 2, underTri[0][2] = 3;
                                    break;
                                case DIAGONAL_WALL_DOWN_RIGHT:
                                case TRIANGULAR_SIDES_DIAGONAL_DOWN_RIGHT:
                                    underTriCount = 1;
                                    underTri[0][0] = 0, underTri[0][1] = 1, underTri[0][2] = 3;
                                    break;
                                default:
                                    break;  // up-left: the game draws the whole cell, and so does the underside
                            }
                        }
                        for (int t = 0; t < underTriCount; t++)
                        {
                            float underWorld[3][3];
                            float underUv[3][2];
                            for (int c = 0; c < 3; c++)
                            {
                                const int corner = underTri[t][c];
                                for (int k = 0; k < 3; k++)
                                {
                                    underWorld[c][k] = underCorner[corner][k];
                                }
                                underUv[c][0] = underUvFull[corner][0];
                                underUv[c][1] = underUvFull[corner][1];
                                TileUv(underMode, underUv[c][0], underUv[c][1]);
                            }
                            PortWorld3D::CaptureTriangle(pUnder, underWorld, underUv, tileCutOut(pUnder));
                            repairedFaces++;
                            undersides++;
                        }
                    }
                }
                if (repairedFaces != repairedBefore)
                {
                    repairedCells++;
                }
                // Off by default since turn 561 (diagnostic opt-in REG2_3D_PAVECELLS=1): paving adds a horizontal
                // plane to an empty cell of the walking level. REG2_3D_NOPAVECELLS=1 still forces it off.
                // A cell over water is not a missing floor: paving it laid a borrowed tile from the previous cell as
                // a floating plane over the sea beside every bridge. Only solid ground below is a hole to fill.
                const STexture* pBelowLid =
                    pBelow && (pBelow->mLid & block_face::tile_idx_mask) != 0 ? faceTexture(pBelow->mLid) : NULL;
                const bool belowWater = pBelowLid && PortWorld3D::IsWaterTexture(pBelowLid);
                if (sPaveCells && level == 1 && !pBlock->mLid && after == before && prevTexture && pBelow &&
                    pBelow->mLid && !belowWater)
                {
                    const float z = static_cast<float>(level) + 0.97f;
                    const float world[3][3] = {{static_cast<float>(x), static_cast<float>(y), z},
                                               {static_cast<float>(x) + 1.0f, static_cast<float>(y), z},
                                               {static_cast<float>(x) + 1.0f, static_cast<float>(y) + 1.0f, z}};
                    const float world2[3][3] = {{static_cast<float>(x), static_cast<float>(y), z},
                                                {static_cast<float>(x) + 1.0f, static_cast<float>(y) + 1.0f, z},
                                                {static_cast<float>(x), static_cast<float>(y) + 1.0f, z}};
                    const float uv[3][2] = {{0.0f, 0.0f}, {64.0f, 0.0f}, {64.0f, 64.0f}};
                    const float uv2[3][2] = {{0.0f, 0.0f}, {64.0f, 64.0f}, {0.0f, 64.0f}};
                    PortWorld3D::CaptureTriangle(prevTexture, world, uv, tileCutOut(prevTexture));
                    PortWorld3D::CaptureTriangle(prevTexture, world2, uv2, tileCutOut(prevTexture));
                    paved++;
                }
                const size_t cell = (static_cast<size_t>(level) * 256u + static_cast<size_t>(y)) * 256u +
                                    static_cast<size_t>(x);
                if (pBlock->mLid && !tileIsObject(reinterpret_cast<const void*>(resolveTile(static_cast<u16>(pBlock->mLid)))))
                {
                    sSolidBits[cell >> 3] |= static_cast<unsigned char>(1u << (cell & 7));
                    lidded++;
                    if (after == before)
                    {
                        liddedWithoutGeometry++;
                        if (liddedWithoutGeometry <= 12)
                        {
                            fprintf(stderr, "[render3d] no geometry: lid %d, level %d at %d,%d\n", pBlock->mLid,
                                    static_cast<int>(level), x, y);
                        }
                    }
                }
                else if (after == before)
                {
                    // Solid but without a lid draws its walls only where a neighbour's face shows.
                    if (pBlock->mLeft == 0 && pBlock->mRight == 0 && pBlock->mTop == 0 && pBlock->mBottom == 0 &&
                        pBlock->mSlopeType == 0)
                    {
                        exempt++;
                    }
                    else
                    {
                        blanksWithoutGeometry++;
                        if (blanksWithoutGeometry <= 8)
                        {
                            fprintf(stderr,
                                    "[render3d] no geometry: faces L %04x R %04x T %04x B %04x slope %02x, level %d at "
                                    "%d,%d\n",
                                    pBlock->mLeft, pBlock->mRight, pBlock->mTop, pBlock->mBottom, pBlock->mSlopeType,
                                    static_cast<int>(level), x, y);
                        }
                    }
                }
            }
        }
        // Which levels actually made it into the mesh: an interior floor that never arrives shows up here as a level
        // with almost no triangles, and that is what turns into a hole the camera can see into.
        fprintf(stderr, "[render3d] bake level %u: %d triangles, %d empty cells paved from a neighbour\n", level,
                PortWorld3D::CapturedCount() - levelStart, paved);
    }
    PortWorld3D::EndCapture();
    // The collision gaps settle now that every block of every level has been captured: one the neighbour across the
    // boundary drew itself is dropped (a second coincident face would z-fight), the rest stay.
    {
        const int dropped = PortWorld3D::FinalizeWallGaps();
        if (dropped > 0)
        {
            fprintf(stderr, "[render3d] collision walls: %d triangles dropped off boundaries the game drew itself\n",
                    dropped);
        }
    }
    // The carriageway stays at the pavement's own height: the 3D view keeps the map's geometry exactly as the map has
    // it, so a dropped road can never open a seam against a wall foot or a ramp. REG2_3D_KERB=1 brings the old drop
    // back for comparison only.
    {
        const float drop = getenv("REG2_3D_KERB") ? kKerbDrop : 0.0f;
        const int moved = PortWorld3D::LowerRoadSurfaces(drop, &RoadCell);
        sKerbDrop = moved > 0 ? drop : 0.0f;
        fprintf(stderr, "[render3d] kerb: %d road triangles lowered by %.3f\n", moved, drop);
    }
    // The map's cut-out object lids (a hanging lamp, an awning, a street sign, the overhead cables) stay flat on the
    // map, exactly where and how the top-down view draws them. They used to be stood up against the wall they hang
    // from, which turned the art 90 degrees and lifted it off the map in 3D; the top-down picture is the reference
    // for every decorative sprite, so no such transform is applied here.
    // The tree blocks become tree models: the map builds a tree from a 2x2 footprint of flat foliage lids with a
    // sloped foliage crown above them, so each 2x2 footprint gets one tree standing on the highest surface below it,
    // sized from the top of the crown it replaces. A little per-tree variation of scale and turn keeps a row of trees
    // from looking stamped, while the footprint and the ground contact stay exact.
    {
        struct Footprint
        {
            int mMinLevel, mMaxLevel;
        };
        std::map<std::pair<int, int>, Footprint> footprint;
        for (size_t i = 0; i < treeCells.size(); i++)
        {
            const std::pair<int, int> key(treeCells[i].mX, treeCells[i].mY);
            std::map<std::pair<int, int>, Footprint>::iterator it = footprint.find(key);
            if (it == footprint.end())
            {
                Footprint f;
                f.mMinLevel = treeCells[i].mLevel;
                f.mMaxLevel = treeCells[i].mLevel;
                footprint[key] = f;
            }
            else
            {
                if (treeCells[i].mLevel < it->second.mMinLevel) it->second.mMinLevel = treeCells[i].mLevel;
                if (treeCells[i].mLevel > it->second.mMaxLevel) it->second.mMaxLevel = treeCells[i].mLevel;
            }
        }
        std::vector<PortWorld3D::MapTree> trees;
        std::map<std::pair<int, int>, bool> used;
        for (std::map<std::pair<int, int>, Footprint>::const_iterator it = footprint.begin(); it != footprint.end();
             ++it)
        {
            if (used.count(it->first))
            {
                continue;
            }
            const int ax = it->first.first, ay = it->first.second;
            int minX = ax, maxX = ax, minY = ay, maxY = ay;
            int minLevel = it->second.mMinLevel, maxLevel = it->second.mMaxLevel;
            for (int dy = 0; dy <= 1; dy++)
            {
                for (int dx = 0; dx <= 1; dx++)
                {
                    const std::pair<int, int> key(ax + dx, ay + dy);
                    const std::map<std::pair<int, int>, Footprint>::const_iterator jt = footprint.find(key);
                    if (jt == footprint.end() || used.count(key))
                    {
                        continue;
                    }
                    used[key] = true;
                    if (key.first < minX) minX = key.first;
                    if (key.first > maxX) maxX = key.first;
                    if (key.second < minY) minY = key.second;
                    if (key.second > maxY) maxY = key.second;
                    if (jt->second.mMinLevel < minLevel) minLevel = jt->second.mMinLevel;
                    if (jt->second.mMaxLevel > maxLevel) maxLevel = jt->second.mMaxLevel;
                }
            }
            float groundZ = static_cast<float>(minLevel);
            for (int l = minLevel - 1; l >= 0; l--)
            {
                const gmp_block_info* pG = gMap_0x370->GetBlockOrNull(static_cast<u8>(minX), static_cast<u8>(minY),
                                                                      static_cast<u8>(l));
                if (pG && !blockIsTree(pG) && (pG->mLid != 0 || IS_GRADIENT_SLOPE(pG->mSlopeType)))
                {
                    groundZ = static_cast<float>(l) + 1.0f;
                    break;
                }
            }
            // The tree model is about 2.25 cells tall at scale 1: the crown's top level sets the height the tree
            // should reach, so the replacement keeps the map's own silhouette (a street tree and a tall dockside tree
            // stay different heights).
            float scale = (static_cast<float>(maxLevel + 1) + 0.10f - groundZ) / 2.25f;
            if (scale < 0.40f) scale = 0.40f;
            if (scale > 1.35f) scale = 1.35f;
            const unsigned int hash = static_cast<unsigned int>(ax) * 73856093u ^
                                      static_cast<unsigned int>(ay) * 19349663u ^
                                      static_cast<unsigned int>(maxLevel) * 83492791u;
            scale *= 0.94f + 0.12f * static_cast<float>(hash & 255u) / 255.0f;
            const float angle = static_cast<float>((hash >> 8) & 1023u) * (6.28318531f / 1024.0f);
            PortWorld3D::MapTree tree;
            tree.mX = (static_cast<float>(minX + maxX) + 1.0f) * 0.5f;
            tree.mY = (static_cast<float>(minY + maxY) + 1.0f) * 0.5f;
            tree.mZ = groundZ;
            tree.mScale = scale;
            tree.mAngle = angle;
            tree.mVariant = 0;
            trees.push_back(tree);
        }
        PortWorld3D::SetMapTrees(trees.empty() ? NULL : &trees[0], static_cast<int>(trees.size()));
        fprintf(stderr, "[render3d] tree models: %d foliage blocks -> %d trees\n", static_cast<int>(treeCells.size()),
                static_cast<int>(trees.size()));
    }
    PortWorld3D::SetSolidBits(sSolidBits, sizeof(sSolidBits));
    fprintf(stderr,
            "[render3d] faces rebuilt from the block data: %d (%d wall triangles, %d lid triangles) on %d blocks; "
            "lidded blocks: %d flat, %d sloped, %d flat without their top; %d wall triangles on sloped blocks; "
            "%d wall faces and %d lids have no tile at all; %d walls and %d lids rebuilt with a neighbour's tile, "
            "%d walls and %d lids with the map's most common one; %d lidless ground floors filled from the ceiling "
            "above (%d of them with a neighbour's tile instead); %d facade gaps closed from the wall beside them; "
            "%d undersides; %d of the faces this bake built carry a tile the game draws with a cut-out (the same "
            "flag the game's own capture sets, so their transparent pixels stay transparent)\n",
            repairedFaces, repairedWalls, repairedLids, repairedCells, liddedFlat, liddedSloped, liddedFlatMissing,
            wallsOnSloped, wallsNoTile, lidsNoTile, wallsBorrowed, lidsBorrowed, wallsFallback, lidsFallback,
            lidsCeiling, lidsCeilingBorrowed, wallsGap, undersides, sCutOutFaces);
    if (sCollisionWallFill)
    {
        fprintf(stderr,
                "[render3d] collision walls with no tile: %d textured (%d from another wall of the block, %d from a "
                "neighbour, %d from the map's most common wall tile)\n",
                collisionWallsFilled, collisionWallsSameBlock, collisionWallsNeighbour, collisionWallsFallback);
    }
    else
    {
        fprintf(stderr, "[render3d] collision walls with no tile: left invisible (REG2_3D_COLLISIONWALLS=0)\n");
    }
    if (sDecoWalls)
    {
        fprintf(stderr,
                "[render3d] textured faces with no collision bit rebuilt: %d walls, %d cut-out objects (%s)\n",
                decoWallsFilled, decoObjectFaces,
                sDecoObjects ? "objects on" : "objects off (REG2_3D_DECOOBJECTS=0)");
    }
    else
    {
        fprintf(stderr, "[render3d] textured faces with no collision bit rebuilt: off (REG2_3D_DECOWALLS=0)\n");
    }
    // Which cells any captured triangle covers, and therefore which solid cells have nothing drawn in them at all: a
    // block's own pass can emit nothing and still have its walls drawn by the neighbour that owns the face, so the
    // per-block diff alone over-reports. This is the answer the debug view and the telemetry carry.
    {
        static unsigned char sGeometryBits[256 * 256 * 8 / 8];
        PortWorld3D::MarkGeometryCells(sGeometryBits, sizeof(sGeometryBits));
        // A solid cell with no geometry is only a hole to fill when the map paints its lid. The rest are invisible
        // collision cells (a lid with no tile), which the original view never drew either: filling them put a flat
        // grey slab on the street and read as a wall whose texture never loaded.
        static unsigned char sFloorBits[256 * 256 * 8 / 8];
        memset(sFloorBits, 0, sizeof(sFloorBits));
        int holes = 0;
        int paintable = 0;
        for (size_t cell = 0; cell < 256u * 256u * 8u; cell++)
        {
            const bool solid = (sSolidBits[cell >> 3] & (1u << (cell & 7))) != 0;
            const bool drawn = (sGeometryBits[cell >> 3] & (1u << (cell & 7))) != 0;
            if (solid && !drawn)
            {
                sHoleBits[cell >> 3] |= static_cast<unsigned char>(1u << (cell & 7));
                holes++;
                const int level = static_cast<int>(cell / (256u * 256u));
                const int y = static_cast<int>((cell / 256u) % 256u);
                const int x = static_cast<int>(cell % 256u);
                const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y),
                                                                         static_cast<u8>(level));
                if (pBlock && (pBlock->mLid & block_face::tile_idx_mask) != 0)
                {
                    sFloorBits[cell >> 3] |= static_cast<unsigned char>(1u << (cell & 7));
                    paintable++;
                }
            }
        }
        fprintf(stderr, "[render3d] solid cells with no geometry at all: %d, of which %d have a lid the map paints\n",
                holes, paintable);
        // The holes themselves, dressed: a solid cell the bake produced nothing for is a window into the level's void
        // — the top-down view never looked from below and never drew these cells at all, so in 3D they were black
        // gaps beside a pavement and under the elevated roads. The user asked for a roof there, visible from below
        // too. Each one gets a closed box: its top and its underside in the map's own most common lid tile and its
        // open sides in the most common wall tile. Only faces that can be seen are emitted (the neighbour on that
        // side must be air), so the box sits inside the city instead of drawing six faces where one shows.
        PortWorld3D::ContinueCapture();
        if (sRoadSlab)
        {
            const int slabTotal = PortWorld3D::CapturedCount();
            // The deck is a thin plate under the road: a storey is a whole cell and the vehicles use most of it (a
            // bus is 0.81 cell tall), so the slab may take only a sliver of the passage — a truck that clips is
            // fixed by thinning the slab, never by lowering the truck (turn 259).
            const float kSlabThickness = 0.10f;
            const int slabTri[2][3] = {{0, 1, 2}, {0, 2, 3}};
            struct SlabArt
            {
                const STexture* mTex;
                int mMode;
                bool mWall;  // the tile is a wall tile of the deck, not road (lid) art
            };
            const auto slabQuad = [&](const STexture* pTex, const float corners[4][3], const float uv[4][2],
                                      bool cutOut) -> void {
                for (int t = 0; t < 2; t++)
                {
                    float world[3][3];
                    float triUv[3][2];
                    for (int c = 0; c < 3; c++)
                    {
                        const int k = slabTri[t][c];
                        for (int a = 0; a < 3; a++)
                        {
                            world[c][a] = corners[k][a];
                        }
                        triUv[c][0] = uv[k][0];
                        triUv[c][1] = uv[k][1];
                    }
                    PortWorld3D::SetCaptureFromBake(true);
                    PortWorld3D::CaptureTriangle(pTex, world, triUv, cutOut);
                    PortWorld3D::SetCaptureFromBake(false);
                    roadSlabTriangles++;
                }
            };
            // A deck is the cells of one carriageway: 4-connected slab cells at one level. Every deck takes one
            // material for the cells whose own lid cannot close the cell (the cut-out ironwork of the span): the
            // deck's own solid lid art first (the bridge's own girders), the deck's own wall tile next, the wall it
            // rests on after that, the map's most common wall tile last. A per-cell search picked whatever stood
            // within four cells and the viaduct's ceiling came out a patchwork of girders, concrete and bathroom
            // tile.
            std::map<int, int> slabIndex;
            for (size_t i = 0; i < roadSlabList.size(); i++)
            {
                slabIndex[(roadSlabList[i].mLevel << 16) | (roadSlabList[i].mY << 8) | roadSlabList[i].mX] =
                    static_cast<int>(i);
            }
            std::vector<int> slabDeck(roadSlabList.size(), -1);
            std::vector<SlabArt> slabDeckArt;
            const auto countWallWords = [&](const gmp_block_info* pB, std::map<const STexture*, int>& votes) {
                if (!pB)
                {
                    return;
                }
                const u16 words[4] = {pB->mLeft, pB->mRight, pB->mTop, pB->mBottom};
                for (int w = 0; w < 4; w++)
                {
                    if ((words[w] & (block_face::wall | block_face::bullet_wall)) == 0 ||
                        (words[w] & block_face::tile_idx_mask) == 0)
                    {
                        continue;
                    }
                    const STexture* pTex = faceTexture(words[w]);
                    if (pTex && !tileCutOut(reinterpret_cast<const void*>(pTex)) &&
                        !PortWorld3D::IsRoadTexture(pTex))
                    {
                        votes[pTex]++;
                    }
                }
            };
            // How busy a tile's art is: the spread of its luminance (0 = one flat colour). The ceiling under a deck
            // takes the plainest wall tile the deck has, so a facade's doors and windows never land on a soffit
            // (bil's deck 44 offered tile 109, a wall with a door and a window, and it won the raw vote).
            // Turn 618: how plain a tile is, at the scale of the picture's own structure. The tile is averaged into
            // 8x8-pixel blocks and the score is how far the most different block sits from the tile's median block
            // colour (luminance + chroma). Fine grain (plaster, brick) averages away inside a block; a window, a
            // door, a lane stripe does not, so a windowed facade can no longer pass for the plainest wall (tile
            // 584, a dark wall with one window, has a smaller pixel variance than plain stone yet a window block
            // 38 units off its median; tile 506, plain plaster, is 5).
            const auto artSpread = [](const STexture* pTex) -> float {
                if (!pTex || !pTex->field_14_original_pixel_data_ptr || !pTex->field_18_pPaltData ||
                    pTex->field_E_width <= 0 || pTex->field_10_height <= 0)
                {
                    return -1.0f;
                }
                const u32* pPal = reinterpret_cast<const u32*>(pTex->field_18_pPaltData) + (512 / 2) + 512;
                const int w = pTex->field_E_width;
                const int h = pTex->field_10_height;
                double lum[64], chr[64];
                int n = 0;
                for (int by = 0; by < h && n < 64; by += 8)
                {
                    for (int bx = 0; bx < w && n < 64; bx += 8)
                    {
                        double sr = 0.0, sg = 0.0, sb = 0.0;
                        int k = 0;
                        for (int y = by; y < by + 8 && y < h; y += 2)
                        {
                            const u8* pSrc = pTex->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
                            for (int x = bx; x < bx + 8 && x < w; x += 2)
                            {
                                if (pSrc[x] == 0)
                                {
                                    continue;
                                }
                                const u32 c = pPal[pSrc[x]];
                                sr += static_cast<double>((c >> 16) & 0xFF);
                                sg += static_cast<double>((c >> 8) & 0xFF);
                                sb += static_cast<double>(c & 0xFF);
                                k++;
                            }
                        }
                        if (k == 0)
                        {
                            continue;
                        }
                        const double r = sr / k, g = sg / k, b = sb / k;
                        lum[n] = 0.299 * r + 0.587 * g + 0.114 * b;
                        const double hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
                        const double lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
                        chr[n] = hi - lo;
                        n++;
                    }
                }
                if (n < 8)
                {
                    return -1.0f;
                }
                const auto medianDev = [n](const double* v) -> double {
                    double sorted[64];
                    for (int i = 0; i < n; i++)
                    {
                        sorted[i] = v[i];
                    }
                    for (int i = 1; i < n; i++)
                    {
                        const double t = sorted[i];
                        int j = i - 1;
                        while (j >= 0 && sorted[j] > t)
                        {
                            sorted[j + 1] = sorted[j];
                            j--;
                        }
                        sorted[j + 1] = t;
                    }
                    const double med = sorted[n / 2];
                    double worst = 0.0;
                    for (int i = 0; i < n; i++)
                    {
                        const double d = v[i] > med ? v[i] - med : med - v[i];
                        if (d > worst)
                        {
                            worst = d;
                        }
                    }
                    return worst;
                };
                return static_cast<float>(medianDev(lum) + medianDev(chr));
            };
            const auto bestOf = [](const std::map<const STexture*, int>& votes, const STexture** pOut) {
                int best = 0;
                for (std::map<const STexture*, int>::const_iterator it = votes.begin(); it != votes.end(); ++it)
                {
                    if (it->second > best)
                    {
                        best = it->second;
                        *pOut = it->first;
                    }
                }
            };
            for (size_t i = 0; i < roadSlabList.size(); i++)
            {
                if (slabDeck[i] >= 0)
                {
                    continue;
                }
                const int deck = static_cast<int>(slabDeckArt.size());
                slabDeck[i] = deck;
                std::vector<int> queue;
                queue.push_back(static_cast<int>(i));
                std::map<const STexture*, int> lidVotes;      // lids of the bridge's own structure cells
                std::map<const STexture*, int> lidOwnVotes;   // the deck cells' own lids (the carriageway)
                std::map<const STexture*, int> lidModes;
                std::map<const STexture*, int> ownVotes;
                std::map<const STexture*, int> besideVotes;
                for (size_t head = 0; head < queue.size(); head++)
                {
                    const RoadSlabCell& c = roadSlabList[static_cast<size_t>(queue[head])];
                    const gmp_block_info* pCell = gMap_0x370->GetBlockOrNull(
                        static_cast<u8>(c.mX), static_cast<u8>(c.mY), static_cast<u8>(c.mLevel));
                    countWallWords(pCell, ownVotes);
                    if (pCell && (pCell->mLid & block_face::tile_idx_mask) != 0)
                    {
                        const STexture* pLid = faceTexture(pCell->mLid);
                        if (pLid && !tileCutOut(reinterpret_cast<const void*>(pLid)))
                        {
                            if (lidOwnVotes.find(pLid) == lidOwnVotes.end())
                            {
                                lidModes[pLid] = (pCell->mLid >> 13) & 7;
                            }
                            lidOwnVotes[pLid]++;
                        }
                    }
                    const int nxs[4] = {c.mX - 1, c.mX + 1, c.mX, c.mX};
                    const int nys[4] = {c.mY, c.mY, c.mY - 1, c.mY + 1};
                    for (int f = 0; f < 4; f++)
                    {
                        const int nx = nxs[f], ny = nys[f];
                        if (nx < 0 || ny < 0 || nx > 255 || ny > 255)
                        {
                            continue;
                        }
                        std::map<int, int>::const_iterator it =
                            slabIndex.find((c.mLevel << 16) | (ny << 8) | nx);
                        if (it != slabIndex.end())
                        {
                            if (slabDeck[it->second] < 0)
                            {
                                slabDeck[it->second] = deck;
                                queue.push_back(it->second);
                            }
                            continue;
                        }
                        const gmp_block_info* pBeside = gMap_0x370->GetBlockOrNull(
                            static_cast<u8>(nx), static_cast<u8>(ny), static_cast<u8>(c.mLevel));
                        // A road plane beside the deck that is not one of the slab's own cells is the bridge's own
                        // structure (ste's 572 girder blocks, 209,80/81): its lid art is the deck's art. The deck
                        // cells' own lids are the carriageway, and a carriageway does not belong on a soffit.
                        // Only a side block with walls of its own is the bridge's structure; a plain road-plane
                        // neighbour is just more carriageway (its lid is a road tile too).
                        // A block that is walls on two sides or more is the bridge's own structure (ste's
                        // 209,80/81 girder blocks: walls left and right). A road cell whose one edge stands on a
                        // wall (bil's abutment row, the top word only) is still carriageway, its lid a road tile.
                        int besideWalls = 0;
                        if (pBeside)
                        {
                            const u16 bw[4] = {pBeside->mLeft, pBeside->mRight, pBeside->mTop, pBeside->mBottom};
                            for (int w = 0; w < 4; w++)
                            {
                                if ((bw[w] & (block_face::wall | block_face::bullet_wall)) != 0)
                                {
                                    besideWalls++;
                                }
                            }
                        }
                        const bool besideStructure = pBeside != NULL && pBeside->mArrows != 0 &&
                                                     (pBeside->mLid & block_face::tile_idx_mask) != 0 &&
                                                     besideWalls >= 2;
                        if (besideStructure)
                        {
                            // The structure's own lid art is the bridge's art even when the tile is one the road
                            // sheen list carries too (ste's 572 girder tile is the lid of the deck's own cells).
                            const STexture* pLid = faceTexture(pBeside->mLid);
                            if (pLid && !tileCutOut(reinterpret_cast<const void*>(pLid)))
                            {
                                if (lidVotes.find(pLid) == lidVotes.end())
                                {
                                    lidModes[pLid] = (pBeside->mLid >> 13) & 7;
                                }
                                lidVotes[pLid]++;
                                continue;
                            }
                        }
                        countWallWords(pBeside, besideVotes);
                    }
                }
                // Turn 613: the ceiling under a deck is the bridge's structure, never its carriageway. The lid art
                // of the bridge's own structure blocks beside the deck (ste's 572 girders, 209,80/81), the deck's
                // wall tiles and the walls it stands on compete by their strongest tile; the winner's category is
                // then taken plainest-first among the wall tiles, so a facade's doors and windows do not land on
                // a soffit (bil's deck offered tile 109, a wall with a door and a window, and it won the raw vote).
                // The deck's own road lids are the last resort — lane stripes painted on a ceiling was the bil
                // complaint.
                const auto topVotes = [](const std::map<const STexture*, int>& votes) -> int {
                    int best = 0;
                    for (std::map<const STexture*, int>::const_iterator it = votes.begin(); it != votes.end(); ++it)
                    {
                        if (it->second > best)
                        {
                            best = it->second;
                        }
                    }
                    return best;
                };
                SlabArt art;
                art.mTex = NULL;
                art.mMode = 0;
                art.mWall = false;
                // Turn 618: the deck's own road lids are the last resort — they must not enter the competition
                // before the wall tiles. Only the categories that have any vote compete: structure lids first
                // (a deck's own walled cells take theirs with them), then the strongest of the wall votes.
                const std::map<const STexture*, int>* pVotes = NULL;
                if (!lidVotes.empty())
                {
                    pVotes = &lidVotes;
                }
                if (!ownVotes.empty() && (pVotes == NULL || topVotes(ownVotes) > topVotes(*pVotes)))
                {
                    pVotes = &ownVotes;
                }
                if (!besideVotes.empty() && (pVotes == NULL || topVotes(besideVotes) > topVotes(*pVotes)))
                {
                    pVotes = &besideVotes;
                }
                if (pVotes == NULL)
                {
                    pVotes = &lidOwnVotes;
                }
                if (pVotes != &lidOwnVotes)
                {
                    art.mWall = true;
                }
                bestOf(*pVotes, &art.mTex);
                if (art.mWall && art.mTex)
                {
                    float bestSpread = -1.0f;
                    int bestVotes = 0;
                    for (std::map<const STexture*, int>::const_iterator it = pVotes->begin(); it != pVotes->end(); ++it)
                    {
                        const float spread = artSpread(it->first);
                        if (spread < 0.0f)
                        {
                            continue;
                        }
                        if (bestSpread < 0.0f || spread < bestSpread - 0.002f ||
                            (fabsf(spread - bestSpread) <= 0.002f && it->second > bestVotes))
                        {
                            bestSpread = spread;
                            bestVotes = it->second;
                            art.mTex = it->first;
                        }
                    }
                }
                if (!art.mTex)
                {
                    art.mTex = pFallbackWall ? pFallbackWall : pFallbackLid;
                    art.mWall = pFallbackWall != NULL;
                }
                else if (lidModes.find(art.mTex) != lidModes.end())
                {
                    art.mMode = lidModes[art.mTex];
                }
                if (getenv("REG2_3D_SLABDBG") && queue.size() >= 12)
                {
                    const auto tileNumber = [](const STexture* pT) -> int {
                        for (u32 t = 1; t < block_face::tile_idx_mask + 1; t++)
                        {
                            const u16 idx = static_cast<u16>(gGtx_0x106C->GetTile(static_cast<u16>(t)));
                            const STexture* p = idx ? gTextureCache_15D8->GetTexture(idx) : NULL;
                            if (p == pT)
                            {
                                return static_cast<int>(t);
                            }
                        }
                        return 0;
                    };
                    const RoadSlabCell& first = roadSlabList[static_cast<size_t>(queue[0])];
                    fprintf(stderr,
                            "[slabdbg] deck %d at (%d,%d) lvl %d: %d cells, own %d votes, beside %d, lid %d -> tile "
                            "%d%s\n",
                            static_cast<int>(slabDeckArt.size()), first.mX, first.mY, first.mLevel,
                            static_cast<int>(queue.size()), static_cast<int>(ownVotes.size()),
                            static_cast<int>(besideVotes.size()), static_cast<int>(lidVotes.size()),
                            tileNumber(art.mTex), art.mWall ? " (deck art)" : " (own road lid)");
                    for (std::map<const STexture*, int>::const_iterator it = lidOwnVotes.begin();
                         it != lidOwnVotes.end(); ++it)
                    {
                        fprintf(stderr, "[slabdbg]   ownlid %d: %d\n", tileNumber(it->first), it->second);
                    }
                    for (std::map<const STexture*, int>::const_iterator it = ownVotes.begin(); it != ownVotes.end(); ++it)
                    {
                        fprintf(stderr, "[slabdbg]   own %d: %d\n", tileNumber(it->first), it->second);
                    }
                    for (std::map<const STexture*, int>::const_iterator it = besideVotes.begin(); it != besideVotes.end();
                         ++it)
                    {
                        fprintf(stderr, "[slabdbg]   beside %d: %d\n", tileNumber(it->first), it->second);
                    }
                    for (std::map<const STexture*, int>::const_iterator it = lidVotes.begin(); it != lidVotes.end(); ++it)
                    {
                        fprintf(stderr, "[slabdbg]   lid %d: %d\n", tileNumber(it->first), it->second);
                    }
                }
                slabDeckArt.push_back(art);
            }
            // A solid wall tile beside one cell: the map's own wall there, kept for a deck whose material could not
            // be found above.
            const auto slabSideTexture = [&](int cx, int cy, int lvl) -> const STexture* {
                for (int radius = 1; radius <= 4; radius++)
                {
                    for (int dy = -radius; dy <= radius; dy++)
                    {
                        for (int dx = -radius; dx <= radius; dx++)
                        {
                            if (dx != -radius && dx != radius && dy != -radius && dy != radius)
                            {
                                continue;
                            }
                            const int nx = cx + dx, ny = cy + dy;
                            if (nx < 1 || ny < 1 || nx > 254 || ny > 254)
                            {
                                continue;
                            }
                            const gmp_block_info* pN = gMap_0x370->GetBlockOrNull(
                                static_cast<u8>(nx), static_cast<u8>(ny), static_cast<u8>(lvl));
                            if (!pN)
                            {
                                continue;
                            }
                            const u16 words[4] = {pN->mLeft, pN->mRight, pN->mTop, pN->mBottom};
                            for (int w = 0; w < 4; w++)
                            {
                                if ((words[w] & (block_face::wall | block_face::bullet_wall)) == 0 ||
                                    (words[w] & block_face::tile_idx_mask) == 0)
                                {
                                    continue;
                                }
                                const STexture* pTex = faceTexture(words[w]);
                                if (pTex && !tileIsObject(reinterpret_cast<const void*>(pTex)))
                                {
                                    return pTex;
                                }
                            }
                        }
                    }
                }
                if (pFallbackWall && !tileIsObject(reinterpret_cast<const void*>(pFallbackWall)))
                {
                    return pFallbackWall;
                }
                return pFallbackWall ? pFallbackWall : pFallbackLid;
            };
            // Turn 618: every slabbable cell with its ceiling material. The deck cells carry their deck's art; a
            // walled road plane takes the material of the deck it touches (both edge rows of a bridge) or, when
            // it touches none (the steel truss spans, all walled), the plainest of its own wall tiles.
            std::vector<std::pair<RoadSlabCell, SlabArt> > slabWork;
            for (size_t i = 0; i < roadSlabList.size(); i++)
            {
                slabWork.push_back(std::make_pair(roadSlabList[i], slabDeckArt[static_cast<size_t>(slabDeck[i])]));
            }
            for (size_t i = 0; i < roadSlabExtra.size(); i++)
            {
                const RoadSlabCell& c = roadSlabExtra[i];
                int deck = -1;
                const int ex[4] = {c.mX - 1, c.mX + 1, c.mX, c.mX};
                const int ey[4] = {c.mY, c.mY, c.mY - 1, c.mY + 1};
                for (int f = 0; f < 4 && deck < 0; f++)
                {
                    if (ex[f] < 0 || ey[f] < 0 || ex[f] > 255 || ey[f] > 255)
                    {
                        continue;
                    }
                    std::map<int, int>::const_iterator it = slabIndex.find((c.mLevel << 16) | (ey[f] << 8) | ex[f]);
                    if (it != slabIndex.end() && slabDeck[static_cast<size_t>(it->second)] >= 0)
                    {
                        deck = slabDeck[static_cast<size_t>(it->second)];
                    }
                }
                SlabArt art;
                art.mTex = NULL;
                art.mMode = 0;
                art.mWall = false;
                if (deck >= 0 && slabDeckArt[static_cast<size_t>(deck)].mWall)
                {
                    art = slabDeckArt[static_cast<size_t>(deck)];
                }
                else
                {
                    std::map<const STexture*, int> own;
                    countWallWords(gMap_0x370->GetBlockOrNull(static_cast<u8>(c.mX), static_cast<u8>(c.mY),
                                                              static_cast<u8>(c.mLevel)),
                                   own);
                    float bestSpread = -1.0f;
                    int bestVotes = 0;
                    for (std::map<const STexture*, int>::const_iterator it = own.begin(); it != own.end(); ++it)
                    {
                        const float spread = artSpread(it->first);
                        if (spread < 0.0f)
                        {
                            continue;
                        }
                        if (bestSpread < 0.0f || spread < bestSpread - 0.002f ||
                            (fabsf(spread - bestSpread) <= 0.002f && it->second > bestVotes))
                        {
                            bestSpread = spread;
                            bestVotes = it->second;
                            art.mTex = it->first;
                        }
                    }
                    if (!art.mTex)
                    {
                        art.mTex = pFallbackWall ? pFallbackWall : pFallbackLid;
                    }
                    art.mWall = true;
                }
                slabWork.push_back(std::make_pair(c, art));
            }
            // The material of every slabbable cell, keyed by cell, so the grating decks (turn 618) can take the
            // material of the bridge they hang from.
            std::map<int, SlabArt> slabArtAt;
            for (size_t i = 0; i < slabWork.size(); i++)
            {
                slabArtAt[(slabWork[i].first.mLevel << 16) | (slabWork[i].first.mY << 8) |
                          slabWork[i].first.mX] = slabWork[i].second;
            }
            for (size_t ci = 0; ci < slabWork.size(); ci++)
            {
                const RoadSlabCell& rc = slabWork[ci].first;
                const int x = rc.mX, y = rc.mY, level = rc.mLevel;
                const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(
                    static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                if (!pBlock || (pBlock->mArrows == 0 || (pBlock->mLid & block_face::tile_idx_mask) == 0))
                {
                    continue;
                }
                roadSlabCandidates++;
                const float fx = static_cast<float>(x), fy = static_cast<float>(y);
                const float z1 = static_cast<float>(level) + 1.0f;
                const float zBottom = z1 - kSlabThickness;
                // The ceiling is the road's own art, the way the underside pass copies a lid (turn 555): the block's
                // own lid tile with its own flip/rotation bits while the tile is solid paint; a cut-out lid takes the
                // deck's material.
                SlabArt under = slabWork[ci].second;
                const STexture* pOwn = faceTexture(pBlock->mLid);
                if (!under.mWall && pOwn && !tileCutOut(reinterpret_cast<const void*>(pOwn)))
                {
                    under.mTex = pOwn;
                    under.mMode = (pBlock->mLid >> 13) & 7;
                }
                if (!under.mTex)
                {
                    under.mTex = slabSideTexture(x, y, level);
                    under.mMode = 0;
                }
                const STexture* pSlabTex = under.mTex;
                int added = 0;
                // Underside: only where the camera can look up into the slab and nothing already covers it.
                if (pSlabTex &&
                    !PortWorld3D::CoveredBox(0, slabTotal, fx, fx + 1.0f, fy, fy + 1.0f, zBottom - 0.04f,
                                             zBottom + 0.04f))
                {
                    // Corners in the order a down-facing winding runs: (x0,y0), (x0,y1), (x1,y1), (x1,y0). The uvs
                    // run the lid's way — u along x, v along y — turned by the source word's mode.
                    const float corners[4][3] = {{fx, fy, zBottom},
                                                 {fx, fy + 1.0f, zBottom},
                                                 {fx + 1.0f, fy + 1.0f, zBottom},
                                                 {fx + 1.0f, fy, zBottom}};
                    const float uvFull[4][2] = {{0.5f, 0.5f}, {0.5f, 63.5f}, {63.5f, 63.5f}, {63.5f, 0.5f}};
                    float uv[4][2];
                    for (int k = 0; k < 4; k++)
                    {
                        uv[k][0] = uvFull[k][0];
                        uv[k][1] = uvFull[k][1];
                        TileUv(under.mMode, uv[k][0], uv[k][1]);
                    }
                    slabQuad(under.mTex, corners, uv, tileCutOut(under.mTex));
                    roadSlabUndersides++;
                    added++;
                }
                // The slab's edge on the sides where the road plane ends: a thin ribbon showing the bottom sliver of
                // the tile (v 63.5 at the slab's base and up by the slab's height, as a ramp side does).
                const int nxs[4] = {x - 1, x + 1, x, x};
                const int nys[4] = {y, y, y - 1, y + 1};
                const float skirtBoxes[4][4] = {
                    {fx - 0.05f, fx + 0.05f, fy, fy + 1.0f},
                    {fx + 0.95f, fx + 1.05f, fy, fy + 1.0f},
                    {fx, fx + 1.0f, fy - 0.05f, fy + 0.05f},
                    {fx, fx + 1.0f, fy + 0.95f, fy + 1.05f}};
                const float skirtCorners[4][4][3] = {
                    {{fx, fy, zBottom}, {fx, fy, z1}, {fx, fy + 1.0f, z1}, {fx, fy + 1.0f, zBottom}},
                    {{fx + 1.0f, fy, z1},
                     {fx + 1.0f, fy, zBottom},
                     {fx + 1.0f, fy + 1.0f, zBottom},
                     {fx + 1.0f, fy + 1.0f, z1}},
                    {{fx, fy, zBottom}, {fx + 1.0f, fy, zBottom}, {fx + 1.0f, fy, z1}, {fx, fy, z1}},
                    {{fx, fy + 1.0f, z1},
                     {fx + 1.0f, fy + 1.0f, z1},
                     {fx + 1.0f, fy + 1.0f, zBottom},
                     {fx, fy + 1.0f, zBottom}}};
                for (int f = 0; f < 4; f++)
                {
                    const int nx = nxs[f], ny = nys[f];
                    if (!pSlabTex || nx < 0 || ny < 0 || nx > 255 || ny > 255)
                    {
                        continue;
                    }
                    const gmp_block_info* pN = gMap_0x370->GetBlockOrNull(
                        static_cast<u8>(nx), static_cast<u8>(ny), static_cast<u8>(level));
                    if (pN && (pN->mLid & block_face::tile_idx_mask) != 0)
                    {
                        continue;
                    }
                    if (PortWorld3D::CoveredBox(0, slabTotal, skirtBoxes[f][0], skirtBoxes[f][1], skirtBoxes[f][2],
                                                skirtBoxes[f][3], zBottom + 0.02f, z1 - 0.02f))
                    {
                        continue;
                    }
                    float uv[4][2];
                    TileFaceUv(f, 0, uv);
                    for (int k = 0; k < 4; k++)
                    {
                        uv[k][1] = 63.5f - (skirtCorners[f][k][2] - zBottom) * 63.0f;
                    }
                    slabQuad(pSlabTex, skirtCorners[f], uv, tileCutOut(pSlabTex));
                    roadSlabSkirts++;
                    added++;
                }
                if (added > 0)
                {
                    roadSlabCells++;
                }
            }
            fprintf(stderr,
                    "[render3d] road slabs: %d candidates (%d with their own side walls), %d slabbed, %d underside "
                    "quads, %d skirt quads, %d triangles, %d decks\n",
                    roadSlabCandidates, roadSlabWallCells, roadSlabCells, roadSlabUndersides, roadSlabSkirts,
                    roadSlabTriangles, static_cast<int>(slabDeckArt.size()));
            // Turn 618: the grating decks (a cut-out lid over an air block) hanging over a passage. The map paints
            // the grating and nothing under it, so from below the sky showed through the holes and through the
            // truss above. An opaque underside at the block's own bottom closes it; the material is the deck the
            // cell hangs from, the cell's own wall tile, the nearest solid wall beside it, the map's most common
            // wall tile, in that order.
            if (sGrateDecks && !grateDeckList.empty())
            {
                for (size_t gi = 0; gi < grateDeckList.size(); gi++)
                {
                    const RoadSlabCell& gc = grateDeckList[gi];
                    const gmp_block_info* pGrate = gMap_0x370->GetBlockOrNull(
                        static_cast<u8>(gc.mX), static_cast<u8>(gc.mY), static_cast<u8>(gc.mLevel));
                    if (!pGrate)
                    {
                        continue;
                    }
                    const float fx = static_cast<float>(gc.mX), fy = static_cast<float>(gc.mY);
                    const float zb = static_cast<float>(gc.mLevel);
                    const STexture* pTex = NULL;
                    for (int radius = 1; radius <= 3 && !pTex; radius++)
                    {
                        for (int dy = -radius; dy <= radius && !pTex; dy++)
                        {
                            for (int dx = -radius; dx <= radius && !pTex; dx++)
                            {
                                if (dx > -radius && dx < radius && dy > -radius && dy < radius)
                                {
                                    continue;  // the ring of this radius only
                                }
                                const int nx = gc.mX + dx, ny = gc.mY + dy;
                                if (nx < 0 || ny < 0 || nx > 255 || ny > 255)
                                {
                                    continue;
                                }
                                for (int dl = 0; dl <= 1 && !pTex; dl++)
                                {
                                    const int lvl = gc.mLevel - dl;
                                    if (lvl < 0)
                                    {
                                        continue;
                                    }
                                    std::map<int, SlabArt>::const_iterator it =
                                        slabArtAt.find((lvl << 16) | (ny << 8) | nx);
                                    if (it != slabArtAt.end() && it->second.mWall && it->second.mTex)
                                    {
                                        pTex = it->second.mTex;
                                    }
                                }
                            }
                        }
                    }
                    if (!pTex)
                    {
                        std::map<const STexture*, int> own;
                        countWallWords(pGrate, own);
                        float bestSpread = -1.0f;
                        int bestVotes = 0;
                        for (std::map<const STexture*, int>::const_iterator it = own.begin(); it != own.end(); ++it)
                        {
                            const float spread = artSpread(it->first);
                            if (spread < 0.0f)
                            {
                                continue;
                            }
                            if (bestSpread < 0.0f || spread < bestSpread - 0.002f ||
                                (fabsf(spread - bestSpread) <= 0.002f && it->second > bestVotes))
                            {
                                bestSpread = spread;
                                bestVotes = it->second;
                                pTex = it->first;
                            }
                        }
                    }
                    if (!pTex)
                    {
                        pTex = slabSideTexture(gc.mX, gc.mY, gc.mLevel);
                    }
                    if (!pTex)
                    {
                        pTex = pFallbackWall ? pFallbackWall : pFallbackLid;
                    }
                    if (!pTex || PortWorld3D::CoveredBox(0, slabTotal, fx, fx + 1.0f, fy, fy + 1.0f, zb - 0.04f,
                                                         zb + 0.04f))
                    {
                        continue;
                    }
                    const float corners[4][3] = {
                        {fx, fy, zb}, {fx, fy + 1.0f, zb}, {fx + 1.0f, fy + 1.0f, zb}, {fx + 1.0f, fy, zb}};
                    const float uvFull[4][2] = {{0.5f, 0.5f}, {0.5f, 63.5f}, {63.5f, 63.5f}, {63.5f, 0.5f}};
                    float uv[4][2];
                    for (int k = 0; k < 4; k++)
                    {
                        uv[k][0] = uvFull[k][0];
                        uv[k][1] = uvFull[k][1];
                    }
                    for (int t = 0; t < 2; t++)
                    {
                        float world[3][3];
                        float triUv[3][2];
                        for (int c = 0; c < 3; c++)
                        {
                            const int k = slabTri[t][c];
                            for (int a = 0; a < 3; a++)
                            {
                                world[c][a] = corners[k][a];
                            }
                            triUv[c][0] = uv[k][0];
                            triUv[c][1] = uv[k][1];
                        }
                        PortWorld3D::SetCaptureFromBake(true);
                        PortWorld3D::CaptureTriangle(pTex, world, triUv,
                                                     tileCutOut(reinterpret_cast<const void*>(pTex)));
                        PortWorld3D::SetCaptureFromBake(false);
                    }
                    grateDeckUndersides++;
                    grateDeckCells++;
                }
                fprintf(stderr, "[render3d] grate decks: %d cells, %d opaque undersides\n", grateDeckCells,
                        grateDeckUndersides);
            }
        }
        else
        {
            fprintf(stderr, "[render3d] road slabs: off (REG2_3D_ROADSLAB=0)\n");
        }
        {
            const float kUv[4][2] = {{0.5f, 0.5f}, {63.5f, 0.5f}, {63.5f, 63.5f}, {0.5f, 63.5f}};
            const int fillTri[2][3] = {{0, 1, 2}, {0, 2, 3}};
            const auto filled = [&](const void* pTexture, const float corners[4][3], int mode) -> bool {
                if (!pTexture)
                {
                    return false;
                }
                for (int t = 0; t < 2; t++)
                {
                    float world[3][3];
                    float uv[3][2];
                    for (int c = 0; c < 3; c++)
                    {
                        for (int a = 0; a < 3; a++)
                        {
                            world[c][a] = corners[fillTri[t][c]][a];
                        }
                        uv[c][0] = kUv[fillTri[t][c]][0];
                        uv[c][1] = kUv[fillTri[t][c]][1];
                        TileUv(mode, uv[c][0], uv[c][1]);
                    }
                    PortWorld3D::CaptureTriangle(pTexture, world, uv, tileCutOut(pTexture));
                }
                return true;
            };
            const auto solidCell = [&](int cx, int cy, int cz) -> bool {
                // Beyond the map is not air: the cells along the border had their outer faces dressed as if it were,
                // which put a wall right round the map that the top-down view never had (turn 259). Out of range in
                // height is different: a cell below the lowest or above the highest level really has nothing on it,
                // so it still gets its top or its underside.
                if (cx < 0 || cy < 0 || cx > 255 || cy > 255)
                {
                    return true;
                }
                if (cz < 0 || cz > 7)
                {
                    return false;
                }
                const size_t index = (static_cast<size_t>(cz) * 256u + static_cast<size_t>(cy)) * 256u +
                                     static_cast<size_t>(cx);
                return (sSolidBits[index >> 3] & (1u << (index & 7))) != 0;
            };
            int cellsFilled = 0;
            int facesFilled = 0;
            static const bool sHoleDbg = getenv("REG2_3D_HOLEDBG") != NULL;
            // Off by default since turn 561 (diagnostic opt-in REG2_3D_HOLEDRESS=1): a hole box invents its top,
            // underside and sides from the fallback tiles. sHoleBits itself stays for telemetry and the debug view.
            if (sHoleDress)
            {
            for (size_t cell = 0; cell < 256u * 256u * 8u; cell++)
            {
                if (!(sHoleBits[cell >> 3] & (1u << (cell & 7))))
                {
                    continue;
                }
                const int level = static_cast<int>(cell / (256u * 256u));
                const int y = static_cast<int>((cell / 256u) % 256u);
                const int x = static_cast<int>(cell % 256u);
                if (sHoleDbg && cellsFilled < 40)
                {
                    fprintf(stderr, "[holedbg] hole %d,%d lvl %d\n", x, y, level);
                }
                const float fx = static_cast<float>(x), fy = static_cast<float>(y);
                const float z0 = static_cast<float>(level), z1 = z0 + 1.0f;
                // The hole cell's own block: its lid and its four side words are what the map says belongs on this
                // box. A word that names a tile is used — with its mirror and rotation — before the fallback tile,
                // which is only ever the last resort for a cell whose map words carry no tile at all.
                const gmp_block_info* pHoleBlock =
                    gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                const u16 holeWords[5] = {
                    pHoleBlock ? pHoleBlock->mLeft : static_cast<u16>(0),
                    pHoleBlock ? pHoleBlock->mRight : static_cast<u16>(0),
                    pHoleBlock ? pHoleBlock->mTop : static_cast<u16>(0),
                    pHoleBlock ? pHoleBlock->mBottom : static_cast<u16>(0),
                    pHoleBlock ? pHoleBlock->mLid : static_cast<u16>(0)};
                const STexture* pHoleOwn[5] = {NULL, NULL, NULL, NULL, NULL};
                int holeMode[5] = {0, 0, 0, 0, 0};
                for (int w = 0; w < 5; w++)
                {
                    if ((holeWords[w] & block_face::tile_idx_mask) != 0)
                    {
                        pHoleOwn[w] = resolveTile(holeWords[w]);
                        holeMode[w] = (holeWords[w] >> 13) & 7;
                    }
                }
                const STexture* pTop = pHoleOwn[4] ? pHoleOwn[4] : pFallbackLid;
                const int topMode = pHoleOwn[4] ? holeMode[4] : 0;
                // Top (the city looking down at it) and underside (the camera looking up at it).
                if (!solidCell(x, y, level + 1))
                {
                    const float quad[4][3] = {{fx, fy, z1}, {fx + 1.0f, fy, z1}, {fx + 1.0f, fy + 1.0f, z1},
                                              {fx, fy + 1.0f, z1}};
                    if (filled(pTop, quad, topMode))
                    {
                        facesFilled++;
                    }
                }
                if (!solidCell(x, y, level - 1))
                {
                    const float quad[4][3] = {{fx, fy, z0}, {fx, fy + 1.0f, z0}, {fx + 1.0f, fy + 1.0f, z0},
                                              {fx + 1.0f, fy, z0}};
                    if (filled(pTop, quad, topMode))
                    {
                        facesFilled++;
                    }
                }
                const float sideQuads[4][4][3] = {
                    {{fx, fy, z1}, {fx, fy + 1.0f, z1}, {fx, fy + 1.0f, z0}, {fx, fy, z0}},
                    {{fx + 1.0f, fy, z1}, {fx + 1.0f, fy, z0}, {fx + 1.0f, fy + 1.0f, z0}, {fx + 1.0f, fy + 1.0f, z1}},
                    {{fx, fy, z1}, {fx, fy, z0}, {fx + 1.0f, fy, z0}, {fx + 1.0f, fy, z1}},
                    {{fx, fy + 1.0f, z1}, {fx + 1.0f, fy + 1.0f, z1}, {fx + 1.0f, fy + 1.0f, z0},
                     {fx, fy + 1.0f, z0}},
                };
                const int sideNeighbour[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                for (int f = 0; f < 4; f++)
                {
                    if (solidCell(x + sideNeighbour[f][0], y + sideNeighbour[f][1], level))
                    {
                        continue;
                    }
                    const STexture* pSide = pHoleOwn[f] ? pHoleOwn[f] : pFallbackWall;
                    const int sideMode = pHoleOwn[f] ? holeMode[f] : 0;
                    if (filled(pSide, sideQuads[f], sideMode))
                    {
                        facesFilled++;
                        recordDressed(x, y, level, f, holeWords[f], 5);
                    }
                }
                cellsFilled++;
            }
            }
            fprintf(stderr, "[render3d] holes dressed: %d cells, %d faces\n", cellsFilled, facesFilled);

            // The kerb's step face: where a lowered road cell meets a cell that still has its lid at the level's top,
            // the road drops by kKerbDrop and that drop would be a black seam the width of the street. A thin strip in
            // the road's own lid tile closes it. Neighbours with no lid are a wall or open air, and the wall already
            // covers the difference there.
            int kerbFaces = 0;
            if (sKerbDrop > 0.0f)
            {
                for (u32 level = 0; level < 8; level++)
                {
                    for (int y = 0; y < 256; y++)
                    {
                        for (int x = 0; x < 256; x++)
                        {
                            if (!RoadCell(x, y, static_cast<int>(level)))
                            {
                                continue;
                            }
                            const gmp_block_info* pB = gMap_0x370->GetBlockOrNull(
                                static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                            const STexture* pKerb = pB ? resolveTile(pB->mLid) : NULL;
                            if (!pKerb)
                            {
                                pKerb = pFallbackLid;
                            }
                            if (!pKerb)
                            {
                                continue;
                            }
                            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
                            const float z1 = static_cast<float>(level) + 1.0f;
                            const float z0 = z1 - sKerbDrop;
                            const int sideNeighbour[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                            const float kerbQuads[4][4][3] = {
                                {{fx, fy, z1}, {fx, fy + 1.0f, z1}, {fx, fy + 1.0f, z0}, {fx, fy, z0}},
                                {{fx + 1.0f, fy, z1}, {fx + 1.0f, fy, z0}, {fx + 1.0f, fy + 1.0f, z0},
                                 {fx + 1.0f, fy + 1.0f, z1}},
                                {{fx, fy, z1}, {fx, fy, z0}, {fx + 1.0f, fy, z0}, {fx + 1.0f, fy, z1}},
                                {{fx, fy + 1.0f, z1}, {fx + 1.0f, fy + 1.0f, z1}, {fx + 1.0f, fy + 1.0f, z0},
                                 {fx, fy + 1.0f, z0}},
                            };
                            for (int f = 0; f < 4; f++)
                            {
                                const int nx = x + sideNeighbour[f][0];
                                const int ny = y + sideNeighbour[f][1];
                                if (RoadCell(nx, ny, static_cast<int>(level)))
                                {
                                    continue; // the road carries on: no step there
                                }
                                const gmp_block_info* pNext = gMap_0x370->GetBlockOrNull(
                                    static_cast<u8>(nx), static_cast<u8>(ny), static_cast<u8>(level));
                                if (!pNext || pNext->mLid == 0)
                                {
                                    continue; // a wall or open air: nothing paved to step down from
                                }
                                if (filled(pKerb, kerbQuads[f], 0))
                                {
                                    kerbFaces++;
                                }
                            }
                        }
                    }
                }
                fprintf(stderr, "[render3d] kerb faces: %d\n", kerbFaces);
            }
        }
        PortWorld3D::EndCapture();
        // Off by default since turn 561 (diagnostic opt-in REG2_3D_FALLBACKFLOOR=1): the fallback floor draws a
        // horizontal quad for every hole cell the map paints a lid on.
        static const unsigned char sNoFloorBits[256 * 256 * 8 / 8] = {0};
        PortWorld3D::SetFloorBits(sFallbackFloor ? sFloorBits : sNoFloorBits, sizeof(sFloorBits));
        // What those cells are: a hole that is a wall needs a face, one that is a floor needs a lid, and the
        // difference is in the block itself. The tally by kind is what says which fix is the right one.
        {
            const char* pCsv = getenv("REG2_3D_HOLEREPORT");
            FILE* pFile = pCsv ? fopen(pCsv, "wb") : NULL;
            if (pFile)
            {
                fprintf(pFile, "level,x,y,lid,left,right,top,bottom,slope,below_lid,above_lid\n");
            }
            int withLid = 0, withFaces = 0, faceKind[4] = {0, 0, 0, 0};
            for (size_t cell = 0; cell < 256u * 256u * 8u; cell++)
            {
                if (!(sHoleBits[cell >> 3] & (1u << (cell & 7))))
                {
                    continue;
                }
                const int level = static_cast<int>(cell / (256u * 256u));
                const int y = static_cast<int>((cell / 256u) % 256u);
                const int x = static_cast<int>(cell % 256u);
                const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y),
                                                                         static_cast<u8>(level));
                const gmp_block_info* pBelow = level > 0 ? gMap_0x370->GetBlockOrNull(
                                                               static_cast<u8>(x), static_cast<u8>(y),
                                                               static_cast<u8>(level - 1))
                                                          : NULL;
                const gmp_block_info* pAbove = level < 7 ? gMap_0x370->GetBlockOrNull(
                                                               static_cast<u8>(x), static_cast<u8>(y),
                                                               static_cast<u8>(level + 1))
                                                          : NULL;
                if (pFile)
                {
                    fprintf(pFile, "%d,%d,%d,%d,%04x,%04x,%04x,%04x,%02x,%d,%d\n", level, x, y,
                            pBlock ? pBlock->mLid : -1, pBlock ? pBlock->mLeft : 0, pBlock ? pBlock->mRight : 0,
                            pBlock ? pBlock->mTop : 0, pBlock ? pBlock->mBottom : 0, pBlock ? pBlock->mSlopeType : 0,
                            pBelow ? pBelow->mLid : -1, pAbove ? pAbove->mLid : -1);
                }
                if (!pBlock)
                {
                    continue;
                }
                if (pBlock->mLid)
                {
                    withLid++;
                }
                int sides = 0;
                if (pBlock->mLeft)
                {
                    sides++;
                }
                if (pBlock->mRight)
                {
                    sides++;
                }
                if (pBlock->mTop)
                {
                    sides++;
                }
                if (pBlock->mBottom)
                {
                    sides++;
                }
                if (sides)
                {
                    withFaces++;
                    faceKind[sides > 3 ? 3 : sides]++;
                }
            }
            if (pFile)
            {
                fclose(pFile);
            }
            fprintf(stderr,
                    "[render3d] holes by kind: %d carry a lid, %d carry side faces (1 side %d, 2 sides %d, 3 sides "
                    "%d, 4 sides %d)\n",
                    withLid, withFaces, faceKind[1], faceKind[2], faceKind[3], faceKind[3]);
        }
    }
    // REG2_3D_TILEDUMP=<csv>: the whole map's dressed faces in one file. The bake already walks every cell at every
    // level, so this is the sweep — no walking needed: each row is a surface the 3D view does not draw the way the
    // map says it should, with the tile number and the flip/rotation mode that was asked for.
    if (const char* pDump = getenv("REG2_3D_TILEDUMP"))
    {
        if (*pDump && strcmp(pDump, "1") != 0 && dressed.size() < 200000u)
        {
            FILE* pFile = fopen(pDump, "w");
            if (pFile)
            {
                // reason: 2 = the map names a tile the cache cannot give, 3 = borrowed from the neighbour,
                // 4 = the map's most common tile of that kind stood in, 5 = a hole the bake dressed itself,
                // 6 = a facade gap, 7 = borrowed from another wall of the same block.
                fprintf(pFile, "x,y,level,side,tile,mode,reason\n");
                int byReason[8] = {0, 0, 0, 0, 0, 0, 0, 0};
                int byMode[8] = {0, 0, 0, 0, 0, 0, 0, 0};
                for (size_t i = 0; i < dressed.size(); i++)
                {
                    const DressedFace& face = dressed[i];
                    const int tile = face.mWord & block_face::tile_idx_mask;
                    const int mode = (face.mWord >> 13) & 7;
                    fprintf(pFile, "%d,%d,%d,%d,%d,%d,%d\n", face.mX, face.mY, face.mLevel, face.mSide, tile, mode,
                            face.mReason);
                    byReason[face.mReason & 7]++;
                    byMode[mode & 7]++;
                }
                fclose(pFile);
                fprintf(stderr, "[render3d] tiledump: %d dressed faces to %s "
                                "(unresolved %d, borrowed %d, fallback %d, holes %d, same block %d)\n",
                        static_cast<int>(dressed.size()), pDump, byReason[2], byReason[3], byReason[4], byReason[5],
                        byReason[7]);
                fprintf(stderr, "[render3d] tiledump modes: none %d, %d %d %d %d %d %d %d\n", byMode[0], byMode[1],
                        byMode[2], byMode[3], byMode[4], byMode[5], byMode[6], byMode[7]);
            }
            else
            {
                fprintf(stderr, "[render3d] tiledump: cannot write %s\n", pDump);
            }
        }
    }
    // REG2_3D_WALLCHECK=<csv>: every face the map gives a wall tile which the finished mesh does not cover at its
    // centre. The rebuild in the loop above skips a face it believes is already drawn (or one whose neighbour reads
    // as solid); a face skipped by mistake is a wall panel the 3D camera sees straight through, so the list is
    // where such a hole is: one row per face with its word, the block's slope and the neighbour's lid.
    if (const char* pCheck = getenv("REG2_3D_WALLCHECK"))
    {
        if (*pCheck)
        {
            FILE* pFile = fopen(pCheck, "w");
            if (pFile)
            {
                fprintf(pFile, "kind,level,x,y,side,word,tile,mode,slope,lid,neighbour_lid\n");
            }
            int missing = 0;
            int notile = 0;
            int gap = 0;
            int deco = 0;
            const int total = PortWorld3D::CapturedCount();
            for (u32 level = 0; level < 8; level++)
            {
                for (int y = 0; y < 256; y++)
                {
                    for (int x = 0; x < 256; x++)
                    {
                        const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(
                            static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                        if (!pBlock)
                        {
                            continue;
                        }
                        const u16 words[4] = {pBlock->mLeft, pBlock->mRight, pBlock->mTop, pBlock->mBottom};
                        const int nx[4] = {x - 1, x + 1, x, x};
                        const int ny[4] = {y, y, y - 1, y + 1};
                        const float fx = static_cast<float>(x), fy = static_cast<float>(y);
                        const float z0 = static_cast<float>(level), z1 = z0 + 1.0f;
                        // The face's own rectangle: one axis is the plane it lies on (thin box), the other spans the
                        // cell (wide box), and a covering triangle's centroid has to fall inside it.
                        const float boxMinX[4] = {fx - 0.06f, fx + 1.0f - 0.06f, fx + 0.05f, fx + 0.05f};
                        const float boxMaxX[4] = {fx + 0.06f, fx + 1.0f + 0.06f, fx + 0.95f, fx + 0.95f};
                        const float boxMinY[4] = {fy + 0.05f, fy + 0.05f, fy - 0.06f, fy + 1.0f - 0.06f};
                        const float boxMaxY[4] = {fy + 0.95f, fy + 0.95f, fy + 0.06f, fy + 1.0f + 0.06f};
                        for (int f = 0; f < 4; f++)
                        {
                            const u16 word = words[f];
                            const int qx = nx[f], qy = ny[f];
                            const gmp_block_info* pN = (qx < 0 || qy < 0 || qx > 255 || qy > 255)
                                                           ? NULL
                                                           : gMap_0x370->GetBlockOrNull(static_cast<u8>(qx), static_cast<u8>(qy),
                                                                                        static_cast<u8>(level));
                            const u16 wordTile = static_cast<u16>(word & block_face::tile_idx_mask);
                            const bool hasWall = faceCollides(word);
                            if (!hasWall)
                            {
                                // A wall the map gives a tile but no collision bit (a `flat` panel, a decorative
                                // side): the top-down view draws it whenever its camera faces that side, and the
                                // bake never rebuilds it. If the finished mesh does not cover the face either, the
                                // 3D camera looks through a wall the map paints.
                                if (wordTile != 0 &&
                                    !PortWorld3D::CoveredBox(0, total, boxMinX[f], boxMaxX[f], boxMinY[f], boxMaxY[f],
                                                             z0 + 0.05f, z1 - 0.05f))
                                {
                                    deco++;
                                    if (pFile)
                                    {
                                        fprintf(pFile,
                                                "deco,%u,%d,%d,%d,%04x,%d,%d,%02x,%04x,%04x\n", level, x, y, f, word,
                                                wordTile, (word >> 13) & 7, pBlock->mSlopeType, pBlock->mLid,
                                                pN ? pN->mLid : 0);
                                    }
                                }
                                // No wall in the word at all. On an open side next to a walled neighbour in the same
                                // plane this is a gap in a facade: the 2D view never shows the side, so the map data
                                // can leave it empty, and in 3D the camera looks through it.
                                if (wordTile == 0 && pBlock->mLid != 0 && (!pN || pN->mLid == 0))
                                {
                                    const int ax = (f < 2) ? 0 : 1;
                                    const int ay = (f < 2) ? 1 : 0;
                                    int walled = 0;
                                    for (int step = -1; step <= 1; step += 2)
                                    {
                                        const int sx = x + ax * step, sy = y + ay * step;
                                        if (sx < 0 || sy < 0 || sx > 255 || sy > 255)
                                        {
                                            continue;
                                        }
                                        const gmp_block_info* pA = gMap_0x370->GetBlockOrNull(
                                            static_cast<u8>(sx), static_cast<u8>(sy), static_cast<u8>(level));
                                        if (!pA)
                                        {
                                            continue;
                                        }
                                        const u16 w2 = f == 0   ? pA->mLeft
                                                       : f == 1 ? pA->mRight
                                                       : f == 2 ? pA->mTop
                                                                : pA->mBottom;
                                        if (faceCollides(w2) && (w2 & block_face::tile_idx_mask) != 0)
                                        {
                                            walled++;
                                        }
                                    }
                                    if (walled > 0)
                                    {
                                        gap++;
                                        if (pFile)
                                        {
                                            fprintf(pFile, "gap,%u,%d,%d,%d,%04x,0,0,%02x,%04x,%04x\n", level, x, y, f,
                                                    word, pBlock->mSlopeType, pBlock->mLid, pN ? pN->mLid : 0);
                                        }
                                    }
                                }
                                continue;
                            }
                            if (wordTile == 0)
                            {
                                notile++;
                                if (pFile)
                                {
                                    fprintf(pFile, "notile,%u,%d,%d,%d,%04x,0,0,%02x,%04x,%04x\n", level, x, y, f, word,
                                            pBlock->mSlopeType, pBlock->mLid, pN ? pN->mLid : 0);
                                }
                                continue;
                            }
                            if (!PortWorld3D::CoveredBox(0, total, boxMinX[f], boxMaxX[f], boxMinY[f], boxMaxY[f],
                                                         z0 + 0.05f, z1 - 0.05f))
                            {
                                missing++;
                                if (pFile)
                                {
                                    fprintf(pFile, "uncovered,%u,%d,%d,%d,%04x,%d,%d,%02x,%04x,%04x\n", level, x, y, f,
                                            word, wordTile, (word >> 13) & 7, pBlock->mSlopeType, pBlock->mLid,
                                            pN ? pN->mLid : 0);
                                }
                            }
                        }
                    }
                }
            }
            // An empty cell inside a facade: no block at this level, but the neighbours around it have walls
            // pointing into it. The 2D view draws the roof over such a well and nobody sees in; the 3D camera does.
            int well = 0;
            const int sideDx[4] = {-1, 1, 0, 0};
            const int sideDy[4] = {0, 0, -1, 1};
            for (u32 level = 0; level < 8; level++)
            {
                for (int y = 0; y < 256; y++)
                {
                    for (int x = 0; x < 256; x++)
                    {
                        const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(
                            static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                        if (pBlock && pBlock->mLid != 0)
                        {
                            continue;
                        }
                        int walls = 0;
                        u16 firstWord = 0;
                        int firstSide = 0;
                        for (int f = 0; f < 4; f++)
                        {
                            const int qx = x + sideDx[f], qy = y + sideDy[f];
                            if (qx < 0 || qy < 0 || qx > 255 || qy > 255)
                            {
                                continue;
                            }
                            const gmp_block_info* pN = gMap_0x370->GetBlockOrNull(
                                static_cast<u8>(qx), static_cast<u8>(qy), static_cast<u8>(level));
                            if (!pN)
                            {
                                continue;
                            }
                            // The neighbour's face pointing into this cell: side 0 of this cell faces x-1, so the
                            // wall we want is the neighbour's right face (1), and so on.
                            const u16 w2 = f == 0 ? pN->mRight : (f == 1 ? pN->mLeft : (f == 2 ? pN->mBottom : pN->mTop));
                            if (faceCollides(w2) && (w2 & block_face::tile_idx_mask) != 0)
                            {
                                walls++;
                                if (!firstWord)
                                {
                                    firstWord = w2;
                                    firstSide = f;
                                }
                            }
                        }
                        if (walls >= 2)
                        {
                            well++;
                            if (pFile)
                            {
                                fprintf(pFile, "well,%u,%d,%d,%d,%04x,0,0,%02x,%04x,%d\n", level, x, y, firstSide,
                                        firstWord, pBlock ? pBlock->mSlopeType : 0, pBlock ? pBlock->mLid : 0, walls);
                            }
                        }
                    }
                }
            }
            fprintf(stderr,
                    "[render3d] wall check: %d collision faces with a tile the mesh does not cover, %d non-collision "
                    "faces with a tile the mesh does not cover, %d faces with no tile, %d facade gaps (no wall word "
                    "between walled neighbours), %d open cells walled in on 2+ sides -> %s\n",
                    missing, deco, notile, gap, well, pCheck);
            if (pFile)
            {
                fclose(pFile);
            }
        }
    }
    PortWorld3D::SetHoleBits(sHoleBits, sizeof(sHoleBits));
    gZCoord = savedZ;
    fprintf(stderr,
            "[render3d] geometry check: %d lidded blocks, %d without geometry; %d faces without geometry, %d empty "
            "cells, %d triangles captured\n",
            lidded, liddedWithoutGeometry, blanksWithoutGeometry, exempt, PortWorld3D::CapturedCount());
    return true;
}
// Re-reads the water textures from the live tile table. The tile textures are recreated when the game reloads the
// tile set, so the renderer's list is refreshed every frame (cheap: a table walk and a handful of pointers).
void RefreshWaterTextures()
{
    CollectWaterTextures(false);
}

bool IsWaterTileNumber(unsigned short tile);

// The tile as the map stores it (the lid word's own number, before any animation remap): the same question the bake
// asks to find the level's water cells, and the one the 2D view can answer for the tile it is about to draw.
bool IsWaterLidTile(unsigned short storedTile)
{
    if (!storedTile || !gGtx_0x106C)
    {
        return false;
    }
    if (gGtx_0x106C->IsWaterTile(storedTile))
    {
        return true;
    }
    return IsWaterTileNumber(static_cast<unsigned short>(gGtx_0x106C->GetTile(storedTile)));
}

// The tile number of a water tile: the index gTextureCache_15D8->GetTexture takes, as RefreshWaterTextures resolves it.
bool IsWaterTileNumber(unsigned short tile)
{
    if (sWaterNumbers.empty())
    {
        CollectWaterTextures(false);
    }
    for (size_t i = 0; i < sWaterNumbers.size(); i++)
    {
        if (sWaterNumbers[i] == tile)
        {
            return true;
        }
    }
    return false;
}

} // namespace PortWorldBake

namespace PortWorld3D
{
// The top-down view draws a cell by its tile number (MapRenderer) rather than by the texture the 3D bake saw, and the
// STexture objects the two hand out are not the same ones: this is the number-based answer for that view.
bool IsWaterTileNumber(unsigned short tile)
{
    return PortWorldBake::IsWaterTileNumber(tile);
}

bool IsWaterLidTile(unsigned short storedTile)
{
    return PortWorldBake::IsWaterLidTile(storedTile);
}
} // namespace PortWorld3D
