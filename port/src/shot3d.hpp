// reG2-3D (turn 806): 3D SHOTS — the player's own shots in the behind-the-back view fly in z too.
//
// GTA2's bullets move on the level they were fired from: Weapon::spawn_bullet starts one at the shooter's feet z
// (mpPed->get_cam_z()) and SetMovementVector gives it a horizontal polar vector only, and the bullet definitions have
// mUses3dMovement == 0, so Object::UpdatePhysicsAndMovement takes IntegrateHorizontalMovementAndCollisions, which never
// reads mZSpeed. The bullet's collision shape is zero depth and a ped's box is gDummyZ (0.25) tall at its feet, so a
// shot could only touch a body standing on the shooter's own floor.
//
// This module takes the player's shots on foot in the TPP view over: each logic step it sets the bullet's sprite z
// along the line to its target's feet — the aim assist's locked body, else the point under the crosshair
// (TppAimPoint) — and the game's own collision does the rest (the z slab of the body's or car's box, the wall region
// test at the bullet's z, the ground). The z is the spawn's plus the slope over the horizontal distance actually
// flown, so the bullet stays on that straight line as the game's friction slows it down.
//
// Turn 1068: the heading is this module's as well. Every shot goes from its own spawn point to the one point the
// crosshair is on (PortFrame3D::TppShotAim), without the shooter's own movement and for both guns of a pair while he aims; a shotgun
// keeps its spread about that line, and so does a pair fired without aiming (turn 1187). A shot aimed at the ground ends there (EndOnGround). The picture of all this runs from
// the muzzle of the gun model to the same point (frame3d.cpp, ShotFromBarrel).
//
// reG2-3D (turn 831): BULLET MAGNET — with that setting on, a shot fired at the aim assist's locked body is steered in
// flight onto it: each logic step the heading turns towards the point the body will be at (3.5 degrees a step) and the
// flight is kept alive for as long as that takes. The original's bullet flies 0.2 of a cell a step and its definition
// timer removes it after 25 steps (5 cells), while the aim assist locks a body up to 10 cells away, so a shot at a
// moving body either landed behind it or faded before it got there. Only the player's own bullets on foot (the
// pistol's 265 and the machine gun's 254), only with a body locked at the shot, and the game's own collision still
// decides what is hit.
#pragma once

#include "fix16.hpp"
#include "types.hpp"

class Ped;
class Object;
class Sprite;

namespace PortShot3D
{
// Weapon::spawn_bullet, after SetMovementVector: true when the shot's z flight is this module's (the caller then
// leaves the aim assist's instant hit alone). TPP, the player on foot, 3D SHOTS on. A shot that only the magnet
// follows (3D SHOTS off, BULLET MAGNET on) is recorded here too and answers false: the instant hit of VerticalAssist
// stays as it was.
bool Register(Ped* pShooter, Object* pBullet);
// Once a logic step (winmain.cpp, PortRunGameFrame): every live shot's z, and the magnet's turn onto its body.
void AfterStep();
// A shot of this module's: its z in cells, how much it climbs for each cell it travels (0 for a level shot), and
// how far its card and tracer are drawn above the bullet (0 on a free-aimed 3D shot, the chest's height on a locked
// body, the gun-height 0.30 on a flat shot), for the tracer. False for every other sprite.
bool Flight(const Sprite* pSprite, f32* pZ, f32* pDz, f32* pLift = nullptr);
// Turn 1068: where that shot left and how far off its aimed point is, in cells: its picture runs from the gun's muzzle to
// that point (frame3d.cpp's ShotFromBarrel). False for every other sprite.
// `down`: it is aimed at the ground and ends at the point.
bool Line(const Sprite* pSprite, f32 from[3], f32* pReach, bool* pDown);
// The hand of the player's that fired it, where each hand has its own gun (PortVRPlay::TwoGuns): 0 the left one, 1 the
// right one, -1 for every other shot.
s32 Hand(const Sprite* pSprite);
// The way of one of the player's own flames, asked once as it leaves the gun (Particle_4C.cpp.patch): towards the point the
// crosshair is on, up and down as well. pRun: the part of its step that goes along the map; pClimb: what it climbs in a step;
// pPicture: how much its picture climbs for each cell along the map, from the muzzle. False: it stays level.
bool FlameWay(Ped* pShooter, const Sprite* pFlame, Fix16* pRun, Fix16* pClimb, Fix16* pPicture);
// The z of a flame that has come down to the ground there: it runs on along it.
Fix16 FlameFloor(Fix16 x, Fix16 y, Fix16 from, Fix16 to);
// A new game or a loaded save: the old level's shots are gone.
void Reset();
} // namespace PortShot3D
