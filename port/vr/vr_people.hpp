// reG2-3D, PLAN-VR (turn 1119): the player's hands, gun and eyes against the people in the street. A blow strikes whom the
// fist meets, a hand laid on somebody pushes him aside, a gun held at him makes him raise his hands, a wave is waved back,
// and who is looked at looks back. Only with a headset, in a single player's game and not in a replay; what comes of it goes
// through the game's own states (its punch, its shove, its waiting and fleeing), so nothing is done to a body that the game
// does not know how to go on from.
#pragma once

#include "vr_play.hpp"

namespace PortVRPeople
{
#if defined(REG2_VR)
// What the hands do this frame, in the level's own measure (cells, cells a second).
struct Hand
{
    bool mOn = false;
    bool mOpen = false;    // nothing in it and not squeezed
    float mAt[3] = {};     // where it is drawn
    float mSpeed[3] = {};
    float mPress[3] = {};  // how far the player's own hand is past the place where a body stopped it
    bool mTouches = false; // it is at a body
    bool mWaves = false;
};
struct Frame
{
    Hand mHand[2];
    float mEye[3] = {}, mLook[3] = {}; // the head and where it looks
    bool mGun[2] = {};                 // a gun that shoots is in this hand
    float mGunAt[2][3] = {}, mGunWay[2][3] = {};
};
void Look(const PortVRPlay::Scene& scene, const Frame& frame);
// A hand strikes now, at this speed (cells a second).
void Strike(const PortVRPlay::Scene& scene, const float at[3], const float speed[3]);
// Once a step of the game, before it moves the people. `may`: the player is on his feet and in control.
void Step(Ped* pPlayer, bool may);
void Reset();
#endif
} // namespace PortVRPeople
