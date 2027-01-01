// reG2-3D, PLAN-VR (turn 1111): a hand closed round a thing. The hand is read from the body's own model (its joints and how
// thick the flesh on them is, HandOf in models3d_draw.cpp), the thing is any mesh: a gun, a magazine, the rim of a steering
// wheel. The thing is laid against the palm, then every finger closes joint by joint until it touches, as a real one does, so
// nothing has to be set out by hand for each gun and nothing floats beside the fingers or stands in them.
//
// The hand's space (cells, the wrist at 0): +x is the way the right palm looks, the open fingers point along -y and the thumb
// is at -z. A left hand is the mirror image of the right one: the caller mirrors the thing.
// Nothing of the game or of OpenXR is here: port/tests/test_vr.cpp covers it.
#pragma once

#include "vr_arm.hpp"

#include <string.h>
#include <vector>

namespace PortVRHand
{
using PortVRArm::V3;
using PortVRArm::Cross;
using PortVRArm::Dot;
using PortVRArm::Length;

const int kThumbSteps = 7; // from the open thumb to the one of a fist
const int kThumbDrops = 4; // and down along the palm, kThumbDrop radians each
const float kThumbDrop = 0.22f;
const int kThumbSwings = 6; // and out of the palm, across the back of a grip to its other side, kThumbSwing radians each
const float kThumbSwing = 0.24f;
const int kThumbPlaces = kThumbSwings * kThumbDrops * kThumbSteps * kThumbSteps;
// The two bones after a thumb that is swung out bend back again by these parts of the swing.
const float kThumbBack[2] = {0.55f, 0.30f};

struct Triangle
{
    V3 a, b, c;
};

struct Hand
{
    V3 mJoint[4][3];           // index .. little finger, from the knuckle on
    V3 mTip[4];                // the middle of the last joint's end
    float mThick[4][3] = {};   // the radius of the flesh round each bone
    float mOpen[4][3] = {};    // the angles of the open hand and of the fist, about z
    float mFist[4][3] = {};
    // The thumb's last two bones (the joint, the next one, the tip): by how far its root is brought round before the palm,
    // by how far the two are bent, and by how far all of it is let down towards the fingers
    // and swung out of the palm.
    V3 mThumb[kThumbSwings][kThumbDrops][kThumbSteps][kThumbSteps][3];
    float mThumbThick = 0.002f;
    std::vector<V3> mPalm;     // the skin of the palm
};

struct Grasp
{
    V3 mShift;                 // what the thing has to be moved by to lie in the palm
    float mAngle[4][3] = {};   // of the fingers round it
    float mTrigger[3] = {};    // the first finger on the trigger, when there is one
    float mThumbRoot = 0.0f, mThumb = 0.0f; // how far the thumb is brought round and bent: 1 open .. -1 a fist
    float mThumbDrop = 0.0f;   // and let down (radians)
    float mThumbSwing = 0.0f;  // and swung out of the palm (radians)
    int mTouching = 0;         // how many of the four fingers reached it
    bool mOn = false;
};

inline float PointTriangle(const V3& p, const Triangle& t)
{
    // (Ericson, Real-Time Collision Detection 5.1.5)
    const V3 ab = t.b - t.a, ac = t.c - t.a, ap = p - t.a;
    const float d1 = Dot(ab, ap), d2 = Dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f)
    {
        return Length(ap);
    }
    const V3 bp = p - t.b;
    const float d3 = Dot(ab, bp), d4 = Dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3)
    {
        return Length(bp);
    }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f)
    {
        return Length(ap - ab * (d1 / fmaxf(d1 - d3, 1e-12f)));
    }
    const V3 cp = p - t.c;
    const float d5 = Dot(ab, cp), d6 = Dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6)
    {
        return Length(cp);
    }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f)
    {
        return Length(ap - ac * (d2 / fmaxf(d2 - d6, 1e-12f)));
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f)
    {
        return Length(bp - (t.c - t.b) * ((d4 - d3) / fmaxf((d4 - d3) + (d5 - d6), 1e-12f)));
    }
    const V3 n = Cross(ab, ac);
    const float size = Length(n);
    return size > 1e-12f ? fabsf(Dot(n, ap)) / size : Length(ap);
}

inline bool Crosses(const V3& from, const V3& to, const Triangle& t)
{
    const V3 way = to - from, e1 = t.b - t.a, e2 = t.c - t.a, h = Cross(way, e2);
    const float det = Dot(e1, h);
    if (fabsf(det) < 1e-14f)
    {
        return false;
    }
    const V3 s = from - t.a, q = Cross(s, e1);
    const float u = Dot(s, h) / det, v = Dot(way, q) / det, at = Dot(e2, q) / det;
    return u >= 0.0f && v >= 0.0f && u + v <= 1.0f && at >= 0.0f && at <= 1.0f;
}

// How near a bone comes to the thing, up to `reach`; 0 for a bone that goes through its skin.
inline float Clearance(const V3& from, const V3& to, const std::vector<Triangle>& thing, float reach)
{
    const V3 low = {fminf(from.x, to.x), fminf(from.y, to.y), fminf(from.z, to.z)};
    const V3 high = {fmaxf(from.x, to.x), fmaxf(from.y, to.y), fmaxf(from.z, to.z)};
    float best = reach; // what is further than the nearest so far is passed over by its box
    for (const Triangle& t : thing)
    {
        if (fminf(t.a.x, fminf(t.b.x, t.c.x)) > high.x + best || fmaxf(t.a.x, fmaxf(t.b.x, t.c.x)) < low.x - best ||
            fminf(t.a.y, fminf(t.b.y, t.c.y)) > high.y + best || fmaxf(t.a.y, fmaxf(t.b.y, t.c.y)) < low.y - best ||
            fminf(t.a.z, fminf(t.b.z, t.c.z)) > high.z + best || fmaxf(t.a.z, fmaxf(t.b.z, t.c.z)) < low.z - best)
        {
            continue;
        }
        if (Crosses(from, to, t))
        {
            return 0.0f;
        }
        for (int i = 0; i <= 3; i++)
        {
            best = fminf(best, PointTriangle(from + (to - from) * (static_cast<float>(i) / 3.0f), t));
        }
    }
    return best;
}

// Whether a point is inside a closed mesh: how many times its skin is left, against how many times it is entered, on a way
// out. The parts of a gun stand in each other, so it is the difference that counts.
inline bool Inside(const V3& p, const std::vector<Triangle>& thing)
{
    const V3 out = p + V3{0.031f, 0.017f, -0.293f};
    int left = 0;
    for (const Triangle& t : thing)
    {
        if (fmaxf(t.a.z, fmaxf(t.b.z, t.c.z)) >= out.z && fminf(t.a.z, fminf(t.b.z, t.c.z)) <= p.z && Crosses(p, out, t))
        {
            left += Dot(out - p, Cross(t.b - t.a, t.c - t.a)) > 0.0f ? 1 : -1;
        }
    }
    return left != 0;
}

inline V3 AboutZ(const V3& v, float angle)
{
    const float c = cosf(angle), s = sinf(angle);
    return {v.x * c - v.y * s, v.x * s + v.y * c, v.z};
}

// A finger with its joints at these angles: the three joints and the tip.
inline void FingerAt(const Hand& hand, int finger, const float angle[3], V3 out[4])
{
    const V3* j = hand.mJoint[finger];
    const V3 bone[3] = {j[1] - j[0], j[2] - j[1], hand.mTip[finger] - j[2]};
    float turned = 0.0f;
    out[0] = j[0];
    for (int i = 0; i < 3; i++)
    {
        turned += angle[i];
        out[i + 1] = out[i] + AboutZ(bone[i], turned);
    }
}

// The way along +x the thing has to go to lie on the palm: both seen along x as height fields of small squares. `give` is
// how far the flesh yields.
inline float ToPalm(const Hand& hand, const std::vector<Triangle>& thing, const V3& shift, float give)
{
    const int kSide = 48;
    const float kSquare = 0.0010f, kFromY = -0.042f, kFromZ = -0.018f;
    static thread_local float skin[kSide][kSide], near_[kSide][kSide];
    for (int y = 0; y < kSide; y++)
    {
        for (int z = 0; z < kSide; z++)
        {
            skin[y][z] = -1.0f;
            near_[y][z] = 1.0f;
        }
    }
    const auto cell = [&](float v, float from) { return static_cast<int>(floorf((v - from) / kSquare)); };
    for (const V3& p : hand.mPalm)
    {
        const int y = cell(p.y, kFromY), z = cell(p.z, kFromZ);
        for (int dy = -1; dy <= 1; dy++) // the skin's points are further apart than the squares
        {
            for (int dz = -1; dz <= 1; dz++)
            {
                if (y + dy >= 0 && y + dy < kSide && z + dz >= 0 && z + dz < kSide)
                {
                    skin[y + dy][z + dz] = fmaxf(skin[y + dy][z + dz], p.x);
                }
            }
        }
    }
    for (const Triangle& t : thing)
    {
        const V3 a = t.a + shift, b = t.b + shift, c = t.c + shift;
        const int y0 = cell(fminf(a.y, fminf(b.y, c.y)), kFromY), y1 = cell(fmaxf(a.y, fmaxf(b.y, c.y)), kFromY);
        const int z0 = cell(fminf(a.z, fminf(b.z, c.z)), kFromZ), z1 = cell(fmaxf(a.z, fmaxf(b.z, c.z)), kFromZ);
        const float area = (b.y - a.y) * (c.z - a.z) - (c.y - a.y) * (b.z - a.z);
        if (fabsf(area) < 1e-12f)
        {
            continue;
        }
        for (int y = y0 > 0 ? y0 : 0; y <= y1 && y < kSide; y++)
        {
            for (int z = z0 > 0 ? z0 : 0; z <= z1 && z < kSide; z++)
            {
                const float py = kFromY + (static_cast<float>(y) + 0.5f) * kSquare, pz = kFromZ + (static_cast<float>(z) + 0.5f) * kSquare;
                const float v = ((py - a.y) * (c.z - a.z) - (c.y - a.y) * (pz - a.z)) / area;
                const float w = ((b.y - a.y) * (pz - a.z) - (py - a.y) * (b.z - a.z)) / area;
                if (v >= -0.02f && w >= -0.02f && v + w <= 1.02f)
                {
                    near_[y][z] = fminf(near_[y][z], a.x + (b.x - a.x) * v + (c.x - a.x) * w);
                }
            }
        }
    }
    float out = -1.0f;
    for (int y = 0; y < kSide; y++)
    {
        for (int z = 0; z < kSide; z++)
        {
            if (skin[y][z] > -0.9f && near_[y][z] < 0.9f)
            {
                out = fmaxf(out, skin[y][z] - near_[y][z]);
            }
        }
    }
    return out > -0.9f ? out - give : 0.0f;
}

// `at` is where the thing's own origin goes in y and z (its x is found here). `trigger`: the point the first finger pulls at,
// in the thing's own space; null for a thing without one, and then that finger closes with the others. `press`: how far the
// thing is pressed into the flesh of the palm. `wrap`: every bone of the fingers is laid on the thing, as on a gun's grip.
inline Grasp Close(const Hand& hand, const std::vector<Triangle>& thing, const V3& at, const V3* trigger = nullptr,
                   const V3* rest = nullptr, float press = 0.0009f, bool wrap = false)
{
    const float kTouch = 0.80f; // the flesh gives: a finger stops this much of its radius away
    const int kSteps = 40;
    Grasp grasp;
    grasp.mOn = true;
    grasp.mShift = {ToPalm(hand, thing, at, press), at.y, at.z};
    std::vector<Triangle> held, whole;
    held.reserve(thing.size());
    whole.reserve(thing.size());
    for (const Triangle& t : thing)
    {
        const Triangle moved = {t.a + grasp.mShift, t.b + grasp.mShift, t.c + grasp.mShift};
        whole.push_back(moved);
        const float y = fmaxf(moved.a.y, fmaxf(moved.b.y, moved.c.y)), z = fminf(moved.a.z, fminf(moved.b.z, moved.c.z));
        // What stands well ahead of a trigger (a magazine before its guard) is past the fingers once they are closed.
        const bool ahead = trigger && y < trigger->y + grasp.mShift.y - 0.0105f;
        const float top = fminf(moved.a.y, fminf(moved.b.y, moved.c.y)), low = fmaxf(moved.a.z, fmaxf(moved.b.z, moved.c.z));
        if (!ahead && y > -0.06f && top < 0.02f && z < 0.022f && low > -0.026f) // what a finger can reach
        {
            held.push_back(moved);
        }
    }
    for (int f = 0; f < 4; f++)
    {
        float* angle = grasp.mAngle[f];
        bool stopped[3] = {};
        for (int i = 0; i < 3; i++)
        {
            angle[i] = hand.mOpen[f][i];
        }
        V3 p[4];
        const bool straight = f == 0 && trigger;
        for (int step = 1; step <= kSteps && !stopped[2]; step++)
        {
            const float t = static_cast<float>(step) / static_cast<float>(kSteps);
            float next[3];
            for (int i = 0; i < 3; i++)
            {
                // Off the trigger the first finger lies along the gun: only its knuckle closes.
                const float shut = straight ? (i == 0 ? hand.mFist[f][0] : 0.10f) : hand.mFist[f][i];
                next[i] = stopped[i] ? angle[i] : hand.mOpen[f][i] + (shut - hand.mOpen[f][i]) * t;
            }
            FingerAt(hand, f, next, p);
            int hit = -1;
            for (int i = 0; i < 3; i++)
            {
                if (!stopped[i] && Clearance(p[i], p[i + 1], held, hand.mThick[f][i]) < kTouch * hand.mThick[f][i])
                {
                    hit = i;
                }
            }
            for (int i = 0; i < 3; i++)
            {
                stopped[i] = stopped[i] || i <= hit;
                if (!stopped[i])
                {
                    angle[i] = next[i];
                }
            }
            if (straight && hit >= 0)
            {
                break;
            }
        }
        const bool touching = stopped[0] || stopped[1] || stopped[2];
        grasp.mTouching += touching ? 1 : 0;
        for (int i = 0; i < 3 && !touching && f > 0; i++)
        {
            angle[i] = grasp.mAngle[f - 1][i]; // past the end of the thing: it goes with the finger beside it
        }
    }
    if (trigger || wrap)
    {
        // Closed all at once the fingers come against the front of a gun's grip with their tips and stay there, stretched. A
        // hand that holds one lays every bone of them on it and gets as far round it as they go.
        for (int f = trigger ? 1 : 0; f < 4; f++)
        {
            float least = 1e9f, found[3] = {};
            // Every other place first, then the ones round the best of them.
            int middleA = 0, middleB = 0, bestA = 0, bestB = 0;
            for (int step = 0; step < (7 * 7 + 3 * 3) * 4; step++)
            {
                const int place = step / 4;
                if (step == 7 * 7 * 4)
                {
                    middleA = bestA;
                    middleB = bestB;
                }
                const int a = place < 49 ? 2 * (place / 7) : middleA + (place - 49) / 3 - 1;
                const int b = place < 49 ? 2 * (place % 7) : middleB + (place - 49) % 3 - 1;
                const float second = 0.35f + 0.11f * static_cast<float>(b);
                const float angle[3] = {0.20f + 0.09f * static_cast<float>(a), second, second * (0.35f + 0.15f * static_cast<float>(step % 4))};
                V3 p[4];
                FingerAt(hand, f, angle, p);
                float cost = -0.0011f * (angle[0] + angle[1] + angle[2]);
                for (int i = 0; i < 3 && f > (trigger ? 1 : 0); i++)
                {
                    cost += 0.0016f * fabsf(angle[i] - grasp.mAngle[f - 1][i]); // beside its neighbour
                }
                for (int i = 2; i >= 0 && cost < least; i--)
                {
                    const float want = kTouch * hand.mThick[f][i], off = Clearance(p[i], p[i + 1], held, 4.0f * want) - want;
                    cost += (i ? 1.0f : 0.5f) * (off < 0.0f ? -5.0f * off : off);
                }
                if (cost < least)
                {
                    least = cost;
                    bestA = a;
                    bestB = b;
                    memcpy(found, angle, sizeof(found));
                }
            }
            memcpy(grasp.mAngle[f], found, sizeof(found));
        }
    }
    if (trigger)
    {
        // The pad of the last joint on the trigger, the two first ones clear of the gun's side.
        const V3 to = *trigger + grasp.mShift;
        float best = 1.0f;
        for (int a = 0; a <= 18; a++)
        {
            for (int b = 0; b <= 18; b++)
            {
                const float first = hand.mOpen[0][0] + (hand.mFist[0][0] - hand.mOpen[0][0]) * static_cast<float>(a) / 18.0f;
                const float second = hand.mFist[0][1] * static_cast<float>(b) / 18.0f;
                const float angle[3] = {first, second, 0.45f * second};
                V3 p[4];
                FingerAt(hand, 0, angle, p);
                const V3 pad = p[2] + (p[3] - p[2]) * 0.55f;
                // Each bone for itself: with the two added up one went through the guard while the other had room to spare. The last
                // one is on the trigger and gives there.
                float off = Length({pad.x - to.x, pad.y - to.y, 0.0f});
                for (int i = 0; i < 3 && off < best; i++)
                {
                    const float need = (i < 2 ? kTouch : 0.5f) * hand.mThick[0][i];
                    off += 3.0f * fmaxf(need - Clearance(p[i], p[i + 1], held, hand.mThick[0][i]), 0.0f);
                }
                if (off < best)
                {
                    best = off;
                    for (int i = 0; i < 3; i++)
                    {
                        grasp.mTrigger[i] = angle[i];
                    }
                }
            }
        }
    }
    // The thumb: of all its places the one that lies on the thing without going in.
    float best = 1e9f;
    for (int step = 0; step < kThumbPlaces; step++)
    {
        const int root = step / kThumbSteps % kThumbSteps, bend = step % kThumbSteps;
        const int drop = step / (kThumbSteps * kThumbSteps) % kThumbDrops, swing = step / (kThumbSteps * kThumbSteps * kThumbDrops);
        const V3* p = hand.mThumb[swing][drop][root][bend];
        // `rest` is where the end of the thumb belongs on this thing: along the far side of a gun's grip.
        const float off = rest ? 2.0f * Length(p[2] - (*rest + grasp.mShift)) : 0.0f;
        if (off >= best)
        {
            continue;
        }
        const float r = hand.mThumbThick, wide = 6.0f * r, want = kTouch * r;
        const float a = Clearance(p[0], p[1], held, wide), b = Clearance(p[1], p[2], held, wide);
        const float in = fmaxf(want - a, 0.0f) + 2.0f * fmaxf(want - b, 0.0f);
        const float open = 1.0f - 2.0f * static_cast<float>(root) / static_cast<float>(kThumbSteps - 1);
        const float bent = 1.0f - 2.0f * static_cast<float>(bend) / static_cast<float>(kThumbSteps - 1);
        // Round to the far side of it, as a hand that holds has its thumb, and not behind it.
        const float score = off + in * 6.0f + (rest ? 0.2f : 1.0f) * 0.5f * fmaxf(a - want, 0.0f) + fmaxf(b - want, 0.0f) + (a <= 0.0f || b <= 0.0f ? 6.0f * r : 0.0f) +
                            0.8f * fmaxf(0.004f + grasp.mShift.x - p[2].x, 0.0f) + 0.0004f * (fabsf(open) + fabsf(bent) + static_cast<float>(drop) + static_cast<float>(swing));
        if (score < best && !Inside(p[1], whole) && !Inside(p[2], whole))
        {
            best = score;
            grasp.mThumbRoot = open;
            grasp.mThumb = bent;
            grasp.mThumbDrop = kThumbDrop * static_cast<float>(drop);
            grasp.mThumbSwing = kThumbSwing * static_cast<float>(swing);
        }
    }
    return grasp;
}

// A straight bar along z round (0, 0): the rim of a steering wheel where a fist is, a handle.
inline std::vector<Triangle> Bar(float radius, float half)
{
    std::vector<Triangle> out;
    const int kSides = 12;
    for (int i = 0; i < kSides; i++)
    {
        const float a = 6.2831853f * static_cast<float>(i) / kSides, b = 6.2831853f * static_cast<float>(i + 1) / kSides;
        const V3 p = {cosf(a) * radius, sinf(a) * radius, -half}, q = {cosf(b) * radius, sinf(b) * radius, -half};
        const V3 r = {p.x, p.y, half}, s = {q.x, q.y, half};
        out.push_back({p, q, r});
        out.push_back({q, s, r});
    }
    return out;
}
} // namespace PortVRHand
