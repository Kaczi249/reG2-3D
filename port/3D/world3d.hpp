// The level's blocks as a 3D mesh — built from the game's *own* geometry, not re-derived.
//
// MapRenderer computes, per block and per visible face, a triangle with the corner positions in world coordinates
// (gTileVerts[4..7]) next to the projected ones, and the tile's UV already turned by TransformTriangleUVs. That is
// exactly the data a 3D mesh needs, and it covers what a re-implementation kept getting wrong: partial blocks,
// diagonal walls, slopes, the face's flip and rotation bits, and the tile remapping of the district's style.
//
// So the mesh is captured once from MapRenderer::RenderBlockAt (a bake pass over every block and level), and drawn
// here in an independent perspective view.
#pragma once

#include <stddef.h>

#include <vector>

#include "gl_funcs.hpp"

namespace PortWorld3D
{
// The bake: between these, every triangle MapRenderer emits is stored instead of drawn.
void BeginCapture();
// Re-opens the capture without discarding what it holds: the bake closes it to look at what it captured, then adds
// the holes it found to the same mesh.
void ContinueCapture();
void EndCapture();

// One captured triangle. `world` is three corners in level cells (x, y and the height z), `uv` three pairs in the
// tile's own pixels; `textureIdx` is what Gtx::GetTile produced, so the district's remapping is already applied.
bool CaptureTriangle(int textureIdx, const float world[3][3], const float uv[3][2]);

// The pixels of one tile, as the game's own texture cache holds them: an RGBA copy of the paletted tile page.
struct TileSource
{
    const unsigned int* mPixels;
    int mWidth;
    int mHeight;
};

// Fills `pOut` for one tile; false when that tile cannot be expanded. The caller keeps the pixels alive only for the
// duration of the call.
typedef bool (*TileLoader)(const void* pTexture, TileSource* pOut);

// Uploads the captured mesh and the tiles' pixels. False when nothing was captured.
bool Build(const GLFuncs& gl, TileLoader loader);
bool HasGeometry();
void Draw(const GLFuncs& gl);

// Only some areas of the level baked again, for a script that changed blocks. The level is cut into square
// areas of 1 << ClusterShift() cells, each named (y << 8) | x; CanPatch says whether the level as it stands can be
// patched, Patch puts the capture of PortWorldBake::Bake(&areas) in the place of what the areas had. False when it
// could not: the level then has to be baked whole.
int ClusterShift();
bool CanPatch();
bool Patch(const GLFuncs& gl, TileLoader loader, const std::vector<int>& clusters);
// Sums over everything the bake made, to compare a patched level with one baked whole (the test API's `bakesum`).
void DescribeBake(char* pOut, size_t size);

// Turn 884: compiles the world and depth programs ahead of the first 3D frame (PortStream3D::Prewarm): the program
// binary cache turns the compile into a load on every launch after the first.
bool PrewarmPrograms(const GLFuncs& gl);

// Whether any water cell is inside the view: the reflection pass is a whole second scene, and with no water on the
// screen it was drawn for nothing (measured at a third of the frame). Its data comes from world3d_capture.hpp.
bool WaterInView();
// Turn 597: whether that water is actually unoccluded (WaterInView only tests the view volume).
bool WaterVisible();

// Turn 871: the view cull (cluster visibility + the occlusion grid of PortCull3D) built once per view; the world
// draw, the model draw and the Vulkan shot call this before they read the cluster gates below.
void EnsureViewCull();
// The same for a view that is not PortCull3D::CurrentView(): the Vulkan shot builds the view from its own frame
// rows (the camera it renders with), so the cluster gate and the occlusion grid match that camera.
void EnsureViewCullFor(const float eye[3], const float right[3], const float up[3], const float fwd[3], float tanX,
                       float tanY);
// REG2_3D_CULLAUDIT=1 (the test API's `cullaudit`): what the culling throws away against what the view shows. The
// level is drawn in software from the eye, 192x108 with each pixel's batch, and every pixel whose batch a test drops is
// lost: by the cluster gate, the view test or the occlusion grid. The number of lost pixels, -1 without the switch.
struct CullAuditResult
{
    int mLost[3];
    int mDrawn;
    int mOccluded;
    int mEmptyBelow; // pixels of the frame's lower third with nothing drawn at all: the void seen through the ground
};
int CullAudit(const float eye[3], float yaw, float pitch, float tanX, float tanY, CullAuditResult* pOut);
// The cluster gate: false when the batch's 32-cell cluster is wholly outside the view. Still true when the gates are
// not built (before the first Build, or with the culling off), so a caller never drops everything by asking early.
bool BatchInViewCluster(int index);
// REG2_3D_NOCLUSTER=1: the cluster gates off (comparison switch), the per-batch tests alone.
bool ClusterGatesOff();
// The shadow passes' own cluster gate: prepared per pass from the light's centre and its reach.
// PrepareShadowClustersBox: the GL passes' rule (nearest point of the cluster's box within the reach).
// PrepareShadowClustersSphere: the Vulkan pass's rule (the pass tests a batch centre against reach + its radius).
void PrepareShadowClustersBox(const float centre[3], float reach);
void PrepareShadowClustersSphere(const float centre[3], float reach);
bool BatchInShadowCluster(int index);
// The occluder cells: a bit per cell per level, as SetSolidBits takes: a flat solid block sitting on solid ground
// (a building body, not a roof or a bridge deck). The occlusion grid is built from them.
void SetMassBits(const unsigned char* pBits, size_t size);

int Triangles();
int TileCount();
// Drops the baked world; with `sameLevel` its uploaded tiles stay, for a level of which only some blocks changed.
void Reset(bool sameLevel = false);
// Drops every GL object without deleting it: its context is gone (PortFrame3D::ContextLost).
void ContextLost();

bool Capturing();

// Copies the bake's solid-cell bits (one per cell per level, 256x256x8): the sight test in Draw walks them.
void SetSolidBits(const unsigned char* pBits, size_t size);

// Marks, in a grid as SetSolidBits takes, every cell the captured geometry covers: the bake intersects it with the
// solid cells to find what blocks the player with nothing drawn there.
void MarkGeometryCells(unsigned char* pBits, size_t size);

// The cells the bake found solid but which produced no geometry at all: collision the player walks into with nothing
// drawn there. Filled from the same pass as the solid bits; drawn as wireframe boxes when the debug view asks.
void SetHoleBits(const unsigned char* pBits, size_t size);
int Holes();

// The cells with no geometry, level/x/y, for a telemetry dump (up to `max`; the count is returned).
int HoleCells(int* pXYZ, int max);

// The frame's numbers: what was drawn, what the culling dropped, what the tiles cost. Read by the debug overlay and
// the telemetry line, so a change can be judged from numbers instead of screenshots.
struct Stats
{
    int mBatches;
    int mDrawn;
    int mDropped;
    int mShadowDrawn;
    int mShadowDropped;
    int mTriangles;
    int mTiles;
    int mTileUploaded;
    int mTileUnresolved;
    int mTileFlat;
    int mHoles;
    int mUntexturedBatches;
    float mDrawMs;
    float mShadowMs;
};
Stats GetStats();

// How many triangles have been captured so far: the bake uses the difference across one block to tell whether the
// block produced any geometry at all.
int CapturedCount();

// The Vulkan world pass (docs-3d/VULKAN-3D.md, V1): the level's batches and tile pixels as the CPU copy retained when
// the Vulkan path is on (default on a desktop since turn 341; REG2_3D_VULKAN=0 turns it off) — the GL path frees its
// CPU copy once the VBOs hold the geometry. A vertex is
// the world's own 8-float format (position, normal, uv); a tile is RGBA8 exactly as the game's tile cache holds it.
struct VulkanVertex
{
    float mPos[3];
    float mNrm[3];
    float mUv[2];
    // Turn 299: the face's shade code (>= 0 a raw shade, < 0 -(index + 1) of the game's face-shade group), the very
    // number the top-down view multiplies the face's art by (Vertex::mShade).
    float mShade;
};
// Turn 1208: the grass. A tile of the tile set's `grass_dirt_floor` within kGrassReach cells of the eye is drawn again in
// GrassLayers() layers over itself, the longest blades' tips first (GrassLayer: the layer's number from the ground, plus how high it stands, 0..1); the world shader looks for
// blades between one and the next. 0 layers: the top-down picture, the low shaders, a phone under the HIGH tier, REG2_3D_NOGRASS=1.
constexpr float kGrassReach = 14.0f;
int GrassLayers();
inline float GrassLayer(int index, int layers)
{
    const float number = static_cast<float>(layers - 1 - index);
    return number + 0.999f * (number + 1.0f) / static_cast<float>(layers); // (1 would be the next number's 0)
}
struct VulkanBatch
{
    const VulkanVertex* mVertices;
    int mFirst;    // its place in the level's vertex buffer, the same in OpenGL's and Vulkan's
    int mVertexCount;
    int mTexture;  // index into the tile list, -1 for a flat-colour draw
    bool mAlpha;
    bool mWater;
    bool mGrass;   // a tile of grass or earth: drawn again in layers of blades near the eye (GrassLayers)
    // Turn 612: the batch holds only faces the bake added (collision walls, road slabs, undersides). The top-down
    // 3D frame is the game's own 2D picture and leaves all of them out; the 3D view draws them.
    bool mBake;
    bool mFlat;    // drawn with the flat colour instead of the tile
    float mMin[3];
    float mMax[3];
    float mCentre[3];
    float mRadius;
};
struct VulkanTile
{
    const unsigned int* mPixels;
    int mWidth;
    int mHeight;
    // Turn 543: the tile's relief map (64x64 RGBA8: RGB = tangent normal * 0.5 + 0.5, A = height), null when the
    // tile has none (cut-out art, a non-64x64 tile, bump off) and the Vulkan world pass binds its flat normal.
    const unsigned int* mBumpPixels;
    int mBumpWidth;
    int mBumpHeight;
    // Turn 831: the tile's specular map (kPaddedSize x kPaddedSize RGBA8: R specular strength, G gloss, B sky
    // reflection weight), null when the tile has no art of its own and the Vulkan world pass binds its flat spec.
    const unsigned int* mSpecPixels;
    int mSpecWidth;
    int mSpecHeight;
};
// Bumped by every bake that retained the Vulkan data: the Vulkan pass caches its GPU copy against this number.
unsigned int VulkanGeneration();
// Goes up when a patch of the level moved or changed batches of a bake that is on the GPU already, and the
// vertices that go into its buffer then. The buffer has VulkanVertexCapacity() places for the batches.
unsigned int VulkanPatchVersion();
int VulkanVertexCapacity();
int VulkanPatchCount();
const VulkanVertex* VulkanPatchAt(int index, int* pFirst, int* pCount);
void ClearVulkanPatches();
// The same for the tiles alone, which stay when the level is baked again.
unsigned int VulkanTileGeneration();
// Goes up when a batch shows another tile than before (VulkanBatch::mTexture): an animated tile's next frame, a door.
unsigned int TileArtVersion();
// The shadow maps are cached against this number: every bake and every door that moves lets the light in elsewhere.
unsigned int ShadowVersion();
void InvalidateShadows();
// Turn 786: whether the CPU copies the Vulkan world pass uploads from (the batches' vertices and the tiles' pixels
// and relief maps) are held, and the drop when the renderer goes back to OpenGL — the GL draw samples its own
// textures and VBO, so those copies are the Vulkan pass's alone.
bool VulkanDataRetained();
void ReleaseRetained();
// Turn 797: the CPU copies are dropped once the Vulkan world pass has uploaded them (MarkVulkanUploaded: the GPU
// holds the vertex buffer and the tile textures; the metadata stays). VulkanWorldReady says the Vulkan pass has a
// world to draw — the copies held, or the GPU cache built from this bake; when it turns false (a bake that refilled
// nothing, an error that dropped the cache) BakeWorld bakes the level again. InvalidateVulkanUpload is the cache's
// side of that (vk3d.cpp DestroyWorldCache).
bool VulkanWorldReady();
void MarkVulkanUploaded();
void InvalidateVulkanUpload();

// Turn 797: the world layer's memory, for the REG2_3D_MEM line (debug3d.cpp). Bytes, from the vectors' own
// capacities; the GL tile textures' count (their VRAM is the driver's to report).
struct MemoryUse
{
    int mBatches;
    size_t mCpuVertices; // the batch vertices kept for the Vulkan upload (sBatchVerts)
    size_t mPickTris;    // the pick list (sPickFast, 40 B a triangle)
    size_t mTilePixels;  // the tile pixels kept for the Vulkan upload
    size_t mTileBumpPixels;
    size_t mGroundOcean; // the fallback floor and the sea ring's CPU vertices
    int mGlTiles;        // GL tile textures created by the last bake (art; the relief maps are as many)
    int mGlTilesWithBump;
    bool mCopiesHeld;
};
void MemoryStats(MemoryUse* pOut);

// The batches and tiles, in the order the GL draw uses. Zero batches when the run did not retain the CPU copy.
int VulkanBatchCount();
bool VulkanBatchAt(int index, VulkanBatch* pOut);
int VulkanTileCount();
bool VulkanTileAt(int index, VulkanTile* pOut);
// The fallback floor (holes' lid quads, drawn before the ocean and the batches) and the sea ring round the level:
// the two special draws of the GL world pass, in that order. False when there is none.
bool VulkanGround(VulkanBatch* pOut);
bool VulkanOcean(VulkanBatch* pOut);
} // namespace PortWorld3D
