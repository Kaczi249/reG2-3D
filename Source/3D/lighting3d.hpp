// reG2-3D: the lighting mode, one switch for both views.
//
// MODERN is the lighting the two views share through PortScene's core (port/renderer/scene_shader.cpp): the level's
// ambient as a surface sees it, the sun (or the moon) with its directional shape and its shadow map, the lamps, the
// specular of paint, glass and water, and the water shader. CLASSIC is the original's light: the tile art times the
// level's ambient plus the lamps, flat — no sun, no shadows, no water. The top-down view is the reference for what
// the map looks like; MODERN adds the sun on top of it and is the mode the 3D view is tuned against
// (tools/audit_colour.py holds a flat lit face at 1.00 of the top-down view's brightness).
#pragma once

namespace PortLighting
{
// True in MODERN. REG2_3D_LIGHTING=classic|modern overrides the default (MODERN) for a run; the menu's SHADERS
// option changes the mode while the game runs through SetModern.
bool Modern();
void SetModern(bool modern);

// For a menu row or the log: "modern" or "classic".
const char* ModeName();
} // namespace PortLighting
