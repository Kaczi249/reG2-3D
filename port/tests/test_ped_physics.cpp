// reG2-3D: the bodies' physics (port/3D/ped_physics.cpp).
#include "../3D/ped_physics.hpp"

#include <math.h>
#include <stdio.h>

using namespace PortPedPhysics;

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

static float Far(const V& a, const V& b)
{
    return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

// A man on his feet at the origin, looking along +y, his left at +x (the level's axes).
static const V kStanding[kNodes] = {{0, 0, 0.193f},          {0, 0, 0.330f},           {0, 0.004f, 0.404f},
                                    {0.050f, 0, 0.300f},     {-0.050f, 0, 0.300f},     {0.054f, -0.004f, 0.235f},
                                    {-0.054f, -0.004f, 0.235f}, {0.054f, 0.004f, 0.180f}, {-0.054f, 0.004f, 0.180f},
                                    {0.022f, 0, 0.183f},     {-0.022f, 0, 0.183f},     {0.022f, 0.006f, 0.094f},
                                    {-0.022f, 0.006f, 0.094f}, {0.022f, 0, 0.014f},    {-0.022f, 0, 0.014f}};

static Floor Level(float, float, float, float* pHeight)
{
    *pHeight = 0.0f;
    return Floor::kGround;
}

static Floor Covered(float, float, float, float*)
{
    return Floor::kWall;
}

static Floor Ramp(float, float y, float, float* pHeight)
{
    *pHeight = y * 0.5f;
    return Floor::kGround;
}

static Floor Beside(float x, float, float, float* pHeight)
{
    *pHeight = 0.0f;
    return x > 0.12f ? Floor::kWall : Floor::kGround;
}

static void TestMove()
{
    Living body;
    Motion m;
    Step step = {5.0f, 5.0f, 2.0f, 0.0f, 1.0f / 60.0f, 0.0f, false, false};
    for (int i = 0; i < 60; i++)
    {
        Move(body, step, &m);
    }
    CHECK(fabsf(m.mNod) < 1e-5f && fabsf(m.mRoll) < 1e-5f && fabsf(m.mYaw) < 1e-5f && m.mCrouch < 1e-5f);
    // Off at a run along +y, the way he looks: he leans forward (a negative nod) and his arms stay behind.
    float least = 0.0f, arm = 0.0f;
    for (int i = 0; i < 90; i++)
    {
        step.mY += 2.4f * step.mDt;
        Move(body, step, &m);
        least = fminf(least, m.mNod);
        arm = fminf(arm, m.mArmSwing);
    }
    CHECK(least < -0.05f && least > -0.35f);
    CHECK(arm < -0.05f);
    CHECK(fabsf(m.mNod) < 0.03f); // at an even pace he stands up again
    // He stops: back on his heels.
    float most = 0.0f;
    for (int i = 0; i < 90; i++)
    {
        Move(body, step, &m);
        most = fmaxf(most, m.mNod);
    }
    CHECK(most > 0.05f && fabsf(m.mNod) < 0.02f);
    // Turned to the left at once: the shoulders still look to the right, and come round without a long swing.
    step.mAngle += 1.0f;
    Move(body, step, &m);
    CHECK(m.mYaw > 0.3f && m.mTurnStep > 0.0f);
    for (int i = 0; i < 90; i++)
    {
        Move(body, step, &m);
        CHECK(m.mYaw < 0.61f && m.mYaw > -0.12f);
    }
    CHECK(fabsf(m.mYaw) < 0.01f && m.mTurnStep < 0.01f);
    // A turn over the seam of the circle is a small one.
    step.mAngle = 3.10f;
    for (int i = 0; i < 90; i++)
    {
        Move(body, step, &m);
    }
    step.mAngle = -3.10f;
    Move(body, step, &m);
    CHECK(fabsf(m.mYaw) < 0.10f);
    // A landing bends the knees, and only for a moment.
    step.mAir = true;
    for (int i = 0; i < 24; i++)
    {
        Move(body, step, &m);
    }
    step.mAir = false;
    float deep = 0.0f;
    for (int i = 0; i < 90; i++)
    {
        Move(body, step, &m);
        deep = fmaxf(deep, m.mCrouch);
    }
    CHECK(deep > 0.010f && deep < 0.051f && fabsf(m.mCrouch) < 0.003f);
    // Somewhere else at once, and a game that stands still: no motion.
    step.mX += 30.0f;
    Move(body, step, &m);
    CHECK(m.mNod == 0.0f && m.mRoll == 0.0f);
    step.mDt = 0.0f;
    step.mX += 0.1f;
    Move(body, step, &m);
    CHECK(m.mNod == 0.0f);
    // Any time step, however long, stays in bounds.
    step.mDt = 0.25f;
    for (int i = 0; i < 200; i++)
    {
        step.mX += (i & 1) ? 0.5f : -0.5f;
        step.mAngle += 2.5f;
        Move(body, step, &m);
        CHECK(fabsf(m.mNod) < 0.6f && fabsf(m.mRoll) < 0.6f && fabsf(m.mYaw) < 0.7f && fabsf(m.mArmSwing) < 1.2f);
    }
}

static void TestReach()
{
    const V root = {0, 0, 1}, pole = {0, 1, 0};
    V to = {0.1f, 0, 0.9f}, middle;
    CHECK(Reach(root, 0.09f, 0.08f, pole, &to, &middle));
    CHECK(fabsf(Far(root, middle) - 0.09f) < 1e-4f && fabsf(Far(middle, to) - 0.08f) < 1e-4f);
    CHECK(Far(to, {0.1f, 0, 0.9f}) < 1e-4f && middle.y > 0.0f);
    to = {5, 0, 1};
    CHECK(Reach(root, 0.09f, 0.08f, pole, &to, &middle)); // too far: at full stretch
    CHECK(fabsf(Far(root, to) - 0.17f) < 1e-3f);
    to = {0, 0.01f, 1};
    CHECK(Reach(root, 0.09f, 0.03f, {0, 1, 0}, &to, &middle)); // too close, and the pole along the way
    CHECK(fabsf(Far(root, middle) - 0.09f) < 1e-4f);
    to = root;
    CHECK(!Reach(root, 0.09f, 0.08f, pole, &to, &middle));
}

// `ahead` and `side`: the way the clip lays him down, over half a second.
static void Lying(float time, float ahead, float side, V out[kNodes])
{
    const float turn = fminf(time / 0.5f, 1.0f) * 1.5707963f, middle = 0.193f;
    for (int i = 0; i < kNodes; i++)
    {
        const float up = kStanding[i].z - middle * sinf(turn), flat = kStanding[i].z * sinf(turn) - middle * sinf(turn);
        out[i] = kStanding[i];
        out[i].x += ahead == 0.0f ? side * flat : 0.0f;
        out[i].y += ahead * flat;
        out[i].z = fmaxf(up * cosf(turn) + middle * sinf(turn) * cosf(turn), 0.03f);
    }
}

static void Run(FloorAt floor, const V& push, float speed, const char* pName, Ragdoll* pOut)
{
    const float ahead = push.y > 0.0f || speed > 0.0f ? 1.0f : (push.y < 0.0f ? -1.0f : 0.0f), side = push.x > 0.0f ? 1.0f : 0.0f;
    V before[kNodes];
    for (int i = 0; i < kNodes; i++)
    {
        before[i] = kStanding[i];
        before[i].y -= speed / 60.0f;
    }
    Ragdoll doll;
    Fall(doll, kStanding, before, 1.0f / 60.0f, push);
    float down = 0.0f;
    for (int i = 0; i < 420; i++)
    {
        V guide[kNodes];
        Lying(static_cast<float>(i) / 60.0f, ahead, side, guide);
        Tumble(doll, guide, 0.0f, 1.0f / 60.0f, floor);
        for (int n = 0; n < kNodes; n++)
        {
            CHECK(isfinite(doll.mAt[n].x) && isfinite(doll.mAt[n].y) && isfinite(doll.mAt[n].z));
        }
        if (down == 0.0f && doll.mAt[kChest].z - doll.mFloor[kChest] < 0.06f)
        {
            down = static_cast<float>(i) / 60.0f;
        }
    }
    static const int kBones[][2] = {{kPelvis, kChest}, {kChest, kHead}, {kShoulderL, kElbowL}, {kElbowR, kHandR},
                                    {kHipL, kKneeL}, {kKneeR, kAnkleR}, {kShoulderL, kShoulderR}, {kHipL, kHipR}};
    for (const auto& bone : kBones)
    {
        const float rest = Far(kStanding[bone[0]], kStanding[bone[1]]), now = Far(doll.mAt[bone[0]], doll.mAt[bone[1]]);
        CHECK(fabsf(now - rest) < 0.06f * rest);
    }
    // Turn 1172: however he lies, his thighs are not behind his back.
    const V up = {doll.mAt[kChest].x - doll.mAt[kPelvis].x, doll.mAt[kChest].y - doll.mAt[kPelvis].y, doll.mAt[kChest].z - doll.mAt[kPelvis].z};
    const V l = {doll.mAt[kHipL].x - doll.mAt[kHipR].x, doll.mAt[kHipL].y - doll.mAt[kHipR].y, doll.mAt[kHipL].z - doll.mAt[kHipR].z};
    const V f = {up.y * l.z - up.z * l.y, up.z * l.x - up.x * l.z, up.x * l.y - up.y * l.x};
    const float wide = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
    for (int s = 0; s < 2; s++)
    {
        const V &h = doll.mAt[kHipL + s], &k = doll.mAt[kKneeL + s];
        const float back = -((k.x - h.x) * f.x + (k.y - h.y) * f.y + (k.z - h.z) * f.z) / (wide * Far(h, k));
        CHECK(back < sinf(0.45f) + 0.12f);
    }
    printf("%s: down in %.2f s, asleep %d after %.2f s, chest %.3f head %.3f over the ground, pelvis %.3f %.3f\n", pName, down,
           doll.mAsleep ? 1 : 0, doll.mTime, doll.mAt[kChest].z - doll.mFloor[kChest], doll.mAt[kHead].z - doll.mFloor[kHead],
           doll.mAt[kPelvis].x, doll.mAt[kPelvis].y);
    CHECK(down > 0.2f && down < 1.0f);
    CHECK(doll.mAsleep);
    *pOut = doll;
}

static void TestFall()
{
    Ragdoll doll;
    Run(Level, {0, 0.7f, 0}, 0.0f, "pushed ahead", &doll);
    CHECK(doll.mAt[kChest].y > doll.mAt[kPelvis].y);
    CHECK(Far({doll.mAt[kPelvis].x, doll.mAt[kPelvis].y, 0}, {0, 0, 0}) < 0.03f); // where the game keeps him
    Run(Level, {0, -0.7f, 0}, 0.0f, "pushed back", &doll);
    CHECK(doll.mAt[kChest].y < doll.mAt[kPelvis].y);
    Run(Level, {0, 0, 0}, 2.4f, "at a run", &doll);
    Run(Level, {0.8f, 0, 0}, 0.0f, "to his side", &doll);
    Run(Ramp, {0, 0.7f, 0}, 0.0f, "up a ramp", &doll);
    for (int i = 0; i < kNodes; i++)
    {
        CHECK(doll.mAt[i].z > doll.mAt[i].y * 0.5f - 0.01f);
    }
    Run(Covered, {0, 0.7f, 0}, 0.0f, "under a net", &doll);
    Run(Beside, {0.8f, 0, 0}, 0.0f, "against a wall", &doll);
    for (int i = 0; i < kNodes; i++)
    {
        CHECK(doll.mAt[i].x < 0.20f);
    }
    // The knees fold forward only: behind the line from the hip to the ankle there is no knee.
    const V l = {doll.mAt[kHipL].x - doll.mAt[kHipR].x, doll.mAt[kHipL].y - doll.mAt[kHipR].y, doll.mAt[kHipL].z - doll.mAt[kHipR].z};
    const V u = {doll.mAt[kChest].x - doll.mAt[kPelvis].x, doll.mAt[kChest].y - doll.mAt[kPelvis].y,
                 doll.mAt[kChest].z - doll.mAt[kPelvis].z};
    const V f = {u.y * l.z - u.z * l.y, u.z * l.x - u.x * l.z, u.x * l.y - u.y * l.x};
    const float size = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
    const V &h = doll.mAt[kHipL], &k = doll.mAt[kKneeL], &a = doll.mAt[kAnkleL];
    CHECK(((k.x - 0.5f * (h.x + a.x)) * f.x + (k.y - 0.5f * (h.y + a.y)) * f.y + (k.z - 0.5f * (h.z + a.z)) * f.z) / size > -0.012f);
}

int main()
{
    TestMove();
    TestReach();
    TestFall();
    printf(sFailed ? "%d checks failed\n" : "all checks passed\n", sFailed);
    return sFailed ? 1 : 0;
}
