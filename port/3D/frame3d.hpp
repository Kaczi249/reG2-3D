// The 3D view's frame code: the behind-the-back camera, the bake of the level's blocks, and the composite of the
// whole view into the game's own frame just under the HUD.
//
// This is the only place that reaches into the game's own state; the passes themselves (pass3d, world3d,
// models3d_draw) know nothing about GTA2 structs.
#pragma once

struct STexture;
struct Vert;

class Sprite;

namespace PortFrame3D
{
// Once, with the game folder, so the addons' models are loaded before anything is drawn.
void Load(const char* pGameFolder);

// True when the addons provided any model at all.
bool Available();

// True when the behind-the-back view is on, so a sprite that has a model must not be drawn by the 2D pass.
bool TppActive();

// reG2-3D (turn 779): the 3D view's aiming mode — on foot and the AIM control held (LT on the pad, the right mouse
// button on the keyboard and mouse; pad.cpp's port_AimHeld). The reticle shows only then, the aim camera (shorter
// boom, narrower lens, over the right shoulder) follows it, and the aim assist locks only with the pad.
bool TppAiming();

// First person with AIM held: the player looks through the sights of the gun in his hand, which take the reticle's place.
bool ThroughSights();

// True when the top-down view is drawn by the 3D pipeline (frame3d.cpp sTopDown3D, turn 486): the world pass from
// the game's own top-down camera with the game's sprites, instead of the game's 2D frame. The weather's 3D effects
// and its state push belong to the 3D pipeline there too, and the 2D overlay of MapRenderer::Draw is not seen.
bool TopDown3D();
// The height of the street or the roof under a place in the air.
float StreetUnder(float x, float y, float z);
// True while the game's own sprites stand for the bodies and the cars: from above, unless TOP-DOWN VIEW asks for the models.
bool SpriteLook();

// True when the behind-the-back view redraws the whole frame, so the game's own 2D picture under it - the map's
// tiles and the 2D effects - is thrown away and need not be drawn. The sprites still walk the grid, because the
// models come from them.
bool SkipsWorld2D();

// How far ahead of the player, in cells, the game's own camera view box (Camera::mViewBounds — the 2D view rect that
// also decides where traffic and pedestrians spawn and despawn) is stretched in the behind-the-back view; 0 when it is
// left as the game has it (turn 615): in the other views, in a level's opening (opening.hpp), and in a demo, which
// only plays right with the box it was recorded with. The game's box is about six cells around the player, so its spawn rings - traffic five cells outside
// the box - sat right inside the 3D picture: cars popped in and out a few cells from the camera, each despawn leaving a
// fading 3D ghost copy behind. REG2_3D_VIEWBOX=<cells> overrides the reach.
float ViewBoundsReach();

// The 3D VIEW menu option: turn the behind-the-back view on or off at the next frame (V also toggles it).
void SetView3D(bool on);

// The same toggle as a press of V (with the dive/swoop): the touch controls' CAMERA button asks for it.
void RequestViewToggle();
// Turn 1190: the 3D view can be drawn here (PHOTO MODE needs it, whichever view is on).
bool Has3DView();

// The touch controls' look: turns the 3D view's camera at its next frame, in radians, right and down positive.
void AddLook(float yaw, float pitch);

// The screen veil of the 2D <-> 3D view change, 0 off .. 1 peak: the 3D pass's composite smears the picture it puts
// into the game's frame towards its centre with a radial zoom blur of this strength (shader/veil.glsl), with no
// colour change (the warm burst of turn 468 is gone since turn 916), so the cut between the 2D picture and the 3D
// models lands behind the blur instead of in plain sight. Turn 962: it runs under the HUD the game draws over the
// picture — the HUD stays sharp (the renderer's final present pass keeps it for the classic 2D frame only).
float ViewTransitionVeil();

// The view change's screen defocus, 0 off .. 1 peak: the composite widens the picture's blur to this (the veil's
// radius ties to it), a flat-topped envelope across the sprite card fading out and the 3D model fading in, so the
// sprite -> model change lands under the blur.
float ViewTransitionBlur();

// The defocus radius of ViewTransitionBlur() == 1, a fraction of the picture's height (the renderer's own unit):
// 0 off .. 0.050 at peak (turn 962), the same at any resolution.
float ViewTransitionBlurRadius();

// True when the frame the game is about to show has the 3D picture in it with the veil and defocus already applied
// (the composite above draws the blurred picture into the game's frame, the game draws the HUD over it after). The
// final present pass then draws none of it, so the HUD stays sharp. False on the classic 2D frame (REG2_3D_TD2D,
// Android), which the 3D pass never composites: only there does the final present pass still blur the frame.
bool ViewTransitionInPicture();

// The view's yaw in radians: the direction the camera looks, which is the direction the character aims in TPP, and
// the frame the movement keys are read in.
float CameraYaw();

// What a logic step reads of the 3D view, for a replay (port/src/step_input.hpp): where it looks, the point under the
// crosshair, the locked body, the gun's muzzle. In a replay the recorded ones are in place from EnterStep to LeaveStep, and
// the 3D view looks where the player looked.
struct StepView
{
    bool mOn, mAiming, mLoose, mPointValid, mFocusValid, mMuzzleValid;
    float mYaw, mPitch, mSlope, mReach;
    float mPoint[3], mPointZ, mPointYaw;
    float mLock[3], mFocus[2];
    int mLockPed; // its id, 0 none
    float mMuzzle[3]; // from the body
};
void GetStepView(StepView* pView);
void EnterStep(const StepView& view);
void LeaveStep();
// The muzzle of the gun the player's body holds, in a step; false without one. Where it was drawn when the step began
// (HoldMuzzle), moved along with the body.
void HoldMuzzle(const Sprite* pBody);
bool StepMuzzle(const Sprite* pBody, float out[3]);
// How steeply the view climbs, per cell.
float ViewSlope();

// The mission arrow as the 3D view shows it: drawn on the target itself instead of on a ring around the character,
// and only while the character is close to it (REG2_3D_ARROW_RANGE cells, 30 by default) and the target is on
// screen. `pScreenX/Y` come back in the HUD's own pixels and `pSin/pCos` are the arrow's own up axis there, which
// is what the sprite's rotation is built from. False when the arrow is not shown at all: the top-down ring has no
// meaning in this view, so far away there is simply no arrow.
bool TppArrow(const float* pTarget, const float* pCharacter, float* pScreenX, float* pScreenY, float* pSin,
              float* pCos);

// The model the crosshair rests on, as the sprite the game drew it from: the HUD shows that sprite above the radar so
// the player can tell what he is looking at (the 3D picture alone rarely says which car it is — and a pickup, a phone
// booth or a traffic light seen from behind reads just as little). Turn 933: every model the 3D view draws, except
// the bodies (peds); cars were the first. False when the middle of the screen meets no model this frame.
// Turn 1158: in the top-down view with models, the one under its reticle (PortTwinStick::ReticleAt).
bool TppAimedSprite(int* pType, short* pSprite, int* pPalette, short* pRemap);
// PLAN-VR (turn 1119): the middle of that thing's top in the level; `pStands` for a part of the street, not a car or a pickup.
bool TppAimedPlace(float top[3], bool* pStands);

// reG2-3D (turn 775): the 3D view's aim assist. Every body drawn this frame is noted with its class — an aggressor
// (aiming at or attacking the player) first, then an armed ped (a weapon in hand or chosen), then anyone else — and
// the crosshair's own ray (the pitch too) takes the nearest one of the best class within a lock angle. True with the
// ped's world point and its place on the screen in the HUD's pixels (for the reticle); false with nothing to lock.
bool TppAimTarget(float* pX, float* pY, float* pZ, float* pScreenX, float* pScreenY);
// The 3D view's aim heading in radians: the locked ped's direction from the player, else the direction from the
// player to the point under the crosshair (TppAimPoint, so a free-aimed shot leaves for where the crosshair rests
// instead of parallel to the camera over the shoulder), else CameraYaw(). Every shot, the character's facing while
// attacking and the reticle read it, so the crosshair can be on a body above or below the shooter (a ramp, a roof, a
// bridge) and not only on the level plane.
float TppAimYaw();
// PLAN-VR: he drives a vehicle whose chosen weapon fires where he looks.
bool CarGunAims();
// The body the aim assist locked (a Ped*), nullptr when there is none: the 3D shots' flight (port/src/shot3d.cpp)
// aims at its feet, and the aim assist's instant hit (twin_stick.cpp's VerticalAssist) takes a shot to it when the
// flight is off and it stands off the shooter's level.
void* TppAimTargetPed();
// reG2-3D (turn 999): the world point under the crosshair — the camera's ray marched to the level's geometry (or to
// the player's own floor when the look is down, or its far point when climbing). The 3D shots' free aim heads for it
// and climbs to its z from the bullet's own spawn point, so the shot meets the crosshair (turn 806: the climb alone,
// from the player and along the camera's yaw, left every shot the shoulder offset's width beside the crosshair).
bool TppAimPoint(float* pX, float* pY, float* pZ);
// Turn 1068: the point a shot of the player's has to go through to land on the reticle (the locked body's chest, else the
// point under the crosshair: a body, a car or the level) and the level the game's bullet has to be on there to hit it.
bool TppShotAim(float out[3], float* pHitZ);
// Turn 1187: a pair of pistols is fired without aiming, and its shots part as the original's do. In first person, where the
// body is in its aiming mode all the time, only the AIM control counts; in the headset each gun points for itself.
bool PairLoose();

// What the camera looks at (the player's position, or the cell REG2_3D_CAMAT pointed it at): the coordinates the
// debug overlay shows so a place on a screenshot can be reported and found again.
bool Focus(float* pX, float* pY, float* pZ);

// The sprite-hiding hook from Sprite::Draw: true when this sprite is drawn by the model pass instead.
bool HideSprite(void* pSprite);

// A quad the game draws beside its sprites, onto the 3D picture, which covers it (blood, from above the strafe legs too):
// texels and alpha in its first four vertices, their corners on the map in the four after them, as Sprite::Draw's. `layer`: the map layer
// it is drawn with, or -1 when it lies on the sprite just drawn, in the same light.
void AddTopDownQuad(const STexture* pTexture, const Vert* pVerts, int layer);

// The frame hook from Game::Draw, after the world and before what lies on it (the heat haze, the scores, the HUD): the
// 3D view is drawn and composited here so they land on top of it.
void PresentTpp();

// A level is starting (a new game, RETRY or a loaded save): the previous map's baked world, its tile textures and
// the per-level model caches go, so the next frame bakes this level instead of drawing the last one's geometry and
// tiles. Called from InitializeGame before the new map loads.
void ResetLevel();
// The GL context is gone with all its objects: forgets them, to be made again in the new one.
void ContextLost();

// The top-down view's own lighting pass (the sun's shape and its shadow map), run from the game's renderer at the
// start of its scene while the 3D view is off: the same sun and the same map the 3D view lights with, so the two
// views agree at every hour without either one being drawn twice. Does nothing in the classic lighting mode.
void TopDownLighting();

// reG2-3D (turn 939): the level's one-time 3D preparation — the addons' models, the map's bake (the world build and
// the pause menu's map) and, in the top-down view, the sun's map — run while the finished loading picture is still
// on the screen instead of in the first frame of the level, which stalled for about a second there. Called from
// PortLoading::Finish after the level has booted; nothing is drawn to the screen, so the loading picture stays.
void PreloadLevel();

// True when this frame's top-down tiles are lit by the modern pass (the scene shader asks: 1 means the sun's shape,
// the shadow map, the glint and the water are on).
bool TopDownLit();

// The notice shown when the 3D view cannot run on this machine (after V, or once when it fails): line `row` of up to
// four, or null when there is none to show. PortDebug3D::DrawOverlay draws them over the HUD.
const char* NoticeLine(int row);

// reG2-3D (turn 778): one game tile's RGBA pixels (the palette expanded, its own alpha kept), for the flat map. The
// pointer stays good only until the next call.
bool TilePixels(const void* pTexture, const unsigned int** ppPixels, int* pWidth, int* pHeight);
} // namespace PortFrame3D
