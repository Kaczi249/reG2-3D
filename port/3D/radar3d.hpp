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
// Drops the cached route (a new level).
void Reset();
} // namespace PortRadar3D
