// reG2-3D (turn 844): HAPTICS — the gamepad's surface rumble while driving (the sidewalk's slabs, grass and dirt,
// wood and metal floors) and DualSense adaptive trigger effects (driving: the throttle and brake triggers pull back
// with speed and grip, the brake vibrates with the wheels locked or the handbrake on; on foot: a break point where the
// aim engages and a gun's trigger break on the attack trigger). VIBRATION switches both. The rumble is mixed with the
// event shakes in compat/src/pad.cpp (port_Rumble, port_SurfaceRumble) and the trigger effects go through
// SDL_SendGamepadEffect (DualSense only: the PS5 HIDAPI driver's effects report, port_SetAdaptiveTriggers).
#pragma once

namespace PortHaptics
{
// Once a logic step, after the game has moved the player (Source/winmain.cpp, PortRunGameFrame).
void AfterStep();
} // namespace PortHaptics
