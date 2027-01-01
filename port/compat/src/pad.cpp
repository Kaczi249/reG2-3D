// The gamepads, all of them at once: a button counts if held on any, the sticks and triggers are the ones
// of the pad that gave the last input. The game never sees them as devices: in game, each control's pad binding (pad_<n> in
// the registry's Control key, next to the keyboard's <n>) presses that control's keyboard key, so
// both work at once with the game's keyboard code; Start opens the pause menu (Escape), which the
// d-pad, A and B drive (X too on its MAP), as they answer the quit message. In the frontend it drives the menus as the
// arrows, Enter and Escape. With TWIN STICK on foot, the sticks move and aim (port_TwinStickInput) and RT
// attacks. Each control's second key (alt_<n>), a key, mouse button or wheel notch, presses it the same way.
// A network game's round: Back held shows the scoreboard (ready and votes are in the Start menu), and the results' map
// list takes the d-pad and A. SCORES, a 13th binding the game never sees, holds the scoreboard too. PREVIOUS STATION and
// NEXT STATION, outside a network game, press their key as the game's controls do: the pause menu takes it.
#define DIRECTINPUT_VERSION 0x0700
#include <windows.h>
#include <dinput.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/step_input.hpp"
#include "port_platform.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL, the steering's dead zone and curve and the pedals' curve
#include <math.h>
#include "../../src/settings.hpp"
#include "../../src/driving.hpp" // reG2-3D: VEHICLE HANDLING
#include "../../src/modmenu.hpp" // reG2-3D: the mod menu from the pad (GitHub #65)
#include "../../vr/vr_play.hpp"   // reG2-3D (PLAN-VR): the headset's controllers are one more pad

namespace PortPauseMenu
{
bool IsOpen();
void Dismiss();
} // namespace PortPauseMenu

// reG2-3D (turn 741): the 2D/3D view toggle the frame's PollToggle reads (port/3D/frame3d.cpp); V was its own key
namespace PortFrame3D
{
void RequestViewToggle();
}

namespace
{
const int kNumControls = 12;
const int kScoresControl = 12;
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT, a binding of the port alone (the game never sees its key)
const int kSprintControl = 15;
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL, a binding of the port alone (port/src/weapon_wheel.cpp);
// its pad default since turn 997 is LB (a hold opens the wheel); bound to the PREVIOUS WEAPON button, a hold opens
// the wheel and a tap stays PREVIOUS WEAPON
const int kWheelControl = 16;
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): NEXT STATION, whose control the RADIO DIAL (port/src/radio_dial.cpp)
// reads in a radio car: a tap is the next station, a hold the dial
const int kNextStationControl = 14;
// reG2-3D (turn 907): PREVIOUS STATION (13), the radio's other direction on the d-pad shared with PREVIOUS WEAPON
const int kPrevStationControl = 13;
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH, a binding of the port alone (port/src/punch.cpp); its pad default
// is the HORN OR TAUNT button, which it takes while the PUNCH setting is on (on foot)
const int kPunchControl = 17;
// reG2-3D (turn 741): CAMERA VIEW, the 2D/3D view toggle (frame3d.cpp's PollToggle, the V key): the pad's d-pad down
// since turn 911 (R3 looks further).
const int kViewControl = 18;
// reG2-3D (turn 779): AIM, the 3D view's aiming mode (frame3d.cpp's TppAiming): LT on the pad, the right mouse button
// on the keyboard and mouse; the aim assist, the reticle and the aim camera all follow from it.
const int kAimControl = 19;
const int kNumBindings = 20;
// As the controls menu's (port/src/menu.cpp)
const DWORD kDefaultKeys[kNumBindings] = {DIK_UP, DIK_DOWN, DIK_LEFT, DIK_RIGHT, DIK_LCONTROL, DIK_RETURN, DIK_SPACE, DIK_Z,
                                          DIK_X, DIK_C, DIK_LMENU, DIK_RSHIFT, DIK_TAB, DIK_F1, DIK_F2,
                                          // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT, WEAPON WHEEL, PUNCH
                                          DIK_LSHIFT, DIK_T, DIK_G,
                                          // reG2-3D (turn 741): CAMERA VIEW (the V key)
                                          DIK_V,
                                          // reG2-3D (turn 779): AIM has no keyboard key (its second key is the right mouse button)
                                          0};
// reG2-3D (turn 907): the modern default pad map. The left stick moves (on foot, and in a car it steers while the
// triggers are gas and brake); the d-pad carries no movement: down CAMERA VIEW, left/right PREVIOUS and NEXT WEAPON
// on foot and the radio's PREVIOUS / NEXT STATION in a car (NEXT STATION held is the RADIO DIAL). RT attack / gas,
// LT aim / brake, A sprint, B horn or taunt (PUNCH shares it on foot), X jump / handbrake, Y enter or exit, RB look
// around, Back scores (fixed: the capture takes Back as cancel), Start pause, R3 look further, L3 free.
// reG2-3D (turn 997): LB is the WEAPON WHEEL (hold), as on modern pads; the d-pad up is free then.
const int kDefaultPad[kNumBindings] = {kStickUp, kStickDown, kStickLeft, kStickRight, 11, 3, 2, kPadLeft, kPadRight, 1,
                                       5, -1, 6, kPadLeft, kPadRight, 0, 4, 1, kPadDown, 10};
// W, S, A, D, F and E by position; the stations on the mouse's two side buttons.
const int kDefaultAlt[kNumBindings] = {DIK_W, DIK_S, DIK_A, DIK_D, kMouseCode + SDL_BUTTON_LEFT, DIK_F, 0,
                                       kWheelUpCode, kWheelDownCode, DIK_E, 0, 0, 0,
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PREVIOUS / NEXT STATION on mouse 4 / 5
                                       kMouseCode + SDL_BUTTON_X1, kMouseCode + SDL_BUTTON_X2,
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT, WEAPON WHEEL, PUNCH
                                       0, 0, 0,
                                       // reG2-3D (turn 741): CAMERA VIEW has no second key
                                       0,
                                       // reG2-3D (turn 779): AIM on the right mouse button (the keyboard and mouse's aim mode)
                                       kMouseCode + SDL_BUTTON_RIGHT};
const Sint16 kThreshold = 24000;

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT, WEAPON WHEEL and PUNCH are not game buttons, so SCORES, SPRINT,
// WEAPON WHEEL and PUNCH are left out. The bindings that press their keyboard key in game: all but those four.
bool Presses(int control)
{
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT, WEAPON WHEEL and PUNCH are read by their own modules;
    // turn 741: CAMERA VIEW is read by frame3d.cpp's PollToggle
    return control != kScoresControl && control != kSprintControl && control != kWheelControl && control != kPunchControl &&
           control != kViewControl && control != kAimControl;
}

// reG2-3D (turn 779): LOOK AROUND (control 10) keeps whatever pad button it has, but its old default LT is AIM's now:
// while both are on the same button, the pad layer does not press LOOK AROUND's key (as the WEAPON WHEEL with
// PREVIOUS WEAPON).
bool AimSharesLook()
{
    const int aim = port_GetPadBinding(kAimControl);
    return aim >= 0 && aim == port_GetPadBinding(10);
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL shares the PREVIOUS WEAPON pad button: a hold opens the
// wheel (port_WheelHeld), a short tap is one PREVIOUS WEAPON press (port/src/weapon_wheel.cpp), so the pad button
// does not press the control itself. Only while the WEAPON WHEEL setting is on: switched off, the button is plainly
// PREVIOUS WEAPON.
bool WheelSharesPrev()
{
    if (!port_WeaponWheelOn())
    {
        return false;
    }
    const int padCode = port_GetPadBinding(kWheelControl);
    return padCode >= 0 && padCode == port_GetPadBinding(7);
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL reads the NEXT STATION control itself in a radio car (a
// tap is the next station, a hold the dial), so the pad layer and the radio's key handler leave that control to it.
// Its default pad button is also SPRINT's (L3): on foot the dial does not take it, and SPRINT is the one that fires.
bool RadioSharesNext()
{
    return port_RadioDialTaking();
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH's pad default is HORN OR TAUNT's button: while the PUNCH setting is
// on that button is the punch's, so HORN OR TAUNT does not press its key (as the WEAPON WHEEL with PREVIOUS WEAPON).
bool PunchSharesSpecial()
{
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH is an on-foot control (port/src/punch.cpp), so in a vehicle
    // the button stays HORN's even with the option on
    if (!port_PunchOn() || port_InVehicle())
    {
        return false;
    }
    const int padCode = port_GetPadBinding(kPunchControl);
    return padCode >= 0 && padCode == port_GetPadBinding(9);
}

const int kMaxGamepads = 8;
SDL_Gamepad* sGamepads[kMaxGamepads];
int sNumGamepads;
SDL_Gamepad* sActivePad; // the last to give an input
// Each open pad's axes as last reported: an axis is an input when it crosses the threshold, not when its first report
// finds it beyond (a resting trigger or a worn stick).
Sint16 sAxisLast[kMaxGamepads][SDL_GAMEPAD_AXIS_COUNT];
enum Mode
{
    kKeyboardMode,
    kPadMode,
    kMouseMode,
};
Mode sMode; // the device that gave the last input
bool sHeld[kNumBindings];
DWORD sHeldKey[kNumBindings];
bool sPrevCode[256];
int sCapturedKey = -1;
int sCapturedPad = -1;
bool sMigrated;
bool sMenuBlocked; // back from a game with a button or W, A, S or D still down: the menus wait for its release
bool sAccelHeld; // RT held since the player drove or was getting into a vehicle: it attacks once pressed again
bool sMouseAims; // the mouse was used in game after the pad
// reG2-3D (docs-3d/UPSTREAM-3D.md): the last mouse-moved frame
unsigned long long sMouseMovedFrame; // the frame the mouse last moved on, 0 before it ever did
bool sBackScores; // Back held in a network game's round
bool sKeyDown[256]; // by DIK code
unsigned sButtonsDown; // bit n: SDL mouse button n
int sAlt[kNumBindings];
bool sAltRead;
int sPad[kNumBindings]; // pad_<n>, read once: port_UpdatePad wants them several times a frame
bool sPadRead;
float sWheelTurn; // a touchpad or a fine wheel sends a notch in parts: they add up, as in the menus (mouse.cpp)
int sWheelCode; // a wheel notch holds its control down for two steps
unsigned sWheelUntil;
// reG2-3D (turn 844): the rumble mixer — an event shake (port_Rumble: a hit, a crash, an explosion, the kerb's bump)
// over the continuous surface rumble while driving (port_SurfaceRumble, port/src/haptics.cpp). Each motor takes the
// stronger of the two; the pad gets the mixed values.
SDL_Gamepad* sRumblePad; // the pad the mixed shake was last sent to, NULL when silent
float sEventLow, sEventHigh, sEventStrength;
Uint64 sEventEnd; // the event shake's end, in SDL ticks
float sSurfaceLow, sSurfaceHigh;
Uint64 sSurfaceUntil; // the surface rumble's hold, refreshed every logic step
// The surface rumble's hold with no refresh (about four logic steps): a paused or stalled game stops by itself.
const Uint64 kSurfaceHoldMs = 150;
// reG2-3D (turn 844): the DualSense adaptive trigger effects (11 bytes each, a DS5 trigger effect block) last wanted
// and last sent, and the pad they went to; SDL_SendGamepadEffect carries the 47-byte DS5 effects report in its HIDAPI
// PS5 driver.
const int kTriggerEffectBytes = 11;
const Uint8 kTriggerEffectOff[kTriggerEffectBytes] = {0x05}; // mode 1 + mode 4 with zeroes: clears the effect
Uint8 sTriggerRight[kTriggerEffectBytes];
Uint8 sTriggerLeft[kTriggerEffectBytes];
Uint8 sTriggerSentRight[kTriggerEffectBytes];
Uint8 sTriggerSentLeft[kTriggerEffectBytes];
SDL_Gamepad* sTriggerPad; // the pad the trigger effects were last sent to, NULL before the first send

const SDL_GamepadButton kButtons[] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST,
                                      SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
                                      SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_BACK,
                                      SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_LEFT_STICK,
                                      SDL_GAMEPAD_BUTTON_RIGHT_STICK};

// While set (port_UpdatePad, where the pads cannot change), each button and axis is read from SDL once:
// every read takes SDL's locks, system calls on the 3DS.
bool sPadCache;
Uint32 sButtonRead, sButtonDown, sAxisRead;
Sint16 sAxisValue[SDL_GAMEPAD_AXIS_COUNT];
static_assert(SDL_GAMEPAD_BUTTON_COUNT <= 32, "one bit per button");

bool ReadButton(SDL_GamepadButton b)
{
    for (int i = 0; i < sNumGamepads; i++)
    {
        if (SDL_GetGamepadButton(sGamepads[i], b))
        {
            return true;
        }
    }
    return PortVRPlay::Button(b); // reG2-3D (PLAN-VR)
}

// reG2-3D (PLAN-VR): the active pad's axis, or the headset's controllers' where that is pushed further.
Sint16 ReadAxis(SDL_GamepadAxis a)
{
    const Sint16 pad = sActivePad ? SDL_GetGamepadAxis(sActivePad, a) : 0;
    const float vr = PortVRPlay::Axis(a) * 32767.0f;
    return fabsf(vr) > fabsf(static_cast<float>(pad)) ? static_cast<Sint16>(vr) : pad;
}

bool Button(SDL_GamepadButton b)
{
    if (!sPadCache || b < 0 || b >= SDL_GAMEPAD_BUTTON_COUNT)
    {
        return ReadButton(b);
    }
    const Uint32 bit = 1u << b;
    if (!(sButtonRead & bit))
    {
        sButtonRead |= bit;
        sButtonDown = ReadButton(b) ? sButtonDown | bit : sButtonDown & ~bit;
    }
    return (sButtonDown & bit) != 0;
}

Sint16 Axis(SDL_GamepadAxis a)
{
    if (!sPadCache || a < 0 || a >= SDL_GAMEPAD_AXIS_COUNT)
    {
        return ReadAxis(a);
    }
    if (!(sAxisRead & (1u << a)))
    {
        sAxisRead |= 1u << a;
        sAxisValue[a] = ReadAxis(a);
    }
    return sAxisValue[a];
}

// The pad's input makes it the active one, if it is one of ours.
bool PadInput(SDL_JoystickID id)
{
    SDL_Gamepad* pPad = SDL_GetGamepadFromID(id);
    for (int i = 0; i < sNumGamepads; i++)
    {
        if (sGamepads[i] == pPad)
        {
            sActivePad = pPad;
            return true;
        }
    }
    return false;
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): STEER DEAD ZONE (below): a stick direction's own threshold.
Sint16 StickDeadZone();

bool CodeDown(int code)
{
    if (code >= 0 && code < 10)
    {
        return Button(kButtons[code]);
    }
    switch (code)
    {
        case 10:
            return Axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > kThreshold / 2;
        case 11:
            return Axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > kThreshold / 2;
        // reG2-3D (turn 907): the d-pad's directions are the d-pad alone, and the left stick's are its axes alone, so
        // the d-pad can carry other controls while the stick moves.
        case kPadLeft:
            return Button(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        case kPadRight:
            return Button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        case kPadUp:
            return Button(SDL_GAMEPAD_BUTTON_DPAD_UP);
        case kPadDown:
            return Button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        case kStickLeft:
            return Axis(SDL_GAMEPAD_AXIS_LEFTX) < -StickDeadZone();
        case kStickRight:
            return Axis(SDL_GAMEPAD_AXIS_LEFTX) > StickDeadZone();
        case kStickUp:
            return Axis(SDL_GAMEPAD_AXIS_LEFTY) < -StickDeadZone();
        case kStickDown:
            return Axis(SDL_GAMEPAD_AXIS_LEFTY) > StickDeadZone();
        default:
            return false;
    }
}

// reG2-3D (turn 911): menu navigation — the d-pad (always, whatever the bindings) or the left stick, at a firm push.
bool MenuDir(int code)
{
    switch (code)
    {
        case kPadUp:
            return Button(SDL_GAMEPAD_BUTTON_DPAD_UP) || Axis(SDL_GAMEPAD_AXIS_LEFTY) < -kThreshold;
        case kPadDown:
            return Button(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || Axis(SDL_GAMEPAD_AXIS_LEFTY) > kThreshold;
        case kPadLeft:
            return Button(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || Axis(SDL_GAMEPAD_AXIS_LEFTX) < -kThreshold;
        case kPadRight:
            return Button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || Axis(SDL_GAMEPAD_AXIS_LEFTX) > kThreshold;
        default: // reG2-3D (turn 911): menu directions read the d-pad and the left stick directly
            return CodeDown(code); // reG2-3D (turn 911): a rebound direction
    }
}

// reG2-3D (turn 854): on foot in TWIN STICK the attack is RT, and while a weapon is in hand haptics.cpp puts the gun's
// trigger break on a DualSense's right trigger as a section effect (mode 0x02: start, end, force). The shot waits for
// the trigger pulled through the block — past the section's end — so the weapon does not fire before it. The right
// trigger rides a section effect only as the gun's break, and only a PS5 pad carries the triggers' effects at all;
// without one the game's own threshold holds (fists and every other pad as before).
bool GunTriggerDown()
{
    static bool sLatched; // through the break: set past its end, cleared under it
    static bool sLogged;  // the state the debug log last printed
    const Sint16 value = Axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    bool down;
    if (!sTriggerPad || sTriggerRight[0] != 0x02)
    {
        sLatched = false;
        down = value > kThreshold / 2;
    }
    else
    {
        // The section's end in the axis's own units (its 8-bit trigger position across the travel), and 1.5 % of the
        // travel either side of it so a finger resting on the edge does not chatter the trigger.
        const float end = sTriggerRight[2] * (32767.0f / 255.0f);
        if (value >= end + 480.0f)
        {
            sLatched = true;
        }
        else if (value < end - 480.0f)
        {
            sLatched = false;
        }
        down = sLatched;
    }
    if (down != sLogged && getenv("REG2_3D_HAPTICSDBG"))
    {
        fprintf(stderr, "[haptics] gun trigger %s at %d\n", down ? "down" : "up", value);
    }
    sLogged = down;
    return down;
}

bool OpenControlKey(HKEY* phKey)
{
    return RegCreateKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\DMA Design Ltd\\GTA2\\Control", 0, NULL, 0, KEY_ALL_ACCESS,
                           NULL, phKey, NULL) == ERROR_SUCCESS;
}

bool ReadValue(HKEY hKey, const char* name, DWORD* pValue)
{
    DWORD size = sizeof(*pValue);
    return RegQueryValueExA(hKey, name, NULL, NULL, reinterpret_cast<BYTE*>(pValue), &size) == ERROR_SUCCESS;
}

void WriteValue(HKEY hKey, const char* name, DWORD value)
{
    RegSetValueExA(hKey, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

// GTA2 Manager stored a pad binding in the control's own value (bit 15 set); it moves to pad_<n>.
void MigrateBindings()
{
    sMigrated = true;
    HKEY hKey;
    if (!OpenControlKey(&hKey))
    {
        return;
    }
    for (int i = 0; i < kNumControls; i++)
    {
        char name[8];
        char padName[8];
        sprintf(name, "%d", i);
        sprintf(padName, "pad_%d", i);
        DWORD value;
        if (ReadValue(hKey, name, &value) && (value & 0x8000))
        {
            WriteValue(hKey, padName, value & 0xFF);
            WriteValue(hKey, name, kDefaultKeys[i]);
        }
    }
    RegCloseKey(hKey);
}

// format: the value's name, with %d for the control.
DWORD ReadControl(const char* format, int control, DWORD value)
{
    HKEY hKey;
    if (OpenControlKey(&hKey))
    {
        char name[16];
        sprintf(name, format, control);
        ReadValue(hKey, name, &value);
        RegCloseKey(hKey);
    }
    return value;
}

void WriteControl(const char* format, int control, DWORD value)
{
    HKEY hKey;
    if (OpenControlKey(&hKey))
    {
        char name[16];
        sprintf(name, format, control);
        WriteValue(hKey, name, value);
        RegCloseKey(hKey);
    }
}

// Read in every message loop poll (port_UpdatePad): from the registry again only once it changed.
DWORD KeyFor(int control)
{
    static DWORD sKeys[kNumBindings];
    static unsigned sKeysGeneration;
    static bool sKeysRead;
    if (!sKeysRead || sKeysGeneration != port_RegistryGeneration())
    {
        for (int i = 0; i < kNumBindings; i++)
        {
            sKeys[i] = ReadControl("%d", i, kDefaultKeys[i]) & 0xFF;
        }
        // reG2-3D: SPRINT, WEAPON WHEEL and PUNCH are newer than some settings files: a default the player already uses on
        // another control stays unbound.
        for (int i = kSprintControl; i < kNumBindings; i++)
        {
            const bool saved = ReadControl("%d", i, 0) != 0;
            for (int j = 0; !saved && j < kNumBindings; j++)
            {
                if (j != i && (sKeys[j] == sKeys[i] || ReadControl("alt_%d", j, 0) == sKeys[i]))
                {
                    sKeys[i] = 0;
                }
            }
        }
        sKeysRead = true;
        sKeysGeneration = port_RegistryGeneration();
    }
    return sKeys[control];
}

bool AltDown(int control)
{
    const int code = port_GetAltBinding(control);
    if (code > 0 && code < 256)
    {
        return sKeyDown[code];
    }
    if (code > kMouseCode && code < kWheelUpCode)
    {
        return (sButtonsDown >> (code - kMouseCode)) & 1;
    }
    return code >= kWheelUpCode && code == sWheelCode && port_FrameCount() < sWheelUntil;
}

void Press(int control, bool down)
{
    if (sHeld[control] == down)
    {
        return;
    }
    sHeld[control] = down;
    if (down)
    {
        sHeldKey[control] = KeyFor(control);
    }
    // Let go with the control's own key still held: that key's release ends it.
    if (down || !sKeyDown[sHeldKey[control]])
    {
        port_PushPadKey(sHeldKey[control], down); // reG2-3D: the event alone, the key is not held on the keyboard
    }
    // reG2-3D (turn 920): REG2_3D_PADDBG=1 — every control the pad layer presses, the pad code behind it and the key
    // the game gets, so a stray press (the left stick turning into a station key) can be found in a hidden run.
    if (getenv("REG2_3D_PADDBG"))
    {
        fprintf(stderr, "[paddbg] control %d %s (pad code %d, key %u)\n", control, down ? "down" : "up",
                port_GetPadBinding(control), static_cast<unsigned int>(sHeldKey[control]));
    }
}

void Tap(DWORD dik)
{
    // reG2-3D: the event alone, as in Press
    port_PushPadKey(dik, true);
    port_PushPadKey(dik, false);
}

// In a vehicle the triggers and the stick's X count past these, and give the physics how far past.
const Sint16 kTriggerDeadZone = 2600;
// reG2-3D: the stick's is a setting (StickDeadZone below)
float sCarForward = 1.0f;
float sCarBackward = 1.0f;
float sCarSteer = 1.0f;

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL's curve: the push (0..1) raised to the setting's power, so
// a small push steers or gives gas more gently while the end of the travel stays full. 1 (a key, the d-pad) is 1.
float Curved(float t, float curve)
{
    return t >= 1.0f || curve <= 1.0f ? t : powf(t, curve);
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): STEER DEAD ZONE (port/src/settings.cpp): the stick steers from here, and its part of
// the way counts from here
Sint16 StickDeadZone()
{
    return static_cast<Sint16>(PortSettings::SteerDead() * 327.67f);
}

// reG2-3D: PEDALS on FACE BUTTONS: A is the gas and X the brake. Only with a real pad: the touch controls' virtual one
// keeps the triggers, its GAS and BRAKE press them (port/src/touch_controls.cpp).
bool FacePedals()
{
    SDL_Gamepad* pPad = PortSettings::FacePedals() ? sActivePad : NULL;
    const char* pName = pPad ? SDL_GetGamepadName(pPad) : NULL;
    return pPad && !(pName && strcmp(pName, "Touch controls") == 0);
}

// reG2-3D: the triggers and the stick drive: FORWARD and BACKWARD have no pad input of the player's own choice.
bool PadDrives()
{
    const int forward = port_GetPadBinding(0), back = port_GetPadBinding(1);
    return (forward == kStickUp && back == kStickDown) || (forward == kPadUp && back == kPadDown);
}

// reG2-3D: in a vehicle with PEDALS on FACE BUTTONS.
bool FaceDriving()
{
    return FacePedals() && PadDrives() && port_GameRunning() && port_InVehicle();
}

// reG2-3D: a control that does something in a vehicle and has that pad button.
bool CarControlOn(int code)
{
    const int kCarControls[] = {4, 5, 6, 9, 10, kPrevStationControl, kNextStationControl, kViewControl};
    for (int control : kCarControls)
    {
        if (port_GetPadBinding(control) == code)
        {
            return true;
        }
    }
    return port_WeaponWheelOn() && port_GetPadBinding(kWheelControl) == code;
}

// reG2-3D: the bindings the port reads itself (the wheel, the radio dial, the camera view), as CarPadDown for the rest.
bool OwnPadDown(int control)
{
    const int code = FaceDriving() ? port_FacePedalCode(control) : port_GetPadBinding(control);
    return code >= 0 && CodeDown(code);
}

// reG2-3D: A and X held since they were the pedals: out of the car they jump or sprint once pressed again.
bool sPedalHeld[2];
bool PedalHeld(int code)
{
    return (code == 0 && sPedalHeld[0]) || (code == 2 && sPedalHeld[1]);
}

// 0 at the dead zone, 1 at the end of the travel.
float Beyond(Sint16 value, Sint16 deadZone)
{
    const float t = ((value < 0 ? -value : value) - deadZone) / static_cast<float>(32767 - deadZone);
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}

// reG2-3D (turn 911): in a vehicle RT accelerates and LT brakes or reverses, as do the movement controls' own
// directions (the left stick's up and down, or the d-pad's if the player rebound them), and the left stick's x steers.
// The triggers' own controls give them up (AIM, ATTACK), SPECIAL 2 (the camera pan) to L3 if no control uses it.
// reG2-3D: with PEDALS on FACE BUTTONS (face) A and X are the pedals, and the triggers do what those buttons did.
bool CarPadDown(int control, int code, bool l3Free, bool face)
{
    if (control < 2)
    {
        // reG2-3D (turn 923): in a vehicle the pedals are the TRIGGERS alone — the left stick only steers, so its up
        // and down no longer accelerate or brake (they did, as the movement controls, with the triggers added on top
        // since turn 911: the stick's throw was the spare pedal). A d-pad direction bound to forward or back still
        // drives, as a rebound; the stick's own y is not read in a car at all.
        const bool own = (code == kPadUp && Button(SDL_GAMEPAD_BUTTON_DPAD_UP)) ||
                         (code == kPadDown && Button(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
        if (face)
        {
            return own || CodeDown(control ? 2 : 0);
        }
        return own || Axis(control ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > kTriggerDeadZone;
    }
    // reG2-3D (turn 920): the stick's x is the STEERING — the LEFT and RIGHT controls (2 and 3) only. A control that
    // merely carries a d-pad direction is its own button, as CodeDown reads it: since turn 911 the d-pad is the
    // radio's PREVIOUS / NEXT STATION in a car (13, 14), and letting the stick's x count for them pressed PREVIOUS
    // STATION every time the car steered left — the station changed though the d-pad was never touched.
    if ((control == 2 || control == 3) && (code == kPadLeft || code == kPadRight || code == kStickLeft || code == kStickRight))
    {
        const Sint16 x = Axis(SDL_GAMEPAD_AXIS_LEFTX);
        const bool left = code == kPadLeft || code == kStickLeft;
        const bool button = code == kPadLeft ? Button(SDL_GAMEPAD_BUTTON_DPAD_LEFT)
                                             : (code == kPadRight ? Button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) : false);
        // reG2-3D: the setting's dead zone
        return button || (left ? x < -StickDeadZone() : x > StickDeadZone());
    }
    if (face && port_FacePedalCode(control) >= 0)
    {
        return CodeDown(port_FacePedalCode(control));
    }
    if (code == 10 || code == 11)
    {
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): while the RADIO DIAL is up L3 turns its knob, not the camera
        return control == 10 && l3Free && CodeDown(8) && !port_RadioDialOpen();
    }
    return CodeDown(code);
}

// A trigger's or the stick's part of the way, 1 while a key or the d-pad presses the control too.
float CarAnalog(bool full, Sint16 value, Sint16 deadZone)
{
    return full || value <= deadZone ? 1.0f : Beyond(value, deadZone);
}

// A stick within its dead zone (a quarter of its range) is centred.
void Stick(SDL_GamepadAxis x, SDL_GamepadAxis y, float* pX, float* pY)
{
    *pX = Axis(x) / 32768.0f;
    *pY = Axis(y) / 32768.0f;
    if (*pX * *pX + *pY * *pY < 0.25f * 0.25f)
    {
        *pX = *pY = 0.0f;
    }
}
} // namespace

// reG2-3D (docs-3d/UPSTREAM-3D.md): the control-key helpers the 3D view reads
// The key the game will see for a control (0 forward, 1 back, 2 left, 3 right): the registry's binding.
void port_SwapControlKeys(int a, int b)
{
    if (a < 0 || b < 0 || a >= kNumBindings || b >= kNumBindings)
    {
        return;
    }
    const DWORD keyA = ReadControl("%d", a, kDefaultKeys[a] & 0xFF) & 0xFF;
    const DWORD keyB = ReadControl("%d", b, kDefaultKeys[b] & 0xFF) & 0xFF;
    WriteControl("%d", a, keyB);
    WriteControl("%d", b, keyA);
    // WriteValue bumps the registry generation, and KeyFor re-reads on a new generation.
}

unsigned long port_ControlKey(int control)
{
    return control >= 0 && control < kNumBindings ? KeyFor(control) : 0;
}

// The second key the port presses for a control (W, S, A, D by default): the one the player actually uses.
unsigned long port_AltControlKey(int control)
{
    return control >= 0 && control < kNumBindings ? static_cast<unsigned long>(port_GetAltBinding(control)) : 0;
}

// The frame the mouse last moved on: the keyboard aim yields to a mouse that is actually being used, instead of
// guessing from a cursor position that the game may quantise or pin.
unsigned long long port_MouseMovedFrame(void)
{
    return sMouseMovedFrame;
}

// A movement control's own pad binding when it is not a stick direction: a d-pad direction (or a button the player
// chose). The stick's axes are read as a whole by Stick, so the stick directions are not counted here.
bool MovePadDown(int control)
{
    const int code = port_GetPadBinding(control);
    if (code >= kStickLeft && code <= kStickDown)
    {
        return false;
    }
    return code >= 0 && CodeDown(code);
}

bool port_TwinStickInput(float* pMoveX, float* pMoveY, float* pAimX, float* pAimY)
{
    Stick(SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, pMoveX, pMoveY);
    Stick(SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, pAimX, pAimY);
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the WEAPON WHEEL's right stick points at its pie, not at the aim
    if (port_WeaponWheelOpen())
    {
        *pAimX = *pAimY = 0.0f;
    }
    // reG2-3D (turn 907): the d-pad is not movement by default; only a movement control bound to it (or to a button)
    // moves the character there, the left stick and W, A, S and D as before.
    *pMoveX += (MovePadDown(3) || AltDown(3)) - (MovePadDown(2) || AltDown(2));
    *pMoveY += (MovePadDown(1) || AltDown(1)) - (MovePadDown(0) || AltDown(0));
    return sMouseAims;
}

// reG2-3D (turn 859): the pad's own movement stick (or a movement direction bound to the d-pad) is held off centre.
// The 3D view's on-foot follow camera reads it: only the stick steers the view — the keyboard's W, A, S and D (the
// AltDown above) keep their own frame, where A and D strafe and the camera holds still.
bool port_MoveStickDeflected()
{
    float x = 0.0f;
    float y = 0.0f;
    Stick(SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, &x, &y);
    return x * x + y * y > 0.01f || MovePadDown(0) || MovePadDown(1) || MovePadDown(2) || MovePadDown(3);
}

// reG2-3D: FACE BUTTONS swaps the triggers with A and X: what they carried in a vehicle goes to RT and LT, and a
// trigger nothing moved to keeps its own control (ATTACK on RT by default).
int port_FacePedalCode(int control)
{
    const int code = port_GetPadBinding(control);
    if (code == 0 || code == 2)
    {
        return code == 0 ? 11 : 10;
    }
    return (code == 11 && CarControlOn(0)) || (code == 10 && CarControlOn(2)) ? -1 : code;
}

// reG2-3D: the CLASSIC controls' forward and backward are keys to the game; the stick that presses them has a travel.
float port_WalkPush(bool back)
{
    const int control = back ? 1 : 0;
    const int code = back ? kStickDown : kStickUp;
    if (port_GetPadBinding(control) != code || !CodeDown(code) || sKeyDown[KeyFor(control)] || AltDown(control))
    {
        return 1.0f;
    }
    const float x = Axis(SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f, y = Axis(SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
    const float push = sqrtf(x * x + y * y);
    return push < 1.0f ? push : 1.0f;
}

bool PortReplaying(); // port/src/game_hooks.cpp

void port_PadVehicleInput(float* pForward, float* pBackward, float* pSteer)
{
    if (const PortStepInput::Step* pStep = PortStepInput::Playing()) // reG2-3D: a replay that has them
    {
        *pForward = pStep->mPedals[0];
        *pBackward = pStep->mPedals[1];
        *pSteer = pStep->mPedals[2];
        return;
    }
    // reG2-3D: a replay has the controls alone, not how far they were pushed: the pad of who watches it is not in it
    if (PortReplaying())
    {
        *pForward = *pBackward = *pSteer = 1.0f;
        return;
    }
    *pForward = sCarForward;
    *pBackward = sCarBackward;
    *pSteer = sCarSteer;
}

// TWIN STICK on foot, with SPECIAL 2 on its default LT: LT looks further instead.
static bool LtLooks()
{
    return port_TwinStick() == 1 && port_GetPadBinding(10) == 10;
}

bool port_LookFurther()
{
    bool r3 = CodeDown(9);
    for (int i = 0; i < kNumBindings; i++)
    {
        r3 = r3 && (!Presses(i) || port_GetPadBinding(i) != 9);
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): on foot, Shift is SPRINT's key (unless the player rebinds it)
    const bool shiftLooks = sKeyDown[DIK_LSHIFT] && !(port_SprintHeld() && !port_InVehicle() && !port_Driving());
    // reG2-3D (turn 779): the AIM control (LT on the pad) keeps LT's LOOK FURTHER in the top-down view
    return shiftLooks || r3 || (LtLooks() && CodeDown(10)) || port_AimHeld();
}

// The gamepads not open yet, or only those whose name contains $GTA2_GAMEPAD.
void port_OpenGamepad()
{
    const char* wanted = getenv("GTA2_GAMEPAD");
    int count = 0;
    SDL_JoystickID* pIds = SDL_GetGamepads(&count);
    for (int i = 0; pIds && i < count && sNumGamepads < kMaxGamepads; i++)
    {
        const char* name = SDL_GetGamepadNameForID(pIds[i]);
        if (!SDL_GetGamepadFromID(pIds[i]) && (!wanted || (name && SDL_strcasestr(name, wanted))))
        {
            if (SDL_Gamepad* pPad = SDL_OpenGamepad(pIds[i]))
            {
                for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; a++)
                {
                    sAxisLast[sNumGamepads][a] = SDL_GetGamepadAxis(pPad, static_cast<SDL_GamepadAxis>(a));
                }
                sGamepads[sNumGamepads++] = pPad;
                sActivePad = sActivePad ? sActivePad : pPad;
            }
        }
    }
    SDL_free(pIds);
}

// Whether the pads or the second keys hold a control down (0 forward to 11 special 3), as the game gets it.
bool port_ControlHeld(int control)
{
    return control >= 0 && control < kNumControls && sHeld[control];
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT held (its key, its alternate key or its pad button), in game.
bool port_SprintHeld()
{
    if (!port_GameRunning() || port_QuitMessageShown() || port_ChatTyping())
    {
        return false;
    }
    const int padCode = port_GetPadBinding(kSprintControl);
    return (padCode >= 0 && CodeDown(padCode) && !PedalHeld(padCode)) || sKeyDown[KeyFor(kSprintControl)] || AltDown(kSprintControl) ||
        PortVRPlay::Control(kSprintControl); // reG2-3D (PLAN-VR)
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL held (its key, its alternate key or its pad button), in
// game; whether that pad button is the PREVIOUS WEAPON one (a hold is the wheel, a tap previous); and the right
// stick for its pie (x right, y up).
bool port_WheelHeld()
{
    if (!port_GameRunning() || port_QuitMessageShown() || port_ChatTyping())
    {
        return false;
    }
    return OwnPadDown(kWheelControl) || sKeyDown[KeyFor(kWheelControl)] || AltDown(kWheelControl) ||
        PortVRPlay::Control(kWheelControl); // reG2-3D (PLAN-VR)
}

bool port_WheelShared()
{
    return WheelSharesPrev() && OwnPadDown(kWheelControl);
}

// reG2-3D (turn 779): AIM held — the aiming mode of the 3D view (its pad button, key or second key), in game.
bool port_AimHeld()
{
    if (!port_GameRunning() || port_QuitMessageShown() || port_ChatTyping())
    {
        return false;
    }
    const int padCode = port_GetPadBinding(kAimControl);
    return (padCode >= 0 && CodeDown(padCode)) || sKeyDown[KeyFor(kAimControl)] || AltDown(kAimControl) ||
        PortVRPlay::Control(kAimControl); // reG2-3D (PLAN-VR)
}

// The same, but only when the gamepad is the device in use: the aim assist is the pad's (the keyboard and mouse aim
// with the crosshair alone).
bool port_AimPadHeld()
{
    return port_AimHeld() && port_PadMode();
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH held (its key, its alternate key or its pad button), in game.
bool port_PunchHeld()
{
    if (!port_GameRunning() || port_QuitMessageShown() || port_ChatTyping())
    {
        return false;
    }
    const int padCode = port_GetPadBinding(kPunchControl);
    return (padCode >= 0 && CodeDown(padCode)) || sKeyDown[KeyFor(kPunchControl)] || AltDown(kPunchControl) ||
        PortVRPlay::Control(kPunchControl); // reG2-3D (PLAN-VR)
}

// Through the game's queue, one event a step, NEXT and PREVIOUS WEAPON would come far too late: in the wheel's slow
// motion a step is long, and what is still queued as the wheel closes would change the weapon again.
bool port_WheelTakes(DWORD dik, bool down)
{
    const int pieces = (dik == KeyFor(8)) - (dik == KeyFor(7));
    if (!down || !pieces || !port_WeaponWheelOpen())
    {
        return false;
    }
    port_WeaponWheelStep(pieces);
    return true;
}

void port_WheelStick(float* pX, float* pY)
{
    float x = 0.0f, y = 0.0f;
    Stick(SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, &x, &y);
    *pX = x;
    *pY = -y;
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL (port/src/radio_dial.cpp): the NEXT STATION control held
// (its pad button, key or second key), in game; the right stick for the knob (x right, y up) with the left stick's y
// (up) for the list; and the arrow keys' press edges (Left or Up before, Right or Down after) stepping the stations.
bool port_RadioHeld()
{
    if (!port_GameRunning() || port_QuitMessageShown() || port_ChatTyping() || PortModMenu::IsOpen())
    {
        return false;
    }
    return OwnPadDown(kNextStationControl) || sKeyDown[KeyFor(kNextStationControl)] || AltDown(kNextStationControl) ||
        PortVRPlay::Control(kNextStationControl); // reG2-3D (PLAN-VR)
}

void port_RadioStick(float* pRightX, float* pRightY, float* pLeftY)
{
    float x = 0.0f, y = 0.0f;
    Stick(SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, &x, &y);
    *pRightX = x;
    *pRightY = -y;
    float lx = 0.0f, ly = 0.0f;
    Stick(SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, &lx, &ly);
    *pLeftY = -ly;
}

// Counted as the keys come: in the dial's slow motion a step of the game lasts longer than a short press.
static int sRadioSteps;
static void CountRadioStep(DWORD dik)
{
    if (port_RadioDialOpen())
    {
        sRadioSteps += (dik == DIK_RIGHT || dik == DIK_DOWN) - (dik == DIK_LEFT || dik == DIK_UP);
    }
}

int port_RadioStep()
{
    const int steps = sRadioSteps;
    sRadioSteps = 0;
    return steps;
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a key pushed by the test API (compat/src/dinput.cpp's port_PushKey) is
// the keyboard's event state for the port's own bindings too.
void port_PadKeyState(DWORD dik, bool down)
{
    if (dik < 256)
    {
        if (down && !sKeyDown[dik])
        {
            CountRadioStep(dik);
        }
        sKeyDown[dik] = down;
    }
}

bool port_PadMode()
{
    return sMode == kPadMode;
}

SDL_Gamepad* port_ActivePad()
{
    return sActivePad;
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the kind of the pad at hand, for the GAMEPAD LAYOUT page's picture and
// the button pictures: 0 Xbox (any other pad too, and no pad), 1 PlayStation, 2 Nintendo.
int port_PadKind()
{
    SDL_Gamepad* pPad = sActivePad ? sActivePad : (sNumGamepads ? sGamepads[0] : NULL);
    if (!pPad)
    {
        return 0;
    }
    switch (SDL_GetGamepadType(pPad))
    {
        case SDL_GAMEPAD_TYPE_PS3:
        case SDL_GAMEPAD_TYPE_PS4:
        case SDL_GAMEPAD_TYPE_PS5:
            return 1;
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
            return 2;
        default:
            return 0;
    }
}

namespace
{
float Clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// Steps of 1/64 so a slowly changing amplitude does not write a rumble report every logic step.
float Quantize(float v)
{
    const float q = static_cast<float>(static_cast<int>(v * 64.0f + 0.5f)) / 64.0f;
    return q > 1.0f ? 1.0f : q;
}

// The mixed shake of this instant: the event's on each motor till sEventEnd, the surface's till sSurfaceUntil, the
// stronger one wins. Zero when silent.
void MixedRumble(Uint64 now, float* pLow, float* pHigh, Uint32* pMs)
{
    const float eventLow = now < sEventEnd ? sEventLow : 0.0f;
    const float eventHigh = now < sEventEnd ? sEventHigh : 0.0f;
    const float surfaceLow = now < sSurfaceUntil ? sSurfaceLow : 0.0f;
    const float surfaceHigh = now < sSurfaceUntil ? sSurfaceHigh : 0.0f;
    *pLow = Quantize(eventLow > surfaceLow ? eventLow : surfaceLow);
    *pHigh = Quantize(eventHigh > surfaceHigh ? eventHigh : surfaceHigh);
    const Uint64 until = sEventEnd > sSurfaceUntil ? sEventEnd : sSurfaceUntil;
    *pMs = until > now ? static_cast<Uint32>(until - now) : 0;
}

// Sends the mixed shake to the active pad. SDL only writes the pad when the motors' values differ from the last ones,
// so calling this every logic step is cheap.
void ApplyRumble(Uint64 now)
{
    float low, high;
    Uint32 ms;
    MixedRumble(now, &low, &high, &ms);
    SDL_Gamepad* pPad = sActivePad;
    if (!pPad || (low <= 0.0f && high <= 0.0f))
    {
        if (sRumblePad)
        {
            SDL_RumbleGamepad(sRumblePad, 0, 0, 0);
            sRumblePad = NULL;
            if (getenv("REG2_3D_HAPTICSDBG"))
            {
                fprintf(stderr, "[haptics] rumble 0 0 (stop)\n");
            }
        }
        return;
    }
    if (sRumblePad && sRumblePad != pPad)
    {
        SDL_RumbleGamepad(sRumblePad, 0, 0, 0);
    }
    if (ms == 0)
    {
        ms = 100; // its hold ran out but the mixed value is still wanted (the next step refreshes it)
    }
    SDL_RumbleGamepad(pPad, static_cast<Uint16>(low * 0xFFFF), static_cast<Uint16>(high * 0xFFFF), ms);
    sRumblePad = pPad;
}

bool TriggerOff(const Uint8* pEffect)
{
    return pEffect[0] == kTriggerEffectOff[0] && pEffect[1] == 0 && pEffect[2] == 0 && pEffect[3] == 0 && pEffect[4] == 0 &&
           pEffect[5] == 0 && pEffect[6] == 0 && pEffect[7] == 0 && pEffect[8] == 0 && pEffect[9] == 0 && pEffect[10] == 0;
}
} // namespace

void port_Rumble(float low, float high, int ms)
{
    const Uint64 now = SDL_GetTicks();
    const float strength = low > high ? low : high;
    PortVRPlay::Rumble(low, high, ms); // reG2-3D (PLAN-VR)
    // reG2-3D (turn 844): the event shake playing goes on unless this one is clearly stronger, or it has less than half
    // this one's time left.
    if (!sActivePad || (sActivePad == sRumblePad && now < sEventEnd && strength < sEventStrength * 1.2f &&
                        sEventEnd - now > static_cast<Uint64>(ms / 2)))
    {
        return;
    }
    // reG2-3D (turn 844): the event channel's level and end; the surface channel is mixed in ApplyRumble.
    sEventLow = Clamp01(low);
    sEventHigh = Clamp01(high);
    sEventStrength = strength;
    sEventEnd = now + static_cast<Uint64>(ms);
    ApplyRumble(now);
    // reG2-3D (turn 844): REG2_3D_HAPTICSDBG prints the event shakes (the haptics module prints the surface).
    if (getenv("REG2_3D_HAPTICSDBG"))
    {
        fprintf(stderr, "[haptics] event %.3f %.3f for %d ms\n", sEventLow, sEventHigh, ms);
    }
}

// reG2-3D (turn 844): the continuous surface rumble, refreshed every logic step (port/src/haptics.cpp).
void port_SurfaceRumble(float low, float high)
{
    const Uint64 now = SDL_GetTicks();
    sSurfaceLow = Clamp01(low);
    sSurfaceHigh = Clamp01(high);
    PortVRPlay::Rumble(sSurfaceLow, sSurfaceHigh, 0); // reG2-3D (PLAN-VR)
    sSurfaceUntil = (sSurfaceLow > 0.0f || sSurfaceHigh > 0.0f) ? now + kSurfaceHoldMs : 0;
    ApplyRumble(now);
}

// reG2-3D (turn 844): the DualSense adaptive trigger effects (haptics.cpp's UpdateTriggers), through SDL's PS5 HIDAPI
// driver (SDL_SendGamepadEffect).
void port_SetAdaptiveTriggers(const unsigned char* pRight, const unsigned char* pLeft)
{
    // reG2-3D: no pedals under the triggers with PEDALS on FACE BUTTONS
    if (FaceDriving())
    {
        pRight = pLeft = NULL;
    }
    memcpy(sTriggerRight, pRight ? pRight : kTriggerEffectOff, kTriggerEffectBytes);
    memcpy(sTriggerLeft, pLeft ? pLeft : kTriggerEffectOff, kTriggerEffectBytes);
    SDL_Gamepad* pPad = sActivePad;
    if (!pPad || SDL_GetGamepadType(pPad) != SDL_GAMEPAD_TYPE_PS5)
    {
        sTriggerPad = NULL; // a DualSense connected (or made active) later gets the effects again
        return;
    }
    if (pPad == sTriggerPad && memcmp(sTriggerRight, sTriggerSentRight, kTriggerEffectBytes) == 0 &&
        memcmp(sTriggerLeft, sTriggerSentLeft, kTriggerEffectBytes) == 0)
    {
        return;
    }
    if (!sTriggerPad && TriggerOff(sTriggerRight) && TriggerOff(sTriggerLeft))
    {
        memcpy(sTriggerSentRight, sTriggerRight, kTriggerEffectBytes);
        memcpy(sTriggerSentLeft, sTriggerLeft, kTriggerEffectBytes);
        return; // nothing was ever sent: nothing to clear
    }
    // The DualSense output report 0x02's payload, as SDL's PS5 HIDAPI driver takes it (DS5EffectsState_t, 47 bytes):
    // the enable bits, then the right trigger's effect block at 10 and the left's at 21.
    Uint8 effects[47];
    memset(effects, 0, sizeof(effects));
    effects[0] = 0x04 | 0x08; // modify the right and the left trigger effect
    memcpy(effects + 10, sTriggerRight, kTriggerEffectBytes);
    memcpy(effects + 21, sTriggerLeft, kTriggerEffectBytes);
    const bool sent = SDL_SendGamepadEffect(pPad, effects, sizeof(effects));
    memcpy(sTriggerSentRight, sTriggerRight, kTriggerEffectBytes);
    memcpy(sTriggerSentLeft, sTriggerLeft, kTriggerEffectBytes);
    sTriggerPad = pPad;
    if (getenv("REG2_3D_HAPTICSDBG"))
    {
        fprintf(stderr, "[haptics] triggers R %02x %02x %02x %02x L %02x %02x %02x %02x (%s)\n", sTriggerRight[0],
                sTriggerRight[1], sTriggerRight[2], sTriggerRight[3], sTriggerLeft[0], sTriggerLeft[1],
                sTriggerLeft[2], sTriggerLeft[3], sent ? "sent" : SDL_GetError());
    }
}

void port_StopRumble()
{
    // reG2-3D (turn 844): the mixer's both channels and the triggers' effects, sent to no pad once the game pauses.
    if (sRumblePad)
    {
        SDL_RumbleGamepad(sRumblePad, 0, 0, 0);
    }
    sRumblePad = NULL;
    sEventLow = sEventHigh = 0.0f;
    sEventStrength = 0.0f;
    sEventEnd = 0;
    sSurfaceLow = sSurfaceHigh = 0.0f;
    sSurfaceUntil = 0;
    // reG2-3D (turn 844): a paused game, the frontend or VIBRATION off leaves no trigger resistance behind either.
    port_SetAdaptiveTriggers(NULL, NULL);
}

bool port_MouseMode()
{
    return sMode == kMouseMode;
}

int port_GetPadBinding(int control)
{
    if (!sPadRead)
    {
        if (!sMigrated)
        {
            MigrateBindings();
        }
        sPadRead = true;
        for (int i = 0; i < kNumBindings; i++)
        {
            sPad[i] = static_cast<int>(ReadControl("pad_%d", i, static_cast<DWORD>(kDefaultPad[i])));
        }
        // reG2-3D: as the keys (KeyFor), NEXT STATION too, but for a button that two controls share by default.
        const DWORD kUnsaved = 0xFFFFFFFE; // -1 is a saved none
        for (int i = kPrevStationControl; i < kNumBindings; i++)
        {
            const bool saved = ReadControl("pad_%d", i, kUnsaved) != kUnsaved;
            for (int j = 0; !saved && j < kNumBindings; j++)
            {
                if (kDefaultPad[j] != kDefaultPad[i] && sPad[j] == sPad[i])
                {
                    sPad[i] = -1;
                }
            }
        }
    }
    return sPad[control];
}

void port_SetPadBinding(int control, int code)
{
    port_GetPadBinding(control);
    sPad[control] = code;
    WriteControl("pad_%d", control, static_cast<DWORD>(code));
}

int port_DefaultPadBinding(int control)
{
    return kDefaultPad[control];
}

int port_GetAltBinding(int control)
{
    if (!sAltRead)
    {
        sAltRead = true;
        const DWORD kUnsaved = 0xFFFFFFFF;
        bool unsaved[kNumBindings];
        for (int i = 0; i < kNumBindings; i++)
        {
            const DWORD saved = ReadControl("alt_%d", i, kUnsaved);
            unsaved[i] = saved == kUnsaved;
            sAlt[i] = static_cast<int>(unsaved[i] ? static_cast<DWORD>(kDefaultAlt[i]) : saved);
        }
        // A default the player already uses on another control stays unbound.
        for (int i = 0; i < kNumBindings; i++)
        {
            for (int j = 0; unsaved[i] && sAlt[i] && j < kNumBindings; j++)
            {
                if (j != i && (sAlt[j] == sAlt[i] || static_cast<int>(KeyFor(j)) == sAlt[i]))
                {
                    sAlt[i] = 0;
                }
            }
        }
    }
    return sAlt[control];
}

void port_SetAltBinding(int control, int code)
{
    port_GetAltBinding(control);
    sAlt[control] = code;
    WriteControl("alt_%d", control, static_cast<DWORD>(code));
}

int port_DefaultAltBinding(int control)
{
    return kDefaultAlt[control];
}

bool port_AltKeyInGame(DWORD dik)
{
    if (!port_GameRunning() || port_QuitMessageShown() || port_ChatTyping())
    {
        return false;
    }
    bool alt = false;
    for (int i = 0; i < kNumBindings; i++)
    {
        if (Presses(i) && KeyFor(i) == dik)
        {
            // Let go while the second key or the gamepad holds the control: Press ends that.
            return !sKeyDown[dik] && sHeld[i] && sHeldKey[i] == dik;
        }
        alt = alt || (Presses(i) && port_GetAltBinding(i) == static_cast<int>(dik));
    }
    return alt;
}

bool port_ScoresKeyInGame(DWORD dik)
{
    if (!port_NetRoundPad() || port_QuitMessageShown())
    {
        return false;
    }
    const int alt = port_GetAltBinding(kScoresControl);
    return dik == KeyFor(kScoresControl) || (alt > 0 && alt < 256 && dik == static_cast<DWORD>(alt));
}

bool port_ScoresHeld()
{
    if (!port_GameRunning() || port_QuitMessageShown() || port_ChatTyping())
    {
        return false;
    }
    return sKeyDown[KeyFor(kScoresControl)] || AltDown(kScoresControl) || sBackScores;
}

void port_CaptureStart()
{
    sCapturedKey = -1;
    sCapturedPad = -1;
}

int port_CapturedKey()
{
    return sCapturedKey;
}

int port_CapturedPad()
{
    return sCapturedPad;
}

void port_AddPadMenuKeys(BYTE* pKeys)
{
    if (sMenuBlocked)
    {
        return;
    }
    const struct
    {
        bool mDown;
        DWORD mDik;
    } keys[] = {
        // reG2-3D (turn 911): MenuDir reads the d-pad or the left stick, whatever the movement controls are bound to.
        {MenuDir(kPadUp), DIK_UP},
        {MenuDir(kPadDown), DIK_DOWN},
        {MenuDir(kPadLeft), DIK_LEFT},
        {MenuDir(kPadRight), DIK_RIGHT},
        {Button(SDL_GAMEPAD_BUTTON_SOUTH) || Button(SDL_GAMEPAD_BUTTON_START), DIK_RETURN},
        {Button(SDL_GAMEPAD_BUTTON_EAST) || Button(SDL_GAMEPAD_BUTTON_BACK), DIK_ESCAPE},
        {Button(SDL_GAMEPAD_BUTTON_WEST), DIK_DELETE},
        // The frontend's LOAD GAME changes city with them.
        {!port_GameRunning() && Button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), DIK_PRIOR},
        {!port_GameRunning() && Button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER), DIK_NEXT},
    };
    for (const auto& k : keys)
    {
        if (k.mDown)
        {
            pKeys[k.mDik] = 0x80;
        }
    }
    // W, S, A and D by position as the arrows, whatever the controls.
    const DWORD kMoveKeys[4][2] = {{DIK_W, DIK_UP}, {DIK_S, DIK_DOWN}, {DIK_A, DIK_LEFT}, {DIK_D, DIK_RIGHT}};
    for (int i = 0; i < 4 && port_FrontendActive() && !port_FrontendTyping(); i++)
    {
        pKeys[kMoveKeys[i][1]] |= pKeys[kMoveKeys[i][0]] & 0x80;
    }
}

void port_PadEvent(const SDL_Event& e)
{
    switch (e.type)
    {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
        {
            const DWORD dik = port_DikFromScancode(e.key.scancode);
            sKeyDown[dik] = dik && e.key.down;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
            {
                sMode = kKeyboardMode;
                sCapturedKey = static_cast<int>(dik);
                // reG2-3D: the arrow keys step the open RADIO DIAL
                CountRadioStep(dik);
            }
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            memset(sKeyDown, 0, sizeof(sKeyDown));
            sButtonsDown = 0;
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            port_OpenGamepad();
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            for (int i = 0; i < sNumGamepads; i++)
            {
                if (SDL_GetGamepadID(sGamepads[i]) == e.gdevice.which)
                {
                    SDL_Gamepad* pPad = sGamepads[i];
                    sGamepads[i] = sGamepads[--sNumGamepads];
                    memcpy(sAxisLast[i], sAxisLast[sNumGamepads], sizeof(sAxisLast[i]));
                    sActivePad = sActivePad == pPad ? (sNumGamepads ? sGamepads[0] : NULL) : sActivePad;
                    sRumblePad = sRumblePad == pPad ? NULL : sRumblePad;
                    sTriggerPad = sTriggerPad == pPad ? NULL : sTriggerPad; // reG2-3D (turn 844)
                    SDL_CloseGamepad(pPad);
                    break;
                }
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (PadInput(e.gbutton.which))
            {
                sMode = kPadMode;
                sMouseAims = false;
            }
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            for (int i = 0; i < sNumGamepads && e.gaxis.axis < SDL_GAMEPAD_AXIS_COUNT; i++)
            {
                if (SDL_GetGamepadID(sGamepads[i]) != e.gaxis.which)
                {
                    continue;
                }
                Sint16& last = sAxisLast[i][e.gaxis.axis];
                const bool crossed = last <= kThreshold && last >= -kThreshold && (e.gaxis.value > kThreshold || e.gaxis.value < -kThreshold);
                last = e.gaxis.value;
                if (crossed && PadInput(e.gaxis.which))
                {
                    sMode = kPadMode;
                    sMouseAims = false;
                }
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (e.motion.xrel != 0 || e.motion.yrel != 0)
            {
                sMode = kMouseMode;
                sMouseAims = sMouseAims || port_GameRunning();
                // reG2-3D (docs-3d/UPSTREAM-3D.md): the last mouse-moved frame
                sMouseMovedFrame = port_FrameCount();
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            sWheelTurn += e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
            if (const int notches = static_cast<int>(sWheelTurn))
            {
                sWheelTurn -= notches;
                const int code = notches > 0 ? kWheelUpCode : kWheelDownCode;
                sCapturedKey = code;
                // reG2-3D: a notch steps the open WEAPON WHEEL
                if (port_WeaponWheelOpen())
                {
                    port_WeaponWheelStep(((port_GetAltBinding(8) == code) - (port_GetAltBinding(7) == code)) * SDL_abs(notches));
                }
                else if (port_GameRunning() && port_FrameCount() > sWheelUntil)
                {
                    sWheelCode = code;
                    sWheelUntil = port_FrameCount() + 2;
                }
            }
            sMode = kMouseMode;
            sMouseAims = sMouseAims || port_GameRunning();
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            sButtonsDown |= 1u << (e.button.button & 31);
            sCapturedKey = kMouseCode + e.button.button;
            sMode = kMouseMode;
            sMouseAims = sMouseAims || port_GameRunning();
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            sButtonsDown &= ~(1u << (e.button.button & 31));
            break;
        default:
            break;
    }
}

void port_UpdatePad()
{
    struct PadCache
    {
        PadCache()
        {
            sPadCache = true;
            sButtonRead = 0;
            sAxisRead = 0;
        }
        ~PadCache() { sPadCache = false; }
    } cache;
    // reG2-3D (turn 844): the surface rumble holds its own channel, and the trigger effects clear with the events.
    if ((sRumblePad || sTriggerPad) && !port_RumbleAllowed())
    {
        port_StopRumble();
    }
    // New presses: the pad is the last device used, as when its events come too late for the input they make (a
    // pad's first press as it connects); and for binding capture (Start stays the pause button).
    // reG2-3D (turn 911): + 8 — the left stick's four directions are binding codes too
    int codes[kNumControls + 8];
    int n = 0;
    for (int c = 0; c < 12; c++)
    {
        codes[n++] = c;
    }
    for (int c = kPadLeft; c <= kPadDown; c++)
    {
        codes[n++] = c;
    }
    // reG2-3D (turn 911): the left stick's directions as capture codes too
    for (int c = kStickLeft; c <= kStickDown; c++)
    {
        codes[n++] = c;
    }
    for (int i = 0; i < n; i++)
    {
        const int code = codes[i];
        const bool down = CodeDown(code);
        if (down && !sPrevCode[code])
        {
            sMode = kPadMode;
            sMouseAims = false;
        }
        if (down && !sPrevCode[code] && sCapturedPad < 0)
        {
            sCapturedPad = code;
        }
        sPrevCode[code] = down;
    }

    // reG2-3D (PLAN-VR): the headset's controllers are the device in use too
    if (PortVRPlay::Used())
    {
        sMode = kPadMode;
        sMouseAims = false;
    }

    const bool start = Button(SDL_GAMEPAD_BUTTON_START);
    const bool a = Button(SDL_GAMEPAD_BUTTON_SOUTH);
    const bool b = Button(SDL_GAMEPAD_BUTTON_EAST);
    const bool padX = Button(SDL_GAMEPAD_BUTTON_WEST);
    // reG2-3D (docs-3d/UPSTREAM-3D.md): Y opens the MAP's legend.
    const bool padY = Button(SDL_GAMEPAD_BUTTON_NORTH);
    const bool back = Button(SDL_GAMEPAD_BUTTON_BACK);
    static bool sPrevStart;
    static bool sPrevA;
    static bool sPrevB;
    static bool sPrevX;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the pad Y press's last state.
    static bool sPrevY;
    static bool sPrevBack;

    const bool inGame = port_GameRunning();
    static bool sWasInGame;
    if (sWasInGame && !inGame)
    {
        sMenuBlocked = true;
    }
    sWasInGame = inGame;
    if (sMenuBlocked)
    {
        bool anyDown = false;
        for (int i = 0; i < n; i++)
        {
            anyDown |= CodeDown(codes[i]);
        }
        anyDown |= sKeyDown[DIK_W] || sKeyDown[DIK_S] || sKeyDown[DIK_A] || sKeyDown[DIK_D];
        sMenuBlocked = anyDown;
    }
    const bool quitShown = inGame && port_QuitMessageShown();
    const int roundPad = inGame && !quitShown ? port_NetRoundPad() : 0;
    const bool roundMenu = roundPad == 2;
    // reG2-3D (GitHub #65): the mod menu: the d-pad's up opens it unless a control has that button; open, the d-pad or
    // the left stick, A and B drive it, and the controls wait for a new press
    const bool modMenu = inGame && !quitShown && PortModMenu::IsOpen();
    {
        static bool sPrevMod[4];
        const int dirs[4] = {kPadUp, kPadDown, kPadLeft, kPadRight};
        const u32 keys[4] = {PortModMenu::kPadUp, PortModMenu::kPadDown, PortModMenu::kPadLeft, PortModMenu::kPadRight};
        for (int d = 0; d < 4; d++)
        {
            const bool down = MenuDir(dirs[d]);
            if (modMenu && down && !sPrevMod[d])
            {
                PortModMenu::PadPress(keys[d]);
            }
            sPrevMod[d] = down;
        }
        static bool sPrevOpen;
        const bool open = Button(SDL_GAMEPAD_BUTTON_DPAD_UP);
        if (open && !sPrevOpen && !modMenu && PortModMenu::Offered())
        {
            bool free = true;
            for (int i = 0; i < kNumBindings; i++)
            {
                free = free && port_GetPadBinding(i) != kPadUp;
            }
            if (free)
            {
                PortModMenu::PadPress(PortModMenu::kPadToggle);
            }
        }
        sPrevOpen = open;
        if (modMenu && a && !sPrevA)
        {
            PortModMenu::PadPress(PortModMenu::kPadChoose);
        }
        if (modMenu && b && !sPrevB)
        {
            PortModMenu::PadPress(PortModMenu::kPadBack);
        }
    }
    const bool gameListens = inGame && !quitShown && !roundMenu && !modMenu;
    const bool chatting = inGame && port_ChatTyping(); // W, A, S, D and F type: they are no controls' second keys then
    const int twin = inGame && !quitShown ? port_TwinStick() : 0;
    // RT both accelerates and, on foot in TWIN STICK, fires: held from a car or while getting in one, it stays the
    // accelerator until released, so the player doesn't shoot as he gets in or out.
    sAccelHeld = CodeDown(11) && (sAccelHeld || port_Driving() || port_EnteringCar());
    // The vehicle's triggers, unless FORWARD or BACKWARD has a pad input of the player's choice; how far they and the
    // stick press only in single player, as a network game's server gets the input bits alone.
    // reG2-3D (turn 911): the analog driving follows whatever the movement controls are bound to (the stick by default)
    const int fwdCode = port_GetPadBinding(0), backCode = port_GetPadBinding(1);
    const int leftCode = port_GetPadBinding(2), rightCode = port_GetPadBinding(3);
    const bool inVehicle = inGame && !quitShown && port_InVehicle();
    const bool car = inVehicle && PadDrives();
    const bool face = car && FacePedals(); // reG2-3D: PEDALS
    sPedalHeld[0] = a && (sPedalHeld[0] || face);
    sPedalHeld[1] = padX && (sPedalHeld[1] || face);
    const bool analog = car && port_Driving();
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): NEXT STATION's default pad button is L3 too: in a car with a radio L3 is
    // the radio's, in the others the camera's, as in a network game, which has no radio
    bool l3Free = roundPad || port_GetPadBinding(kNextStationControl) != 8 || !port_InRadioCar();
    for (int i = 0; i < kNumBindings; i++)
    {
        // reG2-3D: NEXT STATION has its own test above
        l3Free = l3Free && (!Presses(i) || i == kNextStationControl || port_GetPadBinding(i) != 8);
    }
    const bool lt = LtLooks();
    // TWIN STICK in a vehicle with a roof gun: RB fires, so the thumb stays on the aiming stick.
    // reG2-3D (turn 907): RB fires for any control map (it is not tied to NEXT WEAPON's button any more).
    // reG2-3D: and in any vehicle whose weapon has ammo (upstream #178: RT is the gas there, so its machine guns, mines
    // and oil had no button), in either CONTROLS style. Chosen as RB is pressed and kept till it is let go: the last
    // round does not turn the held button into LOOK AROUND, nor does getting out make the player shoot on foot.
    static bool sRbFires;
    sRbFires = CodeDown(5) ? sRbFires : (twin == 2 && port_TwinStickAims()) || (inVehicle && port_CarWeapon());
    const bool rbFires = sRbFires && inVehicle;
    // reG2-3D (turn 854): the attack (RT) on foot in TWIN STICK waits for the gun's trigger break (GunTriggerDown).
    const bool gunDown = twin == 1 && GunTriggerDown();
    const auto key = [](int control) { return sKeyDown[KeyFor(control)] || AltDown(control); };
    const Sint16 x = Axis(SDL_GAMEPAD_AXIS_LEFTX);
    // A direction bound to the d-pad (rebound movement) presses it full; the stick's own x stays analog. The d-pad's
    // left and right are the radio stations otherwise, so they do not steer.
    const bool steerFull = key(2) || key(3) ||
        (leftCode == kPadLeft && Button(SDL_GAMEPAD_BUTTON_DPAD_LEFT)) ||
        (rightCode == kPadRight && Button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT));
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL (port/src/settings.cpp): the stick's dead zone and the
    // curves of the steering and the pedals; ORIGINAL is a 25 % dead zone and straight curves (as before)
    const float steerCurve = PortSettings::SteerCurve() / 10.0f;
    const float pedalCurve = PortSettings::PedalCurve() / 10.0f;
    const float steer = Curved(CarAnalog(steerFull, x < 0 ? static_cast<Sint16>(-(x + 1)) : x, StickDeadZone()), steerCurve);
    // reG2-3D (turn 923): the pedals are full for the keyboard or a rebound d-pad direction only — the left stick
    // steers and nothing else in a vehicle, so its y is not a pedal any more (the triggers are).
    const bool fullForward = key(0) || (fwdCode == kPadUp && Button(SDL_GAMEPAD_BUTTON_DPAD_UP));
    const bool fullBackward = key(1) || (backCode == kPadDown && Button(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    sCarForward = Curved(CarAnalog(!analog || face || fullForward, Axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), kTriggerDeadZone), pedalCurve);
    sCarBackward = Curved(CarAnalog(!analog || face || fullBackward, Axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), kTriggerDeadZone), pedalCurve);
    // From three fifths of the wheels' turn: less, a car at town speeds slides sideways without turning. A thumb on the
    // touch controls has no spring to hold a stick part way: from two fifths.
    SDL_Gamepad* pActive = port_ActivePad();
    const char* pName = pActive ? SDL_GetGamepadName(pActive) : NULL;
    // reG2-3D: VEHICLE HANDLING: MODERN's car turns with a small push too, so the whole travel is the stick's
    const float least = PortDriving::Modern() ? 0.0f : pName && strcmp(pName, "Touch controls") == 0 ? 0.4f : 0.6f;
    sCarSteer = analog && steer < 1.0f ? least + (1.0f - least) * steer : 1.0f;
    // reG2-3D (PLAN-VR): the triggers and the steering wheel in the hands, how far each is pressed or turned
    if (inVehicle && port_Driving())
    {
        PortVRPlay::Drive(&sCarForward, &sCarBackward, &sCarSteer);
    }
    for (int i = 0; i < kNumBindings; i++)
    {
        if (!Presses(i))
        {
            continue;
        }
        // TWIN STICK on foot: the stick, d-pad and movement second keys move (port_TwinStickInput), RT attacks.
        const int code = port_GetPadBinding(i);
        const bool move = twin == 1 && i < 4;
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the WEAPON WHEEL's shared pad button does not press PREVIOUS
        // WEAPON: weapon_wheel.cpp reads it itself (a hold is the wheel, a tap one press)
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the same for the RADIO DIAL and NEXT STATION in a radio car
        const bool radioNext = i == kNextStationControl && RadioSharesNext();
        bool pad = (car ? CarPadDown(i, code, l3Free, face)
                        : CodeDown(code) && !PedalHeld(code) && !(twin == 1 && (code == 11 || (code == 10 && lt)))) &&
            !(sRbFires && code == 5);
        if (i == 7 && WheelSharesPrev())  // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the shared button is the wheel's
        {
            pad = false;
        }
        if (i == 9 && PunchSharesSpecial())  // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the button is PUNCH's then
        {
            pad = false;
        }
        if (i == 10 && AimSharesLook())  // reG2-3D (turn 779): the button is AIM's then
        {
            pad = false;
        }
        if (radioNext)
        {
            pad = false;
        }
        // reG2-3D (turn 907): the d-pad's left and right are the weapons on foot and the radio stations in a car; the
        // shared buttons do not press the other set's key, and the radio waits while the WEAPON WHEEL is up.
        if (inVehicle && !port_WeaponWheelOpen() && (i == 7 || i == 8))
        {
            pad = false;
        }
        if ((!inVehicle || port_WeaponWheelOpen()) && (i == kPrevStationControl || i == kNextStationControl))
        {
            pad = false;
        }
        // reG2-3D (turn 854): on foot in TWIN STICK the attack (RT) is gunDown, past the gun's trigger break.
        const bool down = !move && (pad || (AltDown(i) && !chatting && !radioNext) || (gunDown && i == 4 && !sAccelHeld) || (rbFires && i == 4 && CodeDown(5)) ||
                                    (!radioNext && !(i == 9 && !inVehicle && PunchSharesSpecial()) && PortVRPlay::Control(i))); // reG2-3D (PLAN-VR)
        // A press begun in a menu, as the A that closes it, is the menu's: its control waits for the next one.
        static bool sMenuPress[kNumBindings];
        sMenuPress[i] = down && (!gameListens || sMenuPress[i]);
        // No station keys in a network game: it has no radio, and F1 is its READY.
        Press(i, down && !sMenuPress[i] && (i < kNumControls || !roundPad));
    }
    // The press a control waits for is that control's, not the pause menu's.
    const bool menuTaps = quitShown && !port_MenuCapturing();
    if (inGame)
    {
        // Start cancelling a binding's capture (port_CapturedPad) doesn't also go back from the page.
        // reG2-3D (PLAN-VR, turn 1165): the headset's menu button closes the menu it opened, from any of its pages.
        if (start && !sPrevStart && !port_MenuCapturing())
        {
            if (PortVR::Running() && PortPauseMenu::IsOpen())
            {
                PortPauseMenu::Dismiss();
            }
            else
            {
                Tap(DIK_ESCAPE);
            }
        }
        if ((menuTaps || roundMenu) && a && !sPrevA)
        {
            Tap(DIK_RETURN);
        }
        bool backFree = true; // unless a control has it
        for (int i = 0; i < kNumBindings; i++)
        {
            backFree = backFree && (!Presses(i) || port_GetPadBinding(i) != 6);
        }
        // From a press in a network game's round, not one in a menu or a chat line
        sBackScores = (sBackScores || !sPrevBack) && back && roundPad && backFree;
        if (menuTaps && b && !sPrevB)
        {
            Tap(DIK_ESCAPE);
        }
        if (menuTaps && padX && !sPrevX)
        {
            Tap(DIK_DELETE); // the MAP's back to the player
        }
        // reG2-3D (docs-3d/UPSTREAM-3D.md): Y shows or hides the MAP's legend.
        if (menuTaps && padY && !sPrevY)
        {
            Tap(DIK_L);
        }
        // The pause menu's navigation; LB and RB change LOAD GAME's city.
        static bool sPrevDir[6];
        const int dirs[6] = {kPadUp, kPadDown, kPadLeft, kPadRight, 4, 5};
        const DWORD keys[6] = {DIK_UP, DIK_DOWN, DIK_LEFT, DIK_RIGHT, DIK_PRIOR, DIK_NEXT};
        for (int d = 0; d < 6; d++)
        {
            // reG2-3D (turn 911): the d-pad or the left stick steps the pause rows
            const bool down = MenuDir(dirs[d]);
            if ((menuTaps || (roundMenu && d < 2)) && down && !sPrevDir[d])
            {
                Tap(keys[d]);
            }
            sPrevDir[d] = down;
        }
    }
    // reG2-3D (turn 741): CAMERA VIEW (binding 18, R3 on the pad, V on the keyboard): its press toggles the 2D/3D view.
    // REG2_3D_NOKEY still leaves the keyboard's binding alone, as PollToggle leaves the V key.
    static bool sPrevView;
    static const bool sNoKey = getenv("REG2_3D_NOKEY") != NULL;
    const bool viewPadDown = OwnPadDown(kViewControl);
    const bool viewKeyDown = !sNoKey && (sKeyDown[KeyFor(kViewControl)] || AltDown(kViewControl));
    const bool viewDown = inGame && !quitShown && !chatting && ((viewPadDown && !modMenu) || viewKeyDown);
    if (viewDown && !sPrevView)
    {
        PortFrame3D::RequestViewToggle();
    }
    sPrevView = viewDown;
    sBackScores = sBackScores && inGame;
    sPrevStart = start;
    sPrevA = a;
    sPrevB = b;
    sPrevX = padX;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the pad Y press's last state.
    sPrevY = padY;
    sPrevBack = back;
}
