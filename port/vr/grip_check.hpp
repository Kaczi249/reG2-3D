// reG2-3D (turn 1186): how deep the skin of a hand is in what it holds, and how far its fingers are from it. Points against
// closed meshes: the posed vertices themselves are measured, not the bones with a thickness that hand_fit.hpp closes a hand with.
// For the tests only (`grips write`, tools/audit/gripcheck.py). Nothing of the game is here: port/tests/test_vr.cpp covers it.
#pragma once

#include "hand_fit.hpp"

namespace PortGripCheck
{
using PortVRHand::Triangle;
using PortVRHand::V3;

enum Part
{
    kIndex,
    kMiddle,
    kRing,
    kLittle,
    kThumb,
    kPalm,
    kForeArm,
    kParts,
    kOther = kParts // the rest of the arm: it stops a point, and is not measured itself
};
inline const char* NameOf(int part)
{
    static const char* const kNames[kParts + 1] = {"index", "middle", "ring", "little", "thumb", "palm", "forearm", "arm"};
    return kNames[part];
}

// The skin of one arm.
struct Skin
{
    std::vector<V3> mPoint;
    std::vector<int> mPart;       // of each point
    std::vector<int> mTriangle;   // three points each
};

// Whether `p` is inside the mesh: by how much of everything round it the mesh takes up, counted by the side it shows (the winding
// number, Van Oosterom and Strackee's solid angles). A ray would do for closed meshes; a gun has parts without a lid and an arm ends
// at the sleeve, and a ray that gets out there says anything.
inline bool Within(const V3& p, const std::vector<Triangle>& thing)
{
    float sum = 0.0f;
    for (const Triangle& t : thing)
    {
        const V3 a = t.a - p, b = t.b - p, c = t.c - p;
        const float la = Length(a), lb = Length(b), lc = Length(c);
        const float up = Dot(a, Cross(b, c)), down = la * lb * lc + Dot(a, b) * lc + Dot(b, c) * la + Dot(c, a) * lb;
        // (atan2 of a small ratio is the ratio: most of a gun is far from the point)
        sum += down > 0.0f && fabsf(up) < 0.02f * down ? up / down : atan2f(up, down);
    }
    return sum > 3.1415927f; // half of 4 pi, and each angle is two of these
}

// What of a mesh is its outside: the parts of a gun stand in each other, and a wall inside is not the way out. Only what is near one
// of the two hands is looked at, and of that the part `slice` of `slices`.
inline std::vector<Triangle> Outside(const std::vector<Triangle>& thing, const Skin hands[2], size_t slice = 0, size_t slices = 1)
{
    const float kNear = 0.009f;
    V3 low[2], high[2];
    for (int side = 0; side < 2; side++)
    {
        low[side] = {1e9f, 1e9f, 1e9f};
        high[side] = {-1e9f, -1e9f, -1e9f};
        for (size_t i = 0; i < hands[side].mPoint.size(); i++)
        {
            const V3& p = hands[side].mPoint[i];
            if (hands[side].mPart[i] < kForeArm)
            {
                low[side] = {fminf(low[side].x, p.x - kNear), fminf(low[side].y, p.y - kNear), fminf(low[side].z, p.z - kNear)};
                high[side] = {fmaxf(high[side].x, p.x + kNear), fmaxf(high[side].y, p.y + kNear), fmaxf(high[side].z, p.z + kNear)};
            }
        }
    }
    std::vector<Triangle> out;
    for (size_t at = slice; at < thing.size(); at += slices)
    {
        const Triangle& t = thing[at];
        const V3 n = Cross(t.b - t.a, t.c - t.a), middle = (t.a + t.b + t.c) * (1.0f / 3.0f);
        bool near_ = false;
        for (int side = 0; side < 2; side++)
        {
            near_ = near_ || (middle.x > low[side].x && middle.y > low[side].y && middle.z > low[side].z && middle.x < high[side].x &&
                              middle.y < high[side].y && middle.z < high[side].z);
        }
        if (near_ && Length(n) > 1e-14f && !Within(middle + PortVRArm::Unit(n) * 0.00006f, thing))
        {
            out.push_back(t);
        }
    }
    return out;
}

struct Depth
{
    int mPoints = 0, mIn = 0; // of the part, and how many of them are inside
    float mDeepest = 0.0f;
    double mSum = 0.0;
};

// `outside`: Outside(thing).
inline void DepthOf(const Skin& skin, const std::vector<Triangle>& thing, const std::vector<Triangle>& outside, Depth out[kParts])
{
    V3 low = {1e9f, 1e9f, 1e9f}, high = {-1e9f, -1e9f, -1e9f};
    for (const Triangle& t : thing)
    {
        for (const V3& p : {t.a, t.b, t.c})
        {
            low = {fminf(low.x, p.x), fminf(low.y, p.y), fminf(low.z, p.z)};
            high = {fmaxf(high.x, p.x), fmaxf(high.y, p.y), fmaxf(high.z, p.z)};
        }
    }
    for (size_t i = 0; i < skin.mPoint.size(); i++)
    {
        const int part = skin.mPart[i];
        if (part >= kParts)
        {
            continue;
        }
        Depth& d = out[part];
        d.mPoints++;
        const V3& p = skin.mPoint[i];
        if (p.x < low.x || p.y < low.y || p.z < low.z || p.x > high.x || p.y > high.y || p.z > high.z || !Within(p, thing))
        {
            continue;
        }
        float deep = 0.02f;
        for (const Triangle& t : outside)
        {
            if (fminf(t.a.x, fminf(t.b.x, t.c.x)) < p.x + deep && fmaxf(t.a.x, fmaxf(t.b.x, t.c.x)) > p.x - deep &&
                fminf(t.a.y, fminf(t.b.y, t.c.y)) < p.y + deep && fmaxf(t.a.y, fmaxf(t.b.y, t.c.y)) > p.y - deep &&
                fminf(t.a.z, fminf(t.b.z, t.c.z)) < p.z + deep && fmaxf(t.a.z, fmaxf(t.b.z, t.c.z)) > p.z - deep)
            {
                deep = fminf(deep, PortVRHand::PointTriangle(p, t));
            }
        }
        d.mIn++;
        d.mSum += static_cast<double>(deep);
        d.mDeepest = fmaxf(d.mDeepest, deep);
    }
}

// How far the nearest point of each part is from the thing, `reach` at the most, and the share of its points nearer than `touch`.
inline void GapOf(const Skin& skin, const std::vector<Triangle>& thing, float reach, float touch, float gap[kParts], float share[kParts])
{
    int count[kParts] = {}, near_[kParts] = {};
    for (int i = 0; i < kParts; i++)
    {
        gap[i] = reach;
        share[i] = 0.0f;
    }
    for (size_t i = 0; i < skin.mPoint.size(); i++)
    {
        const int part = skin.mPart[i];
        if (part >= kForeArm)
        {
            continue;
        }
        float away = reach;
        const V3& p = skin.mPoint[i];
        for (const Triangle& t : thing)
        {
            if (fminf(t.a.x, fminf(t.b.x, t.c.x)) < p.x + away && fmaxf(t.a.x, fmaxf(t.b.x, t.c.x)) > p.x - away &&
                fminf(t.a.y, fminf(t.b.y, t.c.y)) < p.y + away && fmaxf(t.a.y, fmaxf(t.b.y, t.c.y)) > p.y - away &&
                fminf(t.a.z, fminf(t.b.z, t.c.z)) < p.z + away && fmaxf(t.a.z, fmaxf(t.b.z, t.c.z)) > p.z - away)
            {
                away = fminf(away, PortVRHand::PointTriangle(p, t));
            }
        }
        gap[part] = fminf(gap[part], away);
        count[part]++;
        near_[part] += away < touch ? 1 : 0;
    }
    for (int i = 0; i < kParts; i++)
    {
        share[i] = count[i] ? static_cast<float>(near_[i]) / static_cast<float>(count[i]) : 0.0f;
    }
}

// The triangles of a skin: all of them, or those of one part.
inline std::vector<Triangle> MeshOf(const Skin& skin, int part = -1)
{
    std::vector<Triangle> out;
    for (size_t i = 0; i + 2 < skin.mTriangle.size(); i += 3)
    {
        const size_t a = static_cast<size_t>(skin.mTriangle[i]), b = static_cast<size_t>(skin.mTriangle[i + 1]), c = static_cast<size_t>(skin.mTriangle[i + 2]);
        if (part < 0 || (skin.mPart[a] == part && skin.mPart[b] == part && skin.mPart[c] == part))
        {
            out.push_back({skin.mPoint[a], skin.mPoint[b], skin.mPoint[c]});
        }
    }
    return out;
}

// The fingers of one hand in each other: how deep each of them is in the others.
inline void DepthOfOwn(const Skin& skin, Depth out[kParts])
{
    for (int other = 0; other <= kThumb; other++)
    {
        const std::vector<Triangle> mesh = MeshOf(skin, other);
        Skin rest;
        for (size_t i = 0; i < skin.mPoint.size(); i++)
        {
            if (skin.mPart[i] <= kThumb && skin.mPart[i] != other)
            {
                rest.mPoint.push_back(skin.mPoint[i]);
                rest.mPart.push_back(skin.mPart[i]);
            }
        }
        Depth now[kParts];
        DepthOf(rest, mesh, mesh, now);
        for (int p = 0; p < kParts; p++)
        {
            out[p].mPoints = now[p].mPoints ? now[p].mPoints : out[p].mPoints;
            out[p].mIn += now[p].mIn;
            out[p].mSum += now[p].mSum;
            out[p].mDeepest = fmaxf(out[p].mDeepest, now[p].mDeepest);
        }
    }
}
} // namespace PortGripCheck
