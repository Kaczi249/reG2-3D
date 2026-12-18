// TOP-DOWN SPRITE SHADOWS: the sprites the top-down view draws (decorations, objects, cars, peds) as casters in
// the sun's shadow map. The game draws its sprites through the 2D layer, so they never reach the 3D world's depth
// pass; this module records their quads during the sprite layer of one frame and draws them as upright cards in the
// next frame's sun pass, alpha-tested against the sprite's own art so a fence or a grating lets the light through.
#pragma once

#include "gl_funcs.hpp"
#include "gta2_api.hpp"
#include "tdsprites_api.hpp"

namespace PortTdSprites
{
// Draws the committed sprites into the bound shadow map (the sun's pass): upright cards projected through the
// light's own basis, the sprite's alpha tested so transparent artwork casts no shadow.
void DrawShadow(const GLFuncs& gl);

void Shutdown();
} // namespace PortTdSprites
