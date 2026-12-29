// MOD MENU — a native, cross-platform port of the GTA2 trainer "gta2-seuko-mod" (izawartka): the player's stats
// (money, health, armor, wanted level with its lock, invulnerability, invisibility, lives, multiplier, gang respect),
// teleport to the MAP's waypoint, spawning cars and controlling the current one, weapons (give, ammo, infinite ammo,
// instant reload), the game's own cheat flags (with a keeper: a flag held on or off) and a quick save; the WORLD page
// (spawn an object, spawn a character), the player's remap and body, entering a car as a passenger, saved vehicles.
// The original is an ASI plugin for the Windows gta2.exe, patching the original binary's addresses; this one lives
// inside reG2-3D and works on every platform.
//
// Keys (the original's, the KEYS page changes them): F11 opens and closes the menu, [ and ] move (also the arrow
// keys), \ chooses (also Enter), left and right change a value, Escape or Backspace goes back, Insert on a row gives
// it a quick key (the row run by that key while the menu is closed). While the menu is open the player's input word
// is empty, so the game does not move or read keys under it.
#pragma once

#include "types.hpp"

namespace PortModMenu
{
// Per logic step: the menu's keys and the upkeep of the toggles it keeps on.
void AfterStep();
// With the HUD, over the rest of it: the panel.
void Draw();
// The local player's input word: none while the menu is up.
u32 InputWord(u32 inputs);
// A level ends: the menu is closed and every toggle is off.
void Reset();

// reG2-3D (GitHub #65): the menu from a gamepad and from the touch controls' MOD button. Offered: the GAME page's
// MOD MENU and CHEATS are both on and a single-player game is running, not paused. PadPress is one press for the next
// logic step; the open menu's Back also ends the KEYS page's wait for a key.
enum PadKey
{
    kPadToggle = 1,
    kPadUp = 2,
    kPadDown = 4,
    kPadLeft = 8,
    kPadRight = 16,
    kPadChoose = 32,
    kPadBack = 64,
};
bool Offered();
bool IsOpen();
void PadPress(u32 keys);

// The same actions the menu runs, for the plugin API (port/src/plugins.cpp, port/include/reg2_plugin.h). Each returns
// 0 / false without a running single-player game.
int GetMoney();
void SetMoney(int money);
int GetHealth();
void SetHealth(int health);
int GetWantedStars();
void SetWantedStars(int stars);
void SetInvulnerable(bool on);
void SetInvisible(bool on);
int GiveWeapon(int weaponKind, int clips); // weapon_type, clips of 10 rounds (-1: full)
int GivePowerUp(int idx);                  // power_up_indices
int SpawnCar(int model, int remap);        // car_model_enum; remap index -1: random
int RepairCar();
bool GetPlayerPos(float* pX, float* pY, float* pZ);
bool Teleport(float x, float y);

// The plugin API's per-step callback (port/src/plugins.cpp): called after every logic step, 1 when it was taken,
// 0 when the table is full (or the same function is already there).
int RegisterTick(void (*pFn)());
} // namespace PortModMenu
