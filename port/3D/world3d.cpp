#include "world3d.hpp"
#include "frame_loop.hpp"
#include "packed_vertex.hpp"
#include "worldmap3d.hpp"

#include "cull3d.hpp"

#include "reg2_shaders_text.hpp"
// reG2-3D: the shader core both views share (lighting, water, fog)
#include "scene_shader.hpp"
#include <SDL3/SDL.h>

#include "world3d_capture.hpp"

#include "options3d.hpp"
#include "texture_astc.hpp"
#include "tile_relief.hpp"
#include "shader_common.hpp"
#include "tex_rgba.hpp"

#include "pass3d.hpp"
#include "device_tier.hpp"
#include "lighting3d.hpp"

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): NEON SIGNS — the baked world's lit tile faces. gta2gl does not see
// port/include (where lights.hpp's types live), so the one entry point is declared here.
namespace PortLights
{
void NeonTileTriangle(const void* pTexture, const float world[3][3]);
void ResetNeonTiles();
bool IsNeonTile(const void* pTexture);
unsigned long long NeonTilesSum();
}

#if defined(__linux__)
#include <malloc.h>
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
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

// Turn 1215: a Vertex as OpenGL holds the level: 24 bytes in place of 36. The normal in ten bits an axis (a wall's and a
// floor's are exact, a slope's within a twentieth of a degree), the tile's coordinates in halves, which hold every n/64.
struct PackedVertex
{
    float mPos[3];
    unsigned int mNrm;
    unsigned short mUv[2];
    float mShade;
};

std::vector<PackedVertex> Packed(const std::vector<Vertex>& vertices)
{
    std::vector<PackedVertex> out(vertices.size());
    for (size_t v = 0; v < vertices.size(); v++)
    {
        const Vertex& from = vertices[v];
        memcpy(out[v].mPos, from.mPos, sizeof(out[v].mPos));
        out[v].mNrm = PortPacked::Normal(from.mNrm);
        out[v].mUv[0] = PortPacked::Half(from.mUv[0]);
        out[v].mUv[1] = PortPacked::Half(from.mUv[1]);
        out[v].mShade = from.mShade;
    }
    return out;
}

struct RawTriangle
{
    const void* mTexture;
    float mWorld[3][3];
    float mUv[3][2];
    float mShade; // the game's face shade for this draw (0..1), -1 when the bake rebuilt the face itself
    bool mAlpha;  // the game draws this tile with a cut-out (its transparent pixels are holes)
    bool mBake;   // the bake rebuilt this face itself; the game's renderer never drew it
    bool mOneSided = false; // the other side of this face is a face of its own (DedupeCapturedFrom, EndCapture)
};

struct Batch
{
    // Turn 382: the first vertex of the batch in the level's one packed VBO (sPackedVbo). Every batch used to carry a
    // VBO of its own, so every draw bound a buffer and set four attribute pointers again.
    int mFirst;
    int mVertexCount;
    // The room the batch has at mFirst (a changed batch is written over itself while it fits), its area of
    // the map with the bake bit (ClusterKey), and a sum of its vertices: one that comes out the same is left alone.
    int mCapacity;
    int mCluster;
    unsigned long long mSum;
    bool mAlpha;
    bool mBake;  // only faces the bake added (turn 612)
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
// Turn 786: the pick list after the bake, compact: cell coordinates and tile texels as 16-bit fixed point (world
// * 64 = 1/64 cell, uv * 256 = 1/256 tile texel) and the flags in one byte. RawTriangle is 80 bytes and a level has
// ~358 000 of them (28.6 MB held for the level — the MAP picture reads them too, turn 778); this record is 40 bytes
// (14.3 MB). PickAt, PickScreen and MapTriangleAt decode one record at a time.
struct PickTriangle
{
    const void* mTexture;
    short mWorld[9];
    short mUv[6];
    unsigned char mFlags; // 1 alpha, 2 bake, 4 oneSided
    unsigned char mCluster; // ClusterCell of the triangle as it was captured (the rounding above may cross an edge)
};
std::vector<PickTriangle> sPickFast;

// One batch per tile and per area of the map: a batch that spans the whole level has a box the size of the map, so
// the camera test can never reject it and the sun's pass draws every wall of the city. Small boxes are what make
// the culling (and the shadow pass) worth anything.
// Turn 773: 4 900 draws a frame (1 900 world batches + 3 000 model draws) is what a phone driver spends its frame
// on, not the pixels: the Android build batches the world 64 cells a cluster (four times fewer batches, a box
// still small enough to cull the far half). To the power of two: the desktop keeps 32 cells, REG2_3D_CLUSTER=<cells>
// sets the area anywhere.
int ClusterShiftOf()
{
    static const int sShift = [] {
        int cells = 32;
        const char* pSwitch = getenv("REG2_3D_CLUSTER");
        if (pSwitch && *pSwitch)
        {
            const int value = atoi(pSwitch);
            if (value >= 4)
            {
                cells = value;
            }
        }
        int shift = 2;
        while ((1 << shift) < cells && shift < 7)
        {
            shift++;
        }
        return shift;
    }();
    return sShift;
}

// The area a triangle is batched with, (y << 8) | x in areas. By the triangle's own middle, not its first corner, so a
// face on a cell boundary lands with the cell it belongs to.
int ClusterCell(const float a[3], const float b[3], const float c[3])
{
    const float x = a[0] / 3.0f + b[0] / 3.0f + c[0] / 3.0f;
    const float y = a[1] / 3.0f + b[1] / 3.0f + c[1] / 3.0f;
    const int shift = ClusterShiftOf();
    return ((static_cast<int>(y) >> shift) << 8) | ((static_cast<int>(x) >> shift) & 0xFF);
}

short PickFixed(float v, float scale)
{
    const float x = v * scale;
    return static_cast<short>(x < -32760.0f ? -32760.0f
                            : (x > 32760.0f ? 32760.0f
                            : (x < 0.0f ? x - 0.5f : x + 0.5f)));
}

void DecodePickTriangle(const PickTriangle& p, RawTriangle* pOut)
{
    pOut->mTexture = p.mTexture;
    for (int i = 0; i < 9; i++)
    {
        pOut->mWorld[i / 3][i % 3] = static_cast<float>(p.mWorld[i]) * (1.0f / 64.0f);
    }
    for (int i = 0; i < 6; i++)
    {
        pOut->mUv[i / 2][i % 2] = static_cast<float>(p.mUv[i]) * (1.0f / 256.0f);
    }
    pOut->mShade = 1.0f;
    pOut->mAlpha = (p.mFlags & 1) != 0;
    pOut->mBake = (p.mFlags & 2) != 0;
    pOut->mOneSided = (p.mFlags & 4) != 0;
}

void CompactPickTris()
{
    sPickFast.reserve(sPickFast.size() + sPickTris.size());
    for (size_t i = 0; i < sPickTris.size(); i++)
    {
        const RawTriangle& t = sPickTris[i];
        PickTriangle c;
        c.mTexture = t.mTexture;
        for (int k = 0; k < 9; k++)
        {
            c.mWorld[k] = PickFixed(t.mWorld[k / 3][k % 3], 64.0f);
        }
        for (int k = 0; k < 6; k++)
        {
            c.mUv[k] = PickFixed(t.mUv[k / 2][k % 2], 256.0f);
        }
        c.mFlags = static_cast<unsigned char>((t.mAlpha ? 1 : 0) | (t.mBake ? 2 : 0) | (t.mOneSided ? 4 : 0));
        const int cluster = ClusterCell(t.mWorld[0], t.mWorld[1], t.mWorld[2]);
        c.mCluster = static_cast<unsigned char>(((cluster >> 8) << 4) | (cluster & 15));
        sPickFast.push_back(c);
    }
    // The bake's copy is the 28.6 MB; release its capacity, not only its size.
    std::vector<RawTriangle>().swap(sPickTris);
}
// The triangle the last pick landed on, drawn as a marker: a pick that says "this triangle is on that pixel" is only
// worth anything if the triangle can be seen to be there.
bool sPickMarkerSet = false;
// A copy of every batch's vertices, so a pick can name the batch a triangle belongs to instead of guessing from its
// bounding box. 26 MB, and only a run that asks for a pick pays it.
std::vector<std::vector<Vertex> > sBatchVerts;
// Whether the CPU copies of the level's vertices and tile pixels are kept for the Vulkan world pass. Turn 353: read
// from the RENDERER option (port/3D/options3d.cpp) — kept on a desktop with the Vulkan backend even while OPENGL
// is selected, so switching to VULKAN in the menu needs no level reload; REG2_3D_VULKAN=0 (a phone in OPENGL, a
// build without the Vulkan backend) keeps the GL path's behaviour and frees them once the VBOs hold the geometry.
bool VulkanRetainOn()
{
    return PortOptions3D::VulkanRetain();
}
// The Vulkan world pass (docs-3d/VULKAN-3D.md, V1): the CPU copy of the level's vertices (shared with the pick path)
// and the tile pixels (VulkanRetainOn).
bool sVulkanData;
// Turn 797: the Vulkan world pass uploads the CPU copies once — the vertex buffer and the tile textures are on the
// GPU from then on — so the copies (sBatchVerts 36 MB, the tile pixels 24 MB and their relief maps 15 MB) are
// dropped after that upload (MarkVulkanUploaded). The metadata stays (the batches' bounds and counts in sBatches, the
// tiles' sizes in sVulkanTileWidth/Height), which is what the per-frame batch list and draws read. If the Vulkan
// cache is dropped again (a new bake, an error) the flag goes with it and VulkanWorldReady turns false, so
// BakeWorld bakes the level again — the same re-bake the RENDERER switch runs.
bool sVulkanUploaded;
unsigned int sVulkanUploadedGeneration;
std::map<const void*, int> sVulkanTileIndex;
std::vector<std::vector<unsigned int> > sVulkanTilePixels;
std::vector<int> sVulkanTileWidth;
std::vector<int> sVulkanTileHeight;
std::vector<std::vector<unsigned int> > sVulkanTileBumpPixels;
std::vector<int> sVulkanTileBumpWidth;
std::vector<int> sVulkanTileBumpHeight;
// Turn 831: the tiles' specular maps, beside the relief maps (same dimensions, kPaddedSize).
std::vector<std::vector<unsigned int> > sVulkanTileSpecPixels;
std::vector<int> sVulkanTileSpecWidth;
std::vector<int> sVulkanTileSpecHeight;
std::vector<VulkanVertex> sVulkanGround;
std::vector<VulkanVertex> sVulkanOcean;
// Bumped at the end of every bake: the Vulkan world pass caches its GPU copy of the batches against it.
unsigned int sVulkanGeneration;
unsigned int sVulkanTileGeneration;  // and that of the tiles against this one: a new bake of the level keeps them
const void* sVulkanVoidKey;
// The water tile the open sea shows: the one on most of the level's water. Others have a line along one side.
const void* sOceanKey;
int sVoidTileIndex = -1;
float sPickMarker[3][3];
std::map<std::tuple<const void*, bool>, std::vector<Vertex> > sByTexture;  // on the CPU, until Build
// One flag per triangle of sByTexture, in the same order: whether the bake added that face (turn 612).
std::map<std::tuple<const void*, bool>, std::vector<unsigned char> > sTriBake;
struct TileArt
{
    GLuint mGl;
    GLuint mBump;  // its relief map, 0 when it has none
    GLuint mSpec;  // turn 831: its specular map, 0 when it has none
    int mVulkan;   // its index in the Vulkan tile list, -1 when that is not kept
};
std::map<const void*, TileArt> sArt;                     // every tile of the set, by its own texture
// What faces with changing art were captured with (an animated tile's base, a door) -> all that art, the one shown now
// last.
std::map<const void*, std::vector<const void*> > sShown;
unsigned int sTileArtVersion;                            // goes up when a face shows other art
unsigned int sShadowVersion;
std::map<const void*, GLuint> sTextures;                 // a batch's texture -> the GL texture it shows now
std::map<const void*, GLuint> sBumpTextures;             // a batch's texture -> the relief map of that one
std::map<const void*, GLuint> sSpecTextures;             // turn 831: a batch's texture -> its specular map
GLuint sFlatBumpTex;                                     // 1x1 flat normal bound when a tile has no relief
GLuint sFlatSpecTex;                                     // 1x1 matte specular map (no spec, low gloss) for the same
GLuint sBumpSampler;
std::map<const void*, PortTileRelief::Result> sTileRelief;  // padded albedo + relief, until Build uploads them
std::map<const void*, TileSource> sTileSize;             // texture index -> its pixels' size
std::map<const void*, bool> sTileHasHoles;               // texture index -> some pixel is transparent
std::vector<Batch> sBatches;                     // one range of sPackedVbo per texture area, in map order
GLuint sPackedVbo;                               // the level's vertices in one buffer (turn 382)
// The buffer's size, the end of what is used of it and the ranges patches gave up before that end, in
// vertices; the Vulkan buffer has the same places. sVulkanPatches: what the Vulkan one still has to be told.
struct PackedRange
{
    int mFirst;
    int mCount;
};
int sPackedCapacity;
int sPackedEnd;
std::vector<PackedRange> sPackedFree;
struct PackedPatch
{
    int mFirst;
    std::vector<Vertex> mVertices;
};
std::vector<PackedPatch> sVulkanPatches;
unsigned int sVulkanPatchVersion;
std::vector<const void*> sBatchTexture;
std::vector<bool> sBatchAlpha;
std::vector<bool> sBatchBake;  // the batch is bake-added geometry only (turn 612)
// Turn 869: each batch's GL textures, resolved once per map change instead of a std::map lookup per batch per pass.
// The colour pass did three lookups a batch (albedo, relief, specular) and each of the two shadow passes one — a few
// thousand pointer-chasing tree walks a frame over a map of a thousand tiles.
std::vector<GLuint> sBatchGl;
std::vector<GLuint> sBatchBump;
std::vector<GLuint> sBatchSpec;
bool sBatchGlDirty = true;
// Textures the bake flagged as water, and the per-batch answer to "is this one of them".
std::vector<const void*> sWaterTextures;
// Turn 299: the sampler the world pass draws its tiles with — the top-down view's own filter choice
// (PortPass3D::TileTextureFilter, gl_texture_filter: the ENHANCED preset is anisotropic): linear magnification, or
// nearest for PIXELATED. Mips and anisotropy come with every choice, because the 3D view looks far down the streets,
// where a tile without them shimmers. The 3D used NEAREST magnification before, which kept the pixel art blocky
// where the 2D frame blurs it (measured on a grazing wall: the 3D 1.43x the 2D's brightness, 1.05 with the same
// filter the 2D uses). REPEAT wrapping because the sea ring's UVs run past one tile; a tile's own UVs stay inside it.
GLuint sTileSampler;
int sTileSamplerFilter = -1;

void ResolveBatchTextures()
{
    if (!sBatchGlDirty)
    {
        return;
    }
    sBatchGlDirty = false;
    const size_t n = sBatches.size();
    sBatchGl.assign(n, 0);
    sBatchBump.assign(n, 0);
    sBatchSpec.assign(n, 0);
    for (size_t i = 0; i < n && i < sBatchTexture.size(); i++)
    {
        const void* pKey = sBatchTexture[i];
        const std::map<const void*, GLuint>::const_iterator tile = sTextures.find(pKey);
        if (tile != sTextures.end())
        {
            sBatchGl[i] = tile->second;
        }
        const std::map<const void*, GLuint>::const_iterator bump = sBumpTextures.find(pKey);
        if (bump != sBumpTextures.end())
        {
            sBatchBump[i] = bump->second;
        }
        const std::map<const void*, GLuint>::const_iterator spec = sSpecTextures.find(pKey);
        if (spec != sSpecTextures.end())
        {
            sBatchSpec[i] = spec->second;
        }
    }
}

void EnsureTileSampler(const GLFuncs& gl)
{
    const int filter = PortPass3D::TileTextureFilter();
    if (sTileSampler && sTileSamplerFilter == filter)
    {
        return;
    }
    if (sTileSampler)
    {
        gl.glDeleteSamplers(1, &sTileSampler);
        sTileSampler = 0;
    }
    if (sBumpSampler)
    {
        gl.glDeleteSamplers(1, &sBumpSampler);
        sBumpSampler = 0;
    }
    gl.glGenSamplers(1, &sTileSampler);
    gl.glGenSamplers(1, &sBumpSampler);
    const bool nearest = filter == 3;
    gl.glSamplerParameteri(sTileSampler, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    gl.glSamplerParameteri(sTileSampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glSamplerParameteri(sTileSampler, GL_TEXTURE_WRAP_S, GL_REPEAT);
    gl.glSamplerParameteri(sTileSampler, GL_TEXTURE_WRAP_T, GL_REPEAT);
    // Turn 543: the relief maps are sampled clamped. The tile art keeps REPEAT for the sea ring's UVs past one
    // tile, but a relief map's border is the tile's own edge and must not wrap round to the opposite side.
    gl.glSamplerParameteri(sBumpSampler, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    gl.glSamplerParameteri(sBumpSampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glSamplerParameteri(sBumpSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glSamplerParameteri(sBumpSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    const float anisotropy = PortMipTexture::MaxAnisotropy(gl);
    if (anisotropy > 1.0f)
    {
        gl.glSamplerParameterf(sTileSampler, 0x84FE, anisotropy);
        gl.glSamplerParameterf(sBumpSampler, 0x84FE, anisotropy);
    }
    sTileSamplerFilter = filter;
}

void EnsureFlatBumpTexture(const GLFuncs& gl)
{
    if (!sFlatBumpTex)
    {
        const unsigned int flat = 128u | (128u << 8) | (255u << 16) | (128u << 24);
        gl.glGenTextures(1, &sFlatBumpTex);
        gl.glBindTexture(GL_TEXTURE_2D, sFlatBumpTex);
        gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &flat);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (!sFlatSpecTex)
    {
        // Turn 831: the matte specular map (no specular strength, low gloss, no sky reflection) for every tile
        // without one of its own — a water tile (SceneWater sets its own highlight) or art the relief builder skipped.
        const unsigned int spec = 0u | (40u << 8) | (0u << 16) | (255u << 24);
        gl.glGenTextures(1, &sFlatSpecTex);
        gl.glBindTexture(GL_TEXTURE_2D, sFlatSpecTex);
        gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &spec);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
}

// The same for grass: the tile set's own `grass_dirt_floor` tiles, which get the grass shader.
std::vector<const void*> sGrassTextures;
// And the carriageway: the lids of the cells the map marks with traffic arrows, which get the damp sheen.
std::vector<const void*> sRoadTextures;
// Turn 624: the tile set's `road_junction_special` textures (a junction's painted edge, stop lines, a zebra
// crossing) — carriageway art the arrow-lid list misses; the relief exemption keeps both.
std::vector<const void*> sRoadJunctionTextures;
std::vector<bool> sBatchWater;
std::vector<bool> sBatchGrass;
std::vector<bool> sBatchRoad;
bool sCapturing;
bool sReady;
bool sFailed;
int sTileUploaded, sTileUnresolved, sTileFlat;
int sFrameDrawn, sFrameDropped, sShadowDrawn, sShadowDropped;
float sFrameMs, sShadowMs;
// The debug view's own program (one colour, positions through the camera's projection) and its line list.
PortShader::Program sDebugProgram;
PortPass3D::LightUniforms sDebugLight;
GLint sDebugColour;
GLuint sDebugVbo[3];
GLuint sDebugVao[3];
int sDebugVerts[3];
int sDebugBuilt;  // 0 not yet, 1 done: the cells only change on a re-bake
int sDebugMode;   // 0 cells with no geometry, 1 every batch by its state
// Each batch's last frame: 0 unknown, 1 drawn, 2 dropped by the view, 3 no texture.
std::vector<unsigned char> sBatchState;

// Turn 871: the culling hierarchy. The level's batches grouped by the 32-cell cell their centres fall in (the grid
// the bake clustered by): a cluster's box is the union of its batches' boxes, so a pass tests a few dozen cluster
// boxes first and only the batches of the clusters it could see. sClusterBatches holds the batch indices grouped by
// cluster (sClusters[c].mFirst .. mFirst + mCount).
struct Cluster
{
    float mMin[3];
    float mMax[3];
    float mCentre[3];
    float mRadius; // half the box's diagonal
    int mFirst;
    int mCount;
};
std::vector<Cluster> sClusters;
std::vector<int> sClusterBatches;
std::vector<unsigned short> sBatchCluster;
int sClusterGridShift = 5;

// Turn 871: the occluders of the screen-space occlusion test: the map's solid mass (the bake's mass bits: a flat
// block with every storey below it solid — a building body, not a deck over open air), greedy-meshed into boxes once
// per bake. A box's side is capped at 8 cells so its far depth stays local to its silhouette.
struct Occluder
{
    float mMin[3];
    float mMax[3];
    float mCentre[3];
    float mRadius;
};
std::vector<Occluder> sOccluders;
bool sOccludersBuilt;
// A bit per cell per level (256x256x8), from the bake (SetMassBits).
std::vector<unsigned char> sMassBits;

// Draws of neighbouring ranges of the packed buffer under one state, joined into one draw: the batches lie in
// the buffer in the loop's own order, so the triangles and their order are the ones the single draws had (the Vulkan
// list joins them the same way, vk3d.cpp appendDraw). Flush before any state change and at the end.
// REG2_3D_NOMERGE=1 draws every batch by itself, for a comparison.
struct DrawRun
{
    const GLFuncs& mGl;
    int mCalls = 0;
    const bool mSingle; // read per pass, so the test API's "env" switches it between two frames
    // Turn 1215: what the culling left between the ranges broke a run into some four draws, each of them a call into the
    // driver: a phone's processor pays for the calls, not for the triangles. All ranges under one state go in one.
    static std::vector<GLint> sFirst;
    static std::vector<GLsizei> sCount;

    explicit DrawRun(const GLFuncs& gl)
        : mGl(gl), mSingle(getenv("REG2_3D_NOMERGE") != nullptr && atoi(getenv("REG2_3D_NOMERGE")) != 0)
    {
        sFirst.clear();
        sCount.clear();
    }
    void Flush()
    {
        const size_t ranges = sFirst.size();
        if (ranges > 1 && mGl.glMultiDrawArrays)
        {
            mGl.glMultiDrawArrays(GL_TRIANGLES, sFirst.data(), sCount.data(), static_cast<GLsizei>(ranges));
            mCalls++;
        }
        else
        {
            for (size_t i = 0; i < ranges; i++)
            {
                mGl.glDrawArrays(GL_TRIANGLES, sFirst[i], sCount[i]);
                mCalls++;
            }
        }
        sFirst.clear();
        sCount.clear();
    }
    void Add(const Batch& batch)
    {
        if (mSingle)
        {
            Flush();
        }
        if (!sFirst.empty() && sFirst.back() + sCount.back() == batch.mFirst)
        {
            sCount.back() += batch.mVertexCount;
            return;
        }
        sFirst.push_back(batch.mFirst);
        sCount.push_back(batch.mVertexCount);
    }
};
std::vector<GLint> DrawRun::sFirst;
std::vector<GLsizei> DrawRun::sCount;

// REG2_3D_CULLAUDIT: the level's vertices kept on the CPU for CullAudit, empty otherwise.
std::vector<Vertex> sAuditVertices;

// The per-view cull state: the view it was built for, the cluster visibility and the occlusion grid (PortCull3D).
// Built by EnsureViewCull once per view (the camera changes: a new frame, the reflection's mirror camera).
PortCull3D::View sCullView;
bool sCullViewValid;
std::vector<unsigned char> sBatchSeen;     // DepthFirst: 1 = in this view, 2 = and its depth is drawn already
std::vector<unsigned char> sClusterView;   // 1 = the cluster's box is in the view
std::vector<unsigned char> sClusterShadow; // 1 = the cluster's box is in the shadow pass's reach (one pass)
// Last view cull's numbers (REG2_3D_STATS line, REG2_3D_CULLDBG).
int sCullClustersVisible;
int sCullOccluders;
double sCullMs;
int sOccludedBatches;

PortShader::Program sProgram;
PortPass3D::LightUniforms sLight;
// The depth-only pair the shadow passes draw with (see kDepthVS/kDepthFS).
PortShader::Program sDepthProgram;
PortPass3D::LightUniforms sDepthLight;
GLint uDepthShadowPass, uDepthAlphaTest;
GLuint sVao;
GLuint sGroundVbo;
GLuint sGroundVao;
int sGroundCount;
// The sea beyond the level's edge: one flat water ring at the level's water height, so the void where the border
// wall used to stand reads as open water to the horizon.
GLuint sOceanVbo;
GLuint sOceanVao;
int sOceanCount;
float sOceanBuiltZ = -2000.0f;
// The tile the empty cells are paved with: the game has no art for them, so the widest road/courtyard tile of the
// level stands in. Zero when the bake found none, and then the plane falls back to a flat shade.
GLuint sVoidTexture;
const GLFuncs* sGl; // the last function table seen, so Reset can free the GPU objects of a bake
GLint uFlat, uFlatColour, uShadowPass, uAlphaTest, uShadowView, uLampShadowView, uWater, uCutView, uPosView, uTime, uGrass;
GLint uWaterSpecMap;
GLint uTileNrm;
// Turn 831: the tile specular map (unit 13) and the environment cube map (unit 14) — GL world pass only.
GLint uTileSpec;
GLint uEnvCube;
GLint uBumpStrength;
GLint uBumpView;
GLint uParallax;
GLint uReflectionTex;
GLint uReflectionOn;
// Turn 597: the plane this frame's mirror was taken across — a puddle reflects only where it lies in it.
GLint uMirrorZ;
GLint uScreenSize;
GLint uReflectionClipOn;
GLint uReflectionClipZ;
// The baked ambient occlusion volumes (SceneOcclusion in port/3D/shader/lighting.glsl), the top-down view's.
GLint uAoSides;
GLint uAoUp;
GLint uAoGrid;
GLint uAo;
// The game's face-shade groups (SceneFaceShade in lighting.glsl): the top-down view's own face colours.
GLint uFaceShadeA;
GLint uFaceShadeB;
int sTriangleCount;
int TilesUploaded;

// The batch VAO's attributes, pointed at the packed buffer once: a draw then binds sVao and issues one
// glDrawArrays per batch with its first vertex, none of the per-batch buffer binds and four attribute pointers the
// shadow passes, the mirror and the world pass used to pay for every batch (turn 382).
void SetupBatchVao(const GLFuncs& gl)
{
    if (!sVao || !sPackedVbo)
    {
        return;
    }
    gl.glBindVertexArray(sVao);
    gl.glBindBuffer(GL_ARRAY_BUFFER, sPackedVbo);
    const GLsizei stride = static_cast<GLsizei>(sizeof(PackedVertex));
    gl.glEnableVertexAttribArray(0);
    gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(0));
    gl.glEnableVertexAttribArray(1);
    gl.glVertexAttribPointer(1, 4, GL_INT_2_10_10_10_REV, GL_TRUE, stride, reinterpret_cast<const void*>(offsetof(PackedVertex, mNrm)));
    gl.glEnableVertexAttribArray(2);
    gl.glVertexAttribPointer(2, 2, GL_HALF_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(PackedVertex, mUv)));
    gl.glEnableVertexAttribArray(3);
    gl.glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(PackedVertex, mShade)));
    gl.glBindVertexArray(0);
}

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

const char* const kAttributes[4] = {"aPos", "aNrm", "aUv", "aShade"};

const std::string kVS = std::string(
    "in vec3 aPos;\n"
    "in vec3 aNrm;\n"
    "in vec2 aUv;\n"
    "in float aShade;\n"
    "out vec3 vNrm;\n"
    "out vec3 vWorld;\n"
    "out vec2 vUv;\n"
    "out float vShade;\n"
    "uniform float uShadowPass;\n"
    "uniform float uGrass;\n"
    "#define REG2_GRASS 1\n"
    "CAMERA_GLSL"
    "LIGHT_GLSL") + PortShaderText::kWorldVertMain;

// The depth passes (the sun's/moon's box and every lamp tile) cast silhouettes only: a vertex stage that projects and
// a fragment stage that writes the tile's alpha test and nothing else. The old path ran the full world shader in
// those passes — 64 dynamic lights, the water, the reflection, the PCF sampling — with an early return in the fragment
// stage; as a depth-only pair this is a fraction of the work, and it keeps the derivative-based facet normal out of a
// pass that has nothing to shade. The GPU wedged in these passes (amdgpu ring gfx timeout, abort in Mesa).
const char* kDepthVS = PortShaderText::kWorldDepthVert;

const char* kDepthFS = PortShaderText::kWorldDepthFrag;

const std::string kFS = std::string(
    // Turn 767: the GL world program is the one GL 3D program that binds the baked AO volumes (units 10/11 in Draw),
    // so the ambient GI's sky visibility reads `uAoUp.g` here as the Vulkan world program does (REG2_VK_AO there);
    // the models and sprites keep the 0.85 fallback, like the Vulkan model program.
    std::string("#define REG2_GL_WORLD 1\n")
    // Turn 831: the world program is the one that samples the tile specular map and the environment cube map (the
    // shared water in the core uses the cube too when this is defined); models, sprites and the top-down view do
    // not, so they keep the analytic sky reflection. Turn 859: the two are separate switches —
    // REG2_3D_ENVCUBE=0 drops the cube reflection (the water falls back to the analytic sky) and REG2_3D_TILESPEC=0
    // drops the per-tile specular map (the luminance fallback, fixed shininess 24), for an A/B of either.
    + (getenv("REG2_3D_ENVCUBE") && !atoi(getenv("REG2_3D_ENVCUBE")) ? "" : "#define REG2_GL_ENV_CUBE 1\n")
    + (getenv("REG2_3D_TILESPEC") && !atoi(getenv("REG2_3D_TILESPEC")) ? "" : "#define REG2_GL_TILE_SPEC 1\n")
    + std::string(
    "in vec3 vNrm;\n"
    "in vec3 vWorld;\n"
    "in vec2 vUv;\n"
    "in float vShade;\n"
    "uniform float uReflectionClipOn;\n"
    "uniform float uReflectionClipZ;\n"
    "uniform sampler2D uTile;\n"
    "uniform sampler2D uTileNrm;\n"
    "uniform sampler2D uTileSpec;\n"
    "uniform samplerCube uEnvCube;\n"
    "uniform float uBumpStrength;\n"
    "uniform float uBumpView;\n"
    "uniform float uParallax;\n"
    "uniform float uFlat;\n"
    "uniform vec3 uFlatColour;\n"
    "uniform float uShadowPass;\n"
    "uniform float uAlphaTest;\n"
    "uniform float uWater;\n"
    "uniform float uGrass;\n"
    "#define REG2_GRASS 1\n"
    "uniform float uCutView;\n"
    "uniform float uPosView;\n"
    "uniform float uTime;\n"
    "uniform float uMirrorZ;\n"
    "uniform float uShadowView;\n"
    "uniform float uLampShadowView;\n"
    "out vec4 oColour;\n"
    "LIGHTING_GLSL")) + PortShaderText::kWorldFragMain;

std::string WithIncludes(const std::string& body)
{
    std::string out(body);
    const size_t camera = out.find("CAMERA_GLSL");
    if (camera != std::string::npos)
    {
        out.replace(camera, strlen("CAMERA_GLSL"), PortPass3D::CameraGlsl());
    }
    const size_t light = out.find("LIGHT_GLSL");
    if (light != std::string::npos)
    {
        out.replace(light, strlen("LIGHT_GLSL"), PortShader::kLightGlsl);
    }
    const size_t lighting = out.find("LIGHTING_GLSL");
    if (lighting != std::string::npos)
    {
        out.replace(lighting, strlen("LIGHTING_GLSL"), PortPass3D::LightingGlsl());
    }
    // The lighting block carries the SCENE_CORE marker: the shared surface lighting both views run.
    return PortScene::WithCore(out, true);
}

bool EnsureProgram(const GLFuncs& gl)
{
    if (sReady)
    {
        return true;
    }
    if (sFailed)
    {
        return false;
    }
    sVulkanData = VulkanRetainOn();
    sVulkanGround.clear();
    const std::string vs = WithIncludes(kVS);
    const std::string fs = WithIncludes(kFS);
    const char* pVersion = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
    const bool es = pVersion && strncmp(pVersion, "OpenGL ES", 9) == 0;
    sProgram = PortShader::BuildWithAttributes(gl, es, vs.c_str(), fs.c_str(), "render3d/world", kAttributes, 4);
    if (!sProgram.mOk)
    {
        sFailed = true;
        return false;
    }
    PortPass3D::LookUpLight(gl, sProgram, &sLight);
    {
        // The shadow passes' own program. Same attribute slots (aPos, aNrm, aUv) so the batch VAO serves both; the
        // normal only says which of two faces back to back looks at the light (FaceHidden).
        const std::string dvs = WithIncludes(kDepthVS);
        const std::string dfs = WithIncludes(kDepthFS);
        sDepthProgram =
            PortShader::BuildWithAttributes(gl, es, dvs.c_str(), dfs.c_str(), "render3d/world depth", kAttributes, 4);
        if (sDepthProgram.mOk)
        {
            PortPass3D::LookUpLight(gl, sDepthProgram, &sDepthLight);
            uDepthShadowPass = PortShader::Uniform(gl, sDepthProgram, "uShadowPass");
            uDepthAlphaTest = PortShader::Uniform(gl, sDepthProgram, "uAlphaTest");
        }
        else
        {
            // No depth program: the shadow passes fall back to the full shader (its early return), as before.
            sDepthProgram.mOk = false;
        }
    }
    uFlat = PortShader::Uniform(gl, sProgram, "uFlat");
    uShadowView = PortShader::Uniform(gl, sProgram, "uShadowView");
    uLampShadowView = PortShader::Uniform(gl, sProgram, "uLampShadowView");
    uFlatColour = PortShader::Uniform(gl, sProgram, "uFlatColour");
    uShadowPass = PortShader::Uniform(gl, sProgram, "uShadowPass");
    uAlphaTest = PortShader::Uniform(gl, sProgram, "uAlphaTest");
    uWater = PortShader::Uniform(gl, sProgram, "uWater");
    uCutView = PortShader::Uniform(gl, sProgram, "uCutView");
    uPosView = PortShader::Uniform(gl, sProgram, "uPosView");
    uTime = PortShader::Uniform(gl, sProgram, "uTime");
    uGrass = PortShader::Uniform(gl, sProgram, "uGrass");
    uWaterSpecMap = PortShader::Uniform(gl, sProgram, "uWaterSpecMap");
    uReflectionTex = PortShader::Uniform(gl, sProgram, "uReflectionTex");
    uReflectionOn = PortShader::Uniform(gl, sProgram, "uReflectionOn");
    uMirrorZ = PortShader::Uniform(gl, sProgram, "uMirrorZ");
    uScreenSize = PortShader::Uniform(gl, sProgram, "uScreenSize");
    uReflectionClipOn = PortShader::Uniform(gl, sProgram, "uReflectionClipOn");
    uReflectionClipZ = PortShader::Uniform(gl, sProgram, "uReflectionClipZ");
    uAoSides = PortShader::Uniform(gl, sProgram, "uAoSides");
    uAoUp = PortShader::Uniform(gl, sProgram, "uAoUp");
    uAoGrid = PortShader::Uniform(gl, sProgram, "uAoGrid");
    uAo = PortShader::Uniform(gl, sProgram, "uAo");
    uFaceShadeA = PortShader::Uniform(gl, sProgram, "uFaceShadeA");
    uFaceShadeB = PortShader::Uniform(gl, sProgram, "uFaceShadeB");
    uTileNrm = PortShader::Uniform(gl, sProgram, "uTileNrm");
    uTileSpec = PortShader::Uniform(gl, sProgram, "uTileSpec");
    uEnvCube = PortShader::Uniform(gl, sProgram, "uEnvCube");
    uBumpStrength = PortShader::Uniform(gl, sProgram, "uBumpStrength");
    uBumpView = PortShader::Uniform(gl, sProgram, "uBumpView");
    uParallax = PortShader::Uniform(gl, sProgram, "uParallax");
    gl.glGenBuffers(1, &sGroundVbo);
    gl.glGenVertexArrays(1, &sGroundVao);
    gl.glGenVertexArrays(1, &sVao);
    sReady = true;
    return true;
}

void BuildGround(const GLFuncs& gl)
{
    // The fallback floor: one quad per cell that is solid, produced no geometry at all, and whose lid the map paints
    // (the bake's floor bits), at that level's own height and with one tile per cell.
    //
    // It used to be one 256x256 plane per level. That put a plane above the street as well: an open courtyard had a
    // fake ceiling at every level above it, textured by one tile stretched over the whole city, which read as a wall
    // with no texture at all. A cell of open air is not a hole — the sky belongs there.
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
    if (!ground.empty())
    {
        fprintf(stderr, "[render3d] fallback floor: %d hole cells\n", static_cast<int>(ground.size() / 6));
    }
    gl.glBindBuffer(GL_ARRAY_BUFFER, sGroundVbo);
    gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(ground.size() * sizeof(Vertex)), ground.data(),
                    GL_STATIC_DRAW);
    sGroundCount = static_cast<int>(ground.size());
    if (sVulkanData)
    {
        sVulkanGround.resize(ground.size());
        for (size_t v = 0; v < ground.size(); v++)
        {
            memcpy(&sVulkanGround[v].mPos[0], ground[v].mPos, sizeof(float) * 9);
        }
    }
    // Its own array object, set up once: the draw used to inherit whatever array the game's renderer had left bound,
    // where our attributes are not enabled, and the quad never reached the screen at all.
    gl.glBindVertexArray(sGroundVao);
    gl.glBindBuffer(GL_ARRAY_BUFFER, sGroundVbo);
    const GLsizei stride = static_cast<GLsizei>(sizeof(Vertex));
    gl.glEnableVertexAttribArray(0);
    gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(0));
    gl.glEnableVertexAttribArray(1);
    gl.glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(sizeof(float) * 3));
    gl.glEnableVertexAttribArray(2);
    gl.glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(sizeof(float) * 6));
    gl.glEnableVertexAttribArray(3);
    gl.glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(sizeof(float) * 8));
    gl.glBindVertexArray(0);
}

} // namespace

// Builds (or rebuilds, after a level change) the sea ring at height z: the four rectangles around the 256x256
// level, reaching 600 cells out so the fog takes the edge into the horizon. Tiles repeat every four cells.
static void EnsureOcean(const GLFuncs& gl, float z)
{
    if (sOceanVao && sOceanBuiltZ == z)
    {
        return;
    }
    if (!sOceanVao)
    {
        gl.glGenVertexArrays(1, &sOceanVao);
        gl.glGenBuffers(1, &sOceanVbo);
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
    if (sVulkanData)
    {
        sVulkanOcean.resize(verts.size());
        for (size_t v = 0; v < verts.size(); v++)
        {
            memcpy(&sVulkanOcean[v].mPos[0], verts[v].mPos, sizeof(float) * 9);
        }
    }
    gl.glBindBuffer(GL_ARRAY_BUFFER, sOceanVbo);
    gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(Vertex)), &verts[0], GL_DYNAMIC_DRAW);
    sOceanCount = static_cast<int>(verts.size());
    gl.glBindVertexArray(sOceanVao);
    gl.glBindBuffer(GL_ARRAY_BUFFER, sOceanVbo);
    const GLsizei stride = static_cast<GLsizei>(sizeof(Vertex));
    gl.glEnableVertexAttribArray(0);
    gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(0));
    gl.glEnableVertexAttribArray(1);
    gl.glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(sizeof(float) * 3));
    gl.glEnableVertexAttribArray(2);
    gl.glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(sizeof(float) * 6));
    gl.glEnableVertexAttribArray(3);
    gl.glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(sizeof(float) * 8));
    gl.glBindVertexArray(0);
    sOceanBuiltZ = z;
}

// The lit sign tiles' triangles as they were captured, with the cell and its place in the bake's walk. The
// signs' lights are merged in that order, so after a patch of the level they are merged again from this list.
struct NeonTriangle
{
    const void* mTexture;
    float mWorld[3][3];
    int mOrder;
    int mCell; // y * 256 + x
};
static std::vector<NeonTriangle> sNeonTris;
static int sCaptureOrder;
static int sCaptureCell;

void SetCaptureCell(int order, int x, int y)
{
    sCaptureOrder = order;
    sCaptureCell = y * 256 + x;
}

void BeginCapture()
{
    sCaptured.clear();
    sPickTris.clear();
    sGapRanges.clear();
    memset(sDrawnBoundary, 0, sizeof(sDrawnBoundary));
    sNeonTris.clear();
    sCapturing = true;
}

void BeginPatchCapture(const unsigned char* pCells)
{
    sCaptured.clear();
    sPickTris.clear();
    std::erase_if(sNeonTris, [pCells](const NeonTriangle& t) { return pCells[t.mCell] != 0; });
    sCapturing = true;
}

void MergeNeonTiles()
{
    std::stable_sort(sNeonTris.begin(), sNeonTris.end(),
                     [](const NeonTriangle& a, const NeonTriangle& b) { return a.mOrder < b.mOrder; });
    PortLights::ResetNeonTiles();
    for (const NeonTriangle& t : sNeonTris)
    {
        PortLights::NeonTileTriangle(t.mTexture, t.mWorld);
    }
}

void ContinueCapture()
{
    sCapturing = true;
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

void AddRoadJunctionTexture(const void* pTexture)
{
    if (!pTexture)
    {
        return;
    }
    for (size_t i = 0; i < sRoadJunctionTextures.size(); i++)
    {
        if (sRoadJunctionTextures[i] == pTexture)
        {
            return;
        }
    }
    sRoadJunctionTextures.push_back(pTexture);
}

int RoadJunctionTextureCount()
{
    return static_cast<int>(sRoadJunctionTextures.size());
}

int GrassLayers()
{
    const char* pOff = getenv("REG2_3D_NOGRASS"); // read a frame at a time: the test API switches it
    if ((pOff && *pOff && *pOff != '0') || PortPass3D::TopDownFrame() || !PortLighting::Modern() || PortShader::LowProfile())
    {
        return 0;
    }
    if (const char* pLayers = getenv("REG2_3D_GRASSLAYERS"))
    {
        return std::clamp(atoi(pLayers), 0, 8);
    }
    if (PortDeviceTier::Relief()) // the frames run slow: the lawn is the first thing that can go
    {
        return 0;
    }
#if defined(__ANDROID__)
    const int lowest = PortDeviceTier::kUltra;
#else
    const int lowest = PortDeviceTier::kHigh;
#endif
    const int tier = PortDeviceTier::Current();
    return tier < 0 ? 4 : (tier < lowest ? 0 : (tier >= PortDeviceTier::kUltra ? 3 : 2)); // turn 1213: HIGH took 3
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

// Turn 624: the carriageway's own tile textures — the lids of the cells the map marks with traffic arrows (the
// list the wet sheen reads) plus the tile set's road-junction textures (a yellow edge, stop lines, a zebra
// crossing). Their relief is off by default: the painted lane lines are flat paint, not a raised ridge that
// shades one side of itself dark under the sun.
bool IsRoadTexture(const void* pTexture)
{
    for (size_t i = 0; i < sRoadTextures.size(); i++)
    {
        if (sRoadTextures[i] == pTexture)
        {
            return true;
        }
    }
    for (size_t i = 0; i < sRoadJunctionTextures.size(); i++)
    {
        if (sRoadJunctionTextures[i] == pTexture)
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

void SetMassBits(const unsigned char* pBits, size_t size)
{
    sMassBits.assign(pBits, pBits + size);
    sOccludersBuilt = false;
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
    stats.mTiles = static_cast<int>(sTextures.size());
    stats.mTileUploaded = sTileUploaded;
    stats.mTileUnresolved = sTileUnresolved;
    stats.mTileFlat = sTileFlat;
    stats.mHoles = sHoleCount;
    stats.mUntexturedBatches = 0;
    for (size_t i = 0; i < sBatches.size(); i++)
    {
        if (sTextures.find(sBatchTexture[i]) == sTextures.end())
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
// 1 when they face the same way, -1 when they stand back to back, 0 when they do not overlap.
int CoplanarOverlap(const RawTriangle& a, const RawTriangle& b)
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
            return 0;
        }
        n[0] /= len;
        n[1] /= len;
        n[2] /= len;
    }
    const float facing = na[0] * nb[0] + na[1] * nb[1] + na[2] * nb[2];
    if (fabsf(facing) < 0.9995f)
    {
        return 0;
    }
    const float ox = b.mWorld[0][0] - a.mWorld[0][0], oy = b.mWorld[0][1] - a.mWorld[0][1],
                oz = b.mWorld[0][2] - a.mWorld[0][2];
    if (fabsf(na[0] * ox + na[1] * oy + na[2] * oz) > 0.01f)
    {
        return 0;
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
                return 0;
            }
        }
    }
    return facing > 0.0f ? 1 : -1;
}

bool TriangleNormal(const RawTriangle& t, float n[3])
{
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
        return false;
    }
    n[0] /= nl;
    n[1] /= nl;
    n[2] /= nl;
    return true;
}

void OffsetTriangle(RawTriangle& t, const float n[3], float d)
{
    for (int c = 0; c < 3; c++)
    {
        for (int a = 0; a < 3; a++)
        {
            t.mWorld[c][a] += n[a] * d;
        }
    }
}

// How far a face comes out along its own normal, so that it does not z-fight with what the next block has on the same
// plane: a face of a two-sided wall lies before the back of the neighbour's wall, and one that looks into its own
// block from the cell's edge also before the neighbour's face, as the game draws the block nearer to the viewer last.
float SideOffset(const RawTriangle& t, const float n[3], int cellX, int cellY)
{
    const float kSideOffset = 0.004f;
    const float centre[2] = {static_cast<float>(cellX) + 0.5f, static_cast<float>(cellY) + 0.5f};
    for (int a = 0; a < 2; a++)
    {
        if (fabsf(n[a]) > 0.99f && n[a] * (t.mWorld[0][a] - centre[a]) < -0.49f)
        {
            return 2.0f * kSideOffset;
        }
    }
    return t.mOneSided ? kSideOffset : 0.0f;
}

// The cell side an upright face without holes stands on and the way it looks (-1: none), and how much of that side it
// covers, 1 being all.
int CellSide(const RawTriangle& t, float* pArea)
{
    float n[3];
    if (t.mAlpha || !TriangleNormal(t, n))
    {
        return -1;
    }
    const int axis = fabsf(n[0]) > fabsf(n[1]) ? 0 : 1;
    const int across = 1 - axis;
    const float *a = t.mWorld[0], *b = t.mWorld[1], *c = t.mWorld[2];
    const int plane = static_cast<int>(lroundf(a[axis]));
    if (fabsf(n[axis]) < 0.99f || fabsf(a[axis] - static_cast<float>(plane)) > 0.02f)
    {
        return -1;
    }
    *pArea = 0.5f * fabsf((b[across] - a[across]) * (c[2] - a[2]) - (c[across] - a[across]) * (b[2] - a[2]));
    const int along = static_cast<int>((a[across] + b[across] + c[across]) / 3.0f);
    const int level = static_cast<int>((a[2] + b[2] + c[2]) / 3.0f);
    return (((level * 257 + plane) * 256 + along) * 2 + axis) * 2 + (n[axis] > 0.0f ? 1 : 0);
}

// How much of every cell side such faces cover.
std::unordered_map<int, float> CoveredSides()
{
    std::unordered_map<int, float> covered;
    float area = 0.0f;
    for (const RawTriangle& t : sCaptured)
    {
        const int side = CellSide(t, &area);
        if (side >= 0)
        {
            covered[side] += area;
        }
    }
    return covered;
}
} // namespace

void EndCapture()
{
    sCapturing = false;
    // Two blocks with a wall each on the side between them: back to back like the two of one block, so each is drawn for
    // its own side only. Both must cover all of it: through a gap in one, the back of the other is to be seen.
    std::unordered_map<int, float> covered = CoveredSides();
    float area = 0.0f;
    for (size_t i = 0; i < sCaptured.size(); i++)
    {
        const int side = CellSide(sCaptured[i], &area);
        if (side >= 0 && covered[side] > 0.99f && covered[side ^ 1] > 0.99f)
        {
            sCaptured[i].mOneSided = true;
            if (i < sPickTris.size())
            {
                sPickTris[i].mOneSided = true;
            }
        }
    }
}

int DedupeCapturedFrom(int from, int cellX, int cellY)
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
    std::vector<unsigned char> drop(sCaptured.size() - first, 0);
    for (size_t i = first; i < sCaptured.size(); i++)
    {
        if (drop[i - first])
        {
            continue;
        }
        for (size_t j = i + 1; j < sCaptured.size(); j++)
        {
            const int overlap = drop[j - first] ? 0 : CoplanarOverlap(sCaptured[i], sCaptured[j]);
            // Back to back, the two are the map's own two-sided wall (block_face::flat on a side word): RenderFlatBlock
            // draws the opposite word's art on the same plane from the other camera pass, each word with its own side
            // table and its own flip/rotation mode. Both are real faces — the 2D view shows each from its own side (the
            // bil church rose window, 42,101..102 lvl 3-4: left word mode 0 outside, right word modes 4/5/1/0 inside) —
            // so both are kept, and each is drawn for its own side only. Never pick "the more readable" one: the map's
            // mode bits are the truth, a tile rotated into a larger mural (four quadrants of two cells) is meant to be
            // rotated.
            if (overlap < 0)
            {
                sCaptured[i].mOneSided = true;
                sCaptured[j].mOneSided = true;
            }
            // Same facing: the face was drawn twice on one side; the first draw is kept.
            else if (overlap > 0 && sCaptured[j].mTexture == sCaptured[i].mTexture &&
                     sCaptured[j].mAlpha == sCaptured[i].mAlpha)
            {
                drop[j - first] = 1;
            }
        }
    }
    size_t keep = first;
    for (size_t i = first; i < sCaptured.size(); i++)
    {
        if (drop[i - first] != 0)
        {
            continue;
        }
        float n[3];
        if (TriangleNormal(sCaptured[i], n))
        {
            OffsetTriangle(sCaptured[i], n, SideOffset(sCaptured[i], n, cellX, cellY));
        }
        if (keep != i)
        {
            sCaptured[keep] = sCaptured[i];
        }
        if (i < sPickTris.size())
        {
            sPickTris[keep] = sCaptured[i]; // as it is drawn: where, and seen from which side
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

// The art the faces of a texture can show, the one shown now last: its own, but for an animated tile or a door.
std::vector<const void*> ArtOf(const void* pKey)
{
    const auto shown = sShown.find(pKey);
    return shown == sShown.end() ? std::vector<const void*>(1, pKey) : shown->second;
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
        if (loader && loader(ArtOf(textureIdx).back(), &source) && source.mWidth > 0 && source.mHeight > 0)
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

// The shade that sends a face the bake rebuilt to its normal (world3d_capture.hpp): below every group code.
const float kBakeShadeFromNormal = -100.0f;

void KeyCaptured(int from, const void* pTexture, const void* pKey)
{
    for (size_t i = static_cast<size_t>(from); i < sCaptured.size(); i++)
    {
        if (sCaptured[i].mTexture == pTexture)
        {
            sCaptured[i].mTexture = pKey;
        }
    }
}

bool ShowTile(const void* pKey, const void* pTexture)
{
    std::vector<const void*>& shown = sShown[pKey];
    if (!shown.empty() && shown.back() == pTexture)
    {
        return false;
    }
    std::erase(shown, pTexture);
    shown.push_back(pTexture);
    const auto art = sArt.find(pTexture);
    if (art != sArt.end() && sTextures.count(pKey))
    {
        sTextures[pKey] = art->second.mGl;
        sBumpTextures[pKey] = art->second.mBump;
        sSpecTextures[pKey] = art->second.mSpec;
        sBatchGlDirty = true;
        sVulkanTileIndex[pKey] = art->second.mVulkan;
        sTileArtVersion++;
    }
    return true;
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
    triangle.mShade = shade;
    memcpy(triangle.mWorld, world, sizeof(triangle.mWorld));
    memcpy(triangle.mUv, uv, sizeof(triangle.mUv));
    // A lit sign tile: a coloured light at the face, one per sign (PortLights merges its faces). Every triangle of the
    // bake is the world's own, the game's drawn ones and the bake's rebuilt ones alike.
    // Here only listed; MergeNeonTiles makes the lights when the capture is complete.
    if (PortLights::IsNeonTile(pTexture))
    {
        NeonTriangle neon;
        neon.mTexture = pTexture;
        memcpy(neon.mWorld, world, sizeof(neon.mWorld));
        neon.mOrder = sCaptureOrder;
        neon.mCell = sCaptureCell;
        sNeonTris.push_back(neon);
    }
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
const void* sNumberTexture[1024]; // the other way round, for every number: some share a texture
}

void RegisterTileNumber(const void* pTexture, int tileNumber)
{
    if (!pTexture || tileNumber < 0)
    {
        return;
    }
    sNumberTexture[tileNumber] = pTexture;
    std::map<const void*, int>::iterator it = sTileNumber.find(pTexture);
    if (it == sTileNumber.end() || tileNumber < it->second)
    {
        sTileNumber[pTexture] = tileNumber;
    }
}

bool TileHasHoles(int tileNumber)
{
    const std::map<const void*, bool>::const_iterator it = sTileHasHoles.find(sNumberTexture[tileNumber]);
    return it == sTileHasHoles.end() || it->second;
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

void Reset(bool sameLevel)
{
    sTriangleCount = 0;
    sCaptured.clear();
    sPickTris.clear();
    sPickFast.clear();
    sVulkanPatches.clear();
    sByTexture.clear();
    sBatches.clear();
    sBatchState.clear();
    // Turn 871: the culling hierarchy belongs to the batches: rebuilt with them.
    sClusters.clear();
    sClusterBatches.clear();
    sBatchCluster.clear();
    sClusterView.clear();
    sClusterShadow.clear();
    sCullViewValid = false;
    sDebugBuilt = 0;
    for (int i = 0; i < 3; i++)
    {
        sDebugVerts[i] = 0;
    }
    sBatchTexture.clear();
    sBatchAlpha.clear();
    sBatchBake.clear();
    sBatchWater.clear();
    sBatchGrass.clear();
    sBatchRoad.clear();
    sBatchVerts.clear();
    // The rest stays good for the same level, unless Vulkan was chosen since: it has no copies of the tiles yet.
    if (sameLevel && (sVulkanData || !VulkanRetainOn()))
    {
        return;
    }
    sTileNumber.clear();
    // The next level's tiles come to lie at the same addresses: one that took a road tile's place lost its relief.
    sRoadTextures.clear();
    sRoadJunctionTextures.clear();
    sGrassTextures.clear();
    // The GPU objects of the previous bake go with it: a level change bakes again, and without this each map change
    // left thousands of VBOs and textures behind until the driver gave up on the next bake.
    if (sGl)
    {
        if (sPackedVbo)
        {
            sGl->glDeleteBuffers(1, &sPackedVbo);
            sPackedVbo = 0;
        }
        for (const auto& [pTexture, art] : sArt)
        {
            const GLuint names[3] = {art.mGl, art.mBump, art.mSpec};
            sGl->glDeleteTextures(3, names);
        }
        if (sFlatBumpTex)
        {
            sGl->glDeleteTextures(1, &sFlatBumpTex);
            sFlatBumpTex = 0;
        }
        if (sFlatSpecTex)
        {
            sGl->glDeleteTextures(1, &sFlatSpecTex);
            sFlatSpecTex = 0;
        }
    }
    sArt.clear();
    sShown.clear();
    sTextures.clear();
    sBumpTextures.clear();
    sSpecTextures.clear();
    sBatchGlDirty = true;
    sTileRelief.clear();
    sTileSize.clear();
    sVulkanTileIndex.clear();
    sVulkanTilePixels.clear();
    sVulkanTileWidth.clear();
    sVulkanTileHeight.clear();
    sVulkanTileBumpPixels.clear();
    sVulkanTileBumpWidth.clear();
    sVulkanTileBumpHeight.clear();
    sVulkanTileSpecPixels.clear();
    sVulkanTileSpecWidth.clear();
    sVulkanTileSpecHeight.clear();
    sVulkanTileGeneration++;
    sVulkanGround.clear();
    sVulkanOcean.clear();
    sVulkanUploaded = false;
    sVoidTileIndex = -1;
    // The paving texture went with the rest: leaving the old id behind made the floor pass bind a deleted name, which
    // is a driver-side crash rather than a stuck texture.
    sVoidTexture = 0;
    if (sGl && sOceanVao)
    {
        sGl->glDeleteBuffers(1, &sOceanVbo);
        sGl->glDeleteVertexArrays(1, &sOceanVao);
    }
    sOceanVao = 0;
    sOceanVbo = 0;
    sOceanBuiltZ = -2000.0f;
    sFailed = false;
    TilesUploaded = 0;
}

// The GL context died with every object in it (Android): the names are dropped, not deleted, since a new context hands
// the same numbers out again. The next bake makes the program, the vertices and the tiles anew.
void ContextLost()
{
    sGl = nullptr;
    Reset();
    sPackedVbo = 0;
    sFlatBumpTex = sFlatSpecTex = 0;
    sTileSampler = sBumpSampler = 0;
    sTileSamplerFilter = -1;
    sVao = sGroundVao = sGroundVbo = 0;
    for (int i = 0; i < 3; i++)
    {
        sDebugVbo[i] = sDebugVao[i] = 0;
    }
    sProgram = sDepthProgram = sDebugProgram = PortShader::Program{0, false};
    sReady = false;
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
    return static_cast<int>(sTextures.size());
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

// Turn 543: the global tile relief. Every 64x64 tile gets a tangent-space normal map derived from its luminance,
// with the borders of tiles that actually touch in the map sharing one height profile so the bumps of neighbours
// line up (the seam analysis lives in tile_relief.cpp). The adjacency is read from the captured triangles: two
// triangles that share a world edge, face the same way and have that edge along a tile border are neighbours in the
// surface, whatever their tile numbers or UV rotations.
bool BumpEnabled()
{
    const char* p = getenv("REG2_3D_BUMP");
    if (p && p[0])
    {
        return p[0] != '0';
    }
    // Turn 884: the low profile's shader has no relief block (REG2_LOW), so on Android the maps are not built at all
    // — the bake used to generate, upload and keep the normal maps of ~600 tiles the shader never sampled (326 ms of
    // the level load, measured on this host). The draw (below) already defaulted the bump strength to 0 on Android;
    // this makes the bake agree with the shader profile, so REG2_3D_LOW=1 on a desktop measures the phone's bake.
    // REG2_3D_BUMP=1 asks for the relief back.
    return !PortShader::LowProfile();
}

// Turn 884: the tile specular map (PortTileRelief::Result::mSpec) is only sampled where the shaders use specular
// light: the low profile (REG2_LOW, Android) drops every specular term from Shade, so the map would be built and
// uploaded for a sample whose result nothing reads. REG2_3D_TILESPEC=0/1 overrides the profile.
bool SpecMapEnabled()
{
    if (const char* p = getenv("REG2_3D_TILESPEC"))
    {
        if (p[0])
        {
            return atoi(p) != 0;
        }
    }
    return !PortShader::LowProfile();
}

struct ReliefEdgeKey
{
    int mC[6];
    bool operator==(const ReliefEdgeKey& o) const
    {
        return memcmp(mC, o.mC, sizeof(mC)) == 0;
    }
};
struct ReliefEdgeHash
{
    size_t operator()(const ReliefEdgeKey& k) const
    {
        unsigned long long h = 1469598103934665603ULL;
        for (int i = 0; i < 6; i++)
        {
            h ^= static_cast<unsigned long long>(static_cast<unsigned int>(k.mC[i]));
            h *= 1099511628211ULL;
        }
        return static_cast<size_t>(h);
    }
};
struct ReliefEdgeRec
{
    int mTile;
    int mSide;
    float mParam0;
    float mParam1;
    int mTri;
};

bool ReliefBorderSide(const float a[2], const float b[2], int* pSide, float* pParamA, float* pParamB)
{
    const float eps = 0.75f;
    if (fabsf(a[0] - b[0]) < 0.02f)
    {
        if (a[0] < eps && b[0] < eps)
        {
            *pSide = PortTileRelief::kSideLeft;
            *pParamA = a[1];
            *pParamB = b[1];
            return true;
        }
        if (a[0] > 64.0f - eps && b[0] > 64.0f - eps)
        {
            *pSide = PortTileRelief::kSideRight;
            *pParamA = a[1];
            *pParamB = b[1];
            return true;
        }
    }
    if (fabsf(a[1] - b[1]) < 0.02f)
    {
        if (a[1] < eps && b[1] < eps)
        {
            *pSide = PortTileRelief::kSideTop;
            *pParamA = a[0];
            *pParamB = b[0];
            return true;
        }
        if (a[1] > 64.0f - eps && b[1] > 64.0f - eps)
        {
            *pSide = PortTileRelief::kSideBottom;
            *pParamA = a[0];
            *pParamB = b[0];
            return true;
        }
    }
    return false;
}

void DumpTileRelief(const std::map<const void*, PortTileRelief::Result>& relief, const char* pDir)
{
    const int pad = PortTileRelief::kPaddedSize;
    int dumped = 0;
    for (std::map<const void*, PortTileRelief::Result>::const_iterator it = relief.begin(); it != relief.end(); ++it)
    {
        if (it->second.mNormal.size() != static_cast<size_t>(pad) * pad)
        {
            continue;
        }
        std::map<const void*, int>::const_iterator number = sTileNumber.find(it->first);
        const int tile = number == sTileNumber.end() ? 0 : number->second;
        char path[1024];
        snprintf(path, sizeof(path), "%s/bump-%03d.ppm", pDir, tile);
        if (FILE* pFile = fopen(path, "wb"))
        {
            fprintf(pFile, "P6\n%d %d\n255\n", pad, pad);
            for (size_t p = 0; p < it->second.mNormal.size(); p++)
            {
                const unsigned int c = it->second.mNormal[p];
                const unsigned char rgb[3] = {static_cast<unsigned char>(c & 0xFFu),
                                              static_cast<unsigned char>((c >> 8) & 0xFFu),
                                              static_cast<unsigned char>((c >> 16) & 0xFFu)};
                fwrite(rgb, 1, 3, pFile);
            }
            fclose(pFile);
        }
        snprintf(path, sizeof(path), "%s/bump-%03d-height.pgm", pDir, tile);
        if (FILE* pFile = fopen(path, "wb"))
        {
            fprintf(pFile, "P5\n%d %d\n255\n", pad, pad);
            for (size_t p = 0; p < it->second.mNormal.size(); p++)
            {
                const unsigned char a = static_cast<unsigned char>((it->second.mNormal[p] >> 24) & 0xFFu);
                fwrite(&a, 1, 1, pFile);
            }
            fclose(pFile);
        }
        dumped++;
    }
    fprintf(stderr, "[render3d] tile relief: %d maps dumped to %s\n", dumped, pDir);
}

bool HasHoles(const TileSource& source)
{
    return std::any_of(source.mPixels, source.mPixels + static_cast<size_t>(source.mWidth) * source.mHeight,
                       [](unsigned int pixel) { return (pixel >> 24) < 0x80; });
}

void BuildTileRelief(TileLoader loader)
{
    sTileRelief.clear();
    if (!loader || sCaptured.empty())
    {
        return;
    }
    // The padded albedo is needed even with the relief off: the world shader always maps a non-water tile's UV into
    // the padded interior (kPaddedSize), so turning REG2_3D_BUMP=0 at launch must still upload the padded art (with no
    // relief: every tile is treated as cut-out, padding replicates its own border).
    const bool bumpOn = BumpEnabled();
    // The whole tile set, as Build uploads it, in the order the relief builder indexes it.
    std::map<const void*, int> tileIndex;
    std::vector<const void*> keys;
    for (const auto& [pTexture, number] : sTileNumber)
    {
        tileIndex[pTexture] = static_cast<int>(keys.size());
        keys.push_back(pTexture);
    }
    if (keys.empty())
    {
        return;
    }
    for (const auto& [pKey, art] : sShown)
    {
        tileIndex.emplace(pKey, tileIndex[art.back()]);  // a door is no tile itself
    }
    // The art the faces can show -> whether they cut holes out of it. The frames of an animated tile all go by its
    // faces: by their own pixels alone the relief would come and go with them.
    std::map<const void*, bool> cutOut;
    for (const auto& [pKey, size] : sTileSize)
    {
        const std::map<const void*, bool>::const_iterator hole = sTileHasHoles.find(pKey);
        for (const void* pArt : ArtOf(pKey))
        {
            cutOut[pArt] |= hole != sTileHasHoles.end() && hole->second;
        }
    }
    std::vector<std::vector<unsigned int> > pixelStore(keys.size());
    std::vector<PortTileRelief::TileInput> inputs(keys.size());
    for (size_t k = 0; k < keys.size(); k++)
    {
        PortTileRelief::TileInput in = {nullptr, 0, 0, true, false, false};
        TileSource source = {nullptr, 0, 0};
        if (loader(keys[k], &source) && source.mPixels && source.mWidth > 0 && source.mHeight > 0)
        {
            const size_t count = static_cast<size_t>(source.mWidth) * static_cast<size_t>(source.mHeight);
            pixelStore[k].assign(source.mPixels, source.mPixels + count);
            in.mPixels = &pixelStore[k][0];
            in.mWidth = source.mWidth;
            in.mHeight = source.mHeight;
            const std::map<const void*, bool>::const_iterator shown = cutOut.find(keys[k]);
            in.mCutOut = (shown == cutOut.end() || shown->second) && HasHoles(source);
            in.mWater = IsWaterTexture(keys[k]);
            in.mRoad = IsRoadTexture(keys[k]);
            if (!bumpOn)
            {
                in.mCutOut = true;
            }
        }
        inputs[k] = in;
    }

    // Turn 1059: a script that changes blocks (a building blown up in a mission) has the world baked again, and the
    // relief maps were worked out again with it: six tenths of a second of a frame that takes nine, for tiles whose
    // pictures are what they were. The maps of the last build are taken when the tile set is the same - the same
    // textures with the same pixels and the same kind. Which tile lies beside which is left out on purpose: a seam
    // that a few changed blocks would join differently keeps the join it had.
    unsigned long long reliefKey = 1469598103934665603ull;
    const auto mixKey = [&reliefKey](unsigned long long value) { reliefKey = (reliefKey ^ value) * 1099511628211ull; };
    mixKey(bumpOn ? 1u : 0u);
    mixKey(static_cast<unsigned long long>(keys.size()));
    for (size_t k = 0; k < keys.size(); k++)
    {
        const PortTileRelief::TileInput& in = inputs[k];
        mixKey(static_cast<unsigned long long>(reinterpret_cast<size_t>(keys[k])));
        mixKey(static_cast<unsigned long long>(in.mWidth) << 20 | static_cast<unsigned long long>(in.mHeight) << 4 |
               (in.mCutOut ? 4u : 0u) | (in.mWater ? 2u : 0u) | (in.mRoad ? 1u : 0u));
        const size_t count = in.mPixels ? static_cast<size_t>(in.mWidth) * static_cast<size_t>(in.mHeight) : 0;
        for (size_t i = 0; i < count; i++)
        {
            mixKey(in.mPixels[i]);
        }
    }
    static unsigned long long sReliefKey;
    static std::map<const void*, PortTileRelief::Result> sReliefKept;
    if (bumpOn && reliefKey == sReliefKey && !sReliefKept.empty())
    {
        sTileRelief = sReliefKept;
        fprintf(stderr, "[render3d] tile relief: %d maps kept from the last build (the same %d tiles)\n",
                static_cast<int>(sTileRelief.size()), static_cast<int>(keys.size()));
        return;
    }

    std::vector<float> triNormals(sCaptured.size() * 3, 0.0f);
    for (size_t i = 0; i < sCaptured.size(); i++)
    {
        const RawTriangle& t = sCaptured[i];
        const float ax = t.mWorld[1][0] - t.mWorld[0][0];
        const float ay = t.mWorld[1][1] - t.mWorld[0][1];
        const float az = t.mWorld[1][2] - t.mWorld[0][2];
        const float bx = t.mWorld[2][0] - t.mWorld[0][0];
        const float by = t.mWorld[2][1] - t.mWorld[0][1];
        const float bz = t.mWorld[2][2] - t.mWorld[0][2];
        float nx = ay * bz - az * by;
        float ny = az * bx - ax * bz;
        float nz = ax * by - ay * bx;
        const float len = sqrtf(nx * nx + ny * ny + nz * nz);
        if (len > 1e-9f)
        {
            triNormals[i * 3] = nx / len;
            triNormals[i * 3 + 1] = ny / len;
            triNormals[i * 3 + 2] = nz / len;
        }
    }
    std::unordered_map<ReliefEdgeKey, std::vector<ReliefEdgeRec>, ReliefEdgeHash> edges;
    edges.reserve(sCaptured.size());
    for (size_t i = 0; i < sCaptured.size(); i++)
    {
        const RawTriangle& t = sCaptured[i];
        std::map<const void*, int>::const_iterator tileIt = tileIndex.find(t.mTexture);
        if (tileIt == tileIndex.end())
        {
            continue;
        }
        const int tile = tileIt->second;
        const PortTileRelief::TileInput& input = inputs[static_cast<size_t>(tile)];
        if (input.mWidth != 64 || input.mHeight != 64 || input.mCutOut || input.mWater || !input.mPixels)
        {
            continue;
        }
        if (triNormals[i * 3] == 0.0f && triNormals[i * 3 + 1] == 0.0f && triNormals[i * 3 + 2] == 0.0f)
        {
            continue;
        }
        for (int e = 0; e < 3; e++)
        {
            const int a = e;
            const int b = (e + 1) % 3;
            int side = 0;
            float pa = 0.0f, pb = 0.0f;
            if (!ReliefBorderSide(t.mUv[a], t.mUv[b], &side, &pa, &pb))
            {
                continue;
            }
            const float span = fabsf(pa - pb);
            if (span < 62.0f || span > 65.0f)
            {
                continue;
            }
            int w0[3], w1[3];
            for (int c = 0; c < 3; c++)
            {
                w0[c] = static_cast<int>(lroundf(t.mWorld[a][c] * 32.0f));
                w1[c] = static_cast<int>(lroundf(t.mWorld[b][c] * 32.0f));
            }
            bool swap = false;
            for (int c = 0; c < 3 && !swap; c++)
            {
                if (w0[c] != w1[c])
                {
                    swap = w0[c] > w1[c];
                }
            }
            if (swap)
            {
                for (int c = 0; c < 3; c++)
                {
                    const int tmp = w0[c];
                    w0[c] = w1[c];
                    w1[c] = tmp;
                }
                const float tmp = pa;
                pa = pb;
                pb = tmp;
            }
            ReliefEdgeKey key;
            for (int c = 0; c < 3; c++)
            {
                key.mC[c] = w0[c];
                key.mC[c + 3] = w1[c];
            }
            ReliefEdgeRec rec;
            rec.mTile = tile;
            rec.mSide = side;
            rec.mParam0 = pa;
            rec.mParam1 = pb;
            rec.mTri = static_cast<int>(i);
            edges[key].push_back(rec);
        }
    }
    std::map<std::tuple<int, int, bool>, int> seamCounts;
    for (std::unordered_map<ReliefEdgeKey, std::vector<ReliefEdgeRec>, ReliefEdgeHash>::const_iterator it =
             edges.begin();
         it != edges.end(); ++it)
    {
        const std::vector<ReliefEdgeRec>& list = it->second;
        for (size_t i = 0; i < list.size(); i++)
        {
            for (size_t j = i + 1; j < list.size(); j++)
            {
                const ReliefEdgeRec& a = list[i];
                const ReliefEdgeRec& b = list[j];
                if (a.mTri == b.mTri)
                {
                    continue;
                }
                const float* na = &triNormals[static_cast<size_t>(a.mTri) * 3];
                const float* nb = &triNormals[static_cast<size_t>(b.mTri) * 3];
                if (na[0] * nb[0] + na[1] * nb[1] + na[2] * nb[2] < 0.95f)
                {
                    continue;
                }
                int sa = a.mTile * 4 + a.mSide;
                int sb = b.mTile * 4 + b.mSide;
                if (sa == sb)
                {
                    continue;
                }
                const bool reverse = (a.mParam1 < a.mParam0) != (b.mParam1 < b.mParam0);
                if (sa > sb)
                {
                    const int tmp = sa;
                    sa = sb;
                    sb = tmp;
                }
                seamCounts[std::make_tuple(sa, sb, reverse)]++;
            }
        }
    }
    std::vector<PortTileRelief::Seam> seams;
    seams.reserve(seamCounts.size());
    for (std::map<std::tuple<int, int, bool>, int>::const_iterator it = seamCounts.begin(); it != seamCounts.end();
         ++it)
    {
        PortTileRelief::Seam seam;
        const int sa = std::get<0>(it->first);
        const int sb = std::get<1>(it->first);
        seam.mTileA = sa / 4;
        seam.mSideA = sa % 4;
        seam.mReverseA = std::get<2>(it->first);
        seam.mTileB = sb / 4;
        seam.mSideB = sb % 4;
        seam.mReverseB = false;
        seam.mCount = it->second;
        seams.push_back(seam);
    }
    // Where an animated tile lies next to itself, so does each of its other frames: a conveyor belt.
    for (size_t s = 0, observed = seams.size(); s < observed; s++)
    {
        PortTileRelief::Seam seam = seams[s];
        if (seam.mTileA != seam.mTileB)
        {
            continue;
        }
        const int base = seam.mTileA;
        for (const void* pFrame : ArtOf(keys[static_cast<size_t>(base)]))
        {
            seam.mTileA = seam.mTileB = tileIndex[pFrame];
            if (seam.mTileA != base)
            {
                seams.push_back(seam);
            }
        }
    }
    PortTileRelief::Config config;
    if (const char* pShape = getenv("REG2_3D_BUMPSHAPE"))
    {
        if (pShape[0] == '0')
        {
            config.mShape = false;
            config.mHeightScale = 0.70f;
            config.mSmoothPasses = 6;
            config.mRoadRelief = false;
        }
    }
    // Turn 624: `REG2_3D_BUMPROAD=0` lays the road tiles flat, 1 gives them relief. Load-time, like BUMPHEIGHT.
    if (const char* pRoad = getenv("REG2_3D_BUMPROAD"))
    {
        config.mRoadRelief = pRoad[0] && pRoad[0] != '0';
    }
    // Turn 562: how tall the relief is, in level cells for a full 0..1 luminance range (higher = steeper slopes).
    // Baked once with the level, so unlike REG2_3D_BUMPSTRENGTH it is read at load.
    if (const char* pHeight = getenv("REG2_3D_BUMPHEIGHT"))
    {
        if (pHeight[0])
        {
            const float height = static_cast<float>(atof(pHeight));
            if (height > 0.0f)
            {
                config.mHeightScale = height;
            }
        }
    }
    // Turn 604: how many [1 2 1]/4 smoothing passes the height field gets before the normals are taken from it
    // (0 = the unsmoothed turn-562 maps, for an A/B). Read at load like BUMPHEIGHT — it is part of the bake.
    if (const char* pBlur = getenv("REG2_3D_BUMPBLUR"))
    {
        if (pBlur[0])
        {
            const int passes = atoi(pBlur);
            if (passes >= 0)
            {
                config.mSmoothPasses = passes;
            }
        }
    }
    config.mSpec = SpecMapEnabled();
    std::vector<PortTileRelief::Result> results;
    PortTileRelief::Stats stats = {};
    PortTileRelief::Build(inputs, seams, config, &results, &stats);
    int maps = 0;
    int padded = 0;
    for (size_t k = 0; k < keys.size(); k++)
    {
        if (!results[k].mNormal.empty())
        {
            maps++;
        }
        if (!results[k].mArt.empty())
        {
            padded++;
        }
        if (!results[k].mNormal.empty() || !results[k].mArt.empty())
        {
            sTileRelief[keys[k]] = results[k];
        }
    }
    fprintf(stderr,
            "[render3d] tile relief: %d relief tiles and %d padded albedos of %d tiles, %d seams (mean edge diff %.3f), "
            "%d matched sides, %d wrap sides, %d open sides, seam profile residual %.4f (max %.4f), height %.2f cells, "
            "%d road tiles flat, %d tiles of steps\n",
            maps, padded, static_cast<int>(keys.size()), stats.mSeamPairs, stats.mMeanMatchedEdgeDiff,
            stats.mMatchedSides, stats.mWrapSides, stats.mOpenSides, stats.mSeamProfileResidualMean,
            stats.mSeamProfileResidualMax, config.mHeightScale, stats.mRoadTiles, stats.mStepTiles);
    if (const char* pDump = getenv("REG2_3D_DUMPBUMP"))
    {
        if (pDump[0])
        {
            DumpTileRelief(sTileRelief, pDump);
        }
    }
    // Kept for the next bake of the same tiles (above). Not in the phone's profile: it builds no relief, the step is
    // short there and the memory is not to spare.
    if (bumpOn)
    {
        sReliefKept = sTileRelief;
        sReliefKey = reliefKey;
    }
}

// Turn 1218: the tiles' art and relief in ASTC blocks, a quarter of the memory and of what the card reads. On a phone, whose
// memory is the processor's too, where the driver has the format; a desktop's driver would only unpack them again. The
// specular maps stay as they are, their alpha carries exact codes. REG2_3D_TEXPACK=0 off, =1 on for a desktop's OpenGL ES.
bool TilesPacked(const GLFuncs& gl)
{
#if defined(__ANDROID__)
    bool wanted = true;
#else
    bool wanted = false;
#endif
    if (const char* pSwitch = getenv("REG2_3D_TEXPACK"); pSwitch && *pSwitch)
    {
        wanted = *pSwitch != '0';
    }
    if (!wanted)
    {
        return false;
    }
    const char* pVersion = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
    const bool es = pVersion && strncmp(pVersion, "OpenGL ES", 9) == 0;
    return es && gl.glCompressedTexImage2D && SDL_GL_ExtensionSupported("GL_KHR_texture_compression_astc_ldr");
}

struct PackedTile
{
    std::vector<PortAstc::Level> mArt; // empty: uploaded as it is
    std::vector<PortAstc::Level> mNormal;
};

// Every padded tile of sTileRelief packed, on all the cores.
std::map<const void*, PackedTile> PackTiles()
{
    std::map<const void*, PackedTile> packed;
    std::vector<std::pair<const std::vector<unsigned int>*, std::vector<PortAstc::Level>*>> jobs;
    const size_t texels = static_cast<size_t>(PortTileRelief::kPaddedSize) * PortTileRelief::kPaddedSize;
    for (const auto& [pTexture, relief] : sTileRelief)
    {
        PackedTile& tile = packed[pTexture];
        if (relief.mArt.size() == texels)
        {
            jobs.push_back({&relief.mArt, &tile.mArt});
        }
        if (relief.mNormal.size() == texels)
        {
            jobs.push_back({&relief.mNormal, &tile.mNormal});
        }
    }
    const Uint64 start = SDL_GetTicksNS();
    std::atomic<size_t> next{0};
    const auto work = [&] {
        for (size_t i = next++; i < jobs.size(); i = next++)
        {
            // 36 dB: an error of 4 steps of 255. A tile with more in a block than two colours can say stays as it is.
            *jobs[i].second = PortAstc::Encode(jobs[i].first->data(), PortTileRelief::kPaddedSize,
                                               PortTileRelief::kPaddedSize, 36.0f);
        }
    };
    std::vector<std::thread> helpers;
    for (int t = 1; t < std::min(SDL_GetNumLogicalCPUCores(), 8); t++)
    {
        helpers.emplace_back(work);
    }
    work();
    for (std::thread& helper : helpers)
    {
        helper.join();
    }
    size_t done = 0;
    for (const auto& job : jobs)
    {
        done += job.second->empty() ? 0 : 1;
    }
    fprintf(stderr, "[render3d] tiles packed: %d of %d maps in ASTC, %.0f ms\n", static_cast<int>(done),
            static_cast<int>(jobs.size()), static_cast<double>(SDL_GetTicksNS() - start) / 1e6);
    return packed;
}

// The levels of the bound texture.
void UploadPacked(const GLFuncs& gl, const std::vector<PortAstc::Level>& levels)
{
    for (size_t i = 0; i < levels.size(); i++)
    {
        gl.glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(i), 0x93B0 /* GL_COMPRESSED_RGBA_ASTC_4x4_KHR */,
                                  levels[i].mWidth, levels[i].mHeight, 0, static_cast<GLsizei>(levels[i].mBlocks.size()),
                                  levels[i].mBlocks.data());
    }
}

// Turn 871: defined below, next to the view cull they serve.
void BuildClusters();
void BuildOccluders();

// Turn 884: the shader prewarm (PortStream3D::Prewarm) compiles the world programs before the first 3D frame.
bool PrewarmPrograms(const GLFuncs& gl)
{
    return EnsureProgram(gl);
}

// The tiles of the captured faces that sTileHasHoles does not know yet.
void ScanTileHoles(TileLoader loader)
{
    // Which tiles actually contain a hole: a tile the game flagged for a cut-out but whose pixels are all opaque must
    // not be cut, or the map gets holes that are not in the art.
    for (size_t i = 0; i < sCaptured.size(); i++)
    {
        const std::pair<const void*, bool> key(sCaptured[i].mTexture, sCaptured[i].mAlpha);
        if (!key.second || sTileHasHoles.count(key.first))
        {
            continue;
        }
        bool holes = sTileNumber.count(key.first) == 0;  // no tile but a door: its other pictures are open
        for (const void* pArt : ArtOf(key.first))
        {
            TileSource source = {nullptr, 0, 0};
            holes = holes || (loader && loader(pArt, &source) && source.mPixels && HasHoles(source));
        }
        sTileHasHoles[key.first] = holes;
    }
}

// The captured triangles as vertices, by tile (sByTexture, sTriBake).
void SortCaptured(std::map<float, int>* pShadeTally)
{
    // Turn 299: the game's face-shade groups as they stand now: a captured triangle's face colour maps to the group
    // with the same value, so the shader can look the live value up (a script's SET_SHADING_LEV moves the 3D faces
    // with the top-down ones); a value that matches no group stays raw.
    float shadeGroups[8];
    PortPass3D::FaceShadeGroups(shadeGroups);
    for (size_t i = 0; i < sCaptured.size(); i++)
    {
        const RawTriangle& triangle = sCaptured[i];
        if (pShadeTally)
        {
            (*pShadeTally)[triangle.mShade]++;
        }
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
        sTriBake[std::make_tuple(triangle.mTexture, alpha)].push_back(triangle.mBake ? 1 : 0);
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
        // coloured (a horizontal face is unshaded: the ground and the roofs are drawn 255) unless the fill file named
        // the group of the map face its tile came from (kBakeShadeFromNormal is the only "derive" code, below -8).
        float shadeCode = triangle.mShade;
        if (shadeCode <= -99.0f)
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
        else if (shadeCode < 0.0f)
        {
            // A group the fill file named: already -(group + 1), the code the game's own faces get below.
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
        const float length = triangle.mOneSided ? 2.0f : 1.0f; // FaceHidden in light.glsl
        for (int v = 0; v < 3; v++)
        {
            Vertex vertex;
            vertex.mPos[0] = triangle.mWorld[v][0];
            vertex.mPos[1] = triangle.mWorld[v][1];
            vertex.mPos[2] = triangle.mWorld[v][2];
            vertex.mNrm[0] = nx * length;
            vertex.mNrm[1] = ny * length;
            vertex.mNrm[2] = nz * length;
            vertex.mUv[0] = triangle.mUv[v][0] / (w > 0.0f ? w : 64.0f);
            vertex.mUv[1] = triangle.mUv[v][1] / (h > 0.0f ? h : 64.0f);
            vertex.mShade = shadeCode;
            out.push_back(vertex);
        }
    }
}

unsigned long long SumOf(const void* pData, size_t size)
{
    const unsigned char* p = static_cast<const unsigned char*>(pData);
    unsigned long long sum = 1469598103934665603ull;
    for (; size >= 8; p += 8, size -= 8)
    {
        unsigned long long word;
        memcpy(&word, p, 8);
        sum = (sum ^ word) * 1099511628211ull;
        sum ^= sum >> 29;
    }
    for (; size > 0; p++, size--)
    {
        sum = (sum ^ *p) * 1099511628211ull;
    }
    return sum;
}

// A batch of these vertices, but for its place in the buffer. `cluster` is a key of SplitByCluster.
Batch MakeBatch(const std::vector<Vertex>& verts, bool alpha, int cluster)
{
    Batch batch;
    batch.mFirst = 0;
    batch.mVertexCount = batch.mCapacity = static_cast<int>(verts.size());
    batch.mCluster = cluster;
    batch.mSum = SumOf(verts.data(), verts.size() * sizeof(Vertex));
    batch.mAlpha = alpha;
    batch.mBake = (cluster >> 16) != 0;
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
    return batch;
}

// Puts a batch at the end of the list with what the draws want to know about its tile.
void AddBatch(const void* pKey, const Batch& batch)
{
    const auto listed = [pKey](const std::vector<const void*>& textures) {
        return std::find(textures.begin(), textures.end(), pKey) != textures.end();
    };
    sBatches.push_back(batch);
    sBatchTexture.push_back(pKey);
    sBatchAlpha.push_back(batch.mAlpha);
    sBatchBake.push_back(batch.mBake);
    sBatchWater.push_back(listed(sWaterTextures));
    sBatchGrass.push_back(listed(sGrassTextures));
    sBatchRoad.push_back(listed(sRoadTextures));
}

// Splits a tile's triangles by the area of the map they lie in, so each batch's box is local to the piece of the city it
// covers. A whole triangle at a time: clustered vertex by vertex, a triangle straddling the edge of an area
// left one corner in each, and from there every following triple in both areas was shifted by a corner and
// drew triangles nobody built. That is what a hole in the street with a wall's texture smeared across the
// cell beside it was.
// Turn 612: bake-added faces get a batch of their own (bit 16 of the key), so the top-down 3D frame can leave them out
// while the 3D view draws them (one tile, one area, game-drawn and added faces apart).
void SplitByCluster(const std::vector<Vertex>& verts, const std::vector<unsigned char>& triBake,
                    std::map<int, std::vector<Vertex> >* pOut)
{
    for (size_t v = 0; v + 2 < verts.size(); v += 3)
    {
        const int bakeBit = (v / 3 < triBake.size() && triBake[v / 3]) ? 1 : 0;
        std::vector<Vertex>& out =
            (*pOut)[(bakeBit << 16) | ClusterCell(verts[v].mPos, verts[v + 1].mPos, verts[v + 2].mPos)];
        out.push_back(verts[v]);
        out.push_back(verts[v + 1]);
        out.push_back(verts[v + 2]);
    }
}

int ClusterShift()
{
    return ClusterShiftOf();
}

// A place for `count` vertices in the packed buffer, -1 when it is full.
int TakePacked(int count, int* pCapacity)
{
    size_t best = sPackedFree.size();
    for (size_t i = 0; i < sPackedFree.size(); i++)
    {
        if (sPackedFree[i].mCount >= count && (best == sPackedFree.size() || sPackedFree[i].mCount < sPackedFree[best].mCount))
        {
            best = i;
        }
    }
    if (best < sPackedFree.size())
    {
        const PackedRange range = sPackedFree[best];
        sPackedFree.erase(sPackedFree.begin() + static_cast<std::ptrdiff_t>(best));
        *pCapacity = range.mCount;
        return range.mFirst;
    }
    if (sPackedEnd + count > sPackedCapacity)
    {
        return -1;
    }
    const int first = sPackedEnd;
    sPackedEnd += count;
    *pCapacity = count;
    return first;
}

bool CanPatch()
{
    // The debug runs keep copies of the whole level a patch would leave behind; a level Vulkan has not taken over yet
    // still has its own; the pick list has a byte for the area.
    return sGl && sPackedVbo && !sBatches.empty() && !sVulkanData && ClusterShiftOf() >= 4 && !getenv("REG2_3D_PICK") &&
           sAuditVertices.empty();
}

// Some areas of the level baked again (PortWorldBake::Bake with a list) in place of the whole level. Their
// batches are made by the very steps of Build, take the place of the old ones in the list - it stays in Build's own
// order, so nothing is drawn before what it was drawn after - and are written into the vertex buffer where they
// differ. The tiles, their relief and everything of the other areas stay.
bool Patch(const GLFuncs& gl, TileLoader loader, const std::vector<int>& clusters)
{
    const Uint64 t0 = SDL_GetTicksNS();
    const auto inside = [&clusters](int cell) {
        return std::find(clusters.begin(), clusters.end(), cell) != clusters.end();
    };
    // The cells round the areas were captured for what their walls do to the areas' own; they keep their batches.
    size_t kept = 0;
    for (size_t i = 0; i < sCaptured.size(); i++)
    {
        if (inside(ClusterCell(sCaptured[i].mWorld[0], sCaptured[i].mWorld[1], sCaptured[i].mWorld[2])))
        {
            sCaptured[kept] = sCaptured[i];
            sPickTris[kept] = sPickTris[i];
            kept++;
        }
    }
    sCaptured.resize(kept);
    sPickTris.resize(kept);
    ScanTileHoles(loader);
    CollectTiles(loader);
    sByTexture.clear();
    sTriBake.clear();
    SortCaptured(nullptr);
    sCaptured.clear();

    struct Fresh
    {
        const void* mKey;
        Batch mBatch;
        std::vector<Vertex> mVertices;
    };
    std::vector<Fresh> fresh;
    for (const auto& [key, verts] : sByTexture)
    {
        const void* pTileKey = std::get<0>(key);
        const std::map<const void*, TileArt>::const_iterator art = sArt.find(ArtOf(pTileKey).back());
        if (art == sArt.end())
        {
            continue;
        }
        sTextures[pTileKey] = art->second.mGl;
        sBumpTextures[pTileKey] = art->second.mBump;
        sSpecTextures[pTileKey] = art->second.mSpec;
        sVulkanTileIndex[pTileKey] = art->second.mVulkan;
        std::map<int, std::vector<Vertex> > split;
        SplitByCluster(verts, sTriBake[key], &split);
        for (auto& [cluster, part] : split)
        {
            Fresh f;
            f.mKey = pTileKey;
            f.mBatch = MakeBatch(part, std::get<1>(key), cluster);
            f.mVertices.swap(part);
            fresh.push_back(std::move(f));
        }
    }
    sByTexture.clear();
    sTriBake.clear();

    // The places: a batch that is as it was keeps its own, so does one that still fits; the others give theirs up.
    const auto orderOf = [](const void* pKey, const Batch& b) { return std::make_tuple(pKey, b.mAlpha, b.mCluster); };
    std::map<std::tuple<const void*, bool, int>, const Batch*> before;
    for (size_t i = 0; i < sBatches.size(); i++)
    {
        if (inside(sBatches[i].mCluster & 0xFFFF))
        {
            before[orderOf(sBatchTexture[i], sBatches[i])] = &sBatches[i];
        }
    }
    std::vector<size_t> homeless;
    std::vector<size_t> changed;
    for (size_t i = 0; i < fresh.size(); i++)
    {
        Batch& batch = fresh[i].mBatch;
        const auto old = before.find(orderOf(fresh[i].mKey, batch));
        if (old == before.end() || old->second->mCapacity < batch.mVertexCount)
        {
            homeless.push_back(i);
            continue;
        }
        batch.mFirst = old->second->mFirst;
        batch.mCapacity = old->second->mCapacity;
        if (old->second->mVertexCount != batch.mVertexCount || old->second->mSum != batch.mSum)
        {
            changed.push_back(i);
        }
        before.erase(old);
    }
    for (const auto& [key, pOld] : before)
    {
        sPackedFree.push_back({pOld->mFirst, pOld->mCapacity});
    }
    for (const size_t i : homeless)
    {
        fresh[i].mBatch.mFirst = TakePacked(fresh[i].mBatch.mVertexCount, &fresh[i].mBatch.mCapacity);
        if (fresh[i].mBatch.mFirst < 0)
        {
            fprintf(stderr, "[render3d] patch: the vertex buffer is full, the whole level is baked again\n");
            return false;
        }
        changed.push_back(i);
    }

    // The two lists into one, in the order Build makes them.
    std::vector<Batch> batches;
    std::vector<const void*> textures;
    batches.swap(sBatches);
    textures.swap(sBatchTexture);
    sBatchAlpha.clear();
    sBatchBake.clear();
    sBatchWater.clear();
    sBatchGrass.clear();
    sBatchRoad.clear();
    size_t next = 0;
    for (size_t i = 0; i <= batches.size(); i++)
    {
        if (i < batches.size() && inside(batches[i].mCluster & 0xFFFF))
        {
            continue;
        }
        while (next < fresh.size() &&
               (i == batches.size() ||
                orderOf(fresh[next].mKey, fresh[next].mBatch) < orderOf(textures[i], batches[i])))
        {
            AddBatch(fresh[next].mKey, fresh[next].mBatch);
            next++;
        }
        if (i < batches.size())
        {
            AddBatch(textures[i], batches[i]);
        }
    }

    size_t written = 0;
    gl.glBindBuffer(GL_ARRAY_BUFFER, sPackedVbo);
    for (const size_t i : changed)
    {
        std::vector<Vertex>& verts = fresh[i].mVertices;
        written += verts.size();
        const std::vector<PackedVertex> small = Packed(verts);
        gl.glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(static_cast<size_t>(fresh[i].mBatch.mFirst) * sizeof(PackedVertex)),
                           static_cast<GLsizeiptr>(small.size() * sizeof(PackedVertex)), small.data());
        if (VulkanWorldReady())
        {
            sVulkanPatches.push_back({fresh[i].mBatch.mFirst, std::move(verts)});
        }
    }
    gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (!changed.empty() || !before.empty())
    {
        sVulkanPatchVersion++; // what is made from the batches (the ray scene) is made again
    }

    std::erase_if(sPickFast, [&](const PickTriangle& t) { return inside(((t.mCluster >> 4) << 8) | (t.mCluster & 15)); });
    CompactPickTris();
    sTriangleCount = static_cast<int>(sPickFast.size());
    sBatchState.assign(sBatches.size(), 0);
    sBatchGlDirty = true;
    sDebugBuilt = 0;
    for (int i = 0; i < 3; i++)
    {
        sDebugVerts[i] = 0;
    }
    BuildClusters();
    fprintf(stderr, "[render3d] patch: %d areas, %d of their %d batches changed, %d vertices written, %.1f ms\n",
            static_cast<int>(clusters.size()), static_cast<int>(changed.size()), static_cast<int>(fresh.size()),
            static_cast<int>(written), static_cast<double>(SDL_GetTicksNS() - t0) * 1e-6);
    return true;
}

// The baked level in one line of sums, the same for a patched level and for one baked whole: the test API's `bakesum`.
void DescribeBake(char* pOut, size_t size)
{
    unsigned long long batches = 0;
    int vertices = 0;
    for (size_t i = 0; i < sBatches.size(); i++)
    {
        const Batch& b = sBatches[i];
        const unsigned long long row[6] = {batches, reinterpret_cast<size_t>(sBatchTexture[i]), b.mSum,
                                           static_cast<unsigned long long>(b.mCluster), static_cast<unsigned long long>(b.mVertexCount),
                                           (b.mAlpha ? 1u : 0u) | (sBatchWater[i] ? 2u : 0u) | (sBatchGrass[i] ? 4u : 0u) |
                                               (sBatchRoad[i] ? 8u : 0u)};
        batches = SumOf(row, sizeof(row));
        vertices += b.mVertexCount;
    }
    // The pick list's order is no part of it: a patch puts its triangles at the end.
    unsigned long long picks = 0;
    for (const PickTriangle& t : sPickFast)
    {
        PickTriangle clean;
        memset(&clean, 0, sizeof(clean));
        clean = t;
        picks += SumOf(&clean, offsetof(PickTriangle, mCluster) + 1);
    }
    unsigned long long trees = 0;
    for (const MapTree& t : sMapTrees)
    {
        const float row[5] = {t.mX, t.mY, t.mZ, t.mScale, t.mAngle};
        trees = trees * 31 + SumOf(row, sizeof(row));
    }
    snprintf(pOut, size,
             "batches %d vertices %d sum %016llx picks %d %016llx solid %016llx holes %016llx mass %016llx trees %d %016llx "
             "neon %016llx",
             static_cast<int>(sBatches.size()), vertices, batches, static_cast<int>(sPickFast.size()), picks,
             SumOf(sSolidBits.data(), sSolidBits.size()), SumOf(sHoleBits.data(), sHoleBits.size()),
             SumOf(sMassBits.data(), sMassBits.size()), static_cast<int>(sMapTrees.size()), trees, PortLights::NeonTilesSum());
}

// Turn 884: where the bake's wall time goes — the frame that bakes a level (the first 3D frame, a level change, an
// edited map) is the longest frame the 3D view ever draws, and this line says which phase it is spent in:
// the shader compile, the tile pixels read out of the game, the relief build, the batch build, the GPU uploads.
bool Build(const GLFuncs& gl, TileLoader loader)
{
    DumpTrianglesNear();
    const Uint64 buildT0 = SDL_GetTicksNS();
    double phaseMs[7] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0}; // scan, shaders, collect, relief, batches, upload, clusters
    Uint64 phaseT = buildT0;
    const auto mark = [&phaseT, &phaseMs](int slot) {
        const Uint64 now = SDL_GetTicksNS();
        phaseMs[slot] = static_cast<double>(now - phaseT) * 1e-6;
        phaseT = now;
    };
    sGl = &gl;
    // VulkanRetainOn (read here as well as in EnsureProgram): retain the CPU copies the Vulkan world pass needs.
    sVulkanData = sVulkanData || VulkanRetainOn();
    sVoidTileIndex = -1;
    sTileHasHoles.clear();
    ScanTileHoles(loader);

    mark(0); // the tile scan above
    if (sCaptured.empty() || !EnsureProgram(gl))
    {
        return false;
    }
    mark(1); // the 3D programs (a binary cache load, or a compile on the first launch)
    BuildGround(gl);
    sTriangleCount = static_cast<int>(sCaptured.size());
    // Here and not at the first draw: from the second level on Vulkan draws alone, and Draw never runs.
    if (sWaterSurfaceZ > -100.0f)
    {
        EnsureOcean(gl, sWaterSurfaceZ);
    }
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
    mark(2);
    if (sArt.empty())
    {
        BuildTileRelief(loader);
    }
    mark(3);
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
    std::map<float, int> shadeTally;
    SortCaptured(&shadeTally);
    if (getenv("REG2_3D_SHADEDBG"))
    {
        float shadeGroups[8];
        PortPass3D::FaceShadeGroups(shadeGroups);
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
    const int kClusterShift = ClusterShiftOf();
    std::vector<Vertex> packed;
    {
        size_t total = 0, mostWater = 0;
        sOceanKey = nullptr;
        for (std::map<std::tuple<const void*, bool>, std::vector<Vertex> >::const_iterator it = sByTexture.begin();
             it != sByTexture.end(); ++it)
        {
            total += it->second.size();
            if (it->second.size() > mostWater && IsWaterTexture(std::get<0>(it->first)))
            {
                mostWater = it->second.size();
                sOceanKey = std::get<0>(it->first);
            }
        }
        packed.reserve(total);
    }
    const auto batchOf = [&](const void* pKey, bool alpha, int cluster, std::vector<Vertex>& verts)
    {
        Batch batch = MakeBatch(verts, alpha, cluster);
        batch.mFirst = static_cast<int>(packed.size());
        packed.insert(packed.end(), verts.begin(), verts.end());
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
        AddBatch(pKey, batch);
        if (getenv("REG2_3D_PICK") || sVulkanData)
        {
            sBatchVerts.push_back(verts);
        }
    };
    std::map<const void*, PackedTile> packedTiles;
    if (!sTileRelief.empty() && TilesPacked(gl))
    {
        packedTiles = PackTiles();
    }
    // The whole tile set, not only what the faces show now: an animated tile goes on to other art.
    for (const auto& [pTileKey, number] : sTileNumber)
    {
        if (sArt.count(pTileKey))
        {
            uploaded++;  // by an earlier bake of this level
            continue;
        }
        TileSource source = {nullptr, 0, 0};
        if (!loader || !loader(pTileKey, &source) || !source.mPixels || source.mWidth <= 0 ||
            source.mHeight <= 0)
        {
            continue;
        }
        GLuint id = 0;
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
        // Turn 543: a tile the relief builder padded (every non-water 64x64 tile) is uploaded with its neighbour
        // texels around it (kPaddedSize x kPaddedSize); the shader remaps the tile UV into the interior. Water
        // tiles keep the raw 64x64 texture (SceneWater's ripples and the sea ring's repeating UVs).
        const int padSize = PortTileRelief::kPaddedSize;
        std::map<const void*, PortTileRelief::Result>::const_iterator reliefIt = sTileRelief.find(pTileKey);
        const bool haveRelief = reliefIt != sTileRelief.end();
        const bool haveArt = haveRelief && reliefIt->second.mArt.size() == static_cast<size_t>(padSize) * padSize;
        const int uploadW = haveArt ? padSize : source.mWidth;
        const int uploadH = haveArt ? padSize : source.mHeight;
        const unsigned int* pUpload = haveArt ? &reliefIt->second.mArt[0] : pPixels;
        const size_t uploadCount = static_cast<size_t>(uploadW) * static_cast<size_t>(uploadH);
        const std::map<const void*, PackedTile>::const_iterator packed = packedTiles.find(pTileKey);
        gl.glGenTextures(1, &id);
        gl.glBindTexture(GL_TEXTURE_2D, id);
        gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        // Mipmaps and linear filtering: at a distance a 64x64 tile sampled with NEAREST shimmered between frames,
        // which reads as a texture that never finishes loading. Nearest magnification keeps the pixel art crisp up
        // close; the mip chain only decides what happens when a tile is smaller than a pixel on screen.
        if (packed != packedTiles.end() && !packed->second.mArt.empty())
        {
            UploadPacked(gl, packed->second.mArt);
        }
        else
        {
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, uploadW, uploadH, 0, GL_RGBA, GL_UNSIGNED_BYTE, pUpload);
            gl.glGenerateMipmap(GL_TEXTURE_2D);
        }
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        TilesUploaded++;
        // The relief map (normal + height), uploaded beside the art. A tile the relief builder skipped (cut-out
        // art, water, a non-64x64 tile) binds the flat normal instead.
        GLuint bumpId = 0;
        if (haveRelief && reliefIt->second.mNormal.size() == static_cast<size_t>(padSize) * padSize)
        {
            gl.glGenTextures(1, &bumpId);
            gl.glBindTexture(GL_TEXTURE_2D, bumpId);
            gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            if (packed != packedTiles.end() && !packed->second.mNormal.empty())
            {
                UploadPacked(gl, packed->second.mNormal);
            }
            else
            {
                gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, padSize, padSize, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                                &reliefIt->second.mNormal[0]);
                gl.glGenerateMipmap(GL_TEXTURE_2D);
            }
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        // Turn 831: the tile's specular map, beside the art and the relief (padded the same way: the shader samples
        // it with TileTextureUv). A tile the relief builder skipped (water, non-64x64 art) binds the flat matte map.
        GLuint specId = 0;
        if (haveRelief && reliefIt->second.mSpec.size() == static_cast<size_t>(padSize) * padSize)
        {
            gl.glGenTextures(1, &specId);
            gl.glBindTexture(GL_TEXTURE_2D, specId);
            gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, padSize, padSize, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                            &reliefIt->second.mSpec[0]);
            gl.glGenerateMipmap(GL_TEXTURE_2D);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        sArt[pTileKey] = {id, bumpId, specId, sVulkanData ? static_cast<int>(sVulkanTilePixels.size()) : -1};
        if (sVulkanData)
        {
            sVulkanTilePixels.push_back(std::vector<unsigned int>(pUpload, pUpload + uploadCount));
            sVulkanTileWidth.push_back(uploadW);
            sVulkanTileHeight.push_back(uploadH);
            if (haveRelief && reliefIt->second.mNormal.size() == static_cast<size_t>(padSize) * padSize)
            {
                sVulkanTileBumpPixels.push_back(reliefIt->second.mNormal);
                sVulkanTileBumpWidth.push_back(padSize);
                sVulkanTileBumpHeight.push_back(padSize);
            }
            else
            {
                sVulkanTileBumpPixels.push_back(std::vector<unsigned int>());
                sVulkanTileBumpWidth.push_back(0);
                sVulkanTileBumpHeight.push_back(0);
            }
            if (haveRelief && reliefIt->second.mSpec.size() == static_cast<size_t>(padSize) * padSize)
            {
                sVulkanTileSpecPixels.push_back(reliefIt->second.mSpec);
                sVulkanTileSpecWidth.push_back(padSize);
                sVulkanTileSpecHeight.push_back(padSize);
            }
            else
            {
                sVulkanTileSpecPixels.push_back(std::vector<unsigned int>());
                sVulkanTileSpecWidth.push_back(0);
                sVulkanTileSpecHeight.push_back(0);
            }
        }
        uploaded++;
    }
    for (std::map<std::tuple<const void*, bool>, std::vector<Vertex> >::iterator it = sByTexture.begin();
         it != sByTexture.end(); ++it)
    {
        const void* pTileKey = std::get<0>(it->first);
        const bool tileAlpha = std::get<1>(it->first);
        const std::map<const void*, TileArt>::const_iterator art = sArt.find(ArtOf(pTileKey).back());
        if (art == sArt.end())
        {
            skipped++;
            continue;
        }
        sTextures[pTileKey] = art->second.mGl;
        sBumpTextures[pTileKey] = art->second.mBump;
        sSpecTextures[pTileKey] = art->second.mSpec;
        sBatchGlDirty = true;
        sVulkanTileIndex[pTileKey] = art->second.mVulkan;
        std::map<int, std::vector<Vertex> > clusters;
        SplitByCluster(it->second, sTriBake[it->first], &clusters);
        for (std::map<int, std::vector<Vertex> >::iterator c = clusters.begin(); c != clusters.end(); ++c)
        {
            if (c->second.empty())
            {
                continue;
            }
            batchOf(pTileKey, tileAlpha, c->first, c->second);
        }
        if (tileDebug && debugLines < 40)
        {
            debugLines++;
            fprintf(stderr, "[tiledbg] %p split into %d areas\n", pTileKey, static_cast<int>(clusters.size()));
        }
    }
    mark(4);
    // The CPU copy is only needed until the GPU has it.
    sByTexture.clear();
    sTriBake.clear();
    sTileRelief.clear();
    // Turn 382: the whole level's vertices in one buffer; a batch is a range of it (mFirst, mVertexCount).
    if (!packed.empty())
    {
        if (sPackedVbo)
        {
            gl.glDeleteBuffers(1, &sPackedVbo);
            sPackedVbo = 0;
        }
        gl.glGenBuffers(1, &sPackedVbo);
        gl.glBindBuffer(GL_ARRAY_BUFFER, sPackedVbo);
        // A sixteenth more room than the level takes, for the batches a patch makes longer.
        sPackedEnd = static_cast<int>(packed.size());
        sPackedCapacity = sPackedEnd + (sPackedEnd / 48 + 1024) * 3;
        sPackedFree.clear();
        gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(static_cast<size_t>(sPackedCapacity) * sizeof(PackedVertex)),
                        nullptr, GL_STATIC_DRAW);
        const std::vector<PackedVertex> small = Packed(packed);
        gl.glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(small.size() * sizeof(PackedVertex)), small.data());
        SetupBatchVao(gl);
        if (getenv("REG2_3D_CULLAUDIT"))
        {
            sAuditVertices = packed;
        }
    }
    mark(5);
    sTileUploaded = uploaded;
    sTileUnresolved = skipped;
    sTileFlat = flatTiles;
    fprintf(stderr, "[render3d] tiles: %d uploaded, %d unresolved, %d flat, %d of %d batches are vertical\n",
            uploaded, skipped, flatTiles, verticalBatches, uploaded + skipped);
    sVoidTexture = sVulkanVoidKey ? sTextures[sVulkanVoidKey] : 0;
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
    // Turn 871: the view cull's cluster grid matches the bake's, and the batches' cluster index and boxes are built
    // here, once, for every pass that culls them.
    sClusterGridShift = kClusterShift;
    BuildClusters();
    mark(6);
    fprintf(stderr,
            "[render3d] build %.1f ms: tile scan %.1f, shaders %.1f, tile load %.1f, relief %.1f, batches %.1f, "
            "upload %.1f, clusters %.1f\n",
            static_cast<double>(SDL_GetTicksNS() - buildT0) * 1e-6, phaseMs[0], phaseMs[1], phaseMs[2], phaseMs[3],
            phaseMs[4], phaseMs[5], phaseMs[6]);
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
    if (sVulkanData)
    {
        sVulkanGeneration++;
    }
    // Turn 786: the bake is over and nothing edits the pick list any more — turn it into its compact form.
    CompactPickTris();
    return !sBatches.empty();
}

// ---- the debug view: collision cells with nothing drawn in them, and batches with no texture ----

namespace
{
// One box as 12 triangles, so the debug view can fill it: a flat cell was hard to tell from the ground it sits on.
void AddBox(std::vector<float>* pVerts, float x0, float y0, float z0, float x1, float y1, float z1)
{
    const float c[8][3] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0},
                           {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}};
    static const int kFaces[12][3] = {{0, 1, 2}, {0, 2, 3}, {5, 4, 7}, {5, 7, 6}, {4, 0, 3}, {4, 3, 7},
                                      {1, 5, 6}, {1, 6, 2}, {3, 2, 6}, {3, 6, 7}, {4, 5, 1}, {4, 1, 0}};
    for (int f = 0; f < 12; f++)
    {
        for (int v = 0; v < 3; v++)
        {
            const float* p = c[kFaces[f][v]];
            pVerts->push_back(p[0]);
            pVerts->push_back(p[1]);
            pVerts->push_back(p[2]);
        }
    }
}

void UploadDebugLines(const GLFuncs& gl, int slot, const std::vector<float>& verts)
{
    sDebugVerts[slot] = 0;
    if (verts.empty())
    {
        return;
    }
    if (sDebugVbo[slot] == 0)
    {
        gl.glGenBuffers(1, &sDebugVbo[slot]);
        gl.glGenVertexArrays(1, &sDebugVao[slot]);
    }
    gl.glBindBuffer(GL_ARRAY_BUFFER, sDebugVbo[slot]);
    gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)), &verts[0],
                    GL_DYNAMIC_DRAW);
    gl.glBindVertexArray(sDebugVao[slot]);
    gl.glEnableVertexAttribArray(0);
    gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(float) * 3, reinterpret_cast<const void*>(0));
    gl.glBindVertexArray(0);
    sDebugVerts[slot] = static_cast<int>(verts.size() / 3);
}

void BuildDebugGeometry(const GLFuncs& gl)
{
    sDebugBuilt = 1;
    const char* pView = getenv("REG2_3D_DEBUGVIEW");
    if (!pView || !*pView)
    {
        return;
    }
    const bool holes = strstr(pView, "holes") != nullptr || strcmp(pView, "all") == 0;
    const bool untextured = strstr(pView, "untextured") != nullptr || strcmp(pView, "all") == 0;
    if (holes)
    {
        std::vector<float> verts;
        int drawn = 0;
        for (size_t level = 0; level < 8; level++)
        {
            for (size_t y = 0; y < 256; y++)
            {
                for (size_t x = 0; x < 256; x++)
                {
                    const size_t index = (level * 256u + y) * 256u + x;
                    if (!(sHoleBits[index >> 3] & (1u << (index & 7))))
                    {
                        continue;
                    }
                    if (++drawn > 20000)
                    {
                        continue;
                    }
                    AddBox(&verts, static_cast<float>(x) + 0.02f, static_cast<float>(y) + 0.02f,
                           static_cast<float>(level) + 0.02f, static_cast<float>(x) + 0.98f,
                           static_cast<float>(y) + 0.98f, static_cast<float>(level) + 0.98f);
                }
            }
        }
        fprintf(stderr, "[debug3d] solid cells without geometry drawn: %d\n", drawn > 20000 ? 20000 : drawn);
        UploadDebugLines(gl, 0, verts);
    }
    if (untextured)
    {
        std::vector<float> verts;
        for (size_t i = 0; i < sBatches.size(); i++)
        {
            if (sTextures.find(sBatchTexture[i]) != sTextures.end())
            {
                continue;
            }
            const Batch& batch = sBatches[i];
            AddBox(&verts, batch.mMin[0], batch.mMin[1], batch.mMin[2], batch.mMax[0], batch.mMax[1],
                   batch.mMax[2]);
        }
        UploadDebugLines(gl, 2, verts);
    }
}

// The batches by their state this frame: green drawn, red dropped by the view, yellow dropped for want of a texture.
// Rebuilt every frame, because the state is per frame; the boxes are the batches' own bounds.
void BuildBatchDebug(const GLFuncs& gl)
{
    std::vector<float> verts[3];
    int counts[3] = {0, 0, 0};
    for (size_t i = 0; i < sBatches.size() && i < sBatchState.size(); i++)
    {
        const int state = sBatchState[i];
        int slot = 0;
        if (sTextures.find(sBatchTexture[i]) == sTextures.end())
        {
            slot = 2;
        }
        else if (state == 2)
        {
            slot = 1;
        }
        const Batch& batch = sBatches[i];
        AddBox(&verts[slot], batch.mMin[0], batch.mMin[1], batch.mMin[2], batch.mMax[0], batch.mMax[1],
               batch.mMax[2]);
        counts[slot]++;
    }
    for (int i = 0; i < 3; i++)
    {
        UploadDebugLines(gl, i, verts[i]);
    }
    fprintf(stderr, "[debug3d] batches: drawn %d, dropped by the view %d, no texture %d\n", counts[0], counts[1],
            counts[2]);
}

bool BuildDebugProgram(const GLFuncs& gl)
{
    if (sDebugProgram.mId != 0)
    {
        return true;
    }
    std::string vs = WithIncludes("in vec3 aPos;\nCAMERA_GLSL\nvoid main()\n{\n  vec3 dir;\n"
                                  "  gl_Position = ProjectWorld(aPos, dir);\n}\n");
    std::string fs = "uniform vec4 uColour;\nout vec4 oColour;\nvoid main()\n{\n  oColour = uColour;\n}\n";
    const char* attributes[1] = {"aPos"};
    const char* pVersion = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
    const bool es = pVersion && strncmp(pVersion, "OpenGL ES", 9) == 0;
    sDebugProgram = PortShader::BuildWithAttributes(gl, es, vs.c_str(), fs.c_str(), "render3d/debug", attributes, 1);
    if (!sDebugProgram.mOk)
    {
        return false;
    }
    PortPass3D::LookUpLight(gl, sDebugProgram, &sDebugLight);
    sDebugColour = PortShader::Uniform(gl, sDebugProgram, "uColour");
    return true;
}

// The last pick's triangle, filled and translucent, drawn over the world.
void DrawPickMarker(const GLFuncs& gl)
{
    if (!sPickMarkerSet || !BuildDebugProgram(gl))
    {
        return;
    }
    float verts[3][3];
    for (int c = 0; c < 3; c++)
    {
        for (int a = 0; a < 3; a++)
        {
            verts[c][a] = sPickMarker[c][a];
        }
    }
    UploadDebugLines(gl, 2, std::vector<float>(&verts[0][0], &verts[0][0] + 9));
    gl.glUseProgram(sDebugProgram.mId);
    PortPass3D::UploadLight(gl, sDebugLight);
    gl.glDisable(GL_CULL_FACE);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl.glDepthMask(GL_FALSE);
    gl.glUniform4f(sDebugColour, 0.10f, 1.00f, 0.30f, 0.65f);
    gl.glBindVertexArray(sDebugVao[2]);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(0);
    gl.glDepthMask(GL_TRUE);
    gl.glDisable(GL_BLEND);
}

void DrawDebugBoxes(const GLFuncs& gl)
{
    const char* pView = getenv("REG2_3D_DEBUGVIEW");
    if (!pView || !*pView)
    {
        return;
    }
    if (!BuildDebugProgram(gl))
    {
        return;
    }
    const bool batches = strstr(pView, "batches") != nullptr || strcmp(pView, "all") == 0;
    if (batches)
    {
        BuildBatchDebug(gl);
    }
    else if (!sDebugBuilt)
    {
        BuildDebugGeometry(gl);
    }
    if (sDebugVerts[0] == 0 && sDebugVerts[1] == 0 && sDebugVerts[2] == 0)
    {
        return;
    }
    gl.glUseProgram(sDebugProgram.mId);
    PortPass3D::UploadLight(gl, sDebugLight);
    gl.glDisable(GL_CULL_FACE);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl.glDepthMask(GL_FALSE);
    static const float kColours[3][4] = {
        {1.00f, 0.10f, 0.80f, 0.22f},  // cells with no geometry, and the batches drawn
        {1.00f, 0.15f, 0.10f, 0.30f},  // dropped by the view
        {1.00f, 0.85f, 0.10f, 0.30f},  // no texture
    };
    for (int slot = 0; slot < 3; slot++)
    {
        if (sDebugVerts[slot] == 0)
        {
            continue;
        }
        gl.glUniform4f(sDebugColour, kColours[slot][0], kColours[slot][1], kColours[slot][2], kColours[slot][3]);
        gl.glBindVertexArray(sDebugVao[slot]);
        gl.glDrawArrays(GL_TRIANGLES, 0, sDebugVerts[slot]);
    }
    gl.glBindVertexArray(0);
    gl.glDepthMask(GL_TRUE);
    gl.glDisable(GL_BLEND);
}
} // namespace

// REG2_3D_PICK=u,v: which triangle is on that pixel, and what state it is in. The view can only say "a wall is
// missing" or "that surface looks wrong"; this says which batch owns the pixel, its texture, and its UVs, so the
// answer is a fact rather than a guess from a screenshot. u and v are 0..1 across the frame, v from the top.
void PickScreen(float u, float v)
{
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    if (!camera.mValid || sPickFast.empty())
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
        for (size_t t = 0; t < sPickFast.size(); t++)
        {
            RawTriangle tri;
            DecodePickTriangle(sPickFast[t], &tri);
            float e1[3], e2[3];
            for (int a = 0; a < 3; a++)
            {
                e1[a] = tri.mWorld[1][a] - tri.mWorld[0][a];
                e2[a] = tri.mWorld[2][a] - tri.mWorld[0][a];
            }
            // Moller-Trumbore, both sides: a backface in the pick is as much of a finding as a front one. Only the
            // back of a one-sided face is not drawn, and not picked.
            const float pv[3] = {dir[1] * e2[2] - dir[2] * e2[1], dir[2] * e2[0] - dir[0] * e2[2],
                                 dir[0] * e2[1] - dir[1] * e2[0]};
            const float det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
            if (det < 1e-7f && (tri.mOneSided || det > -1e-7f))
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
        RawTriangle tri;
        DecodePickTriangle(sPickFast[static_cast<size_t>(best)], &tri);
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
                    sTextures.find(sBatchTexture[b]) == sTextures.end() ? "NOT UPLOADED" : "uploaded",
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
    if (!camera.mValid || sPickFast.empty())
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
    int bestIndex = -1;
    for (size_t t = 0; t < sPickFast.size(); t++)
    {
        RawTriangle tri;
        DecodePickTriangle(sPickFast[t], &tri);
        float e1[3], e2[3];
        for (int a = 0; a < 3; a++)
        {
            e1[a] = tri.mWorld[1][a] - tri.mWorld[0][a];
            e2[a] = tri.mWorld[2][a] - tri.mWorld[0][a];
        }
        const float pv[3] = {dir[1] * e2[2] - dir[2] * e2[1], dir[2] * e2[0] - dir[0] * e2[2],
                             dir[0] * e2[1] - dir[1] * e2[0]};
        const float det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
        if (det < 1e-7f && (tri.mOneSided || det > -1e-7f))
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
        bestIndex = static_cast<int>(t);
    }
    if (bestIndex < 0)
    {
        return false;
    }
    RawTriangle best;
    DecodePickTriangle(sPickFast[static_cast<size_t>(bestIndex)], &best);
    float e1[3], e2[3];
    for (int a = 0; a < 3; a++)
    {
        e1[a] = best.mWorld[1][a] - best.mWorld[0][a];
        e2[a] = best.mWorld[2][a] - best.mWorld[0][a];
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
    pOut->mTexture = best.mTexture;
    std::map<const void*, bool>::const_iterator holes = sTileHasHoles.find(best.mTexture);
    pOut->mAlpha = best.mAlpha && holes != sTileHasHoles.end() && holes->second;
    std::map<const void*, int>::const_iterator number = sTileNumber.find(best.mTexture);
    pOut->mTileNumber = number == sTileNumber.end() ? 0 : number->second;
    // Turn 680: the face itself — the bake's fill or the map's own face, the block face it belongs to (a hair inside
    // the block along the normal), the map's word and shape there, and the fill record that painted it.
    pOut->mBake = best.mBake;
    pOut->mOneSided = best.mOneSided;
    pOut->mDistance = bestT;
    int faceSide = 4;
    float px = pOut->mPoint[0], py = pOut->mPoint[1], pz = pOut->mPoint[2];
    const float ax = fabsf(pOut->mNormal[0]), ay = fabsf(pOut->mNormal[1]), az = fabsf(pOut->mNormal[2]);
    if (ax > ay && ax > az)
    {
        faceSide = pOut->mNormal[0] > 0.0f ? 1 : 0;
        px -= pOut->mNormal[0] * 0.05f;
    }
    else if (ay > az)
    {
        faceSide = pOut->mNormal[1] > 0.0f ? 3 : 2;
        py -= pOut->mNormal[1] * 0.05f;
    }
    else
    {
        faceSide = pOut->mNormal[2] > 0.0f ? 4 : 5;
        pz -= pOut->mNormal[2] * 0.05f;
    }
    const int fbx = static_cast<int>(floorf(px)), fby = static_cast<int>(floorf(py)),
              fbl = static_cast<int>(floorf(pz));
    pOut->mBlock[0] = fbx;
    pOut->mBlock[1] = fby;
    pOut->mBlock[2] = fbl;
    pOut->mSide = faceSide;
    if (fbx >= 0 && fbx < 256 && fby >= 0 && fby < 256 && fbl >= 0 && fbl < 8)
    {
        pOut->mMapWord = LookupMapWord(fbx, fby, fbl, faceSide);
        pOut->mSlope = LookupMapShape(fbx, fby, fbl);
        pOut->mHasFill = LookupFill(fbx, fby, fbl, faceSide, &pOut->mFillTile, &pOut->mFillRotation,
                                    &pOut->mFillFlip, pOut->mFillKind, sizeof(pOut->mFillKind));
    }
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
// Whether one water block (4x4 cells, corners on the surface plane) is inside the view volume, with its closest
// corner's distance squared out for the caller's fog reach test.
static bool WaterBlockInView(const PortPass3D::Camera& camera, size_t i, float* pClosest)
{
    const float waterZ = sWaterSurfaceZ;
    const float tanX = camera.mTanHalfFov * camera.mAspect;
    const float tanY = camera.mTanHalfFov;
    static const float kMargin = 0.08f;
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
    if (pClosest)
    {
        *pClosest = closest;
    }
    return !(nearest < -1.0f || rightmost < -kMargin || leftmost < -kMargin || topmost < -kMargin ||
             bottommost < -kMargin);
}

bool WaterInView()
{
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    if (!camera.mValid || sWaterBlocks.empty())
    {
        return true;
    }
    if (sWaterSurfaceZ < -100.0f)
    {
        return false;
    }
    // The world is drawn with fog to 220 cells: water past that is not on the screen whatever the frustum says.
    static const float kReach = 220.0f;
    for (size_t i = 0; i < sWaterBlocks.size(); i++)
    {
        float closest = 0.0f;
        if (!WaterBlockInView(camera, i, &closest) || closest > kReach * kReach)
        {
            continue;
        }
        return true;
    }
    return false;
}

// Turn 597: whether water that is in the view volume is actually on screen — a canal behind a row of houses passes
// WaterInView. The frame asks this to pick the mirror plane for a wet street: a puddle lies on the street plane, and
// in a level whose streets sit a level above the canals a mirror taken across the water shows the puddles a street a
// level up its own underside. Five rays per block (its centre and four corners on the surface) through the
// solid-cell bits the world draw culls with; one clear ray is enough.
bool WaterVisible()
{
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    if (!camera.mValid || sWaterBlocks.empty())
    {
        return true;
    }
    if (sWaterSurfaceZ < -100.0f)
    {
        return false;
    }
    static const float kReach = 220.0f;
    for (size_t i = 0; i < sWaterBlocks.size(); i++)
    {
        float closest = 0.0f;
        if (!WaterBlockInView(camera, i, &closest) || closest > kReach * kReach)
        {
            continue;
        }
        if (sSolidBits.empty())
        {
            return true;
        }
        const int bx = sWaterBlocks[i] & 63;
        const int by = sWaterBlocks[i] >> 6;
        const float x0 = static_cast<float>(bx * 4), y0 = static_cast<float>(by * 4);
        for (int probe = 0; probe < 5; probe++)
        {
            const float wx = probe == 0 ? x0 + 2.0f : (probe & 1 ? x0 + 0.5f : x0 + 3.5f);
            const float wy = probe == 0 ? y0 + 2.0f : (probe & 2 ? y0 + 0.5f : y0 + 3.5f);
            const float dx = wx - camera.mEye.mX, dy = wy - camera.mEye.mY, dz = sWaterSurfaceZ - camera.mEye.mZ;
            const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
            const int steps = dist > 90.0f ? 90 : static_cast<int>(dist / 0.5f);
            bool blocked = false;
            for (int k = 1; k < steps && !blocked; k++)
            {
                const float t = static_cast<float>(k) / static_cast<float>(steps) * (dist - 0.5f);
                const int cx = static_cast<int>(floorf(camera.mEye.mX + dx / dist * t));
                const int cy = static_cast<int>(floorf(camera.mEye.mY + dy / dist * t));
                const int level = static_cast<int>(floorf(camera.mEye.mZ + dz / dist * t));
                if (cx < 0 || cy < 0 || level < 0 || cx > 255 || cy > 255 || level > 7)
                {
                    continue;
                }
                const size_t cell =
                    (static_cast<size_t>(level) * 256u + static_cast<size_t>(cy)) * 256u + static_cast<size_t>(cx);
                blocked = (sSolidBits[cell >> 3] & (1u << (cell & 7))) != 0;
            }
            if (!blocked)
            {
                return true;
            }
        }
    }
    return false;
}

// REG2_3D_NOCLUSTER=1: comparison switch — the cluster gates off, the per-batch tests alone (what the draws did
// before the hierarchy), so the gate's saving can be measured against the same frame.
bool ClusterGatesOff()
{
    static const bool sOff = getenv("REG2_3D_NOCLUSTER") != nullptr;
    return sOff;
}

// Turn 871: the culling hierarchy, built once with the batches: the level's batches grouped by the cell their
// centres fall in (the grid the bake clustered by — a 32-cell cell holds a tile, 12-40 batches). Cluster boxes are
// the union of their batches' boxes, so a pass tests a few hundred cluster boxes instead of ten thousand batch boxes.
void BuildClusters()
{
    sClusters.clear();
    sClusterBatches.clear();
    sBatchCluster.assign(sBatches.size(), 0);
    if (sBatches.empty())
    {
        return;
    }
    struct Group
    {
        float mMin[3];
        float mMax[3];
        std::vector<int> mBatches;
    };
    std::map<int, Group> groups;
    for (size_t i = 0; i < sBatches.size(); i++)
    {
        const Batch& b = sBatches[i];
        const int cx = static_cast<int>(floorf(b.mCentre[0])) >> sClusterGridShift;
        const int cy = static_cast<int>(floorf(b.mCentre[1])) >> sClusterGridShift;
        const int key = ((cy & 0xFFF) << 12) | (cx & 0xFFF);
        std::map<int, Group>::iterator it = groups.find(key);
        if (it == groups.end())
        {
            Group g;
            for (int a = 0; a < 3; a++)
            {
                g.mMin[a] = b.mMin[a];
                g.mMax[a] = b.mMax[a];
            }
            g.mBatches.push_back(static_cast<int>(i));
            groups.insert(std::make_pair(key, g));
        }
        else
        {
            Group& g = it->second;
            for (int a = 0; a < 3; a++)
            {
                g.mMin[a] = b.mMin[a] < g.mMin[a] ? b.mMin[a] : g.mMin[a];
                g.mMax[a] = b.mMax[a] > g.mMax[a] ? b.mMax[a] : g.mMax[a];
            }
            g.mBatches.push_back(static_cast<int>(i));
        }
    }
    sClusters.reserve(groups.size());
    for (std::map<int, Group>::const_iterator it = groups.begin(); it != groups.end(); ++it)
    {
        const Group& g = it->second;
        Cluster c;
        for (int a = 0; a < 3; a++)
        {
            c.mMin[a] = g.mMin[a];
            c.mMax[a] = g.mMax[a];
            c.mCentre[a] = (g.mMin[a] + g.mMax[a]) * 0.5f;
        }
        const float dx = c.mMax[0] - c.mMin[0], dy = c.mMax[1] - c.mMin[1], dz = c.mMax[2] - c.mMin[2];
        c.mRadius = 0.5f * sqrtf(dx * dx + dy * dy + dz * dz);
        c.mFirst = static_cast<int>(sClusterBatches.size());
        c.mCount = static_cast<int>(g.mBatches.size());
        const unsigned short index = static_cast<unsigned short>(sClusters.size());
        for (size_t k = 0; k < g.mBatches.size(); k++)
        {
            sClusterBatches.push_back(g.mBatches[k]);
            sBatchCluster[static_cast<size_t>(g.mBatches[k])] = index;
        }
        sClusters.push_back(c);
    }
    sCullViewValid = false;
    sClusterShadow.clear();
    if (getenv("REG2_3D_CULLDBG"))
    {
        fprintf(stderr, "[cull] %d batches in %d clusters\n", static_cast<int>(sBatches.size()),
                static_cast<int>(sClusters.size()));
    }
}

// Turn 871: the occluders — the map's solid mass (the bake's mass bits: a flat block sitting on solid ground, so a
// block's body and not its roof, a bridge deck or a ramp), greedy-meshed into boxes once per bake. A box's side is
// capped at 8 cells: a wall run of 40 cells would give one box whose far corner depth is 40 cells away, and the
// occlusion grid stores one depth per screen tile — a box has to be local for its depth to mean anything.
void BuildOccluders()
{
    sOccludersBuilt = true;
    sOccluders.clear();
    if (sMassBits.size() * 8u != 8u * 256u * 256u)
    {
        return;
    }
    std::vector<unsigned char> used(8u * 256u * 256u, 0);
    const auto mass = [&](int x, int y, int z) {
        const size_t index = (static_cast<size_t>(z) * 256u + static_cast<size_t>(y)) * 256u + static_cast<size_t>(x);
        return (sMassBits[index >> 3] & (1u << (index & 7))) != 0 && !used[index];
    };
    const int kMaxSide = 8;
    for (int z = 0; z < 8; z++)
    {
        for (int y = 0; y < 256; y++)
        {
            for (int x = 0; x < 256; x++)
            {
                if (!mass(x, y, z))
                {
                    continue;
                }
                int x1 = x;
                while (x1 + 1 < 256 && x1 + 1 - x < kMaxSide && mass(x1 + 1, y, z))
                {
                    x1++;
                }
                int y1 = y;
                for (;;)
                {
                    if (y1 + 1 >= 256 || y1 + 1 - y >= kMaxSide)
                    {
                        break;
                    }
                    bool full = true;
                    for (int xx = x; xx <= x1 && full; xx++)
                    {
                        full = mass(xx, y1 + 1, z);
                    }
                    if (!full)
                    {
                        break;
                    }
                    y1++;
                }
                int z1 = z;
                for (;;)
                {
                    if (z1 + 1 >= 8 || z1 + 1 - z >= kMaxSide)
                    {
                        break;
                    }
                    bool full = true;
                    for (int yy = y; yy <= y1 && full; yy++)
                    {
                        for (int xx = x; xx <= x1 && full; xx++)
                        {
                            full = mass(xx, yy, z1 + 1);
                        }
                    }
                    if (!full)
                    {
                        break;
                    }
                    z1++;
                }
                for (int zz = z; zz <= z1; zz++)
                {
                    for (int yy = y; yy <= y1; yy++)
                    {
                        for (int xx = x; xx <= x1; xx++)
                        {
                            used[(static_cast<size_t>(zz) * 256u + static_cast<size_t>(yy)) * 256u + static_cast<size_t>(xx)] = 1;
                        }
                    }
                }
                Occluder oc;
                oc.mMin[0] = static_cast<float>(x);
                oc.mMin[1] = static_cast<float>(y);
                oc.mMin[2] = static_cast<float>(z);
                oc.mMax[0] = static_cast<float>(x1 + 1);
                oc.mMax[1] = static_cast<float>(y1 + 1);
                oc.mMax[2] = static_cast<float>(z1 + 1);
                for (int a = 0; a < 3; a++)
                {
                    oc.mCentre[a] = (oc.mMin[a] + oc.mMax[a]) * 0.5f;
                }
                const float dx = oc.mMax[0] - oc.mMin[0], dy = oc.mMax[1] - oc.mMin[1], dz = oc.mMax[2] - oc.mMin[2];
                oc.mRadius = 0.5f * sqrtf(dx * dx + dy * dy + dz * dz);
                sOccluders.push_back(oc);
            }
        }
    }
    if (getenv("REG2_3D_CULLDBG"))
    {
        fprintf(stderr, "[cull] occluders: %d boxes of solid mass\n", static_cast<int>(sOccluders.size()));
    }
}

// Turn 871: the per-view cull state, built once for a view: which clusters the view can see, and the occlusion grid
// (PortCull3D) the solid mass fills. A pass then asks the cluster gate per batch and the grid for what the mass
// covers. The view changes every frame the camera moves, so the grid is rebuilt with it; the cost is the cluster
// box tests and the occluders the view holds (REG2_3D_CULLDBG prints the numbers).
void EnsureViewCullForView(const PortCull3D::View& view)
{
    if (sCullViewValid && PortCull3D::SameView(view, sCullView))
    {
        return;
    }
    sCullView = view;
    sCullViewValid = true;
    sClusterView.clear();
    sCullClustersVisible = 0;
    sCullOccluders = 0;
    sCullMs = 0.0;
    PortCull3D::OcclusionReset(view);
    if (!view.mValid)
    {
        return;
    }
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    sClusterView.assign(sClusters.size(), 0);
    for (size_t c = 0; c < sClusters.size(); c++)
    {
        const Cluster& cl = sClusters[c];
        if (PortCull3D::BoxInView(view, cl.mMin, cl.mMax, cl.mRadius))
        {
            sClusterView[c] = 1;
            sCullClustersVisible++;
        }
    }
    if (PortCull3D::OcclusionEnabled())
    {
        if (!sOccludersBuilt)
        {
            BuildOccluders();
        }
        for (size_t i = 0; i < sOccluders.size(); i++)
        {
            const Occluder& oc = sOccluders[i];
            if (!PortCull3D::SphereInView(view, oc.mCentre, oc.mRadius))
            {
                continue;
            }
            PortCull3D::OcclusionAddOccluder(oc.mMin, oc.mMax);
        }
        sCullOccluders = PortCull3D::OccludersAdded();
    }
    sCullMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void EnsureViewCull()
{
    EnsureViewCullForView(PortCull3D::CurrentView());
}

int CullAudit(const float eye[3], float yaw, float pitch, float tanX, float tanY, CullAuditResult* pOut)
{
    *pOut = CullAuditResult();
    if (sAuditVertices.empty())
    {
        return -1;
    }
    PortCull3D::View view = {};
    view.mValid = true;
    view.mTanX = tanX;
    view.mTanY = tanY;
    const float cp = cosf(pitch), sp = sinf(pitch), cy = cosf(yaw), sy = sinf(yaw);
    // The basis BuildCameraBasis (frame3d.cpp) makes: right is up x forward in the map's handedness.
    const float fwd[3] = {sy * cp, cy * cp, sp}, right[3] = {-cy, sy, 0.0f}, up[3] = {-sy * sp, -cy * sp, cp};
    for (int a = 0; a < 3; a++)
    {
        view.mEye[a] = eye[a];
        view.mFwd[a] = fwd[a];
        view.mRight[a] = right[a];
        view.mUp[a] = up[a];
    }
    EnsureViewCullForView(view);
    const int kW = 192, kH = 108;
    static float sDepth[kW * kH];
    static int sOwner[kW * kH];
    std::fill(sDepth, sDepth + kW * kH, 1e30f);
    std::fill(sOwner, sOwner + kW * kH, -1);
    const float kNear = 0.02f;
    for (int pass = 0; pass < 2; pass++) // the opaque batches, then the cut-out ones in front of them
    {
        for (size_t b = 0; b < sBatches.size(); b++)
        {
            const Batch& batch = sBatches[b];
            if (sBatchAlpha[b] != (pass == 1))
            {
                continue;
            }
            for (int v = 0; v + 2 < batch.mVertexCount; v += 3)
            {
                const Vertex* pV = &sAuditVertices[static_cast<size_t>(batch.mFirst + v)];
                float in[3][3];
                bool ahead = false;
                for (int c = 0; c < 3; c++)
                {
                    const float d[3] = {pV[c].mPos[0] - eye[0], pV[c].mPos[1] - eye[1], pV[c].mPos[2] - eye[2]};
                    in[c][0] = d[0] * right[0] + d[1] * right[1] + d[2] * right[2];
                    in[c][1] = d[0] * up[0] + d[1] * up[1] + d[2] * up[2];
                    in[c][2] = d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2];
                    ahead = ahead || in[c][2] > kNear;
                }
                if (!ahead)
                {
                    continue;
                }
                // Against the near plane, then a fan of at most two triangles.
                float poly[4][3];
                int n = 0;
                for (int c = 0; c < 3; c++)
                {
                    const float* pA = in[c];
                    const float* pB = in[(c + 1) % 3];
                    if (pA[2] > kNear)
                    {
                        memcpy(poly[n++], pA, sizeof(poly[0]));
                    }
                    if ((pA[2] > kNear) != (pB[2] > kNear))
                    {
                        const float t = (kNear - pA[2]) / (pB[2] - pA[2]);
                        for (int a = 0; a < 3; a++)
                        {
                            poly[n][a] = pA[a] + (pB[a] - pA[a]) * t;
                        }
                        n++;
                    }
                }
                float px[4], py[4], pw[4];
                for (int c = 0; c < n; c++)
                {
                    pw[c] = 1.0f / poly[c][2];
                    px[c] = (0.5f + 0.5f * poly[c][0] * pw[c] / tanX) * kW;
                    py[c] = (0.5f - 0.5f * poly[c][1] * pw[c] / tanY) * kH;
                }
                for (int k = 1; k + 1 < n; k++)
                {
                    const int i1 = k, i2 = k + 1;
                    const float area = (px[i1] - px[0]) * (py[i2] - py[0]) - (px[i2] - px[0]) * (py[i1] - py[0]);
                    if (fabsf(area) < 1e-6f)
                    {
                        continue;
                    }
                    const int x0 = static_cast<int>(fmaxf(0.0f, floorf(fminf(px[0], fminf(px[i1], px[i2])))));
                    const int x1 = static_cast<int>(fminf(kW - 1.0f, floorf(fmaxf(px[0], fmaxf(px[i1], px[i2])))));
                    const int y0 = static_cast<int>(fmaxf(0.0f, floorf(fminf(py[0], fminf(py[i1], py[i2])))));
                    const int y1 = static_cast<int>(fminf(kH - 1.0f, floorf(fmaxf(py[0], fmaxf(py[i1], py[i2])))));
                    for (int y = y0; y <= y1; y++)
                    {
                        for (int x = x0; x <= x1; x++)
                        {
                            const float qx = x + 0.5f, qy = y + 0.5f;
                            const float w1 = ((qx - px[0]) * (py[i2] - py[0]) - (px[i2] - px[0]) * (qy - py[0])) / area;
                            const float w2 = ((px[i1] - px[0]) * (qy - py[0]) - (qx - px[0]) * (py[i1] - py[0])) / area;
                            if (w1 < 0.0f || w2 < 0.0f || w1 + w2 > 1.0f)
                            {
                                continue;
                            }
                            const float depth = 1.0f / (pw[0] + w1 * (pw[i1] - pw[0]) + w2 * (pw[i2] - pw[0]));
                            // A hair of depth: a face behind another in the same plane is no loss.
                            if (depth < sDepth[y * kW + x] - 0.03f)
                            {
                                sDepth[y * kW + x] = depth;
                                sOwner[y * kW + x] = static_cast<int>(b);
                            }
                        }
                    }
                }
            }
        }
    }
    std::vector<unsigned char> drop(sBatches.size(), 0);
    for (size_t b = 0; b < sBatches.size(); b++)
    {
        const Batch& batch = sBatches[b];
        drop[b] = !BatchInViewCluster(static_cast<int>(b))                                          ? 1
                  : !PortCull3D::BoxInView(view, batch.mMin, batch.mMax, batch.mRadius)             ? 2
                  : PortCull3D::OcclusionActive() && PortCull3D::BoxOccluded(batch.mMin, batch.mMax, batch.mRadius) ? 3
                                                                                                    : 0;
        pOut->mDrawn += drop[b] == 0;
        pOut->mOccluded += drop[b] == 3;
    }
    for (int i = 0; i < kW * kH; i++)
    {
        if (sOwner[i] >= 0 && drop[static_cast<size_t>(sOwner[i])])
        {
            pOut->mLost[drop[static_cast<size_t>(sOwner[i])] - 1]++;
        }
        pOut->mEmptyBelow += sOwner[i] < 0 && i >= kW * (kH * 2 / 3);
    }
    sCullViewValid = false;
    return pOut->mLost[0] + pOut->mLost[1] + pOut->mLost[2];
}

void EnsureViewCullFor(const float eye[3], const float right[3], const float up[3], const float fwd[3], float tanX,
                       float tanY)
{
    // The Vulkan shot carries its own copy of the frame's camera rows; its view is built here, and the cull state
    // is the same one the GL passes read (the view is the frame's own, so it is rebuilt only when it changes).
    const PortCull3D::View& current = PortCull3D::CurrentView();
    PortCull3D::View view = current;
    for (int i = 0; i < 3; i++)
    {
        view.mEye[i] = eye[i];
        view.mRight[i] = right[i];
        view.mUp[i] = up[i];
        view.mFwd[i] = fwd[i];
    }
    view.mTanX = tanX > 1e-4f ? tanX : 1e-4f;
    view.mTanY = tanY > 1e-4f ? tanY : 1e-4f;
    view.mValid = true;
    if (PortCull3D::SameView(view, current))
    {
        EnsureViewCull();
        return;
    }
    EnsureViewCullForView(view);
}

// The GL shadow passes' cluster gate: a cluster whose box is entirely outside the light's reach cannot cast into the
// map (the shadow map is a box around the light's centre, the sun's pass a 96-cell one, a lamp's its own pool).
void PrepareShadowClustersBox(const float centre[3], float reach)
{
    sClusterShadow.assign(sClusters.size(), 0);
    if (!(reach > 0.0f))
    {
        std::fill(sClusterShadow.begin(), sClusterShadow.end(), static_cast<unsigned char>(1));
        return;
    }
    const float reach2 = reach * reach;
    for (size_t c = 0; c < sClusters.size(); c++)
    {
        const Cluster& cl = sClusters[c];
        float distance2 = 0.0f;
        for (int a = 0; a < 3; a++)
        {
            const float clamped = centre[a] < cl.mMin[a] ? cl.mMin[a]
                                                         : (centre[a] > cl.mMax[a] ? cl.mMax[a] : centre[a]);
            const float d = clamped - centre[a];
            distance2 += d * d;
        }
        sClusterShadow[c] = distance2 > reach2 ? 0 : 1;
    }
}

// The Vulkan shadow passes' gate: that pass tests a batch by its centre against reach + the batch's radius, so the
// cluster gate has to keep every cluster whose centre is within reach + the widest radius the cluster can hold (its
// diagonal), or it would drop a batch the pass itself kept.
void PrepareShadowClustersSphere(const float centre[3], float reach)
{
    sClusterShadow.assign(sClusters.size(), 0);
    for (size_t c = 0; c < sClusters.size(); c++)
    {
        const Cluster& cl = sClusters[c];
        const float dx = cl.mCentre[0] - centre[0];
        const float dy = cl.mCentre[1] - centre[1];
        const float dz = cl.mCentre[2] - centre[2];
        const float limit = reach + 2.0f * cl.mRadius;
        sClusterShadow[c] = dx * dx + dy * dy + dz * dz > limit * limit ? 0 : 1;
    }
}

bool BatchInViewCluster(int index)
{
    if (sClusterView.empty() || index < 0 || static_cast<size_t>(index) >= sBatchCluster.size())
    {
        return true;
    }
    return sClusterView[sBatchCluster[static_cast<size_t>(index)]] != 0;
}

bool BatchInShadowCluster(int index)
{
    if (sClusterShadow.empty() || index < 0 || static_cast<size_t>(index) >= sBatchCluster.size())
    {
        return true;
    }
    return sClusterShadow[sBatchCluster[static_cast<size_t>(index)]] != 0;
}

namespace
{
float BoxDistance2(const float eye[3], const Batch& batch)
{
    float sum = 0.0f;
    for (int a = 0; a < 3; a++)
    {
        const float d = eye[a] < batch.mMin[a] ? batch.mMin[a] - eye[a]
                                               : (eye[a] > batch.mMax[a] ? eye[a] - batch.mMax[a] : 0.0f);
        sum += d * d;
    }
    return sum;
}

// Turn 1089: the view's depth before its colour. The batches go in the order of their tiles, not of their distance, and
// the full shader may discard, so a chip shades a wall and then the wall in front of it. With the opaque world's depth
// there first, every pixel is lit once: the depth program is a handful of instructions, the lit one hundreds, and it
// changes no texture between two opaque batches. Leaves the answers of the culling in sBatchSeen. REG2_3D_DEPTHFIRST=0:
// without it. False: not drawn, and the colour pass is to do its own culling.
bool DepthFirst(const GLFuncs& gl)
{
    const char* pSwitch = getenv("REG2_3D_DEPTHFIRST");
    // The debug switches that leave batches out of the picture leave them in the depth.
    static const bool sDebugged = getenv("REG2_3D_SOLOBATCH") || getenv("REG2_3D_SKIPTILE") || getenv("REG2_3D_OCCLUDE") ||
                                  getenv("REG2_3D_NOCULL");
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    if (!sDepthProgram.mOk || (pSwitch && *pSwitch == '0') || sDebugged || !camera.mValid)
    {
        return false;
    }
    EnsureViewCull();
    const bool topDown = PortPass3D::TopDownFrame();
    const char* pNoBake = getenv("REG2_3D_NOBAKE");
    const bool noBake = (topDown && !getenv("REG2_3D_TOPDOWNBAKE")) || (pNoBake && atoi(pNoBake) != 0);
    const float farCull = PortPass3D::WorldFarCut();
    const float eye[3] = {camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ};
    const bool clusters = sClusterBatches.size() == sBatches.size() && !ClusterGatesOff() && !sClusterView.empty();
    const bool occlude = PortCull3D::OcclusionActive() && !topDown;
    gl.glUseProgram(sDepthProgram.mId);
    PortPass3D::UploadLight(gl, sDepthLight);
    gl.glUniform1f(uDepthShadowPass, 0.0f);
    gl.glUniform1f(uDepthAlphaTest, 0.0f);
    gl.glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    gl.glDepthMask(GL_TRUE);
    gl.glDepthFunc(GL_LESS);
    gl.glBindVertexArray(sVao);
    DrawRun run(gl);
    sBatchSeen.assign(sBatches.size(), 0);
    sOccludedBatches = 0;
    for (size_t i = 0; i < sBatches.size(); i++)
    {
        const Batch& batch = sBatches[i];
        if ((noBake && i < sBatchBake.size() && sBatchBake[i]) || (clusters && !sClusterView[sBatchCluster[i]]) ||
            (farCull > 0.0f && BoxDistance2(eye, batch) > farCull * farCull) ||
            !PortCull3D::BoxInView(PortCull3D::CurrentView(), batch.mMin, batch.mMax, batch.mRadius))
        {
            continue;
        }
        if (occlude && PortCull3D::BoxOccluded(batch.mMin, batch.mMax, batch.mRadius))
        {
            sOccludedBatches++;
            continue;
        }
        sBatchSeen[i] = 1;
        // A cut-out tile needs its picture to know its shape: the colour pass draws those as it always did.
        if (!sBatchAlpha[i])
        {
            sBatchSeen[i] = 2;
            run.Add(batch);
        }
    }
    run.Flush();
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    return true;
}
} // namespace

void Draw(const GLFuncs& gl)
{
    if (sBatches.empty() || !sProgram.mOk)
    {
        return;
    }
    ResolveBatchTextures();
    // A depth pass (the sun's/moon's box, a lamp's tile) draws with the tiny depth-only pair when it built: no
    // shading, no derivative work and none of the full program's uniforms. The full shader's own early return stays
    // as the fallback.
    const bool depthProgram = (PortPass3D::ShadowPass() || PortPass3D::LampShadowPass()) && sDepthProgram.mOk;
    if (depthProgram)
    {
        gl.glUseProgram(sDepthProgram.mId);
        PortPass3D::UploadLight(gl, sDepthLight);
        gl.glUniform1f(uDepthShadowPass, PortPass3D::ShadowPass() ? 1.0f : 2.0f);
        EnsureTileSampler(gl);
        gl.glBindSampler(0, sTileSampler);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindSampler(1, 0);
        gl.glBindSampler(4, 0);
        gl.glBindSampler(7, 0);
        gl.glBindVertexArray(sVao);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glEnableVertexAttribArray(0);
        gl.glEnableVertexAttribArray(1);
        gl.glEnableVertexAttribArray(2);
        gl.glEnableVertexAttribArray(3);
        GLuint boundTexture = static_cast<GLuint>(~0u);
        float alphaTestState = -1.0f;
        DrawRun run(gl);
        int drawn = 0;
        int culled = 0;
        const PortPass3D::Camera& camera = PortPass3D::GetCamera();
        static const bool sNoCullDepth = getenv("REG2_3D_NOCULL") != nullptr;
        const bool lampPass = PortPass3D::LampShadowPass();
        const bool shadowCull = camera.mValid && !sNoCullDepth;
        const PortPass3D::Vec3 shadowCentre = lampPass ? PortPass3D::LampShadowCentre() : PortPass3D::ShadowCentre();
        const float shadowReach = lampPass ? PortPass3D::LampShadowReach() : PortPass3D::ShadowExtent() + 8.0f;
        // Turn 871: the cluster gate first: one test drops the whole cluster of a batch that is out of the light's
        // reach. This path tests a batch by its centre against the reach plus its own radius, so the gate uses the
        // same rule (a cluster is kept when its centre is within the reach plus twice its own diagonal — the batch
        // rule with the widest radius a cluster can hold).
        const float shadowCentreArray[3] = {shadowCentre.mX, shadowCentre.mY, shadowCentre.mZ};
        if (shadowCull)
        {
            PrepareShadowClustersSphere(shadowCentreArray, shadowReach);
        }
        const bool clusterShadowOn =
            sClusterBatches.size() == sBatches.size() && !sClusterShadow.empty() && !ClusterGatesOff();
        // Turn 612: the top-down 3D frame is the game's own 2D picture — the faces the bake added (collision
        // walls, road slabs, undersides) do not exist there, not even as shadow casters.
        // Turn 629: REG2_3D_NOBAKE=1 hides every face the bake added in the 3D view too (read every frame, so the
        // `env` command flips it while the game runs: the map with and without the editor's edits).
        const char* pNoBake = getenv("REG2_3D_NOBAKE");
        const bool bakeHidden = pNoBake != nullptr && *pNoBake != '\0' && atoi(pNoBake) != 0;
        const bool topDownDepth =
            (PortPass3D::TopDownFrame() && getenv("REG2_3D_TOPDOWNBAKE") == nullptr) || bakeHidden;
        for (std::size_t i = 0; i < sBatches.size(); i++)
        {
            if (topDownDepth && i < sBatchBake.size() && sBatchBake[i])
            {
                culled++;
                continue;
            }
            if (shadowCull)
            {
                if (clusterShadowOn && !sClusterShadow[sBatchCluster[i]])
                {
                    culled++;
                    continue;
                }
                const Batch& batch = sBatches[i];
                const float dx = batch.mCentre[0] - shadowCentre.mX;
                const float dy = batch.mCentre[1] - shadowCentre.mY;
                const float dz = batch.mCentre[2] - shadowCentre.mZ;
                const float reach = shadowReach + batch.mRadius;
                if (dx * dx + dy * dy + dz * dz > reach * reach)
                {
                    culled++;
                    continue;
                }
            }
            drawn++;
            // Turn 1151: only a cut-out reads its picture here, so the solid tiles need none bound and run on in one draw
            // (the first is bound whatever it is: the unit must not hold the map being drawn).
            const GLuint texture = sBatchGl[i];
            if (texture != boundTexture && (sBatchAlpha[i] || boundTexture == static_cast<GLuint>(~0u)))
            {
                run.Flush();
                gl.glBindTexture(GL_TEXTURE_2D, texture);
                boundTexture = texture;
            }
            const float alphaTest = sBatchAlpha[i] ? 1.0f : 0.0f;
            if (alphaTest != alphaTestState)
            {
                run.Flush();
                gl.glUniform1f(uDepthAlphaTest, alphaTest);
                alphaTestState = alphaTest;
            }
            run.Add(sBatches[i]);
        }
        run.Flush();
        gl.glBindVertexArray(0);
        if (getenv("REG2_3D_CULLDBG"))
        {
            static int sDepthPasses;
            static int sDepthDrawn[2];
            static int sDepthCulled[2];
            const int kind = lampPass ? 1 : 0;
            sDepthDrawn[kind] += drawn;
            sDepthCulled[kind] += culled;
            if (++sDepthPasses >= 120)
            {
                fprintf(stderr, "[cull] depth passes: sun %d drawn / %d culled, lamp %d drawn / %d culled\n",
                        sDepthDrawn[0], sDepthCulled[0], sDepthDrawn[1], sDepthCulled[1]);
                sDepthPasses = 0;
                sDepthDrawn[0] = sDepthDrawn[1] = 0;
                sDepthCulled[0] = sDepthCulled[1] = 0;
            }
        }
        if (PortPass3D::ShadowPass())
        {
            sShadowDrawn = drawn;
            sShadowDropped = culled;
        }
        return;
    }
    const bool depthFirst = !PortPass3D::ShadowPass() && !PortPass3D::LampShadowPass() &&
                            !PortPass3D::ReflectionClipOn() && DepthFirst(gl);
    if (depthFirst)
    {
        gl.glDepthFunc(GL_LEQUAL);
    }
    gl.glUseProgram(sProgram.mId);
    PortPass3D::UploadLight(gl, sLight);
    const bool shadowPass = PortPass3D::ShadowPass();
    const bool lampPass = PortPass3D::LampShadowPass();
    const bool reflectionPass = PortPass3D::ReflectionClipOn();
    gl.glUniform1f(uShadowPass, shadowPass ? 1.0f : (lampPass ? 2.0f : 0.0f));
    {
        const char* pCutView = getenv("REG2_3D_CUTVIEW");
        gl.glUniform1f(uCutView, pCutView ? static_cast<float>(atof(pCutView)) : 0.0f);
        static const bool sPosView = getenv("REG2_3D_POSVIEW") != NULL;
        gl.glUniform1f(uPosView, sPosView ? 1.0f : 0.0f);
    }
    static const bool sShadowView = getenv("REG2_3D_SHADOWVIEW") != nullptr;
    // Every switch is read once: getenv walks the whole environment block, and this draw runs two passes a frame.
    static const bool sNoCull = getenv("REG2_3D_NOCULL") != nullptr;
    gl.glUniform1f(uShadowView, sShadowView ? 1.0f : 0.0f);
    static const float sLampShadowView = getenv("REG2_3D_LAMPSHADOWVIEW")
                                             ? static_cast<float>(atof(getenv("REG2_3D_LAMPSHADOWVIEW")))
                                             : 0.0f;
    gl.glUniform1f(uLampShadowView, sLampShadowView);
    gl.glBindSampler(1, 0);
    gl.glActiveTexture(GL_TEXTURE1);
    gl.glBindTexture(GL_TEXTURE_2D, PortPass3D::ShadowPass() ? 0 : PortPass3D::ShadowTexture());
    // The lamp's map on its own unit (4): the tiles keep 0 for the art, and the models use 1..3.
    gl.glBindSampler(4, 0);
    gl.glActiveTexture(GL_TEXTURE4);
    gl.glBindTexture(GL_TEXTURE_2D,
                     (PortPass3D::ShadowPass() || PortPass3D::LampShadowPass()) ? 0 : PortPass3D::LampShadowTexture());
    // The near sun map (the 3D view's tight cascade) on unit 7.
    gl.glBindSampler(7, 0);
    gl.glActiveTexture(GL_TEXTURE7);
    gl.glBindTexture(GL_TEXTURE_2D,
                     (PortPass3D::ShadowPass() || PortPass3D::LampShadowPass()) ? 0 : PortPass3D::ShadowNearTexture());
    // The water specular map (SceneWater in the shared core) on unit 8, next to the other textures the world shader
    // reads; the models pass uses 0..3, so 8 is this pass's own.
    gl.glBindSampler(PortScene::kWaterSpecMapUnit, 0);
    gl.glActiveTexture(GL_TEXTURE0 + PortScene::kWaterSpecMapUnit);
    gl.glBindTexture(GL_TEXTURE_2D, PortScene::WaterSpecularMap(gl));
    gl.glUniform1i(uWaterSpecMap, PortScene::kWaterSpecMapUnit);
    // The water's planar reflection on unit 9 (the 3D pass renders it from the mirrored camera before this pass).
    gl.glBindSampler(9, 0);
    gl.glActiveTexture(GL_TEXTURE9);
    gl.glBindTexture(GL_TEXTURE_2D, PortPass3D::ReflectionTexture());
    gl.glUniform1i(uReflectionTex, 9);
    int screenW = 0, screenH = 0;
    PortPass3D::ScreenSize(&screenW, &screenH);
    gl.glUniform2f(uScreenSize, screenW > 0 ? static_cast<float>(screenW) : 1.0f,
                   screenH > 0 ? static_cast<float>(screenH) : 1.0f);
    gl.glUniform1f(uReflectionOn, PortPass3D::ReflectionAvailable() ? 1.0f : 0.0f);
    gl.glUniform1f(uMirrorZ, PortPass3D::MirrorZ());
    gl.glUniform1f(uReflectionClipOn, PortPass3D::ReflectionClipOn() ? 1.0f : 0.0f);
    gl.glUniform1f(uReflectionClipZ, PortPass3D::ReflectionClipZ());
    // The baked ambient occlusion volumes the top-down view samples (GLRenderer::SetOcclusion), on units 10 and 11:
    // the 3D world's own AO (SceneOcclusion in port/3D/shader/lighting.glsl) reads the very same volumes.
    {
        unsigned int aoSides = 0;
        unsigned int aoUp = 0;
        float aoStrength = 0.0f;
        float aoGrid[3] = {1.0f, 1.0f, 1.0f};
        PortPass3D::AoVolumes(&aoSides, &aoUp, &aoStrength, aoGrid);
        gl.glBindSampler(10, 0);
        gl.glActiveTexture(GL_TEXTURE10);
        gl.glBindTexture(GL_TEXTURE_3D, aoSides);
        gl.glBindSampler(11, 0);
        gl.glActiveTexture(GL_TEXTURE11);
        gl.glBindTexture(GL_TEXTURE_3D, aoUp);
        gl.glUniform1i(uAoSides, 10);
        gl.glUniform1i(uAoUp, 11);
        gl.glUniform3f(uAoGrid, aoGrid[0], aoGrid[1], aoGrid[2]);
        gl.glUniform1f(uAo, aoStrength);
        float shadeGroups[8];
        PortPass3D::FaceShadeGroups(shadeGroups);
        gl.glUniform4f(uFaceShadeA, shadeGroups[0], shadeGroups[1], shadeGroups[2], shadeGroups[3]);
        gl.glUniform4f(uFaceShadeB, shadeGroups[4], shadeGroups[5], shadeGroups[6], shadeGroups[7]);
    }
    // Before the program's first draw: a cube sampler left on the tile's own unit 0 fails that draw.
    gl.glUniform1i(uTileNrm, 12);
    gl.glUniform1i(uTileSpec, 13);
    gl.glUniform1i(uEnvCube, PortScene::kEnvCubeUnit);
    gl.glActiveTexture(GL_TEXTURE0);

    // The floor first, in the fog's own colour so a hole reads as distance and not as a hole. Both shadow passes
    // skip it: it is below the level and would only lay a lid over every shadow (under a lamp that is a plane 0.5
    // cells below the light — it shadowed the whole street at night).
    if (!PortPass3D::ShadowPass() && !PortPass3D::LampShadowPass())
    {
        const PortPass3D::WeatherState weather = PortPass3D::GetWeather();
        const PortPass3D::Sun floorSun = PortPass3D::EffectiveSun();
        gl.glUniform1f(uFlat, sVoidTexture ? 0.0f : 1.0f);
        // Turn 543: the floor's tile is a padded (kPaddedSize) texture and the shader picks the UV remap from uWater;
        // clear a value the previous frame's last water batch may have left behind before the floor samples it.
        gl.glUniform1f(uWater, 0.0f);
        if (sVoidTexture)
        {
            gl.glActiveTexture(GL_TEXTURE0);
            gl.glBindTexture(GL_TEXTURE_2D, sVoidTexture);
        }
        // Dark on purpose: these are the cells whose tiles are empty in the map data, and a bright plane read as a
        // missing texture. The void should look like the shaded ground it is.
        gl.glUniform3f(uFlatColour, floorSun.mSky.mX * 0.55f, floorSun.mSky.mY * 0.55f, floorSun.mSky.mZ * 0.55f);
        static const bool sFloorDbg = getenv("REG2_3D_FLOORDBG") != nullptr;
        if (sFloorDbg)
        {
            gl.glUniform3f(uFlatColour, 1.0f, 0.0f, 0.0f);
        }
        gl.glBindVertexArray(sGroundVao);
        gl.glDrawArrays(GL_TRIANGLES, 0, sGroundCount);
        static const bool sFlat = getenv("REG2_3D_FLAT") != nullptr;
        gl.glUniform1f(uFlat, sFlat ? 1.0f : 0.0f);
        gl.glUniform3f(uFlatColour, 0.75f, 0.75f, 0.75f);
    }
    EnsureTileSampler(gl);
    EnsureFlatBumpTexture(gl);
    gl.glBindSampler(0, sTileSampler);
    gl.glBindSampler(12, sBumpSampler);
    gl.glActiveTexture(GL_TEXTURE12);
    gl.glBindTexture(GL_TEXTURE_2D, sFlatBumpTex);
    // Turn 831: the tile specular map on unit 13 (the flat matte map until a batch binds its own) and the
    // environment cube map on unit 14 (PortPass3D::EnvCubeTexture, rebuilt only when the sun or weather moved).
    gl.glBindSampler(13, sBumpSampler);
    gl.glActiveTexture(GL_TEXTURE13);
    gl.glBindTexture(GL_TEXTURE_2D, sFlatSpecTex);
    gl.glBindSampler(PortScene::kEnvCubeUnit, 0);
    gl.glActiveTexture(GL_TEXTURE0 + PortScene::kEnvCubeUnit);
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP, PortPass3D::EnvCubeTexture(gl));
    gl.glActiveTexture(GL_TEXTURE0);
    {
        // Turn 543: read per visible pass so a test run can flip the switch through the API without a reload.
        // Turn 694: the tile relief and its parallax slide are two extra texture fetches per world pixel, so a phone's
        // lower tiers leave them off (REG2_3D_BUMP=0, device_tier.cpp).
        const char* pBump = getenv("REG2_3D_BUMP");
        const bool bumpOn = !(pBump && pBump[0] == '0');
        const char* pStrength = getenv("REG2_3D_BUMPSTRENGTH");
        const float strength = bumpOn ? (pStrength && pStrength[0] ? static_cast<float>(atof(pStrength)) : 1.0f)
                                      : 0.0f;
        const char* pView = getenv("REG2_3D_BUMPVIEW");
        const char* pParallax = getenv("REG2_3D_PARALLAX");
        const float parallax = bumpOn ? (pParallax && pParallax[0] ? static_cast<float>(atof(pParallax)) : 6.0f) : 0.0f;
        gl.glUniform1f(uBumpStrength, strength);
        // Turn 1006: below zero the player asked for square texels (the texture filter): no close-up filter.
        gl.glUniform1f(uBumpView, pView ? static_cast<float>(atoi(pView)) : (sTileSamplerFilter == 3 ? -1.0f : 0.0f));
        gl.glUniform1f(uParallax, parallax);
    }
    gl.glBindSampler(1, 0);
    gl.glBindVertexArray(sVao);
    // The camera's own test: a batch outside the view is dropped, and one behind a wall is dropped by the sight line.
    // The sun's pass keeps everything: its box is the light's, not the view's.
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    const float eye[3] = {camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ};
    const bool noCull = sNoCull;
    const bool cull = !shadowPass && !lampPass && camera.mValid && !noCull;
    // Turn 773: the view reaches 220 cells, but on a phone the far half of that is a few pixels of haze that still
    // costs a draw call each and a full vertex pass. REG2_3D_WORLDFAR is the reach in cells of the visible passes
    // (120 on Android, 0 = off elsewhere); FogFar below fades the world into the fog just before it so nothing pops.
    const float farCull = PortPass3D::WorldFarCut();
    // The shadow map covers a box around the camera, so a wall 100 units away cannot cast anything into it. Without
    // this the sun's pass drew all 16 000 clustered batches every frame.
    const bool shadowCull = (shadowPass || lampPass) && camera.mValid && !noCull;
    // The shadow map covers a box around the light's centre, not the whole city: the sun's pass only needs the
    // geometry inside it, plus a margin for what a tall wall can cast in from just outside.
    // The lamp's pass covers a ball around the lamp, not the camera's view: the pool of light a street lamp throws is
    // mostly *below* and beside the camera, outside its frustum — culling the lamp's depth pass by the camera drew
    // nothing into it and every lamp lit straight through the bodies standing in its light.
    const PortPass3D::Vec3 shadowCentre = lampPass ? PortPass3D::LampShadowCentre() : PortPass3D::ShadowCentre();
    const float shadowReach = lampPass ? PortPass3D::LampShadowReach() : PortPass3D::ShadowExtent() + 8.0f;
    const float lightEye[3] = {shadowCentre.mX, shadowCentre.mY, shadowCentre.mZ};
    // Turn 871: the view's cluster visibility and its occlusion grid, and the shadow passes' own cluster gate. The
    // reflection pass keeps its reach test (the mirror holds only what the water shows) and no occlusion grid.
    const bool viewPass = cull && !reflectionPass;
    if (viewPass)
    {
        EnsureViewCull();
    }
    if (shadowCull)
    {
        PrepareShadowClustersBox(lightEye, shadowReach);
    }
    const bool clusterOn = sClusterBatches.size() == sBatches.size() && !ClusterGatesOff();
    const bool clusterViewOn = viewPass && clusterOn && !sClusterView.empty();
    const bool clusterShadowOn = shadowCull && clusterOn && !sClusterShadow.empty();
    // The top-down 3D frame is the game's own 2D picture: its camera is an isometric projection, not a perspective
    // one, so a screen depth order between cells does not exist there and the grid is kept out of it.
    const bool occludeOn = viewPass && PortCull3D::OcclusionActive() && !PortPass3D::TopDownFrame();
    int occluded = 0;
    int drawn = 0;
    int culled = 0;
    static const bool sStats = getenv("REG2_3D_STATS") != nullptr;
    const bool stats = sStats;
    const auto statsStart = std::chrono::steady_clock::now();
    if (!shadowPass && !sBatchState.empty())
    {
        // The debug view reads this frame's answers, not a mix of frames: every batch starts as "dropped" and the
        // draw below marks what it keeps.
        std::fill(sBatchState.begin(), sBatchState.end(), static_cast<unsigned char>(2));
    }
    // The per-batch state, set once: the vertex array and its three attributes do not change between batches, and
    // the texture and the alpha-test flag only when the batch's own change. This loop runs for every batch in both
    // passes — nine and a half thousand times a frame in a busy street — and every call it does not make is a call
    // the driver does not have to look at.
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glEnableVertexAttribArray(0);
    gl.glEnableVertexAttribArray(1);
    gl.glEnableVertexAttribArray(2);
    gl.glEnableVertexAttribArray(3);
    // ~0, not 0: the floor pass above leaves the void texture bound on unit 0, so a batch whose texture is 0 (none)
    // would have taken the cached value for "already bound" and sampled the void plane instead of nothing — which
    // changed four percent of the picture until it was measured against a same-binary run.
    GLuint boundTexture = static_cast<GLuint>(~0u);
    GLuint boundBumpTexture = sFlatBumpTex;
    GLuint boundSpecTexture = sFlatSpecTex;
    float alphaTestState = -1.0f;
    float waterState = -1.0f;
    bool offsetState = false;
    GLenum unit = GL_TEXTURE0; // the active one, inside the loop over the batches
    DrawRun run(gl);
    gl.glUniform1f(uGrass, 0.0f);
    const int grassLayers = shadowPass || lampPass || reflectionPass ? 0 : GrassLayers();
    static std::vector<size_t> sGrassNear;
    sGrassNear.clear();
    gl.glUniform1f(uTime, PortFrameLoop::DrawnWorldSeconds());
    // The open sea beyond the map edge: a flat water ring at the level's own water surface height, drawn with the
    // same water material and tile as the ponds, so the edge of the city reads as water to the horizon instead of
    // the void the removed border wall left behind.
    if (!shadowPass && !lampPass && !reflectionPass && sWaterSurfaceZ > -100.0f)
    {
        const std::map<const void*, GLuint>::const_iterator sea = sTextures.find(sOceanKey);
        if (sea != sTextures.end())
        {
            gl.glUniform1f(uAlphaTest, 0.0f);
            gl.glUniform1f(uWater, 1.0f);
            gl.glBindTexture(GL_TEXTURE_2D, sea->second);
            gl.glBindVertexArray(sOceanVao);
            gl.glDrawArrays(GL_TRIANGLES, 0, sOceanCount);
            gl.glBindVertexArray(sVao);
            boundTexture = static_cast<GLuint>(~0u);
            alphaTestState = -1.0f;
            waterState = -1.0f;
        }
    }
    // The water's mirror holds what the water shows: a blurred, wave-warped copy seen only where the surface is in
    // view, so the far half of the city and the thin cut-out decorations are left out of it. The mirror pass was the
    // frame's second scene (measured at a third of the frame with REG2_3D_PROF); a reach of sixty cells covers every
    // reflection the water can still show, and REG2_3D_REFLECTREACH sets another.
    static const float sReflectReach = getenv("REG2_3D_REFLECTREACH") ? static_cast<float>(atof(getenv("REG2_3D_REFLECTREACH")))
                                                                     : 60.0f;
    const float reflectReach2 = sReflectReach * sReflectReach;
    // Turn 612: the top-down 3D frame is the game's own 2D picture and the bake-added faces are not part of it:
    // they exist only in the 3D view (the classic 2D frame never had them at all, the game drew that itself).
    static const bool sTopDownBake = getenv("REG2_3D_TOPDOWNBAKE") != nullptr;
    const char* pNoBake = getenv("REG2_3D_NOBAKE");
    const bool bakeHidden = pNoBake != nullptr && *pNoBake != '\0' && atoi(pNoBake) != 0;
    const bool topDownCull = (PortPass3D::TopDownFrame() && !shadowPass && !lampPass && !sTopDownBake) || bakeHidden;
    if (!shadowPass && !lampPass)
    {
        static int sLastFrameMode = -1;
        if (sLastFrameMode != (topDownCull ? 1 : 0))
        {
            sLastFrameMode = topDownCull ? 1 : 0;
            int bakeBatches = 0;
            for (size_t b = 0; b < sBatchBake.size(); b++)
            {
                if (sBatchBake[b])
                {
                    bakeBatches++;
                }
            }
            fprintf(stderr, "[render3d] frame %s: %d of %d batches are bake-added%s\n",
                    topDownCull ? "top-down" : "3D", topDownCull ? bakeBatches : 0,
                    static_cast<int>(sBatches.size()), topDownCull ? " (left out)" : "");
        }
    }
    if (depthFirst)
    {
        occluded = sOccludedBatches;
    }
    bool depthWrites = true;
    // Turn 1208: the grass. With the world's depth drawn it goes ahead of the lit world: the ground it covers is not lit then.
    const auto noteGrass = [&](size_t i) {
        if (grassLayers <= 0 || !sBatchGrass[i] || sBatchAlpha[i])
        {
            return;
        }
        float apart = 0.0f;
        for (int a = 0; a < 3; a++)
        {
            const float d = std::max(std::max(sBatches[i].mMin[a] - eye[a], eye[a] - sBatches[i].mMax[a]), 0.0f);
            apart += d * d;
        }
        if (apart < kGrassReach * kGrassReach)
        {
            sGrassNear.push_back(i);
        }
    };
    const auto drawGrass = [&]() {
        if (!sGrassNear.empty())
        {
            gl.glUniform1f(uAlphaTest, 0.0f);
            gl.glUniform1f(uWater, 0.0f);
            // From the tips down: what a higher layer covers, a lower one need not light.
            for (int layer = 0; layer < grassLayers; layer++)
            {
                gl.glUniform1f(uGrass, GrassLayer(layer, grassLayers));
                for (const size_t i : sGrassNear)
                {
                    if (sBatchGl[i] != boundTexture)
                    {
                        run.Flush();
                        gl.glBindTexture(GL_TEXTURE_2D, sBatchGl[i]);
                        boundTexture = sBatchGl[i];
                    }
                    run.Add(sBatches[i]);
                }
                run.Flush();
            }
            gl.glUniform1f(uGrass, 0.0f);
            sGrassNear.clear();
            alphaTestState = waterState = -1.0f;
        }
    };
    if (depthFirst && grassLayers > 0)
    {
        for (size_t i = 0; i < sBatches.size(); i++)
        {
            if (sBatchSeen[i])
            {
                noteGrass(i);
            }
        }
        drawGrass();
    }
    for (size_t i = 0; i < sBatches.size(); i++)
    {
        if (depthFirst && !sBatchSeen[i])
        {
            culled++;
            continue;
        }
        if (topDownCull && i < sBatchBake.size() && sBatchBake[i])
        {
            culled++;
            if (i < sBatchState.size())
            {
                sBatchState[i] = 2;
            }
            continue;
        }
        if (reflectionPass)
        {
            const Batch& batch = sBatches[i];
            const float rx = batch.mCentre[0] - eye[0];
            const float ry = batch.mCentre[1] - eye[1];
            const float rz = batch.mCentre[2] - eye[2];
            if (sBatchAlpha[i] || rx * rx + ry * ry + rz * rz > reflectReach2)
            {
                culled++;
                continue;
            }
        }
        if (shadowCull)
        {
            if (clusterShadowOn && !sClusterShadow[sBatchCluster[i]])
            {
                culled++;
                continue;
            }
            const Batch& batch = sBatches[i];
            float nearest[3];
            for (int a = 0; a < 3; a++)
            {
                const float clamped =
                    lightEye[a] < batch.mMin[a] ? batch.mMin[a] : (lightEye[a] > batch.mMax[a] ? batch.mMax[a] : lightEye[a]);
                nearest[a] = clamped - lightEye[a];
            }
            if (nearest[0] * nearest[0] + nearest[1] * nearest[1] + nearest[2] * nearest[2] >
                shadowReach * shadowReach)
            {
                culled++;
                if (i < sBatchState.size() && !shadowPass)
                {
                    sBatchState[i] = 2;
                }
                continue;
            }
        }
        else if (cull && !depthFirst)
        {
            if (clusterViewOn && !sClusterView[sBatchCluster[i]])
            {
                culled++;
                continue;
            }
            const Batch& batch = sBatches[i];
            // Turn 773: the far cut (WorldFarCut, REG2_3D_WORLDFAR): a box whose nearest point is past the reach is
            // dropped. SceneFog fades into the sky's own colour just before it, so nothing goes visibly missing.
            if (farCull > 0.0f)
            {
                const float dx = eye[0] < batch.mMin[0] ? batch.mMin[0] - eye[0]
                                                        : (eye[0] > batch.mMax[0] ? eye[0] - batch.mMax[0] : 0.0f);
                const float dy = eye[1] < batch.mMin[1] ? batch.mMin[1] - eye[1]
                                                        : (eye[1] > batch.mMax[1] ? eye[1] - batch.mMax[1] : 0.0f);
                const float dz = eye[2] < batch.mMin[2] ? batch.mMin[2] - eye[2]
                                                        : (eye[2] > batch.mMax[2] ? eye[2] - batch.mMax[2] : 0.0f);
                if (dx * dx + dy * dy + dz * dz > farCull * farCull)
                {
                    culled++;
                    if (i < sBatchState.size())
                    {
                        sBatchState[i] = 2;
                    }
                    continue;
                }
            }
            // The box against the view, plane by plane: a batch is dropped only when all eight corners of its box are
            // outside ONE of the view's planes. A wall running along the edge of the screen, a floor the camera stands
            // on, or a box that contains the eye all keep their corners spread over several planes, so they stay;
            // testing the centre alone threw exactly those away, which is what left holes where walls should be.
            // Turn 871: the test now lives in PortCull3D with a sphere pre-test in front of the corners.
            if (!PortCull3D::BoxInView(PortCull3D::CurrentView(), batch.mMin, batch.mMax, batch.mRadius))
            {
                culled++;
                continue;
            }
            // Turn 871: the occlusion grid: the solid mass between the eye and the batch's box. The grid holds, per
            // screen tile, the nearest depth any occluder covers, and a box is dropped only when EVERY tile its
            // projection touches holds something nearer — a wall a pixel wide at the box's edge keeps the box.
            if (occludeOn && PortCull3D::BoxOccluded(batch.mMin, batch.mMax, batch.mRadius))
            {
                occluded++;
                culled++;
                continue;
            }
            // The sight line is opt in: a wall panel sits IN a solid cell, so any cell-based test that does not know
            // the batch's own box can drop the very wall the camera is looking at, and a missing wall is far worse
            // than the draw calls it saves. REG2_3D_OCCLUDE=1 turns it back on for a comparison.
            static const bool sOcclude = getenv("REG2_3D_OCCLUDE") != nullptr;
            if (sOcclude)
            {
                const float dx = batch.mCentre[0] - eye[0];
                const float dy = batch.mCentre[1] - eye[1];
                const float dz = batch.mCentre[2] - eye[2];
                const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
                if (distance > batch.mRadius + 0.5f && distance < 90.0f)
                {
                    const float reach = 1.0f - batch.mRadius / distance;
                    const float target[3] = {eye[0] + dx * reach, eye[1] + dy * reach, eye[2] + dz * reach};
                    if (Blocked(eye, target))
                    {
                        culled++;
                        if (i < sBatchState.size())
                        {
                            sBatchState[i] = 2;
                        }
                        continue;
                    }
                }
            }
        }
        // REG2_3D_SOLOBATCH=lo:hi draws only that range of batches, so a surface in the wrong place can be found by
        // halving the range instead of guessing which tile it came from.
        static const char* pSolo = getenv("REG2_3D_SOLOBATCH");
        if (pSolo)
        {
            int lo = 0, hi = -1;
            if (sscanf(pSolo, "%d:%d", &lo, &hi) == 2 && (static_cast<int>(i) < lo || static_cast<int>(i) > hi))
            {
                continue;
            }
        }
        // REG2_3D_SKIPTILE=<tile>[,<tile>...]: leave one tile's batches out of the pass, so a surface can be asked what
        // is behind it instead of what is in front (a cut-out awning hides the cell it hangs on).
        {
            static const char* pSkip = getenv("REG2_3D_SKIPTILE");
            static std::vector<int> sSkipTiles;
            static bool sSkipParsed;
            if (!sSkipParsed)
            {
                sSkipParsed = true;
                if (pSkip)
                {
                    for (const char* p = pSkip; *p;)
                    {
                        while (*p == ',' || *p == ' ')
                        {
                            p++;
                        }
                        if (!*p)
                        {
                            break;
                        }
                        sSkipTiles.push_back(atoi(p));
                        while (*p && *p != ',')
                        {
                            p++;
                        }
                    }
                }
            }
            if (!sSkipTiles.empty())
            {
                std::map<const void*, int>::const_iterator number = sTileNumber.find(sBatchTexture[i]);
                const int tile = number == sTileNumber.end() ? 0 : number->second;
                bool skip = false;
                for (size_t s = 0; s < sSkipTiles.size(); s++)
                {
                    skip = skip || sSkipTiles[s] == tile;
                }
                if (skip)
                {
                    continue;
                }
            }
        }
        // Cut-out batches (fences, railings, lamp posts, signs) cast their own silhouette in the lamp shadow pass:
        // the alpha test below discards the transparent texels, so a sprite shadow follows the art instead of the
        // sprite's bounding rectangle. Skipping them here lost every decoration's night shadow.
        drawn++;
        if (i < sBatchState.size())
        {
            sBatchState[i] = 1;
        }
        const GLuint texture = sBatchGl[i];
        // Turn 543: the tile's relief map on unit 12 (the flat normal when the tile has none, or bump is off).
        const GLuint bumpTexture = sBatchBump[i] ? sBatchBump[i] : sFlatBumpTex;
        // Turn 831: the tile's specular map on unit 13 (the flat matte map when it has none).
        const GLuint specTexture = sBatchSpec[i] ? sBatchSpec[i] : sFlatSpecTex;
        if (texture != boundTexture || bumpTexture != boundBumpTexture || specTexture != boundSpecTexture)
        {
            run.Flush();
            // Turn 1215: the three from the unit the last tile ended on, there and back: two switches for a tile, not four.
            const bool back = unit == GL_TEXTURE13;
            for (int k = 0; k < 3; k++)
            {
                const int which = back ? 2 - k : k;
                GLuint& bound = which == 0 ? boundTexture : (which == 1 ? boundBumpTexture : boundSpecTexture);
                const GLuint wanted = which == 0 ? texture : (which == 1 ? bumpTexture : specTexture);
                const GLenum on = which == 0 ? GL_TEXTURE0 : (which == 1 ? GL_TEXTURE12 : GL_TEXTURE13);
                if (bound != wanted)
                {
                    if (unit != on)
                    {
                        gl.glActiveTexture(on);
                        unit = on;
                    }
                    gl.glBindTexture(GL_TEXTURE_2D, wanted);
                    bound = wanted;
                }
            }
        }
        // REG2_3D_NOCUTSHADOW: the old behaviour in the sun's pass (a cut-out tile shadowing as a full block), so the
        // change can be compared against what it replaced.
        static const bool sNoCutShadow = getenv("REG2_3D_NOCUTSHADOW") != NULL;
        const float alphaTest = (sBatchAlpha[i] && !(shadowPass && sNoCutShadow)) ? 1.0f : 0.0f;
        if (alphaTest != alphaTestState)
        {
            run.Flush();
            gl.glUniform1f(uAlphaTest, alphaTest);
            alphaTestState = alphaTest;
        }
        const float water = sBatchWater[i] ? 1.0f : 0.0f;
        if (water != waterState)
        {
            run.Flush();
            gl.glUniform1f(uWater, water);
            waterState = water;
        }
        // A cut-out tile is a decoration the map stores on the air cell's face, in the same plane as the wall the
        // solid block behind it rebuilt from its own face word: the sign and the wall are coplanar, and with the
        // depth test set to GL_LESS the two take turns per pixel — the diagonal band of stipple that shimmers as
        // the camera moves. Pulling the cut-out surface two depth units towards the viewer gives the decoration
        // the priority it has in the top-down view, where it is simply painted over the wall.
        const bool cutOut = !shadowPass && !lampPass && sBatchAlpha[i];
        if (cutOut != offsetState)
        {
            run.Flush();
            if (cutOut)
            {
                gl.glEnable(GL_POLYGON_OFFSET_FILL);
                gl.glPolygonOffset(-1.0f, -2.0f);
            }
            else
            {
                gl.glDisable(GL_POLYGON_OFFSET_FILL);
            }
            offsetState = cutOut;
        }
        // Its depth is there: without a write the chip can throw a hidden pixel away before it is lit.
        const bool writes = !depthFirst || sBatchSeen[i] != 2;
        if (writes != depthWrites)
        {
            run.Flush();
            gl.glDepthMask(writes ? GL_TRUE : GL_FALSE);
            depthWrites = writes;
        }
        run.Add(sBatches[i]);
        if (!depthFirst)
        {
            noteGrass(i);
        }
    }
    run.Flush();
    if (unit != GL_TEXTURE0)
    {
        gl.glActiveTexture(GL_TEXTURE0);
    }
    if (depthFirst)
    {
        gl.glDepthMask(GL_TRUE);
        gl.glDepthFunc(GL_LESS);
    }
    if (offsetState)
    {
        gl.glDisable(GL_POLYGON_OFFSET_FILL);
    }
    drawGrass();
    gl.glBindVertexArray(0);
    if (!shadowPass)
    {
        if (const char* pPick = getenv("REG2_3D_PICK"))
        {
            // Frames 8, 38, 68...: the intro move settles by then, and a pick has to answer about the same frame a
            // screenshot shows. REG2_3D_PICK_FRAME moves it to the frame of REG2_3D_FULLSHOT_FRAME.
            static int picks = 0;
            static const int sPickFrame = getenv("REG2_3D_PICK_FRAME") ? atoi(getenv("REG2_3D_PICK_FRAME")) : 38;
            float pu = 0.5f, pv = 0.5f;
            if (picks++ == sPickFrame && sscanf(pPick, "%f,%f", &pu, &pv) >= 2)
            {
                PickScreen(pu, pv);
            }
        }
    }
    // The frame's own numbers for the overlay and the telemetry: the sun's pass and the camera's pass are separate
    // draws, and each one's cost and culling belong to it.
    {
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - statsStart)
                              .count();
        if (shadowPass)
        {
            sShadowDrawn = drawn;
            sShadowDropped = culled;
            sShadowMs = static_cast<float>(ms);
        }
        else
        {
            sFrameDrawn = drawn;
            sFrameDropped = culled;
            sFrameMs = static_cast<float>(ms);
            // The debug view draws over the world, and only in the camera's own pass: the sun's pass is depth-only.
            DrawDebugBoxes(gl);
            DrawPickMarker(gl);
        }
    }
    if (stats && !shadowPass)
    {
        // What the 3D pass costs per frame, so a change in batching or culling can be judged instead of guessed at.
        static double sTotalMs;
        static int sFrames;
        static int sBatchTotal;
        static int sCallTotal;
        static int sOccludedTotal;
        static int sClustersTotal;
        static double sCullTotal;
        static int sOccludersTotal;
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - statsStart).count();
        sTotalMs += ms;
        sBatchTotal += drawn;
        sCallTotal += run.mCalls;
        sOccludedTotal += occluded;
        sClustersTotal += sCullClustersVisible;
        sOccludersTotal += sCullOccluders;
        sCullTotal += sCullMs;
        if (++sFrames >= 60)
        {
            fprintf(stderr,
                    "[render3d] stats: world draw %.2f ms/frame, %.0f batches/frame in %.0f calls, %.0f occluded by mass, "
                    "cull %.3f ms/frame (%d of %d clusters in view, %d occluder boxes)\n",
                    sTotalMs / sFrames, static_cast<double>(sBatchTotal) / sFrames,
                    static_cast<double>(sCallTotal) / sFrames,
                    static_cast<double>(sOccludedTotal) / sFrames, sCullTotal / sFrames, sClustersTotal / sFrames,
                    static_cast<int>(sClusters.size()), sOccludersTotal / sFrames);
            sTotalMs = 0.0;
            sBatchTotal = 0;
            sCallTotal = 0;
            sOccludedTotal = 0;
            sClustersTotal = 0;
            sOccludersTotal = 0;
            sCullTotal = 0.0;
            sFrames = 0;
        }
    }
    if (cull || shadowCull)
    {
        static bool sLogged;
        if (!sLogged)
        {
            sLogged = true;
            fprintf(stderr, "[render3d] culling%s: %d batches drawn, %d dropped\n", shadowPass ? " (sun)" : "",
                    drawn, culled);
        }
    }
}

unsigned int VulkanGeneration()
{
    return sVulkanGeneration;
}

unsigned int VulkanTileGeneration()
{
    return sVulkanTileGeneration;
}

unsigned int TileArtVersion()
{
    return sTileArtVersion;
}

unsigned int ShadowVersion()
{
    return sShadowVersion;
}

void InvalidateShadows()
{
    sShadowVersion++;
}

bool VulkanDataRetained()
{
    return sVulkanData;
}

bool VulkanWorldReady()
{
    return sVulkanData || (sVulkanUploaded && sVulkanUploadedGeneration == sVulkanGeneration);
}

unsigned int VulkanPatchVersion()
{
    return sVulkanPatchVersion;
}

int VulkanVertexCapacity()
{
    return sPackedCapacity;
}

int VulkanPatchCount()
{
    return static_cast<int>(sVulkanPatches.size());
}

const VulkanVertex* VulkanPatchAt(int index, int* pFirst, int* pCount)
{
    const PackedPatch& patch = sVulkanPatches[static_cast<size_t>(index)];
    *pFirst = patch.mFirst;
    *pCount = static_cast<int>(patch.mVertices.size());
    return reinterpret_cast<const VulkanVertex*>(patch.mVertices.data());
}

void ClearVulkanPatches()
{
    sVulkanPatches.clear();
}

void InvalidateVulkanUpload()
{
    sVulkanUploaded = false;
}

void MarkVulkanUploaded()
{
    if (!VulkanWorldReady())
    {
        return;
    }
    sVulkanUploaded = true;
    sVulkanUploadedGeneration = sVulkanGeneration;
    if (!sVulkanData)
    {
        return;
    }
    // The GPU holds the level now: drop the CPU copies (not the pick debug run's, which names batches from them, and
    // not the fallback floor / sea ring, which are a few KB and are what VulkanGround/VulkanOcean still report).
    sVulkanData = false;
    if (!getenv("REG2_3D_PICK"))
    {
        sBatchVerts.clear();
        sBatchVerts.shrink_to_fit();
    }
    for (size_t i = 0; i < sVulkanTilePixels.size(); i++)
    {
        std::vector<unsigned int>().swap(sVulkanTilePixels[i]);
    }
    sVulkanTilePixels.clear();
    sVulkanTilePixels.shrink_to_fit();
    for (size_t i = 0; i < sVulkanTileBumpPixels.size(); i++)
    {
        std::vector<unsigned int>().swap(sVulkanTileBumpPixels[i]);
    }
    sVulkanTileBumpPixels.clear();
    sVulkanTileBumpPixels.shrink_to_fit();
#if defined(__GLIBC__)
    // The vectors were a thousand small heap blocks (a batch a few KB, a tile 25 KB): freeing them leaves the pages in
    // the allocator's arenas and the process's RSS does not move until the heap is trimmed back to the system.
    malloc_trim(0);
#endif
}

void MemoryStats(MemoryUse* pOut)
{
    if (!pOut)
    {
        return;
    }
    memset(pOut, 0, sizeof(MemoryUse));
    pOut->mBatches = static_cast<int>(sBatches.size());
    for (size_t i = 0; i < sBatchVerts.size(); i++)
    {
        pOut->mCpuVertices += sBatchVerts[i].capacity() * sizeof(Vertex);
    }
    pOut->mPickTris = sPickFast.capacity() * sizeof(PickTriangle);
    for (size_t i = 0; i < sVulkanTilePixels.size(); i++)
    {
        pOut->mTilePixels += sVulkanTilePixels[i].capacity() * sizeof(unsigned int);
    }
    for (size_t i = 0; i < sVulkanTileBumpPixels.size(); i++)
    {
        pOut->mTileBumpPixels += sVulkanTileBumpPixels[i].capacity() * sizeof(unsigned int);
    }
    pOut->mGroundOcean = (sVulkanGround.capacity() + sVulkanOcean.capacity()) * sizeof(VulkanVertex);
    pOut->mGlTiles = static_cast<int>(sTextures.size());
    pOut->mGlTilesWithBump = static_cast<int>(sBumpTextures.size());
    pOut->mCopiesHeld = sVulkanData;
}

void ReleaseRetained()
{
    sVulkanUploaded = false;
    if (!sVulkanData)
    {
        sVulkanGeneration++;
        return;
    }
    sVulkanData = false;
    // The pick debug run (REG2_3D_PICK) names the batch of a hit from sBatchVerts: keep it for that run alone.
    if (!getenv("REG2_3D_PICK"))
    {
        sBatchVerts.clear();
        sBatchVerts.shrink_to_fit();
    }
    sVulkanGround.clear();
    sVulkanOcean.clear();
    sVulkanTilePixels.clear();
    sVulkanTilePixels.shrink_to_fit();
    sVulkanTileWidth.clear();
    sVulkanTileHeight.clear();
    sVulkanTileBumpPixels.clear();
    sVulkanTileBumpPixels.shrink_to_fit();
    sVulkanTileBumpWidth.clear();
    sVulkanTileBumpHeight.clear();
    sVulkanGeneration++;
}

int VulkanBatchCount()
{
    if (!VulkanWorldReady() || (sVulkanData && sBatchVerts.size() != sBatches.size()))
    {
        return 0;
    }
    return static_cast<int>(sBatches.size());
}

bool VulkanBatchAt(int index, VulkanBatch* pOut)
{
    if (!pOut || index < 0 || static_cast<size_t>(index) >= sBatches.size() || !VulkanWorldReady())
    {
        return false;
    }
    const Batch& batch = sBatches[static_cast<size_t>(index)];
    // Turn 797: the vertices are null once the CPU copies were dropped after the upload; the batch's bounds, count
    // and tile are the bake's own and stay valid.
    const bool haveVerts = static_cast<size_t>(index) < sBatchVerts.size() && !sBatchVerts[static_cast<size_t>(index)].empty();
    pOut->mVertices = haveVerts ? reinterpret_cast<const VulkanVertex*>(&sBatchVerts[static_cast<size_t>(index)][0])
                                : nullptr;
    pOut->mFirst = batch.mFirst;
    pOut->mVertexCount = batch.mVertexCount;
    std::map<const void*, int>::const_iterator tile = sVulkanTileIndex.find(sBatchTexture[static_cast<size_t>(index)]);
    pOut->mTexture = tile == sVulkanTileIndex.end() ? -1 : tile->second;
    pOut->mAlpha = sBatchAlpha[static_cast<size_t>(index)];
    pOut->mWater = sBatchWater[static_cast<size_t>(index)];
    pOut->mGrass = sBatchGrass[static_cast<size_t>(index)] && !pOut->mAlpha;
    pOut->mBake = static_cast<size_t>(index) < sBatchBake.size() && sBatchBake[static_cast<size_t>(index)];
    pOut->mFlat = false;
    memcpy(pOut->mMin, batch.mMin, sizeof(float) * 3);
    memcpy(pOut->mMax, batch.mMax, sizeof(float) * 3);
    memcpy(pOut->mCentre, batch.mCentre, sizeof(float) * 3);
    pOut->mRadius = batch.mRadius;
    return true;
}

int VulkanTileCount()
{
    // Turn 797: the size list is kept when the pixels are dropped after the upload.
    return static_cast<int>(sVulkanTileWidth.size());
}

bool VulkanTileAt(int index, VulkanTile* pOut)
{
    if (!pOut || index < 0 || static_cast<size_t>(index) >= sVulkanTileWidth.size())
    {
        return false;
    }
    const bool havePixels = static_cast<size_t>(index) < sVulkanTilePixels.size() &&
                            !sVulkanTilePixels[static_cast<size_t>(index)].empty();
    pOut->mPixels = havePixels ? &sVulkanTilePixels[static_cast<size_t>(index)][0] : nullptr;
    pOut->mWidth = sVulkanTileWidth[static_cast<size_t>(index)];
    pOut->mHeight = sVulkanTileHeight[static_cast<size_t>(index)];
    if (static_cast<size_t>(index) < sVulkanTileBumpPixels.size() &&
        !sVulkanTileBumpPixels[static_cast<size_t>(index)].empty())
    {
        pOut->mBumpPixels = &sVulkanTileBumpPixels[static_cast<size_t>(index)][0];
        pOut->mBumpWidth = sVulkanTileBumpWidth[static_cast<size_t>(index)];
        pOut->mBumpHeight = sVulkanTileBumpHeight[static_cast<size_t>(index)];
    }
    else
    {
        pOut->mBumpPixels = nullptr;
        pOut->mBumpWidth = 0;
        pOut->mBumpHeight = 0;
    }
    if (static_cast<size_t>(index) < sVulkanTileSpecPixels.size() &&
        !sVulkanTileSpecPixels[static_cast<size_t>(index)].empty())
    {
        pOut->mSpecPixels = &sVulkanTileSpecPixels[static_cast<size_t>(index)][0];
        pOut->mSpecWidth = sVulkanTileSpecWidth[static_cast<size_t>(index)];
        pOut->mSpecHeight = sVulkanTileSpecHeight[static_cast<size_t>(index)];
    }
    else
    {
        pOut->mSpecPixels = nullptr;
        pOut->mSpecWidth = 0;
        pOut->mSpecHeight = 0;
    }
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
    const std::map<const void*, int>::const_iterator tile = sVulkanTileIndex.find(sOceanKey);
    if (tile == sVulkanTileIndex.end())
    {
        return false;
    }
    memset(pOut, 0, sizeof(VulkanBatch));
    pOut->mVertices = &sVulkanOcean[0];
    pOut->mVertexCount = static_cast<int>(sVulkanOcean.size());
    pOut->mTexture = tile->second;
    pOut->mWater = true;
    pOut->mGrass = false;
    return true;
}

// reG2-3D (turn 778): what the bake captured, as the flat map reads it: the same triangles sPickTris keeps for the
// crosshair readout, so the map shows every face the 3D view shows (lids, slopes, diagonal and partial blocks, the
// bake's fills) and nothing the view does not.
int MapTriangleCount()
{
    return static_cast<int>(sPickFast.size());
}

bool MapTriangleAt(int index, MapTriangle* pOut)
{
    if (!pOut || index < 0 || static_cast<size_t>(index) >= sPickFast.size())
    {
        return false;
    }
    RawTriangle t;
    DecodePickTriangle(sPickFast[static_cast<size_t>(index)], &t);
    pOut->mTexture = t.mTexture;
    memcpy(pOut->mWorld, t.mWorld, sizeof(pOut->mWorld));
    memcpy(pOut->mUv, t.mUv, sizeof(pOut->mUv));
    pOut->mAlpha = t.mAlpha;
    return true;
}
} // namespace PortWorld3D
