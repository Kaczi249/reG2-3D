// SPRINT with a stamina bar and JUMP ASSIST (port of the idea of Grand-Theft-Auto-2-Recompiled's gta2_state.c, MIT,
// almost-drowned-rat, see docs-3d/PLAN-GTA2-RECOMPILED.md P1.3).
//
// SPRINT: holding the SPRINT key (compat/src/pad.cpp, binding 15, Left Shift by default) on foot scales the player's
// walk/run speed by 1.4 while the stamina bar lasts; the bar refills after a pause and the sprint locks until it is
// full again. JUMP ASSIST: every jump of the player goes 15 % further. Both are single player only (a network game
// keeps the original's speed). ANALOGUE WALK is here too: a stick part of its way walks (kWalkInput below).
#pragma once

#include "fix16.hpp"

class Char;
class Player;

namespace PortPlayExtras
{
// ANALOGUE WALK with the CLASSIC controls, in the input word: the first bit above the original's 22 (input_bits.hpp).
// Set, the player goes at a walk while FORWARD or BACKWARD is held, else he runs. A replay's records carry its changes
// (port/patches/InputRecorder_67F8B0.cpp.patch), a network game's commands the bit (port/net/core/protocol.hpp).
// The 3D view's and TWIN STICK's walk is not in the word at all, its pace neither.
const u32 kWalkInput = 0x400000;
// The pad now: kWalkInput if the stick that holds FORWARD or BACKWARD in <controls> is only part of its way, else 0.
u32 StickWalk(u32 controls);
// Player::SetInputs: takes the bit out of the word (the game never sees it) and keeps it for this step.
u32 TakeWalk(const Player* pPlayer, u32 inputs);
// A level starts: the stamina is full.
void Start();
// Char::Update, at its entry (before the step along the state): sets the player's speed for this step.
void BeforeCharUpdate(Char* pChar);
// Char::DoJump, after its speed: JUMP ASSIST's multiplier on a jump's speed.
Fix16 JumpSpeed(Char* pChar, Fix16 velocity);
// With the HUD: the stamina bar while it is not full or just used.
void Draw();
} // namespace PortPlayExtras
