// VEHICLE HANDLING (port/src/driving.hpp): the MODERN handling.
//
// The car itself is driving_model.cpp; this is what joins it to the game: its inputs, its numbers and its results.
#include "driving.hpp"
#include "driving_model.hpp"

#if defined(GTA2_PORT_SDL)

#include "Car.hpp"
#include "CarInfoTable.hpp"
#include "CarPhysics.hpp"
#include "Player.hpp"
#include "car_surface_type_more.hpp"
#include "playextras.hpp"
#include "winmain.hpp"
#include "../vr/vr_play.hpp"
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

Fix16 ToFix(f32 value)
{
    return Fix16(static_cast<s32>(lroundf(value * 16384.0f)), 0);
}

// What the car carries over from its last step. One car: only the player's drives this way.
struct Carried
{
    const CarPhysics* mCar;
    s32 mX, mY; // where the last step left it: a car that is elsewhere was put there, or the slot is another car's now
    CarMotion mMotion;
};
Carried sCarried;

// The car's numbers, worked out again only when its line in nyc.gci or its damage is another.
const CarSetup& Setup(CarPhysics* p)
{
    static CarSpec sSpec;
    static CarSetup sSetup;
    static bool sKnown;
    const ModelPhysics& model = *gCarInfo_48;
    const CarInfo_2C& info = *gCarInfo_2C;
    const f32 centre = info.mCenterOfMassOffset.y.ToFloat();
    CarSpec spec;
    spec.mMass = p->CalculateMass().ToFloat();
    spec.mInertia = p->GetEffectiveMomentOfInertia().ToFloat();
    spec.mFront = info.mFrontWheelOffset.ToFloat() - centre;
    spec.mRear = centre - info.mRearWheelOffset.ToFloat();
    spec.mFrontDriveBias = model.mFrontDriveBias.ToFloat();
    spec.mBrakeFriction = model.mBrakeFriction.ToFloat();
    spec.mTurnIn = model.mTurnIn.ToFloat();
    spec.mTurnRatio = model.mTurnRatio.ToFloat();
    spec.mRearEndStability = model.mRearEndStability.ToFloat();
    spec.mHandbrakeSlide = model.mHandbrakeSlideValue.ToFloat();
    spec.mThrust = model.mThrust.ToFloat();
    spec.mTopSpeed = model.mMaxSpeed.ToFloat();
    spec.mGear[0] = model.mGear1Multiplier.ToFloat();
    spec.mGear[1] = model.mGear2Multiplier.ToFloat();
    spec.mGear[2] = model.mGear3Multiplier.ToFloat();
    spec.mGearSpeed[0] = model.mGear2Speed.ToFloat();
    spec.mGearSpeed[1] = model.mGear3Speed.ToFloat();
    spec.mDamageFactor = gDamageSpeedFactor.ToFloat();
    spec.mTurbo = model.mTurbo != 0;
    if (!sKnown || !(spec == sSpec))
    {
        sSpec = spec;
        sSetup = SetupFor(spec);
        sKnown = true;
    }
    return sSetup;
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

    const CarSetup& s = Setup(p);
    Carried& c = sCarried;
    if (c.mCar != p || abs(p->mCm1.x.mValue - c.mX) > 0x4000 || abs(p->mCm1.y.mValue - c.mY) > 0x4000)
    {
        c = Carried{};
        c.mCar = p;
    }
    const f32 heading = p->mTheta.rValue * (kPi / 720.0f);
    const f32 sine = sinf(heading);
    const f32 cosine = cosf(heading);
    const f32 vx = p->mLinvel1.x.ToFloat();
    const f32 vy = p->mLinvel1.y.ToFloat();
    CarMotion& car = c.mMotion;
    car.mAlong = vx * sine + vy * cosine;
    car.mSide = vx * cosine - vy * sine;
    car.mTurn = p->mAngVelRad.ToFloat();
    car.mWheels = p->mPointingAngRad.ToFloat();

    f32 forward, backward, steer;
    port_PadVehicleInput(&forward, &backward, &steer);
    CarInput input;
    input.mHandbrake = p->mIsHandBrakeOn != 0;
    input.mBrake = p->mIsFootBrakeOn ? Clamp(p->mBrakePressure.ToFloat(), 0.0f, 1.0f) : 0.0f;
    input.mSteer = p->mTurnDirection * steer;
    // The gas comes on within a third of a second.
    const f32 pedalRise = Clamp(0.25f + 0.3f * p->mGasPedal.ToFloat(), 0.0f, 1.0f);
    input.mGas = !p->mpCar->IsEngineOn() ? 0.0f
        : p->mIsForwardGasOn             ? forward * pedalRise
        : p->mIsBackwardGasOn            ? -backward * pedalRise
                                         : 0.0f;
    Step(s, car, input);

    p->mLinvel1.x = ToFix(car.mAlong * sine + car.mSide * cosine);
    p->mLinvel1.y = ToFix(car.mAlong * cosine - car.mSide * sine);
    // The step turns the car by whole Ang16 units and drops the rest: to the nearest one here, or a gentle turn is lost.
    // Under a wheel in a VR player's hands the rest is carried on instead (CarPhysics.cpp.patch).
    p->mAngVelRad = PortVRPlay::SteersFinely(p->mpCar)
        ? ToFix(car.mTurn)
        : Fix16(static_cast<s32>(lroundf(car.mTurn * 16384.0f / kRawPerAngUnit)) * kRawPerAngUnit, 0);
    p->mPointingAngRad = ToFix(car.mWheels);
    // Spinning wheels leave their marks too.
    p->mFrontSkid = Skid(fabsf(car.mFrontSlip) + 0.05f * car.mSpin * s.mFrontDriveBias, gCarInfo_2C->mSkidThreshhold1);
    p->mRearSkid = Skid(fabsf(car.mRearSlip) + (input.mHandbrake ? 0.3f * fabsf(car.mAlong) : 0.0f) +
                            0.05f * car.mSpin * (1.0f - s.mFrontDriveBias),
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
