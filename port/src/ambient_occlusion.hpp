// Ambient occlusion from the map's blocks: how much of each block is solid, handed to the renderer, which
// darkens the ambient light in corners and at the foot of walls (AMBIENT OCCLUSION setting).
#pragma once

#include "types.hpp"

namespace PortAmbientOcclusion
{
// Once per drawn frame, before the map: builds the volume for a new map and keeps it in step with block changes.
void Update();
// reG2-3D: the blocks changed: the whole volume is brought up to them now, not over the next two seconds (Update).
void BlocksChanged();
// reG2-3D: the next Update works all of it out from the map again (the test API's `rebake`).
void ReadAgain();

// reG2-3D: for the light on the 3D view's cars (turn 1059).
// What the renderer bakes from the same blocks for a tile, worked out for one point (in blocks) for a body that is not
// a tile - a car: the share of the sky open over it (1 in the open, about a half in a narrow street, 0 under a deck)
// and how much of the ambient light a face turned up loses there (0 to the setting's strength). 1 and 0 while AMBIENT
// OCCLUSION is off, as the tiles then have neither.
f32 SkyOpenAt(f32 x, f32 y, f32 z);
f32 UpOcclusionAt(f32 x, f32 y, f32 z);
} // namespace PortAmbientOcclusion
