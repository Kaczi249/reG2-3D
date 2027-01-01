// reG2-3D: the rules of the VR controls (port/vr/vr_logic.cpp).
#include "../3D/gun_swing.hpp"
#include "../vr/grip_check.hpp"
#include "../vr/hand_fit.hpp"
#include "../vr/vr_arm.hpp"
#include "../vr/vr_logic.hpp"

#include <math.h>
#include <stdio.h>

using namespace PortVR;

static int sFailed;
#define CHECK(what)                                                                                                    \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(what))                                                                                                   \
        {                                                                                                              \
            printf("line %d: %s\n", __LINE__, #what);                                                                  \
            sFailed++;                                                                                                 \
        }                                                                                                              \
    } while (0)

static bool Near(float a, float b, float by = 1e-3f)
{
    return fabsf(a - b) < by;
}

static bool Near(const Vec& a, const Vec& b, float by = 1e-3f)
{
    return Length(Sub(a, b)) < by;
}

static Vec OnRim(float angle, float radius)
{
    return {cosf(angle) * radius, sinf(angle) * radius, 0.0f};
}

static void TestPoses()
{
    CHECK(Near(Turn(YawTurn(1.5707963f), {0, 0, -1}), {-1, 0, 0})); // a quarter to the left looks left
    CHECK(Near(YawOf(YawTurn(0.7f)), 0.7f));
    const Pose origin = {{1, 2, 3}, YawTurn(0.6f)};
    const Pose pose = {{-0.4f, 1.1f, 0.3f}, Mul(YawTurn(-0.2f), Facing({0.1f, 0.5f, -1.0f}, {0, 1, 0}))};
    const Pose back = Absolute(origin, Relative(origin, pose));
    CHECK(Near(back.mAt, pose.mAt));
    CHECK(Near(Turn(back.mTurn, {0, 0, -1}), Turn(pose.mTurn, {0, 0, -1})));
    // Every way round, through all the branches of the matrix to quaternion change.
    for (int i = 0; i < 64; i++)
    {
        const float a = static_cast<float>(i) * 0.41f, b = static_cast<float>(i) * 0.77f;
        const Vec ahead = Unit({sinf(a) * cosf(b), sinf(b), cosf(a) * cosf(b)});
        const Quat q = Facing(ahead, {0, 1, 0});
        CHECK(Near(Turn(q, {0, 0, -1}), ahead, 2e-3f));
        CHECK(Turn(q, {0, 1, 0}).y > -1e-3f);
        CHECK(Near(Turn(q, {1, 0, 0}).y, 0.0f, 2e-3f));
    }
}

// The handbrake: taken at its grip, pulled, let go.
static void TestBrake()
{
    const float length = 0.17f, turn = 0.45f, dt = 1.0f / 72.0f;
    BrakeLever lever;
    const auto at = [length](float a) { return Vec{cosf(a) * length, sinf(a) * length, 0.0f}; };
    const bool none[2] = {false, false}, right[2] = {false, true};
    Vec hand[2] = {{0.0f, 0.6f, 0.4f}, {length, 0.30f, 0.0f}};
    // A hand closed too far away does not take it, nor by coming near afterwards.
    CHECK(!lever.Update(hand, right, right, length, turn, dt));
    hand[1] = at(0.0f);
    CHECK(!lever.Update(hand, none, right, length, turn, dt) && lever.Hand() == -1);
    // Taken a little off the grip it does not jump.
    hand[1] = at(0.10f);
    CHECK(lever.Update(hand, right, right, length, turn, dt));
    CHECK(lever.Hand() == 1 && Near(lever.Pulled(), 0.0f, 0.001f) && !lever.On());
    hand[1] = at(0.10f + turn * 0.5f);
    CHECK(!lever.Update(hand, none, right, length, turn, dt));
    CHECK(Near(lever.Pulled(), 0.5f, 0.01f) && lever.On() && lever.Notch() == 3);
    // Past its end and back: it comes down at once, and brakes until it is most of the way down.
    hand[1] = at(0.10f + turn + 0.5f);
    lever.Update(hand, none, right, length, turn, dt);
    CHECK(Near(lever.Pulled(), 1.0f, 0.001f));
    hand[1] = at(0.60f + turn * 0.30f);
    lever.Update(hand, none, right, length, turn, dt);
    CHECK(Near(lever.Pulled(), 0.30f, 0.01f) && lever.On());
    hand[1] = at(0.60f + turn * 0.10f);
    lever.Update(hand, none, right, length, turn, dt);
    CHECK(!lever.On());
    // Let go, it falls back and brakes no more.
    hand[1] = at(0.60f + turn);
    lever.Update(hand, none, right, length, turn, dt);
    CHECK(lever.On());
    lever.Update(hand, none, none, length, turn, dt);
    CHECK(lever.Hand() == -1 && !lever.On());
    for (int i = 0; i < 60; i++)
    {
        lever.Update(hand, none, none, length, turn, dt);
    }
    CHECK(lever.Pulled() == 0.0f);
}

static void TestWheel()
{
    const float r = 0.18f, dt = 1.0f / 72.0f;
    SteeringWheel wheel;
    bool hold[2] = {false, false};
    Vec hand[2] = {OnRim(3.14159f, r), OnRim(0.0f, r)};
    CHECK(!wheel.Update(hand, hold, r, dt));
    hold[0] = hold[1] = true;
    CHECK(wheel.Update(hand, hold, r, dt));
    CHECK(wheel.Held(0) && wheel.Held(1));
    // A quarter turn to the right: the right hand goes down, the left hand up, through the +-pi seam.
    for (int i = 1; i <= 90; i++)
    {
        const float a = static_cast<float>(i) * 0.01745329f;
        hand[0] = OnRim(3.14159f - a, r);
        hand[1] = OnRim(-a, r);
        wheel.Update(hand, hold, r, dt);
    }
    CHECK(Near(wheel.Angle(), 1.5707f, 0.01f));
    CHECK(Near(WrapAngle(wheel.RimAngle(1) + 1.5707f), 0.0f, 0.02f)); // the hand is still on the same spot of the rim
    // Past the stop and back: it comes off the stop at once.
    for (int i = 91; i <= 170; i++)
    {
        const float a = static_cast<float>(i) * 0.01745329f;
        hand[0] = OnRim(3.14159f - a, r);
        hand[1] = OnRim(-a, r);
        wheel.Update(hand, hold, r, dt);
    }
    CHECK(Near(wheel.Steer(), 1.0f));
    CHECK(wheel.Lock() < 170.0f * 0.01745329f);
    CHECK(Near(WrapAngle(wheel.RimAngle(1) + 170.0f * 0.01745329f), 0.0f, 0.02f));
    hand[0] = OnRim(3.14159f - 2.8f, r);
    hand[1] = OnRim(-2.8f, r);
    wheel.Update(hand, hold, r, dt);
    CHECK(wheel.Steer() < 0.95f);
    // Let go, it returns.
    hold[0] = hold[1] = false;
    for (int i = 0; i < 100; i++)
    {
        wheel.Update(hand, hold, r, dt);
    }
    CHECK(Near(wheel.Angle(), 0.0f));
    // A hand squeezed away from the rim does not take it by coming near.
    hand[0] = {-0.6f, 0.0f, 0.0f};
    hold[0] = true;
    wheel.Update(hand, hold, r, dt);
    hand[0] = OnRim(3.14159f, r);
    wheel.Update(hand, hold, r, dt);
    CHECK(!wheel.Held(0));
    // One that strays off loses it.
    hold[0] = false;
    wheel.Update(hand, hold, r, dt);
    hold[0] = true;
    wheel.Update(hand, hold, r, dt);
    CHECK(wheel.Held(0));
    hand[0].z = 0.5f;
    wheel.Update(hand, hold, r, dt);
    CHECK(!wheel.Held(0));
}

static void TestSteerFeel()
{
    const float dt = 1.0f / 72.0f, lock = 2.36f, degree = 0.01745329f, play = 6.0f * degree;
    SteerFeel feel;
    const auto settle = [&](float angle, float fast, float calm = 1.0f) {
        for (int i = 0; i < 120; i++)
        {
            feel.Update(angle, lock, fast, dt, play, calm);
        }
        return feel.Now();
    };
    // A hand that trembles within the play steers nothing.
    for (int i = 0; i < 72; i++)
    {
        CHECK(feel.Update(5.9f * degree * sinf(static_cast<float>(i)), lock, 0.0f, dt, play) == 0.0f);
    }
    // And nothing jumps at its edge.
    CHECK(settle(6.5f * degree, 0.0f) < 0.004f);
    settle(0.0f, 0.0f);
    // A jerk to the stop: not there at once, there within half a second, and never past it.
    CHECK(feel.Update(lock, lock, 0.0f, dt, play) < 0.05f);
    for (int i = 0; i < 40; i++)
    {
        CHECK(feel.Update(1.4f * lock, lock, 0.0f, dt, play) <= 1.0f);
    }
    CHECK(feel.Now() > 0.95f);
    CHECK(settle(lock, 1.0f) > 0.99f);        // the whole turn at full speed too
    CHECK(settle(lock, 1.0f, 0.6f) > 0.99f); // and in a car that answers sharply
    // The same to both sides, gentler the faster he drives and in such a car, and more with every step of the wheel.
    const float slow = settle(30.0f * degree, 0.0f), quick = settle(30.0f * degree, 1.0f), calm = settle(30.0f * degree, 0.0f, 0.75f);
    CHECK(slow > 0.10f && slow < 0.15f && quick > 0.06f && quick < slow * 0.8f && calm > slow * 0.7f && calm < slow * 0.9f);
    // A turn past the play is felt, and at once: half of it within a twentieth of a second.
    const float little = settle(12.0f * degree, 0.0f);
    CHECK(little > 0.015f && little < 0.04f);
    settle(0.0f, 0.0f);
    for (int i = 0; i < 4; i++)
    {
        feel.Update(12.0f * degree, lock, 0.0f, dt, play);
    }
    CHECK(feel.Now() > little * 0.45f);
    CHECK(Near(settle(-30.0f * degree, 0.0f), -slow, 0.002f));
    float was = 0.0f;
    for (int angle = 15; angle <= 135; angle += 10)
    {
        const float now = settle(static_cast<float>(angle) * degree, 0.5f);
        CHECK(now > was && now - was < 0.15f);
        was = now;
    }
    CHECK(settle(0.0f, 0.5f) == 0.0f);
    // The Schmidt's own curve: more than the others at the edge of the play, less past it at speed, the whole turn at the stop, and
    // never less for more of the wheel.
    const auto light = [&](float angle, float fast) {
        for (int i = 0; i < 240; i++)
        {
            feel.Update(angle * degree, lock, fast, dt, play, 1.0f, 1.0f);
        }
        return feel.Now();
    };
    CHECK(light(9.0f, 0.75f) > settle(9.0f * degree, 0.75f) * 1.3f);
    CHECK(light(80.0f, 0.75f) < settle(80.0f * degree, 0.75f) * 0.80f);
    CHECK(light(135.0f, 1.0f) > 0.99f);
    CHECK(light(6.1f, 0.5f) < 0.004f);
    for (const float fast : {0.0f, 0.5f, 1.0f})
    {
        was = 0.0f;
        for (int angle = 7; angle <= 135; angle += 4)
        {
            const float now = light(static_cast<float>(angle), fast);
            CHECK(now > was);
            was = now;
        }
    }
    CHECK(light(0.0f, 0.5f) == 0.0f);
    // Without any play the first degree counts.
    for (int i = 0; i < 120; i++)
    {
        feel.Update(1.0f * degree, lock, 0.0f, dt, 0.0f);
    }
    CHECK(feel.Now() > 0.002f);
}

// The eyes' size: a card that takes `full` milliseconds for whole pictures at 90 a second.
static void TestEyeScale()
{
    const float period = 1000.0f / 90.0f;
    const auto run = [&](EyeScale& eyes, float full, float cpu, float seconds, int* pChanges = nullptr) {
        for (int i = 0; i < static_cast<int>(seconds * 90.0f); i++)
        {
            const bool changed = eyes.Update(full * (0.25f + 0.75f * eyes.Now() * eyes.Now()), cpu, period);
            if (pChanges)
            {
                *pChanges += changed;
            }
        }
        return eyes.Now();
    };
    EyeScale easy;
    CHECK(run(easy, 7.0f, 4.0f, 10.0f) == 1.0f);
    EyeScale heavy;
    CHECK(run(heavy, 12.0f, 4.0f, 3.0f) < 0.90f && heavy.Now() >= EyeScale::kLeast);
    int changes = 0;
    run(heavy, 12.0f, 4.0f, 60.0f, &changes);
    CHECK(changes <= 4); // it settles
    CHECK(run(heavy, 5.0f, 4.0f, 60.0f) == 1.0f); // and comes back
    EyeScale worst;
    CHECK(run(worst, 40.0f, 4.0f, 20.0f) == EyeScale::kLeast);
    EyeScale waits; // the processor is the slow one
    CHECK(run(waits, 12.0f, 14.0f, 10.0f) == 1.0f);
    CHECK(!waits.Update(0.0f, 1.0f, period) && !waits.Update(5.0f, 1.0f, 0.0f));
}

// The arm: the rest pose's measures (assets/models/peds), the hand turned every way a hand turns.
static void TestArm()
{
    namespace A = PortVRArm;
    const float kFore[3][3] = {{0.0f, 0.24f, -0.11f}, {0.0f, 0.30f, -0.09f}, {0.05f, 0.20f, -0.04f}}; // before the body, high, at the hip
    for (int side = 0; side < 2; side++)
    {
        const float s = side ? -1.0f : 1.0f;
        for (const float* pAt : kFore)
        {
            A::Arm arm;
            arm.mRight = side == 1;
            arm.mShoulder = {0.0525f * s, 0.3252f, 0.0f};
            arm.mUpper = 0.0707f;
            arm.mFore = 0.055f;
            arm.mWrist = {(0.045f + pAt[0]) * s, pAt[1], pAt[2]};
            // The fingers ahead, the thumb up.
            arm.mHand = {{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, -1.0f, 0.0f}};
            const A::Solved done = A::Solve(arm);
            const float upper = A::Length(done.mElbow - done.mShoulder) / arm.mUpper;
            CHECK(upper > 0.70f && upper < 1.30f); // the wrist's straightness goes before the upper arm's length
            CHECK(fabsf(A::Length(arm.mWrist - done.mElbow) - arm.mFore) < 1e-4f && done.mStretch == 1.0f);
            CHECK(done.mElbow.y < done.mShoulder.y && done.mElbow.x * s > 0.030f); // down, and beside the ribs
            CHECK(fabsf(done.mTwist) < 1.0f && done.mBend < 0.75f);
            // The bones' axes are turns, not mirrors, and the elbow folds forwards.
            CHECK(A::Dot(A::Cross(done.mFore.x, done.mFore.y), done.mFore.z) > 0.999f);
            CHECK(A::Dot(A::Cross(done.mUpper.x, done.mUpper.y), done.mUpper.z) > 0.999f);
            CHECK(A::Dot(done.mFore.y * -1.0f, done.mUpper.z) < 1e-3f);
            // A little turn of the hand moves the elbow a little.
            for (int step = 1; step <= 40; step++)
            {
                A::Arm turned = arm;
                const float roll = 0.035f * static_cast<float>(step);
                turned.mHand.x = A::About(arm.mHand.x, arm.mHand.y, roll);
                turned.mHand.z = A::About(arm.mHand.z, arm.mHand.y, roll);
                A::Arm last = arm;
                last.mHand.x = A::About(arm.mHand.x, arm.mHand.y, roll - 0.035f);
                last.mHand.z = A::About(arm.mHand.z, arm.mHand.y, roll - 0.035f);
                CHECK(A::Length(A::Solve(turned).mElbow - A::Solve(last).mElbow) < 0.012f);
                // However the hand is turned, its skin is not wrung: the forearm takes what is too much (turn 1184).
                const A::Solved now = A::Solve(turned);
                CHECK(fabsf(A::Detail::TwistOn(turned.mHand, now.mFore.y, now.mFore.x)) < 0.62f);
            }
        }
    }
    // Out of reach the arm is straight and the hand still where it is.
    A::Arm reaching;
    reaching.mShoulder = {0.0525f, 0.3252f, 0.0f};
    reaching.mUpper = 0.0707f;
    reaching.mFore = 0.055f;
    reaching.mWrist = {0.0525f, 0.3252f, -0.20f};
    reaching.mHand = {{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, -1.0f, 0.0f}};
    const A::Solved reached = A::Solve(reaching);
    CHECK(reached.mStretch > 1.0f && reached.mStretch < 1.5f && reached.mBend < 0.2f);
}

static void TestMagazine()
{
    Magazine mag;
    const ReloadMode manual = kReloadManual;
    mag.Update(0, 50, manual, 0.03f);
    CHECK(mag.Rounds() == 12 && mag.Belt() == 38 && mag.CanFire(manual));
    for (int left = 49; left >= 38; left--)
    {
        mag.Update(0, left, manual, 0.03f);
    }
    CHECK(mag.Rounds() == 0 && !mag.CanFire(manual) && mag.CanFire(kReloadAuto));
    CHECK(mag.Eject(manual) && !mag.In() && !mag.Pull());
    CHECK(!mag.Insert());
    CHECK(mag.Take() && !mag.Take());
    CHECK(mag.Insert() && mag.Rounds() == 12 && mag.CanFire(manual));
    // A half full one thrown out loses no rounds.
    mag.Update(0, 33, manual, 0.03f);
    CHECK(mag.Rounds() == 7);
    CHECK(mag.Eject(manual) && mag.Belt() == 33);
    CHECK(mag.Take() && mag.Insert() && mag.Rounds() == 12);
    // Another gun and back: each keeps its own.
    mag.Update(1, 20, manual, 0.03f);
    CHECK(mag.Rounds() == 20 && mag.Belt() == 0 && !(mag.Eject(kReloadSimple)));
    mag.Update(0, 33, manual, 0.03f);
    CHECK(mag.Rounds() == 12);
    // Never more loaded than there is.
    mag.Update(0, 5, manual, 0.03f);
    CHECK(mag.Rounds() <= 5);
    // Pulled out with the hand it keeps its rounds, and goes back in with them.
    Magazine pulled;
    pulled.Update(1, 60, manual, 0.03f);
    pulled.Update(1, 40, manual, 0.03f);
    CHECK(pulled.Rounds() == 10 && !pulled.EjectEmpty(manual) && pulled.Pull() && !pulled.In() && pulled.InHand() && !pulled.Pull());
    CHECK(!pulled.CanFire(manual) && pulled.Belt() == 40 && pulled.Insert() && pulled.Rounds() == 10);
    // A fresh one goes in over the old one.
    CHECK(pulled.Take() && pulled.Insert() && pulled.Rounds() == 30 && pulled.CanFire(manual));
    // The last round: the trigger throws the empty one out, and the button alone brings the next.
    pulled.Update(1, 10, manual, 0.03f);
    CHECK(pulled.Rounds() == 0 && pulled.EjectEmpty(manual) && !pulled.In() && !pulled.EjectEmpty(manual));
    CHECK(pulled.Eject(manual) && !pulled.CanFire(manual));
    for (int i = 0; i < 60; i++)
    {
        pulled.Update(1, 10, manual, 0.03f);
    }
    CHECK(pulled.CanFire(manual) && pulled.Rounds() == 10 && pulled.Belt() == 0);
    // Nothing on the belt: the second press has nothing to bring.
    CHECK(pulled.Eject(manual));
    pulled.Update(1, 0, manual, 0.03f);
    CHECK(!pulled.Eject(manual) && !pulled.Take());
    // The simple change.
    Magazine simple;
    simple.Update(6, 20, kReloadSimple, 0.03f);
    simple.Update(6, 17, kReloadSimple, 0.03f);
    CHECK(simple.Rounds() == 3 && simple.Eject(kReloadSimple) && !simple.CanFire(kReloadSimple));
    for (int i = 0; i < 60; i++)
    {
        simple.Update(6, 17, kReloadSimple, 0.03f);
    }
    CHECK(simple.Rounds() == 6 && simple.CanFire(kReloadSimple));
    // A rocket that has been fired is gone: nothing is left in the tube to throw out, and the next one goes in.
    Magazine rocket;
    rocket.Update(2, 4, manual, 0.03f);
    CHECK(rocket.In() && rocket.Rounds() == 1);
    rocket.Update(2, 3, manual, 0.03f);
    CHECK(!rocket.In() && !rocket.CanFire(manual) && !rocket.EjectEmpty(manual) && !rocket.Pull());
    CHECK(rocket.Take() && rocket.Insert() && rocket.In() && rocket.CanFire(manual));
    // The flamethrower's empty tank comes off.
    Magazine flames;
    flames.Update(8, 150, manual, 0.03f);
    flames.Update(8, 50, manual, 0.03f);
    CHECK(flames.Rounds() == 0 && flames.In() && flames.EjectEmpty(manual) && !flames.In() && flames.Take() && flames.Insert() && flames.Rounds() == 50);
    // The fists and what is thrown have none.
    Magazine none;
    none.Update(-1, 0, manual, 0.03f);
    CHECK(none.CanFire(manual) && !none.Eject(manual) && !none.Take());
    none.Update(5, 3, manual, 0.03f);
    CHECK(none.CanFire(manual));
}

static void TestWell()
{
    const Pose gun = {{0.2f, -0.3f, -0.4f}, {}};
    const Vec up = {0.0f, 1.0f, 0.0f}, ahead = {0.0f, 0.0f, -1.0f};
    const int guns[] = {0, 1, 2, 6, 8, 9, 10};
    for (int weapon : guns)
    {
        const MagazineWell& well = WellOf(weapon);
        const Vec mouth = Add(gun.mAt, well.mMouth);
        CHECK(MagazineSize(weapon) > 0 && fabsf(Length(well.mWay) - 1.0f) < 0.01f);
        // A hand that has the magazine right under the opening reaches it, one a hand's breadth further down does not.
        Vec way;
        const Vec under = Sub(mouth, Scale(well.mWay, well.mTip));
        CHECK(ToWell(gun, weapon, under, well.mWay, ahead, &way) && Length(way) < 0.02f);
        CHECK(ToWell(gun, weapon, Sub(under, Scale(well.mWay, 0.08f)), well.mWay, ahead, &way) && Length(way) > kWellReach);
        // Beside the fist that holds the gun is not at its opening any more.
        CHECK(!ToWell(gun, weapon, Add(gun.mAt, {-0.12f, 0.0f, 0.02f}), up, ahead, &way) || Length(way) > kWellReach);
        // Upside down it does not go in, where that tells.
        CHECK(ToWell(gun, weapon, under, Scale(well.mWay, -1.0f), ahead, &way) != well.mTurned);
        // The one that is in is taken by the part that stands out.
        CHECK(FromMagazine(gun, weapon, Sub(mouth, Scale(well.mWay, 0.5f * well.mHangs))) < 0.001f);
        CHECK(FromMagazine(gun, weapon, Sub(mouth, Scale(well.mWay, well.mHangs + 0.12f))) > kWellPull);
    }
    CHECK(kWellReach < kWellGuide);
    // It goes with the gun: turned a quarter to the left the well is on the other axis.
    Vec way;
    const Pose turned = {{}, YawTurn(1.5707963f)};
    const Vec at = Turn(turned.mTurn, WellOf(1).mMouth);
    CHECK(ToWell(turned, 1, Sub(at, {0.0f, WellOf(1).mTip, 0.0f}), up, Turn(turned.mTurn, ahead), &way) && Length(way) < 0.02f);
    // The rocket goes in from behind, its nose ahead: the opening is behind the fist, and it comes out the same way.
    const MagazineWell& tube = WellOf(2);
    CHECK(tube.mMouth.z > 0.25f && tube.mWay.z < -0.99f && LiesIn(tube).z < -0.99f);
    CHECK(WayOut(gun, 2).z > 0.99f && MiddleIn(gun, 2).z < Add(gun.mAt, tube.mMouth).z - 0.05f);
    const Vec behind = Sub(Add(gun.mAt, tube.mMouth), Scale(tube.mWay, tube.mTip));
    CHECK(behind.z > gun.mAt.z + 0.35f);
    CHECK(ToWell(gun, 2, behind, Unit({0.0f, 1.0f, -0.5f}), ahead, &way) && !ToWell(gun, 2, behind, Unit({0.0f, 1.0f, 0.5f}), ahead, &way));
    // The flamethrower's tank lies along the barrel and comes off downwards.
    CHECK(LiesIn(WellOf(8)).z < -0.99f && WayOut(gun, 8).y < -0.99f && WayOut(gun, 0).y < 0.0f && LiesIn(WellOf(1)).y > 0.99f);
    // Nothing goes into a fist.
    CHECK(WellOf(-1).mTip == 0.0f && WellOf(5).mHangs == 0.0f);
}

static void TestBody()
{
    const Pose head = {{0.3f, 0.1f, -0.2f}, {}};
    CHECK(HolsterAt(Add(head.mAt, {0.24f, -0.70f, 0.0f}), head, 0.0f) == kHipRight);
    CHECK(HolsterAt(Add(head.mAt, {0.17f, -0.05f, 0.2f}), head, 0.0f) == kBack);
    CHECK(HolsterAt(Add(head.mAt, {-0.17f, -0.62f, -0.10f}), head, 0.0f) == kBelt);
    CHECK(HolsterAt(Add(head.mAt, {-0.12f, -0.36f, -0.12f}), head, 0.0f) == kChest);
    CHECK(HolsterAt(Add(head.mAt, {0.2f, -0.3f, -0.6f}), head, 0.0f) == kNoHolster);
    // The belt goes all round, below the chest and within an easy reach.
    CHECK(AtBelt(Add(head.mAt, {-0.17f, -0.62f, -0.10f}), head, 0.0f) && AtBelt(Add(head.mAt, {0.30f, -0.80f, 0.10f}), head, 0.0f));
    CHECK(!AtBelt(Add(head.mAt, {0.0f, -0.25f, -0.35f}), head, 0.0f) && !AtBelt(Add(head.mAt, {0.0f, -0.6f, -0.6f}), head, 0.0f));
    // The hip turns with the torso: a quarter to the left puts it ahead (-z becomes the left).
    CHECK(HolsterAt(Add(head.mAt, {0.0f, -0.72f, -0.24f}), head, 1.5707963f) == kHipRight);

    Swing swing;
    const Vec away = {0, 0, -1};
    CHECK(!swing.Update({0, 0, -1.0f}, away, 0.014f));
    CHECK(swing.Update({0, 0, -2.5f}, away, 0.014f));
    CHECK(!swing.Update({0, 0, -3.0f}, away, 0.014f));      // still the same blow
    CHECK(!swing.Update({0, 0, 0}, away, 0.3f));
    CHECK(!swing.Update({0, 0, 2.5f}, away, 0.014f));       // drawing it back is none
    CHECK(swing.Update({0, 0, -2.5f}, away, 0.014f));

    StickTurn turn;
    CHECK(Near(turn.Update(0.9f, 30, 0.014f), -0.5236f));
    CHECK(turn.Update(0.9f, 30, 0.014f) == 0.0f);
    CHECK(turn.Update(0.0f, 30, 0.014f) == 0.0f);
    CHECK(turn.Update(-0.9f, 45, 0.014f) > 0.78f);
    CHECK(turn.Update(-0.9f, 0, 0.1f) > 0.0f);

    CHECK(FollowYaw(0.0f, 0.3f, false, 1.0f) == 0.0f);
    CHECK(Near(FollowYaw(0.0f, 1.5f, false, 2.0f), 1.15f, 0.01f));
    CHECK(Near(FollowYaw(3.0f, -3.0f, true, 2.0f), -3.0f, 0.01f)); // the short way round
    CHECK(Near(Leash({0, 0, 0}, {1, 5, 0}, 0.3f), {0.7f, 0, 0}));
    CHECK(Near(Leash({0, 0, 0}, {0.2f, 5, 0}, 0.3f), {0, 0, 0}));

    HandInput input;
    CHECK(FingersFor(input, false).mOpen[0] > 0.9f);
    input.mSqueeze = input.mTrigger = 1.0f;
    input.mTriggerTouch = input.mThumbTouch = true;
    const Fingers fist = FingersFor(input, false);
    for (int i = 0; i < 5; i++)
    {
        CHECK(fist.mOpen[i] < -0.7f && fist.mOpen[i] >= -1.01f);
    }
}

static void TestThrow()
{
    const float dt = 1.0f / 90.0f;
    Throwing hand;
    Vec out;
    CHECK(!hand.LetGo(&out)); // nothing is known of it yet
    for (int i = 0; i < 40; i++)
    {
        hand.Feed({0.0f, 0.0f, -1.0f}, dt);
    }
    CHECK(!hand.LetGo(&out)); // a hand on its way somewhere
    // A swing, let go of three frames after its fastest part: the fastest part counts.
    for (int i = 0; i < 6; i++)
    {
        hand.Feed({0.0f, 1.0f, -5.0f}, dt);
    }
    for (int i = 0; i < 3; i++)
    {
        hand.Feed({0.0f, -1.0f, -1.0f}, dt);
    }
    CHECK(hand.LetGo(&out));
    CHECK(Near(Length(out), sqrtf(26.0f) * Throwing::kGain, 0.01f));
    CHECK(out.z < 0.0f && out.y > 0.2f * -out.z && Near(out.x, 0.0f));
    // The hand comes to rest: the swing is over.
    for (int i = 0; i < 20; i++)
    {
        hand.Feed({}, dt);
    }
    CHECK(!hand.LetGo(&out));
    // However hard, no further than an arm throws; and never at his own feet for want of force.
    hand.Feed({30.0f, 0.0f, 0.0f}, dt);
    CHECK(hand.LetGo(&out) && Near(Length(out), Throwing::kFastest, 0.01f));
    hand.Reset();
    hand.Feed({0.0f, 0.0f, -1.8f}, dt);
    CHECK(hand.LetGo(&out) && Near(Length(out), Throwing::kSlowest, 0.01f));
    const Vec lob = Throwing::Lob({0.0f, 0.0f, -1.0f});
    CHECK(Near(Length(lob), Throwing::kLob, 0.01f) && lob.y > 0.0f && lob.z < 0.0f);
}

static void TestCarry()
{
    bool has[Carry::kTypes] = {};
    Carry carry;
    CHECK(carry.Step(-1, has, false) == -1);
    CHECK(!carry.Draw()); // nothing to draw
    has[0] = has[6] = true;
    // The wheel's choice goes into the holster while the hands are empty.
    CHECK(carry.Step(6, has, false) == -1 && carry.Weapon() == 6 && !carry.Drawn());
    CHECK(carry.Draw() && !carry.Draw());
    CHECK(carry.Step(-1, has, false) == 6);
    CHECK(carry.Step(6, has, false) == 6);
    // Another one chosen with a gun drawn is in the hand at once.
    CHECK(carry.Step(0, has, false) == 0 && carry.Drawn());
    CHECK(carry.Stow());
    CHECK(carry.Step(0, has, false) == -1 && carry.Weapon() == 0);
    CHECK(carry.Step(-1, has, false) == -1 && carry.Weapon() == 0); // it stays there
    // Round the weapons he has, the fists left out, the gun where it was.
    CHECK(carry.Next(1, has) && carry.Weapon() == 6 && !carry.Drawn());
    CHECK(carry.Next(1, has) && carry.Weapon() == 0);
    CHECK(carry.Next(-1, has) && carry.Weapon() == 6);
    // The fists chosen put the gun away.
    carry.Draw();
    CHECK(carry.Step(-1, has, false) == 6);
    CHECK(carry.Step(-1, has, false) == -1 && carry.Weapon() == 6 && !carry.Drawn());
    // The last round.
    carry.Draw();
    CHECK(carry.Step(-1, has, false) == 6);
    has[6] = false;
    CHECK(carry.Step(6, has, false) == -1 && carry.Weapon() == -1);
    // A frenzy's gun is the game's, whatever was drawn; what is left in the hand after it stays there.
    CHECK(carry.Step(2, has, true) == 2);
    CHECK(carry.Step(0, has, false) == 0 && carry.Drawn());
    // A car's own weapon number is none of his.
    carry.Reset();
    CHECK(carry.Step(17, has, false) == -1);
}

static bool BehindWall(const Vec& at, void*)
{
    return at.x > 1.0f;
}

static void TestTouch()
{
    // Into a wall and along it.
    const Vec at = SlideTo({0.5f, 0, 0}, {1.5f, 0.4f, 0.2f}, 0.01f, BehindWall, nullptr);
    CHECK(at.x <= 1.0f && at.x > 0.98f);
    CHECK(Near(at.y, 0.4f, 0.02f) && Near(at.z, 0.2f, 0.02f));
    CHECK(Near(SlideTo({0, 0, 0}, {0.3f, -0.1f, 0.2f}, 0.01f, BehindWall, nullptr), {0.3f, -0.1f, 0.2f}));

    // A car: a low bonnet in front, a high cabin behind.
    Relief car;
    const float lo[2] = {-1.0f, -2.0f}, hi[2] = {1.0f, 2.0f};
    CHECK(!car.Touches({0, 0, 0.5f}, 0.1f));
    car.Begin(lo, hi);
    const auto box = [&car](float y0, float y1, float top) {
        car.Add({-1, y0, 0.2f}, {1, y0, 0.2f}, {1, y1, 0.2f});
        car.Add({-1, y0, 0.2f}, {1, y1, 0.2f}, {-1, y1, 0.2f});
        car.Add({-1, y0, top}, {1, y0, top}, {1, y1, top});
        car.Add({-1, y0, top}, {1, y1, top}, {-1, y1, top});
    };
    box(0.0f, 2.0f, 0.8f);
    box(-2.0f, -0.05f, 1.4f);
    CHECK(car.Touches({0, 1.0f, 0.6f}, 0.05f));
    CHECK(!car.Touches({0, 1.0f, 1.1f}, 0.05f)); // over the bonnet
    CHECK(car.Touches({0, -1.0f, 1.1f}, 0.05f)); // at the cabin
    CHECK(!car.Touches({0, 1.0f, 0.05f}, 0.05f)); // under it
    CHECK(!car.Touches({1.2f, 1.0f, 0.6f}, 0.05f));
    CHECK(car.Touches({1.04f, 1.0f, 0.6f}, 0.05f));

    // A cabin: a floor, a dashboard that slopes, a thin door on the left. The way in is from above the seat.
    Cage cage;
    CHECK(cage.Empty() && cage.Free({0, 0, 0}, 0.1f));
    const auto sheet = [&cage](const Vec& a, const Vec& b, const Vec& c, const Vec& d) {
        cage.Add(a, b, c);
        cage.Add(a, c, d);
    };
    sheet({-1, 0, -1}, {1, 0, -1}, {1, 0, 1}, {-1, 0, 1});
    sheet({-1, 0, -0.5f}, {1, 0, -0.5f}, {1, 0.5f, -1.0f}, {-1, 0.5f, -1.0f});
    sheet({-1, 0, -1}, {-1, 1, -1}, {-1, 1, 1}, {-1, 0, 1});
    cage.Finish();
    const Cage::Ball fist = {{}, 0.05f};
    const Vec seat = {0, 0.5f, 0.3f};
    CHECK(cage.Free(seat, 0.05f) && !cage.Free({0, 0.03f, 0.3f}, 0.05f));
    CHECK(Near(cage.Slide(seat, {0.3f, 0.4f, 0.1f}, 0.02f, &fist, 1), {0.3f, 0.4f, 0.1f}, 1e-3f));
    CHECK(Near(cage.Slide(seat, {0, -0.5f, 0.3f}, 0.02f, &fist, 1).y, 0.05f, 0.004f)); // on the floor
    const Vec door = cage.Slide(seat, {-1.6f, 0.3f, 0.6f}, 0.02f, &fist, 1);
    CHECK(Near(door.x, -0.95f, 0.004f) && Near(door.y, 0.3f, 0.02f) && Near(door.z, 0.6f, 0.02f)); // along the door
    const Vec dash = cage.Slide(seat, {0, 0.2f, -1.0f}, 0.02f, &fist, 1);
    CHECK(Near((dash.y + dash.z + 0.5f) * 0.70711f, 0.05f, 0.004f) && Near(dash.y, 0.385f, 0.02f)); // up the slope
    // The fingers before the fist keep it further off.
    const Cage::Ball open[2] = {fist, {{-0.2f, 0, 0}, 0.03f}};
    CHECK(Near(cage.Slide(seat, {-1.6f, 0.5f, 0.3f}, 0.02f, open, 2).x, -0.77f, 0.004f));
    // The steering wheel.
    cage.SetDisc({0, 0.5f, 0}, {0, 0, 1}, 0.2f);
    CHECK(Near(cage.Slide(seat, {0, 0.5f, -0.2f}, 0.02f, &fist, 1).z, 0.05f, 0.004f));
    CHECK(Near(cage.Slide(seat, {0.4f, 0.5f, -0.2f}, 0.02f, &fist, 1), {0.4f, 0.5f, -0.2f}, 1e-3f)); // past it

    RoomWalk walk;
    CHECK(Length(walk.Update({0.10f, 0, 0}, false)) == 0.0f);
    const Vec push = walk.Update({0.0f, 0, -0.2f}, false);
    CHECK(push.y > 0.5f && Near(push.x, 0.0f)); // ahead
    CHECK(walk.Update({0.1f, 0, 0}, false).x > 0.4f); // until he stands under the head
    CHECK(Length(walk.Update({0.02f, 0, 0}, false)) == 0.0f);
    CHECK(Length(walk.Update({0.5f, 0, 0}, true)) == 0.0f); // the stick goes first
    // Against a wall he gives up after a moment, and tries again another way.
    for (int i = 0; i < 40; i++)
    {
        walk.Update({0.0f, 0, -0.3f}, false, 0.0f, 0.0f, 0.014f);
    }
    CHECK(!walk.Walking());
    CHECK(Length(walk.Update({0.0f, 0, -0.3f}, false, 0.0f, 0.0f, 0.014f)) == 0.0f);
    CHECK(Length(walk.Update({0.3f, 0, 0}, false, 0.0f, 0.0f, 0.014f)) > 0.4f);
    for (int i = 0; i < 100; i++)
    {
        walk.Update({0.3f, 0, 0}, false, 0.01f, 0.0f, 0.014f);
    }
    CHECK(walk.Walking()); // on his way
    RoomWalk slides;
    slides.Update({0.3f, 0, 0}, false);
    CHECK(slides.Walking());
    slides.Update({0.3f, 0, 0}, false, 0.0f, 0.06f, 0.014f);
    CHECK(!slides.Walking()); // along a wall
    CHECK(Near(RoomStep({0.2f, 0, 0}, {0.05f, 0, 0.3f}), {0.05f, 0, 0}));
    CHECK(Near(RoomStep({0.2f, 0, 0}, {0.5f, 0, 0}), {0.2f, 0, 0}));
    CHECK(Near(RoomStep({0.2f, 0, 0}, {-0.5f, 0, 0}), {0, 0, 0}));
}

// A hand of plain bones: a flat palm that looks along +x, four straight fingers down from it, a thumb at the front.
PortVRHand::Hand PlainHand()
{
    PortVRHand::Hand hand;
    for (int f = 0; f < 4; f++)
    {
        const float z = -0.003f + 0.0044f * static_cast<float>(f);
        for (int k = 0; k < 3; k++)
        {
            hand.mJoint[f][k] = {-0.0025f, -0.019f - (k > 0 ? 0.0080f : 0.0f) - (k > 1 ? 0.0065f : 0.0f), z};
            hand.mThick[f][k] = 0.0020f;
            hand.mFist[f][k] = k == 1 ? 1.6f : 1.3f;
        }
        hand.mTip[f] = {-0.0025f, -0.0395f, z};
    }
    for (int y = 0; y < 22; y++)
    {
        for (int z = 0; z < 26; z++)
        {
            hand.mPalm.push_back({0.0f, -0.001f * static_cast<float>(y), -0.010f + 0.001f * static_cast<float>(z)});
        }
    }
    for (int step = 0; step < PortVRHand::kThumbPlaces; step++)
    {
        const int root = step / PortVRHand::kThumbSteps % PortVRHand::kThumbSteps, bend = step % PortVRHand::kThumbSteps;
        PortVRHand::V3* p = hand.mThumb[step / (PortVRHand::kThumbSteps * PortVRHand::kThumbSteps * PortVRHand::kThumbDrops)]
                                             [step / (PortVRHand::kThumbSteps * PortVRHand::kThumbSteps) % PortVRHand::kThumbDrops][root][bend];
        const float a = 0.15f * static_cast<float>(root), b = a - 0.15f * static_cast<float>(bend);
        p[0] = {0.0f, -0.008f, -0.009f};
        p[1] = p[0] + PortVRHand::V3{sinf(a), -cosf(a), 0.0f} * 0.010f;
        p[2] = p[1] + PortVRHand::V3{sinf(b), -cosf(b), 0.0f} * 0.008f;
    }
    return hand;
}

struct Block // what is solid in TestBulk: everything further ahead than mWall, and a post
{
    Vec mPoint[kBulkPoints];
    int mCount;
    float mWall;
    bool mPost, mAll;
};
static bool InBlock(const Vec& by, void* pWith)
{
    const Block& block = *static_cast<const Block*>(pWith);
    for (int i = 0; i < block.mCount; i++)
    {
        const Vec at = Add(block.mPoint[i], by);
        if (block.mAll || at.z < block.mWall || (block.mPost && fabsf(at.x - 0.01f) < 0.05f && fabsf(at.z + 0.20f) < 0.05f))
        {
            return true;
        }
    }
    return false;
}

static void TestBulk()
{
    const int guns[] = {0, 1, 2, 3, 6, 8, 9, 10};
    for (int weapon : guns)
    {
        const GunBulk& bulk = BulkOf(weapon);
        CHECK(bulk.mAhead > 0.1f && bulk.mKilos > 0.5f && bulk.mThick > 0.01f);
        Block block = {{}, 0, -99.0f, false, false};
        block.mCount = PointsOf(bulk, {}, block.mPoint);
        CHECK(block.mCount >= 4 && block.mCount <= kBulkPoints);
        float least = 0.0f, most = 0.0f;
        for (int i = 0; i < block.mCount; i++)
        {
            least = fminf(least, block.mPoint[i].z);
            most = fmaxf(most, block.mPoint[i].z);
        }
        CHECK(fabsf(least + bulk.mAhead) < 0.001f && fabsf(most - bulk.mBehind) < 0.001f);
        Vec by;
        CHECK(WayClear({}, 0.3f, InBlock, &block, {}, &by) && Length(by) < 1e-6f);
        // A wall that the muzzle is five centimetres in pushes the gun back by those.
        block.mWall = -bulk.mAhead + 0.05f;
        CHECK(WayClear({}, 0.3f, InBlock, &block, {}, &by) && fabsf(by.z - 0.05f) < 0.004f && fabsf(by.x) < 0.001f);
        // No room anywhere: false.
        block.mAll = true;
        CHECK(!WayClear({}, 0.3f, InBlock, &block, {}, &by));
    }
    // A post beside the barrel: the gun goes round it on the nearer side, and stays there while that is about as good.
    Block post = {{}, 0, -99.0f, true, false};
    post.mCount = PointsOf(BulkOf(6), {}, post.mPoint);
    Vec by;
    CHECK(WayClear({}, 0.3f, InBlock, &post, {}, &by) && by.x < -0.03f && by.x > -0.05f);
    CHECK(WayClear({}, 0.3f, InBlock, &post, {0.05f, 0.0f, 0.0f}, &by) && by.x > 0.05f && by.x < 0.07f);

    // Two thick lines.
    const Vec a = {0, 0, 0}, b = {0, 0, -0.4f};
    CHECK(Length(Apart(a, b, 0.03f, {0.08f, 0, -0.2f}, {0.08f, 0, -0.2f}, 0.04f)) < 1e-6f);
    const Vec side = Apart(a, b, 0.03f, {0.05f, 0, -0.2f}, {0.05f, 0, -0.2f}, 0.04f);
    CHECK(fabsf(side.x - 0.02f) < 1e-4f && fabsf(side.z) < 1e-4f);
    const Vec cross = Apart(a, b, 0.03f, {-0.2f, 0.01f, -0.2f}, {0.2f, 0.01f, -0.2f}, 0.03f);
    CHECK(fabsf(cross.y - 0.05f) < 1e-4f);
    const Vec through = Apart(a, b, 0.03f, {0, 0, -0.2f}, {0, 0, -0.2f}, 0.04f);
    CHECK(fabsf(Length(through) - 0.07f) < 1e-4f && fabsf(through.z) < 1e-4f);

    // The weight: a heavy gun follows later, two hands help, all of them arrive, none of them shakes.
    float late[3] = {};
    const float kilos[3] = {0.9f, 3.6f, 6.5f};
    for (int k = 0; k < 3; k++)
    {
        Heft heft;
        heft.Step({}, kilos[k], 1.0f, 1.0f / 72.0f);
        const Pose turned = {{0.1f, 0.0f, 0.0f}, YawTurn(0.5f)};
        float past = 0.0f;
        for (int i = 0; i < 72; i++)
        {
            const Pose is = heft.Step(turned, kilos[k], 1.0f, 1.0f / 72.0f);
            const float yaw = YawOf(is.mTurn);
            late[k] += yaw < 0.45f ? 1.0f : 0.0f;
            past = fmaxf(past, yaw - 0.5f);
        }
        const Pose is = heft.Step(turned, kilos[k], 1.0f, 1.0f / 72.0f);
        CHECK(fabsf(YawOf(is.mTurn) - 0.5f) < 0.002f && fabsf(is.mAt.x - 0.1f) < 0.0005f && past < 0.02f);
    }
    CHECK(late[0] < late[1] && late[1] < late[2] && late[0] <= 5.0f && late[2] < 14.0f);
    CHECK(Heft::Sag(0.9f, 0.0f) == 0.0f && Heft::Sag(6.5f, 1.0f) == 0.0f && Heft::Sag(6.5f, 0.0f) > 0.05f && Heft::Sag(6.5f, 0.0f) < 0.12f);
    Heft hangs;
    Pose is;
    for (int i = 0; i < 100; i++)
    {
        is = hangs.Step({}, 6.5f, 0.0f, 1.0f / 72.0f);
    }
    CHECK(Turn(is.mTurn, {0.0f, 0.0f, -1.0f}).y < -0.05f);
    // The player's space jumps (a new middle of the room): the gun is there at once.
    is = hangs.Step({{3.0f, 0.0f, 0.0f}, {}}, 6.5f, 0.0f, 1.0f / 72.0f);
    CHECK(fabsf(is.mAt.x - 3.0f) < 1e-4f);
}

void TestGrasp()
{
    using namespace PortVRHand;
    const Hand hand = PlainHand();
    const std::vector<Triangle> thin = Bar(0.0028f, 0.03f), thick = Bar(0.0060f, 0.03f);
    const V3 at = {0.0f, -0.019f, 0.0f};
    const Grasp a = Close(hand, thin, at), b = Close(hand, thick, at);
    // The bar lies on the palm: its near side a little into the flesh and no more.
    CHECK(fabsf(a.mShift.x - 0.0028f) < 0.0014f && a.mShift.x < 0.0030f);
    CHECK(fabsf(b.mShift.x - 0.0060f) < 0.0014f && b.mShift.x < 0.0062f);
    CHECK(a.mTouching == 4 && b.mTouching == 4);
    for (int f = 0; f < 4; f++)
    {
        // Round a thin one the fingers close further, and they touch it without standing in it.
        CHECK(a.mAngle[f][0] + a.mAngle[f][1] + a.mAngle[f][2] > b.mAngle[f][0] + b.mAngle[f][1] + b.mAngle[f][2]);
        for (const Grasp* g : {&a, &b})
        {
            std::vector<Triangle> held = g == &a ? thin : thick;
            for (Triangle& t : held)
            {
                t = {t.a + g->mShift, t.b + g->mShift, t.c + g->mShift};
            }
            V3 p[4];
            FingerAt(hand, f, g->mAngle[f], p);
            float nearest = 1.0f;
            for (int k = 0; k < 3; k++)
            {
                const float gap = Clearance(p[k], p[k + 1], held, 0.02f);
                CHECK(gap > 0.0020f * 0.6f);
                nearest = fminf(nearest, gap);
            }
            CHECK(nearest < 0.0020f * 1.3f);
        }
    }
    // A thing too short for the hand: the little finger goes with its neighbour instead of closing on nothing.
    std::vector<Triangle> small = Bar(0.0050f, 0.0040f);
    const Grasp c = Close(hand, small, at);
    CHECK(c.mTouching < 4 && Near(c.mAngle[3][0], c.mAngle[2][0]));
    // A trigger: the first finger lies along the gun until it is on it.
    const V3 trigger = {0.0f, -0.012f, -0.003f};
    const Grasp d = Close(hand, thick, at, &trigger);
    CHECK(d.mAngle[0][1] < 0.3f);
    V3 p[4];
    FingerAt(hand, 0, d.mTrigger, p);
    const V3 off = p[2] + (p[3] - p[2]) * 0.55f - (trigger + d.mShift); // and pulled, its pad is on the trigger
    CHECK(sqrtf(off.x * off.x + off.y * off.y) < 0.003f);
    CHECK(Inside({0.0f, 0.0f, 0.0f}, small) == false); // open at its ends: a way out along it meets nothing
}

static int Waves(float wide, float hertz, bool up, float seconds)
{
    Waving waving;
    int count = 0;
    for (float t = 0.0f; t < seconds; t += 1.0f / 90.0f)
    {
        count += waving.Update(0.25f + 0.5f * wide * sinf(t * hertz * 6.2831853f), up, 1.0f / 90.0f) ? 1 : 0;
    }
    return count;
}

static void TestWave()
{
    CHECK(Waves(0.15f, 1.8f, true, 3.0f) >= 1);   // a greeting
    CHECK(Waves(0.15f, 1.8f, true, 0.6f) == 0);   // one swing is none yet
    CHECK(Waves(0.15f, 1.8f, false, 3.0f) == 0);  // nor is one by the hip
    CHECK(Waves(0.02f, 5.0f, true, 3.0f) == 0);   // nor a tremble
    CHECK(Waves(0.30f, 0.4f, true, 6.0f) == 0);   // nor a hand that wanders about
}

// The arm before the player's own eyes (PortVRArm::SolveLoose): the bones keep their lengths and the joints their limits, wherever the
// gun has the hand and however it is turned.
static void TestLooseArm()
{
    using namespace PortVRArm;
    for (int i = 0; i < 400; i++)
    {
        const float a = 0.37f * static_cast<float>(i), b = 0.61f * static_cast<float>(i), c = 0.83f * static_cast<float>(i);
        Arm arm;
        arm.mRight = (i & 1) != 0;
        arm.mShoulder = {arm.mRight ? -0.047f : 0.047f, 0.31f, 0.0f};
        arm.mWrist = {0.04f * sinf(a), 0.30f + 0.03f * sinf(b), -0.08f + 0.04f * sinf(c)};
        arm.mUpper = 0.068f;
        arm.mFore = 0.055f;
        const PortVRArm::V3 axis = PortVRArm::Unit({sinf(a), cosf(b), sinf(c)});
        arm.mHand = {About({1, 0, 0}, axis, a), About({0, 1, 0}, axis, a), About({0, 0, 1}, axis, a)};
        const PortVRArm::V3 way = {arm.mRight ? -0.34f : 0.34f, -0.52f, 0.78f};
        const Solved s = SolveLoose(arm, way, 0.62f);
        CHECK(Near(PortVRArm::Length(s.mElbow - arm.mWrist), arm.mFore, 1e-4f) && Near(PortVRArm::Length(s.mShoulder - s.mElbow), arm.mUpper, 1e-4f));
        CHECK(s.mBend <= 0.6201f && acosf(fminf(1.0f, PortVRArm::Dot(s.mFore.y, arm.mHand.y))) <= 0.63f);
        CHECK(fabsf(s.mTwist) <= 1.06f);
        CHECK(Near(PortVRArm::Dot(s.mFore.x, s.mFore.y), 0.0f) && Near(PortVRArm::Dot(s.mUpper.x, s.mUpper.y), 0.0f));
        // It folds forwards, as Solve's does: the forearm before the upper arm.
        CHECK(PortVRArm::Dot(s.mFore.y * -1.0f, s.mUpper.z) < 1e-3f);
        CHECK(PortVRArm::Dot(PortVRArm::Cross(s.mFore.x, s.mFore.y), s.mFore.z) > 0.999f);
    }
}

// The gun before the player's eyes in first person: a second of a run with a look to the right, then a stop.
static PortGunSwing::Pose SwingFor(float fps, bool ready, float seconds, float* pMost)
{
    PortGunSwing::Swing swing;
    PortGunSwing::Pose pose;
    const float dt = 1.0f / fps;
    const int frames = static_cast<int>(seconds * fps + 0.5f);
    for (int i = 1; i <= frames; i++)
    {
        const float at = static_cast<float>(i) * dt;
        PortGunSwing::Input in;
        const bool runs = at <= 1.0f;
        in.mWalk[1] = runs ? 2.2f : 0.0f;
        in.mTurn[0] = runs ? 2.0f : 0.0f;
        in.mSwing = in.mRun = runs ? 1.0f : 0.0f;
        in.mPhase = fmodf(at * 14.0f, 6.2831853f);
        in.mAir = at > 0.4f && at < 0.8f;
        in.mRise = in.mAir ? (0.6f - at) * 6.0f : 0.0f;
        in.mReady = ready;
        pose = swing.Step(in, dt);
        for (int axis = 0; axis < 3; axis++)
        {
            pMost[0] = fmaxf(pMost[0], fabsf(pose.mMove[axis]));
            pMost[1] = fmaxf(pMost[1], fabsf(pose.mTurn[axis]));
        }
    }
    return pose;
}

static void TestGunSwing()
{
    float most[2] = {}, other[2] = {};
    // As many pictures a second as there are, the gun is in the same place (within 4 mm and two degrees).
    for (float seconds : {0.3f, 0.7f, 1.0f, 1.3f})
    {
        const PortGunSwing::Pose slow = SwingFor(30.0f, false, seconds, most), fast = SwingFor(300.0f, false, seconds, other);
        for (int axis = 0; axis < 3; axis++)
        {
            CHECK(Near(slow.mMove[axis], fast.mMove[axis], 0.4f / 415.0f));
            CHECK(Near(slow.mTurn[axis], fast.mTurn[axis], 0.035f));
        }
    }
    // It stays in the picture: at most 6 cm and 14 degrees.
    CHECK(most[0] < 6.0f / 415.0f && most[1] < 0.245f);
    CHECK(most[0] > 1.0f / 415.0f);
    // Standing, only the breath is left.
    const PortGunSwing::Pose rest = SwingFor(60.0f, false, 4.0f, other);
    for (int axis = 0; axis < 3; axis++)
    {
        CHECK(fabsf(rest.mMove[axis]) < 0.4f / 415.0f && fabsf(rest.mTurn[axis]) < 0.007f);
    }
    // A pistol in each hand: by turns with the steps, side by side, and as steady as one while he stands.
    PortGunSwing::Swing pair;
    PortGunSwing::Input in;
    PortGunSwing::Pose hands[2];
    in.mSwing = 1.0f;
    in.mPhase = 1.5707963f;
    for (int i = 0; i < 120; i++)
    {
        pair.Pair(in, pair.Step(in, 1.0f / 60.0f), hands);
    }
    CHECK(hands[1].mMove[2] > hands[0].mMove[2] + 1.0f / 415.0f && hands[1].mMove[0] > hands[0].mMove[0] + 8.0f / 415.0f);
    in.mSwing = 0.0f;
    for (int i = 0; i < 120; i++)
    {
        pair.Pair(in, pair.Step(in, 1.0f / 60.0f), hands);
    }
    CHECK(Near(hands[0].mMove[1], hands[1].mMove[1], 0.02f / 415.0f) && Near(hands[0].mTurn[0], -hands[1].mTurn[0], 0.01f));
    // One who shoots in a run keeps the muzzle up.
    CHECK(SwingFor(60.0f, true, 0.95f, other).mTurn[1] > SwingFor(60.0f, false, 0.95f, other).mTurn[1] + 0.03f);
}

// A box of triangles that look outwards; without its lid (the side at +z) when `open`.
std::vector<PortVRHand::Triangle> PlainBox(PortVRHand::V3 middle, float half, bool open)
{
    std::vector<PortVRHand::Triangle> out;
    for (int axis = 0; axis < 3; axis++)
    {
        for (int side = -1; side <= 1; side += 2)
        {
            if (open && axis == 2 && side == 1)
            {
                continue;
            }
            PortVRHand::V3 corner[4];
            for (int i = 0; i < 4; i++)
            {
                const float u = (i == 1 || i == 2 ? half : -half) * static_cast<float>(side), v = i >= 2 ? half : -half;
                float at[3];
                at[axis] = half * static_cast<float>(side);
                at[(axis + 1) % 3] = u;
                at[(axis + 2) % 3] = v;
                corner[i] = middle + PortVRHand::V3{at[0], at[1], at[2]};
            }
            out.push_back({corner[0], corner[1], corner[2]});
            out.push_back({corner[0], corner[2], corner[3]});
        }
    }
    return out;
}

// The measure of a grip (grip_check.hpp): what is inside, how deep, and how far off.
void TestGripCheck()
{
    using namespace PortGripCheck;
    const std::vector<Triangle> box = PlainBox({0.0f, 0.0f, 0.0f}, 0.005f, false), open = PlainBox({0.0f, 0.0f, 0.0f}, 0.005f, true);
    CHECK(box.size() == 12 && open.size() == 10);
    CHECK(Within({0.0f, 0.0f, 0.0f}, box) && Within({0.0045f, 0.0f, 0.0f}, box) && !Within({0.0055f, 0.0f, 0.0f}, box));
    // A part without a lid still has an inside, and nothing beside or behind it counts as in it.
    CHECK(Within({0.0f, 0.0f, -0.003f}, open) && !Within({0.0f, 0.0f, 0.008f}, open) && !Within({0.006f, 0.001f, 0.002f}, open));

    Skin hands[2];
    hands[1].mPoint = {{0.004f, 0.0f, 0.0f}, {0.0052f, 0.0f, 0.0f}, {0.0f, 0.003f, 0.0f}, {0.0f, 0.0f, 0.009f}, {0.0f, 0.0f, 0.0f}};
    hands[1].mPart = {kIndex, kIndex, kThumb, kPalm, kOther};
    std::vector<Triangle> sides = Outside(box, hands);
    CHECK(sides.size() == 12);
    Depth depth[kParts];
    DepthOf(hands[1], box, sides, depth);
    CHECK(depth[kIndex].mPoints == 2 && depth[kIndex].mIn == 1 && Near(depth[kIndex].mDeepest, 0.001f, 0.00001f));
    CHECK(depth[kThumb].mIn == 1 && Near(depth[kThumb].mDeepest, 0.002f, 0.00001f));
    CHECK(depth[kPalm].mPoints == 1 && depth[kPalm].mIn == 0 && depth[kMiddle].mPoints == 0);
    float gap[kParts], share[kParts];
    GapOf(hands[1], box, 0.02f, 0.0005f, gap, share);
    CHECK(Near(gap[kPalm], 0.004f, 0.00001f) && Near(gap[kIndex], 0.0002f, 0.00001f) && Near(gap[kMiddle], 0.02f, 0.00001f));
    CHECK(Near(share[kIndex], 0.5f, 0.001f) && share[kPalm] == 0.0f);

    // A small box in the big one is no way out of it: the walls inside are not its outside.
    std::vector<Triangle> both = box;
    const std::vector<Triangle> core = PlainBox({0.0f, 0.0f, 0.0f}, 0.002f, false);
    both.insert(both.end(), core.begin(), core.end());
    sides = Outside(both, hands);
    CHECK(sides.size() == 12);
    size_t parts = 0;
    for (size_t slice = 0; slice < 3; slice++)
    {
        parts += Outside(both, hands, slice, 3).size();
    }
    CHECK(parts == sides.size());

    // Two fingers of one hand in each other, and beside each other.
    for (const float apart : {0.008f, 0.012f})
    {
        Skin skin;
        for (int finger = 0; finger < 2; finger++)
        {
            for (const Triangle& t : PlainBox({static_cast<float>(finger) * apart, 0.0f, 0.0f}, finger ? 0.004f : 0.005f, false))
            {
                for (const V3& p : {t.a, t.b, t.c})
                {
                    skin.mTriangle.push_back(static_cast<int>(skin.mPoint.size()));
                    skin.mPoint.push_back(p);
                    skin.mPart.push_back(finger);
                }
            }
        }
        CHECK(MeshOf(skin).size() == 24 && MeshOf(skin, kMiddle).size() == 12);
        Depth own[kParts];
        DepthOfOwn(skin, own);
        CHECK(apart > 0.01f ? own[kMiddle].mIn == 0 : own[kMiddle].mIn > 0 && Near(own[kMiddle].mDeepest, 0.001f, 0.00001f));
    }
}

int main()
{
    TestGripCheck();
    TestGunSwing();
    TestLooseArm();
    TestCarry();
    TestTouch();
    TestPoses();
    TestWheel();
    TestSteerFeel();
    TestEyeScale();
    TestBrake();
    TestMagazine();
    TestWell();
    TestBulk();
    TestArm();
    TestBody();
    TestThrow();
    TestWave();
    TestGrasp();
    printf(sFailed ? "%d checks failed\n" : "vr: all checks passed\n", sFailed);
    return sFailed != 0;
}
