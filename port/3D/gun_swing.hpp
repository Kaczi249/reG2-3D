// reG2-3D (turn 1161): how the gun moves before the player's own eyes. The skeleton's rocking is made for a body seen from
// behind; at arm's length it reads as a wobble. Here the hands are carried the way a first-person game does it: a figure of
// eight in time with the steps, a weight that lags behind the look and the walk on springs, a dip on landing, the muzzle
// lowered in a run and a breath while he stands. Everything is in the view's own axes. Nothing of the game is here:
// port/tests/test_vr.cpp covers it.
#pragma once

#include <math.h>

namespace PortGunSwing
{
struct Input
{
    float mTurn[2] = {};  // the look's own speed, radians a second: to the right, up
    float mWalk[2] = {};  // his speed in the view, cells a second: to the right, ahead
    float mRise = 0.0f;   // his speed upwards in a jump, cells a second
    bool mAir = false;    // off the ground
    float mPhase = 0.0f;  // of the stride, 2 pi for two steps
    float mSwing = 0.0f;  // 0 standing .. 1 walking
    float mRun = 0.0f;    // 0 a walk .. 1 a run
    float mHeavy = 0.0f;  // 0 a pistol .. 1 a gun for two hands
    bool mReady = false;  // he aims or shoots: the muzzle stays up
};

struct Pose
{
    float mMove[3] = {}; // cells: to the right, up, ahead
    float mTurn[3] = {}; // radians: the muzzle to the right, up; the gun's top to the right
};

struct Spring
{
    float mAt = 0.0f, mSpeed = 0.0f;
    // `rate` in radians a second, `damp` 1 without overshoot. Steps of at most 4 ms, so that 30 and 300 pictures a second
    // move alike.
    void Step(float to, float rate, float damp, float dt)
    {
        const int steps = static_cast<int>(dt / 0.004f) + 1;
        const float h = dt / static_cast<float>(steps);
        for (int i = 0; i < steps; i++)
        {
            mSpeed += (rate * rate * (to - mAt) - 2.0f * damp * rate * mSpeed) * h;
            mAt += mSpeed * h;
        }
    }
};

inline float Limit(float v, float most)
{
    return fmaxf(-most, fminf(most, v));
}

struct Swing
{
    Spring mLook[2], mStep[2], mFall, mLow, mGait, mFast;
    float mClock = 0.0f;
    bool mWasInAir = false;

    Pose Step(const Input& in, float dt)
    {
        dt = fmaxf(0.0f, fminf(dt, 0.1f));
        const float centimetre = 1.0f / 415.0f, degree = 3.14159265f / 180.0f;
        const float weight = 1.0f - 0.22f * in.mHeavy; // a long gun answers later
        mClock = fmodf(mClock + dt, 600.0f);

        // The look: the muzzle trails it, and comes to rest with one small swing past the mark.
        for (int i = 0; i < 2; i++)
        {
            mLook[i].Step(Limit(-in.mTurn[i] * (i == 0 ? 0.024f : 0.020f), 4.5f * degree), 15.0f * weight, 0.72f, dt);
        }
        // The walk: thrown back by a start, forward by a stop, leaning into a step aside.
        for (int i = 0; i < 2; i++)
        {
            mStep[i].Step(Limit(in.mWalk[i] / 2.2f, 1.0f), 10.0f * weight, 0.68f, dt);
        }
        // A jump: the arms stay behind on the way up, float on the way down, and the landing drives them down.
        if (mWasInAir && !in.mAir)
        {
            mFall.mSpeed -= 26.0f * centimetre;
        }
        mWasInAir = in.mAir;
        mFall.Step(in.mAir ? Limit(-in.mRise * 0.010f, 1.6f * centimetre) : 0.0f, 13.0f * weight, 0.50f, dt);
        mLow.Step(in.mReady ? 0.0f : in.mRun * in.mSwing, in.mReady ? 26.0f : 8.0f, 1.0f, dt);
        mGait.Step(fminf(in.mSwing, 1.0f), 12.0f, 1.0f, dt);
        mFast.Step(in.mRun, 9.0f, 1.0f, dt);

        const float gait = fmaxf(mGait.mAt, 0.0f), fast = fmaxf(fminf(mFast.mAt, 1.0f), 0.0f);
        const auto by = [&](float walk, float run) { return gait * (walk + (run - walk) * fast); };
        const float side = sinf(in.mPhase), late = sinf(in.mPhase - 0.7f);
        // Down with each heel, up slower than down.
        const float beat = sinf(2.0f * in.mPhase) + 0.22f * sinf(4.0f * in.mPhase + 0.9f);
        const float beatLate = sinf(2.0f * in.mPhase - 0.8f);
        const float breath = sinf(mClock * 1.55f), drift = sinf(mClock * 0.83f + 1.1f);
        const float calm = 1.0f - 0.7f * fminf(gait, 1.0f);
        const float low = mLow.mAt;

        Pose out;
        out.mMove[0] = (by(0.75f, 1.90f) * side + 0.10f * calm * drift - 0.55f * mStep[0].mAt) * centimetre + mLook[0].mAt * 0.055f;
        out.mMove[1] = (by(0.42f, 1.05f) * beat + 0.16f * calm * breath - 1.3f * low) * centimetre + mFall.mAt + mLook[1].mAt * 0.045f;
        out.mMove[2] = (by(0.15f, 0.45f) * beatLate - 0.70f * mStep[1].mAt - 0.6f * low) * centimetre;
        out.mTurn[0] = mLook[0].mAt + (by(0.45f, 1.30f) * late + 0.10f * calm * drift - 4.5f * low) * degree;
        out.mTurn[1] = mLook[1].mAt + (by(0.35f, 1.00f) * beatLate + 0.18f * calm * sinf(mClock * 1.55f - 0.6f) - 3.5f * low) * degree + mFall.mAt * 2.2f;
        out.mTurn[2] = (by(0.70f, 2.10f) * side + 2.4f * mStep[0].mAt - 3.0f * low) * degree - mLook[0].mAt * 0.65f;
        return out;
    }

    // Turn 1171: a pistol in each hand. `one` is what Step gave; the arms take turns with the steps, each its own way
    // round. out[0] is the left hand's, out[1] the right one's.
    void Pair(const Input& in, const Pose& one, Pose out[2]) const
    {
        const float centimetre = 1.0f / 415.0f, degree = 3.14159265f / 180.0f;
        const float gait = fmaxf(mGait.mAt, 0.0f), fast = fmaxf(fminf(mFast.mAt, 1.0f), 0.0f);
        const auto by = [&](float walk, float run) { return gait * (walk + (run - walk) * fast); };
        for (int side = 0; side < 2; side++)
        {
            const float way = side ? 1.0f : -1.0f;
            const float reach = way * sinf(in.mPhase), after = way * sinf(in.mPhase - 0.6f);
            out[side] = one;
            out[side].mMove[1] += by(0.40f, 0.95f) * reach * centimetre;
            out[side].mMove[2] += by(0.70f, 1.90f) * reach * centimetre;
            out[side].mTurn[1] += by(0.90f, 2.40f) * after * degree;
            // The arms come in from the shoulders, and the barrels crossed before him: they are turned out to lie side by side.
            // A single gun's muzzle goes to the left in a run; these two do not.
            out[side].mMove[0] += way * 5.0f * centimetre; // the turn is about the wrist, not about the grip
            out[side].mTurn[0] += (way * 11.0f + 4.5f * mLow.mAt) * degree;
            out[side].mTurn[2] += side ? 0.0f : 6.0f * mLow.mAt * degree; // the mirror image of the right one's
        }
    }
};
} // namespace PortGunSwing
