// reG2-3D (turn 778): the level's triangles as the pause menu's flat MAP picture reads them — the same faces the 3D
// view draws (lids, slopes, diagonal and partial blocks, the bake's fills), seen straight from above.
#pragma once

namespace PortWorld3D
{
// Captured by the world bake alike on the GL and the Vulkan paths, so the MAP picture needs neither one's CPU copies.
// `mWorld` is the corners in cells (x, y and the height z), `mUv` them in the tile's own texels, `mTexture` the game's
// tile (an STexture) and `mAlpha` that the game draws the tile as a cut-out (its see-through texels are holes).
struct MapTriangle
{
    const void* mTexture;
    float mWorld[3][3];
    float mUv[3][2];
    bool mAlpha;
};
int MapTriangleCount();
bool MapTriangleAt(int index, MapTriangle* pOut);
} // namespace PortWorld3D
