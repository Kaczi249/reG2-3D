// The GTA San Andreas style HUD (HUD STYLE: NEW): the clock, cash, wanted level, health and armor bars, the weapon
// with its ammo, the lives and the multiplier in the top right, and the area and car names in the bottom right. It
// draws with the game's own fonts and sprites; the original HUD stays in Hud.cpp and both are picked by HUD STYLE in
// the DISPLAY page (settings.cpp), the classic one by default. The radar is left as the game's own (MINIMAP, MINIMAP
// STYLE).
#pragma once

#include "types.hpp"

namespace PortHudSa
{
// HUD STYLE is NEW and a single-player game runs: the classic HUD's cash, lives, multiplier, ammo, power-ups, wanted
// level, hearts, clock position and the zone and car name banners are left to this module.
bool Active();

// From Hud::DrawGui where the classic stats, wanted level, health, zone and car name were drawn: the new HUD when
// Active(); puts the classic cash colour back after a switch to CLASSIC. textFont, zoneFont and carFont are the game's
// HUD fonts (Hud.cpp's sPlayerStatsFont, sZoneNameFont and sCarNameFont).
void Draw(s16 textFont, s16 zoneFont, s16 carFont);
} // namespace PortHudSa
