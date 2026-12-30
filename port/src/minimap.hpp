// MINIMAP: a small map of the streets around the player in the HUD's bottom left corner, in a skin of MINIMAP STYLE
// (port/docs/minimap), built from the level's blocks and lid tiles, so any level has one. On it the church, the garages,
// the cranes and the train stations, the gangs' phones while off a job, the job's targets above or below the player, the
// peds and gangs out to get the player and the law, and each gang's icon on the frame toward its information phone; the
// map drawn in the level's colours, on an old monitor in the scanner. The pause menu's MAP (M) shows the whole city.
#pragma once

#include "types.hpp"

class Hud_Arrow;

namespace PortMinimap
{
// A level has loaded: nothing of the last one's stays, its map is built.
void Reset();
// reG2-3D (turn 778): the MAP picture from the level as the 3D view draws it (PortWorld3D's captured triangles seen
// straight from above: lids, slopes, diagonal and partial blocks and the bake's fills, the highest face at each
// texel and a cut-out tile's see-through texels showing the face under it). Called after each world bake; false (the
// lid map stays) when nothing was captured.
bool BuildWorldMap();

// With the HUD, under the briefs and the pause menu.
void Draw();
// reG2-3D (PLAN-VR): the same in that screen rectangle (left, top, right, bottom), whatever MINIMAP says.
void DrawIn(const f32* pRect);
// reG2-3D (turn 843): the brief (the dialog at the bottom of the HUD) takes the layout's bottom band — its face spans
// y 412..474 and its text lines climb from y 480 by the brief font's line spacing. Eased in and out over a fraction of
// a second, 480 while no brief shows (the layout's bottom edge): the radar and the sprint bar keep their bottom just
// above it, so the dialog no longer covers them.
f32 BriefBandTop();
// The minimap drawn this frame with MINIMAP ONLY: the game's arrows are not.
bool HidesArrows();
// Each logic step after the game's arrows: the places explored, the waypoint reached, the pins, and the arrow by the
// player toward the MAP's waypoint, shown with the game's arrows (MINIMAP ONLY off, or without the minimap).
void Update();
void DrawWaypointArrow();
Hud_Arrow* WaypointArrow();

// The pause menu's MAP: the whole city, opened fitted to the land. Moved while the arrows, WASD, the left stick or the
// d-pad are held or the mouse drags it, zoomed by the wheel and the right stick; ZoomCityMap by steps (in above 0),
// CentreCityMap back on the player; a click (not a drag) sets the waypoint, moves it, or clears it on it.
void OpenCityMap();
// reG2-3D (docs-3d/UPSTREAM-3D.md): held keys and sticks move or zoom the MAP only while the pause menu's map page has
// the input (the mouse and touch always do).
void SetCityMapKeys(bool enabled);
void CentreCityMap();
void ZoomCityMap(s32 steps);
// The waypoint at the MAP's middle, moved there, or cleared if it is there; both maps show it until the player reaches it.
void ToggleCityWaypoint();
// By touch: the MAP dragged by dx, dy screen pixels, or zoomed by a factor (in above 1) keeping the place at x, y there.
void PanCityMap(f32 dx, f32 dy);
void PinchCityMap(f32 factor, f32 x, f32 y);
// Where the MAP or the minimap was last drawn (left, top, right, bottom); false if the minimap was not, the last frame.
void CityMapRect(f32* pRect);
bool MinimapRect(f32* pRect);
// The map in that screen rectangle with icons at the HUD scale ui, and the input; then DrawCityMarkers draws the
// districts' names, the pins, phones, targets, waypoint and player over it (in the game's style), and the buttons zoom
// in, zoom out and back to the player (pButtons: their row's left, top, right, bottom, for touch). True when the right
// button asks to go back.
bool DrawCityBase(f32 left, f32 top, f32 right, f32 bottom, f32 ui, const f32* pButtons);
// reG2-3D (docs-3d/UPSTREAM-3D.md): pass clicks outside the map viewport to the pause-tab bar.
bool TakeCityOutsideClick(f32* pX, f32* pY);
// reG2-3D (docs-3d/UPSTREAM-3D.md): a screen rectangle over the MAP that takes no map input (the pause legend panel);
// empty (right <= left) for none.
void SetCityMapPanel(f32 left, f32 top, f32 right, f32 bottom);
void DrawCityMarkers();
// The MAP's key, what the level has: entry i's name in English (a gang's in the game's language), NULL past the last,
// and its icon centred at (x, y). Built as the MAP opens.
const wchar_t* LegendName(s32 i);
void DrawLegendIcon(s32 i, f32 x, f32 y, f32 ui);
// A black panel beside the map, for the page's texts.
void DrawShade(f32 left, f32 top, f32 right, f32 bottom);
// reG2-3D (docs-3d/UPSTREAM-3D.md): a translucent dark panel over the MAP (0 none, 1 black), the legend's backdrop.
void DrawShadeAlpha(f32 left, f32 top, f32 right, f32 bottom, f32 alpha);
// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
// One of the game's own sprites, drawn the way the HUD draws them (DrawFigure) with its larger side given in HUD
// pixels: the 3D view uses it for the picture of the car under the crosshair.
void DrawHudSprite(s32 type, s16 sprite, s32 paletteType, s16 remap, f32 x, f32 y, f32 width, f32 alpha);
} // namespace PortMinimap
