#include "effect_looks.hpp"
#include "particles.hpp"
#include <math.h>
#include <stdint.h>

#if defined(GTA2_PORT_SDL)
#include "../3D/frame3d.hpp"
#endif

namespace PortEffectLooks
{
namespace
{
using PortParticles::Quad;

const f32 kTwoPi = 6.2831853f;
// Every quad is a draw call of its own and paints over the others: a phone does without the finer ones.
#if defined(__ANDROID__)
const bool kFine = false;
#else
const bool kFine = true;
#endif

f32 Rnd(u32 seed, u32 i)
{
    u32 h = seed * 0x9E3779B1u ^ i * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return (h & 0xFFFFFF) / 16777216.0f;
}

f32 Clamp01(f32 v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

f32 Smooth(f32 e0, f32 e1, f32 v)
{
    const f32 t = Clamp01((v - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

bool In3D()
{
#if defined(GTA2_PORT_SDL)
    return PortFrame3D::TppActive() || PortFrame3D::TopDown3D();
#else
    return false;
#endif
}

Quad Make(s32 slot, f32 x, f32 y, f32 z, f32 width, f32 height, f32 angle)
{
    Quad q;
    q.mX = x;
    q.mY = y;
    q.mZ = z;
    q.mWidth = width;
    q.mHeight = height;
    q.mAngle = angle;
    q.mColour[0] = q.mColour[1] = q.mColour[2] = q.mColour[3] = 1.0f;
    q.mTexture = static_cast<u8>(slot);
    q.mAdditive = false;
    q.mFlat = false;
    q.mNoDepth = false;
    return q;
}

void Send(Quad q, f32 r, f32 g, f32 b, f32 a)
{
    q.mColour[0] = r;
    q.mColour[1] = g;
    q.mColour[2] = b;
    q.mColour[3] = a;
    if (a > 0.006f)
    {
        PortParticles::Emit(q);
    }
}

// Fire: laid over the picture in its own colour, `gain` over 1 where it is hot enough to dazzle. The classic
// top-down view can only add it, where a full stack of quads would go white: thinner there.
void SendFire(Quad q, f32 gain, f32 a)
{
    q.mGlow = true;
    Send(q, gain, gain, gain, In3D() ? a : a * 0.45f);
}

s32 Frame(s32 first, s32 count, f32 t)
{
    const s32 i = static_cast<s32>(Clamp01(t) * static_cast<f32>(count));
    return first + (i < count ? i : count - 1);
}

// The splinters and drops drawn as streaks along their flight: the streak texture (8) runs along the quad's height.
void Streak(f32 x, f32 y, f32 z, f32 dx, f32 dy, f32 dz, f32 length, f32 width, f32 r, f32 g, f32 b, f32 a)
{
    f32 share = 1.0f;
    const f32 angle = PortParticles::AngleAlong(dx, dy, dz, &share);
    Quad q = Make(8, x, y, z, width, width + length * share, angle - kTwoPi * 0.25f);
    q.mAdditive = true;
    Send(q, r, g, b, a);
}
} // namespace

u32 SeedOf(const void* pWhat)
{
    return static_cast<u32>(reinterpret_cast<uintptr_t>(pWhat) >> 3) * 2654435761u;
}

void Fireball(f32 x, f32 y, f32 z, f32 size, f32 t, u32 seed)
{
    const f32 gain = 1.0f + 0.55f * (1.0f - t) * (1.0f - t);
    const f32 in = Smooth(-0.06f, 0.10f, t), out = 1.0f - Smooth(0.80f, 1.05f, t);
    const s32 parts = kFine ? 2 : 1;
    for (s32 i = 0; i < parts; i++)
    {
        const u32 s = seed + static_cast<u32>(i) * 7919u;
        // Each lump off centre, of its own size and a little ahead or behind in age: no two stand on one another.
        const f32 a = Rnd(s, 1) * kTwoPi, off = size * (0.06f + 0.22f * Rnd(s, 2)) * (0.5f + 0.5f * t);
        const f32 lump = size * (i ? 0.45f + 0.25f * Rnd(s, 3) : 0.72f + 0.38f * Rnd(s, 3)) * (0.75f + 0.35f * t);
        const f32 age = Clamp01(t + (Rnd(s, 4) - 0.5f) * 0.16f);
        const f32 turn = Rnd(s, 5) * kTwoPi + (Rnd(s, 6) - 0.5f) * 1.1f * t;
        const Quad q = Make(Frame(PortParticles::kFireball, PortParticles::kFireballFrames, age), x + cosf(a) * off,
                            y + sinf(a) * off, z + (Rnd(s, 7) - 0.4f) * off, lump, lump, turn);
        SendFire(q, gain, 0.80f * in * out);
    }
}

void Tongue(f32 x, f32 y, f32 z, f32 height, f32 t, f32 alpha, u32 seed, s32 layer)
{
    const f32 h = height * (0.65f + 0.45f * Smooth(0.0f, 0.5f, t));
    const f32 lean = (Rnd(seed, 1) - 0.5f) * 0.5f;
    Quad q = Make(Frame(PortParticles::kFlame, PortParticles::kFlameFrames, t), x, y, z + h * 0.47f, h * 0.66f, h, lean);
    q.mLayer = layer;
    SendFire(q, 1.75f - 0.65f * t, alpha * Smooth(0.0f, 0.10f, t) * (1.0f - Smooth(0.72f, 1.0f, t)));
}

void Flames(f32 x, f32 y, f32 z, f32 spread, f32 level, f64 seconds, u32 seed, s32 layer)
{
    const f32 size = 0.20f + 1.55f * spread;
    const s32 count = static_cast<s32>((kFine ? 6.0f : 4.0f) + (kFine ? 24.0f : 14.0f) * spread);
    for (s32 i = 0; i < count; i++)
    {
        // Each tongue burns, dies and starts again somewhere else in the patch.
        const u32 s = seed + static_cast<u32>(i) * 104729u;
        const f32 rate = 1.25f + 0.75f * Rnd(s, 1);
        const f64 turns = fmod(seconds, 4096.0) * rate + Rnd(s, 2);
        const u32 round = static_cast<u32>(turns);
        const f32 t = static_cast<f32>(turns - round);
        const u32 r = s ^ round * 0x27D4EB2Du;
        const f32 a = Rnd(r, 3) * kTwoPi, far = sqrtf(Rnd(r, 4));
        // The middle burns highest.
        const f32 h = size * (0.55f + 0.65f * Rnd(r, 5)) * (1.15f - 0.55f * far) * (0.45f + 0.55f * level);
        Tongue(x + cosf(a) * far * spread, y + sinf(a) * far * spread, z + 0.10f * h * t, h, t, 0.82f * Smooth(0.0f, 0.4f, level), r, layer);
    }
}

void FlameJet(f32 x, f32 y, f32 z, const f32 dir[3], f32 t, u32 seed)
{
    // A thin burning jet that holds together most of the way (turn 1146: as narrow as the top-down picture's), and only at its end
    // rolls up into fire that climbs with its own heat.
    if (t < 1.0f)
    {
        const f32 at[3] = {x, y, z};
        f32 share = 1.0f;
        const f32 angle = PortParticles::AngleAlong(dir[0], dir[1], dir[2], &share, at);
        Quad q = Make(PortParticles::kStream, x, y, z, 0.10f + 0.24f * share, 0.030f + 0.095f * t, angle);
        q.mAdditive = true;
        const f32 a = 0.75f * (1.0f - 0.75f * Smooth(0.35f, 1.0f, t));
        Send(q, 1.0f, 0.62f + 0.25f * (1.0f - t), 0.22f + 0.35f * (1.0f - Smooth(0.0f, 0.2f, t)), a);
    }
    const f32 a = Rnd(seed, 1) * kTwoPi, off = 0.035f * t * Rnd(seed, 2);
    const f32 up = 0.07f * t * t * t;
    const f32 size = (0.030f + 0.11f * t + 0.12f * t * t * t) * (0.80f + 0.40f * Rnd(seed, 3));
    const f32 age = Clamp01(0.95f * t + (Rnd(seed, 4) - 0.5f) * 0.14f);
    const Quad ball = Make(Frame(PortParticles::kFireball, PortParticles::kFireballFrames, age), x + cosf(a) * off,
                           y + sinf(a) * off, z + up + off * 0.5f, size, size, Rnd(seed, 5) * kTwoPi + 1.6f * t);
    SendFire(ball, 1.9f - 0.8f * t, 0.85f * Smooth(0.0f, 0.10f, t) * (1.0f - Smooth(0.78f, 1.02f, t)));
    if (kFine && t > 0.55f && Rnd(seed, 6) < 0.35f)
    {
        // Tongues licking up out of the stream.
        Tongue(x, y, z + up - 0.02f, 0.08f + 0.13f * t, Clamp01((t - 0.55f) / 0.45f), 0.70f, seed);
    }
    if (t > 0.70f && Rnd(seed, 7) < 0.35f)
    {
        const f32 u = (t - 0.70f) / 0.30f;
        const Quad smoke = Make(PortParticles::kBillow + static_cast<s32>(seed >> 30), x, y, z + up + 0.06f + 0.16f * u,
                                0.18f + 0.20f * u, 0.18f + 0.20f * u, (Rnd(seed, 8) - 0.5f) * 1.2f);
        Send(smoke, 0.24f, 0.22f, 0.21f, 0.30f * Smooth(0.0f, 0.3f, u) * (1.0f - u));
    }
    if (Rnd(seed, 9) < 0.30f)
    {
        // Burning drops that fall out of it.
        const f32 side = (Rnd(seed, 10) - 0.5f) * 0.2f * t;
        const f32 fall = 0.10f * t - 0.32f * t * t;
        Streak(x - dir[1] * side, y + dir[0] * side, z + fall, dir[0], dir[1], dir[2] - 0.5f * t, 0.07f, 0.022f, 1.0f, 0.70f,
               0.28f, 0.95f * (1.0f - t));
    }
}

void WaterJet(f32 x, f32 y, f32 z, const f32 dir[3], f32 ground, f32 t, u32 seed)
{
    f32 share = 1.0f;
    const f32 angle = PortParticles::AngleAlong(dir[0], dir[1], dir[2], &share);
    // Whole at the nozzle, then fraying into drops and spray.
    const f32 whole = 1.0f - Smooth(0.35f, 1.0f, t);
    const f32 wide = 0.055f + 0.17f * t;
    const f32 shiver = (Rnd(seed, 1) - 0.5f) * 0.05f * t;
    Send(Make(PortParticles::kStream, x, y, z + shiver, wide + 0.34f * share, wide, angle), 0.86f, 0.94f, 1.0f,
         0.35f + 0.55f * whole);
    const f32 size = 0.10f + 0.42f * t;
    if (t > 0.12f)
    {
        Send(Make(PortParticles::kDrops, x + (Rnd(seed, 2) - 0.5f) * 0.10f * t, y + (Rnd(seed, 3) - 0.5f) * 0.10f * t, z - 0.03f * t,
                  size, size, Rnd(seed, 4) * kTwoPi),
             0.92f, 0.97f, 1.0f, 0.75f * Smooth(0.12f, 0.45f, t) * (1.0f - 0.5f * t));
    }
    if (kFine || Rnd(seed, 5) < 0.5f)
    {
        const f32 mist = 0.16f + 0.55f * t;
        Send(Make(PortParticles::kMist, x, y, z + 0.04f * t, mist, mist, Rnd(seed, 6) * kTwoPi), 0.88f, 0.94f, 1.0f,
             0.05f + 0.20f * Smooth(0.1f, 0.8f, t));
    }
    if (t > 0.76f)
    {
        // It comes down: water thrown up again from the road, and rings running out over it.
        const f32 u = Clamp01((t - 0.76f) / 0.24f);
        const f32 h = (0.20f + 0.16f * Rnd(seed, 7)) * (0.6f + 0.6f * u);
        Send(Make(PortParticles::kCrown, x, y, ground + h * 0.46f, h * 1.35f, h, 0.0f), 0.90f, 0.96f, 1.0f, 0.75f * (1.0f - u * u));
        if (Rnd(seed, 8) < 0.5f)
        {
            const f32 ring = 0.16f + 0.42f * u;
            Quad q = Make(9, x, y, ground + 0.02f, ring, ring, 0.0f);
            q.mFlat = true;
            q.mAdditive = true;
            Send(q, 0.55f, 0.62f, 0.68f, 0.40f * (1.0f - u));
        }
    }
}

void Splash(f32 x, f32 y, f32 z, f32 ground, f32 t, u32 seed)
{
    const f32 arc = 4.0f * t * (1.0f - t);
    const f32 high = 0.16f + 0.22f * Rnd(seed, 1);
    const f32 size = 0.14f + 0.26f * t;
    Send(Make(PortParticles::kDrops, x, y, z + 0.04f + high * arc, size, size, Rnd(seed, 2) * kTwoPi), 0.92f, 0.97f, 1.0f,
         0.62f * (1.0f - t * t));
    // The game starts several of these a tick where a jet hits something: the sheet and the haze on a part of them
    // only, or together they are one white ball.
    if (t < 0.65f && Rnd(seed, 7) < 0.45f)
    {
        const f32 u = t / 0.65f, h = 0.13f + 0.24f * Smooth(0.0f, 0.5f, u) * (0.6f + 0.6f * Rnd(seed, 3));
        Send(Make(PortParticles::kCrown, x, y, z + h * 0.46f, h * 1.2f, h, (Rnd(seed, 4) - 0.5f) * 0.4f), 0.90f, 0.96f, 1.0f,
             0.60f * (1.0f - u * u));
    }
    if (kFine && Rnd(seed, 8) < 0.35f)
    {
        const f32 mist = 0.20f + 0.40f * t;
        Send(Make(PortParticles::kMist, x, y, z + 0.08f + 0.5f * high * t, mist, mist, Rnd(seed, 5) * kTwoPi), 0.88f, 0.94f, 1.0f,
             0.16f * (1.0f - t));
    }
    if (Rnd(seed, 6) < 0.25f)
    {
        const f32 ring = 0.18f + 0.60f * t;
        Quad q = Make(9, x, y, ground + 0.02f, ring, ring, 0.0f);
        q.mFlat = true;
        q.mAdditive = true;
        Send(q, 0.55f, 0.62f, 0.68f, 0.45f * (1.0f - t));
    }
}

f32 ShockRadius(f32 power, f32 age)
{
    // Fast at first, then braked by the air.
    return power * (0.35f + 5.2f * (1.0f - expf(-age * 3.4f)));
}

void BlastWave(f32 x, f32 y, f32 z, f32 power, f32 age, bool dust, u32 seed)
{
    if (age < 0.40f)
    {
        // On the road under the front (ShockRadius); the shell over it is the post pass's.
        const f32 u = age / 0.40f, ring = 2.0f * ShockRadius(power, age);
        Quad q = Make(9, x, y, z + 0.03f, ring, ring, 0.0f);
        q.mFlat = true;
        q.mAdditive = true;
        Send(q, 1.0f, 0.78f, 0.52f, 0.38f * (1.0f - u));
    }
    if (dust && age < 1.5f)
    {
        const f32 u = age / 1.5f;
        const s32 count = kFine ? 14 : 7;
        for (s32 i = 0; i < count; i++)
        {
            const u32 s = seed + static_cast<u32>(i) * 7919u;
            const f32 a = (static_cast<f32>(i) + 0.7f * Rnd(s, 1)) * kTwoPi / static_cast<f32>(count);
            const f32 r = power * (0.25f + (1.1f + 0.7f * Rnd(s, 2)) * (1.0f - expf(-age * 4.5f)));
            const f32 size = power * (0.30f + 0.55f * sqrtf(u)) * (0.8f + 0.4f * Rnd(s, 3));
            Send(Make(PortParticles::kBillow + (i & 3), x + cosf(a) * r, y + sinf(a) * r, z + 0.30f * size + 0.12f * u, size, size,
                      (Rnd(s, 4) - 0.5f) * 1.0f + 0.4f * u),
                 0.46f, 0.42f, 0.36f, 0.42f * Smooth(0.0f, 0.08f, u) * (1.0f - u));
        }
    }
    const s32 sparks = kFine ? 34 : 14;
    for (s32 i = 0; i < sparks; i++)
    {
        const u32 s = seed ^ (static_cast<u32>(i) + 1u) * 0x165667B1u;
        const f32 life = 0.45f + 0.80f * Rnd(s, 1);
        if (age >= life)
        {
            continue;
        }
        // Thrown out hard, braked by the air, then falling; what reaches the road goes out.
        const f32 a = Rnd(s, 2) * kTwoPi, lift = 0.25f + 1.05f * Rnd(s, 3), speed = power * (2.4f + 4.2f * Rnd(s, 4));
        const f32 drag = expf(-2.4f * age), gone = (1.0f - drag) / 2.4f;
        const f32 vx = cosf(a) * cosf(lift) * speed, vy = sinf(a) * cosf(lift) * speed, vz = sinf(lift) * speed;
        const f32 up = 0.20f + vz * gone - 1.9f * age * age;
        if (up < 0.02f)
        {
            continue;
        }
        const f32 dx = vx * drag, dy = vy * drag, dz = vz * drag - 3.8f * age, u = age / life;
        const f32 fast = sqrtf(dx * dx + dy * dy + dz * dz);
        Streak(x + vx * gone, y + vy * gone, z + up, dx, dy, dz, 0.05f + 0.065f * fast, 0.030f, 1.0f, 0.86f - 0.50f * u,
               0.50f * (1.0f - u) * (1.0f - u) + 0.08f, 1.0f - u * u);
    }
}
} // namespace PortEffectLooks
