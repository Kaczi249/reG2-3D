// reG2-3D, PLAN-VR: the rules of the VR controls with nothing of the game or of OpenXR in them, so that a unit test
// (port/tests/test_vr.cpp) covers them: the steering wheel held in the hands, the magazine, the holsters on the body,
// a blow struck with the fist, the turn with the stick, the fingers and the way the body follows the head.
//
// Tracking space, as OpenXR has it: metres, +x right, +y up, -z ahead. An angle about the up axis is positive to the left.
#pragma once

#include <vector>

namespace PortVR
{
struct Vec
{
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
struct Quat
{
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};
struct Pose
{
    Vec mAt;
    Quat mTurn;
};

Vec Add(const Vec& a, const Vec& b);
Vec Sub(const Vec& a, const Vec& b);
Vec Scale(const Vec& a, float k);
float Dot(const Vec& a, const Vec& b);
Vec CrossOf(const Vec& a, const Vec& b);
float Length(const Vec& a);
Vec Unit(const Vec& a);
Quat Mul(const Quat& a, const Quat& b);
Quat Inverse(const Quat& q);
Vec Turn(const Quat& q, const Vec& v);
Quat YawTurn(float yaw);
// The heading of a turn: where its -z points, levelled. A look straight up or down takes the way of its top.
float YawOf(const Quat& q);
float WrapAngle(float a);
// `pose`, given in the space `origin` is given in, as seen from `origin`; and back.
Pose Relative(const Pose& origin, const Pose& pose);
Pose Absolute(const Pose& origin, const Pose& pose);
// The turn whose -z is `ahead` and whose +y is as near to `up` as it gets.
Quat Facing(const Vec& ahead, const Vec& up);

// What a finger does: -1 closed to a fist, 0 round a grip, 1 open (FingerPose of models3d_draw.cpp).
// 0 index, 1 middle, 2 ring, 3 little, 4 thumb.
struct Fingers
{
    float mOpen[5] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
};
struct HandInput
{
    float mTrigger = 0.0f, mSqueeze = 0.0f;
    bool mTriggerTouch = false, mThumbTouch = false;
};
// `holding`: a gun or the wheel is in the hand, so the fingers stay round it whatever the squeeze says.
Fingers FingersFor(const HandInput& input, bool holding);
void EaseFingers(Fingers* pNow, const Fingers& to, float dt);

// The steering wheel, turned by the hands that hold its rim. The hand's place in the wheel's own plane goes in: x to
// the driver's right, y up, both from the hub, and z off the plane towards him, in metres.
class SteeringWheel
{
public:
    static constexpr float kReach = 0.11f;  // how far from the rim a hand still takes it
    static constexpr float kDrop = 0.30f;   // and how far it may stray before it loses it

    void Reset();
    // How far it turns from the middle to the stop, in radians. It stays with the wheel over Reset.
    void SetLock(float lock) { mLock = lock; }
    float Lock() const { return mLock; }
    // `hold` whether the hand is squeezed. True when a hand took the rim just now (for a tick in the controller).
    bool Update(const Vec hand[2], const bool hold[2], float radius, float dt);
    bool Held(int hand) const { return mHeld[hand != 0]; }
    bool AnyHeld() const { return mHeld[0] || mHeld[1]; }
    // To the driver's right positive.
    float Angle() const { return mAngle; }
    float Steer() const { return mAngle / mLock; }
    // Where on the rim the hand holds it now: 0 at the driver's right, a quarter turn at the top.
    float RimAngle(int hand) const { return mGrip[hand != 0] - mAngle; }

private:
    bool mHeld[2] = {false, false}, mSqueezed[2] = {false, false};
    float mLast[2] = {0.0f, 0.0f};  // the hand's own angle in the plane, a step ago
    float mGrip[2] = {0.0f, 0.0f};  // the place on the rim it holds, as if the wheel stood straight
    float mAngle = 0.0f;
    float mLock = 2.36f;
};

// What the front wheels get of the steering wheel's turn. A hand in the air is never still and has no spring to lean on: the
// middle has some play (WHEEL DEAD ZONE), a slow hand is smoothed more than a quick one, and the faster the car the gentler the first
// half of the wheel's way. The whole turn is there at the stop at any speed.
class SteerFeel
{
public:
    // `angle` of the wheel, its `lock` and the `play` about its middle that steers nothing, in radians; `fast` 0 standing .. 1 at
    // full speed; `calm` 1, or less for a car that answers more sharply than others; `light` 1 for one whose tyres hold on to a small
    // turn of the wheel and then let go of it at once (the Schmidt), else 0. The result is -1..1.
    float Update(float angle, float lock, float fast, float dt, float play, float calm = 1.0f, float light = 0.0f);
    void Reset() { *this = SteerFeel(); }
    float Now() const { return mNow; }

private:
    float mNow = 0.0f;
    float mSlow = 0.0f; // the hand's own speed, smoothed: shares of the wheel's way a second
    float mWas = 0.0f;
};

// The handbrake's lever, pulled by the hand that holds its grip. The hand's place goes in seen from the lever's pin, in
// metres: x along the lever as it lies let go, y the way it is pulled, z across the car.
class BrakeLever
{
public:
    static constexpr float kReach = 0.12f; // how far from the grip a hand still takes it
    static constexpr float kDrop = 0.35f;  // and how far it may stray before it loses it
    static constexpr int kNotches = 6;     // the ratchet's clicks on the way up

    void Reset();
    // `squeeze` a hand closed just now, `hold` it is closed; `length` from the pin to the grip, `turn` the lever's whole way in
    // radians. True when a hand took the grip just now.
    bool Update(const Vec hand[2], const bool squeeze[2], const bool hold[2], float length, float turn, float dt);
    int Hand() const { return mHand; }      // the hand that holds it, -1 none
    float Pulled() const { return mPulled; } // 0 let go .. 1
    bool On() const { return mOn; }          // pulled far enough to brake
    int Notch() const { return static_cast<int>(mPulled * kNotches); }

private:
    int mHand = -1;
    float mPulled = 0.0f, mOff = 0.0f; // mOff: the hand's angle less the lever's as it was taken
    bool mOn = false;
};

// How the magazines work (the VR RELOAD setting).
enum ReloadMode
{
    kReloadManual = 0, // the hand takes a magazine from the belt and brings it to the gun
    kReloadSimple = 1, // the button alone, and a moment's wait
    kReloadAuto = 2,   // the game's own endless magazine
};
// The rounds a weapon_type holds at once, 0 for one with no magazine (the fists, the baton, what is thrown).
int MagazineSize(int weaponType);

class Magazine
{
public:
    static constexpr int kTypes = 11;
    static constexpr float kSimpleSeconds = 1.1f;

    void Reset();
    // Once a step. `rounds` what the game says the weapon has left altogether. A drop of it is what was fired.
    void Update(int weaponType, int rounds, ReloadMode mode, float dt);
    // May the gun in the hand fire.
    bool CanFire(ReloadMode mode) const;
    // The button: throws the magazine out (its rounds go back to the belt), or in the simple mode starts the change. In
    // the manual one a second press, with none in the gun, starts that change too: nobody is left with a dead gun.
    // False when there is nothing to do.
    bool Eject(ReloadMode mode);
    // An empty magazine falls out by itself when the trigger is pulled on it. True when it did.
    bool EjectEmpty(ReloadMode mode);
    // The off hand pulls the magazine out of the gun and has it, with the rounds that are left in it.
    bool Pull();
    // The off hand at the belt takes a full one; at the gun it puts in what it has, in place of the one that is there.
    bool Take();
    void Drop() { mInHand = false; }
    bool Insert();
    bool InHand() const { return mInHand; }
    bool In() const { return mType >= 0 && mType < kTypes && mIn[mType]; }
    int Rounds() const { return mType >= 0 && mType < kTypes ? mLoaded[mType] : 0; }
    int Belt() const { return mTotal - Rounds() > 0 ? mTotal - Rounds() : 0; }
    // 0..1 through the simple change, 0 when none runs.
    float Changing() const { return mWait > 0.0f ? 1.0f - mWait / kSimpleSeconds : 0.0f; }

private:
    void Fill();
    int mType = -1, mTotal = 0;
    int mLoaded[kTypes] = {};
    bool mIn[kTypes] = {}, mSeen[kTypes] = {};
    bool mInHand = false;
    int mHandRounds = 0; // in the magazine the hand has
    float mWait = 0.0f;
};

// The one gun he carries (VR CARRY: ONE GUN): in the hand or in the holster. The game knows a single number, the weapon
// in his hand; a gun in the holster is "no weapon" to it, and this class remembers which one it is.
class Carry
{
public:
    static constexpr int kTypes = 15; // the weapons on foot
    static constexpr int kFists = -1;

    void Reset() { *this = Carry(); }
    // Once a step: `current` the weapon the game has in his hand, `has` those with rounds left, `forced` while the game
    // insists on it (a kill frenzy). Returns the weapon the game is to have. A weapon chosen elsewhere (the wheel, a
    // pickup) goes where the last one was: into the hand if that was drawn, else into the holster.
    int Step(int current, const bool has[kTypes], bool forced);
    // The hand at the holster, or the button. False when there is nothing to draw.
    bool Draw();
    bool Stow();
    // The next (1) or the one before (-1) of the weapons he has, drawn or not. False when there is no other.
    bool Next(int way, const bool has[kTypes]);
    int Weapon() const { return mWeapon; }
    bool Drawn() const { return mDrawn && mWeapon != kFists; }

private:
    int mWeapon = kFists;   // the gun he carries
    int mGiven = kFists;    // what the game was told last
    bool mDrawn = false, mStarted = false;
};

// A body moved from `from` towards `to` through what is solid, a short step at a time. Where the way is barred it slides
// along: the part of the step that is free is taken. `pSolid` says whether a place is inside something.
using SolidAt = bool (*)(const Vec& at, void* pWith);
Vec SlideTo(const Vec& from, const Vec& to, float step, SolidAt pSolid, void* pWith);

// The shape of a car or of a thing in the street as a hand feels it: from above, a grid of how low and how high the model
// is there. A box would hold the hand off half a car's length above a bonnet.
class Relief
{
public:
    static constexpr int kSide = 40;
    // A triangle's corners: x and y across the ground, z up.
    void Begin(const float lo[2], const float hi[2]);
    void Add(const Vec& a, const Vec& b, const Vec& c);
    bool Empty() const { return !mAny; }
    // Whether a ball of `radius` at `at` touches it, in the model's own measure.
    bool Touches(const Vec& at, float radius) const;

private:
    float mLo[2] = {}, mCell[2] = {1.0f, 1.0f};
    float mLow[kSide][kSide], mHigh[kSide][kSide];
    bool mAny = false;
};

// The inside of a vehicle as a hand feels it: every triangle of the cabin, in the model's own measure, sorted into a grid. A
// hand is a few balls that move as one: it goes a short step at a time and is pushed out of what it meets, so it slides
// along a sloping dashboard or a door, and never gets to the other side of a thin panel.
class Cage
{
public:
    static constexpr int kSide = 32;
    struct Ball
    {
        Vec mOff;
        float mRadius = 0.0f;
    };
    void Add(const Vec& a, const Vec& b, const Vec& c);
    void Finish(); // after the last triangle
    bool Empty() const { return mCorners.empty(); }
    // The steering wheel: a disc, as the hand does not go between its spokes.
    void SetDisc(const Vec& at, const Vec& axis, float radius);
    // How deep a ball is in the nearest thing it touches, 0 for none; `pOut` is the way out of it.
    float Depth(const Vec& at, float radius, Vec* pOut) const;
    bool Free(const Vec& at, float radius) const { return Depth(at, radius, nullptr) <= 0.0f; }
    // The balls moved from `from`, a free place, towards `to`, no further in a step than `step` (under the smallest radius).
    Vec Slide(const Vec& from, const Vec& to, float step, const Ball* pBalls, int count) const;
    // Pushes the balls out of everything they touch. False where there is no room for them.
    bool Out(Vec* pAt, const Ball* pBalls, int count) const;

private:
    void CellOf(const Vec& at, int out[3]) const;

    std::vector<Vec> mCorners;    // three a triangle
    std::vector<int> mFirst;      // per cell, its first in mIn; one more at the end
    std::vector<int> mIn;         // triangles
    Vec mLo, mCell;
    Vec mDiscAt, mDiscAxis;
    float mDisc = 0.0f;
};

// Whether the head's own steps about the room move the character: they begin once it is `kGo` metres off and last until
// it stands over him again.
class RoomWalk
{
public:
    static constexpr float kGo = 0.16f, kStop = 0.05f;
    // `off` the head against the character's own middle. The answer is the left stick's push, x to the right and y ahead
    // in the player's own space; none while the stick itself is pushed. `came` is how far the character came along since the
    // last frame (RoomStep) and `aside` how far he went another way: one that does not get on, or that the game has slide
    // along a wall, stops trying till the head goes elsewhere.
    Vec Update(const Vec& off, bool stick, float came = 1.0f, float aside = 0.0f, float dt = 0.0f);
    bool Walking() const { return mWalking; }

private:
    bool mWalking = false, mBarred = false;
    float mFor = 0.0f, mCame = 0.0f, mAside = 0.0f;
    Vec mBarredWay;
};
// How far the player's own space moves with the character's step, so that the room stays where it is: that part of the
// step that goes towards the head, and never past it.
Vec RoomStep(const Vec& off, const Vec& step);

// The places on the body a hand reaches for a weapon.
enum Holster
{
    kNoHolster = -1,
    kHipRight = 0, // pistols
    kBack = 1,     // the long guns, over the right shoulder
    kChest = 2,    // what is thrown, on the chest's left
    kBelt = 3,     // the magazines, at the left hip
    kHipLeft = 4,  // the baton
};
// `hand` and `head` in tracking space, `bodyYaw` where the torso faces.
Holster HolsterAt(const Vec& hand, const Pose& head, float bodyYaw);
// The magazines hang all round the belt: a hand anywhere about the waist finds one, on either side.
bool AtBelt(const Vec& hand, const Pose& head, float bodyYaw);
// Where a gun takes its magazine, as its model has it (tools/models/propsmith/weapons.py): metres from the controller in the
// fist, -z along the barrel, at the size a hand has the gun (OwnScale in models3d_draw.cpp).
struct MagazineWell
{
    Vec mMouth;           // the middle of the opening
    Vec mWay;             // the way the magazine goes in
    float mHangs = 0.0f;  // how far one that is in stands out
    float mTip = 0.0f;    // from the hand that brings one to its upper end
    bool mTurned = false; // it only goes in the right way up
    Vec mLies;            // the way its upper end looks while it is in, where that is not the way it goes in
    bool mRound = false;  // a rocket, a tank: however the hand is turned about it
    float mDeep = 0.0f;   // how far past the opening the middle of one that is in lies, where none of it stands out
};
// The way the upper end of a magazine looks while it is in the gun.
Vec LiesIn(const MagazineWell& well);
const MagazineWell& WellOf(int weaponType);
const float kWellReach = 0.055f; // the magazine's end this near to the opening goes in
const float kWellGuide = 0.110f; // and from here on it is drawn towards it
const float kWellPull = 0.095f;  // a hand this near to the one that is in takes hold of it
// The end of the magazine in a hand, and the way from it to the opening of the gun held with `gun`. `thumb`, `fingers`: the
// ways of the hand that brings it. False for one that is not held the way it goes in.
bool ToWell(const Pose& gun, int weaponType, const Vec& hand, const Vec& thumb, const Vec& fingers, Vec* pWay);
// How far a hand is from the magazine that is in the gun.
float FromMagazine(const Pose& gun, int weaponType, const Vec& hand);
// The middle of the magazine that is in the gun, and the way it comes out of it.
Vec MiddleIn(const Pose& gun, int weaponType);
Vec WayOut(const Pose& gun, int weaponType);

// ---- a gun's bulk and weight (turn 1184) ------------------------------------------------------------------------------
// A gun as a hand has it, in metres from the controller in the fist: a thick line from its rear end to its muzzle.
struct GunBulk
{
    float mAhead = 0.0f, mBehind = 0.0f; // the line's two ends
    float mUp = 0.0f;                    // how high the line runs over the controller
    float mThick = 0.0f;                 // its radius
    Vec mLow;                            // the lowest part before the fist (a magazine, a front grip), 0: none
    float mKilos = 0.0f;                 // what it weighs
};
const GunBulk& BulkOf(int weaponType); // a length of 0 for what is no gun
const int kBulkPoints = 20;
// Places along the gun, so near to each other that not even a thin wall passes between two of them: the muzzle first. Returns how many.
int PointsOf(const GunBulk& bulk, const Pose& gun, Vec out[kBulkPoints]);

// The least way that brings a gun out of what is solid: back along the barrel, up, to either side or down. `pBlocked` says
// whether the gun moved by a way is in something. `pLast` is the way of the last time (0: none), which is kept while it is
// about as good, so that the gun does not jump from one side of a post to the other. False when nothing within `most` helps.
typedef bool (*GunBlocked)(const Vec& by, void* pWith);
bool WayClear(const Pose& gun, float most, GunBlocked pBlocked, void* pWith, const Vec& last, Vec* pOut);

// What brings the line c-d out of the line a-b, both thick: 0 while they are clear of each other.
Vec Apart(const Vec& a, const Vec& b, float thick, const Vec& c, const Vec& d, float other);

// A gun follows the hand as its weight lets it: a light one at once, a heavy one a moment later and a little past it, and held
// by one hand its muzzle hangs. The hand that holds it goes with the gun.
class Heft
{
public:
    void Reset() { mOn = false; }
    // `held` the controller's place and the turn the gun is to have, `steady` 0..1 the other hand's share of it.
    Pose Step(const Pose& held, float kilos, float steady, float dt);
    // How quickly a gun of this weight follows, in radians a second of its spring, and how far its muzzle hangs.
    static float Pace(float kilos, float steady);
    static float Sag(float kilos, float steady);

private:
    bool mOn = false;
    Vec mAt, mSpeed;       // the place and how fast it goes
    Vec mAhead, mTop;      // the barrel's way and the top's
    Vec mAheadSpeed, mTopSpeed;
};

// A blow: the hand came faster than a reach does, going away from the body, and was slower just before.
class Swing
{
public:
    static constexpr float kStart = 1.9f, kRest = 0.8f; // metres a second
    // True in the step the blow begins.
    // `touching`: the fist is at a body or at a car already, so a slower blow counts.
    bool Update(const Vec& velocity, const Vec& away, float dt, bool touching = false);

private:
    bool mArmed = true;
    float mWait = 0.0f;
};

// A greeting: the open hand held up beside the head and swung to and fro, three turns of it within a second and a half.
class Waving
{
public:
    static constexpr float kLeast = 0.05f; // metres a swing has to be long

    void Reset() { *this = Waving(); }
    // `side` where the hand is across the player's view (metres), `up` it is held high and open. True as it becomes a wave.
    bool Update(float side, bool up, float dt);
    bool Going() const { return mTurns > 0; } // it swings to and fro: no blow

private:
    float mTurnedAt = 0.0f, mFurthest = 0.0f, mSince = 0.0f;
    int mWay = 0, mTurns = 0;
};

// A bottle or a grenade leaves the hand as it is let go: the way and the speed are those of the swing's fastest part a
// moment before, for a finger always opens a little late.
class Throwing
{
public:
    static constexpr float kWindow = 0.17f; // seconds before the letting go that count
    static constexpr float kLeast = 1.7f;   // metres a second: a slower hand throws nothing
    static constexpr float kGain = 2.1f;    // a controller is swung with less force than a grenade
    static constexpr float kSlowest = 6.0f, kFastest = 18.0f, kLob = 9.0f;

    void Reset() { *this = Throwing(); }
    // Once for each of the headset's frames: how the hand moves.
    void Feed(const Vec& velocity, float dt);
    // The hand lets go now. False when it did not swing; else what flies, in metres a second.
    bool LetGo(Vec* pVelocity) const;
    // A throw without a swing: an easy arc the way the hand points.
    static Vec Lob(const Vec& ahead);

private:
    static constexpr int kKept = 32;
    Vec mSpeed[kKept];
    float mAge[kKept] = {};
    int mCount = 0, mNext = 0;
};

// The right stick's turn: `snap` degrees at a push, or at 0 a smooth one of `speed` radians a second. The answer is in radians, to the left positive.
class StickTurn
{
public:
    float Update(float x, int snap, float dt, float speed = 2.4f);

private:
    bool mCentred = true;
};

// The torso comes after the head once that has turned far enough, and at once when it walks.
float FollowYaw(float body, float head, bool walking, float dt);

// The player steps about in his room: the head may stray from the character by `reach` metres, past that the
// character's own middle comes along. Returns the new middle (level only).
Vec Leash(const Vec& middle, const Vec& head, float reach);

// How large the eyes' pictures are drawn (a share of their full side) so that the graphics card is done within the headset's own
// frame: one frame missed shows every other one twice. Down at once when a second is too long, up again only after some calm ones,
// and later each time that turned out too much.
class EyeScale
{
public:
    static constexpr float kLeast = 0.70f;
    // Once a frame: what the card took, what the processor took and the headset's frame, in milliseconds. True when the scale changed.
    bool Update(float gpuMs, float cpuMs, float periodMs);
    float Now() const { return mScale; }

private:
    float mScale = 1.0f, mGpu = 0.0f, mCpu = 0.0f, mFor = 0.0f, mCalm = 0.0f, mWait = 4000.0f;
    int mFrames = 0;
    bool mRaised = false;
};
} // namespace PortVR
