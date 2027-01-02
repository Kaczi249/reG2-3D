// SAVE ANYWHERE and the fall "air rescue" (port of the idea of Grand-Theft-Auto-2-Recompiled's gta2_saveany.c, MIT,
// almost-drowned-rat, see docs-3d/PLAN-GTA2-RECOMPILED.md P1.1 and its docs/re/save_anywhere.md).
//
// Manual save slots 1..10 per profile (player\anyslotN_S.svg), written through the game's own save writer with the
// player's exact spot, power-ups and car (as an autosave), listed by PortSaves::List with the church save, the
// autosave and the retry checkpoint. The air rescue puts a player who fell out of the map (no ground under him, or
// below its level) back on the nearest standable cell or the last spot he stood still on for a second.
#pragma once

#include "types.hpp"
#include <stddef.h>

namespace PortSaveAny
{
// A level starts.
void Start();
// After each logic step.
void AfterStep();
// SAVING at AUTOSAVE or SAVE ANYWHERE, in a single-player game.
bool Enabled();
// NULL when the selected slot can be written now, else a short English reason (the pause line's help, to translate).
const wchar_t* BlockedReason();
// The manual slot the SAVE GAME line points at (1..kSlots), and its change (left: -1, right: +1).
const s32 kSlots = 10;
s32 Slot();
void CycleSlot(s32 delta);
// Turn 1214: the slot this game was loaded from or last saved into; for a game without one the first empty slot.
void PointAtOwnSlot();
// At a game's start, with the save it loads (empty: a new one).
void Start(const char_type* pSaveName);
// The line's value: "SLOT 3  EMPTY" or "SLOT 3  INDUSTRIAL 21 14:26".
void SlotText(wchar_t* pOut, size_t size);
// A save of the slot was deleted: the line's cached value is read again.
void Refresh();
// Writes the selected slot now; false if refused or if the write failed.
bool SaveSelected();
} // namespace PortSaveAny
