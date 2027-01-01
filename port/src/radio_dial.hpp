// RADIO DIAL: the rat port's gta2_radio.c (docs-3d/PLAN-GTA2-RECOMPILED.md P2.2).
//
// In a radio car, holding the NEXT STATION control past 250 ms raises the car radio: the knob (the right stick turned
// round) or the list (RADIO TUNING: LIST) runs through the stations receivable here — the level's transmitter slots in
// the game's cycle order — with the band 87.5..108.0 MHz, RADIO OFF at the band's bottom stop and MIXTAPE past its top
// (108.8, the tape in the slot). On a station the dial locks and shows its name; between them "- - -" and the radio's
// static. Letting go tunes what is locked (else the nearest). A short press of the control is still the next station.
//
// The frequencies are the port's own (the game names none; the rat port's table by station number). The change reaches
// the game as its own station change does: one request at a time, applied in the radio tick (sound_obj), so MIXTAPE,
// RADIO OFF and a car's memory stay sound_obj's / mixtape.cpp's. Single player runs in slow motion meanwhile (as the
// WEAPON WHEEL). REMEMBER RADIO STATION: getting into a radio car tunes the station heard last (MIXTAPE and RADIO OFF
// too) instead of the car's own.
#pragma once

#include "types.hpp"

namespace PortRadioDial
{
// Once per game tick, in the radio tick (sound_obj::ProcessType3_CopRadioAndMusic): in a radio car or out of it (and
// whether it was in one the tick before: REMEMBER RADIO STATION), and paused.
void Tick(bool wasInCar, bool inCar, bool paused);
// The dial's picture, drawn with the HUD (Source/Hud.cpp, after the WEAPON WHEEL).
void Draw();
// A level starts (the remembered station and the dial go) and with the game.
void Start();
void Reset();
// The frequency the port gives a station by its number (1..11), in MHz; 0 for any other.
f32 FrequencyOf(s32 station);
// The dial is up.
bool Open();
// The RADIO DIAL setting (port_radio_dial, default on).
bool Enabled();
// The NEXT STATION control is the dial's now: a radio car is driven and the game runs (the pad layer and the radio's
// key handler leave that control to the dial then: a short press is the next station, a hold the dial).
bool Taking();
// Between the stations (or while tuning): the radio's static, its own station muted (sound_obj::UpdateCarRadioAudio).
bool StaticWanted();
// A logic step while the dial is up in a single player game lasts four times as long (port/src/frame_loop.cpp).
s32 StepUs(s32 stepUs);
// REG2_3D_RADIOTEST=<step>:<cmd>[,<cmd>...] — the headless test (a hidden run boards no car); once per logic step
// (port/src/frame_loop.cpp).
void TestStep();
} // namespace PortRadioDial
