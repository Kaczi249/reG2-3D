// The 3D view's radar: the minimap turned so its top faces where the character looks, and a GPS route along the
// level's roads (RouteFinder's RGEN junctions) to the mission arrow's target (or the MAP's waypoint).
#pragma once

namespace PortMinimap
{
struct View;
}

namespace PortRadar3D
{
// The minimap's screen rotation in radians: 0 in the 2D view (north up), the 3D view's camera yaw + pi in the 3D
// view (the direction the character faces at the top).
float RadarRotation();
// Draws the GPS route on the minimap view v, clipped to its hole. Called from PortMinimap::Draw.
void DrawRoute(const PortMinimap::View& v);
// The picture for the navigation tube in a car (models.frag.glsl, CrtStreets): the cells round (x, y), each at its place
// modulo kNavSize: road, house, water, and how near the way to the target is. The target is the MAP's waypoint, else the mission's.
// Null without a level's map.
constexpr int kNavSize = 64;
struct Nav
{
    const unsigned char* mPixels = nullptr;
    unsigned int mVersion = 0;
    bool mHasTarget = false;
    float mTarget[2] = {};
};
Nav Navigation(float x, float y);
// The MAP's waypoint put at a place (the test API).
void SetWaypoint(float x, float y);
// Drops the cached route (a new level).
void Reset();
} // namespace PortRadar3D
