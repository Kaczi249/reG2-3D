// VEHICLE HANDLING, MODERN: the car itself (driving_model.hpp).
#include "driving_model.hpp"

namespace PortDriving
{
namespace
{
// The tyres' rolling resistance.
const float kRolling = 0.0002f;
// The acceleration the driven tyres can pass on with the whole weight on them, at least; past it they spin.
const float kTraction = 0.0145f;
// How far braking or accelerating as hard as it goes moves the weight, and how fast (the share of the way each step).
const float kWeightShift = 0.13f;
const float kWeightRate = 0.22f;
const float kWeightPull = 0.017f;
// A gear change takes this many steps.
const int kShiftSteps = 4;
// The engine's full push lasts up to this share of the top speed.
const float kPowerShare = 0.5f;
// The drag would meet the engine this far past the top speed, or the car would creep up to it for ever.
const float kSpare = 1.12f;

float Clamp(float value, float low, float high)
{
    return value < low ? low : (value > high ? high : value);
}

float Approach(float value, float target, float step)
{
    return value < target ? fminf(value + step, target) : fmaxf(value - step, target);
}

// The grip an axle has left across the car when it uses this share of it along.
float Left(float used)
{
    used = Clamp(used, 0.0f, 1.0f) * 0.8f;
    return sqrtf(1.0f - used * used);
}

// Fix16's cut to 14 bits.
float Cut(float value)
{
    return floorf(value * 16384.0f) / 16384.0f;
}

// The part of the weight that holds the driven wheels: the axle that spins first sets it.
float DrivenLoad(const CarSetup& s, float frontLoad)
{
    const float bias = s.mFrontDriveBias;
    return fminf(bias > 0.0f ? frontLoad / bias : 9.0f, bias < 1.0f ? (1.0f - frontLoad) / (1.0f - bias) : 9.0f);
}

void SetDrive(CarSetup& s, float drive)
{
    s.mDrive = drive;
    const float free = kSpare * s.mTopSpeed;
    s.mDrag = fmaxf(kPowerShare * drive / kSpare - kRolling, 0.0f) / (free * free);
    // Tyres to go with the engine: at rest they hold a little more than it gives, and the weight that leaves the front
    // axle is what makes a strong front-driven car spin its wheels.
    s.mTraction = fmaxf(kTraction, 1.05f * drive / DrivenLoad(s, s.mRear / (s.mFront + s.mRear)));
}

// How far the car comes in this many steps from a standstill at full gas.
float Way(const CarSetup& setup, int steps)
{
    CarMotion car = {};
    CarInput input = {};
    float way = 0.0f;
    for (int i = 0; i < steps; i++)
    {
        input.mGas = fminf(1.0f, 0.25f + 0.075f * (i + 1));
        Step(setup, car, input);
        way += car.mAlong;
    }
    return way;
}
} // namespace

OriginalRun::OriginalRun(const CarSpec& spec) : mTopSpeed(0.0f), mSteps(0), mWay(0.0f), mSpeed(0.0f), mPedal(0.0f)
{
    const int kLongest = 400;
    float way = 0.0f;
    for (int i = 1; i <= kLongest; i++)
    {
        Step(spec);
        way += mSpeed;
        if (mSpeed > mTopSpeed + 0.0002f)
        {
            mTopSpeed = mSpeed;
            mSteps = i;
            mWay = way;
        }
    }
}

void OriginalRun::Step(const CarSpec& spec)
{
    mPedal = fminf(mPedal + 0.25f, 5.0f);
    const int gear = mSpeed > spec.mGearSpeed[1] ? 2 : mSpeed > spec.mGearSpeed[0] ? 1 : 0;
    // The first gear is the one damage leaves alone.
    const float throttle = 0.2f * mPedal * (gear > 0 ? spec.mDamageFactor : 1.0f) * (spec.mTurbo && mPedal >= 3.0f ? 2.0f : 1.0f);
    const float torque = Cut(spec.mThrust * (0.5f + throttle)) * spec.mGear[gear];
    const float drag = 0.139f * mSpeed * (1.0f + spec.mRearEndStability);
    mSpeed = Cut(mSpeed + (torque - drag) / spec.mMass);
    if (mSpeed < 1.0f / 256.0f)
    {
        mSpeed = 0.0f;
    }
    mSpeed = fminf(Cut(mSpeed * (mSpeed <= 1.0f / 128.0f ? 0.9f : 0.97f)), spec.mTopSpeed);
}

CarSetup SetupFor(const CarSpec& spec)
{
    const OriginalRun original(spec);
    const float mass = fmaxf(spec.mMass, 1.0f);
    CarSetup s;
    s.mFront = fmaxf(spec.mFront, 0.12f);
    s.mRear = fmaxf(spec.mRear, 0.12f);
    const float base = s.mFront + s.mRear;
    s.mInertia = Clamp(spec.mInertia / mass, 0.8f * s.mFront * s.mRear, 1.6f * s.mFront * s.mRear);
    s.mFrontDriveBias = Clamp(spec.mFrontDriveBias, 0.0f, 1.0f);
    s.mTopSpeed = fmaxf(original.mTopSpeed, 0.02f);
    s.mReverseSpeed = fminf(spec.mGearSpeed[0], s.mTopSpeed);

    // Fast cars hold the road better, or they could not take a corner. The original's tyres push back in proportion to
    // the slip, (1 + turn in) at the front and (1 - turn in) * the rear end's stability behind, over the mass: about 0.12
    // for a common car, less for a heavy one.
    const float hold = (1.0f + spec.mTurnIn + (1.0f - spec.mTurnIn) * spec.mRearEndStability) / mass;
    s.mGrip = (0.012f + 0.065f * fminf(spec.mTopSpeed, 0.45f)) * Clamp(sqrtf(hold / 0.12f), 0.8f, 1.15f);
    s.mFrontGrip = 1.0f + 0.12f * Clamp(spec.mTurnIn, 0.0f, 1.0f);
    s.mRearGrip = 1.04f + 0.06f * Clamp(spec.mRearEndStability, 0.5f, 2.5f);
    s.mHandbrakeGrip = Clamp(0.2f + 0.2f * spec.mHandbrakeSlide, 0.22f, 0.36f);
    // The original's brakes at full pressure, front and rear, over the mass: a heavy car needs a longer way.
    s.mBrake = Clamp(0.165f * spec.mBrakeFriction * (0.8f + 0.2f * spec.mRearEndStability) / mass, 0.008f, 0.024f);
    // Nor does it slow down as soon without gas.
    s.mRollOut = Clamp(0.2f / mass, 0.005f, 0.022f);
    // At a crawl the car turns on a circle of a cell's radius, the original's tightest, or as its wheels allow.
    s.mLock = fminf(Clamp(0.42f + 0.3f * spec.mTurnRatio, 0.45f, 0.65f), atanf(base));
    s.mWheelRate = Clamp(1.05f / sqrtf(mass), 0.17f, 0.34f);

    s.mShift[0] = fminf(spec.mGearSpeed[0], 0.45f * s.mTopSpeed);
    s.mShift[1] = fminf(spec.mGearSpeed[1], 0.72f * s.mTopSpeed);
    s.mPowerSpeed = kPowerShare * s.mTopSpeed;
    // The original's push in reverse: full thrust in the first gear, whatever the damage.
    s.mReverseDrive = 0.6f * spec.mThrust * (spec.mTurbo ? 2.5f : 1.5f) * spec.mGear[0] / mass;
    // The engine's strength with which both cars have come as far a second after the original is at its top speed.
    const int kAfter = 30;
    const float way = original.mWay + kAfter * original.mTopSpeed;
    float low = 0.0f;
    float high = 0.04f;
    for (int i = 0; i < 14; i++)
    {
        const float middle = 0.5f * (low + high);
        SetDrive(s, middle);
        (Way(s, original.mSteps + kAfter) < way ? low : high) = middle;
    }
    SetDrive(s, high);
    return s;
}

void Step(const CarSetup& s, CarMotion& car, const CarInput& input)
{
    float along = car.mAlong;
    float side = car.mSide;
    float turn = car.mTurn;
    const float gas = input.mGas;
    const float brake = input.mBrake;

    // --- Steering. The wheels turn as far as the tyres can use at this speed, and into a slide on their own.
    const float speed = sqrtf(along * along + side * side);
    const float base = s.mFront + s.mRear;
    float lock = s.mLock;
    if (speed > 0.02f)
    {
        // Backwards the steered wheels trail, and the car would spin round once they slide: only what they hold. With the
        // rear locked they do all the turning, and a fast car would be round before the key is up.
        const float reach = along < 0.0f ? 0.6f : input.mHandbrake ? 1.0f : 1.5f;
        lock = fminf(lock, atanf(reach * s.mGrip * base / (speed * speed)));
    }
    const float rearSlip = side - turn * s.mRear;
    float slide = 0.0f;
    if (along > 0.04f && fabsf(rearSlip) > 0.01f)
    {
        slide = Clamp(atan2f(rearSlip, along), -0.6f, 0.6f) * (input.mHandbrake ? 0.25f : 0.7f);
    }
    const float wanted = Clamp(input.mSteer * lock + slide, -s.mLock, s.mLock);
    float wheels = Clamp(car.mWheels, -s.mLock, s.mLock);
    // A light car's wheels are at the lock in a tenth of a second, a bus's in a fifth; back they come faster.
    const bool returning = fabsf(wanted) < fabsf(wheels) || wanted * wheels < 0.0f;
    wheels = Approach(wheels, wanted, lock * s.mWheelRate * (returning ? 1.5f : 1.0f) + 0.2f * fabsf(slide));

    // --- Engine, brakes and drag, along the car.
    // What each axle carries, of the whole weight.
    const float frontLoad = Clamp(s.mRear / base + car.mWeight, 0.15f, 0.85f);
    const float rearLoad = 1.0f - frontLoad;
    const float frontBias = s.mFrontDriveBias;
    const int gear = along > s.mShift[1] ? 2 : along > s.mShift[0] ? 1 : 0;
    if (gear > car.mGear && gas > 0.0f)
    {
        car.mShifting = kShiftSteps;
    }
    // Down only well below the speed it went up at, or a car held there would change on every step.
    if (gear > car.mGear || (car.mGear > 0 && along < 0.85f * s.mShift[car.mGear - 1]))
    {
        car.mGear = gear;
    }
    float drive = 0.0f;
    if (gas > 0.0f)
    {
        drive = s.mDrive * gas * fminf(1.0f, s.mPowerSpeed / fmaxf(along, 0.001f));
        if (car.mShifting > 0)
        {
            drive *= 0.35f;
        }
    }
    else if (gas < 0.0f && along > -s.mReverseSpeed)
    {
        drive = s.mReverseDrive * gas;
    }
    car.mShifting -= car.mShifting > 0 ? 1 : 0;
    if (input.mHandbrake)
    {
        drive *= frontBias * 0.5f; // the rear wheels are locked
    }
    const float traction = s.mTraction * DrivenLoad(s, frontLoad);
    const float spin = Clamp(fabsf(drive) / traction - 1.0f, 0.0f, 1.0f);
    if (spin > 0.0f)
    {
        drive = (drive < 0.0f ? -traction : traction) * (1.0f - 0.12f * spin);
    }
    const float before = along;
    along += drive;
    along = Approach(along, 0.0f, kRolling + s.mDrag * along * along + (gas == 0.0f ? s.mRollOut * fabsf(along) : 0.0f));
    along = Approach(along, 0.0f, s.mBrake * brake + (input.mHandbrake ? 0.0045f : 0.0f));
    // The weight follows a moment late: to the front under the brakes, to the back under power.
    const float pull = (before - along) / kWeightPull;
    car.mWeight += (kWeightShift * Clamp(pull, -1.0f, 1.0f) - car.mWeight) * kWeightRate;

    // --- Tyres. Grip goes with the weight on them, less what the engine and the brakes use of it; sliding tyres hold less.
    const float driven = fabsf(drive) / s.mTraction;
    const float frontUsed = fmaxf(driven * frontBias / frontLoad, 0.85f * brake);
    const float rearUsed = fmaxf(driven * (1.0f - frontBias) / rearLoad, 0.75f * brake);
    const float frontLimit = s.mGrip * frontLoad * s.mFrontGrip * Left(frontUsed) * (1.0f - 0.12f * car.mFrontSlide);
    const float rearLimit = s.mGrip * rearLoad * s.mRearGrip * Left(rearUsed) * (1.0f - 0.12f * car.mRearSlide) *
        (input.mHandbrake ? s.mHandbrakeGrip : 1.0f);
    const float inertia = s.mInertia;
    const float sinWheels = sinf(wheels);
    const float cosWheels = cosf(wheels);
    float frontPush = 0.0f;
    float rearPush = 0.0f;
    // Each axle's push changes the other's slip: solved in turns.
    for (int i = 0; i < 6; i++)
    {
        const float oldRear = rearPush;
        const float rearLeft = side - turn * s.mRear;
        rearPush = Clamp(rearPush - rearLeft / (1.0f + s.mRear * s.mRear / inertia), -rearLimit, rearLimit);
        side += rearPush - oldRear;
        turn -= (rearPush - oldRear) * s.mRear / inertia;

        const float oldFront = frontPush;
        const float frontLeft = (side + turn * s.mFront) * cosWheels - along * sinWheels;
        frontPush = Clamp(frontPush - frontLeft / (1.0f + s.mFront * s.mFront / inertia), -frontLimit, frontLimit);
        side += (frontPush - oldFront) * cosWheels;
        turn += (frontPush - oldFront) * cosWheels * s.mFront / inertia;
    }
    car.mRearSlip = side - turn * s.mRear;
    car.mFrontSlip = (side + turn * s.mFront) * cosWheels - along * sinWheels;
    car.mFrontSlide = Clamp(fabsf(car.mFrontSlip) / 0.05f, 0.0f, 1.0f);
    car.mRearSlide = Clamp(fabsf(car.mRearSlip) / 0.05f, 0.0f, 1.0f);
    car.mSpin = spin;
    // Turned wheels scrub some speed off.
    along -= frontPush * sinWheels;
    // A car thrown round (a crash, a long slide) settles.
    if (fabsf(car.mRearSlip) > 0.01f)
    {
        // The farther round, the more: half a turn on the handbrake is held, not a spin.
        const float angle = Clamp(atan2f(fabsf(car.mRearSlip), fabsf(along)), 0.0f, 1.2f);
        turn *= 0.96f - 0.22f * angle;
    }

    // --- The top speed, and the last crawl to a stop.
    const float newSpeed = sqrtf(along * along + side * side);
    if (newSpeed > s.mTopSpeed)
    {
        const float cut = fmaxf(s.mTopSpeed, newSpeed * 0.97f) / newSpeed;
        along *= cut;
        side *= cut;
    }
    const bool held = brake > 0.0f || input.mHandbrake;
    if (gas == 0.0f && newSpeed < (held ? 0.009f : 0.003f) && fabsf(turn) < 0.02f)
    {
        along = side = turn = 0.0f;
    }
    car.mAlong = along;
    car.mSide = side;
    car.mTurn = turn;
    car.mWheels = wheels;
}
} // namespace PortDriving
