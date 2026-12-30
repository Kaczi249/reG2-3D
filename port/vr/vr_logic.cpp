// reG2-3D, PLAN-VR: the rules of the VR controls (see vr_logic.hpp).
#include "vr_logic.hpp"

#include <math.h>

namespace PortVR
{
namespace
{
const float kPi = 3.14159265f;

float Clamp(float v, float low, float high)
{
    return v < low ? low : (v > high ? high : v);
}
} // namespace

Vec Add(const Vec& a, const Vec& b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Vec Sub(const Vec& a, const Vec& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Vec Scale(const Vec& a, float k)
{
    return {a.x * k, a.y * k, a.z * k};
}

float Dot(const Vec& a, const Vec& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec CrossOf(const Vec& a, const Vec& b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

float Length(const Vec& a)
{
    return sqrtf(Dot(a, a));
}

Vec Unit(const Vec& a)
{
    const float length = Length(a);
    return length > 1e-6f ? Scale(a, 1.0f / length) : Vec{0.0f, 0.0f, -1.0f};
}

Quat Mul(const Quat& a, const Quat& b)
{
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

Quat Inverse(const Quat& q)
{
    return {-q.x, -q.y, -q.z, q.w};
}

Vec Turn(const Quat& q, const Vec& v)
{
    const Vec u = {q.x, q.y, q.z};
    const Vec t = Add(CrossOf(u, v), Scale(v, q.w));
    return Add(v, Scale(CrossOf(u, t), 2.0f));
}

Quat YawTurn(float yaw)
{
    return {0.0f, sinf(yaw * 0.5f), 0.0f, cosf(yaw * 0.5f)};
}

float YawOf(const Quat& q)
{
    Vec ahead = Turn(q, {0.0f, 0.0f, -1.0f});
    if (ahead.x * ahead.x + ahead.z * ahead.z < 0.05f)
    {
        const Vec top = Turn(q, {0.0f, 1.0f, 0.0f});
        ahead = ahead.y > 0.0f ? Scale(top, -1.0f) : top;
    }
    return atan2f(-ahead.x, -ahead.z);
}

float WrapAngle(float a)
{
    while (a > kPi)
    {
        a -= 2.0f * kPi;
    }
    while (a < -kPi)
    {
        a += 2.0f * kPi;
    }
    return a;
}

Pose Relative(const Pose& origin, const Pose& pose)
{
    const Quat back = Inverse(origin.mTurn);
    return {Turn(back, Sub(pose.mAt, origin.mAt)), Mul(back, pose.mTurn)};
}

Pose Absolute(const Pose& origin, const Pose& pose)
{
    return {Add(origin.mAt, Turn(origin.mTurn, pose.mAt)), Mul(origin.mTurn, pose.mTurn)};
}

Quat Facing(const Vec& ahead, const Vec& up)
{
    const Vec z = Scale(Unit(ahead), -1.0f);
    Vec x = CrossOf(up, z);
    if (Length(x) < 1e-4f)
    {
        x = {1.0f, 0.0f, 0.0f};
    }
    x = Unit(x);
    const Vec y = CrossOf(z, x);
    // The turn of the three axes as columns.
    const float trace = x.x + y.y + z.z;
    Quat q;
    if (trace > 0.0f)
    {
        const float s = sqrtf(trace + 1.0f) * 2.0f;
        q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s};
    }
    else if (x.x > y.y && x.x > z.z)
    {
        const float s = sqrtf(1.0f + x.x - y.y - z.z) * 2.0f;
        q = {0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    }
    else if (y.y > z.z)
    {
        const float s = sqrtf(1.0f + y.y - x.x - z.z) * 2.0f;
        q = {(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s};
    }
    else
    {
        const float s = sqrtf(1.0f + z.z - x.x - y.y) * 2.0f;
        q = {(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s};
    }
    return q;
}

Fingers FingersFor(const HandInput& input, bool holding)
{
    Fingers out;
    const float squeeze = Clamp(input.mSqueeze, 0.0f, 1.0f);
    const float trigger = Clamp(input.mTrigger, 0.0f, 1.0f);
    // A free hand hangs a little curled and closes to a fist with the squeeze; the ring and the little finger lead.
    for (int i = 1; i < 4; i++)
    {
        const float lead = Clamp(squeeze * (1.0f + 0.12f * static_cast<float>(i - 1)), 0.0f, 1.0f);
        out.mOpen[i] = holding ? 0.0f - 0.25f * squeeze : 0.75f - 1.75f * lead;
    }
    // Off the trigger the index points, on it it rests, and it closes with the pull.
    out.mOpen[0] = input.mTriggerTouch || trigger > 0.02f ? (holding ? 0.15f : 0.25f) - trigger * (holding ? 0.65f : 1.25f) : 0.95f;
    out.mOpen[4] = holding ? 0.0f : (input.mThumbTouch ? -0.75f * (0.4f + 0.6f * squeeze) : 0.9f);
    return out;
}

void EaseFingers(Fingers* pNow, const Fingers& to, float dt)
{
    const float k = 1.0f - expf(-dt / 0.045f);
    for (int i = 0; i < 5; i++)
    {
        pNow->mOpen[i] += (to.mOpen[i] - pNow->mOpen[i]) * k;
    }
}

// ---- the steering wheel -----------------------------------------------------------------------------------------------

void SteeringWheel::Reset()
{
    const float lock = mLock;
    *this = SteeringWheel();
    mLock = lock;
}

bool SteeringWheel::Update(const Vec hand[2], const bool hold[2], float radius, float dt)
{
    bool took = false;
    float turned = 0.0f;
    int turning = 0;
    for (int i = 0; i < 2; i++)
    {
        const float flat = sqrtf(hand[i].x * hand[i].x + hand[i].y * hand[i].y);
        const float off = sqrtf((flat - radius) * (flat - radius) + hand[i].z * hand[i].z);
        const float at = atan2f(hand[i].y, hand[i].x);
        const bool fresh = hold[i] && !mSqueezed[i];
        mSqueezed[i] = hold[i];
        if (!hold[i] || (mHeld[i] && off > kDrop))
        {
            mHeld[i] = false;
        }
        else if (!mHeld[i] && fresh && off < kReach)
        {
            mHeld[i] = true;
            mGrip[i] = WrapAngle(at + mAngle);
            took = true;
        }
        else if (mHeld[i] && flat > radius * 0.35f)
        {
            // Near the hub the angle says nothing: the hand passes over it without turning the wheel.
            turned += WrapAngle(at - mLast[i]);
            turning++;
        }
        mLast[i] = at;
    }
    if (turning > 0)
    {
        // Both hands turn it by what they agree on. The hand goes up on its left side for a turn to the right.
        const float before = mAngle;
        mAngle = Clamp(mAngle - turned / static_cast<float>(turning), -mLock, mLock);
        // At the stop the hands slide along the rim instead of winding up a turn that has to be undone first.
        const float slid = -turned / static_cast<float>(turning) - (mAngle - before);
        for (int i = 0; i < 2; i++)
        {
            mGrip[i] = mHeld[i] ? WrapAngle(mGrip[i] - slid) : mGrip[i];
        }
    }
    else if (!AnyHeld())
    {
        // Let go, it runs back to the middle as a rolling car's does.
        mAngle *= expf(-dt / 0.20f);
        mAngle = fabsf(mAngle) < 0.004f ? 0.0f : mAngle;
    }
    return took;
}

float SteerFeel::Update(float wanted, float power, float dt)
{
    const float push = fminf(fabsf(wanted), 1.0f);
    const float to = push < 0.02f ? 0.0f : copysignf(powf(push, power), wanted);
    // Eased, and from the middle to the stop in a third of a second at the soonest; back to the middle as fast as it likes.
    const bool returning = fabsf(to) < fabsf(mNow) && to * mNow >= 0.0f;
    const float most = (returning ? 6.0f : 3.0f) * dt;
    mNow += fmaxf(fminf((to - mNow) * (1.0f - expf(-dt / 0.06f)), most), -most);
    mNow = to == 0.0f && fabsf(mNow) < 0.004f ? 0.0f : mNow;
    return mNow;
}

void BrakeLever::Reset()
{
    *this = BrakeLever();
}

bool BrakeLever::Update(const Vec hand[2], const bool squeeze[2], const bool hold[2], float length, float turn, float dt)
{
    const float now = mPulled * turn;
    const Vec grip = {cosf(now) * length, sinf(now) * length, 0.0f};
    bool took = false;
    if (mHand >= 0 && (!hold[mHand] || Length(Sub(hand[mHand], grip)) > kDrop))
    {
        mHand = -1;
    }
    if (mHand < 0)
    {
        float best = kReach;
        for (int i = 0; i < 2; i++)
        {
            const float off = Length(Sub(hand[i], grip));
            if (squeeze[i] && hold[i] && off < best)
            {
                best = off;
                mHand = i;
                took = true;
            }
        }
        if (took)
        {
            mOff = WrapAngle(atan2f(hand[mHand].y, hand[mHand].x) - now);
        }
    }
    if (mHand >= 0)
    {
        // At either end the hand slides on, so that the way back begins at once.
        const float wanted = WrapAngle(atan2f(hand[mHand].y, hand[mHand].x) - mOff);
        const float kept = Clamp(wanted, 0.0f, turn);
        mOff = WrapAngle(mOff + wanted - kept);
        mPulled = kept / turn;
    }
    else
    {
        // Let go, it falls back.
        mPulled *= expf(-dt / 0.06f);
        mPulled = mPulled < 0.01f ? 0.0f : mPulled;
    }
    mOn = mHand >= 0 && mPulled > (mOn ? 0.25f : 0.40f);
    return took;
}

// ---- the magazine -----------------------------------------------------------------------------------------------------

int MagazineSize(int weaponType)
{
    // weapon_type (Source/enums.hpp); the numbers of PLAN-VR's chapter 5.
    static const int kSize[Magazine::kTypes] = {12, 30, 1, 0, 0, 0, 6, 0, 100, 30, 12};
    return weaponType >= 0 && weaponType < Magazine::kTypes ? kSize[weaponType] : 0;
}

void Magazine::Reset()
{
    *this = Magazine();
}

void Magazine::Fill()
{
    const int size = MagazineSize(mType);
    mLoaded[mType] = mTotal < size ? mTotal : size;
    mIn[mType] = true;
}

void Magazine::Update(int weaponType, int rounds, ReloadMode mode, float dt)
{
    rounds = rounds < 0 ? 0 : rounds;
    if (weaponType != mType)
    {
        // Another gun in the hand: what was being changed is off, and a gun not held before comes loaded.
        mType = weaponType;
        mInHand = false;
        mWait = 0.0f;
        mTotal = rounds;
        if (MagazineSize(mType) > 0 && !mSeen[mType])
        {
            mSeen[mType] = true;
            Fill();
        }
    }
    if (MagazineSize(mType) <= 0)
    {
        mTotal = rounds;
        return;
    }
    const int fired = mTotal - rounds;
    mTotal = rounds;
    if (fired > 0)
    {
        mLoaded[mType] = mLoaded[mType] > fired ? mLoaded[mType] - fired : 0;
    }
    // Never more in the gun than there is (a lost life takes the rounds away).
    mLoaded[mType] = mLoaded[mType] > mTotal ? mTotal : mLoaded[mType];
    if (mode == kReloadAuto)
    {
        mWait = 0.0f;
        mInHand = false;
        if (!mIn[mType] || mLoaded[mType] <= 0)
        {
            Fill();
        }
    }
    else if (mWait > 0.0f)
    {
        mWait -= dt;
        if (mWait <= 0.0f)
        {
            mWait = 0.0f;
            Fill();
        }
    }
}

bool Magazine::CanFire(ReloadMode mode) const
{
    return mode == kReloadAuto || MagazineSize(mType) <= 0 || (mIn[mType] && mLoaded[mType] > 0 && mWait <= 0.0f);
}

bool Magazine::Eject(ReloadMode mode)
{
    const int size = MagazineSize(mType);
    if (size <= 0 || mode == kReloadAuto || mWait > 0.0f)
    {
        return false;
    }
    if (mode == kReloadSimple)
    {
        if (mLoaded[mType] >= size || Belt() <= 0)
        {
            return false;
        }
        mWait = kSimpleSeconds;
        return true;
    }
    if (!mIn[mType])
    {
        if (Belt() <= 0)
        {
            return false;
        }
        mInHand = false;
        mWait = kSimpleSeconds;
        return true;
    }
    mIn[mType] = false;
    mLoaded[mType] = 0; // the rounds are the belt's again: mTotal never lost them
    return true;
}

bool Magazine::EjectEmpty(ReloadMode mode)
{
    if (mode != kReloadManual || MagazineSize(mType) <= 0 || !mIn[mType] || mLoaded[mType] > 0)
    {
        return false;
    }
    mIn[mType] = false;
    return true;
}

bool Magazine::Pull()
{
    if (mInHand || MagazineSize(mType) <= 0 || !mIn[mType])
    {
        return false;
    }
    mInHand = true;
    mHandRounds = mLoaded[mType];
    mIn[mType] = false;
    mLoaded[mType] = 0;
    return true;
}

bool Magazine::Take()
{
    if (mInHand || MagazineSize(mType) <= 0 || Belt() <= 0)
    {
        return false;
    }
    mInHand = true;
    mHandRounds = MagazineSize(mType);
    return true;
}

bool Magazine::Insert()
{
    if (!mInHand || MagazineSize(mType) <= 0)
    {
        return false;
    }
    mInHand = false;
    mWait = 0.0f;
    mLoaded[mType] = mTotal < mHandRounds ? mTotal : mHandRounds;
    mIn[mType] = true;
    return true;
}

// ---- the one gun ------------------------------------------------------------------------------------------------------

int Carry::Step(int current, const bool has[kTypes], bool forced)
{
    if (forced)
    {
        // The game's own weapon of the moment: what he carries waits for the end of it.
        mStarted = false;
        return current;
    }
    current = current >= 0 && current < kTypes ? current : kFists;
    if (!mStarted)
    {
        // A new life, a loaded game, the end of a frenzy or of a ride: what is in the hand stays there.
        mStarted = true;
        if (current != kFists)
        {
            mWeapon = current;
            mDrawn = true;
        }
        else
        {
            mDrawn = false;
        }
        mGiven = current;
    }
    else if (current != mGiven)
    {
        if (current != kFists)
        {
            mWeapon = current;
        }
        else
        {
            mDrawn = false; // the fists were chosen
        }
    }
    if (mWeapon != kFists && !has[mWeapon])
    {
        mWeapon = kFists; // the last round is gone
        mDrawn = false;
    }
    mGiven = Drawn() ? mWeapon : kFists;
    return mGiven;
}

bool Carry::Draw()
{
    if (mDrawn || mWeapon == kFists)
    {
        return false;
    }
    mDrawn = true;
    return true;
}

bool Carry::Stow()
{
    if (!Drawn())
    {
        return false;
    }
    mDrawn = false;
    return true;
}

bool Carry::Next(int way, const bool has[kTypes])
{
    int at = mWeapon != kFists ? mWeapon : (way > 0 ? kTypes - 1 : 0);
    for (int i = 0; i < kTypes; i++)
    {
        at = (at + way + kTypes) % kTypes;
        if (has[at] && at != mWeapon)
        {
            mWeapon = at;
            return true;
        }
    }
    return false;
}

// ---- what is solid ----------------------------------------------------------------------------------------------------

Vec SlideTo(const Vec& from, const Vec& to, float step, SolidAt pSolid, void* pWith)
{
    Vec at = from;
    const int most = static_cast<int>(Length(Sub(to, from)) / step) * 3 + 3; // along a wall and round a corner
    // What of the way is kept, the whole of it first: across the ground, up and down, then an axis alone.
    static const Vec kKeep[7] = {{1, 1, 1}, {1, 1, 0}, {1, 0, 1}, {0, 1, 1}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < most && i < 300; i++)
    {
        const Vec left = Sub(to, at);
        bool moved = false;
        for (const Vec& keep : kKeep)
        {
            const Vec way = {left.x * keep.x, left.y * keep.y, left.z * keep.z};
            const float far = Length(way);
            if (far < step * 0.02f)
            {
                continue;
            }
            const Vec next = Add(at, Scale(way, far > step ? step / far : 1.0f));
            if (!pSolid(next, pWith))
            {
                at = next;
                moved = true;
                break;
            }
        }
        if (!moved)
        {
            break;
        }
    }
    return at;
}

void Relief::Begin(const float lo[2], const float hi[2])
{
    for (int i = 0; i < 2; i++)
    {
        mLo[i] = lo[i];
        mCell[i] = fmaxf((hi[i] - lo[i]) / static_cast<float>(kSide), 1e-5f);
    }
    for (int x = 0; x < kSide; x++)
    {
        for (int y = 0; y < kSide; y++)
        {
            mLow[x][y] = 1e30f;
            mHigh[x][y] = -1e30f;
        }
    }
    mAny = false;
}

void Relief::Add(const Vec& a, const Vec& b, const Vec& c)
{
    // Points over the triangle, no further apart than half a cell.
    const Vec ab = Sub(b, a), ac = Sub(c, a), bc = Sub(c, b);
    const float cell = fminf(mCell[0], mCell[1]) * 0.5f;
    const float longest = fmaxf(fmaxf(fabsf(ab.x) + fabsf(ab.y), fabsf(ac.x) + fabsf(ac.y)), fabsf(bc.x) + fabsf(bc.y));
    const int most = kSide * 4;
    const int n = longest / cell < static_cast<float>(most) ? static_cast<int>(longest / cell) + 1 : most;
    for (int i = 0; i <= n; i++)
    {
        for (int j = 0; j + i <= n; j++)
        {
            const float u = static_cast<float>(i) / static_cast<float>(n), v = static_cast<float>(j) / static_cast<float>(n);
            const Vec p = PortVR::Add(a, PortVR::Add(Scale(ab, u), Scale(ac, v)));
            int x = static_cast<int>((p.x - mLo[0]) / mCell[0]), y = static_cast<int>((p.y - mLo[1]) / mCell[1]);
            x = x < 0 ? 0 : (x >= kSide ? kSide - 1 : x);
            y = y < 0 ? 0 : (y >= kSide ? kSide - 1 : y);
            mLow[x][y] = fminf(mLow[x][y], p.z);
            mHigh[x][y] = fmaxf(mHigh[x][y], p.z);
        }
    }
    mAny = true;
}

bool Relief::Touches(const Vec& at, float radius) const
{
    if (!mAny)
    {
        return false;
    }
    const int x0 = static_cast<int>(floorf((at.x - radius - mLo[0]) / mCell[0]));
    const int x1 = static_cast<int>(floorf((at.x + radius - mLo[0]) / mCell[0]));
    const int y0 = static_cast<int>(floorf((at.y - radius - mLo[1]) / mCell[1]));
    const int y1 = static_cast<int>(floorf((at.y + radius - mLo[1]) / mCell[1]));
    for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < kSide; x++)
    {
        const float cx = mLo[0] + mCell[0] * static_cast<float>(x);
        const float dx = fmaxf(fmaxf(cx - at.x, at.x - cx - mCell[0]), 0.0f);
        for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < kSide; y++)
        {
            if (mHigh[x][y] < mLow[x][y])
            {
                continue;
            }
            const float cy = mLo[1] + mCell[1] * static_cast<float>(y);
            const float dy = fmaxf(fmaxf(cy - at.y, at.y - cy - mCell[1]), 0.0f);
            const float dz = fmaxf(fmaxf(mLow[x][y] - at.z, at.z - mHigh[x][y]), 0.0f);
            if (dx * dx + dy * dy + dz * dz < radius * radius)
            {
                return true;
            }
        }
    }
    return false;
}

// ---- the room ---------------------------------------------------------------------------------------------------------

Vec RoomWalk::Update(const Vec& off, bool stick, float came, float aside, float dt)
{
    const float far = sqrtf(off.x * off.x + off.z * off.z);
    const bool was = mWalking;
    mWalking = !stick && far > (mWalking ? kStop : kGo);
    if (!mWalking)
    {
        mBarred = mBarred && !stick && far > kStop;
        mFor = mCame = mAside = 0.0f;
        return {};
    }
    const Vec way = {off.x / far, 0.0f, off.z / far};
    if (mBarred)
    {
        mBarred = Dot(way, mBarredWay) > 0.75f;
        mWalking = !mBarred;
        mFor = mCame = mAside = 0.0f;
    }
    else if (was)
    {
        // A third of a second to get going, then at least a slow walk.
        mFor += dt;
        mCame += came;
        mAside += aside;
        const bool slides = mAside > 0.05f && mAside > mCame;
        if (mFor > 0.35f || slides)
        {
            mBarred = slides || mCame < 0.04f;
            mBarredWay = way;
            mWalking = !mBarred;
            mFor = mCame = mAside = 0.0f;
        }
    }
    if (!mWalking)
    {
        return {};
    }
    // The further off, the quicker he comes along; the pad's own dead zone is well below the least of it.
    const float push = fminf(0.45f + far * 1.5f, 1.0f);
    return {way.x * push, -way.z * push, 0.0f};
}

Vec RoomStep(const Vec& off, const Vec& step)
{
    const float far = sqrtf(off.x * off.x + off.z * off.z);
    if (far < 1e-4f)
    {
        return {};
    }
    const Vec way = {off.x / far, 0.0f, off.z / far};
    const float along = fminf(step.x * way.x + step.z * way.z, far);
    return along > 0.0f ? Scale(way, along) : Vec();
}

// ---- the body ---------------------------------------------------------------------------------------------------------

Holster HolsterAt(const Vec& hand, const Pose& head, float bodyYaw)
{
    // From the head, turned with the torso: x to the right, y up, z behind.
    const Vec at = Turn(YawTurn(-bodyYaw), Sub(hand, head.mAt));
    struct Place
    {
        Holster mWhich;
        Vec mAt;
        float mReach;
    };
    static const Place kPlaces[] = {
        {kBack, {0.17f, -0.10f, 0.17f}, 0.20f},      {kHipRight, {0.24f, -0.72f, 0.02f}, 0.17f},
        {kHipLeft, {-0.26f, -0.74f, 0.14f}, 0.13f},  {kBelt, {-0.17f, -0.62f, -0.10f}, 0.17f},
        {kChest, {-0.12f, -0.36f, -0.12f}, 0.13f},
    };
    Holster best = kNoHolster;
    float nearest = 1.0f;
    for (const Place& place : kPlaces)
    {
        const float d = Length(Sub(at, place.mAt)) / place.mReach;
        if (d < nearest)
        {
            nearest = d;
            best = place.mWhich;
        }
    }
    return best;
}

bool AtBelt(const Vec& hand, const Pose& head, float bodyYaw)
{
    const Vec at = Turn(YawTurn(-bodyYaw), Sub(hand, head.mAt));
    return at.y < -0.40f && at.y > -1.10f && fabsf(at.x) < 0.45f && at.z > -0.40f && at.z < 0.35f;
}

Vec MagazineWell(const Pose& aim, bool longGun)
{
    // In the grip of a pistol, ahead of the grip of a long gun (tools/models/propsmith/weapons.py).
    return Add(aim.mAt, Turn(aim.mTurn, longGun ? Vec{0.0f, -0.05f, -0.13f} : Vec{0.0f, -0.08f, 0.02f}));
}

bool Swing::Update(const Vec& velocity, const Vec& away, float dt, bool touching)
{
    const float speed = Length(velocity);
    mWait = mWait > dt ? mWait - dt : 0.0f;
    if (speed < kRest)
    {
        mArmed = true;
    }
    if (mArmed && mWait <= 0.0f && speed > (touching ? 1.2f : kStart) &&
        Dot(velocity, Unit(away)) > 0.35f * speed)
    {
        mArmed = false;
        mWait = 0.25f;
        return true;
    }
    return false;
}

bool Waving::Update(float side, bool up, float dt)
{
    if (!up)
    {
        Reset();
        return false;
    }
    mSince += dt;
    if (mWay == 0)
    {
        mWay = 1;
        mFurthest = mTurnedAt = side;
    }
    if (mTurns > 0 && mSince > 0.75f)
    {
        mTurns = 0; // it has come to rest
    }
    if ((side - mFurthest) * static_cast<float>(mWay) > 0.0f)
    {
        mFurthest = side;
    }
    else if (fabsf(side - mFurthest) > 0.015f)
    {
        // It goes the other way now. A tremble does not count.
        mTurns = fabsf(mFurthest - mTurnedAt) >= kLeast ? mTurns + 1 : 0;
        mSince = 0.0f;
        mTurnedAt = mFurthest;
        mFurthest = side;
        mWay = -mWay;
    }
    if (mTurns < 3)
    {
        return false;
    }
    mTurns = 0;
    return true;
}

void Throwing::Feed(const Vec& velocity, float dt)
{
    for (int i = 0; i < mCount; i++)
    {
        mAge[i] += dt;
    }
    mSpeed[mNext] = velocity;
    mAge[mNext] = 0.0f;
    mNext = (mNext + 1) % kKept;
    mCount = mCount < kKept ? mCount + 1 : kKept;
}

bool Throwing::LetGo(Vec* pVelocity) const
{
    float peak = 0.0f;
    for (int i = 0; i < mCount; i++)
    {
        peak = mAge[i] <= kWindow ? fmaxf(peak, Length(mSpeed[i])) : peak;
    }
    if (peak < kLeast)
    {
        return false;
    }
    // The mean way of the fast part: a single frame's one shakes.
    Vec sum;
    for (int i = 0; i < mCount; i++)
    {
        if (mAge[i] <= kWindow && Length(mSpeed[i]) >= 0.7f * peak)
        {
            sum = Add(sum, mSpeed[i]);
        }
    }
    if (Length(sum) < 1e-4f)
    {
        return false;
    }
    Vec way = Unit(sum);
    // Let go late the hand is already on its way down: a little of the lift it had is given back.
    way = Unit(Add(way, {0.0f, 0.2f * sqrtf(way.x * way.x + way.z * way.z), 0.0f}));
    *pVelocity = Scale(way, fmaxf(kSlowest, fminf(peak * kGain, kFastest)));
    return true;
}

Vec Throwing::Lob(const Vec& ahead)
{
    return Scale(Unit(Add(Unit(ahead), {0.0f, 0.45f, 0.0f})), kLob);
}

float StickTurn::Update(float x, int snap, float dt, float speed)
{
    const float push = fabsf(x);
    if (snap <= 0)
    {
        mCentred = push < 0.3f;
        const float t = push > 0.2f ? (push - 0.2f) / 0.8f : 0.0f;
        return (x > 0.0f ? -1.0f : 1.0f) * t * t * speed * dt;
    }
    if (push < 0.35f)
    {
        mCentred = true;
    }
    else if (mCentred && push > 0.65f)
    {
        mCentred = false;
        return (x > 0.0f ? -1.0f : 1.0f) * static_cast<float>(snap) * kPi / 180.0f;
    }
    return 0.0f;
}

float FollowYaw(float body, float head, bool walking, float dt)
{
    const float gap = WrapAngle(head - body);
    const float free = walking ? 0.0f : 0.35f; // twenty degrees of the neck's own: more, and the arms came out of a chest turned away
    const float over = gap > free ? gap - free : (gap < -free ? gap + free : 0.0f);
    return WrapAngle(body + over * (1.0f - expf(-dt / 0.10f)));
}

Vec Leash(const Vec& middle, const Vec& head, float reach)
{
    const Vec off = {head.x - middle.x, 0.0f, head.z - middle.z};
    const float length = Length(off);
    if (length <= reach)
    {
        return middle;
    }
    const Vec by = Scale(off, (length - reach) / length);
    return {middle.x + by.x, middle.y, middle.z + by.z};
}
} // namespace PortVR
