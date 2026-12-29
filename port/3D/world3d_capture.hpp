// The bake's capture side, alone in its own header: MapRenderer includes this one, and it must not drag in GL types
// (or the Khronos header) next to the game's own.
#pragma once

#include <stddef.h>

namespace PortWorld3D
{
void BeginCapture();
// The same for a part of the level; `pCells` (256x256, row by row) is not 0 where the cells are captured
// again.
void BeginPatchCapture(const unsigned char* pCells);
// The cell captured from here on and its place in the bake's walk over the level.
void SetCaptureCell(int order, int x, int y);
// The lights of the lit sign tiles, once everything is captured.
void MergeNeonTiles();
// A texture that is water: the world shader ripples anything drawn with it. The top-down pass asks the same list
// (IsWaterTexture) so a water tile ripples in both views in the modern lighting mode.
void AddWaterTexture(const void* pTexture);
void ClearWaterTextures();
bool IsWaterTexture(const void* pTexture);
bool IsRoadTexture(const void* pTexture);
// How many water textures the list holds right now (a debug count: the top-down view prints it with its prims).
int WaterTextureCount();
// True when a resolved tile number (the index gTextureCache_15D8->GetTexture takes) names one of those water tiles.
// The 2D map renderer knows the number where the renderer only gets the texture, and the two do not always meet:
// the tile set's STexture for a tile is not the object the water list captured, so a water cell's own tile reached
// the shader without the flag and the top-down view drew it flat.
bool IsWaterTileNumber(unsigned short tile);
// The same question for the tile as the map stores it (the lid/face word's own number, before the animation remap):
// the bake's own water test, which is what the 2D view has in hand where it draws a block.
bool IsWaterLidTile(unsigned short storedTile);
// A spare bit of the primitive flags: gbh_DrawTile draws a water tile with it (MapRenderer.cpp sets it from the tile
// number) and RenderVerts turns it into RS_WATER for the scene shader's water block.
const unsigned int kGbhFlagWater = 0x40000u;
// The world height of the water surface the level paints (the top of the water cells). The planar reflection mirrors
// the camera across this plane; a level without water leaves it very low so no mirror is drawn.
void SetWaterSurfaceZ(float z);
float WaterSurfaceZ();
// The level's water cells, four cells to a bit (64x64): the bake fills it so a frame can ask whether the view has any
// water in it. A batch's box spans the whole map, so the batch culling can never drop a water batch and say that.
void SetWaterBits(const unsigned char* pBits, size_t size);

// A texture the tile set marks as grass or dirt floor: the world shader gives it grain and a slow wind.
void AddGrassTexture(const void* pTexture);

// A carriageway tile: the world shader gives it a damp sheen — a little specular and darker patches where water
// would stand. Purely a surface effect: the map, its heights and its collision are untouched.
void AddRoadTexture(const void* pTexture);
int RoadTextureCount();
// Turn 624: a road-junction texture (the tile set's `road_junction_special` spec): carriageway art for the
// relief exemption only — the wet sheen list above is unchanged.
void AddRoadJunctionTexture(const void* pTexture);
int RoadJunctionTextureCount();

// The kerb: lowers the top surface of every cell `isRoad(x, y, level)` says is carriageway by `drop` cells, so the
// road lies a little under the pavement without the map data being touched. Only horizontal triangles at a cell's
// own top are moved — a sloped block (a ramp) keeps its shape. Returns how many triangles moved.
int LowerRoadSurfaces(float drop, bool (*isRoad)(int x, int y, int level));
// Re-opens the capture without discarding what it holds: the bake closes it to look at what it captured, then adds
// the holes it found to the same mesh.
void ContinueCapture();
void EndCapture();
bool Capturing();

// How many triangles the bake has captured so far. The bake takes the difference across one block to tell whether the
// block produced any geometry at all.
int CapturedCount();
// Drops every captured triangle past `count`: what a tree block the bake replaced with a tree model drew is thrown
// away right after the game's own renderer produced it for that cell.
void TruncateCapture(int count);
// Drops the copies in [from, end): the bake runs each block through the game's renderer from two opposite sides of
// the screen (the renderer drops the faces pointing away from wherever the 2D camera is), so a face the renderer
// draws from both sides arrives twice. Two coplanar faces with opposite winding normals are the map's two-sided flat
// wall (one word per side, each with its own tile, side table and flip/rotation mode): both are kept, and each is
// drawn for its own side only. No uv is ever re-interpreted — the face words are the map's own data. (cellX, cellY)
// is the block's. Returns how many triangles were dropped.
int DedupeCapturedFrom(int from, int cellX, int cellY);
// The level's solid cells, a bit per cell per level: the bake fills them from the blocks it walks, and the draw uses
// them to tell whether the camera can see a batch or a wall stands in the way.
void SetSolidBits(const unsigned char* pBits, size_t size);

// Marks every cell the captured geometry covers, in a grid as SetSolidBits takes.
void MarkGeometryCells(unsigned char* pBits, size_t size);

// Solid cells with no captured geometry (one bit per cell per level): the debug view draws them, so a wall that
// blocks the player without being drawn can be pointed at.
void SetHoleBits(const unsigned char* pBits, size_t size);

// Turn 871: the occluder cells for the occlusion grid — a flat solid block with every storey below it solid and
// drawn (the bake's solid bits without the holes, and without ramps, diagonals or partial blocks). Same grid layout.
void SetMassBits(const unsigned char* pBits, size_t size);

// The cells the fallback floor may cover: a solid cell whose lid the map actually paints. An invisible collision
// cell (a lid with no tile) is not a hole to fill, and painting one put a grey slab on the street.
void SetFloorBits(const unsigned char* pBits, size_t size);

// Whether any triangle in [from, to) has its centre inside that box. The bake asks it whether one face of a block
// reached the capture at all: a face the game's own isometric projection dropped is a wall that exists and is not
// drawn, and a face it did draw must not be built twice (two layers on a ramp was exactly that).
bool CoveredBox(int from, int to, float minX, float maxX, float minY, float maxY, float minZ, float maxZ);
// As CoveredBox, also telling which side of the face the captured triangles in the box lie on: bit 1 for the
// same facing (dot > 0), bit 2 for the opposite. A thin shaped block can draw its two sides on one plane, and a
// repair of the missing side must not be fooled by the other one.
int CoveredBoxFacing(int from, int to, float minX, float maxX, float minY, float maxY, float minZ, float maxZ,
                     float nx, float ny, float nz);

// The shade of a face the bake rebuilt itself when the fill file names no face-shade group: the 3D takes the shade
// from the face's normal instead. Every other negative shade is the group code -(group + 1) itself (the game's
// face-shade groups, PortPass3D::FaceShadeGroups: 0 the -x wall .. 4 the lid .. 7 an east slope).
extern const float kBakeShadeFromNormal;
// One triangle as the game produced it: world corners in level cells, UV in the tile's pixels, and the STexture the
// game would have sampled (its identity, not a copy). `alpha` is the game's own answer to whether the tile is drawn
// with a cut-out: lamp posts, fences and scaffolding have transparent pixels. `shade` is the per-face colour the
// game's own draw call passed for it (MapRenderer's set_shading_lev face colour, 0..1: the top-down scene shader
// multiplies the tile's art by it); a face the bake rebuilt itself passes kBakeShadeFromNormal (no draw call: the
// shade comes from the face's normal) or a group code from the fill file's `shade` column. Returns false when no
// bake is running.
bool CaptureTriangle(const void* pTexture, const float world[3][3], const float uv[3][2], bool alpha,
                     float shade = kBakeShadeFromNormal);
// The bake's own faces (a wall the game's renderer culled and the bake rebuilt) go through the same capture; this
// marks them so a dump can tell them from the game's own triangles.
void SetCaptureFromBake(bool fromBake);

// The boundary faces the game's own renderer drew (one per cell side per level): `axis` 0 for the x planes (a
// block's left/right side), 1 for the y planes (top/bottom); `plane` the boundary coordinate 0..256, `along` the
// cell coordinate across the plane. The bake asks it before adding a wall the map's own word leaves blank, so a
// repair does not put a second face on a wall the neighbour across the boundary already drew.
bool WallBoundaryCovered(int axis, int plane, int along, int level);
// A range of triangles the bake added for such a boundary: after the whole level is captured the boundary may turn
// out to have been drawn after all (by a neighbour visited later), and FinalizeWallGaps drops those triangles.
void AddGapRange(int from, int to, int axis, int plane, int along, int level);
// Returns how many triangles were dropped as double faces.
int FinalizeWallGaps();

// The map's own tile number for a texture: the bake walks the tile table once, so a surface the pick names can be
// reported as the number the map data uses ("tile 577") instead of an address a screenshot cannot be compared with.
void RegisterTileNumber(const void* pTexture, int tileNumber);
// Whether a see-through side with this tile (0..1023) has something to look through: a fence, not a painted wall.
bool TileHasHoles(int tileNumber);

// The triangles from `from` on that show `pTexture` belong to `pKey` from now on. Doors of one kind share their tiles,
// so each door needs a key of its own.
void KeyCaptured(int from, const void* pTexture, const void* pKey);

// The faces captured with `pKey` show `pTexture` from now on, a texture of the same tile set. The bake names all the
// art an animated tile will show this way, the one of now last. True when they showed another one before.
bool ShowTile(const void* pKey, const void* pTexture);

// What the reticle is pointing at: the nearest captured triangle under a screen ray, its tile and whether the tile is
// a cut-out. A report that says "the black rectangle is at cell 178,103 lvl 4 tile 596" can be acted on; a report
// that says "there is a black rectangle" cannot.
struct PickResult
{
    bool mHit;
    float mPoint[3];
    float mNormal[3];
    const void* mTexture;
    bool mAlpha;
    int mTileNumber;
    // Turn 680: what the face is, for the coordinates HUD — the bake's own fill or the map's face, the block's own
    // word and shape code, and the fill record (facefills_<map>.csv) that painted it.
    bool mBake;          // the bake added this face (a fill record)
    bool mOneSided;      // the map draws the other side as a face of its own
    float mDistance;     // eye to the hit point, in cells
    unsigned short mMapWord;   // the map's own 16-bit word of that block face (0 when the map has none)
    unsigned char mSlope;      // the block's shape code (slope bits)
    bool mHasFill;             // the fill file has a record for this face
    int mBlock[3];             // the block the face belongs to (x, y, level)
    int mSide;                 // 0 left -x, 1 right +x, 2 top -y, 3 bottom +y, 4 lid, 5 underside
    unsigned short mFillTile;
    unsigned char mFillRotation;
    unsigned char mFillFlip;
    char mFillKind[24];
};
// `u` and `v` are 0..1 across the frame, `v` from the top, as the camera's own projection uses them.
bool PickAt(float u, float v, PickResult* pOut);
// The map's own word and shape code for one block face (side: 0 left -x, 1 right +x, 2 top -y, 3 bottom +y, 4 lid,
// 5 underside) — the HUD names a face in the map data as well as in the bake's fill file.
unsigned short LookupMapWord(int x, int y, int level, int side);
// Turn 1007: for a point shut in by the map's faces, seen from behind on every side and above (inside a house), the
// height of the roof over it; negative for one in the open.
float RoofOver(float x, float y, float z);
float OpenAhead(float x, float y, float z, float dx, float dy, float reach); // turn 1033: to the first wall, level
unsigned char LookupMapShape(int x, int y, int level);
// The fill record the bake read for one block face; false when the fill file has none for it.
bool LookupFill(int x, int y, int level, int side, unsigned short* pTile, unsigned char* pRotation,
                unsigned char* pFlip, char* pKind, int kindSize);

// A tree the map paints as a cut-out lid tile (its branch art at a level above the ground). The bake drops that flat
// picture from the world mesh and hands the cell here instead; the 3D view draws a tree model standing on the ground
// under it (a 2x2 block of canopy tiles is one tree). The 2D view is untouched. `mVariant` indexes tree_0..2.
struct MapTree
{
    float mX, mY, mZ;
    float mScale;
    float mAngle;
    int mVariant;
};
void SetMapTrees(const MapTree* pTrees, int count);
const MapTree* GetMapTrees(int* pCount);
} // namespace PortWorld3D
