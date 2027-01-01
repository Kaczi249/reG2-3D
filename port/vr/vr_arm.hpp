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

// How far the shoulder comes along with a reach, in the body's own measure (nine centimetres).
constexpr float kGive = 0.022f;
struct Arm
{
    V3 mShoulder, mWrist;
    float mUpper = 0.0f, mFore = 0.0f; // the bones' lengths
    Axes mHand;
    V3 mAlong;            // the way of a straight forearm, back from the hand; 0: the hand's own (mHand.y)
    bool mRight = false;
    float mGive = kGive;    // how far the shoulder comes along with a reach (kGive)
    float mElastic = 0.30f;  // how much shorter or longer the upper arm may be; small for an arm that is seen whole
    V3 mTrunk[2];            // the line inside the trunk that the elbow and the forearm keep `mTrunkAway` from; 0: not asked
    float mTrunkAway = 0.0f;
    float mOut = 0.45f, mBehind = 0.35f; // where the elbow likes to be, against 1 down: out to the side, and back
};
struct Solved
{
    V3 mShoulder, mElbow;
    Axes mUpper, mFore;
    float mStretch = 1.0f;
    float mTwist = 0.0f; // the hand's turn about the forearm against its middle (the thumb up at a bent elbow), radians
    float mBend = 0.0f;  // the wrist's own bend, radians
    float mThumb = 0.0f; // the part of it towards the thumb, radians; the little finger's side is negative
};

// The part of the hand's turn that the forearm shows at its middle.
constexpr float kShare = 0.55f;

namespace Detail
{
// Turn 1172: a wrist goes far to the palm and to its back, and only a little to the sides: 18 degrees to the thumb and 32 to the
// little finger. `back`: the forearm's own +y.
inline float ToThumb(const Axes& hand, const V3& back)
{
    const float x = Dot(back, hand.x), z = Dot(back, hand.z), off = sqrtf(x * x + z * z);
    return off > 1e-6f ? -z * atan2f(off, Dot(back, hand.y)) / off : 0.0f;
}
inline float SideCost(float thumb)
{
    const float over = fmaxf(fmaxf(thumb - 0.26f, -0.46f - thumb), 0.0f);
    return 5.0f * over * over;
}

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
    pOut->mThumb = ToThumb(hand, to);
}

// How deep the forearm is in the trunk, as a cost: four places along it.
inline float TrunkCost(const Arm& arm, const V3& elbow)
{
    if (arm.mTrunkAway <= 0.0f)
    {
        return 0.0f;
    }
    const V3 line = arm.mTrunk[1] - arm.mTrunk[0];
    const float size = fmaxf(Dot(line, line), 1e-9f);
    float cost = 0.0f;
    for (int i = 0; i < 4; i++)
    {
        const V3 at = elbow + (arm.mWrist - elbow) * (0.25f * static_cast<float>(i));
        const float along = fmaxf(0.0f, fminf(1.0f, Dot(at - arm.mTrunk[0], line) / size));
        const float in = fmaxf(arm.mTrunkAway - Length(at - arm.mTrunk[0] - line * along), 0.0f) / 0.012f;
        cost += 0.4f * in * in;
    }
    return cost;
}

inline float Cost(const Arm& arm, const V3& shoulder, const Solved& s, const V3& out, const V3& hang)
{
    // Where an elbow hangs, a straight wrist, a forearm turned no further than it goes (about 80 degrees either way), and
    // never through the ribs or up beside the head.
    float cost = 1.0f - Dot(out, hang);
    cost += 1.6f * (1.0f - cosf(s.mBend)) + 0.9f * (1.0f - cosf(s.mTwist));
    const float over = fmaxf(fabsf(s.mTwist) - 1.4f, 0.0f), bent = fmaxf(s.mBend - 1.0f, 0.0f);
    cost += 2.0f * over * over + 2.0f * bent * bent + SideCost(s.mThumb) + TrunkCost(arm, s.mElbow);
    const float side = arm.mRight ? -s.mElbow.x : s.mElbow.x, own = arm.mRight ? -shoulder.x : shoulder.x;
    const float in = fmaxf(own * 0.92f - side, 0.0f) / 0.03f, high = fmaxf(s.mElbow.y - shoulder.y + 0.004f, 0.0f) / 0.03f;
    cost += in * in * (s.mElbow.z > -0.030f ? 1.0f : 0.35f) + 0.8f * high * high;
    return cost;
}
// The hand's turn about a forearm that lies along `to` (its own +y) and folds about `hinge`.
inline float TwistOn(const Axes& hand, const V3& to, const V3& hinge)
{
    const V3 axis = Cross(hand.y, to);
    const float sine = Length(axis);
    const V3 thumb = sine > 1e-4f ? About(hand.z, axis * (1.0f / sine), atan2f(sine, Dot(hand.y, to))) : hand.z;
    const V3 ahead = Cross(Unit(hinge - to * Dot(hinge, to), hinge), to);
    return atan2f(Dot(Cross(ahead, thumb), to), Dot(ahead, thumb));
}
// How far a forearm turns without a complaint, and what of the turn may stay on the wrist's own skin, in radians.
constexpr float kTurns = 1.0f, kOnWrist = 0.60f;
// The forearm's part of the hand's turn: kShare of it, and all that the wrist cannot take.
inline float ForeTurn(float twist)
{
    const float size = fabsf(twist), left = size * (1.0f - kShare);
    const float kept = left <= 0.5f * kOnWrist ? left : 0.5f * kOnWrist * (1.0f + tanhf((left - 0.5f * kOnWrist) / (0.5f * kOnWrist)));
    return twist < 0.0f ? kept - size : size - kept;
}
// The player's own shoulder and the length of his arm are not known, and a wrist bent by what the guess is off by is what he
// sees: his real one is straight more often than not. So the elbow goes on towards the place straight behind the hand, as
// far as the shoulder can come along and the upper arm, which he hardly sees, can be a little shorter or longer.
inline void Straighten(const Arm& arm, float upper, Solved* pOut)
{
    const V3 wrist = arm.mWrist, hinge0 = pOut->mUpper.x, shoulder0 = pOut->mShoulder;
    const V3 now = pOut->mFore.y, hand = Unit(arm.mAlong, arm.mHand.y); // both from the hand's end back along the arm
    const float fore = Length(wrist - pOut->mElbow);
    const V3 across = Cross(now, hand);
    const float sine = Length(across);
    if (sine < 0.02f || fore < 1e-4f)
    {
        return;
    }
    const V3 axis = across * (1.0f / sine);
    const float bend = atan2f(sine, Dot(now, hand));
    const float own = arm.mRight ? -shoulder0.x : shoulder0.x;
    const auto place = [&](float turn, V3* pShoulder) {
        const V3 elbow = wrist + About(now, axis, turn) * fore;
        const V3 off = elbow - shoulder0;
        const float length = Length(off), wrong = length - upper;
        const float along = fmaxf(fminf(wrong, arm.mGive), -arm.mGive);
        *pShoulder = shoulder0 + off * (along / fmaxf(length, 1e-4f));
        return elbow;
    };
    const auto cost = [&](float turn) {
        V3 shoulder;
        const V3 elbow = place(turn, &shoulder);
        const float left = bend - turn, off = (Length(elbow - shoulder) / upper - 1.0f) / arm.mElastic;
        const float side = arm.mRight ? -elbow.x : elbow.x;
        const float in = fmaxf(own * 0.80f - side, 0.0f) / 0.03f * (elbow.z > -0.030f ? 1.0f : 0.3f);
        const float high = fmaxf(elbow.y - shoulder0.y - 0.010f, 0.0f) / 0.04f;
        const float fold = Dot(Cross(Unit(elbow - shoulder), Unit(wrist - elbow)), hinge0);
        const float over = fmaxf(0.10f - fold, 0.0f) / 0.15f; // an elbow does not fold the other way
        return 2.2f * left * left + off * off + in * in + high * high + over * over + TrunkCost(arm, elbow);
    };
    float best = 0.0f, least = cost(0.0f);
    const float kStep = bend / 24.0f;
    for (int i = 1; i <= 24; i++)
    {
        const float c = cost(kStep * static_cast<float>(i));
        if (c < least)
        {
            least = c;
            best = kStep * static_cast<float>(i);
        }
    }
    float half = kStep;
    for (int i = 0; i < 8; i++)
    {
        half *= 0.5f;
        const float before = cost(fmaxf(best - half, 0.0f)), after = cost(best + half);
        if (before < least || after < least)
        {
            best = before < after ? fmaxf(best - half, 0.0f) : best + half;
            least = fminf(before, after);
        }
    }
    V3 shoulder;
    const V3 elbow = place(best, &shoulder);
    const V3 up = Unit(elbow - shoulder), ahead = Unit(wrist - elbow);
    // The joint's hinge stays across the two bones, on the side it was.
    V3 hinge = Cross(up, ahead);
    hinge = Dot(hinge, hinge0) < 0.0f ? hinge * -1.0f : hinge;
    const float bent = fminf(Length(hinge) / 0.25f, 1.0f); // of a straight arm the old one
    hinge = Unit(Unit(hinge, hinge0) * bent + hinge0 * (1.0f - bent), hinge0);
    // An arm that is nearly straight turns in its shoulder: what is too much for the forearm goes there.
    const float wrung = TwistOn(arm.mHand, ahead * -1.0f, hinge), loose = fmaxf(1.0f - Length(Cross(up, ahead)) / 0.65f, 0.0f);
    const float spare = fmaxf(fabsf(wrung) - kTurns, 0.0f) * loose;
    hinge = About(hinge, ahead * -1.0f, wrung < 0.0f ? -spare : spare);
    const auto lay = [&](const V3& way, Axes* pAxes) {
        pAxes->y = way * -1.0f;
        pAxes->x = Unit(hinge - pAxes->y * Dot(hinge, pAxes->y), hinge0);
        pAxes->z = Cross(pAxes->x, pAxes->y);
    };
    pOut->mShoulder = shoulder;
    pOut->mElbow = elbow;
    lay(up, &pOut->mUpper);
    lay(ahead, &pOut->mFore);
    const V3 to = pOut->mFore.y;
    pOut->mBend = acosf(fmaxf(fminf(Dot(arm.mHand.y, to), 1.0f), -1.0f));
    pOut->mTwist = TwistOn(arm.mHand, to, pOut->mFore.x);
    pOut->mThumb = ToThumb(arm.mHand, to);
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
    const float give = fminf(fmaxf(wanted - (a + b) * 0.96f, 0.0f), arm.mGive);
    shoulder = shoulder + reach * give;
    wanted -= give;
    const float stretch = fmaxf(wanted / ((a + b) * 0.995f), 1.0f);
    a *= stretch;
    b *= stretch;
    const float d = fmaxf(wanted, fabsf(a - b) + 0.001f);
    const float along = (a * a - b * b + d * d) / (2.0f * d);
    const float off = sqrtf(fmaxf(a * a - along * along, 0.0f));
    // Round the line from the shoulder to the wrist: the way down, out and back is where the elbow likes to be.
    const V3 want = Unit({arm.mRight ? -arm.mOut : arm.mOut, -1.0f, arm.mBehind});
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
    Detail::Straighten(arm, a, &best);
    // The forearm's own share of the turn.
    const float turn = Detail::ForeTurn(best.mTwist);
    best.mFore.x = About(best.mFore.x, best.mFore.y, turn);
    best.mFore.z = About(best.mFore.z, best.mFore.y, turn);
    return best;
}

// Turn 1147: an arm whose shoulder nobody sees: that of a player before his own eyes, whose gun is further out than the body under
// him would reach. The bones keep their lengths. The forearm goes from the wrist the way `way` as far as the wrist bends
// (`most`, radians), the shoulder comes along, and the upper arm swings about the forearm until that is not turned further than
// a forearm turns.
inline Solved SolveLoose(const Arm& arm, const V3& way, float most)
{
    Solved out;
    const V3 back = Unit(arm.mHand.y), wanted = Unit(way);
    const V3 across = Cross(back, wanted);
    const float sine = Length(across), off = atan2f(sine, Dot(back, wanted));
    const V3 behind = sine > 1e-4f ? About(back, across * (1.0f / sine), fminf(off, most)) : back; // from the wrist to the elbow
    out.mElbow = arm.mWrist + behind * arm.mFore;
    out.mBend = fminf(off, most);
    out.mFore.y = behind;
    // The thumb's side of the hand, swung straight on the forearm.
    const V3 turned = Cross(arm.mHand.y, behind);
    const float rest = Length(turned);
    const V3 thumb = rest > 1e-4f ? About(arm.mHand.z, turned * (1.0f / rest), out.mBend) : arm.mHand.z;
    // The upper arm goes up and back to its own shoulder, at an angle an elbow has.
    const V3 home = Unit(arm.mShoulder - out.mElbow);
    const float open = fmaxf(-0.80f, fminf(0.92f, Dot(home, behind)));
    V3 side = home - behind * Dot(home, behind);
    side = Unit(side, Unit(Cross(behind, {1.0f, 0.0f, 0.0f})));
    const auto lay = [&](const V3& to) {
        const V3 up = behind * open + to * sqrtf(1.0f - open * open); // from the elbow to the shoulder
        const V3 hinge = Unit(Cross(up, behind)); // as Detail::Lay's: across the plane of the two bones
        out.mShoulder = out.mElbow + up * arm.mUpper;
        out.mUpper.y = up;
        out.mUpper.x = hinge;
        out.mUpper.z = Cross(hinge, up);
        out.mFore.x = hinge;
        out.mFore.z = Cross(hinge, behind);
        out.mTwist = atan2f(Dot(Cross(out.mFore.z, thumb), behind), Dot(out.mFore.z, thumb));
    };
    lay(side);
    constexpr float kTurns = 1.05f;
    const float over = fabsf(out.mTwist) - kTurns;
    if (over > 0.0f)
    {
        lay(About(side, behind, out.mTwist > 0.0f ? over : -over));
    }
    return out;
}
} // namespace PortVRArm
