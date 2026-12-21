// SPRINT with a stamina bar and JUMP ASSIST (port of the idea of Grand-Theft-Auto-2-Recompiled's gta2_state.c, MIT,
// almost-drowned-rat, see docs-3d/PLAN-GTA2-RECOMPILED.md P1.3).
//
// SPRINT: holding the SPRINT key (compat/src/pad.cpp, binding 15, Left Shift by default) on foot scales the player's
// walk/run speed by 1.4 while the stamina bar lasts; the bar refills after a pause and the sprint locks until it is
// full again. JUMP ASSIST: every jump of the player goes 15 % further. Both are single player only (a network game
// keeps the original's speed).
#pragma once

#include "fix16.hpp"

class Char;

namespace PortPlayExtras
{
// A level starts: the stamina is full.
void Start();
// Char::Update, at its entry (before the step along the state): sets the player's speed for this step.
void BeforeCharUpdate(Char* pChar);
// Char::DoJump, after its speed: JUMP ASSIST's multiplier on a jump's speed.
Fix16 JumpSpeed(Char* pChar, Fix16 velocity);
// With the HUD: the stamina bar while it is not full or just used.
void Draw();
} // namespace PortPlayExtras
