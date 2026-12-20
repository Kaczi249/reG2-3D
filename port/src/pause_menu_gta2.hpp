#pragma once

#include "types.hpp"

namespace PortPauseMenuGta2
{
void DrawFullscreenBackdrop(f32 scale, f32 left, f32 top);
void DrawPageHeader(f32 scale, f32 left, f32 top, f32 panelLeft, f32 panelTop, f32 panelRight, f32 titleX,
                    const wchar_t* title);
void DrawSelectedRow(f32 scale, f32 left, f32 top, f32 x, f32 y, f32 width, f32 height);
void DrawMainDetails(f32 scale, f32 left, f32 top, f32 panelRight, f32 y, const wchar_t* selection,
                     const wchar_t* line1, const wchar_t* line2);
void DrawPauseTabs(f32 scale, f32 left, f32 top, s32 selected);
s32 PauseTabAt(f32 scale, f32 left, f32 x, f32 y);
bool SelectPauseTabAt(f32 scale, f32 left, f32 top, f32 x, f32 y);
} // namespace PortPauseMenuGta2
