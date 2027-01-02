#include "frame3d.hpp"
#include "env_switch.hpp"
#include "xr_session.hpp"
#include "vr_play.hpp"
#include "frame_loop.hpp"
#include "lights.hpp"
#include "Light.hpp"

#include "frame_lights.hpp"
#include "models3d_draw.hpp"
#include "../src/opening.hpp"
#include "../src/interpolation.hpp"
#include "ped_clips.hpp"
#include "ped_looks.hpp"
#include "../compat/src/port_platform.hpp"
#include "debug3d.hpp"
#include "device_tier.hpp"
#include "settings.hpp"
#include "ambient_occlusion.hpp"
// reG2-3D (turn 806): 3D SHOTS — the shot's z and climb, for the tracer
#include "../src/shot3d.hpp"
#include "../src/twin_stick.hpp"
#include "gun_swing.hpp"
#include "radar3d.hpp"
#if defined(GTA2_TOUCH_CONTROLS)
#include "../src/touch_controls.hpp"
#endif
// reG2-3D (turn 1013): the touch controls are on the screen (a build without them: never).
static bool TouchShown()
{
#if defined(GTA2_TOUCH_CONTROLS)
    return PortTouch::Shown();
#else
    return false;
#endif
}
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's BIGGER POOLS (port/src/gore.cpp)
#include "../src/gore.hpp"
// reG2-3D: a traffic driver looks the same at the wheel and thrown out of the car
#include "../src/traffic_driver.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): CAMERA DISTANCE, DISTANCE AT SPEED and LOOK AHEAD (port/src/cameraextras.cpp)
#include "../src/cameraextras.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER's fog wisps in the 3D view (port/src/weather.cpp)
#include "../src/weather.hpp"
// reG2-3D (turn 626): the shared effect particle layer (PortParticles).
#include "particles3d.hpp"
#include "../src/blastextras.hpp"
#include "../src/fire_smoke.hpp"
#include "../src/particles.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL's knob takes the right stick (port/src/radio_dial.cpp)
#include "../src/radio_dial.hpp"
#include "../src/weapon_wheel.hpp"
#include "lighting3d.hpp"
#include "options3d.hpp"

#include "asset_pack.hpp"
#include "models3d.hpp"
#include "pass3d.hpp"
#include "world3d.hpp"
#include "adaptive3d.hpp"
#include "cull3d.hpp"
#include "world3d_capture.hpp"
#include "tdsprites_api.hpp"
#include "scene_shader.hpp"
#include "shader_common.hpp"

#include "world3d_bake.hpp"
#include "testapi.hpp"

#include "../src/pause_menu.hpp"
#include "../src/photo_mode.hpp"
// reG2-3D (turn 778): the MAP picture is made from the world this file bakes (PortMinimap::BuildWorldMap).
#include "../src/minimap.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): the loading screen's frames stay out of the top-down lighting pass.
#include "../src/loading.hpp"
#include "Camera.hpp"
#include "Game.hpp"
#include "Gang.hpp"
// reG2-3D (turn 843): the brief's HUD and the text table, for the API's `brief` test command
#include "Hud.hpp"
#include "Draw.hpp"
#include "ExplodingScore_100.hpp"
#include "TextTable.hpp"
// reG2-3D (turn 858): the level's trains, for the API's `trains` test command and the ride camera
#include "PublicTransport.hpp"
#include "Player.hpp"
#include "TextureCache.hpp"
#include "block_face.hpp"
#include "gtx_0x106C.hpp"
#include "day_night.hpp"
#include "ObjectDefinitions.hpp"
#include "Object_5C.hpp"
#include "Explosion.hpp"
#include "explosion_type.hpp"
#include "Cranes.hpp"
#include "ObjectPool.hpp"
#include "PedRefTable.hpp"
#include "enums.hpp"
#include "char_anim_state_more.hpp"
#include "objects_more.hpp"
#include "map_0x370.hpp"
#include "sprite.hpp"
#include "Weapon.hpp"
#include "WeaponManager.hpp"
#include "Particle_4C.hpp"
#include "ParticleManager.hpp"
#include "Pool.hpp"
// reG2-3D: the car door states the 3D doors open on
#include "car_door_state.hpp"
#include "CarPhysics.hpp"
#include "SpriteGrid.hpp"
#include "ped_graphic_type.hpp"
#include "Char_Pool.hpp"
#include "debug.hpp"
#include "../src/modmenu.hpp"
#include "winmain.hpp"
#include "registry.hpp"
#include "root_sound.hpp"

#include <SDL3/SDL.h>

// The window the port created (settings.cpp): relative mouse mode needs it.
SDL_Window* port_MainSDLWindow();

// The port's log (compat/src/log.cpp): LogLine's lines go to it.
void port_LogText(const char* text);

// The selftest's report is a host path, not a game path: the port's fopen redirect would look for a drive path
// that does not exist yet under the game's data folder, and a new file has none.
#undef fopen

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <memory>
#include <deque>
#include <unordered_map>
#include <utility>
#include <vector>
#include <algorithm>
#include <stdlib.h>
#include <string.h>

// The 3D provider's listener is set from here (the TPP camera, see UpdateSoundListener); declared rather than
// included so the compat header's own typedefs stay out of this translation unit's way.
void Miles3D_SetListenerPose(bool active, float x, float y, float height, float fx, float fy, float fz, float ux,
                             float uy, float uz);
bool port_Sound3DSpatial();

namespace PortFrame3D
{
// The 2D <-> 3D view change's sprite -> model change (defined with the veil below): declared here for the static
// props placed from the object pool before that point. The card's own fade out goes first, the model's fade in
// follows it after a short gap (ViewTransitionSpriteFade / ViewTransitionModelBlend).
float ViewTransitionModelBlend();
float ViewTransitionSpriteFade();
// Which car holds this attached sprite (defined with the sprite hook below): the static props placed from the object
// pool ask it before a gang badge the game hung on a car is drawn as a model.
Car* CarryingCar(const Sprite* pSprite);
// First person: how far a shot is drawn off the game's line, towards the barrel it left (defined with the tracers below).
bool ShotFromBarrel(const Sprite* pSprite, f32 at[3], f32 dir[3]);
// The HUD's card above the radar (turn 933): notes one model the 3D view draws this frame — the sprite the game drew
// it from and the box its model fills — so the crosshair's ray can pick out what the player is looking at.
static void NoteTppModel(const Sprite* pSprite, int model, float x, float y, float z, float scale, float angle);
static void NoteNotSolid(float x, float y); // PLAN-VR

namespace
{
bool sLoaded;
bool sTried;

// How far from the character the level's own lights are gathered for the 3D view, in cells: the distance a street
// lamp is drawn at. The sixty-four best of them end up in the shader, so a bigger area costs the shading nothing and
// only makes the lamps further down the street reach the picture (160 cells covers the whole camera range).
const s32 kLightReach = 220;

// The sun's box in the top-down view, in cells: the game's own camera shows about a dozen cells, plus a margin for
// a tall wall that casts its shadow in from just outside. It is the 3D view's near cascade box on purpose
// (PortPass3D::kNearShadowExtent): both views shadow their surroundings out of one box at one map size, which is
// what makes a shadow the same sharpness whichever view draws it. See PortPass3D::SetShadowExtent.
const float kTopDownShadowExtent = 32.0f;

// Ang16 counts 1440 steps to the turn; the rest of the port works in radians.
const float kAng16ToRadians = 6.28318530718f / 1440.0f;

// Framed against the reference: the body fills about half the screen, head at the middle and feet near the bottom.
// The ped is 0.40 cells tall and the vertical field of view is 1.05 rad, so that takes 0.70 of distance and an aim at
// head height (kFocusHeight 0.40) — measured, not guessed: at 0.70 / -0.10 the head lands at 50 % and the feet at 96 %.
// Solved against the reference shot (a GTA III frame: head at half the screen, feet at the bottom edge) and then
// raised the aim so the crosshair — which the game draws at the exact centre of the screen — clears the head: at
// 0.55 / 0.31 the head sat at 0.49, right under the reticle. 0.63 of distance and an aim at 0.37 put the head at
// 0.57 and the feet at 0.99: the whole body below the centre, feet on the bottom edge.
// The player's body is the same size as the pedestrians around him: the game draws its own player sprite at the
// same 0.25 cells a civilian's is drawn at (PedReferenceHeight), so making the model any smaller only put a man in
// the street who was a head shorter than the NPCs next to him. kPlayerScale stays as the one place that would make
// the player a different size, and it is 1.0.
const float kPlayerScale = 1.0f;
// Turn 869: the boom is shorter (0.78 → 0.74, ~5 % closer; the vehicle boom = this × its own 2.2 / 2.7 scale, so a
// car comes ~5 % closer too) and the on-foot view sits lower (kFootPitchRaise on top of the player's pitch:
// −0.06 → −0.02, the eye 3 cm lower, at head height instead of 7 cm over it).
const float kCameraDistance = 0.74f;
// Turn 869: a car's beam light stands this far in front of the body's nose (or behind its tail) along the beam, so
// the car never shadows its own pool with its bumper: the lamp lens is on the nose's surface, and the light at the
// lens sat inside the model.
const float kHeadlampClear = 0.10f;
const float kDefaultPitch = -0.06f;
// Turn 869: radians the on-foot camera's own pitch is raised (the view looks less down: the eye sits lower), applied
// in BuildCamera on foot only — the vehicle chase view keeps its own pitch.
// turn 899: closer and lower again on foot (user: "przybliżyć i obniżyć kamerę dla gracza"): the on-foot boom is
// kFootBoomScale × the boom (0.74 → 0.62, ~16 % closer — the vehicle boom keeps its own 2.2 / 2.7 scale, untouched)
// and the pitch raise goes 0.04 → 0.13 (the foot view pitch −0.02 → +0.07, the eye 0.475 → ~0.415 cells over the
// ground: at his shoulder instead of over his head). A slight look up from a low eye — the console third-person
// framing of the era.
// 2026-12-29: back to the reference frame, on the owner's own screenshot of GTA III (the figure's head at the middle
// of the screen, the feet at its bottom edge, the horizon level with the top of the head): the eye stands at the
// height of the head, 0.66 cells behind the body, and looks 0.023 rad down. With the 1.05 rad lens that is a boom of
// 0.99 x 0.74 x the CAMERA DISTANCE default of 90 %, a pitch of -0.06 + 0.037 and an aim 0.064 under kFocusHeight
// (kFootFocusDrop, on foot only: the cars' and the first person's views read kFocusHeight as before). The values of
// turn 899 (0.13 / 0.84) looked up from the shoulder at a figure two fifths of the screen tall.
const float kFootPitchRaise = 0.037f;
const float kFootBoomScale = 0.99f;
const float kFootFocusDrop = 0.064f;
const float kMinPitch = -0.95f;
const float kMaxPitch = 0.85f;
// Where the camera aims on the body: its head. It was 0.5 — ten centimetres above the head of a 0.40-tall body — and
// that put the whole figure in the bottom third of the frame.
// Where the camera aims on the body: the chest. It was 0.5 — well above the head of the 0.315-tall body the renderer
// actually draws — and that put the whole figure in the bottom third of the frame.
const float kFocusHeight = 0.46f;
const float kFieldOfView = 1.05f;  // radians, vertical
// reG2-3D (turn 779): the 3D view's aim camera — the AIM control held on foot (LT on the pad, the right mouse button
// on the keyboard and mouse): the boom shortens by kAimBoomDolly of its length, the lens narrows by kAimFovNarrow and
// the eye slides kAimSide cells over the right shoulder. The blend is stiff both ways (a few frames), and its target
// depends on nothing but the aim mode held, so the picture no longer breathes in and out while aiming.
const float kAimBoomDolly = 0.22f;
const float kAimFovNarrow = 0.16f;
const float kAimSide = 0.13f;
// Turn 1095: with the touch controls the reticle is on the screen without AIM as well, and the walking camera has the
// character's head right under it: the eye stands this far over the right shoulder all the time there.
const float kTouchSide = 0.10f;
const float kTouchSideTau = 0.20f;
const float kAimCamIn = 0.04f;
const float kAimCamOut = 0.09f;
const float kMouseYaw = 0.0032f;
// How quickly the chase camera closes the angle to the car's heading (seconds; exponential).
const float kChaseFollowTau = 0.18f;
// How quickly the camera extras' speed (0 parked .. 1 top) follows the car's velocity.
const float kChaseSpeedTau = 0.20f;
const float kMousePitch = 0.0026f;
// The gamepad's right stick turns the TPP camera: radians per 1/60 s at full deflection, and the landing the gamepad
// needs before a resting stick stops the turn.
const float kPadYaw = 0.045f;
const float kPadPitch = 0.030f;
const float kPadDead = 0.16f;
// reG2-3D (turn 859): on foot the pad's movement stick steers the character — while he walks and the look input is at
// rest the camera trails round behind his own facing (an exponential follow, seconds), so pushing the stick left
// turns him left with the view coming after him, the way the console third-person games of the era did it, instead
// of side-stepping in front of a camera that never moves. The keyboard keeps its own frame: A and D strafe.
const float kFootFollowTau = 0.85f;
// How long the look input (the mouse, the right stick) has to rest before the view follows him: a hand on the stick
// or the mouse owns the view, and the follow does not fight it.
const float kFootFollowIdle = 0.35f;
// The tank's camera: its hull and turret fill the frame at the on-foot aim, hiding the crosshair. The eye is raised
// by the tank lift and looks a little further down over the vehicle.
// Turn 1228: low behind the turret (0.54 cells high), the crosshair just over it. It was at 0.85, as high as a house.
const float kTankFocusLift = 0.38f;
const float kTankFocusLiftMax = 1.25f; // the steepest look down needs all of it
const float kTankPitch = -0.14f;
const float kTankBoom = 2.5f;
// The end of the gun, ahead of the turret's axis and above the road, with a margin: aimed steeply down, the camera rises so
// that the line through the crosshair still passes over it.
const float kTankGunReach = 0.66f, kTankGunTop = 0.44f;
// Turn 1017: the camera behind a vehicle, as San Andreas frames one: it stands the vehicle's own length and a fixed gap
// behind its centre, so a scooter-sized car is not lost in the street and a bus does not fill the picture, and it looks a
// little down over the roof. The gap is that game's (2.3 m behind a 4.8 m car) in cells; the last factor is the
// difference between its lens and ours.
const float kCarBoomGap = 0.55f;
const float kCarBoomLens = 0.91f;
const float kCarPitch = -0.25f; // the eye stands over the roof, or the car hides the road
const float kCarRoofMax = 0.70f; // what stands higher is a sign or an aerial (the ice cream van's cone)
// The camera turns about the middle of the car's body, at this share of its height. A point over the roof made the car
// swing round under the camera's axis and slide down the picture as the view was tilted.
const float kCarFocusShare = 0.62f;
bool sInTank;
// Turn 869: the ped the camera follows is in a vehicle this frame (the chase boom's own scale rides on it), read by
// BuildCamera's on-foot camera offset.
bool sInVehicle;
float sFocusLift; // how far PresentTpp has raised the focus over a tall vehicle
// The height of the road under the focus.
float RoadUnder(const PortPass3D::Vec3& focus)
{
    return focus.mZ - kFocusHeight - sFocusLift;
}
// The camera is a spring arm on the requested view ray: it sits behind the character and simply shortens when
// the level gets in the way (a wall, a slope, a block), down to whatever is clear in front of the obstacle. It
// does not swing around the character or tilt the view on its own — a wall behind the character only brings the
// camera closer to his back, the way a third-person camera is expected to behave. The clearance ellipsoid is only
// the eye's own small margin so it stays outside a wall the player is standing against; the near plane is very
// short (0.05 cells, pass3d.cpp) and ProjectWorld clips true view depth, so a close eye still shows the body
// instead of cutting it away or smearing geometry that is behind the eye.
const float kCameraWallRadius = 0.06f;
const float kCameraVerticalRadius = 0.08f;
const float kCameraPivotRadius = 0.18f; // see OffTheWalls
const float kEyeWallRadius = 0.05f;
const float kMetresPerCell = 4.15f;     // a map cell in metres: the scale the stereo eyes and the headset use     // the same for the first-person eye
const float kCameraStep = 0.03f;
// A body that moves further than this between two frames (cells) was put elsewhere: the view starts over (PresentTpp).
const float kCutDistance = 4.0f;
// A boom shorter than this would sit inside the character's own back (the face full of his shoulder, which reads as
// first person). When the level allows no such boom at the player's own pitch, the camera looks for the nearest
// pitch that does — up over the character when a wall stands behind him, flatter under a ceiling — the way GTA III's
// chase camera does (Cam.cpp: Process_FollowPedWithMouse). The search is a bisection, so the answer moves
// continuously as the obstruction does, and the offset is eased in and out on top of it: no snapping between angles.
const float kCameraMinBoom = 0.32f;
const float kCameraLiftMax = 1.60f; // radians the camera may rise over the character (clamped at -1.50)
const float kCameraDuckMax = 0.70f; // radians it may flatten under a ceiling
const float kCameraDuckLimit = 0.10f; // ...and it never goes past level: below the chest is the road
// Radians the boom's yaw may slide off the player's along a wall it grazes (see BestBoomYaw): the grazing angle a
// wall running beside the view asks for is a few hundredths of a radian, so the cap is only there to stop a wall
// the view points at straight on from turning the camera away.
const float kCameraYawNudgeMax = 0.12f;
const float kCameraLiftIn = 0.06f;  // seconds, the pitch offset growing (something got in the way)
const float kCameraLiftOut = 0.24f; // seconds, easing back to the player's own pitch
const float kCameraBoomIn = 0.05f;  // seconds, the boom shortening
const float kCameraBoomOut = 0.30f; // seconds, the boom growing back
// Turn 625: the bonnet view in a vehicle. Under a bridge deck (a low ceiling over the road) the chase boom behind the
// car has no room, and the spring arm's shortening left the eye inside the car — the car vanished and only the road
// ahead showed. When the free height above the road is under kBonnetHeadroom, or the boom behind is squeezed closer
// than kCarChaseMinBoom, the eye slides forward over the car to a point over the bonnet, just above the car's body there,
// and looks ahead like a hood camera; it slides back behind the car once the way is clear.
const float kBonnetHeadroom = 1.25f;  // cells of free height under a ceiling that put the camera on the bonnet
const float kBonnetForward = 0.28f;   // the eye ahead of the car's centre: over the bonnet, behind its front
const float kBonnetLift = 0.06f;      // clearance over the car's body at that point (the bonnet)
const float kBonnetMinRise = 0.24f;   // the eye at least this far above the road
const float kBonnetTauIn = 0.08f;     // seconds, the eye sliding to the bonnet
const float kBonnetTauOut = 0.18f;    // seconds, sliding back to the chase view
const float kCarChaseMinBoom = 0.90f; // a vehicle boom shorter than this sits in the car: the bonnet view instead
// The underside of a flat lid with no wall on any side (a bridge deck, an elevated road plane) is its slab, the same
// thickness the bake gives a road plane (world3d_bake.cpp, kSlabThickness); the space under it is open.
const float kLidSlabThickness = 0.10f;
float sCameraDistanceNow = kCameraDistance;

float sYaw;
// The view the camera is actually drawn with: `sYaw`/`sPitch` are where the mouse has put it, and these follow them
// over a fraction of a second (see BuildCamera). The aim and the movement frame read the same smoothed angle, so what
// the player shoots at is what he sees.
float sViewYaw, sViewPitch;
bool sViewReady;
// How far the boom's own yaw is turned off the player's to slide along a wall that grazes it (see BestBoomYaw). The
// aim and the movement frame read it through CameraYaw(), so what the player shoots at stays what he sees.
float sYawFit;
// REG2_3D_API's own camera overrides: a script that set them keeps them every frame, over the mouse and over the
// environment, until it clears them. See ApiCommand.
bool sApiCamera;
float sApiYaw, sApiPitch, sApiDistance;
float sApiWasPitch, sApiWasDistance; // the view before the script took the camera (`camera auto` puts it back)
// In a vehicle the mouse orbits the camera around the car instead of turning it: this is that angle from the car's
// own heading, and it drifts back to zero while driving (the camera settles behind the car as in San Andreas).
float sOrbit;
bool sChasing;
// reG2-3D (turn 859): seconds since the mouse or the right stick last turned the view (PollMouse), read by the
// on-foot follow camera.
float sLookAgo;
float sChaseTop = 0.50f; // the player's car roof above the road, for the bonnet view (turn 625)
float sBonnetTop = 0.24f; // the car's own body at the bonnet point, the bonnet eye sits just above it (turn 625)
float sBonnet;            // 0 the chase boom .. 1 the bonnet view (turn 625)
float sPitch = kDefaultPitch;
// reG2-3D (turn 779): the aim camera's blend (0 the normal view .. 1 aiming), see PollAimCam and BuildCamera.
float sAimCam;
// First person: how far the gun is up before the eye (0..1, PollAimCam), the weapon whose sights those are, and what the
// player's body had in its hand when it was last drawn (-1 nothing).
float sSights;
int sSightsGun = -1, sOwnGun = -1;
float sTouchSide; // turn 1095: how far the eye is over the shoulder for the touch controls' reticle, in cells
// The texture audit's top-down camera: straight above, and not pulled in by the walls around the character — it has
// to see the same roofs the game's own top-down frame shows, even when the character stands indoors.
bool sTopDownAudit;
// The REG2_3D_TOPDOWN3D audit view with no explicit distance: straight down from the game's own top-down camera
// height, with its focal (CurrentTopDownPose) instead of the 3D lens.
bool sTopDownGamePose;
bool sAngleSet;
float sDistance = kCameraDistance;
// In a vehicle the same distance is multiplied: a car is a cell long and the on-foot framing (0.63) puts the camera
// inside the boot. The chase view sits well back — 2.5x — so the whole car is in frame.
float sDistanceScale = 1.0f;
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the chasing car's speed (0 parked .. 1 top), for the camera extras
float sChaseSpeed;
bool sTppOn;
// Turn 486: the top-down (2D) view is drawn by the same 3D pipeline as the 3D view in both back-ends (sTopDown3D) —
// the world pass from the game's own top-down camera (CurrentTopDownPose) with the game's sprites as billboards
// instead of the 3D models, so the two views share one lighting, shadow and post picture. On while the view is the
// top-down one (REG2_3D_TD2D=1 keeps the classic 2D game frame); the gameplay, the HUD and TppActive() stay 2D.
bool sTopDown3D;
// Whether what the game draws from above is its own sprites instead of the 3D models: in the top-down view, and in the
// headset's view from above, as TOP-DOWN VIEW has it (PortSettings::TopDownModels).
bool sSpriteLook;
// The test build's forced sprite stand-ins (REG2_3D_SPRITES, REG2_3D_TOPDOWN3D), read once: no models are added
// then, not even the top-down 3D view's shadow casters.
bool sSpritesForced;
// The V key's view change dive (BuildCamera's SwoopCamera): 0 the top-down pose, 1 the third-person camera, and
// which way the clock is running.
const float kSwoopSeconds = 0.75f;
// How the top-down picture sits in 3D: straight down (the game's own top-down is a perspective projection from
// straight above — the "8 - z" in its vertex projection is the height parallax of exactly that camera, not a tilt).
const float kTopDownPitch = -1.5707963f;
// Turn 294: the pose the game's own top-down frame is drawn from, read from the game's camera instead of guessed.
// Camera.cpp's ProjectVert is `w = 1/(mCurPos.mZ + 8 - z)`, `screen = world * mScreenScale.x * w`: a pinhole camera
// `mCurPos.mZ + 8` cells above the ground (z = 0) with the focal `mScreenScale.x` in logical pixels. The height is
// what makes the two pictures the same: a wall h levels tall, r cells off the screen's centre, leans out by
// `r * (1/(H - h) - 1/H)` — with the game's H = 9 that is 0.032 r for a two-level wall, with the 4.8 cells this fork
// used (and no FOV to go with it) 0.106 r, three times the lean of the 2D frame, which is where the "buildings are
// taller in 3D" came from. With H and the focal both taken from the game, a 3D camera straight above draws the 2D
// picture exactly, only the resolution apart.
struct TopDownPose
{
    float mHeight;      // the eye above world z = 0
    float mTanHalfFov;  // tan of half the vertical field of view: (screen height / 2) / focal
};

float ViewAspect()
{
    if (gViewCamera && gViewCamera->mScreenPxWidth > 0 && gViewCamera->mScreenPxHeight > 0)
    {
        return static_cast<float>(gViewCamera->mScreenPxWidth) / gViewCamera->mScreenPxHeight;
    }
    return 16.0f / 9.0f;
}

TopDownPose CurrentTopDownPose()
{
    // The on-foot numbers a hidden run logs as "z 1.00 zoom 0.887 scale 908.75" on a 768-high logical screen, kept
    // for the frame before the game's camera exists.
    TopDownPose pose = {9.0f, 0.4225f};
    if (gViewCamera && gViewCamera->mScreenPxHeight > 0)
    {
        const float scale = gViewCamera->mScreenScale.x.ToFloat();
        const float z = gViewCamera->mCurPos.mZ.ToFloat();
        if (scale > 1.0f && z >= 0.0f)
        {
            pose.mHeight = z + 8.0f;
            pose.mTanHalfFov = static_cast<float>(gViewCamera->mScreenPxHeight) * 0.5f / scale;
        }
        if (getenv("REG2_3D_POSEDBG"))
        {
            static int sCount;
            if ((sCount++ % 60) == 0)
            {
                fprintf(stderr, "[posedbg] screen %dx%d z %.3f scale %.3f zoom %.3f -> height %.2f tan %.4f\n",
                        gViewCamera->mScreenPxWidth, gViewCamera->mScreenPxHeight, z, scale,
                        gViewCamera->mCurPos.mZoom.ToFloat(), pose.mHeight, pose.mTanHalfFov);
            }
        }
    }
    return pose;
}
// The yaw of that camera that puts the map north up. In this handedness the camera's own yaw 0 looks along +y
// (south), so the pose that matches the 2D frame (north up, +x to the right) is looking down with yaw = pi — the
// same angle the generic basis gives a hair off the vertical. Both ends of the swoop are in that convention, so the
// picture never rolls 180 degrees the moment the camera leaves the straight-down pose.
const float kTopDownYaw = 3.1415927f;
float sSwoop = 1.0f;
bool sPhotoBehind; // PHOTO MODE began in first person or in the top-down view (ViewForPhoto)
bool sPhotoOn;     // the 3D picture is PHOTO MODE's
int sSwoopDir;
// The view change's screen veil (ViewTransitionVeil): a radial zoom blur over the final picture that hides the swap
// between the 2D frame and the 3D models — pure blur, no colour (turn 916 dropped the warm light burst). It peaks on
// the frame the picture swaps and fades over kVeilAfterSeconds; on the climb back to the top-down view it also
// builds up over the last kVeilBeforeSpan of the dive, so the cut into the 2D frame lands under it as well.
const float kVeilAfterSeconds = 0.45f;
const float kVeilBeforeSpan = 0.30f;
float sVeilAfter;
// Where in the swoop the picture changes from the game's sprites to the 3D models, and how the screen's defocus
// (ViewTransitionBlur) covers it. Turn 513 cut the sprites to the models on one frame under the blur; that frame
// still read as one picture gone and the next one there. Turn 603 staggers the change over three steps of the
// swoop: the game-sprite card fades out first (ViewTransitionSpriteFade) while it still lies flat in the map plane
// (models_sprite.vert.glsl's `lying` holds to swoop 0.33), a short gap with neither body follows, and the 3D model
// fades in after the gap (ViewTransitionModelBlend). The card and the model are never both on screen at once, so no
// body is drawn twice; the stagger is a dissolve out and an arrival, not a cross-fade. Turn 962: the blur used to
// be a single triangular bell peaking in the gap, so the card's fade-out and the model's arrival happened at about
// half strength and the swap still showed. It is now a flat-topped envelope: full strength from before the card
// starts to fade until after the model is fully in (kSwapBlurFullStart..kSwapBlurFullEnd), with a ramp on either
// side, so the whole change lands under the widest blur and the last quarter of the dive is clean again.
// The stagger still showed: a third of the way down the camera has tilted some twenty degrees, a flat card and a
// standing model no longer cover the same pixels there, and the gap between them was a frame or two with no body at
// all, a blink. The change now happens at the very top of the dive, where the camera still looks straight down (2.5
// degrees off at 0.16 of the swoop, 6 at 0.24) and a model seen from above lies on its own sprite: the models are
// drawn from the sprites' outlines (carsmith's footprint and traced roofs, the peds' sprite sized bodies). The
// model dissolves in over the card, which lies under it on the road and stays whole until the model is solid; only
// then does the card go, and what goes with it is hidden under the model already. No body is ever missing and none
// is doubled beside itself, so the defocus only has to hide the change of shading and can clear early: by 0.42 the
// picture is sharp and the rest of the dive is the plain 3D view.
const float kSwapModelInStart = 0.05f;
const float kSwapModelInEnd = 0.16f;
const float kSwapSpriteOutStart = 0.15f;
const float kSwapSpriteOutEnd = 0.24f;
const float kSwapBlurFullStart = 0.04f;
const float kSwapBlurFullEnd = 0.26f;
const float kSwapBlurRampIn = 0.04f;
const float kSwapBlurRampOut = 0.16f;
// Set by the V key, the 3D VIEW option and a respawn: the camera takes the player's own facing then, instead of the
// angle it was left at by an earlier turn of the mouse or by the chase of a car he no longer drives.
bool sSnapYaw;
// Last view choice: the menu option, the V key, or REG2_3D_TPP for a scripted run. -1 before the first poll.
int sView3DOn = -1;
// The first-person view (PLAN-VR stage 1): the 3D view from the character's eyes, the V key's third view (top-down,
// behind the back, first person). Kept in the registry beside the 3D view (PortOptions3D::FppEnabled); REG2_3D_EYE
// starts in it, `view eye` of the test API switches to it.
bool sEyeView = getenv("REG2_3D_EYE") != nullptr;
// The change between the views behind the back and from the eyes (turn 1062): the camera glides from the boom's end into
// the head, and out of it again on the way up to the top-down view. sEyeDive is where it is, 0 the boom .. 1 the eye;
// sEyeDiveDir runs it (1 in, -1 out, 0 at rest, where only sEyeView counts). REG2_3D_NOSWOOP makes it a cut.
const float kEyeDiveSeconds = 0.35f;
const float kEyeArriveSeconds = 0.22f; // then the arms and the weapon come up into the picture
float sEyeDive;
int sEyeDiveDir;
float sEyeArrive = 1.0f;
bool sToggleInit;
// PLAN-VR (turn 1124): where the headset sees the game from (PortVRPlay::View, VR VIEW): 0 the eyes, 1 behind the back, 2
// from above. All three are the 3D view with its models; 0 without a headset.
int sVrView;
// The seat's eye in the level and the car's lean, as AddRider has just drawn the car (sSeatEye's height goes by this
// frame's focus, which is not known there yet).
float sSeatEyeZ, sSeatTilt[2];
float sSeatLean[2]; // how far the eyes lean with the car (LeanWithCar): pitch up, right side down
// reG2-3D (turn 858): a ride in a train (a Train, a Train Cab, a flat wagon, a boxcar) is a top-down view — the trains
// run on rails, mostly underground or overhead — so the camera keeps the game's own top-down view while the player is
// in one and the V key does nothing: sRide is the camera-mode ped in a train this frame, sRideTopDown that the ride
// holds the top-down (the dive back from the 3D view has landed). sView3DOn stays the view the player chose, which
// comes back when he gets off. REG2_3D_TRAINTPP=1 keeps the behind-the-back ride for an A/B.
bool sRide;
bool sRideTopDown;
// The point the camera looks at (the player's position, or the cell REG2_3D_CAMAT named), kept so the
// debug overlay can show where a screenshot was taken.
float sFocus[3];
bool sFocusValid;
bool sWorldBaked;
bool sWorldFailed;

// The notice over the frame when the 3D view cannot be shown: the player pressed V and nothing happened, with no word
// of why (a report from a player with no log to send). Up to four lines in the HUD's layout (PortDebug3D draws them),
// until sNoticeUntil. It names what failed and the graphics card, so a screenshot of it is a report.
char sNotice[4][64];
Uint64 sNoticeUntil;
// A program or a target of the full profile failed: the next frame builds the 3D layer once more with the low
// profile's shaders (the phones', far simpler), before the 3D view is given up.
bool sRetryLow;
bool sLowTried;

void ShowNotice3D()
{
    for (char (&line)[64] : sNotice)
    {
        line[0] = '\0';
    }
    if (PortShader::StartSkips3D())
    {
        // The start guard left the 3D out (the game ended twice while starting it); V asks for another try.
        snprintf(sNotice[0], sizeof(sNotice[0]), "3D view is off: the game ended while starting it");
        snprintf(sNotice[1], sizeof(sNotice[1]), "It will be tried again at the next start");
    }
    else
    {
        const char* pWhat = PortShader::LastFailure();
        const char* pCard = nullptr;
        if (SDL_GL_GetCurrentContext())
        {
            typedef const unsigned char* (*GetStringFn)(unsigned int);
            const GetStringFn getString = reinterpret_cast<GetStringFn>(SDL_GL_GetProcAddress("glGetString"));
            pCard = getString ? reinterpret_cast<const char*>(getString(0x1F01)) : nullptr; // GL_RENDERER
        }
        // ANGLE's name is "ANGLE (Intel, Intel(R) HD Graphics 3000 Direct3D11 ...": the card after the vendor.
        if (pCard && strncmp(pCard, "ANGLE (", 7) == 0)
        {
            const char* pComma = strchr(pCard, ',');
            pCard = pComma ? pComma + 1 + (pComma[1] == ' ' ? 1 : 0) : pCard + 7;
        }
        snprintf(sNotice[0], sizeof(sNotice[0]), "3D view does not work on this graphics card");
        snprintf(sNotice[1], sizeof(sNotice[1]), "Failed: %s", pWhat && *pWhat ? pWhat : "the level's 3D model");
        snprintf(sNotice[2], sizeof(sNotice[2]), "%s", pCard ? pCard : "");
        // Mesa's name goes on with the driver's details: "AMD Radeon RX 9070 XT (radeonsi, ...".
        if (char* pDetails = strstr(sNotice[2], " ("))
        {
            *pDetails = '\0';
        }
        snprintf(sNotice[3], sizeof(sNotice[3]), "Details: reG23D.log");
    }
    sNoticeUntil = SDL_GetTicks() + 10000;
}

// Turn 1028: the 3D picture cannot be made on this machine (its target, a program or the level's geometry failed). The
// game then runs in its own top-down view with its own controls, instead of the HUD over a black frame.
bool Broken3D()
{
    const bool broken = sWorldFailed || PortPass3D::Failed() || PortModels3DDraw::Failed();
    static bool sSaid;
    if (broken && !sSaid)
    {
        fprintf(stderr, "[render3d] the 3D view failed (world %d, pass %d, sprites %d, at \"%s\"): the classic top-down "
                        "view\n",
                sWorldFailed ? 1 : 0, PortPass3D::Failed() ? 1 : 0, PortModels3DDraw::Failed() ? 1 : 0,
                PortShader::LastFailure());
        if (!PortShader::StartSkips3D())
        {
            if (!sLowTried && !PortShader::LowProfile())
            {
                sRetryLow = true; // PresentTpp, at the start of the next frame
            }
            else
            {
                ShowNotice3D();
            }
        }
    }
    sSaid = broken;
    return broken;
}
// PortWorldBake::Edits: at the last bake, in the last frame, and the game step in which it changed last.
unsigned int sBakedEdits;
unsigned int sLastEdits;
u32 sLastEditStep;
// The step of the first change not baked yet, and whether a run of changes waits for its last one.
u32 sFirstEditStep;
bool sWaitForLastEdit;
bool sTopDownShadowValid;
bool sReportedModelFailure;

// The lamp shadow tiles (PortPass3D atlas) are cached across frames: a slot's tile is only redrawn when its light
// moved or a dynamic caster inside the pool changed (PortModels3DDraw::ShadowCasterHash). The world is static, so
// a lamp with no moving car or body near it keeps its tile from the frame it was first drawn.
struct LampShadowTileCache
{
    float mX, mY, mZ;
    unsigned int mHash;
    bool mValid;
    // Turn 859: the frame the tile was last walked, for the staggered scheduler — a tile that has waited longest
    // outranks one that was walked a frame ago, so nothing starves however close the lamps in the view are.
    int mFrame;
};
LampShadowTileCache sLampTileCache[PortPass3D::kLampShadowSlots];

void InvalidateLampShadowTiles()
{
    for (int i = 0; i < PortPass3D::kLampShadowSlots; i++)
    {
        sLampTileCache[i].mValid = false;
    }
}

// The level lets the light through elsewhere than before: every shadow map drawn from it is out of date.
void InvalidateWorldShadows()
{
    PortWorld3D::InvalidateShadows();
    InvalidateLampShadowTiles();
    sTopDownShadowValid = false;
}

// The scripted self test: REG2_3D_SELFTEST names a file of "x y [z] [frames]" waypoints; the run ends on the last.
struct Waypoint
{
    float mX, mY, mZ;
    int mFrames;
};
Waypoint sWaypoints[128];
int sWaypointCount;
int sWaypoint;
int sFrameInWaypoint;
bool sScripted;
bool sScriptParsed;
int sFramesDrawn;
int sComposites;
int sInstances;
int sSpritesHidden;
FILE* sReport;

float ToF(Fix16 v)
{
    return v.mValue / 16384.0f;
}

// Where the 3D view should stand this sprite: the map's own ground, minus the kerb when the sprite is on a road cell
// (the carriageway is drawn lower, and nobody should float above it). The camera's focus uses the same value, so the
// camera never drifts away from the feet it frames.
float SpriteZ(const Sprite* p)
{
    const float z = ToF(p->mZpos);
    const float drop = PortWorldBake::KerbDrop();
    if (drop <= 0.0f)
    {
        return z;
    }
    const int cellX = static_cast<int>(floorf(ToF(p->mXy.x)));
    const int cellY = static_cast<int>(floorf(ToF(p->mXy.y)));
    const int level = static_cast<int>(lroundf(z)) - 1;
    return PortWorldBake::RoadCell(cellX, cellY, level) ? z - drop : z;
}

// Whom the view follows: whoever the game's camera follows, which in a network game's kill cam is the killer. He can
// die or leave in the same step, so the first of these that has a car or a body.
Ped* ViewedPed(const Player* pPlayer)
{
    if (!pPlayer)
    {
        return nullptr;
    }
    Ped* pFollowed = pPlayer->mCameraMode == 2 ? pPlayer->mAuxGameCamera.GetFollowedPed() : nullptr;
    if (pFollowed == pPlayer->mPlayerPed)
    {
        // The step he dies in: the camera moves on to the corpse in the next one, and he is at his respawn already.
        pFollowed = nullptr;
    }
    for (Ped* p : {pFollowed, pPlayer->GetCameraModePed(), pPlayer->mPlayerPed})
    {
        if (p && (p->mCar || p->mGameObject) && p->GetSprite())
        {
            return p;
        }
    }
    return nullptr;
}

// The floor under a street lamp, for the lamp's shadow cone (pass3d.cpp): lamps stand at different heights in the
// map (0.5 to 2.5 cells over the road), and the cone has to cover the whole light pool at that height.
static float LampGroundZ(float x, float y)
{
    if (!gMap_0x370)
    {
        return 0.0f;
    }
    return gMap_0x370->FindGroundZForCoord(Fix16(x), Fix16(y)).ToFloat();
}

// Turn 1124: the underside of the first block over a lamp (a bridge, a railway), 1e6 under the open sky.
static float DeckOver(float x, float y, float z)
{
    for (s32 at = static_cast<s32>(floorf(z)) + 1; gMap_0x370 && at < 8; at++)
    {
        const gmp_block_info* pBlock = gMap_0x370->GetBlock(static_cast<s32>(floorf(x)), static_cast<s32>(floorf(y)), at);
        if (pBlock && !IS_AIR_TYPE(pBlock->mSlopeType))
        {
            return static_cast<float>(at);
        }
    }
    return 1e6f;
}

// What stands over a lamp: the roof of the house it is in (RoofOver, -1 none) and the deck above it (DeckOver), and where its
// shadow is seen from (LampEyeAt).
struct LampCover
{
    float mRoof;
    float mDeck;
    PortPass3D::LampEye mEye;
};

// Turn 1167: where a lamp's shadow is seen from. The original's light has no walls and no shadow, so its lamps are where they
// were handy to put: one in three of Residential's and Industrial's is half a cell under the pavement, and many of Downtown's
// are in the very plane of a house's front or behind it. Seen from there every kerb, wall and corner throws one long wedge, as if
// the light stood in the house. The lamp itself stays where the map has it, with the same light on the street: only the eye of
// its shadow map goes to the open side of the wall or onto the pavement, and a lamp shut in a block has no shadow at all.
static PortPass3D::LampEye LampEyeAt(float x, float y, float z)
{
    const auto wall = [](int cx, int cy, int cz, int side) {
        const unsigned short word = PortWorld3D::LookupMapWord(cx, cy, cz, side);
        return (word & 1023) != 0 && !((word >> 12) & 1); // bit 12: a flat face, drawn on both sides
    };
    const int cz = static_cast<int>(floorf(z));
    PortPass3D::LampEye eye = {x, y, 0.0f, 1e6f, true};
    for (int axis = 0; axis < 2; axis++)
    {
        float& at = axis ? eye.mY : eye.mX;
        const float edge = roundf(at);
        if (fabsf(at - edge) > 0.10f)
        {
            continue;
        }
        const int before = static_cast<int>(edge) - 1, other = static_cast<int>(floorf(axis ? eye.mX : eye.mY));
        // A wall belongs to the block it is the outside of, so the street is on the other side of it.
        bool houseBefore = wall(axis ? other : before, axis ? before : other, cz, axis ? 3 : 1);
        bool houseBehind = wall(axis ? other : before + 1, axis ? before + 1 : other, cz, axis ? 2 : 0);
        if (houseBefore == houseBehind)
        {
            const auto inside = [&](float to) {
                return PortWorld3D::RoofOver(axis ? eye.mX : to, axis ? to : eye.mY, z) >= 0.0f;
            };
            houseBefore = inside(edge - 0.25f);
            houseBehind = inside(edge + 0.25f);
        }
        if (houseBefore != houseBehind)
        {
            at = houseBefore ? edge + 0.20f : edge - 0.20f;
        }
    }
    const int cx = static_cast<int>(floorf(eye.mX)), cy = static_cast<int>(floorf(eye.mY));
    const float top = LampGroundZ(eye.mX, eye.mY);
    eye.mGround = top;
    // An awning or a grille is a flat lid in the open air: the eye stays under that too.
    const auto deckOver = [&](float from) {
        float deck = DeckOver(eye.mX, eye.mY, from);
        for (int level = std::max(static_cast<int>(floorf(from)), 0); level < 8 && static_cast<float>(level + 1) < deck; level++)
        {
            if ((PortWorld3D::LookupMapWord(cx, cy, level, 4) & 1023) != 0)
            {
                deck = static_cast<float>(level + 1);
            }
        }
        return deck;
    };
    eye.mDeck = deckOver(z);
    eye.mCasts = PortWorld3D::RoofOver(eye.mX, eye.mY, z) < 0.0f;
    for (int side = 0; side < 4 && eye.mCasts; side++)
    {
        eye.mCasts = !wall(cx, cy, cz, side);
    }
    if (top <= z || !gMap_0x370)
    {
        return eye;
    }
    // Under the highest ground: in it when no street is below (a lamp under the pavement), under a bridge otherwise.
    const auto lid = [&](int level) { return (PortWorld3D::LookupMapWord(cx, cy, level, 4) & 1023) != 0; };
    bool street = cz < 0 || cz > 7 || !lid(cz);
    for (int level = cz - 1; level >= 0 && !street; level--)
    {
        street = lid(level);
    }
    if (street)
    {
        eye.mGround = gMap_0x370->FindGroundZBelowCoord(Fix16(eye.mX), Fix16(eye.mY), Fix16(z)).ToFloat();
        return eye;
    }
    const float slope = top <= static_cast<float>(cz + 1) ? top : static_cast<float>(cz + 1);
    eye.mGround = slope;
    eye.mDeck = deckOver(slope);
    eye.mCasts = true;
    return eye;
}

// Turn 1151: remembered for a while, a quarter of a cell at a time: the map hardly ever changes, and a night street asked
// for some hundred lamps every frame. Turn 1215: for two seconds, and four places to look in: two lamps that shared one place
// threw each other out and were both worked out again every frame.
static LampCover CoverOver(float x, float y, float z)
{
    struct Kept
    {
        unsigned int mCell;
        unsigned int mAge;
        LampCover mCover;
    };
    static Kept sKept[4096];
    const unsigned int cx = static_cast<unsigned int>(static_cast<int>(roundf(x * 4.0f))) & 0x7ffu;
    const unsigned int cy = static_cast<unsigned int>(static_cast<int>(roundf(y * 4.0f))) & 0x7ffu;
    const unsigned int cz = static_cast<unsigned int>(static_cast<int>(roundf(z * 4.0f))) & 0x3fu;
    const unsigned int cell = (cx | (cy << 11) | (cz << 22)) + 1u;
    const unsigned int hash = cell * 2654435761u;
    // Each cell at a time of its own, so that no frame asks for them all.
    const unsigned int age = static_cast<unsigned int>((SDL_GetTicks() + (hash & 2047u)) >> 11) + 1u;
    Kept* pKept = nullptr;
    for (unsigned int k = 0; k < 4; k++)
    {
        Kept& place = sKept[((hash >> 20) + k) & 4095u];
        if (place.mCell == cell)
        {
            pKept = &place;
            break;
        }
        pKept = !pKept || place.mAge < pKept->mAge ? &place : pKept;
    }
    if (pKept->mCell != cell || pKept->mAge != age)
    {
        *pKept = {cell, age, {PortWorld3D::RoofOver(x, y, z), DeckOver(x, y, z), LampEyeAt(x, y, z)}};
    }
    return pKept->mCover;
}

// For the lamps' shadow maps (pass3d.cpp).
static PortPass3D::LampEye LampEyeOf(float x, float y, float z)
{
    return CoverOver(x, y, z).mEye;
}

// The height of the body the camera follows. The lowest ground is at 1, but the game puts a drowned player and a sunk
// car to 0 until he is back (Char, Car::DestroyWhileSinking): the view then stays where they went down.
float FollowedZ(const Sprite* p)
{
    static float sLast;
    if (p->mZpos >= Fix16(1))
    {
        sLast = SpriteZ(p);
    }
    return sLast;
}

// The map's trees: the bake replaced the foliage blocks (canopy lids and sloped crown walls) with these positions,
// so each one stands on the ground as a tree model instead of a picture. Static, so it carries only a turn and a
// scale; the draw culls it by its own bounds and the shadow passes let it cast a shadow like every other model.
void AddMapTreeModels()
{
    int treeCount = 0;
    const PortWorld3D::MapTree* pTrees = PortWorld3D::GetMapTrees(&treeCount);
    if (!pTrees || treeCount <= 0)
    {
        return;
    }
    const int treeModel = PortModels3D::FindTree(0);
    if (treeModel < 0)
    {
        return;
    }
    for (int i = 0; i < treeCount; i++)
    {
        PortModels3DDraw::Add(treeModel, pTrees[i].mX, pTrees[i].mY, pTrees[i].mZ, pTrees[i].mScale,
                              pTrees[i].mAngle);
    }
}

// stderr, and the port's log, which a thread writes: a line on a slow disk measured 6.3 ms (turn 910).
void LogLine(const char* pFormat, ...)
{
    char text[512];
    va_list args;
    va_start(args, pFormat);
    vsnprintf(text, sizeof(text), pFormat, args);
    va_end(args);
    fprintf(stderr, "%s", text);
    port_LogText(text);
}

// A game texture's palette: the 565 words the level stores, then the RGBA copy the game's own uploader makes next to
// them, then the raw values. Only the RGBA copy is read, and the raw one tells "black" from "not expanded yet".
struct PalEntry
{
    u16 m565[512];
    unsigned int mRgba[2][256];
    unsigned int mRaw[256];
};

std::vector<unsigned int> sTilePixels;

// world3d asks for one tile's pixels at a time, and keeps its pointer only until its own glTexImage2D returns. The
// key is the game's own STexture — the very object the draw would have sampled.
bool LoadTilePixels(const void* pKey, PortWorld3D::TileSource* pOut)
{
    const STexture* pTexture = static_cast<const STexture*>(pKey);
    if (!pTexture || !pTexture->field_14_original_pixel_data_ptr || !pTexture->field_18_pPaltData)
    {
        return false;
    }
    const int width = pTexture->field_E_width;
    const int height = pTexture->field_10_height;
    if (width <= 0 || height <= 0 || width > 256 || height > 256)
    {
        return false;
    }
    const PalEntry* pPalette = reinterpret_cast<const PalEntry*>(pTexture->field_18_pPaltData);
    sTilePixels.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0xFF000000u);
    for (int y = 0; y < height; y++)
    {
        // A tile page is 256 pixels wide whatever the tile's own width.
        const u8* pSrc = pTexture->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
        for (int x = 0; x < width; x++)
        {
            unsigned int colour = pPalette->mRgba[0][pSrc[x]];
            if ((colour & 0xFFFFFFu) == 0 && pPalette->mRaw[pSrc[x]] != 0)
            {
                const unsigned int raw = pPalette->mRaw[pSrc[x]];
                const unsigned int r = (raw >> 11) & 0x1F;
                const unsigned int g = (raw >> 5) & 0x3F;
                const unsigned int b = raw & 0x1F;
                colour = 0xFF000000u | ((r * 255 / 31) << 16) | ((g * 255 / 63) << 8) | (b * 255 / 31);
            }
            // The palette's own alpha is kept: the shader only reads it for the tiles the game draws with a cut-out
            // (lamp posts, fences, scaffolding), which used to come out as solid black.
            sTilePixels[static_cast<size_t>(y) * static_cast<size_t>(width) + x] = colour;
        }
    }
    pOut->mPixels = &sTilePixels[0];
    pOut->mWidth = width;
    pOut->mHeight = height;
    return true;
}

// A sprite's pixels for the stand-in pass, expanded through its palette: alpha is kept, because a sprite's background
// is the hole the quad has to leave. Defined next to SpritePixel, which it uses.

void ParseScript()
{
    sScriptParsed = true;
    const char* pPath = getenv("REG2_3D_SELFTEST");
    if (!pPath)
    {
        return;
    }
    FILE* pFile = fopen(pPath, "r");
    if (!pFile)
    {
        fprintf(stderr, "[selftest] cannot open %s\n", pPath);
        return;
    }
    char line[256];
    while (fgets(line, sizeof(line), pFile) && sWaypointCount < 128)
    {
        if (line[0] == '#' || line[0] == '\n')
        {
            continue;
        }
        Waypoint waypoint;
        waypoint.mZ = 1.0f;
        waypoint.mFrames = 30;
        const int got = sscanf(line, "%f %f %f %d", &waypoint.mX, &waypoint.mY, &waypoint.mZ, &waypoint.mFrames);
        if (got >= 2)
        {
            sWaypoints[sWaypointCount++] = waypoint;
        }
    }
    fclose(pFile);
    char reportPath[512];
    snprintf(reportPath, sizeof(reportPath), "%s.report.txt", pPath);
    sReport = fopen(reportPath, "w");
    sScripted = sWaypointCount > 0;
    if (sReport)
    {
        fprintf(sReport, "reG2-3D self test: %d waypoints\n", sWaypointCount);
    }
    fprintf(stderr, "[selftest] %d waypoints from %s\n", sWaypointCount, pPath);
}

// Puts the drawn player on the current waypoint; the camera follows on its own.
void ApplyWaypoint(Ped* pPed)
{
    if (!pPed || sWaypoint >= sWaypointCount)
    {
        return;
    }
    Sprite* pSprite = pPed->GetSprite();
    if (!pSprite)
    {
        return;
    }
    const Waypoint& waypoint = sWaypoints[sWaypoint];
    // Fix16(s32) shifts by 14, so it wants whole cells, not raw values.
    pSprite->set_xyz_lazy(Fix16(waypoint.mX), Fix16(waypoint.mY), Fix16(waypoint.mZ));
    if (gViewCamera)
    {
        // The game's own camera eases towards its target every frame: moving only where it is now leaves the
        // top-down view behind at the old place for good (and with it the lights the game submits for that view),
        // so the target and the pending target go with it.
        const Fix16 x(waypoint.mX);
        const Fix16 y(waypoint.mY);
        gViewCamera->mCurPos.mX = x;
        gViewCamera->mCurPos.mY = y;
        gViewCamera->mPrevPos.mX = x;
        gViewCamera->mPrevPos.mY = y;
        gViewCamera->mTargetPos.mX = x;
        gViewCamera->mTargetPos.mY = y;
        gViewCamera->mPendingTargetPos.mX = x;
        gViewCamera->mPendingTargetPos.mY = y;
    }
}

// reG2-3D (turn 566): the scripted exits below run from a game frame and never return through main(), so the mixing
// thread they leave behind kept calling AudioCallback / Miles3D_Render while exit() tore the statics down (cores
// 3852625 and 3933583). main() calls port_ShutdownAudio before SDL_Quit; these go through it too.
static void ExitNow(int code)
{
    port_ShutdownAudio();
    exit(code);
}

void AdvanceScript(bool bComposite)
{
    sFramesDrawn++;
    if (const char* pMax = getenv("REG2_3D_MAXFRAMES"))
    {
        const int maxFrames = atoi(pMax);
        if (maxFrames > 0 && sFramesDrawn >= maxFrames)
        {
            fprintf(stderr, "[selftest] frame limit reached: %d frames, %d composites, %d instances\n", sFramesDrawn,
                    sComposites, sInstances);
            ExitNow(0);
        }
    }
    if (bComposite)
    {
        sComposites++;
    }
    if (!sScripted)
    {
        return;
    }
    sFrameInWaypoint++;
    if (sFrameInWaypoint < sWaypoints[sWaypoint].mFrames)
    {
        return;
    }
    if (sReport)
    {
        fprintf(sReport, "waypoint %d (%.1f, %.1f, %.1f): %d frames\n", sWaypoint, sWaypoints[sWaypoint].mX,
                sWaypoints[sWaypoint].mY, sWaypoints[sWaypoint].mZ, sFrameInWaypoint);
        fflush(sReport);
    }
    sFrameInWaypoint = 0;
    sWaypoint++;
    if (sWaypoint >= sWaypointCount)
    {
        if (sReport)
        {
            fprintf(sReport,
                    "done: %d frames drawn, %d composites with 3D, %d model instances, %d sprites hidden, "
                    "%d models loaded, %lld triangles\n",
                    sFramesDrawn, sComposites, sInstances, sSpritesHidden, PortModels3D::Count(),
                    PortModels3D::Triangles());
            fclose(sReport);
            sReport = nullptr;
        }
        fprintf(stderr, "[selftest] done: %d frames, %d composites, %d instances, %d hidden\n", sFramesDrawn, sComposites,
                sInstances, sSpritesHidden);
        ExitNow(0);
    }
}

int sFrameCounter;

// A switch read by every body, car or sprite of a frame: getenv once a frame at each place it stands (the test API's
// `env`, which changes the switches, runs at the start of a frame). A street full of traffic made some 1700 calls a
// frame, each a walk through the whole environment; now about 200 (GitHub #63).
#define FRAME_ENV(name)                                                                                               \
    ([]() -> const char* {                                                                                            \
        static int sReadAt = -1;                                                                                      \
        static const char* spValue;                                                                                   \
        if (sReadAt != sFrameCounter)                                                                                 \
        {                                                                                                             \
            sReadAt = sFrameCounter;                                                                                  \
            spValue = getenv(name);                                                                                   \
        }                                                                                                             \
        return spValue;                                                                                               \
    }())

// REG2_3D_PROF=1: each pass of the 3D frame timed and the average over 120 frames printed on stderr. The time is the
// driver's: a pass costs what its draws take to issue and, on an immediate-mode driver, to raster too, so the line
// says which pass the frame is spent in rather than guessing from the feature list.
enum ProfSlot
{
    kProfFarShadow,
    kProfNearShadow,
    kProfLampShadow,
    kProfReflection,
    kProfWorld,
    kProfSky,
    kProfModels,
    kProfPost,
    kProfCompose,
    kProfCount,
};
const char* const kProfNames[kProfCount] = {"far shadow", "near shadow", "lamp shadows", "reflection", "world",
                                            "sky", "models", "post", "compose"};
double sProfMs[kProfCount];
// REG2_3D_FRAMELOG=<file>: one line per 3D frame with that frame's own pass times. The [prof] average says where
// the frame goes on average; a stutter is in the frames the average hides, and this is the line that shows them.
FILE* sProfLog;
double sProfFrameMs[kProfCount];
double sProfFramePresentMs;
double sProfFramePeriodMs;
// The frame's own period and the whole of PresentTpp: the difference to the passes above is what the game's 2D
// drawing, the logic step and the swap take, and present minus the passes is the bookkeeping around them.
double sProfPeriodMs;
double sProfPresentMs;
Uint64 sProfLastEntry;
int sProfFrames;
bool sProfOn;
bool sProfTiming;

// Turn 1089. REG2_3D_PROF=2: the graphics chip's own time of each pass too (OpenGL; Vulkan has REG2_3D_VKGPU), in a
// second line. Timer queries of the last frames in a ring, read when they are ready, so nothing waits for them.
struct GpuProf
{
    enum { kRing = 6, kAFrame = 16 };
    void(APIENTRY* mGen)(GLsizei, GLuint*);
    void(APIENTRY* mBegin)(GLenum, GLuint);
    void(APIENTRY* mEnd)(GLenum);
    void(APIENTRY* mGetuiv)(GLuint, GLenum, GLuint*);
    GLuint mQueries[kRing][kAFrame];
    int mSlots[kRing][kAFrame]; // which pass each is of
    int mUsed[kRing];
    int mFrame;
    bool mOpen;
    double mMs[kProfCount];

    bool Start()
    {
        static const bool sOn = [this] {
            const char* pSwitch = getenv("REG2_3D_PROF");
            if (!pSwitch || atoi(pSwitch) < 2)
            {
                return false;
            }
            mGen = reinterpret_cast<decltype(mGen)>(SDL_GL_GetProcAddress("glGenQueries"));
            mBegin = reinterpret_cast<decltype(mBegin)>(SDL_GL_GetProcAddress("glBeginQuery"));
            mEnd = reinterpret_cast<decltype(mEnd)>(SDL_GL_GetProcAddress("glEndQuery"));
            mGetuiv = reinterpret_cast<decltype(mGetuiv)>(SDL_GL_GetProcAddress("glGetQueryObjectuiv"));
            // OpenGL ES has the timer as an extension.
            if (!mGen || !mBegin || !mEnd || !mGetuiv ||
                (!SDL_GL_ExtensionSupported("GL_ARB_timer_query") &&
                 !SDL_GL_ExtensionSupported("GL_EXT_disjoint_timer_query")))
            {
                fprintf(stderr, "[prof] no timer queries on this driver\n");
                return false;
            }
            mGen(kRing * kAFrame, &mQueries[0][0]);
            return true;
        }();
        return sOn;
    }
    bool Begin(int slot)
    {
        const int at = mFrame % kRing;
        if (mOpen || !Start() || mUsed[at] >= kAFrame)
        {
            return false;
        }
        mBegin(0x88BF /* GL_TIME_ELAPSED */, mQueries[at][mUsed[at]]);
        mSlots[at][mUsed[at]++] = slot;
        mOpen = true;
        return true;
    }
    void End()
    {
        mEnd(0x88BF);
        mOpen = false;
    }
    // The end of a frame: the oldest frame of the ring is read and its queries are free again.
    void NextFrame()
    {
        if (!Start())
        {
            return;
        }
        mFrame++;
        const int at = mFrame % kRing;
        for (int i = 0; i < mUsed[at]; i++)
        {
            GLuint ns = 0;
            mGetuiv(mQueries[at][i], 0x8866 /* GL_QUERY_RESULT */, &ns);
            mMs[mSlots[at][i]] += static_cast<double>(ns) * 1e-6;
        }
        mUsed[at] = 0;
    }
};
GpuProf sGpuProf;

struct ProfScope
{
    int mSlot;
    Uint64 mStart;
    bool mGpu;
    explicit ProfScope(int slot)
        : mSlot(slot), mStart(slot >= 0 ? SDL_GetTicksNS() : 0), mGpu(slot >= 0 && sGpuProf.Begin(slot))
    {
    }
    ~ProfScope()
    {
        if (mGpu)
        {
            sGpuProf.End();
        }
        if (mSlot >= 0)
        {
            const double ms = static_cast<double>(SDL_GetTicksNS() - mStart) * 1e-6;
            sProfMs[mSlot] += ms;
            sProfFrameMs[mSlot] = ms;
        }
    }
};

void ProfLogFrame()
{
    double total = 0.0;
    for (int i = 0; i < kProfCount; i++)
    {
        total += sProfFrameMs[i];
    }
    char line[448];
    const PortModels3D::UploadMeter meshes = std::exchange(PortModels3D::Uploads(), PortModels3D::UploadMeter());
    int len = snprintf(line, sizeof(line),
                       "[fl] %d period %.2f present %.2f passes %.2f inst %d up %d plan %.2f meshes %d %lld KB %.2f |",
                       sFrameCounter, sProfFramePeriodMs, sProfFramePresentMs, total, PortModels3DDraw::Count(),
                       PortModels3DDraw::DbgUploads(), PortModels3DDraw::DbgPlanMs(), meshes.mMeshes,
                       meshes.mBytes / 1024, meshes.mMs);
    for (int i = 0; i < kProfCount && len > 0 && len < static_cast<int>(sizeof(line)); i++)
    {
        len += snprintf(line + len, sizeof(line) - static_cast<size_t>(len), " %s %.2f", kProfNames[i],
                        sProfFrameMs[i]);
        sProfFrameMs[i] = 0.0;
    }
    sProfFramePresentMs = 0.0;
    fprintf(sProfLog, "%s\n", line);
    fflush(sProfLog);
}

void ProfReport()
{
    if (sProfLog)
    {
        ProfLogFrame();
    }
    if (sProfOn)
    {
        sGpuProf.NextFrame();
    }
    static const int sReportEvery = getenv("REG2_3D_PROFFRAMES") ? atoi(getenv("REG2_3D_PROFFRAMES")) : 120;
    if (!sProfOn || ++sProfFrames < sReportEvery)
    {
        return;
    }
    if (sGpuProf.Start())
    {
        double gpu = 0.0;
        char text[384];
        int at = 0;
        for (int i = 0; i < kProfCount && at < static_cast<int>(sizeof(text)); i++)
        {
            gpu += sGpuProf.mMs[i];
            at += snprintf(text + at, sizeof(text) - static_cast<size_t>(at), ", %s %.2f", kProfNames[i],
                           sGpuProf.mMs[i] / sProfFrames);
            sGpuProf.mMs[i] = 0.0;
        }
        fprintf(stderr, "[gpuprof] passes %.2f%s\n", gpu / sProfFrames, text);
    }
    double total = 0.0;
    for (int i = 0; i < kProfCount; i++)
    {
        total += sProfMs[i];
    }
    char line[512];
    int len = snprintf(line, sizeof(line), "[prof] period %.2f present %.2f | passes %.2f a frame: ",
                       sProfPeriodMs / sProfFrames, sProfPresentMs / sProfFrames, total / sProfFrames);
    for (int i = 0; i < kProfCount && len > 0 && len < static_cast<int>(sizeof(line)); i++)
    {
        len += snprintf(line + len, sizeof(line) - static_cast<size_t>(len), "%s%s %.2f", i ? ", " : "",
                        kProfNames[i], sProfMs[i] / sProfFrames);
        sProfMs[i] = 0.0;
    }
    sProfFrames = 0;
    sProfPeriodMs = 0.0;
    sProfPresentMs = 0.0;
    fprintf(stderr, "%s\n", line);
}

// Set by the touch controls' CAMERA button (RequestViewToggle): a press of V without a keyboard.
bool sViewToggleRequested;

// reG2-3D (turn 858): the ped the camera follows is in a train (Car::IsTrainModel: the Train, the Train Cab, the flat
// wagon, the boxcar) — a ride the player does not steer, on rails and mostly underground.
bool RideInTrain()
{
    if (FRAME_ENV("REG2_3D_TRAINTPP"))
    {
        return false;
    }
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mDrawPlayer : nullptr;
    Ped* pPed = ViewedPed(pPlayer);
    Car* pCar = pPed ? pPed->get_car() : nullptr;
    return pCar && pCar->IsTrainModel();
}

bool EyeViewNow();
extern float sEyeHeadEased[3];

// Starts the camera's way into the head (1), out of it (-1) or ends it at once (0). A change half way turns round there.
void StartEyeDive(int dir)
{
    if (getenv("REG2_3D_NOSWOOP"))
    {
        dir = 0;
    }
    if (sEyeDiveDir == 0)
    {
        sEyeDive = dir < 0 ? 1.0f : 0.0f;
        if (dir > 0)
        {
            // The head of a body that stands; the pose's own head takes over, eased, once the eye is in it.
            sEyeHeadEased[0] = sEyeHeadEased[1] = 0.0f;
            sEyeHeadEased[2] = 0.385f; // kEyeHeight
        }
    }
    sEyeDiveDir = dir;
    sEyeArrive = 1.0f;
}

// V switches the view. Read here rather than through the game's controls: it belongs to the port, and the game's key
// state is the frontend's only.
// The hour the picture is lit for when it is not the game's own: PHOTO MODE's, or REG2_3D_HOUR, for looking at the lighting
// without waiting for the clock. Below 0: the game's.
static float ForcedHour()
{
    if (PortPhoto::Hour() >= 0.0f)
    {
        return PortPhoto::Hour();
    }
    const char* pHour = getenv("REG2_3D_HOUR");
    return pHour ? static_cast<float>(atof(pHour)) : -1.0f;
}

// Turn 1190: PHOTO MODE flies in the 3D picture, whichever view he plays in. The view's own change stands still meanwhile and goes
// on, where it was, once it is over.
static void ViewForPhoto()
{
    static bool sOn;
    static float sWasSwoop;
    static int sWasDir;
    const bool on = PortPhoto::Active() && !Broken3D();
    if (on != sOn)
    {
        sOn = on;
        if (on)
        {
            sPhotoBehind = EyeViewNow() || !sTppOn || sSwoop < 1.0f;
            sWasSwoop = sSwoop;
            sWasDir = sSwoopDir;
        }
        sSwoop = on ? 1.0f : sWasSwoop;
        sSwoopDir = on ? 0 : sWasDir;
        sViewReady = false;
    }
    sPhotoOn = on;
    sTppOn = sTppOn || on;
}

bool PollToggle()
{
    static bool sWasDown;
    if (!sToggleInit)
    {
        sToggleInit = true;
        sEyeView = sEyeView || PortOptions3D::FppEnabled();
        if (PortVR::Wanted())
        {
            // PLAN-VR: the headset starts in the first-person view; V still leaves it (for the flat screen).
            sEyeView = true;
            sView3DOn = 1;
        }
        sSpritesForced = getenv("REG2_3D_SPRITES") != nullptr || getenv("REG2_3D_TOPDOWN3D") != nullptr;
        const char* pEnv = getenv("REG2_3D_TPP");
        if (pEnv && pEnv[0])
        {
            sView3DOn = pEnv[0] == '1' ? 1 : 0;
        }
        else if (getenv("REG2_3D_SELFTEST") || getenv("REG2_3D_TOPDOWN3D"))
        {
            sView3DOn = 1;
        }
        else if (sView3DOn < 0)
        {
            sView3DOn = PortOptions3D::View3DEnabled() ? 1 : 0;
        }
    }
    // Turn 1013: a phone's top-down view is the 3D pipeline's frame too, as a desktop's. Turn 694 had left it the
    // game's own 2D picture ("fast"), but with MODERN LIGHTING that picture runs the full lighting core for every
    // pixel of the native screen: 148 ms a frame on a Mi 9 Lite against 40 ms for the 3D frame, which has the low
    // profile and the render scale — and the two views had different effects. REG2_3D_TD2D forces classic 2D.
    static const bool sClassic2D = getenv("REG2_3D_TD2D") != nullptr;
    // REG2_3D_NOKEY leaves the key alone: a scripted run that presses other keys would otherwise switch the view too.
    const bool* pKeys = SDL_GetKeyboardState(nullptr);
    // REG2_3D_VKEYAT=<frame>[,<frame>...]: a scripted press of V on those frames, so a headless run exercises the
    // view change (and its camera dive) without a keyboard.
    static int sPressFrames[16];
    static int sPressCount = -1;
    if (sPressCount < 0)
    {
        sPressCount = 0;
        const char* pAt = getenv("REG2_3D_VKEYAT");
        while (pAt && *pAt && sPressCount < 16)
        {
            sPressFrames[sPressCount++] = atoi(pAt);
            const char* pComma = strchr(pAt, ',');
            pAt = pComma ? pComma + 1 : pAt + strlen(pAt);
        }
    }
    bool scripted = false;
    for (int i = 0; i < sPressCount; i++)
    {
        scripted = scripted || sPressFrames[i] == sFrameCounter;
    }
    const bool requested = sViewToggleRequested;
    sViewToggleRequested = false;
    const bool inHeadset = PortVR::Running() && !Broken3D() && !getenv("REG2_3D_TOPDOWN3D");
    if (!inHeadset && sVrView)
    {
        sVrView = 0; // the headset is gone: the flat screen has the first person it starts with
        sEyeView = true;
    }
    const bool down = scripted || requested || (!FRAME_ENV("REG2_3D_NOKEY") && pKeys && pKeys[SDL_SCANCODE_V]);
    // Not behind the pause menu, nor for a "v" typed in a network game's chat; and not in a train ride, whose camera
    // is locked to the top-down view (turn 858).
    if (inHeadset)
    {
        // PLAN-VR: the key goes round the headset's own three views, and none of them is the flat screen. No camera flies
        // from one to the next: PortVRPlay::BeginFrame changes them behind a blink. A train is seen from above.
        if (down && !sWasDown && !PortPauseMenu::IsOpen() && !port_ChatTyping() && !RideInTrain())
        {
            PortSettings::SetVrView((PortSettings::VrView() + 1) % 3);
        }
        sWasDown = down;
        const int view = RideInTrain() ? static_cast<int>(PortVRPlay::kViewAbove) : PortSettings::VrView();
        if (view != sVrView || !sView3DOn)
        {
            LogLine("[render3d] view: in the headset %s\n", view == 0 ? "from the eyes" : (view == 1 ? "behind the back" : "from above"));
            sVrView = view;
            sSnapYaw = true;
        }
        sView3DOn = 1;
        sEyeView = view == 0;
        sSwoop = 1.0f;
        sSwoopDir = sEyeDiveDir = 0;
        sEyeArrive = 1.0f;
        sRide = sRideTopDown = sTopDown3D = false;
        sTppOn = true;
        sSpriteLook = view == PortVRPlay::kViewAbove && !PortSettings::TopDownModels();
        PortModels3DDraw::SetSpritesInsteadOfModels(sSpritesForced || sSpriteLook);
        PortModels3DDraw::SetTopDownSprites(sSpriteLook);
        PortPass3D::SetTopDownFrame(false);
        return true;
    }
    if (down && !sWasDown && sSwoopDir == 0 && !PortPauseMenu::IsOpen() && !port_ChatTyping() && !sRide)
    {
        if (Broken3D())
        {
            // There is no 3D view to switch to: say so, instead of a key that does nothing. After the start guard the
            // key is the player asking for the 3D view, as the menu's option is: the next start tries it again.
            if (PortShader::StartSkips3D())
            {
                PortShader::StartRetry();
            }
            ShowNotice3D();
        }
        else if (sView3DOn && !sEyeView)
        {
            // From behind the back into first person: the camera glides into the head (sEyeDive).
            sEyeView = true;
            StartEyeDive(1);
            PortOptions3D::SetFppEnabled(true);
            LogLine("[render3d] view: first person\n");
        }
        else if (sView3DOn)
        {
            // The 3D view stays on for the dive back to the top-down pose; its end turns it off (see PresentTpp).
            sSwoopDir = -1;
            StartEyeDive(EyeViewNow() || sEyeDiveDir > 0 ? -1 : 0);
            sEyeView = false;
            PortOptions3D::SetFppEnabled(false);
        }
        else
        {
            sView3DOn = 1;
            PortOptions3D::SetView3DEnabled(true);
            sSwoop = getenv("REG2_3D_NOSWOOP") ? 1.0f : 0.0f;
            sSwoopDir = sSwoop < 1.0f ? 1 : 0;
            sSnapYaw = true;
            // The 2D picture just gave way to the 3D models: cover the cut with the veil.
            sVeilAfter = 1.0f;
            LogLine("[render3d] view: behind the back (3D); models %d, sprite stand-ins %d, world %d, pass %d\n",
                    PortModels3D::Count(), sSpritesForced ? 1 : 0, PortWorld3D::HasGeometry() ? 1 : 0,
                    PortPass3D::Ready() ? 1 : 0);
        }
    }
    sWasDown = down;
    // reG2-3D (turn 858): a train ride is top-down and locked; the 3D VIEW setting is left alone, so the view the
    // player chose comes back when he gets off.
    const bool ride = RideInTrain();
    if (ride && !sRide)
    {
        // Getting in: from the 3D view the camera dives back to the top-down pose (the V key's dive the other way);
        // the dive's landing (PresentTpp) then holds the top-down. Any other state is locked at once.
        if (sView3DOn == 1 && !sRideTopDown && sSwoopDir == 0 && sSwoop > 0.0f)
        {
            sSwoopDir = -1;
        }
        else
        {
            sRideTopDown = true;
        }
        LogLine("[render3d] view: in a train — top-down, the view locked for the ride (chosen view %s)\n",
                sView3DOn == 1 ? "3D" : "top-down");
    }
    else if (ride)
    {
        // A ride already on: the dive back from the 3D view lands in PresentTpp; anything else is already locked.
        if (sSwoopDir != -1)
        {
            sRideTopDown = true;
        }
    }
    else if (sRide)
    {
        // Getting out: the ride's top-down ends; the 3D view the player chose comes back, with the dive into it.
        sRideTopDown = false;
        if (sView3DOn == 1)
        {
            sSwoop = getenv("REG2_3D_NOSWOOP") ? 1.0f : 0.0f;
            sSwoopDir = sSwoop < 1.0f ? 1 : 0;
            sSnapYaw = true;
            sVeilAfter = 1.0f;
        }
        LogLine("[render3d] view: out of the train — %s again\n", sView3DOn == 1 ? "behind the back (3D)" : "top-down");
    }
    sRide = ride;
    // REG2_3D_RIDEDBG=1: the camera-mode ped's objective and states, the ride flags, once a second — what a script
    // sees while it walks a hidden run onto a train (trains board fails when the train has left: the objective then
    // fails 4 cells away).
    if (FRAME_ENV("REG2_3D_RIDEDBG"))
    {
        static int sDbg;
        Player* pDbgPlayer = gGame_0x40 ? gGame_0x40->mDrawPlayer : nullptr;
        Ped* pDbgPed = ViewedPed(pDbgPlayer);
        if ((sDbg++ % 30) == 0 && pDbgPed)
        {
            LogLine("[ridedbg] objective %d status %d state %d/%d car %d ride %d topdown %d\n", pDbgPed->get_objective(),
                    pDbgPed->GetObjectiveStatus(), pDbgPed->GetPedState(), pDbgPed->GetPedState2(),
                    pDbgPed->get_car() ? 1 : 0, sRide ? 1 : 0, sRideTopDown ? 1 : 0);
        }
    }
    sTppOn = sView3DOn == 1 && !sRideTopDown && !Broken3D();
    ViewForPhoto();
    // Turn 486: the top-down view is drawn through the same 3D pipeline as the 3D view (RENDERER = OPENGL through the
    // GL passes, RENDERER = VULKAN through the Vulkan frame, turn 355), with the game's sprites in place of the
    // models; the game's own 2D frame is skipped then (SkipsWorld2D, HideSprite). REG2_3D_TD2D=1 restores the classic
    // 2D top-down frame for an A/B.
    sTopDown3D = !sTppOn && !sClassic2D && !Broken3D();
    sSpriteLook = sTopDown3D && !PortSettings::TopDownModels();
    PortModels3DDraw::SetSpritesInsteadOfModels(sSpritesForced || sSpriteLook);
    // Turn 540: the top-down frame's cards are the game's 2D picture: the art's own texels, drawn over the world
    // in the game's order (models3d_draw.cpp: SpriteTextureCrisp, depth test off).
    PortModels3DDraw::SetTopDownSprites(sSpriteLook);
    // Without the faces the bake added, in both back-ends; the Vulkan one also skips the post pass (RenderFullFrame).
    PortPass3D::SetTopDownFrame(sTopDown3D);
    // The steering swap that used to sit here is gone: it existed only because the 3D camera built its right vector
    // the other way round and every "the steering is inverted" report was that mirror (see BuildCamera).
    return sTppOn;
}

// ---------------------------------------------------------------------------------------------------------------
// The walking cycle of each body on screen and the map's own light table live here, next to the frame-time and the
// frame counter they need.
// ---------------------------------------------------------------------------------------------------------------

// What the view keeps from frame to frame of a body or a car it draws: one table per kind of state, by the game's own
// sprite or car. It has room for more than are ever drawn at once, and the one that was not drawn for the longest time
// makes way. A state that is new has mLastFrame 0; the caller fills it in and sets mLastFrame.
const int kKeptStates = 192;

template <typename T>
T& KeptState(T (&states)[kKeptStates], const void* pKey)
{
    T* pOldest = states;
    for (T& state : states)
    {
        if (state.mKey == pKey)
        {
            return state;
        }
        if (state.mLastFrame < pOldest->mLastFrame)
        {
            pOldest = &state;
        }
    }
    *pOldest = T{pKey};
    return *pOldest;
}

// A pedestrian's gait is a function of the ground it has covered, not of the clock: keyed by the game's own sprite, so
// a body standing still keeps its feet together and one walking swings its legs with the distance it covers. The
// cadence follows that distance with a stride the body's own speed picks from walk to run, so the feet do not slide
// over the road: `swing` is how much of the stride shows and `run` how far the run has taken over from the walk.
struct PedWalk
{
    const void* mKey;
    float mX, mY;
    float mPhase;
    float mSwing;
    float mRun;
    float mSpeed;
    int mLastFrame;
};

// The strides, in cells covered by one full cycle (two steps), and the speeds the blend turns on at. The game's
// characters move in whole sixty-fourths of a cell per logic tick, which is where the three speeds come from: a slow
// walk 0.47 cells a second, a walk 0.94 and a run 1.89 (measured on a street with REG2_3D_GAITDBG=1, which logs the
// speed each body is drawn at). The game's own walk cycle is six sprite frames, one every third tick (33 ms) = 1.67
// cycles a second, and eight frames every second tick = 1.89 a second for the run: a walk of 0.94 is a 0.56 cell
// stride and a run of 1.89 a whole cell, so the feet cover the road they are drawn over. A body barely moving takes
// a short shuffle instead of a long stride on the spot.
const float kPedStrideRest = 0.30f;
const float kPedWalkStride = 0.50f;
const float kPedRunStride = 1.00f;
const float kPedStandSpeed = 0.10f;
const float kPedWalkSpeed = 0.94f;
const float kPedRunSpeed = 1.80f;

float Clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// A smoothstep between two speeds: what makes the pose pass through the strides between a walk and a run instead of
// cutting from one to the other at a threshold.
float PedBlend(float speed, float lo, float hi)
{
    const float t = Clamp01((speed - lo) / (hi - lo));
    return t * t * (3.0f - 2.0f * t);
}

PedWalk sPedWalk[kKeptStates];
float sWalkDt = 1.0f / 60.0f;
// The same frame in the world's own time: a quarter of it while the WEAPON WHEEL or the RADIO DIAL is up, none in a
// pause.
float sWorldDt = 1.0f / 60.0f;

// `animState` is the game's own Char_Anim_state: its walk and run cycles keep playing while the body stands still
// (walking into a wall, turning on the spot), and the port needs that state to time a step it cannot measure. `dt` is
// the world's time, as the ground a body covers is; when none passed, the pose stays as it was.
void PedGait(const void* pKey, float x, float y, float dt, float* pPhase, float* pSwing, float* pRun, float* pSpeed,
             int animState)
{
    PedWalk* pSlot = &KeptState(sPedWalk, pKey);
    if (!pSlot->mLastFrame)
    {
        pSlot->mX = x;
        pSlot->mY = y;
    }
    const float dx = x - pSlot->mX, dy = y - pSlot->mY;
    const float distance = sqrtf(dx * dx + dy * dy);
    pSlot->mX = x;
    pSlot->mY = y;
    pSlot->mLastFrame = sFrameCounter;
    // A body teleports (a respawn, a script) rather than walking: that jump is not a stride.
    if (dt > 0.0f && distance < 1.5f)
    {
        // The speed that drives the blend is smoothed: one slow frame (a turn, a step off a kerb) must not make the
        // body stumble between a walk and a run.
        const float smoothing = Clamp01(dt * 10.0f);
        pSlot->mSpeed += (distance / dt - pSlot->mSpeed) * smoothing;
        float amp = Clamp01((pSlot->mSpeed - kPedStandSpeed) / (kPedWalkSpeed - kPedStandSpeed));
        float run = PedBlend(pSlot->mSpeed, kPedWalkSpeed, kPedRunSpeed);
        // The game keeps a body in its walk or run cycle when it cannot move — walking into a wall, turning on the
        // spot, shuffling in a crowd — and its own sprite goes on flicking through those frames. Timed only from the
        // ground it covers, the 3D body had no cycle at all in that state and stood frozen mid-step, so the game's
        // own state times the step: a walk is eight of its frames of 0.1 s, a run eight of a 1/15 s.
        const bool walkCycle = animState == Char_Anim_state::Walking_0 || animState == Char_Anim_state::Running_1;
        const bool running = animState == Char_Anim_state::Running_1;
        const bool inPlace = walkCycle && amp < 0.35f;
        if (inPlace)
        {
            amp = running ? 0.80f : 0.45f;
            run = running ? 1.0f : 0.0f;
        }
        pSlot->mSwing += (amp - pSlot->mSwing) * smoothing;
        pSlot->mRun += (run - pSlot->mRun) * smoothing;
        const float stride = kPedStrideRest + (kPedWalkStride - kPedStrideRest) * amp +
                             (kPedRunStride - kPedWalkStride) * pSlot->mRun;
        if (inPlace)
        {
            pSlot->mPhase += dt / (running ? 8.0f / 15.0f : 0.8f) * 6.2831853f;
        }
        else
        {
            pSlot->mPhase += distance / stride * 6.2831853f;
        }
    }
    *pPhase = pSlot->mPhase;
    *pSwing = pSlot->mSwing;
    *pRun = pSlot->mRun;
    if (pSpeed)
    {
        *pSpeed = pSlot->mSpeed;
    }
}

// A light kept from frame to frame so it can fade instead of appearing: nothing in a lit street switches on between
// two frames, and a headlight that pops into existence reads as a rendering bug, not as a car arriving.
struct SmoothLight
{
    float mX, mY, mZ;
    float mR, mG, mB;
    float mRange;
    float mCeiling;
    float mDirX, mDirY, mWidth, mBeam;
    float mLevel;
    int mAge;
    bool mActive;
};

// A place for each light of the frame and for as many that are fading out: without a free one, a new light takes the
// place of another that is still lit, and that one begins again from dark.
const int kSmoothLightCap = 2 * PortPass3D::kMaxDynLights;
SmoothLight sSmoothLights[kSmoothLightCap];
int sSmoothLightCount;
bool sSmoothReady;
// The lights this frame's view leaves out (GatherFrameLights' cull), of this frame and the last one. They burn all the same.
struct UnseenLight
{
    float mX, mY, mZ;
    bool mBehind; // in the view, but behind the houses
};
std::vector<UnseenLight> sUnseenLights, sUnseenBefore;

const UnseenLight* UnseenAt(const std::vector<UnseenLight>& lights, float x, float y, float z)
{
    for (const UnseenLight& l : lights)
    {
        const float dx = l.mX - x, dy = l.mY - y, dz = l.mZ - z;
        if (dx * dx + dy * dy + dz * dz < 0.36f)
        {
            return &l;
        }
    }
    return nullptr;
}

// Eases this frame's lights towards the last frame's: a light that appears starts at zero and rises, one that goes
// away falls to zero before it is dropped. `dt` is the frame time in seconds. The output keeps every active light
// first and only gives the remaining slots to lights that are fading out, so a busy street cannot push a lit lamp
// out of the shader's uniform array for a frame (which read as lights switching on and off).
void SmoothLights(PortPass3D::DynamicLight* pOut, int* pCount, float dt, int capacity)
{
    const int inCount = *pCount;
    const bool first = !sSmoothReady;
    sSmoothReady = true;
    const float rise = dt * 6.0f;
    const float fall = dt * 4.0f;
    // While the view turns (45 degrees a second and more) the lights that come in with it are lit at once: among so many in a
    // night street the frame's budget gives other ones their place with every turn, and nobody sees them switch on.
    static PortPass3D::Vec3 sWasAhead;
    const PortPass3D::Vec3 ahead = PortPass3D::GetCamera().mFwd;
    const bool turning = ahead.mX * sWasAhead.mX + ahead.mY * sWasAhead.mY + ahead.mZ * sWasAhead.mZ < cosf(0.785f * dt);
    sWasAhead = ahead;
    bool used[kSmoothLightCap] = {false};
    for (int i = 0; i < inCount && i < capacity; i++)
    {
        const PortPass3D::DynamicLight& light = pOut[i];
        int match = -1;
        float best = 4.0f; // matched within 2 cells: the same lamp, not a neighbour
        for (int j = 0; j < sSmoothLightCount; j++)
        {
            if (used[j])
            {
                continue;
            }
            const float dx = sSmoothLights[j].mX - light.mPos.mX;
            const float dy = sSmoothLights[j].mY - light.mPos.mY;
            const float dz = sSmoothLights[j].mZ - light.mPos.mZ;
            const float d = dx * dx + dy * dy + dz * dz;
            if (d < best)
            {
                best = d;
                match = j;
            }
        }
        if (match < 0)
        {
            if (sSmoothLightCount >= kSmoothLightCap)
            {
                // Reuse the slot closest to gone: a new light wins the free slot over a nearly faded one.
                float lowest = 2.0f;
                for (int j = 0; j < sSmoothLightCount; j++)
                {
                    if (!used[j] && sSmoothLights[j].mLevel < lowest)
                    {
                        lowest = sSmoothLights[j].mLevel;
                        match = j;
                    }
                }
                if (match < 0)
                {
                    continue;
                }
            }
            else
            {
                match = sSmoothLightCount++;
            }
            sSmoothLights[match].mLevel = first || turning ? 1.0f : 0.0f;
            sSmoothLights[match].mAge = 0;
        }
        used[match] = true;
        SmoothLight& kept = sSmoothLights[match];
        // Turn 1164: one that the view had left out is lit as the view comes to it. It used to rise from dark: a turn of the head
        // in a headset was over before the street it had turned to was lit.
        if (kept.mLevel < 1.0f && UnseenAt(sUnseenBefore, light.mPos.mX, light.mPos.mY, light.mPos.mZ))
        {
            kept.mLevel = 1.0f;
        }
        kept.mX = light.mPos.mX;
        kept.mY = light.mPos.mY;
        kept.mZ = light.mPos.mZ;
        kept.mR = light.mColour.mX;
        kept.mG = light.mColour.mY;
        kept.mB = light.mColour.mZ;
        kept.mRange = light.mRange;
        kept.mCeiling = light.mCeiling;
        kept.mDirX = light.mDirX, kept.mDirY = light.mDirY;
        kept.mWidth = light.mWidth, kept.mBeam = light.mBeam;
        kept.mAge = 0;
        kept.mActive = true;
        kept.mLevel = kept.mLevel + (1.0f - kept.mLevel) * (rise > 1.0f ? 1.0f : rise);
    }
    for (int j = 0; j < sSmoothLightCount; j++)
    {
        SmoothLight& kept = sSmoothLights[j];
        if (!used[j])
        {
            kept.mActive = false;
            const UnseenLight* pUnseen = UnseenAt(sUnseenLights, kept.mX, kept.mY, kept.mZ);
            if (pUnseen && !pUnseen->mBehind)
            {
                kept.mLevel = 0.0f; // lights nothing in the picture: its place goes to another
                kept.mAge = 3;
                continue;
            }
            kept.mLevel -= kept.mLevel * (fall > 1.0f ? 1.0f : fall);
            kept.mAge++;
        }
    }
    for (int j = 0; j < sSmoothLightCount; j++)
    {
        if (sSmoothLights[j].mLevel <= 0.02f && sSmoothLights[j].mAge > 2)
        {
            sSmoothLights[j] = sSmoothLights[--sSmoothLightCount];
            j--;
        }
    }
    int out = 0;
    for (int pass = 0; pass < 2 && out < capacity; pass++)
    {
        for (int j = 0; j < sSmoothLightCount && out < capacity; j++)
        {
            const SmoothLight& kept = sSmoothLights[j];
            if ((pass == 0) != kept.mActive)
            {
                continue;
            }
            PortPass3D::DynamicLight& light = pOut[out++];
            light.mPos = {kept.mX, kept.mY, kept.mZ};
            light.mColour = {kept.mR * kept.mLevel, kept.mG * kept.mLevel, kept.mB * kept.mLevel};
            light.mRange = kept.mRange;
            light.mCeiling = kept.mCeiling;
            light.mDirX = kept.mDirX, light.mDirY = kept.mDirY;
            light.mWidth = kept.mWidth, light.mBeam = kept.mBeam;
        }
    }
    *pCount = out;
}

// The sun, from the level's own clock — one continuous curve over the whole 24 hours, not a set of branches.
//
// There used to be a `if (elevation < -0.08) { ...moon...; return; }` in the middle of this: the moment the sun
// dipped that low the direction flipped to the moon, the colour jumped from warm to blue and the ambient with it —
// a visible step at dusk and another at dawn. Everything here is now a blend of three presets (day, dusk, night) by
// smooth weights, and the direction is a blend of the sun's own and the moon's, so there is nothing left to snap.
// How much of the light is daylight this frame (0 at night, 1 at noon), as the curve below computed it. The lamps
// and the headlights are switched by this, not by the light's brightness: at dusk the sun is dim but warm and still
// bright enough to fool a luma test into keeping the cars dark.
float sSunDayWeight = 1.0f;

PortPass3D::Sun SunForState(float hour, const PortDayNight::LevelLighting& light, const PortPass3D::Vec3& centre);

// REG2_3D_DEFDBG=<comma separated object ids>: what the game's own object table says about those models — the sprite
// type and base index, how many frames it has and how large the game thinks it is. An object the level holds no
// instance of (the script crane's parts) exists only in that table, so this is the way to find its art.
void DumpObjectDefinitions()
{
    const char* pList = getenv("REG2_3D_DEFDBG");
    if (!pList || !*pList || !gObjectDefinitions || !gGtx_0x106C)
    {
        return;
    }
    const char* p = pList;
    while (*p)
    {
        char* pEnd = nullptr;
        const long id = strtol(p, &pEnd, 10);
        if (pEnd == p)
        {
            break;
        }
        p = pEnd;
        while (*p == ',' || *p == ' ')
        {
            p++;
        }
        const ObjectDefinition* pDef = gObjectDefinitions->GetObjectDefinition(static_cast<s32>(id));
        if (!pDef)
        {
            fprintf(stderr, "[defdbg] object %ld: no definition\n", id);
            continue;
        }
        const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(pDef->mSpriteType, pDef->mBaseSpriteIdx);
        fprintf(stderr,
                "[defdbg] object %ld: sprite type %d base %d true %d frames %d palette %d remap %d, %.2f x %.2f x %.2f "
                "cells, shadows %d\n",
                id, static_cast<int>(pDef->mSpriteType), static_cast<int>(pDef->mBaseSpriteIdx),
                static_cast<int>(trueIdx), static_cast<int>(pDef->mNumFrames) & 0xFF,
                static_cast<int>(pDef->mPaletteType), static_cast<int>(pDef->mRemap),
                ToF(pDef->mWidth), ToF(pDef->mHeight), ToF(pDef->mDepth),
                static_cast<int>(pDef->mHasShadows));
    }
}

// REG2_3D_POOLDBG=1: every object the level actually holds, walked from the live sprite list rather than from what
// happens to be in front of the camera. The camera only ever sees a few cells; a bush that is never drawn is still
// in this list, and this is the only way to tell "the level has no bushes" from "the bush is not drawn".
void DumpObjectPool()
{
    static int sObjectCounts[1024];
    static int sSpriteTypes[16];
    memset(sObjectCounts, 0, sizeof(sObjectCounts));
    memset(sSpriteTypes, 0, sizeof(sSpriteTypes));
    int total = 0;
    if (!gObject_5C)
    {
        fprintf(stderr, "[pooldbg] no object manager\n");
        return;
    }
    // Every object pool, not the object manager's own list: that one only holds the definitions the game marks as
    // "listed" (the ones it has to trim), and it was empty in a street full of objects.
    for (Object* pObject = gObject_2C_Pool ? gObject_2C_Pool->GetFirstUsed() : NULL; pObject; pObject = pObject->mpNext)
    {
        total++;
        const int idx = pObject->mModel;
        if (idx >= 0 && idx < 1024)
        {
            sObjectCounts[idx]++;
        }
        if (pObject->mSprite)
        {
            const int type = static_cast<int>(pObject->mSprite->mSpriteTypeEnum);
            if (type >= 0 && type < 16)
            {
                sSpriteTypes[type]++;
            }
        }
    }
    fprintf(stderr, "[pooldbg] %d sprites in the list; by sprite type:", total);
    for (int i = 0; i < 16; i++)
    {
        if (sSpriteTypes[i])
        {
            fprintf(stderr, " %d:%d", i, sSpriteTypes[i]);
        }
    }
    fprintf(stderr, "\n[pooldbg] by object idx:");
    for (int i = 0; i < 1024; i++)
    {
        if (sObjectCounts[i])
        {
            fprintf(stderr, " %d:%d", i, sObjectCounts[i]);
        }
    }
    fprintf(stderr, "\n");
    // REG2_3D_POOLDUMP=<csv>: the same objects with where they are and which sprite they show, so a spot seen in a
    // screenshot (a sign, a lamp, a statue) can be found in the level by its sprite instead of walked to.
    if (const char* pDump = getenv("REG2_3D_POOLDUMP"))
    {
        if (*pDump)
        {
            FILE* pFile = fopen(pDump, "w");
            if (pFile)
            {
                fprintf(pFile, "x,y,z,object,sprite_type,sprite_idx,palette,remap\n");
                for (Object* pObject = gObject_2C_Pool ? gObject_2C_Pool->GetFirstUsed() : NULL; pObject;
                     pObject = pObject->mpNext)
                {
                    const Sprite* pS = pObject->mSprite;
                    if (!pS)
                    {
                        continue;
                    }
                    fprintf(pFile, "%.2f,%.2f,%.2f,%d,%d,%d,%d,%d\n", pS->mXy.x.ToFloat(), pS->mXy.y.ToFloat(),
                            pS->mZpos.ToFloat(), static_cast<int>(pObject->mModel),
                            static_cast<int>(pS->mSpriteTypeEnum), static_cast<int>(pS->mTypeSpriteIdx),
                            static_cast<int>(pS->mPaletteType), static_cast<int>(pS->mRemap));
                }
                fclose(pFile);
                fprintf(stderr, "[pooldbg] %d objects -> %s\n", total, pDump);
            }
        }
    }
}

// REG2_3D_SUNDBG=1: the whole 24 hours at half-hour steps, so the cycle can be checked for steps by arithmetic
// instead of by driving around for a day.
void DumpSunCycle()
{
    for (float h = 0.0f; h < 24.0f; h += 0.5f)
    {
        const PortDayNight::LevelLighting light = PortDayNight::LightingAtHour(h);
        const PortPass3D::Sun sun = SunForState(h, light, {0.0f, 0.0f, 0.0f});
        fprintf(stderr,
                "[sundbg] %5.1f dir %+.3f %+.3f %+.3f tint %.3f %.3f %.3f shadeLo %.3f strength %.3f sky %.3f %.3f "
                "%.3f day %.3f ambient %.3f %.3f %.3f lights %.3f\n",
                h, sun.mToSun.mX, sun.mToSun.mY, sun.mToSun.mZ, sun.mColour.mX, sun.mColour.mY, sun.mColour.mZ,
                sun.mShadeLo, sun.mStrength, sun.mSky.mX, sun.mSky.mY, sun.mSky.mZ, sSunDayWeight, sun.mAmbient.mX,
                sun.mAmbient.mY, sun.mAmbient.mZ, light.mLights);
    }
}
// The same weight after the frame-to-frame easing: the lamps follow this one.
float sSunDayWeightEased = 1.0f;

PortPass3D::Sun SunForState(float hour, const PortDayNight::LevelLighting& light, const PortPass3D::Vec3& centre)
{
    (void)centre;
    const float pi = 3.14159265f;
    const float dayAngle = (hour - 6.0f) / 12.0f * pi; // 0 at 06:00, pi at 18:00
    // The sun's path: the azimuth turns from the east (06:00) through the south to the west (18:00), and the
    // elevation rises and falls with the hour. The old vector held a constant north-south tilt and let the height
    // fall off with the sine, so at noon the sun stood at 0.91 and a two-level house threw a shadow shorter than
    // itself (0.45 of its height), which is why the daytime shadows were a thin dark line under the walls while
    // the night's lamp shadows — a perspective map from one block up — read as a real shadow. The curve below puts
    // midday at 0.78 and leaves the afternoon long: 0.80 of the height at 12:00, 1.4 at 15:00, 2.7 at 17:00.
    const float azimuthLen = sqrtf(cosf(dayAngle) * cosf(dayAngle) + 0.45f * 0.45f);
    float sunElevation = 0.20f + 0.58f * sinf(dayAngle);
    sunElevation = sunElevation < 0.02f ? 0.02f : (sunElevation > 0.92f ? 0.92f : sunElevation);
    const float sunFlat = sqrtf(1.0f - sunElevation * sunElevation);
    PortPass3D::Vec3 sunDir = {cosf(dayAngle) / azimuthLen * sunFlat, -0.45f / azimuthLen * sunFlat, sunElevation};
    const float sunLen = sqrtf(sunDir.mX * sunDir.mX + sunDir.mY * sunDir.mY + sunDir.mZ * sunDir.mZ);
    if (sunLen > 1e-4f)
    {
        sunDir.mX /= sunLen;
        sunDir.mY /= sunLen;
        sunDir.mZ /= sunLen;
    }

    // The weights come from the game's own lighting state, not from the sun's elevation: the top-down view is the
    // authority on what time of day it is (it is the one the clock, the options' fixed NOON/DUSK look and the
    // cycle all drive), and reading the same numbers is what keeps the two views in step.
    const float day = light.mDay;
    const float night = 1.0f - day;
    const float dusk = 4.0f * day * night;
    sSunDayWeight = day;

    PortPass3D::Sun sun;
    // The level's own ambient, untouched: this is the number the top-down view multiplies its tiles by, so the 3D
    // view multiplies by it too. A tile at NOON comes out as its art (ambient 1), at night as the dim blue-green the
    // original draws — the same colour in both views, because it is the same number.
    sun.mAmbient = {light.mAmbientR, light.mAmbientG, light.mAmbientB};

    // The sun is only a shape on top of that light: a flat lit surface keeps all of it (Shade measures the shape
    // against a flat surface, so a road or a roof comes out exactly the top-down brightness at any hour), a face
    // turned from the sun and a shadowed face keep `mShadeLo`. It was 0.46 — chosen while the normals were inverted
    // and the whole level sat at the floor, so lowering it only darkened the picture; with the shape working a
    // 0.30 dip is a shadow you see, and 0.70 keeps a shaded street within the top-down view's brightness instead of
    // at half of it. At night, when the level is mostly ambient and lamps, it stays soft so the moon does not carve
    // the picture into halves the 2D view has not.
    // 0.50 by day: a shadowed face keeps half its light, which is a shadow you see from a street rather than the
    // 30 % dip the 0.70 was. Turn 387: the night floor is hardly lifted any more (0.60) and the moon carries its own
    // weight (0.50-0.60, below): with the old 0.66 floor and 0.28-0.42 moon the moon shadow was a 10 % dip, which
    // made a building throw no shadow at all at night. The shade sits on the ambient (sky/moon) term only now (Shade,
    // kSceneFS), so a lamp pool still fills a moon shadow in by its share and the shadow shows where the moon is
    // the light — a wall, a roof, a street between the pools.
    sun.mShadeLo = 0.50f + 0.10f * night;
    // REG2_3D_SHADELO=<0..1>: the shape's floor (a shadowed face, a face turned from the sun), for measuring the
    // brightness against the top-down view with tools/audit_colour.py instead of rebuilding for every value.
    if (const char* pShadeLo = getenv("REG2_3D_SHADELO"))
    {
        const float value = static_cast<float>(atof(pShadeLo));
        if (value > 0.0f && value <= 1.0f)
        {
            sun.mShadeLo = value;
        }
    }

    // The tint of that shape: almost neutral by day, magenta at dusk (turn 973, the Race render's pink half-light:
    // red the strongest, green the weakest), cold under the moon (luminance about 1, so it tints the light without
    // dimming or lifting the level).
    const PortPass3D::Vec3 dayTint = {1.00f, 0.99f, 0.97f};
    const PortPass3D::Vec3 duskTint = {1.08f, 0.94f, 1.03f};
    const PortPass3D::Vec3 nightTint = {0.90f, 0.95f, 1.04f};
    PortPass3D::Vec3 tint = {nightTint.mX + (dayTint.mX - nightTint.mX) * day,
                             nightTint.mY + (dayTint.mY - nightTint.mY) * day,
                             nightTint.mZ + (dayTint.mZ - nightTint.mZ) * day};
    // Only the low sun is warm: `dusk` is 0 at full night, so the light keeps the cold moon tint there.
    const float warmMix = dusk * 0.85f;
    sun.mColour = {tint.mX + (duskTint.mX - tint.mX) * warmMix, tint.mY + (duskTint.mY - tint.mY) * warmMix,
                   tint.mZ + (duskTint.mZ - tint.mZ) * warmMix};

    // Turn 549: physical ambient global illumination (replaces the turn 329/363 night-only hemisphere). The ambient
    // the shader lights a surface with is a sky/ground irradiance pair weighted by the surface's cosine to each
    // hemisphere and by the baked sky visibility (SceneSkyVisibility, Shade in lighting.glsl):
    //   - the sky dome's light: cool by day, warm amber while the sun is low (sunset), moonlit blue at night;
    //     brightest with the sun high. A roof or an open street takes it whole; a wall half; under a deck nothing.
    //   - the bounce off the sunlit ground: warm, strongest at noon when the sun is high over the streets, almost
    //     gone at night (the lamps carry their own bounce, kLampBounce). A wall and an underside take it whole, a
    //     roof none of it.
    // Both are expressed relative to the level's flat ambient (uAmbientLight multiplies them in the shader), so the
    // level's own night ambient dims them with the picture; mAmbientHemi is the GI weight (REG2_3D_AMBIENTHEMI: 0
    // returns the flat ambient).
    {
        // Turn 654: the by-day sky is 1.26/1.33/1.44 instead of 1.50/1.58/1.72: the GI redistributes the level's
        // flat ambient (a roof or an open street takes the sky, a wall leans to the street's bounce), it should not
        // lift the whole day picture above the top-down one it is built from. Measured at noon, same camera, clear
        // weather (Vulkan default vs the OpenGL renderer, which has the flat ambient only): whole frame
        // 65.6/70.7/65.6 against 72.4/76.1/69.1 at 1.06/1.11/1.21 — too dark; 77.8/82.3/75.7 at the old values —
        // the user's "in the daytime the picture is over-lit". Night and dusk keep their values.
        const PortPass3D::Vec3 nightSky = {1.30f, 1.48f, 1.98f};
        // Turn 973: the dusk hemisphere is magenta (the Race render's pink sky light: red the strongest, blue above
        // green) instead of amber — the sky's light and the light the ground throws back at the half-light.
        const PortPass3D::Vec3 duskSky = {1.78f, 1.24f, 1.30f};
        const PortPass3D::Vec3 daySky = {1.26f, 1.33f, 1.44f};
        const PortPass3D::Vec3 nightGround = {0.42f, 0.41f, 0.38f};
        const PortPass3D::Vec3 duskGround = {0.96f, 0.70f, 0.62f};
        const PortPass3D::Vec3 dayGround = {0.85f, 0.77f, 0.62f};
        const PortPass3D::Vec3 skyBase = {nightSky.mX + (daySky.mX - nightSky.mX) * day,
                                          nightSky.mY + (daySky.mY - nightSky.mY) * day,
                                          nightSky.mZ + (daySky.mZ - nightSky.mZ) * day};
        const PortPass3D::Vec3 groundBase = {nightGround.mX + (dayGround.mX - nightGround.mX) * day,
                                             nightGround.mY + (dayGround.mY - nightGround.mY) * day,
                                             nightGround.mZ + (dayGround.mZ - nightGround.mZ) * day};
        const PortPass3D::Vec3 sky = {skyBase.mX + (duskSky.mX - skyBase.mX) * warmMix,
                                      skyBase.mY + (duskSky.mY - skyBase.mY) * warmMix,
                                      skyBase.mZ + (duskSky.mZ - skyBase.mZ) * warmMix};
        const PortPass3D::Vec3 ground = {groundBase.mX + (duskGround.mX - groundBase.mX) * warmMix,
                                         groundBase.mY + (duskGround.mY - groundBase.mY) * warmMix,
                                         groundBase.mZ + (duskGround.mZ - groundBase.mZ) * warmMix};
        sun.mAmbientSky = {sky.mX * sun.mColour.mX, sky.mY * sun.mColour.mY, sky.mZ * sun.mColour.mZ};
        sun.mAmbientGround = {ground.mX * sun.mColour.mX, ground.mY * sun.mColour.mY, ground.mZ * sun.mColour.mZ};
        // REG2_3D_AMBIENTHEMI=<scale>: the GI weight (0 returns the flat ambient, 1 full GI, up to 3 to measure).
        static const float sHemiScale = [] {
            const char* pSwitch = getenv("REG2_3D_AMBIENTHEMI");
            const float value = pSwitch && *pSwitch ? static_cast<float>(atof(pSwitch)) : 1.0f;
            return value < 0.0f ? 0.0f : (value > 3.0f ? 3.0f : value);
        }();
        sun.mAmbientHemi = sHemiScale;
    }

    // The sky behind the fog: its own day/night curve, kept close to neutral so it belongs to the same picture as
    // an ambient-lit street.
    // Turn 968: the night sky carries the city glow of the concept art. The Anywhere City street's night sky
    // (Artwork-AnywhereCity-GTA2, the same street on the Sketch-Sheet) is a warm violet #291F27 — linear
    // 0.022 / 0.014 / 0.020: red and blue equal, green two thirds — and the dusk-race render's sky is magenta
    // #55243D: both a city's light pollution (sodium lamps and lit windows on a dark sky), not the cold navy the
    // curve had (0.030 0.038 0.060: green above red, blue twice the red, a night-sky colour from a dark place).
    // In turn 968 the new colour kept the old luminance (0.0427) so the weather palette's dayness scale, the fog's
    // brightness and the moon's disc did not move — only the hue was the city's; turn 973 then takes that luminance a
    // quarter down (0.0427 -> 0.0307) for the user's darker nights (see the nightSky comment below).
    // REG2_3D_NIGHTSKY=0 returns the old navy for an A/B.
    static const bool sNightGlow = [] {
        const char* pSwitch = getenv("REG2_3D_NIGHTSKY");
        return !(pSwitch && *pSwitch && *pSwitch == '0');
    }();
    // Turn 973: the half-light sky is the Race render's magenta (#5E304C: R/B 1.23, G/B 0.64) instead of warm
    // brown — WeatherSky() tints the dome, the fog colour and the water's reflection by this clock' hue, so the
    // whole sunset goes pink-violet with a warm band only toward the sun. The luminance (0.27) is the old one's
    // (0.263), so the dusk's own brightness curve does not move.
    const PortPass3D::Vec3 daySky = {0.46f, 0.53f, 0.64f};
    const PortPass3D::Vec3 duskSky = {0.34f, 0.20f, 0.27f};
    // Turn 973: the same city-glow hue a quarter darker — 0.050 0.031 0.046 -> 0.036 0.0225 0.033 (luma 0.0427 ->
    // 0.0307, the ratios untouched). The user's darker nights: with the street ambient at 0.20 the sky was the
    // brightest thing in a night frame, where the art's night sky is a dark backdrop that the street and its lamps
    // sit in front of.
    PortPass3D::Vec3 nightSky = {0.036f, 0.0225f, 0.033f};
    if (!sNightGlow)
    {
        nightSky = {0.030f, 0.038f, 0.060f};
    }
    sun.mSky = {nightSky.mX + (daySky.mX - nightSky.mX) * day,
                nightSky.mY + (daySky.mY - nightSky.mY) * day,
                nightSky.mZ + (daySky.mZ - nightSky.mZ) * day};
    sun.mSky = {sun.mSky.mX + (duskSky.mX - sun.mSky.mX) * warmMix,
                sun.mSky.mY + (duskSky.mY - sun.mSky.mY) * warmMix,
                sun.mSky.mZ + (duskSky.mZ - sun.mSky.mZ) * warmMix};

    // The direction: the sun while it is the light, the moon at night. Neither of them goes under, and the sun does
    // not sink to the horizon either: at 18:00 — where the
    // game's clock starts — an elevation of 0.10 put a whole street in the shade of its own buildings and the picture
    // at half the brightness of the top-down view (tools/audit_colour.py). 0.78 is the lowest elevation the sun is
    // held at: tools/suncheck.py showed that under 0.35 a street between ordinary blocks has no sunlit patch at all
    // after noon (the top-down view then showed no shadows because there was no lit road for them to sit next to),
    // while 0.78 leaves 12-18 % of the road in sun at every hour — enough for the building shadow to read against
    // it instead of the whole street sitting at shadeLo. REG2_3D_SUNZ overrides it for measuring.
    static const float sMinSunZ = [] {
        const char* pSwitch = getenv("REG2_3D_SUNZ");
        const float value = pSwitch && *pSwitch ? static_cast<float>(atof(pSwitch)) : 0.62f;
        return value < 0.02f ? 0.02f : (value > 0.9f ? 0.9f : value);
    }();
    PortPass3D::Vec3 sunHeld = sunDir;
    // Turn 1137: held there, every shadow from three in the afternoon on was as long as the next. The held height still
    // sinks a little with the sun: a shadow is 0.8 of its caster at noon, 1.3 at three and 1.7 at six.
    static const bool sSunZFixed = getenv("REG2_3D_SUNZ") != nullptr;
    const float held = sSunZFixed ? sMinSunZ : fminf(0.50f + 0.12f * fmaxf(sunHeld.mZ - 0.20f, 0.0f) / 0.42f, sMinSunZ);
    if (sunHeld.mZ < sMinSunZ)
    {
        const float flat = sqrtf(sunHeld.mX * sunHeld.mX + sunHeld.mY * sunHeld.mY);
        if (flat > 1e-4f)
        {
            const float k = sqrtf(1.0f - held * held) / flat;
            sunHeld.mX *= k;
            sunHeld.mY *= k;
            sunHeld.mZ = held;
        }
    }
    // The moon rides opposite the sun and its own height follows the night: low at dusk and dawn, highest at
    // midnight, so its shadow is long in the evening and short at three in the morning.
    const float moonRise = -sinf(dayAngle) > 0.0f ? -sinf(dayAngle) : 0.0f;
    const float moonZ = 0.42f + 0.30f * moonRise;
    PortPass3D::Vec3 moonDir = {-sunDir.mX, -sunDir.mY, moonZ};
    const float moonLen = sqrtf(moonDir.mX * moonDir.mX + moonDir.mY * moonDir.mY + moonDir.mZ * moonDir.mZ);
    moonDir.mX /= moonLen;
    moonDir.mY /= moonLen;
    moonDir.mZ /= moonLen;

    // How strong the directional light is this hour: the sun climbs from 0.60 of its strength at sunrise (its
    // elevation 0.20) to full at noon (0.78). Turn 387: the moon is a real directional light again (0.50-0.60, it
    // rises with the night) — at the old 0.28-0.42 with the 0.66 floor the moon shadow was a 10 % dip and no
    // building cast one at night. The 0.60 floor and the 0.50-0.60 moon make it a 20-24 % dip: a building's
    // shadow reads on the street, without the 36 % drop the first pass of this turn gave (night frames measured
    // 12-16 % darker than before, which took the level too far from the top-down view's own night). The wider PCF
    // kernel of the night (uShadowSoft, pass3d.cpp: 1.8 instead of the old 3.4) and the ambient-only weight in
    // Shade/kSceneFS (a lamp pool fills a moon shadow in by its share) keep it a soft, weighted shadow rather than
    // the noon contrast.
    // SceneSunTerm scales its shape by it, so the same uShadeLo reads as a softer shadow under a low sun or the
    // moon than at midday — the intensity and the shadow's weight both follow the sun's height and the hour.
    const float elevNorm = sunElevation <= 0.20f ? 0.0f : (sunElevation >= 0.78f ? 1.0f : (sunElevation - 0.20f) / 0.58f);
    const float sunStrength = 0.60f + 0.40f * elevNorm;
    // Turn 1137: 0.60-0.76. The shadows' edges are sharp at their casters now, and a body's shadow is to be seen.
    const float moonStrength = 0.60f + 0.16f * moonRise;
    // Turn 1137: the sun hands over to the moon at one moment, with neither of them casting a shadow round it. They stand
    // opposite each other, and the blend of the two went straight overhead: at seven in the evening nothing had a shadow.
    const float apart = fminf(fabsf(day - 0.5f) / 0.18f, 1.0f);
    sun.mStrength = (moonStrength + (sunStrength - moonStrength) * day) * apart * apart * (3.0f - 2.0f * apart);
    sun.mToSun = day >= 0.5f ? sunHeld : moonDir;
    const float toSunLen = sqrtf(sun.mToSun.mX * sun.mToSun.mX + sun.mToSun.mY * sun.mToSun.mY +
                                 sun.mToSun.mZ * sun.mToSun.mZ);
    if (toSunLen > 1e-4f)
    {
        sun.mToSun.mX /= toSunLen;
        sun.mToSun.mY /= toSunLen;
        sun.mToSun.mZ /= toSunLen;
    }
    return sun;
}

bool HasLidTile(const gmp_block_info* pBlock)
{
    return pBlock && (pBlock->mLid & block_face::tile_idx_mask) != 0;
}

// A wall face as the 3D bake builds it (world3d_bake.cpp: wordWall = wall bit set and flat bit clear). Words with
// only a tile index or only the flat bit are not surfaces in this renderer, and treating them as walls made the
// camera avoid empty cells through walls the player can see straight through; the game's own collision uses the
// wall bit, so the camera and the body agree on what is a wall.
bool HasWallTile(u16 word)
{
    return (word & block_face::wall) != 0 && (word & block_face::flat) == 0;
}

// A see-through wall (flat bit) stops the camera only on a block with a lid (a pylon or a hedge) or with a picture that has
// no holes (a brick wall), not at a fence.
bool WallStopsCamera(const gmp_block_info* pBlock, u16 word)
{
    return HasWallTile(word) || ((word & block_face::wall) != 0 &&
                                 (HasLidTile(pBlock) || !PortWorld3D::TileHasHoles(word & block_face::tile_idx_mask)));
}

// A block with a surface to stand on: its lid, the cell's top. The cell below it is free but for its walls: a bridge
// or an awning is the lid of the very cell the player walks through.
bool IsSolidBlock(const gmp_block_info* pBlock)
{
    return pBlock && HasLidTile(pBlock);
}

// A partial block's box inside its cell (the strips MapRenderer draws: 3/8 or 5/8 of a side). Treating the whole cell
// as solid made the camera collapse to the player whenever he stood in one: the game's own collision (GetEffectiveBlock)
// ignores partial blocks, so a cell can hold both the player and one of these strips.
bool PartialBlockBox(const gmp_block_info* pBlock, int x, int y, float* pX0, float* pY0, float* pX1, float* pY1)
{
    const u8 slope = GET_SLOPE_BITS(pBlock->mSlopeType);
    const float a = 0.375f;
    const float b = 0.625f;
    float x0 = static_cast<float>(x), y0 = static_cast<float>(y);
    float x1 = x0 + 1.0f, y1 = y0 + 1.0f;
    switch (slope)
    {
    case PARTIAL_BLOCK_LEFT:
        x1 = x0 + a;
        break;
    case PARTIAL_BLOCK_RIGHT:
        x0 = x0 + b;
        break;
    case PARTIAL_BLOCK_TOP:
        y1 = y0 + a;
        break;
    case PARTIAL_BLOCK_BOTTOM:
        y0 = y0 + b;
        break;
    case PARTIAL_TOP_LEFT_CORNER:
        x1 = x0 + a;
        y1 = y0 + a;
        break;
    case PARTIAL_TOP_RIGHT_CORNER:
        x0 = x0 + b;
        y1 = y0 + a;
        break;
    case PARTIAL_BOTTOM_RIGHT_CORNER:
        x0 = x0 + b;
        y0 = y0 + b;
        break;
    case PARTIAL_BOTTOM_LEFT_CORNER:
        x1 = x0 + a;
        y0 = y0 + b;
        break;
    case PARTIAL_CENTRE_BLOCK:
        x0 = x0 + a;
        x1 = static_cast<float>(x) + b;
        y0 = y0 + a;
        y1 = static_cast<float>(y) + b;
        break;
    default:
        return false;
    }
    *pX0 = x0;
    *pY0 = y0;
    *pX1 = x1;
    *pY1 = y1;
    return true;
}

// The height of a gradient slope's surface at a world point in its cell (the same formula as
// Map_0x370::UpdateZFromSlopeAtCoord, without its scratch globals). The solid part is below this height.
float GradientHeight(const gmp_block_info* pBlock, int x, int y, int z, float px, float py)
{
    const gmp_map_slope* pSlope = &gGmpSlopes[GET_SLOPE_IDX(pBlock->mSlopeType)];
    float position;
    switch (pSlope->mGradientDirection)
    {
    case NORTH_1:
        position = 1.0f - (py - static_cast<float>(y));
        break;
    case SOUTH_2:
        position = py - static_cast<float>(y);
        break;
    case WEST_3:
        position = 1.0f - (px - static_cast<float>(x));
        break;
    case EAST_4:
        position = px - static_cast<float>(x);
        break;
    default:
        return static_cast<float>(z + 1);
    }
    float scale = 0.0f;
    if (pSlope->mGradientSize == SIZE_1)
    {
        scale = 16384.0f / 16384.0f;
    }
    else if (pSlope->mGradientSize == SIZE_2)
    {
        scale = 8168.0f / 16384.0f;
    }
    else if (pSlope->mGradientSize == SIZE_8)
    {
        scale = 2084.0f / 16384.0f;
    }
    float height = static_cast<float>(pSlope->mZposLower.mValue) / 16384.0f + position * scale;
    if (height == 0.0f)
    {
        height = 1.0f / 64.0f;
    }
    return static_cast<float>(z) + height;
}

const gmp_block_info* BlockOrNull(int x, int y, int z)
{
    if (!gMap_0x370 || x < 0 || y < 0 || x > 255 || y > 255 || z < 0 || z > 7)
    {
        return nullptr;
    }
    return gMap_0x370->GetBlockOrNull(static_cast<u8>(x), static_cast<u8>(y), static_cast<u8>(z));
}

float ClampTo(float value, float lo, float hi)
{
    return value < lo ? lo : (value > hi ? hi : value);
}

// Where CameraBlocked was last touched: OffTheWalls pushes away from it.
float sTouchX, sTouchY;

bool EllipsoidTouches(const PortPass3D::Vec3& p, float qx, float qy, float qz, float rh, float rv)
{
    const float dx = (p.mX - qx) / rh;
    const float dy = (p.mY - qy) / rh;
    const float dz = (p.mZ - qz) / rv;
    if (dx * dx + dy * dy + dz * dz >= 1.0f)
    {
        return false;
    }
    sTouchX = qx;
    sTouchY = qy;
    return true;
}

bool SphereTouchesBox(const PortPass3D::Vec3& p, float x0, float y0, float z0, float x1, float y1, float z1,
                      float rh, float rv)
{
    return EllipsoidTouches(p, ClampTo(p.mX, x0, x1), ClampTo(p.mY, y0, y1), ClampTo(p.mZ, z0, z1), rh, rv);
}

bool SphereTouchesWallX(const PortPass3D::Vec3& p, float planeX, float y0, float y1, float z0, float z1, float rh,
                        float rv)
{
    return EllipsoidTouches(p, planeX, ClampTo(p.mY, y0, y1), ClampTo(p.mZ, z0, z1), rh, rv);
}

bool SphereTouchesWallY(const PortPass3D::Vec3& p, float planeY, float x0, float x1, float z0, float z1, float rh,
                        float rv)
{
    return EllipsoidTouches(p, ClampTo(p.mX, x0, x1), planeY, ClampTo(p.mZ, z0, z1), rh, rv);
}

bool SphereTouchesDiagonalWall(const PortPass3D::Vec3& p, float x, float y, float z, u8 slope, float rh, float rv)
{
    const bool upLeft = slope == DIAGONAL_WALL_UP_LEFT || slope == DIAGONAL_WALL_DOWN_RIGHT ||
                        slope == TRIANGULAR_SIDES_DIAGONAL_UP_LEFT ||
                        slope == TRIANGULAR_SIDES_DIAGONAL_DOWN_RIGHT;
    const float ax = x;
    const float ay = upLeft ? y + 1.0f : y;
    const float bx = x + 1.0f;
    const float by = upLeft ? y : y + 1.0f;
    const float vx = bx - ax;
    const float vy = by - ay;
    float t = ((p.mX - ax) * vx + (p.mY - ay) * vy) / (vx * vx + vy * vy);
    t = ClampTo(t, 0.0f, 1.0f);
    const float qx = ax + vx * t;
    const float qy = ay + vy * t;
    return EllipsoidTouches(p, qx, qy, ClampTo(p.mZ, z, z + 1.0f), rh, rv);
}

// Whether the camera sphere at p touches the level's geometry: a lid is the cell's top face and a wall word is a wall
// face on the cell's boundary. Both sides of every boundary are tested because the face may be stored on either.
bool CameraBlocked(const PortPass3D::Vec3& p, float rh, float rv)
{
    const int x0 = static_cast<int>(floorf(p.mX - rh)) - 1;
    const int x1 = static_cast<int>(floorf(p.mX + rh)) + 1;
    const int y0 = static_cast<int>(floorf(p.mY - rh)) - 1;
    const int y1 = static_cast<int>(floorf(p.mY + rh)) + 1;
    const int z0 = static_cast<int>(floorf(p.mZ - rv)) - 1;
    const int z1 = static_cast<int>(floorf(p.mZ + rv)) + 1;
    for (int z = z0; z <= z1; z++)
    {
        if (z < 0 || z > 7)
        {
            continue;
        }
        for (int y = y0; y <= y1; y++)
        {
            for (int x = x0; x <= x1; x++)
            {
                const gmp_block_info* pBlock = BlockOrNull(x, y, z);
                if (!pBlock)
                {
                    continue;
                }
                const float fx = static_cast<float>(x);
                const float fy = static_cast<float>(y);
                const float fz = static_cast<float>(z);
                const u8 slope = GET_SLOPE_BITS(pBlock->mSlopeType);
                // A gradient ramp is solid only below its own surface: its lid tile gives it a tile like a solid
                // block, and testing the whole cell as a cube made the camera collapse to the player the moment he
                // drove onto a ramp (the eye sits 0.37 above the surface, still under the cell's top). The slope's
                // own height field below is the shape that blocks.
                const bool gradientSlope = IS_GRADIENT_SLOPE(pBlock->mSlopeType) && !IS_AIR_TYPE(pBlock->mSlopeType);
                if (gradientSlope)
                {
                    if (p.mX + rh >= fx && p.mX - rh <= fx + 1.0f && p.mY + rh >= fy && p.mY - rh <= fy + 1.0f)
                    {
                        const float qx = ClampTo(p.mX, fx, fx + 1.0f);
                        const float qy = ClampTo(p.mY, fy, fy + 1.0f);
                        if (p.mZ + rv > fz && p.mZ - rv < GradientHeight(pBlock, x, y, z, qx, qy) + 0.05f)
                        {
                            sTouchX = qx;
                            sTouchY = qy;
                            return true;
                        }
                    }
                    // Its walls (a ramp or a flight of steps between two of them) are still walls: the height field
                    // alone let the eye slip past the wall tile into the inside of the stairs.
                }
                else if (IsSolidBlock(pBlock) && !IS_PARTIAL_BLOCK(slope) &&
                         SphereTouchesBox(p, fx, fy, fz + 1.0f - kLidSlabThickness, fx + 1.0f, fy + 1.0f, fz + 1.0f, rh,
                                          rv))
                {
                    // Turn 625: only the slab at the top of the cell (kLidSlabThickness, as the bake's road slab) is
                    // solid; the space under it is open, and a car drives there.
                    return true;
                }
                if (IS_PARTIAL_BLOCK(slope))
                {
                    // The player walks through a strip without a wall face (a scaffold, or the bare one at the church where
                    // Downtown starts), so the camera does too: only its lid is in the way.
                    const bool sides = WallStopsCamera(pBlock, pBlock->mLeft) || WallStopsCamera(pBlock, pBlock->mRight) ||
                                       WallStopsCamera(pBlock, pBlock->mTop) || WallStopsCamera(pBlock, pBlock->mBottom);
                    float x0, y0, x1, y1;
                    if ((sides || HasLidTile(pBlock)) && PartialBlockBox(pBlock, x, y, &x0, &y0, &x1, &y1) &&
                        SphereTouchesBox(p, x0, y0, sides ? fz : fz + 1.0f, x1, y1, fz + 1.0f, rh, rv))
                    {
                        return true;
                    }
                    continue;
                }
                // A diagonal's own face is stored on a side it opens to: only the two sides behind it are walls.
                bool openLeft = false, openRight = false, openTop = false, openBottom = false;
                if (slope >= DIAGONAL_WALL_UP_LEFT && slope <= TRIANGULAR_SIDES_DIAGONAL_DOWN_RIGHT)
                {
                    if (SphereTouchesDiagonalWall(p, fx, fy, fz, slope, rh, rv))
                    {
                        return true;
                    }
                    const int facing = (slope - DIAGONAL_WALL_UP_LEFT) / 4 % 4; // up left, up right, down left, down right
                    openLeft = facing % 2 == 0;
                    openRight = !openLeft;
                    openTop = facing < 2;
                    openBottom = !openTop;
                }
                if (!openLeft && WallStopsCamera(pBlock, pBlock->mLeft) &&
                    SphereTouchesWallX(p, fx, fy, fy + 1.0f, fz, fz + 1.0f, rh, rv))
                {
                    return true;
                }
                if (!openRight && WallStopsCamera(pBlock, pBlock->mRight) &&
                    SphereTouchesWallX(p, fx + 1.0f, fy, fy + 1.0f, fz, fz + 1.0f, rh, rv))
                {
                    return true;
                }
                if (!openTop && WallStopsCamera(pBlock, pBlock->mTop) &&
                    SphereTouchesWallY(p, fy, fx, fx + 1.0f, fz, fz + 1.0f, rh, rv))
                {
                    return true;
                }
                if (!openBottom && WallStopsCamera(pBlock, pBlock->mBottom) &&
                    SphereTouchesWallY(p, fy + 1.0f, fx, fx + 1.0f, fz, fz + 1.0f, rh, rv))
                {
                    return true;
                }
            }
        }
    }
    return false;
}

// The point the boom swings round, moved off a wall it is closer to than a player gets to a flat one. The game lets a
// player squeeze past a building's corner, and with the corner nearer than the eye's own radius no boom fits at all.
PortPass3D::Vec3 OffTheWalls(const PortPass3D::Vec3& focus, float radius = kCameraPivotRadius)
{
    PortPass3D::Vec3 p = focus;
    for (int i = 0; i < 3 && CameraBlocked(p, radius, kCameraVerticalRadius); i++)
    {
        const float dx = p.mX - sTouchX, dy = p.mY - sTouchY;
        const float d = sqrtf(dx * dx + dy * dy);
        if (d < 0.001f)
        {
            break;
        }
        p.mX = sTouchX + dx / d * radius;
        p.mY = sTouchY + dy / d * radius;
    }
    // Pushed from one wall into another: a gap too narrow for this
    return CameraBlocked(p, kCameraWallRadius, kCameraVerticalRadius) ? focus : p;
}

PortPass3D::Vec3 CameraForward(float yaw, float pitch)
{
    const float cp = cosf(pitch);
    return {sinf(yaw) * cp, cosf(yaw) * cp, sinf(pitch)};
}

// The camera's three axes out of its view angles.
void BuildCameraBasis(float yaw, float pitch, PortPass3D::Camera* pCamera)
{
    PortPass3D::Vec3 fwd = CameraForward(yaw, pitch);
    PortPass3D::Vec3 worldUp = {0.0f, 0.0f, 1.0f};
    // right = worldUp x fwd, not fwd x worldUp. The map is written with +y growing southwards and +x eastwards —
    // the way the game's own top-down frame draws it, +x to the right and +y down — so the world is left-handed
    // against a z-up screen and the usual cross product puts the picture together mirrored: in the top-down view the
    // player drives on the left lane and in the 3D view the same lane is on the right. The audit camera below already
    // named its basis that way; the orbiting camera had it the other way round, and every "the steering is inverted"
    // report was that mirror.
    PortPass3D::Vec3 right = {worldUp.mY * fwd.mZ - worldUp.mZ * fwd.mY, worldUp.mZ * fwd.mX - worldUp.mX * fwd.mZ,
                              worldUp.mX * fwd.mY - worldUp.mY * fwd.mX};
    float rightLen = sqrtf(right.mX * right.mX + right.mY * right.mY + right.mZ * right.mZ);
    if (rightLen > 1e-5f)
    {
        right.mX /= rightLen;
        right.mY /= rightLen;
        right.mZ /= rightLen;
    }
    else
    {
        // Straight down: the cross product vanishes and the basis has to be named instead of derived. It is the
        // *limit* of the cross product as the camera tips towards vertical from above (pitch just above -pi/2), not
        // the other sign: that limit is (-cos yaw, sin yaw, 0), and naming the opposite one made the picture roll
        // 180 degrees the instant the camera left the vertical — the jolt the drop from the top-down view started
        // with. With this sign the top-down pose that puts the map north up (the game's own top-down frame: +x to
        // the right, +y downwards) is yaw = pi (kTopDownYaw), and it is the same pose whether the pitch is exactly
        // -pi/2 or a hair off it.
        right.mX = -cosf(yaw);
        right.mY = sinf(yaw);
        right.mZ = 0.0f;
    }
    PortPass3D::Vec3 up = {fwd.mY * right.mZ - fwd.mZ * right.mY, fwd.mZ * right.mX - fwd.mX * right.mZ,
                           fwd.mX * right.mY - fwd.mY * right.mX};
    if (rightLen <= 1e-5f)
    {
        // fwd x right with fwd straight down and the right above: the same north-up pose the generic branch gives
        // a hair off the vertical, so the two agree through the whole swoop.
        up.mX = sinf(yaw);
        up.mY = cosf(yaw);
        up.mZ = 0.0f;
    }
    pCamera->mFwd = fwd;
    pCamera->mRight = right;
    pCamera->mUp = up;
}

// The ground surface nearest to zRef in one column, within range: a gradient ramp's own height field or the top of a
// solid block (its lid). The camera walks this along its boom to follow ramps, stairs and sloped streets instead of
// treating the ground behind the player as an obstacle. Picking the surface nearest the previous sample follows one
// walkable layer and ignores decks above or floors below it.
bool GroundSurfaceNear(float wx, float wy, float zRef, float range, float* pHeight)
{
    const int x = static_cast<int>(floorf(wx));
    const int y = static_cast<int>(floorf(wy));
    const int zLo = static_cast<int>(floorf(zRef - range));
    const int zHi = static_cast<int>(floorf(zRef + range));
    bool found = false;
    float best = 0.0f;
    float bestGap = 0.0f;
    for (int z = zHi; z >= zLo; z--)
    {
        const gmp_block_info* pBlock = BlockOrNull(x, y, z);
        if (!pBlock)
        {
            continue;
        }
        float surface;
        if (IS_GRADIENT_SLOPE(pBlock->mSlopeType) && !IS_AIR_TYPE(pBlock->mSlopeType))
        {
            surface = GradientHeight(pBlock, x, y, z, wx, wy);
        }
        else if (IsSolidBlock(pBlock))
        {
            surface = static_cast<float>(z + 1);
        }
        else
        {
            continue;
        }
        if (surface < zRef - range || surface > zRef + range)
        {
            continue;
        }
        const float gap = fabsf(surface - zRef);
        if (!found || gap < bestGap)
        {
            found = true;
            best = surface;
            bestGap = gap;
        }
    }
    if (found)
    {
        *pHeight = best;
    }
    return found;
}

// How far the camera eye must rise so the boom clears the ground along its length: the boom is sampled against the
// ground surface near the feet, and the lift at the far end (scaled by the sample fraction along the boom) is the
// largest one any sample needs. Clearance() tests the lifted ray, so a ramp or stair behind the player lifts the
// camera smoothly instead of reading as an obstacle and collapsing the boom.
float BoomTerrainLift(const PortPass3D::Vec3& focus, const PortPass3D::Vec3& fwd, float wanted)
{
    const float fwdH = sqrtf(fwd.mX * fwd.mX + fwd.mY * fwd.mY);
    if (fwdH < 1e-3f || wanted <= 0.05f)
    {
        return 0.0f;
    }
    const float feet = RoadUnder(focus);
    const float margin = kCameraVerticalRadius + 0.10f;
    const float dirX = -fwd.mX / fwdH, dirY = -fwd.mY / fwdH;
    float hPrev = feet, tPrev = 0.0f;
    float lift = 0.0f;
    const int samples = 6;
    for (int i = 1; i <= samples; i++)
    {
        const float t = wanted * static_cast<float>(i) / static_cast<float>(samples);
        const float dist = t * fwdH;
        const float wx = focus.mX + dirX * dist;
        const float wy = focus.mY + dirY * dist;
        const float range = (t - tPrev) * fwdH * 1.2f + 0.35f;
        float h;
        if (!GroundSurfaceNear(wx, wy, hPrev, range, &h))
        {
            break;
        }
        hPrev = h;
        tPrev = t;
        const float rayZ = focus.mZ - fwd.mZ * t;
        const float frac = t / wanted;
        const float need = (h + margin - rayZ) / frac;
        if (need > lift)
        {
            lift = need;
        }
    }
    return ClampTo(lift, 0.0f, 2.0f);
}

// How far the camera may sit from the character before the level gets in the way: the ray back along the view is
// walked in fine steps with the eye's own small ellipsoid, and the first touch ends it. The answer is never longer
// than the requested distance and may be very short (the camera then sits right behind the character's shoulder);
// it never crosses the wall and never gets pushed out past one. The ray is lifted over the walkable ground along the
// boom (see BoomTerrainLift) so a ramp or stair behind the player does not shorten it.
float Clearance(const PortPass3D::Vec3& focus, const PortPass3D::Vec3& fwd, float wanted, float* pLift = nullptr)
{
    const float lift = BoomTerrainLift(focus, fwd, wanted);
    if (pLift)
    {
        *pLift = lift;
    }
    float allowed = 0.02f;
    const int steps = static_cast<int>(ceilf(wanted / kCameraStep));
    for (int i = 1; i <= steps; i++)
    {
        const float t = i == steps ? wanted : static_cast<float>(i) * kCameraStep;
        const float f = wanted > 0.0f ? t / wanted : 0.0f;
        const PortPass3D::Vec3 p = {focus.mX - fwd.mX * t, focus.mY - fwd.mY * t,
                                    focus.mZ - fwd.mZ * t + lift * f};
        if (CameraBlocked(p, kCameraWallRadius, kCameraVerticalRadius))
        {
            break;
        }
        allowed = t;
    }
    return allowed < wanted ? allowed : wanted;
}

// Turn 1190: the camera of PHOTO MODE (port/src/photo_mode.cpp). It starts where the view was, or behind his back when that was
// his eyes or the sky.
static void PhotoCamera(const PortPass3D::Vec3& focus, PortPass3D::Camera* pCamera)
{
    PortPhoto::Pose pose = {};
    if (PortPhoto::WantsStart())
    {
        const PortPass3D::Camera& was = PortPass3D::GetCamera();
        if (was.mValid && !sPhotoBehind)
        {
            pose = {was.mEye.mX, was.mEye.mY, was.mEye.mZ, atan2f(was.mFwd.mX, was.mFwd.mY), asinf(ClampTo(was.mFwd.mZ, -1.0f, 1.0f)), 0.0f,
                    was.mTanHalfFov};
        }
        else
        {
            const PortPass3D::Vec3 fwd = CameraForward(sYaw, -0.15f);
            const float back = Clearance(focus, fwd, 1.1f);
            pose = {focus.mX - fwd.mX * back, focus.mY - fwd.mY * back, focus.mZ - fwd.mZ * back + 0.05f, sYaw, -0.15f, 0.0f, 0.55f};
        }
    }
    pose = PortPhoto::Camera(pose, focus.mX, focus.mY, focus.mZ, sWalkDt, [](float x, float y, float z) {
        return CameraBlocked({x, y, z}, 0.045f, 0.045f);
    });
    BuildCameraBasis(pose.mYaw, pose.mPitch, pCamera);
    const float c = cosf(pose.mRoll), s = sinf(pose.mRoll);
    const PortPass3D::Vec3 r = pCamera->mRight, u = pCamera->mUp;
    pCamera->mRight = {r.mX * c - u.mX * s, r.mY * c - u.mY * s, r.mZ * c - u.mZ * s};
    pCamera->mUp = {u.mX * c + r.mX * s, u.mY * c + r.mY * s, u.mZ * c + r.mZ * s};
    pCamera->mEye = {pose.mX, pose.mY, pose.mZ};
    pCamera->mTanHalfFov = pose.mTanHalfFov;
    pCamera->mAspect = ViewAspect();
    pCamera->mNear = 0.03f;
    pCamera->mValid = true;
}

// Turn 625: the free height above the road the car stands on, up to the underside of the lowest lid over its cell:
// a bridge deck or elevated road plane (its slab, kLidSlabThickness below the lid), a solid block (its own bottom).
// Open sky gives a large number. The bonnet view (BuildCamera) reads it: a low deck sends the camera over the car.
float CeilingHeadroom(const PortPass3D::Vec3& focus)
{
    if (!gMap_0x370)
    {
        return 100.0f;
    }
    const float ground = RoadUnder(focus);
    const int x = static_cast<int>(floorf(focus.mX));
    const int y = static_cast<int>(floorf(focus.mY));
    // The road is the top of the block below the surface, so the blocks over the car start at the surface's level.
    const int from = static_cast<int>(floorf(ground - 0.001f)) + 1;
    for (int z = from; z <= 7; z++)
    {
        const gmp_block_info* pBlock = BlockOrNull(x, y, z);
        if (!pBlock || !HasLidTile(pBlock))
        {
            continue;
        }
        const u8 slope = GET_SLOPE_BITS(pBlock->mSlopeType);
        const bool plane = (slope == 0 || slope == 0xFC) && !HasWallTile(pBlock->mLeft) &&
                           !HasWallTile(pBlock->mRight) && !HasWallTile(pBlock->mTop) &&
                           !HasWallTile(pBlock->mBottom);
        const float under = static_cast<float>(z) + 1.0f - (plane ? kLidSlabThickness : 1.0f);
        return under - ground;
    }
    return 100.0f;
}

// The pitch the boom is drawn at: the player's own when the level lets a readable boom stand at it, else the
// nearest pitch away from it that does — raised over the character (-, the eye climbs above him: a wall right
// behind) or flattened (+, the eye drops level: a ceiling over him), whichever turn is shorter. The distance to
// the answer is found by bisection, so a wall or a ceiling moving past changes the pitch smoothly instead of
// stepping between fixed angles. The answer is clamped to the steepest pitch the basis can take (a little short
// of straight down).
float BestBoomPitch(const PortPass3D::Vec3& focus, float yaw, float pitch, float wanted)
{
    const float here = Clearance(focus, CameraForward(yaw, pitch), wanted);
    if (here >= kCameraMinBoom)
    {
        return pitch;
    }
    // Both ways out of an obstruction are solved for the offset the level needs: rising over the character (a wall
    // behind) and flattening under a ceiling. The smaller offset wins instead of "the lift whenever it finds
    // anything" — where a passage is tight on both sides the lift's offset grows past the duck's and the answer
    // would step across from one to the other; handing over where the two offsets are equal keeps it continuous.
    bool haveClearing = false;
    float clearingOffset = 0.0f;
    float clearingPitch = pitch;
    float fallbackPitch = pitch;
    float fallbackClear = here;
    auto consider = [&](float dir, float span, bool duck) {
        auto pitchAt = [&](float offset) {
            float p = pitch + dir * offset;
            if (p < -1.50f)
            {
                p = -1.50f;
            }
            if (duck && p > kCameraDuckLimit)
            {
                p = kCameraDuckLimit;
            }
            return p;
        };
        const float farClear = Clearance(focus, CameraForward(yaw, pitchAt(span)), wanted);
        if (farClear < kCameraMinBoom)
        {
            if (farClear > fallbackClear)
            {
                fallbackClear = farClear;
                fallbackPitch = pitchAt(span);
            }
            return;
        }
        float lo = 0.0f;
        float hi = span;
        for (int i = 0; i < 6; i++)
        {
            const float mid = 0.5f * (lo + hi);
            if (Clearance(focus, CameraForward(yaw, pitchAt(mid)), wanted) >= kCameraMinBoom)
            {
                hi = mid;
            }
            else
            {
                lo = mid;
            }
        }
        const float p = pitchAt(hi);
        const float offset = fabsf(p - pitch); // the clamp at -1.50 can make the real turn shorter than hi
        if (!haveClearing || offset < clearingOffset - 1e-4f)
        {
            haveClearing = true;
            clearingOffset = offset;
            clearingPitch = p;
        }
    };
    consider(-1.0f, kCameraLiftMax, false);
    if (pitch < kCameraDuckLimit)
    {
        consider(1.0f, kCameraDuckMax, true);
    }
    return haveClearing ? clearingPitch : fallbackPitch;
}

// The yaw a boom needs when a wall grazes it: the boom runs almost parallel to a wall face, so the distance at
// which the ray touches it moves as 1/sin of the grazing angle — a hair of a turn changes the clearance by half a
// cell and the camera popped in towards the character for it. Turning the boom by the few hundredths of a radian
// the wall asks for puts the length back: the camera slides along the wall. The nudge is only allowed up to
// kCameraYawNudgeMax; a wall the boom points at straight on still ends the boom the old way. Returns the offset
// from the given yaw, 0 when the boom is clear or no nudge helps.
float BestBoomYaw(const PortPass3D::Vec3& focus, float yaw, float pitch, float wanted, float keep)
{
    const float here = Clearance(focus, CameraForward(yaw, pitch), wanted);
    if (here >= keep)
    {
        return 0.0f;
    }
    bool haveClearing = false;
    float clearingAbs = 0.0f;
    float clearingYaw = 0.0f;
    float fallbackYaw = 0.0f;
    float fallbackClear = here;
    for (int side = 0; side < 2; side++)
    {
        const float dir = side == 0 ? -1.0f : 1.0f;
        const float farClear = Clearance(focus, CameraForward(yaw + dir * kCameraYawNudgeMax, pitch), wanted);
        if (farClear < keep)
        {
            if (farClear > fallbackClear)
            {
                fallbackClear = farClear;
                fallbackYaw = dir * kCameraYawNudgeMax;
            }
            continue;
        }
        float lo = 0.0f;
        float hi = kCameraYawNudgeMax;
        for (int i = 0; i < 6; i++)
        {
            const float mid = 0.5f * (lo + hi);
            if (Clearance(focus, CameraForward(yaw + dir * mid, pitch), wanted) >= keep)
            {
                hi = mid;
            }
            else
            {
                lo = mid;
            }
        }
        if (!haveClearing || hi < clearingAbs - 1e-4f)
        {
            haveClearing = true;
            clearingAbs = hi;
            clearingYaw = dir * hi;
        }
    }
    if (haveClearing)
    {
        return clearingYaw;
    }
    // Nothing reaches the length kept: only take the turn when it buys a real gain, so a wall straight ahead does
    // not swing the camera about for a few centimetres.
    return fallbackClear > here + 0.20f ? fallbackYaw : 0.0f;
}

// The surface height under one point, near a reference height: a gradient ramp's own height field, or the lid of a
// flat block at its level. False where the point is not over a solid surface at that height (a hole, a wall face
// above, the far side of a kerb) — the car then keeps the tilt of the ramp it is actually standing on.
bool GroundSurfaceAt(float wx, float wy, float zRef, float* pHeight)
{
    const int x = static_cast<int>(floorf(wx));
    const int y = static_cast<int>(floorf(wy));
    const int base = static_cast<int>(floorf(zRef));
    for (int z = base + 1; z >= base - 1; z--)
    {
        const gmp_block_info* pBlock = BlockOrNull(x, y, z);
        if (!pBlock)
        {
            continue;
        }
        float surface;
        if (IS_GRADIENT_SLOPE(pBlock->mSlopeType) && !IS_AIR_TYPE(pBlock->mSlopeType))
        {
            surface = GradientHeight(pBlock, x, y, z, wx, wy);
        }
        else if (IsSolidBlock(pBlock))
        {
            surface = static_cast<float>(z + 1);
        }
        else
        {
            continue;
        }
        if (surface < zRef - 0.85f || surface > zRef + 0.85f)
        {
            continue;
        }
        *pHeight = surface;
        return true;
    }
    return false;
}

// The same for a body's limbs (ped_physics.hpp): a wall where the level is solid at the height of what lies there.
PortPedPhysics::Floor PedFloorAt(float x, float y, float z, float* pHeight)
{
    const gmp_block_info* pBlock = BlockOrNull(static_cast<int>(floorf(x)), static_cast<int>(floorf(y)), static_cast<int>(floorf(z + 0.30f)));
    if (pBlock && IsSolidBlock(pBlock) && !IS_GRADIENT_SLOPE(pBlock->mSlopeType))
    {
        return PortPedPhysics::Floor::kWall;
    }
    return GroundSurfaceAt(x, y, z, pHeight) ? PortPedPhysics::Floor::kGround : PortPedPhysics::Floor::kNone;
}

// Every body's own physics, by its sprite.
PortPedPhysics::Body sPedBodies[kKeptStates];

// The slope of the ground a body stands on, in cells of height per cell of ground along +x and +y: read from the
// same height field by finite differences. False on flat ground and where the height field has no answer.
bool GroundGradientAt(float x, float y, float z, float* pGradX, float* pGradY)
{
    float centre;
    if (!GroundSurfaceAt(x, y, z, &centre))
    {
        return false;
    }
    const float step = 0.25f;
    float hx, hy;
    const bool okX = GroundSurfaceAt(x + step, y, centre, &hx);
    const bool okY = GroundSurfaceAt(x, y + step, centre, &hy);
    if (!okX && !okY)
    {
        return false;
    }
    *pGradX = okX ? (hx - centre) / step : 0.0f;
    *pGradY = okY ? (hy - centre) / step : 0.0f;
    return okX || okY;
}

// A car leans with the road it stands on. The game keeps a car's z on the ramp's own height field
// (Car::Create sets it through Map_0x370::UpdateZFromSlopeAtCoord), but a sprite is drawn from above and has no angle
// to tilt, so the 3D body used to keep its level attitude on a ramp and drove up it on its bumper. The lean is the
// plane through the road under the nose, the tail and both flanks — a car half on the ramp and half on the flat street
// therefore tilts by the share of its wheelbase that is on the slope — eased over a few frames so the change of slope
// is a lean and not a step.
struct CarTiltSlot
{
    const void* mKey;
    float mPitch;
    float mRoll;
    int mLastFrame;
};
CarTiltSlot sCarTilt[kKeptStates];

void CarSlopeTilt(const void* pKey, float x, float y, float z, float angle, float halfLength, float halfWidth,
                  float* pPitch, float* pRoll)
{
    float pitch = 0.0f;
    float roll = 0.0f;
    const float fx = sinf(angle), fy = cosf(angle);
    const float rx = cosf(angle), ry = -sinf(angle);
    float hn = 0.0f, ht = 0.0f, hr = 0.0f, hl = 0.0f;
    const bool okNose = GroundSurfaceAt(x + fx * halfLength, y + fy * halfLength, z, &hn);
    const bool okTail = GroundSurfaceAt(x - fx * halfLength, y - fy * halfLength, z, &ht);
    const bool okRight = GroundSurfaceAt(x + rx * halfWidth, y + ry * halfWidth, z, &hr);
    const bool okLeft = GroundSurfaceAt(x - rx * halfWidth, y - ry * halfWidth, z, &hl);
    if (okNose && okTail)
    {
        pitch = atan2f(hn - ht, 2.0f * halfLength);
    }
    if (okRight && okLeft)
    {
        // The right flank rising is a negative turn about the car's length (the model's own axes, see above).
        roll = -atan2f(hr - hl, 2.0f * halfWidth);
    }
    if (!okNose || !okTail || !okRight || !okLeft)
    {
        // A wheel off the ramp or past its end: the ramp's own gradient at the body fills the half that could not be
        // read from the wheels.
        float gx, gy;
        if (GroundGradientAt(x, y, z, &gx, &gy))
        {
            if (!okNose || !okTail)
            {
                pitch = atanf(gx * fx + gy * fy);
            }
            if (!okRight || !okLeft)
            {
                roll = -atanf(gx * rx + gy * ry);
            }
        }
    }
    CarTiltSlot* pSlot = &KeptState(sCarTilt, pKey);
    if (!pSlot->mLastFrame)
    {
        pSlot->mPitch = pitch;
        pSlot->mRoll = roll;
    }
    pSlot->mLastFrame = sFrameCounter;
    // Eased towards the road's own angle: fast enough that a ramp is followed (a fraction of a second), slow enough
    // that the change at a cell boundary does not read as a jolt. Rising tilts ease in at the same rate as falling
    // ones: a ramp is entered and left at the same speed.
    const float k = 1.0f - expf(-sWalkDt / 0.14f);
    pSlot->mPitch += (pitch - pSlot->mPitch) * k;
    pSlot->mRoll += (roll - pSlot->mRoll) * k;
    if (FRAME_ENV("REG2_3D_TILTDBG"))
    {
        static int sTiltLogs;
        if (sTiltLogs < 40 && (sFrameCounter % 30) == 0)
        {
            sTiltLogs++;
            LogLine("[tiltdbg] f %d at %.2f %.2f z %.2f: nose %d %.3f tail %d %.3f right %d %.3f left %d %.3f -> "
                    "pitch %.3f roll %.3f (smoothed %.3f %.3f)\n",
                    sFrameCounter, x, y, z, okNose ? 1 : 0, hn, okTail ? 1 : 0, ht, okRight ? 1 : 0, hr,
                    okLeft ? 1 : 0, hl, pitch, roll, pSlot->mPitch, pSlot->mRoll);
        }
    }
    *pPitch = pSlot->mPitch;
    *pRoll = pSlot->mRoll;
}

// A car's body on its springs: it leans out of a bend, squats under power, dives under the brakes and goes on for a moment
// over a kerb, while the wheels keep to the road. Only a picture, made from the velocity the game's physics gives the car:
// nothing is written back. For every car, in both handlings. REG2_3D_NOSUSPENSION=1 holds the bodies still.
struct CarSpringSlot
{
    const void* mKey;
    float mX, mY, mZ;
    float mVelocity[2]; // the car's, a tenth of a second late: what it is behind by is the acceleration
    float mRoad[2];     // the road's lean in the last frame
    float mAt[3];       // the body against its wheels: pitch, roll (AddCarTilt's signs) and height
    float mSpeed[3];
    float mClimb; // how fast the road takes the car up, in cells a second
    int mLastFrame;
};
CarSpringSlot sCarSpring[kKeptStates];

void CarSuspension(Car* pCar, float x, float y, float z, float angle, const float road[2], float out[3])
{
    constexpr float kLate = 0.10f;    // seconds
    constexpr float kFull = 0.030f;   // the acceleration in a bend (cells per step per step) that leans it all the way
    constexpr float kFullAlong = 0.009f;
    constexpr float kMost[3] = {0.075f, 0.105f, 0.030f};
    static const bool sOff = getenv("REG2_3D_NOSUSPENSION") != nullptr;
    out[0] = out[1] = out[2] = 0.0f;
    if (sOff || !pCar->mPhysics || pCar->IsTrainModel() || pCar->IsMaxDamage())
    {
        return;
    }
    const float v[2] = {ToF(pCar->mPhysics->mLinvel1.x), ToF(pCar->mPhysics->mLinvel1.y)};
    CarSpringSlot& slot = KeptState(sCarSpring, pCar);
    const float dx = x - slot.mX, dy = y - slot.mY, dz = z - slot.mZ;
    if (!slot.mLastFrame || sFrameCounter - slot.mLastFrame > 30 || dx * dx + dy * dy > 1.0f || fabsf(dz) > 1.5f)
    {
        slot = CarSpringSlot{pCar, x, y, z, {v[0], v[1]}, {road[0], road[1]}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.0f, 0};
    }
    slot.mLastFrame = sFrameCounter;
    const float dt = fminf(sWorldDt, 0.1f);
    if (dt <= 0.0f)
    {
        memcpy(out, slot.mAt, sizeof(slot.mAt));
        return;
    }
    const float follow = 1.0f - expf(-dt / kLate);
    const float ax = (v[0] - slot.mVelocity[0]) / (kLate * 30.0f), ay = (v[1] - slot.mVelocity[1]) / (kLate * 30.0f);
    slot.mVelocity[0] += (v[0] - slot.mVelocity[0]) * follow;
    slot.mVelocity[1] += (v[1] - slot.mVelocity[1]) * follow;
    const float s = sinf(angle), c = cosf(angle);
    const float along = ax * s + ay * c, side = ax * c - ay * s; // to its left

    // A heavy vehicle rolls slower and farther, a fast one is sprung hard; a tank hardly moves.
    const float mass = Clamp01((ToF(pCar->GetMass()) - 14.0f) / 20.0f);
    const float sport = Clamp01((ToF(pCar->GetMaxSpeed()) - 0.24f) / 0.16f);
    const float soft = pCar->IsTank() ? 0.35f : 1.0f + 0.30f * mass - 0.30f * sport;
    const float hertz = 1.75f - 0.45f * mass + 0.45f * sport;
    const float w = 6.2831853f * hertz, damping = 2.0f * 0.42f * w;
    // Nose up under power, and out of the bend: pushed to the left by the road, the body leans to the right.
    const float target[3] = {0.045f * soft * tanhf(along / kFullAlong), -0.075f * soft * tanhf(side / kFull), 0.0f};
    // The road went on without the body: half of its new lean and all of its step are the springs' to take up.
    // (A car at rest does not bounce: the game shifts its height for a frame when somebody gets in.)
    const bool moves = v[0] * v[0] + v[1] * v[1] > 0.01f * 0.01f;
    const float left[3] = {0.5f * (road[0] - slot.mRoad[0]), 0.5f * (road[1] - slot.mRoad[1]), moves ? dz : 0.0f};
    // The dampers work against the road's own climb: on a long ramp the body stands at its rest.
    slot.mClimb += (fmaxf(fminf(left[2] / dt, 1.2f), -1.2f) - slot.mClimb) * follow; // a kerb is no ramp
    slot.mX = x, slot.mY = y, slot.mZ = z;
    slot.mRoad[0] = road[0], slot.mRoad[1] = road[1];
    const int steps = 1 + static_cast<int>(dt / 0.008f);
    const float h = dt / static_cast<float>(steps);
    for (int i = 0; i < 3; i++)
    {
        float at = slot.mAt[i] - left[i], speed = slot.mSpeed[i];
        const float climb = i == 2 ? slot.mClimb : 0.0f;
        for (int n = 0; n < steps; n++)
        {
            speed += ((target[i] - at) * w * w - (speed - climb) * damping) * h;
            at += speed * h;
        }
        if (fabsf(at) > kMost[i])
        {
            // On the stops.
            at = at > 0.0f ? kMost[i] : -kMost[i];
            speed = speed * at > 0.0f ? 0.0f : speed;
        }
        slot.mAt[i] = at;
        slot.mSpeed[i] = speed;
        out[i] = at;
    }
    if (FRAME_ENV("REG2_3D_SPRINGDBG") && pCar->mDriver && pCar->mDriver->mPlayer)
    {
        LogLine("[spring] f %d along %.4f side %.4f pitch %.4f roll %.4f heave %.4f\n", sFrameCounter, along, side, out[0], out[1],
                out[2]);
    }
}

// The steering wheel follows the front wheels the physics turns (CarPhysics::mPointingAngRad, to the left positive). It is
// geared so that a small correction at speed shows. The original handling and the traffic jump from straight to
// the lock in one step, so it is eased. REG2_3D_NOSTEERWHEEL=1 holds it still.
constexpr float kSteerFull = 1.5f;   // the wheel's turn at the lock, in radians
constexpr float kSteerHands = 0.62f; // how far the driver's hands go with it, the lower one
constexpr float kSteerUp = 0.36f;    // and the upper one
struct CarSteerSlot
{
    const void* mKey;
    float mAngle;
    float mBrake; // the handbrake's lever, 0 let go .. 1 pulled (CarBrakeLever)
    float mSpeed; // km/h, as its instruments show it (CarSpeed)
    float mTrip;  // km since the player got in
    float mTubes; // how far its picture tubes have warmed up (CarTubes)
    int mLastFrame;
};
CarSteerSlot sCarSteer[kKeptStates];

float CarSteering(const Car* pCar)
{
    static const bool sOff = getenv("REG2_3D_NOSTEERWHEEL") != nullptr;
    if (sOff)
    {
        return 0.0f;
    }
    const float wheels = pCar->mPhysics ? ToF(pCar->mPhysics->mPointingAngRad) : 0.0f;
    const float wanted = kSteerFull * tanhf(wheels * 3.5f);
    CarSteerSlot& slot = KeptState(sCarSteer, pCar);
    if (!slot.mLastFrame)
    {
        slot.mAngle = wanted;
    }
    slot.mLastFrame = sFrameCounter;
    const bool player = pCar->mDriver && pCar->mDriver->mPlayer;
    slot.mAngle += (wanted - slot.mAngle) * (1.0f - expf(-sWalkDt / (player ? 0.08f : 0.16f)));
    if (fabsf(slot.mAngle) < 0.001f && wanted == 0.0f)
    {
        slot.mAngle = 0.0f;
    }
    return slot.mAngle;
}

// The handbrake's lever goes up with the brake the physics has on. After CarSteering, which keeps the slot.
float CarBrakeLever(const Car* pCar)
{
    CarSteerSlot& slot = KeptState(sCarSteer, pCar);
    const float wanted = pCar->mPhysics && pCar->mPhysics->mIsHandBrakeOn ? 1.0f : 0.0f;
    slot.mBrake += (wanted - slot.mBrake) * (1.0f - expf(-sWalkDt / 0.07f));
    if (fabsf(wanted - slot.mBrake) < 0.004f)
    {
        slot.mBrake = wanted;
    }
    return slot.mBrake;
}

// Turn 1166: the speed on a car's own instruments, the number SPEEDOMETER shows (hud_sa.cpp): a cell is about 2.2 m and the
// game moves thirty times a second. Eased, so that neither the needle nor the digits shiver. After CarSteering as well.
float CarSpeed(Car* pCar)
{
    CarSteerSlot& slot = KeptState(sCarSteer, pCar);
    const float wanted = pCar->mPhysics ? fabsf(ToF(pCar->GetVelocity())) * 30.0f * 2.2f * 3.6f : 0.0f;
    slot.mSpeed += (wanted - slot.mSpeed) * (1.0f - expf(-sWalkDt / 0.12f));
    if (fabsf(wanted - slot.mSpeed) < 0.05f)
    {
        slot.mSpeed = wanted;
    }
    slot.mTrip = slot.mTubes > 0.0f ? slot.mTrip + slot.mSpeed * sWalkDt / 3600.0f : 0.0f;
    return slot.mSpeed;
}

// Turn 1015: what stands round a car, read off the map: how high the houses rise in eight directions and what is right
// above it. Its lacquer mirrors that skyline and the sky lights it by what is left open (models.frag.glsl).
// Goes up with every bake of changed blocks: what was worked out from the blocks round a car is worked out again.
unsigned int sWorldEdits;
struct CarSurround
{
    const void* mKey;
    float mX, mY, mZ;      // where it was read last
    unsigned int mWorldEdits; // and of which blocks (sWorldEdits)
    float mTo[10];         // the skyline's eight sines, the open share of the sky, the roof above
    float mNow[10];        // the same, eased
    int mLastFrame;
};
CarSurround sCarSurround[kKeptStates];

// The top of the highest lid of a map column, or -1.
// Turn 1052: a flat lid (bit 12: overhead wires, a fence's top, leaves) is no roof and no house: a car under a tram wire
// stood "under a deck", lost its sky and was a third as bright as the sunlit paving it stood on.
float ColumnTop(int x, int y)
{
    if (x < 0 || y < 0 || x > 255 || y > 255)
    {
        return -1.0f;
    }
    for (int z = 7; z >= 0; z--)
    {
        const unsigned short word = PortWorld3D::LookupMapWord(x, y, z, 4);
        if ((word & 1023) != 0 && !((word >> 12) & 1))
        {
            return static_cast<float>(z + 1);
        }
    }
    return -1.0f;
}

void ReadCarSurround(float x, float y, float z, float* pOut)
{
    float open = 0.0f;
    for (int i = 0; i < 8; i++)
    {
        const float a = static_cast<float>(i) * 0.785398163f;
        const float dx = cosf(a), dy = sinf(a);
        float slope = 0.0f;
        for (float d = 0.75f; d < 9.0f; d += 0.5f)
        {
            const float rise = ColumnTop(static_cast<int>(floorf(x + dx * d)), static_cast<int>(floorf(y + dy * d))) - z;
            if (rise > 0.3f && rise / d > slope)
            {
                slope = rise / d;
            }
        }
        const float sine2 = slope * slope / (1.0f + slope * slope);
        pOut[i] = sqrtf(sine2);
        open += (1.0f - sine2) / 8.0f;
    }
    float roof = 0.0f;
    for (int i = 0; i < 5; i++)
    {
        const float ox = i == 1 ? 0.4f : (i == 2 ? -0.4f : 0.0f), oy = i == 3 ? 0.4f : (i == 4 ? -0.4f : 0.0f);
        if (ColumnTop(static_cast<int>(floorf(x + ox)), static_cast<int>(floorf(y + oy))) > z + 0.6f)
        {
            roof += 0.2f;
        }
    }
    // Turn 1059: the light of the sky on a car is the tiles' own, worked out from the same blocks by the same rule
    // (PortAmbientOcclusion, the renderer's bake): the sky visibility three quarters of a block over the ground, where
    // the ground's own lookup reads it, and the occlusion at a wall's foot. The skyline above stays for the mirror.
    // The estimate from the skyline (turn 1015) took more from a car in a street than the street's tiles lose, and
    // nothing at a wall's foot, where they lose most.
    (void)open;
    pOut[8] = PortAmbientOcclusion::SkyOpenAt(x, y, z + 0.55f) * (1.0f - PortAmbientOcclusion::UpOcclusionAt(x, y, z - 0.2f));
    pOut[9] = roof;
}

void SetCarSurroundings(const void* pKey, float x, float y, float z)
{
    CarSurround& state = KeptState(sCarSurround, pKey);
    const bool fresh = !state.mLastFrame;
    // Read again only after a fifth of a cell: a parked car costs nothing.
    if (fresh || state.mWorldEdits != sWorldEdits || fabsf(x - state.mX) + fabsf(y - state.mY) + fabsf(z - state.mZ) > 0.2f)
    {
        state.mX = x;
        state.mY = y;
        state.mZ = z;
        state.mWorldEdits = sWorldEdits;
        ReadCarSurround(x, y, z + 0.2f, state.mTo);
    }
    state.mLastFrame = sFrameCounter;
    const float k = fresh ? 1.0f : 1.0f - expf(-sWalkDt / 0.18f);
    for (int i = 0; i < 10; i++)
    {
        state.mNow[i] += (state.mTo[i] - state.mNow[i]) * k;
    }
    PortModels3DDraw::SetLastSurroundings(state.mNow, state.mNow[8], state.mNow[9]);
}

// The camera: behind and above the character, turned by the mouse, with the same yaw as the character's facing.
// The V key's move between the views: the camera starts where the top-down view is — the game's own 2D camera
// pose (its place, height and lens, north up) — and dives down to the character's back, and back up again, so the
// two pictures meet in one move instead of a cut.
// Blends the camera BuildCamera built towards the top-down pose by t (0: the top-down one, 1: unchanged).
void SwoopCamera(const PortPass3D::Vec3& focus, PortPass3D::Camera* pCamera, float t, const TopDownPose& top)
{
    // Smoother than a plain smoothstep: the ease-in and the ease-out are both gentle, so the camera picks up and
    // puts down its speed without the little jolt the two ends of a shorter curve had.
    const float s0 = t * t * (3.0f - 2.0f * t);
    const float e = s0 * s0 * (3.0f - 2.0f * s0) * 0.5f + s0 * 0.5f;
    const PortPass3D::Vec3 targetEye = pCamera->mEye;
    const PortPass3D::Vec3 targetFwd = pCamera->mFwd;
    const float fwdZ = pCamera->mFwd.mZ > 1.0f ? 1.0f : (pCamera->mFwd.mZ < -1.0f ? -1.0f : pCamera->mFwd.mZ);
    const float yaw = atan2f(pCamera->mFwd.mX, pCamera->mFwd.mY);
    const float pitch = asinf(fwdZ);
    // Blended as a swing round the character (yaw, pitch, distance) instead of a straight line between the two eye
    // points: the camera keeps the same distance it will end at all the way down and never bulges out past both.
    const float dx = targetEye.mX - focus.mX;
    const float dy = targetEye.mY - focus.mY;
    const float dz = targetEye.mZ - focus.mZ;
    const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
    // The swing runs with the rest of the move, on the same eased clock: the camera turns while it rises or dives,
    // so the turn reads as one continuous orbit instead of a spin followed by a zoom. It leaves the top-down pose
    // (kTopDownYaw, north up — the 2D frame's own orientation) and lands on the camera's own yaw, taking the short
    // way round; the pose it starts from is the very one the 2D picture has, so the cut into 3D does not turn it.
    float yawDelta = yaw - kTopDownYaw;
    while (yawDelta > 3.14159265f)
    {
        yawDelta -= 6.28318531f;
    }
    while (yawDelta < -3.14159265f)
    {
        yawDelta += 6.28318531f;
    }
    const float y = kTopDownYaw + yawDelta * e;
    const float p = kTopDownPitch + (pitch - kTopDownPitch) * e;
    // The top-down end is the game's own 2D camera (CurrentTopDownPose and gViewCamera->mCurPos): its height, its
    // lens and its place. The place is not the character: in the top-down view the camera leads a car, lags a
    // runner and stops at the map's edge, so the character sits off centre there — the more the faster he moves.
    // Diving straight above him snapped the whole picture sideways by that offset on the first 3D frame, and the
    // climb back landed over him while the top-down frame that follows is drawn from the game's own camera. The
    // pivot therefore starts on the 2D camera's ground point (straight under its eye) and glides to the character's
    // 3D focus, so the dive leaves the top-down picture where it was and the climb ends on the place the next
    // top-down frame is drawn from.
    PortPass3D::Vec3 topPivot = focus;
    if (gViewCamera)
    {
        topPivot.mX = gViewCamera->mCurPos.mX.ToFloat();
        topPivot.mY = gViewCamera->mCurPos.mY.ToFloat();
    }
    const PortPass3D::Vec3 pivot = {topPivot.mX + (focus.mX - topPivot.mX) * e,
                                    topPivot.mY + (focus.mY - topPivot.mY) * e, focus.mZ};
    const float topDistance = top.mHeight - focus.mZ > 0.5f ? top.mHeight - focus.mZ : 0.5f;
    const float d = topDistance + (distance - topDistance) * e;
    const PortPass3D::Vec3 f = CameraForward(y, p);
    pCamera->mEye = {pivot.mX - f.mX * d, pivot.mY - f.mY * d, pivot.mZ - f.mZ * d};
    // The 3D camera BuildCamera built may sit a little off the plain orbit (its eye height is eased and lifted over
    // the ground behind it): carry that difference in from zero, so the dive lands on the very camera the 3D view
    // keeps using on the next frame.
    const float endResidualX = targetEye.mX - (focus.mX - targetFwd.mX * distance);
    const float endResidualY = targetEye.mY - (focus.mY - targetFwd.mY * distance);
    const float endResidualZ = targetEye.mZ - (focus.mZ - targetFwd.mZ * distance);
    pCamera->mEye.mX += endResidualX * e;
    pCamera->mEye.mY += endResidualY * e;
    pCamera->mEye.mZ += endResidualZ * e;
    BuildCameraBasis(y, p, pCamera);
    const float baseTan = tanf(kFieldOfView * 0.5f);
    pCamera->mTanHalfFov = top.mTanHalfFov + (baseTan - top.mTanHalfFov) * e;
    // A little widening of the view mid-dive, which reads as the street opening up under the camera. Squared so the
    // zoom starts and stops at rest like the rest of the move (a plain sine jumped the lens off the 2D picture's
    // zoom on the first frame and stopped it just as abruptly on the last).
    const float pulse = sinf(3.14159265f * t);
    pCamera->mTanHalfFov *= 1.0f + 0.10f * pulse * pulse;
}

// The shortest way from one yaw to another, both in radians.
static float YawDelta(float to, float from)
{
    float d = to - from;
    while (d > 3.14159265f)
    {
        d -= 6.28318531f;
    }
    while (d < -3.14159265f)
    {
        d += 6.28318531f;
    }
    return d;
}

// turn 899: the views the on-foot camera framing belongs to — the 3D view walking, not in a vehicle or a tank, not
// the top-down ones and not a script's own camera (the API's yaw/pitch/dist stay exact).
// PLAN-VR stage 1: the eye view (sEyeView, by sView3DOn): on foot the eye is kEyeHeight over the feet of a 0.422 body.
const float kEyeHeight = 0.385f;
const float kEyeNear = 0.015f;
float sEyeForward = 0.0f;
// The eyes of the first-person body from the followed sprite's own place, eased (BuildCamera), and where that body
// was put against the sprite when it was added.
float sEyeHeadEased[3] = {0.0f, 0.0f, kEyeHeight}; // (declared above StartEyeDive)
bool sEyeHeadReady;
float sFpBodyAt[3];
float sOwnJump; // reG2-3D (PLAN-VR): how high the player's own body is over the road in a jump: a headset's eyes go up with it
// How the first-person body stands against the eye: moved back and up, so the hands and the weapon come into the
// picture's lower part instead of staying under it.
float sFpBodyBack = 0.0f, sFpBodyUp = 0.07f;
void ReadFpTuning()
{
    static bool sRead;
    if (!sRead)
    {
        sRead = true;
        if (const char* p = getenv("REG2_3D_FPBODY"))
        {
            sscanf(p, "%f,%f,%f", &sFpBodyBack, &sFpBodyUp, &sEyeForward);
        }
    }
}
// In a vehicle the eye is the cabin's own (Model::mEye), noted by AddRiders for the car the player sits in: the
// offset from the car's centre in the car's frame (its lean applied, its turn not), and how many frames ago.
float sSeatEye[3];
int sSeatEyeAge = 1000;
// Turn 1223: the tank's room turns with its turret (TurnRoom). How far it is turned against the hull, to the left, and the frame
// the player last sat in it. Without a headset the turret goes with the look; in one the right stick turns it, as walls that go
// with the head would leave nothing in there to reach for.
float sRoomTurn;
int sRoomFrame = -100;
float sSeatTurn; // the same for the seat drawn last, 0 in every other car
bool InGunRoom()
{
    return sInVehicle && sFrameCounter - sRoomFrame <= 2;
}
float sFocusAngle; // the followed sprite's own turn this frame (PresentTpp)
// REG2_3D_TESTCABIN: the eye point of the test car's cabin in the level, and how many frames ago it was noted.
float sCabinTestEye[3];
int sCabinTestAge = 1000;
// How far the first-person eye looks up or down: the view's own pitch, or the head's in a headset (PresentTpp).
bool sHeadPitchOn;
float sHeadPitch;
float EyePitch()
{
    return sHeadPitchOn ? sHeadPitch : sViewPitch;
}

// Turn 1031: with something in his hands he looks down with the arms and what they hold, as he does looking up: the
// whole first-person body leans about its eyes. The body is then posed as for a look straight ahead, and this is the pitch that
// is left for the pose (the nod, the bowed eye, the chest). 0..1: how far the hands are full.
float sFpHandsFull;
struct FpGait
{
    float mPhase, mSwing, mRun, mHeavy;
    bool mReady;
};
FpGait sFpGait; // the player's own, for the gun before his eyes (SwayWithLook)
float sFpTiltUp; // the part of a look upwards the body leans by
float BodyPitch()
{
    const float pitch = EyePitch();
    return pitch < 0.0f ? pitch * (1.0f - sFpHandsFull) : pitch;
}

// PLAN-VR: wasted or busted, the player leaves his body: the eyes stand still in the street behind it, whatever becomes
// of it, until he is on his feet again. 0 no, 1 wasted, 2 busted.
int sAway;
PortPass3D::Vec3 sAwayEye;
float sAwayYaw;
float sAwayFrom[2]; // where the body lay when the place was chosen

// The player on his way into a car or out of it, as he was drawn (boarding.inl): what his eyes go with (EyePosition).
struct OwnBoarding
{
    int mFrame = -100;
    const void* mCar;
    float mAt[3]; // where his body is
    float mSit;   // 0 on the road .. 1 on the seat
    float mLow;   // how far the head is down to the seat's height
    float mEye;   // that height over the road, 0 without a seat
    float mAngle; // the car's
    bool mIn;
};
OwnBoarding sOwnBoarding;
bool OwnBoardingNow()
{
    return sFrameCounter - sOwnBoarding.mFrame <= 2;
}

// The picture tubes on a dashboard are there for the player alone: nothing of them is loaded or drawn in any other car. They come
// on when he sits down, take a second to warm up as a tube does, and go out behind him.
float CarTubes(const Car* pCar)
{
    CarSteerSlot& slot = KeptState(sCarSteer, pCar);
    const Ped* pPed = gGame_0x40 && gGame_0x40->mDrawPlayer ? gGame_0x40->mDrawPlayer->GetCameraModePed() : nullptr;
    // On his way in or out, seen from his head: the set stands there dark, and comes on once he is nearly in the seat.
    const bool boarding = OwnBoardingNow() && sOwnBoarding.mCar == pCar;
    const bool in = boarding ? sOwnBoarding.mIn && sOwnBoarding.mSit > 0.6f : pPed && pPed->mCar == pCar;
    slot.mTubes = std::max(boarding ? 0.02f : 0.0f, Clamp01(slot.mTubes + sWalkDt * (in ? 1.0f / 1.3f : -1.0f / 0.35f)));
    return slot.mTubes;
}

bool EyeViewNow()
{
    if (sAway || (PortPhoto::Active() && sPhotoOn))
    {
        return false;
    }
    // On its way into the head the camera is still outside the body, which is drawn whole until it arrives.
    if (!sEyeView || sEyeDiveDir > 0 || !sTppOn || sTopDownAudit || sTopDownGamePose)
    {
        return false;
    }
    return !sInVehicle || sSeatEyeAge <= 2 || OwnBoardingNow();
}

// The clock of the camera's way into the head and out of it (sEyeDive).
void AdvanceEyeDive()
{
    if (sEyeArrive < 1.0f)
    {
        sEyeArrive = fminf(1.0f, sEyeArrive + sWalkDt / kEyeArriveSeconds);
    }
    // REG2_3D_EYEDIVEAT=<0..1>: holds the camera at that point of its way into the head, for a still; empty lets go.
    if (const char* pAt = getenv("REG2_3D_EYEDIVEAT"))
    {
        if (*pAt)
        {
            sEyeDive = Clamp01(static_cast<float>(atof(pAt)));
            sEyeDiveDir = 1;
            return;
        }
    }
    if (sEyeDiveDir == 0)
    {
        return;
    }
    if (sTopDownAudit || sTopDownGamePose)
    {
        sEyeDiveDir = 0; // no eye view there: nothing to glide to
        return;
    }
    if (sEyeDiveDir > 0 && sInVehicle && sSeatEyeAge > 2)
    {
        return; // the seat's eye is noted as the car is drawn (AddRiders); a car without one stays the chase view
    }
    sEyeDive += static_cast<float>(sEyeDiveDir) * sWalkDt / kEyeDiveSeconds;
    if (sEyeDive >= 1.0f || sEyeDive <= 0.0f)
    {
        if (sEyeDiveDir > 0)
        {
            sEyeHeadReady = true; // eased on from here, not snapped to the pose
            sEyeArrive = 0.0f;
        }
        sEyeDive = Clamp01(sEyeDive);
        sEyeDiveDir = 0;
    }
}

// The player's own body on the camera's way into his head: gone before the camera is in it, or the inside of the face
// is what one sees.
float EyeDiveBodyFade()
{
    if (sEyeDiveDir == 0)
    {
        return 1.0f;
    }
    const float k = Clamp01((0.68f - sEyeDive) / 0.22f);
    return k * k * (3.0f - 2.0f * k);
}

float EyeTanHalfFov()
{
    // The first-person lens is wider than the boom's: 72 degrees top to bottom (104 across a 16:9 picture)
    // against 60, so the gun is a smaller part of the picture and more of the street is in it.
    // REG2_3D_FPFOV=<degrees> sets it.
    static const float sEyeFov = getenv("REG2_3D_FPFOV") ? static_cast<float>(atof(getenv("REG2_3D_FPFOV"))) : 72.0f;
    const float wide = tanf(sEyeFov * 0.5f * 3.14159265f / 180.0f);
    const float lens = sSights > 0.0f && !sInVehicle ? PortModels3DDraw::SightLens(sSightsGun) : 0.0f;
    if (lens <= 0.0f)
    {
        return wide;
    }
    const float k = sSights * sSights * (3.0f - 2.0f * sSights);
    return wide + (tanf(lens * 0.5f * 3.14159265f / 180.0f) - wide) * k;
}

// Through the sights the picture is larger, and the same move of the hand turns the view by the same part of it.
float LookScale()
{
    return sSights > 0.0f ? EyeTanHalfFov() / tanf(36.0f * 3.14159265f / 180.0f) : 1.0f;
}

bool FootView()
{
    return sTppOn && !sInVehicle && !sInTank && !sTopDownAudit && !sApiCamera && !sTopDownGamePose;
}

// Where the character's eyes are: in his head on foot, over his seat in a vehicle.
PortPass3D::Vec3 EyePlace(const PortPass3D::Vec3& focus, float viewYaw)
{
    PortPass3D::Vec3 at = focus;
    if (sInVehicle && !OwnBoardingNow())
    {
        // The driver's (or the passenger's) eyes in the cabin, turned with the car.
        const float c = cosf(sFocusAngle), s = sinf(sFocusAngle);
        at.mX = focus.mX + sSeatEye[0] * c + sSeatEye[1] * s;
        at.mY = focus.mY - sSeatEye[0] * s + sSeatEye[1] * c;
        at.mZ = focus.mZ - sFocusLift - kFocusHeight + sSeatEye[2];
        // Looking down at his knees he leans towards the wheel, so the eye is over the chest and not in the collar.
        // In the headset he leans himself.
        const float lean = PortVR::Running() ? 0.0f : 0.035f * (1.0f - Clamp01((EyePitch() + 1.0f) / 0.5f));
        at.mX += sinf(sFocusAngle + sSeatTurn) * lean;
        at.mY += cosf(sFocusAngle + sSeatTurn) * lean;
    }
    else if (PortVR::Running())
    {
        // PLAN-VR: over his feet at a standing man's height, whatever the pose does with the head: a view that bobs, leans
        // and falls over by itself is what makes one sick. The headset adds the player's own head.
        PortPass3D::Vec3 eye = focus;
        float height = kEyeHeight + sOwnJump;
        if (OwnBoardingNow())
        {
            // Over the sill with the body, bent under the edge of the roof.
            eye.mX = sOwnBoarding.mAt[0];
            eye.mY = sOwnBoarding.mAt[1];
            height += sOwnBoarding.mEye > 0.0f ? (sOwnBoarding.mEye - height) * sOwnBoarding.mLow : 0.0f;
        }
        if (!getenv("REG2_3D_NOCAMCOLLIDE"))
        {
            eye = OffTheWalls(eye, kEyeWallRadius);
        }
        at = {eye.mX, eye.mY, focus.mZ - sFocusLift - kFocusHeight + height};
    }
    else
    {
        // Looking down, the eye leans out over the chest, as a bowed head does: the collar stays out of the picture.
        const float bowed = 1.0f - Clamp01((BodyPitch() + 0.70f) / 0.45f);
        const float lean = sEyeForward + 0.05f * bowed;
        const bool boarding = OwnBoardingNow(); // the game's focus goes over to the car on the way
        PortPass3D::Vec3 eye = boarding ? PortPass3D::Vec3{sOwnBoarding.mAt[0], sOwnBoarding.mAt[1], focus.mZ} : focus;
        eye.mX += sEyeHeadEased[0] + sinf(viewYaw) * lean;
        eye.mY += sEyeHeadEased[1] + cosf(viewYaw) * lean;
        // The eye stays with the body: only the near plane's own room is kept from a wall, and it is kept for
        // the eye itself, where the pose and the lean have put it (a running head is ahead of the feet). The
        // boom's pivot radius (0.18) pulled the eye back out of the head of a player standing at a wall, behind
        // his own shoulders.
        if (!getenv("REG2_3D_NOCAMCOLLIDE"))
        {
            eye = OffTheWalls(eye, kEyeWallRadius);
        }
        at.mX = eye.mX;
        at.mY = eye.mY;
        at.mZ = (boarding ? sOwnBoarding.mAt[2] : focus.mZ - sFocusLift - kFocusHeight) + sEyeHeadEased[2];
    }
    return at;
}

// The same, without a jump between the head of a body on its way in or out and the cabin's own eye point: what is between the
// two as he sits down (or gets up) is made up for over a sixth of a second.
PortPass3D::Vec3 EyePosition(const PortPass3D::Vec3& focus, float viewYaw)
{
    static int sLast, sMode;
    static float sOff[3], sWas[3], sEase;
    PortPass3D::Vec3 at = EyePlace(focus, viewYaw);
    const int mode = OwnBoardingNow() ? 1 : (sInVehicle ? 2 : 0);
    float now[3] = {at.mX, at.mY, at.mZ};
    if (sLast != sFrameCounter)
    {
        const bool follows = sFrameCounter - sLast <= 2;
        sLast = sFrameCounter;
        sEase = follows ? sEase * expf(-sWorldDt / 0.055f) : 0.0f;
        if (follows && mode != sMode && (mode == 1 || sMode == 1))
        {
            float moved = 0.0f;
            for (int i = 0; i < 3; i++)
            {
                sOff[i] = sWas[i] - now[i];
                moved += sOff[i] * sOff[i];
            }
            sEase = moved < 0.36f ? 1.0f : 0.0f;
        }
        sMode = mode;
        for (int i = 0; i < 3; i++)
        {
            sWas[i] = now[i] + sOff[i] * sEase;
        }
        static const bool sEyeDbg = getenv("REG2_3D_CLIPDBG") != nullptr;
        if (sEyeDbg)
        {
            LogLine("[eye] f %d mode %d at %.3f %.3f %.3f yaw %.3f ease %.2f step %.2f\n", sFrameCounter, mode, sWas[0], sWas[1], sWas[2], viewYaw,
                    sEase, PortInterp::DrawTime());
        }
    }
    return {now[0] + sOff[0] * sEase, now[1] + sOff[1] * sEase, now[2] + sOff[2] * sEase};
}

// The driver sits in the car and not in the street: on a ramp his eyes tip with the cabin. While they stayed level (until
// turn 1124) the roof came down before them on the way down, and the dashboard rose on the way up. The body's small sway on
// its springs is left to the cabin: the street would rock with it.
void LeanWithCar()
{
    const float wanted[2] = {sSeatTilt[0], -sSeatTilt[1]};
    const bool sits = sInVehicle && EyeViewNow();
    static bool sWas;
    for (int i = 0; i < 2; i++)
    {
        const float share = Clamp01((fabsf(wanted[i]) - 0.025f) / 0.055f);
        const float to = sits ? wanted[i] * share * share * (3.0f - 2.0f * share) : 0.0f;
        sSeatLean[i] = !sits || !sWas ? to : sSeatLean[i] + (to - sSeatLean[i]) * (1.0f - expf(-sWalkDt / 0.09f));
    }
    sWas = sits;
}

// The flat screen's camera, tipped with the car (PortVR::HeadCamera does it for the headset).
void LeanCamera(PortPass3D::Camera* pCamera)
{
    const float pc = cosf(sSeatLean[0]), ps = sinf(sSeatLean[0]), rc = cosf(sSeatLean[1]), rs = sinf(sSeatLean[1]);
    const float s = sinf(sFocusAngle + sSeatTurn), c = cosf(sFocusAngle + sSeatTurn);
    const float ahead[3] = {s * pc, c * pc, ps}, up0[3] = {-s * ps, -c * ps, pc}, right0[3] = {-c, s, 0.0f};
    float up[3], right[3];
    for (int i = 0; i < 3; i++)
    {
        right[i] = right0[i] * rc - up0[i] * rs;
        up[i] = up0[i] * rc + right0[i] * rs;
    }
    for (PortPass3D::Vec3* pWay : {&pCamera->mRight, &pCamera->mUp, &pCamera->mFwd})
    {
        const float r = -pWay->mX * c + pWay->mY * s, a = pWay->mX * s + pWay->mY * c, u = pWay->mZ;
        *pWay = {right[0] * r + ahead[0] * a + up[0] * u, right[1] * r + ahead[1] * a + up[1] * u, right[2] * r + ahead[2] * a + up[2] * u};
    }
}

void BuildCamera(PortPass3D::Vec3 focus, PortPass3D::Camera* pCamera, float aspect)
{
    const PortPass3D::Vec3 focusGiven = focus;
    // The pitch offset the boom's fit works with (see BestBoomPitch): kept across frames so the camera eases out of
    // and back into the player's own view, and dropped when the view snaps (a respawn or a scripted camera).
    static float sFitOffset;
    static bool sFitOffsetReady;
    // The view eases towards where the mouse has put it: the raw mouse yaw moved the whole frame at once and the
    // street swung round in hard steps, which is what made the follow camera read as rough beside the top-down view.
    // A script's own camera (REG2_3D_API) and the audit view snap instead, so a test gets the frame it asked for; a
    // jump of more than half a circle is a teleport or a respawn and snaps too, rather than spinning.
    const float yawGap = fabsf(YawDelta(sYaw, sViewYaw));
    // Half a turn's gap is a respawn or a script's teleport (snap); a quick mouse flick is not — at 0.6 rad it used to
    // snap too, so a fast turn of the camera jumped instead of swinging.
    const bool firstView = !sViewReady;
    if (firstView || sApiCamera || sTopDownAudit || yawGap > 2.6f)
    {
        sViewYaw = sYaw;
        sViewPitch = sPitch;
        sViewReady = true;
        sFitOffsetReady = false;
        sYawFit = 0.0f;
        sBonnet = 0.0f;
    }
    else
    {
        // A slow move eases like before; a fast one closes quicker so the view follows a swipe instead of trailing it.
        // reG2-3D (turn 779): aiming makes the view stiff (a 18 ms follow), so the crosshair does not trail the stick.
        float tau = yawGap > 0.30f ? 0.032f : 0.075f;
        if (sTppOn && !sTopDownAudit && sAimCam > 0.0f)
        {
            tau += (0.018f - tau) * sAimCam;
        }
        const float k = 1.0f - expf(-sWalkDt / tau);
        sViewYaw += YawDelta(sYaw, sViewYaw) * k;
        sViewPitch += (sPitch - sViewPitch) * k;
    }
    const float viewYaw = sViewYaw;
    if (sCabinTestAge <= 2)
    {
        BuildCameraBasis(viewYaw, sViewPitch, pCamera);
        pCamera->mEye = {sCabinTestEye[0], sCabinTestEye[1], sCabinTestEye[2]};
        pCamera->mTanHalfFov = tanf(kFieldOfView * 0.5f);
        pCamera->mAspect = aspect;
        pCamera->mValid = true;
        pCamera->mNear = kEyeNear;
        return;
    }
    if (sAway)
    {
        BuildCameraBasis(viewYaw, 0.0f, pCamera);
        pCamera->mEye = sAwayEye;
        pCamera->mTanHalfFov = EyeTanHalfFov();
        pCamera->mAspect = aspect;
        pCamera->mValid = true;
        pCamera->mNear = kEyeNear;
        sCameraDistanceNow = 0.0f;
        sYawFit = 0.0f;
        sBonnet = 0.0f;
        return;
    }
    if (EyeViewNow())
    {
        // PLAN-VR stage 1: no boom: the eye stands in the character's head and looks where the player does. The focus
        // is kept off the walls as the boom's pivot is, so the near plane does not cut into one he leans on.
        BuildCameraBasis(viewYaw, sViewPitch, pCamera);
        if (!sInVehicle)
        {
            // In the body's own head as its pose has it (the lean of a run, the bob of a walk: PortModels3DDraw::
            // EyeHeadOffset, a frame old and eased), and just ahead of the face; standing upright until a pose is known.
            ReadFpTuning();
            float fresh[3];
            if (PortModels3DDraw::EyeHeadOffset(fresh))
            {
                const float k = sEyeHeadReady ? 1.0f - expf(-sWalkDt / 0.05f) : 1.0f;
                // Of the head's own rocking with the steps the eye takes a part: a run's whole 8 cm, twice a stride, is more
                // than anybody sees of it, and with a gun held before the eyes the street and the gun went up and down.
                // sMean is the head without the steps: a crouch, a lean and the way he turns come through whole.
                static float sMean[3];
                const float slow = sEyeHeadReady ? 1.0f - expf(-sWalkDt / 0.30f) : 1.0f;
                const float rock = 1.0f - 0.62f * sFpHandsFull;
                for (int i = 0; i < 3; i++)
                {
                    sMean[i] += (fresh[i] - sMean[i]) * slow;
                    const float to = sMean[i] + (fresh[i] - sMean[i]) * rock;
                    sEyeHeadEased[i] += (to + sFpBodyAt[i] - sEyeHeadEased[i]) * k;
                }
                sEyeHeadReady = true;
            }
            else if (!sEyeHeadReady)
            {
                sEyeHeadEased[0] = sEyeHeadEased[1] = 0.0f;
                sEyeHeadEased[2] = kEyeHeight;
            }
        }
        if (sInVehicle && !PortVR::Running())
        {
            LeanCamera(pCamera);
        }
        pCamera->mEye = EyePosition(focus, viewYaw);
        pCamera->mTanHalfFov = EyeTanHalfFov();
        pCamera->mAspect = aspect;
        pCamera->mValid = true;
        // What is a hand's breadth from the eye is in the picture: the weapon, the wheel, the cabin's pillars.
        pCamera->mNear = kEyeNear;
        sCameraDistanceNow = 0.0f;
        sYawFit = 0.0f;
        sBonnet = 0.0f;
        return;
    }
    // Turn 869: on foot the camera sits a little lower — the pitch is raised by kFootPitchRaise (the eye closer to
    // the focus height instead of above the head); the chase view in a car keeps the player's own pitch. turn 899:
    // the on-foot boom is kFootBoomScale × the boom (see the constants).
    const bool footView = FootView();
    if (footView)
    {
        focus.mZ -= kFootFocusDrop;
    }
    float pitch = sViewPitch + (sInTank ? kTankPitch : sTppOn && sInVehicle && !sApiCamera && !sTopDownAudit ? kCarPitch : 0.0f) + (footView ? kFootPitchRaise : 0.0f);
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): CAMERA DISTANCE and, in a car, DISTANCE AT SPEED lengthen the boom
    // reG2-3D (turn 779): the aim camera (sAimCam): the boom shortens and the lens narrows with it, so the character
    // keeps its size on the screen while the street comes closer. Top-down views and the audit camera keep their own
    // lens and boom.
    const float aimK = sTppOn && !sTopDownAudit ? sAimCam : 0.0f;
    const float wanted = sDistance * sDistanceScale * (footView ? kFootBoomScale : 1.0f) *
        PortCameraExtras::BoomScale(sChaseSpeed) * (1.0f - kAimBoomDolly * aimK);
    float distance = wanted;
    float cameraLift = 0.0f;
    float yawUsed = viewYaw;
    // REG2_3D_ORBIT=<radians>: the boom swings round the player by this much without turning him, so a test can look
    // at his pose from the front or the side.
    const char* pOrbit = getenv("REG2_3D_ORBIT");
    const float orbit = pOrbit ? static_cast<float>(atof(pOrbit)) : 0.0f;
    yawUsed += orbit;
    if (!sTopDownAudit && !getenv("REG2_3D_NOCAMCOLLIDE"))
    {
        focus = OffTheWalls(focus);
        // Turn 664: the camera keeps the player's own pitch on a ramp or a flight of stairs — the old slope follow
        // (BoomGroundRise: the pitch tilted with the ground the boom stood over) made the view swing up and back by
        // itself on every ramp. The boom's terrain lift (BoomTerrainLift, in Clearance) still raises the eye over
        // ground behind so descending never shortens the boom, and that is all it does.
        // The boom's yaw may slide off the player's along a wall it grazes, so it keeps its length instead of
        // popping in towards the character (see BestBoomYaw). The slide eases in and out like the pitch fit below;
        // the script camera keeps the exact yaw it asked for.
        {
            const float keep = sCameraDistanceNow < wanted ? sCameraDistanceNow : wanted;
            // A script's own camera keeps its exact yaw unless the test asks for the slide (REG2_3D_FITYAW);
            // REG2_3D_NOYAWFIT turns the slide off everywhere (the A/B measurement of a camera run).
            const bool allowYawFit =
                sTppOn && !sVrView && !getenv("REG2_3D_NOYAWFIT") && (!sApiCamera || getenv("REG2_3D_FITYAW") != nullptr);
            const float yawTarget = allowYawFit ? BestBoomYaw(focus, viewYaw, pitch, wanted, keep) : 0.0f;
            const float tau = fabsf(yawTarget) > fabsf(sYawFit) ? kCameraLiftIn : kCameraLiftOut;
            const float k = 1.0f - expf(-sWalkDt / tau);
            sYawFit += (yawTarget - sYawFit) * k;
            if (fabsf(yawTarget - sYawFit) < 0.0006f)
            {
                sYawFit = yawTarget;
            }
        }
        yawUsed = viewYaw + sYawFit + orbit;
        // The pitch the boom fits at, and the ease between it and the player's own: something that comes between the
        // eye and the character (a wall behind, a ceiling overhead) swings the camera out of the way quickly, and it
        // comes back to the view the player chose slowly once the way is clear. Nothing here snaps: even a fit that
        // crosses from the lift to the duck eases in over the fast tau, and the clearance just below keeps the eye
        // out of the level meanwhile.
        const float fitPitch = BestBoomPitch(focus, yawUsed, pitch, wanted);
        const float fitOffset = fitPitch - pitch;
        if (!sFitOffsetReady)
        {
            sFitOffset = fitOffset;
            sFitOffsetReady = true;
        }
        else
        {
            const float tau = fabsf(fitOffset) > fabsf(sFitOffset) ? kCameraLiftIn : kCameraLiftOut;
            const float k = 1.0f - expf(-sWalkDt / tau);
            sFitOffset += (fitOffset - sFitOffset) * k;
            if (fabsf(fitOffset - sFitOffset) < 0.0008f)
            {
                sFitOffset = fitOffset;
            }
        }
        pitch += sFitOffset;
        if (pitch < -1.50f)
        {
            pitch = -1.50f;
        }
        // Measured at the yaw and pitch actually drawn (the eased offsets may still be on their way in), so the eye
        // never sits inside the level however quickly an obstruction arrives. The clearance also returns how far the
        // boom had to be lifted over the ground behind (zero on flat ground and gentle slopes).
        distance = Clearance(focus, CameraForward(yawUsed, pitch), wanted, &cameraLift);
    }
    else
    {
        sYawFit = 0.0f;
    }
    BuildCameraBasis(yawUsed, pitch, pCamera);
    // The clearance the boom really has, before the spring arm's easing below: the bonnet view's second trigger.
    const float clearBoom = distance;
    // The spring arm already shortened `distance` to the first obstacle (or kept the requested one when clear).
    // Coming back out is eased so a ramp or a kerb the boom grazed does not snap the camera away; the shortening is
    // eased too (fast), and clamped to what is clear plus the eye's own radius, so the boom cannot lag into a wall
    // but a wall or a ceiling arriving does not jerk the view in one frame either.
    static float sDistanceSmooth;
    if (firstView || fabsf(distance - sDistanceSmooth) > 4.0f)
    {
        sDistanceSmooth = distance;
    }
    else
    {
        const bool shortening = distance < sDistanceSmooth;
        const float tau = shortening ? kCameraBoomIn : kCameraBoomOut;
        const float k = 1.0f - expf(-sWalkDt / tau);
        sDistanceSmooth += (distance - sDistanceSmooth) * k;
        if (shortening && sDistanceSmooth > distance + kCameraWallRadius)
        {
            sDistanceSmooth = distance + kCameraWallRadius;
        }
        if (fabsf(distance - sDistanceSmooth) < 0.0015f)
        {
            sDistanceSmooth = distance;
        }
    }
    distance = sDistanceSmooth;
    sCameraDistanceNow = distance;
    const PortPass3D::Vec3 fwd = pCamera->mFwd;
    float eyeX = focus.mX - fwd.mX * distance;
    float eyeY = focus.mY - fwd.mY * distance;
    const float baseEyeZ = focus.mZ - fwd.mZ * distance;
    // The floor is already part of the clearance sphere; this only guards the top-down audit camera and a rounding
    // edge, and it is small enough not to lift the eye into a ceiling or off the line when the camera is squeezed in.
    const float feet = RoadUnder(focus);
    const float floorZ = feet + 0.06f;
    // Driveways, kerbs and ramps step the character's z by a whole block edge in one frame. The spring arm follows
    // exactly on the ground, but the eye height is eased (time-based, so the same at any frame rate): rising faster
    // than falling, so going up a ramp never lets the camera sink into it, while cresting and coming down does not
    // drop the picture by a step. The terrain lift goes on top un-eased, so the eye cannot lag under the ground the
    // boom was just cleared against.
    static float sEyeZSmooth;
    if (firstView || fabsf(baseEyeZ - sEyeZSmooth) > 2.5f)
    {
        sEyeZSmooth = baseEyeZ;
    }
    else
    {
        const float tau = baseEyeZ > sEyeZSmooth ? 0.03f : 0.10f;
        const float kEye = 1.0f - expf(-sWalkDt / tau);
        sEyeZSmooth += (baseEyeZ - sEyeZSmooth) * kEye;
    }
    const float liftFrac = wanted > 0.0f ? distance / wanted : 0.0f;
    float eyeZ = sEyeZSmooth + cameraLift * liftFrac;
    if (eyeZ < floorZ)
    {
        eyeZ = floorZ;
    }
    // Turn 625: the bonnet view in a vehicle. Under a low deck over the road (a bridge, an elevated road) the chase
    // boom behind the car has no room, and a wall behind squeezes it into the car; instead of the eye sinking into
    // the car the camera slides forward over it to just behind the bonnet, just above the car's body there, looking ahead.
    // The blend eases in fast and back out slowly, so passing under a bridge reads as the camera moving over the car
    // and returning behind it once the deck is behind. It only engages when the bonnet eye fits under the ceiling —
    // a tall vehicle that leaves no room over its own roof keeps the chase view.
    if (sChasing && !sApiCamera && !sTopDownAudit && !sInTank && !getenv("REG2_3D_NOCAMCOLLIDE"))
    {
        const float ground = RoadUnder(focus);
        float rise = sBonnetTop + kBonnetLift;
        if (rise < kBonnetMinRise)
        {
            rise = kBonnetMinRise;
        }
        const float headroom = CeilingHeadroom(focus);
        const bool fits = rise + kCameraVerticalRadius + 0.02f <= headroom;
        bool onBonnet = false;
        if (getenv("REG2_3D_BONNET"))
        {
            onBonnet = true;
        }
        else if (!getenv("REG2_3D_NOBONNET"))
        {
            onBonnet = fits && (headroom < kBonnetHeadroom || clearBoom < fminf(kCarChaseMinBoom, wanted * 0.85f));
        }
        const float target = onBonnet ? 1.0f : 0.0f;
        const float tau = target > sBonnet ? kBonnetTauIn : kBonnetTauOut;
        const float kB = 1.0f - expf(-sWalkDt / tau);
        sBonnet += (target - sBonnet) * kB;
        if (fabsf(target - sBonnet) < 0.002f)
        {
            sBonnet = target;
        }
        if (sBonnet > 0.0f)
        {
            const float bonnetX = focus.mX + sinf(yawUsed) * kBonnetForward;
            const float bonnetY = focus.mY + cosf(yawUsed) * kBonnetForward;
            const float bonnetZ = ground + rise;
            eyeX += (bonnetX - eyeX) * sBonnet;
            eyeY += (bonnetY - eyeY) * sBonnet;
            eyeZ += (bonnetZ - eyeZ) * sBonnet;
            // Mid-slide the eye is over the car: keep it above the car's own roof, so it passes over a tall cab
            // instead of through it (at the bonnet itself the eye is where the bonnet puts it).
            const float along = (eyeX - focus.mX) * sinf(yawUsed) + (eyeY - focus.mY) * cosf(yawUsed);
            if (along > -0.60f && along < kBonnetForward - 0.02f)
            {
                const float roofClear = ground + sChaseTop + 0.05f;
                const float bonnetZ = ground + rise;
                const float keep = roofClear < bonnetZ ? roofClear : bonnetZ;
                if (eyeZ < keep)
                {
                    eyeZ = keep;
                }
            }
        }
    }
    else
    {
        sBonnet = 0.0f;
    }
    if (sBonnet > 0.0f)
    {
        // The boom's pitch fit (lift / duck) is measured for the chase boom; in the bonnet view the player's own
        // pitch holds (turn 625).
        BuildCameraBasis(yawUsed, pitch + (sViewPitch - pitch) * sBonnet, pCamera);
    }
    pCamera->mEye = {eyeX, eyeY, eyeZ};
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): in a car LOOK AHEAD tilts the view ahead along the view direction
    // with speed. The eye and the boom stay on the car's own centre (where the orbit, the wall clearance and the
    // ramp fit are measured from); only the aim point slides forward, so the frame shows more of the road ahead and
    // the car sits lower in it. Shifting the focus (the boom's pivot) instead made the camera orbit a point in front
    // of the car whenever it drove.
    if (sChasing && !sApiCamera)
    {
        // Only looking along the road: turned or tilted by the player, the camera looks at the car it goes round.
        const float turned = fabsf(YawDelta(sYaw, sFocusAngle));
        const float tilted = fabsf(sViewPitch - kDefaultPitch);
        const float along = Clamp01(1.25f - turned / 0.8f) * Clamp01(1.15f - tilted / 0.45f);
        const float lead = PortCameraExtras::LookAheadLead(sChaseSpeed) * along * along * (3.0f - 2.0f * along);
        if (lead > 0.0f)
        {
            // In the bonnet view the eye is already ahead of (and lower than) the focus, so the aim point moves
            // forward with it and looks down a fixed gentle angle over the road instead of up at the focus's
            // height (turn 625): the view keeps looking down the road the way the chase look-ahead does.
            const float ahead = lead + kBonnetForward * sBonnet;
            const float aimX = focus.mX + sinf(yawUsed) * ahead - pCamera->mEye.mX;
            const float aimY = focus.mY + cosf(yawUsed) * ahead - pCamera->mEye.mY;
            const float chaseAimZ = focus.mZ - pCamera->mEye.mZ;
            const float bonnetAimZ = -0.07f * (lead + ahead);
            const float aimZ = chaseAimZ + (bonnetAimZ - chaseAimZ) * sBonnet;
            const float aimLen = sqrtf(aimX * aimX + aimY * aimY + aimZ * aimZ);
            if (aimLen > 1e-4f)
            {
                BuildCameraBasis(atan2f(aimX, aimY), asinf(ClampTo(aimZ / aimLen, -1.0f, 1.0f)), pCamera);
            }
        }
    }
    if (aimK > 0.0f)
    {
        // reG2-3D (turn 779): over the right shoulder while aiming, so the body sits just left of the crosshair
        pCamera->mEye.mX += pCamera->mRight.mX * kAimSide * aimK;
        pCamera->mEye.mY += pCamera->mRight.mY * kAimSide * aimK;
        pCamera->mEye.mZ += pCamera->mRight.mZ * kAimSide * aimK;
    }
    {
        // Turn 1095: what the aim camera has not moved already, and no further than the wall beside the eye.
        const float want = footView && PortTwinStick::RestingReticle() ? kTouchSide : 0.0f;
        sTouchSide = firstView ? want : sTouchSide + (want - sTouchSide) * (1.0f - expf(-sWalkDt / kTouchSideTau));
        const float rest = sTouchSide - kAimSide * aimK;
        const PortPass3D::Vec3 from = pCamera->mEye;
        float side = 0.0f;
        while (side < rest)
        {
            const float next = side + 0.01f < rest ? side + 0.01f : rest;
            const PortPass3D::Vec3 at = {from.mX + pCamera->mRight.mX * next, from.mY + pCamera->mRight.mY * next, from.mZ};
            if (CameraBlocked(at, kCameraWallRadius, kCameraVerticalRadius))
            {
                sTouchSide = side + kAimSide * aimK; // it comes back gently once the wall is past
                break;
            }
            side = next;
            pCamera->mEye = at;
        }
    }
    pCamera->mTanHalfFov = tanf(kFieldOfView * 0.5f) / (1.0f + kAimFovNarrow * aimK); // turn 779: the aim camera's lens
    pCamera->mAspect = aspect;
    pCamera->mValid = true;
    if (sEyeDiveDir != 0 && sEyeDive > 0.0f && !sTopDownAudit && !sTopDownGamePose)
    {
        // Turn 1062: between the boom and the head. Along the boom's own line, which is clear, so no wall is crossed;
        // it leaves and arrives gently. The lens and the look go with it.
        const float k = sEyeDive * sEyeDive * (3.0f - 2.0f * sEyeDive);
        const PortPass3D::Vec3 from = pCamera->mEye;
        const PortPass3D::Vec3 to = EyePosition(focusGiven, viewYaw);
        const PortPass3D::Vec3 look = pCamera->mFwd;
        const PortPass3D::Vec3 eyeLook = CameraForward(viewYaw, sViewPitch);
        const float x = look.mX + (eyeLook.mX - look.mX) * k;
        const float y = look.mY + (eyeLook.mY - look.mY) * k;
        const float z = look.mZ + (eyeLook.mZ - look.mZ) * k;
        const float length = sqrtf(x * x + y * y + z * z);
        if (length > 1e-3f)
        {
            BuildCameraBasis(atan2f(x, y), asinf(ClampTo(z / length, -1.0f, 1.0f)), pCamera);
        }
        pCamera->mEye = {from.mX + (to.mX - from.mX) * k, from.mY + (to.mY - from.mY) * k, from.mZ + (to.mZ - from.mZ) * k};
        pCamera->mTanHalfFov += (EyeTanHalfFov() - pCamera->mTanHalfFov) * k;
        pCamera->mNear += (kEyeNear - pCamera->mNear) * k;
    }
}

// Reads the mouse and turns the view. Relative motion: the pointer never leaves the window. REG2_3D_NOMOUSE leaves
// the view where the environment put it, which is the only way a headless check can aim the camera.
// reG2-3D (turn 779): the aim camera's blend: 1 while the AIM control is held on foot in the 3D view (TppAiming),
// else 0; stiff both ways (kAimCamIn / kAimCamOut), so the view snaps to the shoulder without swimming.
static void PollAimCam()
{
    // First person: AIM brings the gun up before the eye. A change of weapon takes the one down before the other comes up.
    const bool sights = EyeViewNow() && !sInVehicle && !PortVR::Running() && !OwnBoardingNow() && sOwnGun >= 0 &&
                        (port_AimHeld() || getenv("REG2_3D_FORCEAIM") != nullptr) && TppAiming() && PortModels3DDraw::SightLens(sOwnGun) > 0.0f;
    if (sSights <= 0.0f)
    {
        sSightsGun = sOwnGun;
    }
    const bool raise = sights && sSightsGun == sOwnGun;
    sSights = Clamp01(sSights + (raise ? sWalkDt / 0.20f : -sWalkDt / 0.15f));
    if (!EyeViewNow())
    {
        sSights = 0.0f;
    }
    if (sEyeDiveDir > 0)
    {
        return; // first person aims all the time (TppAiming): no step over the shoulder on the way into the head
    }
    // reG2-3D (turn 806): AIM VIEW off leaves the chase camera where it is while aiming
    // PLAN-VR: nor in the headset, whose picture does not move by itself.
    const float target = TppAiming() && PortSettings::AimView() && !PortVR::Running() ? 1.0f : 0.0f;
    const float tau = target > sAimCam ? kAimCamIn : kAimCamOut;
    const float k = 1.0f - expf(-sWalkDt / tau);
    sAimCam += (target - sAimCam) * k;
    if (fabsf(target - sAimCam) < 0.002f)
    {
        sAimCam = target;
    }
}

// The touch controls' look not yet turned into the view's (AddLook), in radians.
float sTouchLookX, sTouchLookY;

// The player swings the camera round the car, all the way if he likes. The view goes with his hand at once; only the car's
// own turns are followed late (kChaseFollowTau).
static void OrbitCar(float by)
{
    sOrbit += by;
    sOrbit -= sOrbit > 3.14159265f ? 6.28318531f : (sOrbit < -3.14159265f ? -6.28318531f : 0.0f);
    sYaw += by;
}

void PollMouse(SDL_Window* pWindow)
{
    PollAimCam();
    // reG2-3D (turn 859): how long the view has been left alone, for the on-foot follow camera (cleared below
    // wherever the mouse or the right stick actually turns it).
    sLookAgo += sWalkDt;
    // The pause menu owns the pointer while it is open: relative mode is left, so the cursor shows and moves over the
    // menu as it does in the frontend (in relative mode SDL locks it to the window and keeps it hidden, so only the
    // keyboard worked in the pause). The view behind no longer turns either (nor from the pad's right stick, which
    // PollMouse reads) and the motion is drained rather than left to pile up, or the first frame after RESUME would
    // snap the camera round by everything the mouse moved in the menu.
    if (PortPhoto::Active()) // turn 1190: its camera turns with the mouse as the view does, and with a finger
    {
        static const bool sNoMouse = getenv("REG2_3D_NOMOUSE") != nullptr;
        float x = 0.0f, y = 0.0f;
        if (pWindow && !sNoMouse)
        {
            const bool fresh = !SDL_GetWindowRelativeMouseMode(pWindow);
            if (fresh)
            {
                SDL_SetWindowRelativeMouseMode(pWindow, true);
            }
            SDL_GetRelativeMouseState(&x, &y);
            x = fresh ? 0.0f : x;
            y = fresh ? 0.0f : y;
        }
        PortPhoto::Look(-x * kMouseYaw * LookScale() - sTouchLookX, -y * kMousePitch * LookScale() - sTouchLookY);
        sTouchLookX = sTouchLookY = 0.0f;
        return;
    }
    if (PortPauseMenu::IsOpen())
    {
        if (pWindow && SDL_GetWindowRelativeMouseMode(pWindow))
        {
            SDL_SetWindowRelativeMouseMode(pWindow, false);
        }
        float drainX = 0.0f;
        float drainY = 0.0f;
        SDL_GetRelativeMouseState(&drainX, &drainY);
        sTouchLookX = sTouchLookY = 0.0f;
        return;
    }
    // REG2_3D_SPIN=<rad/frame>: a scripted yaw turn for tests, so a headless run exercises every view direction
    // the mouse can reach instead of only the one the spawn angle happens to face.
    if (const char* pSpin = getenv("REG2_3D_SPIN"))
    {
        sYaw += static_cast<float>(atof(pSpin));
        while (sYaw > 6.28318530718f)
        {
            sYaw -= 6.28318530718f;
        }
        while (sYaw < 0.0f)
        {
            sYaw += 6.28318530718f;
        }
    }
    // A finger's look, in the mouse's own units: it turns the view (or orbits the car) as the mouse does below.
    float dx = sTouchLookX / kMouseYaw;
    float dy = sTouchLookY / kMousePitch;
    sTouchLookX = sTouchLookY = 0.0f;
    if (getenv("REG2_3D_NOMOUSE") && dx == 0.0f && dy == 0.0f)
    {
        return;
    }
    if (pWindow && !SDL_GetWindowRelativeMouseMode(pWindow))
    {
        SDL_SetWindowRelativeMouseMode(pWindow, true);
        // Coming back from the pause, the switch warps the pointer into the window: that jump is not the player's look.
        float warpX = 0.0f;
        float warpY = 0.0f;
        SDL_GetRelativeMouseState(&warpX, &warpY);
    }
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    SDL_GetRelativeMouseState(&mouseX, &mouseY);
    dx += mouseX;
    dy += mouseY;
    // The right stick looks too: in the top-down view the sticks were wired to the reticle only (port_TwinStickInput),
    // so in TPP — where the aim is the camera's own direction — the pad could not turn the view at all. Its axis is
    // read on the pad itself so the mouse and the pad add up instead of one swallowing the other.
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): while the RADIO DIAL is up the right stick turns its knob, and while the
    // WEAPON WHEEL is up it points at the pie
    if (SDL_Gamepad* pPad = PortRadioDial::Open() || PortWeaponWheel::Open() ? NULL : port_ActivePad())
    {
        const float ax = static_cast<float>(SDL_GetGamepadAxis(pPad, SDL_GAMEPAD_AXIS_RIGHTX)) / 32767.0f;
        const float ay = static_cast<float>(SDL_GetGamepadAxis(pPad, SDL_GAMEPAD_AXIS_RIGHTY)) / 32767.0f;
        const float mx = fabsf(ax) > kPadDead ? ax : 0.0f;
        const float my = fabsf(ay) > kPadDead ? ay : 0.0f;
        if (mx != 0.0f || my != 0.0f)
        {
            sLookAgo = 0.0f; // reG2-3D (turn 859): the right stick is turning the view, the follow camera holds off
            const float frames = sWalkDt * 60.0f;
            if (sChasing)
            {
                OrbitCar(-mx * kPadYaw * 1.5f * frames);
            }
            else
            {
                sYaw -= mx * kPadYaw * frames * LookScale();
            }
            // reG2-3D: INVERT Y turns the pad's pitch round (not the mouse's, nor a finger's drag)
            sPitch -= (PortSettings::InvertY() ? -my : my) * kPadPitch * frames * LookScale();
        }
    }
    if (dx == 0.0f && dy == 0.0f)
    {
        while (sYaw > 6.28318530718f)
        {
            sYaw -= 6.28318530718f;
        }
        while (sYaw < 0.0f)
        {
            sYaw += 6.28318530718f;
        }
        sPitch = sPitch < kMinPitch ? kMinPitch : (sPitch > kMaxPitch ? kMaxPitch : sPitch);
        return;
    }
    sLookAgo = 0.0f; // reG2-3D (turn 859): the mouse is turning the view, the follow camera holds off
    if (sChasing)
    {
        // Orbiting around the car: the same sign as a free look, so dragging right swings the view to the right.
        OrbitCar(-dx * kMouseYaw);
    }
    else
    {
        // A positive yaw turns the view to the left in this handedness (see BuildCamera), so dragging the mouse to
        // the right lowers it.
        sYaw -= dx * kMouseYaw * LookScale();
    }
    sPitch -= dy * kMousePitch * LookScale();
    sPitch = sPitch < kMinPitch ? kMinPitch : (sPitch > kMaxPitch ? kMaxPitch : sPitch);
    while (sYaw > 6.28318530718f)
    {
        sYaw -= 6.28318530718f;
    }
    while (sYaw < 0.0f)
    {
        sYaw += 6.28318530718f;
    }
}



// ---- the pedestrian: its size and its colours come from the sprite the game would have drawn --------------

// The pixels a sprite actually covers, which is what the parts of a body are measured against: the sprite box has a
// margin of transparent pixels, and its height is not the pedestrian's.
struct SpriteBox
{
    int mX0, mY0, mX1, mY1;
};


bool SpriteBounds(const STexture* pTexture, SpriteBox* pBox);

// How the colour of a part of the body is picked out of its band.
enum SampleMode
{
    kDominant,  // the most frequent colour: clothing
    kWarmest,   // the warmest colour: skin, never a jacket or a dark outline
    kDarkest,   // the darkest readable colour: hair
    kBrightest, // the brightest colour: chrome, lamps
    kReddest,   // the most saturated red: tail lamps
    kRubber     // the most frequent neutral dark grey: tyres (turn 329)
};

bool SampleSpriteColour(const STexture* pTexture, const SpriteBox& box, const float rect[4], SampleMode mode,
                        float out[3]);

// A pedestrian's part read out of its sprite as a colour *family*: the art shades one shirt with three or four reds,
// so the colour a body has to wear is the lightest of the family that covers most of the part, not the single most
// frequent pixel (which is usually the shadow side). `rect` is a rectangle of the sprite's opaque box.
// A sprite's pixels as RGBA, for the stand-in pass: the alpha is kept, because a sprite's background is the hole the
// quad has to leave.
struct PedLook
{
    float mScale;
    float mColours[11][3];  // shirt, pants, skin, hair, shoes, sleeve, vest, gear, helmet, goggles, trim
    unsigned int mOutfit;  // PortModels3DDraw::PedOutfitBits: the garment layers the model wears
    const char* mHair;     // the haircuts and the beards of the look (PortPedLooks::Look), null for any
    const char* mBeard;
    const char* mFace;
    int mWomen;            // PortPedLooks::WomenIn
    bool mValid;
};

// Every body on screen keeps its own size and colours, so the cache is per type and palette rather than one slot.
// It is a map, not a fixed 32-slot table: the city's gang, service and civilian remaps plus the three bodies soon
// overflowed the table, and every variant past the limit then rescanned the sprite's pixels 7 times per frame and
// re-logged its look on every body of that kind on screen.
std::unordered_map<int, PedLook> sPedLooks;
// The colours a car, a phone booth or a traffic light takes from its sprite, by the game's texture (one per sprite and
// remap, kept for the whole level): reading them walks over every pixel, several times.
struct SpriteLook
{
    float mColours[9][3] = {};
};
std::unordered_map<const STexture*, SpriteLook> sSpriteLooks;

// The colours `read` finds in the sprite: read once per level.
const SpriteLook& LookOf(const STexture* pTexture, void (*read)(const STexture*, float (*)[3]))
{
    const auto [it, fresh] = sSpriteLooks.try_emplace(pTexture);
    if (fresh || !pTexture)
    {
        read(pTexture, it->second.mColours);
    }
    return it->second;
}

// The colour of one sprite pixel, expanded through the palette the renderer would upload it with.
unsigned int SpritePixel(const STexture* pTexture, int x, int y)
{
    const int width = pTexture->field_E_width;
    const int height = pTexture->field_10_height;
    if (!pTexture->field_14_original_pixel_data_ptr || !pTexture->field_18_pPaltData || x < 0 || y < 0 || x >= width ||
        y >= height)
    {
        return 0;
    }
    const PalEntry* pPalette = reinterpret_cast<const PalEntry*>(pTexture->field_18_pPaltData);
    const u8 index = pTexture->field_14_original_pixel_data_ptr[static_cast<size_t>(y) * 256 + x];
    unsigned int colour = pPalette->mRgba[0][index];
    if ((colour >> 24) < 0x80)
    {
        return 0;  // transparent: the sprite's own silhouette
    }
    return colour | 0xFF000000u;
}

// ---- the sprite extractor: every sprite the game holds, packed into one atlas per type ----------------
//
// REG2_3D_DUMPATLAS=<folder> writes, once at start, one atlas per sprite type: a page with every sprite the game's
// cache can hand out, plus a JSON manifest of the rectangles. The pages are the same art the top-down view draws, so
// a model textured from them matches the sprite it stands in for.
struct SpriteRect
{
    char mName[64];
    int mX, mY, mW, mH;
};

// The remap variants of a sprite type live in the type's own set: cars in the car one, peds in the ped one.
const RemapTextureSet* RemapSetFor(int spriteType)
{
    switch (spriteType)
    {
        case 2:
            return &gTextureCache_15D8->mCarRemapTextures;
        case 3:
            return &gTextureCache_15D8->mPedRemapTextures;
        case 4:
        case 8:
            return &gTextureCache_15D8->mCodeObjRemapTextures;
        case 5:
            return &gTextureCache_15D8->mMapObjRemapTextures;
        case 6:
            return &gTextureCache_15D8->mUserRemapTextures;
        case 7:
            return &gTextureCache_15D8->mFontRemapTextures;
        default:
            return NULL;
    }
}

// Puts one sprite on the page, growing it as needed, unless the same texture with the same palette is already there:
// a remap swaps the palette under a texture, and both together are what a model wants to copy.
void PlaceSprite(std::vector<unsigned int>* pPage, int* pPageHeight, int* pPenX, int* pPenY, int* pRowHeight,
                 const STexture* pTexture, std::vector<SpriteRect>& rects,
                 std::vector<std::pair<const void*, const void*> >& seen, const char* pPrefix, int typeIndex,
                 int truePalette, int remap)
{
    for (size_t k = 0; k < seen.size(); k++)
    {
        if (seen[k].first == pTexture && seen[k].second == pTexture->field_18_pPaltData)
        {
            return;
        }
    }
    seen.emplace_back(pTexture, pTexture->field_18_pPaltData);
    const int kPageWidth = 1024;
    const int kPadding = 2;
    const int w = pTexture->field_E_width;
    const int h = pTexture->field_10_height;
    if (w <= 0 || h <= 0 || w > kPageWidth)
    {
        return;
    }
    if (*pPenX + w > kPageWidth)
    {
        *pPenX = 0;
        *pPenY += *pRowHeight + kPadding;
        *pRowHeight = 0;
    }
    const int needed = *pPenY + h;
    if (needed > *pPageHeight)
    {
        std::vector<unsigned int> bigger(static_cast<size_t>(kPageWidth) * static_cast<size_t>(needed), 0u);
        memcpy(&bigger[0], &(*pPage)[0], pPage->size() * sizeof(unsigned int));
        pPage->swap(bigger);
        *pPageHeight = needed;
    }
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            (*pPage)[static_cast<size_t>(*pPenY + y) * kPageWidth + *pPenX + x] = SpritePixel(pTexture, x, y);
        }
    }
    SpriteRect rect;
    snprintf(rect.mName, sizeof(rect.mName), "%s_%03d_p%d_r%d", pPrefix, typeIndex, truePalette, remap);
    rect.mX = *pPenX;
    rect.mY = *pPenY;
    rect.mW = w;
    rect.mH = h;
    rects.push_back(rect);
    *pPenX += w + kPadding;
    *pRowHeight = h > *pRowHeight ? h : *pRowHeight;
}

// Puts a paletted sprite the dump built itself (a body with its door frames patched in) on the page: the same
// palette expansion SpritePixel does, so the tool reads the art exactly as the sprite cache would give it.
void PlacePaletted(std::vector<unsigned int>* pPage, int* pPageHeight, int* pPenX, int* pPenY, int* pRowHeight,
                   const unsigned char* pPixels, const STexture* pBase, int w, int h, std::vector<SpriteRect>& rects,
                   const char* pName)
{
    const int kPageWidth = 1024;
    const int kPadding = 2;
    if (w <= 0 || h <= 0 || w > kPageWidth)
    {
        return;
    }
    if (*pPenX + w > kPageWidth)
    {
        *pPenX = 0;
        *pPenY += *pRowHeight + kPadding;
        *pRowHeight = 0;
    }
    const int needed = *pPenY + h;
    if (needed > *pPageHeight)
    {
        std::vector<unsigned int> bigger(static_cast<size_t>(kPageWidth) * static_cast<size_t>(needed), 0u);
        memcpy(&bigger[0], &(*pPage)[0], pPage->size() * sizeof(unsigned int));
        pPage->swap(bigger);
        *pPageHeight = needed;
    }
    const PalEntry* pPalette = reinterpret_cast<const PalEntry*>(pBase->field_18_pPaltData);
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const u8 index = pPixels[static_cast<size_t>(y) * 256 + x];
            unsigned int colour = pPalette->mRgba[0][index];
            if ((colour >> 24) < 0x80)
            {
                colour = 0;
            }
            else
            {
                colour |= 0xFF000000u;
            }
            (*pPage)[static_cast<size_t>(*pPenY + y) * kPageWidth + *pPenX + x] = colour;
        }
    }
    SpriteRect rect;
    snprintf(rect.mName, sizeof(rect.mName), "%s", pName);
    rect.mX = *pPenX;
    rect.mY = *pPenY;
    rect.mW = w;
    rect.mH = h;
    rects.push_back(rect);
    *pPenX += w + kPadding;
    *pRowHeight = h > *pRowHeight ? h : *pRowHeight;
}

void DumpAtlases(const char* pFolder)
{
    if (!gTextureCache_15D8 || !pFolder || !pFolder[0])
    {
        return;
    }
    static const struct
    {
        int mType;
        const char* pName;
    } kTypes[] = {
        // sprite_types_enum: 1 object, 2 car, 3 ped, 4 code_obj1, 5 map_obj, 6 user, 7 font, 8 code_obj2.
        {1, "object"}, {2, "car"}, {3, "ped"}, {4, "code_obj1"},
        {5, "map_obj"}, {6, "user"}, {7, "font"}, {8, "code_obj2"},
    };
    const int kPageWidth = 1024;
    const int kPadding = 2;
    std::vector<unsigned int> page;
    std::vector<SpriteRect> rects;
    std::vector<std::pair<const void*, const void*> > seen;
    int written = 0;

    for (size_t t = 0; t < sizeof(kTypes) / sizeof(kTypes[0]); t++)
    {
        page.assign(static_cast<size_t>(kPageWidth) * 64, 0u);
        rects.clear();
        seen.clear();
        int pageHeight = 64;
        int penX = 0;
        int penY = 0;
        int rowHeight = 0;
        // Palette and remap both make variants: the remap is what gives a pedestrian his clothes and a car its
        // paint, so a model that wants the same look as the sprite has to know which one it is. The remaps live in
        // the type's own RemapTextureSet, indexed by the sprite's position within the type and by the variant.
        {
            const RemapTextureSet* pSet = RemapSetFor(kTypes[t].mType);
            // The type's own sprite count (a remap set is allocated with it); 512 was the old cap, which left the
            // code objects past it (traffic lights — 548+ — among them) out of the base-palette page.
            const int baseCount =
                (pSet && pSet->mRemapsPerSprite && pSet->mTextureCount) ? pSet->mTextureCount / pSet->mRemapsPerSprite : 512;
            for (int index = 0; index < (baseCount > 512 ? baseCount : 512); index++)
            {
                const STexture* pTexture = gTextureCache_15D8->GetSpriteTexture(
                    kTypes[t].mType, static_cast<u16>(index), palette_types_enum::sprites_2, 0);
                if (!pTexture || !pTexture->field_14_original_pixel_data_ptr || !pTexture->field_18_pPaltData)
                {
                    continue;
                }
                PlaceSprite(&page, &pageHeight, &penX, &penY, &rowHeight, pTexture,
                            rects, seen, kTypes[t].pName, index, 2, 0);
            }
            if (pSet && pSet->mpTextures && pSet->mRemapsPerSprite && pSet->mTextureCount)
            {
                const int spriteCount = pSet->mTextureCount / pSet->mRemapsPerSprite;
                for (int index = 0; index < spriteCount; index++)
                {
                    for (int remap = 0; remap < pSet->mRemapsPerSprite; remap++)
                    {
                        const STexture* pTexture = pSet->GetRemappedTexture(static_cast<s16>(index),
                                                                            static_cast<s16>(remap));
                        if (!pTexture || !pTexture->field_14_original_pixel_data_ptr || !pTexture->field_18_pPaltData)
                        {
                            continue;
                        }
                        // The true palette is what the game asked for when it built this variant: record it, so the
                        // tools can tell two remaps apart without comparing pixels.
                        const int truePalette = gGtx_0x106C
                                                    ? static_cast<int>(gGtx_0x106C->GetTruePalette(
                                                          pSet->mPalType, static_cast<s16>(remap)))
                                                    : -1;
                        PlaceSprite(&page, &pageHeight, &penX, &penY, &rowHeight, pTexture, rects, seen,
                                    kTypes[t].pName, index, truePalette, remap);
                    }
                }
            }
        }
        if (rects.empty())
        {
            continue;
        }
        char path[1024];
        snprintf(path, sizeof(path), "%s/atlas_%s.rgba", pFolder, kTypes[t].pName);
        if (FILE* pFile = fopen(path, "wb"))
        {
            // "RGBA" little endian, then the page size: the header the atlas tools read.
            const unsigned int header[3] = {0x41424752u, static_cast<unsigned int>(kPageWidth),
                                            static_cast<unsigned int>(pageHeight)};
            fwrite(header, sizeof(unsigned int), 3, pFile);
            fwrite(&page[0], sizeof(unsigned int), static_cast<size_t>(kPageWidth) * pageHeight, pFile);
            fclose(pFile);
        }
        snprintf(path, sizeof(path), "%s/atlas_%s.json", pFolder, kTypes[t].pName);
        if (FILE* pFile = fopen(path, "wb"))
        {
            fprintf(pFile, "{\"page\":\"atlas_%s.rgba\",\"width\":%d,\"height\":%d,\"sprites\":[\n",
                    kTypes[t].pName, kPageWidth, pageHeight);
            for (size_t r = 0; r < rects.size(); r++)
            {
                fprintf(pFile,
                        "  {\"name\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}%s\n", rects[r].mName,
                        rects[r].mX, rects[r].mY, rects[r].mW, rects[r].mH, r + 1 == rects.size() ? "" : ",");
            }
            fprintf(pFile, "]}\n");
            fclose(pFile);
        }
        written++;
    }
    // Car damage: the game builds a mask per damage pattern and swaps the sprite for it, so these are textures of
    // their own rather than entries of the car page.
    {
        page.assign(static_cast<size_t>(kPageWidth) * 64, 0u);
        rects.clear();
        int pageHeight = 64;
        int penX = 0;
        int penY = 0;
        int rowHeight = 0;
        for (int index = 0; index < 512; index++)
        {
            const STexture* pTexture = gTextureCache_15D8->GetCarDamageTexture(static_cast<u16>(index));
            if (!pTexture || !pTexture->field_14_original_pixel_data_ptr || !pTexture->field_18_pPaltData)
            {
                continue;
            }
            const int w = pTexture->field_E_width;
            const int h = pTexture->field_10_height;
            if (w <= 0 || h <= 0 || w > kPageWidth)
            {
                continue;
            }
            if (penX + w > kPageWidth)
            {
                penX = 0;
                penY += rowHeight + kPadding;
                rowHeight = 0;
            }
            const int needed = penY + h;
            if (needed > pageHeight)
            {
                std::vector<unsigned int> bigger(static_cast<size_t>(kPageWidth) * static_cast<size_t>(needed), 0u);
                memcpy(&bigger[0], &page[0], page.size() * sizeof(unsigned int));
                page.swap(bigger);
                pageHeight = needed;
            }
            for (int y = 0; y < h; y++)
            {
                for (int x = 0; x < w; x++)
                {
                    page[static_cast<size_t>(penY + y) * kPageWidth + penX + x] = SpritePixel(pTexture, x, y);
                }
            }
            SpriteRect rect;
            snprintf(rect.mName, sizeof(rect.mName), "damage_%03d", index);
            rect.mX = penX;
            rect.mY = penY;
            rect.mW = w;
            rect.mH = h;
            rects.push_back(rect);
            penX += w + kPadding;
            rowHeight = h > rowHeight ? h : rowHeight;
        }
        if (!rects.empty())
        {
            char path[1024];
            snprintf(path, sizeof(path), "%s/atlas_damage.rgba", pFolder);
            if (FILE* pFile = fopen(path, "wb"))
            {
                const unsigned int header[3] = {0x41424752u, static_cast<unsigned int>(kPageWidth),
                                                static_cast<unsigned int>(pageHeight)};
                fwrite(header, sizeof(unsigned int), 3, pFile);
                fwrite(&page[0], sizeof(unsigned int), static_cast<size_t>(kPageWidth) * pageHeight, pFile);
                fclose(pFile);
            }
            snprintf(path, sizeof(path), "%s/atlas_damage.json", pFolder);
            if (FILE* pFile = fopen(path, "wb"))
            {
                fprintf(pFile, "{\"page\":\"atlas_damage.rgba\",\"width\":%d,\"height\":%d,\"sprites\":[\n",
                        kPageWidth, pageHeight);
                for (size_t r = 0; r < rects.size(); r++)
                {
                    fprintf(pFile,
                            "  {\"name\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}%s\n", rects[r].mName,
                            rects[r].mX, rects[r].mY, rects[r].mW, rects[r].mH, r + 1 == rects.size() ? "" : ",");
                }
                fprintf(pFile, "]}\n");
                fclose(pFile);
            }
            written++;
        }
    }
    // Car doors: the game opens one as a delta patch over the body sprite — Car_Door::AnimateOpening sets a bit per
    // frame in the sprite's mask and DamageAreaFlags::ApplyDamageDeltas applies sprite_delta::ApplyToPixels (or
    // ApplyMirroredToPixels for the doors on the other side, which reuse the same art). That patched picture is the
    // only art that says where a door is, how long it is and where its hinge sits, so it is dumped as a run of its
    // own: open_<model>_d<door>_f<frame>, frame 1..4 = the game's own opening frames, frame 0 = the closed body that
    // atlas_car already carries.
    {
        page.assign(static_cast<size_t>(kPageWidth) * 64, 0u);
        rects.clear();
        int pageHeight = 64;
        int penX = 0;
        int penY = 0;
        int rowHeight = 0;
        static const int kFirstDelta[4] = {7, 24, 11, 28}; // Car_10.cpp: kDoorFirstDeltaIdx_61A808
        for (int model = 0; model < 256; model++)
        {
            const car_info* pInfo = gGtx_0x106C ? gGtx_0x106C->get_car_info_5AA3B0(static_cast<u8>(model)) : NULL;
            if (!pInfo)
            {
                continue;
            }
            const STexture* pBase = gTextureCache_15D8->GetSpriteTexture(sprite_types_enum::car_2, pInfo->sprite,
                                                                         palette_types_enum::sprites_2, 0);
            if (!pBase || !pBase->field_14_original_pixel_data_ptr || !pBase->field_18_pPaltData)
            {
                continue;
            }
            const int w = pBase->field_E_width;
            const int h = pBase->field_10_height;
            if (w <= 0 || h <= 0 || w > kPageWidth || h > 255)
            {
                continue;
            }
            const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::car_2, pInfo->sprite);
            // num_doors sits after the variable-length remap[] list (the style loader reads it at num_remaps + 0xE).
            // pInfo->num_doors is that offset only when num_remaps == 1; on the other cars it read a remap byte as the
            // door count (12 of 83 cars got too few or too many door frame sets, turn 807).
            const int doorCount = *(reinterpret_cast<const u8*>(pInfo) + pInfo->num_remaps + 0xE);
            for (int door = 0; door < doorCount && door < 4; door++)
            {
                for (int frame = 1; frame <= 4; frame++)
                {
                    const u8 deltaIdx = static_cast<u8>(kFirstDelta[door] + frame - 1);
                    const bool mirrored = deltaIdx >= 22;
                    sprite_delta* pDelta =
                        gGtx_0x106C->get_delta(trueIdx, static_cast<u8>(mirrored ? deltaIdx - 17 : deltaIdx));
                    if (!pDelta)
                    {
                        continue;
                    }
                    std::vector<unsigned char> pixels(static_cast<size_t>(256) * static_cast<size_t>(h), 0);
                    for (int y = 0; y < h; y++)
                    {
                        memcpy(&pixels[static_cast<size_t>(y) * 256],
                               pBase->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256, 256);
                    }
                    if (mirrored)
                    {
                        pDelta->ApplyMirroredToPixels(&pixels[0], static_cast<u32>(w));
                    }
                    else
                    {
                        pDelta->ApplyToPixels(&pixels[0]);
                    }
                    char name[64];
                    snprintf(name, sizeof(name), "open_%03d_d%d_f%d", model, door, frame);
                    PlacePaletted(&page, &pageHeight, &penX, &penY, &rowHeight, &pixels[0], pBase, w, h, rects, name);
                }
            }
        }
        if (!rects.empty())
        {
            char path[1024];
            snprintf(path, sizeof(path), "%s/atlas_car_open.rgba", pFolder);
            if (FILE* pFile = fopen(path, "wb"))
            {
                const unsigned int header[3] = {0x41424752u, static_cast<unsigned int>(kPageWidth),
                                                static_cast<unsigned int>(pageHeight)};
                fwrite(header, sizeof(unsigned int), 3, pFile);
                fwrite(&page[0], sizeof(unsigned int), static_cast<size_t>(kPageWidth) * pageHeight, pFile);
                fclose(pFile);
            }
            snprintf(path, sizeof(path), "%s/atlas_car_open.json", pFolder);
            if (FILE* pFile = fopen(path, "wb"))
            {
                fprintf(pFile, "{\"page\":\"atlas_car_open.rgba\",\"width\":%d,\"height\":%d,\"sprites\":[\n",
                        kPageWidth, pageHeight);
                for (size_t r = 0; r < rects.size(); r++)
                {
                    fprintf(pFile,
                            "  {\"name\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}%s\n", rects[r].mName,
                            rects[r].mX, rects[r].mY, rects[r].mW, rects[r].mH,
                            r + 1 == rects.size() ? "" : ",");
                }
                fprintf(pFile, "]}\n");
                fclose(pFile);
            }
            written++;
            LogLine("[render3d] car door frames: %d entries (atlas_car_open)\n", (int)rects.size());
        }
    }
    // Car sprite delta slots: every 2D animation the game can patch over a car sprite (CarDeltaBitsEnum: slots 0..4
    // damage, 5 back-right brake light, 6 front-right headlight, 7..10 front-right door frames, 11..14 rear-right
    // door frames; mask bits 22..31 apply slot bit-17 mirrored — the left brake/headlight and the two left door
    // frame sets). Each slot's byte length is the art it holds, 0 = no art, so this is the complete inventory of
    // what a car's sprite can animate.
    {
        char path[1024];
        snprintf(path, sizeof(path), "%s/atlas_car_deltas.json", pFolder);
        if (FILE* pFile = fopen(path, "wb"))
        {
            fprintf(pFile, "{\"deltas\":[\n");
            bool first = true;
            delta_container* pDel = gGtx_0x106C ? gGtx_0x106C->mDel : NULL;
            for (int model = 0; model < 256 && pDel; model++)
            {
                const car_info* pInfo = gGtx_0x106C->get_car_info_5AA3B0(static_cast<u8>(model));
                if (!pInfo)
                {
                    continue;
                }
                const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::car_2, pInfo->sprite);
                if (trueIdx >= pDel->mCount || !pDel->mEntries[trueIdx])
                {
                    continue;
                }
                const sprite_deltas* pEntry = pDel->mEntries[trueIdx];
                fprintf(pFile, "%s {\"model\": %d, \"sprite\": %d, \"true\": %d, \"count\": %d, \"len\": [",
                        first ? "" : ",\n", model, static_cast<int>(pInfo->sprite), static_cast<int>(trueIdx),
                        static_cast<int>(pEntry->mCount));
                for (int d = 0; d < pEntry->mCount; d++)
                {
                    fprintf(pFile, "%s%d", d ? ", " : "", static_cast<int>(pEntry->mDeltas[d].mLen));
                }
                fprintf(pFile, "]}");
                first = false;
            }
            fprintf(pFile, "\n]}\n");
            fclose(pFile);
            LogLine("[render3d] car delta slots: %s\n", path);
        }
    }
    LogLine("[render3d] atlases: %d pages written to %s\n", written, pFolder);
}

// ---- the game's own damaged / door-open sprite art for the top-down card (turn 633) ---------------------------
// In the classic 2D frame Sprite::Draw chooses a car's texture through the game's damage mask: GetOrBuildDamageMask
// copies the sprite and applies the delta bits of mDamagedAreas — the damage deltas and the door-opening animation
// frames (Car_Door::Service sets the door bits there) — and the mask cache's STexture is the picture the quad draws;
// at dusk/night the light deltas are drawn as a second, unlit colour-keyed quad. The top-down 3D view intercepts
// Sprite::Draw (HideSprite) and its card sampled the base sprite texture only, so a car never showed damage or
// opened its doors. The mask cache reuses its 48 slots for other cars, so its STexture cannot be the cache key of
// its own: these derived keys hold a snapshot of the patched pixels under their content (sprite index, delta bits,
// palette, lights layer). CarCardTextures below runs the original Sprite::Draw selection.
struct DerivedSprite
{
    u16 mSpriteIdx;
    u16 mPalette;
    const void* mPalettePtr;
    u32 mDeltas;
    bool mLights;
    int mWidth;
    int mHeight;
    std::vector<unsigned int> mPixels;
};
std::deque<DerivedSprite> sDerivedSprites;

const DerivedSprite* FindDerivedSprite(const void* pKey)
{
    for (size_t i = 0; i < sDerivedSprites.size(); i++)
    {
        if (&sDerivedSprites[i] == pKey)
        {
            return &sDerivedSprites[i];
        }
    }
    return nullptr;
}

const void* DerivedSpriteKey(const STexture* pTexture, u16 spriteIdx, u32 deltas, u16 palette, bool lights)
{
    if (!pTexture || !pTexture->field_14_original_pixel_data_ptr || !pTexture->field_18_pPaltData)
    {
        return nullptr;
    }
    const int width = pTexture->field_E_width;
    const int height = pTexture->field_10_height;
    if (width <= 0 || height <= 0)
    {
        return nullptr;
    }
    for (size_t i = 0; i < sDerivedSprites.size(); i++)
    {
        const DerivedSprite& d = sDerivedSprites[i];
        if (d.mSpriteIdx == spriteIdx && d.mPalette == palette && d.mPalettePtr == pTexture->field_18_pPaltData &&
            d.mDeltas == deltas && d.mLights == lights && d.mWidth == width && d.mHeight == height)
        {
            return &d;
        }
    }
    DerivedSprite d;
    d.mSpriteIdx = spriteIdx;
    d.mPalette = palette;
    d.mPalettePtr = pTexture->field_18_pPaltData;
    d.mDeltas = deltas;
    d.mLights = lights;
    d.mWidth = width;
    d.mHeight = height;
    d.mPixels.resize(static_cast<size_t>(width) * static_cast<size_t>(height));
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            d.mPixels[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)] =
                SpritePixel(pTexture, x, y);
        }
    }
    sDerivedSprites.push_back(d);
    return &sDerivedSprites.back();
}

// A car's sprite card textures, chosen exactly as Sprite::Draw does (the original damage / door-delta logic):
// *ppBody is the key of the patched sprite (the base texture when the car has no deltas) and *ppLights the key of
// the lights-only overlay drawn unlit over the car at dusk/night, or null. Returns true when *ppBody changed.
bool CarCardTextures(Sprite* pSprite, const STexture* pBase, const void** ppBody, const void** ppLights)
{
    *ppBody = pBase;
    *ppLights = nullptr;
    Car* pCar = pSprite ? pSprite->AsCar() : nullptr;
    if (!pCar || !pBase || !gGtx_0x106C || !gTextureCache_15D8)
    {
        return false;
    }
    u16 spriteIdx = gGtx_0x106C->GetSpriteTrueIndex(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx);
    const sprite_index* pSpriteIndex = gGtx_0x106C->get_sprite_index(spriteIdx);
    if (!pSpriteIndex)
    {
        return false;
    }
    const u16 palette = static_cast<u16>(pSprite->GetTruePalette());
    const u32 carFlags = pCar->mDamagedAreas.GetRaw();
    const bool lit = PortDayNight::Lit();
    if (lit)
    {
        if (pCar->HasBottomLeftRoofLight())
        {
            pCar->mDamagedAreas.SetGlobal0();
        }
        else if (pCar->IsFbiCar())
        {
            pCar->mDamagedAreas.SetGlobal1();
        }
        else
        {
            pCar->mDamagedAreas.SetGlobal2();
        }
        pCar->mDamagedAreas.ClearGlobalFlags();
    }
    const u32 bodyDeltas = pCar->mDamagedAreas.m_var;
    u8 bRet = 0;
    const s16 bodyMask = pCar->mDamagedAreas.GetOrBuildDamageMask(spriteIdx, bRet, palette, false);
    if (bodyMask >= 0)
    {
        if (bRet)
        {
            gTextureCache_15D8->SetCarDamageTextureSizeAndPalette(static_cast<u16>(bodyMask), pSpriteIndex->mWidth,
                                                                 pSpriteIndex->mHeight, palette);
        }
        const STexture* pDamage = gTextureCache_15D8->GetCarDamageTexture(static_cast<u16>(bodyMask));
        const void* pKey = DerivedSpriteKey(pDamage, spriteIdx, bodyDeltas, palette, false);
        if (pKey)
        {
            *ppBody = pKey;
        }
    }
    pCar->mDamagedAreas.m_var = carFlags;
    if (lit)
    {
        pCar->mDamagedAreas.MaskWithGlobalFlags();
        const u32 lightDeltas = pCar->mDamagedAreas.m_var;
        if (lightDeltas)
        {
            u8 bRetLights = 0;
            const s16 lightMask = pCar->mDamagedAreas.GetOrBuildDamageMask(spriteIdx, bRetLights, palette, true);
            if (lightMask >= 0)
            {
                if (bRetLights)
                {
                    gTextureCache_15D8->SetCarDamageTextureSizeAndPalette(static_cast<u16>(lightMask),
                                                                         pSpriteIndex->mWidth,
                                                                         pSpriteIndex->mHeight, palette);
                }
                const STexture* pLights = gTextureCache_15D8->GetCarDamageTexture(static_cast<u16>(lightMask));
                const void* pKey = DerivedSpriteKey(pLights, spriteIdx, lightDeltas, palette, true);
                if (pKey)
                {
                    *ppLights = pKey;
                }
            }
        }
        pCar->mDamagedAreas.m_var = carFlags;
    }
    return *ppBody != pBase || *ppLights != nullptr;
}

bool LoadSpritePixels(const void* pKey, PortModels3DDraw::SpriteSource* pOut)
{
    if (const DerivedSprite* pDerived = FindDerivedSprite(pKey))
    {
        pOut->mPixels = &pDerived->mPixels[0];
        pOut->mWidth = pDerived->mWidth;
        pOut->mHeight = pDerived->mHeight;
        return true;
    }
    const STexture* pTexture = static_cast<const STexture*>(pKey);
    if (!pTexture || !pTexture->field_14_original_pixel_data_ptr || !pTexture->field_18_pPaltData)
    {
        return false;
    }
    const int width = pTexture->field_E_width;
    const int height = pTexture->field_10_height;
    if (width <= 0 || height <= 0 || width > 256 || height > 256)
    {
        return false;
    }
    static std::vector<unsigned int> sPixels;
    sPixels.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            sPixels[static_cast<size_t>(y) * static_cast<size_t>(width) + x] = SpritePixel(pTexture, x, y);
        }
    }
    pOut->mPixels = &sPixels[0];
    pOut->mWidth = width;
    pOut->mHeight = height;
    return true;
}

bool SpriteBounds(const STexture* pTexture, SpriteBox* pBox)
{
    pBox->mX0 = pTexture->field_E_width;
    pBox->mY0 = pTexture->field_10_height;
    pBox->mX1 = -1;
    pBox->mY1 = -1;
    for (int y = 0; y < pTexture->field_10_height; y++)
    {
        for (int x = 0; x < pTexture->field_E_width; x++)
        {
            if (!SpritePixel(pTexture, x, y))
            {
                continue;
            }
            if (x < pBox->mX0)
            {
                pBox->mX0 = x;
            }
            if (y < pBox->mY0)
            {
                pBox->mY0 = y;
            }
            if (x > pBox->mX1)
            {
                pBox->mX1 = x;
            }
            if (y > pBox->mY1)
            {
                pBox->mY1 = y;
            }
        }
    }
    return pBox->mX1 >= pBox->mX0 && pBox->mY1 >= pBox->mY0;
}

float Luminance(unsigned int colour)
{
    return 0.299f * ((colour & 0xFF) / 255.0f) + 0.587f * (((colour >> 8) & 0xFF) / 255.0f) +
           0.114f * (((colour >> 16) & 0xFF) / 255.0f);
}

bool SampleSpriteColour(const STexture* pTexture, const SpriteBox& box, const float rect[4], SampleMode mode,
                        float out[3])
{
    const float width = static_cast<float>(box.mX1 - box.mX0);
    const float height = static_cast<float>(box.mY1 - box.mY0);
    const int x0 = box.mX0 + static_cast<int>(rect[0] * width);
    const int x1 = box.mX0 + static_cast<int>(rect[2] * width + 0.5f);
    const int y0 = box.mY0 + static_cast<int>(rect[1] * height);
    const int y1 = box.mY0 + static_cast<int>(rect[3] * height + 0.5f);
    unsigned int counts[64];
    unsigned int colours[64];
    int n = 0;
    for (int y = y0; y <= y1; y++)
    {
        for (int x = x0; x <= x1; x++)
        {
            const unsigned int colour = SpritePixel(pTexture, x, y);
            if (!colour)
            {
                continue;
            }
            int slot = -1;
            for (int i = 0; i < n; i++)
            {
                if (colours[i] == colour)
                {
                    slot = i;
                    break;
                }
            }
            if (slot < 0 && n < 64)
            {
                slot = n++;
                colours[slot] = colour;
                counts[slot] = 0;
            }
            if (slot >= 0)
            {
                counts[slot]++;
            }
        }
    }
    if (n == 0)
    {
        return false;
    }
    // A pedestrian is a dozen pixels tall, so a band holds a handful of palette entries rather than a gradient and
    // the most frequent one is the part's colour; the two other modes exist because the sprite's own outlines, its
    // hair and its skin share a band.
    int best = 0;
    float bestScore = -1e9f;
    for (int i = 0; i < n; i++)
    {
        const float lum = Luminance(colours[i]);
        const float r = (colours[i] & 0xFF) / 255.0f;
        const float b = ((colours[i] >> 16) & 0xFF) / 255.0f;
        float score = static_cast<float>(counts[i]);
        switch (mode)
        {
        case kWarmest:
            // Skin is the warm, bright part of the band: a dark jacket and a teal shirt both score below it.
            score = (r - b) * 2.0f + lum * 0.5f + static_cast<float>(counts[i]) * 0.05f;
            break;
        case kDarkest:
            // Hair is the darkest colour that is still a colour, not the near black of the outline.
            score = lum >= 0.04f ? -lum : -1e6f;
            break;
        case kBrightest:
            score = lum + static_cast<float>(counts[i]) * 0.02f;
            break;
        case kReddest:
            // A tail lamp is the reddest pixel of the rear band: the brighter reds beat the grey bumper and the
            // dark outline even when they are only a handful of pixels.
            score = (r - b) * 2.0f + (r - ((colours[i] >> 8) & 0xFF) / 255.0f) * 1.0f + lum * 0.15f;
            break;
        case kRubber:
        {
            // The tyre the art draws: its wheel blobs are a neutral dark grey (luminance about 0.17, rgb about
            // 46, 40, 44), lighter than the near-black outline (kDarkest, about 0.06) the model used to paint the
            // whole tyre with (turn 329). A neutral colour nearest that luminance and frequent wins — the most
            // frequent neutral grey of a car sprite is its windscreen blue-grey (0.27), which read as pale rubber.
            const float g = static_cast<float>((colours[i] >> 8) & 0xFF) / 255.0f;
            const float hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
            const float lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
            const float sat = hi > 0.02f ? (hi - lo) / hi : 0.0f;
            const float off = lum > 0.17f ? lum - 0.17f : 0.17f - lum;
            score = (sat < 0.30f && lum >= 0.10f && lum <= 0.30f)
                        ? static_cast<float>(counts[i]) / (1.0f + off * 50.0f)
                        : (lum >= 0.04f ? -lum : -1e6f);
            break;
        }
        case kDominant:
        default:
            // The outline is a dark rim around everything and never decides a material while anything readable is in
            // the band.
            score = lum >= 0.16f ? static_cast<float>(counts[i]) : -static_cast<float>(counts[i]) * 0.1f;
            break;
        }
        if (score > bestScore)
        {
            bestScore = score;
            best = i;
        }
    }
    if (bestScore < -1e5f)
    {
        return false; // nothing in the band met the mode's test (kRubber on a sprite with no grey dark)
    }
    // The palette words go to GL as they are: little endian bytes are R, G, B, A, so the word's low byte is red.
    const unsigned int colour = colours[best];
    out[0] = (colour & 0xFF) / 255.0f;
    out[1] = ((colour >> 8) & 0xFF) / 255.0f;
    out[2] = ((colour >> 16) & 0xFF) / 255.0f;
    return true;
}

// A vehicle's colours, all read from the car sprite the game would have drawn — the sprite the game recoloured with
// this car's own remap, so a red car stays red and two cars of the same model can differ. Slots 0..3 are the paint
// of the body, the dark parts, the bright ones and the tail lamps; turn 329 added 4 (the tyre rubber) and 5 (a
// neutral steel rim derived from the bright part); turn 384 added 6 (the headlamp lens) and 7 (the bumper bars);
// turn 385 added 8 (the windows: the sprite's glass class colour, so a canopy remapped violet is violet instead of
// the trim's near-black). Every slot but the rim is sampled by the pixel analyzer's material model from the pixels
// of that part's own material (CarPartSamples). Turn 345 makes slot 4 rubber-black: the art's wheel grey is sampled
// for its tint only and scaled down to a near-black luminance (kRubberBlack).
void ReadCarLook(const STexture* pTexture, float colours[9][3])
{
    for (int i = 0; i < 9; i++)
    {
        colours[i][0] = colours[i][1] = colours[i][2] = 0.7f;
    }
    colours[3][0] = 0.75f;
    colours[3][1] = 0.10f;
    colours[3][2] = 0.08f;
    colours[4][0] = 0.050f;
    colours[4][1] = 0.050f;
    colours[4][2] = 0.053f;
    colours[5][0] = 0.70f;
    colours[5][1] = 0.72f;
    colours[5][2] = 0.76f;
    colours[6][0] = 0.82f;
    colours[6][1] = 0.80f;
    colours[6][2] = 0.72f;
    colours[7][0] = 0.30f;
    colours[7][1] = 0.30f;
    colours[7][2] = 0.32f;
    colours[8][0] = 0.045f;
    colours[8][1] = 0.058f;
    colours[8][2] = 0.075f;
    SpriteBox box;
    if (!pTexture || !SpriteBounds(pTexture, &box))
    {
        return;
    }
    static const float kBody[4] = {0.20f, 0.28f, 0.80f, 0.72f};
    static const float kAll[4] = {0.05f, 0.05f, 0.95f, 0.95f};
    // The art's first rows are the car's rear (the quad's uv 0 is the rear-left corner): the rear band of the sprite
    // is the top of the image, not the bottom (turn 384 — it sat at 0.70..0.98, the front).
    static const float kRear[4] = {0.08f, 0.02f, 0.92f, 0.30f};
    // Turn 384: the pixel analyzer's material model samples every part's colour from the pixels it recognised as that
    // part's own material — the paint from the paint class (weighted median), the chrome from the chrome class, the
    // lamps from the lens class at each end, the trim and the bumper bars from the neutral trim. Where the sprite has
    // no pixel of a material the old global samples stand in: the darkest readable colour, the brightest, the
    // reddest of the rear band, the neutral wheel grey.
    float parts[9][3];
    bool have[9] = {};
    const bool analysed = PortModels3DDraw::CarPartSamples(pTexture, parts, have);
    if (analysed && have[0])
    {
        for (int c = 0; c < 3; c++)
        {
            colours[0][c] = parts[0][c];
        }
    }
    else if (!PortModels3DDraw::CarPaintSample(pTexture, colours[0]))
    {
        SampleSpriteColour(pTexture, box, kBody, kDominant, colours[0]);
    }
    if (analysed && have[1])
    {
        for (int c = 0; c < 3; c++)
        {
            colours[1][c] = parts[1][c];
        }
    }
    else
    {
        SampleSpriteColour(pTexture, box, kAll, kDarkest, colours[1]);
    }
    if (analysed && have[2])
    {
        for (int c = 0; c < 3; c++)
        {
            colours[2][c] = parts[2][c];
        }
    }
    else
    {
        SampleSpriteColour(pTexture, box, kAll, kBrightest, colours[2]);
    }
    if (analysed && have[3])
    {
        for (int c = 0; c < 3; c++)
        {
            colours[3][c] = parts[3][c];
        }
    }
    else
    {
        SampleSpriteColour(pTexture, box, kRear, kReddest, colours[3]);
    }
    // The rubber: the sprite's neutral dark grey (the wheel blobs). The brightest colour is usually the paint's own
    // highlight (a warm cream on a copper car), so the rim is a steel made from it: mostly its luminance.
    if (analysed && have[4])
    {
        for (int c = 0; c < 3; c++)
        {
            colours[4][c] = parts[4][c];
        }
    }
    else if (!SampleSpriteColour(pTexture, box, kAll, kRubber, colours[4]))
    {
        for (int c = 0; c < 3; c++)
        {
            colours[4][c] = colours[1][c];
        }
    }
    // Turn 345: the tyre is rubber-black. The art's wheel grey (~0.17 luminance) is a top-down convention for a
    // 1-px tyre; lit by the street in 3D it read as dusty concrete, and on a brown van as brown. The sampled colour
    // survives only as a faint tint at a fixed near-black luminance: `kRubberBlack` is the target and the sample's
    // own ratio to its luminance (≈ 1 for a neutral grey) nudges each channel a little.
    static const float kRubberBlack = 0.050f;
    {
        const float rubberLum = 0.299f * colours[4][0] + 0.587f * colours[4][1] + 0.114f * colours[4][2];
        for (int c = 0; c < 3; c++)
        {
            const float tint = rubberLum > 1e-4f ? colours[4][c] / rubberLum : 1.0f;
            colours[4][c] = kRubberBlack * (0.30f + 0.70f * tint);
            colours[4][c] = colours[4][c] > 1.0f ? 1.0f : colours[4][c];
        }
    }
    const float bright = 0.299f * colours[2][0] + 0.587f * colours[2][1] + 0.114f * colours[2][2];
    for (int c = 0; c < 3; c++)
    {
        const float steel = bright * 1.08f;
        const float value = colours[2][c] * 0.25f + steel * 0.75f;
        colours[5][c] = value > 1.0f ? 1.0f : value;
    }
    // Turn 384: the headlamp lenses and the bumper bars have their own slots — the lens colour the art's lamps are
    // drawn in (white, amber, or the cop cars' blue), and the trim/chrome the art draws on the bumpers. The chrome
    // colour and the trim colour stand in when the sprite has no pixel of that material.
    if (analysed && have[6])
    {
        for (int c = 0; c < 3; c++)
        {
            colours[6][c] = parts[6][c];
        }
    }
    else
    {
        for (int c = 0; c < 3; c++)
        {
            colours[6][c] = colours[2][c];
        }
    }
    if (analysed && have[7])
    {
        for (int c = 0; c < 3; c++)
        {
            colours[7][c] = parts[7][c];
        }
    }
    else
    {
        for (int c = 0; c < 3; c++)
        {
            colours[7][c] = colours[1][c];
        }
    }
    // Turn 385: the windows wear the sprite's own glass colour (the glass class the material model found: the art
    // draws the canopy in the remap's colour, a violet one on a gold car). A sprite with no glass pixel at all keeps
    // the smoked tint the glass faces always had before.
    if (analysed && have[8])
    {
        for (int c = 0; c < 3; c++)
        {
            colours[8][c] = parts[8][c];
        }
    }
}

// The dock crane: Source/Cranes.cpp InitCrane builds one out of sprite objects — a tower base, a rotor, four jib
// segments with their hoist ropes, the counterweight, the trolley and the hook. Its art is a picture of a crane drawn
// by the game's own top-down view as those sprites lie: Crane::InitCrane creates every part at the same ground z and
// Crane::UpdateCraneSprites only places each one along the jib and turns it by the crane angle. The 3D view keeps the
// game's art laid flat (standing it up as billboards was a row of lattice fences; a model of it was a machine the game
// never had), with one block of clearance under the arm so a car does not drive through it: the arm rides one cell up
// (kCraneArmLift) and the tower is carried that extra cell — the base art is laid at the arm's height as well, or the
// jib would hang in the air with nothing under it.
const float kCraneArmLift = 1.0f;

// How far above its object's own z a crane part is drawn, or -1 when the object is not part of a crane. The tower base
// is the one part the game creates off the ground (two cells under the quay, Crane::InitCrane), so it is laid back on
// the quay; the arm and everything that rides it are created on the ground and lifted one cell from there.
float CranePartLift(int objectIdx)
{
    switch (objectIdx)
    {
    case objects::crane_base_137:
        return 2.0f;
    case objects::crane_rotor_135:
    case objects::crane_cables_134:
    case objects::crane_counterweight_140:
    case objects::crane_arm_252:
    case 260:
    case 261:
    case 262:
    case 263:
    case objects::crane_hook_136:
        return kCraneArmLift;
    default:
        return -1.0f;
    }
}

// The crane's art, drawn from the crane pool every frame. The sprite hook only sees a part while the game's own
// renderer is drawing it, and it draws the sprites inside about ten cells of the player, one part at a time: the arm
// appeared a segment at a time and in full only from right next to it. Walking the pool gives every part every frame,
// wherever the camera stands. The parts keep the game's own xy, z and crane angle (Crane::UpdateCraneSprites writes
// them), lifted by CranePartLift, drawn flat (the art is the crane seen from above) and they cast their silhouette
// into the sun's map like the rest of the street.
void AddCraneArt()
{
    // Turn 540: the top-down 3D view is the game's 2D picture, so the crane comes from the game's own sprite draws
    // (HideSprite's billboard branch) instead of this 3D-view stand-in — the flat parts duplicated the game's cards
    // and the mast was a visible 3D model in a view that shows sprites only.
    if (sSpriteLook || !gCranePool_D9C || !gTextureCache_15D8)
    {
        return;
    }
    for (s32 i = 0; i < gCranePool_D9C->mCount && i < 10; i++)
    {
        Crane& crane = gCranePool_D9C->mCranes[i];
        Object* parts[13] = {crane.mCraneBaseObj, crane.mRotorObj,    crane.mPartObj0, crane.mPartObj1,
                             crane.mPartObj2,    crane.mPartObj3,     crane.mPartObj4, crane.mPartObj5,
                             crane.mPartObj6,    crane.mPartObj7,     crane.mPartObj8, crane.mCounterweightObj,
                             crane.mHookObj};
        for (int k = 0; k < 13; k++)
        {
            Object* pPart = parts[k];
            if (!pPart || !pPart->mSprite || !pPart->mDefinition)
            {
                continue;
            }
            Sprite* pS = pPart->mSprite;
            const int objectIdx = pPart->mDefinition->mObjectIdx;
            const float lift = CranePartLift(objectIdx);
            if (lift < 0.0f)
            {
                continue;
            }
            if (!pS->mpVisualShape)
            {
                // Crane::InitCrane creates the parts through the object pool and a sprite is only measured when the
                // game draws it, which it may not have done yet.
                pS->EnsureVisualShape();
                if (!pS->mpVisualShape)
                {
                    continue;
                }
            }
            // The mast the raised arm stands on is a model one block tall (tools/models/blender/build_crane_mast.py):
            // the art's own tower, brought back once the flat post read as a stray billboard at the jib. The rest of
            // the crane stays the game's sprite art, laid flat.
            const int mast =
                objectIdx == objects::crane_base_137 ? PortModels3D::FindObject(objects::crane_base_137) : -1;
            const STexture* pTex = gTextureCache_15D8->GetSpriteTexture(pS->mSpriteTypeEnum, pS->mTypeSpriteIdx,
                                                                        pS->mPaletteType, pS->mRemap);
            if (mast < 0 && !pTex)
            {
                continue;
            }
            const float x = ToF(pS->mXy.x), y = ToF(pS->mXy.y), z = SpriteZ(pS);
            const float w = ToF(pS->mpVisualShape->mWidth), h = ToF(pS->mpVisualShape->mHeight);
            const float angle = ToF(pS->mRotation.rValue) * kAng16ToRadians;
            if (mast >= 0)
            {
                PortModels3DDraw::Add(mast, x, y, z + lift, 1.0f, angle, true);
                NoteTppModel(pS, mast, x, y, z + lift, 1.0f, angle);
            }
            else
            {
                PortModels3DDraw::AddFlatSprite(pTex, x, y, z + lift, w, h, angle, true);
            }
            sInstances++;
        }
    }
}

// The gang phones: every state of the four colours is the same phone booth object — not ringing, ringing, answered,
// after answer and the dead one. The model stands in for all of them; the frame colour and the handset colour are
// read from the sprite the game picked for this state and remap.
bool IsPhoneObject(int objectIdx)
{
    switch (objectIdx)
    {
    case objects::blue_phone_not_ringing_163:
    case objects::blue_phone_164:
    case objects::dead_phone_174:
    case objects::red_phone_not_ringing_176:
    case objects::red_phone_177:
    case objects::yellow_phone_not_ringing_178:
    case objects::yellow_phone_179:
    case objects::green_phone_not_ringing_180:
    case objects::green_phone_181:
    case objects::blue_phone_after_answer_184:
    case objects::blue_phone_answered_185:
    case objects::red_phone_after_answer_186:
    case objects::red_phone_answered_187:
    case objects::yellow_phone_after_answer_188:
    case objects::yellow_phone_answered_189:
    case objects::green_phone_after_answer_190:
    case objects::green_phone_answered_191:
        return true;
    default:
        return false;
    }
}

// The phone booth's four colours: the gang colour (the dominant colour of the sprite's opaque box: the frame is
// most of the art), the dark parts, the bright ones and the handset (beige in the idle frame, orange in the ringing
// ones, which is how the game's own sprite draws it).
void ReadPhoneLook(const STexture* pTexture, float colours[4][3])
{
    for (int i = 0; i < 4; i++)
    {
        colours[i][0] = colours[i][1] = colours[i][2] = 0.7f;
    }
    colours[0][0] = 0.16f;
    colours[0][1] = 0.42f;
    colours[0][2] = 0.78f;
    colours[3][0] = 0.86f;
    colours[3][1] = 0.24f;
    colours[3][2] = 0.08f;
    SpriteBox box;
    if (!pTexture || !SpriteBounds(pTexture, &box))
    {
        return;
    }
    static const float kAll[4] = {0.05f, 0.05f, 0.95f, 0.95f};
    // The phone sprite (code_obj1 510..512, 32 x 30 px, opaque box 25 x 29) puts the handset on the right-hand
    // wall: its grip runs down the column 21 px into the box, rows 11..17 of the box. The reddest pixel of the whole
    // box took the saturated gang frame on the red and yellow remaps (255,0,0 / 255,232,0) and painted the handset
    // the same colour as the wall; the grip band holds receiver pixels only, so every gang keeps the art's beige
    // idle handset and its orange ringing one (frames 511/512).
    static const float kHandsetGrip[4] = {0.88f, 0.40f, 0.89f, 0.60f};
    SampleSpriteColour(pTexture, box, kAll, kDominant, colours[0]);
    SampleSpriteColour(pTexture, box, kAll, kDarkest, colours[1]);
    SampleSpriteColour(pTexture, box, kAll, kBrightest, colours[2]);
    SampleSpriteColour(pTexture, box, kHandsetGrip, kReddest, colours[3]);
    // The sprite paints the booth in a flat bright gang colour: a whole wall of it in 3D is a glowing slab. Keep the
    // hue that identifies the phone's gang, pull the value down to painted metal and let the shader's grain and
    // streaks (uGrime) break the surface up.
    for (int c = 0; c < 3; c++)
    {
        const float luma = 0.30f * colours[0][0] + 0.59f * colours[0][1] + 0.11f * colours[0][2];
        colours[0][c] = (colours[0][c] * 0.56f + luma * 0.10f);
    }
}

// The traffic light's lit lens: the game swaps the lighting object's sprite between three variants (Source/
// TrafficLights.cpp sprite offsets 0/1/2 = red, green, amber; 18 x 4 px lamp bars). The bright colour of the bar is
// what the lens glows with, and the offset names which of the head's three lenses it is — the models' lens pitch is
// 6 px of that bar, 0.09375 cells (tools/blender/build_traffic_light.py).
const float kTrafficLensPitch = 0.09375f;

void ReadTrafficLampLook(const STexture* pTexture, float colours[4][3])
{
    for (int i = 0; i < 4; i++)
    {
        colours[i][0] = 1.0f;
        colours[i][1] = 0.45f;
        colours[i][2] = 0.14f;
    }
    SpriteBox box;
    if (!pTexture || !SpriteBounds(pTexture, &box))
    {
        return;
    }
    // The lamp bar's art is a gradient from a pale core to a saturated rim; the lamp's own colour is the most
    // saturated pixel, not the pale core a dominant-colour sample would pick.
    unsigned int best = 0;
    float bestScore = -1.0f;
    for (int y = box.mY0; y <= box.mY1; y++)
    {
        for (int x = box.mX0; x <= box.mX1; x++)
        {
            const unsigned int c = SpritePixel(pTexture, x, y);
            if (!c)
            {
                continue;
            }
            const float r = (c & 0xFF) / 255.0f;
            const float g = ((c >> 8) & 0xFF) / 255.0f;
            const float b = ((c >> 16) & 0xFF) / 255.0f;
            const float hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
            const float lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
            const float score = (hi - lo) + 0.15f * Luminance(c);
            if (score > bestScore)
            {
                bestScore = score;
                best = c;
            }
        }
    }
    for (int i = 0; best && i < 4; i++)
    {
        colours[i][0] = (best & 0xFF) / 255.0f;
        colours[i][1] = ((best >> 8) & 0xFF) / 255.0f;
        colours[i][2] = ((best >> 16) & 0xFF) / 255.0f;
    }
}

// Which static level prop an object definition is drawn as: not a modelled prop, a plain model (the shrubs, the
// traffic light housing, the crusher, the roadblock, the bollard), the gang phone booth, or the traffic light's
// lit lens.
enum StaticPropKind
{
    kPropNone = 0,
    kPropModel = 1,
    kPropPhone = 2,
    kPropTrafficLamp = 3,
    kPropPickup = 4,
    kPropThrown = 5, // in the air: turns end over end
    kPropRocket = 6, // in the air: nose along its flight
    kPropKinds
};

// The pickups that carry a 3D model (tools/models/blender/build_weapon.py writes the hand weapons' and the car
// smg's, build_pickup.py the rest): objects 200..210 are weapon_type 0..10 lying in the street, 215..218 the four
// car-weapon pickups (car bomb, oil stain, mines, car smg) and 228..240 the thirteen powerup medals (Ped's
// HandlePickupCollision: model - 200 is the weapon, model - 228 the powerup). The remaining pickup definitions
// (211..214, 219..227, 241..244 — weapon types the game never places, and the placeholder letter tiles of the
// code_obj1 atlas) stay their sprite card.
//
// Turn 887: the base pickup definitions the script generators spawn. ObjectDefinitions.cpp clones the pickups
// 200..244 from definitions 64..108 (`CloneDefinition(def_idx - 0x88, def_idx)`), so those carry the very same
// code_obj1 art — and they are what a GTA2 generator creates: the crusher's reward conveyor calls DECIDE_POWERUP,
// which sets the generator type from kDecidePowerupGenTypes (65..73 = weapon_type 1..9, 94..103 = power_up_indices
// 2..11) and 65 as the fallback. Those objects were drawn as their flat sprite card; they now take the clone's model
// (objectIdx + 136: 65 -> obj_201, 97 -> obj_233, ...). Object 175 is the briefcase (code_obj1 10..14, five turning
// frames, an animated_2 object — a mission item, not a pickup by behaviour): its own model, obj_175.glb.
//
// Turn 893: the last icons the game really puts in the world — object 266 (the secret token, a GTA2 logo plaque,
// touch_behavior 9, handled apart in Ped::HandlePickupCollision) and objects 286..293 (286 the kill-frenzy skull
// coin, 8 turning frames; 287..293 the seven gang badges, one frame each, hung over a target car by
// Car::AttachGangIcon). They are the sprite art of code_obj1 laid out in a box larger than the picture, so the models
// are authored in the sprite box's own coordinates (build_pickup.py, anchor=True) and sat exactly where the card was.
bool IsModelledPickup(int objectIdx)
{
    if (objectIdx >= 64 && objectIdx <= 108)
    {
        return IsModelledPickup(objectIdx + 136);
    }
    return (objectIdx >= 200 && objectIdx <= 210) || (objectIdx >= 215 && objectIdx <= 218) ||
           (objectIdx >= 228 && objectIdx <= 240) || objectIdx == 175 || objectIdx == 266 ||
           (objectIdx >= 286 && objectIdx <= 293);
}

// The model an object definition is drawn with when it is a modelled pickup: the pickup definitions share the
// clones' models (64..108 -> 200..244), the briefcase and the pickups keep their own number.
int PickupModelIndex(int objectIdx)
{
    return (objectIdx >= 64 && objectIdx <= 108) ? objectIdx + 136 : objectIdx;
}

// A static map object's 3D model, from its definition index. A bush the player can be pushed through (`bush_11`) and
// the one that moves when something hits it (`moving_bush_123`) become the two shrub shapes; every phone state (all
// four gang colours, ringing or not, answered or dead) is the one phone booth model, `obj_0.glb`. A traffic light is
// two objects: the post and housing (`traffic_light_hull_170` -> obj_170.glb) and the lit lens hanging 0.094 cells
// toward the road (`traffic_light_lighting_255` -> obj_255.glb), whose sprite names the lens colour and which of the
// head's three lenses is lit. -1 when the object is not one of the modelled props.
int StaticPropModel(int objectIdx, int* pKind)
{
    const bool phone = IsPhoneObject(objectIdx);
    int model = -1;
    int kind = kPropNone;
    if (objectIdx == objects::bush_11)
    {
        model = PortModels3D::FindBush(0);
        kind = kPropModel;
    }
    else if (objectIdx == objects::moving_bush_123)
    {
        model = PortModels3D::FindBush(1);
        kind = kPropModel;
    }
    else if (phone)
    {
        model = PortModels3D::FindObject(0);
        kind = kPropPhone;
    }
    else if (objectIdx == objects::traffic_light_hull_170)
    {
        model = PortModels3D::FindObject(170);
        kind = kPropModel;
    }
    else if (objectIdx == objects::traffic_light_lighting_255)
    {
        model = PortModels3D::FindObject(255);
        kind = kPropTrafficLamp;
    }
    else if (objectIdx == objects::crusher_piston_142)
    {
        model = PortModels3D::FindObject(142);
        kind = kPropModel;
    }
    else if (objectIdx == objects::crusher_piston_base_150)
    {
        model = PortModels3D::FindObject(150);
        kind = kPropModel;
    }
    else if (objectIdx == objects::roadblock_21)
    {
        model = PortModels3D::FindObject(21);
        kind = kPropModel;
    }
    else if (objectIdx == objects::bollard_2)
    {
        model = PortModels3D::FindObject(2);
        kind = kPropModel;
    }
    else if (objectIdx == objects::cone_3)
    {
        model = PortModels3D::FindObject(3);
        kind = kPropModel;
    }
    // A cone somebody drove over: while it slides (155) and where it comes to rest (53) it lies on its side.
    else if (objectIdx == objects::moving_cone_155 || objectIdx == 53)
    {
        model = PortModels3D::FindObject(53);
        kind = kPropModel;
    }
    else if (objectIdx == objects::mine_10)
    {
        model = PortModels3D::FindObject(10);
        kind = kPropModel;
    }
    else if (objectIdx == objects::moving_molotov_138 || objectIdx == objects::grenade_obj_183)
    {
        model = PortModels3D::FindObject(objectIdx);
        kind = kPropThrown;
    }
    else if (objectIdx == objects::rocket_bullet_128)
    {
        model = PortModels3D::FindObject(objectIdx);
        kind = kPropRocket;
    }
    else if (IsModelledPickup(objectIdx))
    {
        model = PortModels3D::FindObject(PickupModelIndex(objectIdx));
        kind = kPropPickup;
    }
    if (pKind)
    {
        *pKind = kind;
    }
    return model;
}

// Where the rockets have been and how far off the game's line each was drawn there: its trail's puffs, sprites of their
// own that know no flight, are drawn as far off it (RocketTrailOffset).
struct RocketPoint
{
    f32 mAt[3];
    f32 mOff[3];
    int mFrame;
};
RocketPoint sRocketPath[256];
unsigned sRocketPoints;

// `reach` cells and `old` frames at the most from such a point.
bool RocketTrailOffset(f32 x, f32 y, f32 z, f32 out[3], f32 reach = 0.75f, int old = 300)
{
    const RocketPoint* pBest = nullptr;
    f32 best = reach * reach;
    for (const RocketPoint& point : sRocketPath)
    {
        const int age = sFrameCounter - point.mFrame;
        if (point.mFrame == 0 || age < 0 || age > old)
        {
            continue;
        }
        const f32 dx = point.mAt[0] - x, dy = point.mAt[1] - y, dz = point.mAt[2] - z;
        const f32 d = dx * dx + dy * dy + dz * dz;
        if (d < best)
        {
            best = d;
            pBest = &point;
        }
    }
    if (!pBest)
    {
        return false;
    }
    memcpy(out, pBest->mOff, sizeof(pBest->mOff));
    return true;
}

// A rocket in the air (obj_128.glb), nose along its flight, climbing or dropping with a 3D SHOTS flight. It is where the
// sprite card was, on the line from the launcher's mouth (ShotFromBarrel).
void AddRocketModel(const Sprite* p, const Object* pObject, int model, float fade)
{
    if (!pObject->mObj3c)
    {
        return;
    }
    const f32 x = ToF(p->mXy.x), y = ToF(p->mXy.y), z = SpriteZ(p);
    f32 at[3], dir[3];
    const bool out = ShotFromBarrel(p, at, dir);
    sRocketPath[sRocketPoints++ % 256] = {{x, y, z}, {at[0] - x, at[1] - y, at[2] - z}, sFrameCounter};
    if (!out)
    {
        return; // still in the launcher
    }
    PortModels3DDraw::Add(model, at[0], at[1], at[2], 1.0f, atan2f(dir[0], dir[1]));
    PortModels3DDraw::AddCarTilt(asinf(dir[2] < -1.0f ? -1.0f : (dir[2] > 1.0f ? 1.0f : dir[2])), 0.0f);
    if (fade < 0.999f)
    {
        PortModels3DDraw::SetLastFade(fade);
    }
    sInstances++;
    static const bool sDbg = getenv("REG2_3D_TRACERDBG") != nullptr;
    if (sDbg)
    {
        LogLine("[tracerdbg] rocket at %.2f %.2f z %.2f way %.3f %.3f %.3f\n", at[0], at[1], at[2],
                dir[0], dir[1], dir[2]);
    }
}

// PLAN-VR: the cord of a phone's receiver (obj_402, piece by piece), from the box to the receiver's lower end. It is as long
// as it is, so it hangs through the less the further the hand goes.
void AddCord(const float from[3], const float to[3], const float colours[4][3])
{
    const int link = PortModels3D::FindObject(402);
    const int kLinks = 34;
    const float kLength = 0.38f, kLink = 0.0118f;
    const float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    const float straight = sqrtf(dx * dx + dy * dy + dz * dz);
    // A flat arc of that length, near enough: s = d + 8/3 h^2 / d. On the hook most of it is drawn into the box.
    const float length = fminf(kLength, straight + 0.10f);
    const float sag = straight < length ? fminf(sqrtf(0.375f * fmaxf(straight, 0.03f) * (length - straight)), 0.07f) : 0.0f;
    const auto place = [&](float t, float out[3]) {
        out[0] = from[0] + dx * t;
        out[1] = from[1] + dy * t;
        out[2] = from[2] + dz * t - 4.0f * sag * t * (1.0f - t);
    };
    if (link < 0)
    {
        return;
    }
    float at[3];
    place(0.0f, at);
    float along = 0.0f, next = kLink * 0.5f;
    int count = 0;
    for (int i = 1; i <= 96 && count < kLinks; i++)
    {
        float then[3];
        place(static_cast<float>(i) / 96.0f, then);
        const float way[3] = {then[0] - at[0], then[1] - at[1], then[2] - at[2]};
        const float step = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
        for (; step > 1e-6f && next <= along + step && count < kLinks; next += kLink, count++)
        {
            const float k = (next - along) / step;
            PortModels3DDraw::AddObject(link, at[0] + way[0] * k, at[1] + way[1] * k, at[2] + way[2] * k, 1.0f, atan2f(way[0], way[1]), colours, 0.0f);
            PortModels3DDraw::AddCarTilt(asinf(fmaxf(fminf(way[2] / step, 1.0f), -1.0f)), 0.0f);
        }
        along += step;
        memcpy(at, then, sizeof(at));
    }
}

// Places one modelled static prop from the live game object: the same model, variant, colours and glow the sprite
// hook used to place, for every prop in the object pool.
void AddStaticPropModel(const Sprite* p, const Object* pObject, const STexture* pSpriteTexture, int objectIdx,
                        int model, int kind)
{
    // The view change's dissolve: at the top-down end of the swoop the prop is still its game sprite (drawn as a
    // billboard from HideSprite), and the model fades in over it as the camera dives.
    const float modelBlend = ViewTransitionModelBlend();
    if (modelBlend <= 0.001f)
    {
        return;
    }
    static const bool sVegDbg = getenv("REG2_3D_OBJDBG") != NULL;
    if (sVegDbg)
    {
        static int sVegLogged;
        if (sVegLogged < 8)
        {
            sVegLogged++;
            fprintf(stderr, "[objdbg] object %d drawn as %s model %d at %.1f %.1f\n", objectIdx,
                    kind == kPropPickup        ? "pickup"
                    : kind == kPropPhone       ? "phone"
                    : objectIdx == objects::traffic_light_hull_170   ? "traffic hull"
                    : kind == kPropTrafficLamp   ? "traffic lamp"
                    : objectIdx == objects::crusher_piston_142      ? "crusher piston"
                    : objectIdx == objects::crusher_piston_base_150 ? "crusher base"
                    : objectIdx == objects::roadblock_21            ? "roadblock"
                    : objectIdx == objects::bollard_2               ? "bollard"
                                                                    : "bush",
                    model, ToF(p->mXy.x), ToF(p->mXy.y));
        }
    }
    const float px = ToF(p->mXy.x), py = ToF(p->mXy.y), pz = SpriteZ(p);
    const float angle = ToF(p->mRotation.rValue) * kAng16ToRadians;
    // Where the model really lands this frame, for the HUD's card of the crosshair's model (turn 933): the lamp's
    // lens is offset from its head and a pickup turns and hovers, so the card has to be given the drawn instance.
    float noteX = px, noteY = py, noteZ = pz, noteAngle = angle;
    if (kind == kPropTrafficLamp)
    {
        const float(*colours)[3] = LookOf(pSpriteTexture, ReadTrafficLampLook).mColours;
        // The sprite offset is the lens: 0 red, 1 green, 2 amber (TrafficLights.cpp). In the head's own frame the
        // lenses run red-amber-green along local x; the game's rotation turns local x into the world as (cos, -sin).
        const int offset = static_cast<int>(p->mTypeSpriteIdx - pObject->mDefinition->mBaseSpriteIdx);
        const float lensX = offset == 0 ? -kTrafficLensPitch : (offset == 1 ? kTrafficLensPitch : 0.0f);
        const float day = sSunDayWeight < 0.0f ? 0.0f : (sSunDayWeight > 1.0f ? 1.0f : sSunDayWeight);
        // Always lit as the sprite is, and a full lamp after dark.
        const float glow = 0.45f + 0.55f * (1.0f - day);
        noteX = px + lensX * cosf(angle);
        noteY = py - lensX * sinf(angle);
        PortModels3DDraw::AddObject(model, noteX, noteY, pz, 1.0f, angle, colours, glow);
    }
    else if (kind == kPropPhone)
    {
        const float(*colours)[3] = LookOf(pSpriteTexture, ReadPhoneLook).mColours;
        // The phone rings in the game's own ringing definitions (the four clones of blue_phone_164, one per gang):
        // only the handset lights up then, gently pulsing on the frame clock. Every other phone state and every other
        // part of the booth stays unlit.
        const bool ringing = objectIdx == objects::blue_phone_164 || objectIdx == objects::red_phone_177 ||
                             objectIdx == objects::yellow_phone_179 || objectIdx == objects::green_phone_181;
        const float glow = ringing ? 0.72f + 0.28f * sinf(static_cast<float>(sFramesDrawn) * 0.30f) : 0.0f;
        static const bool sPhoneDbg = getenv("REG2_3D_PHONEDBG") != NULL;
        if (sPhoneDbg)
        {
            static unsigned int sPhoneSeen[16];
            static int sPhoneSeenCount;
            const unsigned int key = (static_cast<unsigned int>(objectIdx) << 24) |
                                     (static_cast<unsigned int>(p->mTypeSpriteIdx) << 8) |
                                     (static_cast<unsigned int>(p->mPaletteType) << 4) |
                                     static_cast<unsigned int>(p->mRemap);
            bool seen = false;
            for (int i = 0; i < sPhoneSeenCount; i++)
            {
                if (sPhoneSeen[i] == key)
                {
                    seen = true;
                    break;
                }
            }
            if (!seen && sPhoneSeenCount < 16)
            {
                sPhoneSeen[sPhoneSeenCount++] = key;
                fprintf(stderr,
                        "[phonedbg] object %d at %.2f,%.2f sprite %d palette %d remap %d: frame %.2f %.2f %.2f, "
                        "handset %.2f %.2f %.2f, ringing %d glow %.2f\n",
                        objectIdx, ToF(p->mXy.x), ToF(p->mXy.y), (int)p->mTypeSpriteIdx, (int)p->mPaletteType,
                        (int)p->mRemap, colours[0][0], colours[0][1], colours[0][2], colours[3][0], colours[3][1],
                        colours[3][2], ringing ? 1 : 0, glow);
            }
        }
        const int own = PortVR::Running() && PortSettings::VrView() == PortVRPlay::kViewEyes ? PortModels3D::FindObject(400) : -1;
        const int receiver = own >= 0 ? PortModels3D::FindObject(401) : -1;
        if (receiver >= 0)
        {
            // PLAN-VR: the booth of a player who can take its receiver: that one is a thing of its own, on the hook or in his hand.
            model = own;
            PortModels3DDraw::AddObject(model, px, py, pz, 1.0f, angle, colours, glow * 0.45f);
            if (modelBlend < 0.999f)
            {
                PortModels3DDraw::SetLastFade(modelBlend);
            }
            const float c = cosf(angle), s = sinf(angle);
            const auto inLevel = [&](const float at[3], float out[3]) {
                out[0] = px + at[0] * c + at[1] * s;
                out[1] = py - at[0] * s + at[1] * c;
                out[2] = pz + at[2];
            };
            float hook[3], box[3], mouth[3];
            inLevel(PortVRPlay::kReceiver, hook);
            inLevel(PortVRPlay::kCordFrom, box);
            PortVRPlay::NotePhone(pObject->mId, hook, ringing);
            if (!PortVRPlay::ReceiverHeld(pObject->mId, mouth))
            {
                PortModels3DDraw::AddObject(receiver, px, py, pz, 1.0f, angle, colours, glow);
                const float end[3] = {PortVRPlay::kReceiver[0] + 0.0035f, PortVRPlay::kReceiver[1], PortVRPlay::kReceiver[2] - 0.033f};
                inLevel(end, mouth);
            }
            AddCord(box, mouth, colours);
        }
        else
        {
            PortModels3DDraw::AddObject(model, px, py, pz, 1.0f, angle, colours, glow);
        }
    }
    else if (kind == kPropPickup)
    {
        // The pickup turns about the vertical axis through the eight code_obj1 frames: Object::UpdateAnimation
        // advances mFrameIdx / mFrameCounter on the game's own tick, and that phase is the picture the top-down
        // view would be showing, so the model steps in time with it (the game's 8 frames are one turn). Turn 893: an
        // icon the game holds on one frame (the GTA2 logo plaque, the gang badges) has no turning art of its own, so
        // it turns slowly on the clock instead — a flat plaque is edge-on from half the street otherwise. It also
        // floats: the icon hovers off the pavement, each one a little out of step with its neighbour.
        const ObjectDefinition* pDef = pObject->mDefinition;
        const Object_8* pO8 = pObject->mpAny.o8;
        const float hoverClock = fmodf(PortFrameLoop::DrawnWorldSeconds(), 600.0f) +
                                 static_cast<float>(reinterpret_cast<uintptr_t>(pObject) % 628) * 0.01f;
        float spin = 0.0f;
        if (pO8 && pDef->mNumFrames > 1)
        {
            const int step = pDef->mNextFrameMax > 0 ? pDef->mNextFrameMax : 1;
            const float phase =
                (static_cast<float>(pO8->mFrameIdx) + static_cast<float>(pO8->mFrameCounter) / step) / pDef->mNumFrames;
            spin = phase * 6.2831853f;
        }
        else
        {
            spin = fmodf(hoverClock * 0.55f, 6.2831853f);
        }
        const float hover = 0.025f + 0.03f * (0.5f + 0.5f * sinf(hoverClock * 1.8f));
        noteZ = pz + hover;
        noteAngle = spin;
        PortModels3DDraw::Add(model, px, py, noteZ, 1.0f, spin);
    }
    else if (kind == kPropThrown)
    {
        // The model is authored about its own middle, so the tumble turns it in place.
        const float clock = fmodf(PortFrameLoop::DrawnWorldSeconds(), 600.0f);
        // PLAN-VR: it is made five times its size, to be seen from above. Out of the player's own hand it flies hardly
        // larger than it was there, and one that has come to rest lies still.
        const bool headset = PortVR::Running();
        const bool lies = headset && pObject->mObj3c && !pObject->mObj3c->mbAirborne;
        PortModels3DDraw::Add(model, px, py, pz, !headset ? 1.0f : (objectIdx == objects::grenade_obj_183 ? 0.28f : 0.38f), angle);
        PortModels3DDraw::AddCarTilt(lies ? 1.5707963f : -fmodf(clock * 11.0f, 6.2831853f), 0.0f);
    }
    else if (kind == kPropRocket)
    {
        AddRocketModel(p, pObject, model, modelBlend);
        return; // gone in a moment: no card of it above the radar
    }
    else
    {
        PortModels3DDraw::Add(model, px, py, pz, 1.0f, angle);
    }
    if (modelBlend < 0.999f)
    {
        PortModels3DDraw::SetLastFade(modelBlend);
    }
    NoteTppModel(p, model, noteX, noteY, noteZ, 1.0f, noteAngle);
    if (kind == kPropPickup || kind == kPropThrown)
    {
        NoteNotSolid(noteX, noteY);
    }
    sInstances++;
}

// The level's static props every frame, straight from the game's object pool: the sprite hook only sees the sprites
// the game's own sprite grid draws, inside its view box (~10-60 cells, shrinking as the camera zooms in), so a phone
// booth, a traffic light, a shrub, a bollard or the crusher popped in and out down the street while the trees and the
// crane stood to the horizon. The pool holds every static prop of the level for as long as it exists (a destroyed one
// is gone, a hit shrub becomes the moving bush, the phone state is its live definition), and the model pass culls it
// by the view's own frustum and far plane. Cars and pedestrians are not taken from here: their range stays what the
// game keeps in memory.
void AddStaticObjectModels()
{
    if (PortModels3DDraw::SpritesInsteadOfModels() || !gObject_2C_Pool)
    {
        return;
    }
    const int poolCount = static_cast<int>(sizeof(gObject_2C_Pool->mPool) / sizeof(gObject_2C_Pool->mPool[0]));
    static const bool sStaticDbg = getenv("REG2_3D_STATICDBG") != nullptr;
    int added = 0;
    int kindCounts[kPropKinds] = {0};
    for (int i = 0; i < poolCount; i++)
    {
        const Object& object = gObject_2C_Pool->mPool[i];
        if (object.mId == 0 || !object.mSprite || !object.mDefinition)
        {
            continue;
        }
        const int objectIdx = object.mDefinition->mObjectIdx;
        // Turn 898: a gang's badge is an icon object the game attaches to the car sprite for the car's whole life
        // (Car::AttachGangIcon, objects 287..293). The sprite hook already draws it as the roof decal it is in the
        // game's top-down picture (HideSprite -> AddRoofSprite), so the pool pass must not stand the badge's model up
        // in the middle of the car as well — the icon is not a pickup lying in the street. A badge placed on the map
        // on its own (no car holding its sprite) still gets the model.
        if (objectIdx >= objects::loonies_icon_287 && objectIdx <= objects::russian_mafia_icon_293 &&
            CarryingCar(object.mSprite))
        {
            continue;
        }
        int kind = kPropNone;
        const int model = StaticPropModel(objectIdx, &kind);
        if (model < 0)
        {
            continue;
        }
        const Sprite* p = object.mSprite;
        const STexture* pSpriteTexture = nullptr;
        if ((kind == kPropPhone || kind == kPropTrafficLamp) && gTextureCache_15D8)
        {
            pSpriteTexture = gTextureCache_15D8->GetSpriteTexture(p->mSpriteTypeEnum, p->mTypeSpriteIdx,
                                                                 p->mPaletteType, p->mRemap);
        }
        AddStaticPropModel(p, &object, pSpriteTexture, objectIdx, model, kind);
        added++;
        if (kind >= 0 && kind < kPropKinds)
        {
            kindCounts[kind]++;
        }
    }
    if (sStaticDbg && (sFramesDrawn % 120) == 0)
    {
        fprintf(stderr, "[static] %d pool props added (plain %d, phone %d, traffic lamp %d, pickup %d) of %d pool "
                        "entries",
                added, kindCounts[kPropModel], kindCounts[kPropPhone], kindCounts[kPropTrafficLamp],
                kindCounts[kPropPickup], poolCount);
        if (gViewCamera)
        {
            fprintf(stderr, ", game view x %.1f..%.1f y %.1f..%.1f", gViewCamera->mViewBounds.mLeft.ToFloat(),
                    gViewCamera->mViewBounds.mRight.ToFloat(), gViewCamera->mViewBounds.mTop.ToFloat(),
                    gViewCamera->mViewBounds.mBottom.ToFloat());
        }
        fprintf(stderr, "\n");
    }
}

// The parts of a pedestrian in the game's art. The figure is seen from above, 16 pixels wide, so no band of rows is a
// part of the body — but its palette is laid out by part: every one of the 53 looks recolours the same runs of indices,
// one run per garment. Which index a pixel has therefore says what it is, whatever colour the look gives it.
enum PedPart
{
    kPartArmour,   // the cop's body armour
    kPartTop,      // shirt, or whatever a civilian wears over his back
    kPartTrousers, // the character's and the cop's trousers
    kPartJacket,   // their jacket: the lit half of the same cloth
    kPartSkin,
    kPartShoes,
    kPartLegs,     // the civilian's trousers
    kPartCalf,     // his lower leg: more of the trousers, the bare leg under shorts, or a tall boot
    kPartSleeve,   // the arm: the skin's own colours on a short sleeve
    kPartHair,     // the cop's helmet
    kPedPartCount
};
const u8 kPedPartIndex[kPedPartCount][2] = {{30, 60},   {72, 95},   {96, 129},  {130, 170}, {176, 182},
                                            {192, 197}, {206, 212}, {216, 223}, {224, 232}, {240, 249}};

// Every part's average colour over the pixels the sprite draws it with. False for a part the sprite has not got, or
// whose run this palette leaves unset (black, or the editor's plain green).
void ReadPedParts(const STexture* pTexture, float out[kPedPartCount][3], bool have[kPedPartCount])
{
    memset(out, 0, sizeof(float) * 3 * kPedPartCount);
    int counts[kPedPartCount] = {};
    const u8* pPixels = pTexture->field_14_original_pixel_data_ptr;
    for (int y = 0; y < pTexture->field_10_height && pPixels; y++)
    {
        for (int x = 0; x < pTexture->field_E_width; x++)
        {
            const unsigned int colour = SpritePixel(pTexture, x, y);
            const u8 index = pPixels[static_cast<size_t>(y) * 256 + x];
            const int c[3] = {static_cast<int>(colour & 0xFF), static_cast<int>((colour >> 8) & 0xFF),
                              static_cast<int>((colour >> 16) & 0xFF)};
            if (!colour || (!c[0] && !c[1] && !c[2]) || (c[1] > 90 && c[1] > 3 * c[0] && c[1] > 3 * c[2]))
            {
                continue;
            }
            for (int part = 0; part < kPedPartCount; part++)
            {
                if (index >= kPedPartIndex[part][0] && index <= kPedPartIndex[part][1])
                {
                    counts[part]++;
                    for (int k = 0; k < 3; k++)
                    {
                        out[part][k] += c[k] / 255.0f;
                    }
                }
            }
        }
    }
    for (int part = 0; part < kPedPartCount; part++)
    {
        have[part] = counts[part] > 0;
        for (int k = 0; k < 3 && have[part]; k++)
        {
            out[part][k] /= counts[part];
        }
    }
}

// How far apart two colours are in hue, whichever shade of it each is drawn in.
float HueApart(const float a[3], const float b[3])
{
    const float topA = fmaxf(0.01f, fmaxf(a[0], fmaxf(a[1], a[2])));
    const float topB = fmaxf(0.01f, fmaxf(b[0], fmaxf(b[1], b[2])));
    float apart = 0.0f;
    for (int k = 0; k < 3; k++)
    {
        apart += fabsf(a[k] / topA - b[k] / topB);
    }
    return apart;
}

// A pedestrian's eleven material colours (shirt, pants, skin, hair, shoes, sleeve, outerwear, gear, helmet, goggles,
// trim), all from the sprite: the clothes the look wears are the artwork's (ped_looks.hpp), their colours the game's.
// `pTexture` is the base frame of the body's own block (0 civilian, 158 character, 316 cop) in the look's palette.
// `pOutfit` is the look's, and loses its long sleeves where the sprite draws bare arms.
int SamplePedColours(const STexture* pTexture, int blockBase, float out[11][3], unsigned int* pOutfit)
{
    using namespace PortModels3DDraw;
    const unsigned int kOuter = kPedJacket | kPedHoodie | kPedSweater | kPedBomber | kPedCoat | kPedOvershirt |
                                kPedSuit | kPedLongCoat;
    float part[kPedPartCount][3];
    bool have[kPedPartCount];
    ReadPedParts(pTexture, part, have);
    int found = 0;
    for (int i = 0; i < kPedPartCount; i++)
    {
        found += have[i] ? 1 : 0;
    }
    const auto set = [&](int slot, int from, float scale) {
        for (int k = 0; k < 3; k++)
        {
            out[slot][k] = part[from][k] * scale;
        }
    };
    const auto fallback = [&](int to, int from) {
        if (!have[to] && have[from])
        {
            memcpy(part[to], part[from], sizeof(part[to]));
            have[to] = true;
        }
    };
    if (!have[kPartSkin])
    {
        part[kPartSkin][0] = 0.65f;
        part[kPartSkin][1] = 0.44f;
        part[kPartSkin][2] = 0.31f;
    }
    if (!have[kPartShoes])
    {
        part[kPartShoes][0] = 0.20f;
        part[kPartShoes][1] = 0.14f;
        part[kPartShoes][2] = 0.08f;
    }
    fallback(kPartTop, kPartJacket);
    fallback(kPartTrousers, kPartLegs);
    fallback(kPartTrousers, kPartTop);
    fallback(kPartJacket, kPartTop);
    fallback(kPartSleeve, blockBase == 316 ? kPartJacket : kPartTop);
    fallback(kPartHair, kPartShoes);
    fallback(kPartArmour, kPartJacket);
    // Bare arms: the sleeve has the skin's hue, whichever shade of it the two are drawn in.
    const float sleeveTop = fmaxf(part[kPartSleeve][0], fmaxf(part[kPartSleeve][1], part[kPartSleeve][2]));
    const bool bareArms = blockBase != 316 && HueApart(part[kPartSleeve], part[kPartSkin]) < 0.16f && sleeveTop > 0.35f;
    // The jacket is drawn in a colour of its own only on the gangs' and the player's looks; on the others the garment
    // the sprite shows is the coloured one, and what is under it a darker shade of it.
    float jacketTint = 0.0f;
    for (int k = 0; k < 3; k++)
    {
        jacketTint = fmaxf(jacketTint, fabsf(part[kPartJacket][k] - part[kPartJacket][(k + 1) % 3]));
    }
    float topLight = fmaxf(part[kPartTop][0], fmaxf(part[kPartTop][1], part[kPartTop][2]));
    const bool ownJacket = blockBase == 158 && have[kPartJacket] && (jacketTint > 0.04f || topLight < 0.20f);
    set(0, kPartTop, 1.0f);
    set(1, kPartTrousers, 1.0f);
    set(2, kPartSkin, 1.0f);
    set(3, kPartHair, 1.0f);
    set(4, kPartShoes, 1.0f);
    set(5, kPartSleeve, 1.0f);
    set(6, ownJacket ? kPartJacket : kPartTop, 1.0f);
    set(7, kPartShoes, 0.75f);
    set(8, kPartHair, 1.0f);
    set(9, kPartShoes, 0.40f);
    set(10, kPartHair, 1.0f);
    if (blockBase == 316)
    {
        // The cop: armour over the uniform, and the blue of his helmet where the others have their hair.
        set(5, kPartJacket, 1.0f);
        set(6, kPartArmour, 1.0f);
        set(3, kPartShoes, 0.6f);
        for (int k = 0; k < 3; k++)
        {
            out[10][k] = 0.5f + 0.5f * part[kPartHair][k];
            // The run is the lit top of the helmet, all the sprite sees of it; the pictures show the paint: the same hue, deep.
            out[8][k] = part[kPartHair][k] * 0.52f;
        }
        // The goggles' frame is the pictures' amber, drawn a third of the way to the vest it is worn with.
        static const float kAmber[3] = {0.80f, 0.56f, 0.19f};
        for (int k = 0; k < 3; k++)
        {
            out[9][k] = kAmber[k] * 0.67f + part[kPartArmour][k] * 0.33f;
        }
    }
    else if ((*pOutfit & kOuter) != 0u && !ownJacket)
    {
        set(0, kPartTop, 0.55f);
    }
    // The civilian's lower leg has a run of its own. In the skin's hue it is bare — shorts; in the shoe's, under trousers
    // of another colour, it is a tall boot.
    if (blockBase == 0 && have[kPartCalf] && have[kPartLegs])
    {
        if (HueApart(part[kPartCalf], part[kPartSkin]) < 0.16f && HueApart(part[kPartCalf], part[kPartLegs]) > 0.30f)
        {
            *pOutfit |= kPedShorts;
        }
        else if (HueApart(part[kPartCalf], part[kPartShoes]) < 0.30f &&
                 HueApart(part[kPartCalf], part[kPartLegs]) > 0.60f)
        {
            *pOutfit |= kPedShorts | kPedTallBoots | kPedBoots;
        }
    }
    // A look taken from the concept art wears what the picture shows.
    const unsigned int kArtwork =
        kPedLongCoat | kPedSuit | kPedLab | kPedLoony | kPedKrishna | kPedPlaid | kPedBalaclava;
    if (bareArms && (*pOutfit & kArtwork) != 0u)
    {
        memcpy(out[5], out[6], sizeof(out[5]));
    }
    else if (bareArms && (*pOutfit & kPedBareArms) == 0u)
    {
        if ((*pOutfit & kPedRolledSleeves) != 0u || ((*pOutfit & kOuter) != 0u && ownJacket))
        {
            // The jacket's sleeves are pushed up, so the arms the sprite draws bare are bare.
            *pOutfit = (*pOutfit & ~kOuter) | kPedJacket | kPedRolledSleeves;
            memcpy(out[5], out[6], sizeof(out[5]));
        }
        else
        {
            *pOutfit = (*pOutfit & ~kOuter) | kPedShortSleeves;
            set(0, kPartTop, 1.0f);
            memcpy(out[5], out[0], sizeof(out[5]));
        }
    }
    return found;
}

// The hero's skin is the light end of the sprite's own run: the average of it is mostly the shaded side of his arms, and
// lit once more by the scene it came out as a dark tan. Everything he wears keeps the sprite's colours, but for the hair, lifted in the same way, and the shirt:
// white under the jacket, as in the official render, and under the vest the vest's own grey (his sprite has no blue shirt; the
// blue the sampling finds there showed in the armholes). With the jacket he is the man of GTA2's film (turn 1224): dark brown hair, a black jacket.
// The special agent and the Z-Men (turn 1039) are the two pictures of the concept art the sprite has no colours for: the
// first is drawn in the policeman's blue, the other all in black.
void DressHero(int blockBase, int remap, unsigned int outfit, float out[11][3])
{
    if (blockBase == 158 && remap == 25)
    {
        // Weathered, as the concept art has him: lighter and pinker he looked like a wax figure.
        out[2][0] = 0.86f;
        out[2][1] = 0.655f;
        out[2][2] = 0.535f;
        if ((outfit & PortModels3DDraw::kPedJacket) != 0u)
        {
            out[0][0] = 0.80f;
            out[0][1] = 0.78f;
            out[0][2] = 0.73f;
            out[3][0] = 0.170f;
            out[3][1] = 0.120f;
            out[3][2] = 0.080f;
            out[6][0] = out[6][1] = 0.080f;
            out[6][2] = 0.090f;
            memcpy(out[5], out[6], sizeof(out[5]));
        }
        else
        {
            out[0][0] = out[0][1] = out[0][2] = 0.16f;
            out[3][0] = 0.210f;  // the sprite's dark brown (42, 25, 0), lifted as his skin is: as drawn it came out black
            out[3][1] = 0.125f;
            out[3][2] = 0.060f;
        }
        return;
    }
    const auto paint = [&](int slot, float r, float g, float b) {
        out[slot][0] = r;
        out[slot][1] = g;
        out[slot][2] = b;
    };
    if (remap == 26)
    {
        paint(2, 0.80f, 0.585f, 0.455f);  // the undressed body: the sprite's flat pink reads as orange over a whole man
        return;
    }
    if (blockBase == 158 && remap == 0)
    {
        paint(0, 0.085f, 0.100f, 0.165f);
        paint(1, 0.060f, 0.062f, 0.075f);
        paint(3, 0.700f, 0.705f, 0.715f);
        paint(4, 0.050f, 0.048f, 0.048f);
        paint(5, 0.055f, 0.057f, 0.066f);
        paint(6, 0.055f, 0.057f, 0.066f);
        paint(7, 0.045f, 0.045f, 0.050f);
    }
    else if (blockBase != 316 && remap == 8)
    {
        paint(0, 0.780f, 0.780f, 0.770f);
        paint(1, 0.060f, 0.062f, 0.075f);
        paint(4, 0.050f, 0.048f, 0.048f);
        paint(6, 0.060f, 0.062f, 0.075f);
    }
}

// How tall a pedestrian of this sprite type stands, in cells, from the game's own sprite index table: the height
// the type's frames take most often. The drawn shape height of a ped frame is a per-frame number in that table
// (type 3: 0.16 for a body lying on the ground, 0.25 standing, 0.34 mid-jump and in the aim pose), so a model
// scaled from the frame the game happened to be drawing when the body first appeared stood a third taller or
// shorter than the next one — the player was seen growing or shrinking between runs because his first frame
// differed. The colours were already read from frame 0 for the same reason; the size now has its own reference.
float PedReferenceHeight(int spriteType)
{
    if (!gGtx_0x106C)
    {
        return 0.0f;
    }
    int counts[128] = {0};
    int best = 0;
    int bestCount = 0;
    for (int idx = 0; idx < 64; idx++)
    {
        const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(spriteType, static_cast<s16>(idx));
        const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(trueIdx);
        if (!pIndex || pIndex->mHeight == 0 || pIndex->mHeight >= 128)
        {
            continue;
        }
        const int count = ++counts[pIndex->mHeight];
        if (count > bestCount || (count == bestCount && pIndex->mHeight > best))
        {
            best = pIndex->mHeight;
            bestCount = count;
        }
    }
    return best > 0 ? best / 64.0f : 0.0f;
}

// How long the body of this sprite type is, in cells, from the same frame table: the lying frames draw the body on
// the ground at its full length (about 48 px wide in the 64 px cell), while the standing art is foreshortened by the
// top-down view to some 16x18 px. That length is the person's height, and it is what a standing 3D body is scaled
// to: the projected standing art is 0.25 cells vertically, but the body itself is roughly three times that.
float PedBodyLength(int spriteType)
{
    if (!gGtx_0x106C)
    {
        return 0.0f;
    }
    int best = 0;
    for (int idx = 0; idx < 64; idx++)
    {
        const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(spriteType, static_cast<s16>(idx));
        const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(trueIdx);
        if (!pIndex)
        {
            continue;
        }
        int dim = pIndex->mWidth > pIndex->mHeight ? pIndex->mWidth : pIndex->mHeight;
        if (dim > 0 && dim < 128 && dim > best)
        {
            best = dim;
        }
    }
    return best > 0 ? best / 64.0f : 0.0f;
}

// The rig is authored 0.422 tall; the sprite the game draws is a known number of cells, and the model is scaled so
// the two agree, which is what keeps the proportions against the map.
// The sprite block a pedestrian's body is drawn from: the sprite index is the body's base plus the pose's offset,
// the three bodies being 158 sprites apart (`Char::UpdateAnimState`: civilian_0 = 0, character_1 = 158, cop_2 =
// 316). A look (remap) is only meaningful on the body it was painted for — the cop block's remap 0 is the blue
// police uniform and the civilian block's remap 0 a red shirt — so the colours have to be read from the block the
// body is drawn with, not from sprite 0 of the type (which is the civilian block: every cop came out in the
// civilians' clothes).
int PedSpriteBlockBase(int spriteIdx)
{
    if (spriteIdx >= 316)
    {
        return 316;
    }
    if (spriteIdx >= 158)
    {
        return 158;
    }
    return 0;
}

// `spriteIdx` any frame of the body's block, `remap` as Sprite::mRemap; `pShape` may be null.
void ReadPedLook(int spriteType, int spriteIdx, int palette, int remap, const SpriteShape* pShape, PedLook* pLook)
{
    // The sprite index (mTypeSpriteIdx) changes with every animation frame, so it is deliberately not part of the key:
    // the size and the colours are read once per pedestrian type, and the model keeps them. The body's block is part
    // of the key: the three blocks have palettes of their own.
    const int blockBase = PedSpriteBlockBase(static_cast<int>(spriteIdx));
    // The player's CHARACTER is part of it too, so a change in the menu shows at once.
    const bool jacket = blockBase == 158 && remap == 25 && PortSettings::HeroJacket();
    const int key = (static_cast<int>(spriteType) << 20) ^ (jacket ? 1 << 19 : 0) ^ (blockBase << 10) ^
                    (static_cast<int>(palette) << 6) ^ ((static_cast<int>(remap) + 1) & 0x3F);
    if (FRAME_ENV("REG2_3D_PEDSCALEDBG"))
    {
        // The frame the body happened to be on, against the reference the scale is taken from, plus every frame's own
        // drawn height of the type so the spread can be checked: the numbers PedReferenceHeight picks the mode of.
        static bool sDumped;
        const int type = static_cast<int>(spriteType);
        if (!sDumped)
        {
            sDumped = true;
            // Every type around a pedestrian, so a run that only ever sees the player still shows the whole spread.
            LogLine("[pedscale] reference heights by sprite type:");
            for (int t = 0; t < 12; t++)
            {
                LogLine(" %d:%.2f", t, PedReferenceHeight(t));
            }
            LogLine("\n[pedscale] type %d: reference %.3f cells, frames", type, PedReferenceHeight(type));
            for (int idx = 0; idx < 40; idx++)
            {
                const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(type, static_cast<s16>(idx));
                const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(trueIdx);
                LogLine(" %d:%.2f", idx, pIndex ? pIndex->mHeight / 64.0f : 0.0f);
            }
            LogLine("\n");
        }
    }
    {
        std::unordered_map<int, PedLook>::const_iterator it = sPedLooks.find(key);
        if (it != sPedLooks.end() && it->second.mValid)
        {
            *pLook = it->second;
            return;
        }
    }
    pLook->mValid = false;
    pLook->mOutfit = 0u;
    pLook->mHair = nullptr;
    pLook->mBeard = nullptr;
    pLook->mFace = nullptr;
    // The fallback is a pedestrian-sized body, not a doubled one: a missing visual shape must not make the character
    // tower over the street.
    pLook->mScale = 0.6f;
    for (int i = 0; i < 11; i++)
    {
        pLook->mColours[i][0] = 0.72f;
        pLook->mColours[i][1] = 0.72f;
        pLook->mColours[i][2] = 0.75f;
    }
    if (!gTextureCache_15D8)
    {
        return;
    }
    const STexture* pTexture = gTextureCache_15D8->GetSpriteTexture(spriteType, spriteIdx,
                                                                   palette, remap);
    if (!pTexture)
    {
        return;
    }
    // Size: the body's own length from the frame table (the lying frames draw it flat on the ground, un-foreshortened:
    // see PedBodyLength). The rig is authored 0.422 tall, so the scale makes the 3D body that many cells tall.
    {
        float cells = PedBodyLength(static_cast<int>(spriteType));
        if (cells <= 0.05f && pShape)
        {
            const float w = ToF(pShape->mWidth);
            const float h = ToF(pShape->mHeight);
            cells = w > h ? w : h;
        }
        if (cells > 0.05f)
        {
            pLook->mScale = cells / 0.422f;
            // The guard: a body stands between 0.35 and 0.55 of a cell in the street (the lying sprite is about
            // 0.44 cells long: 28 px in the 64 px cell). Anything outside means a wrong reference or a model authored
            // at another scale.
            const float world = 0.422f * pLook->mScale;
            if (world < 0.35f || world > 0.55f)
            {
                static bool sWarned;
                if (!sWarned)
                {
                    sWarned = true;
                    LogLine("[render3d] ped scale off: type %d reference %.3f cells -> %.3f of a cell tall (expected "
                            "0.35..0.55)\n",
                            static_cast<int>(spriteType), cells, world);
                }
            }
        }
    }
    if (getenv("REG2_3D_PEDDBG"))
    {
        // The sprite itself, as a PPM: where the head, the torso and the legs sit in it decides which part of the
        // sprite each material is coloured from.
        char ppmName[64];
        snprintf(ppmName, sizeof(ppmName), "ped_sprite_%dx%d_t%d_%d.ppm", pTexture->field_E_width,
                 pTexture->field_10_height, static_cast<int>(spriteType),
                 static_cast<int>(spriteIdx));
        if (FILE* pPpm = fopen(ppmName, "wb"))
        {
            const int w = pTexture->field_E_width;
            const int h = pTexture->field_10_height;
            fprintf(pPpm, "P6\n%d %d\n255\n", w, h);
            for (int y = 0; y < h; y++)
            {
                for (int x = 0; x < w; x++)
                {
                    const unsigned int c = SpritePixel(pTexture, x, y);
                    const unsigned char rgb[3] = {static_cast<unsigned char>(c & 0xFF),
                                                  static_cast<unsigned char>((c >> 8) & 0xFF),
                                                  static_cast<unsigned char>((c >> 16) & 0xFF)};
                    fwrite(rgb, 1, 3, pPpm);
                }
            }
            fclose(pPpm);
        }
        const PalEntry* pPal = reinterpret_cast<const PalEntry*>(pTexture->field_18_pPaltData);
        const u8 centre = pTexture->field_14_original_pixel_data_ptr[(pTexture->field_10_height / 2) * 256 +
                                                                    pTexture->field_E_width / 2];
        fprintf(stderr, "[peddbg] idx %d raw %04x rgba0 %08x rgba1 %08x pal0 %08x/%08x pal1 %08x/%08x\n", centre,
                pPal->mRaw[centre], pPal->mRgba[0][centre], pPal->mRgba[1][centre], pPal->mRgba[0][0], pPal->mRaw[0],
                pPal->mRgba[0][1], pPal->mRaw[1]);
    }
    // Colours: the sprite art is drawn turned with the character (eight directions, eight frames each), so a band of
    // rows is the head on one frame and the legs on the next — the old sampler read the green hands as skin on a
    // third of the pedestrians and the outline as hair on another third. Frame 0 **of the body's own block** with
    // the same palette and remap is always the same body seen from the same side, and the clothes live in the
    // palette, so the colours are read there once and worn for good; the size still comes from the frame the game is
    // drawing.
    const PortPedLooks::Look look = PortPedLooks::Of(blockBase, static_cast<int>(remap), jacket);
    pLook->mOutfit = look.mOutfit;
    pLook->mHair = look.mHair;
    pLook->mBeard = look.mBeard;
    pLook->mFace = look.mFace;
    pLook->mWomen = PortPedLooks::WomenIn(blockBase, static_cast<int>(remap));
    const STexture* pLookTexture = pTexture;
    if (const STexture* pBase = gTextureCache_15D8->GetSpriteTexture(spriteType,
                                                                   static_cast<u16>(blockBase), palette,
                                                                   remap))
    {
        pLookTexture = pBase;
    }
    int found = SamplePedColours(pLookTexture, blockBase, pLook->mColours, &pLook->mOutfit);
    if (blockBase == 158 && static_cast<int>(remap) == 25 && jacket)
    {
        pLook->mOutfit = look.mOutfit; // the sprite's arms are bare, the film's jacket has long sleeves (turn 1224)
    }
    DressHero(blockBase, static_cast<int>(remap), pLook->mOutfit, pLook->mColours);
    pLook->mValid = found > 0;
    if (pLook->mValid)
    {
        sPedLooks[key] = *pLook;
    }
    // The colours as RRGGBB, in the order of Instance's slots: a line that fits a screen.
    char colours[11 * 7 + 1];
    for (int i = 0; i < 11; i++)
    {
        const auto byte = [&](int c) { return static_cast<unsigned int>(Clamp01(pLook->mColours[i][c]) * 255.0f + 0.5f); };
        snprintf(colours + i * 7, 8, "%02x%02x%02x ", byte(0), byte(1), byte(2));
    }
    LogLine("[render3d] ped look: block %3d remap %2d %-18s outfit %08x, scale %.2f, %d/9 parts, tex %dx%d, colours %s\n", blockBase,
            static_cast<int>(remap), look.mName[0] ? look.mName : "-", pLook->mOutfit, pLook->mScale, found, pTexture->field_E_width,
            pTexture->field_10_height, colours);
}

// The palette a person's look goes by. The game draws the special agents (Police.cpp: the crews and the roadblocks of the
// fifth head) in the Zaibatsu's black; the look tells them apart, under the palette of the FBI crew the game never uses.
int PedLookRemap(const Ped* pPed)
{
    const int remap = pPed->get_remap();
    const bool agent = pPed->mGraphicType == ped_graphic_type::character_1 && remap == ped_remap_enum::ped_remap_zaibatsu &&
                       (pPed->get_occupation() == ped_ocupation_enum::fbi ||
                        pPed->get_occupation() == ped_ocupation_enum::roadblock_cop_37);
    return agent ? static_cast<int>(ped_remap_enum::ped_remap_blue_police) : remap;
}

// The shape of the weapon in a hand, a weapon_type. The special agent of the concept art carries two big pistols: they
// stand for the silenced machine pistol the game gives him. Only the picture; the weapon stays the game's.
int HeldShape(int type, unsigned int outfit)
{
    return type == weapon_type::silence_smg && (outfit & PortModels3DDraw::kPedLongCoat) ? weapon_type::dual_pistol : type;
}

// A body whose one-barrelled weapon is drawn as two pistols (HeldShape) fires them in turn: every new muzzle flash is at
// the other hand. One table for the bodies, one for the flashes, which keep their hand while they last.
struct GunHand
{
    const void* mKey;
    int mLastFrame;
    int mPicture; // of a flash: the particle's picture, which only counts up
    bool mLeft;
};
GunHand sTwoGuns[kKeptStates];
GunHand sFlashHands[kKeptStates];

// Is this flash at the left hand? `pFlash` the particle's sprite, `pShooter` the body's.
bool FlashAtLeft(const void* pFlash, const void* pShooter, int picture)
{
    GunHand* pGuns = nullptr;
    for (GunHand& guns : sTwoGuns)
    {
        if (pShooter && guns.mKey == pShooter && sFrameCounter - guns.mLastFrame <= 3)
        {
            pGuns = &guns;
        }
    }
    // PLAN-VR: the player's own pair in the headset, where each hand fires its gun (PortVRPlay::TwoGuns).
    const Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : nullptr;
    const bool own = !pGuns && PortVR::Running() && pPlayer && pPlayer->mPlayerPed && pPlayer->mPlayerPed->GetSprite() == pShooter;
    if (!pGuns && !own)
    {
        return false;
    }
    GunHand& flash = KeptState(sFlashHands, pFlash);
    if (!flash.mLastFrame || sFrameCounter - flash.mLastFrame > 2 || picture < flash.mPicture)
    {
        if (own)
        {
            flash.mLeft = PortVRPlay::TakeFlash() == 0;
        }
        else
        {
            pGuns->mLeft = !pGuns->mLeft;
            flash.mLeft = pGuns->mLeft;
        }
    }
    flash.mLastFrame = sFrameCounter;
    flash.mPicture = picture;
    return flash.mLeft;
}

void ReadPedLook(Sprite* pSprite, PedLook* pLook)
{
    // The electric shock's pictures of the skeleton are drawn in their own palette; the clothes stay the person's.
    const Char* pChar = pSprite->AsCharB4();
    const bool shocked = pChar && pChar->mAnimationState == Char_Anim_state::Electrocuted_17 && pChar->mpPed &&
                         pChar->mpPed->get_remap() > -1;
    ReadPedLook(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx,
                shocked ? static_cast<int>(palette_types_enum::ped_remaps_4) : static_cast<int>(pSprite->mPaletteType),
                pChar && pChar->mpPed && pSprite->mRemap == ped_remap_enum::ped_remap_zaibatsu ? PedLookRemap(pChar->mpPed)
                                                                                              : pSprite->mRemap,
                pSprite->mpVisualShape, pLook);
}

// The level's blocks, through MapRenderer itself: every block and every level goes through RenderBlockAt, whose
// triangles world3d stores instead of drawing. The pass over the blocks lives in world3d_bake.cpp, the one file that
// can include MapRenderer's headers next to the game's own.
// REG2_3D_CARDBG=<file>: the game's whole car table as JSON, for tools/regen_cars.py. It holds what a model cannot
// guess: the sprite its eight rotation frames start at, the footprint in pixels, the wheel and window offsets along
// the body, and the flags (truck cab, trailer, heavy). Measured from the data the game loaded. `num_doors` sits
// after the variable-length remap[] list, so it is read through its offset, as the table's loader does.
void DumpCarInfo(const char* pPath)
{
    if (!gGtx_0x106C)
    {
        return;
    }
    FILE* pFile = fopen(pPath, "w");
    if (!pFile)
    {
        LogLine("[render3d] car info: cannot write %s\n", pPath);
        return;
    }
    // The table is indexed by car_model_enum (0..86, with 9/15/20/43 unused): get_number_of_cars() is the number of
    // records (83), not the highest model id, so looping to it dropped the last four vehicles (Furore GT 83, Special
    // Agent Car 84, Hot Dog Dummy 4 85, Karma Bus 86).
    const int count = gGtx_0x106C->get_number_of_cars();
    const int modelMax = 87; // car_model_enum::none
    bool first = true;
    fprintf(pFile, "{\"cars\":[");
    for (int i = 0; i < modelMax; i++)
    {
        const car_info* pInfo = gGtx_0x106C->get_car_info_4BF1F0(static_cast<u8>(i));
        if (!pInfo)
        {
            continue;
        }
        const int doors = *(reinterpret_cast<const unsigned char*>(pInfo) + pInfo->num_remaps + 0xE);
        // Where the game puts a passenger at this car's doors: [count][door_info{rx, ry}...] right after the door
        // count, in pixels from the car's centre (x right, y towards the front). The model builder hangs the door
        // panels there, so a door that opens in the 3D view opens where the game lets a pedestrian in.
        const unsigned char* pDoorData = gGtx_0x106C->get_car_door_data(static_cast<u8>(i));
        char doorText[256];
        doorText[0] = '\0';
        if (pDoorData)
        {
            const int doorCount = pDoorData[0];
            size_t used = 0;
            for (int d = 0; d < doorCount && used + 16 < sizeof(doorText); d++)
            {
                const s8 rx = static_cast<s8>(pDoorData[1 + d * 2]);
                const s8 ry = static_cast<s8>(pDoorData[2 + d * 2]);
                used += static_cast<size_t>(snprintf(doorText + used, sizeof(doorText) - used, "%s[%d,%d]",
                                                     d ? "," : "", rx, ry));
            }
        }
        // The lamps' pixels, straight from the deltas the game draws them from (delta 6 is the lit headlight, the
        // second call is its mirrored side).
        s8 lpx[2] = {0, 0}, lpy[2] = {0, 0};
        int haveLamp[2] = {0, 0};
        for (int side = 0; side < 2; side++)
        {
            haveLamp[side] = PortLights::LampPixel(pInfo->sprite, 6, side == 1, lpx[side], lpy[side]) ? 1 : 0;
        }
        fprintf(pFile,
                "%s\n {\"lamp_px\": [[%d,%d,%d],[%d,%d,%d]], \"car\": %d, \"sprite\": %d, \"w\": %d, \"h\": %d, "
                "\"model\": %d, \"passengers\": %d, "
                "\"wreck\": %d, \"rating\": %d, \"front_wheel\": %d, \"rear_wheel\": %d, "
                "\"front_window\": %d, \"rear_window\": %d, \"doors\": %d, \"remaps\": %d, "
                "\"flags\": %d, \"flags2\": %d, \"door_px\": [%s]}",
                first ? "" : ",", haveLamp[0], lpx[0], lpy[0], haveLamp[1], lpx[1], lpy[1], i, pInfo->sprite,
                pInfo->w, pInfo->h, pInfo->model, pInfo->passengers,
                pInfo->wreck, pInfo->rating, pInfo->front_wheel_offset, pInfo->rear_wheel_offset,
                pInfo->front_window_offset, pInfo->rear_window_offset, doors, pInfo->num_remaps, pInfo->info_flags,
                pInfo->info_flags_2, doorText);
        first = false;
    }
    fprintf(pFile, "\n]}\n");
    fclose(pFile);
    LogLine("[render3d] car info: %d cars written to %s\n", count, pPath);
}

// The test API's `rebake`: the next bake is one of the whole level.
bool sWholeBake;

// A script changed some blocks (a building blown up in a mission): only the areas of the level they lie in are baked
// again, a few milliseconds where the whole level takes a third of a second of one frame. False when the change is too
// wide or of a kind the rest of the level goes by; it is baked whole then.
bool PatchWorld()
{
    if (sWholeBake || !PortWorld3D::CanPatch() || getenv("REG2_3D_NOPATCH") || getenv("REG2_3D_KERB"))
    {
        return false;
    }
    const Uint64 t0 = SDL_GetTicksNS();
    const int shift = PortWorld3D::ClusterShift();
    std::vector<int> areas, columns;
    if (!PortWorldBake::ChangedAreas(shift, &areas, &columns) ||
        areas.size() * 4 > (static_cast<size_t>(256 >> shift) * static_cast<size_t>(256 >> shift)))
    {
        return false;
    }
    if (areas.empty())
    {
        return true;
    }
    if (!PortWorldBake::Bake(&areas, shift, &columns))
    {
        return false;
    }
    const Uint64 t1 = SDL_GetTicksNS();
    if (!PortWorld3D::Patch(PortPass3D::Funcs(), LoadTilePixels, areas))
    {
        return false;
    }
    LogLine("[stream] patch: %d columns in %d areas, bake %.1f ms, build %.1f ms\n", static_cast<int>(columns.size()),
            static_cast<int>(areas.size()), static_cast<double>(t1 - t0) * 1e-6,
            static_cast<double>(SDL_GetTicksNS() - t1) * 1e-6);
    return true;
}

void BakeWorld()
{
    if (sWorldFailed)
    {
        return;
    }
    const unsigned int edits = PortWorldBake::Edits();
    if (edits != sLastEdits)
    {
        if (sLastEdits == sBakedEdits)
        {
            sFirstEditStep = PortFrameLoop::StepCount();
        }
        sLastEdits = edits;
        sLastEditStep = PortFrameLoop::StepCount();
    }
    if (sWorldBaked)
    {
        // Turn 786/797: the RENDERER option changed between OpenGL and Vulkan, or the Vulkan world pass needs the
        // level baked again (its GPU cache was dropped after the CPU copies went). Picking Vulkan, or needing a bake
        // under it, re-bakes the level so the bake fills the copies (Reset(true) with no retained data drops the
        // tiles and their GL copies too, and the bake uploads the GPU objects again); going back to OpenGL frees them.
        // VulkanWorldReady is "the CPU copies are held, or the Vulkan pass already uploaded them from this bake" —
        // the copies are dropped once uploaded (PortWorld3D::MarkVulkanUploaded), so this does not re-bake each frame
        // in Vulkan mode.
        const bool retainNow = PortOptions3D::VulkanRetain();
        if (retainNow && !PortWorld3D::VulkanWorldReady())
        {
            PortWorld3D::Reset(true);
            sWorldBaked = false;
        }
        else if (!retainNow && PortWorld3D::VulkanWorldReady())
        {
            PortWorld3D::ReleaseRetained();
        }
    }
    if (sWorldBaked)
    {
        if (PortWorldBake::ShowTiles())
        {
            InvalidateWorldShadows();
        }
        // A script changes its blocks one after the other, dozens in a row: one new bake after the last. A longer run
        // (a building that sinks) shows every fourth step on the way, as long as patches do; once it needed the whole
        // level baked, the rest of it waits for its last change.
        const u32 step = PortFrameLoop::StepCount();
        const bool lastEdit = step - sLastEditStep >= 4;
        if (edits == sBakedEdits || (!lastEdit && (sWaitForLastEdit || step - sFirstEditStep < 4)))
        {
            return;
        }
        sWaitForLastEdit = false;
        if (sWholeBake)
        {
            PortAmbientOcclusion::ReadAgain();
        }
        PortAmbientOcclusion::BlocksChanged();
        sWorldEdits++;
        if (PatchWorld())
        {
            sBakedEdits = edits;
            InvalidateWorldShadows();
            return;
        }
        sWholeBake = false;
        sWaitForLastEdit = !lastEdit;
        PortWorld3D::Reset(true);
        sWorldBaked = false;
    }
    // Turn 884: the level load's wall time per phase — the bake (the capture walk over the map), the world build
    // (shader, tile textures, vertices; its own phase line comes from PortWorld3D::Build) and the pause menu's map.
    // A level load is the longest thing the 3D view ever does in one frame; these numbers say what can be streamed
    // and what can only be moved.
    const Uint64 streamT0 = SDL_GetTicksNS();
    if (!PortWorldBake::Bake())
    {
        return;
    }
    const Uint64 streamT1 = SDL_GetTicksNS();
    sWorldBaked = PortWorld3D::Build(PortPass3D::Funcs(), LoadTilePixels);
    const Uint64 streamT2 = SDL_GetTicksNS();
    sWorldFailed = !sWorldBaked;
    sBakedEdits = edits;
    InvalidateWorldShadows();
    LogLine("[render3d] world baked: %d triangles, %d tiles\n", PortWorld3D::Triangles(), PortWorld3D::TileCount());
    // reG2-3D (turn 778): the pause menu's MAP picture is the world just baked, seen straight from above.
    if (sWorldBaked)
    {
        PortMinimap::BuildWorldMap();
    }
    const Uint64 streamT3 = SDL_GetTicksNS();
    LogLine("[stream] level: bake %.1f ms, world build %.1f ms, minimap %.1f ms (total %.1f ms)\n",
            static_cast<double>(streamT1 - streamT0) * 1e-6, static_cast<double>(streamT2 - streamT1) * 1e-6,
            static_cast<double>(streamT3 - streamT2) * 1e-6, static_cast<double>(streamT3 - streamT0) * 1e-6);
}
} // namespace

// reG2-3D (turn 778): one game tile's pixels for the flat map (minimap_data.cpp's BuildWorldMap), copied out of the
// loader the world bake uses so the map reads the very art the 3D view draws.
bool TilePixels(const void* pTexture, const unsigned int** ppPixels, int* pWidth, int* pHeight)
{
    PortWorld3D::TileSource source = {nullptr, 0, 0};
    if (!ppPixels || !pWidth || !pHeight || !LoadTilePixels(pTexture, &source) || !source.mPixels)
    {
        return false;
    }
    *ppPixels = source.mPixels;
    *pWidth = source.mWidth;
    *pHeight = source.mHeight;
    return true;
}

void Load(const char* pGameFolder)
{
    // The addons are looked for rather than assumed: whatever REG2_3D_ADDONS names, the game folder (which the port
    // enters), the executable's own folder and the folders above. A shortcut, a launch from the data folder and a
    // launch from the per-user folder all have to find them, because the 3D view is the models. The folders above come
    // last: another copy of the game there, an older one too, has models of its own.
    int roots = 0;
    const char* candidates[8];
    if (const char* pEnv = getenv("REG2_3D_ADDONS"))
    {
        candidates[roots++] = pEnv;
    }
    candidates[roots++] = ".";
    if (pGameFolder && pGameFolder[0])
    {
        candidates[roots++] = pGameFolder;
    }
    static char base[1024];
    if (const char* pBase = SDL_GetBasePath())
    {
        snprintf(base, sizeof(base), "%s", pBase);
        candidates[roots++] = base;
    }
    candidates[roots++] = "..";
    candidates[roots++] = "../..";
    // The asset pack beside the binary (asset_pack.hpp) before any folder, unless REG2_3D_ADDONS names one: a loose
    // assets folder left from an older version must not win over the pack this binary was built with.
    if (!getenv("REG2_3D_ADDONS") && PortAssetPack::Available())
    {
        const int found = PortModels3D::LoadFromPack();
        LogLine("[render3d] asset pack %s: %d models\n", PortAssetPack::Path(), found);
    }
    if (PortAssetPack::Damaged() != 0)
    {
        // Loud, once: the player has a broken download or a failing disk, and what is missing would look like bugs.
        char text[768];
        if (PortAssetPack::Damaged() < 0)
        {
            snprintf(text, sizeof(text),
                     "The game's assets file is damaged and cannot be used:\n%s\n\nThe 3D models, fonts and sounds will be "
                     "missing. Download the game again and replace the whole folder.",
                     PortAssetPack::Path());
        }
        else
        {
            snprintf(text, sizeof(text),
                     "%d file(s) in the game's assets file are damaged:\n%s\n\nSome 3D models, fonts or sounds will be "
                     "missing. Download the game again and replace the whole folder.",
                     PortAssetPack::Damaged(), PortAssetPack::Path());
        }
        LogLine("[render3d] %s\n", text);
        // Not in a hidden test run: nobody is there to close the box.
        if (!port_NoMessageBox() && !getenv("REG2_3D_HIDDEN"))
        {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "reG2-3D", text, NULL);
        }
    }
    for (int i = 0; i < roots && PortModels3D::Count() <= 0; i++)
    {
        const int found = PortModels3D::SearchAndLoad(candidates[i], 3);
        if (found > 0)
        {
            LogLine("[render3d] addons found from %s: %d models\n", candidates[i], found);
        }
    }
    sLoaded = PortModels3D::Count() > 0;
    if (!sLoaded)
    {
        // No models at all: the sprites stand in, so the layer still goes away and nothing turns invisible or leaves
        // its 2D shadow behind. The line is loud on purpose: this is a missing folder, not a mode.
        PortModels3DDraw::SetSpritesInsteadOfModels(true);
        LogLine("[render3d] no models under any addons folder: sprite stand-ins (set REG2_3D_ADDONS=<addons folder>)\n");
    }
    LogLine("[render3d] models: %d from %s; sprite stand-ins %s\n", PortModels3D::Count(),
            PortModels3D::AddonsDirectory() ? PortModels3D::AddonsDirectory() : "(none)",
            PortModels3DDraw::SpritesInsteadOfModels() ? "yes" : "no");
    // Every vehicle in the game's car table must have its model: a missing file would otherwise only show up as a
    // sprite billboard in traffic, which is hard to name from a screenshot. The missing ids go in the log.
    if (sLoaded && gGtx_0x106C)
    {
        int inTable = 0;
        int missing = 0;
        char missingIds[256];
        missingIds[0] = 0;
        for (int i = 0; i < car_model_enum::none; i++)
        {
            if (!gGtx_0x106C->get_car_info_4BF1F0(static_cast<u8>(i)))
            {
                continue;
            }
            inTable++;
            if (PortModels3D::FindCar(i) < 0)
            {
                missing++;
                if (missing <= 16)
                {
                    char one[16];
                    snprintf(one, sizeof(one), "%s%d", missing == 1 ? "" : ",", i);
                    strncat(missingIds, one, sizeof(missingIds) - strlen(missingIds) - 1);
                }
            }
        }
        LogLine("[render3d] car models: %d vehicles in the table, %d without a model%s%s\n", inTable, missing,
                missing ? ": " : "", missingIds);
    }
}

// Turn 939: the addons' models and the lines that report them — what the first 3D frame of a level used to load,
// now read from the level's preload (PreloadLevel) while the loading picture is still up. Once per process: the
// addons' folder does not change between levels.
void EnsureModelsLoaded()
{
    if (sTried)
    {
        return;
    }
    sTried = true;
    Load(".");
    // The test build: sprites stand in for the models. REG2_3D_SPRITES switches it on in any build.
    if (getenv("REG2_3D_SPRITES") || getenv("REG2_3D_TOPDOWN3D"))
    {
        PortModels3DDraw::SetSpritesInsteadOfModels(true);
    }
    PortModels3DDraw::SetSpriteLoader(LoadSpritePixels);
    if (const char* pDump = getenv("REG2_3D_DUMPATLAS"))
    {
        DumpAtlases(pDump);
    }
    if (const char* pCars = FRAME_ENV("REG2_3D_CARDBG"))
    {
        DumpCarInfo(pCars);
    }
    LogLine("[render3d] reG2-3D build %s %s\n", __DATE__, __TIME__);
    // The keys the game itself will read for driving, so "A turns right" can be settled from the log rather than
    // by guessing: 0 forward, 1 back, 2 left, 3 right (DirectInput codes: 0xC8 up, 0xCB left...).
    LogLine("[render3d] drive keys: forward 0x%02X back 0x%02X left 0x%02X right 0x%02X\n",
            static_cast<unsigned>(port_ControlKey(0)), static_cast<unsigned>(port_ControlKey(1)),
            static_cast<unsigned>(port_ControlKey(2)), static_cast<unsigned>(port_ControlKey(3)));
    LogLine("[render3d] drive alt keys: forward 0x%02X back 0x%02X left 0x%02X right 0x%02X\n",
            static_cast<unsigned>(port_AltControlKey(0)), static_cast<unsigned>(port_AltControlKey(1)),
            static_cast<unsigned>(port_AltControlKey(2)), static_cast<unsigned>(port_AltControlKey(3)));
}

// reG2-3D (turn 939): the level's one-time 3D preparation, run from the loading screen (PortLoading::Finish) once
// the map has booted. The first frame of a level used to carry all of it — the addons' models, the bake of the
// map (the world build and the pause menu's map) and the top-down view's sun map — about a second of one frame,
// with the game already running and the loading picture gone. Nothing here draws to the screen: the loading picture
// stays up while it runs, and the frame that starts the level draws only.
// Whether the level will start in the 3D view: PollToggle's own answer before the first frame has run (the option,
// then the environment overrides a test run starts with).
bool View3DAtBoot()
{
    const char* pEnv = getenv("REG2_3D_TPP");
    if (pEnv && pEnv[0])
    {
        return pEnv[0] == '1';
    }
    if (getenv("REG2_3D_SELFTEST") || getenv("REG2_3D_TOPDOWN3D"))
    {
        return true;
    }
    return PortOptions3D::View3DEnabled();
}

// reG2-3D (turn 939): the level's one-time 3D preparation, run from the loading screen (PortLoading::Finish) once
// the map has booted. The first frame of a level used to carry all of it — the addons' models, the bake of the
// map (the world build and the pause menu's map) and the top-down view's sun map — about a second of one frame,
// with the game already running and the loading picture gone. Nothing here draws to the screen: the loading picture
// stays up while it runs, and the frame that starts the level draws only.
void PreloadLevel()
{
    // REG2_3D_NOPRELOAD=1: the A/B switch — the level's preparation stays in its first frame, as it was.
    if (getenv("REG2_3D_NOPRELOAD"))
    {
        return;
    }
    if (!gGame_0x40 || !gGame_0x40->mDrawPlayer)
    {
        return;
    }
    const bool tpp = sView3DOn >= 0 ? sView3DOn == 1 : View3DAtBoot();
    // The classic lighting in the 2D view draws the game's own frame: no 3D layer, nothing to prepare.
    if (!PortLighting::Modern() && !tpp)
    {
        return;
    }
    // The renderer's 3D target and programs: Ensure makes them (they exist by now from the boot's prewarm) and
    // says no when there is no renderer or no frame to draw into yet.
    GLRenderer* pRenderer = PortPass3D::Renderer();
    if (!pRenderer || !PortPass3D::Ensure(pRenderer))
    {
        return;
    }
    const Uint64 startNs = SDL_GetTicksNS();
    // The bake runs the game's own block renderer, which reads the camera's place and screen scale off gViewCamera:
    // Game::Draw sets it at the top of every frame, and the first frame has not run yet.
    gViewCamera = &gGame_0x40->mDrawPlayer->mViewCamera;
    EnsureModelsLoaded();
    const Uint64 modelsNs = SDL_GetTicksNS();
    PortModels3DDraw::PrepareAhead();
    BakeWorld();
    const Uint64 bakeNs = SDL_GetTicksNS();
    // The programs and the atlases the 3D pass draws the models and the sprites with: PortModels3DDraw::Ensure
    // builds the model program only once the addons' models are in, hence the load above comes first.
    PortModels3DDraw::Ensure(PortPass3D::Funcs());
    PortModels3DDraw::FinishAhead(PortPass3D::Funcs());
    const Uint64 programsNs = SDL_GetTicksNS();
    // The top-down view's own lighting pass: the sun's map, which is the Vulkan shadow shot on the Vulkan path. It
    // is what the game's renderer would run at the start of its first scene, so it runs here with the same state the
    // frame will see — and the frame finds the map already made for that box and that sun. The 3D view draws its
    // own shadow maps instead.
    if (!tpp)
    {
        TopDownLighting();
    }
    const Uint64 sunNs = SDL_GetTicksNS();
    LogLine("[stream] preload %.1f ms: models %.1f, bake %.1f, programs %.1f, sun map %.1f\n",
            static_cast<double>(sunNs - startNs) * 1e-6, static_cast<double>(modelsNs - startNs) * 1e-6,
            static_cast<double>(bakeNs - modelsNs) * 1e-6, static_cast<double>(programsNs - bakeNs) * 1e-6,
            static_cast<double>(sunNs - programsNs) * 1e-6);
}

bool Available()
{
    return sLoaded;
}

void AddLook(float yaw, float pitch)
{
    sTouchLookX += yaw;
    sTouchLookY += pitch;
}

bool Has3DView()
{
    return !Broken3D();
}

bool TppActive()
{
    return sTppOn;
}

static const StepView* spStep; // a replay's step: the recorded view (EnterStep)

// reG2-3D (turn 779): the 3D view's aiming mode (frame3d.hpp): on foot, in game, the AIM control held. REG2_3D_NOAIM
// keeps it off for an A/B measurement; REG2_3D_FORCEAIM holds it for a headless run that cannot press a button (the
// whole mode, the aim camera and reticle included, and the body's aim stance of turn 785).
bool TppAiming()
{
    if (spStep)
    {
        return spStep->mAiming;
    }
    if (!sTppOn || !gGame_0x40 || PortPauseMenu::IsOpen() || getenv("REG2_3D_NOAIM"))
    {
        return false;
    }
    Player* pPlayer = gGame_0x40->mDrawPlayer;
    Ped* pPed = pPlayer ? pPlayer->GetCameraModePed() : nullptr;
    if (!pPed || pPed->get_car())
    {
        return false;
    }
    float stick[2];
    if (sVrView == PortVRPlay::kViewAbove && PortVRPlay::AimStick(stick))
    {
        return true; // the right stick points
    }
    // First person on foot is the aiming mode all the time: the body faces where the view looks, the keys strafe, the
    // reticle shows and the weapon is held up.
    return port_AimHeld() || getenv("REG2_3D_FORCEAIM") != nullptr || (sEyeView && !sTopDownAudit && !sTopDownGamePose);
}

bool PairLoose()
{
    if (spStep)
    {
        return spStep->mLoose;
    }
    if (!sTppOn || (PortVR::Running() && EyeViewNow()))
    {
        return false;
    }
    static const bool sForced = getenv("REG2_3D_FORCEAIM") != nullptr;
    return EyeViewNow() ? !port_AimHeld() && !sForced : !TppAiming();
}

bool ThroughSights()
{
    // Turn 1171: between the paired pistols there is only the reticle to go by.
    return sSights > 0.35f && EyeViewNow() && sSightsGun != weapon_type::dual_pistol;
}

bool TopDown3D()
{
    return sTopDown3D;
}

bool SpriteLook()
{
    return sSpriteLook;
}

float ViewBoundsReach()
{
    if (spStep)
    {
        return PortOpening::Boxed() ? 0.0f : spStep->mReach;
    }
    if (!sTppOn || PortReplaying() || !sWorldBaked || !PortWorld3D::HasGeometry() || !PortPass3D::Ready() ||
        PortWorld3D::Capturing() || FRAME_ENV("REG2_3D_DRAW2D"))
    {
        return 0.0f;
    }
    // A level's opening is played with the original's box
    if (PortOpening::Boxed())
    {
        return 0.0f;
    }
    const char* pCells = getenv("REG2_3D_VIEWBOX");
    const float cells = pCells && *pCells ? static_cast<float>(atof(pCells)) : 18.0f;
    return cells > 0.0f ? cells : 0.0f;
}

bool SkipsWorld2D()
{
    // The bake's capture reads the tiles the game draws, so it is never skipped; REG2_3D_DRAW2D=1 keeps the 2D
    // picture for a measurement of what the skip saves (see REG2_3D_PROF in frame_loop.cpp). Turn 355 / 486: the
    // top-down view is drawn by the 3D pipeline in both back-ends, so the game's tiles are skipped there too — only
    // while the 3D world and pass are really there to replace them (otherwise the classic 2D frame stays).
    const bool topDown = sTopDown3D && sWorldBaked && PortWorld3D::HasGeometry() && PortPass3D::Ready();
    return (sTppOn || topDown) && !PortWorld3D::Capturing() && !FRAME_ENV("REG2_3D_DRAW2D");
}

void SetView3D(bool on)
{
    // The GAME menu switch has no camera dive: the veil is what covers the swap of the two pictures there.
    if (sView3DOn >= 0 && ((sView3DOn == 1) != on))
    {
        sVeilAfter = 1.0f;
        // Land the view change's clock on the chosen view's own end pose: a swoop left at 0 (a climb back to 2D
        // that was interrupted) would otherwise hold the 3D camera in the top-down pose and the dissolve on sprites.
        sSwoop = on ? 1.0f : 0.0f;
        sSwoopDir = 0;
        sSnapYaw = on;
        sViewReady = false;
    }
    sView3DOn = on ? 1 : 0;
    // reG2-3D (turn 858): a train ride holds the top-down view whatever the setting says; the setting takes effect
    // when the player gets off (PollToggle).
    if (sRide)
    {
        sSwoop = 0.0f;
        sSwoopDir = 0;
        sRideTopDown = true;
    }
    sTppOn = sView3DOn == 1 && !sRideTopDown && !Broken3D();
}

float ViewTransitionVeil()
{
    // REG2_3D_VEIL=<0..1>: measurement override — 0 turns the veil off (the drawings and shots are the plain
    // frames), any other value holds it at that strength so the look can be judged on one hidden frame.
    if (const char* pVeil = getenv("REG2_3D_VEIL"))
    {
        const float v = static_cast<float>(atof(pVeil));
        return v <= 0.0f ? 0.0f : (v >= 1.0f ? 1.0f : v);
    }
    if (!gGame_0x40)
    {
        return 0.0f; // its clocks run with a level's frames: over the start menu it would never lift
    }
    float before = 0.0f;
    if (sSwoopDir < 0)
    {
        // Climbing back up: the veil builds over the last kVeilBeforeSpan of the dive, to 1 at the swap.
        float k = 1.0f - sSwoop / kVeilBeforeSpan;
        k = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
        before = k * k * (3.0f - 2.0f * k);
    }
    return sVeilAfter > before ? sVeilAfter : before;
}

// The 2D <-> 3D view change's 3D model fade in, 0 the game's sprites .. 1 the 3D models: it comes in over
// [kSwapModelInStart, kSwapModelInEnd] of the swoop, after the sprite card has already faded out
// (ViewTransitionSpriteFade). The top-down end of the swoop is the 2D picture (the sprites as billboards from the
// game's own top-down pose), so a body starts as its game sprite and arrives as its 3D model once the camera has
// tilted enough for the flat cards to stop matching the top-down frame. Staggered rather than a cross-fade: a
// cross-fade drew every body twice at the same time (a card and a model in one place, a ghost), and a hard cut on
// one frame popped. Both directions use the same curves (on the climb the model leaves first, then the card
// returns).
float ViewTransitionModelBlend()
{
    // REG2_3D_MODELBLEND=<0..1>: the old cross-fade kept as a still tool — holds the blend at that point (0 sprites,
    // 1 models) instead of following the swoop.
    if (const char* pBlend = FRAME_ENV("REG2_3D_MODELBLEND"))
    {
        const float v = static_cast<float>(atof(pBlend));
        return v <= 0.0f ? 0.0f : (v >= 1.0f ? 1.0f : v);
    }
    if (PortSettings::TopDownModels() || sVrView)
    {
        return sSpriteLook ? 0.0f : 1.0f; // no change on the way between the views, and none in the headset
    }
    float k = (sSwoop - kSwapModelInStart) / (kSwapModelInEnd - kSwapModelInStart);
    k = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
    return k * k * (3.0f - 2.0f * k);
}

// The game-sprite card's own alpha for the view change (1 the full card .. 0 gone): it fades out over
// [kSwapSpriteOutStart, kSwapSpriteOutEnd] of the swoop, before the cards would stand up and before the model
// starts to come in (ViewTransitionModelBlend), so a body dissolves away and then arrives instead of being cut
// from a sprite straight to a model on one frame.
float ViewTransitionSpriteFade()
{
    if (const char* pBlend = FRAME_ENV("REG2_3D_MODELBLEND"))
    {
        const float v = static_cast<float>(atof(pBlend));
        const float blend = v <= 0.0f ? 0.0f : (v >= 1.0f ? 1.0f : v);
        return 1.0f - blend;
    }
    if (PortSettings::TopDownModels() || sVrView)
    {
        return sSpriteLook ? 1.0f : 0.0f;
    }
    float k = (kSwapSpriteOutEnd - sSwoop) / (kSwapSpriteOutEnd - kSwapSpriteOutStart);
    k = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
    return k * k * (3.0f - 2.0f * k);
}

// The view change's screen defocus, 0 off .. 1 the radius the composite draws (shader/veil.glsl): a flat-topped
// envelope over the swoop that holds full strength across the whole sprite -> model change (the card fading out,
// the gap and the model fading in) and ramps in from the start of the dive and out again before the camera lands.
// Both directions use the same envelope (on the climb the model leaves first, then the card returns, under the
// same plateau).
float ViewTransitionBlur()
{
    // REG2_3D_BLUR=<0..1>: measurement override — holds the defocus at that strength for a still.
    if (const char* pBlur = getenv("REG2_3D_BLUR"))
    {
        const float v = static_cast<float>(atof(pBlur));
        return v <= 0.0f ? 0.0f : (v >= 1.0f ? 1.0f : v);
    }
    if (sSwoop >= kSwapBlurFullStart && sSwoop <= kSwapBlurFullEnd)
    {
        return 1.0f;
    }
    const float k = sSwoop < kSwapBlurFullStart ? (sSwoop - (kSwapBlurFullStart - kSwapBlurRampIn)) / kSwapBlurRampIn
                                                 : ((kSwapBlurFullEnd + kSwapBlurRampOut) - sSwoop) / kSwapBlurRampOut;
    const float c = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
    return c * c * (3.0f - 2.0f * c);
}

// The defocus radius at peak (ViewTransitionBlur() == 1), a fraction of the picture's height, so the blur covers the
// same part of the picture at any resolution (turn 513). Turn 919 nearly doubled it (0.016 -> 0.030, ~43 px at
// 1440p) and turn 962 took it to 0.050 (~72 px at 1440p) together with the flat-topped envelope above, so the whole
// sprite -> model change lands under a blur that leaves no outline of either.
const float kVeilBlurHeight = 0.040f;   // (0.050 until the change moved to the top of the dive)

float ViewTransitionBlurRadius()
{
    return ViewTransitionBlur() * kVeilBlurHeight;
}

// Turn 962: set by PresentTpp once the 3D picture is in the game's frame (the composite above applied the veil and
// the defocus to it); see ViewTransitionInPicture in frame3d.hpp. Cleared at the top of every PresentTpp, so the
// classic 2D frame — which returns there — keeps the renderer's own veil in the final present pass.
bool sVeilInPicture;

bool ViewTransitionInPicture()
{
    return sVeilInPicture;
}

bool Focus(float* pX, float* pY, float* pZ)
{
    if (!sFocusValid)
    {
        return false;
    }
    if (pX) *pX = sFocus[0];
    if (pY) *pY = sFocus[1];
    if (pZ) *pZ = sFocus[2];
    return true;
}

float CameraYaw()
{
    if (spStep)
    {
        return spStep->mYaw;
    }
    // The angle the camera is actually looking along (its own smoothing and the wall slide, see BuildCamera), so the
    // aim and the keys' frame agree with the picture instead of leading it.
    return (sViewReady ? sViewYaw : sYaw) + sYawFit + PortVRPlay::WalkYaw(); // PLAN-VR: and where the head has turned
}

namespace
{
// The 3D view's projection of a world point into the game's own HUD pixels. Everything the game anchors to a place
// on the screen (the mission arrow, the score popups) goes through the top-down camera's own projection
// (ProjectWorldToScreen_Hud_4B90E0 in Hud.cpp); the 3D view's arrow has to land in the same pixels.
bool ProjectToHud(const PortPass3D::Camera& camera, const float* pWorld, float* pX, float* pY)
{
    if (!gViewCamera || !camera.mValid || camera.mTanHalfFov <= 0.0f || camera.mAspect <= 0.0f)
    {
        return false;
    }
    if (PortVR::EyesReady())
    {
        // PLAN-VR: the HUD is a layer ahead of the player; the mark goes where he sees the place through it.
        if (!PortVR::HudAhead() || !PortVR::OnHud({pWorld[0], pWorld[1], pWorld[2]}, pX, pY))
        {
            return false;
        }
        *pX *= static_cast<float>(gViewCamera->mScreenPxWidth);
        *pY *= static_cast<float>(gViewCamera->mScreenPxHeight);
        return true;
    }
    const float rx = pWorld[0] - camera.mEye.mX;
    const float ry = pWorld[1] - camera.mEye.mY;
    const float rz = pWorld[2] - camera.mEye.mZ;
    const float z = rx * camera.mFwd.mX + ry * camera.mFwd.mY + rz * camera.mFwd.mZ;
    if (z <= 0.05f) // behind the camera, or on it
    {
        return false;
    }
    const float x = rx * camera.mRight.mX + ry * camera.mRight.mY + rz * camera.mRight.mZ;
    const float y = rx * camera.mUp.mX + ry * camera.mUp.mY + rz * camera.mUp.mZ;
    const float ndcX = x / (z * camera.mTanHalfFov * camera.mAspect);
    const float ndcY = y / (z * camera.mTanHalfFov);
    *pX = (ndcX * 0.5f + 0.5f) * static_cast<float>(gViewCamera->mScreenPxWidth);
    *pY = (0.5f - ndcY * 0.5f) * static_cast<float>(gViewCamera->mScreenPxHeight);
    return true;
}
} // namespace

// Turn 1145: the points of a deed fly up from where it was done. The game's own (ExplodingScorePool) live half a second and are
// placed by the top-down camera, so in the 3D view they were left out; here each one starts a flight of its own: it pops up
// over the place, climbs, and at the end its digits fly apart as the original's do.
// Turn 1146: they are figures standing in the street, not on the HUD: over the body or the car they were given for, going where
// it goes, as large as the distance makes them, and hidden by what stands before them.
namespace
{
struct FlyingScore
{
    f64 mBorn;
    float mX, mY, mZ;
    s32 mScore;
    s16 mPalette;
    // Whose points they are: the slot in its pool and its sprite, which tells it from a later one in the same slot. mX, mY, mZ
    // follow it for as long as it is there.
    const Ped* mPed;
    const Car* mCar;
    const Sprite* mSprite;
    float mOver; // how far over its feet they start
};
constexpr float kFlyLife = 1.35f;
FlyingScore sFlying[8];
int sFlyingCount;

// The body or the car the points were given at: the game notes only the place.
void ScoreOwner(FlyingScore* pScore)
{
    float best = 0.30f;
    for (const Ped* pPed = gPedPool ? gPedPool->mPool.GetFirstUsed() : nullptr; pPed; pPed = pPed->mpNext)
    {
        const Sprite* pSprite = pPed->mGameObject && !pPed->get_car() ? pPed->mGameObject->mSpritePtr : nullptr;
        const float off = pSprite ? hypotf(ToF(pSprite->mXy.x) - pScore->mX, ToF(pSprite->mXy.y) - pScore->mY) : 1e9f;
        if (off < best && fabsf(ToF(pSprite->mZpos) - pScore->mZ) < 0.6f)
        {
            best = off;
            pScore->mPed = pPed;
            pScore->mSprite = pSprite;
        }
    }
    for (const Car* pCar = gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : nullptr; pCar; pCar = pCar->mpNext)
    {
        const Sprite* pSprite = pCar->mCarSprite;
        const float off = pSprite ? hypotf(ToF(pSprite->mXy.x) - pScore->mX, ToF(pSprite->mXy.y) - pScore->mY) : 1e9f;
        if (off < best && fabsf(ToF(pSprite->mZpos) - pScore->mZ) < 0.6f)
        {
            best = off;
            pScore->mPed = nullptr;
            pScore->mCar = pCar;
            pScore->mSprite = pSprite;
        }
    }
    pScore->mOver = 0.48f;
    const PortModels3D::Model* pModel =
        pScore->mCar ? PortModels3D::Get(PortModels3D::FindCar(pScore->mCar->mCarInfoIdx)) : nullptr;
    for (size_t i = 0; pModel && i < pModel->mMeshes.size(); i++)
    {
        pScore->mOver = fmaxf(pScore->mOver, pModel->mMeshes[i].mMax[1] + 0.12f);
    }
}

// Where its owner is now.
void FollowOwner(FlyingScore* pScore)
{
    const Sprite* pSprite = nullptr;
    for (const Ped* pPed = pScore->mPed && gPedPool ? gPedPool->mPool.GetFirstUsed() : nullptr; pPed; pPed = pPed->mpNext)
    {
        if (pPed == pScore->mPed)
        {
            pSprite = pPed->mGameObject ? pPed->mGameObject->mSpritePtr : nullptr;
            break;
        }
    }
    for (const Car* pCar = pScore->mCar && gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : nullptr; pCar; pCar = pCar->mpNext)
    {
        if (pCar == pScore->mCar)
        {
            pSprite = pCar->mCarSprite;
            break;
        }
    }
    if (!pSprite || pSprite != pScore->mSprite || hypotf(ToF(pSprite->mXy.x) - pScore->mX, ToF(pSprite->mXy.y) - pScore->mY) > 1.5f)
    {
        pScore->mPed = nullptr; // gone: they stay where it was
        pScore->mCar = nullptr;
        return;
    }
    pScore->mX = ToF(pSprite->mXy.x);
    pScore->mY = ToF(pSprite->mXy.y);
    pScore->mZ = ToF(pSprite->mZpos);
}

// The game's own figure 0..9 in the player's colour as an effect's picture. Its art is some fifteen pixels high: enlarged with
// an outline that stays clean from near. False: no art.
bool ScoreDigit(int digit, s16 palette, int* pSlot, float* pAspect)
{
    constexpr int kGrow = 6;
    static const void* sArt[10];
    static s16 sPalette[10];
    static float sAspect[10];
    const STexture* pArt = gTextureCache_15D8->GetSpriteTexture(sprite_types_enum::user_6, static_cast<u16>(digit + 163),
                                                                palette_types_enum::user_remaps_7, palette);
    if (!pArt || !pArt->field_14_original_pixel_data_ptr || !pArt->field_18_pPaltData || pArt->field_E_width <= 0 || pArt->field_10_height <= 0)
    {
        return false;
    }
    if (sArt[digit] != pArt || sPalette[digit] != palette)
    {
        sArt[digit] = pArt;
        sPalette[digit] = palette;
        const int width = pArt->field_E_width, height = pArt->field_10_height;
        const int w = (width + 2) * kGrow, h = (height + 2) * kGrow;
        std::vector<unsigned int> pixels(static_cast<size_t>(w) * static_cast<size_t>(h));
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                const float u = (static_cast<float>(x) + 0.5f) / kGrow - 1.5f, v = (static_cast<float>(y) + 0.5f) / kGrow - 1.5f;
                const int x0 = static_cast<int>(floorf(u)), y0 = static_cast<int>(floorf(v));
                float sum[4] = {};
                for (int k = 0; k < 4; k++)
                {
                    const int px = x0 + (k & 1), py = y0 + (k >> 1);
                    const unsigned int c = px >= 0 && py >= 0 && px < width && py < height ? SpritePixel(pArt, px, py) : 0u;
                    const float share = ((k & 1) ? u - x0 : 1.0f - u + x0) * ((k >> 1) ? v - y0 : 1.0f - v + y0) *
                                        static_cast<float>(c >> 24) / 255.0f;
                    sum[0] += share * static_cast<float>(c & 255u);
                    sum[1] += share * static_cast<float>((c >> 8) & 255u);
                    sum[2] += share * static_cast<float>((c >> 16) & 255u);
                    sum[3] += share;
                }
                const float solid = fmaxf(0.0f, fminf(1.0f, (sum[3] - 0.38f) / 0.24f));
                unsigned int out = static_cast<unsigned int>(solid * 255.0f + 0.5f) << 24;
                for (int k = 0; k < 3 && sum[3] > 1e-3f; k++)
                {
                    out |= static_cast<unsigned int>(fminf(255.0f, sum[k] / sum[3] + 0.5f)) << (8 * k);
                }
                pixels[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = out;
            }
        }
        PortModels3DDraw::SetEffectDigit(digit, pixels.data(), w, h);
        sAspect[digit] = static_cast<float>(w) / static_cast<float>(h);
    }
    *pSlot = PortModels3DDraw::SetEffectDigit(digit, nullptr, 0, 0);
    *pAspect = sAspect[digit];
    return true;
}

void CollectScores(f64 now)
{
    // The game's three, by their place in the pool: one is new when its countdown has gone up.
    static const ExplodingScore* sKnown[3];
    static s32 sCounter[3];
    const ExplodingScore* live[3] = {};
    s32 counters[3] = {};
    int n = 0;
    for (const ExplodingScore* p = gExplodingScorePool->mPool.GetFirstUsed(); p && n < 3; p = p->mpNext)
    {
        bool known = false;
        for (int i = 0; i < 3; i++)
        {
            known = known || (sKnown[i] == p && p->mExplodeCounter <= sCounter[i]);
        }
        live[n] = p;
        counters[n++] = p->mExplodeCounter;
        if (known)
        {
            continue;
        }
        const float x = ToF(p->mX), y = ToF(p->mY);
        int kept = 0;
        for (int i = 0; i < sFlyingCount; i++)
        {
            // One just before it at the same place makes room.
            FlyingScore& other = sFlying[i];
            if (now - other.mBorn < 0.6 && hypotf(other.mX - x, other.mY - y) < 1.0f)
            {
                other.mOver += 0.17f;
            }
            if (i > 0 || sFlyingCount < 8)
            {
                sFlying[kept++] = other;
            }
        }
        s32 score = 0;
        for (int i = p->mHighestDigitIdx; i >= 0 && i < 9; i--)
        {
            score = score * 10 + p->mDigits[i];
        }
        FlyingScore& added = sFlying[kept++];
        added = {now, x, y, ToF(p->mZ), score, p->mPalette, nullptr, nullptr, nullptr, 0.0f};
        ScoreOwner(&added);
        sFlyingCount = kept;
    }
    memcpy(sKnown, live, sizeof(sKnown));
    memcpy(sCounter, counters, sizeof(sCounter));
}
} // namespace

// The points in the air, as effects of this frame's scene.
void EmitScores()
{
    if (!gExplodingScorePool || !gTextureCache_15D8 || bExplodingScoresOff)
    {
        return;
    }
    const f64 now = PortFrameLoop::WorldSeconds();
    CollectScores(now);
    const PortPass3D::Camera camera = PortPass3D::GetCamera();
    int kept = 0;
    for (int i = 0; i < sFlyingCount; i++)
    {
        FlyingScore s = sFlying[i];
        const float age = static_cast<float>(now - s.mBorn);
        if (age < 0.0f || age >= kFlyLife)
        {
            continue; // over, or of the game before this one
        }
        FollowOwner(&s);
        sFlying[kept++] = s;
        const float dx = s.mX - camera.mEye.mX, dy = s.mY - camera.mEye.mY, dz = s.mZ + s.mOver - camera.mEye.mZ;
        // From 2.5 cells it is a third of a body high. Nearer it does not fill the picture and further off it can still be read:
        // half of what the distance does to its size is taken back.
        const float size = 0.14f * sqrtf(fmaxf(0.2f, sqrtf(dx * dx + dy * dy + dz * dz) / 2.5f));
        const float at[3] = {s.mX, s.mY, s.mZ + s.mOver + 1.7f * size * (1.0f - expf(-2.2f * age))};
        // It pops up a little too large and settles; over the last third it bursts.
        const float pop = age < 0.10f ? 0.3f + 9.0f * age : 1.0f + 0.2f * expf(-(age - 0.10f) * 14.0f);
        const float burst = fmaxf(0.0f, (age - 0.90f) / (kFlyLife - 0.90f));
        const float high = size * pop * (1.0f + 0.9f * burst * burst);
        const float apart = 0.80f * high * (1.0f + 0.6f * burst * burst);
        const float colour[4] = {1.0f, 1.0f, 1.0f, (1.0f - burst) * (1.0f - burst * 0.4f)};
        char digits[12];
        const int count = snprintf(digits, sizeof(digits), "%d", s.mScore);
        for (int d = 0; d < count; d++)
        {
            int slot = 0;
            float aspect = 1.0f;
            if (!ScoreDigit(digits[d] - '0', s.mPalette, &slot, &aspect))
            {
                continue;
            }
            const float place = static_cast<float>(d) - 0.5f * static_cast<float>(count - 1);
            const float side = place * apart, up = 0.8f * high * burst * burst * cosf(place * 0.9f);
            PortModels3DDraw::AddEffect(slot, at[0] + camera.mRight.mX * side + camera.mUp.mX * up,
                                        at[1] + camera.mRight.mY * side + camera.mUp.mY * up,
                                        at[2] + camera.mRight.mZ * side + camera.mUp.mZ * up, high * aspect, high, 0.0f, colour, false,
                                        false, false, true, true);
        }
    }
    sFlyingCount = kept;
}

// The model the crosshair rests on, for the HUD's little picture of it above the radar. Every model the 3D view
// draws this frame — a car, a static prop (the phone booth, a traffic light, a pickup, a shrub, the roadblock, the
// crane's mast) — is noted with the sprite the game drew it from and the box its model fills, so the ray through the
// middle of the screen can be tested against the models as the picture shows them, not against the game's own
// top-down aim (which has no z and no notion of looking at a roof from behind). Bodies are not noted: their standing
// or walking frame is a sliver of a picture, and the aim assist's reticle already marks the body the aim is on
// (turn 933 — the list was the cars' alone before).
namespace
{
struct AimSprite
{
    s32 mType, mSprite, mPalette, mRemap;
    float mX, mY, mZ, mAngle;
    // Model bounds in level axes at scale 1: x and y on the map, z up (the glTF y/z turn the model shader makes).
    float mMin[3], mMax[3];
    int mModel = -1;
    float mScale = 1.0f;
    bool mSolid = true; // PLAN-VR: a hand stops at it (StreetSolid)
};
// PLAN-VR: the props of the last frame, for the hands of this one: they stand still.
std::vector<AimSprite> sSolidProps;
// Sprites the game drew this frame (HideSprite handled them): the object pass below must not draw them twice.
std::vector<const void*> sSpritesSeen;
// What rides on the cars drawn from above this frame (a turret, a gang's sign) and the lift of the car's own card.
std::vector<std::pair<const Sprite*, float>> sRiders;
// The cars of a busy street fit in the first list in the tens; the pool pass notes every modelled prop of the level
// (the whole object pool, hulls and lamps and pickups in the hundreds), so the list is sized for a street's worth of
// them — NoteTppModel also drops anything far outside the crosshair's reach.
const int kAimSprites = 1024;
const float kAimSpritePad = 0.06f;
const float kAimSpriteRange = 28.0f;
AimSprite sAimSprites[kAimSprites];
int sAimSpriteCount;
AimSprite sAimedSprite;
bool sAimedSpriteValid;

// reG2-3D (turn 775): the 3D view's aim assist. Every body the view draws this frame is noted here with its class —
// 0 an aggressor (aiming at or attacking the player), 1 an armed ped (a weapon in hand or chosen), 2 anyone else — and
// the crosshair's own ray, pitch included, takes the nearest one of the best class, so the aim can be on a body above
// or below the shooter instead of only along the level plane.
struct AimPed
{
    Ped* mPed;
    float mX, mY, mZ; // the body's feet
    float mHeight;    // the body's height in cells, for the chest point the ray is tested against
    int mClass;
};
const int kAimPeds = 64;
// reG2-3D (turn 779): the lock's reach and cone, tightened from the first pass: a body further than this (10 cells)
// or further off the crosshair than this (11 degrees) is not locked, so the assist stays a close-range aim aid.
const float kAimLockAngle = 0.20f;
const float kAimLockRange = 10.0f;
// reG2-3D (turn 782): once a body is locked it stays locked through a wider keep cone and a little more reach, so the
// aim does not flick between two bodies at the edge of the cone.
const float kAimKeepAngle = 0.34f;
const float kAimKeepRange = 13.0f;
// reG2-3D (turn 831): the lead is capped at this many cells ahead of a running body (was 2.5: a body at full pelt at the
// far end of the assist is 4 cells ahead by the time the bullet gets there, so the cap clipped the lead — but a slow
// bullet over a long shot must not ask for the moon either).
const float kAimLeadMax = 4.5f;
AimPed sAimPeds[kAimPeds];
int sAimPedCount;
AimPed sPeople[kAimPeds]; // the last frame's bodies, for the headset's hands and eyes and for the test API
int sPeopleSeen;
float sAimLockX, sAimLockY, sAimLockZ;
float sAimLockScreenX, sAimLockScreenY;
// reG2-3D (turn 999): the point under the crosshair for a shot fired at nothing locked (TppAimPoint), and the heading
// from the player to it (TppAimYaw): the shot's free aim on the 3D view's crosshair
float sAimPointX, sAimPointY, sAimPointZ;
float sAimPointYaw;
// Turn 1068: the level the game's bullet has to be on there to hit it: the feet of a body or the wheels of a car under
// the crosshair, else the point's own.
float sAimPointHitZ;
bool sAimPointValid;
Ped* sAimLockPed; // reG2-3D (turn 775): the locked body itself, for the shot's vertical half (TppAimTargetPed)
bool sAimLocked;
int sAimLockClass = -1;
} // namespace

// A replay's step (StepView): the recorded view stands in the real one's place, and the real one is kept here meanwhile.
struct StepKept
{
    bool mOn, mPointValid, mLocked, mFocusValid;
    float mPoint[5], mLock[3], mFocus[2];
    Ped* mLockPed;
};
static float sStepMuzzle[3]; // from the body (HoldMuzzle)
static bool sStepMuzzleValid;
static StepView sStepView;
static StepKept sStepKept;

static StepKept StepState()
{
    return {sTppOn, sAimPointValid, sAimLocked, sFocusValid, {sAimPointX, sAimPointY, sAimPointZ, sAimPointHitZ, sAimPointYaw},
            {sAimLockX, sAimLockY, sAimLockZ}, {sFocus[0], sFocus[1]}, sAimLockPed};
}

static void SetStepState(const StepKept& s)
{
    sTppOn = s.mOn;
    sAimPointValid = s.mPointValid;
    sAimPointX = s.mPoint[0], sAimPointY = s.mPoint[1], sAimPointZ = s.mPoint[2];
    sAimPointHitZ = s.mPoint[3], sAimPointYaw = s.mPoint[4];
    sAimLocked = s.mLocked;
    sAimLockX = s.mLock[0], sAimLockY = s.mLock[1], sAimLockZ = s.mLock[2];
    sAimLockPed = s.mLockPed;
    sFocusValid = s.mFocusValid;
    sFocus[0] = s.mFocus[0], sFocus[1] = s.mFocus[1];
}

void GetStepView(StepView* pView)
{
    const StepKept s = StepState();
    *pView = {};
    pView->mOn = s.mOn;
    pView->mAiming = TppAiming();
    pView->mLoose = PairLoose();
    pView->mYaw = CameraYaw();
    pView->mPitch = sPitch;
    pView->mSlope = ViewSlope();
    pView->mReach = ViewBoundsReach();
    pView->mPointValid = s.mPointValid;
    memcpy(pView->mPoint, s.mPoint, sizeof(pView->mPoint));
    pView->mPointZ = s.mPoint[3];
    pView->mPointYaw = s.mPoint[4];
    pView->mLockPed = s.mLocked && s.mLockPed ? s.mLockPed->mId : 0;
    memcpy(pView->mLock, s.mLock, sizeof(pView->mLock));
    pView->mFocusValid = s.mFocusValid;
    memcpy(pView->mFocus, s.mFocus, sizeof(pView->mFocus));
    pView->mMuzzleValid = sStepMuzzleValid;
    memcpy(pView->mMuzzle, sStepMuzzle, sizeof(pView->mMuzzle));
}

void EnterStep(const StepView& view)
{
    if (!spStep)
    {
        sStepKept = StepState();
    }
    sStepView = view;
    spStep = &sStepView;
    sStepMuzzleValid = view.mMuzzleValid;
    memcpy(sStepMuzzle, view.mMuzzle, sizeof(sStepMuzzle));
    Ped* pLock = view.mLockPed && gPedManager ? gPedManager->PedById(view.mLockPed) : nullptr;
    SetStepState({view.mOn, view.mPointValid, pLock != nullptr, view.mFocusValid,
                  {view.mPoint[0], view.mPoint[1], view.mPoint[2], view.mPointZ, view.mPointYaw},
                  {view.mLock[0], view.mLock[1], view.mLock[2]}, {view.mFocus[0], view.mFocus[1]}, pLock});
    if (view.mOn)
    {
        sYaw = view.mYaw;
        sPitch = view.mPitch;
    }
}

void LeaveStep()
{
    if (spStep)
    {
        spStep = nullptr;
        // The locked body may have gone in the step; the next frame looks for it again.
        sStepKept.mLocked = false;
        sStepKept.mLockPed = nullptr;
        SetStepState(sStepKept);
    }
}

void HoldMuzzle(const Sprite* pBody)
{
    float at[3];
    const float body[2] = {pBody ? ToF(pBody->mXy.x) : 0.0f, pBody ? ToF(pBody->mXy.y) : 0.0f};
    sStepMuzzleValid = pBody && PortModels3DDraw::PedMuzzle(pBody, at, false, body);
    for (int i = 0; i < 3; i++)
    {
        sStepMuzzle[i] = sStepMuzzleValid ? at[i] - (i < 2 ? body[i] : ToF(pBody->mZpos)) : 0.0f;
    }
}

bool StepMuzzle(const Sprite* pBody, float out[3])
{
    if (!pBody || !sStepMuzzleValid)
    {
        return false;
    }
    out[0] = ToF(pBody->mXy.x) + sStepMuzzle[0];
    out[1] = ToF(pBody->mXy.y) + sStepMuzzle[1];
    out[2] = ToF(pBody->mZpos) + sStepMuzzle[2];
    return true;
}

float ViewSlope()
{
    if (spStep)
    {
        return spStep->mSlope;
    }
    const PortPass3D::Camera camera = PortPass3D::GetCamera();
    return camera.mFwd.mZ / fmaxf(hypotf(camera.mFwd.mX, camera.mFwd.mY), 0.01f);
}

// reG2-3D (turn 775): the class of a body for the aim assist (see AimPed): 0 an aggressor, 1 armed, 2 the rest.
static int AimPedClass(Ped* pPed, Ped* pPlayerPed)
{
    if (pPlayerPed)
    {
        const bool targetingPlayer = pPed->mInternalTargetPed == pPlayerPed || pPed->mObjectiveTargetPed == pPlayerPed;
        if (targetingPlayer || (pPed->IsAttacking() && pPed->IsPedAThreat(pPlayerPed)))
        {
            return 0;
        }
    }
    if (pPed->mSelectedWeapon || pPed->mpWeapon || pPed->mCarWeapon)
    {
        return 1;
    }
    return 2;
}

// reG2-3D (turn 775): one body drawn this frame, noted for the aim assist. The player's own body is left out.
static void NoteTppPed(const Sprite* pSprite, Ped* pPed, float x, float y, float z, float scale)
{
    if (!pSprite || !pPed || sAimPedCount >= kAimPeds)
    {
        return;
    }
    Player* pDrawPlayer = gGame_0x40 ? gGame_0x40->mDrawPlayer : nullptr;
    Ped* pPlayerPed = pDrawPlayer ? pDrawPlayer->GetCameraModePed() : nullptr;
    if (pPed == pPlayerPed)
    {
        return;
    }
    AimPed& per = sAimPeds[sAimPedCount++];
    per.mPed = pPed;
    per.mX = x;
    per.mY = y;
    per.mZ = z;
    per.mHeight = 0.40f * (scale > 0.01f ? scale : 1.0f);
    per.mClass = AimPedClass(pPed, pPlayerPed);
}

static void NoteTppModel(const Sprite* pSprite, int model, float x, float y, float z, float scale, float angle)
{
    if (!pSprite || sAimSpriteCount >= kAimSprites)
    {
        return;
    }
    // The whole pool is walked every frame, most of it out of sight: nothing further from the view's focus than the
    // crosshair's reach (plus the eye's own stand-off) can be the model the ray meets.
    if (sFocusValid)
    {
        const float fdx = x - sFocus[0], fdy = y - sFocus[1];
        const float reach = kAimSpriteRange + 6.0f;
        if (fdx * fdx + fdy * fdy > reach * reach)
        {
            return;
        }
    }
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    if (!pModel || pModel->mMeshes.empty())
    {
        return;
    }
    float lo[3] = {1e30f, 1e30f, 1e30f};
    float hi[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t m = 0; m < pModel->mMeshes.size(); m++)
    {
        const PortModels3D::Mesh& mesh = pModel->mMeshes[m];
        for (int a = 0; a < 3; a++)
        {
            if (mesh.mMin[a] < lo[a])
            {
                lo[a] = mesh.mMin[a];
            }
            if (mesh.mMax[a] > hi[a])
            {
                hi[a] = mesh.mMax[a];
            }
        }
    }
    if (lo[0] > hi[0])
    {
        return;
    }
    AimSprite& sprite = sAimSprites[sAimSpriteCount++];
    sprite.mType = pSprite->mSpriteTypeEnum;
    sprite.mSprite = pSprite->mTypeSpriteIdx;
    sprite.mPalette = pSprite->mPaletteType;
    sprite.mRemap = pSprite->mRemap;
    sprite.mX = x, sprite.mY = y, sprite.mZ = z;
    sprite.mAngle = angle;
    sprite.mModel = model;
    sprite.mScale = scale;
    sprite.mSolid = true;
    // glTF is Y up and the level Z up: the shader's (x, -z, y) turn, then the sprite's own scale.
    sprite.mMin[0] = lo[0] * scale - kAimSpritePad;
    sprite.mMax[0] = hi[0] * scale + kAimSpritePad;
    sprite.mMin[1] = -hi[2] * scale - kAimSpritePad;
    sprite.mMax[1] = -lo[2] * scale + kAimSpritePad;
    sprite.mMin[2] = lo[1] * scale - kAimSpritePad;
    sprite.mMax[2] = hi[1] * scale + kAimSpritePad;
}

// PLAN-VR: a hand goes through the model noted last, if it is the one at this place (a pickup).
static void NoteNotSolid(float x, float y)
{
    if (sAimSpriteCount > 0 && sAimSprites[sAimSpriteCount - 1].mX == x && sAimSprites[sAimSpriteCount - 1].mY == y)
    {
        sAimSprites[sAimSpriteCount - 1].mSolid = false;
    }
}

// True when the ray from the eye along `pDir` (the middle of the screen) meets the model's box within `pOut` cells.
static bool RayMeetsAimSprite(const AimSprite& sprite, const float* pEye, const float* pDir, float* pOut)
{
    // Into the model's own frame: the shader turns the box by its angle about the up axis.
    const float c = cosf(sprite.mAngle), s = sinf(sprite.mAngle);
    const float ex = pEye[0] - sprite.mX, ey = pEye[1] - sprite.mY;
    const float ox = ex * c - ey * s, oy = ex * s + ey * c, oz = pEye[2] - sprite.mZ;
    const float dx = pDir[0] * c - pDir[1] * s, dy = pDir[0] * s + pDir[1] * c, dz = pDir[2];
    const float o[3] = {ox, oy, oz};
    const float d[3] = {dx, dy, dz};
    float t0 = 0.0f, t1 = kAimSpriteRange;
    for (int a = 0; a < 3; a++)
    {
        if (fabsf(d[a]) < 1e-6f)
        {
            if (o[a] < sprite.mMin[a] || o[a] > sprite.mMax[a])
            {
                return false;
            }
            continue;
        }
        // `near`/`far` are empty macros in MinGW's minwindef.h (reachable through the Win32 headers this file pulls
        // in on Windows), so the slab bounds are `tNear`/`tFar`.
        float tNear = (sprite.mMin[a] - o[a]) / d[a];
        float tFar = (sprite.mMax[a] - o[a]) / d[a];
        if (tNear > tFar)
        {
            const float swap = tNear;
            tNear = tFar;
            tFar = swap;
        }
        if (tNear > t0)
        {
            t0 = tNear;
        }
        if (tFar < t1)
        {
            t1 = tFar;
        }
        if (t0 > t1)
        {
            return false;
        }
    }
    *pOut = t0;
    return true;
}

// A frame that does not get as far as the camera leaves no aim behind and no notes to pile up in the next one.
static void ResetAimedSprite()
{
    sAimSpriteCount = 0;
    sAimedSpriteValid = false;
    sAimPedCount = 0;
    sPeopleSeen = 0;
    sAimLocked = false;
    sAimLockClass = -1;
    sAimLockPed = nullptr;
    sAimPointValid = false;
    sSpritesSeen.clear();
    sRiders.clear();
}

// reG2-3D (turn 775, turn 779): whether the straight line from a to b is clear of the level's walls and lids, so the
// aim assist does not lock a body behind a wall. The march is a sphere swept along the line (step 0.05 cells, radius
// 0.06): the first version stepped 0.12 cells with a 0.02 radius and a wall plane could fall between two samples, which
// is how bodies behind a wall got locked.
static bool AimLineClear(const float* a, const float* b)
{
    const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
    const float len = sqrtf(dx * dx + dy * dy + dz * dz);
    if (len < 1e-4f)
    {
        return true;
    }
    const float kStep = 0.05f;
    const float kRadius = 0.06f;
    const float ux = dx / len, uy = dy / len, uz = dz / len;
    // The last kRadius of the line is the body itself: its own cell's wall (a doorway, a corner it stands behind) must
    // not stop the lock.
    const float reach = len - kRadius;
    for (float d = kStep; d < reach; d += kStep)
    {
        const PortPass3D::Vec3 p = {a[0] + ux * d, a[1] + uy * d, a[2] + uz * d};
        if (CameraBlocked(p, kRadius, kRadius))
        {
            return false;
        }
    }
    return true;
}

// reG2-3D (turn 779): a bullet's flight speed in cells per logic step (the definition the game's own LeadAim reads:
// bullets are slow, about a tenth of a cell a step), for the aim assist's lead on a moving body.
static float AimLeadSpeed()
{
    if (!gObjectDefinitions)
    {
        return 0.0f;
    }
    const ObjectDefinition* pDef = gObjectDefinitions->GetObjectDefinition(objects::machine_gun_bullet_254);
    return pDef ? ToF(pDef->mSpeed) : 0.0f;
}

// reG2-3D (turn 775, turn 779): which body the crosshair's ray locks onto — the best class first (an aggressor, then
// an armed ped, then anyone else), and within a class the nearest to the ray. On foot, only while aiming with the
// gamepad (the AIM control held and the pad the device in use: the keyboard and mouse aim with the crosshair alone),
// within kAimLockRange cells and with a clear line from the shooter to the body.
static float sAimSeen[3]; // where that ray ends, and whether it was looked for: a place too near to head for still shows the aim dot
static bool sAimSeenValid;
static void ResolveAimedPed(const PortPass3D::Camera& camera, const Ped* pViewPed)
{
    sAimSeenValid = false;
    // reG2-3D (turn 782): the body locked last frame, for the sticky lock (reset below, the keep test reads this copy)
    Ped* const prevPed = sAimLockPed;
    sAimLocked = false;
    sAimLockClass = -1;
    sAimLockPed = nullptr;
    // reG2-3D (turn 806, turn 999): where the crosshair meets the world for the shots fired at nothing locked
    // (TppAimPoint, TppAimYaw): the camera's ray marched until the level's own geometry stops it (CameraBlocked, the
    // aim assist's line of sight test). The eye sits above the player and over the right shoulder in the aim camera,
    // so the ray is not the player's own line: a shot fired along the camera's yaw missed the crosshair by the
    // shoulder's 0.13 cells. Both the heading and the climb are taken from the player to this point instead, so the
    // shot line meets the crosshair where it rests (on the wall, the ramp, the roof the ray hits). A look down at the
    // street is met at the player's own floor level (a level shot, as the original's), the street under a bridge is a
    // drop, and a ray that meets nothing while climbing goes to its far point. A level look (the ray meets nothing at
    // eye height) has no point to head for and keeps the camera's own heading.
    sAimPointValid = false;
    {
        const Sprite* pViewSprite = pViewPed ? pViewPed->GetSprite() : nullptr;
        if (camera.mValid && pViewSprite)
        {
            const float feetZ = ToF(pViewSprite->mZpos);
            const float kStep = 0.25f, kMaxRange = 30.0f, kRadius = 0.03f;
            float d = 0.0f;
            bool hit = false;
            while (d < kMaxRange)
            {
                d += kStep;
                const PortPass3D::Vec3 p = {camera.mEye.mX + camera.mFwd.mX * d, camera.mEye.mY + camera.mFwd.mY * d,
                                            camera.mEye.mZ + camera.mFwd.mZ * d};
                if (CameraBlocked(p, kRadius, kRadius))
                {
                    hit = true;
                    break;
                }
            }
            if (hit)
            {
                // The first contact is between this step and the one before it: bisect to it (±0.008 cells), so the
                // aim point sits on the surface the crosshair rests on and not up to a quarter cell short of it or
                // past it (a step past on the ground put the aim point 0.2 cells under the street at some pitches).
                float lo = d - kStep;
                float hi = d;
                for (int i = 0; i < 5; i++)
                {
                    const float mid = (lo + hi) * 0.5f;
                    const PortPass3D::Vec3 p = {camera.mEye.mX + camera.mFwd.mX * mid,
                                                camera.mEye.mY + camera.mFwd.mY * mid,
                                                camera.mEye.mZ + camera.mFwd.mZ * mid};
                    if (CameraBlocked(p, kRadius, kRadius))
                    {
                        hi = mid;
                    }
                    else
                    {
                        lo = mid;
                    }
                }
                // That contact is the 0.03 probe touching the surface: walk the last stretch with a 2 mm probe in 2 mm
                // steps (a step wider than the probe's diameter jumped over a wall face) so the point is the surface
                // itself (on the street the probe's radius lifted the aim point 3 cm and the shot passed that much
                // above the crosshair at close range).
                const float kFineStep = 0.002f, kFineRadius = 0.002f, kFineReach = 0.20f;
                float f = hi;
                while (f < d + kFineReach)
                {
                    f += kFineStep;
                    const PortPass3D::Vec3 p = {camera.mEye.mX + camera.mFwd.mX * f, camera.mEye.mY + camera.mFwd.mY * f,
                                                camera.mEye.mZ + camera.mFwd.mZ * f};
                    if (CameraBlocked(p, kFineRadius, kFineRadius))
                    {
                        hi = f;
                        break;
                    }
                }
                d = hi;
            }
            if (!hit)
            {
                if (camera.mFwd.mZ < -1e-4f)
                {
                    // Down at the street: the point where the ray comes down to the player's own floor (the shot is level)
                    d = ClampTo((feetZ - camera.mEye.mZ) / camera.mFwd.mZ, 1.0f, 400.0f);
                }
                // Turn 1068: a level look or one at the sky has a point too, at the end of the march: without one the
                // shot went along the camera's yaw, beside the crosshair by the camera's shoulder offset.
            }
            // Turn 1068: a body or a car the crosshair is on comes before the level behind it. The point is on the ray
            // itself, so the shot's line crosses the crosshair at that very distance.
            const float fwdFlat = camera.mFwd.mX * camera.mFwd.mX + camera.mFwd.mY * camera.mFwd.mY;
            const float toBody = (ToF(pViewSprite->mXy.x) - camera.mEye.mX) * camera.mFwd.mX +
                                 (ToF(pViewSprite->mXy.y) - camera.mEye.mY) * camera.mFwd.mY;
            const float past = fwdFlat > 1e-6f ? toBody / fwdFlat : 0.0f; // where the ray passes the player himself
            float hitZ = 0.0f;
            bool onThing = false;
            for (int i = 0; i < sAimPedCount && fwdFlat > 1e-6f; i++)
            {
                const AimPed& per = sAimPeds[i];
                const float rx = per.mX - camera.mEye.mX, ry = per.mY - camera.mEye.mY;
                const float t = (rx * camera.mFwd.mX + ry * camera.mFwd.mY) / fwdFlat;
                if (t <= past + 0.10f || t >= d)
                {
                    continue;
                }
                const float ox = camera.mFwd.mX * t - rx, oy = camera.mFwd.mY * t - ry;
                const float z = camera.mEye.mZ + camera.mFwd.mZ * t;
                const float reach = per.mHeight * 0.20f; // half the width of the shoulders and the arms
                if (ox * ox + oy * oy < reach * reach && z > per.mZ && z < per.mZ + per.mHeight * 1.04f)
                {
                    d = t;
                    hitZ = per.mZ;
                    onThing = true;
                }
            }
            const float eyeAt[3] = {camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ};
            const float fwdAt[3] = {camera.mFwd.mX, camera.mFwd.mY, camera.mFwd.mZ};
            for (int i = 0; i < sAimSpriteCount; i++)
            {
                float t = 0.0f;
                if (sAimSprites[i].mType == sprite_types_enum::car_2 && RayMeetsAimSprite(sAimSprites[i], eyeAt, fwdAt, &t) &&
                    t + kAimSpritePad > past + 0.10f && t + kAimSpritePad < d)
                {
                    d = t + kAimSpritePad;
                    hitZ = sAimSprites[i].mZ;
                    onThing = true;
                }
            }
            if (d > 0.0f)
            {
                sAimSeen[0] = camera.mEye.mX + camera.mFwd.mX * d;
                sAimSeen[1] = camera.mEye.mY + camera.mFwd.mY * d;
                sAimSeen[2] = camera.mEye.mZ + camera.mFwd.mZ * d;
                sAimSeenValid = true;
                float px = camera.mEye.mX + camera.mFwd.mX * d;
                float py = camera.mEye.mY + camera.mFwd.mY * d;
                float pz = camera.mEye.mZ + camera.mFwd.mZ * d;
                // Turn 1068: up against a wall, or a look at his own feet: the spot is too near to head for, and one
                // half a cell ahead on the same ray (no lower than the surface) keeps the shot on the crosshair.
                if (!onThing && fwdFlat > 1e-4f && d < past + 0.55f / sqrtf(fwdFlat))
                {
                    const float spot = past + 0.55f / sqrtf(fwdFlat);
                    px = camera.mEye.mX + camera.mFwd.mX * spot;
                    py = camera.mEye.mY + camera.mFwd.mY * spot;
                }
                const float hx = px - ToF(pViewSprite->mXy.x);
                const float hy = py - ToF(pViewSprite->mXy.y);
                // Only a point in front of the shooter is a point to head for: the eye sits behind him and a hit on
                // it (the camera squeezed against a wall, or a steep look at the floor behind) would otherwise turn
                // the shot back towards the camera.
                const float fwdLen = sqrtf(camera.mFwd.mX * camera.mFwd.mX + camera.mFwd.mY * camera.mFwd.mY);
                const float ahead = fwdLen > 1e-4f ? (hx * camera.mFwd.mX + hy * camera.mFwd.mY) / fwdLen : 0.0f;
                if (ahead > (onThing ? 0.05f : 0.5f))
                {
                    sAimPointX = px;
                    sAimPointY = py;
                    sAimPointZ = pz;
                    sAimPointHitZ = onThing ? hitZ : pz;
                    sAimPointYaw = atan2f(hx, hy);
                    sAimPointValid = true;
                    if (getenv("REG2_3D_AIMDBG"))
                    {
                        static Uint64 sNextPoint;
                        const Uint64 nowMs = SDL_GetTicks();
                        if (nowMs >= sNextPoint)
                        {
                            sNextPoint = nowMs + 500;
                            LogLine("[aimdbg] aim point %.3f %.3f %.3f from %.3f %.3f yaw %.4f (camera eye %.3f %.3f %.3f "
                                    "fwd %.3f %.3f %.3f)\n",
                                    px, py, pz, ToF(pViewSprite->mXy.x), ToF(pViewSprite->mXy.y), sAimPointYaw,
                                    camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ, camera.mFwd.mX, camera.mFwd.mY,
                                    camera.mFwd.mZ);
                        }
                    }
                }
            }
        }
    }
    // Turn 1013: with the touch controls the assist is on whenever he is on foot in the 3D view — a thumb cannot hold
    // AIM, turn the camera and fire at once, and the reticle is on the screen all the time there (DrawReticle).
    memcpy(sPeople, sAimPeds, sizeof(sPeople[0]) * static_cast<size_t>(sAimPedCount));
    sPeopleSeen = sAimPedCount;
    if (!camera.mValid || !sTppOn || sTopDown3D || !pViewPed || pViewPed->get_car() ||
        !(port_AimPadHeld() || TouchShown() || sVrView == PortVRPlay::kViewAbove) || !PortSettings::AimAssist() || getenv("REG2_3D_NOAIMASSIST"))
    {
        sAimPedCount = 0;
        return;
    }
    // reG2-3D (turn 806): AIM ASSIST RANGE: CLOSE (0.7), NORMAL (1.0) or FAR (1.4) of the lock and keep reach and cone
    static const float kRangeScale[3] = {0.7f, 1.0f, 1.4f};
    const float rangeScale = kRangeScale[PortSettings::AimAssistRange()];
    const float lockAngle = kAimLockAngle * rangeScale, keepAngle = kAimKeepAngle * rangeScale;
    const float lockRange = kAimLockRange * rangeScale, keepRange = kAimKeepRange * rangeScale;
    const float eye[3] = {camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ};
    const bool haveShooter = sFocusValid;
    const float shooter[3] = {sFocus[0], sFocus[1], sFocus[2] + 0.10f};
    int best = -1;
    float bestScore = 0.0f;
    int keep = -1; // the body locked last frame, if it is still in the wider keep zone with a clear line
    for (int i = 0; i < sAimPedCount; i++)
    {
        const AimPed& per = sAimPeds[i];
        const float chest = per.mZ + per.mHeight * 0.55f;
        const float rx = per.mX - eye[0];
        const float ry = per.mY - eye[1];
        const float rz = chest - eye[2];
        const float len = sqrtf(rx * rx + ry * ry + rz * rz);
        if (len < 0.10f)
        {
            continue;
        }
        const float dot = (rx * camera.mFwd.mX + ry * camera.mFwd.mY + rz * camera.mFwd.mZ) / len;
        if (dot <= 0.0f)
        {
            continue; // behind the camera
        }
        const float angle = acosf(dot > 1.0f ? 1.0f : dot);
        const bool isPrev = prevPed != nullptr && per.mPed == prevPed;
        if (angle > (isPrev ? keepAngle : lockAngle))
        {
            continue;
        }
        if (haveShooter)
        {
            // Out of reach, or behind a wall: not a target (turn 779). The body already locked gets the keep reach.
            const float sx = per.mX - shooter[0], sy = per.mY - shooter[1], sz = chest - shooter[2];
            const float reach = isPrev ? keepRange : lockRange;
            if (sx * sx + sy * sy + sz * sz > reach * reach)
            {
                continue;
            }
            const float target[3] = {per.mX, per.mY, chest};
            if (!AimLineClear(shooter, target))
            {
                continue;
            }
        }
        if (isPrev)
        {
            keep = i;
        }
        if (angle > lockAngle)
        {
            continue; // inside the keep cone only: it holds the lock it has, it cannot take a new one
        }
        const float score = static_cast<float>(per.mClass) * 2.0f * lockAngle + angle;
        if (best < 0 || score < bestScore)
        {
            best = i;
            bestScore = score;
        }
    }
    // reG2-3D (turn 782): the sticky lock — the body held keeps the lock unless a better class came inside the cone.
    if (keep >= 0 && (best < 0 || sAimPeds[keep].mClass <= sAimPeds[best].mClass))
    {
        best = keep;
    }
    if (best >= 0)
    {
        const AimPed& per = sAimPeds[best];
        const float chest = per.mZ + per.mHeight * 0.55f;
        // reG2-3D (turn 779, turn 831): the lead — the game's bullets are slow (0.2 of a cell a step), so a body on
        // the move is aimed where it will be when the bullet gets there: the flight time solved over the distance to
        // that point (a body running away or closing in is farther or nearer by then), never more than kAimLeadMax
        // cells ahead.
        float leadX = 0.0f, leadY = 0.0f;
        if (haveShooter && per.mPed && per.mPed->mGameObject)
        {
            const float vx = ToF(per.mPed->mGameObject->mVelocityVector.x);
            const float vy = ToF(per.mPed->mGameObject->mVelocityVector.y);
            // reG2-3D (turn 806): AIM LEAD off aims where the body is now
            const float speed = PortSettings::AimLead() ? AimLeadSpeed() : 0.0f;
            if (speed > 1e-4f && (vx != 0.0f || vy != 0.0f))
            {
                const float sx = per.mX - shooter[0], sy = per.mY - shooter[1];
                float flight = sqrtf(sx * sx + sy * sy) / speed;
                for (int pass = 0; pass < 3; pass++)
                {
                    const float ix = per.mX + vx * flight - shooter[0];
                    const float iy = per.mY + vy * flight - shooter[1];
                    flight = sqrtf(ix * ix + iy * iy) / speed;
                }
                leadX = vx * flight;
                leadY = vy * flight;
                const float lead = sqrtf(leadX * leadX + leadY * leadY);
                if (lead > kAimLeadMax)
                {
                    leadX *= kAimLeadMax / lead;
                    leadY *= kAimLeadMax / lead;
                }
            }
        }
        sAimLocked = true;
        sAimLockClass = per.mClass;
        sAimLockPed = per.mPed; // reG2-3D (turn 775): the shot's vertical half reads it
        // reG2-3D (turn 782, turn 831): the lock point sits on the body (with the lead). The ease that was here moved
        // the point towards the body a fraction of a frame at a time, which left a body on the move the lock point
        // behind it by its own speed times the ease's 0.08 s (a running body 0.15 cells): the aim and the reticle now
        // follow it exactly.
        sAimLockX = per.mX + leadX;
        sAimLockY = per.mY + leadY;
        sAimLockZ = chest;
        if (getenv("REG2_3D_AIMDBG"))
        {
            static Uint64 sNext;
            const Uint64 nowMs = SDL_GetTicks();
            if (nowMs >= sNext)
            {
                sNext = nowMs + 250;
                LogLine("[aimdbg] ped %.2f %.2f z %.2f vel %.4f %.4f lead %.2f %.2f lock %.2f %.2f shooter %.2f %.2f speed %.3f health %d\n",
                        per.mX, per.mY, per.mZ, per.mPed && per.mPed->mGameObject ? ToF(per.mPed->mGameObject->mVelocityVector.x) : 0.0f,
                        per.mPed && per.mPed->mGameObject ? ToF(per.mPed->mGameObject->mVelocityVector.y) : 0.0f, leadX, leadY,
                        sAimLockX, sAimLockY, shooter[0], shooter[1], AimLeadSpeed(), per.mPed ? per.mPed->get_health() : -1);
            }
        }
        const float world[3] = {sAimLockX, sAimLockY, sAimLockZ};
        ProjectToHud(camera, world, &sAimLockScreenX, &sAimLockScreenY);
    }
    if (const char* pDbg = getenv("REG2_3D_AIMDBG"))
    {
        static int sLastClass = -1;
        static const void* sLastPed;
        const void* nowPed = sAimLocked ? static_cast<const void*>(sAimPeds[best].mPed) : nullptr;
        if ((pDbg[0] && sAimLockClass != sLastClass) || nowPed != sLastPed)
        {
            sLastClass = sAimLockClass;
            sLastPed = nowPed;
            LogLine("[aimdbg] aim ped lock %d class %d (%s) at %.2f %.2f %.2f, %d bodies noted\n", sAimLocked ? 1 : 0,
                    sAimLockClass, sAimLockClass == 0 ? "aggressor" : (sAimLockClass == 1 ? "armed" : "ordinary"),
                    sAimLockX, sAimLockY, sAimLockZ, sAimPedCount);
        }
    }
    sAimPedCount = 0;
}

// PLAN-VR: the point the left pistol of the pair is on, resolved as the right one's (ResolveAimedPed) and kept beside it.
// The shots ask for the one of the hand that fires (PortVRPlay::FiringHand), its dot of light by sAimDotLeft.
struct LeftAim
{
    float mAt[3], mHitZ, mYaw;
    bool mValid;
    float mSeen[3];
    bool mSeenValid;
};
static LeftAim sLeftAim;
static bool sAimDotLeft;

static bool AimsLeft()
{
    return sAimDotLeft || PortVRPlay::FiringHand() == 0;
}

// Before the right hand's, which leaves its own results and forgets the bodies of the frame.
static void ResolveLeftAim(const PortPass3D::Camera& gun, const Ped* pViewPed)
{
    const int bodies = sAimPedCount;
    Ped* const pLocked = sAimLockPed;
    ResolveAimedPed(gun, pViewPed);
    sAimPedCount = bodies;
    sAimLockPed = pLocked;
    sLeftAim = {{sAimPointX, sAimPointY, sAimPointZ}, sAimPointHitZ, sAimPointValid ? sAimPointYaw : atan2f(gun.mFwd.mX, gun.mFwd.mY),
                sAimPointValid, {sAimSeen[0], sAimSeen[1], sAimSeen[2]}, sAimSeenValid};
}

// reG2-3D (turn 775): the aim assist's exports (frame3d.hpp).
bool TppAimTarget(float* pX, float* pY, float* pZ, float* pScreenX, float* pScreenY)
{
    if (!sAimLocked)
    {
        return false;
    }
    if (pX) *pX = sAimLockX;
    if (pY) *pY = sAimLockY;
    if (pZ) *pZ = sAimLockZ;
    if (pScreenX) *pScreenX = sAimLockScreenX;
    if (pScreenY) *pScreenY = sAimLockScreenY;
    return true;
}

// reG2-3D (turn 775): the locked body, for twin_stick.cpp's VerticalAssist.
void* TppAimTargetPed()
{
    return sAimLocked && !AimsLeft() ? static_cast<void*>(sAimLockPed) : nullptr;
}

// reG2-3D (turn 999): the point under the crosshair for the 3D shots' free aim (ResolveAimedPed above): false with no
// camera yet, or on a level look where the ray meets nothing.
bool TppAimPoint(float* pX, float* pY, float* pZ)
{
    if (!sAimPointValid)
    {
        return false;
    }
    if (pX) *pX = sAimPointX;
    if (pY) *pY = sAimPointY;
    if (pZ) *pZ = sAimPointZ;
    return true;
}

// Turn 1068: where a shot of the player's has to go to land on the reticle: the locked body's chest (the reticle sits
// on it), else the point under the crosshair. `pHitZ` the level the game's bullet has to be on there.
bool TppShotAim(float out[3], float* pHitZ)
{
    if (AimsLeft())
    {
        memcpy(out, sLeftAim.mAt, sizeof(sLeftAim.mAt));
        *pHitZ = sLeftAim.mHitZ;
        return sLeftAim.mValid;
    }
    if (sAimLocked && sAimLockPed)
    {
        const Sprite* pSprite = sAimLockPed->mGameObject ? sAimLockPed->GetSprite() : nullptr;
        out[0] = sAimLockX;
        out[1] = sAimLockY;
        out[2] = sAimLockZ;
        *pHitZ = pSprite ? ToF(pSprite->mZpos) : sAimLockZ;
        return true;
    }
    *pHitZ = sAimPointHitZ;
    return TppAimPoint(&out[0], &out[1], &out[2]);
}

// PLAN-VR: he drives, and what ATTACK fires goes where he looks: the roof guns and the guns in the nose. Oil, mines and
// bombs are only dropped.
bool CarGunAims()
{
    const Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : nullptr;
    const Ped* pPed = pPlayer ? pPlayer->mPlayerPed : nullptr;
    if (!pPed || !pPed->get_car() || pPed->get_car()->GetDriver() != pPed)
    {
        return false;
    }
    switch (pPlayer->mCurrWeaponIdx)
    {
        case weapon_type::car_smg:
        case weapon_type::tank_main_gun:
        case weapon_type::fire_truck_gun:
        case weapon_type::fire_truck_flamethrower:
        case weapon_type::army_gun_jeep:
            return true;
        default:
            return false;
    }
}

float TppAimYaw()
{
    if (!spStep && PortVR::Running() && InGunRoom())
    {
        return sFocusAngle + sRoomTurn; // the gun goes with the room, not with the head
    }
    const bool left = AimsLeft();
    if (sAimLocked && sFocusValid && !left)
    {
        const float dx = sAimLockX - sFocus[0];
        const float dy = sAimLockY - sFocus[1];
        if (dx * dx + dy * dy > 1e-4f)
        {
            return atan2f(dx, dy);
        }
    }
    if (left ? sLeftAim.mValid : sAimPointValid)
    {
        // Head for the point under the crosshair from where the shooter stands now: the point is from the last
        // frame's camera, and a step's movement would otherwise put the shot a little beside it.
        Player* pPlayer = gGame_0x40 ? gGame_0x40->mDrawPlayer : nullptr;
        Ped* pPed = pPlayer ? pPlayer->GetCameraModePed() : nullptr;
        const Sprite* pSprite = pPed ? pPed->GetSprite() : nullptr;
        if (pSprite)
        {
            const float dx = (left ? sLeftAim.mAt[0] : sAimPointX) - ToF(pSprite->mXy.x);
            const float dy = (left ? sLeftAim.mAt[1] : sAimPointY) - ToF(pSprite->mXy.y);
            if (dx * dx + dy * dy > 1e-4f)
            {
                return atan2f(dx, dy);
            }
        }
        return left ? sLeftAim.mYaw : sAimPointYaw;
    }
    return left ? sLeftAim.mYaw : CameraYaw();
}

// Whether the crosshair's ray runs `reach` cells from the eye without meeting the level's walls, roofs or ground.
// Long steps with a wide probe while there is room, short ones with a thin probe beside a surface, so a ray that only
// passes close to the street or a corner is not taken for a blocked one.
static bool CrosshairReaches(const float* eye, const float* dir, float reach)
{
    const float kWide = 0.03f, kWideStep = 0.05f, kThin = 0.01f, kThinStep = 0.018f;
    float d = kThinStep;
    while (d < reach)
    {
        const PortPass3D::Vec3 p = {eye[0] + dir[0] * d, eye[1] + dir[1] * d, eye[2] + dir[2] * d};
        if (!CameraBlocked(p, kWide, kWide))
        {
            d += kWideStep;
            continue;
        }
        if (CameraBlocked(p, kThin, kThin))
        {
            return false;
        }
        d += kThinStep;
    }
    return true;
}

// PLAN-VR (turn 1119): what the player looks at with a headset on. Nobody points his nose at a thing: the eyes are up to a
// few degrees beside it. So a thing the line runs through is taken first, then the one nearest to it within `kNear`; the one
// looked at so far is kept a little longer (`kKeep`), or the picture changes with every tremble of the head. What the eye is
// inside of (his own car) is not looked at.
static bool ResolveSeen(const float eye[3], const float dir[3])
{
    const float kNear = 0.060f, kKeep = 0.110f; // radians beside the thing's edge
    static AimSprite sKept;
    static bool sHasKept;
    int best = -1;
    float least = 1e9f, away = 0.0f;
    for (int i = 0; i < sAimSpriteCount; i++)
    {
        const AimSprite& s = sAimSprites[i];
        float t = 0.0f, score;
        const float middle[3] = {s.mX, s.mY, s.mZ + 0.5f * (s.mMin[2] + s.mMax[2])};
        const float to[3] = {middle[0] - eye[0], middle[1] - eye[1], middle[2] - eye[2]};
        const float length = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        if (length < 0.05f || length > kAimSpriteRange)
        {
            continue;
        }
        // The same thing as before: its picture, about where it was (a car drives on).
        const bool kept = sHasKept && s.mType == sKept.mType && s.mSprite == sKept.mSprite && s.mRemap == sKept.mRemap &&
                          fabsf(s.mX - sKept.mX) + fabsf(s.mY - sKept.mY) < 0.8f;
        if (RayMeetsAimSprite(s, eye, dir, &t))
        {
            if (t <= 0.0f)
            {
                continue; // the eye is in it
            }
            score = t * 1e-3f - 1.0f; // the nearest of those the line runs through
        }
        else
        {
            const float ahead = (to[0] * dir[0] + to[1] * dir[1] + to[2] * dir[2]) / length;
            const float half = 0.25f * fminf(s.mMax[0] - s.mMin[0] + s.mMax[1] - s.mMin[1], 2.0f); // between its length and its width
            const float beside = acosf(ahead > 1.0f ? 1.0f : (ahead < -1.0f ? -1.0f : ahead)) - atanf(half / length);
            if (beside > (kept ? kKeep : kNear))
            {
                continue;
            }
            score = fmaxf(beside, 0.0f) - (kept ? 0.06f : 0.0f);
            t = length - half;
        }
        if (score < least)
        {
            least = score;
            best = i;
            away = t;
        }
    }
    sHasKept = false;
    if (best < 0)
    {
        return false;
    }
    const AimSprite& s = sAimSprites[best];
    const float to[3] = {s.mX - eye[0], s.mY - eye[1], s.mZ + 0.5f * (s.mMin[2] + s.mMax[2]) - eye[2]};
    const float length = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
    const float straight[3] = {to[0] / length, to[1] / length, to[2] / length};
    if (!CrosshairReaches(eye, least < -0.5f ? dir : straight, fmaxf(away - kAimSpritePad, 0.0f)))
    {
        return false;
    }
    sAimedSprite = sKept = s;
    sHasKept = true;
    return true;
}

// Turn 1158: the first-person body with something in its hands turns with the view, not with the game's body: that one
// turns in steps of a quarter of a degree, thirty times a second, and the gun shook in every turn. After BuildCamera: the body was
// handed in with the last frame's look. Turn 1161: how the hands move against the view is PortGunSwing's.
static void SwayWithLook(const PortPass3D::Camera& camera)
{
    static PortGunSwing::Swing sSwing;
    static float sWas[2], sPlace[2], sJump, sWalked[2];
    static int sFrame = -10;
    const float look[2] = {sViewYaw, EyePitch()};
    const float moved[2] = {YawDelta(look[0], sWas[0]), look[1] - sWas[1]};
    const float way[2] = {sFocus[0] - sPlace[0], sFocus[1] - sPlace[1]};
    const bool follows = sFrameCounter - sFrame <= 2 && sFrameCounter != sFrame && fabsf(moved[0]) < 0.6f &&
                         way[0] * way[0] + way[1] * way[1] < 0.25f;
    PortGunSwing::Input in;
    if (follows)
    {
        const float c = cosf(sViewYaw), s = sinf(sViewYaw);
        const float right = camera.mRight.mX * c - camera.mRight.mY * s > 0.0f ? 1.0f : -1.0f; // which way the yaw grows
        const float speed[2] = {right * (way[0] * c - way[1] * s) / sWalkDt, (way[0] * s + way[1] * c) / sWalkDt};
        const float k = 1.0f - expf(-sWalkDt / 0.05f); // his place comes in the game's own steps
        for (int i = 0; i < 2; i++)
        {
            sWalked[i] += (speed[i] - sWalked[i]) * k;
            in.mWalk[i] = sWalked[i];
            in.mTurn[i] = moved[i] / sWalkDt * (i == 0 ? right : 1.0f);
        }
        in.mRise = (sOwnJump - sJump) / sWalkDt;
        in.mAir = sOwnJump > 0.004f;
        in.mPhase = sFpGait.mPhase;
        in.mSwing = sFpGait.mSwing;
        in.mRun = sFpGait.mRun;
        in.mHeavy = sFpGait.mHeavy;
        in.mReady = sFpGait.mReady;
    }
    else
    {
        sSwing = PortGunSwing::Swing();
        sWalked[0] = sWalked[1] = 0.0f;
    }
    for (int i = 0; i < 2; i++)
    {
        sWas[i] = look[i];
        sPlace[i] = sFocus[i];
    }
    sJump = sOwnJump;
    sFrame = sFrameCounter;
    if (PortVR::Running() || OwnBoardingNow() || sInVehicle)
    {
        return;
    }
    const PortGunSwing::Pose pose = sSwing.Step(in, sWalkDt);
    PortGunSwing::Pose hands[2] = {pose, pose};
    if (sOwnGun == weapon_type::dual_pistol)
    {
        sSwing.Pair(in, pose, hands);
    }
    PortModels3DDraw::TurnEyeBody(sViewYaw, look[1] * (look[1] > 0.0f ? sFpTiltUp : sFpHandsFull), hands[1].mMove, hands[1].mTurn,
                                  hands[0].mMove, hands[0].mTurn);
}

// Which model the middle of the screen (from above: the reticle) is on, once the frame's models are all noted (the game's sprites are drawn
// before PresentTpp, the props' models inside it, so the call comes after those).
static void ResolveAimedSprite(const PortPass3D::Camera& camera, bool eyes = false)
{
    sAimedSpriteValid = false;
    int hidden = -1; // the sprite of a model that is behind a wall, for the debug line
    // The note list holds this frame's models; the next frame starts empty (the model passes fill it again).
    if (camera.mValid && sAimSpriteCount > 0)
    {
        const float eye[3] = {camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ};
        float dir[3] = {camera.mFwd.mX, camera.mFwd.mY, camera.mFwd.mZ};
        // Turn 1158: from above the reticle goes about the screen, and it is what points. With sprites for looks there is
        // nothing to show: the thing itself is that picture.
        bool points = true;
        if (sTopDown3D && !eyes)
        {
            float x = 0.0f, y = 0.0f;
            points = !sSpriteLook && gViewCamera && PortTwinStick::ReticleAt(&x, &y);
            if (points)
            {
                const float up = (1.0f - 2.0f * y / static_cast<float>(gViewCamera->mScreenPxHeight)) * camera.mTanHalfFov;
                const float right = (2.0f * x / static_cast<float>(gViewCamera->mScreenPxWidth) - 1.0f) * camera.mTanHalfFov * camera.mAspect;
                dir[0] += camera.mRight.mX * right + camera.mUp.mX * up;
                dir[1] += camera.mRight.mY * right + camera.mUp.mY * up;
                dir[2] += camera.mRight.mZ * right + camera.mUp.mZ * up;
                const float length = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
                dir[0] /= length, dir[1] /= length, dir[2] /= length;
            }
        }
        float best = kAimSpriteRange;
        sAimedSpriteValid = eyes && ResolveSeen(eye, dir);
        for (int i = 0; i < sAimSpriteCount && !eyes && points; i++)
        {
            float t = 0.0f;
            if (RayMeetsAimSprite(sAimSprites[i], eye, dir, &t) && t < best)
            {
                best = t;
                sAimedSprite = sAimSprites[i];
                sAimedSpriteValid = true;
            }
        }
        // Turn 1043: not through a wall. The nearest model decides: whatever is behind it is farther along the same ray.
        if (sAimedSpriteValid && !eyes && !CrosshairReaches(eye, dir, best))
        {
            sAimedSpriteValid = false;
            hidden = sAimedSprite.mSprite;
        }
    }
    if (getenv("REG2_3D_AIMDBG"))
    {
        static int sLast = -1;
        const int now = sAimedSpriteValid ? static_cast<int>(sAimedSprite.mSprite) : -1;
        static int sLastHidden = -1;
        if (hidden != sLastHidden)
        {
            sLastHidden = hidden;
            LogLine("[aimdbg] behind a wall: sprite %d\n", hidden);
        }
        if (now != sLast)
        {
            sLast = now;
            LogLine("[aimdbg] aimed sprite %d (type %d, palette %d)\n", sAimedSpriteValid ? sAimedSprite.mSprite : -1,
                    sAimedSpriteValid ? sAimedSprite.mType : -1, sAimedSpriteValid ? sAimedSprite.mPalette : -1);
        }
        // The note list is worth reading before it is dropped: it says whether there was anything to aim at at all.
        static Uint64 sNextDump;
        const Uint64 nowMs = SDL_GetTicks();
        if (nowMs >= sNextDump)
        {
            sNextDump = nowMs + 1000;
            LogLine("[aimdbg] %d sprites noted\n", sAimSpriteCount);
            for (int i = 0; i < sAimSpriteCount; i++)
            {
                LogLine("[aimdbg]   %d type %d sprite %d at %.2f %.2f %.2f angle %.2f box y %.2f..%.2f z %.2f..%.2f\n", i,
                        (int)sAimSprites[i].mType, (int)sAimSprites[i].mSprite, sAimSprites[i].mX, sAimSprites[i].mY,
                        sAimSprites[i].mZ, sAimSprites[i].mAngle, sAimSprites[i].mMin[1], sAimSprites[i].mMax[1],
                        sAimSprites[i].mMin[2], sAimSprites[i].mMax[2]);
            }
        }
    }
    if (PortVR::Running())
    {
        sSolidProps.clear();
        for (int i = 0; i < sAimSpriteCount; i++)
        {
            const AimSprite& s = sAimSprites[i];
            const float dx = s.mX - sFocus[0], dy = s.mY - sFocus[1];
            if (s.mSolid && s.mType != sprite_types_enum::car_2 && dx * dx + dy * dy < 9.0f)
            {
                sSolidProps.push_back(s);
            }
        }
    }
    sAimSpriteCount = 0;
}

bool TppAimedSprite(int* pType, short* pSprite, int* pPalette, short* pRemap)
{
    if (!sAimedSpriteValid)
    {
        return false;
    }
    if (pType)
    {
        *pType = sAimedSprite.mType;
    }
    if (pSprite)
    {
        *pSprite = static_cast<s16>(sAimedSprite.mSprite);
    }
    if (pPalette)
    {
        *pPalette = sAimedSprite.mPalette;
    }
    if (pRemap)
    {
        *pRemap = static_cast<s16>(sAimedSprite.mRemap);
    }
    return true;
}

bool TppAimedPlace(float top[3], bool* pStands)
{
    if (!sAimedSpriteValid)
    {
        return false;
    }
    top[0] = sAimedSprite.mX;
    top[1] = sAimedSprite.mY;
    top[2] = sAimedSprite.mZ + sAimedSprite.mMax[2] - kAimSpritePad;
    // A car, or something to be taken; not a lamp post, a bush or a hydrant.
    *pStands = sAimedSprite.mType != sprite_types_enum::car_2 && sAimedSprite.mSolid;
    return true;
}

bool TppArrow(const float* pTarget, const float* pCharacter, float* pScreenX, float* pScreenY, float* pSin,
              float* pCos)
{
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    if (!gViewCamera || !camera.mValid || !pTarget || !pCharacter)
    {
        return false;
    }
    // How close the target has to be: the top-down arrow is a ring around the character that points the way from
    // anywhere on the map, but this view already shows the street the target stands in, and a marker drawn over a
    // building two districts away is only something in front of the picture. REG2_3D_ARROW_RANGE sets it in cells.
    static const float sRange = [] {
        const char* pSwitch = getenv("REG2_3D_ARROW_RANGE");
        const float value = pSwitch && *pSwitch ? static_cast<float>(atof(pSwitch)) : 30.0f;
        return value > 0.0f ? value : 30.0f;
    }();
    const float dx = pTarget[0] - pCharacter[0];
    const float dy = pTarget[1] - pCharacter[1];
    const float dz = pTarget[2] - pCharacter[2];
    const float distSq = dx * dx + dy * dy + dz * dz; // not `far`: a Win32 macro (minwindef.h) on Windows
    // REG2_3D_ARROWDBG=1: why the arrow is where it is, on every change of state. A marker that does not show up is
    // out of reach, behind the camera or off the screen, and the three look the same on a screenshot.
    const auto report = [pTarget](int state, const char* pWhat) {
        if (!getenv("REG2_3D_ARROWDBG"))
        {
            return;
        }
        // One line per arrow and state: the frame's arrows are serviced one after the other, so a single "last" slot
        // would print every one of them on every frame.
        struct Seen
        {
            float mX, mY;
            int mState;
        };
        static Seen sSeen[8];
        static int sNext;
        for (int i = 0; i < 8; i++)
        {
            if (sSeen[i].mState == state && fabsf(sSeen[i].mX - pTarget[0]) < 0.01f &&
                fabsf(sSeen[i].mY - pTarget[1]) < 0.01f)
            {
                return;
            }
        }
        sSeen[sNext] = {pTarget[0], pTarget[1], state};
        sNext = (sNext + 1) % 8;
        fprintf(stderr, "[arrow] target %.2f %.2f %.2f: %s\n", pTarget[0], pTarget[1], pTarget[2], pWhat);
    };
    if (distSq > sRange * sRange)
    {
        char text[64];
        snprintf(text, sizeof(text), "%.1f cells off, over the %.0f of its range: hidden", sqrtf(distSq), sRange);
        report(0, text);
        return false;
    }
    float tx = 0.0f, ty = 0.0f;
    if (!ProjectToHud(camera, pTarget, &tx, &ty))
    {
        report(1, "behind the camera: hidden");
        return false;
    }
    if (tx < 0.0f || tx > static_cast<float>(gViewCamera->mScreenPxWidth) || ty < 0.0f ||
        ty > static_cast<float>(gViewCamera->mScreenPxHeight))
    {
        char text[96];
        snprintf(text, sizeof(text), "off the screen at %.1f,%.1f: hidden", tx, ty);
        report(2, text);
        return false;
    }
    {
        char text[96];
        snprintf(text, sizeof(text), "%.1f cells away, shown at %.1f,%.1f", sqrtf(distSq), tx, ty);
        report(3, text);
    }
    float cx = static_cast<float>(gViewCamera->mScreenPxWidth) * 0.5f;
    float cy = static_cast<float>(gViewCamera->mScreenPxHeight) * 0.5f;
    ProjectToHud(camera, pCharacter, &cx, &cy); // the character is normally on screen; the middle of it will do if not
    // The arrow's own up axis in screen pixels, the direction the top-down arrow points in as well: from the
    // character towards the target, so a marker on the target still says which way the target lies.
    const float sx = tx - cx;
    const float sy = ty - cy;
    const float len = sqrtf(sx * sx + sy * sy);
    if (len < 1.0f)
    {
        *pSin = 0.0f;
        *pCos = 1.0f;
    }
    else
    {
        // Ang16's rotation maps the sprite's up (0,-1) to (-sin, -cos): the HUD turns these two into its own angle.
        *pSin = -sx / len;
        *pCos = -sy / len;
    }
    *pScreenX = tx;
    *pScreenY = ty;
    return true;
}

// The sprite layer of the 3D view: every sprite the game draws this frame is replaced by its model and its 2D quad —
// and the offset shadow the game draws under it — never reaches the screen. The instance is registered here, inside the
// game's own draw, so the position, the facing and the animation frame are the ones the top-down view would use:
// the two views share the game's logic and differ only in how the frame is rendered.
// A pedestrian that is no longer on its feet: killed, knocked down, lying there or on the way down. The game keeps a
// sprite for the body, so without this the 3D view stood the model back up where it fell.
bool PedIsDown(Char* pChar)
{
    // The driver a carjacker is pulling out is immobilized as well, but the car door's frame holds him; the tick before
    // it he has no animation state yet.
    if (pChar->mAnimationState == Char_Anim_state::Getting_pulled_out_of_car_8 ||
        pChar->mPedState2 == ped_state_2::ped2_at_car_door_17)
    {
        return false;
    }
    if (pChar->mPedState1 == ped_state_1::dead_9 || pChar->mPedState1 == ped_state_1::immobilized_8)
    {
        return true;
    }
    switch (pChar->mPedState2)
    {
        case ped_state_2::ped2_dead_15:
        case ped_state_2::lying_on_floor_22:
        case ped_state_2::knocked_down_25:
        case ped_state_2::knocked_fatal_26:
        case ped_state_2::falling_19:
            return true;
        default:
            break;
    }
    // The animation state is what the game chooses the sprite's pose from, and the ped states above miss the
    // ordinary knock-downs: a body hit by a car, a punch or a blast goes through Knocked_Down_Hit_Front/Behind or
    // straight into a lying pose while ped_state_2 is still 'knocked_recover_24' (which restores the state it had
    // before) — the top-down sprite lies on the road and the 3D body stood there. The lying poses are the frames
    // the game's ped block draws the body flat with (see the offsets read in the body's own branch).
    switch (pChar->mAnimationState)
    {
        case Char_Anim_state::Lying_On_Floor_10:
        case Char_Anim_state::Normal_Fall_11:
        case Char_Anim_state::Lethal_Fall_12:
        case Char_Anim_state::Lying_Pose_13:
        case Char_Anim_state::Lying_Pose_14:
        case Char_Anim_state::Knocked_Down_Hit_Front_15:
        case Char_Anim_state::Knocked_Down_Hit_Behind_16:
        case Char_Anim_state::Lying_Pose_19:
        case Char_Anim_state::Lying_Pose_20:
        case Char_Anim_state::Charred_Corpse_21:
        case Char_Anim_state::Electrocuted_17:
            return true;
        default:
            return false;
    }
}

// A head the sprite paints in the skin's own hue has no hair on it (the Krishnas).
const int kPedShaven = PortModels3DDraw::kPedShavenHead;

bool ShavenHead(const PedLook& look)
{
    return HueApart(look.mColours[3], look.mColours[2]) < 0.06f;
}

// A number a person keeps for as long as he lives, on foot and at the wheel: what his head and his figure are picked by.
// `pPed` he himself; a driver thrown out of the traffic keeps the number he had there.
unsigned long long PersonHash(const void* pKey)
{
    return static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(pKey)) * 2654435761ull;
}

const void* PersonKey(const Ped* pPed)
{
    const unsigned int thrown = PortTrafficDriver::ThrownKey(pPed);
    return thrown ? reinterpret_cast<const void*>(static_cast<uintptr_t>(thrown)) : pPed;
}

// The body a person has: the model file, the figure it is given (PortModels3DDraw::PedPhysique) and its height. A third is the
// file's own. The game draws every pedestrian from one of three bodies, all of them men; ped_400.glb is a woman's.
struct PedFigure
{
    int mModel;
    int mPhysique;
    float mTall; // times the look's own scale
    bool mWoman;
};

PedFigure FigureOf(const void* pKey, int graphicType, const PedLook& look, bool isPlayer)
{
    using namespace PortModels3DDraw;
    PedFigure figure = {PortModels3D::FindPedByOrdinal(graphicType), kPhysiqueAverage, 1.0f, false};
    if (isPlayer)
    {
        return figure;
    }
    unsigned long long hash = PersonHash(pKey);
    hash ^= hash >> 15; // (the head is picked from the bits as they are)
    hash *= 0x9E3779B97F4A7C15ull;
    const int woman = PortModels3D::FindPedByOrdinal(3);
    // REG2_3D_WOMEN=<percent>: how many of those who can be are women.
    static const char* pWomen = getenv("REG2_3D_WOMEN");
    if (woman >= 0 && look.mWomen > 0 && static_cast<int>((hash >> 40) % 100) < (pWomen ? atoi(pWomen) : look.mWomen))
    {
        figure.mModel = woman;
        figure.mWoman = true;
    }
    static const int kStreet[10] = {kPhysiqueAverage, kPhysiqueAverage, kPhysiqueAverage, kPhysiqueLean, kPhysiqueLean, kPhysiqueLean,
                                    kPhysiqueAthletic, kPhysiqueStocky, kPhysiqueStocky, kPhysiqueHeavy};
    // Whoever wears a vest or a gang's colours is fit, or broad.
    static const int kFit[10] = {kPhysiqueAverage, kPhysiqueAverage, kPhysiqueAverage, kPhysiqueAverage, kPhysiqueLean, kPhysiqueAthletic,
                                 kPhysiqueAthletic, kPhysiqueAthletic, kPhysiqueStocky, kPhysiqueStocky};
    figure.mPhysique = (graphicType == ped_graphic_type::civilian_0 ? kStreet : kFit)[(hash >> 48) % 10];
    figure.mTall = 0.970f + 0.060f * static_cast<float>((hash >> 54) % 16) / 15.0f;
    // REG2_3D_PHYSIQUE=<0..4>: everybody has this figure.
    static const char* pPhysique = getenv("REG2_3D_PHYSIQUE");
    if (pPhysique)
    {
        figure.mPhysique = atoi(pPhysique);
    }
    return figure;
}

// A mission's disguise (Penal Ties: the prisoner's clothes, then the policeman's) changes what the player wears, not who he
// is: his skin and his hair stay those of his own look. In a network game the look is the player's own, head and all.
void KeepHeroHead(PedLook* pLook)
{
    if (bStartNetworkGame)
    {
        return;
    }
    PedLook hero;
    ReadPedLook(sprite_types_enum::ped_3, 158, palette_types_enum::ped_remaps_4, ped_remap_enum::ped_remap_player, nullptr, &hero);
    if (hero.mValid)
    {
        memcpy(pLook->mColours[2], hero.mColours[2], sizeof(hero.mColours[2]));
        memcpy(pLook->mColours[3], hero.mColours[3], sizeof(hero.mColours[3]));
        pLook->mOutfit |= PortModels3DDraw::kPedOwnFace; // the scientist's mask (ste_zm2) would leave nothing of him
    }
}

// Which haircut, beard and face a body wears.
void PedHeadLook(const void* p, const PedLook& look, bool isPlayer, bool woman, int* pHair, int* pBeard, int* pFace)
{
    int hair, beard, face;
    // The haircut: the ped model carries ten styles (tools/blender/build_ped.py) and a body wears
    // one of them for as long as he lives. Hashed from the person's own address, so it is random
    // down a street and constant for one pedestrian, and it costs no game state (the game has no
    // hairstyle of its own). REG2_3D_PLAYERHAIR=<0..10> picks the player's, since his own address
    // would give him whichever style the allocator happened to produce. The player is the hero:
    // in the vest the crop and the face of GTA2's cover (9, 8), in the jacket those of the man of GTA2's film
    // (10, 9), without a beard, as in his sprite; the stubble of the first is in his skin.
    const unsigned long long hash = PersonHash(p);
    hair = static_cast<int>(hash >> 17) % 10;
    // The facial hair takes the same hash at another depth: half the men are clean-shaven and the
    // rest wear a moustache, a goatee, a full beard or stubble, so a street is not a queue of
    // identical faces. REG2_3D_PLAYERBEARD=<0..4> picks the player's.
    beard = static_cast<int>((hash >> 29) % 8);
    beard = beard >= 4 ? beard - 3 : 0;
    // And the face shape: the jaw, the chin, the nose and the mouth differ in the eight the model
    // carries (three authored, five blended between them). REG2_3D_PLAYERFACE=<0..9> picks the
    // player's.
    face = static_cast<int>((hash >> 21) % 8);
    if (isPlayer)
    {
        // By the option, not by the jacket: in a disguise he keeps his head.
        const bool jacket = PortSettings::HeroJacket();
        if (const char* pPlayerHair = getenv("REG2_3D_PLAYERHAIR"))
        {
            hair = atoi(pPlayerHair);
        }
        else
        {
            hair = jacket ? 10 : 9;
        }
        if (const char* pPlayerBeard = getenv("REG2_3D_PLAYERBEARD"))
        {
            beard = atoi(pPlayerBeard);
        }
        else
        {
            beard = 0;
        }
        if (const char* pPlayerFace = getenv("REG2_3D_PLAYERFACE"))
        {
            face = atoi(pPlayerFace);
        }
        else
        {
            // The hero's own faces (ped_skin_f8, f9): nobody on the street has them.
            face = jacket ? 9 : 8;
        }
    }
    if (look.mHair && !isPlayer)
    {
        const char cut = look.mHair[(hash >> 17) % strlen(look.mHair)];
        hair = cut == '-' ? kPedShaven : cut - '0';
    }
    if (look.mFace && !isPlayer)
    {
        face = look.mFace[(hash >> 21) % strlen(look.mFace)] - '0';
    }
    if (look.mBeard && !isPlayer)
    {
        beard = look.mBeard[(hash >> 29) % strlen(look.mBeard)] - '0';
    }
    if (woman)
    {
        // The long cut, the tail, the bob and the short one, now and then a cap or curls: ped_400.glb has no beards.
        static const int kCuts[12] = {1, 5, 8, 1, 5, 8, 1, 5, 0, 4, 2, 7};
        hair = kCuts[(hash >> 17) % 12];
        beard = 0;
    }
    else if (ShavenHead(look) && !(look.mOutfit & PortModels3DDraw::kPedLongCoat))
    {
        hair = kPedShaven;
        beard = 0;
    }
    *pHair = hair;
    *pBeard = beard;
    *pFace = face;
}

#include "boarding.inl"

// The action clip a body plays (PedClipPlay), kept from frame to frame. The game's own state picks the clip and its
// frame counter the place in it, with the ticks the frame has already stood for the way to the next one, so the motion
// is continuous and keeps the original's pace. `mLie` is how the body went down (the first key of kLie it rests in) and
// `mTurn` 1 while it is drawn the other way round.
struct PedClipState
{
    const void* mKey;
    int mLastFrame;
    PortModels3DDraw::PedClipPlay mPlay;
    int mLie;
    float mTurn;
    BoardGlide mGlide;
};

// Where a body is drawn when that is not where the game has its sprite: at a car's door (boarding.inl).
struct PedPlace
{
    float mAt[3] = {}; // the shift from the sprite
    float mSit = 0.0f; // how far on the seat: the riders' size
    float mTilt[2] = {};
};

// How far a body that lies has come to be let go: 0, then up to 1 at the tick the game stands him up (Char::mLyingOnFloorTimer,
// 20 ticks for a player and 60 for the others; its sprite lies until then and walks from there). 0 for whoever stays down.
float PedGathers(const Char* pChar)
{
    constexpr float kTicks = 7.0f;
    const Ped* pPed = pChar->mpPed;
    if (!pPed || pChar->mPedState2 != ped_state_2::lying_on_floor_22 || pChar->mStateInitPending || pPed->mBf21C.bBusted ||
        pPed->mStoredPedState1 == ped_state_1::dead_9 || pPed->mHealth <= 0)
    {
        return 0.0f;
    }
    return Clamp01(1.0f - static_cast<float>(pChar->mLyingOnFloorTimer) / kTicks);
}

// `swing` is how much of a stride the body shows, `weight` and `angle` come back as the renderer needs them. True for a
// body that is down (or in the air on its way there).
bool PedClipUpdate(Sprite* p, Char* pChar, float swing, float dt, PortModels3DDraw::PedClipPlay* pOut, float* pAngle,
                   float* pSink, PedPlace* pPlace)
{
    static PedClipState sStates[kKeptStates];
    PedClipState& state = KeptState(sStates, p);
    // A sprite seen for the first time, or handed to another body while it was out of the picture.
    const bool fresh = !state.mLastFrame || sFrameCounter - state.mLastFrame > 2;
    if (fresh)
    {
        state.mPlay = PortModels3DDraw::PedClipPlay();
        state.mLie = -1;
        state.mTurn = 0.0f;
        state.mGlide = BoardGlide();
    }
    state.mLastFrame = sFrameCounter;
    PortModels3DDraw::PedClipPlay& play = state.mPlay;

    const int frame = static_cast<int>(pChar->mAnimationFrame);
    // At a car's door the clip, the place in it and the spot he stands on all come from the game's clock.
    BoardPose board;
    BoardReach reach;
    const bool wasBoarding = state.mGlide.mBoarding;
    if (BoardUpdate(p, pChar, wasBoarding ? state.mGlide.mState : -1, state.mGlide.mFrame, &play, &board, &reach))
    {
        BoardGlide& glide = state.mGlide;
        const bool seated = pChar->mAnimationState == Char_Anim_state::Exiting_Car_7 ||
                            pChar->mAnimationState == Char_Anim_state::Getting_pulled_out_of_car_8 ||
                            pChar->mPedState2 == ped_state_2::ped2_at_car_door_17;
        float at[4] = {board.mSpot.mAt[0], board.mSpot.mAt[1], board.mSpot.mAt[2], board.mSpot.mAngle};
        if (!wasBoarding || frame <= 3 || frame > 8)
        {
            glide.mSkipped = false;
        }
        glide.mSkipped = glide.mSkipped || (board.mJump && frame == 4);
        glide.Move(at, true, board.mJump, fresh || (seated && !wasBoarding), dt);
        glide.mState = static_cast<int>(pChar->mAnimationState);
        glide.mFrame = frame;
        if (glide.mSkipped && play.mOver == PedClips::kEnterSeat && glide.mEase > 0.0f)
        {
            play.mClip = PedClips::kEnterDoor;
            play.mAt = 0.0f;
            play.mFrom = -1;
            play.mMix = 1.0f;
            play.mHold = false;
            play.mOverMix = 1.0f - glide.mEase;
        }
        // From his walk into the clip as fast as from his own place to the door's: the two turns are one.
        play.mWeight = board.mPose * (glide.mSkipped ? 1.0f : 1.0f - glide.mEase);
        play.mLegs = 1.0f;
        SetReach(reach, at, 1.0f + (kRiderScale - 1.0f) * board.mSit, &play);
        state.mLie = -1;
        state.mTurn = 0.0f;
        *pSink = 0.0f;
        *pAngle = at[3];
        *pOut = play;
        pPlace->mAt[0] = at[0] - ToF(p->mXy.x);
        pPlace->mAt[1] = at[1] - ToF(p->mXy.y);
        pPlace->mAt[2] = at[2] - SpriteZ(p);
        pPlace->mSit = board.mSit;
        pPlace->mTilt[0] = board.mTilt[0];
        pPlace->mTilt[1] = board.mTilt[1];
        if (sOwnBoarding.mFrame == sFrameCounter && gGame_0x40->mDrawPlayer->GetCameraModePed() == pChar->mpPed)
        {
            memcpy(sOwnBoarding.mAt, at, sizeof(sOwnBoarding.mAt));
        }
        static const bool sBoardDbg = getenv("REG2_3D_CLIPDBG") != nullptr;
        if (sBoardDbg)
        {
            LogLine("[clip] f %d ped %p anim %d frame %d.%d sprite %d | clip %d at %.2f weight %.2f over %d at %.2f mix %.2f | at %.3f %.3f %.3f turn %.2f sit %.2f reach %.2f hold %.2f\n",
                    sFrameCounter, static_cast<const void*>(p), static_cast<int>(pChar->mAnimationState), frame,
                    static_cast<int>(pChar->mFrameTimer), static_cast<int>(p->mTypeSpriteIdx), play.mClip, play.mAt, play.mWeight,
                    play.mOver, play.mOverAt, play.mOverMix, at[0], at[1], at[2], at[3], board.mSit, play.mReach, play.mHold ? play.mHoldMix : 0.0f);
        }
        return false;
    }
    play.mOver = -1;
    play.mReach = 0.0f;
    // How far the frame is through the ticks the game gives it (Char::UpdateAnimState's frame limits).
    const auto at = [pChar](int key, int limit)
    { return static_cast<float>(key) + Clamp01(static_cast<float>(pChar->mFrameTimer) / static_cast<float>(limit + 1)); };
    const int blockBase = PedSpriteBlockBase(static_cast<int>(p->mTypeSpriteIdx));
    const bool down = PedIsDown(pChar);
    int clip = -1;
    float place = 0.0f;
    float rate = 10.0f; // how fast the clip takes the body over, per second
    bool mirror = false;
    bool turned = false;
    play.mLegs = 1.0f;
    *pSink = 0.0f;
    if (down)
    {
        switch (pChar->mAnimationState)
        {
            case Char_Anim_state::Knocked_Down_Hit_Front_15:
                clip = PedClips::kFallFront;
                place = at(frame, frame > 5 ? 3 : 4);
                state.mLie = 0;
                break;
            case Char_Anim_state::Knocked_Down_Hit_Behind_16:
                clip = PedClips::kFallBehind;
                place = at(frame, frame > 5 ? 3 : 4);
                state.mLie = 1;
                break;
            case Char_Anim_state::Normal_Fall_11:
            case Char_Anim_state::Lethal_Fall_12:
                clip = PedClips::kDrop;
                place = at(frame, 1);
                state.mLie = 2;
                break;
            default:
                if (pChar->mPedState2 == ped_state_2::sinking_20)
                {
                    // The game shrinks the sprite over ten ticks; the body goes under with its arms up.
                    clip = PedClips::kDrown;
                    *pSink = 0.42f * Clamp01(1.0f - static_cast<float>(pChar->mTimer) / 10.0f);
                    break;
                }
                if (state.mLie < 0 || state.mLie == 2)
                {
                    // The lying frames: 72 and the burnt 151..155 on the back, 80 on the face with the body turned
                    // round, 156 and 157 on the face ahead. A body that was seen going down stays the way it fell.
                    const int ladder = static_cast<int>(p->mTypeSpriteIdx) - blockBase;
                    const int ahead = ladder == 156 ? 3 : (ladder == 157 ? 4 : state.mLie);
                    state.mLie = ahead >= 0 ? ahead : (ladder == 80 ? 1 : 0);
                }
                clip = PedClips::kLie;
                place = static_cast<float>(state.mLie);
                break;
        }
        // Hit from behind the game turns the body half round and draws it falling backwards: the way it was going.
        turned = state.mLie == 1;
    }
    else
    {
        state.mLie = -1;
        switch (pChar->mAnimationState)
        {
            case Char_Anim_state::Jumping_5:
                clip = PedClips::kJump;
                place = at(frame, pChar->mFrameDelay);
                rate = 16.0f;
                break;
            case Char_Anim_state::Punching_4:
            {
                const auto* pWeapon = pChar->mpPed ? pChar->mpPed->mSelectedWeapon : nullptr;
                const int type = pWeapon ? pWeapon->GetWeaponType() : -1;
                // A bottle or a grenade is thrown by JointPose; the fists are the frames 115..130.
                if (type != weapon_type::molotov && type != weapon_type::grenade)
                {
                    clip = PedClips::kPunch;
                    place = at(frame, 2);
                    // The civilians' frames strike with the right hand, the other two blocks with the left.
                    mirror = blockBase != 0;
                    play.mLegs = 1.0f - Clamp01(swing * 1.5f);
                }
                break;
            }
            default:
                break;
        }
    }
    if (clip < 0)
    {
        play.mWeight = play.mWeight - dt * 8.0f;
        if (play.mWeight <= 0.0f)
        {
            play.mWeight = 0.0f;
            play.mClip = -1;
        }
    }
    else
    {
        if (clip != play.mClip || mirror != play.mMirror)
        {
            const bool cross = play.mClip >= 0 && play.mWeight > 0.3f && turned == (state.mTurn > 0.5f);
            play.mFrom = cross ? play.mClip : -1;
            play.mFromMirror = play.mMirror;
            play.mFromAt = play.mAt;
            play.mMix = cross ? 0.0f : 1.0f;
            play.mClip = clip;
            play.mMirror = mirror;
            play.mAt = place;
        }
        else if (clip == PedClips::kPunch)
        {
            // Blow after blow: from the last frame the clip goes on into the first one (ClipKeys reads it as a ring).
            const float count = static_cast<float>(PedClips::kRange[clip][1]);
            const float to = place < play.mAt - 0.5f * count ? place + count : place;
            play.mAt += (to - play.mAt) * Clamp01(dt * 30.0f);
            play.mAt -= play.mAt >= count ? count : 0.0f;
        }
        else if (place < play.mAt - 1.0f)
        {
            play.mAt = place; // the clip starts over
        }
        else
        {
            play.mAt += (place - play.mAt) * Clamp01(dt * 30.0f);
        }
        play.mWeight = fresh && down ? 1.0f : Clamp01(play.mWeight + dt * rate);
        const float gather = down ? PedGathers(pChar) : 0.0f;
        play.mWeight = gather > 0.0f ? fminf(play.mWeight, 1.0f - PortModels3DDraw::kGathered * gather) : play.mWeight;
    }
    play.mMix = Clamp01(play.mMix + dt * 9.0f);
    {
        // Done with the car: from where he was drawn to where the game has him, and out of the clip as fast.
        float at[4] = {ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p), *pAngle};
        state.mGlide.Move(at, false, false, fresh || down, dt);
        for (int i = 0; i < 3 && state.mGlide.mEase > 0.0f; i++)
        {
            pPlace->mAt[i] = state.mGlide.mOff[i] * state.mGlide.mEase;
        }
        *pAngle = at[3];
        if (clip < 0 && state.mGlide.mEase > 0.0f && play.mClip >= 0)
        {
            play.mWeight = state.mGlide.mEase;
        }
    }
    // On his feet again he comes round to the game's own facing while he gets up.
    state.mTurn = clip >= 0 ? (turned ? (play.mWeight < 1.0f && down && PedGathers(pChar) > 0.0f ? play.mWeight : 1.0f) : 0.0f) : (play.mWeight > 0.0f ? fminf(state.mTurn, play.mWeight) : 0.0f);
    *pAngle += 3.14159265f * state.mTurn;
    *pOut = play;
    // REG2_3D_CLIPDBG=1: the state, the game's frame and the clip of every body that plays one.
    static const bool sClipDbg = getenv("REG2_3D_CLIPDBG") != nullptr;
    if (sClipDbg && play.mClip >= 0)
    {
        LogLine("[clip] f %d ped %p anim %d frame %d.%d sprite %d | clip %d at %.2f weight %.2f mix %.2f turn %.2f\n",
                sFrameCounter, static_cast<const void*>(p), static_cast<int>(pChar->mAnimationState), frame,
                static_cast<int>(pChar->mFrameTimer), static_cast<int>(p->mTypeSpriteIdx) - blockBase, play.mClip,
                play.mAt, play.mWeight, play.mMix, state.mTurn);
    }
    return down;
}

// The flamethrower's stream: Particle_4C state 31 walks its sprite through the fifteen flame frames
// (mDef112BaseSpriteIdx + 73..88, each a tall thin puff drawn upright in the top-down view). In 3D they are the
// stream's particles, not ordinary billboards — drawn as lit cut-outs they cover the shooter with a dark wall
// instead of reading as a jet.
bool IsFlameStreamSprite(Sprite* pSprite)
{
    if (!pSprite || pSprite->mSpriteTypeEnum != sprite_types_enum::code_obj2_8 || !gObjectDefinitions)
    {
        return false;
    }
    const s32 frame = pSprite->mTypeSpriteIdx - gObjectDefinitions->mDef112BaseSpriteIdx;
    return frame >= 73 && frame <= 88;
}

// The shooter of a flame stream puff: EmitFlameStreamSegment (ParticleManager.cpp) stores the shooter's sprite in
// Particle_4C::mpSprite — a ped or a car — while the puff's own sprite is mpOwnSprite. The 3D view needs the shooter
// to lay the stream on the weapon it is fired from (turn 979).
Sprite* FlameStreamShooter(Sprite* pParticleSprite)
{
    if (!pParticleSprite || !gParticle_4C_Pool)
    {
        return nullptr;
    }
    for (Particle_4C* pPart = gParticle_4C_Pool->GetFirstUsed(); pPart; pPart = pPart->mpNext)
    {
        if (pPart->mpOwnSprite == pParticleSprite)
        {
            return pPart->mpSprite;
        }
    }
    return nullptr;
}

// Where EmitFlameStreamSegment launches a ped's puff: kFpPoint02 + kFpPoint1 ahead of his sprite (0.02 + 0.1 cells
// of the game's Fix16) and kFpPoint03 to the side. The stream is laid on the weapon by taking that lead back out.
const float kFlameStreamLead = 0.12f;

// The game's particle a sprite belongs to.
const Particle_4C* ParticleOf(const Sprite* pSprite)
{
    for (const Particle_4C* pPart = gParticle_4C_Pool ? gParticle_4C_Pool->GetFirstUsed() : nullptr; pPart; pPart = pPart->mpNext)
    {
        if (pPart->mpOwnSprite == pSprite)
        {
            return pPart;
        }
    }
    return nullptr;
}

// Which of the game's particle pictures a sprite shows (its place after mDef112BaseSpriteIdx), -1 for any other sprite: 16 a
// drop of a blood burst, 20..36 and 56..72 a ball of fire, 37..40 a blast's flash, 73..88 the flamethrower's stream, 96 a
// burst, 97..110 a burning car's smoke, 111..126 the water cannon's jet, 127..131 an impact's sparks, 132..145 a splash,
// 147..163 a fire's flames, 197..204 a shot's flash.
int ParticleFrameOf(const Sprite* pSprite)
{
    if (!pSprite || pSprite->mSpriteTypeEnum != sprite_types_enum::code_obj2_8 || !gObjectDefinitions)
    {
        return -1;
    }
    return pSprite->mTypeSpriteIdx - gObjectDefinitions->mDef112BaseSpriteIdx;
}

// What flies from a gun: a bullet, a rocket with its trail (frames 104..110 and 164..168) or an electric arc
// (175..190). The game draws all of these on the layer of the road below.
bool IsShot(Sprite* pSprite)
{
    if (const Object* pObject = pSprite->AsObject2C())
    {
        const s32 model = pObject->mModel;
        return model == objects::rocket_bullet_128 || model == objects::shotgun_bullet_192 ||
               model == objects::machine_gun_bullet_254 || model == objects::pistol_bullet_265 ||
               model == objects::electrobaton_bullet_277;
    }
    const int frame = ParticleFrameOf(pSprite);
    return (frame >= 104 && frame <= 110) || (frame >= 164 && frame <= 168) || (frame >= 175 && frame <= 190);
}

// reG2-3D (turn 806): the tracer's own sizes, one place for both views — a 0.95-cell streak (REG2_3D_TRACERLEN
// overrides the length for the A/B), 0.045 wide, a 0.08 hot head at the bullet.
f32 TracerLength()
{
    static const f32 kLength = [] {
        const char* p = getenv("REG2_3D_TRACERLEN");
        return p && *p ? static_cast<f32>(atof(p)) : 0.95f;
    }();
    return kLength;
}
const f32 kTracerWidth = 0.045f;
const f32 kTracerHead = 0.08f;

// reG2-3D (turn 806): a bullet's tracer — a thin additive streak along its way with a hot core at the head. The
// game's own bullet picture is a flat card a few texels wide, nearly invisible from behind the player, and it lies on
// the map plane: a flight that climbs or drops with the aim (3D SHOTS) is none of the card's business. The streak is
// the shared effect textures' rain slot (8, a soft line tapering at both tips), warm tinted, its screen angle and
// foreshortened length from the flight direction and the camera's right/up axes, as the headlights' beam quads are
// (EmitLightShafts); the core is the spark slot (2). GUN EFFECTS off keeps just the card, like the casings and the
// gun smoke; a rocket keeps its own trail frames. REG2_3D_NOTRACER=1 for the A/B.
// reG2-3D (turn 908): the top-down views draw the same tracer. The 3D pipeline's top-down frame calls this function
// (its camera looks straight down, so the streak lies in the map plane and nothing is foreshortened); the classic 2D
// frame has EmitTracer2D below, the same two quads through the shared particle layer.
float sFpTilt; // how far the first-person body leans back with a look upwards
// Turn 1068: every shot is drawn from the mouth of the gun model that fired it, in both 3D views. The game's bullet starts
// on the road at the shooter's feet, in the middle of the body, and flies on from there: seen from behind the player's
// back it came out of his feet, and from his eyes it only closed on the crosshair six cells out. Its picture is taken
// off that flight by an offset that is the barrel's at the start and the reticle's where the shot is aimed, and goes
// evenly from one to the other: a straight line from the muzzle through the middle of the crosshair. What is hit stays
// the game's; the bullet's own way ends on the same spot (port/src/shot3d.cpp).
struct BarrelShot
{
    const void* mKey;
    int mFrame;     // last seen
    int mFirst;     // first seen
    int mState;     // 0 waiting for the gun to be drawn aimed, 1 from a barrel, 2 no barrel (a car's gun, nobody on screen)
    bool mLeft;     // from the left hand's gun of a pair
    f32 mAt[3];     // last seen here
    f32 mFrom[3];   // where the flight began
    f32 mOff[3];    // from there to the barrel's mouth
    s32 mModel;     // the bullet's
    f32 mHead[3], mWay[3], mGone; // as drawn last, and how far it has flown
    bool mLive;     // until EndShots has seen to its end
};
BarrelShot sBarrelShots[64];

// The body on foot that fired, by the damage owner the game keeps in every bullet.
Ped* ShooterOnFoot(const Object* pObject)
{
    const s32 id = pObject && gPedRefTable_7F8 && gPedManager ? gPedRefTable_7F8->GetPedId(pObject->GetPedRefIdx()) : 0;
    Ped* pPed = id ? gPedManager->PedById(id) : nullptr;
    return pPed && !pPed->get_car() && pPed->mGameObject ? pPed : nullptr;
}

// The height of the barrel over the road for a shot fired from a vehicle, in cells; 0 for any other shot.
f32 VehicleGunHeight(const Object* pObject)
{
    const s32 id = pObject && gPedRefTable_7F8 && gPedManager ? gPedRefTable_7F8->GetPedId(pObject->GetPedRefIdx()) : 0;
    const Ped* pPed = id ? gPedManager->PedById(id) : nullptr;
    const Car* pCar = pPed ? pPed->get_car() : nullptr;
    return !pCar ? 0.0f : (pCar->IsTank() ? 0.37f : (pCar->IsGunJeep() ? 0.43f : 0.14f));
}

// Where to draw a shot and which way it goes (a unit vector). False: not out of the barrel yet, nothing to draw; `at` is
// the muzzle's side of the line all the same, for a rocket's first puff (RocketTrailOffset).
bool ShotFromBarrel(const Sprite* pSprite, f32 at[3], f32 dir[3])
{
    static const bool sDbg = getenv("REG2_3D_TRACERDBG") != nullptr;
    const Object* pObject = pSprite->AsObject2C();
    const f32 x = ToF(pSprite->mXy.x), y = ToF(pSprite->mXy.y), z = SpriteZ(pSprite);
    const f32 yaw = pObject && pObject->mObj3c ? ToF(pObject->mObj3c->mAngle.rValue) * kAng16ToRadians : 0.0f;
    // Somebody else's shot, or a flat one: level, at the height of a gun, and off the barrel within two cells.
    f32 slope = 0.0f, lift = 0.30f, reach = 2.0f;
    f32 from[3] = {x, y, z};
    bool down = false;
    const bool flown = PortShot3D::Flight(pSprite, nullptr, &slope, &lift);
    if (flown)
    {
        PortShot3D::Line(pSprite, from, &reach, &down);
    }
    BarrelShot* pShot = nullptr;
    BarrelShot* pOldest = &sBarrelShots[0];
    for (BarrelShot& shot : sBarrelShots)
    {
        if (shot.mKey == pSprite)
        {
            pShot = &shot;
            break;
        }
        pOldest = shot.mFrame < pOldest->mFrame ? &shot : pOldest;
    }
    const f32 hx = sinf(yaw), hy = cosf(yaw);
    // A sprite is used again for another shot: not seen for some frames, or somewhere else at once.
    bool fresh = !pShot || sFrameCounter - pShot->mFrame > 2 || sFrameCounter < pShot->mFrame;
    if (!fresh)
    {
        const f32 mx = x - pShot->mAt[0], my = y - pShot->mAt[1];
        fresh = mx * mx + my * my > 4.0f || mx * hx + my * hy < -0.5f;
    }
    if (fresh)
    {
        pShot = pShot ? pShot : pOldest;
        *pShot = BarrelShot{};
        pShot->mKey = pSprite;
        pShot->mFirst = sFrameCounter;
        pShot->mModel = pObject ? pObject->mModel : 0;
        pShot->mLive = true;
        memcpy(pShot->mFrom, from, sizeof(from));
        static bool sLeftNext;
        sLeftNext = !sLeftNext;
        const int hand = PortShot3D::Hand(pSprite); // PLAN-VR: a hand's own shot
        pShot->mLeft = hand < 0 ? sLeftNext : hand == 0;
        pShot->mState = ShooterOnFoot(pObject) ? 0 : 2;
        // PLAN-VR: a vehicle's gun has its own height too: from the driver's seat the shots came out of the windscreen.
        const f32 height = VehicleGunHeight(pObject);
        if (height > 0.0f)
        {
            pShot->mState = 1;
            pShot->mOff[2] = height;
        }
    }
    // The gun comes up for the shot in the frame that first shows it, so its muzzle is known in the next one.
    if (pShot->mState == 0 && sFrameCounter > pShot->mFirst)
    {
        const Ped* pPed = ShooterOnFoot(pObject);
        f32 muzzle[3];
        pShot->mState = 2;
        if (pPed && PortModels3DDraw::PedMuzzle(pPed->GetSprite(), muzzle, pShot->mLeft))
        {
            const f32 mx = muzzle[0] - pShot->mFrom[0], my = muzzle[1] - pShot->mFrom[1];
            if (mx * mx + my * my < 1.0f) // a shot seen late, its shooter long gone on: left on its own way
            {
                pShot->mState = 1;
                pShot->mOff[0] = mx;
                pShot->mOff[1] = my;
                pShot->mOff[2] = muzzle[2] - pShot->mFrom[2];
            }
        }
        if (sDbg)
        {
            f32 end[3] = {0.0f, 0.0f, 0.0f};
            f32 hitZ = 0.0f;
            const bool aim = PortFrame3D::TppShotAim(end, &hitZ);
            LogLine("[tracerdbg] shot %s, flown %d: feet %.3f %.3f %.3f, muzzle off %.3f %.3f %.3f, reach %.2f slope %.3f lift "
                    "%.3f aim %d %.3f %.3f %.3f hit z %.3f\n",
                    pShot->mState == 1 ? "from the barrel" : "on its own line", flown ? 1 : 0, pShot->mFrom[0], pShot->mFrom[1],
                    pShot->mFrom[2], pShot->mOff[0], pShot->mOff[1], pShot->mOff[2], reach, slope, lift, aim ? 1 : 0,
                    end[0], end[1], end[2], hitZ);
        }
    }
    pShot->mFrame = sFrameCounter;
    pShot->mAt[0] = x;
    pShot->mAt[1] = y;
    pShot->mAt[2] = z;
    const f32 gone = sqrtf((x - pShot->mFrom[0]) * (x - pShot->mFrom[0]) + (y - pShot->mFrom[1]) * (y - pShot->mFrom[1]));
    const f32 t = gone >= reach ? 1.0f : gone / reach;
    const f32 k = pShot->mState == 1 ? 1.0f - t : 0.0f;
    at[0] = x + pShot->mOff[0] * k;
    at[1] = y + pShot->mOff[1] * k;
    at[2] = z + lift + (pShot->mOff[2] - lift) * k;
    // The way of the picture: the flight's, less the share of the offset it gives back for each cell.
    const f32 give = k > 0.0f ? 1.0f / reach : 0.0f;
    dir[0] = hx - pShot->mOff[0] * give;
    dir[1] = hy - pShot->mOff[1] * give;
    dir[2] = slope - (pShot->mOff[2] - lift) * give;
    const f32 len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (len < 1e-4f)
    {
        dir[0] = hx, dir[1] = hy, dir[2] = 0.0f;
    }
    else
    {
        dir[0] /= len, dir[1] /= len, dir[2] /= len;
    }
    memcpy(pShot->mHead, at, sizeof(pShot->mHead));
    memcpy(pShot->mWay, dir, sizeof(pShot->mWay));
    pShot->mGone = gone;
    if (down && gone > reach + 0.02f)
    {
        // In the ground already: nothing to draw, and a pellet's sparks belong where it went in.
        at[0] = pShot->mFrom[0] + (x - pShot->mFrom[0]) * reach / gone;
        at[1] = pShot->mFrom[1] + (y - pShot->mFrom[1]) * reach / gone;
        return false;
    }
    return pShot->mState != 0;
}

void EmitTracer(const Sprite* pSprite)
{
    static const bool sOff = getenv("REG2_3D_NOTRACER") != nullptr;
    if (sOff || !PortSettings::GunEffects())
    {
        return;
    }
    const Object* pObject = pSprite->AsObject2C();
    if (!pObject || !pObject->mObj3c)
    {
        return;
    }
    const PortPass3D::Camera camera = PortPass3D::GetCamera();
    if (!camera.mValid)
    {
        return;
    }
    f32 at[3], dir[3];
    if (sSpriteLook)
    {
        // The card lies on the road in the top-down views (HideSprite's cardZ): the tracer only clears it by a hair. A lift
        // would slide the streak off the bullet in the straight-down perspective.
        const f32 yaw = ToF(pObject->mObj3c->mAngle.rValue) * kAng16ToRadians;
        at[0] = ToF(pSprite->mXy.x);
        at[1] = ToF(pSprite->mXy.y);
        at[2] = SpriteZ(pSprite) + 0.06f;
        dir[0] = sinf(yaw), dir[1] = cosf(yaw), dir[2] = 0.0f;
    }
    else if (!ShotFromBarrel(pSprite, at, dir))
    {
        return;
    }
    if (PortParticles3D::On())
    {
        // Turn 1168: no longer than the way it has come, or it hangs out of the back of the gun.
        const bool pellet = pObject->mModel == objects::shotgun_bullet_192;
        f32 gone = 1.0f;
        for (const BarrelShot& s : sBarrelShots)
        {
            gone = s.mKey == pSprite ? s.mGone : gone;
        }
        PortParticles3D::Tracer(at, dir, fminf(pellet ? 0.32f : 0.62f, gone), pellet ? 0.022f : 0.030f);
        return;
    }
    const f32 dx = dir[0], dy = dir[1], climb = dir[2];
    const f32 vx = dx * camera.mRight.mX + dy * camera.mRight.mY + climb * camera.mRight.mZ;
    const f32 vy = dx * camera.mUp.mX + dy * camera.mUp.mY + climb * camera.mUp.mZ;
    const f32 foreshorten = sqrtf(vx * vx + vy * vy);
    // A shot straight along the view is a dot: the floor under the length keeps its head readable. Kept thin and
    // dim: the first cell out of the muzzle is a cell from the camera, where a wide bright quad read as a fireball.
    const f32 length = TracerLength() * (0.40f + 0.60f * foreshorten);
    static const bool sTrDbg = getenv("REG2_3D_TRACERDBG") != nullptr;
    if (sTrDbg)
    {
        // How far the shot is off the middle of the screen, in thousandths of its depth.
        const f32 rx = at[0] - camera.mEye.mX, ry = at[1] - camera.mEye.mY, rz = at[2] - camera.mEye.mZ;
        const f32 depth = rx * camera.mFwd.mX + ry * camera.mFwd.mY + rz * camera.mFwd.mZ;
        const f32 offX = rx * camera.mRight.mX + ry * camera.mRight.mY + rz * camera.mRight.mZ;
        const f32 offY = rx * camera.mUp.mX + ry * camera.mUp.mY + rz * camera.mUp.mZ;
        LogLine("[tracerdbg] bullet %p at %.3f %.3f z %.3f fore %.3f len %.2f angle %.2f depth %.2f off centre %.1f %.1f\n",
                static_cast<const void*>(pSprite), at[0], at[1], at[2], foreshorten, length, atan2f(vy, vx), depth,
                offX / depth * 1000.0f, offY / depth * 1000.0f);
    }
    // reG2-3D (turn 908): in the top-down 3D view the two quads lie flat on the map plane (flat = true): the camera
    // looks straight down, so the flat quad has the same plane and the same angle as the camera-plane one, and it is
    // also the quad the soft-particle fade leaves alone — a billboard 0.06 cells over the road (the top-down card's
    // own lift) faded away to nothing against the street under it.
    const bool flat = sSpriteLook;
    const f32 streak[4] = {1.0f, 0.80f, 0.42f, 0.50f};
    const f32 tx = at[0], ty = at[1], tz = at[2];
    PortModels3DDraw::AddEffect(8, tx, ty, tz, length, kTracerWidth, atan2f(vy, vx), streak, true, flat);
    if (!flat)
    {
        PortModels3DDraw::SetLastEffectAxis(dir, TracerLength());
    }
    const f32 head[4] = {1.0f, 0.92f, 0.70f, 0.55f};
    PortModels3DDraw::AddEffect(2, tx, ty, tz, kTracerHead, kTracerHead, 0.0f, head, true, flat);
}

// reG2-3D (turn 908): the shot's tracer in the classic 2D frame: the same two quads the 3D views' EmitTracer above
// draws (the streak texture 8 and the spark core 2, the same lengths, tints and lift), through the shared particle
// layer (PortParticles, drawn per layer by MapRenderer::Draw). This view's camera is the game's own top-down
// projection, so the streak is the flight's own direction in the map plane — the 3D flat quad's angle convention
// (models_sprite.vert.glsl: local +x runs along (cos, -sin) in the map), at the same length the straight-down 3D view
// gets (nothing foreshortened). GUN EFFECTS off or REG2_3D_NOTRACER=1 keeps the game's bullet card alone.
void EmitTracer2D(const Sprite* pSprite)
{
    static const bool sOff = getenv("REG2_3D_NOTRACER") != nullptr;
    if (sOff || !PortSettings::GunEffects())
    {
        return;
    }
    const Object* pObject = pSprite->AsObject2C();
    if (!pObject || !pObject->mObj3c)
    {
        return;
    }
    const f32 yaw = ToF(pObject->mObj3c->mAngle.rValue) * kAng16ToRadians;
    const f32 dx = sinf(yaw);
    const f32 dy = cosf(yaw);
    if (dx * dx + dy * dy < 1e-8f)
    {
        return;
    }
    // + 0.06: the card lies on the road in the top-down views (HideSprite's cardZ), so the streak only clears it.
    const f32 x = ToF(pSprite->mXy.x);
    const f32 y = ToF(pSprite->mXy.y);
    const f32 z = SpriteZ(pSprite) + 0.06f;
    const f32 angle = atan2f(-dy, dx);
    const f32 length = TracerLength();
    PortParticles::Quad q;
    q.mX = x;
    q.mY = y;
    q.mZ = z;
    q.mWidth = length;
    q.mHeight = kTracerWidth;
    q.mAngle = angle;
    q.mColour[0] = 1.0f;
    q.mColour[1] = 0.80f;
    q.mColour[2] = 0.42f;
    q.mColour[3] = 0.50f;
    q.mTexture = 8;
    q.mAdditive = true;
    q.mFlat = false;
    q.mNoDepth = false;
    PortParticles::Emit(q);
    q.mWidth = kTracerHead;
    q.mHeight = kTracerHead;
    q.mAngle = 0.0f;
    q.mColour[0] = 1.0f;
    q.mColour[1] = 0.92f;
    q.mColour[2] = 0.70f;
    q.mColour[3] = 0.55f;
    q.mTexture = 2;
    PortParticles::Emit(q);
    if (getenv("REG2_3D_TRACERDBG"))
    {
        LogLine("[tracerdbg] 2d bullet at %.2f %.2f z %.2f len %.2f angle %.2f\n", x, y, z, length, angle);
    }
}

// A shot's flash in the eye views (the game's frames 197..204 are placeholder squares): a warm star at the end of the barrel,
// opening and fading over the four frames the shot's particle walks through. It is drawn over the shooter (from behind him
// the gun and the arms hide a depth-tested flash entirely), and it is placed at the gun's own muzzle: the particle this
// sprite belongs to carries the shooter it came from (`mpSprite`), and the renderer recorded where that body's weapon ends
// when it drew him.
bool MuzzleFlashQuad(Sprite* p, PortParticles::Quad* q)
{
    const int frame = ParticleFrameOf(p);
    if (frame < 197 || frame > 204)
    {
        return false;
    }
    const bool car = frame >= 201; // a car's guns, whose own spot is right, as from above
    const float angle = ToF(p->mRotation.rValue) * kAng16ToRadians;
    const float t = static_cast<float>(frame - (car ? 201 : 197)) * (1.0f / 3.0f);
    float at[3] = {ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p) + (car ? 0.15f : 0.38f)}; // the guns are in the nose, not over the bonnet
    if (!car)
    {
        at[0] += -0.07f * cosf(angle) + 0.02f * sinf(angle);
        at[1] += 0.07f * sinf(angle) + 0.02f * cosf(angle);
    }
    float size = 0.18f + 0.16f * t;
    const Particle_4C* pPart = ParticleOf(p);
    if (pPart && pPart->mpSprite)
    {
        // (at the gun of the frame before; the draw moves it to this frame's)
        q->mMuzzle = pPart->mpSprite;
        q->mMuzzleLeft = FlashAtLeft(p, pPart->mpSprite, frame);
        size *= PortModels3DDraw::PedMuzzle(pPart->mpSprite, at, q->mMuzzleLeft) ? 1.15f : 1.0f;
    }
    q->mX = at[0];
    q->mY = at[1];
    q->mZ = at[2];
    q->mWidth = q->mHeight = size;
    q->mAngle = 0.0f;
    q->mColour[0] = 1.0f;
    q->mColour[1] = 0.94f;
    q->mColour[2] = 0.62f;
    q->mColour[3] = 1.0f - 0.55f * t;
    q->mTexture = 4;
    q->mAdditive = true;
    q->mFlat = false;
    q->mNoDepth = !(car && EyeViewNow());
    return true;
}

// Turn 1145: the street under a place in the air: the top of the first block below it. The game's water climbs as it flies, and
// what splashed on "its" height hung over the road.
float StreetUnder(float x, float y, float z)
{
    for (s32 at = static_cast<s32>(floorf(z + 0.02f)) - 1; gMap_0x370 && at >= 0 && at < 8; at--)
    {
        const gmp_block_info* pBlock = gMap_0x370->GetBlock(static_cast<s32>(floorf(x)), static_cast<s32>(floorf(y)), at);
        if (pBlock && !IS_AIR_TYPE(pBlock->mSlopeType))
        {
            const float top = static_cast<float>(at + 1);
            return PortWorldBake::RoadCell(static_cast<int>(floorf(x)), static_cast<int>(floorf(y)), at) ? top - PortWorldBake::KerbDrop() : top;
        }
    }
    return z;
}

// The way a puff of the flamethrower's stream flies, up and down as well (Particle_4C.cpp.patch, turn 1146), and the point the
// crosshair is on when it is the player's own (out[3..5], true).
bool StreamWay(const Sprite* p, const Particle_4C* pPuff, float out[6])
{
    const float yaw = ToF(p->mRotation.rValue) * kAng16ToRadians;
    const bool aimed = pPuff && (pPuff->mUnused34 == 1 || pPuff->mUnused34 == 3);
    const float climb = aimed ? ToF(pPuff->mAdditionalSpeed.z) : 0.0f;
    const float length = sqrtf(1.0f + climb * climb);
    out[0] = sinf(yaw) / length;
    out[1] = cosf(yaw) / length;
    out[2] = climb / length;
    float hitZ = 0.0f;
    return aimed && TppShotAim(&out[3], &hitZ);
}

// Turn 1168: the shots that are gone since the frame before last: what they struck throws dust or sparks. The game says it only for
// some of them, and down on the road. One that ended in a body has the blood instead.
void EndShots()
{
    for (BarrelShot& s : sBarrelShots)
    {
        if (!s.mLive || sFrameCounter - s.mFrame < 2)
        {
            continue;
        }
        s.mLive = false;
        static const bool sDbg = getenv("REG2_3D_PARTDBG") != nullptr;
        if (sDbg)
        {
            LogLine("[particles] shot of %d gone %.2f at %.2f %.2f %.2f way %.2f %.2f %.2f, %d frames ago\n", static_cast<int>(s.mModel), s.mGone, s.mHead[0],
                    s.mHead[1], s.mHead[2], s.mWay[0], s.mWay[1], s.mWay[2], sFrameCounter - s.mFrame);
        }
        const bool pellet = s.mModel == objects::shotgun_bullet_192;
        if (sFrameCounter - s.mFrame > 4 || !PortParticles3D::On() || !PortSettings::GunEffects() ||
            (!pellet && s.mModel != objects::machine_gun_bullet_254 && s.mModel != objects::pistol_bullet_265))
        {
            continue;
        }
        const f32 kReach = 0.50f; // two of its steps and a bit
        const auto inside = [&s](const Sprite* p, f32 t, f32 wide, f32 along, f32 high) {
            const f32 x = s.mHead[0] + s.mWay[0] * t - ToF(p->mXy.x), y = s.mHead[1] + s.mWay[1] * t - ToF(p->mXy.y);
            const f32 z = s.mHead[2] + s.mWay[2] * t - SpriteZ(p), yaw = ToF(p->mRotation.rValue) * kAng16ToRadians;
            return z > -0.1f && z < high && fabsf(x * cosf(yaw) - y * sinf(yaw)) < wide && fabsf(x * sinf(yaw) + y * cosf(yaw)) < along;
        };
        const auto isNear = [&s](const Sprite* p) { return p && fabsf(ToF(p->mXy.x) - s.mHead[0]) < 2.0f && fabsf(ToF(p->mXy.y) - s.mHead[1]) < 2.0f; };
        bool body = false;
        for (const Ped* pPed = gPedPool ? gPedPool->mPool.GetFirstUsed() : nullptr; pPed && !body; pPed = pPed->mpNext)
        {
            const Sprite* p = !pPed->get_car() && pPed->mGameObject ? pPed->mGameObject->mSpritePtr : nullptr;
            for (f32 t = -0.1f; isNear(p) && s.mGone > 0.35f && t < 0.35f && !body; t += 0.05f)
            {
                body = inside(p, t, 0.16f, 0.16f, 0.8f);
            }
        }
        if (body)
        {
            continue;
        }
        const f32 power = pellet ? 0.7f : 1.0f;
        // Past the point it was aimed at its picture runs level, on the street or a little under it.
        const f32 street = StreetUnder(s.mHead[0], s.mHead[1], s.mHead[2] + 0.30f);
        if (s.mHead[2] < street + 0.05f)
        {
            s.mHead[2] = street + 0.06f;
            s.mWay[2] = fminf(s.mWay[2], -0.45f);
        }
        f32 metal = 1e9f;
        for (const Car* pCar = gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : nullptr; pCar; pCar = pCar->mpNext)
        {
            const Sprite* p = pCar->mCarSprite;
            for (f32 t = -0.25f; isNear(p) && p->mpVisualShape && t < kReach && t < metal; t += 0.04f)
            {
                metal = inside(p, t, 0.5f * ToF(p->mpVisualShape->mWidth), 0.5f * ToF(p->mpVisualShape->mHeight), 0.75f) ? t : metal;
            }
        }
        if (metal < kReach)
        {
            const f32 at[3] = {s.mHead[0] + s.mWay[0] * metal, s.mHead[1] + s.mWay[1] * metal, s.mHead[2] + s.mWay[2] * metal};
            PortParticles3D::Impact(at, s.mWay, 0.0f, true, power);
        }
        else
        {
            PortParticles3D::Impact(s.mHead, s.mWay, kReach, false, power);
        }
    }
}

// How large the flash of a body's weapon is, a pistol's being 1.
float FlashPower(const Sprite* pShooter)
{
    const Char* pBody = pShooter ? pShooter->AsCharB4() : nullptr;
    const Ped* pPed = pBody ? pBody->mpPed : nullptr;
    const Weapon* pWeapon = pPed ? pPed->mSelectedWeapon : nullptr;
    return !pWeapon ? 1.0f : pWeapon->mWeaponType == weapon_type::shotgun ? 2.2f : pWeapon->mWeaponType == weapon_type::smg ? 1.25f : 1.0f;
}

// A particle that was not there the frame before, or that the pool has given out again, is a new one.
bool FirstSeen(const Particle_4C* pPart)
{
    static std::unordered_map<const Particle_4C*, std::pair<int, int>> sSeen;
    if (sSeen.size() > 512)
    {
        sSeen.clear();
    }
    const auto known = sSeen.find(pPart);
    const bool first = known == sSeen.end() || sFrameCounter - known->second.first > 2 || pPart->mCounter > known->second.second;
    sSeen[pPart] = {sFrameCounter, pPart->mCounter};
    return first;
}

// Turn 1167: the game's particle of a sprite handed on to the eye views' own particles (particles3d.hpp). False for what
// stays a picture there too: electric arcs, a rocket's trail (addBillboard), blood that lies, a shot's flash.
bool EmitAsParticles(Sprite* p)
{
    const int frame = ParticleFrameOf(p);
    if (frame < 16 || frame > 163 || !p->mpVisualShape)
    {
        return false;
    }
    const float x = ToF(p->mXy.x), y = ToF(p->mXy.y), z = SpriteZ(p);
    const float w = ToF(p->mpVisualShape->mWidth), h = ToF(p->mpVisualShape->mHeight), size = w > h ? w : h;
    const float turn = static_cast<float>((reinterpret_cast<uintptr_t>(p) >> 4) % 628u) * 0.01f;
    const Particle_4C* pPart = ParticleOf(p);
    if (frame == 16)
    {
        if (!pPart)
        {
            return true;
        }
        const bool first = FirstSeen(pPart);
        PortParticles3D::Blood(x, y, z, ToF(pPart->mSpeed8.x) * 30.0f, ToF(pPart->mSpeed8.y) * 30.0f, first);
        return true;
    }
    if (IsFlameStreamSprite(p))
    {
        const int age = frame - 73;
        if (age <= 2)
        {
            float way[6];
            const bool aimed = StreamWay(p, pPart, way);
            const Sprite* pShooter = pPart ? pPart->mpSprite : nullptr;
            const float flown = 0.1f * static_cast<float>(age);
            const float at[3] = {x - way[0] * flown, y - way[1] * flown, z + 0.22f - way[2] * flown};
            PortParticles3D::Jet(PortParticles3D::kFlameJet, pShooter ? static_cast<const void*>(pShooter) : p, pShooter, at, way, aimed ? &way[3] : nullptr);
        }
        return true;
    }
    if (frame >= 111 && frame <= 126)
    {
        if (frame <= 113)
        {
            // From the cannon on the roof; the game flies it at the wheels' height.
            const float yaw = ToF(p->mRotation.rValue) * kAng16ToRadians;
            const float way[3] = {sinf(yaw), cosf(yaw), 0.0f};
            const Sprite* pCannon = pPart ? pPart->mpSprite : nullptr;
            const float at[3] = {x, y, (pCannon ? SpriteZ(const_cast<Sprite*>(pCannon)) : z) + 0.62f};
            // What has no owner is known by its place.
            const void* pKey = pCannon ? static_cast<const void*>(pCannon)
                                       : reinterpret_cast<const void*>(static_cast<uintptr_t>(1 + static_cast<int>(x * 2.0f) * 1024 + static_cast<int>(y * 2.0f)));
            PortParticles3D::Jet(PortParticles3D::kWaterJet, pKey, nullptr, at, way, nullptr);
        }
        return true;
    }
    if (frame >= 127 && frame <= 131)
    {
        // Sparks: of a car along a wall, or of a bullet, which has its own at the end of its picture's way (EndShots).
        if (pPart && FirstSeen(pPart))
        {
            for (const BarrelShot& s : sBarrelShots)
            {
                // (a spent pellet turns into another object first and throws them some frames later)
                if (s.mKey && sFrameCounter - s.mFrame <= 120 && fabsf(s.mAt[0] - x) < 0.7f && fabsf(s.mAt[1] - y) < 0.7f)
                {
                    return true;
                }
            }
            PortParticles3D::Scrape(x, y, z, ToF(pPart->mSpeed8.x) * 30.0f, ToF(pPart->mSpeed8.y) * 30.0f);
        }
        return true;
    }
    if (frame >= 132 && frame <= 145)
    {
        PortParticles3D::Splash(x, y, z);
        return true;
    }
    static const float kSoot[3] = {0.16f, 0.15f, 0.14f};
    if (frame >= 97 && frame <= 110)
    {
        if (IsShot(p))
        {
            return false;
        }
        // Over a fire that smokes by itself it would be a grey ball among the flames.
        f32 fires[32][5];
        for (s32 i = PortSettings::FireEffects() ? PortFireSmoke::Haze(fires, 32) - 1 : -1; i >= 0; i--)
        {
            if (fabsf(fires[i][0] - x) < 0.8f && fabsf(fires[i][1] - y) < 0.8f)
            {
                return true;
            }
        }
        const float t = static_cast<float>(frame - 97) / 13.0f;
        const float grey = 0.18f + 0.25f * t;
        const float colour[3] = {grey, grey, grey};
        PortParticles3D::Lump(x, y, z + 0.18f, fmaxf(size, 0.12f) * 1.5f, turn, t, 0.0f, colour, 0.45f * (1.0f - 0.6f * t));
        return true;
    }
    const bool ball = (frame >= 20 && frame <= 36) || (frame >= 56 && frame <= 72);
    if (ball || (frame >= 37 && frame <= 40) || frame == 96)
    {
        // A blast's own (PortBlastExtras saw it and threw it out whole); what burns up elsewhere is a ball for itself.
        f32 blasts[16][5];
        for (s32 i = PortBlastExtras::RecentBlasts(blasts, 16) - 1; i >= 0; i--)
        {
            if (fabsf(blasts[i][0] - x) < 2.5f && fabsf(blasts[i][1] - y) < 2.5f)
            {
                return true;
            }
        }
        if (ball)
        {
            const float t = static_cast<float>(frame - (frame >= 56 ? 56 : 20)) / 16.0f;
            const float wide = fminf(fmaxf(size, 0.15f) * 1.9f, 1.0f + size * 0.45f);
            PortParticles3D::Lump(x, y, z + 0.22f + 0.2f * wide, wide, turn, t, 1.2f * (1.0f - 1.3f * t), kSoot, 0.7f * (1.0f - t * t));
        }
        return true;
    }
    if (frame >= 147)
    {
        // The fires burn whole (PortFireSmoke); a flame of anything else is one lump.
        if (!pPart || !PortFireSmoke::Knows(pPart->mpExplosion))
        {
            const float t = static_cast<float>(frame - 147) / 16.0f;
            PortParticles3D::Lump(x, y, z + 0.20f, fminf(fmaxf(size, 0.2f), 0.7f), turn, t, 1.1f * (1.0f - 1.1f * t), kSoot, 0.75f * (1.0f - t * t));
        }
        return true;
    }
    return false;
}

// Cigarette smoke: ParticleManager::SpawnCigaretteSmokePuff walks two tiny sprites — `mDef112BaseSpriteIdx + 3`
// (the wisp held where he is smoking) and `+ 17` (the puff that climbs a tick at a time). In the top-down view that
// climb is along z, which the 2D picture cannot show, so the art ends up as 2x3 pixel dots at the smoker's own
// position; in 3D the same z became a column of hard little dots climbing two and a half cells into the sky. They
// are drawn as soft smoke wisps instead: the game's own positions and timing, kept to a hand's height over the
// smoker and thinning out as they rise. The height each puff started from is remembered for its sprite (the game
// only ever adds to it), so the lift does not depend on which floor the smoker is standing on. True when the sprite
// is one of the two (q filled in; alpha 0 when the wisp has thinned out and nothing is to be drawn).
bool CigaretteQuadForSprite(Sprite* p, PortParticles::Quad* q)
{
    if (p->mSpriteTypeEnum != sprite_types_enum::code_obj2_8 || !gObjectDefinitions)
    {
        return false;
    }
    const s32 cigFrame = p->mTypeSpriteIdx - gObjectDefinitions->mDef112BaseSpriteIdx;
    if (cigFrame != 3 && cigFrame != 17)
    {
        return false;
    }
    struct CigPuff
    {
        const Sprite* mpSprite;
        float mBaseZ;
        Uint64 mSeenMs;
    };
    static CigPuff sPuffs[64];
    const Uint64 nowMs = SDL_GetTicks();
    const float z = SpriteZ(p);
    int slot = -1;
    int spare = -1;
    for (int i = 0; i < 64; i++)
    {
        if (sPuffs[i].mpSprite == p)
        {
            slot = i;
            break;
        }
        if (spare < 0 && (sPuffs[i].mpSprite == nullptr || nowMs - sPuffs[i].mSeenMs > 150))
        {
            spare = i;
        }
    }
    if (slot < 0)
    {
        slot = spare >= 0 ? spare : (static_cast<int>(nowMs) & 63);
        sPuffs[slot].mpSprite = p;
        sPuffs[slot].mBaseZ = z;
    }
    else if (nowMs - sPuffs[slot].mSeenMs > 150)
    {
        // The pool reused the sprite for a new puff: its own first height is the one to measure from.
        sPuffs[slot].mBaseZ = z;
    }
    else if (z < sPuffs[slot].mBaseZ)
    {
        sPuffs[slot].mBaseZ = z;
    }
    sPuffs[slot].mSeenMs = nowMs;
    const float baseZ = sPuffs[slot].mBaseZ;
    // The puff climbs kFpPoint04 a tick for some sixty ticks (about two and a half cells): 0 that it has just left
    // the cigarette, 1 the last of it.
    const float rise = z - baseZ;
    const float age = rise < 0.0f ? 0.0f : (rise > 2.4f ? 1.0f : rise / 2.4f);
    float size = 0.0f;
    float lift = 0.0f;
    q->mX = ToF(p->mXy.x);
    q->mY = ToF(p->mXy.y);
    q->mAngle = 0.0f;
    q->mColour[0] = 0.80f;
    q->mColour[1] = 0.80f;
    q->mColour[2] = 0.83f;
    q->mColour[3] = 0.0f;
    q->mTexture = 0; // smoke
    q->mAdditive = false;
    q->mFlat = false;
    q->mNoDepth = false;
    if (cigFrame == 3)
    {
        // The smoker's own hand: a small steady wisp at mouth height.
        size = 0.06f;
        lift = 0.30f;
        q->mColour[3] = 0.30f;
    }
    else
    {
        // The puff: starts at the hand, widens and thins out as it climbs a hand's height over his head. The game starts
        // one every tick, so many lie over each other: each of them is small and faint.
        size = 0.03f + 0.09f * age;
        lift = 0.30f + 0.32f * age;
        q->mColour[3] = 0.15f * (1.0f - age) * (1.0f - age);
    }
    q->mZ = baseZ + lift;
    q->mWidth = size;
    q->mHeight = size;
    return true;
}

// A sprite the game lays on the ground rather than standing up: the skid marks a wheel leaves, the oil a car's
// oil-stain weapon drops, its mines and the blood pools a body bleeds. All are ordinary objects, so the difference is
// their own identity — the skid, oil and mine models by object id and the pool by the sprite the particle manager
// gives it (mDef112BaseSpriteIdx + 191). Turn 646: the oil and the mine were missing here, so a dropped slick (a
// black blob) or a mine (a coin) stood up facing the camera instead of lying on the road.
bool IsGroundDecal(Sprite* pSprite)
{
    if (!pSprite)
    {
        return false;
    }
    if (pSprite->mSpriteTypeEnum == sprite_types_enum::code_obj2_8 && gObjectDefinitions)
    {
        // The blood pool: ParticleManager::SpawnBlood's particle (Particle_4C::UpdateStaticAnim_state_39) walks its
        // sprite through six frames as the pool spreads (191 to 196). All six lie on the floor — the first one alone
        // being the decal is what made a pool flicker between a flat stain and a standing billboard as it grew.
        const s32 frame = pSprite->mTypeSpriteIdx - gObjectDefinitions->mDef112BaseSpriteIdx;
        if (frame >= 191 && frame <= 196)
        {
            return true;
        }
    }
    Object* pObject = pSprite->AsObject2C();
    if (!pObject || !pObject->mDefinition)
    {
        return false;
    }
    switch (pObject->mDefinition->mObjectIdx)
    {
        case objects::small_brown_skid_116:
        case objects::small_grey_skid_117:
        case objects::small_red_skid_118:
        case objects::medium_brown_skid_119:
        case objects::medium_grey_skid_120:
        case objects::medium_red_skid_121:
        case objects::big_white_skid_124:
        case objects::medium_white_skid_125:
        case objects::small_white_skid_126:
        case objects::huge_red_skid_144:
        case objects::huge_white_skid_145:
        case objects::huge_brown_skid_146:
        case objects::huge_grey_skid_147:
        case objects::big_grey_skid_250:
        case 249: // the medium and the big brown one, which have no name
        case 253:
            return true;
        // A police barrier and a traffic cone that were run over, tumbling (47, 155) and at rest (48, 53): the top-down
        // view's card lies flat already.
        case 47:
        case 48:
        case 53:
        case objects::moving_cone_155:
            return !sSpriteLook;
        // reG2-3D (turn 646): the oil-stain weapon's slick — the growing one (5 sprite frames) and the finished
        // puddle it turns into for good — lies on the road like a skid mark (thin: depth 0.25 cells, no shadow);
        // so does a mine (a disc of dots, 0.16 x 0.16 cells), which stood up as a coin facing the camera.
        case objects::animating_oil_8:
        case objects::oil_9:
        case objects::mine_10:
            return true;
        default:
            return false;
    }
}

// The car's own doors: the game keeps each door's state and animation frame (Car_Door::mState, mAnimationFrame,
// animated when a pedestrian gets in or out), so a door is drawn open exactly while the game has it open. Read only.
// The swing is smoothed two ways (turn 447): opening, the game holds every animation frame for three ticks
// (Car_Door::mFrameDelay runs 2, 1, 0 before the frame advances), so the sub-frame progress is read off the delay
// and the panel moves in twelfths of its arc instead of quarters; and each door's fraction is eased over the
// rendered frames from the frame the car was last drawn on, so the panel leaves its stop gently, follows the
// game's frames and still lands on the game's own open value. The slots are keyed by the game's Car and recycled
// oldest-first, like the tilt's.
struct CarDoorSlot
{
    const void* mKey;
    float mOpen[4];
    int mLastFrame;
};
CarDoorSlot sCarDoor[kKeptStates];

static float CarDoorTarget(const Car_Door* pDoor)
{
    const int state = pDoor->mState;
    if (state == car_door_state::open_1)
    {
        return 1.0f;
    }
    if (state == car_door_state::opening_2)
    {
        // AnimateOpening advances the frame when mFrameDelay reaches 0 and sets it back to 2: frame f is held at
        // delays 2, 1, 0, so the arc inside that frame is (2 - delay) / 3 of a frame.
        const int delay = pDoor->mFrameDelay < 0 ? 0 : (pDoor->mFrameDelay > 2 ? 2 : pDoor->mFrameDelay);
        const float open = (static_cast<float>(pDoor->mAnimationFrame) - 1.0f +
                            static_cast<float>(2 - delay) / 3.0f) / 4.0f;
        return open < 0.0f ? 0.0f : (open > 1.0f ? 1.0f : open);
    }
    if (state == car_door_state::closing_3)
    {
        // AnimateClosing drops one frame per tick: the panel is that many quarters of the arc out.
        const float frame = static_cast<float>(pDoor->mAnimationFrame) / 4.0f;
        return frame < 0.0f ? 0.0f : (frame > 1.0f ? 1.0f : frame);
    }
    if (state == car_door_state::about_to_close_4 || state == car_door_state::close_requested_5)
    {
        // The door is still open while the game waits out its two ticks before closing: the old reading fell
        // through to 0 here and the panel snapped shut two ticks before its own animation started.
        return 1.0f;
    }
    return 0.0f;
}

void ReadCarDoors(Car* pCar, float doors[4])
{
    float target[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (int d = 0; d < 4; d++)
    {
        // A train's doors slide along the flank (the model's door panels carry `motion = slide` with the travel the
        // sprite's frames measured, turn 808), so they open like any other door now — no swing guard needed.
        const Car_Door* pDoor = pCar->GetDoor(static_cast<u8>(d));
        target[d] = pDoor ? fmaxf(CarDoorTarget(pDoor), WantedDoor(pCar, d)) : 0.0f;
    }
    CarDoorSlot* pSlot = &KeptState(sCarDoor, pCar);
    if (!pSlot->mLastFrame)
    {
        for (int d = 0; d < 4; d++)
        {
            pSlot->mOpen[d] = target[d];
        }
        pSlot->mLastFrame = sFrameCounter;
    }
    else if (pSlot->mLastFrame != sFrameCounter)
    {
        // The swing is eased over the rendered frames: 60 ms is fast enough that the door still trails the game's
        // own frames by well under one of them at walking pace, slow enough that a frame step changes the panel's
        // speed and not its position. A car that was not drawn for a few frames catches up in one go. The 3D view
        // and the top-down shadow pass both read the doors of a car in the same frame: only the first eases.
        int frames = sFrameCounter - pSlot->mLastFrame;
        if (frames < 1 || frames > 8)
        {
            frames = 1;
        }
        const float k = 1.0f - expf(-sWalkDt * static_cast<float>(frames) / 0.06f);
        for (int d = 0; d < 4; d++)
        {
            pSlot->mOpen[d] += (target[d] - pSlot->mOpen[d]) * k;
        }
        pSlot->mLastFrame = sFrameCounter;
    }
    for (int d = 0; d < 4; d++)
    {
        const float open = pSlot->mOpen[d];
        doors[d] = open < 0.0f ? 0.0f : (open > 1.0f ? 1.0f : open);
    }
}

// The footprint of the car sprite in cells, from the game's own car table (car_info.w/h / 64).
void ReadCarPlan(const Car* pCar, float* pWidth, float* pLength)
{
    *pWidth = 0.0f;
    *pLength = 0.0f;
    if (const car_info* pCarInfo =
            gGtx_0x106C ? gGtx_0x106C->get_car_info_4BF1F0(static_cast<u8>(pCar->mCarInfoIdx)) : nullptr)
    {
        *pWidth = static_cast<float>(pCarInfo->w) / 64.0f;
        *pLength = static_cast<float>(pCarInfo->h) / 64.0f;
    }
    // The model is built to the sprite as drawn, which overhangs that box on 20 cars: it says its own plan.
    if (const int model = PortModels3D::FindCar(pCar->mCarInfoIdx); model >= 0)
    {
        if (const PortModels3D::Model* pModel = PortModels3D::Get(model); pModel && pModel->mPlan[0] > 0.0f)
        {
            *pWidth = pModel->mPlan[0];
            *pLength = pModel->mPlan[1];
        }
    }
}

// The car a vaulting body is crossing: the nearest car to the body, within a couple of cells. The game's own
// collision handling returns early while Jumping_15, before it records the car in mCollidedEntity (Char::
// HandleGenericCollision), so the renderer looks the car up in the pool itself — only while a vault holds its
// pinned frame, for the few bodies that are vaulting.
const Car* VaultCar(float x, float y)
{
    if (!gCar_BC_Pool)
    {
        return nullptr;
    }
    const float reach = 2.5f;
    const Car* pBest = nullptr;
    float best = reach * reach;
    for (const Car* pCar = gCar_BC_Pool->GetFirstCar_420E50(); pCar; pCar = pCar->mpNext)
    {
        if (!pCar->mCarSprite)
        {
            continue;
        }
        const float dx = ToF(pCar->mCarSprite->mXy.x) - x;
        const float dy = ToF(pCar->mCarSprite->mXy.y) - y;
        const float d2 = dx * dx + dy * dy;
        if (d2 < best)
        {
            best = d2;
            pBest = pCar;
        }
    }
    return pBest;
}

// How high a jump on the open road goes, as a share of the game's own 0.25 cells (the lift a vault needs).
const float kPlainJump = 0.44f;

// Whether the nearest car's footprint is under the body or within 0.6 cells along the way it faces: the jump that is
// about to cross a car goes up to the car's height before the game flags the collision.
bool CarWithinStride(float x, float y, float angle)
{
    const Car* pCar = VaultCar(x, y);
    float carW = 0.0f, carL = 0.0f;
    if (!pCar || !pCar->mCarSprite)
    {
        return false;
    }
    ReadCarPlan(pCar, &carW, &carL);
    if (carW <= 0.0f || carL <= 0.0f)
    {
        return false;
    }
    const float carAng = ToF(pCar->mCarSprite->mRotation.rValue) * kAng16ToRadians;
    const float cfx = sinf(carAng), cfy = cosf(carAng);
    const float dx = sinf(angle), dy = cosf(angle);
    // One step behind as well: a body that has just cleared the car comes down from the car's height, not from a hop's.
    for (int i = -1; i < 3; i++)
    {
        const float ahead = 0.3f * static_cast<float>(i);
        const float rx = x + dx * ahead - ToF(pCar->mCarSprite->mXy.x);
        const float ry = y + dy * ahead - ToF(pCar->mCarSprite->mXy.y);
        if (fabsf(rx * cfx + ry * cfy) <= carL * 0.5f + 0.05f && fabsf(rx * cfy - ry * cfx) <= carW * 0.5f + 0.05f)
        {
            return true;
        }
    }
    return false;
}

// The cars are already in cells, but a sinking car's sprite loses mZoom pixels on every side (Sprite::Draw) and a
// mini car is half as big (Car::mScale): the model follows both.
float CarScale(const Car* pCar, const Sprite* pSprite)
{
    const u16 index = gGtx_0x106C->GetSpriteTrueIndex(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx);
    const float width = static_cast<float>(gGtx_0x106C->get_sprite_index(index)->mWidth);
    const float left = width - 2.0f * static_cast<u8>(pSprite->mZoom);
    return ToF(pCar->mScale) * (left > 0.0f ? left / width : 0.0f);
}

// The car this sprite is attached to: a cannon's, a badge's, the trailer under a loaded car.
Car* CarryingCar(const Sprite* pSprite)
{
    for (Car* pCar = gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : nullptr; pCar; pCar = pCar->mpNext)
    {
        for (const AttachedSprite* a = pCar->mCarSprite ? pCar->mAttachments.mP18 : nullptr; a; a = a->mpNext)
        {
            if (a->mpSprite == pSprite)
            {
                return pCar;
            }
        }
    }
    return nullptr;
}

// The picture of the gang icon the game has hung on a car (Car::AttachGangIcon), null without one.
const STexture* GangIconTexture(const Car* pCar)
{
    for (const AttachedSprite* a = pCar->mAttachments.mP18; a && gTextureCache_15D8; a = a->mpNext)
    {
        Sprite* pSprite = a->mpSprite;
        const Object* pObject = pSprite ? pSprite->AsObject2C() : nullptr;
        if (pObject && pObject->IsGangIcon())
        {
            return gTextureCache_15D8->GetSpriteTexture(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx,
                                                        pSprite->mPaletteType, pSprite->mRemap);
        }
    }
    return nullptr;
}

// How high a car on a flatbed trailer stands over the trailer's own road: the game keeps both at one height and only
// draws the load later (layer 18, Car::UpdateAttachedToSprite).
float CarLift(const Sprite* pSprite)
{
    const Car* pTrailer = pSprite->mDrawLayer == 18 ? CarryingCar(pSprite) : nullptr;
    return pTrailer ? 0.21f * CarScale(pTrailer, pTrailer->mCarSprite) : 0.0f;
}

// The top of a car's painted body: an aerial or a rack reaches higher than the roof.
float CarRoofHeight(int model)
{
    float top = 0.0f;
    if (const PortModels3D::Model* pModel = PortModels3D::Get(model))
    {
        for (const auto& mesh : pModel->mMeshes)
        {
            const char* pName = mesh.mMaterial >= 0 && static_cast<size_t>(mesh.mMaterial) < pModel->mMaterials.size()
                                    ? pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName
                                    : nullptr;
            if (pName && strcmp(pName, "car_paint") == 0 && mesh.mMax[1] > top)
            {
                top = mesh.mMax[1];
            }
        }
    }
    return top > 0.01f ? top : 0.46f;
}

// Turn 540: the top of a model's bounding box in model space — the roof of a car or the top of a body's head —
// times `scale`. `fallback` is used when the model has no readable extents. The top-down 3D view lifts a card's
// shadow lookups to this height so the shadow-only model under it does not shade its own sprite.
// Turn 1017: how long a car's model is, nose to tail.
float ModelLength(int model, float scale, float fallback)
{
    float front = 0.0f, back = 0.0f;
    if (const PortModels3D::Model* pModel = PortModels3D::Get(model))
    {
        for (const auto& mesh : pModel->mMeshes)
        {
            front = fminf(front, mesh.mMin[2]);
            back = fmaxf(back, mesh.mMax[2]);
        }
    }
    return back - front > 0.1f ? (back - front) * scale : fallback;
}

float ModelTopHeight(int model, float scale, float fallback)
{
    float top = 0.0f;
    if (const PortModels3D::Model* pModel = PortModels3D::Get(model))
    {
        for (size_t m = 0; m < pModel->mMeshes.size(); m++)
        {
            if (pModel->mMeshes[m].mMax[1] > top)
            {
                top = pModel->mMeshes[m].mMax[1];
            }
        }
    }
    if (top <= 0.01f)
    {
        top = fallback;
    }
    return top * scale;
}

// Turn 625: the top of the player's car at the bonnet point — the model's centre line at kBonnetForward cells ahead
// of the middle (the model's front is -z, y is up). The bonnet view sits this high plus kBonnetLift, so its eye is
// just over the bonnet (or, on a cab-over van or truck, the front of its body). Measured once per model from the
// model's triangles: the highest triangle covering the centre line at that point, taking the top over a short stretch
// of the bonnet around it.
float BonnetTopHeight(int model)
{
    static std::map<int, float> sCache;
    std::map<int, float>::const_iterator it = sCache.find(model);
    if (it != sCache.end())
    {
        return it->second;
    }
    float top = 0.0f;
    if (const PortModels3D::Model* pModel = PortModels3D::Get(model))
    {
        for (size_t m = 0; m < pModel->mMeshes.size(); m++)
        {
            const PortModels3D::Mesh& mesh = pModel->mMeshes[m];
            const size_t count = mesh.mPos.size() / 3;
            for (size_t i = 0; i + 2 < mesh.mIdx.size(); i += 3)
            {
                const size_t ia = mesh.mIdx[i], ib = mesh.mIdx[i + 1], ic = mesh.mIdx[i + 2];
                if (ia >= count || ib >= count || ic >= count)
                {
                    continue;
                }
                const float x0 = mesh.mPos[ia * 3], y0 = mesh.mPos[ia * 3 + 1], z0 = mesh.mPos[ia * 3 + 2];
                const float x1 = mesh.mPos[ib * 3], y1 = mesh.mPos[ib * 3 + 1], z1 = mesh.mPos[ib * 3 + 2];
                const float x2 = mesh.mPos[ic * 3], y2 = mesh.mPos[ic * 3 + 1], z2 = mesh.mPos[ic * 3 + 2];
                if ((x0 > 0.0f && x1 > 0.0f && x2 > 0.0f) || (x0 < 0.0f && x1 < 0.0f && x2 < 0.0f))
                {
                    continue;
                }
                // The triangle's z span must cover the stretch of the centre line looked at.
                if (z0 < -(kBonnetForward + 0.04f) && z1 < -(kBonnetForward + 0.04f) &&
                    z2 < -(kBonnetForward + 0.04f))
                {
                    continue;
                }
                if (z0 > -(kBonnetForward - 0.04f) && z1 > -(kBonnetForward - 0.04f) &&
                    z2 > -(kBonnetForward - 0.04f))
                {
                    continue;
                }
                const float det = (z1 - z2) * (x0 - x2) + (x2 - x1) * (z0 - z2);
                if (fabsf(det) < 1e-9f)
                {
                    continue;
                }
                for (float f = kBonnetForward - 0.04f; f <= kBonnetForward + 0.04f; f += 0.02f)
                {
                    const float px = 0.0f, pz = -f;
                    const float l0 = ((z1 - z2) * (px - x2) + (x2 - x1) * (pz - z2)) / det;
                    const float l1 = ((z2 - z0) * (px - x2) + (x0 - x2) * (pz - z2)) / det;
                    const float l2 = 1.0f - l0 - l1;
                    if (l0 >= -0.001f && l1 >= -0.001f && l2 >= -0.001f)
                    {
                        const float y = l0 * y0 + l1 * y1 + l2 * y2;
                        if (y > top)
                        {
                            top = y;
                        }
                    }
                }
            }
        }
    }
    sCache[model] = top;
    return top;
}

// REG2_3D_DUPDBG=1: one line the first time a sprite is reported as a duplicate — HideSprite called twice for the
// same sprite in one frame — plus the model-fade lines in
// models3d_draw.cpp (UpdateModelFades: a model the game stopped handing in, one that came back after a gap).
// Turn 615: a car that the game's 2D view box dropped from view a few cells from the camera left a fading 3D ghost
// copy behind it, which on a ramp read as a car doubling and rising; ViewBoundsReach stretches that box in the 3D view.
static bool sDupDbg = getenv("REG2_3D_DUPDBG") != nullptr;

static bool DupLogFirstTime(const void* p)
{
    static const void* sLogged[256];
    static int sCount;
    for (int i = 0; i < sCount; i++)
    {
        if (sLogged[i] == p)
        {
            return false;
        }
    }
    if (sCount < 256)
    {
        sLogged[sCount++] = p;
        return true;
    }
    return false;
}

// The light lift and the depth plane of the last card HideSprite has added, for what the game draws onto that sprite.
static float sCardLift, sCardDepthZ;

// A mark lying on the ground of the 3D picture. Both kinds come through AddGroundMark: the game's own flat sprites
// (IsGroundDecal: a skid, oil, a mine, a pool of blood) as their rectangle, and the quads the port draws beside the
// sprites (AddTopDownQuad: blood_effects' tyre tracks, footprints and stains) by their corners. Either way it is one
// flat card of the sprite pass (PortModels3DDraw: lifted 0.02 cells off the floor, blended when it is see-through or
// soft, no shadow), so alpha, edge and depth are decided here and nowhere else.
struct GroundMark
{
    const void* mTexture;
    // The floor it lies on, and how solid it is (1: as the art).
    float mZ, mAlpha;
    // The art's outline melts into the road (Instance::mMark). Only a rectangle can have it: the edge is measured in
    // the art's own pixels, which the card's size gives; a run of quads is one card of no size of its own.
    bool mSoft;
    // As SetLastSunLift and SetLastDepthZ take them; 0: the card's own place.
    float mSunLift, mDepthZ;
};

// `corners`: x, y on the map, then u, v in the texture, going round (AddFlatQuad's); quads that follow one another with
// the same texture, height, alpha, lift and depth plane are one card. Null: the rectangle below is the mark.
static void AddGroundMark(const GroundMark& mark, const float (*corners)[4], float x = 0.0f, float y = 0.0f,
                          float width = 0.0f, float height = 0.0f, float angle = 0.0f)
{
    if (!mark.mTexture)
    {
        return;
    }
    if (corners)
    {
        PortModels3DDraw::AddFlatQuad(mark.mTexture, corners, mark.mZ, mark.mAlpha, mark.mSunLift, mark.mDepthZ);
        return;
    }
    PortModels3DDraw::AddFlatSprite(mark.mTexture, x, y, mark.mZ, width, height, angle);
    PortModels3DDraw::SetLastFade(mark.mAlpha);
    if (mark.mSunLift > 0.0f)
    {
        PortModels3DDraw::SetLastSunLift(mark.mSunLift);
    }
    if (mark.mDepthZ > 0.0f)
    {
        PortModels3DDraw::SetLastDepthZ(mark.mDepthZ);
    }
    if (mark.mSoft)
    {
        PortModels3DDraw::SetLastMark();
    }
}

// The people in a car. The game takes a body that gets into one out of the world and its top-down picture shows nobody in
// there; behind the 3D view's clear windows the cars drove themselves. Only a picture: who sits there is read from the
// game (Car::mDriver, Car::mPassengersList), nothing is written.
// (RiderCar, the seats and the way to them: boarding.inl)

#if defined(REG2_VR)
// PLAN-VR (turn 1127): what the player's hands touch in the car he sits in: its model's triangles, made when he first sits in
// one. Not what a hand takes hold of (the steering wheel is a disc of its own, the lever), nor the marks and needles on the
// dials, nor the turret, nor what is worked in the tank's room (its lever, its shells). The tank's room is shut in by its own walls, and the hull goes through it.
PortVR::Cage* CageOf(const PortModels3D::Model& model)
{
    static std::unordered_map<const PortModels3D::Model*, std::unique_ptr<PortVR::Cage>> sCages;
    std::unique_ptr<PortVR::Cage>& cage = sCages[&model];
    if (cage)
    {
        return cage.get();
    }
    cage = std::make_unique<PortVR::Cage>();
    const auto named = [&model](const PortModels3D::Mesh& mesh, const char* pText) {
        return mesh.mMaterial >= 0 && static_cast<size_t>(mesh.mMaterial) < model.mMaterials.size() &&
               strstr(model.mMaterials[static_cast<size_t>(mesh.mMaterial)].mName, pText) != nullptr;
    };
    bool room = false;
    for (const auto& mesh : model.mMeshes)
    {
        room = room || named(mesh, "_inside");
    }
    for (const auto& mesh : model.mMeshes)
    {
        const bool wheel = named(mesh, "cabin_wheel") && !named(mesh, "_door_");
        if (wheel || named(mesh, "cabin_brake") || named(mesh, "cabin_needle") || named(mesh, "cabin_dial") || named(mesh, "cabin_mark") ||
            named(mesh, "tyre") || named(mesh, "cabin_firelever") || named(mesh, "cabin_shells") || named(mesh, "cabin_loaded") || named(mesh, "_lid") || (room && !named(mesh, "_inside")))
        {
            continue;
        }
        const auto corner = [&mesh](uint32_t i) { return PortVR::Vec{mesh.mPos[i * 3], mesh.mPos[i * 3 + 1], mesh.mPos[i * 3 + 2]}; };
        for (size_t i = 0; i + 2 < mesh.mIdx.size(); i += 3)
        {
            cage->Add(corner(mesh.mIdx[i]), corner(mesh.mIdx[i + 1]), corner(mesh.mIdx[i + 2]));
        }
    }
    for (const auto& mesh : model.mMeshes)
    {
        if (!named(mesh, "cabin_block"))
        {
            continue;
        }
        // The tank's window: the armoured glass in it is not drawn, only its edge (turret.py).
        const float z = (mesh.mMin[2] + mesh.mMax[2]) * 0.5f;
        const PortVR::Vec low = {mesh.mMin[0], mesh.mMin[1], z}, high = {mesh.mMax[0], mesh.mMax[1], z};
        cage->Add(low, {high.x, low.y, z}, high);
        cage->Add(low, high, {low.x, high.y, z});
    }
    cage->Finish();
    const float *w = model.mSteeringWheel, *n = model.mSteeringAxis;
    cage->SetDisc({w[0], w[1], w[2]}, {n[0], n[1], n[2]}, model.mSteeringRadius);
    return cage.get();
}
#endif

// The driver's hands on the rim, at its far left and right (nine and three o'clock). They go round with it as far as his arms
// reach; past that the rim runs on through them, as in a real turn of the wheel.
void GripWheel(const PortModels3D::Model& model, const std::array<float, 3>& seat, float scale, float steering,
               PortModels3DDraw::PedClipPlay* pClip)
{
    const float* n = model.mSteeringAxis;
    const float up[3] = {0.0f, n[2], -n[1]}; // in the wheel's plane, over x (the car's left)
    pClip->mHold = true;
    memcpy(pClip->mRimAxis, n, sizeof(pClip->mRimAxis));
    for (int side = 0; side < 2; side++)
    {
        // The hand that goes up lets the rim run on sooner: far up his wrist has no way to follow.
        const float most = (steering < 0.0f) == (side == 0) ? kSteerUp : kSteerHands;
        const float angle = (side ? 3.14159265f : 0.0f) - most * tanhf(steering / most);
        const float c = cosf(angle), s = sinf(angle);
        const float hub[3] = {model.mSteeringWheel[0] - seat[0], model.mSteeringWheel[1] - seat[1], model.mSteeringWheel[2] - seat[2]};
        for (int i = 0; i < 3; i++)
        {
            const float x = i == 0 ? 1.0f : 0.0f;
            pClip->mRimOut[side][i] = x * c + up[i] * s;
            pClip->mRimUp[side][i] = (up[i] * c - x * s) * (side ? -1.0f : 1.0f);
            pClip->mRim[side][i] = (hub[i] + pClip->mRimOut[side][i] * model.mSteeringRadius) * scale / kRiderScale +
                                   (i == 1 ? kSeatHeight : 0.0f);
        }
    }
}

// PLAN-VR: how much further back than the cabin's eye point the driver's eyes are in the headset. The cars have their wheel
// 19 to 44 cm ahead of that point: too near in one, out of reach in the next. In the headset it is the same in them all.
float DriverBack(const PortModels3D::Model& model, size_t seat)
{
    const float kWheelAhead = 0.088f; // 36 cm to the middle of the wheel
    if (seat != 0 || !PortVR::Running() || !model.mHasEye || model.mSteeringRadius <= 0.0f)
    {
        return 0.0f;
    }
    return fmaxf(fminf(model.mSteeringWheel[2] + kWheelAhead - model.mEye[2], 0.045f), -0.012f);
}

// `body` a ped_graphic_type, `remap` its palette (-1: the sprite's own), `pWho` what the head is picked by.
void AddRider(const RiderCar& car, size_t seat, int body, int remap, const void* pWho, bool isPlayer, const Car* pCar = nullptr, const Ped* pPed = nullptr)
{
    const int block = body == ped_graphic_type::civilian_0 ? 0 : (body == ped_graphic_type::cop_2 ? 316 : 158);
    PedLook look;
    ReadPedLook(sprite_types_enum::ped_3, block, remap >= 0 ? palette_types_enum::ped_remaps_4 : palette_types_enum::sprites_2,
                remap, nullptr, &look);
    if (isPlayer)
    {
        KeepHeroHead(&look);
    }
    const PedFigure figure = FigureOf(pWho, body, look, isPlayer);
    const int model = figure.mModel;
    if (model < 0)
    {
        return;
    }
    int hair = 0, beard = 0, face = 0;
    PedHeadLook(pWho, look, isPlayer, figure.mWoman, &hair, &beard, &face);

    // The seat in the level: the car's own turn and lean, as models.vert.glsl gives them to its metal.
    const std::array<float, 3>& at = car.mModel->mSeats[seat];
    float lx = at[0] * car.mScale, ly = -at[2] * car.mScale, lz = at[1] * car.mScale - kSeatHeight * kRiderScale;
    const float ct = cosf(car.mTilt[0]), st = sinf(car.mTilt[0]), cr = cosf(car.mTilt[1]), sr = sinf(car.mTilt[1]);
    const float ty = ly * ct - lz * st, tz = ly * st + lz * ct;
    const float tx = lx * cr + tz * sr;
    lz = -lx * sr + tz * cr;
    lx = tx;
    ly = ty;
    const float c = cosf(car.mAngle), s = sinf(car.mAngle);

    PortModels3DDraw::PedClipPlay clip;
    clip.mWeight = 1.0f;
    SeatClip(car, seat, &clip);
    if (pPed)
    {
        // Just in: the legs are still on their way over the sill and the hands on theirs to the wheel (boarding.inl).
        SeatNote& note = KeptState(sSeatNotes, pPed);
        const bool known = note.mCar == pCar && note.mSeat == static_cast<int>(seat) && note.mLastFrame && sFrameCounter - note.mLastFrame <= 3;
        const float ticks = known ? static_cast<float>(PortInterp::DrawTime() - note.mSince) : 1000.0f;
        if (ticks >= 0.0f && ticks < 20.0f)
        {
            BoardReach reach;
            Settle(BoardCarNow(const_cast<Car*>(pCar)), note, ticks, &clip, &reach);
            const float root[4] = {car.mX + lx * c + ly * s, car.mY - lx * s + ly * c, car.mZ + lz, car.mAngle};
            SetReach(reach, root, kRiderScale, &clip);
        }
        note.mSince = known ? note.mSince : -1000.0;
        note.mLastFrame = sFrameCounter;
        note.mCar = pCar;
        note.mSeat = static_cast<int>(seat);
    }
    const float idle = fmodf(PortFrameLoop::DrawnWorldSeconds(), 600.0f);
    // The helmets go through the roof, and the Loonies' eyes on springs.
    // PLAN-VR: in the headset he sits a little further back than his eyes: looking down, one saw into the collar.
    const float back = isPlayer && PortVR::Running() && EyeViewNow() ? 0.045f + DriverBack(*car.mModel, seat) * car.mScale : 0.0f;
    PortModels3DDraw::AddPed(model, car.mX + lx * c + (ly - back) * s, car.mY - lx * s + (ly - back) * c, car.mZ + lz, kRiderScale, car.mAngle, look.mColours, 0.0f,
                             0.0f, 0.0f, 0.0f, 0.0f, 0.0f, hair, beard, face, -1.0f, 0.0f,
                             look.mOutfit & ~static_cast<unsigned int>(PortModels3DDraw::kPedHelmet | PortModels3DDraw::kPedLoony), 0.0f, 0.0f, -1, idle);
    PortModels3DDraw::SetLastPedClip(clip);
    PortModels3DDraw::SetLastPhysique(figure.mPhysique);
    PortModels3DDraw::AddCarTilt(car.mTilt[0], car.mTilt[1]);
    PortModels3DDraw::SetLastFade(car.mFade);
    PortModels3DDraw::SetLastRider(car.mHost);
    if (isPlayer && PortVR::Running() && car.mModel->mSteeringRadius > 0.0f)
    {
        // PLAN-VR: the steering wheel for the player's own hands, through the car's lean and turn as the seat above.
        const PortModels3D::Model& m = *car.mModel;
        const auto way = [&](float x, float y, float z, float out[3]) {
            const float ax = x, ay = -z, az = y;
            const float vy = ay * ct - az * st, vz = ay * st + az * ct;
            const float vx = ax * cr + vz * sr;
            out[0] = vx * c + vy * s;
            out[1] = -vx * s + vy * c;
            out[2] = -ax * sr + vz * cr;
        };
        PortVRPlay::Cabin cabin;
        cabin.mHost = car.mHost;
        cabin.mDriver = seat == 0;
        cabin.mSeatSide = at[0] >= 0.0f ? 1.0f : -1.0f;
        cabin.mRadius = m.mSteeringRadius * car.mScale;
        way(m.mSteeringWheel[0] * car.mScale, m.mSteeringWheel[1] * car.mScale, m.mSteeringWheel[2] * car.mScale, cabin.mHub);
        cabin.mHub[0] += car.mX;
        cabin.mHub[1] += car.mY;
        cabin.mHub[2] += car.mZ;
        const float* n = m.mSteeringAxis;
        way(n[0], n[1], n[2], cabin.mAxis);
        way(0.0f, n[2], -n[1], cabin.mUp);
        way(1.0f, 0.0f, 0.0f, cabin.mLeft);
        way(0.0f, 1.0f, 0.0f, cabin.mTop);
        way(0.0f, 0.0f, 1.0f, cabin.mBack);
        cabin.mCar[0] = car.mX;
        cabin.mCar[1] = car.mY;
        cabin.mCar[2] = car.mZ;
        cabin.mScale = car.mScale;
        if (m.mHasEye)
        {
            // Under the chin and a little ahead: clear by more than a hand of everything in all the vehicles there are.
#if defined(REG2_VR)
            cabin.mCage = CageOf(m);
#endif
            cabin.mFree[0] = m.mEye[0] + at[0] - m.mSeats[0][0];
            cabin.mFree[1] = m.mEye[1] + at[1] - m.mSeats[0][1] - 0.053f;
            cabin.mFree[2] = m.mEye[2] + at[2] - m.mSeats[0][2] - 0.020f;
        }
        const auto put = [&](const float p[3], float out[3]) {
            way(p[0] * car.mScale, p[1] * car.mScale, p[2] * car.mScale, out);
            out[0] += car.mX;
            out[1] += car.mY;
            out[2] += car.mZ;
        };
        const auto lever = [&](const float pin[3], const float grip[3], float turn, PortVRPlay::Lever* pOut) {
            // Its pin, its grip let go, and its grip pulled all the way (LeverMatrix of models3d_draw.cpp).
            const float dy = grip[1] - pin[1], dz = grip[2] - pin[2], bc = cosf(turn), bs = sinf(turn);
            const float pulled[3] = {grip[0], pin[1] + dy * bc - dz * bs, pin[2] + dy * bs + dz * bc};
            pOut->mTurn = turn;
            put(pin, pOut->mPin);
            put(grip, pOut->mGrip);
            put(pulled, pOut->mPulled);
        };
        if (m.mBrakeTurn > 0.0f)
        {
            lever(m.mBrakePin, m.mBrakeGrip, m.mBrakeTurn, &cabin.mBrake);
        }
        if (m.mGunRoom)
        {
            cabin.mGunRoom = true;
            lever(m.mFirePin, m.mFireGrip, m.mFireTurn, &cabin.mFire);
            put(m.mBreech, cabin.mBreech);
            put(m.mShells[0], cabin.mShells[0]);
            put(m.mShells[1], cabin.mShells[1]);
        }
        PortVRPlay::SetCabin(cabin);
    }
    if (isPlayer && (sEyeView || sEyeDiveDir != 0) && sTppOn && car.mModel->mHasEye)
    {
        // PLAN-VR stage 1: the eye view sits here: the cabin's eye point moved from the driver's seat to this one,
        // through the car's lean as the seat above, for BuildCamera; the player's body is left out, the car stays.
        const std::array<float, 3>& first = car.mModel->mSeats[0];
        const float* pEye = car.mModel->mEye;
        const float ex = (pEye[0] + at[0] - first[0]) * car.mScale, ey = -(pEye[2] + DriverBack(*car.mModel, seat) + at[2] - first[2]) * car.mScale;
        const float ez = (pEye[1] + at[1] - first[1]) * car.mScale;
        const float uy = ey * ct - ez * st, uz = ey * st + ez * ct;
        sSeatEye[0] = ex * cr + uz * sr;
        sSeatEye[1] = uy;
        sSeatTurn = car.mTurn;
        if (car.mTurn != 0.0f)
        {
            const float rc = cosf(car.mTurn), rs = sinf(car.mTurn), x = sSeatEye[0], y = sSeatEye[1];
            sSeatEye[0] = x * rc + y * rs + car.mShift[0];
            sSeatEye[1] = y * rc - x * rs + car.mShift[1];
        }
        sSeatEyeZ = car.mZ + (-ex * sr + uz * cr);
        sSeatTilt[0] = car.mTilt[0];
        sSeatTilt[1] = car.mTilt[1];
        sSeatEyeAge = 0;
        if (!EyeViewNow())
        {
            PortModels3DDraw::SetLastEyeFade(EyeDiveBodyFade());
            return; // the camera is on its way in or out: the car is drawn whole
        }
        // The driver's own body stays, without its head: the arms on the wheel and the knees under it.
        // REG2_3D_FPNODRIVER leaves it out, as turn 1023 began.
        static const bool sNoDriver = getenv("REG2_3D_FPNODRIVER") != nullptr;
        if (sNoDriver)
        {
            PortModels3DDraw::SetLastEyeHidden();
        }
        else
        {
            PortModels3DDraw::SetLastNoHead();
        }
        PortModels3DDraw::SetEyeInside(car.mHost);
    }
}

// The room of a tank turns with its turret, and so does whoever sits in it: the same car, turned about the turret's axis. Its
// lean is the hull's, told along the turned axes.
RiderCar TurnRoom(const RiderCar& car, float turn)
{
    RiderCar room = car;
    const float px = car.mModel->mRoomPivot[0] * car.mScale, py = -car.mModel->mRoomPivot[1] * car.mScale;
    const float c = cosf(turn), s = sinf(turn), ca = cosf(car.mAngle), sa = sinf(car.mAngle);
    room.mTurn = turn;
    room.mShift[0] = px - (px * c + py * s);
    room.mShift[1] = py - (py * c - px * s);
    room.mX += room.mShift[0] * ca + room.mShift[1] * sa;
    room.mY += room.mShift[1] * ca - room.mShift[0] * sa;
    room.mAngle += turn;
    room.mTilt[0] = car.mTilt[0] * c - car.mTilt[1] * s;
    room.mTilt[1] = car.mTilt[1] * c + car.mTilt[0] * s;
    room.mZ += (py * car.mTilt[0] - px * car.mTilt[1]) - (py * room.mTilt[0] - px * room.mTilt[1]);
    return room;
}

void AddRiders(const Car* pCar, const RiderCar& car)
{
    if (!car.mModel || car.mModel->mSeats.empty())
    {
        return;
    }
    // A body still on its feet (getting in or out) is in the level itself.
    const auto inside = [](const Ped* pPed) { return pPed && !pPed->mGameObject; };
    const Ped* pPlayer = gGame_0x40 && gGame_0x40->mDrawPlayer ? gGame_0x40->mDrawPlayer->GetCameraModePed() : nullptr;
    // PLAN-VR: the tank's room is there for the eye in it alone (carsmith/turret.py): from outside nobody is seen in there.
    if (pCar->IsTank() && (!pPlayer || pPlayer->get_car() != pCar || !(sEyeView || sEyeDiveDir != 0) || !sTppOn))
    {
        return;
    }
    if (inside(pCar->mDriver))
    {
        const Ped* pPed = pCar->mDriver;
        if (pPed->get_occupation() == ped_ocupation_enum::dummy_driver_4)
        {
            // One Ped drives all of the ambient traffic, so its look comes from the car,
            // or it is the soldier the game pulls out of these three (Char::UpdateAnimState).
            const unsigned int hash = PortTrafficDriver::Key(pCar);
            const bool army = pCar->mCarInfoIdx == car_model_enum::apc || pCar->mCarInfoIdx == car_model_enum::JEEP ||
                              pCar->mCarInfoIdx == car_model_enum::TANK;
            // The outfit he is thrown out in (port/src/traffic_driver.hpp); with that off, one of the street's own.
            const int civilian = PortTrafficDriver::SameLook() ? PortTrafficDriver::Remap(pCar) : 31 + static_cast<int>((hash >> 8) % 21u);
            AddRider(car, 0, army ? ped_graphic_type::cop_2 : ped_graphic_type::civilian_0, army ? ped_remap_enum::ped_remap_army : civilian,
                     reinterpret_cast<const void*>(static_cast<uintptr_t>(hash)), false);
        }
        else
        {
            AddRider(car, 0, pPed->mGraphicType, PedLookRemap(pPed), pPed, pPed == pPlayer, pCar, pPed);
        }
    }
    const PedListNode* pNode = pCar->mPassengersList.mpFirstPed;
    size_t seat = FirstPassengerSeat(pCar, *car.mModel);
    for (; pNode && seat < car.mModel->mSeats.size(); pNode = pNode->mpNext)
    {
        if (const Ped* pPed = pNode->mCharPed; inside(pPed))
        {
            AddRider(car, seat++, pPed->mGraphicType, PedLookRemap(pPed), pPed, pPed == pPlayer, pCar, pPed);
        }
    }
}

bool HideSprite(void* pSprite)
{
    const bool tpp = PollToggle();
    if (!tpp && !sTopDown3D)
    {
        // The game's own pictures, its fire, water and smoke too (turn 1167). reG2-3D (turn 908): a shot's tracer over them.
        Sprite* pShot = static_cast<Sprite*>(pSprite);
        if (PortParticles::Enabled() && pShot && pShot->mpVisualShape && IsShot(pShot))
        {
            EmitTracer2D(pShot);
        }
        // Top-down: the game's sprites are the picture. The ones that cast a shadow in its own layer are recorded
        // for the sun's shadow map (PortTdSprites), so buildings are not the only casters there. (Turn 486: the
        // classic 2D frame — REG2_3D_TD2D=1 now that the top-down view is drawn by the 3D pipeline.)
        PortTdSprites::SetCarSpriteShadowLift(0.0f);
        if (PortTdSprites::Capturing() && gGame_0x40 && gGame_0x40->mDrawPlayer && gTextureCache_15D8)
        {
            Sprite* p = static_cast<Sprite*>(pSprite);
            if (p && p->mpVisualShape && p->CastsShadow())
            {
                // A car's sprite is the car seen from above; stood on edge as a card and thrown at the sun it makes
                // a stacked, jagged slab (the shadow the game's own top-down layer never had). Its 3D model is in the
                // addons for every car in the table, so the top-down map casts the car's real silhouette instead.
                if (Car* pCar = p->AsCar())
                {
                    const int model = PortModels3D::FindCar(pCar->mCarInfoIdx);
                    if (model >= 0 && !PortModels3DDraw::SpritesInsteadOfModels())
                    {
                        PortModels3DDraw::CarShadow caster = {};
                        caster.mModel = model;
                        caster.mX = ToF(p->mXy.x);
                        caster.mY = ToF(p->mXy.y);
                        caster.mZ = SpriteZ(p);
                        caster.mScale = CarScale(pCar, p);
                        caster.mAngle = ToF(p->mRotation.rValue) * kAng16ToRadians;
                        ReadCarPlan(pCar, &caster.mPlanWidth, &caster.mPlanHeight);
                        float damage = static_cast<float>(pCar->mDamage) / 16000.0f;
                        caster.mDamage = damage < 0.0f ? 0.0f : (damage > 1.0f ? 1.0f : damage);
                        caster.mDamageBits = pCar->mDamagedAreas.GetRaw();
                        ReadCarDoors(pCar, caster.mDoors);
                        PortModels3DDraw::CaptureCarShadow(caster);
                        // The car's own model is in the shadow map right above its sprite: shade the sprite's sun
                        // term as if the query were at the roof, so the body is not shadowed by itself. The shadow
                        // the model casts still falls on the road around the car.
                        float modelTop = 0.0f;
                        if (const PortModels3D::Model* pModel = PortModels3D::Get(model))
                        {
                            for (size_t m = 0; m < pModel->mMeshes.size(); m++)
                            {
                                if (pModel->mMeshes[m].mMax[1] > modelTop)
                                {
                                    modelTop = pModel->mMeshes[m].mMax[1];
                                }
                            }
                        }
                        if (modelTop <= 0.01f)
                        {
                            modelTop = 0.50f;
                        }
                        PortTdSprites::SetCarSpriteShadowLift(modelTop * caster.mScale + 0.08f);
                        return false;
                    }
                }
                // A pedestrian's 3D model casts the shadow too: the sprite card was the art of the current walk
                // frame stood on edge, so the shadow jumped with the animation and swung round the body as it
                // turned. The model follows the same gait the 3D view gives it (and lies down with the body).
                if (Char* pChar = p->AsCharB4())
                {
                    Ped* pPed = pChar->get_ped();
                    if (pPed && PortModels3D::FindPedByOrdinal(pPed->mGraphicType) >= 0 && !PortModels3DDraw::SpritesInsteadOfModels())
                    {
                        PedLook look;
                        ReadPedLook(p, &look);
                        const PedFigure figure = FigureOf(PersonKey(pPed), pPed->mGraphicType, look,
                                                          gGame_0x40->mDrawPlayer && pPed == gGame_0x40->mDrawPlayer->GetCameraModePed());
                        PortModels3DDraw::PedShadow caster = {};
                        caster.mModel = figure.mModel;
                        caster.mPhysique = figure.mPhysique;
                        caster.mX = ToF(p->mXy.x);
                        caster.mY = ToF(p->mXy.y);
                        caster.mZ = SpriteZ(p);
                        caster.mScale = look.mScale;
                        caster.mAngle = ToF(p->mRotation.rValue) * kAng16ToRadians;
                        memcpy(caster.mColours, look.mColours, sizeof(caster.mColours));
                        caster.mOutfit = look.mOutfit;
                        float speed = 0.0f, sink = 0.0f;
                        PedGait(p, caster.mX, caster.mY, sWorldDt, &caster.mPhase, &caster.mSwing, &caster.mRun, &speed,
                                pChar->mAnimationState);
                        PedPlace place; // the game's own sprite is the picture here: the shadow stays under it
                        caster.mDown = PedClipUpdate(p, pChar, caster.mSwing, sWorldDt, &caster.mClip, &caster.mAngle,
                                                     &sink, &place);
                        if (caster.mDown)
                        {
                            caster.mSwing = 0.0f;
                        }
                        caster.mZ -= sink;
                        PortModels3DDraw::CapturePedShadow(caster);
                        return false;
                    }
                }
                const STexture* pTexture = gTextureCache_15D8->GetSpriteTexture(p->mSpriteTypeEnum, p->mTypeSpriteIdx,
                                                                               p->mPaletteType, p->mRemap);
                if (pTexture)
                {
                    // The layer the game draws the sprite at (RoundZToLayer in Sprite::Draw).
                    const float z = floorf(ToF(p->mZpos) + 0.5f);
                    // Any remaining sprite card faces the light: a top-down sprite stood on edge as an oriented
                    // panel swung round with its rotation, so the shadow shrank and jumped as it turned.
                    PortTdSprites::Capture(const_cast<STexture*>(pTexture), ToF(p->mXy.x), ToF(p->mXy.y), z,
                                           ToF(p->mRotation.rValue) * kAng16ToRadians, ToF(p->mpVisualShape->mWidth),
                                           ToF(p->mpVisualShape->mHeight),
                                           p->mSpriteTypeEnum == sprite_types_enum::ped_3);
                }
            }
        }
        return false;
    }
    if (!gGame_0x40 || !gGame_0x40->mDrawPlayer)
    {
        return false;
    }
    // A sprite may only go away when the 3D view is really there to replace it: a baked world, a target and a way to
    // draw something in its place. Otherwise the 2D layer would vanish under a 3D frame.
    if (!sWorldBaked || !PortWorld3D::HasGeometry() || !PortPass3D::Ready())
    {
        return false;
    }
    const bool haveModels = PortModels3DDraw::Ready();
    if (!haveModels && !PortModels3DDraw::SpritesReady())
    {
        return false;
    }

    Sprite* p = static_cast<Sprite*>(pSprite);
    if (sDupDbg && DupLogFirstTime(p))
    {
        for (size_t i = 0; i < sSpritesSeen.size(); i++)
        {
            if (sSpritesSeen[i] == p)
            {
                // The same sprite walked into the draw list twice in one frame (it sits in two cells' buckets, or
                // the game added two links): in 2D that is the same picture twice, in 3D a second model or card.
                LogLine("[dupdbg] sprite %p type %d drawn again this frame at %.2f %.2f z %.2f\n",
                        static_cast<void*>(p), static_cast<int>(p->mSpriteTypeEnum), ToF(p->mXy.x), ToF(p->mXy.y),
                        SpriteZ(p));
                break;
            }
        }
    }
    sSpritesSeen.push_back(p);
    const STexture* pSpriteTexture =
        gTextureCache_15D8
            ? gTextureCache_15D8->GetSpriteTexture(p->mSpriteTypeEnum, p->mTypeSpriteIdx, p->mPaletteType, p->mRemap)
            : nullptr;

    // The turret objects the game attaches to a tank, a fire truck or the gun jeep (its own cannon sprites): the car's
    // model now carries that assembly as geometry the renderer turns by the game's angle, so the attached sprite
    // would be a second cannon floating over the roof. Hidden wherever the owning car has a 3D model to stand in.
    if (Object* pAttached = p->AsObject2C())
    {
        const s32 attachedModel = pAttached->mDefinition ? pAttached->mDefinition->mObjectIdx : -1;
        if (attachedModel == objects::water_cannon_114 || attachedModel == objects::tank_cannon_148 || attachedModel == 248 ||
            attachedModel == objects::tv_antenna_149)
        {
            Car* pOwner = CarryingCar(p);
            if (pOwner && !sSpriteLook && PortModels3D::FindCar(pOwner->mCarInfoIdx) >= 0)
            {
                sSpritesHidden++;
                return true;
            }
        }
    }

    // As see-through as in the game's own view: the player's body under INVISIBILITY, the puffs of a small car fire.
    const float seeThrough = p->GetBlendMode() ? static_cast<float>(p->GetAlphaBits()) / 255.0f : 1.0f;
    // The game's own sprite as a billboard: the test build uses it for everything, and it is the fallback for a body
    // or a vehicle whose model is missing. An object — a lamp post, a pick-up, a decoration — always takes this road:
    // there are no models for those, and drawing them keeps the street furnished.
    // Turn 540: how far the card's shadow lookups are lifted — set below for a card lying under its own shadow-only
    // model. The card is added before the model, so the lift is applied here as the billboard is placed.
    float shadowLift = 0.0f;
    auto addBillboard = [&](float fade = 1.0f, bool castsShadow = true) -> bool {
        if (!pSpriteTexture || !p->mpVisualShape)
        {
            return false;
        }
        // Turn 633: a car's card is the picture Sprite::Draw would have drawn — the game's damage / door-delta mask
        // texture, and at dusk/night the lights-only overlay quad — not the base sprite.
        const void* pBodyKey = pSpriteTexture;
        const void* pLightsKey = nullptr;
        if (p->AsCar())
        {
            CarCardTextures(p, pSpriteTexture, &pBodyKey, &pLightsKey);
        }
        // Shots lie along their way, on the line from the barrel (ShotFromBarrel): they stood on the road like posts.
        const bool isShot = IsShot(p);
        const bool shot = !sSpriteLook && isShot;
        const float shotLift = 0.30f;
        float cardX = ToF(p->mXy.x);
        float cardY = ToF(p->mXy.y);
        float cardZ = SpriteZ(p) + (shot ? shotLift : 0.0f);
        f32 trail[3];
        // The sparks a shotgun's pellet ends in (frames 127..131, ParticleManager::EmitImpactParticles) lie on its line too.
        const int sparkFrame = ParticleFrameOf(p);
        if (!sSpriteLook && sparkFrame >= 127 && sparkFrame <= 131 && RocketTrailOffset(cardX, cardY, cardZ, trail, 1.2f, 20))
        {
            cardX += trail[0];
            cardY += trail[1];
            cardZ += trail[2];
        }
        if (shot && !p->AsObject2C() && RocketTrailOffset(cardX, cardY, cardZ - shotLift, trail))
        {
            cardX += trail[0];
            cardY += trail[1];
            cardZ += trail[2] - shotLift;
            static const bool sTrailDbg = getenv("REG2_3D_TRACERDBG") != nullptr;
            if (sTrailDbg)
            {
                LogLine("[tracerdbg] puff at %.2f %.2f z %.2f off %.3f %.3f %.3f\n", cardX, cardY, cardZ, trail[0], trail[1],
                        trail[2]);
            }
        }
        if (shot && sparkFrame >= 104 && sparkFrame <= 168 && PortParticles3D::On())
        {
            const float t = Clamp01(static_cast<float>(sparkFrame - (sparkFrame >= 164 ? 164 : 104)) / 6.0f), grey = 0.45f + 0.2f * t;
            const float colour[3] = {grey, grey, grey};
            PortParticles3D::Lump(cardX, cardY, cardZ, 0.12f + 0.22f * t, static_cast<float>((reinterpret_cast<uintptr_t>(p) >> 4) % 628u) * 0.01f,
                                  0.3f + 0.6f * t, 0.5f * (1.0f - 4.0f * t), colour, 0.5f * (1.0f - 0.7f * t));
            sInstances++;
            return true;
        }
        if (const Object* pShotObject = shot ? p->AsObject2C() : nullptr; pShotObject && pShotObject->mObj3c)
        {
            f32 at[3], dir[3];
            if (!ShotFromBarrel(p, at, dir))
            {
                sInstances++;
                return true; // not out of the barrel yet
            }
            cardX = at[0];
            cardY = at[1];
            cardZ = at[2];
        }
        const float cardW = ToF(p->mpVisualShape->mWidth);
        const float cardH = ToF(p->mpVisualShape->mHeight);
        const float cardAngle = ToF(p->mRotation.rValue) * kAng16ToRadians;
        if (p->GetBlendMode() == 2)
        {
            // What the game adds to the picture (a rocket's trail, an electric arc, a molotov's flames) shines, as the
            // flame stream does: as a lit cut-out it was a dark card.
            PortModels3DDraw::AddFlame(pSpriteTexture, cardX, cardY, cardZ, cardW, cardH, cardAngle, shot);
            PortModels3DDraw::SetLastFade(fade * static_cast<float>(p->GetAlphaBits()) / 255.0f);
            sInstances++;
            return true;
        }
        if (shot)
        {
            // The lift AddFlatSprite gives a decal over the road is taken off again: in first person it is seen.
            // Not for the headset: from behind his gun he looks along the card, a red bar across the way of the shot.
            // Nor beside the particles' tracer (turn 1168).
            if (!((PortVR::Running() && EyeViewNow()) || PortParticles3D::On()) || !PortSettings::GunEffects())
            {
                PortModels3DDraw::AddFlatSprite(pSpriteTexture, cardX, cardY, cardZ - 0.02f, cardW, cardH, cardAngle);
                PortModels3DDraw::SetLastFade(fade);
                PortModels3DDraw::SetLastUnlitCard((p->mFlags & 4) != 0);
            }
            // reG2-3D (turn 806): the bullet's tracer along its flight (EmitTracer above)
            EmitTracer(p);
            sInstances++;
            return true;
        }
        // reG2-3D (turn 908): the bullet's tracer in the top-down 3D view too — the same streak and head the 3D view
        // draws (EmitTracer, whose camera looks straight down here, so the flight plots in the map plane). The card
        // stays the game's own sprite.
        if (sSpriteLook && isShot)
        {
            EmitTracer(p);
        }
        // Turn 633: the classic 2D renderer draws a sprite after the map blocks of its own layer and before the layer
        // above (Sprite::ComputeZLayer); the top-down card is depth-tested at that layer's top plane so the ramp
        // under it cannot clip it, while a deck or wall of a higher layer still covers it.
        const float layerZ = sSpriteLook ? static_cast<float>(p->ComputeZLayer()) + 1.0f + 0.02f : 0.0f;
        // Two eyes and a head that turns see the cards lie on the map, not follow the look.
        const bool lies = sSpriteLook && !sTopDown3D;
        // A shadow map knows no half-faded card: the last of it would be a black rectangle on the road.
        PortModels3DDraw::AddSprite(pBodyKey, cardX, cardY, cardZ, cardW, cardH, cardAngle,
                                    castsShadow && p->CastsShadow() && fade >= 1.0f);
        if (lies)
        {
            PortModels3DDraw::LayLastSprite();
        }
        PortModels3DDraw::SetLastFade(fade * seeThrough);
        const bool fire = !sSpriteLook && ((sparkFrame >= 20 && sparkFrame <= 40) || (sparkFrame >= 56 && sparkFrame <= 72) || (sparkFrame >= 96 && sparkFrame <= 103) || (sparkFrame >= 147 && sparkFrame <= 156));
        PortModels3DDraw::SetLastUnlitCard(fire || (p->mFlags & 4) != 0);
        if (shadowLift > 0.0f)
        {
            PortModels3DDraw::SetLastSunLift(shadowLift);
        }
        if (layerZ > 0.0f)
        {
            PortModels3DDraw::SetLastDepthZ(layerZ);
        }
        sInstances++;
        sCardLift = shadowLift;
        sCardDepthZ = layerZ;
        if (pLightsKey)
        {
            PortModels3DDraw::AddSprite(pLightsKey, cardX, cardY, cardZ, cardW, cardH, cardAngle, false);
            if (lies)
            {
                PortModels3DDraw::LayLastSprite();
            }
            PortModels3DDraw::SetLastFade(fade * seeThrough);
            PortModels3DDraw::SetLastUnlitCard(true);
            if (layerZ > 0.0f)
            {
                PortModels3DDraw::SetLastDepthZ(layerZ);
            }
            sInstances++;
        }
        return true;
    };
    // Turn 510: in the top-down 3D view the colour picture is the game's sprites (the billboard), but a car or a
    // body with a 3D model casts that model's shadow into the sun and lamp maps, exactly as the 3D view does. A
    // sprite card lying in the top-down camera's plane and lifted half its height over the road threw its picture
    // at the sun away from the car (and before the shader fix, unrotated); the model stands on the road and casts
    // the real silhouette. The car / body branches below add it, marked shadow-only so the colour pass skips it.
    bool shadowModel = false;
    for (const auto& rider : sRiders)
    {
        if (rider.first == p)
        {
            shadowLift = rider.second;
        }
    }
    if (sSpriteLook && haveModels && !sSpritesForced && pSpriteTexture && p->mpVisualShape)
    {
        if (Car* pShadowCar = p->AsCar())
        {
            const int model = PortModels3D::FindCar(pShadowCar->mCarInfoIdx);
            // The slab a crusher leaves is flat: the whole car's model must not cast its shadow.
            shadowModel = model >= 0 && !pShadowCar->IsEngineCrushed();
            if (shadowModel)
            {
                // Turn 540: the card queries the shadow maps at the model's roof (the classic top-down view's own
                // lift, PortTdSprites::SetCarSpriteShadowLift), so the model above it does not shade the sprite.
                shadowLift = ModelTopHeight(model, CarScale(pShadowCar, p), 0.50f) + 0.08f;
            }
        }
        else if (Char* pShadowChar = p->AsCharB4())
        {
            Ped* pShadowPed = pShadowChar->get_ped();
            const int model = pShadowPed ? PortModels3D::FindPedByOrdinal(pShadowPed->mGraphicType) : -1;
            shadowModel = model >= 0;
            if (shadowModel)
            {
                PedLook look = {};
                ReadPedLook(p, &look);
                shadowLift = ModelTopHeight(model, look.mScale, 0.50f) + 0.08f;
            }
        }
    }
    // What rides on a car is drawn after it, at the same height: it would lie in the model's shade too.
    for (const AttachedSprite* a = shadowModel && p->AsCar() ? p->AsCar()->mAttachments.mP18 : nullptr; a; a = a->mpNext)
    {
        sRiders.push_back({a->mpSprite, shadowLift});
    }
    // The view change's staggered sprite -> model change: the card's own alpha fades out first (spriteFade, 1 full ..
    // 0 gone) and the model fades in after a short gap (modelBlend, 0 gone .. 1 full) — ViewTransitionSpriteFade /
    // ViewTransitionModelBlend, and REG2_3D_MODELBLEND still cross-fades both at one value for a still. A body
    // without sprite art of its own has no card to fade from, so its model stays fully there. In the top-down 3D
    // view the sprite is the picture and the model is only its shadow caster: no fade, the card stays at full
    // strength and the model is not faded.
    const float modelBlend =
        shadowModel ? 1.0f : ((pSpriteTexture && p->mpVisualShape) ? ViewTransitionModelBlend() : 1.0f);
    const float spriteFade =
        shadowModel ? 1.0f : ((pSpriteTexture && p->mpVisualShape) ? ViewTransitionSpriteFade() : 0.0f);

    // Turn 1167: fire, water, smoke and blood are the eye views' own particles, or with PARTICLE EFFECTS off the game's
    // pictures; seen from above always the latter.
    if (PortParticles3D::On() && pSpriteTexture && EmitAsParticles(p))
    {
        sInstances++;
        sSpritesHidden++;
        return true;
    }
    // The flamethrower's stream as the game's pictures: additive, unlit, wider than from above, so that they overlap along
    // the jet, and laid on the weapon. The game launches a ped's puffs 0.12 cells ahead of its sprite: the first one is at
    // the muzzle (PedMuzzleRay), every other at its own distance from it on the line the shot has. A car's flamethrower and
    // a body without a gun model keep the game's own place.
    if (sTppOn && IsFlameStreamSprite(p) && pSpriteTexture && p->mpVisualShape)
    {
        const float h = ToF(p->mpVisualShape->mHeight);
        float hh = h * 0.62f, wide = h * 0.45f;
        float at[3] = {ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p)};
        if (Sprite* pShooter = FlameStreamShooter(p))
        {
            float muzzle[3], barrel[3], way[6];
            const float body[2] = {ToF(pShooter->mXy.x), ToF(pShooter->mXy.y)};
            if (PortModels3DDraw::PedMuzzleRay(pShooter, muzzle, barrel, body))
            {
                if (StreamWay(p, ParticleOf(p), way))
                {
                    const float to[3] = {way[3] - muzzle[0], way[4] - muzzle[1], way[5] - muzzle[2]};
                    const float reach = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
                    if (reach > 0.25f && to[0] * way[0] + to[1] * way[1] + to[2] * way[2] > 0.7f * reach)
                    {
                        way[0] = to[0] / reach;
                        way[1] = to[1] / reach;
                        way[2] = to[2] / reach;
                    }
                }
                const float along = fmaxf((at[0] - body[0]) * way[0] + (at[1] - body[1]) * way[1] - kFlameStreamLead - 0.18f, 0.0f);
                // As wide as the jet is there: whole at once, the first ones stood as a square beside the barrel.
                const float open = fminf(0.16f + 0.75f * along, 1.0f);
                hh *= open;
                wide *= open;
                at[0] = muzzle[0] + way[0] * (along + 0.25f * wide);
                at[1] = muzzle[1] + way[1] * (along + 0.25f * wide);
                // AddFlame stands a card's bottom on the height it is given: the jet's line runs through its middle.
                at[2] = fmaxf(muzzle[2] + way[2] * along - hh * 0.5f, SpriteZ(p) + 0.02f);
            }
        }
        PortModels3DDraw::AddFlame(pSpriteTexture, at[0], at[1], at[2], wide, hh, ToF(p->mRotation.rValue) * kAng16ToRadians);
        PortModels3DDraw::SetLastFade(0.55f);
        sInstances++;
        sSpritesHidden++;
        return true;
    }
    // Cigarette smoke and a shot's flash are placeholder dots and squares: an eye view has its own.
    if (sTppOn)
    {
        PortParticles::Quad q;
        if (CigaretteQuadForSprite(p, &q) || MuzzleFlashQuad(p, &q))
        {
            if (q.mColour[3] > 0.004f)
            {
                const Particle_4C* pFlash = PortParticles3D::On() && ParticleFrameOf(p) >= 197 ? ParticleOf(p) : nullptr;
                if (pFlash)
                {
                    const int flash = ParticleFrameOf(p) - 197;
                    const float yaw = ToF(p->mRotation.rValue) * kAng16ToRadians;
                    const float at[3] = {q.mX, q.mY, q.mZ}, dir[3] = {sinf(yaw), cosf(yaw), 0.0f};
                    PortParticles3D::Muzzle(q.mMuzzle, q.mMuzzleLeft, at, dir, static_cast<float>(flash & 3) / 3.0f, FirstSeen(pFlash),
                                            flash >= 4 ? 1.5f : FlashPower(pFlash->mpSprite));
                }
                else
                {
                    PortParticles::Emit(q);
                }
                sInstances++;
            }
            sSpritesHidden++;
            return true;
        }
    }
    if (PortModels3DDraw::SpritesInsteadOfModels() || !haveModels)
    {
        // Turn 510: the sprite card is the picture; a car or a body with a 3D model is also added as a shadow-only
        // caster by its own branch below, so its billboard does not throw a card shadow of its own.
        const bool drawn = addBillboard(1.0f, !shadowModel);
        if (!shadowModel)
        {
            sSpritesHidden++;
            return drawn || !pSpriteTexture;
        }
    }
    if (Car* pCar = p->AsCar())
    {
        // What a crusher leaves is a slab: the game's own picture of it, lying flat, not the whole car again.
        if (pCar->IsEngineCrushed() && pSpriteTexture && p->mpVisualShape)
        {
            PortModels3DDraw::AddFlatSprite(pSpriteTexture, ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p),
                                            ToF(p->mpVisualShape->mWidth), ToF(p->mpVisualShape->mHeight),
                                            ToF(p->mRotation.rValue) * kAng16ToRadians, true);
            sInstances++;
            sSpritesHidden++;
            return true;
        }
        const int model = PortModels3D::FindCar(pCar->mCarInfoIdx);
        if (model >= 0)
        {
            // The top-down end of the view change: the car is still its game sprite, exactly as the 2D view draws it
            // (fading out over the first step of the swoop, ViewTransitionSpriteFade).
            if (modelBlend <= 0.001f && addBillboard(spriteFade))
            {
                sSpritesHidden++;
                return true;
            }
            const float(*colours)[3] = LookOf(pSpriteTexture, ReadCarLook).mColours;
            // The car's own damage, the number the top-down view picks its sprite with: 0 clean, 32001 a wreck.
            // Read, never written — the model shows what the game's car has taken, the game keeps its own state.
            float damage = static_cast<float>(pCar->mDamage) / 16000.0f;
            damage = damage < 0.0f ? 0.0f : (damage > 1.0f ? 1.0f : damage);
            // The footprint of the car sprite, in cells, from the game's own car table: the renderer projects the
            // sprite onto the model from this and the sprite texture's own bounds, so no sprite layout is stored in
            // the model file.
            float planWidth = 0.0f, planLength = 0.0f;
            ReadCarPlan(pCar, &planWidth, &planLength);
            const float scale = CarScale(pCar, p);
            float doors[4];
            ReadCarDoors(pCar, doors);
            // The roof turret's own turn: the game keeps the angle on the attached cannon sprite (the tank's cannon,
            // the fire truck's water cannon, the gun jeep's machine gun), relative to the car's own facing — the
            // same number the top-down view draws the attached sprite at (Sprite rotation + mOffsetRot).
            float turret = 0.0f;
            if (pCar->IsTank() || pCar->IsFireTruck() || pCar->IsGunJeep() || pCar->IsTvVan())
            {
                for (AttachedSprite* a = pCar->mAttachments.mP18; a; a = a->mpNext)
                {
                    Object* pAttached = a->mpSprite ? a->mpSprite->AsObject2C() : nullptr;
                    if (!pAttached || !pAttached->mDefinition)
                    {
                        continue;
                    }
                    const s32 attachedModel = pAttached->mDefinition->mObjectIdx;
                    if (attachedModel == objects::water_cannon_114 || attachedModel == objects::tank_cannon_148 ||
                        attachedModel == 248 || attachedModel == objects::tv_antenna_149)
                    {
                        turret = ToF(a->mOffsetRot.rValue) * kAng16ToRadians;
                        if (attachedModel == objects::water_cannon_114)
                        {
                            // This sprite points backwards: ParticleManager::EmitFireTruckSprayParticle turns it too.
                            turret += 3.14159265f;
                        }
                        break;
                    }
                }
            }
            const PortModels3D::Model* pRoom = PortModels3D::Get(model);
            const bool ownRoom = pRoom && pRoom->mGunRoom && gGame_0x40 && gGame_0x40->mDrawPlayer && pCar->mDriver &&
                                 gGame_0x40->mDrawPlayer->GetCameraModePed() == pCar->mDriver && EyeViewNow() && !OwnBoardingNow();
            if (ownRoom)
            {
                if (!InGunRoom())
                {
                    sRoomTurn = turret;
                }
                if (!PortVR::Running())
                {
                    // As the camera was turned last, not as the last game step left the gun: the walls stand still before his eyes.
                    sRoomTurn = YawDelta(sViewYaw, PortInterp::DrawnTurn(p) * kAng16ToRadians);
                }
                static const bool sRoomDbg = getenv("REG2_3D_ROOMDBG") != nullptr;
                if (sRoomDbg && sFrameCounter % 60 == 0)
                {
                    LogLine("[room] turned %.3f, the game's gun %.3f, view yaw %.3f, hull %.3f\n", sRoomTurn, turret, sViewYaw, PortInterp::DrawnTurn(p) * kAng16ToRadians);
                }
                turret = sRoomTurn;
                sRoomFrame = sFrameCounter;
            }
            // The car's own lit lamps, from the same delta bits the game draws its sprite with: headlights
            // (FrontRightHeadlight_6 / FrontLeftHeadlight_23) and brake lights (BackRightBrakeLight_5 /
            // BackLeftBrakeLight_22). Damage clears the bit the lamp is on, so a smashed lamp stays dark.
            const unsigned int lampBits = pCar->mDamagedAreas.GetRaw();
            const float lampFront = (lampBits & ((1u << 6) | (1u << 23))) != 0u ? 1.0f : 0.0f;
            const float lampRear = (lampBits & ((1u << 5) | (1u << 22))) != 0u ? 1.0f : 0.0f;
            // A wreck: the game's own `IsMaxDamage()` (mDamage at 32001) — the burnt-out body sits on its springs.
            const float wreck = pCar->IsMaxDamage() ? 1.0f : 0.0f;
            if (FRAME_ENV("REG2_3D_CARDBG") && (pCar->mDamagedAreas.GetRaw() != 0u || pCar->mDamage > 0))
            {
                // What the model is given for one car: the damage number and the corner flags, so a car that was
                // hit in the game can be checked against the dent it shows.
                static unsigned sLastLog[16];
                static int sCarDbgCount;
                const unsigned slot = pCar->mCarInfoIdx & 15u;
                if ((sCarDbgCount++ % 240) == 0 || sLastLog[slot] != (pCar->mDamagedAreas.GetRaw() ^
                                                                     (static_cast<unsigned>(pCar->mDamage) << 8)))
                {
                    sLastLog[slot] = pCar->mDamagedAreas.GetRaw() ^ (static_cast<unsigned>(pCar->mDamage) << 8);
                    LogLine("[cardbg] car %d damage %d bits 0x%08x dent %.2f\n", static_cast<int>(pCar->mCarInfoIdx),
                            static_cast<int>(pCar->mDamage), pCar->mDamagedAreas.GetRaw(), damage);
                }
            }
            // The body leans with the ramp under it: the game keeps a car's z on the ramp's height field but the
            // sprite it draws is a picture from above with no attitude, so the 3D car drove up a ramp level on its
            // bumper. See CarSlopeTilt for the sampling and the easing. On top of it the body's own play on its springs.
            const float roadZ = SpriteZ(p) + CarLift(p);
            float tilt[2] = {0.0f, 0.0f}, road[2] = {0.0f, 0.0f}, spring[3] = {0.0f, 0.0f, 0.0f};
            if (planWidth > 0.0f && planLength > 0.0f)
            {
                CarSlopeTilt(p, ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p), PortInterp::DrawnTurn(p) * kAng16ToRadians,
                             planLength * scale * 0.5f, planWidth * scale * 0.5f, &road[0], &road[1]);
                if (!shadowModel)
                {
                    CarSuspension(pCar, ToF(p->mXy.x), ToF(p->mXy.y), roadZ, PortInterp::DrawnTurn(p) * kAng16ToRadians, road, spring);
                }
                tilt[0] = road[0] + spring[0];
                tilt[1] = road[1] + spring[1];
            }
            const float carZ = roadZ + spring[2];
            PortModels3DDraw::AddCar(model, ToF(p->mXy.x), ToF(p->mXy.y), carZ, scale,
                                     PortInterp::DrawnTurn(p) * kAng16ToRadians, colours, pSpriteTexture, damage,
                                     pCar->mDamagedAreas.GetRaw(), planWidth, planLength, doors,
                                     pCar->AreEmergencyLightsOn(), turret, lampFront, lampRear, wreck);
            PortModels3DDraw::SetLastFadeKey(p);
            const float steering = CarSteering(pCar);
            PortModels3DDraw::SetLastSteering(steering);
            PortModels3DDraw::SetLastBrake(CarBrakeLever(pCar));
            if (ownRoom)
            {
                // The lever goes with the shot, and a while later the next round is in (1.7 s between two, Weapon::tank_main_gun).
                const Weapon* pGun = gWeapon_8 ? gWeapon_8->find(pCar, weapon_type::tank_main_gun) : nullptr;
                const int wait = pGun ? pGun->mReloadTimer : 0;
                PortModels3DDraw::SetLastGun(Clamp01((static_cast<float>(wait) - 40.0f) / 10.0f), wait < 20);
            }
            {
                const float speed = CarSpeed(pCar);
                const float tubes = CarTubes(pCar);
                PortModels3DDraw::SetLastGauges(speed, 1.0f - damage, KeptState(sCarSteer, pCar).mTrip, tubes);
                if (tubes > 0.0f)
                {
                    const int station = PortPauseMenu::StationNow();
                    PortModels3DDraw::SetTubeRadio(station, PortRadioDial::FrequencyOf(station));
                    if (PortModels3DDraw::TubeMapShown())
                    {
                        static_assert(PortRadar3D::kNavSize == PortModels3DDraw::kTubeMapSize, "one picture");
                        const PortRadar3D::Nav nav = PortRadar3D::Navigation(ToF(p->mXy.x), ToF(p->mXy.y));
                        PortModels3DDraw::SetTubeMap(nav.mPixels, nav.mVersion, ToF(p->mXy.x), ToF(p->mXy.y), nav.mHasTarget ? nav.mTarget : nullptr);
                    }
                }
            }
            if (!shadowModel)
            {
                SetCarSurroundings(p, ToF(p->mXy.x), ToF(p->mXy.y), carZ);
            }
            if (!sSpriteLook)
            {
                PortModels3DDraw::SetLastEmblem(GangIconTexture(pCar));
            }
            PortModels3DDraw::AddCarTilt(tilt[0], tilt[1]);
            if (spring[0] != 0.0f || spring[1] != 0.0f || spring[2] != 0.0f)
            {
                PortModels3DDraw::SetLastSuspension(road[0], road[1], spring[2]);
            }
            if (shadowModel)
            {
                // The top-down 3D view's car: the sprite is the picture, this model only casts its shadow.
                PortModels3DDraw::SetLastShadowOnly(true);
            }
            if (modelBlend < 0.999f)
            {
                PortModels3DDraw::SetLastFade(modelBlend);
            }
            if (!shadowModel && !sSpriteLook && wreck == 0.0f)
            {
                const RiderCar seats = {PortModels3D::Get(model), PortModels3DDraw::InstanceCount() - 1, ToF(p->mXy.x), ToF(p->mXy.y),
                                        carZ, scale, PortInterp::DrawnTurn(p) * kAng16ToRadians, {tilt[0], tilt[1]}, modelBlend, steering};
                NoteBoardCar(pCar, model, seats, doors);
                if (OwnBoardingNow() && sOwnBoarding.mCar == pCar && EyeViewNow())
                {
                    PortModels3DDraw::SetEyeInside(seats.mHost); // no glass in front of the man who opens its door
                }
                AddRiders(pCar, pRoom && pRoom->mGunRoom ? TurnRoom(seats, turret) : seats);
            }
            if (modelBlend < 0.999f)
            {
                // The model arrives at modelBlend after the sprite card has already faded out (spriteFade, 0 by now —
                // it is only non-zero together with modelBlend through the REG2_3D_MODELBLEND still override).
                if (spriteFade > 0.001f)
                {
                    addBillboard(spriteFade);
                }
            }
            // The HUD preview above the radar must not show the car the player is sitting in: when the camera rests
            // on their own ride it would draw the very car they are driving as a "vehicle ahead" card.
            Ped* pPlayerPed = (gGame_0x40 && gGame_0x40->mDrawPlayer) ? gGame_0x40->mDrawPlayer->GetCameraModePed()
                                                                      : nullptr;
            if (!shadowModel && !(pPlayerPed && pPlayerPed->get_car() == pCar))
            {
                NoteTppModel(p, model, ToF(p->mXy.x), ToF(p->mXy.y), carZ, scale,
                             ToF(p->mRotation.rValue) * kAng16ToRadians);
            }
            sInstances++;
            sSpritesHidden++;
            return true;
        }
        // A vehicle with no model: its sprite as a billboard, not a hole. Said once per model in the log, so a
        // missing file is a line in the log and not a sprite the player has to notice.
        static unsigned char sMissingLogged[256];
        const int missingId = static_cast<int>(pCar->mCarInfoIdx);
        if (missingId >= 0 && missingId < 256 && !sMissingLogged[missingId])
        {
            sMissingLogged[missingId] = 1;
            LogLine("[render3d] car model %d has no 3D model: its sprite stands in\n", missingId);
        }
        const bool drawn = addBillboard();
        sSpritesHidden++;
        return drawn;
    }
    if (Char* pChar = p->AsCharB4())
    {
        Ped* pPed = pChar->get_ped();
        if (pPed)
        {
            int model = PortModels3D::FindPedByOrdinal(pPed->mGraphicType);
            if (model >= 0)
            {
                // The top-down end of the view change: the body is still its game sprite, as the 2D view draws it
                // (fading out over the first step of the swoop, ViewTransitionSpriteFade).
                if (modelBlend <= 0.001f && addBillboard(spriteFade))
                {
                    sSpritesHidden++;
                    return true;
                }
                // The body is sized and painted from the sprite it stands in for, so it keeps the sprite's
                // proportions against the map and wears the sprite's own colours.
                PedLook look;
                ReadPedLook(p, &look);
                const bool cameraPed = gGame_0x40->mDrawPlayer && pPed == gGame_0x40->mDrawPlayer->GetCameraModePed();
                if (cameraPed)
                {
                    KeepHeroHead(&look);
                }
                const void* pPerson = PersonKey(pPed);
                const PedFigure figure = FigureOf(pPerson, pPed->mGraphicType, look, cameraPed);
                model = figure.mModel;
                look.mScale *= figure.mTall;
                const bool down = PedIsDown(pChar);
                // reG2-3D (turn 775): the aim assist's candidate: a body on its feet (a man down is no target).
                if (!down)
                {
                    NoteTppPed(p, pPed, ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p), look.mScale);
                }
                // The animation state kept per body from frame to frame: the collapse of a body that went down, the
                // shoot's recoil, and the aim, guard and punch a pose blends through. The game hands these over as
                // steps (bAttacking is on or off, Punching_4 is eight still frames); the pose eases into them so the
                // arms swing up to the aim and back instead of snapping there in one frame.
                struct PedAnimState
                {
                    const void* mKey;
                    int mLastFrame;
                    int mLastReload;
                    PortPedPhysics::Spring mKick; // the gun thrown back by a shot, and back again past its place
                    float mAttack;
                    float mThrowReady = 0.0f; // the thing to throw held out before him while he aims
                    float mGuard;
                    float mPunch;
                    float mSmoke;
                    float mLook;
                    float mJump;       // the jump's pose progress (0 standing .. 0.5 the tuck's peak .. 1 landing)
                    float mJumpVault;  // how far the jump is the vault over a vehicle (0 plain jump .. 1 the vault)
                    float mJumpH;      // the jump's height over the road, eased over the game's 0.05 steps
                    float mWeaponTgt;  // the weapon class held now (0 unarmed, 1 pistol, 2 two-handed, 3 thrown, 4 paired)
                    float mWeaponPrev; // the class the pose is still blending out of
                    float mWeaponBlend; // 0 the previous class's pose .. 1 the current one
                    Uint64 mTicks;
                };
                static PedAnimState sAnimStates[kKeptStates];
                PedAnimState* pAnim = &KeptState(sAnimStates, p);
                if (!pAnim->mLastFrame)
                {
                    pAnim->mLastReload = -1;
                    pAnim->mPunch = 1.0f;
                    pAnim->mWeaponBlend = 1.0f;
                    pAnim->mTicks = SDL_GetTicks();
                }
                pAnim->mLastFrame = sFrameCounter;
                // The body's own haircut, beard and face, whether it stands or lies.
                int hair = 0, beard = 0, face = 0;
                PedHeadLook(pPerson, look, cameraPed, figure.mWoman, &hair, &beard, &face);
                PortModels3DDraw::PedClipPlay clip;
                PedPlace place;
                float sink = 0.0f;
                float bodyAngle = ToF(p->mRotation.rValue) * kAng16ToRadians;
                if (down)
                {
                    // Run over, shot, knocked off its feet or falling: the clip of the game's own frames.
                    PedClipUpdate(p, pChar, 0.0f, sWorldDt, &clip, &bodyAngle, &sink, &place);
                    // Knocked off his feet mid-jump: the jump's state starts over when he is back on them.
                    pAnim->mJump = 0.0f;
                    pAnim->mJumpVault = 0.0f;
                    pAnim->mJumpH = 0.0f;
                    // A charred corpse (Char_Anim_state::Charred_Corpse_21) is the blackened body the sprite draws
                    // burnt: the model's own colours go to soot, with just enough left to read as a body.
                    float charred[11][3];
                    if (pChar->mAnimationState == Char_Anim_state::Charred_Corpse_21)
                    {
                        for (int i = 0; i < 11; i++)
                        {
                            for (int c = 0; c < 3; c++)
                            {
                                charred[i][c] = look.mColours[i][c] * 0.16f + 0.015f;
                            }
                        }
                    }
                    // Held by the current (Electrocuted_17) the body shakes, on the clock the stride leaves free.
                    const bool shocked = pChar->mAnimationState == Char_Anim_state::Electrocuted_17;
                    PortModels3DDraw::AddPed(
                        model, ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p) - sink, look.mScale, bodyAngle,
                        pChar->mAnimationState == Char_Anim_state::Charred_Corpse_21 ? charred : look.mColours,
                        shocked ? fmodf(PortFrameLoop::DrawnWorldSeconds(), 600.0f) : 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                        0.0f, hair, beard, face, -1.0f, 0.0f, look.mOutfit);
                    PortModels3DDraw::SetLastPedClip(clip, true, shocked ? 1.0f : 0.0f);
                    PortModels3DDraw::SetLastPhysique(figure.mPhysique);
                    // He goes down by his own weight, unless he is held by the current, drowns or drops through the air.
                    // RAGDOLL off or REG2_3D_NORAGDOLL=1: the clip alone.
                    PortPedPhysics::Body& physics = KeptState(sPedBodies, p);
                    physics.mLastFrame = sFrameCounter;
                    physics.mLiving = PortPedPhysics::Living();
                    static const bool sNoDoll = getenv("REG2_3D_NORAGDOLL") != nullptr;
                    const bool falls = !sNoDoll && PortSettings::Ragdoll() && !shocked && sink <= 0.0f &&
                                       (clip.mClip == PedClips::kFallFront || clip.mClip == PedClips::kFallBehind || clip.mClip == PedClips::kLie);
                    const float gather = PedGathers(pChar);
                    PortPedPhysics::Motion struck; // PLAN-VR: he falls the way the hand struck him
                    PortVRPlay::PoseOf(pPed, &struck);
                    PortModels3DDraw::SetLastBody(&physics, struck, sWorldDt, sFrameCounter, falls && gather <= 0.0f, PedFloorAt);
                    PortModels3DDraw::SetLastGather(falls ? gather : 0.0f);
                    // A body off its feet lies on the ground it fell on. On a ramp it used to lie level: the end that
                    // pointed up the slope went into the road and the other hung in the air. It takes the ramp's own
                    // plane now, read under the head and the feet and both sides as a car's is (CarSlopeTilt), about
                    // the point the game keeps on the ramp's height field. A body still falling through the air
                    // (Falling_24 and the like have no ground under them yet) reads no slope and stays level.
                    {
                        float bodyPitch = 0.0f, bodyRoll = 0.0f;
                        CarSlopeTilt(p, ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p), bodyAngle, 0.2f * look.mScale,
                                     0.08f * look.mScale, &bodyPitch, &bodyRoll);
                        PortModels3DDraw::AddCarTilt(bodyPitch, bodyRoll);
                    }
                    // Turn 556: the player's own body does not dissolve (a warp of the player keeps him solid);
                    // every other body and car follows the spawn/despawn fade.
                    if (!(gGame_0x40->mDrawPlayer && pPed == gGame_0x40->mDrawPlayer->GetCameraModePed()))
                    {
                        PortModels3DDraw::SetLastFadeKey(p);
                    }
                    else if (EyeViewNow())
                    {
                        // Turn 1031: first person, knocked off his feet: the body falls away in front of the eye, which stays
                        // where it stood; the player looked at the back of his own head, or into it. The shadow stays.
                        PortModels3DDraw::SetLastEyeHidden();
                    }
                }
                else
                {
                    float phase = 0.0f, swing = 0.0f, run = 0.0f, speed = 0.0f;
                    PedGait(p, ToF(p->mXy.x), ToF(p->mXy.y), sWorldDt, &phase, &swing, &run, &speed,
                            pChar->mAnimationState);
                    // The stride comes from the distance the body covered and its length from the speed, so the cadence
                    // follows how fast he is actually going: a slow step takes longer than a fast one, and a body
                    // speeding up passes through the longer strides (and the bending arms and the lean) instead of
                    // cutting from the game's walk frames to its run frames at a threshold. A body standing in the
                    // walking state (against a wall, turning on the spot) therefore stays standing, which is right.
                    if (FRAME_ENV("REG2_3D_GAITDBG"))
                    {
                        static int sStill, sMoving;
                        if (swing > 0.1f)
                        {
                            sMoving++;
                        }
                        else
                        {
                            sStill++;
                        }
                        if (((sMoving + sStill) % 40) == 0)
                        {
                            LogLine("[gait] drawn %d moving, %d standing; last at %.2f %.2f phase %.2f swing %.2f run "
                                    "%.2f speed %.2f cells/s dt %.3f\n",
                                    sMoving, sStill, ToF(p->mXy.x), ToF(p->mXy.y), phase, swing, run, speed, sWorldDt);
                            sMoving = sStill = 0;
                        }
                    }
                    // The player's own body: the same size as everyone else's (kPlayerScale is 1.0). It is never
                    // hidden: when the walls squeeze the boom the camera lifts over the shoulder instead (see
                    // BuildCamera), so the model stays in view as long as it is drawn by the game at all.
                    const bool isPlayer = gGame_0x40->mDrawPlayer &&
                                          pPed == gGame_0x40->mDrawPlayer->GetCameraModePed();
                    if (isPlayer && getenv("REG2_3D_TESTSMOKE") && pChar->mCharState != Char_B4_state::Smoking_35)
                    {
                        // Test switch: the player lights up again and again, so the idle smoking animation and its
                        // cigarette smoke can be looked at without waiting for the game's own random roll.
                        pChar->mCharState = Char_B4_state::Smoking_35;
                        pChar->mAnimationFrame = 0;
                    }
                    // A jump (Char::DoJump sets Char_B4_state::Jumping_15 and plays five frames of Jumping_5): the
                    // body in the air gets its own pose instead of the walk, and the game's own bonus jump over a
                    // vehicle — the one mJumpOverTimer opens when a pedestrian runs into a car — sweeps the legs to
                    // one side and puts a hand on the bonnet.
                    // The game's jump (Char::DoJump sets Jumping_15 and plays the frames of Jumping_5) and the vault
                    // over a vehicle get their pose targets here and ease towards them in real time below: the
                    // game's frames step (every FrameDelay ticks, and the vault pins one of them for the whole
                    // crossing), so the pose runs on between them instead of ticking frame by frame.
                    const bool jumping = pChar->GetCharState() == Char_B4_state::Jumping_15 ||
                                         pChar->mAnimationState == Char_Anim_state::Jumping_5;
                    // A jump in progress eases to its frame's progress; when the game leaves the jump the pulse is
                    // carried on to its end (t 1, the pose mixed out) so the body lands on the walk and not back
                    // through the tuck; a body that was never in the air stays at 0.
                    float jumpTarget = pAnim->mJump < 0.5f ? 0.0f : 1.0f;
                    float vaultTarget = 0.0f;
                    float climbTarget = 0.0f;
                    float vaultAcross = -1.0f;
                    if (jumping)
                    {
                        const int frame = static_cast<int>(pChar->mAnimationFrame);
                        // The game's jump plays frames 0..8 (rising 1-4, the hang at 5, landing at 8): the pose
                        // runs over the whole cycle and is back to the walk on the landing frame.
                        jumpTarget = (static_cast<float>(frame) + 1.0f) / 9.0f;
                        jumpTarget = jumpTarget < 0.08f ? 0.08f : (jumpTarget > 1.0f ? 1.0f : jumpTarget);
                        // The jump's height, from the game's own arithmetic (Source/char.cpp Jumping_5: +0.05 a
                        // frame to +0.25 at the hang, then the landing frames halve the fall): in the recompiled
                        // game those values stay in gCharB4_Saved_Zpos and never reach the sprite's mZpos
                        // (ManageZCoordAndSlopes reads the sprite's own z; the 2D view shows a jump by scaling the
                        // sprite up), so the 3D body is lifted by the same steps here, eased below.
                        climbTarget = frame <= 5 ? 0.05f * static_cast<float>(frame < 5 ? frame + 1 : 5)
                                                 : (frame == 6 ? 0.125f : (frame == 7 ? 0.0625f : 0.0f));
                        // The vault is the same Jumping_5 state while the body is over a vehicle: the game stops the
                        // jump's arc at its hang frame, keeps the body on the top layer over the car and flags the
                        // collision as a car one. (mJumpOverTimer is not used here: it also opens an ordinary jump
                        // when a run is blocked by a wall or a crate.)
                        const bool overCar = pChar->mCollidedEntityType == 1 || pChar->mForceTopLayer;
                        vaultTarget = overCar ? 1.0f : 0.0f;
                        // The game's 0.25 is the height of a car's bonnet, and it is what the body needs over one. A
                        // jump on the open road went as high, more than half the body's own height, and read as a
                        // bounce off a trampoline: it is a hop of kPlainJump of that now, and the whole lift is kept
                        // for a body that is over a car or has one within a stride ahead.
                        if (!overCar && !CarWithinStride(ToF(p->mXy.x), ToF(p->mXy.y),
                                                         ToF(pChar->mRotation.rValue) * kAng16ToRadians))
                        {
                            climbTarget *= kPlainJump;
                        }
                        if (overCar && frame == 5)
                        {
                            // The frame is pinned at 5 for as long as the body is over the car, so a pose read from
                            // it alone would stand frozen while the body crossed the roof. The crossing is read
                            // from the car's footprint: 0 at its near edge, 1 at its far edge along the way the
                            // body faces. The tuck holds through the middle of the car and opens towards the
                            // landing as the body clears it (frame 6 is t 0.778).
                            const Car* pCar = VaultCar(ToF(p->mXy.x), ToF(p->mXy.y));
                            float carW = 0.0f, carL = 0.0f;
                            if (pCar && pCar->mCarSprite)
                            {
                                ReadCarPlan(pCar, &carW, &carL);
                            }
                            if (pCar && pCar->mCarSprite && carW > 0.0f && carL > 0.0f)
                            {
                                const float bodyAng = ToF(pChar->mRotation.rValue) * kAng16ToRadians;
                                const float dx = sinf(bodyAng), dy = cosf(bodyAng);
                                const float carAng = ToF(pCar->mCarSprite->mRotation.rValue) * kAng16ToRadians;
                                const float cfx = sinf(carAng), cfy = cosf(carAng);
                                const float crx = cosf(carAng), cry = -sinf(carAng);
                                const float extent = fabsf(dx * cfx + dy * cfy) * carL * 0.5f +
                                                     fabsf(dx * crx + dy * cry) * carW * 0.5f;
                                if (extent > 0.05f)
                                {
                                    const float along =
                                        (ToF(p->mXy.x) - ToF(pCar->mCarSprite->mXy.x)) * dx +
                                        (ToF(p->mXy.y) - ToF(pCar->mCarSprite->mXy.y)) * dy;
                                    vaultAcross = Clamp01(0.5f + 0.5f * along / extent);
                                }
                            }
                            if (vaultAcross < 0.0f)
                            {
                                // No car to measure (the body has just cleared it): the end of the crossing.
                                vaultAcross = 1.0f;
                            }
                            const float s = Clamp01((vaultAcross - 0.55f) / 0.45f);
                            jumpTarget = 0.60f + 0.18f * (s * s * (3.0f - 2.0f * s));
                        }
                    }
                    // The clock a standing body breathes and shifts its weight on: the wall time (wrapped so the
                    // float keeps its resolution), offset per body so a queue at a bus stop is not breathing in
                    // unison. `now` is the same reading the recoil below decays on.
                    const Uint64 now = SDL_GetTicks();
                    const float idle = static_cast<float>(now % 600000) * 0.001f +
                                       static_cast<float>(reinterpret_cast<uintptr_t>(p) % 997) * 0.001f;
                    // The frame time this body is animated over (a body that was just added has none yet).
                    float animDt = now > pAnim->mTicks ? static_cast<float>(now - pAnim->mTicks) / 1000.0f : 0.0f;
                    pAnim->mTicks = now;
                    if (animDt > 0.2f)
                    {
                        animDt = 0.2f;
                    }
                    else if (isPlayer && EyeViewNow())
                    {
                        animDt = sWalkDt; // whole milliseconds are uneven steps at arm's length
                    }
                    // The jump's pose eases after its frames the way the smoke and the punch do, and sinks back to
                    // the walk when the game leaves the jump (the landing frame), so the body does not cut from the
                    // tuck to a stride in one picture. The vault weight eases too: the jump's plain numbers hand
                    // over to the vault's as the collision with the car begins and back again at the end.
                    pAnim->mJump += (jumpTarget - pAnim->mJump) * Clamp01(animDt * 18.0f);
                    if (!jumping && (pAnim->mJump < 0.004f || pAnim->mJump > 0.996f))
                    {
                        pAnim->mJump = 0.0f;
                    }
                    const float jump = pAnim->mJump;
                    pAnim->mJumpVault += (vaultTarget - pAnim->mJumpVault) * Clamp01(animDt * 14.0f);
                    const float vault = pAnim->mJumpVault < 0.004f ? 0.0f : pAnim->mJumpVault;
                    // The jump's height eases over the game's steps the same way, so the hop is one rise and one
                    // fall; after the landing frame the height sinks the rest of the way to the road.
                    pAnim->mJumpH += (climbTarget - pAnim->mJumpH) * Clamp01(animDt * 22.0f);
                    if (climbTarget <= 0.0f && pAnim->mJumpH < 0.001f)
                    {
                        pAnim->mJumpH = 0.0f;
                    }
                    const float zNow = SpriteZ(p);
                    const float jumpZ = zNow + pAnim->mJumpH;
                    if (isPlayer)
                    {
                        sOwnJump = pAnim->mJumpH;
                    }
                    if (isPlayer && getenv("REG2_3D_JUMPDBG") &&
                        (jumping || jump > 0.0f || vault > 0.0f))
                    {
                        LogLine("[jumpdbg] f %d state %d anim %d frame %d | at %.2f %.2f t %.3f (target %.3f) "
                                "vault %.2f across %.2f | lift %.3f (target %.3f) z %.3f -> %.3f | top %d col %d\n",
                                sFrameCounter, static_cast<int>(pChar->GetCharState()),
                                static_cast<int>(pChar->mAnimationState), static_cast<int>(pChar->mAnimationFrame),
                                ToF(p->mXy.x), ToF(p->mXy.y), jump, jumpTarget, vault, vaultAcross, pAnim->mJumpH,
                                climbTarget, zNow, jumpZ, pChar->mForceTopLayer ? 1 : 0,
                                static_cast<int>(pChar->mCollidedEntityType));
                    }
                    if (FRAME_ENV("REG2_3D_PEDSYNC"))
                    {
                        // The 3D body stands where the game's own sprite stands and faces where it faces: the numbers
                        // logged here are the ones the sprite itself carries, the same the top-down view draws with.
                        LogLine("[pedsync] sprite %p at %.2f %.2f z %.2f, facing %.1f deg (%.2f %.2f) = the sprite's "
                                "own; 3D body scale %.2f gait phase %.2f swing %.2f jump %.2f vault %.2f weapon %.0f "
                                "(from %.0f, %.2f)\n",
                                (const void*)p, ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p),
                                ToF(p->mRotation.rValue) * kAng16ToRadians * 57.2958f,
                                sinf(ToF(p->mRotation.rValue) * kAng16ToRadians),
                                cosf(ToF(p->mRotation.rValue) * kAng16ToRadians),
                                look.mScale * (isPlayer ? kPlayerScale : 1.0f), phase, swing, jump, vault,
                                pAnim->mWeaponTgt, pAnim->mWeaponPrev, pAnim->mWeaponBlend);
                    }
                    // A gun in his hand: the arms carry it in front instead of swinging with the steps, and the
                    // attack flag raises it to the aim. The weapon is the game's own (`mSelectedWeapon`); a
                    // two-handed one — smg, silenced smg, shotgun, rocket launcher, flamethrower — brings the
                    // other hand across too; molotov and grenade are thrown (3); the paired pistols (4) put a
                    // pistol in each hand, so both arms take the one-handed gun's pose (the left mirrored).
                    float weapon = 0.0f;
                    float attack = 0.0f;
                    float recoil = 0.0f;
                    int weaponModel = -1;
                    if (pPed->mSelectedWeapon)
                    {
                        const int gameType = pPed->mSelectedWeapon->GetWeaponType();
                        const int type = HeldShape(gameType, look.mOutfit);
                        if (type != gameType)
                        {
                            KeptState(sTwoGuns, p).mLastFrame = sFrameCounter;
                        }
                        const bool throwable = type == weapon_type::molotov || type == weapon_type::grenade;
                        const bool paired = type == weapon_type::dual_pistol;
                        const bool twoHanded = type == weapon_type::smg || type == weapon_type::silence_smg ||
                                               type == weapon_type::shotgun || type == weapon_type::rocket ||
                                               type == weapon_type::flamethrower;
                        // The shape in the hand is the weapon's own: weapons/wpn_<type>.glb, one model per
                        // weapon_type 0..10 (tools/models/blender/build_weapon.py) drawn from the game's own weapon
                        // icons — so the SMG is a machine pistol, the shotgun has its pump and stock, the rocket
                        // launcher is a tube with a scope and so on. A type with no hand shape at all (the car
                        // weapons 15..18, the tank's and the fire truck's guns, which are fired from a vehicle)
                        // stays empty-handed and the arms keep their free pose: before, every one of them fell
                        // through to wpn_0 and a driver-less ped swung a pistol he did not hold.
                        const bool handWeapon = type >= 0 && type <= weapon_type::dual_pistol;
                        weapon = handWeapon ? (throwable ? 3.0f : (paired ? 4.0f : (twoHanded ? 2.0f : 1.0f))) : 0.0f;
                        weaponModel = handWeapon ? type : -1;
                        const bool firing = pPed->mBf21C.bAttacking;
                        attack = firing ? 1.0f : 0.0f;
                        // Turn 790: the 3D view's aiming mode (turn 779, TppAiming) raises the gun to the aim with the
                        // trigger off, and letting the AIM control go drops it back to the rest hold. The player
                        // holds a weapon without a target far more often than he fires, and the body kept the
                        // carried pose over the crosshair while the reticle showed and the aim camera leaned over
                        // his shoulder. `rest` is what he does with it when he is not aiming (models3d_draw.cpp
                        // JointPose: the gun lowered by his thigh). A thrown weapon is not raised here: AIM over a
                        // molotov or a grenade is not a wind-up (that is the throw charge, below).
                        if (isPlayer && handWeapon && !throwable && TppAiming() && !firing)
                        {
                            attack = 1.0f;
                        }
                        if (throwable && pPed->mPlayer && pPed->mPlayer->GetThrowCharge() > 0)
                        {
                            // The throw is being wound up: the arm goes back before the Punching_4 frames release it.
                            attack = 1.0f;
                        }
                        // The kick of a shot: the game's weapons count their reload down and jump back up the
                        // tick one fires, so an upward jump in mReloadTimer is a shot (the flamethrower and the
                        // shocker have no timer — they kick while the trigger is held). Purely visual, per body.
                        constexpr float kKickHertz = 4.6f;
                        pAnim->mKick.Run(0.0f, kKickHertz, 0.55f, animDt);
                        const int reload = pPed->mSelectedWeapon->mReloadTimer;
                        if (!throwable && reload > pAnim->mLastReload && pAnim->mLastReload >= 0)
                        {
                            const bool rapid = gameType == weapon_type::smg || gameType == weapon_type::silence_smg ||
                                               gameType == weapon_type::flamethrower;
                            // The kick is the weapon's own: a machine pistol barely jumps, a shotgun or a rocket
                            // launcher shoves the chest back and lifts the muzzle well past the pistols'. The
                            // pose code reads the recoil as a 0..1.4 kick (models3d_draw.cpp recoilClamped).
                            const float kick = type == weapon_type::shotgun      ? 1.30f
                                               : type == weapon_type::rocket     ? 1.50f
                                                                                 : 1.0f;
                            // The speed that takes the spring as far as the kick asks, in a twentieth of a second.
                            pAnim->mKick.mSpeed = (rapid ? 0.45f : 1.0f) * kick * 1.87f * 6.2831853f * kKickHertz;
                            // Turn 1068: a shot from the rest hold finds the gun up: its muzzle is where the shot is
                            // drawn from, and it hung at the thigh for the tenth of a second the arms take.
                            pAnim->mAttack = 1.0f;
                        }
                        else if (!throwable && firing && (type == weapon_type::flamethrower || type == weapon_type::shocker))
                        {
                            // A continuous stream: a small steady shake rather than one kick per shot.
                            const float phase = static_cast<float>(now) * 0.035f;
                            pAnim->mKick.mAt = 0.38f + 0.14f * sinf(phase);
                            pAnim->mKick.mSpeed = 0.0f;
                        }
                        pAnim->mLastReload = reload;
                        recoil = pAnim->mKick.mAt;
                    }
                    // A thrown weapon's throw is the game's own Punching_4 state, frames 0..7 (the fists play the clip).
                    float punch = -1.0f;
                    if (pChar->mAnimationState == Char_Anim_state::Punching_4 && weapon == 3.0f)
                    {
                        punch = (static_cast<float>(pChar->mAnimationFrame) + 0.5f) / 8.0f;
                        punch = punch > 1.0f ? 1.0f : punch;
                        // Thrown: the arm is not held back again as the throw's follow-through fades.
                        attack = punch > 0.4f ? 0.0f : attack;
                    }
                    // The pose eases into the aim and into the fight instead of taking the game's steps as they
                    // come: the aim flag is on or off, the guard goes up as the first punch frame starts and settles
                    // after the last one, and the punch itself is carried between the eight still frames. The
                    // weights are per second: the aim rises in about a tenth of a second, the guard a little
                    // slower, and the punch follows the frames closely (the frames step every 0.1 s).
                    const bool fighting = punch >= 0.0f;
                    const float aimRate = attack > pAnim->mAttack ? 14.0f : 8.0f;
                    const float guardRate = fighting ? 13.0f : 7.0f;
                    pAnim->mAttack += (attack - pAnim->mAttack) * Clamp01(animDt * aimRate);
                    pAnim->mGuard += ((fighting ? 1.0f : 0.0f) - pAnim->mGuard) * Clamp01(animDt * guardRate);
                    if (fighting && pAnim->mPunch > punch + 0.5f)
                    {
                        pAnim->mPunch = punch; // a new throw starts at its beginning, not back from the end of the last one
                    }
                    pAnim->mPunch += ((fighting ? punch : 1.0f) - pAnim->mPunch) * Clamp01(animDt * 16.0f);
                    const float aimEase = pAnim->mAttack;
                    const float guardEase = pAnim->mGuard;
                    const float punchEase = pAnim->mPunch;
                    // A weapon drawn, put away or swapped (the game's mSelectedWeapon and its type change in one
                    // tick): the pose blends from the class the body carried to the new hold over about a tenth of
                    // a second, so the arms do not snap from the free swing to the gun hold in one frame.
                    const bool shoots = pChar->mpPed && pChar->mpPed->mBf21C.bAttacking;
                    if (weapon != pAnim->mWeaponTgt)
                    {
                        pAnim->mWeaponPrev = pAnim->mWeaponTgt;
                        pAnim->mWeaponTgt = weapon;
                        pAnim->mWeaponBlend = 0.0f;
                    }
                    if (pAnim->mWeaponBlend < 1.0f)
                    {
                        // Before his own eyes the hands take three times as long, but a shot does not wait for them.
                        const bool calm = isPlayer && EyeViewNow() && !PortVR::Running() && !shoots;
                        pAnim->mWeaponBlend += animDt * (calm ? 3.2f : 9.0f);
                        if (pAnim->mWeaponBlend > 1.0f)
                        {
                            pAnim->mWeaponBlend = 1.0f;
                        }
                    }
                    const float weaponPrev = pAnim->mWeaponPrev;
                    const float weaponBlend = isPlayer && EyeViewNow() ? pAnim->mWeaponBlend * pAnim->mWeaponBlend * (3.0f - 2.0f * pAnim->mWeaponBlend)
                                                                       : pAnim->mWeaponBlend;
                    // Turn 790: the rest hold of the carried weapon — the player's, who has the AIM control to raise
                    // it from (a pedestrian's game AI only knows attacking or not, and the old carry is what a
                    // pedestrian with a gun should walk in). The pose lowers the gun and relaxes the arm in step with
                    // the aim: aimEase 1 is the aim stance, 0 the rest hold.
                    // Turn 1194: what is thrown hangs at his side too, and comes up while he aims.
                    pAnim->mThrowReady += ((isPlayer && weapon == 3.0f && TppAiming() ? 1.0f : 0.0f) - pAnim->mThrowReady) * Clamp01(animDt * 9.0f);
                    const float restHold = isPlayer && weapon > 0.0f ? 1.0f - pAnim->mThrowReady : 0.0f;
                    // Turn 800: a pedestrian glances after the player as he passes — when the player stands within a
                    // few cells and in front of the body (a world bearing within 1.05 rad of the body's own facing),
                    // the head turns towards him: a share over the two neck joints and the head itself (JointPose
                    // 0.20 / 0.30 / 0.50 of it), easing in and out over about a sixth of a second. Heavier weapons and
                    // the fight pose are left alone, and a body on its feet only (a down one is handled above).
                    float lookTarget = 0.0f;
                    if (!isPlayer && !down)
                    {
                        Ped* pLookPed = gGame_0x40 && gGame_0x40->mDrawPlayer
                                            ? gGame_0x40->mDrawPlayer->GetCameraModePed()
                                            : nullptr;
                        Sprite* pLookSprite = pLookPed ? pLookPed->GetSprite() : nullptr;
                        if (pLookSprite && pLookSprite != p)
                        {
                            const float lx = ToF(pLookSprite->mXy.x) - ToF(p->mXy.x);
                            const float ly = ToF(pLookSprite->mXy.y) - ToF(p->mXy.y);
                            const float d2 = lx * lx + ly * ly;
                            if (d2 > 0.02f && d2 < 16.0f && punch < 0.0f && jump <= 0.0f)
                            {
                                const float facing = ToF(p->mRotation.rValue) * kAng16ToRadians;
                                // The world yaw of the direction to the player (the renderer's own convention: a body
                                // facing `a` looks along (sin a, cos a)) less the body's facing.
                                float rel = atan2f(lx, ly) - facing;
                                while (rel > 3.14159265f)
                                {
                                    rel -= 6.28318531f;
                                }
                                while (rel < -3.14159265f)
                                {
                                    rel += 6.28318531f;
                                }
                                if (PortVRPlay::Regards(pPed)) // PLAN-VR: something is between the two
                                {
                                    lookTarget = rel > 1.15f ? 1.15f : (rel < -1.15f ? -1.15f : rel);
                                }
                                else if (fabsf(rel) < 1.05f)
                                {
                                    // Across the shoulder at arm's length, fading to a glance at the edge of the range.
                                    const float nearK = 1.0f - 0.55f * sqrtf(d2) * 0.25f;
                                    lookTarget = rel * nearK;
                                }
                            }
                        }
                    }
                    pAnim->mLook += (lookTarget - pAnim->mLook) * Clamp01(animDt * 6.5f);
                    const float lookYaw = pAnim->mLook > -0.004f && pAnim->mLook < 0.004f ? 0.0f : pAnim->mLook;
                    // A cigarette in his hand: Char_B4_state::Smoking_35 plays the game's own eight frames of the
                    // stand-sit-smoke idle, and the hand comes up to the mouth over the first of them, stays for the
                    // drag (frame 5 is where the game lets the smoke out) and drops again. The frames hand the arm
                    // a triangle 0..1..0; the pose eases along it (a tenth of a second either way) so the hand
                    // comes up to the lips and down again instead of stepping through eight stills.
                    float smokeTarget = 0.0f;
                    if (pChar->mCharState == Char_B4_state::Smoking_35)
                    {
                        const int f = static_cast<int>(pChar->mAnimationFrame);
                        // 57..64: the hand starts up on the second frame, is at the lips on 60..62 and halfway down on 63.
                        static const float kSmokeFrame[8] = {0.0f, 0.25f, 0.55f, 1.0f, 1.0f, 1.0f, 0.25f, 0.0f};
                        smokeTarget = kSmokeFrame[f < 0 ? 0 : (f > 7 ? 7 : f)];
                    }
                    pAnim->mSmoke += (smokeTarget - pAnim->mSmoke) * Clamp01(animDt * 10.0f);
                    const float smoke = pAnim->mSmoke;
                    // The car doors, the jump and the fists are the game's own frames.
                    PedClipUpdate(p, pChar, swing, sWorldDt, &clip, &bodyAngle, &sink, &place);
                    float fpX = 0.0f, fpY = 0.0f, fpZ = 0.0f;
                    if (isPlayer && EyeViewNow())
                    {
                        ReadFpTuning();
                        // A long gun (weapon class 2) is held across the chest, the left arm in front of the face:
                        // the body stands back and to the left of the eye, so the gun comes in from the lower right
                        // and the arm stays under the picture.
                        // {back, up, right} in cells, set from screenshots of the SMG and the shotgun.
                        static float sLong[3] = {-0.05f, -0.045f, -0.02f};
                        static bool sLongRead = false;
                        if (!sLongRead)
                        {
                            sLongRead = true;
                            if (const char* pLong = getenv("REG2_3D_FPLONG"))
                            {
                                sscanf(pLong, "%f,%f,%f", &sLong[0], &sLong[1], &sLong[2]);
                            }
                        }
                        static float sLongEase = 0.0f;
                        const float longGun = weapon > 1.5f && weapon < 2.5f ? 1.0f : 0.0f;
                        sLongEase += (longGun - sLongEase) * Clamp01(animDt * 8.0f);
                        // Something to throw in the hand, and the fists up: their own places against the eye
                        // (PortModels3DDraw::FpTune 3..5 and 6..8).
                        static float sThrowEase = 0.0f, sFistEase = 0.0f;
                        const float throwing = weapon > 2.5f && weapon < 3.5f ? 1.0f : 0.0f;
                        sThrowEase += (throwing - sThrowEase) * Clamp01(animDt * 8.0f);
                        // The fists are the game's own frames played as a clip (PedClipUpdate above).
                        const float fists = weapon < 0.5f && clip.mClip == PedClips::kPunch ? Clamp01(clip.mWeight) : 0.0f;
                        sFistEase += (fists - sFistEase) * Clamp01(animDt * (fists > sFistEase ? 16.0f : 6.0f));
                        // A gun in the hands (not something to throw): the aim leans the chest forward under the eye.
                        static float sGunEaseNow = 0.0f;
                        const float gun = weapon > 0.5f && !(weapon > 2.5f && weapon < 3.5f) ? 1.0f : 0.0f;
                        sGunEaseNow += (gun - sGunEaseNow) * Clamp01(animDt * 8.0f);
                        sFpHandsFull += ((weapon > 0.5f ? 1.0f : 0.0f) - sFpHandsFull) * Clamp01(animDt * 8.0f);
                        // Looking down, the eyes are ahead of the chest (the head nods forward on the neck): the body
                        // stands back from the eye by FpTune(12) cells, so the chest, the legs and the feet are what
                        // he sees instead of the inside of his own collar.
                        const float nod = Clamp01((-BodyPitch() - 0.45f) / 0.55f);
                        const float back = sFpBodyBack + sLong[0] * sLongEase + PortModels3DDraw::FpTune(3) * sThrowEase +
                                           PortModels3DDraw::FpTune(6) * sFistEase +
                                           (PortModels3DDraw::FpTune(12) + PortModels3DDraw::FpTune(13) * sGunEaseNow) * nod * nod *
                                               (3.0f - 2.0f * nod);
                        const float side = sLong[2] * sLongEase + PortModels3DDraw::FpTune(5) * sThrowEase +
                                           PortModels3DDraw::FpTune(8) * sFistEase;
                        fpX = -sinf(sViewYaw) * back - cosf(sViewYaw) * side;
                        fpY = -cosf(sViewYaw) * back + sinf(sViewYaw) * side;
                        // Raised while he looks ahead, so the hands and the weapon are in the picture's lower part;
                        // back on his feet as he looks down, where the eye would otherwise stand in his chest.
                        const float ahead = Clamp01((BodyPitch() + 0.70f) / 0.45f);
                        // Only with a weapon in the hand, or a fist in the air: the raised chest of an unarmed
                        // player stood in front of the eye.
                        static float sArmedEase = 0.0f;
                        const float armed = weapon > 0.5f || guardEase > 0.05f ? 1.0f : 0.0f;
                        sArmedEase += (armed - sArmedEase) * Clamp01(animDt * 8.0f);
                        // Not with something to throw: nothing is held out ahead, and the shoulders came up into the
                        // picture's lower corners.
                        const float sGunEase = sGunEaseNow;
                        sFpTiltUp = sGunEase;
                        sFpTilt = EyePitch() > 0.0f ? sGunEase * EyePitch() : sFpHandsFull * EyePitch();
                        fpZ = (sFpBodyUp * sArmedEase + sLong[1] * sLongEase + PortModels3DDraw::FpTune(4) * sThrowEase +
                               PortModels3DDraw::FpTune(7) * sFistEase) *
                              ahead * ahead * (3.0f - 2.0f * ahead);
                        // Just arrived in the head (StartEyeDive): the arms and the weapon come up from below.
                        fpZ -= 0.12f * (1.0f - sEyeArrive) * (1.0f - sEyeArrive);
                        // Turn 1158: another gun comes up from under the picture instead of standing there at once.
                        static int sDrawnGun = -1;
                        static float sDrawn = 1.0f;
                        if (weaponModel != sDrawnGun)
                        {
                            sDrawnGun = weaponModel;
                            sDrawn = weapon > 0.5f && !shoots ? 0.0f : 1.0f;
                        }
                        sFpGait = {phase, swing, run, weapon > 1.5f && weapon < 2.5f ? 1.0f : 0.0f, shoots || sSights > 0.0f};
                        sDrawn = Clamp01(sDrawn + animDt / (shoots ? 0.06f : 0.40f));
                        fpZ -= 0.10f * (1.0f - sDrawn) * (1.0f - sDrawn) * (1.0f - sDrawn);
                        if (PortVR::Running())
                        {
                            // PLAN-VR: he stands on his feet under the head (PortVRPlay::PlaceHands): no moving him about
                            // to fit a flat picture.
                            fpX = fpY = fpZ = sFpTilt = 0.0f;
                        }
                        // The eye keeps the head's place before that shift: the body rises against the eye.
                        sFpBodyAt[0] = sFpBodyAt[1] = 0.0f;
                        // On his way into a car the eyes go by the body itself (EyePlace).
                        sFpBodyAt[2] = OwnBoardingNow() ? 0.0f : jumpZ - (sFocus[2] - sFocusLift - kFocusHeight);
                    }
                    else if (isPlayer)
                    {
                        sEyeHeadReady = false;
                    }
                    // First person: no cigarette and no idle gesture — the hand they bring up to the face is the
                    // whole picture from inside the head.
                    const bool eyeBody = isPlayer && EyeViewNow();
                    // What his weight does to the pose: the lean of a start and a stop, the turn of the shoulders after the
                    // hips, bent knees at a landing, small steps on the spot (ped_physics.hpp). BODY PHYSICS off or
                    // REG2_3D_NOPEDPHYSICS=1: none.
                    PortPedPhysics::Body& physics = KeptState(sPedBodies, p);
                    physics.mLastFrame = sFrameCounter;
                    PortPedPhysics::Motion motion;
                    static const bool sNoPhysics = getenv("REG2_3D_NOPEDPHYSICS") != nullptr;
                    if (sNoPhysics || !PortSettings::BodyPhysics())
                    {
                        physics.mLiving = PortPedPhysics::Living();
                    }
                    else
                    {
                        PortPedPhysics::Step step;
                        step.mX = ToF(p->mXy.x);
                        step.mY = ToF(p->mXy.y);
                        step.mZ = jumpZ;
                        step.mAngle = ToF(p->mRotation.rValue) * kAng16ToRadians;
                        step.mDt = sWorldDt;
                        step.mAim = weapon > 0.5f && !(weapon > 2.5f && weapon < 3.5f) ? aimEase : 0.0f;
                        step.mEyes = eyeBody;
                        step.mAir = jumping;
                        PortPedPhysics::Move(physics.mLiving, step, &motion);
                        if (motion.mTurnStep > swing)
                        {
                            swing = motion.mTurnStep;
                            phase = motion.mTurnPhase;
                        }
                        if (eyeBody && PortVR::Running())
                        {
                            motion = PortPedPhysics::Motion(); // the headset is his head: nothing leans but he
                        }
                    }
                    if (!isPlayer)
                    {
                        PortVRPlay::PoseOf(pPed, &motion);
                    }
                    if (isPlayer)
                    {
                        sOwnGun = weaponModel;
                    }
                    const float feetScale = look.mScale * (isPlayer ? kPlayerScale : 1.0f);
                    PortModels3DDraw::AddPed(model, ToF(p->mXy.x) + fpX + place.mAt[0], ToF(p->mXy.y) + fpY + place.mAt[1], jumpZ + fpZ + place.mAt[2],
                                             feetScale + (kRiderScale - feetScale) * place.mSit, bodyAngle, look.mColours,
                                             phase, swing, jump, vault, weapon, aimEase, hair, beard, face, punchEase,
                                             recoil, look.mOutfit, eyeBody ? 0.0f : smoke, run, weaponModel, eyeBody ? 0.0f : idle, guardEase, p, restHold,
                                             lookYaw, weaponPrev, weaponBlend);
                    PortModels3DDraw::SetLastPedClip(clip);
                    PortModels3DDraw::SetLastPhysique(figure.mPhysique);
                    if (place.mSit > 0.0f)
                    {
                        PortModels3DDraw::AddCarTilt(place.mTilt[0], place.mTilt[1]);
                    }
                    PortModels3DDraw::SetLastBody(&physics, motion, sWorldDt, sFrameCounter, false, PedFloorAt);
                    if (eyeBody)
                    {
                        // Looking up and down, the arms and what they hold go with the look.
                        PortModels3DDraw::SetLastEyeTilt(sFpTilt);
                        if (!PortVR::Running() && !OwnBoardingNow())
                        {
                            const float off[3] = {fpX + place.mAt[0], fpY + place.mAt[1], fpZ + place.mAt[2]};
                            PortModels3DDraw::SetLastEyeHold(sFpHandsFull, off);
                            PortModels3DDraw::SetLastSights(weaponModel == sSightsGun ? sSights : 0.0f);
                        }
                    }
                    else if (isPlayer && !sSpriteLook)
                    {
                        // Turn 1068: behind his back the arms lift the gun at what the reticle is on.
                        static float sAimPitch = 0.0f;
                        float aimAt[3], hitZ = 0.0f, want = 0.0f;
                        if (TppShotAim(aimAt, &hitZ))
                        {
                            const float ax = aimAt[0] - ToF(p->mXy.x), ay = aimAt[1] - ToF(p->mXy.y);
                            const float away = sqrtf(ax * ax + ay * ay);
                            want = atan2f(aimAt[2] - (jumpZ + 0.29f * kPlayerScale), away > 0.4f ? away : 0.4f);
                            want = want < -0.55f ? -0.55f : (want > 0.70f ? 0.70f : want);
                        }
                        sAimPitch += (want - sAimPitch) * Clamp01(animDt * 18.0f);
                        PortModels3DDraw::SetLastAimPitch(sAimPitch);
                    }
                    if (isPlayer && EyeViewNow())
                    {
                        // First person: his own body stays in the picture (arms, weapon, legs when he looks down) and
                        // does not fade out of the eye's way; the eye stands just ahead of his face (BuildCamera).
                        PortModels3DDraw::SetEyeInside(PortModels3DDraw::InstanceCount() - 1);
                        PortModels3DDraw::SetLastNoHead();
                    }
                    if (!isPlayer)
                    {
                        PortModels3DDraw::SetLastFadeKey(p);
                    }
                    else if (!eyeBody)
                    {
                        PortModels3DDraw::SetLastEyeFade(EyeDiveBodyFade());
                    }
                }
                if (shadowModel)
                {
                    // The top-down 3D view's body: the sprite is the picture, this model only casts its shadow.
                    PortModels3DDraw::SetLastShadowOnly(true);
                }
                PortModels3DDraw::SetLastFade(modelBlend * seeThrough);
                if (modelBlend < 0.999f)
                {
                    // The model arrives at modelBlend after the sprite card has already faded out (spriteFade, 0 by
                    // now — it is only non-zero together with modelBlend through the REG2_3D_MODELBLEND override).
                    if (spriteFade > 0.001f)
                    {
                        addBillboard(spriteFade);
                    }
                }
                sInstances++;
                sSpritesHidden++;
                return true;
            }
        }
        // No model for this body: the game's own sprite stands in for it, and a body that has gone down is laid on the
        // ground with the sprite the game would have drawn, instead of a cut-out standing at its feet.
        const bool drawn = pChar && PedIsDown(pChar) && pSpriteTexture && p->mpVisualShape
                               ? (PortModels3DDraw::AddFlatSprite(
                                      pSpriteTexture, ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p),
                                      ToF(p->mpVisualShape->mWidth), ToF(p->mpVisualShape->mHeight),
                                      ToF(p->mRotation.rValue) * kAng16ToRadians),
                                  1)
                               : addBillboard();
        sSpritesHidden++;
        return drawn;
    }
    // The gang car's logo: the game attaches a small icon object to the car's roof for its whole life. In the
    // top-down view it reads as a badge on the roof; stood up as a billboard here it hovered over the car. Draw it
    // as a flat decal on the model's roof instead, at the same size and angle the top-down view gives it. So does the
    // TV van's dish, which stood unseen inside the van.
    if (Object* pGang = p->AsObject2C())
    {
        const bool dish = !sSpriteLook && pGang->mDefinition && pGang->mDefinition->mObjectIdx == objects::tv_antenna_149;
        if ((pGang->IsGangIcon() || dish) && pSpriteTexture && p->mpVisualShape)
        {
            Car* pOwner = CarryingCar(p);
            if (pOwner)
            {
                const int model = PortModels3D::FindCar(pOwner->mCarInfoIdx);
                if (model >= 0 && !sSpriteLook && pGang->IsGangIcon() && PortModels3DDraw::HasEmblem(model))
                {
                    // The model wears it on its roof (SetLastEmblem): this card would hover over it.
                    sSpritesHidden++;
                    return true;
                }
                if (model >= 0)
                {
                    float iconW = ToF(p->mpVisualShape->mWidth);
                    float iconH = ToF(p->mpVisualShape->mHeight);
                    float planWidth = 0.0f, planLength = 0.0f;
                    ReadCarPlan(pOwner, &planWidth, &planLength);
                    const float scale = CarScale(pOwner, pOwner->mCarSprite);
                    if (pGang->IsGangIcon())
                    {
                        // A gang's badge reads from across the street at the 3D view's distance: a third larger
                        // than the sprite's own cell (the decal is still capped to the roof below, turn 740).
                        iconW *= 1.32f;
                        iconH *= 1.32f;
                    }
                    // The icon's sprite cell is bigger than the roof it sits on: cap the decal to the roof's own
                    // plan so the badge stays on the car instead of sticking out past its flanks.
                    if (planWidth > 0.05f && iconW > planWidth * scale * 0.98f)
                    {
                        const float k = planWidth * scale * 0.98f / iconW;
                        iconW *= k;
                        iconH *= k;
                    }
                    if (planLength > 0.05f && iconH > planLength * scale * 0.50f)
                    {
                        const float k = planLength * scale * 0.50f / iconH;
                        iconW *= k;
                        iconH *= k;
                    }
                    float ahead = 0.0f;
                    if (!sSpriteLook && pOwner->mCarInfoIdx == car_model_enum::PICKUP)
                    {
                        // The only roof is the cab's: half as long as the badge, whose rear hung over the load bed, and
                        // ahead of the middle.
                        const float k = 0.20f * scale / iconH;
                        iconW *= k;
                        iconH *= k;
                        ahead = 0.125f * scale;
                    }
                    const float heading = ToF(pOwner->mCarSprite->mRotation.rValue) * kAng16ToRadians;
                    PortModels3DDraw::AddRoofSprite(
                        pSpriteTexture, ToF(p->mXy.x) + sinf(heading) * ahead, ToF(p->mXy.y) + cosf(heading) * ahead,
                        SpriteZ(p) + CarLift(pOwner->mCarSprite) + CarRoofHeight(model) * scale + 0.012f, iconW, iconH,
                        ToF(p->mRotation.rValue) * kAng16ToRadians);
                    sInstances++;
                    sSpritesHidden++;
                    return true;
                }
            }
        }
    }
    // A decal on the ground: a skid mark, a blood pool, a foot print. It is the one kind of sprite that must not
    // face the camera — the game draws it flat in its top-down view, and standing it up made a tyre mark into a
    // billboard hovering in the middle of the street.
    if (IsGroundDecal(p) && pSpriteTexture && p->mpVisualShape)
    {
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's BIGGER POOLS: a chosen pool's decal is 1.6 x as wide
        const float poolScale = PortGore::PoolDecalScale(p);
        // A drying pool (LONGER BLOOD) grows pale as in the game's own view; the outline is soft.
        const GroundMark mark = {pSpriteTexture, SpriteZ(p), seeThrough, true, 0.0f, 0.0f};
        AddGroundMark(mark, nullptr, ToF(p->mXy.x), ToF(p->mXy.y), ToF(p->mpVisualShape->mWidth) * poolScale,
                      ToF(p->mpVisualShape->mHeight) * poolScale, ToF(p->mRotation.rValue) * kAng16ToRadians);
        sInstances++;
        sSpritesHidden++;
        return true;
    }
    // REG2_3D_OBJDBG=1: every kind of object sprite this view is asked to stand up, once per (type, index), with the
    // size the game gives it. Which sprite a lamp post really is cannot be settled from the art dumped offline — the
    // atlases carry several runs under one name — but a lamp is one cell wide and three tall, and the sizes say it.
    {
        static const bool sObjDbg = getenv("REG2_3D_OBJDBG") != NULL;
        static unsigned int sSeen[512];
        static int sSeenCount;
        if (sObjDbg && p->mpVisualShape)
        {
            const unsigned int key = (static_cast<unsigned int>(p->mSpriteTypeEnum) << 24) |
                                     (static_cast<unsigned int>(p->mTypeSpriteIdx) << 8) |
                                     static_cast<unsigned int>(p->mPaletteType);
            bool known = false;
            for (int i = 0; i < sSeenCount; i++)
            {
                if (sSeen[i] == key)
                {
                    known = true;
                    break;
                }
            }
            if (!known && sSeenCount < 512)
            {
                sSeen[sSeenCount++] = key;
                // The object's own id is what a model would be chosen by: a bush is object 11 whichever sprite frame
                // the game happens to be showing this frame, and a sprite index alone does not say that.
                int objectIdx = -1;
                Object* pObject = p->AsObject2C();
                if (pObject && pObject->mDefinition)
                {
                    objectIdx = pObject->mDefinition->mObjectIdx;
                }
                fprintf(stderr,
                        "[objdbg] object %d type %d sprite %d palette %d remap %d: %.2f x %.2f cells at %.1f %.1f z "
                        "%.1f rot %d\n",
                        objectIdx, (int)p->mSpriteTypeEnum, (int)p->mTypeSpriteIdx, (int)p->mPaletteType,
                        (int)p->mRemap, ToF(p->mpVisualShape->mWidth), ToF(p->mpVisualShape->mHeight), ToF(p->mXy.x),
                        ToF(p->mXy.y), ToF(p->mZpos), (int)p->mRotation.rValue);
            }
        }
    }
    // Vegetation, the gang phones, the traffic lights and the other modelled static props: AddStaticObjectModels draws
    // every one of them from the game's object pool each frame (to the view's far plane, not just inside the sprite
    // grid's box), so this hook only hides the sprite here.
    if (Object* pObject = p->AsObject2C())
    {
        if (pObject->mDefinition)
        {
            const int objectIdx = pObject->mDefinition->mObjectIdx;
            const float craneLift = CranePartLift(objectIdx);
            if (craneLift >= 0.0f)
            {
                // A crane part: its sprite is only the top-down picture of the part, drawn by AddCraneArt from the crane
                // pool. Not drawn here (nor seen by this hook at all beyond the drawing range, which is what made the
                // crane appear piece by piece and only up close).
                sSpritesHidden++;
                return true;
            }
            if (StaticPropModel(objectIdx, nullptr) >= 0)
            {
                // The view change's stagger: the prop's sprite card fades out first, its model then comes in from
                // the pool (AddStaticObjectModels) once modelBlend leaves 0.
                if (spriteFade > 0.001f)
                {
                    addBillboard(spriteFade);
                }
                sSpritesHidden++;
                return true;
            }
        }
    }
    // Objects, pick-ups and decoration: lamps, street lights, bins. No models exist for them, so the sprite itself is
    // what the 3D view shows, standing upright where the game would have drawn it.
    const bool drawn = addBillboard();
    sSpritesHidden++;
    return drawn;
}

void AddTopDownQuad(const STexture* pTexture, const Vert* pVerts, int layer)
{
    // In the 3D view only what lies on the ground: the cars and bodies are models there.
    const bool onSprite = layer < 0;
    if ((onSprite && !sSpriteLook) || !SkipsWorld2D() || !pTexture)
    {
        return;
    }
    float corners[4][4];
    for (int i = 0; i < 4; i++)
    {
        corners[i][0] = pVerts[i + 4].x;
        corners[i][1] = pVerts[i + 4].y;
        corners[i][2] = pVerts[i].u / static_cast<float>(pTexture->field_E_width);
        corners[i][3] = pVerts[i].v / static_cast<float>(pTexture->field_10_height);
    }
    // There a mark has to win against the depth of the pool of blood it lies on; from above the order decides. What
    // lies on a sprite (the legs) is laid the same way, in that sprite's light and depth plane.
    const GroundMark mark = {pTexture,
                             pVerts[4].z + (sSpriteLook ? 0.0f : 0.002f),
                             static_cast<float>(pVerts[0].diff >> 24) / 255.0f,
                             false,
                             onSprite ? sCardLift : 0.0f,
                             onSprite ? sCardDepthZ : (sSpriteLook ? static_cast<float>(layer) + 1.0f + 0.02f : 0.0f)};
    AddGroundMark(mark, corners);
}

// The top-down audit walk: the waypoint file the 3D self test takes, walked in the game's own view. It only
// teleports the player (and with it the game's camera) and dumps the frame the game drew, because a texture the 3D
// pass puts on the wrong face or turns the wrong way can only be judged against the picture the original renderer
// makes of the same cells. Files are numbered like the 3D pass's FULLSHOT_EVERY, so the two runs pair up stop by
// stop: REG2_2D_SELFTEST=<file> REG2_2D_SHOT=<base>.png.
namespace
{
struct AuditWaypoint
{
    float mX, mY, mZ;
    int mFrames;
};
AuditWaypoint sAuditWaypoints[256];
int sAuditCount;
int sAuditIndex;
int sAuditFrames;
int sAuditShots;
int sAuditDoneFrames;
bool sAuditParsed;

void ParseTopDownAudit()
{
    sAuditParsed = true;
    const char* pPath = getenv("REG2_2D_SELFTEST");
    if (!pPath)
    {
        return;
    }
    FILE* pFile = fopen(pPath, "r");
    if (!pFile)
    {
        fprintf(stderr, "[topdown-audit] cannot open %s\n", pPath);
        return;
    }
    char line[256];
    while (fgets(line, sizeof(line), pFile) && sAuditCount < 256)
    {
        if (line[0] == '#' || line[0] == '\n')
        {
            continue;
        }
        AuditWaypoint waypoint;
        waypoint.mZ = 1.0f;
        waypoint.mFrames = 30;
        const int got = sscanf(line, "%f %f %f %d", &waypoint.mX, &waypoint.mY, &waypoint.mZ, &waypoint.mFrames);
        if (got >= 2)
        {
            sAuditWaypoints[sAuditCount++] = waypoint;
        }
    }
    fclose(pFile);
    fprintf(stderr, "[topdown-audit] %d waypoints from %s\n", sAuditCount, pPath);
}

void DriveTopDownAudit()
{
    if (!sAuditParsed)
    {
        ParseTopDownAudit();
    }
    if (sAuditCount == 0)
    {
        return;
    }
    if (sAuditIndex >= sAuditCount)
    {
        // The walk is over: give the last frame a chance to be presented, then stop like the 3D self test does.
        if (++sAuditDoneFrames >= 4)
        {
            fprintf(stderr, "[topdown-audit] %d stops, %d shots\n", sAuditCount, sAuditShots);
            ExitNow(0);
        }
        return;
    }
    const AuditWaypoint& waypoint = sAuditWaypoints[sAuditIndex];
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mDrawPlayer : nullptr;
    Ped* pPed = pPlayer ? pPlayer->GetCameraModePed() : nullptr;
    Sprite* pSprite = pPed ? pPed->GetSprite() : nullptr;
    // Where the game left the character since the last frame: a cell the game will not let a body stand in pushes it
    // out, and then the game's own view is of somewhere else than the waypoint asked for. Logged so the audit can
    // drop those stops instead of comparing two different places.
    static float sLastX = -1.0f;
    static float sLastY = -1.0f;
    if (pSprite)
    {
        sLastX = ToF(pSprite->mXy.x);
        sLastY = ToF(pSprite->mXy.y);
        pSprite->set_xyz_lazy(Fix16(waypoint.mX), Fix16(waypoint.mY), Fix16(waypoint.mZ));
        if (gViewCamera)
        {
            // The game's own camera eases towards its target every frame, so moving only where it is now leaves the
            // view behind for dozens of frames: the target, the pending target and the last position all have to go
            // with it, or the picture is of somewhere between two stops.
            const Fix16 x(waypoint.mX);
            const Fix16 y(waypoint.mY);
            gViewCamera->mCurPos.mX = x;
            gViewCamera->mCurPos.mY = y;
            gViewCamera->mPrevPos.mX = x;
            gViewCamera->mPrevPos.mY = y;
            gViewCamera->mTargetPos.mX = x;
            gViewCamera->mTargetPos.mY = y;
            gViewCamera->mPendingTargetPos.mX = x;
            gViewCamera->mPendingTargetPos.mY = y;
        }
    }
    if (++sAuditFrames < waypoint.mFrames)
    {
        return;
    }
    sAuditFrames = 0;
    // The camera the game drew with, and the pixels it gives to one cell: the audit uses both to aim the 3D camera at
    // the same place and the same zoom, so a difference in the two pictures is a difference in the tiles.
    fprintf(stderr, "[topdown-audit] stop %d at %.1f %.1f wanted %.1f %.1f cam %.2f %.2f z %.2f zoom %.3f scale %.2f "
                    "sprz %.2f\n",
            sAuditIndex, sLastX, sLastY, waypoint.mX, waypoint.mY,
            gViewCamera ? ToF(gViewCamera->mCurPos.mX) : -1.0f, gViewCamera ? ToF(gViewCamera->mCurPos.mY) : -1.0f,
            gViewCamera ? ToF(gViewCamera->mCurPos.mZ) : 0.0f,
            gViewCamera ? static_cast<float>(gViewCamera->mCurPos.mZoom.ToFloat()) : 0.0f,
            gViewCamera ? static_cast<float>(gViewCamera->mScreenScale.x.ToFloat()) : -1.0f,
            pSprite ? ToF(pSprite->mZpos) : -1.0f);
    // The frame the game itself drew, numbered as the 3D pass numbers its own: %04d from the base name.
    if (const char* pShot = getenv("REG2_2D_SHOT"))
    {
        char path[1200];
        const size_t length = strlen(pShot);
        const int extension = length > 4 ? static_cast<int>(length) - 4 : 0;
        snprintf(path, sizeof(path), "%.*s_%04d%s", extension, pShot, sAuditShots, pShot + extension);
        if (!PortPass3D::SaveLogicalFrame(path))
        {
            fprintf(stderr, "[topdown-audit] could not write %s\n", path);
        }
    }
    sAuditShots++;
    sAuditIndex++;
}

} // namespace

// The touch controls' CAMERA button (touch_controls.cpp): the same toggle as a press of V.
void RequestViewToggle()
{
    sViewToggleRequested = true;
}

// The frame's light: the time of day, the sun (or the moon) with its eased direction and tint, the sky and the
// weather — the same numbers both views draw with. Called once per frame, by the 3D view's own pass or by the
// top-down view's lighting (TopDownLighting), whichever is drawing.
// The level lighting of the frame (the game's own: day/dusk/night, its ambient and the share of the lamps), kept
// from UpdateLighting for the rest of the frame — the dynamic lights the 3D pass gathers next read it.
static PortDayNight::LevelLighting sLevelLight = {1.0f, 1.0f, 1.0f, 1.0f, 0.0f};

// The frame's moving lights, from the game's own two sources: the level's light grid around this view (the
// very Light objects the top-down view lights its tiles with) and the list the top-down pass handed its renderer
// (the port's lamp glows, the headlights and brake lights, fires and explosions). Both views call this, so the two
// camera modes and their lamp shadow atlases see the same lights.
bool SphereInCameraView(const PortPass3D::Camera& cam, const PortPass3D::Vec3& centre, float radius);

// Turn 1033: a car's headlights light the street in the 3D views (SceneHeadlamps in core.glsl). The game's own lamps are
// submitted as two glows of 1.2 cells at the bumper, as its top-down view shows them; here the two become one light
// between them that reaches kHeadlampReach cells, or a wall. REG2_3D_HEADLAMPS=0 keeps the glows.
const float kHeadlampReach = 8.0f;
bool RealHeadlamps()
{
    const char* pSwitch = getenv("REG2_3D_HEADLAMPS");
    // Turn 1125: the top-down view has them too (it sets sTopDownAudit for its camera, as the audit does).
    return (sTopDown3D || (sTppOn && !sTopDownAudit)) && PortLighting::Modern() && !(pSwitch && *pSwitch && atoi(pSwitch) == 0);
}
bool IsHeadlamp(const PortFrameLight& l) { return l.mBeam > 0.5f && l.mRadius > 1.0f; } // a brake light reaches 0.45

// Puts the lamp at `index` into the car's light: into its other lamp's, if that came just before (then the list is one
// shorter), or a light of its own.
void AddHeadlamp(PortFrameLight* pLights, int* pCount, int* pLast)
{
    const int index = *pCount - 1;
    PortFrameLight& lamp = pLights[index];
    const float len = sqrtf(lamp.mDirX * lamp.mDirX + lamp.mDirY * lamp.mDirY);
    lamp.mDirX /= fmaxf(len, 1e-4f), lamp.mDirY /= fmaxf(len, 1e-4f);
    if (*pLast >= 0)
    {
        PortFrameLight& other = pLights[*pLast];
        const float dx = lamp.mX - other.mX, dy = lamp.mY - other.mY;
        const float along = dx * lamp.mDirX + dy * lamp.mDirY, across = dx * lamp.mDirY - dy * lamp.mDirX;
        if (other.mWidth <= 0.0f && lamp.mDirX * other.mDirX + lamp.mDirY * other.mDirY > 0.999f && fabsf(along) < 0.12f &&
            fabsf(across) < 0.60f && fabsf(lamp.mZ - other.mZ) < 0.2f)
        {
            other.mX += 0.5f * dx, other.mY += 0.5f * dy;
            other.mWidth = 0.5f * fabsf(across);
            other.mR *= 1.7f, other.mG *= 1.7f, other.mB *= 1.7f;
            *pCount = index;
            *pLast = -1;
            return;
        }
    }
    // The glow's 110 of 255 made a lamp's: one alone is about six tenths of the pair.
    lamp.mR *= 1.2f, lamp.mG *= 1.2f, lamp.mB *= 1.2f;
    lamp.mWidth = 0.0f;
    lamp.mBeam = 2.0f;
    lamp.mCeiling = 1e6f;
    lamp.mRadius = kHeadlampReach;
    *pLast = index;
}

// Where the light ends: at the farthest wall it meets, with a cell and a half behind it to fade in, so that a car in the
// next street does not light this one.
void StopHeadlampAtWalls(PortFrameLight& light)
{
    float reach = 0.0f;
    for (float side : {0.0f, -0.25f, 0.25f, -0.6f, 0.6f})
    {
        const float dx = light.mDirX - light.mDirY * side, dy = light.mDirY + light.mDirX * side;
        reach = fmaxf(reach, PortWorld3D::OpenAhead(light.mX, light.mY, light.mZ, dx, dy, kHeadlampReach));
    }
    light.mRadius = fminf(reach + 1.6f, kHeadlampReach);
}

static void GatherFrameLights(const PortPass3D::Vec3& focus, const PortDayNight::LevelLighting& levelLight)
{
        static const int kFrameLights = 256;
        static PortPass3D::DynamicLight sLights[kFrameLights];
        int count = 0;
        if (levelLight.mLights > 0.001f)
        {
            const float share = levelLight.mLights;
            // Far more than sixty-four lights can be in reach at once (the map alone puts hundreds in a view), so the
            // ones with the most to say about the picture are kept: reach and brightness over the distance from the
            // camera. A lamp over the player beats one two streets away, and a headlight in the view beats both.
            // The area walked is the distance a lamp is drawn at: 160 cells covers the camera's 220-cell far range
            // with the relevant fog falloff, leaving 64 lights for the shader instead of the old 32.
            static PortFrameLight frameLights[4096];
            int frameCount = 0;
            {
                static SLight grid[4096];
                const s32 gridCount = LightGrid::CollectLightsInArea(
                    static_cast<s32>(focus.mX) - kLightReach, static_cast<s32>(focus.mY) - kLightReach,
                    static_cast<s32>(focus.mX) + kLightReach, static_cast<s32>(focus.mY) + kLightReach, grid, 4096);
                for (s32 i = 0; i < gridCount && frameCount < 4096; i++)
                {
                    const SLight& g = grid[i];
                    const float intensity = static_cast<float>(g.field_0 & 0xFF) / 255.0f * share;
                    if (intensity <= 0.001f)
                    {
                        continue;
                    }
                    PortFrameLight& l = frameLights[frameCount++];
                    l.mX = g.field_4_x, l.mY = g.field_8_y, l.mZ = g.field_C_z;
                    l.mR = static_cast<float>((g.field_10_colour >> 16) & 0xFF) / 255.0f * intensity;
                    l.mG = static_cast<float>((g.field_10_colour >> 8) & 0xFF) / 255.0f * intensity;
                    l.mB = static_cast<float>(g.field_10_colour & 0xFF) / 255.0f * intensity;
                    l.mRadius = static_cast<float>((g.field_0 >> 8) & 0xFF) / 255.0f * 8.0f;
                    l.mCeiling = 1e6f;
                    l.mDirX = l.mDirY = l.mWidth = l.mBeam = 0.0f;
                    l.mPriority = 0.0f;  // reG2-3D: the map lights need no boost (see mPriority in frame_lights.hpp)
                }
            }
            const int mapLights = frameCount;
            {
                // Deduplicating the renderer's submitted lamps used to scan every gathered map light for each one
                // (hundreds x hundreds per frame). A small spatial hash keyed to the 0.05-cell match tolerance makes
                // the lookup constant time. Coordinates are quantised; every neighbouring bucket is checked because
                // two points within 0.05 can straddle a bucket edge.
                constexpr int kHashSize = 8192;
                struct DupSlot
                {
                    int mX, mY, mZ;
                    int mIndex;
                };
                static DupSlot sTable[kHashSize];
                static int sStamp[kHashSize];
                static int sCurrentStamp;
                sCurrentStamp++;
                if (sCurrentStamp <= 0)
                {
                    memset(sStamp, 0, sizeof(sStamp));
                    sCurrentStamp = 1;
                }
                auto cell = [](float v) { return static_cast<int>(floorf(v / 0.05f)); };
                auto bucket = [](int x, int y, int z) {
                    return (x * 73856093) ^ (y * 19349663) ^ (z * 83492791);
                };
                auto insert = [&](int x, int y, int z, int index) {
                    int slot = bucket(x, y, z) & (kHashSize - 1);
                    while (sStamp[slot] == sCurrentStamp)
                    {
                        slot = (slot + 1) & (kHashSize - 1);
                    }
                    sStamp[slot] = sCurrentStamp;
                    sTable[slot].mX = x;
                    sTable[slot].mY = y;
                    sTable[slot].mZ = z;
                    sTable[slot].mIndex = index;
                };
                auto samePosition = [&](int index, const PortFrameLight& s) {
                    const PortFrameLight& o = frameLights[index];
                    return o.mBeam <= 0.0f && fabsf(o.mX - s.mX) < 0.05f && fabsf(o.mY - s.mY) < 0.05f &&
                           fabsf(o.mZ - s.mZ) < 0.05f;
                };
                for (int i = 0; i < frameCount; i++)
                {
                    insert(cell(frameLights[i].mX), cell(frameLights[i].mY), cell(frameLights[i].mZ), i);
                }
                // Turn 609: in the 3D views the game's 2D renderer draws no tiles (SkipsWorld2D), and the port's
                // own lights — car headlights, brake lights, fires, explosions, muzzle flashes — were submitted
                // from that draw (MapRenderer::Draw, PortLights::Submit), so the list read here was empty and the
                // 3D view was lit by the level's grid lights and the neon signs alone. Submit them for this frame
                // here, for the area around the character.
                if (SkipsWorld2D())
                {
                    const bool ownHour = ForcedHour() >= 0.0f;
                    const float was = ownHour ? port_SetLightScale(share) : 0.0f;
                    PortLights::Submit3D(focus.mX, focus.mY);
                    if (ownHour)
                    {
                        port_SetLightScale(was);
                    }
                }
                static PortFrameLight submitted[256];
                const int submittedCount = port_FrameLights(submitted, 256);
                const bool realHeadlamps = RealHeadlamps();
                int lastHeadlamp = -1;
                for (int i = 0; i < submittedCount && frameCount < 4096; i++)
                {
                    const PortFrameLight& s = submitted[i];
                    // The same lamp comes from both sources (the grid is what the map lights live in; the renderer's
                    // list is what the 2D pass submitted from it): a light already taken from the grid is skipped.
                    bool duplicate = false;
                    if (s.mBeam <= 0.0f)
                    {
                        const int cx = cell(s.mX), cy = cell(s.mY), cz = cell(s.mZ);
                        for (int dz = -1; dz <= 1 && !duplicate; dz++)
                        {
                            for (int dy = -1; dy <= 1 && !duplicate; dy++)
                            {
                                for (int dx = -1; dx <= 1 && !duplicate; dx++)
                                {
                                    int slot = bucket(cx + dx, cy + dy, cz + dz) & (kHashSize - 1);
                                    while (sStamp[slot] == sCurrentStamp)
                                    {
                                        if (sTable[slot].mX == cx + dx && sTable[slot].mY == cy + dy &&
                                            sTable[slot].mZ == cz + dz && samePosition(sTable[slot].mIndex, s))
                                        {
                                            duplicate = true;
                                            break;
                                        }
                                        slot = (slot + 1) & (kHashSize - 1);
                                    }
                                }
                            }
                        }
                    }
                    if (!duplicate)
                    {
                        const int index = frameCount;
                        frameLights[frameCount++] = s;
                        PortFrameLight& added = frameLights[index];
                        // Turn 864: a car's beam light (headlight or brake light) is submitted at the car's ground z
                        // (CarLights in port/src/lights.cpp: the game's sprite z), so its light, the shaft drawn along
                        // it and its own shadow all sat at the road plane — the shaft's quad then hung above the
                        // bonnet of a low car. The light belongs at the lamp lens the model wears: take that height
                        // (and its ceiling, which port_LampLight had set from the old z) from the car's own lamp
                        // meshes (front for a headlight's beam, rear for a brake light's), but only from a car near
                        // enough to matter (a beam behind the houses keeps its submitted height).
                        // Turn 869: the source is pulled out to just beyond the body's nose (or tail) along the beam,
                        // keeping the lamp's own lateral offset — placed at the lens, which sits on the surface of
                        // the nose, the light was inside the model's bumper and the car passed its own shadow over
                        // the road ahead. The lamp anchor follows the model's actual geometry (the front-most vertex
                        // plus kHeadlampClear), so no body size can put the source back inside.
                        if (added.mBeam > 0.5f)
                        {
                            float lampZ = 0.0f, lampX = 0.0f, lampY = 0.0f, bodyAhead = 0.0f;
                            if (PortModels3DDraw::HeadlampNear(added.mX, added.mY, 1.5f, &lampZ, &lampX, &lampY,
                                                               &bodyAhead))
                            {
                                const float dl = sqrtf(added.mDirX * added.mDirX + added.mDirY * added.mDirY);
                                if (dl > 1e-4f)
                                {
                                    const float fx = added.mDirX / dl;
                                    const float fy = added.mDirY / dl;
                                    // How far the light already stands ahead of the lens along the beam.
                                    const float already = (added.mX - lampX) * fx + (added.mY - lampY) * fy;
                                    const float need = bodyAhead + kHeadlampClear - already;
                                    const float pushed = need > 0.0f ? need : 0.0f;
                                    added.mX += fx * pushed;
                                    added.mY += fy * pushed;
                                    if (getenv("REG2_3D_HEADLAMPDBG"))
                                    {
                                        static int sPushDbg;
                                        if ((sPushDbg++ % 60) == 0)
                                        {
                                            fprintf(stderr,
                                                    "[headlampdbg]   light %.2f %.2f -> %.2f %.2f (lamp %.2f %.2f, nose "
                                                    "%.2f ahead, pushed %.3f, z %.3f)\n",
                                                    added.mX - fx * pushed, added.mY - fy * pushed, added.mX, added.mY,
                                                    lampX, lampY, bodyAhead, pushed, lampZ);
                                        }
                                    }
                                }
                                added.mZ = lampZ;
                                added.mCeiling = lampZ + 0.5f;
                            }
                            else if (realHeadlamps)
                            {
                                added.mZ += 0.16f; // a car too far for a model: about where its lamps are
                            }
                            if (realHeadlamps && IsHeadlamp(added))
                            {
                                AddHeadlamp(frameLights, &frameCount, &lastHeadlamp);
                                continue;
                            }
                        }
                        if (s.mBeam <= 0.0f)
                        {
                            insert(cell(s.mX), cell(s.mY), cell(s.mZ), index);
                        }
                    }
                }
                for (int i = mapLights; realHeadlamps && i < frameCount; i++)
                {
                    if (frameLights[i].mBeam > 1.5f)
                    {
                        StopHeadlampAtWalls(frameLights[i]);
                    }
                }
                // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): NEON SIGNS — the map objects whose sprite texture is a
                // lit sign (PortLights::NeonLights: the same heuristic the top-down view adds its lights with).
                static float neonOut[64][8];
                const int neonCount = PortLights::NeonLights(static_cast<s32>(focus.mX) - kLightReach,
                                                             static_cast<s32>(focus.mY) - kLightReach,
                                                             static_cast<s32>(focus.mX) + kLightReach,
                                                             static_cast<s32>(focus.mY) + kLightReach, neonOut, 64);
                for (int i = 0; i < neonCount && frameCount < 4096; i++)
                {
                    const float intensity = neonOut[i][7] * share;  // the sign's own strength (a tile sign's area)
                    PortFrameLight& l = frameLights[frameCount++];
                    l.mX = neonOut[i][0], l.mY = neonOut[i][1], l.mZ = neonOut[i][2];
                    l.mR = neonOut[i][3] * intensity;
                    l.mG = neonOut[i][4] * intensity;
                    l.mB = neonOut[i][5] * intensity;
                    l.mRadius = neonOut[i][6];
                    l.mCeiling = 1e6f;
                    l.mDirX = l.mDirY = l.mWidth = l.mBeam = 0.0f;
                    l.mPriority = 2.0f;
                }
            }
            // Turn 1007: some of the map's lamps stand inside the houses (one in seven in Downtown). The original has no
            // walls for its light, so there they light the street as well; with the shaders on a house keeps its lamp to
            // itself. One just under a terrace or a roof is that surface's own lamp and is lifted out onto it. Dark
            // rather than gone, and after the search above, so that the renderer's own copy of a lamp is still known for one.
            const char* pInside = getenv("REG2_3D_LAMPINSIDE");
            if (PortLighting::Modern() && !(pInside && atoi(pInside) == 1))
            {
                for (int i = 0; i < mapLights; i++)
                {
                    PortFrameLight& l = frameLights[i];
                    const LampCover cover = CoverOver(l.mX, l.mY, l.mZ);
                    const float roof = cover.mRoof;
                    if (roof >= 0.0f && roof - l.mZ < 1.0f)
                    {
                        l.mZ = roof + 0.25f;
                    }
                    else if (roof >= 0.0f)
                    {
                        l.mR = l.mG = l.mB = 0.0f;
                    }
                    else if (!PortPass3D::TopDownFrame())
                    {
                        // Turn 1124: a lamp under a bridge lights nothing over it. Its light came through the deck, and into
                        // the cabin of a car driving across it.
                        l.mCeiling = fminf(l.mCeiling, fmaxf(cover.mDeck - 0.4f, l.mZ));
                    }
                }
            }
            struct ScoredLight
            {
                int mIndex;
                float mScore;
            };
            static ScoredLight candidates[4096];
            // Lights kept last frame get a solid bonus, so a lamp does not swap places with a similar one at the edge
            // of the set (its pool would switch on and off as the character moves by a pixel) and turning the camera
            // does not change the choice at all: the score never looks at the view direction.
            static float sPrevX[kFrameLights];
            static float sPrevY[kFrameLights];
            static int sPrevCount;
            int n = 0;
            // Turn 877: the lights get the same cull as the geometry. A point light is a sphere (its own reach, plus
            // a margin for the halo a lamp still throws past its pool): one that does not touch the view lights no
            // pixel on screen, and one whose sphere lies wholly behind the solid mass (the occlusion grid of
            // PortCull3D, built for this frame's view by the world draw) lights nothing the eye can see either.
            // Neither test looks at a beam: a headlight's lit cone reaches far past its own 1.2-cell range, so the
            // beams pass through unculled (there are only a few near the camera). The top-down frame is the game's
            // own isometric picture with no perspective view to test against, so nothing is culled there.
            // Read every frame, so the API's `env` command flips it while the game runs (one-process A/B at night).
            const char* pLightCull = getenv("REG2_3D_LIGHTCULL");
            const bool lightCullOff = pLightCull != nullptr && *pLightCull != '\0' && atoi(pLightCull) == 0;
            int viewCulled = 0;
            int occludedCulled = 0;
            int beams = 0;
            sUnseenBefore.swap(sUnseenLights);
            sUnseenLights.clear();
            if (!lightCullOff && !PortPass3D::TopDownFrame() && PortPass3D::GetCamera().mValid)
            {
                PortWorld3D::EnsureViewCull();
                const PortCull3D::View& lightView = PortCull3D::CurrentView();
                const bool occlude = PortCull3D::OcclusionActive();
                for (int i = 0; i < frameCount; i++)
                {
                    const PortFrameLight& l = frameLights[i];
                    if (l.mBeam > 0.5f)
                    {
                        beams++;
                        // Turn 1033: headlights light what lies ahead of them: a ball about the middle of that.
                        const float ahead = 0.62f * l.mRadius;
                        const float middle[3] = {l.mX + l.mDirX * ahead, l.mY + l.mDirY * ahead, l.mZ};
                        if (l.mBeam > 1.5f && !PortCull3D::SphereInView(lightView, middle, 0.80f * l.mRadius + 0.3f))
                        {
                            sUnseenLights.push_back({l.mX, l.mY, l.mZ, false});
                            frameLights[i].mR = frameLights[i].mG = frameLights[i].mB = 0.0f;
                            viewCulled++;
                        }
                        continue;
                    }
                    const float pos[3] = {l.mX, l.mY, l.mZ};
                    const float reach = l.mRadius * 1.1f + 1.5f;
                    bool drop = false, occluded = false;
                    if (!PortCull3D::SphereInView(lightView, pos, reach))
                    {
                        viewCulled++;
                        drop = true;
                    }
                    else if (occlude && PortCull3D::SphereOccluded(pos, l.mRadius + 0.25f))
                    {
                        occludedCulled++;
                        drop = occluded = true;
                    }
                    if (drop)
                    {
                        if (l.mR + l.mG + l.mB > 0.001f)
                        {
                            sUnseenLights.push_back({l.mX, l.mY, l.mZ, occluded});
                        }
                        frameLights[i].mR = 0.0f;
                        frameLights[i].mG = 0.0f;
                        frameLights[i].mB = 0.0f;
                    }
                }
            }
            static const bool sLightCullDbg = getenv("REG2_3D_LIGHTCULLDBG") != nullptr;
            if (sLightCullDbg)
            {
                static int sDbgFrame;
                if ((sDbgFrame++ % 60) == 0)
                {
                    fprintf(stderr,
                            "[lightcull] gathered %d: %d out of view, %d behind mass, %d beams, %d kept\n", frameCount,
                            viewCulled, occludedCulled, beams, frameCount - viewCulled - occludedCulled);
                }
            }
            for (int i = 0; i < frameCount; i++)
            {
                const PortFrameLight& l = frameLights[i];
                const float dx = l.mX - focus.mX;
                const float dy = l.mY - focus.mY;
                const float bright = l.mR + l.mG + l.mB;
                if (dx * dx + dy * dy > static_cast<float>(kLightReach * kLightReach) || bright <= 0.001f)
                {
                    continue;
                }
                float value = l.mRadius * bright / (sqrtf(dx * dx + dy * dy) + 0.5f);
                // A headlight is a 1.2-cell beam while a street lamp is a 5-cell ball, so the raw reach ranks the
                // car light below dozens of distant lamps and it falls out of the 64 the shader can take. The
                // beam is what the driver actually sees the road by (and what casts the shadow ahead of the car):
                // weight it so the nearest few stay in the frame light set alongside the street lamps.
                if (l.mBeam > 0.5f)
                {
                    value *= l.mBeam > 1.5f ? 2.0f : 6.0f;
                }
                value *= 1.0f + l.mPriority;  // reG2-3D: NEON SIGNS ask for x3 so they survive the cut
                for (int k = 0; value > 0.0f && k < sPrevCount; k++) // the dark ones (most: culled above) gain nothing
                {
                    const float px = l.mX - sPrevX[k];
                    const float py = l.mY - sPrevY[k];
                    if (px * px + py * py < 9.0f)
                    {
                        value *= 1.60f;
                        break;
                    }
                }
                candidates[n].mIndex = i;
                candidates[n].mScore = value;
                n++;
            }
            // REG2_3D_LIGHTCOUNT: how many of them the shader may have (default and ceiling: kFrameLights). A busy
            // night street with the full set costs a good part of the frame, so the number has to be measurable.
            static const int sLightCap = [] {
                const char* pCap = getenv("REG2_3D_LIGHTCOUNT");
                const int value = pCap && *pCap ? atoi(pCap) : kFrameLights;
                return value <= 0 ? kFrameLights : (value > kFrameLights ? kFrameLights : value);
            }();
            const int want = n < sLightCap ? n : sLightCap;
            const int top = n < kFrameLights ? n : kFrameLights;
            std::partial_sort(candidates, candidates + top, candidates + n,
                              [](const ScoredLight& a, const ScoredLight& b) { return a.mScore > b.mScore; });
            sPrevCount = 0;
            for (int i = 0; i < want && count < kFrameLights; i++)
            {
                const PortFrameLight& l = frameLights[candidates[i].mIndex];
                PortPass3D::DynamicLight& light = sLights[count++];
                light.mPos = {l.mX, l.mY, l.mZ};
                light.mColour = {l.mR, l.mG, l.mB};
                light.mRange = l.mRadius > 0.06f ? l.mRadius : 0.06f;
                light.mCeiling = l.mCeiling;
                light.mDirX = l.mDirX, light.mDirY = l.mDirY;
                light.mWidth = l.mWidth;
                light.mBeam = l.mBeam;
                sPrevX[sPrevCount] = l.mX;
                sPrevY[sPrevCount] = l.mY;
                sPrevCount++;
            }
        }
        // REG2_3D_LAMPDBG=1: what actually lights this street, once a second. The count alone cannot say whether a
        // white road comes from the sun or from a lamp three cells away.
        static const bool sLampDbg = getenv("REG2_3D_LAMPDBG") != NULL;
        if (sLampDbg)
        {
            static int sLampDbgFrame;
            if ((sLampDbgFrame++ % 30) == 20)
            {
                fprintf(stderr, "[lampdbg] lights share %.2f, %d frame lights, %d in the shader\n",
                        levelLight.mLights, count, PortPass3D::ActiveDynLightCount());
                for (int i = 0; i < count; i++)
                {
                    fprintf(stderr,
                            "[lampdbg]   %d: pos %.2f %.2f %.2f colour %.2f %.2f %.2f range %.1f ceiling %.1f beam %.0f\n",
                            i, sLights[i].mPos.mX, sLights[i].mPos.mY, sLights[i].mPos.mZ, sLights[i].mColour.mX,
                            sLights[i].mColour.mY, sLights[i].mColour.mZ, sLights[i].mRange, sLights[i].mCeiling,
                            sLights[i].mBeam);
                }
            }
        }
        // REG2_3D_TESTBEAM=<x>,<y>[,<dx>,<dy>]: one car-headlight-style beam at a fixed spot, to exercise the
        // beam's lamp shadow pass (and its projection) without waiting for a particular traffic car to arrive.
        static const char* sTestBeam = getenv("REG2_3D_TESTBEAM");
        if (sTestBeam && count < kFrameLights)
        {
            // Semicolon separated entries: x,y,dx,dy[;x,y,dx,dy...].
            const char* pCursor = sTestBeam;
            while (pCursor && *pCursor && count < kFrameLights)
            {
                float bx = focus.mX, by = focus.mY, bdx = 0.0f, bdy = 1.0f;
                const int got = sscanf(pCursor, "%f,%f,%f,%f", &bx, &by, &bdx, &bdy);
                const char* pNext = strchr(pCursor, ';');
                if (got >= 2)
                {
                    PortPass3D::DynamicLight& light = sLights[count++];
                    light.mPos = {bx, by, 2.0f};
                    light.mColour = {0.9f, 0.9f, 0.85f};
                    light.mRange = 1.2f;
                    light.mCeiling = 2.5f;
                    light.mDirX = bdx;
                    light.mDirY = bdy;
                    light.mWidth = 0.06f;
                    light.mBeam = 1.0f;
                }
                pCursor = pNext ? pNext + 1 : nullptr;
            }
        }
        {
            static Uint64 sLastLightTick;
            const Uint64 now = SDL_GetTicks();
            const float dt = sLastLightTick ? static_cast<float>(now - sLastLightTick) / 1000.0f : 0.016f;
            sLastLightTick = now;
            SmoothLights(sLights, &count, dt > 0.2f ? 0.2f : dt, kFrameLights);
            // REG2_3D_LIGHTCULLDBG=2: every frame, how many of the lights are on their way up.
            static const bool sRiseDbg = getenv("REG2_3D_LIGHTCULLDBG") && atoi(getenv("REG2_3D_LIGHTCULLDBG")) > 1;
            if (sRiseDbg)
            {
                int rising = 0, lit = 0;
                for (int i = 0; i < sSmoothLightCount; i++)
                {
                    lit += sSmoothLights[i].mActive;
                    rising += sSmoothLights[i].mActive && sSmoothLights[i].mLevel < 0.9f;
                }
                fprintf(stderr, "[lightcull] %d lit, %d rising, %d unseen\n", lit, rising, static_cast<int>(sUnseenLights.size()));
            }
        }
        PortPass3D::SetDynamicLights(sLights, count, focus);
}

static void UpdateLighting(const PortPass3D::Vec3& focus)
{
    // The time of day belongs to the game: the day/night cycle (its length and start hour in the options), or a
    // fixed NOON/DUSK look when LIGHTING is not on the cycle. The 3D view reads the same state the top-down tiles
    // are drawn with instead of keeping a clock and a sun of its own.
    PortDayNight::LevelLighting levelLight = PortDayNight::Lighting();
    const float forced = ForcedHour();
    if (forced >= 0.0f)
    {
        levelLight = PortDayNight::LightingAtHour(forced);
    }
    float hour = PortDayNight::Hour();
    if (forced >= 0.0f)
    {
        hour = forced;
    }
    else if (!PortSettings::DayNightCycle())
    {
        // A fixed look: NOON stands at midday, DUSK at the dusk the sky's own curve knows.
        hour = levelLight.mDay > 0.5f ? 12.0f : 18.5f;
    }
    {
        static bool sLightLogged;
        static float sLastDay = -1.0f;
        if (!sLightLogged || fabsf(levelLight.mDay - sLastDay) > 0.25f)
        {
            sLightLogged = true;
            sLastDay = levelLight.mDay;
            LogLine("[render3d] lighting: hour %.2f, day %.2f, lights %.2f, ambient %.3f %.3f %.3f (LIGHTING "
                    "%s, game lighting %d)\n",
                    hour, levelLight.mDay, levelLight.mLights, levelLight.mAmbientR, levelLight.mAmbientG,
                    levelLight.mAmbientB, PortSettings::DayNightCycle() ? "CYCLE" : "fixed", gLighting);
        }
    }
    // One more filter on top of the curve: the clock's own ticks can come in bursts (the game advances them on its
    // own schedule), and the sun is eased towards what the clock says instead of jumping to it. A quarter of the gap
    // per 60 Hz frame is about a third of a second — invisible as a transition, fatal to a step.
    PortPass3D::Sun computed = SunForState(hour, levelLight, focus);
    static PortPass3D::Sun sSun;
    static bool sSunReady;
    PortPass3D::Sun sun = computed;
    // The ease is per second, not per frame (a quarter of the gap per 60 Hz frame is ~0.067 s), so the clock's
    // sunset arrives over the same wall-clock time whatever the frame rate.
    const float sunEase = 1.0f - expf(-sWalkDt / 0.067f);
    if (sSunReady)
    {
        const float k = sunEase;
        const auto ease = [k](float from, float to) { return from + (to - from) * k; };
        sun.mToSun = {ease(sSun.mToSun.mX, computed.mToSun.mX), ease(sSun.mToSun.mY, computed.mToSun.mY),
                      ease(sSun.mToSun.mZ, computed.mToSun.mZ)};
        sun.mColour = {ease(sSun.mColour.mX, computed.mColour.mX), ease(sSun.mColour.mY, computed.mColour.mY),
                       ease(sSun.mColour.mZ, computed.mColour.mZ)};
        sun.mAmbient = {ease(sSun.mAmbient.mX, computed.mAmbient.mX), ease(sSun.mAmbient.mY, computed.mAmbient.mY),
                        ease(sSun.mAmbient.mZ, computed.mAmbient.mZ)};
        sun.mAmbientSky = {ease(sSun.mAmbientSky.mX, computed.mAmbientSky.mX),
                           ease(sSun.mAmbientSky.mY, computed.mAmbientSky.mY),
                           ease(sSun.mAmbientSky.mZ, computed.mAmbientSky.mZ)};
        sun.mAmbientGround = {ease(sSun.mAmbientGround.mX, computed.mAmbientGround.mX),
                              ease(sSun.mAmbientGround.mY, computed.mAmbientGround.mY),
                              ease(sSun.mAmbientGround.mZ, computed.mAmbientGround.mZ)};
        sun.mAmbientHemi = ease(sSun.mAmbientHemi, computed.mAmbientHemi);
        sun.mShadeLo = ease(sSun.mShadeLo, computed.mShadeLo);
        sun.mSky = {ease(sSun.mSky.mX, computed.mSky.mX), ease(sSun.mSky.mY, computed.mSky.mY),
                    ease(sSun.mSky.mZ, computed.mSky.mZ)};
        const float len = sqrtf(sun.mToSun.mX * sun.mToSun.mX + sun.mToSun.mY * sun.mToSun.mY +
                                sun.mToSun.mZ * sun.mToSun.mZ);
        if (len > 1e-4f)
        {
            sun.mToSun.mX /= len;
            sun.mToSun.mY /= len;
            sun.mToSun.mZ /= len;
        }
    }
    else
    {
        sSunDayWeightEased = sSunDayWeight;
    }
    sSunDayWeightEased += (sSunDayWeight - sSunDayWeightEased) * sunEase;
    sSun = sun;
    sSunReady = true;
    PortPass3D::SetSun(sun);
    // The directional map runs at night too, but under the moon it is rendered with a much wider PCF kernel
    // (uShadowSoft through SetNight) and the soft uShadeLo: a weak light gives a diffuse shadow instead of the hard
    // sunset-like box that made it read wrong before. The lamps' own perspective maps still do the sharp work.
    // Turn 1087: on everywhere, a phone included, where the tier sets the maps' sizes (device_tier.cpp).
    // REG2_3D_3DSHADOWS=0 or REG2_3D_NOSHADOWS turns them off.
    static const bool sSunShadows = [] {
        if (getenv("REG2_3D_NOSHADOWS") != nullptr)
        {
            return false;
        }
        if (const char* pSwitch = getenv("REG2_3D_3DSHADOWS"))
        {
            if (*pSwitch)
            {
                return atoi(pSwitch) != 0;
            }
        }
        return true;
    }();
    // Turn 1015: no shadow maps at all, the sun's or the lamps', in the classic lighting mode.
    PortPass3D::SetSunShadowsEnabled(sSunShadows && PortLighting::Modern());
    PortPass3D::SetNight(1.0f - sSunDayWeightEased);
    PortPass3D::SetLampEyeQuery(&LampEyeOf);

    // The weather sits on top of the clock: REG2_3D_WEATHER=clear|overcast|fog|rain fixes it, "auto" cycles through
    // the presets every few minutes. Unset leaves it as it is (clear at start).
    if (const char* pWeather = getenv("REG2_3D_WEATHER"))
    {
        PortPass3D::SetWeather(pWeather);
    }
    {
        // The world's clock: in the pause the strikes stand still with the raindrops.
        static f64 sLast;
        const f64 now = PortFrameLoop::WorldSeconds();
        PortPass3D::UpdateWeather(static_cast<float>(now - sLast));
        sLast = now;
    }
    sLevelLight = levelLight;
}

// The 3D view is a third-person one: positional sound only makes sense there, and the game's own option (the
// `do_3d_sound` sound setting) is off on a fresh registry. The view turns it on when it is first used, once per profile
// (port_3d_sound_default). The setting is stored, as the game goes back to it after a lost focus and at every level,
// and the player's own OFF then stays. Leaving the view does not switch it off: Set3DSound reinitialises the sample
// manager (Terminate/Reset3DSamples) and cuts every voice already playing, which is what made sounds go missing when
// the view was toggled. The top-down view only resets the listener pose (Miles3D_SetListenerPose).
void UpdateSound3DMode(bool tpp)
{
    static bool sTried;
    if (!tpp || sTried)
    {
        return;
    }
    sTried = true;
    if (!gRegistry.Sound_Setting_Exists("port_3d_sound_default") && gRoot_sound.Set3DSound(1))
    {
        gRegistry.Set_Sound_Setting("port_3d_sound_default", 1);
        gRegistry.Clear_Or_Delete_Sound_Setting("do_3d_sound", 1);
    }
}

// Where the 3D view hears from: its own camera. The game's sound listener stays on the character (the sounds are
// handed to the 3D provider relative to it and the top-down view looks straight down), so only the difference between
// the two goes over: the camera's place relative to that point and where it looks (see Miles3D_SetListenerPose).
void UpdateSoundListener(const PortPass3D::Camera& camera, Ped* pPed)
{
    if (!pPed)
    {
        Miles3D_SetListenerPose(false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 1.0f, 0.0f);
        return;
    }
    float baseX = ToF(pPed->get_cam_x());
    float baseY = ToF(pPed->get_cam_y());
    float baseZ = ToF(pPed->get_cam_z());
    if (Car* pCar = pPed->get_car())
    {
        Fix16 x = 0, y = 0, z = 0;
        pCar->GetXYZ(&x, &y, &z);
        baseX = ToF(x);
        baseY = ToF(y);
        baseZ = ToF(z);
    }
    // The sounds are handed over in the plane of that point (sound_obj's listener), so the camera's height above
    // it is the difference (the street is not at z = 0: the blocks sit at their own levels).
    const float height = camera.mEye.mZ - baseZ;
    Miles3D_SetListenerPose(true, camera.mEye.mX - baseX, camera.mEye.mY - baseY, height, camera.mFwd.mX,
                            camera.mFwd.mY, camera.mFwd.mZ, camera.mUp.mX, camera.mUp.mY, camera.mUp.mZ);
    if (getenv("REG2_3D_SOUNDDBG"))
    {
        // The listener the 3D provider was given, against the game's own: the camera is behind the character looking
        // at him, so the offset has to point back along the view and the look direction has to be the camera's.
        static int sFrame;
        if ((sFrame++ % 60) == 0)
        {
            LogLine("[sound3d] listener at camera: rel %.2f %.2f (height %.2f), fwd %.2f %.2f %.2f, up %.2f %.2f %.2f, "
                    "3d sound %d, spatial %d\n",
                    camera.mEye.mX - baseX, camera.mEye.mY - baseY, height, camera.mFwd.mX, camera.mFwd.mY,
                    camera.mFwd.mZ, camera.mUp.mX, camera.mUp.mY, camera.mUp.mZ, gRoot_sound.Get3DSound() ? 1 : 0,
                    port_Sound3DSpatial() ? 1 : 0);
        }
    }
}

// The environment the commands below write: POSIX and Windows spell it differently, and the rest of the port reads
// it with getenv on both.
static void ApiSetEnv(const char* pName, const char* pValue)
{
#if defined(_WIN32)
    _putenv_s(pName, pValue ? pValue : "");
#else
    if (pValue)
    {
        setenv(pName, pValue, 1);
    }
    else
    {
        unsetenv(pName);
    }
#endif
    PortEnv::gChanges.fetch_add(1u, std::memory_order_relaxed);
}

// REG2_3D_API: the commands a test script drives the running game with (see testapi.hpp). One line in, one line
// out; the camera and the player are the ones the frame is built from, so a script sees what a player would.
//   state                                the frame, the view, the player and the camera as they are now
//   tp <x> <y> [z]                       put the player down at a cell, the game's camera with him
//   view <2d|tpp>                        the classic top-down view or the behind-the-back one, without the dive
//   cam <x> <y> <z> | cam off            look at a cell instead of the player (the camera orbits that point)
//   yaw <rad> | pitch <rad> | dist <c>   the orbit the camera is held at, over the mouse and the environment
//   camfree <0|1>                        the camera may pass through walls (1) or is pulled in by them (0)
//   topdown <on|off> [dist]              the audit camera: straight above the character, north up
//   hour <h>                             the hour of the day/night cycle the world is lit at
//   key <scancode> <0|1>                 a key held down or let go, for the game's own controls
//   weapon <kind> [<ammo>]               the weapon in the player's hands on foot (0 the pistol, 100 the weapon's own
//                                        default count), for the aiming tests
//   wanted <points>                      the player's wanted points (600, 1600, 3000, 5000, 8000, 12000: one to six heads)
//   brief <key>                          a brief (the dialog in the HUD's bottom band) from the text table, for the
//                                        HUD layout tests (e.g. brief 2962)
//   board <model> [<door> [<driver>]]    a car beside the player and the player told to get into it by that door (0 left, 1
//                                        right), over a driver when <driver> is 1; `board out`: out of the car he is in
//   trains [board]                       the level's train carriages (model@cell) and `trains board` boards the
//                                        nearest one as the Enter key does, for the ride camera's tests
//   mouse <x> <y> <move|down|up|click|right|wheel> [n]  a mouse event at a point of the game's frame, for the menus
//   pick <u> <v>                         what the 3D view has under that point of the frame (u across, v down, 0..1)
//   env <name> [<value>]                 a switch of the 3D view set or cleared while the game runs, for a measurement
//                                        that turns one thing off and on in the same run
//   grips <on|off|refit|write <file>>    the player's hands on the gun measured, skin against mesh (tools/audit/gripcheck.py)
//   pose <on|off|write <file>>           the player's body and gun as drawn, to an OBJ (tools/audit/gunclear.py)
//   rebake                               the whole level baked again on the next frame
//   block <get|remove|lower|change|add|copy> <numbers>  a block of the map read, or changed as a mission script does it
//   bakesum                              sums of the baked level, to hold a patched one against a whole bake
//   shot <file.png>                      the next composed frame, answered once the file is written
//   vksky <file.png>                     the next 3D sky from the Vulkan backend (vk3d.cpp), same camera and values
//   vkworld <file.png>                   the next 3D world pass from the Vulkan backend (V1, docs-3d/VULKAN-3D.md)
//   glworld <file.png>                   the GL 3D target right after the world draw, the vkworld comparison picture
//   vkmodels <file.png>                  the next 3D world + model pass from the Vulkan backend (V2)
//   glmodels <file.png>                  the GL 3D target right after the model draw, the vkmodels comparison picture
//   vkreflect <file.png>                 the next water reflection target rendered by the Vulkan backend
//   vkpost <file.png>                    the next 3D world + models + post pass from the Vulkan backend (V4)
//   glpost <file.png>                    the GL post-processed picture right after the post draw, the vkpost reference
//   quit                                 exit the process
// The commands that only poke the environment (hour, topdown, cam, camfree) write it, so every path that already
// reads those variables - the 2D view's lighting included - sees them without a second copy of the logic.
void ApiCommand(const char* pCommand, char* pReply, int replySize)
{
    float a = 0.0f, b = 0.0f, c = 0.0f;
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mDrawPlayer : nullptr;
    Ped* pPed = pPlayer ? pPlayer->GetCameraModePed() : nullptr;
    Sprite* pSprite = pPed ? pPed->GetSprite() : nullptr;
    if (strcmp(pCommand, "shaders") == 0)
    {
        // Turn 1055: "ok opengl 23 built 0 failed; vulkan 14 built 0 failed", "bad ..." with the failed names.
        char line[2048];
        PortShader::TallyLine(line, sizeof(line));
        snprintf(pReply, static_cast<size_t>(replySize), "%s %s", PortShader::TallyFailed() ? "bad" : "ok", line);
        return;
    }
    if (strcmp(pCommand, "state") == 0)
    {
        const float px = pSprite ? ToF(pSprite->mXy.x) : 0.0f;
        const float py = pSprite ? ToF(pSprite->mXy.y) : 0.0f;
        const float pz = pSprite ? ToF(pSprite->mZpos) : 0.0f;
        // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): rot is the player's own facing, for the mouse aim's checks
        // reG2-3D (turn 858): view is the view the frame is drawn in (sTppOn: a train ride's top-down says 2d though the
        // 3D VIEW setting is on), ride 1 while the camera-mode ped is in a train
        snprintf(pReply, static_cast<size_t>(replySize),
                 "ok frame=%d view=%s renderer=%s pos=%.2f %.2f %.2f yaw=%.3f pitch=%.3f dist=%.2f camfree=%d topdown=%d fps=%u steps=%u rot=%d aim=%.2f ride=%d",
                 sFrameCounter, sTppOn ? "tpp" : "2d",
                 PortOptions3D::VulkanRenderer() ? "vulkan" : "opengl", px, py, pz, sYaw, sPitch, sDistance,
                 getenv("REG2_3D_NOCAMCOLLIDE") != nullptr ? 1 : 0,
                 getenv("REG2_3D_TOPDOWN3D") != nullptr ? 1 : 0, static_cast<unsigned>(PortFrameLoop::Fps()),
                 static_cast<unsigned>(PortFrameLoop::StepCount()), pSprite ? pSprite->mRotation.rValue : -1, sAimCam,
                 sRide ? 1 : 0);
        return;
    }
    if (sscanf(pCommand, "tp %f %f %f", &a, &b, &c) >= 2)
    {
        if (!pSprite)
        {
            snprintf(pReply, static_cast<size_t>(replySize), "err no player");
            return;
        }
        float z = 2.0f;
        if (sscanf(pCommand, "tp %f %f %f", &a, &b, &c) == 3)
        {
            z = c;
        }
        // Never the sprite alone while it is in the collision grid (turn 1046): the grid keeps a sprite in the rows of
        // the rect it was added with, and a sprite moved in place stayed in the rows of every place it had been (the
        // old `tp`), where cars went on hitting it; in a car the car's own physics put the sprite straight back.
        if (Car* pCar = pPed->get_car())
        {
            // The car with him in it, as a network game moves one (net::engine::MoveCar): out of the grid, moved, its
            // physics told, in again. Not one that is going away or carried: those are not in the grid.
            const s32 status = pCar->mDespawnStatus;
            if (status == car_despawn_status::despawning_5 || status == car_despawn_status::despawned_6 ||
                status == car_despawn_status::deactivated_7 || !pCar->mCarSprite)
            {
                snprintf(pReply, static_cast<size_t>(replySize), "err tp: the car is going away or carried");
                return;
            }
            Sprite* pCarSprite = pCar->mCarSprite;
            gSpriteGrid_1->RemoveFromRegionBuckets(pCarSprite);
            pCarSprite->set_xyz_lazy(Fix16(a), Fix16(b), Fix16(z));
            if (CarPhysics* pPhysics = pCar->mPhysics)
            {
                const Fix16 steer = pPhysics->mPointingAngRad; // SetSprite zeroes the steering
                pPhysics->SetSprite(pCarSprite);
                pPhysics->mPointingAngRad = steer;
            }
            gSpriteGrid_1->AddToRegionBuckets(pCarSprite);
        }
        else if (!pPed->mGameObject)
        {
            snprintf(pReply, static_cast<size_t>(replySize), "err no player");
            return;
        }
        else
        {
            // On foot the game's own teleport (the air rescue's, port/src/saveany.cpp): his next step takes the sprite
            // out of the grid, moves it and puts it in again
            pPed->mGameObject->Teleport(Fix16(a), Fix16(b), Fix16(z));
            // And the game's camera with him, as after a respawn in a network game (SnapCamera): it follows the ped's
            // own point (mCam, moved by his next step), and panned across the map to a far place for ten seconds or
            // so, during which the new place had no traffic, no pedestrians and no body of his
            if (pPlayer && pPed == pPlayer->mPlayerPed)
            {
                pPed->mCam.x = Fix16(a);
                pPed->mCam.y = Fix16(b);
                pPed->mCam.z = Fix16(z);
                pPlayer->mGameCamera.UpdateFollowPedCamera(pPed);
                pPlayer->mGameCamera.CommitPendingTarget();
                pPlayer->mGameCamera.ResetCameraSmoothing();
            }
        }
        if (gViewCamera)
        {
            const Fix16 fx(a), fy(b);
            gViewCamera->mCurPos.mX = fx;
            gViewCamera->mCurPos.mY = fy;
            gViewCamera->mPrevPos.mX = fx;
            gViewCamera->mPrevPos.mY = fy;
            gViewCamera->mTargetPos.mX = fx;
            gViewCamera->mTargetPos.mY = fy;
            gViewCamera->mPendingTargetPos.mX = fx;
            gViewCamera->mPendingTargetPos.mY = fy;
        }
        snprintf(pReply, static_cast<size_t>(replySize), "ok tp %.2f %.2f %.2f", a, b, z);
        return;
    }
    if (strncmp(pCommand, "view ", 5) == 0)
    {
        const char* pView = pCommand + 5;
        // PLAN-VR stage 1: `view eye` is the 3D view from the character's eyes, `view tpp` the chase camera again
        const bool eye = strncmp(pView, "eye", 3) == 0;
        const bool tpp = eye || strncmp(pView, "tpp", 3) == 0 || strncmp(pView, "3d", 2) == 0;
        const bool above = strncmp(pView, "top", 3) == 0;
        if (PortVR::Running() && (tpp || above)) // PLAN-VR (turn 1124): `view top` too
        {
            PortSettings::SetVrView(eye ? 0 : (above ? 2 : 1));
            snprintf(pReply, static_cast<size_t>(replySize), "ok view %d in the headset", PortSettings::VrView());
            return;
        }
        sEyeView = eye;
        sEyeDiveDir = 0;
        sEyeArrive = 1.0f;
        // Switched at once: the dive belongs to the V key, a script wants the frame it asked for.
        sSwoop = 1.0f;
        sSwoopDir = 0;
        sView3DOn = tpp ? 1 : 0;
        PortOptions3D::SetView3DEnabled(tpp);
        // reG2-3D (turn 858): a train ride keeps the top-down view: the setting is written, the frame stays top-down
        sTppOn = sView3DOn == 1 && !sRideTopDown && !sRide && !Broken3D();
        if (tpp)
        {
            sSnapYaw = true;
        }
        snprintf(pReply, static_cast<size_t>(replySize), "ok view %s", sTppOn ? "tpp" : "2d");
        return;
    }
    if (sscanf(pCommand, "cam %f %f %f", &a, &b, &c) == 3)
    {
        char text[96];
        snprintf(text, sizeof(text), "%g,%g,%g", a, b, c);
        ApiSetEnv("REG2_3D_CAMAT", text);
        snprintf(pReply, static_cast<size_t>(replySize), "ok cam %s", text);
        return;
    }
    if (strcmp(pCommand, "cam off") == 0)
    {
        ApiSetEnv("REG2_3D_CAMAT", nullptr);
        snprintf(pReply, static_cast<size_t>(replySize), "ok cam off");
        return;
    }
    if (strncmp(pCommand, "camfree ", 8) == 0)
    {
        if (atoi(pCommand + 8) != 0)
        {
            ApiSetEnv("REG2_3D_NOCAMCOLLIDE", "1");
        }
        else
        {
            ApiSetEnv("REG2_3D_NOCAMCOLLIDE", nullptr);
        }
        snprintf(pReply, static_cast<size_t>(replySize), "ok camfree %d", atoi(pCommand + 8) != 0 ? 1 : 0);
        return;
    }
    if (strncmp(pCommand, "topdown ", 8) == 0)
    {
        const char* pRest = pCommand + 8;
        if (strncmp(pRest, "off", 3) == 0)
        {
            ApiSetEnv("REG2_3D_TOPDOWN3D", nullptr);
            ApiSetEnv("REG2_3D_TOPDOWNDIST", nullptr);
            snprintf(pReply, static_cast<size_t>(replySize), "ok topdown off");
            return;
        }
        ApiSetEnv("REG2_3D_TOPDOWN3D", "1");
        float dist = 0.0f;
        if (sscanf(pRest, "on %f", &dist) == 1 || sscanf(pRest, "%f", &dist) == 1)
        {
            char text[32];
            snprintf(text, sizeof(text), "%g", dist);
            ApiSetEnv("REG2_3D_TOPDOWNDIST", text);
        }
        else
        {
            ApiSetEnv("REG2_3D_TOPDOWNDIST", nullptr);
        }
        const char* pDown = getenv("REG2_3D_TOPDOWNDIST");
        snprintf(pReply, static_cast<size_t>(replySize), "ok topdown on %s", pDown ? pDown : "tilted");
        return;
    }
    if (float at[2]; sscanf(pCommand, "waypoint %f %f", &at[0], &at[1]) == 2)
    {
        PortRadar3D::SetWaypoint(at[0], at[1]);
        snprintf(pReply, replySize, "ok waypoint %.1f %.1f", at[0], at[1]);
        return;
    }
    if (strncmp(pCommand, "hour ", 5) == 0)
    {
        ApiSetEnv("REG2_3D_HOUR", pCommand + 5);
        snprintf(pReply, static_cast<size_t>(replySize), "ok hour %s", pCommand + 5);
        return;
    }
    // rebake: the world is baked again on the next frame, as after a script's change of a block (a building blown up
    // in a mission); the log's [stream] and [render3d] build lines say what that frame cost. All of it: what a real
    // change does is `block`, below.
    if (strcmp(pCommand, "rebake") == 0)
    {
        sWholeBake = true;
        sBakedEdits = ~sBakedEdits;
        snprintf(pReply, static_cast<size_t>(replySize), "ok rebake");
        return;
    }
    // joints on | off | write <path>: every pose from now on is measured against the ranges of joint_limits.hpp; the table.
    if (strncmp(pCommand, "joints ", 7) == 0)
    {
        const bool write = strncmp(pCommand + 7, "write ", 6) == 0;
        if (!write)
        {
            PortModels3DDraw::WatchJoints(strcmp(pCommand + 7, "on") == 0);
        }
        snprintf(pReply, static_cast<size_t>(replySize), "%s", !write || PortModels3DDraw::WriteJoints(pCommand + 13) ? "ok joints" : "err joints: cannot write");
        return;
    }
    // grips on | off | refit | write <path>: the hands on the gun of the body seen last, as tools/audit/gripcheck.py reads them.
    if (strncmp(pCommand, "grips ", 6) == 0)
    {
        bool good = true;
        if (strncmp(pCommand + 6, "write ", 6) == 0)
        {
            good = PortModels3DDraw::WriteGrips(pCommand + 12);
        }
        else if (strcmp(pCommand + 6, "refit") == 0)
        {
            PortModels3DDraw::RefitGrips();
        }
        else
        {
            PortModels3DDraw::WatchGrips(strcmp(pCommand + 6, "on") == 0);
        }
        snprintf(pReply, static_cast<size_t>(replySize), "%s", good ? "ok grips" : "err grips: nothing to write");
        return;
    }
    // pose on | off | write <path>: the player's body and his gun as they are posed, an OBJ file (tools/audit/gunclear.py).
    if (strncmp(pCommand, "pose ", 5) == 0)
    {
        bool good = true;
        if (strncmp(pCommand + 5, "write ", 6) == 0)
        {
            good = PortModels3DDraw::WritePose(pCommand + 11);
        }
        else
        {
            PortModels3DDraw::WatchPose(strcmp(pCommand + 5, "on") == 0);
        }
        snprintf(pReply, static_cast<size_t>(replySize), "%s", good ? "ok pose" : "err pose: nothing to write");
        return;
    }
    // bakesum: sums over all the bake made; a level patched by `block` and the same after `rebake` must agree.
    if (strcmp(pCommand, "bakesum") == 0)
    {
        PortWorld3D::DescribeBake(pReply, static_cast<size_t>(replySize));
        return;
    }
    // block get x y z | remove x y z <drop 0|1> | lower x0 x1 y0 y1 | change x y z <what 1..7> <value> | add x y z |
    // copy x y z fromx fromy fromz: the blocks of the map, changed by the functions the mission scripts change them with
    // (Map_0x370: REMOVE_BLOCK, LOWER_LEVEL, CHANGE_BLOCK, ADD_NEW_BLOCK; `copy` adds a block that is like another).
    if (strncmp(pCommand, "block ", 6) == 0 && gMap_0x370)
    {
        char what[16] = "";
        int v[6] = {0, 0, 0, 0, 0, 0};
        const int got = sscanf(pCommand + 6, "%15s %i %i %i %i %i %i", what, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) - 1;
        // The game keeps 100 changed columns and looks no further.
        const bool room = gMap_0x370->mObj.mMaxIdx < 90;
        const gmp_block_info* pBlock = got >= 3 ? BlockOrNull(v[0], v[1], v[2]) : nullptr;
        bool done = false;
        if (strcmp(what, "get") == 0 && got == 3)
        {
            if (!pBlock)
            {
                snprintf(pReply, static_cast<size_t>(replySize), "ok block none");
                return;
            }
            snprintf(pReply, static_cast<size_t>(replySize),
                     "ok block left %04x right %04x top %04x bottom %04x lid %04x arrows %02x slope %02x", pBlock->mLeft,
                     pBlock->mRight, pBlock->mTop, pBlock->mBottom, pBlock->mLid, pBlock->mArrows, pBlock->mSlopeType);
            return;
        }
        if (strcmp(what, "remove") == 0 && got == 4 && room)
        {
            gMap_0x370->RemoveBlock(v[0], v[1], v[2], static_cast<char_type>(v[3]));
            done = true;
        }
        else if (strcmp(what, "lower") == 0 && got == 4 && room)
        {
            gMap_0x370->LowerLevel(v[0], v[1], v[2], v[3]);
            done = true;
        }
        else if (strcmp(what, "change") == 0 && got == 5 && pBlock && room)
        {
            gMap_0x370->ChangeBlock(v[0], v[1], v[2], v[3], static_cast<u16>(v[4]));
            done = true;
        }
        else if (strcmp(what, "add") == 0 && got == 3 && room)
        {
            gmp_block_info block;
            block.init();
            gMap_0x370->AddNewBlock(v[0], v[1], v[2], &block);
            done = true;
        }
        else if (strcmp(what, "copy") == 0 && got == 6 && BlockOrNull(v[3], v[4], v[5]) && room)
        {
            gmp_block_info block = *BlockOrNull(v[3], v[4], v[5]);
            gMap_0x370->AddNewBlock(v[0], v[1], v[2], &block);
            done = true;
        }
        snprintf(pReply, static_cast<size_t>(replySize), done ? "ok block %s, %d columns" : "err block %s, %d columns", what,
                 static_cast<int>(gMap_0x370->mObj.mMaxIdx));
        return;
    }
    if (sscanf(pCommand, "yaw %f", &a) == 1 || sscanf(pCommand, "pitch %f", &a) == 1 ||
        sscanf(pCommand, "dist %f", &a) == 1)
    {
        if (!sApiCamera)
        {
            sApiCamera = true;
            sApiYaw = sYaw;
            sApiPitch = sPitch;
            sApiDistance = sDistance;
            sApiWasPitch = sPitch;
            sApiWasDistance = sDistance;
        }
        if (pCommand[0] == 'y')
        {
            sApiYaw = a;
        }
        else if (pCommand[0] == 'p')
        {
            sApiPitch = a;
        }
        else
        {
            sApiDistance = a;
        }
        snprintf(pReply, static_cast<size_t>(replySize), "ok camera %.3f %.3f %.2f", sApiYaw, sApiPitch,
                 sApiDistance);
        return;
    }
    if (strcmp(pCommand, "camera auto") == 0 || strcmp(pCommand, "camera off") == 0)
    {
        if (sApiCamera)
        {
            // The player's own view again: the pitch and the boom the script took over, behind his back. They stayed
            // at the script's last values (a boom of 35 cells after a panorama).
            sPitch = sApiWasPitch;
            sDistance = sApiWasDistance;
            sSnapYaw = true;
        }
        sApiCamera = false;
        snprintf(pReply, static_cast<size_t>(replySize), "ok camera auto");
        return;
    }
    {
        int scanCode = 0, down = 0;
        if (sscanf(pCommand, "key %i %i", &scanCode, &down) == 2)
        {
            port_PushKey(static_cast<unsigned>(scanCode), down != 0);
            snprintf(pReply, static_cast<size_t>(replySize), "ok key %d %d", scanCode, down);
            return;
        }
    }
    {
        // A virtual gamepad's button or axis (test_input.cpp): `pad a 1`, `pad righttrigger 0.5`, `pad lefty -1`
        char name[32] = "";
        if (sscanf(pCommand, "pad %31s %f", name, &a) == 2)
        {
            snprintf(pReply, static_cast<size_t>(replySize), "%s pad %s %.2f", port_TestPad(name, a) ? "ok" : "err", name, a);
            return;
        }
    }
    {
        // The weapon of the car he drives: `carweapon 18 99` gives it one (weapon_type: 16 oil, 17 mines, 18 machine
        // guns), `carweapon` alone says which one ATTACK fires and its ammo
        int kind = 0, ammo = 0;
        const int n = sscanf(pCommand, "carweapon %i %i", &kind, &ammo);
        if (n == 2 || strcmp(pCommand, "carweapon") == 0)
        {
            Car* pCar = pPed ? pPed->get_car() : nullptr;
            if (!pCar || (n == 2 && (kind < weapon_type::car_bomb || kind > weapon_type::army_gun_jeep)))
            {
                snprintf(pReply, static_cast<size_t>(replySize), "err carweapon: not in a car, or not a car's weapon");
                return;
            }
            if (n == 2)
            {
                gWeapon_8->add_car_weapon(kind, static_cast<u8>(ammo), pCar);
            }
            const Weapon* pWeapon = pPlayer->mCurrWeaponIdx >= 0 ? pPlayer->mWeapons[pPlayer->mCurrWeaponIdx] : nullptr;
            snprintf(pReply, static_cast<size_t>(replySize), "ok carweapon %d ammo %d", pPlayer->mCurrWeaponIdx,
                     pWeapon ? pWeapon->mAmmo : 0);
            return;
        }
    }
    {
        // reG2-3D (turn 831): the weapon in the player's hands, for the aiming tests (0 the pistol); ammo 100 is the
        // weapon's own default count
        int kind = 0, ammo = 100;
        if (sscanf(pCommand, "weapon %i %i", &kind, &ammo) >= 1)
        {
            if (!pPlayer || !pPed || pPed->get_car())
            {
                snprintf(pReply, static_cast<size_t>(replySize), "err no player on foot");
                return;
            }
            const bool given = pPed->AddWeaponWithAmmo(kind, static_cast<char_type>(ammo));
            if (pPlayer->mCurrWeaponIdx != kind && kind >= 0 && kind < 15 && pPlayer->mWeapons[kind] && pPlayer->mWeapons[kind]->HasAmmo())
            {
                pPlayer->mCurrWeaponIdx = kind; // the game itself changes only from empty hands
            }
            snprintf(pReply, static_cast<size_t>(replySize), "ok weapon %d %d", kind, given ? 1 : 0);
            return;
        }
    }
    if (strcmp(pCommand, "ammo") == 0 && pPlayer)
    {
        // The weapons he has and their rounds.
        int at = snprintf(pReply, static_cast<size_t>(replySize), "ok ammo in hand %d:", static_cast<int>(pPlayer->mCurrWeaponIdx));
        for (int i = 0; i < 28 && at < replySize - 16; i++)
        {
            const Weapon* pWeapon = pPlayer->mWeapons[i];
            if (pWeapon && pWeapon->HasAmmo())
            {
                at += snprintf(pReply + at, static_cast<size_t>(replySize - at), " %d=%d", i, pWeapon->is_infinite_ammo() ? -1 : pWeapon->get_ammo());
            }
        }
        return;
    }
    {
        // Turn 1158: `cardamage <n>`: the damage of the car he sits in, 0 to 32000: it smokes from 16000, burns from 25000.
        int damage = 0;
        if (sscanf(pCommand, "cardamage %i", &damage) == 1)
        {
            Car* pCar = pPed ? pPed->get_car() : nullptr;
            if (pCar)
            {
                pCar->mDamage = static_cast<decltype(pCar->mDamage)>(damage);
                const Fix16_Point nowhere(Fix16(0), Fix16(0));
                pCar->AccumulateDamage(1, &nowhere); // the fire starts with a knock
            }
            snprintf(pReply, static_cast<size_t>(replySize), pCar ? "ok cardamage" : "err no car");
            return;
        }
    }
    {
        // Turn 1145: `score 1000 <ahead>`: the game's popup of points that many cells before the camera (0: given for
        // the player himself or his car), `blast <ahead>`: a car's explosion there.
        int points = 0;
        float ahead = 2.0f;
        // Turn 1167: `blood <ahead>` a shot's burst of blood, `flames <ahead>` a fire on the road.
        const bool score = sscanf(pCommand, "score %i %f", &points, &ahead) >= 1;
        const bool blood = !score && sscanf(pCommand, "blood %f", &ahead) == 1, flames = !score && sscanf(pCommand, "flames %f", &ahead) == 1;
        if (score || blood || flames || sscanf(pCommand, "blast %f", &ahead) == 1)
        {
            const PortPass3D::Camera camera = PortPass3D::GetCamera();
            const float flat = fmaxf(hypotf(camera.mFwd.mX, camera.mFwd.mY), 0.01f);
            const bool own = ahead == 0.0f && pSprite;
            const float x = own ? ToF(pSprite->mXy.x) : camera.mEye.mX + camera.mFwd.mX / flat * ahead;
            const float y = own ? ToF(pSprite->mXy.y) : camera.mEye.mY + camera.mFwd.mY / flat * ahead;
            const float z = pSprite ? ToF(pSprite->mZpos) : camera.mEye.mZ;
            if (score && gExplodingScorePool)
            {
                gExplodingScorePool->PushScore(Fix16(x), Fix16(y), Fix16(z), static_cast<u32>(points));
            }
            else if (blood && gParticle_8)
            {
                gParticle_8->EmitBloodBurst(Fix16(x), Fix16(y), Fix16(z), pSprite ? pSprite->mRotation : Ang16(0));
            }
            else if (!score)
            {
                gObject_5C->CreateExplosion(Fix16(x), Fix16(y), Fix16(z), Ang16(0), flames ? explosion_type::fire_3 : explosion_type::large_20, 0);
            }
            snprintf(pReply, static_cast<size_t>(replySize), "ok %s %.2f %.2f %.2f", score ? "score" : "blast", x, y, z);
            return;
        }
    }
    {
        // The culling against a software picture of the same view (PortWorld3D::CullAudit): no frame has to be drawn.
        float eye[3], yaw = 0.0f, pitch = 0.0f;
        if (sscanf(pCommand, "cullaudit %f %f %f %f %f", &eye[0], &eye[1], &eye[2], &yaw, &pitch) == 5)
        {
            PortWorld3D::CullAuditResult r;
            const float tanY = tanf(kFieldOfView * 0.5f);
            const int lost = PortWorld3D::CullAudit(eye, yaw, pitch, tanY * 16.0f / 9.0f, tanY, &r);
            snprintf(pReply, static_cast<size_t>(replySize), "%s cullaudit %d cluster %d view %d occlusion %d drawn %d occluded %d empty %d",
                     lost < 0 ? "err (REG2_3D_CULLAUDIT=1)" : "ok", lost, r.mLost[0], r.mLost[1], r.mLost[2], r.mDrawn, r.mOccluded, r.mEmptyBelow);
            return;
        }
    }
#if defined(GTA2_TOUCH_CONTROLS)
    {
        // A finger on the screen, as the window's pump hands it over: x and y are shares of the window, 0 to 1.
        int id = 0;
        char action[8] = "";
        if (sscanf(pCommand, "touch %i %7s %f %f", &id, action, &a, &b) == 4)
        {
            SDL_Event e;
            SDL_zero(e);
            e.type = strcmp(action, "down") == 0 ? SDL_EVENT_FINGER_DOWN
                                                 : (strcmp(action, "up") == 0 ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION);
            e.tfinger.fingerID = static_cast<SDL_FingerID>(id);
            e.tfinger.x = a;
            e.tfinger.y = b;
            const bool taken = PortTouch::Event(e);
            snprintf(pReply, static_cast<size_t>(replySize), "ok touch %d", taken ? 1 : 0);
            return;
        }
    }
#endif
    {
        // A car in front of the player on foot (the mod menu's SPAWN VEHICLE), for the driving views' tests: the Enter key
        // gets him in, and `tp` then moves the car with him in it.
        int model = 0;
        if (sscanf(pCommand, "car %i", &model) == 1)
        {
            snprintf(pReply, static_cast<size_t>(replySize), "%s", PortModMenu::SpawnCar(model, -1) ? "ok car" : "err car");
            return;
        }
    }
    {
        // The player's wanted points (cop_level_ped_enum: 600, 1600, 3000, 5000, 8000, 12000 for one to six heads), for
        // the crews each of them calls out.
        int points = 0;
        if (strcmp(pCommand, "people") == 0) // turn 1119: who is about, the nearest first ones of the list
        {
            int used = snprintf(pReply, static_cast<size_t>(replySize), "ok");
            for (int i = 0; i < sPeopleSeen && used > 0 && used < replySize - 96; i++)
            {
                const Ped* pBody = sPeople[i].mPed;
                const Sprite* pAt = pBody->IsActive() && pBody->mGameObject ? pBody->GetSprite() : nullptr;
                if (pAt)
                {
                    used += snprintf(pReply + used, static_cast<size_t>(replySize - used), " %u:%.2f,%.2f,%.2f,%d,t%d,r%d,o%d/%d,s%d/%d,h%d", pBody->mId, ToF(pAt->mXy.x),
                                     ToF(pAt->mXy.y), ToF(pAt->mZpos), pBody->mGameObject->mRotation.rValue, pBody->mPedType, pBody->mThreatReaction,
                                     pBody->mObjective, pBody->mInternalObjective, pBody->mPedState1, pBody->mPedState2, pBody->get_health());
                }
            }
            return;
        }
        if (strncmp(pCommand, "knock ", 6) == 0) // turn 1172: the player off his feet, as a blow puts him
        {
            Ped* pPed = gGame_0x40 && gGame_0x40->mDrawPlayer ? gGame_0x40->mDrawPlayer->GetCameraModePed() : nullptr;
            Char* pBody = pPed && !pPed->get_car() ? pPed->mGameObject : nullptr;
            if (pBody)
            {
                pPed->ChangeNextPedState1(ped_state_1::immobilized_8);
                pPed->ChangeNextPedState2(ped_state_2::lying_on_floor_22);
                pBody->mCharState = strcmp(pCommand + 6, "behind") == 0 ? static_cast<decltype(pBody->mCharState)>(34) : static_cast<decltype(pBody->mCharState)>(33); // Hit_From_Behind, Hit_From_Front
                pBody->mStateInitPending = true;
            }
            snprintf(pReply, static_cast<size_t>(replySize), "%s", pBody ? "ok knock" : "err knock: no player on his feet");
            return;
        }
        int respect[3];
        if (sscanf(pCommand, "respect %d %d %d", &respect[0], &respect[1], &respect[2]) == 3) // turn 1121: the district's gangs, in order
        {
            Player* pLocal = gGame_0x40 ? gGame_0x40->mLocalPlayer : nullptr;
            int i = 0;
            for (Gang* pGang = pLocal && gGangPool_CA8 ? gGangPool_CA8->FirstGang() : nullptr; pGang; pGang = gGangPool_CA8->NextGang())
            {
                if (i < 3 && pGang->mArrowColour >= 1 && pGang->mArrowColour <= 7)
                {
                    pGang->SetRespect(pLocal->get_idx(), static_cast<char_type>(respect[i++]));
                }
            }
            snprintf(pReply, static_cast<size_t>(replySize), i ? "ok respect" : "err respect: no gangs");
            return;
        }
        if (sscanf(pCommand, "wanted %d", &points) == 1)
        {
            Ped* pPed = gGame_0x40 && gGame_0x40->mDrawPlayer ? gGame_0x40->mDrawPlayer->GetCameraModePed() : nullptr;
            if (pPed)
            {
                pPed->set_wanted_level(static_cast<u16>(points));
            }
            snprintf(pReply, static_cast<size_t>(replySize), "%s", pPed ? "ok wanted" : "err wanted: no player");
            return;
        }
    }
    {
        // reG2-3D (turn 843): a brief (the dialog in the HUD's bottom band) from the text table, for the layout tests
        char key[16] = "";
        if (sscanf(pCommand, "brief %15s", key) == 1)
        {
            if (!gHud_2B00 || !gText_0x14 || !gText_0x14->TKeyExists(key))
            {
                snprintf(pReply, static_cast<size_t>(replySize), "err no such brief: %s", key);
                return;
            }
            gHud_2B00->mBrief.SetHudBrief(1, key);
            snprintf(pReply, static_cast<size_t>(replySize), "ok brief %s", key);
            return;
        }
    }
    {
        // The way into a car and out of it, for the tests of its animations: the objectives the Enter key sets.
        int model = 0, door = 0, driver = 0;
        if (strcmp(pCommand, "board out") == 0)
        {
            const bool in = pPed && pPed->get_car();
            if (in)
            {
                pPed->SetObjective(objectives_enum::leave_car_36);
                pPed->SetTargetObjectiveCar(pPed->get_car());
            }
            snprintf(pReply, static_cast<size_t>(replySize), "%s", in ? "ok board out" : "err board: in no car");
            return;
        }
        if (sscanf(pCommand, "board %d %d %d", &model, &door, &driver) >= 1)
        {
            Car* pNew = pPed && pSprite && !pPed->get_car() && gCarManager_6C
                            ? gCarManager_6C->SpawnCarAtCorrectZ(pSprite->mXy.x, pSprite->mXy.y - Fix16(1.1f), Ang16(360), model)
                            : nullptr;
            if (pNew)
            {
                if (driver)
                {
                    gPedManager->SpawnDriver(pNew);
                }
                pPed->SetObjective2(objectives_enum::no_obj_0);
                pPed->SetObjective(objectives_enum::enter_car_as_driver_35);
                pPed->SetTargetObjectiveCar(pNew);
                pPed->set_enter_car_as_passenger(0);
                pPed->set_target_car_door(static_cast<u8>(door));
            }
            snprintf(pReply, static_cast<size_t>(replySize), "%s board %d door %d", pNew ? "ok" : "err", model, door);
            return;
        }
    }
    {
        // reG2-3D (turn 858): the level's train carriages (model@cell), and `trains board` boards the nearest one with
        // the objective the Enter key sets (the ped has to stand within four cells of it), for the ride camera's tests
        if (strcmp(pCommand, "trains") == 0 || strncmp(pCommand, "trains ", 7) == 0)
        {
            const bool board = strncmp(pCommand, "trains ", 7) == 0 && strncmp(pCommand + 7, "board", 5) == 0;
            Car* pNearest = nullptr;
            f32 nearest = 1.0e9f;
            s32 count = 0;
            char list[384] = "";
            s32 len = 0;
            if (gPublicTransport_181C && pSprite)
            {
                const f32 px = ToF(pSprite->mXy.x), py = ToF(pSprite->mXy.y);
                for (s32 i = 0; i < 10; i++)
                {
                    const Train& train = gPublicTransport_181C->mTrainArray[i];
                    for (s32 j = 0; j <= train.mWagonCount && j < 11; j++)
                    {
                        Car* pCar = train.mCarriages[j];
                        if (!pCar || !pCar->mCarSprite)
                        {
                            continue;
                        }
                        const f32 cx = ToF(pCar->mCarSprite->mXy.x), cy = ToF(pCar->mCarSprite->mXy.y);
                        const f32 d = fabsf(cx - px) + fabsf(cy - py);
                        count++;
                        if (len < static_cast<s32>(sizeof(list)) - 24)
                        {
                            len += snprintf(list + len, sizeof(list) - static_cast<size_t>(len), " %d@%.1f,%.1f",
                                            pCar->mCarInfoIdx, cx, cy);
                        }
                        if (d < nearest)
                        {
                            nearest = d;
                            pNearest = pCar;
                        }
                    }
                }
            }
            if (board)
            {
                if (!pPed || pPed->get_car() || !pNearest)
                {
                    snprintf(pReply, static_cast<size_t>(replySize), "err trains board: %s%s", pPed && pPed->get_car()
                                 ? "already in a car" : "none",
                             pPed && pPed->get_car() ? "" : " (a train)");
                    return;
                }
                pPed->SetObjective2(objectives_enum::no_obj_0);
                pPed->SetObjective(objectives_enum::enter_train_37);
                pPed->SetTargetObjectiveCar(pNearest);
                pPed->set_enter_car_as_passenger(0);
                pPed->set_target_car_door(0);
                LogLine("[trains] board: objective %d status %d state %d/%d car %d\n", pPed->get_objective(),
                        pPed->GetObjectiveStatus(), pPed->GetPedState(), pPed->GetPedState2(),
                        pPed->get_target_objective_car() == pNearest ? 1 : 0);
            }
            snprintf(pReply, static_cast<size_t>(replySize), "ok trains %d near %.1f%s%s", count, nearest < 1.0e8f ? nearest : -1.0f,
                     board ? " board" : "", list);
            return;
        }
    }
    {
        // A mouse event at a point of the game's frame, for the menus and the map: the events the window's pump would
        // hand port_OnInputEvent, so a script drives the pause menu's tabs, rows, sliders and map as a player does.
        float mx = 0.0f, my = 0.0f;
        char action[16] = "";
        int arg = 0;
        if (sscanf(pCommand, "mouse %f %f %15s %i", &mx, &my, action, &arg) >= 3)
        {
            int winW = 0, winH = 0, frameW = 0, frameH = 0;
            if (SDL_Window* pWindow = port_MainSDLWindow())
            {
                SDL_GetWindowSize(pWindow, &winW, &winH);
            }
            port_FrameSize(&frameW, &frameH);
            // The frame is centred in the window at its aspect ratio (GLRenderer::Present, mouse.cpp's port_MousePos).
            const float scale = winW > 0 && winH > 0 && frameW > 0 && frameH > 0
                                    ? fminf(static_cast<float>(winW) / frameW, static_cast<float>(winH) / frameH)
                                    : 1.0f;
            const float wx = (winW - frameW * scale) / 2 + mx * scale;
            const float wy = (winH - frameH * scale) / 2 + my * scale;
            auto send = [&](Uint32 type, int button, int notches) {
                SDL_Event e;
                SDL_zero(e);
                e.type = type;
                if (type == SDL_EVENT_MOUSE_MOTION)
                {
                    e.motion.x = wx;
                    e.motion.y = wy;
                    e.motion.xrel = 1;
                    e.motion.yrel = 1;
                }
                else if (type == SDL_EVENT_MOUSE_WHEEL)
                {
                    e.wheel.y = static_cast<float>(notches);
                }
                else
                {
                    e.button.x = wx;
                    e.button.y = wy;
                    e.button.button = button;
                    e.button.clicks = 1;
                }
                port_OnInputEvent(e);
            };
            // reG2-3D (turn 775): rdown/rup hold and release the right button (the 3D view's zoom).
            const int button = strcmp(action, "right") == 0 || strcmp(action, "rdown") == 0 || strcmp(action, "rup") == 0
                                   ? SDL_BUTTON_RIGHT
                                   : SDL_BUTTON_LEFT;
            send(SDL_EVENT_MOUSE_MOTION, 0, 0);
            if (strcmp(action, "wheel") == 0)
            {
                send(SDL_EVENT_MOUSE_WHEEL, 0, arg ? arg : 1);
            }
            else if (strcmp(action, "down") == 0 || strcmp(action, "rdown") == 0)
            {
                send(SDL_EVENT_MOUSE_BUTTON_DOWN, button, 0);
            }
            else if (strcmp(action, "up") == 0 || strcmp(action, "rup") == 0)
            {
                send(SDL_EVENT_MOUSE_BUTTON_UP, button, 0);
            }
            else if (strcmp(action, "click") == 0 || strcmp(action, "right") == 0)
            {
                send(SDL_EVENT_MOUSE_BUTTON_DOWN, button, 0);
                send(SDL_EVENT_MOUSE_BUTTON_UP, button, 0);
            }
            else if (strcmp(action, "move") != 0)
            {
                snprintf(pReply, static_cast<size_t>(replySize),
                         "err mouse action: move, down, up, click, right, rdown, rup, wheel");
                return;
            }
            snprintf(pReply, static_cast<size_t>(replySize), "ok mouse %.1f %.1f %s", mx, my, action);
            return;
        }
    }
    if (strcmp(pCommand, "aim") == 0)
    {
        // reG2-3D (turn 775): what the 3D view's aim assist has locked: the body's class and its world and screen
        // points, so a test can read the lock instead of a screenshot having to be looked at.
        float tx = 0.0f, ty = 0.0f, tz = 0.0f, sx = 0.0f, sy = 0.0f;
        if (TppAimTarget(&tx, &ty, &tz, &sx, &sy))
        {
            snprintf(pReply, static_cast<size_t>(replySize), "ok aim class %d pos %.2f %.2f %.2f screen %.1f %.1f yaw %.3f",
                     sAimLockClass, tx, ty, tz, sx, sy, TppAimYaw());
        }
        else
        {
            snprintf(pReply, static_cast<size_t>(replySize), "ok aim none yaw %.3f", TppAimYaw());
        }
        return;
    }
    if (sscanf(pCommand, "pick %f %f", &a, &b) == 2)
    {
        // What the 3D view has under a point of the frame: the numbers the debug reticle shows, so a script can ask
        // "what is this pixel" instead of a screenshot having to be read by eye. u across, v down, both 0..1.
        PortWorld3D::PickResult hit = {};
        if (PortWorld3D::PickAt(a, b, &hit) && hit.mHit)
        {
            snprintf(pReply, static_cast<size_t>(replySize),
                     "ok pick %.2f %.2f %.2f cell %.0f %.0f lvl %.0f normal %.2f %.2f %.2f tile %d cutout %d", hit.mPoint[0],
                     hit.mPoint[1], hit.mPoint[2], floorf(hit.mPoint[0]), floorf(hit.mPoint[1]),
                     floorf(hit.mPoint[2]), hit.mNormal[0], hit.mNormal[1], hit.mNormal[2], hit.mTileNumber,
                     hit.mAlpha ? 1 : 0);
        }
        else
        {
            snprintf(pReply, static_cast<size_t>(replySize), "ok pick none");
        }
        return;
    }
    if (strncmp(pCommand, "shot ", 5) == 0)
    {
        PortTestApi::RequestShot(pCommand + 5);
        pReply[0] = 0;  // answered when the frame is written (PortPass3D::DumpFullFrame)
        return;
    }
    if (strncmp(pCommand, "vksky ", 6) == 0)
    {
#if defined(REG2_VK3D)
        // The 3D view's sky through the Vulkan backend (vk3d.cpp): the same camera and values as the GL sky, so the
        // two pictures can be compared (docs-3d/VULKAN-3D.md).
        PortTestApi::RequestVkSky(pCommand + 6);
        pReply[0] = 0;  // answered when the Vulkan sky is written
#else
        snprintf(pReply, static_cast<size_t>(replySize), "err vksky: this build has no Vulkan backend");
#endif
        return;
    }
    if (strncmp(pCommand, "vkworld ", 8) == 0)
    {
#if defined(REG2_VK3D)
        // The Vulkan world pass (V1): the same camera, sky and lighting the GL world draw is handed this frame.
        PortTestApi::RequestVkWorld(pCommand + 8);
        pReply[0] = 0;  // answered when the Vulkan world is written
#else
        snprintf(pReply, static_cast<size_t>(replySize), "err vkworld: this build has no Vulkan backend");
#endif
        return;
    }
    if (strncmp(pCommand, "glworld ", 8) == 0)
    {
        // The GL 3D target right after the world draw: the reference the Vulkan world pass is compared against.
        PortTestApi::RequestGlWorld(pCommand + 8);
        pReply[0] = 0;  // answered when the picture is written
        return;
    }
    if (strncmp(pCommand, "vkmodels ", 9) == 0)
    {
#if defined(REG2_VK3D)
        // The Vulkan world + model pass (V2): the same models, materials and bones the GL model pass draws.
        PortTestApi::RequestVkModels(pCommand + 9);
        pReply[0] = 0;  // answered when the Vulkan picture is written
#else
        snprintf(pReply, static_cast<size_t>(replySize), "err vkmodels: this build has no Vulkan backend");
#endif
        return;
    }
    if (strncmp(pCommand, "glmodels ", 9) == 0)
    {
        // The GL 3D target right after the model draw: the reference the Vulkan model pass is compared against.
        PortTestApi::RequestGlModels(pCommand + 9);
        pReply[0] = 0;  // answered when the picture is written
        return;
    }
    if (strncmp(pCommand, "vkreflect ", 10) == 0)
    {
#if defined(REG2_VK3D)
        // The water mirror target through the Vulkan backend (the reference is REG2_3D_REFLECTIONSHOT).
        PortTestApi::RequestVkReflect(pCommand + 10);
        pReply[0] = 0;  // answered when the Vulkan picture is written
#else
        snprintf(pReply, static_cast<size_t>(replySize), "err vkreflect: this build has no Vulkan backend");
#endif
        return;
    }
    if (strncmp(pCommand, "vkpost ", 7) == 0)
    {
#if defined(REG2_VK3D)
        // The Vulkan world + models + post pass (V4); the reference is the GL post target (`glpost`).
        PortTestApi::RequestVkPost(pCommand + 7);
        pReply[0] = 0;  // answered when the Vulkan picture is written
#else
        snprintf(pReply, static_cast<size_t>(replySize), "err vkpost: this build has no Vulkan backend");
#endif
        return;
    }
    if (strncmp(pCommand, "glpost ", 7) == 0)
    {
        // The GL post-processed picture (the game's own target right after the post draw, before the HUD).
        PortTestApi::RequestGlPost(pCommand + 7);
        pReply[0] = 0;  // answered when the picture is written
        return;
    }
    {
        char name[64];
        int consumed = 0;
        if (sscanf(pCommand, "env %63s%n", name, &consumed) == 1)
        {
            const char* pValue = pCommand + consumed;
            while (*pValue == ' ')
            {
                pValue++;
            }
            ApiSetEnv(name, *pValue ? pValue : nullptr);
            snprintf(pReply, static_cast<size_t>(replySize), "ok env %s %s", name, *pValue ? pValue : "(unset)");
            return;
        }
    }
    if (strcmp(pCommand, "quit") == 0)
    {
        fprintf(stderr, "[testapi] quit\n");
        PortTestApi::Reply("ok quit");
        SDL_Delay(120);  // the worker thread's turn to write the answer out before the process goes
        ExitNow(0);
    }
    snprintf(pReply, static_cast<size_t>(replySize), "err unknown command: %s", pCommand);
}

// True when a sphere can touch what the camera sees: in front of the near plane and inside the view cone expanded by
// the sphere's radius. Conservative on purpose — a light that just misses the test is simply drawn as before.
bool SphereInCameraView(const PortPass3D::Camera& cam, const PortPass3D::Vec3& centre, float radius)
{
    const float dx = centre.mX - cam.mEye.mX;
    const float dy = centre.mY - cam.mEye.mY;
    const float dz = centre.mZ - cam.mEye.mZ;
    const float z = dx * cam.mFwd.mX + dy * cam.mFwd.mY + dz * cam.mFwd.mZ;
    if (z < -radius)
    {
        return false;
    }
    const float x = dx * cam.mRight.mX + dy * cam.mRight.mY + dz * cam.mRight.mZ;
    const float y = dx * cam.mUp.mX + dy * cam.mUp.mY + dz * cam.mUp.mZ;
    const float halfW = cam.mTanHalfFov * cam.mAspect;
    const float halfH = cam.mTanHalfFov;
    const float depth = z + radius > 0.0f ? z + radius : 0.0f;
    // The cone's cross-section at the sphere's front edge plus the radius either way: a square expansion of it.
    if (fabsf(x) > depth * halfW * 1.15f + radius)
    {
        return false;
    }
    if (fabsf(y) > depth * halfH * 1.15f + radius)
    {
        return false;
    }
    return true;
}

// Turn 694: the phone's adaptive 3D resolution. One window a second measures the frame period; a slow window
// shrinks the 3D target towards MinRenderScale (a very slow one drops straight to it, the area scaling with the
// frame time), two fast windows in a row grow it back towards MaxRenderScale. The targets are recreated by Ensure
// (the shaders stay compiled); REG2_3D_RENDERSCALE pins the scale and turns this off, REG2_3D_ADAPT=0 on a phone.
// Turn 773: the phone's window is 30 fps, not 60: a 22 ms high water aimed the scale at a 16 ms frame, which on the
// Mi 9 Lite settled at 0.2 (a 312x144 target — the "everything is blurry" report) for a frame rate the screen's
// 60 Hz could not show anyway. Android shrinks above 35 ms and grows below 24 ms (a steady 30 fps on a 60 Hz screen is
// 33.3 ms: above the old 32 ms mark, it kept shrinking a frame that was already on time); the desktop keeps 22/16 ms.
// The controller itself (adaptive3d.hpp) shortens the reach instead when a smaller target does not help. REG2_3D_ADAPT_HI and REG2_3D_ADAPT_LO override the pair in milliseconds.
static void UpdateAdaptiveRenderScale()
{
    static const double sHiMs = [] {
        double value = 22.0;
        if (const char* pSwitch = getenv("REG2_3D_ADAPT_HI"))
        {
            if (*pSwitch && atof(pSwitch) > 0.0)
            {
                value = atof(pSwitch);
            }
        }
        return value;
    }();
    static const double sLoMs = [] {
        double value = 16.0;
        if (const char* pSwitch = getenv("REG2_3D_ADAPT_LO"))
        {
            if (*pSwitch && atof(pSwitch) > 0.0)
            {
                value = atof(pSwitch);
            }
        }
        return value;
    }();
    static Uint64 sLastNs;
    static Uint64 sWindowStart;
    static double sSumMs;
    static int sFrames;
    // Turn 1013: the first windows after the view comes on are not measured. They hold the level's first frames (shader
    // compiles, uploads: 80 ms on a Mi 9 Lite), and a window that slow sent the target straight to its floor, where the
    // next, ordinary window read as "the smaller target helped".
    static int sWarmUp = 3;
    // Turn 1013: the top-down 3D frame is the same target, so it adapts as well.
    // A paused game is held at a lower frame rate (frame_loop.cpp): its frames say nothing about the device.
    if ((!sTppOn && !sTopDown3D) || !PortPass3D::AdaptiveRenderScale() || gGame_0x40->IsPaused())
    {
        sLastNs = 0;
        sWindowStart = 0;
        sSumMs = 0.0;
        sFrames = 0;
        sWarmUp = 3;
        return;
    }
    const Uint64 now = SDL_GetTicksNS();
    if (!sLastNs)
    {
        sLastNs = now;
        sWindowStart = now;
        return;
    }
    const double ms = static_cast<double>(now - sLastNs) * 1e-6;
    sLastNs = now;
    if (ms > 0.0 && ms < 2000.0)
    {
        sSumMs += ms;
        sFrames++;
    }
    if (now - sWindowStart < 1000000000ull)
    {
        return;
    }
    sWindowStart = now;
    if (!sFrames)
    {
        return;
    }
    const double avg = sSumMs / static_cast<double>(sFrames);
    sSumMs = 0.0;
    sFrames = 0;
    if (sWarmUp > 0)
    {
        sWarmUp--;
        return;
    }
    static AdaptiveQuality sQuality(static_cast<float>(sHiMs), static_cast<float>(sLoMs), PortPass3D::MinRenderScale(),
                                    PortPass3D::MaxRenderScale(), 0.6f, PortPass3D::RenderScale());
    const float scale = sQuality.mScale;
    const float reach = sQuality.mReach;
    // FRAME LIMIT 30 makes every frame 33 ms, which the low mark reads as busy: a quality once lowered would never come
    // back. Under that limit a frame on time counts as calm until the quality is where it started, not above it.
    const bool held = PortFrameLoop::FrameLimit() == 30 && (scale < PortPass3D::BaseRenderScale() - 0.01f || reach < 0.99f);
    // Nor may it be lowered for frames the limit itself holds at 33 ms (turn 1089: desktops have tiers too).
    sQuality.mHiMs = PortFrameLoop::FrameLimit() == 30 && sHiMs < 38.0 ? 38.0f : static_cast<float>(sHiMs);
    sQuality.mLoMs = held && sLoMs < 34.5 ? 34.5f : static_cast<float>(sLoMs);
    PortDeviceTier::UpdateRelief(static_cast<float>(avg), sQuality.mHiMs, sQuality.mLoMs,
                                 sQuality.mScale >= PortPass3D::BaseRenderScale() - 0.01f && sQuality.mReach >= 0.99f);
    if (sQuality.Step(static_cast<float>(avg)))
    {
        PortPass3D::SetRenderScale(sQuality.mScale);
        PortPass3D::SetReachScale(sQuality.mReach);
        fprintf(stderr, "[render3d] render scale %.2f -> %.2f, reach %.2f -> %.2f (frame %.1f ms)\n", scale,
                sQuality.mScale, reach, sQuality.mReach, avg);
    }
    // Turn 1047: what this second says about the device's tier (the next start's).
    PortDeviceTier::NoteWindow(static_cast<float>(avg), sQuality.mHiMs, sQuality.mLoMs, sQuality.mScale,
                               sQuality.mMinScale, sQuality.mMaxScale, sQuality.mReach, sQuality.mMinReach);
}

// Turn 910: the sprite prepare ahead of the draw — every car in the level's pool, with the sprite texture the draw
// will look up for it (HideSprite's GetSpriteTexture), queued for the prepare thread. A car is in the pool from its
// spawn, usually off screen, so its entry is ready before it enters the view.
// Turn 912: with the car's sheet layout too — the plan size of its car table entry and its model's top, the same
// numbers the models pass hands CarSheetTexture — so the worker resamples the car's sheet as well and the frame that
// first draws the car (4-6.5 ms of Lanczos at 4x, half a frame) only uploads it.
void PrepareCarSprites()
{
    if (!gTextureCache_15D8 || !gCar_BC_Pool)
    {
        return;
    }
    for (Car* pCar = gCar_BC_Pool->GetFirstCar_420E50(); pCar; pCar = pCar->mpNext)
    {
        const Sprite* pCarSprite = pCar->mCarSprite;
        if (!pCarSprite)
        {
            continue;
        }
        const STexture* pTexture = gTextureCache_15D8->GetSpriteTexture(pCarSprite->mSpriteTypeEnum,
                                                                       pCarSprite->mTypeSpriteIdx,
                                                                       pCarSprite->mPaletteType, pCarSprite->mRemap);
        if (!pTexture)
        {
            continue;
        }
        float planW = 0.0f, planH = 0.0f;
        ReadCarPlan(pCar, &planW, &planH);
        float modelTop = 0.0f;
        if (const int model = PortModels3D::FindCar(pCar->mCarInfoIdx); model >= 0)
        {
            if (const PortModels3D::Model* pModel = PortModels3D::Get(model))
            {
                for (size_t m = 0; m < pModel->mMeshes.size(); m++)
                {
                    if (pModel->mMeshes[m].mMax[1] > modelTop)
                    {
                        modelTop = pModel->mMeshes[m].mMax[1];
                    }
                }
            }
        }
        const float sheetTop = planW > 0.0f && modelTop > planW ? planW : modelTop;
        PortModels3DDraw::RequestPrepare(pTexture, true, planW, planH, sheetTop);
    }
}

// PLAN-VR: the head stands in a wall (the last frame's): the picture goes dark.
static bool sHeadInWall;

// PLAN-VR: whether a hand is at the side of a car one can get into, anywhere along its doors.
static bool HandOnCar(const float at[3])
{
    for (Car* pCar = gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : nullptr; pCar; pCar = pCar->mpNext)
    {
        const Sprite* p = pCar->mCarSprite;
        const PortModels3D::Model* pModel = p ? PortModels3D::Get(PortModels3D::FindCar(pCar->mCarInfoIdx)) : nullptr;
        if (!pModel || pCar->IsMaxDamage())
        {
            continue;
        }
        const float x = at[0] - ToF(p->mXy.x), y = at[1] - ToF(p->mXy.y), z = at[2] - SpriteZ(p);
        if (x * x + y * y > 4.0f || z < 0.02f || z > 0.60f)
        {
            continue;
        }
        const float angle = ToF(p->mRotation.rValue) * kAng16ToRadians, c = cosf(angle), s = sinf(angle);
        const float scale = CarScale(pCar, p);
        float side = 0.0f, front = 0.0f, back = 0.0f;
        for (const auto& mesh : pModel->mMeshes)
        {
            side = fmaxf(side, fmaxf(mesh.mMax[0], -mesh.mMin[0]));
            front = fminf(front, mesh.mMin[2]);
            back = fmaxf(back, mesh.mMax[2]);
        }
        const float across = fabsf(x * c - y * s), along = x * s + y * c;
        if (across > side * scale - 0.09f && across < side * scale + 0.06f && along < -front * scale * 0.75f && along > -back * scale * 0.75f)
        {
            return true;
        }
    }
    return false;
}

// PLAN-VR: a model's shape for the hands, made the first time one comes near it.
static const PortVR::Relief* ReliefOf(int model)
{
    static std::unordered_map<int, std::unique_ptr<PortVR::Relief>> sReliefs;
    const auto found = sReliefs.find(model);
    if (found != sReliefs.end())
    {
        return found->second.get();
    }
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    if (!pModel || pModel->mMeshes.empty())
    {
        return nullptr;
    }
    // The level's axes: x and y on the map, z up (the glTF y/z turn of the model shader).
    float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
    for (const auto& mesh : pModel->mMeshes)
    {
        lo[0] = fminf(lo[0], mesh.mMin[0]);
        hi[0] = fmaxf(hi[0], mesh.mMax[0]);
        lo[1] = fminf(lo[1], -mesh.mMax[2]);
        hi[1] = fmaxf(hi[1], -mesh.mMin[2]);
    }
    std::unique_ptr<PortVR::Relief>& relief = sReliefs[model];
    relief = std::make_unique<PortVR::Relief>();
    relief->Begin(lo, hi);
    for (const auto& mesh : pModel->mMeshes)
    {
        const auto corner = [&mesh](uint32_t i) {
            return PortVR::Vec{mesh.mPos[i * 3], -mesh.mPos[i * 3 + 2], mesh.mPos[i * 3 + 1]};
        };
        for (size_t i = 0; i + 2 < mesh.mIdx.size(); i += 3)
        {
            relief->Add(corner(mesh.mIdx[i]), corner(mesh.mIdx[i + 1]), corner(mesh.mIdx[i + 2]));
        }
    }
    return relief.get();
}

static bool TouchesModel(const AimSprite& sprite, const float at[3], float radius)
{
    const float ex = at[0] - sprite.mX, ey = at[1] - sprite.mY, ez = at[2] - sprite.mZ;
    const float c = cosf(sprite.mAngle), s = sinf(sprite.mAngle);
    const float o[3] = {ex * c - ey * s, ex * s + ey * c, ez};
    for (int a = 0; a < 3; a++)
    {
        if (o[a] < sprite.mMin[a] - radius || o[a] > sprite.mMax[a] + radius)
        {
            return false;
        }
    }
    const PortVR::Relief* pRelief = ReliefOf(sprite.mModel);
    const float k = sprite.mScale > 0.0f ? 1.0f / sprite.mScale : 1.0f;
    return pRelief && pRelief->Touches({o[0] * k, o[1] * k, o[2] * k}, radius * k);
}

// PLAN-VR: what a hand at this place touches: the level, the cars of this frame, the props of the last one, a body.
static PortVRPlay::Solid StreetSolid(const float at[3], float radius)
{
    if (CameraBlocked({at[0], at[1], at[2]}, radius, radius))
    {
        return PortVRPlay::kLevel;
    }
    for (int i = 0; i < sAimSpriteCount; i++)
    {
        if (sAimSprites[i].mSolid && TouchesModel(sAimSprites[i], at, radius))
        {
            return PortVRPlay::kThing;
        }
    }
    for (const AimSprite& prop : sSolidProps)
    {
        if (TouchesModel(prop, at, radius))
        {
            return PortVRPlay::kThing;
        }
    }
    for (int i = 0; i < sAimPedCount; i++)
    {
        const AimPed& body = sAimPeds[i];
        const float dx = at[0] - body.mX, dy = at[1] - body.mY, reach = 0.040f + radius;
        const bool down = body.mPed && body.mPed->mGameObject && PedIsDown(body.mPed->mGameObject);
        if (dx * dx + dy * dy < reach * reach && at[2] > body.mZ && at[2] < body.mZ + (down ? 0.06f : body.mHeight) + radius)
        {
            return PortVRPlay::kBody;
        }
    }
    return PortVRPlay::kFree;
}

// PLAN-VR (turn 1119): the people on their feet, as they were drawn in the last frame, for the player's hands, gun and eyes (PortVRPlay::Scene).
static bool Upright(const AimPed& body)
{
    return body.mPed && body.mPed->IsActive() && body.mPed->mGameObject && !PedIsDown(body.mPed->mGameObject);
}

static Ped* BodyAt(const float at[3], float radius)
{
    Ped* pBest = nullptr;
    float best = 0.040f + radius;
    for (int i = 0; i < sPeopleSeen; i++)
    {
        const AimPed& body = sPeople[i];
        const float away = hypotf(at[0] - body.mX, at[1] - body.mY);
        if (away < best && at[2] > body.mZ && at[2] < body.mZ + body.mHeight + radius && Upright(body))
        {
            best = away;
            pBest = body.mPed;
        }
    }
    return pBest;
}

static Ped* BodyOnRay(const float from[3], const float way[3], float reach, float wide)
{
    const AimPed* pBest = nullptr;
    float best = reach;
    for (int i = 0; i < sPeopleSeen; i++)
    {
        const AimPed& body = sPeople[i];
        // Where the line comes nearest to his upright middle, from above; a steep line has no such place.
        const float level = way[0] * way[0] + way[1] * way[1];
        if (level < 0.05f || !Upright(body))
        {
            continue;
        }
        const float t = ((body.mX - from[0]) * way[0] + (body.mY - from[1]) * way[1]) / level;
        const float off = hypotf(from[0] + way[0] * t - body.mX, from[1] + way[1] * t - body.mY), z = from[2] + way[2] * t;
        if (t > 0.0f && t < best && off < wide && z > body.mZ && z < body.mZ + body.mHeight * 1.05f)
        {
            best = t;
            pBest = &body;
        }
    }
    if (!pBest)
    {
        return nullptr;
    }
    const float to[3] = {from[0] + way[0] * best, from[1] + way[1] * best, from[2] + way[2] * best};
    return AimLineClear(from, to) ? pBest->mPed : nullptr;
}

static int BodiesAhead(const float from[3], const float way[3], float reach, Ped** ppOut, int most)
{
    int count = 0;
    for (int i = 0; i < sPeopleSeen && count < most; i++)
    {
        const AimPed& body = sPeople[i];
        const float to[3] = {body.mX, body.mY, body.mZ + body.mHeight * 0.85f};
        const float dx = to[0] - from[0], dy = to[1] - from[1], away = hypotf(dx, dy);
        if (away < reach && dx * way[0] + dy * way[1] > 0.6f * away * hypotf(way[0], way[1]) && Upright(body) && AimLineClear(from, to))
        {
            ppOut[count++] = body.mPed;
        }
    }
    return count;
}

// PLAN-VR: the eyes' place out of the body (sAway): behind it the way the player looked, or on the side where there is
// the most room, at a standing man's height and a little over it. A longer body, a car, is seen from further off.
static void StepAway(const Player* pPlayer, const PortPass3D::Vec3& focus)
{
    const int now = !pPlayer || !pPlayer->mWastedOrBusted || !sEyeView ? 0 : (pPlayer->mBusted ? 2 : 1);
    const float dx = focus.mX - sAwayFrom[0], dy = focus.mY - sAwayFrom[1];
    const bool gone = dx * dx + dy * dy > 36.0f; // the police car has driven off with him
    if (!now || (now == sAway && !gone))
    {
        sSnapYaw = sSnapYaw || (sAway && !now);
        sAway = now;
        return;
    }
    sAway = now;
    sAwayFrom[0] = focus.mX;
    sAwayFrom[1] = focus.mY;
    const float height = focus.mZ - sFocusLift - kFocusHeight + kEyeHeight + 0.10f;
    const float wanted = sInVehicle ? 0.70f * sDistanceScale + 0.45f : 0.85f;
    const float yaw = sInVehicle ? sFocusAngle : sYaw;
    float best = 0.0f;
    static const float kTurns[7] = {0.0f, 0.6f, -0.6f, 1.3f, -1.3f, 2.2f, -2.2f};
    for (const float turn : kTurns)
    {
        const float s = sinf(yaw + turn), c = cosf(yaw + turn);
        float way = 0.0f;
        while (way < wanted && !CameraBlocked({focus.mX - s * (way + 0.05f), focus.mY - c * (way + 0.05f), height}, 0.06f, 0.05f))
        {
            way += 0.05f;
        }
        if (way > best + 0.10f)
        {
            best = way;
            sAwayYaw = yaw + turn;
            sAwayEye = {focus.mX - s * way, focus.mY - c * way, height};
        }
    }
    if (best == 0.0f)
    {
        sAwayYaw = yaw;
        sAwayEye = {focus.mX, focus.mY, height};
    }
}

// Climbing in, the player's eyes turn to the car's own way by as much as he is on the seat.
static void TurnIntoCar()
{
    static int sTurnedAt;
    static float sShare;
    if (!OwnBoardingNow() || !sOwnBoarding.mIn)
    {
        return;
    }
    const float was = sFrameCounter - sTurnedAt <= 2 ? sShare : 0.0f, share = sOwnBoarding.mSit;
    float way = sOwnBoarding.mAngle - sYaw;
    way -= 6.28318531f * roundf(way / 6.28318531f);
    sYaw += share > was && was < 1.0f ? way * (share - was) / (1.0f - was) : 0.0f;
    sShare = share;
    sTurnedAt = sFrameCounter;
}

// PLAN-VR: what the headset's controls have to know of the player this frame.
static void HeadsetScene(Ped* pPed, PortVRPlay::Scene* pScene)
{
    Char* pChar = pPed ? pPed->mGameObject : nullptr;
    pScene->mDt = sWalkDt;
    pScene->mInCar = pPed && pPed->get_car() && !pChar;
    pScene->mGunRoom = pScene->mInCar && InGunRoom();
    pScene->mBlocked = sHeadInWall && !OwnBoardingNow(); // the car he climbs into is no wall
    pScene->mOnCar = HandOnCar;
    pScene->mSolid = StreetSolid;
    pScene->mBodyAt = BodyAt;
    pScene->mBodyOnRay = BodyOnRay;
    pScene->mBodies = BodiesAhead;
    memcpy(pScene->mAt, sFocus, sizeof(pScene->mAt));
    if (!pChar)
    {
        return;
    }
    pScene->mWalking = pChar->mVelocity.mValue > 0;
    switch (pChar->mAnimationState)
    {
        case Char_Anim_state::Entering_Car_6:
        case Char_Anim_state::Carjacking_9:
            pScene->mBoarding = true;
            // The last frames before he sits: the view turns with the car from then on, behind a blink if VR COMFORT is
            // strong. Otherwise it goes in with him and turns on the way (TurnIntoCar).
            pScene->mSitting = PortSettings::VrComfort() == 2 && pChar->mAnimationFrame >= 6 && pChar->mAnimationFrame < 9;
            break;
        case Char_Anim_state::Exiting_Car_7:
        case Char_Anim_state::Getting_pulled_out_of_car_8:
            pScene->mBoarding = true;
            break;
        case Char_Anim_state::Knocked_Down_Hit_Front_15:
        case Char_Anim_state::Knocked_Down_Hit_Behind_16:
        case Char_Anim_state::Normal_Fall_11:
        case Char_Anim_state::Lethal_Fall_12:
            pScene->mDown = true;
            break;
        default:
            pScene->mDown = PedIsDown(pChar);
            break;
    }
    if (!pScene->mBoarding && OwnBoardingNow() && pPed->get_car())
    {
        pScene->mBoarding = true; // sitting, for the last ticks of his body in the street
        pScene->mSitting = PortSettings::VrComfort() == 2;
    }
}

// PLAN-VR (turn 1124, 1155): the city from above as a model on a table: the eyes are always straight over the character, higher
// than the roofs, north is ahead, and the player's space is tipped forward (kVrAboveTilt), so that a head held straight looks
// down at him. Nothing turns by itself.
const float kVrBehindPitch = -0.24f;
const float kVrAboveScale = 3.7f; // cells a metre of the player's room: a man is as tall as a finger is long
const float kVrAboveTilt = 1.31f; // 75 degrees: he is a little under the middle, where the eyes rest
static void CameraAbove(const PortPass3D::Vec3& focus, PortPass3D::Camera* pCamera, float aspect)
{
    static float sHigh;
    static int sLast;
    const float high = 5.6f + 3.0f * sChaseSpeed;
    if (sLast + 1 != sFrameCounter)
    {
        sHigh = high;
    }
    sLast = sFrameCounter;
    sHigh += (high - sHigh) * (1.0f - expf(-sWalkDt / 0.9f));
    BuildCameraBasis(kTopDownYaw, 0.0f, pCamera);
    pCamera->mEye = {focus.mX, focus.mY, focus.mZ + sHigh};
    pCamera->mTanHalfFov = EyeTanHalfFov();
    pCamera->mAspect = aspect;
    pCamera->mValid = true;
    sCameraDistanceNow = sHigh;
    sYawFit = 0.0f;
    sBonnet = 0.0f;
}

// Seen from above the shots leave the character along the right stick, else along his walk, else the way he faces.
static void AimFromAbove(const PortPass3D::Vec3& focus, Ped* pPed, PortPass3D::Camera* pAim)
{
    float stick[2];
    PortVRPlay::AimStick(stick);
    float yaw = sFocusAngle;
    if (stick[0] != 0.0f || stick[1] != 0.0f)
    {
        yaw = atan2f(stick[0], -stick[1]); // north is -y
    }
    else if (pPed && !pPed->get_car())
    {
        yaw = ToF(pPed->GetRotation().rValue) * kAng16ToRadians;
    }
    BuildCameraBasis(yaw, 0.0f, pAim);
    pAim->mEye = {focus.mX, focus.mY, focus.mZ - sFocusLift - 0.16f};
}

// The line of the aim from above, while he aims or fires: dots along the ground's level as far as the shot goes.
static void EmitAimLine(const PortPass3D::Camera& eye, const PortPass3D::Vec3& focus)
{
    const Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : nullptr;
    float at[3], hitZ = 0.0f;
    if (!pPlayer || !PortSettings::Crosshair() || pPlayer->mCurrWeaponIdx < 0 || pPlayer->mCurrWeaponIdx == weapon_type::electro_batton ||
        (sInVehicle ? !CarGunAims() : !(TppAiming() || pPlayer->mNowAttackPressed)) || !TppShotAim(at, &hitZ))
    {
        return;
    }
    const float from[3] = {focus.mX, focus.mY, focus.mZ - sFocusLift - 0.16f};
    const float dx = at[0] - from[0], dy = at[1] - from[1], dz = at[2] - from[2];
    const float away = sqrtf(dx * dx + dy * dy + dz * dz);
    const float ends = fminf(away, 6.0f), start = sInVehicle ? 0.8f : 0.45f;
    for (float d = start; d <= ends && away > 0.05f; d += 0.35f)
    {
        const bool last = d + 0.35f > ends;
        const float k = (last ? ends : d) / away;
        PortParticles::Quad q = {};
        q.mX = from[0] + dx * k;
        q.mY = from[1] + dy * k;
        q.mZ = from[2] + dz * k;
        const float px = q.mX - eye.mEye.mX, py = q.mY - eye.mEye.mY, pz = q.mZ - eye.mEye.mZ;
        const float size = sqrtf(px * px + py * py + pz * pz) * (last ? 0.034f : 0.016f);
        q.mWidth = q.mHeight = size;
        q.mColour[0] = 1.0f;
        q.mColour[1] = sAimLocked ? 0.10f : 0.40f;
        q.mColour[2] = 0.10f;
        q.mColour[3] = last ? 0.95f : 0.55f;
        q.mTexture = 4;
        q.mAdditive = true;
        q.mSharp = true;
        PortParticles::Emit(q);
        if (last)
        {
            break;
        }
    }
}

// PLAN-VR: a dot of light where the gun in the hand will hit, about the same size to the eye near and far. CROSSHAIR off
// leaves the sights alone.
static void EmitAimDot(const PortPass3D::Camera& gun)
{
    float at[3], hitZ = 0.0f;
    const Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : nullptr;
    if ((sInVehicle && !CarGunAims()) || !PortSettings::Crosshair() || !pPlayer || pPlayer->mCurrWeaponIdx < 0 ||
        pPlayer->mCurrWeaponIdx == weapon_type::electro_batton)
    {
        return;
    }
    // Turn 1164: without a point to head for (a wall at the muzzle, his own feet) the dot stays where the ray ends. It went out.
    if (!TppShotAim(at, &hitZ))
    {
        if (!(sAimDotLeft ? sLeftAim.mSeenValid : sAimSeenValid))
        {
            return;
        }
        memcpy(at, sAimDotLeft ? sLeftAim.mSeen : sAimSeen, sizeof(at));
    }
    if (sInVehicle && pPlayer->mCurrWeaponIdx == weapon_type::car_smg &&
        fabsf(YawDelta(TppAimYaw(), sFocusAngle)) > PortTwinStick::kFixedGunSwing * kAng16ToRadians)
    {
        return; // the guns in the nose do not turn that far (ShotAngle)
    }
    const float dx = at[0] - gun.mEye.mX, dy = at[1] - gun.mEye.mY, dz = at[2] - gun.mEye.mZ;
    const float away = sqrtf(dx * dx + dy * dy + dz * dz);
    if (away < 0.05f)
    {
        return;
    }
    // Off the surface it lies on.
    const float k = 1.0f - fminf(0.02f / away, 0.5f);
    PortParticles::Quad q = {};
    q.mX = gun.mEye.mX + dx * k;
    q.mY = gun.mEye.mY + dy * k;
    q.mZ = gun.mEye.mZ + dz * k;
    // Most of the texture is its soft edge: the bright middle is about a third of this.
    q.mWidth = q.mHeight = fmaxf(0.020f, away * 0.034f);
    q.mColour[0] = 1.0f;
    q.mColour[1] = sAimLocked ? 0.10f : 0.35f;
    q.mColour[2] = 0.10f;
    q.mColour[3] = 0.95f;
    q.mTexture = 4;
    q.mAdditive = true;
    q.mSharp = true;
    q.mNearer = 0.5f; // two metres: half a car, a slanting wall
    PortParticles::Emit(q);
    // A pale core, which stands out on a red wall and in the sun as well.
    q.mWidth = q.mHeight = q.mWidth * 0.5f;
    q.mColour[1] = q.mColour[2] = 0.75f;
    PortParticles::Emit(q);
}

#include "diag3d.inl"

void PresentTpp()
{
    DiagFrame();
    // Turn 962: until the 3D picture is in the game's frame this frame has no veil of its own (ViewTransitionInPicture).
    sVeilInPicture = false;
    // REG2_3D_API: the command socket, once a frame and before anything else, so a command sent during a 2D frame
    // is answered there too (the view switch has to work while the 3D view is off).
    if (getenv("REG2_3D_API"))
    {
        static bool sApiStarted;
        if (!sApiStarted)
        {
            sApiStarted = true;
            PortTestApi::Start(atoi(getenv("REG2_3D_API")));
        }
        PortTestApi::Poll(ApiCommand);
    }
    {
        // The frame time, which the gait needs: a body's stride is a distance, and a distance per frame is a speed.
        // Nanoseconds, not milliseconds: at a few hundred frames a second the millisecond clock reads 0 and the gait
        // took a made-up 1/60 s for every other frame, which pulled the speed it measured down towards a walk.
        static Uint64 sLastTickNs;
        const Uint64 nowNs = SDL_GetTicksNS();
        sWalkDt = sLastTickNs ? static_cast<float>(nowNs - sLastTickNs) * 1e-9f : 1.0f / 60.0f;
        sLastTickNs = nowNs;
        if (sWalkDt <= 0.0f || sWalkDt > 0.25f)
        {
            sWalkDt = 1.0f / 60.0f;
        }
        static f64 sLastWorld;
        const f64 world = PortFrameLoop::WorldSeconds();
        sWorldDt = world > sLastWorld && world - sLastWorld < 0.25 ? static_cast<float>(world - sLastWorld) : 0.0f;
        sLastWorld = world;
        sFrameCounter++;
        PortModels3DDraw::SetClock(PortFrameLoop::DrawnWorldSeconds());
    }
    PortDebug3D::BeginFrame();
    if (sRetryLow)
    {
        // The full profile's programs or targets failed on this driver (Broken3D): once, the whole 3D layer is built
        // again with the low profile, as after a lost context. The names made so far are dropped, not deleted.
        sRetryLow = false;
        sLowTried = true;
        if (PortShader::ForceLowProfile())
        {
            LogLine("[render3d] \"%s\" failed: trying the simple shaders (the low profile)\n", PortShader::LastFailure());
            PortShader::NoteFailure("");
            PortDeviceTier::NoteFullShadersFailed();
            ContextLost();
        }
    }
    PollToggle();
    // REG2_3D_SWOOPAT=<0..1>: holds the view change's dive at that point, for a still of the sprite -> model change
    // (the test API's `env` sets it while the game runs; an empty value lets go).
    if (const char* pAt = getenv("REG2_3D_SWOOPAT"))
    {
        if (*pAt && sView3DOn == 1)
        {
            const float at = static_cast<float>(atof(pAt));
            sSwoop = at < 0.0f ? 0.0f : (at > 1.0f ? 1.0f : at);
            sSwoopDir = 0;
        }
    }
    AdvanceEyeDive();
    // The view change's camera dive: one clock for both directions, and the top-down view comes back when the
    // camera has climbed all the way up.
    if (sSwoopDir != 0)
    {
        sSwoop += sSwoopDir * (sWalkDt / kSwoopSeconds);
        if (sSwoopDir > 0 && sSwoop >= 1.0f)
        {
            sSwoop = 1.0f;
            sSwoopDir = 0;
        }
        else if (sSwoopDir < 0 && sSwoop <= 0.0f)
        {
            sSwoop = 0.0f;
            sSwoopDir = 0;
            // reG2-3D (turn 858): in a train ride the dive only lands the camera in the top-down view — the view the
            // player chose (3D VIEW) stays as it is and comes back when he gets off (PollToggle).
            if (sRide)
            {
                sRideTopDown = true;
            }
            else
            {
                sView3DOn = 0;
                PortOptions3D::SetView3DEnabled(false);
            }
            // The 3D picture gives way next frame to the top-down frame — the same 3D pipeline with the game's
            // sprites (turn 486), or the classic 2D frame with REG2_3D_TD2D: the veil fades out over it.
            sVeilAfter = 1.0f;
            const bool topDownSprites = getenv("REG2_3D_TD2D") == nullptr || getenv("REG2_3D_SPRITES") != nullptr;
            LogLine("[render3d] view: top-down (sprites); models %d, sprite stand-ins %d, world %d, pass %d\n",
                    PortModels3D::Count(), topDownSprites ? 1 : 0, PortWorld3D::HasGeometry() ? 1 : 0,
                    PortPass3D::Ready() ? 1 : 0);
        }
    }
    // The veil decays on its own clock instead of the swoop's: it starts at the swap and has to keep running into
    // the 2D frame that follows (PresentTpp returns early there, after this point).
    if (sVeilAfter > 0.0f)
    {
        sVeilAfter -= sWalkDt / kVeilAfterSeconds;
        if (sVeilAfter < 0.0f)
        {
            sVeilAfter = 0.0f;
        }
    }
    // REG2_3D_VEILDBG=1: the veil, the defocus and the two sprite/model alpha curves of every frame, so the
    // burst's and the stagger's timing can be read from the log.
    if (getenv("REG2_3D_VEILDBG"))
    {
        LogLine("[veildbg] f %d tpp %d swoop %.4f dir %d veil %.4f blur %.4f spr %.4f model %.4f\n", sFrameCounter,
                sView3DOn == 1 ? 1 : 0, sSwoop, sSwoopDir, ViewTransitionVeil(), ViewTransitionBlur(),
                ViewTransitionSpriteFade(), ViewTransitionModelBlend());
    }
    // REG2_3D_INPUTDBG: what the game sees of the keys, which is where "A steers right" has to be settled.
    if (getenv("REG2_3D_INPUTDBG") && gGame_0x40 && gGame_0x40->mDrawPlayer)
    {
        Player* pDbg = gGame_0x40->mDrawPlayer;
        static int sLast;
        const int bits = (pDbg->mNowForwardPressed ? 1 : 0) | (pDbg->mNowDownPressed ? 2 : 0) |
                         (pDbg->mNowLeftPressed ? 4 : 0) | (pDbg->mNowRightPressed ? 8 : 0);
        if (bits != sLast || (sFramesDrawn % 60) == 0)
        {
            sLast = bits;
            LogLine("[input] forward %d back %d left %d right %d\n", (bits & 1) ? 1 : 0, (bits & 2) ? 1 : 0,
                    (bits & 4) ? 1 : 0, (bits & 8) ? 1 : 0);
        }
    }
    if (!sScriptParsed)
    {
        ParseScript();
    }
    EnsureModelsLoaded();
    if ((!sTppOn && !sTopDown3D) || !gGame_0x40)
    {
        // The sprites the game has already drawn this frame were hidden for a view that is no longer on: the next
        // frame must not start with this one's instances. The spawn/despawn fades belong to the 3D view as well.
        PortModels3DDraw::Clear();
        PortModels3DDraw::ResetModelFades();
        ResetAimedSprite();
        AdvanceScript(false);
        DriveTopDownAudit();
        // REG2_3D_CAMDBG=1: the game's own top-down camera, once a second — the numbers the 3D view's top-down pose
        // is read from (CurrentTopDownPose).
        if (getenv("REG2_3D_CAMDBG") && gViewCamera)
        {
            static int sCamCount;
            if ((sCamCount++ % 60) == 0)
            {
                fprintf(stderr, "[camdbg] 2d cam %.3f %.3f z %.3f scale %.3f screen %dx%d\n",
                        gViewCamera->mCurPos.mX.ToFloat(), gViewCamera->mCurPos.mY.ToFloat(),
                        gViewCamera->mCurPos.mZ.ToFloat(), gViewCamera->mScreenScale.x.ToFloat(),
                        gViewCamera->mScreenPxWidth, gViewCamera->mScreenPxHeight);
            }
        }
        return;
    }
    // Turn 786: while the pause menu is open its opaque backdrop covers the whole frame (pause_menu_gta2.cpp:
    // kBackdropShade 0xFF303030, DrawBackdrop fills the screen; MENU STYLE CLASSIC's panel does not), so nothing of this frame's 3D picture can be seen.
    // Skip the whole 3D frame — shadow passes, reflection, world, models, post and the composite — until the pause
    // closes; the sprites the game drew this frame are dropped like in the 2D view's frame so the instance list
    // starts clean on resume. REG2_3D_NOPAUSESKIP=1 keeps rendering under the pause (A/B switch).
    {
        static const bool sNoPauseSkip = getenv("REG2_3D_NOPAUSESKIP") != nullptr;
        // PLAN-VR: in the headset the street stays around the menu.
        if (!sNoPauseSkip && PortPauseMenu::CoversGame() && !PortVR::Running())
        {
            PortModels3DDraw::Clear();
            PortModels3DDraw::ResetModelFades();
            ResetAimedSprite();
            AdvanceScript(false);
            return;
        }
    }
    Player* pPlayer = gGame_0x40->mDrawPlayer;
    Ped* pPed = ViewedPed(pPlayer);
    Sprite* pSprite = pPed ? pPed->GetSprite() : nullptr;
    if (!pSprite)
    {
        PortModels3DDraw::Clear();
        PortModels3DDraw::ResetModelFades();
        ResetAimedSprite();
        AdvanceScript(false);
        return;
    }
    if (sScripted)
    {
        ApplyWaypoint(pPed);
    }
    // REG2_3D_WARP=<x>,<y>: put the player at a cell once and then let the real game loop run from there (unlike
    // the self-test, which pins the waypoint every frame), so traffic, engine states and headlights behave as in
    // normal play.
    if (const char* pWarp = getenv("REG2_3D_WARP"))
    {
        static bool sWarped;
        if (!sWarped && pSprite)
        {
            float wx = 0.0f, wy = 0.0f;
            if (sscanf(pWarp, "%f,%f", &wx, &wy) == 2)
            {
                sWarped = true;
                pSprite->set_xyz_lazy(Fix16(wx), Fix16(wy), Fix16(2.0f));
                if (gViewCamera)
                {
                    const Fix16 fx(wx), fy(wy);
                    gViewCamera->mCurPos.mX = fx;
                    gViewCamera->mCurPos.mY = fy;
                    gViewCamera->mPrevPos.mX = fx;
                    gViewCamera->mPrevPos.mY = fy;
                    gViewCamera->mTargetPos.mX = fx;
                    gViewCamera->mTargetPos.mY = fy;
                    gViewCamera->mPendingTargetPos.mX = fx;
                    gViewCamera->mPendingTargetPos.mY = fy;
                }
            }
        }
    }
    // Test harness for the on-foot weapons (pure input, the game does the rest): REG2_3D_GIVEWEAPON=<weapon type>[,<type>...]
    // hands the player those weapons with ammo (the last one held); REG2_3D_FIRETEST=<frame on>:<frame off> holds the attack key between
    // those frames (for molotov/grenade the release throws it); REG2_3D_WPNTEST=1 logs the weapon state every other
    // frame so the animation the 3D view is handed can be compared with the game's own.
    {
        static int sTestFrame;
        if (const char* pGive = getenv("REG2_3D_GIVEWEAPON"))
        {
            static bool sGiven;
            if (!sGiven && sTestFrame >= 2 && pPlayer)
            {
                sGiven = true;
                for (const char* pKind = pGive; pKind && *pKind;)
                {
                    const int kind = atoi(pKind);
                    const bool added = pPlayer->AddWeaponWithAmmo(kind, 255);
                    if (kind >= 0 && kind < 28 && pPlayer->mWeapons[kind])
                    {
                        pPlayer->mCurrWeaponIdx = kind;
                    }
                    LogLine("[wpntest] give weapon %d: added %d, weapon %p\n", kind, added ? 1 : 0,
                            kind >= 0 && kind < 28 ? (void*)pPlayer->mWeapons[kind] : nullptr);
                    pKind = strchr(pKind, ',');
                    if (pKind)
                    {
                        pKind++;
                    }
                }
            }
        }
        if (const char* pFire = getenv("REG2_3D_FIRETEST"))
        {
            int on = 0, off = 1;
            if (sscanf(pFire, "%d:%d", &on, &off) >= 1)
            {
                if (sTestFrame == on)
                {
                    port_PushKey(0x1D, true); // DIK_LCONTROL: attack
                }
                if (sTestFrame == off)
                {
                    port_PushKey(0x1D, false);
                }
            }
        }
        if (const char* pGore = getenv("REG2_3D_TESTGORE"))
        {
            // REG2_3D_TESTGORE=<frame>:kill | <frame>:pool | <frame>:me - kills the nearest pedestrian / drops a pool of blood by
            // the player at that frame, so GORE's kept bodies and pools can be checked in a hidden run (port/src/gore.cpp).
            int on = 0;
            char what[16] = "";
            // <frame> below zero acts at once and clears the variable (the test API's `env` sets it mid-run); `me` kills
            // the player himself where he stands (a body on a ramp: the lying body's slope).
            if (sscanf(pGore, "%d:%15s", &on, what) >= 1 && (sTestFrame == on || on < 0))
            {
                if (strcmp(what, "kill") == 0)
                {
                    PortGore::TestKillNearest();
                }
                else if (strcmp(what, "me") == 0)
                {
                    PortGore::TestKillPlayer();
                }
                else if (strcmp(what, "bust") == 0 && pPed)
                {
                    pPed->mBf21C.bBusted = true;
                }
                else
                {
                    PortGore::TestSpawnPool();
                }
                if (on < 0)
                {
                    ApiSetEnv("REG2_3D_TESTGORE", nullptr);
                }
            }
        }
        if (const char* pJump = getenv("REG2_3D_JUMPTEST"))
        {
            int on = 0, off = 1;
            if (sscanf(pJump, "%d:%d", &on, &off) >= 1)
            {
                if (sTestFrame == on)
                {
                    port_PushKey(0x39, true); // DIK_SPACE: jump
                }
                if (sTestFrame == off)
                {
                    port_PushKey(0x39, false);
                }
            }
        }
        if (getenv("REG2_3D_WPNTEST") && pPed)
        {
            const int type = pPed->mSelectedWeapon ? pPed->mSelectedWeapon->GetWeaponType() : -1;
            if ((sTestFrame % 2) == 0 || sTestFrame < 6)
            {
                const Char* pCharState = pPed->mGameObject;
                LogLine("[wpntest] f%d weapon %d attack %d state %d anim %d frame %d reload %d throw %d top %d col %d "
                        "jumpover %d sprites %d\n",
                        sTestFrame, type, pPed->mBf21C.bAttacking ? 1 : 0,
                        pCharState ? pCharState->GetCharState() : -1, pCharState ? pCharState->mAnimationState : -1,
                        pCharState ? (int)pCharState->mAnimationFrame : -1,
                        pPed->mSelectedWeapon ? pPed->mSelectedWeapon->mReloadTimer : -1,
                        pPed->mPlayer ? pPed->mPlayer->GetThrowCharge() : -1,
                        pCharState ? (pCharState->mForceTopLayer ? 1 : 0) : -1,
                        pCharState ? (int)pCharState->mCollidedEntityType : -1,
                        pCharState ? (int)pCharState->mJumpOverTimer : -1, PortModels3DDraw::Count());
            }
        }
        sTestFrame++;
    }
    if (!sAngleSet)
    {
        sAngleSet = true;
        if (const char* pPitch = getenv("REG2_3D_PITCH"))
        {
            sPitch = static_cast<float>(atof(pPitch));
        }
        if (const char* pDistance = getenv("REG2_3D_CAMDIST"))
        {
            sDistance = static_cast<float>(atof(pDistance));
        }
        const char* pYaw = getenv("REG2_3D_YAW");
        sYaw = pYaw ? static_cast<float>(atof(pYaw)) : ToF(pSprite->mRotation.rValue) * kAng16ToRadians;

    }
    // A respawn, a teleport or a script's warp is a cut: the view starts over, as after V.
    static float sBodyX = NAN, sBodyY = NAN;
    const float bodyX = ToF(pSprite->mXy.x), bodyY = ToF(pSprite->mXy.y);
    if (fabsf(bodyX - sBodyX) > kCutDistance || fabsf(bodyY - sBodyY) > kCutDistance)
    {
        sSnapYaw = true;
        sViewReady = false;
    }
    sBodyX = bodyX;
    sBodyY = bodyY;
    // REG2_3D_API: a script's own yaw, pitch and distance, over the mouse and over the environment. Applied here,
    // after both, so the frame the script asked for is the frame it gets.
    if (sApiCamera)
    {
        sYaw = sApiYaw;
        sPitch = sApiPitch;
        sDistance = sApiDistance;
    }
    // The test view is a locked camera: straight above the character, north up, and the mouse has nothing to turn.
    // Turn 355: the top-down view takes the same pose, from the game's own camera (sTopDown3D, both back-ends).
    const bool topDownAuditEnv = getenv("REG2_3D_TOPDOWN3D") != nullptr;
    const bool topDown3D = topDownAuditEnv || sTopDown3D;
    sTopDownGamePose = false;
    if (topDown3D)
    {
        if (topDownAuditEnv)
        {
            // REG2_3D_TOPDOWNDIST: the camera exactly over the character, looking straight down from that many cells —
            // the old audit camera, the game's lens left at the 3D one. Without it the audit view borrows the game's
            // own top-down camera outright (CurrentTopDownPose: its height and its focal), so the 2D and 3D pictures
            // of the same cells are the same picture (turn 294).
            const char* pDownDist = getenv("REG2_3D_TOPDOWNDIST");
            sPitch = pDownDist ? -1.5707963f : -1.42f;
            sDistance = pDownDist ? static_cast<float>(atof(pDownDist)) : 7.5f;
            // The angle that shows the map the way the 2D frame does (north up, +x right): see kTopDownYaw. The old 0
            // was north up only for the exactly vertical pose — the tilted audit camera drew it turned 180 degrees.
            sYaw = kTopDownYaw;
            sTopDownAudit = pDownDist != nullptr;
            sTopDownGamePose = pDownDist == nullptr;
            if (sTopDownGamePose)
            {
                sPitch = kTopDownPitch;
                sTopDownAudit = true;
            }
        }
        else
        {
            // Turn 356: the Vulkan top-down view borrows the game's 2D camera below (sTopDownGamePose), but leaves
            // the 3D view's own camera state (sYaw, sPitch, sDistance) alone: the audit branch above overwrote them
            // and switching back to the 3D view kept its camera at pitch -90 and 7.5 cells out instead of returning
            // to where the player had it.
            sTopDownGamePose = true;
            sTopDownAudit = true;
        }
    }
    else
    {
        // Turn 359: the audit/top-down lock has to end with the top-down view. Left set, the 3D camera never snapped
        // its yaw again (yawGap > 2.6 was skipped) and never checked the walls (BuildCamera's NOCAMCOLLIDE branch):
        // after one trip through the Vulkan top-down view the 3D camera stayed partly in the old mode.
        sTopDownAudit = false;
        PollMouse(port_MainSDLWindow());
    }

    GLRenderer* pRenderer = PortPass3D::Renderer();
    if (!pRenderer || !PortPass3D::Ensure(pRenderer))
    {
        AdvanceScript(false);
        return;
    }
    const GLFuncs& gl = PortPass3D::Funcs();

    // Turn 910: the car sprites of the pool go to the prepare thread before the next frame draws them, so a car the
    // traffic system spawns off screen arrives with its paint analysis already done (models3d_draw.cpp's
    // RequestPrepare). On the frame the level bakes this runs while the bake still has ~700 ms of work ahead of it.
    PrepareCarSprites();
    PortShader::CountCacheFrame();
    // Turn 1055: what the renderers built, said once the level has drawn a second's worth of frames and again whenever
    // it changed (an effect switched on later, a renderer change).
    if (sFrameCounter % 60 == 59)
    {
        PortShader::TallyLog();
    }
    BakeWorld();
    PortWorldBake::RefreshWaterTextures();
    if (!PortWorld3D::HasGeometry())
    {
        AdvanceScript(false);
        return;
    }

    // Behind the wheel the camera follows the car's own heading. Without it the camera keeps whatever yaw the mouse
    // left it at, so the moment the car faces a different way than the view the same key turns it the other way on
    // screen: that is the "steering is inverted" the player kept reporting, and it is a camera problem, not an input
    // one. The heading comes from the car sprite's own angle, the same number the model is drawn with, so the view is
    // behind the car's nose whatever it is doing — reversing included.
    sChasing = false;
    sInTank = pPed && pPed->get_car() && pPed->get_car()->IsTank();
    sInVehicle = pPed && pPed->get_car() != nullptr;
    // Turn 1017: the boom goes by the vehicle's length (kCarBoomGap); a trailer behind a cab counts with it.
    sDistanceScale = sInTank ? kTankBoom : 1.0f;
    if (sInVehicle && !sInTank)
    {
        const auto lengthOf = [](Car* pCar) {
            return pCar && pCar->mCarSprite
                       ? ModelLength(PortModels3D::FindCar(pCar->mCarInfoIdx), CarScale(pCar, pCar->mCarSprite), 1.0f)
                       : 0.0f;
        };
        Car* pCar = pPed->get_car();
        const float length = lengthOf(pCar) + (pCar->mpTrailer ? lengthOf(pCar->mpTrailer->mTrailerCar) : 0.0f);
        // A van or a bus is tall for its length: a little further back, or the picture cuts its foot off.
        const float roof = ModelTopHeight(PortModels3D::FindCar(pCar->mCarInfoIdx), 1.0f, 0.0f);
        const float tall = fmaxf(fminf(roof, kCarRoofMax) - 0.40f, 0.0f);
        sDistanceScale = (length + kCarBoomGap + tall) * kCarBoomLens / kCameraDistance;
    }
    // REG2_3D_DISTSCALE: a scripted run picks the boom length straight away, so the vehicle-length boom can be
    // swept against walls without getting into a car first.
    if (const char* pDistScale = getenv("REG2_3D_DISTSCALE"))
    {
        sDistanceScale = static_cast<float>(atof(pDistScale));
    }
    if (Car* pCarChase = pPed->get_car(); pCarChase && getenv("REG2_3D_NOCHASE") == NULL && (PortSettings::FollowCamera() || sVrView))
    {
        if (!topDown3D && pCarChase->mCarSprite)
        {
            sChasing = true;
            // Turn 625: the car's own roof above the road and its body at the bonnet point, for the bonnet view.
            const int carModel = PortModels3D::FindCar(pCarChase->mCarInfoIdx);
            const float carScale = CarScale(pCarChase, pCarChase->mCarSprite);
            sChaseTop = ModelTopHeight(carModel, carScale, 0.50f);
            sBonnetTop = BonnetTopHeight(carModel) * carScale;
            const float heading = ToF(pCarChase->mCarSprite->mRotation.rValue) * kAng16ToRadians;
            // How fast the car is going: the game's own velocity against the car's top speed. Measuring the sprite's
            // frame to frame move instead made the camera extras follow the frame time rather than the car: the
            // look-ahead aim (and the boom at speed) jumped back and forth every frame the frame time changed.
            float targetSpeed = 0.0f;
            if (const Fix16 maxSpeed = pCarChase->GetMaxSpeed(); maxSpeed.mValue > 0)
            {
                const float share = pCarChase->GetVelocity().ToFloat() / maxSpeed.ToFloat();
                targetSpeed = share < 0.0f ? 0.0f : (share > 1.0f ? 1.0f : share);
            }
            const float speedK = 1.0f - expf(-sWalkDt / kChaseSpeedTau);
            sChaseSpeed += (targetSpeed - sChaseSpeed) * speedK;
            // The orbit the mouse left is allowed while parked and swings back behind the car once it is actually
            // driving (the same 30 Hz rate at any frame rate).
            // Not while the player is still turning it.
            if (sLookAgo > 0.8f)
            {
                sOrbit *= expf(-(0.004f + 0.030f * sChaseSpeed) * 30.0f * sWalkDt);
            }
            // Turn 1033: the pitch swings back as well once the look has rested: a glance at the sky or at the pavement
            // on foot stayed for the whole drive, with the camera down at the bumper or the road out of the picture.
            if (sLookAgo > 0.8f && !sApiCamera)
            {
                sPitch += (kDefaultPitch - sPitch) * (1.0f - expf(-(0.004f + 0.030f * sChaseSpeed) * 30.0f * sWalkDt));
            }
            const float target = heading + sOrbit;
            float diff = target - sYaw;
            while (diff > 3.14159265f)
            {
                diff -= 6.28318531f;
            }
            while (diff < -3.14159265f)
            {
                diff += 6.28318531f;
            }
            sYaw += diff * (1.0f - expf(-sWalkDt / kChaseFollowTau));
        }
        else
        {
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): no speed for the camera extras in the top-down view
            sChaseSpeed = 0.0f;
        }
    }
    else
    {
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): no car, no speed for the camera extras
        sChaseSpeed = 0.0f;
        // Out of the car the view is the player's own while he stands: the mouse turns it all the way round him and
        // — because the 3D aim only turns the body while he is attacking (twin_stick.cpp, Aim) — the body keeps its
        // facing, so the character can be looked at from the front. The moment he walks the view swings back behind
        // his shoulders, the way the follow camera of the third-person games this view is modelled on does: the
        // angle between the view and his own facing is closed at a rate that grows with his speed, and a body that
        // teleported (a respawn, the scripted test) is not a step to chase.
        sOrbit = 0.0f;
        // On foot the view belongs to the mouse and the body turns to face it (twin_stick.cpp), so the view no
        // longer swings after the character's heading: that follow is what turned A and D into camera rotation
        // instead of strafing — with the keyboard. The pad's movement stick is another matter (turn 859): it has to
        // steer him, so while he walks on it and the look input is at rest the view trails round behind his own
        // facing. The stick's frame is the camera's (twin_stick.cpp), so holding it left keeps him turned off it —
        // he turns left, the view comes after him and he keeps curving, the way the console games of the era ran.
        // While he aims the view stays on the crosshair, and standing he can still be looked at from the front.
        // PLAN-VR: nor in the headset, whose head looks where the player does.
        if (!topDown3D && !PortVR::Running() && !getenv("REG2_3D_NOFOLLOWPAD") && pSprite && port_MoveStickDeflected() &&
            sLookAgo > kFootFollowIdle && pPed->mGameObject && pPed->mGameObject->mVelocity.mValue > 0 && !TppAiming() &&
            !(pPed->mPlayer && pPed->mPlayer->mNowAttackPressed))
        {
            float diff = ToF(pSprite->mRotation.rValue) * kAng16ToRadians - sYaw;
            while (diff > 3.14159265f)
            {
                diff -= 6.28318531f;
            }
            while (diff < -3.14159265f)
            {
                diff += 6.28318531f;
            }
            sYaw += diff * (1.0f - expf(-sWalkDt / kFootFollowTau));
        }
    }
    // REG2_3D_WALKTEST=1: hold the forward key and log, every ten frames, the camera's yaw against the body's own
    // facing — the two numbers the follow camera is supposed to bring together while he walks.
    if (getenv("REG2_3D_WALKTEST"))
    {
        static int sWalkFrame;
        const int frame = sWalkFrame++;
        if (frame == 10)
        {
            port_PushKey(0xC8, true); // DIK_UP
        }
        if (frame == 60)
        {
            port_PushKey(0xCB, true); // DIK_LEFT: turn while walking
        }
        if (frame == 120)
        {
            port_PushKey(0xCB, false);
        }
        if (frame % 10 == 0 && pPed && pPed->GetSprite())
        {
            const float body = ToF(pPed->GetSprite()->mRotation.rValue) * kAng16ToRadians;
            LogLine("[walktest] frame %d yaw %.3f body %.3f diff %.3f follow %d pos %.2f %.2f\n", frame, sYaw, body,
                    body - sYaw, PortSettings::FollowCamera() ? 1 : 0, ToF(pPed->GetSprite()->mXy.x),
                    ToF(pPed->GetSprite()->mXy.y));
        }
    }
    // REG2_3D_STRAFETEST=1: hold only the left key, then only the back key, and log the camera's yaw against the
    // body's own facing and the position — A and D must side-step and S backpedal without turning the view or body.
    if (getenv("REG2_3D_STRAFETEST"))
    {
        static int sStrafeFrame;
        const int frame = sStrafeFrame++;
        if (frame == 10)
        {
            port_PushKey(0xCB, true); // DIK_LEFT: strafe left
        }
        if (frame == 70)
        {
            port_PushKey(0xCB, false);
            port_PushKey(0xD0, true); // DIK_DOWN: backpedal
        }
        if (frame == 130)
        {
            port_PushKey(0xD0, false);
        }
        if (frame % 10 == 0 && pPed && pPed->GetSprite())
        {
            const float body = ToF(pPed->GetSprite()->mRotation.rValue) * kAng16ToRadians;
            LogLine("[strafe] frame %d yaw %.3f body %.3f pos %.2f %.2f\n", frame, sYaw, body,
                    ToF(pPed->GetSprite()->mXy.x), ToF(pPed->GetSprite()->mXy.y));
        }
    }
    // REG2_3D_ENTERTEST=1: tap the enter/exit key every second and log whether the player got into a car. The
    // headless run never boards one by itself, and "the game freezes when boarding" needs the car path exercised.
    if (getenv("REG2_3D_ENTERTEST"))
    {
        static int sEnterFrame;
        static int sEnterHold;
        const int f = sEnterFrame++;
        const bool inCarNow = pPed && pPed->get_car() != nullptr;
        if ((f % 45) == 5)
        {
            port_PushKey(0x1C, true); // DIK_RETURN, the enter/exit binding
            sEnterHold = 6;
        }
        if (sEnterHold > 0 && --sEnterHold == 0)
        {
            port_PushKey(0x1C, false);
        }
        if ((f % 45) == 0)
        {
            LogLine("[entertest] frame %d inCar %d\n", f, inCarNow ? 1 : 0);
        }
    }
    // REG2_3D_STEERTEST: press forward, then forward and left, and log which way the car actually turns against the
    // camera's own right vector. "Steering is inverted" is a claim about what the screen shows, so it is measured
    // the same way the player sees it: a turn toward camera-right after pressing left is an inverted steer.
    if (getenv("REG2_3D_STEERTEST"))
    {
        static int sFrame = 0;
        static float sYawBefore = 0.0f;
        static bool sWasTurning = false;
        const bool inCar = pPed->get_car() != nullptr;
        const int phase = sFrame < 60 ? 0 : (sFrame < 130 ? 1 : (sFrame < 200 ? 2 : 3));
        if (getenv("REG2_3D_STEERPROBE") && sFrame % 60 == 0)
        {
            LogLine("[steerprobe] frame %d inCar %d yaw %.3f\n", sFrame, inCar ? 1 : 0,
                    ToF(pSprite->mRotation.rValue) * kAng16ToRadians);
        }
        if (sFrame == 60)
        {
            port_PushKey(0xC8, true);  // DIK_UP
        }
        if (sFrame == 130)
        {
            port_PushKey(0xCB, true);  // DIK_LEFT
            sYawBefore = ToF(pSprite->mRotation.rValue) * kAng16ToRadians;
        }
        if (sFrame == 200)
        {
            port_PushKey(0xCB, false);
            port_PushKey(0xC8, false);
        }
        if (sFrame > 130 && sFrame % 10 == 0 && sFrame <= 200)
        {
            const float now = ToF(pSprite->mRotation.rValue) * kAng16ToRadians;
            float delta = now - sYawBefore;
            while (delta > 3.14159265f)
            {
                delta -= 6.28318531f;
            }
            while (delta < -3.14159265f)
            {
                delta += 6.28318531f;
            }
            LogLine("[steertest] frame %d phase %d inCar %d: yaw %.3f -> %.3f (delta %+.4f rad), pressed %s\n", sFrame,
                    phase, inCar ? 1 : 0, sYawBefore, now, delta, sFrame >= 130 ? "forward+LEFT" : "forward");
            sWasTurning = true;
        }
        (void)sWasTurning;
        sFrame++;
    }
    PortPass3D::Vec3 focus = {ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), FollowedZ(pSprite) + kFocusHeight};
    // In the middle of a car's body (kCarFocusShare), and over the tank's turret.
    const int vehicle = pPed->get_car() ? PortModels3D::FindCar(pPed->get_car()->mCarInfoIdx) : -1;
    const float roof = vehicle >= 0 ? fminf(ModelTopHeight(vehicle, 1.0f, 0.0f), kCarRoofMax) : 0.0f;
    const float overCar = roof > 0.0f ? roof * kCarFocusShare - kFocusHeight : 0.0f;
    // Not through the deck of a low bridge.
    const gmp_block_info* pBlock = BlockOrNull(static_cast<int>(floorf(focus.mX)), static_cast<int>(floorf(focus.mY)),
                                               static_cast<int>(floorf(focus.mZ)));
    const bool deck = IsSolidBlock(pBlock) && !IS_GRADIENT_SLOPE(pBlock->mSlopeType);
    const float tankDown = fminf(fmaxf(-(sViewPitch + kTankPitch), 0.0f), 1.2f);
    const float tankLift = fminf(fmaxf(kTankGunTop + kTankGunReach * tanf(tankDown) - kFocusHeight, kTankFocusLift), kTankFocusLiftMax);
    sFocusLift = sInTank && !deck ? tankLift : deck ? fminf(overCar, 0.0f) : overCar;
    focus.mZ += sFocusLift;
    // REG2_3D_CAMAT=x,y,z: the camera looks at a cell instead of the player, so a cell the telemetry named (a wall
    // with no geometry, a model) can be looked at without walking there.
    if (const char* pCamAt = getenv("REG2_3D_CAMAT"))
    {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (sscanf(pCamAt, "%f,%f,%f", &x, &y, &z) == 3)
        {
            focus.mX = x + 0.5f;
            focus.mY = y + 0.5f;
            focus.mZ = z + 0.5f;
        }
    }
    sFocus[0] = focus.mX;
    sFocus[1] = focus.mY;
    sFocus[2] = focus.mZ;
    sFocusValid = true;
    // The view change faces the camera the way the player's sprite is turned: the same angle the body and the car
    // model are drawn with, so the third-person view starts behind his back whichever way he looks when V is pressed.
    if (sSnapYaw)
    {
        sSnapYaw = false;
        // The body's own angle: its sprite only turns the step after a teleport has moved it.
        sYaw = ToF(pPed->GetRotation().rValue) * kAng16ToRadians;
        sOrbit = 0.0f;
        LogLine("[render3d] view: camera yaw %.3f, the player's own facing\n", sYaw);
    }
    sFocusAngle = PortInterp::DrawnTurn(pSprite) * kAng16ToRadians; // PLAN-VR stage 1
    // PLAN-VR: the car he sits in, or he himself on foot, is there even while the game's own camera is still on its way to
    // him (a jump across the city): without the car there is no seat, and the headset fell back to the flat screen.
    // Before the headset's camera and hands: added after them, he had no body in the frame for the hands to go on.
    if (sTppOn && pPed)
    {
        Car* pOwn = pPed->get_car();
        Sprite* pS = pOwn ? pOwn->mCarSprite : (PortVR::Running() ? pPed->GetSprite() : nullptr);
        if (pS && !pS->mpVisualShape && PortVR::Running())
        {
            pS->EnsureVisualShape(); // the corpse of a player whom the game has not drawn since he died
        }
        if (pS && pS->mpVisualShape && std::find(sSpritesSeen.begin(), sSpritesSeen.end(), pS) == sSpritesSeen.end())
        {
            HideSprite(pS);
        }
    }
    if (sSeatEyeAge == 0)
    {
        // Against this frame's focus: against the last one's (until turn 1124) a car that climbed fast had the eye as much
        // too high as it had climbed in that frame, up to the roof and through it.
        sSeatEye[2] = sSeatEyeZ - (focus.mZ - sFocusLift - kFocusHeight);
    }
    sSeatEyeAge += sSeatEyeAge < 1000 ? 1 : 0;
    sCabinTestAge += sCabinTestAge < 1000 ? 1 : 0;
    PortPass3D::Camera camera;
    const bool inHeadset = PortVR::Running() && sTppOn && !topDown3D && !sApiCamera;
    PortVRPlay::Scene vrScene;
    if (inHeadset)
    {
        // PLAN-VR: the stick's turn, the room he moves about in, and the cut into a car and out of it.
        HeadsetScene(pPed, &vrScene);
        StepAway(gGame_0x40->mDrawPlayer, focus);
        vrScene.mAway = sAway;
        vrScene.mView = sVrView;
        if (sVrView && gGame_0x40->mDrawPlayer && gGame_0x40->mDrawPlayer->mWastedOrBusted)
        {
            vrScene.mAway = gGame_0x40->mDrawPlayer->mBusted ? 2 : 1;
        }
        const float turned = PortVRPlay::BeginFrame(vrScene);
        if (sVrView == PortVRPlay::kViewAbove)
        {
            sYaw = kTopDownYaw;
            sOrbit = 0.0f;
        }
        else if (sVrView == PortVRPlay::kViewBehind && vrScene.mInCar)
        {
            // Round the car, back behind it once it drives and the stick rests.
            sLookAgo = turned != 0.0f ? 0.0f : sLookAgo;
            OrbitCar(turned);
        }
        else
        {
            sYaw += turned;
        }
        if (sAway)
        {
            sYaw = sAwayYaw;
        }
        else if (vrScene.mInCar && !sVrView)
        {
            sYaw = sFocusAngle; // the seat turns with the car, not after it
            if (vrScene.mGunRoom)
            {
                sYaw += sRoomTurn; // as it has just been drawn; the stick's turn is the next frame's
                sRoomTurn += turned;
            }
            sOrbit = 0.0f;
        }
        else if (!sVrView && PortSettings::VrComfort() < 2)
        {
            TurnIntoCar();
        }
        sViewYaw = sYaw;
        sViewPitch = sPitch = sVrView == PortVRPlay::kViewBehind ? kVrBehindPitch : 0.0f;
        sViewReady = true;
        vrScene.mYaw = sYaw;
    }
    else
    {
        sAway = 0;
        if (EyeViewNow() && !sApiCamera)
        {
            TurnIntoCar();
        }
    }
    LeanWithCar();
    if (inHeadset && sVrView == PortVRPlay::kViewAbove)
    {
        CameraAbove(focus, &camera, ViewAspect());
    }
    else
    {
        if (PortPhoto::Active())
        {
            PhotoCamera(focus, &camera);
        }
        else
        {
            BuildCamera(focus, &camera, ViewAspect());
        }
        // Seen from the eyes a car or a passer-by he walks up to stays solid; on the camera's way in and out they still give way.
        PortModels3DDraw::SetNearSolid((EyeViewNow() && sEyeDiveDir == 0) || PortPhoto::Active());
        if (EyeViewNow())
        {
            SwayWithLook(camera);
        }
    }
    // PLAN-VR stage 2: in first person the head's pose goes on top of the game's eye and heading, before anything
    // is culled or lit for the camera.
    const bool outside = inHeadset && sVrView != PortVRPlay::kViewEyes;
    PortPass3D::SetEyeFrame(EyeViewNow() || sAway || outside || sCabinTestAge <= 2);
    const PortPass3D::Camera gameCamera = camera;
    const float headScale = outside && sVrView == PortVRPlay::kViewAbove ? kVrAboveScale : 1.0f / kMetresPerCell;
    const float headPitch = outside && sVrView == PortVRPlay::kViewAbove ? -kVrAboveTilt : sSeatLean[0];
    const bool headset = (EyeViewNow() || sAway || outside || sCabinTestAge <= 2) && !sTopDownGamePose &&
                         PortVR::HeadCamera(&camera, headScale, headPitch, sSeatLean[1]);
    if (headset && !PortPass3D::Ensure(pRenderer)) // the first frame in the headset: from the window's size to an eye's
    {
        AdvanceScript(false);
        return;
    }
    sHeadPitchOn = headset;
    if (headset)
    {
        const float z = camera.mFwd.mZ < -1.0f ? -1.0f : (camera.mFwd.mZ > 1.0f ? 1.0f : camera.mFwd.mZ);
        sHeadPitch = asinf(z);
        const float headRadius = 0.026f; // about the 11 cm from the eyes' middle to the side of the head
        if (inHeadset && !outside && CameraBlocked(camera.mEye, headRadius, 0.012f) && PortVRPlay::HeadOut(vrScene, headRadius))
        {
            camera = gameCamera;
            PortVR::HeadCamera(&camera, headScale, headPitch, sSeatLean[1]);
        }
        sHeadInWall = !outside && CameraBlocked(camera.mEye, 0.012f, 0.012f);
    }
    PortPass3D::Camera aimCamera = camera, leftCamera = camera;
    bool leftAims = false;
    if (headset && outside)
    {
        if (sVrView == PortVRPlay::kViewAbove)
        {
            AimFromAbove(focus, pPed, &aimCamera);
        }
    }
    else if (headset && inHeadset && !sAway)
    {
        leftAims = PortVRPlay::PlaceHands(vrScene, &aimCamera, &leftCamera);
    }
    if (sTopDownGamePose)
    {
        // Turn 294: the audit's 3D top-down frame drawn from the game's own camera — its height above the ground
        // and its focal — so the crop the audit compares against the 2D frame is the same picture, wall lean and all.
        const TopDownPose top = CurrentTopDownPose();
        const float d = top.mHeight - focus.mZ > 0.5f ? top.mHeight - focus.mZ : 0.5f;
        const PortPass3D::Vec3 f = CameraForward(kTopDownYaw, kTopDownPitch);
        camera.mEye = {focus.mX - f.mX * d, focus.mY - f.mY * d, focus.mZ - f.mZ * d};
        BuildCameraBasis(kTopDownYaw, kTopDownPitch, &camera);
        camera.mTanHalfFov = top.mTanHalfFov;
        if (sTopDown3D)
        {
            // Turn 355: the real 2D view puts the eye where the game's own camera is (it follows and leads the
            // player, and stops at the map edge — focus is only the player) and uses the screen's own aspect; the
            // game's 2D projection is the pinhole camera CurrentTopDownPose describes, north up, +x right.
            if (gViewCamera && gViewCamera->mScreenPxWidth > 0 && gViewCamera->mScreenPxHeight > 0)
            {
                camera.mEye = {gViewCamera->mCurPos.mX.ToFloat(), gViewCamera->mCurPos.mY.ToFloat(), top.mHeight};
            }
            camera.mValid = true;
        }
    }
    // Only while the view really is the 3D one: the top-down frame after a finished climb keeps sSwoop at 0, and
    // the top-down camera pose above is the one that frame wants (the dive's own t = 0 pose is the same pose, but
    // the top-down 3D view has its own eye, lens and aspect set above).
    if (sSwoop < 1.0f && sTppOn)
    {
        SwoopCamera(focus, &camera, sSwoop, CurrentTopDownPose());
    }
    // REG2_3D_SWOOPDBG=1: the camera of every frame, so the view change can be read frame by frame instead of only
    // seen — where the eye is, where it looks and how far the swoop clock has run.
    if (getenv("REG2_3D_SWOOPDBG"))
    {
        LogLine("[swoopdbg] f %d tpp %d swoop %.4f dir %d yaw %.4f pitch %.4f eye %.4f %.4f %.4f fwd %.4f %.4f %.4f "
                "focus %.4f %.4f %.4f\n",
                sFrameCounter, sView3DOn == 1 ? 1 : 0, sSwoop, sSwoopDir, sYaw, sPitch, camera.mEye.mX, camera.mEye.mY,
                camera.mEye.mZ, camera.mFwd.mX, camera.mFwd.mY, camera.mFwd.mZ, focus.mX, focus.mY, focus.mZ);
    }
    PortPass3D::SetCamera(camera);
    // Turn 933: the HUD's card of what the crosshair rests on is resolved after the model passes below — HideSprite
    // (before this function) notes the cars and bodies, AddCraneArt / AddStaticObjectModels note the props, and the
    // ray has to choose among all of them at once (ResolveAimedSprite).
    // PLAN-VR: in the headset it is the gun's own barrel that aims
    sLeftAim.mValid = false;
    if (leftAims)
    {
        ResolveLeftAim(leftCamera, pPed);
    }
    ResolveAimedPed(headset && inHeadset ? aimCamera : camera, pPed); // reG2-3D (turn 775): the aim assist's lock for the next step's aim and the reticle
    if (headset && inHeadset && sVrView == PortVRPlay::kViewAbove)
    {
        EmitAimLine(camera, focus);
    }
    else if (headset && inHeadset)
    {
        PortVRPlay::DrawSmoke(vrScene.mDt);
        EmitAimDot(aimCamera);
        if (leftAims)
        {
            sAimDotLeft = true;
            EmitAimDot(leftCamera);
            sAimDotLeft = false;
        }
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER's fog wisps around the view and the pass's fog from the weather
    PortWeather::Add3D(&camera.mEye.mX, &camera.mFwd.mX, &focus.mX, camera.mTanHalfFov, camera.mAspect);
    // The game draws the sprites only inside its own view; the 3D view sees much further, so a street lamp's post and
    // glow turned up only when the sprite layer reached them — the "lights pop in" of a night street. Objects the game
    // has already shaped are drawn here within reach, by HideSprite like the near ones: a skid mark lies flat. Nothing
    // is allocated for them: the shape comes from the game's own pool, which is finite and belongs to it.
    // Not in the frame that ends the way back up: HideSprite would switch to the top-down view in the middle of it.
    // reG2-3D (turn 858): sTppOn, not the 3D VIEW setting: a train ride's top-down keeps the setting at 3D but draws
    // the top-down frame, which must not have the 3D view's own prop cards in it.
    if (sTppOn && gObject_2C_Pool && gTextureCache_15D8)
    {
        const float reach = 46.0f;
        EndShots();
        for (Object* pObject = gObject_2C_Pool->GetFirstUsed(); pObject; pObject = pObject->mpNext)
        {
            Sprite* pS = pObject->mSprite;
            // Turn 1068: the game draws no picture for a shotgun's pellets, only the sparks where they end, down on the
            // road: in 3D each one has its tracer from the barrel, and the sparks are put at the end of it.
            if (pS && pObject->mModel == objects::shotgun_bullet_192 && pObject->mObj3c)
            {
                f32 at[3], dir[3];
                ShotFromBarrel(pS, at, dir);
                const f32 x = ToF(pS->mXy.x), y = ToF(pS->mXy.y), z = SpriteZ(pS);
                sRocketPath[sRocketPoints++ % 256] = {{x, y, z}, {at[0] - x, at[1] - y, at[2] - z}, sFrameCounter};
                EmitTracer(pS);
                continue;
            }
            // Not its helpers (an explosion's anchor, an invisible bullet): those are in no draw list of the game's.
            if (!pS || !pS->mpVisualShape || !pS->IsTypeAbove1() ||
                pObject->mDefinition->mCollisionBucketCategory == collision_bucket_category::none_2)
            {
                continue;
            }
            // The modelled static props (traffic lights, phones, shrubs, the crusher...) are drawn as their 3D models
            // from the whole pool by AddStaticObjectModels; a billboard card here would sit on the model.
            if (!sSpriteLook && pObject->mDefinition && StaticPropModel(pObject->mDefinition->mObjectIdx, nullptr) >= 0)
            {
                continue;
            }
            bool seen = false;
            for (size_t i = 0; i < sSpritesSeen.size(); i++)
            {
                if (sSpritesSeen[i] == pS)
                {
                    seen = true;
                    break;
                }
            }
            if (seen)
            {
                continue;
            }
            const float dx = ToF(pS->mXy.x) - focus.mX;
            const float dy = ToF(pS->mXy.y) - focus.mY;
            if (dx * dx + dy * dy <= reach * reach)
            {
                HideSprite(pS);
            }
        }
    }
    sSpritesSeen.clear();
    sRiders.clear();
    if (!sTopDown3D)
    {
        // The top-down view keeps the game's own (2D) sound listener: the camera above the character would put the
        // ear nine cells in the air.
        UpdateSound3DMode(true);
        UpdateSoundListener(camera, pPed);
    }
    {
        static bool sCamLogged;
        if (!sCamLogged)
        {
            sCamLogged = true;
            LogLine("[render3d] cam: eye %.2f %.2f %.2f focus %.2f %.2f %.2f fwd %.2f %.2f %.2f dist %.2f pitch "
                    "%.2f\n",
                    camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ, focus.mX, focus.mY, focus.mZ, camera.mFwd.mX,
                    camera.mFwd.mY, camera.mFwd.mZ, sDistance, sPitch);
        }
        if (const char* pCamDbg = getenv("REG2_3D_CAMDBG"))
        {
            static int sCamDbg;
            // 1: every 15th frame; 2: every frame (for a jump measured frame to frame, not only per 15).
            const int every = atoi(pCamDbg) >= 2 ? 1 : 15;
            if ((sCamDbg++ % every) == 0)
            {
                const float fz = camera.mFwd.mZ > 1.0f ? 1.0f : (camera.mFwd.mZ < -1.0f ? -1.0f : camera.mFwd.mZ);
                LogLine("[camdbg] f %d yaw %.4f pitch %.4f view %.4f yawfit %.4f distance %.3f wanted %.2f eye "
                        "%.3f %.3f %.3f focus %.3f %.3f %.3f bonnet %.2f headroom %.2f\n",
                        sFrameCounter, sViewYaw, asinf(fz), sViewPitch, sYawFit, sCameraDistanceNow,
                        sDistance * sDistanceScale * (FootView() ? kFootBoomScale : 1.0f), camera.mEye.mX, camera.mEye.mY,
                        camera.mEye.mZ, focus.mX, focus.mY, focus.mZ, sBonnet, CeilingHeadroom(focus));
            }
        }
    }

    {
        static bool sDumped = false;
        if (!sDumped && getenv("REG2_3D_SUNDBG"))
        {
            sDumped = true;
            DumpSunCycle();
        }
    }
    UpdateLighting(focus);
    const PortDayNight::LevelLighting& levelLight = sLevelLight;

    // The character's facing is the game's own business: the aim hook (PortTwinStick) points it along the camera, so
    // the body turns at the game's own speed instead of being snapped to the mouse.

    // The bodies and the vehicles were registered by the sprite hook while the game drew its own layer this frame.
    if (!PortModels3DDraw::Ensure(gl) && !PortModels3DDraw::SpritesInsteadOfModels() && !sReportedModelFailure)
    {
        sReportedModelFailure = true;
        LogLine("[render3d] models program failed to build: the sprites stay (shader error above)\n");
    }
    {
        static bool sDumped;
        if (!sDumped && getenv("REG2_3D_POOLDBG"))
        {
            sDumped = true;
            DumpObjectPool();
        }
        if (!sDumped && getenv("REG2_3D_DEFDBG"))
        {
            DumpObjectDefinitions();
        }
    }
    // REG2_3D_TESTBUSH=1: puts one bush object of the game's own kind in front of the camera, so the model hook can
    // be checked in a level that has no bushes of its own (this district has none in the object pool at all).
    if (getenv("REG2_3D_TESTBUSH"))
    {
        static bool sSpawned;
        if (!sSpawned && gObject_5C && gMap_0x370)
        {
            sSpawned = true;
            const float x = focus.mX + camera.mFwd.mX * 1.8f;
            const float y = focus.mY + camera.mFwd.mY * 1.8f;
            const Fix16 fz = gMap_0x370->FindGroundZForCoord(Fix16(x), Fix16(y));
            Object* pBush = gObject_5C->NewPhysicsObj(objects::bush_11, Fix16(x), Fix16(y), fz, Ang16(0));
            LogLine("[render3d] test bush: %s at %.2f %.2f z %.2f\n", pBush ? "spawned" : "refused", x, y, ToF(fz));
        }
    }
    // REG2_3D_TESTCRANE=<angle> | <x>,<y>[,<angle>]: puts one of the game's own dock cranes in the level, so the crane
    // models can be checked where the script has not created one (a district whose crane has not been set up yet).
    // The angle swings the jib, exactly as the script's crane does when it moves a car; a cell puts the crane there
    // instead of beside the player.
    if (const char* pTestCrane = getenv("REG2_3D_TESTCRANE"))
    {
        static bool sSpawnedCrane;
        if (!sSpawnedCrane && gCranePool_D9C && gMap_0x370 && gObject_5C)
        {
            sSpawnedCrane = true;
            float cx = focus.mX + camera.mRight.mX * 5.0f + camera.mFwd.mX * 1.0f;
            float cy = focus.mY + camera.mRight.mY * 5.0f + camera.mFwd.mY * 1.0f;
            float deg = static_cast<float>(atof(pTestCrane));
            if (strchr(pTestCrane, ',') != nullptr)
            {
                deg = 0.0f;
                if (sscanf(pTestCrane, "%f , %f , %f", &cx, &cy, &deg) < 2)
                {
                    cx = focus.mX + camera.mRight.mX * 5.0f + camera.mFwd.mX * 1.0f;
                    cy = focus.mY + camera.mRight.mY * 5.0f + camera.mFwd.mY * 1.0f;
                }
            }
            Crane* pCrane = gCranePool_D9C->NewCrane(Fix16(cx), Fix16(cy));
            if (pCrane)
            {
                const Ang16 angle(static_cast<s16>(deg * 65536.0f / 360.0f));
                pCrane->mCraneAngle = Ang16::Ang16_to_Fix16(angle);
                pCrane->mCraneAngleTarget = pCrane->mCraneAngle;
                // The crane's own service swings an idle crane back to its home angle: hold the jib where the test put
                // it, so a jib angle can be checked by running the game twice.
                pCrane->mHomeAngle = pCrane->mCraneAngle;
                pCrane->mHookRadius = Crane::kHomeHookRadius;
                pCrane->mHookRadiusTarget = pCrane->mHookRadius;
                pCrane->UpdateCraneSprites();
                LogLine("[render3d] test crane: spawned at %.1f %.1f, jib %.0f deg\n", cx, cy, deg);
                if (getenv("REG2_3D_CRANEDBG"))
                {
                    Object* parts[11] = {pCrane->mRotorObj, pCrane->mPartObj0, pCrane->mPartObj1, pCrane->mPartObj2,
                                         pCrane->mPartObj3, pCrane->mPartObj4, pCrane->mPartObj5, pCrane->mPartObj6,
                                         pCrane->mPartObj7, pCrane->mPartObj8, pCrane->mCounterweightObj};
                    for (int i = 0; i < 11; i++)
                    {
                        if (!parts[i] || !parts[i]->mSprite)
                        {
                            LogLine("[cranedbg] part %d: none\n", i);
                            continue;
                        }
                        Sprite* pS = parts[i]->mSprite;
                        LogLine("[cranedbg] part %d: obj %d sprite %d at %.2f %.2f z %.2f rot %d shape %d\n", i,
                                parts[i]->mDefinition ? parts[i]->mDefinition->mObjectIdx : -1,
                                static_cast<int>(pS->mTypeSpriteIdx), ToF(pS->mXy.x), ToF(pS->mXy.y), ToF(pS->mZpos),
                                static_cast<int>(pS->mRotation.rValue), pS->mpVisualShape ? 1 : 0);
                    }
                    LogLine("[cranedbg] angle %.3f hook %.2f %.2f z %.2f; base %.2f %.2f z %.2f\n",
                            pCrane->mCraneAngle.ToFloat(),
                            pCrane->mHookObj && pCrane->mHookObj->mSprite ? ToF(pCrane->mHookObj->mSprite->mXy.x) : -1.f,
                            pCrane->mHookObj && pCrane->mHookObj->mSprite ? ToF(pCrane->mHookObj->mSprite->mXy.y) : -1.f,
                            pCrane->mHookObj && pCrane->mHookObj->mSprite ? ToF(pCrane->mHookObj->mSprite->mZpos) : -1.f,
                            pCrane->mCraneBaseObj && pCrane->mCraneBaseObj->mSprite
                                ? ToF(pCrane->mCraneBaseObj->mSprite->mXy.x)
                                : -1.f,
                            pCrane->mCraneBaseObj && pCrane->mCraneBaseObj->mSprite
                                ? ToF(pCrane->mCraneBaseObj->mSprite->mXy.y)
                                : -1.f,
                            pCrane->mCraneBaseObj && pCrane->mCraneBaseObj->mSprite
                                ? ToF(pCrane->mCraneBaseObj->mSprite->mZpos)
                                : -1.f);
                }
            }
            else
            {
                LogLine("[render3d] test crane: refused\n");
            }
        }
    }
    // REG2_3D_TESTPHONE=1: puts one idle phone booth object of the game's own kind in front of the camera, so the
    // model and its handset glow can be checked where no phone of the level is near (blue_phone_not_ringing_163).
    if (getenv("REG2_3D_TESTPHONE"))
    {
        static bool sSpawnedPhone;
        if (!sSpawnedPhone && gObject_5C && gMap_0x370)
        {
            sSpawnedPhone = true;
            const float x = focus.mX + camera.mFwd.mX * 1.8f;
            const float y = focus.mY + camera.mFwd.mY * 1.8f;
            const Fix16 fz = gMap_0x370->FindGroundZForCoord(Fix16(x), Fix16(y));
            Object* pPhone =
                gObject_5C->NewPhysicsObj(objects::blue_phone_not_ringing_163, Fix16(x), Fix16(y), fz, Ang16(0));
            LogLine("[render3d] test phone: %s at %.2f %.2f z %.2f\n", pPhone ? "spawned" : "refused", x, y,
                    ToF(fz));
        }
    }
    // REG2_3D_TESTOBJ=<idx>[,<idx>...]: puts those game objects in a row in front of the camera, so a prop model
    // can be checked where its own level does not have it in the pool (the crusher's pistons, the stair roadblock).
    if (const char* pTestObj = getenv("REG2_3D_TESTOBJ"))
    {
        static bool sSpawnedObj;
        if (!sSpawnedObj && gObject_5C && gMap_0x370 && *pTestObj)
        {
            sSpawnedObj = true;
            int slot = 0;
            const char* p = pTestObj;
            while (*p && slot < 8)
            {
                const int idx = atoi(p);
                while (*p && *p != ',')
                {
                    p++;
                }
                if (*p == ',')
                {
                    p++;
                }
                if (idx <= 0)
                {
                    continue;
                }
                const float off = (static_cast<float>(slot) - 0.5f) * 1.6f;
                const float x = focus.mX + camera.mFwd.mX * 2.2f + camera.mRight.mX * off;
                const float y = focus.mY + camera.mFwd.mY * 2.2f + camera.mRight.mY * off;
                const Fix16 fz = gMap_0x370->FindGroundZForCoord(Fix16(x), Fix16(y));
                Object* pObj = gObject_5C->NewPhysicsObj(idx, Fix16(x), Fix16(y), fz, Ang16(0));
                LogLine("[render3d] test obj %d: %s at %.2f %.2f z %.2f\n", idx, pObj ? "spawned" : "refused", x, y,
                        ToF(fz));
                slot++;
            }
        }
    }

    // REG2_3D_TESTNEWCAR=<x>,<y>[,<degrees>[,<carInfo>]]: spawns a game car at a cell once the camera comes near it,
    // and sets the player's own enter-car objective on it, so a car can be put on a particular spot (a ramp) and
    // driven in a hidden run; <degrees> is the facing (0 south, 90 east, 180 north, 270 west; Ang16 has 4 units a
    // degree, 1440 a circle), <carInfo> the car model (1 by default). Turn 615.
    if (const char* pNewCar = getenv("REG2_3D_TESTNEWCAR"))
    {
        static bool sSpawnedCar;
        static int sCarFrames;
        sCarFrames++;
        float x = 0.0f, y = 0.0f, deg = 0.0f;
        int carInfo = 1;
        const int got = sscanf(pNewCar, "%f,%f,%f,%d", &x, &y, &deg, &carInfo);
        // On a step, not a frame: a replay (turn 1086) then has the car as its recording had it.
        const u32 kCarStep = 60;
        // Waits for the camera to come near the spot (the run teleports the player there), so the car is not swept
        // away with the level start before anyone is there to see it.
        if (!sSpawnedCar && gCarManager_6C && gMap_0x370 && *pNewCar && got >= 2 && sCarFrames > 60 && PortFrameLoop::StepCount() >= kCarStep &&
            focus.mX > x - 25.0f && focus.mX < x + 25.0f && focus.mY > y - 25.0f && focus.mY < y + 25.0f)
        {
            sSpawnedCar = true;
                Ang16 ang;
                int units = static_cast<int>(deg * 4.0f + 0.5f);
                units %= 1440;
                if (units < 0)
                {
                    units += 1440;
                }
                ang.rValue = static_cast<s16>(units);
                Car* pNew = gCarManager_6C->SpawnCarAtCorrectZ(Fix16(x), Fix16(y), ang, carInfo);
                LogLine("[newcar] %s car info %d at %.2f %.2f facing %.0f deg: %s\n",
                        "spawn", carInfo, x, y, deg, pNew ? "ok" : "refused");
                if (pNew && pNew->mCarSprite)
                {
                    LogLine("[newcar] it sits at %.2f %.2f z %.2f\n", ToF(pNew->mCarSprite->mXy.x),
                            ToF(pNew->mCarSprite->mXy.y), ToF(pNew->mCarSprite->mZpos));
                    // REG2_3D_TESTGANG=<arrow colour 1..7>: hangs that gang's badge over the spawned car, as a gang
                    // mission's target car has it (Car::AttachGangIcon, objects 287..293).
                    if (const char* pGangIcon = getenv("REG2_3D_TESTGANG"))
                    {
                        pNew->AttachGangIcon(static_cast<u8>(atoi(pGangIcon)));
                        LogLine("[newcar] gang icon %s attached\n", pGangIcon);
                    }
                }
                // Ask the player's own enter-car objective to board it (the same objective the Enter key sets in
                // Player::HandleControls), so the state machine walks him in and drives it.
                if (pNew && pPed)
                {
                    pPed->SetObjective2(objectives_enum::no_obj_0);
                    pPed->SetObjective(objectives_enum::enter_car_as_driver_35);
                    pPed->SetTargetObjectiveCar(pNew);
                    pPed->set_enter_car_as_passenger(0);
                    pPed->set_target_car_door(0);
                    LogLine("[newcar] player told to board as driver\n");
            }
        }
    }
    // REG2_3D_TESTDAMAGEAREA=<digits>: the parts of the player's car the game's own damage breaks (Car::DamageArea: 0 and 1
    // the front corners with their headlights, 2 and 3 the rear ones, 4 the windscreen; 5 and 6 put its headlights and its brake lights on). Turn 1125.
    if (const char* pAreas = FRAME_ENV("REG2_3D_TESTDAMAGEAREA"))
    {
        Car* pDriven = pPed ? pPed->get_car() : nullptr;
        for (; pDriven && *pAreas; pAreas++)
        {
            const s32 area = *pAreas - '0';
            if (area >= 0 && area <= 4 && !pDriven->IsAreaDamaged(area))
            {
                pDriven->DamageArea(area);
            }
            else if (area == 5)
            {
                pDriven->HeadlightsOn();
            }
            else if (area == 6)
            {
                pDriven->BrakeLightsOn();
            }
        }
    }
    // REG2_3D_TESTFIRE=<frame>[,<cells>]: a fire (explosion_type::fire_3, the game's own burning-fire object) <cells>
    // ahead of the camera focus on the ground at that frame, and again every 600 frames after, so a hidden run can
    // watch a fire (and the 3D view's heat shimmer over it, turn 921) without a car to burn.
    if (const char* pTestFire = getenv("REG2_3D_TESTFIRE"))
    {
        static int sFireFrames;
        const int at = atoi(pTestFire);
        const char* pComma = strchr(pTestFire, ',');
        const float dist = pComma ? static_cast<float>(atof(pComma + 1)) : 2.5f;
        sFireFrames++;
        if (gObject_5C && gMap_0x370 && sFireFrames >= at && (sFireFrames - at) % 600 == 0)
        {
            const float x = focus.mX + camera.mFwd.mX * dist;
            const float y = focus.mY + camera.mFwd.mY * dist;
            const Fix16 fz = gMap_0x370->FindGroundZForCoord(Fix16(x), Fix16(y));
            Object* pFire = gObject_5C->CreateExplosion(Fix16(x), Fix16(y), fz, Ang16(0), explosion_type::fire_3, 0);
            LogLine("[testfire] %s fire at %.2f %.2f z %.2f (frame %d)\n", pFire ? "spawned" : "refused", x, y,
                    ToF(fz), sFrameCounter);
        }
    }
    // REG2_3D_TESTBLAST=<every>[,<cells>[,<type>]]: a large explosion (explosion_type::large_20) <cells> ahead of the camera
    // focus on the ground every <every> frames, so a hidden run can watch a blast's fireball, flash and glow.
    if (const char* pTestBlast = getenv("REG2_3D_TESTBLAST"))
    {
        static int sBlastFrames;
        const int every = atoi(pTestBlast) > 0 ? atoi(pTestBlast) : 120;
        const char* pComma = strchr(pTestBlast, ',');
        const float dist = pComma ? static_cast<float>(atof(pComma + 1)) : 2.5f;
        // A third number picks the game's explosion type: 18 small, 19 an item's, 20 large (the default).
        const char* pType = pComma ? strchr(pComma + 1, ',') : nullptr;
        const int type = pType ? atoi(pType + 1) : explosion_type::large_20;
        if (gObject_5C && gMap_0x370 && ++sBlastFrames % every == 0)
        {
            const float x = focus.mX + camera.mFwd.mX * dist;
            const float y = focus.mY + camera.mFwd.mY * dist;
            const Fix16 fz = gMap_0x370->FindGroundZForCoord(Fix16(x), Fix16(y));
            Object* pBlast = gObject_5C->CreateExplosion(Fix16(x), Fix16(y), fz, Ang16(0), type, 0);
            LogLine("[testblast] %s blast at %.2f %.2f z %.2f (frame %d)\n", pBlast ? "spawned" : "refused", x, y,
                    ToF(fz), sFrameCounter);
        }
    }
    // REG2_3D_TESTCARFIRE=<frame>: sets the player's own car alight at that frame - a car_fire_4 explosion attached
    // to the car, as Car::SpawnFire makes (without the fire brigade's dispatch) - so a hidden run can watch a burning
    // car on a ramp.
    if (const char* pCarFire = getenv("REG2_3D_TESTCARFIRE"))
    {
        static bool sBurned;
        if (!sBurned && gObject_5C && pPed && pPed->mCar && pPed->mCar->mCarSprite && sFrameCounter >= atoi(pCarFire))
        {
            Sprite* pCarSprite = pPed->mCar->mCarSprite;
            if (Object* pExplosion = gObject_5C->CreateExplosion(pCarSprite->mXy.x, pCarSprite->mXy.y, Fix16(4),
                                                                 Ang16(0), explosion_type::car_fire_4, 0))
            {
                pCarSprite->AttachSprite(pExplosion->mSprite, Fix16(0), Fix16(0), Ang16(0));
                sBurned = true;
                LogLine("[carfire] burning car at %.2f %.2f z %.2f (frame %d)\n", ToF(pCarSprite->mXy.x),
                        ToF(pCarSprite->mXy.y), ToF(pCarSprite->mZpos), sFrameCounter);
            }
        }
    }
    // REG2_3D_FIREDBG=1: a burning car's fire height against the car, every 30 frames — each attached fire
    // explosion's sprite z over the car sprite's, and the range of its fire particles' z over the car's.
    if (getenv("REG2_3D_FIREDBG"))
    {
        static int sFireDbgFrames;
        if ((sFireDbgFrames++ % 30) == 0)
        {
            for (int i = 0; gExplosionPool_7A8 && i < 40; i++)
            {
                if (!gExplosionPool_7A8->mbUsed[i])
                {
                    continue;
                }
                const Explosion& e = gExplosionPool_7A8->mExplosions[i];
                if (!e.mpObj2C || !e.mpObj2C->mSprite || !e.mpAttachedSprite)
                {
                    continue;
                }
                LogLine("[firedbg] type %d car z %.3f explosion z %.3f diff %.3f at %.2f %.2f\n", e.mType,
                        e.mpAttachedSprite->mZpos.ToFloat(), e.mpObj2C->mSprite->mZpos.ToFloat(),
                        e.mpObj2C->mSprite->mZpos.ToFloat() - e.mpAttachedSprite->mZpos.ToFloat(),
                        e.mpAttachedSprite->mXy.x.ToFloat(), e.mpAttachedSprite->mXy.y.ToFloat());
            }
            if (gParticle_4C_Pool)
            {
                f32 minDz = 1e9f, maxDz = -1e9f;
                int count = 0;
                for (Particle_4C* pPart = gParticle_4C_Pool->GetFirstUsed(); pPart; pPart = pPart->mpNext)
                {
                    if (pPart->mpExplosion && pPart->mpExplosion->mpAttachedSprite && pPart->mpOwnSprite)
                    {
                        const f32 dz = pPart->mpOwnSprite->mZpos.ToFloat() -
                                       pPart->mpExplosion->mpAttachedSprite->mZpos.ToFloat();
                        minDz = dz < minDz ? dz : minDz;
                        maxDz = dz > maxDz ? dz : maxDz;
                        count++;
                    }
                }
                if (count)
                {
                    LogLine("[firedbg] %d fire particles, own z - car z %.3f .. %.3f\n", count, minDz, maxDz);
                }
            }
        }
    }
    // REG2_3D_VIEWDBG=1: every 240 frames the game's view box (stretched by ViewBoundsReach in the 3D view), and how
    // many model instances the frame drew.
    if (getenv("REG2_3D_VIEWDBG"))
    {
        static int sViewDbgFrames;
        if ((sViewDbgFrames++ % 240) == 0 && gViewCamera)
        {
            LogLine("[viewbox] reach %.1f box %.1f..%.1f %.1f..%.1f models %d\n", ViewBoundsReach(),
                    gViewCamera->mViewBounds.mLeft.ToFloat(), gViewCamera->mViewBounds.mRight.ToFloat(),
                    gViewCamera->mViewBounds.mTop.ToFloat(), gViewCamera->mViewBounds.mBottom.ToFloat(),
                    PortModels3DDraw::Count());
        }
    }
    EmitScores();
    if (getenv("REG2_3D_TESTFX"))
    {
        // Six sample effect quads in front of the camera: smoke, fire, spark, water, flash, spent casing.
        static const float kFxColours[6][4] = {{0.55f, 0.55f, 0.55f, 0.70f},
                                               {1.00f, 0.90f, 0.70f, 1.00f},
                                               {1.00f, 0.80f, 0.40f, 1.00f},
                                               {0.72f, 0.88f, 1.00f, 0.80f},
                                               {1.00f, 0.92f, 0.70f, 0.90f},
                                               {0.86f, 0.70f, 0.36f, 1.00f}};
        for (int i = 0; i < 6; i++)
        {
            const float off = (static_cast<float>(i) - 2.5f) * 0.45f;
            PortModels3DDraw::AddEffect(i, focus.mX + camera.mFwd.mX * 1.6f + camera.mRight.mX * off,
                                        focus.mY + camera.mFwd.mY * 1.6f + camera.mRight.mY * off, focus.mZ + 0.15f,
                                        i == 5 ? 0.36f : 0.42f, i == 5 ? 0.12f : 0.42f, 0.0f, kFxColours[i], i != 0);
        }
    }
    if (const char* pTest = getenv("REG2_3D_TESTMODEL"))
    {
        // A single model held in front of the camera, for checking one file's geometry and colours.
        // REG2_3D_TESTCAR=<car model> picks the car by its number in the game's table instead of by the addons index:
        // the index is the directory order on disk, which says nothing about which car it is.
        const int test = getenv("REG2_3D_TESTPEDMODEL") ? PortModels3D::FindPed(atoi(getenv("REG2_3D_TESTPEDMODEL")))
                         : getenv("REG2_3D_TESTCAR") ? PortModels3D::FindCar(atoi(getenv("REG2_3D_TESTCAR")))
                                                     : atoi(pTest);
        // REG2_3D_TESTDIST: how far ahead of the camera the test model stands (1.6 cells by default); a wide car is
        // judged better from a few cells back, where the camera's own FOV does not bend it.
        static const float sTestDist = getenv("REG2_3D_TESTDIST") ? static_cast<float>(atof(getenv("REG2_3D_TESTDIST")))
                                                                   : 1.6f;
        // REG2_3D_TESTCABIN: the test car stands two cells south of the player, facing REG2_3D_TESTANGLE (0 here), and
        // the first-person camera sits at its cabin's eye point (BuildCamera): every car's view out, without driving.
        const bool testCabin = getenv("REG2_3D_TESTCABIN") != nullptr;
        const float testX = testCabin ? focus.mX : focus.mX + camera.mFwd.mX * sTestDist;
        const float testY = testCabin ? focus.mY + 2.0f : focus.mY + camera.mFwd.mY * sTestDist;
        // REG2_3D_TESTUP=<cells>: a test body lifted, to have its hands in the middle of the picture.
        const float testUp = getenv("REG2_3D_TESTUP") ? static_cast<float>(atof(getenv("REG2_3D_TESTUP"))) : 0.0f;
        const PortModels3D::Model* pTestModel = PortModels3D::Get(test);
        if (pTestModel && (pTestModel->mKind == 4 || pTestModel->mKind == 5))
        {
            // A tree or a shrub: static, so scale and facing are the whole pose.
            const char* pVegAngle = getenv("REG2_3D_TESTANGLE");
            PortModels3DDraw::Add(test, testX, testY, focus.mZ - 0.45f, 1.0f,
                                  pVegAngle ? static_cast<float>(atof(pVegAngle)) : 0.6f);
        }
        else if (pTestModel && pTestModel->mKind == 0)
        {
            static const float kTestCar[9][3] = {{0.62f, 0.13f, 0.12f}, {0.09f, 0.09f, 0.10f}, {0.82f, 0.83f, 0.86f},
                                                 {0.72f, 0.10f, 0.08f}, {0.18f, 0.17f, 0.18f}, {0.70f, 0.72f, 0.76f},
                                                 {0.82f, 0.80f, 0.72f}, {0.30f, 0.30f, 0.32f}, {0.10f, 0.11f, 0.13f}};
            const char* pAngle = getenv("REG2_3D_TESTANGLE");
            // The sprite the test car stands in for, so a model can be judged with its own art on its own roof:
            // REG2_3D_TESTSKIN=<car body sprite index>, palette and remap 0 as the atlas dump uses;
            // REG2_3D_TESTSKINREMAP=<remap variant> picks one of the car's remaps (the paint the game hands a live car
            // of that type — a strongly recoloured art the analyser has to read too).
            const STexture* pSkin = nullptr;
            if (const char* pSkinIdx = getenv("REG2_3D_TESTSKIN"))
            {
                if (gTextureCache_15D8)
                {
                    const int skinIdx = atoi(pSkinIdx);
                    const char* pRemap = getenv("REG2_3D_TESTSKINREMAP");
                    const int skinRemap = pRemap ? atoi(pRemap) : 0;
                    // Setting the variable at all (remap 0 included) picks the remapped art through
                    // GetRemappedTexture — remap 0 is the recoloured sprite a live car of the type wears; leaving
                    // it unset keeps the base-palette page.
                    if (pRemap && gTextureCache_15D8->mCarRemapTextures.mpTextures &&
                        skinRemap < gTextureCache_15D8->mCarRemapTextures.mRemapsPerSprite)
                    {
                        pSkin = gTextureCache_15D8->mCarRemapTextures.GetRemappedTexture(static_cast<s16>(skinIdx),
                                                                                         static_cast<s16>(skinRemap));
                    }
                    else
                    {
                        pSkin = gTextureCache_15D8->GetSpriteTexture(sprite_types_enum::car_2, skinIdx,
                                                                     palette_types_enum::sprites_2, 0);
                    }
                }
            }
            // With a skin the colours come from that sprite the way a live car's do (ReadCarLook: every part's colour
            // sampled per material class), so the test model's lacquer matches the art it wears instead of the fixed
            // red of kTestCar; without a skin the fixed colours stand.
            float testColours[9][3];
            memcpy(testColours, kTestCar, sizeof(testColours));
            if (pSkin)
            {
                ReadCarLook(pSkin, testColours);
            }
            // REG2_3D_TESTDAMAGE=0..1 shows the damage shading on the test car without having to crash one first.
            const char* pDamage = getenv("REG2_3D_TESTDAMAGE");
            const char* pLamps = getenv("REG2_3D_TESTLAMPS");
            float planWidth = 0.0f, planLength = 0.0f;
            if (gGtx_0x106C)
            {
                if (const car_info* pCarInfo = gGtx_0x106C->get_car_info_4BF1F0(static_cast<u8>(pTestModel->mNumber)))
                {
                    planWidth = static_cast<float>(pCarInfo->w) / 64.0f;
                    planLength = static_cast<float>(pCarInfo->h) / 64.0f;
                }
            }
            if (pTestModel->mPlan[0] > 0.0f)
            {
                planWidth = pTestModel->mPlan[0];
                planLength = pTestModel->mPlan[1];
            }
            // REG2_3D_TESTDOORS=<0..1> swings the test car's doors open, so a door panel can be judged without
            // having to get a pedestrian into a car first.
            float testDoors[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            if (const char* pDoors = getenv("REG2_3D_TESTDOORS"))
            {
                const float open = static_cast<float>(atof(pDoors));
                const int only = getenv("REG2_3D_TESTDOORIDX") ? atoi(getenv("REG2_3D_TESTDOORIDX")) : -1;
                for (int d = 0; d < 4; d++)
                {
                    testDoors[d] = (only < 0 || only == d) ? open : 0.0f;
                }
            }
            // REG2_3D_TESTTURRET=<radians>: turns the test car's roof turret, so the tank's cannon / fire truck's
            // water cannon can be judged turned without driving one in game.
            const char* pTurret = getenv("REG2_3D_TESTTURRET");
            // REG2_3D_TESTWRECK=1: the test car shown as a wreck (the burnt-out body dropped on its springs), without
            // having to burn one in game.
            const float testWreck = getenv("REG2_3D_TESTWRECK") ? 1.0f : 0.0f;
            PortModels3DDraw::AddCar(test, testX, testY, focus.mZ - 0.45f, 1.0f,
                                     pAngle ? static_cast<float>(atof(pAngle)) : testCabin ? 0.0f : 1.2f, testColours, pSkin,
                                     pDamage ? static_cast<float>(atof(pDamage)) : 0.0f,
                                     pLamps ? static_cast<unsigned int>(strtoul(pLamps, nullptr, 0)) : 0u, planWidth,
                                     planLength, testDoors, false,
                                     pTurret ? static_cast<float>(atof(pTurret)) : 0.0f, 0.0f, 0.0f, testWreck);
            // REG2_3D_TESTSTEER=<radians>: the test car's steering wheel turned, to the left positive.
            const float testSteer = getenv("REG2_3D_TESTSTEER") ? static_cast<float>(atof(getenv("REG2_3D_TESTSTEER"))) : 0.0f;
            PortModels3DDraw::SetLastSteering(testSteer);
            // REG2_3D_TESTBRAKE=<0..1>: its handbrake pulled.
            PortModels3DDraw::SetLastBrake(getenv("REG2_3D_TESTBRAKE") ? static_cast<float>(atof(getenv("REG2_3D_TESTBRAKE"))) : 0.0f);
            SetCarSurroundings(&sCarSurround, testX, testY, focus.mZ - 0.45f);
            if (testCabin && pTestModel->mHasEye)
            {
                const float a = pAngle ? static_cast<float>(atof(pAngle)) : 0.0f;
                const float ex = pTestModel->mEye[0], ey = -pTestModel->mEye[2], c = cosf(a), s = sinf(a);
                sCabinTestEye[0] = testX + ex * c + ey * s;
                sCabinTestEye[1] = testY - ex * s + ey * c;
                sCabinTestEye[2] = focus.mZ - 0.45f + pTestModel->mEye[1];
                sCabinTestAge = 0;
                PortModels3DDraw::SetEyeInside(PortModels3DDraw::InstanceCount() - 1);
            }
            // REG2_3D_TESTRIDERS=<n>: the first n seats of the test car are taken.
            if (const char* pRiders = getenv("REG2_3D_TESTRIDERS"))
            {
                const RiderCar car = {pTestModel, PortModels3DDraw::InstanceCount() - 1, testX, testY, focus.mZ - 0.45f, 1.0f,
                                      pAngle ? static_cast<float>(atof(pAngle)) : 1.2f, {0.0f, 0.0f}, 1.0f, testSteer};
                for (size_t i = 0; i < pTestModel->mSeats.size() && static_cast<int>(i) < atoi(pRiders); i++)
                {
                    AddRider(car, i, ped_graphic_type::civilian_0, 31 + static_cast<int>(i * 5 % 21),
                             reinterpret_cast<const void*>(i * 77 + 5), false);
                    if (testCabin && i == 0)
                    {
                        PortModels3DDraw::SetLastNoHead(); // the camera is in it, as in the player's own car
                    }
                }
            }
        }
        else if (pTestModel && pTestModel->mKind == 2)
        {
            // An authored street object (the phone booth): held in front of the camera with a phone's own colours,
            // so the booth's palette and its procedural grime can be judged without finding one on the map.
            static const float kTestObject[4][3] = {{0.28f, 0.42f, 0.51f}, {0.09f, 0.09f, 0.10f},
                                                    {0.62f, 0.64f, 0.66f}, {0.86f, 0.24f, 0.08f}};
            const char* pObjectAngle = getenv("REG2_3D_TESTANGLE");
            PortModels3DDraw::AddObject(test, testX, testY, focus.mZ - 0.45f, 1.0f,
                                        pObjectAngle ? static_cast<float>(atof(pObjectAngle)) : 1.2f, kTestObject,
                                        0.0f);
        }
        else
        {
            static const float kTestPed[11][3] = {{0.15f, 0.25f, 0.60f}, {0.20f, 0.20f, 0.24f}, {0.66f, 0.46f, 0.34f},
                                                 {0.16f, 0.10f, 0.06f}, {0.10f, 0.10f, 0.10f}, {0.15f, 0.25f, 0.60f},
                                                 {0.10f, 0.11f, 0.12f}, {0.09f, 0.09f, 0.10f}, {0.08f, 0.09f, 0.10f},
                                                 {0.08f, 0.09f, 0.10f}, {0.10f, 0.11f, 0.12f}};
            float pedColours[11][3];
            memcpy(pedColours, kTestPed, sizeof(pedColours));
            unsigned int testOutfit = 0u;
            // REG2_3D_TESTPED=<remap>: the body wears the colours and the garments of that pedestrian look on the
            // character body (the model's own block), sampled from its sprite the way the game's peds are — so a
            // look can be judged with a real palette and outfit on it.
            if (const char* pRemap = getenv("REG2_3D_TESTPED"))
            {
                const int remap = atoi(pRemap);
                // The model's own body block: ped_000 is the civilian block (0), ped_158 the character (158) and
                // ped_316 the cop (316) — the look is painted for one of them.
                const int pedBlock = pTestModel && pTestModel->mNumber == 316 ? 316
                                     : (pTestModel && pTestModel->mNumber == 158 ? 158 : 0);
                const PortPedLooks::Look lk = PortPedLooks::Of(pedBlock, remap);
                testOutfit = lk.mOutfit;
                if (gTextureCache_15D8)
                {
                    const STexture* pPedSprite = gTextureCache_15D8->GetSpriteTexture(
                        sprite_types_enum::ped_3, static_cast<u16>(pedBlock),
                        remap < 0 ? palette_types_enum::sprites_2 : palette_types_enum::ped_remaps_4, remap);
                    if (pPedSprite)
                    {
                        SamplePedColours(pPedSprite, pedBlock, pedColours, &testOutfit);
                        DressHero(pedBlock, remap, testOutfit, pedColours);
                    }
                }
                LogLine("[testped] remap %d %s: outfit 0x%x shirt %.2f %.2f %.2f pants %.2f %.2f %.2f skin %.2f %.2f "
                        "%.2f sleeve %.2f %.2f %.2f\n",
                        remap, lk.mName[0] ? lk.mName : "-", testOutfit, pedColours[0][0], pedColours[0][1],
                        pedColours[0][2], pedColours[1][0], pedColours[1][1], pedColours[1][2], pedColours[2][0],
                        pedColours[2][1], pedColours[2][2], pedColours[5][0], pedColours[5][1], pedColours[5][2]);
            }
            const char* pPedAngle = getenv("REG2_3D_TESTANGLE");
            const float testAngle = pPedAngle ? static_cast<float>(atof(pPedAngle)) : 1.2f;
            const char* pJump = getenv("REG2_3D_TESTJUMP");
            // REG2_3D_TESTWEAPON=<0|1|2> and REG2_3D_TESTATTACK=1: the armed walk/run pose (one hand, two hands,
            // raised to the aim) on the test body.
            const float testWeapon =
                getenv("REG2_3D_TESTWEAPON") ? static_cast<float>(atof(getenv("REG2_3D_TESTWEAPON"))) : 0.0f;
            const float testAttack = getenv("REG2_3D_TESTATTACK") && atoi(getenv("REG2_3D_TESTATTACK")) ? 1.0f : 0.0f;
            // REG2_3D_TESTHAIR=<0..9>: which of the ped model's hair styles the test body wears;
            // REG2_3D_TESTBEARD=<0..4> and REG2_3D_TESTFACE=<0..8> pick its beard and face shape.
            const int testHair = getenv("REG2_3D_TESTHAIR") ? atoi(getenv("REG2_3D_TESTHAIR")) : 0;
            const int testBeard = getenv("REG2_3D_TESTBEARD") ? atoi(getenv("REG2_3D_TESTBEARD")) : 0;
            const int testFace = getenv("REG2_3D_TESTFACE") ? atoi(getenv("REG2_3D_TESTFACE")) : 0;
            // REG2_3D_TESTREST=1: the test body's carried gun in the rest hold (turn 790) — the lower, relaxed pose the
            // player's body takes when he is not aiming.
            const float testRest = getenv("REG2_3D_TESTREST") && atoi(getenv("REG2_3D_TESTREST")) ? 1.0f : 0.0f;
            // REG2_3D_TESTLOOK=<radians>: the test body's head turned by that world yaw (turn 797's glance).
            const float testLook = getenv("REG2_3D_TESTLOOK") ? static_cast<float>(atof(getenv("REG2_3D_TESTLOOK")))
                                                              : 0.0f;
            // REG2_3D_TESTPUNCH=<0..1>: the Punching_4 frame progress; REG2_3D_TESTRECOIL=<0..1>: the shot's kick.
            const float testPunch = getenv("REG2_3D_TESTPUNCH") ? static_cast<float>(atof(getenv("REG2_3D_TESTPUNCH")))
                                                                 : -1.0f;
            const float testRecoil =
                getenv("REG2_3D_TESTRECOIL") ? static_cast<float>(atof(getenv("REG2_3D_TESTRECOIL"))) : 0.0f;
            // REG2_3D_TESTWEAPONMODEL=<0..10>: the shape in the test body's hand (weapons/wpn_<type>.glb, one per
            // weapon_type in Source/enums.hpp: a pistol, a machine pistol, a launcher, a shocker, a bottle, a
            // grenade, a shotgun, a baton, a flamethrower, a silenced smg, the paired pistols), so the armed pose
            // and the gun itself can be judged together.
            const int testWeaponModel =
                getenv("REG2_3D_TESTWEAPONMODEL") ? atoi(getenv("REG2_3D_TESTWEAPONMODEL")) : -1;
            // The test body's own pose never eases: the pose switches above are the pose, punch included.
            const float testGuard = testPunch >= 0.0f ? 1.0f : 0.0f;
            // REG2_3D_TESTSMOKE=<0..1>: the posed test body as a smoker, the hand (and the cigarette in it) at the
            // lips at 1 — the same pose the game's Smoking_35 frames drive in the street.
            const float testSmoke =
                getenv("REG2_3D_TESTSMOKE") ? static_cast<float>(atof(getenv("REG2_3D_TESTSMOKE"))) : 0.0f;
            // The source key the test body stands for, so REG2_3D_TESTMUZZLE can ask the renderer where the gun in
            // its hand ends (the same PedMuzzle a real shot's flash is placed with).
            static const int kTestPedSource = 0;
            const void* pTestSource = getenv("REG2_3D_TESTMUZZLE") ? static_cast<const void*>(&kTestPedSource)
                                                                   : nullptr;
            if (const char* pFall = getenv("REG2_3D_TESTFALL"))
            {
                // REG2_3D_TESTFALL=<clip>[,<slow>[,<pace>]]: the test body stands (or walks at <pace> cells a second), is
                // knocked down (7 a hit from the front, 8 from behind), lies as a ragdoll (ped_physics.hpp) and gets up, over
                // and over; <slow> 0.1 is a tenth of the speed.
                static PortPedPhysics::Body sBody;
                static float sTime;
                int kind = PedClips::kFallFront;
                float slow = 1.0f, pace = 0.0f;
                sscanf(pFall, "%d,%f,%f", &kind, &slow, &pace);
                const float dt = sWorldDt * slow;
                sTime = sTime + dt > 5.0f ? 0.0f : sTime + dt;
                const bool falls = sTime > 1.0f && sTime < 4.0f;
                const float walked = pace * (sTime < 1.0f ? sTime - 1.0f : 0.0f);
                PortModels3DDraw::PedClipPlay clip;
                clip.mWeight = falls ? Clamp01((sTime - 1.0f) * 10.0f) : Clamp01(1.0f - (sTime - 4.0f) * 3.5f);
                clip.mWeight = sTime < 1.0f ? 0.0f : clip.mWeight;
                clip.mClip = clip.mWeight > 0.0f ? kind : -1;
                clip.mAt = fminf((sTime - 1.0f) * 12.0f, 7.0f);
                const float angle = testAngle + (kind == PedClips::kFallBehind && clip.mClip >= 0 ? 3.14159265f : 0.0f);
                PortModels3DDraw::AddPed(test, testX + sinf(testAngle) * walked, testY + cosf(testAngle) * walked, focus.mZ - 0.45f, 1.0f,
                                         angle, pedColours, sTime * pace * 7.0f, falls || pace == 0.0f ? 0.0f : 1.0f, 0.0f, 0.0f, 0.0f,
                                         0.0f, testHair, testBeard, testFace, -1.0f, 0.0f, testOutfit);
                PortModels3DDraw::SetLastPedClip(clip, falls);
                PortModels3DDraw::SetLastBody(&sBody, PortPedPhysics::Motion(), dt, sFrameCounter, falls,
                                              [](float, float, float z, float* pHeight) {
                                                  *pHeight = z;
                                                  return PortPedPhysics::Floor::kGround;
                                              });
            }
            else if (const char* pClip = getenv("REG2_3D_TESTCLIP"))
            {
                // REG2_3D_TESTCLIP=<clip>,<key>[,<mirror>]: the test body in an action clip (PedClips::Clip in
                // ped_clips.hpp, in its order), the key with a fraction for the way to the next one.
                PortModels3DDraw::PedClipPlay clip;
                int mirror = 0;
                sscanf(pClip, "%d,%f,%d", &clip.mClip, &clip.mAt, &mirror);
                clip.mWeight = 1.0f;
                clip.mMirror = mirror != 0;
                PortModels3DDraw::AddPed(test, testX, testY, focus.mZ - 0.45f + testUp, 1.0f, testAngle, pedColours, 0.0f, 0.0f,
                                         0.0f, 0.0f, 0.0f, 0.0f, testHair, testBeard, testFace, -1.0f, 0.0f, testOutfit);
                PortModels3DDraw::SetLastPedClip(clip, true);
            }
            else if (const char* pWalk = getenv("REG2_3D_TESTWALK"))
            {
                // A posed body in front of the camera: phase from the switch, full swing. The walk cycle can only be
                // judged by looking at a pose, and a headless run never has a pedestrian close enough for that.
                // REG2_3D_TESTWALK=<phase>[,<run>]: the run blend as well, so a running pose can be posed beside a
                // walking one.
                float testRun = 0.0f;
                sscanf(pWalk, "%*[^,],%f", &testRun);
                PortModels3DDraw::AddPed(test, testX, testY, focus.mZ - 0.45f + testUp, 1.0f, testAngle, pedColours,
                                         static_cast<float>(atof(pWalk)), 1.0f, 0.0f, false, testWeapon,
                                         testAttack, testHair, testBeard, testFace, testPunch, testRecoil, testOutfit, testSmoke,
                                         testRun, testWeaponModel, 0.0f, testGuard, pTestSource,
                                         testRest, testLook);
            }
            else if (pJump)
            {
                // The pose in the air: 0..1 through the game's jump frames, and REG2_3D_TESTVAULT=1 for the jump over
                // a vehicle instead of a plain one.
                PortModels3DDraw::AddPed(test, testX, testY, focus.mZ - 0.45f + testUp, 1.0f, testAngle, pedColours, 0.0f, 0.0f,
                                         static_cast<float>(atof(pJump)), getenv("REG2_3D_TESTVAULT") != nullptr,
                                         testWeapon, testAttack, testHair, testBeard, testFace, testPunch, testRecoil,
                                         testOutfit,
                                         0.0f, 0.0f, testWeaponModel, 0.0f, testGuard, pTestSource,
                                         testRest, testLook);
            }
            else
            {
                PortModels3DDraw::AddPed(test, testX, testY, focus.mZ - 0.45f + testUp, 1.0f, testAngle, pedColours, 0.0f, 0.0f,
                                         0.0f, false, testWeapon, testAttack, testHair, testBeard, testFace,
                                         testPunch, testRecoil, testOutfit, testSmoke, 0.0f, testWeaponModel, 0.0f,
                                         testGuard, pTestSource, testRest, testLook);
            }
            // REG2_3D_TESTPHYSIQUE=<0..4>: the test body's figure (PortModels3DDraw::PedPhysique).
            if (const char* pPhysique = getenv("REG2_3D_TESTPHYSIQUE"))
            {
                PortModels3DDraw::SetLastPhysique(atoi(pPhysique));
            }
            // REG2_3D_TESTWAVE=<wave>[,<hands up>[,<turn>]]: the gestures of a pedestrian met in VR (vr_people.cpp), 0..1 each,
            // the turn of the waving forearm -1..1; held, so that a shoulder can be looked at.
            if (const char* pWave = getenv("REG2_3D_TESTWAVE"))
            {
                static PortPedPhysics::Body sWaving;
                PortPedPhysics::Motion motion;
                sscanf(pWave, "%f,%f,%f", &motion.mWave, &motion.mHandsUp, &motion.mWaveTurn);
                PortModels3DDraw::SetLastBody(&sWaving, motion, sWorldDt, sFrameCounter, false,
                                              [](float, float, float z, float* pHeight) {
                                                  *pHeight = z;
                                                  return PortPedPhysics::Floor::kGround;
                                              });
            }
            if (pTestSource)
            {
                // REG2_3D_TESTMUZZLE=1: the shot flash the game spawns, drawn where the renderer says the gun in the
                // test body's hand ends — the placement a live shot takes (HideSprite's muzzle flash branch).
                // Ordered before the body so the body is drawn the frame the muzzle is asked about; the record is
                // then a frame old only by the time this is read, which PedMuzzle allows for.
                float muzzle[3];
                if (PortModels3DDraw::PedMuzzle(pTestSource, muzzle))
                {
                    const float col[4] = {1.0f, 0.94f, 0.70f, 0.9f};
                    PortModels3DDraw::AddEffect(4, muzzle[0], muzzle[1], muzzle[2], 0.22f, 0.22f, 0.0f, col, true,
                                                false, true);
                }
            }
        }
        // A ground decal held on the floor in front of the camera: the same quad a skid mark or a blood pool takes,
        // so the flat path can be looked at without having to run someone over first.
        if (getenv("REG2_3D_TESTDECAL") && gTextureCache_15D8 && pSprite)
        {
            const STexture* pDecal = gTextureCache_15D8->GetSpriteTexture(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx,
                                                                         pSprite->mPaletteType, pSprite->mRemap);
            if (pDecal)
            {
                const float rightX = camera.mRight.mX, rightY = camera.mRight.mY;
                PortModels3DDraw::AddFlatSprite(pDecal, testX + rightX * 0.9f, testY + rightY * 0.9f, focus.mZ - 0.45f,
                                                1.6f, 1.6f, 0.6f);
            }
        }
    }
    // REG2_3D_GRIDDBG=1: four small flat markers one cell either side of the feet, on the floor. From straight above
    // they measure the picture's scale directly — the distance from the middle to a marker is one cell — which is
    // what the top-down audit has to match to the game's own view before the two pictures can be compared.
    if (getenv("REG2_3D_GRIDDBG") && gTextureCache_15D8 && pSprite)
    {
        const STexture* pMark = gTextureCache_15D8->GetSpriteTexture(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx,
                                                                    pSprite->mPaletteType, pSprite->mRemap);
        if (pMark)
        {
            // The floor the character stands on, not the focus above the feet, so the markers carry no parallax.
            const float floorZ = focus.mZ - kFocusHeight + 0.02f;
            static const float kOffset[4][2] = {{1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, -1.0f}};
            for (int i = 0; i < 4; i++)
            {
                PortModels3DDraw::AddFlatSprite(pMark, focus.mX + kOffset[i][0], focus.mY + kOffset[i][1], floorZ, 0.3f,
                                                0.3f, 1.0f);
            }
        }
    }

    GatherFrameLights(focus, levelLight);
    if (PortSettings::Bloom() > 0)
    {
        PortModels3DDraw::AddLampGlows(PortPass3D::GetCamera(), levelLight.mLights);
    }
    // REG2_3D_MAPLIGHTS=1: the map's own light table, which is where the original put its street lamps — the same
    // data the game hands to gLight_1D4CC. Counts and a sample, because the table runs to thousands of entries and
    // the question is what a lamp entry looks like.
    {
        static const bool sMapLights = getenv("REG2_3D_MAPLIGHTS") != NULL;
        static int sMapLightFrame;
        if (sMapLights && gMap_0x370 && (sMapLightFrame++ % 120) == 0)
        {
            fprintf(stderr, "[maplights] %d entries\n", (int)gMap_0x370->mNumLights);
            int shown = 0;
            for (int i = 0; i < (int)gMap_0x370->mNumLights && shown < 12; i++)
            {
                const gmp_map_light& l = gMap_0x370->mpLightData[i];
                const float lx = static_cast<float>(l.mX), ly = static_cast<float>(l.mY);
                const float dx = lx - focus.mX, dy = ly - focus.mY;
                if (shown < 0)
                {
                    continue;
                }
                fprintf(stderr, "[maplights] %d: %d %d z %d radius %d argb %08x intensity %d shape %d on %d off %d\n",
                        i, (int)l.mX, (int)l.mY, (int)l.mZ, (int)l.mRadius, (unsigned)l.mArgb, (int)l.mIntensity,
                        (int)l.mShape, (int)l.mOnTime, (int)l.mOffTime);
                shown++;
            }
        }
    }

    sProfOn = getenv("REG2_3D_PROF") != nullptr;
    static bool sProfLogInit;
    if (!sProfLogInit)
    {
        sProfLogInit = true;
        const char* pProfLog = getenv("REG2_3D_FRAMELOG");
        sProfLog = pProfLog && *pProfLog ? fopen(pProfLog, "w") : nullptr;
    }
    sProfTiming = sProfOn || sProfLog;
    const Uint64 profEntry = SDL_GetTicksNS();
    if (sProfTiming && sProfLastEntry)
    {
        sProfFramePeriodMs = static_cast<double>(profEntry - sProfLastEntry) * 1e-6;
        sProfPeriodMs += sProfFramePeriodMs;
    }
    sProfLastEntry = profEntry;
    // Turn 914: the Vulkan picture composited here is the one the previous frame's shot rendered — the shot is
    // submitted without waiting (vk3d.cpp WorldShotBody, pass3d.cpp RenderFullFrame's mDeferWait) and this call
    // waits for it (pass3d.cpp CompositeVulkanFrame): the frame's GPU work runs while the CPU finishes that frame and
    // captures the next one. The game draws the HUD over the picture after this function, as before; the composite
    // covers the whole scene target, so it goes before the passes rather than after them.
    // Turn 1029: a Vulkan-only frame waits further down instead, right ahead of its own shot. The capture between here and
    // there (the models' bones, the lights, the casters) draws nothing and touches nothing the GPU still reads, so it
    // runs beside the last picture and not after it. REG2_3D_VKLATEWAIT=0 waits here.
    const char* pLateWait = getenv("REG2_3D_VKLATEWAIT");
    const bool lateWait = PortPass3D::VulkanOnly() && !(pLateWait && pLateWait[0] == '0');
    if (!lateWait && !headset) // a headset's eyes wait ahead of their own shots, below
    {
        const ProfScope prof(sProfTiming ? kProfPost : -1);
        PortPass3D::CompositeVulkanFrame(pRenderer);
    }
    AddMapTreeModels();
    AddCraneArt();
    AddStaticObjectModels();
    // The models of this frame are all noted by now (the cars from HideSprite, the props and the crane's mast above):
    // the crosshair's ray picks the nearest one for the HUD's card above the radar.
    // PLAN-VR: a gun in the hand points for itself, and the eyes see more than a line.
    const bool byGun = headset && inHeadset && !sVrView && PortVRPlay::Gun().mDrawn;
    ResolveAimedSprite(byGun ? aimCamera : camera, headset && inHeadset && !byGun);
    // Turn 556: cars and bodies dissolve in when the game hands them in and a fading ghost carries on for a moment
    // when it drops them, instead of popping. Only the 3D view's own models take part: the top-down 3D view draws the
    // sprites with shadow-only models, and during the view switch the swoop gates the models itself.
    if (!sSpriteLook && ViewTransitionModelBlend() >= 0.999f)
    {
        PortModels3DDraw::UpdateModelFades(sWalkDt);
    }
    else
    {
        PortModels3DDraw::ResetModelFades();
    }
    // The model/sprite shot capture for the Vulkan migration's V2 check (vkmodels, glmodels): armed here so it sees
    // this frame's shadow depth passes (the casters) and then its colour pass.
    PortPass3D::BeginModelCapture();
    // Turn 306: in Vulkan-only mode (the default since turn 341, REG2_3D_VULKANFRAME=0 turns it off) the GL 3D
    // passes only feed the capture — the world, the model and sprite cards, the sky and the GL post pass are not
    // rasterised, and the Vulkan picture is the 3D frame. Sampled once, so every pass of this frame agrees.
    const bool vkOnly = PortPass3D::VulkanOnly();
    // Turn 797: a Vulkan-only 3D frame samples the backend's own shadow maps, so the GL depth targets (far 256 MB,
    // near 256 MB, lamp atlas 64 MB) are not allocated for it: the passes below still run for the caster capture.
    PortPass3D::SetGlShadowTargetsNeeded(!vkOnly);
    // The other renderer's shadow maps are not this one's, and the top-down view leaves the faces out that the bake added.
    static int sShadowsFor = -1;
    const int shadowsFor = (vkOnly ? 2 : 0) + (sTopDown3D ? 1 : 0);
    if (shadowsFor != sShadowsFor)
    {
        sShadowsFor = shadowsFor;
        InvalidateWorldShadows();
    }
    // REG2_3D_NOMODELSHADOW=1: comparison switch for the Vulkan V3 world-only shadow passes — the depth maps hold the
    // world alone (models and sprite cards are skipped as casters), the same content the Vulkan world pass renders.
    static const bool sNoModelShadow = getenv("REG2_3D_NOMODELSHADOW") != nullptr;
    // The sun's pass first: the same blocks and bodies seen from the sun, into a depth map the lighting samples. It
    // moves with the clock, so a low sun lays long shadows across the street and noon keeps them under the cars.
    PortPass3D::SetShadowExtent(0.0f);
    // The far cascade covers 560 cells a side at 8192 texels: it is redrawn only when the box steps on to its next
    // four-cell position, when the sun has moved, or when the box's extent changes (the top-down view keeps its own
    // small box and its own cache the same way). Nothing that moves is left out by that: a model or a sprite never
    // reaches past the game's own ten-cell drawing range, so everything the far map holds beyond the map itself is
    // static, and the near cascade — seven times smaller, redrawn every frame — covers the bodies. The snapped
    // centre is the one both cascades sample with (uLightCentre is shared), so the map stays aligned with the shader.
    static PortPass3D::Vec3 sFarBox = {0.0f, 0.0f, 0.0f};
    static float sFarExtent;
    static unsigned int sFarWorld;
    static bool sFarValid;
    // The snap step is the desktop's 4 cells, a phone's 8 (PortPass3D::ShadowSnap): the box is redrawn only when the
    // character crosses a cell of this grid, and a phone pays for that redraw with a slower map.
    const float snap = static_cast<float>(PortPass3D::ShadowSnap());
    // REG2_3D_SHADOWAT=x,y moves the shadows' boxes off the character by so many cells: what a walk does to the shadows of
    // a picture that stands still (turn 1124).
    PortPass3D::Vec3 shadowAt = focus;
    if (const char* pAt = getenv("REG2_3D_SHADOWAT"))
    {
        float x = 0.0f, y = 0.0f;
        if (sscanf(pAt, "%f,%f", &x, &y) == 2)
        {
            shadowAt.mX += x, shadowAt.mY += y;
        }
    }
    const PortPass3D::Vec3 farBox = {floorf(shadowAt.mX / snap) * snap + snap * 0.5f,
                                     floorf(shadowAt.mY / snap) * snap + snap * 0.5f,
                                     floorf(focus.mZ / snap) * snap + snap * 0.5f};
    const bool farSunMoved = PortPass3D::StepFarLight();
    const bool shadowsOn = !getenv("REG2_3D_NOSHADOWS") && PortPass3D::SunShadowsEnabled();
    const float farExtent = PortPass3D::ShadowExtent();
    const unsigned int farWorld = PortWorld3D::ShadowVersion();
    if (!shadowsOn)
    {
        sFarValid = false;
    }
    // Turn 457: in the Vulkan frame path the backend keeps its own far shadow map across frames, keyed by the same
    // box, sun and extent this cache uses (vk3d.cpp), so the far pass's capture walk only runs when the box steps —
    // as the GL far map's own redraw. The capture is still forced when the backend's shadow cache is switched off
    // for an A/B (REG2_3D_VKSHADOWEACH / REG2_3D_VKSHADOWNOCACHE) and on a frame the GL path itself draws.
    static const bool sVkShadowCache = getenv("REG2_3D_VKSHADOWEACH") == nullptr && getenv("REG2_3D_VKSHADOWNOCACHE") == nullptr;
    const bool farCachedInVulkan = vkOnly && sVkShadowCache;
    // A vkmodels capture frame redraws the far map even when its cache would skip it: the capture needs this frame's
    // caster draws (PortPass3D::ModelCaptureArmed).
    if (shadowsOn &&
        (!sFarValid || farBox.mX != sFarBox.mX || farBox.mY != sFarBox.mY || farBox.mZ != sFarBox.mZ ||
         farSunMoved || farExtent != sFarExtent || farWorld != sFarWorld ||
         (PortPass3D::ModelCaptureArmed() && !farCachedInVulkan)) &&
        PortPass3D::BeginShadow(farBox))
    {
        const ProfScope prof(sProfTiming ? kProfFarShadow : -1);
        if (!vkOnly)
        {
            PortWorld3D::Draw(gl);
        }
        // The depth map keeps the side of every model that faces the sun: that is the silhouette the sun sees, so
        // a car's shadow is its whole body and a glass canopy (the bubble, the teardrop) is in the map too. The
        // far side only — what the front-face culling left there — stored a depth a car's height below the roof
        // and shortened every vehicle shadow to a stub. Self-shadowing is what the lookup's bias is for.
        if (!sNoModelShadow)
        {
            PortModels3DDraw::Draw(gl);
        }
        PortPass3D::EndShadow();
        sFarBox = farBox;
        sFarExtent = farExtent;
        sFarWorld = farWorld;
        sFarValid = true;
    }
    // The near cascade: the same sun into a 32-cell box around the character, on a map of its own — the far box
    // leaves each shadow texel 6.8 cm wide, which is why 3D shadows read soft next to the top-down view's 1 cm.
    // REG2_3D_NONEARSHADOW=1 skips it (comparison / measurement).
    // Turn 382: the near map is the static world plus the frame's instances, so a frame where the box, the sun and
    // the casters are the ones the map already holds needs no redraw at all — standing still, the pause menu, a quiet
    // street. The caster hash is the one the lamp tiles cache by (PortModels3DDraw::ShadowCasterHash: position, pose,
    // gait, doors, sprite cards), taken over the reach the models pass culls its casters with. The map then holds
    // exactly what a redraw would have written.
    static PortPass3D::Vec3 sNearBox = {0.0f, 0.0f, 0.0f};
    static PortPass3D::Vec3 sNearSun = {0.0f, 0.0f, 0.0001f};
    static unsigned int sNearCasters;
    // A re-baked world (a level change) invalidates the near map even at the same box and sun: its blocks are new.
    static unsigned int sNearWorld;
    static bool sNearValid;
    const bool nearOn = shadowsOn && !getenv("REG2_3D_NONEARSHADOW");
    if (!nearOn)
    {
        sNearValid = false;
    }
    unsigned int nearCasters = 0;
    if (nearOn && !sNoModelShadow)
    {
        nearCasters = PortModels3DDraw::ShadowCasterHash(farBox.mX, farBox.mY, farBox.mZ,
                                                         PortPass3D::NearShadowExtent() * 1.42f + 8.0f);
    }
    static const bool sNoNearCache = getenv("REG2_3D_NONEARCACHE") != nullptr;
    // Turn 890: the near cascade is the frame's largest GPU pass — the level's blocks and every body into 8192²,
    // 0.7 ms of the 2.5 ms frame at 1440p with the vsync off (28 %), redrawn every frame because some ped on the
    // street always moved. A body's shadow one frame late is 7 ms of movement at 150 fps and nothing the eye can
    // hold; at 30 fps it is a third of a second of a walk, so the redraw rate is capped instead of the frames
    // counted: REG2_3D_NEARSHADOWHZ (default 160, 0 = every frame, the old behaviour). The map's own frame — its
    // box, the sun, a re-baked world — still redraws at once; only the moving casters wait for the next tick. In
    // Vulkan-only mode the walk is the backend's caster capture and its own keys decide, so that path is untouched.
    static const int sNearHz = [] {
        int hz = 160;
        const char* pSwitch = getenv("REG2_3D_NEARSHADOWHZ");
        if (pSwitch && *pSwitch)
        {
            hz = atoi(pSwitch);
        }
        return hz < 0 ? 0 : (hz > 1000 ? 1000 : hz);
    }();
    const int nearHz = PortDeviceTier::Relief() ? (sNearHz + 1) / 2 : sNearHz;
    static Uint64 sNearDrawNs;
    const Uint64 nearNowNs = SDL_GetTicksNS();
    // Turn 1083: the map follows every step of the light it is read with (StepFarLight has just made this frame's).
    const PortPass3D::Vec3 nearSun = PortPass3D::NearLightFwd();
    const bool nearFrameStale = !sNearValid || farBox.mX != sNearBox.mX || farBox.mY != sNearBox.mY ||
                                farBox.mZ != sNearBox.mZ ||
                                nearSun.mX != sNearSun.mX || nearSun.mY != sNearSun.mY || nearSun.mZ != sNearSun.mZ ||
                                farWorld != sNearWorld || PortPass3D::ModelCaptureArmed();
    const bool nearRateWait = nearHz > 0 && !vkOnly && !sNoNearCache && sNearDrawNs != 0 &&
                              nearNowNs - sNearDrawNs < 1000000000ULL / static_cast<Uint64>(nearHz);
    const bool nearStale = sNoNearCache || nearFrameStale || (nearCasters != sNearCasters && !nearRateWait);
    if (nearOn && nearStale && PortPass3D::BeginShadowNear(farBox))
    {
        const ProfScope prof(sProfTiming ? kProfNearShadow : -1);
        if (!vkOnly)
        {
            PortWorld3D::Draw(gl);
        }
        if (!sNoModelShadow)
        {
            PortModels3DDraw::Draw(gl);
        }
        PortPass3D::EndShadowNear();
        sNearBox = farBox;
        sNearSun = nearSun;
        sNearCasters = nearCasters;
        sNearWorld = farWorld;
        sNearValid = true;
        sNearDrawNs = nearNowNs;
    }
    // The frame's nearby lamps (street lamps at night, car headlights) each get a perspective depth tile, drawn from
    // the same blocks and bodies: up to kLampShadowSlots lights, so a lamp's pool keeps its shadows before the lamp
    // becomes the nearest one. Without a light near the view this does nothing, so a daylight street pays nothing.
    if (!getenv("REG2_3D_NOSHADOWS") && !getenv("REG2_3D_NOLAMPSHADOW") && PortPass3D::SunShadowsEnabled() &&
        PortPass3D::BeginLampShadows(shadowAt) > 0)
    {
        const ProfScope prof(sProfTiming ? kProfLampShadow : -1);
        // Turn 734: in Vulkan-only mode this walk is the capture the Vulkan lamp passes draw their casters from, so
        // a slot left out of the walk is reported in the frame's capture mask (PortPass3D::LampCaptureMask) and the
        // backend keeps that tile; the GL path skips untouched tiles in its own cache further down instead.
        PortPass3D::SetLampCaptureMasked(vkOnly);
        const PortPass3D::Camera& lampShadowCam = PortPass3D::GetCamera();
        static const bool sNoLampViewCull = getenv("REG2_3D_NOLAMPVIEWCULL") != NULL;
        int lampsDrawn = 0;
        int lampsSkipped = 0;
        int lampsDeferred = 0;
        // Same light at the same spot with the same casters around it: the tile still holds this frame's
        // shadows and the pass (world + every model, one per slot) can be skipped.
        static const bool sNoLampTileCache = getenv("REG2_3D_NOLAMPSHADOWCACHE") != NULL;
        const char* pPeriod = getenv("REG2_3D_VKLAMPPERIOD");
        const int period = pPeriod && *pPeriod ? atoi(pPeriod) : 4;
        // Turn 734/786: a tile whose light moved (a slot given to another lamp, a headlight driving, a lamp
        // flickering) is walked at once — its old depth map belongs to the old light's projection. One whose casters
        // alone moved waits its turn: the tile holds an older frame's depth map for a few frames. Each slot was
        // walked once every `period` frames in slot order, which on a slow frame (a machine shared with other
        // sessions: 17–20 fps) left the pool shadow of a moving car up to 3 frames — nearly 200 ms — behind and then
        // jumped it forward in steps. Turn 859: the due tiles are now ranked, the ones nearest the character walked
        // first every frame and the rest sharing what the same `period`-th budget leaves, weighted by the frames
        // they have already waited (a skipped tile's weight grows, so nothing starves). The cost is the same
        // `period`-th of the changed tiles a frame. REG2_3D_VKLAMPPERIOD=1 walks every due tile every frame. A slot
        // left out stays out of the frame's capture mask (PortPass3D::LampCaptureMask), so the Vulkan backend keeps
        // its tile; the GL path simply leaves its depth tile as it was.
        struct LampTilePlan
        {
            int mSlot;
            float mPriority;
            unsigned int mHash;
            PortPass3D::Vec3 mCentre;
            float mReach;
            bool mMoved;
        };
        static LampTilePlan plan[PortPass3D::kLampShadowSlots];
        int planned = 0;
        int tracked = 0;
        for (int slot = 0; slot < PortPass3D::kLampShadowSlots; slot++)
        {
            if (!PortPass3D::LampShadowSlotActive(slot))
            {
                continue;
            }
            PortPass3D::Vec3 lampCentre;
            float lampReach = 0.0f;
            PortPass3D::LampShadowSlotSphere(slot, &lampCentre, &lampReach);
            // A lamp whose pool cannot touch the view (behind the camera, off to the side) is not drawn this frame:
            // the tile is sampled only by pixels inside the pool, so a stale tile there shows nothing. Every slot
            // is drawn again in the frame its light comes on screen.
            if (!sNoLampViewCull && lampShadowCam.mValid &&
                !SphereInCameraView(lampShadowCam, lampCentre, lampReach + 2.0f))
            {
                lampsSkipped++;
                continue;
            }
            unsigned int casterHash = 0;
            bool moved = true;
            int waited = period;
            if (!sNoLampTileCache)
            {
                casterHash = PortModels3DDraw::ShadowCasterHash(lampCentre.mX, lampCentre.mY, lampCentre.mZ,
                                                                lampReach + 2.0f);
                const LampShadowTileCache& tile = sLampTileCache[slot];
                const bool sameSpot = tile.mValid && fabsf(tile.mX - lampCentre.mX) < 0.01f &&
                                      fabsf(tile.mY - lampCentre.mY) < 0.01f &&
                                      fabsf(tile.mZ - lampCentre.mZ) < 0.01f;
                if (sameSpot && tile.mHash == casterHash)
                {
                    lampsSkipped++;
                    continue;
                }
                moved = !sameSpot;
                if (!moved)
                {
                    tracked++;
                    waited = tile.mFrame > 0 ? sFrameCounter - tile.mFrame : period;
                }
            }
            const float dx = lampCentre.mX - focus.mX;
            const float dy = lampCentre.mY - focus.mY;
            const float dz = lampCentre.mZ - focus.mZ;
            const float d2 = dx * dx + dy * dy + dz * dz;
            LampTilePlan& entry = plan[planned++];
            entry.mSlot = slot;
            entry.mHash = casterHash;
            entry.mCentre = lampCentre;
            entry.mReach = lampReach;
            // Turn 1124: a lamp whose light falls on the player himself is drawn every frame. The body or the car around the
            // eye moves with the eye: with a map a few frames old its roof lagged behind it, and the lamp shone into the
            // cabin and out again, several times a second.
            moved = moved || d2 < (lampReach + 1.5f) * (lampReach + 1.5f);
            entry.mMoved = moved;
            // A moved tile always goes (a huge priority); the others by how long they have waited over how far
            // they are from the character — the pool in front of him is the one whose shadow the eye follows.
            entry.mPriority = moved ? 1.0e9f
                                    : static_cast<float>(waited + 1) / (1.0f + d2 * 0.02f);
        }
        // The budget: one `period`-th of the tiles whose casters changed, at least one; the moved ones are all
        // walked on top of that.
        int budget = period > 1 ? (tracked + period - 1) / period : tracked;
        // Rank by priority (at most kLampShadowSlots entries: an insertion sort keeps it simple and stable).
        for (int i = 1; i < planned; i++)
        {
            const LampTilePlan entry = plan[i];
            int j = i - 1;
            while (j >= 0 && plan[j].mPriority < entry.mPriority)
            {
                plan[j + 1] = plan[j];
                j--;
            }
            plan[j + 1] = entry;
        }
        int changedWalked = 0;
        for (int i = 0; i < planned; i++)
        {
            const LampTilePlan& entry = plan[i];
            if (!entry.mMoved)
            {
                if (changedWalked >= budget)
                {
                    lampsDeferred++;
                    lampsSkipped++;
                    continue;
                }
                changedWalked++;
            }
            if (!PortPass3D::BeginLampShadowPass(entry.mSlot))
            {
                continue;
            }
            if (!vkOnly)
            {
                PortWorld3D::Draw(gl);
            }
            // Same as the sun's passes: no culling, so the map keeps the surface facing the lamp (the top of a
            // roof, the shoulder of a body) and the shadow a car or a body throws under a street lamp is its whole
            // silhouette.
            if (!sNoModelShadow)
            {
                PortModels3DDraw::Draw(gl);
            }
            PortPass3D::EndLampShadowPass();
            lampsDrawn++;
            if (!sNoLampTileCache)
            {
                LampShadowTileCache& tile = sLampTileCache[entry.mSlot];
                tile.mX = entry.mCentre.mX;
                tile.mY = entry.mCentre.mY;
                tile.mZ = entry.mCentre.mZ;
                tile.mHash = entry.mHash;
                tile.mValid = true;
                tile.mFrame = sFrameCounter;
            }
        }
        if (getenv("REG2_3D_LAMPVIEWDBG") && (sFrameCounter % 60) == 0)
        {
            LogLine("[lampview] slots drawn %d skipped %d deferred %d budget %d tracked %d\n", lampsDrawn,
                    lampsSkipped, lampsDeferred, budget, tracked);
        }
    }

    // The water's planar reflection: the same world, models and sprites seen from the camera mirrored across the
    // water plane, into a target the water shader samples with its wave normal bending the lookup. Rendered after
    // the shadow maps (the reflection is lit and shadowed like the rest) and before the sky composited target;
    // classic lighting has no water shader, so it skips the extra pass entirely.
    {
        const ProfScope prof(sProfTiming ? kProfReflection : -1);
        bool reflected = false;
        const float waterZ = PortWorld3D::WaterSurfaceZ();
        // The mirror is a whole second scene — measured at a third of the frame — and the water shader only samples
        // it where water is drawn, so it is rendered only while there is water in the view
        // (REG2_3D_WATERREFLECT=1 forces it, for a comparison).
        const bool waterSeen = PortWorld3D::WaterInView() || getenv("REG2_3D_WATERREFLECT") != nullptr;
        // Turn 597: a wet street's puddles reflect the city too (world_frag_main.glsl), so the mirror also has to be
        // rendered when the weather has left standing water on the street — a wet frame with no water on screen
        // used to skip the second scene and the puddles kept only the analytic sky. REG2_3D_PUDDLEREFLECT=0/1 turns
        // the puddle case off/on for an A/B.
        bool puddleSeen = PortPass3D::WeatherWet() > 0.04f;
        if (const char* pPuddle = getenv("REG2_3D_PUDDLEREFLECT"))
        {
            puddleSeen = atoi(pPuddle) != 0;
        }
        // The plane of the mirror: the water surface while water is actually on screen (the water shader samples the
        // mirror across that plane). A wet street with no water showing is mirrored across the street plane instead
        // — in a level whose streets sit a level above the canals a mirror taken across the water shows the street
        // its own underside, not the city above it. The street's plane is the ground under the camera's focus,
        // rounded to the level's plane (levels are drawn on z = level + 1).
        const bool waterShowing = waterSeen && PortWorld3D::WaterVisible();
        // Turn 859: the mirror is worth a whole scene only when a water pixel is really on screen — WaterInView tests
        // the view volume alone, so a canal behind a row of houses (water in view 1, showing 0 at the night street
        // 90,96) paid for a second world+models+sprites pass every frame and nothing sampled it.
        const bool mirrorSeen = waterShowing || puddleSeen;
        float mirrorZ = waterZ;
        if (!waterShowing && puddleSeen)
        {
            const float streetZ = floorf(LampGroundZ(focus.mX, focus.mY) + 0.5f);
            if (streetZ > 0.5f && streetZ < 100.0f)
            {
                mirrorZ = streetZ;
            }
        }
        // The mirror is a whole second scene. A phone's tier may leave it out (REG2_3D_WATERREFLECT=0);
        // REG2_3D_NOWATERREFLECT turns it off anywhere; the water then falls back to its analytic sky reflection.
        static const bool sReflectAllowed = [] {
            if (getenv("REG2_3D_NOWATERREFLECT"))
            {
                return false;
            }
            const char* pSwitch = getenv("REG2_3D_WATERREFLECT");
            return !(pSwitch && *pSwitch) || atoi(pSwitch) != 0;
        }();
        if (getenv("REG2_3D_WATERDBG") && (sFrameCounter % 60) == 0)
        {
            fprintf(stderr, "[waterdbg] frame %d water in view %d showing %d puddles %d mirror z %.2f\n",
                    sFrameCounter, waterSeen ? 1 : 0, waterShowing ? 1 : 0, puddleSeen ? 1 : 0, mirrorZ);
        }
        if (sReflectAllowed && PortLighting::Modern() && waterZ > -100.0f && mirrorSeen)
        {
            const PortPass3D::Camera mainCam = PortPass3D::GetCamera();
            const float eyeAbove = mainCam.mEye.mZ - mirrorZ;
            if (eyeAbove > 0.05f)
            {
                PortPass3D::Camera mirror = mainCam;
                mirror.mEye.mZ = mirrorZ - eyeAbove;
                mirror.mFwd.mZ = -mainCam.mFwd.mZ;
                mirror.mUp.mZ = -mainCam.mUp.mZ;
                mirror.mRight.mZ = -mainCam.mRight.mZ;
                PortPass3D::SetCamera(mirror);
                PortPass3D::SetReflectionClip(true, mirrorZ + 0.02f);
                PortPass3D::SetMirrorZ(mirrorZ);
                // The reflection pass's frame values (mirrored camera + clip), captured for the Vulkan reflection
                // shot (vkreflect) while a model capture is armed.
                PortPass3D::CaptureReflectionFrame();
                if (PortPass3D::BeginReflection())
                {
                    if (!vkOnly)
                    {
                        PortWorld3D::Draw(gl);
                    }
                    PortModels3DDraw::Draw(gl);
                    PortPass3D::EndReflection();
                    reflected = true;
                }
                PortPass3D::SetReflectionClip(false, 0.0f);
                PortPass3D::SetCamera(mainCam);
            }
        }
        if (!reflected)
        {
            PortPass3D::SetReflectionAvailable(false);
            PortPass3D::SetMirrorZ(-1000.0f);
        }
    }

    // PLAN-VR stage 2, the two-eye frame on a flat screen: REG2_3D_STEREO=<metres between the eyes> (0.064) draws the
    // first-person view twice, the left eye in the left half of the frame and the right eye in the right, from two
    // parallel cameras that distance apart. Everything up to here (the game step, the scene, the shadows) is done
    // once; from here on is what an eye costs. The view cull is made for the middle camera, which both eyes share.
    static const float sStereoMetres = getenv("REG2_3D_STEREO") ? static_cast<float>(atof(getenv("REG2_3D_STEREO"))) : 0.0f;
    const bool stereo = headset || (!vkOnly && sStereoMetres > 0.0f && (EyeViewNow() || sCabinTestAge <= 2));
    if (!getenv("REG2_3D_STEREOFULL"))
    {
        PortPass3D::SetStereoTarget(stereo && !headset); // PLAN-VR: the headset has a picture of its own for each eye
    }
    if (stereo)
    {
        PortWorld3D::EnsureViewCull();
    }
    PortModels3DDraw::EffectsMadeFor(headset ? &camera : nullptr);
    for (int eye = 0; eye < (stereo ? 2 : 1); eye++)
    {
    if (stereo)
    {
        PortPass3D::Camera eyeCamera = camera;
        const float half = sStereoMetres / kMetresPerCell * (eye == 0 ? -0.5f : 0.5f);
        eyeCamera.mEye.mX += camera.mRight.mX * half;
        eyeCamera.mEye.mY += camera.mRight.mY * half;
        eyeCamera.mEye.mZ += camera.mRight.mZ * half;
        eyeCamera.mAspect = camera.mAspect * 0.5f;
        if (headset)
        {
            eyeCamera = PortVR::EyeCamera(eye); // the headset's own eye: its place, its turn and its lens
            PortVR::BeginEye(eye);
            if (eye > 0)
            {
                PortPass3D::CaptureNextEye();
            }
        }
        PortPass3D::SetCamera(eyeCamera);
        PortPass3D::SetPresentRect(headset || eye == 0 ? 0.0f : 0.5f, headset ? 1.0f : 0.5f);
    }
    // Compose flushes the game's queued triangles into the frame first, then the 3D pass replaces the picture there,
    // and the HUD the game draws next lands on top of it.
    PortPass3D::Begin();
    // REG2_3D_PIXELDBG=u,v: the colour of one pixel after each stage. "The wall is missing" is a claim about a pass,
    // and this says which pass left the sky there: the sky itself, the world, or nothing at all.
    static int sProbeFrames = 0;
    const auto pixelProbe = [&](const char* pStage) {
        const char* pPixelDbg = getenv("REG2_3D_PIXELDBG");
        if (!pPixelDbg)
        {
            return;
        }
        static const int sProbeFrame = getenv("REG2_3D_PICK_FRAME") ? atoi(getenv("REG2_3D_PICK_FRAME")) : 38;
        if (sProbeFrames != sProbeFrame)
        {
            return;
        }
        float pu = 0.5f, pv = 0.5f;
        if (sscanf(pPixelDbg, "%f,%f", &pu, &pv) < 2 || !pRenderer)
        {
            return;
        }
        GLint viewport[4] = {0, 0, 1, 1};
        gl.glGetIntegerv(GL_VIEWPORT, viewport);
        const int w = static_cast<int>(viewport[2]);
        const int h = static_cast<int>(viewport[3]);
        unsigned char rgba[4] = {0, 0, 0, 0};
        gl.glReadPixels(static_cast<int>(pu * static_cast<float>(w)), static_cast<int>((1.0f - pv) * static_cast<float>(h)), 1, 1,
                        GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        float depth = -1.0f;
        gl.glReadPixels(static_cast<int>(pu * static_cast<float>(w)),
                        static_cast<int>((1.0f - pv) * static_cast<float>(h)), 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT,
                        &depth);
        LogLine("[pixeldbg] %s at %.3f,%.3f on %dx%d: %d %d %d %d depth %.6f\n", pStage, pu, pv, w, h, rgba[0],
                rgba[1], rgba[2], rgba[3], depth);
    };
    pixelProbe("sky");
    {
        const ProfScope prof(sProfTiming ? kProfWorld : -1);
        if (!vkOnly)
        {
            PortWorld3D::Draw(gl);
        }
    }
    if (!vkOnly)
    {
        // Turn 786: the sky after the opaque world (far plane + depth test: only the pixels the world left
        // uncovered are shaded), before the world shots and the models.
        const ProfScope prof(sProfTiming ? kProfSky : -1);
        PortPass3D::DrawSky();
    }
    // The world-only shots of the Vulkan migration's V1 check (vkworld, glworld): answered right after the world draw,
    // before the models, the post pass and the HUD change the target.
    PortPass3D::PumpWorldShots();
    pixelProbe("world");
    // The model pass's shot for the Vulkan migration's V2 check (vkmodels, glmodels): answered right after the model
    // draw (the capture itself is armed at the top of the frame, before the shadow passes).
    if (!getenv("REG2_3D_NOMODELS"))
    {
        const ProfScope prof(sProfTiming ? kProfModels : -1);
        PortModels3DDraw::Draw(gl);
    }
    const PortPass3D::Vec3 toFocus = {focus.mX - camera.mEye.mX, focus.mY - camera.mEye.mY,
                                      focus.mZ - camera.mEye.mZ};
    const float focusDistance =
        toFocus.mX * camera.mFwd.mX + toFocus.mY * camera.mFwd.mY + toFocus.mZ * camera.mFwd.mZ;
    // The Vulkan post shot (vkpost) reads the same focus distance this frame's GL post pass gets.
    PortPass3D::SetPostFocus(focusDistance);
    const bool shotFirst = lateWait && !headset && PortPass3D::ShotGoesFirst();
    if (headset)
    {
        const ProfScope prof(sProfTiming ? kProfPost : -1);
        PortPass3D::SkipVulkanFrame();
        if (vkOnly)
        {
            PortPass3D::AdvancePostCamera(); // no motion blur in a headset, as below
        }
    }
    else if (lateWait && !shotFirst)
    {
        const ProfScope prof(sProfTiming ? kProfPost : -1);
        PortPass3D::CompositeVulkanFrame(pRenderer);
    }
    {
        // Turn 479: in Vulkan-only mode the GL post/compose below do not run, so `compose` and `post` in the REG2_3D_PROF
        // line stand for the Vulkan frame render (the shots) and the composite (the upload of the picture and the
        // draw into the game's target).
        const ProfScope prof(sProfTiming && vkOnly ? kProfCompose : -1);
        PortPass3D::PumpModelShots();
    }
    if (shotFirst)
    {
        const ProfScope prof(sProfTiming ? kProfPost : -1);
        PortPass3D::CompositeVulkanFrame(pRenderer);
    }
    pixelProbe("models");
    sProbeFrames++;
    // Turn 306: in Vulkan-only mode the GL post pass and Compose have nothing to show — the Vulkan picture below is
    // the 3D frame. A Vulkan frame that fails drops the next frame back to the GL passes (VulkanOnly), so the player
    // sees the 2D picture for that one frame and the 3D view comes back.
    if (!vkOnly)
    {
        const ProfScope prof(sProfTiming ? kProfPost : -1);
        if (sTopDown3D || EyeViewNow() || headset || sCabinTestAge <= 2)
        {
            // No motion blur from above: that camera moves with the player, so the whole picture, himself included,
            // was smeared with every step. Compared with this frame's own camera nothing has moved.
            // The same in first person (PLAN-VR): the cabin and the gun ride with the eye and were smeared with the
            // street, and a headset must not blur what the head turns past.
            PortPass3D::AdvancePostCamera();
        }
        PortPass3D::PostProcess(pRenderer, focusDistance);
    }
    else
    {
        // The post pass's one piece of per-frame state the Vulkan post also reads: the motion blur's previous camera.
        PortPass3D::AdvancePostCamera();
    }
    if (!vkOnly)
    {
        const ProfScope prof(sProfTiming ? kProfCompose : -1);
        PortPass3D::Compose(pRenderer);
    }
    if (headset)
    {
        PortVR::SubmitEye(eye, pRenderer);
    }
    } // each eye
    PortModels3DDraw::EffectsMadeFor(nullptr);
    if (stereo)
    {
        PortPass3D::SetCamera(camera);
        PortPass3D::SetPresentRect(0.0f, 1.0f);
    }
    if (headset)
    {
        PortVR::BeginHud(pRenderer); // what the game draws from here on hangs ahead of the player
    }
    // Turn 962: the picture in the game's frame is the 3D one, and it carries the view change's veil and defocus
    // already — the composite above (or CompositeVulkanFrame, in Vulkan-only mode) blurred the picture it drew, under
    // the HUD the game draws next. The final present pass draws none of it, so the HUD stays sharp.
    sVeilInPicture = true;
    if (sProfTiming)
    {
        sProfFramePresentMs = static_cast<double>(SDL_GetTicksNS() - profEntry) * 1e-6;
        sProfPresentMs += sProfFramePresentMs;
    }
    UpdateAdaptiveRenderScale();
    ProfReport();
    // The telemetry line is written after the frame's numbers are final; the hole list once per bake.
    PortDebug3D::WriteTelemetry();
    PortDebug3D::WriteHoleCells();
    // The next frame's instances come from the next frame's sprite draws.
    PortModels3DDraw::Clear();
    AdvanceScript(true);
}

static bool sTopDownLit;
// What the top-down view's shadow map was last rendered for: the box (snapped to whole cells) and the sun's
// direction. The map is a picture of the level's static blocks, so it holds until one of those two moves.
static PortPass3D::Vec3 sTopDownShadowBox;
static PortPass3D::Vec3 sTopDownShadowSun;
static unsigned int sTopDownShadowSprites;
static unsigned int sTopDownShadowCars;
static unsigned int sTopDownShadowPeds;

void TopDownLighting()
{
    // The tiles are drawn before PresentTpp runs, so the sun and its shadow map have to be ready
    // by then: this is called from the game's own renderer at the start of its scene (gbh_BeginScene). Nothing of
    // the game's own projection changes — only the numbers the tile shader lights with.
    sTopDownLit = false;
    // Turn 797: the 2D view samples the GL depth maps (the Vulkan-drawn depth is uploaded into them), so its shadow
    // passes allocate them: the previous 3D frame may have been a Vulkan-only one, which left them out.
    PortPass3D::SetGlShadowTargetsNeeded(true);
    // The top-down water flag is a pointer match against the live tile textures: follow the tile table in case the
    // district's tile set was reloaded since the last frame.
    PortWorldBake::RefreshWaterTextures();
    // A reflection belongs to the 3D frame that drew it; the top-down scene never samples one.
    PortPass3D::SetReflectionAvailable(false);
    // Last frame's sprite layer is complete: it becomes the caster set of this frame's sun pass.
    const unsigned int spriteHash = PortTdSprites::Commit();
    const unsigned int carHash = PortModels3DDraw::CommitCarShadows();
    const unsigned int pedHash = PortModels3DDraw::CommitPedShadows();
    PortTdSprites::StopCapture();
    // The top-down view hears from where the game's own listener is (the character), which is what the 3D provider's
    // default placement does; once the third-person camera has moved that listener, this puts it back.
    static bool sListenerWasCamera;
    if (sTppOn)
    {
        sListenerWasCamera = true;
    }
    else if (sListenerWasCamera)
    {
        sListenerWasCamera = false;
        Miles3D_SetListenerPose(false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 1.0f, 0.0f);
    }
    // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): the loading screen's own frames (port/src/loading.cpp) come out of
    // the frontend renderer mid-boot, before the map can be baked: no top-down lighting for them.
    if (sTppOn || sTopDown3D || !PortLighting::Modern() || !gGame_0x40 || PortLoading::Active())
    {
        // The 3D pass owns the shadow map while it is on (also the top-down 3D frame, turns 355 and 486), and in the
        // classic mode nothing lights with it.
        sTopDownShadowValid = false;
        PortModels3DDraw::ClearCarShadows();
        PortModels3DDraw::ClearPedShadows();
        return;
    }
    Player* pPlayer = gGame_0x40->mDrawPlayer;
    Ped* pPed = ViewedPed(pPlayer);
    Sprite* pSprite = pPed ? pPed->GetSprite() : nullptr;
    if (!pSprite)
    {
        return;
    }
    GLRenderer* pRenderer = PortPass3D::Renderer();
    if (!pRenderer || !PortPass3D::Ensure(pRenderer))
    {
        return;
    }
    const GLFuncs& gl = PortPass3D::Funcs();
    const PortPass3D::Vec3 focus = {ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), FollowedZ(pSprite) + kFocusHeight};
    // Turn 295: the eye the tile shader turns a face's normal towards is the game's own top-down camera — straight
    // above the screen's centre, mCurPos.mZ + 8 above the ground (CurrentTopDownPose). It used to be the shared
    // core's uEye, a fake camera 14 cells south and up, which turned every wall within 14 cells of the character to
    // face south: with the sun in the north (an afternoon) every wall of the 2D view came out in shade while the 3D
    // view, whose camera really is above, lit them. uEye itself stays the fake one for the water's sky reflection.
    {
        const TopDownPose pose = CurrentTopDownPose();
        const float faceX = gViewCamera ? gViewCamera->mCurPos.mX.ToFloat() : focus.mX;
        const float faceY = gViewCamera ? gViewCamera->mCurPos.mY.ToFloat() : focus.mY;
        PortPass3D::SetTopDownFaceEye(faceX, faceY, pose.mHeight);
        if (getenv("REG2_3D_CAMDBG"))
        {
            static int sFaceCount;
            if ((sFaceCount++ % 60) == 0)
            {
                fprintf(stderr, "[faceeye] %.2f %.2f %.2f (focus %.2f %.2f)\n", faceX, faceY, pose.mHeight, focus.mX,
                        focus.mY);
            }
        }
    }
    UpdateLighting(focus);
    GatherFrameLights(focus, sLevelLight);
    {
        // The eye this pass samples with (water's Fresnel, the glint's half vector): GTA2's own top-down camera —
        // south of the character, looking down the map at about 45 degrees, north up the screen.
        const float c = 0.70710678f;
        PortPass3D::Camera camera;
        camera.mEye = {focus.mX, focus.mY + 14.0f, focus.mZ + 14.0f};
        camera.mFwd = {0.0f, -c, -c};
        camera.mRight = {1.0f, 0.0f, 0.0f};
        camera.mUp = {0.0f, -c, c};
        camera.mTanHalfFov = 0.5f;
        camera.mAspect = 16.0f / 9.0f;
        camera.mValid = true;
        PortPass3D::SetCamera(camera);
    }
    PortShader::CountCacheFrame();
    BakeWorld();
    if (!PortWorld3D::HasGeometry())
    {
        return;
    }
    // The sun's depth map, from the same blocks the 3D view shadows with, plus the casters the game draws as sprites
    // (objects as upright cards, cars as their own 3D models — a car sprite is a view from above and stood up as a
    // card it threw a stacked, jagged slab). The box is kTopDownShadowExtent instead of the 3D view's 280 cells (the
    // game's own view shows about a dozen cells), and it is centred on a whole cell, so the map only has to be
    // rendered when the character steps to another cell, the sun has moved or a caster has: the blocks do not move,
    // so the picture is still exactly right while the box stays put. Measured over 240 frames: 3,6 ms a frame for
    // that pass alone, 6,7 ms the whole top-down frame against 2,4 ms in the classic mode.
    const PortPass3D::Vec3 box = {floorf(focus.mX), floorf(focus.mY), 0.0f};
    const PortPass3D::Sun sun = PortPass3D::EffectiveSun();
    const bool boxMoved = !sTopDownShadowValid || box.mX != sTopDownShadowBox.mX || box.mY != sTopDownShadowBox.mY;
    const bool sunMoved = fabsf(sun.mToSun.mX - sTopDownShadowSun.mX) + fabsf(sun.mToSun.mY - sTopDownShadowSun.mY) +
                              fabsf(sun.mToSun.mZ - sTopDownShadowSun.mZ) >
                          0.002f;
    const bool castersMoved =
        spriteHash != sTopDownShadowSprites || carHash != sTopDownShadowCars || pedHash != sTopDownShadowPeds;
    const bool sunShadowsOn = PortPass3D::SunShadowsEnabled();
    // Turn 343: the top-down view's shadow maps come from the Vulkan backend; the original GL depth passes stay in
    // the code behind REG2_3D_TDGL=1 (and on a machine without the backend).
    const bool vkShadows = PortPass3D::TopDownShadowsVulkan();
    if (!sunShadowsOn)
    {
        sTopDownShadowValid = false;
    }
    if (!getenv("REG2_3D_NOSHADOWS") && sunShadowsOn && (boxMoved || sunMoved || castersMoved))
    {
        PortPass3D::SetShadowExtent(kTopDownShadowExtent);
        if (PortPass3D::BeginShadow(box))
        {
            if (vkShadows)
            {
                // The caster draws below feed the Vulkan shot; the GL depth target is left alone.
                PortPass3D::BeginVulkanShadowCapture();
            }
            else
            {
                PortWorld3D::Draw(gl);
            }
            // The trees stand in for the foliage blocks the bake dropped from the world mesh, so the top-down sun
            // map gets them from the same tree models the 3D view draws: a park keeps the shadows of its trees.
            if (PortModels3DDraw::Ensure(gl))
            {
                AddMapTreeModels();
                PortModels3DDraw::Draw(gl);
                PortModels3DDraw::Clear();
            }
            if (!getenv("REG2_3D_TDNOSPRITES"))
            {
                // Turn 345: with the Vulkan capture armed this records the cards as quads (the GL program is not run);
                // the Vulkan shadow passes draw them with the world's depth pipeline.
                PortTdSprites::DrawShadow(gl);
            }
            if (!getenv("REG2_3D_TDNOCARMODELS"))
            {
                // The far side of the car model goes into the map: a sprite query lifted to the roof must not meet
                // the car's own near surface and shadow the sprite it belongs to.
                gl.glEnable(GL_CULL_FACE);
                gl.glCullFace(GL_FRONT);
                PortModels3DDraw::DrawCarShadows(gl);
                gl.glCullFace(GL_BACK);
                gl.glDisable(GL_CULL_FACE);
            }
            {
                // The bodies' own models: smooth gait and rotation, like the 3D view's shadows.
                gl.glEnable(GL_CULL_FACE);
                gl.glCullFace(GL_FRONT);
                PortModels3DDraw::DrawPedShadows(gl);
                gl.glCullFace(GL_BACK);
                gl.glDisable(GL_CULL_FACE);
            }
            PortPass3D::EndShadow();
            if (vkShadows)
            {
                // The sun's map only: the lamp atlas is redrawn by the block below every frame.
                PortPass3D::VulkanShadowMaps(1);
            }
            sTopDownShadowBox = box;
            sTopDownShadowSun = sun.mToSun;
            sTopDownShadowValid = true;
            sTopDownShadowSprites = spriteHash;
            sTopDownShadowCars = carHash;
            sTopDownShadowPeds = pedHash;
            // REG2_3D_TDSHADOWDBG=1: what the top-down shadow map was rendered from — the box, the sun and how many
            // of the level's batches went into it. A map rendered from nothing leaves every tile in the sun's
            // shade (the shader reads cleared depth as an occluder), which is what "no shadows in top-down" is.
            if (getenv("REG2_3D_TDSHADOWDBG"))
            {
                const PortWorld3D::Stats stats = PortWorld3D::GetStats();
                fprintf(stderr,
                        "[tdshadow] box %.0f %.0f sun %.3f %.3f %.3f shadeLo %.3f extent %.0f batches %d shadow %d/%d "
                        "sprites %d cars %d peds %d\n",
                        box.mX, box.mY, sun.mToSun.mX, sun.mToSun.mY, sun.mToSun.mZ, sun.mShadeLo,
                        PortPass3D::ShadowExtent(), stats.mBatches, stats.mShadowDrawn, stats.mShadowDropped,
                        PortTdSprites::Count(), PortModels3DDraw::CarShadowCount(), PortModels3DDraw::PedShadowCount());
            }
        }
    }
    // The nearby lamps' shadows in the top-down view: the same perspective atlas the 3D view uses, redrawn each
    // frame because a car's headlights move and the street lamps can flicker. The sun map above is cached; this
    // one is only paid for when the frame actually has a light with a pool near the character (a daylight street
    // has none, and the classic lighting mode returned long before here).
    if (!getenv("REG2_3D_NOSHADOWS") && !getenv("REG2_3D_NOLAMPSHADOW") && PortPass3D::SunShadowsEnabled() &&
        PortPass3D::BeginLampShadows(focus) > 0)
    {
        // This block redraws the tiles from the top-down casters (sprites, tree models), so the 3D view's per-slot
        // cache no longer describes them.
        InvalidateLampShadowTiles();
        // The tree models are the same for every slot: build the instance list once, draw it into each tile, then
        // drop it, instead of adding and clearing the same trees four times a frame.
        const bool trees = PortModels3DDraw::Ensure(gl);
        if (trees)
        {
            AddMapTreeModels();
        }
        if (vkShadows)
        {
            PortPass3D::BeginVulkanShadowCapture();
        }
        for (int slot = 0; slot < PortPass3D::kLampShadowSlots; slot++)
        {
            if (!PortPass3D::LampShadowSlotActive(slot) || !PortPass3D::BeginLampShadowPass(slot))
            {
                continue;
            }
            if (!vkShadows)
            {
                PortWorld3D::Draw(gl);
            }
            if (trees)
            {
                gl.glEnable(GL_CULL_FACE);
                gl.glCullFace(GL_FRONT);
                PortModels3DDraw::Draw(gl);
                gl.glCullFace(GL_BACK);
                gl.glDisable(GL_CULL_FACE);
            }
            if (!getenv("REG2_3D_TDNOSPRITES"))
            {
                // Turn 345: with the Vulkan capture armed this records the cards as quads (the GL program is not run);
                // the Vulkan shadow passes draw them with the world's depth pipeline.
                PortTdSprites::DrawShadow(gl);
            }
            if (!getenv("REG2_3D_TDNOCARMODELS"))
            {
                gl.glEnable(GL_CULL_FACE);
                gl.glCullFace(GL_FRONT);
                PortModels3DDraw::DrawCarShadows(gl);
                gl.glCullFace(GL_BACK);
                gl.glDisable(GL_CULL_FACE);
            }
            {
                gl.glEnable(GL_CULL_FACE);
                gl.glCullFace(GL_FRONT);
                PortModels3DDraw::DrawPedShadows(gl);
                gl.glCullFace(GL_BACK);
                gl.glDisable(GL_CULL_FACE);
            }
            PortPass3D::EndLampShadowPass();
        }
        if (trees)
        {
            PortModels3DDraw::Clear();
        }
        if (vkShadows)
        {
            PortPass3D::VulkanShadowMaps(4);
        }
    }
    // The sprite layer that follows belongs to this frame's caster set.
    PortTdSprites::BeginCapture();
    PortModels3DDraw::BeginCarShadowCapture();
    PortModels3DDraw::BeginPedShadowCapture();
    sTopDownLit = true;
}

bool TopDownLit()
{
    return sTopDownLit;
}

const char* NoticeLine(int row)
{
    if (row < 0 || row >= 4 || SDL_GetTicks() >= sNoticeUntil)
    {
        return nullptr;
    }
    return sNotice[row];
}

void ContextLost()
{
    // Android takes the GL context away (the app in the background, a driver reset) and SDL makes another. The 3D
    // layer kept drawing with the dead one's names, which crashed the driver on the way back into the game. Each
    // module drops its names; the next frame makes the programs, the targets and the level's mesh again. Called with
    // no context current.
    PortWorld3D::ContextLost();
    PortModels3DDraw::ContextLost();
    PortTdSprites::Shutdown();
    PortScene::ContextLost();
    PortPass3D::ContextLost();
    sWorldBaked = false;
    sWorldFailed = false;
    InvalidateWorldShadows();
}

void ResetLevel()
{
    // A new level's map is a different set of blocks and a different style: the bake has to run again from the new
    // Level, and every GPU object built from the old one (packed VBO, tile textures, ocean) goes with it. Without
    // this BakeWorld's sWorldBaked guard skipped the bake for the whole process and the 3D view kept drawing the
    // first level's mesh, tiles and collision after a map change.
    PortWorld3D::Reset();
    sWorldBaked = false;
    sWorldFailed = false;
    InvalidateWorldShadows();
    sPedLooks.clear();
    sDerivedSprites.clear();
    sSpriteLooks.clear();
    sVeilAfter = 0.0f;
    PortModels3DDraw::ResetLevel();
    PortPass3D::ResetWeather();
    ResetAimedSprite();
    PortShot3D::Reset(); // reG2-3D (turn 806): the old level's 3D SHOTS are gone
    PortVRPlay::ResetLevel();
}
} // namespace PortFrame3D
