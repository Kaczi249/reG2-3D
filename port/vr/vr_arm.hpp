// reG2-3D, PLAN-VR (turn 1109): the arm between a VR player's shoulder and his hand. The headset knows where the hand is
// and how it is turned; the elbow is guessed, as the place where the wrist and the forearm are twisted and bent least while
// it still hangs as an elbow does. Both bones are laid with the joint's own hinge, so that the forearm folds the way an arm
// folds and its twist is shared along it. Nothing of the game or of OpenXR is here: port/tests/test_vr.cpp covers it.
//
// The body's own space (models3d_draw.cpp): +y up, -z ahead, +x to the body's left. A bone hangs along its -y; a hand's
// fingers point along its -y and its thumb is at -z. The rest pose has every bone's axes along the space's.
#pragma once

#include <math.h>

namespace PortVRArm
{
struct V3
{
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline V3 operator+(const V3& a, const V3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(const V3& a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Length(const V3& a) { return sqrtf(Dot(a, a)); }
inline V3 Unit(const V3& a, const V3& other = {0.0f, 1.0f, 0.0f})
{
    const float length = Length(a);
    return length > 1e-6f ? a * (1.0f / length) : other;
}
inline V3 About(const V3& v, const V3& axis, float angle) // Rodrigues
{
    const float c = cosf(angle), s = sinf(angle);
    return v * c + Cross(axis, v) * s + axis * (Dot(axis, v) * (1.0f - c));
}
struct Axes
{
    V3 x, y, z;
};

struct Arm
{
    V3 mShoulder, mWrist;
    float mUpper = 0.0f, mFore = 0.0f; // the bones' lengths
    Axes mHand;
    bool mRight = false;
};
struct Solved
{
    V3 mShoulder, mElbow;
    Axes mUpper, mFore;
    float mStretch = 1.0f;
    float mTwist = 0.0f; // the hand's turn about the forearm against its middle (the thumb up at a bent elbow), radians
    float mBend = 0.0f;  // the wrist's own bend, radians
};

// How far the shoulder comes along with a reach, in the body's own measure (nine centimetres).
constexpr float kGive = 0.022f;
// The part of the hand's turn that the forearm shows at its middle.
constexpr float kShare = 0.55f;

namespace Detail
{
inline void Lay(const V3& shoulder, const V3& reach, const V3& out, float along, float off, const V3& wrist, const Axes& hand,
                Solved* pOut)
{
    const V3 elbow = shoulder + reach * along + out * off;
    const V3 up = Unit(elbow - shoulder), fore = Unit(wrist - elbow);
    const V3 hinge = Unit(Cross(out, reach));
    pOut->mElbow = elbow;
    pOut->mUpper.y = up * -1.0f;
    pOut->mUpper.x = hinge;
    pOut->mUpper.z = Cross(hinge, pOut->mUpper.y);
    pOut->mFore.y = fore * -1.0f;
    pOut->mFore.x = hinge;
    pOut->mFore.z = Cross(hinge, pOut->mFore.y);
    // The wrist's bend, and the turn left once the hand is swung straight on the forearm.
    const V3 from = hand.y, to = pOut->mFore.y;
    const float straight = Dot(from, to);
    pOut->mBend = acosf(fmaxf(fminf(straight, 1.0f), -1.0f));
    const V3 axis = Cross(from, to);
    const float sine = Length(axis);
    const V3 thumb = sine > 1e-4f ? About(hand.z, axis * (1.0f / sine), pOut->mBend) : hand.z;
    pOut->mTwist = atan2f(Dot(Cross(pOut->mFore.z, thumb), to), Dot(pOut->mFore.z, thumb));
}

inline float Cost(const Arm& arm, const V3& shoulder, const Solved& s, const V3& out, const V3& hang)
{
    // Where an elbow hangs, a straight wrist, a forearm turned no further than it goes (about 80 degrees either way), and
    // never through the ribs or up beside the head.
    float cost = 1.0f - Dot(out, hang);
    cost += 1.6f * (1.0f - cosf(s.mBend)) + 0.9f * (1.0f - cosf(s.mTwist));
    const float over = fmaxf(fabsf(s.mTwist) - 1.4f, 0.0f), bent = fmaxf(s.mBend - 1.0f, 0.0f);
    cost += 2.0f * over * over + 2.0f * bent * bent;
    const float side = arm.mRight ? -s.mElbow.x : s.mElbow.x, own = arm.mRight ? -shoulder.x : shoulder.x;
    const float in = fmaxf(own * 0.92f - side, 0.0f) / 0.03f, high = fmaxf(s.mElbow.y - shoulder.y + 0.004f, 0.0f) / 0.03f;
    cost += in * in * (s.mElbow.z > -0.030f ? 1.0f : 0.35f) + 0.8f * high * high;
    return cost;
}
} // namespace Detail

inline Solved Solve(const Arm& arm)
{
    Solved best;
    V3 shoulder = arm.mShoulder;
    V3 reach = arm.mWrist - shoulder;
    float wanted = Length(reach);
    reach = Unit(reach, {0.0f, -1.0f, 0.0f});
    float a = arm.mUpper, b = arm.mFore;
    const float give = fminf(fmaxf(wanted - (a + b) * 0.96f, 0.0f), kGive);
    shoulder = shoulder + reach * give;
    wanted -= give;
    const float stretch = fmaxf(wanted / ((a + b) * 0.995f), 1.0f);
    a *= stretch;
    b *= stretch;
    const float d = fmaxf(wanted, fabsf(a - b) + 0.001f);
    const float along = (a * a - b * b + d * d) / (2.0f * d);
    const float off = sqrtf(fmaxf(a * a - along * along, 0.0f));
    // Round the line from the shoulder to the wrist: the way down, out and back is where the elbow likes to be.
    const V3 want = Unit({arm.mRight ? -0.45f : 0.45f, -1.0f, 0.35f});
    V3 hang = want - reach * Dot(want, reach);
    hang = Length(hang) > 0.05f ? Unit(hang) : Unit(Cross(reach, {arm.mRight ? -1.0f : 1.0f, 0.0f, 0.0f}), {0.0f, 0.0f, 1.0f});
    float bestCost = 1e30f, bestAngle = 0.0f;
    const float kStep = 6.2831853f / 48.0f;
    const auto at = [&](float angle, Solved* pOut) {
        const V3 out = About(hang, reach, angle);
        Detail::Lay(shoulder, reach, out, along, off, arm.mWrist, arm.mHand, pOut);
        return Detail::Cost(arm, shoulder, *pOut, out, hang);
    };
    Solved now;
    for (int i = 0; i < 48; i++)
    {
        const float angle = static_cast<float>(i) * kStep, cost = at(angle, &now);
        if (cost < bestCost)
        {
            bestCost = cost;
            bestAngle = angle;
        }
    }
    // Between the steps, or the elbow would tick round with the hand.
    float half = kStep;
    for (int i = 0; i < 10; i++)
    {
        half *= 0.5f;
        const float before = at(bestAngle - half, &now), after = at(bestAngle + half, &now);
        if (before < bestCost || after < bestCost)
        {
            bestAngle += before < after ? -half : half;
            bestCost = fminf(before, after);
        }
    }
    at(bestAngle, &best);
    best.mShoulder = shoulder;
    best.mStretch = stretch;
    // The forearm's own share of the turn.
    const float turn = fmaxf(fminf(best.mTwist, 1.5f), -1.5f) * kShare;
    best.mFore.x = About(best.mFore.x, best.mFore.y, turn);
    best.mFore.z = About(best.mFore.z, best.mFore.y, turn);
    return best;
}
} // namespace PortVRArm
