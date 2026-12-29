// The port's lights among the game's, with the dusk lighting: car headlights (CAR HEADLIGHTS), and brake
// lights, explosions, fires, burning peds, flamethrowers, electro gun arcs, rockets and muzzle flashes
// (LIGHT EFFECTS), where the game has none of its own.
#pragma once

#include "types.hpp"

namespace PortLights
{
// With the level's lights.
void Submit(s32 min_x, s32 min_y, s32 max_x, s32 max_y);
// reG2-3D (turn 609): the same for the 3D view (where the game's 2D renderer, and so Submit, does not run): refills the
// renderer's light list for the area around the character, without the neon signs (the 3D view reads those
// itself). Called from frame3d.cpp GatherFrameLights.
void Submit3D(f32 focusX, f32 focusY);
// FIRE SMOKE's lights: the fires' and blasts' (LIGHT EFFECTS) for the smoke only, their intensity times scale, so
// that it is lit by them where the world is not (NOON, the cycle's day).
void SmokeLights(f32 scale);
// With the game (PortEffects::EndGame): the lamp centres found in its style's sprites.
void Reset();
// NEON SIGNS (docs/re/lighting.md, the rat port's heuristic): the map objects whose sprite texture is a lit sign (many
// bright saturated texels, many dark, few mid tones) and the lit 64 x 64 world tiles. Each row: x, y, z, r, g, b
// (0..1), radius in blocks, intensity (0..1). The top-down view adds them in Submit; the 3D view calls this itself
// (its lights are the level's grid, not Submit's).
s32 NeonLights(s32 min_x, s32 min_y, s32 max_x, s32 max_y, f32 (*pOut)[8], s32 max);
// A lit world tile face drawn by the game's own renderer in the top-down view (port/renderer/gbh_api.cpp's
// DrawTile): `world` its four corners in level cells. Recorded for the next frame's lights, one light per sign.
void NeonTileFace(const void* pTexture, const f32 world[4][3]);
// A lit tile triangle of the 3D world bake (port/3D/world3d.cpp CaptureTriangle): the same, kept for the session.
void NeonTileTriangle(const void* pTexture, const f32 world[3][3]);
// The world bake starts over: drops the baked tile lights and the last drawn frame's.
void ResetNeonTiles();
bool IsNeonTile(const void* pTexture);
unsigned long long NeonTilesSum();
// reG2-3D (docs-3d/UPSTREAM-3D.md): declaration of LampPixel
// Where a car sprite's lit lamp sits, in sprite pixels from the sprite's centre, taken from the delta the game itself
// draws for that lamp (`Car::SetHeadlightDeltas`: delta 6, mirrored for the other side). The same pixels the top-down
// lights are placed from, so a 3D model can put its lamps exactly where the game has them — no threshold on the art.
bool LampPixel(s32 spriteIdx, u8 delta, bool mirrored, s8& px, s8& py);
} // namespace PortLights
