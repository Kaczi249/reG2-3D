// MIXTAPE: the player's own music as a radio station (port of the idea of Grand-Theft-Auto-2-Recompiled's
// gta2_mixtape.c and its media library, MIT, almost-drowned-rat, see docs-3d/PLAN-GTA2-RECOMPILED.md P2.2).
//
// Every folder under the game folder's media/ that holds music is one album (MP3, FLAC, WAV, Ogg Vorbis; a .m3u
// in the folder lists its order). MIXTAPE sits in the car radio's cycle after the last station: the station change
// past the last one (or before the first) turns it on, a change requested while it plays leaves it, and a car that
// left it on remembers it as it remembers a station. The game's station keeps running muted meanwhile, so its play
// head and the car's memory stay right.
//
// Like the game's own stations it plays on while nobody listens: leaving the car keeps the song and its position
// with the game tick; coming back skips the game time since then, so the song is somewhere later (maybe in another
// song). The pause keeps the song playing silently. Its sound is mixed by the port's own mixer (miles.cpp).
#pragma once

#include "types.hpp"

class sound_obj;

namespace PortMixtape
{
// A station change requested by the player (the radio controls), as against the game's automatic seek.
void OnStationKey();
// In the radio tick, where the game would apply the requested station change (sound_obj::SelectBestRadioEmitter):
// true when MIXTAPE took it (the game's seek has run or its station stays muted); false runs the game's own.
bool StationChange(sound_obj* p);
// The radio tick, once a tick (in a radio car and out of it): `slot` the game's station slot (0..4, 101 the
// police scanner), paused, and the CD volume the radio plays at (0..127).
void Tick(bool inRadioCar, s32 slot, bool paused, u8 cdVol);
// Getting into a radio car: MIXTAPE (or RADIO OFF) back on if that car remembered it (Car::mEmitterStatus,
// kCarStation / kCarOff).
void EnterCar(void* pCar);
// A level starts: the play head and the station reset (the library stays).
void Start();
// With the game (PortEffects::EndGame): the decoder and the library go.
void Reset();
// True while MIXTAPE is the tuned station (the game's own station is muted).
bool On();
// RADIO OFF (port_radio_off, default on): the radio's off position after MIXTAPE — the game's station muted, no
// music. Only one of On() and Off() is ever true.
bool Off();
bool OffAllowed();
void SetOff(bool on);
bool SetOffAllowed(bool on);
// True when media/ holds music: without it MIXTAPE is not in the cycle.
bool Available();
// The mixer's share: floats stereo at 44.1 kHz added to the mix (port/compat/src/miles.cpp's AudioCallback).
void Mix(float* pOut, s32 frames);
// The name for the pause menu's RADIO line and its banner (the song playing, or "MIXTAPE"), in capitals: the menus'
// fonts have no lower case. AlbumName too.
const wchar_t* Label();
// The library and the playlist (for the options and the tests): album count and names, the source (-1 all albums,
// 0.. an album) and the order, kept in the registry (port_mixtape_source, port_mixtape_shuffle).
s32 AlbumCount();
const wchar_t* AlbumName(s32 index);
s32 Source();
void SetSource(s32 source);
bool Shuffle();
void SetShuffle(bool on);
// Builds the playlist again after a source or order change.
void Reload();
// The headless tests (REG2_3D_MIXTAPETEST, REG2_3D_RADIOTEST): a hidden run boards no radio car, so the radio is
// taken as one (mixtape's Tick plays the in-car part).
void PretendRadioCar(bool on);
// REG2_3D_MIXTAPETEST=<step>:on|off|next|prev|label|tracks — the headless test: a hidden run never boards a radio
// car, so the harness plays the radio tick's part for the player (sTestForce) and every 60 steps from <step> on
// does what `what` names. Called once per logic step (port/src/frame_loop.cpp).
void TestStep();
// Car::mEmitterStatus: MIXTAPE's and RADIO OFF's marks (no station number).
const s32 kCarStation = 0xFA;
const s32 kCarOff = 0xFB;
} // namespace PortMixtape
