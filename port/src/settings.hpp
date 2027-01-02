// The settings both option menus show (frontend pages and in-game pause menu): their names, the
// text of their values, and changing them (stored in the registry, applied at once where possible).
#pragma once

#include "types.hpp"
#include <stddef.h>

namespace PortSettings
{
enum Id
{
    kSfxVolume,
    kMusicVolume,
    k3dSound,
    kTextSpeed,
    kLanguage,
    kFullScreen,
    kBrightness,
    kLighting,
    kExplodingScores,
    kFrameLimit,
    kTrueColour,
    kBloom,
    kPerPixelLighting,
    kHeadlights,
    kVsync,
    kDisplayMode,
    kZoom,
    kHudScale,
    kSafeArea,
    kLightEffects,
    kTextureFilter,
    // reG2-3D (docs-3d/STATUS-3D.md, turn 540): FONTS: the game's fonts rebuilt as outline faces (NEW) or its
    // original pixel text (ORIGINAL)
    kFontStyle,
    kAntiAliasing,
    kShadows,
    kPreset,
    kDayLength,
    kStartTime,
    kClock,
    kControls,
    kAimCamera,
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's CHASE CAMERA option
    kFollowCamera,
    kStrafeAnimation,
    kVibration,
    // reG2-3D (turn 848): DUALSENSE: the DualSense adaptive trigger effects (haptics.cpp), a preference beside VIBRATION
    kDualSense,
    kBlood,
    kUpdateCheck,
    kShowFps,
    kSaving, // turn 1214: SAVING, one of SaveSystem: AUTOSAVE and SAVE ANYWHERE were two switches, both on
    kRetry,
    kKfRespawn,
    kInfiniteLives,
    kAmbientOcclusion,
    kFireEffects,
    kCrosshair,
    kMinimap,
    kMinimapOnly,
    kMinimapSkin,
    kCarCamera,
    kCarZoom,
    kTouchControls,
    kTouchSize,
    kTouchOpacity,
    kTouchSteer, // reG2-3D (turn 1227): a slider or two arrow buttons
    kAspectRatio,
    kGunEffects,
    kBloodEffects,
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's SHADERS, RENDERER and 3D VIEW options
    kShaders3D,
    kView3D,
    kRenderer3D,
    // reG2-3D (turn 1011): PATH TRACING, light by traced rays in the VULKAN renderer (off by default)
    kPathTracing,
    // reG2-3D: the HUD's style, the original GTA2 one or the GTA San Andreas one (port/src/hud_sa.cpp)
    kHudStyle,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT with a stamina bar and JUMP ASSIST (port/src/playextras.cpp)
    kSprint,
    kJumpAssist,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE: KEEP BODIES, BIGGER POOLS, LONGER BLOOD and FOOTPRINTS (port/src/gore.cpp)
    kKeepBodies,
    kBigPools,
    kLongBlood,
    kFootprints,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's camera extras: CAMERA DISTANCE, DISTANCE AT SPEED, LOOK AHEAD
    kCamDistance,
    kSpeedDistance,
    kLookAhead,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER: the whole weather simulation on or off (port/src/weather.cpp)
    kWeather,
    kWeatherKind, // turn 1156: the one weather that stays while DYNAMIC WEATHER is off
    kWeatherFog,  // turn 1159: and its fog, percent
    // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM, the pointer's heading on foot with CLASSIC controls
    kMouseAim,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS: SCORCH MARKS, DEBRIS, BLAST CLOUD (port/src/blastextras.cpp)
    kScorchMarks,
    kDebris,
    kBlastCloud,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL on/off and its slow motion (port/src/weapon_wheel.cpp)
    kWeaponWheel,
    kWheelSlow,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL and MIXTAPE (port/src/radio_dial.cpp, port/src/mixtape.cpp)
    kRadioDial,
    kRadioStyle,
    kRadioRemember,
    kRadioOff,
    kMixtapeSource,
    kMixtapeOrder,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL (compat/src/pad.cpp): the steering's dead zone and
    // curve, the pedals' curve and the preset that sets them
    kAnalogFeel,
    kSteerDead,
    kSteerCurve,
    kPedalCurve,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH, the fists with a weapon drawn (port/src/punch.cpp)
    kPunch,
    // reG2-3D: MOTION BLUR in the 3D view (port/3D/pass3d.cpp: PostValues::mBlur)
    kMotionBlur,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PAD PICTURE: the GAMEPAD LAYOUT page's pad (port/src/pad_layout.cpp)
    kPadPicture,
    // reG2-3D: GitHub #134 (MINIMAP's own size and zoom) and #218/#161 (SPEEDOMETER, DAMAGE FLASH), HUD group
    kMinimapScale,
    kMinimapZoom,
    kSpeedometer,
    kDamageFeedback,
    // reG2-3D (turn 779): RETICLE: the classic GTA2 ring or the GTA III-style crosshair (port/renderer/gbh_api.cpp)
    kReticle,
    // reG2-3D (turn 806): the 3D view's aiming: AIM ASSIST, its RANGE, LEAD, the shoulder AIM VIEW and 3D SHOTS
    // (port/3D/frame3d.cpp, port/src/shot3d.cpp)
    kAimAssist,
    kAimAssistRange,
    kAimLead,
    kAimView,
    kShot3D,
    // reG2-3D (turn 831): BULLET MAGNET — the player's shots on a locked body steer onto it in flight (shot3d.cpp)
    kBulletMagnet,
    // reG2-3D (upstream issue #278): AIMED SHOTS — the player's shots do not drift with his walk (twin_stick.cpp)
    kAimedShots,
    // reG2-3D (turn 993): SEUKO MOD (port/src/modmenu.cpp): the mod menu on/off and its native cheats' master switch
    kSeukoMod,
    kSeukoCheats,
    // reG2-3D: VEHICLE HANDLING: the original's or MODERN (port/src/driving.cpp)
    kHandling,
    // reG2-3D (turn 1011): MENU STYLE: NEW (the shared shell of menu_shell.hpp) or CLASSIC (the menus as before)
    kMenuStyle,
    // reG2-3D (turn 1047): QUALITY — a phone's quality tier, AUTO from the device's measurement (port/3D/device_tier.cpp)
    kDeviceQuality,
    // reG2-3D (turn 1050): ANALOGUE WALK — the left stick's travel sets the pace on foot (port/src/playextras.cpp)
    kAnalogWalk,
    // reG2-3D: INVERT Y — the right stick's camera pitch in the 3D view (port/3D/frame3d.cpp), and PEDALS — the pad's
    // gas and brake on the triggers or the face buttons (compat/src/pad.cpp)
    kInvertY,
    kPedals,
    // reG2-3D: RENDER SCALE — the 3D picture's size, of the frame (port/3D/pass3d.cpp)
    kRenderScale,
    // reG2-3D (turn 1065): CHARACTER MODEL — the player in 3D: CLASSIC in the vest, NEW in the jacket (port/3D/ped_looks.hpp)
    kOutfit,
    // reG2-3D (PLAN-VR): the headset and how its controllers turn, reload and keep the view easy (port/vr/)
    kVrTurn,
    kVrReload,
    kVrComfort,
    // reG2-3D (PLAN-VR, turn 1104): the VIRTUAL REALITY page's others
    kVrHeight,
    kVrTurnSpeed,
    kVrMoveHand,
    kVrSticks,
    kVrRoomWalk,
    kVrCarry,
    kVrHolster,
    kVrGrip,
    kVrCollision,
    kVrBlows,
    kVrSteer,
    kVrRumble,
    kVrHudSize,
    kVrHudAway,
    // reG2-3D (turn 1108): the EFFECTS page's PEOPLE group (port/3D/ped_physics.hpp)
    kRagdoll,
    kBodyPhysics,
    // reG2-3D (PLAN-VR, turn 1116): how far the steering wheel in the hands turns
    kVrWheelTurn,
    // reG2-3D (PLAN-VR, turn 1119): where the picture of what is looked at shows
    kVrLookedAt,
    // reG2-3D (PLAN-VR, turn 1124): where the headset sees the game from
    kVrView,
    // reG2-3D (turn 1155): what is seen from above: the game's sprites or the 3D models
    kTopDownLook,
    // reG2-3D (PLAN-VR, turn 1164): the play about the steering wheel's middle
    kVrWheelDead,
    // reG2-3D (PLAN-VR, turn 1165): where the game's messages show in the first-person view
    kVrMessages,
    // reG2-3D (turn 1167): the eye views' effects as particles (port/3D/particles3d.hpp) or as the game's sprites
    kParticleEffects,
    kCount,
    // Group titles in the pages' lists: the settings after one, up to the next, are under it.
    kSavesGroup,
    kDifficultyGroup,
    kTimeOfDayGroup,
    kLightingGroup,
    kImageGroup,
    kScreenGroup,
    kViewGroup,
    kHudGroup,
    kTouchGroup,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and JUMP ASSIST's own group in the ADVANCED page
    kPlayGroup,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's own group, moved to the ADVANCED page
    kGoreGroup,
    // reG2-3D: the EFFECTS page's EXPLOSIONS group (SCORCH MARKS, DEBRIS, BLAST CLOUD)
    kExplosionGroup,
    // reG2-3D: the CAMERA page's groups (CAMERA, 3D CAMERA)
    kCameraGroup,
    kCamera3DGroup,
    // reG2-3D: the WORLD page's WEATHER group
    kWeatherGroup,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the SOUND page's RADIO group (the RADIO DIAL and MIXTAPE)
    kRadioGroup,
    // reG2-3D (turn 806): the CONTROLS page's AIMING and PAD groups, the DISPLAY page's MINIMAP group
    kAimGroup,
    kPadGroup,
    kMinimapGroup,
    // reG2-3D (turn 993): the GAME page's SEUKO MOD group (the mod menu and its native cheats)
    kSeukoGroup,
    // reG2-3D (PLAN-VR): the VIRTUAL REALITY page's groups
    kVrMoveGroup,
    kVrHandsGroup,
    // reG2-3D (turn 1108): the EFFECTS page's PEOPLE group (RAGDOLL, BODY PHYSICS)
    kPeopleGroup,
    kGroupsEnd,
};

// reG2-3D: the settings of each options page, in their order, with their group titles. The subpages (PLAYER, WORLD on
// GAME; EFFECTS on GRAPHICS; KEYBINDINGS on CONTROLS) are opened by a row at the bottom of the page they belong to.
extern const Id kGameSettings[];
extern const s32 kNumGameSettings;
// reG2-3D: the GAME page's PLAYER subpage: PLAY and BLOOD & GORE
extern const Id kPlayerSettings[];
extern const s32 kNumPlayerSettings;
// reG2-3D (turn 993): the CONTROLS page's AIMING subpage, and (SDL) the DISPLAY page's MINIMAP subpage
extern const Id kAimingSettings[];
extern const s32 kNumAimingSettings;
#if defined(GTA2_PORT_SDL)
extern const Id kMinimapSettings[];
extern const s32 kNumMinimapSettings;
// reG2-3D (turn 997): the CONTROLS page's GENERAL and PAD subpages
extern const Id kGeneralSettings[];
extern const s32 kNumGeneralSettings;
extern const Id kPadSettings[];
extern const s32 kNumPadSettings;
#endif
extern const Id kGraphicsSettings[];
extern const s32 kNumGraphicsSettings;
// reG2-3D: the GRAPHICS page's EFFECTS subpage: post effects and EXPLOSIONS
extern const Id kEffectsSettings[];
extern const s32 kNumEffectsSettings;
// reG2-3D: the GAME page's WORLD subpage: TIME OF DAY and WEATHER
extern const Id kWorldSettings[];
extern const s32 kNumWorldSettings;
// reG2-3D: the CAMERA page: 3D view and camera settings
extern const Id kCameraSettings[];
extern const s32 kNumCameraSettings;
extern const Id kVrSettings[]; // reG2-3D (PLAN-VR)
extern const s32 kNumVrSettings;
extern const Id kDisplaySettings[];
extern const s32 kNumDisplaySettings;
extern const Id kSoundSettings[];
extern const s32 kNumSoundSettings;

// The port's menu texts in the language of the loaded text table, from their English text.
const wchar_t* Translate(const wchar_t* pEnglish);
// The same for a text formatting the number n: its plural form for n where the translation has them.
const wchar_t* TranslatePlural(const wchar_t* pEnglish, s32 n);
// A translated text's length at most (plural forms together); longer ones are cut.
const size_t kMaxText = 200;
// swprintf into pOut, cut to its size.
void Format(wchar_t* pOut, size_t size, const wchar_t* pFormat, ...);

// data\<code>.gxt is there: the 2004 freeware has only English and Spanish.
bool LanguageInstalled(char code);

bool IsGroup(Id id);
// In English, as the key to Translate; a group's title.
const wchar_t* Name(Id id);
// pOut holds kValueLength characters.
const size_t kValueLength = 96;
void Value(Id id, wchar_t* pOut);
// The numeric settings, shown as sliders: false for the others.
bool Range(Id id, s32* pMin, s32* pMax, s32* pValue);
// The setting another one only works with, kCount if none.
Id Requirement(Id id);
// False while the setting's requirement is off: the menu shows it greyed and doesn't change it, and its
// stored value is kept.
bool Enabled(Id id);
// Whether its row is on the page at all just now.
bool Listed(Id id);
// Changing the language reloads the text table and lays the frontend's or the HUD's texts out again.
void Change(Id id, s32 delta);

// Car headlight beams, and the other added lights (lights.hpp), with the dusk and pixel lighting.
bool Headlights();
bool LightEffects();
// AMBIENT OCCLUSION (ambient_occlusion.hpp).
bool AmbientOcclusion();
// FIRE EFFECTS: HEAT HAZE (heat_haze.hpp), smoke and embers (fire_smoke.hpp).
bool FireEffects();
// GUN EFFECTS: gun smoke after long bursts and spent casings (gun_fx.hpp).
bool GunEffects();
bool ParticleEffects(); // reG2-3D (turn 1167)
// reG2-3D: MOTION BLUR in the 3D view (REG2_3D_NOMOTIONBLUR / REG2_3D_MOTIONBLUR still win over it).
bool MotionBlur();
// reG2-3D (port/3D/shader/post.frag.glsl, turn 586): the 3D view's post bloom level (the BLOOM option, 0..5) and
// FXAA (the ANTI-ALIASING option: any sample count means the 3D post anti-aliases its picture).
s32 Bloom();
bool AntiAliasing();
// BLOOD EFFECTS: blood on cars, bloody tyre tracks and footprints, bullet stains (blood_effects.hpp).
bool BloodEffects();

// LIGHTING's DAY-NIGHT CYCLE (day_night.hpp), its CYCLE LENGTH in minutes and its START TIME, the hour a
// level starts at (a saved game at its saved hour).
bool DayNightCycle();
s32 DayLength();
s32 StartTime();
// CLOCK: the cycle's hour on the HUD.
bool Clock();

// HUD SCALE: 1 for the original's size.
f32 HudScale();
// reG2-3D: HUD STYLE: NEW draws the GTA San Andreas style HUD (hud_sa.hpp), CLASSIC the original GTA2 one.
// HYBRID (2) is CLASSIC in the top-down view and NEW in the 3D view: HudStyleNew answers for the view on now.
s32 HudStyle();
bool HudStyleNew();
// reG2-3D (turn 1011): MENU STYLE: NEW draws the main menu, the options and the pause menu in one shared layout
// (menu_shell.hpp, menu_modern.inl), CLASSIC the menus as they were before it. REG2_3D_MENUSTYLE=0/1 overrides.
bool MenuStyleNew();
// reG2-3D (docs-3d/STATUS-3D.md, turn 540): FONTS: NEW (the default) draws every text from the game's fonts rebuilt
// as outline faces, ORIGINAL the game's own pixel text; port/renderer/gbh_api.cpp follows it (REG2_3D_FONTHD still
// overrides).
bool FontFaces();

// MINIMAP: a map of the streets around the player in a corner of the HUD (minimap.hpp).
bool Minimap();
// MINIMAP ONLY: with MINIMAP, the game's arrows round the player hidden, phones and targets on the minimap alone.
bool MinimapOnly();
// MINIMAP STYLE: the minimap's skin, an index of PortMinimap's kSkins (0 the police scanner, 1 the round radar).
s32 MinimapSkin();
// reG2-3D: MINIMAP SIZE and MINIMAP ZOOM in percent (GitHub #134): the minimap's own scale apart from HUD SCALE and
// how much more of the map it shows (100 the game's own)
s32 MinimapScalePercent();
s32 MinimapZoomPercent();
// reG2-3D: SPEEDOMETER (GitHub #218) and DAMAGE FLASH (GitHub #161): the speed in a vehicle and a red pulse at the
// screen's edges when the player is hit (port/src/hud_sa.cpp, both HUD styles)
bool Speedometer();
bool DamageFlash();

// reG2-3D (turn 741): CONTROLS: 0 CLASSIC, 1 TWIN STICK, 2 HYBRID (twin_stick.hpp). The mode as stored and the two behaviours:
// TWIN STICK alone, and HYBRID (keyboard and mouse: MOUSE AIM; gamepad: TWIN STICK, port/src/twin_stick.cpp).
s32 ControlsMode();
bool TwinStick();
// CAMERA ZOOM, CAR ZOOM and CAR CAMERA, for a replay (step_input.hpp).
void CameraOptions(s32* pZoom, s32* pCarZoom, s32* pCarCamera);
// reG2-3D (turn 741): HYBRID controls (keyboard and mouse: MOUSE AIM; gamepad: TWIN STICK).
bool Hybrid();
// AIM CAMERA: with TWIN STICK, the view leads along the aim.
bool AimCamera();
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's CHASE CAMERA option
// The 3D view's camera follows the player's vehicle (3D only).
bool FollowCamera();
// STRAFE ANIMATION: with TWIN STICK, the legs follow the walk rather than the aim.
bool StrafeAnimation();
// reG2-3D: VEHICLE HANDLING is MODERN (port/src/driving.cpp), not the original's.
bool ModernHandling();
bool Crosshair();
// reG2-3D (turn 779): RETICLE: the GTA III-style crosshair (true) or the classic ring (false).
bool ReticleGta3();
// reG2-3D (turn 806): AIM ASSIST (the pad's lock on a body in the 3D view), AIM ASSIST RANGE (0 CLOSE, 1 NORMAL,
// 2 FAR: the lock and keep cone and reach scaled 0.7 / 1.0 / 1.4) and AIM LEAD (the shot led at a moving body).
bool AimAssist();
s32 AimAssistRange();
bool AimLead();
// reG2-3D (turn 806): AIM VIEW: the shoulder camera while aiming in the 3D view (frame3d.cpp's sAimCam).
bool AimView();
// reG2-3D (turn 806): 3D SHOTS: the player's shots on foot in the TPP view climb to the target's level
// (port/src/shot3d.cpp).
bool Shot3D();
// reG2-3D (turn 831): BULLET MAGNET: a shot at the aim assist's locked body steers onto it in flight and reaches it
// (port/src/shot3d.cpp).
bool BulletMagnet();
// reG2-3D (upstream issue #278): AIMED SHOTS: the player's shots and flames go where he aims, however he walks
// (port/src/twin_stick.cpp).
bool AimedShots();
// reG2-3D (upstream issue #284): Enter on DISPLAY MODE while a new mode is on trial keeps it. True if it did.
bool ConfirmDisplayMode(Id id);
// reG2-3D (turn 993): SEUKO MOD (port/src/modmenu.cpp): the mod menu (F11) in game, and whether its NATIVE CHEATS page
// may set the game's cheat flags (OFF clears them and keeps them clear).
bool SeukoMod();
bool SeukoCheats();
// The options behind two of those flags, which the menu's reset puts back: BLOOD (not NO BLOOD) and EXPLODING SCORES.
bool BloodOption();
bool ExplodingScoresOption();
// reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM: with CLASSIC controls the player on foot in the 2D view faces
// the mouse pointer (twin_stick.cpp).
bool MouseAim();
// reG2-3D (turn 844, turn 848): VIBRATION: the gamepad shakes as the player is hit, in explosions and in crashes
// (rumble.hpp) and on rough ground while driving (haptics.hpp); DUALSENSE: the adaptive trigger effects (haptics.hpp).
bool Vibration();
bool DualSense();

// CHECK FOR UPDATES: the start menu shows a newer release (options_menu.hpp).
bool UpdateCheck();

// SHOW FPS: the frames drawn per second in a corner of the HUD (frame_loop.hpp).
bool ShowFps();

// Turn 1214: SAVING: what writes a save beside the church. Turn 1225: one system: AUTOSAVE has the pause menu's SAVE GAME too, as
// both switches on had before 1214; SAVE ANYWHERE is SAVE GAME alone. Saves of either kind can always be loaded.
enum SaveSystem
{
    kSaveChurch,   // the church alone, as the original
    kSaveAuto,     // AUTOSAVE, and SAVE GAME
    kSaveAnywhere, // SAVE ANYWHERE: SAVE GAME, no autosaves
};
// AUTOSAVE: a save after each job and on quitting, beside the church's (autosave.hpp).
bool Autosave();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the pause menu's SAVE GAME into one of ten slots: with AUTOSAVE and with SAVE ANYWHERE.
bool SaveAnywhere();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT (hold to run 1.4 x until the stamina bar runs out) and JUMP ASSIST.
bool Sprint();
bool JumpAssist();
// reG2-3D (turn 1050): ANALOGUE WALK: a stick pushed part of its way walks, pushed all the way runs.
bool AnalogWalk();
// reG2-3D (turn 1065): CHARACTER MODEL: true for NEW (the jacket), false for CLASSIC (the vest of his sprite).
bool HeroJacket();
// reG2-3D: INVERT Y (the pad's right stick alone) and PEDALS: true for FACE BUTTONS
bool InvertY();
bool FacePedals();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE (gore.hpp): dead bodies stay while the player is near, the share of
// pools of blood drawn bigger in percent, pools that last twice as long and dry to a stain, and who footprints.
bool KeepBodies();
// reG2-3D (turn 1108): the 3D view's bodies fall by their own weight; the living lean and give with their own movement
bool Ragdoll();
bool BodyPhysics();
s32 BigPools();
bool LongerBlood();
s32 Footprints();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): CAMERA DISTANCE (the 3D boom in percent, 60 to 200), DISTANCE AT SPEED and
// LOOK AHEAD in a car (cameraextras.hpp).
s32 CameraDistance();
bool SpeedDistance();
bool LookAhead();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER (weather.hpp): the whole weather simulation on or off (sun,
// clouds, rain, thunderstorms, fog — all chosen and blended by the simulation itself).
bool Weather();
// The weather that stays while that is off: 0 a clear sky .. 6 a thunderstorm, the order of the simulation's stages.
s32 WeatherKind();
// And how much fog lies in it, 0..100.
s32 WeatherFog();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS (blastextras.hpp): SCORCH MARKS on/off, the DEBRIS
// amount (0 OFF, 1 FEW, 2 MANY) and the BLAST CLOUD style (0 OFF, 1 COLUMN, 2 MUSHROOM, 3 PLUME, 4 RANDOM).
bool ScorchMarks();
s32 Debris();
s32 BlastCloud();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEAPON WHEEL on/off and WHEEL SLOW MOTION (a quarter of the speed while
// the wheel is up, single player) (weapon_wheel.hpp).
bool WeaponWheel();
bool WheelSlow();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL on/off (radio_dial.hpp), its style (0 KNOB, 1 LIST),
// REMEMBER RADIO STATION and TURN RADIO OFF (a station after MIXTAPE) (radio_dial.cpp, mixtape.cpp).
bool RadioDial();
s32 RadioStyle();
bool RadioRemember();
bool RadioOff();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): MIXTAPE's source (-1 every album, 0.. an album) and order (0 ALBUMS,
// 1 SHUFFLE) (mixtape.hpp).
s32 MixtapeSource();
s32 MixtapeOrder();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): ANALOGUE FEEL (compat/src/pad.cpp): the preset (0 ORIGINAL, 1 SMOOTH,
// 2 SNAPPY, 3 HEAVY, 4 CUSTOM), the steering's dead zone in percent (4..20, even) and its curve in tenths (10..30),
// the pedals' curve in tenths (10..24).
s32 AnalogFeel();
s32 SteerDead();
s32 SteerCurve();
s32 PedalCurve();
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH (punch.hpp): attack with the fists even with a weapon drawn, on foot.
bool Punch();
// reG2-3D (PLAN-VR): VR TURN (0 steps of 30 degrees, 1 of 45, 2 smooth), VR RELOAD (PortVR::ReloadMode) and
// VR COMFORT (port/vr/vr_play.cpp).
s32 VrTurn();
s32 VrReload();
s32 VrComfort(); // 0 off, 1 light, 2 strong
s32 VrHeight();  // centimetres
s32 VrTurnSpeed(); // 1..3
bool VrMoveHand(); // the left hand leads the walk, not the head
bool VrStickRight(); // the right stick walks
bool VrRoomWalk();
s32 VrCarry();   // 0 the one gun of the holster, 1 all on the body
s32 VrHolster(); // 0 on the back, 1 at the hip
bool VrGripHold(); // the gun is in the hand only while it is squeezed
bool VrCollision();
bool VrBlows();
s32 VrSteer();   // 0 the wheel in the hands, 1 the stick
s32 VrWheelTurn(); // degrees from the middle to the stop
s32 VrWheelDead(); // degrees about the middle that steer nothing
s32 VrRumble();  // percent
s32 VrHudSize(); // percent
s32 VrHudAway(); // tenths of a metre
s32 VrView(); // the headset's view: 0 from the eyes, 1 behind the back, 2 from above
void SetVrView(s32 view);
bool TopDownModels(); // the view from above shows the 3D models, not the game's sprites
bool VrMessagesAhead(); // the first-person view's messages hang ahead of the player, not at the left wrist
s32 VrLookedAt(); // the picture of what is looked at: 0 at the thing, 1 on the wrist, 2 off
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PAD PICTURE (pad_layout.hpp): 0 AUTO (the pad at hand), 1 XBOX,
// 2 PLAYSTATION, 3 NINTENDO.
s32 PadPicture();

// RETRY JOBS: a checkpoint before each job and kill frenzy, to go back to after a failure (retry.hpp).
bool Retry();

// FRENZY RESPAWN: a failed kill frenzy comes back on the map (retry.hpp).
bool KfRespawn();

// INFINITE LIVES: dying costs no life, so no GAME OVER, through the game's do_infinite_lives debug flag.
bool InfiniteLives();
// The flag from the setting or the registry's debug setting, from the latter alone for an attract demo.
void ApplyInfiniteLives(bool demo);

// What the setting does, or its value where that is not plain, on two lines at most under the page; NULL if
// nothing. A setting with help has it for every value.
const wchar_t* Help(Id id);

// TOUCH CONTROLS (touch_controls.hpp): 0 AUTO, shown while the touch screen is the input in use, 1 ON, 2 OFF; their
// SIZE (1 the usual) and OPACITY (0 to 1).
s32 TouchControls();
f32 TouchSize();
f32 TouchOpacity();
bool TouchSteerButtons(); // reG2-3D (turn 1227): a vehicle is steered with two arrow buttons, not with the slider

// SAFE AREA: the part of the screen's width or height kept clear at each edge, 0 to 0.1.
f32 SafeArea();

// FRAME LIMIT: frames drawn per second, 30 the original's pacing, 0 no limit.
s32 MaxFps();
// reG2-3D: whether the frame loop and the menu follow a phone's rules (Android, or REG2_3D_PHONERULES=1 on a desktop).
bool PhoneRules();
// reG2-3D: RENDER SCALE in percent of the frame (50, 75, 100), 0 where nothing pins it (a phone's AUTO; a desktop's 100 %).
s32 RenderScalePercent();

// The renderer's options from the registry, at start-up.
void ApplyRenderOptions();

// reG2-3D (turn 830): the first start's styles (welcome.hpp), both drawing a frame per screen refresh. Each is the MODE
// table's column (port/src/settings.cpp): CLASSIC, the original game, or RE-G2, the port's own defaults — its HUD,
// hybrid controls, the day-night cycle, AUTOSAVE, RETRY JOBS, FRENZY RESPAWN. INFINITE LIVES off in both.
enum Style
{
    kClassicStyle,
    kReG2Style, // reG2-3D (turn 830): RE-G2, the port's own set (the old ENHANCED)
};
void ApplyStyle(Style style);
} // namespace PortSettings
