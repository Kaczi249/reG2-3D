// WEATHER: fog made of the game's own cloud sprites (port of the idea of Grand-Theft-Auto-2-Recompiled's
// gta2_weather.c and gta2_fog.c, MIT, almost-drowned-rat, see docs-3d/PLAN-GTA2-RECOMPILED.md P1.5).
//
// The fog's density is a number, 0 none, 1 LIGHT .. 3 THICK, that wanders towards a target: WEATHER MODE ALWAYS keeps
// it around FOG STRENGTH, RANDOM lets it form and lift by itself (most at night, sometimes as a bank rolling in) and
// NIGHT has it at night and sunrise, clear by day. It runs on the world's clock (PortFrameLoop::WorldSeconds, so the
// pause menu holds it) and uses its own random numbers: a network game's lockstep is untouched.
//
// The pictures are the style's own cloud and dust sprites (code_obj2 frames 438..445, 319..320, 410..411): big
// patches at a few heights between the street and the camera, drifting with the wind and fading in and out, and a
// thin veil over the whole picture. Top-down those are quads in the game's own projection; in the 3D view they are
// the renderer's soft billboards around the camera, and the 3D pass's own fog (uFogDensity) follows the density.
#pragma once

#include "types.hpp"

namespace PortWeather
{
// A level starts: the weather begins afresh.
void Start();
// The fog's density at this moment (0 none, 1 LIGHT .. 3 THICK); advances the weather to the world's time now.
// REG2_3D_FOG=<0..3> fixes it for a measurement.
f32 Density();
// The top-down view, once per frame after the game's sprites (MapRenderer::Draw): the veil and the wisps over the
// map, in the game's own top-down projection. Nothing in the 3D view or with WEATHER off.
void DrawTopDown();
// The 3D view, once per frame with the camera (Source/3D/frame3d.cpp): the wisps as soft billboards around the
// view, and the 3D pass's fog set from the weather (unless REG2_3D_WEATHER fixes the sky itself).
void Add3D(const f32* pEye, const f32* pFwd, const f32* pFocus);
// With the game's end (PortEffects::EndGame): the wisps are forgotten.
void Reset();
} // namespace PortWeather
