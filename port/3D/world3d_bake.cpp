#include "world3d_bake.hpp"

#include "TextureCache.hpp"

// First, and alone with it: MapRenderer.hpp brings the d3ddll structures, which the renderer's own headers mirror.
#include "MapRenderer.hpp"

#include "Camera.hpp"
#include "DoorPool.hpp"

#include "world3d_capture.hpp"
#include <SDL3/SDL.h>

#include "block_face.hpp"
#include "face_fill.hpp"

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
#include "GameSession.hpp"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <iterator>
#include <map>
#include <string>
#include <vector>
#include <algorithm>

namespace PortWorldBake
{
// Turn 680: the fill records as painted (face_fill.hpp, facefills_<map>.csv), keyed by block face, so the coordinates HUD can say
// which record painted the face under the reticle and with what tile, rotation and flip.
struct FillRecord
{
    unsigned short mTile;
    unsigned char mRotation;
    unsigned char mFlip;
    char mKind[24];
};
std::map<unsigned int, FillRecord> sFillRecords;
unsigned int FillKey(int x, int y, int level, int side)
{
    return (static_cast<unsigned int>(level & 7) << 24) | (static_cast<unsigned int>(y & 0xFF) << 16) |
           (static_cast<unsigned int>(x & 0xFF) << 8) | static_cast<unsigned int>(side & 7);
}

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
// The two tables MapRenderer::DrawDiagonal*Face uses on the slanted quad; the vertex order is the order the game
// projects its corners in, so the same base square and driver transform as a flat wall apply.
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

// The surface height of a ramp block at the cell's four corners (0=(x,y), 1=(x+1,y), 2=(x+1,y+1), 3=(x,y+1)), in
// storeys — the game's slope table (Source/map_0x370.cpp gGmpSlopes), the same one MapRenderer::DrawGradientSlope*
// reads. The table runs from the lowest step of the gradient up: entry 9 is (1, 8, 7), level 7, z 0..1/8 — the level
// counts down as the ramp rises (MapRenderer.cpp: slope_z = (gGradientSize - gGradientLevel) / gGradientSize).
// False when the block is not a ramp.
bool RampCornerHeights(u8 slope, float hs[4])
{
    const int idx = (slope >> 2) & 63;
    if (idx == 0 || idx > 44)
    {
        return false;
    }
    int dir = 1;
    float lo = 0.0f;
    float hi = 1.0f;
    if (idx <= 8)
    {
        dir = ((idx - 1) >> 1) + 1;
        lo = (idx % 2) == 1 ? 0.0f : 0.5f;
        hi = lo + 0.5f;
    }
    else if (idx <= 40)
    {
        dir = (idx - 9) / 8 + 1;
        lo = static_cast<float>((idx - 9) % 8) / 8.0f;
        hi = lo + 0.125f;
    }
    else
    {
        dir = idx - 40;
    }
    switch (dir)
    {
    case 1:  // high at y = 0
        hs[0] = hi; hs[1] = hi; hs[2] = lo; hs[3] = lo;
        break;
    case 2:  // high at y = 1
        hs[0] = lo; hs[1] = lo; hs[2] = hi; hs[3] = hi;
        break;
    case 3:  // high at x = 0
        hs[0] = hi; hs[1] = lo; hs[2] = lo; hs[3] = hi;
        break;
    default:  // high at x = 1
        hs[0] = lo; hs[1] = hi; hs[2] = hi; hs[3] = lo;
        break;
    }
    return true;
}

// CSV field split: trims blanks, drops the line end, returns the field count. Lowercases each field so the header
// names and the face/slope words compare without caring about case.
int SplitCsvFields(char* text, char** fields, int maxFields)
{
    int count = 0;
    char* p = text;
    while (count < maxFields)
    {
        fields[count++] = p;
        char* comma = strchr(p, ',');
        char* end = comma;
        if (!end)
        {
            end = p + strlen(p);
        }
        char* q = end;
        while (q > p && (q[-1] == '\r' || q[-1] == '\n' || q[-1] == ' ' || q[-1] == '\t'))
        {
            q--;
        }
        *q = '\0';
        for (char* s = p; s < q; s++)
        {
            *s = static_cast<char>(tolower(static_cast<unsigned char>(*s)));
        }
        if (!comma)
        {
            break;
        }
        p = comma + 1;
    }
    return count;
}

const char* CsvField(char** fields, int count, int col)
{
    return (col >= 0 && col < count) ? fields[col] : "";
}

// A fill record's face word to the side index: 0 left (-x), 1 right (+x), 2 top (-y), 3 bottom (+y), 4 lid,
// 5 lid underside, 6 diagonal face. Names or the old numbers both read.
int FaceIndex(const char* text)
{
    if (text[0] >= '0' && text[0] <= '9')
    {
        const int n = atoi(text);
        return (n >= 0 && n <= 6) ? n : -1;
    }
    if (strcmp(text, "left") == 0) return 0;
    if (strcmp(text, "right") == 0) return 1;
    if (strcmp(text, "top") == 0) return 2;
    if (strcmp(text, "bottom") == 0) return 3;
    if (strcmp(text, "lid") == 0) return 4;
    if (strcmp(text, "underside") == 0 || strcmp(text, "under") == 0) return 5;
    if (strcmp(text, "diagonal") == 0 || strcmp(text, "diag") == 0) return 6;
    return -1;
}

namespace
{
// The map's own tile animations; one without a map entry is a door's.
template <typename Visit>
void ForAnimatedTiles(Visit visit)
{
    for (TileAnim* pAnim = gTileAnimPool ? gTileAnimPool->mPool.GetFirstUsed() : NULL; pAnim; pAnim = pAnim->mpNext)
    {
        if (pAnim->mPtr)
        {
            visit(*pAnim);
        }
    }
}

template <typename Visit>
void ForDoors(Visit visit)
{
    for (int i = 0; gDoor_4D4 && i < gDoor_4D4->mCount; i++)
    {
        for (const DoorData* pDoor : {gDoor_4D4->mDoors[i].mPrimaryDoorData, gDoor_4D4->mDoors[i].mSecondaryDoorData})
        {
            if (pDoor)
            {
                visit(*pDoor);
            }
        }
    }
}

// Doors get the tile numbers the map leaves free (gtx_0x106C::GetFirstFreeReservedTileIdx).
bool IsDoorFace(u16 word)
{
    return (word & block_face::tile_idx_mask) >= 992;
}

const STexture* ArtNow(u16 word)
{
    return gTextureCache_15D8->GetTexture(gGtx_0x106C->GetTile(word & block_face::tile_idx_mask));
}

// What a door's leaf shows now, NULL when a script took its block away.
const STexture* DoorArtNow(const DoorData& door)
{
    const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(door.mX, door.mY, door.mZ);
    if (!pBlock)
    {
        return NULL;
    }
    const u16 faces[4] = {pBlock->mLeft, pBlock->mRight, pBlock->mTop, pBlock->mBottom};
    return ArtNow(faces[door.mFace - 1]);
}
} // namespace

bool ShowTiles()
{
    ForAnimatedTiles([](TileAnim& anim)
                     { PortWorld3D::ShowTile(gTextureCache_15D8->GetTexture(anim.mBase), ArtNow(anim.mBase)); });
    bool doorMoved = false;
    ForDoors([&](const DoorData& door) { doorMoved |= PortWorld3D::ShowTile(&door, DoorArtNow(door)); });
    return doorMoved;
}

namespace
{
// The columns the game keeps apart from the map file's own, each with a fingerprint of its blocks.
template <typename Visit>
void ForChangedColumns(Visit visit)
{
    for (u32 i = 0; gMap_0x370 && i < static_cast<u32>(gMap_0x370->mObj.mMaxIdx); i++)
    {
        const gmp_dmap_info& column = gMap_0x370->mObj.mDmapInfos[i];
        unsigned int hash = 2166136261u;
        const auto add = [&hash](unsigned int value) { hash = (hash ^ value) * 16777619u; };
        for (u8 z = 0; z < 8; z++)
        {
            const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(column.mX, column.mY, z);
            if (!pBlock)
            {
                add(0);
                continue;
            }
            for (const u16 word : {pBlock->mLeft, pBlock->mRight, pBlock->mTop, pBlock->mBottom, pBlock->mLid})
            {
                add(IsDoorFace(word) ? block_face::tile_idx_mask : word);
            }
            add(pBlock->mSlopeType);
        }
        visit(static_cast<int>(column.mX), static_cast<int>(column.mY), hash);
    }
}

// Those columns as the last bake read them (y * 256 + x), and where it found water.
std::map<int, unsigned int> sBakedColumns;

// Calls pTexel(0x00RRGGBB) for every pixel of a tile's picture (PalEntry: u16 m565[512], u32 mRgba[2][256], u32 mRaw[256]).
template <typename F>
void EachTexel(const STexture* pTile, F pTexel)
{
    const u32* pPal = reinterpret_cast<const u32*>(pTile->field_18_pPaltData) + (512 / 2) + 512;
    for (int y = 0; y < pTile->field_10_height; y++)
    {
        const u8* pSrc = pTile->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
        for (int x = 0; x < pTile->field_E_width; x++)
        {
            pTexel(pPal[pSrc[x]] & 0xFFFFFFu);
        }
    }
}

// Turn 1211: grass the tile set does not list as `grass_dirt_floor`: bare squares in a lawn that grows blades. The Industrial
// District lists the lawn of tile 210, the worn grass (202) and the edges of its cobbled paths (192 to 212) as `grass_dirt_wall`;
// such a tile counts when a twentieth of its picture has the very colours of the map's own grass. Other tiles have no kind or
// a wrong one, and no measure of the colours tells them from the hazard stripes on a road, so they are named here, for the three tile
// sets together: lawns beside brick and pink paths, over a rock, worn to the earth. A number means another picture in another
// set, so the picture has to show some of the lawn's colours as well, and 462 is a metal floor in the Industrial District. The shader still grows blades on the green pixels alone.
// Returns how many tiles were added.
constexpr u16 kUnlistedGrass[] = {462, 463, 477, 531, 576, 578, 579, 582, 583, 584, 586, 598, 600, 605, 606, 607};

int AddGrassLikeTiles()
{
    const auto texture = [](u32 t) -> const STexture* {
        const u16 tile = static_cast<u16>(gGtx_0x106C->GetTile(static_cast<u16>(t)));
        const STexture* pTex = tile ? gTextureCache_15D8->GetTexture(tile) : NULL;
        return pTex && pTex->field_14_original_pixel_data_ptr && pTex->field_18_pPaltData ? pTex : NULL;
    };
    // (GrassGreen in world_frag_main.glsl, half way up its slopes)
    const auto green = [](u32 c) {
        const float red = static_cast<float>((c >> 16) & 0xFF), grn = static_cast<float>((c >> 8) & 0xFF), blue = static_cast<float>(c & 0xFF);
        return grn - 0.5f * (red + blue) > 0.125f * std::max(grn, 10.0f) && grn > 0.965f * red;
    };
    std::vector<u32> colours;
    for (u32 t = 1; t < block_face::tile_idx_mask + 1; t++)
    {
        const STexture* pTex = gGtx_0x106C->mSpec[t] == tile_spec::grass_dirt_floor ? texture(t) : NULL;
        if (pTex)
        {
            EachTexel(pTex, [&](u32 c) {
                if (green(c))
                {
                    colours.push_back(c);
                }
            });
            std::sort(colours.begin(), colours.end());
            colours.erase(std::unique(colours.begin(), colours.end()), colours.end());
        }
    }
    std::vector<bool> lids(block_face::tile_idx_mask + 1, false);
    for (s32 cell = 0; cell < 256 * 256 * 8; cell++)
    {
        const gmp_block_info* pB = gMap_0x370->GetBlockOrNull(static_cast<u8>(cell & 255), static_cast<u8>((cell >> 8) & 255), static_cast<u8>(cell >> 16));
        if (pB)
        {
            lids[pB->mLid & block_face::tile_idx_mask] = true;
        }
    }
    int added = 0;
    for (u32 t = 1; t < block_face::tile_idx_mask + 1 && !colours.empty(); t++)
    {
        const int kind = gGtx_0x106C->mSpec[t];
        const bool dirt = kind == tile_spec::grass_dirt_wall;
        const bool named = kind != tile_spec::grass_dirt_floor && kind != tile_spec::metal_floor &&
                           std::find(std::begin(kUnlistedGrass), std::end(kUnlistedGrass), t) != std::end(kUnlistedGrass);
        const STexture* pTex = lids[t] && (dirt || named) ? texture(t) : NULL;
        if (!pTex)
        {
            continue;
        }
        int same = 0, all = 0;
        EachTexel(pTex, [&](u32 c) {
            same += std::binary_search(colours.begin(), colours.end(), c) ? 1 : 0;
            all++;
        });
        if (same * (dirt ? 20 : 50) >= all)
        {
            PortWorld3D::AddGrassTexture(pTex);
            added++;
            if (getenv("REG2_3D_GRASSDBG"))
            {
                fprintf(stderr, "[grassdbg] tile %u (kind %d) grows grass too: %d of 100 pixels in the colours of the lawn\n", t, kind, same * 100 / std::max(all, 1));
            }
        }
    }
    return added;
}
unsigned char sWaterCells[8 * 256 * 256 / 8];

void NoteBakedColumns()
{
    sBakedColumns.clear();
    ForChangedColumns([](int x, int y, unsigned int hash) { sBakedColumns[y * 256 + x] = hash; });
}

// The lid word carries flags (flat, rotation) above the ten-bit tile number. The tile spec says whether the stored
// tile is water and does not change with the tile animation's current frame, which is why the cell count goes by the
// tile itself; the resolved texture is only a fallback for a tile that animates into water without a water spec of
// its own.
bool IsWaterLid(u16 lid)
{
    const u16 tile = static_cast<u16>(lid & block_face::tile_idx_mask);
    return tile && (gGtx_0x106C->IsWaterTile(tile) ||
                    std::find(sWaterNumbers.begin(), sWaterNumbers.end(), static_cast<u16>(gGtx_0x106C->GetTile(tile))) !=
                        sWaterNumbers.end());
}

// A face the bake paints of its own (the end of Bake), kept for the bakes of a part of the level.
struct FillRow
{
    unsigned char mX, mY, mLevel, mSide;
    u16 mWord;
    bool mRamp;
    float mShade;
};
std::vector<FillRow> sFillRows;

// The blocks a map tree is made of.
struct TreeCell
{
    int mX, mY, mLevel;
};
std::vector<TreeCell> sTreeCells;
} // namespace

unsigned int Edits()
{
    unsigned int all = 2166136261u;
    ForChangedColumns([&all](int x, int y, unsigned int hash) {
        all = (all ^ static_cast<unsigned int>(y * 256 + x)) * 16777619u;
        all = (all ^ hash) * 16777619u;
    });
    return all;
}

bool ChangedAreas(int shift, std::vector<int>* pAreas, std::vector<int>* pColumns)
{
    size_t known = 0;
    ForChangedColumns([&](int x, int y, unsigned int hash) {
        const std::map<int, unsigned int>::const_iterator baked = sBakedColumns.find(y * 256 + x);
        known += baked != sBakedColumns.end() ? 1 : 0;
        if (baked != sBakedColumns.end() && baked->second == hash)
        {
            return;
        }
        pColumns->push_back(y * 256 + x);
        // The cells beside it too: whether the wall between two cells is drawn for one side or for both goes by both.
        for (int cell = 0; cell < 9; cell++)
        {
            const int cx = x + cell % 3 - 1, cy = y + cell / 3 - 1;
            const int area = ((cy >> shift) << 8) | (cx >> shift);
            if (cx >= 0 && cy >= 0 && cx < 256 && cy < 256 &&
                std::find(pAreas->begin(), pAreas->end(), area) == pAreas->end())
            {
                pAreas->push_back(area);
            }
        }
    });
    // A column that is the map file's own again (another save loaded) is in no list: that is for a whole bake.
    return known == sBakedColumns.size();
}

// reG2-3D turn 629: the bake captures exactly the geometry the game's own renderer draws — no face, lid, slab, kerb
// face, tree or "repair" of its own. The top-down view is the game's own picture and the 3D view is built from the
// same triangles, so nothing appears in 3D that the map does not draw. Everything that used to be invented here
// (collision-wall fills, decoration rebuilds, rebuilt lids, road slabs, grating undersides, hole boxes, undersides,
// gap fills, per-cell paving, the fallback floor, tree models) was removed in turn 629; what is missing in 3D is now
// measured in the map editor (tools/editor3d) from the map data itself.
//
// The one thing the bake adds are the faces the map leaves out because nobody sees them from above (face_fill.hpp),
// and those a person painted in that editor (`data/facefills_<map>.csv`). Those triangles are marked as the bake's own
// (SetCaptureFromBake), so the top-down view never shows them (world3d.cpp leaves bake batches out of it).
//
// With `pAreas` only those areas are baked (ChangedAreas), by the same steps: the walk goes over their cells and the ring
// of cells round them, and what is kept per cell from the last bake is written over inside them. False when the change is
// one the rest of the level depends on.
bool Bake(const std::vector<int>* pAreas, int areaShift, const std::vector<int>* pColumns)
{
    const bool whole = pAreas == NULL;
    // 1 for the cells that are only captured, for what their walls do to those beside them; 2 for the baked ones.
    static unsigned char sWanted[256 * 256];
    memset(sWanted, whole ? 2 : 0, sizeof(sWanted));
    s32 minCell[2] = {0, 0}, maxCell[2] = {255, 255};
    if (!whole)
    {
        minCell[0] = minCell[1] = 255;
        maxCell[0] = maxCell[1] = 0;
        for (const int area : *pAreas)
        {
            const int size = 1 << areaShift, x0 = (area & 0xFF) << areaShift, y0 = (area >> 8) << areaShift;
            for (int y = std::max(y0 - 1, 0); y <= std::min(y0 + size, 255); y++)
            {
                for (int x = std::max(x0 - 1, 0); x <= std::min(x0 + size, 255); x++)
                {
                    const bool inside = x >= x0 && y >= y0 && x < x0 + size && y < y0 + size;
                    sWanted[y * 256 + x] = std::max<unsigned char>(sWanted[y * 256 + x], inside ? 2 : 1);
                    minCell[0] = std::min(minCell[0], x), maxCell[0] = std::max(maxCell[0], x);
                    minCell[1] = std::min(minCell[1], y), maxCell[1] = std::max(maxCell[1], y);
                }
            }
        }
    }
    sKerbDrop = 0.0f;
    if (!gpMapRenderer || !gMap_0x370)
    {
        return false;
    }
    // An animated tile is captured as itself, not as the frame it shows now, or its faces could not be told from the
    // plain ones of that frame. All its frames are named first: the relief maps have to know whose art they are.
    ForAnimatedTiles([](TileAnim& anim) {
        for (int f = 0; f < anim.mPtr->mAnimLength; f++)
        {
            PortWorld3D::ShowTile(gTextureCache_15D8->GetTexture(anim.mBase),
                                  gTextureCache_15D8->GetTexture(anim.mPtr->mTiles[f]));
        }
    });
    ShowTiles();
    ForAnimatedTiles([](TileAnim& anim) { gGtx_0x106C->SetTileRemap(anim.mBase, anim.mBase); });
    // REG2_3D_BLOCKDUMP=<csv>: every map block that carries anything, for offline analysis of the level data
    // (bridges over roads, ramps, blocks with no tile). The same block table the bake walks, written once per map.
    if (const char* pBlockDump = whole ? getenv("REG2_3D_BLOCKDUMP") : NULL)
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
    const u32 savedZ = gZCoord;
    // The solid cells go to the renderer as a bit grid, so the draw can walk a sight line without the game's headers.
    static unsigned char sSolidBits[256 * 256 * 8 / 8];
    // Clears the baked cells in one of these grids.
    const auto clearWanted = [&](unsigned char* pBits) {
        for (size_t cell = 0; cell < 256u * 256u * 8u; cell++)
        {
            if (sWanted[cell & 0xFFFF] == 2)
            {
                pBits[cell >> 3] &= static_cast<unsigned char>(~(1u << (cell & 7)));
            }
        }
    };
    // The cells that block the player but have nothing drawn in them; the debug view draws them as boxes.
    static unsigned char sHoleBits[256 * 256 * 8 / 8];
    memset(sHoleBits, 0, sizeof(sHoleBits));
    // Turn 871: the occluder cells of the occlusion grid (World3D::SetMassBits), and the cells the capture drew
    // geometry in (the hole pass below needs them too).
    static unsigned char sMassBits[256 * 256 * 8 / 8];
    memset(sMassBits, 0, sizeof(sMassBits));
    static unsigned char sGeometryBits[256 * 256 * 8 / 8];
    int lidded = 0;
    int liddedWithoutGeometry = 0;
    int blanksWithoutGeometry = 0;
    int exempt = 0;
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
    if (const char* pTiles = whole ? getenv("REG2_3D_TILESHOT") : NULL)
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
    if (const char* pAtlas = whole ? getenv("REG2_3D_TILEATLAS") : NULL)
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
    // table the faces were resolved through.
    if (whole && gGtx_0x106C && gTextureCache_15D8)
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
        // Tile 0 as well: a few ramps carry it, and the game draws them.
        PortWorld3D::RegisterTileNumber(gTextureCache_15D8->GetTexture(0), 0);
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
    // A tree the map builds as a small volume of blocks: a 2x2 footprint of flat canopy lids carrying foliage art
    // and, at the level above, sloped blocks whose side walls carry the same cut-out foliage picture (the map's way
    // of giving a tree a rounded crown). Any block touching that art belongs to the tree and is replaced as a whole.
    const auto faceIsFoliage = [&resolveTile, &tileIsFoliage](u16 word) -> bool {
        if ((word & block_face::tile_idx_mask) == 0)
        {
            return false;
        }
        const STexture* pTex = resolveTile(word);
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
    // The water: the tile indices the tile set marks as water, resolved to their textures and handed to the renderer,
    // which ripples anything drawn with them. The tile is the level's own; nothing about the map changes.
    if (whole && gGtx_0x106C && gTextureCache_15D8)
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
        memset(sWaterCells, 0, sizeof(sWaterCells));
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
                    const bool isWater = IsWaterLid(pBlock->mLid);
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
                                const size_t bit = (static_cast<size_t>(level) * 256u + static_cast<size_t>(y)) * 256u +
                                                   static_cast<size_t>(x);
                                sWaterCells[bit >> 3] |= static_cast<unsigned char>(1u << (bit & 7));
                            }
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
        grassTiles += AddGrassLikeTiles();
        // Where the grass actually is: REG2_3D_GRASSDBG prints the first cells, so the shader can be looked at on
        // real ground instead of hunted for by driving around. Only then: asking every cell of the map against every
        // tile number took half of the whole bake.
        int grassCells = 0;
        const bool grassDbg = getenv("REG2_3D_GRASSDBG") != NULL;
        for (s32 y = 0; grassDbg && y < 256; y++)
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
                        if (grassCells <= 8)
                        {
                            fprintf(stderr, "[grassdbg] cell %d,%d level %u (lid %04x)\n", x, y, level, pB->mLid);
                        }
                    }
                }
            }
        }
        fprintf(stderr, "[render3d] grass: %d tile textures\n", grassTiles);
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
    // What the rest of the level goes by: where there is water (the mirror's plane, the sea round the city) and which
    // tiles are roads (their sheen, their relief). A changed block that is of these is for a whole bake.
    // A road tile stays one when its last arrows go.
    if (!whole)
    {
        bool alone = gGtx_0x106C && gTextureCache_15D8;
        // The water list follows the animations from frame to frame; the batches know a tile by its base frame, which
        // is what the map shows now.
        CollectWaterTextures(false);
        const int roads = PortWorld3D::RoadTextureCount();
        for (const int column : *pColumns)
        {
            for (int level = 0; alone && level < 8; level++)
            {
                const gmp_block_info* pB = gMap_0x370->GetBlockOrNull(
                    static_cast<u8>(column & 0xFF), static_cast<u8>(column >> 8), static_cast<u8>(level));
                const size_t cell = static_cast<size_t>(level) * 256u * 256u + static_cast<size_t>(column);
                alone = (pB && IsWaterLid(pB->mLid)) == ((sWaterCells[cell >> 3] & (1u << (cell & 7))) != 0);
                if (pB && pB->mArrows != 0 && (pB->mLid & block_face::tile_idx_mask) != 0)
                {
                    PortWorld3D::AddRoadTexture(resolveTile(pB->mLid));
                }
            }
        }
        if (!alone || PortWorld3D::RoadTextureCount() != roads)
        {
            ForAnimatedTiles([](TileAnim& anim) { anim.ApplyCurrentFrame(); });
            return false;
        }
    }
    // The tree blocks are dropped from the world mesh and turned into tree models after the loop (see blockIsTree).
    std::erase_if(sTreeCells, [](const TreeCell& cell) { return sWanted[cell.mY * 256 + cell.mX] == 2; });
    clearWanted(sSolidBits);
    // The game's own geometry: every block of every level through MapRenderer::RenderBlockAt, with nothing added.
    if (whole)
    {
        PortWorld3D::BeginCapture();
    }
    else
    {
        PortWorld3D::BeginPatchCapture(sWanted);
    }
    for (u32 level = 0; level < 8; level++)
    {
        const int levelStart = PortWorld3D::CapturedCount();
        gpMapRenderer->PortBeginLayer(level);
        for (s32 y = minCell[1]; y <= maxCell[1]; y++)
        {
            for (s32 x = minCell[0]; x <= maxCell[0]; x++)
            {
                const unsigned char wanted = sWanted[y * 256 + x];
                if (!wanted)
                {
                    continue;
                }
                PortWorld3D::SetCaptureCell(static_cast<int>(level) * 65536 + y * 256 + x, x, y);
                const gmp_block_info* pBlock =
                    gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                // A map tree is a little volume of foliage blocks: its whole geometry (the canopy lids and the sloped
                // crown walls) is dropped here and one tree model takes its place after the bake.
                if (blockIsTree(pBlock))
                {
                    if (wanted == 2)
                    {
                        sTreeCells.push_back({x, y, static_cast<int>(level)});
                    }
                    continue;
                }
                const int before = PortWorld3D::CapturedCount();
                s32 px = x;
                s32 py = y;
                if (gViewCamera)
                {
                    // The game's renderer drops a face whose projection points away from the screen centre: the two
                    // sides of a block each show only on one side of the player's 2D camera. Drawing the block from
                    // two opposite sides puts every face in the capture; the copies the two passes share are dropped
                    // right after. The offset sits off the block's diagonals so a diagonal wall's half-plane test
                    // never lands exactly on its boundary.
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
                        PortWorld3D::DedupeCapturedFrom(before, x, y);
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
                if (IsDoorFace(pBlock->mLeft) || IsDoorFace(pBlock->mTop))
                {
                    ForDoors([&](const DoorData& door) {
                        if (door.mX == x && door.mY == y && door.mZ == level)
                        {
                            PortWorld3D::KeyCaptured(before, DoorArtNow(door), &door);
                        }
                    });
                }
                if (wanted != 2)
                {
                    continue;
                }
                // The solid cells: a cell with a lid is mass the camera sight line cannot pass. A lid that is a
                // picture of an object (an awning, a hanging lamp, the overhead cables) is decoration over an open
                // cell, not mass.
                const size_t cell = (static_cast<size_t>(level) * 256u + static_cast<size_t>(y)) * 256u +
                                    static_cast<size_t>(x);
                if (pBlock->mLid &&
                    !tileIsObject(reinterpret_cast<const void*>(resolveTile(static_cast<u16>(pBlock->mLid)))))
                {
                    sSolidBits[cell >> 3] |= static_cast<unsigned char>(1u << (cell & 7));
                    lidded++;
                    if (after == before)
                    {
                        liddedWithoutGeometry++;
                    }
                }
                else if (after == before)
                {
                    if (pBlock->mLeft == 0 && pBlock->mRight == 0 && pBlock->mTop == 0 && pBlock->mBottom == 0 &&
                        pBlock->mSlopeType == 0)
                    {
                        exempt++;
                    }
                    else
                    {
                        blanksWithoutGeometry++;
                    }
                }
            }
        }
        if (whole)
        {
            fprintf(stderr, "[render3d] bake level %u: %d triangles\n", level,
                    PortWorld3D::CapturedCount() - levelStart);
        }
    }
    PortWorld3D::EndCapture();
    // The carriageway stays at the pavement's own height: the 3D view keeps the map's geometry exactly as the map has
    // it. REG2_3D_KERB=1 brings the old 0.03 drop back for comparison only.
    if (getenv("REG2_3D_KERB"))
    {
        const float drop = kKerbDrop;
        const int moved = PortWorld3D::LowerRoadSurfaces(drop, &RoadCell);
        sKerbDrop = moved > 0 ? drop : 0.0f;
        fprintf(stderr, "[render3d] kerb: %d road triangles lowered by %.3f\n", moved, drop);
    }
    // Which solid cells have nothing drawn in them: telemetry and the debug view's hole boxes, never geometry.
    {
        // The triangles of a part of the level mark their own cells; the others keep the mark they had.
        static unsigned char sCapturedBits[256 * 256 * 8 / 8];
        PortWorld3D::MarkGeometryCells(sCapturedBits, sizeof(sCapturedBits));
        clearWanted(sGeometryBits);
        for (size_t cell = 0; cell < 256u * 256u * 8u; cell++)
        {
            if (sWanted[cell & 0xFFFF] == 2)
            {
                sGeometryBits[cell >> 3] |= static_cast<unsigned char>(sCapturedBits[cell >> 3] & (1u << (cell & 7)));
            }
        }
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
                const gmp_block_info* pBlock =
                    gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
                if (pBlock && (pBlock->mLid & block_face::tile_idx_mask) != 0)
                {
                    paintable++;
                }
            }
        }
        if (whole)
        {
            fprintf(stderr, "[render3d] solid cells with no geometry at all: %d, of which %d have a lid the map paints\n",
                    holes, paintable);
        }
        // Turn 871: the occluder cells of the screen-space occlusion grid (world3d.cpp BuildOccluders meshes them
        // into boxes). The grid stores, per screen tile, the depth of an occluder box whose projected silhouette
        // covers the whole tile, so a cell may only be an occluder when its cube is the geometry the map draws
        // there. The map's block data does not give that per cell (a building's lower storeys are wall blocks with
        // no lid; a bridge deck is a lidded block over open air), so it is built as a closure over the block grid:
        //   flat:   a flat block (a ramp, a diagonal or a partial block leaves part of its cell empty), with the
        //           capture's geometry in the cell, at a level from 2 (the first storey over the street) up — the
        //           street plane at level 1 is the floor the eye is always above and never occludes anything, and its
        //           cells are one huge open sheet the side rule would strip anyway;
        //   up:     the cell's top face is a lid the renderer paints, or the cell above is up — a wall-only storey
        //           of a building stands under the storey that carries the roof;
        //   down:   up, and (above level 2) the cell below is down — so a roof on pillars or a block over a map
        //           hole is not mass. Level 2 is the ground storey: the map leaves the street block under a building
        //           empty, the building's block sits at z=2 on the ground plane and the eye is never below it;
        //   closed: no air reaches the cell. A side is open when the cell beyond it is not mass and the block carries no
        //           opaque wall face there (the renderer draws a block's own faces; a `flat` face is a cut-out one can
        //           see through). An open cell is air, so it opens the cells beside it the same way, through every
        //           side without a wall between, until nothing changes. A single pass (turn 871 to 999) cleared only
        //           the mouth of an underpass: the cells deeper under the bridge deck stayed "mass", and from a car
        //           driving through they hid the street and the walls ahead.
        // The result is a set of cubes whose every outward face (all but the buried bottom) is drawn geometry, so
        // the hull of any of them lies on the picture.
        const auto bitGet = [](const unsigned char* bits, size_t cell) {
            return (bits[cell >> 3] & (1u << (cell & 7))) != 0;
        };
        const auto bitSet = [](unsigned char* bits, size_t cell) {
            bits[cell >> 3] |= static_cast<unsigned char>(1u << (cell & 7));
        };
        const auto bitClear = [](unsigned char* bits, size_t cell) {
            bits[cell >> 3] &= static_cast<unsigned char>(~(1u << (cell & 7)));
        };
        const auto cellOf = [](int x, int y, int level) {
            return (static_cast<size_t>(level) * 256u + static_cast<size_t>(y)) * 256u + static_cast<size_t>(x);
        };
        static unsigned char sUpBits[256 * 256 * 8 / 8];
        static unsigned char sMassBitsWork[256 * 256 * 8 / 8];
        memset(sUpBits, 0, sizeof(sUpBits));
        memset(sMassBitsWork, 0, sizeof(sMassBitsWork));
        // flat + up, from the top down
        for (int klevel = 7; klevel >= 2; klevel--)
        {
            for (int ky = 0; ky < 256; ky++)
            {
                for (int kx = 0; kx < 256; kx++)
                {
                    const size_t cell = cellOf(kx, ky, klevel);
                    if (!bitGet(sGeometryBits, cell))
                    {
                        continue;
                    }
                    const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(static_cast<u8>(kx), static_cast<u8>(ky),
                                                                              static_cast<u8>(klevel));
                    if (!pBlock)
                    {
                        continue;
                    }
                    const u8 shape = GET_SLOPE_BITS(pBlock->mSlopeType);
                    if (shape != 0 && shape != 0xFC)
                    {
                        continue;
                    }
                    // A cut-out lid (a grating, a glass roof) shows what is under it.
                    const bool lid = bitGet(sSolidBits, cell) && !bitGet(sHoleBits, cell) &&
                                     (pBlock->mLid & block_face::flat) == 0;
                    const bool above = klevel < 7 && bitGet(sUpBits, cellOf(kx, ky, klevel + 1));
                    if (lid || above)
                    {
                        bitSet(sUpBits, cell);
                    }
                }
            }
        }
        // down: the storeys under a roof become mass only when every storey from the ground storey up is there
        for (int klevel = 2; klevel <= 7; klevel++)
        {
            for (int ky = 0; ky < 256; ky++)
            {
                for (int kx = 0; kx < 256; kx++)
                {
                    const size_t cell = cellOf(kx, ky, klevel);
                    if (!bitGet(sUpBits, cell))
                    {
                        continue;
                    }
                    if (klevel == 2 || bitGet(sMassBitsWork, cellOf(kx, ky, klevel - 1)))
                    {
                        bitSet(sMassBitsWork, cell);
                    }
                }
            }
        }
        static const int kSideDx[4] = {-1, 1, 0, 0};
        static const int kSideDy[4] = {0, 0, 1, -1};
        if (getenv("REG2_3D_CULLDBG"))
        {
            int byNeighbours[5] = {0, 0, 0, 0, 0};
            int openSides = 0, openWithFace = 0, openNoFace = 0;
            for (int ky = 0; ky < 256; ky++)
            {
                for (int kx = 0; kx < 256; kx++)
                {
                    const size_t cell = cellOf(kx, ky, 2);
                    if (!bitGet(sMassBitsWork, cell))
                    {
                        continue;
                    }
                    int n = 0;
                    for (int side = 0; side < 4; side++)
                    {
                        const int nx = kx + kSideDx[side], ny = ky + kSideDy[side];
                        const bool nb = nx >= 0 && ny >= 0 && nx < 256 && ny < 256 &&
                                        bitGet(sMassBitsWork, cellOf(nx, ny, 2));
                        if (nb)
                        {
                            n++;
                            continue;
                        }
                        openSides++;
                        const gmp_block_info* pB = gMap_0x370->GetBlockOrNull(static_cast<u8>(kx), static_cast<u8>(ky), 2);
                        const u16 face = !pB ? 0
                                             : (side == 0 ? pB->mLeft
                                                          : (side == 1 ? pB->mRight
                                                                       : (side == 2 ? pB->mBottom : pB->mTop)));
                        if ((face & block_face::tile_idx_mask) != 0)
                        {
                            openWithFace++;
                        }
                        else
                        {
                            openNoFace++;
                        }
                    }
                    byNeighbours[n]++;
                }
            }
            fprintf(stderr, "[cull] lvl2 up cells by mass-neighbours: %d %d %d %d %d; open %d (face %d, none %d)\n",
                    byNeighbours[0], byNeighbours[1], byNeighbours[2], byNeighbours[3], byNeighbours[4], openSides,
                    openWithFace, openNoFace);
            if (getenv("REG2_3D_CULLDBG")[0] == '2')
            {
                for (int ky = 92; ky < 116; ky++)
                {
                    char row[64];
                    for (int kx = 34; kx < 58; kx++)
                    {
                        const size_t cell = cellOf(kx, ky, 2);
                        const gmp_block_info* pB = gMap_0x370->GetBlockOrNull(static_cast<u8>(kx), static_cast<u8>(ky), 2);
                        char c = '.';
                        if (bitGet(sMassBitsWork, cell))
                        {
                            c = '#';
                        }
                        else if (bitGet(sUpBits, cell))
                        {
                            c = '?';
                        }
                        else if (pB)
                        {
                            const u8 sh = GET_SLOPE_BITS(pB->mSlopeType);
                            c = (sh == 0 || sh == 0xFC) ? 'f' : 's';
                            if (!bitGet(sGeometryBits, cell))
                            {
                                c = (c == 'f') ? 'F' : 'S';
                            }
                        }
                        row[kx - 34] = c;
                    }
                    row[24] = 0;
                    fprintf(stderr, "[cullmap] y=%d %s\n", ky, row);
                }
            }
        }
        // closed: the fixed point described above, as a flood from the cells with an open side.
        {
            // The block's own face on a side: MapRenderer draws mLeft on the -x side, mRight on the +x side, mBottom on
            // the +y side and mTop on the -y side (kSideDx / kSideDy).
            const auto walled = [](const gmp_block_info* pBlock, int side) {
                const u16 face = side == 0 ? pBlock->mLeft
                                           : (side == 1 ? pBlock->mRight : (side == 2 ? pBlock->mBottom : pBlock->mTop));
                return (face & block_face::tile_idx_mask) != 0 && (face & block_face::flat) == 0;
            };
            const auto blockAt = [](int x, int y, int level) {
                return gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(level));
            };
            std::vector<int> open;
            const auto clear = [&](size_t cell) {
                bitClear(sMassBitsWork, cell);
                open.push_back(static_cast<int>(cell));
            };
            int leaked = 0;
            for (int klevel = 2; klevel <= 7; klevel++)
            {
                for (int ky = 0; ky < 256; ky++)
                {
                    for (int kx = 0; kx < 256; kx++)
                    {
                        const size_t cell = cellOf(kx, ky, klevel);
                        // `open` holds the cells cleared by this very scan too: the flood below visits their sides.
                        if (!bitGet(sMassBitsWork, cell))
                        {
                            continue;
                        }
                        const gmp_block_info* pBlock = blockAt(kx, ky, klevel);
                        bool closed = pBlock != nullptr;
                        for (int side = 0; side < 4 && closed; side++)
                        {
                            const int nx = kx + kSideDx[side], ny = ky + kSideDy[side];
                            const bool beside = nx >= 0 && ny >= 0 && nx < 256 && ny < 256 &&
                                                bitGet(sMassBitsWork, cellOf(nx, ny, klevel));
                            closed = beside || walled(pBlock, side);
                        }
                        if (!closed)
                        {
                            clear(cell);
                        }
                    }
                }
            }
            const size_t mouths = open.size();
            while (!open.empty())
            {
                const int cell = open.back();
                open.pop_back();
                const int kx = cell % 256, ky = (cell / 256) % 256, klevel = cell / (256 * 256);
                for (int side = 0; side < 4; side++)
                {
                    const int nx = kx + kSideDx[side], ny = ky + kSideDy[side];
                    if (nx < 0 || ny < 0 || nx > 255 || ny > 255 || !bitGet(sMassBitsWork, cellOf(nx, ny, klevel)))
                    {
                        continue;
                    }
                    const gmp_block_info* pBeside = blockAt(nx, ny, klevel);
                    // The neighbour's side towards this cell (the sides pair up as 0-1 and 2-3).
                    if (!pBeside || !walled(pBeside, side ^ 1))
                    {
                        clear(cellOf(nx, ny, klevel));
                        leaked++;
                    }
                }
                // Air under a storey: that storey no longer stands on mass, its underside is open.
                if (klevel < 7 && bitGet(sMassBitsWork, cellOf(kx, ky, klevel + 1)))
                {
                    clear(cellOf(kx, ky, klevel + 1));
                    leaked++;
                }
            }
            if (whole)
            {
                fprintf(stderr, "[render3d] occlusion mass: %d open cells, %d more behind them\n",
                        static_cast<int>(mouths), leaked);
            }
        }
        int mass = 0;
        for (size_t cell = 0; cell < 8u * 256u * 256u; cell++)
        {
            if (bitGet(sMassBitsWork, cell))
            {
                bitSet(sMassBits, cell);
                mass++;
            }
        }
        if (whole)
        {
            fprintf(stderr, "[render3d] occlusion mass cells: %d of %d solid cells\n", mass, lidded);
        }
        if (getenv("REG2_3D_CULLDBG"))
        {
            int solidPerLevel[8] = {0};
            int flatPerLevel[8] = {0};
            int massPerLevel[8] = {0};
            for (int klevel = 0; klevel < 8; klevel++)
            {
                for (int ky = 0; ky < 256; ky++)
                {
                    for (int kx = 0; kx < 256; kx++)
                    {
                        const size_t cell =
                            (static_cast<size_t>(klevel) * 256u + static_cast<size_t>(ky)) * 256u + static_cast<size_t>(kx);
                        if ((sSolidBits[cell >> 3] & (1u << (cell & 7))) == 0)
                        {
                            continue;
                        }
                        solidPerLevel[klevel]++;
                        const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(static_cast<u8>(kx), static_cast<u8>(ky),
                                                                                  static_cast<u8>(klevel));
                        const u8 shape = pBlock ? GET_SLOPE_BITS(pBlock->mSlopeType) : 0;
                        if (shape == 0 || shape == 0xFC)
                        {
                            flatPerLevel[klevel]++;
                        }
                        if ((sMassBits[cell >> 3] & (1u << (cell & 7))) != 0)
                        {
                            massPerLevel[klevel]++;
                        }
                    }
                }
            }
            for (int klevel = 0; klevel < 8; klevel++)
            {
                fprintf(stderr, "[cull] level %d: %d solid, %d flat, %d mass\n", klevel, solidPerLevel[klevel],
                        flatPerLevel[klevel], massPerLevel[klevel]);
            }
        }
    }
    // Turn 1138: the faces the map leaves out are found here, from the level's own blocks (face_fill.hpp), so every map
    // has them. Up to then they were read from one CSV per map, made beforehand by the same rule.
    // Corrections by hand lie over them: data/facefills_<map>.csv (written by tools/editor3d), a plain English CSV read
    // at runtime, one row per face to paint, columns by name, any order:
    //   x,y,level,face,tile,rotation,flip,slope,kind,source,shade
    // `face` is left|right|top|bottom|lid|underside|diagonal (0..6 also read); `tile` the 1..1023 tile of the
    // map's style, 0 takes the rule's face away; `rotation` 0..3 quarter turns and `flip` 0/1 mirror the tile (the face
    // word's mode bits); `slope` is flat (the cell's storey) or ramp (the face follows the block's gradient slope — only
    // on a ramp block). `kind` is a note. A row whose `source` is `rule` is what the rule wrote into the older files and
    // is left out: the rule's own answer may be a newer one. Without that file the older positional
    // data/edits3d_<map>.csv (x,y,level,side,tile,word) is read. REG2_3D_EDITS=<path> paints that file alone, every
    // row of it and without the rule, REG2_3D_EDITS=0 turns the pass off. REG2_3D_FILLDUMP=<path> writes what is
    // painted as such a CSV.
    // The face is marked as the bake's own, so the top-down view (the game's own picture) never shows it.
    const char* pEditsEnv = getenv("REG2_3D_EDITS");
    int skipped = 0;
    if (whole)
    {
        sFillRows.clear();
        sFillRecords.clear();
        const bool only = pEditsEnv != NULL && pEditsEnv[0] != '\0'; // the file named there, or nothing
        int byRule = 0, byHand = 0;
        std::map<unsigned int, std::pair<FillRow, std::string>> rows; // by FillKey: level, y, x, side
        const Uint64 started = SDL_GetTicksNS();
        if (!only)
        {
            std::vector<PortFaceFill::Block> blocks(PortFaceFill::Index(0, 0, PortFaceFill::kLevels));
            for (int level = 0; level < PortFaceFill::kLevels; level++)
            {
                for (int y = 0; y < PortFaceFill::kSize; y++)
                {
                    for (int x = 0; x < PortFaceFill::kSize; x++)
                    {
                        if (const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y),
                                                                                      static_cast<u8>(level)))
                        {
                            blocks[PortFaceFill::Index(x, y, level)] = {
                                {pBlock->mLeft, pBlock->mRight, pBlock->mTop, pBlock->mBottom, pBlock->mLid},
                                pBlock->mArrows, pBlock->mSlopeType, true};
                        }
                    }
                }
            }
            const auto cutOut = [&](int tile) {
                const STexture* pTile = resolveTile(static_cast<u16>(tile));
                return !pTile || tileCutOut(pTile);
            };
            for (const PortFaceFill::Fill& fill : PortFaceFill::ComputeFaceFills(blocks, cutOut))
            {
                rows[FillKey(fill.mX, fill.mY, fill.mLevel, fill.mSide)] = {
                    {fill.mX, fill.mY, fill.mLevel, fill.mSide, fill.mWord, fill.mRamp,
                     fill.mShade < 0 ? PortWorld3D::kBakeShadeFromNormal : -static_cast<float>(fill.mShade + 1)},
                    PortFaceFill::KindName(fill.mKind)};
            }
            byRule = static_cast<int>(rows.size());
        }
        const float ruleMs = static_cast<float>(SDL_GetTicksNS() - started) / 1e6f;
        // The map being played; the registry's debug `mapname` is only set when a level is started without the menu.
        std::string base(gGameSession.GetMapName());
        base = base.substr(base.find_last_of("\\/") + 1); // npos + 1 is 0
        base = base.substr(0, base.rfind('.'));
        std::string editPath;
        FILE* pEdits = NULL;
        if (only)
        {
            editPath = pEditsEnv;
            pEdits = editPath != "0" ? fopen(editPath.c_str(), "rb") : NULL;
            if (!pEdits && editPath != "0")
            {
                fprintf(stderr, "[render3d] map fills: cannot read %s\n", pEditsEnv);
            }
        }
        else if (!base.empty())
        {
            for (const char* pStart : {"data/facefills_", "data/edits3d_"})
            {
                if (!pEdits)
                {
                    editPath = pStart + base + ".csv";
                    pEdits = fopen(editPath.c_str(), "rb");
                }
            }
        }
        if (pEdits)
        {
            // Rows are read by column name off the header; a file whose first line is not a header is the older
            // positional form x,y,level,side,tile,word.
            int colX = 0, colY = 1, colLevel = 2, colFace = 3, colTile = 4, colWord = 5;
            int colRotation = -1, colFlip = -1, colSlope = -1, colKind = -1, colSource = -1, colShade = -1;
            bool newFormat = false;
            char line[512];
            if (fgets(line, sizeof(line), pEdits))
            {
                char headerBuf[512];
                snprintf(headerBuf, sizeof(headerBuf), "%s", line);
                char* cols[16];
                const int n = SplitCsvFields(headerBuf, cols, 16);
                if (n >= 5 && strcmp(cols[0], "x") == 0)
                {
                    colX = colY = colLevel = colFace = colTile = colWord = -1;
                    for (int c = 0; c < n; c++)
                    {
                        if (strcmp(cols[c], "x") == 0) colX = c;
                        else if (strcmp(cols[c], "y") == 0) colY = c;
                        else if (strcmp(cols[c], "level") == 0) colLevel = c;
                        else if (strcmp(cols[c], "face") == 0) colFace = c;
                        else if (strcmp(cols[c], "tile") == 0) colTile = c;
                        else if (strcmp(cols[c], "rotation") == 0) colRotation = c;
                        else if (strcmp(cols[c], "flip") == 0) colFlip = c;
                        else if (strcmp(cols[c], "slope") == 0) colSlope = c;
                        else if (strcmp(cols[c], "word") == 0) colWord = c;
                        else if (strcmp(cols[c], "kind") == 0) colKind = c;
                        else if (strcmp(cols[c], "source") == 0) colSource = c;
                        else if (strcmp(cols[c], "shade") == 0) colShade = c;
                    }
                    newFormat = colX >= 0 && colY >= 0 && colLevel >= 0 && colFace >= 0 && colTile >= 0;
                }
                if (!newFormat)
                {
                    fseek(pEdits, 0, SEEK_SET);
                }
            }
            while (fgets(line, sizeof(line), pEdits))
            {
                char rowBuf[512];
                snprintf(rowBuf, sizeof(rowBuf), "%s", line);
                char* fields[16];
                const int n = SplitCsvFields(rowBuf, fields, 16);
                const char* xText = CsvField(fields, n, colX);
                if (xText[0] == '\0' || xText[0] == '#')
                {
                    continue;  // a blank line or a comment
                }
                if (!only && strcmp(CsvField(fields, n, colSource), "rule") == 0)
                {
                    continue;
                }
                const int x = atoi(xText);
                const int y = atoi(CsvField(fields, n, colY));
                const int lvl = atoi(CsvField(fields, n, colLevel));
                const int side = FaceIndex(CsvField(fields, n, colFace));
                const int tile = atoi(CsvField(fields, n, colTile));
                bool rampFaceFlag = false;
                float shade = PortWorld3D::kBakeShadeFromNormal;
                u16 word = 0;
                if (newFormat)
                {
                    const int rotation = atoi(CsvField(fields, n, colRotation)) & 3;
                    const int flip = atoi(CsvField(fields, n, colFlip)) != 0 ? 1 : 0;
                    rampFaceFlag = strcmp(CsvField(fields, n, colSlope), "ramp") == 0;
                    word = static_cast<u16>((tile & 0x3FF) | (flip << 13) | (rotation << 14));
                    // The face-shade group of the map face the tile came from (0..7, blank when unknown): the top-down
                    // view paints that tile in this colour, so a ceiling of brick hangs as dark as the brick walls.
                    const char* pShade = CsvField(fields, n, colShade);
                    if (pShade[0] >= '0' && pShade[0] <= '7' && pShade[1] == '\0')
                    {
                        shade = -static_cast<float>(pShade[0] - '0' + 1);
                    }
                }
                else
                {
                    word = static_cast<u16>(strtoul(CsvField(fields, n, colWord), NULL, 16) & 0xFFFF);
                }
                if (x < 0 || x > 255 || y < 0 || y > 255 || lvl < 0 || lvl > 7 || side < 0 || side > 6 ||
                    tile < 0 || tile > static_cast<int>(block_face::tile_idx_mask))
                {
                    skipped++;
                    continue;
                }
                byHand++;
                if (tile == 0)
                {
                    rows.erase(FillKey(x, y, lvl, side));
                    continue;
                }
                rows[FillKey(x, y, lvl, side)] = {{static_cast<unsigned char>(x), static_cast<unsigned char>(y),
                                                  static_cast<unsigned char>(lvl), static_cast<unsigned char>(side), word,
                                                  rampFaceFlag, shade},
                                                 CsvField(fields, n, colKind)};
            }
            fclose(pEdits);
        }
        const char* pDump = getenv("REG2_3D_FILLDUMP");
        FILE* pOut = pDump && pDump[0] != '\0' ? fopen(pDump, "w") : NULL;
        if (pOut)
        {
            fprintf(pOut, "x,y,level,face,tile,rotation,flip,slope,kind,source,shade\n");
        }
        for (const auto& [key, row] : rows)
        {
            const FillRow& face = row.first;
            FillRecord& rec = sFillRecords[key];
            rec.mTile = static_cast<unsigned short>(face.mWord & block_face::tile_idx_mask);
            rec.mRotation = static_cast<unsigned char>((face.mWord >> 14) & 3);
            rec.mFlip = static_cast<unsigned char>((face.mWord >> 13) & 1);
            snprintf(rec.mKind, sizeof(rec.mKind), "%s", row.second.c_str());
            sFillRows.push_back(face);
            if (pOut)
            {
                static const char* const kFaces[7] = {"left", "right", "top", "bottom", "lid", "underside", "diagonal"};
                const std::string shade = face.mShade >= -8.0f ? std::to_string(static_cast<int>(-face.mShade) - 1) : "";
                fprintf(pOut, "%d,%d,%d,%s,%d,%d,%d,%s,%s,,%s\n", face.mX, face.mY, face.mLevel, kFaces[face.mSide],
                        rec.mTile, rec.mRotation, rec.mFlip, face.mRamp ? "ramp" : "flat", rec.mKind, shade.c_str());
            }
        }
        if (pOut)
        {
            fclose(pOut);
        }
        fprintf(stderr, "[render3d] map fills of %s: %d faces by the rule in %.1f ms, %d rows of %s\n", base.c_str(), byRule,
                ruleMs, byHand, pEdits ? editPath.c_str() : "no file");
    }
    if (!sFillRows.empty())
    {
        PortWorld3D::ContinueCapture();
        int painted = 0;
        for (size_t row = 0; row < sFillRows.size(); row++)
        {
            const int x = sFillRows[row].mX, y = sFillRows[row].mY, lvl = sFillRows[row].mLevel, side = sFillRows[row].mSide;
            const u16 word = sFillRows[row].mWord;
            const bool rampFaceFlag = sFillRows[row].mRamp;
            const float shade = sFillRows[row].mShade;
            if (!sWanted[y * 256 + x])
            {
                continue;
            }
            PortWorld3D::SetCaptureCell(8 * 65536 + static_cast<int>(row), x, y);
            const gmp_block_info* pEditBlock = gMap_0x370->GetBlockOrNull(
                static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(lvl));
            // Turn 730: a row may name a storey the map leaves empty — the underside of the lid above it (the
            // road deck over a street, seen from the street), which sits at the lid's own level with no block
            // there. An empty storey is the flat shape, nothing else changes: the row is drawn as it says.
            // The sides the edits name: 0..3 a flat wall, 4 the flat lid, 5 the lid's underside (a bridge deck
            // seen from below, at the block's own bottom), 6 the slanted face of a diagonal wall block.
            const u8 editShape = pEditBlock ? GET_SLOPE_BITS(pEditBlock->mSlopeType) : 0;
            const bool editFlat = editShape == 0 || editShape == 0xFC;
            const bool editRamp = !editFlat && editShape < 0xB4;  // a gradient slope block
            const bool rampFace = editRamp && side <= 4 && rampFaceFlag;
            // Turn 696: the row is the truth — every row is drawn as it says. The block's shape only picks the
            // corners (the ramp's slope for slope = ramp, the diagonal's for face 6, the footprint for the
            // underside), never whether the face exists: a face the file names is drawn even where the old
            // shape guard would have skipped it, so a fix is a line in the file, not a rebuild.
            const STexture* pEditTex = resolveTile(word);
            if (!pEditTex)
            {
                skipped++;
                continue;
            }
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            const float z0 = static_cast<float>(lvl);
            const float z1 = z0 + 1.0f;
            float corners[4][3];
            float uv[4][2];
            int triOrder[2][3] = {{0, 1, 2}, {0, 2, 3}};
            if (rampFace)
            {
                // A ramp block's face (slope = ramp): the wall trapezoid from the storey bottom up to the slope
                // surface, or the slope surface itself for the lid — as MapRenderer::DrawGradientSlope* draws it.
                float hs[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                if (!RampCornerHeights(editShape, hs))
                {
                    skipped++;
                    continue;
                }
                const float h0 = z0 + hs[0], h1 = z0 + hs[1], h2 = z0 + hs[2], h3 = z0 + hs[3];
                if (side == 0)  // left
                {
                    corners[0][0] = fx; corners[0][1] = fy;        corners[0][2] = z0;
                    corners[1][0] = fx; corners[1][1] = fy;        corners[1][2] = h0;
                    corners[2][0] = fx; corners[2][1] = fy + 1.0f; corners[2][2] = h3;
                    corners[3][0] = fx; corners[3][1] = fy + 1.0f; corners[3][2] = z0;
                }
                else if (side == 1)  // right
                {
                    corners[0][0] = fx + 1.0f; corners[0][1] = fy;        corners[0][2] = h1;
                    corners[1][0] = fx + 1.0f; corners[1][1] = fy;        corners[1][2] = z0;
                    corners[2][0] = fx + 1.0f; corners[2][1] = fy + 1.0f; corners[2][2] = z0;
                    corners[3][0] = fx + 1.0f; corners[3][1] = fy + 1.0f; corners[3][2] = h2;
                }
                else if (side == 2)  // top
                {
                    corners[0][0] = fx;        corners[0][1] = fy; corners[0][2] = z0;
                    corners[1][0] = fx + 1.0f; corners[1][1] = fy; corners[1][2] = z0;
                    corners[2][0] = fx + 1.0f; corners[2][1] = fy; corners[2][2] = h1;
                    corners[3][0] = fx;        corners[3][1] = fy; corners[3][2] = h0;
                }
                else if (side == 3)  // bottom
                {
                    corners[0][0] = fx;        corners[0][1] = fy + 1.0f; corners[0][2] = h3;
                    corners[1][0] = fx + 1.0f; corners[1][1] = fy + 1.0f; corners[1][2] = h2;
                    corners[2][0] = fx + 1.0f; corners[2][1] = fy + 1.0f; corners[2][2] = z0;
                    corners[3][0] = fx;        corners[3][1] = fy + 1.0f; corners[3][2] = z0;
                }
                else  // the lid: the slope surface itself
                {
                    corners[0][0] = fx;        corners[0][1] = fy;        corners[0][2] = h0;
                    corners[1][0] = fx + 1.0f; corners[1][1] = fy;        corners[1][2] = h1;
                    corners[2][0] = fx + 1.0f; corners[2][1] = fy + 1.0f; corners[2][2] = h2;
                    corners[3][0] = fx;        corners[3][1] = fy + 1.0f; corners[3][2] = h3;
                }
                TileFaceUv(static_cast<int>(side), word, uv);
            }
            else if (side <= 4)
            {
                // The corner order is the game's own for each side — the order TileFaceUv's tables are defined on.
                const float sideCorners[5][4][3] = {
                    {{fx, fy, z0}, {fx, fy, z1}, {fx, fy + 1.0f, z1}, {fx, fy + 1.0f, z0}},
                    {{fx + 1.0f, fy, z1},
                     {fx + 1.0f, fy, z0},
                     {fx + 1.0f, fy + 1.0f, z0},
                     {fx + 1.0f, fy + 1.0f, z1}},
                    {{fx, fy, z0}, {fx + 1.0f, fy, z0}, {fx + 1.0f, fy, z1}, {fx, fy, z1}},
                    {{fx, fy + 1.0f, z1},
                     {fx + 1.0f, fy + 1.0f, z1},
                     {fx + 1.0f, fy + 1.0f, z0},
                     {fx, fy + 1.0f, z0}},
                    {{fx, fy, z1}, {fx + 1.0f, fy, z1}, {fx + 1.0f, fy + 1.0f, z1}, {fx, fy + 1.0f, z1}},
                };
                memcpy(corners, sideCorners[side], sizeof(corners));
                TileFaceUv(static_cast<int>(side), word, uv);
            }
            else if (side == 5)
            {
                // The block's underside: its footprint at the block's own bottom, facing down — the lid's
                // square for a flat block (a bridge deck), a ramp or a slope corner, the partial block's
                // rectangle, the half-cell triangle of a diagonal wall block (MapRenderer::draw_lid's
                // sDiagonalLidType corners).
                static const unsigned char kDiagLidIdx[8][3] = {{1, 2, 3}, {0, 2, 3}, {0, 1, 2}, {3, 0, 1},
                                                               {1, 2, 3}, {0, 2, 3}, {0, 1, 2}, {3, 0, 1}};
                static const float kPartRect[9][4] = {
                    {0.0f, 0.375f, 0.0f, 1.0f},   {0.625f, 1.0f, 0.0f, 1.0f},   {0.0f, 1.0f, 0.0f, 0.375f},
                    {0.0f, 1.0f, 0.625f, 1.0f},   {0.0f, 0.375f, 0.0f, 0.375f}, {0.625f, 1.0f, 0.0f, 0.375f},
                    {0.625f, 1.0f, 0.625f, 1.0f}, {0.0f, 0.375f, 0.625f, 1.0f}, {0.375f, 0.625f, 0.375f, 0.625f}};
                const float sq[4][2] = {{fx, fy}, {fx + 1.0f, fy}, {fx + 1.0f, fy + 1.0f}, {fx, fy + 1.0f}};
                int idx[4] = {0, 1, 2, 3};
                int nCorners = 4;
                if (editShape >= 0xB4 && editShape <= 0xD0)
                {
                    const unsigned char* pIdx = kDiagLidIdx[(editShape - 0xB4) >> 2];
                    idx[0] = pIdx[0]; idx[1] = pIdx[1]; idx[2] = pIdx[2];
                    nCorners = 3;
                    for (int k = 0; k < 3; k++)
                    {
                        corners[k][0] = sq[idx[k]][0];
                        corners[k][1] = sq[idx[k]][1];
                        corners[k][2] = z0;
                    }
                }
                else if (editShape >= 0xD4 && editShape <= 0xF4)
                {
                    const float* r = kPartRect[(editShape - 0xD4) >> 2];
                    corners[0][0] = fx + r[0]; corners[0][1] = fy + r[2]; corners[0][2] = z0;
                    corners[1][0] = fx + r[1]; corners[1][1] = fy + r[2]; corners[1][2] = z0;
                    corners[2][0] = fx + r[1]; corners[2][1] = fy + r[3]; corners[2][2] = z0;
                    corners[3][0] = fx + r[0]; corners[3][1] = fy + r[3]; corners[3][2] = z0;
                }
                else
                {
                    for (int k = 0; k < 4; k++)
                    {
                        corners[k][0] = sq[k][0];
                        corners[k][1] = sq[k][1];
                        corners[k][2] = z0;
                    }
                }
                float sqUv[4][2];
                TileFaceUv(4, word, sqUv);
                for (int k = 0; k < 4; k++)
                {
                    const int si = k < nCorners ? idx[k] : 0;
                    uv[k][0] = sqUv[si][0];
                    uv[k][1] = sqUv[si][1];
                }
                triOrder[0][0] = 0; triOrder[0][1] = 2; triOrder[0][2] = 1;
                if (nCorners == 3)
                {
                    triOrder[1][0] = 0; triOrder[1][1] = 0; triOrder[1][2] = 0;  // a triangle: no second pass
                }
                else
                {
                    triOrder[1][0] = 0; triOrder[1][1] = 3; triOrder[1][2] = 2;
                }
            }
            else
            {
                // The slanted face of a diagonal wall block (MapRenderer::DrawDiagonal*Face): one vertical quad
                // along the cell's diagonal, its corners in the game's own order for that shape.
                if (editShape == 0xB4)  // DIAGONAL_WALL_UP_LEFT
                {
                    corners[0][0] = fx + 1.0f; corners[0][1] = fy;        corners[0][2] = z0;
                    corners[1][0] = fx + 1.0f; corners[1][1] = fy;        corners[1][2] = z1;
                    corners[2][0] = fx;        corners[2][1] = fy + 1.0f; corners[2][2] = z1;
                    corners[3][0] = fx;        corners[3][1] = fy + 1.0f; corners[3][2] = z0;
                }
                else if (editShape == 0xB8)  // DIAGONAL_WALL_UP_RIGHT
                {
                    corners[0][0] = fx;        corners[0][1] = fy;        corners[0][2] = z1;
                    corners[1][0] = fx;        corners[1][1] = fy;        corners[1][2] = z0;
                    corners[2][0] = fx + 1.0f; corners[2][1] = fy + 1.0f; corners[2][2] = z0;
                    corners[3][0] = fx + 1.0f; corners[3][1] = fy + 1.0f; corners[3][2] = z1;
                }
                else if (editShape == 0xBC)  // DIAGONAL_WALL_DOWN_LEFT
                {
                    corners[0][0] = fx;        corners[0][1] = fy;        corners[0][2] = z0;
                    corners[1][0] = fx;        corners[1][1] = fy;        corners[1][2] = z1;
                    corners[2][0] = fx + 1.0f; corners[2][1] = fy + 1.0f; corners[2][2] = z1;
                    corners[3][0] = fx + 1.0f; corners[3][1] = fy + 1.0f; corners[3][2] = z0;
                }
                else  // DIAGONAL_WALL_DOWN_RIGHT
                {
                    corners[0][0] = fx + 1.0f; corners[0][1] = fy;        corners[0][2] = z1;
                    corners[1][0] = fx + 1.0f; corners[1][1] = fy;        corners[1][2] = z0;
                    corners[2][0] = fx;        corners[2][1] = fy + 1.0f; corners[2][2] = z0;
                    corners[3][0] = fx;        corners[3][1] = fy + 1.0f; corners[3][2] = z1;
                }
                const bool leftDiag = editShape == 0xB4 || editShape == 0xBC;
                static const float kBase[4][2] = {{0.5f, 0.5f}, {63.5f, 0.5f}, {63.5f, 63.5f}, {0.5f, 63.5f}};
                memcpy(uv, kBase, sizeof(uv));
                const u8 diagFlags =
                    (leftDiag ? kTileFlagsDiagLeft : kTileFlagsDiagRight)[(word >> 13) & 7];
                ApplyTileFlags(diagFlags, uv);
            }
            // A hair off the face toward where the camera sees it from, so the edit covers the map's own face
            // without z-fighting. A face the map leaves out has nothing to cover: its fill stays on the plane.
            float lift[3] = {0.0f, 0.0f, 0.0f};
            if (side == 6)
            {
                // Away from the cell's centre, horizontally.
                const float cx = 0.5f * (corners[0][0] + corners[2][0]);
                const float cy = 0.5f * (corners[0][1] + corners[2][1]);
                float nx = fy + 0.5f - cy, ny = -(fx + 0.5f - cx);  // perpendicular to the diagonal
                const float nl = sqrtf(nx * nx + ny * ny);
                if (nl > 1e-4f)
                {
                    nx /= nl;
                    ny /= nl;
                    lift[0] = nx * 0.02f;
                    lift[1] = ny * 0.02f;
                }
            }
            // A fill over a face the map leaves out covers nothing: it stays level with the map's own surfaces —
            // no gap shows at its edge (a lid the map leaves empty is the ground beside it, and skid marks, blood
            // and shadows lie on it). Only a fill laid over a face the map already draws is pushed off it.
            else if (side <= 4 && pEditBlock &&
                     ((side == 4 ? pEditBlock->mLid
                                 : (side == 0 ? pEditBlock->mLeft
                                              : (side == 1 ? pEditBlock->mRight
                                                           : (side == 2 ? pEditBlock->mTop : pEditBlock->mBottom)))) &
                      block_face::tile_idx_mask) != 0)
            {
                const float normals[5][3] = {{-1.0f, 0.0f, 0.0f},
                                             {1.0f, 0.0f, 0.0f},
                                             {0.0f, -1.0f, 0.0f},
                                             {0.0f, 1.0f, 0.0f},
                                             {0.0f, 0.0f, 1.0f}};
                lift[0] = normals[side][0] * 0.02f;
                lift[1] = normals[side][1] * 0.02f;
                lift[2] = normals[side][2] * 0.02f;
            }
            float world[4][3];
            for (int k = 0; k < 4; k++)
            {
                for (int a = 0; a < 3; a++)
                {
                    world[k][a] = corners[k][a] + lift[a];
                }
            }
            const bool cutOut = tileCutOut(reinterpret_cast<const void*>(pEditTex));
            PortWorld3D::SetCaptureFromBake(true);
            for (int t = 0; t < 2; t++)
            {
                float triWorld[3][3];
                float triUv[3][2];
                for (int c = 0; c < 3; c++)
                {
                    const int k = triOrder[t][c];
                    for (int a = 0; a < 3; a++)
                    {
                        triWorld[c][a] = world[k][a];
                    }
                    triUv[c][0] = uv[k][0];
                    triUv[c][1] = uv[k][1];
                }
                PortWorld3D::CaptureTriangle(pEditTex, triWorld, triUv, cutOut, shade);
            }
            PortWorld3D::SetCaptureFromBake(false);
            painted++;
        }
        PortWorld3D::EndCapture();
        if (whole)
        {
            fprintf(stderr, "[render3d] map fills: %d faces painted (%d skipped)\n", painted, skipped);
        }
    }
    PortWorld3D::MergeNeonTiles();
    static const unsigned char sNoFloorBits[256 * 256 * 8 / 8] = {0};
    PortWorld3D::SetFloorBits(sNoFloorBits, sizeof(sNoFloorBits));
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
        for (size_t i = 0; i < sTreeCells.size(); i++)
        {
            const std::pair<int, int> key(sTreeCells[i].mX, sTreeCells[i].mY);
            std::map<std::pair<int, int>, Footprint>::iterator it = footprint.find(key);
            if (it == footprint.end())
            {
                Footprint f;
                f.mMinLevel = sTreeCells[i].mLevel;
                f.mMaxLevel = sTreeCells[i].mLevel;
                footprint[key] = f;
            }
            else
            {
                if (sTreeCells[i].mLevel < it->second.mMinLevel) it->second.mMinLevel = sTreeCells[i].mLevel;
                if (sTreeCells[i].mLevel > it->second.mMaxLevel) it->second.mMaxLevel = sTreeCells[i].mLevel;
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
        if (whole)
        {
            fprintf(stderr, "[render3d] tree models: %d foliage blocks -> %d trees\n",
                    static_cast<int>(sTreeCells.size()), static_cast<int>(trees.size()));
        }
    }
    PortWorld3D::SetSolidBits(sSolidBits, sizeof(sSolidBits));
    PortWorld3D::SetHoleBits(sHoleBits, sizeof(sHoleBits));
    PortWorld3D::SetMassBits(sMassBits, sizeof(sMassBits));
    gZCoord = savedZ;
    if (whole)
    {
        fprintf(stderr,
                "[render3d] geometry check: %d lidded blocks, %d without geometry; %d faces without geometry, %d empty "
                "cells, %d triangles captured\n",
                lidded, liddedWithoutGeometry, blanksWithoutGeometry, exempt, PortWorld3D::CapturedCount());
    }
    NoteBakedColumns();
    ForAnimatedTiles([](TileAnim& anim) { anim.ApplyCurrentFrame(); });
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

unsigned short LookupMapWord(int x, int y, int level, int side)
{
    const gmp_block_info* pBlock = gMap_0x370 ? gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y),
                                                                          static_cast<u8>(level))
                                              : NULL;
    if (!pBlock)
    {
        return 0;
    }
    switch (side)
    {
    case 0: return pBlock->mLeft;
    case 1: return pBlock->mRight;
    case 2: return pBlock->mTop;
    case 3: return pBlock->mBottom;
    case 4: return pBlock->mLid;
    default: return 0;  // the underside is the lid's other side, the map keeps no word for it
    }
}

// Turn 1033: how far one gets from a point along (dx, dy), level, before a wall: at most `reach`, measured along the unit
// of that direction's own length (the caller's slope counts as nothing). Walls are the faces between two cells.
float OpenAhead(float x, float y, float z, float dx, float dy, float reach)
{
    const auto solid = [](int cx, int cy, int cz, int side) {
        const unsigned short word = LookupMapWord(cx, cy, cz, side);
        return (word & 1023) != 0 && !((word >> 12) & 1);
    };
    int cx = static_cast<int>(floorf(x)), cy = static_cast<int>(floorf(y));
    const int cz = static_cast<int>(floorf(z));
    const float stepX = fabsf(dx) > 1e-5f ? 1.0f / fabsf(dx) : 1e9f, stepY = fabsf(dy) > 1e-5f ? 1.0f / fabsf(dy) : 1e9f;
    float nextX = (dx > 0.0f ? static_cast<float>(cx + 1) - x : x - static_cast<float>(cx)) * stepX;
    float nextY = (dy > 0.0f ? static_cast<float>(cy + 1) - y : y - static_cast<float>(cy)) * stepY;
    while (cz >= 0 && cz <= 7)
    {
        const bool acrossX = nextX < nextY;
        const float at = acrossX ? nextX : nextY;
        if (at >= reach)
        {
            return reach;
        }
        const int out = acrossX ? (dx > 0.0f ? 1 : 0) : (dy > 0.0f ? 3 : 2);
        const int nx = cx + (acrossX ? (dx > 0.0f ? 1 : -1) : 0), ny = cy + (acrossX ? 0 : (dy > 0.0f ? 1 : -1));
        if (nx < 0 || ny < 0 || nx > 255 || ny > 255 || solid(cx, cy, cz, out) || solid(nx, ny, cz, out ^ 1))
        {
            return at;
        }
        cx = nx, cy = ny;
        (acrossX ? nextX : nextY) += acrossX ? stepX : stepY;
    }
    return reach;
}

float RoofOver(float x, float y, float z)
{
    // The way to look, and the side of a cell passed on the way out of it and into the next.
    static const int kWays[5][5] = {{0, 0, 1, 4, -1}, {-1, 0, 0, 0, 1}, {1, 0, 0, 1, 0}, {0, -1, 0, 2, 3}, {0, 1, 0, 3, 2}};
    const auto solid = [](int cx, int cy, int cz, int side) {
        const unsigned short word = LookupMapWord(cx, cy, cz, side);
        return (word & 1023) != 0 && !((word >> 12) & 1);  // bit 12: a flat face, drawn on both sides
    };
    float roof = -1.0f;
    for (const int* pWay : kWays)
    {
        int cx = static_cast<int>(floorf(x)), cy = static_cast<int>(floorf(y)), cz = static_cast<int>(floorf(z));
        bool shut = false;
        for (int i = 0; i < 10 && !shut; i++)
        {
            if (cx < 0 || cy < 0 || cz < 0 || cx > 255 || cy > 255 || cz > 7)
            {
                break;
            }
            shut = solid(cx, cy, cz, pWay[3]);
            if (shut && pWay[2])
            {
                roof = static_cast<float>(cz + 1);
            }
            cx += pWay[0], cy += pWay[1], cz += pWay[2];
            if (!shut && pWay[4] >= 0 && cx >= 0 && cy >= 0 && cx <= 255 && cy <= 255 && solid(cx, cy, cz, pWay[4]))
            {
                break;  // the front of another house first
            }
        }
        if (!shut)
        {
            return -1.0f;
        }
    }
    return roof;
}

unsigned char LookupMapShape(int x, int y, int level)
{
    const gmp_block_info* pBlock = gMap_0x370 ? gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y),
                                                                          static_cast<u8>(level))
                                              : NULL;
    return pBlock ? static_cast<unsigned char>(GET_SLOPE_BITS(pBlock->mSlopeType)) : 0;
}

bool LookupFill(int x, int y, int level, int side, unsigned short* pTile, unsigned char* pRotation,
                unsigned char* pFlip, char* pKind, int kindSize)
{
    if (x < 0 || x > 255 || y < 0 || y > 255 || level < 0 || level > 7 || side < 0 || side > 6)
    {
        return false;
    }
    std::map<unsigned int, PortWorldBake::FillRecord>::const_iterator it =
        PortWorldBake::sFillRecords.find(PortWorldBake::FillKey(x, y, level, side));
    if (it == PortWorldBake::sFillRecords.end())
    {
        return false;
    }
    if (pTile) *pTile = it->second.mTile;
    if (pRotation) *pRotation = it->second.mRotation;
    if (pFlip) *pFlip = it->second.mFlip;
    if (pKind && kindSize > 0)
    {
        snprintf(pKind, static_cast<size_t>(kindSize), "%s", it->second.mKind);
    }
    return true;
}
} // namespace PortWorld3D
