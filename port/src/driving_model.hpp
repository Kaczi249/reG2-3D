#pragma once
// VEHICLE HANDLING, MODERN: the car itself, without the game around it (port/src/driving.cpp feeds it, and
// port/tests/test_driving.cpp drives it beside the original).
//
// A two-axle car. Each axle holds the road sideways with as much force as it takes to stop it from slipping, up to its
// grip; past that it slides. Units are the game's: cells, radians and logic steps (30 a second), so a speed is cells
// per step and an acceleration cells per step per step. In the car's frame `along` points ahead and `side` to its left;
// a positive turn is to the left, as mTheta's.
//
// Every force comes from the model's line in nyc.gci and is divided by its mass, as the original's are. The engine pulls
// hardest from a standstill and then gives a constant power, less the air's drag, where the original's pulls harder the
// higher the gear. SetupFor drives the original's car along a straight road (OriginalRun) and sets the engine's strength so
// that both cars cover the same way in the same time; the top speed is the original's.
#include <math.h>

namespace PortDriving
{
// A car's line in nyc.gci, and what CarInfoTable works out from it.
struct CarSpec
{
    float mMass; // as the physics has it: a tenth over the line's, and a twentieth more with the player in it
    float mInertia;
    float mFront; // the axles' distances from the centre of mass
    float mRear;
    float mFrontDriveBias;
    float mBrakeFriction;
    float mTurnIn;
    float mTurnRatio;
    float mRearEndStability;
    float mHandbrakeSlide;
    float mThrust;
    float mTopSpeed;
    float mGear[3];
    float mGearSpeed[2]; // where the second and the third gear start
    float mDamageFactor; // 1 .. 0, what damage leaves of the thrust
    bool mTurbo;

    bool operator==(const CarSpec& other) const
    {
        return mMass == other.mMass && mInertia == other.mInertia && mFront == other.mFront && mRear == other.mRear &&
            mFrontDriveBias == other.mFrontDriveBias && mBrakeFriction == other.mBrakeFriction && mTurnIn == other.mTurnIn &&
            mTurnRatio == other.mTurnRatio && mRearEndStability == other.mRearEndStability &&
            mHandbrakeSlide == other.mHandbrakeSlide && mThrust == other.mThrust && mTopSpeed == other.mTopSpeed &&
            mGear[0] == other.mGear[0] && mGear[1] == other.mGear[1] && mGear[2] == other.mGear[2] &&
            mGearSpeed[0] == other.mGearSpeed[0] && mGearSpeed[1] == other.mGearSpeed[1] &&
            mDamageFactor == other.mDamageFactor && mTurbo == other.mTurbo;
    }
};

// The car's numbers for Step.
struct CarSetup
{
    float mFront;
    float mRear;
    float mInertia; // over the mass
    float mFrontDriveBias;
    float mGrip; // the sideways acceleration all four tyres hold
    float mFrontGrip; // the axles' shares of it, of what they carry
    float mRearGrip;
    float mHandbrakeGrip; // the locked rear wheels' share
    float mBrake; // full brakes' deceleration
    float mRollOut; // the share of its speed a car without gas loses in a step
    float mLock; // the front wheels' farthest turn
    float mWheelRate; // the share of it they turn in a step
    float mTopSpeed; // forwards; the original's, reached on the flat
    float mReverseSpeed;
    float mDrive; // full gas's acceleration from a standstill
    float mReverseDrive;
    float mPowerSpeed; // up to this speed; past it the engine's power is all it has
    float mTraction; // the acceleration the driven tyres pass on with the whole weight on them; past it they spin
    float mDrag; // the air's, for the square of the speed
    float mShift[2]; // the speeds the gears change at
};

struct CarMotion
{
    float mAlong;
    float mSide;
    float mTurn;
    float mWheels;
    float mWeight; // on the front axle, over its share at rest
    float mFrontSlide; // how far each axle slid, 0 holding .. 1
    float mRearSlide;
    float mFrontSlip; // sideways, cells per step
    float mRearSlip;
    float mSpin; // the driven wheels', 0 .. 1
    int mGear;
    int mShifting; // steps left of the gear change
};

struct CarInput
{
    float mGas; // -1 reverse .. 1
    float mBrake; // 0 .. 1
    float mSteer; // -1 right .. 1 left
    bool mHandbrake;
};

// What the original does on a flat straight road at full gas (CarPhysics::ComputeEngineTorque, CalculateFrontWheelForce,
// CalculateRearWheelForce, StabilizeVelocityAtSpeed, EnforceGearSensitiveMaxSpeed), in Fix16's steps: its products are
// cut, not rounded, and in a long gear that is a tenth of the acceleration.
struct OriginalRun
{
    float mTopSpeed; // the speed it settles at
    int mSteps; // until it is there
    float mWay; // and how far it came
    float mSpeed; // after the last Step
    float mPedal;

    explicit OriginalRun(const CarSpec& spec);
    void Step(const CarSpec& spec);
};

CarSetup SetupFor(const CarSpec& spec);
void Step(const CarSetup& setup, CarMotion& car, const CarInput& input);
} // namespace PortDriving
