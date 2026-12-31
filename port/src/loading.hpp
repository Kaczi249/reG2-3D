// The loading screen after gta2-frontend-fix's PS1-style one (docs-3d/PLAN-GTA2-FRONTEND-FIX.md P1.3): one of the
// original game's PlayStation loading pictures (data\frontend\Load00..03.tga, installed into the game data — the
// repository ships none) with a progress bar over it, and no text (the original's page is the picture alone, and a
// label would have to change font halfway through the boot). Shown on the frontend's loading page
// (Frontend::DrawLoading, inside the frontend's scene) and while the map boots (InitializeGame:
// Begin/Progress/Finish, each drawing a frame); without the pictures it draws nothing and the original page stays.
#pragma once

#include "types.hpp"

namespace PortLoading
{
// The frontend's Loading_15 page: draws the picture and the bar inside the scene the frontend began; false when the
// art is missing and the original page should be drawn instead.
bool DrawPage();

// The level boot, from InitializeGame: Begin draws the first frame, Progress a real stage (fraction 0..1, never
// going backwards), Finish eases the bar to 100 % and holds a minimum time when a player started the level (not a
// skip_frontend test run; REG2_3D_LOADINGHOLD=<ms> overrides the hold in tests).
void Begin();
void Progress(f32 fraction);
void Finish();
// reG2-3D (turn 763): called from Vid_FlipBuffers after the frame is presented; the first flip after Finish is the
// game's own frame (the loading picture's flips come before), and the mixer held since Begin goes on with it.
void AfterFlip();

// reG2-3D (turn 1136): the local player's input word, once a step. A click or a key pressed while the level loads belongs
// to the loading picture: it used to wait in the keyboard's queue, and the first step made a punch of it. A control other
// than the four directions counts again once it has been let go in the game.
u32 InputWord(u32 inputs);

// True from Begin to Finish: the frames drawn then are the loading screen, not the game's, so the top-down lighting
// pass must stay out of them (its level bake needs the booted map, and Begin's frame is drawn before BootGame).
bool Active();
} // namespace PortLoading
