// VEHICLE HANDLING (port/src/driving.hpp): the MODERN handling.
//
// A two-axle car. Each axle holds the road sideways with as much force as it takes to stop it from slipping, up to its
// grip; past that it slides. Units are the game's: cells, radians and logic steps (30 a second), so a speed is cells
// per step and an acceleration cells per step per step. In the car's frame `along` points ahead and `side` to its left;
// a positive turn is to the left, as mTheta's.
#include "driving.hpp"

#if defined(GTA2_PORT_SDL)

#include "Car.hpp"
#include "CarInfoTable.hpp"
#include "CarPhysics.hpp"
#include "Player.hpp"
#include "car_surface_type_more.hpp"
#include "saves.hpp"
#include "settings.hpp"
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
    f32 mDrag; // the share of the speed lost each step under power, the original's
    f32 mDrive; // full gas's acceleration in top gear
    f32 mLowGear; // its share from a standstill
    f32 mHighGearSpeed; // where the top gear's is reached
};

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
    s.mGrip = Clamp(0.016f + 0.042f * s.mTopSpeed, 0.02f, 0.037f) * Clamp(1.15f - 0.009f * mass, 0.8f, 1.05f);
    s.mFrontGrip = 0.96f + 0.12f * Clamp(model.mTurnIn.ToFloat(), 0.0f, 1.0f);
    s.mRearGrip = 1.0f + 0.06f * Clamp(model.mRearEndStability.ToFloat(), 0.5f, 2.5f);
    s.mHandbrakeGrip = Clamp(0.2f + 0.2f * model.mHandbrakeSlideValue.ToFloat(), 0.22f, 0.36f);
    s.mBrake = Clamp(0.008f * model.mBrakeFriction.ToFloat(), 0.011f, 0.022f);
    // At a crawl the car turns on a circle of a cell's radius, the original's tightest, or as its wheels allow.
    s.mLock = fminf(Clamp(0.42f + 0.3f * model.mTurnRatio.ToFloat(), 0.45f, 0.65f), atanf(s.mFront + s.mRear));

    f32 thrust = info.mFithThrust.ToFloat() * 5.0f * gDamageSpeedFactor.ToFloat();
    thrust = info.mHalfThrust.ToFloat() + (model.mTurbo ? 2.0f * thrust : thrust);
    s.mDrive = 0.9f * thrust * model.mGear3Multiplier.ToFloat() / mass;
    s.mLowGear = Clamp(model.mGear1Multiplier.ToFloat() / fmaxf(model.mGear3Multiplier.ToFloat(), 0.1f), 0.3f, 1.0f);
    s.mHighGearSpeed = fmaxf(model.mGear3Speed.ToFloat(), 0.05f);
    // The tyres' rolling resistance (0.139 an axle) and the 3 % a step of StabilizeVelocityAtSpeed.
    s.mDrag = 0.03f + 0.139f * (1.0f + model.mRearEndStability.ToFloat()) / mass;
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
    return PortSettings::ModernHandling() && !IsNetworkGame() && !PortSaves::Replaying();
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
    // The gas comes on within a quarter of a second.
    const f32 pedalRise = Clamp(0.4f + 0.3f * p->mGasPedal.ToFloat(), 0.0f, 1.0f);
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
    f32 drive = 0.0f;
    if (gas > 0.0f)
    {
        const f32 gear = s.mLowGear + (1.0f - s.mLowGear) * Clamp(along / s.mHighGearSpeed, 0.0f, 1.0f);
        drive = s.mDrive * gear * gas;
    }
    else if (gas < 0.0f && along > -s.mReverseSpeed)
    {
        drive = s.mDrive * s.mLowGear * gas;
    }
    if (handbrake)
    {
        drive *= gCarInfo_48->mFrontDriveBias.ToFloat() * 0.5f; // the rear wheels are locked
    }
    along += drive;
    along *= gas != 0.0f ? 1.0f - s.mDrag : 0.984f;
    along = Approach(along, 0.0f, s.mBrake * brake + (handbrake ? 0.0045f : 0.0f));

    // --- Tyres. Braking shifts the weight, and the grip, to the front axle; power spends some of the driven one's.
    const f32 shift = 0.12f * brake - 0.06f * fabsf(gas);
    const f32 spent = Clamp(fabsf(drive) / s.mGrip, 0.0f, 1.0f);
    const f32 frontBias = Clamp(gCarInfo_48->mFrontDriveBias.ToFloat(), 0.0f, 1.0f);
    const f32 frontLimit = s.mGrip * (s.mRear / base) * s.mFrontGrip * (1.0f + shift) * (1.0f - 0.12f * spent * frontBias);
    const f32 rearLimit = s.mGrip * (s.mFront / base) * s.mRearGrip * (1.0f - shift) *
        (1.0f - 0.25f * spent * (1.0f - frontBias)) * (handbrake ? s.mHandbrakeGrip : 1.0f);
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
    p->mFrontSkid = Skid(fabsf(frontSlipLeft), gCarInfo_2C->mSkidThreshhold1);
    p->mRearSkid = Skid(fabsf(rearSlipLeft) + (handbrake ? 0.3f * fabsf(along) : 0.0f), gCarInfo_2C->mSkidThreshhold2);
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
