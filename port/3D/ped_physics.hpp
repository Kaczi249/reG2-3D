// reG2-3D: the bodies' physics: what a pedestrian's weight does to the pose the game's state asks for.
//
// The skeleton is posed from tables (models3d_draw.cpp JointPose) and clips; three things are laid over that here, and
// none of them is written back to the game:
//  - Move: a living body's springs. It leans into its own acceleration and into a bend, its shoulders and its gun come
//    round a moment after its hips, its arms trail, its knees give when it lands.
//  - Reach: two bones and a point to get to, for the feet on uneven ground and the hand on a gun's fore-end.
//  - Ragdoll: a body knocked off its feet falls by its own weight from the pose and at the speed it had, over the ground
//    that is there, and is drawn along to the place the game keeps for it.
// Lengths are in cells, times in seconds; the level's axes (x, y on the map, z up). No engine or game header: the unit
// test (port/tests/test_ped_physics.cpp) builds this file alone.
#pragma once

namespace PortPedPhysics
{
struct V
{
    float x, y, z;
};

// ---- a living body -------------------------------------------------------------------------------------------------
struct Step
{
    float mX, mY, mZ;
    float mAngle;  // the level's: the body looks along (sin, cos); it grows to the body's left
    float mDt;     // the world's time since the last call, 0 while the game stands still
    float mAim;    // 0 carried .. 1 the gun on its target
    bool mEyes;    // the player's body seen from its own eyes
    bool mAir;     // off the ground (a jump, a fall)
};

// What the springs give the pose. Angles in radians, in the joints' own signs (models3d_draw.cpp): a positive nod leans
// back, a positive roll to the right, a positive yaw turns to the right.
struct Motion
{
    float mNod = 0.0f, mRoll = 0.0f, mYaw = 0.0f; // the whole trunk's, shared out over the spine
    float mArmSwing = 0.0f, mArmOut = 0.0f;       // both hanging arms
    float mGunYaw = 0.0f, mGunNod = 0.0f;         // a held gun behind the turn of the body
    float mCrouch = 0.0f;                         // how far the pelvis comes down over bent knees
    float mTurnStep = 0.0f, mTurnPhase = 0.0f;    // the small steps of a body that turns on the spot
    // PLAN-VR (turn 1119): both hands raised before a gun, 0..1; the right one waving, 0..1, and where in its swing it is,
    // -1..1; and the speed of the blow that knocks him down (cells a second), none for the way his clip falls.
    float mHandsUp = 0.0f, mWave = 0.0f, mWaveTurn = 0.0f;
    float mBlow[3] = {};
};

struct Spring
{
    float mAt = 0.0f, mSpeed = 0.0f;
    // Pulled to `to` at `hertz` with `damping` (1: no overshoot).
    float Run(float to, float hertz, float damping, float dt);
};

struct Living
{
    bool mKnown = false;
    float mX = 0.0f, mY = 0.0f, mZ = 0.0f, mAngle = 0.0f;
    float mVx = 0.0f, mVy = 0.0f;  // smoothed
    float mAir = 0.0f;             // how long it has been off the ground
    float mTurnPhase = 0.0f, mTurnStep = 0.0f;
    Spring mNod, mRoll, mYaw, mArm, mArmOut, mGunYaw, mGunNod, mCrouch;
};

void Move(Living& body, const Step& step, Motion* pOut);

// ---- two bones -----------------------------------------------------------------------------------------------------
// The middle joint of a limb of the lengths `a` and `b` from `root` to `target`, bent towards `pole`. The end it can
// reach comes back in `target`. False when the root and the target are one point.
bool Reach(const V& root, float a, float b, const V& pole, V* pTarget, V* pMiddle);

// ---- a falling body ------------------------------------------------------------------------------------------------
enum Node
{
    kPelvis,
    kChest, // the foot of the neck
    kHead,  // the crown
    kShoulderL,
    kShoulderR,
    kElbowL,
    kElbowR,
    kHandL,
    kHandR,
    kHipL,
    kHipR,
    kKneeL,
    kKneeR,
    kAnkleL,
    kAnkleR,
    kNodes
};

enum class Floor
{
    kNone,
    kGround,
    kWall
};
// The ground under a point that is about `z` high; kWall where the level is solid at that height.
typedef Floor (*FloorAt)(float x, float y, float z, float* pHeight);

struct Ragdoll
{
    bool mOn = false;
    bool mAsleep = false;
    float mWeight = 0.0f; // how much of the picture it is
    float mTime = 0.0f, mRest = 0.0f, mLeft = 0.0f;
    V mAt[kNodes] = {}, mWas[kNodes] = {};
    V mFree[kNodes] = {}; // where each was last outside a wall
    float mLength[kNodes][kNodes] = {};
    float mFloor[kNodes] = {};
};

// Off its feet: from where its joints are and were `dt` ago, with a push on its chest (cells a second).
void Fall(Ragdoll& doll, const V now[kNodes], const V before[kNodes], float dt, const V& push);
// One picture's time. `guide` is the pose the game's own clip has it in: the body is kept at that place, and its muscles
// pull that way while it goes down. `ground` is the height the game keeps the body at.
void Tumble(Ragdoll& doll, const V guide[kNodes], float ground, float dt, FloorAt floorAt);

// ---- a body's own, kept from picture to picture ---------------------------------------------------------------------
struct Body
{
    const void* mKey;
    int mLastFrame;
    Living mLiving;
    Ragdoll mDoll;
    V mNodes[kNodes] = {}, mBefore[kNodes] = {}; // its joints as last drawn on its feet, and a picture earlier
    float mNodesDt = 0.0f;
    int mNodesFrame = 0;
    bool mRefused = false; // this fall was not seen to begin: the clip alone
    unsigned int mSerial = 0; // grows with every move of the doll
};
} // namespace PortPedPhysics
