// GORE extras (port of the idea of Grand-Theft-Auto-2-Recompiled's gta2_gameplay.c, gta2_bloodtracks.c and
// gta2_footprints.c, MIT, almost-drowned-rat, see docs-3d/PLAN-GTA2-RECOMPILED.md P1.2). Every part is a menu switch
// in the GORE group of the GRAPHICS page; nothing here touches the game's random numbers or its simulation state
// beyond the dead bodies a single player run keeps on screen:
//   KEEP BODIES   - a dead pedestrian stays while a player is near (24 blocks), 40 at most, and does not count
//                   against the game's pedestrian budget, so the street does not empty out;
//   BIGGER POOLS  - the share (percent) of the pools of blood that are drawn 1.6 x as wide, picked by where the pool
//                   lies (a pool is always big or always small);
//   LONGER BLOOD  - pools dry twice as slowly and stay as their last frame for 40 s (a stain);
//   FOOTPRINTS    - who walking through a pool leaves bloody prints (OFF, PLAYER, NPC, ALL), in blood_effects.cpp.
#pragma once

#include "types.hpp"

class Ped;
class Particle_4C;
class Sprite;

namespace PortGore
{
// Ped::PoolUpdate, right after the ped counters were added: 1 dummy, 2 emergency, 3 script-created when this corpse
// is kept (the caller then takes that count back), else 0.
s32 KeptPedCounter(Ped* pPed);
// Ped::StateMachineTick, at its entry: a kept body's off-screen counter is reset (the game would remove it).
void BeforePedState(Ped* pPed);
// Particle_4C::UpdateStaticAnim_state_39, at its entry (the pool's counter already went down by this tick):
// LONGER BLOOD gives every other tick back and then holds the pool at its last frame as the stain.
void PoolParticleTick(Particle_4C* pParticle);
// The 3D view's ground decal of a pool (port/3D/frame3d.cpp): 1, or the BIGGER POOLS scale for that pool.
f32 PoolDecalScale(const Sprite* pSprite);
// BIGGER POOLS in the top-down view (blood_effects.cpp): a pool at those Fix16 coordinates is one of the big ones.
bool IsBigPool(s32 x, s32 y);
// With the game (PortEffects::EndGame): the kept bodies are forgotten.
void Reset();

// REG2_3D_TESTGORE (port/3D/frame3d.cpp): the nearest living pedestrian is killed, / a pool of blood is spawned by
// the player, so a hidden run exercises a kept body and a pool without having to fight the street first.
void TestKillNearest();
void TestKillPlayer();
void TestSpawnPool();
} // namespace PortGore
