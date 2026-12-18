// The 3D view's own part of the HUD: the little picture of the car the crosshair rests on, above the radar.
// The 3D view draws a car from behind, where the roof and the boot of half the models look alike; the game's own
// sprite of the same car says at a glance which one the player is looking at, the way the top-down view does.
#pragma once

namespace PortTppHud
{
// From Hud::DrawGui, after the minimap: nothing while the 3D view is off or the crosshair meets no car.
void DrawAimedCar();
} // namespace PortTppHud
