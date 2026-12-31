// Links between the Win32 compat layer, the input layer and the renderer.
#pragma once

#include <windows.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string>

// Resolves a game path to the host file system; out must hold PATH_MAX bytes.
const char* port_resolve_path(const char* path, char* out);

// The log (log.cpp): SDL's log lines, in memory until port_WriteLog writes them to reG23D.log (reG2-3D, turn 1026).
void port_StartLog(int argc, char** argv);
const char* port_WriteLog(); // the log's UTF-8 path, empty if it could not be written
std::string port_WithLogPath(const char* text); // text and, after it, the written log's path
void port_LogWrite(const char* text, size_t size); // to the written log, without allocating
void port_LogExit(int code);
void port_LogText(const char* text); // reG2-3D (turn 1026): the 3D layer's text, to the same log from the first line
#if defined(__EMSCRIPTEN__)
// A wait: the game's loop yields to the browser instead (web/src/web_platform.cpp).
extern "C" void port_WebMarkIdle();
extern "C" void port_WebMarkPresented();
extern "C" unsigned long long port_WebRefreshNs();
extern "C" void port_WebQuit(int code);
// True when the page has the file and is reading it in from its storage (a music track kept out of memory).
extern "C" bool port_WebLoadFile(const char* path);
void port_WebCanvasResized();
#endif
// Windows (crash_win32.cpp): an unhandled exception or abort() reported in the log and a message box.
void port_InstallCrashHandler();

SDL_Window* port_GetSDLWindow(HWND h);
// Alt+Enter pressed or repeated: it switches full screen, and is no key press for the game or the menus.
bool port_IsAltEnter(const SDL_Event& e);
void port_SetFullscreen(HWND h, bool fullscreen);
SDL_Window* port_MainSDLWindow();

// The player's window size (gta2_registry.ini), and the game resolution: the window's or, in full
// screen, the desktop's.
void port_GetWindowSize(int* pW, int* pH);
void port_SaveWindowSize(int w, int h);
void port_UpdateGameResolution();

// Test frames so far: Vid_FlipBuffers calls, except that while the game runs its logic steps count
// instead of its frames, so scripted tests do the same at any frame rate.
unsigned port_FrameCount();

// The full screen mode chosen in the settings, NULL for the desktop's.
const SDL_DisplayMode* port_FullscreenMode();
// reG2-3D (upstream issue #284): a newly chosen mode is on trial until kept (video_port.cpp).
void port_DropUntestedFullscreenMode();
void port_FullscreenApplied(bool fullscreen, bool worked);
bool port_PollFullscreenTrial();
void port_LogFullscreenModes();

// GTA2_SPEED (the game's clock that many times faster) and GTA2_HEADLESS (no window content, sound or gamepads).
double port_ClockSpeed();
bool port_Headless();
// Message boxes only logged (GTA2_NO_MESSAGEBOX, and always on a dedicated server).
bool port_NoMessageBox();

// The registry (registry.cpp): a count that changes with every value written or deleted, for readers that cache values.
unsigned port_RegistryGeneration();
// Writes the changes a menu holds back now, as when the app goes to the background and may be ended there.
void port_FlushRegistry();
// reG2-3D (turn 1026): a movie starts or has ended: a start that finds one still playing turns the intro off (registry.cpp).
void port_MoviePlays(bool plays);
// While true, the changes are held back; they are written together when it ends. Returns whether they were held before.
bool port_DeferRegistrySaves(bool defer);
// The app went to the background (Android): the game paused and the settings written.
void port_EnterBackground();
// The app lost the focus a while but stays in view (Android: the shade, Recents): a solo game paused, the settings written.
void port_GameAway();
// Android: the sound's focus lost to a call or another app's audio (GameActivity), and the mixer paused meanwhile.
bool port_AudioFocusLost();
void port_PauseAudio(bool pause);
// reG2-3D: Android: the rate the screen runs at (0: not known yet), and FRAME LIMIT told to GameActivity, which picks the
// display mode by it.
float port_ScreenRefreshHz();
void port_PreferRefreshFor(unsigned limit);
// reG2-3D (turn 763): holds the mix silent and frozen (the loading screen), and lets it on with a short ramp in.
void port_HoldAudio(bool hold);
// reG2-3D (docs-3d/UPSTREAM-3D.md): stops the mixer and closes its device stream before the process exits (miles.cpp).
void port_ShutdownAudio();
// The OpenGL ES context was lost while in the background and SDL made a new one: the renderer rebuilt on it.
void port_RecoverGLContext();

// Scripted key presses and exit (GTA2_INPUT, GTA2_EXIT_AT), checked as the message loop pumps.
void port_InitTestInput();
void port_InjectTestInput(unsigned frame);
// reG2-3D (docs-3d/REFERENCE-3D.md, "Test API"):
// The test API's `pad` command: a virtual gamepad's button (0 or 1) or axis (-1 to 1, a trigger 0 to 1) by SDL's name.
bool port_TestPad(const char* pName, float value);
// SDL_OpenURL, but not with GTA2_INPUT: a run nobody watches opens no browser.
bool port_OpenURL(const char* pUrl);

// The gamepad (pad.cpp). Pad binding codes: 0 to 11 the buttons (A, B, X, Y, LB, RB, Back, Start,
// left and right stick press, LT, RT), then the four directions of the d-pad, then (reG2-3D, turn 911) the four
// directions of the left stick.
enum
{
    kPadLeft = 224,
    kPadRight = 225,
    kPadUp = 226,
    kPadDown = 227,
    // reG2-3D (turn 911): the left stick's directions, its own codes beside the d-pad's
    kStickLeft = 228,
    kStickRight = 229,
    kStickUp = 230,
    kStickDown = 231,
};
// Second key binding codes: a DIK code, or kMouseCode plus an SDL mouse button, or a wheel notch; 0 none.
enum
{
    kMouseCode = 0x100,
    kWheelUpCode = 0x110,
    kWheelDownCode = 0x111,
};
void port_OpenGamepad();
bool port_PadMode(); // the gamepad gave the last input
SDL_Gamepad* port_ActivePad(); // the last pad to give an input, NULL without one
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the pad at hand for the GAMEPAD LAYOUT picture: 0 Xbox, 1 PlayStation,
// 2 Nintendo (0 with no pad too).
int port_PadKind();
// Shakes the active pad, low and high its two motors from 0 to 1, unless a stronger shake plays; port_UpdatePad stops
// it once port_RumbleAllowed is false (rumble.cpp: a pause, a menu, VIBRATION off).
void port_Rumble(float low, float high, int ms);
// reG2-3D (turn 844): the continuous channel under the event shakes (haptics.cpp): the surface rumble while driving,
// held for a few steps unless refreshed, mixed with the event's shake on each motor (the stronger one wins).
void port_SurfaceRumble(float low, float high);
// reG2-3D (turn 844): DualSense adaptive trigger effects for the active pad (haptics.cpp): two 11-byte trigger effect
// blocks (the DS5 output report 0x02's; NULL clears the trigger), sent through SDL_SendGamepadEffect; a pad that is
// not a DualSense gets nothing, and an identical pair is not sent again.
void port_SetAdaptiveTriggers(const unsigned char* pRight, const unsigned char* pLeft);
void port_StopRumble();
bool port_RumbleAllowed();
bool port_MouseMode(); // the mouse gave the last input
int port_GetPadBinding(int control);
// reG2-3D: the pad code a control has in a vehicle with PEDALS on FACE BUTTONS (-1 none): what A and X carried moves to
// RT and LT.
int port_FacePedalCode(int control);
void port_SetPadBinding(int control, int code);
int port_DefaultPadBinding(int control);
int port_GetAltBinding(int control);
void port_SetAltBinding(int control, int code);
int port_DefaultAltBinding(int control);
// In game, a second key (and no control's key) reaches the game only as its control's key: the game reads
// one key event per step. True too for a control's own key let go while its second key or the gamepad holds it.
bool port_AltKeyInGame(DWORD dik);
// The layout's letter on the key at that DIK code's position (dinput.cpp), 0 if not a letter.
int port_KeyLetter(int dik);
// The same, or the key's printable ASCII character if it is not a letter (',' for DIK_M on AZERTY), 0 if none.
int port_KeyChar(int dik);
// The character a key's last press typed, in the system's keyboard layout with shift (Latin-1, 0 none), for the
// chat line (Hud.cpp): the game's tables (data/keyboard) are per key without shift, so a '/' behind shift never came
unsigned short port_TypedChar(int dik);
void port_CaptureStart(); // then the next key (DIK or mouse code) or pad code pressed, -1 until then
int port_CapturedKey();
int port_CapturedPad();
void port_AddPadMenuKeys(BYTE* pKeys);
void port_PadEvent(const SDL_Event& e);
void port_UpdatePad();
// reG2-3D (turn 911): TWIN STICK on foot: the left stick and the movement controls' pad bindings and second keys as
// a move, the right stick as an aim, both screen-relative, y down, 0 within the dead zones. True if the mouse aims
// (it was used after the pad).
bool port_TwinStickInput(float* pMoveX, float* pMoveY, float* pAimX, float* pAimY);
// reG2-3D (turn 859): the pad's own movement stick or a movement direction bound to the d-pad is held off centre (the
// keyboard's keys are not counted).
bool port_MoveStickDeflected();
// reG2-3D (docs-3d/UPSTREAM-3D.md): input helpers the 3D view reads

// The frame the mouse last moved on (0 before it ever did): the keyboard aim only takes over while it is still.
unsigned long long port_MouseMovedFrame(void);

// The key the game's control `control` reads (0 forward, 1 back, 2 left, 3 right), for the startup log.
unsigned long port_ControlKey(int control);

// Swaps the two controls' keys in the registry (steering: 2 left, 3 right).
void port_SwapControlKeys(int a, int b);

// The second key a control answers to (W, S, A, D by default), for the startup log.
unsigned long port_AltControlKey(int control);
// AIM CAMERA looks further: left Shift, R3 unless a control is bound to it, or LT on foot (pad.cpp).
bool port_LookFurther();

// The mouse for the menus (mouse.cpp): the position in the game's frame and the clicks and wheel
// notches since the last call, true if it moved; what the frame leaves is dropped at its end.
void port_MouseEvent(const SDL_Event& e);
bool port_MouseRests(const SDL_Event& e); // reG2-3D (turn 1148): a menu run by the keys or a pad: this motion is no use of the mouse
bool port_TakeMouse(float* pX, float* pY, int* pLeft, int* pRight, int* pWheel);
void port_MouseEndFrame();
void port_SetGameCursor(); // cursor.cpp
// The left button is held, for dragging.
bool port_MouseLeftDown();
// The position in the game's frame.
void port_MousePos(float* pX, float* pY);
void port_MouseWindowPos(float* pX, float* pY);

// reG2-3D: the size the draws are in (video_port.cpp): the drawing design while the frame is wider than it (the
// frontend's 640x480 page centred in a widescreen frame, port_FrontendFrame), else the logical frame itself.
void port_FrameSize(int* pW, int* pH);
// reG2-3D: the logical frame — the whole frame on the screen, wider than the drawing design while the frontend fills
// a widescreen.
void port_FrameScreenSize(int* pW, int* pH);
// reG2-3D: the frontend's page (Frontend::Render): its 640x480 design across the screen's shape (the aspect setting
// applied), so a widescreen fills instead of letterboxing 4:3; false leaves the frame as it is for the welcome page's
// own wide layout. Returns the logical width.
int port_FrontendFrame(bool design);
// reG2-3D: draws that fill the whole frame in the design's coordinates (the loading picture) — true — or the page's
// own pixels centred in it — false (port/src/frontend_page.cpp, port/src/loading.cpp).
void port_FrontendStretch(bool stretched);
float port_PixelScale();
// reG2-3D (turn 741): a movie frame (bink.cpp), RGBA rows presented alone and filling the window; it counts as a test frame.
void port_ShowMovieFrame(const unsigned char* pRgba, int width, int height);

// Movie sound (miles.cpp): 16-bit PCM queued as it is decoded, mixed with the game's at the master volume.
// Open is false without a sound driver.
bool port_MovieSoundOpen(int rate, int channels);
void port_MovieSoundQueue(const void* pPcm, int bytes);
void port_MovieSoundClose();

// reG2-3D: the weather's sounds (port/src/weather.cpp, miles.cpp): WAV files under the runtime's assets/audio.
// A loop (one of the rain's kWeatherLoops layers, turn 1034) runs while `volume` is above 0 and fades out and stops at 0;
// `play` fires one shot (thunder).
// Both are mixed at the master volume and survive the driver closing and reopening (the 3D SOUND toggle).
const int kWeatherLoops = 4;
bool port_WeatherLoop(int layer, const char* name, int volume);
bool port_WeatherPlay(const char* name, int volume);
// reG2-3D (turn 1031): a file of the runtime's assets folder for code that reads with fopen. On Android it is copied out of
// the APK, once a run; false elsewhere and when the APK has no such file.
bool port_ApkAsset(const char* name, char* pPath, size_t size);

// Keyboard events for the game (dinput.cpp).
DWORD port_DikFromScancode(SDL_Scancode sc);
void port_PushKey(DWORD dik, bool down);
void port_PushPadKey(DWORD dik, bool down); // reG2-3D: the event alone, the key does not count as held
// reG2-3D (docs-3d/UPSTREAM-3D.md): input helpers the 3D view reads
bool port_DikHeld(DWORD dik);

// Game state the gamepad needs (port/src/game_hooks.cpp).
bool port_GameRunning();
bool port_QuitMessageShown(); // or the pause menu
bool port_MenuCapturing(); // a menu waits for the input to bind to a control
bool port_FrontendActive();
bool port_FrontendTyping(); // a player name or password: the letters type it
bool port_ChatTyping(); // a network game's chat line: every key types, no second key binding acts
// A network game's round keys: 1 Back shows the scoreboard, 2 the results: the d-pad and A are the arrows and Enter too
// (a map); 0 neither
int port_NetRoundPad();
// SCORES held (its key or second key) in game, or Back held in a network game's round: the scoreboard shows
bool port_ScoresHeld();
// In a network game's round (not while a chat line is typed), SCORES' key or second key: the game doesn't get its presses
bool port_ScoresKeyInGame(DWORD dik);
bool port_MenuUsesMouse(); // the frontend or the pause menu
bool port_DebugKeys(); // the game's do_debug_keys debug setting
// TWIN STICK and the local player with the controls on: 1 on foot, 2 in a vehicle, else 0.
int port_TwinStick();
bool port_ControlHeld(int control);
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT held (the port's own binding 15: key, alternate key or pad).
bool port_SprintHeld();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL (the port's own binding 16): held, whether by the pad button
// it shares with PREVIOUS WEAPON (a hold is the wheel, a tap previous), and the right stick for its pie (x right, y up).
bool port_WheelHeld();
bool port_WheelShared();
void port_WheelStick(float* pX, float* pY);
// port/src/weapon_wheel.cpp: the wheel is up (the right stick points at its pie, not at the aim), and the WEAPON
// WHEEL setting is on (a pad button shared with PREVIOUS WEAPON is the wheel's only then).
bool port_WeaponWheelOpen();
bool port_WeaponWheelOn();
void port_WeaponWheelStep(int pieces);
// The press of a control's key while the wheel is up: true if it steps round the pie, so that the game must not get it.
bool port_WheelTakes(DWORD dik, bool down);
// reG2-3D (turn 779): AIM held (the 3D view's aiming mode: LT on the pad, the right mouse button on the keyboard and
// mouse) and the same with the gamepad as the device in use (the aim assist is the pad's alone).
bool port_AimHeld();
bool port_AimPadHeld();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH (port/src/punch.cpp): the control held (its pad button, key or
// second key), and the PUNCH setting on (a pad button shared with HORN OR TAUNT is the punch's only then).
bool port_PunchHeld();
bool port_PunchOn();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL (port/src/radio_dial.cpp): the NEXT STATION control held
// (pad button, key or second key); the right stick (x right, y up) and the left stick's y (up); the arrow keys' press
// edges (Left / Up before, Right / Down after), -1, 0 or 1.
bool port_RadioHeld();
void port_RadioStick(float* pRightX, float* pRightY, float* pLeftY);
int port_RadioStep();
// port/src/radio_dial.cpp: the NEXT STATION control is the dial's now (a radio car, the dial on: its tap is the next
// station, its hold the dial), and the dial is up.
bool port_RadioDialTaking();
bool port_RadioDialOpen();
// The local player's car has a radio, whether the dial is on or not.
bool port_InRadioCar();
// A key pushed by the test API's `key` command (compat/src/dinput.cpp's port_PushKey): the port's own bindings see
// the keyboard's state as they do with the real keyboard.
void port_PadKeyState(DWORD dik, bool down);
// TWIN STICK aims: on foot, or in a vehicle with a roof gun.
bool port_TwinStickAims();
// reG2-3D: the vehicle the local player drives has a weapon ATTACK would fire now (machine guns, mines, oil, a bomb, a
// roof gun), with ammo left.
bool port_CarWeapon();
// reG2-3D: CLASSIC controls on foot: how far the left stick is pushed (0..1) while it presses FORWARD (or BACKWARD), 1
// with a key or a button.
float port_WalkPush(bool back);
// The local player with the controls on, in a vehicle or driving one by remote control, in either CONTROLS style.
bool port_Driving();
// The local player in a vehicle or driving one by remote control, in any game (port_Driving: single player only).
bool port_InVehicle();
// The local player on his way into a vehicle (walking to it or getting in).
bool port_EnteringCar();
// The player's vehicle: how far RT, LT and the stick press FORWARD, BACKWARD and the steering, 0 to 1, 1 for
// a key or the d-pad (pad.cpp).
void port_PadVehicleInput(float* pForward, float* pBackward, float* pSteer);

// Every SDL event, as the message loop pumps them.
void port_OnInputEvent(const SDL_Event& e);

#include "../../renderer/port_exports.hpp"

// Exports of a DLL the game loads by name, linked into the executable instead.
void port_RegisterDll(const char* name, const PortExport* pExports, int count);
