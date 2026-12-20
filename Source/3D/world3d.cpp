#include "world3d.hpp"

#include <SDL3/SDL.h>

#include "world3d_capture.hpp"

#include "pass3d.hpp"

#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace PortWorld3D
{
namespace
{
// One vertex as the map shader takes it.
struct Vertex
{
    float mPos[3];
    float mNrm[3];
    float mUv[2];
    // Turn 299: the face's shade code: >= 0 a raw shade (1.0 = unshaded), < 0 -(index + 1) of the game's face-shade
    // group (PortPass3D::FaceShadeGroups). The top-down view multiplies a tile's art by this face colour.
    float mShade = 1.0f;
};

struct RawTriangle
{
    const void* mTexture;
    float mWorld[3][3];
    float mUv[3][2];
    float mShade; // the game's face shade for this draw (0..1), -1 when the bake rebuilt the face itself
    bool mAlpha;  // the game draws this tile with a cut-out (its transparent pixels are holes)
    bool mBake;   // the bake rebuilt this face itself; the game's renderer never drew it
};

struct Batch
{
    int mVertexCount;
    bool mAlpha;
    // The cell box the batch covers, for the frustum test, and its centre and radius for the sight test.
    float mMin[3];
    float mMax[3];
    float mCentre[3];
    float mRadius;
};

// Solid cells, one bit per cell per level, filled by the bake from the level's own blocks. The sight test walks a line
// from the camera to a batch: a batch whose line meets a solid cell first is behind a wall and is not drawn.
std::vector<unsigned char> sSolidBits;
// Solid cells the bake produced no geometry for: the debug view draws them, so a wall that blocks the player but is
// not drawn can be pointed at instead of guessed about.
std::vector<unsigned char> sHoleBits;
std::vector<unsigned char> sFloorBits;
int sHoleCount;

bool SolidCell(int x, int y, int z)
{
    if (sSolidBits.empty() || x < 0 || y < 0 || z < 0 || x > 255 || y > 255 || z > 7)
    {
        return false;
    }
    const size_t index = (static_cast<size_t>(z) * 256u + static_cast<size_t>(y)) * 256u + static_cast<size_t>(x);
    return (sSolidBits[index >> 3] & (1u << (index & 7))) != 0;
}

// Steps along the line from the eye to the target and reports whether something solid stands in the way before it.
bool Blocked(const float from[3], const float to[3])
{
    float dx = to[0] - from[0];
    float dy = to[1] - from[1];
    float dz = to[2] - from[2];
    const float length = sqrtf(dx * dx + dy * dy + dz * dz);
    if (length < 0.001f)
    {
        return false;
    }
    const int steps = static_cast<int>(length * 4.0f) + 1;
    if (steps > 96)
    {
        return false;  // far away: the frustum has already taken care of it
    }
    for (int i = 1; i < steps; i++)
    {
        const float t = static_cast<float>(i) / static_cast<float>(steps) * 0.94f;
        const int x = static_cast<int>(from[0] + dx * t);
        const int y = static_cast<int>(from[1] + dy * t);
        const int z = static_cast<int>(from[2] + dz * t);
        if (SolidCell(x, y, z))
        {
            return true;
        }
    }
    return false;
}

// The boundary faces the game's own renderer drew, a bit per cell side per level, filled while the bake captures:
// the neighbour across a boundary often draws the wall this block's own word leaves blank. `axis` 0 names the x
// planes (a block's left/right side), 1 the y planes (its top/bottom side); `plane` is the boundary coordinate
// 0..256, `along` the cell coordinate across the plane (0..255).
const int kBoundaryLevels = 8;
const int kBoundaryPlanes = 257;
const int kBoundaryStride = 32;  // 256 cells / 8 bits
const int kBoundaryBytes = kBoundaryLevels * kBoundaryPlanes * kBoundaryStride;
unsigned char sDrawnBoundary[2][kBoundaryBytes];

int BoundaryIndex(int plane, int along, int level)
{
    return (level * kBoundaryPlanes + plane) * kBoundaryStride + (along >> 3);
}

void MarkBoundary(int axis, int plane, int along, int level)
{
    if (axis < 0 || axis > 1 || level < 0 || level >= kBoundaryLevels || plane < 0 || plane >= kBoundaryPlanes ||
        along < 0 || along > 255)
    {
        return;
    }
    sDrawnBoundary[axis][BoundaryIndex(plane, along, level)] |= static_cast<unsigned char>(1u << (along & 7));
}

// A repair face the bake built for a boundary that may already have been drawn by the game (the neighbour's side of
// the same wall). Kept only if the boundary is not in the capture once the whole level has been captured.
struct GapRange
{
    int mFrom;
    int mTo;
    int mAxis;
    int mPlane;
    int mAlong;
    int mLevel;
};
std::vector<GapRange> sGapRanges;

std::vector<RawTriangle> sCaptured;
// The capture is freed once the batches own the geometry, but REG2_3D_PICK asks its question at draw time, when the
// camera is known. Keeping a CPU copy is 14 MB, so only a run that asks for a pick pays for it.
std::vector<RawTriangle> sPickTris;
// The triangle the last pick landed on, drawn as a marker: a pick that says "this triangle is on that pixel" is only
// worth anything if the triangle can be seen to be there.
bool sPickMarkerSet = false;
// A copy of every batch's vertices, so a pick can name the batch a triangle belongs to instead of guessing from its
// bounding box. 26 MB, and only a run that asks for a pick pays it.
std::vector<std::vector<Vertex> > sBatchVerts;
// Whether the CPU copies of the level's vertices and tile pixels are kept for the Vulkan world pass. Turn 341: kept
// by default on a desktop — the per-frame Vulkan path is the default and draws from them; REG2_3D_VULKAN=0 (or a
// phone, or a build without the Vulkan backend) keeps the GL path's behaviour and frees them once the VBOs hold the
// geometry.
// Turn 346: the 3D world has no GL path any more — the CPU copies (the Vulkan batches and tile pixels) are always
// retained; REG2_3D_VULKAN is dead and ignored.
bool VulkanRetainOn()
{
#if defined(REG2_VK3D)
    return true;
#else
    return false;
#endif
}
std::map<const void*, int> sVulkanTileIndex;
std::vector<std::vector<unsigned int> > sVulkanTilePixels;
std::vector<int> sVulkanTileWidth;
std::vector<int> sVulkanTileHeight;
std::vector<VulkanVertex> sVulkanGround;
std::vector<VulkanVertex> sVulkanOcean;
// Bumped at the end of every bake: the Vulkan world pass caches its GPU copy of the batches and tiles against it.
unsigned int sVulkanGeneration;
const void* sVulkanVoidKey;
int sVoidTileIndex = -1;
float sPickMarker[3][3];
std::map<std::tuple<const void*, bool>, std::vector<Vertex> > sByTexture;  // on the CPU, until Build
std::set<const void*> sTileKeys;                 // texture indices that produced a batch
std::map<const void*, TileSource> sTileSize;             // texture index -> its pixels' size
std::map<const void*, bool> sTileHasHoles;               // texture index -> some pixel is transparent
std::vector<Batch> sBatches;                     // VBO per texture, in map order
std::vector<const void*> sBatchTexture;
std::vector<bool> sBatchAlpha;
// Textures the bake flagged as water, and the per-batch answer to "is this one of them".
std::vector<const void*> sWaterTextures;
// Turn 299: the sampler the world pass draws its tiles with — the top-down view's own filter choice
// (PortPass3D::TileTextureFilter, gl_texture_filter: the ENHANCED preset is anisotropic): linear magnification and
// the option's own mips and anisotropy. The 3D used NEAREST magnification before, which kept the pixel art blocky
// where the 2D frame blurs it (measured on a grazing wall: the 3D 1.43x the 2D's brightness, 1.05 with the same
// filter the 2D uses). REPEAT wrapping because the sea ring's UVs run past one tile; a tile's own UVs stay inside it.
// The same for grass: the tile set's own `grass_dirt_floor` tiles, which get the grass shader.
std::vector<const void*> sGrassTextures;
// And the carriageway: the lids of the cells the map marks with traffic arrows, which get the damp sheen.
std::vector<const void*> sRoadTextures;
std::vector<bool> sBatchWater;
std::vector<bool> sBatchGrass;
std::vector<bool> sBatchRoad;
bool sCapturing;
bool sReady;
bool sFailed;
int sTileUploaded, sTileUnresolved, sTileFlat;
int sFrameDrawn, sFrameDropped, sShadowDrawn, sShadowDropped;
float sFrameMs, sShadowMs;
// Each batch's last frame: 0 unknown, 1 drawn, 2 dropped by the view, 3 no texture.
std::vector<unsigned char> sBatchState;

int sGroundCount;
// The sea beyond the level's edge: one flat water ring at the level's water height, so the void where the border
// wall used to stand reads as open water to the horizon.
int sOceanCount;
float sOceanBuiltZ = -2000.0f;
bool sOceanBuilt;
// The tile the empty cells are paved with: 1 when the bake found one, 0 for the flat shade fallback.
int sVoidTexture;
int sTriangleCount;
int TilesUploaded;

// What the build found while it was packing the triangles: the numbers that say whether the geometry can be lit at
// all. A normal that is not axis aligned, a triangle with no area, a UV outside its tile or a surface between the
// levels is a fault in the bake, not in the shader.
struct GeometryReport
{
    int mTriangles;
    int mDegenerate;
    int mNonFinite;
    int mOffSlope;
    int mUvOutside;
    int mOffLevel;
};
GeometryReport sReport;

// Builds the fallback floor once per bake: one quad per cell that is solid, produced no geometry at all, and whose
// lid the map paints (the bake's floor bits), at that level's own height. Its vertices go straight into the Vulkan
// world's ground batch (turn 342: the 3D world has no GL path).
bool EnsureGround()
{
    if (sReady)
    {
        return true;
    }
    if (sFailed)
    {
        return false;
    }
    sVulkanGround.clear();
    std::vector<Vertex> ground;
    for (int level = 0; level < 8; level++)
    {
        const float z = static_cast<float>(level) + 0.94f;
        for (int y = 0; y < 256; y++)
        {
            for (int x = 0; x < 256; x++)
            {
                const size_t index = (static_cast<size_t>(level) * 256u + static_cast<size_t>(y)) * 256u +
                                     static_cast<size_t>(x);
                if (!(sFloorBits[index >> 3] & (1u << (index & 7))))
                {
                    continue;
                }
                const float x0 = static_cast<float>(x), x1 = x0 + 1.0f;
                const float y0 = static_cast<float>(y), y1 = y0 + 1.0f;
                const Vertex quad[6] = {
                    {{x0, y0, z}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
                    {{x1, y0, z}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
                    {{x1, y1, z}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
                    {{x0, y0, z}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
                    {{x1, y1, z}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
                    {{x0, y1, z}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
                };
                ground.insert(ground.end(), quad, quad + 6);
            }
        }
    }
    sGroundCount = static_cast<int>(ground.size());
    sVulkanGround.resize(ground.size());
    for (size_t v = 0; v < ground.size(); v++)
    {
        memcpy(&sVulkanGround[v].mPos[0], ground[v].mPos, sizeof(float) * 9);
    }
    sReady = true;
    return true;
}

} // namespace

// Builds (or rebuilds, after a level change) the sea ring at height z: the four rectangles around the 256x256
// level, reaching 600 cells out so the fog takes the edge into the horizon. Tiles repeat every four cells.
static void EnsureOcean(float z)
{
    if (sOceanBuilt && sOceanBuiltZ == z)
    {
        return;
    }
    const float lo = -600.0f;
    const float hi = 856.0f;
    const float rects[4][4] = {
        {lo, lo, 0.0f, hi},     // west of the city
        {256.0f, lo, hi, hi},   // east
        {0.0f, lo, 256.0f, 0.0f}, // south
        {0.0f, 256.0f, 256.0f, hi}, // north
    };
    std::vector<Vertex> verts;
    for (int r = 0; r < 4; r++)
    {
        const float x0 = rects[r][0], y0 = rects[r][1], x1 = rects[r][2], y1 = rects[r][3];
        const auto v = [&](float x, float y) {
            Vertex out;
            out.mPos[0] = x;
            out.mPos[1] = y;
            out.mPos[2] = z;
            out.mNrm[0] = 0.0f;
            out.mNrm[1] = 0.0f;
            out.mNrm[2] = 1.0f;
            out.mUv[0] = x * 0.25f;
            out.mUv[1] = y * 0.25f;
            return out;
        };
        const Vertex quad[6] = {v(x0, y0), v(x1, y0), v(x1, y1), v(x0, y0), v(x1, y1), v(x0, y1)};
        verts.insert(verts.end(), quad, quad + 6);
    }
    sVulkanOcean.resize(verts.size());
    for (size_t v = 0; v < verts.size(); v++)
    {
        memcpy(&sVulkanOcean[v].mPos[0], verts[v].mPos, sizeof(float) * 9);
    }
    sOceanCount = static_cast<int>(verts.size());
    sOceanBuilt = true;
    sOceanBuiltZ = z;
}

void BeginCapture()
{
    sCaptured.clear();
    sGapRanges.clear();
    memset(sDrawnBoundary, 0, sizeof(sDrawnBoundary));
    sCapturing = true;
}

void ContinueCapture()
{
    sCapturing = true;
}

void EndCapture()
{
    sCapturing = false;
}

int LowerRoadSurfaces(float drop, bool (*isRoad)(int x, int y, int level))
{
    int moved = 0;
    for (size_t t = 0; t < sCaptured.size(); t++)
    {
        RawTriangle& tri = sCaptured[t];
        const float z0 = tri.mWorld[0][2], z1 = tri.mWorld[1][2], z2 = tri.mWorld[2][2];
        if (fabsf(z0 - z1) > 1e-4f || fabsf(z0 - z2) > 1e-4f)
        {
            continue; // not horizontal: a wall, or a sloped block
        }
        const int level = static_cast<int>(lroundf(z0 - 1.0f));
        if (fabsf(z0 - (static_cast<float>(level) + 1.0f)) > 1e-3f)
        {
            continue; // horizontal, but not at the top of its cell
        }
        const float cx = (tri.mWorld[0][0] + tri.mWorld[1][0] + tri.mWorld[2][0]) / 3.0f;
        const float cy = (tri.mWorld[0][1] + tri.mWorld[1][1] + tri.mWorld[2][1]) / 3.0f;
        const int x = static_cast<int>(floorf(cx));
        const int y = static_cast<int>(floorf(cy));
        if (!isRoad(x, y, level))
        {
            continue;
        }
        tri.mWorld[0][2] -= drop;
        tri.mWorld[1][2] -= drop;
        tri.mWorld[2][2] -= drop;
        moved++;
    }
    return moved;
}

void AddRoadTexture(const void* pTexture)
{
    if (!pTexture)
    {
        return;
    }
    for (size_t i = 0; i < sRoadTextures.size(); i++)
    {
        if (sRoadTextures[i] == pTexture)
        {
            return;
        }
    }
    sRoadTextures.push_back(pTexture);
}

int RoadTextureCount()
{
    return static_cast<int>(sRoadTextures.size());
}

void AddGrassTexture(const void* pTexture)
{
    if (!pTexture)
    {
        return;
    }
    for (size_t i = 0; i < sGrassTextures.size(); i++)
    {
        if (sGrassTextures[i] == pTexture)
        {
            return;
        }
    }
    sGrassTextures.push_back(pTexture);
}

void AddWaterTexture(const void* pTexture)
{
    for (size_t i = 0; i < sWaterTextures.size(); i++)
    {
        if (sWaterTextures[i] == pTexture)
        {
            return;
        }
    }
    sWaterTextures.push_back(pTexture);
}

void ClearWaterTextures()
{
    sWaterTextures.clear();
}

int WaterTextureCount()
{
    return static_cast<int>(sWaterTextures.size());
}

bool IsWaterTexture(const void* pTexture)
{
    for (size_t i = 0; i < sWaterTextures.size(); i++)
    {
        if (sWaterTextures[i] == pTexture)
        {
            return true;
        }
    }
    return false;
}

std::vector<MapTree> sMapTrees;

float sWaterSurfaceZ = -1000.0f; // the water plane the mirror is taken across; set by the bake

void SetWaterSurfaceZ(float z)
{
    sWaterSurfaceZ = z;
    if (sReady)
    {
        if (z > -100.0f)
        {
            EnsureOcean(z);
        }
        else
        {
            sVulkanOcean.clear();
            sOceanBuilt = false;
            sOceanBuiltZ = -2000.0f;
        }
    }
}

float WaterSurfaceZ()
{
    return sWaterSurfaceZ;
}

void SetMapTrees(const MapTree* pTrees, int count)
{
    sMapTrees.clear();
    if (pTrees && count > 0)
    {
        sMapTrees.assign(pTrees, pTrees + count);
    }
}

const MapTree* GetMapTrees(int* pCount)
{
    if (pCount)
    {
        *pCount = static_cast<int>(sMapTrees.size());
    }
    return sMapTrees.empty() ? NULL : &sMapTrees[0];
}

void SetSolidBits(const unsigned char* pBits, size_t size)
{
    sSolidBits.assign(pBits, pBits + size);
}

void MarkGeometryCells(unsigned char* pBits, size_t size)
{
    memset(pBits, 0, size);
    for (size_t t = 0; t < sCaptured.size(); t++)
    {
        const RawTriangle& tri = sCaptured[t];
        float loX = tri.mWorld[0][0], hiX = loX;
        float loY = tri.mWorld[0][1], hiY = loY;
        float loZ = tri.mWorld[0][2], hiZ = loZ;
        for (int c = 1; c < 3; c++)
        {
            loX = tri.mWorld[c][0] < loX ? tri.mWorld[c][0] : loX;
            hiX = tri.mWorld[c][0] > hiX ? tri.mWorld[c][0] : hiX;
            loY = tri.mWorld[c][1] < loY ? tri.mWorld[c][1] : loY;
            hiY = tri.mWorld[c][1] > hiY ? tri.mWorld[c][1] : hiY;
            loZ = tri.mWorld[c][2] < loZ ? tri.mWorld[c][2] : loZ;
            hiZ = tri.mWorld[c][2] > hiZ ? tri.mWorld[c][2] : hiZ;
        }
        int x0 = static_cast<int>(floorf(loX)), x1 = static_cast<int>(ceilf(hiX)) - 1;
        int y0 = static_cast<int>(floorf(loY)), y1 = static_cast<int>(ceilf(hiY)) - 1;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > 255) x1 = 255;
        if (y1 > 255) y1 = 255;
        // The triangle sits on one level, or spans two on a slope: both levels count as covered. A lid lies exactly
        // on the level's top plane (z = level + 1), so the level it belongs to is the one below it: the epsilon keeps
        // that lid from landing in the empty level above.
        const float kZ = 0.05f;
        int z0 = static_cast<int>(floorf(loZ - kZ)), z1 = static_cast<int>(ceilf(hiZ - kZ)) - 1;
        if (z0 < 0) z0 = 0;
        if (z1 > 7) z1 = 7;
        for (int z = z0; z <= z1; z++)
        {
            for (int y = y0; y <= y1; y++)
            {
                for (int x = x0; x <= x1; x++)
                {
                    const size_t cell = (static_cast<size_t>(z) * 256u + static_cast<size_t>(y)) * 256u +
                                        static_cast<size_t>(x);
                    pBits[cell >> 3] |= static_cast<unsigned char>(1u << (cell & 7));
                }
            }
        }
    }
}

void SetFloorBits(const unsigned char* pBits, size_t size)
{
    sFloorBits.assign(pBits, pBits + size);
}

void SetHoleBits(const unsigned char* pBits, size_t size)
{
    sHoleBits.assign(pBits, pBits + size);
    sHoleCount = 0;
    for (size_t i = 0; i < sHoleBits.size(); i++)
    {
        unsigned char byte = sHoleBits[i];
        while (byte)
        {
            sHoleCount += byte & 1u;
            byte >>= 1;
        }
    }
}

int Holes()
{
    return sHoleCount;
}

int HoleCells(int* pXYZ, int max)
{
    int found = 0;
    for (size_t level = 0; level < 8; level++)
    {
        for (size_t y = 0; y < 256; y++)
        {
            for (size_t x = 0; x < 256; x++)
            {
                const size_t index = (level * 256u + y) * 256u + x;
                if (!(sHoleBits[index >> 3] & (1u << (index & 7))) || found >= max || !pXYZ)
                {
                    continue;
                }
                pXYZ[found * 3 + 0] = static_cast<int>(level);
                pXYZ[found * 3 + 1] = static_cast<int>(x);
                pXYZ[found * 3 + 2] = static_cast<int>(y);
                found++;
            }
        }
    }
    return found;
}

Stats GetStats()
{
    Stats stats = {};
    stats.mBatches = static_cast<int>(sBatches.size());
    stats.mDrawn = sFrameDrawn;
    stats.mDropped = sFrameDropped;
    stats.mShadowDrawn = sShadowDrawn;
    stats.mShadowDropped = sShadowDropped;
    stats.mTriangles = sTriangleCount;
    stats.mTiles = static_cast<int>(sTileKeys.size());
    stats.mTileUploaded = sTileUploaded;
    stats.mTileUnresolved = sTileUnresolved;
    stats.mTileFlat = sTileFlat;
    stats.mHoles = sHoleCount;
    stats.mUntexturedBatches = 0;
    for (size_t i = 0; i < sBatches.size(); i++)
    {
        if (sTileKeys.find(sBatchTexture[i]) == sTileKeys.end())
        {
            stats.mUntexturedBatches++;
        }
    }
    stats.mDrawMs = sFrameMs;
    stats.mShadowMs = sShadowMs;
    return stats;
}

int CapturedCount()
{
    return static_cast<int>(sCaptured.size());
}

void TruncateCapture(int count)
{
    if (count >= 0 && static_cast<size_t>(count) < sCaptured.size())
    {
        sCaptured.resize(static_cast<size_t>(count));
        // The pick list is the same triangles in the same order: a truncation that missed it left the two lists to
        // drift apart, and a later compaction of the capture would then read the wrong entries.
        if (sPickTris.size() > static_cast<size_t>(count))
        {
            sPickTris.resize(static_cast<size_t>(count));
        }
    }
}

bool Capturing()
{
    return sCapturing;
}

namespace
{
// Two triangles covering the same piece of a plane: parallel, in the same plane, and overlapping (a quad captured
// from both sides is often split along the other diagonal, so the corners are not the same three points).
bool CoplanarOverlap(const RawTriangle& a, const RawTriangle& b)
{
    float na[3], nb[3];
    for (int pass = 0; pass < 2; pass++)
    {
        const RawTriangle& t = pass == 0 ? a : b;
        float* n = pass == 0 ? na : nb;
        const float e1[3] = {t.mWorld[1][0] - t.mWorld[0][0], t.mWorld[1][1] - t.mWorld[0][1],
                             t.mWorld[1][2] - t.mWorld[0][2]};
        const float e2[3] = {t.mWorld[2][0] - t.mWorld[0][0], t.mWorld[2][1] - t.mWorld[0][1],
                             t.mWorld[2][2] - t.mWorld[0][2]};
        n[0] = e1[1] * e2[2] - e1[2] * e2[1];
        n[1] = e1[2] * e2[0] - e1[0] * e2[2];
        n[2] = e1[0] * e2[1] - e1[1] * e2[0];
        const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len < 1e-8f)
        {
            return false;
        }
        n[0] /= len;
        n[1] /= len;
        n[2] /= len;
    }
    if (fabsf(na[0] * nb[0] + na[1] * nb[1] + na[2] * nb[2]) < 0.9995f)
    {
        return false;
    }
    const float ox = b.mWorld[0][0] - a.mWorld[0][0], oy = b.mWorld[0][1] - a.mWorld[0][1],
                oz = b.mWorld[0][2] - a.mWorld[0][2];
    if (fabsf(na[0] * ox + na[1] * oy + na[2] * oz) > 0.01f)
    {
        return false;
    }
    // Drop the axis the plane faces most: the two triangles become 2D and a separating axis test settles the overlap.
    const float ax = fabsf(na[0]), ay = fabsf(na[1]), az = fabsf(na[2]);
    const int drop = ax > ay && ax > az ? 0 : (ay > az ? 1 : 2);
    float pa[3][2], pb[3][2];
    for (int i = 0; i < 3; i++)
    {
        int k = 0;
        for (int c = 0; c < 3; c++)
        {
            if (c == drop)
            {
                continue;
            }
            pa[i][k] = a.mWorld[i][c];
            pb[i][k] = b.mWorld[i][c];
            k++;
        }
    }
    for (int pass = 0; pass < 2; pass++)
    {
        const float (*p)[2] = pass == 0 ? pa : pb;
        const float (*q)[2] = pass == 0 ? pb : pa;
        for (int e = 0; e < 3; e++)
        {
            const float ex = p[(e + 1) % 3][0] - p[e][0], ey = p[(e + 1) % 3][1] - p[e][1];
            const float nx = -ey, ny = ex;
            float pMin = 1e30f, pMax = -1e30f, qMin = 1e30f, qMax = -1e30f;
            for (int i = 0; i < 3; i++)
            {
                const float dp = p[i][0] * nx + p[i][1] * ny;
                const float dq = q[i][0] * nx + q[i][1] * ny;
                pMin = dp < pMin ? dp : pMin;
                pMax = dp > pMax ? dp : pMax;
                qMin = dq < qMin ? dq : qMin;
                qMax = dq > qMax ? dq : qMax;
            }
            if (pMax <= qMin + 1e-4f || qMax <= pMin + 1e-4f)
            {
                return false;
            }
        }
    }
    return true;
}

bool SameCornersAndUv(const RawTriangle& a, const RawTriangle& b)
{
    int used = 0;
    for (int i = 0; i < 3; i++)
    {
        int found = -1;
        for (int j = 0; j < 3; j++)
        {
            if ((used & (1 << j)) != 0)
            {
                continue;
            }
            if (fabsf(a.mWorld[i][0] - b.mWorld[j][0]) < 1e-4f && fabsf(a.mWorld[i][1] - b.mWorld[j][1]) < 1e-4f &&
                fabsf(a.mWorld[i][2] - b.mWorld[j][2]) < 1e-4f && fabsf(a.mUv[i][0] - b.mUv[j][0]) < 1e-3f &&
                fabsf(a.mUv[i][1] - b.mUv[j][1]) < 1e-3f)
            {
                found = j;
                break;
            }
        }
        if (found < 0)
        {
            return false;
        }
        used |= 1 << found;
    }
    return true;
}

// How much a capture reads the right way round on a wall: texture v has to fall with world height (v = 0 at the top
// of the wall) and texture u has to grow towards the viewer's right, which in this map (z up, the screen's own
// handedness: right = up x view direction) is worldUp x the outward direction of the face. The outward direction is
// the horizontal one from the block's footprint centre to the face.
float CaptureReadability(const RawTriangle& t, float cx, float cy)
{
    float n[3];
    const float e1[3] = {t.mWorld[1][0] - t.mWorld[0][0], t.mWorld[1][1] - t.mWorld[0][1],
                         t.mWorld[1][2] - t.mWorld[0][2]};
    const float e2[3] = {t.mWorld[2][0] - t.mWorld[0][0], t.mWorld[2][1] - t.mWorld[0][1],
                         t.mWorld[2][2] - t.mWorld[0][2]};
    n[0] = e1[1] * e2[2] - e1[2] * e2[1];
    n[1] = e1[2] * e2[0] - e1[0] * e2[2];
    n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    const float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (nl < 1e-8f)
    {
        return 0.0f;
    }
    n[0] /= nl;
    n[1] /= nl;
    n[2] /= nl;
    const float fx = (t.mWorld[0][0] + t.mWorld[1][0] + t.mWorld[2][0]) / 3.0f;
    const float fy = (t.mWorld[0][1] + t.mWorld[1][1] + t.mWorld[2][1]) / 3.0f;
    // The uv gradient over the triangle: d(uv) = G * d(world) in the triangle's plane.
    const float d1u = t.mUv[1][0] - t.mUv[0][0], d1v = t.mUv[1][1] - t.mUv[0][1];
    const float d2u = t.mUv[2][0] - t.mUv[0][0], d2v = t.mUv[2][1] - t.mUv[0][1];
    const float a = e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2];
    const float b = e1[0] * e2[0] + e1[1] * e2[1] + e1[2] * e2[2];
    const float c = e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2];
    const float det = a * c - b * b;
    if (det < 1e-12f)
    {
        return 0.0f;
    }
    const float k1u = (c * d1u - b * d2u) / det, k2u = (a * d2u - b * d1u) / det;
    const float k1v = (c * d1v - b * d2v) / det, k2v = (a * d2v - b * d1v) / det;
    float gu[3], gv[3];
    for (int i = 0; i < 3; i++)
    {
        gu[i] = k1u * e1[i] + k2u * e2[i];
        gv[i] = k1v * e1[i] + k2v * e2[i];
    }
    float score = 0.0f;
    if (fabsf(n[2]) < 0.5f)
    {
        // A wall: upright means v falls with world z.
        if (gv[2] < -0.01f)
        {
            score += 2.0f;
        }
        // The right the viewer reads towards. The viewer stands outside the block looking at the face, along the
        // negative of its outward direction (outward is the way from the footprint's centre to the face, which for a
        // partial shape is not the cell's own centre line), and this map's camera takes right = worldUp x forward:
        // worldUp x (-outward) = (oy, -ox, 0).
        float ox = fx - cx, oy = fy - cy;
        const float ol = sqrtf(ox * ox + oy * oy);
        if (ol > 1e-4f)
        {
            ox /= ol;
            oy /= ol;
            if (gu[0] * oy - gu[1] * ox > 0.01f)
            {
                score += 1.0f;
            }
        }
    }
    return score;
}
} // namespace

int DedupeCapturedFrom(int from, float minX, float maxX, float minY, float maxY)
{
    if (from < 0)
    {
        from = 0;
    }
    const size_t first = static_cast<size_t>(from);
    if (first >= sCaptured.size())
    {
        return 0;
    }
    const float cx = (minX + maxX) * 0.5f, cy = (minY + maxY) * 0.5f;
    std::vector<unsigned char> drop(sCaptured.size() - first, 0);
    for (size_t i = first; i < sCaptured.size(); i++)
    {
        if (drop[i - first])
        {
            continue;
        }
        for (size_t j = i + 1; j < sCaptured.size(); j++)
        {
            if (drop[j - first] || sCaptured[j].mTexture != sCaptured[i].mTexture ||
                sCaptured[j].mAlpha != sCaptured[i].mAlpha)
            {
                continue;
            }
            if (!CoplanarOverlap(sCaptured[i], sCaptured[j]))
            {
                continue;
            }
            if (SameCornersAndUv(sCaptured[i], sCaptured[j]))
            {
                drop[j - first] = 1;
                continue;
            }
            // The same slab captured twice with different uv directions (a two-sided sign panel): keep the copy that
            // reads the right way round; a tie keeps the first one.
            const float si = CaptureReadability(sCaptured[i], cx, cy);
            const float sj = CaptureReadability(sCaptured[j], cx, cy);
            if (sj > si + 0.5f)
            {
                drop[i - first] = 1;
                break;
            }
            drop[j - first] = 1;
        }
    }
    size_t keep = first;
    for (size_t i = first; i < sCaptured.size(); i++)
    {
        if (drop[i - first] != 0)
        {
            continue;
        }
        if (keep != i)
        {
            sCaptured[keep] = sCaptured[i];
            if (i < sPickTris.size())
            {
                sPickTris[keep] = sPickTris[i];
            }
        }
        keep++;
    }
    const int removed = static_cast<int>(sCaptured.size() - keep);
    sCaptured.resize(keep);
    if (sPickTris.size() > keep)
    {
        sPickTris.resize(keep);
    }
    return removed;
}

// The size of every tile that was captured, read from the loader once each, so the UVs can be normalised while the
// vertices are built.
void CollectTiles(TileLoader loader)
{
    sTileSize.clear();
    for (size_t i = 0; i < sCaptured.size(); i++)
    {
        const void* textureIdx = sCaptured[i].mTexture;
        if (sTileSize.find(textureIdx) != sTileSize.end())
        {
            continue;
        }
        TileSource source = {nullptr, 0, 0};
        if (loader && loader(textureIdx, &source) && source.mWidth > 0 && source.mHeight > 0)
        {
            sTileSize[textureIdx] = source;
        }
        else
        {
            sTileSize[textureIdx] = TileSource{nullptr, 64, 64};
        }
    }
}

namespace
{
bool sCaptureFromBake;
}

void SetCaptureFromBake(bool fromBake)
{
    sCaptureFromBake = fromBake;
}

bool CaptureTriangle(const void* pTexture, const float world[3][3], const float uv[3][2], bool alpha, float shade)
{
    if (!sCapturing || !pTexture)
    {
        return false;
    }
    RawTriangle triangle;
    triangle.mTexture = pTexture;
    triangle.mAlpha = alpha;
    triangle.mBake = sCaptureFromBake;
    triangle.mShade = sCaptureFromBake ? -1.0f : shade;
    memcpy(triangle.mWorld, world, sizeof(triangle.mWorld));
    memcpy(triangle.mUv, uv, sizeof(triangle.mUv));
    sCaptured.push_back(triangle);
    // Kept for every run, not only the ones that asked for a pick: the debug overlay's reticle readout asks the same
    // question on whatever frame the camera is on, and a bake that ran before the switch was turned on would leave
    // the answer empty. It is one copy of the triangles, the same order of memory as the vertex data itself.
    sPickTris.push_back(triangle);
    if (!sCaptureFromBake)
    {
        // A wall the game's own renderer drew: where it stands, so a repair can tell whether the boundary it is about
        // to fill is already in the capture.
        const float e1[3] = {world[1][0] - world[0][0], world[1][1] - world[0][1], world[1][2] - world[0][2]};
        const float e2[3] = {world[2][0] - world[0][0], world[2][1] - world[0][1], world[2][2] - world[0][2]};
        const float nx = e1[1] * e2[2] - e1[2] * e2[1];
        const float ny = e1[2] * e2[0] - e1[0] * e2[2];
        const float nz = e1[0] * e2[1] - e1[1] * e2[0];
        const float len = sqrtf(nx * nx + ny * ny + nz * nz);
        if (len > 1e-6f && fabsf(nz) < 0.5f * len)
        {
            const float cx = (world[0][0] + world[1][0] + world[2][0]) / 3.0f;
            const float cy = (world[0][1] + world[1][1] + world[2][1]) / 3.0f;
            const float cz = (world[0][2] + world[1][2] + world[2][2]) / 3.0f;
            const int level = static_cast<int>(floorf(cz));
            if (fabsf(nx) >= fabsf(ny))
            {
                MarkBoundary(0, static_cast<int>(lroundf(cx)), static_cast<int>(floorf(cy)), level);
            }
            else
            {
                MarkBoundary(1, static_cast<int>(lroundf(cy)), static_cast<int>(floorf(cx)), level);
            }
        }
    }
    return true;
}

bool WallBoundaryCovered(int axis, int plane, int along, int level)
{
    if (axis < 0 || axis > 1 || level < 0 || level >= kBoundaryLevels || plane < 0 || plane >= kBoundaryPlanes ||
        along < 0 || along > 255)
    {
        return false;
    }
    return ((sDrawnBoundary[axis][BoundaryIndex(plane, along, level)] >> (along & 7)) & 1u) != 0;
}

void AddGapRange(int from, int to, int axis, int plane, int along, int level)
{
    GapRange range;
    range.mFrom = from;
    range.mTo = to;
    range.mAxis = axis;
    range.mPlane = plane;
    range.mAlong = along;
    range.mLevel = level;
    sGapRanges.push_back(range);
}

int FinalizeWallGaps()
{
    if (sGapRanges.empty())
    {
        return 0;
    }
    const size_t count = sCaptured.size();
    std::vector<unsigned char> drop(count, 0);
    bool any = false;
    for (size_t i = 0; i < sGapRanges.size(); i++)
    {
        const GapRange& range = sGapRanges[i];
        if (!WallBoundaryCovered(range.mAxis, range.mPlane, range.mAlong, range.mLevel))
        {
            continue;
        }
        const int to = range.mTo < static_cast<int>(count) ? range.mTo : static_cast<int>(count);
        for (int t = range.mFrom; t < to; t++)
        {
            drop[static_cast<size_t>(t)] = 1;
            any = true;
        }
    }
    sGapRanges.clear();
    if (!any)
    {
        return 0;
    }
    // Compact both copies in one pass: the ranges were recorded during the bake's own loop, and nothing indexes the
    // capture by position once it is over.
    size_t keep = 0;
    for (size_t i = 0; i < count; i++)
    {
        if (drop[i])
        {
            continue;
        }
        if (keep != i)
        {
            sCaptured[keep] = sCaptured[i];
            if (i < sPickTris.size())
            {
                sPickTris[keep] = sPickTris[i];
            }
        }
        keep++;
    }
    sCaptured.resize(keep);
    if (sPickTris.size() > keep)
    {
        sPickTris.resize(keep);
    }
    return static_cast<int>(count - keep);
}

// The map's own tile number for a texture. A report from the running game can only name what the camera is looking
// at, and the tile number is the name the map data and the tile dumps both use.
namespace
{
std::map<const void*, int> sTileNumber;
}

void RegisterTileNumber(const void* pTexture, int tileNumber)
{
    if (!pTexture || tileNumber <= 0)
    {
        return;
    }
    std::map<const void*, int>::iterator it = sTileNumber.find(pTexture);
    if (it == sTileNumber.end() || tileNumber < it->second)
    {
        sTileNumber[pTexture] = tileNumber;
    }
}

bool CoveredBox(int from, int to, float minX, float maxX, float minY, float maxY, float minZ, float maxZ)
{
    const int last = to < static_cast<int>(sCaptured.size()) ? to : static_cast<int>(sCaptured.size());
    for (int i = from; i < last; i++)
    {
        const RawTriangle& tri = sCaptured[static_cast<size_t>(i)];
        float cx = 0.0f, cy = 0.0f, cz = 0.0f;
        for (int c = 0; c < 3; c++)
        {
            cx += tri.mWorld[c][0] / 3.0f;
            cy += tri.mWorld[c][1] / 3.0f;
            cz += tri.mWorld[c][2] / 3.0f;
        }
        if (cx < minX || cx > maxX || cy < minY || cy > maxY || cz < minZ || cz > maxZ)
        {
            continue;
        }
        // A triangle with no area is dropped when the mesh is built, so it covers nothing. The game's own renderer
        // produced such lids for the cells its projection collapsed.
        const float ax = tri.mWorld[1][0] - tri.mWorld[0][0];
        const float ay = tri.mWorld[1][1] - tri.mWorld[0][1];
        const float az = tri.mWorld[1][2] - tri.mWorld[0][2];
        const float bx = tri.mWorld[2][0] - tri.mWorld[0][0];
        const float by = tri.mWorld[2][1] - tri.mWorld[0][1];
        const float bz = tri.mWorld[2][2] - tri.mWorld[0][2];
        const float nx = ay * bz - az * by;
        const float ny = az * bx - ax * bz;
        const float nz = ax * by - ay * bx;
        if (nx * nx + ny * ny + nz * nz < 1e-6f)
        {
            continue;
        }
        return true;
    }
    return false;
}

int CoveredBoxFacing(int from, int to, float minX, float maxX, float minY, float maxY, float minZ, float maxZ,
                     float nx, float ny, float nz)
{
    const int last = to < static_cast<int>(sCaptured.size()) ? to : static_cast<int>(sCaptured.size());
    int mask = 0;
    for (int i = from; i < last; i++)
    {
        const RawTriangle& tri = sCaptured[static_cast<size_t>(i)];
        float cx = 0.0f, cy = 0.0f, cz = 0.0f;
        for (int c = 0; c < 3; c++)
        {
            cx += tri.mWorld[c][0] / 3.0f;
            cy += tri.mWorld[c][1] / 3.0f;
            cz += tri.mWorld[c][2] / 3.0f;
        }
        if (cx < minX || cx > maxX || cy < minY || cy > maxY || cz < minZ || cz > maxZ)
        {
            continue;
        }
        const float ax = tri.mWorld[1][0] - tri.mWorld[0][0];
        const float ay = tri.mWorld[1][1] - tri.mWorld[0][1];
        const float az = tri.mWorld[1][2] - tri.mWorld[0][2];
        const float bx = tri.mWorld[2][0] - tri.mWorld[0][0];
        const float by = tri.mWorld[2][1] - tri.mWorld[0][1];
        const float bz = tri.mWorld[2][2] - tri.mWorld[0][2];
        const float tx = ay * bz - az * by;
        const float ty = az * bx - ax * bz;
        const float tz = ax * by - ay * bx;
        if (tx * tx + ty * ty + tz * tz < 1e-6f)
        {
            continue;
        }
        const float dot = tx * nx + ty * ny + tz * nz;
        if (dot > 0.0f)
        {
            mask |= 1;
        }
        else if (dot < 0.0f)
        {
            mask |= 2;
        }
        if (mask == 3)
        {
            break;
        }
    }
    return mask;
}

void Reset()
{
    sTriangleCount = 0;
    sCaptured.clear();
    sPickTris.clear();
    sByTexture.clear();
    sTileNumber.clear();
    sTileKeys.clear();
    sTileSize.clear();
    sBatches.clear();
    sBatchState.clear();
    sBatchTexture.clear();
    sBatchAlpha.clear();
    sBatchWater.clear();
    sBatchGrass.clear();
    sBatchRoad.clear();
    sBatchVerts.clear();
    sVulkanTileIndex.clear();
    sVulkanTilePixels.clear();
    sVulkanTileWidth.clear();
    sVulkanTileHeight.clear();
    sVulkanGround.clear();
    sVulkanOcean.clear();
    sVoidTileIndex = -1;
    sVoidTexture = 0;
    sOceanBuilt = false;
    sOceanBuiltZ = -2000.0f;
    sReady = false;
    sFailed = false;
    TilesUploaded = 0;
}

bool HasGeometry()
{
    return !sBatches.empty();
}

int Triangles()
{
    return sTriangleCount;
}

int TileCount()
{
    return static_cast<int>(sTileKeys.size());
}

// REG2_3D_TRIDBG=x,y,z,radius: the captured triangles around a point, with their texture and UV span. For "what is
// this surface made of": a face sampling a sheet instead of a tile, or a tile whose UVs are a single texel, shows up
// here as its own numbers.
void DumpTrianglesNear()
{
    const char* pEnv = getenv("REG2_3D_TRIDBG");
    if (!pEnv)
    {
        return;
    }
    float px = 0.0f, py = 0.0f, pz = 0.0f, radius = 4.0f;
    int wallsOnly = 0;
    if (sscanf(pEnv, "%f,%f,%f,%f,%d", &px, &py, &pz, &radius, &wallsOnly) < 3)
    {
        return;
    }
    int shown = 0;
    for (size_t t = 0; t < sCaptured.size() && shown < 24; t++)
    {
        const RawTriangle& tri = sCaptured[t];
        float cx = 0.0f, cy = 0.0f, cz = 0.0f;
        float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
        for (int c = 0; c < 3; c++)
        {
            cx += tri.mWorld[c][0] / 3.0f;
            cy += tri.mWorld[c][1] / 3.0f;
            cz += tri.mWorld[c][2] / 3.0f;
            u0 = tri.mUv[c][0] < u0 ? tri.mUv[c][0] : u0;
            u1 = tri.mUv[c][0] > u1 ? tri.mUv[c][0] : u1;
            v0 = tri.mUv[c][1] < v0 ? tri.mUv[c][1] : v0;
            v1 = tri.mUv[c][1] > v1 ? tri.mUv[c][1] : v1;
        }
        const float dx = cx - px, dy = cy - py, dz = cz - pz;
        if (dx * dx + dy * dy + dz * dz > radius * radius)
        {
            continue;
        }
        if (wallsOnly)
        {
            const float e1a[3] = {tri.mWorld[1][0] - tri.mWorld[0][0], tri.mWorld[1][1] - tri.mWorld[0][1],
                                  tri.mWorld[1][2] - tri.mWorld[0][2]};
            const float e2a[3] = {tri.mWorld[2][0] - tri.mWorld[0][0], tri.mWorld[2][1] - tri.mWorld[0][1],
                                  tri.mWorld[2][2] - tri.mWorld[0][2]};
            const float nza = e1a[0] * e2a[1] - e1a[1] * e2a[0];
            const float lena = sqrtf(nza * nza) + 1e-9f;
            const float nxa = e1a[1] * e2a[2] - e1a[2] * e2a[1];
            const float nya = e1a[2] * e2a[0] - e1a[0] * e2a[2];
            const float full = sqrtf(nxa * nxa + nya * nya + nza * nza) + 1e-9f;
            (void)lena;
            if (wallsOnly == 1 && (nza / full > 0.5f || nza / full < -0.5f))
            {
                continue;  // a lid, not a wall
            }
            if (wallsOnly == 2 && !(nza / full < -0.5f))
            {
                continue;  // keep only downward-facing lids
            }
        }
        const float e1[3] = {tri.mWorld[1][0] - tri.mWorld[0][0], tri.mWorld[1][1] - tri.mWorld[0][1],
                             tri.mWorld[1][2] - tri.mWorld[0][2]};
        const float e2[3] = {tri.mWorld[2][0] - tri.mWorld[0][0], tri.mWorld[2][1] - tri.mWorld[0][1],
                             tri.mWorld[2][2] - tri.mWorld[0][2]};
        const float nx = e1[1] * e2[2] - e1[2] * e2[1];
        const float ny = e1[2] * e2[0] - e1[0] * e2[2];
        const float nz = e1[0] * e2[1] - e1[1] * e2[0];
        const float len = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f;
        std::map<const void*, int>::const_iterator number = sTileNumber.find(tri.mTexture);
        fprintf(stderr,
                "[tridbg] centre %.2f %.2f %.2f  normal %.2f %.2f %.2f  uv u %.1f..%.1f v %.1f..%.1f  tex %p "
                "(tile %d)  alpha %d\n",
                cx, cy, cz, nx / len, ny / len, nz / len, u0, u1, v0, v1, tri.mTexture,
                number == sTileNumber.end() ? 0 : number->second, tri.mAlpha ? 1 : 0);
        shown++;
    }
    fprintf(stderr, "[tridbg] %d triangles near %.1f %.1f %.1f (r %.1f)\n", shown, px, py, pz, radius);
}

bool Build(TileLoader loader)
{
    DumpTrianglesNear();
    sVulkanTileIndex.clear();
    sVulkanTilePixels.clear();
    sVulkanTileWidth.clear();
    sVulkanTileHeight.clear();
    sVoidTileIndex = -1;
    // Which tiles actually contain a hole: a tile the game flagged for a cut-out but whose pixels are all opaque must
    // not be cut, or the map gets holes that are not in the art.
    sTileHasHoles.clear();
    for (size_t i = 0; i < sCaptured.size(); i++)
    {
        const std::pair<const void*, bool> key(sCaptured[i].mTexture, sCaptured[i].mAlpha);
        if (!key.second || sTileHasHoles.count(key.first))
        {
            continue;
        }
        TileSource source = {nullptr, 0, 0};
        bool holes = false;
        if (loader && loader(key.first, &source) && source.mPixels)
        {
            const size_t count = static_cast<size_t>(source.mWidth) * static_cast<size_t>(source.mHeight);
            for (size_t p = 0; p < count; p++)
            {
                if ((source.mPixels[p] >> 24) < 0x80)
                {
                    holes = true;
                    break;
                }
            }
        }
        sTileHasHoles[key.first] = holes;
    }

    if (sCaptured.empty() || !EnsureGround())
    {
        return false;
    }
    sTriangleCount = static_cast<int>(sCaptured.size());
    {
        float lo[3] = {1e30f, 1e30f, 1e30f};
        float hi[3] = {-1e30f, -1e30f, -1e30f};
        for (size_t i = 0; i < sCaptured.size(); i++)
        {
            for (int c = 0; c < 3; c++)
            {
                for (int a = 0; a < 3; a++)
                {
                    lo[a] = sCaptured[i].mWorld[c][a] < lo[a] ? sCaptured[i].mWorld[c][a] : lo[a];
                    hi[a] = sCaptured[i].mWorld[c][a] > hi[a] ? sCaptured[i].mWorld[c][a] : hi[a];
                }
            }
        }
        fprintf(stderr, "[render3d] world bounds (%.1f %.1f %.1f)..(%.1f %.1f %.1f)\n", lo[0], lo[1], lo[2], hi[0],
                hi[1], hi[2]);
    }
    CollectTiles(loader);
    // REG2_3D_TRIDUMP=<csv>: every triangle the bake captured, one line each, for a diff between two bakes. The bake
    // runs through the game's own renderer, whose per-face tests read the camera, so two runs with the camera in
    // different places can capture different faces; only a diff of the two lists shows which faces those are.
    if (const char* pTriDump = getenv("REG2_3D_TRIDUMP"))
    {
        if (*pTriDump)
        {
            FILE* pFile = fopen(pTriDump, "w");
            if (pFile)
            {
                fprintf(pFile, "vax,vay,vaz,vbx,vby,vbz,vcx,vcy,vcz,ua,va,ub,vb,uc,vc,nx,ny,nz,tile,alpha,bake,shade\n");
                for (size_t i = 0; i < sCaptured.size(); i++)
                {
                    const RawTriangle& t = sCaptured[i];
                    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
                    for (int c = 0; c < 3; c++)
                    {
                        for (int a = 0; a < 3; a++)
                        {
                            lo[a] = t.mWorld[c][a] < lo[a] ? t.mWorld[c][a] : lo[a];
                            hi[a] = t.mWorld[c][a] > hi[a] ? t.mWorld[c][a] : hi[a];
                        }
                    }
                    const float e1[3] = {t.mWorld[1][0] - t.mWorld[0][0], t.mWorld[1][1] - t.mWorld[0][1],
                                         t.mWorld[1][2] - t.mWorld[0][2]};
                    const float e2[3] = {t.mWorld[2][0] - t.mWorld[0][0], t.mWorld[2][1] - t.mWorld[0][1],
                                         t.mWorld[2][2] - t.mWorld[0][2]};
                    const float nx = e1[1] * e2[2] - e1[2] * e2[1];
                    const float ny = e1[2] * e2[0] - e1[0] * e2[2];
                    const float nz = e1[0] * e2[1] - e1[1] * e2[0];
                    const float len = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f;
                    std::map<const void*, int>::const_iterator number = sTileNumber.find(t.mTexture);
                    (void)lo;
                    (void)hi;
                    fprintf(pFile, "%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%g,%g,%g,%g,%g,%g,%.2f,%.2f,%.2f,"
                                   "%d,%d,%d,%.3f\n",
                            t.mWorld[0][0], t.mWorld[0][1], t.mWorld[0][2], t.mWorld[1][0], t.mWorld[1][1],
                            t.mWorld[1][2], t.mWorld[2][0], t.mWorld[2][1], t.mWorld[2][2], t.mUv[0][0], t.mUv[0][1],
                            t.mUv[1][0], t.mUv[1][1], t.mUv[2][0], t.mUv[2][1], nx / len, ny / len, nz / len,
                            number == sTileNumber.end() ? 0 : number->second, t.mAlpha ? 1 : 0, t.mBake ? 1 : 0,
                            t.mShade);
                }
                fclose(pFile);
                fprintf(stderr, "[render3d] triangle dump: %d to %s\n", static_cast<int>(sCaptured.size()), pTriDump);
            }
        }
    }
    fprintf(stderr,
            "[render3d] geometry: %d triangles, %d degenerate, %d normals off every face kind, %d uvs outside their "
            "tile, %d vertices off the level grid, %d non finite\n",
            sReport.mTriangles, sReport.mDegenerate, sReport.mOffSlope, sReport.mUvOutside, sReport.mOffLevel,
            sReport.mNonFinite);
    sByTexture.clear();
    // Turn 299: the game's face-shade groups as they stand now: a captured triangle's face colour maps to the group
    // with the same value, so the shader can look the live value up (a script's SET_SHADING_LEV moves the 3D faces
    // with the top-down ones); a value that matches no group stays raw.
    float shadeGroups[8];
    PortPass3D::FaceShadeGroups(shadeGroups);
    std::map<float, int> shadeTally;
    for (size_t i = 0; i < sCaptured.size(); i++)
    {
        const RawTriangle& triangle = sCaptured[i];
        shadeTally[triangle.mShade]++;
        const float w = static_cast<float>(sTileSize[triangle.mTexture].mWidth);
        const float h = static_cast<float>(sTileSize[triangle.mTexture].mHeight);
        // The face's normal: the winding tells the two sides apart, and the shader flips it for back faces, so the
        // sign only has to be consistent within the triangle.
        const float ax = triangle.mWorld[1][0] - triangle.mWorld[0][0];
        const float ay = triangle.mWorld[1][1] - triangle.mWorld[0][1];
        const float az = triangle.mWorld[1][2] - triangle.mWorld[0][2];
        const float bx = triangle.mWorld[2][0] - triangle.mWorld[0][0];
        const float by = triangle.mWorld[2][1] - triangle.mWorld[0][1];
        const float bz = triangle.mWorld[2][2] - triangle.mWorld[0][2];
        float nx = ay * bz - az * by;
        float ny = az * bx - ax * bz;
        float nz = ax * by - ay * bx;
        const float len = sqrtf(nx * nx + ny * ny + nz * nz);
        sReport.mTriangles++;
        if (!(len == len) || len > 1e20f)
        {
            sReport.mNonFinite++;
        }
        if (len <= 1e-6f)
        {
            // No area, no surface: emitting it would only cost a draw and give the lighting a normal to argue about.
            sReport.mDegenerate++;
            continue;
        }
        if (len > 1e-6f)
        {
            nx /= len;
            ny /= len;
            nz /= len;
            // The level is made of faces along its axes, along the two diagonals or along a slope. A normal that is
            // none of those (it would need a component that is not 0, 1 or 1/sqrt(2)) says the corners came out in an
            // order no face of the level produces, and the lighting would be wrong in a way that is hard to see.
            const float axis = fabsf(nx) > 0.99f || fabsf(ny) > 0.99f || fabsf(nz) > 0.99f;
            const float diagonal = fabsf(fabsf(nx) - 0.7071f) < 0.01f || fabsf(fabsf(ny) - 0.7071f) < 0.01f ||
                                   fabsf(fabsf(nz) - 0.7071f) < 0.01f;
            if (!axis && !diagonal)
            {
                sReport.mOffSlope++;
            }
        }
        // Every surface sits on the level's own eighths: a lid on an integer height, a partial block at three or five
        // eighths, a slope between them. Anything else is a corner the capture got wrong.
        for (int c = 0; c < 3; c++)
        {
            const float z = triangle.mWorld[c][2];
            if (fabsf(z * 8.0f - floorf(z * 8.0f + 0.5f)) > 0.06f || z < -0.5f || z > 8.5f)
            {
                sReport.mOffLevel++;
                break;
            }
        }
        const bool alpha = triangle.mAlpha && sTileHasHoles[triangle.mTexture];
        std::vector<Vertex>& out = sByTexture[std::make_tuple(triangle.mTexture, alpha)];
        for (int v = 0; v < 3; v++)
        {
            if (triangle.mUv[v][0] < -1.0f || triangle.mUv[v][1] < -1.0f ||
                triangle.mUv[v][0] > static_cast<float>(sTileSize[triangle.mTexture].mWidth) + 1.0f ||
                triangle.mUv[v][1] > static_cast<float>(sTileSize[triangle.mTexture].mHeight) + 1.0f)
            {
                sReport.mUvOutside++;
                break;
            }
        }
        // The face's shade code: the colour the game's own draw call gave the face, mapped to its live group; a face
        // the bake rebuilt itself takes its group from its normal the way the top-down view's axis faces are
        // coloured (a horizontal face is unshaded: the ground and the roofs are drawn 255).
        float shadeCode = triangle.mShade;
        if (shadeCode < 0.0f)
        {
            const float anx = fabsf(nx), any = fabsf(ny), anz = fabsf(nz);
            if (anz >= 0.75f)
            {
                shadeCode = 1.0f;
            }
            else if (anx >= any)
            {
                shadeCode = nx > 0.0f ? -2.0f : -1.0f;
            }
            else
            {
                shadeCode = ny > 0.0f ? -3.0f : -4.0f;
            }
        }
        else
        {
            for (int g = 0; g < 8; g++)
            {
                if (fabsf(shadeGroups[g] - shadeCode) < 0.002f)
                {
                    shadeCode = -static_cast<float>(g + 1);
                    break;
                }
            }
        }
        for (int v = 0; v < 3; v++)
        {
            Vertex vertex;
            vertex.mPos[0] = triangle.mWorld[v][0];
            vertex.mPos[1] = triangle.mWorld[v][1];
            vertex.mPos[2] = triangle.mWorld[v][2];
            vertex.mNrm[0] = nx;
            vertex.mNrm[1] = ny;
            vertex.mNrm[2] = nz;
            vertex.mUv[0] = triangle.mUv[v][0] / (w > 0.0f ? w : 64.0f);
            vertex.mUv[1] = triangle.mUv[v][1] / (h > 0.0f ? h : 64.0f);
            vertex.mShade = shadeCode;
            out.push_back(vertex);
        }
    }
    if (getenv("REG2_3D_SHADEDBG"))
    {
        fprintf(stderr, "[shadedbg] bake groups: %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n", shadeGroups[0],
                shadeGroups[1], shadeGroups[2], shadeGroups[3], shadeGroups[4], shadeGroups[5], shadeGroups[6],
                shadeGroups[7]);
        for (std::map<float, int>::const_iterator it = shadeTally.begin(); it != shadeTally.end(); ++it)
        {
            fprintf(stderr, "[shadedbg] captured shade %.3f: %d triangles\n", it->first, it->second);
        }
    }
    sCaptured.clear();

    int uploaded = 0;
    int skipped = 0;
    float sVoidArea = 0.0f;
    sVulkanVoidKey = nullptr;
    int flatTiles = 0;
    int verticalBatches = 0;
    int debugLines = 0;
    const bool tileDebug = getenv("REG2_3D_TILEDBG") != nullptr;
    // One batch per tile AND per 16-cell area: a batch that spans the whole level has a box the size of the map, so
    // the camera test can never reject it and the sun's pass draws every wall of the city. Small boxes are what make
    // the culling (and the shadow pass) worth anything.
    const int kClusterShift = 5;
    const auto batchOf = [&](const void* pKey, bool alpha, std::vector<Vertex>& verts)
    {
        Batch batch;
        batch.mVertexCount = static_cast<int>(verts.size());
        batch.mAlpha = alpha;
        for (int a = 0; a < 3; a++)
        {
            batch.mMin[a] = 1e30f;
            batch.mMax[a] = -1e30f;
        }
        for (size_t v = 0; v < verts.size(); v++)
        {
            for (int a = 0; a < 3; a++)
            {
                batch.mMin[a] = verts[v].mPos[a] < batch.mMin[a] ? verts[v].mPos[a] : batch.mMin[a];
                batch.mMax[a] = verts[v].mPos[a] > batch.mMax[a] ? verts[v].mPos[a] : batch.mMax[a];
            }
        }
        for (int a = 0; a < 3; a++)
        {
            batch.mCentre[a] = (batch.mMin[a] + batch.mMax[a]) * 0.5f;
        }
        batch.mRadius = 0.5f * sqrtf((batch.mMax[0] - batch.mMin[0]) * (batch.mMax[0] - batch.mMin[0]) +
                                     (batch.mMax[1] - batch.mMin[1]) * (batch.mMax[1] - batch.mMin[1]) +
                                     (batch.mMax[2] - batch.mMin[2]) * (batch.mMax[2] - batch.mMin[2]));
        if (batch.mMax[2] - batch.mMin[2] > 1.0f)
        {
            verticalBatches++;
        }
        else
        {
            const float area = (batch.mMax[0] - batch.mMin[0]) * (batch.mMax[1] - batch.mMin[1]);
            if (area > sVoidArea)
            {
                sVoidArea = area;
                sVulkanVoidKey = pKey;
            }
        }
        sBatches.push_back(batch);
        sBatchTexture.push_back(pKey);
        sBatchAlpha.push_back(alpha);
        {
            bool water = false;
            for (size_t w = 0; w < sWaterTextures.size(); w++)
            {
                if (sWaterTextures[w] == pKey)
                {
                    water = true;
                    break;
                }
            }
            sBatchWater.push_back(water);
            bool grass = false;
            for (size_t g = 0; g < sGrassTextures.size(); g++)
            {
                if (sGrassTextures[g] == pKey)
                {
                    grass = true;
                    break;
                }
            }
            sBatchGrass.push_back(grass);
            bool road = false;
            for (size_t r = 0; r < sRoadTextures.size(); r++)
            {
                if (sRoadTextures[r] == pKey)
                {
                    road = true;
                    break;
                }
            }
            sBatchRoad.push_back(road);
        }
        sBatchVerts.push_back(verts);
    };
    for (std::map<std::tuple<const void*, bool>, std::vector<Vertex> >::iterator it = sByTexture.begin();
         it != sByTexture.end(); ++it)
    {
        const void* pTileKey = std::get<0>(it->first);
        const bool tileAlpha = std::get<1>(it->first);
        TileSource source = {nullptr, 0, 0};
        if (!loader || !loader(pTileKey, &source) || !source.mPixels || source.mWidth <= 0 ||
            source.mHeight <= 0)
        {
            skipped++;
            continue;
        }
        // A tile that comes out one flat colour is the shape of a texture that never reached the GPU: the top-down view
        // only asks for the tiles it can see from above, so a wall's own tile may arrive as nothing but filler.
        bool flat = true;
        const unsigned int* pPixels = reinterpret_cast<const unsigned int*>(source.mPixels);
        const size_t pixelCount = static_cast<size_t>(source.mWidth) * static_cast<size_t>(source.mHeight);
        for (size_t p = 0; p < pixelCount && flat; p += 7)
        {
            flat = pPixels[p] == pPixels[0];
        }
        if (flat)
        {
            flatTiles++;
        }
        if (tileDebug && debugLines < 40)
        {
            debugLines++;
            fprintf(stderr, "[tiledbg] %p %dx%d flat=%d first=%08x\n", pTileKey, source.mWidth,
                    source.mHeight, flat ? 1 : 0, pPixels[0]);
        }
        if (const char* pTexDump = getenv("REG2_3D_DUMPTEX"))
        {
            static int dumped = 0;
            char path[512];
            snprintf(path, sizeof(path), "%s/tile-%03d-%dx%d-%p.ppm", pTexDump, dumped++, source.mWidth, source.mHeight, pTileKey);
            if (FILE* pFile = fopen(path, "wb"))
            {
                fprintf(pFile, "P6\n%d %d\n255\n", source.mWidth, source.mHeight);
                for (size_t p = 0; p < pixelCount; p++)
                {
                    const unsigned int texel = pPixels[p];
                    const unsigned char rgb[3] = {static_cast<unsigned char>(texel & 0xFFu),
                                                  static_cast<unsigned char>((texel >> 8) & 0xFFu),
                                                  static_cast<unsigned char>((texel >> 16) & 0xFFu)};
                    fwrite(rgb, 1, 3, pFile);
                }
                fclose(pFile);
            }
            // The alpha channel as its own PGM: a tile that samples transparent is a hole in the ground, and a dump
            // without it cannot tell that apart from a missing wall.
            snprintf(path, sizeof(path), "%s/tile-%03d-alpha.pgm", pTexDump, dumped - 1);
            if (FILE* pAlpha = fopen(path, "wb"))
            {
                fprintf(pAlpha, "P5\n%d %d\n255\n", source.mWidth, source.mHeight);
                for (size_t p = 0; p < pixelCount; p++)
                {
                    const unsigned char a = static_cast<unsigned char>((pPixels[p] >> 24) & 0xFFu);
                    fwrite(&a, 1, 1, pAlpha);
                }
                fclose(pAlpha);
            }
        }
        sTileKeys.insert(pTileKey);
        TilesUploaded++;
        sVulkanTileIndex[pTileKey] = static_cast<int>(sVulkanTilePixels.size());
        sVulkanTilePixels.push_back(std::vector<unsigned int>(pPixels, pPixels + pixelCount));
        sVulkanTileWidth.push_back(source.mWidth);
        sVulkanTileHeight.push_back(source.mHeight);
        // Split the tile's triangles by 16-cell area, so each batch's box is local to the piece of the city it
        // covers. A whole triangle at a time: clustered vertex by vertex, a triangle straddling the edge of an area
        // left one corner in each, and from there every following triple in both areas was shifted by a corner and
        // drew triangles nobody built. That is what a hole in the street with a wall's texture smeared across the
        // cell beside it was.
        std::map<int, std::vector<Vertex> > clusters;
        for (size_t v = 0; v + 2 < it->second.size(); v += 3)
        {
            // The triangle's own cell, not its first corner's, so a face on a cell boundary lands with the cell it
            // belongs to.
            float cxPos = 0.0f, cyPos = 0.0f;
            for (int c = 0; c < 3; c++)
            {
                cxPos += it->second[v + c].mPos[0] / 3.0f;
                cyPos += it->second[v + c].mPos[1] / 3.0f;
            }
            const int cx = static_cast<int>(cxPos) >> kClusterShift;
            const int cy = static_cast<int>(cyPos) >> kClusterShift;
            std::vector<Vertex>& out = clusters[(cy << 8) | (cx & 0xFF)];
            out.push_back(it->second[v]);
            out.push_back(it->second[v + 1]);
            out.push_back(it->second[v + 2]);
        }
        for (std::map<int, std::vector<Vertex> >::iterator c = clusters.begin(); c != clusters.end(); ++c)
        {
            if (c->second.empty())
            {
                continue;
            }
            batchOf(pTileKey, tileAlpha, c->second);
        }
        if (tileDebug && debugLines < 40)
        {
            debugLines++;
            fprintf(stderr, "[tiledbg] %p %dx%d flat=%d split into %d areas\n", pTileKey, source.mWidth,
                    source.mHeight, flat ? 1 : 0, static_cast<int>(clusters.size()));
        }
        uploaded++;
    }
    // The CPU copy is only needed until the GPU has it.
    sByTexture.clear();
    sTileUploaded = uploaded;
    sTileUnresolved = skipped;
    sTileFlat = flatTiles;
    fprintf(stderr, "[render3d] tiles: %d uploaded, %d unresolved, %d flat, %d of %d batches are vertical\n",
            uploaded, skipped, flatTiles, verticalBatches, uploaded + skipped);
    sVoidTexture = sVulkanVoidKey ? 1 : 0;
    fprintf(stderr, "[render3d] void paving: %s\n", sVoidTexture ? "a real road tile" : "flat shade, no tile found");
    {
        std::map<const void*, int>::const_iterator voidTile = sVulkanTileIndex.find(sVulkanVoidKey);
        sVoidTileIndex = voidTile == sVulkanTileIndex.end() ? -1 : voidTile->second;
    }
    int vertices = 0;
    for (size_t i = 0; i < sBatches.size(); i++)
    {
        vertices += sBatches[i].mVertexCount;
    }
    sBatchState.assign(sBatches.size(), 0);
    fprintf(stderr, "[render3d] world: %d triangles, %d batches from %d tiles (%d skipped), %d vertices\n",
            sTriangleCount, static_cast<int>(sBatches.size()), TilesUploaded, skipped, vertices);
    if (const char* pBatch = getenv("REG2_3D_BATCHDBG"))
    {
        const int b = atoi(pBatch);
        if (b >= 0 && static_cast<size_t>(b) < sBatches.size())
        {
            const Batch& batch = sBatches[b];
            fprintf(stderr,
                    "[batchdbg] %d: texture %p, tile %ux%u, alpha %d, water %d, grass %d, road %d, %d "
                    "vertices, box (%.1f %.1f %.1f)..(%.1f %.1f %.1f)\n",
                    b, static_cast<const void*>(sBatchTexture[b]), sTileSize[sBatchTexture[b]].mWidth,
                    sTileSize[sBatchTexture[b]].mHeight, static_cast<int>(sBatchAlpha[b]),
                    static_cast<int>(sBatchWater[b]), static_cast<int>(sBatchGrass[b]),
                    static_cast<int>(sBatchRoad[b]), batch.mVertexCount, batch.mMin[0],
                    batch.mMin[1], batch.mMin[2], batch.mMax[0], batch.mMax[1], batch.mMax[2]);
            // The box is what the culling tests; the vertices are what is drawn. Printing both tells a wrong box
            // from a wrong triangle.
            if (static_cast<size_t>(b) < sBatchVerts.size())
            {
                float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
                for (size_t v = 0; v < sBatchVerts[b].size(); v++)
                {
                    const Vertex& vert = sBatchVerts[b][v];
                    for (int a = 0; a < 3; a++)
                    {
                        lo[a] = vert.mPos[a] < lo[a] ? vert.mPos[a] : lo[a];
                        hi[a] = vert.mPos[a] > hi[a] ? vert.mPos[a] : hi[a];
                    }
                }
                fprintf(stderr, "[batchdbg]   actual vertices: (%.1f %.1f %.1f)..(%.1f %.1f %.1f)\n", lo[0], lo[1], lo[2],
                        hi[0], hi[1], hi[2]);
                for (size_t v = 0; v + 2 < sBatchVerts[b].size() && v < 18; v += 3)
                {
                    const Vertex& a = sBatchVerts[b][v];
                    const Vertex& c = sBatchVerts[b][v + 2];
                    fprintf(stderr, "[batchdbg]   tri %.0f: (%.2f %.2f %.2f)..(%.2f %.2f %.2f) uv %.1f %.1f\n", v / 3.0,
                            a.mPos[0], a.mPos[1], a.mPos[2], c.mPos[0], c.mPos[1], c.mPos[2], a.mUv[0], a.mUv[1]);
                }
            }
        }
    }
    {
        // The cut-out batches: the ones whose tile is drawn with holes, and so the only ones the shadow pass has to
        // test alpha on. Their count and the first box say where to look to see the difference.
        int cutouts = 0;
        for (size_t i = 0; i < sBatchAlpha.size(); i++)
        {
            if (sBatchAlpha[i])
            {
                if (cutouts == 0)
                {
                    fprintf(stderr, "[render3d] cut-out batches: first at (%.1f %.1f %.1f)..(%.1f %.1f %.1f)\n",
                            sBatches[i].mMin[0], sBatches[i].mMin[1], sBatches[i].mMin[2], sBatches[i].mMax[0],
                            sBatches[i].mMax[1], sBatches[i].mMax[2]);
                }
                cutouts++;
            }
        }
        fprintf(stderr, "[render3d] cut-out batches: %d\n", cutouts);
    }
    sVulkanGeneration++;
    if (sWaterSurfaceZ > -100.0f)
    {
        EnsureOcean(sWaterSurfaceZ);
    }
    return !sBatches.empty();
}

// REG2_3D_PICK=u,v: which triangle is on that pixel, and what state it is in. The view can only say "a wall is
// missing" or "that surface looks wrong"; this says which batch owns the pixel, its texture, and its UVs, so the
// answer is a fact rather than a guess from a screenshot. u and v are 0..1 across the frame, v from the top.
void PickScreen(float u, float v)
{
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    if (!camera.mValid || sPickTris.empty())
    {
        return;
    }
    const float ndcX = u * 2.0f - 1.0f;
    const float ndcY = 1.0f - v * 2.0f;
    const float tanY = camera.mTanHalfFov;
    const float tanX = tanY * camera.mAspect;
    float dir[3];
    for (int a = 0; a < 3; a++)
    {
        dir[a] = camera.mFwd.mX * (a == 0) + camera.mFwd.mY * (a == 1) + camera.mFwd.mZ * (a == 2) +
                 (camera.mRight.mX * (a == 0) + camera.mRight.mY * (a == 1) + camera.mRight.mZ * (a == 2)) *
                     (ndcX * tanX) +
                 (camera.mUp.mX * (a == 0) + camera.mUp.mY * (a == 1) + camera.mUp.mZ * (a == 2)) * (ndcY * tanY);
    }
    const float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]) + 1e-9f;
    for (int a = 0; a < 3; a++)
    {
        dir[a] /= len;
    }
    const float eye[3] = {camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ};
    fprintf(stderr, "[pick] ray from %.2f %.2f %.2f dir %.3f %.3f %.3f (u %.3f v %.3f)\n", eye[0], eye[1], eye[2],
            dir[0], dir[1], dir[2], u, v);
    int hits = 0;
    float lastT = 0.05f;
    // Nearest first: the closest hit is the one the pixel shows, the next few say what sits behind it. The search
    // needs a lower bound (nothing at or before the previous hit) as well as the upper one it picks the minimum
    // against: with only the upper bound the pass found the same nearest triangle for ever.
    for (int pass = 0; pass < 6; pass++)
    {
        int best = -1;
        float bestT = 1e30f;
        float bestU = 0.0f, bestV = 0.0f;
        for (size_t t = 0; t < sPickTris.size(); t++)
        {
            const RawTriangle& tri = sPickTris[t];
            float e1[3], e2[3];
            for (int a = 0; a < 3; a++)
            {
                e1[a] = tri.mWorld[1][a] - tri.mWorld[0][a];
                e2[a] = tri.mWorld[2][a] - tri.mWorld[0][a];
            }
            // Moller-Trumbore, both sides: a backface in the pick is as much of a finding as a front one.
            const float pv[3] = {dir[1] * e2[2] - dir[2] * e2[1], dir[2] * e2[0] - dir[0] * e2[2],
                                 dir[0] * e2[1] - dir[1] * e2[0]};
            const float det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
            if (det > -1e-7f && det < 1e-7f)
            {
                continue;
            }
            const float inv = 1.0f / det;
            const float tv[3] = {eye[0] - tri.mWorld[0][0], eye[1] - tri.mWorld[0][1], eye[2] - tri.mWorld[0][2]};
            const float bu = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) * inv;
            const float qv[3] = {tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2],
                                 tv[0] * e1[1] - tv[1] * e1[0]};
            const float bv = (dir[0] * qv[0] + dir[1] * qv[1] + dir[2] * qv[2]) * inv;
            const float hitT = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) * inv;
            if (bu < 0.0f || bv < 0.0f || bu + bv > 1.0f || hitT <= lastT || hitT >= bestT)
            {
                continue;
            }
            best = static_cast<int>(t);
            bestT = hitT;
            bestU = bu;
            bestV = bv;
        }
        if (best < 0)
        {
            break;
        }
        const RawTriangle& tri = sPickTris[static_cast<size_t>(best)];
        float e1[3], e2[3];
        for (int a = 0; a < 3; a++)
        {
            e1[a] = tri.mWorld[1][a] - tri.mWorld[0][a];
            e2[a] = tri.mWorld[2][a] - tri.mWorld[0][a];
        }
        const float nx = e1[1] * e2[2] - e1[2] * e2[1];
        const float ny = e1[2] * e2[0] - e1[0] * e2[2];
        const float nz = e1[0] * e2[1] - e1[1] * e2[0];
        const float nlen = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f;
        const float hu = tri.mUv[0][0] + (tri.mUv[1][0] - tri.mUv[0][0]) * bestU +
                         (tri.mUv[2][0] - tri.mUv[0][0]) * bestV;
        const float hv = tri.mUv[0][1] + (tri.mUv[1][1] - tri.mUv[0][1]) * bestU +
                         (tri.mUv[2][1] - tri.mUv[0][1]) * bestV;
        fprintf(stderr,
                "[pick] hit %d tri %d at t %.2f  point %.2f %.2f %.2f  normal %.2f %.2f %.2f  uv %.2f %.2f  "
                "tex %p alpha %d\n",
                hits, best, bestT, eye[0] + dir[0] * bestT, eye[1] + dir[1] * bestT, eye[2] + dir[2] * bestT,
                nx / nlen, ny / nlen, nz / nlen, hu, hv, tri.mTexture, tri.mAlpha ? 1 : 0);
        fprintf(stderr, "[pick]   verts (%.2f %.2f %.2f) (%.2f %.2f %.2f) (%.2f %.2f %.2f)  uv (%.1f %.1f) (%.1f %.1f) (%.1f %.1f)\n",
                tri.mWorld[0][0], tri.mWorld[0][1], tri.mWorld[0][2], tri.mWorld[1][0], tri.mWorld[1][1],
                tri.mWorld[1][2], tri.mWorld[2][0], tri.mWorld[2][1], tri.mWorld[2][2], tri.mUv[0][0], tri.mUv[0][1],
                tri.mUv[1][0], tri.mUv[1][1], tri.mUv[2][0], tri.mUv[2][1]);
        // Which batch owns that triangle and whether it was drawn this frame: a triangle can exist, be on the ray,
        // and still never reach the screen because its batch was dropped or has no texture.
        for (size_t b = 0; b < sBatches.size(); b++)
        {
            const Batch& batch = sBatches[b];
            const float hx = eye[0] + dir[0] * bestT;
            const float hy = eye[1] + dir[1] * bestT;
            const float hz = eye[2] + dir[2] * bestT;
            if (hx < batch.mMin[0] || hx > batch.mMax[0] || hy < batch.mMin[1] || hy > batch.mMax[1] ||
                hz < batch.mMin[2] || hz > batch.mMax[2])
            {
                continue;
            }
            fprintf(stderr, "[pick]   batch %d of %d: state %d, texture %p (%s), tile %ux%u, alphaTest %d, box (%.0f %.0f %.0f)..(%.0f %.0f %.0f)\n",
                    static_cast<int>(b), static_cast<int>(sBatches.size()),
                    b < sBatchState.size() ? static_cast<int>(sBatchState[b]) : -1,
                    static_cast<const void*>(sBatchTexture[b]),
                    sTileKeys.find(sBatchTexture[b]) == sTileKeys.end() ? "NOT UPLOADED" : "uploaded",
                    // sBatchAlpha is what the draw passes as uAlphaTest; a batch with it set discards texels.
                    
                    sTileSize[sBatchTexture[b]].mWidth, sTileSize[sBatchTexture[b]].mHeight,
                    b < sBatchAlpha.size() ? static_cast<int>(sBatchAlpha[b]) : -1, batch.mMin[0], batch.mMin[1],
                    batch.mMin[2], batch.mMax[0], batch.mMax[1], batch.mMax[2]);
        }
        for (int c = 0; c < 3; c++)
        {
            for (int a = 0; a < 3; a++)
            {
                sPickMarker[c][a] = tri.mWorld[c][a];
            }
        }
        sPickMarkerSet = true;
        // The owner batch, from the vertex data itself: a triangle can be on the ray and still never reach the
        // screen, and the batch is what says why.
        {
            const float hx = eye[0] + dir[0] * bestT;
            const float hy = eye[1] + dir[1] * bestT;
            const float hz = eye[2] + dir[2] * bestT;
            int bestBatch = -1;
            size_t bestVertex = 0;
            float bestDist = 1e9f;
            for (size_t b = 0; b < sBatchVerts.size(); b++)
            {
                for (size_t v = 0; v < sBatchVerts[b].size(); v++)
                {
                    const Vertex& vt = sBatchVerts[b][v];
                    if (fabsf(vt.mPos[2] - hz) > 0.05f)
                    {
                        continue;
                    }
                    const float d = fabsf(vt.mPos[0] - hx) + fabsf(vt.mPos[1] - hy);
                    if (d < bestDist)
                    {
                        bestDist = d;
                        bestBatch = static_cast<int>(b);
                        bestVertex = v;
                    }
                }
            }
            if (bestBatch >= 0)
            {
                const std::vector<Vertex>& bv = sBatchVerts[static_cast<size_t>(bestBatch)];
                const size_t base = bestVertex - (bestVertex % 3);
                fprintf(stderr,
                        "[pick]   owner batch %d: state %d, alphaTest %d, %d vertices, nearest vertex %.2f %.2f %.2f, "
                        "triple start %d\n",
                        bestBatch, bestBatch < static_cast<int>(sBatchState.size()) ? sBatchState[bestBatch] : -1,
                        bestBatch < static_cast<int>(sBatchAlpha.size()) ? sBatchAlpha[bestBatch] : -1,
                        static_cast<int>(bv.size()), bv[bestVertex].mPos[0], bv[bestVertex].mPos[1],
                        bv[bestVertex].mPos[2], static_cast<int>(base));
                for (size_t v = base; v < base + 3 && v < bv.size(); v++)
                {
                    fprintf(stderr, "[pick]     v %d: %.2f %.2f %.2f uv %.2f %.2f\n", static_cast<int>(v), bv[v].mPos[0],
                            bv[v].mPos[1], bv[v].mPos[2], bv[v].mUv[0], bv[v].mUv[1]);
                }
            }
        }
        {
            // The same cell's corners as they ended up in the batches: the lid is either there or it is not, and this
            // is the number that says which.
            int nearCell = 0;
            for (size_t b = 0; b < sBatchVerts.size(); b++)
            {
                for (size_t v = 0; v < sBatchVerts[b].size(); v++)
                {
                    const Vertex& vt = sBatchVerts[b][v];
                    if (fabsf(vt.mPos[0] - floorf(eye[0] + dir[0] * bestT)) < 2.0f &&
                        fabsf(vt.mPos[1] - floorf(eye[1] + dir[1] * bestT)) < 2.0f &&
                        fabsf(vt.mPos[2] - 2.0f) < 0.05f)
                    {
                        nearCell++;
                    }
                }
            }
            fprintf(stderr, "[pick]   vertices within 2 cells of the hit at z 2.0: %d\n", nearCell);
        }
        hits++;
        // The next pass looks for what is BEHIND this hit.
        lastT = bestT * 1.001f + 0.0005f;
    }
    if (hits == 0)
    {
        // Nothing was drawn there: walk the same ray through the solid grid and name the first cell the player would
        // walk into. A cell that is solid and not drawn is the "wall with collision and no texture" report itself.
        int reported = 0;
        for (float t = 0.1f; t < 60.0f && reported < 6; t += 0.05f)
        {
            const float px = eye[0] + dir[0] * t;
            const float py = eye[1] + dir[1] * t;
            const float pz = eye[2] + dir[2] * t;
            const int cx = static_cast<int>(floorf(px));
            const int cy = static_cast<int>(floorf(py));
            const int level = static_cast<int>(floorf(pz));
            if (cx < 0 || cy < 0 || cx > 255 || cy > 255 || level < 0 || level > 7)
            {
                continue;
            }
            const size_t cell = (static_cast<size_t>(level) * 256u + static_cast<size_t>(cy)) * 256u +
                                static_cast<size_t>(cx);
            if (!sSolidBits.empty() && (sSolidBits[cell >> 3] & (1u << (cell & 7))))
            {
                const bool hole = !sHoleBits.empty() && (sHoleBits[cell >> 3] & (1u << (cell & 7)));
                fprintf(stderr, "[pick] solid and empty at cell %d,%d level %d (t %.2f)%s\n", cx, cy, level, t,
                        hole ? ", a known hole" : "");
                reported++;
            }
        }
        if (reported == 0)
        {
            fprintf(stderr, "[pick] no captured triangle and no solid cell on that ray\n");
        }
    }
}

// The same ray as PickScreen, but quiet and reusable: the overlay asks it every frame about the reticle, and a report
// from the running game needs a face named — cell, level, tile number, whether the tile is a cut-out — rather than a
// description of a colour on a screenshot.
bool PickAt(float u, float v, PickResult* pOut)
{
    if (!pOut)
    {
        return false;
    }
    *pOut = PickResult();
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    if (!camera.mValid || sPickTris.empty())
    {
        return false;
    }
    const float ndcX = u * 2.0f - 1.0f;
    const float ndcY = 1.0f - v * 2.0f;
    const float tanY = camera.mTanHalfFov;
    const float tanX = tanY * camera.mAspect;
    float dir[3];
    for (int a = 0; a < 3; a++)
    {
        dir[a] = camera.mFwd.mX * (a == 0) + camera.mFwd.mY * (a == 1) + camera.mFwd.mZ * (a == 2) +
                 (camera.mRight.mX * (a == 0) + camera.mRight.mY * (a == 1) + camera.mRight.mZ * (a == 2)) *
                     (ndcX * tanX) +
                 (camera.mUp.mX * (a == 0) + camera.mUp.mY * (a == 1) + camera.mUp.mZ * (a == 2)) * (ndcY * tanY);
    }
    const float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]) + 1e-9f;
    for (int a = 0; a < 3; a++)
    {
        dir[a] /= len;
    }
    const float eye[3] = {camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ};
    float bestT = 1e30f;
    const RawTriangle* pBest = NULL;
    for (size_t t = 0; t < sPickTris.size(); t++)
    {
        const RawTriangle& tri = sPickTris[t];
        float e1[3], e2[3];
        for (int a = 0; a < 3; a++)
        {
            e1[a] = tri.mWorld[1][a] - tri.mWorld[0][a];
            e2[a] = tri.mWorld[2][a] - tri.mWorld[0][a];
        }
        const float pv[3] = {dir[1] * e2[2] - dir[2] * e2[1], dir[2] * e2[0] - dir[0] * e2[2],
                             dir[0] * e2[1] - dir[1] * e2[0]};
        const float det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
        if (det > -1e-7f && det < 1e-7f)
        {
            continue;
        }
        const float inv = 1.0f / det;
        const float tv[3] = {eye[0] - tri.mWorld[0][0], eye[1] - tri.mWorld[0][1], eye[2] - tri.mWorld[0][2]};
        const float bu = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) * inv;
        const float qv[3] = {tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2],
                             tv[0] * e1[1] - tv[1] * e1[0]};
        const float bv = (dir[0] * qv[0] + dir[1] * qv[1] + dir[2] * qv[2]) * inv;
        const float hitT = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) * inv;
        if (bu < 0.0f || bv < 0.0f || bu + bv > 1.0f || hitT <= 0.05f || hitT >= bestT)
        {
            continue;
        }
        bestT = hitT;
        pBest = &tri;
    }
    if (!pBest)
    {
        return false;
    }
    float e1[3], e2[3];
    for (int a = 0; a < 3; a++)
    {
        e1[a] = pBest->mWorld[1][a] - pBest->mWorld[0][a];
        e2[a] = pBest->mWorld[2][a] - pBest->mWorld[0][a];
    }
    const float nx = e1[1] * e2[2] - e1[2] * e2[1];
    const float ny = e1[2] * e2[0] - e1[0] * e2[2];
    const float nz = e1[0] * e2[1] - e1[1] * e2[0];
    const float nlen = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f;
    pOut->mHit = true;
    for (int a = 0; a < 3; a++)
    {
        pOut->mPoint[a] = eye[a] + dir[a] * bestT;
    }
    pOut->mNormal[0] = nx / nlen;
    pOut->mNormal[1] = ny / nlen;
    pOut->mNormal[2] = nz / nlen;
    pOut->mTexture = pBest->mTexture;
    std::map<const void*, bool>::const_iterator holes = sTileHasHoles.find(pBest->mTexture);
    pOut->mAlpha = pBest->mAlpha && holes != sTileHasHoles.end() && holes->second;
    std::map<const void*, int>::const_iterator number = sTileNumber.find(pBest->mTexture);
    pOut->mTileNumber = number == sTileNumber.end() ? 0 : number->second;
    return true;
}

// The level's water cells in blocks of four (a bit each, 64x64): the frame asks this instead of the batches, because
// a batch holds every triangle of one texture - its box spans the whole map and no view test can ever drop it.
std::vector<unsigned char> sWaterBits;
// The blocks (x, y) that hold water, so the question walks only those.
std::vector<unsigned short> sWaterBlocks;

void SetWaterBits(const unsigned char* pBits, size_t size)
{
    sWaterBits.assign(pBits, pBits + size);
    sWaterBlocks.clear();
    for (int by = 0; by < 64; by++)
    {
        for (int bx = 0; bx < 64; bx++)
        {
            const int index = by * 64 + bx;
            if (index / 8 < static_cast<int>(sWaterBits.size()) && (sWaterBits[index / 8] >> (index % 8)) & 1)
            {
                sWaterBlocks.push_back(static_cast<unsigned short>(by * 64 + bx));
            }
        }
    }
}

// Whether any water cell is inside the view: the water's mirror is a whole second scene - measured at a third of the
// frame - and the water shader only samples it where water is drawn. A block is dropped only when all eight corners
// of its box lie beyond one plane of the view, the same conservative test the batch culling uses, so a water surface
// at the edge of the screen keeps its mirror.
bool WaterInView()
{
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    if (!camera.mValid || sWaterBlocks.empty())
    {
        return true;
    }
    const float waterZ = sWaterSurfaceZ;
    if (waterZ < -100.0f)
    {
        return false;
    }
    const float tanX = camera.mTanHalfFov * camera.mAspect;
    const float tanY = camera.mTanHalfFov;
    static const float kMargin = 0.08f;
    // The world is drawn with fog to 220 cells: water past that is not on the screen whatever the frustum says.
    static const float kReach = 220.0f;
    for (size_t i = 0; i < sWaterBlocks.size(); i++)
    {
        const int bx = sWaterBlocks[i] & 63;
        const int by = sWaterBlocks[i] >> 6;
        const float x0 = static_cast<float>(bx * 4), y0 = static_cast<float>(by * 4);
        float nearest = -1e30f, rightmost = -1e30f, leftmost = -1e30f, topmost = -1e30f, bottommost = -1e30f;
        float closest = 1e30f;
        for (int corner = 0; corner < 8; corner++)
        {
            const float px = (corner & 1) ? x0 + 4.0f : x0;
            const float py = (corner & 2) ? y0 + 4.0f : y0;
            const float pz = (corner & 4) ? waterZ + 1.0f : waterZ - 1.0f;
            const float rx = px - camera.mEye.mX;
            const float ry = py - camera.mEye.mY;
            const float rz = pz - camera.mEye.mZ;
            const float dt = rx * rx + ry * ry + rz * rz;
            closest = dt < closest ? dt : closest;
            const float forward = rx * camera.mFwd.mX + ry * camera.mFwd.mY + rz * camera.mFwd.mZ;
            const float side = rx * camera.mRight.mX + ry * camera.mRight.mY + rz * camera.mRight.mZ;
            const float above = rx * camera.mUp.mX + ry * camera.mUp.mY + rz * camera.mUp.mZ;
            nearest = forward > nearest ? forward : nearest;
            rightmost = forward * tanX - side > rightmost ? forward * tanX - side : rightmost;
            leftmost = forward * tanX + side > leftmost ? forward * tanX + side : leftmost;
            topmost = forward * tanY - above > topmost ? forward * tanY - above : topmost;
            bottommost = forward * tanY + above > bottommost ? forward * tanY + above : bottommost;
        }
        if (nearest < -1.0f || rightmost < -kMargin || leftmost < -kMargin || topmost < -kMargin ||
            bottommost < -kMargin || closest > kReach * kReach)
        {
            continue;
        }
        return true;
    }
    return false;
}

unsigned int VulkanGeneration()
{
    return sVulkanGeneration;
}

int VulkanBatchCount()
{
    if (sBatchVerts.size() != sBatches.size())
    {
        return 0;
    }
    return static_cast<int>(sBatches.size());
}

bool VulkanBatchAt(int index, VulkanBatch* pOut)
{
    if (!pOut || index < 0 || static_cast<size_t>(index) >= sBatches.size() ||
        static_cast<size_t>(index) >= sBatchVerts.size())
    {
        return false;
    }
    const Batch& batch = sBatches[static_cast<size_t>(index)];
    const std::vector<Vertex>& verts = sBatchVerts[static_cast<size_t>(index)];
    pOut->mVertices = verts.empty() ? nullptr : reinterpret_cast<const VulkanVertex*>(&verts[0]);
    pOut->mVertexCount = batch.mVertexCount;
    std::map<const void*, int>::const_iterator tile = sVulkanTileIndex.find(sBatchTexture[static_cast<size_t>(index)]);
    pOut->mTexture = tile == sVulkanTileIndex.end() ? -1 : tile->second;
    pOut->mAlpha = sBatchAlpha[static_cast<size_t>(index)];
    pOut->mWater = sBatchWater[static_cast<size_t>(index)];
    pOut->mFlat = false;
    memcpy(pOut->mMin, batch.mMin, sizeof(float) * 3);
    memcpy(pOut->mMax, batch.mMax, sizeof(float) * 3);
    memcpy(pOut->mCentre, batch.mCentre, sizeof(float) * 3);
    pOut->mRadius = batch.mRadius;
    return true;
}

int VulkanTileCount()
{
    return static_cast<int>(sVulkanTilePixels.size());
}

bool VulkanTileAt(int index, VulkanTile* pOut)
{
    if (!pOut || index < 0 || static_cast<size_t>(index) >= sVulkanTilePixels.size())
    {
        return false;
    }
    pOut->mPixels = &sVulkanTilePixels[static_cast<size_t>(index)][0];
    pOut->mWidth = sVulkanTileWidth[static_cast<size_t>(index)];
    pOut->mHeight = sVulkanTileHeight[static_cast<size_t>(index)];
    return true;
}

bool VulkanGround(VulkanBatch* pOut)
{
    if (!pOut || sVulkanGround.empty())
    {
        return false;
    }
    memset(pOut, 0, sizeof(VulkanBatch));
    pOut->mVertices = &sVulkanGround[0];
    pOut->mVertexCount = static_cast<int>(sVulkanGround.size());
    pOut->mTexture = sVoidTileIndex;
    pOut->mFlat = sVoidTileIndex < 0 || sVoidTexture == 0;
    return true;
}

bool VulkanOcean(VulkanBatch* pOut)
{
    if (!pOut || sVulkanOcean.empty())
    {
        return false;
    }
    int waterTile = -1;
    for (size_t i = 0; i < sBatchWater.size() && i < sBatchTexture.size(); i++)
    {
        if (!sBatchWater[i])
        {
            continue;
        }
        std::map<const void*, int>::const_iterator tile = sVulkanTileIndex.find(sBatchTexture[i]);
        if (tile != sVulkanTileIndex.end())
        {
            waterTile = tile->second;
            break;
        }
    }
    if (waterTile < 0)
    {
        return false;
    }
    memset(pOut, 0, sizeof(VulkanBatch));
    pOut->mVertices = &sVulkanOcean[0];
    pOut->mVertexCount = static_cast<int>(sVulkanOcean.size());
    pOut->mTexture = waterTile;
    pOut->mWater = true;
    return true;
}
} // namespace PortWorld3D
