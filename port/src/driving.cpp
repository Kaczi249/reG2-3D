// VEHICLE HANDLING (port/src/driving.hpp): the MODERN handling.
//
// A two-axle car. Each axle holds the road sideways with as much force as it takes to stop it from slipping, up to its
// grip; past that it slides. Units are the game's: cells, radians and logic steps (30 a second), so a speed is cells
// per step and an acceleration cells per step per step. In the car's frame `along` points ahead and `side` to its left;
// a positive turn is to the left, as mTheta's.
//
// The engine gives its full push from a standstill and then a constant power, less the air's drag, which grows with the
// square of the speed. The weight moves between the axles with the acceleration, a moment late, as the body on its springs
// does (the 3D view draws that body: 3D/frame3d.cpp, CarSuspension), and an axle that drives or brakes has less grip left
// to hold the road sideways.
#include "driving.hpp"

#if defined(GTA2_PORT_SDL)

#include "Car.hpp"
#include "CarInfoTable.hpp"
#include "CarPhysics.hpp"
#include "Player.hpp"
#include "car_surface_type_more.hpp"
#include "playextras.hpp"
#include "winmain.hpp"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

// compat/src/pad.cpp: how far each trigger and the stick are pushed, 1 for a key.
void port_PadVehicleInput(float* pForward, float* pBackward, float* pSteer);

namespace PortDriving
{
namespace
{
const f32 kPi = 3.14159265f;
// An Ang16 unit (a quarter of a degree) in Fix16's raw radians: what a step's turn is cut to (ApplyMovementStep).
const s32 kRawPerAngUnit = 71;

f32 Clamp(f32 value, f32 low, f32 high)
{
    return value < low ? low : (value > high ? high : value);
}

f32 Approach(f32 value, f32 target, f32 step)
{
    return value < target ? fminf(value + step, target) : fmaxf(value - step, target);
}

Fix16 ToFix(f32 value)
{
    return Fix16(static_cast<s32>(lroundf(value * 16384.0f)), 0);
}

// A model's numbers, from its line in nyc.gci.
struct Setup
{
    f32 mFront; // the axles' distances from the centre of mass
    f32 mRear;
    f32 mGrip; // the sideways acceleration all four tyres hold
    f32 mFrontGrip; // the axles' shares of it, of what they carry
    f32 mRearGrip;
    f32 mHandbrakeGrip; // the locked rear wheels' share
    f32 mBrake; // full brakes' deceleration
    f32 mLock; // the front wheels' farthest turn
    f32 mTopSpeed;
    f32 mReverseSpeed;
    f32 mDrive; // full gas's acceleration from a standstill
    f32 mPowerSpeed; // up to this speed; past it the engine's power is all it has
    f32 mDrag; // the air's, for the square of the speed
    f32 mShift[2]; // the speeds the gears change at
};

// The tyres' rolling resistance, and what the engine holds back without gas (a share of the speed).
const f32 kRolling = 0.0002f;
const f32 kEngineBrake = 0.012f;
// The acceleration the driven tyres can pass on with the whole weight on them; past it they spin.
const f32 kTraction = 0.0125f;
// How far braking or accelerating as hard as it goes moves the weight, and how fast (the share of the way each step).
const f32 kWeightShift = 0.13f;
const f32 kWeightRate = 0.22f;
// A gear change takes this many steps.
const s32 kShiftSteps = 4;

// What the car carries over from its last step. One car: only the player's drives this way.
struct Carried
{
    const CarPhysics* mCar;
    s32 mX, mY; // where the last step left it: a car that is elsewhere was put there, or the slot is another car's now
    f32 mWeight; // on the front axle, over its share at rest
    f32 mFrontSlide; // how far each axle slid, 0 holding .. 1
    f32 mRearSlide;
    s32 mGear;
    s32 mShifting; // steps left of the gear change
};
Carried sCarried;

// The grip an axle has left across the car when it uses this share of it along.
f32 Left(f32 used)
{
    used = Clamp(used, 0.0f, 1.0f) * 0.8f;
    return sqrtf(1.0f - used * used);
}

Setup SetupFor(CarPhysics* p)
{
    const ModelPhysics& model = *gCarInfo_48;
    const CarInfo_2C& info = *gCarInfo_2C;
    const f32 mass = fmaxf(p->CalculateMass().ToFloat(), 1.0f);
    const f32 centre = info.mCenterOfMassOffset.y.ToFloat();
    Setup s;
    s.mFront = fmaxf(info.mFrontWheelOffset.ToFloat() - centre, 0.12f);
    s.mRear = fmaxf(centre - info.mRearWheelOffset.ToFloat(), 0.12f);
    s.mTopSpeed = fmaxf(model.mMaxSpeed.ToFloat(), 0.05f);
    s.mReverseSpeed = fminf(model.mGear2Speed.ToFloat(), s.mTopSpeed);

    // Fast cars hold the road better, heavy ones worse.
    s.mGrip = Clamp(0.015f + 0.042f * s.mTopSpeed, 0.019f, 0.035f) * Clamp(1.15f - 0.009f * mass, 0.8f, 1.05f);
    s.mFrontGrip = 0.96f + 0.12f * Clamp(model.mTurnIn.ToFloat(), 0.0f, 1.0f);
    s.mRearGrip = 1.0f + 0.06f * Clamp(model.mRearEndStability.ToFloat(), 0.5f, 2.5f);
    s.mHandbrakeGrip = Clamp(0.2f + 0.2f * model.mHandbrakeSlideValue.ToFloat(), 0.22f, 0.36f);
    s.mBrake = Clamp(0.0058f * model.mBrakeFriction.ToFloat(), 0.008f, 0.014f);
    // At a crawl the car turns on a circle of a cell's radius, the original's tightest, or as its wheels allow.
    s.mLock = fminf(Clamp(0.42f + 0.3f * model.mTurnRatio.ToFloat(), 0.45f, 0.65f), atanf(s.mFront + s.mRear));

    f32 thrust = info.mFithThrust.ToFloat() * 5.0f * gDamageSpeedFactor.ToFloat();
    thrust = info.mHalfThrust.ToFloat() + (model.mTurbo ? 2.0f * thrust : thrust);
    const f32 push = 0.9f * thrust * model.mGear3Multiplier.ToFloat() / mass;
    // The speed the original's engine and drag (the tyres' and the 3 % a step of StabilizeVelocityAtSpeed) settle at.
    const f32 loss = 0.03f + 0.139f * (1.0f + model.mRearEndStability.ToFloat()) / mass;
    const f32 settled = Clamp(push * (1.0f - loss) / loss, 0.02f, s.mTopSpeed);
    s.mDrive = Clamp(0.30f * push, 0.0f, 0.009f);
    s.mPowerSpeed = 0.42f * settled;
    s.mDrag = fmaxf(0.42f * s.mDrive - kRolling, 0.0f) / (settled * settled);
    s.mShift[0] = fminf(model.mGear2Speed.ToFloat(), 0.45f * settled);
    s.mShift[1] = fminf(model.mGear3Speed.ToFloat(), 0.72f * settled);
    return s;
}

bool Applies(CarPhysics* p)
{
    Car* pCar = p->mpCar;
    return Modern() && pCar && pCar->mDriver && pCar->mDriver->mPlayer && !pCar->mpTrailer && !pCar->IsTrainModel() &&
        !p->mOilSpinDir && !p->mIsCoasting && !p->IsInAir() && p->mSurfaceType != car_surface_type::remapped_water_tile_7 &&
        p->mSurfaceType != car_surface_type::water_surface_8;
}

// What an axle's slip is as the game's skid number (UpdateWheelSkidEffects, sound_obj): its threshold where marks and
// the squeal start, twice that at their loudest.
Fix16 Skid(f32 slip, Fix16 threshold)
{
    const f32 kStart = 0.014f;
    return slip <= kStart ? Fix16(0) : threshold * ToFix(1.02f + Clamp((slip - kStart) / 0.06f, 0.0f, 1.0f));
}
} // namespace

bool Modern()
{
    return PortPlayExtras::ModernHandling(); // in a replay, as it was recorded
}

void Start()
{
    sCarried = Carried{};
}

bool Step(CarPhysics* p)
{
    if (!Applies(p))
    {
        return false;
    }
    gDamageSpeedFactor = p->mpCar->GetDamageFactorOnSpeed();
    // The pedals' travel stays the game's (the engine's sound follows it), and what else pushed the car since its last step.
    p->ApplyThrottleInput();
    p->ApplyBrakePhysics();
    p->HandleGravityOnSlope();
    p->UpdateLinearAndAngularAccel();
    // Not IntegrateAndClampVelocities: its dead zone swallows what a heavy vehicle gains in a step from a standstill.
    p->mLinvel1 += p->mLinearAccel;
    p->mAngVelRad += p->mAngularAccel;
    p->ResetForceAccumulators();

    const Setup s = SetupFor(p);
    Carried& c = sCarried;
    if (c.mCar != p || abs(p->mCm1.x.mValue - c.mX) > 0x4000 || abs(p->mCm1.y.mValue - c.mY) > 0x4000)
    {
        c = Carried{p};
    }
    const f32 heading = p->mTheta.rValue * (kPi / 720.0f);
    const f32 sine = sinf(heading);
    const f32 cosine = cosf(heading);
    const f32 vx = p->mLinvel1.x.ToFloat();
    const f32 vy = p->mLinvel1.y.ToFloat();
    f32 along = vx * sine + vy * cosine;
    f32 side = vx * cosine - vy * sine;
    f32 turn = p->mAngVelRad.ToFloat();

    f32 forward, backward, steer;
    port_PadVehicleInput(&forward, &backward, &steer);
    const bool handbrake = p->mIsHandBrakeOn != 0;
    const f32 brake = p->mIsFootBrakeOn ? Clamp(p->mBrakePressure.ToFloat(), 0.0f, 1.0f) : 0.0f;
    // The gas comes on within a third of a second.
    const f32 pedalRise = Clamp(0.25f + 0.3f * p->mGasPedal.ToFloat(), 0.0f, 1.0f);
    const f32 gas = !p->mpCar->IsEngineOn() ? 0.0f
        : p->mIsForwardGasOn               ? forward * pedalRise
        : p->mIsBackwardGasOn              ? -backward * pedalRise
                                           : 0.0f;

    // --- Steering. The wheels turn as far as the tyres can use at this speed, and into a slide on their own.
    const f32 speed = sqrtf(along * along + side * side);
    const f32 base = s.mFront + s.mRear;
    f32 lock = s.mLock;
    if (speed > 0.02f)
    {
        // Backwards the steered wheels trail, and the car would spin round once they slide: only what they hold.
        lock = fminf(lock, atanf((along < 0.0f ? 0.6f : 1.2f) * s.mGrip * base / (speed * speed)));
    }
    const f32 rearSlip = side - turn * s.mRear;
    f32 slide = 0.0f;
    if (along > 0.04f && fabsf(rearSlip) > 0.01f)
    {
        slide = Clamp(atan2f(rearSlip, along), -0.6f, 0.6f) * (handbrake ? 0.25f : 0.7f);
    }
    const f32 wanted = Clamp(p->mTurnDirection * steer * lock + slide, -s.mLock, s.mLock);
    f32 wheels = Clamp(p->mPointingAngRad.ToFloat(), -s.mLock, s.mLock);
    // About a sixth of a second from straight to the lock, less back.
    const bool returning = fabsf(wanted) < fabsf(wheels) || wanted * wheels < 0.0f;
    wheels = Approach(wheels, wanted, lock * (returning ? 0.32f : 0.2f) + 0.2f * fabsf(slide));

    // --- Engine, brakes and drag, along the car.
    // What each axle carries, of the whole weight.
    const f32 frontLoad = Clamp(s.mRear / base + c.mWeight, 0.15f, 0.85f);
    const f32 rearLoad = 1.0f - frontLoad;
    const f32 frontBias = Clamp(gCarInfo_48->mFrontDriveBias.ToFloat(), 0.0f, 1.0f);
    const s32 gear = along > s.mShift[1] ? 2 : along > s.mShift[0] ? 1 : 0;
    if (gear > c.mGear && gas > 0.0f)
    {
        c.mShifting = kShiftSteps;
    }
    // Down only well below the speed it went up at, or a car held there would change on every step.
    if (gear > c.mGear || (c.mGear > 0 && along < 0.85f * s.mShift[c.mGear - 1]))
    {
        c.mGear = gear;
    }
    f32 drive = 0.0f;
    if (gas > 0.0f)
    {
        drive = s.mDrive * gas * fminf(1.0f, s.mPowerSpeed / fmaxf(along, 0.001f));
        if (c.mShifting > 0)
        {
            drive *= 0.35f;
        }
    }
    else if (gas < 0.0f && along > -s.mReverseSpeed)
    {
        drive = 0.8f * s.mDrive * gas;
    }
    c.mShifting -= c.mShifting > 0 ? 1 : 0;
    if (handbrake)
    {
        drive *= frontBias * 0.5f; // the rear wheels are locked
    }
    // The axle that spins first sets how much of the push reaches the road.
    const f32 traction = kTraction *
        fminf(frontBias > 0.0f ? frontLoad / frontBias : 9.0f, frontBias < 1.0f ? rearLoad / (1.0f - frontBias) : 9.0f);
    const f32 spin = Clamp(fabsf(drive) / traction - 1.0f, 0.0f, 1.0f);
    if (spin > 0.0f)
    {
        drive = (drive < 0.0f ? -traction : traction) * (1.0f - 0.12f * spin);
    }
    const f32 before = along;
    along += drive;
    along = Approach(along, 0.0f, kRolling + s.mDrag * along * along + (gas == 0.0f ? kEngineBrake * fabsf(along) : 0.0f));
    along = Approach(along, 0.0f, s.mBrake * brake + (handbrake ? 0.0045f : 0.0f));
    // The weight follows a moment late: to the front under the brakes, to the back under power.
    const f32 pull = (before - along) / 0.011f;
    c.mWeight += (kWeightShift * Clamp(pull, -1.0f, 1.0f) - c.mWeight) * kWeightRate;

    // --- Tyres. Grip goes with the weight on them, less what the engine and the brakes use of it; sliding tyres hold less.
    const f32 driven = fabsf(drive) / kTraction;
    const f32 frontUsed = fmaxf(driven * frontBias / frontLoad, 0.85f * brake);
    const f32 rearUsed = fmaxf(driven * (1.0f - frontBias) / rearLoad, 0.75f * brake);
    const f32 frontLimit = s.mGrip * frontLoad * s.mFrontGrip * Left(frontUsed) * (1.0f - 0.12f * c.mFrontSlide);
    const f32 rearLimit = s.mGrip * rearLoad * s.mRearGrip * Left(rearUsed) * (1.0f - 0.12f * c.mRearSlide) *
        (handbrake ? s.mHandbrakeGrip : 1.0f);
    const f32 inertia = 1.15f * s.mFront * s.mRear; // over the mass
    const f32 sinWheels = sinf(wheels);
    const f32 cosWheels = cosf(wheels);
    f32 frontPush = 0.0f;
    f32 rearPush = 0.0f;
    f32 frontSlipLeft = 0.0f;
    f32 rearSlipLeft = 0.0f;
    // Each axle's push changes the other's slip: solved in turns.
    for (s32 i = 0; i < 6; i++)
    {
        const f32 oldRear = rearPush;
        rearSlipLeft = side - turn * s.mRear;
        rearPush = Clamp(rearPush - rearSlipLeft / (1.0f + s.mRear * s.mRear / inertia), -rearLimit, rearLimit);
        side += rearPush - oldRear;
        turn -= (rearPush - oldRear) * s.mRear / inertia;

        const f32 oldFront = frontPush;
        frontSlipLeft = (side + turn * s.mFront) * cosWheels - along * sinWheels;
        frontPush = Clamp(frontPush - frontSlipLeft / (1.0f + s.mFront * s.mFront / inertia), -frontLimit, frontLimit);
        side += (frontPush - oldFront) * cosWheels;
        turn += (frontPush - oldFront) * cosWheels * s.mFront / inertia;
    }
    rearSlipLeft = side - turn * s.mRear;
    frontSlipLeft = (side + turn * s.mFront) * cosWheels - along * sinWheels;
    c.mFrontSlide = Clamp(fabsf(frontSlipLeft) / 0.05f, 0.0f, 1.0f);
    c.mRearSlide = Clamp(fabsf(rearSlipLeft) / 0.05f, 0.0f, 1.0f);
    // Turned wheels scrub some speed off.
    along -= frontPush * sinWheels;
    // A car thrown round (a crash, a long slide) settles.
    if (fabsf(rearSlipLeft) > 0.01f)
    {
        // The farther round, the more: half a turn on the handbrake is held, not a spin.
        const f32 angle = Clamp(atan2f(fabsf(rearSlipLeft), fabsf(along)), 0.0f, 1.2f);
        turn *= 0.96f - 0.22f * angle;
    }

    // --- The top speed, and the last crawl to a stop.
    const f32 newSpeed = sqrtf(along * along + side * side);
    if (newSpeed > s.mTopSpeed)
    {
        const f32 cut = fmaxf(s.mTopSpeed, newSpeed * 0.97f) / newSpeed;
        along *= cut;
        side *= cut;
    }
    const bool held = brake > 0.0f || handbrake;
    if (gas == 0.0f && newSpeed < (held ? 0.009f : 0.003f) && fabsf(turn) < 0.02f)
    {
        along = side = turn = 0.0f;
    }

    p->mLinvel1.x = ToFix(along * sine + side * cosine);
    p->mLinvel1.y = ToFix(along * cosine - side * sine);
    // The step turns the car by whole Ang16 units and drops the rest: to the nearest one here, or a gentle turn is lost.
    p->mAngVelRad = Fix16(static_cast<s32>(lroundf(turn * 16384.0f / kRawPerAngUnit)) * kRawPerAngUnit, 0);
    p->mPointingAngRad = ToFix(wheels);
    // Spinning wheels leave their marks too.
    p->mFrontSkid = Skid(fabsf(frontSlipLeft) + 0.05f * spin * frontBias, gCarInfo_2C->mSkidThreshhold1);
    p->mRearSkid = Skid(fabsf(rearSlipLeft) + (handbrake ? 0.3f * fabsf(along) : 0.0f) + 0.05f * spin * (1.0f - frontBias),
                        gCarInfo_2C->mSkidThreshhold2);
    c.mX = p->mCm1.x.mValue;
    c.mY = p->mCm1.y.mValue;
    return true;
}

void Trace(CarPhysics* p)
{
    static const bool sDbg = getenv("REG2_3D_DRIVEDBG") != NULL;
    if (!sDbg || !p->mpCar || !p->mpCar->mDriver || !p->mpCar->mDriver->mPlayer)
    {
        return;
    }
    const f32 heading = p->mTheta.rValue * (kPi / 720.0f);
    const f32 vx = p->mLinvel1.x.ToFloat();
    const f32 vy = p->mLinvel1.y.ToFloat();
    fprintf(stderr, "[drive] %s model %d pos %.3f %.3f rot %d along %.4f side %.4f turn %.4f wheels %.3f in %d%d%d%d%+d skid %.3f %.3f\n",
            Applies(p) ? "modern" : "original", p->mpCar->mCarInfoIdx, p->mCm1.x.ToFloat(), p->mCm1.y.ToFloat(), p->mTheta.rValue,
            vx * sinf(heading) + vy * cosf(heading), vx * cosf(heading) - vy * sinf(heading), p->mAngVelRad.ToFloat(),
            p->mPointingAngRad.ToFloat(), p->mIsForwardGasOn, p->mIsBackwardGasOn, p->mIsFootBrakeOn, p->mIsHandBrakeOn,
            p->mTurnDirection, p->mFrontSkid.ToFloat(), p->mRearSkid.ToFloat());
}
} // namespace PortDriving
#endif
