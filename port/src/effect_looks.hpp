// What fire and water are made of (turn 1021): each function turns one moment of an effect into a few quads of the
// shared particle layer (particles.hpp), the same in every view. They keep no state: a particle looks the same way at
// the same age because its details come from its seed.
//
// The game's own particles call these from port/3D/frame3d.cpp (EmitParticleLook), the port's fires and blasts from
// fire_smoke.cpp and blastextras.cpp.
#pragma once

#include "Function.hpp"

namespace PortEffectLooks
{
u32 SeedOf(const void* pWhat); // for a particle known by its address

// A blast's ball of fire, `size` cells across, t from 0 (the flash) to 1 (rags of soot).
void Fireball(f32 x, f32 y, f32 z, f32 size, f32 t, u32 seed);
// One tongue of flame with its foot at z, t its age 0..1. layer: Quad::mLayer.
void Tongue(f32 x, f32 y, f32 z, f32 height, f32 t, f32 alpha, u32 seed, s32 layer = 0);
// A standing fire: tongues over a patch of radius `spread`, level 0..1 its strength, seconds a running clock.
void Flames(f32 x, f32 y, f32 z, f32 spread, f32 level, f64 seconds, u32 seed, s32 layer = 0);
// One length of a flamethrower's stream, flying along dir (a unit vector), t its age 0..1.
void FlameJet(f32 x, f32 y, f32 z, const f32 dir[3], f32 t, u32 seed);
// One length of a water cannon's jet, and where it comes down (ground, the road's height).
void WaterJet(f32 x, f32 y, f32 z, const f32 dir[3], f32 ground, f32 t, u32 seed);
// One of the six parts of a splash at z, its rings on the road under it (`ground`).
void Splash(f32 x, f32 y, f32 z, f32 ground, f32 t, u32 seed);
// What a blast throws out: the pressure ring, dust along the ground and burning splinters. age in seconds.
void BlastWave(f32 x, f32 y, f32 z, f32 power, f32 age, bool dust, u32 seed);
const f32 kBlastWaveLife = 1.6f;
// The front of its shock wave: how far out it is, `age` seconds after the blast, until it is spent.
const f32 kShockLife = 0.70f;
f32 ShockRadius(f32 power, f32 age);
} // namespace PortEffectLooks
