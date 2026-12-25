// LIGHTING's DAY-NIGHT CYCLE: the hour from the level's ticks, the NOON look by day and the level's own
// (DUSK) ambient by night, the lights fading in at dusk and out at dawn, and a slight tint.
#pragma once

#include "types.hpp"

namespace PortDayNight
{
// A level starts: at the hour its save was written, START TIME without one or from a save written before it.
void Start(const char_type* pSaveName);
// START TIME changed: the level goes on from it.
void ForgetSavedHour();
// CYCLE LENGTH is about to change: the level goes on from the hour it has, at the new pace.
void KeepHour();
// The time of day in minutes from midnight, as saved.
u16 Minute();

// In place of gbh_SetAmbient for the level's ambient, before anything of the frame is drawn.
void SetAmbient(f32 ambient);

// CLOCK: the hour on the HUD, by the money.
void DrawClock();

// reG2-3D: the level's clock as an hour in [0, 24), for the 3D lighting and the water.
f32 Hour();

// How much of their light the level's lights give this frame: 0 at NOON, 1 with LIGHTING, 0 to 1 in the cycle.
f32 LightsShare();

// gLighting, but false by day in the cycle: cars keep their lights in their sprite, as at NOON.
bool Lit();
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D lighting API (day_night3d.cpp)

// The level's lighting as the top-down view has it this frame: the ambient multiplier its tiles are drawn with
// (already tinted by the cycle), how much of it is daylight (1 noon, 0 night, the DUSK look or an unlit NOON) and
// how much of the level's own lights shows. The 3D view takes these numbers instead of keeping a clock and a sun
// of its own, so the two views cannot show different times of day.
struct LevelLighting
{
    f32 mAmbientR;
    f32 mAmbientG;
    f32 mAmbientB;
    f32 mDay;
    f32 mLights;
};
// As of the frame the top-down view last drew.
LevelLighting Lighting();
// The level's own ambient as MapRenderer handed it in, and the cycle's daylight at a given hour (0 night, 1 day):
// the two numbers day_night3d.cpp builds the 3D view's lighting from.
f32 AmbientLevel();
f32 DaylightAt(f32 hour);
// The same for an hour of the cycle, whatever the clock says now (the 3D sun's debug dump reads this).
LevelLighting LightingAtHour(f32 hour);

// Turn 851 — our own lighting under MODERN LIGHTING (the shader on, day_night3d.cpp): the map's own ambient
// (MapRenderer::mAmbient, a script's SET_AMBIENT) is the original renderer's light and is not read. `day` is the
// cycle's weight (1 noon, 0 night): full white by day, the low sun's warm half-light, a cool moonlit night at our
// own level (REG2_3D_NIGHTAMBIENT, 0.30 by default). Both the 3D frame's uAmbientLight and the top-down scene's
// uAmbient take these numbers. OwnAmbientOn is false with the shader off or REG2_3D_OWNLIGHT=0 (A/B).
bool OwnAmbientOn();
void OwnAmbient(f32 day, f32* pR, f32* pG, f32* pB);
} // namespace PortDayNight
