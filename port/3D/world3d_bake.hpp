// The bake driver, alone in its own translation unit: MapRenderer's headers and the renderer's mirrored game structs
// cannot be included side by side (the same DMA structures, defined twice), so the pass over the blocks lives here
// and frame3d only asks for it.
#pragma once

#include <vector>

namespace PortWorldBake
{
// Runs every block and level of the level through MapRenderer::RenderBlockAt with world3d capturing the triangles.
// False when there is no level to read yet. With `pAreas` (ChangedAreas' two lists) it bakes only those, for
// PortWorld3D::Patch; false then also means that the change is one for the whole level.
bool Bake(const std::vector<int>* pAreas = nullptr, int areaShift = 0, const std::vector<int>* pColumns = nullptr);

// Puts the frame the game shows now on the faces of the animated tiles and the doors, after the bake and once per
// frame. True when a door has moved.
bool ShowTiles();

// A fingerprint of the blocks that scripts have changed (the columns Map_0x370::mObj lists): when it differs, the
// level has to be baked again. A door that opens leaves it as it is.
unsigned int Edits();

// What changed since the last bake: the columns (y * 256 + x) and the areas of 1 << shift cells (PortWorld3D::Patch) whose
// picture that changes. False when it cannot be told.
bool ChangedAreas(int shift, std::vector<int>* pAreas, std::vector<int>* pColumns);

// The kerb: the carriageway is drawn this far below the pavement so the street reads as a street. The map data knows
// nothing about it, and nothing is written back. Zero until a bake has lowered the roads.
float KerbDrop();

// Whether the map's own traffic arrows mark this cell as carriageway: flat blocks only, a ramp keeps its slope.
bool RoadCell(int x, int y, int level);

// Re-registers the current tile textures that are water (the tile set can be reloaded, which makes the STexture
// objects new): the top-down water flag compares pointers, so the list has to follow the live tile table.
void RefreshWaterTextures();

// True when a resolved tile number (the index gTextureCache_15D8->GetTexture takes) is one of those water tiles.
// MapRenderer knows the number where the renderer only gets the texture, and the STexture objects the two hand
// out turned out not to be the same ones, so the top-down view flags its water by number (kGbhFlagWater).
bool IsWaterTileNumber(unsigned short tile);
} // namespace PortWorldBake
