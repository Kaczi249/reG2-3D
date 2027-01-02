// WEATHER: one ON/OFF setting that runs the whole weather simulation (port of the idea of
// Grand-Theft-Auto-2-Recompiled's gta2_weather.c and gta2_fog.c, MIT, almost-drowned-rat, see
// docs-3d/PLAN-GTA2-RECOMPILED.md P1.5).
//
// When on, the sky wanders by itself through logical stages — clear, partly cloudy, overcast, light rain, rain and
// thunderstorm — weighted by the time of day (storms in the afternoon). Every stage
// is one consistent state (sun, cloud cover, rain, storm and the sky colours together), and each change blends
// the whole state smoothly into the next over tens of seconds: no snapping, and no sun shining through rain. The
// simulation runs on the world's clock (PortFrameLoop::WorldSeconds, so the pause menu holds it) and uses its own
// random numbers: a network game's lockstep is untouched. With the setting off, the
// sky goes over to the one weather chosen in the menu (PortSettings::WeatherKind) and stays there, with as much
// fog as the FOG setting has (PortSettings::WeatherFog). When on, the fog comes of the hour and the weather: thickest at
// dawn, a mist in drizzle and rain, none in a fair afternoon.
//
// The fog's pictures are the style's own cloud and dust sprites (code_obj2 frames 438..445, 319..320, 410..411):
// big patches at a few heights between the street and the camera, drifting with the wind and fading in and out, and
// a thin veil over the whole picture. Top-down those are quads in the game's own projection; in the 3D view they
// are the renderer's soft billboards around the camera, and the 3D pass's own fog (uFogDensity) follows the state.
#pragma once

#include "types.hpp"

namespace PortWeather
{
// A level starts: the weather begins afresh.
void Start();
// The weather of a save (turn 1219): the sky and where it is going, the fog and how wet the streets are. Restore follows
// Start; what it does not know leaves the weather afresh. With DYNAMIC WEATHER off the menu's choice stays.
const u32 kKeptBytes = 256;
void Keep(u8* pOut);
void Restore(const u8* pIn);
// The fog's wisps density at this moment (0 none, 1 .. 3 thick); advances the whole weather simulation to the
// world's time now (the call both views make once a frame). REG2_3D_FOG=<0..3> fixes it for a measurement.
f32 Density();
// The top-down view, once per frame after the game's sprites (MapRenderer::Draw): the veil and the wisps over the
// map, in the game's own top-down projection. Nothing in the 3D view.
void DrawTopDown();
// The 3D view, once per frame with the camera (port/3D/frame3d.cpp): the wisps as soft billboards around the
// view, the rain streaks and sounds, and the 3D pass's continuous weather state (unless REG2_3D_WEATHER fixes the
// pass's preset itself). tanHalfFov and aspect are the camera's own lens, so the top-down view knows the street box
// it covers and keeps the rain inside it.
void Add3D(const f32* pEye, const f32* pFwd, const f32* pFocus, f32 tanHalfFov, f32 aspect);
// Every frame drawn, the paused ones too (PortFrameLoop::BeginDraw): no rain is heard in the pause and its menu, where
// the two views above are not drawn and would leave its loops running (turn 1162).
void HoldSounds();
// With the game's end (PortEffects::EndGame): the wisps are forgotten.
void Reset();
} // namespace PortWeather
