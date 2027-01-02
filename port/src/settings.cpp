#include "step_input.hpp"
#include "settings.hpp"
#include <stdlib.h>
#include "frame_loop.hpp"
#include "Camera.hpp"
#include "Frontend.hpp"
#include "Function.hpp"
#include "Game.hpp"
#include "Globals.hpp"
#include "Hud.hpp"
#include "TextTable.hpp"
#include "cSampleManager.hpp"
#include "day_night.hpp"
#include "debug.hpp"
#include "map_0x370.hpp"
#include "languages.hpp"
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's own menu options
#include "../3D/options3d.hpp"
#include "../3D/device_tier.hpp" // reG2-3D (turn 1047): QUALITY
#include "../3D/frame3d.hpp" // reG2-3D: HUD STYLE HYBRID asks which view is on
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): MIXTAPE's source and order in the SOUND page (port/src/mixtape.cpp)
#include "mixtape.hpp"
#include "registry.hpp"
#include "root_sound.hpp"
#include "saves.hpp"
#include "winmain.hpp"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <vector>

// No std::wstring: with -fshort-wchar its traits would call the C library's 4-byte wide functions.

void __stdcall SetStartMode(s32 startMode);
void __stdcall SetVideoModeFromSettings();
void __stdcall Init_FrameRateLightingAndExplodingScores();
void OnVideoModeChanged();
char_type IsWindowedModeAvailable();
bool port_GameRunning();
#if defined(GTA2_PORT_SDL)
void port_SetRenderOptions(bool trueColour, int bloomTenths, bool perPixelLighting, int textureFilter, int msaa, bool softShadows);
int port_MaxMsaaSamples();
unsigned port_RegistryGeneration();
void port_ApplyVsync();
int port_FullscreenModeCount();
int port_FullscreenModeIndex();
void port_FullscreenModeSize(int index, int* pW, int* pH, int* pCentiHz);
void port_SetFullscreenModeIndex(int index);
int port_FullscreenTrialSeconds(); // reG2-3D (upstream issue #284)
void port_KeepFullscreenMode();
void port_UpdateGameResolution();
#endif
#if defined(GTA2_PORT_SDL)
#include <SDL3/SDL.h>
SDL_Window* port_MainSDLWindow();
#endif

namespace PortSettings
{
// reG2-3D: the options are grouped into six top-level pages (GAME, GRAPHICS, CAMERA, DISPLAY, SOUND, CONTROLS)
// with the PLAYER, EFFECTS, WORLD and KEYBINDINGS subpages. The GAME page holds the general rules, saves and
// difficulty; the subpage rows are added by the menu.
// reG2-3D: no DAY-NIGHT CYCLE without SDL: its settings would stay greyed.
const Id kGameSettings[] = {
#if defined(GTA2_PORT_SDL)
                            // reG2-3D (turn 806): MODE at the top of the GAME page (the GRAPHICS page's PRESET moved here)
                            kPreset,
#endif
                            kLanguage, kTextSpeed, kExplodingScores,
#if defined(GTA2_UPDATE_CHECK)
                            kUpdateCheck,
#endif
                            kSavesGroup, kSaving,
                            kDifficultyGroup, kRetry, kKfRespawn, kInfiniteLives,
                            // reG2-3D (turn 993): the SEUKO MOD group: the mod menu and its native cheats
                            kSeukoGroup, kSeukoMod, kSeukoCheats};
const s32 kNumGameSettings = sizeof(kGameSettings) / sizeof(kGameSettings[0]);
// reG2-3D: the GAME page's PLAYER subpage: PLAY (SPRINT, JUMP ASSIST, WEAPON WHEEL) and BLOOD & GORE (the merged
// BLOOD option, KEEP BODIES, BIGGER POOLS, LONGER BLOOD, FOOTPRINTS)
const Id kPlayerSettings[] = {kPlayGroup, kOutfit, kSprint, kAnalogWalk, kJumpAssist, kWeaponWheel, kWheelSlow,
                              kGoreGroup, kBlood, kKeepBodies, kBigPools, kLongBlood, kFootprints};
const s32 kNumPlayerSettings = sizeof(kPlayerSettings) / sizeof(kPlayerSettings[0]);
// reG2-3D (turn 993): the CONTROLS page's AIMING subpage: the crosshair, the reticle, the 3D view's aim assist and its
// settings, the aim camera and 3D shots
const Id kAimingSettings[] = {kCrosshair, kReticle, kAimAssist, kAimAssistRange, kAimLead, kBulletMagnet, kAimView,
                              kShot3D, kAimedShots, kAimCamera};
const s32 kNumAimingSettings = sizeof(kAimingSettings) / sizeof(kAimingSettings[0]);
#if defined(GTA2_PORT_SDL)
// reG2-3D (turn 993): the DISPLAY page's MINIMAP subpage
const Id kMinimapSettings[] = {kMinimap, kMinimapScale, kMinimapZoom, kMinimapSkin, kMinimapOnly};
const s32 kNumMinimapSettings = sizeof(kMinimapSettings) / sizeof(kMinimapSettings[0]);
// reG2-3D (turn 997): the CONTROLS page's GENERAL subpage: the scheme, VEHICLE HANDLING, MOUSE AIM, STRAFE ANIMATION
// and PUNCH
const Id kGeneralSettings[] = {kControls, kHandling, kMouseAim, kStrafeAnimation, kPunch,
#if defined(GTA2_TOUCH_CONTROLS) // turn 1227: Android, and a desktop test build with the touch controls
                               // reG2-3D (turn 1165): the on-screen controls with the other controls, not under DISPLAY
                               kTouchGroup, kTouchControls, kTouchSteer, kTouchSize, kTouchOpacity,
#endif
};
const s32 kNumGeneralSettings = sizeof(kGeneralSettings) / sizeof(kGeneralSettings[0]);
// reG2-3D (turn 997): the CONTROLS page's PAD subpage: the rumble, the DualSense effects, the steering's feel and the
// pedals' curve
const Id kPadSettings[] = {kVibration, kDualSense, kInvertY, kPedals, kAnalogFeel, kSteerDead, kSteerCurve, kPedalCurve};
const s32 kNumPadSettings = sizeof(kPadSettings) / sizeof(kPadSettings[0]);
// reG2-3D: the GRAPHICS page: PRESET, RENDERER, LIGHTING (MODERN LIGHTING, SHADOWS, CAR HEADLIGHTS, LIGHT EFFECTS)
// and IMAGE (BRIGHTNESS, TRUE COLOUR, TEXTURE FILTERING, ANTI-ALIASING); PIXEL LIGHTING is part of MODERN LIGHTING
// reG2-3D (turn 695): Android renders the 3D view with OPENGL only, so the page has no RENDERER row there.
#if defined(__ANDROID__)
// reG2-3D (turn 806): PRESET is MODE on the GAME page now
// reG2-3D (turn 1047): QUALITY first, the phone's tier
const Id kGraphicsSettings[] = {kDeviceQuality, kRenderScale,
                                kLightingGroup, kShaders3D, kShadows, kHeadlights, kLightEffects,
                                kImageGroup, kBrightness, kTrueColour, kTextureFilter, kAntiAliasing};
#else
// reG2-3D (turn 806): PRESET is MODE on the GAME page now
// reG2-3D (turn 1011): PATH TRACING after MODERN LIGHTING, which it needs along with the VULKAN renderer
// reG2-3D (turn 1089): QUALITY on a desktop too
const Id kGraphicsSettings[] = {kRenderer3D, kDeviceQuality, kRenderScale,
                                kLightingGroup, kShaders3D, kPathTracing, kShadows, kHeadlights, kLightEffects,
                                kImageGroup, kBrightness, kTrueColour, kTextureFilter, kAntiAliasing};
#endif
// reG2-3D: on the web the page owns full screen, there are no display modes, the frames follow the browser's and
// there is no OpenAL for 3D sound. The DISPLAY page holds SCREEN and HUD; the camera options are on the CAMERA page.
#if defined(__EMSCRIPTEN__)
// reG2-3D: the DISPLAY page's SCREEN and HUD groups, also on the web
const Id kDisplaySettings[] = {kScreenGroup, kAspectRatio, kFrameLimit, kShowFps,
                               // reG2-3D (docs-3d/STATUS-3D.md, turn 541): FONTS in the HUD group, after HUD STYLE
                               // reG2-3D (turn 806): SPEEDOMETER and DAMAGE FLASH in the HUD group
                               // reG2-3D (turn 993): the MINIMAP group is the MINIMAP subpage now
                               kHudGroup, kHudScale, kHudStyle, kMenuStyle, kFontStyle, kSafeArea, kSpeedometer, kDamageFeedback};
#elif defined(__ANDROID__)
// Android: always full screen at the display's mode, and no OpenAL for 3D sound.
const Id kDisplaySettings[] = {kScreenGroup, kAspectRatio, kVsync, kFrameLimit, kShowFps,
                               // reG2-3D: HUD STYLE in the HUD group; FONTS after it (turn 541).
                               // reG2-3D (turn 806): SPEEDOMETER and DAMAGE FLASH in the HUD group
                               // reG2-3D (turn 993): the MINIMAP group is the MINIMAP subpage now
                               kHudGroup, kHudScale, kHudStyle, kMenuStyle, kFontStyle, kSafeArea, kSpeedometer, kDamageFeedback};
#else
// reG2-3D: no separate VIEW group here: the camera options are on the CAMERA page, BRIGHTNESS in GRAPHICS
const Id kDisplaySettings[] = {kScreenGroup, kFullScreen, kDisplayMode, kAspectRatio, kVsync, kFrameLimit, kShowFps,
                               // reG2-3D: HUD STYLE in the HUD group; FONTS after it (turn 541).
                               // reG2-3D (turn 806): SPEEDOMETER and DAMAGE FLASH in the HUD group
                               // reG2-3D (turn 993): the MINIMAP group is the MINIMAP subpage now
                               kHudGroup, kHudScale, kHudStyle, kMenuStyle, kFontStyle, kSafeArea, kSpeedometer, kDamageFeedback};
#endif
// reG2-3D: the GRAPHICS page's EFFECTS subpage: post effects and EXPLOSIONS (was the ADVANCED and EXPLOSIONS pages)
// reG2-3D: MOTION BLUR after BLOOM (the camera movement blurs the picture)
const Id kEffectsSettings[] = {kAmbientOcclusion, kBloom, kMotionBlur, kParticleEffects, kFireEffects, kGunEffects,
                               // reG2-3D (turn 1108): the bodies' physics of the 3D view
                               kPeopleGroup, kRagdoll, kBodyPhysics,
                               kExplosionGroup, kScorchMarks, kDebris, kBlastCloud};
#else
// reG2-3D (docs-3d/UPSTREAM-3D.md): SHADERS and RENDERER in the GRAPHICS page
const Id kGraphicsSettings[] = {kShaders3D, kRenderer3D, kHeadlights, kLightEffects};
const Id kDisplaySettings[] = {kScreenGroup, kFullScreen, kFrameLimit, kShowFps,
                               kHudGroup, kHudScale, kHudStyle, kFontStyle, kSafeArea};
// reG2-3D: the GRAPHICS page's EFFECTS subpage (no post effects without SDL): EXPLOSIONS only
const Id kEffectsSettings[] = {kExplosionGroup, kScorchMarks, kDebris, kBlastCloud};
#endif
const s32 kNumGraphicsSettings = sizeof(kGraphicsSettings) / sizeof(kGraphicsSettings[0]);
const s32 kNumEffectsSettings = sizeof(kEffectsSettings) / sizeof(kEffectsSettings[0]);
// reG2-3D: the GAME page's WORLD subpage: TIME OF DAY (its mode, cycle length, start time and clock) and WEATHER
// (the weather simulation on or off: sun, clouds, rain, storms, fog — port/src/weather.cpp)
const Id kWorldSettings[] = {kTimeOfDayGroup, kLighting,
#if defined(GTA2_PORT_SDL)
                             // reG2-3D: the cycle settings need SDL; 3D VIEW lives on the CAMERA page
                             kDayLength, kStartTime, kClock,
#endif
                             kWeatherGroup, kWeather, kWeatherKind, kWeatherFog};
const s32 kNumWorldSettings = sizeof(kWorldSettings) / sizeof(kWorldSettings[0]);
// reG2-3D: the CAMERA page: 3D VIEW (3D VIEW, CHASE CAMERA, CAMERA DISTANCE, DISTANCE AT SPEED, LOOK AHEAD) and
// 2D CAMERA (CAMERA ZOOM, CAR ZOOM, CAR CAMERA)
// reG2-3D (turn 806): the page's two groups say which view they move; 3D VIEW moved ahead of the 2D camera
const Id kCameraSettings[] = {kCamera3DGroup, kView3D, kFollowCamera, kCamDistance, kSpeedDistance, kLookAhead,
                              kCameraGroup, kTopDownLook, kZoom, kCarZoom, kCarCamera};
const s32 kNumCameraSettings = sizeof(kCameraSettings) / sizeof(kCameraSettings[0]);
// reG2-3D (PLAN-VR, turn 1104): the VIRTUAL REALITY page
const Id kVrSettings[] = {kVrView, kVrHeight, kVrComfort,
                          kVrMoveGroup, kVrTurn, kVrTurnSpeed, kVrMoveHand, kVrSticks, kVrRoomWalk,
                          kVrHandsGroup, kVrCarry, kVrHolster, kVrGrip, kVrReload, kVrCollision, kVrBlows, kVrSteer, kVrWheelTurn, kVrWheelDead, kVrRumble,
                          kHudGroup, kVrMessages, kVrLookedAt, kVrHudSize, kVrHudAway};
const s32 kNumVrSettings = sizeof(kVrSettings) / sizeof(kVrSettings[0]);
const s32 kNumDisplaySettings = sizeof(kDisplaySettings) / sizeof(kDisplaySettings[0]);
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO group (port/src/radio_dial.cpp, port/src/mixtape.cpp)
const Id kSoundSettings[] = {kSfxVolume, kMusicVolume, kRadioGroup, kRadioDial, kRadioStyle, kRadioRemember, kRadioOff,
                             kMixtapeSource, kMixtapeOrder};
#else
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO group (port/src/radio_dial.cpp, port/src/mixtape.cpp)
const Id kSoundSettings[] = {kSfxVolume, kMusicVolume, k3dSound, kRadioGroup, kRadioDial, kRadioStyle, kRadioRemember,
                             kRadioOff, kMixtapeSource, kMixtapeOrder};
#endif
const s32 kNumSoundSettings = sizeof(kSoundSettings) / sizeof(kSoundSettings[0]);

namespace
{
// reG2-3D: TIME OF DAY (the old LIGHTING row) and MODERN LIGHTING (the old SHADERS row; PIXEL LIGHTING merged into it)
const wchar_t* const kNames[kCount] = {L"SOUND EFFECTS", L"MUSIC", L"3D SOUND", L"TEXT SPEED", L"LANGUAGE",
                                       L"FULL SCREEN", L"BRIGHTNESS", L"TIME OF DAY", L"EXPLODING SCORES", L"FRAME LIMIT",
                                       L"TRUE COLOUR", L"BLOOM", L"PIXEL LIGHTING", L"CAR HEADLIGHTS",
                                       // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's CHASE CAMERA option
                                       L"VSYNC", L"DISPLAY MODE", L"CAMERA ZOOM", L"HUD SCALE", L"SAFE AREA", L"LIGHT EFFECTS", L"TEXTURE FILTERING", L"FONTS", L"ANTI-ALIASING", L"SHADOWS", L"MODE", L"CYCLE LENGTH", L"START TIME", L"CLOCK", L"CONTROLS", L"AIM CAMERA", L"CHASE CAMERA", L"STRAFE ANIMATION", L"VIBRATION", L"DUALSENSE", L"BLOOD", L"CHECK FOR UPDATES", L"SHOW FPS", L"SAVING", // reG2-3D (turn 848): DUALSENSE follows VIBRATION
                                       L"RETRY JOBS", L"FRENZY RESPAWN", L"INFINITE LIVES", L"AMBIENT OCCLUSION", L"FIRE EFFECTS", L"CROSSHAIR", L"MINIMAP", L"MINIMAP ONLY", L"MINIMAP STYLE", L"CAR CAMERA", L"CAR ZOOM", L"TOUCH CONTROLS", L"SIZE", L"OPACITY", L"CAR STEERING", L"ASPECT RATIO", L"GUN EFFECTS", L"BLOOD EFFECTS",
                                       // reG2-3D (docs-3d/UPSTREAM-3D.md): MODERN LIGHTING (SHADERS), RENDERER and 3D VIEW
                                       L"MODERN LIGHTING", L"3D VIEW", L"RENDERER", L"PATH TRACING",
                                       // reG2-3D: HUD STYLE
                                       L"HUD STYLE",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and JUMP ASSIST
                                       L"SPRINT", L"JUMP ASSIST",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE
                                       L"KEEP BODIES", L"BIGGER POOLS", L"LONGER BLOOD", L"FOOTPRINTS",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's camera extras
                                       L"CAMERA DISTANCE", L"DISTANCE AT SPEED", L"LOOK AHEAD",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER
                                       L"DYNAMIC WEATHER", L"WEATHER", L"FOG",
                                       // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM, the pointer's heading on foot
                                       L"MOUSE AIM",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS
                                       L"SCORCH MARKS", L"DEBRIS", L"BLAST CLOUD",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL and its slow motion
                                       L"WEAPON WHEEL", L"WHEEL SLOW MOTION",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL and MIXTAPE
                                       L"RADIO DIAL", L"RADIO TUNING", L"REMEMBER RADIO STATION", L"TURN RADIO OFF",
                                       L"MIXTAPE SOURCE", L"MIXTAPE ORDER",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL (compat/src/pad.cpp)
                                       L"ANALOGUE FEEL", L"STEER DEAD ZONE", L"STEER CURVE", L"PEDAL CURVE",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH (port/src/punch.cpp)
                                       L"PUNCH",
                                       // reG2-3D: MOTION BLUR (port/3D/pass3d.cpp)
                                       L"MOTION BLUR",
                                       // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PAD PICTURE (port/src/pad_layout.cpp)
                                       L"PAD PICTURE",
                                       // reG2-3D: GitHub #134, #218, #161
                                       L"MINIMAP SIZE", L"MINIMAP ZOOM", L"SPEEDOMETER", L"DAMAGE FLASH",
                                       // reG2-3D (turn 779): the reticle's own look
                                       L"RETICLE",
                                       // reG2-3D (turn 806): the 3D view's aiming
                                       // reG2-3D (turn 831): BULLET MAGNET (port/src/shot3d.cpp)
                                       L"AIM ASSIST", L"AIM ASSIST RANGE", L"AIM LEAD", L"AIM VIEW", L"3D SHOTS", L"BULLET MAGNET",
                                       // reG2-3D (upstream issue #278): AIMED SHOTS (port/src/twin_stick.cpp)
                                       L"AIMED SHOTS",
                                       // reG2-3D (turn 993): SEUKO MOD (the mod menu) and its native cheats' master switch
                                       L"MOD MENU", L"CHEATS",
                                       // reG2-3D: VEHICLE HANDLING (port/src/driving.cpp)
                                       L"VEHICLE HANDLING",
                                       // reG2-3D (turn 1011): MENU STYLE (menu_shell.hpp)
                                       L"MENU STYLE",
                                       // reG2-3D (turn 1047): QUALITY (port/3D/device_tier.cpp)
                                       L"QUALITY",
                                       // reG2-3D (turn 1050): ANALOGUE WALK (port/src/playextras.cpp)
                                       L"ANALOGUE WALK",
                                       // reG2-3D: the PAD page's INVERT Y and PEDALS
                                       L"INVERT Y", L"PEDALS",
                                       // reG2-3D: RENDER SCALE (port/3D/pass3d.cpp)
                                       L"RENDER SCALE",
                                       // reG2-3D (turn 1065): CHARACTER MODEL (port/3D/ped_looks.hpp)
                                       L"CHARACTER MODEL",
                                       // reG2-3D (PLAN-VR): the VIRTUAL REALITY group
                                       L"VR TURN", L"VR RELOAD", L"VR COMFORT",
                                       // reG2-3D (PLAN-VR, turn 1104)
                                       L"EYE HEIGHT", L"TURN SPEED", L"WALK DIRECTION", L"MOVE STICK", L"ROOM WALK",
                                       L"WEAPONS CARRIED", L"HOLSTER", L"GRIP BUTTON", L"HAND COLLISION", L"REAL PUNCHES",
                                       L"STEERING WHEEL", L"CONTROLLER RUMBLE", L"HUD SIZE", L"HUD DISTANCE",
                                       // reG2-3D (turn 1108): the bodies' physics (port/3D/ped_physics.hpp)
                                       L"RAGDOLL", L"BODY PHYSICS",
                                       // reG2-3D (PLAN-VR, turn 1116)
                                       L"WHEEL TURN",
                                       // reG2-3D (PLAN-VR, turn 1119)
                                       L"LOOKED-AT PICTURE",
                                       // reG2-3D (PLAN-VR, turn 1124)
                                       L"VR VIEW",
                                       // reG2-3D (turn 1155)
                                       L"TOP-DOWN LOOK",
                                       // reG2-3D (PLAN-VR, turn 1164)
                                       L"WHEEL DEAD ZONE",
                                       // reG2-3D (PLAN-VR, turn 1165)
                                       L"MESSAGES",
                                       // reG2-3D (turn 1167)
                                       L"PARTICLE EFFECTS"};
// reG2-3D: the group titles in the order of the group ids above; TIME became the TIME OF DAY group's title (the row
// TIME OF DAY is the lighting mode), GORE is BLOOD & GORE with the merged BLOOD option
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): RADIO is the SOUND page's group of the RADIO DIAL and MIXTAPE
const wchar_t* const kGroupNames[kGroupsEnd - kCount - 1] = {L"SAVES", L"DIFFICULTY", L"TIME", L"LIGHTING", L"IMAGE", L"SCREEN", L"VIEW", L"HUD", L"TOUCH SCREEN", L"PLAY", L"BLOOD AND GORE", L"EXPLOSIONS",
                                                             // reG2-3D (turn 806): the CAMERA page's two groups name the views they move
                                                             L"2D CAMERA", L"3D VIEW", L"WEATHER", L"RADIO",
                                                             // reG2-3D (turn 806): the CONTROLS page's AIMING and PAD groups, the DISPLAY page's MINIMAP group
                                                             L"AIMING", L"PAD", L"MINIMAP",
                                                             // reG2-3D (turn 993): the GAME page's SEUKO MOD group
                                                             L"SEUKO MOD",
                                                             // reG2-3D (PLAN-VR)
                                                             L"MOVEMENT", L"HANDS AND WEAPONS",
                                                             // reG2-3D (turn 1108)
                                                             L"PEOPLE"};

struct Language
{
    char mCode;
    const wchar_t* mName;
};
const Language kLanguages[] = {{'e', L"ENGLISH"}, {'f', L"FRANCAIS"}, {'g', L"DEUTSCH"}, {'i', L"ITALIANO"}, {'s', L"ESPANOL"}};
const s32 kNumLanguages = sizeof(kLanguages) / sizeof(kLanguages[0]);
// The game's languages, then the port's (PortLanguages) from kNumLanguages on.
const s32 kNumAllLanguages = kNumLanguages + PortLanguages::kLanguageCount;

const wchar_t* const kTextSpeeds[] = {L"VERY FAST", L"FAST", L"NORMAL", L"SLOW", L"VERY SLOW"};
const s32 kMaxFpsValues[] = {30, 60, 120, 144, 240, 0};
const s32 kNumMaxFpsValues = sizeof(kMaxFpsValues) / sizeof(kMaxFpsValues[0]);
// reG2-3D: a phone's FRAME LIMIT: 30, 60 or the screen's own rate (0)
const s32 kPhoneMaxFpsValues[] = {30, 60, 0};
const s32 kNumPhoneMaxFpsValues = sizeof(kPhoneMaxFpsValues) / sizeof(kPhoneMaxFpsValues[0]);
// reG2-3D: RENDER SCALE; the 0 (AUTO) only where the 3D picture's size adapts by itself
const s32 kRenderScales[] = {0, 50, 75, 100};
const s32 kNumRenderScales = sizeof(kRenderScales) / sizeof(kRenderScales[0]);
const wchar_t* const kTextureFilters[] = {L"BILINEAR", L"ANISOTROPIC", L"PIXELATED", L"SHARP BILINEAR"};
// The gl_texture_filter value of each; a stored 1 (trilinear) shows as anisotropic.
const s32 kTextureFilterValues[] = {0, 2, 3, 4};
const s32 kNumTextureFilters = sizeof(kTextureFilters) / sizeof(kTextureFilters[0]);
// In the order of PortMinimap's kSkins (minimap.cpp).
const wchar_t* const kMinimapSkins[] = {L"SCANNER", L"RADAR"};
const s32 kNumMinimapSkins = sizeof(kMinimapSkins) / sizeof(kMinimapSkins[0]);
// reG2-3D: HUD STYLE in the order of PortSettings::HudStyleNew (settings.hpp kHudStyle).
// reG2-3D: HYBRID is CLASSIC in the top-down view and NEW in the 3D view.
const wchar_t* const kHudStyles[] = {L"CLASSIC", L"NEW", L"HYBRID"};
// reG2-3D (turn 741): CONTROLS: CLASSIC, TWIN STICK and HYBRID (keyboard and mouse: mouse aim; gamepad: twin stick).
enum Controls
{
    kControlsClassic,
    kControlsTwinStick,
    kControlsHybrid,
    kNumControls
};
const wchar_t* const kControlModes[] = {L"CLASSIC", L"TWIN STICK", L"HYBRID"};
// reG2-3D (turn 806): AIM ASSIST RANGE: how far the assist reaches and how wide its cone is
const wchar_t* const kAimAssistRanges[] = {L"CLOSE", L"NORMAL", L"FAR"};
const s32 kNumHudStyles = sizeof(kHudStyles) / sizeof(kHudStyles[0]);
// In the order of PortCarCameraMode.
const wchar_t* const kCarCameras[] = {L"ORIGINAL", L"CENTRED", L"LOCKED"};
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): FOOTPRINTS' modes
const wchar_t* const kSaveSystems[] = {L"CHURCH ONLY", L"AUTOSAVE", L"SAVE ANYWHERE"}; // turn 1214, by SaveSystem
const wchar_t* const kFootprintModes[] = {L"OFF", L"PLAYER", L"NPC", L"ALL"};
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS' DEBRIS amounts and BLAST CLOUD styles
const wchar_t* const kDebrisAmounts[] = {L"OFF", L"FEW", L"MANY"};
const wchar_t* const kBlastCloudStyles[] = {L"OFF", L"COLUMN", L"MUSHROOM", L"PLUME", L"RANDOM"};
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL's tuning styles and MIXTAPE's orders
const wchar_t* const kRadioStyles[] = {L"KNOB", L"LIST"};
const wchar_t* const kMixtapeOrders[] = {L"ALBUMS", L"SHUFFLE"};
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL's presets (the rat port's SMOOTH / SNAPPY / HEAVY numbers,
// our own ORIGINAL for what the port did before) and the steps the numbers go in
const wchar_t* const kAnalogFeels[] = {L"ORIGINAL", L"SMOOTH", L"SNAPPY", L"HEAVY", L"CUSTOM"};
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PAD PICTURE: AUTO draws the pad at hand (compat/src/pad.cpp port_PadKind)
const wchar_t* const kPadPictures[] = {L"AUTO", L"XBOX", L"PLAYSTATION", L"NINTENDO"};
// reG2-3D: PEDALS (compat/src/pad.cpp)
const wchar_t* const kPedalModes[] = {L"TRIGGERS", L"FACE BUTTONS"};
// reG2-3D (turn 1072): CHARACTER MODEL (turn 1065: OUTFIT, VEST or JACKET)
const wchar_t* const kOutfits[] = {L"CLASSIC", L"NEW"};
const s32 kFeelDead[] = {25, 10, 8, 12};    // the steering's dead zone, percent of the stick's travel
const s32 kFeelCurve[] = {10, 16, 12, 20};  // the steering's curve, tenths
const s32 kSteerDeads[] = {4, 6, 8, 10, 12, 14, 16, 18, 20, 25}; // 25 % is ORIGINAL's (the port's old 8192 of 32767)
const s32 kNumSteerDeads = static_cast<s32>(sizeof(kSteerDeads) / sizeof(kSteerDeads[0]));
const s32 kSteerCurves[] = {10, 12, 14, 16, 18, 20, 24, 30};
const s32 kNumSteerCurves = static_cast<s32>(sizeof(kSteerCurves) / sizeof(kSteerCurves[0]));
const s32 kPedalCurves[] = {10, 12, 14, 16, 18, 20, 22, 24};
const s32 kNumPedalCurves = static_cast<s32>(sizeof(kPedalCurves) / sizeof(kPedalCurves[0]));
const s32 kNumCarCameras = sizeof(kCarCameras) / sizeof(kCarCameras[0]);
// In the order of port_aspect_ratio's values (video_port.cpp's FitAspect).
const wchar_t* const kAspectRatios[] = {L"AUTO", L"4:3", L"16:10", L"16:9", L"21:9"};
const s32 kNumAspectRatios = sizeof(kAspectRatios) / sizeof(kAspectRatios[0]);
const s32 kMsaaValues[] = {0, 2, 4, 8};
const s32 kNumMsaaValues = sizeof(kMsaaValues) / sizeof(kMsaaValues[0]);

// A text of the port's menus: a key of the game's text table, or the text in French, German, Italian
// and Spanish (Latin-1 letters, uppercase as the game writes them), many from GTA2 Manager's data\bob_?.gxt, and its key
// in the port's languages' <code>_ui.txt (PortLanguages::OwnText).
struct Translation
{
    const wchar_t* mEnglish;
    const char* mGameKey;
    const char* mPortKey;
    const wchar_t* mText[4];
};
const Translation kTranslations[] = {
    {L"OPTIONS", "options", NULL, {}},
    {L"BACK", "back", NULL, {}},
    {L"CANCEL", NULL, "r2_001", {L"ANNULER", L"ABBRECHEN", L"ANNULLA", L"CANCELAR"}},
    {L"ESC", "esc_i", NULL, {}},
    {L"UP", "up_i", NULL, {}},
    {L"DOWN", "down_i", NULL, {}},
    {L"LEFT", "left_i", NULL, {}},
    {L"RIGHT", "right_i", NULL, {}},
    {L"FAST", "psxfast", NULL, {}},
    {L"NORMAL", "psxnorm", NULL, {}},
    {L"SLOW", "psxslow", NULL, {}},
    {L"RESUME", "psxret", NULL, {}},
    {L"QUIT GAME", "psxquit", NULL, {}},
    {L"KEY %d", NULL, "r2_002", {L"TOUCHE %d", L"TASTE %d", L"TASTO %d", L"TECLA %d"}},
    {L"ENTER", NULL, "r2_003", {L"ENTREE", L"EINGABE", L"INVIO", L"INTRO"}},
    {L"SELECT", NULL, "r2_004", {L"CHOISIR", L"WÄHLEN", L"SCEGLI", L"ELEGIR"}},
    {L"STYLE", NULL, "r2_005", {L"STYLE", L"STIL", L"STILE", L"ESTILO"}},
    {L"VERY FAST", NULL, "r2_006", {L"TRES RAPIDE", L"SEHR SCHNELL", L"MOLTO VELOCE", L"MUY RÁPIDA"}},
    {L"VERY SLOW", NULL, "r2_007", {L"TRES LENTE", L"SEHR LANGSAM", L"MOLTO LENTA", L"MUY LENTA"}},
    {L"SOUND EFFECTS", NULL, "r2_008", {L"EFFETS SONORES", L"SOUNDEFFEKTE", L"EFFETTI SONORI", L"EFECTOS SONOROS"}},
    {L"MUSIC", NULL, "r2_009", {L"MUSIQUE", L"MUSIK", L"MUSICA", L"MÚSICA"}},
    {L"3D SOUND", NULL, "r2_010", {L"SON 3D", L"3D-SOUND", L"SUONO 3D", L"SONIDO 3D"}},
    {L"TEXT SPEED", NULL, "r2_011", {L"VITESSE TEXTE", L"TEXTTEMPO", L"VELOCITÀ TESTO", L"VELOCIDAD TEXTO"}},
    {L"LANGUAGE", NULL, "r2_012", {L"LANGUE", L"SPRACHE", L"LINGUA", L"IDIOMA"}},
    {L"DISPLAY", NULL, "r2_013", {L"AFFICHAGE", L"ANZEIGE", L"SCHERMO", L"PANTALLA"}},
    {L"FULL SCREEN", NULL, "r2_014", {L"PLEIN ECRAN", L"VOLLBILD", L"SCHERMO INTERO", L"PANTALLA COMPLETA"}},
    {L"BRIGHTNESS", NULL, "r2_015", {L"VALEUR GAMMA", L"GAMMA-WERT", L"VALORE GAMMA", L"VALOR GAMMA"}},
    {L"LIGHTING", NULL, "r2_016", {L"ECLAIRAGE", L"LICHT", L"ILLUMINAZIONE", L"LUCES"}},
    {L"DUSK", NULL, "r2_017", {L"CREPUSCULE", L"DÄMMERUNG", L"CREPUSCOLO", L"ATARDECER"}},
    {L"NOON", NULL, "r2_018", {L"MIDI", L"MITTAG", L"MEZZOGIORNO", L"MEDIODÍA"}},
    {L"DAY-NIGHT CYCLE", NULL, "r2_019", {L"CYCLE JOUR-NUIT", L"TAG-NACHT-ZYKLUS", L"CICLO GIORNO-NOTTE", L"CICLO DÍA-NOCHE"}},
    {L"CYCLE LENGTH", NULL, "r2_020", {L"DUREE DU CYCLE", L"ZYKLUSDAUER", L"DURATA CICLO", L"DURACIÓN CICLO"}},
    {L"START TIME", NULL, "r2_021", {L"HEURE DE DEPART", L"STARTZEIT", L"ORA INIZIALE", L"HORA INICIAL"}},
    {L"CLOCK", NULL, "r2_022", {L"HORLOGE", L"UHR", L"OROLOGIO", L"RELOJ"}},
    {L"EXPLODING SCORES", NULL, "r2_023", {L"SCORES EXPLOSIFS", L"PUNKTE-EXPLOSION", L"PUNTI ESPLOSIVI", L"PUNTOS EXPLOSIVOS"}},
    {L"BLOOD", NULL, "r2_024", {L"SANG", L"BLUT", L"SANGUE", L"SANGRE"}},
    {L"MULTIPLAYER", NULL, "r2_025", {L"MULTIJOUEUR", L"MEHRSPIELER", L"MULTIGIOCATORE", L"MULTIJUGADOR"}},
    {L"SOON", NULL, "r2_026", {L"BIENTOT", L"BALD", L"PRESTO", L"PRONTO"}},
    {L"CHECK FOR UPDATES", NULL, "r2_027", {L"MISES A JOUR", L"UPDATES SUCHEN", L"AGGIORNAMENTI", L"ACTUALIZACIONES"}},
    {L"AUTOSAVE", NULL, "r2_028", {L"SAUVEGARDE AUTO", L"AUTOSPEICHERN", L"SALVATAGGIO AUTO", L"GUARDADO AUTO"}},
    {L"CHURCH ONLY", NULL, "r2_814", {L"EGLISE SEULE", L"NUR KIRCHE", L"SOLO CHIESA", L"SOLO IGLESIA"}},
    {L"SAVE AT THE CHURCH, AS IN THE ORIGINAL", NULL, "r2_815",
     {L"SAUVEGARDE A L'EGLISE, COMME DANS L'ORIGINAL", L"SPEICHERN IN DER KIRCHE, WIE IM ORIGINAL", L"SALVA IN CHIESA, COME NELL'ORIGINALE",
      L"GUARDA EN LA IGLESIA, COMO EN EL ORIGINAL"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE ANYWHERE's texts
    {L"SAVE ANYWHERE", NULL, "r2_344", {L"SAUVEGARDE LIBRE", L"FREIES SPEICHERN", L"SALVA LIBERA", L"GUARDAR LIBRE"}},
    {L"SAVE GAME", NULL, "r2_345", {L"SAUVEGARDER", L"SPEICHERN", L"SALVA", L"GUARDAR"}},
    {L"SAVED", NULL, "r2_346", {L"SAUVEGARDE", L"GESPEICHERT", L"SALVATO", L"GUARDADO"}},
    {L"EMPTY", NULL, "r2_347", {L"VIDE", L"LEER", L"VUOTO", L"VACÍO"}},
    {L"SLOT %d  %ls", NULL, "r2_348", {L"EMPLACEMENT %d  %ls", L"PLATZ %d  %ls", L"SLOT %d  %ls", L"RANURA %d  %ls"}},
    {L"SLOT %d", NULL, "r2_349", {L"EMPLACEMENT %d", L"PLATZ %d", L"SLOT %d", L"RANURA %d"}},
    {L"NOT IN A CAR", NULL, "r2_350", {L"PAS EN VOITURE", L"NICHT IM AUTO", L"NON IN AUTO", L"NO EN COCHE"}},
    {L"NOT WHILE WANTED", NULL, "r2_351", {L"PAS RECHERCHE", L"NICHT GESUCHT", L"NON RICERCATO", L"NO BUSCADO"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and JUMP ASSIST's texts
    {L"SPRINT", NULL, "r2_352", {L"SPRINT", L"SPRINT", L"SPRINT", L"SPRINT"}},
    {L"HOLD SPRINT TO RUN FASTER UNTIL THE STAMINA BAR RUNS OUT", NULL, "r2_353",
     {L"MAINTENIR SPRINT POUR COURIR PLUS VITE JUSQU'A EPUISEMENT DE LA BARRE D'ENDURANCE",
      L"SPRINT HALTEN: SCHNELLER LAUFEN, BIS DIE AUSDAUERLEISTE LEER IST",
      L"TIENI SPRINT PER CORRERE PIU VELOCE FINO ALLA FINE DELLA BARRA DI RESISTENZA",
      L"MANTEN SPRINT PARA CORRER MÁS RÁPIDO HASTA AGOTAR LA BARRA DE RESISTENCIA"}},
    {L"JUMP ASSIST", NULL, "r2_354", {L"AIDE AU SAUT", L"SPRUNGHILFE", L"AIUTO AL SALTO", L"AYUDA AL SALTO"}},
    {L"EVERY JUMP GOES A LITTLE FURTHER", NULL, "r2_355",
     {L"CHAQUE SAUT VA UN PEU PLUS LOIN", L"JEDER SPRUNG GEHT ETWAS WEITER", L"OGNI SALTO ARRIVA UN PO' PIÙ LONTANO",
      L"CADA SALTO LLEGA UN POCO MÁS LEJOS"}},
    // reG2-3D (turn 1050): ANALOGUE WALK's texts
    {L"ANALOGUE WALK", NULL, "r2_601", {L"MARCHE ANALOGIQUE", L"ANALOGES GEHEN", L"CAMMINATA ANALOGICA", L"ANDAR ANALÓGICO"}},
    {L"THE LEFT STICK SETS THE PACE ON FOOT: A LITTLE WALKS, ALL THE WAY RUNS", NULL, "r2_602",
     {L"LE STICK GAUCHE RÈGLE L'ALLURE À PIED: UN PEU POUR MARCHER, À FOND POUR COURIR",
      L"DER LINKE STICK BESTIMMT DAS TEMPO ZU FUSS: LEICHT GEHT, GANZ GEDRÜCKT RENNT",
      L"LA LEVETTA SINISTRA REGOLA IL PASSO A PIEDI: POCO CAMMINA, A FONDO CORRE",
      L"EL STICK IZQUIERDO MARCA EL PASO A PIE: UN POCO ANDA, A FONDO CORRE"}},
    // reG2-3D (turn 1072): CHARACTER MODEL's texts; its values are CLASSIC and NEW (r2_197, r2_506)
    {L"CHARACTER MODEL", NULL, "r2_603", {L"PERSONNAGE", L"FIGUR", L"PERSONAGGIO", L"PERSONAJE"}},
    {L"YOU IN THE 3D VIEW: CLASSIC IN A VEST, NEW IN A JACKET", NULL, "r2_606",
     {L"VOUS DANS LA VUE 3D : CLASSIQUE EN GILET, NOUVEAU EN BLOUSON", L"DU IN DER 3D-ANSICHT: KLASSISCH MIT WESTE, NEU MIT JACKE",
      L"TU NELLA VISTA 3D: CLASSICO COL GILET, NUOVO CON LA GIACCA", L"TÚ EN LA VISTA 3D: CLÁSICO CON CHALECO, NUEVO CON CHAQUETA"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's texts
    {L"GORE", NULL, "r2_356", {L"GORE", L"BLUT", L"GORE", L"SANGRE"}},
    // reG2-3D: the ADVANCED page and its EFFECTS group
    {L"ADVANCED", NULL, "r2_389", {L"AVANCÉ", L"ERWEITERT", L"AVANZATE", L"AVANZADO"}},
    {L"EFFECTS", NULL, "r2_390", {L"EFFETS", L"EFFEKTE", L"EFFETTI", L"EFECTOS"}},
    {L"KEEP BODIES", NULL, "r2_357", {L"GARDER LES CORPS", L"LEICHEN BLEIBEN", L"TIENI I CORPI", L"CONSERVAR CUERPOS"}},
    {L"THE DEAD STAY WHILE YOU ARE NEAR, FORTY AT MOST", NULL, "r2_358",
     {L"LES MORTS RESTENT QUAND TU ES PRES, QUARANTE AU PLUS",
      L"DIE TOTEN BLEIBEN, SOLANGE DU NAH BIST, HÖCHSTENS VIERZIG",
      L"I MORTI RESTANO QUANDO SEI VICINO, AL MASSIMO QUARANTA",
      L"LOS MUERTOS SE QUEDAN SI ESTÁS CERCA, CUARENTA COMO MÁXIMO"}},
    {L"BIGGER POOLS", NULL, "r2_359", {L"PLUS GRANDES FLACHES", L"GRÖSSERE LACHEN", L"POZZANGHERE PIÙ GRANDI", L"CHARCO GRANDE"}},
    {L"THE SHARE OF POOLS OF BLOOD DRAWN BIGGER", NULL, "r2_360",
     {L"LA PART DES FLACHES DE SANG DESSINEES PLUS GRANDES", L"DER ANTEIL DER BLUTLACHEN, DER GRÖSSER GEZEICHNET WIRD",
      L"LA QUOTA DI POZZANGHERE DI SANGUE DISEGNATE PIÙ GRANDI", L"LA PARTE DE CHARCO DE SANGRE DIBUJADA MÁS GRANDE"}},
    {L"LONGER BLOOD", NULL, "r2_361", {L"SANG PLUS LONG", L"LÄNGERES BLUT", L"SANGUE PIÙ DURATURO", L"SANGRE MÁS LARGA"}},
    {L"POOLS OF BLOOD LAST TWICE AS LONG AND DRY TO A STAIN", NULL, "r2_362",
     {L"LES FLACHES DE SANG DURENT DEUX FOIS PLUS LONGTEMPS ET SECHENT EN TACHE",
      L"BLUTLACHEN HALTEN DOPPELT SO LANG UND TROCKNEN ZU EINEM FLECK",
      L"LE POZZANGHERE DI SANGUE DURANO IL DOPPIO E SI ASCIUGANO IN UNA MACCHIA",
      L"LOS CHARCOS DE SANGRE DURAN EL DOBLE Y SE SECAN EN UNA MANCHA"}},
    {L"FOOTPRINTS", NULL, "r2_363", {L"EMPREINTES", L"FUSSPUREN", L"IMPRONTE", L"HUELLAS"}},
    {L"WHO LEAVES BLOODY FOOTPRINTS THROUGH A POOL", NULL, "r2_364",
     {L"QUI LAISSE DES EMPREINTES SANGLANTES DANS UNE FLACHE", L"WER DURCH EINE LACHE BLUTIGE FUSSPUREN HINTERLÄSST",
      L"CHI LASCIA IMPRONTE INSANGUINATE IN UNA POZZANGHERA", L"QUIÉN DEJA HUELLAS DE SANGRE EN UN CHARCO"}},
    {L"NPC", NULL, "r2_365", {L"PNJ", L"NPCS", L"NPC", L"NPC"}},
    {L"ALL", NULL, "r2_366", {L"TOUS", L"ALLE", L"TUTTI", L"TODOS"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's camera extras
    {L"CAMERA DISTANCE", NULL, "r2_367", {L"DISTANCE DE CAMERA", L"KAMERAABSTAND", L"DISTANZA CAMERA", L"DISTANCIA DE CÁMARA"}},
    {L"THE 3D VIEW'S DISTANCE FROM THE CHARACTER, IN PERCENT", NULL, "r2_368",
     {L"LA DISTANCE DE LA VUE 3D AU PERSONNAGE, EN POURCENT", L"DER ABSTAND DER 3D-ANSICHT ZUR FIGUR, IN PROZENT",
      L"LA DISTANZA DELLA VISTA 3D DAL PERSONAGGIO, IN PERCENTO", L"LA DISTANCIA DE LA VISTA 3D AL PERSONAJE, EN POR CIENTO"}},
    {L"DISTANCE AT SPEED", NULL, "r2_369", {L"DISTANCE A VITESSE", L"ABSTAND BEI TEMPO", L"DISTANZA IN VELOCITÀ", L"DISTANCIA A VELOCIDAD"}},
    {L"IN A CAR THE 3D VIEW PULLS BACK AS THE CAR GOES FASTER", NULL, "r2_370",
     {L"EN VOITURE LA VUE 3D RECULE QUAND LA VOITURE ACCELERE", L"IM AUTO GEHT DIE 3D-ANSICHT MIT DEM TEMPO ZURÜCK",
      L"IN AUTO LA VISTA 3D SI ALLONTANA QUANDO L'AUTO VA PIÙ VELOCE", L"EN COCHE LA VISTA 3D SE ALEJA CUANDO EL COCHE ACELERA"}},
    {L"LOOK AHEAD", NULL, "r2_371", {L"REGARDER DEVANT", L"VORAUSSCHAU", L"GUARDA AVANTI", L"MIRAR ADELANTE"}},
    {L"IN A CAR THE 3D VIEW LOOKS AHEAD OF THE CAR AS IT GOES FASTER", NULL, "r2_372",
     {L"EN VOITURE LA VUE 3D REGARDE DEVANT LA VOITURE QUAND ELLE ACCELERE",
      L"IM AUTO SCHAUT DIE 3D-ANSICHT MIT DEM TEMPO VORAUS",
      L"IN AUTO LA VISTA 3D GUARDA AVANTI ALL'AUTO QUANDO VA PIÙ VELOCE",
      L"EN COCHE LA VISTA 3D MIRA DELANTE DEL COCHE CUANDO ACELERA"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER's text (the whole simulation on or off)
    {L"WEATHER", NULL, "r2_373", {L"MÉTÉO", L"WETTER", L"METEO", L"CLIMA"}},
    {L"THE WEATHER RUNS BY ITSELF: SUN, CLOUDS, RAIN, THUNDERSTORMS AND FOG CHANGE SMOOTHLY THROUGH THE DAY", NULL,
     "r2_382",
     {L"LA MÉTÉO ÉVOLUE D'ELLE-MÊME : SOLEIL, NUAGES, PLUIE, ORAGES ET BROUILLARD CHANGENT EN DOUCEUR AU FIL DE LA JOURNÉE",
      L"DAS WETTER LÄUFT VON SELBST: SONNE, WOLKEN, REGEN, GEWITTER UND NEBEL WECHSELN SANFT IM TAGESVERLAUF",
      L"IL METEO CAMBIA DA SOLO: SOLE, NUVOLE, PIOGGIA, TEMPORALI E NEBBIA SI ALTERNANO DOLCEMENTE NELLA GIORNATA",
      L"EL TIEMPO EVOLUCIONA SOLO: SOL, NUBES, LLUVIA, TORMENTAS Y NIEBLA CAMBIAN SUAVEMENTE A LO LARGO DEL DÍA"}},
    {L"AFTER EACH JOB OR FRENZY; SAVE GAME IN THE PAUSE MENU AT ANY TIME", NULL, "r2_029",
     {L"APRES CHAQUE MISSION OU FRENESIE; SAUVEGARDER DANS LE MENU PAUSE A TOUT MOMENT", L"NACH AUFTRAG ODER AMOKLAUF; SPEICHERN IM PAUSENMENÜ JEDERZEIT",
      L"DOPO OGNI MISSIONE O FRENESIA; SALVA NEL MENU DI PAUSA IN OGNI MOMENTO", L"TRAS CADA MISIÓN O FRENESÍ; GUARDAR EN EL MENÚ DE PAUSA EN TODO MOMENTO"}},
    {L"SAVE AND QUIT", NULL, "r2_031", {L"SAUVER ET QUITTER", L"SPEICHERN UND BEENDEN", L"SALVA ED ESCI", L"GUARDAR Y SALIR"}},
    {L"QUIT", NULL, "r2_032", {L"QUITTER", L"BEENDEN", L"ESCI", L"SALIR"}},
    {L"NOT DURING A JOB OR FRENZY", NULL, "r2_033",
     {L"PAS PENDANT UNE MISSION OU FRENESIE", L"NICHT WÄHREND AUFTRAG ODER AMOKLAUF", L"NON DURANTE MISSIONI O FRENESIE",
      L"NO DURANTE MISIONES O FRENESÍES"}},
    {L"NOT NOW", NULL, "r2_035", {L"PAS MAINTENANT", L"NICHT JETZT", L"NON ORA", L"AHORA NO"}},
    {L"NOT HERE", NULL, "r2_036", {L"PAS ICI", L"NICHT HIER", L"NON QUI", L"AQUÍ NO"}},
    {L"YOUR %ls AUTOSAVE WILL BE REPLACED", NULL, "r2_037",
     {L"VOTRE SAUVEGARDE AUTO DE %ls SERA REMPLACEE", L"DEIN AUTOSPEICHERSTAND VON %ls WIRD ERSETZT",
      L"IL TUO SALVATAGGIO AUTO DI %ls SARÀ SOSTITUITO", L"TU GUARDADO AUTO DE %ls SERÁ REEMPLAZADO"}},
    {L"SAVES", NULL, "r2_039", {L"SAUVEGARDES", L"SPEICHERN", L"SALVATAGGI", L"GUARDADO"}},
    {L"DIFFICULTY", NULL, "r2_040", {L"DIFFICULTE", L"SCHWIERIGKEIT", L"DIFFICOLTÀ", L"DIFICULTAD"}},
    {L"TIME OF DAY", NULL, "r2_041", {L"HEURE DU JOUR", L"TAGESZEIT", L"ORA DEL GIORNO", L"HORA DEL DÍA"}},
    {L"IMAGE", NULL, "r2_042", {L"IMAGE", L"BILD", L"IMMAGINE", L"IMAGEN"}},
    {L"SCREEN", NULL, "r2_043", {L"ECRAN", L"BILDSCHIRM", L"SCHERMO", L"PANTALLA"}},
    {L"VIEW", NULL, "r2_044", {L"VUE", L"ANSICHT", L"VISTA", L"VISTA"}},
    {L"HUD", NULL, "r2_045", {L"HUD", L"HUD", L"HUD", L"HUD"}},
    {L"POINTS BURST OUT WHERE THEY ARE SCORED", NULL, "r2_046",
     {L"LES POINTS EXPLOSENT LA OU ILS SONT MARQUES", L"PUNKTE ZERPLATZEN DORT, WO SIE ERZIELT WERDEN",
      L"I PUNTI ESPLODONO DOVE VENGONO FATTI", L"LOS PUNTOS ESTALLAN DONDE SE CONSIGUEN"}},
    {L"SOUNDS PLACED AROUND YOU, WITH THE ECHO OF THE PLACE", NULL, "r2_048",
     {L"SONS PLACES AUTOUR DE VOUS, AVEC L'ECHO DU LIEU", L"KLÄNGE RUND UM DICH, MIT DEM HALL DES ORTES",
      L"SUONI DISPOSTI INTORNO A TE, CON L'ECO DEL LUOGO", L"SONIDOS A TU ALREDEDOR, CON EL ECO DEL LUGAR"}},
    {L"BROAD DAYLIGHT, WITHOUT LIGHTS", NULL, "r2_050",
     {L"PLEIN JOUR, SANS LUMIERES", L"HELLER TAG, OHNE LICHTER", L"PIENO GIORNO, SENZA LUCI", L"PLENO DÍA, SIN LUCES"}},
    {L"THE ORIGINAL'S EVENING LIGHT, STREET LIGHTS ON", NULL, "r2_052",
     {L"LA LUMIERE DU SOIR DE L'ORIGINAL, LAMPADAIRES ALLUMES", L"DAS ABENDLICHT DES ORIGINALS, MIT STRASSENLATERNEN",
      L"LA LUCE SERALE DELL'ORIGINALE, LAMPIONI ACCESI", L"LA LUZ DE TARDE DEL ORIGINAL, FAROLAS ENCENDIDAS"}},
    {L"DAY, DUSK, NIGHT AND DAWN GO BY AS YOU PLAY", NULL, "r2_054",
     {L"JOUR, CREPUSCULE, NUIT ET AUBE DEFILENT EN JOUANT", L"TAG, DÄMMERUNG, NACHT UND MORGEN ZIEHEN VORBEI",
      L"GIORNO, CREPUSCOLO, NOTTE E ALBA SCORRONO GIOCANDO", L"DÍA, ATARDECER, NOCHE Y ALBA PASAN MIENTRAS JUEGAS"}},
    {L"REAL MINUTES FOR A WHOLE DAY AND NIGHT", NULL, "r2_056",
     {L"MINUTES REELLES POUR UN JOUR ET UNE NUIT", L"ECHTE MINUTEN FÜR EINEN TAG UND EINE NACHT",
      L"MINUTI REALI PER UN GIORNO E UNA NOTTE", L"MINUTOS REALES PARA UN DÍA Y UNA NOCHE"}},
    {L"THE HOUR A LEVEL STARTS AT", NULL, "r2_058",
     {L"L'HEURE A LAQUELLE UN NIVEAU COMMENCE", L"DIE UHRZEIT, ZU DER EIN LEVEL BEGINNT", L"L'ORA IN CUI INIZIA UN LIVELLO",
      L"LA HORA A LA QUE EMPIEZA UN NIVEL"}},
    {L"THE ORIGINAL'S PACE: A FRAME FOR EACH GAME STEP", NULL, "r2_060",
     {L"LE RYTHME DE L'ORIGINAL : UNE IMAGE PAR PAS DE JEU", L"DAS TEMPO DES ORIGINALS: EIN BILD PRO SPIELSCHRITT",
      L"IL RITMO DELL'ORIGINALE: UN FOTOGRAMMA PER PASSO DI GIOCO", L"EL RITMO DEL ORIGINAL: UNA IMAGEN POR PASO DE JUEGO"}},
    {L"FRAMES BETWEEN THE GAME'S 30 STEPS A SECOND, INTERPOLATED", NULL, "r2_062",
     {L"IMAGES INTERPOLEES ENTRE LES 30 PAS PAR SECONDE DU JEU", L"INTERPOLIERTE BILDER ZWISCHEN DEN 30 SCHRITTEN PRO SEKUNDE",
      L"FOTOGRAMMI INTERPOLATI TRA I 30 PASSI AL SECONDO DEL GIOCO", L"IMÁGENES INTERPOLADAS ENTRE LOS 30 PASOS POR SEGUNDO DEL JUEGO"}},
    {L"THE HUD'S DISTANCE FROM THE SCREEN'S EDGES, IN PERCENT", NULL, "r2_064",
     {L"MARGE DU HUD AUX BORDS DE L'ECRAN, EN POUR CENT", L"ABSTAND DES HUD ZUM BILDSCHIRMRAND, IN PROZENT",
      L"DISTANZA DELL'HUD DAI BORDI DELLO SCHERMO, IN PERCENTUALE", L"MARGEN DEL HUD CON LOS BORDES DE LA PANTALLA, EN PORCENTAJE"}},
    {L"ON FOOT: WALK, AND AIM WITH THE MOUSE OR RIGHT STICK", NULL, "r2_066",
     {L"A PIED : MARCHEZ, ET VISEZ A LA SOURIS OU AU STICK DROIT", L"ZU FUSS: GEHEN, UND MIT MAUS ODER RECHTEM STICK ZIELEN",
      L"A PIEDI: CAMMINA E MIRA CON IL MOUSE O LO STICK DESTRO", L"A PIE: CAMINA Y APUNTA CON EL RATÓN O EL STICK DERECHO"}},
    {L"ON FOOT: THE ORIGINAL'S TANK CONTROLS", NULL, "r2_068",
     {L"A PIED : LES COMMANDES TANK DE L'ORIGINAL", L"ZU FUSS: DIE PANZERSTEUERUNG DES ORIGINALS",
      L"A PIEDI: I COMANDI A CARRO ARMATO DELL'ORIGINALE", L"A PIE: LOS CONTROLES TIPO TANQUE DEL ORIGINAL"}},
    {L"THE VIEW LEADS TOWARD THE AIM. SHIFT, LT OR R3 LOOKS FURTHER", NULL, "r2_070",
     {L"LA VUE AVANCE VERS LA VISEE. MAJ, LT OU R3 POUR VOIR PLUS LOIN", L"DIE ANSICHT FOLGT DEM ZIEL. SHIFT, LT ODER R3: WEITER SEHEN",
      L"LA VISTA SI SPOSTA VERSO LA MIRA. SHIFT, LT O R3: PIÙ LONTANO", L"LA VISTA SE ADELANTA HACIA LA MIRA. SHIFT, LT O R3: MÁS LEJOS"}},
    {L"EXPERIMENTAL: THE LEGS FOLLOW YOUR MOVE, NOT YOUR AIM", NULL, "r2_072",
     {L"EXPERIMENTAL : LES JAMBES SUIVENT LE DEPLACEMENT, PAS LA VISEE", L"EXPERIMENTELL: DIE BEINE FOLGEN DER BEWEGUNG, NICHT DEM ZIEL",
      L"SPERIMENTALE: LE GAMBE SEGUONO IL MOVIMENTO, NON LA MIRA", L"EXPERIMENTAL: LAS PIERNAS SIGUEN EL MOVIMIENTO, NO LA MIRA"}},
    {L"THE ORIGINAL'S RUN, THE LEGS FACING THE AIM", NULL, "r2_074",
     {L"LA COURSE DE L'ORIGINAL, LES JAMBES VERS LA VISEE", L"DER LAUF DES ORIGINALS, DIE BEINE ZUM ZIEL",
      L"LA CORSA DELL'ORIGINALE, LE GAMBE VERSO LA MIRA", L"LA CARRERA DEL ORIGINAL, LAS PIERNAS HACIA LA MIRA"}},
    {L"A RING SHOWS WHERE YOU AIM", NULL, "r2_076",
     {L"UN ANNEAU MONTRE OU VOUS VISEZ", L"EIN RING ZEIGT, WOHIN DU ZIELST", L"UN ANELLO MOSTRA DOVE MIRI", L"UN ANILLO MUESTRA ADONDE APUNTAS"}},
    {L"NO RING: THE PLAYER FACES WHERE YOU AIM", NULL, "r2_078",
     {L"PAS D'ANNEAU : LE JOUEUR SE TOURNE VERS LA VISEE", L"KEIN RING: DIE FIGUR SCHAUT ZUM ZIEL", L"NESSUN ANELLO: IL GIOCATORE GUARDA VERSO LA MIRA",
      L"SIN ANILLO: EL JUGADOR MIRA HACIA DONDE APUNTAS"}},
    {L"THE VIEW STAYS ON THE PLAYER", NULL, "r2_080",
     {L"LA VUE RESTE SUR LE JOUEUR", L"DIE ANSICHT BLEIBT BEIM SPIELER", L"LA VISTA RESTA SUL GIOCATORE",
      L"LA VISTA SE QUEDA EN EL JUGADOR"}},
    {L"THE PAD SHAKES WHEN YOU ARE HIT, IN EXPLOSIONS AND IN CRASHES", NULL, "r2_082",
     {L"LA MANETTE VIBRE AUX COUPS RECUS, EXPLOSIONS ET ACCIDENTS", L"DAS GAMEPAD VIBRIERT BEI TREFFERN, EXPLOSIONEN UND UNFÄLLEN",
      L"IL GAMEPAD VIBRA SE SEI COLPITO, IN ESPLOSIONI E SCONTRI", L"EL MANDO VIBRA AL RECIBIR GOLPES, EN EXPLOSIONES Y CHOQUES"}},
    {L"HEADLIGHT BEAMS AND BRAKE LIGHTS ON CARS AFTER DARK", NULL, "r2_084",
     {L"PHARES ET FEUX STOP DES VOITURES A LA NUIT TOMBEE", L"SCHEINWERFER UND BREMSLICHTER DER AUTOS, WENN ES DUNKEL IST",
      L"FARI E LUCI DEI FRENI DELLE AUTO CON IL BUIO", L"FAROS Y LUCES DE FRENO DE LOS COCHES AL ANOCHECER"}},
    {L"LIGHT FROM FIRES, EXPLOSIONS AND GUNFIRE", NULL, "r2_086",
     {L"LUMIERE DES FEUX, EXPLOSIONS ET TIRS", L"LICHT VON FEUER, EXPLOSIONEN UND SCHÜSSEN",
      L"LUCE DI FUOCHI, ESPLOSIONI E SPARI", L"LUZ DE FUEGOS, EXPLOSIONES Y DISPAROS"}},
    {L"SPENT CASINGS, AND SMOKE FROM A GUN AFTER A LONG BURST", NULL, "r2_341",
     {L"DOUILLES EJECTEES, ET FUMEE DU CANON APRES UNE LONGUE RAFALE", L"HÜLSEN, UND RAUCH AUS DER WAFFE NACH LANGEM DAUERFEUER",
      L"BOSSOLI ESPULSI, E FUMO DALL'ARMA DOPO UNA LUNGA RAFFICA", L"CASQUILLOS, Y HUMO DEL ARMA TRAS UNA RÁFAGA LARGA"}},
    {L"CARS KEEP THE BLOOD OF THE PEDS THEY RUN OVER, AND TYRES, FEET AND SHOTS STAIN THE GROUND", NULL, "r2_342",
     {L"LES VOITURES GARDENT LE SANG DES PIETONS ECRASES, ET PNEUS, PAS ET TIRS TACHENT LE SOL",
      L"AUTOS BEHALTEN DAS BLUT ÜBERFAHRENER, UND REIFEN, SCHRITTE UND SCHÜSSE BEFLECKEN DEN BODEN",
      L"LE AUTO TENGONO IL SANGUE DEI PEDONI INVESTITI, E GOMME, PASSI E SPARI MACCHIANO IL SUOLO",
      L"LOS COCHES GUARDAN LA SANGRE DE LOS ATROPELLADOS, Y RUEDAS, PASOS Y DISPAROS MANCHAN EL SUELO"}},
    {L"HEAT HAZE, SMOKE AND EMBERS AROUND FIRES", NULL, "r2_088",
     {L"AIR CHAUD, FUMEE ET BRAISES AUTOUR DES FEUX", L"HITZEFLIMMERN, RAUCH UND GLUT UM FEUER",
      L"ARIA CALDA, FUMO E BRACI INTORNO AI FUOCHI", L"AIRE CALIENTE, HUMO Y BRASAS EN LOS FUEGOS"}},
    {L"SOFT SHADE IN CORNERS AND AT THE FOOT OF WALLS", NULL, "r2_090",
     {L"OMBRE DOUCE DANS LES COINS ET AU PIED DES MURS", L"WEICHER SCHATTEN IN ECKEN UND AM FUSS DER WÄNDE",
      L"OMBRA MORBIDA NEGLI ANGOLI E AI PIEDI DEI MURI", L"SOMBRA SUAVE EN LAS ESQUINAS Y AL PIE DE LOS MUROS"}},
    {L"THE ORIGINAL'S LOOK: EVERY OPTION BELOW OFF", NULL, "r2_092",
     {L"L'ASPECT DE L'ORIGINAL : TOUTES LES OPTIONS CI-DESSOUS COUPEES", L"DER LOOK DES ORIGINALS: ALLE OPTIONEN DARUNTER AUS",
      L"L'ASPETTO DELL'ORIGINALE: TUTTE LE OPZIONI SOTTO SPENTE", L"EL ASPECTO DEL ORIGINAL: TODAS LAS OPCIONES DE ABAJO DESACTIVADAS"}},
    {L"NEW LIGHTS, SOFT SHADOWS, FULL COLOURS, SMOOTHER EDGES", NULL, "r2_094",
     {L"NOUVELLES LUMIERES, OMBRES DOUCES, COULEURS PLEINES, BORDS LISSES", L"NEUE LICHTER, WEICHE SCHATTEN, VOLLE FARBEN, GLATTE KANTEN",
      L"NUOVE LUCI, OMBRE MORBIDE, COLORI PIENI, BORDI PIÙ LISCI", L"LUCES NUEVAS, SOMBRAS SUAVES, COLOR PLENO, BORDES MÁS LISOS"}},
    {L"YOUR OWN MIX OF THE OPTIONS BELOW", NULL, "r2_096",
     {L"VOTRE PROPRE CHOIX D'OPTIONS CI-DESSOUS", L"DEINE EIGENE MISCHUNG DER OPTIONEN DARUNTER", L"UN TUO MIX DELLE OPZIONI QUI SOTTO",
      L"TU PROPIA MEZCLA DE LAS OPCIONES DE ABAJO"}},
    {L"LIGHTS WORKED OUT FOR EACH PIXEL, NOT AT TILE CORNERS", NULL, "r2_098",
     {L"LUMIERES CALCULEES PAR PIXEL, PAS AUX COINS DES TUILES", L"LICHT PRO PIXEL BERECHNET, NICHT AN DEN KACHELECKEN",
      L"LUCI CALCOLATE PER PIXEL, NON AGLI ANGOLI DELLE TESSERE", L"LUCES CALCULADAS POR PÍXEL, NO EN LAS ESQUINAS DE LAS BALDOSAS"}},
    {L"A GLOW AROUND FIRES, EXPLOSIONS AND LIGHTS", NULL, "r2_100",
     {L"UN HALO AUTOUR DES FEUX, EXPLOSIONS ET LUMIERES", L"EIN LEUCHTEN UM FEUER, EXPLOSIONEN UND LICHTER",
      L"UN BAGLIORE INTORNO A FUOCHI, ESPLOSIONI E LUCI", L"UN BRILLO ALREDEDOR DE FUEGOS, EXPLOSIONES Y LUCES"}},
    {L"FULL COLOURS INSTEAD OF THE ORIGINAL'S 16-BIT TEXTURES", NULL, "r2_102",
     {L"COULEURS PLEINES AU LIEU DES TEXTURES 16 BITS DE L'ORIGINAL", L"VOLLE FARBEN STATT DER 16-BIT-TEXTUREN DES ORIGINALS",
      L"COLORI PIENI INVECE DELLE TEXTURE A 16 BIT DELL'ORIGINALE", L"COLOR COMPLETO EN VEZ DE LAS TEXTURAS DE 16 BITS DEL ORIGINAL"}},
    {L"FULL SCREEN IN THIS RESOLUTION AND REFRESH RATE", NULL, "r2_104",
     {L"PLEIN ECRAN DANS CETTE RESOLUTION ET CETTE FREQUENCE", L"VOLLBILD IN DIESER AUFLÖSUNG UND BILDWIEDERHOLRATE",
      L"SCHERMO INTERO IN QUESTA RISOLUZIONE E FREQUENZA", L"PANTALLA COMPLETA CON ESTA RESOLUCIÓN Y FRECUENCIA"}},
    {L"FULL SCREEN AT THE DESKTOP'S RESOLUTION", NULL, "r2_106",
     {L"PLEIN ECRAN DANS LA RESOLUTION DU BUREAU", L"VOLLBILD IN DER AUFLÖSUNG DES DESKTOPS", L"SCHERMO INTERO ALLA RISOLUZIONE DEL DESKTOP",
      L"PANTALLA COMPLETA CON LA RESOLUCIÓN DEL ESCRITORIO"}},
    {L"CONTINUE", NULL, "r2_108", {L"CONTINUER", L"WEITER", L"CONTINUA", L"CONTINUAR"}},
    {L"PROGRESS SINCE YOUR LAST SAVE WILL BE LOST", NULL, "r2_109",
     {L"LA PROGRESSION DEPUIS VOTRE DERNIERE SAUVEGARDE SERA PERDUE", L"DER FORTSCHRITT SEIT DEM LETZTEN SPEICHERN GEHT VERLOREN",
      L"I PROGRESSI DALL'ULTIMO SALVATAGGIO ANDRANNO PERSI", L"SE PERDERÁ EL PROGRESO DESDE TU ÚLTIMO GUARDADO"}},
    {L"SAVING", NULL, "r2_111", {L"SAUVEGARDE", L"SPEICHERN", L"SALVATAGGIO", L"GUARDANDO"}},
    {L"SAVE FAILED", NULL, "r2_112", {L"ECHEC DE LA SAUVEGARDE", L"SPEICHERN FEHLGESCHLAGEN", L"SALVATAGGIO FALLITO", L"ERROR AL GUARDAR"}},
    {L"RETRY JOBS", NULL, "r2_113", {L"REESSAYER MISSIONS", L"AUFTRÄGE WIEDERHOLEN", L"RIPROVA MISSIONI", L"REINTENTAR MISIONES"}},
    {L"RETRY A FAILED JOB OR FRENZY FROM THE PAUSE MENU", NULL, "r2_114",
     {L"REESSAYER UNE MISSION OU FRENESIE RATEE DEPUIS LE MENU PAUSE", L"NACH EINEM FEHLSCHLAG IM PAUSENMENÜ WIEDERHOLEN",
      L"RIPROVA UNA MISSIONE O FRENESIA FALLITA DAL MENU DI PAUSA", L"REINTENTA UNA MISIÓN O FRENESÍ FALLIDO DESDE EL MENÚ DE PAUSA"}},
    {L"FRENZY RESPAWN", NULL, "r2_116", {L"RETOUR DES FRENESIES", L"AMOKLÄUFE ZURÜCK", L"RITORNO FRENESIE", L"REGRESO DE FRENESÍES"}},
    {L"A FAILED KILL FRENZY COMES BACK ON THE MAP", NULL, "r2_117",
     {L"UNE FRENESIE RATEE REVIENT SUR LA CARTE", L"EIN GESCHEITERTER AMOKLAUF KEHRT AUF DIE KARTE ZURÜCK",
      L"UNA FRENESIA FALLITA TORNA SULLA MAPPA", L"UN FRENESÍ FALLIDO VUELVE AL MAPA"}},
    {L"INFINITE LIVES", NULL, "r2_119", {L"VIES INFINIES", L"UNENDLICHE LEBEN", L"VITE INFINITE", L"VIDAS INFINITAS"}},
    {L"YOU NEVER RUN OUT OF LIVES: NO GAME OVER", NULL, "r2_120",
     {L"VOUS NE MANQUEZ JAMAIS DE VIES : PAS DE FIN DE PARTIE", L"DIR GEHEN NIE DIE LEBEN AUS: KEIN SPIELENDE",
      L"NON RESTI MAI SENZA VITE: NIENTE FINE PARTITA", L"NUNCA TE QUEDAS SIN VIDAS: NO HAY FIN DE LA PARTIDA"}},
    {L"%ls: RETRY", NULL, "r2_122", {L"%ls : REESSAYER", L"%ls: WIEDERHOLEN", L"%ls: RIPROVA", L"%ls: REINTENTAR"}},
    {L"RETRY", NULL, "r2_123", {L"REESSAYER", L"WIEDERHOLEN", L"RIPROVA", L"REINTENTAR"}},
    {L"RETRY: %ls", NULL, "r2_124", {L"REESSAYER : %ls", L"WIEDERHOLEN: %ls", L"RIPROVA: %ls", L"REINTENTAR: %ls"}},
    {L"RETRY JOB", NULL, "r2_125", {L"REESSAYER LA MISSION", L"AUFTRAG WIEDERHOLEN", L"RIPROVA MISSIONE", L"REINTENTAR MISIÓN"}},
    {L"RETRY FRENZY", NULL, "r2_126", {L"REESSAYER LA FRENESIE", L"AMOKLAUF WIEDERHOLEN", L"RIPROVA FRENESIA", L"REINTENTAR FRENESÍ"}},
    {L"RESTART: %ls", NULL, "r2_127", {L"RECOMMENCER : %ls", L"NEU STARTEN: %ls", L"RICOMINCIA: %ls", L"REINICIAR: %ls"}},
    {L"RESTART JOB", NULL, "r2_128", {L"RECOMMENCER LA MISSION", L"AUFTRAG NEU STARTEN", L"RICOMINCIA MISSIONE", L"REINICIAR MISIÓN"}},
    {L"RESTART FRENZY", NULL, "r2_129", {L"RECOMMENCER LA FRENESIE", L"AMOKLAUF NEU STARTEN", L"RICOMINCIA FRENESIA", L"REINICIAR FRENESÍ"}},
    {L"BEFORE LAST JOB", NULL, "r2_130", {L"AVANT LA MISSION", L"VOR DEM AUFTRAG", L"PRIMA DELLA MISSIONE", L"ANTES DE LA MISIÓN"}},
    {L"BEFORE LAST FRENZY", NULL, "r2_131", {L"AVANT LA FRENESIE", L"VOR DEM AMOKLAUF", L"PRIMA DELLA FRENESIA", L"ANTES DEL FRENESÍ"}},
    {L"JUST NOW", NULL, "r2_132", {L"A L'INSTANT", L"GERADE EBEN", L"ORA", L"AHORA"}},
    {L"%d MIN AGO", NULL, "r2_133", {L"IL Y A %d MIN", L"VOR %d MIN", L"%d MIN FA", L"HACE %d MIN"}},
    {L"LOAD GAME", NULL, "r2_134", {L"CHARGER UNE PARTIE", L"SPIEL LADEN", L"CARICA PARTITA", L"CARGAR PARTIDA"}},
    {L"MONEY", NULL, "r2_135", {L"ARGENT", L"GELD", L"SOLDI", L"DINERO"}},
    {L"JOBS", NULL, "r2_136", {L"MISSIONS", L"AUFTRÄGE", L"MISSIONI", L"MISIONES"}},
    {L"DATE", NULL, "r2_137", {L"DATE", L"DATUM", L"DATA", L"FECHA"}},
    {L"CITY", NULL, "r2_138", {L"VILLE", L"STADT", L"CITTÀ", L"CIUDAD"}},
    {L"NO SAVE", NULL, "r2_139", {L"AUCUNE SAUVEGARDE", L"KEIN SPIELSTAND", L"NESSUN SALVATAGGIO", L"NINGUNA PARTIDA"}},
    {L"BEFORE: %ls", NULL, "r2_140", {L"AVANT : %ls", L"VOR: %ls", L"PRIMA DI: %ls", L"ANTES DE: %ls"}},
    {L"CHURCH", NULL, "r2_141", {L"EGLISE", L"KIRCHE", L"CHIESA", L"IGLESIA"}},
    {L"DOWNTOWN", NULL, "r2_142", {L"CENTRE-VILLE", L"INNENSTADT", L"CENTRO", L"CENTRO"}},
    {L"RESIDENTIAL", NULL, "r2_143", {L"RESIDENTIEL", L"WOHNVIERTEL", L"RESIDENZIALE", L"RESIDENCIAL"}},
    {L"INDUSTRIAL", NULL, "r2_144", {L"INDUSTRIEL", L"INDUSTRIEGEBIET", L"INDUSTRIALE", L"INDUSTRIAL"}},
    {L"%d DAYS AGO", NULL, "r2_147", {L"IL Y A %d JOURS", L"VOR %d TAGEN", L"%d GIORNI FA", L"HACE %d DÍAS"}},
    {L"FRAME LIMIT", NULL, "r2_148", {L"LIMITE IMAGES", L"BILDRATENLIMIT", L"LIMITE FOTOGRAMMI", L"LÍMITE IMÁGENES"}},
    {L"VSYNC", NULL, "r2_149", {L"VSYNC", L"VSYNC", L"VSYNC", L"VSYNC"}},
    {L"SHOW FPS", NULL, "r2_150", {L"AFFICHER FPS", L"FPS ANZEIGEN", L"MOSTRA FPS", L"MOSTRAR FPS"}},
    {L"ORIGINAL", NULL, "r2_151", {L"ORIGINAL", L"ORIGINAL", L"ORIGINALE", L"ORIGINAL"}},
    {L"UNLIMITED", NULL, "r2_152", {L"ILLIMITE", L"UNBEGRENZT", L"ILLIMITATO", L"ILIMITADO"}},
    {L"HUD SCALE", NULL, "r2_153", {L"TAILLE HUD", L"HUD-GRÖSSE", L"SCALA HUD", L"ESCALA HUD"}},
    {L"SAFE AREA", NULL, "r2_154", {L"MARGE ECRAN", L"BILDRAND", L"MARGINE SCHERMO", L"MARGEN PANTALLA"}},
    {L"TOUCH SCREEN", NULL, "r2_155", {L"ECRAN TACTILE", L"TOUCHSCREEN", L"SCHERMO TATTILE", L"PANTALLA TÁCTIL"}},
    {L"TOUCH CONTROLS", NULL, "r2_156", {L"COMMANDES TACTILES", L"TOUCH-STEUERUNG", L"COMANDI TATTILI", L"CONTROLES TÁCTILES"}},
    {L"SIZE", NULL, "r2_157", {L"TAILLE", L"GRÖSSE", L"DIMENSIONE", L"TAMAÑO"}},
    {L"OPACITY", NULL, "r2_158", {L"OPACITE", L"DECKKRAFT", L"OPACITÀ", L"OPACIDAD"}},
    {L"AUTO", NULL, "r2_159", {L"AUTO", L"AUTO", L"AUTO", L"AUTO"}},
    {L"SHOWN WHILE YOU PLAY BY TOUCH, HIDDEN WHILE A GAMEPAD OR KEYBOARD IS USED", NULL, "r2_160",
     {L"AFFICHEES QUAND VOUS JOUEZ AU DOIGT, CACHEES AVEC UNE MANETTE OU UN CLAVIER",
      L"SICHTBAR BEIM SPIEL PER TOUCH, VERSTECKT MIT GAMEPAD ODER TASTATUR",
      L"VISIBILI SE GIOCHI AL TOCCO, NASCOSTI CON UN GAMEPAD O UNA TASTIERA",
      L"VISIBLES AL JUGAR CON EL DEDO, OCULTOS CON UN MANDO O UN TECLADO"}},
    {L"THE TOUCH CONTROLS' SIZE, IN PERCENT", NULL, "r2_162",
     {L"TAILLE DES COMMANDES TACTILES, EN POURCENT", L"GRÖSSE DER TOUCH-STEUERUNG IN PROZENT",
      L"DIMENSIONE DEI COMANDI TATTILI, IN PERCENTUALE", L"TAMAÑO DE LOS CONTROLES TÁCTILES, EN PORCENTAJE"}},
    {L"HOW SOLID THE TOUCH CONTROLS ARE DRAWN, IN PERCENT", NULL, "r2_164",
     {L"OPACITE DES COMMANDES TACTILES, EN POURCENT", L"DECKKRAFT DER TOUCH-STEUERUNG IN PROZENT",
      L"OPACITÀ DEI COMANDI TATTILI, IN PERCENTUALE", L"OPACIDAD DE LOS CONTROLES TÁCTILES, EN PORCENTAJE"}},
    {L"DISPLAY MODE", NULL, "r2_166", {L"MODE VIDEO", L"BILDSCHIRMMODUS", L"MODALITÀ VIDEO", L"MODO DE VÍDEO"}},
    {L"DESKTOP", NULL, "r2_167", {L"BUREAU", L"DESKTOP", L"DESKTOP", L"ESCRITORIO"}},
    {L"ASPECT RATIO", NULL, "r2_339", {L"FORMAT D'IMAGE", L"SEITENVERHÄLTNIS", L"PROPORZIONI", L"RELACIÓN DE ASPECTO"}},
    {L"BLOOM", NULL, "r2_168", {L"FLOU LUMINEUX", L"BLOOM", L"BLOOM", L"RESPLANDOR"}},
    {L"TRUE COLOUR", NULL, "r2_169", {L"VRAIES COULEURS", L"ECHTFARBEN", L"COLORI REALI", L"COLOR REAL"}},
    {L"PIXEL LIGHTING", NULL, "r2_170", {L"ECLAIRAGE PIXEL", L"PIXEL-LICHT", L"LUCE PER PIXEL", L"LUZ POR PÍXEL"}},
    {L"CAR HEADLIGHTS", NULL, "r2_171", {L"PHARES", L"SCHEINWERFER", L"FARI", L"FAROS"}},
    {L"CAMERA ZOOM", NULL, "r2_172", {L"ZOOM CAMERA", L"KAMERAZOOM", L"ZOOM CAMERA", L"ZOOM CÁMARA"}},
    {L"CAR ZOOM", NULL, "r2_173", {L"ZOOM VOITURE", L"FAHRZEUGZOOM", L"ZOOM VEICOLO", L"ZOOM COCHE"}},
    {L"IN A CAR, CAMERA ZOOM PLUS THESE STEPS: BELOW 0 SEES FURTHER", NULL, "r2_174",
     {L"EN VOITURE, LE ZOOM CAMERA PLUS CES CRANS : SOUS 0 VOIT PLUS LOIN",
      L"IM AUTO DER KAMERAZOOM PLUS DIESE STUFEN: UNTER 0 SIEHT WEITER",
      L"IN AUTO, LO ZOOM CAMERA PIÙ QUESTI SCATTI: SOTTO 0 VEDE PIÙ LONTANO",
      L"EN COCHE, EL ZOOM CÁMARA MÁS ESTOS PASOS: BAJO 0 VE MÁS LEJOS"}},
    {L"CAR CAMERA", NULL, "r2_176", {L"CAMERA VOITURE", L"AUTOKAMERA", L"CAMERA AUTO", L"CÁMARA COCHE"}},
    {L"CENTRED", NULL, "r2_177", {L"CENTREE", L"ZENTRIERT", L"CENTRATA", L"CENTRADA"}},
    {L"LOCKED", NULL, "r2_178", {L"FIXE", L"FEST", L"FISSA", L"FIJA"}},
    {L"THE VIEW LOOKS AHEAD OF THE CAR AND RISES WITH SPEED", NULL, "r2_179",
     {L"LA VUE REGARDE DEVANT LA VOITURE ET MONTE AVEC LA VITESSE", L"DIE SICHT SCHAUT VOR DAS AUTO UND STEIGT MIT DEM TEMPO",
      L"LA VISTA GUARDA DAVANTI ALL'AUTO E SALE CON LA VELOCITÀ", L"LA VISTA MIRA DELANTE DEL COCHE Y SUBE CON LA VELOCIDAD"}},
    {L"THE CAR STAYS AT THE CENTRE, THE VIEW RISES WITH SPEED", NULL, "r2_181",
     {L"LA VOITURE RESTE AU CENTRE, LA VUE MONTE AVEC LA VITESSE", L"DAS AUTO BLEIBT IN DER MITTE, DIE SICHT STEIGT MIT DEM TEMPO",
      L"L'AUTO RESTA AL CENTRO, LA VISTA SALE CON LA VELOCITÀ", L"EL COCHE SE QUEDA EN EL CENTRO, LA VISTA SUBE CON LA VELOCIDAD"}},
    {L"THE CAR STAYS AT THE CENTRE, THE VIEW AT ONE HEIGHT", NULL, "r2_183",
     {L"LA VOITURE RESTE AU CENTRE, LA VUE A UNE SEULE HAUTEUR", L"DAS AUTO BLEIBT IN DER MITTE, DIE SICHT AUF EINER HÖHE",
      L"L'AUTO RESTA AL CENTRO, LA VISTA A UNA SOLA ALTEZZA", L"EL COCHE SE QUEDA EN EL CENTRO, LA VISTA A UNA SOLA ALTURA"}},
    {L"LIGHT EFFECTS", NULL, "r2_185", {L"EFFETS LUMINEUX", L"LICHTEFFEKTE", L"EFFETTI LUCE", L"EFECTOS DE LUZ"}},
    {L"TEXTURE FILTERING", NULL, "r2_186", {L"FILTRAGE TEXTURES", L"TEXTURFILTER", L"FILTRO TEXTURE", L"FILTRADO TEXTURAS"}},
    {L"BILINEAR", NULL, "r2_187", {L"BILINEAIRE", L"BILINEAR", L"BILINEARE", L"BILINEAL"}},
    {L"ANISOTROPIC", NULL, "r2_188", {L"ANISOTROPE", L"ANISOTROP", L"ANISOTROPICO", L"ANISOTRÓPICO"}},
    {L"PIXELATED", NULL, "r2_189", {L"PIXELISE", L"VERPIXELT", L"PIXELLATO", L"PIXELADO"}},
    {L"SHARP BILINEAR", NULL, "r2_190", {L"BILINEAIRE NET", L"SCHARF BILINEAR", L"BILINEARE NITIDO", L"BILINEAL NÍTIDO"}},
    {L"ANTI-ALIASING", NULL, "r2_191", {L"ANTICRENELAGE", L"KANTENGLÄTTUNG", L"ANTI-ALIASING", L"ANTIALIASING"}},
    {L"SHADOWS", NULL, "r2_192", {L"OMBRES", L"SCHATTEN", L"OMBRE", L"SOMBRAS"}},
    {L"AMBIENT OCCLUSION", NULL, "r2_193", {L"OCCLUSION AMBIANTE", L"UMGEBUNGSVERDECKUNG", L"OCCLUSIONE AMBIENTALE", L"OCLUSIÓN AMBIENTAL"}},
    {L"FIRE EFFECTS", NULL, "r2_194", {L"EFFETS DE FEU", L"FEUEREFFEKTE", L"EFFETTI DEL FUOCO", L"EFECTOS DE FUEGO"}},
    {L"GUN EFFECTS", NULL, "r2_340", {L"EFFETS DES ARMES", L"WAFFENEFFEKTE", L"EFFETTI DELLE ARMI", L"EFECTOS DE ARMAS"}},
    {L"BLOOD EFFECTS", NULL, "r2_343", {L"EFFETS DE SANG", L"BLUTEFFEKTE", L"EFFETTI DEL SANGUE", L"EFECTOS DE SANGRE"}},
    {L"SOFT", NULL, "r2_195", {L"DOUCES", L"WEICH", L"MORBIDE", L"SUAVES"}},
    {L"PRESET", NULL, "r2_196", {L"PRESET", L"VOREINSTELLUNG", L"PRESET", L"PREAJUSTE"}},
    {L"CLASSIC", NULL, "r2_197", {L"CLASSIQUE", L"KLASSISCH", L"CLASSICO", L"CLÁSICO"}},
    {L"ENHANCED", NULL, "r2_198", {L"AMELIORE", L"VERBESSERT", L"MIGLIORATO", L"MEJORADO"}},
    {L"CUSTOM", NULL, "r2_199", {L"PERSO", L"EIGENE", L"PERSONAL.", L"PERSONAL"}},
    {L"CHOOSE YOUR STYLE", NULL, "r2_200", {L"CHOISISSEZ VOTRE STYLE", L"WÄHLE DEINEN STIL", L"SCEGLI IL TUO STILE", L"ELIGE TU ESTILO"}},
    {L"THE GAME AS IT WAS IN 1999", NULL, "r2_201",
     {L"LE JEU TEL QU'IL ETAIT EN 1999", L"DAS SPIEL WIE IM JAHR 1999", L"IL GIOCO COM'ERA NEL 1999", L"EL JUEGO TAL COMO ERA EN 1999"}},
    {L"REFINED LIGHTS AND SHADOWS", NULL, "r2_203",
     {L"LUMIERES ET OMBRES AFFINEES", L"VERFEINERTE LICHTER UND SCHATTEN", L"LUCI E OMBRE RAFFINATE", L"LUCES Y SOMBRAS REFINADAS"}},
    {L"DAY AND NIGHT CYCLE", NULL, "r2_205", {L"CYCLE JOUR ET NUIT", L"WECHSEL VON TAG UND NACHT", L"CICLO GIORNO E NOTTE", L"CICLO DE DÍA Y NOCHE"}},
    {L"TWIN STICK CONTROLS", NULL, "r2_206",
     {L"COMMANDES DOUBLE STICK", L"TWIN STICK STEUERUNG", L"COMANDI DOPPIO STICK", L"CONTROLES DE DOBLE STICK"}},
    {L"AUTOSAVE AND JOB RETRY", NULL, "r2_208",
     {L"SAUVEGARDE AUTO ET REESSAI", L"AUTOSPEICHERN UND NEUVERSUCH", L"SALVATAGGIO AUTO E RIPROVA", L"GUARDADO AUTO Y REINTENTOS"}},
    {L"ALWAYS INCLUDED", NULL, "r2_210", {L"TOUJOURS INCLUS", L"IMMER DABEI", L"SEMPRE INCLUSI", L"SIEMPRE INCLUIDO"}},
    {L"WIDESCREEN", NULL, "r2_211", {L"ECRAN LARGE", L"BREITBILD", L"SCHERMO LARGO", L"PANTALLA ANCHA"}},
    {L"HD RESOLUTIONS", NULL, "r2_212", {L"RESOLUTIONS HD", L"HD AUFLÖSUNGEN", L"RISOLUZIONI HD", L"RESOLUCIONES HD"}},
    {L"SMOOTH 60+ FPS", NULL, "r2_213", {L"60+ FPS FLUIDES", L"FLÜSSIGE 60+ FPS", L"60+ FPS FLUIDI", L"60+ FPS FLUIDOS"}},
    {L"YOU CAN CHANGE THIS AND MUCH MORE IN OPTIONS", NULL, "r2_214",
     {L"VOUS POUVEZ CHANGER CELA ET BIEN PLUS DANS LES OPTIONS", L"DIES UND VIELES MEHR KANNST DU IN DEN OPTIONEN ÄNDERN",
      L"PUOI CAMBIARLO, E MOLTO ALTRO, NELLE OPZIONI", L"PUEDES CAMBIAR ESTO Y MUCHO MÁS EN OPCIONES"}},
    {L"ON", NULL, "r2_216", {L"OUI", L"AN", L"SÌ", L"SÍ"}},
    {L"OFF", NULL, "r2_217", {L"NON", L"AUS", L"NO", L"NO"}},
    {L"GAME", NULL, "r2_218", {L"JEU", L"SPIEL", L"GIOCO", L"JUEGO"}},
    {L"GRAPHICS", NULL, "r2_219", {L"GRAPHISMES", L"GRAFIK", L"GRAFICA", L"GRÁFICOS"}},
    {L"SOUND", NULL, "r2_220", {L"SON", L"SOUND", L"AUDIO", L"SONIDO"}},
    {L"STATISTICS", NULL, "r2_221", {L"STATISTIQUES", L"STATISTIKEN", L"STATISTICHE", L"ESTADÍSTICAS"}},
    {L"MISSION TRANSCRIPT", NULL, "r2_222", {L"MESSAGES DE MISSION", L"AUFTRAGSNACHRICHTEN", L"MESSAGGI DI MISSIONE", L"MENSAJES DE MISIÓN"}},
    {L"NO MESSAGES YET", NULL, "r2_223", {L"AUCUN MESSAGE", L"NOCH KEINE NACHRICHTEN", L"NESSUN MESSAGGIO", L"AÚN NO HAY MENSAJES"}},
    {L"PLAYERS", NULL, "r2_225", {L"JOUEURS", L"SPIELER", L"GIOCATORI", L"JUGADORES"}},
    {L"PLAYER", NULL, "r2_226", {L"JOUEUR", L"SPIELER", L"GIOCATORE", L"JUGADOR"}},
    {L"FRAGS", NULL, "r2_227", {L"FRAGS", L"FRAGS", L"FRAG", L"FRAGS"}},
    {L"POINTS", NULL, "r2_228", {L"POINTS", L"PUNKTE", L"PUNTI", L"PUNTOS"}},
    {L"IT", NULL, "r2_229", {L"CHAT", L"FANGER", L"CE L'HAI", L"LA LLEVAS"}},
    {L"DEATHS", NULL, "r2_230", {L"MORTS", L"TODE", L"MORTI", L"MUERTES"}},
    {L"PING", NULL, "r2_231", {L"PING", L"PING", L"PING", L"PING"}},
    {L"READY", NULL, "r2_232", {L"PRET", L"BEREIT", L"PRONTO", L"LISTO"}},
    {L"NOT READY", NULL, "r2_233", {L"PAS PRET", L"NICHT BEREIT", L"NON PRONTO", L"NO LISTO"}},
    {L"VOTE YES", NULL, "r2_234", {L"VOTER OUI", L"MIT JA STIMMEN", L"VOTA SÌ", L"VOTAR SÍ"}},
    {L"VOTE NO", NULL, "r2_235", {L"VOTER NON", L"MIT NEIN STIMMEN", L"VOTA NO", L"VOTAR NO"}},
    {L"LEAVE GAME", NULL, "r2_236", {L"QUITTER LA PARTIE", L"SPIEL VERLASSEN", L"ESCI DALLA PARTITA", L"SALIR DE LA PARTIDA"}},
    {L"LEAVE", NULL, "r2_237", {L"QUITTER", L"VERLASSEN", L"ESCI", L"SALIR"}},
    {L"NOT IN NETWORK GAMES", NULL, "r2_238", {L"PAS EN PARTIE RESEAU", L"NICHT IM NETZWERKSPIEL", L"NON NELLE PARTITE IN RETE", L"NO EN PARTIDAS EN RED"}},
    {L"CONTROLS", NULL, "r2_239", {L"COMMANDES", L"STEUERUNG", L"COMANDI", L"CONTROLES"}},
    {L"AIM CAMERA", NULL, "r2_240", {L"CAMERA DE VISEE", L"ZIELKAMERA", L"CAMERA DI MIRA", L"CÁMARA DE MIRA"}},
    {L"STRAFE ANIMATION", NULL, "r2_241", {L"ANIMATION DE STRAFE", L"STRAFE-ANIMATION", L"ANIMAZIONE STRAFE", L"ANIMACIÓN DE STRAFE"}},
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's CHASE CAMERA option
    {L"CHASE CAMERA", NULL, "r2_504", {L"CAMERA DE POURSUITE", L"VERFOLGERKAMERA", L"CAMERA INSEGUIMENTO", L"CÁMARA DE SEGUIMIENTO"}},
    {L"CROSSHAIR", NULL, "r2_242", {L"VISEUR", L"FADENKREUZ", L"MIRINO", L"PUNTO DE MIRA"}},
    {L"MINIMAP", NULL, "r2_243", {L"MINI-CARTE", L"MINIKARTE", L"MINIMAPPA", L"MINIMAPA"}},
    {L"A MAP OF THE STREETS AROUND YOU, WITH JOBS AND TARGETS", NULL, "r2_244",
     {L"UN PLAN DES RUES AUTOUR DE VOUS, AVEC MISSIONS ET CIBLES", L"EINE KARTE DER STRASSEN UM SIE, MIT JOBS UND ZIELEN",
      L"UNA MAPPA DELLE STRADE INTORNO A TE, CON LAVORI E BERSAGLI", L"UN MAPA DE LAS CALLES A TU ALREDEDOR, CON TRABAJOS Y OBJETIVOS"}},
    {L"MAP", NULL, "r2_246", {L"CARTE", L"KARTE", L"MAPPA", L"MAPA"}},
    {L"MAP (%lc)", NULL, "r2_247", {L"CARTE (%lc)", L"KARTE (%lc)", L"MAPPA (%lc)", L"MAPA (%lc)"}},
    {L"YOU", NULL, "r2_248", {L"VOUS", L"SIE", L"TU", L"TÚ"}},
    {L"JOB TARGET", NULL, "r2_249", {L"CIBLE DE MISSION", L"JOB-ZIEL", L"OBIETTIVO", L"OBJETIVO"}},
    {L"EASY JOB", NULL, "r2_250", {L"MISSION FACILE", L"LEICHTER JOB", L"LAVORO FACILE", L"TRABAJO FÁCIL"}},
    {L"MEDIUM JOB", NULL, "r2_251", {L"MISSION MOYENNE", L"MITTLERER JOB", L"LAVORO MEDIO", L"TRABAJO MEDIO"}},
    {L"HARD JOB", NULL, "r2_252", {L"MISSION DIFFICILE", L"SCHWERER JOB", L"LAVORO DIFFICILE", L"TRABAJO DIFÍCIL"}},
    {L"CRANE", NULL, "r2_253", {L"GRUE", L"KRAN", L"GRU", L"GRÚA"}},
    {L"CHURCH - SAVE", NULL, "r2_254", {L"EGLISE - SAUVEGARDE", L"KIRCHE - SPEICHERN", L"CHIESA - SALVA", L"IGLESIA - GUARDAR"}},
    {L"GARAGE", NULL, "r2_255", {L"GARAGE", L"WERKSTATT", L"OFFICINA", L"TALLER"}},
    {L"GANG INFORMATION", NULL, "r2_256", {L"INFOS DU GANG", L"GANG-INFO", L"INFORMAZIONI GANG", L"INFORMACIÓN DE BANDA"}},
    {L"TERRITORY", NULL, "r2_257", {L"TERRITOIRE", L"GEBIET", L"TERRITORIO", L"TERRITORIO"}},
    {L"EXPLORED", NULL, "r2_258", {L"EXPLORE", L"ERKUNDET", L"ESPLORATO", L"EXPLORADO"}},
    {L"NOT EXPLORED", NULL, "r2_259", {L"INEXPLORE", L"UNERKUNDET", L"INESPLORATO", L"SIN EXPLORAR"}},
    {L"TRAIN STATION", NULL, "r2_260", {L"GARE", L"BAHNHOF", L"STAZIONE", L"ESTACIÓN"}},
    // reG2-3D: W, A, S and D move the map
    {L"WASD OR DRAG - MOVE", NULL, "r2_261",
     {L"WASD OU GLISSER - DEPLACER", L"WASD ODER ZIEHEN - BEWEGEN", L"WASD O TRASCINA - SPOSTA", L"WASD O ARRASTRAR - MOVER"}},
    {L"WHEEL OR %lc AND %lc - ZOOM", NULL, "r2_263",
     {L"MOLETTE OU %lc ET %lc - ZOOM", L"RAD ODER %lc UND %lc - ZOOM",
      L"ROTELLA O %lc E %lc - ZOOM", L"RUEDA O %lc Y %lc - ZOOM"}},
    {L"ESC OR %lc - BACK", NULL, "r2_265", {L"ECHAP OU %lc - RETOUR", L"ESC ODER %lc - ZURÜCK", L"ESC O %lc - INDIETRO", L"ESC O %lc - VOLVER"}},
    {L"LEFT STICK - MOVE", NULL, "r2_266",
     {L"STICK GAUCHE - DEPLACER", L"LINKER STICK - BEWEGEN",
      L"LEVETTA SINISTRA - SPOSTA", L"STICK IZQUIERDO - MOVER"}},
    {L"B - BACK", NULL, "r2_268", {L"B - RETOUR", L"B - ZURÜCK", L"B - INDIETRO", L"B - VOLVER"}},
    {L"WAYPOINT", NULL, "r2_269", {L"POINT DE PASSAGE", L"WEGPUNKT", L"PUNTO DI PASSAGGIO", L"PUNTO DE RUTA"}},
    {L"NEEDS MORE RESPECT", NULL, "r2_270", {L"IL FAUT PLUS DE RESPECT", L"BRAUCHT MEHR RESPEKT", L"SERVE PIÙ RISPETTO", L"NECESITA MÁS RESPETO"}},
    {L"ENTER OR CLICK - WAYPOINT", NULL, "r2_271",
     {L"ENTREE OU CLIC - POINT DE PASSAGE", L"EINGABE ODER KLICK - WEGPUNKT",
      L"INVIO O CLIC - PUNTO DI PASSAGGIO", L"INTRO O CLIC - PUNTO DE RUTA"}},
    {L"SPACE - BACK TO YOU", NULL, "r2_273",
     {L"ESPACE - REVENIR A VOUS", L"LEERTASTE - ZURÜCK ZU IHNEN",
      L"SPAZIO - TORNA A TE", L"ESPACIO - VOLVER A TI"}},
    {L"RIGHT STICK - ZOOM", NULL, "r2_275", {L"STICK DROIT - ZOOM", L"RECHTER STICK - ZOOM", L"LEVETTA DESTRA - ZOOM", L"STICK DERECHO - ZOOM"}},
    {L"A - WAYPOINT", NULL, "r2_276", {L"A - POINT DE PASSAGE", L"A - WEGPUNKT", L"A - PUNTO DI PASSAGGIO", L"A - PUNTO DE RUTA"}},
    {L"X - BACK TO YOU", NULL, "r2_277", {L"X - REVENIR A VOUS", L"X - ZURÜCK ZU IHNEN", L"X - TORNA A TE", L"X - VOLVER A TI"}},
    {L"DRAG - MOVE", NULL, "r2_278", {L"GLISSER - DEPLACER", L"ZIEHEN - BEWEGEN", L"TRASCINA - SPOSTA", L"ARRASTRAR - MOVER"}},
    {L"PINCH - ZOOM", NULL, "r2_279", {L"PINCER - ZOOM", L"ZWEI FINGER - ZOOM", L"PIZZICA - ZOOM", L"PELLIZCAR - ZOOM"}},
    {L"TAP - WAYPOINT", NULL, "r2_280", {L"TOUCHER - POINT DE PASSAGE", L"TIPPEN - WEGPUNKT", L"TOCCA - PUNTO DI PASSAGGIO", L"TOCAR - PUNTO DE RUTA"}},
    {L"MINIMAP ONLY", NULL, "r2_281", {L"MINI-CARTE SEULE", L"NUR MINIKARTE", L"SOLO MINIMAPPA", L"SOLO MINIMAPA"}},
    {L"THE GAME'S ARROWS HIDDEN: PHONES AND TARGETS ON THE MINIMAP ONLY", NULL, "r2_282",
     {L"FLECHES DU JEU CACHEES : TELEPHONES ET CIBLES SUR LA MINI-CARTE SEULE",
      L"PFEILE DES SPIELS AUS: TELEFONE UND ZIELE NUR AUF DER MINIKARTE",
      L"FRECCE DEL GIOCO NASCOSTE: TELEFONI E BERSAGLI SOLO SULLA MINIMAPPA",
      L"FLECHAS DEL JUEGO OCULTAS: TELÉFONOS Y OBJETIVOS SOLO EN EL MINIMAPA"}},
    {L"THE GAME'S ARROWS AS ALWAYS, WITH THE MINIMAP", NULL, "r2_284",
     {L"LES FLECHES DU JEU COMME TOUJOURS, AVEC LA MINI-CARTE", L"DIE PFEILE DES SPIELS WIE IMMER, MIT DER MINIKARTE",
      L"LE FRECCE DEL GIOCO COME SEMPRE, CON LA MINIMAPPA", L"LAS FLECHAS DEL JUEGO COMO SIEMPRE, CON EL MINIMAPA"}},
    {L"MINIMAP STYLE", NULL, "r2_286", {L"STYLE MINI-CARTE", L"MINIKARTEN-STIL", L"STILE MINIMAPPA", L"ESTILO MINIMAPA"}},
    {L"SCANNER", NULL, "r2_287", {L"SCANNER", L"SCANNER", L"SCANNER", L"ESCÁNER"}},
    {L"RADAR", NULL, "r2_288", {L"RADAR", L"RADAR", L"RADAR", L"RADAR"}},
    {L"A POLICE SCANNER IN THE STYLE OF THE HUD", NULL, "r2_289",
     {L"UN SCANNER DE POLICE DANS LE STYLE DU HUD", L"EIN POLIZEISCANNER IM STIL DES HUD",
      L"UNO SCANNER DELLA POLIZIA NELLO STILE DELL'HUD", L"UN ESCÁNER POLICIAL CON EL ESTILO DEL HUD"}},
    {L"A PLAIN ROUND RADAR, AS IN GTA3", NULL, "r2_291",
     {L"UN SIMPLE RADAR ROND, COMME DANS GTA3", L"EIN SCHLICHTES RUNDES RADAR, WIE IN GTA3", L"UN SEMPLICE RADAR ROTONDO, COME IN GTA3",
      L"UN RADAR REDONDO SENCILLO, COMO EN GTA3"}},
    {L"VIBRATION", NULL, "r2_293", {L"VIBRATIONS", L"VIBRATION", L"VIBRAZIONE", L"VIBRACIÓN"}},
    {L"TWIN STICK", NULL, "r2_294", {L"DOUBLE STICK", L"TWIN-STICK", L"DOPPIO STICK", L"DOBLE STICK"}},
    {L"DEFAULT KEYS", NULL, "r2_295", {L"CONTROLES PAR DEFAUT", L"STANDARDSTEUERUNG", L"COMANDI PREDEFINITI", L"CONTROLES PREDETERMINADOS"}},
    {L"KEYBOARD", NULL, "r2_296", {L"CLAVIER", L"TASTATUR", L"TASTIERA", L"TECLADO"}},
    {L"GAMEPAD", NULL, "r2_297", {L"MANETTE", L"GAMEPAD", L"GAMEPAD", L"MANDO"}},
    {L"ALTERNATE", NULL, "r2_298", {L"SECONDAIRE", L"ALTERNATIV", L"ALTERNATIVO", L"ALTERNATIVA"}},
    {L"DEL", "del_i", NULL, {}},
    {L"CLEAR", NULL, "r2_301", {L"EFFACER", L"LÖSCHEN", L"CANCELLA", L"BORRAR"}},
    {L"PRESS", NULL, "r2_302", {L"APPUYEZ", L"DRÜCKEN", L"PREMI", L"PULSA"}},
    {L"FORWARD", NULL, "r2_303", {L"AVANT", L"VORWÄRTS", L"AVANTI", L"ADELANTE"}},
    {L"BACKWARD", NULL, "r2_304", {L"ARRIERE", L"ZURÜCK", L"INDIETRO", L"ATRÁS"}},
    {L"ATTACK", NULL, "r2_305", {L"ATTAQUE", L"ANGRIFF", L"ATTACCA", L"ATACAR"}},
    {L"ENTER OR EXIT", NULL, "r2_306", {L"ENTREE/SORTIE", L"EIN-/AUSSTEIGEN", L"ENTRA/ESCI", L"ENTRAR/SALIR"}},
    {L"JUMP OR BRAKE", NULL, "r2_307", {L"FREIN/SAUT", L"SPRUNG/BREMSE", L"FRENA/SALTA", L"FRENO/SALTAR"}},
    {L"PREVIOUS WEAPON", NULL, "r2_308", {L"ARME PRECEDENTE", L"VORIGE WAFFE", L"ARMA PRECEDENTE", L"ARMA ANTERIOR"}},
    {L"NEXT WEAPON", NULL, "r2_309", {L"ARME SUIVANTE", L"NÄCHSTE WAFFE", L"ARMA SUCCESSIVA", L"ARMA SIGUIENTE"}},
    {L"HORN OR TAUNT", NULL, "r2_310", {L"KLAXON/NARGUER", L"HUPE/SPOTT", L"CLACSON/PROVOCA", L"CLÁXON/BURLA"}},
    {L"LOOK AROUND", NULL, "r2_311", {L"REGARDER AUTOUR", L"UMSCHAUEN", L"GUARDARSI INTORNO", L"MIRAR ALREDEDOR"}},
    {L"SCORES", NULL, "r2_312", {L"SCORES", L"PUNKTE", L"PUNTEGGI", L"PUNTOS"}},
    {L"PREVIOUS STATION", NULL, "r2_313", {L"STATION PRECEDENTE", L"VORIGER SENDER", L"STAZIONE PRECEDENTE", L"EMISORA ANTERIOR"}},
    {L"NEXT STATION", NULL, "r2_314", {L"STATION SUIVANTE", L"NÄCHSTER SENDER", L"STAZIONE SUCCESSIVA", L"EMISORA SIGUIENTE"}},
    {L"RADIO", NULL, "r2_315", {L"RADIO", L"RADIO", L"RADIO", L"RADIO"}},
    {L"OK", NULL, "r2_316", {L"OK", L"OK", L"OK", L"OK"}},
    {L"%d MIN", NULL, "r2_317", {}},
    {L"%dX%d %dHZ", NULL, "r2_318", {}},
    {L"%u FPS", NULL, "r2_319", {}},
    {L"30 (%ls)", NULL, "r2_320", {}},
    {L"%ls (%ls)", NULL, "r2_321", {}},
    {L"NEEDS %ls", NULL, "r2_322", {L"NECESSITE %ls", L"BENÖTIGT %ls", L"RICHIEDE %ls", L"REQUIERE %ls"}},
    {L"TODAY %d:%02d", NULL, "r2_323", {L"AUJOURD'HUI %d:%02d", L"HEUTE %d:%02d", L"OGGI %d:%02d", L"HOY %d:%02d"}},
    {L"YESTERDAY %d:%02d", NULL, "r2_324", {L"HIER %d:%02d", L"GESTERN %d:%02d", L"IERI %d:%02d", L"AYER %d:%02d"}},
    {L"WHEEL %ls", NULL, "r2_325", {L"MOLETTE %ls", L"RAD %ls", L"ROTELLA %ls", L"RUEDA %ls"}},
    {L"MOUSE %d", NULL, "r2_326", {L"SOURIS %d", L"MAUS %d", L"MOUSE %d", L"RATÓN %d"}},
    // reG2-3D (docs-3d/UPSTREAM-3D.md): upstream's PR 282 has it as r2_344, a key this fork had given to SAVE ANYWHERE
    {L"Wang Cars Found: %d/%d", NULL, "r2_620",
     {L"Wang Cars trouvées: %d/%d", L"Wang Cars gefunden: %d/%d", L"Wang Cars trovate: %d/%d", L"Wang Cars encontrados: %d/%d"}},
    // reG2-3D: HUD STYLE (classic or GTA San Andreas style)
    {L"HUD STYLE", NULL, "r2_505", {L"STYLE DU HUD", L"HUD-STIL", L"STILE HUD", L"ESTILO HUD"}},
    {L"NEW", NULL, "r2_506", {L"NOUVEAU", L"NEU", L"NUOVO", L"NUEVO"}},
    {L"THE ORIGINAL GTA2 HUD", NULL, "r2_507", {L"LE HUD ORIGINAL DE GTA2", L"DER ORIGINALE GTA2-HUD", L"L'HUD ORIGINALE DI GTA2", L"EL HUD ORIGINAL DE GTA2"}},
    // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM, its help and the why of its needing CLASSIC controls
    {L"MOUSE AIM", NULL, "r2_391", {L"VISÉE À LA SOURIS", L"MAUSZIELEN", L"MIRA COL MOUSE", L"APUNTADO CON EL RATÓN"}},
    {L"ON FOOT: THE PLAYER FACES THE MOUSE POINTER; THE TURN KEYS STILL TURN HIM", NULL, "r2_392",
     {L"À PIED : LE PERSONNAGE REGARDE LE POINTEUR DE LA SOURIS ; LES TOUCHES DE ROTATION LE TOURNENT TOUJOURS",
      L"ZU FUSS: DIE FIGUR SCHAUT ZUM MAUSZEIGER; DIE DREHTASTEN DREHEN SIE WEITERHIN",
      L"A PIEDI: IL PERSONAGGIO GUARDA IL PUNTATORE DEL MOUSE; I TASTI DI ROTAZIONE LO GIRANO ANCORA",
      L"A PIE: EL PERSONAJE MIRA AL PUNTERO DEL RATÓN; LAS TECLAS DE GIRO LO SIGUEN GIRANDO"}},
    {L"ON FOOT: ONLY THE TURN KEYS TURN THE PLAYER", NULL, "r2_393",
     {L"À PIED : SEULES LES TOUCHES DE ROTATION TOURNENT LE PERSONNAGE", L"ZU FUSS: NUR DIE DREHTASTEN DREHEN DIE FIGUR",
      L"A PIEDI: SOLO I TASTI DI ROTAZIONE GIRANO IL PERSONAGGIO", L"A PIE: SOLO LAS TECLAS DE GIRO GIRAN AL PERSONAJE"}},
    {L"TWIN STICK ALREADY AIMS WITH THE MOUSE", NULL, "r2_394",
     {L"DOUBLE STICK VISE DÉJÀ À LA SOURIS", L"TWIN STICK ZIELT SCHON MIT DER MAUS", L"DOPPIO STICK MIRA GIÀ COL MOUSE",
      L"DOBLE STICK YA APUNTA CON EL RATÓN"}},
    // reG2-3D: the KEYBINDINGS page, opened from CONTROLS
    {L"KEYBINDINGS", NULL, "r2_395", {L"TOUCHES", L"TASTENBELEGUNG", L"TASTI", L"TECLAS"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the EXPLOSIONS page (EXPLOSION EXTRAS)
    {L"EXPLOSIONS", NULL, "r2_396", {L"EXPLOSIONS", L"EXPLOSIONEN", L"ESPLOSIONI", L"EXPLOSIONES"}},
    {L"SCORCH MARKS", NULL, "r2_397", {L"TRACES DE BRULURE", L"BRANDSPUREN", L"SEGNI DI BRUCIATO", L"MARCAS DE QUEMADO"}},
    {L"DEBRIS", NULL, "r2_398", {L"DEBRIS", L"TRÜMMER", L"DETRITI", L"RESTOS"}},
    {L"BLAST CLOUD", NULL, "r2_399", {L"NUAGE D'EXPLOSION", L"EXPLOSIONSWOLKE", L"NUVOLA D'ESPLOSIONE", L"NUBE DE EXPLOSIÓN"}},
    {L"A BURNT PATCH ON THE GROUND WHERE SOMETHING BLEW UP, FOR A MINUTE", NULL, "r2_400",
     {L"UNE TACHE BRULEE AU SOL LA OU QUELQUE CHOSE A EXPLOSE, PENDANT UNE MINUTE",
      L"EINE BRANDSTELLE AM BODEN, WO ETWAS EXPLODIERT IST, EINE MINUTE LANG",
      L"UNA MACCHIA BRUCIATA A TERRA DOVE QUALCOSA È ESPLOSO, PER UN MINUTO",
      L"UNA MANCHA QUEMADA EN EL SUELO DONDE ALGO EXPLOTÓ, DURANTE UN MINUTO"}},
    {L"NO PIECES FLY OFF A WRECK", NULL, "r2_401",
     {L"AUCUN DEBRIS NE S'ENVOLE D'UNE ÉPAVE", L"KEINE TRÜMMER FLIEGEN VON EINEM WRACK",
      L"NESSUN DETRITO VOLA VIA DA UN ROTTAME", L"NINGÚN RESTO SALE DE UN COCHE DESTROZADO"}},
    {L"A FEW PIECES OF THE CAR FLY OFF WHEN IT BLOWS UP", NULL, "r2_402",
     {L"QUELQUES DEBRIS DE LA VOITURE S'ENVOLENT QUAND ELLE EXPLOSE",
      L"EIN PAAR TRÜMMER DES AUTOS FLIEGEN BEI DER EXPLOSION WEG",
      L"QUALCHE DETRITO DELL'AUTO VOLA VIA QUANDO ESPLODE",
      L"ALGUNOS RESTOS DEL COCHE SALEN CUANDO EXPLOTA"}},
    {L"MANY PIECES FLY OFF, IN THE CAR'S OWN PAINT", NULL, "r2_403",
     {L"BEAUCOUP DE DEBRIS S'ENVOLENT, DANS LA PEINTURE DE LA VOITURE",
      L"VIELE TRÜMMER FLIEGEN WEG, IN DER FARBE DES AUTOS",
      L"MOLTI DETRITI VOLANO VIA, NEL COLORE DELL'AUTO",
      L"MUCHOS RESTOS SALEN, EN LA PINTURA DEL COCHE"}},
    {L"NO CLOUD OVER A BLAST", NULL, "r2_404",
     {L"AUCUN NUAGE AU-DESSUS D'UNE EXPLOSION", L"KEINE WOLKE ÜBER EINER EXPLOSION", L"NESSUNA NUVOLA SOPRA UN'ESPLOSIONE",
      L"NINGUNA NUBE SOBRE UNA EXPLOSIÓN"}},
    {L"A COLUMN OF DARK BILLOWS RISING FROM THE BLAST", NULL, "r2_405",
     {L"UNE COLONNE DE VOLUTES SOMBRES S'ELEVANT DE L'EXPLOSION", L"EINE SÄULE DUNKLER WOLKEN, DIE AUS DER EXPLOSION AUFSTEIGT",
      L"UNA COLONNA DI VOLUTE SCURE CHE SALE DALL'ESPLOSIONE", L"UNA COLUMNA DE NUBARRONES OSCUROS QUE SUBE DE LA EXPLOSIÓN"}},
    {L"A MUSHROOM: A STEM, A CAP AND A RING OF DUST", NULL, "r2_406",
     {L"UN CHAMPIGNON : UNE TIGE, UN CHAPEAU ET UN ANNEAU DE POUSSIERE", L"EIN PILZ: EIN STIEL, EINE KAPPE UND EIN RING AUS STAUB",
      L"UN FUNGO: UN FUSTO, UNA CAPPA E UN ANELLO DI POLVERE", L"UN HONGO: UN TALLO, UN SOMBRERO Y UN ANILLO DE POLVO"}},
    {L"A ROUND PLUME GROWING FROM THE CENTRE", NULL, "r2_407",
     {L"UN PANACHE ROND QUI GRANDIT DEPUIS LE CENTRE", L"EINE RUNDE WOLKE, DIE AUS DER MITTE WÄCHST",
      L"UN PENNACCHIO TONDO CHE CRESCE DAL CENTRO", L"UNA PLUMA REDONDA QUE CRECE DESDE EL CENTRO"}},
    {L"ONE OF THE THREE, NEW FOR EVERY BLAST", NULL, "r2_408",
     {L"L'UN DES TROIS, DIFFERENT A CHAQUE EXPLOSION", L"EINE DER DREI, BEI JEDER EXPLOSION NEU",
      L"UNO DEI TRE, NUOVO A OGNI ESPLOSIONE", L"UNA DE LAS TRES, NUEVA EN CADA EXPLOSIÓN"}},
    {L"COLUMN", NULL, "r2_409", {L"COLONNE", L"SÄULE", L"COLONNA", L"COLUMNA"}},
    {L"MUSHROOM", NULL, "r2_410", {L"CHAMPIGNON", L"PILZ", L"FUNGO", L"HONGO"}},
    {L"PLUME", NULL, "r2_411", {L"PANACHE", L"WOLKE", L"PENNACCHIO", L"PLUMA"}},
    {L"FEW", NULL, "r2_412", {L"PEU", L"WENIGE", L"POCHI", L"POCOS"}},
    {L"MANY", NULL, "r2_413", {L"BEAUCOUP", L"VIELE", L"MOLTI", L"MUCHOS"}},
    // reG2-3D: the regrouped menu: MODERN LIGHTING (the merged SHADERS + PIXEL LIGHTING), the WORLD subpage, its
    // TIME and WEATHER groups, the CAMERA page groups, BLOOD & GORE with the merged BLOOD option's values and help
    {L"MODERN LIGHTING", NULL, "r2_434",
     {L"ÉCLAIRAGE MODERNE", L"MODERNE BELEUCHTUNG", L"ILLUMINAZIONE MODERNA", L"ILUMINACIÓN MODERNA"}},
    {L"WORLD", NULL, "r2_435", {L"MONDE", L"WELT", L"MONDO", L"MUNDO"}},
    {L"CAMERA", NULL, "r2_436", {L"CAMÉRA", L"KAMERA", L"TELECAMERA", L"CÁMARA"}},
    {L"3D CAMERA", NULL, "r2_437", {L"CAMÉRA 3D", L"3D-KAMERA", L"TELECAMERA 3D", L"CÁMARA 3D"}},
    {L"TIME", NULL, "r2_438", {L"TEMPS", L"ZEIT", L"TEMPO", L"TIEMPO"}},
    {L"BLOOD AND GORE", NULL, "r2_439", {L"SANG ET GORE", L"BLUT UND GORE", L"SANGUE E GORE", L"SANGRE Y GORE"}},
    {L"FULL", NULL, "r2_440", {L"PLEIN", L"VOLL", L"PIENO", L"COMPLETO"}},
    {L"NO BLOOD", NULL, "r2_441", {L"PAS DE SANG", L"KEIN BLUT", L"NIENTE SANGUE", L"SIN SANGRE"}},
    {L"THE ORIGINAL'S POOLS OF BLOOD UNDER THE DEAD", NULL, "r2_442",
     {L"LES FLACHES DE SANG D'ORIGINE SOUS LES MORTS", L"DIE URSPRÜNGLICHEN BLUTLACHEN UNTER DEN TOTEN",
      L"LE POZZANGHERE DI SANGUE ORIGINALI SOTTO I MORTI", L"LOS CHARCOS DE SANGRE ORIGINALES BAJO LOS MUERTOS"}},
    {L"ON CARS, TYRES, FEET AND SHOTS TOO: BLOOD TRAILS, FOOTPRINTS AND STAINS", NULL, "r2_443",
     {L"AUSSI SUR LES VOITURES, PNEUS, PIEDS ET TIRS : TRAINEES, EMPREINTES ET TACHES DE SANG",
      L"AUCH AUF AUTOS, REIFEN, FÜSSEN UND SCHÜSSEN: BLUTSPUREN, FUSSABDRÜCKE UND FLECKEN",
      L"ANCHE SU AUTO, GOMME, PIEDI E SPARI: SCIAE, IMPRONTE E MACCHIE DI SANGUE",
      L"TAMBIÉN EN COCHES, NEUMÁTICOS, PIES Y DISPAROS: RASTROS, HUELLAS Y MANCHAS DE SANGRE"}},
    {L"MODERN LIGHTING: PER-PIXEL LIGHTS, THE SUN AND MOON, SHADOWS, SPECULAR AND WATER", NULL, "r2_444",
     {L"ÉCLAIRAGE MODERNE : LUMIÈRES PAR PIXEL, SOLEIL ET LUNE, OMBRES, REFLETS ET EAU",
      L"MODERNE BELEUCHTUNG: LICHT PRO PIXEL, SONNE UND MOND, SCHATTEN, GLANZ UND WASSER",
      L"ILLUMINAZIONE MODERNA: LUCI PER PIXEL, SOLE E LUNA, OMBRE, RIFLESSI E ACQUA",
      L"ILUMINACIÓN MODERNA: LUCES POR PÍXEL, SOL Y LUNA, SOMBRAS, BRILLOS Y AGUA"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the WEAPON WHEEL (its option, its binding's name, its helps and the
    // weapons' names in the hub; the names are also the game's, but the game's table has none of them in this form)
    {L"WEAPON WHEEL", NULL, "r2_414", {L"ROUE D'ARMES", L"WAFFENRAD", L"RUOTA DELLE ARMI", L"RUEDA DE ARMAS"}},
    {L"WHEEL SLOW MOTION", NULL, "r2_415",
     {L"RALENTI DE LA ROUE", L"WAFFENRAD-ZEITLUPE", L"RALLENTAMENTO RUOTA", L"CÁMARA LENTA DE LA RUEDA"}},
    {L"HOLD THE WEAPON WHEEL KEY TO PICK A WEAPON FROM A RING OF ALL YOU CARRY", NULL, "r2_416",
     {L"MAINTENIR LA TOUCHE DE LA ROUE D'ARMES POUR CHOISIR PARMI TOUTES VOS ARMES",
      L"WAFFENRAD-TASTE HALTEN, UM AUS ALLEN GETRAGENEN WAFFEN ZU WÄHLEN",
      L"TIENI PREMUTO IL TASTO DELLA RUOTA PER SCEGLIERE TRA TUTTE LE ARMI",
      L"MANTÉN LA TECLA DE LA RUEDA PARA ELEGIR ENTRE TODAS TUS ARMAS"}},
    {L"TIME RUNS AT A QUARTER OF THE SPEED WHILE THE WHEEL IS UP, IN SINGLE PLAYER", NULL, "r2_417",
     {L"LE TEMPS PASSE AU QUART DE LA VITESSE ROUE OUVERTE, EN SOLO",
      L"MIT OFFENEM RAD LÄUFT DIE ZEIT EIN VIERTEL SO SCHNELL, IM EINZELSPIELER",
      L"IL TEMPO SCORRE A UN QUARTO DELLA VELOCITÀ CON LA RUOTA APERTA, IN SINGLE PLAYER",
      L"EL TIEMPO VA A UN CUARTO DE VELOCIDAD CON LA RUEDA ABIERTA, EN UN JUGADOR"}},
    {L"FISTS", NULL, "r2_418", {L"POINGS", L"FÄUSTE", L"PUGNI", L"PUÑOS"}},
    {L"ELECTRO BATON", NULL, "r2_419",
     {L"MATRAQUE ÉLECTRIQUE", L"ELEKTROSCHLAGSTOCK", L"MANGANELLO ELETTRICO", L"PORRA ELÉCTRICA"}},
    {L"PISTOL", NULL, "r2_420", {L"PISTOLET", L"PISTOLE", L"PISTOLA", L"PISTOLA"}},
    {L"DUAL PISTOL", NULL, "r2_421", {L"DOUBLE PISTOLET", L"ZWEI PISTOLEN", L"DOPPIA PISTOLA", L"PISTOLA DOBLE"}},
    {L"MACHINE GUN", NULL, "r2_422", {L"MITRAILLEUSE", L"MASCHINENGEWEHR", L"MITRAGLIATRICE", L"AMETRALLADORA"}},
    {L"SILENCED MACHINE GUN", NULL, "r2_423",
     {L"MITRAILLEUSE SILENCIEUSE", L"SCHALLGEDÄMPFTES MG", L"MITRAGLIATRICE SILENZIATA", L"AMETRALLADORA SILENCIADA"}},
    {L"SHOTGUN", NULL, "r2_424", {L"FUSIL À POMPE", L"SCHROTFLINTE", L"FUCILE A POMPA", L"ESCOPETA"}},
    {L"ROCKET LAUNCHER", NULL, "r2_425",
     {L"LANCE-ROQUETTES", L"RAKETENWERFER", L"LANCIARAZZI", L"LANZACOHETES"}},
    {L"ELECTROGUN", NULL, "r2_426", {L"ÉLECTRO-FUSIL", L"ELEKTROWERFER", L"ELETTROFUCILE", L"ELECTROCAÑÓN"}},
    {L"FLAMETHROWER", NULL, "r2_427", {L"LANCE-FLAMMES", L"FLAMMENWERFER", L"LANCIAFIAMME", L"LANZALLAMAS"}},
    {L"MOLOTOV COCKTAIL", NULL, "r2_428", {L"COCKTAIL MOLOTOV", L"MOLOTOW-COCKTAIL", L"MOLOTOV", L"CÓCTEL MOLOTOV"}},
    {L"GRENADE", NULL, "r2_429", {L"GRENADE", L"GRANATE", L"GRANATA", L"GRANADA"}},
    {L"WEAPONS", NULL, "r2_430", {L"ARMES", L"WAFFEN", L"ARMI", L"ARMAS"}},
    {L"VEHICLE", NULL, "r2_431", {L"VÉHICULE", L"FAHRZEUG", L"VEICOLO", L"VEHÍCULO"}},
    {L"VEHICLE WEAPON", NULL, "r2_432",
     {L"ARME DE VÉHICULE", L"FAHRZEUGBEWAFFNUNG", L"ARMA DEL VEICOLO", L"ARMA DE VEHÍCULO"}},
    {L"VEHICLE WEAPONS", NULL, "r2_433",
     {L"ARMES DE VÉHICULE", L"FAHRZEUGBEWAFFNUNGEN", L"ARMI DEL VEICOLO", L"ARMAS DE VEHÍCULO"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL and MIXTAPE (port/src/radio_dial.cpp, mixtape.cpp)
    {L"RADIO DIAL", NULL, "r2_445", {L"CADRAN RADIO", L"RADIOSKALA", L"SCALA RADIO", L"SINTONIZADOR"}},
    {L"RADIO TUNING", NULL, "r2_446", {L"ACCORD RADIO", L"RADIOABSTIMMUNG", L"SINTONIA RADIO", L"SINTONÍA RADIO"}},
    {L"REMEMBER RADIO STATION", NULL, "r2_447",
     {L"MÉMORISER LA STATION", L"SENDER MERKEN", L"RICORDA LA STAZIONE", L"RECORDAR EMISORA"}},
    {L"TURN RADIO OFF", NULL, "r2_448", {L"COUPER LA RADIO", L"RADIO AUS", L"SPEGNI LA RADIO", L"APAGAR LA RADIO"}},
    {L"MIXTAPE SOURCE", NULL, "r2_449",
     {L"SOURCE MIXTAPE", L"MIXTAPE-QUELLE", L"SORGENTE MIXTAPE", L"FUENTE MIXTAPE"}},
    {L"MIXTAPE ORDER", NULL, "r2_450",
     {L"ORDRE MIXTAPE", L"MIXTAPE-REIHENFOLGE", L"ORDINE MIXTAPE", L"ORDEN MIXTAPE"}},
    {L"KNOB", NULL, "r2_451", {L"BOUTON", L"DREHKNOPF", L"MANOPOLA", L"PERILLA"}},
    {L"LIST", NULL, "r2_452", {L"LISTE", L"LISTE", L"LISTA", L"LISTA"}},
    {L"ALBUMS", NULL, "r2_453", {L"ALBUMS", L"ALBEN", L"ALBUM", L"ÁLBUMES"}},
    {L"SHUFFLE", NULL, "r2_454", {L"ALÉATOIRE", L"ZUFALL", L"CASUALE", L"ALEATORIO"}},
    {L"ALL ALBUMS", NULL, "r2_455", {L"TOUS LES ALBUMS", L"ALLE ALBEN", L"TUTTI GLI ALBUM", L"TODOS LOS ÁLBUMES"}},
    {L"HOLD NEXT STATION IN A CAR TO TUNE THE RADIO: THE RIGHT STICK TURNS THE KNOB", NULL, "r2_456",
     {L"MAINTENIR STATION SUIVANTE EN VOITURE ACCORDE LA RADIO : LE STICK DROIT TOURNE LE BOUTON",
      L"NÄCHSTER SENDER IM AUTO GEHALTEN STIMMT DAS RADIO AB: DER RECHTE STICK DREHT DEN KNOPF",
      L"TIENI PROSSIMA STAZIONE IN AUTO PER SINTONIZZARE: LA LEVA DESTRA GIRA LA MANOPOLA",
      L"MANTÉN EMISORA SIGUIENTE EN COCHE PARA SINTONIZAR: EL STICK DERECHO GIRA LA PERILLA"}},
    {L"KNOB: A DIAL WITH A NEEDLE; LIST: THE STATIONS ONE UNDER ANOTHER", NULL, "r2_457",
     {L"BOUTON : UN CADRAN AVEC UNE AIGUILLE ; LISTE : LES STATIONS L'UNE SOUS L'AUTRE",
      L"DREHKNOPF: EINE SKALA MIT NADEL; LISTE: DIE SENDER UNTEREINANDER",
      L"MANOPOLA: UNA SCALA CON L'AGO; LISTA: LE STAZIONI UNA SOTTO L'ALTRA",
      L"PERILLA: UN DIAL CON AGUJA; LISTA: LAS EMISORAS UNA DEBAJO DE OTRA"}},
    {L"GETTING INTO A CAR TUNES THE STATION YOU HEARD LAST, MIXTAPE TOO", NULL, "r2_458",
     {L"EN MONTANT EN VOITURE, LA DERNIÈRE STATION ENTENDUE, MIXTAPE AUSSI",
      L"BEIM EINSTEIGEN SPIELT DER ZULETZT GEHÖRTE SENDER, AUCH MIXTAPE",
      L"SALENDO IN AUTO RIPRENDE L'ULTIMA STAZIONE SENTITA, ANCHE MIXTAPE",
      L"AL SUBIR AL COCHE SUENA LA ÚLTIMA EMISORA OÍDA, TAMBIÉN MIXTAPE"}},
    {L"TURNED PAST THE LAST STATION THE RADIO GOES SILENT, BEFORE THE FIRST ONE BACK AGAIN", NULL, "r2_459",
     {L"AU-DELÀ DE LA DERNIÈRE STATION LA RADIO SE TAIT, AVANT LA PREMIÈRE ELLE REVIENT",
      L"HINTER DEM LETZTEN SENDER WIRD DAS RADIO STILL, VOR DEM ERSTEN WIEDER LAUT",
      L"OLTRE L'ULTIMA STAZIONE LA RADIO TACE, PRIMA DELLA PRIMA TORNA",
      L"MÁS ALLÁ DE LA ÚLTIMA EMISORA LA RADIO CALLA, ANTES DE LA PRIMERA VUELVE"}},
    {L"WHICH FOLDERS IN MEDIA PLAY: EVERY ALBUM OR ONE OF THEM", NULL, "r2_460",
     {L"QUELS DOSSIERS DE MEDIA JOUENT : TOUS LES ALBUMS OU UN SEUL",
      L"WELCHE ORDNER IN MEDIA SPIELEN: ALLE ALBEN ODER EINER",
      L"QUALI CARTELLE DI MEDIA SUONANO: TUTTI GLI ALBUM O UNO",
      L"QUÉ CARPETAS DE MEDIA SUENAN: TODOS LOS ÁLBUMES O UNA"}},
    {L"THE TRACKS IN FOLDER ORDER OR SHUFFLED", NULL, "r2_461",
     {L"LES PISTES DANS L'ORDRE DES DOSSIERS OU MÉLANGÉES", L"DIE TITEL IN ORDNERREIHENFOLGE ODER GEMISCHT",
      L"I BRANI NELL'ORDINE DELLE CARTELLE O MESCOLATI", L"LAS PISTAS EN ORDEN DE CARPETA O MEZCLADAS"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL (compat/src/pad.cpp)
    {L"ANALOGUE FEEL", NULL, "r2_462", {L"SENSIBILITÉ ANALOGIQUE", L"ANALOGGEFÜHL", L"TOCCO ANALOGICO", L"TACTO ANALÓGICO"}},
    {L"STEER DEAD ZONE", NULL, "r2_463", {L"ZONE MORTE DIRECTION", L"LENK-TOTZONE", L"ZONA MORTA STERZO", L"ZONA MUERTA GIRO"}},
    {L"STEER CURVE", NULL, "r2_464", {L"COURBE DIRECTION", L"LENKKURVE", L"CURVA STERZO", L"CURVA GIRO"}},
    {L"PEDAL CURVE", NULL, "r2_465", {L"COURBE PÉDALES", L"PEDALKURVE", L"CURVA PEDALI", L"CURVA PEDALES"}},
    {L"SMOOTH", NULL, "r2_466", {L"DOUX", L"WEICH", L"MORBIDO", L"SUAVE"}},
    {L"SNAPPY", NULL, "r2_467", {L"VIF", L"ZACKIG", L"PRONTO", L"RÁPIDO"}},
    {L"HEAVY", NULL, "r2_468", {L"LOURD", L"SCHWER", L"PESANTE", L"PESADO"}},
    {L"ANALOGUE PRESET FOR THE STICK AND THE TRIGGERS: ORIGINAL, SMOOTH, SNAPPY OR HEAVY", NULL, "r2_469",
     {L"PRÉRÉGLAGE ANALOGIQUE DU STICK ET DES GÂCHETTES : ORIGINAL, DOUX, VIF OU LOURD",
      L"ANALOG-VOREINSTELLUNG FÜR STICK UND TRIGGER: ORIGINAL, WEICH, ZACKIG ODER SCHWER",
      L"PRESET ANALOGICO DI LEVA E GRILLETTI: ORIGINALE, MORBIDO, PRONTO O PESANTE",
      L"PREAJUSTE ANALÓGICO DEL STICK Y LOS GATILLOS: ORIGINAL, SUAVE, RÁPIDO O PESADO"}},
    {L"HOW FAR THE STICK MUST MOVE BEFORE THE CAR STEERS", NULL, "r2_470",
     {L"DE COMBIEN LE STICK DOIT BOUGER AVANT QUE LA VOITURE TOURNE",
      L"WIE WEIT DER STICK BEWEGT WERDEN MUSS, BEVOR DAS AUTO LENKT",
      L"QUANTO DEVE MUOVERSI LA LEVA PRIMA CHE L'AUTO STERZI",
      L"CUÁNTO DEBE MOVERSE EL STICK ANTES DE QUE EL COCHE GIRE"}},
    {L"A HIGHER CURVE STEERS GENTLER WITH A SMALL PUSH AND STILL FULL AT THE END", NULL, "r2_471",
     {L"UNE COURBE PLUS HAUTE DIRIGE PLUS DOUCEMENT SUR UN PETIT MOUVEMENT, PLEIN AU BOUT",
      L"EINE HÖHERE KURVE LENKT BEI KLEINEM AUSSCHLAG SANFTER, AM ENDE VOLL",
      L"UNA CURVA PIÙ ALTA STERZA PIÙ DOLCE CON PICCOLI SPOSTAMENTI, PIENO IN FONDO",
      L"UNA CURVA MAYOR GIRA MÁS SUAVE CON UN PEQUEÑO MOVIMIENTO, LLENO AL FINAL"}},
    {L"A HIGHER CURVE GIVES LESS GAS FROM A SMALL PUSH OF THE TRIGGER", NULL, "r2_472",
     {L"UNE COURBE PLUS HAUTE DONNE MOINS DE GAZ SUR UNE PETITE PRESSION DE LA GÂCHETTE",
      L"EINE HÖHERE KURVE GIBT BEI KLEINEM TRIGGERDRUCK WENIGER GAS",
      L"UNA CURVA PIÙ ALTA DÀ MENO GAS CON UNA PICCOLA PRESSIONE DEL GRILETTO",
      L"UNA CURVA MAYOR DA MENOS GAS CON UNA PEQUEÑA PRESIÓN DEL GATILLO"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH (port/src/punch.cpp)
    {L"PUNCH", NULL, "r2_473", {L"COUP DE POING", L"SCHLAG", L"PUGNO", L"PUÑETAZO"}},
    {L"ATTACK WITH THE FISTS EVEN WITH A WEAPON DRAWN, ON FOOT: THE PUNCH KEY OR BUTTON", NULL, "r2_474",
     {L"ATTAQUER AUX POINGS MÊME AVEC UNE ARME SORTIE, À PIED : LA TOUCHE OU LE BOUTON DE COUP DE POING",
      L"MIT DEN FÄUSTEN ANGREIFEN, AUCH MIT GEZOGENER WAFFE, ZU FUSS: TASTE ODER KNOPF SCHLAG",
      L"ATTACCA CON I PUGNI ANCHE CON UN'ARMA IN MANO, A PIEDI: IL TASTO O IL BOTTONE PUGNO",
      L"ATACAR CON LOS PUÑOS AUN CON UN ARMA EN MANO, A PIE: LA TECLA O EL BOTÓN PUÑETAZO"}},
    // reG2-3D: MOTION BLUR (port/3D/pass3d.cpp)
    {L"MOTION BLUR", NULL, "r2_475", {L"FLOU DE MOUVEMENT", L"BEWEGUNGSUNSCHÄRFE", L"SFOCATURA DI MOVIMENTO", L"DESENFOQUE DE MOVIMIENTO"}},
    {L"THE 3D VIEW STREAKS WHEN THE CAMERA MOVES", NULL, "r2_476",
     {L"LA VUE 3D S'ÉTIRE QUAND LA CAMÉRA BOUGE", L"DIE 3D-ANSICHT ZIEHT STREIFEN, WENN DIE KAMERA SICH BEWEGT",
      L"LA VISTA 3D SI ALLUNGA QUANDO LA TELECAMERA SI MUOVE", L"LA VISTA 3D SE ALARGA CUANDO LA CÁMARA SE MUEVE"}},
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PAD PICTURE and the GAMEPAD LAYOUT page (port/src/pad_layout.cpp)
    {L"PAD PICTURE", NULL, "r2_477", {L"IMAGE MANETTE", L"PAD-BILD", L"IMMAGINE GAMEPAD", L"IMAGEN DEL MANDO"}},
    {L"XBOX", NULL, "r2_478", {L"XBOX", L"XBOX", L"XBOX", L"XBOX"}},
    {L"PLAYSTATION", NULL, "r2_479", {L"PLAYSTATION", L"PLAYSTATION", L"PLAYSTATION", L"PLAYSTATION"}},
    {L"NINTENDO", NULL, "r2_480", {L"NINTENDO", L"NINTENDO", L"NINTENDO", L"NINTENDO"}},
    {L"AUTO DRAWS THE PAD YOU PLAY WITH; THE BUTTON SYMBOLS IN THE MENUS FOLLOW IT TOO", NULL, "r2_481",
     {L"AUTO DESSINE LA MANETTE AVEC LAQUELLE VOUS JOUEZ ; LES SYMBOLES DES BOUTONS DANS LES MENUS LA SUIVENT AUSSI",
      L"AUTO ZEICHNET DAS PAD, MIT DEM DU SPIELST; DIE KNOPFSYMBOLE IN DEN MENÜS FOLGEN IHM AUCH",
      L"AUTO DISEGNA IL GAMEPAD CON CUI GIOCHI; ANCHE I SIMBOLI DEI BOTTONI NEI MENU LO SEGUONO",
      L"AUTO DIBUJA EL MANDO CON EL QUE JUEGAS; LOS SÍMBOLOS DE LOS BOTONES EN LOS MENÚS TAMBIÉN LO SIGUEN"}},
    {L"GAMEPAD LAYOUT", NULL, "r2_482", {L"DISPOSITION MANETTE", L"PAD-BELEGUNG", L"DISPOSIZIONE GAMEPAD", L"DISPOSICIÓN DEL MANDO"}},
    {L"ON FOOT", NULL, "r2_483", {L"À PIED", L"ZU FUSS", L"A PIEDI", L"A PIE"}},
    {L"IN A CAR", NULL, "r2_484", {L"EN VOITURE", L"IM AUTO", L"IN AUTO", L"EN COCHE"}},
    {L"GAS", NULL, "r2_485", {L"ACCÉLÉRATEUR", L"GAS", L"ACCELERATORE", L"ACELERADOR"}},
    {L"BRAKE", NULL, "r2_486", {L"FREIN", L"BREMSE", L"FRENO", L"FRENO"}},
    {L"HANDBRAKE", NULL, "r2_487", {L"FREIN À MAIN", L"HANDBREMSE", L"FRENO A MANO", L"FRENO DE MANO"}},
    {L"JUMP", NULL, "r2_488", {L"SAUT", L"SPRUNG", L"SALTO", L"SALTO"}},
    {L"TAUNT", NULL, "r2_489", {L"NARGUER", L"SPOTT", L"PROVOCA", L"BURLA"}},
    {L"HORN", NULL, "r2_490", {L"KLAXON", L"HUPE", L"CLACSON", L"CLÁXON"}},
    {L"LOOK FURTHER", NULL, "r2_491", {L"VOIR PLUS LOIN", L"WEITER SCHAUEN", L"GUARDA PIÙ LONTANO", L"MIRAR MÁS LEJOS"}},
    {L"STEER", NULL, "r2_492", {L"DIRECTION", L"LENKEN", L"STERZA", L"GIRAR"}},
    {L"MOVE", NULL, "r2_493", {L"DÉPLACEMENT", L"BEWEGEN", L"MOVIMENTO", L"MOVER"}},
    {L"AIM", NULL, "r2_494", {L"VISER", L"ZIELEN", L"MIRA", L"APUNTAR"}},
    {L"MENU", NULL, "r2_495", {L"MENU", L"MENÜ", L"MENU", L"MENÚ"}},
    {L"LOOK", NULL, "r2_496", {L"REGARD", L"BLICK", L"GUARDA", L"MIRAR"}},
    {L"PREV", NULL, "r2_497", {L"PRÉC", L"ZUR", L"PREC", L"ANT"}},
    {L"NEXT", NULL, "r2_498", {L"SUIV", L"NÄCH", L"SUCC", L"SIG"}},
    {L"WHEEL", NULL, "r2_499", {L"ROUE", L"RAD", L"RUOTA", L"RUEDA"}},
    {L"EXIT", NULL, "r2_500", {L"SORTIR", L"AUSSTEIGEN", L"ESCI", L"SALIR"}},
    // reG2-3D (docs-3d/STATUS-3D.md, turn 540): FONTS
    {L"FONTS", NULL, "r2_501", {L"POLICES", L"SCHRIFTEN", L"CARATTERI", L"FUENTES"}},
    {L"ALL TEXT FROM THE GAME'S FONTS REBUILT AS SMOOTH OUTLINES, SHARP AT ANY SCREEN SIZE", NULL, "r2_502",
     {L"TOUT LE TEXTE DES POLICES DU JEU RECONSTRUITES EN CONTOURS LISSES, NET À TOUTE TAILLE D'ÉCRAN",
      L"JEDER TEXT AUS DEN SCHRIFTEN DES SPIELS, ALS GLATTE UMRISSE NEU GEBAUT, SCHARF IN JEDER BILDSCHIRMGRÖSSE",
      L"OGNI TESTO DAI CARATTERI DEL GIOCO RICOSTRUITI IN CONTORNI LISCI, NITIDO A OGNI DIMENSIONE DELLO SCHERMO",
      L"TODO EL TEXTO DE LAS FUENTES DEL JUEGO RECONSTRUIDAS EN CONTORNOS SUAVES, NÍTIDO EN CUALQUIER TAMAÑO DE PANTALLA"}},
    {L"THE ORIGINAL PIXEL TEXT", NULL, "r2_503",
     {L"LE TEXTE ORIGINAL EN PIXELS", L"DER ORIGINAL-PIXELTEXT", L"IL TESTO ORIGINALE IN PIXEL",
      L"EL TEXTO ORIGINAL EN PÍXELES"}},
    {L"GTA SAN ANDREAS STYLE: WEAPON BOX WITH AMMO, CLOCK, ARMOR AND HEALTH BARS AND GREEN CASH AT THE TOP RIGHT", NULL, "r2_508",
     {L"STYLE GTA SAN ANDREAS : ARME ET MUNITIONS, HORLOGE, BARRES D'ARMURE ET DE SANTÉ ET ARGENT VERT EN HAUT À DROITE",
      L"STIL VON GTA SAN ANDREAS: WAFFE MIT MUNITION, UHR, BALKEN FÜR PANZERUNG UND LEBEN UND GRÜNES GELD OBEN RECHTS",
      L"STILE GTA SAN ANDREAS: ARMA CON MUNIZIONI, OROLOGIO, BARRE DI ARMATURA E SALUTE E DENARO VERDE IN ALTO A DESTRA",
      L"ESTILO GTA SAN ANDREAS: ARMA CON MUNICIÓN, RELOJ, BARRAS DE BLINDAJE Y SALUD Y DINERO VERDE ARRIBA A LA DERECHA"}},
    {L"3D VIEW", NULL, "r2_509", {L"VUE 3D", L"3D-ANSICHT", L"VISTA 3D", L"VISTA 3D"}},
    {L"RENDERER", NULL, "r2_510", {L"MOTEUR DE RENDU", L"RENDERER", L"RENDERER", L"RENDERIZADOR"}},
    {L"START IN THE 3D VIEW BEHIND THE CHARACTER (V SWITCHES THE VIEW IN GAME)", NULL, "r2_511",
     {L"COMMENCER EN VUE 3D DERRIÈRE LE PERSONNAGE (V CHANGE DE VUE EN JEU)",
      L"IN DER 3D-ANSICHT HINTER DER FIGUR BEGINNEN (V WECHSELT DIE ANSICHT IM SPIEL)",
      L"INIZIA NELLA VISTA 3D DIETRO IL PERSONAGGIO (V CAMBIA VISTA IN GIOCO)",
      L"EMPEZAR EN LA VISTA 3D DETRÁS DEL PERSONAJE (V CAMBIA LA VISTA EN EL JUEGO)"}},
    // reG2-3D (turn 1011): PATH TRACING and its helps
    {L"PATH TRACING", NULL, "r2_591", {L"PATH TRACING", L"PATH TRACING", L"PATH TRACING", L"PATH TRACING"}},
    {L"LIGHT, SHADOWS AND REFLECTIONS BY TRACED RAYS. NEEDS A FAST GRAPHICS CARD", NULL, "r2_592",
     {L"LUMIÈRE, OMBRES ET REFLETS PAR LANCER DE RAYONS. DEMANDE UNE CARTE GRAPHIQUE RAPIDE",
      L"LICHT, SCHATTEN UND SPIEGELUNGEN MIT VERFOLGTEN STRAHLEN. BRAUCHT EINE SCHNELLE GRAFIKKARTE",
      L"LUCE, OMBRE E RIFLESSI CON RAGGI TRACCIATI. SERVE UNA SCHEDA GRAFICA VELOCE",
      L"LUZ, SOMBRAS Y REFLEJOS CON RAYOS TRAZADOS. NECESITA UNA TARJETA GRÁFICA RÁPIDA"}},
    {L"THIS GRAPHICS CARD OR ITS DRIVER CANNOT TRACE RAYS", NULL, "r2_593",
     {L"CETTE CARTE GRAPHIQUE OU SON PILOTE NE GÈRE PAS LE LANCER DE RAYONS",
      L"DIESE GRAFIKKARTE ODER IHR TREIBER KANN KEINE STRAHLEN VERFOLGEN",
      L"QUESTA SCHEDA GRAFICA O IL SUO DRIVER NON SUPPORTA IL RAY TRACING",
      L"ESTA TARJETA GRÁFICA O SU CONTROLADOR NO ADMITE EL TRAZADO DE RAYOS"}},
    {L"VULKAN RENDERS THE 3D VIEW AND THE TOP-DOWN SHADOWS", NULL, "r2_512",
     {L"VULKAN AFFICHE LA VUE 3D ET LES OMBRES DE LA VUE DE DESSUS",
      L"VULKAN ZEICHNET DIE 3D-ANSICHT UND DIE SCHATTEN DER DRAUFSICHT",
      L"VULKAN DISEGNA LA VISTA 3D E LE OMBRE DELLA VISTA DALL'ALTO",
      L"VULKAN DIBUJA LA VISTA 3D Y LAS SOMBRAS DE LA VISTA DESDE ARRIBA"}},
    {L"OPENGL RENDERS THE 3D VIEW AND THE TOP-DOWN SHADOWS", NULL, "r2_513",
     {L"OPENGL AFFICHE LA VUE 3D ET LES OMBRES DE LA VUE DE DESSUS",
      L"OPENGL ZEICHNET DIE 3D-ANSICHT UND DIE SCHATTEN DER DRAUFSICHT",
      L"OPENGL DISEGNA LA VISTA 3D E LE OMBRE DELLA VISTA DALL'ALTO",
      L"OPENGL DIBUJA LA VISTA 3D Y LAS SOMBRAS DE LA VISTA DESDE ARRIBA"}},
    {L"PLAY", NULL, "r2_514", {L"JEU", L"SPIEL", L"GIOCO", L"JUEGO"}},
    {L"RANDOM", NULL, "r2_515", {L"AU HASARD", L"ZUFÄLLIG", L"A CASO", L"AL AZAR"}},
    {L"SAVE THE GAME AT ANY TIME FROM THE PAUSE MENU, INTO ONE OF TEN SLOTS", NULL, "r2_516",
     {L"SAUVEGARDER À TOUT MOMENT DEPUIS LE MENU PAUSE, DANS UN DES DIX EMPLACEMENTS",
      L"DAS SPIEL JEDERZEIT IM PAUSEMENÜ SPEICHERN, AUF EINEM VON ZEHN PLÄTZEN",
      L"SALVA IN QUALSIASI MOMENTO DAL MENU DI PAUSA, IN UNO DI DIECI SLOT",
      L"GUARDA EN CUALQUIER MOMENTO DESDE EL MENÚ DE PAUSA, EN UNA DE DIEZ RANURAS"}},
    {L"THE 3D CAMERA TURNS WITH THE VEHICLE", NULL, "r2_517",
     {L"LA CAMÉRA 3D TOURNE AVEC LE VÉHICULE", L"DIE 3D-KAMERA DREHT SICH MIT DEM FAHRZEUG",
      L"LA TELECAMERA 3D GIRA CON IL VEICOLO", L"LA CÁMARA 3D GIRA CON EL VEHÍCULO"}},
    {L"PAUSE MENU", NULL, "r2_518", {L"MENU PAUSE", L"PAUSEMENÜ", L"MENU DI PAUSA", L"MENÚ DE PAUSA"}},
    {L"LOAD", NULL, "r2_519", {L"CHARGER", L"LADEN", L"CARICA", L"CARGAR"}},
    {L"BRIEF", NULL, "r2_520", {L"MESSAGES", L"NACHRICHTEN", L"MESSAGGI", L"MENSAJES"}},
    {L"STATS", NULL, "r2_521", {L"STATISTIQUES", L"STATISTIKEN", L"STATISTICHE", L"ESTADÍSTICAS"}},
    {L"LEGEND", NULL, "r2_522", {L"LÉGENDE", L"LEGENDE", L"LEGENDA", L"LEYENDA"}},
    {L"NO SAVED GAMES", NULL, "r2_523", {L"AUCUNE SAUVEGARDE", L"KEINE SPIELSTÄNDE", L"NESSUN SALVATAGGIO", L"NO HAY PARTIDAS GUARDADAS"}},
    {L"MAP UNAVAILABLE", NULL, "r2_524",
     {L"CARTE INDISPONIBLE", L"KARTE NICHT VERFÜGBAR", L"MAPPA NON DISPONIBILE", L"MAPA NO DISPONIBLE"}},
    {L"NO STATISTICS", NULL, "r2_525", {L"AUCUNE STATISTIQUE", L"KEINE STATISTIKEN", L"NESSUNA STATISTICA", L"SIN ESTADÍSTICAS"}},
    {L"RADIO OFF", NULL, "r2_526", {L"RADIO ÉTEINTE", L"RADIO AUS", L"RADIO SPENTA", L"RADIO APAGADA"}},
    {L"TABS", NULL, "r2_527", {L"ONGLETS", L"REITER", L"SCHEDE", L"PESTAÑAS"}},
    {L"OPEN", NULL, "r2_528", {L"OUVRIR", L"ÖFFNEN", L"APRI", L"ABRIR"}},
    {L"ITEM", NULL, "r2_529", {L"LIGNE", L"ZEILE", L"VOCE", L"OPCIÓN"}},
    {L"CHANGE", NULL, "r2_530", {L"CHANGER", L"ÄNDERN", L"CAMBIA", L"CAMBIAR"}},
    {L"ZOOM", NULL, "r2_531", {L"ZOOM", L"ZOOM", L"ZOOM", L"ZOOM"}},
    {L"CENTRE", NULL, "r2_532", {L"CENTRER", L"ZENTRIEREN", L"CENTRA", L"CENTRAR"}},
    {L"SPACE", NULL, "r2_533", {L"ESPACE", L"LEERTASTE", L"SPAZIO", L"ESPACIO"}},
    {L"ARROWS", NULL, "r2_534", {L"FLÈCHES", L"PFEILE", L"FRECCE", L"FLECHAS"}},
    {L"D-PAD", NULL, "r2_535", {L"CROIX", L"STEUERKREUZ", L"CROCE", L"CRUCETA"}},
    {L"UP/DOWN", NULL, "r2_536", {L"HAUT/BAS", L"AUF/AB", L"SU/GIÙ", L"ARRIBA/ABAJO"}},
    {L"LEFT/RIGHT", NULL, "r2_537", {L"GAUCHE/DROITE", L"LINKS/RECHTS", L"SINISTRA/DESTRA", L"IZQUIERDA/DERECHA"}},
    {L"STICK", NULL, "r2_538", {L"STICK", L"STICK", L"STICK", L"STICK"}},
    {L"TAP", NULL, "r2_539", {L"TOUCHER", L"TIPPEN", L"TOCCA", L"TOCAR"}},
    {L"TAP TAB", NULL, "r2_540", {L"TOUCHER ONGLET", L"REITER TIPPEN", L"TOCCA SCHEDA", L"TOCAR PESTAÑA"}},
    {L"SWITCH", NULL, "r2_541", {L"CHANGER", L"WECHSELN", L"CAMBIA", L"CAMBIAR"}},
    {L"DRAG", NULL, "r2_542", {L"GLISSER", L"ZIEHEN", L"TRASCINA", L"ARRASTRAR"}},
    {L"PINCH", NULL, "r2_543", {L"PINCER", L"ZWEI FINGER", L"PIZZICA", L"PELLIZCAR"}},
    // reG2-3D: BLOOM under the Vulkan renderer
    {L"IN THE 3D VIEW BRIGHT SURFACES LIGHT WHAT IS BESIDE THEM", NULL, "r2_544",
     {L"EN VUE 3D, LES SURFACES CLAIRES ECLAIRENT CE QUI LES ENTOURE", L"IN DER 3D-ANSICHT BELEUCHTEN HELLE FLÄCHEN IHRE UMGEBUNG",
      L"NELLA VISTA 3D LE SUPERFICI CHIARE ILLUMINANO I DINTORNI", L"EN LA VISTA 3D LAS SUPERFICIES CLARAS ILUMINAN SU ENTORNO"}},    // reG2-3D (turn 806): the 3D view's aiming settings, the CONTROLS page's AIMING and PAD groups, the DISPLAY page's
    // MINIMAP group, the CAMERA page's 2D CAMERA group and MODE
    {L"AIM ASSIST", NULL, "r2_545", {L"AIDE A LA VISEE", L"ZIELHILFE", L"ASSISTENZA MIRA", L"AYUDA DE PUNTERIA"}},
    {L"AIM ASSIST RANGE", NULL, "r2_546", {L"PORTEE DE L'AIDE", L"ZIELHILFE-REICHWEITE", L"PORTATA MIRA", L"ALCANCE DE AYUDA"}},
    {L"AIM LEAD", NULL, "r2_547", {L"AVANCE DE VISEE", L"ZIELVORHALT", L"ANTICIPO MIRA", L"ADELANTO DE PUNTERIA"}},
    {L"AIM VIEW", NULL, "r2_548", {L"VUE DE VISEE", L"ZIELANSICHT", L"VISTA DI MIRA", L"VISTA DE PUNTERIA"}},
    {L"3D SHOTS", NULL, "r2_549", {L"TIRS EN 3D", L"3D-SCHUESSE", L"COLPI 3D", L"DISPAROS 3D"}},
    {L"RETICLE", NULL, "r2_550", {L"RETICULE", L"VISIER", L"RETICOLO", L"RETICULA"}},
    {L"AIMING", NULL, "r2_551", {L"VISEE", L"ZIELEN", L"MIRA", L"PUNTERIA"}},
    {L"PAD", NULL, "r2_552", {L"MANETTE", L"GAMEPAD", L"PAD", L"MANDO"}},
    {L"2D CAMERA", NULL, "r2_553", {L"CAMERA 2D", L"2D-KAMERA", L"CAMERA 2D", L"CAMARA 2D"}},
    {L"MODE", NULL, "r2_554", {L"MODE", L"MODUS", L"MODALITA", L"MODO"}},
    {L"MODERN", NULL, "r2_555", {L"MODERNE", L"MODERN", L"MODERNO", L"MODERNO"}},
    {L"FAR", NULL, "r2_556", {L"LOIN", L"WEIT", L"LONTANO", L"LEJOS"}},
    {L"ON THE PAD IN THE 3D VIEW: THE CROSSHAIR TAKES A BODY NEAR IT, AN AGGRESSOR FIRST", NULL, "r2_557",
     {L"SUR MANETTE EN VUE 3D: LE VISEUR PREND UN CORPS PROCHE, UN AGRESSEUR D'ABORD", L"AUF DEM GAMEPAD IN DER 3D-ANSICHT: DAS VISIER NIMMT EINEN KÖRPER IN DER NÄHE, ZUERST EINEN ANGREIFER",
      L"SUL PAD NELLA VISTA 3D: IL MIRINO PRENDE UN CORPO VICINO, PRIMA UN AGGRESSORE", L"EN EL MANDO EN LA VISTA 3D: LA MIRA TOMA UN CUERPO CERCANO, PRIMERO UN AGRESOR"}},
    {L"HOW FAR THE AIM ASSIST LOCKS: CLOSE IN ONLY", NULL, "r2_558",
     {L"JUSQU'OU L'AIDE VERROUILLE: TOUT PRES", L"WIE WEIT DIE ZIELHILFE FESST: NUR GANZ NAH",
      L"QUANTO LONTANO AGGANCIA LA MIRA: SOLO DA VICINO", L"HASTA DONDE FIJA LA AYUDA: SOLO MUY CERCA"}},
    {L"HOW FAR THE AIM ASSIST LOCKS: A FEW CARS AHEAD", NULL, "r2_559",
     {L"JUSQU'OU L'AIDE VERROUILLE: QUELQUES VOITURES DEVANT", L"WIE WEIT DIE ZIELHILFE FESST: EIN PAAR AUTOS WEITER",
      L"QUANTO LONTANO AGGANCIA LA MIRA: QUALCHE AUTO AVANTI", L"HASTA DONDE FIJA LA AYUDA: UNOS COCHES MAS ALLA"}},
    {L"HOW FAR THE AIM ASSIST LOCKS: ACROSS THE STREET", NULL, "r2_560",
     {L"JUSQU'OU L'AIDE VERROUILLE: DE L'AUTRE COTE DE LA RUE", L"WIE WEIT DIE ZIELHILFE FESST: ÜBER DIE STRASSE",
      L"QUANTO LONTANO AGGANCIA LA MIRA: DALL'ALTRA PARTE DELLA STRADA", L"HASTA DONDE FIJA LA AYUDA: AL OTRO LADO DE LA CALLE"}},
    {L"THE SHOT GOES WHERE A RUNNING BODY WILL BE WHEN IT GETS THERE", NULL, "r2_561",
     {L"LE TIR VA OU LE CORPS QUI COURT SERA QUAND IL ARRIVERA", L"DER SCHUSS GEHT DORTHIN, WO DER LAUFENDE KÖRPER DANN IST",
      L"IL COLPO VA DOVE SARA IL CORPO CHE CORRE QUANDO ARRIVA", L"EL DISPARO VA DONDE ESTARA EL CUERPO QUE CORRE AL LLEGAR"}},
    {L"THE SHOT GOES WHERE THE BODY IS", NULL, "r2_562",
     {L"LE TIR VA OU LE CORPS EST", L"DER SCHUSS GEHT DORTHIN, WO DER KÖRPER IST",
      L"IL COLPO VA DOVE IL CORPO E", L"EL DISPARO VA DONDE ESTA EL CUERPO"}},
    {L"WHILE AIMING THE VIEW COMES IN OVER THE RIGHT SHOULDER", NULL, "r2_563",
     {L"EN VISANT, LA VUE SE RAPPROCHE AU-DESSUS DE L'EPAULE DROITE", L"BEIM ZIELEN KOMMT DIE ANSICHT ÜBER DIE RECHTE SCHULTER",
      L"MENTRE MIRI, LA VISTA SI AVVICINA SOPRA LA SPALLA DESTRA", L"AL APUNTAR, LA VISTA SE ACERCA SOBRE EL HOMBRO DERECHO"}},
    {L"THE CAMERA STAYS BEHIND THE CHARACTER WHILE AIMING", NULL, "r2_564",
     {L"LA CAMERA RESTE DERRIERE LE PERSONNAGE EN VISANT", L"DIE KAMERA BLEIBT BEIM ZIELEN HINTER DER FIGUR",
      L"LA CAMERA RESTA DIETRO IL PERSONAGGIO MENTRE MIRI", L"LA CAMARA SE QUEDA DETRAS DEL PERSONAJE AL APUNTAR"}},
    {L"YOUR SHOTS CLIMB AND DROP WITH THE AIM, ONTO A ROOF, A RAMP OR A BRIDGE", NULL, "r2_565",
     {L"VOS TIRS MONTENT ET DESCENDENT AVEC LA VISEE, SUR UN TOIT, UNE RAMPE OU UN PONT", L"DEINE SCHUESSE STEIGEN UND FALLEN MIT DEM ZIEL, AUF EIN DACH, EINE RAMPE ODER EINE BRÜCKE",
      L"I TUOI COLPI SALGONO E SCENDONO CON LA MIRA, SU UN TETTO, UNA RAMPA O UN PONTE", L"TUS DISPAROS SUBEN Y BAJAN CON LA PUNTERIA, A UN TEJADO, UNA RAMPA O UN PUENTE"}},
    {L"YOUR SHOTS FLY ON YOUR OWN LEVEL", NULL, "r2_566",
     {L"VOS TIRS VOLENT A VOTRE NIVEAU", L"DEINE SCHUESSE FLIEGEN AUF DEINER EBENE",
      L"I TUOI COLPI VOLANO AL TUO LIVELLO", L"TUS DISPAROS VUELAN A TU NIVEL"}},
    {L"THE ORIGINAL GAME: CLASSIC CONTROLS AND HUD, NO SHADERS, NO WEATHER, NO EXTRAS", NULL, "r2_567",
     {L"LE JEU D'ORIGINE: COMMANDES ET AFFICHAGE CLASSIQUES, SANS SHADERS, SANS METEO, SANS EXTRAS", L"DAS ORIGINALSPIEL: KLASSISCHE STEUERUNG UND ANZEIGE, OHNE SHADER, OHNE WETTER, OHNE EXTRAS",
      L"IL GIOCO ORIGINALE: COMANDI E SCHERMO CLASSICI, SENZA SHADER, SENZA METEO, SENZA EXTRA", L"EL JUEGO ORIGINAL: CONTROLES Y PANTALLA CLASICOS, SIN SHADERS, SIN CLIMA, SIN EXTRAS"}},
    {L"THE PORT'S OWN DEFAULTS: NEW HUD, DAY-NIGHT CYCLE, HYBRID CONTROLS, THE 3D VIEW'S AIM ASSIST AND 3D SHOTS", NULL, "r2_568",
     {L"LES REGLAGES DU PORT: NOUVEL AFFICHAGE, CYCLE JOUR-NUIT, COMMANDES HYBRIDES, L'AIDE A LA VISEE ET LES TIRS 3D", L"DIE EINSTELLUNGEN DES PORTS: NEUE ANZEIGE, TAG-NACHT-ZYKLUS, HYBRID-STEUERUNG, ZIELHILFE UND 3D-SCHUESSE",
      L"LE IMPOSTAZIONI DELLA PORT: NUOVO SCHERMO, CICLO GIORNO-NOTTE, COMANDI IBRIDI, ASSISTENZA MIRA E COLPI 3D", L"LOS AJUSTES DEL PORT: NUEVA PANTALLA, CICLO DIA-NOCHE, CONTROLES HIBRIDOS, AYUDA DE PUNTERIA Y DISPAROS 3D"}},
    {L"EVERYTHING ON AND AT ITS MOST: THE BRIGHTEST LIGHTS, ANTI-ALIASING, FULL BLOOD AND GORE, WEATHER, FAR AIM ASSIST", NULL, "r2_573",
     {L"TOUT ACTIVE AU MAXIMUM: LUMIERES AU PLUS FORT, ANTICRENELAGE, SANG ET GORE COMPLETS, METEO, AIDE A LA VISEE LOINTAINE", L"ALLES AN UND AUFS HOECHSTE: HELLSTE LICHTER, KANTENGLAETTUNG, VOLLES BLUT UND GORE, WETTER, WEITE ZIELHILFE",
      L"TUTTO ATTIVO AL MASSIMO: LUCI PIU FORTI, ANTIALIASING, SANGUE E GORE COMPLETI, METEO, ASSISTENZA MIRA LONTANA", L"TODO ACTIVADO AL MAXIMO: LUCES MAS FUERTES, ANTIALIASING, SANGRE Y GORE COMPLETOS, CLIMA, AYUDA DE PUNTERIA LEJANA"}},
    {L"YOUR OWN MIX OF THE OPTIONS", NULL, "r2_569", {L"VOTRE PROPRE MELANGE D'OPTIONS", L"DEINE EIGENE MISCHUNG DER OPTIONEN",
      L"LA TUA MISCELA DI OPZIONI", L"TU PROPIA MEZCLA DE OPCIONES"}},
    // reG2-3D (turn 819): the CONTROLS value HYBRID (t741) and the AIM ASSIST RANGE value CLOSE, which had no translation
    {L"HYBRID", NULL, "r2_570", {L"HYBRIDE", L"HYBRID", L"IBRIDO", L"HÍBRIDO"}},
    {L"CLOSE", NULL, "r2_571", {L"PROCHE", L"NAH", L"VICINO", L"CERCA"}},
    // reG2-3D (turn 828): MODE's middle value, the port's own defaults
    {L"RE-G2", NULL, "r2_572", {L"RE-G2", L"RE-G2", L"RE-G2", L"RE-G2"}},
    // reG2-3D (turn 831): BULLET MAGNET, the aim assist's new switch and its two helps
    {L"BULLET MAGNET", NULL, "r2_574", {L"AIMANT A BALLES", L"KUGELMAGNET", L"MAGNETE PROIETTILI", L"IMAN DE BALAS"}},
    {L"YOUR SHOTS FOLLOW THE LOCKED BODY THROUGH THE AIR AND REACH IT, EVEN WHEN IT TURNS", NULL, "r2_575",
     {L"VOS TIRS SUIVENT LE CORPS VERROUILLE DANS LES AIRS ET L'ATTEIGNENT, MEME S'IL TOURNE",
      L"DEINE SCHUESSE FOLGEN DEM GESPERRTEN KÖRPER DURCH DIE LUFT UND ERREICHEN IHN, AUCH WENN ER SICH DREHT",
      L"I TUOI COLPI SEGUONO IN ARIA IL CORPO AGGANCIATO E LO COLPISCONO, ANCHE SE CAMBIA DIREZIONE",
      L"TUS DISPAROS SIGUEN POR EL AIRE AL CUERPO FIJADO Y LO ALCANZAN, AUNQUE GIRE"}},
    {L"YOUR SHOTS FLY STRAIGHT FROM THE GUN", NULL, "r2_576",
     {L"VOS TIRS PARTENT DROIT DEVANT LE CANON", L"DEINE SCHUESSE FLIEGEN GERADE AUS DER WAFFE",
      L"I TUOI COLPI VOLANO DRITTI DALLA PISTOLA", L"TUS DISPAROS VUELAN RECTOS DESDE EL ARMA"}},
    // reG2-3D (turn 848): DUALSENSE, the adaptive trigger effects' switch and its two helps
    {L"DUALSENSE", NULL, "r2_577", {L"DUALSENSE", L"DUALSENSE", L"DUALSENSE", L"DUALSENSE"}},
    {L"ON A DUALSENSE PAD: TRIGGER RESISTANCE AND KICKBACK BY CAR AND SPEED, AND ON ROUGH GROUND", NULL, "r2_578",
     {L"SUR UNE MANETTE DUALSENSE: RESISTANCE ET REBOND DES GACHETTES SELON LA VOITURE ET LA VITESSE, ET SUR LES SOLS ACCIDENTES",
      L"AM DUALSENSE-PAD: WIDERSTAND UND RUECKSTOSS DER TRIGGER NACH AUTO UND TEMPO, UND AUF RAUHEM BODEN",
      L"SU UN PAD DUALSENSE: RESISTENZA E RIMBALZO DEI GRILETTI SECONDO AUTO E VELOCITA, E SUL TERRENO SGRETOLATO",
      L"EN UN MANDO DUALSENSE: RESISTENCIA Y REBOTE DE LOS GATILLOS SEGUN COCHE Y VELOCIDAD, Y EN TERRENO IRREGULAR"}},
    {L"NO ADAPTIVE TRIGGER EFFECTS: THE TRIGGERS WORK AS PLAIN BUTTONS", NULL, "r2_579",
     {L"AUCUN EFFET ADAPTATIF: LES GACHETTES SONT DE SIMPLES BOUTONS",
      L"KEINE ADAPTIVEN TRIGGER-EFFEKTE: DIE TRIGGER SIND EINFACHE TASTEN",
      L"NESSUN EFFETTO ADATTIVO: I GRILETTI SONO SEMPLICI TASTI",
      L"SIN EFECTOS ADAPTATIVOS: LOS GATILLOS SON SIMPLES BOTONES"}},
    // reG2-3D (turn 904): deleting a save in the LOAD GAME list and on SAVE GAME
    {L"DELETE SAVE", NULL, "r2_580", {L"EFFACER LA SAUVEGARDE", L"SPIELSTAND LÖSCHEN", L"ELIMINA SALVATAGGIO", L"BORRAR PARTIDA"}},
    {L"DELETE", NULL, "r2_581", {L"EFFACER", L"LÖSCHEN", L"ELIMINA", L"BORRAR"}},
    {L"DELETE %ls?", NULL, "r2_582", {L"EFFACER %ls ?", L"%ls LÖSCHEN?", L"ELIMINA %ls?", L"¿BORRAR %ls?"}},
    // reG2-3D (turn 997): the CONTROLS page's GENERAL subpage title
    {L"GENERAL", NULL, "r2_583", {L"GÉNÉRAL", L"ALLGEMEIN", L"GENERALE", L"GENERAL"}},
    // reG2-3D: VEHICLE HANDLING (port/src/driving.cpp)
    {L"VEHICLE HANDLING", NULL, "r2_584", {L"CONDUITE", L"FAHRVERHALTEN", L"GUIDA VEICOLI", L"CONDUCCIÓN"}},
    {L"THE ORIGINAL GTA2 HANDLING", NULL, "r2_585",
     {L"LA CONDUITE DU GTA2 ORIGINAL", L"DAS FAHRVERHALTEN DES ORIGINALEN GTA2", L"LA GUIDA DEL GTA2 ORIGINALE",
      L"LA CONDUCCIÓN DEL GTA2 ORIGINAL"}},
    {L"TYRES WITH REAL GRIP, SMOOTH STEERING AND HANDBRAKE DRIFTS. TRAFFIC DRIVES AS BEFORE", NULL, "r2_586",
     {L"PNEUS AVEC VRAIE ADHÉRENCE, DIRECTION DOUCE ET DÉRAPAGES AU FREIN À MAIN. LE TRAFIC NE CHANGE PAS",
      L"REIFEN MIT ECHTER HAFTUNG, WEICHE LENKUNG UND DRIFTS MIT DER HANDBREMSE. DER VERKEHR FÄHRT WIE BISHER",
      L"GOMME CON VERA ADERENZA, STERZO FLUIDO E DERAPATE COL FRENO A MANO. IL TRAFFICO NON CAMBIA",
      L"NEUMÁTICOS CON AGARRE REAL, DIRECCIÓN SUAVE Y DERRAPES CON EL FRENO DE MANO. EL TRÁFICO NO CAMBIA"}},
    // reG2-3D (turn 1047): QUALITY (port/3D/device_tier.cpp)
    {L"QUALITY", NULL, "r2_594", {L"QUALITÉ", L"QUALITÄT", L"QUALITÀ", L"CALIDAD"}},
    {L"LOW", NULL, "r2_595", {L"BASSE", L"NIEDRIG", L"BASSA", L"BAJA"}},
    {L"MEDIUM", NULL, "r2_596", {L"MOYENNE", L"MITTEL", L"MEDIA", L"MEDIA"}},
    {L"HIGH", NULL, "r2_597", {L"HAUTE", L"HOCH", L"ALTA", L"ALTA"}},
    {L"ULTRA", NULL, "r2_598", {L"ULTRA", L"ULTRA", L"ULTRA", L"ULTRA"}},
    {L"THE GAME MEASURES THIS DEVICE AND PICKS THE 3D VIEW'S QUALITY. A CHANGE APPLIES AFTER A RESTART", NULL, "r2_599",
     {L"LE JEU MESURE CET APPAREIL ET CHOISIT LA QUALITÉ DE LA VUE 3D. LE CHANGEMENT S'APPLIQUE AU REDÉMARRAGE",
      L"DAS SPIEL MISST DIESES GERÄT UND WÄHLT DIE QUALITÄT DER 3D-ANSICHT. EINE ÄNDERUNG GILT NACH DEM NEUSTART",
      L"IL GIOCO MISURA QUESTO DISPOSITIVO E SCEGLIE LA QUALITÀ DELLA VISTA 3D. LA MODIFICA VALE DOPO IL RIAVVIO",
      L"EL JUEGO MIDE ESTE DISPOSITIVO Y ELIGE LA CALIDAD DE LA VISTA 3D. EL CAMBIO SE APLICA AL REINICIAR"}},
    // reG2-3D (turn 1070): the options that had no translation
    {L"MINIMAP SIZE", NULL, "r2_640",
     {L"TAILLE MINI-CARTE", L"MINIKARTENGRÖSSE", L"DIMENSIONE MINIMAPPA", L"TAMAÑO MINIMAPA"}},
    {L"MINIMAP ZOOM", NULL, "r2_641",
     {L"ZOOM MINI-CARTE", L"MINIKARTEN-ZOOM", L"ZOOM MINIMAPPA", L"ZOOM MINIMAPA"}},
    {L"SPEEDOMETER", NULL, "r2_642",
     {L"COMPTEUR DE VITESSE", L"TACHO", L"TACHIMETRO", L"VELOCÍMETRO"}},
    {L"DAMAGE FLASH", NULL, "r2_643",
     {L"FLASH DE DÉGÂTS", L"TREFFERBLITZ", L"LAMPO DANNI", L"DESTELLO DE DAÑO"}},
    {L"AIMED SHOTS", NULL, "r2_644",
     {L"TIRS PRÉCIS", L"GEZIELTE SCHÜSSE", L"COLPI MIRATI", L"DISPAROS CERTEROS"}},
    {L"MOD MENU", NULL, "r2_645",
     {L"MENU MOD", L"MOD-MENÜ", L"MENU MOD", L"MENÚ MOD"}},
    {L"CHEATS", NULL, "r2_646",
     {L"TRICHES", L"CHEATS", L"TRUCCHI", L"TRUCOS"}},
    {L"INVERT Y", NULL, "r2_647",
     {L"INVERSER Y", L"Y UMKEHREN", L"INVERTI Y", L"INVERTIR Y"}},
    {L"PEDALS", NULL, "r2_648",
     {L"PÉDALES", L"PEDALE", L"PEDALI", L"PEDALES"}},
    {L"RENDER SCALE", NULL, "r2_649",
     {L"ÉCHELLE DE RENDU", L"RENDERSKALIERUNG", L"SCALA DI RENDERING", L"ESCALA DE RENDERIZADO"}},
    {L"TRIGGERS", NULL, "r2_650",
     {L"GÂCHETTES", L"TRIGGER", L"GRILETTI", L"GATILLOS"}},
    {L"FACE BUTTONS", NULL, "r2_651",
     {L"BOUTONS DE FAÇADE", L"AKTIONSTASTEN", L"TASTI FRONTALI", L"BOTONES FRONTALES"}},
    {L"IN THE 3D VIEW THE RIGHT STICK PUSHED UP LOOKS DOWN", NULL, "r2_652",
     {L"DANS LA VUE 3D, LE STICK DROIT VERS LE HAUT REGARDE EN BAS",
      L"IN DER 3D-ANSICHT BLICKT DER RECHTE STICK NACH OBEN GEDRÜCKT NACH UNTEN",
      L"NELLA VISTA 3D LO STICK DESTRO IN SU GUARDA IN BASSO",
      L"EN LA VISTA 3D EL STICK DERECHO HACIA ARRIBA MIRA ABAJO"}},
    {L"IN THE 3D VIEW THE RIGHT STICK PUSHED UP LOOKS UP", NULL, "r2_653",
     {L"DANS LA VUE 3D, LE STICK DROIT VERS LE HAUT REGARDE EN HAUT",
      L"IN DER 3D-ANSICHT BLICKT DER RECHTE STICK NACH OBEN GEDRÜCKT NACH OBEN",
      L"NELLA VISTA 3D LO STICK DESTRO IN SU GUARDA IN ALTO",
      L"EN LA VISTA 3D EL STICK DERECHO HACIA ARRIBA MIRA ARRIBA"}},
    {L"IN A CAR: THE BOTTOM BUTTON IS THE GAS, THE LEFT ONE THE BRAKE; THE TRIGGERS DO WHAT THOSE DID", NULL, "r2_654",
     {L"EN VOITURE : LE BOUTON DU BAS ACCÉLÈRE, CELUI DE GAUCHE FREINE; LES GÂCHETTES FONT CE QU'ILS FAISAIENT",
      L"IM AUTO: UNTERE TASTE GAS, LINKE TASTE BREMSE; DIE TRIGGER ÜBERNEHMEN DEREN AUFGABEN",
      L"IN AUTO: IL TASTO IN BASSO ACCELERA, QUELLO A SINISTRA FRENA; I GRILETTI FANNO QUEL CHE FACEVANO LORO",
      L"EN COCHE: EL BOTÓN DE ABAJO ACELERA, EL IZQUIERDO FRENA; LOS GATILLOS HACEN LO QUE HACÍAN ESOS"}},
    {L"IN A CAR: THE RIGHT TRIGGER IS THE GAS, THE LEFT ONE THE BRAKE", NULL, "r2_655",
     {L"EN VOITURE : LA GÂCHETTE DROITE ACCÉLÈRE, LA GAUCHE FREINE",
      L"IM AUTO: RECHTER TRIGGER GAS, LINKER TRIGGER BREMSE",
      L"IN AUTO: IL GRILETTO DESTRO ACCELERA, IL SINISTRO FRENA",
      L"EN COCHE: EL GATILLO DERECHO ACELERA, EL IZQUIERDO FRENA"}},
    {L"A FRAME FOR EVERY REFRESH OF THE SCREEN: THE SMOOTHEST, BUT THE DEVICE GETS WARMER", NULL, "r2_656",
     {L"UNE IMAGE PAR RAFRAÎCHISSEMENT DE L'ÉCRAN : LE PLUS FLUIDE, MAIS L'APPAREIL CHAUFFE PLUS",
      L"EIN BILD PRO BILDSCHIRMAKTUALISIERUNG: AM FLÜSSIGSTEN, ABER DAS GERÄT WIRD WÄRMER",
      L"UN FOTOGRAMMA A OGNI AGGIORNAMENTO DELLO SCHERMO: IL PIÙ FLUIDO, MA IL DISPOSITIVO SCALDA DI PIÙ",
      L"UNA IMAGEN POR CADA REFRESCO DE LA PANTALLA: LO MÁS FLUIDO, PERO EL DISPOSITIVO SE CALIENTA MÁS"}},
    {L"KEYBOARD AND MOUSE: MOUSE AIM. GAMEPAD: TWIN STICK", NULL, "r2_657",
     {L"CLAVIER ET SOURIS : VISÉE À LA SOURIS. MANETTE : DOUBLE STICK",
      L"TASTATUR UND MAUS: MAUSZIELEN. GAMEPAD: TWIN STICK",
      L"TASTIERA E MOUSE: MIRA COL MOUSE. GAMEPAD: DOPPIO STICK",
      L"TECLADO Y RATÓN: APUNTADO CON EL RATÓN. MANDO: DOBLE STICK"}},
    {L"THE VIEW LEADS TOWARD THE AIM. SHIFT OR LT LOOKS FURTHER", NULL, "r2_658",
     {L"LA VUE SE DÉCALE VERS LA VISÉE. MAJ OU LT REGARDE PLUS LOIN",
      L"DIE ANSICHT RÜCKT ZUM ZIEL HIN. UMSCHALT ODER LT BLICKT WEITER",
      L"LA VISTA SI SPOSTA VERSO LA MIRA. MAIUSC O LT GUARDA PIÙ LONTANO",
      L"LA VISTA SE ADELANTA HACIA LA MIRA. MAYÚS O LT MIRA MÁS LEJOS"}},
    {L"THE GTA III CROSSHAIR", NULL, "r2_659",
     {L"LE VISEUR DE GTA III", L"DAS FADENKREUZ AUS GTA III", L"IL MIRINO DI GTA III", L"EL PUNTO DE MIRA DE GTA III"}},
    {L"THE CLASSIC RING WITH A DOT IN THE MIDDLE", NULL, "r2_660",
     {L"L'ANNEAU CLASSIQUE AVEC UN POINT AU MILIEU",
      L"DER KLASSISCHE RING MIT EINEM PUNKT IN DER MITTE",
      L"IL CLASSICO ANELLO CON UN PUNTO AL CENTRO",
      L"EL ANILLO CLÁSICO CON UN PUNTO EN EL CENTRO"}},
    {L"YOUR SHOTS AND FLAMES GO WHERE YOU AIM, HOWEVER YOU WALK OR TURN", NULL, "r2_661",
     {L"VOS TIRS ET FLAMMES VONT OÙ VOUS VISEZ, QUE VOUS MARCHIEZ OU TOURNIEZ",
      L"SCHÜSSE UND FLAMMEN GEHEN DORTHIN, WOHIN DU ZIELST, WIE DU AUCH LÄUFST ODER DICH DREHST",
      L"COLPI E FIAMME VANNO DOVE MIRI, COMUNQUE CAMMINI O TI GIRI",
      L"TUS DISPAROS Y LLAMAS VAN A DONDE APUNTAS, ANDES O GIRES COMO SEA"}},
    {L"THE ORIGINAL'S: YOUR WALK CARRIES SHOTS TO THE SIDE, FLAMES TURN WITH YOU", NULL, "r2_662",
     {L"COMME L'ORIGINAL : LA MARCHE DÉVIE LES TIRS, LES FLAMMES TOURNENT AVEC VOUS",
      L"WIE IM ORIGINAL: DEIN GANG TRÄGT SCHÜSSE ZUR SEITE, FLAMMEN DREHEN SICH MIT DIR",
      L"COME L'ORIGINALE: IL PASSO DEVIA I COLPI, LE FIAMME GIRANO CON TE",
      L"COMO EL ORIGINAL: TU PASO DESVÍA LOS DISPAROS, LAS LLAMAS GIRAN CONTIGO"}},
    {L"THE SEUKO MOD MENU IN GAME: F11 OPENS IT (PLAYER, VEHICLES, WEAPONS, CHEATS)", NULL, "r2_663",
     {L"LE MENU SEUKO MOD EN JEU : F11 L'OUVRE (JOUEUR, VÉHICULES, ARMES, TRICHES)",
      L"DAS SEUKO-MOD-MENÜ IM SPIEL: F11 ÖFFNET ES (SPIELER, FAHRZEUGE, WAFFEN, CHEATS)",
      L"IL MENU SEUKO MOD IN GIOCO: SI APRE CON F11 (GIOCATORE, VEICOLI, ARMI, TRUCCHI)",
      L"EL MENÚ SEUKO MOD EN EL JUEGO: SE ABRE CON F11 (JUGADOR, VEHÍCULOS, ARMAS, TRUCOS)"}},
    {L"THE MOD MENU IS OFF: F11 DOES NOTHING", NULL, "r2_664",
     {L"LE MENU MOD EST DÉSACTIVÉ : F11 NE FAIT RIEN",
      L"DAS MOD-MENÜ IST AUS: F11 TUT NICHTS",
      L"IL MENU MOD È DISATTIVATO: F11 NON FA NULLA",
      L"EL MENÚ MOD ESTÁ DESACTIVADO: F11 NO HACE NADA"}},
    {L"THE MOD MENU'S NATIVE CHEATS (99 LIVES, INVINCIBILITY, WEAPONS, UNLOCK LEVELS...)", NULL, "r2_665",
     {L"LES TRICHES DU JEU DANS LE MENU MOD (99 VIES, INVINCIBILITÉ, ARMES, NIVEAUX...)",
      L"DIE SPIELEIGENEN CHEATS IM MOD-MENÜ (99 LEBEN, UNVERWUNDBARKEIT, WAFFEN, LEVEL...)",
      L"I TRUCCHI DEL GIOCO NEL MENU MOD (99 VITE, INVINCIBILITÀ, ARMI, LIVELLI...)",
      L"LOS TRUCOS DEL JUEGO EN EL MENÚ MOD (99 VIDAS, INVENCIBILIDAD, ARMAS, NIVELES...)"}},
    {L"ALL CHEAT FLAGS ARE OFF AND THE MOD MENU CANNOT SET THEM", NULL, "r2_666",
     {L"TOUTES LES TRICHES SONT DÉSACTIVÉES ET LE MENU MOD NE PEUT PAS LES ACTIVER",
      L"ALLE CHEATS SIND AUS, UND DAS MOD-MENÜ KANN SIE NICHT EINSCHALTEN",
      L"TUTTI I TRUCCHI SONO DISATTIVATI E IL MENU MOD NON PUÒ ATTIVARLI",
      L"TODOS LOS TRUCOS ESTÁN DESACTIVADOS Y EL MENÚ MOD NO PUEDE ACTIVARLOS"}},
    {L"HYBRID USES MOUSE AIM WITH THE KEYBOARD AND MOUSE", NULL, "r2_667",
     {L"HYBRIDE UTILISE LA VISÉE À LA SOURIS AVEC CLAVIER ET SOURIS",
      L"HYBRID NUTZT MAUSZIELEN MIT TASTATUR UND MAUS",
      L"IBRIDO USA LA MIRA COL MOUSE CON TASTIERA E MOUSE",
      L"HÍBRIDO USA EL APUNTADO CON EL RATÓN CON TECLADO Y RATÓN"}},
    {L"THE MINIMAP'S OWN SIZE, APART FROM HUD SCALE", NULL, "r2_668",
     {L"LA TAILLE PROPRE DE LA MINI-CARTE, INDÉPENDANTE DE TAILLE HUD",
      L"DIE EIGENE GRÖSSE DER MINIKARTE, UNABHÄNGIG VON HUD-GRÖSSE",
      L"LA DIMENSIONE DELLA MINIMAPPA, SEPARATA DA SCALA HUD",
      L"EL TAMAÑO PROPIO DEL MINIMAPA, APARTE DE ESCALA HUD"}},
    {L"HOW MUCH MORE OF THE MAP THE MINIMAP SHOWS: HIGHER IS FURTHER OUT", NULL, "r2_669",
     {L"QUELLE PART DE LA CARTE LA MINI-CARTE MONTRE : PLUS HAUT, PLUS LARGE",
      L"WIE VIEL VON DER KARTE DIE MINIKARTE ZEIGT: HÖHER IST WEITER WEG",
      L"QUANTA MAPPA MOSTRA LA MINIMAPPA: PIÙ ALTO, PIÙ AMPIA",
      L"CUÁNTO MAPA MUESTRA EL MINIMAPA: MÁS ALTO, MÁS LEJOS"}},
    {L"THE SPEED OF YOUR VEHICLE IN KM/H, ABOVE THE NAMES AT THE BOTTOM RIGHT", NULL, "r2_670",
     {L"LA VITESSE DE VOTRE VÉHICULE EN KM/H, AU-DESSUS DES NOMS EN BAS À DROITE",
      L"DAS TEMPO DEINES FAHRZEUGS IN KM/H, ÜBER DEN NAMEN UNTEN RECHTS",
      L"LA VELOCITÀ DEL VEICOLO IN KM/H, SOPRA I NOMI IN BASSO A DESTRA",
      L"LA VELOCIDAD DE TU VEHÍCULO EN KM/H, SOBRE LOS NOMBRES ABAJO A LA DERECHA"}},
    {L"A RED PULSE AT THE SCREEN'S EDGES WHEN YOU ARE HIT", NULL, "r2_671",
     {L"UNE LUEUR ROUGE AUX BORDS DE L'ÉCRAN QUAND VOUS ÊTES TOUCHÉ",
      L"EIN ROTER PULS AN DEN BILDRÄNDERN, WENN DU GETROFFEN WIRST",
      L"UN LAMPO ROSSO AI BORDI DELLO SCHERMO QUANDO VIENI COLPITO",
      L"UN PULSO ROJO EN LOS BORDES DE LA PANTALLA CUANDO TE HIEREN"}},
    {L"THE 3D PICTURE GETS SMALLER WHEN THE DEVICE IS SLOW. THE HUD AND THE MENUS STAY SHARP", NULL, "r2_672",
     {L"L'IMAGE 3D RÉTRÉCIT QUAND L'APPAREIL EST LENT. LE HUD ET LES MENUS RESTENT NETS",
      L"DAS 3D-BILD WIRD KLEINER, WENN DAS GERÄT LANGSAM IST. HUD UND MENÜS BLEIBEN SCHARF",
      L"L'IMMAGINE 3D SI RIDUCE QUANDO IL DISPOSITIVO È LENTO. HUD E MENU RESTANO NITIDI",
      L"LA IMAGEN 3D SE REDUCE CUANDO EL DISPOSITIVO VA LENTO. EL HUD Y LOS MENÚS SIGUEN NÍTIDOS"}},
    {L"THE 3D PICTURE'S SIZE: SMALLER IS FASTER, COOLER AND SOFTER. THE HUD AND THE MENUS STAY SHARP", NULL, "r2_673",
     {L"LA TAILLE DE L'IMAGE 3D : PLUS PETITE, PLUS RAPIDE, MOINS CHAUDE, PLUS FLOUE. HUD ET MENUS RESTENT NETS",
      L"GRÖSSE DES 3D-BILDES: KLEINER IST SCHNELLER, KÜHLER UND WEICHER. HUD UND MENÜS BLEIBEN SCHARF",
      L"DIMENSIONE DELL'IMMAGINE 3D: PIÙ PICCOLA È PIÙ VELOCE, FRESCA E SFOCATA. HUD E MENU RESTANO NITIDI",
      L"TAMAÑO DE LA IMAGEN 3D: MENOR ES MÁS RÁPIDO, MÁS FRESCO Y MÁS BORROSO. HUD Y MENÚS SIGUEN NÍTIDOS"}},
    {L"THE ORIGINAL GTA2 HUD IN THE TOP-DOWN VIEW, THE NEW HUD IN THE 3D VIEW", NULL, "r2_674",
     {L"LE HUD ORIGINAL DE GTA2 EN VUE DE DESSUS, LE NOUVEAU HUD EN VUE 3D",
      L"DAS ORIGINALE GTA2-HUD IN DER DRAUFSICHT, DAS NEUE HUD IN DER 3D-ANSICHT",
      L"L'HUD ORIGINALE DI GTA2 NELLA VISTA DALL'ALTO, IL NUOVO HUD NELLA VISTA 3D",
      L"EL HUD ORIGINAL DE GTA2 EN LA VISTA DESDE ARRIBA, EL NUEVO HUD EN LA VISTA 3D"}},
    {L"KEEP THIS MODE? PRESS ENTER OR A, OR THE LAST ONE COMES BACK IN %d", NULL, "r2_675",
     {L"GARDER CE MODE ? ENTRÉE OU A, SINON LE PRÉCÉDENT REVIENT DANS %d",
      L"MODUS BEHALTEN? EINGABE ODER A, SONST KEHRT DER LETZTE ZURÜCK IN %d",
      L"TENERE QUESTA MODALITÀ? INVIO O A, ALTRIMENTI TORNA LA PRECEDENTE TRA %d",
      L"¿MANTENER ESTE MODO? INTRO O A, O VUELVE EL ANTERIOR EN %d"}},
    // reG2-3D (PLAN-VR): the VIRTUAL REALITY group
    {L"VR TURN", NULL, "r2_677", {L"ROTATION VR", L"VR-DREHUNG", L"ROTAZIONE VR", L"GIRO VR"}},
    {L"VR RELOAD", NULL, "r2_678", {L"RECHARGE VR", L"VR-NACHLADEN", L"RICARICA VR", L"RECARGA VR"}},
    {L"VR COMFORT", NULL, "r2_679", {L"CONFORT VR", L"VR-KOMFORT", L"COMFORT VR", L"CONFORT VR"}},
    {L"%d DEGREES", NULL, "r2_680", {L"%d DEGRÉS", L"%d GRAD", L"%d GRADI", L"%d GRADOS"}},
    {L"BY HAND", NULL, "r2_681", {L"À LA MAIN", L"VON HAND", L"A MANO", L"A MANO"}},
    {L"BY BUTTON", NULL, "r2_682", {L"AVEC UN BOUTON", L"PER TASTE", L"CON UN TASTO", L"CON UN BOTÓN"}},
    {L"HOW THE RIGHT STICK TURNS YOU ON FOOT: IN STEPS OR SMOOTHLY", NULL, "r2_684",
     {L"COMMENT LE STICK DROIT VOUS TOURNE À PIED : PAR PAS OU EN CONTINU",
      L"WIE DER RECHTE STICK DICH ZU FUSS DREHT: IN SCHRITTEN ODER GLEITEND",
      L"COME LA LEVETTA DESTRA TI GIRA A PIEDI: A SCATTI O IN MODO FLUIDO",
      L"CÓMO TE GIRA EL STICK DERECHO A PIE: A PASOS O CON SUAVIDAD"}},
    {L"B DROPS THE MAGAZINE. TAKE A NEW ONE AT YOUR LEFT HIP AND BRING IT TO THE GUN", NULL, "r2_685",
     {L"B ÉJECTE LE CHARGEUR. PRENEZ-EN UN À LA HANCHE GAUCHE ET PORTEZ-LE À L'ARME",
      L"B WIRFT DAS MAGAZIN AUS. NIMM EIN NEUES AN DER LINKEN HÜFTE UND FÜHRE ES ZUR WAFFE",
      L"B ESPELLE IL CARICATORE. PRENDINE UNO SUL FIANCO SINISTRO E PORTALO ALL'ARMA",
      L"B EXPULSA EL CARGADOR. TOMA OTRO EN LA CADERA IZQUIERDA Y LLÉVALO AL ARMA"}},
    {L"B CHANGES THE MAGAZINE IN ABOUT A SECOND", NULL, "r2_686",
     {L"B CHANGE LE CHARGEUR EN UNE SECONDE ENVIRON",
      L"B WECHSELT DAS MAGAZIN IN ETWA EINER SEKUNDE",
      L"B CAMBIA IL CARICATORE IN CIRCA UN SECONDO",
      L"B CAMBIA EL CARGADOR EN UN SEGUNDO MÁS O MENOS"}},
    {L"NO RELOADING, AS IN THE ORIGINAL", NULL, "r2_687",
     {L"PAS DE RECHARGE, COMME DANS L'ORIGINAL",
      L"KEIN NACHLADEN, WIE IM ORIGINAL",
      L"NESSUNA RICARICA, COME NELL'ORIGINALE",
      L"SIN RECARGA, COMO EN EL ORIGINAL"}},
    {L"THE PICTURE'S EDGE DARKENS WHILE YOU TURN, SPRINT OR CLIMB INTO A CAR", NULL, "r2_688",
     {L"LE BORD DE L'IMAGE S'ASSOMBRIT QUAND VOUS TOURNEZ, SPRINTEZ OU MONTEZ EN VOITURE",
      L"DER BILDRAND WIRD DUNKEL, WENN DU DICH DREHST, SPRINTEST ODER EINSTEIGST",
      L"IL BORDO DELL'IMMAGINE SI SCURISCE QUANDO GIRI, SCATTI O SALI IN AUTO",
      L"EL BORDE DE LA IMAGEN SE OSCURECE AL GIRAR, ESPRINTAR O SUBIR A UN COCHE"}},
    {L"VIRTUAL REALITY", NULL, "r2_689", {L"RÉALITÉ VIRTUELLE", L"VIRTUELLE REALITÄT", L"REALTÀ VIRTUALE", L"REALIDAD VIRTUAL"}},
    // reG2-3D (PLAN-VR, turn 1104): the VIRTUAL REALITY page and the headset's controllers on GAMEPAD LAYOUT
    {L"EYE HEIGHT", NULL, "r2_690", {L"HAUTEUR DES YEUX", L"AUGENHÖHE", L"ALTEZZA DEGLI OCCHI", L"ALTURA DE LOS OJOS"}},
    {L"TURN SPEED", NULL, "r2_691", {L"VITESSE DE ROTATION", L"DREHTEMPO", L"VELOCITÀ DI ROTAZIONE", L"VELOCIDAD DE GIRO"}},
    {L"WALK DIRECTION", NULL, "r2_692", {L"DIRECTION DE MARCHE", L"LAUFRICHTUNG", L"DIREZIONE DI MARCIA", L"DIRECCIÓN AL ANDAR"}},
    {L"MOVE STICK", NULL, "r2_693", {L"STICK DE DÉPLACEMENT", L"LAUF-STICK", L"LEVETTA DI MOVIMENTO", L"STICK DE MOVIMIENTO"}},
    {L"ROOM WALK", NULL, "r2_694", {L"MARCHE DANS LA PIÈCE", L"LAUFEN IM RAUM", L"CAMMINO NELLA STANZA", L"ANDAR POR LA SALA"}},
    {L"WEAPONS CARRIED", NULL, "r2_695", {L"ARMES PORTÉES", L"GETRAGENE WAFFEN", L"ARMI ADDOSSO", L"ARMAS ENCIMA"}},
    {L"HOLSTER", NULL, "r2_696", {L"ÉTUI", L"HOLSTER", L"FONDINA", L"FUNDA"}},
    {L"GRIP BUTTON", NULL, "r2_697", {L"BOUTON DE PRISE", L"GRIFFTASTE", L"TASTO DI PRESA", L"BOTÓN DE AGARRE"}},
    {L"HAND COLLISION", NULL, "r2_698", {L"COLLISION DES MAINS", L"HANDKOLLISION", L"COLLISIONE DELLE MANI", L"COLISIÓN DE MANOS"}},
    {L"REAL PUNCHES", NULL, "r2_699", {L"VRAIS COUPS", L"ECHTE SCHLÄGE", L"PUGNI VERI", L"GOLPES REALES"}},
    {L"STEERING WHEEL", NULL, "r2_700", {L"VOLANT", L"LENKRAD", L"VOLANTE", L"VOLANTE"}},
    {L"CONTROLLER RUMBLE", NULL, "r2_701", {L"VIBRATION DES MANETTES", L"CONTROLLER-VIBRATION", L"VIBRAZIONE CONTROLLER", L"VIBRACIÓN DE LOS MANDOS"}},
    {L"HUD SIZE", NULL, "r2_702", {L"TAILLE DU HUD", L"HUD-GRÖSSE", L"DIMENSIONE HUD", L"TAMAÑO DEL HUD"}},
    {L"HUD DISTANCE", NULL, "r2_703", {L"DISTANCE DU HUD", L"HUD-ABSTAND", L"DISTANZA HUD", L"DISTANCIA DEL HUD"}},
    {L"MOVEMENT", NULL, "r2_704", {L"DÉPLACEMENT", L"BEWEGUNG", L"MOVIMENTO", L"MOVIMIENTO"}},
    {L"HANDS AND WEAPONS", NULL, "r2_705", {L"MAINS ET ARMES", L"HÄNDE UND WAFFEN", L"MANI E ARMI", L"MANOS Y ARMAS"}},
    {L"WHERE YOU LOOK", NULL, "r2_706", {L"LÀ OÙ VOUS REGARDEZ", L"BLICKRICHTUNG", L"DOVE GUARDI", L"HACIA DONDE MIRAS"}},
    {L"WHERE THE HAND POINTS", NULL, "r2_707", {L"LÀ OÙ LA MAIN POINTE", L"WOHIN DIE HAND ZEIGT", L"DOVE PUNTA LA MANO", L"HACIA DONDE APUNTA LA MANO"}},
    {L"ONE GUN", NULL, "r2_708", {L"UNE ARME", L"EINE WAFFE", L"UN'ARMA", L"UN ARMA"}},
    {L"ALL ON THE BODY", NULL, "r2_709", {L"TOUTES SUR LE CORPS", L"ALLE AM KÖRPER", L"TUTTE SUL CORPO", L"TODAS EN EL CUERPO"}},
    {L"ON THE BACK", NULL, "r2_710", {L"DANS LE DOS", L"AUF DEM RÜCKEN", L"SULLA SCHIENA", L"EN LA ESPALDA"}},
    {L"AT THE HIP", NULL, "r2_711", {L"À LA HANCHE", L"AN DER HÜFTE", L"AL FIANCO", L"EN LA CADERA"}},
    {L"PRESS TO DRAW", NULL, "r2_712", {L"APPUYER", L"DRÜCKEN", L"PREMERE", L"PULSAR"}},
    {L"HOLD", NULL, "r2_713", {L"MAINTENIR", L"HALTEN", L"TENERE", L"MANTENER"}},
    {L"BY STICK", NULL, "r2_714", {L"AU STICK", L"PER STICK", L"CON LA LEVETTA", L"CON EL STICK"}},
    {L"LIGHT", NULL, "r2_715", {L"LÉGER", L"LEICHT", L"LEGGERO", L"SUAVE"}},
    {L"STRONG", NULL, "r2_716", {L"FORT", L"STARK", L"FORTE", L"FUERTE"}},
    {L"RAISES OR LOWERS YOUR EYES, FOR PLAYING SEATED OR IF THE STREET FEELS WRONG", NULL, "r2_717",
     {L"MONTE OU BAISSE VOS YEUX, POUR JOUER ASSIS OU SI LA RUE SEMBLE FAUSSE",
      L"HEBT ODER SENKT DIE AUGEN, FÜR DAS SPIEL IM SITZEN",
      L"ALZA O ABBASSA GLI OCCHI, PER GIOCARE SEDUTI",
      L"SUBE O BAJA LOS OJOS, PARA JUGAR SENTADO"}},
    {L"HOW FAST SMOOTH TURNING TURNS", NULL, "r2_718",
     {L"LA VITESSE DE LA ROTATION EN CONTINU",
      L"WIE SCHNELL DIE GLEITENDE DREHUNG IST",
      L"LA VELOCITÀ DELLA ROTAZIONE FLUIDA",
      L"LA VELOCIDAD DEL GIRO SUAVE"}},
    {L"WHERE THE STICK'S FORWARD LEADS ON FOOT", NULL, "r2_719",
     {L"OÙ MÈNE L'AVANT DU STICK À PIED",
      L"WOHIN DER STICK NACH VORN ZU FUSS FÜHRT",
      L"DOVE PORTA L'AVANTI DELLA LEVETTA A PIEDI",
      L"ADÓNDE LLEVA EL ADELANTE DEL STICK A PIE"}},
    {L"WHICH STICK WALKS AND STEERS. THE OTHER ONE TURNS", NULL, "r2_720",
     {L"LE STICK QUI MARCHE ET CONDUIT. L'AUTRE TOURNE",
      L"WELCHER STICK LÄUFT UND LENKT. DER ANDERE DREHT",
      L"QUALE LEVETTA CAMMINA E STERZA. L'ALTRA GIRA",
      L"QUÉ STICK ANDA Y CONDUCE. EL OTRO GIRA"}},
    {L"YOUR OWN STEPS WALK THE CHARACTER, AND WALLS STOP YOU", NULL, "r2_721",
     {L"VOS PROPRES PAS FONT MARCHER LE PERSONNAGE, ET LES MURS VOUS ARRÊTENT",
      L"DEINE EIGENEN SCHRITTE BEWEGEN DIE FIGUR, UND WÄNDE HALTEN DICH AUF",
      L"I TUOI PASSI MUOVONO IL PERSONAGGIO, E I MURI TI FERMANO",
      L"TUS PROPIOS PASOS MUEVEN AL PERSONAJE, Y LAS PAREDES TE PARAN"}},
    {L"THE WEAPON WHEEL PICKS THE GUN THAT SITS IN THE HOLSTER", NULL, "r2_722",
     {L"LA ROUE DES ARMES CHOISIT L'ARME QUI EST DANS L'ÉTUI",
      L"DAS WAFFENRAD WÄHLT DIE WAFFE IM HOLSTER",
      L"LA RUOTA DELLE ARMI SCEGLIE L'ARMA NELLA FONDINA",
      L"LA RUEDA DE ARMAS ELIGE EL ARMA DE LA FUNDA"}},
    {L"PISTOLS AT THE RIGHT HIP, LONG GUNS ON THE BACK, GRENADES ON THE CHEST, THE BATON AT THE LEFT HIP", NULL, "r2_723",
     {L"PISTOLETS À DROITE, ARMES LONGUES DANS LE DOS, GRENADES SUR LA POITRINE, MATRAQUE À GAUCHE",
      L"PISTOLEN RECHTS, LANGE WAFFEN AM RÜCKEN, GRANATEN AN DER BRUST, SCHLAGSTOCK LINKS",
      L"PISTOLE A DESTRA, ARMI LUNGHE SULLA SCHIENA, GRANATE SUL PETTO, MANGANELLO A SINISTRA",
      L"PISTOLAS A LA DERECHA, ARMAS LARGAS EN LA ESPALDA, GRANADAS EN EL PECHO, PORRA A LA IZQUIERDA"}},
    {L"WHERE THE GUN HANGS. THE HAND MAY PUT IT AWAY BEHIND THE SHOULDER OR AT THE HIP", NULL, "r2_724",
     {L"OÙ PEND L'ARME. LA MAIN PEUT LA RANGER DERRIÈRE L'ÉPAULE OU À LA HANCHE",
      L"WO DIE WAFFE HÄNGT. WEGSTECKEN GEHT HINTER DER SCHULTER ODER AN DER HÜFTE",
      L"DOVE STA L'ARMA. SI RIPONE DIETRO LA SPALLA O AL FIANCO",
      L"DÓNDE CUELGA EL ARMA. SE GUARDA TRAS EL HOMBRO O EN LA CADERA"}},
    {L"PRESS THE GRIP AT THE HOLSTER TO DRAW, PRESS IT THERE AGAIN TO PUT AWAY", NULL, "r2_725",
     {L"APPUYEZ À L'ÉTUI POUR DÉGAINER, ENCORE POUR RANGER",
      L"AM HOLSTER DRÜCKEN ZIEHT, NOCHMAL DORT STECKT WEG",
      L"PREMI ALLA FONDINA PER ESTRARRE, DI NUOVO PER RIPORRE",
      L"PULSA EN LA FUNDA PARA SACAR, OTRA VEZ PARA GUARDAR"}},
    {L"THE GUN STAYS IN THE HAND WHILE YOU SQUEEZE. LET GO AND IT GOES BACK TO THE HOLSTER", NULL, "r2_726",
     {L"L'ARME RESTE EN MAIN TANT QUE VOUS SERREZ. RELÂCHEZ ET ELLE RETOURNE À L'ÉTUI",
      L"DIE WAFFE BLEIBT IN DER HAND, SOLANGE DU DRÜCKST. LOSLASSEN STECKT SIE WEG",
      L"L'ARMA RESTA IN MANO FINCHÉ STRINGI. LASCIA E TORNA NELLA FONDINA",
      L"EL ARMA SIGUE EN LA MANO MIENTRAS APRIETAS. SUELTA Y VUELVE A LA FUNDA"}},
    {L"HANDS AND GUNS STOP AT WALLS, CARS, STREET THINGS AND PEOPLE", NULL, "r2_727",
     {L"LES MAINS ET LES ARMES BUTENT SUR LES MURS, LES VOITURES, LES OBJETS ET LES GENS",
      L"HÄNDE UND WAFFEN STOPPEN AN WÄNDEN, AUTOS, DINGEN UND MENSCHEN",
      L"MANI E ARMI SI FERMANO SU MURI, AUTO, OGGETTI E PERSONE",
      L"LAS MANOS Y LAS ARMAS CHOCAN CON PAREDES, COCHES, OBJETOS Y GENTE"}},
    {L"A FAST SWING OF THE HAND STRIKES. OFF: ONLY THE TRIGGER DOES", NULL, "r2_728",
     {L"UN GESTE RAPIDE DE LA MAIN FRAPPE. NON : SEULE LA GÂCHETTE FRAPPE",
      L"EIN SCHNELLER SCHWUNG DER HAND SCHLÄGT. AUS: NUR DER ABZUG",
      L"UN COLPO RAPIDO DELLA MANO COLPISCE. NO: SOLO IL GRILLETTO",
      L"UN GESTO RÁPIDO DE LA MANO GOLPEA. NO: SOLO EL GATILLO"}},
    {L"TAKE THE RIM WITH THE GRIP AND TURN IT: THE CAR THEN ALWAYS HAS THE MODERN HANDLING. OR STEER WITH THE STICK ALONE", NULL, "r2_729",
     {L"PRENEZ LE VOLANT AVEC LA PRISE ET TOURNEZ-LE : LA CONDUITE EST ALORS TOUJOURS MODERNE. OU CONDUISEZ AU STICK SEUL",
      L"GREIF DAS LENKRAD UND DREH ES: DAS FAHRVERHALTEN IST DANN IMMER MODERN. ODER LENK NUR MIT DEM STICK",
      L"AFFERRA IL VOLANTE E GIRALO: LA GUIDA È ALLORA SEMPRE MODERNA. O STERZA CON LA SOLA LEVETTA",
      L"AGARRA EL VOLANTE Y GÍRALO: LA CONDUCCIÓN ES ENTONCES SIEMPRE MODERNA. O CONDUCE SOLO CON EL STICK"}},
    {L"HOW HARD THE HEADSET'S CONTROLLERS SHAKE", NULL, "r2_730",
     {L"LA FORCE DE VIBRATION DES MANETTES DU CASQUE",
      L"WIE STARK DIE CONTROLLER DES HEADSETS VIBRIEREN",
      L"QUANTO VIBRANO I CONTROLLER DEL VISORE",
      L"CON QUÉ FUERZA VIBRAN LOS MANDOS DEL VISOR"}},
    {L"HOW LARGE THE HUD HANGS AHEAD OF YOU", NULL, "r2_731",
     {L"LA TAILLE DU HUD DEVANT VOUS",
      L"WIE GROSS DAS HUD VOR DIR HÄNGT",
      L"QUANTO È GRANDE L'HUD DAVANTI A TE",
      L"LO GRANDE QUE ES EL HUD ANTE TI"}},
    {L"HOW FAR AHEAD THE HUD HANGS", NULL, "r2_732",
     {L"À QUELLE DISTANCE LE HUD EST SUSPENDU",
      L"WIE WEIT VOR DIR DAS HUD HÄNGT",
      L"QUANTO È LONTANO L'HUD",
      L"A QUÉ DISTANCIA CUELGA EL HUD"}},
    {L"TURN", NULL, "r2_733", {L"TOURNER", L"DREHEN", L"GIRARSI", L"GIRAR"}},
    {L"RELOAD", NULL, "r2_734", {L"RECHARGER", L"NACHLADEN", L"RICARICA", L"RECARGAR"}},
    {L"GRAB", NULL, "r2_735", {L"SAISIR", L"GREIFEN", L"AFFERRA", L"AGARRAR"}},
    {L"DRAW OR PUT AWAY", NULL, "r2_736", {L"DÉGAINER OU RANGER", L"ZIEHEN ODER WEGSTECKEN", L"ESTRAI O RIPONI", L"SACAR O GUARDAR"}},
    {L"PAUSE, HOLD: CENTRE THE VIEW", NULL, "r2_737",
     {L"PAUSE, MAINTENIR : RECENTRER",
      L"PAUSE, HALTEN: ANSICHT ZENTRIEREN",
      L"PAUSA, TIENI: CENTRA LA VISTA",
      L"PAUSA, MANTÉN: CENTRAR LA VISTA"}},
    // reG2-3D (turn 1108): the EFFECTS page's PEOPLE group
    {L"PEOPLE", NULL, "r2_738", {L"PERSONNAGES", L"MENSCHEN", L"PERSONE", L"PERSONAS"}},
    {L"RAGDOLL", NULL, "r2_739", {L"CHUTES PHYSIQUES", L"PHYSIKALISCHE STÜRZE", L"CADUTE FISICHE", L"CAÍDAS FÍSICAS"}},
    {L"BODY PHYSICS", NULL, "r2_740", {L"PHYSIQUE DU CORPS", L"KÖRPERPHYSIK", L"FISICA DEL CORPO", L"FÍSICA DEL CUERPO"}},
    {L"THE FALLEN DROP BY THEIR OWN WEIGHT. OFF: THE SAME FALL EVERY TIME", NULL, "r2_741",
     {L"LES CORPS TOMBENT DE LEUR PROPRE POIDS. NON : TOUJOURS LA MÊME CHUTE",
      L"WER FÄLLT, FÄLLT DURCH SEIN EIGENES GEWICHT. AUS: IMMER DERSELBE STURZ",
      L"CHI CADE CADE COL PROPRIO PESO. NO: SEMPRE LA STESSA CADUTA",
      L"QUIEN CAE, CAE POR SU PROPIO PESO. NO: SIEMPRE LA MISMA CAÍDA"}},
    {L"BODIES LEAN INTO STARTS, STOPS AND TURNS", NULL, "r2_742",
     {L"LES CORPS PENCHENT AU DÉPART, À L'ARRÊT ET EN VIRAGE",
      L"KÖRPER NEIGEN SICH BEIM ANLAUFEN, STOPPEN UND WENDEN",
      L"I CORPI SI INCLINANO IN PARTENZA, ARRESTO E CURVA",
      L"LOS CUERPOS SE INCLINAN AL ARRANCAR, PARAR Y GIRAR"}},
    // reG2-3D (PLAN-VR, turn 1109): the headset's own menu and the HUD on the wrists
    {L"BACK TO THE STREET", NULL, "r2_743",
     {L"RETOUR DANS LA RUE",
      L"ZURÜCK AUF DIE STRASSE",
      L"TORNA IN STRADA",
      L"VOLVER A LA CALLE"}},
    {L"CENTRE THE VIEW", NULL, "r2_744",
     {L"RECENTRER LA VUE",
      L"SICHT ZENTRIEREN",
      L"CENTRA LA VISTA",
      L"CENTRAR LA VISTA"}},
    {L"STRAIGHT AHEAD IS WHERE YOU LOOK", NULL, "r2_745",
     {L"DEVANT, C'EST LÀ OÙ VOUS REGARDEZ",
      L"VORN IST, WOHIN DU SCHAUST",
      L"DAVANTI È DOVE GUARDI",
      L"DELANTE ES DONDE MIRAS"}},
    {L"THE CITY AND YOUR WAYPOINT", NULL, "r2_746",
     {L"LA VILLE ET VOTRE REPÈRE",
      L"DIE STADT UND DEIN WEGPUNKT",
      L"LA CITTÀ E IL TUO PUNTO",
      L"LA CIUDAD Y TU MARCA"}},
    {L"VR SETTINGS", NULL, "r2_747",
     {L"RÉGLAGES VR",
      L"VR-EINSTELLUNGEN",
      L"IMPOSTAZIONI VR",
      L"AJUSTES DE VR"}},
    {L"SAVE OR QUIT", NULL, "r2_748",
     {L"SAUVER OU QUITTER",
      L"SPEICHERN ODER BEENDEN",
      L"SALVA O ESCI",
      L"GUARDAR O SALIR"}},
    {L"POINT, TRIGGER - CHOOSE", NULL, "r2_749",
     {L"POINTER, GÂCHETTE - CHOISIR",
      L"ZIELEN, ABZUG - WÄHLEN",
      L"PUNTA, GRILLETTO - SCEGLI",
      L"APUNTAR, GATILLO - ELEGIR"}},
    {L"CHOOSE", NULL, "r2_750",
     {L"CHOISIR",
      L"WÄHLEN",
      L"SCEGLI",
      L"ELEGIR"}},
    {L"GRIP A MAGAZINE AT YOUR BELT", NULL, "r2_751",
     {L"PRENEZ UN CHARGEUR À LA CEINTURE",
      L"GREIF EIN MAGAZIN AM GÜRTEL",
      L"PRENDI UN CARICATORE ALLA CINTURA",
      L"COGE UN CARGADOR DEL CINTURÓN"}},
    {L"BRING IT TO THE GUN", NULL, "r2_752",
     {L"APPROCHEZ-LE DE L'ARME",
      L"FÜHR ES ZUR WAFFE",
      L"PORTALO ALL'ARMA",
      L"LLÉVALO AL ARMA"}},
    {L"EMPTY: PRESS B", NULL, "r2_753",
     {L"VIDE : APPUYEZ SUR B",
      L"LEER: B DRÜCKEN",
      L"VUOTO: PREMI B",
      L"VACÍO: PULSA B"}},
    {L"RELOADING", NULL, "r2_754",
     {L"RECHARGEMENT",
      L"LADE NACH",
      L"RICARICA",
      L"RECARGANDO"}},
    {L"HOLD THE TRIGGER, SWING, LET GO", NULL, "r2_756",
     {L"TENEZ LA GÂCHETTE, LANCEZ LE BRAS, LÂCHEZ",
      L"ABZUG HALTEN, AUSHOLEN, LOSLASSEN",
      L"TIENI IL GRILLETTO, SLANCIA, LASCIA",
      L"MANTÉN EL GATILLO, LANZA EL BRAZO, SUELTA"}},
    {L"HOLD, SWING, LET GO", NULL, "r2_757",
     {L"TENIR, LANCER, LÂCHER",
      L"HALTEN, AUSHOLEN, LOSLASSEN",
      L"TIENI, SLANCIA, LASCIA",
      L"MANTÉN, LANZA, SUELTA"}},
    {L"WHEEL TURN", NULL, "r2_758",
     {L"COURSE DU VOLANT",
      L"LENKEINSCHLAG",
      L"CORSA DEL VOLANTE",
      L"GIRO DEL VOLANTE"}},
    {L"HOW FAR THE STEERING WHEEL TURNS EACH WAY. MORE IS CALMER", NULL, "r2_759",
     {L"JUSQU'OÙ LE VOLANT TOURNE DE CHAQUE CÔTÉ. PLUS, C'EST PLUS DOUX",
      L"WIE WEIT SICH DAS LENKRAD JE SEITE DREHT. MEHR IST RUHIGER",
      L"QUANTO GIRA IL VOLANTE PER LATO. DI PIÙ È PIÙ DOLCE",
      L"CUÁNTO GIRA EL VOLANTE A CADA LADO. MÁS ES MÁS SUAVE"}},
    {L"WHEEL DEAD ZONE", NULL, "r2_792",
     {L"ZONE MORTE DU VOLANT",
      L"LENKRAD-TOTZONE",
      L"ZONA MORTA DEL VOLANTE",
      L"ZONA MUERTA DEL VOLANTE"}},
    {L"HOW FAR THE STEERING WHEEL TURNS FROM ITS MIDDLE BEFORE THE CAR FOLLOWS", NULL, "r2_793",
     {L"DE COMBIEN LE VOLANT TOURNE DEPUIS LE MILIEU AVANT QUE LA VOITURE SUIVE",
      L"WIE WEIT SICH DAS LENKRAD AUS DER MITTE DREHT, BEVOR DER WAGEN FOLGT",
      L"QUANTO GIRA IL VOLANTE DAL CENTRO PRIMA CHE L'AUTO LO SEGUA",
      L"CUÁNTO GIRA EL VOLANTE DESDE EL CENTRO ANTES DE QUE EL COCHE LO SIGA"}},
    {L"MESSAGES", NULL, "r2_794", {L"MESSAGES", L"MELDUNGEN", L"MESSAGGI", L"MENSAJES"}},
    {L"AHEAD OF YOU", NULL, "r2_795", {L"DEVANT VOUS", L"VOR DIR", L"DAVANTI A TE", L"DELANTE DE TI"}},
    {L"NOTHING HANGS AHEAD OF YOU. THE LEFT HAND SHAKES AT A MESSAGE: READ IT OVER THE WRIST", NULL, "r2_796",
     {L"RIEN NE FLOTTE DEVANT VOUS. LA MAIN GAUCHE VIBRE À UN MESSAGE : LISEZ-LE SUR LE POIGNET",
      L"NICHTS HÄNGT VOR DIR. DIE LINKE HAND VIBRIERT BEI EINER MELDUNG: LIES SIE AM HANDGELENK",
      L"NIENTE DAVANTI A TE. LA MANO SINISTRA VIBRA A UN MESSAGGIO: LEGGILO SUL POLSO",
      L"NADA FLOTA DELANTE DE TI. LA MANO IZQUIERDA VIBRA CON UN MENSAJE: LÉELO EN LA MUÑECA"}},
    {L"THE GAME'S MESSAGES HANG AHEAD OF YOU AND TURN WITH YOU", NULL, "r2_797",
     {L"LES MESSAGES DU JEU FLOTTENT DEVANT VOUS ET TOURNENT AVEC VOUS",
      L"DIE MELDUNGEN DES SPIELS HÄNGEN VOR DIR UND DREHEN SICH MIT DIR",
      L"I MESSAGGI DEL GIOCO STANNO DAVANTI A TE E GIRANO CON TE",
      L"LOS MENSAJES DEL JUEGO FLOTAN DELANTE DE TI Y GIRAN CONTIGO"}},
    // reG2-3D (turn 1227): TOUCH SCREEN's CAR STEERING
    {L"CAR STEERING", NULL, "r2_819", {L"DIRECTION EN VOITURE", L"AUTO LENKEN", L"STERZO AUTO", L"DIRECCIÓN DEL COCHE"}},
    {L"SLIDER", NULL, "r2_820", {L"CURSEUR", L"SCHIEBER", L"CURSORE", L"DESLIZADOR"}},
    {L"BUTTONS", NULL, "r2_821", {L"BOUTONS", L"TASTEN", L"PULSANTI", L"BOTONES"}},
    {L"SLIDE YOUR THUMB LEFT OR RIGHT: THE FURTHER, THE SHARPER THE TURN", NULL, "r2_822",
     {L"GLISSEZ LE POUCE À GAUCHE OU À DROITE : PLUS LOIN, PLUS LE VIRAGE EST SERRÉ",
      L"SCHIEBE DEN DAUMEN NACH LINKS ODER RECHTS: JE WEITER, DESTO ENGER DIE KURVE",
      L"FAI SCORRERE IL POLLICE A SINISTRA O A DESTRA: PIÙ LONTANO, PIÙ STRETTA LA CURVA",
      L"DESLIZA EL PULGAR A IZQUIERDA O DERECHA: CUANTO MÁS LEJOS, MÁS CERRADO EL GIRO"}},
    {L"TWO LARGE BUTTONS, LEFT AND RIGHT; YOUR THUMB CAN SLIDE FROM ONE TO THE OTHER", NULL, "r2_823",
     {L"DEUX GRANDS BOUTONS, GAUCHE ET DROITE ; LE POUCE PEUT GLISSER DE L'UN À L'AUTRE",
      L"ZWEI GROSSE TASTEN, LINKS UND RECHTS; DER DAUMEN KANN VON EINER ZUR ANDEREN GLEITEN",
      L"DUE GRANDI PULSANTI, SINISTRA E DESTRA; IL POLLICE PUÒ SCORRERE DALL'UNO ALL'ALTRO",
      L"DOS BOTONES GRANDES, IZQUIERDA Y DERECHA; EL PULGAR PUEDE PASAR DE UNO A OTRO"}},
    {L"EMPTY: GRIP A SHELL FROM THE RACK", NULL, "r2_818",
     {L"VIDE : SAISISSEZ UN OBUS AU RÂTELIER",
      L"LEER: NIMM EINE GRANATE AUS DEM GESTELL",
      L"VUOTO: PRENDI UN PROIETTILE DALLA RASTRELLIERA",
      L"VACÍO: COGE UN PROYECTIL DEL ESTANTE"}},
    {L"LOWER BOTH GUNS TO YOUR BELT", NULL, "r2_798",
     {L"BAISSEZ LES DEUX ARMES À LA CEINTURE",
      L"SENKE BEIDE WAFFEN ZUM GÜRTEL",
      L"ABBASSA ENTRAMBE LE ARMI ALLA CINTURA",
      L"BAJA LAS DOS ARMAS AL CINTURÓN"}},
    {L"PARTICLE EFFECTS", NULL, "r2_799", {L"EFFETS DE PARTICULES", L"PARTIKELEFFEKTE", L"EFFETTI PARTICELLARI", L"EFECTOS DE PARTÍCULAS"}},
    {L"FIRE, SMOKE, WATER AND BLOOD AS PARTICLES IN THE 3D VIEW. OFF: THE GAME'S SPRITES, AS FROM ABOVE", NULL, "r2_800",
     {L"FEU, FUMÉE, EAU ET SANG EN PARTICULES DANS LA VUE 3D. NON : LES SPRITES DU JEU, COMME VU DE HAUT",
      L"FEUER, RAUCH, WASSER UND BLUT ALS PARTIKEL IN DER 3D-ANSICHT. AUS: DIE SPRITES DES SPIELS, WIE VON OBEN",
      L"FUOCO, FUMO, ACQUA E SANGUE COME PARTICELLE NELLA VISTA 3D. NO: GLI SPRITE DEL GIOCO, COME DALL'ALTO",
      L"FUEGO, HUMO, AGUA Y SANGRE COMO PARTÍCULAS EN LA VISTA 3D. NO: LOS SPRITES DEL JUEGO, COMO DESDE ARRIBA"}},
    {L"LOOKED-AT PICTURE", NULL, "r2_760",
     {L"IMAGE DE L'OBJET VU",
      L"BILD DES ANGESEHENEN",
      L"IMMAGINE DI CIÒ CHE GUARDI",
      L"IMAGEN DE LO QUE MIRAS"}},
    {L"AT THE THING", NULL, "r2_761",
     {L"SUR L'OBJET",
      L"AM OBJEKT",
      L"SULL'OGGETTO",
      L"EN EL OBJETO"}},
    {L"ON THE WRIST", NULL, "r2_762",
     {L"AU POIGNET",
      L"AM HANDGELENK",
      L"AL POLSO",
      L"EN LA MUÑECA"}},
    {L"REST YOUR EYES ON A CAR OR A PICKUP AND ITS PICTURE COMES UP OVER IT", NULL, "r2_763",
     {L"FIXEZ UNE VOITURE OU UN BONUS: SON IMAGE APPARAÎT AU-DESSUS",
      L"SIEH EIN AUTO ODER EXTRA LÄNGER AN, DANN ERSCHEINT SEIN BILD DARÜBER",
      L"FISSA UN'AUTO O UN BONUS E LA SUA IMMAGINE APPARE SOPRA",
      L"FIJA LA VISTA EN UN COCHE U OBJETO Y SU IMAGEN APARECE ENCIMA"}},
    {L"WHAT YOU LOOK AT IS SHOWN BESIDE THE RADAR ON YOUR LEFT WRIST", NULL, "r2_764",
     {L"CE QUE VOUS REGARDEZ S'AFFICHE PRÈS DU RADAR AU POIGNET GAUCHE",
      L"WAS DU ANSIEHST, STEHT NEBEN DEM RADAR AM LINKEN HANDGELENK",
      L"CIÒ CHE GUARDI APPARE ACCANTO AL RADAR SUL POLSO SINISTRO",
      L"LO QUE MIRAS SE VE JUNTO AL RADAR EN LA MUÑECA IZQUIERDA"}},
    {L"NO PICTURE OF WHAT YOU LOOK AT", NULL, "r2_765",
     {L"AUCUNE IMAGE DE CE QUE VOUS REGARDEZ",
      L"KEIN BILD VON DEM, WAS DU ANSIEHST",
      L"NESSUNA IMMAGINE DI CIÒ CHE GUARDI",
      L"SIN IMAGEN DE LO QUE MIRAS"}},
    {L"VR VIEW", NULL, "r2_766",
     {L"VUE VR",
      L"VR-ANSICHT",
      L"VISTA VR",
      L"VISTA VR"}},
    {L"FROM THE EYES", NULL, "r2_767",
     {L"PAR LES YEUX",
      L"AUS DEN AUGEN",
      L"DAGLI OCCHI",
      L"DESDE LOS OJOS"}},
    {L"BEHIND THE BACK", NULL, "r2_768",
     {L"DERRIÈRE LE DOS",
      L"HINTER DEM RÜCKEN",
      L"ALLE SPALLE",
      L"DETRÁS DE LA ESPALDA"}},
    {L"FROM ABOVE", NULL, "r2_769",
     {L"D'EN HAUT",
      L"VON OBEN",
      L"DALL'ALTO",
      L"DESDE ARRIBA"}},
    {L"YOU ARE THERE YOURSELF, WITH YOUR OWN HANDS. HOLD Y IN THE GAME TO CHANGE THE VIEW", NULL, "r2_770",
     {L"VOUS Y ÊTES, AVEC VOS PROPRES MAINS. MAINTENEZ Y EN JEU POUR CHANGER DE VUE",
      L"DU BIST SELBST DORT, MIT DEINEN HÄNDEN. HALTE Y IM SPIEL FÜR EINE ANDERE ANSICHT",
      L"SEI LÌ DI PERSONA, CON LE TUE MANI. TIENI Y NEL GIOCO PER CAMBIARE VISTA",
      L"ESTÁS ALLÍ, CON TUS PROPIAS MANOS. MANTÉN Y EN EL JUEGO PARA CAMBIAR DE VISTA"}},
    {L"YOU STAND BEHIND HIM AND PLAY WITH THE BUTTONS. HOLD Y TO CHANGE THE VIEW", NULL, "r2_771",
     {L"VOUS ÊTES DERRIÈRE LUI ET JOUEZ AVEC LES BOUTONS. MAINTENEZ Y POUR CHANGER DE VUE",
      L"DU STEHST HINTER IHM UND SPIELST MIT DEN TASTEN. HALTE Y FÜR EINE ANDERE ANSICHT",
      L"STAI DIETRO DI LUI E GIOCHI CON I TASTI. TIENI Y PER CAMBIARE VISTA",
      L"ESTÁS DETRÁS DE ÉL Y JUEGAS CON LOS BOTONES. MANTÉN Y PARA CAMBIAR DE VISTA"}},
    {L"THE CITY LIES BELOW YOU LIKE A MODEL. THE RIGHT STICK AIMS. HOLD Y TO CHANGE THE VIEW", NULL, "r2_772",
     {L"LA VILLE EST À VOS PIEDS COMME UNE MAQUETTE. LE STICK DROIT VISE. MAINTENEZ Y POUR CHANGER DE VUE",
      L"DIE STADT LIEGT WIE EIN MODELL UNTER DIR. DER RECHTE STICK ZIELT. HALTE Y FÜR EINE ANDERE ANSICHT",
      L"LA CITTÀ È SOTTO DI TE COME UN PLASTICO. LA LEVETTA DESTRA MIRA. TIENI Y PER CAMBIARE VISTA",
      L"LA CIUDAD ESTÁ A TUS PIES COMO UNA MAQUETA. EL STICK DERECHO APUNTA. MANTÉN Y PARA CAMBIAR DE VISTA"}},
    {L"HOLD: PAUSE", NULL, "r2_773",
     {L"MAINTENIR : PAUSE",
      L"HALTEN: PAUSE",
      L"TIENI: PAUSA",
      L"MANTÉN: PAUSA"}},
    {L"HOLD: NEXT VIEW", NULL, "r2_774",
     {L"MAINTENIR : VUE",
      L"HALTEN: ANSICHT",
      L"TIENI: VISTA",
      L"MANTÉN: VISTA"}},
    // reG2-3D (turn 1155): TOP-DOWN LOOK
    // reG2-3D (turn 1156): DYNAMIC WEATHER, and the weather that stays while it is off
    {L"CLEAR SKY", NULL, "r2_780", {L"CIEL DÉGAGÉ", L"KLARER HIMMEL", L"SERENO", L"DESPEJADO"}},
    {L"PARTLY CLOUDY", NULL, "r2_781", {L"PARTIELLEMENT NUAGEUX", L"TEILWEISE BEWÖLKT", L"PARZIALMENTE NUVOLOSO", L"PARCIALMENTE NUBLADO"}},
    {L"OVERCAST", NULL, "r2_782", {L"COUVERT", L"BEDECKT", L"COPERTO", L"CUBIERTO"}},
    {L"DRIZZLE", NULL, "r2_783", {L"BRUINE", L"NIESELREGEN", L"PIOGGERELLA", L"LLOVIZNA"}},
    {L"LIGHT RAIN", NULL, "r2_784", {L"PLUIE FINE", L"LEICHTER REGEN", L"PIOGGIA LEGGERA", L"LLUVIA LIGERA"}},
    {L"RAIN", NULL, "r2_785", {L"PLUIE", L"REGEN", L"PIOGGIA", L"LLUVIA"}},
    {L"THUNDERSTORM", NULL, "r2_786", {L"ORAGE", L"GEWITTER", L"TEMPORALE", L"TORMENTA"}},
    {L"FOG", NULL, "r2_787", {L"BROUILLARD", L"NEBEL", L"NEBBIA", L"NIEBLA"}},
    {L"DYNAMIC WEATHER", NULL, "r2_788", {L"MÉTÉO DYNAMIQUE", L"DYNAMISCHES WETTER", L"METEO DINAMICO", L"CLIMA DINÁMICO"}},
    {L"THE WEATHER STAYS AS IT IS SET BELOW", NULL, "r2_789", {L"LA MÉTÉO RESTE CELLE CHOISIE CI-DESSOUS", L"DAS WETTER BLEIBT, WIE ES DARUNTER EINGESTELLT IST", L"IL METEO RESTA QUELLO SCELTO QUI SOTTO", L"EL TIEMPO SE QUEDA COMO SE ELIGE ABAJO"}},
    {L"THIS WEATHER HOLDS DAY AND NIGHT, UNTIL IT IS CHANGED HERE", NULL, "r2_790", {L"CETTE MÉTÉO DURE JOUR ET NUIT, JUSQU'À CE QU'ON LA CHANGE ICI", L"DIESES WETTER BLEIBT TAG UND NACHT, BIS ES HIER GEÄNDERT WIRD", L"QUESTO METEO DURA GIORNO E NOTTE, FINCHÉ NON SI CAMBIA QUI", L"ESTE TIEMPO DURA DÍA Y NOCHE, HASTA QUE SE CAMBIE AQUÍ"}},
    {L"HOW MUCH FOG LIES IN THE STREETS, IN ANY WEATHER", NULL, "r2_791", {L"LA QUANTITÉ DE BROUILLARD DANS LES RUES, PAR TOUS LES TEMPS", L"WIE VIEL NEBEL IN DEN STRASSEN LIEGT, BEI JEDEM WETTER", L"QUANTA NEBBIA C'È NELLE STRADE, CON QUALSIASI METEO", L"CUÁNTA NIEBLA HAY EN LAS CALLES, CON CUALQUIER TIEMPO"}},
    // reG2-3D (turn 1183)
    {L"VR CONTROLLERS", NULL, "r2_801", {L"MANETTES VR", L"VR-CONTROLLER", L"CONTROLLER VR", L"MANDOS VR"}},
    // reG2-3D (turn 1190): PHOTO MODE
    {L"PHOTO MODE", NULL, "r2_802", {L"MODE PHOTO", L"FOTOMODUS", L"MODALITÀ FOTO", L"MODO FOTO"}},
    {L"PHOTO SAVED", NULL, "r2_803", {L"PHOTO ENREGISTRÉE", L"FOTO GESPEICHERT", L"FOTO SALVATA", L"FOTO GUARDADA"}},
    {L"THE PHOTO COULD NOT BE SAVED", NULL, "r2_804", {L"LA PHOTO N'A PAS PU ÊTRE ENREGISTRÉE", L"DAS FOTO KONNTE NICHT GESPEICHERT WERDEN", L"IMPOSSIBILE SALVARE LA FOTO", L"NO SE PUDO GUARDAR LA FOTO"}},
    {L"FLY", NULL, "r2_805", {L"VOLER", L"FLIEGEN", L"VOLA", L"VOLAR"}},
    {L"FASTER", NULL, "r2_806", {L"PLUS VITE", L"SCHNELLER", L"PIÙ VELOCE", L"MÁS RÁPIDO"}},
    {L"TILT", NULL, "r2_807", {L"INCLINER", L"NEIGEN", L"INCLINA", L"INCLINAR"}},
    {L"TAKE A PHOTO", NULL, "r2_808", {L"PRENDRE UNE PHOTO", L"FOTO MACHEN", L"SCATTA UNA FOTO", L"HACER UNA FOTO"}},
    {L"HIDE THIS", NULL, "r2_809", {L"CACHER CECI", L"DIES AUSBLENDEN", L"NASCONDI", L"OCULTAR ESTO"}},
    {L"START OVER", NULL, "r2_811", {L"RECOMMENCER", L"VON VORN", L"RICOMINCIA", L"EMPEZAR DE NUEVO"}},
    {L"DOWN, UP", NULL, "r2_813", {L"BAS, HAUT", L"AB, AUF", L"GIÙ, SU", L"ABAJO, ARRIBA"}},
    {L"TOP-DOWN LOOK", NULL, "r2_775", {L"ASPECT VU DU HAUT", L"STIL VON OBEN", L"ASPETTO DALL'ALTO", L"ASPECTO DESDE ARRIBA"}},
    {L"SPRITES", NULL, "r2_776", {L"SPRITES", L"SPRITES", L"SPRITE", L"SPRITES"}},
    {L"3D MODELS", NULL, "r2_777", {L"MODÈLES 3D", L"3D-MODELLE", L"MODELLI 3D", L"MODELOS 3D"}},
    {L"FROM ABOVE THE PEOPLE, CARS AND STREET THINGS ARE THE GAME'S SPRITES, IN THE HEADSET TOO", NULL, "r2_778",
     {L"VUS DU HAUT, LES GENS, LES VOITURES ET LES OBJETS SONT LES SPRITES DU JEU, DANS LE CASQUE AUSSI",
      L"VON OBEN SIND LEUTE, AUTOS UND GEGENSTÄNDE DIE SPRITES DES SPIELS, AUCH IM HEADSET",
      L"DALL'ALTO PERSONE, AUTO E OGGETTI SONO GLI SPRITE DEL GIOCO, ANCHE NEL VISORE",
      L"DESDE ARRIBA LA GENTE, LOS COCHES Y LOS OBJETOS SON LOS SPRITES DEL JUEGO, TAMBIÉN EN EL VISOR"}},
    {L"FROM ABOVE THE PEOPLE, CARS AND STREET THINGS ARE 3D MODELS, IN THE HEADSET TOO", NULL, "r2_779",
     {L"VUS DU HAUT, LES GENS, LES VOITURES ET LES OBJETS SONT DES MODÈLES 3D, DANS LE CASQUE AUSSI",
      L"VON OBEN SIND LEUTE, AUTOS UND GEGENSTÄNDE 3D-MODELLE, AUCH IM HEADSET",
      L"DALL'ALTO PERSONE, AUTO E OGGETTI SONO MODELLI 3D, ANCHE NEL VISORE",
      L"DESDE ARRIBA LA GENTE, LOS COCHES Y LOS OBJETOS SON MODELOS 3D, TAMBIÉN EN EL VISOR"}},
    {L"TRIGGER - QUIT THE GAME", NULL, "r2_755",
     {L"GÂCHETTE - QUITTER LE JEU",
      L"ABZUG - SPIEL BEENDEN",
      L"GRILLETTO - ESCI DAL GIOCO",
      L"GATILLO - SALIR DEL JUEGO"}},
    {L"PICTURE SIZE, LIGHTS, SHADOWS AND DRAW DISTANCE OF THE 3D VIEW. A CHANGE APPLIES AFTER A RESTART", NULL, "r2_600",
     {L"TAILLE DE L'IMAGE, LUMIÈRES, OMBRES ET DISTANCE D'AFFICHAGE DE LA VUE 3D. LE CHANGEMENT S'APPLIQUE AU REDÉMARRAGE",
      L"BILDGRÖSSE, LICHTER, SCHATTEN UND SICHTWEITE DER 3D-ANSICHT. EINE ÄNDERUNG GILT NACH DEM NEUSTART",
      L"DIMENSIONE DELL'IMMAGINE, LUCI, OMBRE E DISTANZA VISIVA DELLA VISTA 3D. LA MODIFICA VALE DOPO IL RIAVVIO",
      L"TAMAÑO DE IMAGEN, LUCES, SOMBRAS Y DISTANCIA DE DIBUJADO DE LA VISTA 3D. EL CAMBIO SE APLICA AL REINICIAR"}},
    // reG2-3D (turn 1084): the start menu's line about a newer release (options_menu.cpp)
    {L"UPDATE AVAILABLE", NULL, "r2_621", {L"MISE À JOUR DISPONIBLE", L"UPDATE VERFÜGBAR", L"AGGIORNAMENTO DISPONIBILE", L"ACTUALIZACIÓN DISPONIBLE"}},
    {L"UP TO DATE", NULL, "r2_622", {L"À JOUR", L"AKTUELL", L"AGGIORNATO", L"ACTUALIZADO"}},
    {L"UPDATE CHECK FAILED", NULL, "r2_623",
     {L"MISES À JOUR NON VÉRIFIÉES", L"UPDATE-PRÜFUNG FEHLGESCHLAGEN", L"VERIFICA NON RIUSCITA", L"NO SE PUDO COMPROBAR"}},
    // reG2-3D (turn 1011): MENU STYLE (menu_shell.hpp)
    {L"MENU STYLE", NULL, "r2_587", {L"STYLE DES MENUS", L"MENÜSTIL", L"STILE MENU", L"ESTILO DE MENÚS"}},
    {L"ONE LAYOUT FOR EVERY MENU: TABS ON TOP, THE OPTIONS' CATEGORIES ON THE LEFT", NULL, "r2_588",
     {L"UNE MISE EN PAGE POUR TOUS LES MENUS : ONGLETS EN HAUT, CATÉGORIES DES OPTIONS À GAUCHE",
      L"EIN LAYOUT FÜR ALLE MENÜS: REITER OBEN, DIE KATEGORIEN DER OPTIONEN LINKS",
      L"UN LAYOUT PER TUTTI I MENU: SCHEDE IN ALTO, CATEGORIE DELLE OPZIONI A SINISTRA",
      L"UN DISEÑO PARA TODOS LOS MENÚS: PESTAÑAS ARRIBA, CATEGORÍAS DE LAS OPCIONES A LA IZQUIERDA"}},
    {L"THE MENUS AS THEY WERE BEFORE THE NEW LAYOUT", NULL, "r2_589",
     {L"LES MENUS TELS QU'ILS ÉTAIENT AVANT", L"DIE MENÜS WIE VOR DEM NEUEN LAYOUT", L"I MENU COM'ERANO PRIMA",
      L"LOS MENÚS COMO ERAN ANTES"}},
    {L"PAUSE", NULL, "r2_590", {L"PAUSE", L"PAUSE", L"PAUSA", L"PAUSA"}},
};
const s32 kNumTranslations = sizeof(kTranslations) / sizeof(kTranslations[0]);

// The texts in the game's font codes for the loaded table, each at sCacheStart, its plural forms one after the other
// with a 0 between them; built again when the table or its translation changes.
std::vector<wchar_t> sCacheText;
size_t sCacheStart[kNumTranslations];
u8 sCacheForms[kNumTranslations];
const TextTable* sCacheTable;
char sCacheLang;
u32 sCacheGeneration;
bool sCacheBuilt;
// The language's CLDR plural rule: 0 one|other, 1 Polish, 2 Russian and Ukrainian, 3 Brazilian (one: 0 and 1).
s32 sPluralRule;

s32 TranslationLanguage(char code)
{
    switch (code)
    {
        case 'f':
            return 0;
        case 'g':
            return 1;
        case 'i':
            return 2;
        case 's':
            return 3;
        default:
            return -1;
    }
}

s32 Clamp(s32 v, s32 lo, s32 hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

s32 Wrap(s32 v, s32 n)
{
    return (v % n + n) % n;
}

void SetOption(const char* name, DWORD type, const void* pData, DWORD size)
{
    HKEY hKey;
    if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\DMA Design Ltd\\GTA2\\Option", 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                        &hKey, NULL) == ERROR_SUCCESS)
    {
        RegSetValueExA(hKey, name, 0, type, static_cast<const BYTE*>(pData), size);
        RegCloseKey(hKey);
    }
}

bool AnyLanguageInstalled(s32 index)
{
    return index < kNumLanguages ? LanguageInstalled(kLanguages[index].mCode)
                                 : PortLanguages::Available(PortLanguages::kLanguages[index - kNumLanguages].mCode);
}

s32 LanguageIndex()
{
    if (const PortLanguages::Language* pPort = PortLanguages::Selected())
    {
        const s32 index = kNumLanguages + static_cast<s32>(pPort - PortLanguages::kLanguages);
        if (AnyLanguageInstalled(index))
        {
            return index;
        }
    }
    char code[16] = "e";
    gRegistry.Get_Option("language", reinterpret_cast<BYTE*>(code), sizeof(code));
    for (s32 i = 0; i < kNumLanguages; i++)
    {
        if (kLanguages[i].mCode == code[0] && LanguageInstalled(code[0]))
        {
            return i;
        }
    }
    return 0;
}

// Volumes are shown 0 to 10, stored 0 to 127.
s32 VolumeStep(s32 volume)
{
    return (volume * 10 + 63) / 127;
}

const char* ScreenName(Id id)
{
    switch (id)
    {
        case kLighting:
            return "lighting";
        case kExplodingScores:
            return "exploding_on";
        case kFrameLimit:
            return "port_max_fps";
        case kVsync:
            return "port_vsync";
        case kTrueColour:
            return "gl_true_colour";
        case kBloom:
            return "gl_bloom";
        case kPerPixelLighting:
            return "gl_pixel_lighting";
        case kZoom:
            return "camera_zoom";
        case kHudScale:
            return "hud_scale";
        case kSafeArea:
            return "hud_margin";
        case kTouchControls:
            return "touch_controls";
        case kTouchSize:
            return "touch_size";
        case kTouchOpacity:
            return "touch_opacity";
        case kTouchSteer: // reG2-3D (turn 1227)
            return "port_touch_steer";
        case kLightEffects:
            return "light_effects";
        case kTextureFilter:
            return "gl_texture_filter";
        // reG2-3D (docs-3d/STATUS-3D.md, turn 540): FONTS
        case kFontStyle:
            return "port_font_style";
        case kAntiAliasing:
            return "gl_msaa";
        case kShadows:
            return "gl_soft_shadows";
        case kDayLength:
            return "day_length";
        case kStartTime:
            return "day_start";
        case kClock:
            return "day_clock";
        case kControls:
            return "port_controls";
        case kAimCamera:
            return "port_aim_camera";
        case kStrafeAnimation:
            return "port_strafe_animation";
        // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM
        case kMouseAim:
            return "port_mouse_aim";
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's CHASE CAMERA option
        case kFollowCamera:
            // Renamed: the old default was off and a saved value of it kept the camera from following the car,
            // which is what made the steering read as inverted once the car turned. This one starts on.
            return "port_follow_camera_follow";
        case kCrosshair:
            return "port_crosshair";
        // reG2-3D (turn 779): RETICLE (the classic ring or the GTA III-style crosshair)
        case kReticle:
            return "port_reticle";
        // reG2-3D (turn 806): the 3D view's aiming
        case kAimAssist:
            return "port_aim_assist";
        case kAimAssistRange:
            return "port_aim_range";
        case kAimLead:
            return "port_aim_lead";
        case kAimView:
            return "port_aim_view";
        case kShot3D:
            return "port_shot_3d";
        // reG2-3D (turn 831): the aim assist's BULLET MAGNET
        case kBulletMagnet:
            return "port_bullet_magnet";
        case kAimedShots:
            return "port_aimed_shots";
        // reG2-3D (turn 993): SEUKO MOD (the mod menu) and its native cheats' master switch
        case kSeukoMod:
            return "port_seuko_mod";
        case kSeukoCheats:
            return "port_seuko_cheats";
        case kVibration:
            return "port_vibration";
        // reG2-3D (turn 848): DUALSENSE, the adaptive trigger effects (haptics.cpp)
        case kDualSense:
            return "port_dualsense";
        case kBlood:
            return "blood";
        case kUpdateCheck:
            return "update_check";
        case kShowFps:
            return "port_show_fps";
        case kSaving:
            return "port_saving";
        case kRetry:
            return "port_retry";
        case kKfRespawn:
            return "port_kf_respawn";
        case kInfiniteLives:
            return "port_infinite_lives";
        case kAmbientOcclusion:
            return "gl_ambient_occlusion";
        case kFireEffects:
            return "gl_fire_effects";
        case kParticleEffects:
            return "port_particle_effects"; // turn 1167
        case kGunEffects:
            return "port_gun_effects";
        case kBloodEffects:
            return "port_blood_effects";
        case kMinimap:
            return "port_minimap";
        case kMinimapOnly:
            return "port_minimap_only";
        case kMinimapSkin:
            return "port_minimap_skin";
        // reG2-3D: GitHub #134, #218, #161
        case kMinimapScale:
            return "port_minimap_scale";
        case kMinimapZoom:
            return "port_minimap_zoom";
        case kSpeedometer:
            return "port_speedometer";
        case kDamageFeedback:
            return "port_damage_flash";
        case kCarCamera:
            return "port_car_camera";
        case kCarZoom:
            return "port_car_zoom";
        case kAspectRatio:
            return "port_aspect_ratio";
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's SHADERS, 3D VIEW and RENDERER options
        case kShaders3D:
            return "port_3d_shaders";
        case kView3D:
            return "port_view_3d";
        case kRenderer3D:
            return "port_3d_renderer";
        case kPathTracing:
            return "port_3d_path_tracing";
        // reG2-3D: HUD STYLE
        case kHudStyle:
            return "port_hud_style";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and JUMP ASSIST
        case kSprint:
            return "port_sprint";
        case kJumpAssist:
            return "port_jump_assist";
        // reG2-3D (turn 1050): ANALOGUE WALK
        case kAnalogWalk:
            return "port_analog_walk";
        // reG2-3D (turn 1065): CHARACTER MODEL (0, CLASSIC, by default)
        case kOutfit:
            return "port_outfit";
        // reG2-3D: INVERT Y and PEDALS (both 0 by default)
        case kInvertY:
            return "port_invert_y";
        case kPedals:
            return "port_pedals";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE
        case kKeepBodies:
            return "port_keep_bodies";
        case kBigPools:
            return "port_big_pools";
        case kLongBlood:
            return "port_long_blood";
        case kFootprints:
            return "port_footprints";
        // reG2-3D (turn 1108): the bodies' physics
        case kRagdoll:
            return "port_ragdoll";
        case kBodyPhysics:
            return "port_body_physics";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's camera extras
        case kCamDistance:
            return "port_cam_distance";
        case kSpeedDistance:
            return "port_cam_speed_distance";
        case kLookAhead:
            return "port_cam_look_ahead";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER
        case kWeather:
            return "port_weather";
        case kWeatherKind:
            return "port_weather_kind";
        case kWeatherFog:
            return "port_weather_fog";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS
        case kScorchMarks:
            return "port_scorch_marks";
        case kDebris:
            return "port_debris";
        case kBlastCloud:
            return "port_blast_cloud";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL
        case kWeaponWheel:
            return "port_weapon_wheel";
        case kWheelSlow:
            return "port_weapon_wheel_slow";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL and MIXTAPE (registry keys the modules read too)
        case kRadioDial:
            return "port_radio_dial";
        case kRadioStyle:
            return "port_radio_style";
        case kRadioRemember:
            return "port_radio_remember";
        case kRadioOff:
            return "port_radio_off";
        case kMixtapeSource:
            return "port_mixtape_source";
        case kMixtapeOrder:
            return "port_mixtape_shuffle";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL (compat/src/pad.cpp reads the three numbers)
        case kAnalogFeel:
            return "port_analog_feel";
        case kSteerDead:
            return "port_steer_dead";
        case kSteerCurve:
            return "port_steer_curve";
        case kPedalCurve:
            return "port_pedal_curve";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH (port/src/punch.cpp reads the switch too)
        case kPunch:
            return "port_punch";
        // reG2-3D (PLAN-VR)
        case kVrTurn:
            return "port_vr_turn";
        case kVrReload:
            return "port_vr_reload";
        case kVrComfort:
            return "port_vr_comfort";
        case kVrHeight:
            return "port_vr_height";
        case kVrTurnSpeed:
            return "port_vr_turn_speed";
        case kVrMoveHand:
            return "port_vr_move_hand";
        case kVrSticks:
            return "port_vr_sticks";
        case kVrRoomWalk:
            return "port_vr_room_walk";
        case kVrCarry:
            return "port_vr_carry";
        case kVrHolster:
            return "port_vr_holster";
        case kVrGrip:
            return "port_vr_let_go"; // turn 1167: HOLD by default; port_vr_grip was written by every setup before
        case kVrCollision:
            return "port_vr_collision";
        case kVrBlows:
            return "port_vr_blows";
        case kVrSteer:
            return "port_vr_steer";
        case kVrWheelTurn:
            return "port_vr_wheel_turn";
        case kVrWheelDead:
            return "port_vr_wheel_dead";
        case kVrMessages:
            return "port_vr_messages";
        case kVrRumble:
            return "port_vr_rumble";
        case kVrHudSize:
            return "port_vr_hud_size";
        case kVrHudAway:
            return "port_vr_hud_away";
        case kVrLookedAt:
            return "port_vr_looked_at";
        case kVrView:
            return "port_vr_view";
        case kTopDownLook:
            return "port_topdown_models";
        // reG2-3D: VEHICLE HANDLING (port/src/driving.cpp)
        case kHandling:
            return "port_handling";
        // reG2-3D (turn 1011): MENU STYLE
        case kMenuStyle:
            return "port_menu_style";
        // reG2-3D (turn 1047): QUALITY (the name PortDeviceTier reads)
        case kDeviceQuality:
            return "port_tier";
        // reG2-3D: RENDER SCALE
        case kRenderScale:
            return "port_render_scale";
        // reG2-3D: MOTION BLUR (port/3D/pass3d.cpp reads the switch too)
        case kMotionBlur:
            return "port_motion_blur";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PAD PICTURE (port/src/pad_layout.cpp reads it)
        case kPadPicture:
            return "port_pad_picture";
        // reG2-3D (turn 828): MODE keeps no screen value of its own (see Change)
        case kPreset:
            return "gl_preset";
        default:
            return "car_headlights";
    }
}

#if defined(GTA2_PORT_SDL)
s32 PresetDefault(Id id);
#endif

#if defined(GTA2_PORT_SDL)
s32 DefaultHudScale();
#endif

// reG2-3D (turn 830): the game's own settings are on by default; the port's graphics additions off. The MODE table's
// rows are RE-G2's where nothing was saved (or the last mode's, see PresetDefault).
s32 ScreenDefault(Id id)
{
#if defined(GTA2_PORT_SDL)
    const s32 preset = PresetDefault(id);
    if (preset >= 0)
    {
        return preset;
    }
#endif
    if (id == kFrameLimit)
    {
        return 60;
    }
#if defined(GTA2_PORT_SDL)
    if (id == kHudScale)
    {
        return DefaultHudScale();
    }
#endif
    if (id == kHudScale || id == kTouchSize)
    {
        return 100;
    }
    if (id == kTouchOpacity)
    {
        return 60;
    }
    // reG2-3D (turn 1049): a day of 12 minutes that starts at 14:00 (15 and 18:00 before)
    if (id == kDayLength)
    {
        return 12;
    }
    if (id == kStartTime)
    {
        return 14;
    }
    // reG2-3D (turn 1049): the minimap as the RADAR, drawn in place of the game's own arrows
    if (id == kMinimapOnly || id == kMinimapSkin)
    {
        return 1;
    }
    if (id == kVibration)
    {
        return 1;
    }
    // reG2-3D (turn 1050): ANALOGUE WALK on by default
    if (id == kAnalogWalk || id == kVrComfort) // reG2-3D (PLAN-VR): VR COMFORT too
    {
        return 1;
    }
    // reG2-3D (PLAN-VR, turn 1104): the VIRTUAL REALITY page's own: a gun on the back, the hands stop at things
    if (id == kVrRoomWalk || id == kVrCollision || id == kVrBlows)
    {
        return 1;
    }
    // reG2-3D (turn 1108): the bodies' physics is on; it belongs to no MODE, as only the 3D view shows it
    if (id == kRagdoll || id == kBodyPhysics)
    {
        return 1;
    }
    // reG2-3D (turn 1167): the gun goes back to its place as the hand lets go
    if (id == kVrGrip)
    {
        return 1;
    }
    // reG2-3D (turn 1119): the picture of what is looked at is on the wrist, by the owner's wish
    if (id == kVrLookedAt)
    {
        return 1;
    }
    if (id == kVrTurnSpeed)
    {
        return 2;
    }
    if (id == kVrWheelTurn)
    {
        return 135;
    }
    if (id == kVrWheelDead)
    {
        return 6;
    }
    if (id == kVrRumble || id == kVrHudSize)
    {
        return 100;
    }
    if (id == kVrHudAway)
    {
        return 15;
    }
    // reG2-3D (turn 848): DUALSENSE on by default (a DualSense pad gets the trigger effects; other pads get none)
    if (id == kDualSense)
    {
        return 1;
    }
    // reG2-3D (turn 1049): the 3D view's CAMERA DISTANCE at 90 % of the view's own boom (100 % before)
    if (id == kCamDistance)
    {
        return 90;
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's RENDERER: not saved yet, the first start's check picks VULKAN or OPENGL
    if (id == kRenderer3D)
    {
        return PortOptions3D::DefaultRenderer();
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): TURN RADIO OFF is on, MIXTAPE plays every album in folder order,
    // REMEMBER RADIO STATION off (the RADIO DIAL itself is in the MODE table)
    if (id == kMixtapeSource)
    {
        return -1;
    }
    if (id == kRadioOff)
    {
        return 1;
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL: the steering as the port had it (25 % dead zone, a
    // straight curve), the pedals straight too
    if (id == kSteerDead)
    {
        return kFeelDead[0];
    }
    if (id == kSteerCurve)
    {
        return kFeelCurve[0];
    }
    if (id == kPedalCurve)
    {
        return kPedalCurves[0];
    }
    // reG2-3D: MINIMAP SIZE and MINIMAP ZOOM at the game's own (100 %)
    if (id == kMinimapScale || id == kMinimapZoom)
    {
        return 100;
    }
    // reG2-3D: SEUKO MOD (the mod menu) and its cheats are off by default (turn 993 had them on)
    if (id == kSeukoMod || id == kSeukoCheats)
    {
        return 0;
    }
    // reG2-3D: the game's own EXPLODING SCORES and VSYNC, and the update check, are on by default
    return id == kExplodingScores || id == kVsync || id == kUpdateCheck ? 1 : 0;
}

s32 Screen(Id id)
{
#if defined(__EMSCRIPTEN__)
    // The page's ?nofx (web/site/app.js): the ENHANCED rendering passes off for this session, to compare frame rates.
    static const bool sNoFx = getenv("GTA2_NOFX") != NULL;
    // reG2-3D: MOTION BLUR off with ?nofx too
    if (sNoFx && (id == kPerPixelLighting || id == kShadows || id == kAmbientOcclusion || id == kFireEffects || id == kGunEffects ||
                  id == kBloom || id == kAntiAliasing || id == kMotionBlur))
    {
        return 0;
    }
#endif
#if defined(GTA2_PORT_SDL)
    // Read many times a frame: from the registry again only once it changed (a value read without one writes it).
    static s32 sValue[kCount];
    static unsigned sReadAt[kCount]; // the registry's generation + 1 when read, 0 not yet
    if (id >= 0 && id < kCount)
    {
        if (sReadAt[id] != port_RegistryGeneration() + 1)
        {
            sValue[id] = gRegistry.Get_Screen_Setting(ScreenName(id), ScreenDefault(id));
            sReadAt[id] = port_RegistryGeneration() + 1;
        }
        return sValue[id];
    }
#endif
    return gRegistry.Get_Screen_Setting(ScreenName(id), ScreenDefault(id));
}

// reG2-3D: the merged BLOOD option. OFF (0), ORIGINAL (1: the original's pools of blood) or FULL (2: with BLOOD
// EFFECTS). Stored in the game's "blood" key as the level; a setup from before the merge had "blood" 1 with the
// BLOOD EFFECTS option (port_blood_effects) 1 and reads FULL. The key is written along with port_blood_effects so a
// setup that goes back to an older build keeps its blood effects.
s32 BloodLevel()
{
    const s32 level = Clamp(Screen(kBlood), 0, 2);
    return level == 1 && Screen(kBloodEffects) != 0 ? 2 : level;
}

void SetBloodLevel(s32 level)
{
    gRegistry.Set_Screen_Setting(ScreenName(kBlood), Clamp(level, 0, 2));
    gRegistry.Set_Screen_Setting(ScreenName(kBloodEffects), level >= 2 ? 1 : 0);
}

const s32 kMaxBloom = 5;

// Steps of the camera zoom: 0 is the original's, each step closer magnifies by 9/8.
const s32 kMinZoom = -5;
const s32 kMaxZoom = 5;
// Cached: the camera and the map renderer read it several times a frame.
bool sZoomRead;
s32 sZoom;
Fix16 sZoomFactor;

// 9/8 to the power of <step>, rounded, in integers: a network game's ends must agree on its view
Fix16 ZoomFactor(s32 step)
{
    step = Clamp(step, kMinZoom, kMaxZoom);
    int64_t num = 16384, den = 1;
    for (s32 i = 0; i < (step < 0 ? -step : step); i++)
    {
        num *= step < 0 ? 8 : 9;
        den *= step < 0 ? 9 : 8;
    }
    return Fix16(static_cast<s32>((2 * num + den) / (2 * den)), 0);
}

void SetZoom(s32 zoom)
{
    sZoom = Clamp(zoom, kMinZoom, kMaxZoom);
    sZoomFactor = ZoomFactor(sZoom);
    sZoomRead = true;
}

Fix16 sNetworkZoomFactor = ZoomFactor(0);

s32 Zoom()
{
    if (!sZoomRead)
    {
        SetZoom(Screen(kZoom));
    }
    return sZoom;
}

s32 CarZoom()
{
    return Clamp(Screen(kCarZoom), kMinZoom, kMaxZoom);
}

s32 CarCamera()
{
    return Clamp(Screen(kCarCamera), 0, kNumCarCameras - 1);
}

s32 AspectRatio()
{
    return Clamp(Screen(kAspectRatio), 0, kNumAspectRatios - 1);
}

// HUD SCALE in percent, by steps of 10; SAFE AREA in percent. Cached: each HUD element reads them.
const s32 kMinHudScale = 50;
const s32 kMaxHudScale = 150;
// reG2-3D: MINIMAP SIZE in percent (70..150, steps of 10) and MINIMAP ZOOM: how much more map it shows
const s32 kMinMinimapPercent = 70;
const s32 kMaxMinimapScale = 150;
const s32 kMinMinimapZoom = 100;
const s32 kMaxMinimapZoom = 200;

#if defined(GTA2_PORT_SDL)
// A screen under 600 dp high (a phone's) gets a HUD larger by what it lacks, up to the most. From the display's mode and
// content scale: the window's display scale depends on its asking for high pixel density.
s32 DefaultHudScale()
{
    static s32 sDefault = -1;
    if (sDefault < 0)
    {
        SDL_Window* pWindow = port_MainSDLWindow();
        const SDL_DisplayID display = pWindow ? SDL_GetDisplayForWindow(pWindow) : SDL_GetPrimaryDisplay();
        const SDL_DisplayMode* pMode = display ? SDL_GetCurrentDisplayMode(display) : NULL;
        const f32 scale = display ? SDL_GetDisplayContentScale(display) : 0.0f;
        const s32 side = pMode ? SDL_min(pMode->w, pMode->h) : 0;
        if (scale <= 0 || side <= 0)
        {
            return 100;
        }
        const f32 heightDp = side / scale;
        sDefault = Clamp(static_cast<s32>(60000.0f / heightDp) / 10 * 10, 100, kMaxHudScale);
        SDL_Log("HUD SCALE %d by default: the screen %.0f dp high (%d at a content scale of %.2f)", sDefault, heightDp, side, scale);
    }
    return sDefault;
}
#endif
const s32 kMaxSafeArea = 10;
const s32 kMinTouchSize = 50;
const s32 kMaxTouchSize = 200;
const s32 kMinTouchOpacity = 10;
const s32 kMaxTouchOpacity = 100;
const wchar_t* const kTouchModes[] = {L"AUTO", L"ON", L"OFF"};
s32 sHudScale = -1;
s32 sSafeArea = -1;
s32 sTwinStick = -1;
const s32 kMinDayLength = 3;
const s32 kMaxDayLength = 60;
#if defined(GTA2_PORT_SDL)
const wchar_t* const kLightings[] = {L"NOON", L"DUSK", L"DAY-NIGHT CYCLE"};
#else
const wchar_t* const kLightings[] = {L"NOON", L"DUSK"};
#endif
const s32 kNumLightings = sizeof(kLightings) / sizeof(kLightings[0]);

s32 HudScalePercent()
{
    if (sHudScale < 0)
    {
        sHudScale = Clamp(Screen(kHudScale), kMinHudScale, kMaxHudScale) / 10 * 10;
    }
    return sHudScale;
}

s32 SafeAreaPercent()
{
    if (sSafeArea < 0)
    {
        sSafeArea = Clamp(Screen(kSafeArea), 0, kMaxSafeArea);
    }
    return sSafeArea;
}

// The HUD's scale is set with the screen's size, as the HUD lays its texts out.
void RefreshHud()
{
    if (port_GameRunning() && gViewCamera)
    {
        gGame_0x40->SetScreenSize(gViewCamera->mScreenPxWidth, gViewCamera->mScreenPxHeight);
    }
}
#if defined(GTA2_PORT_SDL)
// A sample count, lowered to one the renderer can do.
s32 MsaaIndex(s32 stored)
{
    const s32 max = port_MaxMsaaSamples();
    s32 i = kNumMsaaValues - 1;
    while (i > 0 && (kMsaaValues[i] > stored || kMsaaValues[i] > max))
    {
        i--;
    }
    return i;
}

s32 TextureFilterIndex()
{
    s32 i = 0;
    while (i < kNumTextureFilters - 1 && kTextureFilterValues[i] < Screen(kTextureFilter))
    {
        i++;
    }
    return i;
}

s32 MsaaIndex()
{
    return MsaaIndex(Screen(kAntiAliasing));
}

// reG2-3D (turn 810, turn 828): MODE (the GAME page's first row; the old GRAPHICS PRESET): the port's setup in one
// switch — CLASSIC, the original game, RE-G2, the port's own defaults, or MODERN, everything the port adds at its
// most. It shows CUSTOM when the settings match none of them.
enum Preset
{
    kClassic,
    // reG2-3D (turn 830): RE-G2, the port's own set, between the original game and the port at its most
    kReG2,
    kModern,
    kCustom,
};
// reG2-3D (turn 828): MODE's values — RE-G2 is the port's own set, the one a fresh setup and the welcome page get
const wchar_t* const kPresetNames[] = {L"CLASSIC", L"RE-G2", L"MODERN", L"CUSTOM"};

struct PresetValue
{
    Id mId;
    s32 mValue[3]; // reG2-3D (turn 830): CLASSIC, RE-G2, MODERN
};
// reG2-3D (turn 830): phones and the web: RE-G2 without anti-aliasing, 4x cost 2 ms a frame on an Adreno 630.
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
const s32 kReG2Msaa = 0; // reG2-3D
const s32 kReG2Bloom = 0; // reG2-3D (turn 1049): no BLOOM on a phone or the web either
#else
const s32 kReG2Msaa = 4; // reG2-3D
const s32 kReG2Bloom = 2; // reG2-3D (turn 1049): RE-G2 has BLOOM at 2 on a desktop
#endif
// reG2-3D (turn 1092): RE-G2 has no MODERN LIGHTING on a phone: its GPU pays for it with a smaller, softer picture
#if defined(__ANDROID__)
const s32 kReG2Lighting = 0;
#else
const s32 kReG2Lighting = 1;
#endif
// reG2-3D (turn 828): the MODE table. RE-G2 is the port's own set and the default of every row it holds
// (ScreenDefault); MODERN is everything the port adds, at its most. A preference (language, volumes, HUD scale,
// camera zoom, analogue feel, key bindings) is never part of a mode. A row that is a level or a list (BLOOD, the
// lighting, the gore, the explosions) is stored as the menu counts it, not as a switch.
const PresetValue kModeValues[] = {
    // reG2-3D: MODERN LIGHTING (with PIXEL LIGHTING merged into it), BLOOD merged to a level and MOTION BLUR
    {kTrueColour, {0, 1, 1}},          {kBloom, {0, kReG2Bloom, kMaxBloom}} /* reG2-3D (turn 1049): RE-G2 (the default) has BLOOM at 2 on a desktop */,  {kShaders3D, {0, kReG2Lighting, 1}}, // reG2-3D (turn 1092): off on a phone
    {kTextureFilter, {0, 2, 4}},       {kAntiAliasing, {0, kReG2Msaa, 8}}, {kShadows, {0, 1, 1}},
    {kHeadlights, {0, 1, 1}},          {kLightEffects, {0, 1, 1}},   {kAmbientOcclusion, {0, 1, 1}},
    {kParticleEffects, {0, 1, 1}},     {kFireEffects, {0, 1, 1}},         {kGunEffects, {0, 1, 1}},     {kBlood, {1, 2, 2}},
    {kMotionBlur, {0, 1, 1}},
    // reG2-3D: the world and its time of day
    {kLighting, {1, 2, 2}},            {kClock, {0, 1, 1}},          {kWeather, {0, 1, 1}}, {kWeatherKind, {0, 0, 0}}, {kWeatherFog, {0, 0, 0}}, // reG2-3D (turn 1049): RE-G2 has the WEATHER too
    // reG2-3D: the 3D view and its camera extras
    {kView3D, {0, 1, 1}},              {kFollowCamera, {0, 1, 1}},   {kSpeedDistance, {0, 1, 1}},
    {kLookAhead, {0, 1, 1}},
    // reG2-3D: the HUD, the reticle and the aiming camera
    {kHudStyle, {0, 1, 1}},            {kFontStyle, {0, 1, 1}},      {kMinimap, {0, 1, 1}}, // reG2-3D (turn 1049): RE-G2 has the MINIMAP too
    {kMenuStyle, {0, 1, 1}}, // reG2-3D (turn 1011): the menus' own layout is CLASSIC's too
    {kSpeedometer, {0, 1, 1}},         {kDamageFeedback, {0, 1, 1}}, {kCrosshair, {0, 1, 1}},
    {kReticle, {0, 1, 1}},             {kAimCamera, {0, 1, 1}},      {kStrafeAnimation, {0, 1, 1}},
    // reG2-3D (turn 806): the 3D view's aiming; MODERN reaches farthest with the assist
    {kAimAssist, {0, 1, 1}},           {kAimAssistRange, {0, 1, 2}}, {kAimLead, {0, 0, 1}}, // reG2-3D (turn 838): AIM LEAD is MODERN's — the original has no lead, so RE-G2 leaves it off
    {kAimView, {0, 1, 1}},             {kShot3D, {0, 1, 1}},         {kBulletMagnet, {0, 1, 1}},
    // reG2-3D (turn 806): CLASSIC tank controls, RE-G2 and MODERN the keyboard-and-mouse / pad hybrid
    {kControls, {kControlsClassic, kControlsHybrid, kControlsHybrid}},
    // reG2-3D: play, the saves and the gore
    {kSprint, {0, 1, 1}},              {kJumpAssist, {0, 0, 1}},     {kPunch, {0, 0, 1}},
    {kHandling, {0, 0, 1}}, // reG2-3D: VEHICLE HANDLING: the original's but in MODERN
    {kWeaponWheel, {0, 1, 1}},         {kWheelSlow, {0, 1, 1}},      {kSaving, {kSaveChurch, kSaveAuto, kSaveAuto}},
              {kRetry, {0, 1, 1}},          {kKfRespawn, {0, 1, 1}},
    {kKeepBodies, {0, 0, 1}},          {kBigPools, {0, 1, 100}}, /* reG2-3D (turn 1049): RE-G2 at 1 */     {kLongBlood, {0, 0, 1}},
    {kFootprints, {0, 3, 3}},          {kScorchMarks, {0, 1, 1}},    {kDebris, {0, 1, 2}},
    {kBlastCloud, {0, 2, 4}},
    // reG2-3D: the RADIO DIAL
    {kRadioDial, {0, 1, 1}},
    // reG2-3D (turn 1164): PATH TRACING is in no mode; whoever wants it turns it on himself
    {kPathTracing, {0, 0, 0}},
};
const s32 kNumModeValues = sizeof(kModeValues) / sizeof(kModeValues[0]);

// As the menu shows them: anti-aliasing at what the renderer can do, the others as their lines read them.
s32 PresetSetting(Id id)
{
    switch (id)
    {
        case kAntiAliasing:
            return kMsaaValues[MsaaIndex()];
        case kTextureFilter:
            return kTextureFilterValues[TextureFilterIndex()];
        case kBloom:
            return Clamp(Screen(id), 0, kMaxBloom);
        // reG2-3D: the merged BLOOD option is a level (OFF, ORIGINAL, FULL), not an on/off switch
        case kBlood:
            return BloodLevel();
        // reG2-3D (turn 806): the mode's own lists (the aim assist's range, the three control modes), not on/off switches
        case kAimAssistRange:
            return AimAssistRange();
        case kControls:
            return ControlsMode();
        // reG2-3D (turn 828): the other rows that are a level or a list rather than a switch
        case kLighting:
            return Clamp(Screen(id), 0, kNumLightings - 1);
        case kWeatherKind: // it counts only while it shows
            return Weather() ? 0 : WeatherKind();
        case kWeatherFog:
            return Weather() ? 0 : WeatherFog();
        // reG2-3D: HUD STYLE is a list (HYBRID is in no mode)
        case kHudStyle:
            return Clamp(Screen(id), 0, kNumHudStyles - 1);
        // reG2-3D (turn 1047): QUALITY: 0 AUTO, 1..4 a tier
        case kDeviceQuality:
            return PortDeviceTier::Setting();
        case kBigPools:
            return BigPools();
        case kFootprints:
            return Footprints();
        case kSaving:
            return Clamp(Screen(kSaving), 0, 2);
        case kDebris:
            return Debris();
        case kBlastCloud:
            return BlastCloud();
        default:
            return Screen(id) != 0;
    }
}

s32 PresetTarget(const PresetValue& value, s32 preset)
{
    return value.mId == kAntiAliasing ? kMsaaValues[MsaaIndex(value.mValue[preset])] : value.mValue[preset];
}

// reG2-3D (turn 830): the MODE table's row of a setting, or none.
const PresetValue* ModeRow(Id id)
{
    for (s32 i = 0; i < kNumModeValues; i++)
    {
        if (kModeValues[i].mId == id)
        {
            return &kModeValues[i];
        }
    }
    return NULL;
}

// True while LastPreset asks the settings what they are: a row then reads the table's RE-G2 column, not a mode.
bool sModeGuessing;

// Whether the settings are the mode's, as the menu reads them. BLOOD OFF goes with any of them, as Change leaves it.
bool ModeMatches(s32 preset)
{
    for (s32 i = 0; i < kNumModeValues; i++)
    {
        const Id id = kModeValues[i].mId;
        // reG2-3D (turn 828): the original game reads its own BLOOD and LIGHTING at start-up (Source/winmain.cpp) and
        // stores 1 for a key that was not there yet, so the two say nothing about the player's choice while the mode
        // is guessed.
        if (sModeGuessing && (id == kBlood || id == kLighting || id == kAimLead)) // reG2-3D (turn 838): AIM LEAD — an old profile's ON came from the old RE-G2 default
        {
            continue;
        }
        // reG2-3D (turn 1092): nor does an old phone profile's MODERN LIGHTING, ON by the old default
        if (sModeGuessing && id == kShaders3D && kReG2Lighting == 0)
        {
            continue;
        }
        if (PresetSetting(id) != PresetTarget(kModeValues[i], preset) && !(id == kBlood && BloodLevel() == 0))
        {
            return false;
        }
    }
    return true;
}

// Writes the mode's whole column. The keys go straight in, so no row's own Change runs half way through and sees a
// half applied mode (Change and the guess both write it this way).
void SetMode(s32 preset)
{
    for (s32 i = 0; i < kNumModeValues; i++)
    {
        // reG2-3D: the merged BLOOD option writes both of its keys and the game's own blood flag; switched OFF on
        // another page, it stays off.
        if (kModeValues[i].mId == kBlood)
        {
            if (BloodLevel() != 0)
            {
                SetBloodLevel(PresetTarget(kModeValues[i], preset));
                Init_FrameRateLightingAndExplodingScores();
            }
        }
        else
        {
            gRegistry.Set_Screen_Setting(ScreenName(kModeValues[i].mId), PresetTarget(kModeValues[i], preset));
        }
    }
    sTwinStick = -1; // CONTROLS is in the MODE table, read it again
    gRegistry.Set_Screen_Setting("gl_preset", preset);
    Init_FrameRateLightingAndExplodingScores(); // LIGHTING is in the table too
}

// reG2-3D (turn 830): the mode last chosen; a setup from before it was saved is RE-G2 where its settings are the
// port's own, MODERN where they are the port's at their most, CLASSIC otherwise.
s32 LastPreset()
{
    s32 preset = gRegistry.Get_Screen_Setting("gl_preset", -1);
    // reG2-3D (turn 830): no mode saved yet — ask the settings; the table's RE-G2 column answers the rows read
    if (preset < 0 && !sModeGuessing)
    {
        sModeGuessing = true;
        // reG2-3D (turn 830): the port at its most, else the port's own, else the original game
        preset = ModeMatches(kModern) ? kModern : (ModeMatches(kReG2) ? kReG2 : kClassic);
        gRegistry.Set_Screen_Setting("gl_preset", preset);
        sModeGuessing = false;
        // reG2-3D (turn 830): the rows the guess had to fall back on are the setup's now: write the whole mode, as
        // Change does, or the setup would be left a little of each.
        SetMode(preset);
    }
    return preset;
}

// reG2-3D (turn 830): a setting of the MODE table never saved takes the last mode's value; -1 for the others.
s32 PresetDefault(Id id)
{
    const PresetValue* pRow = ModeRow(id);
    if (pRow == NULL)
    {
        // reG2-3D (turn 830): not a row of the table
        return -1;
    }
    // reG2-3D (turn 830): while the mode is being guessed there is none to take: the table's RE-G2 column answers.
    const s32 preset = sModeGuessing ? kReG2 : LastPreset();
    return preset < 0 ? -1 : PresetTarget(*pRow, preset);
}

Preset CurrentPreset()
{
    // reG2-3D (turn 830): the first mode whose column the settings are
    for (s32 preset = kClassic; preset < kCustom; preset++)
    {
        if (ModeMatches(preset))
        {
            return static_cast<Preset>(preset);
        }
    }
    return kCustom;
}
#endif

// The zone name on screen is a copy of the text table's.
void RefreshZoneName()
{
    Hud_MapZone& zone = gHud_2B00->mZoneName;
    gmp_map_zone* pZone = zone.mLocalNavZone ? zone.mLocalNavZone : zone.mNavZone;
    wchar_t* pName = zone.mTimer && pZone ? pZone->get_zone_str() : NULL;
    if (pName)
    {
        wcsncpy(zone.mWstr, gText_0x14->StrToUpper(pName), 64);
        zone.mWstr[64] = 0;
    }
}

// The frontend copies its texts into its pages: set them up again, keeping the selected options.
void RefreshFrontend()
{
    const s32 numPages = sizeof(gFrontend->mMenuPagesArray) / sizeof(gFrontend->mMenuPagesArray[0]);
    u16 selected[numPages];
    for (s32 i = 0; i < numPages; i++)
    {
        selected[i] = gFrontend->mMenuPagesArray[i].mCurrentOptionIdx;
    }
    // The start menu's elements are all the port's, added by the setup: from none, as at start.
    gFrontend->mMenuPagesArray[MENUPAGE_START_MENU].mNumberOfElements = 0;
    gFrontend->SetupMenuStringsOptionsElements();
    for (s32 i = 0; i < numPages; i++)
    {
        gFrontend->mMenuPagesArray[i].mCurrentOptionIdx = selected[i];
    }
}
} // namespace

namespace
{
// The printf conversion at p ("%d", "%ls", "%02d"...), its type letters in pType; the text after it, NULL at the end.
const wchar_t* NextConversion(const wchar_t* p, char* pType)
{
    for (; *p; p++)
    {
        if (*p != '%')
        {
            continue;
        }
        if (p[1] == '%')
        {
            p++;
            continue;
        }
        p++;
        // Flags and width are part of the type, so a translation cannot widen what the English text prints.
        s32 n = 0;
        while (*p && ((*p >= '0' && *p <= '9') || *p == '-' || *p == '+' || *p == ' ' || *p == '#' || *p == '.'))
        {
            if (n < 4)
            {
                pType[n++] = static_cast<char>(*p);
            }
            else
            {
                pType[0] = '!';
            }
            p++;
        }
        const s32 flags = n;
        while (*p && n < flags + 3 && (*p == 'l' || *p == 'h'))
        {
            pType[n++] = static_cast<char>(*p++);
        }
        pType[n++] = *p ? static_cast<char>(*p++) : 0;
        pType[n] = 0;
        return p;
    }
    return NULL;
}

// The form formats the English text's arguments: its conversions are the first of the English text's, in order.
bool SameArguments(const wchar_t* pForm, size_t length, const wchar_t* pEnglish)
{
    wchar_t form[kMaxText + 1];
    length = length < kMaxText ? length : kMaxText;
    memcpy(form, pForm, length * sizeof(wchar_t));
    form[length] = 0;
    const wchar_t* p = form;
    const wchar_t* e = pEnglish;
    char a[16], b[16];
    while ((p = NextConversion(p, a)) != NULL)
    {
        e = e ? NextConversion(e, b) : NULL;
        if (!e || strcmp(a, b) != 0)
        {
            return false;
        }
    }
    return true;
}

// The port's language's text for the entry, NULL if it has none or it does not format the English text's arguments.
const wchar_t* OwnText(s32 i)
{
    const wchar_t* pText = kTranslations[i].mPortKey ? PortLanguages::OwnText(gText_0x14, kTranslations[i].mPortKey) : NULL;
    if (!pText)
    {
        return NULL;
    }
    for (const wchar_t* p = pText;;)
    {
        const wchar_t* pEnd = p;
        while (*pEnd && *pEnd != '|')
        {
            pEnd++;
        }
        if (!SameArguments(p, static_cast<size_t>(pEnd - p), kTranslations[i].mEnglish))
        {
            return NULL;
        }
        if (!*pEnd)
        {
            return pText;
        }
        p = pEnd + 1;
    }
}

void RefreshCache()
{
    if (sCacheBuilt && sCacheTable == gText_0x14 && sCacheLang == gText_0x14->mLangCode &&
        sCacheGeneration == PortLanguages::Generation())
    {
        return;
    }
    sCacheBuilt = true;
    sCacheTable = gText_0x14;
    sCacheLang = gText_0x14->mLangCode;
    sCacheGeneration = PortLanguages::Generation();
    const PortLanguages::Language* pPort = PortLanguages::Translated(gText_0x14) ? PortLanguages::Selected() : NULL;
    const char* pCode = pPort ? pPort->mCode : "";
    sPluralRule = !strcmp(pCode, "pl") ? 1 : (!strcmp(pCode, "ru") || !strcmp(pCode, "uk")) ? 2 : !strcmp(pCode, "pt_BR") ? 3 : 0;
    const s32 lang = TranslationLanguage(gText_0x14->mLangCode);
    sCacheText.clear();
    for (s32 i = 0; i < kNumTranslations; i++)
    {
        const wchar_t* pOwn = pPort ? OwnText(i) : NULL;
        const wchar_t* pText = pOwn ? pOwn : (lang >= 0 && kTranslations[i].mText[lang] ? kTranslations[i].mText[lang] : kTranslations[i].mEnglish);
        const size_t start = sCacheText.size();
        sCacheStart[i] = start;
        sCacheForms[i] = 1;
        // Upper case as the game writes its menus, but for the conversions' letters (%ls).
        bool conversion = false;
        for (const wchar_t* p = pText; *p && sCacheText.size() - start < kMaxText; p++)
        {
            wchar_t c = *p;
            if (pOwn && c == '|')
            {
                c = 0;
                sCacheForms[i]++;
            }
            else if (conversion)
            {
                conversion = !((c >= 'a' && c <= 'z' && c != 'l' && c != 'h') || c == '%');
            }
            else if (c == '%')
            {
                conversion = true;
            }
            else if (pOwn)
            {
                c = static_cast<wchar_t>(gText_0x14->ToUpper(c));
            }
            sCacheText.push_back(c);
        }
        sCacheText.push_back(0);
        if (!pOwn)
        {
            gText_0x14->RemapExtendedChars(&sCacheText[start]);
        }
    }
}

s32 FindTranslation(const wchar_t* pEnglish)
{
    for (s32 i = 0; i < kNumTranslations; i++)
    {
        if (!wcscmp(kTranslations[i].mEnglish, pEnglish))
        {
            return i;
        }
    }
    return -1;
}

// CLDR's plural category of n: one, few, many (Polish, Russian, Ukrainian), one, other (the others).
s32 PluralForm(s32 n)
{
    const s32 mod10 = (n < 0 ? -n : n) % 10, mod100 = (n < 0 ? -n : n) % 100;
    const bool few = mod10 >= 2 && mod10 <= 4 && (mod100 < 12 || mod100 > 14);
    switch (sPluralRule)
    {
        case 1:
            return n == 1 ? 0 : few ? 1 : 2;
        case 2:
            return mod10 == 1 && mod100 != 11 ? 0 : few ? 1 : 2;
        case 3:
            return n == 0 || n == 1 ? 0 : 1;
        default:
            return n == 1 ? 0 : 1;
    }
}
} // namespace

const wchar_t* Translate(const wchar_t* pEnglish)
{
    return TranslatePlural(pEnglish, -1);
}

const wchar_t* TranslatePlural(const wchar_t* pEnglish, s32 n)
{
    if (!gText_0x14)
    {
        return pEnglish;
    }
    const s32 i = FindTranslation(pEnglish);
    if (i < 0)
    {
        return pEnglish;
    }
    // English and Japanese keep the English text: e.gxt words some of these keys differently and j.gxt's text does
    // not fit the menu fonts.
    const char* pKey = kTranslations[i].mGameKey;
    if (pKey && (TranslationLanguage(gText_0x14->mLangCode) >= 0 || PortLanguages::Translated(gText_0x14)))
    {
        return gText_0x14->KeyExists(pKey) ? gText_0x14->Find(pKey) : pEnglish;
    }
    RefreshCache();
    const wchar_t* pText = &sCacheText[sCacheStart[i]];
    const s32 form = n < 0 ? 0 : PluralForm(n);
    for (s32 skip = form < sCacheForms[i] ? form : sCacheForms[i] - 1; skip > 0; skip--)
    {
        pText += wcslen(pText) + 1;
    }
    return pText;
}

void Format(wchar_t* pOut, size_t size, const wchar_t* pFormat, ...)
{
    wchar_t text[4 * kMaxText];
    va_list args;
    va_start(args, pFormat);
    vswprintf(text, pFormat, args);
    va_end(args);
    wcsncpy(pOut, text, size - 1);
    pOut[size - 1] = 0;
}

bool IsGroup(Id id)
{
    return id > kCount;
}

const wchar_t* Name(Id id)
{
    return IsGroup(id) ? kGroupNames[id - kCount - 1] : kNames[id];
}

f32 HudScale()
{
    return HudScalePercent() / 100.0f;
}

// reG2-3D: HUD STYLE as stored: CLASSIC (0), NEW (1) or HYBRID (2).
s32 HudStyle()
{
    return Clamp(Screen(kHudStyle), 0, kNumHudStyles - 1);
}

// reG2-3D: HUD STYLE: CLASSIC (0) or the GTA San Andreas style (1), with the measurement switch override.
bool HudStyleNew()
{
#if defined(GTA2_PORT_SDL)
    // A measurement switch: REG2_3D_HUDSTYLE=1 (NEW) or 0 (CLASSIC) overrides the stored option.
    static const int sEnv = []()
    {
        const char* pValue = getenv("REG2_3D_HUDSTYLE");
        if (!pValue || !*pValue)
        {
            return -1;
        }
        return atoi(pValue) != 0 || !strcmp(pValue, "new") ? 1 : 0;
    }();
    if (sEnv >= 0)
    {
        return sEnv != 0;
    }
#endif
    // reG2-3D: HYBRID (2): the original HUD in the top-down view, the new one in the 3D view.
    const s32 style = HudStyle();
    return style == 1 || (style == 2 && PortFrame3D::TppActive());
}

// reG2-3D (turn 1011): MENU STYLE: CLASSIC (0) or NEW (1, the shared shell of menu_shell.hpp); SDL only (the shell draws
// with port_DrawPicture). REG2_3D_MENUSTYLE=0/1 overrides the stored option, for tests.
bool MenuStyleNew()
{
#if defined(GTA2_PORT_SDL)
    static const int sEnv = []()
    {
        const char* pValue = getenv("REG2_3D_MENUSTYLE");
        return !pValue || !*pValue ? -1 : (atoi(pValue) != 0 ? 1 : 0);
    }();
    if (sEnv >= 0)
    {
        return sEnv != 0;
    }
    return Clamp(Screen(kMenuStyle), 0, 1) == 1;
#else
    return false;
#endif
}

// reG2-3D (docs-3d/STATUS-3D.md, turn 540): FONTS: the rebuilt outline faces (true, the default) or the game's own
// pixel text. Read every draw by the renderer (port/renderer/gbh_api.cpp FontHdMode), so the menu switches at once.
bool FontFaces()
{
    return Screen(kFontStyle) != 0;
}

s32 TouchControls()
{
    return Clamp(Screen(kTouchControls), 0, 2);
}

f32 TouchSize()
{
    return Clamp(Screen(kTouchSize), kMinTouchSize, kMaxTouchSize) / 10 * 10 / 100.0f;
}

f32 TouchOpacity()
{
    return Clamp(Screen(kTouchOpacity), kMinTouchOpacity, kMaxTouchOpacity) / 10 * 10 / 100.0f;
}

// reG2-3D (turn 1227)
bool TouchSteerButtons()
{
    return Screen(kTouchSteer) == 1;
}

f32 SafeArea()
{
    return SafeAreaPercent() / 100.0f;
}

Id Requirement(Id id)
{
#if defined(GTA2_PORT_SDL)
    // reG2-3D (turn 1011): the rays are the VULKAN renderer's, and they replace a part of MODERN LIGHTING
    if (id == kPathTracing)
    {
        return Screen(kShaders3D) != 0 ? kRenderer3D : kShaders3D;
    }
    // reG2-3D: the lights need MODERN LIGHTING (it brings the per-pixel pass the old PIXEL LIGHTING option turned on)
    if (id == kHeadlights || id == kLightEffects)
    {
        return kShaders3D;
    }
#endif
    if (id == kDayLength || id == kStartTime || id == kClock)
    {
        return kLighting;
    }
    // reG2-3D: MINIMAP SIZE and MINIMAP ZOOM need MINIMAP too (GitHub #134)
    if (id == kMinimapOnly || id == kMinimapSkin || id == kMinimapScale || id == kMinimapZoom)
    {
        return kMinimap;
    }
    // reG2-3D: the gore's blood options work on BLOOD EFFECTS, part of BLOOD = FULL
    if (id == kBigPools || id == kLongBlood || id == kFootprints)
    {
        return kBlood;
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's camera extras need the 3D view (3D VIEW in GAME); the bodies' physics too
    if (id == kRagdoll || id == kBodyPhysics || id == kCamDistance || id == kSpeedDistance || id == kLookAhead)
    {
        return kView3D;
    }
    // reG2-3D (turn 806): the 3D view's aim assist settings need the 3D view; its range and lead need the assist itself
    if (id == kAimAssist || id == kAimView || id == kShot3D)
    {
        return kView3D;
    }
    // reG2-3D (turn 831): BULLET MAGNET needs the assist's lock (it steers the shots onto the locked body)
    if (id == kAimAssistRange || id == kAimLead || id == kBulletMagnet)
    {
        return kAimAssist;
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL's tuning style needs the dial itself
    if (id == kRadioStyle)
    {
        return kRadioDial;
    }
    // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM needs the CLASSIC controls (see Enabled)
    return id == kAimCamera || id == kStrafeAnimation || id == kCrosshair || id == kMouseAim ? kControls : kCount;
}

bool Enabled(Id id)
{
    // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM is the CLASSIC controls' pointer heading: with TWIN STICK
    // the mouse already aims on foot, and HYBRID turns it on with the keyboard and mouse (twin_stick.cpp).
    if (id == kMouseAim)
    {
        return ControlsMode() == kControlsClassic;
    }
    const Id requirement = Requirement(id);
    if (requirement == kCount)
    {
        return true;
    }
    // reG2-3D: the merged BLOOD option's dependent rows need BLOOD = FULL (with BLOOD EFFECTS)
    if (requirement == kBlood)
    {
        return BloodLevel() == 2;
    }
    return requirement == kLighting ? DayNightCycle() : Screen(requirement) != 0;
}

bool DayNightCycle()
{
    return Clamp(Screen(kLighting), 0, kNumLightings - 1) == 2;
}

s32 DayLength()
{
    return Clamp(Screen(kDayLength), kMinDayLength, kMaxDayLength);
}

s32 StartTime()
{
    return Clamp(Screen(kStartTime), 0, 23);
}

bool Clock()
{
    return DayNightCycle() && Screen(kClock) != 0;
}

// reG2-3D (turn 741): the CONTROLS value as stored: 0 CLASSIC, 1 TWIN STICK, 2 HYBRID.
s32 ControlsMode()
{
#if defined(GTA2_PORT_SDL)
    if (sTwinStick < 0)
    {
        // reG2-3D (turn 741): an older file's 0/1 stays CLASSIC/TWIN STICK, 2 is HYBRID.
        sTwinStick = Clamp(Screen(kControls), kControlsClassic, kControlsHybrid);
    }
    return sTwinStick;
#else
    return kControlsClassic;
#endif
}
void CameraOptions(s32* pZoom, s32* pCarZoom, s32* pCarCamera)
{
    *pZoom = Zoom();
    *pCarZoom = CarZoom();
    *pCarCamera = CarCamera();
}

bool TwinStick()
{
#if defined(GTA2_PORT_SDL)
    return ControlsMode() == kControlsTwinStick;
#else
    return false;
#endif
}
// reG2-3D (turn 741): HYBRID controls (keyboard and mouse: MOUSE AIM; gamepad: TWIN STICK).
bool Hybrid()
{
#if defined(GTA2_PORT_SDL)
    return ControlsMode() == kControlsHybrid;
#else
    return false;
#endif
}
bool AimCamera()
{
    return ControlsMode() != kControlsClassic && Screen(kAimCamera) != 0;
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's CHASE CAMERA option
}
bool FollowCamera()
{
    return Screen(kFollowCamera) != 0;
}
bool StrafeAnimation()
{
    // reG2-3D (turn 741): HYBRID keeps the strafe legs too.
    return ControlsMode() != kControlsClassic && Screen(kStrafeAnimation) != 0;
}
// reG2-3D: VEHICLE HANDLING (port/src/driving.cpp)
bool ModernHandling()
{
    return Screen(kHandling) == 1;
}
bool Crosshair()
{
    return Screen(kCrosshair) != 0;
}

// reG2-3D (turn 779): RETICLE: 0 the classic ring, 1 the GTA III-style crosshair.
bool ReticleGta3()
{
    return Screen(kReticle) != 0;
}

// reG2-3D (turn 806): AIM ASSIST, its RANGE (0 CLOSE, 1 NORMAL, 2 FAR), AIM LEAD, AIM VIEW and 3D SHOTS.
bool AimAssist()
{
    return Screen(kAimAssist) != 0;
}

s32 AimAssistRange()
{
    return Clamp(Screen(kAimAssistRange), 0, 2);
}

bool AimLead()
{
    return Screen(kAimLead) != 0;
}

bool AimView()
{
    return Screen(kAimView) != 0;
}

bool Shot3D()
{
    return Screen(kShot3D) != 0;
}

// reG2-3D (turn 831): the aim assist's BULLET MAGNET (port/src/shot3d.cpp): a shot at a locked body steers onto it
bool BulletMagnet()
{
    return Screen(kBulletMagnet) != 0;
}

bool AimedShots()
{
    return Screen(kAimedShots) != 0;
}

bool ConfirmDisplayMode(Id id)
{
#if defined(GTA2_PORT_SDL)
    if (id == kDisplayMode && port_FullscreenTrialSeconds() > 0)
    {
        port_KeepFullscreenMode();
        return true;
    }
#endif
    return false;
}

// reG2-3D (turn 993): SEUKO MOD (port/src/modmenu.cpp): the mod menu in game, and its native cheats' master switch
bool SeukoMod()
{
    return Screen(kSeukoMod) != 0;
}

bool SeukoCheats()
{
    return Screen(kSeukoCheats) != 0;
}

bool BloodOption()
{
    return BloodLevel() != 0;
}

bool ExplodingScoresOption()
{
    return Screen(kExplodingScores) == 1;
}
// reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM (HYBRID uses it whenever the keyboard and mouse are the device)
bool MouseAim()
{
    return Hybrid() || Screen(kMouseAim) != 0;
}
bool Vibration()
{
    return Screen(kVibration) != 0;
}

// reG2-3D (turn 848): DUALSENSE: the adaptive trigger effects (haptics.cpp)
bool DualSense()
{
    return Screen(kDualSense) != 0;
}

bool UpdateCheck()
{
    return Screen(kUpdateCheck) != 0;
}

bool ShowFps()
{
    return Screen(kShowFps) != 0;
}

bool Autosave()
{
    return Screen(kSaving) == kSaveAuto;
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE ANYWHERE
bool SaveAnywhere()
{
    return Screen(kSaving) != kSaveChurch; // turn 1225: with AUTOSAVE too
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and JUMP ASSIST
bool Sprint()
{
    return Screen(kSprint) != 0;
}

bool JumpAssist()
{
    return Screen(kJumpAssist) != 0;
}
// reG2-3D (turn 1050): ANALOGUE WALK
bool AnalogWalk()
{
    return Screen(kAnalogWalk) != 0;
}
// reG2-3D (turn 1065): CHARACTER MODEL
bool HeroJacket()
{
    return Screen(kOutfit) == 1;
}
// reG2-3D: INVERT Y and PEDALS
bool InvertY()
{
    return Screen(kInvertY) != 0;
}
bool FacePedals()
{
    return Screen(kPedals) != 0;
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE
bool KeepBodies()
{
    return Screen(kKeepBodies) != 0;
}

// reG2-3D (turn 1108): the bodies' physics (port/3D/frame3d.cpp)
bool Ragdoll()
{
    return Screen(kRagdoll) != 0;
}

bool BodyPhysics()
{
    return Screen(kBodyPhysics) != 0;
}

s32 BigPools()
{
    return Clamp(Screen(kBigPools), 0, 100);
}

bool LongerBlood()
{
    return Screen(kLongBlood) != 0;
}

s32 Footprints()
{
    return Clamp(Screen(kFootprints), 0, 3);
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's camera extras
s32 CameraDistance()
{
    return Clamp(Screen(kCamDistance), 60, 200);
}

bool SpeedDistance()
{
    return Screen(kSpeedDistance) != 0;
}

bool LookAhead()
{
    return Screen(kLookAhead) != 0;
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER
bool Weather()
{
    return Screen(kWeather) != 0;
}

// In the order of the simulation's stages (weather.cpp).
const wchar_t* const kWeatherKinds[] = {L"CLEAR SKY", L"PARTLY CLOUDY", L"OVERCAST", L"DRIZZLE", L"LIGHT RAIN", L"RAIN", L"THUNDERSTORM"};
const s32 kNumWeatherKinds = sizeof(kWeatherKinds) / sizeof(kWeatherKinds[0]);

s32 WeatherKind()
{
    const s32 kind = Screen(kWeatherKind);
    return kind == 7 ? 2 : Clamp(kind, 0, kNumWeatherKinds - 1); // 7 was FOG in turn 1156: a grey sky
}

s32 WeatherFog()
{
    return Clamp(Screen(kWeatherFog), 0, 100);
}

bool Listed(Id id)
{
    return (id != kWeatherKind && id != kWeatherFog) || !Weather();
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS
bool ScorchMarks()
{
    return Screen(kScorchMarks) != 0;
}

s32 Debris()
{
    return Clamp(Screen(kDebris), 0, 2);
}

s32 BlastCloud()
{
    return Clamp(Screen(kBlastCloud), 0, 4);
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL
bool WeaponWheel()
{
    return Screen(kWeaponWheel) != 0;
}

bool WheelSlow()
{
    return Screen(kWheelSlow) != 0;
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL (compat/src/pad.cpp)
static s32 IndexIn(const s32* pValues, s32 count, s32 value)
{
    s32 best = 0;
    for (s32 i = 0; i < count; i++)
    {
        if (pValues[i] == value)
        {
            return i;
        }
        if (abs(pValues[i] - value) < abs(pValues[best] - value))
        {
            best = i;
        }
    }
    return best; // a stored value off the list: the step nearest to it
}

s32 AnalogFeel()
{
    const s32 dead = SteerDead();
    const s32 curve = SteerCurve();
    for (s32 i = 0; i < 4; i++)
    {
        if (dead == kFeelDead[i] && curve == kFeelCurve[i])
        {
            return i;
        }
    }
    return 4; // CUSTOM
}

s32 SteerDead()
{
    return kSteerDeads[IndexIn(kSteerDeads, kNumSteerDeads, Screen(kSteerDead))];
}

s32 SteerCurve()
{
    return kSteerCurves[IndexIn(kSteerCurves, kNumSteerCurves, Screen(kSteerCurve))];
}

s32 PedalCurve()
{
    return kPedalCurves[IndexIn(kPedalCurves, kNumPedalCurves, Screen(kPedalCurve))];
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH (port/src/punch.cpp)
s32 VrTurn()
{
    return Clamp(Screen(kVrTurn), 0, 2);
}

s32 VrReload()
{
    return Clamp(Screen(kVrReload), 0, 2);
}

s32 VrComfort()
{
    return Clamp(Screen(kVrComfort), 0, 2);
}

s32 VrHeight()
{
    return Clamp(Screen(kVrHeight), -40, 60);
}

s32 VrTurnSpeed()
{
    return Clamp(Screen(kVrTurnSpeed), 1, 3);
}

bool VrMoveHand()
{
    return Screen(kVrMoveHand) != 0;
}

bool VrStickRight()
{
    return Screen(kVrSticks) != 0;
}

bool VrRoomWalk()
{
    return Screen(kVrRoomWalk) != 0;
}

s32 VrCarry()
{
    return Clamp(Screen(kVrCarry), 0, 1);
}

s32 VrHolster()
{
    return Clamp(Screen(kVrHolster), 0, 1);
}

bool VrGripHold()
{
    return Screen(kVrGrip) != 0;
}

bool VrCollision()
{
    return Screen(kVrCollision) != 0;
}

bool VrBlows()
{
    return Screen(kVrBlows) != 0;
}

s32 VrSteer()
{
    return Clamp(Screen(kVrSteer), 0, 1);
}

s32 VrWheelTurn()
{
    return Clamp(Screen(kVrWheelTurn), 90, 270);
}

s32 VrWheelDead()
{
    return Clamp(Screen(kVrWheelDead), 0, 20);
}

s32 VrRumble()
{
    return Clamp(Screen(kVrRumble), 0, 150);
}

s32 VrHudSize()
{
    return Clamp(Screen(kVrHudSize), 60, 140);
}

bool TopDownModels()
{
    return Screen(kTopDownLook) != 0;
}

s32 VrView()
{
    return Clamp(Screen(kVrView), 0, 2);
}

void SetVrView(s32 view)
{
    gRegistry.Set_Screen_Setting(ScreenName(kVrView), Clamp(view, 0, 2));
}

bool VrMessagesAhead()
{
    return Screen(kVrMessages) != 0;
}

s32 VrLookedAt()
{
    return Clamp(Screen(kVrLookedAt), 0, 2);
}

s32 VrHudAway()
{
    return Clamp(Screen(kVrHudAway), 10, 30);
}

bool Punch()
{
    return Screen(kPunch) != 0;
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PAD PICTURE: 0 AUTO, 1 XBOX, 2 PLAYSTATION, 3 NINTENDO
s32 PadPicture()
{
    return Clamp(Screen(kPadPicture), 0, 3);
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL and MIXTAPE (port/src/radio_dial.cpp, port/src/mixtape.cpp)
bool RadioDial()
{
    return Screen(kRadioDial) != 0;
}

s32 RadioStyle()
{
    return Clamp(Screen(kRadioStyle), 0, 1);
}

bool RadioRemember()
{
    return Screen(kRadioRemember) != 0;
}

bool RadioOff()
{
    return Screen(kRadioOff) != 0;
}

s32 MixtapeSource()
{
    return Screen(kMixtapeSource);
}

s32 MixtapeOrder()
{
    return Clamp(Screen(kMixtapeOrder), 0, 1);
}

bool Minimap()
{
    return Screen(kMinimap) != 0;
}

bool MinimapOnly()
{
    return Screen(kMinimapOnly) != 0;
}

s32 MinimapSkin()
{
    return Clamp(Screen(kMinimapSkin), 0, kNumMinimapSkins - 1);
}

// reG2-3D: MINIMAP SIZE and MINIMAP ZOOM in percent (GitHub #134)
s32 MinimapScalePercent()
{
    return Clamp(Screen(kMinimapScale), kMinMinimapPercent, kMaxMinimapScale) / 10 * 10;
}

s32 MinimapZoomPercent()
{
    return Clamp(Screen(kMinimapZoom), kMinMinimapZoom, kMaxMinimapZoom) / 10 * 10;
}

bool Speedometer()
{
    return Screen(kSpeedometer) != 0;
}

bool DamageFlash()
{
    return Screen(kDamageFeedback) != 0;
}

bool Retry()
{
    return Screen(kRetry) != 0;
}

bool KfRespawn()
{
    return Screen(kKfRespawn) != 0;
}

bool InfiniteLives()
{
    return Screen(kInfiniteLives) != 0;
}

void ApplyInfiniteLives(bool demo)
{
    gDo_infinite_lives = (InfiniteLives() && !demo) || gRegistry.Debug_Setting_Exists("do_infinite_lives");
}

static bool RenderScaleHasAuto(); // reG2-3D: RENDER SCALE, below
const wchar_t* Help(Id id)
{
    switch (id)
    {
        case kSaving:
            if (Autosave())
            {
                return L"AFTER EACH JOB OR FRENZY; SAVE GAME IN THE PAUSE MENU AT ANY TIME";
            }
            if (!SaveAnywhere())
            {
                return L"SAVE AT THE CHURCH, AS IN THE ORIGINAL";
            }
            return L"SAVE THE GAME AT ANY TIME FROM THE PAUSE MENU, INTO ONE OF TEN SLOTS";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and JUMP ASSIST
        case kSprint:
            return L"HOLD SPRINT TO RUN FASTER UNTIL THE STAMINA BAR RUNS OUT";
        case kJumpAssist:
            return L"EVERY JUMP GOES A LITTLE FURTHER";
        // reG2-3D (turn 1050): ANALOGUE WALK
        case kAnalogWalk:
            return L"THE LEFT STICK SETS THE PACE ON FOOT: A LITTLE WALKS, ALL THE WAY RUNS";
        // reG2-3D (turn 1065): CHARACTER MODEL
        case kOutfit:
            return L"YOU IN THE 3D VIEW: CLASSIC IN A VEST, NEW IN A JACKET";
        // reG2-3D: INVERT Y and PEDALS
        case kInvertY:
            return Screen(id) ? L"IN THE 3D VIEW THE RIGHT STICK PUSHED UP LOOKS DOWN"
                              : L"IN THE 3D VIEW THE RIGHT STICK PUSHED UP LOOKS UP";
        case kPedals:
            return Screen(id) ? L"IN A CAR: THE BOTTOM BUTTON IS THE GAS, THE LEFT ONE THE BRAKE; THE TRIGGERS DO WHAT THOSE DID"
                              : L"IN A CAR: THE RIGHT TRIGGER IS THE GAS, THE LEFT ONE THE BRAKE";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER
        case kWeather:
            return Weather() ? L"THE WEATHER RUNS BY ITSELF: SUN, CLOUDS, RAIN, THUNDERSTORMS AND FOG CHANGE SMOOTHLY THROUGH THE DAY"
                             : L"THE WEATHER STAYS AS IT IS SET BELOW";
        case kWeatherKind:
            return L"THIS WEATHER HOLDS DAY AND NIGHT, UNTIL IT IS CHANGED HERE";
        case kWeatherFog:
            return L"HOW MUCH FOG LIES IN THE STREETS, IN ANY WEATHER";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL
        case kWeaponWheel:
            return L"HOLD THE WEAPON WHEEL KEY TO PICK A WEAPON FROM A RING OF ALL YOU CARRY";
        case kWheelSlow:
            return L"TIME RUNS AT A QUARTER OF THE SPEED WHILE THE WHEEL IS UP, IN SINGLE PLAYER";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS
        case kScorchMarks:
            return L"A BURNT PATCH ON THE GROUND WHERE SOMETHING BLEW UP, FOR A MINUTE";
        case kDebris:
        {
            static const wchar_t* const kHelp[] = {L"NO PIECES FLY OFF A WRECK", L"A FEW PIECES OF THE CAR FLY OFF WHEN IT BLOWS UP",
                                                   L"MANY PIECES FLY OFF, IN THE CAR'S OWN PAINT"};
            return kHelp[Debris()];
        }
        case kBlastCloud:
        {
            static const wchar_t* const kHelp[] = {L"NO CLOUD OVER A BLAST",
                                                   L"A COLUMN OF DARK BILLOWS RISING FROM THE BLAST",
                                                   L"A MUSHROOM: A STEM, A CAP AND A RING OF DUST",
                                                   L"A ROUND PLUME GROWING FROM THE CENTRE",
                                                   L"ONE OF THE THREE, NEW FOR EVERY BLAST"};
            return kHelp[BlastCloud()];
        }
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's camera extras
        case kCamDistance:
            return L"THE 3D VIEW'S DISTANCE FROM THE CHARACTER, IN PERCENT";
        case kSpeedDistance:
            return L"IN A CAR THE 3D VIEW PULLS BACK AS THE CAR GOES FASTER";
        case kLookAhead:
            return L"IN A CAR THE 3D VIEW LOOKS AHEAD OF THE CAR AS IT GOES FASTER";
        // reG2-3D: the merged BLOOD option
        case kBlood:
        {
            static const wchar_t* const kHelp[] = {L"NO BLOOD", L"THE ORIGINAL'S POOLS OF BLOOD UNDER THE DEAD",
                                                   L"ON CARS, TYRES, FEET AND SHOTS TOO: BLOOD TRAILS, FOOTPRINTS AND STAINS"};
            return kHelp[BloodLevel()];
        }
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE
        case kKeepBodies:
            return L"THE DEAD STAY WHILE YOU ARE NEAR, FORTY AT MOST";
        case kBigPools:
            return L"THE SHARE OF POOLS OF BLOOD DRAWN BIGGER";
        case kLongBlood:
            return L"POOLS OF BLOOD LAST TWICE AS LONG AND DRY TO A STAIN";
        case kFootprints:
            return L"WHO LEAVES BLOODY FOOTPRINTS THROUGH A POOL";
        // reG2-3D (turn 1108)
        case kRagdoll:
            return L"THE FALLEN DROP BY THEIR OWN WEIGHT. OFF: THE SAME FALL EVERY TIME";
        case kBodyPhysics:
            return L"BODIES LEAN INTO STARTS, STOPS AND TURNS";
        case kRetry:
            return L"RETRY A FAILED JOB OR FRENZY FROM THE PAUSE MENU";
        case kExplodingScores:
            return L"POINTS BURST OUT WHERE THEY ARE SCORED";
        case k3dSound:
            return L"SOUNDS PLACED AROUND YOU, WITH THE ECHO OF THE PLACE";
        case kLighting:
        {
            static const wchar_t* const kHelp[] = {L"BROAD DAYLIGHT, WITHOUT LIGHTS", L"THE ORIGINAL'S EVENING LIGHT, STREET LIGHTS ON",
                                                   L"DAY, DUSK, NIGHT AND DAWN GO BY AS YOU PLAY"};
            return kHelp[Clamp(Screen(id), 0, kNumLightings - 1)];
        }
        case kDayLength:
            return L"REAL MINUTES FOR A WHOLE DAY AND NIGHT";
        case kStartTime:
            return L"THE HOUR A LEVEL STARTS AT";
        case kFrameLimit:
            if (PhoneRules() && MaxFps() == 0) // reG2-3D
            {
                return L"A FRAME FOR EVERY REFRESH OF THE SCREEN: THE SMOOTHEST, BUT THE DEVICE GETS WARMER";
            }
            return MaxFps() == 30 ? L"THE ORIGINAL'S PACE: A FRAME FOR EACH GAME STEP"
                                  : L"FRAMES BETWEEN THE GAME'S 30 STEPS A SECOND, INTERPOLATED";
        case kSafeArea:
            return L"THE HUD'S DISTANCE FROM THE SCREEN'S EDGES, IN PERCENT";
        case kTouchControls:
            return TouchControls() == 0 ? L"SHOWN WHILE YOU PLAY BY TOUCH, HIDDEN WHILE A GAMEPAD OR KEYBOARD IS USED" : NULL;
        case kTouchSize:
            return L"THE TOUCH CONTROLS' SIZE, IN PERCENT";
        case kTouchOpacity:
            return L"HOW SOLID THE TOUCH CONTROLS ARE DRAWN, IN PERCENT";
        case kTouchSteer: // reG2-3D (turn 1227)
            return TouchSteerButtons() ? L"TWO LARGE BUTTONS, LEFT AND RIGHT; YOUR THUMB CAN SLIDE FROM ONE TO THE OTHER"
                                       : L"SLIDE YOUR THUMB LEFT OR RIGHT: THE FURTHER, THE SHARPER THE TURN";
        // reG2-3D (turn 741): the HYBRID help line.
        case kControls:
            return TwinStick() ? L"ON FOOT: WALK, AND AIM WITH THE MOUSE OR RIGHT STICK"
                               : (Hybrid() ? L"KEYBOARD AND MOUSE: MOUSE AIM. GAMEPAD: TWIN STICK"
                                           : L"ON FOOT: THE ORIGINAL'S TANK CONTROLS");
        // reG2-3D (turn 741): SHIFT or LT now, R3 is the CAMERA VIEW binding.
        case kAimCamera:
            return Screen(id) ? L"THE VIEW LEADS TOWARD THE AIM. SHIFT OR LT LOOKS FURTHER"
                              : L"THE VIEW STAYS ON THE PLAYER";
        case kStrafeAnimation:
            return Screen(id) ? L"EXPERIMENTAL: THE LEGS FOLLOW YOUR MOVE, NOT YOUR AIM"
                              : L"THE ORIGINAL'S RUN, THE LEGS FACING THE AIM";
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's CHASE CAMERA option
        case kFollowCamera:
            return L"THE 3D CAMERA TURNS WITH THE VEHICLE";
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's SHADERS, 3D VIEW and RENDERER options
        case kShaders3D:
            return PortOptions3D::ShaderHelp();
        case kView3D:
            return PortOptions3D::View3DHelp();
        case kRenderer3D:
            return PortOptions3D::RendererHelp();
        case kPathTracing:
            return PortOptions3D::PathTracingHelp();
        case kCrosshair:
            return Screen(id) ? L"A RING SHOWS WHERE YOU AIM" : L"NO RING: THE PLAYER FACES WHERE YOU AIM";
        // reG2-3D (turn 779): the reticle's own look
        case kReticle:
            return ReticleGta3() ? L"THE GTA III CROSSHAIR"
                                 : L"THE CLASSIC RING WITH A DOT IN THE MIDDLE";
        // reG2-3D (turn 806): the 3D view's aiming
        case kAimAssist:
            return L"ON THE PAD IN THE 3D VIEW: THE CROSSHAIR TAKES A BODY NEAR IT, AN AGGRESSOR FIRST";
        case kAimAssistRange:
        {
            static const wchar_t* const kHelp[] = {L"HOW FAR THE AIM ASSIST LOCKS: CLOSE IN ONLY",
                                                   L"HOW FAR THE AIM ASSIST LOCKS: A FEW CARS AHEAD",
                                                   L"HOW FAR THE AIM ASSIST LOCKS: ACROSS THE STREET"};
            return kHelp[AimAssistRange()];
        }
        case kAimLead:
            return Screen(id) ? L"THE SHOT GOES WHERE A RUNNING BODY WILL BE WHEN IT GETS THERE"
                              : L"THE SHOT GOES WHERE THE BODY IS";
        case kAimView:
            return Screen(id) ? L"WHILE AIMING THE VIEW COMES IN OVER THE RIGHT SHOULDER"
                              : L"THE CAMERA STAYS BEHIND THE CHARACTER WHILE AIMING";
        case kShot3D:
            return Screen(id) ? L"YOUR SHOTS CLIMB AND DROP WITH THE AIM, ONTO A ROOF, A RAMP OR A BRIDGE"
                              : L"YOUR SHOTS FLY ON YOUR OWN LEVEL";
        // reG2-3D (turn 831): the aim assist's BULLET MAGNET
        case kBulletMagnet:
            return Screen(id) ? L"YOUR SHOTS FOLLOW THE LOCKED BODY THROUGH THE AIR AND REACH IT, EVEN WHEN IT TURNS"
                              : L"YOUR SHOTS FLY STRAIGHT FROM THE GUN";
        case kAimedShots:
            return Screen(id) ? L"YOUR SHOTS AND FLAMES GO WHERE YOU AIM, HOWEVER YOU WALK OR TURN"
                              : L"THE ORIGINAL'S: YOUR WALK CARRIES SHOTS TO THE SIDE, FLAMES TURN WITH YOU";
        // reG2-3D (turn 993): SEUKO MOD and its native cheats' master switch
        case kSeukoMod:
            return Screen(id) ? L"THE SEUKO MOD MENU IN GAME: F11 OPENS IT (PLAYER, VEHICLES, WEAPONS, CHEATS)"
                              : L"THE MOD MENU IS OFF: F11 DOES NOTHING";
        case kSeukoCheats:
            return Screen(id) ? L"THE MOD MENU'S NATIVE CHEATS (99 LIVES, INVINCIBILITY, WEAPONS, UNLOCK LEVELS...)"
                              : L"ALL CHEAT FLAGS ARE OFF AND THE MOD MENU CANNOT SET THEM";
        // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM, its help and the why of its needing CLASSIC controls
        case kMouseAim:
            return Hybrid() ? L"HYBRID USES MOUSE AIM WITH THE KEYBOARD AND MOUSE"
                            : (TwinStick() ? L"TWIN STICK ALREADY AIMS WITH THE MOUSE"
                                           : (Screen(id) ? L"ON FOOT: THE PLAYER FACES THE MOUSE POINTER; THE TURN KEYS STILL TURN HIM"
                                                         : L"ON FOOT: ONLY THE TURN KEYS TURN THE PLAYER"));
        case kVibration:
            return L"THE PAD SHAKES WHEN YOU ARE HIT, IN EXPLOSIONS AND IN CRASHES";
        // reG2-3D (turn 848): DUALSENSE, the adaptive trigger effects of a DualSense pad
        case kDualSense:
            return Screen(id) ? L"ON A DUALSENSE PAD: TRIGGER RESISTANCE AND KICKBACK BY CAR AND SPEED, AND ON ROUGH GROUND"
                              : L"NO ADAPTIVE TRIGGER EFFECTS: THE TRIGGERS WORK AS PLAIN BUTTONS";
        case kHeadlights:
            return L"HEADLIGHT BEAMS AND BRAKE LIGHTS ON CARS AFTER DARK";
        case kLightEffects:
            return L"LIGHT FROM FIRES, EXPLOSIONS AND GUNFIRE";
        case kAmbientOcclusion:
            return L"SOFT SHADE IN CORNERS AND AT THE FOOT OF WALLS";
        case kParticleEffects:
            return L"FIRE, SMOKE, WATER AND BLOOD AS PARTICLES IN THE 3D VIEW. OFF: THE GAME'S SPRITES, AS FROM ABOVE";
        case kFireEffects:
            return L"HEAT HAZE, SMOKE AND EMBERS AROUND FIRES";
        case kGunEffects:
            return L"SPENT CASINGS, AND SMOKE FROM A GUN AFTER A LONG BURST";
        case kBloodEffects:
            return L"CARS KEEP THE BLOOD OF THE PEDS THEY RUN OVER, AND TYRES, FEET AND SHOTS STAIN THE GROUND";
        case kMinimap:
            return L"A MAP OF THE STREETS AROUND YOU, WITH JOBS AND TARGETS";
        case kMinimapOnly:
            return Screen(id) ? L"THE GAME'S ARROWS HIDDEN: PHONES AND TARGETS ON THE MINIMAP ONLY"
                              : L"THE GAME'S ARROWS AS ALWAYS, WITH THE MINIMAP";
        case kMinimapSkin:
            return MinimapSkin() ? L"A PLAIN ROUND RADAR, AS IN GTA3" : L"A POLICE SCANNER IN THE STYLE OF THE HUD";
        // reG2-3D: GitHub #134, #218, #161
        case kMinimapScale:
            return L"THE MINIMAP'S OWN SIZE, APART FROM HUD SCALE";
        case kMinimapZoom:
            return L"HOW MUCH MORE OF THE MAP THE MINIMAP SHOWS: HIGHER IS FURTHER OUT";
        case kSpeedometer:
            return L"THE SPEED OF YOUR VEHICLE IN KM/H, ABOVE THE NAMES AT THE BOTTOM RIGHT";
        case kDamageFeedback:
            return L"A RED PULSE AT THE SCREEN'S EDGES WHEN YOU ARE HIT";
        // reG2-3D (turn 1047): QUALITY
        case kDeviceQuality:
            return PortDeviceTier::Setting() == 0
                       ? L"THE GAME MEASURES THIS DEVICE AND PICKS THE 3D VIEW'S QUALITY. A CHANGE APPLIES AFTER A RESTART"
                       : L"PICTURE SIZE, LIGHTS, SHADOWS AND DRAW DISTANCE OF THE 3D VIEW. A CHANGE APPLIES AFTER A RESTART";
        // reG2-3D: RENDER SCALE
        case kRenderScale:
            return RenderScaleHasAuto() && !RenderScalePercent()
                       ? L"THE 3D PICTURE GETS SMALLER WHEN THE DEVICE IS SLOW. THE HUD AND THE MENUS STAY SHARP"
                       : L"THE 3D PICTURE'S SIZE: SMALLER IS FASTER, COOLER AND SOFTER. THE HUD AND THE MENUS STAY SHARP";
        // reG2-3D: HUD STYLE
        case kHudStyle:
            return HudStyle() == 2   ? L"THE ORIGINAL GTA2 HUD IN THE TOP-DOWN VIEW, THE NEW HUD IN THE 3D VIEW"
                   : HudStyle() == 1 ? L"GTA SAN ANDREAS STYLE: WEAPON BOX WITH AMMO, CLOCK, ARMOR AND HEALTH BARS AND GREEN CASH AT THE TOP RIGHT"
                                     : L"THE ORIGINAL GTA2 HUD";
        // reG2-3D (turn 1011): MENU STYLE
        case kMenuStyle:
            return MenuStyleNew() ? L"ONE LAYOUT FOR EVERY MENU: TABS ON TOP, THE OPTIONS' CATEGORIES ON THE LEFT"
                                  : L"THE MENUS AS THEY WERE BEFORE THE NEW LAYOUT";
        // reG2-3D (docs-3d/STATUS-3D.md, turn 540): FONTS
        case kFontStyle:
            return FontFaces() ? L"ALL TEXT FROM THE GAME'S FONTS REBUILT AS SMOOTH OUTLINES, SHARP AT ANY SCREEN SIZE"
                               : L"THE ORIGINAL PIXEL TEXT";
        case kCarZoom:
            return L"IN A CAR, CAMERA ZOOM PLUS THESE STEPS: BELOW 0 SEES FURTHER";
        case kCarCamera:
        {
            static const wchar_t* const kHelp[] = {L"THE VIEW LOOKS AHEAD OF THE CAR AND RISES WITH SPEED",
                                                   L"THE CAR STAYS AT THE CENTRE, THE VIEW RISES WITH SPEED",
                                                   L"THE CAR STAYS AT THE CENTRE, THE VIEW AT ONE HEIGHT"};
            return kHelp[CarCamera()];
        }
#if defined(GTA2_PORT_SDL)
        case kPreset:
        {
            // reG2-3D (turn 828): MODE: CLASSIC (the original game, its controls and HUD, no shaders, no weather), RE-G2
            // (the port's own defaults) or MODERN (everything the port adds, at its most), else CUSTOM (your own mix)
            static const wchar_t* const kHelp[] = {L"THE ORIGINAL GAME: CLASSIC CONTROLS AND HUD, NO SHADERS, NO WEATHER, NO EXTRAS",
                                                   L"THE PORT'S OWN DEFAULTS: NEW HUD, DAY-NIGHT CYCLE, HYBRID CONTROLS, THE 3D VIEW'S AIM ASSIST AND 3D SHOTS",
                                                   L"EVERYTHING ON AND AT ITS MOST: THE BRIGHTEST LIGHTS, ANTI-ALIASING, FULL BLOOD AND GORE, WEATHER, FAR AIM ASSIST",
                                                   L"YOUR OWN MIX OF THE OPTIONS"};
            return kHelp[CurrentPreset()];
        }
        case kPerPixelLighting:
            return L"LIGHTS WORKED OUT FOR EACH PIXEL, NOT AT TILE CORNERS";
        case kBloom:
            // reG2-3D: under Vulkan the option is the indirect light of post.frag.glsl
            return PortOptions3D::VulkanRenderer() ? L"IN THE 3D VIEW BRIGHT SURFACES LIGHT WHAT IS BESIDE THEM"
                                                   : L"A GLOW AROUND FIRES, EXPLOSIONS AND LIGHTS";
        case kTrueColour:
            return L"FULL COLOURS INSTEAD OF THE ORIGINAL'S 16-BIT TEXTURES";
        case kDisplayMode:
            // reG2-3D (upstream issue #284): a new mode goes back by itself unless kept
            if (const int seconds = port_FullscreenTrialSeconds())
            {
                static wchar_t sKeep[96];
                Format(sKeep, GTA2_COUNTOF(sKeep), Translate(L"KEEP THIS MODE? PRESS ENTER OR A, OR THE LAST ONE COMES BACK IN %d"), seconds);
                return sKeep;
            }
            return port_FullscreenModeIndex() ? L"FULL SCREEN IN THIS RESOLUTION AND REFRESH RATE"
                                              : L"FULL SCREEN AT THE DESKTOP'S RESOLUTION";
#endif
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL and MIXTAPE
        case kRadioDial:
            return L"HOLD NEXT STATION IN A CAR TO TUNE THE RADIO: THE RIGHT STICK TURNS THE KNOB";
        case kRadioStyle:
            return L"KNOB: A DIAL WITH A NEEDLE; LIST: THE STATIONS ONE UNDER ANOTHER";
        case kRadioRemember:
            return L"GETTING INTO A CAR TUNES THE STATION YOU HEARD LAST, MIXTAPE TOO";
        case kRadioOff:
            return L"TURNED PAST THE LAST STATION THE RADIO GOES SILENT, BEFORE THE FIRST ONE BACK AGAIN";
        case kMixtapeSource:
            return L"WHICH FOLDERS IN MEDIA PLAY: EVERY ALBUM OR ONE OF THEM";
        case kMixtapeOrder:
            return L"THE TRACKS IN FOLDER ORDER OR SHUFFLED";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL
        case kAnalogFeel:
            return L"ANALOGUE PRESET FOR THE STICK AND THE TRIGGERS: ORIGINAL, SMOOTH, SNAPPY OR HEAVY";
        case kSteerDead:
            return L"HOW FAR THE STICK MUST MOVE BEFORE THE CAR STEERS";
        case kSteerCurve:
            return L"A HIGHER CURVE STEERS GENTLER WITH A SMALL PUSH AND STILL FULL AT THE END";
        case kPedalCurve:
            return L"A HIGHER CURVE GIVES LESS GAS FROM A SMALL PUSH OF THE TRIGGER";
        // reG2-3D: VEHICLE HANDLING
        case kHandling:
            return ModernHandling() ? L"TYRES WITH REAL GRIP, SMOOTH STEERING AND HANDBRAKE DRIFTS. TRAFFIC DRIVES AS BEFORE"
                                    : L"THE ORIGINAL GTA2 HANDLING";
        // reG2-3D (PLAN-VR)
        case kVrTurn:
            return L"HOW THE RIGHT STICK TURNS YOU ON FOOT: IN STEPS OR SMOOTHLY";
        case kVrReload:
            return VrReload() == 0 ? L"B DROPS THE MAGAZINE. TAKE A NEW ONE AT YOUR LEFT HIP AND BRING IT TO THE GUN"
                                   : (VrReload() == 1 ? L"B CHANGES THE MAGAZINE IN ABOUT A SECOND"
                                                      : L"NO RELOADING, AS IN THE ORIGINAL");
        case kVrComfort:
            return L"THE PICTURE'S EDGE DARKENS WHILE YOU TURN, SPRINT OR CLIMB INTO A CAR";
        case kVrHeight:
            return L"RAISES OR LOWERS YOUR EYES, FOR PLAYING SEATED OR IF THE STREET FEELS WRONG";
        case kVrTurnSpeed:
            return L"HOW FAST SMOOTH TURNING TURNS";
        case kVrMoveHand:
            return L"WHERE THE STICK'S FORWARD LEADS ON FOOT";
        case kVrSticks:
            return L"WHICH STICK WALKS AND STEERS. THE OTHER ONE TURNS";
        case kVrRoomWalk:
            return L"YOUR OWN STEPS WALK THE CHARACTER, AND WALLS STOP YOU";
        case kVrCarry:
            return VrCarry() == 0 ? L"THE WEAPON WHEEL PICKS THE GUN THAT SITS IN THE HOLSTER"
                                  : L"PISTOLS AT THE RIGHT HIP, LONG GUNS ON THE BACK, GRENADES ON THE CHEST, THE BATON AT THE LEFT HIP";
        case kVrHolster:
            return L"WHERE THE GUN HANGS. THE HAND MAY PUT IT AWAY BEHIND THE SHOULDER OR AT THE HIP";
        case kVrGrip:
            return VrGripHold() ? L"THE GUN STAYS IN THE HAND WHILE YOU SQUEEZE. LET GO AND IT GOES BACK TO THE HOLSTER"
                                : L"PRESS THE GRIP AT THE HOLSTER TO DRAW, PRESS IT THERE AGAIN TO PUT AWAY";
        case kVrCollision:
            return L"HANDS AND GUNS STOP AT WALLS, CARS, STREET THINGS AND PEOPLE";
        case kVrBlows:
            return L"A FAST SWING OF THE HAND STRIKES. OFF: ONLY THE TRIGGER DOES";
        case kTopDownLook:
            return TopDownModels() ? L"FROM ABOVE THE PEOPLE, CARS AND STREET THINGS ARE 3D MODELS, IN THE HEADSET TOO"
                                   : L"FROM ABOVE THE PEOPLE, CARS AND STREET THINGS ARE THE GAME'S SPRITES, IN THE HEADSET TOO";
        case kVrSteer:
            return L"TAKE THE RIM WITH THE GRIP AND TURN IT: THE CAR THEN ALWAYS HAS THE MODERN HANDLING. OR STEER WITH THE STICK ALONE";
        case kVrWheelTurn:
            return L"HOW FAR THE STEERING WHEEL TURNS EACH WAY. MORE IS CALMER";
        case kVrWheelDead:
            return L"HOW FAR THE STEERING WHEEL TURNS FROM ITS MIDDLE BEFORE THE CAR FOLLOWS";
        case kVrRumble:
            return L"HOW HARD THE HEADSET'S CONTROLLERS SHAKE";
        case kVrHudSize:
            return L"HOW LARGE THE HUD HANGS AHEAD OF YOU";
        case kVrHudAway:
            return L"HOW FAR AHEAD THE HUD HANGS";
        case kVrView:
            return VrView() == 0 ? L"YOU ARE THERE YOURSELF, WITH YOUR OWN HANDS. HOLD Y IN THE GAME TO CHANGE THE VIEW"
                                 : (VrView() == 1 ? L"YOU STAND BEHIND HIM AND PLAY WITH THE BUTTONS. HOLD Y TO CHANGE THE VIEW"
                                                  : L"THE CITY LIES BELOW YOU LIKE A MODEL. THE RIGHT STICK AIMS. HOLD Y TO CHANGE THE VIEW");
        case kVrMessages:
            return VrMessagesAhead() ? L"THE GAME'S MESSAGES HANG AHEAD OF YOU AND TURN WITH YOU"
                                     : L"NOTHING HANGS AHEAD OF YOU. THE LEFT HAND SHAKES AT A MESSAGE: READ IT OVER THE WRIST";
        case kVrLookedAt:
            return VrLookedAt() == 0 ? L"REST YOUR EYES ON A CAR OR A PICKUP AND ITS PICTURE COMES UP OVER IT"
                                     : (VrLookedAt() == 1 ? L"WHAT YOU LOOK AT IS SHOWN BESIDE THE RADAR ON YOUR LEFT WRIST" : L"NO PICTURE OF WHAT YOU LOOK AT");
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH
        case kPunch:
            return L"ATTACK WITH THE FISTS EVEN WITH A WEAPON DRAWN, ON FOOT: THE PUNCH KEY OR BUTTON";
        // reG2-3D: MOTION BLUR
        case kMotionBlur:
            return L"THE 3D VIEW STREAKS WHEN THE CAMERA MOVES";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PAD PICTURE
        case kPadPicture:
            return L"AUTO DRAWS THE PAD YOU PLAY WITH; THE BUTTON SYMBOLS IN THE MENUS FOLLOW IT TOO";
        case kKfRespawn:
            return L"A FAILED KILL FRENZY COMES BACK ON THE MAP";
        case kInfiniteLives:
            return L"YOU NEVER RUN OUT OF LIVES: NO GAME OVER";
        default:
            return NULL;
    }
}
// The menus ask every frame, and an open costs milliseconds on the 3DS's SD card: looked up once per code.
bool LanguageInstalled(char code)
{
    static char sInstalled[128];
    char& installed = sInstalled[code & 127];
    if (!installed)
    {
        char path[] = "data\\?.gxt";
        path[5] = code;
        FILE* pFile = fopen(path, "rb");
        if (pFile)
        {
            fclose(pFile);
        }
        installed = pFile ? 'y' : 'n';
    }
    return installed == 'y';
}
bool Headlights()
{
    return Enabled(kHeadlights) && Screen(kHeadlights) != 0;
}

bool LightEffects()
{
    return Enabled(kLightEffects) && Screen(kLightEffects) != 0;
}

bool AmbientOcclusion()
{
    return Screen(kAmbientOcclusion) != 0;
}

bool FireEffects()
{
    return Screen(kFireEffects) != 0;
}

bool ParticleEffects()
{
    return Screen(kParticleEffects) != 0;
}

bool GunEffects()
{
    return Screen(kGunEffects) != 0;
}

// reG2-3D: MOTION BLUR (port/3D/pass3d.cpp)
bool MotionBlur()
{
    return Screen(kMotionBlur) != 0;
}

// reG2-3D (turn 586): the 3D post pass's two image effects read the game's own graphics options — BLOOM as its level
// (0..kMaxBloom) and ANTI-ALIASING as "the 2D renderer would multisample" (any sample count above one).
s32 Bloom()
{
    return Clamp(Screen(kBloom), 0, kMaxBloom);
}

bool AntiAliasing()
{
    return MsaaIndex() > 0;
}

bool BloodEffects()
{
    // reG2-3D: FULL blood is the merged BLOOD option's level 2 (with BLOOD EFFECTS)
    return BloodLevel() == 2;
}

// reG2-3D: a phone's rules for the frame rate (GitHub #63). REG2_3D_PHONERULES=1 tries them on a desktop.
bool PhoneRules()
{
#if defined(__ANDROID__)
    return true;
#else
    static const bool sOn = []
    {
        const char* pSwitch = getenv("REG2_3D_PHONERULES");
        return pSwitch && atoi(pSwitch) != 0;
    }();
    return sOn;
#endif
}

// reG2-3D: whether RENDER SCALE has an AUTO: the frame-time controller sizes the 3D picture (a phone, a forced tier)
static bool RenderScaleHasAuto()
{
    return PhoneRules() || PortDeviceTier::Current() >= 0;
}

// reG2-3D: RENDER SCALE
s32 RenderScalePercent()
{
    const s32 percent = Screen(kRenderScale);
    return percent == 50 || percent == 75 || percent == 100 ? percent : 0;
}

// The original's max_frame_rate is not read: off, it ran the game as fast as the machine.
s32 MaxFps()
{
    const s32 fps = Screen(kFrameLimit);
    // reG2-3D: a phone's own list; a rate that is not on it (an older version's 120) is its default
    if (PhoneRules())
    {
        return fps == 30 || fps == 0 ? fps : 60;
    }
    for (s32 i = 0; i < kNumMaxFpsValues; i++)
    {
        if (kMaxFpsValues[i] == fps)
        {
            return fps;
        }
    }
    return 30;
}

bool Range(Id id, s32* pMin, s32* pMax, s32* pValue)
{
    switch (id)
    {
        case kSfxVolume:
        case kMusicVolume:
            *pMin = 0;
            *pMax = 10;
            *pValue = VolumeStep(gRegistry.Get_Sound_Setting(id == kSfxVolume ? "SFXVol" : "CDVol", 127));
            return true;
        // reG2-3D (PLAN-VR): the headset's menu drags them (port/vr/vr_menu.cpp)
        case kVrHeight:
            *pMin = -40;
            *pMax = 60;
            *pValue = VrHeight();
            return true;
        case kVrRumble:
            *pMin = 0;
            *pMax = 150;
            *pValue = VrRumble();
            return true;
        case kVrHudSize:
            *pMin = 60;
            *pMax = 140;
            *pValue = VrHudSize();
            return true;
        case kVrHudAway:
            *pMin = 10;
            *pMax = 30;
            *pValue = VrHudAway();
            return true;
        case kBrightness:
            *pMin = 1;
            *pMax = 20;
            *pValue = Clamp(gRegistry.Get_Screen_Setting("gamma", 10), 1, 20);
            return true;
        case kBloom:
            *pMin = 0;
            *pMax = kMaxBloom;
            *pValue = Clamp(Screen(id), 0, kMaxBloom);
            return true;
        case kZoom:
            *pMin = kMinZoom;
            *pMax = kMaxZoom;
            *pValue = Zoom();
            return true;
        case kCarZoom:
            *pMin = kMinZoom;
            *pMax = kMaxZoom;
            *pValue = CarZoom();
            return true;
        case kHudScale:
            *pMin = kMinHudScale / 10;
            *pMax = kMaxHudScale / 10;
            *pValue = HudScalePercent() / 10;
            return true;
        // reG2-3D: GitHub #134
        case kMinimapScale:
            *pMin = kMinMinimapPercent / 10;
            *pMax = kMaxMinimapScale / 10;
            *pValue = MinimapScalePercent() / 10;
            return true;
        case kMinimapZoom:
            *pMin = kMinMinimapZoom / 10;
            *pMax = kMaxMinimapZoom / 10;
            *pValue = MinimapZoomPercent() / 10;
            return true;
        case kSafeArea:
            *pMin = 0;
            *pMax = kMaxSafeArea;
            *pValue = SafeAreaPercent();
            return true;
        case kTouchSize:
            *pMin = kMinTouchSize / 10;
            *pMax = kMaxTouchSize / 10;
            *pValue = Clamp(Screen(id), kMinTouchSize, kMaxTouchSize) / 10;
            return true;
        case kTouchOpacity:
            *pMin = kMinTouchOpacity / 10;
            *pMax = kMaxTouchOpacity / 10;
            *pValue = Clamp(Screen(id), kMinTouchOpacity, kMaxTouchOpacity) / 10;
            return true;
        case kDayLength:
            *pMin = kMinDayLength;
            *pMax = kMaxDayLength;
            *pValue = DayLength();
            return true;
        case kStartTime:
            *pMin = 0;
            *pMax = 23;
            *pValue = StartTime();
            return true;
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's BIGGER POOLS, the share of the pools in percent
        case kBigPools:
            *pMin = 0;
            *pMax = 100;
            *pValue = BigPools();
            return true;
        case kWeatherFog:
            *pMin = 0;
            *pMax = 20;
            *pValue = (WeatherFog() + 2) / 5;
            return true;
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's CAMERA DISTANCE, in percent of the view's own boom
        case kCamDistance:
            *pMin = 60;
            *pMax = 200;
            *pValue = CameraDistance();
            return true;
        default:
            return false;
    }
}

// reG2-3D (turn 742): the NEW HUD and the HYBRID controls are the defaults. A profile from before that carries the old
// ENHANCED preset's TWIN STICK moves to HYBRID once (a later pick of TWIN STICK stays); the marker remembers the move.
void MigrateDefaults()
{
#if defined(GTA2_PORT_SDL)
    static bool sDone;
    if (sDone)
    {
        return;
    }
    sDone = true;
    // reG2-3D (GitHub #63): the RE-G2 style used to set FRAME LIMIT to UNLIMITED on a phone as well, 120 frames a
    // second on a 120 Hz screen. Such a profile goes to 60 once; a later pick of the screen's rate stays.
    if (PhoneRules() && gRegistry.Get_Screen_Setting("port_phone_fps", 0) == 0)
    {
        gRegistry.Set_Screen_Setting("port_phone_fps", 1);
        if (Screen(kFrameLimit) == 0)
        {
            gRegistry.Set_Screen_Setting(ScreenName(kFrameLimit), 60);
            PortFrameLoop::ApplySettings();
        }
    }
    // reG2-3D (turn 1093): RE-G2 has no MODERN LIGHTING on a phone since turn 1092. A profile that got it from the old
    // RE-G2 loses it once; MODERN keeps it, and a later pick of ON stays. -1 for the mode: see AIM LEAD below.
    if (kReG2Lighting == 0 && gRegistry.Get_Screen_Setting("port_phone_light", 0) == 0)
    {
        gRegistry.Set_Screen_Setting("port_phone_light", 1);
        if (gRegistry.Get_Screen_Setting("gl_preset", -1) == kReG2 && Screen(kShaders3D) != 0)
        {
            gRegistry.Set_Screen_Setting(ScreenName(kShaders3D), 0);
        }
    }
    // reG2-3D (turn 1164): PATH TRACING is off in every mode; a profile that has it on loses it once, a later pick of ON stays.
    if (gRegistry.Get_Screen_Setting("port_path_tracing_1164", 0) == 0)
    {
        gRegistry.Set_Screen_Setting("port_path_tracing_1164", 1);
        if (gRegistry.Get_Screen_Setting("port_3d_path_tracing", 0) != 0)
        {
            gRegistry.Set_Screen_Setting("port_3d_path_tracing", 0);
        }
    }
    // Turn 1214: AUTOSAVE and SAVE ANYWHERE were two switches. A profile that set either gets the one it had; with both on,
    // AUTOSAVE, which has both (turn 1225). -1: never set.
    if (gRegistry.Get_Screen_Setting("port_saving", -1) < 0)
    {
        const s32 automatic = gRegistry.Get_Screen_Setting("port_autosave", -1);
        const s32 anywhere = gRegistry.Get_Screen_Setting("port_save_anywhere", -1);
        if (automatic >= 0 || anywhere >= 0)
        {
            gRegistry.Set_Screen_Setting("port_saving", automatic && anywhere ? kSaveAuto : (anywhere > 0 ? kSaveAnywhere : (automatic > 0 ? kSaveAuto : kSaveChurch)));
        }
        else
        {
            gRegistry.Set_Screen_Setting("port_saving", ScreenDefault(kSaving));
        }
    }
    // Turn 1225: turn 1214 took the autosaves from a MODERN profile that had both: given back, once.
    if (gRegistry.Get_Screen_Setting("port_saving_1225", 0) == 0)
    {
        gRegistry.Set_Screen_Setting("port_saving_1225", 1);
        if (gRegistry.Get_Screen_Setting("port_saving", -1) == kSaveAnywhere && gRegistry.Get_Screen_Setting("port_autosave", 0) > 0 &&
            gRegistry.Get_Screen_Setting("port_save_anywhere", 0) > 0)
        {
            gRegistry.Set_Screen_Setting("port_saving", kSaveAuto);
        }
    }
    // reG2-3D (turn 838): AIM LEAD is MODERN's alone now (the original game has no lead), so an old RE-G2 profile
    // still carrying the old ON default loses it once; MODERN keeps it, and a later pick of ON stays.
    if (gRegistry.Get_Screen_Setting("port_aimlead_838", 0) == 0)
    {
        gRegistry.Set_Screen_Setting("port_aimlead_838", 1);
        // reG2-3D (turn 838): -1, not kClassic — a read of a missing key stores its default, which would pin a fresh
        // profile to CLASSIC before the mode is guessed
        if (gRegistry.Get_Screen_Setting("gl_preset", -1) == kReG2 &&
            gRegistry.Get_Screen_Setting("port_aim_lead", 0) != 0)
        {
            gRegistry.Set_Screen_Setting("port_aim_lead", 0);
        }
    }
    if (gRegistry.Get_Screen_Setting("port_defaults_742", 0) != 0)
    {
        return;
    }
    gRegistry.Set_Screen_Setting("port_defaults_742", 1);
    if (Screen(kControls) == kControlsTwinStick && gRegistry.Get_Screen_Setting("gl_preset", kClassic) == kReG2)
    {
        gRegistry.Set_Screen_Setting(ScreenName(kControls), kControlsHybrid);
    }
#endif
}

void ApplyRenderOptions()
{
    // reG2-3D (turn 742): the one-time move of a profile from the old defaults.
    MigrateDefaults();
    // reG2-3D: the per-pixel light pass (the old PIXEL LIGHTING option) follows MODERN LIGHTING (the old SHADERS)
    const bool modernLighting = Screen(kShaders3D) != 0;
#if defined(GTA2_PORT_SDL)
    port_SetRenderOptions(Screen(kTrueColour) != 0, Clamp(Screen(kBloom), 0, kMaxBloom), modernLighting,
                          kTextureFilterValues[TextureFilterIndex()], kMsaaValues[MsaaIndex()], Screen(kShadows) != 0);
#endif
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the SHADERS and 3D VIEW options
    PortOptions3D::Apply(modernLighting);
}

void ApplyStyle(Style style)
{
    const bool reG2 = style == kReG2Style; // reG2-3D (turn 830): the RE-G2 style
#if defined(GTA2_PORT_SDL)
    // Only the settings still at the game's default: one already changed (in RecompLauncher's settings) stays.
    const auto SetStyleSetting = [](Id id, s32 value)
    {
        // reG2-3D: the merged BLOOD option writes both of its keys
        if (id == kBlood)
        {
            if (BloodLevel() == ScreenDefault(id))
            {
                SetBloodLevel(value);
                Init_FrameRateLightingAndExplodingScores();
            }
            return;
        }
        if (Screen(id) == ScreenDefault(id))
        {
            gRegistry.Set_Screen_Setting(ScreenName(id), value);
        }
    };
    // reG2-3D (turn 806, turn 828): the first start's style is the MODE table, the same rows the MODE row writes —
    // reG2-3D (turn 830): CLASSIC's column or RE-G2's, the port's own (its HUD, its hybrid controls, the cycle, autosave)
    for (s32 i = 0; i < kNumModeValues; i++)
    {
        SetStyleSetting(kModeValues[i].mId, PresetTarget(kModeValues[i], reG2 ? kReG2 : kClassic));
    }
    // reG2-3D (turn 830): the mode itself, its rows written now; CONTROLS is one of them, read it again
    gRegistry.Set_Screen_Setting("gl_preset", reG2 ? kReG2 : kClassic);
    ApplyRenderOptions();
    sTwinStick = -1;
    SetStyleSetting(kInfiniteLives, 0);
    // reG2-3D (turn 830): RE-G2 draws a frame each refresh of the screen
    // reG2-3D (GitHub #63): not on a phone, which gets hot at 120: it keeps the default 60
    if (reG2 && !PhoneRules())
    {
        SetStyleSetting(kFrameLimit, 0);
    }
    SetStyleSetting(kVsync, 1);
    port_ApplyVsync();
    PortFrameLoop::ApplySettings();
#else
    (void)reG2; // reG2-3D
#endif
}

void Value(Id id, wchar_t* pOut)
{
    pOut[0] = 0;
    switch (id)
    {
        case kSfxVolume:
        case kMusicVolume:
            swprintf(pOut, L"%d", VolumeStep(gRegistry.Get_Sound_Setting(id == kSfxVolume ? "SFXVol" : "CDVol", 127)));
            break;
        case k3dSound:
            Format(pOut, kValueLength, L"%ls", Translate(gRegistry.Sound_Setting_Exists("do_3d_sound") ? L"ON" : L"OFF"));
            break;
        case kTextSpeed:
            Format(pOut, kValueLength, L"%ls", Translate(kTextSpeeds[Clamp(gRegistry.Get_Option_Int("text_speed", 3), 1, 5) - 1]));
            break;
        case kLanguage:
        {
            const s32 index = LanguageIndex();
            if (index < kNumLanguages)
            {
                wcscpy(pOut, kLanguages[index].mName);
            }
            else
            {
                const char* pName = PortLanguages::kLanguages[index - kNumLanguages].mName;
                pOut[PortLanguages::ToGlyphs(gText_0x14, pName, strlen(pName), pOut, 63)] = 0;
            }
            break;
        }
        case kFullScreen:
            Format(pOut, kValueLength, L"%ls", Translate(gRegistry.Get_Screen_Setting("start_mode", 1) ? L"ON" : L"OFF"));
            break;
        case kBrightness:
            swprintf(pOut, L"%d", gRegistry.Get_Screen_Setting("gamma", 10));
            break;
        case kLighting:
            Format(pOut, kValueLength, L"%ls", Translate(kLightings[Clamp(Screen(id), 0, kNumLightings - 1)]));
            break;
        case kDayLength:
            Format(pOut, kValueLength, TranslatePlural(L"%d MIN", DayLength()), DayLength());
            break;
        case kWeatherKind:
            Format(pOut, kValueLength, L"%ls", Translate(kWeatherKinds[WeatherKind()]));
            break;
        case kWeatherFog:
            swprintf(pOut, L"%d%%", WeatherFog());
            break;
        case kStartTime:
            swprintf(pOut, L"%d:00", StartTime());
            break;
        case kZoom:
            swprintf(pOut, L"%d", Zoom());
            break;
        case kCarZoom:
            swprintf(pOut, L"%d", CarZoom());
            break;
        case kCarCamera:
            Format(pOut, kValueLength, L"%ls", Translate(kCarCameras[CarCamera()]));
            break;
        case kAspectRatio:
            Format(pOut, kValueLength, L"%ls", Translate(kAspectRatios[AspectRatio()]));
            break;
        case kHudScale:
            swprintf(pOut, L"%d", HudScalePercent());
            break;
        case kSafeArea:
            swprintf(pOut, L"%d", SafeAreaPercent());
            break;
        case kMinimapSkin:
            Format(pOut, kValueLength, L"%ls", Translate(kMinimapSkins[MinimapSkin()]));
            break;
        // reG2-3D: GitHub #134
        case kMinimapScale:
            swprintf(pOut, L"%d%%", MinimapScalePercent());
            break;
        case kMinimapZoom:
            swprintf(pOut, L"%d%%", MinimapZoomPercent());
            break;
        // reG2-3D: HUD STYLE
        case kHudStyle:
            Format(pOut, kValueLength, L"%ls", Translate(kHudStyles[HudStyle()]));
            break;
        // reG2-3D (turn 1047): QUALITY: the tier by hand, or AUTO with the tier this run measured
        case kDeviceQuality:
        {
            static const wchar_t* const kTiers[] = {L"LOW", L"MEDIUM", L"HIGH", L"ULTRA", L"FULL"};
            const s32 setting = PortDeviceTier::Setting();
            const s32 tier = PortDeviceTier::Current();
            if (setting >= 1)
            {
                Format(pOut, kValueLength, L"%ls", Translate(kTiers[setting - 1]));
            }
            else if (PortDeviceTier::AutomaticFull())
            {
                Format(pOut, kValueLength, Translate(L"%ls (%ls)"), Translate(L"AUTO"), Translate(L"FULL"));
            }
            else if (PortDeviceTier::Automatic() && tier >= 0)
            {
                Format(pOut, kValueLength, Translate(L"%ls (%ls)"), Translate(L"AUTO"), Translate(kTiers[tier]));
            }
            else
            {
                Format(pOut, kValueLength, L"%ls", Translate(L"AUTO"));
            }
            break;
        }
        // reG2-3D: RENDER SCALE
        case kRenderScale:
            if (RenderScalePercent() || !RenderScaleHasAuto())
            {
                swprintf(pOut, L"%d%%", RenderScalePercent() ? RenderScalePercent() : 100);
            }
            else
            {
                Format(pOut, kValueLength, L"%ls", Translate(L"AUTO"));
            }
            break;
        // reG2-3D (turn 1011): MENU STYLE
        case kMenuStyle:
            Format(pOut, kValueLength, L"%ls", Translate(MenuStyleNew() ? L"NEW" : L"CLASSIC"));
            break;
        // reG2-3D: VEHICLE HANDLING
        case kHandling:
            Format(pOut, kValueLength, L"%ls", Translate(ModernHandling() ? L"MODERN" : L"ORIGINAL"));
            break;
        // reG2-3D (turn 779): RETICLE
        case kReticle:
            Format(pOut, kValueLength, L"%ls", Translate(ReticleGta3() ? L"GTA III" : L"CLASSIC"));
            break;
        // reG2-3D (turn 806): the 3D view's aim assist range
        case kAimAssistRange:
            Format(pOut, kValueLength, L"%ls", Translate(kAimAssistRanges[AimAssistRange()]));
            break;
        // reG2-3D (docs-3d/STATUS-3D.md, turn 540): FONTS
        case kFontStyle:
            Format(pOut, kValueLength, L"%ls", Translate(FontFaces() ? L"NEW" : L"ORIGINAL"));
            break;
        // reG2-3D: the merged BLOOD option (OFF, ORIGINAL or FULL with BLOOD EFFECTS)
        case kBlood:
        {
            static const wchar_t* const kBloodNames[] = {L"OFF", L"ORIGINAL", L"FULL"};
            Format(pOut, kValueLength, L"%ls", Translate(kBloodNames[BloodLevel()]));
            break;
        }
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE
        case kBigPools:
            swprintf(pOut, L"%d%%", BigPools());
            break;
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's CAMERA DISTANCE
        case kCamDistance:
            swprintf(pOut, L"%d%%", CameraDistance());
            break;
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS
        case kDebris:
            Format(pOut, kValueLength, L"%ls", Translate(kDebrisAmounts[Debris()]));
            break;
        case kBlastCloud:
            Format(pOut, kValueLength, L"%ls", Translate(kBlastCloudStyles[BlastCloud()]));
            break;
        case kSaving:
            Format(pOut, kValueLength, L"%ls", Translate(kSaveSystems[Clamp(Screen(kSaving), 0, 2)]));
            break;
        case kFootprints:
            Format(pOut, kValueLength, L"%ls", Translate(kFootprintModes[Footprints()]));
            break;
        case kTouchControls:
            Format(pOut, kValueLength, L"%ls", Translate(kTouchModes[TouchControls()]));
            break;
        case kTouchSteer: // reG2-3D (turn 1227)
            Format(pOut, kValueLength, L"%ls", Translate(TouchSteerButtons() ? L"BUTTONS" : L"SLIDER"));
            break;
        case kTouchSize:
        case kTouchOpacity:
            swprintf(pOut, L"%d", Clamp(Screen(id), id == kTouchSize ? kMinTouchSize : kMinTouchOpacity,
                                        id == kTouchSize ? kMaxTouchSize : kMaxTouchOpacity) / 10 * 10);
            break;
        // reG2-3D (turn 741): CLASSIC / TWIN STICK / HYBRID.
        case kControls:
            Format(pOut, kValueLength, L"%ls", Translate(kControlModes[ControlsMode()]));
            break;
        case kBloom:
            if (Screen(id))
            {
                swprintf(pOut, L"%d", Screen(id));
            }
            else
            {
                Format(pOut, kValueLength, L"%ls", Translate(L"OFF"));
            }
            break;
        case kFrameLimit:
            if (MaxFps() == 30)
            {
                Format(pOut, kValueLength, Translate(L"30 (%ls)"), Translate(L"ORIGINAL"));
            }
            else if (MaxFps())
            {
                swprintf(pOut, L"%d", MaxFps());
            }
            else if (PhoneRules() && Screen(kVsync)) // reG2-3D: the screen's own rate
            {
                Format(pOut, kValueLength, L"%ls", Translate(L"SCREEN"));
            }
            else
            {
                Format(pOut, kValueLength, L"%ls", Translate(L"UNLIMITED"));
            }
            break;
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's RENDERER option
        // reG2-3D (turn 695): what the backend really is — Android always renders with OPENGL (PortOptions3D::Renderer).
        case kRenderer3D:
            Format(pOut, kValueLength, L"%ls", Translate(PortOptions3D::Renderer() != 0 ? L"VULKAN" : L"OPENGL"));
            break;
#if defined(GTA2_PORT_SDL)
        case kTextureFilter:
            if (TextureFilterIndex() == 0)
            {
                Format(pOut, kValueLength, Translate(L"%ls (%ls)"), Translate(kTextureFilters[0]), Translate(L"ORIGINAL"));
            }
            else
            {
                Format(pOut, kValueLength, L"%ls", Translate(kTextureFilters[TextureFilterIndex()]));
            }
            break;
        case kShadows:
            Format(pOut, kValueLength, L"%ls", Translate(Screen(id) ? L"SOFT" : L"ORIGINAL"));
            break;
        case kPreset:
            Format(pOut, kValueLength, L"%ls", Translate(kPresetNames[CurrentPreset()]));
            break;
        case kAntiAliasing:
            if (MsaaIndex())
            {
                swprintf(pOut, L"%dX", kMsaaValues[MsaaIndex()]);
            }
            else
            {
                Format(pOut, kValueLength, L"%ls", Translate(L"OFF"));
            }
            break;
        case kDisplayMode:
        {
            const int index = port_FullscreenModeIndex();
            int w;
            int h;
            int centiHz;
            port_FullscreenModeSize(index, &w, &h, &centiHz);
            if (!index)
            {
                Format(pOut, kValueLength, L"%ls", Translate(L"DESKTOP"));
            }
            else
            {
                Format(pOut, kValueLength, Translate(L"%dX%d %dHZ"), w, h, (centiHz + 50) / 100);
            }
            break;
        }
#endif
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL's tuning style and MIXTAPE's source and order
        // reG2-3D (PLAN-VR)
        case kVrTurn:
            if (VrTurn() < 2)
            {
                Format(pOut, kValueLength, Translate(L"%d DEGREES"), VrTurn() ? 45 : 30);
            }
            else
            {
                Format(pOut, kValueLength, L"%ls", Translate(L"SMOOTH"));
            }
            break;
        case kVrReload:
            Format(pOut, kValueLength, L"%ls", Translate(VrReload() == 0 ? L"BY HAND" : (VrReload() == 1 ? L"BY BUTTON" : L"AUTO")));
            break;
        // reG2-3D (PLAN-VR, turn 1104): the VIRTUAL REALITY page
        case kVrHeight:
            swprintf(pOut, L"%+d CM", VrHeight());
            break;
        case kVrTurnSpeed:
            Format(pOut, kValueLength, L"%ls", Translate(VrTurnSpeed() == 1 ? L"SLOW" : (VrTurnSpeed() == 2 ? L"NORMAL" : L"FAST")));
            break;
        case kVrMoveHand:
            Format(pOut, kValueLength, L"%ls", Translate(VrMoveHand() ? L"WHERE THE HAND POINTS" : L"WHERE YOU LOOK"));
            break;
        case kVrSticks:
            Format(pOut, kValueLength, L"%ls", Translate(VrStickRight() ? L"RIGHT" : L"LEFT"));
            break;
        case kVrCarry:
            Format(pOut, kValueLength, L"%ls", Translate(VrCarry() ? L"ALL ON THE BODY" : L"ONE GUN"));
            break;
        case kVrHolster:
            Format(pOut, kValueLength, L"%ls", Translate(VrHolster() ? L"AT THE HIP" : L"ON THE BACK"));
            break;
        case kVrGrip:
            Format(pOut, kValueLength, L"%ls", Translate(VrGripHold() ? L"HOLD" : L"PRESS TO DRAW"));
            break;
        case kTopDownLook:
            Format(pOut, kValueLength, L"%ls", Translate(TopDownModels() ? L"3D MODELS" : L"SPRITES"));
            break;
        case kVrSteer:
            Format(pOut, kValueLength, L"%ls", Translate(VrSteer() ? L"BY STICK" : L"BY HAND"));
            break;
        case kVrWheelTurn:
            Format(pOut, kValueLength, Translate(L"%d DEGREES"), VrWheelTurn());
            break;
        case kVrWheelDead:
            Format(pOut, kValueLength, Translate(L"%d DEGREES"), VrWheelDead());
            break;
        case kVrComfort:
            Format(pOut, kValueLength, L"%ls", Translate(VrComfort() == 0 ? L"OFF" : (VrComfort() == 1 ? L"LIGHT" : L"STRONG")));
            break;
        case kVrRumble:
            swprintf(pOut, L"%d%%", VrRumble());
            break;
        case kVrHudSize:
            swprintf(pOut, L"%d%%", VrHudSize());
            break;
        case kVrHudAway:
            swprintf(pOut, L"%d.%d M", VrHudAway() / 10, VrHudAway() % 10);
            break;
        case kVrView:
            Format(pOut, kValueLength, L"%ls", Translate(VrView() == 0 ? L"FROM THE EYES" : (VrView() == 1 ? L"BEHIND THE BACK" : L"FROM ABOVE")));
            break;
        case kVrMessages:
            Format(pOut, kValueLength, L"%ls", Translate(VrMessagesAhead() ? L"AHEAD OF YOU" : L"ON THE WRIST"));
            break;
        case kVrLookedAt:
            Format(pOut, kValueLength, L"%ls", Translate(VrLookedAt() == 0 ? L"AT THE THING" : (VrLookedAt() == 1 ? L"ON THE WRIST" : L"OFF")));
            break;
        case kRadioStyle:
            Format(pOut, kValueLength, L"%ls", Translate(kRadioStyles[RadioStyle()]));
            break;
        case kMixtapeOrder:
            Format(pOut, kValueLength, L"%ls", Translate(kMixtapeOrders[MixtapeOrder()]));
            break;
        case kMixtapeSource:
        {
            const s32 source = MixtapeSource();
            if (source < 0 || source >= PortMixtape::AlbumCount())
            {
                Format(pOut, kValueLength, L"%ls", Translate(L"ALL ALBUMS"));
            }
            else
            {
                Format(pOut, kValueLength, L"%ls", PortMixtape::AlbumName(source));
            }
            break;
        }
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL
        case kAnalogFeel:
            Format(pOut, kValueLength, L"%ls", Translate(kAnalogFeels[AnalogFeel()]));
            break;
        case kOutfit: // reG2-3D (turn 1065)
            Format(pOut, kValueLength, L"%ls", Translate(kOutfits[HeroJacket() ? 1 : 0]));
            break;
        case kPedals:
            Format(pOut, kValueLength, L"%ls", Translate(kPedalModes[FacePedals() ? 1 : 0]));
            break;
        case kPadPicture:
            Format(pOut, kValueLength, L"%ls", Translate(kPadPictures[PadPicture()]));
            break;
        case kSteerDead:
            swprintf(pOut, L"%d%%", SteerDead());
            break;
        case kSteerCurve:
        case kPedalCurve:
        {
            const s32 tenths = id == kSteerCurve ? SteerCurve() : PedalCurve();
            swprintf(pOut, L"%d.%d", tenths / 10, tenths % 10);
            break;
        }
        // reG2-3D (turn 741): HYBRID always aims with the mouse on the keyboard and mouse, whatever the stored flag
        case kMouseAim:
            Format(pOut, kValueLength, L"%ls", Translate(MouseAim() ? L"ON" : L"OFF"));
            break;
        default:
            Format(pOut, kValueLength, L"%ls", Translate(Screen(id) ? L"ON" : L"OFF"));
            break;
    }
}

void Change(Id id, s32 delta)
{
    const bool inGame = port_GameRunning();
    switch (id)
    {
        case kSfxVolume:
        case kMusicVolume:
        {
            const char* name = id == kSfxVolume ? "SFXVol" : "CDVol";
            const s32 volume = Clamp(VolumeStep(gRegistry.Get_Sound_Setting(name, 127)) + delta, 0, 10) * 127 / 10;
            gRegistry.Set_Sound_Setting(name, volume);
            if (id == kSfxVolume)
            {
                gRoot_sound.SetSfxVol(static_cast<u8>(volume));
            }
            else
            {
                gRoot_sound.SetCDVol(static_cast<u8>(volume));
                // The menu stream reads the volume only when it opens; same scale as ProcessType2_Frontend_412490.
                if (gFrontend)
                {
                    gSampManager.StreamSetVolume(static_cast<u8>(6 * volume / 10));
                }
            }
            break;
        }
        case k3dSound:
            if (inGame)
            {
                // As the game does when it starts: the setting stays on only if a 3D provider opened.
                gRoot_sound.Set3DSound(!gRegistry.Sound_Setting_Exists("do_3d_sound"));
                gRegistry.Clear_Or_Delete_Sound_Setting("do_3d_sound", gRoot_sound.Get3DSound());
            }
            else
            {
                gRegistry.Clear_Or_Delete_Sound_Setting("do_3d_sound", !gRegistry.Sound_Setting_Exists("do_3d_sound"));
            }
            break;
        case kTextSpeed:
        {
            const DWORD speed = static_cast<DWORD>(Clamp(gRegistry.Get_Option_Int("text_speed", 3) + delta, 1, 5));
            SetOption("text_speed", REG_DWORD, &speed, sizeof(speed));
            if (inGame)
            {
                gHud_2B00->GetTextSpeed();
            }
            break;
        }
        case kLanguage:
        {
            s32 index = LanguageIndex();
            do
            {
                index = Wrap(index + delta, kNumAllLanguages);
            } while (!AnyLanguageInstalled(index));
            const char code[2] = {index < kNumLanguages ? kLanguages[index].mCode : 0, 0};
            const char* pCode = index < kNumLanguages ? code : PortLanguages::kLanguages[index - kNumLanguages].mCode;
            SetOption("language", REG_SZ, pCode, static_cast<DWORD>(strlen(pCode) + 1));
            delete gText_0x14;
            gText_0x14 = new TextTable();
            gText_0x14->Load();
            if (inGame)
            {
                RefreshZoneName();
                gHud_2B00->RecalcTextLayout();
            }
            else if (gFrontend)
            {
                RefreshFrontend();
            }
            break;
        }
        case kFullScreen:
            // As Alt+Enter: start_mode 1 is full screen, 0 a window.
            if (IsWindowedModeAvailable())
            {
                SetStartMode(gRegistry.Get_Screen_Setting("start_mode", 1) ? 0 : 1);
                SetVideoModeFromSettings();
                OnVideoModeChanged();
            }
            break;
        case kBrightness:
        {
            const s32 gamma = Clamp(gRegistry.Get_Screen_Setting("gamma", 10) + delta, 1, 20);
            gRegistry.Set_Screen_Setting("gamma", gamma);
            SetGamma(gamma);
            break;
        }
        case kBloom:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(Screen(id) + delta, 0, kMaxBloom));
            ApplyRenderOptions();
            break;
        case kHeadlights:
        case kLightEffects:
        case kClock:
        case kAimCamera:
        case kStrafeAnimation:
        case kCrosshair:
        // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM, read on foot every step (twin_stick.cpp)
        case kMouseAim:
        case kVibration:
        // reG2-3D (turn 848): DUALSENSE, read by haptics.cpp every step
        case kDualSense:
        case kShowFps:
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and JUMP ASSIST, KEEP BODIES and LONGER BLOOD
        case kSprint:
        case kJumpAssist:
        case kAnalogWalk: // reG2-3D (turn 1050)
        case kOutfit:     // reG2-3D (turn 1065)
        case kInvertY:    // reG2-3D: the PAD page's two
        case kPedals:
        case kVrMoveHand:
        case kVrSticks:
        case kVrRoomWalk:
        case kVrCarry:
        case kVrHolster:
        case kVrGrip:
        case kVrCollision:
        case kVrBlows:
        case kVrSteer:
        case kTopDownLook:
        case kKeepBodies:
        case kLongBlood:
        case kRagdoll: // reG2-3D (turn 1108): read every frame (port/3D/frame3d.cpp)
        case kBodyPhysics:
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D camera's DISTANCE AT SPEED and LOOK AHEAD, WEATHER on/off
        case kSpeedDistance:
        case kLookAhead:
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS' SCORCH MARKS on/off, WEAPON WHEEL and its slow motion
        case kScorchMarks:
        case kWeaponWheel:
        case kWheelSlow:
        case kWeather:
        case kRetry:
        case kKfRespawn:
        case kAmbientOcclusion:
        // reG2-3D: MOTION BLUR on/off (port/3D/pass3d.cpp reads it every frame)
        case kMotionBlur:
        case kFireEffects:
        case kParticleEffects:
        case kGunEffects:
        case kBloodEffects:
        case kMinimap:
        case kMinimapOnly:
        // reG2-3D: SPEEDOMETER and DAMAGE FLASH on/off (GitHub #218, #161)
        case kSpeedometer:
        case kDamageFeedback:
            gRegistry.Set_Screen_Setting(ScreenName(id), Screen(id) ? 0 : 1);
            break;
        // reG2-3D (turn 806): the 3D view's aim assist, the lead, the shoulder aim view and 3D shots on/off
        case kAimAssist:
        case kAimLead:
        case kAimView:
        case kShot3D:
        case kBulletMagnet: // reG2-3D (turn 831)
        case kAimedShots:
        // reG2-3D (turn 993): SEUKO MOD and its native cheats' master switch on/off
        case kSeukoMod:
        case kSeukoCheats:
        // reG2-3D: VEHICLE HANDLING, read by driving.cpp every step
        case kHandling:
            gRegistry.Set_Screen_Setting(ScreenName(id), Screen(id) ? 0 : 1);
            break;
        case kAimAssistRange:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(AimAssistRange() + delta, 3));
            break;
        // reG2-3D (docs-3d/STATUS-3D.md, turn 540): FONTS on/off (port/renderer/gbh_api.cpp reads it every draw)
        case kFontStyle:
            gRegistry.Set_Screen_Setting(ScreenName(id), Screen(id) ? 0 : 1);
            break;
        case kInfiniteLives:
            gRegistry.Set_Screen_Setting(ScreenName(id), Screen(id) ? 0 : 1);
            // In a game at once; a network game keeps its cleared debug flags, a replay those it was recorded with.
            if (port_GameRunning() && !IsNetworkGame() && !PortSaves::Replaying())
            {
                ApplyInfiniteLives(false);
            }
            break;
        case kFrameLimit:
        {
            // reG2-3D: a phone has its own, shorter list
            const s32* pValues = PhoneRules() ? kPhoneMaxFpsValues : kMaxFpsValues;
            const s32 count = PhoneRules() ? kNumPhoneMaxFpsValues : kNumMaxFpsValues;
            s32 i = 0;
            // reG2-3D: from the list chosen above
            while (i < count - 1 && pValues[i] != MaxFps())
            {
                i++;
            }
            // reG2-3D: from the same list
            gRegistry.Set_Screen_Setting(ScreenName(id), pValues[Wrap(i + delta, count)]);
            PortFrameLoop::ApplySettings();
            break;
        }
#if defined(GTA2_PORT_SDL)
        case kVsync:
            gRegistry.Set_Screen_Setting(ScreenName(id), Screen(id) ? 0 : 1);
            port_ApplyVsync();
            break;
        case kTextureFilter:
            gRegistry.Set_Screen_Setting(ScreenName(id), kTextureFilterValues[Wrap(TextureFilterIndex() + delta, kNumTextureFilters)]);
            ApplyRenderOptions();
            break;
        case kPreset:
        {
            // reG2-3D (turn 828): CLASSIC, RE-G2 and MODERN in turn; from CUSTOM, left gives CLASSIC and right MODERN.
            const Preset current = CurrentPreset();
            const s32 preset =
                current == kCustom ? (delta < 0 ? kClassic : kModern) : Wrap(static_cast<s32>(current) + (delta < 0 ? -1 : 1), kCustom);
            SetMode(preset);
            ApplyRenderOptions();
            break;
        }
        case kAntiAliasing:
        {
            const s32 max = port_MaxMsaaSamples();
            s32 i = MsaaIndex();
            do
            {
                i = Wrap(i + delta, kNumMsaaValues);
            } while (kMsaaValues[i] > max);
            gRegistry.Set_Screen_Setting(ScreenName(id), kMsaaValues[i]);
            ApplyRenderOptions();
            break;
        }
        case kAspectRatio:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(AspectRatio() + delta, kNumAspectRatios));
            port_UpdateGameResolution();
            SetVideoModeFromSettings();
            OnVideoModeChanged();
            break;
        case kDisplayMode:
            port_SetFullscreenModeIndex(Wrap(port_FullscreenModeIndex() + delta, port_FullscreenModeCount()));
            if (gRegistry.Get_Screen_Setting("start_mode", 1))
            {
                SetVideoModeFromSettings();
                OnVideoModeChanged();
            }
            break;
#endif
        case kZoom:
            SetZoom(Zoom() + delta);
            gRegistry.Set_Screen_Setting(ScreenName(id), sZoom);
            break;
        case kCarZoom:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(CarZoom() + delta, kMinZoom, kMaxZoom));
            break;
        case kCarCamera:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(CarCamera() + delta, kNumCarCameras));
            break;
        // reG2-3D: the merged BLOOD option cycles OFF -> ORIGINAL -> FULL
        case kBlood:
        {
            SetBloodLevel(Wrap(BloodLevel() + delta, 3));
            Init_FrameRateLightingAndExplodingScores();
            break;
        }
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's BIGGER POOLS (percent) and FOOTPRINTS
        case kBigPools:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(BigPools() + delta, 0, 100));
            break;
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's CAMERA DISTANCE (percent)
        case kCamDistance:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(CameraDistance() + delta, 60, 200));
            break;
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS' DEBRIS amount and BLAST CLOUD style
        case kDebris:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(Debris() + delta, 3));
            break;
        case kBlastCloud:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(BlastCloud() + delta, 5));
            break;
        case kSaving:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(Clamp(Screen(kSaving), 0, 2) + delta, 3));
            break;
        case kFootprints:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(Footprints() + delta, 4));
            break;
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL's tuning style and MIXTAPE's order and source
        case kVrTurn: // reG2-3D (PLAN-VR)
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(VrTurn() + delta, 3));
            break;
        case kVrReload:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(VrReload() + delta, 3));
            break;
        case kVrComfort:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(VrComfort() + delta, 3));
            break;
        case kVrHeight:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(VrHeight() + delta * 5, -40, 60));
            break;
        case kVrWheelTurn:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(VrWheelTurn() + delta * 15, 90, 270));
            break;
        case kVrWheelDead:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(VrWheelDead() + delta * 2, 0, 20));
            break;
        case kVrTurnSpeed:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(VrTurnSpeed() - 1 + delta, 3) + 1);
            break;
        case kVrRumble:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(VrRumble() + delta * 10, 0, 150));
            break;
        case kVrHudSize:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(VrHudSize() + delta * 10, 60, 140));
            break;
        case kVrHudAway:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(VrHudAway() + delta, 10, 30));
            break;
        case kVrView:
            SetVrView(Wrap(VrView() + delta, 3));
            break;
        case kVrMessages:
            gRegistry.Set_Screen_Setting(ScreenName(id), VrMessagesAhead() ? 0 : 1);
            break;
        case kVrLookedAt:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(VrLookedAt() + delta, 3));
            break;
        case kRadioStyle:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(Clamp(Screen(id), 0, 1) + delta, 2));
            break;
        case kRadioOff:
            gRegistry.Set_Screen_Setting(ScreenName(id), PortMixtape::SetOffAllowed(!Screen(id)));
            break;
        case kMixtapeOrder:
            PortMixtape::SetShuffle(Wrap((MixtapeOrder() ? 1 : 0) + delta, 2) != 0);
            break;
        case kMixtapeSource:
        {
            // -1 is every album, 0.. an album: counted as 0.. in the wrap
            const s32 count = PortMixtape::AlbumCount() + 1;
            PortMixtape::SetSource(Wrap(MixtapeSource() + 1 + delta, count) - 1);
            break;
        }
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL: a preset sets the steering's dead zone and curve;
        // the numbers by hand (a preset they happen to equal shows as that preset, else CUSTOM)
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PAD PICTURE cycles AUTO, XBOX, PLAYSTATION, NINTENDO
        case kPadPicture:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(PadPicture() + delta, 4));
            break;
        case kAnalogFeel:
        {
            const s32 cur = AnalogFeel();
            const s32 next = cur >= 4 ? (delta < 0 ? 3 : 0) : Wrap(cur + delta, 4);
            gRegistry.Set_Screen_Setting(ScreenName(kSteerDead), kFeelDead[next]);
            gRegistry.Set_Screen_Setting(ScreenName(kSteerCurve), kFeelCurve[next]);
            break;
        }
        case kSteerDead:
            gRegistry.Set_Screen_Setting(ScreenName(id), kSteerDeads[Wrap(IndexIn(kSteerDeads, kNumSteerDeads, SteerDead()) + delta, kNumSteerDeads)]);
            break;
        case kSteerCurve:
            gRegistry.Set_Screen_Setting(ScreenName(id), kSteerCurves[Wrap(IndexIn(kSteerCurves, kNumSteerCurves, SteerCurve()) + delta, kNumSteerCurves)]);
            break;
        case kPedalCurve:
            gRegistry.Set_Screen_Setting(ScreenName(id), kPedalCurves[Wrap(IndexIn(kPedalCurves, kNumPedalCurves, PedalCurve()) + delta, kNumPedalCurves)]);
            break;
        case kHudScale:
            sHudScale = Clamp(HudScalePercent() + delta * 10, kMinHudScale, kMaxHudScale);
            gRegistry.Set_Screen_Setting(ScreenName(id), sHudScale);
            RefreshHud();
            break;
        case kMinimapSkin:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(MinimapSkin() + delta, kNumMinimapSkins));
            break;
        // reG2-3D: GitHub #134: MINIMAP SIZE and MINIMAP ZOOM in steps of 10 %
        case kMinimapScale:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(MinimapScalePercent() + delta * 10, kMinMinimapPercent, kMaxMinimapScale));
            break;
        case kMinimapZoom:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(MinimapZoomPercent() + delta * 10, kMinMinimapZoom, kMaxMinimapZoom));
            break;
        // reG2-3D: HUD STYLE
        case kHudStyle:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(HudStyle() + delta, kNumHudStyles));
            break;
        // reG2-3D (turn 1047): QUALITY; AUTO chosen again measures the device at the next start
        case kDeviceQuality:
            PortDeviceTier::SetSetting(Wrap(PortDeviceTier::Setting() + delta, PortDeviceTier::kSettingCount));
            break;
        // reG2-3D: RENDER SCALE, at once (the 3D pass makes its target again)
        case kRenderScale:
        {
            const s32 first = RenderScaleHasAuto() ? 0 : 1;
            const s32 percent = first && !RenderScalePercent() ? 100 : RenderScalePercent();
            s32 i = first;
            while (i < kNumRenderScales - 1 && kRenderScales[i] != percent)
            {
                i++;
            }
            gRegistry.Set_Screen_Setting(ScreenName(id), kRenderScales[first + Wrap(i - first + delta, kNumRenderScales - first)]);
            break;
        }
        // reG2-3D (turn 1011): MENU STYLE
        case kMenuStyle:
            gRegistry.Set_Screen_Setting(ScreenName(id), Screen(id) ? 0 : 1);
            break;
        // reG2-3D (turn 779): RETICLE
        case kReticle:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap((ReticleGta3() ? 1 : 0) + delta, 2));
            break;
        case kSafeArea:
            sSafeArea = Clamp(SafeAreaPercent() + delta, 0, kMaxSafeArea);
            gRegistry.Set_Screen_Setting(ScreenName(id), sSafeArea);
            RefreshHud();
            break;
        case kTouchControls:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(TouchControls() + delta, 3));
            break;
        case kTouchSteer: // reG2-3D (turn 1227)
            gRegistry.Set_Screen_Setting(ScreenName(id), TouchSteerButtons() ? 0 : 1);
            break;
        case kTouchSize:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(Clamp(Screen(id), kMinTouchSize, kMaxTouchSize) / 10 * 10 + delta * 10,
                                                               kMinTouchSize, kMaxTouchSize));
            break;
        case kTouchOpacity:
            gRegistry.Set_Screen_Setting(ScreenName(id),
                                         Clamp(Clamp(Screen(id), kMinTouchOpacity, kMaxTouchOpacity) / 10 * 10 + delta * 10,
                                               kMinTouchOpacity, kMaxTouchOpacity));
            break;
        // reG2-3D (turn 741): CONTROLS cycles CLASSIC -> TWIN STICK -> HYBRID.
        case kControls:
            sTwinStick = Wrap(ControlsMode() + delta, kNumControls);
            gRegistry.Set_Screen_Setting(ScreenName(id), sTwinStick);
            break;
        case kLighting:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(Clamp(Screen(id), 0, kNumLightings - 1) + delta, kNumLightings));
            Init_FrameRateLightingAndExplodingScores();
            break;
        case kDayLength:
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the cycle's hour is kept across a length change
            PortDayNight::KeepHour();
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(DayLength() + delta, kMinDayLength, kMaxDayLength));
            break;
        case kWeatherKind:
            gRegistry.Set_Screen_Setting(ScreenName(id), Wrap(WeatherKind() + delta, kNumWeatherKinds));
            break;
        case kWeatherFog:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(WeatherFog() + delta * 5, 0, 100));
            break;
        case kStartTime:
            gRegistry.Set_Screen_Setting(ScreenName(id), Clamp(StartTime() + delta, 0, 23));
            PortDayNight::ForgetSavedHour();
            break;
        default:
            gRegistry.Set_Screen_Setting(ScreenName(id), Screen(id) ? 0 : 1);
            // reG2-3D: BLOOD has its own case now; only EXPLODING SCORES needs the refresh here
            if (id == kExplodingScores)
            {
                Init_FrameRateLightingAndExplodingScores();
            }
            else if (id != kUpdateCheck)
            {
                ApplyRenderOptions();
            }
            break;
    }
}
} // namespace PortSettings

Fix16 PortCameraZoom(Fix16 zoom)
{
    if (bStartNetworkGame)
    {
        return zoom * PortSettings::sNetworkZoomFactor; // the server's, for every player (port/docs/netcode.md)
    }
    if (const PortStepInput::Step* pStep = PortStepInput::Playing()) // reG2-3D: the box it was played with
    {
        return zoom * PortSettings::ZoomFactor(pStep->mZoom);
    }
    PortSettings::Zoom();
    return zoom * PortSettings::sZoomFactor;
}

void PortSetNetworkCameraZoom(s32 step)
{
    PortSettings::sNetworkZoomFactor = PortSettings::ZoomFactor(step);
}

// The camera decides where traffic spawns: a network game's ends and a replay's recording must have the same.
s32 PortCarCamera()
{
    if (const PortStepInput::Step* pStep = PortStepInput::Playing()) // reG2-3D
    {
        return pStep->mCarCamera;
    }
    return bStartNetworkGame || PortSaves::Replaying() ? kPortCarCameraOriginal : PortSettings::CarCamera();
}

Fix16 PortCarCameraZoom(Fix16 zoom)
{
    if (const PortStepInput::Step* pRecorded = PortStepInput::Playing()) // reG2-3D
    {
        const s32 step = PortSettings::Clamp(pRecorded->mZoom + pRecorded->mCarZoom, PortSettings::kMinZoom, PortSettings::kMaxZoom);
        return pRecorded->mCarZoom ? zoom * PortSettings::ZoomFactor(step) / PortSettings::ZoomFactor(pRecorded->mZoom) : zoom;
    }
    if (bStartNetworkGame || PortSaves::Replaying() || !PortSettings::CarZoom())
    {
        return zoom;
    }
    const s32 step = PortSettings::Clamp(PortSettings::Zoom() + PortSettings::CarZoom(), PortSettings::kMinZoom, PortSettings::kMaxZoom);
    return zoom * PortSettings::ZoomFactor(step) / PortSettings::sZoomFactor;
}
