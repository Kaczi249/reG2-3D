// FIRE SMOKE: a ragged plume of wisps (the game's own smoke frames) and a few embers over burning cars, wrecks and
// fires, and a plume after a blast, as billboard particles. Purely visual.
#pragma once

#include "types.hpp"

namespace PortFireSmoke
{
// In the map's draw, after the sprites of each layer from 1 to 7 (MapRenderer::Draw): the smoke and embers whose
// height is in that layer (7: and above), but none under its fire's, so that the blocks drawn next hide them as they
// hide the game's sprites.
void DrawLayer(s32 layer);
// reG2-3D (turn 1167): one of the fires this draws whole, in the eye views as particles (port/3D/particles3d.hpp).
bool Knows(const void* pExplosion);
// With the game (PortEffects::EndGame): its fires, and the smoke frames read from its style.
void Reset();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the burning fires, for the weather's fog (port/src/weather.cpp): x, y,
// z, reach in blocks, strength 0..1. A wisp near one glows orange and thins over its heat (the rat port's
// gta2_carfire_haze).
s32 Haze(f32 (*pOut)[5], s32 max);
} // namespace PortFireSmoke
