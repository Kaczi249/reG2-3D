// WEAPON WHEEL (port of Grand-Theft-Auto-2-Recompiled's gta2_wheel.c, MIT, almost-drowned-rat, see
// docs-3d/PLAN-GTA2-RECOMPILED.md P2.1): while its button is held (the WEAPON WHEEL binding, T by keyboard and, by
// default, the PREVIOUS WEAPON pad button with a hold — a short tap stays PREVIOUS WEAPON) the weapons the player has
// make a closed pie around the screen's centre, one piece per weapon, the pictures sized to fit their piece; the
// right stick points at a piece, NEXT / PREVIOUS WEAPON step round it, letting go takes the pointed one. In a car
// the car's own weapons are a second set, a top piece (WEAPONS / VEHICLE) toggles between them (pointed for a
// moment). Single player runs at a quarter of the speed while the wheel is up; a network game keeps its speed and
// makes the change with NEXT / PREVIOUS WEAPON presses over the game's ticks, so every player sees the same.
#pragma once

#include "types.hpp"

namespace PortWeaponWheel
{
// Per logic step, before the game's step: the wheel's own state (the button, the stick, the steps) and the local
// player's input word with its presses in — the weapon and attack keys are held back while the wheel is up, and
// after letting go the wanted weapon is reached (at once in single player, by NEXT / PREVIOUS presses in a network
// game).
u32 InputWord(u32 inputs);
// NEXT WEAPON (1) or PREVIOUS WEAPON (-1) pressed while the wheel is up, or that many notches turned: round the pie.
void Step(s32 pieces);
// The logic step's length in microseconds: a quarter of the speed while the wheel is up in a single-player game
// (WHEEL SLOW MOTION).
s32 StepUs(s32 stepUs);
// The wheel is up: the pad's right stick points at the pie, not at the aim.
bool Open();
// The weapon the HUD should show: in a network game the weapon wanted while the wheel's switch walks to it
// (so the pictures do not flick by); otherwise the current one.
s16 HudWeapon(s16 current);
// A weapon type the game was shipped without (11..14, 23 and up): only a cheat gives it, and it has no picture.
bool Cut(int weapon);
// Whether the WEAPON WHEEL setting is on (compat/src/pad.cpp: a pad button shared with PREVIOUS WEAPON is the
// wheel's only while it is on; otherwise the button is plainly PREVIOUS WEAPON).
bool Enabled();
// With the HUD, over the rest of it: the pie.
void Draw();
// PLAN-VR: from the headset's eyes the pie hangs in the room beside the hand. Before the HUD; Draw leaves it out then.
void DrawInSpace();
// A level starts (a new player): the wheel is closed.
void Start();
// With the game (PortEffects::EndGame).
void Reset();
} // namespace PortWeaponWheel
