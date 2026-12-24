// reG2-3D: the per-layer values MapRenderer::Draw() sets before it renders a layer's blocks, for the bake that runs
// the blocks on its own (port/src/world3d_bake.cpp).
//
// Without them the lids took a stale gZCoordTop and every roof landed at the same height. The game's own file keeps
// nothing but the declaration of the method (Source/MapRenderer.hpp, guarded by GTA2_PORT) — see
// docs-3d/UPSTREAM-3D.md.

#include "../../Source/MapRenderer.hpp"
#include "Camera.hpp"

// The globals MapRenderer.cpp defines with DEFINE_GLOBAL (a plain variable in the static port build). They are not
// declared in a header upstream, so they are declared here.
extern Fix16_Point kZeroOnePoint;
extern u32 gZCoordTop;
extern Fix16 gScreenScaleTop;
extern Fix16 gInvDepthTop;
extern Fix16 gInvDepthBottom;
extern Fix16 gScreenScaleBottom;

void MapRenderer::PortBeginLayer(u32 zLayer)
{
    gZCoord = zLayer;
    sZCoordFp = Fix16(zLayer * 16384, 0);
    const s32 top_layer = static_cast<s32>(zLayer) + 1;
    gZCoordTop = static_cast<u32>(top_layer);
    Fix16 depth_bottom = gViewCamera->mCurPos.mZ - Fix16(zLayer) + Fix16(8);
    gInvDepthBottom = depth_bottom == kZeroOnePoint.x ? kZeroOnePoint.x : kZeroOnePoint.y / depth_bottom;
    gScreenScaleBottom = gInvDepthBottom * gViewCamera->mScreenScale.x;
    Fix16 depth_top = gViewCamera->mCurPos.mZ - Fix16(static_cast<u32>(top_layer)) + Fix16(8);
    gInvDepthTop = depth_top == kZeroOnePoint.x ? kZeroOnePoint.x : kZeroOnePoint.y / depth_top;
    gScreenScaleTop = gInvDepthTop * gViewCamera->mScreenScale.x;
}
