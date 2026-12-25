// reG2-3D (turn 844, turn 846, turn 848): HAPTICS — the gamepad's surface rumble while driving (grass and dirt as a
// heavy rumble; the sidewalk's slabs, the metal floor's plates and wooden planks in impulses timed by the speed; the
// carriageway and water quiet) and DualSense adaptive trigger effects (driving: the throttle's resistance follows the
// car's own weight and how near the speed is to its top, softer on loose surfaces, the brake's follows the speed and
// the weight, both pushed back by the ground's own shake in time with the rumble, and the brake vibrates with the
// wheels locked or the handbrake on; on foot: a gun's trigger break on the attack trigger while a weapon is in hand,
// none for the fists and none while aiming). VIBRATION switches the rumble, DUALSENSE the trigger effects. The rumble
// is mixed with the event shakes in compat/src/pad.cpp (port_Rumble, port_SurfaceRumble) and the trigger effects go
// through SDL_SendGamepadEffect (DualSense only: the PS5 HIDAPI driver's effects report, port_SetAdaptiveTriggers).
#pragma once

namespace PortHaptics
{
// Once a logic step, after the game has moved the player (Source/winmain.cpp, PortRunGameFrame).
void AfterStep();
} // namespace PortHaptics
