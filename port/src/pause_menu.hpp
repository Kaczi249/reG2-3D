// The in-game pause menu: Escape pauses the game and opens the settings menu (menu.hpp), with RESUME, LOAD
// GAME, QUIT GAME and STATISTICS, the lines of the original's pause screen, and RADIO in a car that has one. In a network
// game it opens over the game going on, with the players and LEAVE GAME.
#pragma once

#include "Player.hpp"

namespace PortPauseMenu
{
bool IsOpen();
// Turn 1220: the open menu hides the whole game: MENU STYLE NEW's pages and the MAP. CLASSIC's panel has the street
// around it.
bool CoversGame();
// reG2-3D (PLAN-VR, turn 1165): closes the menu from whatever page it is on, at its next picture.
void Dismiss();

// Loads what the menu shows and plays as a city starts (fstyle.sty takes a quarter of a second on the
// 3DS), and frees it as the city ends.
void Preload();
void Release();

// A key pressed in game (DIK code); true when the menu took it.
bool HandleKey(s32 action, Player* pPlayer);
// HandleKey's action that opens the MAP at once whatever M does (the touch controls, by the minimap).
const s32 kOpenMapAction = -1;

// A network game's menu (port/net/session/client.cpp), over the game going on: the client's keys, with the character
// each typed (Y and N answer LEAVE GAME's question), and what was chosen in it, once (net::engine::MenuChoice).
bool HandleNetworkKey(s32 action, u16 typed);
s32 TakeNetworkChoice();

// Drawn with the HUD.
void Draw();
// reG2-3D (turn 1190): PHOTO MODE (photo_mode.hpp) is on: its own picture in the place of the whole HUD.
bool DrawPhotoMode();

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a station's name by its number (the game's data\gtaudio\<n>.wav), NULL
// when there is none — the pause menu's RADIO line and the RADIO DIAL (port/src/radio_dial.cpp) show it.
const wchar_t* StationNumberName(s32 number);
// What the player's car radio is tuned to: a station's number, kMixtapeStation, kRadioOff, or 0 for none.
const s32 kMixtapeStation = 12, kRadioOff = 13;
s32 StationNow();

// While the menu draws the original's pause screen lines (Hud_PauseScreen::DrawPause) or the HUD's briefs: true, and where
// a position of the HUD layout goes on screen.
bool IsDrawingStats();
f32 PlaceUi(f32 pos, bool y);
} // namespace PortPauseMenu
