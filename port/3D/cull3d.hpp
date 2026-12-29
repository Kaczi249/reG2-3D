// Turn 871: frustum and occlusion culling for the 3D view.
//
// Frustum: the view is five planes through the eye — the eye's own plane facing forward, and the four screen edges.
// The sphere test is the cheap pre-test (it only ever rejects what the box test rejects too), the eight-corner box
// test the exact one. Those are the tests the world pass and the model pass already ran; this puts them in one
// place so every pass of the frame culls by the same view.
//
// Occlusion: the map's solid blocks — the bake's solid-cell grid, the one geometry of the level that is solid with
// no gaps — are greedy-meshed into boxes once per bake (world3d.cpp) and, every frame, projected into a coarse
// screen grid (kOccCols x kOccRows tiles). An occluder box marks only the tiles its projected silhouette covers
// *entirely*, with the depth of its farthest point; an occludee box is dropped only when every tile its projected
// bounding rectangle touches is marked with a nearer depth than the box's nearest point. Both sides are
// conservative: the silhouette is the convex hull of the projected corners (a convex box projects onto the convex
// hull of its corners, so a tile inside the hull is covered by the box), the farthest corner is at least as far as
// any point of the box, the nearest corner at most as near as any point. A dropped box therefore lies wholly
// behind solid geometry in front of it, and the picture does not change.
#pragma once

#include "pass3d.hpp"

namespace PortCull3D
{
struct View
{
    float mEye[3];
    float mRight[3];
    float mUp[3];
    float mFwd[3];
    float mTanX; // tan of the horizontal half field of view (tanY * aspect)
    float mTanY; // tan of the vertical half field of view
    bool mValid;
};

View MakeView(const PortPass3D::Camera& camera);
bool SameView(const View& a, const View& b);
// Stores the frame's view (PortPass3D::SetCamera calls this, so every pass sees the frame's own camera).
void SetView(const PortPass3D::Camera& camera);
const View& CurrentView();
unsigned ViewSerial();

// Sphere against the view: false only when the sphere lies wholly outside one of the five planes.
bool SphereInView(const View& v, const float centre[3], float radius);
// The box: the sphere pre-test first (three dot products, rejects what the corner test would reject too), then the
// eight corners against the planes. `radius` is the box's own bounding radius (half its diagonal).
bool BoxInView(const View& v, const float mn[3], const float mx[3], float radius);

// ---- screen-space occlusion (software occlusion culling) ------------------------------------------------
const int kOccCols = 96;
const int kOccRows = 54;
// REG2_3D_OCCLUSION=1 turns the occlusion test on (off by default: it costs more than it saves, see cull3d.cpp);
// the frustum tests always run.
bool OcclusionEnabled();
// A frame's grid: called once per view (world3d.cpp PortWorld3D::EnsureViewCull).
void OcclusionReset(const View& v);
// Adds an occluder box (world AABB). A box touching the eye plane (or behind it) is not used as an occluder.
void OcclusionAddOccluder(const float mn[3], const float mx[3]);
// True when the grid exists for the current view and REG2_3D_OCCLUSION is on.
bool OcclusionActive();
// True when the whole box is hidden behind the occluders of this view. False when any corner is behind the eye.
// `radius` is the box's own bounding radius (half its diagonal; 0 skips the centre pre-test).
bool BoxOccluded(const float mn[3], const float mx[3], float radius);
// The sphere's bounding box, same test.
bool SphereOccluded(const float centre[3], float radius);
int OccludersAdded();
} // namespace PortCull3D
