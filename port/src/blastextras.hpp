// EXPLOSION EXTRAS (the rat port's gta2_blast.c, its pictures only; docs-3d/PLAN-GTA2-RECOMPILED.md P1.6):
// SCORCH MARKS where a blast went off (a burnt patch, a minute, then it fades), DEBRIS off a car that blows up
// (pieces in the car's own paint and dark metal, some glowing at first with a trail of embers, flying, spinning,
// bouncing, lying half a minute) and the blasts themselves, as the weather's fog reads them. Purely visual, own
// random numbers, time on the game's clock (a paused game holds everything still).
#pragma once

#include "types.hpp"

namespace PortBlastExtras
{
// In the map's draw, after the smoke of each layer from 1 to 7 (MapRenderer::Draw): the scorch marks and the pieces
// at that height. In the 3D view the same call emits the renderer's own effect quads instead of the 2D ones.
void DrawLayer(s32 layer);
// With the game (PortEffects::EndGame): nothing carries over into the next level.
void Reset();
// The blasts of the last seconds, for the fog: x, y, z, age in seconds, id (a new id pushes the wisps away).
s32 RecentBlasts(f32 (*pOut)[5], s32 max);
// The shock waves running now, the newest first, for the 3D views' post pass: two rows each, x, y, z, radius and strength,
// thickness of the front, 0, 0. How many there are; REG2_3D_SHOCKWAVE=0 none.
s32 ShockWaves(f32 (*pOut)[4], s32 max);
} // namespace PortBlastExtras
