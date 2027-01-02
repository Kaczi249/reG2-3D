// reG2-3D (turn 1011): MENU STYLE NEW's shell — the one look the main menu, the options and the pause menu share: the
// dark backdrop across the screen, the header (the page's title on the left, the GTA2 logo on the right, a red rule
// under them), translucent panels, the selected row's bar and the footer's rule. The pages themselves are laid out by
// menu_modern.inl (the options and the pause menu's pages) and menu_front.inl (the main menu's pages, turn 1012).
// MENU STYLE CLASSIC draws none of it: the menus as they were (menu.cpp, pause_menu_gta2.cpp) stay in the source.
#pragma once

#include "types.hpp"

namespace PortMenuShell
{
// The shell's layout in the 640x480 canvas every menu page is laid out in.
const f32 kMargin = 24.0f;          // the content's left and right
const f32 kRight = 640.0f - kMargin;
const f32 kWideHalf = 440.0f;       // the widest content of a wide frame, from the canvas's middle
const f32 kTitleX = kMargin;        // the page title's top left (the frontend's title font)
const f32 kTitleY = 13.0f;
const f32 kLogoWidth = 84.0f;       // the header's logo: its right edge on the content's
const f32 kLogoMiddleY = 29.0f;
const f32 kHeaderRuleY = 48.0f;     // the red rule under the header
const f32 kTabsY = 20.0f;           // the pause menu's tabs, in the header (turn 1165): the labels' top
const f32 kTabsRuleY = kHeaderRuleY; // the rule under them: the header's
const f32 kContentTopTabs = 57.0f;  // the page's area under the tabs...
const f32 kContentTop = 57.0f;      // ...or under the title where there are no tabs
const f32 kCloseWidth = 46.0f;      // the header's closing button, its right edge on the content's
const f32 kContentBottom = 430.0f;
const f32 kFooterRuleY = 438.0f;    // the faint rule over the footer's hints
const f32 kFooterTextY = 452.0f;    // the hints' last line (as the pause menu's footer)

// The shell's colours (0xRRGGBB).
const u32 kRed = 0xB72323;
const u32 kDarkRed = 0x7A1A1A;
const u32 kPanel = 0x000000;
const u32 kLine = 0xFFFFFF;

// MENU STYLE is NEW (PortSettings::MenuStyleNew; never without SDL), or the game runs in a headset.
bool Active();

// Where the canvas is on the screen (a canvas unit is scale pixels, its top left at left, top) and the box it may
// bleed into, in canvas units: the whole screen in game, the frontend's frame (wider than 640 on a wide screen).
// reG2-3D (turn 1012): with wide the content (header, panels, rows, footer) spreads over a frame wider than the canvas
// instead of staying on the canvas's 640 (the main menu and its options: no bars beside the page).
void SetFrame(f32 scale, f32 left, f32 top, f32 frameLeft, f32 frameTop, f32 frameRight, f32 frameBottom, bool wide = false);
f32 FrameLeft();
f32 FrameRight();
// The content's left and right ends: kMargin and kRight, or with a wide frame its margins (up to kWideHalf either side
// of the canvas's middle).
f32 Left();
f32 Right();

// A flat rectangle in canvas units, alpha 0..1. Its edges fall on whole pixels, and lines given as thick are as thick
// (port_SnapRect); with atEnd a line hangs on its bottom or right edge.
void Fill(f32 left, f32 top, f32 right, f32 bottom, u32 rgb, f32 alpha = 1.0f, bool atEnd = false);
// A red line across the page, its top at y: every one of them is kRuleThick (turn 1219).
const f32 kRuleThick = 1.5f;
void Rule(f32 left, f32 right, f32 y, u32 rgb);
// The same with the alpha running from alphaStart (left, or top if vertical) to alphaEnd.
void Fade(f32 left, f32 top, f32 right, f32 bottom, u32 rgb, f32 alphaStart, f32 alphaEnd, bool vertical);

// The backdrop over the whole frame: near black with the pause menu's own art, darkened.
void Backdrop();
// The header's logo, left of the closing button, and red rule (the title is the caller's: its font needs the frontend's style); with band, a dark
// band behind the header first (the main menu's pages, whose photo reaches up there).
void Header(bool logo, bool band);
// The closing button at the header's right end, lit under the pointer; whether a canvas point is on it.
void Close(bool lit);
bool CloseAt(f32 x, f32 y);
// The button back at the header's left end (the headset's pages), as large.
void BackButton(bool lit);
bool BackAt(f32 x, f32 y);
// What is drawn next only shows between two heights in canvas units, until Unclip.
void Clip(f32 top, f32 bottom);
void Unclip();
// The faint rule of the footer.
void FooterRule();
// A translucent panel with a hairline edge.
void Panel(f32 left, f32 top, f32 right, f32 bottom);
// The selected row: a bar with a red accent on its left; focused false for the row of a list that does not have the
// input (the options' category while its settings do).
void SelectedRow(f32 left, f32 top, f32 right, f32 bottom, bool focused);
// A scroll bar's track and thumb on the panel's right edge: the list's first visible fraction and the visible share.
void ScrollBar(f32 x, f32 top, f32 bottom, f32 start, f32 share);
// A value's arrow: a triangle size wide and high around a point, pointing left or right.
void Arrow(f32 centreX, f32 centreY, f32 size, bool left, u32 rgb);
// The GTA2 logo at its own shape, width canvas units wide, centred on a point.
void Logo(f32 centreX, f32 centreY, f32 width);
} // namespace PortMenuShell
