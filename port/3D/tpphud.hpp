// The 3D view's own part of the HUD: the little picture of the model the crosshair rests on, above the radar.
// The 3D view draws a car from behind, where the roof and the boot of half the models look alike, and a pickup, a
// phone booth or a traffic light from an angle the top-down art never shows; the game's own sprite of the same thing
// says at a glance what the player is looking at, the way the top-down view does. Turn 933: every modelled thing
// (cars, static props, pickups, the crane's mast) — not the bodies (peds).
#pragma once

namespace PortTppHud
{
// From Hud::DrawGui, after the minimap: nothing while the 3D view is off or the crosshair meets no model.
void DrawAimedSprite();
} // namespace PortTppHud
