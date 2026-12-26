// HEAT HAZE: the air shimmers over the flames of fires, blasts, burning cars and peds and the flamethrower. The flame
// sprites go into a heat mask as the game draws them; once the world is drawn, the scene is displaced over it.
#pragma once

#include "types.hpp"

class Sprite;

namespace PortHeatHaze
{
// Once the world is drawn, before the HUD.
void Draw();
// Around the game's draw of a sprite, then with NULL: flames go into the heat mask.
void HeatSprite(const Sprite* pSprite);
// reG2-3D (turn 921): the 3D views' heat sources for the post pass (port/3D/pass3d.cpp): 4 floats per source — x, y, z in
// cells and the level 0..1 — strongest first, up to max, and how many were written. The 2D view gets the same heat
// from the flame sprites' mask (AddHeat / DrawHaze in port/renderer/haze.cpp); the 3D views draw no flame sprite
// quads to mask, so the post pass reads these positions instead. Nothing when FIRE EFFECTS is off or
// REG2_3D_HAZE3D=0.
int Sources3D(f32* pOut, int max);
// With the game (PortEffects::EndGame): the heat of its sprites.
void Reset();
} // namespace PortHeatHaze
