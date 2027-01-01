// What a player does in a logic step besides the original's buttons, for a replay (test\replay.rep).
//
// The original's recording has the twelve buttons, and with them alone a game played with the port's controls cannot be
// played again: the walk's direction and pace, the pedals' and the stick's travel, the view's direction, the point under
// the crosshair and the weapon wheel's choice were in no file. They are kept here, one sample a step, in a second file
// beside the first (test\replay.step). The replay's header says that there is one (mFlags[31] = '3'), and the second file
// starts with a copy of that header, so the two cannot be mixed up. A replay without one plays as it always did.
//
// The sample is what the step reads, not what the devices sent: the same functions that ask the mouse, the pad and the
// drawn view give the recorded values while a replay's step runs (Playing, and PortFrame3D::EnterStep for the view).
// Solo games only. A headset's hands are not in it.
#pragma once

#include "types.hpp"

struct ReplayHeader;

namespace PortStepInput
{
// ReplayHeader::mFlags[31] of a replay with a second file
const char kFlag = '3';

// One step. Nothing but 32-bit words: the file has the words that changed since the step before.
struct Step
{
    u32 mWord; // the input word as Player::SetInputs gets it, with the wheel's, PUNCH's and the walk's changes
    u32 mExtras; // PortPlayExtras::kExtraInputs
    u32 mFlags; // the k... bits below
    s32 mWeapon; // Player::mCurrWeaponIdx before the step
    s32 mZoom, mCarZoom, mCarCamera; // the camera's options: its box decides where traffic appears
    f32 mMove[2], mAim[2]; // port_TwinStickInput
    f32 mMouse[2]; // port_MousePos, while the mouse aims or in the top-down view
    f32 mPedals[3]; // port_PadVehicleInput: forward, backward, steering
    f32 mProjection[6]; // PortView's
    // The 3D view (PortFrame3D::StepView)
    f32 mYaw, mPitch, mSlope, mReach;
    f32 mPoint[3], mPointZ, mPointYaw;
    f32 mLock[3], mFocus[2];
    s32 mLockPed;
    f32 mMuzzle[3]; // of the gun in his hands, from the body
};

enum Flag
{
    kView3D = 1 << 0, // PortFrame3D::TppActive
    kAiming = 1 << 1,
    kPoint = 1 << 2, // mPoint is one
    kFocus = 1 << 3,
    kMuzzle = 1 << 4,
    kMouse = 1 << 5, // the mouse aims, not the pad
    kMouseStill = 1 << 6,
    kLookFurther = 1 << 7,
    kPadMode = 1 << 8,
    kTouchAim = 1 << 9,
    kLoose = 1 << 10, // PortFrame3D::PairLoose; a replay from before turn 1187 has it nowhere, and its pairs fire as one
    // the options that change what the controls do
    kTwinStick = 1 << 16,
    kHybrid = 1 << 17,
    kAimCamera = 1 << 18,
    kMouseAim = 1 << 19,
    kShot3D = 1 << 20,
    kBulletMagnet = 1 << 21,
    kAimedShots = 1 << 22,
    kAnalogWalk = 1 << 23,
    kKeepBodies = 1 << 24,
};

// The recorder makes a new replay file: the second one with it, and what of this game is already known.
void StartFile(const ReplayHeader& header);
// The steps not written yet go to the file.
void Flush();
// A game that is played starts.
void StartLive();
// A replay starts: reads its second file. Without one, or with another replay's, it plays by the buttons alone.
void StartReplay(const ReplayHeader& header);

// The replay that plays has a second file.
bool Loaded();
// It has steps left from this one on.
bool More();
// The player goes on by himself from here: the steps played stay in the recording.
void TakeOver();

// Player::SetInputs: the step's word. Of a game that is played the step is kept, of a replay it is put in place.
u32 Word(u32 word);
// After the step: the devices and the view are the watcher's again.
void Leave();

// The recorded step while a replay with a second file plays, else null.
const Step* Playing();
// An option's recorded value while one plays, else <live>.
bool Option(Flag flag, bool live);
} // namespace PortStepInput
