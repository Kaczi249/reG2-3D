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

// Whether any water cell is inside the view: the reflection pass is a whole second scene, and with no water on the
// screen it was drawn for nothing (measured at a third of the frame). Its data comes from world3d_capture.hpp.
bool WaterInView();

int Triangles();
int TileCount();
void Reset();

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
} // namespace PortWorld3D
