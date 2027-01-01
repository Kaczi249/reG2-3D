// PHOTO MODE (turn 1190): the game stands still, the HUD is gone and a camera flies freely round the player, to take
// pictures. It is a page of the pause menu as far as the game is concerned: PortPauseMenu::IsOpen() stays true, which
// keeps every key and button away from the game. The PHOTO MODE line of the pause menu opens it, F8 at once.
//
// The camera belongs to this file; the 3D view (port/3D/frame3d.cpp) asks for it every frame (Camera) and draws the
// whole body of the player from outside, whatever view he plays in. Coordinates are the map's: cells, z up.
#pragma once

#include "types.hpp"
#include <stddef.h>

namespace PortPhoto
{
struct Pose
{
    f32 mX, mY, mZ;
    f32 mYaw, mPitch, mRoll;
    f32 mTanHalfFov;
};
// Whether a place is inside a wall: the 3D view's own test.
typedef bool (*Blocked)(f32 x, f32 y, f32 z);

// There is a 3D view to take pictures of: not in the headset, not in a replay and not in a network
// game, which cannot stand still.
bool Offered();
bool Active();
// Opens it; the caller has paused the game.
void Open();
// Ends it: the game's own view is back with the next frame.
void Leave();
// A key pressed meanwhile (DIK code; the pad's buttons come as the menus' keys). False: back to the game.
bool Key(s32 dik);

// The 3D view, once a frame: `from` is where the camera starts, read on the first frame only, and the player is at
// (x, y, z), which it does not fly far from.
bool WantsStart();
Pose Camera(const Pose& from, f32 x, f32 y, f32 z, f32 dt, Blocked pBlocked);
// The view turned by the mouse or a finger, in radians.
void Look(f32 yaw, f32 pitch);
// The hour the picture is lit for, below 0 while it is the game's own.
f32 Hour();

// In the HUD's place: the keys and what became of the last picture. Nothing at all in the frames of the picture.
void Draw();
// This frame is for the picture: no button over it either.
bool Taking();
// The frame that is to be saved is complete; its pixels, RGBA from the top row down (the 3D pass, as the frame ends).
bool WantsPixels();
void Save(const u8* pPixels, s32 width, s32 height);
} // namespace PortPhoto
