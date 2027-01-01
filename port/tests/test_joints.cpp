// reG2-3D: the joints' angles and ranges (port/3D/joint_limits.hpp).
#include "../3D/joint_limits.hpp"
#include "../vr/vr_arm.hpp"

#include <initializer_list>
#include <stdio.h>
#include <string.h>

using namespace PortJoints;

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

struct Frame
{
    float m[16];
};

static Frame Still()
{
    Frame f = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    return f;
}

// `f` turned about one of its own axes, degrees.
static Frame Turned(const Frame& f, int axis, float degrees)
{
    using PortVRArm::V3;
    const float* a = &f.m[axis * 4];
    Frame out = f;
    for (int r = 0; r < 3; r++)
    {
        const V3 v = PortVRArm::About({f.m[r * 4], f.m[r * 4 + 1], f.m[r * 4 + 2]}, {a[0], a[1], a[2]}, degrees / kDegrees);
        out.m[r * 4] = v.x;
        out.m[r * 4 + 1] = v.y;
        out.m[r * 4 + 2] = v.z;
    }
    return out;
}

static bool Near(float a, float b, float by = 0.1f) { return fabsf(a - b) < by; }

int main()
{
    // Each joint one way at a time, the left side; the right one is the mirror image.
    for (int side = 0; side < 2; side++)
    {
        const float left = side ? -1.0f : 1.0f;
        const Frame still = Still();
        Body body = {};
        body.mPelvis = body.mChest = body.mHead = still.m;
        Limb& limb = body.mLimb[side];
        limb.mUpperArm = limb.mForeArm = limb.mHand = limb.mThigh = limb.mCalf = limb.mFoot = limb.mToe = still.m;
        float is[kMeasures];
        MeasureBody(body, side, is);
        for (int m = 0; m < kFingerTip; m++)
        {
            CHECK(Near(is[m], 0.0f));
        }
        const Frame ahead = Turned(still, 0, 70.0f); // what hangs goes ahead
        limb.mUpperArm = limb.mForeArm = limb.mHand = limb.mThigh = limb.mCalf = limb.mFoot = limb.mToe = ahead.m;
        MeasureBody(body, side, is);
        CHECK(Near(is[kArmRaise], 70.0f) && Near(is[kHipRaise], 70.0f) && Near(is[kElbow], 0.0f) && Near(is[kKnee], 0.0f));
        const Frame out = Turned(still, 2, 40.0f * left);
        limb.mUpperArm = limb.mForeArm = limb.mHand = limb.mThigh = limb.mCalf = limb.mFoot = limb.mToe = out.m;
        MeasureBody(body, side, is);
        CHECK(Near(is[kArmOut], 40.0f) && Near(is[kHipOut], 40.0f));
        // The elbow folds ahead, the knee back; the toes go up.
        limb.mUpperArm = limb.mThigh = still.m;
        const Frame back = Turned(still, 0, -50.0f);
        limb.mForeArm = limb.mHand = ahead.m;
        limb.mCalf = back.m;
        const Frame foot = Turned(back, 0, 15.0f);
        limb.mFoot = limb.mToe = foot.m;
        MeasureBody(body, side, is);
        CHECK(Near(is[kElbow], 70.0f) && Near(is[kKnee], 50.0f) && Near(is[kAnkleUp], 15.0f) && Near(is[kElbowSide], 0.0f));
        // The palm turned to look back: the thumb goes to the body. Shared by the forearm and the wrist.
        const Frame fore = Turned(still, 1, 30.0f * left), hand = Turned(fore, 1, 20.0f * left);
        limb.mForeArm = fore.m;
        limb.mHand = hand.m;
        MeasureBody(body, side, is);
        CHECK(Near(is[kForeTwist], 50.0f) && Near(is[kHandTwist], 20.0f));
        // The wrist: with a turn of the forearm before it the ways are still the hand's.
        const Frame toThumb = Turned(hand, 0, 12.0f), toPalm = Turned(hand, 2, -25.0f * left);
        for (const Frame* p : {&toThumb, &toPalm})
        {
            limb.mHand = p->m;
            MeasureBody(body, side, is);
            CHECK(Near(is[kWristThumb], p == &toThumb ? 12.0f : 0.0f) && Near(is[kWristPalm], p == &toPalm ? 25.0f : 0.0f));
            float palm, thumb;
            WristOf(&p->m[0], &p->m[4], &p->m[8], &fore.m[4], side == 0, &palm, &thumb);
            CHECK(Near(palm, is[kWristPalm]) && Near(thumb, is[kWristThumb]));
            const float arm = PortVRArm::Detail::ToThumb({{p->m[0], p->m[1], p->m[2]}, {p->m[4], p->m[5], p->m[6]}, {p->m[8], p->m[9], p->m[10]}},
                                                          {fore.m[4], fore.m[5], fore.m[6]});
            CHECK(Near(arm * kDegrees, thumb));
        }
    }
    // Half way between two bodies that lie the other way round.
    const Frame one = Turned(Still(), 0, 20.0f), other = Turned(one, 1, 170.0f);
    Frame half = Still();
    TurnBetween(one.m, other.m, 0.5f, half.m);
    const Frame wanted = Turned(one, 1, 85.0f);
    for (int i = 0; i < 12; i++)
    {
        CHECK(Near(half.m[i], wanted.m[i], 1e-3f));
    }
    // A joint eases to the end of its range: 1:1 first, never past it, never back, no step.
    float before = -200.0f;
    for (float v = -200.0f; v <= 200.0f; v += 0.5f)
    {
        const float eased = Ease(v, -32.0f, 18.0f);
        CHECK(eased >= -32.0f && eased <= 18.0f && eased >= before - 1e-4f && eased - before < 0.51f + (v == -200.0f ? 200.0f : 0.0f));
        CHECK(v < -26.0f || v > 14.7f || Near(eased, v, 1e-3f));
        before = eased;
    }
    CHECK(WristLoad(0.0f, -32.0f) > 0.99f && WristLoad(-32.0f, 0.0f) < 0.6f);
    CHECK(Beyond(kWristThumb, -40.0f) == 8.0f && Beyond(kWristThumb, 5.0f) == 0.0f);
    const float a[3] = {0, 0, 0}, b[3] = {0, 1, 0}, c[3] = {1, 0.5f, -1}, d[3] = {1, 0.5f, 1}, e[3] = {0, 3, 0}, f[3] = {0, 4, 0};
    CHECK(Near(Between(a, b, c, d), 1.0f, 1e-4f) && Near(Between(a, b, e, f), 2.0f, 1e-4f));
    printf(sFailed ? "%d checks failed\n" : "all checks passed\n", sFailed);
    return sFailed ? 1 : 0;
}
