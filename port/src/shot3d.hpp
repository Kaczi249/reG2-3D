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
// (TppAimSlope) — and the game's own collision does the rest (the z slab of the body's or car's box, the wall region
// test at the bullet's z, the ground). The horizontal flight stays the game's own, untouched; a shot at the player's
// own level keeps mDz 0 and is the original's, bit for bit.
#pragma once

#include "types.hpp"

class Ped;
class Object;
class Sprite;

namespace PortShot3D
{
// Weapon::spawn_bullet, after SetMovementVector: true when the shot is flown by this module (the caller then leaves
// the aim assist's instant hit alone). TPP, the player on foot, 3D SHOTS on.
bool Register(Ped* pShooter, Object* pBullet);
// Once a logic step (winmain.cpp, PortRunGameFrame): every live shot's z.
void AfterStep();
// A shot of this module's: its z in cells and how much it climbs each step (0 for a level shot), for the tracer.
// False for every other sprite.
bool Flight(const Sprite* pSprite, f32* pZ, f32* pDz);
// A new game or a loaded save: the old level's shots are gone.
void Reset();
} // namespace PortShot3D
