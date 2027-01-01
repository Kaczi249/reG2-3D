// reG2-3D (turn 1172): how far each joint of a posed body is from its rest, in the terms a doctor measures them in, and how far
// a joint goes. The rest pose of the ped rig is the anatomical zero itself: the arms hang, the palms look at the thighs, and
// every bone's axes lie along the body's (+y up, -z ahead, +x to the body's left), so a joint's turn against its parent is its
// angle. The ranges are the usual ones of a healthy adult, in degrees; they are where to look for a fault, not a measurement of
// anybody. Nothing of the game is here: port/tests/test_joints.cpp covers it.
#pragma once

#include <math.h>

namespace PortJoints
{
constexpr float kDegrees = 57.29578f;

enum Measure
{
    kBackBow,       // the chest on the pelvis: forwards
    kBackSide,
    kBackTwist,
    kHeadBow,       // the head on the chest: forwards
    kHeadSide,
    kHeadTwist,
    kArmRaise,      // the upper arm on the chest, the collar bone's part in it: ahead
    kArmOut,        // away from the body
    kArmTwist,      // the elbow's fold turned outwards
    kElbow,
    kElbowSide,     // bent across its hinge
    kForeTwist,     // palm down (pronation) positive: the whole turn from the elbow to the hand
    kHandTwist,     // the part of it that is left on the wrist's own skin
    kWristPalm,     // towards the palm
    kWristThumb,    // towards the thumb
    kHipRaise,      // the thigh on the pelvis: ahead
    kHipOut,
    kHipTwist,
    kKnee,
    kKneeSide,
    kAnkleUp,
    kAnkleSide,
    kToeUp,
    kKnuckle,       // the fingers' first joints, the one furthest out of its range
    kFinger,        // the second
    kFingerTip,
    kClearOfTrunk,  // how far the forearm's skin is from the trunk's, millimetres of a real body; under 0 it is inside
    kClearOfThigh,
    kMeasures
};

struct Range
{
    const char* mName;
    float mLow, mHigh; // degrees
};

inline const Range& RangeOf(int measure)
{
    static const Range kRanges[kMeasures] = {
        {"back bow", -30.0f, 70.0f},     {"back side", -30.0f, 30.0f},    {"back twist", -40.0f, 40.0f},
        {"head bow", -55.0f, 50.0f},     {"head side", -42.0f, 42.0f},    {"head twist", -75.0f, 75.0f},
        {"arm raise", -60.0f, 170.0f},   {"arm out", -45.0f, 170.0f},     {"arm twist", -85.0f, 90.0f},
        {"elbow", 0.0f, 145.0f},         {"elbow side", -8.0f, 8.0f},     {"forearm twist", -85.0f, 80.0f},
        {"hand twist", -40.0f, 40.0f},   {"wrist to palm", -65.0f, 75.0f}, {"wrist to thumb", -32.0f, 18.0f},
        {"hip raise", -22.0f, 120.0f},   {"hip out", -25.0f, 45.0f},      {"hip twist", -35.0f, 45.0f},
        {"knee", 0.0f, 140.0f},          {"knee side", -8.0f, 8.0f},      {"ankle up", -45.0f, 20.0f},
        {"ankle side", -18.0f, 30.0f},   {"toe up", -32.0f, 65.0f},       {"knuckle", -15.0f, 90.0f},
        {"finger", 0.0f, 105.0f},        {"fingertip", 0.0f, 75.0f},
        {"clear of trunk", 0.0f, 1e6f},  {"clear of thigh", 0.0f, 1e6f}};
    return kRanges[measure];
}

// How many degrees `value` is out of its range, 0 inside it.
inline float Beyond(int measure, float value)
{
    const Range& range = RangeOf(measure);
    return value > range.mHigh ? value - range.mHigh : (value < range.mLow ? range.mLow - value : 0.0f);
}

// A joint near the end of its range gives less and less and never goes past it: 1:1 up to `kEases` of the range, then a tanh
// that starts at the same slope, so that nothing stops dead. `low` < 0 < `high`; any unit.
inline float Ease(float value, float low, float high)
{
    constexpr float kEases = 0.82f;
    const float most = value < 0.0f ? -low : high, size = fabsf(value), free = most * kEases, left = most - free;
    if (size <= free || left <= 0.0f)
    {
        return left <= 0.0f ? 0.0f : value;
    }
    const float eased = free + left * tanhf((size - free) / left);
    return value < 0.0f ? -eased : eased;
}

struct Turn
{
    float mX, mY, mZ; // degrees: the swing about x and z, the twist about the bone's own y
};

struct Quaternion
{
    float w, x, y, z;
};

// The turn of `child` against `parent` (4x4, the axes in rows 0..2), in the parent's axes; w is not negative.
inline Quaternion Against(const float parent[16], const float child[16])
{
    float r[3][3]; // r[i][k]: along the parent's axis i of the child's axis k
    for (int i = 0; i < 3; i++)
    {
        for (int k = 0; k < 3; k++)
        {
            r[i][k] = parent[i * 4] * child[k * 4] + parent[i * 4 + 1] * child[k * 4 + 1] + parent[i * 4 + 2] * child[k * 4 + 2];
        }
    }
    float w, x, y, z;
    const float trace = r[0][0] + r[1][1] + r[2][2];
    if (trace > 0.0f)
    {
        const float s = sqrtf(trace + 1.0f) * 2.0f;
        w = 0.25f * s, x = (r[2][1] - r[1][2]) / s, y = (r[0][2] - r[2][0]) / s, z = (r[1][0] - r[0][1]) / s;
    }
    else if (r[0][0] > r[1][1] && r[0][0] > r[2][2])
    {
        const float s = sqrtf(fmaxf(1.0f + r[0][0] - r[1][1] - r[2][2], 1e-9f)) * 2.0f;
        w = (r[2][1] - r[1][2]) / s, x = 0.25f * s, y = (r[0][1] + r[1][0]) / s, z = (r[0][2] + r[2][0]) / s;
    }
    else if (r[1][1] > r[2][2])
    {
        const float s = sqrtf(fmaxf(1.0f + r[1][1] - r[0][0] - r[2][2], 1e-9f)) * 2.0f;
        w = (r[0][2] - r[2][0]) / s, x = (r[0][1] + r[1][0]) / s, y = 0.25f * s, z = (r[1][2] + r[2][1]) / s;
    }
    else
    {
        const float s = sqrtf(fmaxf(1.0f + r[2][2] - r[0][0] - r[1][1], 1e-9f)) * 2.0f;
        w = (r[1][0] - r[0][1]) / s, x = (r[0][2] + r[2][0]) / s, y = (r[1][2] + r[2][1]) / s, z = 0.25f * s;
    }
    if (w < 0.0f)
    {
        w = -w, x = -x, y = -y, z = -z;
    }
    return {w, x, y, z};
}

// Part `t` of the way from the turn of `a` to that of `b`, the short way round and at an even pace; `out` gets the axes only.
// Mixing the axes themselves goes flat between two bodies that lie the other way round from each other.
inline void TurnBetween(const float a[16], const float b[16], float t, float out[16])
{
    const Quaternion q = Against(a, b);
    const float size = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z), angle = 2.0f * atan2f(size, q.w) * t;
    const float s = size > 1e-7f ? sinf(angle * 0.5f) / size : 0.0f, w = cosf(angle * 0.5f);
    const float x = q.x * s, y = q.y * s, z = q.z * s;
    const float r[3][3] = {{1.0f - 2.0f * (y * y + z * z), 2.0f * (x * y + w * z), 2.0f * (x * z - w * y)},
                           {2.0f * (x * y - w * z), 1.0f - 2.0f * (x * x + z * z), 2.0f * (y * z + w * x)},
                           {2.0f * (x * z + w * y), 2.0f * (y * z - w * x), 1.0f - 2.0f * (x * x + y * y)}}; // rows: the new axes
    float axes[3][3];
    for (int k = 0; k < 3; k++)
    {
        for (int i = 0; i < 3; i++)
        {
            axes[k][i] = r[k][0] * a[i] + r[k][1] * a[4 + i] + r[k][2] * a[8 + i];
        }
    }
    for (int k = 0; k < 3; k++)
    {
        for (int i = 0; i < 3; i++)
        {
            out[k * 4 + i] = axes[k][i];
        }
    }
}

// The turn of `child` against `parent` as a swing and a twist about the bone. `twistFirst`: the swing in the parent's axes (a
// ball joint); otherwise in the child's (a wrist: its axes are those of the hand).
inline Turn TurnOf(const float parent[16], const float child[16], bool twistFirst)
{
    const auto [w, x, y, z] = Against(parent, child);
    // q = swing * twist, or twist * swing; the twist is the part about y either way.
    const float size = sqrtf(w * w + y * y), c = size > 1e-6f ? w / size : 1.0f, s = size > 1e-6f ? y / size : 0.0f;
    const float sx = twistFirst ? x * c + z * s : x * c - z * s;
    const float sz = twistFirst ? z * c - x * s : z * c + x * s;
    const float off = sqrtf(sx * sx + sz * sz), angle = 2.0f * atan2f(off, size) * kDegrees;
    const float share = off > 1e-6f ? angle / off : 0.0f;
    return {sx * share, 2.0f * atan2f(s, c) * kDegrees, sz * share};
}

// The wrist's bend in degrees from the hand's axes and the way back up the forearm (`back`: the forearm's own +y): towards the
// palm and towards the thumb, as MeasureBody has them.
inline void WristOf(const float handX[3], const float handY[3], const float handZ[3], const float back[3], bool left, float* pPalm, float* pThumb)
{
    const float x = back[0] * handX[0] + back[1] * handX[1] + back[2] * handX[2];
    const float y = back[0] * handY[0] + back[1] * handY[1] + back[2] * handY[2];
    const float z = back[0] * handZ[0] + back[1] * handZ[1] + back[2] * handZ[2];
    const float off = sqrtf(x * x + z * z), share = off > 1e-6f ? atan2f(off, y) * kDegrees / off : 0.0f;
    *pPalm = (left ? -x : x) * share;
    *pThumb = -z * share;
}

// How much a wrist complains, 0 straight and 1 at the end of its range; it goes far to the palm and its back and only a little
// to the sides, which one angle for the bend does not know.
inline float WristLoad(float palm, float thumb)
{
    const Range &p = RangeOf(kWristPalm), &t = RangeOf(kWristThumb);
    const float a = palm / (palm < 0.0f ? -p.mLow : p.mHigh), b = thumb / (thumb < 0.0f ? -t.mLow : t.mHigh);
    return sqrtf(a * a + b * b);
}

// The trunk and a thigh as capsules, for the arms to stay out of: the nearest two lines come to each other. Cells.
constexpr float kTrunkRadius = 0.036f, kThighRadius = 0.021f, kForeRadius = 0.008f;
inline float Between(const float a[3], const float b[3], const float c[3], const float d[3])
{
    float u[3], v[3], w[3];
    float uu = 0.0f, uv = 0.0f, vv = 0.0f, uw = 0.0f, vw = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        u[i] = b[i] - a[i], v[i] = d[i] - c[i], w[i] = a[i] - c[i];
        uu += u[i] * u[i], uv += u[i] * v[i], vv += v[i] * v[i], uw += u[i] * w[i], vw += v[i] * w[i];
    }
    const auto within = [](float t) { return fmaxf(0.0f, fminf(1.0f, t)); };
    const float denominator = uu * vv - uv * uv;
    float s = denominator > 1e-12f ? within((uv * vw - vv * uw) / denominator) : 0.0f;
    const float t = vv > 1e-12f ? within((uv * s + vw) / vv) : 0.0f;
    s = uu > 1e-12f ? within((uv * t - uw) / uu) : 0.0f;
    float size = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        const float off = w[i] + u[i] * s - v[i] * t;
        size += off * off;
    }
    return sqrtf(size);
}

// The joints a body is measured by; null for one it has not.
struct Limb
{
    const float *mUpperArm, *mForeArm, *mHand, *mThigh, *mCalf, *mFoot, *mToe;
    const float* mFinger[4][3];
};
struct Body
{
    const float *mPelvis, *mChest, *mHead;
    Limb mLimb[2]; // left, right
};

// Every measure of the trunk and of one side.
inline void MeasureBody(const Body& body, int side, float out[kMeasures])
{
    for (int i = 0; i < kMeasures; i++)
    {
        out[i] = 0.0f;
    }
    const float left = side ? -1.0f : 1.0f;
    const Limb& limb = body.mLimb[side];
    if (body.mPelvis && body.mChest)
    {
        const Turn t = TurnOf(body.mPelvis, body.mChest, true);
        out[kBackBow] = -t.mX, out[kBackSide] = t.mZ, out[kBackTwist] = t.mY;
    }
    if (body.mChest && body.mHead)
    {
        const Turn t = TurnOf(body.mChest, body.mHead, true);
        out[kHeadBow] = -t.mX, out[kHeadSide] = t.mZ, out[kHeadTwist] = t.mY;
    }
    if (body.mChest && limb.mUpperArm && limb.mForeArm && limb.mHand)
    {
        Turn t = TurnOf(body.mChest, limb.mUpperArm, true);
        out[kArmRaise] = t.mX, out[kArmOut] = t.mZ * left, out[kArmTwist] = -t.mY * left;
        t = TurnOf(limb.mUpperArm, limb.mForeArm, true);
        out[kElbow] = t.mX, out[kElbowSide] = t.mZ * left;
        const float shared = t.mY * left;
        t = TurnOf(limb.mForeArm, limb.mHand, false);
        out[kHandTwist] = t.mY * left;
        out[kForeTwist] = shared + out[kHandTwist];
        out[kWristPalm] = -t.mZ * left, out[kWristThumb] = t.mX;
        constexpr float kMillimetres = 4150.0f;
        if (body.mPelvis)
        {
            out[kClearOfTrunk] = (Between(limb.mForeArm + 12, limb.mHand + 12, body.mPelvis + 12, body.mChest + 12) - kTrunkRadius - kForeRadius) * kMillimetres;
        }
        out[kClearOfThigh] = 1e3f;
        for (const Limb& leg : body.mLimb)
        {
            if (leg.mThigh && leg.mCalf)
            {
                out[kClearOfThigh] = fminf(out[kClearOfThigh], (Between(limb.mForeArm + 12, limb.mHand + 12, leg.mThigh + 12, leg.mCalf + 12) - kThighRadius - kForeRadius) * kMillimetres);
            }
        }
    }
    if (body.mPelvis && limb.mThigh && limb.mCalf && limb.mFoot)
    {
        Turn t = TurnOf(body.mPelvis, limb.mThigh, true);
        out[kHipRaise] = t.mX, out[kHipOut] = t.mZ * left, out[kHipTwist] = -t.mY * left;
        t = TurnOf(limb.mThigh, limb.mCalf, true);
        out[kKnee] = -t.mX, out[kKneeSide] = t.mZ * left;
        t = TurnOf(limb.mCalf, limb.mFoot, true);
        out[kAnkleUp] = t.mX, out[kAnkleSide] = -t.mZ * left;
        if (limb.mToe)
        {
            out[kToeUp] = TurnOf(limb.mFoot, limb.mToe, true).mX;
        }
    }
    static const int kOf[3] = {kKnuckle, kFinger, kFingerTip};
    for (int f = 0; f < 4 && limb.mHand; f++)
    {
        const float* pBefore = limb.mHand;
        for (int k = 0; k < 3 && limb.mFinger[f][k]; k++)
        {
            const float curl = -TurnOf(pBefore, limb.mFinger[f][k], true).mZ * left;
            float& kept = out[kOf[k]];
            if (f == 0 || Beyond(kOf[k], curl) > Beyond(kOf[k], kept) || (Beyond(kOf[k], kept) == 0.0f && curl > kept))
            {
                kept = curl;
            }
            pBefore = limb.mFinger[f][k];
        }
    }
}
} // namespace PortJoints
