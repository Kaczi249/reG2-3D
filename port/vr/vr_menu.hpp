// reG2-3D, PLAN-VR: the menu of the headset. The hand points at the menus with a beam, the main menu's too, and its
// trigger clicks (Point). In the game the pause opens on a page of its own, large tiles in the frozen street, with the
// headset's settings and its controls on two more pages; the pause menu's own pages open from there and B comes back to it.
#pragma once

#include "menu.hpp"
#include "xr_session.hpp"

namespace PortVRMenu
{
#if defined(REG2_VR)
// Once a frame, in every menu: the beam, and what it does as the mouse.
void Point(const PortVR::Rig& rig);
// The beam is on the menu now.
bool Pointing();

// The pause has opened (pause_menu.cpp): in the headset the home page shows.
void Open();
// One of this file's pages has the pause menu, not the pause menu's own.
bool Shown();
// Back from one of the pause menu's own pages to the home page. False without a headset.
bool ComeHome();
// The keys, and the page with the pointer on it. Both in the frontend's style; the canvas is the pause menu's.
PortMenu::Result Key(PortMenu::Input input);
PortMenu::Result Draw(f32 scale, f32 left, f32 top);
// After it, in the game's own style: how the game stands, on the home page (PortHudSa::DrawStatus).
void DrawStatus();
#else
inline bool Pointing() { return false; }
inline void Open() {}
inline bool Shown() { return false; }
inline bool ComeHome() { return false; }
inline PortMenu::Result Key(PortMenu::Input) { return PortMenu::kNothing; }
inline PortMenu::Result Draw(f32, f32, f32) { return PortMenu::kNothing; }
inline void DrawStatus() {}
#endif
} // namespace PortVRMenu
