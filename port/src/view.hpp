// The drawn view's projection between the ground and the screen, for TWIN STICK's aim.
#pragma once

#include "types.hpp"

class Sprite;

namespace PortView
{
// Before a game draw, once the camera is where the frame shows it.
void BeginDraw();

// The last frame's projection between the ground at height z and the screen, in the game's screen pixels.
void GroundToScreen(f32 x, f32 y, f32 z, f32* pX, f32* pY);
void ScreenToGround(f32 x, f32 y, f32 z, f32* pX, f32* pY);

// reG2-3D: what the two above go by (the camera's x, y, z, its scale and the screen's centre), for a replay, whose steps
// aim through the recorded view (step_input.hpp); LeaveStep puts the drawn one back.
void GetProjection(f32 out[6]);
void EnterStep(const f32 projection[6]);
void LeaveStep();

// The layer of the map's draw (MapRenderer::Draw, 1 to 7) the sprite is drawn in: its height's, on a slope the one above,
// after the slope's own blocks. What it leaves on the ground or in the air there belongs in the same one.
s32 LayerOf(const Sprite* pSprite);
// reG2-3D (docs-3d/UPSTREAM-3D.md): the same for a place on the ground, from the map's blocks within reach of it. For the
// game's steps: LayerOf fills the sprite's caches and the block search's globals, which belong to the game.
s32 LayerAt(f32 x, f32 y, f32 z, f32 reach);
} // namespace PortView
