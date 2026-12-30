// The GTA San Andreas style HUD (HUD STYLE: NEW), after gennariarmando/classic-hud's SA layout: in the top right the
// weapon in a rounded black frame with its ammo below, the clock in white digits, the armor bar above the health bar
// and the green cash below them; under those the wanted level, the lives and the multiplier; the gang respect bars
// in the top left, redrawn as smooth bars; the area and car names in the bottom right. Built from the game's own
// sprites and digit art. The original HUD stays in Hud.cpp and both are picked by HUD STYLE in the DISPLAY page
// (settings.cpp), the classic one by default. The radar is left as the game's own (MINIMAP, MINIMAP ONLY, MINIMAP
// STYLE).
#pragma once

#include "types.hpp"

namespace PortHudSa
{
// HUD STYLE is NEW and a single-player game runs: the classic HUD's cash, lives, multiplier, ammo, power-ups, wanted
// level, hearts, clock, gang respect bars and the zone and car name banners are left to this module.
bool Active();

// From Hud::DrawGui where the classic stats, wanted level, health, zone and car name were drawn: the new HUD when
// Active(), nothing otherwise. textFont, zoneFont and carFont are the game's HUD fonts (Hud.cpp's sPlayerStatsFont,
// sZoneNameFont and sCarNameFont).
void Draw(s16 textFont, s16 zoneFont, s16 carFont);

// reG2-3D: the port's HUD overlays in both HUD styles: the SPEEDOMETER (GitHub #218) and the DAMAGE FLASH
// (GitHub #161), each shown while its option is on.
void DrawOverlays(s16 textFont);

// reG2-3D (PLAN-VR): the HUD on the wrists in a headset (port/vr/vr_wrist.inl), before anything else of the HUD.
void DrawWrists();
// The cash, the wanted level, the lives, the multiplier and the gangs' respect in a row, in this box of a menu canvas
// (its scale, left and top in the frame): the headset's pause menu.
void DrawStatus(f32 scale, f32 canvasLeft, f32 canvasTop, f32 left, f32 top, f32 right, f32 bottom);
} // namespace PortHudSa
