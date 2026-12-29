// VEHICLE HANDLING: MODERN beside the ORIGINAL (port/src/driving_model.cpp). The numbers are lines of nyc.gci with what
// the game makes of them, player at the wheel; the original's speeds were read from the running game (REG2_3D_DRIVEDBG=1).
#include "../src/driving_model.hpp"
#include <stdio.h>

using namespace PortDriving;

namespace
{
int sFailed;

void Check(bool ok, const char* pCar, const char* pWhat, float got, float wanted)
{
    if (!ok)
    {
        sFailed++;
        printf("%s: %s: %.4f, wanted %.4f\n", pCar, pWhat, got, wanted);
    }
}

struct Case
{
    const char* mName;
    CarSpec mSpec;
    float mSeen[4]; // the original in the game, 30, 60, 90 and 120 steps after its first move
};

const Case kCases[] = {
    {"Romero",
     {19.0571f, 1.88965f, 0.3125f, 0.21875f, 1.0f, 1.75f, 0.144958f, 0.449951f, 1.25f, 0.179993f, 0.151978f, 0.244995f,
      {0.549988f, 0.679993f, 1.0f}, {0.106995f, 0.164978f}, 1.0f, false},
     {0.1005f, 0.1512f, 0.1764f, 0.2331f}},
    {"Bug",
     {7.2763f, 0.504944f, 0.2547f, 0.15155f, 1.0f, 1.26495f, 0.299988f, 0.174988f, 1.5f, 0.649963f, 0.094971f, 0.234985f,
      {0.549988f, 0.625f, 1.0f}, {0.125f, 0.151978f}, 1.0f, false},
     {0.1162f, 0.1495f, 0.23f, 0.235f}},
    {"Bus",
     {34.6492f, 11.9018f, 0.859375f, 0.859375f, 0.5f, 2.0f, 0.25f, 0.649963f, 2.5f, 0.75f, 0.234985f, 0.214966f,
      {0.549988f, 0.75f, 1.0f}, {0.099976f, 0.16095f}, 1.0f, false},
     {0.0895f, 0.1417f, 0.1638f, 0.2089f}},
    {"Cop Car",
     {16.7471f, 1.62006f, 0.265625f, 0.265625f, 1.0f, 2.0f, 0.432983f, 0.399963f, 1.25f, 0.399963f, 0.149963f, 0.414978f,
      {0.549988f, 0.679993f, 1.0f}, {0.179993f, 0.289978f}, 1.0f, true},
     {0.1755f, 0.2744f, 0.3739f, 0.415f}},
};

float Gas(int step)
{
    return fminf(1.0f, 0.25f + 0.075f * step);
}

void SameSpeed(const Case& c)
{
    OriginalRun original(c.mSpec);
    const float top = original.mTopSpeed;
    original.mSpeed = original.mPedal = 0.0f;
    const CarSetup setup = SetupFor(c.mSpec);
    CarMotion car = {};
    float ways[2] = {};
    int moving = 0;
    for (int i = 1; i <= 240; i++)
    {
        original.Step(c.mSpec);
        CarInput input = {};
        input.mGas = Gas(i);
        Step(setup, car, input);
        ways[0] += original.mSpeed;
        ways[1] += car.mAlong;
        if (original.mSpeed > 0.0f && moving++ % 30 == 0 && moving > 1 && moving < 150)
        {
            const float seen = c.mSeen[moving / 30 - 1];
            Check(fabsf(original.mSpeed - seen) < 0.012f, c.mName, "the original's speed", original.mSpeed, seen);
        }
    }
    Check(fabsf(car.mAlong - top) < 0.002f, c.mName, "top speed", car.mAlong, top);
    Check(fabsf(ways[1] - ways[0]) < 0.02f * ways[0], c.mName, "way in 8 seconds", ways[1], ways[0]);
    // Backwards as well.
    car = CarMotion{};
    for (int i = 0; i < 120; i++)
    {
        CarInput input = {};
        input.mGas = -1.0f;
        Step(setup, car, input);
    }
    Check(fabsf(car.mAlong + setup.mReverseSpeed) < 0.008f, c.mName, "reverse", car.mAlong, -setup.mReverseSpeed);
}

void Turns(const Case& c)
{
    const CarSetup setup = SetupFor(c.mSpec);
    CarMotion car = {};
    car.mAlong = setup.mTopSpeed;
    car.mGear = 2;
    CarInput input = {};
    input.mGas = 1.0f;
    input.mSteer = 1.0f;
    float heading = 0.0f;
    float slip = 0.0f;
    int quarter = 0;
    for (int i = 1; i <= 90; i++)
    {
        Step(setup, car, input);
        heading += car.mTurn;
        slip = fmaxf(slip, fabsf(atan2f(car.mSide, car.mAlong)));
        if (!quarter && heading > 1.5708f)
        {
            quarter = i;
        }
    }
    Check(quarter > 6 && quarter < 28, c.mName, "steps to a right angle", static_cast<float>(quarter), 27.0f);
    Check(slip < 0.6f, c.mName, "slip in a held turn", slip, 0.6f);
    input.mSteer = 0.0f;
    for (int i = 0; i < 12; i++)
    {
        Step(setup, car, input);
    }
    Check(fabsf(car.mTurn) < 0.01f, c.mName, "turn after letting go", car.mTurn, 0.0f);
}

// The brakes' way from the same speed.
float BrakeWay(const CarSpec& spec)
{
    const CarSetup setup = SetupFor(spec);
    CarMotion car = {};
    car.mAlong = 0.2f;
    float way = 0.0f;
    for (int i = 0; i < 200; i++)
    {
        CarInput input = {};
        input.mBrake = 1.0f;
        Step(setup, car, input);
        way += car.mAlong;
    }
    return way;
}

// The same car with twice the mass: slower off the line, a longer way to stop.
void Mass()
{
    CarSpec light = kCases[0].mSpec;
    CarSpec heavy = light;
    heavy.mMass *= 2.0f;
    heavy.mInertia *= 2.0f;
    CarMotion cars[2] = {};
    const CarSetup setups[2] = {SetupFor(light), SetupFor(heavy)};
    for (int i = 1; i <= 30; i++)
    {
        CarInput input = {};
        input.mGas = Gas(i);
        Step(setups[0], cars[0], input);
        Step(setups[1], cars[1], input);
    }
    Check(cars[1].mAlong < 0.75f * cars[0].mAlong, "twice the mass", "speed after a second", cars[1].mAlong, cars[0].mAlong);
    Check(BrakeWay(heavy) > 1.3f * BrakeWay(light), "twice the mass", "way to stop", BrakeWay(heavy), BrakeWay(light));
}
} // namespace

int main()
{
    for (const Case& c : kCases)
    {
        SameSpeed(c);
        Turns(c);
    }
    Mass();
    printf(sFailed ? "test_driving: %d failed\n" : "test_driving: ok\n", sFailed);
    return sFailed ? 1 : 0;
}
