// reG2-3D: the bodies' physics (see ped_physics.hpp).
#include "ped_physics.hpp"

#include <math.h>
#include <string.h>

namespace PortPedPhysics
{
static const float kPi = 3.14159265f;

static V Add(const V& a, const V& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V Sub(const V& a, const V& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V Mul(const V& a, float k) { return {a.x * k, a.y * k, a.z * k}; }
static float Dot(const V& a, const V& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V Cross(const V& a, const V& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static float Length(const V& a) { return sqrtf(Dot(a, a)); }
static float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float Spring::Run(float to, float hertz, float damping, float dt)
{
    const float w = hertz * 2.0f * kPi;
    for (int left = 8; dt > 0.0f && left > 0; left--)
    {
        const float h = dt > 1.0f / 120.0f ? 1.0f / 120.0f : dt;
        mSpeed += (w * w * (to - mAt) - 2.0f * damping * w * mSpeed) * h;
        mAt += mSpeed * h;
        dt -= h;
    }
    return mAt;
}

void Move(Living& body, const Step& step, Motion* pOut)
{
    *pOut = Motion();
    const float dt = Clamp(step.mDt, 0.0f, 0.066f);
    const float dx = step.mX - body.mX, dy = step.mY - body.mY;
    // Seen for the first time, or set down somewhere else.
    if (!body.mKnown || dx * dx + dy * dy > 0.36f)
    {
        body = Living();
        body.mKnown = true;
        body.mX = step.mX;
        body.mY = step.mY;
        body.mZ = step.mZ;
        body.mAngle = step.mAngle;
        return;
    }
    if (dt > 0.0f)
    {
        float turn = step.mAngle - body.mAngle;
        turn -= 2.0f * kPi * floorf((turn + kPi) / (2.0f * kPi));
        const float smooth = 1.0f - expf(-dt / 0.085f);
        const float wasX = body.mVx, wasY = body.mVy;
        body.mVx += (dx / dt - body.mVx) * smooth;
        body.mVy += (dy / dt - body.mVy) * smooth;
        const float ax = (body.mVx - wasX) / dt, ay = (body.mVy - wasY) / dt;
        const float s = sinf(step.mAngle), c = cosf(step.mAngle);
        const float ahead = Clamp(ax * s + ay * c, -14.0f, 14.0f), left = Clamp(ax * c - ay * s, -14.0f, 14.0f);
        // A gun on its target is held still by all of him; from his own eyes a lean is the whole picture.
        const float loose = (1.0f - 0.80f * step.mAim) * (step.mEyes ? 0.35f : 1.0f);
        body.mNod.Run(Clamp(-0.022f * ahead, -0.20f, 0.17f) * loose, 2.1f, 0.62f, dt);
        body.mRoll.Run(Clamp(-0.020f * left, -0.17f, 0.17f) * loose, 2.0f, 0.62f, dt);
        body.mArm.Run(Clamp(-0.040f * ahead, -0.42f, 0.42f), 1.7f, 0.38f, dt);
        // The hips are turned by the game at once; the shoulders keep the old way and are brought round.
        body.mYaw.mAt = Clamp(body.mYaw.mAt + turn * 0.62f * loose, -0.60f, 0.60f);
        body.mYaw.Run(0.0f, 2.6f, 0.75f, dt);
        body.mArmOut.Run(Clamp(fabsf(turn) / dt * 0.022f, 0.0f, 0.22f), 1.8f, 0.45f, dt);
        body.mGunYaw.mAt = Clamp(body.mGunYaw.mAt + turn * (step.mEyes ? 0.10f : 0.16f), -0.11f, 0.11f);
        body.mGunYaw.Run(0.0f, 3.4f, 0.55f, dt);
        body.mGunNod.Run(Clamp(-0.006f * ahead, -0.05f, 0.05f), 2.8f, 0.45f, dt);
        // The knees take a landing: the longer the fall, the deeper.
        if (step.mAir)
        {
            body.mAir += dt;
        }
        else if (body.mAir > 0.0f)
        {
            body.mCrouch.mSpeed += Clamp(body.mAir * 2.2f, 0.25f, 1.25f);
            body.mAir = 0.0f;
        }
        body.mCrouch.Run(0.0f, 2.3f, 0.95f, dt);
        body.mCrouch.mAt = Clamp(body.mCrouch.mAt, -0.004f, 0.050f);
        // On the spot the feet go round after him in small steps.
        const float pace = sqrtf(body.mVx * body.mVx + body.mVy * body.mVy);
        const float want = pace < 0.25f && !step.mAir ? Clamp((fabsf(turn) / dt - 0.6f) * 0.10f, 0.0f, 0.36f) : 0.0f;
        body.mTurnStep += (want - body.mTurnStep) * (1.0f - expf(-dt / 0.09f));
        body.mTurnPhase += fabsf(turn) * 2.6f + body.mTurnStep * 6.0f * dt;
        body.mTurnPhase -= 2.0f * kPi * floorf(body.mTurnPhase / (2.0f * kPi));
        body.mX = step.mX;
        body.mY = step.mY;
        body.mZ = step.mZ;
        body.mAngle = step.mAngle;
    }
    pOut->mNod = body.mNod.mAt;
    pOut->mRoll = body.mRoll.mAt;
    pOut->mYaw = body.mYaw.mAt;
    pOut->mArmSwing = body.mArm.mAt;
    pOut->mArmOut = body.mArmOut.mAt;
    pOut->mGunYaw = body.mGunYaw.mAt;
    pOut->mGunNod = body.mGunNod.mAt;
    pOut->mCrouch = body.mCrouch.mAt;
    pOut->mTurnStep = body.mTurnStep;
    pOut->mTurnPhase = body.mTurnPhase;
}

bool Reach(const V& root, float a, float b, const V& pole, V* pTarget, V* pMiddle)
{
    V way = Sub(*pTarget, root);
    const float far = Length(way);
    if (far < 1e-6f || a < 1e-6f || b < 1e-6f)
    {
        return false;
    }
    way = Mul(way, 1.0f / far);
    const float d = Clamp(far, fabsf(a - b) + 1e-4f, (a + b) * 0.9995f);
    const float along = (a * a - b * b + d * d) / (2.0f * d);
    const float off = sqrtf(fmaxf(a * a - along * along, 0.0f));
    V bend = Sub(pole, Mul(way, Dot(pole, way)));
    float size = Length(bend);
    if (size < 1e-5f)
    {
        bend = fabsf(way.x) < 0.9f ? Cross(way, {1.0f, 0.0f, 0.0f}) : Cross(way, {0.0f, 1.0f, 0.0f});
        size = Length(bend);
    }
    *pMiddle = Add(root, Add(Mul(way, along), Mul(bend, off / size)));
    *pTarget = Add(root, Mul(way, d));
    return true;
}

// ---- the ragdoll -----------------------------------------------------------------------------------------------------
// How far each point is off the ground when the body lies on it, and how heavy it is (the inverse of its mass).
static const float kRadius[kNodes] = {0.026f, 0.026f, 0.024f, 0.020f, 0.020f, 0.012f, 0.012f, 0.009f,
                                      0.009f, 0.024f, 0.024f, 0.015f, 0.015f, 0.013f, 0.013f};
static const float kLight[kNodes] = {0.45f, 0.55f, 1.0f, 0.75f, 0.75f, 1.6f, 1.6f, 2.2f, 2.2f, 0.55f, 0.55f, 1.1f, 1.1f, 1.6f, 1.6f};

struct Link
{
    unsigned char mA, mB;
    float mLow, mHigh; // of the length the body was built with
    float mStiff;
};
static const Link kLinks[] = {
    // the trunk: two stiff ends and a back that gives a little
    {kHipL, kHipR, 1.0f, 1.0f, 1.0f}, {kPelvis, kHipL, 1.0f, 1.0f, 1.0f}, {kPelvis, kHipR, 1.0f, 1.0f, 1.0f},
    {kShoulderL, kShoulderR, 1.0f, 1.0f, 1.0f}, {kChest, kShoulderL, 1.0f, 1.0f, 1.0f}, {kChest, kShoulderR, 1.0f, 1.0f, 1.0f},
    {kPelvis, kChest, 0.97f, 1.01f, 1.0f}, {kPelvis, kShoulderL, 0.90f, 1.05f, 0.7f}, {kPelvis, kShoulderR, 0.90f, 1.05f, 0.7f},
    {kHipL, kShoulderL, 0.88f, 1.08f, 0.6f}, {kHipR, kShoulderR, 0.88f, 1.08f, 0.6f},
    {kHipL, kShoulderR, 0.90f, 1.08f, 0.6f}, {kHipR, kShoulderL, 0.90f, 1.08f, 0.6f},
    // the head on its neck
    {kChest, kHead, 1.0f, 1.0f, 1.0f}, {kPelvis, kHead, 0.90f, 1.02f, 0.6f},
    {kShoulderL, kHead, 0.80f, 1.22f, 0.6f}, {kShoulderR, kHead, 0.80f, 1.22f, 0.6f},
    // the limbs
    {kShoulderL, kElbowL, 1.0f, 1.0f, 1.0f}, {kShoulderR, kElbowR, 1.0f, 1.0f, 1.0f},
    {kElbowL, kHandL, 1.0f, 1.0f, 1.0f}, {kElbowR, kHandR, 1.0f, 1.0f, 1.0f},
    {kHipL, kKneeL, 1.0f, 1.0f, 1.0f}, {kHipR, kKneeR, 1.0f, 1.0f, 1.0f},
    {kKneeL, kAnkleL, 1.0f, 1.0f, 1.0f}, {kKneeR, kAnkleR, 1.0f, 1.0f, 1.0f},
};
// Points that never come closer than this (cells): folds an elbow, a knee and a hip can make, and limbs that lie beside
// each other and not in each other.
struct Apart
{
    unsigned char mA, mB;
    float mLeast;
};
static const Apart kApart[] = {
    {kShoulderL, kHandL, 0.045f}, {kShoulderR, kHandR, 0.045f}, {kHipL, kAnkleL, 0.070f}, {kHipR, kAnkleR, 0.070f},
    {kChest, kKneeL, 0.085f}, {kChest, kKneeR, 0.085f}, {kKneeL, kKneeR, 0.034f}, {kAnkleL, kAnkleR, 0.032f},
    {kKneeL, kAnkleR, 0.030f}, {kKneeR, kAnkleL, 0.030f}, {kHandL, kPelvis, 0.050f}, {kHandR, kPelvis, 0.050f},
    {kHandL, kChest, 0.046f}, {kHandR, kChest, 0.046f}, {kElbowL, kPelvis, 0.052f}, {kElbowR, kPelvis, 0.052f},
    {kElbowL, kChest, 0.050f}, {kElbowR, kChest, 0.050f}, {kHandL, kHandR, 0.022f}, {kHandL, kHead, 0.040f}, {kHandR, kHead, 0.040f},
};

static V Front(const Ragdoll& doll, int left, int right)
{
    const V f = Cross(Sub(doll.mAt[kChest], doll.mAt[kPelvis]), Sub(doll.mAt[left], doll.mAt[right]));
    const float size = Length(f);
    return size > 1e-7f ? Mul(f, 1.0f / size) : V{0.0f, 0.0f, 0.0f};
}

void Fall(Ragdoll& doll, const V now[kNodes], const V before[kNodes], float dt, const V& push)
{
    doll = Ragdoll();
    doll.mOn = true;
    const float per = dt > 1e-4f ? 1.0f / dt : 0.0f;
    for (int i = 0; i < kNodes; i++)
    {
        V speed = Mul(Sub(now[i], before[i]), per);
        const float size = Length(speed);
        if (size > 3.0f)
        {
            speed = Mul(speed, 3.0f / size);
        }
        // The higher on the body, the more of the push: he goes over, he is not carried off.
        const float up = Clamp((now[i].z - now[kAnkleL].z) / fmaxf(now[kChest].z - now[kAnkleL].z, 0.05f), 0.0f, 1.1f);
        speed = Add(speed, Mul(push, up));
        doll.mAt[i] = doll.mFree[i] = now[i];
        doll.mWas[i] = speed; // a speed until the first step makes a place of it
        doll.mFloor[i] = -1e9f;
        for (int k = 0; k < kNodes; k++)
        {
            doll.mLength[i][k] = Length(Sub(now[i], now[k]));
        }
    }
    // The knees give first.
    const V front = Front(doll, kHipL, kHipR);
    doll.mWas[kKneeL] = Add(doll.mWas[kKneeL], Mul(front, 0.45f));
    doll.mWas[kKneeR] = Add(doll.mWas[kKneeR], Mul(front, 0.30f));
    doll.mTime = -1.0f;
}

static void Pull(Ragdoll& doll, int a, int b, float want, float stiff)
{
    const V d = Sub(doll.mAt[b], doll.mAt[a]);
    const float size = Length(d);
    if (size < 1e-6f)
    {
        return;
    }
    const V by = Mul(d, (size - want) / size * stiff / (kLight[a] + kLight[b]));
    doll.mAt[a] = Add(doll.mAt[a], Mul(by, kLight[a]));
    doll.mAt[b] = Sub(doll.mAt[b], Mul(by, kLight[b]));
}

// Moves a joint back into its range without giving it speed: what is set right this way is not thrown.
static void Shift(Ragdoll& doll, int i, const V& by)
{
    constexpr float kStill = 0.95f;
    doll.mAt[i] = Add(doll.mAt[i], by);
    doll.mWas[i] = Add(doll.mWas[i], Mul(by, kStill));
}

// What is square to `from` once `from` is swung to `to` (both of unit length).
static V Swung(const V& v, const V& from, const V& to)
{
    const V axis = Cross(from, to);
    const float c = Dot(from, to);
    return Add(Add(Mul(v, c), Cross(axis, v)), Mul(axis, Dot(axis, v) / fmaxf(1.0f + c, 0.05f)));
}

// A hinge folds one way: the middle joint stays on the `way` side of the line between the two ends.
// Turn 1172: `way` is seen with the limb hanging the way `rest`; it goes round with the upper bone, and the fold leaves it to the
// side no further than the ball joint above turns.
static void Hinge(Ragdoll& doll, int a, int middle, int b, const V& way0, const V& rest, float stiff)
{
    V bone = Sub(doll.mAt[middle], doll.mAt[a]);
    const float length = Length(bone);
    if (length < 1e-6f || Dot(way0, way0) < 0.5f)
    {
        return;
    }
    bone = Mul(bone, 1.0f / length);
    const V way = Swung(way0, rest, bone), side = Cross(way, bone);
    const V off = Sub(doll.mAt[middle], Mul(Add(doll.mAt[a], doll.mAt[b]), 0.5f));
    const float over = Dot(off, way), aside = Dot(off, side), most = 0.002f + 1.1f * fmaxf(over, 0.0f);
    V by = {0.0f, 0.0f, 0.0f};
    if (over < 0.0f)
    {
        by = Mul(way, -over * stiff * 0.5f);
    }
    if (fabsf(aside) > most)
    {
        const V back = Mul(side, (aside > 0.0f ? most - aside : -most - aside) * stiff * 0.35f);
        Shift(doll, middle, back);
        Shift(doll, a, Mul(back, -0.5f));
        Shift(doll, b, Mul(back, -0.5f));
    }
    doll.mAt[middle] = Add(doll.mAt[middle], by);
    doll.mAt[a] = Sub(doll.mAt[a], Mul(by, 0.5f));
    doll.mAt[b] = Sub(doll.mAt[b], Mul(by, 0.5f));
}

// A ball joint goes only so far each way (turn 1172, the ranges of joint_limits.hpp in radians): `rest` is where the limb points
// at ease, `ahead` and `out` the ways it is measured in. Past its range the limb is brought back, and what it hangs on a little
// the other way.
struct Cone
{
    float mAhead, mBack, mOut, mIn;
};
static void Swing(Ragdoll& doll, int root, int end, int past, const V& rest, const V& ahead, const V& out, const Cone& cone, float stiff)
{
    V way = Sub(doll.mAt[end], doll.mAt[root]);
    const float size = Length(way);
    if (size < 1e-6f || Dot(ahead, ahead) < 0.5f || Dot(out, out) < 0.5f)
    {
        return;
    }
    way = Mul(way, 1.0f / size);
    const float angle = acosf(Clamp(Dot(way, rest), -1.0f, 1.0f));
    const float a = Dot(way, ahead), o = Dot(way, out), across = sqrtf(a * a + o * o);
    if (across < 1e-5f)
    {
        return;
    }
    const float x = a / across, y = o / across;
    const float lx = x / (x > 0.0f ? cone.mAhead : cone.mBack), ly = y / (y > 0.0f ? cone.mOut : cone.mIn);
    const float most = 1.0f / sqrtf(lx * lx + ly * ly);
    if (angle <= most)
    {
        return;
    }
    const V to = Add(Mul(rest, cosf(most)), Mul(Add(Mul(ahead, x), Mul(out, y)), sinf(most)));
    const V by = Mul(Sub(Add(doll.mAt[root], Mul(to, size)), doll.mAt[end]), stiff);
    Shift(doll, end, Mul(by, 0.7f));
    Shift(doll, root, Mul(by, -0.3f * kLight[root] / kLight[end]));
    if (past >= 0)
    {
        Shift(doll, past, Mul(by, 0.7f)); // the shin goes with the thigh: the knee is not what gives
    }
}

void Tumble(Ragdoll& doll, const V guide[kNodes], float ground, float dt, FloorAt floorAt)
{
    constexpr float kStep = 1.0f / 120.0f;
    constexpr float kGravity = 3.6f; // cells/s2 (a cell is about four metres): a shade over the real one, as the game's falls are short
    if (!doll.mOn || dt <= 0.0f)
    {
        return;
    }
    dt = fminf(dt, 0.05f);
    if (doll.mTime < 0.0f)
    {
        for (int i = 0; i < kNodes; i++)
        {
            doll.mWas[i] = Sub(doll.mAt[i], Mul(doll.mWas[i], kStep));
        }
        doll.mTime = 0.0f;
    }
    // Where the game has him: the picture is brought there without giving it speed.
    const float ox = guide[kPelvis].x - doll.mAt[kPelvis].x, oy = guide[kPelvis].y - doll.mAt[kPelvis].y;
    const float away = sqrtf(ox * ox + oy * oy);
    if (away > 0.004f)
    {
        const float k = (1.0f - expf(-dt * (away > 0.35f ? 14.0f : 5.0f))) * (1.0f - 0.004f / away);
        for (int i = 0; i < kNodes; i++)
        {
            doll.mAt[i].x += ox * k;
            doll.mAt[i].y += oy * k;
            doll.mWas[i].x += ox * k;
            doll.mWas[i].y += oy * k;
        }
        if (doll.mAsleep && away > 0.02f)
        {
            doll.mAsleep = false;
            doll.mRest = 0.0f;
        }
    }
    if (doll.mAsleep)
    {
        return;
    }
    // Under a net or a roof every cell has a lid and reads as a wall, his own too; where the game has him there is none, and all
    // his joints held as if in a wall left him hanging half way down (turn 1172).
    float unused = ground;
    const bool covered = floorAt && floorAt(guide[kPelvis].x, guide[kPelvis].y, ground, &unused) == Floor::kWall;
    bool wall[kNodes];
    for (int i = 0; i < kNodes; i++)
    {
        float height = ground;
        const Floor under = floorAt ? floorAt(doll.mAt[i].x, doll.mAt[i].y, ground, &height) : Floor::kGround;
        wall[i] = under == Floor::kWall && !covered;
        if (wall[i])
        {
            // Back to where it was last beside the wall.
            doll.mAt[i].x = doll.mWas[i].x = doll.mFree[i].x;
            doll.mAt[i].y = doll.mWas[i].y = doll.mFree[i].y;
        }
        else
        {
            doll.mFree[i] = doll.mAt[i];
        }
        doll.mFloor[i] = under == Floor::kGround ? height : ground;
    }
    // What is left of his strength: it takes him the way the clip goes, and leaves him.
    const float muscle = 5.5f * expf(-doll.mTime / 0.40f);
    doll.mLeft += dt;
    float moved = 0.0f;
    for (; doll.mLeft >= kStep; doll.mLeft -= kStep)
    {
        doll.mTime += kStep;
        for (int i = 0; i < kNodes; i++)
        {
            V& at = doll.mAt[i];
            V speed = Mul(Sub(at, doll.mWas[i]), 0.996f);
            const float low = doll.mFloor[i] + kRadius[i];
            if (at.z <= low + 0.0015f)
            {
                speed.x *= 0.80f; // the drag of the road
                speed.y *= 0.80f;
            }
            if (wall[i])
            {
                speed.x = speed.y = 0.0f;
            }
            doll.mWas[i] = at;
            at = Add(at, speed);
            at.z -= kGravity * kStep * kStep;
            const float k = wall[i] ? 0.0f : muscle * kStep;
            at.x += (guide[i].x - guide[kPelvis].x + doll.mWas[kPelvis].x - at.x) * k;
            at.y += (guide[i].y - guide[kPelvis].y + doll.mWas[kPelvis].y - at.y) * k;
            at.z += fminf(guide[i].z - at.z, 0.0f) * k; // down with the clip, never held up by it
        }
        for (int pass = 0; pass < 7; pass++)
        {
            for (const Link& link : kLinks)
            {
                const float rest = doll.mLength[link.mA][link.mB], size = Length(Sub(doll.mAt[link.mB], doll.mAt[link.mA]));
                const float want = Clamp(size, rest * link.mLow, rest * link.mHigh);
                if (want != size)
                {
                    Pull(doll, link.mA, link.mB, want, link.mStiff);
                }
            }
            for (const Apart& apart : kApart)
            {
                if (Length(Sub(doll.mAt[apart.mB], doll.mAt[apart.mA])) < apart.mLeast)
                {
                    Pull(doll, apart.mA, apart.mB, apart.mLeast, 0.5f);
                }
            }
            const V hips = Front(doll, kHipL, kHipR), breast = Front(doll, kShoulderL, kShoulderR);
            V up = Sub(doll.mAt[kChest], doll.mAt[kPelvis]);
            up = Mul(up, 1.0f / fmaxf(Length(up), 1e-6f));
            const V left = Cross(breast, up), hipLeft = Cross(hips, up); // ahead x up: his left in the level's axes
            static const Cone kHip = {2.09f, 0.45f, 0.79f, 0.44f}, kArm = {2.95f, 1.05f, 2.95f, 0.80f}, kSkull = {0.87f, 0.96f, 0.73f, 0.73f};
            Swing(doll, kHipL, kKneeL, kAnkleL, Mul(up, -1.0f), hips, hipLeft, kHip, 0.5f);
            Swing(doll, kHipR, kKneeR, kAnkleR, Mul(up, -1.0f), hips, Mul(hipLeft, -1.0f), kHip, 0.5f);
            Swing(doll, kShoulderL, kElbowL, kHandL, Mul(up, -1.0f), breast, left, kArm, 0.4f);
            Swing(doll, kShoulderR, kElbowR, kHandR, Mul(up, -1.0f), breast, Mul(left, -1.0f), kArm, 0.4f);
            Swing(doll, kChest, kHead, -1, up, breast, left, kSkull, 0.4f);
            Hinge(doll, kHipL, kKneeL, kAnkleL, hips, Mul(up, -1.0f), 0.9f);
            Hinge(doll, kHipR, kKneeR, kAnkleR, hips, Mul(up, -1.0f), 0.9f);
            Hinge(doll, kShoulderL, kElbowL, kHandL, Mul(breast, -1.0f), Mul(up, -1.0f), 0.35f);
            Hinge(doll, kShoulderR, kElbowR, kHandR, Mul(breast, -1.0f), Mul(up, -1.0f), 0.35f);
            for (int i = 0; i < kNodes; i++)
            {
                const float low = doll.mFloor[i] + kRadius[i];
                doll.mAt[i].z = fmaxf(doll.mAt[i].z, low);
            }
        }
        moved = 0.0f;
        for (int i = 0; i < kNodes; i++)
        {
            // Nothing in a body goes faster than this: a joint caught in a corner is let go, not fired off.
            V way = Sub(doll.mAt[i], doll.mWas[i]);
            const float size = Length(way), most = 4.0f * kStep;
            if (size > most)
            {
                doll.mWas[i] = Sub(doll.mAt[i], Mul(way, most / size));
            }
            moved = fmaxf(moved, size);
        }
        doll.mRest = moved < 0.012f * kStep * 4.0f && doll.mTime > 0.6f ? doll.mRest + kStep : 0.0f;
        if (doll.mRest > 0.35f || doll.mTime > 6.0f)
        {
            doll.mAsleep = true;
            memcpy(doll.mWas, doll.mAt, sizeof(doll.mWas));
            break;
        }
    }
}
} // namespace PortPedPhysics
