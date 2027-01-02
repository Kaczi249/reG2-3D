#pragma once

#include "types.hpp"

namespace PortPauseMenuGta2
{
void DrawFullscreenBackdrop(f32 scale, f32 left, f32 top);
void DrawSelectedRow(f32 scale, f32 left, f32 top, f32 x, f32 y, f32 width, f32 height);

// reG2-3D (docs-3d/UPSTREAM-3D.md): the pause menu's MAP page. The whole page (the city map, its buttons, the legend
// behind its own button, the header, tabs and hints) belongs to the pause menu's presentation layer.
enum MapKeyResult
{
    kMapKeyNone,
    kMapKeyAction, // the map did the key's action itself
    kMapKeyBack,   // Escape, B or M: the caller leaves the map page
};

// reG2-3D (turn 1011): the map page's place under the shell's tab row (PortMenuShell::SetFrame first), and the logo's and
// the backdrop's pixels with their picture slots for the shell.
void SetMapLayout();
bool LogoPicture(const u32** ppPixels, s32* pWidth, s32* pHeight, s32* pSlot);
bool BackdropPicture(const u32** ppPixels, s32* pWidth, s32* pHeight, s32* pSlot);

// The pause menu opened: the legend starts closed.
void ResetMapPage();
bool MapLegendOpen();
void ToggleMapLegend();
// In the game's style: the map, its zoom/centre buttons and, with the legend open, its panel and icons. True when the
// right mouse button asks to go back.
bool DrawMapBase(f32 scale, f32 left, f32 top);
// In the frontend's style: the legend's labels and the LEGEND button.
void DrawMapText(f32 scale, f32 left, f32 top);
// True when the canvas point is over the LEGEND button in the row under the map.
bool LegendButtonAt(f32 canvasX, f32 canvasY);
// A key while the map page has the input (a DIK code).
MapKeyResult HandleMapKey(s32 dik);
} // namespace PortPauseMenuGta2
