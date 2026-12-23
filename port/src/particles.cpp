#include "particles.hpp"
#include "view.hpp"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's effect quads and the shared textures
#include "../../Source/3D/frame3d.hpp"
#include "../../Source/3D/models3d_draw.hpp"
void port_DrawParticles(s32 slot, s32 width, s32 height, const u32* pRgba, u32 version, const f32* pCorners,
                        const u32* pColours, s32 count, bool additive);
#endif

namespace PortParticles
{
namespace
{
const s32 kMaxQuads = 512;
const s32 kNumTextures = 12; // models3d_draw.cpp kEffectSlots
// The 2D path's own texture slots: the port's other particle modules use 0..5 (fire_smoke, blastextras, gun_fx).
const s32 kFirstSlot2D = 6;

Quad sQuads[kMaxQuads];
s32 sNumQuads;
s32 sEmitted3D;

s32 LayerOf(f32 z)
{
    const s32 layer = static_cast<s32>(floorf(z));
    return layer < 1 ? 1 : (layer > 7 ? 7 : layer);
}

bool In3D()
{
    return PortFrame3D::TppActive() || PortFrame3D::TopDown3D();
}

void ToArgb(const f32 colour[4], u32* pOut)
{
    const auto c = [](f32 v) {
        return static_cast<u32>(v <= 0.0f ? 0.0f : (v >= 1.0f ? 255.0f : v * 255.0f + 0.5f));
    };
    *pOut = (c(colour[3]) << 24) | (c(colour[0]) << 16) | (c(colour[1]) << 8) | c(colour[2]);
}

// A particle's quad on the screen, projected where its cell is (the port's own 2D particles place theirs the same
// way: fire_smoke.cpp Corners). The world corner is kept for the vertex lighting, and the reach in cells of a
// half-size step gives the screen half size; the projection takes the same scale in x and y.
bool ScreenCorners(const Quad& q, f32* pOut)
{
    static const f32 kx[4] = {-1.0f, 1.0f, 1.0f, -1.0f};
    static const f32 ky[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
    static const f32 ku[4] = {0.0f, 1.0f, 1.0f, 0.0f};
    static const f32 kv[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    const f32 halfW = q.mWidth * 0.5f, halfH = q.mHeight * 0.5f;
    f32 sx, sy, ex, ey;
    PortView::GroundToScreen(q.mX, q.mY, q.mZ, &sx, &sy);
    PortView::GroundToScreen(q.mX + halfW, q.mY + halfH, q.mZ, &ex, &ey);
    const f32 halfPx = ex - sx;
    if (halfPx <= 0.02f || halfPx > 1200.0f)
    {
        return false;
    }
    const f32 c = cosf(q.mAngle), s = sinf(q.mAngle);
    for (s32 i = 0; i < 4; i++)
    {
        const f32 rx = kx[i] * c - ky[i] * s, ry = kx[i] * s + ky[i] * c;
        f32* o = &pOut[i * 7];
        o[0] = sx + rx * halfPx;
        o[1] = sy + ry * halfPx;
        o[2] = ku[i];
        o[3] = kv[i];
        o[4] = q.mX + rx * halfW;
        o[5] = q.mY + ry * halfH;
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
                                   q.mAdditive, q.mFlat, q.mNoDepth);
        sEmitted3D++;
        return;
    }
    if (Enabled() && sNumQuads < kMaxQuads)
    {
        sQuads[sNumQuads++] = q;
    }
#endif
}

void Draw2DLayer(s32 layer)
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
                if (q.mTexture != slot || q.mAdditive != additive || LayerOf(q.mZ) != layer)
                {
                    continue;
                }
                if (!ScreenCorners(q, &sCorners[count * 28]))
                {
                    skipped++;
                    continue;
                }
                ToArgb(q.mColour, &sColours[count]);
                count++;
            }
            if (count)
            {
                port_DrawParticles(kFirstSlot2D + slot, width, height, pPixels, 1u, sCorners, sColours, count,
                                   additive);
                drawn += count;
            }
        }
    }
    // The layer's particles are drawn: drop them, keep whatever is still waiting for a higher layer.
    s32 keep = 0;
    for (s32 i = 0; i < sNumQuads; i++)
    {
        if (LayerOf(sQuads[i].mZ) != layer)
        {
            sQuads[keep++] = sQuads[i];
        }
    }
    sNumQuads = keep;
    if (getenv("REG2_3D_PARTDBG"))
    {
        // The classic top-down view's side of the shared particle layer: what this layer had and drew.
        static s32 sDbgFrames, sDbgDrawn, sDbgSkipped;
        sDbgFrames++;
        sDbgDrawn += drawn;
        sDbgSkipped += skipped;
        if ((sDbgFrames % 30) == 0)
        {
            fprintf(stderr, "[partdbg] 2D layer %d: %d quads drawn in 30 calls, %d not placed\n", layer, sDbgDrawn,
                    sDbgSkipped);
            sDbgDrawn = 0;
            sDbgSkipped = 0;
        }
    }
#endif
}
void EmitTestRow(float x, float y, float z)
{
    static const f32 kTints[kNumTextures][4] = {{0.55f, 0.55f, 0.55f, 0.80f}, {1.00f, 0.55f, 0.16f, 0.95f},
                                                {1.00f, 0.88f, 0.45f, 0.95f}, {0.70f, 0.86f, 1.00f, 0.85f},
                                                {1.00f, 0.95f, 0.70f, 0.95f}, {0.86f, 0.70f, 0.36f, 0.95f},
                                                {0.25f, 0.22f, 0.20f, 0.75f}, {0.70f, 0.72f, 0.75f, 0.90f},
                                                {0.70f, 0.80f, 1.00f, 0.80f}, {0.85f, 0.92f, 1.00f, 0.85f},
                                                {1.00f, 0.92f, 0.60f, 0.55f}, {1.00f, 0.90f, 0.70f, 0.70f}};
    for (s32 i = 0; i < kNumTextures; i++)
    {
        Quad q;
        q.mX = x + (static_cast<f32>(i) - 5.5f) * 0.55f;
        q.mY = y;
        q.mZ = z;
        q.mWidth = 0.45f;
        q.mHeight = 0.45f;
        q.mAngle = 0.0f;
        for (s32 c = 0; c < 4; c++)
        {
            q.mColour[c] = kTints[i][c];
        }
        q.mTexture = static_cast<u8>(i);
        q.mAdditive = i == 1 || i == 2 || i == 4 || i == 9 || i == 10 || i == 11;
        q.mFlat = false;
        q.mNoDepth = false;
        Emit(q);
    }
}
} // namespace PortParticles
