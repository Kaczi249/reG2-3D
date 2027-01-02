// reG2-3D, PLAN-VR: what the headset's controllers do in the game: walking and turning, the hands and the arms, the
// steering wheel held in them, the car doors, the holsters, the magazines, blows and throws, and the comfort of the view.
// It reads the game's state and gives it the controls a pad would; the game's own rules stay as they are (PLAN-VR 1.1).
#pragma once

#include "xr_session.hpp"

class Car;
class Object;
class Ped;
namespace PortPedPhysics
{
struct Motion;
}

namespace PortVRPlay
{
// A lever in the cabin: its pin, the middle of its grip let go and pulled, and the turn between the two in radians (0: there is none).
struct Lever
{
    float mPin[3] = {}, mGrip[3] = {}, mPulled[3] = {};
    float mTurn = 0.0f;
};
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
    Lever mBrake; // the handbrake
    // The tank's room, which turns with its turret: the lever that fires, the middle of the breech's mouth (the gun points ahead),
    // and the two ends of the rack of shells.
    bool mGunRoom = false;
    Lever mFire;
    float mBreech[3] = {}, mShells[2][3] = {};
    float mCar[3] = {}; // the car's own place
    // What the hands touch in there, null in a vehicle without a cabin: the model's own measure (x the car's left, y up, z to
    // the back) with its up and its back in the level, its scale, and a place before the seat that is free in it.
    const PortVR::Cage* mCage = nullptr;
    float mTop[3] = {}, mBack[3] = {};
    float mScale = 1.0f;
    float mFree[3] = {};
};
// What a place is inside of (Scene::mSolid).
enum Solid
{
    kFree = 0,
    kLevel = 1, // a wall, the ground, a roof
    kThing = 2, // a car or a thing in the street
    kBody = 3,  // a pedestrian
};
// Where the headset sees the game from (VR VIEW). From outside there are no hands in the street: every control is a button
// or a stick, and the game's own animations are the player's body.
enum View
{
    kViewEyes = 0,
    kViewBehind = 1,
    kViewAbove = 2,
};
// What frame3d.cpp knows of the player this frame.
struct Scene
{
    float mDt = 0.0f;
    int mView = kViewEyes;
    bool mInCar = false;
    bool mGunRoom = false;   // in the tank: the right stick turns the turret, and the room with it
    bool mBoarding = false;  // the game walks him into a car or out of it
    bool mSitting = false;   // that far that he climbs in
    bool mDown = false;      // he lies on the ground
    bool mWalking = false;
    bool mBlocked = false;   // the head is in a wall (last frame's)
    int mAway = 0;           // the eyes are out of his body: 1 he is wasted, 2 busted
    float mYaw = 0.0f;       // where the player's own space faces in the level
    float mAt[3] = {};       // the character's own place in the level
    bool (*mOnCar)(const float at[3]) = nullptr; // is this place at a car's door
    Solid (*mSolid)(const float at[3], float radius) = nullptr; // what a ball there touches (all in cells)
    // The people on their feet (vr_people.cpp): the one a ball touches; the nearest one within `reach` that a line goes by
    // no further than `wide` from, with no wall before him; and all within `reach` ahead, of whom the count comes back.
    Ped* (*mBodyAt)(const float at[3], float radius) = nullptr;
    Ped* (*mBodyOnRay)(const float from[3], const float way[3], float reach, float wide) = nullptr;
    int (*mBodies)(const float from[3], const float way[3], float reach, Ped** ppOut, int most) = nullptr;
};

// The receiver of a phone booth (obj_400 and obj_401, tools/models/propsmith/street.py) in the booth's own space, the
// level's axes: the middle of its handle on the hook, and where its cord comes out of the box.
const float kReceiver[3] = {0.076f, 0.1238f, 0.275f};
const float kCordFrom[3] = {0.080f, 0.1238f, 0.223f};

#if defined(REG2_VR)
// Before the frame's camera is made: the sticks' turn (radians to the left, for the view), the leash, the cut into a car.
float BeginFrame(const Scene& scene);
void SetCabin(const Cabin& cabin);
// After PortVR::HeadCamera, with the head in a wall: the room moves until it is out. True when it did, and the camera is
// to be made again.
bool HeadOut(const Scene& scene, float radius);
// After PortVR::HeadCamera: the hands, the wheel, the body. `pAim`, the frame's camera, is moved to where the gun points.
// True with a pistol in each hand that fires on its own: `pLeft` is then where the left one points.
bool PlaceHands(const Scene& scene, PortPass3D::Camera* pAim, PortPass3D::Camera* pLeft);
// Where the head looks against the player's own space (radians to the left), for the way the left stick walks and,
// in a vehicle, the way its roof gun turns; 0 without.
float WalkYaw();
// Seen from above the right stick points where to aim: x to the right, y up the map. False while it is let go; then
// `out` is the way the left stick walks, or 0, 0.
bool AimStick(float out[2]);

// The controls, for compat/src/pad.cpp: the menus' buttons (SDL_GamepadButton) and sticks (SDL_GamepadAxis, -1..1), and in
// the game each control on its own (0 forward .. 19 aim).
bool Playing();
bool Used(); // something was pressed or pushed since the last call
bool Button(int button);
float Axis(int axis);
bool Control(int control);
// The pedals and the wheel, 0..1 each (the way is Control's 2 and 3). False on foot.
bool Drive(float* pForward, float* pBackward, float* pSteer);
// The player's hands on the wheel steer this car now: the ORIGINAL handling keeps its smallest turns (CarPhysics.cpp.patch).
bool SteersFinely(const Car* pCar);
// reG2-3D (turn 1181): the player drives by the steering wheel in the hands: such a car always has the MODERN handling
// (PortPlayExtras::LiveInputs). Until the stick steers it, or the player gets out.
bool WheelDrives();

// The whole quarters of a degree in an angle of `raw` 1/16384 radians, with what was left over the last time. One count for
// each `of`: 0 the turn of the car, 1 its front wheels, 2 its rear ones.
int WholeTurn(int of, int raw);
// What is left of the car's own turn after the last step, in quarters of a degree (-1..1); 0 without the wheel in his hands.
float TurnLeft();
void Rumble(float low, float high, int ms);
// A step's input word: the magazine lets the gun fire or not, a blow strikes, a hand at a holster draws.
unsigned int InputWord(unsigned int inputs);
// The pair of pistols, a trigger to each hand (Weapon::dual_pistol, port/patches/Weapon.cpp.patch): this ped's guns fire on
// their own in this step; whether that hand's (0 the left one) does, which also begins its shot; and its end, with the
// steps till the next one. GunFired is true when the shot takes a round: one of the game's is a shot of each gun.
bool TwoGuns(const Ped* pPed);
bool GunFires(int hand);
bool GunFired(int wait);
// The hand whose shot is being made just now, -1 for none or a shot of the usual kind.
int FiringHand();
// The hand of the oldest shot whose flash has not been drawn yet, -1 for none.
int TakeFlash();
// What his hand throws (port/patches/Weapon.cpp.patch): the place it leaves the hand, false when the game is to place it
// itself; and, once it is made, how it flies.
bool ThrowFrom(const Ped* pPed, float at[3]);
void ThrowAs(const Ped* pPed, Object* pThing);
// The phones (turn 1156): a hand takes the receiver off its hook, and at the ear it answers. frame3d.cpp tells where each
// phone it draws has its hook, and asks whether the player holds that one's receiver and where the lower end of it is.
void NotePhone(int id, const float hook[3], bool ringing);
bool ReceiverHeld(int id, float mouth[3]);
// He has hands to answer with: to walk into the booth does not do it (port/patches/char.cpp.patch).
bool AnswersByHand(const Ped* pPed);
// The smoke and the glow of his cigarette, among the frame's effects.
void DrawSmoke(float dt);
// A level starts (PortFrame3D::ResetLevel): what was thrown in the last one is forgotten.
void ResetLevel();
// The player's own fists in the headset knock a pedestrian down and take no health (port/patches/Ped.cpp.patch).
bool OnlyKnocksDown(const Ped* pPed);
// Whom the player's punch meets (port/patches/Ped.cpp.patch): a blow of the hand strikes the one the fist gets to, or
// nobody; any other punch the nearest one, as ever. And whether it came from behind him.
Ped* Struck(const Ped* pBy, Ped* pNearest);
bool StruckFromBehind(const Ped* pPed);
// What passes between the player and somebody in the street shows on that one (vr_people.cpp): he looks at the player, he
// raises his hands, waves, and falls the way he was struck.
bool Regards(const Ped* pPed);
void PoseOf(const Ped* pPed, PortPedPhysics::Motion* pMotion);
// The gun he carries, drawn or in the holster, for the weapon wheel's first piece; `current` without a headset.
int Carried(int current);
// What the panel over the right wrist tells of the gun (port/vr/vr_wrist.inl).
enum Hint
{
    kNoHint = 0,
    kHintBelt,    // no magazine in the gun: take one from the belt
    kHintBoth,    // the pair of pistols: both down to the belt
    kHintInsert,  // it is in the hand: bring it to the gun
    kHintEject,   // the one in the gun is empty
    kHintWait,    // the change runs by itself
    kHintThrow,   // how a grenade is thrown
    kHintShell,   // the tank's gun is empty: take a shell from the rack
    kHintBreech,  // it is in the hand: bring it to the breech
};
struct GunState
{
    int mWeapon = -1;    // in the hand or in the holster, -1 none
    bool mDrawn = false;
    bool mCounts = false; // it has a magazine: the four below
    bool mIn = false;
    int mRounds = 0, mSize = 0, mBelt = 0;
    Hint mHint = kNoHint;
    bool mLearnt = false; // he has thrown by hand before: the hint stays on the wrist
};
GunState Gun();
// The view straight ahead is where the head looks now (the menu button held, and the menu's own CENTRE THE VIEW).
void Straighten();
// How long a wrist (0 the left one) is being looked at straight: 0 a glance, 1 a look that wants to know more.
float WristLook(int hand);
// The left wrist is what the eyes are on, not something they pass over.
bool ReadsWatch();
// The headset draws the wrists' HUD in place of the usual HUD's numbers.
bool WristHud();
// Where the hand or the stick points in the open weapon wheel, -1..1 from its middle, y down. False near the middle.
bool PiePointer(float out[2]);
// A movie or the credits are on: any button and either trigger ends them.
bool Skips();
#else
inline void NotePhone(int, const float*, bool) {}
inline bool ReceiverHeld(int, float*) { return false; }
inline bool AnswersByHand(const Ped*) { return false; }
inline void DrawSmoke(float) {}
inline float BeginFrame(const Scene&) { return 0.0f; }
inline void SetCabin(const Cabin&) {}
inline bool HeadOut(const Scene&, float) { return false; }
inline bool PlaceHands(const Scene&, PortPass3D::Camera*, PortPass3D::Camera*) { return false; }
inline bool TwoGuns(const Ped*) { return false; }
inline bool GunFires(int) { return false; }
inline bool GunFired(int) { return false; }
inline int FiringHand() { return -1; }
inline int TakeFlash() { return -1; }
inline float WalkYaw() { return 0.0f; }
inline bool AimStick(float*) { return false; }
inline bool Playing() { return false; }
inline bool Used() { return false; }
inline bool Button(int) { return false; }
inline float Axis(int) { return 0.0f; }
inline bool Control(int) { return false; }
inline bool Drive(float*, float*, float*) { return false; }
inline bool SteersFinely(const Car*) { return false; }
inline bool WheelDrives() { return false; }
inline int WholeTurn(int, int raw) { return raw / 71; }
inline float TurnLeft() { return 0.0f; }
inline void Rumble(float, float, int) {}
inline unsigned int InputWord(unsigned int inputs) { return inputs; }
inline bool OnlyKnocksDown(const Ped*) { return false; }
inline Ped* Struck(const Ped*, Ped* pNearest) { return pNearest; }
inline bool StruckFromBehind(const Ped*) { return false; }
inline bool Regards(const Ped*) { return false; }
inline void PoseOf(const Ped*, PortPedPhysics::Motion*) {}
inline bool ThrowFrom(const Ped*, float*) { return false; }
inline void ThrowAs(const Ped*, Object*) {}
inline void ResetLevel() {}
inline int Carried(int current) { return current; }
struct GunState
{
    bool mDrawn = false;
};
inline GunState Gun() { return GunState(); }
inline float WristLook(int) { return 0.0f; }
inline bool WristHud() { return false; }
inline bool PiePointer(float*) { return false; }
inline bool Skips() { return false; }
#endif
} // namespace PortVRPlay
