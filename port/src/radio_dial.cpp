// RADIO DIAL: the rat port's gta2_radio.c (port/src/radio_dial.hpp).
#include "radio_dial.hpp"

#if defined(GTA2_PORT)

#include "Camera.hpp"
#include "Car.hpp"
#include "Frontend.hpp"
#include "Game.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "enums.hpp"
#include "mixtape.hpp"
#include "pause_menu.hpp"
#include "registry.hpp"
#include "root_sound.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "sound_obj.hpp"
#include "weapon_wheel.hpp"
#include "winmain.hpp"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
unsigned port_RegistryGeneration(); // port/compat/src/registry.cpp
#endif

// compat/src/pad.cpp: the NEXT STATION control's state, the sticks and the arrow keys' edges, and the port's own
// interface triangles (slot -1: no texture, colours r|g<<8|b<<16|a<<24).
bool port_RadioHeld();
void port_RadioStick(float* pRightX, float* pRightY, float* pLeftY);
int port_RadioStep();
void port_DrawMinimap(s32 slot, s32 width, s32 height, const u32* pRgba, u32 version, const f32* pXyuv, const u32* pColours,
                      s32 count);

namespace PortRadioDial
{
namespace
{
// As the rat port's gta2_radio.c: the band, the tape past its top and OFF at its bottom stop.
const f32 kFreqLo = 87.5f;
const f32 kFreqHi = 108.0f;
const f32 kFreqTape = 108.8f; // past the band: the tape (MIXTAPE)
const f32 kFreqOff = 86.6f;   // the knob turned down to its stop: RADIO OFF
const f32 kLock = 0.3f;       // MHz either side of a station: locked on it
const f32 kMhzTurn = 12.0f;   // one turn of the stick
const f32 kTau = 6.2831853f;
const u32 kHoldMs = 250;      // a shorter press is the next station
const u32 kRepeatMs = 260;    // a stick held: the list steps again after this long
const u32 kSlow = 4;          // the slow motion: a logic step lasts four times as long
const s32 kMaxTries = 8;      // the tuning's requests before it is given up
// The port's frequencies by station number (1..11), as the rat port's k_freq.
const f32 kFreq[12] = {0.0f, 98.1f, 96.3f, 93.1f, 88.3f, 102.5f, 91.5f, 94.7f, 106.9f, 100.3f, 89.9f, 104.7f};
// REG2_3D_RADIODBG=1: the stations, the dial opening, each lock and tune request.
const bool sDbg = getenv("REG2_3D_RADIODBG") != NULL;

enum Kind
{
    kOff,
    kStation,
    kMix,
};

// One station of the dial: the level's transmitter slot, MIXTAPE or RADIO OFF.
struct Entry
{
    Kind mKind;
    s32 mSlot;
    s32 mStation;
    f32 mFreq;
};

Entry sList[8];
s32 sN;
bool sOpen;        // the dial is up
f32 sFreq;         // the knob's frequency
s32 sLock;         // the entry locked on, -1 between the stations
bool sHaveAngle;
f32 sLastAngle;
bool sHeldWas;
u32 sHeldSince;
s32 sRepeatDir;
u32 sRepeatAt;
// The tune to the entry the dial locked: a request per radio tick until the game is there.
bool sSwitching;
s32 sTarget;
s32 sDir; // 1 next, 2 previous
s32 sTries;
// The station heard last: 1..11 its number, 100 MIXTAPE, 200 RADIO OFF, 0 none (REMEMBER RADIO STATION).
s32 sRemember;
s32 sStyle; // 0 KNOB, 1 LIST
bool sEnabled;
bool sRememberOn;
// REG2_3D_RADIOTEST: the headless test (a hidden run never boards a radio car): the dial is taken as usable and the
// harness plays the radio tick's in-car change for it.
bool sTest;
s32 sPretendSlot; // the headless test's pretend radio car: its station slot (on foot the game's tick resets it)

void ReadOptions()
{
#if defined(GTA2_PORT_SDL)
    // Turn 1215: asked several times a frame; from the registry again only once it changed.
    static unsigned sReadAt;
    if (sReadAt == port_RegistryGeneration() + 1)
    {
        return;
    }
#endif
    sEnabled = gRegistry.Get_Screen_Setting("port_radio_dial", 1) != 0;
    sStyle = gRegistry.Get_Screen_Setting("port_radio_style", 0);
    sRememberOn = gRegistry.Get_Screen_Setting("port_radio_remember", 0) != 0;
#if defined(GTA2_PORT_SDL)
    sReadAt = port_RegistryGeneration() + 1; // after the reads: a value not there yet is written by them
#endif
}

Player* Local()
{
    return gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
}

// A car that has the game's radio: not the police and service vehicles, not the trains, not a wreck.
bool InRadioCar(Player* p)
{
    if (!p || !p->mPlayerPed)
    {
        return false;
    }
    Car* pCar = p->GetPlayerCar();
    if (!pCar || pCar->IsMaxDamage())
    {
        return false;
    }
    return !gSound_obj.IsPoliceOrServiceVehicle(pCar) && !gSound_obj.IsTrainOrBoxcar(pCar);
}

bool Usable(Player* p)
{
    if (!p || !p->mPlayerPed || !p->GetInUse() || p->mDisableAllControls || p->mWastedOrBusted || p->mShowQuitMessage)
    {
        return false;
    }
    if (gGame_0x40->IsPaused() || PortPauseMenu::IsOpen())
    {
        return false;
    }
    return InRadioCar(p);
}

f32 TopFreq()
{
    return PortMixtape::Available() ? kFreqTape + 0.4f : kFreqHi;
}

f32 BottomFreq()
{
    return PortMixtape::OffAllowed() ? kFreqOff - 0.4f : kFreqLo;
}

// The stations receivable here, in the game's cycle order (the slot order), RADIO OFF first and MIXTAPE last.
void Collect()
{
    sN = 0;
    if (PortMixtape::OffAllowed())
    {
        sList[sN].mKind = kOff;
        sList[sN].mSlot = -1;
        sList[sN].mStation = 0;
        sList[sN].mFreq = kFreqOff;
        sN++;
    }
    for (s32 k = 0; k < 5 && sN < 7; k++)
    {
        const s32 station = gSound_obj.RadioSlotStation(k);
        if (station > 0 && station < 12 && gSound_obj.RadioSlotSignal(k) > 65)
        {
            sList[sN].mKind = kStation;
            sList[sN].mSlot = k;
            sList[sN].mStation = station;
            sList[sN].mFreq = kFreq[station];
            sN++;
        }
    }
    if (PortMixtape::Available() && sN < 8)
    {
        sList[sN].mKind = kMix;
        sList[sN].mSlot = -1;
        sList[sN].mStation = 0;
        sList[sN].mFreq = kFreqTape;
        sN++;
    }
}

s32 IndexOfKind(Kind kind)
{
    for (s32 i = 0; i < sN; i++)
    {
        if (sList[i].mKind == kind)
        {
            return i;
        }
    }
    return -1;
}

// The entry that plays now.
s32 CurrentIndex()
{
    if (PortMixtape::Off())
    {
        return IndexOfKind(kOff);
    }
    if (PortMixtape::On())
    {
        return IndexOfKind(kMix);
    }
    const s32 slot = gSound_obj.MixtapeSlot();
    for (s32 i = 0; i < sN; i++)
    {
        if (sList[i].mKind == kStation && sList[i].mSlot == slot)
        {
            return i;
        }
    }
    return -1;
}

void FindLock()
{
    sLock = -1;
    for (s32 i = 0; i < sN; i++)
    {
        const f32 d = fabsf(sFreq - sList[i].mFreq);
        if (sList[i].mKind == kMix ? sFreq >= kFreqTape - kLock : sList[i].mKind == kOff ? sFreq <= kFreqOff + kLock : d < kLock)
        {
            sLock = i;
        }
    }
}

s32 Nearest()
{
    s32 best = -1;
    f32 bd = 1e9f;
    for (s32 i = 0; i < sN; i++)
    {
        const f32 d = fabsf(sFreq - sList[i].mFreq);
        if (d < bd)
        {
            bd = d;
            best = i;
        }
    }
    return best;
}

// The knob's arrow keys: the station before / after the frequency (the nearest one in that direction).
void StepKnob(s32 dir)
{
    s32 best = -1;
    for (s32 i = 0; i < sN; i++)
    {
        const bool hit = dir > 0 ? sList[i].mFreq > sFreq + 0.05f && (best < 0 || sList[i].mFreq < sList[best].mFreq)
                                 : sList[i].mFreq < sFreq - 0.05f && (best < 0 || sList[i].mFreq > sList[best].mFreq);
        if (hit)
        {
            best = i;
        }
    }
    if (best >= 0)
    {
        sFreq = sList[best].mFreq;
    }
}

// LIST: the entry after / before the locked one (or the nearest).
void StepList(s32 dir)
{
    const s32 cur = sLock >= 0 ? sLock : Nearest();
    if (cur >= 0)
    {
        sFreq = sList[((cur + dir) % sN + sN) % sN].mFreq;
    }
}

// The arrow keys' and the stick's steps, however many came in one step of the game.
void StepBy(s32 steps)
{
    if (sStyle == 1)
    {
        StepList(steps);
        return;
    }
    for (s32 n = SDL_abs(steps); n > 0; n--)
    {
        StepKnob(steps);
    }
}

// One step of the game's station change (sound_obj's request; the radio tick applies it).
void Request(s32 dir)
{
    gSound_obj.RequestRadioChange(static_cast<char_type>(dir));
    PortMixtape::OnStationKey();
}

void StartSwitch(s32 target, const char *pWhy)
{
    if (target < 0 || target >= sN)
    {
        return;
    }
    const s32 cur = CurrentIndex();
    if (cur == target)
    {
        return;
    }
    if (sList[target].mKind == kOff)
    {
        // OFF at once: no stepping through the stations.
        sSwitching = false;
        PortMixtape::SetOff(true);
        if (sDbg)
        {
            fprintf(stderr, "[radio] RADIO OFF (%s)\n", pWhy);
        }
        return;
    }
    // From RADIO OFF the request itself turns the radio back on: the first station that way (the last one going
    // backwards, MIXTAPE before OFF), sound_obj / mixtape.cpp's OFF branch.
    const s32 now = CurrentIndex();
    if (now < 0 || sN < 2)
    {
        return;
    }
    const s32 fwd = (target - now + sN) % sN;
    sDir = fwd <= sN - fwd ? 1 : 2;
    sTarget = target;
    sTries = 0;
    sSwitching = true;
    if (sDbg)
    {
        const Entry& e = sList[target];
        fprintf(stderr, "[radio] tune to %s (slot %d, freq %.1f) from %d, dir %s (%s)\n",
                e.mKind == kMix ? "MIXTAPE" : e.mKind == kOff ? "OFF" : "station", e.mSlot, static_cast<double>(e.mFreq), now,
                sDir == 1 ? "next" : "previous", pWhy);
    }
}

void Walk(bool usable)
{
    if (!sSwitching)
    {
        return;
    }
    if (!usable)
    {
        sSwitching = false;
        return;
    }
    const s32 now = CurrentIndex();
    if (now == sTarget)
    {
        sSwitching = false;
        gSound_obj.RadioMuteTimer() = 0; // no static after the change: the station at once
        if (sDbg)
        {
            fprintf(stderr, "[radio] tuned after %d step(s)\n", sTries);
        }
        return;
    }
    if (gSound_obj.MixtapeMode() == 0)
    {
        if (++sTries > kMaxTries)
        {
            sSwitching = false;
            if (sDbg)
            {
                fprintf(stderr, "[radio] tuning given up (now %d, wanted %d)\n", now, sTarget);
            }
        }
        else
        {
            Request(sDir);
        }
    }
}

// ---- drawing ------------------------------------------------------------------------------------------------------
// One quad from (x0, y0) to (x1, y1) in screen pixels, blended.
void Quad(f32 x0, f32 y0, f32 x1, f32 y1, u32 rgba)
{
    const f32 xyuv[24] = {x0, y0, 0, 0, x1, y0, 0, 0, x1, y1, 0, 0, x0, y0, 0, 0, x1, y1, 0, 0, x0, y1, 0, 0};
    const u32 colours[6] = {rgba, rgba, rgba, rgba, rgba, rgba};
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, 6);
}

f32 Text(f32 x, f32 y, const wchar_t* pText, f32 scale, s16 font)
{
    if (!pText || !*pText)
    {
        return 0.0f;
    }
    const f32 ui = gViewCamera->mUiScale.ToFloat() * scale;
    DrawString(pText, Fix16(x), Fix16(y), static_cast<u16>(font), Fix16(ui), palette_types_enum::sprites_2, 0, 0, 0);
    return static_cast<f32>(Frontend::GetMaxTextWidth(const_cast<wchar_t*>(pText), static_cast<u16>(font))) * ui;
}

f32 TextWidth(const wchar_t* pText, f32 scale, s16 font)
{
    return static_cast<f32>(Frontend::GetMaxTextWidth(const_cast<wchar_t*>(pText), static_cast<u16>(font))) *
           gViewCamera->mUiScale.ToFloat() * scale;
}

// A frequency the way a radio shows it: 98.1
void FreqText(f32 freq, wchar_t* pOut)
{
    const s32 tenths = static_cast<s32>(freq * 10.0f + 0.5f);
    swprintf(pOut, L"%d.%d", tenths / 10, tenths % 10);
}
} // namespace

// REMEMBER RADIO STATION: got into a radio car — the station heard last (MIXTAPE and RADIO OFF too), not the car's
// own memory (the car's is MIXTAPE / RADIO OFF only); and what plays now is remembered for the next car.
void Remember(bool usableRadio, bool wasInCar, bool inCar)
{
    if (!usableRadio)
    {
        return;
    }
    if (inCar && !wasInCar && sRememberOn && sRemember != 0)
    {
        Collect();
        s32 want = -1;
        for (s32 i = 0; i < sN; i++)
        {
            const bool hit = sRemember == 200 ? sList[i].mKind == kOff
                             : sRemember == 100 ? sList[i].mKind == kMix
                                                : sList[i].mKind == kStation && sList[i].mStation == sRemember;
            if (hit)
            {
                want = i;
            }
        }
        if (want >= 0)
        {
            StartSwitch(want, "remember");
        }
    }
    if (!sSwitching)
    {
        sRemember = PortMixtape::Off() ? 200
                    : PortMixtape::On() ? 100
                                        : gSound_obj.MixtapeSlot() < 5 ? gSound_obj.RadioSlotStation(gSound_obj.MixtapeSlot())
                                                                        : sRemember;
    }
}

// REG2_3D_RADIOTEST=<step>:<cmd>[,<cmd>...] — the headless test: a hidden run never boards a radio car, so the dial is
// taken as usable (sTest) and the commands run one every 12 steps from <step> on. It also plays the radio tick's
// in-car change (StationChange / SelectBestRadioEmitter) for the requests the dial makes.
//   open      the dial up on the station playing now       next, prev   one step (KNOB: the station before / after,
//                                                                        LIST: the row above / below)
//   release   letting go: what is locked, else the nearest state        open, frequency, lock, what plays
//   knob, list  the tuning style
void TestStep()
{
    static const char* pSpec = getenv("REG2_3D_RADIOTEST");
    if (!pSpec || !*pSpec)
    {
        return;
    }
    sTest = true;
    PortMixtape::PretendRadioCar(true);
    gSound_obj.MixtapeSlot() = static_cast<u8>(sPretendSlot);
    if (gSound_obj.MixtapeMode() != 0)
    {
        PortMixtape::OnStationKey(); // the key the request stands for: on foot the radio tick cleared it
        if (!PortMixtape::StationChange(&gSound_obj))
        {
            gSound_obj.SelectBestRadioEmitter();
        }
    }
    if (gSound_obj.MixtapeSlot() < 5)
    {
        sPretendSlot = gSound_obj.MixtapeSlot();
    }
    static s32 sStep;
    const s32 step = sStep++;
    int at = 0;
    if (sscanf(pSpec, "%d", &at) != 1 || step < at || (step - at) % 12 != 0)
    {
        return;
    }
    static char sCmd[256];
    static bool sParsed;
    if (!sParsed)
    {
        sParsed = true;
        const char* pColon = strchr(pSpec, ':');
        snprintf(sCmd, sizeof(sCmd), "%s", pColon ? pColon + 1 : "");
    }
    static s32 sIndex;
    if (sIndex >= static_cast<s32>(strlen(sCmd)))
    {
        return;
    }
    char cmd[16];
    s32 len = 0;
    while (sIndex < static_cast<s32>(strlen(sCmd)) && sCmd[sIndex] != ',' && len < 15)
    {
        cmd[len++] = sCmd[sIndex++];
    }
    cmd[len] = 0;
    if (sCmd[sIndex] == ',')
    {
        sIndex++;
    }
    const s32 cur = CurrentIndex();
    if (strcmp(cmd, "open") == 0)
    {
        ReadOptions();
        Collect();
        sOpen = sN > 0;
        sSwitching = false;
        sLock = -1;
        const s32 now = CurrentIndex();
        sFreq = now >= 0 ? sList[now].mFreq : (sN > 0 ? sList[0].mFreq : kFreqLo);
        FindLock();
        fprintf(stderr, "[radio] test open: %d station(s), freq %.1f, lock %d\n", sN, static_cast<double>(sFreq), sLock);
        for (s32 i = 0; i < sN; i++)
        {
            fprintf(stderr, "[radio]   %d: %s slot %d station %d, %.1f MHz\n", i,
                    sList[i].mKind == kOff ? "RADIO OFF" : sList[i].mKind == kMix ? "MIXTAPE" : "station", sList[i].mSlot,
                    sList[i].mStation, static_cast<double>(sList[i].mFreq));
        }
    }
    else if (strcmp(cmd, "next") == 0 || strcmp(cmd, "prev") == 0)
    {
        const s32 dir = cmd[0] == 'n' ? 1 : -1;
        const s32 was = sLock;
        if (sStyle == 1)
        {
            StepList(dir);
        }
        else
        {
            StepKnob(dir);
        }
        FindLock();
        fprintf(stderr, "[radio] test %s: freq %.1f, lock %d (was %d, style %s)\n", cmd, static_cast<double>(sFreq), sLock, was,
                sStyle == 1 ? "LIST" : "KNOB");
        if (sLock >= 0 && sLock != was)
        {
            StartSwitch(sLock, "test");
        }
    }
    else if (strcmp(cmd, "release") == 0)
    {
        const s32 pick = sLock >= 0 ? sLock : Nearest();
        sOpen = false;
        fprintf(stderr, "[radio] test release: pick %d\n", pick);
        if (pick >= 0)
        {
            StartSwitch(pick, "test release");
        }
    }
    else if (strcmp(cmd, "list") == 0 || strcmp(cmd, "knob") == 0)
    {
        gRegistry.Set_Screen_Setting("port_radio_style", strcmp(cmd, "list") == 0 ? 1 : 0);
        ReadOptions();
        fprintf(stderr, "[radio] test style %s\n", sStyle == 1 ? "LIST" : "KNOB");
    }
    else if (strcmp(cmd, "state") == 0)
    {
        fprintf(stderr, "[radio] test state: open %d, freq %.1f, lock %d, playing %d, MIXTAPE %d, OFF %d, slot %d\n", sOpen ? 1 : 0,
                static_cast<double>(sFreq), sLock, cur, PortMixtape::On() ? 1 : 0, PortMixtape::Off() ? 1 : 0,
                static_cast<s32>(gSound_obj.MixtapeSlot()));
    }
}

void Start()
{
    sOpen = false;
    sSwitching = false;
    sN = 0;
    sLock = -1;
    sRemember = 0;
    sHeldWas = false;
    sRepeatDir = 0;
    sTest = false;
    sPretendSlot = 0;
}

void Reset()
{
    Start();
}

bool Open()
{
    return sOpen;
}

f32 FrequencyOf(s32 station)
{
    return station > 0 && station < static_cast<s32>(sizeof(kFreq) / sizeof(kFreq[0])) ? kFreq[station] : 0.0f;
}

bool Enabled()
{
    ReadOptions();
    return sEnabled;
}

bool Taking()
{
    ReadOptions();
    if (!sEnabled || PortSaves::Replaying())
    {
        return false;
    }
    Player* p = Local();
    if (!p || !p->GetInUse() || p->mShowQuitMessage || p->mDisableAllControls || p->mWastedOrBusted)
    {
        return false;
    }
    if (gGame_0x40->IsPaused() || PortPauseMenu::IsOpen())
    {
        return false;
    }
    return InRadioCar(p);
}

bool StaticWanted()
{
    return sOpen && (sLock < 0 || sSwitching);
}

s32 StepUs(s32 stepUs)
{
    if (!sOpen || IsNetworkGame() || !sEnabled)
    {
        return stepUs;
    }
    return stepUs * static_cast<s32>(kSlow);
}

void Tick(bool wasInCar, bool inCar, bool paused)
{
    ReadOptions();
    Player* p = Local();
    if (sTest)
    {
        gSound_obj.MixtapeSlot() = static_cast<u8>(sPretendSlot); // the pretend radio car's station
    }
    const bool usableRadio = sTest || (inCar && !paused && Usable(p));
    const bool usable = sEnabled && usableRadio;
    const bool btn = !sTest && port_RadioHeld();
    const u32 t = SDL_GetTicks();
    if (sOpen && !usable)
    {
        sOpen = false; // out of the car, paused: the dial goes, nothing is tuned
    }
    if (PortSaves::Replaying())
    {
        sHeldWas = btn;
        sSwitching = false;
        return;
    }
    Walk(usableRadio);
    Remember(usableRadio, wasInCar, inCar);
    if (!sEnabled)
    {
        sHeldWas = btn; // the dial is off: REMEMBER RADIO STATION still tunes, nothing else
        return;
    }
    if (btn && !sHeldWas)
    {
        sHeldSince = t;
    }
    if (!btn && sHeldWas)
    {
        if (sOpen)
        {
            if (const s32 step = port_RadioStep()) // a press since the last step counts too
            {
                StepBy(step);
                FindLock();
            }
            const s32 pick = sLock >= 0 ? sLock : Nearest();
            sOpen = false;
            if (pick >= 0 && usable)
            {
                StartSwitch(pick, "release");
            }
        }
        else if (t - sHeldSince < kHoldMs && usable)
        {
            Request(1); // a short press is the next station
            if (sDbg)
            {
                fprintf(stderr, "[radio] tap: next station\n");
            }
        }
    }
    sHeldWas = btn;
    // Not over the WEAPON WHEEL: both slow the game down and read the right stick.
    const bool held = btn && usable && (sOpen || (!PortWeaponWheel::Open() && t - sHeldSince >= kHoldMs));
    if (held && !sOpen)
    {
        Collect();
        if (sN <= 0)
        {
            return;
        }
        sOpen = true;
        sSwitching = false;
        sHaveAngle = false;
        sRepeatDir = 0;
        port_RadioStep(); // none left over from the last time
        const s32 cur = CurrentIndex();
        sFreq = cur >= 0 ? sList[cur].mFreq : sList[0].mFreq;
        FindLock();
        if (sDbg)
        {
            fprintf(stderr, "[radio] open: %d station(s), style %s, freq %.1f, lock %d\n", sN, sStyle == 1 ? "LIST" : "KNOB",
                    static_cast<double>(sFreq), sLock);
            for (s32 i = 0; i < sN; i++)
            {
                fprintf(stderr, "[radio]   %d: %s slot %d station %d, %.1f MHz\n", i,
                        sList[i].mKind == kOff ? "RADIO OFF" : sList[i].mKind == kMix ? "MIXTAPE" : "station", sList[i].mSlot,
                        sList[i].mStation, static_cast<double>(sList[i].mFreq));
            }
        }
        return;
    }
    if (!sOpen)
    {
        return;
    }
    float x = 0.0f, y = 0.0f, ly = 0.0f;
    port_RadioStick(&x, &y, &ly);
    const s32 step = port_RadioStep();
    if (sStyle == 1)
    {
        // LIST: a stick or Up / Down steps through the stations; the one it comes to plays at once.
        s32 dir = step;
        if (dir == 0 && (ly < -0.55f || ly > 0.55f))
        {
            const s32 sdir = ly < 0.0f ? 1 : -1;
            if (sdir != sRepeatDir || t - sRepeatAt > kRepeatMs)
            {
                sRepeatAt = t;
                dir = sdir;
            }
            sRepeatDir = sdir;
        }
        else if (dir != 0)
        {
            sRepeatDir = 0;
        }
        if (dir != 0)
        {
            StepBy(dir);
        }
        const s32 was = sLock;
        FindLock();
        if (sLock >= 0 && sLock != was && usable)
        {
            StartSwitch(sLock, "list");
        }
        return;
    }
    // KNOB: the right stick turned round turns the dial (clockwise = up); the arrow keys (or the left stick's up and
    // down) step to the station before / after.
    if (x * x + y * y > 0.25f * 0.25f)
    {
        const f32 a = atan2f(x, y);
        if (sHaveAngle)
        {
            f32 d = a - sLastAngle;
            if (d > kTau / 2.0f)
            {
                d -= kTau;
            }
            else if (d < -kTau / 2.0f)
            {
                d += kTau;
            }
            sFreq += d / kTau * kMhzTurn;
        }
        sLastAngle = a;
        sHaveAngle = true;
    }
    else
    {
        sHaveAngle = false;
    }
    s32 dir = step;
    if (dir == 0 && (ly < -0.55f || ly > 0.55f))
    {
        const s32 sdir = ly < 0.0f ? 1 : -1;
        if (sdir != sRepeatDir || t - sRepeatAt > kRepeatMs)
        {
            sRepeatAt = t;
            dir = sdir;
        }
        sRepeatDir = sdir;
    }
    else if (dir != 0)
    {
        sRepeatDir = 0;
    }
    if (dir != 0)
    {
        StepBy(dir);
    }
    if (sFreq < BottomFreq())
    {
        sFreq = BottomFreq();
    }
    if (sFreq > TopFreq())
    {
        sFreq = TopFreq();
    }
    const s32 was = sLock;
    FindLock();
    if (sLock >= 0 && sLock != was && usable)
    {
        StartSwitch(sLock, "knob");
    }
}

void Draw()
{
    if (!sOpen || sN <= 0 || !gViewCamera || PortPauseMenu::IsOpen())
    {
        return;
    }
    const f32 ui = gViewCamera->mUiScale.ToFloat();
    const f32 sw = static_cast<f32>(gViewCamera->mScreenPxWidth);
    const f32 sh = static_cast<f32>(gViewCamera->mScreenPxHeight);
    if (ui <= 0.0f || sw < 2.0f || sh < 2.0f)
    {
        return;
    }
    const s16 font = gDebugFont;
    const f32 W = 340.0f * ui, H = 110.0f * ui;
    const f32 x0 = (sw - W) * 0.5f, y0 = sh - H - 36.0f * ui;
    Quad(x0, y0, x0 + W, y0 + H, 0xE0101010u);
    Quad(x0, y0, x0 + W, y0 + 2.0f * ui, 0xF0D8D8D8u);
    // The display: the name on a station, else the frequency (or "- - -" past the band).
    wchar_t text[48];
    const wchar_t* pName = NULL;
    if (sLock >= 0)
    {
        const Entry& e = sList[sLock];
        pName = e.mKind == kOff ? PortSettings::Translate(L"OFF") : e.mKind == kMix ? L"MIXTAPE" : PortPauseMenu::StationNumberName(e.mStation);
        if (!pName)
        {
            pName = L"- - -";
        }
    }
    else if (sFreq > kFreqHi || sFreq < kFreqLo)
    {
        pName = L"- - -";
    }
    else
    {
        FreqText(sFreq, text);
        pName = text;
    }
    f32 ts = 0.62f;
    f32 tw = TextWidth(pName, ts, font);
    if (tw > 170.0f * ui)
    {
        ts *= 170.0f * ui / tw;
        tw = TextWidth(pName, ts, font);
    }
    Text(x0 + (200.0f * ui - tw) * 0.5f, y0 + 12.0f * ui, pName, ts, font);
    if (sLock < 0 && sFreq <= kFreqHi && sFreq >= kFreqLo)
    {
        Text(x0 + 208.0f * ui, y0 + 20.0f * ui, L"MHz", 0.4f, font);
    }
    if (sStyle == 1)
    {
        // LIST: the stations above the radio, the locked one highlighted.
        const f32 rh = 17.0f * ui;
        const f32 lw = 220.0f * ui;
        const f32 lx = (sw - lw) * 0.5f;
        const f32 ly = y0 - 10.0f * ui - rh * static_cast<f32>(sN);
        Quad(lx - 6.0f * ui, ly - 6.0f * ui, lx + lw + 6.0f * ui, ly + rh * static_cast<f32>(sN) + 6.0f * ui, 0xD0101010u);
        for (s32 i = 0; i < sN; i++)
        {
            const f32 ry = ly + rh * static_cast<f32>(i);
            const bool on = i == sLock;
            if (on)
            {
                Quad(lx - 2.0f * ui, ry, lx + lw + 2.0f * ui, ry + rh, 0xFF303030u);
            }
            wchar_t f[16];
            const wchar_t* pRow = NULL;
            if (sList[i].mKind == kOff)
            {
                swprintf(f, L"-");
                pRow = PortSettings::Translate(L"RADIO OFF");
            }
            else if (sList[i].mKind == kMix)
            {
                swprintf(f, L"TAPE");
                pRow = L"MIXTAPE";
            }
            else
            {
                FreqText(sList[i].mFreq, f);
                pRow = PortPauseMenu::StationNumberName(sList[i].mStation);
            }
            Text(lx + 4.0f * ui, ry + 3.0f * ui, f, 0.42f, font);
            Text(lx + 58.0f * ui, ry + 3.0f * ui, pRow ? pRow : L"", 0.42f, font);
        }
        return;
    }
    // KNOB: the dial under the radio — the band, the stations' marks and the needle.
    const f32 bx = x0 + 70.0f * ui, bw = 226.0f * ui, by = y0 + H + 6.0f * ui;
    const f32 lo = BottomFreq(), span = TopFreq() - lo;
    Quad(bx, by, bx + bw, by + 1.5f * ui, 0xC0A0A0A0u);
    for (s32 i = 0; i < sN; i++)
    {
        const f32 fx = bx + (sList[i].mFreq - lo) / span * bw;
        Quad(fx - 1.0f * ui, by - 4.0f * ui, fx + 1.0f * ui, by + 5.5f * ui, i == sLock ? 0xFF1F5AFFu : 0xC0C8C8C8u);
    }
    const f32 nx = bx + (sFreq - lo) / span * bw;
    Quad(nx - 1.0f * ui, by - 7.0f * ui, nx + 1.0f * ui, by + 8.0f * ui, 0xFF1F5AFFu);
}
} // namespace PortRadioDial

// compat/src/pad.cpp and port/src/pause_menu.cpp: the dial is up, and the NEXT STATION control is the dial's (its tap
// is the next station, its hold the dial).
bool port_RadioDialOpen()
{
    return PortRadioDial::Open();
}

bool port_RadioDialTaking()
{
    return PortRadioDial::Taking();
}

bool port_InRadioCar()
{
    return PortRadioDial::InRadioCar(PortRadioDial::Local());
}
#endif
