// PUNCH: attack with the fists even with a weapon drawn — the rat port's PUNCH option (docs-3d/PLAN-GTA2-RECOMPILED.md
// P2.3, its gta2_punch_pressed).
//
// A binding of the port alone (control 17, like SPRINT and the WEAPON WHEEL): its pad default is the HORN OR TAUNT
// button (X), which it takes while the option is on and the player is on foot; its key is G. While the control is held
// on foot the local game's input carries the attack bit and the player's drawn weapon is left out of the ped's hands
// (Player::GetCurrPlayerWeapon returns NULL: the ped reads no weapon and punches), so the HUD and the ammo stay as
// they were. Single player only (the network game's input is its own).
#pragma once

#include "types.hpp"

namespace PortPunch
{
// The PUNCH setting (port_punch, default off).
bool Enabled();
// PUNCH held now, in a game, on foot, the option on: the attack is the fists'.
bool Held();
// The local game's input word with PUNCH's attack bit when it is held (Source/winmain.cpp).
u32 InputWord(u32 inputs);
} // namespace PortPunch
