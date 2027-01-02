// Draws the level's models (the player's vehicle or body, from addons/models) in the 3D view's camera.
//
// The loader and the sheets are the ones the module already had (models3d.cpp, tex_rgba.cpp): this file is only the
// per-frame part — which instances exist, and pushing them through one program.
#pragma once

#include "ped_physics.hpp"
#include "gl_funcs.hpp"
#include "particles3d.hpp"

#include <vector>

namespace PortModels3D
{
struct Mesh;
}

namespace PortPass3D
{
struct Camera;
}

namespace PortModels3DDraw
{
// The garment layers of a pedestrian's body (tools/blender/build_ped.py): the model carries every garment at once
// — the T-shirt's short sleeve and a jacket's long one, the vest and its pouches, gloves, a duty belt with a
// holster, boots or low shoes, cargo pockets — and the outfit of the look the body wears picks the ones drawn.
// The bits are the look's (`port/src/ped_looks.hpp`: what each ped_remap_enum look wears).
// The head's variants in the ped model (build_ped.py): haircuts ped_hair_0..10 and faces ped_skin_f0..9.
const int kPedHairCuts = 11;
const int kPedFaces = 10;
const int kPedShavenHead = kPedHairCuts; // no cut drawn
enum PedOutfitBits
{
    kPedShortSleeves = 1u << 0,   // ped_sleeve_short instead of the long sleeve
    kPedBareArms = 1u << 1,       // no sleeve at all: the arm is the skin under it
    kPedVest = 1u << 2,           // the tactical vest: shell, straps, pouches
    kPedGloves = 1u << 3,         // fingerless gloves over the wrist and the palm
    kPedDutyBelt = 1u << 4,       // belt pouches and the drop-leg holster
    kPedBoots = 1u << 5,          // ped_shoes_boot instead of the low shoes
    kPedCargoPants = 1u << 6,     // the bellows pockets on the thighs
    kPedHelmet = 1u << 7,         // the helmet (police, army): drawn instead of the hair
    kPedJacket = 1u << 8,         // the leather jacket: shell over the shirt, collar, zip, chest zip pocket, back yoke
    kPedRolledSleeves = 1u << 9,  // the jacket sleeves rolled below the elbow (bare forearms) instead of long ones
    kPedWatch = 1u << 10,         // the wristwatch on the left wrist
    // The NEKKID cheat's look (ped_looks.hpp: remap 26, the naked dummy): the undressed body in trunks (ped_mannequin,
    // build_ped.py) — it hides every garment and keeps the head, the hair and the hands.
    kPedMannequin = 1u << 11,
    // The SWAT chest star on the vest (turn 961): drawn only by the look that sets the bit (build_ped.py
    // ped_vest_badge, the ConceptArts-GTA2-Sketch-SWAT2 star).
    kPedVestBadge = 1u << 12,
    // The shoulder pad of the hi-vis vest (the amber pad over each upper arm in the Sketch-Sheet cop and the SWAT2
    // art, turn 961): drawn only by the looks that set the bit (build_ped.py ped_vest_pad).
    kPedPads = 1u << 13,
    // Turn 977: the second outfit on the same body — each garment its own shell, its own sleeves and its own trim
    // (build_ped.py: ped_hoodie, ped_sweater, ped_bomber, ped_coat, ped_overshirt and their ped_sleeve_*). A top
    // (kPedJacket and these five) covers the shirt's placket and collar and shows the crew neck instead, like the
    // tee does.
    kPedHoodie = 1u << 14,     // the hooded sweatshirt: closed shell, hood down the back, kangaroo pocket, ribbed hem
    kPedSweater = 1u << 15,    // the knit sweater: closed shell, ribbed hem and cuffs, cable chest panel
    kPedBomber = 1u << 16,     // the bomber jacket: ribbed waistband and cuffs, zip, stand collar, welt pockets
    kPedCoat = 1u << 17,       // the parka: closed, a short skirt over the seat, belt, lapels, buttons
    kPedShorts = 1u << 19,     // shorts to the knee over the bare leg instead of the long trousers
    kPedTallBoots = 1u << 20,  // with kPedShorts: knee-high boots, the shorts tucked into them as breeches
    // Turn 1039: the wear of the concept art (build_ped.py, "the wear of the concept art").
    kPedLongCoat = 1u << 21,   // the special agent's leather coat to the calf, open over shirt and tie
    kPedSuit = 1u << 22,       // the suit jacket over shirt and tie
    kPedGlasses = 1u << 23,    // dark glasses
    kPedLab = 1u << 24,        // the scientist's mask, the meter on his chest and the belt with the dial
    kPedBalaclava = 1u << 25,  // the SWAT's, under the helmet
    kPedLoony = 1u << 26,      // the round L badge and the eyes on springs
    kPedKrishna = 1u << 27,    // the mark on the forehead and the tract on the coat
    kPedZaibatsu = 1u << 28,   // the Z on the suit's breast
    kPedPlaid = 1u << 29,      // the checks of the overshirt, with the redneck's braces and cap
    kPedOwnFace = 1u << 31,    // no mask over the face: the player in a mission's disguise (KeepHeroHead, turn 1193)
    kPedGilet = 1u << 30,      // the hero's sleeveless jacket and its strap, the arms bare from the shoulder
    kPedOvershirt = 1u << 18,  // the open overshirt worn over the tee: open front, shirt collar, flap chest pockets
};

// One model placed in the level: a loaded model index, a position in cells, a scale and a facing angle in radians.
// A pedestrian also carries the eleven colours its materials take, in the order shirt, pants, skin, hair, shoes,
// sleeve, vest, gear (belt, pouches, holster, gloves), helmet, goggles, trim (badge, reflective stripes): the first
// six are read from the very sprite the game would have drawn, the rest derived from them (or the look's own), and
// every body on screen keeps its own.
// An action of the game's own sprite frames played on the skeleton (ped_clips.hpp, solved by tools/models/pedclips.py):
// `mClip` a PedClips::Clip or -1, `mAt` the key it is at with the way to the next one, `mWeight` how far it has taken
// over from the walk. A change of clips crosses over from `mFrom` at `mFromAt` by `mMix`. `mLegs` is the clip's share
// of the legs (a punch thrown on the move leaves them to the walk) and `mMirror` swaps the two sides.
struct PedClipPlay
{
    int mClip = -1;
    float mAt = 0.0f;
    int mFrom = -1;
    float mFromAt = 0.0f;
    bool mFromMirror = false;
    // A second clip laid over all that by `mOverMix`: the sprite's frame over the seat a body goes to or comes from.
    int mOver = -1;
    float mOverAt = 0.0f;
    float mOverMix = 0.0f;
    bool mOverMirror = false;
    // A hand (the left one, or the right) on something, over the pose by `mReach` as far as the arm is long enough: the door's handle, the man who is
    // thrown out. In the body's own space (x to its left, y up, -z ahead).
    float mReach = 0.0f;
    float mReachAt[3] = {};
    bool mReachRight = false;
    float mMix = 1.0f;
    float mWeight = 0.0f;
    float mLegs = 1.0f;
    bool mMirror = false;
    // A driver's hands closed round the steering wheel, over whatever the clip does with his arms: for the left hand and the
    // right one the point of the rim they hold, the way from the hub to it and the way up along the rim, and the way of the
    // column towards him; in the body's own space (x to its left, y up, -z ahead).
    bool mHold = false;
    float mHoldMix = 1.0f; // how far they have come to it
    float mRim[2][3] = {};
    float mRimOut[2][3] = {};
    float mRimUp[2][3] = {};
    float mRimAxis[3] = {};
};

// PLAN-VR: the player's own hands where the headset's controllers are, in the level (cells). The arm follows the hand.
struct OwnHand
{
    bool mOn = false;
    float mAt[3] = {};      // the middle of the fist
    float mFingers[3] = {}; // the way of the outstretched fingers, and of a gun's barrel
    float mThumb[3] = {};   // the way of the thumb along what the fist holds, and of a gun's top
    float mOpen[5] = {};    // FingerPose's own scale: the index, the middle, the ring, the little finger, the thumb
    float mSupport = 0.0f;  // the left hand on the gun in the right one: how far it takes the gun's own hold, 0..1
    int mHolds = -1;        // a model in the hand beside the weapon (FindWeapon: a magazine, a receiver)
    bool mGun = false;      // the weapon is in this hand (the left one's: the second of a pair)
    bool mKicks = false;    // this hand's gun has a kick of its own, mKick, not the body's mRecoil (a pair that fires in turn)
    float mKick = 0.0f;
    float mRim = 0.0f;      // how far the hand is closed round the rim of the steering wheel (or a handle), 0..1
    float mRimThick = 0.0028f; // half the thickness of that rim or handle, in cells
};
struct OwnBody
{
    OwnHand mHand[2];     // left, right
    bool mPlace = false;  // stand him under the headset: his place and his facing
    float mX = 0.0f, mY = 0.0f, mAngle = 0.0f, mSink = 0.0f;
    // The gun in the holster (FindWeapon), -1 for none: where its grip is, the way of its barrel and of its top.
    int mStowed = -1;
    float mStowAt[3] = {}, mStowAhead[3] = {}, mStowTop[3] = {};
    // A magazine that falls out of the gun or out of the hand, placed the same way; -1 for none.
    int mLoose = -1;
    float mLooseAt[3] = {}, mLooseAhead[3] = {}, mLooseTop[3] = {};
    // The cigarette he has thrown away (wpn_27), the same way.
    int mStub = -1;
    float mStubAt[3] = {}, mStubAhead[3] = {}, mStubTop[3] = {};
    bool mGunOpen = false; // the gun in the hand has no magazine in it
    bool mNoGun = false;   // the weapon the game has him hold is not drawn: a grenade just thrown
};

struct Instance
{
    int mModel;
    float mX, mY, mZ;
    float mScale;
    float mAngle;
    float mColours[11][3];
    bool mHasColours;
    // Which garment layers the body wears (PedOutfitBits): 0 is a plain long-sleeved body in low shoes and a belt.
    unsigned int mOutfit;
    // The car colour slots (CarColourSlot): 0 paint, 1 trim/dark (trim, underbody), 2 chrome, 3 tail lamp, 4 tyre
    // rubber, 5 rim steel, 6 headlamp lens, 7 bumper, 8 glass (the sprite's window colour, turn 385).
    float mCarColours[9][3];
    bool mHasCarColours;
    // The game sprite this body stands for (the ped's Sprite*), for whatever has to find the body's own geometry
    // after the draw: the muzzle of the gun in its hand (PedMuzzle).
    const void* mSource;
    // A sprite standing in for a model, for the build that checks the 3D level against the game's own picture: the
    // sprite's own texture, laid flat where the game would have drawn it.
    const void* mSpriteKey;
    float mSpriteWidth, mSpriteHeight;
    // The gang icon a car wears (its texture): laid into the model's `car_emblem` patch on the roof. Null: no icon, and
    // the patch is not drawn.
    const void* mEmblemKey = nullptr;
    // The card's triangles in SpriteVerts(): the unit quad by default, AddFlatQuad's own otherwise.
    int mFirstVert = 0, mNumVerts = 6;
    // Whether the sprite casts a shadow (the game's own CastsShadow: peds, cars, objects with mHasShadows) — the
    // 3D depth pass draws it as an upright alpha-tested card, the same silhouette the top-down view casts.
    bool mSpriteShadow;
    // Turn 510: a model drawn only into the depth passes (the sun's maps and the lamp tiles), skipped in the colour
    // and mirror passes: in the top-down 3D view the colour picture is the game's sprites, while a car or a body
    // still casts its 3D model's shadow as the 3D view does.
    bool mShadowOnly = false;
    // Turn 540: how far the card's shadow lookups are lifted (in cells): the top-down 3D view's car and body cards
    // lie under their own shadow-only model, so their sun and lamp shadows are queried at the model's roof, the way
    // the classic top-down view lifts a car's sprite query (PortTdSprites::SetCarSpriteShadowLift).
    float mSunLift = 0.0f;
    // Turn 633: the depth plane a top-down 3D view sprite card is depth-tested at (world z): the sprite's own game
    // layer (Sprite::ComputeZLayer + 1 — the top of the layer whose blocks the classic 2D renderer draws before the
    // sprite), so a ramp surface under the card cannot clip it. 0 keeps the card's own world z.
    float mDepthZ = 0.0f;
    // Turn 633: the car's night-light overlay card (the game's own light deltas drawn as a second colour-keyed quad
    // over the car at dusk/night, Sprite::Draw's pgbh_DrawQuad(128, ...)): unlit, the art as it is.
    bool mUnlitCard = false;
    // A mark on the ground in the 3D view (a skid, oil, a pool of blood): blended, its edge soft.
    bool mMark = false;
    // A static map piece (the crane mast): never faded out by the game's body drawing range.
    bool mAlwaysDrawn;
    // PLAN-VR stage 1: the player's own body in the eye view: left out of the colour passes, its shadow stays.
    bool mEyeHidden = false;
    float mEyeFade = 1.0f; // in the colour passes only: the player's body as the camera glides into its head
    // PLAN-VR stage 1: the car the eye view sits in: it and the people in it do not fade out of the eye's way.
    bool mEyeInside = false;
    // The first-person view's own body: drawn without its head in the colour passes (the eye is in it).
    bool mNoHead = false;
    // The first-person body leant back about its own eyes by this angle, in the colour passes only: the arms and the
    // gun follow a look upwards and stay in the picture (SetLastEyeTilt).
    float mEyeTilt = 0.0f;
    bool mOwnHands = false;     // PLAN-VR: the arms go where SetOwnBody's hands are
    // How far (0..1) the first-person body hangs on the camera instead of standing on its feet, and where frame3d.cpp has put it
    // off its own place (cells, the level's axes). See MakePose.
    float mEyeHold = 0.0f;
    float mEyeOff[3] = {0.0f, 0.0f, 0.0f};
    float mEyeSwing[6] = {}; // how what it holds is moved and turned in the view's axes (TurnEyeBody)
    float mEyeSwingLeft[6] = {}; // the same of the left one of the paired pistols
    float mSights = 0.0f; // how far (0..1) he has the gun up before his eye, looking through its sights (SetLastSights)
    bool mFirstPerson = false;  // the player's own body seen from its eyes: the arms take the first-person holds
    // How far his aim points up (radians): the shoulders lift the arms and the gun by it (SetLastAimPitch).
    float mAimPitch = 0.0f;
    // A ground decal: a skid mark or a blood pool lies on the floor at the sprite's own angle instead of standing
    // up facing the camera, which is how the game's own top-down view shows it.
    bool mFlat;
    // A flamethrower flame particle: additive and unlit, drawn after the bodies so the overlapping frames read as
    // one continuous jet from the muzzle (src = the game's own particle frames).
    bool mFlame;
    // A body that has gone down: it holds no weapon, and its clip (mClip) lays it on the floor.
    bool mProne;
    PedClipPlay mClip;
    // How far through the walking cycle this body is, and how much of it to show: phase accumulates with the distance
    // the body covers, the swing is zero for one standing still. `mWalkRun` is how far the walk has turned into a
    // run (0 walking, 1 running), taken from the body's own speed.
    float mWalkPhase;
    float mWalkSwing;
    float mWalkRun;
    // A body in the air: 0 on the road, otherwise how far through the game's own jump frames it is (0..1; the pose
    // mixes over the walk by sin(pi*mJump)), and how far the jump is the vault over a vehicle (0 plain jump .. 1 the
    // vault: frame3d eases it over real time so the vault is not cut in when the collision starts).
    float mJump;
    float mVault;
    // A gun in the hands: 0 unarmed, 1 carried in one hand, 2 in both, 3 a thrown weapon (molotov, grenade);
    // `mAttack` raises it to the aim. `mPunch` is the game's Punching_4 frame progress (0..1, negative when the
    // body is not punching or throwing) and `mRecoil` the kick of a shot (0..1, decaying).
    float mWeapon;
    float mAttack;
    float mPunch;
    float mRecoil;
    // A weapon being drawn, holstered or swapped between classes: the pose blends from the class the body carried
    // (`mWeaponPrev`, 0 unarmed .. 4 paired) to `mWeapon` by `mWeaponBlend` (0..1, frame3d eases it over about a
    // tenth of a second) instead of the arms snapping to the new hold in one frame.
    float mWeaponPrev = 0.0f;
    float mWeaponBlend = 1.0f;
    // Turn 790: how far the gun sits in the rest hold instead of the mid-height carry — the weapon lowered by the
    // thigh, the arm nearly straight, the wrist loose. 1 for the player in the 3D view: the AIM control (frame3d.cpp
    // TppAiming) raises it to the aim through mAttack and letting go drops it back to the rest. A body with no rest
    // (the pedestrians, whose game AI has only "attacking" or not) keeps the old carry at 0. The wrist's own
    // resting bend follows it (JointPose).
    float mRest = 0.0f;
    // Turn 800: where the head is turned to look at something (radians, the player passing by): the neck joints and
    // the head share it, so a pedestrian glances after the player instead of staring straight ahead. Signed like
    // the instance's own angle (world yaw from the body's facing: positive is to the body's left); 0 faces forward.
    float mLook = 0.0f;
    // The clock (seconds) a standing body breathes and shifts its weight on, and how far it is into the fighting
    // pose (0 the ordinary body, 1 the guard a punch or a throw is thrown from). Both come smoothed from the caller:
    // the game's aim flag and its Punching_4 frames are steps, and the pose eases into them.
    float mIdle;
    float mGuard;
    // A cigarette in his hand: 0 no, 1 the hand raised to the mouth (Char_B4_state::Smoking_35 runs 0..1..0 over the
    // game's own smoking frames, so the arm comes up, stays for the drag and drops again).
    float mSmoke;
    // A soft glow on the one material that can light itself (the phone booth's handset while the phone rings):
    // only the mesh the draw loop finds under the object's handset colour slot gets it, every other mesh gets 0.
    float mGlow;
    // The sprite this model stands in for, sampled by the model's own faces: a car's top surfaces then carry the art
    // of its own sprite — the stripes, the vents, the shading of that model — instead of a flat paint colour.
    const void* mPlanKey;
    // The car's footprint in cells (from the game's own car table) — with the sprite's own opaque rectangle and the
    // model's top, these drive the sprite mapping the shader computes. Nothing of the original sprite layout is
    // stored in the model file.
    float mPlanWidth;
    float mPlanHeight;
    // How badly the thing this instance draws is damaged, 0 untouched .. 1 wrecked. A car reads it from the car's own
    // damage, the same number that picks the sprite the game's top-down view shows; the shader turns it into the
    // scratches and the duller paint of a car that has been hit.
    float mDamage;
    // A wreck (`Car::IsMaxDamage()`): the burnt-out body sits on its springs — the shader squashes it towards the
    // ground instead of leaving a car that is only darker and dented (turn 249).
    float mWreck;
    // The 2D <-> 3D view change's cross-fade (`PortFrame3D::ViewTransitionModelBlend`): 1 on an ordinary frame. A
    // body's model fades in with this alpha while its game-sprite billboard fades out with 1 - it, so the swap from
    // the 2D picture's sprites to the 3D models reads as a dissolve instead of a cut.
    float mFade;
    // Turn 556: the smooth spawn/despawn fade of a car or body model. `mFadeKey` is the game sprite the model stands
    // for (a car's or a body's Sprite*), the identity the fade follows from frame to frame; `mSmoothFade` is that
    // fade's alpha (0 invisible .. 1 solid), multiplied into uFade with mFade. A model the game loads ramps in and
    // one it drops leaves a ghost that ramps out (UpdateModelFades).
    const void* mFadeKey = nullptr;
    float mSmoothFade = 1.0f;
    bool mGhost = false;
    // The car's own `mDamagedAreas` bits: front lamps and roof light. A lens the game has already broken is dark
    // here too, rather than a lamp shining out of a smashed headlight.
    unsigned int mDamageBits;
    // The car's emergency lights are switched on this frame (`Car::AreEmergencyLightsOn()`): the roof beacons only
    // flash while the car actually runs its siren, never on a parked police car.
    bool mSiren;
    // Whether the game currently draws the car's lit headlights and brake lights (Car::SetHeadlightDeltas /
    // UpdateBrakeLights set the sprite's own delta bits): the lens materials on the model light up with them, so a
    // car at night shows the same lit lamps its sprite does.
    float mLampFront;
    float mLampRear;
    // The roof turret's turn relative to the hull, in radians: the game keeps it on the attached cannon sprite
    // (tank cannon, water cannon, gun jeep machine gun: `Car::HandleRoofTurretRotation` / `PortTwinStick::AimTurret`).
    // The shader turns every mesh whose material names a turret about the turret base's own centre.
    float mTurretAngle;
    // How far the steering wheel is turned, in radians, to the left positive (SetLastSteering).
    float mSteering = 0.0f;
    // How far the handbrake's lever is pulled, 0 let go .. 1 (SetLastBrake).
    float mBrake = 0.0f;
    // The tank's gun from inside: how far the lever that fires is pulled, 0..1, and whether a round is in it (SetLastGun).
    float mFire = 0.0f;
    bool mLoaded = true;
    // What the instruments show: the speed in km/h and how whole the car is, 1 .. 0 (SetLastGauges).
    float mSpeed = 0.0f;
    float mHealth = 1.0f;
    float mTrip = 0.0f;  // km since the player got in
    float mTubes = 0.0f; // the picture tubes: 0 not there, only the player's own car has them; up to 1 as they warm up
    // How far each of the car's doors is open, 0 shut .. 1 swung out, straight from the game's own Car_Door state
    // (car door states opening_2/open_1/closing_3 and the door's animation frame).
    float mDoors[4];
    // The car's lean on a slope, in radians: pitch about its own lateral axis (nose up positive) and roll about its
    // length (the right flank up positive). Set by the caller from the map's ramp height field under the wheels.
    float mTilt[2];
    // The wheels of a car whose body moves on its springs (SetLastSuspension): the lean of the road alone, and how far
    // the body stands above its rest over them, in cells. mTilt and mZ are the body's.
    float mWheelTilt[2] = {0.0f, 0.0f};
    float mHeave = 0.0f;
    bool mSprung = false;
    float mSkyline[8];  // what stands round a car (SetLastSurroundings)
    float mSkyOpen[2];
    // Which of the pedestrian model's hair styles this body wears (ped_hair_0..10, tools/blender/build_ped.py): the
    // model carries all of them and only the chosen one is drawn.
    int mHair;
    // And which facial hair: a moustache, a goatee, a full beard or a stubble (ped_beard_1..4_f0..9, one set per face
    // shape, like the skin); 0 is clean-shaven and has no geometry in the model.
    int mBeard;
    // And which of the ten face shapes the head is built in (ped_skin_f0..9 / ped_lip_f0..9): jaw, chin, nose and
    // mouth differ between them; the eyes, the brows, the ears and the hair are shared.
    int mFace;
        // The hand weapon this body carries, by its shape (0 pistol, 1 two-handed gun, 2 molotov, 3 grenade;
        // weapons/wpn_0..3): hung off the right hand's joint so the hand that is raised to aim actually holds
        // something. -1 keeps the hands empty.
        int mWeaponModel;
        // Being electrocuted (Char_Anim_state::Electrocuted_17): the lying body quivers.
        float mShock;
    // The body's physics (SetLastBody): its springs' pose this frame, and what a fall is worked out with.
    PortPedPhysics::Body* mBody = nullptr;
    PortPedPhysics::Motion mMotion;
    PortPedPhysics::FloorAt mFloorAt = nullptr;
    float mBodyDt = 0.0f;
    int mBodyFrame = 0;
    bool mFalls = false;
    float mGather = 0.0f; // SetLastGather
    // Somebody sitting in a car: the car's place in the list, -1 for everything else (SetLastRider).
    int mHost = -1;
    // The body's joints in this frame's pose list, -1 until a pass has worked them out.
    mutable int mPose = -1;
    // Which figure the body has (Physique, SetLastPhysique).
    int mPhysique = 0;
    // What its shape depends on, 0 until somebody has asked (PoseKey).
    mutable unsigned int mPoseKey = 0;
};

// One sprite's pixels, as the game's palette expands them, handed over until the next upload.
struct SpriteSource
{
    const unsigned int* mPixels;
    int mWidth;
    int mHeight;
};
using SpriteLoader = bool (*)(const void* pKey, SpriteSource* pOut);
void SetSpriteLoader(SpriteLoader pLoader);

// True when sprites stand in for the models: the test build, and REG2_3D_SPRITES at runtime.
void SetSpritesInsteadOfModels(bool on);
bool SpritesInsteadOfModels();

// The car's paint colour sampled by the pixel analyzer from its sprite (the body paint without the baked
// reflections). False when the sprite cannot be read; the caller then falls back to its own sample.
bool CarPaintSample(const void* pKey, float out[3]);

// The car's part colours the per-pixel material model sampled (turn 384): `out` is [9][3] in the CarSlot order —
// 0 paint, 1 trim/dark (trim, underbody), 2 chrome, 3 tail lamp, 4 tyre rubber, 5 rim (not sampled here), 6 headlamp
// lens, 7 bumper, 8 glass (the sprite's own window colour, turn 385). `has[s]` is false where the sprite had no
// pixel of that material (the caller samples it its own way). False when the sprite cannot be read at all.
bool CarPartSamples(const void* pKey, float out[9][3], bool has[9]);

// The top-down view's car shadow casters: the car's own 3D model, drawn into the top-down sun map instead of the
// upright sprite card. A car sprite is a view of the car from above, so standing it up as a card and projecting it
// at the sun gives a stacked, jagged slab; the model projects the car's real silhouette. Captured during the game's
// sprite layer, committed and drawn in the next frame's shadow pass, exactly like PortTdSprites.
struct CarShadow
{
    int mModel;
    float mX, mY, mZ;
    float mScale;
    float mAngle;
    float mPlanWidth;
    float mPlanHeight;
    float mDamage;
    unsigned int mDamageBits;
    float mDoors[4];
};
void BeginCarShadowCapture();
void CaptureCarShadow(const CarShadow& caster);
unsigned int CommitCarShadows();
void ClearCarShadows();
int CarShadowCount();
// Draws the committed cars into the bound sun shadow map (inside BeginShadow/EndShadow), with the same model program
// the 3D view uses for its depth pass.
void DrawCarShadows(const GLFuncs& gl);

// The top-down view's pedestrian shadow casters: like the cars, a body casts its 3D model into the sun/lamp maps
// instead of its sprite card. The card was the sprite art of the current walk frame stood on edge, so the shadow
// jumped with every animation frame and swung round the body as it turned; the model animates and turns smoothly
// with the body, as it does in the 3D view.
struct PedShadow
{
    int mModel;
    float mX, mY, mZ;
    float mScale;
    float mAngle;
    float mColours[11][3];
    float mPhase;
    float mSwing;
    float mRun;
    unsigned int mOutfit;
    bool mDown;
    PedClipPlay mClip;
    int mPhysique = 0;
};
// The figures a body can have besides its file's own, for the man and the woman alike (models3d_draw.cpp, kPhysiques).
enum PedPhysique
{
    kPhysiqueAverage,
    kPhysiqueLean,
    kPhysiqueAthletic,
    kPhysiqueStocky,
    kPhysiqueHeavy,
    kPhysiqueCount
};
void SetLastPhysique(int physique); // of the body added last
void BeginPedShadowCapture();
void CapturePedShadow(const PedShadow& caster);
unsigned int CommitPedShadows();
void ClearPedShadows();
int PedShadowCount();
// Draws the committed pedestrians into the bound shadow map (inside BeginShadow/EndShadow or a lamp slot), with the
// same model program the 3D view uses for its depth pass.
void DrawPedShadows(const GLFuncs& gl);

// The renderer's clock, in seconds of wall time: the emergency beacons flash on it.
void SetClock(float seconds);

void Clear();
// `alwaysDrawn` keeps a static piece of the level (a map decor model placed from the pool, not from the game's own
// drawing hook) outside the body-sprite drawing range: it stays drawn at any distance instead of fading at 10 cells.
void Add(int model, float x, float y, float z, float scale, float angle, bool alwaysDrawn = false);
void AddPed(int model, float x, float y, float z, float scale, float angle, const float colours[11][3]);
// The same, with the walking cycle: `phase` in radians, `swing` 0 (standing) to 1 (a full stride), `walkRun` 0 (a
// walk) to 1 (a run) — the caller takes both from the body's speed.
void AddPed(int model, float x, float y, float z, float scale, float angle, const float colours[11][3],
            float walkPhase, float walkSwing);
// The same, in the air over a vehicle: `jump` is 0..1 through the game's own jump frames and `vault` how far the jump is
// the one over a vehicle (the plain jump is a clip, SetLastPedClip).
void AddPed(int model, float x, float y, float z, float scale, float angle, const float colours[11][3],
            float walkPhase, float walkSwing, float jump, float vault, float weapon = 0.0f, float attack = 0.0f,
            int hair = 0, int beard = 0, int face = 0, float punch = -1.0f, float recoil = 0.0f,
            unsigned int outfit = 0u, float smoke = 0.0f, float walkRun = 0.0f, int weaponModel = -1,
            float idle = 0.0f, float guard = 0.0f, const void* pSource = nullptr, float rest = 0.0f, float look = 0.0f,
            float weaponPrev = 0.0f, float weaponBlend = 1.0f);
// The muzzle of the gun the body drawn for this game sprite holds, in world space (x, y, height): the weapon
// model's own muzzle — its furthest point down the barrel — carried by the hand joint while the body was posed and
// then by the instance transform, so a shot's flash and smoke come out of the barrel and not out of a point guessed
// under the sprite. False when that body was not drawn holding a weapon this frame (or at all).
// `left`: the gun in the left hand, for a body that holds the paired pistols (else the one it has).
// Until the body is posed in this frame it is the muzzle of the frame before; `pBodyNow` (x, y), where the body's sprite is
// now, moves it along.
bool PedMuzzle(const void* pSource, float out[3], bool left = false, const float* pBodyNow = nullptr);
// Frames since the body's muzzle was recorded; -1: never (REG2_3D_TRACERDBG's line).
int PedMuzzleAge(const void* pSource);
// The same, with the barrel's own direction (a unit vector in world space): turn 979 lays the flamethrower's stream
// along the gun rather than down the body's facing.
bool PedMuzzleRay(const void* pSource, float outPos[3], float outDir[3], const float* pBodyNow = nullptr, bool left = false);
// The outside handle of a car's door (the game's door, 0..3) as far as it is open (0..1), in the car model's own axes; false
// for a car without such a door on a hinge or a rail.
bool DoorHandle(int model, int door, float open, float out[3]);
// Whether the model has a door there at all: a tank is climbed into from above.
bool HasDoor(int model, int door);

// The action clip the body added last plays (the jump, the car doors, the punch, the falls and the lying poses).
// `down` is a body that has gone down, which holds no weapon; `shock` 0..1 the current that shakes it.
// The body's own physics (ped_physics.hpp), kept by the caller from frame to frame: `motion` is what its springs give this
// frame's pose, `falls` a body off its feet, which goes down as a ragdoll over the ground `floorAt` tells of. `frame` is
// the caller's own count of frames.
void SetLastBody(PortPedPhysics::Body* pBody, const PortPedPhysics::Motion& motion, float dt, int frame, bool falls,
                 PortPedPhysics::FloorAt floorAt);
// Lying, he is about to be let go: how far, 0..1, by the game's own count (turn 1173). `kGathered` of getting up is done by then.
constexpr float kGathered = 0.55f;
void SetLastGather(float gather);
void SetLastPedClip(const PedClipPlay& clip, bool down = false, float shock = 0.0f);
// How many bodies and cars were handed in so far: the next one's place in the list.
int InstanceCount();
// The body added last sits in the car at place `host`: it fades with the car, casts no shadow of its own and is left out
// where the car's windows are too far away to look through.
void SetLastRider(int host);
// The car added last: its steering wheel turned by `angle` radians, to the left positive.
void SetLastSteering(float angle);
// And its handbrake's lever pulled by this share of its way, 0..1.
void SetLastBrake(float pulled);
// And the gun in its room: the lever's share, and whether it is loaded.
void SetLastGun(float pulled, bool loaded);
// What the needles and the picture tubes of the car added last show: km/h, how whole it is (1 .. 0), the km it has gone with
// the player in it, and how far the tubes have warmed up (Instance::mTubes).
void SetLastGauges(float speed, float health, float trip, float tubes);
// What the radio's tube shows: 1 .. 11 the game's stations by number, 12 MIXTAPE, 13 RADIO OFF, 0 none, and its frequency (0: none).
// For the tests: measures every pose made from now on (joint_limits.hpp), and writes what was seen as a table.
void WatchJoints(bool on);
bool WriteJoints(const char* pPath);
// The same for the hands on a gun: how deep their skin is in it and in each other (vr/grip_check.hpp).
void WatchGrips(bool on);
bool WriteGrips(const char* pPath);
// Only for the tests (`pose write`, turn 1196): the player's body as drawn from outside and the gun in his hands, as an OBJ file.
void WatchPose(bool on);
bool WritePose(const char* pPath);
void RefitGrips();
void SetTubeRadio(int station, float megahertz);
// The navigation's tube: PortRadar3D::Navigation's picture, kTubeMapSize texels square, the player's place and the target's or null.
constexpr int kTubeMapSize = 64;
// For the log: the displays a car's model has and those drawn since the last reset, a bit each (kTubePictures), and their names.
unsigned int TubesOf(int model);
unsigned int TubesDrawn(bool reset);
bool TubeMapThere(); // the navigation has a picture to show
void TubeNames(unsigned int tubes, char* pOut, size_t size);
bool TubeMapShown(); // such a tube was in the picture a moment ago
void SetTubeMap(const unsigned char* pPixels, unsigned int version, float x, float y, const float* pTarget);
// An authored object (the phone booth): four colours read from the sprite it stands in for — the frame takes the
// phone's gang colour (slot 0) and the handset its ringing colour (slot 3); everything else keeps its material.
void AddObject(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
               float glow = 0.0f);
void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3]);
// The same, with the sprite the model stands in for: its top faces sample that sprite (uv over the car's plan), the
// rest keep the material colours.
void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3],
            const void* pTexture);
void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3],
            const void* pTexture, float damage);
void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3],
            const void* pTexture, float damage, unsigned int damageBits);
// The same, with the car's footprint in cells (car_info.w/h / 64) for the sprite projection the shader runs live.
void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3],
            const void* pTexture, float damage, unsigned int damageBits, float planWidth, float planHeight,
            const float* pDoors = nullptr, bool siren = false, float turret = 0.0f, float lampFront = 0.0f,
            float lampRear = 0.0f, float wreck = 0.0f);
// The car just added leans with the road it stands on: `pitch` (radians, nose up positive) about its own lateral
// axis and `roll` (right flank up positive) about its length. Both zero on level ground.
void AddCarTilt(float pitch, float roll);
// The car just added has a body on springs: its wheels keep the road's own lean and stand `heave` cells below the height
// the car was added at (the body's), while AddCarTilt's lean is the body's.
void SetLastSuspension(float wheelPitch, float wheelRoll, float heave);
// Turn 1015: what stands round the last car added, for its light and its reflections: the skyline in eight directions from
// +x every 45 degrees (the sine of its angle), the share of the sky it sees and how much of it is roofed right above.
void SetLastSurroundings(const float skyline[8], float skyOpen, float roof);
// The cross-fade alpha (0..1) of the instance just added — the most recent AddCar/AddPed/AddSprite call: 1 on an
// ordinary frame, 0..1 for a model or its sprite stand-in during the 2D <-> 3D view change.
void SetLastFade(float fade);
// The gang icon on the roof of the last car added (Instance::mEmblemKey).
void SetLastEmblem(const void* pTexture);
// Whether a car model has a place for an icon on its roof (a `car_emblem` mesh, tools/models/carsmith/emblem.py).
bool HasEmblem(int model);
// Turn 556: gives the instance just added its game-sprite identity (a car's or a body's Sprite*) so UpdateModelFades
// can fade it in on load and leave a fading ghost when the game drops it. Call right after AddCar/AddPed(AddPedLying),
// before any billboard card for the same sprite is added.
void SetLastFadeKey(const void* pKey);
// PLAN-VR stage 1: the instance added last is the body the eye view looks out of (Instance::mEyeHidden).
void SetLastEyeHidden();
// The view from the eyes without a headset: what he walks up to stays solid instead of fading out of the camera's way.
void SetNearSolid(bool on);
// How much of the instance added last is seen (Instance::mEyeFade); its shadow stays.
void SetLastEyeFade(float fade);
// PLAN-VR stage 1: the eye view sits in this instance (a car; Instance::mEyeInside).
void SetEyeInside(int instance);
// PLAN-VR: the first-person body of this frame (SetLastNoHead) takes these hands and this place. After the head's pose is
// known and before anything is drawn. False when there is no such body.
bool SetOwnBody(const OwnBody& body);
// The steering wheel's turn of a car that is in the list already.
void SetSteering(int instance, float angle);
// And the lever of its handbrake.
void SetBrake(int instance, float pulled);
// And its gun.
void SetGun(int instance, float pulled, bool loaded);
// The instance added last is the first-person view's own body (Instance::mNoHead).
void SetLastNoHead();
void SetLastEyeTilt(float pitch);
// The same body hangs on the camera by `hold` (0..1); `off` is where it was put off its own place (Instance::mEyeHold).
void SetLastEyeHold(float hold, const float off[3]);
// Once the frame's camera stands: the body that hangs on it turns to `yaw` and leans by `tilt` (SetLastEyeTilt), as far as it hangs.
// What it holds is moved by `move` and turned about the grip by `turn` in the view's axes (gun_swing.hpp, Pose).
// `moveLeft` and `turnLeft` are for the left hand of one who has a pistol in each; null: as the right one.
void TurnEyeBody(float yaw, float tilt, const float move[3], const float turn[3], const float* moveLeft = nullptr, const float* turnLeft = nullptr);
// The same body looks through the sights of the gun in its hand, 0 not at all .. 1 the eye on the line of sight.
void SetLastSights(float share);
// The height of the picture seen through the sights of weapon_type `weaponType`, in degrees; 0 for what has no sights.
float SightLens(int weaponType);
// What moved by itself since the frame before (cars, people), for the temporal anti-aliasing (shader/taa.glsl): four rows a
// box, the nearest to `eye` first. Called once a frame, after the models were handed over. `pOnLens` gets how near the lens a
// pixel belongs to the first-person hands (0: there are none).
int MovingBoxes(const float eye[3], float (*pRows)[4], int maxBoxes, float* pOnLens);
// The player behind his back: the arms and the gun he aims with point up by this angle, at what the crosshair is on.
void SetLastAimPitch(float pitch);
// The first-person holds' numbers (REG2_3D_FPT=<v0,v1,...>, read every frame under REG2_3D_FPLIVE): see FpTune's
// table in models3d_draw.cpp.
float FpTune(int index);
// Where the first-person body's eyes were in the pose drawn last, from the body's own place (the level's axes);
// false when no such body has been posed since the last call.
bool EyeHeadOffset(float out[3]);
// Turn 556: once a frame, after the frame's instances are gathered: advances the car/body spawn/despawn fades by
// `dt` seconds and appends the fading-out ghosts of the models the game no longer handed in. The duration is
// REG2_3D_MODELFADE seconds (0 turns the fade off). ResetModelFades drops the tracked models (view or level change).
void UpdateModelFades(float dt);
void ResetModelFades();
// Turn 510: marks the instance just added as a shadow caster only (drawn into the depth passes, not the colour or
// mirror passes) — the top-down 3D view's car and body models, whose visible picture is the game's sprite.
void SetLastShadowOnly(bool on);
// Turn 540: lifts the shadow lookups of the last sprite card added by `lift` cells, so the card lying under its own
// shadow-only model is lit as its roof is (no self-shadow). 0 puts the query back on the card.
void SetLastSunLift(float lift);
// Turn 633: the depth plane (world z) the last sprite card added is depth-tested at — the top-down 3D view passes
// the game's own sprite layer (Sprite::ComputeZLayer + 1) so the ramp under a card does not clip it. 0 puts the
// depth test back on the card's own world z.
void SetLastDepthZ(float z);
// The last card lies on the map where the top-down view has it, instead of facing the camera.
void LayLastSprite();
// Turn 633: draws the last sprite card added unlit (no scene shading, no fog): the car's night-light overlay.
void SetLastUnlitCard(bool on);
// The card just added is a mark on the ground (Instance::mMark).
void SetLastMark();
// Turn 540: the top-down 3D view draws the game's 2D picture on the 3D frame: the sprite cards there are drawn over
// the world in the game's own order (no depth test) with the art's own pixels (GL_NEAREST, as the 2D view draws
// them) instead of the upscaled texture and depth-tested billboards of the 3D view.
void SetTopDownSprites(bool on);
void AddSprite(const void* pTexture, float x, float y, float z, float width, float height, float angle,
               bool castsShadow = true);
// The same sprite laid flat on the ground: skid marks, blood pools, footprints, the crane's own art. `castsShadow`
// puts a card that is meant to be seen (a flat picture raised off the floor) into the sun's map as well.
void AddFlatSprite(const void* pTexture, float x, float y, float z, float width, float height, float angle,
                   bool castsShadow = false);
// A quad laid flat like it, given by its corners (x, y on the map, then u, v in the texture, going round), its alpha and
// what SetLastSunLift and SetLastDepthZ take: one after another with the same of all these they are one card.
void AddFlatQuad(const void* pTexture, const float corners[4][4], float z, float alpha, float sunLift, float depthZ);
// Takes the last card with this texture away again.
void DropSprite(const void* pTexture);
// The game has put another palette onto a texture: the top-down cards show the new pixels.
void RefreshSprite(const void* pTexture);
// The vertex buffer (corner, uv) the frame's cards are drawn from.
const std::vector<float>& SpriteVerts();
// Turn 1167: one of the game's frames of smoke for the slots from PortParticles::kPuff on (fire_smoke.cpp, with the style),
// and a number that changes with a slot's picture.
void SetPuff(int puff, const unsigned int* pPixels, int size);
unsigned int EffectVersion(int slot);
// Turn 1167: the corners of the frame's particles (particles3d.hpp), every view's one after another.
const std::vector<PortParticles3D::Vertex>& ParticleVerts();
// A flat sprite decal laid on a horizontal surface at an explicit height, not on the floor: the gang car's logo on
// the roof of its 3D model, instead of the upright billboard the attached sprite used to become.
void AddRoofSprite(const void* pTexture, float x, float y, float z, float width, float height, float angle);
// A flame particle of a continuous stream (the flamethrower's own particles): an additive, unlit billboard drawn
// after the bodies, without a shadow, sized so consecutive puffs overlap into one jet. `flat`: laid in the map plane
// at the height `z` instead, turned by `angle` (an electric arc).
void AddFlame(const void* pTexture, float x, float y, float z, float width, float height, float angle,
              bool flat = false);
// A 3D particle effect quad (the port's own emitters: smoke, fire, sparks, water spray, explosion flashes). `slot`
// picks one of the procedural soft textures the renderer makes itself (0 smoke, 1 fire, 2 spark, 3 water, 4 flash,
// 5 spent casing); the quad faces the camera like a billboard, is tinted by `colour` (rgb + alpha) and drawn after
// the bodies, additive for fire/sparks or alpha-blended for smoke, without writing depth. `flat` lays it on the
// ground instead of standing it up, for something left lying there; `noDepth` draws it over the bodies whatever is
// in front of it (the muzzle flash, which would otherwise sit behind the shooter's own arms).
// The pixels of one of the shared effect textures (MakeEffectPixels, 64x64 RGBA, top row first), for the 2D
// particle path: the top-down picture of a particle is this same texture (PortParticles, turn 619). Built on first
// use, independent of the GL context; nullptr for a slot out of range.
const unsigned int* EffectPixels(int slot, int* pWidth, int* pHeight);

void AddEffect(int slot, float x, float y, float z, float width, float height, float angle, const float colour[4],
               bool additive, bool flat = false, bool noDepth = false, bool glow = false, bool sharp = false, float nearer = 0.0f);
// The last effect is a streak that lies along `axis` (a unit vector in the level), `length` long seen from the side: every
// camera that draws it works out its angle and how short it looks for itself.
void SetLastEffectAxis(const float axis[3], float length);
// The picture of a figure (0..9) of the flying points, as an effect of its own: gives the slot for AddEffect. Without pixels
// only the slot.
int SetEffectDigit(int digit, const unsigned int* pPixels, int width, int height);
// The camera the effects' angles were made for, while other ones (a headset's eyes) draw them; null: the same.
void EffectsMadeFor(const PortPass3D::Camera* pCamera);
// The effect added last is a shot's flash: it is drawn at that body's gun as it is posed in this frame (PedMuzzle).
void SetLastEffectMuzzle(const void* pSource, bool left);
int Count();
// Fingerprint of the dynamic casters (models, sprite cards) whose geometry can reach the sphere (x, y, z, reach):
// two equal values mean nothing inside it moved, appeared or changed pose since the last call. The lamp shadow pass
// uses it to skip a tile whose light and casters are exactly the ones it was drawn from.
unsigned int ShadowCasterHash(float x, float y, float z, float reach);
// Per-frame numbers for the frame log (REG2_3D_FRAMELOG): sprite-texture resamples+uploads and the ms the plan
// texture step took.
int DbgUploads();
double DbgPlanMs();

// Turn 797: what the sprite cache holds (REG2_3D_MEM): entries, the bytes of the kept art and of the strips cut
// from it, and how many GL textures the entries own.
struct SpriteMemory
{
    int mEntries;
    size_t mSource; // the art and its lacquer copy, per sprite
    size_t mStrips; // rim, end and class strips
    int mTextures;  // GL names the entries own (sprite, crisp, rim, end, class, car sheet)
};
void SpriteMemoryStats(SpriteMemory* pOut);

// The cars placed this frame (a model instance with a car's colours), for whatever needs their position and facing:
// the headlights the 3D view casts at night read them from here.
int CarCount();
bool CarAt(int index, float* pX, float* pY, float* pZ, float* pAngle);
// Turn 864: the height of the nearest lit car lamp within `maxDist` cells of (x, y) in the ground plane — the lamp
// the car's model wears (Model::mLampFront / mLampRear, placed with the instance's tilt and facing). False when no
// lit lamp of this frame's cars is that close (the caller then keeps the light's own height). Turn 869: `pOutX` /
// `pOutY` (may be null) get the lens's world position and `pOutAhead` how far the body's nose (or tail) reaches past
// the lens along that lamp's own direction, in cells — a beam light is placed past it so the car does not shadow
// its own headlights.
bool HeadlampNear(float x, float y, float maxDist, float* pOutZ, float* pOutX, float* pOutY, float* pOutAhead);
// The glow round every lit car lamp that looks at the camera, as the game's official renders draw it. `strength` 0..1: how
// much of the night there is.
void AddLampGlows(const PortPass3D::Camera& camera, float strength);

// Builds the program and loads the sprite sheets; false when the addons carry no models.
bool Ensure(const GLFuncs& gl);
bool Ready();

// The sprite stand-in program built (it is built before the models, and independently of them): a failed model
// program can still put the game's own sprites in the 3D view instead of leaving them in the 2D layer.
bool SpritesReady();
// Turn 1028: not even the sprites' program could be built: nothing can stand on the 3D world.
bool Failed();

void Draw(const GLFuncs& gl);

// A level started: the sprite textures are keyed by the game's STexture objects, which the new level's texture cache
// creates again, so the old entries (dangling keys, addresses the new sprites reuse) and their GL textures go.
void ResetLevel();

// Turn 910: queues a sprite the draw has not seen yet for the prepare thread (its paint analysis, strips and livery),
// so the first frame that draws it pays no analysis. Main thread only; a key already in the cache is ignored.
// Turn 912: when the car's sheet layout is known (plan size in cells and the model's top, as the models pass gives
// CarSheetTexture), the worker also resamples the car's sheet at the 2x and 4x tiers, so the frame that meets a new
// car only uploads it. Zero leaves the sheet build to the draw, as before.
void RequestPrepare(const void* pKey, bool carPaint, float planW = 0.0f, float planH = 0.0f, float sheetTop = 0.0f);

// The geometry a captured draw names (PortVkModels::Draw::mMesh): a mesh of the model, or of one of its coarse copies
// (models3d_lod.inl). Null when there is none.
const PortModels3D::Mesh* SourceMesh(int model, int mesh);

// The level's loading screen: what the frames would otherwise work out as they meet it (the coarse copies, the effects'
// pictures) starts on threads once the models are read, and what of it goes to the card goes there at the end.
void PrepareAhead();
void FinishAhead(const GLFuncs& gl);

void Shutdown();
// Drops every GL object without deleting it: its context is gone (PortFrame3D::ContextLost).
void ContextLost();
} // namespace PortModels3DDraw
