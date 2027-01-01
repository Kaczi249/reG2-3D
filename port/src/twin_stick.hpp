// CONTROLS TWIN STICK, on foot: the left stick or the movement keys walk and the right stick or the mouse
// aims, both relative to the screen. The game's controls do the rest: mTurnSpeed turns the ped to the aim
// and mMoveDirection walks it, in a direction of its own (Walk).
#pragma once

#include "ang16.hpp"

class Camera;
class Car;
class Char;
class Fix16_Point;
class Object; // reG2-3D (turn 775): VerticalAssist's bullet type
class Ped;
class Player;
class Sprite;
struct STexture;
struct Vert;

namespace PortTwinStick
{
// At the end of Player::DoPedControlInputs.
void PedControls(Player* pPlayer, Ped* pPed);
// reG2-3D (turn 1045): how far the player's move is pushed in this step, 0..1: the left stick's travel past its dead
// zone; 1 with keys, buttons, or with the CLASSIC controls of the top-down view (their pace is in the input word:
// PortPlayExtras::StickWalk).
f32 MoveAmount();
// The player walks with the CLASSIC controls: on foot in a single player's game, not by the move above.
bool ClassicWalk();
// A level starts: nothing of the last one's walk and aim is left, or a replay would begin with another than its game did.
void Start();
// For a replay's sample (step_input.hpp): the mouse has not moved lately; the touch controls' stick aims.
bool MouseStill();
bool TouchAim();
// At the start of Char::UpdateWalking: true if this step walks along the move, the facing to end with in *pFacing.
bool Walk(Char* pChar, Ang16* pFacing);
// In Char::Update, after the velocity along the facing: the walk's velocity is along its own direction, as
// the original's backward walk gives it (the shots inherit it).
void WalkVelocity(Char* pChar);
// The ped's velocity the muzzle flash and the machine gun's bullet start ahead by, and a throw inherits. The original's
// walk is along the facing; the TWIN STICK player's adds only its part toward the facing, so a walk off it keeps them
// at the gun and the throw along the aim, and a walk toward it looks as the original's.
Fix16_Point ShotLead(const Char* pChar);
// reG2-3D (upstream issue #278): AIMED SHOTS is on and pPed is the player on foot who aims by mouse, stick or 3D view.
bool AimedShots(const Ped* pPed);
// The part of the shooter's speed his shot along angle takes on: all of it as in the original, or with AIMED SHOTS only
// what goes along the shot.
Fix16_Point ShotSpeed(const Ped* pPed, const Fix16_Point& speed, Ang16 angle);
// In Sprite::Draw, for a quad of the sprite (its world corners after it if count is 8): draws the player's walk off the
// facing, its steps shorter toward the side and turned to the move backpedalling. False if the quad is drawn as usual.
bool DrawLegs(const Sprite* pSprite, STexture* pTexture, u32 flags, const Vert* pVerts, s32 count);
// In Car::HandleUserInput, unless SPECIAL turns the roof gun: the player's fire truck, tank or gun jeep
// turns its roof gun toward the aim.
void AimTurret(Car* pCar);
// In Ped::ComputeAimAngle: true if the player's machine guns fire where he faces, without the original's
// lock on a ped in front or on a nearby shooter (Ped::ComputeAimAngle); the lock stays when aiming by touch.
// reG2-3D (docs-3d/UPSTREAM-3D.md)
bool FreeAim(const Ped* pPed);
// In Ped::ComputeAimAngle, the angle the bullets leave at: in the 3D view the camera's own direction (the reticle
// is the middle of the screen), with the mouse in the top-down view its aim, elsewhere the body's facing. The body
// still turns at the game's own rate — this is the shot, and a shot that waited for the turn landed behind the
// crosshair whenever the view was swung.
// reG2-3D (docs-3d/UPSTREAM-3D.md)
Ang16 FreeAimAngle(Ang16 facing);
// reG2-3D (docs-3d/UPSTREAM-3D.md): a shot's own direction (Weapon.cpp, Ped::ManageWeapon): the angle the bullet
// leaves at — the crosshair's for the player in the 3D view (on foot or at a car gun) and with the mouse on foot in
// the top-down view, the body's facing everywhere else. The body's rotation is what the original fires along, and it
// turns at the game's own speed.
Ang16 ShotAngle(const Ped* pPed, Ang16 bodyRotation);
// reG2-3D (PLAN-VR): how far the guns in a car's nose turn after the driver's look in a headset: 30 degrees (Ang16)
const s32 kFixedGunSwing = 120;
// In Ped::UpdateFacingAngle, a ped standing to shoot: its aim at the player walking on foot leads him, a part of the
// way his bullets need, as he can walk off his own aim to sidestep them.
void LeadAim(Ped* pShooter);
// reG2-3D (turn 775): the 3D view's vertical aim assist: a shot the player on foot fires while the aim assist has
// locked a body that does not stand on his own level (a ramp, a roof, a bridge) goes to that body — the game's bullets
// only travel on their shooter's level. Returns the body's sprite when the shot hit it (the caller takes the bullet out
// of the pool; the body's own hit handling is the damage). Used only when 3D SHOTS is off (port/src/shot3d.cpp).
Sprite* VerticalAssist(Ped* pShooter, Object* pBullet);
// reG2-3D (turn 806): the player on foot the port's controls move, nullptr otherwise (a recording, a network game,
// a car): the shooter 3D SHOTS flies the shot for.
Ped* OnFootPlayer();
// With the HUD.
void DrawReticle();
// reG2-3D (turn 1158): where the top-down view's reticle was last drawn, in screen pixels; false when none is shown.
bool ReticleAt(f32* pX, f32* pY);
// reG2-3D (turn 1095): the 3D view's reticle is on the screen without AIM held: on foot with the touch controls.
bool RestingReticle();
// AIM CAMERA: after Camera::ApplyPanOffset in Camera::UpdateFollowPedCamera, the target moved along the aim.
void AimCamera(Camera* pCamera, Ped* pPed, Fix16& x, Fix16& y);
// With the game: the split frames' textures use its palettes, which it frees (TextureCache::FreePals).
void FreeSplits();
} // namespace PortTwinStick
