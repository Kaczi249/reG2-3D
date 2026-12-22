// CAMERA EXTRAS of the 3D view (port of the idea of Grand-Theft-Auto-2-Recompiled's camera distance, speed distance
// and look-ahead, MIT, almost-drowned-rat, see docs-3d/PLAN-GTA2-RECOMPILED.md P1.4). Three menu settings in the VIEW
// group of the DISPLAY page; the classic top-down camera keeps the game's own zoom (CAMERA ZOOM / CAR ZOOM):
//   CAMERA DISTANCE  - the 3D boom's length in percent (60 to 200, default 100): the view's distance from the
//                      character on foot and in a car;
//   DISTANCE AT SPEED - in a car the boom grows by up to a quarter as the car reaches its top speed;
//   LOOK AHEAD       - in a car the view's aim point moves up to 1.2 blocks ahead along the view direction with speed
//                      (the boom stays centred on the car, so the orbit turns about the car's own centre).
#pragma once

#include "types.hpp"

namespace PortCameraExtras
{
// The 3D boom's multiplier: CAMERA DISTANCE, and with a car's speed (0 parked .. 1 top speed) DISTANCE AT SPEED.
f32 BoomScale(f32 speed01);
// In a car with LOOK AHEAD: how far (blocks) the view's aim point leads the car with its speed (0..1): up to
// kLeadBlocks, 0 when LOOK AHEAD is off or the car stands still.
f32 LookAheadLead(f32 speed01);
} // namespace PortCameraExtras
