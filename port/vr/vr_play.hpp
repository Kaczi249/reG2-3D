// reG2-3D, PLAN-VR: what the headset's controllers do in the game: walking and turning, the hands and the arms, the
// steering wheel held in them, the car doors, the holsters, the magazines, blows and throws, and the comfort of the view.
// It reads the game's state and gives it the controls a pad would; the game's own rules stay as they are (PLAN-VR 1.1).
#pragma once

#include "xr_session.hpp"

class Ped;

namespace PortVRPlay
{
// The cabin the player drives in, in the level: where the steering wheel is this frame (AddRider in frame3d.cpp).
struct Cabin
{
    int mHost = -1;      // the car in the renderer's list
    bool mDriver = false;
    float mHub[3] = {};  // the wheel's middle
    float mAxis[3] = {}; // its column, towards the driver
    float mUp[3] = {};   // the wheel's top, in its plane
    float mLeft[3] = {}; // the car's left
    float mRadius = 0.0f;
    float mSeatSide = 1.0f; // 1 a seat on the car's left, -1 on its right
    float mTrigger[3] = {}; // the gunner's handle (the tank)
    bool mHasTrigger = false;
    // The handbrake's lever: its pin, the middle of its grip let go and pulled, and the turn between the two in radians
    // (0 in a vehicle without one).
    float mBrakePin[3] = {}, mBrakeGrip[3] = {}, mBrakePulled[3] = {};
    float mBrakeTurn = 0.0f;
};
// What a place is inside of (Scene::mSolid).
enum Solid
{
    kFree = 0,
    kLevel = 1, // a wall, the ground, a roof
    kThing = 2, // a car or a thing in the street
    kBody = 3,  // a pedestrian
};
// What frame3d.cpp knows of the player this frame.
struct Scene
{
    float mDt = 0.0f;
    bool mInCar = false;
    bool mBoarding = false;  // the game walks him into a car or out of it
    bool mSitting = false;   // that far that he climbs in
    bool mDown = false;      // he lies on the ground
    bool mWalking = false;
    bool mBlocked = false;   // the head is in a wall (last frame's)
    float mYaw = 0.0f;       // where the player's own space faces in the level
    float mAt[3] = {};       // the character's own place in the level
    bool (*mOnCar)(const float at[3]) = nullptr; // is this place at a car's door
    Solid (*mSolid)(const float at[3], float radius) = nullptr; // what a ball there touches (all in cells)
};

#if defined(REG2_VR)
// Before the frame's camera is made: the sticks' turn (radians to the left, for the view), the leash, the cut into a car.
float BeginFrame(const Scene& scene);
void SetCabin(const Cabin& cabin);
// After PortVR::HeadCamera, with the head in a wall: the room moves until it is out. True when it did, and the camera is
// to be made again.
bool HeadOut(const Scene& scene, float radius);
// After PortVR::HeadCamera: the hands, the wheel, the body. `pAim`, the frame's camera, is moved to where the gun points.
void PlaceHands(const Scene& scene, PortPass3D::Camera* pAim);
// Where the head looks against the player's own space (radians to the left), for the way the left stick walks and,
// in a vehicle, the way its roof gun turns; 0 without.
float WalkYaw();

// The controls, for compat/src/pad.cpp: the menus' buttons (SDL_GamepadButton) and sticks (SDL_GamepadAxis, -1..1), and in
// the game each control on its own (0 forward .. 19 aim).
bool Playing();
bool Used(); // something was pressed or pushed since the last call
bool Button(int button);
float Axis(int axis);
bool Control(int control);
// The pedals and the wheel, 0..1 each (the way is Control's 2 and 3). False on foot.
bool Drive(float* pForward, float* pBackward, float* pSteer);
void Rumble(float low, float high, int ms);
// A step's input word: the magazine lets the gun fire or not, a blow strikes, a hand at a holster draws.
unsigned int InputWord(unsigned int inputs);
// The player's own fists in the headset knock a pedestrian down and take no health (port/patches/Ped.cpp.patch).
bool OnlyKnocksDown(const Ped* pPed);
// The gun he carries, drawn or in the holster, for the weapon wheel's first piece; `current` without a headset.
int Carried(int current);
// What the panel over the right wrist tells of the gun (port/vr/vr_wrist.inl).
enum Hint
{
    kNoHint = 0,
    kHintBelt,    // no magazine in the gun: take one from the belt
    kHintInsert,  // it is in the hand: bring it to the gun
    kHintEject,   // the one in the gun is empty
    kHintWait,    // the change runs by itself
};
struct GunState
{
    int mWeapon = -1;    // in the hand or in the holster, -1 none
    bool mDrawn = false;
    bool mCounts = false; // it has a magazine: the four below
    bool mIn = false;
    int mRounds = 0, mSize = 0, mBelt = 0;
    Hint mHint = kNoHint;
};
GunState Gun();
// The view straight ahead is where the head looks now (the menu button held, and the menu's own CENTRE THE VIEW).
void Straighten();
// How long a wrist (0 the left one) is being looked at straight: 0 a glance, 1 a look that wants to know more.
float WristLook(int hand);
// The headset draws the wrists' HUD in place of the usual HUD's numbers.
bool WristHud();
// A movie or the credits are on: any button and either trigger ends them.
bool Skips();
#else
inline float BeginFrame(const Scene&) { return 0.0f; }
inline void SetCabin(const Cabin&) {}
inline bool HeadOut(const Scene&, float) { return false; }
inline void PlaceHands(const Scene&, PortPass3D::Camera*) {}
inline float WalkYaw() { return 0.0f; }
inline bool Playing() { return false; }
inline bool Used() { return false; }
inline bool Button(int) { return false; }
inline float Axis(int) { return 0.0f; }
inline bool Control(int) { return false; }
inline bool Drive(float*, float*, float*) { return false; }
inline void Rumble(float, float, int) {}
inline unsigned int InputWord(unsigned int inputs) { return inputs; }
inline bool OnlyKnocksDown(const Ped*) { return false; }
inline int Carried(int current) { return current; }
struct GunState
{
    bool mDrawn = false;
};
inline GunState Gun() { return GunState(); }
inline float WristLook(int) { return 0.0f; }
inline bool WristHud() { return false; }
inline bool Skips() { return false; }
#endif
} // namespace PortVRPlay
