// The effects of the eye views as particles (turn 1167): fire, smoke, blasts, the flamethrower's and the water cannon's
// jets, splashes and blood. One pool on the CPU, stepped on the world's clock (a paused game holds it still), one sorted
// draw call a view, one picture (port/resources/particles.png, tools/effects/make_particles.py).
//
// The game's own sprites are what the classic view and the top-down 3D view show, and the eye views too with
// PARTICLE EFFECTS off (PortSettings::ParticleEffects).
#pragma once

#include "pass3d.hpp"
#include <vector>

namespace PortParticles3D
{
// An eye view is drawn and PARTICLE EFFECTS is on: the callers send their effects here instead of the game's sprites.
bool On();

// Once a frame, before anything is emitted.
void BeginFrame();
void Reset();

// A burst: the flash, the ball of fire that cools to smoke, sparks, burning lumps and dust. `dust` off: the ground ring
// of the MUSHROOM cloud takes its place.
void Blast(float x, float y, float z, float power, bool dust);

// A fire that burns this frame, called every frame it does. spread: half its width in cells, level 0..1.
struct Fire
{
    const void* mKey;
    float mX, mY, mZ;
    float mSpread, mLevel;
    float mMoved;  // cells it went since the last frame: what it lays behind it
    bool mFlames;  // off: only smoulders
    bool mSmoke;
    bool mEmbers;
};
void Burn(const Fire& fire);

// A jet that leaves its nozzle this frame, called every frame it does. With `pMuzzleOf` (a ped's sprite) it starts at the
// mouth of the gun as that body is drawn this frame. pAim: the point it is to pass through, or null for `dir`.
enum JetKind
{
    kFlameJet,
    kWaterJet
};
void Jet(JetKind kind, const void* pKey, const void* pMuzzleOf, const float at[3], const float dir[3], const float* pAim);

// Water thrown up where a jet strikes, for every frame of one of the game's splashes; t its age 0..1.
void Splash(float x, float y, float z);
// One of the drops the game throws off a ped that is hit. `first`: the frame it is thrown.
void Blood(float x, float y, float z, float vx, float vy, bool first);

// Turn 1168. A shot's flash, for every frame of it: age 0..1, `first` in the frame it is fired. At the mouth of the gun of the
// body `pMuzzleOf` as it is drawn this frame (the left one of a pair with `left`), else at `at`. power 1 a pistol.
void Muzzle(const void* pMuzzleOf, bool left, const float at[3], const float dir[3], float age, bool first, float power);
// A bullet in the air this frame: its head, its way (a unit vector) and how much of a streak is behind it, in cells.
void Tracer(const float at[3], const float dir[3], float length, float width);
// Where a bullet ended: on the wall or the street within `reach` cells along its way, or, with `metal`, right at `at`. False
// when nothing is there: it was spent in the air.
bool Impact(const float at[3], const float dir[3], float reach, bool metal, float power);
// One spark that flies off scraped metal.
void Scrape(float x, float y, float z, float vx, float vy);

// A lump of gas for this frame alone, for the callers that move their own: age 0..1 gives its shape, heat 1 glows,
// 0 is smoke of that colour.
void Lump(float x, float y, float z, float size, float angle, float age, float heat, const float colour[3], float alpha);

struct Vertex
{
    float mAt[3];
    float mUv[2];
    unsigned int mTint;
    unsigned int mFire;
};
// The view's quads (six corners each), the farthest first, added at the end of the list.
void Build(const PortPass3D::Camera& camera, std::vector<Vertex>* pOut);
// The picture; null when it cannot be read.
const unsigned int* Atlas(int* pWidth, int* pHeight);
} // namespace PortParticles3D
