#include "particles.hpp"
#include "view.hpp"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's effect quads and the shared textures
#include "../3D/frame3d.hpp"
#include "../3D/models3d_draw.hpp"
#include "../3D/particles3d.hpp"
#include "../3D/pass3d.hpp"
void port_DrawParticles(s32 slot, s32 width, s32 height, const u32* pRgba, u32 version, const f32* pCorners,
                        const u32* pColours, s32 count, bool additive);
#endif

namespace PortParticles
{
namespace
{
const s32 kMaxQuads = 1024;
const s32 kNumTextures = kNumSlots; // models3d_draw.cpp kEffectSlots
// The 2D path's own texture slots: the port's other particle modules use 0..5 (fire_smoke, blastextras, gun_fx).
const s32 kFirstSlot2D = 6;

Quad sQuads[kMaxQuads];
s32 sNumQuads;
s32 sEmitted3D;

s32 LayerOf(const Quad& q)
{
    s32 layer = static_cast<s32>(floorf(q.mZ));
    layer = layer < q.mLayer ? q.mLayer : layer;
    return layer < 1 ? 1 : (layer > 7 ? 7 : layer);
}

bool In3D()
{
    return PortFrame3D::TppActive() || PortFrame3D::TopDown3D();
}

void ToArgb(const f32 colour[4], u32* pOut, bool premultiply)
{
    const auto c = [](f32 v) {
        return static_cast<u32>(v <= 0.0f ? 0.0f : (v >= 1.0f ? 255.0f : v * 255.0f + 0.5f));
    };
    // Turn 637: the additive draw sums the colour and never looks at the tint's alpha (the 3D view blends it with
    // GL_SRC_ALPHA), so the alpha goes into the colour first - the same light both views add.
    const f32 k = premultiply ? colour[3] : 1.0f;
    *pOut = (c(colour[3]) << 24) | (c(colour[0] * k) << 16) | (c(colour[1] * k) << 8) | c(colour[2] * k);
}

// A particle's quad on the screen, projected where its cell is (the port's own 2D particles place theirs the same
// way: fire_smoke.cpp Corners). The world corner is kept for the vertex lighting; the screen half sizes come from
// projecting a half-size step along each map axis (turn 637: separately, so an elongated quad - a casing, a rain
// streak - is drawn elongated in the top-down view too, not squared to one half size).
bool ScreenCorners(const Quad& q, f32* pOut)
{
    static const f32 kx[4] = {-1.0f, 1.0f, 1.0f, -1.0f};
    static const f32 ky[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
    static const f32 ku[4] = {0.0f, 1.0f, 1.0f, 0.0f};
    static const f32 kv[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    const f32 halfW = q.mWidth * 0.5f, halfH = q.mHeight * 0.5f;
    f32 sx, sy, ex, ey, fx, fy;
    PortView::GroundToScreen(q.mX, q.mY, q.mZ, &sx, &sy);
    PortView::GroundToScreen(q.mX + halfW, q.mY, q.mZ, &ex, &ey);
    PortView::GroundToScreen(q.mX, q.mY + halfH, q.mZ, &fx, &fy);
    const f32 halfPxW = ex - sx, halfPxH = fy - sy;
    if (halfPxW <= 0.02f || halfPxW > 1200.0f || halfPxH <= 0.02f || halfPxH > 1200.0f)
    {
        return false;
    }
    const f32 c = cosf(q.mAngle), s = sinf(q.mAngle);
    // reG2-3D (turn 908): the quad is turned in the map plane and only then scaled. Turning the unit corner and
    // scaling the two axes of the turned corner separately (its x by the width, its y by the height) came out right
    // for a square quad only: a streak or a casing 20 times longer than it is wide collapsed into a diamond at 45
    // degrees. The angle is the 3D flat quad's own (models_sprite.vert.glsl: local +x runs along (cos, -sin) in the
    // map's x and y, y southwards), so one quad description turns the same way in both views.
    const f32 pxPerCell = halfPxW / halfW;
    for (s32 i = 0; i < 4; i++)
    {
        const f32 bx = kx[i] * halfW, by = ky[i] * halfH;
        const f32 wx = bx * c - by * s, wy = -bx * s - by * c;
        f32* o = &pOut[i * 7];
        o[0] = sx + wx * pxPerCell;
        o[1] = sy + wy * pxPerCell;
        o[2] = ku[i];
        o[3] = kv[i];
        o[4] = q.mX + wx;
        o[5] = q.mY + wy;
        o[6] = q.mZ;
    }
    return true;
}
} // namespace

bool Enabled()
{
    const char* pValue = getenv("REG2_3D_PARTICLES");
    return !pValue || !*pValue || atoi(pValue) != 0;
}

s32 Pending()
{
    return sNumQuads;
}

void BeginFrame()
{
    // REG2_3D_PARTDBG=1: the 3D side's count of the previous frame, once a second.
    if (getenv("REG2_3D_PARTDBG"))
    {
        static s32 sDbgFrames;
        if ((sDbgFrames++ % 60) == 0 && In3D())
        {
            fprintf(stderr, "[partdbg] 3D quads emitted last frame: %d\n", sEmitted3D);
        }
    }
    sNumQuads = 0;
    sEmitted3D = 0;
#if defined(GTA2_PORT_SDL)
    PortParticles3D::BeginFrame(); // turn 1167
#endif
}

f32 AngleAlong(f32 dx, f32 dy, f32 dz, f32* pShare, const f32* pAt)
{
    f32 right = dx, up = -dy; // the classic top-down view: x to the right, y down the screen
#if defined(GTA2_PORT_SDL)
    const PortPass3D::Camera camera = PortPass3D::GetCamera();
    if (In3D() && camera.mValid)
    {
        right = dx * camera.mRight.mX + dy * camera.mRight.mY + dz * camera.mRight.mZ;
        up = dx * camera.mUp.mX + dy * camera.mUp.mY + dz * camera.mUp.mZ;
        if (pAt)
        {
            const f32 x = pAt[0] - camera.mEye.mX, y = pAt[1] - camera.mEye.mY, z = pAt[2] - camera.mEye.mZ;
            const f32 depth = x * camera.mFwd.mX + y * camera.mFwd.mY + z * camera.mFwd.mZ;
            if (depth > 0.05f)
            {
                const f32 away = (dx * camera.mFwd.mX + dy * camera.mFwd.mY + dz * camera.mFwd.mZ) / depth;
                right -= away * (x * camera.mRight.mX + y * camera.mRight.mY + z * camera.mRight.mZ);
                up -= away * (x * camera.mUp.mX + y * camera.mUp.mY + z * camera.mUp.mZ);
            }
        }
    }
#endif
    if (pShare)
    {
        const f32 length = sqrtf(dx * dx + dy * dy + dz * dz);
        *pShare = length > 1e-5f ? fminf(1.0f, sqrtf(right * right + up * up) / length) : 0.0f;
    }
    return atan2f(up, right);
}

void Emit(const Quad& q)
{
    if (q.mTexture >= kNumTextures)
    {
        return;
    }
#if defined(GTA2_PORT_SDL)
    if (In3D())
    {
        PortModels3DDraw::AddEffect(q.mTexture, q.mX, q.mY, q.mZ, q.mWidth, q.mHeight, q.mAngle, q.mColour,
                                   q.mAdditive, q.mFlat, q.mNoDepth, q.mGlow, q.mSharp, q.mNearer);
        if (q.mMuzzle)
        {
            PortModels3DDraw::SetLastEffectMuzzle(q.mMuzzle, q.mMuzzleLeft);
        }
        sEmitted3D++;
        return;
    }
    if (Enabled() && sNumQuads < kMaxQuads)
    {
        sQuads[sNumQuads++] = q;
    }
#endif
}

namespace
{
// Draws the queued quads of one layer (all == true: every quad still queued) and drops those from the list. The
// classic top-down view's side of the shared layer: port_DrawParticles with the shared effect textures.
void DrawQueued(s32 layer, bool all)
{
#if defined(GTA2_PORT_SDL)
    if (!sNumQuads)
    {
        return;
    }
    // The 3D frame draws the world itself: the quads went or go into its effect pass, nothing here.
    if (In3D() || !Enabled())
    {
        sNumQuads = 0;
        return;
    }
    static f32 sCorners[kMaxQuads * 28];
    static u32 sColours[kMaxQuads];
    s32 drawn = 0;
    s32 skipped = 0;
    for (s32 slot = 0; slot < kNumTextures; slot++)
    {
        int width = 0, height = 0;
        const unsigned int* pPixels = PortModels3DDraw::EffectPixels(slot, &width, &height);
        if (!pPixels)
        {
            continue;
        }
        for (s32 pass = 0; pass < 2; pass++)
        {
            const bool additive = pass == 0;
            s32 count = 0;
            for (s32 i = 0; i < sNumQuads; i++)
            {
                const Quad& q = sQuads[i];
                if (q.mTexture != slot || (q.mAdditive || q.mGlow) != additive || (!all && LayerOf(q) != layer))
                {
                    continue;
                }
                if (!ScreenCorners(q, &sCorners[count * 28]))
                {
                    skipped++;
                    continue;
                }
                ToArgb(q.mColour, &sColours[count], additive);
                count++;
            }
            if (count)
            {
                port_DrawParticles(kFirstSlot2D + slot, width, height, pPixels, PortModels3DDraw::EffectVersion(slot), sCorners, sColours, count,
                                   additive);
                drawn += count;
            }
        }
    }
    // The layer's particles are drawn: drop them, keep whatever is still waiting for a higher layer.
    if (all)
    {
        sNumQuads = 0;
    }
    else
    {
        s32 keep = 0;
        for (s32 i = 0; i < sNumQuads; i++)
        {
            if (LayerOf(sQuads[i]) != layer)
            {
                sQuads[keep++] = sQuads[i];
            }
        }
        sNumQuads = keep;
    }
    if (getenv("REG2_3D_PARTDBG"))
    {
        // The classic top-down view's side of the shared particle layer: what this layer had and drew.
        static s32 sDbgFrames, sDbgDrawn, sDbgSkipped;
        sDbgFrames++;
        sDbgDrawn += drawn;
        sDbgSkipped += skipped;
        if ((sDbgFrames % 30) == 0)
        {
            fprintf(stderr, "[partdbg] 2D layer %d%s: %d quads drawn in 30 calls, %d not placed\n", layer,
                    all ? " (rest)" : "", sDbgDrawn, sDbgSkipped);
            sDbgDrawn = 0;
            sDbgSkipped = 0;
        }
    }
#else
    (void)layer;
    (void)all;
#endif
}
} // namespace

void Draw2DLayer(s32 layer)
{
    DrawQueued(layer, false);
}

void Flush2D()
{
    // Everything still queued: particles emitted after their own layer's turn (the weather's rain and splashes are
    // emitted by DrawTopDown, which runs after the map's layer loop) - a rain overlay belongs on top anyway.
    DrawQueued(7, true);
}

void EmitTestRow(float x, float y, float z)
{
    static const f32 kTints[12][4] = {{0.55f, 0.55f, 0.55f, 0.80f}, {1.00f, 0.55f, 0.16f, 0.95f},
                                                {1.00f, 0.88f, 0.45f, 0.95f}, {0.70f, 0.86f, 1.00f, 0.85f},
                                                {1.00f, 0.95f, 0.70f, 0.95f}, {0.86f, 0.70f, 0.36f, 0.95f},
                                                {0.25f, 0.22f, 0.20f, 0.75f}, {0.70f, 0.72f, 0.75f, 0.90f},
                                                {0.70f, 0.80f, 1.00f, 0.80f}, {0.85f, 0.92f, 1.00f, 0.85f},
                                                {1.00f, 0.92f, 0.60f, 0.55f}, {1.00f, 0.90f, 0.70f, 0.70f}};
    for (s32 i = 0; i < kNumTextures; i++)
    {
        Quad q;
        // Twelve to a row.
        q.mX = x + (static_cast<f32>(i % 12) - 5.5f) * 0.55f;
        q.mY = y;
        q.mZ = z + static_cast<f32>(i / 12) * 0.5f;
        q.mWidth = 0.45f;
        q.mHeight = 0.45f;
        q.mAngle = 0.0f;
        for (s32 c = 0; c < 4; c++)
        {
            q.mColour[c] = i < 12 ? kTints[i][c] : 1.0f;
        }
        q.mTexture = static_cast<u8>(i);
        q.mAdditive = i == 1 || i == 2 || i == 4 || i == 9 || i == 10 || i == 11;
        q.mFlat = false;
        q.mNoDepth = false;
        Emit(q);
    }
}
} // namespace PortParticles
