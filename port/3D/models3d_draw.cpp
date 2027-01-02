#include <array>
#include <SDL3/SDL.h>
#include "models3d_draw.hpp"
#include "env_switch.hpp"
#include "mesh_order.hpp"
#include "ped_clips.hpp"
#include "joint_limits.hpp"
#include "ped_physics.hpp"

#include "cull3d.hpp"
#include "device_tier.hpp"
#include "world3d.hpp"

#include "reg2_shaders_text.hpp"
#include "scene_shader.hpp"
#include "vk_models.hpp"

#include "car_livery.hpp"
#include "effect_pixels.hpp"
#include "asset_pack.hpp"
#include "models3d.hpp"
#include "pass3d.hpp"
#include "hand_fit.hpp"
#include "grip_check.hpp"
#include "xr_session.hpp"
#include "tex_rgba.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace PortModels3DDraw
{
// What a pedestrian's material is, read from its name once when the model is built (PedPartOf).
struct PedPart
{
    int mSlot = -1;  // PedSlot
    int mHair = -1;  // the hair style, the beard and the face shape the mesh belongs to: -1 for one every body has
    int mBeard = -1;
    int mFace = -1;
    // The garment layer (PedOutfitBits): drawn when the outfit has one of mNeeds and none of mHides.
    unsigned int mNeeds = 0;
    unsigned int mHides = 0;
    bool mCigarette = false;
    bool mHead = false; // the head's own: hair, beard, face, eyes, helmet (left out of a first-person body)
};
static PedPart PedPartOf(const char* pName);

namespace
{
using PortModels3DDraw::Instance;

struct GpuMesh
{
    mutable GLuint mVao; // the vertices, indices and their layout, shared by the model's meshes; 0 until drawn (MeshVao)
    mutable int mFirstIndex = 0; // the mesh's own in those indices
    mutable int mFirstFar = 0;   // and its far list
    int mIndexCount;
    // The far list (PortModels3D::Mesh::mFarIdx): it follows the fine one in the same index buffer. 0 = none.
    int mFarCount;
    int mMaterial;
    // A door panel of a car: which of the car's doors it is (-1 for every other mesh), the hinge the panel swings
    // on (model space, x/z of the hinge and the side it opens to) — read from the mesh's own bounds, so the model
    // file carries no hinge numbers and a door added to a model just works.
    int mDoor;
    float mDoorHinge[2];
    float mDoorSide;
    // 1 for a door that lifts about the roof line (the model's `swing = "up"`): mDoorHinge is then (x, y) — the outer
    // face and the top of the door — instead of (x, z).
    int mLift;
    // A sliding door (material extras `motion = "slide"`): the panel and its glass travel along the body by
    // mSlideCells cells (+ towards the rear) instead of swinging; mSwing is a swing door's own final angle in
    // radians (extras `angle`), 0 = the 1.30 rad default. mRamp: the APC's rear plate folding down about its
    // bottom edge (mDoorHinge is then (y, z)).
    int mSlide;
    float mSlideCells;
    int mRamp;
    float mSwing;
    // A folding door: the distance from the hinge to the fold in the middle of the leaf (extras `fold`), 0 = none.
    float mFold;
    // -1 for a leaf hung on its rear edge (extras `hinge = "rear"`): it turns out the other way about.
    float mTurn;
    // A turret mesh (its material names a turret): turned about mTurretPivot (model-space x/z) by the instance's
    // turret angle. The pivot is the turret base's own centre (the car_paint_turret mesh), shared by the whole
    // assembly so the barrel swings about the dome instead of its own middle.
    int mTurret;
    int mSteering; // the steering wheel: turned by Instance::mSteering
    int mBrake;    // 1 the handbrake's lever: pulled by Instance::mBrake; 2 the lever of the tank's gun, by Instance::mFire
    float mAspect; // a picture tube's glass: its width by its height
    int mDial;     // a live needle: 1 the speed, 2 the car's state (Instance::mSpeed, mHealth)
    float mTurretPivot[2];
    PedPart mPed;
    // Turn 740: what the mesh's material looks like — the specular, the material kind and every flag the draw loop
    // used to re-read off the material name with ~25 strstr calls a mesh, a pass and an instance (0.15 ms of a
    // colour pass at 2 300 draws; the walk runs through every mesh three passes a frame in both renderers). The look
    // is the model's own and never changes, so it is derived once when the GPU mesh is built (ComputeGpuLook below),
    // from the very checks the loop ran inline.
    struct Look
    {
        float mSpec;
        float mShininess;
        float mMatKind;      // 0 none, 1 tyre, 2 lamp, 3 rear lamp, 4 trim/underbody, 5 paint (car detail tile)
        float mMetal;        // 0 dielectric, 1 lacquer (paint), 1.9 chrome / rim
        float mSelfLit;      // pickups: how much of its own colour the surface keeps
        unsigned char mBeacon;      // 0 none, 1 red, 2 blue, 3 other (the lens flashes about the clock)
        unsigned char mGlowKind;    // car lamps: 0 none, 1 roofsign (taxi), 2 rear lamp, 3 other lamp
        unsigned char mLampBroken;  // 0 none, 1 rear lamp, 2 front lamp (which damage bits smash it)
        bool mPedHat;               // ped: a haircut that is a hat (cuts 2 and 7)
        bool mPedSkin;              // ped: bare skin (ped_skin.., the undressed body)
        unsigned char mPedDetail;   // ped: 0 none, 1 lip, 2 iris, 3 sole, 4 beard, 5 stubble, 6 brow, 7 checks, 8 cap, 9 tattoo, 10 hairline
        signed char mCarSlot;       // the car colour slot of the name, -1 when not a car
        signed char mObjSlot;       // the authored object's colour slot, -1
        bool mLampGlass;            // a translucent or "lamp" material: the tight highlight, the broken-lens uniform
        bool mCarGlass;             // a "glass" material: the window tint and the depth-pass glass push
        bool mBumper;               // a "bumper": the bar reads the detail sheet through its own uv
        bool mWheel;                // a tyre or rim: the crushed corner leaves it alone
        bool mPlanPaint;            // the paint panels sample the sprite's plan
        bool mPickup;               // a pickup's own surface (no authored-object grime)
        bool mGrime;                // an authored object: the grime layer
        bool mEnclosed;             // a car's cabin, unseen from afar while its doors are shut
        bool mCabin;                // any part of a car's interior: its colour is the material's own
        unsigned char mTube;        // the glass of a picture tube: which picture (kTubePictures), 0 none
        bool mSet;                  // part of the tubes on a dashboard (tubes.py): there only in the player's own car
        bool mInside;               // the tank's room (carsmith/turret.py): there only while the eye is in it
        bool mRound;                // the foot of the round in the tank's gun: there while it is loaded
        bool mLid;                  // what lies over that room, there only while the eye is not
        bool mEmblem;               // the gang icon's patch on a car's roof (Instance::mEmblemKey)
        bool mRoofsign;             // the taxi's roof sign: the car slot and the glow
    };
    Look mLook;
};

const int kLodLevels = 4;
// One coarse copy of a model (models3d_lod.inl).
struct ModelLod
{
    std::vector<GpuMesh> mMeshes;
    int mMaxIndexCount;
};

struct GpuModel
{
    std::vector<GpuMesh> mMeshes;
    bool mBuilt;
    bool mFailed;
    // Turn 883: the biggest mesh's index count (the body shell of a car, the torso of a body) — the measure the
    // far mesh LOD compares the small material meshes (lamps, badges, trim) against.
    int mMaxIndexCount;
    // Bounding sphere of the whole model, in the level's local axes (y up, matching the vertex shader's base):
    // the color pass culls instances behind or outside the view with it instead of drawing every mesh of every
    // body the game hands over.
    float mCenter[3];
    float mRadius;
    float mHalf[3];  // half the size of the box around it, in the axes of mCenter
    bool mShut;      // its cabin is behind glass (extras `enclosed`), not under the open sky
    float mTubeAt[3] = {0.0f, 0.0f, 0.0f};      // its first picture tube, a little before the glass, in the model's own axes
    float mTubeLight[3] = {0.0f, 0.0f, 0.0f};   // and the light it throws, nought without one
    bool mHasCabin;  // a car with an interior to look into (GpuMesh::Look::mCabin)
    std::vector<ModelLod> mLods; // coarse copies, nearest first; empty until the worker has made them
    bool mLodBody = false;       // a pedestrian: its copies are half as coarse and start at half the distance
};

struct Vertex
{
    float mPos[3];
    float mNrm[3];
    float mUv[2];
    float mJoints[4];   // bone indices, -1 for a rigid vertex
    float mWeights[4];
};

std::vector<Instance> sInstances;
unsigned int sInstanceList; // a new number whenever sInstances starts over (models3d_casters.inl)
// The bodies' joints (Instance::mPose), worked out in the first pass that draws a body and used by the others: the
// picture, the water's mirror, the sun's two shadow maps and every lamp's draw the same pose.
struct Pose
{
    int mBoneCount;
    float mBones[PortVkModels::kMaxBones * 16];
    float mHand[16];
    float mLeftHand[16];
};
std::vector<Pose> sPoses;
// Turn 556: the car and body models the game held last frame, keyed by their game sprite (Instance::mFadeKey), with
// the alpha of the spawn/despawn fade and the frame each was last handed in. UpdateModelFades advances them once a
// frame and appends a ghost for every model that disappeared, so a car or a body dissolves in on load and out when
// the game drops it instead of popping.
struct ModelFadeRecord
{
    Instance mInstance;
    float mAlpha;
    unsigned int mLastSeen;
};
std::map<const void*, ModelFadeRecord> sModelFades;
unsigned int sModelFadeFrame;
// Set by a reset: the models of the next frame are already in the picture and must not dissolve in again.
bool sModelFadesReset;
// 3D particle effects: soft tinted billboards with procedural textures, drawn after the bodies and flames.
struct EffectQuad
{
    int mSlot;
    float mX, mY, mZ;
    float mW, mH;
    float mAngle;
    float mColour[4];
    bool mAdditive;
    bool mFlat;
    bool mNoDepth; // drawn over the bodies: a flash at the shooter's own gun would otherwise hide behind him
    bool mGlow;    // unlit, laid over the picture by its alpha instead of added (PortParticles::Quad::mGlow)
    bool mSharp;   // does not fade out where it nears a surface (PortParticles::Quad::mSharp)
    float mNearer; // PortParticles::Quad::mNearer
    float mAxis[3] = {}; // the way it lies in the level (SetLastEffectAxis); all 0 for one that has only mAngle
    float mFull = 0.0f;  // and its length seen from the side
    const void* mMuzzle; // a shot's flash: the body whose gun it is at (SetLastEffectMuzzle), or null
    bool mMuzzleLeft;
};
std::vector<EffectQuad> sEffects;
// The camera the effects' angles were worked out for, while the headset's eyes draw them (EffectsMadeFor).
bool sFxMade;
float sFxRight[3], sFxUp[3];
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): slots 6 and 7 are EXPLOSION EXTRAS' soot marks and debris shards
// (port/src/blastextras.cpp); slot 8 is the weather's rain streak and slot 9 a raindrop's splash ring
// (port/src/weather.cpp); slot 10 is a lamp's light beam and slot 11 a lamp's glow (turn 605, frame3d.cpp
// EmitLightShafts).
// 12..22 the game's puffs of smoke (SetPuff), then the rain's (effect_pixels.hpp).
// After those the figures of the flying points (SetEffectDigit), which are the game's own art.
const int kEffectSlots = PortParticles::kNumSlots + 10;
// The smooth ones keep 64 texels a side; the ones from 12 up are ragged and take twice that (a phone does not).
const int kEffectSizeMax = 128;
int EffectSize(int slot)
{
    return slot >= PortParticles::kCrown ? kEffectSizeMax : 64;
}
GLuint sEffectTex[kEffectSlots];
std::vector<unsigned int> sEffectPixels[kEffectSlots];
std::once_flag sEffectOnce[kEffectSlots];
// The game's puffs come with the style (SetPuff): their size, and how often they were set.
int sPuffSize;
unsigned int sPuffVersion, sPuffShown;
bool IsPuff(int slot)
{
    return slot >= PortParticles::kPuff && slot < PortParticles::kPuff + PortParticles::kSmallPuffs + PortParticles::kBigPuffs;
}
int sDigitWidth[10], sDigitHeight[10];
bool sDigitNew[10];
// Works the pictures out while the level loads (PrepareAhead); the first shot or splash used to, in 80 ms of its frame.
// Declared after what the thread writes, so a clean exit joins it first.
struct EffectThread
{
    std::atomic<bool> mStop{false};
    std::thread mThread;
    ~EffectThread()
    {
        mStop = true;
        if (mThread.joinable())
        {
            mThread.join();
        }
    }
} sEffectThread;
// The top-down view's car casters (see CarShadow in the header). They live apart from sInstances: the top-down view
// clears sInstances every frame, while these must survive from the sprite layer to the next frame's sun pass.
std::vector<CarShadow> sCarShadowCaptured;
std::vector<CarShadow> sCarShadowCommitted;
std::vector<PedShadow> sPedShadowCaptured;
std::vector<PedShadow> sPedShadowCommitted;
// True while the top-down view's shadow pass draws the captured car models: those are at the top-down camera's
// distance and must not take the 3D view's body fade (it would drop every car from that map).
bool sCarShadowDraw;
// Measured for the per-frame profile (REG2_3D_FRAMELOG): how many times a frame resampled and uploaded a sprite
// texture and how long that took. The resample is a CPU Lanczos over a sprite a few hundred texels wide, so a
// frame that does it a dozen times is a frame the player sees.
int sDbgUploads;
double sDbgPlanMs;
double NowMs()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) * 1e3 + static_cast<double>(ts.tv_nsec) * 1e-6;
}
SpriteLoader sSpriteLoader;
bool sSpritesInstead;
bool sTopDownSprites;
GLint sSpriteSunLift;
GLuint sSpriteProgram;
GLint sSpriteCentre, sSpriteSize, sSpriteAngle, sSpriteSheet, sSpriteShadowPass, sSpriteFlat, sSpriteEmissive;
GLint sSpriteTint, sSpriteSoft;
// Turn 593: soft particles — the scene-depth copy (unit 12), the fade distance in cells (0 = off) and the 3D
// target's size (gl_FragCoord is in target pixels).
GLint sSpriteSceneDepth, sSpriteSoftFx, sSpriteScreenSize;
// Turn 559: the top-down 3D view's cards took the classic 2D sprite colours (Shade's plain form, uSpritePlain).
// Turn 570: off by default — the cards go through the full scene Shade (sun, shadows, GI/AO, fog) like the world
// and the 3D models; REG2_3D_SPRITEPLAIN=1 restores the flat 2D lighting for an A/B.
GLint sSpritePlain;
// Turn 633: the top-down card's depth plane (the game's sprite layer, 0 = the card's own z) and the unlit flag of
// the car's night-light overlay.
GLint sSpriteDepthZ, sSpriteUnlit;
PortPass3D::LightUniforms sSpriteLight;
GLuint sSpriteVao, sSpriteVbo;
// Turn 1167: the particles (particles3d.hpp): their program, picture and corners.
GLuint sParticleProgram, sParticleVao, sParticleVbo, sParticleTex;
GLint sParticleSheet = -1, sParticleDepth = -1, sParticleSoftFx = -1, sParticleScreen = -1;
PortPass3D::LightUniforms sParticleLight;
std::vector<PortParticles3D::Vertex> sParticleVerts;
GLuint sSoftDepthNow; // the scene's depth DrawEffects copied for this view
// The unit quad every single sprite is drawn with, then AddFlatQuad's of this frame.
// The sprite pages are stored top row first and uploaded as they are, so row 0 is v=0: the top of the quad
// (aCorner.y=+0.5) has to carry v=0 or the art is drawn upside down (the old v=0 at the bottom row turned a
// top-down sprite into a vertically mirrored billboard).
const size_t kUnitQuadFloats = 24;
std::vector<float> sSpriteVerts = {-0.5f, -0.5f, 0.0f, 1.0f, 0.5f, -0.5f, 1.0f, 1.0f, 0.5f, 0.5f, 1.0f, 0.0f,
                                   -0.5f, -0.5f, 0.0f, 1.0f, 0.5f, 0.5f, 1.0f, 0.0f, -0.5f, 0.5f, 0.0f, 0.0f};
struct SpriteTex
{
    const void* mKey;
    GLuint mId;
    // Turn 540: the art's own pixels, GL_NEAREST, no mip chain — the classic 2D frame's exact texels. The top-down
    // 3D view is the game's top-down picture, so its cards sample this instead of the Lanczos upscaled mId.
    GLuint mCrispId;
    bool mCrispStale = false; // RefreshSprite
    // The opaque rectangle of the sprite inside its own canvas, in (u0, v0, du, dv) with v measured from the top
    // row, inset a little (the outer ring of a car sprite is its dark outline). Computed once from the pixels the
    // game handed over, so the sprite mapping needs nothing from the model file.
    float mRect[4];
    // One texel of the sprite texture, in uv: the sprite is uploaded at the game's own resolution, so this is the
    // size of one of the art's pixels.
    float mTexel[2];
    // The rim of the sprite (the band of pixels just inside the silhouette, see BuildRimStrip): a strip of
    // mRimColumns per side, canvas-high, sampled by the flanks of the model instead of the plan. The width is the
    // band the sprite was measured to have, not a constant.
    GLuint mRimId;
    int mRimColumns;
    // The rim along the length: the bands just inside the rear and front silhouette (the bumpers), mEndRear rows
    // first and mEndFront rows after them.
    GLuint mEndId;
    int mEndRear;
    int mEndFront;
    // Per-pixel class map of the same canvas: R = glass weight, G = paint weight, B = dominant material (turn 384),
    // A = opaque. Built by AnalyzeCarSpritePaint and sampled by PlanUv on the top faces so the screens follow the
    // sprite's own pixels and the lacquer blends by the pixel's own paint weight.
    GLuint mClassId;
    std::vector<unsigned int> mClassSource;
    // The sprite's original pixels and the strips cut from them, kept so the textures can be resampled out of the
    // art itself when the car's size on screen changes (CarTextureScale): nothing is upscaled twice.
    int mScale;
    int mSourceW, mSourceH;
    std::vector<unsigned int> mSource;
    // The lacquer copy AnalyzeCarSpritePaint writes (flat paint, smoothed shade, sheen): only the 3D car models and
    // their sheet read it. mSource stays the game's own pixels, which the top-down cards' crisp texture
    // (SpriteTextureCrisp) uploads — the 2D picture is never the lacquer.
    std::vector<unsigned int> mPaintSource;
    std::vector<unsigned int> mRimSource;
    int mRimW;
    std::vector<unsigned int> mEndSource;
    int mEndH;
    // The paint layer recovered by the pixel analyzer: the paint base sampled from the sprite itself, and whether
    // the source pixels were already normalised (flat paint + high-pass detail) for this car.
    bool mPaintDone;
    bool mNeedsUpload;
    float mPaintColour[3];
    // The roof's flat colour (AnalyzeCarSpritePaint): a small patch of the sprite's own roof band, sampled once per
    // sprite. All zeros when the band was not found (the sheet's roof region then wears the lacquer).
    float mRoofColour[3];
    // The part colours the material model sampled (turn 384), indexed by the car colour slots: 0 paint, 1 trim/dark,
    // 2 chrome, 3 tail lamp, 4 tyre rubber, 5 rim, 6 headlamp lens, 7 bumper, 8 glass. `mPartHas[s]` is false where
    // the sprite had no pixel of that material (the caller samples that slot the old way).
    float mPartColour[9][3];
    bool mPartHas[9];
    // The car sheet (BuildCarSheet): the sprite's picture, its rim band and its end band composed into the atlas
    // the car models' uv address (tools/models/blender/build_car.py: PLAN_UV_REGIONS). One texture for the whole
    // body; the shader samples it at vUv like any textured model.
    GLuint mSheetId;
    int mSheetScale;
    bool mSheetStale;
    float mSheetPlanW, mSheetPlanH, mSheetTop;
    // The runtime livery scan (car_livery.hpp): the sprite's flat paint segments and per-pixel paint/detail map,
    // built once beside the paint analysis. Empty (mCount 0) when no segment could be recovered.
    PortCarLivery::Analysis mLivery;
};
std::vector<SpriteTex> sSpriteTextures;
// Turn 788: key -> index into sSpriteTextures. Every lookup used to scan the vector linearly (five lookups a model
// draw, over a cache that grows with every sprite the session meets); FindSpriteEntry/FindSpriteTexture/... now
// hash, as vk_models' texture table does since turn 689.
std::unordered_map<const void*, int> sSpriteIndex;
std::vector<std::pair<const void*, const void*>> sSpriteUploaded;

static int FindSpriteIndex(const void* pKey)
{
    const std::unordered_map<const void*, int>::const_iterator it = sSpriteIndex.find(pKey);
    return it == sSpriteIndex.end() ? -1 : it->second;
}
// The GL function table of the live context, for freeing the per-level sprite textures in ResetLevel.
const GLFuncs* sGl;
std::vector<GpuModel> sModels;
PortMipTexture::Texture sSheets[3];
// The models' own detail textures (tools/detail_textures.py): the glyph art of a car's bumper bar, which no sprite
// ever drew. Kept apart from the sprite sheets: they are ours, not the game's, and the uv comes from the model file.
PortMipTexture::Texture sDetailTex;
// The pedestrians' own detail tiles (tools/atlas/detail_textures.py -> assets/atlases/ped_skin.rgba, ped_cloth.rgba,
// ped_hair.rgba, ped_leather.rgba): pores, weave, strands and grain as real textures the renderer binds per material
// slot (PedDetailSlot), sampled through the uv the ped model carries (build_ped.py). The shader only multiplies the
// palette colour by the texel; the patterns are no longer computed in the shader (turn 426).
PortMipTexture::Texture sPedDetail[6];
enum PedDetailTile
{
    kPedDetailSkin = 0,
    kPedDetailCloth = 1,
    kPedDetailHair = 2,
    kPedDetailLeather = 3,
    kPedDetailDenim = 4,
    kPedDetailKnit = 5,
};
// The cars' own tiling detail tiles (tools/atlas/detail_textures.py -> assets/atlases/car_paint.rgba,
// car_tyre.rgba, car_trim.rgba): metallic flake under the lacquer, the tyre tread and the plastic grain of the
// trim. Bound like the ped tiles, to unit 11 (uDetail), per draw range; uCloth then carries the swing (the tile is
// a grey delta around 0.5, so a texel of 0.5 leaves the colour alone).
PortMipTexture::Texture sCarDetail[3];
// The hand weapons' material tiles (tools/atlas/weapon_textures.py -> assets/atlases/wpn_<material>.rgba): phosphated
// steel, brushed steel, moulded plastic, rubber, checkering, enamel, hose, coil, glass, cloth, cast iron, walnut and
// brass. One per material name of a weapon model, bound to unit 11 like the cars' tiles and laid on the gun in its own
// model space (uMatKind 6, the trim's planar projection); the texel is the colour's deviation from the tile's mean,
// times two (uCloth 2).
const char* const kWeaponDetailNames[13] = {"wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_grip_check",
                                            "wpn_tank", "wpn_hose", "wpn_coil", "wpn_bottle", "wpn_rag",
                                            "wpn_grenade", "wpn_wood", "wpn_brass"};
PortMipTexture::Texture sWeaponDetail[13];
enum CarDetailTile
{
    kCarDetailPaint = 0,
    kCarDetailTyre = 1,
    kCarDetailTrim = 2,
};
bool sReady;
bool sFailed;

PortShader::Program sProgram;
PortPass3D::LightUniforms sLight;
GLint uOffset, uScale, uAngle, uColour, uHasTexture, uSpecStrength, uShininess, uShadowPass, uProne;
// The car's lean on a slope (pitch, roll in radians): set by AddCarTilt, zero for everything else.
GLint uTilt;
GLint uSkylineA, uSkylineB, uSkyOpen;
GLint uDamage, uLampBroken, uGlass, uDent, uSelfLit, uFade, uMetal, uGlow, uGlowColour, uDoorAngle, uDoorHinge, uDoorLift;
// A sliding door's travel along the body (cells, + towards the rear); zero for every other mesh.
GLint uDoorSlide;
GLint uSeed;
// Car material micro-detail kind (0 none, 1 tyre, 2 headlamp lens, 3 tail lens, 4 plastic trim): procedural patterns
// in models.frag.glsl (no extra textures or uv: the car parts carry none).
GLint uMatKind;
// uWreck: a burnt-out wreck sagging on its springs. uCrack: the windscreen the game's own damage bit has smashed.
GLint uWreck, uCrack;
GLint uShadowPush;
GLint uTurretAngle, uTurretPivot;
float sClock;
GLint uPlanTex;
GLint uPlanRect, uPlanSize, uPlanPaint, uPlanTexel, uPaint, uGrime, uCloth;
GLint uRimTex, uEndTex, uRimOn, uRimBand;
GLint uClassTex;
GLint uBumper, uDetail;
GLint uBones, uSkinned;
// V2: the model program's bone array, one location per element. The Vulkan capture reads each matrix with its
// own location: glGetUniformfv on the array's location returns only part of the array on the GLES path here.
GLint uBoneLocs[PortVkModels::kMaxBones];  // the first row of each joint
// A weapon in a body's hand: the weapon model's own vertices are laid onto the hand's joint matrix instead of
// being skinned (the weapon has no rig of its own) — `uAttachMatrix` is the hand's skinning matrix.
GLint uAttach, uAttachMatrix;
GLint uReflectionClipOn, uReflectionClipZ;
GLint sSpriteReflectionClipOn, sSpriteReflectionClipZ;

// The model program's uniforms as they were last set, by location. A mesh sets some 75 of them, nearly all to what the
// mesh before it had, so a value the program already holds is not sent again; and the Vulkan model capture copies them
// from here (turn 333: reading them back with glGetUniformfv cost 27-33 ms a frame in the AMD WGL driver). A location
// the program does not have (loc < 0) is not kept and reads back as zero, as a uniform nobody set.
struct UniformValue
{
    float mValues[16] = {};
    unsigned int mDraw = 0; // the Draw() that set it: another one may find the program changed behind its back
};
std::vector<UniformValue> sUniformValues;
// Turn 1151: a depth pass writes no colour: what only the lit picture reads is neither kept nor sent there (the numbers in
// sColourOnly), nor are the textures past unit 0 bound. A night frame has up to sixteen of those passes.
bool sDepthState;
std::vector<unsigned char> sColourOnly;
// The first number in sUniformValues that is no location of the GL program: see KeepForVulkan.
GLint sFirstKeptOnly = 0x7fffffff;
unsigned int sUniformDraw = 1;
// Turn 773: what a model frame costs the CPU in driver calls — the uniforms the cache let through, the draws, and
// the instances walked. Printed every 60 frames under REG2_3D_STATS: a phone's model pass was 8.7 ms a frame and
// these numbers say whether it is the uniforms, the draws or the walk.
unsigned int sStatUniforms;
unsigned int sStatDraws;
unsigned int sStatTriangles;  // of the body and car meshes, every pass of the frame
unsigned int sStatInstances;
const bool sStatsOn = getenv("REG2_3D_STATS") != nullptr;
struct StatModel
{
    unsigned int mSeen = 0, mShadow = 0;
    float mNear = 1e9f;
};
std::map<int, StatModel> sStatModels; // REG2_3D_STATS: triangles by the model since the last line of the log
unsigned int sStatLodSkipped;
// Turn 884: the car-sheet rebuilds of the frame: how long they took and how many there were (a rebuild is a Lanczos
// resample on the CPU, a texel upload and a mipmap pass — 1-7 ms at 2x/4x, tens of ms at 8x/16x). The budget keeps
// a frame's rebuilds under REG2_3D_SHEETBUDGET ms; the rest wait for the next frame.
double sStatSheetMs;
unsigned int sStatSheets;

double SheetBudgetMs()
{
    static const double sBudget = [] {
        const char* pSwitch = getenv("REG2_3D_SHEETBUDGET");
        if (pSwitch && *pSwitch)
        {
            return atof(pSwitch);
        }
        return 3.0;
    }();
    return sBudget;
}
// Turn 717: bumped whenever the model program's bone array takes a new value. The Vulkan capture keeps one copy of
// a body's bone matrices per change instead of one per mesh: a pedestrian's dozen meshes are all drawn with one
// pose, and each of them used to copy the 3 KB out of the tracked uniforms and again into the bone list.
unsigned int sBoneSerial;
float sBoneState[PortVkModels::kMaxBones * 16];

// Whether the program has to be told: false for the value it was given earlier in this Draw(). The size is a constant
// so that the compiler compares in place: a frame comes here some hundred thousand times.
template <int Count>
bool KeepUniform(GLint loc, const float* pValues)
{
    if (loc < 0 || (sDepthState && static_cast<size_t>(loc) < sColourOnly.size() && sColourOnly[static_cast<size_t>(loc)]))
    {
        return false;
    }
    if (static_cast<size_t>(loc) >= sUniformValues.size())
    {
        sUniformValues.resize(static_cast<size_t>(loc) + 1);
    }
    UniformValue& kept = sUniformValues[static_cast<size_t>(loc)];
    if (kept.mDraw == sUniformDraw && memcmp(kept.mValues, pValues, sizeof(float) * Count) == 0)
    {
        return false;
    }
    memcpy(kept.mValues, pValues, sizeof(float) * Count);
    kept.mDraw = sUniformDraw;
    return loc < sFirstKeptOnly;
}

void MarkColourOnly()
{
    const GLint all[] = {uColour, uGlow, uGlowColour, uPlanPaint, uDamage, uGlass, uGrime, uMatKind, uCloth, uLampBroken,
                         uSpecStrength, uShininess, uSelfLit, uBumper, uMetal, uSkylineA, uSkylineB, uSkyOpen, uSeed,
                         uPlanTex, uRimOn, uRimBand, uPlanRect, uPlanTexel, uPaint};
    sColourOnly.clear();
    for (const GLint loc : all)
    {
        if (loc >= 0)
        {
            sColourOnly.resize(std::max(sColourOnly.size(), static_cast<size_t>(loc) + 1));
            sColourOnly[static_cast<size_t>(loc)] = 1;
        }
    }
}

#if defined(REG2_VK3D)
// The Vulkan capture (CaptureModelDraw) copies a draw's uniforms by their GL locations, and a uniform the GL program does
// not use has none. The low profile's program (REG2_LOW: the LOW and MEDIUM tiers) drops a car's seed, its surroundings,
// its measures and the material kinds, while Vulkan has the one full shader for every tier: it read zeros, and the
// cars had no dirt and were a tenth brighter than on the HIGH tier. Such a uniform gets a number past
// the program's own: its value is kept for the capture and never sent to GL.
void KeepForVulkan()
{
    GLint* pAll[] = {&uOffset, &uScale, &uAngle, &uProne, &uTilt, &uSkylineA, &uSkylineB, &uSkyOpen, &uSelfLit, &uFade,
                     &uMetal, &uGlow, &uGlowColour, &uDoorAngle, &uDoorHinge, &uDoorLift, &uDoorSlide, &uTurretAngle,
                     &uTurretPivot, &uPlanTex, &uPlanRect, &uPlanSize, &uPlanPaint, &uPaint, &uGrime, &uCloth, &uPlanTexel,
                     &uRimOn, &uRimBand, &uBumper, &uColour, &uHasTexture, &uSpecStrength, &uShininess, &uDamage, &uSeed,
                     &uMatKind, &uWreck, &uCrack, &uGlass, &uDent, &uLampBroken, &uShadowPass, &uShadowPush, &uSkinned,
                     &uAttach, &uAttachMatrix};
    GLint last = uReflectionClipOn > uReflectionClipZ ? uReflectionClipOn : uReflectionClipZ;
    for (GLint* pLoc : pAll)
    {
        last = *pLoc > last ? *pLoc : last;
    }
    for (int i = 0; i < PortVkModels::kMaxBones; i++)
    {
        last = uBoneLocs[i] > last ? uBoneLocs[i] : last;
    }
    sFirstKeptOnly = last + 1;
    for (GLint* pLoc : pAll)
    {
        if (*pLoc < 0)
        {
            *pLoc = ++last;
        }
    }
}
#endif

// Turn 531: in Vulkan-only mode the model and sprite draw loops issue no GL draw at all (every glDraw is guarded by
// VulkanOnly) — they only walk this frame's instances so the Vulkan capture has the draws. The per-draw GL uniform
// and vertex-attribute calls of that walk were pure CPU cost (~30 uniforms and ~12 attribute calls a draw, three
// passes a frame), so they are skipped while the flag is on and the wrappers still record the values the capture
// copies (KeepUniform). The texture binds stay: the same loop uploads a sprite's upscaled texture when its tier
// changes (UploadSpriteTextures), and an upload without the bind writes into whatever texture was bound before —
// measured: the shacks and cars came out with the wrong texture when the binds were skipped too.
bool sModelSkipGl;

// Turn 1215: the draws of a shadow map's bodies, held back until something has to change before the next one. Meshes that
// differ only in what the map does not read then go in one call: a night frame had some 2400 of them.
struct MeshDraws
{
    GLuint mBound = 0; // the vertex array the meshes' loop has bound; 0 = not known
    bool mSingle = false;     // REG2_3D_NOMERGE=1, as for the map (world3d.cpp): every mesh by itself, for a comparison
    bool mUnit0Known = false; // sModelTexBinding[0] is what the driver has
    std::vector<GLsizei> mCount;
    std::vector<const void*> mFirst;
};
MeshDraws sMeshDraws;

void FlushMeshDraws(const GLFuncs& gl)
{
    MeshDraws& held = sMeshDraws;
    const size_t ranges = held.mCount.size();
    if (ranges == 0)
    {
        return;
    }
    if (ranges > 1 && gl.glMultiDrawElements)
    {
        gl.glMultiDrawElements(GL_TRIANGLES, held.mCount.data(), GL_UNSIGNED_INT, held.mFirst.data(), static_cast<GLsizei>(ranges));
    }
    else
    {
        for (size_t i = 0; i < ranges; i++)
        {
            gl.glDrawElements(GL_TRIANGLES, held.mCount[i], GL_UNSIGNED_INT, held.mFirst[i]);
        }
    }
    held.mCount.clear();
    held.mFirst.clear();
}

// Binds the array and draws, or holds the draw back in a shadow pass.
void DrawMesh(const GLFuncs& gl, GLuint vao, int firstIndex, int count)
{
    MeshDraws& held = sMeshDraws;
    if (held.mBound != vao)
    {
        FlushMeshDraws(gl);
        gl.glBindVertexArray(vao);
        held.mBound = vao;
    }
    const size_t first = static_cast<size_t>(firstIndex) * sizeof(uint32_t);
    if (!held.mCount.empty() &&
        reinterpret_cast<size_t>(held.mFirst.back()) + static_cast<size_t>(held.mCount.back()) * sizeof(uint32_t) == first)
    {
        held.mCount.back() += count;
    }
    else
    {
        held.mCount.push_back(count);
        held.mFirst.push_back(reinterpret_cast<const void*>(first));
    }
    if (!sDepthState || held.mSingle)
    {
        FlushMeshDraws(gl);
    }
}

void ModelUniform1f(const GLFuncs& gl, GLint loc, float a)
{
    if (KeepUniform<1>(loc, &a) && !sModelSkipGl)
    {
        sStatUniforms++;
        FlushMeshDraws(gl);
        gl.glUniform1f(loc, a);
    }
}

void ModelUniform2f(const GLFuncs& gl, GLint loc, float a, float b)
{
    const float values[2] = {a, b};
    if (KeepUniform<2>(loc, values) && !sModelSkipGl)
    {
        sStatUniforms++;
        FlushMeshDraws(gl);
        gl.glUniform2f(loc, a, b);
    }
}

void ModelUniform3f(const GLFuncs& gl, GLint loc, float a, float b, float c)
{
    const float values[3] = {a, b, c};
    if (KeepUniform<3>(loc, values) && !sModelSkipGl)
    {
        sStatUniforms++;
        FlushMeshDraws(gl);
        gl.glUniform3f(loc, a, b, c);
    }
}

void ModelUniform4f(const GLFuncs& gl, GLint loc, float a, float b, float c, float d)
{
    const float values[4] = {a, b, c, d};
    if (KeepUniform<4>(loc, values) && !sModelSkipGl)
    {
        sStatUniforms++;
        FlushMeshDraws(gl);
        gl.glUniform4f(loc, a, b, c, d);
    }
}

// The only two matrix uploads are the bone array (one location per element: uBoneLocs) and the weapon's attach
// matrix; the bones past `count` keep the values of an earlier draw, exactly as the GL program's state does.
void ModelUniformMatrix4fv(const GLFuncs& gl, GLint loc, GLsizei count, GLboolean transpose, const float* pValues)
{
    bool changed = false;
    for (GLsizei i = 0; i < count; i++)
    {
        changed |= KeepUniform<16>(loc == uBones ? uBoneLocs[i] : loc, pValues + i * 16);
    }
    if (changed && !sModelSkipGl)
    {
        FlushMeshDraws(gl);
        if (loc == uBones)
        {
            float rows[PortVkModels::kMaxBones * 12];
            PortVkModels::BoneRows(pValues, count, rows);
            gl.glUniform4fv(loc, count * 3, rows);
        }
        else
        {
            gl.glUniformMatrix4fv(loc, count, transpose, pValues);
        }
    }
#if defined(REG2_VK3D)
    if (loc == uBones && PortVkModels::Capturing())
    {
        // Turn 717: the serial follows the values themselves (not the per-Draw() bookkeeping KeepUniform does): the
        // same pose drawn again in another pass is the same bones. Only while the Vulkan capture is armed — a GL
        // frame has nobody to tell.
        const int n = static_cast<int>(count);
        bool moved = false;
        for (int i = 0; i < n; i++)
        {
            if (memcmp(&sBoneState[i * 16], pValues + i * 16, sizeof(float) * 16) != 0)
            {
                memcpy(&sBoneState[i * 16], pValues + i * 16, sizeof(float) * 16);
                moved = true;
            }
        }
        if (moved)
        {
            sBoneSerial++;
        }
    }
#endif
}

// Turn 335: the other half of the capture's driver round trips — the active unit and the five texture bindings the
// capture read with glGetIntegerv after switching units (6 queries + 6 switches a draw, ~2 ms a frame). This file's
// own texture binds are routed through these two, so the capture copies the tracked state instead.
namespace
{
GLint sModelActiveUnit = 0;
unsigned int sModelTexBinding[16] = {};
// Turn 1151: what the driver really has, so that the same detail tile is not bound again for every mesh. The unit is switched
// when something is bound on it, and is 0 whenever sModelActiveUnit is: code that binds for itself finds it so.
GLint sGlUnit = -1;
GLuint sGlBound[16];

void ForgetGlTextures()
{
    sGlUnit = -1;
    std::fill(std::begin(sGlBound), std::end(sGlBound), static_cast<GLuint>(~0u));
}

void SwitchGlUnit(const GLFuncs& gl, GLint unit)
{
    if (sGlUnit != unit)
    {
        gl.glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
        sGlUnit = unit;
    }
}
} // namespace

void ModelActiveTexture(const GLFuncs& gl, GLint unit)
{
    // Turn 727: in Vulkan-only mode the model/sprite walk is a capture walk (sModelSkipGl): the unit is tracked for
    // the capture but the GL call itself feeds nothing the Vulkan shot reads.
    if (!sModelSkipGl && unit == 0)
    {
        SwitchGlUnit(gl, 0);
    }
    sModelActiveUnit = unit;
}

void ModelBindTexture(const GLFuncs& gl, GLuint texture)
{
    const GLint unit = sModelActiveUnit;
    if (!sModelSkipGl && unit == 0)
    {
        if (!sDepthState || !sMeshDraws.mUnit0Known || sModelTexBinding[0] != texture)
        {
            FlushMeshDraws(gl);
            SwitchGlUnit(gl, 0);
            gl.glBindTexture(GL_TEXTURE_2D, texture);
        }
        sMeshDraws.mUnit0Known = sDepthState;
    }
    else if (!sModelSkipGl && !sDepthState && (unit >= 16 || sGlBound[unit] != texture))
    {
        SwitchGlUnit(gl, unit);
        gl.glBindTexture(GL_TEXTURE_2D, texture);
        if (unit < 16)
        {
            sGlBound[unit] = texture;
        }
    }
    if (unit >= 0 && unit < 16)
    {
        sModelTexBinding[unit] = texture;
    }
}

// Turn 791: the texture uploads (UploadSpriteTextures, SpriteTextureCrisp, UploadCarSheet, EnsureEffectTextures) are
// reached from the Vulkan-only capture walk too, where sModelSkipGl has already turned ModelBindTexture into a
// bookkeeping call and the GL draws of the walk are skipped. The upload's storage calls that follow the bind
// (glTexImage2D, glTexParameteri, glGenerateMipmap) still act on the texture bound to the active unit, so without a
// bind reaching the driver they re-specified whatever the frame had left bound — the frame target Present bound last
// (mFboTex). The target's storage became a 72x72 sprite (mFboTex read back at 72x72 in a 2560x1440 frame) and the
// composite of the Vulkan picture covered a 72x72 quad stretched over the whole screen: switching RENDERER to VULKAN
// in the pause menu magnified and distorted the whole picture, and the 2D readbacks came out black outside that
// corner. This bind always reaches the driver; the capture's tracked binding is recorded as ModelBindTexture
// records it, so the Vulkan walk sees the same state as before.
void UploadBindTexture(const GLFuncs& gl, GLuint texture)
{
    // An upload may reuse the number of a texture that was deleted while it was bound somewhere.
    FlushMeshDraws(gl);
    ForgetGlTextures();
    SwitchGlUnit(gl, sModelActiveUnit);
    gl.glBindTexture(GL_TEXTURE_2D, texture);
    if (sModelActiveUnit >= 0 && sModelActiveUnit < 16)
    {
        sModelTexBinding[sModelActiveUnit] = texture;
    }
}

// How far a glass pane is pushed into the body in the depth passes (cells): well over the 2 mm a pane is laid
// off the surface, small against a cabin.
const float glassPush = -0.020f;
const char* const kAttributes[5] = {"aPos", "aNrm", "aUv", "aJoints", "aWeights"};

const char* kVS = PortShaderText::kModelsVert;

const char* kFS = PortShaderText::kModelsFrag;

std::string WithIncludes(const char* body)
{
    std::string out(body);
    const size_t camera = out.find("CAMERA_GLSL");
    if (camera != std::string::npos)
    {
        out.replace(camera, strlen("CAMERA_GLSL"), PortPass3D::CameraGlsl());
    }
    const size_t light = out.find("LIGHT_GLSL");
    if (light != std::string::npos)
    {
        out.replace(light, strlen("LIGHT_GLSL"), PortShader::kLightGlsl);
    }
    const size_t lighting = out.find("LIGHTING_GLSL");
    if (lighting != std::string::npos)
    {
        out.replace(lighting, strlen("LIGHTING_GLSL"), PortPass3D::LightingGlsl());
    }
    // The lighting block's SCENE_CORE marker: the shared surface lighting both views run.
    out = PortScene::WithCore(out, true);
    return out;
}

// The sheet a model samples: cars and peds have one each; anything else is drawn with its material colour.
int SheetOf(int model)
{
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    if (!pModel)
    {
        return -1;
    }
    if (pModel->mKind == 0)
    {
        return 0;
    }
    if (pModel->mKind == 1)
    {
        return 1;
    }
    // Trees and shrubs: the leaf-cluster atlas the foliage cards cut their leaves out of. Faces with a negative u
    // (the trunk, the crown's inner mass) keep the material colour, as before.
    if (pModel->mKind == 4 || pModel->mKind == 5)
    {
        return 2;
    }
    return -1;
}

// Defined with the material helpers below (it needs CarSlot, ObjSlot, PedSlot and the pickup lookups).
static GpuMesh::Look ComputeGpuLook(int kind, const PortModels3D::Material* pMaterial);

#include "models3d_lod.inl"

// The shape of a tube's glass off its own uv: how long the picture's width is on it, by its height.
static float TubeAspect(const PortModels3D::Mesh& mesh)
{
    float best = 0.0f, aspect = 1.0f;
    for (size_t t = 0; t + 2 < mesh.mIdx.size(); t += 3)
    {
        const size_t a = mesh.mIdx[t], b = mesh.mIdx[t + 1], c = mesh.mIdx[t + 2];
        if (mesh.mUv.size() < 2 * (std::max(a, std::max(b, c)) + 1))
        {
            return 1.0f;
        }
        const float u1 = mesh.mUv[b * 2] - mesh.mUv[a * 2], v1 = mesh.mUv[b * 2 + 1] - mesh.mUv[a * 2 + 1];
        const float u2 = mesh.mUv[c * 2] - mesh.mUv[a * 2], v2 = mesh.mUv[c * 2 + 1] - mesh.mUv[a * 2 + 1];
        const float area = u1 * v2 - u2 * v1;
        if (fabsf(area) <= best)
        {
            continue;
        }
        best = fabsf(area);
        float wide = 0.0f, high = 0.0f;
        for (size_t k = 0; k < 3; k++)
        {
            const float p1 = mesh.mPos[b * 3 + k] - mesh.mPos[a * 3 + k], p2 = mesh.mPos[c * 3 + k] - mesh.mPos[a * 3 + k];
            const float du = (p1 * v2 - p2 * v1) / area, dv = (p2 * u1 - p1 * u2) / area;
            wide += du * du;
            high += dv * dv;
        }
        aspect = high > 0.0f ? sqrtf(wide / high) : 1.0f;
    }
    return aspect < 0.3f ? 0.3f : (aspect > 4.0f ? 4.0f : aspect);
}

void BuildModel(const GLFuncs& gl, int model)
{
    if (model < 0 || static_cast<size_t>(model) >= sModels.size())
    {
        return;
    }
    GpuModel& gpu = sModels[static_cast<size_t>(model)];
    StartLods();
    if (gpu.mBuilt || gpu.mFailed)
    {
        TakeLods(gpu, model);
        return;
    }
    gpu.mHasCabin = false;
    gpu.mShut = false;
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    if (!pModel)
    {
        gpu.mFailed = true;
        return;
    }
    float boundMin[3] = {1e9f, 1e9f, 1e9f};
    float boundMax[3] = {-1e9f, -1e9f, -1e9f};
    bool haveBounds = false;
    for (size_t m = 0; m < pModel->mMeshes.size(); m++)
    {
        const PortModels3D::Mesh& mesh = pModel->mMeshes[m];
        if (mesh.mPos.empty() || mesh.mIdx.empty())
        {
            continue;
        }
        for (int a = 0; a < 3; a++)
        {
            if (mesh.mMin[a] < boundMin[a])
            {
                boundMin[a] = mesh.mMin[a];
            }
            if (mesh.mMax[a] > boundMax[a])
            {
                boundMax[a] = mesh.mMax[a];
            }
        }
        haveBounds = true;
        GpuMesh range;
        range.mMaterial = mesh.mMaterial;
        range.mIndexCount = static_cast<int>(mesh.mIdx.size());
        range.mFarCount = static_cast<int>(mesh.mFarIdx.size());
        // A door panel: named car_paint_door_<n> by the builder, hinged at its own front edge on the side of the car
        // it sits on. Its bounds are the panel's, so the hinge is read off the mesh instead of being carried as a
        // number in the file.
        range.mDoor = -1;
        range.mDoorHinge[0] = 0.0f;
        range.mDoorHinge[1] = 0.0f;
        range.mDoorSide = 1.0f;
        range.mLift = 0;
        range.mSlide = 0;
        range.mSlideCells = 0.0f;
        range.mRamp = 0;
        range.mSwing = 0.0f;
        range.mFold = 0.0f;
        range.mTurn = 1.0f;
        range.mTurret = 0;
        range.mTurretPivot[0] = 0.0f;
        range.mTurretPivot[1] = 0.0f;
        range.mSteering = 0;
        range.mBrake = 0;
        range.mDial = 0;
        range.mAspect = 1.0f;
        if (pModel->mKind == 1 && mesh.mMaterial >= 0 &&
            static_cast<size_t>(mesh.mMaterial) < pModel->mMaterials.size())
        {
            range.mPed = PedPartOf(pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName);
        }
        if (pModel->mKind == 0 && mesh.mMaterial >= 0 &&
            static_cast<size_t>(mesh.mMaterial) < pModel->mMaterials.size())
        {
            const PortModels3D::Material& material = pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)];
            const char* pName = material.mName;
            if (pName && strstr(pName, "turret") != nullptr)
            {
                // A turret mesh: its own bounds centre is the fallback pivot; the base mesh (car_paint_turret) overrides
                // it for the whole assembly below.
                range.mTurret = 1;
                range.mTurretPivot[0] = (mesh.mMin[0] + mesh.mMax[0]) * 0.5f;
                range.mTurretPivot[1] = (mesh.mMin[2] + mesh.mMax[2]) * 0.5f;
            }
            // The steering wheel and its spokes (interior.py WHEEL).
            range.mSteering = pName && !pModel->mSeats.empty() && strncmp(pName, "car_trim_cabin_wheel", 20) == 0 ? 1 : 0;
            range.mBrake = pName && pModel->mBrakeTurn > 0.0f && strncmp(pName, "car_trim_cabin_brake", 20) == 0 ? 1 : 0;
            if (pName && pModel->mGunRoom && strncmp(pName, "car_trim_cabin_firelever", 24) == 0)
            {
                range.mBrake = 2;
            }
            if (pName && pModel->mDialTurn > 0.0f && strncmp(pName, "car_trim_cabin_needle_", 22) == 0)
            {
                range.mDial = strcmp(pName + 22, "speed") == 0 ? 1 : 2;
            }
            if (pName && strstr(pName, "door_") != nullptr)
            {
                const char* pDigit = strstr(pName, "door_");
                range.mDoor = atoi(pDigit + 5);
                // The hinge is the panel's outer edge: the end farther from the car's centre line, whichever side
                // that is. A rear-facing leaf fills half the rear wall, from the centre line out to the flank, so its
                // bounds touch x = 0 on the inner side — the old test ("all of it left of the centre?") put the hinge
                // of the left leaf at the centre line as well, and the two leaves turned out as one flap about the
                // middle instead of two doors, each on its own outer edge.
                range.mDoorHinge[0] = fabsf(mesh.mMin[0]) > fabsf(mesh.mMax[0]) ? mesh.mMin[0] : mesh.mMax[0];
                // Which end of the panel it hangs on: the builder writes it as the material's `extras.hinge`
                // ("rear" for a bus's front door or a van's back doors, tools/doors.py measured them from the
                // sprite's own opening frames). Without it the front edge, as it always was.
                range.mDoorHinge[1] = material.mHinge == 1 ? mesh.mMax[2] : mesh.mMin[2];
                range.mDoorSide = range.mDoorHinge[0] < 0.0f ? -1.0f : 1.0f;
                // A door that lifts about the roof line (extras `swing = "up"`): its hinge is the top of the door, so
                // the second hinge coordinate is the panel's own top edge (the glass's, on the glass mesh) instead of
                // an end of it along the body.
                if (material.mLift)
                {
                    range.mLift = 1;
                    range.mDoorHinge[1] = mesh.mMax[1];
                    range.mDoorSide = 1.0f;
                    if (material.mHingeX > 0.0f)
                    {
                        range.mDoorHinge[0] = range.mDoorHinge[0] < 0.0f ? -material.mHingeX : material.mHingeX;
                    }
                }
                // A sliding door (extras `motion = "slide"`): no hinge — the panel translates along the body by the
                // travel the sprite's frames measured (extras `slide`, cells, + towards the rear).
                if (material.mSlide)
                {
                    range.mSlide = 1;
                    range.mSlideCells = material.mSlideCells;
                }
                // A ramp (extras `motion = "ramp"`): one leaf folding down about its bottom edge — the hinge is the
                // bottom of the leaf at the tail plane, (y, z) instead of (x, z).
                if (material.mRamp)
                {
                    range.mRamp = 1;
                    range.mDoorHinge[0] = mesh.mMin[1];
                    range.mDoorHinge[1] = mesh.mMax[2];
                    range.mDoorSide = 1.0f;
                }
                range.mFold = material.mFold;
                range.mTurn = material.mHinge == 1 && !material.mLift ? -1.0f : 1.0f;
                if (material.mSwing > 0.0f)
                {
                    range.mSwing = material.mSwing;
                }
            }
        }
        range.mLook = ComputeGpuLook(
            pModel->mKind, mesh.mMaterial >= 0 && static_cast<size_t>(mesh.mMaterial) < pModel->mMaterials.size()
                               ? &pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)]
                               : nullptr);
        const bool seen = range.mLook.mCabin && !range.mLook.mInside; // through the windows, from outside
        gpu.mHasCabin = gpu.mHasCabin || seen;
        gpu.mShut = gpu.mShut || (seen && range.mLook.mEnclosed);
        if (range.mLook.mTube != 0)
        {
            range.mAspect = TubeAspect(mesh);
        }
        if (range.mLook.mTube != 0 && !range.mTurret && gpu.mTubeLight[0] + gpu.mTubeLight[1] + gpu.mTubeLight[2] <= 0.0f)
        {
            const float* pTone = pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mBaseColor;
            for (int c = 0; c < 3; c++)
            {
                gpu.mTubeAt[c] = (mesh.mMin[c] + mesh.mMax[c]) * 0.5f + (c == 2 ? 0.012f : 0.0f);
                gpu.mTubeLight[c] = pTone[c] * 0.0010f;
            }
        }
        range.mVao = 0;
        gpu.mMeshes.push_back(range);
    }
    // A door is several meshes (the painted panel and its window): they have to swing about ONE hinge — the outer
    // face of the painted panel — or the glass slides off the panel as the door opens. A van's back door has two
    // leaves, one on each side of the body: the sign of the hinge's x keeps them apart, so each swings about its own
    // outer edge, outwards.
    {
        float hingeX[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        float hingeZ[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        bool used[8] = {false, false, false, false, false, false, false, false};
        bool any = false;
        for (size_t m = 0; m < gpu.mMeshes.size(); m++)
        {
            const GpuMesh& mesh = gpu.mMeshes[m];
            if (mesh.mDoor < 0 || mesh.mRamp || mesh.mSlide)
            {
                // A ramp's hinge is its bottom edge and a sliding door has none: neither joins the shared hinge.
                continue;
            }
            const int slot = (mesh.mDoor & 3) * 2 + (mesh.mDoorHinge[0] < 0.0f ? 0 : 1);
            if (!used[slot] || fabs(mesh.mDoorHinge[0]) > fabs(hingeX[slot]))
            {
                hingeX[slot] = mesh.mDoorHinge[0];
            }
            const PortModels3D::Material& material = pModel->mMaterials[mesh.mMaterial];
            // A lift door's hinge is the roof line: the highest point of the door (its glass top), not an end.
            const bool higher = material.mLift == 1 || material.mHinge == 1;
            if (!used[slot] || (higher ? mesh.mDoorHinge[1] > hingeZ[slot] : mesh.mDoorHinge[1] < hingeZ[slot]))
            {
                hingeZ[slot] = mesh.mDoorHinge[1];
            }
            used[slot] = true;
            any = true;
        }
        if (any)
        {
            for (size_t m = 0; m < gpu.mMeshes.size(); m++)
            {
                GpuMesh& mesh = gpu.mMeshes[m];
                if (mesh.mDoor < 0 || mesh.mRamp || mesh.mSlide)
                {
                    continue;
                }
                const int slot = (mesh.mDoor & 3) * 2 + (mesh.mDoorHinge[0] < 0.0f ? 0 : 1);
                mesh.mDoorHinge[0] = hingeX[slot];
                mesh.mDoorHinge[1] = hingeZ[slot];
                mesh.mDoorSide = mesh.mLift ? 1.0f : (hingeX[slot] < 0.0f ? -1.0f : 1.0f);
            }
        }
    }
    // A turret is several meshes (the dome/base, the barrel, a beacon): they all turn about ONE pivot, the base
    // mesh's own centre (car_paint_turret), or the barrel orbits its own middle instead of the dome.
    {
        float pivot[2] = {0.0f, 0.0f};
        bool havePivot = false;
        for (size_t m = 0; m < gpu.mMeshes.size(); m++)
        {
            const GpuMesh& mesh = gpu.mMeshes[m];
            if (!mesh.mTurret || mesh.mMaterial < 0 ||
                static_cast<size_t>(mesh.mMaterial) >= pModel->mMaterials.size())
            {
                continue;
            }
            const char* pName = pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName;
            if (pName && strstr(pName, "paint_turret") != nullptr)
            {
                pivot[0] = mesh.mTurretPivot[0];
                pivot[1] = mesh.mTurretPivot[1];
                havePivot = true;
                break;
            }
        }
        if (havePivot)
        {
            for (size_t m = 0; m < gpu.mMeshes.size(); m++)
            {
                if (gpu.mMeshes[m].mTurret)
                {
                    gpu.mMeshes[m].mTurretPivot[0] = pivot[0];
                    gpu.mMeshes[m].mTurretPivot[1] = pivot[1];
                }
            }
        }
    }
    if (haveBounds)
    {
        // glTF is y-up; the vertex shader turns local (x, y, z) into the level's (x, -z, y) before scaling.
        const float cx = (boundMin[0] + boundMax[0]) * 0.5f;
        const float cy = (boundMin[1] + boundMax[1]) * 0.5f;
        const float cz = (boundMin[2] + boundMax[2]) * 0.5f;
        gpu.mCenter[0] = cx;
        gpu.mCenter[1] = -cz;
        gpu.mCenter[2] = cy;
        const float dx = boundMax[0] - boundMin[0];
        const float dy = boundMax[1] - boundMin[1];
        const float dz = boundMax[2] - boundMin[2];
        gpu.mRadius = 0.5f * sqrtf(dx * dx + dy * dy + dz * dz);
        gpu.mHalf[0] = dx * 0.5f;
        gpu.mHalf[1] = dz * 0.5f;
        gpu.mHalf[2] = dy * 0.5f;
    }
    else
    {
        gpu.mCenter[0] = gpu.mCenter[1] = gpu.mCenter[2] = 0.0f;
        gpu.mRadius = 0.0f;
        gpu.mHalf[0] = gpu.mHalf[1] = gpu.mHalf[2] = 0.0f;
    }
    gpu.mMaxIndexCount = 0;
    for (size_t m = 0; m < gpu.mMeshes.size(); m++)
    {
        if (gpu.mMeshes[m].mIndexCount > gpu.mMaxIndexCount)
        {
            gpu.mMaxIndexCount = gpu.mMeshes[m].mIndexCount;
        }
    }
    if (getenv("REG2_3D_MESHDBG"))
    {
        fprintf(stderr, "[meshes] model %d kind %d (%d meshes, max %d tri):", model, pModel->mKind,
                static_cast<int>(gpu.mMeshes.size()), gpu.mMaxIndexCount / 3);
        for (size_t m = 0; m < gpu.mMeshes.size(); m++)
        {
            const int mat = gpu.mMeshes[m].mMaterial;
            const char* pName = mat >= 0 && static_cast<size_t>(mat) < pModel->mMaterials.size()
                                    ? pModel->mMaterials[static_cast<size_t>(mat)].mName
                                    : nullptr;
            fprintf(stderr, " %d%s%s", gpu.mMeshes[m].mIndexCount / 3,
                    pName && *pName ? ":" : "", pName && *pName ? pName : "");
        }
        fprintf(stderr, "\n");
    }
    gpu.mBuilt = true;
    TakeLods(gpu, model); // here already: a far car's first frame would send its fine mesh to the card for nothing
}

const char* kSheetNames[3] = {"car.rgba", "ped.rgba", "veg.rgba"};

// The sheets live beside the models that were actually found, not at a fixed relative path: the addons folder can be
// the executable's, the game folder's or somewhere the player pointed REG2_3D_ADDONS at.
void SheetPaths(char paths[3][1024])
{
    const char* pAddons = PortModels3D::AddonsDirectory();
    for (int i = 0; i < 3; i++)
    {
        if (pAddons && pAddons[0])
        {
            snprintf(paths[i], 1024, "%s/atlases/%s", pAddons, kSheetNames[i]);
        }
        else
        {
            snprintf(paths[i], 1024, "./addons/atlases/%s", kSheetNames[i]);
        }
    }
}

// One of the pedestrians' detail tiles (assets/atlases/ped_<name>.rgba).
void PedDetailPath(char path[1024], const char* pName)
{
    const char* pAddons = PortModels3D::AddonsDirectory();
    if (pAddons && pAddons[0])
    {
        snprintf(path, 1024, "%s/atlases/ped_%s.rgba", pAddons, pName);
    }
    else
    {
        snprintf(path, 1024, "./addons/atlases/ped_%s.rgba", pName);
    }
}

// One of the cars' detail tiles (assets/atlases/car_<name>.rgba).
void CarDetailPath(char path[1024], const char* pName)
{
    const char* pAddons = PortModels3D::AddonsDirectory();
    if (pAddons && pAddons[0])
    {
        snprintf(path, 1024, "%s/atlases/car_%s.rgba", pAddons, pName);
    }
    else
    {
        snprintf(path, 1024, "./addons/atlases/car_%s.rgba", pName);
    }
}

// The models' own generated detail textures (tools/detail_textures.py -> assets/atlases/details.rgba).
void DetailPath(char path[1024])
{
    const char* pAddons = PortModels3D::AddonsDirectory();
    if (pAddons && pAddons[0])
    {
        snprintf(path, 1024, "%s/atlases/details.rgba", pAddons);
    }
    else
    {
        snprintf(path, 1024, "./addons/atlases/details.rgba");
    }
}

const char* const kSpriteAttributes[2] = {"aCorner", "aUv"};

const char* kSpriteVS = PortShaderText::kModelsSpriteVert;

const char* kSpriteFS = PortShaderText::kModelsSpriteFrag;
const char* const kParticleAttributes[4] = {"aAt", "aTex", "aTint", "aFire"};

// The car colour slots: the order of Instance::mCarColours, filled by ReadCarLook (frame3d.cpp) from the sprite.
enum CarColourSlot
{
    kCarSlotPaint = 0,   // the body paint and the lacquer
    kCarSlotTrim,        // trim, underbody
    kCarSlotChrome,      // chrome and bright metal
    kCarSlotTail,        // the tail lamp lens
    kCarSlotTyre,        // the tyre rubber
    kCarSlotRim,         // the rim steel
    kCarSlotLamp,        // the headlamp lens
    kCarSlotBumper,      // the bumper bars
    kCarSlotGlass,       // the window tint: the sprite's glass (the canopy art, violet on a violet remap)
    kCarSlotCount
};

// Which of the car's colour slots a material name is. Up to turn 381 a car's materials were painted from three colours
// read off the sprite (paint, the dark parts, the bright ones); turn 384 gives the lamps, the bumpers and the chrome
// their own slots, each sampled by the material model from the pixels that are that part of the art, and turn 385
// the windows their own (the glass class) instead of sharing the trim's near-black.
int CarSlot(const char* pName)
{
    if (!pName)
    {
        return kCarSlotPaint;
    }
    if (strstr(pName, "lamp_rear"))
    {
        return kCarSlotTail;
    }
    // Turn 329: rubber and rims have their own palette entries read off the sprite (ReadCarLook): the art's tyre grey
    // instead of the near-black outline, a neutral steel rim instead of the paint's highlight colour.
    if (strstr(pName, "tyre"))
    {
        return kCarSlotTyre;
    }
    if (strstr(pName, "bumper"))
    {
        return kCarSlotBumper;
    }
    // Turn 385: the windows wear the sprite's own glass colour — the art draws the canopy in the remap's colour
    // (violet on one, smoke grey on another), so the glass slot is the glass class, not the trim's dark.
    if (strstr(pName, "glass"))
    {
        return kCarSlotGlass;
    }
    // The trim is the dark parts (the wheel wells, the wipers, the grille, the door seams) and its name contains
    // "rim" — it has to be tested before the rim, or every arch liner and wiper wore the bright steel of a rim.
    if (strstr(pName, "underbody") || strstr(pName, "trim"))
    {
        return kCarSlotTrim;
    }
    if (strstr(pName, "rim"))
    {
        return kCarSlotRim;
    }
    if (strstr(pName, "chrome"))
    {
        return kCarSlotChrome;
    }
    // The taxi's roof sign wears the sprite's lamp colour too: the top-down art paints the sign box in the car's
    // lamp class and lights it with the same delta (turn 699).
    if (strstr(pName, "roofsign"))
    {
        return kCarSlotLamp;
    }
    if (strstr(pName, "lamp"))
    {
        return kCarSlotLamp;
    }
    return kCarSlotPaint;
}
} // namespace

// Which of the ped's colour slots a material name is: ped_shirt, ped_pants, ped_skin, ped_hair, ped_shoes,
// ped_sleeve, ped_vest (the outerwear slot: the vest or the leather jacket), gear (belt, pouches, holster, gloves —
// one dark leather). -1 for anything else (a car's materials, a name the exporter invented: the zip and the watch
// keep their own colours). The sleeve variants, the skin arm, the boots, the cargo pockets and the vest's pouches
// all sit inside an earlier name: `ped_sleeve_short` is the sleeve's colour, `ped_skin_arm` the skin's,
// `ped_shoes_boot` the shoes'.
int PedSlot(const char* pName)
{
    if (!pName)
    {
        return -1;
    }
    // The helmet's goggles (slot 9) and its badge, and the vest's reflective stripes (slot 10, the trim): the
    // artwork's amber lens and pale silver bands. Checked before the broad ped_helmet / ped_vest names below.
    if (strstr(pName, "ped_helmet_visor") != nullptr)
    {
        return 9;
    }
    // The goggles' glass and strap keep the file's own smoked dark.
    if (strstr(pName, "ped_helmet_glass") != nullptr)
    {
        return -1;
    }
    if (strstr(pName, "ped_helmet_badge") != nullptr || strstr(pName, "ped_vest_stripe") != nullptr ||
        strstr(pName, "ped_vest_badge") != nullptr)
    {
        return 10;
    }
    // The helmet has its own slot (8): the sprite's palette has no helmet slot, so a sampled look derives it as the
    // shirt in dark leather, while the authored palettes (the police of the concept art) give it the navy of the
    // uniform — not the amber of the vest.
    if (strstr(pName, "ped_helmet") != nullptr)
    {
        return 8;
    }
    // The undressed body is skin; its trunks keep the file's own dark cloth.
    if (strstr(pName, "ped_mannequin") != nullptr)
    {
        return strstr(pName, "_brief") != nullptr ? -1 : 2;
    }
    // The balaclava is the dark blue of the shirt it goes into.
    if (strstr(pName, "ped_balaclava") != nullptr)
    {
        return 0;
    }
    // The hero's gilet: the outerwear's colour, the skin's on its arms, the gear's on the zip; the
    // strap keeps the file's own brown and the gun on it its dark steel.
    if (strstr(pName, "ped_gilet") != nullptr)
    {
        return strstr(pName, "_skin") != nullptr ? 2 : (strstr(pName, "_strap") != nullptr || strstr(pName, "_gun") != nullptr ? -1 : (strstr(pName, "_zip") != nullptr ? 7 : 6));
    }
    // The jacket and its sleeves are the outerwear slot too (slot 6: one leather colour and the leather detail tile).
    if (strstr(pName, "ped_jacket") != nullptr || strstr(pName, "ped_sleeve_jacket") != nullptr ||
        strstr(pName, "ped_sleeve_rolled") != nullptr)
    {
        return 6;
    }
    // Turn 977: the second outfit's garments are the outerwear slot too — one colour for the whole garment — but
    // the bomber's zip and its pocket welts are the gear slot (7, the zip's own dark metal) and the coat's buttons
    // and buckle have no slot at all, keeping the model's brass the way the belt's buckle does.
    if (strstr(pName, "ped_bomber_zip") != nullptr)
    {
        return 7;
    }
    if (strstr(pName, "ped_coat_trim") != nullptr)
    {
        return -1;
    }
    if (strstr(pName, "ped_hoodie") != nullptr || strstr(pName, "ped_sweater") != nullptr ||
        strstr(pName, "ped_bomber") != nullptr || strstr(pName, "ped_coat") != nullptr ||
        strstr(pName, "ped_overshirt") != nullptr ||
        strstr(pName, "ped_suit") != nullptr || strstr(pName, "ped_sleeve_suit") != nullptr ||
        strstr(pName, "longcoat") != nullptr)
    {
        return 6;
    }
    // The shirt's collar, crew neck and placket (and its buttons, below) are the shirt's own colour.
    if (strstr(pName, "ped_collar") != nullptr || strstr(pName, "ped_placket") != nullptr)
    {
        return 0;
    }
    if (strstr(pName, "ped_button") != nullptr || strstr(pName, "ped_zip") != nullptr)
    {
        return 7;
    }
    static const char* kNames[8] = {"ped_shirt", "ped_pants", "ped_skin", "ped_hair",
                                    "ped_shoes", "ped_sleeve", "ped_vest", nullptr};
    for (int i = 0; i < 7; i++)
    {
        if (strstr(pName, kNames[i]) != nullptr)
        {
            return i;
        }
    }
    static const char* kGear[5] = {"ped_belt", "ped_pouch", "ped_holster", "ped_gloves", "ped_fingers"};
    for (int i = 0; i < 5; i++)
    {
        if (strstr(pName, kGear[i]) != nullptr)
        {
            return 7;
        }
    }
    return -1;
}

// Which of an authored object's sampled colours a material takes: the phone booth's frame is the phone's gang colour
// (0), its handset the ringing colour (3); a traffic light's lit lens is the lamp colour (2). -1 for the fixed
// materials (glass, phone body, keypad, sign, the traffic housing and its three unlit lenses).
int ObjSlot(const char* pName)
{
    if (!pName)
    {
        return -1;
    }
    if (strstr(pName, "traffic_lamp"))
    {
        return 2;
    }
    if (strstr(pName, "frame"))
    {
        return 0;
    }
    if (strstr(pName, "handset"))
    {
        return 3;
    }
    return -1;
}

// A pickup's materials (tools/models/blender/build_weapon.py && build_pickup.py): the hand weapons and the
// car-weapon pickups (wpn_, pck_) and the powerup medals (pwr_). A pickup is the artist's own surface, not a wall:
// it takes none of the authored-object grime, and its surfaces read through the same names the weapon in the hand
// uses, so a pickup in the street and the same gun in a fist look alike.
bool PickupMaterials(const char* pName)
{
    return pName && (strncmp(pName, "wpn_", 4) == 0 || strncmp(pName, "pwr_", 4) == 0 || strncmp(pName, "pck_", 4) == 0);
}

// How shiny a pickup material is — the hand weapons' table (tools/models/blender/build_weapon.py names its
// materials for the surfaces they are: one gun is steel, blued steel, brass, glass and wood at once).
void PickupSpec(const char* pMat, float& spec, float& shininess)
{
    if (strstr(pMat, "gold") != nullptr || strstr(pMat, "brass") != nullptr || strstr(pMat, "orange") != nullptr ||
        strstr(pMat, "coil") != nullptr)
    {
        spec = 0.70f;
        shininess = 88.0f;
    }
    else if (strstr(pMat, "metal") != nullptr || strstr(pMat, "blued") != nullptr || strstr(pMat, "steel") != nullptr)
    {
        spec = 0.55f;
        shininess = 72.0f;
    }
    else if (strstr(pMat, "bottle") != nullptr)
    {
        spec = 0.80f;
        shininess = 110.0f;
    }
    else if (strstr(pMat, "tank") != nullptr || strstr(pMat, "grenade") != nullptr)
    {
        // The flamethrower's drab tanks and the grenade's olive skin: a dull, broad sheen, not a mirror.
        spec = 0.32f;
        shininess = 44.0f;
    }
    else if (strstr(pMat, "dark") != nullptr)
    {
        spec = 0.26f;
        shininess = 38.0f;
    }
    else if (strstr(pMat, "pck_g") != nullptr)
    {
        // The hand weapons' street pickups are painted in the original icons' green: a painted body, not a mirror.
        spec = 0.30f;
        shininess = 46.0f;
    }
    else
    {
        spec = 0.14f;
        shininess = 26.0f;
    }
}

// The parts of a pickup that light themselves: the lit rag of the molotov and the burner of the flamethrower
// (flame, warm), the shocker's live coil and its electrode (coil, cold blue-white), and the glowing capsule and
// lightning bolt of the powerup medals (pwr_glow, in the material's own colour). `tint` gets the glow's colour and
// the return value its strength, pulsing gently on the render clock (a pickup has no frame state of its own to
// pulse with).
float PickupGlow(const char* pMat, const float colour[3], float* tint)
{
    if (strstr(pMat, "pwr_glow") != nullptr)
    {
        tint[0] = colour[0];
        tint[1] = colour[1];
        tint[2] = colour[2];
        return 0.70f + 0.25f * sinf(sClock * 2.6f);
    }
    if (strstr(pMat, "sight") != nullptr)
    {
        // The marks of a gun's sights: a steady light, seen at night and small enough not to dazzle.
        tint[0] = colour[0];
        tint[1] = colour[1];
        tint[2] = colour[2];
        return 0.80f;
    }
    if (strstr(pMat, "flame") != nullptr)
    {
        tint[0] = 1.00f;
        tint[1] = 0.52f;
        tint[2] = 0.14f;
        return 0.55f + 0.15f * sinf(sClock * 3.1f);
    }
    if (strstr(pMat, "coil") != nullptr)
    {
        // The cyan of the ElectroGun's lamps in the concept render sheet (lit pixels 31, 170, 199), not blue-white.
        tint[0] = 0.28f;
        tint[1] = 0.84f;
        tint[2] = 1.00f;
        return 0.48f + 0.22f * sinf(sClock * 5.0f);
    }
    return 0.0f;
}

// How much of a pickup material keeps its painted colour under the street's light: the lit parts stay bright at
// any hour and the metals a little, so a pickup on a night pavement reads as the same icon the top-down view draws.
float PickupSelfLit(const char* pMat)
{
    if (strstr(pMat, "flame") != nullptr || strstr(pMat, "coil") != nullptr || strstr(pMat, "pwr_glow") != nullptr ||
        strstr(pMat, "sight") != nullptr)
    {
        return 0.70f;
    }
    if (strstr(pMat, "pck_g") != nullptr)
    {
        // The green pickup paint keeps most of its own colour at any hour, as the code_obj1 icon does.
        return 0.44f;
    }
    if (strstr(pMat, "gold") != nullptr || strstr(pMat, "brass") != nullptr || strstr(pMat, "pwr_light") != nullptr ||
        strstr(pMat, "pwr_orange") != nullptr)
    {
        return 0.32f;
    }
    return 0.28f;
}

namespace
{
// The pictures of the tubes in a car (tubes.py SIZE), in the order of the shader's Crt; uMatKind is 10 and the index.
static const char* const kTubePictures[] = {"crt_speed", "crt_radar",   "crt_radio", "crt_arc",  "crt_car",
                                            "crt_scope", "crt_compass", "crt_fare",  "crt_bars", "crt_big",  "crt_map",
                                            "crt_aim"};

const unsigned char kTubeRadio = 3, kTubeFare = 8, kTubeMap = 11, kTubeGun = 12;

// Turn 740: the per-mesh material look (GpuMesh::Look), derived once per mesh from the same checks the draw loop
// used to run inline: the specular from the material's name and its alpha, the car detail kind, the metal, the lamp
// and glass flags. `kind` is the model's (0 car, 1 ped, 2 object); a mesh with no material gets the neutral look.
static GpuMesh::Look ComputeGpuLook(int kind, const PortModels3D::Material* pMaterial)
{
    GpuMesh::Look look = {};
    look.mSpec = 0.10f;
    look.mShininess = 48.0f;
    look.mCarSlot = -1;
    look.mObjSlot = -1;
    const char* pName = pMaterial ? pMaterial->mName : nullptr;
    const auto has = [pName](const char* pText) { return pName && strstr(pName, pText) != nullptr; };
    look.mBeacon = has("beacon") ? (has("beacon_red") ? 1 : (has("beacon_blue") ? 2 : 3)) : 0;
    if (kind == 0)
    {
        // (gilt - the Z-Type's mascot - is no part of the sprite's palette: it keeps the model's own colour)
        look.mCarSlot = has("gold") ? static_cast<signed char>(-1) : static_cast<signed char>(CarSlot(pName));
        look.mRoofsign = has("roofsign");
        look.mEmblem = has("emblem");
        look.mEnclosed = pMaterial && pMaterial->mEnclosed;
        look.mCabin = has("cabin");
        look.mInside = has("_inside");
        look.mRound = look.mCabin && has("_loaded");
        look.mSet = look.mCabin && has("_set");
        for (size_t t = 0; look.mCabin && t < sizeof(kTubePictures) / sizeof(kTubePictures[0]); t++)
        {
            look.mTube = has(kTubePictures[t]) ? static_cast<unsigned char>(t + 1) : look.mTube;
        }
        look.mLid = has("_lid");
    }
    if (kind == 1 && pName)
    {
        look.mPedSkin = strncmp(pName, "ped_skin", 8) == 0 || strcmp(pName, "ped_mannequin") == 0 || strcmp(pName, "ped_gilet_skin") == 0;
        const bool lip = has("ped_lip");
        const bool iris = has("ped_iris");
        const bool sole = has("ped_sole");
        const bool beard = has("ped_beard");
        const bool stubble = has("ped_beard_4");
        // The order the draw loop's branches take: the lip first, the stubble before the plain beard/iris shades,
        // the rest by `beard ? 0.92 : (iris ? 0.85 : 0.45)`. A material with none of them has no shade of its own.
        look.mPedDetail = lip ? 1 : (sole ? 3 : (stubble ? 5 : (beard ? 4 : (iris ? 2 : (has("ped_brow") ? 6 : (has("ped_plaid") ? 7 : 0))))));
        if (has("ped_cap") && !has("ped_cap_peak"))
        {
            look.mPedDetail = 8;
        }
        else if (has("ped_tattoo"))
        {
            look.mPedDetail = 9;
        }
        else if (strncmp(pName, "ped_hair_", 9) == 0 && has("_fade"))
        {
            look.mPedDetail = 10;
        }
        // Turn 1202: leather and eyes shine each in their own way; hair, cloth and skin are the shader's (below 0.15).
        // Turn 1204: hair is told to the shader (uMatKind): -2 strands, -3 cropped to the scalp (cut 3), -4 curls (cut 4), -5 combed
        // from the crown (the cuts without a uv along their locks).
        // Cuts 2 and 7 are a cap and a watch cap, which are cloth.
        const int cut = strncmp(pName, "ped_hair_", 9) == 0 && !has("_fade") ? atoi(pName + 9) : -1;
        look.mPedHat = cut == 2 || cut == 7;
        if ((cut >= 0 && !look.mPedHat) || (beard && !stubble))
        {
            look.mMatKind = cut == 3 ? -3.0f : (cut == 4 ? -4.0f : (cut == 0 || cut == 1 || cut == 8 || cut == 10 ? -5.0f : -2.0f));
        }
        else if (has("strap") || has("belt") || has("holster") || has("pouch") || has("ped_gloves") || has("ped_shoes") || has("ped_zip") || has("buckle"))
        {
            look.mSpec = 0.20f;
            look.mShininess = 40.0f;
        }
        else if (has("ped_eye") || has("ped_iris") || has("ped_pupil"))
        {
            look.mSpec = 0.18f;
            look.mShininess = 260.0f;
        }
        // The special agent's coat is polished leather, the lenses of the dark glasses are glass (turn 1039).
        if (has("longcoat"))
        {
            look.mSpec = 0.24f;
            look.mShininess = 34.0f;
        }
        else if (has("ped_glasses_lens"))
        {
            look.mSpec = 0.60f;
            look.mShininess = 120.0f;
        }
        // The helmet's goggle lens is glassy and the badge is metal: a tighter, stronger highlight than the matte
        // cloth default (turn 959).
        if (has("ped_helmet_glass"))
        {
            look.mSpec = 0.40f;
            look.mShininess = 96.0f;
        }
        else if (has("ped_helmet_badge") || has("ped_vest_badge"))
        {
            look.mSpec = 0.45f;
            look.mShininess = 72.0f;
        }
    }
    if (kind == 2)
    {
        look.mObjSlot = static_cast<signed char>(ObjSlot(pName));
        look.mPickup = PickupMaterials(pName);
        look.mGrime = !look.mPickup;
    }
    if (pMaterial)
    {
        if (look.mPickup)
        {
            PickupSpec(pName, look.mSpec, look.mShininess);
        }
        // A translucent material in the file is glass or a lamp lens: a tighter highlight, but a small one.
        if (pMaterial->mBaseColor[3] > 0.0f && pMaterial->mBaseColor[3] < 0.85f)
        {
            look.mSpec = 0.18f;
            look.mShininess = 96.0f;
            look.mLampGlass = true;
        }
        if (has("lamp"))
        {
            look.mLampGlass = true;
        }
        if (has("roofsign"))
        {
            look.mSpec = 0.50f;
            look.mShininess = 110.0f;
        }
        if (look.mBeacon != 0)
        {
            look.mSpec = 0.65f;
            look.mShininess = 90.0f;
        }
        if (has("glass"))
        {
            look.mCarGlass = true;
            look.mSpec = 0.18f;
            look.mShininess = 96.0f;
        }
        if (kind == 0 && pName)
        {
            if (has("paint"))
            {
                look.mSpec = 0.40f;
                look.mShininess = 84.0f;
            }
            if (has("bumper"))
            {
                look.mSpec = 0.26f;
                look.mShininess = 36.0f;
                look.mBumper = true;
            }
            if (has("tyre"))
            {
                look.mSpec = 0.025f;
                look.mShininess = 10.0f;
            }
            else if (has("trim") || has("underbody"))
            {
                look.mSpec = 0.07f;
                look.mShininess = 26.0f;
            }
            else if (has("chrome") || has("rim"))
            {
                look.mSpec = 0.62f;
                look.mShininess = 190.0f;
            }
            else if (has("lamp"))
            {
                look.mSpec = 0.46f;
                look.mShininess = 150.0f;
            }
            if (has("tyre"))
            {
                look.mMatKind = 1.0f;
            }
            else if (has("lamp_rear"))
            {
                look.mMatKind = 3.0f;
            }
            else if (has("lamp"))
            {
                look.mMatKind = 2.0f;
            }
            else if (has("trim") || has("underbody"))
            {
                look.mMatKind = 4.0f;
            }
            else if (has("paint"))
            {
                look.mMatKind = 5.0f;
            }
            look.mWheel = has("tyre") || (!has("trim") && has("rim"));
            look.mPlanPaint = has("paint");
            if (has("roofsign"))
            {
                look.mGlowKind = 1;
            }
            else if (has("lamp_rear"))
            {
                look.mGlowKind = 2;
            }
            else if (has("lamp"))
            {
                look.mGlowKind = 3;
            }
            if (has("lamp_rear"))
            {
                look.mLampBroken = 1;
            }
            else if (has("lamp"))
            {
                look.mLampBroken = 2;
            }
            if (!look.mCarGlass && !look.mLampGlass)
            {
                if (has("paint"))
                {
                    look.mMetal = pMaterial->mBurnt ? -1.0f : 1.0f;
                }
                else if (has("chrome") || (!has("trim") && has("rim")))
                {
                    look.mMetal = 1.9f;
                }
            }
            // The interior (tools/models/carsmith/interior.py): bright metal, waxed leather, the lacquer of a dashboard.
            if (look.mCabin)
            {
                const bool metal = has("_metal");
                const bool sheen = has("_dash") || has("_panel") || has("_wheel") || has("_dial");
                look.mWheel = false;
                look.mSpec = metal ? 0.62f : (sheen ? 0.22f : (has("_seat") ? 0.14f : 0.04f));
                look.mShininess = metal ? 190.0f : (sheen ? 60.0f : 26.0f);
                look.mMetal = metal ? 1.9f : 0.0f;
                look.mMatKind = metal || sheen ? 0.0f : 4.0f;
                if (look.mTube != 0)
                {
                    look.mMatKind = 9.0f + static_cast<float>(look.mTube);
                    look.mSpec = 0.30f;
                    look.mShininess = 160.0f;
                }
            }
        }
        if (look.mPickup)
        {
            look.mSelfLit = PickupSelfLit(pName);
        }
    }
    return look;
}
} // namespace

// The pedestrian model carries every hair style, beard, face shape and garment layer (tools/blender/build_ped.py); this
// says which bodies draw a material (PedWears).
static PedPart PedPartOf(const char* pName)
{
    PedPart part;
    part.mSlot = PedSlot(pName);
    const auto has = [pName](const char* pText) { return strstr(pName, pText) != nullptr; };
    // A trailing number: ped_hair_0..10, ped_beard_1..4, and ped_skin_f0..9 / ped_lip / ped_brow for the ten face
    // shapes (8 and 9 are the hero's). Everything else on the head (the eyes, the ears) and the body is shared. All four beards
    // (ped_beard_1..4_f0..9) carry a face suffix as well: they are thin layers on the sculpted face, so they are
    // built per face shape and the _f check below picks the one the body wears.
    if (strncmp(pName, "ped_hair_", 9) == 0)
    {
        part.mHair = pName[9] >= '0' && pName[9] <= '9' ? atoi(pName + 9) : -1;
        // A helmet hides the hair: the styles are shells over the whole skull, so drawn under a helmet the afro or
        // the cap would come out through its dome. The brows stay (ped_brow_f0..8). The balaclava covers it too.
        part.mHides = kPedHelmet | kPedBalaclava;
    }
    if (strncmp(pName, "ped_beard_", 10) == 0)
    {
        part.mBeard = pName[10] >= '0' && pName[10] <= '4' ? pName[10] - '0' : -1;
    }
    const size_t n = strlen(pName);
    if (n >= 3 && pName[n - 3] == '_' && pName[n - 2] == 'f' && pName[n - 1] >= '0' && pName[n - 1] <= '9')
    {
        part.mFace = pName[n - 1] - '0';
    }
    part.mHead = strncmp(pName, "ped_hair", 8) == 0 || strncmp(pName, "ped_beard", 9) == 0 || has("ped_brow") || has("ped_eye") ||
                 has("ped_iris") || has("ped_pupil") || has("ped_lip") || has("ped_helmet") || strncmp(pName, "ped_skin_f", 10) == 0 || has("ped_mask") ||
                 has("ped_balaclava") || has("ped_glasses") || has("ped_loony_head") || has("ped_krishna_mark") || has("ped_cap");
    // The layers: without the outfit (a naked test body) the plain long-sleeved one is drawn, as before the layers.
    // Turn 977: every outer garment is a "top" the way the jacket is — it hides the shirt's placket and collar and
    // shows the crew neck (the tee's own or the garment's own neck band).
    const unsigned int outer = kPedJacket | kPedHoodie | kPedSweater | kPedBomber | kPedCoat | kPedOvershirt;
    const unsigned int tee = kPedShortSleeves | kPedBareArms | outer;
    // Turn 1039: over a buttoned shirt with a tie.
    const unsigned int formal = kPedLongCoat | kPedSuit;
    struct Wear
    {
        const char* mName;
        unsigned int mNeeds;
    };
    static const Wear kWears[] = {
        {"longcoat", kPedLongCoat},       {"ped_suit", kPedSuit},         {"ped_sleeve_suit", kPedSuit},
        {"ped_tie", formal},              {"ped_collar_formal", formal},  {"ped_glasses", kPedGlasses},
        {"ped_mask", kPedLab},            {"ped_lab", kPedLab},           {"ped_balaclava", kPedBalaclava},
        {"ped_loony", kPedLoony},         {"ped_krishna", kPedKrishna},   {"ped_zaibatsu", kPedZaibatsu},
        {"ped_plaid", kPedPlaid},         {"ped_cap", kPedPlaid},         {"ped_braces", kPedPlaid},
        {"ped_tattoo", kPedSuit},         {"ped_gilet", kPedGilet},
    };
    for (const Wear& wear : kWears)
    {
        if (has(wear.mName))
        {
            part.mNeeds = wear.mNeeds;
            part.mHides |= kPedMannequin | (has("ped_mask") ? kPedOwnFace : 0u);
            if (has("ped_cap"))
            {
                part.mHair = 1;  // the redneck's cap is cut to the long hair; the others show theirs
            }
            else if (has("ped_tattoo"))
            {
                part.mHides |= kPedZaibatsu;  // the Yakuza's, not the Z-Men's
            }
            return part;
        }
    }
    if (has("ped_brow"))
    {
        part.mHides |= kPedLab;  // under the mask
    }
    if (has("ped_mannequin"))
    {
        // The undressed body of the NEKKID cheat's look and its trunks: drawn with the head and the hands (the end of this
        // function), without the clothes.
        part.mNeeds = kPedMannequin;
        return part;
    }
    if (has("ped_helmet"))
    {
        part.mNeeds = kPedHelmet;
    }
    else if (has("ped_cig") || has("ped_ember"))
    {
        // The cigarette in the hand (the paper and its ember): the model has it weighted to Hand.R, and the smoking
        // arm pose brings its tip to the lips.
        part.mCigarette = true;
    }
    else if (has("ped_shirt"))
    {
        // Under the closed gilet nothing of it is seen, and it goes further with a raised arm than the gilet does (turn 1175).
        part.mHides = kPedGilet;
    }
    else if (has("ped_sleeve_long"))
    {
        part.mHides = tee | formal | kPedRolledSleeves;
    }
    else if (has("ped_skin_arm"))
    {
        // The bare arm: under a long sleeve only the skin of the wrist is seen, and an elbow would come through the cloth.
        part.mNeeds = kPedShortSleeves | kPedBareArms | kPedRolledSleeves;
        part.mHides = kPedGilet;  // which brings an arm of its own, with the shoulder
    }
    else if (has("ped_sleeve_short"))
    {
        part.mNeeds = kPedShortSleeves;
    }
    else if (has("ped_sleeve_jacket"))
    {
        part.mNeeds = kPedJacket;
        part.mHides = kPedRolledSleeves;
    }
    else if (has("ped_sleeve_rolled"))
    {
        part.mNeeds = kPedRolledSleeves;
    }
    else if (has("ped_sleeve_hoodie") || has("ped_hoodie"))
    {
        part.mNeeds = kPedHoodie;
    }
    else if (has("ped_sleeve_sweater") || has("ped_sweater"))
    {
        part.mNeeds = kPedSweater;
    }
    else if (has("ped_sleeve_bomber") || has("ped_bomber"))
    {
        // the bomber's own zip, pull and welt pockets (ped_bomber_zip) carry the word too
        part.mNeeds = kPedBomber;
    }
    else if (has("ped_sleeve_coat") || has("ped_coat"))
    {
        // and the coat's own buttons and buckle (ped_coat_trim)
        part.mNeeds = kPedCoat;
    }
    else if (has("ped_sleeve_overshirt") || has("ped_overshirt"))
    {
        part.mNeeds = kPedOvershirt;
    }
    else if (has("ped_jacket"))
    {
        part.mNeeds = kPedJacket;
    }
    else if (has("ped_zip"))
    {
        part.mNeeds = kPedJacket;
    }
    else if (has("ped_collar_crew"))
    {
        part.mNeeds = tee;
    }
    else if (has("ped_collar") || has("ped_placket") || has("ped_button"))
    {
        // The popped shirt collar, the placket and its buttons belong to a button shirt: a T-shirt (short or bare
        // sleeves) and the T-shirt under the jacket have none of them (the tee shows its own crew neck instead).
        part.mHides = tee | formal;
    }
    else if (has("ped_watch"))
    {
        part.mNeeds = kPedWatch;
    }
    else if (has("ped_vest_badge"))
    {
        // The SWAT chest star: its own bit, so the street police's vest carries none (turn 961).
        part.mNeeds = kPedVestBadge;
    }
    else if (has("ped_vest_pad"))
    {
        // The hi-vis vest's shoulder pads: only the looks the artwork shows them on (police, SWAT).
        part.mNeeds = kPedPads;
    }
    else if (has("ped_vest"))
    {
        part.mNeeds = kPedVest;
    }
    else if (has("ped_gloves"))
    {
        part.mNeeds = kPedGloves;
    }
    else if (has("ped_fingers"))
    {
        part.mNeeds = kPedBalaclava; // the SWAT's gloves have fingers
    }
    else if (has("ped_pouch") || has("ped_holster"))
    {
        part.mNeeds = kPedDutyBelt;
    }
    else if (has("ped_pants_pocket"))
    {
        part.mNeeds = kPedCargoPants;
    }
    else if (has("ped_pants_long"))
    {
        part.mHides = kPedShorts;
    }
    else if (has("ped_pants_short"))
    {
        part.mNeeds = kPedShorts;
    }
    else if (has("ped_skin_leg"))
    {
        part.mNeeds = kPedShorts;
        part.mHides = kPedTallBoots;
    }
    else if (has("ped_shoes_tall"))
    {
        part.mNeeds = kPedTallBoots;
    }
    else if (has("ped_shoes_boot"))
    {
        part.mNeeds = kPedBoots;
    }
    else if (has("ped_shoes_low"))
    {
        part.mHides = kPedBoots;
    }
    // The undressed body wears nothing but keeps the head, the hair and the skin of the neck and the hands.
    if (!part.mHead && part.mFace < 0 && strcmp(pName, "ped_skin") != 0 && !part.mCigarette)
    {
        part.mHides |= kPedMannequin;
    }
    return part;
}

// Whether this body shows the part: its own hair, beard and face, and the layers of its outfit (Instance::mOutfit,
// port/src/ped_looks.hpp); the cigarette only while it smokes.
static bool PedWears(const Instance& instance, const PedPart& part)
{
    // Without the scientist's mask his brows show (kPedOwnFace).
    const unsigned int hides = (instance.mOutfit & kPedOwnFace) != 0u ? part.mHides & ~kPedLab : part.mHides;
    return (part.mHair < 0 || part.mHair == instance.mHair) && (part.mBeard < 0 || part.mBeard == instance.mBeard) &&
           (part.mFace < 0 || part.mFace == instance.mFace) && (instance.mOutfit & hides) == 0u &&
           (part.mNeeds == 0u || (instance.mOutfit & part.mNeeds) != 0u) &&
           (!part.mCigarette || instance.mSmoke > 0.01f);
}

void SetClock(float seconds)
{
    sClock = seconds;
}

namespace
{
// The muzzle of every weapon model, in the model's own rest space: the point furthest down the barrel (-Y), the
// middle of the vertices that reach it (tools/models/blender/build_weapon.py builds the barrel along -Y with the
// bore on the gun's centre line, so the cap's centre is the bore). Cached per model index — a ped's weapon is
// looked up again on every shot, and the vertex scan is not free.
struct MuzzlePoint
{
    bool mDone;
    float mP[3];
};
MuzzlePoint sMuzzlePoint[256];

void WeaponMuzzlePoint(int weaponModel, const PortModels3D::Model* pWeapon, float out[3])
{
    if (weaponModel >= 0 && weaponModel < 256 && sMuzzlePoint[weaponModel].mDone)
    {
        out[0] = sMuzzlePoint[weaponModel].mP[0];
        out[1] = sMuzzlePoint[weaponModel].mP[1];
        out[2] = sMuzzlePoint[weaponModel].mP[2];
        return;
    }
    float minY = 1e30f;
    for (size_t m = 0; m < pWeapon->mMeshes.size(); m++)
    {
        const PortModels3D::Mesh& mesh = pWeapon->mMeshes[m];
        for (size_t v = 0; v + 2 < mesh.mPos.size(); v += 3)
        {
            if (mesh.mPos[v + 1] < minY)
            {
                minY = mesh.mPos[v + 1];
            }
        }
    }
    float sum[3] = {0.0f, 0.0f, 0.0f};
    int count = 0;
    for (size_t m = 0; m < pWeapon->mMeshes.size(); m++)
    {
        const PortModels3D::Mesh& mesh = pWeapon->mMeshes[m];
        for (size_t v = 0; v + 2 < mesh.mPos.size(); v += 3)
        {
            if (mesh.mPos[v + 1] <= minY + 0.0015f)
            {
                sum[0] += mesh.mPos[v];
                sum[1] += mesh.mPos[v + 1];
                sum[2] += mesh.mPos[v + 2];
                count++;
            }
        }
    }
    if (count > 0)
    {
        out[0] = sum[0] / static_cast<float>(count);
        out[1] = sum[1] / static_cast<float>(count);
        out[2] = sum[2] / static_cast<float>(count);
    }
    else
    {
        out[0] = out[1] = out[2] = 0.0f;
    }
    if (weaponModel >= 0 && weaponModel < 256)
    {
        sMuzzlePoint[weaponModel].mDone = true;
        sMuzzlePoint[weaponModel].mP[0] = out[0];
        sMuzzlePoint[weaponModel].mP[1] = out[1];
        sMuzzlePoint[weaponModel].mP[2] = out[2];
    }
}

// The muzzles of the bodies drawn since the last frame: keyed by the game sprite the body stands for (Instance::
// mSource), the world point a shot leaves the barrel from and the barrel's own direction (turn 979: the direction
// lays the flamethrower's stream along the gun instead of down the body's facing). A ring, because a street has
// more bodies than the few armed ones that ever need it; `mSeq` tells a fresh entry from one a body that is gone
// left behind.
struct MuzzleSlot
{
    const void* mKey;
    float mP[3];
    float mD[3];
    int mSeq;
    float mLeft[3]; // the left hand's gun, of a body that holds the paired pistols
    float mLeftD[3];
    bool mPaired;
    float mBody[2]; // where the body stood
    bool mEye;      // the first-person body, which stands off its sprite
};
MuzzleSlot sMuzzles[64];
int sMuzzleNext;
int sMuzzleSeq;
} // namespace

static void EyeTiltPoint(const Instance& instance, float p[3], bool direction);

// The left fist's gun of the paired pistols: the model is authored for the right hand, so the left takes its mirror
// image about the body's centre line, one negated basis column of the hand's own matrix.
static void PairedHandMatrix(const float leftHand[16], float out[16])
{
    memcpy(out, leftHand, 16 * sizeof(float));
    for (int i = 0; i < 4; i++)
    {
        out[i] = -out[i];
    }
}

// `leftMatrix`: the left hand's gun (PairedHandMatrix), null for a body with one weapon.
void PedMuzzleRecord(const Instance& instance, const float handMatrix[16], const float* leftMatrix, int weaponModel)
{
    if (!instance.mSource || weaponModel < 0)
    {
        return;
    }
    const PortModels3D::Model* pWeapon = PortModels3D::Get(weaponModel);
    if (!pWeapon || pWeapon->mMeshes.empty())
    {
        return;
    }
    float muzzle[3];
    WeaponMuzzlePoint(weaponModel, pWeapon, muzzle);
    // The weapon rides the hand joint's own matrix (models.vert.glsl uAttachMatrix * aPos), then the instance
    // transform: glTF's Y up becomes the level's Z up and the whole turns by the instance angle about it.
    const float c = cosf(instance.mAngle);
    const float s = sinf(instance.mAngle);
    const auto place = [&](const float* m, float out[3])
    {
        const float px = m[0] * muzzle[0] + m[4] * muzzle[1] + m[8] * muzzle[2] + m[12];
        const float py = m[1] * muzzle[0] + m[5] * muzzle[1] + m[9] * muzzle[2] + m[13];
        const float pz = m[2] * muzzle[0] + m[6] * muzzle[1] + m[10] * muzzle[2] + m[14];
        float at[3] = {px * instance.mScale, -pz * instance.mScale, py * instance.mScale};
        if (instance.mEyeTilt != 0.0f)
        {
            EyeTiltPoint(instance, at, false);
        }
        out[0] = at[0] * c + at[1] * s + instance.mX;
        out[1] = -at[0] * s + at[1] * c + instance.mY;
        out[2] = at[2] + instance.mZ;
    };
    // The barrel points down the hanging arm in every weapon model's own frame (build_weapon.py: the muzzle is the
    // model's furthest vertex along -Y, the grip at the fist), so the barrel's direction is that axis through the
    // hand's matrix — the same transform as the muzzle point, without the translation.
    const auto along = [&](const float* m, float out[3])
    {
        float dir[3] = {-m[4], m[6], -m[5]};
        if (instance.mEyeTilt != 0.0f)
        {
            EyeTiltPoint(instance, dir, true);
        }
        out[0] = dir[0] * c + dir[1] * s;
        out[1] = -dir[0] * s + dir[1] * c;
        out[2] = dir[2];
        const float len = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
        for (int i = 0; i < 3 && len > 1e-6f; i++)
        {
            out[i] /= len;
        }
    };
    MuzzleSlot* pSlot = nullptr;
    for (int i = 0; i < 64; i++)
    {
        if (sMuzzles[i].mKey == instance.mSource)
        {
            pSlot = &sMuzzles[i];
            break;
        }
    }
    if (!pSlot)
    {
        pSlot = &sMuzzles[sMuzzleNext];
        sMuzzleNext = (sMuzzleNext + 1) % 64;
        pSlot->mKey = instance.mSource;
    }
    place(handMatrix, pSlot->mP);
    pSlot->mPaired = leftMatrix != nullptr;
    if (leftMatrix)
    {
        place(leftMatrix, pSlot->mLeft);
        along(leftMatrix, pSlot->mLeftD);
    }
    along(handMatrix, pSlot->mD);
    pSlot->mBody[0] = instance.mX;
    pSlot->mBody[1] = instance.mY;
    pSlot->mEye = instance.mFirstPerson;
    pSlot->mSeq = sMuzzleSeq;
}

// What was recorded in an earlier frame, moved along with the body to where it stands now.
static void MuzzleFollow(const MuzzleSlot& slot, const float* pBodyNow, float at[3])
{
    if (pBodyNow && !slot.mEye && slot.mSeq != sMuzzleSeq)
    {
        const float dx = pBodyNow[0] - slot.mBody[0], dy = pBodyNow[1] - slot.mBody[1];
        if (dx * dx + dy * dy < 1.0f) // farther than that he was moved, he did not run
        {
            at[0] += dx;
            at[1] += dy;
        }
    }
}

bool PedMuzzle(const void* pSource, float out[3], bool left, const float* pBodyNow)
{
    if (!pSource)
    {
        return false;
    }
    for (int i = 0; i < 64; i++)
    {
        // A body not drawn for a few frames (off screen, gone) has no muzzle to give.
        if (sMuzzles[i].mKey == pSource && sMuzzleSeq - sMuzzles[i].mSeq <= 3)
        {
            const float* pAt = left && sMuzzles[i].mPaired ? sMuzzles[i].mLeft : sMuzzles[i].mP;
            out[0] = pAt[0];
            out[1] = pAt[1];
            out[2] = pAt[2];
            MuzzleFollow(sMuzzles[i], pBodyNow, out);
            return true;
        }
    }
    return false;
}

int PedMuzzleAge(const void* pSource)
{
    for (int i = 0; i < 64; i++)
    {
        if (pSource && sMuzzles[i].mKey == pSource)
        {
            return sMuzzleSeq - sMuzzles[i].mSeq;
        }
    }
    return -1;
}

bool PedMuzzleRay(const void* pSource, float outPos[3], float outDir[3], const float* pBodyNow, bool left)
{
    if (!pSource)
    {
        return false;
    }
    for (int i = 0; i < 64; i++)
    {
        if (sMuzzles[i].mKey == pSource && sMuzzleSeq - sMuzzles[i].mSeq <= 3)
        {
            left = left && sMuzzles[i].mPaired;
            for (int a = 0; a < 3; a++)
            {
                outPos[a] = left ? sMuzzles[i].mLeft[a] : sMuzzles[i].mP[a];
                outDir[a] = left ? sMuzzles[i].mLeftD[a] : sMuzzles[i].mD[a];
            }
            MuzzleFollow(sMuzzles[i], pBodyNow, outPos);
            return true;
        }
    }
    return false;
}

void Clear()
{
    sDbgUploads = 0;
    sDbgPlanMs = 0.0;
    sInstances.clear();
    sInstanceList++;
    sPoses.clear();
    sEffects.clear();
    sSpriteVerts.resize(kUnitQuadFloats);
    sParticleVerts.clear();
    // One frame is over: the muzzles recorded in it are a frame older now, and one the body was not drawn in is
    // dropped by PedMuzzle's own age check.
    sMuzzleSeq++;
}

void AddEffect(int slot, float x, float y, float z, float width, float height, float angle, const float colour[4],
               bool additive, bool flat, bool noDepth, bool glow, bool sharp, float nearer)
{
    if (slot < 0 || slot >= kEffectSlots || (sEffects.size() >= 4096u && nearer <= 0.0f))
    {
        return;
    }
    EffectQuad e;
    e.mSlot = slot;
    e.mX = x;
    e.mY = y;
    e.mZ = z;
    e.mW = width;
    e.mH = height;
    e.mAngle = angle;
    for (int i = 0; i < 4; i++)
    {
        e.mColour[i] = colour[i];
    }
    e.mAdditive = additive;
    e.mFlat = flat;
    e.mNoDepth = noDepth;
    e.mSharp = sharp;
    e.mNearer = nearer;
    e.mGlow = glow && !additive;
    e.mMuzzle = nullptr;
    e.mMuzzleLeft = false;
    sEffects.push_back(e);
}

void SetLastEffectAxis(const float axis[3], float length)
{
    if (!sEffects.empty())
    {
        memcpy(sEffects.back().mAxis, axis, sizeof(sEffects.back().mAxis));
        sEffects.back().mFull = length;
    }
}

void EffectsMadeFor(const PortPass3D::Camera* pCamera)
{
    sFxMade = pCamera != nullptr;
    if (pCamera)
    {
        const float right[3] = {pCamera->mRight.mX, pCamera->mRight.mY, pCamera->mRight.mZ};
        const float up[3] = {pCamera->mUp.mX, pCamera->mUp.mY, pCamera->mUp.mZ};
        memcpy(sFxRight, right, sizeof(right));
        memcpy(sFxUp, up, sizeof(up));
    }
}

// The angle and the length of an effect in the picture of the camera that draws it. An effect turns in the camera's own
// plane, by an angle worked out once a frame for the game's camera, which never tilts: in the eyes of a head that does, every
// streak lay across its way and every puff rolled with the head.
static void EffectInView(const EffectQuad& e, const PortPass3D::Camera& camera, float* pAngle, float* pLength)
{
    *pAngle = e.mAngle;
    *pLength = e.mW;
    const bool axis = e.mFull > 0.0f;
    if (e.mFlat || (!axis && !sFxMade))
    {
        return;
    }
    float way[3];
    const float c = cosf(e.mAngle), s = sinf(e.mAngle);
    for (int i = 0; i < 3; i++)
    {
        way[i] = axis ? e.mAxis[i] : sFxRight[i] * c + sFxUp[i] * s;
    }
    const float x = way[0] * camera.mRight.mX + way[1] * camera.mRight.mY + way[2] * camera.mRight.mZ;
    const float y = way[0] * camera.mUp.mX + way[1] * camera.mUp.mY + way[2] * camera.mUp.mZ;
    const float seen = sqrtf(x * x + y * y);
    if (seen > 1e-3f)
    {
        *pAngle = atan2f(y, x);
    }
    if (axis)
    {
        *pLength = e.mFull * (0.40f + 0.60f * seen);
    }
}

void SetLastEffectMuzzle(const void* pSource, bool left)
{
    if (!sEffects.empty())
    {
        sEffects.back().mMuzzle = pSource;
        sEffects.back().mMuzzleLeft = left;
    }
}

namespace
{
// Procedural soft particle textures (RGBA, top row first), one per effect slot: 0 smoke puff, 1 fire blob,
// 2 spark, 3 water spray, 4 explosion flash, 5 spent casing, 6 soot mark and 7 metal shard (reG2-3D: EXPLOSION
// EXTRAS, port/src/blastextras.cpp). The art is the shape and the alpha ramp; the colour comes from the quad's
// own tint.
unsigned int EffectHash(unsigned int x, unsigned int y)
{
    unsigned int h = x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float EffectNoise(float x, float y)
{
    const int ix = static_cast<int>(floorf(x));
    const int iy = static_cast<int>(floorf(y));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sy = fy * fy * (3.0f - 2.0f * fy);
    const auto h = [](int a, int b) {
        return static_cast<float>(EffectHash(static_cast<unsigned int>(a + 64), static_cast<unsigned int>(b + 64)) &
                                  0xFFFFu) / 65535.0f;
    };
    const float v0 = h(ix, iy) + (h(ix + 1, iy) - h(ix, iy)) * sx;
    const float v1 = h(ix, iy + 1) + (h(ix + 1, iy + 1) - h(ix, iy + 1)) * sx;
    return v0 + (v1 - v0) * sy;
}

void MakeEffectPixels(int slot, unsigned int* pOut, int w, int h)
{
    const auto c01 = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
    const auto h01 = [](unsigned int a, unsigned int b) {
        return static_cast<float>(EffectHash(a, b) & 0xFFFFu) / 65535.0f;
    };
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const float nx = (static_cast<float>(x) + 0.5f) / static_cast<float>(w) * 2.0f - 1.0f;
            const float ny = (static_cast<float>(y) + 0.5f) / static_cast<float>(h) * 2.0f - 1.0f;
            const float r = sqrtf(nx * nx + ny * ny);
            float a = 0.0f;
            float rgb[3] = {1.0f, 1.0f, 1.0f};
            if (slot >= PortParticles::kCrown)
            {
                PortEffectPixels::Texel(slot, nx, ny, rgb, &a);
            }
            else if (slot == 0)
            {
                // Smoke: a lumpy puff — the radial falloff broken up by slow noise, so it is not a perfect disc.
                const float n = 0.55f * EffectNoise(nx * 2.2f + 3.0f, ny * 2.2f + 7.0f) +
                                0.45f * EffectNoise(nx * 4.1f + 11.0f, ny * 4.1f + 2.0f);
                a = c01(1.0f - r * 0.95f);
                a = powf(a, 1.35f) * (0.45f + 0.75f * n);
            }
            else if (slot == 1)
            {
                // Fire: a hot core shading orange and red to the edge.
                const float t = c01(1.0f - r * 1.08f);
                // Two sizes of lumps, strong enough that quads laid over one another boil instead of making one disc.
                const float n = 0.6f * EffectNoise(nx * 3.0f + 1.0f, ny * 3.0f + 5.0f) +
                                0.4f * EffectNoise(nx * 7.0f + 13.0f, ny * 7.0f + 2.0f);
                a = c01(powf(t, 1.15f) * (0.45f + 0.95f * n));
                const float core = powf(t, 2.4f);
                rgb[0] = 1.0f;
                rgb[1] = 0.34f + 0.62f * core;
                rgb[2] = 0.04f + 0.80f * core * core;
            }
            else if (slot == 2)
            {
                a = powf(c01(1.0f - r * 1.45f), 2.4f);
            }
            else if (slot == 3)
            {
                // Water: a bright soft droplet cluster with a little internal noise.
                const float n = EffectNoise(nx * 5.0f + 9.0f, ny * 5.0f + 4.0f);
                a = powf(c01(1.0f - r * 1.02f), 1.25f) * (0.62f + 0.42f * n);
                rgb[2] = 1.0f;
            }
            else if (slot == 4)
            {
                // Flash: a bright core with six soft rays.
                const float ang = atan2f(ny, nx);
                const float rays = 0.78f + 0.22f * cosf(ang * 6.0f);
                const float t = c01(1.0f - r * 1.12f);
                a = powf(t, 1.4f) * rays;
                rgb[1] = 0.72f + 0.28f * t;
                rgb[2] = 0.35f + 0.55f * t * t;
            }
            else if (slot == 8)
            {
                // A rain streak (port/src/weather.cpp): a thin bright core that tapers to nothing at both tips, so
                // the falling quads read as drops rather than as cards.
                const float across = c01(1.0f - fabsf(nx) / 0.30f);
                const float along = c01(1.0f - ny * ny);
                a = powf(across, 1.6f) * along * along;
                rgb[0] = 0.86f;
                rgb[1] = 0.92f;
                rgb[2] = 1.0f;
            }
            else if (slot == 9)
            {
                // A raindrop's splash (port/src/weather.cpp): the ring a drop throws up when it lands, a soft thin
                // annulus. Laid flat on the street, it spreads as the quad grows.
                // Turn 1034: one thin ring, uneven around; the wide one with a second inside it read as a doughnut.
                const float ring = expf(-powf((r - 0.78f) / 0.075f, 2.0f));
                a = c01(ring) * (0.45f + 0.75f * EffectNoise(nx * 2.6f + 31.0f, ny * 2.6f + 12.0f));
                rgb[0] = 0.80f;
                rgb[1] = 0.88f;
                rgb[2] = 1.0f;
            }
            else if (slot == 10)
            {
                // A beam of light (turn 605, EmitLightShafts in frame3d.cpp): a headlight's cone seen in the air.
                // The quad is stretched to the beam's length (x) and width (y), so the shape lives in the quad's
                // own units: the throat is narrow and bright at the lamp (-x), widens along +x and fades out past
                // its middle. The glow at the lamp itself is the separate halo quad (slot 11) at the source.
                const float along = (nx + 1.0f) * 0.5f;
                const float half = 0.07f + 0.70f * along;
                const float across = ny / half;
                const float taperT = c01((1.0f - along) / 0.62f);
                const float taper = taperT * taperT * (3.0f - 2.0f * taperT);
                const float throat = c01(along / 0.05f);
                a = expf(-across * across * 1.6f) * taper * throat * (0.35f + 0.80f * expf(-along * 2.4f));
            }
            else if (slot == 11)
            {
                // A lamp's glow (turn 605): a round halo — a tight hot core inside a wide faint skirt.
                a = (expf(-r * r * 16.0f) + 0.50f * expf(-r * r * 3.2f)) * c01((1.0f - r) * 8.0f);
            }
            else if (slot == 6)
            {
                // A scorch mark (port/src/blastextras.cpp): a round blot densest in the middle, frayed into streaks
                // at the rim; the quad lying on the ground carries the soot colour in its tint.
                const float ang = atan2f(ny, nx);
                int k = static_cast<int>(floorf((ang + 3.14159265f) / 6.2831853f * 24.0f));
                k = ((k % 24) + 24) % 24;
                const float streak = 0.55f + 0.35f * h01(static_cast<unsigned int>(k) + 64u, 17u) +
                                     0.10f * h01(static_cast<unsigned int>(k + 1) + 64u, 53u);
                const float edge = r / (0.42f + 0.42f * streak);
                a = edge < 0.35f ? 0.9f : (edge < 1.0f ? 0.9f * (1.0f - (edge - 0.35f) / 0.65f) : 0.0f);
                a *= 0.75f + 0.25f * EffectNoise(nx * 4.0f + 21.0f, ny * 4.0f + 13.0f);
                a *= c01((0.96f - r) * 10.0f); // the texture's rim stays clear
            }
            else if (slot == 7)
            {
                // A shard of torn metal (port/src/blastextras.cpp): an irregular polygon of five corners, shaded
                // like a plate of sheet metal with a dark rim and a lit edge toward the light; the quad's tint is
                // the piece's own paint or dark metal.
                const int nc = 5;
                float px[5], py[5];
                for (int i = 0; i < nc; i++)
                {
                    const float fa = 6.2831853f * (static_cast<float>(i) + 0.6f * h01(97u, static_cast<unsigned int>(i))) /
                                     static_cast<float>(nc);
                    const float fr = 0.34f + 0.30f * h01(131u, static_cast<unsigned int>(i) * 7u + 3u);
                    px[i] = cosf(fa) * fr;
                    py[i] = sinf(fa) * fr;
                }
                bool in = false;
                float dmin = 9.0f;
                for (int i = 0, j = nc - 1; i < nc; j = i++)
                {
                    if ((py[i] > ny) != (py[j] > ny) && nx < (px[j] - px[i]) * (ny - py[i]) / (py[j] - py[i]) + px[i])
                    {
                        in = !in;
                    }
                    const float ex = px[j] - px[i], ey = py[j] - py[i], l2 = ex * ex + ey * ey;
                    float t = l2 > 0.0f ? ((nx - px[i]) * ex + (ny - py[i]) * ey) / l2 : 0.0f;
                    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                    const float dx = nx - (px[i] + ex * t), dy = ny - (py[i] + ey * t), d = sqrtf(dx * dx + dy * dy);
                    if (d < dmin)
                    {
                        dmin = d;
                    }
                }
                if (in)
                {
                    float shade = dmin < 0.05f ? 0.64f : 1.0f;
                    if (dmin < 0.05f && nx + ny < 0.0f)
                    {
                        shade = 1.0f; // the edge toward the light
                    }
                    shade *= 0.88f + 0.12f * EffectNoise(nx * 6.0f + 3.0f, ny * 6.0f + 8.0f);
                    rgb[0] = rgb[1] = rgb[2] = c01(shade);
                    a = 1.0f;
                }
            }
            else
            {
                // A spent casing: a capsule along x, shaded top to bottom, its mouth open and dark at the +x end.
                const float ax = fabsf(nx);
                float radius = 0.52f;
                if (ax > 0.46f)
                {
                    const float d = (ax - 0.46f) / 0.54f;
                    radius = 0.52f * sqrtf(c01(1.0f - d * d));
                }
                const float lit = 0.26f + 0.80f * sqrtf(c01(1.0f - (ny / 0.52f) * (ny / 0.52f))) - 0.38f * ny;
                float shade = c01(lit);
                if (nx > 0.70f && fabsf(ny) < 0.26f)
                {
                    shade *= 0.35f; // the open end
                }
                else if (ax > 0.86f)
                {
                    shade *= 0.80f; // the rim
                }
                rgb[0] = rgb[1] = rgb[2] = shade;
                a = c01((radius - fabsf(ny)) * 10.0f) * c01((1.0f - ax) * 24.0f);
            }
            a = c01(a);
            const unsigned int alpha = static_cast<unsigned int>(a * 255.0f + 0.5f);
            pOut[y * w + x] = (alpha << 24) | (static_cast<unsigned int>(c01(rgb[2]) * 255.0f + 0.5f) << 16) |
                              (static_cast<unsigned int>(c01(rgb[1]) * 255.0f + 0.5f) << 8) |
                              static_cast<unsigned int>(c01(rgb[0]) * 255.0f + 0.5f);
        }
    }
}

void EnsureEffectTextures(const GLFuncs& gl)
{
    const bool newPuffs = sPuffShown != sPuffVersion;
    sPuffShown = sPuffVersion;
    for (int slot = 0; slot < kEffectSlots; slot++)
    {
        const int digit = slot - PortParticles::kNumSlots;
        if (IsPuff(slot) && !(newPuffs && sPuffVersion))
        {
            continue;
        }
        if (digit >= 0 ? sEffectPixels[slot].empty() || (sEffectTex[slot] && !sDigitNew[digit]) : sEffectTex[slot] != 0 && !IsPuff(slot))
        {
            continue;
        }
        int width = 0, height = 0;
        const unsigned int* sPixels = nullptr;
        if (digit >= 0)
        {
            sPixels = sEffectPixels[slot].data();
            width = sDigitWidth[digit];
            height = sDigitHeight[digit];
            sDigitNew[digit] = false;
        }
        else
        {
            sPixels = EffectPixels(slot, &width, &height);
        }
        if (!sEffectTex[slot])
        {
            gl.glGenTextures(1, &sEffectTex[slot]);
        }
        UploadBindTexture(gl, sEffectTex[slot]);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, sPixels);
#if defined(REG2_VK3D)
        PortVkModels::RegisterTexture(sEffectTex[slot], sPixels, width, height, PortVkModels::kLinear);
#endif
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
}
} // namespace

int SetEffectDigit(int digit, const unsigned int* pPixels, int width, int height)
{
    const int slot = PortParticles::kNumSlots + digit;
    if (pPixels)
    {
        sEffectPixels[slot].assign(pPixels, pPixels + width * height);
        sDigitWidth[digit] = width;
        sDigitHeight[digit] = height;
        sDigitNew[digit] = true;
    }
    return slot;
}

void SetPuff(int puff, const unsigned int* pPixels, int size)
{
    sEffectPixels[PortParticles::kPuff + puff].assign(pPixels, pPixels + size * size);
    sPuffSize = size;
    sPuffVersion++;
}

unsigned int EffectVersion(int slot)
{
    return IsPuff(slot) ? sPuffVersion : 1u;
}

const unsigned int* EffectPixels(int slot, int* pWidth, int* pHeight)
{
    if (slot < 0 || slot >= PortParticles::kNumSlots)
    {
        return nullptr;
    }
    if (IsPuff(slot))
    {
        if (pWidth && pHeight)
        {
            *pWidth = *pHeight = sPuffSize;
        }
        return pWidth && sPuffVersion ? sEffectPixels[slot].data() : nullptr; // (the thread ahead of the level asks for no size)
    }
    // Turn 619: the classic top-down view draws a particle with this same texture (PortParticles, particles.cpp),
    // so the 2D picture and the 3D one are one description. Built on first use, independent of the GL context.
    // Any thread: the first caller for a slot works it out, another one waits for it.
    const int size = EffectSize(slot);
    std::call_once(sEffectOnce[slot], [slot, size] {
        sEffectPixels[slot].resize(static_cast<size_t>(size) * static_cast<size_t>(size));
        MakeEffectPixels(slot, sEffectPixels[slot].data(), size, size);
    });
    if (pWidth)
    {
        *pWidth = size;
    }
    if (pHeight)
    {
        *pHeight = size;
    }
    return sEffectPixels[slot].data();
}

void PrepareAhead()
{
    StartLods();
    if (!sEffectThread.mThread.joinable())
    {
        sEffectThread.mThread = std::thread([] {
            for (int slot = 0; slot < PortParticles::kNumSlots && !sEffectThread.mStop; slot++)
            {
                EffectPixels(slot, nullptr, nullptr);
            }
        });
    }
}

void FinishAhead(const GLFuncs& gl)
{
    EnsureEffectTextures(gl);
}

void Add(int model, float x, float y, float z, float scale, float angle, bool alwaysDrawn)
{
    Instance instance;
    instance.mModel = model;
    instance.mX = x;
    instance.mY = y;
    instance.mZ = z;
    instance.mScale = scale;
    instance.mAngle = angle;
    instance.mFade = 1.0f;
    instance.mAlwaysDrawn = alwaysDrawn;
    instance.mHasColours = false;
    instance.mOutfit = 0u;
    instance.mHasCarColours = false;
    instance.mSource = nullptr;
    instance.mSpriteKey = nullptr;
    instance.mSpriteShadow = true;
    instance.mHair = 0;
    instance.mBeard = 0;
    instance.mFace = 0;
    instance.mWeaponModel = -1;
    instance.mSpriteWidth = 0.0f;
    instance.mSpriteHeight = 0.0f;
    instance.mFlat = false;
    instance.mFlame = false;
    instance.mProne = false;
    instance.mPlanKey = nullptr;
    instance.mPlanWidth = 0.0f;
    instance.mPlanHeight = 0.0f;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = 0.0f;
    instance.mWeapon = 0.0f;
    instance.mWeaponPrev = 0.0f;
    instance.mWeaponBlend = 1.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    instance.mIdle = 0.0f;
    instance.mGuard = 0.0f;
    instance.mGlow = 0.0f;
    instance.mShock = 0.0f;
    instance.mSiren = false;
    instance.mLampFront = 0.0f;
    instance.mLampRear = 0.0f;
    instance.mTurretAngle = 0.0f;
    instance.mTilt[0] = 0.0f;
    instance.mTilt[1] = 0.0f;
    instance.mSprung = false;
    memset(instance.mSkyline, 0, sizeof(instance.mSkyline));
    instance.mSkyOpen[0] = instance.mSkyOpen[1] = 0.0f;
    sInstances.push_back(instance);
}

void AddPed(int model, float x, float y, float z, float scale, float angle, const float colours[11][3])
{
    Add(model, x, y, z, scale, angle);
    sInstances.back().mHasColours = true;
    memcpy(sInstances.back().mColours, colours, sizeof(sInstances.back().mColours));
}

void AddPed(int model, float x, float y, float z, float scale, float angle, const float colours[11][3],
            float walkPhase, float walkSwing)
{
    AddPed(model, x, y, z, scale, angle, colours);
    sInstances.back().mWalkPhase = walkPhase;
    sInstances.back().mWalkSwing = walkSwing;
}

void AddPed(int model, float x, float y, float z, float scale, float angle, const float colours[11][3],
            float walkPhase, float walkSwing, float jump, float vault, float weapon, float attack, int hair,
            int beard, int face, float punch, float recoil, unsigned int outfit, float smoke, float walkRun,
            int weaponModel, float idle, float guard, const void* pSource, float rest, float look, float weaponPrev, float weaponBlend)
{
    AddPed(model, x, y, z, scale, angle, colours, walkPhase, walkSwing);
    sInstances.back().mSource = pSource;
    sInstances.back().mIdle = idle;
    sInstances.back().mGuard = guard < 0.0f ? 0.0f : (guard > 1.0f ? 1.0f : guard);
    sInstances.back().mWalkRun = walkRun;
    sInstances.back().mOutfit = outfit;
    sInstances.back().mSmoke = smoke < 0.0f ? 0.0f : (smoke > 1.0f ? 1.0f : smoke);
    sInstances.back().mJump = jump > 0.0f ? jump : 0.0f;
    sInstances.back().mVault = vault < 0.0f ? 0.0f : (vault > 1.0f ? 1.0f : vault);
    sInstances.back().mWeapon = weapon;
    sInstances.back().mWeaponPrev = weaponPrev < 0.0f ? 0.0f : (weaponPrev > 4.0f ? 4.0f : weaponPrev);
    sInstances.back().mWeaponBlend = weaponBlend < 0.0f ? 0.0f : (weaponBlend > 1.0f ? 1.0f : weaponBlend);
    sInstances.back().mAttack = attack;
    sInstances.back().mRest = rest < 0.0f ? 0.0f : (rest > 1.0f ? 1.0f : rest);
    sInstances.back().mLook = look < -1.2f ? -1.2f : (look > 1.2f ? 1.2f : look);
    sInstances.back().mPunch = punch;
    sInstances.back().mRecoil = recoil;
    // Nine cuts in the ped model (ped_hair_0..8, tools/blender/build_ped.py): short crop, long, cap, buzz, afro,
    // tail, mohawk, watch cap, mop. An instance wears exactly one of them.
    sInstances.back().mHair = hair == kPedShavenHead ? hair : ((hair % kPedHairCuts) + kPedHairCuts) % kPedHairCuts;
    sInstances.back().mBeard = ((beard % 5) + 5) % 5;
    // Three face shapes (tools/blender/build_ped.py): jaw, chin, nose and mouth differ, the eyes and the hair do not.
    sInstances.back().mFace = ((face % kPedFaces) + kPedFaces) % kPedFaces;
    sInstances.back().mWeaponModel = weaponModel;
}

bool HasDoor(int model, int door)
{
    if (model >= 0 && static_cast<size_t>(model) < sModels.size())
    {
        for (const GpuMesh& mesh : sModels[static_cast<size_t>(model)].mMeshes)
        {
            if (mesh.mDoor >= 0 && (mesh.mDoor & 3) == door && !mesh.mRamp)
            {
                return true;
            }
        }
    }
    return false;
}

bool DoorHandle(int model, int door, float open, float out[3])
{
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    if (!pModel || model < 0 || static_cast<size_t>(model) >= sModels.size())
    {
        return false;
    }
    // The painted leaf: the longest of the door's meshes.
    const GpuMesh* pDoor = nullptr;
    const PortModels3D::Mesh* pLeaf = nullptr;
    for (const GpuMesh& mesh : sModels[static_cast<size_t>(model)].mMeshes)
    {
        if (mesh.mDoor < 0 || (mesh.mDoor & 3) != door || mesh.mRamp || mesh.mFold > 0.0f)
        {
            continue;
        }
        for (const auto& source : pModel->mMeshes)
        {
            if (source.mMaterial == mesh.mMaterial &&
                (!pLeaf || (source.mMax[2] - source.mMin[2]) * (source.mMax[1] - source.mMin[1]) >
                               (pLeaf->mMax[2] - pLeaf->mMin[2]) * (pLeaf->mMax[1] - pLeaf->mMin[1])))
            {
                pDoor = &mesh;
                pLeaf = &source;
            }
        }
    }
    if (!pLeaf)
    {
        return false;
    }
    const bool left = pLeaf->mMin[0] + pLeaf->mMax[0] > 0.0f;
    const float outer = left ? pLeaf->mMax[0] : pLeaf->mMin[0];
    float at[3] = {outer, pLeaf->mMin[1] + 0.72f * (pLeaf->mMax[1] - pLeaf->mMin[1]), 0.0f};
    if (pDoor->mSlide)
    {
        at[2] = (pDoor->mSlideCells > 0.0f ? pLeaf->mMin[2] + 0.03f : pLeaf->mMax[2] - 0.03f) + pDoor->mSlideCells * open;
        memcpy(out, at, sizeof(at));
        return true;
    }
    const float angle = open * pDoor->mDoorSide * pDoor->mTurn * (pDoor->mSwing > 0.0f ? pDoor->mSwing : 1.30f);
    const float c = cosf(angle), s = sinf(angle), *pHinge = pDoor->mDoorHinge;
    if (pDoor->mLift)
    {
        // By its lower edge.
        const float side = pHinge[0] < 0.0f ? -1.0f : 1.0f, x = at[0] - pHinge[0], y = pLeaf->mMin[1] + 0.03f - pHinge[1];
        out[0] = pHinge[0] + x * c - side * y * s;
        out[1] = pHinge[1] + y * c + side * x * s;
        out[2] = (pLeaf->mMin[2] + pLeaf->mMax[2]) * 0.5f;
        return true;
    }
    // The end away from the hinge.
    at[2] = fabsf(pHinge[1] - pLeaf->mMin[2]) < fabsf(pHinge[1] - pLeaf->mMax[2]) ? pLeaf->mMax[2] - 0.03f : pLeaf->mMin[2] + 0.03f;
    const float x = at[0] - pHinge[0], z = at[2] - pHinge[1];
    out[0] = pHinge[0] + x * c + z * s;
    out[1] = at[1];
    out[2] = pHinge[1] - x * s + z * c;
    return true;
}

void SetLastPhysique(int physique)
{
    if (!sInstances.empty())
    {
        sInstances.back().mPhysique = physique;
    }
}

void SetLastPedClip(const PedClipPlay& clip, bool down, float shock)
{
    if (!sInstances.empty())
    {
        sInstances.back().mClip = clip;
        sInstances.back().mProne = down;
        sInstances.back().mShock = shock;
    }
}

void SetLastBody(PortPedPhysics::Body* pBody, const PortPedPhysics::Motion& motion, float dt, int frame, bool falls,
                 PortPedPhysics::FloorAt floorAt)
{
    if (!sInstances.empty())
    {
        Instance& instance = sInstances.back();
        instance.mBody = pBody;
        instance.mMotion = motion;
        instance.mBodyDt = dt;
        instance.mBodyFrame = frame;
        instance.mFalls = falls;
        instance.mFloorAt = floorAt;
    }
}

void SetLastGather(float gather)
{
    if (!sInstances.empty())
    {
        sInstances.back().mGather = gather;
    }
}

int InstanceCount()
{
    return static_cast<int>(sInstances.size());
}

void SetLastSteering(float angle)
{
    if (!sInstances.empty())
    {
        sInstances.back().mSteering = angle;
    }
}

void SetLastBrake(float pulled)
{
    if (!sInstances.empty())
    {
        sInstances.back().mBrake = pulled;
    }
}

void SetLastGun(float pulled, bool loaded)
{
    SetGun(static_cast<int>(sInstances.size()) - 1, pulled, loaded);
}

void SetLastGauges(float speed, float health, float trip, float tubes)
{
    if (!sInstances.empty())
    {
        sInstances.back().mSpeed = speed;
        sInstances.back().mHealth = health;
        sInstances.back().mTrip = trip;
        sInstances.back().mTubes = tubes;
    }
}

namespace
{
// What the tubes show that is not the car's own: the station the radio plays and the streets round the player.
float sTubeRadio = 0.0f;
struct TubeMap
{
    const unsigned char* mPixels = nullptr;
    unsigned int mVersion = 0, mUploaded = 0;
    float mAt = 0.0f, mTo = -1.0f; // PlaceCode
    GLuint mTexture = 0;
    Uint64 mDrawn = 0; // when a tube last showed it
};
TubeMap sTubeMap;
unsigned int sTubesDrawn = 0; // TubesDrawn

// A place of the level in one number a float still holds exactly: sixteenths of a cell, twelve bits each way.
float PlaceCode(float x, float y)
{
    const auto part = [](float v) { return floorf(std::max(0.0f, std::min(255.9f, v)) * 16.0f); };
    return part(x) * 4096.0f + part(y);
}

GLuint TubeMapTexture(const GLFuncs& gl)
{
    TubeMap& map = sTubeMap;
    if (map.mPixels && map.mUploaded != map.mVersion)
    {
        const bool fresh = map.mTexture == 0;
        if (fresh)
        {
            gl.glGenTextures(1, &map.mTexture);
        }
        UploadBindTexture(gl, map.mTexture);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kTubeMapSize, kTubeMapSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, map.mPixels);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        map.mUploaded = map.mVersion;
#if defined(REG2_VK3D)
        PortVkModels::RegisterTexture(map.mTexture, map.mPixels, kTubeMapSize, kTubeMapSize, PortVkModels::kNearest);
#endif
    }
    return map.mTexture;
}
} // namespace

void SetTubeRadio(int station, float megahertz)
{
    sTubeRadio = static_cast<float>(station) * 10000.0f + floorf(megahertz * 10.0f + 0.5f);
}

unsigned int TubesOf(int model)
{
    unsigned int tubes = 0;
    if (model >= 0 && static_cast<size_t>(model) < sModels.size())
    {
        for (const GpuMesh& mesh : sModels[static_cast<size_t>(model)].mMeshes)
        {
            tubes |= mesh.mLook.mTube != 0 ? 1u << (mesh.mLook.mTube - 1) : 0u;
        }
    }
    return tubes;
}

unsigned int TubesDrawn(bool reset)
{
    const unsigned int tubes = sTubesDrawn;
    sTubesDrawn = reset ? 0u : sTubesDrawn;
    return tubes;
}

bool TubeMapThere()
{
    return sTubeMap.mVersion != 0;
}

void TubeNames(unsigned int tubes, char* pOut, size_t size)
{
    snprintf(pOut, size, "%s", tubes ? "" : "none");
    for (size_t t = 0; t < sizeof(kTubePictures) / sizeof(kTubePictures[0]); t++)
    {
        if (tubes & (1u << t))
        {
            const size_t used = strlen(pOut);
            snprintf(pOut + used, size - used, "%s%s", used ? "+" : "", kTubePictures[t] + 4); // without "crt_"
        }
    }
}

bool TubeMapShown()
{
    return sTubeMap.mDrawn != 0 && SDL_GetTicks() - sTubeMap.mDrawn < 1000;
}

void SetTubeMap(const unsigned char* pPixels, unsigned int version, float x, float y, const float* pTarget)
{
    static const unsigned char sNone[kTubeMapSize * kTubeMapSize * 4] = {};
    sTubeMap.mPixels = pPixels ? pPixels : sNone;
    sTubeMap.mVersion = version;
    sTubeMap.mAt = PlaceCode(x, y);
    sTubeMap.mTo = pTarget ? PlaceCode(pTarget[0], pTarget[1]) : -1.0f;
}

// A turn in the model's own axes: about `n`, through `c`.
static void TurnMatrix(const float n[3], const float c[3], float angle, float out[16])
{
    const float cs = cosf(angle), sn = sinf(angle), k = 1.0f - cs;
    const float r[3][3] = {{cs + n[0] * n[0] * k, n[0] * n[1] * k - n[2] * sn, n[0] * n[2] * k + n[1] * sn},
                           {n[1] * n[0] * k + n[2] * sn, cs + n[1] * n[1] * k, n[1] * n[2] * k - n[0] * sn},
                           {n[2] * n[0] * k - n[1] * sn, n[2] * n[1] * k + n[0] * sn, cs + n[2] * n[2] * k}};
    for (int row = 0; row < 3; row++)
    {
        for (int col = 0; col < 3; col++)
        {
            out[col * 4 + row] = r[row][col];
        }
        out[row * 4 + 3] = 0.0f;
        out[12 + row] = c[row] - (r[row][0] * c[0] + r[row][1] * c[1] + r[row][2] * c[2]);
    }
    out[15] = 1.0f;
}

// The steering wheel's turn: about its column, through its centre. The driver sits at +x (the car's left) and the axis points
// at him, so a turn to the left goes round it backwards.
static void SteeringMatrix(const PortModels3D::Model& model, float angle, float out[16])
{
    TurnMatrix(model.mSteeringAxis, model.mSteeringWheel, -angle, out);
}

// A live needle's turn. The dials' top speed is above what any car does, and the needle of a wreck lies at its start.
const float kDialKmh = 140.0f;
static float DialShare(const Instance& instance, int dial)
{
    const float share = dial == 1 ? instance.mSpeed / kDialKmh : 0.08f + 0.80f * instance.mHealth;
    return share < 0.0f ? 0.0f : (share > 1.0f ? 1.0f : share);
}

static void DialMatrix(const PortModels3D::Model& model, const Instance& instance, int dial, float out[16])
{
    TurnMatrix(model.mDialAxis, model.mDials[dial - 1], model.mDialTurn * DialShare(instance, dial), out);
}

// A lever, pulled: its end comes up and back about the pin across the car. The handbrake's (1) or the one that fires the tank's gun (2).
static void LeverMatrix(const PortModels3D::Model& model, const Instance& instance, int lever, float out[16])
{
    const float a = lever == 2 ? model.mFireTurn * instance.mFire : model.mBrakeTurn * instance.mBrake, cs = cosf(a), sn = sinf(a);
    const float* pPin = lever == 2 ? model.mFirePin : model.mBrakePin;
    const float y = pPin[1], z = pPin[2];
    const float m[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, cs, sn, 0.0f, 0.0f, -sn, cs, 0.0f,
                         0.0f, y - (cs * y - sn * z), z - (sn * y + cs * z), 1.0f};
    memcpy(out, m, sizeof(m));
}

void SetLastRider(int host)
{
    if (!sInstances.empty())
    {
        sInstances.back().mHost = host;
    }
}

void AddObject(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
               float glow)
{
    Add(model, x, y, z, scale, angle);
    sInstances.back().mGlow = glow < 0.0f ? 0.0f : (glow > 1.0f ? 1.0f : glow);
    sInstances.back().mHasColours = true;
    for (int i = 0; i < 11; i++)
    {
        for (int c = 0; c < 3; c++)
        {
            sInstances.back().mColours[i][c] = i < 4 ? colours[i][c] : 0.7f;
        }
    }
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3])
{
    Add(model, x, y, z, scale, angle);
    sInstances.back().mHasCarColours = true;
    memcpy(sInstances.back().mCarColours, colours, sizeof(sInstances.back().mCarColours));
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3],
            const void* pTexture)
{
    AddCar(model, x, y, z, scale, angle, colours);
    sInstances.back().mPlanKey = pTexture;
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3],
            const void* pTexture, float damage)
{
    AddCar(model, x, y, z, scale, angle, colours, pTexture);
    sInstances.back().mDamage = damage < 0.0f ? 0.0f : (damage > 1.0f ? 1.0f : damage);
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3],
            const void* pTexture, float damage, unsigned int damageBits)
{
    AddCar(model, x, y, z, scale, angle, colours, pTexture, damage);
    sInstances.back().mDamageBits = damageBits;
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[9][3],
            const void* pTexture, float damage, unsigned int damageBits, float planWidth, float planHeight,
            const float* pDoors, bool siren, float turret, float lampFront, float lampRear, float wreck)
{
    AddCar(model, x, y, z, scale, angle, colours, pTexture, damage, damageBits);
    sInstances.back().mPlanWidth = planWidth;
    sInstances.back().mWreck = wreck < 0.0f ? 0.0f : (wreck > 1.0f ? 1.0f : wreck);
    sInstances.back().mPlanHeight = planHeight;
    sInstances.back().mSiren = siren;
    sInstances.back().mTurretAngle = turret;
    sInstances.back().mLampFront = lampFront;
    sInstances.back().mLampRear = lampRear;
    if (pDoors)
    {
        for (int d = 0; d < 4; d++)
        {
            const float open = pDoors[d];
            sInstances.back().mDoors[d] = open < 0.0f ? 0.0f : (open > 1.0f ? 1.0f : open);
        }
    }
}

void AddCarTilt(float pitch, float roll)
{
    if (sInstances.empty())
    {
        return;
    }
    sInstances.back().mTilt[0] = pitch;
    sInstances.back().mTilt[1] = roll;
}

void SetLastSuspension(float wheelPitch, float wheelRoll, float heave)
{
    if (sInstances.empty())
    {
        return;
    }
    sInstances.back().mWheelTilt[0] = wheelPitch;
    sInstances.back().mWheelTilt[1] = wheelRoll;
    sInstances.back().mHeave = heave;
    sInstances.back().mSprung = true;
}

void SetLastSurroundings(const float skyline[8], float skyOpen, float roof)
{
    if (!sInstances.empty())
    {
        memcpy(sInstances.back().mSkyline, skyline, sizeof(sInstances.back().mSkyline));
        sInstances.back().mSkyOpen[0] = skyOpen + 0.01f; // 0 is "not known" in the shader
        sInstances.back().mSkyOpen[1] = roof;
    }
}

void SetLastEmblem(const void* pTexture)
{
    if (!sInstances.empty())
    {
        sInstances.back().mEmblemKey = pTexture;
    }
}

static const PortModels3D::Mesh* EmblemMesh(int model)
{
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    if (pModel && pModel->mKind == 0)
    {
        for (const PortModels3D::Mesh& mesh : pModel->mMeshes)
        {
            if (mesh.mMaterial >= 0 && static_cast<size_t>(mesh.mMaterial) < pModel->mMaterials.size() &&
                strcmp(pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName, "car_emblem") == 0)
            {
                return &mesh;
            }
        }
    }
    return nullptr;
}

bool HasEmblem(int model)
{
    return EmblemMesh(model) != nullptr;
}

void SetLastFade(float fade)
{
    if (sInstances.empty())
    {
        return;
    }
    sInstances.back().mFade = fade < 0.0f ? 0.0f : (fade > 1.0f ? 1.0f : fade);
}

// The first-person body's eyes this frame, from the instance's own place in the level's axes (EyeHeadOffset).
static float sEyeHead[3];
// How far under the eye the first-person body's head and chest are folded to (model units; REG2_3D_FPFOLD).
static float sFoldDrop = getenv("REG2_3D_FPFOLD") ? static_cast<float>(atof(getenv("REG2_3D_FPFOLD"))) : 0.10f;
static bool sEyeHeadNew;

void SetLastFadeKey(const void* pKey)
{
    if (sInstances.empty())
    {
        return;
    }
    sInstances.back().mFadeKey = pKey;
    sInstances.back().mSmoothFade = 1.0f;
    sInstances.back().mGhost = false;
}

void SetLastEyeFade(float fade)
{
    if (!sInstances.empty())
    {
        sInstances.back().mEyeFade = fade;
    }
}

static bool sNearSolid;
void SetNearSolid(bool on)
{
    sNearSolid = on;
}

void SetLastEyeHidden()
{
    if (!sInstances.empty())
    {
        sInstances.back().mEyeHidden = true;
    }
}

bool EyeHeadOffset(float out[3])
{
    if (!sEyeHeadNew)
    {
        return false;
    }
    sEyeHeadNew = false;
    memcpy(out, sEyeHead, sizeof(sEyeHead));
    return true;
}

// glDepthRangef (OpenGL ES, OpenGL 4.1) or glDepthRange, whichever the context has; neither is in GLFuncs.
static void SetDepthSliver(bool on)
{
    static bool sOn = false;
    static bool sLooked = false;
    static void (*sRangeF)(float, float) = nullptr;
    static void (*sRangeD)(double, double) = nullptr;
    if (on == sOn)
    {
        return;
    }
    if (!sLooked)
    {
        sLooked = true;
        if (!getenv("REG2_3D_FPNOSQUASH"))
        {
            sRangeF = reinterpret_cast<void (*)(float, float)>(SDL_GL_GetProcAddress("glDepthRangef"));
            if (!sRangeF)
            {
                sRangeD = reinterpret_cast<void (*)(double, double)>(SDL_GL_GetProcAddress("glDepthRange"));
            }
        }
    }
    sOn = on;
    if (sRangeF)
    {
        sRangeF(0.0f, on ? 0.03f : 1.0f);
    }
    else if (sRangeD)
    {
        sRangeD(0.0, on ? 0.03 : 1.0);
    }
}

void SetLastEyeTilt(float pitch)
{
    if (!sInstances.empty())
    {
        sInstances.back().mEyeTilt = pitch;
        sInstances.back().mFirstPerson = true;
    }
}

void SetLastEyeHold(float hold, const float off[3])
{
    if (!sInstances.empty())
    {
        sInstances.back().mEyeHold = hold;
        memcpy(sInstances.back().mEyeOff, off, sizeof(sInstances.back().mEyeOff));
    }
}

void TurnEyeBody(float yaw, float tilt, const float move[3], const float turn[3], const float* moveLeft, const float* turnLeft)
{
    for (Instance& instance : sInstances)
    {
        if (instance.mNoHead && instance.mEyeHold > 0.0f)
        {
            instance.mAngle += remainderf(yaw - instance.mAngle, 6.2831853f) * instance.mEyeHold;
            instance.mEyeTilt = tilt;
            memcpy(instance.mEyeSwing, move, 3 * sizeof(float));
            memcpy(instance.mEyeSwing + 3, turn, 3 * sizeof(float));
            memcpy(instance.mEyeSwingLeft, moveLeft ? moveLeft : move, 3 * sizeof(float));
            memcpy(instance.mEyeSwingLeft + 3, turnLeft ? turnLeft : turn, 3 * sizeof(float));
        }
    }
}

void SetLastSights(float share)
{
    if (!sInstances.empty())
    {
        sInstances.back().mSights = share;
    }
}

int MovingBoxes(const float eye[3], float (*pRows)[4], int maxBoxes, float* pOnLens)
{
    struct Place
    {
        float mAt[3], mAngle;
        unsigned int mSeen;
    };
    static std::unordered_map<const void*, Place> sPlaces;
    static unsigned int sSeen;
    sSeen++;
    *pOnLens = 0.0f;
    struct Mover
    {
        float mFar;
        float mRows[4][4];
    };
    static std::vector<Mover> sMovers;
    sMovers.clear();
    for (const Instance& instance : sInstances)
    {
        const void* pKey = instance.mFadeKey ? instance.mFadeKey : instance.mSource;
        if (!pKey || instance.mShadowOnly || instance.mSpriteKey || instance.mModel < 0 ||
            instance.mModel >= static_cast<int>(sModels.size()))
        {
            continue;
        }
        if (instance.mFirstPerson && !instance.mEyeInside)
        {
            *pOnLens = 0.2f; // his arms and the gun: they ride with the camera
        }
        const float at[3] = {instance.mX, instance.mY, instance.mZ};
        const auto found = sPlaces.find(pKey);
        const bool known = found != sPlaces.end() && found->second.mSeen + 1 == sSeen;
        Place before = known ? found->second : Place{{at[0], at[1], at[2]}, instance.mAngle, 0};
        sPlaces[pKey] = {{at[0], at[1], at[2]}, instance.mAngle, sSeen};
        const float dx = at[0] - before.mAt[0], dy = at[1] - before.mAt[1], dz = at[2] - before.mAt[2];
        const float turned = fabsf(remainderf(instance.mAngle - before.mAngle, 6.2831853f));
        if (dx * dx + dy * dy + dz * dz > 1.0f || dx * dx + dy * dy + dz * dz + turned * turned < 1e-9f)
        {
            continue; // standing, or put somewhere else
        }
        const GpuModel& model = sModels[static_cast<size_t>(instance.mModel)];
        const float scale = instance.mScale, slack = model.mHasCabin ? 0.03f : 0.05f;
        const float side = model.mCenter[0] * scale, along = -model.mCenter[2] * scale, up = model.mCenter[1] * scale;
        const auto middle = [&](const float from[3], float angle, float out[3]) {
            const float c = cosf(angle), s = sinf(angle);
            out[0] = from[0] + side * c + along * s;
            out[1] = from[1] - side * s + along * c;
            out[2] = from[2] + up;
        };
        Mover mover;
        middle(at, instance.mAngle, mover.mRows[0]);
        middle(before.mAt, before.mAngle, mover.mRows[1]);
        mover.mRows[0][3] = model.mHalf[0] * scale + slack;
        mover.mRows[1][3] = model.mHalf[2] * scale + slack;
        if (instance.mSource) // a body's arms and legs swing out of the box it was built in
        {
            mover.mRows[0][3] = mover.mRows[1][3] = std::max(std::max(mover.mRows[0][3], mover.mRows[1][3]), 0.16f);
        }
        mover.mRows[2][0] = cosf(instance.mAngle);
        mover.mRows[2][1] = sinf(instance.mAngle);
        mover.mRows[2][2] = cosf(before.mAngle);
        mover.mRows[2][3] = sinf(before.mAngle);
        // The road right under it stays the road's.
        mover.mRows[3][0] = model.mHalf[1] * scale - 0.004f;
        mover.mRows[3][1] = mover.mRows[3][2] = mover.mRows[3][3] = 0.0f;
        const float ex = mover.mRows[0][0] - eye[0], ey = mover.mRows[0][1] - eye[1], ez = mover.mRows[0][2] - eye[2];
        mover.mFar = ex * ex + ey * ey + ez * ez;
        sMovers.push_back(mover);
    }
    for (auto it = sPlaces.begin(); it != sPlaces.end();)
    {
        it = it->second.mSeen == sSeen ? std::next(it) : sPlaces.erase(it);
    }
    std::sort(sMovers.begin(), sMovers.end(), [](const Mover& a, const Mover& b) { return a.mFar < b.mFar; });
    const int count = std::min(maxBoxes, static_cast<int>(sMovers.size()));
    for (int i = 0; i < count; i++)
    {
        memcpy(pRows[i * 4], sMovers[static_cast<size_t>(i)].mRows, sizeof(sMovers[0].mRows));
    }
    return count;
}

void SetLastAimPitch(float pitch)
{
    if (!sInstances.empty())
    {
        sInstances.back().mAimPitch = pitch;
    }
}

// The first-person holds, set from screenshots:
//  0..2  something to throw, carried: the upper arm's swing forward, its roll out, the elbow's fold
//  3..5  the body against the eye with something to throw: back, up, right (cells)
//  6..8  the body against the eye with the fists up: back, up, right (cells)
//  12    how far the body stands back from the eye when he looks straight down (cells)
//  13    and how much farther with a gun in the hands, whose aim leans the chest forward
float FpTune(int index)
{
    static float sValues[16] = {0.95f, 0.30f, 1.45f, 0.0f, -0.03f, 0.0f, 0.03f, 0.08f, 0.0f, 0.0f, 0.0f, 0.0f, 0.03f, 0.05f, 0.0f, 0.0f};
    static const bool sLive = getenv("REG2_3D_FPLIVE") != nullptr;
    static int sRead = 0;
    if (sLive || !sRead)
    {
        static std::string sLast;
        const char* pValues = getenv("REG2_3D_FPT");
        if (pValues && sLast != pValues)
        {
            sLast = pValues;
            int at = 0;
            for (const char* p = pValues; *p && at < 16; at++)
            {
                char* pEnd = nullptr;
                const float value = strtof(p, &pEnd);
                if (pEnd == p)
                {
                    break;
                }
                // "_" keeps the built-in number
                sValues[at] = value;
                p = *pEnd == ',' ? pEnd + 1 : pEnd;
            }
        }
        sRead = 1;
    }
    return index >= 0 && index < 16 ? sValues[index] : 0.0f;
}

// A point of the first-person body, in the body's own scaled axes (x across, y ahead, z up), leant with the body
// about its eyes (Instance::mEyeTilt; sEyeHead is where the eyes are, in the level's axes from the body's place).
static void EyeTiltPoint(const Instance& instance, float p[3], bool direction)
{
    const float ct = cosf(instance.mEyeTilt), st = sinf(instance.mEyeTilt);
    const float y = p[1] * ct - p[2] * st, z = p[1] * st + p[2] * ct;
    p[1] = y;
    p[2] = z;
    if (!direction)
    {
        const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
        // Turn 1031: about the camera itself, which the body is drawn a little off from (frame3d.cpp fpX..fpZ): about the
        // body's own eyes a pistol slid out of the picture's lower edge with a look down.
        float eye[3] = {sEyeHead[0], sEyeHead[1], sEyeHead[2]};
        const PortPass3D::Camera& camera = PortPass3D::GetCamera();
        if (camera.mValid)
        {
            const float at[3] = {camera.mEye.mX - instance.mX, camera.mEye.mY - instance.mY, camera.mEye.mZ - instance.mZ};
            if (at[0] * at[0] + at[1] * at[1] < 0.25f)
            {
                memcpy(eye, at, sizeof(eye));
            }
        }
        const float ey = eye[0] * s + eye[1] * c, ez = eye[2];
        p[1] += ey - (ey * ct - ez * st);
        p[2] += ez - (ey * st + ez * ct);
    }
}

void SetLastNoHead()
{
    if (!sInstances.empty())
    {
        sInstances.back().mNoHead = true;
    }
}

static OwnBody sOwnBody;

bool SetOwnBody(const OwnBody& body)
{
    for (size_t i = sInstances.size(); i-- > 0;)
    {
        Instance& instance = sInstances[i];
        if (!instance.mNoHead)
        {
            continue;
        }
        sOwnBody = body;
        instance.mOwnHands = body.mHand[0].mOn || body.mHand[1].mOn;
        instance.mOutfit &= ~static_cast<unsigned int>(kPedWatch); // the HUD is on that wrist
        instance.mPose = -1;
        instance.mPoseKey = 0;
        instance.mEyeTilt = 0.0f;
        instance.mFirstPerson = false;
        if (body.mPlace)
        {
            instance.mX = body.mX;
            instance.mY = body.mY;
            instance.mZ -= body.mSink;
            instance.mAngle = body.mAngle;
        }
        return true;
    }
    return false;
}

void SetSteering(int instance, float angle)
{
    if (instance >= 0 && static_cast<size_t>(instance) < sInstances.size())
    {
        sInstances[static_cast<size_t>(instance)].mSteering = angle;
    }
}

void SetBrake(int instance, float pulled)
{
    if (instance >= 0 && static_cast<size_t>(instance) < sInstances.size())
    {
        sInstances[static_cast<size_t>(instance)].mBrake = pulled;
    }
}

void SetGun(int instance, float pulled, bool loaded)
{
    if (instance >= 0 && static_cast<size_t>(instance) < sInstances.size())
    {
        sInstances[static_cast<size_t>(instance)].mFire = pulled;
        sInstances[static_cast<size_t>(instance)].mLoaded = loaded;
    }
}

void SetEyeInside(int instance)
{
    if (instance >= 0 && static_cast<size_t>(instance) < sInstances.size())
    {
        sInstances[static_cast<size_t>(instance)].mEyeInside = true;
    }
}

void UpdateModelFades(float dt)
{
    static const float sSeconds = [] {
        const char* pFade = getenv("REG2_3D_MODELFADE");
        if (!pFade || !*pFade)
        {
            return 0.35f;
        }
        const float value = static_cast<float>(atof(pFade));
        return value > 0.0f ? value : 0.0f;
    }();
    if (sSeconds <= 0.0001f)
    {
        sModelFades.clear();
        return;
    }
    if (dt <= 0.0f || dt > 0.25f)
    {
        dt = 1.0f / 60.0f;
    }
    const float step = dt / sSeconds;
    static const bool sFadeDbg = getenv("REG2_3D_MODELFADEBG") != nullptr;
    static int sFadeDbgLogged;
    sModelFadeFrame++;
    const unsigned int frame = sModelFadeFrame;
    const size_t count = sInstances.size();
    for (size_t i = 0; i < count; i++)
    {
        Instance& instance = sInstances[i];
        if (!instance.mFadeKey)
        {
            continue;
        }
        std::map<const void*, ModelFadeRecord>::iterator it = sModelFades.find(instance.mFadeKey);
        if (it == sModelFades.end())
        {
            ModelFadeRecord record;
            record.mInstance = instance;
            record.mInstance.mSmoothFade = 1.0f;
            record.mInstance.mGhost = false;
            record.mAlpha = sModelFadesReset ? 1.0f : 0.0f;
            record.mLastSeen = frame;
            it = sModelFades.emplace(instance.mFadeKey, record).first;
            if (sFadeDbg && sFadeDbgLogged < 4096)
            {
                sFadeDbgLogged++;
                fprintf(stderr, "[modelfade] f%d in %p model %d at %.2f %.2f\n", sModelFadeFrame, instance.mFadeKey,
                        instance.mModel, instance.mX, instance.mY);
            }
        }
        else
        {
            ModelFadeRecord& record = it->second;
            if (record.mLastSeen + 1 != frame)
            {
                if (getenv("REG2_3D_DUPDBG") && record.mLastSeen != frame)
                {
                    // The model was missing for at least one frame and came back (the game's sprite left the world
                    // and returned, or its view box dropped it for a frame). A sprite handed in twice in one frame
                    // is not a gap and is reported by HideSprite's own [dupdbg] line.
                    fprintf(stderr, "[dupdbg] key %p model %d back after %u frames at %.2f %.2f\n", instance.mFadeKey,
                            instance.mModel, frame - record.mLastSeen - 1u, instance.mX, instance.mY);
                }
                // Back after at least one frame away: the same model at the same spot is the same object coming
                // back, while a different model or a far spot is a new object that reused the freed sprite (or the
                // level warped): let it dissolve in from nothing instead of inheriting the old fade.
                const float dx = record.mInstance.mX - instance.mX;
                const float dy = record.mInstance.mY - instance.mY;
                const float dz = record.mInstance.mZ - instance.mZ;
                if (record.mInstance.mModel != instance.mModel || dx * dx + dy * dy + dz * dz > 16.0f)
                {
                    record.mAlpha = 0.0f;
                }
            }
            record.mInstance = instance;
            record.mInstance.mSmoothFade = 1.0f;
            record.mInstance.mGhost = false;
            record.mLastSeen = frame;
        }
        ModelFadeRecord& record = it->second;
        record.mAlpha += step;
        if (record.mAlpha > 1.0f)
        {
            record.mAlpha = 1.0f;
        }
        const float a = record.mAlpha;
        instance.mSmoothFade = a * a * (3.0f - 2.0f * a);
    }
    sModelFadesReset = false;
    // Models the game no longer hands in: fade their last pose out, then forget them.
    for (std::map<const void*, ModelFadeRecord>::iterator it = sModelFades.begin(); it != sModelFades.end();)
    {
        ModelFadeRecord& record = it->second;
        if (record.mLastSeen == frame)
        {
            ++it;
            continue;
        }
        record.mAlpha -= step;
        if (record.mAlpha <= 0.0f)
        {
            if (sFadeDbg && sFadeDbgLogged < 4096)
            {
                sFadeDbgLogged++;
                fprintf(stderr, "[modelfade] f%d out %p model %d at %.2f %.2f\n", sModelFadeFrame, it->first,
                        record.mInstance.mModel, record.mInstance.mX, record.mInstance.mY);
            }
            it = sModelFades.erase(it);
            continue;
        }
        if (getenv("REG2_3D_DUPDBG") && record.mLastSeen + 1 == frame)
        {
            // The first frame the game no longer hands this model in (its sprite left the world, or the game's own
            // view box dropped it): a ghost copy fades out here for REG2_3D_MODELFADE seconds (turn 615).
            fprintf(stderr, "[dupdbg] key %p model %d gone at %.2f %.2f z %.2f\n", it->first,
                    record.mInstance.mModel, record.mInstance.mX, record.mInstance.mY, record.mInstance.mZ);
        }
        Instance ghost = record.mInstance;
        ghost.mFadeKey = nullptr;
        ghost.mSource = nullptr;
        ghost.mGhost = true;
        const float a = record.mAlpha;
        ghost.mSmoothFade = a * a * (3.0f - 2.0f * a);
        sInstances.push_back(ghost);
        ++it;
    }
}

void ResetModelFades()
{
    sModelFades.clear();
    sModelFadesReset = true;
}

void SetLastShadowOnly(bool on)
{
    if (sInstances.empty())
    {
        return;
    }
    sInstances.back().mShadowOnly = on;
}

void SetLastSunLift(float lift)
{
    if (sInstances.empty())
    {
        return;
    }
    sInstances.back().mSunLift = lift > 0.0f ? lift : 0.0f;
}

void LayLastSprite()
{
    if (sInstances.empty())
    {
        return;
    }
    Instance& last = sInstances.back();
    last.mFlat = true;
    last.mZ += 0.02f - last.mSpriteHeight * 0.5f; // AddSprite stood it on its lower edge
}
void SetLastDepthZ(float z)
{
    if (sInstances.empty())
    {
        return;
    }
    sInstances.back().mDepthZ = z > 0.0f ? z : 0.0f;
}

void SetLastMark()
{
    if (!sInstances.empty())
    {
        sInstances.back().mMark = true;
    }
}

void SetLastUnlitCard(bool on)
{
    if (sInstances.empty())
    {
        return;
    }
    sInstances.back().mUnlitCard = on;
}

void SetSpriteLoader(SpriteLoader pLoader)
{
    sSpriteLoader = pLoader;
}

void SetSpritesInsteadOfModels(bool on)
{
    sSpritesInstead = on;
}

bool SpritesInsteadOfModels()
{
    return sSpritesInstead;
}

void SetTopDownSprites(bool on)
{
    sTopDownSprites = on;
}

void AddSprite(const void* pTexture, float x, float y, float z, float width, float height, float angle,
               bool castsShadow)
{
    Instance instance = {};
    instance.mModel = -1;
    instance.mSource = nullptr;
    instance.mX = x;
    instance.mY = y;
    instance.mZ = z + height * 0.5f;
    instance.mScale = 1.0f;
    instance.mAngle = angle;
    instance.mFade = 1.0f;
    instance.mHasColours = false;
    instance.mHasCarColours = false;
    instance.mSpriteKey = pTexture;
    instance.mSpriteWidth = width;
    instance.mSpriteHeight = height;
    instance.mSpriteShadow = castsShadow;
    instance.mFlat = false;
    instance.mFlame = false;
    instance.mProne = false;
    instance.mPlanKey = nullptr;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = 0.0f;
    instance.mWeapon = 0.0f;
    instance.mWeaponPrev = 0.0f;
    instance.mWeaponBlend = 1.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    sInstances.push_back(instance);
}

void AddFlatSprite(const void* pTexture, float x, float y, float z, float width, float height, float angle,
                   bool castsShadow)
{
    Instance instance = {};
    instance.mModel = -1;
    instance.mSource = nullptr;
    instance.mX = x;
    instance.mY = y;
    // A hair above the floor: flat on it, the decal would fight the ground for the same pixels.
    instance.mZ = z + 0.02f;
    instance.mScale = 1.0f;
    instance.mAngle = angle;
    instance.mFade = 1.0f;
    instance.mHasColours = false;
    instance.mHasCarColours = false;
    instance.mSpriteKey = pTexture;
    instance.mSpriteWidth = width;
    instance.mSpriteHeight = height;
    instance.mSpriteShadow = castsShadow;
    instance.mFlat = true;
    instance.mFlame = false;
    instance.mProne = false;
    instance.mPlanKey = nullptr;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = 0.0f;
    instance.mWeapon = 0.0f;
    instance.mWeaponPrev = 0.0f;
    instance.mWeaponBlend = 1.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    sInstances.push_back(instance);
}

void AddFlatQuad(const void* pTexture, const float corners[4][4], float z, float alpha, float sunLift, float depthZ)
{
    const Instance* pLast = sInstances.empty() ? nullptr : &sInstances.back();
    if (!pLast || !pLast->mFirstVert || pLast->mSpriteKey != pTexture || pLast->mZ != z + 0.02f ||
        pLast->mFade != alpha || pLast->mSunLift != sunLift || pLast->mDepthZ != depthZ)
    {
        AddFlatSprite(pTexture, corners[0][0], corners[0][1], z, 1.0f, 1.0f, 0.0f);
        Instance& card = sInstances.back();
        card.mFirstVert = static_cast<int>(sSpriteVerts.size() / 4);
        card.mNumVerts = 0;
        card.mFade = alpha;
        card.mSunLift = sunLift;
        card.mDepthZ = depthZ;
    }
    Instance& card = sInstances.back();
    for (int corner : {0, 1, 2, 0, 2, 3})
    {
        const float* pCorner = corners[corner];
        // The card's own y goes up the map.
        const float vert[4] = {pCorner[0] - card.mX, card.mY - pCorner[1], pCorner[2], pCorner[3]};
        sSpriteVerts.insert(sSpriteVerts.end(), vert, vert + 4);
    }
    card.mNumVerts += 6;
}

void DropSprite(const void* pTexture)
{
    for (size_t i = sInstances.size(); i-- > 0;)
    {
        if (sInstances[i].mSpriteKey == pTexture)
        {
            sInstances.erase(sInstances.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
    }
}

const std::vector<float>& SpriteVerts()
{
    return sSpriteVerts;
}

const std::vector<PortParticles3D::Vertex>& ParticleVerts()
{
    return sParticleVerts;
}

void AddRoofSprite(const void* pTexture, float x, float y, float z, float width, float height, float angle)
{
    Instance instance = {};
    instance.mModel = -1;
    instance.mSource = nullptr;
    instance.mX = x;
    instance.mY = y;
    // The caller has already lifted the roof surface by a few millimetres.
    instance.mZ = z;
    instance.mScale = 1.0f;
    instance.mAngle = angle;
    instance.mFade = 1.0f;
    instance.mHasColours = false;
    instance.mHasCarColours = false;
    instance.mSpriteKey = pTexture;
    instance.mSpriteWidth = width;
    instance.mSpriteHeight = height;
    instance.mSpriteShadow = false;
    instance.mFlat = true;
    instance.mFlame = false;
    instance.mProne = false;
    instance.mPlanKey = nullptr;
    instance.mPlanWidth = 0.0f;
    instance.mPlanHeight = 0.0f;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = 0.0f;
    instance.mWeapon = 0.0f;
    instance.mWeaponPrev = 0.0f;
    instance.mWeaponBlend = 1.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    instance.mGlow = 0.0f;
    instance.mBeard = 0;
    instance.mFace = 0;
    sInstances.push_back(instance);
}

void AddFlame(const void* pTexture, float x, float y, float z, float width, float height, float angle, bool flat)
{
    Instance instance = {};
    instance.mModel = -1;
    instance.mSource = nullptr;
    instance.mX = x;
    instance.mY = y;
    instance.mZ = flat ? z : z + height * 0.5f;
    instance.mScale = 1.0f;
    instance.mAngle = angle;
    instance.mFade = 1.0f;
    instance.mHasColours = false;
    instance.mHasCarColours = false;
    instance.mSpriteKey = pTexture;
    instance.mSpriteWidth = width;
    instance.mSpriteHeight = height;
    instance.mSpriteShadow = false;
    instance.mFlat = flat;
    instance.mFlame = true;
    instance.mProne = false;
    instance.mPlanKey = nullptr;
    instance.mPlanWidth = 0.0f;
    instance.mPlanHeight = 0.0f;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = 0.0f;
    instance.mWeapon = 0.0f;
    instance.mWeaponPrev = 0.0f;
    instance.mWeaponBlend = 1.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    instance.mGlow = 0.0f;
    instance.mBeard = 0;
    instance.mFace = 0;
    sInstances.push_back(instance);
}

int DbgUploads()
{
    return sDbgUploads;
}

double DbgPlanMs()
{
    return sDbgPlanMs;
}

// Turn 797: the sprite cache's memory, for the REG2_3D_MEM line (debug3d.cpp). The per-sprite sources are the big
// part: every sprite the session met keeps its art, its lacquer copy and the rim / end / class strips for good.
void SpriteMemoryStats(SpriteMemory* pOut)
{
    if (!pOut)
    {
        return;
    }
    memset(pOut, 0, sizeof(SpriteMemory));
    pOut->mEntries = static_cast<int>(sSpriteTextures.size());
    for (size_t i = 0; i < sSpriteTextures.size(); i++)
    {
        const SpriteTex& e = sSpriteTextures[i];
        pOut->mSource += (e.mSource.capacity() + e.mPaintSource.capacity()) * sizeof(unsigned int);
        pOut->mStrips += (e.mRimSource.capacity() + e.mEndSource.capacity() + e.mClassSource.capacity()) *
                         sizeof(unsigned int);
        pOut->mTextures += (e.mId ? 1 : 0) + (e.mCrispId ? 1 : 0) + (e.mRimId ? 1 : 0) + (e.mEndId ? 1 : 0) +
                           (e.mClassId ? 1 : 0) + (e.mSheetId ? 1 : 0);
    }
}

int Count()
{
    return static_cast<int>(sInstances.size());
}

int CarCount()
{
    int count = 0;
    for (size_t i = 0; i < sInstances.size(); i++)
    {
        if (sInstances[i].mHasCarColours && !sInstances[i].mSpriteKey)
        {
            count++;
        }
    }
    return count;
}

// A standing man's weight: it rests on one leg for some seconds and goes over to the other (-1 .. 1).
static float IdleShift(float idle)
{
    const float s = sinf(idle * 0.52f) + 0.35f * sinf(idle * 0.31f + 1.3f);
    return tanhf(1.9f * s);
}

// On the way into a car or out of it: in the middle of its metal, before some of it and behind the rest.
static bool AtCarDoor(const PedClipPlay& clip)
{
    return clip.mClip == PedClips::kEnterDoor || clip.mClip == PedClips::kEnterSeat || clip.mClip == PedClips::kCarjack ||
           clip.mClip == PedClips::kExit || clip.mClip == PedClips::kRide || clip.mClip == PedClips::kDriveNear;
}

// What a body's shape depends on apart from its place, as one number: the inputs of its pose (BuildBones, HoldWheel) for
// one with joints, the lean and the moving parts of a car. Both renderers keep a shadow map as long as this stays the same
// (ShadowCasterHash for the maps OpenGL draws and for the lamp tiles that are walked, CasterPassHash in vk3d.cpp for the
// ones Vulkan draws), so whatever is added to a pose has to come in here as well. Worked out once a frame.
static unsigned int PoseKey(const Instance& instance)
{
    if (instance.mPoseKey != 0)
    {
        return instance.mPoseKey;
    }
    unsigned int h = 2166136261u;
    const auto mix = [&h](unsigned int v) {
        h ^= v;
        h *= 16777619u;
    };
    const auto mixf = [&mix](float v, float steps = 64.0f) {
        mix(static_cast<unsigned int>(static_cast<int>(lroundf(v * steps))));
    };
    const PedClipPlay& clip = instance.mClip;
    mix(static_cast<unsigned int>(instance.mFace)); // (the CLASSIC hero's head has a shape of its own: ShapeHead)
    mix(static_cast<unsigned int>(clip.mClip));
    mix(static_cast<unsigned int>(clip.mFrom));
    mix(static_cast<unsigned int>(clip.mOver));
    for (const float v : {clip.mReachAt[0], clip.mReachAt[1], clip.mReachAt[2]})
    {
        mixf(clip.mReach > 0.0f ? v : 0.0f, 256.0f);
    }
    for (const float v : {clip.mOverAt, clip.mOverMix, clip.mReach, clip.mHoldMix, clip.mAt, clip.mFromAt, clip.mMix, clip.mWeight, clip.mLegs, instance.mShock,
                          instance.mWalkPhase, instance.mWalkSwing, instance.mWalkRun, instance.mJump, instance.mVault,
                          instance.mWeapon, instance.mWeaponPrev, instance.mWeaponBlend, instance.mAttack,
                          instance.mPunch, instance.mRecoil, instance.mSmoke, instance.mGuard, instance.mRest,
                          instance.mLook, instance.mAimPitch, instance.mSights, instance.mTurretAngle, instance.mSteering, instance.mBrake, instance.mFire, instance.mLoaded ? 1.0f : 0.0f, instance.mTilt[0],
                          instance.mTilt[1], instance.mWreck, instance.mDoors[0], instance.mDoors[1],
                          instance.mDoors[2], instance.mDoors[3]})
    {
        mixf(v);
    }
    if (instance.mSprung)
    {
        mixf(instance.mWheelTilt[0]);
        mixf(instance.mWheelTilt[1]);
        mixf(instance.mHeave, 256.0f);
    }
    if (instance.mBody)
    {
        const PortPedPhysics::Motion& m = instance.mMotion;
        for (const float v : {m.mNod, m.mRoll, m.mYaw, m.mArmSwing, m.mArmOut, m.mGunYaw, m.mGunNod})
        {
            mixf(v);
        }
        mixf(m.mHandsUp);
        mixf(m.mWave);
        mixf(m.mWaveTurn);
        mixf(m.mCrouch, 512.0f);
        // A doll moves in MakePose, after this has been asked: a picture in which it is awake is a key of its own.
        const PortPedPhysics::Ragdoll& doll = instance.mBody->mDoll;
        if (doll.mOn || instance.mFalls)
        {
            mix(doll.mAsleep && doll.mWeight >= 1.0f ? instance.mBody->mSerial : static_cast<unsigned int>(instance.mBodyFrame) * 2654435761u);
        }
    }
    mix((clip.mMirror ? 1u : 0u) | (clip.mHold ? 2u : 0u) | (instance.mFirstPerson ? 4u : 0u) | (clip.mFromMirror ? 8u : 0u) |
        (clip.mOverMirror ? 16u : 0u) | (clip.mReachRight ? 32u : 0u));
    mix(static_cast<unsigned int>(instance.mWeaponModel));
    mix(static_cast<unsigned int>(instance.mPhysique));
    mix(instance.mDamageBits & 0x1Fu); // the dents and the windscreen
    if (instance.mOwnHands)
    {
        for (const OwnHand& hand : sOwnBody.mHand)
        {
            for (int c = 0; c < 3 && hand.mOn; c++)
            {
                mixf(hand.mAt[c], 256.0f);
                mixf(hand.mFingers[c]);
                mixf(hand.mThumb[c]);
            }
            mixf(hand.mSupport);
            mixf(hand.mKick, 256.0f);
            mixf(hand.mRim);
            mixf(hand.mRimThick, 10000.0f);
            mix(static_cast<unsigned int>(hand.mHolds) * 2u + (hand.mGun ? 1u : 0u));
            for (int f = 0; f < 5 && hand.mOn; f++)
            {
                mixf(hand.mOpen[f]);
            }
        }
        mix(static_cast<unsigned int>(sOwnBody.mStowed));
        for (int c = 0; c < 3 && sOwnBody.mStowed >= 0; c++)
        {
            mixf(sOwnBody.mStowAt[c], 256.0f);
            mixf(sOwnBody.mStowAhead[c]);
        }
    }
    if (clip.mHold)
    {
        for (int c = 0; c < 3; c++)
        {
            for (int side = 0; side < 2; side++)
            {
                mixf(clip.mRim[side][c], 256.0f);
                mixf(clip.mRimOut[side][c]);
                mixf(clip.mRimUp[side][c]);
            }
            mixf(clip.mRimAxis[c]);
        }
    }
    if (1.0f - 2.2f * instance.mWalkSwing - instance.mWalkRun > 0.0f)
    {
        // A standing body breathes, shifts its weight and looks about on its own clock (BuildBones). The clock itself
        // would have the maps drawn every frame; these are the three waves it drives, each in steps of an eighth. No
        // joint was found further than 0.014 of a cell from where the kept map has it.
        mixf(sinf(instance.mIdle * 1.35f), 8.0f);
        mixf(IdleShift(instance.mIdle), 24.0f);
        mixf(sinf(instance.mIdle * 0.31f + 0.7f), 8.0f);
    }
    instance.mPoseKey = h != 0 ? h : 1u;
    return instance.mPoseKey;
}

unsigned int ShadowCasterHash(float x, float y, float z, float reach)
{
    unsigned int h = 2166136261u;
    const auto mix = [&h](unsigned int v) {
        h ^= v;
        h *= 16777619u;
    };
    const auto mixf = [&mix](float v) {
        mix(static_cast<unsigned int>(static_cast<int>(lroundf(v * 64.0f))));
    };
    // Three cells of slack around the lamp's reach: a car is several cells long and its centre can sit outside the
    // reach while its nose is inside the pool.
    const float pad = reach + 3.0f;
    const float pad2 = pad * pad;
    for (size_t i = 0; i < sInstances.size(); i++)
    {
        const Instance& instance = sInstances[i];
        const float dx = instance.mX - x;
        const float dy = instance.mY - y;
        const float dz = instance.mZ - z;
        if (dx * dx + dy * dy + dz * dz > pad2)
        {
            continue;
        }
        mix(static_cast<unsigned int>(instance.mModel));
        mixf(instance.mX);
        mixf(instance.mY);
        mixf(instance.mZ);
        mixf(instance.mScale);
        mixf(instance.mAngle);
        mix(instance.mOutfit);
        mix(instance.mProne ? 1u : 0u);
        mixf(instance.mFade * instance.mSmoothFade);
        mixf(instance.mDamage);
        mix(PoseKey(instance));
        mix(static_cast<unsigned int>(instance.mHair));
        mix(static_cast<unsigned int>(instance.mBeard));
        mix(static_cast<unsigned int>(instance.mFace));
        mix(instance.mSpriteShadow ? 1u : 0u);
        mix(instance.mFlat ? 1u : 0u);
        if (instance.mSpriteKey)
        {
            mixf(instance.mSpriteWidth);
            mixf(instance.mSpriteHeight);
            mix(static_cast<unsigned int>(reinterpret_cast<uintptr_t>(instance.mSpriteKey) & 0xffffffffu));
        }
        mix(0x9e3779b9u);
    }
    return h;
}

bool CarAt(int index, float* pX, float* pY, float* pZ, float* pAngle)
{
    for (size_t i = 0; i < sInstances.size(); i++)
    {
        const Instance& instance = sInstances[i];
        if (!instance.mHasCarColours || instance.mSpriteKey)
        {
            continue;
        }
        if (index-- == 0)
        {
            *pX = instance.mX;
            *pY = instance.mY;
            *pZ = instance.mZ;
            *pAngle = instance.mAngle;
            return true;
        }
    }
    return false;
}

// Turn 864: the world position of the front lamp a car model wears, as the vertex shader places it (the same
// transform models.vert.glsl runs: model x lateral, y up, z along the body -> the slope tilt -> the facing -> the
// instance's offset, the body's scale multiplied in between). False when the model carries no lamp mesh.
static bool CarLampWorld(const Instance& instance, const float lamp[3], float out[3])
{
    const float bx0 = lamp[0], by0 = -lamp[2], bz0 = lamp[1];
    const float ct = cosf(instance.mTilt[0]), st = sinf(instance.mTilt[0]);
    const float cr = cosf(instance.mTilt[1]), sr = sinf(instance.mTilt[1]);
    float bx = bx0, by = by0 * ct - bz0 * st, bz = by0 * st + bz0 * ct;
    const float rx = bx * cr + bz * sr;
    bz = -bx * sr + bz * cr;
    bx = rx;
    const float s = instance.mScale;
    bx *= s;
    by *= s;
    bz *= s;
    const float c = cosf(instance.mAngle), sn = sinf(instance.mAngle);
    out[0] = bx * c + by * sn + instance.mX;
    out[1] = -bx * sn + by * c + instance.mY;
    out[2] = bz + instance.mZ;
    return true;
}

// Turn 1125: which lamps of a car's pair are out, by the game's own bits: 1 the lamp at the model's +x, 2 the one at -x.
// `smashed` asks for the corner's damage, otherwise for the lamp the game draws no light for. A single lamp in the middle
// (a motorcycle's) carries both bits and is out only when both are.
static int LampsOut(const Instance& instance, bool front, float side, bool smashed)
{
    const unsigned int bits = instance.mDamageBits;
    int out;
    if (smashed)
    {
        out = ((bits >> (front ? 2 : 1)) & 1u ? 1 : 0) | ((bits >> (front ? 3 : 0)) & 1u ? 2 : 0);
    }
    else
    {
        out = ((bits >> (front ? 6 : 5)) & 1u ? 0 : 1) | ((bits >> (front ? 23 : 22)) & 1u ? 0 : 2);
    }
    const float kSingleLamp = 0.035f;
    return side < kSingleLamp && out != 3 ? 0 : out;
}

// The nearest car headlamp (a model instance whose headlights the game has lit this frame) within `maxDist` cells
// of (x, y) in the ground plane: the beam light the game submits for that lamp sits at the car's ground z, and the
// light shaft and the light's own shadow belong at the lamp the body actually wears (its height differs by body and
// follows the slope tilt). Returns false when no lit lamp is that close.
// Turn 869: `pOutX`/`pOutY` get the lamp lens's world position, `pOutAhead` how far the body reaches past the lens
// along that lamp's own direction (the front-most vertex for a headlamp, the rear-most for a tail lamp, in cells): a
// light placed at the lens itself sits inside the nose/bumper, and the car then shadows its own pool — the caller
// pushes the light out to beyond `pOutAhead`.
bool HeadlampNear(float x, float y, float maxDist, float* pOutZ, float* pOutX, float* pOutY, float* pOutAhead)
{
    float best = maxDist * maxDist;
    bool found = false;
    float nearest = 1e9f;
    float hitX = 0.0f, hitY = 0.0f, hitZ = 0.0f, hitAhead = 0.0f;
    for (size_t i = 0; i < sInstances.size(); i++)
    {
        const Instance& instance = sInstances[i];
        if (!instance.mHasCarColours || instance.mSpriteKey ||
            (instance.mLampFront <= 0.5f && instance.mLampRear <= 0.5f))
        {
            continue;
        }
        const PortModels3D::Model* pModel = PortModels3D::Get(instance.mModel);
        if (!pModel)
        {
            continue;
        }
        // A lit headlamp or a lit tail lamp: whichever of the body's two lens centroids is nearer the light (a
        // brake light's beam points backwards from the tail, a headlight's forwards from the nose).
        for (int kind = 0; kind < 2; kind++)
        {
            if (kind == 0 ? (instance.mLampFront <= 0.5f || !pModel->mHasLampFront)
                          : (instance.mLampRear <= 0.5f || !pModel->mHasLampRear))
            {
                continue;
            }
            const float* pLamp = kind == 0 ? pModel->mLampFront : pModel->mLampRear;
            float world[3];
            CarLampWorld(instance, pLamp, world);
            const float dx = world[0] - x;
            const float dy = world[1] - y;
            const float d2 = dx * dx + dy * dy;
            if (d2 < nearest)
            {
                nearest = d2;
            }
            if (d2 < best)
            {
                best = d2;
                // The nose (or tail) beyond the lens, in model space along -z (front) / +z (rear), in world cells.
                const float reach = kind == 0 ? (pLamp[2] - pModel->mFrontZ) : (pModel->mBackZ - pLamp[2]);
                hitX = world[0];
                hitY = world[1];
                hitZ = world[2];
                hitAhead = reach > 0.0f ? reach * instance.mScale : 0.0f;
                found = true;
            }
        }
    }
    if (found)
    {
        if (pOutZ)
        {
            *pOutZ = hitZ;
        }
        if (pOutX)
        {
            *pOutX = hitX;
        }
        if (pOutY)
        {
            *pOutY = hitY;
        }
        if (pOutAhead)
        {
            *pOutAhead = hitAhead;
        }
    }
    if (getenv("REG2_3D_HEADLAMPDBG"))
    {
        // REG2_3D_HEADLAMPDBG=1: every 60th beam light asked about — the lamp it matched (the height it is placed at)
        // and how far the nearest lit lamp of this frame's cars is, for the light/shaft anchor.
        static int sDbg;
        if ((sDbg++ % 60) == 0)
        {
            fprintf(stderr,
                    "[headlampdbg] beam at %.2f %.2f: %s (nearest %.2f cells, instances %d, z %.3f, lamp %.2f %.2f, "
                    "body %.2f)\n",
                    x, y, found ? "matched" : "no lamp", nearest < 1e8f ? sqrtf(nearest) : -1.0f,
                    static_cast<int>(sInstances.size()), found ? hitZ : 0.0f, found ? hitX : 0.0f,
                    found ? hitY : 0.0f, found ? hitAhead : 0.0f);
        }
    }
    return found;
}

void AddLampGlows(const PortPass3D::Camera& camera, float strength)
{
    static const float sScale = getenv("REG2_3D_LAMPGLOW") ? static_cast<float>(atof(getenv("REG2_3D_LAMPGLOW"))) : 1.0f;
    strength *= sScale;
    if (strength <= 0.01f)
    {
        return;
    }
    const float kReach = 24.0f; // cells; farther off the lens itself is a point of light
    const float eye[3] = {camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ};
    // Turn 1125: from straight above no lamp looks into the eye, so there every lit one has its halo, a steady part of it.
    const bool above = PortPass3D::TopDownFrame();
    for (const Instance& instance : sInstances)
    {
        if (!instance.mHasCarColours || instance.mSpriteKey || instance.mWreck > 0.5f ||
            (instance.mLampFront <= 0.5f && instance.mLampRear <= 0.5f))
        {
            continue;
        }
        const float away = hypotf(instance.mX - eye[0], instance.mY - eye[1]);
        const PortModels3D::Model* pModel = away < kReach ? PortModels3D::Get(instance.mModel) : nullptr;
        if (!pModel)
        {
            continue;
        }
        for (int kind = 0; kind < 2; kind++)
        {
            const bool front = kind == 0;
            if (front ? (instance.mLampFront <= 0.5f || !pModel->mHasLampFront)
                      : (instance.mLampRear <= 0.5f || !pModel->mHasLampRear))
            {
                continue;
            }
            const float* pMiddle = front ? pModel->mLampFront : pModel->mLampRear;
            const float side = front ? pModel->mLampFrontSide : pModel->mLampRearSide;
            const float ahead = front ? 1.0f : -1.0f;
            const float look[2] = {sinf(instance.mAngle) * ahead, cosf(instance.mAngle) * ahead};
            const int out = LampsOut(instance, front, side, false);
            for (int s = -1; s <= 1; s += 2)
            {
                if (out & (s > 0 ? 1 : 2))
                {
                    continue;
                }
                const float lamp[3] = {pMiddle[0] + side * static_cast<float>(s), pMiddle[1], pMiddle[2]};
                float at[3];
                CarLampWorld(instance, lamp, at);
                const float to[3] = {eye[0] - at[0], eye[1] - at[1], eye[2] - at[2]};
                const float away = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
                if (away < 0.05f)
                {
                    continue;
                }
                // Full where the lamp looks into the eye, none from the side on.
                float seen = ((to[0] * look[0] + to[1] * look[1]) / away - 0.10f) / 0.75f;
                seen = seen < 0.0f ? 0.0f : (seen > 1.0f ? 1.0f : seen);
                seen = above ? 0.62f : seen;
                const float fade = !above && away > kReach * 0.6f ? (kReach - away) / (kReach * 0.4f) : 1.0f;
                const float alpha = strength * seen * seen * (3.0f - 2.0f * seen) * fade * (front ? 0.62f : 0.34f);
                if (alpha < 0.01f)
                {
                    continue;
                }
                // The quad stands a little in front of the lens, or the wing would cut it in half. It is `sharp`: the soft edge
                // particles get where they touch a surface would put it out over the car's own bodywork.
                const float lift = away > 0.40f ? 0.09f : away * 0.2f;
                const float colour[4] = {1.0f, front ? 0.86f : 0.13f, front ? 0.58f : 0.06f, alpha};
                const float size = (front ? 0.40f : 0.24f) * (0.75f + 0.25f * seen);
                AddEffect(11, at[0] + to[0] / away * lift, at[1] + to[1] / away * lift, at[2] + to[2] / away * lift, size, size,
                          0.0f, colour, true, false, false, false, true);
            }
        }
    }
}

bool Ready()
{
    return sReady;
}

bool Failed()
{
    return sFailed && sSpriteProgram == 0;
}

bool SpritesReady()
{
    return sSpriteProgram != 0;
}

bool Ensure(const GLFuncs& gl)
{
    sGl = &gl;
    if (sReady)
    {
        return true;
    }
    if (sFailed)
    {
        return false;
    }
    const char* pVersion = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
    const bool es = pVersion && strncmp(pVersion, "OpenGL ES", 9) == 0;

    // The sprites are built first and on their own: without a model in the addons they are what stands in for the
    // game's sprite layer, so a missing model must not take the stand-ins down with it. Built once: Ensure may be
    // called again when the addons arrive later (the top-down sun pass asks for the draw before the first PresentTpp
    // has read the model folder, and that call must not mark the whole draw ready without a model program).
    if (sSpriteProgram == 0)
    {
        const std::string spriteVs = WithIncludes(kSpriteVS);
        const std::string spriteFs = WithIncludes(kSpriteFS);
        const PortShader::Program sprites = PortShader::BuildWithAttributes(
            gl, es, spriteVs.c_str(), spriteFs.c_str(), "render3d/sprites", kSpriteAttributes, 2);
        if (!sprites.mOk)
        {
            sFailed = true;
            return false;
        }
        sSpriteProgram = sprites.mId;
        sSpriteCentre = PortShader::Uniform(gl, sprites, "uCentre");
        sSpriteSize = PortShader::Uniform(gl, sprites, "uSize");
        sSpriteAngle = PortShader::Uniform(gl, sprites, "uAngle");
        sSpriteFlat = PortShader::Uniform(gl, sprites, "uFlat");
        sSpriteSheet = PortShader::Uniform(gl, sprites, "uSheet");
        sSpriteShadowPass = PortShader::Uniform(gl, sprites, "uShadowPass");
        sSpriteEmissive = PortShader::Uniform(gl, sprites, "uEmissive");
        sSpriteTint = PortShader::Uniform(gl, sprites, "uSpriteTint");
        sSpriteSoft = PortShader::Uniform(gl, sprites, "uSpriteSoft");
        sSpriteSunLift = PortShader::Uniform(gl, sprites, "uSpriteSunLift");
        sSpritePlain = PortShader::Uniform(gl, sprites, "uSpritePlain");
        sSpriteDepthZ = PortShader::Uniform(gl, sprites, "uSpriteDepthZ");
        sSpriteUnlit = PortShader::Uniform(gl, sprites, "uSpriteUnlit");
        sSpriteSceneDepth = PortShader::Uniform(gl, sprites, "uSceneDepth");
        sSpriteSoftFx = PortShader::Uniform(gl, sprites, "uSoftFx");
        sSpriteScreenSize = PortShader::Uniform(gl, sprites, "uScreenSize");
        sSpriteReflectionClipOn = PortShader::Uniform(gl, sprites, "uReflectionClipOn");
        sSpriteReflectionClipZ = PortShader::Uniform(gl, sprites, "uReflectionClipZ");
        PortPass3D::LookUpLight(gl, sprites, &sSpriteLight);
        gl.glGenBuffers(1, &sSpriteVbo);
        gl.glBindBuffer(GL_ARRAY_BUFFER, sSpriteVbo);
        gl.glBufferData(GL_ARRAY_BUFFER, sizeof(float) * kUnitQuadFloats, &sSpriteVerts[0], GL_STREAM_DRAW);
        gl.glGenVertexArrays(1, &sSpriteVao);

        const std::string particleVs = WithIncludes(PortShaderText::kParticlesVert);
        const PortShader::Program particles = PortShader::BuildWithAttributes(gl, es, particleVs.c_str(), PortShaderText::kParticlesFrag,
                                                                              "render3d/particles", kParticleAttributes, 4);
        if (particles.mOk)
        {
            sParticleProgram = particles.mId;
            sParticleSheet = PortShader::Uniform(gl, particles, "uSheet");
            sParticleDepth = PortShader::Uniform(gl, particles, "uSceneDepth");
            sParticleSoftFx = PortShader::Uniform(gl, particles, "uSoftFx");
            sParticleScreen = PortShader::Uniform(gl, particles, "uScreenSize");
            PortPass3D::LookUpLight(gl, particles, &sParticleLight);
            gl.glGenBuffers(1, &sParticleVbo);
            gl.glGenVertexArrays(1, &sParticleVao);
        }
    }

    if (PortModels3D::Count() > 0)
    {
        const std::string vs = WithIncludes(kVS);
        const std::string fs = WithIncludes(kFS);
        sProgram = PortShader::BuildWithAttributes(gl, es, vs.c_str(), fs.c_str(), "render3d/models", kAttributes, 5);
        sUniformValues.clear();
        if (!sProgram.mOk)
        {
            sFailed = true;
            return false;
        }
    }
    if (PortModels3D::Count() <= 0)
    {
        // No addons yet (or at all): the sprite program is ready, and Ensure is called again once the models are
        // loaded. Marking sReady here would leave sProgram empty and silently drop every model for the whole run.
        return true;
    }
    uOffset = PortShader::Uniform(gl, sProgram, "uOffset");
    uScale = PortShader::Uniform(gl, sProgram, "uScale");
    uAngle = PortShader::Uniform(gl, sProgram, "uAngle");
    uProne = PortShader::Uniform(gl, sProgram, "uProne");
    uTilt = PortShader::Uniform(gl, sProgram, "uTilt");
    uSkylineA = PortShader::Uniform(gl, sProgram, "uSkylineA");
    uSkylineB = PortShader::Uniform(gl, sProgram, "uSkylineB");
    uSkyOpen = PortShader::Uniform(gl, sProgram, "uSkyOpen");
    uSelfLit = PortShader::Uniform(gl, sProgram, "uSelfLit");
    uFade = PortShader::Uniform(gl, sProgram, "uFade");
    uMetal = PortShader::Uniform(gl, sProgram, "uMetal");
    uGlow = PortShader::Uniform(gl, sProgram, "uGlow");
    uGlowColour = PortShader::Uniform(gl, sProgram, "uGlowColour");
    uDoorAngle = PortShader::Uniform(gl, sProgram, "uDoorAngle");
    uDoorHinge = PortShader::Uniform(gl, sProgram, "uDoorHinge");
    uDoorLift = PortShader::Uniform(gl, sProgram, "uDoorLift");
    uDoorSlide = PortShader::Uniform(gl, sProgram, "uDoorSlide");
    uTurretAngle = PortShader::Uniform(gl, sProgram, "uTurretAngle");
    uTurretPivot = PortShader::Uniform(gl, sProgram, "uTurretPivot");
    uPlanTex = PortShader::Uniform(gl, sProgram, "uPlanTex");
    uPlanRect = PortShader::Uniform(gl, sProgram, "uPlanRect");
    uPlanSize = PortShader::Uniform(gl, sProgram, "uPlanSize");
    uPlanPaint = PortShader::Uniform(gl, sProgram, "uPlanPaint");
    uPaint = PortShader::Uniform(gl, sProgram, "uPaint");
    uGrime = PortShader::Uniform(gl, sProgram, "uGrime");
    uCloth = PortShader::Uniform(gl, sProgram, "uCloth");
    uPlanTexel = PortShader::Uniform(gl, sProgram, "uPlanTexel");
    uRimTex = PortShader::Uniform(gl, sProgram, "uRimTex");
    uEndTex = PortShader::Uniform(gl, sProgram, "uEndTex");
    uRimOn = PortShader::Uniform(gl, sProgram, "uRimOn");
    uRimBand = PortShader::Uniform(gl, sProgram, "uRimBand");
    uClassTex = PortShader::Uniform(gl, sProgram, "uClassTex");
    uBumper = PortShader::Uniform(gl, sProgram, "uBumper");
    uDetail = PortShader::Uniform(gl, sProgram, "uDetail");
    uColour = PortShader::Uniform(gl, sProgram, "uColour");
    uHasTexture = PortShader::Uniform(gl, sProgram, "uHasTexture");
    uSpecStrength = PortShader::Uniform(gl, sProgram, "uSpecStrength");
    uShininess = PortShader::Uniform(gl, sProgram, "uShininess");
    uDamage = PortShader::Uniform(gl, sProgram, "uDamage");
    uSeed = PortShader::Uniform(gl, sProgram, "uSeed");
    uMatKind = PortShader::Uniform(gl, sProgram, "uMatKind");
    uWreck = PortShader::Uniform(gl, sProgram, "uWreck");
    uCrack = PortShader::Uniform(gl, sProgram, "uCrack");
    uGlass = PortShader::Uniform(gl, sProgram, "uGlass");
    uDent = PortShader::Uniform(gl, sProgram, "uDent");
    uLampBroken = PortShader::Uniform(gl, sProgram, "uLampBroken");
    uShadowPass = PortShader::Uniform(gl, sProgram, "uShadowPass");
    uShadowPush = PortShader::Uniform(gl, sProgram, "uShadowPush");
    uBones = PortShader::Uniform(gl, sProgram, "uBones");
    for (int i = 0; i < PortVkModels::kMaxBones; i++)
    {
        char boneName[32];
        snprintf(boneName, sizeof(boneName), "uBones[%d]", i * 3);
        uBoneLocs[i] = PortShader::Uniform(gl, sProgram, boneName);
    }
    uSkinned = PortShader::Uniform(gl, sProgram, "uSkinned");
    uAttach = PortShader::Uniform(gl, sProgram, "uAttach");
    uAttachMatrix = PortShader::Uniform(gl, sProgram, "uAttachMatrix");
    uReflectionClipOn = PortShader::Uniform(gl, sProgram, "uReflectionClipOn");
    uReflectionClipZ = PortShader::Uniform(gl, sProgram, "uReflectionClipZ");
    MarkColourOnly();
#if defined(REG2_VK3D)
    KeepForVulkan();
#endif
    PortPass3D::LookUpLight(gl, sProgram, &sLight);
    char sheetPaths[3][1024];
    SheetPaths(sheetPaths);
    for (int i = 0; i < 3; i++)
    {
        sSheets[i] = PortMipTexture::Load(gl, sheetPaths[i]);
        if (sSheets[i].mLoaded)
        {
            fprintf(stderr, "[render3d] sheet %s: %dx%d\n", sheetPaths[i], sSheets[i].mWidth, sSheets[i].mHeight);
#if defined(REG2_VK3D)
            if (!sSheets[i].mPixels.empty())
            {
                PortVkModels::RegisterTexture(sSheets[i].mId, &sSheets[i].mPixels[0], sSheets[i].mWidth,
                                              sSheets[i].mHeight, PortVkModels::kLinearMips);
            }
#endif
        }
    }
    {
        char detailPath[1024];
        DetailPath(detailPath);
        sDetailTex = PortMipTexture::Load(gl, detailPath);
        if (sDetailTex.mLoaded)
        {
            fprintf(stderr, "[render3d] detail %s: %dx%d\n", detailPath, sDetailTex.mWidth, sDetailTex.mHeight);
#if defined(REG2_VK3D)
            if (!sDetailTex.mPixels.empty())
            {
                PortVkModels::RegisterTexture(sDetailTex.mId, &sDetailTex.mPixels[0], sDetailTex.mWidth,
                                              sDetailTex.mHeight, PortVkModels::kLinearMips);
            }
#endif
        }
    }
    {
        // The pedestrians' tiling detail tiles, loaded with GL_REPEAT (the uv of the ped model runs in tiles).
        static const char* kPedDetailNames[6] = {"skin", "cloth", "hair", "leather", "denim", "knit"};
        for (int t = 0; t < 6; t++)
        {
            char pedPath[1024];
            PedDetailPath(pedPath, kPedDetailNames[t]);
            sPedDetail[t] = PortMipTexture::Load(gl, pedPath, true);
            if (sPedDetail[t].mLoaded)
            {
                fprintf(stderr, "[render3d] ped detail %s: %dx%d\n", pedPath, sPedDetail[t].mWidth,
                        sPedDetail[t].mHeight);
#if defined(REG2_VK3D)
                if (!sPedDetail[t].mPixels.empty())
                {
                    PortVkModels::RegisterTexture(sPedDetail[t].mId, &sPedDetail[t].mPixels[0], sPedDetail[t].mWidth,
                                                  sPedDetail[t].mHeight, PortVkModels::kDetailRepeat);
                }
#endif
            }
        }
    }
    {
        // The cars' tiling detail tiles, loaded with GL_REPEAT (the paint/trim tiles are sampled in model space,
        // the tyre through the tread uv the wheel carries).
        static const char* kCarDetailNames[3] = {"paint", "tyre", "trim"};
        for (int t = 0; t < 3; t++)
        {
            char carPath[1024];
            CarDetailPath(carPath, kCarDetailNames[t]);
            sCarDetail[t] = PortMipTexture::Load(gl, carPath, true);
            if (sCarDetail[t].mLoaded)
            {
                fprintf(stderr, "[render3d] car detail %s: %dx%d\n", carPath, sCarDetail[t].mWidth,
                        sCarDetail[t].mHeight);
#if defined(REG2_VK3D)
                if (!sCarDetail[t].mPixels.empty())
                {
                    PortVkModels::RegisterTexture(sCarDetail[t].mId, &sCarDetail[t].mPixels[0],
                                                  sCarDetail[t].mWidth, sCarDetail[t].mHeight,
                                                  PortVkModels::kDetailRepeat);
                }
#endif
            }
        }
    }
    for (int t = 0; t < 13; t++)
    {
        // REG2_3D_NOWEAPONTEX=1 leaves the weapons their flat colours.
        if (getenv("REG2_3D_NOWEAPONTEX"))
        {
            break;
        }
        char tilePath[1024];
        const char* pAddons = PortModels3D::AddonsDirectory();
        snprintf(tilePath, sizeof(tilePath), "%s/atlases/%s.rgba", pAddons && pAddons[0] ? pAddons : "./addons",
                 kWeaponDetailNames[t]);
        sWeaponDetail[t] = PortMipTexture::Load(gl, tilePath, true);
#if defined(REG2_VK3D)
        if (sWeaponDetail[t].mLoaded && !sWeaponDetail[t].mPixels.empty())
        {
            PortVkModels::RegisterTexture(sWeaponDetail[t].mId, &sWeaponDetail[t].mPixels[0], sWeaponDetail[t].mWidth,
                                          sWeaponDetail[t].mHeight, PortVkModels::kDetailRepeat);
        }
#endif
    }
    sModels.resize(static_cast<size_t>(PortModels3D::Count()));

    sReady = true;
    return true;
}

// One sprite's texture, uploaded on first use and keyed by the game's own texture object.
// Finds an uploaded sprite texture and its opaque rectangle; false when the key is not one.
bool FindSpriteTexture(const void* pKey, GLuint* pId, float rect[4], float texel[2] = nullptr)
{
    const int index = FindSpriteIndex(pKey);
    if (index < 0 || static_cast<size_t>(index) >= sSpriteTextures.size())
    {
        return false;
    }
    const SpriteTex& entry = sSpriteTextures[static_cast<size_t>(index)];
    if (pId)
    {
        *pId = entry.mId;
    }
    if (rect)
    {
        memcpy(rect, entry.mRect, sizeof(entry.mRect));
    }
    if (texel)
    {
        memcpy(texel, entry.mTexel, sizeof(entry.mTexel));
    }
    return true;
}

// The per-pixel class map of an uploaded sprite (0 when the key is not one or has no map yet).
static GLuint FindSpriteClass(const void* pKey)
{
    const int index = FindSpriteIndex(pKey);
    if (index < 0 || static_cast<size_t>(index) >= sSpriteTextures.size())
    {
        return 0;
    }
    return sSpriteTextures[static_cast<size_t>(index)].mClassId;
}

// The rim textures of an uploaded sprite (0 when the key is not one or its sprite is too small to have a rim), with
// the band sizes they were built at so the shader can address them without assuming a width.
struct SpriteBands
{
    GLuint mRim;
    GLuint mEnd;
    float mRimColumns;
    float mEndRear;
    float mEndFront;
};

bool FindSpriteRim(const void* pKey, SpriteBands* pBands)
{
    const int index = FindSpriteIndex(pKey);
    if (index < 0 || static_cast<size_t>(index) >= sSpriteTextures.size())
    {
        return false;
    }
    const SpriteTex& entry = sSpriteTextures[static_cast<size_t>(index)];
    pBands->mRim = entry.mRimId;
    pBands->mEnd = entry.mEndId;
    pBands->mRimColumns = static_cast<float>(entry.mRimColumns);
    pBands->mEndRear = static_cast<float>(entry.mEndRear);
    pBands->mEndFront = static_cast<float>(entry.mEndFront);
    return true;
}

static int ClampInt(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// The rim of a car sprite: the band of pixels just inside the silhouette. A top-down sprite is not a flat plan —
// the last few pixels along the outline are the shoulder/side of the body (the doors, the bumpers at the ends), and
// the renderer puts that band on the flanks of the model instead of smearing the roof down the side. The band is
// measured per sprite row (its depth is where the row becomes as bright as the top surface) and resampled to
// kRimColumns columns, the same measurement tools/spriterim.py does offline for the study.
//
// Built from the game's own pixels at load, like the sprite texture itself: nothing on disk. Layout: one strip of
// kRimColumns per side (left rim in the first half, right rim in the second), one row per sprite row. Column 0 is
// the outermost pixel of the silhouette; the last column is where the top begins.
// The band's width in texels is measured per sprite, not fixed: sprites differ in size and shape, so a car with a
// deep shoulder gets a wide strip and one whose band is three pixels gets three. Only pixels the measure is sure
// about are stretched over the flank — a depth that jumps away from its neighbours is the measure slipping (a seam, a
// highlight, a corner where the row is short) and is clamped to twice the local median.
static const int kBandMin = 2;
static const int kBandMax = 24;

static void RimRow(const unsigned int* pRow, int w, int* pX0, int* pX1, int* pDepthLeft, int* pDepthRight)
{
    int x0 = w;
    int x1 = -1;
    for (int x = 0; x < w; x++)
    {
        if (((pRow[x] >> 24) & 0xFFu) != 0u)
        {
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
        }
    }
    *pX0 = x0;
    *pX1 = x1;
    *pDepthLeft = 0;
    *pDepthRight = 0;
    if (x1 - x0 + 1 < 6)
    {
        return;
    }
    const int span = x1 - x0 + 1;
    float lum[256];
    const int n = span < 256 ? span : 256;
    for (int i = 0; i < n; i++)
    {
        const unsigned int p = pRow[x0 + i];
        const float r = static_cast<float>(p & 0xFFu);
        const float g = static_cast<float>((p >> 8) & 0xFFu);
        const float b = static_cast<float>((p >> 16) & 0xFFu);
        lum[i] = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
    }
    // The row's bright level (the top surface) as an 85th percentile: a rough selection is enough, the threshold
    // below only separates the shaded band from the top.
    float scratch[256];
    memcpy(scratch, lum, sizeof(float) * static_cast<size_t>(n));
    const int rank = (n * 85) / 100;
    for (int i = 0; i <= rank && i < n; i++)
    {
        int m = i;
        for (int j = i + 1; j < n; j++)
        {
            if (scratch[j] < scratch[m]) m = j;
        }
        const float t = scratch[i];
        scratch[i] = scratch[m];
        scratch[m] = t;
    }
    const float top = scratch[rank < n ? rank : n - 1];
    if (top < 0.16f)
    {
        // A row with no contrast (a dark sprite, a black car): a fixed share of the span.
        *pDepthLeft = *pDepthRight = (span * 15) / 100;
        return;
    }
    const int limit = (span * 45) / 100 > 2 ? (span * 45) / 100 : 2;
    int dl = 0;
    while (dl < limit && lum[dl] < 0.8f * top) dl++;
    int dr = 0;
    while (dr < limit && lum[n - 1 - dr] < 0.8f * top) dr++;
    *pDepthLeft = dl < 1 ? 1 : dl;
    *pDepthRight = dr < 1 ? 1 : dr;
}

static int BandSize(const std::vector<int>& depths)
{
    std::vector<int> values;
    values.reserve(depths.size());
    for (size_t i = 0; i < depths.size(); i++)
    {
        if (depths[i] > 0)
        {
            values.push_back(depths[i]);
        }
    }
    if (values.empty())
    {
        return 0;
    }
    std::sort(values.begin(), values.end());
    const int median = values[values.size() / 2];
    return median < kBandMin ? kBandMin : (median > kBandMax ? kBandMax : median);
}

static void ClampDepth(std::vector<int>* pDepths)
{
    const int n = static_cast<int>(pDepths->size());
    std::vector<int> out = *pDepths;
    // `near`/`far` are empty macros in MinGW's minwindef.h (the Win32 headers), so the window is named `nearby`.
    std::vector<int> nearby;
    for (int i = 0; i < n; i++)
    {
        if ((*pDepths)[static_cast<size_t>(i)] <= 0)
        {
            continue;
        }
        nearby.clear();
        for (int j = i - 5; j <= i + 5; j++)
        {
            if (j < 0 || j >= n)
            {
                continue;
            }
            const int value = (*pDepths)[static_cast<size_t>(j)];
            if (value > 0)
            {
                nearby.push_back(value);
            }
        }
        if (nearby.empty())
        {
            continue;
        }
        std::sort(nearby.begin(), nearby.end());
        const int median = nearby[nearby.size() / 2];
        const int limit = median * 2 > kBandMin ? median * 2 : kBandMin;
        int value = out[static_cast<size_t>(i)];
        if (value > limit)
        {
            value = limit;
        }
        out[static_cast<size_t>(i)] = value < 1 ? 1 : value;
    }
    pDepths->swap(out);
}

// The depth of the band, averaged along the edge: the per-row threshold is noisy (a seam, a highlight, the dither of
// the art move it by a pixel or two), and every jump in it is a visible step in the texture. Rows with no body are
// skipped rather than averaged in. tools/spriterim.py smooths the same way, so the study and the game agree.
static void SmoothDepth(const std::vector<int>& in, int window, std::vector<int>* pOut)
{
    const int n = static_cast<int>(in.size());
    const int half = window / 2;
    pOut->assign(in.begin(), in.end());
    for (int i = 0; i < n; i++)
    {
        if (in[static_cast<size_t>(i)] <= 0)
        {
            continue;
        }
        int sum = 0, count = 0;
        for (int j = i - half; j <= i + half; j++)
        {
            if (j < 0 || j >= n)
            {
                continue;
            }
            const int value = in[static_cast<size_t>(j)];
            if (value <= 0)
            {
                continue;
            }
            sum += value;
            count++;
        }
        if (count > 0)
        {
            (*pOut)[static_cast<size_t>(i)] = (sum + count / 2) / count;
        }
    }
}

static std::vector<unsigned int> BuildRimStrip(const unsigned int* pSrc, int w, int h, int* pWidth, int* pColumns)
{
    *pColumns = 0;
    *pWidth = 0;
    std::vector<int> x0s(static_cast<size_t>(h)), x1s(static_cast<size_t>(h)), dl(static_cast<size_t>(h)),
        dr(static_cast<size_t>(h));
    for (int y = 0; y < h; y++)
    {
        int l = 0, r = 0;
        RimRow(pSrc + static_cast<size_t>(y) * static_cast<size_t>(w), w, &x0s[static_cast<size_t>(y)],
               &x1s[static_cast<size_t>(y)], &l, &r);
        dl[static_cast<size_t>(y)] = l;
        dr[static_cast<size_t>(y)] = r;
    }
    // The two sides are measured apart: a sprite lit from one side has a deeper band there, and the strip has to be
    // wide enough for the deeper one.
    ClampDepth(&dl);
    ClampDepth(&dr);
    std::vector<int> dlSmooth, drSmooth;
    SmoothDepth(dl, 5, &dlSmooth);
    SmoothDepth(dr, 5, &drSmooth);
    const int leftColumns = BandSize(dlSmooth);
    const int rightColumns = BandSize(drSmooth);
    const int columns = leftColumns > rightColumns ? leftColumns : rightColumns;
    if (columns <= 0 || leftColumns <= 0)
    {
        return std::vector<unsigned int>();
    }
    *pColumns = columns;
    *pWidth = columns * 2;
    std::vector<unsigned int> out(static_cast<size_t>(columns * 2) * static_cast<size_t>(h), 0);
    for (int y = 0; y < h; y++)
    {
        const unsigned int* pRow = pSrc + static_cast<size_t>(y) * static_cast<size_t>(w);
        const int x0 = x0s[static_cast<size_t>(y)];
        const int x1 = x1s[static_cast<size_t>(y)];
        const int dlv = dlSmooth[static_cast<size_t>(y)];
        const int drv = drSmooth[static_cast<size_t>(y)];
        if (dlv <= 0 || drv <= 0 || x1 < x0)
        {
            continue;
        }
        unsigned int* pOut = &out[static_cast<size_t>(y) * static_cast<size_t>(columns * 2)];
        // The outermost pixel of a row is the sprite's 1 px outline: on a wide row the band starts one pixel in,
        // otherwise the seam of the flank is a black line along the sill of every door.
        const bool wide = x1 - x0 + 1 >= 8;
        const int ax0 = wide ? x0 + 1 : x0;
        const int ax1 = wide ? x1 - 1 : x1;
        for (int k = 0; k < columns; k++)
        {
            const float t = static_cast<float>(k) / static_cast<float>(columns - 1);
            int xl = ax0 + static_cast<int>(t * static_cast<float>(dlv > 1 ? dlv - 1 : 0) + 0.5f);
            int xr = ax1 - static_cast<int>(t * static_cast<float>(drv > 1 ? drv - 1 : 0) + 0.5f);
            if (xl < ax0) xl = ax0;
            if (xl > ax1) xl = ax1;
            if (xr < ax0) xr = ax0;
            if (xr > ax1) xr = ax1;
            pOut[k] = (pRow[xl] & 0x00FFFFFFu) | 0xFF000000u;
            pOut[columns + k] = (pRow[xr] & 0x00FFFFFFu) | 0xFF000000u;
        }
    }
    return out;
}

// The rim along the length: the band just inside the front silhouette and the band just inside the rear one, the
// bands that carry the bumpers and the grille/lights (the same idea as the side rim, measured down the columns).
// One texture: the measured number of rows per end (the rear band first, the front band after it), one column per
// sprite column.
static void EndRow(const unsigned int* pSrc, int w, int h, int x, int* pY0, int* pY1, int* pDepthTop, int* pDepthBottom)
{
    int y0 = h;
    int y1 = -1;
    for (int y = 0; y < h; y++)
    {
        if (((pSrc[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] >> 24) & 0xFFu) != 0u)
        {
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    }
    *pY0 = y0;
    *pY1 = y1;
    *pDepthTop = 0;
    *pDepthBottom = 0;
    if (y1 - y0 + 1 < 6)
    {
        return;
    }
    const int span = y1 - y0 + 1;
    float lum[512];
    const int n = span < 512 ? span : 512;
    for (int i = 0; i < n; i++)
    {
        const unsigned int p = pSrc[static_cast<size_t>(y0 + i) * static_cast<size_t>(w) + static_cast<size_t>(x)];
        const float r = static_cast<float>(p & 0xFFu);
        const float g = static_cast<float>((p >> 8) & 0xFFu);
        const float b = static_cast<float>((p >> 16) & 0xFFu);
        lum[i] = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
    }
    float scratch[512];
    memcpy(scratch, lum, sizeof(float) * static_cast<size_t>(n));
    const int rank = (n * 85) / 100;
    for (int i = 0; i <= rank && i < n; i++)
    {
        int m = i;
        for (int j = i + 1; j < n; j++)
        {
            if (scratch[j] < scratch[m]) m = j;
        }
        const float t = scratch[i];
        scratch[i] = scratch[m];
        scratch[m] = t;
    }
    const float top = scratch[rank < n ? rank : n - 1];
    if (top < 0.16f)
    {
        *pDepthTop = *pDepthBottom = (span * 15) / 100;
        return;
    }
    const int limit = (span * 45) / 100 > 2 ? (span * 45) / 100 : 2;
    int dt = 0;
    while (dt < limit && lum[dt] < 0.8f * top) dt++;
    int db = 0;
    while (db < limit && lum[n - 1 - db] < 0.8f * top) db++;
    *pDepthTop = dt < 1 ? 1 : dt;
    *pDepthBottom = db < 1 ? 1 : db;
}

static std::vector<unsigned int> BuildEndStrip(const unsigned int* pSrc, int w, int h, int* pHeight, int* pRear,
                                               int* pFront)
{
    *pRear = 0;
    *pFront = 0;
    *pHeight = 0;
    std::vector<int> y0s(static_cast<size_t>(w)), y1s(static_cast<size_t>(w)), dt(static_cast<size_t>(w)),
        db(static_cast<size_t>(w));
    for (int x = 0; x < w; x++)
    {
        int t = 0, b = 0;
        EndRow(pSrc, w, h, x, &y0s[static_cast<size_t>(x)], &y1s[static_cast<size_t>(x)], &t, &b);
        dt[static_cast<size_t>(x)] = t;
        db[static_cast<size_t>(x)] = b;
    }
    ClampDepth(&dt);
    ClampDepth(&db);
    std::vector<int> dtSmooth, dbSmooth;
    SmoothDepth(dt, 5, &dtSmooth);
    SmoothDepth(db, 5, &dbSmooth);
    const int rear = BandSize(dtSmooth);
    const int front = BandSize(dbSmooth);
    if (rear <= 0 || front <= 0)
    {
        return std::vector<unsigned int>();
    }
    *pRear = rear;
    *pFront = front;
    *pHeight = rear + front;
    std::vector<unsigned int> out(static_cast<size_t>(w) * static_cast<size_t>(rear + front), 0);
    for (int x = 0; x < w; x++)
    {
        const int y0 = y0s[static_cast<size_t>(x)];
        const int y1 = y1s[static_cast<size_t>(x)];
        const int dtv = dtSmooth[static_cast<size_t>(x)];
        const int dbv = dbSmooth[static_cast<size_t>(x)];
        if (dtv <= 0 || dbv <= 0 || y1 < y0)
        {
            continue;
        }
        const bool wide = y1 - y0 + 1 >= 8;
        const int ay0 = wide ? y0 + 1 : y0;
        const int ay1 = wide ? y1 - 1 : y1;
        for (int k = 0; k < rear; k++)
        {
            const float t = static_cast<float>(k) / static_cast<float>(rear - 1);
            const int yt = ClampInt(ay0 + static_cast<int>(t * static_cast<float>(dtv > 1 ? dtv - 1 : 0) + 0.5f), ay0, ay1);
            out[static_cast<size_t>(k) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                (pSrc[static_cast<size_t>(yt) * static_cast<size_t>(w) + static_cast<size_t>(x)] & 0x00FFFFFFu) | 0xFF000000u;
        }
        for (int k = 0; k < front; k++)
        {
            const float t = static_cast<float>(k) / static_cast<float>(front - 1);
            const int yb = ClampInt(ay1 - static_cast<int>(t * static_cast<float>(dbv > 1 ? dbv - 1 : 0) + 0.5f), ay0, ay1);
            out[static_cast<size_t>(rear + k) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                (pSrc[static_cast<size_t>(yb) * static_cast<size_t>(w) + static_cast<size_t>(x)] & 0x00FFFFFFu) | 0xFF000000u;
        }
    }
    return out;
}

// The game hands over the sprite at the map's texel density (a car is 56x64 pixels). Magnified with GL_NEAREST that
// one texel is a screen block five pixels wide; the old four times Catmull-Rom upscale followed by linear filtering
// baked the blur in. Lanczos-3 at four times, done on premultiplied colour so the silhouette keeps its edge, is the
// sharp middle ground: the original sprite's curves survive to sub-texel precision, no colour that was not in the
// sprite is invented, and the model file still carries no art. Mipmaps plus anisotropy keep the surface crisp at a
// distance and on the grazing angles a car's flank and bonnet are seen at. REG2_3D_SPRITEUPSCALE=1 selects the
// native upload with GL_NEAREST again, for an A/B look.
static int SpriteUpscale()
{
    static const int sScale = [] {
        const char* pText = getenv("REG2_3D_SPRITEUPSCALE");
        int scale = pText ? atoi(pText) : 4;
        if (scale < 1)
        {
            scale = 1;
        }
        if (scale > 4)
        {
            scale = 4;
        }
        return scale;
    }();
    return sScale;
}

static double Lanczos3(double x)
{
    const double pi = 3.14159265358979323846;
    if (x > -1e-9 && x < 1e-9)
    {
        return 1.0;
    }
    if (x <= -3.0 || x >= 3.0)
    {
        return 0.0;
    }
    const double px = pi * x;
    const double qx = px / 3.0;
    return (sin(px) / px) * (sin(qx) / qx);
}

// The Lanczos-3 weights depend only on where an output texel falls inside its source texel, so an integer upscale
// by `scale` has just `scale` weight patterns (one per phase) and they never change. The old loop evaluated the
// kernel with sin() for every tap of every texel — tens of millions of trig calls for one car sprite, which made a
// 4x upload cost ~27 ms and an 8x upload ~100 ms on the main thread (a visible hitch every time a car crossed a
// tier). Build the tables once; the filtering is then plain multiply-adds with the same weights and the same look.
struct LanczosWeights
{
    // 16 phases: the sheet tiers reach 16x (turn 834), and a table built for 8 was indexed with `phase` up to 15
    // from UpscaleLanczos — a read past mW[8] that fed the 16x upscale garbage weights (turn 839).
    float mW[16][6];  // normalised weights for taps centre-2 .. centre+3, one row per output phase
    int mShift[16];   // floor of the sub-texel offset: -1 or 0 added to the integer source texel
};

static const LanczosWeights& LanczosTable(int scale)
{
    static LanczosWeights sTables[17];
    static bool sBuilt[17];
    if (scale < 1)
    {
        scale = 1;
    }
    if (scale > 16)
    {
        scale = 16;
    }
    if (!sBuilt[scale])
    {
        sBuilt[scale] = true;
        for (int phase = 0; phase < scale; phase++)
        {
            const double f = (static_cast<double>(phase) + 0.5) / scale - 0.5;
            const int shift = static_cast<int>(floor(f));
            const double frac = f - shift;
            double weights[6];
            double sum = 0.0;
            for (int j = 0; j < 6; j++)
            {
                const double d = static_cast<double>(j - 2);
                weights[j] = Lanczos3(frac - d);
                sum += weights[j];
            }
            const double inv = sum != 0.0 ? 1.0 / sum : 1.0;
            sTables[scale].mShift[phase] = shift;
            for (int j = 0; j < 6; j++)
            {
                sTables[scale].mW[phase][j] = static_cast<float>(weights[j] * inv);
            }
        }
    }
    return sTables[scale];
}

static void UpscaleLanczos(const unsigned int* pSrc, int w, int h, int scale, std::vector<unsigned int>* pOut)
{
    const int outW = w * scale;
    const int outH = h * scale;
    const LanczosWeights& lw = LanczosTable(scale);
    std::vector<float> rows(static_cast<size_t>(outW) * static_cast<size_t>(h) * 4u, 0.0f);
    std::vector<float> srcRow(static_cast<size_t>(w) * 4u);
    for (int y = 0; y < h; y++)
    {
        // Unpack the row once, premultiplied, in floats: every output texel reads it six times, so the shifts and
        // the alpha multiply are done per INPUT texel instead of once per tap.
        const unsigned int* pRow = pSrc + static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; x++)
        {
            const unsigned int p = pRow[x];
            const float a = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
            float* pDst = &srcRow[static_cast<size_t>(x) * 4u];
            pDst[0] = static_cast<float>(p & 255u) * a;
            pDst[1] = static_cast<float>((p >> 8) & 255u) * a;
            pDst[2] = static_cast<float>((p >> 16) & 255u) * a;
            pDst[3] = static_cast<float>((p >> 24) & 255u);
        }
        float* pOutRow = &rows[static_cast<size_t>(y) * static_cast<size_t>(outW) * 4u];
        for (int ox = 0; ox < outW; ox++)
        {
            const int phase = ox % scale;
            const int base = ox / scale + lw.mShift[phase];
            const float* pw = lw.mW[phase];
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int j = 0; j < 6; j++)
            {
                const float weight = pw[j];
                int x = base + j - 2;
                x = x < 0 ? 0 : (x >= w ? w - 1 : x);
                const float* sp = &srcRow[static_cast<size_t>(x) * 4u];
                acc[0] += weight * sp[0];
                acc[1] += weight * sp[1];
                acc[2] += weight * sp[2];
                acc[3] += weight * sp[3];
            }
            float* pDst = pOutRow + static_cast<size_t>(ox) * 4u;
            pDst[0] = acc[0];
            pDst[1] = acc[1];
            pDst[2] = acc[2];
            pDst[3] = acc[3];
        }
    }
    pOut->assign(static_cast<size_t>(outW) * static_cast<size_t>(outH), 0u);
    for (int oy = 0; oy < outH; oy++)
    {
        const int phase = oy % scale;
        const int base = oy / scale + lw.mShift[phase];
        const float* pw = lw.mW[phase];
        const float* rowPtr[6];
        for (int j = 0; j < 6; j++)
        {
            int y = base + j - 2;
            y = y < 0 ? 0 : (y >= h ? h - 1 : y);
            rowPtr[j] = &rows[static_cast<size_t>(y) * static_cast<size_t>(outW) * 4u];
        }
        unsigned int* pDstRow = &(*pOut)[static_cast<size_t>(oy) * static_cast<size_t>(outW)];
        for (int ox = 0; ox < outW; ox++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int j = 0; j < 6; j++)
            {
                const float weight = pw[j];
                const float* pRow = rowPtr[j] + static_cast<size_t>(ox) * 4u;
                acc[0] += weight * pRow[0];
                acc[1] += weight * pRow[1];
                acc[2] += weight * pRow[2];
                acc[3] += weight * pRow[3];
            }
            // Anti-ringing clamp: Lanczos' negative lobes overshoot on a 1 px black outline and leave pale halos
            // that read as compression artifacts under the 3D light. Limit the premultiplied result to the range of
            // the four source texels around the output position.
            {
                const float fx = (static_cast<float>(ox) + 0.5f) / static_cast<float>(scale) - 0.5f;
                const float fy = (static_cast<float>(oy) + 0.5f) / static_cast<float>(scale) - 0.5f;
                const int ix0 = static_cast<int>(floorf(fx));
                const int iy0 = static_cast<int>(floorf(fy));
                const int xs[2] = {ix0 < 0 ? 0 : (ix0 >= w ? w - 1 : ix0),
                                   ix0 + 1 < 0 ? 0 : (ix0 + 1 >= w ? w - 1 : ix0 + 1)};
                const int ys[2] = {iy0 < 0 ? 0 : (iy0 >= h ? h - 1 : iy0),
                                   iy0 + 1 < 0 ? 0 : (iy0 + 1 >= h ? h - 1 : iy0 + 1)};
                float lo[4] = {1e9f, 1e9f, 1e9f, 1e9f};
                float hi[4] = {-1e9f, -1e9f, -1e9f, -1e9f};
                for (int j = 0; j < 2; j++)
                {
                    for (int i = 0; i < 2; i++)
                    {
                        const unsigned int p =
                            pSrc[static_cast<size_t>(ys[j]) * static_cast<size_t>(w) + static_cast<size_t>(xs[i])];
                        const float sa = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
                        const float q[4] = {static_cast<float>(p & 255u) * sa,
                                            static_cast<float>((p >> 8) & 255u) * sa,
                                            static_cast<float>((p >> 16) & 255u) * sa,
                                            static_cast<float>((p >> 24) & 255u)};
                        for (int c = 0; c < 4; c++)
                        {
                            if (q[c] < lo[c]) lo[c] = q[c];
                            if (q[c] > hi[c]) hi[c] = q[c];
                        }
                    }
                }
                for (int c = 0; c < 4; c++)
                {
                    acc[c] = acc[c] < lo[c] ? lo[c] : (acc[c] > hi[c] ? hi[c] : acc[c]);
                }
            }
            float a = acc[3] * (1.0f / 255.0f);
            a = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
            float rgb[3];
            for (int c = 0; c < 3; c++)
            {
                const float v = a > 0.0f ? acc[c] / a : 0.0f;
                rgb[c] = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
            }
            pDstRow[ox] = (static_cast<unsigned int>(a * 255.0f + 0.5f) << 24) |
                          (static_cast<unsigned int>(rgb[2] + 0.5f) << 16) |
                          (static_cast<unsigned int>(rgb[1] + 0.5f) << 8) |
                          static_cast<unsigned int>(rgb[0] + 0.5f);
        }
    }
    // Lanczos keeps the sprite's edges clean but softens the dither and shading inside them a little. A small
    // unsharp on the upscaled texels brings that contrast back without the halos the old mask added.
    std::vector<unsigned int> sharp(static_cast<size_t>(outW) * static_cast<size_t>(outH));
    const std::vector<unsigned int>& basePixels = *pOut;
    for (int oy = 0; oy < outH; oy++)
    {
        for (int ox = 0; ox < outW; ox++)
        {
            const size_t at = static_cast<size_t>(oy) * static_cast<size_t>(outW) + static_cast<size_t>(ox);
            const unsigned int centre = basePixels[at];
            sharp[at] = centre;
            const float ca = static_cast<float>((centre >> 24) & 255u) * (1.0f / 255.0f);
            if (ca <= 0.0f)
            {
                continue;
            }
            float sum[3] = {0.0f, 0.0f, 0.0f};
            float weight = 0.0f;
            float lo[3] = {1e9f, 1e9f, 1e9f};
            float hi[3] = {-1e9f, -1e9f, -1e9f};
            for (int dy = -1; dy <= 1; dy++)
            {
                const int y = oy + dy;
                if (y < 0 || y >= outH)
                {
                    continue;
                }
                const unsigned int* pRow = &basePixels[static_cast<size_t>(y) * static_cast<size_t>(outW)];
                for (int dx = -1; dx <= 1; dx++)
                {
                    const int x = ox + dx;
                    if (x < 0 || x >= outW)
                    {
                        continue;
                    }
                    const float w = (dx == 0 ? 2.0f : 1.0f) * (dy == 0 ? 2.0f : 1.0f);
                    const unsigned int p = pRow[x];
                    const float a = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
                    if (a <= 0.0f)
                    {
                        continue;
                    }
                    const float c0 = static_cast<float>(p & 255u);
                    const float c1 = static_cast<float>((p >> 8) & 255u);
                    const float c2 = static_cast<float>((p >> 16) & 255u);
                    sum[0] += w * a * c0;
                    sum[1] += w * a * c1;
                    sum[2] += w * a * c2;
                    if (c0 < lo[0]) lo[0] = c0;
                    if (c0 > hi[0]) hi[0] = c0;
                    if (c1 < lo[1]) lo[1] = c1;
                    if (c1 > hi[1]) hi[1] = c1;
                    if (c2 < lo[2]) lo[2] = c2;
                    if (c2 > hi[2]) hi[2] = c2;
                    weight += w * a;
                }
            }
            if (weight <= 0.0f)
            {
                continue;
            }
            const float here[3] = {static_cast<float>(centre & 255u), static_cast<float>((centre >> 8) & 255u),
                                   static_cast<float>((centre >> 16) & 255u)};
            float sharpened[3];
            for (int c = 0; c < 3; c++)
            {
                const float blur = sum[c] / weight;
                float v = here[c] + 0.60f * (here[c] - blur);
                // The unsharp must not overshoot the neighbourhood either: a 1 px dark outline stays dark-edged.
                v = v < lo[c] ? lo[c] : (v > hi[c] ? hi[c] : v);
                sharpened[c] = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
            }
            sharp[at] = (centre & 0xFF000000u) | (static_cast<unsigned int>(sharpened[2] + 0.5f) << 16) |
                        (static_cast<unsigned int>(sharpened[1] + 0.5f) << 8) |
                        static_cast<unsigned int>(sharpened[0] + 0.5f);
        }
    }
    pOut->swap(sharp);
}

// The lacquer: after the art has been upscaled as far as its tier allows, a Gaussian blur in source-texel units
// blends the magnified single texels into one smooth shade gradient — the paint is a lacquer, not the pixel grid of
// a top-down sprite. The radius follows the upload scale, so the strength is the same at every tier.
// REG2_3D_CARBLUR overrides the sigma (in source texels; 0 turns the blur off). Turn 699: 0.55 read as blocky
// patches of the sprite's own shading magnified on the model (the plan region is the art at 4-8x); 0.85 blends
// them into one lacquer gradient while the non-paint classes (glass, stripes, lamps) stay sharp.
static float PaintBlurSigma()
{
    static const float sSigma = [] {
        const char* pText = getenv("REG2_3D_CARBLUR");
        if (pText && pText[0])
        {
            const float v = static_cast<float>(atof(pText));
            return v < 0.0f ? 0.0f : v;
        }
        return 0.85f;
    }();
    return sSigma;
}

static void BlurPaintTexture(std::vector<unsigned int>& px, int w, int h, float sigma)
{
    if (sigma < 0.25f || w < 3 || h < 3 || px.empty())
    {
        return;
    }
    const int radius = static_cast<int>(ceilf(sigma * 2.2f));
    if (radius < 1)
    {
        return;
    }
    std::vector<float> kernel(static_cast<size_t>(radius * 2 + 1));
    float total = 0.0f;
    for (int i = -radius; i <= radius; i++)
    {
        const float v = expf(-static_cast<float>(i * i) / (2.0f * sigma * sigma));
        kernel[static_cast<size_t>(i + radius)] = v;
        total += v;
    }
    for (float& v : kernel)
    {
        v /= total;
    }
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<float> a(count * 4u, 0.0f);
    std::vector<float> b(count * 4u, 0.0f);
    for (size_t i = 0; i < count; i++)
    {
        const unsigned int p = px[i];
        const float alpha = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
        a[i * 4 + 0] = static_cast<float>(p & 255u) * alpha;
        a[i * 4 + 1] = static_cast<float>((p >> 8) & 255u) * alpha;
        a[i * 4 + 2] = static_cast<float>((p >> 16) & 255u) * alpha;
        a[i * 4 + 3] = static_cast<float>(p >> 24);
    }
    const auto clampIndex = [](int v, int hi) { return v < 0 ? 0 : (v >= hi ? hi - 1 : v); };
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int k = -radius; k <= radius; k++)
            {
                const int sx = clampIndex(x + k, w);
                const float* sp = &a[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(sx)) * 4u];
                const float wt = kernel[static_cast<size_t>(k + radius)];
                for (int c = 0; c < 4; c++)
                {
                    acc[c] += wt * sp[c];
                }
            }
            float* dp = &b[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u];
            for (int c = 0; c < 4; c++)
            {
                dp[c] = acc[c];
            }
        }
    }
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int k = -radius; k <= radius; k++)
            {
                const int sy = clampIndex(y + k, h);
                const float* sp = &b[(static_cast<size_t>(sy) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u];
                const float wt = kernel[static_cast<size_t>(k + radius)];
                for (int c = 0; c < 4; c++)
                {
                    acc[c] += wt * sp[c];
                }
            }
            const float alpha = acc[3] * (1.0f / 255.0f);
            float rgb[3];
            for (int c = 0; c < 3; c++)
            {
                const float v = alpha > 0.001f ? (acc[c] / alpha) / 255.0f : 0.0f;
                rgb[c] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
            }
            const float alphaClamped = acc[3] < 0.0f ? 0.0f : (acc[3] > 255.0f ? 255.0f : acc[3]);
            px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                (static_cast<unsigned int>(alphaClamped + 0.5f) << 24) |
                (static_cast<unsigned int>(rgb[2] * 255.0f + 0.5f) << 16) |
                (static_cast<unsigned int>(rgb[1] * 255.0f + 0.5f) << 8) |
                static_cast<unsigned int>(rgb[0] * 255.0f + 0.5f);
        }
    }
}

// How many times the art's own pixels a car texture wants right now, from how big the car is on screen: the
// sprite is 64 texels to the cell and a car seen from a cell and a half fills several hundred screen pixels, so
// a fixed 4x either stretches the bonnet or wastes memory on a bus across the street. Tiers of 2, 4 and 8, with
// hysteresis at the boundaries so a car driving past does not rebuild its texture every frame. 0 means "leave the
// sprite at the fixed scale" (REG2_3D_SPRITEUPSCALE=1 A/B, or no source dimensions yet).
// Filtering of an uploaded sprite texture: the upscaled one is magnified linearly and mipmapped (the 4x/8x texel is
// already smaller than a screen pixel), with anisotropy where the context has it so the flank and the roof stay
// sharp at grazing angles; the native upload is the A/B path and stays pixel-exact.
static void SetSpriteTexParams(const GLFuncs& gl, bool upscaled)
{
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, upscaled ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, upscaled ? GL_LINEAR : GL_NEAREST);
    if (upscaled)
    {
        // The upscaled texture is sampled at nearly 1:1 on a close car (its tier is chosen for that). The
        // trilinear mip blend pulled in the next level as soon as the car was a few percent smaller than the
        // upload, which is what softened the art; a half-level bias keeps the top level in use a little longer
        // without aliasing, while distant cars still filter down the mip chain.
        // OpenGL ES has no such parameter: the call only left an error 0x0500 behind for whoever asked next (turn 1193).
        static const bool sBias = [] {
            int profile = 0;
            SDL_GL_GetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, &profile);
            return (profile & SDL_GL_CONTEXT_PROFILE_ES) == 0;
        }();
        if (sBias)
        {
            gl.glTexParameterf(GL_TEXTURE_2D, 0x8501, -0.5f); // GL_TEXTURE_LOD_BIAS
        }
    }
    static bool sProbed;
    static bool sAniso;
    static float sMax = 1.0f;
    if (!sProbed)
    {
        sProbed = true;
        GLint numExtensions = 0;
        gl.glGetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);
        for (GLint i = 0; i < numExtensions; i++)
        {
            const char* pName = reinterpret_cast<const char*>(gl.glGetStringi(GL_EXTENSIONS, i));
            if (pName && (!strcmp(pName, "GL_EXT_texture_filter_anisotropic") ||
                          !strcmp(pName, "GL_ARB_texture_filter_anisotropic")))
            {
                sAniso = true;
                GLint maxAniso = 1;
                gl.glGetIntegerv(0x84FF, &maxAniso); // GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
                sMax = static_cast<float>(maxAniso < 16 ? maxAniso : 16);
                break;
            }
        }
    }
    if (sAniso && sMax > 1.0f && upscaled)
    {
        gl.glTexParameterf(GL_TEXTURE_2D, 0x84FE, sMax < 8.0f ? sMax : 8.0f); // GL_TEXTURE_MAX_ANISOTROPY_EXT
    }
}

static SpriteTex* FindSpriteEntry(const void* pKey)
{
    const int index = FindSpriteIndex(pKey);
    if (index < 0 || static_cast<size_t>(index) >= sSpriteTextures.size())
    {
        return nullptr;
    }
    return &sSpriteTextures[static_cast<size_t>(index)];
}

// The car sprite pixel analyzer. The sprite is already lit: the body paint is brighter on the roof and darker in
// the shade, and chrome, glass and lamps are painted into the same pixels. This pass separates those layers: the
// paint's baked gradient is flattened to one sampled base colour while the local high-pass detail (panel lines,
// vents, dither) survives, and everything that is not paint (stripes, glass, lamps, tyres, trim) is left alone. The
// model renderer then lights the flat paint with the level's lamps/sun and adds the dynamic reflections in Shade.
struct CarSample
{
    float mR, mG, mB, mLum;
};

static float PixelR(unsigned int c)
{
    return static_cast<float>(c & 0xFFu) / 255.0f;
}
static float PixelG(unsigned int c)
{
    return static_cast<float>((c >> 8) & 0xFFu) / 255.0f;
}
static float PixelB(unsigned int c)
{
    return static_cast<float>((c >> 16) & 0xFFu) / 255.0f;
}
static float PixelLum(unsigned int c)
{
    return 0.299f * PixelR(c) + 0.587f * PixelG(c) + 0.114f * PixelB(c);
}
static unsigned int PackRGB(float r, float g, float b, unsigned int alpha)
{
    const auto channel = [](float v) -> unsigned int
    {
        const int i = static_cast<int>(v * 255.0f + (v >= 0.0f ? 0.5f : -0.5f));
        return static_cast<unsigned int>(i < 0 ? 0 : (i > 255 ? 255 : i));
    };
    return alpha | (channel(b) << 16) | (channel(g) << 8) | channel(r);
}
static float MedianOf(std::vector<float>& values)
{
    if (values.empty())
    {
        return 0.0f;
    }
    const size_t middle = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + middle, values.end());
    return values[middle];
}
static int NearestCentre(const CarSample centres[5], const CarSample& sample)
{
    int best = 0;
    float bestDistance = -1.0f;
    for (int i = 0; i < 5; i++)
    {
        const float dr = sample.mR - centres[i].mR;
        const float dg = sample.mG - centres[i].mG;
        const float db = sample.mB - centres[i].mB;
        const float d = dr * dr + dg * dg + db * db;
        if (bestDistance < 0.0f || d < bestDistance)
        {
            bestDistance = d;
            best = i;
        }
    }
    return best;
}

// ---- the per-pixel material model of a car sprite (turn 384) ----
// Eight materials, the same list as tools/cars/spriteanalysis.py (MATERIAL_NAMES): paint, glass, chrome, trim (the
// neutral mid-tone: bumper bars, grilles, bare metal), dark (tyres, shut lines, shadows, the outline) and the three
// lens colours (white / cream, amber / red, the emergency bar's blue). Every opaque pixel gets a weight for each
// from its own colour against the paint model (luminance ratio, relative saturation, chroma distance, local contrast
// over a 9x9 window, texture and where it sits along the body), and then four bilateral mean-field passes let its
// neighbours vote for their own material, weighted by colour similarity: a dithered speckle joins the material
// around it while a real colour edge (a white lamp on brown paint, glass beside a chrome strip) keeps sharp. The
// weights decide what is paint — the lacquer's mask — what is glass, the roof's flat colour, and which pixels each
// part's colour is sampled from (CarPartColours).
enum CarMaterial
{
    kCarMatPaint = 0,
    kCarMatGlass,
    kCarMatChrome,
    kCarMatTrim,
    kCarMatDark,
    kCarMatLampWhite,
    kCarMatLampWarm,
    kCarMatLampCool,
    kCarMatCount
};

static float CarMatRamp(float v, float lo, float hi)
{
    if (hi <= lo)
    {
        return v >= hi ? 1.0f : 0.0f;
    }
    const float t = (v - lo) / (hi - lo);
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}

static float CarMatWindow(float v, float lo, float hi, float softLo, float softHi)
{
    return CarMatRamp(v, lo - softLo, lo) * (1.0f - CarMatRamp(v, hi, hi + softHi));
}

struct CarMaterialMap
{
    int mW = 0, mH = 0;
    int mX0 = 0, mY0 = 0, mX1 = -1, mY1 = -1;   // the opaque rectangle (inclusive)
    std::vector<float> mProb;                    // w*h*kCarMatCount posterior weights (0 on a transparent pixel)
    std::vector<unsigned char> mLabel;           // dominant material, 255 on a transparent pixel
    std::vector<unsigned char> mNearEdge;        // 1 on the silhouette ring (a transparent pixel within 1 px)
    std::vector<int> mRowLeft, mRowRight;        // the opaque span of every row
    int mRoofTop = -1, mRoofBottom = -1, mRuns = 0;
    bool mCanopy = false;
};

// The bilateral neighbour weight of two 8-bit colours, by their squared distance: the same expf the analysed
// sprite used, one table for all sprites (3*255^2 entries, built on first use).
static const float* CarBilateralWeightLut()
{
    static const std::vector<float> sLut = [] {
        const float sigma2 = 2.0f * 0.16f * 0.16f;
        std::vector<float> lut(3 * 255 * 255 + 1);
        for (size_t d = 0; d < lut.size(); d++)
        {
            lut[d] = expf(-(static_cast<float>(d) / 65025.0f) / sigma2);
        }
        return lut;
    }();
    return sLut.data();
}

static float CarMatProb(const CarMaterialMap& map, int material, size_t at)
{
    return map.mProb[at * kCarMatCount + static_cast<size_t>(material)];
}

// The weighted median colour of the pixels `weightAt` gives a positive weight to: every channel is sorted over them
// and read where the accumulated weight passes half of the total. False when fewer than `minPixels` carry weight.
template <typename WeightAt>
static bool CarWeightedColour(const std::vector<unsigned int>& pixels, size_t count, WeightAt weightAt,
                              int minPixels, float out[3], int* pUsed = nullptr)
{
    int used = 0;
    float total = 0.0f;
    for (size_t i = 0; i < count; i++)
    {
        const float wgt = weightAt(i);
        if (wgt > 0.0f)
        {
            used++;
            total += wgt;
        }
    }
    if (pUsed)
    {
        *pUsed = used;
    }
    if (used < minPixels || total <= 0.0f)
    {
        return false;
    }
    std::vector<std::pair<float, float>> entries;
    entries.reserve(static_cast<size_t>(used));
    for (int channel = 0; channel < 3; channel++)
    {
        entries.clear();
        for (size_t i = 0; i < count; i++)
        {
            const float wgt = weightAt(i);
            if (wgt > 0.0f)
            {
                entries.emplace_back(static_cast<float>((pixels[i] >> (channel * 8)) & 0xFFu), wgt);
            }
        }
        std::sort(entries.begin(), entries.end(),
                  [](const std::pair<float, float>& a, const std::pair<float, float>& b) { return a.first < b.first; });
        float acc = 0.0f;
        size_t pick = entries.size() - 1;
        for (size_t k = 0; k < entries.size(); k++)
        {
            acc += entries[k].second;
            if (acc >= total * 0.5f)
            {
                pick = k;
                break;
            }
        }
        out[channel] = entries[pick].first / 255.0f;
    }
    return true;
}

// Chroma of a colour in a luma-separated YCbCr-like space, scaled to match the old normalized-rgb distance on
// mid tones. Dividing by r+g+b made the chroma distance explode for dark paints and shadows (one palette step
// changed it by a third), so dark glass, tyres and shaded paint moved between classes with tiny brightness changes.
static void CarChroma(float r, float g, float b, float* pCr, float* pCb)
{
    const float l = 0.299f * r + 0.587f * g + 0.114f * b;
    *pCr = (r - l) * 0.85f;
    *pCb = (b - l) * 0.85f;
}

// Builds the material map of one sprite: the unary weights of every pixel and their bilateral relaxation. `base` is
// the k-means paint base the caller sampled — the paint model every pixel is scored against.
static void BuildCarMaterialMap(const std::vector<unsigned int>& pixels, int w, int h, const float base[3],
                                CarMaterialMap* pMap)
{
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    CarMaterialMap& map = *pMap;
    map.mW = w;
    map.mH = h;
    map.mProb.assign(count * kCarMatCount, 0.0f);
    map.mLabel.assign(count, 255);
    map.mNearEdge.assign(count, 0);
    map.mRowLeft.assign(static_cast<size_t>(h), w);
    map.mRowRight.assign(static_cast<size_t>(h), -1);
    const float paintLum = std::max(0.05f, 0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2]);
    const float baseMax = std::max(base[0], std::max(base[1], base[2]));
    const float baseMin = std::min(base[0], std::min(base[1], base[2]));
    const float baseSat = std::max(0.08f, baseMax > 1e-4f ? (baseMax - baseMin) / baseMax : 0.0f);
    const float baseSum = std::max(1e-4f, base[0] + base[1] + base[2]);
    const float br = base[0] / baseSum, baseB = base[2] / baseSum;
    float baseCr = 0.0f, baseCb = 0.0f;
    CarChroma(base[0], base[1], base[2], &baseCr, &baseCb);

    std::vector<unsigned char> opaque(count, 0);
    std::vector<float> lum(count, 0.0f), sat(count, 0.0f), cdist(count, 0.0f), ratio(count, 0.0f);
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const unsigned int colour = pixels[at];
            if ((colour >> 24) == 0u)
            {
                continue;
            }
            opaque[at] = 1;
            const float r = PixelR(colour), g = PixelG(colour), b = PixelB(colour);
            const float l = 0.299f * r + 0.587f * g + 0.114f * b;
            lum[at] = l;
            const float hi = std::max(r, std::max(g, b));
            const float lo = std::min(r, std::min(g, b));
            sat[at] = hi > 1e-4f ? (hi - lo) / hi : 0.0f;
            float cr = 0.0f, cb = 0.0f;
            CarChroma(r, g, b, &cr, &cb);
            const float dcr = cr - baseCr, dcb = cb - baseCb;
            cdist[at] = std::sqrt(dcr * dcr + dcb * dcb);
            ratio[at] = l / paintLum;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    }
    map.mX0 = x0;
    map.mY0 = y0;
    map.mX1 = x1;
    map.mY1 = y1;
    if (x1 < x0 || y1 < y0)
    {
        return;
    }
    const int length = y1 - y0 + 1;
    for (int y = y0; y <= y1; y++)
    {
        for (int x = x0; x <= x1; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!opaque[at])
            {
                continue;
            }
            if (x < map.mRowLeft[static_cast<size_t>(y)])
            {
                map.mRowLeft[static_cast<size_t>(y)] = x;
            }
            if (x > map.mRowRight[static_cast<size_t>(y)])
            {
                map.mRowRight[static_cast<size_t>(y)] = x;
            }
        }
    }
    // The silhouette ring: an opaque pixel with a transparent neighbour (or the canvas edge) in its 3x3 window. The
    // dark outline the art draws all round the car — never glass, never a lamp.
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!opaque[at])
            {
                continue;
            }
            bool nearEdge = false;
            for (int dy = -1; dy <= 1 && !nearEdge; dy++)
            {
                const int ny = y + dy;
                for (int dx = -1; dx <= 1; dx++)
                {
                    const int nx = x + dx;
                    if (nx < 0 || nx >= w || ny < 0 || ny >= h || !opaque[static_cast<size_t>(ny) * w + nx])
                    {
                        nearEdge = true;
                        break;
                    }
                }
            }
            map.mNearEdge[at] = nearEdge ? 1 : 0;
        }
    }
    // Preliminary glass rows, by the chroma rule the class map always used: the cabin rows and the roof band the
    // priors and the roof colour need come from here, before the soft model has decided anything.
    std::vector<unsigned char> rowGlass(static_cast<size_t>(h), 0);
    {
        const int gx0 = w / 3;
        const int gx1 = w - w / 3;
        const int need = std::max(2, (gx1 - gx0 + 5) / 6);
        for (int y = 1; y < h - 1; y++)
        {
            int glass = 0;
            for (int x = gx0; x < gx1; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (!opaque[at] || map.mNearEdge[at])
                {
                    continue;
                }
                const bool paintLike = cdist[at] < 0.13f && ratio[at] > 0.42f && ratio[at] < 2.05f &&
                                       lum[at] > 0.06f && sat[at] >= baseSat * 0.60f;
                const bool glassLike = !paintLike && lum[at] < paintLum * 1.60f && sat[at] < baseSat * 0.65f;
                if (glassLike)
                {
                    glass++;
                }
            }
            rowGlass[static_cast<size_t>(y)] = glass >= need ? 1 : 0;
        }
        if (getenv("REG2_3D_CARPAINTDBG2"))
        {
            fprintf(stderr, "[carpaint] rows %dx%d need %d base %.3f %.3f %.3f sat %.3f lum %.3f: ", w, h, need,
                    base[0], base[1], base[2], baseSat, paintLum);
            for (int y = 0; y < h; y++)
            {
                fputc(rowGlass[static_cast<size_t>(y)] ? '#' : '.', stderr);
            }
            fputc('\n', stderr);
        }
    }
    // The glass runs: the rows between them are the roof band, a single long run is a canopy (the whole cabin glass);
    // the first run and the last are the two screens either way.
    const int runMin = std::max(2, h / 16);
    struct GlassRuns
    {
        int mCount = 0, mFirstStart = -1, mFirstEnd = -1, mLastStart = -1, mSpanStart = -1, mSpanEnd = -1;
    };
    const auto scanRuns = [&](const std::vector<unsigned char>& rows) -> GlassRuns
    {
        GlassRuns out;
        int start = -1;
        for (int y = 1; y <= h; y++)
        {
            const bool on = y < h - 1 && rows[static_cast<size_t>(y)] != 0;
            if (on && start < 0)
            {
                start = y;
            }
            else if (!on && start >= 0)
            {
                const int runEnd = y - 1;
                if (runEnd - start + 1 >= runMin)
                {
                    if (out.mCount == 0)
                    {
                        out.mFirstStart = start;
                        out.mFirstEnd = runEnd;
                        out.mSpanStart = start;
                    }
                    out.mLastStart = start;
                    out.mSpanEnd = runEnd;
                    out.mCount++;
                }
                start = -1;
            }
        }
        return out;
    };
    GlassRuns found = scanRuns(rowGlass);
    int firstStart = found.mFirstStart, firstEnd = found.mFirstEnd, lastStart = found.mLastStart;
    int spanStart = found.mSpanStart, spanEnd = found.mSpanEnd, runs = found.mCount;
    map.mRuns = runs;
    std::vector<unsigned char> cabinRow(static_cast<size_t>(h), 0), screenRow(static_cast<size_t>(h), 0),
        roofRow(static_cast<size_t>(h), 0);
    if (runs >= 2 && lastStart - firstEnd >= 2)
    {
        map.mRoofTop = firstEnd + 1;
        map.mRoofBottom = lastStart - 1;
        for (int y = firstStart; y <= firstEnd; y++)
        {
            screenRow[static_cast<size_t>(y)] = 1;
        }
        for (int y = lastStart; y <= spanEnd; y++)
        {
            screenRow[static_cast<size_t>(y)] = 1;
        }
        for (int y = spanStart; y <= spanEnd; y++)
        {
            cabinRow[static_cast<size_t>(y)] = 1;
        }
        for (int y = map.mRoofTop; y <= map.mRoofBottom; y++)
        {
            roofRow[static_cast<size_t>(y)] = 1;
        }
    }
    else if (runs >= 1 && spanEnd - spanStart >= 7)
    {
        const int span = spanEnd - spanStart + 1;
        map.mRoofTop = spanStart + static_cast<int>(static_cast<float>(span) * 0.28f);
        map.mRoofBottom = spanEnd - static_cast<int>(static_cast<float>(span) * 0.28f);
        for (int y = spanStart; y <= spanEnd; y++)
        {
            screenRow[static_cast<size_t>(y)] = 1;
            cabinRow[static_cast<size_t>(y)] = 1;
        }
        map.mCanopy = true;
    }
    bool anyCabin = false, anyScreen = false;
    for (int y = 0; y < h; y++)
    {
        anyCabin = anyCabin || cabinRow[static_cast<size_t>(y)] != 0;
        anyScreen = anyScreen || screenRow[static_cast<size_t>(y)] != 0;
    }
    // The soft priors: the cabin rows (1 inside, falling off over 7.5 % of the length, floor 0.25) and the screen
    // rows (5.5 %, floor 0.10); the end zones (17 % each) are taken per row below.
    std::vector<float> cabinPrior(static_cast<size_t>(h), 0.55f), screenPrior(static_cast<size_t>(h), 0.55f);
    if (anyCabin)
    {
        for (int y = 0; y < h; y++)
        {
            int dist = h;
            for (int r = 0; r < h; r++)
            {
                if (cabinRow[static_cast<size_t>(r)] && std::abs(y - r) < dist)
                {
                    dist = std::abs(y - r);
                }
            }
            const float t = static_cast<float>(dist) / (0.075f * static_cast<float>(length));
            cabinPrior[static_cast<size_t>(y)] = std::max(expf(-t * t), 0.25f);
        }
    }
    if (anyScreen)
    {
        for (int y = 0; y < h; y++)
        {
            int dist = h;
            for (int r = 0; r < h; r++)
            {
                if (screenRow[static_cast<size_t>(r)] && std::abs(y - r) < dist)
                {
                    dist = std::abs(y - r);
                }
            }
            const float t = static_cast<float>(dist) / (0.055f * static_cast<float>(length));
            screenPrior[static_cast<size_t>(y)] = std::max(expf(-t * t), 0.10f);
        }
    }
    else
    {
        screenPrior = cabinPrior;
    }
    const int endBand = std::max(3, static_cast<int>(static_cast<float>(length) * 0.17f + 0.5f));
    std::vector<float> endZone(static_cast<size_t>(h), 0.0f);
    for (int y = y0; y <= y1; y++)
    {
        endZone[static_cast<size_t>(y)] = (y < y0 + endBand || y > y1 - endBand) ? 1.0f : 0.0f;
    }
    const float centreX = 0.5f * static_cast<float>(x0 + x1);
    std::vector<float> rowHalf(static_cast<size_t>(h), 1.0f);
    for (int y = y0; y <= y1; y++)
    {
        if (map.mRowRight[static_cast<size_t>(y)] >= map.mRowLeft[static_cast<size_t>(y)])
        {
            rowHalf[static_cast<size_t>(y)] =
                std::max(1.0f, static_cast<float>(map.mRowRight[static_cast<size_t>(y)] -
                                                  map.mRowLeft[static_cast<size_t>(y)] + 2) * 0.5f);
        }
    }
    // Texture: a smooth panel (glass, a painted roof) against a ribbed bed or a dithered edge; and the local
    // contrast (luminance minus the darkest pixel in a 9x9 window) that says whether a pixel is a lit element.
    std::vector<float> smooth(count, 0.0f), contrast(count, 0.0f);
    for (int y = y0; y <= y1; y++)
    {
        for (int x = x0; x <= x1; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!opaque[at])
            {
                continue;
            }
            float s1 = 0.0f, s2 = 0.0f, wsum = 0.0f;
            for (int dy = -1; dy <= 1; dy++)
            {
                const int ny = y + dy;
                if (ny < 0 || ny >= h)
                {
                    continue;
                }
                for (int dx = -1; dx <= 1; dx++)
                {
                    const int nx = x + dx;
                    if (nx < 0 || nx >= w)
                    {
                        continue;
                    }
                    const size_t n = static_cast<size_t>(ny) * w + nx;
                    if (!opaque[n])
                    {
                        continue;
                    }
                    s1 += lum[n];
                    s2 += lum[n] * lum[n];
                    wsum += 1.0f;
                }
            }
            const float lm = wsum > 0.0f ? s1 / wsum : lum[at];
            const float lv = wsum > 0.0f ? s2 / wsum - lm * lm : 0.0f;
            const float lstd = std::sqrt(std::max(lv, 0.0f));
            const float lLeft = (x > 0 && opaque[at - 1]) ? lum[at - 1] : 0.0f;
            const float lRight = (x + 1 < w && opaque[at + 1]) ? lum[at + 1] : 0.0f;
            const float lUp = (y > 0 && opaque[at - w]) ? lum[at - w] : 0.0f;
            const float lDown = (y + 1 < h && opaque[at + w]) ? lum[at + w] : 0.0f;
            const float gx = lLeft - lRight;
            const float gy = lUp - lDown;
            const float grad = std::sqrt(gx * gx + gy * gy);
            smooth[at] = expf(-(lstd / 0.12f) * (lstd / 0.12f)) * expf(-(grad / 0.22f) * (grad / 0.22f));
            float lo = 1.0f;
            for (int dy = -4; dy <= 4; dy++)
            {
                int ny = y + dy;
                ny = ny < 0 ? 0 : (ny >= h ? h - 1 : ny);
                for (int dx = -4; dx <= 4; dx++)
                {
                    int nx = x + dx;
                    nx = nx < 0 ? 0 : (nx >= w ? w - 1 : nx);
                    const size_t n = static_cast<size_t>(ny) * w + nx;
                    const float v = opaque[n] ? lum[n] : 1.0f;
                    if (v < lo)
                    {
                        lo = v;
                    }
                }
            }
            contrast[at] = std::min(1.0f, std::max(0.0f, lum[at] - lo));
        }
    }
    // Unary scores of the eight materials.
    std::vector<float> data(count * kCarMatCount, 0.0f);
    const float baseR = br;
    for (int y = y0; y <= y1; y++)
    {
        const float screenRowPrior = screenPrior[static_cast<size_t>(y)];
        const float cabinRowPrior = cabinPrior[static_cast<size_t>(y)];
        const float endRow = endZone[static_cast<size_t>(y)];
        for (int x = x0; x <= x1; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!opaque[at])
            {
                continue;
            }
            const float r = PixelR(pixels[at]), g = PixelG(pixels[at]), b = PixelB(pixels[at]);
            const float l = lum[at], s = sat[at], cd = cdist[at], rel = ratio[at];
            const float nsat = s / baseSat;
            const float absX = std::fabs((static_cast<float>(x) - centreX) / rowHalf[static_cast<size_t>(y)]);
            float glassPrior = screenRowPrior;
            if (roofRow[static_cast<size_t>(y)])
            {
                const float flank = CarMatRamp(absX, 0.45f, 0.62f) * (1.0f - CarMatRamp(absX, 0.80f, 0.95f));
                glassPrior = std::max(glassPrior, flank);
            }
            if (map.mCanopy)
            {
                glassPrior = std::max(glassPrior, cabinRowPrior);
            }
            const float edge = map.mNearEdge[at] ? 1.0f : 0.0f;

            // paint: a neutral paint (white / silver, base saturation below 0.30) is told by chroma alone — its
            // shade can be a blue-grey more saturated than the lit paint
            float sp = expf(-(cd / 0.11f) * (cd / 0.11f));
            sp *= CarMatWindow(rel, 0.42f, 2.60f, 0.12f, 0.8f);
            sp *= baseSat < 0.30f ? 1.0f : CarMatRamp(nsat, 0.45f, 0.75f);
            sp *= CarMatRamp(l, 0.04f, 0.10f);

            // glass: neutral and dark (relative to the paint), cooler than the paint (a blue reflection), or a
            // bright neutral reflection inside the cabin rows
            const float neutralG = 1.0f - 0.85f * CarMatRamp(nsat, 0.68f, 1.02f);
            const float cool = CarMatRamp((b - r) - std::max(0.0f, baseB - baseR), 0.0f, 0.08f);
            const float darkGl = neutralG * CarMatWindow(rel, 0.12f, 0.95f, 0.08f, 0.30f) * glassPrior;
            const float coolGl = cool * (1.0f - 0.9f * CarMatRamp(s, 0.30f, 0.45f)) *
                                 CarMatWindow(rel, 0.15f, 2.70f, 0.08f, 0.50f) *
                                 (0.35f + 0.65f * screenRowPrior);
            const float brightGl =
                neutralG * CarMatWindow(rel, 0.50f, 2.50f, 0.20f, 0.70f) * screenRowPrior * 0.85f;
            const float notPaintHue =
                baseSat < 0.30f ? 1.0f : (1.0f - 0.85f * expf(-(cd / 0.12f) * (cd / 0.12f)));
            float gl = std::max(std::max(darkGl, coolGl), brightGl) * (1.0f - 0.65f * sp) * notPaintHue;
            gl = gl < 0.0f ? 0.0f : (gl > 1.0f ? 1.0f : gl);
            gl *= 0.25f + 0.75f * smooth[at];
            gl *= 1.0f + 0.7f * glassPrior * neutralG;

            // chrome, trim, dark
            float ch = expf(-(s / 0.20f) * (s / 0.20f));
            ch *= CarMatRamp(rel, 1.05f, 1.55f) * (1.0f - 0.85f * sp) * CarMatRamp(l, 0.42f, 0.62f);
            ch *= 1.0f - 0.35f * glassPrior;

            float tr = expf(-(s / 0.28f) * (s / 0.28f));
            tr *= CarMatWindow(rel, 0.25f, 1.15f, 0.15f, 0.4f) * (1.0f - 0.85f * sp) * (1.0f - 0.45f * glassPrior);

            float dk = 1.0f - CarMatRamp(rel, 0.45f, 0.72f);
            dk = std::max(dk, 1.0f - CarMatRamp(l, 0.07f, 0.14f));
            dk *= 1.0f - 0.5f * CarMatRamp(sp, 0.3f, 0.8f);
            dk *= 1.0f - 0.45f * glassPrior * neutralG;

            // lamps: a white/cream lens (neutral and bright), a warm amber/red one, and the cool emergency bar
            float lw = CarMatRamp(l, 0.55f, 0.78f) * (1.0f - CarMatRamp(s, 0.20f, 0.35f)) *
                       CarMatRamp(contrast[at], 0.12f, 0.34f);
            lw *= (1.0f - 0.95f * sp) * (0.15f + 0.85f * endRow);
            const float warmBase = CarMatRamp(s, 0.28f, 0.45f) * CarMatRamp(r - b, 0.10f, 0.22f);
            float lww = warmBase * CarMatRamp(l, 0.40f, 0.60f) * CarMatRamp(contrast[at], 0.08f, 0.28f);
            lww *= (1.0f - 0.95f * sp) * (0.15f + 0.85f * endRow);
            float lc = CarMatRamp(b - r, 0.16f, 0.32f) * CarMatRamp(s, 0.32f, 0.50f) *
                       CarMatRamp(l, 0.25f, 0.45f);
            lc *= CarMatRamp(contrast[at], 0.08f, 0.25f) * (1.0f - 0.85f * sp) * (0.4f + 0.6f * endRow);

            // the outline ring is never glass and never a lamp
            gl *= 1.0f - 0.95f * edge;
            lw *= 1.0f - 0.95f * edge;
            lww *= 1.0f - 0.95f * edge;
            lc *= 1.0f - 0.95f * edge;

            float scores[kCarMatCount] = {sp, gl, ch, tr, dk, lw, lww, lc};
            float total = 0.0f;
            for (int k = 0; k < kCarMatCount; k++)
            {
                scores[k] = std::min(1.0f, std::max(0.0f, scores[k]));
                total += scores[k];
            }
            if (total > 1e-5f)
            {
                for (int k = 0; k < kCarMatCount; k++)
                {
                    data[at * kCarMatCount + static_cast<size_t>(k)] = scores[k] / total;
                }
            }
            else
            {
                for (int k = 0; k < kCarMatCount; k++)
                {
                    data[at * kCarMatCount + static_cast<size_t>(k)] = 1.0f / static_cast<float>(kCarMatCount);
                }
            }
        }
    }
    // Bilateral mean-field relaxation: the neighbours (a 5x5 window) vote for their own material with a weight from
    // their colour similarity, four passes.
    std::vector<float> logData(count * kCarMatCount, 0.0f);
    for (size_t at = 0; at < count; at++)
    {
        for (int k = 0; k < kCarMatCount; k++)
        {
            logData[at * kCarMatCount + static_cast<size_t>(k)] =
                logf(std::max(data[at * kCarMatCount + static_cast<size_t>(k)], 1e-4f));
        }
    }
    std::vector<float> prob = data;
    std::vector<float> num(count * kCarMatCount, 0.0f), den(count, 0.0f);
    // Turn 910: the bilateral vote's colour weight is expf(-(dr^2+dg^2+db^2)/sigma2) over two 8-bit pixels — an
    // exact integer squared distance of at most 3*255^2 — and it was most of the per-sprite analysis: a few hundred
    // thousand expf calls, 2-4 ms for one car, a dropped frame the first time a car colour is drawn. One table of
    // the same values, indexed by the distance, replaces every call.
    const float* const colourLut = CarBilateralWeightLut();
    const float spatial2 = 2.0f * 1.15f * 1.15f;
    for (int iteration = 0; iteration < 4; iteration++)
    {
        std::fill(num.begin(), num.end(), 0.0f);
        std::fill(den.begin(), den.end(), 0.0f);
        for (int dy = -2; dy <= 2; dy++)
        {
            for (int dx = -2; dx <= 2; dx++)
            {
                if (dy == 0 && dx == 0)
                {
                    continue;
                }
                const float spatial = expf(-static_cast<float>(dy * dy + dx * dx) / spatial2);
                for (int y = y0; y <= y1; y++)
                {
                    const int ny = y + dy;
                    if (ny < y0 || ny > y1)
                    {
                        continue;
                    }
                    for (int x = x0; x <= x1; x++)
                    {
                        const int nx = x + dx;
                        if (nx < x0 || nx > x1)
                        {
                            continue;
                        }
                        const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                        if (!opaque[at])
                        {
                            continue;
                        }
                        const size_t nat = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                        if (!opaque[nat])
                        {
                            continue;
                        }
                        const int dr = static_cast<int>(pixels[at] & 0xFFu) - static_cast<int>(pixels[nat] & 0xFFu);
                        const int dg = static_cast<int>((pixels[at] >> 8) & 0xFFu) -
                                       static_cast<int>((pixels[nat] >> 8) & 0xFFu);
                        const int db = static_cast<int>((pixels[at] >> 16) & 0xFFu) -
                                       static_cast<int>((pixels[nat] >> 16) & 0xFFu);
                        const float wgt = spatial * colourLut[static_cast<size_t>(dr * dr + dg * dg + db * db)];
                        den[at] += wgt;
                        for (int k = 0; k < kCarMatCount; k++)
                        {
                            num[at * kCarMatCount + static_cast<size_t>(k)] +=
                                wgt * prob[nat * kCarMatCount + static_cast<size_t>(k)];
                        }
                    }
                }
            }
        }
        for (size_t at = 0; at < count; at++)
        {
            if (!opaque[at])
            {
                for (int k = 0; k < kCarMatCount; k++)
                {
                    prob[at * kCarMatCount + static_cast<size_t>(k)] = 0.0f;
                }
                continue;
            }
            const float inv = den[at] > 1e-6f ? 1.0f / den[at] : 0.0f;
            float logits[kCarMatCount];
            float top = -1e30f;
            for (int k = 0; k < kCarMatCount; k++)
            {
                logits[k] = logData[at * kCarMatCount + static_cast<size_t>(k)] +
                            2.2f * num[at * kCarMatCount + static_cast<size_t>(k)] * inv;
                if (logits[k] > top)
                {
                    top = logits[k];
                }
            }
            float sum = 0.0f;
            for (int k = 0; k < kCarMatCount; k++)
            {
                logits[k] = expf(logits[k] - top);
                sum += logits[k];
            }
            const float norm = sum > 1e-6f ? 1.0f / sum : 1.0f / static_cast<float>(kCarMatCount);
            for (int k = 0; k < kCarMatCount; k++)
            {
                prob[at * kCarMatCount + static_cast<size_t>(k)] = logits[k] * norm;
            }
        }
    }
    map.mProb.swap(prob);
    for (size_t at = 0; at < count; at++)
    {
        if (!opaque[at])
        {
            map.mLabel[at] = 255;
            continue;
        }
        int best = 0;
        float bestP = -1.0f;
        for (int k = 0; k < kCarMatCount; k++)
        {
            const float v = map.mProb[at * kCarMatCount + static_cast<size_t>(k)];
            if (v > bestP)
            {
                bestP = v;
                best = k;
            }
        }
        map.mLabel[at] = static_cast<unsigned char>(best);
    }
    // Turn 385: the preliminary glass rows come from the old chroma rule, which is measured against the paint base
    // and breaks on a remap that recolours the art — a saturated body paint with violet windows reads as "not
    // glass" on the highlight rows of the canopy, the band between the two screens collapses to a row and the roof
    // loses its colour (BuildCarSheet then fills the roof region with lacquer). Where that left no usable band, the
    // rows are re-read from the model's own glass labels: the rows the classifier called glass are the screens or
    // the whole canopy, the paint rows between them are the roof band.
    {
        std::vector<unsigned char> modelRows(static_cast<size_t>(h), 0);
        const int gx0 = w / 3;
        const int gx1 = w - w / 3;
        const int need = std::max(2, (gx1 - gx0 + 5) / 6);
        for (int y = 1; y < h - 1; y++)
        {
            int glass = 0;
            for (int x = gx0; x < gx1; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (opaque[at] && !map.mNearEdge[at] && map.mLabel[at] == kCarMatGlass)
                {
                    glass++;
                }
            }
            modelRows[static_cast<size_t>(y)] = glass >= need ? 1 : 0;
        }
        if (getenv("REG2_3D_CARPAINTDBG2"))
        {
            fprintf(stderr, "[carpaint] model %dx%d: ", w, h);
            for (int y = 0; y < h; y++)
            {
                fputc(modelRows[static_cast<size_t>(y)] ? '#' : '.', stderr);
            }
            fputc('\n', stderr);
        }
        // The model's labels only stand in where the chroma rule left nothing usable: the classifier is stricter
        // than the row rule on a dim window (the Romero's windscreen is grey paint to it), so overwriting a real
        // band with its rows painted the roof in glass colour. A band thinner than `minBand` rows is not a roof
        // either — that is the highlight row that split the remapped canopy in two.
        const GlassRuns model = scanRuns(modelRows);
        const int minBand = std::max(3, length / 12);
        const int prelimBand = found.mCount >= 2 ? found.mLastStart - found.mFirstEnd - 1 : 0;
        const bool prelimRoof = found.mCount >= 2 && prelimBand >= minBand;
        const bool prelimCanopy = found.mCount == 1 && found.mSpanEnd - found.mSpanStart >= 7;
        if (!prelimRoof && !prelimCanopy)
        {
            const int modelBand = model.mCount >= 2 ? model.mLastStart - model.mFirstEnd - 1 : 0;
            // A band the classifier calls paint (the roof the artist painted) is a roof; the gap between two runs
            // that is dark trim or glass is just another window (the U-Jerk's cab back) and stays unroofed — its
            // faces then wear the lacquer, the body colour.
            bool bandIsPaint = false;
            if (model.mCount >= 2 && modelBand >= minBand)
            {
                int inBand = 0, paintedInBand = 0;
                for (int y = model.mFirstEnd + 1; y < model.mLastStart; y++)
                {
                    for (int x = gx0; x < gx1; x++)
                    {
                        const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                        if (!opaque[at] || map.mNearEdge[at])
                        {
                            continue;
                        }
                        inBand++;
                        if (map.mLabel[at] == kCarMatPaint)
                        {
                            paintedInBand++;
                        }
                    }
                }
                bandIsPaint = inBand > 0 && paintedInBand * 2 >= inBand;
            }
            if (bandIsPaint)
            {
                map.mRuns = model.mCount;
                map.mRoofTop = model.mFirstEnd + 1;
                map.mRoofBottom = model.mLastStart - 1;
                map.mCanopy = false;
            }
            else if (model.mCount == 0 && found.mCount >= 1 && found.mSpanEnd - found.mSpanStart >= 7)
            {
                // The classifier sees no glass row at all: the art paints its windows in the body colour (the Cop
                // Car's white roof — the chroma rule reads the whole light cabin as glass-like and the painted light
                // bar splits the run in two, leaving a one-row band). The chroma span is the cabin then, trimmed at
                // both ends where the screens are, and the roof is the paint the classifier saw between them.
                const int span = found.mSpanEnd - found.mSpanStart + 1;
                map.mRuns = 0;
                map.mRoofTop = found.mSpanStart + static_cast<int>(static_cast<float>(span) * 0.28f);
                map.mRoofBottom = found.mSpanEnd - static_cast<int>(static_cast<float>(span) * 0.28f);
                map.mCanopy = false;
            }
            else if (model.mCount == 1 && model.mSpanEnd - model.mSpanStart >= 7)
            {
                const int span = model.mSpanEnd - model.mSpanStart + 1;
                map.mRuns = model.mCount;
                map.mRoofTop = model.mSpanStart + static_cast<int>(static_cast<float>(span) * 0.28f);
                map.mRoofBottom = model.mSpanEnd - static_cast<int>(static_cast<float>(span) * 0.28f);
                map.mCanopy = true;
            }
        }
    }
    // The roof band has to sit over the car's own middle third (row 0 is the sprite's rear): the roof the artist
    // paints is between the two screens. The Truck Cab's sprite draws its chassis behind the cab in near-black and
    // the U-Jerk's pickup bed is dark too; the classifier read those runs as a glass canopy and the sampled "roof"
    // came out black on the 3D cab (user: "dach powinien być w kolorze karoserii a nie czarny", turn 460). A band
    // whose middle lies outside the middle third is not the roof: the sheet's roof region then wears the lacquer.
    if (map.mRoofTop >= 0 && map.mRoofBottom >= map.mRoofTop)
    {
        const int centre = (map.mRoofTop + map.mRoofBottom) / 2;
        if (centre < h / 3 || centre > h - h / 3)
        {
            map.mRoofTop = -1;
            map.mRoofBottom = -1;
            map.mCanopy = false;
        }
    }
}

// The part colours of one sprite, sampled per material class (turn 384). `mHas[]` is false where the sprite had no
// pixel of that material; the slots are the CarColourSlot order: 0 paint, 1 trim/dark, 2 chrome, 3 tail lamp, 4 tyre
// rubber, 5 rim (derived by the caller), 6 headlamp lens, 7 bumper, 8 glass (turn 385).
struct CarPartColours
{
    float mColour[9][3];
    bool mHas[9];
};

static void SampleCarPartColours(const std::vector<unsigned int>& pixels, const CarMaterialMap& map,
                                 const float base[3], float shade, CarPartColours* pOut)
{
    const size_t count = pixels.size();
    for (int s = 0; s < 9; s++)
    {
        pOut->mHas[s] = false;
        pOut->mColour[s][0] = pOut->mColour[s][1] = pOut->mColour[s][2] = 0.0f;
    }
    pOut->mHas[0] = true;
    pOut->mColour[0][0] = base[0] * shade;
    pOut->mColour[0][1] = base[1] * shade;
    pOut->mColour[0][2] = base[2] * shade;
    const int w = map.mW;
    const int y0 = map.mY0, y1 = map.mY1;
    const int length = y1 - y0 + 1;
    const float paintLum = std::max(0.05f, 0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2]);
    // The art's first row is the car's rear and its last row the front (the sprite quad's uv 0 is the left-rear
    // corner): the lamp zones are the first and last 28 % of the body rows, the bumpers the first and last 12 %.
    const int lampBand = std::max(3, static_cast<int>(static_cast<float>(length) * 0.28f + 0.5f));
    const int bumpBand = std::max(3, static_cast<int>(static_cast<float>(length) * 0.12f + 0.5f));
    const auto rowOf = [w](size_t at) { return static_cast<int>(at / static_cast<size_t>(w)); };
    const auto colOf = [w](size_t at) { return static_cast<int>(at % static_cast<size_t>(w)); };
    const auto pixelSat = [&](size_t at) -> float
    {
        const unsigned int px = pixels[at];
        const float r = PixelR(px), g = PixelG(px), b = PixelB(px);
        const float hi = std::max(r, std::max(g, b));
        const float lo = std::min(r, std::min(g, b));
        return hi > 1e-4f ? (hi - lo) / hi : 0.0f;
    };
    // The lens class weights: every pass below picks the lens classes it accepts (a cop car's blue bar does not
    // decide the tail lamp while a red or amber lens is there) and whether the pixel has to sit in that end zone.
    const auto lensWeight = [&](size_t at, bool warm, bool white, bool cool) -> float
    {
        const unsigned char label = map.mLabel[at];
        float weight = 0.0f;
        if (warm && label == kCarMatLampWarm)
        {
            weight += CarMatProb(map, kCarMatLampWarm, at);
        }
        if (white && label == kCarMatLampWhite)
        {
            weight += CarMatProb(map, kCarMatLampWhite, at);
        }
        if (cool && label == kCarMatLampCool)
        {
            weight += CarMatProb(map, kCarMatLampCool, at);
        }
        return weight;
    };
    const auto endLensWeight = [&](size_t at, bool rear, bool warm, bool white, bool cool) -> float
    {
        const int y = rowOf(at);
        if (rear ? (y > y0 + lampBand - 1) : (y < y1 - lampBand + 1))
        {
            return 0.0f;
        }
        return lensWeight(at, warm, white, cool);
    };
    float colour[3];
    // 1 the dark parts (trim, underbody): the trim and dark classes together; the classes' own soft weights where
    // no pixel has either as its dominant material.
    {
        bool have = false;
        for (int pass = 0; pass < 2 && !have; pass++)
        {
            const auto weight = [&](size_t at) -> float
            {
                const unsigned char label = map.mLabel[at];
                const float p = CarMatProb(map, kCarMatTrim, at) + CarMatProb(map, kCarMatDark, at);
                if (pass == 0)
                {
                    return (label == kCarMatTrim || label == kCarMatDark) ? p : 0.0f;
                }
                return std::max(0.0f, p - 0.2f);
            };
            have = CarWeightedColour(pixels, count, weight, 8, colour);
        }
        if (have)
        {
            pOut->mHas[1] = true;
            memcpy(pOut->mColour[1], colour, sizeof(colour));
        }
    }
    // 8 the windows (turn 385): the glass class — the colour the artist drew the canopy in, which the remap recolours
    // with the rest of the palette (a violet canopy on a gold car). A handful of mislabelled pixels is not a window,
    // so the class needs a real area (a sixtieth of the canvas); the soft glass weight as a second pass. The art
    // paints its windscreen with a bright reflection — the median is capped in luminance (kGlassMaxLum) so the flat
    // 3D glass face takes the hue of the canopy without turning into a glowing slab; the shader adds its own sky
    // reflection. The caller keeps the smoked tint when the sprite has no glass pixel at all.
    {
        const int glassMin = std::max(16, static_cast<int>(count / 60));
        bool have = false;
        for (int pass = 0; pass < 2 && !have; pass++)
        {
            const auto weight = [&](size_t at) -> float
            {
                const unsigned char label = map.mLabel[at];
                const float p = CarMatProb(map, kCarMatGlass, at);
                if (pass == 0)
                {
                    return label == kCarMatGlass ? p : 0.0f;
                }
                return std::max(0.0f, p - 0.2f);
            };
            have = CarWeightedColour(pixels, count, weight, glassMin, colour);
        }
        if (have)
        {
            static const float kGlassMaxLum = 0.40f;
            const float lum = 0.299f * colour[0] + 0.587f * colour[1] + 0.114f * colour[2];
            if (lum > kGlassMaxLum)
            {
                const float scale = kGlassMaxLum / lum;
                colour[0] *= scale;
                colour[1] *= scale;
                colour[2] *= scale;
            }
            pOut->mHas[8] = true;
            memcpy(pOut->mColour[8], colour, sizeof(colour));
        }
    }
    // 2 chrome: the bright neutral class (a white lens as a weak second); where the sprite has no chrome at all — a
    // pale van whose every bright pixel is paint — the lit paint: the paint pixels above the paint's own brightness.
    {
        bool have = false;
        for (int pass = 0; pass < 3 && !have; pass++)
        {
            const auto weight = [&](size_t at) -> float
            {
                const unsigned char label = map.mLabel[at];
                if (pass == 0)
                {
                    if (label == kCarMatChrome)
                    {
                        return CarMatProb(map, kCarMatChrome, at);
                    }
                    return label == kCarMatLampWhite ? 0.5f * CarMatProb(map, kCarMatLampWhite, at) : 0.0f;
                }
                if (pass == 1)
                {
                    const float p = CarMatProb(map, kCarMatChrome, at) + 0.5f * CarMatProb(map, kCarMatLampWhite, at);
                    return std::max(0.0f, p - 0.2f);
                }
                if (label != kCarMatPaint)
                {
                    return 0.0f;
                }
                return CarMatProb(map, kCarMatPaint, at) *
                       CarMatRamp(PixelLum(pixels[at]) / paintLum, 1.02f, 1.30f);
            };
            have = CarWeightedColour(pixels, count, weight, 8, colour);
        }
        if (have)
        {
            pOut->mHas[2] = true;
            memcpy(pOut->mColour[2], colour, sizeof(colour));
        }
    }
    // 3 the tail lamp: the lens pixels at the rear end of the art — a warm (red / amber) lens first, a white reverse
    // light only when the rear has no warm one, then a warm lens from anywhere on the sprite. The cop bar's blue
    // never decides a lamp colour (the caller's reddest-of-the-rear-band sample stands in when nothing is found).
    {
        bool have = false;
        for (int pass = 0; pass < 3 && !have; pass++)
        {
            const auto weight = [&](size_t at) -> float
            {
                switch (pass)
                {
                case 0:
                    return endLensWeight(at, true, true, false, false);
                case 1:
                    return endLensWeight(at, true, true, true, false);
                default:
                    return lensWeight(at, true, false, false);
                }
            };
            have = CarWeightedColour(pixels, count, weight, 3, colour);
        }
        if (have)
        {
            pOut->mHas[3] = true;
            memcpy(pOut->mColour[3], colour, sizeof(colour));
        }
    }
    // 4 the tyre rubber: the dark class, neutral, inside the side bands of the silhouette (the wheels the art drew);
    // the neutral dark anywhere, then the dark class' soft weight, as fallbacks.
    {
        bool have = false;
        for (int pass = 0; pass < 3 && !have; pass++)
        {
            const auto weight = [&](size_t at) -> float
            {
                const unsigned char label = map.mLabel[at];
                const float p = CarMatProb(map, kCarMatDark, at);
                if (pass == 2)
                {
                    return std::max(0.0f, p - 0.2f);
                }
                if (label != kCarMatDark || pixelSat(at) >= 0.35f)
                {
                    return 0.0f;
                }
                if (pass == 1)
                {
                    return p;
                }
                const int y = rowOf(at), x = colOf(at);
                const int left = map.mRowLeft[static_cast<size_t>(y)];
                const int right = map.mRowRight[static_cast<size_t>(y)];
                const float band = 0.18f * static_cast<float>(right - left) + 1.0f;
                if (static_cast<float>(x) > static_cast<float>(left) + band &&
                    static_cast<float>(x) < static_cast<float>(right) - band)
                {
                    return 0.0f;
                }
                return p;
            };
            have = CarWeightedColour(pixels, count, weight, 6, colour);
        }
        if (have)
        {
            pOut->mHas[4] = true;
            memcpy(pOut->mColour[4], colour, sizeof(colour));
        }
    }
    // 6 the headlamp lens: a white or warm lens at the front end of the art, then a white lens from anywhere on the
    // sprite — a warm lens from the rear never passes for a headlamp, and the emergency bar's blue lens never does
    {
        bool have = false;
        for (int pass = 0; pass < 2 && !have; pass++)
        {
            const auto weight = [&](size_t at) -> float
            {
                return pass == 0 ? endLensWeight(at, false, true, true, false) : lensWeight(at, false, true, false);
            };
            have = CarWeightedColour(pixels, count, weight, 3, colour);
        }
        if (have)
        {
            pOut->mHas[6] = true;
            memcpy(pOut->mColour[6], colour, sizeof(colour));
        }
    }
    // 7 the bumpers: the trim and chrome classes in the end zones of the art, dark as a second resort, the sprite's
    // trim and chrome anywhere as a last one
    {
        bool have = false;
        for (int pass = 0; pass < 3 && !have; pass++)
        {
            const auto weight = [&](size_t at) -> float
            {
                const unsigned char label = map.mLabel[at];
                const int y = rowOf(at);
                const bool inEnd = y < y0 + bumpBand || y > y1 - bumpBand + 1;
                if (pass < 2 && !inEnd)
                {
                    return 0.0f;
                }
                if (label == kCarMatTrim)
                {
                    return CarMatProb(map, kCarMatTrim, at);
                }
                if (label == kCarMatChrome)
                {
                    return CarMatProb(map, kCarMatChrome, at);
                }
                if (pass == 1 && label == kCarMatDark)
                {
                    return CarMatProb(map, kCarMatDark, at);
                }
                return 0.0f;
            };
            have = CarWeightedColour(pixels, count, weight, 8, colour);
        }
        if (have)
        {
            pOut->mHas[7] = true;
            memcpy(pOut->mColour[7], colour, sizeof(colour));
        }
    }
}

// Processes the sprite's pixels in place and returns the sampled paint base. `REG2_3D_CARPAINT=0` leaves the pixels
// as the game drew them (A/B switch) but still returns the sampled paint colour. `roofOut` (optional) is the flat
// roof colour: the paint-class weighted median of a small patch in the middle of the sprite's own roof band (all
// zeros when the band was not found: the sheet then paints the roof with the body's lacquer). `pParts` (optional)
// receives the part colours the material model sampled.
// The lacquer is painted darker than the sprite's own pixels (REG2_3D_PAINTSHADE, 0.80 by default): the sprite is
// the flat top-down art, drawn with the game's own light in it, and the 3D body under the sun, the sky's sheen
// and the street's reflection came out a fifth brighter than the car the top-down view draws.
static float CarPaintShade()
{
    static const float sShade = [] {
        float value = 0.80f;
        if (const char* pText = getenv("REG2_3D_PAINTSHADE"))
        {
            const float parsed = static_cast<float>(atof(pText));
            if (parsed > 0.2f && parsed <= 1.5f)
            {
                value = parsed;
            }
        }
        return value;
    }();
    return sShade;
}

static bool AnalyzeCarSpritePaint(std::vector<unsigned int>& pixels, int w, int h, float paintOut[3],
                                  std::vector<unsigned int>* pClass = nullptr, float roofOut[3] = nullptr,
                                  CarPartColours* pParts = nullptr)
{
    static const bool sPaintOff = [] {
        const char* pText = getenv("REG2_3D_CARPAINT");
        return pText && pText[0] == '0';
    }();
    const float shade = CarPaintShade();
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<CarSample> all;
    all.reserve(count);
    for (size_t i = 0; i < count; i++)
    {
        const unsigned int colour = pixels[i];
        if ((colour >> 24) == 0u)
        {
            continue;
        }
        CarSample sample;
        sample.mR = PixelR(colour);
        sample.mG = PixelG(colour);
        sample.mB = PixelB(colour);
        sample.mLum = PixelLum(colour);
        all.push_back(sample);
    }
    if (all.size() < 16)
    {
        return false;
    }
    // k-means (k=5) on a bounded sample, deterministic quantile-luma seeding: the same split into paint, bright and
    // dark clusters the Python scanner uses, without a per-pixel random.
    const int k = 5;
    std::vector<size_t> order(all.size());
    for (size_t i = 0; i < order.size(); i++)
    {
        order[i] = i;
    }
    std::sort(order.begin(), order.end(), [&all](size_t a, size_t b) { return all[a].mLum < all[b].mLum; });
    CarSample centres[5];
    for (int i = 0; i < k; i++)
    {
        const size_t at = (order.size() * static_cast<size_t>(2 * i + 1)) / static_cast<size_t>(2 * k);
        centres[i] = all[order[at < order.size() ? at : order.size() - 1]];
    }
    std::vector<size_t> sample;
    const size_t step = all.size() > 4096 ? all.size() / 4096 : 1;
    for (size_t i = 0; i < all.size(); i += step)
    {
        sample.push_back(i);
    }
    for (int iteration = 0; iteration < 12; iteration++)
    {
        double sum[5][3] = {};
        int used[5] = {};
        for (size_t s = 0; s < sample.size(); s++)
        {
            const CarSample& point = all[sample[s]];
            const int c = NearestCentre(centres, point);
            sum[c][0] += point.mR;
            sum[c][1] += point.mG;
            sum[c][2] += point.mB;
            used[c]++;
        }
        for (int c = 0; c < k; c++)
        {
            if (used[c] > 0)
            {
                centres[c].mR = static_cast<float>(sum[c][0] / used[c]);
                centres[c].mG = static_cast<float>(sum[c][1] / used[c]);
                centres[c].mB = static_cast<float>(sum[c][2] / used[c]);
                centres[c].mLum = 0.299f * centres[c].mR + 0.587f * centres[c].mG + 0.114f * centres[c].mB;
            }
        }
    }
    int counts[5] = {};
    std::vector<unsigned char> labels(all.size());
    for (size_t i = 0; i < all.size(); i++)
    {
        labels[i] = static_cast<unsigned char>(NearestCentre(centres, all[i]));
        counts[labels[i]]++;
    }
    std::vector<float> allLum;
    allLum.reserve(all.size());
    for (size_t i = 0; i < all.size(); i++)
    {
        allLum.push_back(all[i].mLum);
    }
    const float medianLum = MedianOf(allLum);
    bool paintCluster[5] = {};
    bool anyPaint = false;
    for (int c = 0; c < k; c++)
    {
        const float share = static_cast<float>(counts[c]) / static_cast<float>(all.size());
        if (share < 0.02f)
        {
            continue;
        }
        if (!(centres[c].mLum < medianLum * 0.62f || centres[c].mLum > medianLum * 1.45f))
        {
            paintCluster[c] = true;
            anyPaint = true;
        }
    }
    if (!anyPaint)
    {
        int largest = 0;
        for (int c = 1; c < k; c++)
        {
            if (counts[c] > counts[largest])
            {
                largest = c;
            }
        }
        paintCluster[largest] = true;
    }
    std::vector<float> rr, gg, bb;
    for (size_t i = 0; i < all.size(); i++)
    {
        if (paintCluster[labels[i]])
        {
            rr.push_back(all[i].mR);
            gg.push_back(all[i].mG);
            bb.push_back(all[i].mB);
        }
    }
    float base[3] = {MedianOf(rr), MedianOf(gg), MedianOf(bb)};
    // Refine against the paint's chromaticity: shaded and lit paint joins the median, tyres and glass do not.
    const auto refinePaint = [&all](float baseColour[3])
    {
        float baseCr = 0.0f, baseCb = 0.0f;
        CarChroma(baseColour[0], baseColour[1], baseColour[2], &baseCr, &baseCb);
        std::vector<float> r2, g2, b2;
        r2.reserve(all.size() / 2);
        g2.reserve(all.size() / 2);
        b2.reserve(all.size() / 2);
        for (size_t i = 0; i < all.size(); i++)
        {
            const CarSample& s = all[i];
            float cr = 0.0f, cb = 0.0f;
            CarChroma(s.mR, s.mG, s.mB, &cr, &cb);
            const float dcr = cr - baseCr, dcb = cb - baseCb;
            if (dcr * dcr + dcb * dcb < 0.10f * 0.10f)
            {
                r2.push_back(s.mR);
                g2.push_back(s.mG);
                b2.push_back(s.mB);
            }
        }
        if (r2.size() >= 8)
        {
            baseColour[0] = MedianOf(r2);
            baseColour[1] = MedianOf(g2);
            baseColour[2] = MedianOf(b2);
        }
    };
    refinePaint(base);
    // Turn 384: the per-pixel material model scores every pixel against this paint base and lets the neighbours
    // vote; the paint base is then refined to the weighted median of the pixels the model calls paint — glass,
    // chrome, lamps and trim the k-means cluster median absorbed on some cars no longer pull the lacquer.
    CarMaterialMap mat;
    BuildCarMaterialMap(pixels, w, h, base, &mat);
    {
        float refined[3];
        const auto paintWeight = [&](size_t at) -> float
        {
            return mat.mLabel[at] == kCarMatPaint ? CarMatProb(mat, kCarMatPaint, at) : 0.0f;
        };
        if (CarWeightedColour(pixels, count, paintWeight, 8, refined))
        {
            base[0] = refined[0];
            base[1] = refined[1];
            base[2] = refined[2];
        }
    }
    paintOut[0] = base[0] * shade;
    paintOut[1] = base[1] * shade;
    paintOut[2] = base[2] * shade;
    const float baseLum = std::max(0.08f, 0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2]);
    const float baseMax = std::max(base[0], std::max(base[1], base[2]));
    const float baseMin = std::min(base[0], std::min(base[1], base[2]));
    const float baseSat = baseMax > 1e-4f ? (baseMax - baseMin) / baseMax : 0.0f;
    {
        if (getenv("REG2_3D_CARPAINTDBG"))
        {
            int classes[kCarMatCount] = {};
            for (size_t at = 0; at < count; at++)
            {
                const unsigned char label = mat.mLabel[at];
                if (label < kCarMatCount)
                {
                    classes[label]++;
                }
            }
            fprintf(stderr,
                    "[carpaint] %dx%d paint %.3f %.3f %.3f (lum %.3f) opaque %zu, %s, classes paint %d glass %d chrome "
                    "%d trim %d dark %d lamp %d/%d/%d\n",
                    w, h, base[0], base[1], base[2], 0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2],
                    all.size(), sPaintOff ? "raw (switch)" : "normalized", classes[kCarMatPaint],
                    classes[kCarMatGlass], classes[kCarMatChrome], classes[kCarMatTrim], classes[kCarMatDark],
                    classes[kCarMatLampWhite], classes[kCarMatLampWarm], classes[kCarMatLampCool]);
        }
    }
    // The per-pixel class map the shader reads: R = glass weight, G = paint weight, B = dominant material (class
    // id * 36, so 0 paint, 36 glass, 72 chrome, 108 trim, 144 dark, 180/216/252 the lenses), A = opaque. It is what
    // makes the model's screens follow the sprite's own pixels instead of the rectangular bands the mesh was built
    // from, and the soft paint weight what the old-paths lacquer blends by.
    if (pClass)
    {
        pClass->assign(count, 0u);
        for (size_t at = 0; at < count; at++)
        {
            const unsigned int colour = pixels[at];
            if ((colour >> 24) == 0u)
            {
                continue;
            }
            const float glass = CarMatProb(mat, kCarMatGlass, at);
            const float paint = CarMatProb(mat, kCarMatPaint, at);
            const float cls = mat.mLabel[at] == 255 ? 0.0f : static_cast<float>(mat.mLabel[at]) * 36.0f / 255.0f;
            (*pClass)[at] = PackRGB(glass, paint, cls, colour & 0xFF000000u);
        }
    }
    if (sPaintOff)
    {
        return true;
    }
    // The roof's own colour: one flat colour for the roof faces (the sheet's roof region), sampled from a small
    // patch in the middle of the sprite's roof band. The sprite draws the roof across the whole body width with the
    // artist's shading, highlights and stripes; stretched over the 3D roof that picture read as patches (and on a
    // dark canopy the flattened lacquer turned the roof body-coloured). One colour out of the roof band's middle —
    // the same lacquer shade as the flat paint — wears as a clean panel under the level's light. Turn 384: the
    // colour is the paint-class weighted median of the patch (the canopy's glass-class pixels instead), so a roof
    // sign, a light bar, a stripe or a rack painted in the middle of the band no longer pulls the roof's colour.
    float roofRgb[3] = {0.0f, 0.0f, 0.0f};
    int roofDbg[5] = {mat.mRoofTop, mat.mRoofBottom, mat.mRuns, 0, 0};
    bool roofLacquer = false;
    if (mat.mRoofTop >= 0 && mat.mRoofBottom > mat.mRoofTop)
    {
        const int band = mat.mRoofBottom - mat.mRoofTop + 1;
        const int r0 = mat.mRoofTop + band / 4;
        const int r1 = mat.mRoofBottom - band / 4;
        int left = w, right = -1;
        for (int y = r0; y <= r1; y++)
        {
            for (int x = 0; x < w; x++)
            {
                if ((pixels[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] >> 24) != 0u)
                {
                    if (x < left) left = x;
                    if (x > right) right = x;
                }
            }
        }
        roofDbg[3] = left;
        roofDbg[4] = right;
        if (right > left)
        {
            // A fifth of the body's width either side of its centre line: a patch, not the whole roof.
            const float centre = 0.5f * static_cast<float>(left + right);
            const float reach = std::max(1.0f, 0.20f * static_cast<float>(right - left + 1));
            int opaquePatch = 0;
            for (int y = r0; y <= r1; y++)
            {
                for (int x = 0; x < w; x++)
                {
                    if (std::fabs(static_cast<float>(x) - centre) > reach)
                    {
                        continue;
                    }
                    if (mat.mLabel[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] != 255)
                    {
                        opaquePatch++;
                    }
                }
            }
            const auto patchWeight = [&](size_t at) -> float
            {
                const int x = static_cast<int>(at % static_cast<size_t>(w));
                const int y = static_cast<int>(at / static_cast<size_t>(w));
                if (y < r0 || y > r1 || std::fabs(static_cast<float>(x) - centre) > reach || mat.mLabel[at] == 255)
                {
                    return 0.0f;
                }
                const float paint = CarMatProb(mat, kCarMatPaint, at);
                if (!mat.mCanopy)
                {
                    return paint >= 0.5f ? paint : 0.0f;
                }
                const float glass = CarMatProb(mat, kCarMatGlass, at);
                return (paint + glass) >= 0.5f ? (paint + glass) : 0.0f;
            };
            float roofSample[3];
            int used = 0;
            bool haveSample = CarWeightedColour(pixels, count, patchWeight, 4, roofSample, &used);
            if (haveSample && used * 4 < opaquePatch)
            {
                haveSample = false;
            }
            if (!haveSample)
            {
                float acc[3] = {0.0f, 0.0f, 0.0f};
                float total = 0.0f;
                for (int y = r0; y <= r1; y++)
                {
                    for (int x = 0; x < w; x++)
                    {
                        if (std::fabs(static_cast<float>(x) - centre) > reach)
                        {
                            continue;
                        }
                        const unsigned int colour =
                            pixels[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                        if ((colour >> 24) == 0u)
                        {
                            continue;
                        }
                        acc[0] += PixelR(colour);
                        acc[1] += PixelG(colour);
                        acc[2] += PixelB(colour);
                        total += 1.0f;
                    }
                }
                if (total >= 4.0f)
                {
                    roofSample[0] = acc[0] / total;
                    roofSample[1] = acc[1] / total;
                    roofSample[2] = acc[2] / total;
                    haveSample = true;
                }
            }
            if (haveSample)
            {
                // Turn 387: a roof band painted in the body's own hue is not a second colour — the art draws the roof
                // brighter than the flanks because it is the top of the car, facing the light. The Romero's cream
                // band sampled 1.7x the paint's luminance and the 3D roof read as a pale slab on a brown car (user:
                // "dach powinien być tego samego koloru co reszta karoserii"). A roof in the paint's own chroma and a
                // plausible brightness ratio wears the lacquer, the same colour as the body; a roof that really is
                // another colour (a white roof on a red car) — and a glass canopy, which is dark or of another hue —
                // keeps the sampled colour.
                float roofCr = 0.0f, roofCb = 0.0f, baseCr = 0.0f, baseCb = 0.0f;
                CarChroma(roofSample[0], roofSample[1], roofSample[2], &roofCr, &roofCb);
                CarChroma(base[0], base[1], base[2], &baseCr, &baseCb);
                const float dr = roofCr - baseCr;
                const float db = roofCb - baseCb;
                const float cdist = std::sqrt(dr * dr + db * db);
                const float roofLum = 0.299f * roofSample[0] + 0.587f * roofSample[1] + 0.114f * roofSample[2];
                const float ratio = roofLum / baseLum;
                const bool samePaint = cdist < 0.075f && ratio > 0.62f && ratio < 2.60f;
                roofLacquer = samePaint;
                const float* roofUse = samePaint ? base : roofSample;
                roofRgb[0] = roofUse[0] * shade;
                roofRgb[1] = roofUse[1] * shade;
                roofRgb[2] = roofUse[2] * shade;
            }
        }
    }
    if (roofOut)
    {
        roofOut[0] = roofRgb[0];
        roofOut[1] = roofRgb[1];
        roofOut[2] = roofRgb[2];
    }
    if (getenv("REG2_3D_CARPAINTDBG"))
    {
        fprintf(stderr, "[carpaint] roof %.3f %.3f %.3f%s (band rows %d..%d, %d glass runs, cols %d..%d of %dx%d)\n",
                roofRgb[0], roofRgb[1], roofRgb[2], roofLacquer ? " lacquer" : "", roofDbg[0], roofDbg[1], roofDbg[2],
                roofDbg[3], roofDbg[4], w, h);
    }
    // The part colours (the materials of the model: trim, chrome, lamps, bumpers, tyres): sampled per material class.
    if (pParts)
    {
        SampleCarPartColours(pixels, mat, base, shade, pParts);
        if (getenv("REG2_3D_CARPAINTDBG"))
        {
            for (int s = 1; s < 9; s++)
            {
                if (s == 5 || !pParts->mHas[s])
                {
                    fprintf(stderr, "[carpaint] part %d -\n", s);
                    continue;
                }
                fprintf(stderr, "[carpaint] part %d %.3f %.3f %.3f\n", s, pParts->mColour[s][0],
                        pParts->mColour[s][1], pParts->mColour[s][2]);
            }
        }
    }
    std::vector<float> lum(count, 0.0f);
    for (size_t i = 0; i < count; i++)
    {
        if ((pixels[i] >> 24) != 0u)
        {
            lum[i] = PixelLum(pixels[i]);
        }
    }
    // Which pixels are paint at all: the interior of the silhouette the material model calls paint — its mask
    // decides what the shade below is averaged over and written back to. (The old chroma/ratio test also caught
    // shaded glass and highlights on neutral cars; the model separates them, and the silhouette ring keeps the
    // art's own outline either way.)
    std::vector<unsigned char> paintish(count, 0);
    for (int y = 1; y < h - 1; y++)
    {
        for (int x = 1; x < w - 1; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if ((pixels[at] >> 24) == 0u || mat.mNearEdge[at])
            {
                continue;
            }
            if (mat.mLabel[at] == kCarMatPaint && CarMatProb(mat, kCarMatPaint, at) >= 0.5f)
            {
                paintish[at] = 1;
            }
        }
    }
    // The artist's highlights are the same paint a few palette steps brighter, and usually too desaturated to pass
    // as paint on a saturated car — left raw they stayed hard white pixel blobs on a magnified bonnet. Grow the mask
    // into bright interior pixels that touch it, so a highlight joins the paint's own shade field and the sheen
    // below fades it in as a gradient instead of stamping it on. Only the bright side is grown: a window, a tyre or
    // a dark shut line beside the paint stays exactly the art's own pixels.
    for (int pass = 0; pass < 2; pass++)
    {
        std::vector<unsigned char> grown = paintish;
        for (int y = 1; y < h - 1; y++)
        {
            for (int x = 1; x < w - 1; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (paintish[at] || (pixels[at] >> 24) == 0u || lum[at] < baseLum * 1.12f)
                {
                    continue;
                }
                bool solid = true;
                bool touches = false;
                for (int dy = -1; dy <= 1 && solid; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const size_t n = static_cast<size_t>(y + dy) * static_cast<size_t>(w) +
                                         static_cast<size_t>(x + dx);
                        if ((pixels[n] >> 24) == 0u)
                        {
                            solid = false;
                            break;
                        }
                        if (paintish[n])
                        {
                            touches = true;
                        }
                    }
                }
                if (solid && touches)
                {
                    grown[at] = 1;
                }
            }
        }
        paintish.swap(grown);
    }
    // The shade field: a Gaussian-weighted average of the paint's own luminance over a wider reach than the old
    // 5x5 box. A box average quantises the gradient into kernel-sized steps, which on a bonnet magnified eight
    // times is the blocky look the lacquer kept; the smooth weights leave a continuous gradient the light shades.
    std::vector<float> blur(count, 0.0f);
    const float kShadeSigma = 2.2f;
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!paintish[at])
            {
                continue;
            }
            float sum = 0.0f;
            float weight = 0.0f;
            for (int dy = -4; dy <= 4; dy++)
            {
                const int ny = y + dy;
                if (ny < 0 || ny >= h)
                {
                    continue;
                }
                for (int dx = -4; dx <= 4; dx++)
                {
                    const int nx = x + dx;
                    if (nx < 0 || nx >= w)
                    {
                        continue;
                    }
                    const size_t n = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                    if (!paintish[n])
                    {
                        continue;
                    }
                    const float wgt =
                        expf(-(static_cast<float>(dx * dx + dy * dy)) / (2.0f * kShadeSigma * kShadeSigma));
                    sum += lum[n] * wgt;
                    weight += wgt;
                }
            }
            blur[at] = weight > 0.0f ? sum / weight : lum[at];
        }
    }
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const unsigned int colour = pixels[at];
            if ((colour >> 24) == 0u)
            {
                continue;
            }
            if (!paintish[at])
            {
                continue;
            }
            // A lacquer, not a photograph: the smooth shading the artist painted survives, the pixel noise does
            // not, and a highlight the art drew as a few bright pixels becomes a soft sheen instead of a blob.
            const float ratio = blur[at] / std::max(baseLum, 0.12f);
            // Turn 329: the sprite's own shading is kept closer to the art. At 0.62 the painted gradient lost a
            // third of its range and the 0.10 local term dropped the vents and streaks — the sprite's copper bonnet
            // and its lit shoulder read flat next to the art. 0.85 / 0.22 with a wider clamp keep the gradient and
            // the detail while the k-means blur still removes the pixel noise.
            const float detail = std::max(0.55f, std::min(1.55f,
                1.0f + (ratio - 1.0f) * 0.85f + (lum[at] - blur[at]) / std::max(baseLum, 0.16f) * 0.22f));
            const float highlight = std::max(0.0f, std::min(0.65f, (ratio - 1.30f) / 0.50f * 0.65f));
            float outR = base[0] * detail * shade;
            float outG = base[1] * detail * shade;
            float outB = base[2] * detail * shade;
            const float sheen = std::max(base[0], std::max(base[1], base[2])) * shade;
            outR += (sheen * 1.35f - outR) * highlight;
            outG += (sheen * 1.35f - outG) * highlight;
            outB += (sheen * 1.35f - outB) * highlight;
            pixels[at] = PackRGB(outR, outG, outB, colour & 0xFF000000u);
        }
    }
    return true;
}

// The car sheet (REG2_3D_CARSHEET, default on) replaced the four old per-sprite car textures: the sheet mode
// still needs the sprite's scale (the sheet tier reads it) but no longer uploads the plan, rim, end and class maps.
static bool CarSheetOn()
{
    static const bool sCarSheet = getenv("REG2_3D_CARSHEET") == NULL;
    return sCarSheet;
}

// Uploads one sprite's plan, rim and end textures from its stored original pixels at `scale` times the art's own
// resolution (1 = the game's own pixels as they are). Called for the first upload and again whenever a car's
// texture is resampled on the fly; the previous GL names are deleted first so the sprite slot stays one entry.
// The sprite's pixels for the 3D car's surfaces: the lacquer copy when AnalyzeCarSpritePaint built one, the raw
// art otherwise. The top-down cards never come through here — they upload mSource itself (SpriteTextureCrisp).
static const std::vector<unsigned int>& SpritePaintPixels(const SpriteTex& entry)
{
    return entry.mPaintDone && !entry.mPaintSource.empty() ? entry.mPaintSource : entry.mSource;
}

// The silhouette ring of a car sprite is its dark 1 px outline. Trimmed of that ring before the analysis is folded
// back into a model (plan, rim strip, end bands), the outline no longer darkens the plan edge, the noses' lower
// row or the sill of the flank. Ring pixels take the average of the opaque non-ring pixels beside them.
static std::vector<unsigned int> SpriteWithoutOutline(const std::vector<unsigned int>& src, int w, int h)
{
    std::vector<unsigned int> out = src;
    if (src.empty() || w <= 0 || h <= 0)
    {
        return out;
    }
    std::vector<unsigned char> ring(src.size(), 0);
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (((src[at] >> 24) & 0xFFu) == 0u)
            {
                continue;
            }
            if (x == 0 || y == 0 || x == w - 1 || y == h - 1 ||
                ((src[at - 1] >> 24) & 0xFFu) == 0u || ((src[at + 1] >> 24) & 0xFFu) == 0u ||
                ((src[at - static_cast<size_t>(w)] >> 24) & 0xFFu) == 0u ||
                ((src[at + static_cast<size_t>(w)] >> 24) & 0xFFu) == 0u)
            {
                ring[at] = 1;
            }
        }
    }
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!ring[at])
            {
                continue;
            }
            float acc[3] = {0.0f, 0.0f, 0.0f};
            float count = 0.0f;
            for (int dy = -1; dy <= 1; dy++)
            {
                const int ny = y + dy;
                if (ny < 0 || ny >= h)
                {
                    continue;
                }
                for (int dx = -1; dx <= 1; dx++)
                {
                    const int nx = x + dx;
                    if (nx < 0 || nx >= w)
                    {
                        continue;
                    }
                    const size_t nb = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                    if (ring[nb] || ((src[nb] >> 24) & 0xFFu) == 0u)
                    {
                        continue;
                    }
                    acc[0] += static_cast<float>(src[nb] & 0xFFu);
                    acc[1] += static_cast<float>((src[nb] >> 8) & 0xFFu);
                    acc[2] += static_cast<float>((src[nb] >> 16) & 0xFFu);
                    count += 1.0f;
                }
            }
            if (count > 0.0f)
            {
                out[at] = (src[at] & 0xFF000000u) |
                          (static_cast<unsigned int>(acc[2] / count + 0.5f) << 16) |
                          (static_cast<unsigned int>(acc[1] / count + 0.5f) << 8) |
                          static_cast<unsigned int>(acc[0] / count + 0.5f);
            }
        }
    }
    return out;
}

static void UploadSpriteTextures(const GLFuncs& gl, SpriteTex* pEntry, int scale)
{
    if (!pEntry || pEntry->mSource.empty())
    {
        return;
    }
    sDbgUploads++;
    const int previousScale = pEntry->mScale;
    if (pEntry->mId)
    {
        gl.glDeleteTextures(1, &pEntry->mId);
        pEntry->mId = 0;
    }
    if (pEntry->mRimId)
    {
        gl.glDeleteTextures(1, &pEntry->mRimId);
        pEntry->mRimId = 0;
    }
    if (pEntry->mEndId)
    {
        gl.glDeleteTextures(1, &pEntry->mEndId);
        pEntry->mEndId = 0;
    }
    if (pEntry->mClassId)
    {
        gl.glDeleteTextures(1, &pEntry->mClassId);
        pEntry->mClassId = 0;
    }
    const int scaleUsed = scale < 1 ? 1 : scale;
    const bool upscaled = scaleUsed > 1;
    std::vector<unsigned int> scaled;
    const auto upload = [&](const std::vector<unsigned int>& src, int w, int h, GLuint* pId) {
        if (src.empty() || w <= 0 || h <= 0)
        {
            return;
        }
        const unsigned int* pPixels = &src[0];
        int uploadW = w;
        int uploadH = h;
        if (upscaled)
        {
            UpscaleLanczos(&src[0], w, h, scaleUsed, &scaled);
            pPixels = &scaled[0];
            uploadW = w * scaleUsed;
            uploadH = h * scaleUsed;
        }
        gl.glGenTextures(1, pId);
        UploadBindTexture(gl, *pId);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, uploadW, uploadH, 0, GL_RGBA, GL_UNSIGNED_BYTE, pPixels);
        gl.glGenerateMipmap(GL_TEXTURE_2D);
        SetSpriteTexParams(gl, upscaled);
#if defined(REG2_VK3D)
        // The Vulkan model pass (V2) samples the same bytes with the same filter.
        PortVkModels::RegisterTexture(*pId, pPixels, uploadW, uploadH,
                                      upscaled ? PortVkModels::kSpriteMips : PortVkModels::kNearest);
#endif
    };
    // The sprite's own texture stays the art, only Lanczos-magnified: the billboard pass, the top-down view, the
    // 2D <-> 3D dissolve, the flame stream and the depth pass's sprite cards all show this picture, and the lacquer
    // blur (BlurPaintTexture) belongs to the 3D models' paint, where the car sheet carries it (UploadCarSheet) —
    // blurring the sprite itself dulled and greyed every billboard against the classic 2D frame.
    // Only without the car sheet does the car model sample it too, and then it carries the model's paint.
    upload(CarSheetOn() ? pEntry->mSource : SpritePaintPixels(*pEntry), pEntry->mSourceW, pEntry->mSourceH,
           &pEntry->mId);
    // The sheet replaces only the car's plan, rim, end and class maps: the sprite's own texture (mId) is what the
    // billboard pass, the flame stream and the depth pass's sprite cards sample, so it is still uploaded here.
    if (CarSheetOn())
    {
        pEntry->mScale = scaleUsed;
        return;
    }
    if (!pEntry->mRimSource.empty() && pEntry->mRimW > 0)
    {
        upload(pEntry->mRimSource, pEntry->mRimW, pEntry->mSourceH, &pEntry->mRimId);
    }
    if (!pEntry->mEndSource.empty() && pEntry->mEndH > 0)
    {
        upload(pEntry->mEndSource, pEntry->mSourceW, pEntry->mEndH, &pEntry->mEndId);
    }
    if (!pEntry->mClassSource.empty())
    {
        // The class map stays at the art's own resolution: the shader samples it with NEAREST so a pixel's class
        // never bleeds into its neighbour.
        gl.glGenTextures(1, &pEntry->mClassId);
        UploadBindTexture(gl, pEntry->mClassId);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pEntry->mSourceW, pEntry->mSourceH, 0, GL_RGBA,
                        GL_UNSIGNED_BYTE, &pEntry->mClassSource[0]);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
#if defined(REG2_VK3D)
        PortVkModels::RegisterTexture(pEntry->mClassId, &pEntry->mClassSource[0], pEntry->mSourceW,
                                      pEntry->mSourceH, PortVkModels::kNearest);
#endif
    }
    pEntry->mScale = scaleUsed;
    if (getenv("REG2_3D_CARTEXDBG"))
    {
        fprintf(stderr, "[cartex] %p %dx%d scale %d -> %d\n", pEntry->mKey, pEntry->mSourceW, pEntry->mSourceH,
                previousScale, scaleUsed);
    }
}

static int CartexScaleOverride()
{
    static const int sScale = [] {
        const char* pText = getenv("REG2_3D_CARTEXSCALE");
        if (!pText || !pText[0])
        {
            return 0;
        }
        int scale = atoi(pText);
        if (scale < 1)
        {
            scale = 1;
        }
        if (scale > 16)
        {
            scale = 16;
        }
        return scale;
    }();
    return sScale;
}

// How many art texels per screen pixel a car wants right now: the sprite is 64 texels to the cell and a car fills
// a few hundred pixels, so the closest car on screen decides the density. Returns 0 when the fixed upload mode is
// on (REG2_3D_SPRITEUPSCALE) or the numbers are not usable yet.
static float CarTextureExact(const SpriteTex& entry, float planHeight, float distance, float tanHalfFov, int viewportH)
{
    static const bool sFixed = getenv("REG2_3D_SPRITEUPSCALE") != NULL;
    if (sFixed || entry.mSource.empty() || entry.mSourceH <= 0 || planHeight <= 0.05f || distance <= 0.05f ||
        tanHalfFov <= 0.05f || viewportH <= 0)
    {
        return 0.0f;
    }
    const float srcCar = static_cast<float>(entry.mSourceH) * entry.mRect[3];
    if (srcCar < 1.0f)
    {
        return 0.0f;
    }
    const float pxPerCell = static_cast<float>(viewportH) / (2.0f * distance * tanHalfFov);
    return pxPerCell * planHeight / srcCar;
}

// The tier for one car sprite, chosen from the largest texel demand among the instances that wear it (so two
// copies of the same car at different distances cannot ping-pong the texture every frame). Tiers 2/4/8 with a
// margin around each boundary; a change has to clear the current tier before the sprite is resampled.
static int CarTextureTier(const SpriteTex& entry, float exact)
{
    int tier;
    // `exact` is screen pixels per source texel. The old thresholds (2.75 / 5.5, and 3.3 / 6.6 with hysteresis)
    // let a texture stay one tier below the demand until the car was visibly magnifying its pixels: a 4x upload of
    // a 56-pixel car covered a car 300 screen pixels tall, which is the soft look the models kept. Switching one
    // half-step earlier keeps the upload just above 1:1, with the hysteresis still wide enough not to thrash.
    // Turn 832: the ladder reaches 16x — a car close to the camera (the play camera in a garage, the audit
    // top-down at a short distance) asked for 8-12 screen pixels per source texel and the 8x sheet magnified its
    // flat lacquer and sharpened detail into soft blocks.
    if (entry.mScale <= 0 || (entry.mScale != 2 && entry.mScale != 4 && entry.mScale != 8 && entry.mScale != 16))
    {
        tier = exact >= 6.8f ? 16 : (exact >= 3.4f ? 8 : (exact >= 1.7f ? 4 : 2));
    }
    else
    {
        tier = entry.mScale;
        if (tier == 2 && exact > 2.4f)
        {
            tier = 4;
        }
        else if (tier == 4 && exact < 1.45f)
        {
            tier = 2;
        }
        else if (tier == 4 && exact > 4.8f)
        {
            tier = 8;
        }
        else if (tier == 8 && exact < 3.2f)
        {
            tier = 4;
        }
        else if (tier == 8 && exact > 9.6f)
        {
            tier = 16;
        }
        else if (tier == 16 && exact < 6.2f)
        {
            tier = 8;
        }
    }
    // Keep the sheet inside 2048 texels on either edge: the plan tile fills 75 % of the sheet height with the art's
    // own rect (BuildCarSheet), the flank band 11 % of its width, so a 60-pixel car caps at 24x and a 128-pixel one
    // at 12x. The rim-band term covers a very narrow car whose flank columns alone would be too wide.
    const float fill = 0.75f - 2.0f * 0.008f;
    const float flankShare = 0.125f - 2.0f * 0.008f;
    const float aw = static_cast<float>(entry.mSourceW) * (entry.mRect[2] > 0.0f ? entry.mRect[2] : 1.0f);
    const float ah = static_cast<float>(entry.mSourceH) * (entry.mRect[3] > 0.0f ? entry.mRect[3] : 1.0f);
    float cap = 2048.0f * fill / (aw > ah ? aw : ah);
    if (entry.mRimColumns > 0)
    {
        const float flankCap = 2048.0f * flankShare / static_cast<float>(entry.mRimColumns);
        if (flankCap < cap)
        {
            cap = flankCap;
        }
    }
    int maxScale = static_cast<int>(cap);
    if (maxScale < 1)
    {
        maxScale = 1;
    }
    if (tier > maxScale)
    {
        tier = maxScale;
    }
    return tier;
}

// Turn 960: the car livery's fixed (shared) part — the sprite pixels whose colour is the same in the sprite's own
// palette and in every remap palette the car can be painted with (tools/cars/car_livery_fixed.py ->
// assets/atlases/car_livery_fixed.bin): the G4 Bank Van's grey panels, the Cop Car's white sheets, the SWAT
// Van's pale bodywork. PortCarLivery::Analyze must not paint that part with the livery's lacquer; it gets a
// lacquer segment of its own. The table is read once and matched by the canvas size and the hash of the opaque
// mask (FNV-1a 64, one byte a pixel), so no sprite index is needed.
struct CarLiveryFixedEntry
{
    int mW;
    int mH;
    unsigned long long mHash;
    std::vector<unsigned char> mMask;
};

static unsigned long long CarLiveryOpaqueHash(const unsigned int* pPixels, int w, int h)
{
    unsigned long long hash = 14695981039346656037ULL;
    for (int i = 0; i < w * h; i++)
    {
        hash ^= static_cast<unsigned long long>(((pPixels[i] >> 24) & 255u) >= 102u ? 1u : 0u);
        hash *= 1099511628211ULL;
    }
    return hash;
}

static const std::vector<CarLiveryFixedEntry>& CarLiveryFixedTable()
{
    static const std::vector<CarLiveryFixedEntry> sTable = [] {
        std::vector<CarLiveryFixedEntry> table;
        const char* pAddons = PortModels3D::AddonsDirectory();
        char path[1024];
        if (pAddons && pAddons[0])
        {
            snprintf(path, sizeof(path), "%s/atlases/car_livery_fixed.bin", pAddons);
        }
        else
        {
            snprintf(path, sizeof(path), "./addons/atlases/car_livery_fixed.bin");
        }
        // Through SDL: the file is in the asset pack ("pak:", asset_pack.hpp) or, on Android, in the APK.
        std::vector<unsigned char> bytes;
        if (SDL_IOStream* pIo = PortAssetPack::OpenIO(path))
        {
            size_t size = 0;
            if (void* pData = SDL_LoadFile_IO(pIo, &size, true))
            {
                bytes.assign(static_cast<unsigned char*>(pData), static_cast<unsigned char*>(pData) + size);
                SDL_free(pData);
            }
        }
        if (bytes.size() < 8 || memcmp(&bytes[0], "LVCM", 4) != 0)
        {
            return table;
        }
        unsigned int count = 0;
        memcpy(&count, &bytes[4], 4);
        if (8 + static_cast<size_t>(count) * 24 > bytes.size())
        {
            return table;
        }
        for (unsigned int i = 0; i < count; i++)
        {
            const unsigned char* pRec = &bytes[8 + static_cast<size_t>(i) * 24];
            CarLiveryFixedEntry entry;
            unsigned int off = 0, len = 0;
            memcpy(&entry.mW, pRec + 0, 4);
            memcpy(&entry.mH, pRec + 4, 4);
            memcpy(&entry.mHash, pRec + 8, 8);
            memcpy(&off, pRec + 16, 4);
            memcpy(&len, pRec + 20, 4);
            if (entry.mW <= 0 || entry.mH <= 0 || static_cast<size_t>(entry.mW) * entry.mH != len ||
                static_cast<size_t>(off) + len > bytes.size())
            {
                continue;
            }
            entry.mMask.assign(bytes.begin() + off, bytes.begin() + off + len);
            table.push_back(std::move(entry));
        }
        return table;
    }();
    return sTable;
}

static bool CarLiveryFixedOn()
{
    static const bool sOn = [] {
        const char* pText = getenv("REG2_3D_CARLIVFIXED");
        return !(pText && pText[0] == '0');
    }();
    return sOn;
}

// The fixed mask of one sprite, or null when the sprite has no fixed part (or the table is not there).
static const unsigned char* CarLiveryFixedMask(const unsigned int* pPixels, int w, int h)
{
    if (!CarLiveryFixedOn() || !pPixels)
    {
        return nullptr;
    }
    const unsigned long long hash = CarLiveryOpaqueHash(pPixels, w, h);
    const std::vector<CarLiveryFixedEntry>& table = CarLiveryFixedTable();
    for (size_t i = 0; i < table.size(); i++)
    {
        if (table[i].mW == w && table[i].mH == h && table[i].mHash == hash)
        {
            if (getenv("REG2_3D_CARLIVFIXEDDBG"))
            {
                fprintf(stderr, "[carliveryfixed] %dx%d sprite matches entry %zu (%d fixed px)\n", w, h, i,
                        static_cast<int>(std::count_if(table[i].mMask.begin(), table[i].mMask.end(),
                                                       [](unsigned char v) { return v != 0; })));
            }
            return &table[i].mMask[0];
        }
    }
    return nullptr;
}

// The runtime livery scan (car_livery.hpp) beside the paint analysis: the sprite's livery segments and the
// paint/detail map the car sheet lacquers from. Built once per car sprite, after the class map and the rim band
// are measured; a sprite with no recoverable segment keeps the old single-colour sheet path.
static void BuildLiveryAnalysis(SpriteTex* pEntry)
{
    if (!pEntry || pEntry->mSource.empty() || pEntry->mSourceW <= 0 || pEntry->mSourceH <= 0)
    {
        return;
    }
    PortCarLivery::Options options;
    options.mShade = CarPaintShade();
    options.mRimColumns = pEntry->mRimColumns;
    options.mClassMap = pEntry->mClassSource.size() == pEntry->mSource.size() ? pEntry->mClassSource.data() : nullptr;
    options.mFixedMask = CarLiveryFixedMask(pEntry->mSource.data(), pEntry->mSourceW, pEntry->mSourceH);
    for (int c = 0; c < 3; c++)
    {
        options.mFallback[c] = pEntry->mPaintColour[c];
    }
    if (!PortCarLivery::Analyze(pEntry->mSource.data(), pEntry->mSourceW, pEntry->mSourceH, options, &pEntry->mLivery))
    {
        pEntry->mLivery = PortCarLivery::Analysis();
    }
    if (getenv("REG2_3D_CARSEGDBG"))
    {
        fprintf(stderr, "[carpaint] %p livery segments %d\n", pEntry->mKey, pEntry->mLivery.mCount);
    }
    if (const char* pDir = getenv("REG2_3D_CARLIVDUMP"))
    {
        static int sLiveryDump;
        const int dw = pEntry->mSourceW, dh = pEntry->mSourceH;
        char path[512];
        snprintf(path, sizeof(path), "%s/liv_%03d_%dx%d.bin", pDir, sLiveryDump++, dw, dh);
        if (FILE* pFile = fopen(path, "wb"))
        {
            const PortCarLivery::Analysis& a = pEntry->mLivery;
            const unsigned int head[4] = {0x3156494Cu, static_cast<unsigned int>(dw),
                                          static_cast<unsigned int>(dh), static_cast<unsigned int>(a.mCount)};
            fwrite(head, sizeof(head), 1, pFile);
            for (int i = 0; i < a.mCount; i++)
            {
                const float seg[7] = {a.mSegments[i].mColour[0], a.mSegments[i].mColour[1],
                                      a.mSegments[i].mColour[2], a.mSegments[i].mRaw[0], a.mSegments[i].mRaw[1],
                                      a.mSegments[i].mRaw[2], a.mSegments[i].mShare};
                fwrite(seg, sizeof(seg), 1, pFile);
            }
            const int ids[5] = {a.mDominantId, a.mTopId, a.mSideId, a.mFrontId, a.mRearId};
            fwrite(ids, sizeof(ids), 1, pFile);
            const float reg[15] = {a.mDominant[0], a.mDominant[1], a.mDominant[2], a.mTop[0], a.mTop[1],
                                   a.mTop[2], a.mSide[0], a.mSide[1], a.mSide[2], a.mFront[0], a.mFront[1],
                                   a.mFront[2], a.mRear[0], a.mRear[1], a.mRear[2]};
            fwrite(reg, sizeof(reg), 1, pFile);
            const size_t n = static_cast<size_t>(dw) * static_cast<size_t>(dh);
            if (pEntry->mClassSource.size() == n)
            {
                fwrite(&pEntry->mClassSource[0], sizeof(unsigned int), n, pFile);
            }
            else
            {
                const std::vector<unsigned int> zero(n, 0u);
                fwrite(&zero[0], sizeof(unsigned int), n, pFile);
            }
            if (a.mLabel.size() == n)
            {
                fwrite(&a.mLabel[0], 1, n, pFile);
                fwrite(&a.mPaint[0], 1, n, pFile);
                fwrite(&a.mDetail[0], 1, n, pFile);
                fwrite(&a.mFillLabel[0], 1, n, pFile);
            }
            else
            {
                const std::vector<unsigned char> blank(n, 255);
                for (int i = 0; i < 3; i++)
                {
                    fwrite(&blank[0], 1, n, pFile);
                }
                const std::vector<unsigned char> zero(n, 0);
                fwrite(&zero[0], 1, n, pFile);
            }
            fwrite(&pEntry->mSource[0], sizeof(unsigned int), n, pFile);
            if (a.mFlat.size() == n)
            {
                // Turn 970: the posterised plan (one 0xAABBGGRR per pixel) follows the sprite, behind its own tag.
                const unsigned int tag = 0x54414C46u; // "FLAT"
                fwrite(&tag, sizeof(tag), 1, pFile);
                fwrite(&a.mFlat[0], sizeof(unsigned int), n, pFile);
            }
            fclose(pFile);
        }
    }
}

// Turn 910: builds one sprite's cache entry from the pixels the game's loader handed over — the opaque rectangle,
// the paint analysis of a car (lacquer, class map, roof and part colours), the rim and end strips and the livery
// scan. It makes no GL call and touches no main-thread state, so the prepare thread below runs it ahead of the
// draw: the first frame a car colour is drawn then only uploads what is already there.
static void BuildSpriteEntry(const void* pKey, bool carPaint, int width, int height,
                             std::vector<unsigned int> pixels, SpriteTex* pOut)
{
    SpriteTex entry;
    entry.mKey = pKey;
    entry.mId = 0;
    entry.mCrispId = 0;
    entry.mRimId = 0;
    entry.mEndId = 0;
    entry.mClassId = 0;
    entry.mScale = 0;
    entry.mRimW = 0;
    entry.mEndH = 0;
    entry.mSourceW = width;
    entry.mSourceH = height;
    entry.mSource = std::move(pixels);
    entry.mPaintDone = false;
    entry.mNeedsUpload = false;
    entry.mPaintColour[0] = entry.mPaintColour[1] = entry.mPaintColour[2] = 0.0f;
    entry.mRoofColour[0] = entry.mRoofColour[1] = entry.mRoofColour[2] = 0.0f;
    memset(entry.mPartColour, 0, sizeof(entry.mPartColour));
    memset(entry.mPartHas, 0, sizeof(entry.mPartHas));
    entry.mSheetId = 0;
    entry.mSheetScale = 0;
    entry.mSheetStale = false;
    entry.mSheetPlanW = entry.mSheetPlanH = entry.mSheetTop = 0.0f;
    if (carPaint)
    {
        entry.mPaintSource = entry.mSource;
        float paint[3];
        CarPartColours parts;
        if (AnalyzeCarSpritePaint(entry.mPaintSource, entry.mSourceW, entry.mSourceH, paint, &entry.mClassSource,
                                  entry.mRoofColour, &parts))
        {
            memcpy(entry.mPaintColour, paint, sizeof(paint));
            memcpy(entry.mPartColour, parts.mColour, sizeof(entry.mPartColour));
            memcpy(entry.mPartHas, parts.mHas, sizeof(entry.mPartHas));
            entry.mPaintDone = true;
        }
        else
        {
            entry.mPaintSource.clear();
        }
    }
    // The sprite's own opaque rectangle, from its pixels: the art sits inside the canvas with a margin, and the
    // outer ring of a car sprite is the dark outline — inset it a little so it does not smear onto a flank.
    int minX = width, minY = height, maxX = -1, maxY = -1;
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            if ((entry.mSource[static_cast<size_t>(y) * static_cast<size_t>(width) + x] >> 24) == 0u)
            {
                continue;
            }
            if (x < minX) minX = x;
            if (x > maxX) maxX = x;
            if (y < minY) minY = y;
            if (y > maxY) maxY = y;
        }
    }
    if (maxX < minX || maxY < minY)
    {
        minX = 0;
        minY = 0;
        maxX = width - 1;
        maxY = height - 1;
    }
    // The sprite pages are authored at twice the game's sprite pixels; 0.75 of a game pixel is the same inset there
    // as 1.5 in the authoring page the tools measured from.
    const float inset = 0.75f;
    const float spanX = static_cast<float>(maxX - minX) - inset * 2.0f;
    const float spanY = static_cast<float>(maxY - minY) - inset * 2.0f;
    entry.mRect[0] = (static_cast<float>(minX) + inset) / static_cast<float>(width);
    entry.mRect[1] = (static_cast<float>(minY) + inset) / static_cast<float>(height);
    entry.mRect[2] = spanX / static_cast<float>(width);
    entry.mRect[3] = spanY / static_cast<float>(height);
    entry.mTexel[0] = 1.0f / static_cast<float>(width);
    entry.mTexel[1] = 1.0f / static_cast<float>(height);
    // The band's size comes from the sprite's own pixels (BandSize): the strip is as wide as the band the
    // measure is sure about, so no band is stretched over a fixed 16 columns.
    entry.mRimColumns = 0;
    entry.mEndRear = 0;
    entry.mEndFront = 0;
    const std::vector<unsigned int>& bandPixels =
        entry.mPaintDone && !entry.mPaintSource.empty() ? entry.mPaintSource : entry.mSource;
    {
        int rimW = 0, rimColumns = 0;
        entry.mRimSource = BuildRimStrip(bandPixels.data(), entry.mSourceW, entry.mSourceH, &rimW, &rimColumns);
        entry.mRimW = rimW;
        entry.mRimColumns = rimColumns;
    }
    {
        int endH = 0, endRear = 0, endFront = 0;
        entry.mEndSource = BuildEndStrip(bandPixels.data(), entry.mSourceW, entry.mSourceH, &endH, &endRear,
                                        &endFront);
        entry.mEndH = endH;
        entry.mEndRear = endRear;
        entry.mEndFront = endFront;
    }
    // Turn 910: the livery scan is the car sheet's (BuildCarSheet reads mLivery); a pedestrian's or a prop's sprite
    // never reaches it, and on them it was 1.5-3.5 ms of a first sight spent on nothing.
    if (carPaint)
    {
        BuildLiveryAnalysis(&entry);
    }
    *pOut = std::move(entry);
}

// ---- turn 910: the sprite prepare thread ---------------------------------------------------------------
// The first time a car sprite variant (a model and its paint remap) is drawn, the frame used to pay the whole
// entry: 2.4-5.2 ms of paint analysis, livery scan and strips — more than half a 144 Hz frame, so the frame missed
// its refresh every time traffic brought a colour the session had not seen (measured: [sprite-spike] 3.4-9.7 ms,
// a 10-24 ms frame). A worker thread now builds the entry instead, from a pixel copy the main thread hands it, and
// EnsureSpriteEntry takes the finished entry without any analysis. The sweep in frame3d.cpp (PrepareCarSprites)
// queues the cars of the level's pool — a car the traffic system spawns off screen is prepared before it enters
// the view. A sprite nothing prepared is still built on the spot, exactly as before.
struct SpritePrepareJob
{
    const void* mKey;
    int mW, mH;
    bool mCarPaint;
    unsigned int mGeneration;
    std::vector<unsigned int> mPixels;
    // Turn 912: the car's sheet layout when the request knows it (the pool sweep does); zero: entry only.
    float mPlanW, mPlanH, mSheetTop;
};
const size_t kPrepareCap = 64; // waiting + finished entries kept ahead of the draw
std::mutex sPrepareMutex;
std::condition_variable sPrepareSignal;
std::deque<SpritePrepareJob> sPrepareQueue;
std::unordered_map<const void*, SpriteTex> sPreparedEntries;
std::unordered_map<const void*, bool> sPreparedFlags; // the carPaint each prepared entry was built for
std::unordered_set<const void*> sPrepareRequested;
unsigned int sPrepareGeneration;
bool sPrepareStarted;
bool sPrepareStopping;
std::thread sPrepareThread;

// Turn 912: a car's sheet resampled ahead of the draw — the pixels BuildCarSheet would make on the frame that
// first draws the car (4-6.5 ms at 4x, more than half a 144 Hz frame). The worker keeps them beside the prepared
// entry they were built from; the draw takes the one it needs and only uploads it.
struct PreparedSheet
{
    int mScale;
    float mPlanW, mPlanH, mTop;
    int mW, mH;
    std::vector<unsigned int> mPixels;
};
// Keyed by the sprite, like sPreparedEntries: the sheets die with the entry they belong to (a key the level keeps in
// the pool but the view never draws does not pile its sheets up against the keys that are drawn).
std::unordered_map<const void*, std::vector<PreparedSheet>> sPreparedSheets;
const size_t kPreparedSheetKeys = 48; // sprite keys whose prepared sheets are kept; the oldest are dropped first
std::deque<const void*> sPreparedSheetOrder;
size_t sPreparedSheetBytes;
// Turn 922: an 8x or 16x sheet is 4-8 texels wide per art pixel — 20 MB for a 60-pixel car at 16x — so the kept
// pixels are bounded by size as well as by key count.
const size_t kPreparedSheetBytes = 96u * 1024u * 1024u;
// Turn 922: a sheet the draw asked for after it met the car (a tier above the 2x/4x the entry prepare builds): the
// worker resamples it off the frame and the draw keeps the lower sheet it has until it arrives. Without this the
// frame that first saw a car close paid 10-80 ms of Lanczos in the models pass (8x 10-26 ms, 16x 59-78 ms).
struct SheetPrepareJob
{
    const void* mKey;
    SpriteTex mEntry; // value copy of the sprite entry the sheet is built from
    float mPlanW, mPlanH, mTop;
    int mScale;
    unsigned int mGeneration;
};
const size_t kSheetJobCap = 12; // waiting sheet jobs (a busy worker holds the newest requests at the tail)
std::deque<SheetPrepareJob> sSheetJobs;
std::unordered_set<unsigned long long> sSheetRequested; // (sprite, scale) in flight or queued
static std::vector<unsigned int> BuildCarSheet(const SpriteTex& e, float planW, float planH, float modelTop,
                                               int scale, int* pW, int* pH);
static unsigned long long SheetToken(const void* pKey, int scale)
{
    return (static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(pKey)) << 5) ^
           static_cast<unsigned long long>(scale & 31);
}

// Turn 910: the worker is joined at a clean exit. A detached thread still using these statics while exit() tears them
// down hung the process after the API's quit.
struct PrepareStop
{
    ~PrepareStop()
    {
        {
            std::lock_guard<std::mutex> lock(sPrepareMutex);
            if (!sPrepareStarted)
            {
                return;
            }
            sPrepareStopping = true;
        }
        sPrepareSignal.notify_all();
        if (sPrepareThread.joinable())
        {
            sPrepareThread.join();
        }
    }
};
PrepareStop sPrepareStop;

// Turn 922: stores a sheet the worker built (the caller holds sPrepareMutex), evicting the oldest sprites' sheets
// when the key count or the byte budget is over.
static void StorePreparedSheet(const void* pKey, PreparedSheet&& sheet)
{
    sPreparedSheetBytes += sheet.mPixels.size() * sizeof(unsigned int);
    const auto it = sPreparedSheets.find(pKey);
    if (it == sPreparedSheets.end())
    {
        sPreparedSheetOrder.push_back(pKey);
        sPreparedSheets.emplace(pKey, std::vector<PreparedSheet>());
    }
    sPreparedSheets[pKey].push_back(std::move(sheet));
    while (!sPreparedSheetOrder.empty() && (sPreparedSheetOrder.size() > kPreparedSheetKeys ||
                                            sPreparedSheetBytes > kPreparedSheetBytes))
    {
        const auto victim = sPreparedSheets.find(sPreparedSheetOrder.front());
        if (victim != sPreparedSheets.end())
        {
            for (const PreparedSheet& s : victim->second)
            {
                sPreparedSheetBytes -= s.mPixels.size() * sizeof(unsigned int);
            }
            sPreparedSheets.erase(victim);
        }
        sPreparedSheetOrder.pop_front();
    }
}

// Drops a sprite's prepared sheets with their bytes and their place in the order (the caller holds sPrepareMutex).
static void DropPreparedSheets(const void* pKey)
{
    const auto it = sPreparedSheets.find(pKey);
    if (it == sPreparedSheets.end())
    {
        return;
    }
    for (const PreparedSheet& sheet : it->second)
    {
        sPreparedSheetBytes -= sheet.mPixels.size() * sizeof(unsigned int);
    }
    sPreparedSheets.erase(it);
    const auto at = std::find(sPreparedSheetOrder.begin(), sPreparedSheetOrder.end(), pKey);
    if (at != sPreparedSheetOrder.end())
    {
        sPreparedSheetOrder.erase(at);
    }
}

void PrepareWorkerMain()
{
    for (;;)
    {
        SpritePrepareJob job;
        SheetPrepareJob sheetJob;
        bool haveSheetJob = false;
        {
            std::unique_lock<std::mutex> lock(sPrepareMutex);
            sPrepareSignal.wait(lock,
                                [] { return !sSheetJobs.empty() || !sPrepareQueue.empty() || sPrepareStopping; });
            if (sPrepareStopping)
            {
                return;
            }
            // Turn 922: a sheet the draw has asked for (a car it is drawing now) goes before the entries of sprites
            // nothing has drawn yet.
            if (!sSheetJobs.empty())
            {
                sheetJob = std::move(sSheetJobs.front());
                sSheetJobs.pop_front();
                haveSheetJob = true;
            }
            else
            {
                job = std::move(sPrepareQueue.front());
                sPrepareQueue.pop_front();
            }
        }
        if (haveSheetJob)
        {
            PreparedSheet sheet;
            sheet.mScale = sheetJob.mScale;
            sheet.mPlanW = sheetJob.mPlanW;
            sheet.mPlanH = sheetJob.mPlanH;
            sheet.mTop = sheetJob.mTop;
            sheet.mPixels = BuildCarSheet(sheetJob.mEntry, sheetJob.mPlanW, sheetJob.mPlanH, sheetJob.mTop,
                                          sheetJob.mScale, &sheet.mW, &sheet.mH);
            std::lock_guard<std::mutex> lock(sPrepareMutex);
            sSheetRequested.erase(SheetToken(sheetJob.mKey, sheetJob.mScale));
            if (sheetJob.mGeneration == sPrepareGeneration && !sheet.mPixels.empty() && sheet.mW > 0 && sheet.mH > 0)
            {
                StorePreparedSheet(sheetJob.mKey, std::move(sheet));
            }
            continue;
        }
        SpriteTex entry;
        BuildSpriteEntry(job.mKey, job.mCarPaint, job.mW, job.mH, std::move(job.mPixels), &entry);
        // Turn 912: the car's sheets at the two tiers a car is first met at (2x far, 4x close) are resampled here,
        // right after the entry they are built from, so the draw that first meets the car uploads finished pixels.
        std::vector<PreparedSheet> sheets;
        if (job.mPlanW > 0.0f && job.mSheetTop > 0.0f && entry.mPaintDone && !entry.mSource.empty())
        {
            static const int kScales[2] = {2, 4};
            for (int k = 0; k < 2; k++)
            {
                PreparedSheet sheet;
                sheet.mScale = kScales[k];
                sheet.mPlanW = job.mPlanW;
                sheet.mPlanH = job.mPlanH;
                sheet.mTop = job.mSheetTop;
                sheet.mPixels =
                    BuildCarSheet(entry, job.mPlanW, job.mPlanH, job.mSheetTop, kScales[k], &sheet.mW, &sheet.mH);
                if (!sheet.mPixels.empty() && sheet.mW > 0 && sheet.mH > 0)
                {
                    sheets.push_back(std::move(sheet));
                }
            }
        }
        std::lock_guard<std::mutex> lock(sPrepareMutex);
        if (job.mGeneration == sPrepareGeneration)
        {
            for (PreparedSheet& sheet : sheets)
            {
                StorePreparedSheet(job.mKey, std::move(sheet));
            }
            sPreparedEntries[job.mKey] = std::move(entry);
            sPreparedFlags[job.mKey] = job.mCarPaint;
        }
    }
}

// Turn 922: asks the prepare thread for the sheet the draw wants at this tier (entry: the sprite it is built from,
// with its sheet layout). Deduped per sprite and tier; the draw keeps the sheet it has until this one arrives.
void RequestSheet(const SpriteTex& entry, int scale)
{
    const void* pKey = entry.mKey;
    if (!pKey || scale <= 0 || scale > 16 || entry.mSource.empty() || entry.mSheetTop <= 0.0f)
    {
        return;
    }
    SheetPrepareJob job;
    job.mKey = pKey;
    job.mScale = scale;
    job.mPlanW = entry.mSheetPlanW;
    job.mPlanH = entry.mSheetPlanH;
    job.mTop = entry.mSheetTop;
    {
        std::lock_guard<std::mutex> lock(sPrepareMutex);
        if (sSheetRequested.find(SheetToken(pKey, scale)) != sSheetRequested.end() || sSheetJobs.size() >= kSheetJobCap)
        {
            return;
        }
        sSheetRequested.insert(SheetToken(pKey, scale));
    }
    job.mEntry = entry;
    {
        std::lock_guard<std::mutex> lock(sPrepareMutex);
        if (!sPrepareStarted)
        {
            sPrepareStarted = true;
            sPrepareThread = std::thread(PrepareWorkerMain);
        }
        job.mGeneration = sPrepareGeneration;
        sSheetJobs.push_back(std::move(job));
    }
    sPrepareSignal.notify_one();
}

// Turn 912: the sheet the worker resampled for this sprite and layout at this scale, if it has one ready.
static bool TakePreparedSheet(const void* pKey, float planW, float planH, float top, int scale,
                              std::vector<unsigned int>* pPixels, int* pW, int* pH)
{
    std::lock_guard<std::mutex> lock(sPrepareMutex);
    const auto it = sPreparedSheets.find(pKey);
    if (it == sPreparedSheets.end())
    {
        return false;
    }
    std::vector<PreparedSheet>& sheets = it->second;
    for (size_t i = 0; i < sheets.size(); i++)
    {
        const PreparedSheet& sheet = sheets[i];
        if (sheet.mScale != scale || fabsf(sheet.mPlanW - planW) > 1e-4f || fabsf(sheet.mPlanH - planH) > 1e-4f ||
            fabsf(sheet.mTop - top) > 1e-4f)
        {
            continue;
        }
        sPreparedSheetBytes -= sheets[i].mPixels.size() * sizeof(unsigned int);
        *pPixels = std::move(sheets[i].mPixels);
        *pW = sheets[i].mW;
        *pH = sheets[i].mH;
        sheets.erase(sheets.begin() + static_cast<ptrdiff_t>(i));
        if (sheets.empty())
        {
            DropPreparedSheets(pKey);
        }
        return true;
    }
    return false;
}

static bool TakePrepared(const void* pKey, bool carPaint, SpriteTex* pOut)
{
    std::lock_guard<std::mutex> lock(sPrepareMutex);
    const auto it = sPreparedEntries.find(pKey);
    if (it == sPreparedEntries.end())
    {
        return false;
    }
    if (sPreparedFlags[pKey] != carPaint)
    {
        // Built for the other kind of use (a billboard first, a car plan later): drop it and let the caller build.
        sPreparedEntries.erase(it);
        sPreparedFlags.erase(pKey);
        DropPreparedSheets(pKey);
        return false;
    }
    *pOut = std::move(it->second);
    sPreparedEntries.erase(it);
    sPreparedFlags.erase(pKey);
    return true;
}

void RequestPrepare(const void* pKey, bool carPaint, float planW, float planH, float sheetTop)
{
    if (!pKey || !sSpriteLoader || sSpriteIndex.find(pKey) != sSpriteIndex.end())
    {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(sPrepareMutex);
        if (sPrepareRequested.find(pKey) != sPrepareRequested.end() ||
            sPrepareQueue.size() + sPreparedEntries.size() >= kPrepareCap)
        {
            return;
        }
    }
    // The game's sprite pixels are read here, on the main thread the loader belongs to; the worker gets its own copy.
    SpriteSource source;
    if (!sSpriteLoader(pKey, &source) || !source.mPixels || source.mWidth <= 0 || source.mHeight <= 0)
    {
        return;
    }
    SpritePrepareJob job;
    job.mKey = pKey;
    job.mW = source.mWidth;
    job.mH = source.mHeight;
    job.mCarPaint = carPaint;
    job.mPlanW = carPaint ? planW : 0.0f;
    job.mPlanH = carPaint ? planH : 0.0f;
    // reG2-3D (carsmith lacquer): a fleet that brings its own paint jobs never asks for a car sheet.
    bool wantSheet = false;
    for (int i = 0; i < PortModels3D::Count() && !wantSheet; i++)
    {
        const PortModels3D::Model* pCar = PortModels3D::Get(i);
        wantSheet = pCar && pCar->mKind == 0 && pCar->mLacquer.empty();
    }
    job.mSheetTop = carPaint && wantSheet ? sheetTop : 0.0f;
    job.mPixels.assign(source.mPixels,
                       source.mPixels + static_cast<size_t>(source.mWidth) * static_cast<size_t>(source.mHeight));
    {
        std::lock_guard<std::mutex> lock(sPrepareMutex);
        if (!sPrepareStarted)
        {
            sPrepareStarted = true;
            sPrepareThread = std::thread(PrepareWorkerMain);
        }
        sPrepareRequested.insert(pKey);
        job.mGeneration = sPrepareGeneration;
        sPrepareQueue.push_back(std::move(job));
    }
    sPrepareSignal.notify_one();
}

// The sprite cache entry for a key, created (source pixels, opaque rectangle, rim/end strips) but NOT uploaded:
// the draw loop chooses one texture tier per sprite per frame from all the cars wearing it, then uploads once.
// Returns the entry even when the loader failed (mSource empty) so a bad key is not retried every frame.
static SpriteTex* EnsureSpriteEntry(const void* pKey, bool carPaint)
{
    if (SpriteTex* pExisting = FindSpriteEntry(pKey))
    {
        // The same sprite may have been first built for a billboard (raw pixels) and then asked for as a car's plan
        // texture: normalise it now and mark it for one re-upload. The entry is updated in place so keys and textures
        // stay one per sprite.
        if (carPaint && !pExisting->mPaintDone)
        {
            SpriteTex prepared;
            if (TakePrepared(pKey, true, &prepared) && prepared.mPaintDone)
            {
                // Turn 910: the prepare thread built the car's analysis while the sprite was still only a billboard
                // (the view change's card): take it rather than analyse the sprite again on this frame.
                pExisting->mPaintDone = true;
                pExisting->mSheetStale = true;
                pExisting->mPaintSource = std::move(prepared.mPaintSource);
                pExisting->mClassSource = std::move(prepared.mClassSource);
                memcpy(pExisting->mPaintColour, prepared.mPaintColour, sizeof(prepared.mPaintColour));
                memcpy(pExisting->mRoofColour, prepared.mRoofColour, sizeof(prepared.mRoofColour));
                memcpy(pExisting->mPartColour, prepared.mPartColour, sizeof(prepared.mPartColour));
                memcpy(pExisting->mPartHas, prepared.mPartHas, sizeof(prepared.mPartHas));
                pExisting->mRimSource = std::move(prepared.mRimSource);
                pExisting->mRimW = prepared.mRimW;
                pExisting->mRimColumns = prepared.mRimColumns;
                pExisting->mEndSource = std::move(prepared.mEndSource);
                pExisting->mEndH = prepared.mEndH;
                pExisting->mEndRear = prepared.mEndRear;
                pExisting->mEndFront = prepared.mEndFront;
                pExisting->mLivery = std::move(prepared.mLivery);
                pExisting->mNeedsUpload = true;
                return pExisting;
            }
            pExisting->mPaintDone = true;
            pExisting->mSheetStale = true;
            pExisting->mPaintSource = pExisting->mSource;
            float paint[3];
            CarPartColours parts;
            if (AnalyzeCarSpritePaint(pExisting->mPaintSource, pExisting->mSourceW, pExisting->mSourceH, paint,
                                      &pExisting->mClassSource, pExisting->mRoofColour, &parts))
            {
                memcpy(pExisting->mPaintColour, paint, sizeof(paint));
                memcpy(pExisting->mPartColour, parts.mColour, sizeof(pExisting->mPartColour));
                memcpy(pExisting->mPartHas, parts.mHas, sizeof(pExisting->mPartHas));
                int rimW = 0, rimColumns = 0;
                pExisting->mRimSource = BuildRimStrip(pExisting->mPaintSource.data(), pExisting->mSourceW,
                                                      pExisting->mSourceH, &rimW, &rimColumns);
                pExisting->mRimW = rimW;
                pExisting->mRimColumns = rimColumns;
                int endH = 0, endRear = 0, endFront = 0;
                pExisting->mEndSource = BuildEndStrip(pExisting->mPaintSource.data(), pExisting->mSourceW,
                                                       pExisting->mSourceH, &endH, &endRear, &endFront);
                pExisting->mEndH = endH;
                pExisting->mEndRear = endRear;
                pExisting->mEndFront = endFront;
                BuildLiveryAnalysis(pExisting);
                pExisting->mNeedsUpload = true;
            }
            else
            {
                pExisting->mPaintSource.clear();
            }
        }
        return pExisting;
    }
    if (SpriteTex prepared; TakePrepared(pKey, carPaint, &prepared))
    {
        // Turn 910: an entry the prepare thread built ahead of the draw is taken as it is — the frame that meets a
        // new car colour pays no analysis.
        sSpriteTextures.push_back(std::move(prepared));
        sSpriteIndex[pKey] = static_cast<int>(sSpriteTextures.size()) - 1;
        return &sSpriteTextures.back();
    }
    SpriteSource source;
    // The key that reaches the loader from the draw loop has to be the same kind of object the billboard path hands it
    // (a game STexture). Logged, because a bad key is a crash inside the loader, not an error it can report.
    if (getenv("REG2_3D_SPRITETEXDBG"))
    {
        fprintf(stderr, "[spritetex] key %p\n", pKey);
    }
    if (!sSpriteLoader || !sSpriteLoader(pKey, &source) || !source.mPixels || source.mWidth <= 0 ||
        source.mHeight <= 0)
    {
        SpriteTex failed;
        failed.mKey = pKey;
        failed.mId = 0;
        failed.mCrispId = 0;
        failed.mRect[0] = failed.mRect[1] = failed.mRect[2] = failed.mRect[3] = 0.0f;
        failed.mTexel[0] = failed.mTexel[1] = 0.0f;
        failed.mRimId = 0;
        failed.mRimColumns = 0;
        failed.mEndId = 0;
        failed.mClassId = 0;
        failed.mEndRear = 0;
        failed.mEndFront = 0;
        failed.mScale = 0;
        failed.mSourceW = failed.mSourceH = 0;
        failed.mRimW = 0;
        failed.mEndH = 0;
        failed.mPaintDone = false;
        failed.mNeedsUpload = false;
        failed.mPaintColour[0] = failed.mPaintColour[1] = failed.mPaintColour[2] = 0.0f;
        failed.mRoofColour[0] = failed.mRoofColour[1] = failed.mRoofColour[2] = 0.0f;
        memset(failed.mPartColour, 0, sizeof(failed.mPartColour));
        memset(failed.mPartHas, 0, sizeof(failed.mPartHas));
        failed.mSheetId = 0;
        failed.mSheetScale = 0;
        failed.mSheetStale = false;
        failed.mSheetPlanW = failed.mSheetPlanH = failed.mSheetTop = 0.0f;
        sSpriteTextures.push_back(failed);
        sSpriteIndex[pKey] = static_cast<int>(sSpriteTextures.size()) - 1;
        return &sSpriteTextures.back();
    }
    SpriteTex entry;
    BuildSpriteEntry(pKey, carPaint, source.mWidth, source.mHeight,
                     std::vector<unsigned int>(source.mPixels,
                                               source.mPixels + static_cast<size_t>(source.mWidth) *
                                                                    static_cast<size_t>(source.mHeight)),
                     &entry);
    sSpriteTextures.push_back(std::move(entry));
    sSpriteIndex[pKey] = static_cast<int>(sSpriteTextures.size()) - 1;
    SpriteTex* pEntry = &sSpriteTextures.back();
    if (getenv("REG2_3D_SPRITEBANDS"))
    {
        fprintf(stderr, "[spritebands] %dx%d rect %.3f %.3f %.3f %.3f texel %.4f %.4f rim %d cols, end rear %d front %d\n",
                source.mWidth, source.mHeight, pEntry->mRect[0], pEntry->mRect[1], pEntry->mRect[2], pEntry->mRect[3],
                pEntry->mTexel[0], pEntry->mTexel[1], pEntry->mRimColumns, pEntry->mEndRear, pEntry->mEndFront);
    }
    return pEntry;
}

GLuint SpriteTexture(const GLFuncs& gl, const void* pKey, int wantedScale = 0, bool carPaint = false)
{
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, carPaint);
    if (!pEntry || pEntry->mSource.empty())
    {
        return 0;
    }
    const bool needsUpload = pEntry->mNeedsUpload || pEntry->mId == 0;
    const int target = wantedScale > 0 ? wantedScale : (needsUpload ? SpriteUpscale() : 0);
    if (target > 0 && (needsUpload || target != pEntry->mScale))
    {
        UploadSpriteTextures(gl, pEntry, target);
        pEntry->mNeedsUpload = false;
    }
    return pEntry->mId;
}

void RefreshSprite(const void* pTexture)
{
    SpriteTex* pEntry = FindSpriteEntry(pTexture);
    SpriteSource source;
    if (!pEntry || !sSpriteLoader || !sSpriteLoader(pTexture, &source))
    {
        return;
    }
    pEntry->mSourceW = source.mWidth;
    pEntry->mSourceH = source.mHeight;
    pEntry->mSource.assign(source.mPixels, source.mPixels + static_cast<size_t>(source.mWidth) * source.mHeight);
    pEntry->mCrispStale = true;
}

// Turn 540: the sprite at the game's own resolution, GL_NEAREST, no mip chain — every art pixel a hard block, the
// picture the classic 2D view draws. Built once per sprite and kept beside the upscaled mId (which the 3D surfaces
// and the third-person billboards keep sampling), and registered with the Vulkan snapshot as a nearest texture.
GLuint SpriteTextureCrisp(const GLFuncs& gl, const void* pKey)
{
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, false);
    if (!pEntry || pEntry->mSource.empty() || pEntry->mSourceW <= 0 || pEntry->mSourceH <= 0)
    {
        return 0;
    }
    if (pEntry->mCrispId == 0 || pEntry->mCrispStale)
    {
        pEntry->mCrispStale = false;
        if (pEntry->mCrispId == 0)
        {
            gl.glGenTextures(1, &pEntry->mCrispId);
        }
        UploadBindTexture(gl, pEntry->mCrispId);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pEntry->mSourceW, pEntry->mSourceH, 0, GL_RGBA,
                        GL_UNSIGNED_BYTE, &pEntry->mSource[0]);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
#if defined(REG2_VK3D)
        PortVkModels::RegisterTexture(pEntry->mCrispId, &pEntry->mSource[0], pEntry->mSourceW, pEntry->mSourceH,
                                      PortVkModels::kNearest);
#endif
    }
    return pEntry->mCrispId;
}

bool CarPaintSample(const void* pKey, float out[3])
{
    if (!pKey)
    {
        return false;
    }
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, true);
    if (!pEntry || !pEntry->mPaintDone)
    {
        return false;
    }
    out[0] = pEntry->mPaintColour[0];
    out[1] = pEntry->mPaintColour[1];
    out[2] = pEntry->mPaintColour[2];
    return out[0] + out[1] + out[2] > 0.01f;
}

bool CarPartSamples(const void* pKey, float out[9][3], bool has[9])
{
    for (int s = 0; s < 9; s++)
    {
        has[s] = false;
        out[s][0] = out[s][1] = out[s][2] = 0.0f;
    }
    if (!pKey)
    {
        return false;
    }
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, true);
    if (!pEntry || !pEntry->mPaintDone)
    {
        return false;
    }
    for (int s = 0; s < 9; s++)
    {
        has[s] = pEntry->mPartHas[s];
        out[s][0] = pEntry->mPartColour[s][0];
        out[s][1] = pEntry->mPartColour[s][1];
        out[s][2] = pEntry->mPartColour[s][2];
    }
    return true;
}

// ---- the car sheet: the sprite as the model's own uv addresses it (turn 302) ----
// The sprite used to be projected onto the car in the fragment shader (models.frag.glsl: PlanUv / PlanRimUv): every
// fragment turned the model-space position into the sprite's canvas, chose between the plan (the top of the car,
// which is what the top-down art really draws), the rim band (the pixels just inside the silhouette, the only side
// the sprite has) and the end band (the nose and the tail), and mixed the paint there. The model file now carries
// that mapping as uv (tools/models/blender/build_car.py: PLAN_UV_REGIONS) and this builds, once per sprite, the
// atlas those uv address — the shader samples it at vUv like any other texture, nothing else:
//   plan   u [0, .75]      v [0, .75)    the sprite's picture seen from above
//   flank  u [.75, .875]   v [0, .75)    the left side:  u = the height fraction (sill 0 .. roof 1), v = along
//          u [.875, 1]     v [0, .75)    the right side: the same
//   rear   u [0, .45]      v [.75, 1]    the tail:      u = across the width,  v = the height fraction
//   front  u [.45, .90]    v [.75, 1]    the nose:      the same
//   roof   u [.90, 1]      v [.75, 1]    one flat colour: the middle of the sprite's roof band (AnalyzeCarSpritePaint)
// Every region is inset by kSheetPad so a bilinear tap on an edge never reads the next region. The flank and end
// panels carry the rim band at the sill (the art's own pixels, sharp) and above it the band's innermost pixel
// averaged along the strip — the panel colour — placed at the band's share of the height the shader used (the
// band's width in cells over the model's height). The plan is the sprite as AnalyzeCarSpritePaint left it (its flat
// paint with the shading kept); there is no second lacquer in the shader any more.
static const float kSheetPad = 0.008f;
static const float kSheetPlan = 0.75f;

// Turn 793: the runtime livery library (car_livery.hpp). REG2_3D_CARLIVERY=0 keeps the old single-colour sheet
// for an A/B; REG2_3D_CARSHARP=0 disables the detail unsharp mask, REG2_3D_CARSHARPAMT scales it.
static bool CarLiveryOn()
{
    static const bool sOn = [] {
        const char* pText = getenv("REG2_3D_CARLIVERY");
        return !(pText && pText[0] == '0');
    }();
    return sOn;
}

static float CarSharpAmount()
{
    static const float sAmount = [] {
        const char* pOff = getenv("REG2_3D_CARSHARP");
        if (pOff && pOff[0] == '0')
        {
            return 0.0f;
        }
        float value = 1.0f;
        if (const char* pText = getenv("REG2_3D_CARSHARPAMT"))
        {
            const float parsed = static_cast<float>(atof(pText));
            if (parsed >= 0.0f && parsed <= 2.5f)
            {
                value = parsed;
            }
        }
        return value;
    }();
    return sAmount;
}

static float SheetClamp(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static float SheetSmooth(float e0, float e1, float x)
{
    const float t = SheetClamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static unsigned int SheetChannel(unsigned int c, int ch)
{
    return (c >> (ch * 8)) & 255u;
}

static unsigned int SheetPack(const float rgb[3])
{
    return (static_cast<unsigned int>(SheetClamp(rgb[2], 0.0f, 255.0f) + 0.5f) << 16) |
           (static_cast<unsigned int>(SheetClamp(rgb[1], 0.0f, 255.0f) + 0.5f) << 8) |
           (static_cast<unsigned int>(SheetClamp(rgb[0], 0.0f, 255.0f) + 0.5f) | 0xFF000000u);
}

static unsigned int SheetMix(unsigned int a, unsigned int b, float t)
{
    const float s = SheetClamp(t, 0.0f, 1.0f);
    float rgb[3];
    for (int c = 0; c < 3; c++)
    {
        const float ca = static_cast<float>(SheetChannel(a, c));
        const float cb = static_cast<float>(SheetChannel(b, c));
        rgb[c] = ca + (cb - ca) * s;
    }
    return SheetPack(rgb);
}

// The whole tile of a region, padding included: the region's interior still maps through SheetFu/SheetFv (inset by
// kSheetPad, matching plan_uv in build_car.py) and the caller clamps those to 0..1, so the margin around every island
// is filled with the island's own edge texels (edge extrusion) instead of the flat sheet background. Mipmap and
// anisotropy taps on a panel edge then read the panel, not a neighbouring island or the paint fill.
static void SheetFullTile(float u0, float v0, float u1, float v1, int w, int h, int* pX0, int* pY0, int* pX1, int* pY1)
{
    *pX0 = ClampInt(static_cast<int>(floorf(u0 * static_cast<float>(w))), 0, w - 1);
    *pY0 = ClampInt(static_cast<int>(floorf(v0 * static_cast<float>(h))), 0, h - 1);
    *pX1 = ClampInt(static_cast<int>(ceilf(u1 * static_cast<float>(w))), *pX0 + 1, w);
    *pY1 = ClampInt(static_cast<int>(ceilf(v1 * static_cast<float>(h))), *pY0 + 1, h);
}

// The lacquer blur, masked by the analyser's paint weight: only paint-class texels bleed into one another, so the
// dark sprite outline, windows, stripes and lamps beside the paint keep their sharp Lanczos edges instead of being
// smeared into the panel. Pixels off the paint class keep their unblurred value.
static void BlurPaintTextureMasked(std::vector<unsigned int>& px, int w, int h, const std::vector<unsigned int>& cls,
                                   int srcW, int srcH, int scale, float sigma)
{
    if (sigma < 0.25f || w < 3 || h < 3 || px.empty() || cls.empty() || srcW <= 0 || srcH <= 0 || scale < 1)
    {
        return;
    }
    const int radius = static_cast<int>(ceilf(sigma * 2.2f));
    if (radius < 1)
    {
        return;
    }
    std::vector<float> kernel(static_cast<size_t>(radius * 2 + 1));
    float total = 0.0f;
    for (int i = -radius; i <= radius; i++)
    {
        const float v = expf(-static_cast<float>(i * i) / (2.0f * sigma * sigma));
        kernel[static_cast<size_t>(i + radius)] = v;
        total += v;
    }
    for (float& v : kernel)
    {
        v /= total;
    }
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    // The paint weight of every upscaled texel, bilinear from the source-resolution class map's green channel.
    std::vector<float> mask(count, 0.0f);
    const auto classPaint = [&](int x, int y) -> float {
        x = x < 0 ? 0 : (x >= srcW ? srcW - 1 : x);
        y = y < 0 ? 0 : (y >= srcH ? srcH - 1 : y);
        return static_cast<float>(SheetChannel(cls[static_cast<size_t>(y) * static_cast<size_t>(srcW) +
                                                     static_cast<size_t>(x)], 1)) *
               (1.0f / 255.0f);
    };
    for (int y = 0; y < h; y++)
    {
        const float fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(scale) - 0.5f;
        const int iy = static_cast<int>(floorf(fy));
        const float ty = fy - static_cast<float>(iy);
        for (int x = 0; x < w; x++)
        {
            const float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(scale) - 0.5f;
            const int ix = static_cast<int>(floorf(fx));
            const float tx = fx - static_cast<float>(ix);
            const float w00 = (1.0f - tx) * (1.0f - ty), w10 = tx * (1.0f - ty);
            const float w01 = (1.0f - tx) * ty, w11 = tx * ty;
            mask[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                classPaint(ix, iy) * w00 + classPaint(ix + 1, iy) * w10 + classPaint(ix, iy + 1) * w01 +
                classPaint(ix + 1, iy + 1) * w11;
        }
    }
    std::vector<float> a(count * 4u, 0.0f);
    std::vector<float> b(count * 4u, 0.0f);
    for (size_t i = 0; i < count; i++)
    {
        const unsigned int p = px[i];
        const float alpha = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
        const float wgt = alpha * mask[i];
        a[i * 4 + 0] = static_cast<float>(p & 255u) * wgt;
        a[i * 4 + 1] = static_cast<float>((p >> 8) & 255u) * wgt;
        a[i * 4 + 2] = static_cast<float>((p >> 16) & 255u) * wgt;
        a[i * 4 + 3] = wgt;
    }
    const auto clampIndex = [](int v, int hi) { return v < 0 ? 0 : (v >= hi ? hi - 1 : v); };
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int k = -radius; k <= radius; k++)
            {
                const int sx = clampIndex(x + k, w);
                const float* sp = &a[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(sx)) * 4u];
                const float wt = kernel[static_cast<size_t>(k + radius)];
                for (int c = 0; c < 4; c++)
                {
                    acc[c] += wt * sp[c];
                }
            }
            float* dp = &b[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u];
            for (int c = 0; c < 4; c++)
            {
                dp[c] = acc[c];
            }
        }
    }
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int k = -radius; k <= radius; k++)
            {
                const int sy = clampIndex(y + k, h);
                const float* sp = &b[(static_cast<size_t>(sy) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u];
                const float wt = kernel[static_cast<size_t>(k + radius)];
                for (int c = 0; c < 4; c++)
                {
                    acc[c] += wt * sp[c];
                }
            }
            const float own = mask[at];
            const unsigned int p = px[at];
            const float alpha = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
            if (own <= 0.001f || alpha <= 0.001f || acc[3] <= 1e-5f)
            {
                continue;
            }
            float rgb[3];
            for (int c = 0; c < 3; c++)
            {
                const float orig = static_cast<float>(SheetChannel(p, c));
                const float blurred = SheetClamp((acc[c] / acc[3]), 0.0f, 255.0f);
                rgb[c] = orig + (blurred - orig) * own;
            }
            px[at] = (p & 0xFF000000u) | (static_cast<unsigned int>(rgb[2] + 0.5f) << 16) |
                     (static_cast<unsigned int>(rgb[1] + 0.5f) << 8) | static_cast<unsigned int>(rgb[0] + 0.5f);
        }
    }
}

// The builder's fraction inside a region: 0 at its first edge, 1 at its last (inset by kSheetPad, as plan_uv in
// build_car.py).
static float SheetFu(int x, int w, float u0, float u1)
{
    const float a = (u0 + kSheetPad) * static_cast<float>(w);
    const float b = (u1 - kSheetPad) * static_cast<float>(w);
    return (static_cast<float>(x) + 0.5f - a) / (b - a > 1e-4f ? b - a : 1e-4f);
}

static float SheetFv(int y, int h, float v0, float v1)
{
    const float a = (v0 + kSheetPad) * static_cast<float>(h);
    const float b = (v1 - kSheetPad) * static_cast<float>(h);
    return (static_cast<float>(y) + 0.5f - a) / (b - a > 1e-4f ? b - a : 1e-4f);
}

// Bilinear, weighted by alpha so a transparent neighbour does not darken the edge (the upscaled sprite is straight
// alpha). Returns 0 where nothing is opaque.
// One channel of a per-pixel map (the class map's paint weight), bilinearly sampled: the plan lacquer's edge then
// fades across the art texel instead of stepping in 4x4-texel blocks (turn 775).
static float SheetBilinearChannel(const unsigned int* pSrc, int w, int h, float fx, float fy, int ch)
{
    const float gx = fx - 0.5f;
    const float gy = fy - 0.5f;
    const int ix = static_cast<int>(floorf(gx));
    const int iy = static_cast<int>(floorf(gy));
    const float tx = SheetClamp(gx - static_cast<float>(ix), 0.0f, 1.0f);
    const float ty = SheetClamp(gy - static_cast<float>(iy), 0.0f, 1.0f);
    const int xs[2] = {ClampInt(ix, 0, w - 1), ClampInt(ix + 1, 0, w - 1)};
    const int ys[2] = {ClampInt(iy, 0, h - 1), ClampInt(iy + 1, 0, h - 1)};
    const float ws[4] = {(1.0f - tx) * (1.0f - ty), tx * (1.0f - ty), (1.0f - tx) * ty, tx * ty};
    float acc = 0.0f;
    for (int k = 0; k < 4; k++)
    {
        const unsigned int p = pSrc[static_cast<size_t>(ys[k >> 1]) * static_cast<size_t>(w) +
                                    static_cast<size_t>(xs[k & 1])];
        acc += static_cast<float>(SheetChannel(p, ch)) * ws[k];
    }
    return acc;
}

static unsigned int SheetBilinear(const unsigned int* pSrc, int w, int h, float fx, float fy)
{
    const float gx = fx - 0.5f;
    const float gy = fy - 0.5f;
    const int ix = static_cast<int>(floorf(gx));
    const int iy = static_cast<int>(floorf(gy));
    const float tx = gx - static_cast<float>(ix);
    const float ty = gy - static_cast<float>(iy);
    const int xs[2] = {ClampInt(ix, 0, w - 1), ClampInt(ix + 1, 0, w - 1)};
    const int ys[2] = {ClampInt(iy, 0, h - 1), ClampInt(iy + 1, 0, h - 1)};
    const float ws[4] = {(1.0f - tx) * (1.0f - ty), tx * (1.0f - ty), (1.0f - tx) * ty, tx * ty};
    float acc[3] = {0.0f, 0.0f, 0.0f};
    float alpha = 0.0f;
    for (int k = 0; k < 4; k++)
    {
        const unsigned int p = pSrc[static_cast<size_t>(ys[k >> 1]) * static_cast<size_t>(w) +
                                    static_cast<size_t>(xs[k & 1])];
        const float a = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
        for (int c = 0; c < 3; c++)
        {
            acc[c] += static_cast<float>(SheetChannel(p, c)) * a * ws[k];
        }
        alpha += a * ws[k];
    }
    if (alpha <= 1e-3f)
    {
        return 0u;
    }
    float rgb[3] = {acc[0] / alpha, acc[1] / alpha, acc[2] / alpha};
    return (SheetPack(rgb) & 0x00FFFFFFu) |
           (static_cast<unsigned int>(SheetClamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f) << 24);
}

// One texel of a flank panel: `profile` is the sprite's rim band averaged along the whole body into one colour per
// band column (the side's own vertical shading by the height fraction), blended into the side's flat panel colour
// above the band. Sampling the band row by row — the way the old shader projected it — put the sprite's windows,
// doors and handles onto the 3D flank as blocks the size of a sprite pixel, which is what read as smeared paint.
static unsigned int FlankTexel(const unsigned int* profile, int band, float t, float span,
                               unsigned int panelColour, unsigned int paint)
{
    if (!profile || band <= 0)
    {
        return paint;
    }
    const float tb = SheetClamp(t / span, 0.0f, 1.0f) * static_cast<float>(band - 1);
    const int k0 = ClampInt(static_cast<int>(tb), 0, band - 1);
    const int k1 = ClampInt(k0 + 1, 0, band - 1);
    const unsigned int c = SheetMix(profile[k0], profile[k1], tb - k0);
    if (t <= span)
    {
        return c;
    }
    const float above = SheetClamp((t - span) / (1.0f - span > 1e-4f ? 1.0f - span : 1e-4f), 0.0f, 1.0f);
    // Turn 345: the band's shading fades out over the first third of the panel above it instead of the whole
    // height. A long fade left the sprite's dark edge colour across the upper flank, and over the corner faces of
    // a box body — the twisted quads between two rings, split into triangles whose vertices stand at different
    // heights — that gradient came out as dark zigzags under the windscreen (the Bank Van's A pillar).
    return SheetMix(c, panelColour, SheetSmooth(0.0f, 0.32f, above));
}

static std::vector<unsigned int> BuildCarSheet(const SpriteTex& e, float planW, float planH, float modelTop,
                                               int scale, int* pW, int* pH)
{
    *pW = 0;
    *pH = 0;
    if (e.mSource.empty() || e.mSourceW <= 0 || e.mSourceH <= 0 || e.mRect[2] <= 0.0f || e.mRect[3] <= 0.0f)
    {
        return std::vector<unsigned int>();
    }
    const int scaleUsed = scale < 1 ? 1 : scale;
    const float ax0 = e.mRect[0] * static_cast<float>(e.mSourceW);
    const float ay0 = e.mRect[1] * static_cast<float>(e.mSourceH);
    const float aw = e.mRect[2] * static_cast<float>(e.mSourceW);
    const float ah = e.mRect[3] * static_cast<float>(e.mSourceH);
    const float fill = kSheetPlan - 2.0f * kSheetPad;
    int w = static_cast<int>(aw * static_cast<float>(scaleUsed) / fill + 0.999f);
    int h = static_cast<int>(ah * static_cast<float>(scaleUsed) / fill + 0.999f);
    // Enough columns in a flank panel for the band at the art's own upscale: a quarter of the sheet width holds
    // both sides.
    const float flankShare = 0.125f - 2.0f * kSheetPad;
    if (e.mRimColumns > 0)
    {
        const int wBand = static_cast<int>(static_cast<float>(e.mRimColumns * scaleUsed) / flankShare + 0.999f);
        if (wBand > w)
        {
            w = wBand;
        }
    }
    if (w < 16)
    {
        w = 16;
    }
    if (h < 16)
    {
        h = 16;
    }
    const bool useLivery = CarLiveryOn() && PortCarLivery::Usable(e.mLivery);
    const auto liveryToRgb = [](const float colour01[3], float outRgb[3]) {
        outRgb[0] = SheetClamp(colour01[0], 0.0f, 1.0f) * 255.0f;
        outRgb[1] = SheetClamp(colour01[1], 0.0f, 1.0f) * 255.0f;
        outRgb[2] = SheetClamp(colour01[2], 0.0f, 1.0f) * 255.0f;
    };
    float paintRgb[3] = {SheetClamp(e.mPaintColour[0], 0.0f, 1.0f) * 255.0f,
                         SheetClamp(e.mPaintColour[1], 0.0f, 1.0f) * 255.0f,
                         SheetClamp(e.mPaintColour[2], 0.0f, 1.0f) * 255.0f};
    float sideRgb[3] = {paintRgb[0], paintRgb[1], paintRgb[2]};
    float frontRgb[3] = {paintRgb[0], paintRgb[1], paintRgb[2]};
    float rearRgb[3] = {paintRgb[0], paintRgb[1], paintRgb[2]};
    if (useLivery)
    {
        liveryToRgb(e.mLivery.mSide, sideRgb);
        liveryToRgb(e.mLivery.mFront, frontRgb);
        liveryToRgb(e.mLivery.mRear, rearRgb);
    }
    const unsigned int paint = SheetPack(paintRgb);
    const unsigned int sidePaint = SheetPack(sideRgb);
    const unsigned int frontPaint = SheetPack(frontRgb);
    const unsigned int rearPaint = SheetPack(rearRgb);
    std::vector<unsigned int> out(static_cast<size_t>(w) * static_cast<size_t>(h), paint);
    // The segment colour at a sprite point (0..1, shade applied), or the caller's region fallback packed.
    const auto liveryColourAt = [&](float sx, float sy, const float fallback01[3], float outRgb[3]) -> unsigned int {
        float c[3];
        if (useLivery && PortCarLivery::ColourAt(e.mLivery, sx, sy, fallback01, c))
        {
            outRgb[0] = SheetClamp(c[0], 0.0f, 1.0f) * 255.0f;
            outRgb[1] = SheetClamp(c[1], 0.0f, 1.0f) * 255.0f;
            outRgb[2] = SheetClamp(c[2], 0.0f, 1.0f) * 255.0f;
            return SheetPack(outRgb);
        }
        outRgb[0] = SheetClamp(fallback01[0], 0.0f, 1.0f) * 255.0f;
        outRgb[1] = SheetClamp(fallback01[1], 0.0f, 1.0f) * 255.0f;
        outRgb[2] = SheetClamp(fallback01[2], 0.0f, 1.0f) * 255.0f;
        return SheetPack(outRgb);
    };

    // With the livery library the sheet starts from the sprite's own untouched pixels: the lacquer pass below
    // replaces every livery-paint pixel with its segment's flat colour and keeps the rest as sharpened detail.
    // Without it the old lacquer copy (AnalyzeCarSpritePaint) is used exactly as before.
    const std::vector<unsigned int>& art = useLivery ? e.mSource : SpritePaintPixels(e);
    const std::vector<unsigned int> cleanArt = SpriteWithoutOutline(art, e.mSourceW, e.mSourceH);
    const bool haveClass = e.mClassSource.size() == e.mSource.size();
    std::vector<unsigned int> scaled;
    UpscaleLanczos(cleanArt.data(), e.mSourceW, e.mSourceH, scaleUsed, &scaled);
    // The old path's lacquer blur, masked by the class map's paint weight so the dark outline, windows, stripes and
    // lamps keep their sharp Lanczos edges (turn 806 dropped the unmasked blur there: it smeared every seam).
    // Turn 832: the livery path skips the blur altogether. Its lacquer is one flat colour per segment now, so
    // blurring paint texels only to overwrite them again is wasted work — and at the new 16x tier the masked blur
    // (radius 30 texels) was 80 of the 146 ms the sheet took to build. On the Taxi sheet dropping it changes
    // nothing but a 1-texel band at each lacquer/detail edge, and there the unblurred texel is the sharper of the
    // two — the detail stays as sharpened as the sprite allows.
    if (!useLivery)
    {
        if (haveClass)
        {
            BlurPaintTextureMasked(scaled, e.mSourceW * scaleUsed, e.mSourceH * scaleUsed, e.mClassSource,
                                   e.mSourceW, e.mSourceH, scaleUsed,
                                   PaintBlurSigma() * static_cast<float>(scaleUsed));
        }
        else
        {
            BlurPaintTexture(scaled, e.mSourceW * scaleUsed, e.mSourceH * scaleUsed,
                             PaintBlurSigma() * static_cast<float>(scaleUsed));
        }
    }
    const int sw = e.mSourceW * scaleUsed;
    const int sh = e.mSourceH * scaleUsed;
    if (useLivery)
    {
        PortCarLivery::SharpenDetail(scaled, sw, sh, e.mLivery, scaleUsed, CarSharpAmount(), art.data(), e.mSourceW,
                                    e.mSourceH);
    }
    // The rim strip the flank is painted from. With the livery library it is cut from the untouched source (the
    // lacquer copy's paint pixels were already flattened to the one global paint colour, which would hide a second
    // livery colour of the flanks); without it the stored strip is used as before.
    int rimColsUsed = e.mRimColumns;
    int rimWUsed = e.mRimW;
    std::vector<unsigned int> rawRim;
    if (useLivery)
    {
        int rw = 0, rc = 0;
        rawRim = BuildRimStrip(e.mSource.data(), e.mSourceW, e.mSourceH, &rw, &rc);
        if (!rawRim.empty() && rc > 0)
        {
            rimColsUsed = rc;
            rimWUsed = rw;
        }
    }
    const std::vector<unsigned int>& rimArt = (useLivery && !rawRim.empty()) ? rawRim : e.mRimSource;

    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    // The plan: the sprite's picture seen from above, at the art rect's own scale. The sprite's baked-in highlight
    // glints are pulled back to the lacquer's own colour: the analyser writes them as a pale sheen towards the
    // brightest paint channel, and magnified on a 3D bonnet a glint two sprite pixels wide came out as a pink patch
    // (the Schmidt's fender). A texel brighter than the base keeps its brightness as the paint colour's own scaled
    // lacquer, so the level's light — which is the real sheen — has a clean panel to reflect in. Only paint-class
    // pixels (the class map's G channel) are touched: a white stripe, a chrome trim, a lamp or a windscreen keeps
    // the sprite's own pixels instead of being pulled towards the body paint.
    const float paintLum = std::max(0.05f, 0.299f * paintRgb[0] + 0.587f * paintRgb[1] + 0.114f * paintRgb[2]);
    // Turn 775: the plan is the lacquer too. The top-down art magnified on the 3D roof and bonnet read as a blurred
    // photograph (the sprite's paint shading smeared by the 4x upscale and the paint-class blur: the user's
    // "wszystko się wtedy robi rozmyte"). A texel the analyser calls body paint (the class map's G weight, sampled
    // bilinearly so the paint edge fades over the art texel instead of stepping in 4x4 blocks) now wears the flat
    // lacquer scaled by its clamped brightness, so the paint keeps only the broad tone of the art and the level's
    // light shades the panel; a stripe, a glass edge, a chrome trim, a lamp or a shut line is another class (or a
    // soft weight below the paint band) and keeps the sprite's own crisp pixels. REG2_3D_CARPLANLAC=0 restores the
    // old glint-only lift for an A/B.
    static const bool sPlanLacquer = [] {
        const char* pText = getenv("REG2_3D_CARPLANLAC");
        return !(pText && pText[0] == '0');
    }();
    // Turn 970: the plan tile is the posterised livery plan (car_livery.hpp: Analysis::mFlat) — one flat colour per
    // sprite pixel, read pixel by pixel: the segment's lacquer on the body, the flat ink colour on the details.
    // The tile is ~20 texels a source pixel and the texture is filtered linearly on the model, so every edge comes
    // out anti-aliased at display resolution instead of smeared over a whole source pixel; the sprite's shading
    // (gloss streaks, soft shadows, edge ramps) is not in the map at all.
    const bool flatPlan = useLivery && e.mLivery.mFlat.size() == e.mSource.size();
    SheetFullTile(0.0f, 0.0f, kSheetPlan, kSheetPlan, w, h, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; y++)
    {
        const float fv = SheetClamp(SheetFv(y, h, 0.0f, kSheetPlan), 0.0f, 1.0f);
        for (int x = x0; x < x1; x++)
        {
            const float fu = SheetClamp(SheetFu(x, w, 0.0f, kSheetPlan), 0.0f, 1.0f);
            const float sx = ax0 + fu * aw;
            const float sy = ay0 + fv * ah;
            if (flatPlan)
            {
                const int px = ClampInt(static_cast<int>(sx), 0, e.mSourceW - 1);
                const int py = ClampInt(static_cast<int>(sy), 0, e.mSourceH - 1);
                const unsigned int f = e.mLivery.mFlat[static_cast<size_t>(py) * static_cast<size_t>(e.mSourceW) +
                                                       static_cast<size_t>(px)];
                out[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                    ((f >> 24) & 255u) >= 102u ? (f | 0xFF000000u) : paint;
                continue;
            }
            // Turn 967: the plan reads the sprite's own pixels, one source pixel at a time, instead of a bilinear
            // resample of the Lanczos-upscaled copy. The tile is ~22 texels a source pixel, so that second resample
            // smeared every detail over its neighbour: the Taxi Xpress' checker came out as soft white blobs with
            // grey smudges in them (the user's screenshot), the sprites' 1-px lines as organic sploshes. Reading
            // the art directly keeps the pixel edges the artist drew — a checker square is a square, a lamp a
            // rectangle — and the lacquer mix below still decides paint against detail on the same source pixel.
            // REG2_3D_CARPLANBIL=1 restores the old bilinear read for an A/B.
            static const bool sPlanBilinear = [] {
                const char* pText = getenv("REG2_3D_CARPLANBIL");
                return pText && pText[0] == '1';
            }();
            unsigned int c = 0u;
            if (sPlanBilinear)
            {
                c = SheetBilinear(&scaled[0], sw, sh, sx * static_cast<float>(scaleUsed),
                                  sy * static_cast<float>(scaleUsed));
            }
            else
            {
                const int px = ClampInt(static_cast<int>(sx), 0, e.mSourceW - 1);
                const int py = ClampInt(static_cast<int>(sy), 0, e.mSourceH - 1);
                c = cleanArt[static_cast<size_t>(py) * static_cast<size_t>(e.mSourceW) + static_cast<size_t>(px)];
            }
            float segRgb[3] = {paintRgb[0], paintRgb[1], paintRgb[2]};
            unsigned int fallbackColour = paint;
            if (useLivery)
            {
                // The livery segment of the sprite pixel under this plan texel: cream on the Medicar's roof and
                // bonnet, red on its flanks and on the cross painted over the roof, each with its own flat lacquer.
                fallbackColour = liveryColourAt(sx, sy, e.mLivery.mTop, segRgb);
            }
            unsigned int texel = ((c >> 24) & 255u) >= 102u ? (c | 0xFF000000u) : fallbackColour;
            if (useLivery || haveClass)
            {
                float paintW = 0.0f;
                if (useLivery)
                {
                    paintW = PortCarLivery::PaintWeightAt(e.mLivery, sx, sy) * 255.0f;
                }
                else if (sPlanLacquer)
                {
                    paintW = SheetBilinearChannel(&e.mClassSource[0], e.mSourceW, e.mSourceH, sx, sy, 1);
                }
                else
                {
                    const int cx = ClampInt(static_cast<int>(sx), 0, e.mSourceW - 1);
                    const int cy = ClampInt(static_cast<int>(sy), 0, e.mSourceH - 1);
                    paintW = static_cast<float>(SheetChannel(
                        e.mClassSource[static_cast<size_t>(cy) * static_cast<size_t>(e.mSourceW) +
                                       static_cast<size_t>(cx)], 1));
                }
                if (paintW > 0.0f)
                {
                    const float segLum = std::max(1.0f, 0.299f * segRgb[0] + 0.587f * segRgb[1] + 0.114f * segRgb[2]);
                    const float lum = 0.299f * static_cast<float>(SheetChannel(texel, 0)) +
                                      0.587f * static_cast<float>(SheetChannel(texel, 1)) +
                                      0.114f * static_cast<float>(SheetChannel(texel, 2));
                    const float ratio = lum / (useLivery ? segLum : paintLum);
                    if (sPlanLacquer)
                    {
                        // Turn 807: with the livery library the lacquer stops at the detail's own texel edge
                        // (0.45..0.55) instead of fading over a whole source pixel (0.35..0.65): that fade put a
                        // half-lacquer halo around every seam, rib and lamp, which magnified into soft edges.
                        const float k = useLivery ? SheetSmooth(0.45f, 0.55f, paintW / 255.0f)
                                                  : SheetSmooth(0.35f, 0.65f, paintW / 255.0f);
                        // Turn 832: the lacquer is one even colour per segment. The art's own shading (the ±16 %
                        // ratio the old path keeps) read on the 3D panel as patches of lighter and darker paint —
                        // the "kolory aut muszą być jednolite" the user called out; the level's light shapes the
                        // body now. The old path keeps its ratio.
                        float lac[3] = {segRgb[0], segRgb[1], segRgb[2]};
                        if (!useLivery)
                        {
                            const float s = SheetClamp(ratio, 0.84f, 1.16f);
                            lac[0] *= s;
                            lac[1] *= s;
                            lac[2] *= s;
                        }
                        texel = SheetMix(texel, SheetPack(lac), k);
                    }
                    else if (paintW > 127.0f)
                    {
                        const float k = SheetSmooth(1.15f, 1.60f, ratio);
                        if (k > 0.0f)
                        {
                            const float s = SheetClamp(ratio, 0.0f, 1.35f);
                            float lac[3] = {segRgb[0] * s, segRgb[1] * s, segRgb[2] * s};
                            texel = SheetMix(texel, SheetPack(lac), k);
                        }
                    }
                }
            }
            out[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = texel;
        }
    }
    const float height = modelTop > 1e-4f ? modelTop : 1.0f;
    const float texelX = planW > 0.0f ? planW / aw : 0.0f;
    const float texelZ = planH > 0.0f ? planH / ah : 0.0f;
    const float spanFlank = SheetClamp(static_cast<float>(rimColsUsed) * texelX / height * 2.0f, 0.18f, 0.70f);
    const int row0 = ClampInt(static_cast<int>(ay0 + 0.5f), 0, e.mSourceH - 1);
    const int row1 = ClampInt(static_cast<int>(ay0 + ah + 0.5f), row0 + 1, e.mSourceH);
    const int col0 = ClampInt(static_cast<int>(ax0 + 0.5f), 0, e.mSourceW - 1);
    const int col1 = ClampInt(static_cast<int>(ax0 + aw + 0.5f), col0 + 1, e.mSourceW);

    const int rowCount = row1 - row0;
    // The flank band per row of the sprite: the sprite's own side shading along the body (two-tone liveries, door
    // stripes, the cab/bed boundary), not one averaged profile for the whole length. Rows that carry the tyres or
    // the side-window glass are mapped to the nearest body row first; the result is smoothed along the body so the
    // top-down art does not come through as single-pixel blocks.
    std::vector<int> rowMap(static_cast<size_t>(rowCount));
    for (int i = 0; i < rowCount; i++)
    {
        rowMap[static_cast<size_t>(i)] = row0 + i;
    }
    if (rimColsUsed > 0 && rimWUsed > 0 && !rimArt.empty())
    {
        const int band = rimColsUsed;
        std::vector<float> lum(static_cast<size_t>(rowCount), 0.0f);
        for (int r = row0; r < row1; r++)
        {
            float acc = 0.0f;
            for (int side = 0; side < 2; side++)
            {
                for (int k = 0; k < band; k++)
                {
                    const unsigned int p =
                        rimArt[static_cast<size_t>(r) * static_cast<size_t>(rimWUsed) +
                               static_cast<size_t>(side * band + k)];
                    acc += 0.299f * static_cast<float>(SheetChannel(p, 0)) +
                           0.587f * static_cast<float>(SheetChannel(p, 1)) +
                           0.114f * static_cast<float>(SheetChannel(p, 2));
                }
            }
            lum[static_cast<size_t>(r - row0)] = acc / (2.0f * static_cast<float>(band));
        }
        std::vector<float> sorted = lum;
        std::sort(sorted.begin(), sorted.end());
        const float median = sorted[sorted.size() / 2];
        std::vector<unsigned char> bad(static_cast<size_t>(rowCount), 0);
        if (median > 8.0f)
        {
            const float dark = median * 0.55f;
            for (int i = 0; i < rowCount; i++)
            {
                if (lum[static_cast<size_t>(i)] < dark)
                {
                    bad[static_cast<size_t>(i)] = 1;
                }
            }
        }
        // A row whose band pixels the analyser called glass is the sprite's side window; the 3D model draws its
        // windows as glass meshes, so reading those pixels into the paint flank put dark blocks under the windows.
        if (haveClass)
        {
            for (int r = row0; r < row1; r++)
            {
                const size_t base = static_cast<size_t>(r) * static_cast<size_t>(e.mSourceW);
                int xl = e.mSourceW, xr = -1;
                for (int x = col0; x < col1; x++)
                {
                    if ((e.mClassSource[base + static_cast<size_t>(x)] >> 24) != 0u)
                    {
                        if (x < xl) xl = x;
                        if (x > xr) xr = x;
                    }
                }
                if (xr < xl)
                {
                    continue;
                }
                int glassSum = 0;
                int count = 0;
                for (int k = 0; k < band; k++)
                {
                    const int xa = ClampInt(xl + k, xl, xr);
                    const int xb = ClampInt(xr - k, xl, xr);
                    glassSum += static_cast<int>(SheetChannel(e.mClassSource[base + static_cast<size_t>(xa)], 0));
                    glassSum += static_cast<int>(SheetChannel(e.mClassSource[base + static_cast<size_t>(xb)], 0));
                    count += 2;
                }
                if (count > 0 && glassSum * 100 > count * 255 * 35)
                {
                    bad[static_cast<size_t>(r - row0)] = 1;
                }
            }
        }
        for (int i = 0; i < rowCount; i++)
        {
            if (!bad[static_cast<size_t>(i)])
            {
                continue;
            }
            int lo = i - 1;
            int hi = i + 1;
            while (lo >= 0 && bad[static_cast<size_t>(lo)])
            {
                lo--;
            }
            while (hi < rowCount && bad[static_cast<size_t>(hi)])
            {
                hi++;
            }
            int pick = i;
            if (lo < 0)
            {
                pick = hi < rowCount ? hi : i;
            }
            else if (hi >= rowCount)
            {
                pick = lo;
            }
            else
            {
                pick = (i - lo <= hi - i) ? lo : hi;
            }
            rowMap[static_cast<size_t>(i)] = row0 + pick;
        }
    }
    std::vector<unsigned int> flankRows[2];
    // The rim band is the old flank path's material: with the livery library the flank is the flat lacquer of the
    // side's segment (see below) and the band is not read at all.
    if (!useLivery && rimColsUsed > 0 && rimWUsed > 0 && !rimArt.empty())
    {
        const int band = rimColsUsed;
        const size_t stride = static_cast<size_t>(rimWUsed);
        static const float kSmooth[5] = {0.06f, 0.24f, 0.40f, 0.24f, 0.06f};
        for (int side = 0; side < 2; side++)
        {
            flankRows[side].assign(static_cast<size_t>(rowCount) * static_cast<size_t>(band), paint);
            for (int i = 0; i < rowCount; i++)
            {
                const size_t srcRow = static_cast<size_t>(rowMap[static_cast<size_t>(i)]) * stride;
                for (int k = 0; k < band; k++)
                {
                    flankRows[side][static_cast<size_t>(i) * static_cast<size_t>(band) + static_cast<size_t>(k)] =
                        rimArt[srcRow + static_cast<size_t>(side * band + k)];
                }
            }
            for (int pass = 0; pass < 2; pass++)
            {
                std::vector<unsigned int> smoothed = flankRows[side];
                for (int i = 0; i < rowCount; i++)
                {
                    for (int k = 0; k < band; k++)
                    {
                        float acc[3] = {0.0f, 0.0f, 0.0f};
                        for (int j = -2; j <= 2; j++)
                        {
                            const int r = ClampInt(i + j, 0, rowCount - 1);
                            const unsigned int p =
                                flankRows[side][static_cast<size_t>(r) * static_cast<size_t>(band) +
                                                static_cast<size_t>(k)];
                            const float wgt = kSmooth[j + 2];
                            for (int c = 0; c < 3; c++)
                            {
                                acc[c] += wgt * static_cast<float>(SheetChannel(p, c));
                            }
                        }
                        smoothed[static_cast<size_t>(i) * static_cast<size_t>(band) + static_cast<size_t>(k)] =
                            SheetPack(acc);
                    }
                }
                flankRows[side].swap(smoothed);
            }
        }
    }
    // The two flank panels: the left side in u [.75, .875], the right in u [.875, 1].
    static const float kFlankU[2][2] = {{0.75f, 0.875f}, {0.875f, 1.0f}};
    const int flankBand = rimColsUsed;
    // Turn 762: the flank's lacquer. The band a flank panel is painted from is the sprite's rim strip — the top-down
    // art's outermost columns — stretched round the whole side of the car, so the artist's painted shading arrives
    // there as a magnified, blurred photograph of the roof view ("wszystko się wtedy robi rozmyte"). A texel in the
    // body paint's own hue now wears the flat lacquer instead and lets the level's light draw the panel; a stripe, a
    // trim line, a lamp or a shut line — another colour — keeps its own pixels from the art. The brightness of the
    // art's broad shading is kept as a narrow band under the lacquer colour, so the panel still fades where the
    // artist shaded it instead of flipping to one flat sheet.
    static const bool sFlankLacquer = [] {
        const char* pText = getenv("REG2_3D_CARFLANK");
        return !(pText && pText[0] == '0');
    }();
    float flankCr = 0.0f, flankCb = 0.0f;
    CarChroma(paintRgb[0], paintRgb[1], paintRgb[2], &flankCr, &flankCb);
    for (int side = 0; side < 2; side++)
    {
        SheetFullTile(kFlankU[side][0], 0.0f, kFlankU[side][1], kSheetPlan, w, h, &x0, &y0, &x1, &y1);
        for (int y = y0; y < y1; y++)
        {
            const float along = SheetClamp(SheetFv(y, h, 0.0f, kSheetPlan), 0.0f, 1.0f);
            const float fy = along * static_cast<float>(rowCount - 1);
            const int r0i = ClampInt(static_cast<int>(floorf(fy)), 0, rowCount - 1);
            const int r1i = ClampInt(r0i + 1, 0, rowCount - 1);
            const float rf = SheetClamp(fy - static_cast<float>(r0i), 0.0f, 1.0f);
            for (int x = x0; x < x1; x++)
            {
                const float t = SheetClamp(SheetFu(x, w, kFlankU[side][0], kFlankU[side][1]), 0.0f, 1.0f);
                unsigned int texel = useLivery ? sidePaint : paint;
                if (useLivery)
                {
                    // Turn 795: the flank is one even lacquer of the side's own livery segment. The rim band is a
                    // six-px foreshortened strip of the top-down art — its outer columns are the shaded edge of the
                    // body, its inner ones reach up onto the roof shoulder — so neither a per-pixel nor a per-row
                    // reading of it gives a clean side (the van's doors smeared, the Medicar picked up a cream
                    // stripe, the Cop Car broke into pale/navy bands). Magnified over the whole flank its non-paint
                    // pixels read as blotches, and the model carries its windows, door seams, handles and trims
                    // itself. The plan and the end panels keep the sprite's sharpened details.
                    texel = sidePaint;
                }
                else if (!flankRows[side].empty() && flankBand > 0)
                {
                    const unsigned int* pRow0 =
                        &flankRows[side][static_cast<size_t>(r0i) * static_cast<size_t>(flankBand)];
                    const unsigned int* pRow1 =
                        &flankRows[side][static_cast<size_t>(r1i) * static_cast<size_t>(flankBand)];
                    const unsigned int c0 = FlankTexel(pRow0, flankBand, t, spanFlank, paint, paint);
                    const unsigned int c1 = FlankTexel(pRow1, flankBand, t, spanFlank, paint, paint);
                    texel = SheetMix(c0, c1, rf);
                    if (sFlankLacquer && texel != paint)
                    {
                        float cr = 0.0f, cb = 0.0f;
                        CarChroma(static_cast<float>(SheetChannel(texel, 0)),
                                  static_cast<float>(SheetChannel(texel, 1)),
                                  static_cast<float>(SheetChannel(texel, 2)), &cr, &cb);
                        const float dcr = cr - flankCr, dcb = cb - flankCb;
                        const float dist = std::sqrt(dcr * dcr + dcb * dcb);
                        const float k = 1.0f - SheetSmooth(0.055f, 0.105f, dist);
                        if (k > 0.0f)
                        {
                            const float lum = 0.299f * static_cast<float>(SheetChannel(texel, 0)) +
                                              0.587f * static_cast<float>(SheetChannel(texel, 1)) +
                                              0.114f * static_cast<float>(SheetChannel(texel, 2));
                            const float s = SheetClamp(lum / paintLum, 0.84f, 1.16f);
                            const float lacRgb[3] = {paintRgb[0] * s, paintRgb[1] * s, paintRgb[2] * s};
                            texel = SheetMix(texel, SheetPack(lacRgb), k);
                        }
                    }
                }
                out[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = texel;
            }
        }
    }
    // The tail in u [0, .45] and the nose in u [.45, .90] of the bottom quarter: the sprite's own end rows, column
    // by column across the car's width (the bumper, grille, lamps and trim stay where the art drew them), read from
    // the lacquer copy with the outline ring cleaned. `panelRows` rows run from the end's silhouette inward,
    // mapped from the bottom of the region upward; above the band the colours fade into the flat paint.
    std::vector<int> colEndTop(static_cast<size_t>(e.mSourceW), 0);
    std::vector<int> colEndBottom(static_cast<size_t>(e.mSourceW), -1);
    for (int c = 0; c < e.mSourceW; c++)
    {
        int top = e.mSourceH;
        int bottom = -1;
        for (int r = 0; r < e.mSourceH; r++)
        {
            const unsigned int p =
                art[static_cast<size_t>(r) * static_cast<size_t>(e.mSourceW) + static_cast<size_t>(c)];
            if (((p >> 24) & 0xFFu) != 0u)
            {
                if (r < top)
                {
                    top = r;
                }
                if (r > bottom)
                {
                    bottom = r;
                }
            }
        }
        colEndTop[static_cast<size_t>(c)] = top < e.mSourceH ? top : 0;
        colEndBottom[static_cast<size_t>(c)] = bottom;
    }
    const int panelRows = ClampInt(static_cast<int>(ah * 0.10f + 0.5f), 4, 24);
    const float spanEnd = SheetClamp(static_cast<float>(panelRows) * texelZ / height, 0.06f, 0.90f);
    const int endColumns = col1 - col0 > 0 ? col1 - col0 : 0;
    std::vector<unsigned int> endCols[2];
    if (endColumns > 0 && !art.empty())
    {
        for (int front = 0; front < 2; front++)
        {
            const unsigned int endPaint = useLivery ? (front ? frontPaint : rearPaint) : paint;
            endCols[front].assign(static_cast<size_t>(endColumns) * static_cast<size_t>(panelRows), endPaint);
            for (int ci = 0; ci < endColumns; ci++)
            {
                const int col = col0 + ci;
                const int edge = front ? (colEndBottom[static_cast<size_t>(col)] >= 0
                                              ? colEndBottom[static_cast<size_t>(col)]
                                              : e.mSourceH - 1)
                                       : colEndTop[static_cast<size_t>(col)];
                for (int step = 0; step < panelRows; step++)
                {
                    const int row = ClampInt(front ? edge - step : edge + step, 0, e.mSourceH - 1);
                    const size_t artAt = static_cast<size_t>(row) * static_cast<size_t>(e.mSourceW) +
                                         static_cast<size_t>(col);
                    // With the livery library the band is sampled from the Lanczos-upscaled, sharpened copy, so
                    // the grille, lamps, plate and trim on the nose/tail get the same crisp detail as the plan.
                    const unsigned int texel =
                        useLivery ? SheetBilinear(&scaled[0], sw, sh,
                                                  (static_cast<float>(col) + 0.5f) * static_cast<float>(scaleUsed),
                                                  (static_cast<float>(row) + 0.5f) * static_cast<float>(scaleUsed))
                                  : cleanArt[artAt];
                    if (((texel >> 24) & 0xFFu) < 102u)
                    {
                        continue;
                    }
                    unsigned int outTexel = texel | 0xFF000000u;
                    if (useLivery && e.mLivery.mFlat.size() == e.mSource.size())
                    {
                        // Turn 970: the end panels wear the same posterised plan as the top (flat lacquer, flat inks).
                        const unsigned int f = e.mLivery.mFlat[artAt];
                        if (((f >> 24) & 255u) >= 102u)
                        {
                            outTexel = f | 0xFF000000u;
                        }
                    }
                    else if (useLivery)
                    {
                        const unsigned char label = e.mLivery.mLabel[artAt];
                        if (label < e.mLivery.mCount)
                        {
                            // A livery-paint pixel on the nose/tail band: the segment's flat lacquer (turn 832 —
                            // the art's shading ratio the band used to keep was what made the panels blotchy); a
                            // grille, lamp, plate or trim pixel (detail) stays sharp.
                            float rgb[3];
                            if (PortCarLivery::SegmentColour(e.mLivery, label, rgb))
                            {
                                float packed[3] = {rgb[0] * 255.0f, rgb[1] * 255.0f, rgb[2] * 255.0f};
                                outTexel = SheetPack(packed);
                            }
                        }
                    }
                    endCols[front][static_cast<size_t>(ci) * static_cast<size_t>(panelRows) +
                                    static_cast<size_t>(step)] = outTexel;
                }
            }
        }
    }
    // The roof in u [.90, 1] of the bottom quarter: one flat colour — the small patch of the sprite's roof band the
    // analyser sampled (mRoofColour), or the lacquer when the band was not found. The builder's roof faces
    // (build_car.py: bake_plan_uv, role "roof") all address the middle of this region.
    {
        const bool haveRoof = e.mRoofColour[0] + e.mRoofColour[1] + e.mRoofColour[2] > 1e-4f;
        float roofRgb[3] = {SheetClamp(e.mRoofColour[0], 0.0f, 1.0f) * 255.0f,
                            SheetClamp(e.mRoofColour[1], 0.0f, 1.0f) * 255.0f,
                            SheetClamp(e.mRoofColour[2], 0.0f, 1.0f) * 255.0f};
        if (useLivery)
        {
            // Turn 793: the flat roof wears the livery's own top segment (the Medicar's cream roof and bonnet, not
            // the red of its flanks). Turn 812: always, not only when the roof band was missing — the old
            // analyser's roof patch is a single sample from the middle of the band, which is where the artist put
            // the sheen, so the Eddy's roof came out yellow-green and the Shark's cream on a green / brown body.
            // The segment colour is the lacquer; the level's light is the sheen. Turn 878: the roof tile wears
            // mRoof — the top segment, except on a canopy sprite (Beamer, Minx, Morton, Maurice, Arachnid, T-Rex)
            // whose cabin the art paints as one glass canopy: its roof is glass and keeps the canopy's own colour.
            liveryToRgb(e.mLivery.mRoof, roofRgb);
        }
        const unsigned int roofColour = (haveRoof || useLivery) ? SheetPack(roofRgb) : paint;
        SheetFullTile(0.90f, kSheetPlan, 1.0f, 1.0f, w, h, &x0, &y0, &x1, &y1);
        for (int y = y0; y < y1; y++)
        {
            for (int x = x0; x < x1; x++)
            {
                out[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = roofColour;
            }
        }
    }
    for (int front = 0; front < 2; front++)
    {
        const float u0 = front ? 0.45f : 0.0f;
        const float u1 = front ? 0.90f : 0.45f;
        SheetFullTile(u0, kSheetPlan, u1, 1.0f, w, h, &x0, &y0, &x1, &y1);
        const auto endAt = [&](int ci, int si) -> unsigned int {
            return endCols[front][static_cast<size_t>(ci) * static_cast<size_t>(panelRows) + static_cast<size_t>(si)];
        };
        for (int y = y0; y < y1; y++)
        {
            const float t = SheetClamp(SheetFv(y, h, kSheetPlan, 1.0f), 0.0f, 1.0f);
            const float tb = SheetClamp(t / spanEnd, 0.0f, 1.0f);
            const float above = SheetClamp((t - spanEnd) / (1.0f - spanEnd > 1e-4f ? 1.0f - spanEnd : 1e-4f),
                                           0.0f, 1.0f);
            const float stepF = tb * static_cast<float>(panelRows - 1);
            const int s0 = ClampInt(static_cast<int>(floorf(stepF)), 0, panelRows - 1);
            const int s1 = ClampInt(s0 + 1, 0, panelRows - 1);
            const float sf = SheetClamp(stepF - static_cast<float>(s0), 0.0f, 1.0f);
            const unsigned int endPaint = useLivery ? (front ? frontPaint : rearPaint) : paint;
            for (int x = x0; x < x1; x++)
            {
                unsigned int c = endPaint;
                if (!endCols[front].empty())
                {
                    const float fu = SheetClamp(SheetFu(x, w, u0, u1), 0.0f, 1.0f);
                    const float cf = fu * static_cast<float>(endColumns - 1);
                    const int c0 = ClampInt(static_cast<int>(floorf(cf)), 0, endColumns - 1);
                    const int c1 = ClampInt(c0 + 1, 0, endColumns - 1);
                    const float cfp = SheetClamp(cf - static_cast<float>(c0), 0.0f, 1.0f);
                    const unsigned int top = SheetMix(endAt(c0, s0), endAt(c1, s0), cfp);
                    const unsigned int bottom = SheetMix(endAt(c0, s1), endAt(c1, s1), cfp);
                    c = SheetMix(top, bottom, sf);
                }
                if (t > spanEnd)
                {
                    c = SheetMix(c, endPaint, SheetSmooth(0.10f, 0.78f, above));
                }
                out[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = c;
            }
        }
    }
    *pW = w;
    *pH = h;
    return out;
}

// Turn 922: uploads a sheet whose pixels are already there (the prepare worker's or a synchronous build's) and
// records the tier it stands for. sheetT0: when this frame's sheet work started (the profiling stat).
static void UploadCarSheetPixels(const GLFuncs& gl, SpriteTex* pEntry, std::vector<unsigned int>& pixels, int w, int h,
                                 int scale, double sheetT0, const char* pSource)
{
    if (!pEntry)
    {
        return;
    }
    if (getenv("REG2_3D_CARSHEETDBG"))
    {
        fprintf(stderr, "[carsheet] build %dx%d scale %d took %.2f ms plan %.2f %.2f top %.3f (%s)\n", w, h, scale,
                NowMs() - sheetT0, pEntry->mSheetPlanW, pEntry->mSheetPlanH, pEntry->mSheetTop, pSource);
    }
    if (pixels.empty() || w <= 0 || h <= 0)
    {
        return;
    }
    if (pEntry->mSheetId)
    {
        gl.glDeleteTextures(1, &pEntry->mSheetId);
        pEntry->mSheetId = 0;
    }
    gl.glGenTextures(1, &pEntry->mSheetId);
    UploadBindTexture(gl, pEntry->mSheetId);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
    gl.glGenerateMipmap(GL_TEXTURE_2D);
    SetSpriteTexParams(gl, true);
#if defined(REG2_VK3D)
    PortVkModels::RegisterTexture(pEntry->mSheetId, &pixels[0], w, h, PortVkModels::kSpriteMips);
#endif
    pEntry->mSheetScale = scale < 1 ? 1 : scale;
    pEntry->mSheetStale = false;
    sStatSheetMs += NowMs() - sheetT0;
    sStatSheets++;
    if (getenv("REG2_3D_CARSHEETDBG"))
    {
        static int sDump;
        char path[128];
        snprintf(path, sizeof(path), "/tmp/carsheet_%03d_%dx%d.rgba", sDump++, w, h);
        if (FILE* pFile = fopen(path, "wb"))
        {
            fwrite("RGBA", 1, 4, pFile);
            const unsigned int wh[2] = {static_cast<unsigned int>(w), static_cast<unsigned int>(h)};
            fwrite(wh, sizeof(wh), 1, pFile);
            fwrite(&pixels[0], sizeof(unsigned int), pixels.size(), pFile);
            fclose(pFile);
        }
        fprintf(stderr,
                "[carsheet] %p %dx%d scale %d (plan %.2f x %.2f, top %.3f; rim %d end %d/%d cols, src %dx%d, rect "
                "%.3f %.3f %.3f %.3f) -> %s\n",
                pEntry->mKey, w, h, pEntry->mSheetScale, pEntry->mSheetPlanW, pEntry->mSheetPlanH, pEntry->mSheetTop,
                pEntry->mRimColumns, pEntry->mEndRear, pEntry->mEndFront, pEntry->mSourceW, pEntry->mSourceH,
                pEntry->mRect[0], pEntry->mRect[1], pEntry->mRect[2], pEntry->mRect[3], path);
    }
}

// Turn 922: builds the sheet on this thread and uploads it (nothing was prepared for it: the sprite's entry came
// in without sheets, or the worker has fallen behind on the first tier).
static void BuildAndUploadCarSheet(const GLFuncs& gl, SpriteTex* pEntry, int scale)
{
    const double sheetT0 = NowMs();
    int w = 0, h = 0;
    std::vector<unsigned int> pixels =
        BuildCarSheet(*pEntry, pEntry->mSheetPlanW, pEntry->mSheetPlanH, pEntry->mSheetTop, scale, &w, &h);
    UploadCarSheetPixels(gl, pEntry, pixels, w, h, scale, sheetT0, "built here");
}

// The car's sheet texture: built once per sprite (and rebuilt when the tier changes), at the size of the first car that
// wears it. The burnt cars of one class share a sprite at different sizes: a sheet that followed them was built anew for
// each of them in every frame. Null when the sprite cannot be read, and the caller falls back on the old plan path.
//
// Turn 922: the tier the camera asks for is not always the one the prepare worker built (it builds 2x and 4x with the
// entry): the first time a car is seen close the demand jumps to 8x (10-26 ms of Lanczos) or 16x (59-78 ms), which
// used to be built right here in the models pass — the stutter that stayed after turns 910/912. Now the wanted tier
// is requested from the worker and the sprite keeps the sheet it has (one tier step softer) for the frames it takes
// to build; only a sprite with no sheet at all is built here, and never above 4x.
static GLuint CarSheetTexture(const GLFuncs& gl, const void* pKey, float planW, float planH, float modelTop)
{
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, true);
    if (!pEntry || pEntry->mSource.empty())
    {
        return 0;
    }
    if (pEntry->mSheetId == 0)
    {
        pEntry->mSheetPlanW = planW;
        pEntry->mSheetPlanH = planH;
        pEntry->mSheetTop = modelTop;
    }
    const int scale = pEntry->mScale > 0 ? pEntry->mScale : SpriteUpscale();
    const bool wanted = pEntry->mSheetId == 0 || pEntry->mSheetScale != scale || pEntry->mSheetStale;
    if (!wanted)
    {
        return pEntry->mSheetId;
    }
    std::vector<unsigned int> pixels;
    int w = 0, h = 0;
    const double sheetT0 = NowMs();
    // Turn 912: a sheet the prepare thread already resampled for this sprite, layout and scale is only uploaded.
    if (TakePreparedSheet(pEntry->mKey, pEntry->mSheetPlanW, pEntry->mSheetPlanH, pEntry->mSheetTop, scale, &pixels, &w,
                          &h))
    {
        UploadCarSheetPixels(gl, pEntry, pixels, w, h, scale, sheetT0, "prepared");
        return pEntry->mSheetId;
    }
    if (pEntry->mSheetId == 0)
    {
        // Nothing at the wanted tier yet. A lower tier the worker built (2x or 4x) goes up now and the wanted one is
        // requested; with nothing prepared the sheet is built here, capped at 4x.
        static const int kLowerTiers[2] = {4, 2};
        for (int k = 0; k < 2; k++)
        {
            const int lower = kLowerTiers[k];
            if (lower < scale &&
                TakePreparedSheet(pEntry->mKey, pEntry->mSheetPlanW, pEntry->mSheetPlanH, pEntry->mSheetTop, lower,
                                  &pixels, &w, &h))
            {
                UploadCarSheetPixels(gl, pEntry, pixels, w, h, lower, sheetT0, "prepared lower tier");
                RequestSheet(*pEntry, scale);
                return pEntry->mSheetId;
            }
        }
        const int buildScale = scale > 4 ? 4 : scale;
        BuildAndUploadCarSheet(gl, pEntry, buildScale);
        if (scale > buildScale)
        {
            RequestSheet(*pEntry, scale);
        }
        return pEntry->mSheetId;
    }
    // A tier change (or a stale sheet) on a sprite that already has a sheet: the worker builds the wanted tier and
    // the sprite keeps the texture it has until it arrives (the same picture one tier step softer for a few frames).
    RequestSheet(*pEntry, scale);
    return pEntry->mSheetId;
}

// reG2-3D (carsmith lacquer): the paint job of a model that names its own colours (PortModels3D::LacquerColour): one
// flat cell a colour, read from the sprite variant the car wears. No analysis, no picture of the sprite: the markings
// are faces of the model that address a cell of their own. Kept in the entry's sheet slot, so it lives and dies with it.
static GLuint CarLacquerTexture(const GLFuncs& gl, const void* pKey, const PortModels3D::Model& model)
{
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, true);
    if (!pEntry || pEntry->mSource.empty() || pEntry->mSourceW <= 0 || pEntry->mSourceH <= 0)
    {
        return 0;
    }
    if (pEntry->mSheetId && !pEntry->mSheetStale)
    {
        return pEntry->mSheetId;
    }
    // REG2_3D_LACQUERGAIN: the sampled colour to the material's, so that the lit body shows the sprite's own colour.
    static const float sGain = getenv("REG2_3D_LACQUERGAIN") ? static_cast<float>(atof(getenv("REG2_3D_LACQUERGAIN"))) : 1.0f;
    const int kCell = 8;
    const int count = static_cast<int>(model.mLacquer.size());
    const int w = count * kCell;
    std::vector<unsigned int> pixels(static_cast<size_t>(w * kCell), 0xFF000000u);
    for (int i = 0; i < count; i++)
    {
        const PortModels3D::LacquerColour& colour = model.mLacquer[static_cast<size_t>(i)];
        float sum[3] = {0.0f, 0.0f, 0.0f};
        int n = 0;
        for (size_t p = 0; p + 1 < colour.mPoints.size(); p += 2)
        {
            const float u = pEntry->mRect[0] + colour.mPoints[p] * pEntry->mRect[2];
            const float v = pEntry->mRect[1] + colour.mPoints[p + 1] * pEntry->mRect[3];
            const int x = ClampInt(static_cast<int>(u * static_cast<float>(pEntry->mSourceW)), 0, pEntry->mSourceW - 1);
            const int y = ClampInt(static_cast<int>(v * static_cast<float>(pEntry->mSourceH)), 0, pEntry->mSourceH - 1);
            const unsigned int texel = pEntry->mSource[static_cast<size_t>(y * pEntry->mSourceW + x)];
            if ((texel >> 24) < 102u)
            {
                continue;
            }
            for (int c = 0; c < 3; c++)
            {
                sum[c] += static_cast<float>(SheetChannel(texel, c));
            }
            n++;
        }
        float rgb[3];
        for (int c = 0; c < 3; c++)
        {
            rgb[c] = SheetClamp((n ? sum[c] / static_cast<float>(n) : colour.mFixed[c] * 255.0f) * sGain, 0.0f, 255.0f);
        }
        // Turn 1081: black paint is black. The sprites draw the black variant in near blacks that lean to green (22 31 32,
        // 34 51 47): on a flat picture among black outlines nobody sees it, on a lit body everybody does. Red lowest, green
        // and blue level and a weak tint are that paint only: dark blue, green, brown, violet and olive keep their hue.
        const float top = std::max(rgb[1], rgb[2]);
        if (n && top < 60.0f && rgb[0] < std::min(rgb[1], rgb[2]) && std::fabs(rgb[1] - rgb[2]) < 0.12f * top &&
            rgb[0] > 0.62f * top)
        {
            rgb[0] = rgb[1] = rgb[2] = 0.7f * rgb[0];
        }
        const unsigned int packed = SheetPack(rgb);
        for (int y = 0; y < kCell; y++)
        {
            std::fill_n(pixels.begin() + static_cast<ptrdiff_t>(y * w + i * kCell), kCell, packed);
        }
    }
    UploadCarSheetPixels(gl, pEntry, pixels, w, kCell, 1, NowMs(), "lacquer");
    return pEntry->mSheetId;
}

// The gang icon for one model's roof patch: the picture cut out of its cell and laid in the middle of a clear sheet with
// the patch's proportions, as large as it fits but hardly larger than the game draws it. One per icon and model.
std::map<std::pair<const void*, int>, GLuint> sEmblems;

static GLuint CarEmblemTexture(const GLFuncs& gl, const void* pKey, int model)
{
    const auto found = sEmblems.find({pKey, model});
    if (found != sEmblems.end())
    {
        return found->second;
    }
    const PortModels3D::Mesh* pMesh = EmblemMesh(model);
    const SpriteTex* pEntry = EnsureSpriteEntry(pKey, false);
    if (!pMesh || !pEntry || pEntry->mSource.empty() || pEntry->mSourceW <= 0 || pEntry->mSourceH <= 0)
    {
        return 0;
    }
    const int sw = pEntry->mSourceW;
    int x0 = sw, y0 = pEntry->mSourceH, x1 = -1, y1 = -1;
    for (int y = 0; y < pEntry->mSourceH; y++)
    {
        for (int x = 0; x < sw; x++)
        {
            if ((pEntry->mSource[static_cast<size_t>(y * sw + x)] >> 24) >= 102u)
            {
                x0 = x < x0 ? x : x0;
                x1 = x > x1 ? x : x1;
                y0 = y < y0 ? y : y0;
                y1 = y > y1 ? y : y1;
            }
        }
    }
    GLuint id = 0;
    if (x1 >= x0)
    {
        const int kScale = 8;
        // One clear pixel round the art, so that its edge is filtered against nothing.
        const int artW = x1 - x0 + 3, artH = y1 - y0 + 3;
        std::vector<unsigned int> art(static_cast<size_t>(artW * artH), 0u), big;
        for (int y = 1; y < artH - 1; y++)
        {
            for (int x = 1; x < artW - 1; x++)
            {
                art[static_cast<size_t>(y * artW + x)] =
                    pEntry->mSource[static_cast<size_t>((y0 + y - 1) * sw + x0 + x - 1)];
            }
        }
        UpscaleLanczos(&art[0], artW, artH, kScale, &big);
        // The patch in the icon's own pixels (64 to a cell) at the size it will have there.
        const float patchW = (pMesh->mMax[0] - pMesh->mMin[0]) * 64.0f;
        const float patchH = (pMesh->mMax[2] - pMesh->mMin[2]) * 64.0f;
        const float kLargest = 1.2f;
        const float size = std::min({kLargest, patchW / static_cast<float>(artW), patchH / static_cast<float>(artH)});
        const int w = std::max(artW * kScale, static_cast<int>(patchW / size * kScale + 0.5f));
        const int h = std::max(artH * kScale, static_cast<int>(patchH / size * kScale + 0.5f));
        std::vector<unsigned int> pixels(static_cast<size_t>(w) * static_cast<size_t>(h), 0u);
        const int left = (w - artW * kScale) / 2, top = (h - artH * kScale) / 2;
        for (int y = 0; y < artH * kScale; y++)
        {
            std::copy_n(big.begin() + static_cast<ptrdiff_t>(y) * artW * kScale, artW * kScale,
                        pixels.begin() + static_cast<ptrdiff_t>(top + y) * w + left);
        }
        gl.glGenTextures(1, &id);
        UploadBindTexture(gl, id);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
        gl.glGenerateMipmap(GL_TEXTURE_2D);
        SetSpriteTexParams(gl, true);
#if defined(REG2_VK3D)
        PortVkModels::RegisterTexture(id, &pixels[0], w, h, PortVkModels::kSpriteMips);
#endif
    }
    sEmblems[{pKey, model}] = id;
    return id;
}

// ---- the walk cycle: a rotation per joint, applied in the joint's own space ----------------

static void MatIdentity(float m[16])
{
    for (int i = 0; i < 16; i++)
    {
        m[i] = 0.0f;
    }
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

// Turn 1213: four lanes at a time, the same sums in the same order. The compiler's own vectors: SSE on x86, NEON on ARM.
typedef float Lanes __attribute__((vector_size(16)));

static void MatMultiply(const float a[16], const float b[16], float out[16])
{
    Lanes column[4], r[4];
    memcpy(column, a, sizeof(column));
    for (int col = 0; col < 4; col++)
    {
        const float* p = b + col * 4;
        r[col] = column[0] * p[0] + column[1] * p[1] + column[2] * p[2] + column[3] * p[3];
    }
    memcpy(out, r, sizeof(r));
}

static void MatRotationX(float angle, float out[16])
{
    MatIdentity(out);
    const float c = cosf(angle);
    const float s = sinf(angle);
    out[5] = c;
    out[6] = s;
    out[9] = -s;
    out[10] = c;
}

static void MatRotationZ(float angle, float out[16])
{
    MatIdentity(out);
    const float c = cosf(angle);
    const float s = sinf(angle);
    out[0] = c;
    out[1] = s;
    out[4] = -s;
    out[5] = c;
}

using namespace PortModels3D::JointPart;

// The hand's poses (tools/models/blender/handmesh.py, the same numbers): a fist, a hand round a weapon's grip and an
// open hand; `open` runs from -1 over 0 to 1. The mesh is modelled open, its fingers straight down, so a finger curls
// about z — the row of the knuckles — and an opened one spreads about x. The thumb's joints take whole rotation vectors.
// The numbers are the left hand's; the right hand mirrors them.
static void FingerTurn(unsigned int part, float open, bool left, float out[16])
{
    static const float kFist[4][3] = {{1.32f, 1.62f, 0.92f}, {1.36f, 1.66f, 0.95f}, {1.38f, 1.66f, 0.95f}, {1.40f, 1.70f, 1.00f}};
    static const float kGrip[4][3] = {{0.72f, 1.32f, 0.62f}, {0.80f, 1.38f, 0.66f}, {0.86f, 1.36f, 0.66f}, {0.92f, 1.26f, 0.62f}};
    static const float kOpen[4][3] = {{-0.10f, 0.02f, 0.00f}, {-0.08f, 0.02f, 0.00f}, {-0.08f, 0.04f, 0.00f}, {-0.06f, 0.06f, 0.00f}};
    static const float kSpread[4] = {0.13f, 0.03f, -0.07f, -0.17f};
    static const float kThumb[3][3][3] = {
        {{0.22f, 1.51f, 0.17f}, {0.03f, 0.17f, -0.97f}, {-0.44f, 0.13f, -0.89f}},
        {{0.39f, 1.46f, 0.21f}, {-0.61f, 0.11f, -0.99f}, {-0.05f, 0.01f, -0.00f}},
        {{0.04f, 0.14f, -0.30f}, {-0.11f, -0.01f, 0.04f}, {-0.16f, -0.00f, -0.04f}}};
    const int joint = (part & kJointFirst) ? 0 : ((part & kJointSecond) ? 1 : 2);
    const float shut = open < 0.0f ? -open : 0.0f;
    const float wide = open > 0.0f ? open : 0.0f;
    const float grip = 1.0f - shut - wide;
    float v[3] = {0.0f, 0.0f, 0.0f};
    if (part & kJointThumb)
    {
        for (int c = 0; c < 3; c++)
        {
            v[c] = kThumb[0][joint][c] * shut + kThumb[1][joint][c] * grip + kThumb[2][joint][c] * wide;
        }
    }
    else
    {
        const int finger = (part & kJointIndex) ? 0 : ((part & kJointMiddle) ? 1 : ((part & kJointRing) ? 2 : 3));
        v[0] = joint == 0 ? kSpread[finger] * wide : 0.0f;
        v[2] = -(kFist[finger][joint] * shut + kGrip[finger][joint] * grip + kOpen[finger][joint] * wide);
    }
    if (!left)
    {
        v[1] = -v[1];
        v[2] = -v[2];
    }
    MatIdentity(out);
    const float angle = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (angle < 1e-5f)
    {
        return;
    }
    const float x = v[0] / angle, y = v[1] / angle, z = v[2] / angle;
    const float c = cosf(angle), s = sinf(angle), t = 1.0f - c;
    out[0] = c + x * x * t;
    out[1] = y * x * t + z * s;
    out[2] = z * x * t - y * s;
    out[4] = x * y * t - z * s;
    out[5] = c + y * y * t;
    out[6] = z * y * t + x * s;
    out[8] = x * z * t + y * s;
    out[9] = y * z * t - x * s;
    out[10] = c + z * z * t;
}

// Turn 1215: thirty joints a body, and a hand keeps its shape for seconds on end: each joint's last turn is kept.
static void FingerPose(unsigned int part, float open, bool left, float out[16])
{
    struct Last
    {
        float mOpen = -9.0f;
        float mTurn[16];
    };
    static thread_local Last sLast[2][5][3];
    const int finger = (part & kJointThumb) ? 4 : ((part & kJointIndex) ? 0 : ((part & kJointMiddle) ? 1 : ((part & kJointRing) ? 2 : 3)));
    Last& last = sLast[left ? 1 : 0][finger][(part & kJointFirst) ? 0 : ((part & kJointSecond) ? 1 : 2)];
    if (last.mOpen != open)
    {
        FingerTurn(part, open, left, last.mTurn);
        last.mOpen = open;
    }
    memcpy(out, last.mTurn, sizeof(last.mTurn));
}

// Yaw about the model's own up axis: the hips and the shoulders turn against each other in a walk, and that twist is
// what makes a body read as walking instead of sliding.
static void MatRotationY(float angle, float out[16])
{
    MatIdentity(out);
    const float c = cosf(angle);
    const float s = sinf(angle);
    out[0] = c;
    out[2] = -s;
    out[8] = s;
    out[10] = c;
}

// Two rotations composed, in the order the joint applies them (the first one is the parent-most).
static void MatTwistAndRoll(float yaw, float roll, float lean, float out[16])
{
    float y[16];
    float z[16];
    float x[16];
    MatRotationY(yaw, y);
    MatRotationZ(roll, z);
    MatRotationX(lean, x);
    float yz[16];
    MatMultiply(y, z, yz);
    MatMultiply(yz, x, out);
}

// The extra motion a joint gets this frame. The rig is Blender's: X bends forward and back (a hanging limb swings
// to -Z, the model's front, on a positive angle), which is what a hip, a knee and an elbow all do when walking; Z is
// roll, the side the arms and the hips move in; Y is the twist of the waist and the shoulders.
//
// The walk is the classic four-part cycle, and every part is a function of the same `phase` (0: the leg passes under
// the body going forward, pi/2: the heel lands, 3*pi/2: the toe leaves the road):
//   thigh   swings with sin, the left leg half a cycle from the right,
//   knee    only ever folds (max(0, sin) — backwards, that is negative about X), most just after the foot leaves
//           the ground and a little again as the weight comes onto the leg,
//   foot    counter-rotates so the sole stays level instead of pointing wherever the shin does,
//   toe     rolls at the push-off,
//   arm     swings against its own side's leg (the elbow bending as the arm comes forward) and hangs a little away
//           from the body — the roll that moves the hand away is positive on the left, whose own axis points the
//           other way, and getting that backwards is what pulled both arms into the chest,
//   hips    roll and bob, the chest rolls the other way, the head stays upright.
// `amp` is 0 for a body standing still — the multiplication by it is what makes a standing pedestrian stand.
static float SmoothStep01(float e0, float e1, float v)
{
    const float t = v < e0 ? 0.0f : (v > e1 ? 1.0f : (v - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

// The two-handed gun hold (weapon class 2, the long guns in the right hand): one solved pose for the carry and one
// for the aim, per arm — {twist, roll, lean, elbow, wrist, wrist_yaw}. `twist` is the turn about the arm's own
// axis, which is what keeps the gun upright (without it the weapon came up on its side, canted 45 degrees), and
// `wrist_yaw` is the hand's own side tilt: it swings the muzzle left and right without moving the arm at all — with
// it the barrel points straight along the body's facing, at the crosshair, instead of 14 degrees off to one side.
// Solved with tools/models/pedpose.py against the rig's own reach (the arm is 0.126 long, the shoulders 0.124
// apart — so the hands meet in front of the chest rather than out at arm's length): when aiming the barrel is
// level to within a degree, the gun upright to 3 degrees, the left palm on the part every long gun carries at the
// same place (SUPPORT_POSED in tools/models/blender/build_weapon.py: 4.2 cm down the barrel and a little under
// the bore — the weapons are built at 0.72 of the icon design space) and the fist at chest height clear of the
// vest; the carry holds it lower, the muzzle ~19 degrees down. The left arm was re-solved (turn 466) for that
// shorter reach: its elbow folds 0.19 -> 0.85 rad in the carry and 0.37 in the aim, the palm still on the support
// to 0.06 mm. The pose
// blends with the game's `attack` flag; the chest's forward lean is taken out at the shoulders and its twist and
// roll out at the chest, so walking and running keep the barrel on the target instead of sweeping +-5 degrees with
// every step.
// Turn 1068: every hold but the first-person ones solved again (tools/models/pedholds.py --solve): the elbows and the
// left upper arm were up to 34 mm inside the chest of a 404 mm body, which from behind read as arms broken off under it.
// The elbows now hang outside the trunk; pedholds.py prints the depth for every armed animation.
static const float kTwoHandCarry[2][6] = {
    {-0.656f, -0.078f, 0.373f, 1.910f, -1.084f, 0.082f},   // right (weapon) arm
    {1.490f, 0.173f, 1.011f, 0.865f, 0.219f, -0.256f},    // left (support) arm
};
static const float kTwoHandAim[2][6] = {
    {-0.933f, -0.008f, 0.376f, 1.699f, -0.443f, -0.906f},
    {1.394f, -0.024f, 1.097f, 0.826f, -0.110f, -0.237f},
};
// The rocket launcher's own aim: its tube lies over the shoulder.
static const float kTubeAim[2][6] = {
    {-0.478f, 0.009f, 0.042f, 2.172f, -0.569f, -0.477f},
    {1.408f, -0.321f, 1.010f, 0.949f, -0.103f, -0.398f},
};
// A one-handed gun in both hands before the chest, as the game's sprites hold every gun (frames 37..52 and 139..142):
// the right hand brings it to the middle without turning the barrel off its line, the left closes over the fist.
static const float kPistolCarry[2][6] = {
    {-1.070f, -0.107f, 0.470f, 1.521f, -1.089f, -0.850f},
    {1.570f, 0.191f, 0.845f, 1.518f, 0.171f, -0.176f},
};
static const float kPistolAim[2][6] = {
    {-0.987f, -0.133f, 0.854f, 1.509f, -0.819f, -0.925f},
    {1.257f, 0.236f, 1.007f, 1.551f, -0.039f, -0.149f},
};
// The aims of the body seen from its own eyes, set by eye from there; the chest the arms cross is not in that picture.
static const float kEyeTwoHandAim[2][6] = {
    {-0.216f, -0.474f, 0.225f, 2.675f, -1.273f, -0.542f},
    {0.865f, -1.062f, 0.492f, 0.766f, -0.279f, -0.055f},
};
static const float kEyePistolAim[2][6] = {
    {-0.368f, 0.283f, 0.481f, 1.151f, -0.134f, -0.266f},
    // The left arm, re-set for the first-person view (the hand used to hang a palm's width left of the grip with
    // the fingers loose, which only the eye in the head could see): more twist and elbow bring the palm under the
    // right fist, on the grip.
    {1.326f, -0.102f, 0.771f, 1.122f, 0.023f, -0.206f},
};
// Turn 803: the two-handed gun at rest (the player's, not aiming). Carried low in the right hand by the thigh —
// the same arm pose as the one-handed rest hold (shoulder 0.12 rad forward, elbow 0.32, a little out) — with the left
// arm hanging free instead of on the fore-end. The models are built in the fist with the muzzle down the hanging
// arm, so a lowered arm lays an SMG or a shotgun down the leg pointing at the road; the old carry (kTwoHandCarry,
// the gun up in both hands at the chest) read as aiming for as long as the player's gun was down.
static const float kTwoHandRest[2][6] = {
    // The right (weapon) arm. Its roll was +0.14, which is towards the body: the hand hung inside the hip.
    // Turn 1189: it hangs like the free one, by its own weight. The elbow was folded twice as far as the other's and the
    // hand turned in, which put the elbow out to the side: an arm held tense.
    {0.040f, -0.075f, 0.050f, 0.140f, 0.000f, 0.010f},
    {0.000f, 0.000f, 0.000f, 0.160f, 0.000f, 0.000f},   // left: unused — the left arm takes the free-arm pose
};
// Turn 1196: the rocket launcher at rest. Its tube reaches two hands' breadths back past the fist and stood in his ribs: the arm is
// turned out a little, so that the tube hangs before the arm and the front grip clear of the thigh. What is added to the arm of
// kTwoHandRest: the shoulder's twist and roll, the hand's twist and lean.
static const float kTubeRest[4] = {0.45f, -0.085f, 0.42f, -0.13f};
// Turn 803: how each weapon type (weapon_type 0..10, Instance::mWeaponModel) rides in the hand when the body moves,
// since a launcher and a pistol do not walk the same way:
//   restSwing  the weapon arm's swing with the step in the rest hold, as a share of a free arm's swing (a pistol
//              at the thigh swings with the walk; a launcher or a flamethrower barely moves);
//   runFold    how far the elbow folds as the walk turns into a run at rest: a gun hanging low would swing into
//              the thigh, so a running body tucks it up to the hip;
//   aimSway    the vertical give of the aimed gun with the steps (radians at a full stride) — the stride's bob is
//              otherwise taken out of the aim, so the gun stays on the line; this is the little that is left.
//   runLift    turn 979: how far the run lifts the carried gun's muzzle off the road (radians at a full run) — the
//              rest hold points the gun at the road by the thigh (turn 790), and a body running like that held its
//              pistol aimed at its own feet; the longer the gun, the more the muzzle has to come up.
static const float kWeaponMotion[11][4] = {
    {0.45f, 0.75f, 0.030f, 0.30f},   // 0 pistol
    {0.34f, 0.36f, 0.026f, 0.44f},   // 1 smg
    {0.16f, 0.22f, 0.016f, 0.30f},   // 2 rocket launcher
    {0.45f, 0.75f, 0.030f, 0.30f},   // 3 shocker
    {0.55f, 0.20f, 0.030f, 0.16f},   // 4 molotov
    {0.55f, 0.20f, 0.030f, 0.16f},   // 5 grenade
    {0.24f, 0.28f, 0.020f, 0.42f},   // 6 shotgun
    {0.55f, 0.70f, 0.030f, 0.30f},   // 7 electro baton
    {0.22f, 0.26f, 0.018f, 0.44f},   // 8 flamethrower
    {0.30f, 0.32f, 0.024f, 0.42f},   // 9 silenced smg
    {0.30f, 0.42f, 0.030f, 0.62f},   // 10 dual pistol: both arms are laden, they swing less and fold less (turn 1171)
};

// The cigarette drag (the smoke branches below): the right arm's pose with the cigarette at the lips, the same
// {twist, roll, lean, elbow, wrist, wrist_yaw} as the two-handed hold, solved with tools/models/pedpose.py so the
// tip of the cigarette in the hand (the white tube and its ember are part of the ped model, weighted to Hand.R —
// tools/models/blender/build_ped.py) sits on the mouth to a tenth of a millimetre, the elbow out and clear of the
// chest. The old pose was a guess that stopped the hand 8 cm short of the face.
static const float kSmoke[6] = {-0.952f, 0.046f, 0.814f, 2.490f, -0.239f, -0.077f};

// A shoulder: the limb's own twist first — the arm hangs along -Y, so a twist is a turn about Y and it is what
// rolls the palm, and the gun in it — then the swing: `lean` forward and `roll` out to the side.
static void MatArm(float twist, float roll, float lean, float out[16])
{
    float t[16];
    float z[16];
    float x[16];
    float zx[16];
    MatRotationY(twist, t);
    MatRotationZ(roll, z);
    MatRotationX(lean, x);
    MatMultiply(z, x, zx);
    MatMultiply(zx, t, out);
}

// Two poses blended by `t`: the rotations mixed element by element and put back on the unit sphere (an nlerp — the
// turns joined here are under a radian, where an exact slerp would not read differently), the translation mixed
// straight. It is what takes a body from the walk into a guard over a few frames instead of in one.
static void MatBlend(const float a[16], const float b[16], float t, float out[16])
{
    if (t >= 1.0f)
    {
        memcpy(out, b, sizeof(float) * 16);
        return;
    }
    if (t <= 0.0f)
    {
        memcpy(out, a, sizeof(float) * 16);
        return;
    }
    float m[16];
    for (int i = 0; i < 16; i++)
    {
        m[i] = a[i] * (1.0f - t) + b[i] * t;
    }
    // Column-major: the array's columns are 0..2, 4..6 and 8..10.
    float x[3] = {m[0], m[1], m[2]};
    float len = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    if (len > 1e-9f)
    {
        x[0] /= len;
        x[1] /= len;
        x[2] /= len;
    }
    float y[3] = {m[4], m[5], m[6]};
    const float d = x[0] * y[0] + x[1] * y[1] + x[2] * y[2];
    for (int i = 0; i < 3; i++)
    {
        y[i] -= d * x[i];
    }
    len = sqrtf(y[0] * y[0] + y[1] * y[1] + y[2] * y[2]);
    if (len > 1e-9f)
    {
        y[0] /= len;
        y[1] /= len;
        y[2] /= len;
    }
    out[0] = x[0];
    out[1] = x[1];
    out[2] = x[2];
    out[3] = 0.0f;
    out[4] = y[0];
    out[5] = y[1];
    out[6] = y[2];
    out[7] = 0.0f;
    out[8] = x[1] * y[2] - x[2] * y[1];
    out[9] = x[2] * y[0] - x[0] * y[2];
    out[10] = x[0] * y[1] - x[1] * y[0];
    out[11] = 0.0f;
    out[12] = m[12];
    out[13] = m[13];
    out[14] = m[14];
    out[15] = 1.0f;
}

// The swing of a leg over the cycle, skewed the way a real step is: the stance (the foot on the road, the hip going
// from in front of the body to behind it) takes longer than the swing back round. A plain sine spends half the
// cycle on each, which is what made the legs look metronomic.
static float SkewStride(float leg)
{
    return sinf(leg + 0.22f * sinf(leg));
}

// Turn 727: the pose values that do not depend on the joint — the stride curves, the knee, the arm swing, the idle
// breath — only on the body's pose state and (for the stride) which side the joint is on. JointPose used to
// recompute them (eight sinf/sinc calls) for every one of the rig's 47 joints: a pedestrian's pose was 47 copies of
// the same arithmetic, the biggest item of the model walk's first pass (0.40 ms a frame at day, measured). They are
// now computed once per pose, two sides (and the guard's own set when he fights), and handed to JointPose; the
// expressions are the same ones, so the poses are unchanged.
struct JointPoseValues
{
    bool pistol;
    bool tube; // the rocket launcher
    bool bottle; // the molotov
    bool left;
    float phase, legPhase, stride, swing, knee, armStride, armSwing, elbow;
    float footPitch, toe, pelvisLift;
    float amp, run, weapon, attack, punch, recoil, smoke, idle;
    float armed, twoHanded, throwable, paired, gunAim, recoilClamped, pExt, pWind;
    float still, breathe, sway, look, fingerOpen;
    float rest, stance, lookYaw;
    float restSwing, runFold, aimSway, runLift, port;
    float freeSwing, freeOut, freeTwist, freeElbow, freeWrist; // FreeArm
    float hipYaw, hipRoll, hipShift;
    float waveYaw[8], waveNod[8], waveRoll[8]; // TorsoWave
    float stepSin, stepUp, stepLift, phaseCos; // turn 1213: what every joint asked sinf for again: the step, its lift a little later
    float cock; // how far the arm is back for a throw that is being wound up
    float fp; // 1 for the player's body seen from its own eyes
    float aimPitch; // how far the aim points up, radians: both shoulders turn by it, arms and gun in one piece
};

// Set round BuildBones for the body it poses (the same thread).
static thread_local float tPoseFirstPerson = 0.0f;
static thread_local float tPoseAimPitch = 0.0f;

// How far the trunk's own motion over a stride goes past the squared-up body of an aimed gun, as {walk, run, lag} of
// Pelvis, Spine, Spine2, Spine3, Chest, Neck2, Neck, Head: each joint follows the one under it a little later, which is
// what a body made of one stiff piece does not do. Twist: the shoulders against the hips. Nod: the give at each foot
// strike, taken back by the neck and the head. Roll: the hips drop towards the leg in the air, the shoulders the other
// way. The same numbers as tools/models/pedpose.py TORSO_*, which draws the strips to judge a change on.
enum TorsoJoint
{
    kTorsoPelvis,
    kTorsoSpine,
    kTorsoSpine2,
    kTorsoSpine3,
    kTorsoChest,
    kTorsoNeck2,
    kTorsoNeck,
    kTorsoHead,
    kTorsoJoints
};
static const float kTorsoTwist[kTorsoJoints][3] = {
    {0.03f, 0.08f, 0.0f},    {-0.02f, -0.05f, 0.10f}, {-0.02f, -0.05f, 0.20f}, {-0.02f, -0.05f, 0.30f},
    {-0.05f, -0.08f, 0.40f}, {0.02f, 0.04f, 0.45f},   {0.03f, 0.06f, 0.50f},   {0.03f, 0.07f, 0.55f}};
static const float kTorsoNod[kTorsoJoints][3] = {
    {0.0f, 0.0f, 0.0f},       {-0.006f, -0.014f, 0.6f}, {-0.006f, -0.014f, 0.8f}, {-0.006f, -0.014f, 1.0f},
    {-0.008f, -0.020f, 1.2f}, {0.006f, 0.014f, 1.5f},   {0.008f, 0.020f, 1.7f},   {0.012f, 0.026f, 2.0f}};
static const float kTorsoRoll[kTorsoJoints][3] = {
    {-0.025f, -0.020f, 0.0f}, {0.018f, 0.012f, 0.15f},   {0.014f, 0.010f, 0.30f},   {0.014f, 0.010f, 0.45f},
    {0.022f, 0.012f, 0.60f},  {-0.010f, -0.006f, 0.60f}, {-0.016f, -0.010f, 0.65f}, {-0.020f, -0.012f, 0.70f}};

static void TorsoWave(float phase, float amp, float run, float loose, JointPoseValues* v)
{
    const float k = amp * loose;
    const auto size = [&](const float row[3]) { return k * (row[0] + (row[1] - row[0]) * run); };
    for (int j = 0; j < kTorsoJoints; j++)
    {
        const float strike = 2.0f * (phase - 1.57079633f);
        v->waveYaw[j] = -size(kTorsoTwist[j]) * SkewStride(phase - kTorsoTwist[j][2]);
        v->waveNod[j] = size(kTorsoNod[j]) * cosf(strike - kTorsoNod[j][2]);
        v->waveRoll[j] = size(kTorsoRoll[j]) * cosf(phase - kTorsoRoll[j][2]);
    }
}

// An arm with nothing to hold, over the stride (pedpose.py free_arm). A walking arm is a pendulum hung from the shoulder: it
// goes as far behind the body as ahead of it, nearly straight behind and folding as it comes forward, the forearm and the
// hand each a little later than the joint above. A running arm is carried bent at a right angle and driven back from the
// shoulder; the fist comes up before the chest and passes the hip. The two arms never swing quite the same twice (`idle` is
// the clock).
static void FreeArm(float legPhase, float amp, float run, float idle, bool left, JointPoseValues* v)
{
    const float arm = legPhase + 3.14159265f - 0.16f;
    const float s = v->armStride;
    const float size = amp * (1.0f + 0.10f * sinf(idle * 0.73f + (left ? 0.0f : 2.1f)));
    const float forward = 0.5f + 0.5f * sinf(arm - 0.45f);
    v->freeSwing = size * ((-0.02f + 0.42f * s) * (1.0f - run) + (-0.16f + 0.86f * s) * run);
    v->freeOut = 0.047f + amp * (0.030f + 0.055f * run) - size * (0.022f + 0.050f * run) * sinf(arm - 0.30f);
    v->freeTwist = amp * ((0.10f + 0.16f * forward) * (1.0f - run) + (0.16f + 0.24f * forward) * run);
    v->freeElbow = 0.16f + size * ((0.02f + 0.36f * forward * forward) * (1.0f - run) + (1.22f + 0.46f * forward) * run);
    v->freeWrist = size * (0.04f - (0.13f - 0.05f * run) * cosf(arm - 0.55f));
}

// The legs' gait over a cycle that starts at the foot's heel strike, in degrees, a walk and a run, and how far the hips
// are over where the lower foot would hold them (kGaitAir, over half a cycle: a run's flight). Solved from the feet by
// tools/models/gait.py, which writes both tables here and in tools/models/pedpose.py: a planted foot goes back under the body
// at one speed, and the hips rise and fall smoothly.
enum GaitTrack
{
    kGaitHip,
    kGaitKnee,
    kGaitPitch,
    kGaitToe
};
// gait.py > kGait
static const int kGaitSamples = 32;
static const float kGait[4][2][kGaitSamples] = {
    {{37.9f, 36.9f, 34.1f, 30.6f, 26.8f, 21.6f, 15.4f, 9.0f, 2.1f, -5.4f, -9.2f, -10.5f, -12.1f, -13.1f, -14.4f, -17.4f, -20.9f, -20.6f, -16.6f, -10.0f, -2.1f, 6.2f, 14.4f, 21.7f, 27.8f, 32.3f, 35.5f, 37.2f, 37.9f, 38.0f, 38.1f, 38.1f},
     {30.0f, 31.5f, 27.9f, 21.0f, 14.4f, 7.8f, 0.5f, -7.8f, -21.7f, -27.6f, -23.7f, -17.4f, -12.1f, -6.9f, -0.2f, 8.5f, 18.3f, 28.3f, 37.5f, 45.2f, 51.5f, 56.3f, 59.8f, 61.9f, 62.7f, 62.3f, 60.8f, 57.8f, 53.2f, 46.5f, 38.4f, 31.8f}}, // hip
    {{22.6f, 26.1f, 27.0f, 28.0f, 29.5f, 27.8f, 24.0f, 19.7f, 14.1f, 7.3f, 7.8f, 13.4f, 18.1f, 23.3f, 27.3f, 26.5f, 23.6f, 28.2f, 38.8f, 50.8f, 59.6f, 63.3f, 63.2f, 60.2f, 55.3f, 48.8f, 40.3f, 30.1f, 20.0f, 13.2f, 12.4f, 16.9f},
     {21.7f, 38.8f, 47.3f, 49.6f, 51.0f, 50.3f, 46.4f, 38.1f, 16.3f, 13.5f, 32.6f, 55.4f, 72.4f, 84.7f, 94.1f, 101.5f, 106.8f, 109.6f, 109.7f, 107.0f, 102.0f, 95.3f, 87.5f, 79.0f, 70.4f, 62.2f, 54.8f, 47.6f, 39.7f, 29.8f, 19.3f, 14.3f}}, // knee
    {{20.0f, 10.6f, 2.4f, -0.4f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f, 0.1f, -1.4f, -4.1f, -8.0f, -14.3f, -22.1f, -31.6f, -42.0f, -50.2f, -55.3f, -57.3f, -55.9f, -51.6f, -44.8f, -36.4f, -27.0f, -17.3f, -8.1f, 0.1f, 7.1f, 13.4f, 19.1f, 22.5f},
     {3.0f, 0.0f, 0.0f, -0.2f, -6.2f, -16.1f, -28.5f, -42.7f, -58.0f, -70.7f, -80.0f, -86.6f, -90.9f, -92.6f, -91.5f, -87.6f, -81.4f, -73.4f, -64.2f, -54.3f, -44.1f, -34.2f, -24.9f, -16.7f, -9.5f, -3.5f, 1.3f, 4.8f, 7.1f, 8.1f, 7.9f, 6.3f}}, // pitch
    {{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.4f, 4.1f, 8.0f, 14.3f, 22.2f, 31.3f, 38.0f, 36.1f, 27.7f, 17.0f, 8.3f, 3.2f, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f},
     {0.0f, 0.0f, 0.0f, 0.2f, 6.2f, 16.1f, 28.5f, 38.5f, 38.0f, 31.1f, 18.6f, 8.0f, 2.4f, 0.4f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, // toe
};
static const float kGaitAir[2][kGaitSamples] = {
    {0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0001f, 0.0001f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0001f, 0.0002f, 0.0000f, 0.0000f, 0.0000f},
    {0.0000f, 0.0000f, 0.0001f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0003f, 0.0003f, 0.0000f, 0.0000f, 0.0047f, 0.0112f, 0.0199f, 0.0305f, 0.0370f, 0.0352f, 0.0328f, 0.0299f, 0.0262f, 0.0222f, 0.0179f, 0.0136f, 0.0094f, 0.0056f, 0.0024f},
};
// gait.py < kGait
// The leg in the model's own units (tools/models/peds.py): thigh, shin, the ankle over the sole, the heel behind it and
// the ball of the foot in front.
static const float kHeelZ = 0.018f, kBallZ = 0.030f;
struct LegLengths
{
    float mThigh = 0.0921f, mShin = 0.0881f, mAnkle = 0.0266f;
};
// Those of the body being posed: every body file has its own (LegsOf).
static thread_local LegLengths tLeg;

static LegLengths LegsOf(const PortModels3D::Model* pModel)
{
    float hip = 0.0f, knee = 0.0f, ankle = 0.0f;
    for (const PortModels3D::Joint& joint : pModel->mJoints)
    {
        const float y = -joint.mInverseBind[13];
        if (joint.mPart & kJointThigh)
        {
            hip = y;
        }
        else if (joint.mPart & kJointCalf)
        {
            knee = y;
        }
        else if (joint.mPart & kJointFoot)
        {
            ankle = y;
        }
    }
    LegLengths legs;
    if (hip > knee && knee > ankle && ankle > 0.0f)
    {
        legs.mThigh = hip - knee;
        legs.mShin = knee - ankle;
        legs.mAnkle = ankle;
    }
    return legs;
}

// One leg's curve in radians at `leg` (pi/2 is the heel strike), eased between its samples and from walk to run.
static float Gait(GaitTrack track, float leg, float run)
{
    float c = (leg - 1.57079633f) / 6.28318531f;
    c = (c - floorf(c)) * static_cast<float>(kGaitSamples);
    const int i = static_cast<int>(c) % kGaitSamples;
    const float t = c - floorf(c);
    float out[2];
    for (int k = 0; k < 2; k++)
    {
        const float* pRow = kGait[track][k];
        const float a = pRow[(i + kGaitSamples - 1) % kGaitSamples], b = pRow[i], d = pRow[(i + 1) % kGaitSamples],
                    e = pRow[(i + 2) % kGaitSamples];
        out[k] = b + 0.5f * t * (d - a + t * (2.0f * a - 5.0f * b + 4.0f * d - e + t * (3.0f * (b - d) + e - a)));
    }
    return (out[0] + (out[1] - out[0]) * run) * 0.0174532925f;
}

// One leg's joints: the swing forward, the knee's fold, the sole's own pitch against the road and the toes' bend.
struct LegPose
{
    float swing, knee, pitch, toe;
};

static LegPose LegPoseAt(float leg, float amp, float run, float stance, bool left)
{
    LegPose out;
    out.swing = Gait(kGaitHip, leg, run) * amp + (left ? 0.10f : -0.14f) * stance;
    // A knee is never locked: a standing body keeps a slight bend.
    out.knee = 0.07f * (1.0f - amp) + Gait(kGaitKnee, leg, run) * amp + 0.11f * stance;
    out.pitch = Gait(kGaitPitch, leg, run) * amp;
    out.toe = Gait(kGaitToe, leg, run) * amp;
    return out;
}

// What keeps the lower foot on the road: the pelvis over its rest height, with a run's two flights a cycle.
static float PelvisHeight(float phase, float amp, float run, float stance)
{
    float reach = 0.0f;
    for (int side = 0; side < 2; side++)
    {
        const LegPose leg = LegPoseAt(phase + (side ? 0.0f : 3.14159265f), amp, run, stance, side == 1);
        const float sole = sinf(leg.pitch);
        reach = fmaxf(reach, tLeg.mThigh * cosf(leg.swing) + tLeg.mShin * cosf(leg.swing - leg.knee) +
                                 tLeg.mAnkle * cosf(leg.pitch) + fmaxf(-kBallZ * sole, kHeelZ * sole));
    }
    float c = (phase - 1.57079633f) / 3.14159265f;
    c -= floorf(c);
    c *= static_cast<float>(kGaitSamples);
    const int i = static_cast<int>(c) % kGaitSamples, next = (i + 1) % kGaitSamples;
    const float t = c - floorf(c);
    const float walking = kGaitAir[0][i] + (kGaitAir[0][next] - kGaitAir[0][i]) * t;
    const float running = kGaitAir[1][i] + (kGaitAir[1][next] - kGaitAir[1][i]) * t;
    const float air = (walking + (running - walking) * run) * amp;
    return reach - (tLeg.mThigh + tLeg.mShin + tLeg.mAnkle) + air;
}

static void PrepareJointPose(bool left, float phase, float amp, float run, float weapon, float attack, float punch,
                             float recoil, float smoke, float idle, float rest, float look, int weaponType,
                             JointPoseValues* v, const JointPoseValues* pOther = nullptr)
{
    v->left = left;
    v->fp = tPoseFirstPerson;
    v->aimPitch = tPoseAimPitch;
    v->tube = weaponType == 2;
    v->bottle = weaponType == 4;
    v->phase = phase;
    v->legPhase = left ? phase : phase + 3.14159265f;
    const float legPhase = v->legPhase;
    v->stride = SkewStride(legPhase);
    v->stepSin = sinf(legPhase + 3.14159265f);
    v->stepUp = fmaxf(0.0f, sinf(legPhase + 3.14159265f + 1.15f));
    v->stepLift = fmaxf(0.0f, sinf(legPhase + 3.14159265f + 0.2f));
    v->phaseCos = pOther ? pOther->phaseCos : cosf(phase);
    // `amp` is the size of the stride (0 standing, 1 a full step) and `run` how far the walk has turned into a run
    // (0 walking, 1 running); the caller takes both from the body's own speed, so a body speeding up lengthens its
    // stride and then bends into the run over the in-between strides instead of snapping from a walk to a run.
    // Running means a longer swing, higher knees, the body leaning into it and the arms bent up — a walking pose at
    // a running pace reads as a body skating across the road.
    run = run < 0.0f ? 0.0f : (run > 1.0f ? 1.0f : run);
    amp = amp < 0.0f ? 0.0f : (amp > 1.0f ? 1.0f : amp);
    v->amp = amp;
    v->run = run;
    // The arm swings against its own side's leg, but a shade late: a real arm follows the leg instead of being
    // welded to it, and that small lag is most of what separates a body that walks from a puppet that ticks.
    v->armStride = -SkewStride(legPhase - 0.16f);
    // With a gun in his hands a pedestrian does not swing his arms: they carry it in front of him and only give a
    // little with the steps.
    v->armed = weapon > 0.0f ? 1.0f : 0.0f;
    v->armSwing = 0.40f * amp * (1.0f + 0.55f * run) * v->armStride * (1.0f - 0.80f * v->armed);
    v->elbow = 0.42f * amp * (0.30f + 0.70f * v->stepUp);
    // Weapon classes: 1 one-handed gun, 2 two-handed long gun, 3 thrown weapon (molotov, grenade) — which the game's
    // own Punching_4 frames animate as a throw — and 4 a pistol in each hand (weapon_type 10, the paired pistols),
    // where both arms take the one-handed gun's pose, the left one mirrored about the body's own centre line.
    // `attack` is the game's bAttacking (aiming / firing), `recoil` the shot's kick, `punch` the game's Punching_4
    // frame progress (0..1, negative when the body is not punching).
    // The one-handed guns take both hands too; the baton (weapon_type 7) does not.
    v->pistol = weapon > 0.5f && weapon < 1.5f && weaponType != 7;
    v->twoHanded = (weapon > 1.5f && weapon < 2.5f) || v->pistol ? 1.0f : 0.0f;
    v->throwable = (weapon > 2.5f && weapon < 3.5f) ? 1.0f : 0.0f;
    v->paired = weapon > 3.5f ? 1.0f : 0.0f;
    // How far the gun is up on its target (0 carried, 1 aimed): the body squares on the target as it comes up.
    v->gunAim = (weapon > 0.0f && v->throwable < 0.5f) ? attack : 0.0f;
    // Turn 790: the rest hold of a carried gun (frame3d.cpp: the player's AIM control raises the gun through
    // `attack` and lets it down to `rest`).
    v->rest = rest < 0.0f ? 0.0f : (rest > 1.0f ? 1.0f : rest);
    // The trunk moves freely, less with a gun carried and not at all with one on a target.
    if (pOther) // the trunk and the hips are the same from either side
    {
        memcpy(v->waveYaw, pOther->waveYaw, sizeof(v->waveYaw));
        memcpy(v->waveNod, pOther->waveNod, sizeof(v->waveNod));
        memcpy(v->waveRoll, pOther->waveRoll, sizeof(v->waveRoll));
    }
    else
    {
        TorsoWave(phase, amp, run, (1.0f - v->gunAim) * (1.0f - 0.5f * v->armed), v);
    }
    FreeArm(legPhase, amp, run, idle, left, v);
    // The hips over the stride: they turn with the leading leg, drop on the side of the leg that is off the ground (the
    // left one is mid-swing at phase 0), and the body drifts over the foot that carries it. The leg takes all three
    // back out (Hip), so a foot on the road stays where it was put.
    v->hipYaw = pOther ? pOther->hipYaw : 0.10f * amp * SkewStride(phase + 3.14159265f) + v->waveYaw[kTorsoPelvis];
    v->hipRoll = -0.055f * amp * v->phaseCos + v->waveRoll[kTorsoPelvis];
    v->hipShift = -0.0042f * amp * v->phaseCos;
    // The aim stance: with a gun up on a target and the legs under him, he stands as a shot is taken — the left
    // foot forward, the right back (a stride's own swing split, so a walking body keeps walking into the stance),
    // the knees softened. It fades out with the stride: a running body has no time to plant its feet.
    const float stance = v->gunAim * (1.0f - 0.55f * amp);
    v->stance = stance;
    const LegPose legs = LegPoseAt(legPhase, amp, run, stance, left);
    v->swing = legs.swing;
    v->knee = legs.knee;
    v->footPitch = legs.pitch;
    v->toe = legs.toe;
    v->pelvisLift = pOther ? pOther->pelvisLift : PelvisHeight(phase, amp, run, stance);
    v->recoilClamped = recoil < -0.30f ? -0.30f : // the gun comes back a little past its place
                        (recoil > 1.4f ? 1.4f : recoil);
    v->pExt = 0.0f;
    v->pWind = 0.0f;
    v->cock = punch < 0.0f ? v->throwable * attack * (1.0f - v->fp) : 0.0f;
    if (punch >= 0.0f)
    {
        const float t = punch > 1.0f ? 1.0f : punch;
        const float s = sinf(3.14159265f * t);
        v->pExt = s * s; // 0 at the guard, 1 at the strike, back to the guard
        v->pWind = 1.0f - SmoothStep01(0.22f, 0.55f, t);
    }
    // The fingers (FingerPose): -1 a fist, 0 round a weapon's grip, 1 an open hand. A hand on a gun stays on its grip;
    // the throwing hand holds the weapon while it is carried and opens as the throw releases (Punching_4 drives it
    // through `pExt`); a punch is a fist; the cigarette hand barely opens round the paper; a bare hand hangs half open.
    float fingerOpen = 0.55f;
    if (weapon > 0.0f && v->throwable < 0.5f)
    {
        fingerOpen = 0.0f;
    }
    else if (v->throwable > 0.5f && !left)
    {
        // Turn 1041: a bottle is thicker than a gun's grip, so the fingers lie wider round it
        // (tools/models/propsmith/weapons.py THROWN_FIST is the middle of this hand).
        const float kThrownGrip = 0.75f;
        fingerOpen = punch >= 0.0f ? kThrownGrip + (1.0f - kThrownGrip) * v->pExt : kThrownGrip;
    }
    else if (punch >= 0.0f)
    {
        fingerOpen = -1.0f;
    }
    else if (smoke > 0.01f && !left)
    {
        fingerOpen = 0.55f * (1.0f - smoke) + 0.16f * smoke;
    }
    else
    {
        // The hand closes loosely in a run.
        fingerOpen = 0.55f - 1.00f * run * amp + 0.08f * amp * sinf(legPhase + 3.14159265f - 0.9f);
    }
    fingerOpen = fingerOpen < -1.0f ? -1.0f : (fingerOpen > 1.0f ? 1.0f : fingerOpen);
    v->fingerOpen = fingerOpen;
    // A standing body is not a statue: it breathes, its weight drifts from foot to foot and it looks about. `still`
    // is how much of that shows (none while the legs are carrying him somewhere) and `idle` is the clock it runs on.
    float still = 1.0f - 2.2f * amp - run;
    still = still < 0.0f ? 0.0f : (still > 1.0f ? 1.0f : still);
    v->still = still;
    v->breathe = pOther ? pOther->breathe : sinf(idle * 1.35f);
    v->sway = pOther ? pOther->sway : idle != 0.0f ? IdleShift(idle) : 0.0f; // the shapes of PoseKey
    v->look = pOther ? pOther->look : sinf(idle * 0.31f + 0.7f);
    {
        // Turn 803: the weapon's own walk and run character (kWeaponMotion): how much the carried gun swings with
        // the step, how far a run tucks it up, and the little vertical give of the aimed gun.
        const int wt = weaponType < 0 ? 0 : (weaponType > 10 ? 10 : weaponType);
        v->restSwing = kWeaponMotion[wt][0];
        // A gun in one hand runs as an arm does: the swing of the step grows to nearly a free arm's in a run.
        v->restSwing += (fminf(0.90f, 2.0f * v->restSwing) - v->restSwing) * run;
        // A long gun is not run with in one hand: as the walk turns into a run it comes up across the body in both
        // hands (the carry hold, lowered by the shoulders) and goes back down to the thigh as he slows. The same
        // lowering takes a pedestrian's carried gun down from his face while he runs (pedpose.py `port`).
        v->port = (weapon > 1.5f && weapon < 2.5f) ? (1.0f - attack) * SmoothStep01(0.30f, 0.85f, run * amp) : 0.0f;
        v->runFold = kWeaponMotion[wt][1];
        v->aimSway = kWeaponMotion[wt][2];
        v->runLift = kWeaponMotion[wt][3];
    }
    // Turn 800: the head turned towards what the body is looking at (frame3d.cpp: the player passing by). The
    // instance angle and the spine's own yaw turn the same way about the model's up axis, so a world yaw `look` is
    // handed to the joints as -look: a positive joint yaw turns the face towards the body's right, a positive
    // instance angle turns the body clockwise too, while the world bearing grows the other way round.
    v->lookYaw = -look;
    v->weapon = weapon;
    v->attack = attack;
    v->punch = punch;
    v->recoil = recoil;
    v->smoke = smoke;
    v->idle = idle;
}

// The throwing arm, {twist, roll, lean, elbow, wrist}: back beside the head with the elbow out, over the shoulder as what is
// thrown leaves the hand, and down across the body after it. Solved with tools/models/pedclips.py for where the hand and the
// elbow are. `t` is the throw's progress; 0 is the arm held back.
static void ThrowArm(unsigned int part, float t, float out[16])
{
    static const float kArm[3][5] = {{1.423f, -1.692f, -0.049f, 1.255f, -0.30f}, {1.361f, -2.434f, 0.464f, 0.637f, -0.10f},
                                     {-0.644f, -0.435f, 0.906f, 0.777f, 0.30f}};
    const float over = SmoothStep01(0.06f, 0.36f, t), down = SmoothStep01(0.34f, 0.72f, t);
    float pose[3][16], through[16];
    for (int i = 0; i < 3; i++)
    {
        if (part & kJointUpperArm)
        {
            MatArm(kArm[i][0], kArm[i][1], kArm[i][2], pose[i]);
        }
        else
        {
            MatRotationX(kArm[i][(part & kJointForeArm) ? 3 : 4], pose[i]);
        }
    }
    MatBlend(pose[0], pose[1], over, through);
    MatBlend(through, pose[2], down, out);
}

static void JointPose(unsigned int part, const JointPoseValues& pv, float out[16])
{
    MatIdentity(out);
    const bool left = pv.left;
    const float phase = pv.phase;
    const float legPhase = pv.legPhase;
    const float stride = pv.stride;
    const float amp = pv.amp;
    const float run = pv.run;
    const float swing = pv.swing;
    const float knee = pv.knee;
    const float armStride = pv.armStride;
    const float armed = pv.armed;
    const float armSwing = pv.armSwing;
    const float elbow = pv.elbow;
    const float twoHanded = pv.twoHanded;
    const float throwable = pv.throwable;
    const float paired = pv.paired;
    const float gunAim = pv.gunAim;
    const float recoilClamped = pv.recoilClamped;
    const float pExt = pv.pExt;
    const float pWind = pv.pWind;
    const float fingerOpen = pv.fingerOpen;
    const float still = pv.still;
    const float breathe = pv.breathe;
    const float sway = pv.sway;
    const float look = pv.look;
    const float weapon = pv.weapon;
    const float attack = pv.attack;
    const float punch = pv.punch;
    const float smoke = pv.smoke;
    const float rest = pv.rest;
    const float stance = pv.stance;
    const float lookYaw = pv.lookYaw;
    const float restSwing = pv.restSwing;
    const float runFold = pv.runFold;
    const float aimSway = pv.aimSway;
    const float runLiftValue = pv.runLift;
    // Turn 803: how far the carried gun is down in the rest hold (frame3d.cpp: the player with no AIM held), and the
    // two-handed hold's own angles blended carry -> aim, or down to the rest hold when that is in effect: the
    // weapon arm's {twist, roll, lean, elbow, wrist, wrist_yaw} for one arm.
    const float restHold = rest * (1.0f - attack) * (1.0f - pv.port);
    // Turn 1194: what is thrown is not held out before him while he only stands or walks: a grenade hangs in the hand like a
    // gun, a lit bottle stays upright with the elbow at the ribs.
    const float thrownRest = restHold * (1.0f - pv.fp);
    const float thrownArm = (pv.bottle ? -0.24f : -0.14f) * thrownRest;
    // A runner's elbow is bent, with a grenade in the hand as well; and it hangs clear of the thigh.
    const float thrownElbow = (pv.bottle ? 0.14f : -0.72f + 0.62f * run * amp) * thrownRest;
    const float thrownOut = (pv.bottle ? -0.02f : -0.13f) * thrownRest;
    const float thrownWrist = (pv.bottle ? 0.0f : -0.35f) * thrownRest;
    const bool eyes = pv.fp > 0.5f;
    const auto& carryHold = pv.pistol ? kPistolCarry : (pv.tube && !eyes ? kTubeAim : kTwoHandCarry);
    const auto& aimHold = pv.pistol ? (eyes ? kEyePistolAim : kPistolAim)
                                    : (eyes ? kEyeTwoHandAim : (pv.tube ? kTubeAim : kTwoHandAim));
    const auto twoHand = [&](int arm, int k)
    {
        return carryHold[arm][k] + (aimHold[arm][k] - carryHold[arm][k]) * attack +
               (kTwoHandRest[arm][k] - carryHold[arm][k]) * restHold;
    };
    // Turn 803: the walking arm's own swing (the one a free arm makes), and the weapon's share of it at rest; and the
    // give of an aimed gun with the step (small: the stride's bob is otherwise taken out of the aim).
    const float stepSwing = 0.40f * amp * (1.0f + 0.55f * run) * armStride;
    // Turn 979: the carried gun's arm swings with the stride in a run as well as in a walk — the run used to cut its
    // swing in half, so the gun arm hung frozen on the chest while the legs and the free arm ran.
    const float restStep = restHold * restSwing * stepSwing * (1.0f - 0.10f * run);
    const float aimGive = gunAim * aimSway * amp * pv.stepSin;
    // Turn 803: the elbow lifts the lowered gun to the hip as the walk turns into a run and as the arm comes forward
    // in a step (restTuck) and the wrist tips it back the same amount, so the carried gun keeps pointing at the road
    // instead of coming up to the horizon — a running body otherwise looked like it was aiming the pistol.
    const float restTuck = restHold * (runFold * run + 0.35f * elbow);
    // Turn 979: and in a run the muzzle comes up off the road (restLift: a runner does not carry his pistol aimed at
    // his own feet), with the elbow giving a little with each step (restBob: the hand rides the stride's bounce).
    const float restLift = restHold * runLiftValue * run;
    const float restBob =
        restHold * 0.10f * amp * (1.0f + 0.5f * run) * pv.stepUp;
    // Turn 985: the pitch the carried gun's barrel takes from the step's swing of the whole arm (restStep) and from
    // the shoulder's bob. The wrist takes it back, so the gun bobs with the hand at his side without waving at the
    // road: the pistol's barrel swept 30 degrees in a walk and 43 in a run, now 10 and 18.
    const float restLine = restStep + restHold * 0.05f * amp * pv.stepSin;
    if (part & kJointHip)
    {
        // The leg's swing is split over two joints: the hip takes the larger part and its roll lets the leg splay out
        // a little as the knee comes up, and the thigh finishes the stride. One joint swung the whole leg from a
        // single point and read as a doll's leg.
        // Turn 790: the aim stance splays the thighs a little out of the hip, so the feet stand apart instead of
        // on one line under the raised gun.
        const float splay = -0.030f * amp - 0.025f * run + 0.100f * stance;
        MatTwistAndRoll(-pv.hipYaw,
                        (left ? splay : -splay) - pv.hipRoll - pv.hipShift / (tLeg.mThigh + tLeg.mShin + tLeg.mAnkle),
                        swing * 0.70f, out);
        return;
    }
    if (part & kJointThigh)
    {
        // The thigh also rolls a touch inwards, which is how a leg clears the other one instead of passing through it.
        MatTwistAndRoll(0.0f, left ? -0.035f * amp + 0.050f * stance : 0.035f * amp - 0.050f * stance,
                        swing * 0.30f, out);
        return;
    }
    if (part & kJointCalf)
    {
        // Backwards: the shin swings behind the knee. The rig hangs the leg along -Y, so a knee fold is negative.
        MatRotationX(-knee, out);
        return;
    }
    if (part & kJointFoot)
    {
        // The ankle takes the leg's own angle out and puts the sole's pitch in: a planted foot lies flat.
        MatRotationX(fmaxf(-0.75f, fminf(0.60f, pv.footPitch - (swing - knee))), out);
        return;
    }
    if (part & kJointToe)
    {
        MatRotationX(pv.toe, out);
        return;
    }
    if (part & kJointUpperArm)
    {
        const float away = 0.085f * (0.55f + 0.45f * amp) + 0.03f * run;
        const float bob = 0.05f * amp * pv.stepSin;
        // Smoking (Char_B4_state::Smoking_35, the game's own frames 53+4..7): the right hand comes up to the mouth
        // and stays there for the drag, the other arm hangs as it does at rest. The unarmed idle only: with a gun
        // in his hand he is not lighting up.
        if (smoke > 0.01f && !left && weapon <= 0.0f && punch < 0.0f)
        {
            MatArm(kSmoke[0] * smoke, away * (1.0f - smoke) + kSmoke[1] * smoke, kSmoke[2] * smoke, out);
            return;
        }
        if (weapon > 0.0f && throwable < 0.5f)
        {
            // The gun's own rest pose points down the hanging arm (weapons/wpn_0..1 are modelled in the fist with the
            // muzzle below the hand), so the arm's total forward rotation is what lays the barrel level: the
            // shoulder carries a little and the elbow most of it. Swinging the whole arm out to two radians — which
            // is what this branch did — pointed the barrel up over his shoulder and read as a zombie walking with
            // both arms straight out. A two-handed weapon brings the left arm across to its fore-end; a pistol
            // keeps the left arm free, swinging with the steps and steadying a little when he aims.
            const int arm = left ? 1 : 0;
            if (twoHanded > 0.5f)
            {
                // The shoulder's own twist is what keeps the gun's sights up: it rolls the palm about the arm's
                // axis, so the barrel keeps its line and the top of the gun stays on the sky.
                // Turn 803: in the rest hold (restHold) the gun is lowered to the right thigh (kTwoHandRest) and the
                // left arm lets go of the fore-end and swings like a free arm — the two-handed gun walked at rest
                // used to hold the carry pose, both hands up at the chest, which read as aiming.
                if (left && restHold > 0.001f)
                {
                    // The shoulders have taken the chest's lean out for the gun's sake: the free arm gives it back.
                    const float freeRoll = pv.freeOut * (1.0f - 0.6f * attack);
                    const float freeLean =
                        (pv.freeSwing - 0.09f * amp - 0.31f * run) * (1.0f - 0.7f * attack) + 0.10f * attack;
                    const float hold = 1.0f - restHold;
                    MatArm(pv.freeTwist * restHold + twoHand(1, 0) * hold, freeRoll + (twoHand(1, 1) - freeRoll) * hold,
                           freeLean + (twoHand(1, 2) - freeLean) * hold, out);
                    return;
                }
                const float tube = pv.tube && !left && !eyes ? restHold : 0.0f;
                MatArm(twoHand(arm, 0) + kTubeRest[0] * tube, twoHand(arm, 1) + kTubeRest[1] * tube,
                       twoHand(arm, 2) + (left ? 0.0f : restStep + aimGive - 0.30f * restHold * run), out);
                return;
            }
            if (left && paired < 0.5f)
            {
                // The free hand swings like an unarmed one, and steadies as the other one aims.
                MatArm(pv.freeTwist * (1.0f - attack), pv.freeOut * (1.0f - 0.6f * attack),
                       (pv.freeSwing - 0.09f * amp - 0.31f * run) * (1.0f - 0.7f * attack) + 0.10f * attack, out);
                return;
            }
            {
                // A one-handed gun hangs low at his side on the walk (the elbow still folded, the muzzle down and
                // forward) and comes up to the aim as he fires. The shoulders take the chest's lean out, so the
                // barrel keeps its pitch when he runs; raised to the aim the arm is steady — the stride's bob went
                // through it and pointed the barrel 10 degrees up with every step. With a pistol in each hand
                // (paired) the left arm takes the same pose with the roll turned the other way (the left arm's axis
                // points the other way, so its roll is negated to swing out where the right's comes in).
                // Turn 790: the rest hold. Carrying the pistol with no target (rest 1) the arm hangs almost straight
                // and the gun points at the road by his thigh — the old carry held it a forearm's length in front of
                // the hip, a ready pose that never relaxed. Raised to the aim the rest terms drop out and the
                // carry/aim angles are what they were; a body with no rest (a pedestrian) keeps the old carry.
                const float carry = 0.26f + 0.05f * amp * (1.0f - attack) - 0.20f * restHold;
                // Turn 1068: below 0 is away from the body (it was 0.10..0.14, the arm inside the ribs).
                const float roll = eyes ? 0.13f : -0.06f + 0.03f * attack - (0.02f + 0.04f * paired) * restHold;
                // Turn 803: the rest hold swings with the step by the weapon's own share (restStep: a pistol at the
                // thigh follows the walk, a baton more, a launcher barely) and the aimed gun gives a little.
                MatArm((left ? -0.05f : 0.05f) * restHold, left ? -roll : roll,
                                carry + 0.20f * attack + bob * (1.0f - gunAim) + 0.05f * recoilClamped +
                                    0.018f * still * breathe * restHold + restStep + aimGive, out);
            }
            return;
        }
        if (throwable > 0.5f)
        {
            if (left)
            {
                // The lead hand points at the target during the throw; walking it swings as free as any other.
                if (punch >= 0.0f)
                {
                    MatTwistAndRoll(0.0f, -0.20f, 0.40f + 0.55f * pExt, out);
                }
                else
                {
                    MatArm(pv.freeTwist, pv.freeOut, pv.freeSwing, out);
                }
                return;
            }
            const float bob = 0.04f * amp * pv.stepSin;
            if (punch >= 0.0f && pv.fp < 0.5f)
            {
                ThrowArm(part, punch, out);
            }
            else if (punch >= 0.0f)
            {
                // An overhand throw: the arm comes up behind the shoulder and swings forward over it.
                // First person: wider of the shoulder, so the hand passes beside the crosshair.
                MatTwistAndRoll(0.0f, 0.18f + 0.22f * pv.fp, 0.25f + 1.20f * pExt + 0.45f * pWind, out);
            }
            else
            {
                // Turn 803: a bottle or a grenade carried at rest swings with the step by the weapon's own share.
                // First person: held up ahead of the shoulder, where the eye sees what is in the hand.
                const float held = pv.fp;
                MatTwistAndRoll(0.0f, -0.06f + thrownOut + (PortModels3DDraw::FpTune(1) + 0.06f) * held,
                                (0.22f + 0.10f * attack + restStep + thrownArm) * (1.0f - held) + PortModels3DDraw::FpTune(0) * held +
                                    bob * (1.0f - 0.5f * held),
                                out);
                if (pv.cock > 0.0f)
                {
                    float back[16], carried[16];
                    ThrowArm(part, 0.0f, back);
                    memcpy(carried, out, sizeof(carried));
                    MatBlend(carried, back, pv.cock, out);
                }
            }
            return;
        }
        if (punch >= 0.0f)
        {
            if (left)
            {
                // The other hand guards the face and comes across a little with the strike.
                MatTwistAndRoll(0.0f, -0.28f - 0.10f * pExt, 0.50f + 0.15f * pExt, out);
                return;
            }
            MatTwistAndRoll(0.0f, 0.10f + 0.12f * pExt, 0.20f + 1.15f * pExt, out);
            return;
        }
        // Hanging arms breathe with the chest and drift a little as the weight comes off one foot.
        MatArm(left ? pv.freeTwist : -pv.freeTwist, (left ? pv.freeOut : -pv.freeOut) + 0.020f * still * breathe,
               pv.freeSwing + 0.012f * still * breathe, out);
        return;
    }
    if (part & kJointShoulder)
    {
        if (punch >= 0.0f && !left)
        {
            MatTwistAndRoll(0.0f, 0.0f, 0.05f + 0.28f * pExt, out);
            return;
        }
        if (weapon > 0.0f && throwable < 0.5f)
        {
            // The gun and both arms ride on the chest, and the chest leans into a run (Pelvis 0.04 + Spine 0.03 +
            // Spine2 0.02*amp + 0.03 + Spine3 0.02*amp + 0.04 + Chest 0.05*amp + 0.11 = 0.09*amp + 0.25*run) and
            // into the aim (0.05 + 0.06) — the shoulders take that lean back out, plus a small sway of the gun with
            // the steps. Both shoulders lie on the same x axis (same y and z), so the rotation is rigid for the
            // whole assembly and the two hands stay on the weapon.
            // Turn 979: the carry's sway grows with the run (both shoulder joints turn together, so the two hands
            // stay on the gun) — the carried gun gave nothing with the steps and read as frozen on a running body.
            MatTwistAndRoll(0.0f, 0.0f,
                            0.09f * amp + 0.31f * run + 0.11f * attack - 0.40f * pv.port + pv.aimPitch * gunAim +
                                (0.03f * amp + 0.055f * run * amp + 0.05f * pv.port) * pv.stepSin *
                                    (1.0f - 0.6f * gunAim),
                            out);
            return;
        }
        // The shoulder goes with its arm and gives at each foot strike.
        const float roll = pv.freeSwing * 0.12f -
                           (0.020f + 0.025f * run) * amp * cosf(2.0f * (phase - 1.57079633f) - 0.9f);
        MatTwistAndRoll(0.0f, left ? roll : -roll,
                        (0.09f + 0.05f * run) * amp * armStride + 0.012f * still * breathe, out);
        return;
    }
    if (part & kJointForeArm)
    {
        if (weapon > 0.0f && throwable < 0.5f)
        {
            // The elbow: folded for the carry, opening to a level barrel as he aims (shoulder + elbow is the barrel's
            // angle), with the shot's kick folding it back. The two-handed hold takes its elbow from the solved
            // carry/aim poses; the support arm keeps its own.
            if (twoHanded > 0.5f)
            {
                const int arm = left ? 1 : 0;
                // (A launcher's tube goes up along the arm: it stays a little ahead of it.)
                float fold = twoHand(arm, 3) + (left ? 0.0f : 0.10f * recoilClamped + (pv.tube ? 0.10f * restHold : 0.0f));
                if (left && restHold > 0.001f)
                {
                    const float freeFold = pv.freeElbow + 0.10f * attack;
                    fold = freeFold + (fold - freeFold) * (1.0f - restHold);
                }
                else if (!left)
                {
                    // Turn 803: the rest hold's elbow lifts the gun to the hip as the walk turns into a run
                    // (restTuck); the wrist takes the angle back (Hand), so the carried gun keeps pointing at the road.
                    // Turn 979: with the step's bob (restBob) the hand rides the stride.
                    fold += restTuck + restBob;
                }
                MatRotationX(fold, out);
                return;
            }
            if (left && paired < 0.5f)
            {
                MatRotationX(pv.freeElbow * (1.0f - attack) + (0.30f + 0.80f * run) * attack, out);
                return;
            }
            // The pistol's aim: 0.45 rad of elbow on top of the 0.62 carry (0.66 pointed the barrel 15-20 degrees up
            // over the target once the shoulders also took the chest lean out). Both elbows fold the same way, so
            // the paired pistols take the same fold on the left arm.
            // Turn 803: at rest the elbow lifts the lowered gun with the run and with the arm's step (restTuck); the
            // wrist takes the same angle back (Hand), so the gun keeps pointing at the road. Aiming it gives with
            // aimGive.
            MatRotationX(0.62f - 0.46f * restHold + 0.45f * attack + 0.22f * recoilClamped +
                             0.10f * amp * (1.0f - attack) + 0.015f * still * breathe * restHold + restTuck + restBob,
                         out);
            return;
        }
        if (throwable > 0.5f)
        {
            if (left)
            {
                if (punch >= 0.0f)
                {
                    MatRotationX(0.70f + 0.15f * pExt, out);
                    return;
                }
                MatRotationX(pv.freeElbow, out);
                return;
            }
            if (punch >= 0.0f && pv.fp < 0.5f)
            {
                ThrowArm(part, punch, out);
                return;
            }
            if (punch >= 0.0f)
            {
                MatRotationX(0.15f + 1.45f * pWind, out);
                return;
            }
            // Turn 803: the thrown weapon's arm tucks with the run at rest (kWeaponMotion's runFold).
            MatRotationX((0.95f + 0.15f * attack + rest * (1.0f - attack) * runFold * run + thrownElbow) * (1.0f - pv.fp) +
                             PortModels3DDraw::FpTune(2) * pv.fp,
                         out);
            if (pv.cock > 0.0f)
            {
                float back[16], carried[16];
                ThrowArm(part, 0.0f, back);
                memcpy(carried, out, sizeof(carried));
                MatBlend(carried, back, pv.cock, out);
            }
            return;
        }
        if (punch >= 0.0f)
        {
            if (left)
            {
                MatRotationX(1.40f - 0.15f * pExt, out);
                return;
            }
            MatRotationX(0.15f + 1.15f * (1.0f - pExt), out);
            return;
        }
        if (smoke > 0.01f && !left && weapon <= 0.0f && punch < 0.0f)
        {
            // The elbow folds until the hand sits at the mouth, and the wrist tips the cigarette in.
            MatRotationX((0.16f + 0.20f * amp + elbow) * (1.0f - smoke) + kSmoke[3] * smoke, out);
            return;
        }
        MatRotationX(pv.freeElbow + 0.03f * still * breathe, out);
        return;
    }
    if (part & kJointFinger)
    {
        FingerPose(part, fingerOpen, left, out);
        return;
    }
    if (part & kJointHand)
    {
        if (smoke > 0.01f && !left && weapon <= 0.0f && punch < 0.0f)
        {
            MatTwistAndRoll(0.0f, kSmoke[5] * smoke,
                            0.10f * amp * pv.stepLift * (1.0f - smoke) +
                                kSmoke[4] * smoke,
                            out);
            return;
        }
        if (punch >= 0.0f)
        {
            if (left)
            {
                MatRotationX(0.10f - 0.10f * pExt, out);
            }
            else if (throwable > 0.5f && pv.fp < 0.5f)
            {
                ThrowArm(part, punch, out);
            }
            else if (throwable > 0.5f)
            {
                MatRotationX(0.25f - 0.35f * pExt + 0.35f * pWind, out);
            }
            else
            {
                MatRotationX(0.10f + 0.20f * pExt, out);
            }
            return;
        }
        if (weapon > 0.0f && throwable < 0.5f && twoHanded > 0.5f)
        {
            if (left)
            {
                const float hold = 1.0f - restHold;
                MatTwistAndRoll(0.0f, twoHand(1, 5) * hold, twoHand(1, 4) * hold + pv.freeWrist * restHold, out);
                return;
            }
            // Turn 803: the wrist takes back the rest hold's elbow tuck (right arm only), so a running body's gun
            // stays pointed at the road. Turn 979: less the run's muzzle lift (restLift) and half the step's bob
            // (restBob) — the carried gun points forward-down in a run and rides the step. Turn 985: and the step's
            // swing of the whole arm (restStep), which is what swept the lowered muzzle 27 degrees in a walk.
            const float tube = pv.tube && !eyes ? restHold : 0.0f;
            MatTwistAndRoll(kTubeRest[2] * tube, twoHand(0, 5),
                            twoHand(0, 4) + kTubeRest[3] * tube - (restTuck + 0.5f * restBob - restLift + restStep), out);
            return;
        }
        if (weapon <= 0.0f || (left && paired < 0.5f))
        {
            MatRotationX(pv.freeWrist * (1.0f - gunAim), out);
            return;
        }
        // The wrist follows the forearm with a lag, so the hand does not look welded on; holding a sight on a target
        // the wrist is what steadies the gun, so the lag goes out as the aim comes up. Turn 803: at rest the wrist
        // also takes back the elbow's tuck (restTuck); turn 979 adds the run's muzzle lift and the step's bob;
        // turn 985 the step's swing of the arm (restLine), which kept the pistol's muzzle sweeping.
        MatRotationX(0.10f * amp * pv.stepLift * (1.0f - gunAim) - restTuck -
                         0.5f * restBob + restLift - restLine +
                         // Turn 1041: the wrist cocks to keep a carried bottle upright; in first person, where the
                         // forearm points up, it tips forward instead.
                         (throwable > 0.5f ? (0.35f * (1.0f - pv.fp) + thrownWrist) * (1.0f - pv.cock) - 0.40f * pv.fp - 0.30f * pv.cock : 0.0f),
                     out);
        return;
    }
    if (part & kJointPelvis)
    {
        float yaw = pv.hipYaw;
        // The hip of the leg that carries him stands out and up; the back bends the other way over it (the spine below).
        const float loose = 1.0f - 0.75f * gunAim;
        if (punch >= 0.0f && throwable < 0.5f)
        {
            yaw -= 0.10f * pExt;
        }
        // A hip drops and rises twice per cycle, rolls towards the leg that is carrying the weight, and the whole
        // pelvis turns with the leading leg. The bob is a translation: the body sinks into the step instead of only
        // turning. A runner leans into it from the ankles up, so the pelvis carries the first part of that lean.
        // The torso points up (+Y) and the model's front is -Z: a positive X rotation tilts it towards +Z, i.e.
        // backwards. Leaning forward is the negative angle (the hanging limbs are the other way round — they point
        // down, so a positive angle swings them forward).
        MatTwistAndRoll(yaw + 0.030f * still * sway * loose, pv.hipRoll + 0.034f * still * sway * loose,
                        -0.10f * run + 0.015f * recoilClamped + pv.waveNod[kTorsoPelvis], out);
        out[13] += pv.pelvisLift;
        out[12] += pv.hipShift - 0.0058f * still * sway * loose;
        return;
    }
    if (part & kJointSpine3)
    {
        // The back bends and twists through three joints between the waist and the chest (Spine, Spine2, Spine3):
        // the chest's share of the twist, the roll and the lean is divided between them, so a running or aiming body
        // curves along the back instead of hinging at the waist.
        float yaw = -0.04f * amp * stride + pv.waveYaw[kTorsoSpine3];
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (0.06f * pWind - 0.05f * (1.0f - pWind)) : -0.05f * pExt;
        }
        yaw += 0.06f * pv.cock;
        MatTwistAndRoll(yaw, 0.04f * amp * pv.phaseCos + pv.waveRoll[kTorsoSpine3] - 0.013f * still * sway * (1.0f - 0.75f * gunAim),
                        -(0.02f * amp + 0.04f * run) + pv.waveNod[kTorsoSpine3] + 0.004f * still * breathe, out);
        return;
    }
    if (part & kJointSpine2)
    {
        float yaw = -0.04f * amp * stride + pv.waveYaw[kTorsoSpine2];
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (0.05f * pWind - 0.04f * (1.0f - pWind)) : -0.05f * pExt;
        }
        yaw += 0.05f * pv.cock;
        MatTwistAndRoll(yaw, 0.04f * amp * pv.phaseCos + pv.waveRoll[kTorsoSpine2] - 0.013f * still * sway * (1.0f - 0.75f * gunAim),
                        -(0.02f * amp + 0.03f * run) + pv.waveNod[kTorsoSpine2] + 0.02f * recoilClamped + 0.005f * still * breathe, out);
        return;
    }
    if (part & kJointSpine)
    {
        float yaw = -0.05f * amp * stride + pv.waveYaw[kTorsoSpine];
        if (punch >= 0.0f)
        {
            if (throwable > 0.5f)
            {
                yaw += 0.12f * pWind - 0.10f * (1.0f - pWind);
            }
            else
            {
                yaw -= 0.10f * pExt;
            }
        }
        yaw += 0.12f * pv.cock;
        // The waist takes the pelvis' twist back out, so the chest turns less than the hips do, and it adds to the
        // forward lean of a run (pelvis 0.04 + spine 0.03 + Spine2 0.03 + Spine3 0.04 + chest 0.11 is about 14
        // degrees over the legs, which is what running looks like from the side).
        MatTwistAndRoll(yaw, 0.07f * amp * pv.phaseCos + pv.waveRoll[kTorsoSpine] - 0.012f * still * sway * (1.0f - 0.75f * gunAim),
                        -0.03f * run + pv.waveNod[kTorsoSpine] + 0.02f * recoilClamped + 0.006f * still * breathe, out);
        return;
    }
    if (part & kJointChest)
    {
        float yaw = -0.10f * amp * stride * (1.0f - 0.6f * armed) + pv.waveYaw[kTorsoChest];
        float lean = -(0.05f * amp + 0.11f * run + 0.05f * attack) + pv.waveNod[kTorsoChest];
        if (weapon > 0.0f && throwable < 0.5f)
        {
            // Aiming squares the shoulders on the target; a long gun turns the body slightly into the stock, and
            // the kick of a shot lifts the chest back off it.
            lean -= 0.06f * attack;
            yaw += pv.pistol && pv.fp < 0.5f ? 0.0f : 0.06f * twoHanded * attack;
            lean += (0.05f + 0.06f * twoHanded) * recoilClamped;
        }
        if (punch >= 0.0f)
        {
            if (throwable > 0.5f)
            {
                // Wind the right shoulder back, then drive it forward with the throw.
                yaw += 0.32f * pWind - 0.34f * pExt;
            }
            else
            {
                yaw -= 0.34f * pExt;
            }
            lean -= 0.12f * pExt;
        }
        yaw += 0.32f * pv.cock;
        // Aiming squares the shoulders on the target: the chest takes back the yaw and the roll the hips and the
        // three spine joints have put on it at this stride (hips +0.10, spines -0.13, chest -0.10*(1-0.6) = -0.04),
        // so the gun riding on it keeps its line instead of sweeping +-5 degrees with every step — the barrel was
        // 10 degrees off the crosshair at some phases of the walk and 1 at others.
        yaw += gunAim * 0.07f * amp * stride;
        float roll = -0.12f * amp * pv.phaseCos + pv.waveRoll[kTorsoChest] - 0.014f * still * sway * (1.0f - 0.75f * gunAim) + gunAim * 0.025f * amp * pv.phaseCos;
        // The roll of the shoulders against the hips, a small lean into the step, and the shoulders leading the
        // opposite arm: the yaw is what a real walk shows from above, and it was missing here. Running bends the
        // body forward over the legs; attacking squares the shoulders up on the target.
        MatTwistAndRoll(yaw, roll, lean - 0.014f * still * breathe, out);
        return;
    }
    if (part & kJointNeck2)
    {
        float yaw = 0.025f * amp * stride + pv.waveYaw[kTorsoNeck2];
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (-0.05f * pWind + 0.05f * pExt) : 0.05f * pExt;
        }
        yaw -= 0.11f * pv.cock; // the eyes stay on where it is to go
        // Turn 800: the head's look is shared out over the two neck joints and the head itself (0.20 / 0.30 / 0.50).
        MatTwistAndRoll(yaw + 0.030f * still * look + 0.20f * lookYaw, 0.015f * amp * pv.phaseCos + pv.waveRoll[kTorsoNeck2],
                        0.015f * amp + 0.004f * still * breathe + 0.05f * run + 0.02f * attack + pv.waveNod[kTorsoNeck2], out);
        return;
    }
    if (part & kJointNeck)
    {
        float yaw = 0.04f * amp * stride + pv.waveYaw[kTorsoNeck];
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (-0.12f * pWind + 0.12f * pExt) : 0.12f * pExt;
        }
        yaw -= 0.18f * pv.cock;
        // The neck takes a part of the chest's motion back, which keeps the head steady while the body moves under it.
        MatTwistAndRoll(yaw + 0.045f * still * look + 0.30f * lookYaw, 0.03f * amp * pv.phaseCos + pv.waveRoll[kTorsoNeck],
                        0.03f * amp - 0.006f * still * breathe + 0.10f * run + 0.03f * attack + pv.waveNod[kTorsoNeck], out);
        return;
    }
    if (part & kJointHead)
    {
        float yaw = 0.05f * amp * stride + pv.waveYaw[kTorsoHead];
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (-0.10f * pWind + 0.10f * pExt) : 0.10f * pExt;
        }
        yaw -= 0.20f * pv.cock;
        // A smoker dips his head a little towards the cigarette.
        MatTwistAndRoll(yaw + 0.050f * still * look + 0.50f * lookYaw, 0.05f * amp * pv.phaseCos + pv.waveRoll[kTorsoHead] + 0.018f * still * sway,
                        0.02f * amp * (1.0f - cosf(2.0f * phase)) - 0.12f * smoke - 0.012f * still * breathe +
                            0.07f * run + 0.01f * attack + pv.waveNod[kTorsoHead],
                        out);
        return;
    }
    return;
}

// The fighting pose (a punch, a thrown weapon's throw) blended over the ordinary body by `guard`: a body raising
// its fists gets there over a few frames instead of snapping out of the walk into a guard in one, and the guard
// settles again when the punch is over. The game's own Punching_4 frames are eight stills, so `punch` is smoothed
// by the caller and the pose is only ever sampled between them.
static void JointAnim(unsigned int part, const JointPoseValues& resting, const JointPoseValues& fighting,
                      float guard, float out[16])
{
    JointPose(part, resting, out);
    if (guard <= 0.004f)
    {
        return;
    }
    float fightPose[16];
    JointPose(part, fighting, fightPose);
    MatBlend(out, fightPose, guard, out);
}

// The vault over a vehicle (the plain jump is the clip kJump). How far the body is through the game's own jump
// (Char_Anim_state::Jumping_5, frames 0..8) is the weight BuildBones mixes it in with, sin(pi*t) times the vault's own
// weight; frame3d eases both over real time, so the vault is not cut in when the collision starts.
//
// Turn 895: the body is lifted and tucked. The game's z arc puts the body 0.25 above the road at the hang (a vault
// holds frame 5 for as long as the body is over the car, `mForceTopLayer` + `ResolveZOrder`, and only the draw
// layer moves, not the position), and a car is 0.31-0.37 tall in the street models: a body standing at its origin
// went through the car. The pose raises the pelvis (0.160 of the 0.42 body) and
// tucks the knees, so the lowest point of the body is 0.19 above its origin at the vault's hang — 0.44 over the
// road, clear of a 0.37 car. The vault leans the torso forward over the bonnet (0.60 rad at the pelvis and 1.02 rad
// through the spine), the head counter-rotates to look ahead, and the left arm reaches down while the right swings
// out for balance.
//
// The signs: the torso points up (+Y) and the model's front is -Z, so a positive X rotation tilts an upright chain
// backwards and a hanging limb forwards — the spine leans forward with a negative angle, the thighs and arms swing
// forward with a positive one (the same convention as JointPose's walk).
static void VaultAnim(unsigned int part, float out[16])
{
    MatIdentity(out);
    const bool left = (part & kJointLeft) != 0;
    const float hipFwd = left ? 2.10f : 1.60f;
    const float hipRoll = left ? -0.60f : -0.32f;
    if (part & kJointHip)
    {
        // The legs fold at the hip and the knee: the hip bone takes the larger part of the swing (the walk's split).
        MatTwistAndRoll(0.0f, hipRoll * 0.7f, hipFwd * 0.66f, out);
        return;
    }
    if (part & kJointThigh)
    {
        MatTwistAndRoll(0.0f, hipRoll * 0.3f, hipFwd * 0.34f, out);
        return;
    }
    if (part & kJointCalf)
    {
        const float fold = left ? 2.00f : 1.70f;
        MatRotationX(-(0.15f + fold), out);
        return;
    }
    if (part & kJointFoot)
    {
        // Toes pointed down in the air.
        MatRotationX(-0.45f, out);
        return;
    }
    if (part & kJointToe)
    {
        MatRotationX(0.10f, out);
        return;
    }
    if (part & kJointUpperArm)
    {
        const float lean = left ? 1.35f : 0.20f;
        const float roll = left ? -0.50f : -0.90f;
        MatTwistAndRoll(0.0f, roll, lean, out);
        return;
    }
    if (part & kJointShoulder)
    {
        MatTwistAndRoll(0.0f, 0.0f, 0.10f, out);
        return;
    }
    if (part & kJointFinger)
    {
        // The hand that goes down on the car is open, the other relaxed, half open.
        FingerPose(part, left ? 0.9f : 0.5f, left, out);
        return;
    }
    if (part & kJointForeArm)
    {
        MatRotationX((left ? 0.25f : 0.85f), out);
        return;
    }
    if (part & kJointHand)
    {
        // The wrist of the hand on the car is bent back, palm down: bent the other way (0.55) the hand curled up in
        // front of the body like a claw.
        MatRotationX((left ? -0.75f : -0.10f), out);
        return;
    }
    if (part & kJointPelvis)
    {
        // The lift is what keeps the body off the car: the translation is in the model's own units (0.422 tall).
        MatTwistAndRoll(0.0f, -0.16f, -0.60f, out);
        out[13] += 0.160f;
        return;
    }
    if (part & kJointSpine2)
    {
        // The back curls through two joints, as it does in the walk, instead of bending twice at the waist.
        MatTwistAndRoll(0.0f, 0.0f, -0.08f, out);
        return;
    }
    if (part & kJointSpine3)
    {
        MatTwistAndRoll(0.0f, 0.0f, -0.08f, out);
        return;
    }
    if (part & kJointSpine)
    {
        MatTwistAndRoll(0.0f, 0.0f, -0.10f, out);
        return;
    }
    if (part & kJointChest)
    {
        MatTwistAndRoll(0.0f, 0.0f, -0.16f, out);
        return;
    }
    if (part & kJointNeck2)
    {
        MatTwistAndRoll(0.0f, 0.0f, 0.18f, out);
        return;
    }
    if (part & kJointNeck)
    {
        MatTwistAndRoll(0.0f, 0.0f, 0.20f, out);
        return;
    }
    if (part & kJointHead)
    {
        // The head comes back up so he looks where he is going, not at the road over the bonnet.
        MatTwistAndRoll(0.0f, 0.0f, 0.35f, out);
        return;
    }
    return;
}


// The action clips (ped_clips.hpp): the game's own sprite frames as poses of the rig, solved by tools/models/pedclips.py
// from where each frame has the head, the hands and the feet. A key is a row of PedClips::kFields angles; the back and
// the neck share theirs out over their joints and the leg's swing is split between the hip and the thigh.
enum ClipField
{
    kClipPelvis = 0,
    kClipYaw = 3,
    kClipSpine = 6,
    kClipNeck = 9,
    kClipArmL = 12,
    kClipArmR = 16,
    kClipLegL = 20,
    kClipLegR = 25
};

static void ClipKey(int clip, int key, bool mirror, float out[PedClips::kFields])
{
    const int count = PedClips::kRange[clip][1];
    const int row = PedClips::kRange[clip][0] + (key < 0 ? 0 : (key >= count ? count - 1 : key));
    memcpy(out, PedClips::kKeys[row], sizeof(float) * PedClips::kFields);
    if (!mirror)
    {
        return;
    }
    for (int i = 0; i < 4; i++)
    {
        std::swap(out[kClipArmL + i], out[kClipArmR + i]);
    }
    for (int i = 0; i < 5; i++)
    {
        std::swap(out[kClipLegL + i], out[kClipLegR + i]);
    }
    // The sideways move, every twist and every roll change their sign.
    static const int kSigned[] = {0, 3, 4, 6, 7, 9, 10, 12, 13, 16, 17, 20, 21, 25, 26};
    for (int i : kSigned)
    {
        out[i] = -out[i];
    }
}

// One joint of a key; false for the joints a clip leaves to the body (the fingers).
static bool ClipJoint(unsigned int part, const float* v, float out[16])
{
    const bool left = (part & kJointLeft) != 0;
    const float* pArm = v + (left ? kClipArmL : kClipArmR);
    const float* pLeg = v + (left ? kClipLegL : kClipLegR);
    static const struct
    {
        unsigned int mPart;
        int mField;
        float mShare;
    } kChain[] = {{kJointSpine3, kClipSpine, 0.25f}, {kJointSpine2, kClipSpine, 0.20f}, {kJointSpine, kClipSpine, 0.20f},
                  {kJointChest, kClipSpine, 0.35f},  {kJointNeck2, kClipNeck, 0.20f},   {kJointNeck, kClipNeck, 0.30f},
                  {kJointHead, kClipNeck, 0.50f}};
    for (const auto& link : kChain)
    {
        if (part & link.mPart)
        {
            const float* a = v + link.mField;
            MatTwistAndRoll(a[0] * link.mShare, a[1] * link.mShare, a[2] * link.mShare, out);
            return true;
        }
    }
    if (part & kJointPelvis)
    {
        MatTwistAndRoll(v[kClipYaw], v[kClipYaw + 1], v[kClipYaw + 2], out);
        for (int i = 0; i < 3; i++)
        {
            out[12 + i] = v[kClipPelvis + i];
        }
        return true;
    }
    if (part & kJointUpperArm)
    {
        MatArm(pArm[0], pArm[1], pArm[2], out);
        return true;
    }
    if (part & kJointForeArm)
    {
        MatRotationX(pArm[3], out);
        return true;
    }
    if (part & kJointHip)
    {
        MatArm(0.0f, pLeg[1] * 0.7f, pLeg[2] * 0.7f, out);
        return true;
    }
    if (part & kJointThigh)
    {
        MatArm(pLeg[0], pLeg[1] * 0.3f, pLeg[2] * 0.3f, out);
        return true;
    }
    if (part & kJointCalf)
    {
        MatRotationX(-pLeg[3], out);
        return true;
    }
    if (part & kJointFoot)
    {
        MatRotationX(pLeg[4], out);
        return true;
    }
    if ((part & kJointShoulder) || (part & kJointHand) || (part & kJointToe))
    {
        MatIdentity(out);
        return true;
    }
    return false;
}

// The two keys on either side of a clip's position, ready for every joint of the body.
struct ClipKeys
{
    float mA[PedClips::kFields];
    float mB[PedClips::kFields];
    float mT;

    void Read(int clip, float at, bool mirror)
    {
        const float clamped = at < 0.0f ? 0.0f : at;
        const int key = static_cast<int>(clamped);
        if (clip == PedClips::kPunch)
        {
            // The blows follow one another: the keys are a ring, and a smooth curve goes through them, so a fist speeds up
            // and slows down instead of changing its pace at every frame of the sprites.
            const int count = PedClips::kRange[clip][1];
            float before[PedClips::kFields], after[PedClips::kFields];
            ClipKey(clip, (key + count - 1) % count, mirror, before);
            ClipKey(clip, key % count, mirror, mA);
            ClipKey(clip, (key + 1) % count, mirror, mB);
            ClipKey(clip, (key + 2) % count, mirror, after);
            const float t = clamped - static_cast<float>(key);
            for (int i = 0; i < PedClips::kFields; i++)
            {
                const float a = before[i], b = mA[i], d = mB[i], e = after[i];
                mA[i] = b + 0.5f * t * (d - a + t * (2.0f * a - 5.0f * b + 4.0f * d - e + t * (3.0f * (b - d) + e - a)));
            }
            memcpy(mB, mA, sizeof(mB));
            mT = 0.0f;
            return;
        }
        ClipKey(clip, key, mirror, mA);
        ClipKey(clip, key + 1, mirror, mB);
        mT = clamped - static_cast<float>(key);
    }
    bool Joint(unsigned int part, float out[16]) const
    {
        float a[16], b[16];
        if (!ClipJoint(part, mA, a) || !ClipJoint(part, mB, b))
        {
            return false;
        }
        MatBlend(a, b, mT, out);
        return true;
    }
};

// The legs and the hips, which a punch thrown on the move leaves to the walk.
static bool IsLegJoint(unsigned int part)
{
    return (part & kJointPelvis) || (part & kJointHip) || (part & kJointThigh) || (part & kJointCalf) ||
           (part & kJointFoot) || (part & kJointToe);
}

// The arms, which a jump with a gun leaves to the hold: the clip's arms are thrown for balance, and with them a gun
// held in two hands hung from one and swung round the body.
static bool IsArmJoint(unsigned int part)
{
    return (part & kJointShoulder) || (part & kJointUpperArm) || (part & kJointForeArm) || (part & kJointHand);
}

// The current of Electrocuted_17: every limb of the lying body quivers on one fast clock.
static void ShockAnim(unsigned int part, float shock, float clock, float out[16])
{
    const float side = (part & kJointLeft) ? 1.0f : -1.0f;
    const float j1 = sinf(clock * 39.0f + side) * shock;
    const float j2 = sinf(clock * 33.0f + 1.1f * side) * shock;
    if ((part & kJointUpperArm) || (part & kJointForeArm) || (part & kJointHip) || (part & kJointCalf))
    {
        MatTwistAndRoll(0.0f, 0.07f * j1, 0.09f * j2, out);
        return;
    }
    if ((part & kJointSpine) || (part & kJointHead))
    {
        MatTwistAndRoll(0.03f * j1, 0.03f * j2, 0.0f, out);
        return;
    }
    MatIdentity(out);
}

static void Cross(const float a[3], const float b[3], float out[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static float Normalise(float v[3])
{
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int i = 0; i < 3 && length > 1e-6f; i++)
    {
        v[i] /= length;
    }
    return length;
}

// Turns the joint `m` (a matrix in the body's space) in place, so that the direction `from` comes to lie on `to` (both of
// length 1), and moves it to `at`.
static void SwingJoint(float m[16], const float from[3], const float to[3], const float at[3])
{
    float axis[3];
    Cross(from, to, axis);
    const float c = from[0] * to[0] + from[1] * to[1] + from[2] * to[2];
    const float k = 1.0f / fmaxf(1.0f + c, 1e-3f);
    const float swing[16] = {c + axis[0] * axis[0] * k, axis[1] * axis[0] * k + axis[2], axis[2] * axis[0] * k - axis[1], 0.0f,
                             axis[0] * axis[1] * k - axis[2], c + axis[1] * axis[1] * k, axis[2] * axis[1] * k + axis[0], 0.0f,
                             axis[0] * axis[2] * k + axis[1], axis[1] * axis[2] * k - axis[0], c + axis[2] * axis[2] * k, 0.0f,
                             0.0f, 0.0f, 0.0f, 1.0f};
    float turned[16];
    MatMultiply(swing, m, turned);
    memcpy(m, turned, sizeof(turned));
    memcpy(&m[12], at, sizeof(float) * 3);
}

// The hand put at `newHand` with all that hangs on it.
static void MoveHand(const PortModels3D::Model* pModel, int limit, int hand, const float newHand[16], float global[PortVkModels::kMaxBones][16])
{
    // The fingers hang on the hand: they keep their places in it.
    const float* h = global[hand];
    float back[16] = {h[0], h[4], h[8], 0.0f, h[1], h[5], h[9], 0.0f, h[2], h[6], h[10], 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 3; i++)
    {
        back[12 + i] = -(h[i * 4] * h[12] + h[i * 4 + 1] * h[13] + h[i * 4 + 2] * h[14]);
    }
    float move[16];
    MatMultiply(newHand, back, move);
    for (int j = 0; j < limit; j++)
    {
        for (int up = j; up >= 0 && up < limit; up = pModel->mJoints[static_cast<size_t>(up)].mParent)
        {
            if (up == hand && j != hand)
            {
                float moved[16];
                MatMultiply(move, global[j], moved);
                memcpy(global[j], moved, sizeof(moved));
                break;
            }
        }
    }
    float placed[16];
    memcpy(placed, newHand, sizeof(placed));
    memcpy(global[hand], placed, sizeof(placed));
}

static int JointOf(const PortModels3D::Model* pModel, unsigned int part, bool left, int limit);
static void RigidInverse(const float m[16], float out[16]);
static thread_local const Instance* tPosed = nullptr;
static const float* WheelPoint(const PortModels3D::Model* pModel);

// Turn 1172: two bones laid with their joint's own hinge across them, not only pointed: a bone that is swung keeps the turn it
// had about itself, and an elbow or a knee then folds sideways. `folds`: 1 the elbow's way (ahead), -1 the knee's. Of a limb
// that is nearly straight the hinge stays as it was. `share`: how much of it is done.
static void LayHinge(float upper[16], float fore[16], const float upWay[3], const float foreWay[3], float folds, float share = 1.0f)
{
    const float side = upWay[0] * foreWay[0] + upWay[1] * foreWay[1] + upWay[2] * foreWay[2];
    float across[3], hinge[3];
    Cross(upWay, foreWay, across); // the elbow's: from hanging down (-y) to ahead (-z) is about +x
    const float bent = Normalise(across);
    const float sure = SmoothStep01(0.05f, 0.35f, side < 0.0f ? 1.0f : bent) * share;
    float along = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        hinge[i] = across[i] * folds * sure + upper[i] * (1.0f - sure);
        along += hinge[i] * upWay[i];
    }
    for (int i = 0; i < 3; i++)
    {
        hinge[i] -= along * upWay[i];
    }
    if (Normalise(hinge) < 1e-3f)
    {
        return;
    }
    const auto lay = [&](float m[16], const float way[3]) {
        float x[3], y[3] = {-way[0], -way[1], -way[2]}, z[3];
        const float off = hinge[0] * way[0] + hinge[1] * way[1] + hinge[2] * way[2];
        for (int i = 0; i < 3; i++)
        {
            x[i] = hinge[i] - off * way[i];
        }
        Normalise(x);
        Cross(x, y, z);
        for (int i = 0; i < 3; i++)
        {
            m[i] = x[i];
            m[4 + i] = y[i];
            m[8 + i] = z[i];
        }
    };
    lay(upper, upWay);
    lay(fore, foreWay);
}

// The collar bone goes with the shoulder that a reach has pulled along (turn 1172): only the upper arm's own joint used to go, and
// the skin over the shoulder was stretched. `at`: where the upper arm begins now.
static void AimCollar(const PortModels3D::Model* pModel, bool left, int limit, const float at[3], float global[PortVkModels::kMaxBones][16])
{
    const int collar = JointOf(pModel, kJointShoulder, left, limit), upper = JointOf(pModel, kJointUpperArm, left, limit);
    if (collar < 0 || upper < 0)
    {
        return;
    }
    float from[3], to[3];
    for (int i = 0; i < 3; i++)
    {
        from[i] = global[upper][12 + i] - global[collar][12 + i];
        to[i] = at[i] - global[collar][12 + i];
    }
    if (Normalise(from) < 1e-4f || Normalise(to) < 1e-4f)
    {
        return;
    }
    // No further than a collar bone goes (about 30 degrees any way).
    const float straight = fmaxf(-1.0f, fminf(1.0f, from[0] * to[0] + from[1] * to[1] + from[2] * to[2])), angle = acosf(straight);
    if (angle < 0.002f)
    {
        return;
    }
    const float share = PortJoints::Ease(angle, -0.52f, 0.52f) / angle;
    for (int i = 0; i < 3; i++)
    {
        to[i] = from[i] + (to[i] - from[i]) * share;
    }
    Normalise(to);
    const float stays[3] = {global[collar][12], global[collar][13], global[collar][14]};
    SwingJoint(global[collar], from, to, stays);
}


// The driver's hands on the steering wheel (PedClipPlay::mHold): each is closed round its point of the rim, the thumb along it,
// and turns with it; the arm follows from the shoulder. The hand lies round the rim the way the forearm comes to it, and a little
// across it, so that the wrist is as straight as it can be (turn 1170): it used to point ahead whatever the arm did, and the
// wrist was bent at a right angle.
static void HoldWheel(const PortModels3D::Model* pModel, const PedClipPlay& clip, int limit,
                      float global[PortVkModels::kMaxBones][16])
{
    // Where the rim runs in the hand that is closed round it (WheelFit): the fingers were shut to a fixed fist and lay beside it.
    const float* pHeld = WheelPoint(pModel);
    constexpr float kIn = 0.40f, kInMost = 1.40f;      // how far the fingers point to the hub, not straight ahead (radians)
    constexpr float kAcross = 0.70f;                   // how far the hand lies aslant on the rim
    constexpr float kFollows = 0.50f;                  // of the forearm's way round the rim: all of it had the palms turned up
    constexpr float kPalm = 0.0085f, kPocket = 0.019f; // where the rim runs in the hand: out of the palm, down from the wrist
    for (int side = 0; side < 2; side++)
    {
        int upper = -1, fore = -1, hand = -1;
        for (int j = 0; j < limit; j++)
        {
            const unsigned int part = pModel->mJoints[static_cast<size_t>(j)].mPart;
            upper = part & (side ? kJointRightUpperArm : kJointLeftUpperArm) ? j : upper;
            fore = part & (side ? kJointRightForeArm : kJointLeftForeArm) ? j : fore;
            hand = part & (side ? kJointRightHand : kJointLeftHand) ? j : hand;
        }
        if (upper < 0 || fore < 0 || hand < 0)
        {
            continue;
        }
        const int trunk[2] = {JointOf(pModel, kJointPelvis, false, limit), JointOf(pModel, kJointChest, false, limit)};
        const int leg[2] = {JointOf(pModel, kJointThigh, side == 0, limit), JointOf(pModel, kJointCalf, side == 0, limit)};
        const float* pRim = clip.mRim[side];
        const float* pOut = clip.mRimOut[side];
        float newHand[16], in = kIn, across = 0.0f;
        const float palm = side ? kPalm : -kPalm;
        // The hand's axes: the fingers run down its -y, the thumb is at -z, the left palm looks along -x, the right along x.
        const auto lay = [&] {
            float x[3], y[3], z[3];
            for (int i = 0; i < 3; i++)
            {
                const float round = clip.mRimAxis[i] * cosf(in) + pOut[i] * sinf(in);
                y[i] = round * cosf(across) - clip.mRimUp[side][i] * sinf(across);
                z[i] = -clip.mRimUp[side][i] * cosf(across) - round * sinf(across);
            }
            Cross(y, z, x);
            MatIdentity(newHand);
            for (int i = 0; i < 3; i++)
            {
                newHand[i] = x[i];
                newHand[4 + i] = y[i];
                newHand[8 + i] = z[i];
                newHand[12 + i] = pHeld ? pRim[i] - x[i] * (side ? pHeld[0] : -pHeld[0]) - y[i] * pHeld[1] - z[i] * pHeld[2]
                                        : pRim[i] - x[i] * palm + y[i] * kPocket;
            }
        };
        lay();
        // The two bones: the shoulder stays, the elbow goes where both lengths meet.
        using PortVRArm::V3;
        float oldUpper[3], oldFore[3];
        for (int i = 0; i < 3; i++)
        {
            oldUpper[i] = global[fore][12 + i] - global[upper][12 + i];
            oldFore[i] = global[hand][12 + i] - global[fore][12 + i];
        }
        const float a = Normalise(oldUpper), b = Normalise(oldFore);
        PortVRArm::Solved arm;
        float missing = 0.0f;
        const auto solve = [&](float swivel) {
            float shoulder[3], reach[3];
            for (int i = 0; i < 3; i++)
            {
                shoulder[i] = global[upper][12 + i];
                reach[i] = newHand[12 + i] - shoulder[i];
            }
            float wanted = Normalise(reach);
            // What the arm lacks the shoulder gives, up to five centimetres.
            const float give = fminf(fmaxf(wanted - (a + b) * 0.99f, 0.0f), 0.012f);
            for (int i = 0; i < 3; i++)
            {
                shoulder[i] += reach[i] * give;
            }
            wanted -= give;
            const float d = fmaxf(fminf(wanted, (a + b) * 0.999f), fabsf(a - b) + 0.001f);
            missing = fmaxf(wanted - d, 0.0f);
            const float along = (a * a - b * b + d * d) / (2.0f * d);
            const float off = sqrtf(fmaxf(a * a - along * along, 0.0f));
            // The elbow hangs out from the body, so that the forearm comes to the rim's side from below and beside it.
            float hang[3] = {side ? -0.80f : 0.80f, -1.0f, 0.15f};
            for (int i = 0; i < 3 && clip.mHoldMix < 1.0f; i++)
            {
                // Not at the wheel yet: from where the pose has it.
                const float posed = global[fore][12 + i] - 0.5f * (global[upper][12 + i] + global[hand][12 + i]);
                hang[i] = hang[i] * clip.mHoldMix + posed / fmaxf(a, 1e-3f) * (1.0f - clip.mHoldMix);
            }
            const float dot = hang[0] * reach[0] + hang[1] * reach[1] + hang[2] * reach[2];
            float bend[3] = {hang[0] - reach[0] * dot, hang[1] - reach[1] * dot, hang[2] - reach[2] * dot};
            Normalise(bend);
            const V3 at = {shoulder[0], shoulder[1], shoulder[2]}, way = {reach[0], reach[1], reach[2]};
            const V3 out = PortVRArm::About({bend[0], bend[1], bend[2]}, way, side ? -swivel : swivel);
            const V3 wrist = at + way * d;
            newHand[12] = wrist.x;
            newHand[13] = wrist.y;
            newHand[14] = wrist.z;
            arm.mShoulder = at;
            PortVRArm::Detail::Lay(at, way, out, along, off, wrist,
                                   {{newHand[0], newHand[1], newHand[2]}, {newHand[4], newHand[5], newHand[6]}, {newHand[8], newHand[9], newHand[10]}}, &arm);
        };
        // The hand turned to the forearm moves the wrist, and that the forearm: a few rounds settle it.
        const auto settleHand = [&](float swivel, int rounds) {
            lay();
            for (int round = 0; round < rounds; round++)
            {
                solve(swivel);
                const V3 back = arm.mFore.y;
                const float ahead = back.x * clip.mRimAxis[0] + back.y * clip.mRimAxis[1] + back.z * clip.mRimAxis[2];
                const float outwards = back.x * pOut[0] + back.y * pOut[1] + back.z * pOut[2];
                const float down = -(back.x * clip.mRimUp[side][0] + back.y * clip.mRimUp[side][1] + back.z * clip.mRimUp[side][2]);
                in += (PortJoints::Ease(atan2f(outwards, ahead) * kFollows, -0.35f, kInMost) - in) * 0.7f;
                across += (PortJoints::Ease(asinf(fmaxf(-1.0f, fminf(1.0f, down))), -kAcross, kAcross) - across) * 0.7f;
                lay();
            }
        };
        // Turn 1172: the elbow goes round the line from the shoulder to the hand to where the wrist and the forearm are the
        // furthest from the ends of their ranges, out of the ribs and off the thigh.
        const auto complaint = [&](float swivel) {
            settleHand(swivel, 2); // on from the last look, which was near
            solve(swivel);
            const float x[3] = {newHand[0], newHand[1], newHand[2]}, y[3] = {newHand[4], newHand[5], newHand[6]}, z[3] = {newHand[8], newHand[9], newHand[10]};
            const float back[3] = {arm.mFore.y.x, arm.mFore.y.y, arm.mFore.y.z}, elbow[3] = {arm.mElbow.x, arm.mElbow.y, arm.mElbow.z};
            float toPalm, toThumb;
            PortJoints::WristOf(x, y, z, back, side == 0, &toPalm, &toThumb);
            const float wrist = PortJoints::WristLoad(toPalm, toThumb), turned = arm.mTwist * PortJoints::kDegrees / 80.0f;
            float cost = wrist * wrist + turned * turned * (1.0f + turned * turned) * 0.5f + 0.30f * swivel * swivel;
            const auto clear = [&](float apart, float wanted) {
                const float in_ = fmaxf(wanted - apart, 0.0f) / 0.010f;
                cost += in_ * in_;
            };
            if (trunk[0] >= 0 && trunk[1] >= 0)
            {
                clear(PortJoints::Between(elbow, &newHand[12], &global[trunk[0]][12], &global[trunk[1]][12]), PortJoints::kTrunkRadius + PortJoints::kForeRadius);
            }
            if (leg[0] >= 0 && leg[1] >= 0)
            {
                clear(PortJoints::Between(elbow, &newHand[12], &global[leg[0]][12], &global[leg[1]][12]), PortJoints::kThighRadius + PortJoints::kForeRadius);
            }
            return cost;
        };
        // Far from the camera nobody sees a wrist: the elbow hangs where it did.
        const float dx = tPosed ? tPosed->mX - PortPass3D::GetCamera().mEye.mX : 0.0f, dy = tPosed ? tPosed->mY - PortPass3D::GetCamera().mEye.mY : 0.0f;
        const bool looks = dx * dx + dy * dy < 7.0f * 7.0f;
        settleHand(0.0f, looks ? 3 : 5);
        float swivel = 0.0f, step = 0.45f, least = looks ? complaint(0.0f) : 0.0f;
        for (int look = 0; looks && look < 5; look++)
        {
            const float less = complaint(swivel - step), more = complaint(swivel + step);
            if (less < least || more < least)
            {
                swivel += less < more ? -step : step;
                least = fminf(less, more);
            }
            step *= 0.55f;
        }
        if (looks)
        {
            in = kIn;
            across = 0.0f;
            settleHand(swivel, 5);
        }
        if (clip.mHoldMix < 1.0f)
        {
            float onItsWay[16];
            MatBlend(global[hand], newHand, clip.mHoldMix, onItsWay);
            memcpy(newHand, onItsWay, sizeof(newHand));
            swivel *= clip.mHoldMix;
        }
        solve(swivel);
        static const bool sHoldDbg = getenv("REG2_3D_HOLDDBG") != nullptr;
        if (sHoldDbg)
        {
            fprintf(stderr, "[hold] %s hand: %.4f cells short of the rim; wrist bent %.0f, to the thumb %.0f, turned %.0f, swivel %.0f; in %.0f, across %.0f; shoulder %.3f %.3f %.3f elbow %.3f %.3f %.3f hand %.3f %.3f %.3f\n",
                    side ? "right" : "left", missing, arm.mBend * 57.3f, arm.mThumb * 57.3f, arm.mTwist * 57.3f, swivel * 57.3f, in * 57.3f, across * 57.3f, arm.mShoulder.x,
                    arm.mShoulder.y, arm.mShoulder.z, arm.mElbow.x, arm.mElbow.y, arm.mElbow.z, newHand[12], newHand[13], newHand[14]);
        }
        // The bones lie along the joint's own hinge, and the forearm takes its share of the hand's turn.
        const float turn = PortVRArm::Detail::ForeTurn(arm.mTwist);
        arm.mFore.x = PortVRArm::About(arm.mFore.x, arm.mFore.y, turn);
        arm.mFore.z = PortVRArm::About(arm.mFore.z, arm.mFore.y, turn);
        const float begins[3] = {arm.mShoulder.x, arm.mShoulder.y, arm.mShoulder.z};
        AimCollar(pModel, side == 0, limit, begins, global);
        MoveHand(pModel, limit, hand, newHand, global);
        const float newUpper[3] = {-arm.mUpper.y.x, -arm.mUpper.y.y, -arm.mUpper.y.z}, newFore[3] = {-arm.mFore.y.x, -arm.mFore.y.y, -arm.mFore.y.z};
        const float shoulder[3] = {arm.mShoulder.x, arm.mShoulder.y, arm.mShoulder.z}, elbow[3] = {arm.mElbow.x, arm.mElbow.y, arm.mElbow.z};
        SwingJoint(global[upper], oldUpper, newUpper, shoulder);
        SwingJoint(global[fore], oldFore, newFore, elbow);
        const auto settle = [&](int joint, const PortVRArm::Axes& axes, const float at[3]) {
            const float laid[16] = {axes.x.x, axes.x.y, axes.x.z, 0.0f, axes.y.x, axes.y.y, axes.y.z, 0.0f,
                                    axes.z.x, axes.z.y, axes.z.z, 0.0f, at[0], at[1], at[2], 1.0f};
            float mixed[16];
            MatBlend(global[joint], laid, clip.mHoldMix, mixed);
            memcpy(global[joint], mixed, sizeof(mixed));
        };
        settle(upper, arm.mUpper, shoulder);
        settle(fore, arm.mFore, elbow);
    }
}

// A hand on something (PedClipPlay::mReach): the arm goes there from its pose, the elbow on the side the pose has it. What
// is out of its reach it lets go of.
static void ReachFor(const PortModels3D::Model* pModel, const PedClipPlay& clip, int limit, float global[PortVkModels::kMaxBones][16])
{
    int upper = -1, fore = -1, hand = -1;
    for (int j = 0; j < limit; j++)
    {
        const unsigned int part = pModel->mJoints[static_cast<size_t>(j)].mPart;
        upper = part & (clip.mReachRight ? kJointRightUpperArm : kJointLeftUpperArm) ? j : upper;
        fore = part & (clip.mReachRight ? kJointRightForeArm : kJointLeftForeArm) ? j : fore;
        hand = part & (clip.mReachRight ? kJointRightHand : kJointLeftHand) ? j : hand;
    }
    if (upper < 0 || fore < 0 || hand < 0)
    {
        return;
    }
    constexpr float kFingers = 0.020f; // from the wrist to the middle of the closed hand
    float shoulder[3], oldUpper[3], oldFore[3], reach[3], bend[3];
    for (int i = 0; i < 3; i++)
    {
        shoulder[i] = global[upper][12 + i];
        oldUpper[i] = global[fore][12 + i] - shoulder[i];
        oldFore[i] = global[hand][12 + i] - global[fore][12 + i];
        reach[i] = clip.mReachAt[i] - shoulder[i];
    }
    const float a = Normalise(oldUpper), b = Normalise(oldFore);
    const float away = Normalise(reach) - kFingers;
    const float weight = clip.mReach * clip.mWeight * (1.0f - SmoothStep01(a + b, (a + b) * 1.45f, away));
    if (weight < 0.004f)
    {
        return;
    }
    const float goal = fminf(away, (a + b) * 0.98f);
    for (int i = 0; i < 3; i++)
    {
        const float held = shoulder[i] + reach[i] * goal, was = global[hand][12 + i];
        reach[i] = was + (held - was) * weight - shoulder[i];
    }
    const float d = fmaxf(fminf(Normalise(reach), (a + b) * 0.995f), fabsf(a - b) + 0.001f);
    const float along = (a * a - b * b + d * d) / (2.0f * d), off = sqrtf(fmaxf(a * a - along * along, 0.0f));
    // The elbow keeps to its side; a straight arm has none, and bends down and out.
    const float hang[3] = {clip.mReachRight ? 0.25f : -0.25f, -0.35f, 0.10f};
    float dot = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        bend[i] = oldUpper[i] - oldFore[i] + hang[i];
        dot += bend[i] * reach[i];
    }
    for (int i = 0; i < 3; i++)
    {
        bend[i] -= reach[i] * dot;
    }
    Normalise(bend);
    float elbow[3], newUpper[3], newFore[3], wrist[3], newHand[16];
    for (int i = 0; i < 3; i++)
    {
        elbow[i] = shoulder[i] + reach[i] * along + bend[i] * off;
        wrist[i] = shoulder[i] + reach[i] * d;
        newUpper[i] = elbow[i] - shoulder[i];
        newFore[i] = wrist[i] - elbow[i];
    }
    Normalise(newUpper);
    Normalise(newFore);
    memcpy(newHand, global[hand], sizeof(newHand));
    SwingJoint(newHand, oldFore, newFore, wrist);
    SwingJoint(global[upper], oldUpper, newUpper, shoulder);
    SwingJoint(global[fore], oldFore, newFore, elbow);
    // The hinge lies across the arm as far as the hand has gone from its pose; the hand turns along with its forearm.
    float laid[2][16], back[16], onFore[16];
    memcpy(laid, global[upper], sizeof(laid[0]));
    memcpy(laid[1], global[fore], sizeof(laid[1]));
    RigidInverse(global[fore], back);
    MatMultiply(back, newHand, onFore);
    LayHinge(laid[0], laid[1], newUpper, newFore, 1.0f, weight);
    memcpy(global[upper], laid[0], sizeof(laid[0]));
    memcpy(global[fore], laid[1], sizeof(laid[1]));
    MatMultiply(global[fore], onFore, newHand);
    MoveHand(pModel, limit, hand, newHand, global);
}

// PLAN-VR: the player's own hands (SetOwnBody), in the space of the body being posed; null for every other body.
struct HeldHand
{
    bool mOn;
    float mAt[3], mFingers[3], mThumb[3], mOpen[5];
    float mSupport;
    const struct Fitted* mFit;  // what the hand is closed round (FitOf), null for a free one
    float mFitShare;            // and how far
    const struct Fitted* mFore; // the left hand's place on a long gun
};
static thread_local const HeldHand* tOwnHands = nullptr;

// A direction of the level in the instance's own axes, through its turn and its car's lean; and a place.
static void WayToModel(const Instance& instance, const float way[3], float out[3])
{
    const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
    const float lx = way[0] * c - way[1] * s, ly = way[0] * s + way[1] * c, lz = way[2];
    const float ct = cosf(instance.mTilt[0]), st = sinf(instance.mTilt[0]), cr = cosf(instance.mTilt[1]), sr = sinf(instance.mTilt[1]);
    const float tx = lx * cr - lz * sr, tz = lx * sr + lz * cr;
    out[0] = tx;
    out[2] = -(ly * ct + tz * st);
    out[1] = tz * ct - ly * st;
}

static void PlaceToModel(const Instance& instance, const float at[3], float out[3])
{
    const float way[3] = {at[0] - instance.mX, at[1] - instance.mY, at[2] - instance.mZ};
    WayToModel(instance, way, out);
    for (int i = 0; i < 3; i++)
    {
        out[i] /= instance.mScale > 0.0f ? instance.mScale : 1.0f;
    }
}

// The other way: a place in the model's axes, in the level.
static void PlaceFrom(const Instance& instance, const float at[3], float out[3])
{
    static const float kAxis[3][3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const float scale = instance.mScale > 0.0f ? instance.mScale : 1.0f;
    out[0] = instance.mX;
    out[1] = instance.mY;
    out[2] = instance.mZ;
    for (int i = 0; i < 3; i++)
    {
        float row[3]; // the level's axis in the model's: a turn, so its transpose goes back
        WayToModel(instance, kAxis[i], row);
        out[i] += (row[0] * at[0] + row[1] * at[1] + row[2] * at[2]) * scale;
    }
}

// The gun in a VR player's holster (OwnBody::mStowed): from the place it is authored at, in the fist of the rest pose
// (WeaponIntoHand), to where it hangs on the body.
static void StowedMatrix(const Instance& instance, const float place[3], const float ahead[3], const float top[3], float scale,
                         float out[16])
{
    static const float kFist[3] = {-0.062f, 0.187f, 0.0f};
    float at[3], x[3], y[3], z[3];
    PlaceToModel(instance, place, at);
    WayToModel(instance, ahead, y);
    WayToModel(instance, top, z);
    for (int i = 0; i < 3; i++)
    {
        y[i] = -y[i];
        z[i] = -z[i];
    }
    Normalise(y);
    Cross(y, z, x);
    Normalise(x);
    Cross(x, y, z);
    MatIdentity(out);
    for (int i = 0; i < 3; i++)
    {
        out[i] = x[i] * scale;
        out[4 + i] = y[i] * scale;
        out[8 + i] = z[i] * scale;
        out[12 + i] = at[i] - (x[i] * kFist[0] + y[i] * kFist[1] + z[i] * kFist[2]) * scale;
    }
}

static void RigidInverse(const float m[16], float out[16]);

// ---- a VR player's hands closed round what they hold (vr/hand_fit.hpp) -----------------------------------------------
enum FitKind
{
    kFitFist, // in the fist: a gun, a magazine, a bottle
    kFitFore, // the left hand under the barrel of a long gun
    kFitRim,  // the rim of a steering wheel
    kFitPump, // the left hand under the pump of a shotgun or the tank of a flamethrower
    kFitWell, // the left hand round the magazine of a machine pistol or the launcher
    kFitOver, // the left hand over the fist that has a pistol
};

struct Fitted
{
    const PortModels3D::Model* mModel;
    int mVariant;
    FitKind mKind;
    float mScale;
    float mRigid[16]; // from the thing's own space (cells of its real size, the fist it is authored for at 0) into the hand's
    float mPoint[3];  // the place in the hand that goes where the controller is
    float mYaw;       // how far the hand is turned on what it holds: its palm lies along the side of a grip
    bool mTrigger;
    PortVRHand::Grasp mGrasp;
    std::atomic<bool> mReady{false};
    std::future<void> mJob; // while it is worked out beside the game (FitOf); waited for at the end of the program
};

static const float kWeaponFist[3] = {-0.062f, 0.187f, 0.0f}; // where the weapon files have the fist

// The weapon files are drawn for a body seen from above and across a street, half as big again as the real things. In the
// player's own hands they are as large as a hand has them: `variant` is FindWeapon's.
static float OwnScale(int variant)
{
    variant = variant >= 30 ? variant - 30 : variant; // a gun with its magazine out
    switch (variant)
    {
        case 0: case 20: return 0.88f;                       // the pistol and its magazine: 19 cm
        case 10: return 0.84f;
        case 1: case 9: case 21: return 0.70f; // the machine pistols: 28 and 36 cm
        case 2: case 23: return 0.76f;              // the launcher: 55 cm
        case 3: return 0.88f;
        case 4: return 0.90f;
        case 5: return 0.72f;                                // the grenade: 6 cm across
        case 6: return 0.88f;
        case 22: return 0.80f;
        case 7: return 0.85f;
        case 8: case 24: return 0.92f;
        default: return 1.0f;
    }
}

// The thumb let down towards the fingers, from its root: the same turn for both hands.
static void DropThumb(float angle, float turn[16])
{
    float down[16], turned[16];
    MatRotationX(-angle, down);
    MatMultiply(down, turn, turned);
    memcpy(turn, turned, sizeof(turned));
}
// Its root swung out of the palm, and the bones after it bent back again.
static void SwingThumb(float angle, int joint, bool left, float turn[16])
{
    if (angle == 0.0f)
    {
        return;
    }
    const float by = joint == 0 ? angle : -angle * PortVRHand::kThumbBack[joint - 1];
    float out[16], turned[16];
    MatRotationZ(left ? -by : by, out);
    MatMultiply(out, turn, turned);
    memcpy(turn, turned, sizeof(turned));
}

static const PortVRHand::Hand* HandOf(const PortModels3D::Model* pModel)
{
    using PortVRHand::V3;
    struct Known
    {
        const PortModels3D::Model* mModel;
        PortVRHand::Hand mHand;
        bool mGood;
    };
    static std::vector<Known> sKnown;
    for (const Known& known : sKnown)
    {
        if (known.mModel == pModel)
        {
            return known.mGood ? &known.mHand : nullptr;
        }
    }
    sKnown.push_back({pModel, PortVRHand::Hand(), false});
    Known& known = sKnown.back();
    PortVRHand::Hand& hand = known.mHand;
    static const unsigned int kFinger[5] = {kJointIndex, kJointMiddle, kJointRing, kJointLittle, kJointThumb};
    const int count = static_cast<int>(pModel->mJoints.size());
    int wrist = -1, bone[5][3];
    for (int f = 0; f < 5; f++)
    {
        for (int k = 0; k < 3; k++)
        {
            bone[f][k] = -1;
        }
    }
    for (int j = 0; j < count; j++)
    {
        const unsigned int part = pModel->mJoints[static_cast<size_t>(j)].mPart;
        if (part & kJointRightHand)
        {
            wrist = j;
        }
        for (int f = 0; f < 5 && !(part & kJointLeft); f++)
        {
            if (part & kFinger[f])
            {
                bone[f][(part & kJointFirst) ? 0 : ((part & kJointSecond) ? 1 : 2)] = j;
            }
        }
    }
    bool whole = wrist >= 0;
    for (int f = 0; f < 5; f++)
    {
        whole = whole && bone[f][0] >= 0 && bone[f][1] >= 0 && bone[f][2] >= 0;
    }
    if (!whole)
    {
        return nullptr;
    }
    const auto rest = [&](int j) {
        const float* m = pModel->mJoints[static_cast<size_t>(j)].mInverseBind;
        return V3{-m[12], -m[13], -m[14]};
    };
    const V3 origin = rest(wrist);
    V3 joint[5][3];
    for (int f = 0; f < 5; f++)
    {
        for (int k = 0; k < 3; k++)
        {
            joint[f][k] = rest(bone[f][k]) - origin;
        }
    }
    // The skin: every point belongs to the bone that moves it most.
    std::vector<V3> flesh[5][3];
    for (const PortModels3D::Mesh& mesh : pModel->mMeshes)
    {
        if (mesh.mMaterial < 0 || mesh.mJoints.size() < mesh.mPos.size() / 3 * 4 ||
            strcmp(pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName, "ped_skin") != 0)
        {
            continue;
        }
        for (size_t v = 0; v * 3 + 2 < mesh.mPos.size(); v++)
        {
            int most = 0;
            for (int w = 1; w < 4; w++)
            {
                most = mesh.mWeights[v * 4 + static_cast<size_t>(w)] > mesh.mWeights[v * 4 + static_cast<size_t>(most)] ? w : most;
            }
            const int j = mesh.mJoints[v * 4 + static_cast<size_t>(most)];
            const V3 p = V3{mesh.mPos[v * 3], mesh.mPos[v * 3 + 1], mesh.mPos[v * 3 + 2]} - origin;
            if ((j == wrist && p.y < -0.004f) || j == bone[4][0])
            {
                hand.mPalm.push_back(p);
            }
            for (int f = 0; f < 5; f++)
            {
                for (int k = 0; k < 3; k++)
                {
                    if (j == bone[f][k])
                    {
                        flesh[f][k].push_back(p);
                    }
                }
            }
        }
    }
    const auto thick = [&](int f, int k, const V3& from, const V3& to) {
        std::vector<float> away;
        const V3 way = to - from;
        for (const V3& p : flesh[f][k])
        {
            const float t = PortVRHand::Dot(p - from, way) / fmaxf(PortVRHand::Dot(way, way), 1e-12f);
            away.push_back(PortVRHand::Length(p - (from + way * fmaxf(0.0f, fminf(1.0f, t)))));
        }
        if (away.empty())
        {
            return 0.002f;
        }
        std::nth_element(away.begin(), away.begin() + static_cast<ptrdiff_t>(away.size() / 2), away.end());
        return away[away.size() / 2];
    };
    const auto tip = [&](int f) {
        const V3 way = PortVRArm::Unit(joint[f][2] - joint[f][1]);
        float end = 0.004f;
        for (const V3& p : flesh[f][2])
        {
            end = fmaxf(end, PortVRHand::Dot(p - joint[f][2], way));
        }
        return joint[f][2] + way * fmaxf(end - 0.0018f, 0.002f);
    };
    for (int f = 0; f < 4; f++)
    {
        hand.mTip[f] = tip(f);
        for (int k = 0; k < 3; k++)
        {
            hand.mJoint[f][k] = joint[f][k];
            hand.mThick[f][k] = thick(f, k, joint[f][k], k < 2 ? joint[f][k + 1] : hand.mTip[f]);
            float m[16];
            const unsigned int part = pModel->mJoints[static_cast<size_t>(bone[f][k])].mPart;
            FingerPose(part, 1.0f, false, m);
            hand.mOpen[f][k] = atan2f(m[1], m[0]);
            FingerPose(part, -1.0f, false, m);
            hand.mFist[f][k] = atan2f(m[1], m[0]);
        }
    }
    const V3 thumbTip = tip(4);
    hand.mThumbThick = thick(4, 2, joint[4][2], thumbTip);
    const auto opened = [](int step) { return 1.0f - 2.0f * static_cast<float>(step) / static_cast<float>(PortVRHand::kThumbSteps - 1); };
    const V3 end = thumbTip - joint[4][2];
    for (int step = 0; step < PortVRHand::kThumbPlaces; step++)
    {
        const int root = step / PortVRHand::kThumbSteps % PortVRHand::kThumbSteps, bend = step % PortVRHand::kThumbSteps;
        const int drop = step / (PortVRHand::kThumbSteps * PortVRHand::kThumbSteps) % PortVRHand::kThumbDrops;
        const int swing = step / (PortVRHand::kThumbSteps * PortVRHand::kThumbSteps * PortVRHand::kThumbDrops);
        V3* pOut = hand.mThumb[swing][drop][root][bend];
        float at[16], local[16];
        MatIdentity(at);
        for (int k = 0; k < 3; k++)
        {
            const V3 off = k ? joint[4][k] - joint[4][k - 1] : joint[4][0];
            float turn[16];
            FingerPose(pModel->mJoints[static_cast<size_t>(bone[4][k])].mPart, opened(k ? bend : root), false, turn);
            if (k == 0)
            {
                DropThumb(PortVRHand::kThumbDrop * static_cast<float>(drop), turn);
            }
            SwingThumb(PortVRHand::kThumbSwing * static_cast<float>(swing), k, false, turn);
            turn[12] = off.x;
            turn[13] = off.y;
            turn[14] = off.z;
            MatMultiply(at, turn, local);
            memcpy(at, local, sizeof(at));
            if (k > 0)
            {
                pOut[k - 1] = {at[12], at[13], at[14]};
            }
        }
        pOut[2] = {at[12] + at[0] * end.x + at[4] * end.y + at[8] * end.z, at[13] + at[1] * end.x + at[5] * end.y + at[9] * end.z,
                   at[14] + at[2] * end.x + at[6] * end.y + at[10] * end.z};
    }
    known.mGood = !hand.mPalm.empty();
    return known.mGood ? &hand : nullptr;
}

static int GripPart(unsigned int part)
{
    if (part & kJointFinger)
    {
        return part & kJointThumb ? PortGripCheck::kThumb
                                  : (part & kJointIndex ? PortGripCheck::kIndex
                                                        : (part & kJointMiddle ? PortGripCheck::kMiddle : (part & kJointRing ? PortGripCheck::kRing : PortGripCheck::kLittle)));
    }
    return part & kJointHand ? PortGripCheck::kPalm : (part & kJointForeArm ? PortGripCheck::kForeArm : PortGripCheck::kOther);
}

// The bare skin of one arm in a pose: `bones` as the renderer has them, from the rest pose to the posed one.
static PortGripCheck::Skin ArmSkin(const PortModels3D::Model* pModel, bool left, const float* bones, int count)
{
    PortGripCheck::Skin out;
    for (const PortModels3D::Mesh& mesh : pModel->mMeshes)
    {
        if (mesh.mMaterial < 0 || mesh.mJoints.size() < mesh.mPos.size() / 3 * 4 ||
            strcmp(pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName, "ped_skin") != 0)
        {
            continue;
        }
        std::vector<int> place(mesh.mPos.size() / 3, -1);
        for (size_t v = 0; v < place.size(); v++)
        {
            int most = 0;
            for (int w = 1; w < 4; w++)
            {
                most = mesh.mWeights[v * 4 + static_cast<size_t>(w)] > mesh.mWeights[v * 4 + static_cast<size_t>(most)] ? w : most;
            }
            const int joint = mesh.mJoints[v * 4 + static_cast<size_t>(most)];
            const unsigned int part = joint >= 0 && joint < count ? pModel->mJoints[static_cast<size_t>(joint)].mPart : 0;
            if (!(part & (kJointFinger | kJointHand | kJointForeArm | kJointUpperArm)) || ((part & kJointLeft) != 0) != left)
            {
                continue;
            }
            const float* p = &mesh.mPos[v * 3];
            float at[3] = {}, sum = 0.0f;
            for (size_t w = 0; w < 4; w++)
            {
                const int b = mesh.mJoints[v * 4 + w];
                const float weight = mesh.mWeights[v * 4 + w];
                if (weight > 0.0f && b >= 0 && b < count)
                {
                    const float* m = &bones[b * 16];
                    for (int i = 0; i < 3; i++)
                    {
                        at[i] += weight * (m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i]);
                    }
                    sum += weight;
                }
            }
            place[v] = static_cast<int>(out.mPoint.size());
            sum = fmaxf(sum, 1e-6f);
            out.mPoint.push_back({at[0] / sum, at[1] / sum, at[2] / sum});
            out.mPart.push_back(GripPart(part));
        }
        for (size_t i = 0; i + 2 < mesh.mIdx.size(); i += 3)
        {
            const int a = place[mesh.mIdx[i]], b = place[mesh.mIdx[i + 1]], c = place[mesh.mIdx[i + 2]];
            if (a >= 0 && b >= 0 && c >= 0)
            {
                out.mTriangle.insert(out.mTriangle.end(), {a, b, c});
            }
        }
    }
    return out;
}

static void FitFinger(unsigned int part, const HeldHand& held, bool left, float anim[16]);

// The trigger of a gun whose grip is of size 1, from the fist, and how large each gun's grip is (tools/models/propsmith/weapons.py).
static const PortVRHand::V3 kTrigger = {0.0f, -0.0112f, -0.0032f};
static float GripSize(int variant)
{
    return variant == 1 || variant == 9 || variant == 2 ? 1.43f : (variant == 6 ? 1.18f : (variant == 3 || variant == 10 ? 1.07f : 1.0f));
}

// How the hand lies on each gun's grip: turned from the barrel's way, where the back of the grip goes in the hand and how far it is
// pressed into the palm. Found by tools/audit/gripcheck.py --tune REG2_VR_FITTUNE, which measures the skin: look there first.
static void GripPlace(int variant, float* pYaw, float* pY, float* pZ, float* pPress)
{
    static const float kPlace[][5] = {{0, 0.153f, -0.0167f, -0.0013f, 0.0012f}, {3, 0.026f, -0.0178f, -0.0010f, 0.0016f}, {10, 0.026f, -0.0178f, -0.0010f, 0.0016f},
                                      {1, 0.100f, -0.0147f, -0.0015f, -0.0001f}, {9, 0.100f, -0.0147f, -0.0015f, -0.0001f}, {2, 0.198f, -0.0126f, -0.0005f, 0.0004f},
                                      {6, 0.069f, -0.0142f, -0.0016f, 0.0003f}, {8, 0.021f, -0.0157f, -0.0013f, 0.0010f}};
    const float* pRow = kPlace[0];
    for (const float(&row)[5] : kPlace)
    {
        pRow = static_cast<int>(row[0]) == variant ? row : pRow;
    }
    *pYaw = pRow[1], *pY = pRow[2], *pZ = pRow[3], *pPress = pRow[4];
}

// The right hand closed round its gun, in the gun's own space (as the points of WorkFit before they are turned): what the left one
// finds there when it goes over the fist. The arm goes on straight behind it.
static std::vector<PortVRHand::Triangle> FistSkin(const PortModels3D::Model* pModel, const Fitted& fit)
{
    const int count = std::min(static_cast<int>(pModel->mJoints.size()), static_cast<int>(PortVkModels::kMaxBones));
    std::vector<float> bones(static_cast<size_t>(count) * 16), global(static_cast<size_t>(count) * 16);
    int hand = -1;
    for (int j = 0; j < count; j++)
    {
        const unsigned int part = pModel->mJoints[static_cast<size_t>(j)].mPart;
        hand = (part & kJointHand) && !(part & kJointLeft) ? j : hand;
    }
    if (hand < 0)
    {
        return {};
    }
    HeldHand held = {};
    held.mFit = &fit;
    held.mFitShare = 1.0f;
    held.mOpen[0] = 0.95f; // off the trigger
    const float* wrist = pModel->mJoints[static_cast<size_t>(hand)].mInverseBind;
    for (int j = 0; j < count; j++)
    {
        float* at = &global[static_cast<size_t>(j) * 16];
        MatIdentity(at);
        const float* bind = pModel->mJoints[static_cast<size_t>(j)].mInverseBind;
        for (int i = 0; i < 3; i++)
        {
            at[12 + i] = wrist[12 + i] - bind[12 + i];
        }
    }
    // A finger's joints come after one another in the file's own order only by chance: three rounds are enough for three bones.
    static const unsigned int kOrder[3] = {kJointFirst, kJointSecond, 0};
    for (const unsigned int order : kOrder)
    {
        for (int j = 0; j < count; j++)
        {
            const PortModels3D::Joint& joint = pModel->mJoints[static_cast<size_t>(j)];
            const bool now = order ? (joint.mPart & order) != 0 : !(joint.mPart & (kJointFirst | kJointSecond));
            if (!(joint.mPart & kJointFinger) || (joint.mPart & kJointLeft) || !now || joint.mParent < 0 || joint.mParent >= count)
            {
                continue;
            }
            float anim[16], local[16];
            FingerPose(joint.mPart, -0.5f, false, anim);
            FitFinger(joint.mPart, held, false, anim);
            MatMultiply(joint.mRest, anim, local);
            MatMultiply(&global[static_cast<size_t>(joint.mParent) * 16], local, &global[static_cast<size_t>(j) * 16]);
        }
    }
    for (int j = 0; j < count; j++)
    {
        MatMultiply(&global[static_cast<size_t>(j) * 16], pModel->mJoints[static_cast<size_t>(j)].mInverseBind, &bones[static_cast<size_t>(j) * 16]);
    }
    const PortGripCheck::Skin skin = ArmSkin(pModel, false, bones.data(), count);
    float back[16];
    RigidInverse(fit.mRigid, back);
    std::vector<PortVRHand::Triangle> out = PortGripCheck::MeshOf(skin);
    for (PortVRHand::Triangle& t : out)
    {
        for (PortVRHand::V3* p : {&t.a, &t.b, &t.c})
        {
            *p = {back[0] * p->x + back[4] * p->y + back[8] * p->z + back[12], back[1] * p->x + back[5] * p->y + back[9] * p->z + back[13],
                  back[2] * p->x + back[6] * p->y + back[10] * p->z + back[14]};
        }
    }
    return out;
}

// The tests' numbers in place of a hold's own: <a>,<b>,.. of the switch `pName`, as many as there are.
static void Tuned(const char* pName, std::initializer_list<float*> values)
{
    const char* pText = getenv(pName);
    for (float* pValue : values)
    {
        if (!pText || !*pText)
        {
            return;
        }
        char* pEnd = nullptr;
        *pValue = strtof(pText, &pEnd);
        pText = *pEnd == ',' ? pEnd + 1 : nullptr;
    }
}

// How the right hand of this body closes round a thing (the left one's is the mirror image); worked out once for each.
// What FitOf keeps, worked out: nothing but `pFit` is written, so any thread may do it.
// `fist`: FistSkin, for a hand that goes over the other one (kFitOver).
static void WorkFit(Fitted* pFit, const PortVRHand::Hand& hand, const PortModels3D::Model* pThing, const std::vector<PortVRHand::Triangle>& fist)
{
    using PortVRHand::V3;
    Fitted& fit = *pFit;
    const FitKind kind = fit.mKind;
    const int variant = fit.mVariant;
    // The thing's axes in the hand: rows are the hand's x, y and z seen from the thing.
    V3 x = {1.0f, 0.0f, 0.0f}, y = {0.0f, 1.0f, 0.0f}, z = {0.0f, 0.0f, 1.0f};
    V3 middle = {0.0f, 0.0f, 0.0f};            // of what is held, in the thing's space
    V3 goes = {0.0f, -0.0205f, 0.0005f};       // and where it goes in the hand: under the first bones of the fingers
    V3 trigger;
    float press = 0.0009f; // into the flesh of the palm
    bool wrap = kind == kFitWell; // every bone of the fingers laid on it
    V3 thumbTo = {0.0f, 0.0f, 0.0f};         // kFitWell: where its thumb ends
    float thumbOut = 1.6f, thumbDown = 2.2f; // kFitOver: where its thumb belongs, in thicknesses of one
    const float s = fit.mScale;
    if (kind == kFitFore || kind == kFitPump)
    {
        // The palm looks up and a little inwards, the fingers go across under the barrel, the thumb ahead along it.
        // Before the player's own eyes (a gun of a real size) the forearm comes up from the lower corner of the picture, not in from
        // the side: the palm is under the pump and the fingers go round its far side. Tipped up further (0.85 until turn 1184) the
        // fingers stood beside it, stretched, and the elbow was folded sharply under the gun.
        const bool own = kind == kFitPump && s < 0.99f;
        float lean = own ? -0.30f : (kind == kFitPump ? -0.6f : 0.45f), ahead = own ? 0.90f : 0.7f;
        press = own ? 0.0015f : press;
        float along = variant == 2 ? -0.068f : (variant == 9 ? -0.076f : (variant == 1 ? -0.069f : (variant == 3 ? -0.040f : -0.052f)));
        float under = -0.010f;
        if (own && variant == 8)
        {
            lean = -0.276f, ahead = 1.105f, along = -0.0409f, under = -0.0014f, press = 0.0040f;
        }
        if (kind == kFitPump)
        {
            Tuned("REG2_VR_PUMPTUNE", {&lean, &ahead, &along, &under, &press});
        }
        const float c = cosf(lean), n = sinf(lean);
        x = {n, 0.0f, -c};
        y = {-c, 0.0f, -n};
        z = {0.0f, 1.0f, 0.0f};
        if (kind == kFitPump)
        {
            // An arm that comes from its own shoulder: the fingers go on across and ahead, the wrist stays straight (GunArm).
            const float ac = cosf(ahead), an = sinf(ahead);
            const auto swing = [&](const V3& v) { return V3{v.x * ac + v.y * an, v.y * ac - v.x * an, v.z}; };
            x = swing(x);
            y = swing(y);
            z = swing(z);
        }
        middle = V3{0.0f, along, under} * s;
    }
    else if (kind == kFitWell)
    {
        // Upright round the magazine under the receiver, the thumb up, the palm on its own side of it and the fingers across its front.
        const bool tube = variant == 2;
        float yaw = tube ? 0.723f : 0.665f, along = tube ? -0.0402f : -0.0359f, down = tube ? 0.0290f : 0.0226f;
        press = tube ? 0.0007f : 0.0008f;
        float lean = tube ? 0.702f : 0.643f; // the wrist lower than the fingers: the forearm comes up to the gun, its elbow down
        // The thumb goes round behind it to the far side, where the fingers come to meet it.
        float out = tube ? 0.0060f : 0.0050f, ahead = tube ? -0.0458f : -0.0406f, low = tube ? 0.0128f : 0.0114f;
        Tuned("REG2_VR_WELLTUNE", {&yaw, &along, &down, &press, &lean, &out, &ahead, &low});
        thumbTo = V3{out, ahead, low} * s;
        const float c = cosf(yaw), n = sinf(yaw);
        x = {c, n, 0.0f};
        y = {-n * cosf(lean), c * cosf(lean), sinf(lean)};
        z = PortVRHand::Cross(x, y);
        middle = V3{0.0f, along, down} * s;
    }
    else if (kind == kFitOver)
    {
        // Under the fist and round it: the palm from below and from the side, the fingers ahead and across its front (`yaw` from the
        // barrel's way, `pitch` down), the thumb up along the grip's near side (`roll`: a quarter turn and a bit from upright). Set
        // out by tools/audit/gripcheck.py --tune REG2_VR_OVERTUNE, which measures the skin.
        const bool pistol = variant == 0;
        float yaw = pistol ? 0.804f : 0.685f, pitch = pistol ? -0.382f : -0.392f, roll = pistol ? -1.792f : -1.627f;
        float along = pistol ? 0.0094f : 0.0072f, down = pistol ? 0.0125f : 0.0151f;
        press = pistol ? 0.0006f : 0.0003f;
        thumbOut = pistol ? 1.58f : 1.08f, thumbDown = pistol ? 2.83f : 3.01f;
        Tuned("REG2_VR_OVERTUNE", {&yaw, &pitch, &roll, &along, &down, &press, &thumbOut, &thumbDown});
        const V3 fingers = {sinf(yaw) * cosf(pitch), -cosf(yaw) * cosf(pitch), sinf(pitch)}; // already the mirror image: +x is the gun's right
        const V3 up = {0.0f, 0.0f, -1.0f};
        const V3 thumb = PortVRArm::About(PortVRArm::Unit(up - fingers * PortVRHand::Dot(up, fingers)), fingers, roll);
        y = fingers * -1.0f;
        z = thumb * -1.0f;
        x = PortVRHand::Cross(y, z);
        middle = V3{0.0f, along, down} * s;
        wrap = true;
    }
    else if (kind == kFitFist && variant == 7)
    {
        // The baton stands in the fist, its end ahead of the thumb.
        const float lean = 0.35f, c = cosf(lean), n = sinf(lean);
        y = {0.0f, n, -c};
        z = {0.0f, c, n};
        middle = V3{0.0f, 0.002f, 0.0027f} * s;
    }
    else if (kind == kFitFist && (variant == 4 || variant == 5))
    {
        middle = (variant == 4 ? V3{0.0055f, -0.0245f, 0.0f} : V3{0.0067f, -0.0233f, -0.002f}) * s;
    }
    else if (kind == kFitFist && variant >= 20 && variant <= 24)
    {
        // A magazine is held by its lower half, its lips free above the hand.
        middle = V3{0.0f, -0.0034f, variant == 21 ? 0.0f : (variant == 23 ? 0.004f : 0.0f)} * s;
    }
    else if (kind == kFitFist)
    {
        // A gun: the back of its grip in the fork of the thumb, the guard on the middle finger. The hand lies along the grip's side,
        // nearly the way the barrel looks, so that the forearm goes on straight behind it and the fingers get round to the far side.
        // Turned out from the barrel (-0.25 until turn 1185) the back of the hand stood off the gun and the wrist was broken over it.
        fit.mTrigger = true;
        float y0, z0;
        GripPlace(variant, &fit.mYaw, &y0, &z0, &press);
        Tuned("REG2_VR_FITTUNE", {&fit.mYaw, &y0, &z0, &press}); // the test's, to look for a better place
        goes = {0.0f, y0, z0};
        const float grip = GripSize(variant);
        const float c = cosf(fit.mYaw), n = sinf(fit.mYaw);
        x = {c, n, 0.0f};
        y = {-n, c, 0.0f};
        trigger = kTrigger * (grip * s);
        middle = V3{0.0f, 0.0f, 0.0012f} * (grip * s); // the back of the grip, under the tang
    }
    const auto turn = [&](const V3& v) { return V3{PortVRHand::Dot(x, v), PortVRHand::Dot(y, v), PortVRHand::Dot(z, v)}; };
    std::vector<PortVRHand::Triangle> mesh;
    float across = 0.0f; // half the thickness of a gun's grip, high up where the thumb lies
    if (kind == kFitRim)
    {
        mesh = PortVRHand::Bar(static_cast<float>(-variant) * 0.0001f, 0.03f); // its variant is its thickness
    }
    else
    {
        const float side = kind == kFitFore || kind == kFitPump || kind == kFitWell || kind == kFitOver ? -1.0f : 1.0f; // the gun in the right hand, seen by the left one's mirror image
        for (const PortModels3D::Mesh& part : pThing->mMeshes)
        {
            const auto point = [&](uint32_t v) {
                const float* p = &part.mPos[static_cast<size_t>(v) * 3];
                return turn({(p[0] - kWeaponFist[0]) * s * side, (p[1] - kWeaponFist[1]) * s, (p[2] - kWeaponFist[2]) * s});
            };
            for (size_t i = 0; i + 2 < part.mIdx.size(); i += 3)
            {
                const PortVRHand::Triangle t = {point(part.mIdx[i]), point(part.mIdx[i + 1]), point(part.mIdx[i + 2])};
                mesh.push_back(side < 0.0f ? PortVRHand::Triangle{t.a, t.c, t.b} : t); // a mirror image is inside out
            }
            for (size_t v = 0; (fit.mTrigger || kind == kFitOver) && v * 3 + 2 < part.mPos.size(); v++)
            {
                const float* p = &part.mPos[v * 3];
                const float ahead = p[1] - kWeaponFist[1], up = p[2] - kWeaponFist[2];
                if (ahead > -0.006f && ahead < 0.003f && up > 0.0f && up < 0.010f)
                {
                    across = fmaxf(across, (p[0] - kWeaponFist[0]) * s);
                }
            }
        }
    }
    for (const PortVRHand::Triangle& t : fist)
    {
        const auto point = [&](const V3& p) { return turn({-p.x, p.y, p.z}); };
        mesh.push_back({point(t.a), point(t.c), point(t.b)});
    }
    const V3 centre = turn(middle);
    const V3 pull = turn(trigger);
    V3 rest = kind == kFitWell ? turn(thumbTo) : turn({across + 0.8f * hand.mThumbThick, trigger.y * 0.85f, trigger.z * 0.55f});
    if (kind == kFitOver)
    {
        // Under the thumb of the fist and along it, the way the barrel looks. Left to itself it went round behind the grip, where
        // it touches nothing it may not touch and lies on the other wrist.
        const V3 pulls = kTrigger * (GripSize(variant) * s);
        rest = turn({across + thumbOut * hand.mThumbThick, pulls.y * 0.85f, pulls.z * 0.55f + thumbDown * hand.mThumbThick});
    }
    const Uint64 began = SDL_GetTicksNS();
    fit.mGrasp = PortVRHand::Close(hand, mesh, {0.0f, goes.y - centre.y, goes.z - centre.z}, fit.mTrigger ? &pull : nullptr, fit.mTrigger || kind == kFitOver || kind == kFitWell ? &rest : nullptr, press, wrap);
    const V3 shift = fit.mGrasp.mShift;
    const V3 rows[3] = {x, y, z};
    for (int r = 0; r < 3; r++)
    {
        fit.mRigid[r] = rows[r].x;
        fit.mRigid[4 + r] = rows[r].y;
        fit.mRigid[8 + r] = rows[r].z;
    }
    fit.mRigid[12] = shift.x;
    fit.mRigid[13] = shift.y;
    fit.mRigid[14] = shift.z;
    const V3 point = turn(fit.mTrigger ? V3{0.0f, -0.002f, 0.007f} * s : middle) + shift;
    fit.mPoint[0] = point.x;
    fit.mPoint[1] = point.y;
    fit.mPoint[2] = point.z;
    static const bool sDbg = getenv("REG2_VR_FITDBG") != nullptr;
    if (sDbg)
    {
        const PortVRHand::Grasp& g = fit.mGrasp;
        fprintf(stderr, "[fit] kind %d thing %d: shift %.4f %.4f %.4f, %d fingers touch, thumb %.2f %.2f down %.2f out %.2f, grip %.4f, %.1f ms, %zu triangles\n", kind, variant,
                shift.x, shift.y, shift.z, g.mTouching, g.mThumbRoot, g.mThumb, g.mThumbDrop, g.mThumbSwing, across, static_cast<double>(SDL_GetTicksNS() - began) * 1e-6, mesh.size());
        for (int f = 0; f < 4; f++)
        {
            fprintf(stderr, "[fit]   finger %d: %.2f %.2f %.2f (thick %.4f %.4f %.4f)\n", f, g.mAngle[f][0], g.mAngle[f][1], g.mAngle[f][2],
                    hand.mThick[f][0], hand.mThick[f][1], hand.mThick[f][2]);
        }
        fprintf(stderr, "[fit]   trigger: %.2f %.2f %.2f\n", g.mTrigger[0], g.mTrigger[1], g.mTrigger[2]);
    }
    fit.mReady.store(true, std::memory_order_release);
}

// `scale`: how large the thing is, 0 as it is in the player's own hands (OwnScale). A gun takes tens of milliseconds the first
// time. With `pPending` it is worked out on another thread: null and *pPending set until it is there.
static std::vector<std::unique_ptr<Fitted>> sFits;
static const Fitted* FitOf(const PortModels3D::Model* pModel, FitKind kind, int variant, float scale = 0.0f, bool* pPending = nullptr)
{
    scale = scale > 0.0f ? scale : OwnScale(variant);
    using PortVRHand::V3;
    for (const std::unique_ptr<Fitted>& fit : sFits)
    {
        if (fit->mModel == pModel && fit->mKind == kind && fit->mVariant == variant && fit->mScale == scale)
        {
            if (!fit->mReady.load(std::memory_order_acquire))
            {
                if (pPending)
                {
                    *pPending = true;
                    return nullptr;
                }
                fit->mJob.wait();
            }
            return fit->mGrasp.mOn ? fit.get() : nullptr;
        }
    }
    std::vector<PortVRHand::Triangle> fist;
    if (kind == kFitOver)
    {
        const Fitted* pRight = FitOf(pModel, kFitFist, variant, scale, pPending);
        if (!pRight)
        {
            return nullptr;
        }
        fist = FistSkin(pModel, *pRight);
    }
    sFits.push_back(std::make_unique<Fitted>());
    Fitted& fit = *sFits.back();
    fit.mModel = pModel;
    fit.mKind = kind;
    fit.mVariant = variant;
    fit.mScale = scale;
    fit.mYaw = 0.0f;
    fit.mTrigger = false;
    MatIdentity(fit.mRigid);
    const PortVRHand::Hand* pHand = HandOf(pModel);
    const int thing = kind == kFitRim ? -1 : PortModels3D::FindWeapon(variant);
    const PortModels3D::Model* pThing = thing >= 0 ? PortModels3D::Get(thing) : nullptr;
    if (!pHand || (kind != kFitRim && !pThing))
    {
        fit.mReady = true;
        return nullptr;
    }
    if (pPending)
    {
        *pPending = true;
        fit.mJob = std::async(std::launch::async, [&fit, hand = *pHand, pThing, fist = std::move(fist)] { WorkFit(&fit, hand, pThing, fist); });
        return nullptr;
    }
    WorkFit(&fit, *pHand, pThing, fist);
    return fit.mGrasp.mOn ? &fit : nullptr;
}

// A driver's hand round the rim of his wheel (carsmith's, 0.0028 cells from its middle to its skin, for a body of kRiderScale).
static const Fitted* WheelFit(const PortModels3D::Model* pModel)
{
    return FitOf(pModel, kFitRim, -29);
}

static const float* WheelPoint(const PortModels3D::Model* pModel)
{
    const Fitted* pFit = WheelFit(pModel);
    return pFit ? pFit->mPoint : nullptr;
}

// Where the left hand holds a gun that takes two: round the magazine of a machine pistol and the launcher, under the rest.
static FitKind SupportFit(int weaponType)
{
    return weaponType == 1 || weaponType == 2 || weaponType == 9 ? kFitWell : kFitPump;
}

// A finger of a hand that is closed round something, over the free hand's pose in `anim`.
static void FitFinger(unsigned int part, const HeldHand& held, bool left, float anim[16])
{
    const Fitted* pFit = held.mFit ? held.mFit : held.mFore;
    const float share = held.mFit ? held.mFitShare : held.mSupport;
    if (!pFit || share <= 0.0f)
    {
        return;
    }
    const PortVRHand::Grasp& grasp = pFit->mGrasp;
    float pose[16], mixed[16];
    if (part & kJointThumb)
    {
        FingerPose(part, (part & kJointFirst) ? grasp.mThumbRoot : grasp.mThumb, left, pose);
        if (part & kJointFirst)
        {
            DropThumb(grasp.mThumbDrop, pose);
        }
        SwingThumb(grasp.mThumbSwing, (part & kJointFirst) ? 0 : ((part & kJointSecond) ? 1 : 2), left, pose);
    }
    else
    {
        const int finger = (part & kJointIndex) ? 0 : ((part & kJointMiddle) ? 1 : ((part & kJointRing) ? 2 : 3));
        const int joint = (part & kJointFirst) ? 0 : ((part & kJointSecond) ? 1 : 2);
        float angle = grasp.mAngle[finger][joint];
        if (finger == 0 && pFit->mTrigger)
        {
            // Off the trigger it lies along the gun; on it, it bends to it and gives with the pull (FingersFor).
            const float on = fmaxf(0.0f, fminf(1.0f, (0.95f - held.mOpen[0]) / 0.80f));
            const float pull = fmaxf(0.0f, fminf(1.0f, (0.15f - held.mOpen[0]) / 0.65f));
            angle += (grasp.mTrigger[joint] + (joint == 1 ? 0.16f : (joint == 2 ? 0.10f : 0.0f)) * pull - angle) * on;
        }
        if (joint > 0)
        {
            angle = PortJoints::Ease(angle, -1.0f, PortJoints::RangeOf(joint == 1 ? PortJoints::kFinger : PortJoints::kFingerTip).mHigh / PortJoints::kDegrees);
        }
        MatRotationZ(left ? -angle : angle, pose);
    }
    MatBlend(anim, pose, share, mixed);
    memcpy(anim, mixed, sizeof(mixed));
}

// What a hand is closed round, from the file's space to the body's: `hand` is the wrist joint's own place.
static void FitAttach(const Fitted& fit, const float hand[16], bool left, float out[16])
{
    float file[16], placed[16];
    MatIdentity(file);
    for (int i = 0; i < 3; i++)
    {
        file[i * 5] = fit.mScale;
        file[12 + i] = -kWeaponFist[i] * fit.mScale;
    }
    MatMultiply(fit.mRigid, file, placed);
    if (left)
    {
        for (int c = 0; c < 4; c++)
        {
            placed[c * 4] = -placed[c * 4]; // the mirror image of the right hand's
        }
    }
    MatMultiply(hand, placed, out);
}

static void OwnHandsOf(const Instance& instance, const PortModels3D::Model* pModel, HeldHand out[2])
{
    for (int side = 0; side < 2; side++)
    {
        const OwnHand& hand = sOwnBody.mHand[side];
        out[side].mOn = hand.mOn;
        PlaceToModel(instance, hand.mAt, out[side].mAt);
        WayToModel(instance, hand.mFingers, out[side].mFingers);
        WayToModel(instance, hand.mThumb, out[side].mThumb);
        memcpy(out[side].mOpen, hand.mOpen, sizeof(hand.mOpen));
        out[side].mSupport = side == 0 && sOwnBody.mHand[1].mOn ? hand.mSupport : 0.0f;
        out[side].mFit = out[side].mFore = nullptr;
        out[side].mFitShare = 0.0f;
        const bool gun = hand.mGun && instance.mWeaponModel >= 0 && instance.mWeaponModel <= 10;
        const int thing = gun ? instance.mWeaponModel : hand.mHolds;
        if (hand.mOn && thing >= 0 && thing != 26) // the cigarette lies between two fingers, nothing closes round it
        {
            out[side].mFit = FitOf(pModel, kFitFist, thing);
            out[side].mFitShare = 1.0f;
        }
        else if (hand.mOn && hand.mRim > 0.0f)
        {
            out[side].mFit = FitOf(pModel, kFitRim, -static_cast<int>(lroundf(hand.mRimThick * 10000.0f)));
            out[side].mFitShare = hand.mRim;
        }
        else if (out[side].mSupport > 0.0f && instance.mWeaponModel > 0 && instance.mWeaponModel != 10)
        {
            out[side].mFore = FitOf(pModel, SupportFit(instance.mWeaponModel), instance.mWeaponModel);
        }
        const float recoil = hand.mKicks ? hand.mKick : (side == 1 ? instance.mRecoil : 0.0f);
        if (recoil != 0.0f && instance.mWeapon > 0.5f)
        {
            // The shot kicks the gun up and back in the fist.
            const float kick = 0.17f * recoil, c = cosf(kick), s = sinf(kick);
            for (int i = 0; i < 3; i++)
            {
                const float along = out[side].mFingers[i], up = out[side].mThumb[i];
                out[side].mFingers[i] = along * c + up * s;
                out[side].mThumb[i] = up * c - along * s;
                out[side].mAt[i] -= along * 0.009f * recoil;
            }
        }
    }
}

// One arm of a VR player after its hand (vr_arm.hpp): the hand goes to `newHand` with its fingers, the elbow where an arm
// has it, the bones along their own hinge.
static void PoseOwnArm(const PortModels3D::Model* pModel, int side, int limit, const float newHand[16], const float along[3],
                       float global[PortVkModels::kMaxBones][16], const float* pLoose = nullptr, float hangs = 0.0f)
{
    using PortVRArm::V3;
    int upper = -1, fore = -1, hand = -1;
    for (int j = 0; j < limit; j++)
    {
        const unsigned int part = pModel->mJoints[static_cast<size_t>(j)].mPart;
        upper = part & (side ? kJointRightUpperArm : kJointLeftUpperArm) ? j : upper;
        fore = part & (side ? kJointRightForeArm : kJointLeftForeArm) ? j : fore;
        hand = part & (side ? kJointRightHand : kJointLeftHand) ? j : hand;
    }
    if (upper < 0 || fore < 0 || hand < 0)
    {
        return;
    }
    const auto bone = [&](int from, int to) {
        const float* pFrom = pModel->mJoints[static_cast<size_t>(from)].mInverseBind;
        const float* pTo = pModel->mJoints[static_cast<size_t>(to)].mInverseBind;
        return PortVRArm::Length({pFrom[12] - pTo[12], pFrom[13] - pTo[13], pFrom[14] - pTo[14]});
    };
    PortVRArm::Arm arm;
    arm.mShoulder = {global[upper][12], global[upper][13], global[upper][14]};
    arm.mWrist = {newHand[12], newHand[13], newHand[14]};
    arm.mUpper = bone(upper, fore);
    arm.mFore = bone(fore, hand);
    arm.mHand = {{newHand[0], newHand[1], newHand[2]}, {newHand[4], newHand[5], newHand[6]}, {newHand[8], newHand[9], newHand[10]}};
    arm.mAlong = {along[0], along[1], along[2]};
    arm.mRight = side == 1;
    // Turn 1189: the elbow of an arm that hangs looks back, not to the side.
    arm.mOut += (0.12f - arm.mOut) * hangs;
    arm.mBehind += (0.90f - arm.mBehind) * hangs;
    if (!tOwnHands)
    {
        // Seen from outside, sleeve and all: a shoulder that stays in its socket.
        arm.mGive = 0.005f;
        arm.mElastic = 0.04f;
        const int pelvis = JointOf(pModel, kJointPelvis, false, limit), chest = JointOf(pModel, kJointChest, false, limit);
        if (pelvis >= 0 && chest >= 0 && !pLoose)
        {
            // Out of the ribs (turn 1172).
            arm.mTrunk[0] = {global[pelvis][12], global[pelvis][13], global[pelvis][14]};
            arm.mTrunk[1] = {global[chest][12], global[chest][13], global[chest][14]};
            arm.mTrunkAway = PortJoints::kTrunkRadius + PortJoints::kForeRadius;
        }
    }
    if (pLoose)
    {
        arm.mShoulder.y -= 0.045f; // lower and further back than the body's: the upper arm stays under the picture
        arm.mShoulder.z += 0.020f;
    }
    PortVRArm::Solved solved = pLoose ? PortVRArm::SolveLoose(arm, {pLoose[0], pLoose[1], pLoose[2]}, pLoose[3]) : PortVRArm::Solve(arm);
    if (pLoose)
    {
        const float turn = PortVRArm::Detail::ForeTurn(solved.mTwist);
        solved.mFore.x = PortVRArm::About(solved.mFore.x, solved.mFore.y, turn);
        solved.mFore.z = PortVRArm::About(solved.mFore.z, solved.mFore.y, turn);
    }
    // The fingers hang on the hand: they keep their places in it.
    const float* h = global[hand];
    float back[16] = {h[0], h[4], h[8], 0.0f, h[1], h[5], h[9], 0.0f, h[2], h[6], h[10], 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 3; i++)
    {
        back[12 + i] = -(h[i * 4] * h[12] + h[i * 4 + 1] * h[13] + h[i * 4 + 2] * h[14]);
    }
    float move[16];
    MatMultiply(newHand, back, move);
    for (int j = 0; j < limit; j++)
    {
        for (int up = j; up >= 0 && up < limit; up = pModel->mJoints[static_cast<size_t>(up)].mParent)
        {
            if (up == hand && j != hand)
            {
                float moved[16];
                MatMultiply(move, global[j], moved);
                memcpy(global[j], moved, sizeof(moved));
                break;
            }
        }
    }
    const auto lay = [&](int joint, const PortVRArm::Axes& axes, const V3& at) {
        const V3 rows[4] = {axes.x, axes.y, axes.z, at};
        for (int r = 0; r < 4; r++)
        {
            global[joint][r * 4] = rows[r].x;
            global[joint][r * 4 + 1] = rows[r].y;
            global[joint][r * 4 + 2] = rows[r].z;
            global[joint][r * 4 + 3] = r == 3 ? 1.0f : 0.0f;
        }
    };
    if (!pLoose)
    {
        const float begins[3] = {solved.mShoulder.x, solved.mShoulder.y, solved.mShoulder.z};
        AimCollar(pModel, side == 0, limit, begins, global);
    }
    lay(upper, solved.mUpper, solved.mShoulder);
    lay(fore, solved.mFore, solved.mElbow);
    memcpy(global[hand], newHand, sizeof(float) * 16);
    static const bool sHandDbg = getenv("REG2_VR_HANDDBG") != nullptr;
    if (sHandDbg)
    {
        fprintf(stderr, "[vrhand] %s: twist %.0f bend %.0f stretch %.2f, shoulder %.3f %.3f %.3f elbow %.3f %.3f %.3f wrist %.3f %.3f %.3f\n",
                side ? "right" : "left", solved.mTwist * 57.3f, solved.mBend * 57.3f, solved.mStretch, solved.mShoulder.x,
                solved.mShoulder.y, solved.mShoulder.z, solved.mElbow.x, solved.mElbow.y, solved.mElbow.z, newHand[12], newHand[13],
                newHand[14]);
    }
}

// The arms after the hands of a VR player: like HoldWheel, but the hand is always where the player's own is. An arm too
// short for it gives at the shoulder and then stretches.
static void PlaceHands(const PortModels3D::Model* pModel, const HeldHand hands[2], int limit,
                       float global[PortVkModels::kMaxBones][16])
{
    constexpr float kPalm = 0.0085f, kPocket = 0.019f; // as HoldWheel's: where the thing held runs in the hand
    for (int side = 0; side < 2; side++)
    {
        const HeldHand& held = hands[side];
        float x[3], y[3], z[3], newHand[16];
        for (int i = 0; i < 3; i++)
        {
            y[i] = -held.mFingers[i];
            z[i] = -held.mThumb[i];
        }
        Normalise(y);
        Cross(y, z, x);
        if (!held.mOn || Normalise(x) < 1e-4f)
        {
            continue;
        }
        Cross(x, y, z);
        MatIdentity(newHand);
        const float straight[3] = {y[0], y[1], y[2]}; // the forearm goes on from the barrel, not from the hand turned round the grip
        // The place in the hand that goes where the controller is: the middle of what it is closed round.
        float point[3] = {kPalm, -kPocket, 0.0f};
        const float mirror = side ? 1.0f : -1.0f;
        if (held.mFit)
        {
            for (int i = 0; i < 3; i++)
            {
                point[i] += (held.mFit->mPoint[i] - point[i]) * held.mFitShare;
            }
            const float c = cosf(held.mFit->mYaw), s = sinf(held.mFit->mYaw) * mirror;
            for (int i = 0; i < 3; i++)
            {
                const float across = x[i], down = y[i];
                x[i] = across * c + down * s;
                y[i] = down * c - across * s;
            }
        }
        for (int i = 0; i < 3; i++)
        {
            newHand[i] = x[i];
            newHand[4 + i] = y[i];
            newHand[8 + i] = z[i];
            newHand[12 + i] = held.mAt[i] - x[i] * point[0] * mirror - y[i] * point[1] - z[i] * point[2];
        }
        PoseOwnArm(pModel, side, limit, newHand, straight, global);
    }
}

// The weapons are authored for a hand whose joint is here in the rest pose (|x|, y, z); a body's own stands closer in and, by its
// height, a little higher or lower. What is between the two is taken out here, so a weapon file fits any body.
static const float kWeaponHand[3] = {0.062f, 0.1995f, 0.0f};
static void WeaponIntoHand(const PortModels3D::Model* pModel, int hand, float m[16])
{
    const float* pBind = pModel->mJoints[static_cast<size_t>(hand)].mInverseBind;
    const float by[3] = {-pBind[12] - copysignf(kWeaponHand[0], -pBind[12]), -pBind[13] - kWeaponHand[1], -pBind[14] - kWeaponHand[2]};
    for (int i = 0; i < 3; i++)
    {
        m[12 + i] += m[i] * by[0] + m[4 + i] * by[1] + m[8 + i] * by[2];
    }
}

// ---- the bodies' physics laid over the pose (ped_physics.hpp) --------------------------------------------------------
// The body being posed (MakePose), for the parts that need more than the pose's numbers; null for a pose of its own.
// tPosed, declared before HoldWheel.

static void RigidInverse(const float m[16], float out[16])
{
    for (int r = 0; r < 3; r++)
    {
        for (int c = 0; c < 3; c++)
        {
            out[c * 4 + r] = m[r * 4 + c];
        }
        out[r * 4 + 3] = 0.0f;
    }
    for (int r = 0; r < 3; r++)
    {
        out[12 + r] = -(out[r] * m[12] + out[4 + r] * m[13] + out[8 + r] * m[14]);
    }
    out[15] = 1.0f;
}

static int JointOf(const PortModels3D::Model* pModel, unsigned int part, bool left, int limit)
{
    for (int j = 0; j < limit; j++)
    {
        const unsigned int have = pModel->mJoints[static_cast<size_t>(j)].mPart;
        if ((have & part) && !(have & kJointFinger) && ((have & kJointLeft) != 0) == left)
        {
            return j;
        }
    }
    return -1;
}

// Puts a joint somewhere else with everything that hangs on it.
static void CarryJoint(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], int joint,
                       const float to[16])
{
    float back[16], move[16], moved[16];
    RigidInverse(global[joint], back);
    MatMultiply(to, back, move);
    bool carried[PortVkModels::kMaxBones] = {};
    for (int j = 0; j < limit; j++)
    {
        // (turn 1215: a parent stands before its joints, so its own answer does; the whole chain was walked up for every joint)
        int up = j == joint ? -1 : pModel->mJoints[static_cast<size_t>(j)].mParent;
        while (up > j && up < limit && up != joint)
        {
            up = pModel->mJoints[static_cast<size_t>(up)].mParent;
        }
        carried[j] = j == joint || (up >= 0 && up < limit && (up == joint || carried[up]));
        if (carried[j])
        {
            MatMultiply(move, global[j], moved);
            memcpy(global[j], moved, sizeof(moved));
        }
    }
}

// Turn 1172: a joint's swing eased into its range (PortJoints::Ease), with all that hangs on it: the clips, the blends between
// them and a hold laid over a pose each keep to it, their sum does not. `share`: how much of what is too much is taken off.
static void EaseSwing(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], int parent, int joint,
                      const float low[2], const float high[2], float share)
{
    if (parent < 0 || joint < 0 || share <= 0.0f)
    {
        return;
    }
    // The twist first and the swing in the joint's own axes, as TurnOf takes them apart.
    const PortJoints::Turn is = PortJoints::TurnOf(global[parent], global[joint], false);
    const float x = is.mX + (PortJoints::Ease(is.mX, low[0], high[0]) - is.mX) * share;
    const float z = is.mZ + (PortJoints::Ease(is.mZ, low[1], high[1]) - is.mZ) * share;
    if (fabsf(x - is.mX) + fabsf(z - is.mZ) < 0.05f)
    {
        return;
    }
    float swing[16], twist[16], turned[16], to[16];
    const float angle = sqrtf(x * x + z * z), c = cosf(angle / PortJoints::kDegrees), n = sinf(angle / PortJoints::kDegrees);
    const float ax = angle > 1e-4f ? x / angle : 1.0f, az = angle > 1e-4f ? z / angle : 0.0f, k = 1.0f - c;
    MatIdentity(swing);
    swing[0] = c + ax * ax * k, swing[1] = az * n, swing[2] = ax * az * k;
    swing[4] = -az * n, swing[5] = c, swing[6] = ax * n;
    swing[8] = ax * az * k, swing[9] = -ax * n, swing[10] = c + az * az * k;
    const float t = is.mY / PortJoints::kDegrees;
    MatIdentity(twist);
    twist[0] = twist[10] = cosf(t);
    twist[2] = -sinf(t);
    twist[8] = sinf(t);
    MatMultiply(global[parent], twist, turned);
    MatMultiply(turned, swing, to);
    memcpy(&to[12], &global[joint][12], sizeof(float) * 3);
    CarryJoint(pModel, limit, global, joint, to);
}

static void EaseWrist(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], bool left, float share)
{
    const PortJoints::Range &palm = PortJoints::RangeOf(PortJoints::kWristPalm), &thumb = PortJoints::RangeOf(PortJoints::kWristThumb);
    // To the thumb is about +x, to the palm about -z of the left hand and +z of the right one.
    const float low[2] = {thumb.mLow, left ? -palm.mHigh : palm.mLow}, high[2] = {thumb.mHigh, left ? -palm.mLow : palm.mHigh};
    EaseSwing(pModel, limit, global, JointOf(pModel, kJointForeArm, left, limit), JointOf(pModel, kJointHand, left, limit), low, high, share);
}

static void EaseAnkle(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], bool left)
{
    // On a ramp it goes further up than the range says, under the weight of the body: 30 degrees.
    const float in = 30.0f, out = 18.0f;
    const float low[2] = {-45.0f, left ? -in : -out}, high[2] = {30.0f, left ? out : in};
    EaseSwing(pModel, limit, global, JointOf(pModel, kJointCalf, left, limit), JointOf(pModel, kJointFoot, left, limit), low, high, 1.0f);
}

// Blends of poses leave an elbow that is bent across its hinge: past a few degrees the two bones are laid along it again. The hand
// stays where it is and as it is.
static void AlignElbow(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], bool left)
{
    const int upper = JointOf(pModel, kJointUpperArm, left, limit), fore = JointOf(pModel, kJointForeArm, left, limit);
    const int hand = JointOf(pModel, kJointHand, left, limit);
    if (upper < 0 || fore < 0 || hand < 0)
    {
        return;
    }
    const PortJoints::Turn is = PortJoints::TurnOf(global[upper], global[fore], true);
    const float wrong = fmaxf(fabsf(is.mZ), fmaxf(-is.mX, 0.0f)), share = SmoothStep01(4.0f, 14.0f, wrong);
    if (share <= 0.0f)
    {
        return;
    }
    float upWay[3], foreWay[3], laid[2][16], mixed[16];
    for (int i = 0; i < 3; i++)
    {
        upWay[i] = global[fore][12 + i] - global[upper][12 + i];
        foreWay[i] = global[hand][12 + i] - global[fore][12 + i];
    }
    if (Normalise(upWay) < 1e-5f || Normalise(foreWay) < 1e-5f)
    {
        return;
    }
    memcpy(laid[0], global[upper], sizeof(laid[0]));
    memcpy(laid[1], global[fore], sizeof(laid[1]));
    LayHinge(laid[0], laid[1], upWay, foreWay, 1.0f);
    // The forearm keeps its share of the hand's turn.
    const PortJoints::Turn turned = PortJoints::TurnOf(laid[1], global[hand], false);
    const float turn = fmaxf(-86.0f, fminf(86.0f, turned.mY)) / PortJoints::kDegrees * PortVRArm::kShare;
    const PortVRArm::V3 about = {laid[1][4], laid[1][5], laid[1][6]};
    for (int r = 0; r < 3; r += 2)
    {
        const PortVRArm::V3 v = PortVRArm::About({laid[1][r * 4], laid[1][r * 4 + 1], laid[1][r * 4 + 2]}, about, turn);
        laid[1][r * 4] = v.x, laid[1][r * 4 + 1] = v.y, laid[1][r * 4 + 2] = v.z;
    }
    MatBlend(global[upper], laid[0], share, mixed);
    memcpy(global[upper], mixed, sizeof(mixed));
    MatBlend(global[fore], laid[1], share, mixed);
    memcpy(global[fore], mixed, sizeof(mixed));
}

// An arm that goes up takes its shoulder along (turn 1172): from 50 degrees on the collar bone rises, and the whole arm with it,
// keeping the way it points.
static void LiftCollar(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], bool left)
{
    const int chest = JointOf(pModel, kJointChest, false, limit), collar = JointOf(pModel, kJointShoulder, left, limit);
    const int upper = JointOf(pModel, kJointUpperArm, left, limit);
    if (chest < 0 || collar < 0 || upper < 0)
    {
        return;
    }
    const PortJoints::Turn is = PortJoints::TurnOf(global[chest], global[upper], true);
    const float raised = sqrtf(is.mX * is.mX + is.mZ * is.mZ) - 50.0f;
    if (raised <= 0.0f)
    {
        return;
    }
    const float up = PortJoints::Ease(raised * 0.28f, -30.0f, 30.0f) / PortJoints::kDegrees;
    float turned[16], arm[16];
    // About the chest's own axis ahead: up for either side.
    const float* m = global[collar];
    const float* ahead = &global[chest][8];
    const PortVRArm::V3 axis = {ahead[0], ahead[1], ahead[2]};
    memcpy(turned, m, sizeof(turned));
    for (int r = 0; r < 3; r++)
    {
        const PortVRArm::V3 to = PortVRArm::About({m[r * 4], m[r * 4 + 1], m[r * 4 + 2]}, axis, left ? up : -up);
        turned[r * 4] = to.x, turned[r * 4 + 1] = to.y, turned[r * 4 + 2] = to.z;
    }
    memcpy(arm, global[upper], sizeof(arm));
    const PortVRArm::V3 at = PortVRArm::About({arm[12] - m[12], arm[13] - m[13], arm[14] - m[14]}, axis, left ? up : -up);
    arm[12] = m[12] + at.x, arm[13] = m[13] + at.y, arm[14] = m[14] + at.z;
    CarryJoint(pModel, limit, global, upper, arm);
    memcpy(global[collar], turned, sizeof(turned));
}

// Turn 1175: how far under the joint of the rig the middle of the shoulder lies, in cells. The rig's joint is at the very top of the
// arm: an arm that came up about it stood out over the shoulder by its own thickness and left the armpit behind.
static float ShoulderDeep()
{
    static const float sDeep = getenv("REG2_3D_SHOULDERDEEP") ? static_cast<float>(atof(getenv("REG2_3D_SHOULDERDEEP"))) : 0.007f;
    return sDeep;
}

// A raised arm turned about the middle of its shoulder. An arm that swings by the side stays where it is.
static void SeatShoulder(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], bool left)
{
    const int chest = JointOf(pModel, kJointChest, false, limit), upper = JointOf(pModel, kJointUpperArm, left, limit);
    if (chest < 0 || upper < 0)
    {
        return;
    }
    const PortJoints::Turn is = PortJoints::TurnOf(global[chest], global[upper], true);
    const float deep = ShoulderDeep() * SmoothStep01(30.0f, 75.0f, sqrtf(is.mX * is.mX + is.mZ * is.mZ));
    if (deep <= 0.0f)
    {
        return;
    }
    float arm[16];
    memcpy(arm, global[upper], sizeof(arm));
    for (int i = 0; i < 3; i++)
    {
        arm[12 + i] += deep * (global[upper][4 + i] - global[chest][4 + i]);
    }
    CarryJoint(pModel, limit, global, upper, arm);
}

// Turn 1175: the skin between the trunk and a raised arm. Most of it hangs on the collar bone, which hardly moves, so it was
// stretched over a right angle between two bones and folded into itself: a notch on the shoulder, a torn armpit. For the skin
// alone the collar bone goes half of the arm's way, about the middle of the shoulder. `skin`: the matrices the vertices get.
static void HalfwayShoulder(const PortModels3D::Model* pModel, int limit, const float global[PortVkModels::kMaxBones][16], bool left,
                            float* skin)
{
    static const float sShare = getenv("REG2_3D_SHOULDERHALF") ? static_cast<float>(atof(getenv("REG2_3D_SHOULDERHALF"))) : 0.5f;
    const int collar = JointOf(pModel, kJointShoulder, left, limit), upper = JointOf(pModel, kJointUpperArm, left, limit);
    if (collar < 0 || upper < 0)
    {
        return;
    }
    const PortJoints::Turn is = PortJoints::TurnOf(global[collar], global[upper], true);
    const float swing = sqrtf(is.mX * is.mX + is.mZ * is.mZ), share = sShare * SmoothStep01(30.0f, 75.0f, swing);
    if (share <= 0.0f)
    {
        return;
    }
    const float* c = global[collar];
    const float* u = global[upper];
    PortVRArm::V3 axis = {c[0] * is.mX + c[8] * is.mZ, c[1] * is.mX + c[9] * is.mZ, c[2] * is.mX + c[10] * is.mZ};
    axis = axis * (1.0f / swing);
    const float deep = ShoulderDeep(), angle = swing * share / PortJoints::kDegrees;
    const PortVRArm::V3 middle = {u[12] - u[4] * deep, u[13] - u[5] * deep, u[14] - u[6] * deep};
    float turned[16];
    memcpy(turned, c, sizeof(turned));
    for (int r = 0; r < 4; r++)
    {
        const PortVRArm::V3 from = r == 3 ? middle : PortVRArm::V3{0.0f, 0.0f, 0.0f};
        const PortVRArm::V3 to = PortVRArm::About({c[r * 4] - from.x, c[r * 4 + 1] - from.y, c[r * 4 + 2] - from.z}, axis, angle);
        turned[r * 4] = from.x + to.x, turned[r * 4 + 1] = from.y + to.y, turned[r * 4 + 2] = from.z + to.z;
    }
    MatMultiply(turned, pModel->mJoints[static_cast<size_t>(collar)].mInverseBind, &skin[collar * 16]);
}

// A limb whose end is put at `to`: the two bones above it swing there, the middle joint towards `pole`; the root may give
// by `give`. The bones keep their lengths, so the end stops where the limb does.
static void BendLimb(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], int upper,
                     int fore, int end, const float to[16], const PortPedPhysics::V& pole, float give)
{
    using PortPedPhysics::V;
    float a[3], b[3], reach[3];
    V root = {global[upper][12], global[upper][13], global[upper][14]};
    for (int i = 0; i < 3; i++)
    {
        a[i] = global[fore][12 + i] - global[upper][12 + i];
        b[i] = global[end][12 + i] - global[fore][12 + i];
        reach[i] = to[12 + i] - global[upper][12 + i];
    }
    const float la = Normalise(a), lb = Normalise(b), away = Normalise(reach); // (`far` is a macro of the Windows headers)
    const float short_ = fminf(fmaxf(away - (la + lb) * 0.995f, 0.0f), give);
    root = {root.x + reach[0] * short_, root.y + reach[1] * short_, root.z + reach[2] * short_};
    V target = {to[12], to[13], to[14]}, middle;
    if (!PortPedPhysics::Reach(root, la, lb, pole, &target, &middle))
    {
        return;
    }
    float upTo[3] = {middle.x - root.x, middle.y - root.y, middle.z - root.z};
    float foreTo[3] = {target.x - middle.x, target.y - middle.y, target.z - middle.z};
    Normalise(upTo);
    Normalise(foreTo);
    const float rootAt[3] = {root.x, root.y, root.z}, middleAt[3] = {middle.x, middle.y, middle.z};
    float placed[16];
    memcpy(placed, to, sizeof(placed));
    placed[12] = target.x;
    placed[13] = target.y;
    placed[14] = target.z;
    CarryJoint(pModel, limit, global, end, placed);
    SwingJoint(global[upper], a, upTo, rootAt);
    SwingJoint(global[fore], b, foreTo, middleAt);
}

// PLAN-VR (turn 1119): how far an arm is raised, before a gun (both) or to wave (the right one), and how: the upper arm out
// to the side, the forearm up from the elbow.
static float RaisedArm(const PortPedPhysics::Motion& m, bool left)
{
    return left ? m.mHandsUp : fmaxf(m.mHandsUp, m.mWave);
}

// How much of a raised arm is the wave and not the hands up, 0..1.
static float WaveOnly(const PortPedPhysics::Motion& m, bool left)
{
    return left || m.mWave <= 0.0f ? 0.0f : SmoothStep01(0.0f, 1.0f, (m.mWave - m.mHandsUp) / m.mWave);
}

const float kArmRaise = 1.75f, kForeArmRaise = 0.9f; // radians: the upper arm out and up, the forearm on from it
const float kWaveArm = 1.25f, kWaveForeArm = 1.35f;  // the same of a wave (turn 1175): the elbow stays under the shoulder

// The springs of a living body (PortPedPhysics::Move) in the joint's own pose. `held` is 1 with a gun in the hands,
// `aimed` with it on a target.
static void MotionAnim(unsigned int part, const PortPedPhysics::Motion& m, bool left, float held, float aimed, float share,
                       float anim[16])
{
    float turn[16], turned[16];
    float back = 0.0f, look = 0.0f;
    if (part & kJointSpine3) { back = 0.24f; look = 0.24f; }
    else if (part & kJointSpine2) { back = 0.24f; look = 0.24f; }
    else if (part & kJointSpine) { back = 0.24f; look = 0.22f; }
    else if (part & kJointChest) { back = 0.28f; look = 0.30f; }
    // The eyes stay on the world: the neck takes most of it back.
    else if (part & kJointNeck2) { back = -0.20f; look = -0.26f; }
    else if (part & kJointNeck) { back = -0.26f; look = -0.30f; }
    else if (part & kJointHead) { back = -0.26f; look = -0.38f; }
    if (back != 0.0f)
    {
        MatTwistAndRoll(m.mYaw * look * share, m.mRoll * back * share, m.mNod * back * share, turn);
        MatMultiply(anim, turn, turned);
        memcpy(anim, turned, sizeof(turned));
        return;
    }
    if (part & kJointPelvis)
    {
        anim[13] -= m.mCrouch * share;
        return;
    }
    if (part & kJointFinger)
    {
        return;
    }
    if ((part & kJointShoulder) && held > 0.5f)
    {
        MatTwistAndRoll(m.mGunYaw * share, 0.0f, m.mGunNod * share, turn);
        MatMultiply(turn, anim, turned);
        memcpy(anim, turned, sizeof(turned));
        return;
    }
    const float loose = share * (held > 0.5f ? 0.30f * (1.0f - aimed) : 1.0f);
    if (part & kJointUpperArm)
    {
        MatTwistAndRoll(0.0f, (left ? m.mArmOut : -m.mArmOut) * loose, m.mArmSwing * loose, turn);
        MatMultiply(turn, anim, turned);
        memcpy(anim, turned, sizeof(turned));
        const float raised = RaisedArm(m, left) * share;
        if (raised > 0.0f)
        {
            MatTwistAndRoll(0.0f, (left ? 1.0f : -1.0f) * (kArmRaise + (kWaveArm - kArmRaise) * WaveOnly(m, left)) * raised, 0.0f, turn);
            MatMultiply(turn, anim, turned);
            memcpy(anim, turned, sizeof(turned));
        }
    }
    else if (part & kJointForeArm)
    {
        MatRotationX(fmaxf(m.mArmSwing * 0.7f, -0.10f) * loose + 0.6f * m.mArmOut * loose, turn);
        MatMultiply(anim, turn, turned);
        memcpy(anim, turned, sizeof(turned));
        const float raised = RaisedArm(m, left) * share;
        if (raised > 0.0f)
        {
            const float side = left ? 1.0f : -1.0f;
            MatTwistAndRoll(0.0f, (side * (kForeArmRaise + (kWaveForeArm - kForeArmRaise) * WaveOnly(m, left)) + (left ? 0.0f : 0.35f * m.mWaveTurn * m.mWave)) * raised, 0.0f, turn);
            MatMultiply(anim, turn, turned);
            memcpy(anim, turned, sizeof(turned));
        }
    }
}

static void PlaceFrom(const Instance& instance, const float at[3], float out[3]);

// A foot looks for ground this far above or below the body's own (31 cm): a slope and a kerb are within it. The brink of a
// ramp's side is not: a leg reached down it, pulled straight, for a ground it could not touch.
static const float kFootStep = 0.075f;

// The feet on the ground that is there: a standing body's stay where they are planted while its weight goes from one to
// the other, bent knees keep them down, and on a ramp each finds its own height. On drawn steps (tile_steps.hpp) that is the
// plane through their edges: it is what the depth buffer holds, and a sole put on a tread under it would be cut off.
static void PlantFeet(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], float still,
                      float aimed, float crouch)
{
    const Instance& instance = *tPosed;
    int thigh[2], calf[2], foot[2];
    float to[2][16], up[2] = {0.0f, 0.0f}, slope[2] = {0.0f, 0.0f};
    for (int side = 0; side < 2; side++)
    {
        thigh[side] = JointOf(pModel, kJointThigh, side == 0, limit);
        calf[side] = JointOf(pModel, kJointCalf, side == 0, limit);
        foot[side] = JointOf(pModel, kJointFoot, side == 0, limit);
        if (thigh[side] < 0 || calf[side] < 0 || foot[side] < 0)
        {
            return;
        }
        memcpy(to[side], global[foot[side]], sizeof(to[side]));
        to[side][13] += crouch;
        float bind[16];
        RigidInverse(pModel->mJoints[static_cast<size_t>(foot[side])].mInverseBind, bind);
        const float plant = still * (1.0f - aimed);
        to[side][12] += (bind[12] * 1.10f - to[side][12]) * plant;
        to[side][14] += (bind[14] + (side == 0 ? -0.0075f : 0.0065f) - to[side][14]) * plant;
        const float dx = instance.mX - PortPass3D::GetCamera().mEye.mX, dy = instance.mY - PortPass3D::GetCamera().mEye.mY;
        if (instance.mFloorAt && dx * dx + dy * dy < 20.0f * 20.0f)
        {
            float heights[2] = {instance.mZ, instance.mZ};
            for (int k = 0; k < 2; k++)
            {
                const float local[3] = {to[side][12], 0.0f, to[side][14] - (k ? 0.030f : 0.0f)};
                float at[3];
                PlaceFrom(instance, local, at);
                if (instance.mFloorAt(at[0], at[1], instance.mZ, &heights[k]) != PortPedPhysics::Floor::kGround ||
                    fabsf(heights[k] - instance.mZ) > kFootStep)
                {
                    heights[k] = instance.mZ;
                }
            }
            up[side] = (heights[0] - instance.mZ) / instance.mScale;
            slope[side] = atan2f((heights[1] - heights[0]) / instance.mScale, 0.030f);
        }
    }
    const float whole = fmaxf(-0.055f, fminf(0.055f, fminf(up[0], up[1])));
    if (whole != 0.0f)
    {
        for (int j = 0; j < limit; j++)
        {
            global[j][13] += whole;
        }
    }
    for (int side = 0; side < 2; side++)
    {
        to[side][13] += up[side];
        if (slope[side] != 0.0f)
        {
            float turn[16], turned[16];
            MatRotationX(fmaxf(-0.6f, fminf(0.6f, slope[side])), turn);
            const float at[3] = {to[side][12], to[side][13], to[side][14]};
            MatMultiply(turn, to[side], turned);
            memcpy(to[side], turned, sizeof(turned));
            memcpy(&to[side][12], at, sizeof(at));
        }
        const float* h = global[thigh[side]] + 12;
        const float* k = global[calf[side]] + 12;
        const float* a = global[foot[side]] + 12;
        const float off = (to[side][12] - a[0]) * (to[side][12] - a[0]) + (to[side][13] - a[1]) * (to[side][13] - a[1]) +
                          (to[side][14] - a[2]) * (to[side][14] - a[2]);
        if (off < 1e-9f && slope[side] == 0.0f)
        {
            continue;
        }
        const PortPedPhysics::V pole = {k[0] - 0.5f * (h[0] + a[0]), k[1] - 0.5f * (h[1] + a[1]), k[2] - 0.5f * (h[2] + a[2]) - 0.02f};
        BendLimb(pModel, limit, global, thigh[side], calf[side], foot[side], to[side], pole, 0.0f);
    }
    // REG2_3D_FEETDBG=1: a line for every body whose feet stand on ground of another height than the body's own: where it
    // is, and for each foot how high the walk lifts it, the ground under it and how far the ankle ends from both together.
    static const bool sDbg = getenv("REG2_3D_FEETDBG") != nullptr;
    if (sDbg && (up[0] != 0.0f || up[1] != 0.0f || slope[0] != 0.0f || slope[1] != 0.0f))
    {
        const float* a[2] = {global[foot[0]] + 12, global[foot[1]] + 12};
        fprintf(stderr, "[feetdbg] %p at %.3f %.3f %.3f turn %.3f whole %.4f | %.4f %.4f %.2f %.4f | %.4f %.4f %.2f %.4f\n",
                instance.mSource, instance.mX, instance.mY, instance.mZ, instance.mAngle, whole, to[0][13] - up[0], up[0],
                slope[0], a[0][1] - to[0][13], to[1][13] - up[1], up[1], slope[1], a[1][1] - to[1][13]);
    }
}

static int BuildBones(const PortModels3D::Model* pModel, float phase, float amp, float run, float jump, float vault,
                      float weapon, float weaponPrev, float weaponBlend, float attack, float punch, float recoil,
                      float smoke, float idle, float guard, float out[PortVkModels::kMaxBones * 16], float* pHandMatrix,
                      float* pLeftHandMatrix, const PedClipPlay& clip, float shock, float rest, float look,
                      int weaponType);

// The arms the two-handed holds were solved on (tools/models/pedholds.py), left side: x and y of the clavicle, the shoulder, the
// elbow and the wrist. Where the left hand lies on the gun is read off these, and every body then brings its own arm there
// (SupportHand): on a woman's shoulders the same angles would leave the hand beside the fore-end.
static const float kHoldArm[4][2] = {{0.0243f, 0.3122f}, {0.0525f, 0.3160f}, {0.0525f, 0.2475f}, {0.0525f, 0.1941f}};
// The gun lies this much further along the fist than it did there (WeaponIntoHand).
static const float kHoldGunDown = 0.0054f;

static PortModels3D::Model HoldRig(const PortModels3D::Model* pModel)
{
    PortModels3D::Model rig;
    rig.mJoints = pModel->mJoints;
    const size_t count = rig.mJoints.size();
    std::vector<std::array<float, 3>> at(count);
    for (size_t j = 0; j < count; j++)
    {
        PortModels3D::Joint& joint = rig.mJoints[j];
        at[j] = {-joint.mInverseBind[12], -joint.mInverseBind[13], -joint.mInverseBind[14]};
        const int row = joint.mPart & kJointFinger ? -1
                        : joint.mPart & kJointShoulder ? 0
                        : joint.mPart & kJointUpperArm ? 1
                        : joint.mPart & kJointForeArm ? 2
                        : joint.mPart & kJointHand ? 3 : -1;
        if (row >= 0)
        {
            at[j] = {copysignf(kHoldArm[row][0], at[j][0]), kHoldArm[row][1], 0.0f};
        }
    }
    for (size_t j = 0; j < count; j++)
    {
        PortModels3D::Joint& joint = rig.mJoints[j];
        for (size_t i = 0; i < 3; i++)
        {
            joint.mInverseBind[12 + i] = -at[j][i];
            joint.mRest[12 + i] = at[j][i] - (joint.mParent >= 0 ? at[static_cast<size_t>(joint.mParent)][i] : 0.0f);
        }
    }
    return rig;
}

// Where the left hand is on the gun, seen from the right one: for a long gun from the solved holds (kTwoHandCarry and the
// others), in which it lies on the fore-end. `kind`: 0 a pistol, 1 a long gun, 2 the launcher.
static void SupportHold(const PortModels3D::Model* pModel, int kind, float aim, float out[16])
{
    struct Known
    {
        const PortModels3D::Model* mModel;
        float mHold[3][2][16];
    };
    static thread_local std::vector<Known> sKnown;
    Known* pKnown = nullptr;
    for (Known& known : sKnown)
    {
        pKnown = known.mModel == pModel ? &known : pKnown;
    }
    if (!pKnown)
    {
        const int limit = std::min(static_cast<int>(pModel->mJoints.size()), static_cast<int>(PortVkModels::kMaxBones));
        const int right = JointOf(pModel, kJointHand, false, limit), left = JointOf(pModel, kJointHand, true, limit);
        const Instance* pWas = tPosed;
        const float fp = tPoseFirstPerson, pitch = tPoseAimPitch;
        const HeldHand* pHands = tOwnHands;
        tPosed = nullptr;
        tPoseFirstPerson = tPoseAimPitch = 0.0f;
        tOwnHands = nullptr;
        Known made;
        made.mModel = pModel;
        const PortModels3D::Model rig = HoldRig(pModel);
        static thread_local float sBones[PortVkModels::kMaxBones * 16];
        for (int k = 0; k < 3; k++)
        {
            for (int a = 0; a < 2; a++)
            {
                const float held = k == 0 ? 1.0f : 2.0f;
                BuildBones(&rig, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, held, held, 1.0f, static_cast<float>(a), -1.0f, 0.0f, 0.0f, 0.0f,
                           0.0f, sBones, nullptr, nullptr, PedClipPlay(), 0.0f, 0.0f, 0.0f, k == 0 ? 0 : (k == 1 ? 1 : 2));
                float back[16];
                MatIdentity(made.mHold[k][a]);
                if (right >= 0 && left >= 0)
                {
                    // The left hand in the axes of the right one, and that relation between the skins of this body's hands.
                    const PortModels3D::Joint &rigR = rig.mJoints[static_cast<size_t>(right)], &rigL = rig.mJoints[static_cast<size_t>(left)];
                    float bind[16], hands[2][16], hold[16], skin[16];
                    RigidInverse(rigR.mInverseBind, bind);
                    MatMultiply(&sBones[right * 16], bind, hands[0]);
                    RigidInverse(rigL.mInverseBind, bind);
                    MatMultiply(&sBones[left * 16], bind, hands[1]);
                    RigidInverse(hands[0], back);
                    MatMultiply(back, hands[1], hold);
                    hold[13] -= kHoldGunDown;
                    RigidInverse(pModel->mJoints[static_cast<size_t>(right)].mInverseBind, bind);
                    MatMultiply(bind, hold, skin);
                    MatMultiply(skin, pModel->mJoints[static_cast<size_t>(left)].mInverseBind, made.mHold[k][a]);
                }
            }
        }
        // The pistol's is not from a pose but set out on the gun itself: the left palm against the fingers of the right
        // fist, the grip between the two, its own fingers forward and round the front of them, the thumb under the slide.
        // In the hand's axes y runs back along the fingers, z down from the thumb and x to the body's left.
        if (right >= 0 && left >= 0)
        {
            constexpr float kPalm = 0.0085f, kPocket = 0.019f; // as PlaceHands'
            static const float kFingers[3] = {-0.64f, -0.77f, -0.04f}, kThumb[3] = {0.10f, -0.42f, -0.90f};
            static const float kGrip[3] = {0.0100f, -0.0190f, 0.0055f};
            float x[3], y[3] = {-kFingers[0], -kFingers[1], -kFingers[2]}, z[3] = {-kThumb[0], -kThumb[1], -kThumb[2]};
            Normalise(y);
            Cross(y, z, x);
            Normalise(x);
            Cross(x, y, z);
            float at[16], bind[16], placed[16];
            MatIdentity(at);
            for (int i = 0; i < 3; i++)
            {
                at[i] = x[i];
                at[4 + i] = y[i];
                at[8 + i] = z[i];
                at[12 + i] = kGrip[i] - x[i] * kPalm + y[i] * kPocket;
            }
            RigidInverse(pModel->mJoints[static_cast<size_t>(right)].mInverseBind, bind);
            // Seen from the skin of the right hand, as the others: out of its rest place, into its axes, and back.
            float rest[16];
            MatMultiply(bind, at, placed);
            MatMultiply(placed, pModel->mJoints[static_cast<size_t>(left)].mInverseBind, rest);
            memcpy(made.mHold[0][0], rest, sizeof(rest));
            memcpy(made.mHold[0][1], rest, sizeof(rest));
        }
        tPosed = pWas;
        tPoseFirstPerson = fp;
        tPoseAimPitch = pitch;
        tOwnHands = pHands;
        sKnown.push_back(made);
        pKnown = &sKnown.back();
    }
    MatBlend(pKnown->mHold[kind][0], pKnown->mHold[kind][1], aim, out);
}

// The joints a doll is made of (PortPedPhysics::Node), in the level's space.
static bool BodyNodes(const PortModels3D::Model* pModel, int limit, const float global[PortVkModels::kMaxBones][16],
                      const Instance& instance, int joints[PortPedPhysics::kNodes], PortPedPhysics::V out[PortPedPhysics::kNodes])
{
    using namespace PortPedPhysics;
    static const struct
    {
        unsigned int mPart;
        bool mLeft;
    } kParts[kNodes] = {{kJointPelvis, false}, {kJointNeck, false}, {kJointHead, false}, {kJointUpperArm, true}, {kJointUpperArm, false},
                        {kJointForeArm, true}, {kJointForeArm, false}, {kJointHand, true}, {kJointHand, false}, {kJointThigh, true},
                        {kJointThigh, false}, {kJointCalf, true}, {kJointCalf, false}, {kJointFoot, true}, {kJointFoot, false}};
    for (int n = 0; n < kNodes; n++)
    {
        joints[n] = JointOf(pModel, kParts[n].mPart, kParts[n].mLeft, limit);
        if (n == kChest)
        {
            for (int j = 0; j < limit; j++) // "Neck2" is a neck too: the lower of the two
            {
                joints[n] = strcmp(pModel->mJoints[static_cast<size_t>(j)].mName, "Neck") == 0 ? j : joints[n];
            }
        }
        if (joints[n] < 0)
        {
            return false;
        }
        const float* m = global[joints[n]];
        const float top = n == kHead ? 0.040f : 0.0f; // the crown, over the joint at the skull's foot
        const float local[3] = {m[12] + m[4] * top, m[13] + m[5] * top, m[14] + m[6] * top};
        float at[3];
        PlaceFrom(instance, local, at);
        out[n] = {at[0], at[1], at[2]};
    }
    return true;
}

// The turn that takes the frame (across, up) of one body to another's.
static void FrameOf(const float across[3], const float up[3], float out[16])
{
    float x[3] = {across[0], across[1], across[2]}, y[3], z[3];
    Normalise(x);
    Cross(x, up, z);
    Normalise(z);
    Cross(z, x, y);
    MatIdentity(out);
    for (int i = 0; i < 3; i++)
    {
        out[i] = x[i];
        out[4 + i] = y[i];
        out[8 + i] = z[i];
    }
}

// Getting up (turn 1172): `global` is the body as the doll left it, `standing` as the clip has it. Each joint goes its own way from
// the one to the other, so every joint stays in its range all the way; the feet go to where they will stand and the knees bend
// for it. `share`: what is left of the doll in the hips, the trunk, the arms and the legs.
static void RiseFrom(const PortModels3D::Model* pModel, int limit, const float standing[PortVkModels::kMaxBones][16], const float share[4],
                     float global[PortVkModels::kMaxBones][16])
{
    float lain[PortVkModels::kMaxBones][16];
    memcpy(lain, global, sizeof(float) * 16 * static_cast<size_t>(limit));
    const int hips = JointOf(pModel, kJointPelvis, false, limit);
    bool done[PortVkModels::kMaxBones] = {};
    for (int step = 0, left = limit; step < limit && left > 0; step++)
    {
        for (int j = 0; j < limit; j++)
        {
            const int parent = pModel->mJoints[static_cast<size_t>(j)].mParent;
            const bool root = parent < 0 || parent >= limit;
            if (done[j] || (!root && !done[parent]))
            {
                continue;
            }
            done[j] = true;
            left--;
            left--;
            const unsigned int part = pModel->mJoints[static_cast<size_t>(j)].mPart;
            if (root || j == hips)
            {
                const float by = share[0];
                PortJoints::TurnBetween(standing[j], lain[j], by, global[j]);
                for (int i = 0; i < 3; i++)
                {
                    global[j][12 + i] = standing[j][12 + i] + (lain[j][12 + i] - standing[j][12 + i]) * by;
                }
                continue;
            }
            const float by = IsArmJoint(part) || (part & kJointFinger) ? share[2] : (IsLegJoint(part) ? share[3] : share[1]);
            float back[16], up[16], down[16], local[16];
            RigidInverse(standing[parent], back);
            MatMultiply(back, standing[j], up);
            RigidInverse(lain[parent], back);
            MatMultiply(back, lain[j], down);
            memcpy(local, up, sizeof(local));
            PortJoints::TurnBetween(up, down, by, local);
            for (int i = 0; i < 3; i++)
            {
                local[12 + i] = up[12 + i] + (down[12 + i] - up[12 + i]) * by;
            }
            MatMultiply(global[parent], local, global[j]);
        }
    }
    const float mid = 4.0f * share[3] * (1.0f - share[3]);
    for (int side = 0; side < 2; side++)
    {
        const int thigh = JointOf(pModel, kJointThigh, side == 0, limit), calf = JointOf(pModel, kJointCalf, side == 0, limit);
        const int foot = JointOf(pModel, kJointFoot, side == 0, limit);
        if (thigh < 0 || calf < 0 || foot < 0)
        {
            continue;
        }
        float to[16], back[16], ankle[16];
        RigidInverse(global[calf], back);
        MatMultiply(back, global[foot], ankle);
        memcpy(to, global[foot], sizeof(to));
        for (int i = 0; i < 3; i++)
        {
            to[12 + i] = standing[foot][12 + i] + (lain[foot][12 + i] - standing[foot][12 + i]) * share[3];
        }
        const float *h = global[thigh] + 12, *k = global[calf] + 12, *a = global[foot] + 12;
        float pole[3];
        for (int i = 0; i < 3; i++)
        {
            pole[i] = k[i] - 0.5f * (h[i] + a[i]) - global[hips >= 0 ? hips : thigh][8 + i] * 0.05f * mid;
        }
        BendLimb(pModel, limit, global, thigh, calf, foot, to, {pole[0], pole[1], pole[2]}, 0.0f);
        float upWay[3], foreWay[3], laid[2][16], mixed[16];
        for (int i = 0; i < 3; i++)
        {
            upWay[i] = global[calf][12 + i] - global[thigh][12 + i];
            foreWay[i] = global[foot][12 + i] - global[calf][12 + i];
        }
        if (Normalise(upWay) < 1e-5f || Normalise(foreWay) < 1e-5f)
        {
            continue;
        }
        memcpy(laid[0], global[thigh], sizeof(laid[0]));
        memcpy(laid[1], global[calf], sizeof(laid[1]));
        LayHinge(laid[0], laid[1], upWay, foreWay, -1.0f);
        const float hinged = fminf(1.0f, 3.0f * share[3]);
        MatBlend(global[thigh], laid[0], hinged, mixed);
        memcpy(global[thigh], mixed, sizeof(mixed));
        MatBlend(global[calf], laid[1], hinged, mixed);
        memcpy(global[calf], mixed, sizeof(mixed));
        // The foot keeps its turn on the shin.
        MatMultiply(global[calf], ankle, to);
        memcpy(&to[12], &global[foot][12], sizeof(float) * 3);
        CarryJoint(pModel, limit, global, foot, to);
    }
}

// A body off its feet: the doll (PortPedPhysics::Ragdoll) takes the skeleton over from the clip. Only its turns are taken:
// every bone keeps the length it is built with. On his feet the joints are noted, for the fall to begin from.
static void PoseDoll(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16])
{
    using namespace PortPedPhysics;
    const Instance& instance = *tPosed;
    Body& body = *instance.mBody;
    Ragdoll& doll = body.mDoll;
    int joints[kNodes];
    V clip[kNodes];
    if (!BodyNodes(pModel, limit, global, instance, joints, clip))
    {
        return;
    }
    const float dt = instance.mBodyDt;
    if (instance.mFalls && !doll.mOn && !body.mRefused)
    {
        if (body.mNodesFrame == 0 || instance.mBodyFrame - body.mNodesFrame > 3)
        {
            body.mRefused = true; // nobody saw him on his feet: he lies as the clip has him
        }
        else
        {
            // The blow is the way the clip goes down: from the pelvis to the head as it will lie.
            const float s = sinf(instance.mAngle), c = cosf(instance.mAngle);
            const float over = instance.mClip.mClip == PedClips::kFallBehind || instance.mClip.mClip == PedClips::kFallFront ? -0.55f : 0.0f;
            const float* pBlow = instance.mMotion.mBlow; // PLAN-VR: or the way the player's hand struck
            const bool struck = pBlow[0] != 0.0f || pBlow[1] != 0.0f || pBlow[2] != 0.0f;
            Fall(doll, body.mNodes, body.mBefore, body.mNodesDt, struck ? V{pBlow[0], pBlow[1], pBlow[2]} : V{s * over, c * over, 0.0f});
        }
    }
    if (!instance.mFalls)
    {
        body.mRefused = false;
        if (!doll.mOn)
        {
            memcpy(body.mBefore, instance.mBodyFrame - body.mNodesFrame > 3 || body.mNodesFrame == 0 ? clip : body.mNodes, sizeof(clip));
            memcpy(body.mNodes, clip, sizeof(clip));
            body.mNodesDt = dt;
            body.mNodesFrame = instance.mBodyFrame;
            return;
        }
        // The game puts him on his feet in one step and lets him walk and shoot from there (its sprite has no frames of getting
        // up), so most of it is done by then: the last ticks of his lying gather him up (kGathered), the rest is a moment.
        if (instance.mGather > 0.0f)
        {
            const float to = fminf(doll.mWeight, 1.0f - kGathered * instance.mGather);
            doll.mWeight += (to - doll.mWeight) * (1.0f - expf(-dt * 40.0f));
        }
        else
        {
            doll.mWeight -= dt / 0.33f;
        }
        if (doll.mWeight <= 0.0f)
        {
            doll = Ragdoll();
            return;
        }
    }
    else
    {
        doll.mWeight = fminf(doll.mWeight + dt / 0.07f, 1.0f);
    }
    if (!doll.mOn)
    {
        return;
    }
    if (!doll.mAsleep)
    {
        body.mSerial++;
    }
    if (instance.mFalls || instance.mGather > 0.0f)
    {
        Tumble(doll, clip, instance.mZ, dt, instance.mFloorAt);
    }
    // Down at once with the doll; up again in an order: the feet come under him, then the trunk, the hands push last.
    float share[kNodes];
    for (int n = 0; n < kNodes; n++)
    {
        const float up = 1.0f - doll.mWeight;
        const bool feet = n == kAnkleL || n == kAnkleR, hands = n == kHandL || n == kHandR;
        const bool hips = n == kPelvis || n == kHipL || n == kHipR;
        share[n] = instance.mFalls ? SmoothStep01(0.0f, 1.0f, doll.mWeight)
                                   : 1.0f - (feet ? SmoothStep01(0.05f, 0.80f, up)
                                                  : (hands ? SmoothStep01(0.40f, 1.0f, up) : (hips ? SmoothStep01(0.10f, 0.90f, up) : SmoothStep01(0.15f, 0.90f, up))));
    }
    // Both bodies in the model's own space.
    float from[kNodes][3], to[kNodes][3];
    for (int n = 0; n < kNodes; n++)
    {
        const float a[3] = {clip[n].x, clip[n].y, clip[n].z}, b[3] = {doll.mAt[n].x, doll.mAt[n].y, doll.mAt[n].z};
        PlaceToModel(instance, a, from[n]);
        PlaceToModel(instance, b, to[n]);
        for (int i = 0; i < 3; i++)
        {
            // Getting up is a blend of the two bodies' joints (RiseFrom): between the places of their joints there is no body.
            to[n][i] = instance.mFalls ? from[n][i] + (to[n][i] - from[n][i]) * share[n] : to[n][i];
        }
    }
    float standing[PortVkModels::kMaxBones][16];
    memcpy(standing, global, sizeof(float) * 16 * static_cast<size_t>(limit));
    const auto way = [](const float p[kNodes][3], int a, int b, float d[3]) {
        for (int i = 0; i < 3; i++)
        {
            d[i] = p[b][i] - p[a][i];
        }
    };
    float local[PortVkModels::kMaxBones][16];
    for (int j = 0; j < limit; j++)
    {
        const int parent = pModel->mJoints[static_cast<size_t>(j)].mParent;
        if (parent >= 0 && parent < limit)
        {
            float back[16];
            RigidInverse(global[parent], back);
            MatMultiply(back, global[j], local[j]);
        }
        else
        {
            memcpy(local[j], global[j], sizeof(local[j]));
        }
    }
    // The pelvis and the chest turn as wholes; the back between them bends evenly.
    float across[3], up[3], fa[16], fb[16], ia[16], hips[16], breast[16];
    way(from, kHipR, kHipL, across);
    way(from, kPelvis, kChest, up);
    FrameOf(across, up, fa);
    way(to, kHipR, kHipL, across);
    way(to, kPelvis, kChest, up);
    FrameOf(across, up, fb);
    RigidInverse(fa, ia);
    MatMultiply(fb, ia, hips);
    way(from, kShoulderR, kShoulderL, across);
    way(from, kPelvis, kChest, up);
    FrameOf(across, up, fa);
    way(to, kShoulderR, kShoulderL, across);
    way(to, kPelvis, kChest, up);
    FrameOf(across, up, fb);
    RigidInverse(fa, ia);
    MatMultiply(fb, ia, breast);
    static const int kLimbs[8][2] = {{kShoulderL, kElbowL}, {kShoulderR, kElbowR}, {kElbowL, kHandL}, {kElbowR, kHandR},
                                     {kHipL, kKneeL}, {kHipR, kKneeR}, {kKneeL, kAnkleL}, {kKneeR, kAnkleR}};
    float was[PortVkModels::kMaxBones][16];
    memcpy(was, global, sizeof(float) * 16 * static_cast<size_t>(limit));
    bool done[PortVkModels::kMaxBones] = {};
    const int breastbone = JointOf(pModel, kJointChest, false, limit);
    const float laidBy = instance.mFalls ? SmoothStep01(0.0f, 1.0f, doll.mWeight) : 1.0f;
    const auto spin = [](const float turn[16], const float m[16], const float at[3], float dst[16]) {
        float r[16];
        MatMultiply(turn, m, r);
        memcpy(&r[12], at, sizeof(float) * 3);
        memcpy(dst, r, sizeof(r));
    };
    for (int step = 0, left = limit; step < limit && left > 0; step++)
    {
        for (int j = 0; j < limit; j++)
        {
            const int parent = pModel->mJoints[static_cast<size_t>(j)].mParent;
            const bool root = parent < 0 || parent >= limit;
            if (done[j] || (!root && !done[parent]))
            {
                continue;
            }
            done[j] = true;
            left--;
            const unsigned int part = pModel->mJoints[static_cast<size_t>(j)].mPart;
            float now[16];
            if (root)
            {
                memcpy(now, local[j], sizeof(now));
            }
            else
            {
                MatMultiply(global[parent], local[j], now);
            }
            const float at[3] = {now[12], now[13], now[14]};
            if (j == joints[kPelvis])
            {
                spin(hips, was[j], to[kPelvis], global[j]);
                continue;
            }
            const float bent = part & kJointChest ? 1.0f : (part & kJointSpine3 ? 0.75f : (part & kJointSpine2 ? 0.5f : (part & kJointSpine ? 0.25f : 0.0f)));
            if (bent > 0.0f)
            {
                float a[16], b[16], none[3] = {at[0], at[1], at[2]};
                spin(hips, was[j], none, a);
                spin(breast, was[j], none, b);
                MatBlend(a, b, bent, global[j]);
                continue;
            }
            memcpy(global[j], now, sizeof(now));
            float aim[3], have[3];
            bool swing = false;
            if (j == joints[kChest] || j == joints[kHead])
            {
                // The neck takes half of the head's turn.
                way(to, kChest, kHead, aim);
                for (int i = 0; i < 3; i++)
                {
                    have[i] = now[4 + i];
                }
                if (j == joints[kChest])
                {
                    Normalise(aim);
                    for (int i = 0; i < 3; i++)
                    {
                        aim[i] = 0.5f * (aim[i] + have[i]);
                    }
                }
                swing = true;
            }
            for (const auto& limb : kLimbs)
            {
                if (j == joints[limb[0]])
                {
                    const float* child = local[joints[limb[1]]] + 12;
                    for (int i = 0; i < 3; i++)
                    {
                        have[i] = now[i] * child[0] + now[4 + i] * child[1] + now[8 + i] * child[2];
                    }
                    way(to, limb[0], limb[1], aim);
                    swing = true;
                }
            }
            if (swing && Normalise(have) > 1e-5f && Normalise(aim) > 1e-5f)
            {
                SwingJoint(global[j], have, aim, at);
            }
            // A bone that is only pointed keeps the turn it had about itself: the knee then bent sideways (turn 1172).
            for (int l = 0; l < 8; l++)
            {
                const bool leg = l >= 4, second = (l & 3) >= 2;
                if (j != joints[kLimbs[l][0]])
                {
                    continue;
                }
                const int first = second ? l - 2 : l;
                float upWay[3], foreWay[3], other[16];
                way(to, kLimbs[first][0], kLimbs[first][1], upWay);
                way(to, kLimbs[first + 2][0], kLimbs[first + 2][1], foreWay);
                if (Normalise(upWay) < 1e-5f || Normalise(foreWay) < 1e-5f)
                {
                    continue;
                }
                if (second)
                {
                    // Along the hinge the upper bone has been given.
                    const float* pUpper = global[joints[kLimbs[first][0]]];
                    float x[3], y[3] = {-foreWay[0], -foreWay[1], -foreWay[2]}, z[3];
                    const float off = pUpper[0] * foreWay[0] + pUpper[1] * foreWay[1] + pUpper[2] * foreWay[2];
                    for (int i = 0; i < 3; i++)
                    {
                        x[i] = pUpper[i] - off * foreWay[i];
                    }
                    if (Normalise(x) < 0.1f)
                    {
                        continue;
                    }
                    Cross(x, y, z);
                    memcpy(other, global[j], sizeof(other));
                    memcpy(&other[0], x, sizeof(x));
                    memcpy(&other[4], y, sizeof(y));
                    memcpy(&other[8], z, sizeof(z));
                    float mixed[16];
                    MatBlend(global[j], other, laidBy, mixed);
                    memcpy(global[j], mixed, sizeof(mixed));
                }
                else
                {
                    memcpy(other, global[j], sizeof(other));
                    LayHinge(global[j], other, upWay, foreWay, leg ? -1.0f : 1.0f, laidBy);
                    // No further about itself than the ball joint turns: what is left shows at the elbow, not as a wrung arm.
                    const float left = (l & 1) ? -1.0f : 1.0f;
                    const PortJoints::Range& range = PortJoints::RangeOf(leg ? PortJoints::kHipTwist : PortJoints::kArmTwist);
                    const float is = -PortJoints::TurnOf(global[leg || breastbone < 0 ? joints[kPelvis] : breastbone], global[j], true).mY * left;
                    const float by = (PortJoints::Ease(is, range.mLow, range.mHigh) - is) * -left * laidBy / PortJoints::kDegrees;
                    const PortVRArm::V3 about = {global[j][4], global[j][5], global[j][6]};
                    for (int r = 0; r < 3; r += 2)
                    {
                        const PortVRArm::V3 v = PortVRArm::About({global[j][r * 4], global[j][r * 4 + 1], global[j][r * 4 + 2]}, about, by);
                        global[j][r * 4] = v.x, global[j][r * 4 + 1] = v.y, global[j][r * 4 + 2] = v.z;
                    }
                }
            }
        }
    }
    if (!instance.mFalls)
    {
        const float each[4] = {share[kPelvis], share[kChest], share[kHandL], share[kAnkleL]};
        RiseFrom(pModel, limit, standing, each, global);
    }
}

// The arm of a hand on a gun (turn 1147), by its bones alone: they keep their lengths, the elbow folds about its own hinge on the side
// an elbow has, the forearm takes a part of the hand's turn and the wrist bends as little as it can (PortVRArm). Before the
// player's own eyes the shoulder is out of the picture and comes along (SolveLoose). `share`: how much of it is on the gun.
static void GunArm(const PortModels3D::Model* pModel, bool left, bool grip, int limit, const float to[16], float share,
                   float global[PortVkModels::kMaxBones][16], float hangs = 0.0f)
{
    const int upper = JointOf(pModel, kJointUpperArm, left, limit), fore = JointOf(pModel, kJointForeArm, left, limit);
    if (upper < 0 || fore < 0)
    {
        return;
    }
    // The way from the wrist to the elbow in the player's view (left, up, back) and the most the wrist gives for it: a hand under
    // the gun, and one on a grip.
    // Turn 1185: the one on a grip comes up flatter and more from behind, as the hand lies on it; the wrist is straight.
    static const float kWay[2][4] = {{0.50f, -0.62f, 0.60f, 0.35f}, {0.30f, -0.34f, 0.86f, 0.80f}};
    // The left hand over the other fist on a pistol (turn 1174): its forearm comes up from the lower corner of the picture.
    static const float kOverFist[4] = {0.56f, -0.36f, 0.70f, 1.10f};
    const float* k = grip && left && tPosed && (tPosed->mWeaponModel == 0 || tPosed->mWeaponModel == 3) ? kOverFist : kWay[grip ? 1 : 0];
    const float way[4] = {left ? k[0] : -k[0], k[1], k[2], k[3]};
    float was[2][16], mixed[16];
    memcpy(was[0], global[upper], sizeof(was[0]));
    memcpy(was[1], global[fore], sizeof(was[1]));
    PoseOwnArm(pModel, left ? 0 : 1, limit, to, &to[4], global, tPoseFirstPerson > 0.5f ? way : nullptr, hangs);
    if (share < 0.999f)
    {
        MatBlend(was[0], global[upper], share, mixed);
        memcpy(global[upper], mixed, sizeof(mixed));
        MatBlend(was[1], global[fore], share, mixed);
        memcpy(global[fore], mixed, sizeof(mixed));
    }
}

// The left hand on the gun whatever the body does: `hold` is how much of it is on it (0 the arm hangs free).
static void SupportHand(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], int kind,
                        float aim, float hold, const HeldHand* pGun = nullptr, const float* pTo = nullptr)
{
    const int right = JointOf(pModel, kJointHand, false, limit), left = JointOf(pModel, kJointHand, true, limit);
    const int upper = JointOf(pModel, kJointUpperArm, true, limit), fore = JointOf(pModel, kJointForeArm, true, limit);
    if (right < 0 || left < 0 || upper < 0 || fore < 0)
    {
        return;
    }
    float rel[16], skin[16], moved[16], bind[16], target[16], to[16];
    SupportHold(pModel, kind, aim, rel);
    MatMultiply(global[right], pModel->mJoints[static_cast<size_t>(right)].mInverseBind, skin);
    MatMultiply(skin, rel, moved);
    RigidInverse(pModel->mJoints[static_cast<size_t>(left)].mInverseBind, bind);
    MatMultiply(moved, bind, target);
    if (pGun && pGun->mFit && tOwnHands[0].mFore)
    {
        // The gun is where the right hand has it, and the left one lies under it as it was fitted to it.
        float gun[16], back[16], fore[16];
        MatMultiply(global[right], pGun->mFit->mRigid, gun);
        memcpy(fore, tOwnHands[0].mFore->mRigid, sizeof(fore));
        for (int c = 0; c < 4; c++)
        {
            fore[c * 4] = -fore[c * 4]; // both are mirrored: the gun it was fitted to and the hand
        }
        for (int r = 0; r < 4; r++)
        {
            fore[r] = -fore[r];
        }
        RigidInverse(fore, back);
        MatMultiply(gun, back, target);
    }
    if (pTo)
    {
        memcpy(target, pTo, sizeof(target)); // where it was fitted to the gun (GunHands)
    }
    if (pGun && kind != 0)
    {
        // A VR player's: along the barrel it stays where he has it, within the length of the gun.
        float along = 0.0f;
        for (int i = 0; i < 3; i++)
        {
            along += (global[left][12 + i] - target[12 + i]) * pGun->mFingers[i];
        }
        // Fitted to one place of the gun, it stays there: a finger's breadth further on the hand would close round the air.
        along = tOwnHands[0].mFore ? 0.0f : fmaxf(-0.030f, fminf(0.040f, along));
        for (int i = 0; i < 3; i++)
        {
            target[12 + i] += pGun->mFingers[i] * along;
        }
    }
    MatBlend(global[left], target, hold, to);
    if (pGun)
    {
        PoseOwnArm(pModel, 0, limit, to, &to[4], global); // PLAN-VR: the elbow and the forearm as for a free hand
        return;
    }
    GunArm(pModel, true, kind == 0, limit, to, hold, global); // about the other fist it is a hand on a grip
}

// A VR player's eyes are his own and stay where his head is, whatever the pose does: a jump, a vault or a run that leans the
// trunk brought the collar into them. So the pose hangs from the neck instead of standing on the feet: the neck keeps the
// place it has upright, over it never, and what leans goes back at the hips.
static void KeepNeck(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16])
{
    for (int j = 0; j < limit; j++)
    {
        const PortModels3D::Joint& joint = pModel->mJoints[static_cast<size_t>(j)];
        if (strcmp(joint.mName, "Neck") != 0)
        {
            continue;
        }
        float by[3];
        for (int i = 0; i < 3; i++)
        {
            by[i] = -joint.mInverseBind[12 + i] - global[j][12 + i];
        }
        by[1] = fminf(by[1], 0.0f);
        for (int k = 0; k < limit; k++)
        {
            for (int i = 0; i < 3; i++)
            {
                global[k][12 + i] += by[i];
            }
        }
        return;
    }
}

// The sights of the guns, in the weapon files' own measure (tools/models/propsmith/weapons.py, `sight_point`): the rear sight
// from the fist, along the barrel towards the wrist and up. Then how far before it the eye is (cells), and the height of the
// picture seen through it (degrees).
struct GunSights
{
    float mAlong, mUp, mEye, mLens;
};

static const GunSights* SightsOf(int weaponType)
{
    static const GunSights kPistol = {0.00252f, 0.02436f, 0.104f, 50.0f};
    static const GunSights kSmg = {0.00680f, 0.03640f, 0.080f, 48.0f};
    static const GunSights kLauncher = {0.00240f, 0.04160f, 0.030f, 25.0f};
    static const GunSights kShocker = {0.00090f, 0.03420f, 0.092f, 52.0f};
    static const GunSights kShotgun = {0.00100f, 0.03005f, 0.066f, 46.0f};
    static const GunSights kFlamer = {-0.02520f, 0.03080f, 0.105f, 54.0f};
    static const GunSights kPaired = {0.00270f, 0.02610f, 0.112f, 60.0f};
    switch (weaponType) // weapon_type (Source/enums.hpp)
    {
        case 0: return &kPistol;
        case 1: case 9: return &kSmg;
        case 2: return &kLauncher;
        case 3: return &kShocker;
        case 6: return &kShotgun;
        case 8: return &kFlamer;
        case 10: return &kPaired;
        default: return nullptr;
    }
}

float SightLens(int weaponType)
{
    const GunSights* pSights = SightsOf(weaponType);
    return pSights ? pSights->mLens : 0.0f;
}

// Where a gun is while the player looks through its sights: its fist's place and its axes (across, back along the barrel,
// down), in the body's own space. `eye`, `ahead` and `up` are the view's there. The kick throws the muzzle up and the gun back at the
// eye; breath and steps move the sights a little about the middle of the picture, where the shots go.
// The paired pistols at the aim: each this far from the middle and under the line of sight (cells), and leant this much (radians).
constexpr float kPairApart = 0.0165f, kPairUnder = 0.0100f, kPairLean = 0.10f;

static void GunAtEye(const Instance& instance, const GunSights& sights, const float eye[3], const float ahead[3], const float up[3], bool left,
                     float out[16], float kicks = 1.0f)
{
    const float inv = instance.mScale > 0.0f ? 1.0f / instance.mScale : 1.0f;
    const float size = OwnScale(instance.mWeaponModel);
    const float kick = fmaxf(-0.3f, fminf(instance.mRecoil, 1.4f)) * kicks;
    const float walk = fminf(instance.mWalkSwing, 1.0f);
    const float rise = 0.0011f * sinf(sClock * 1.3f) + 0.0045f * walk * sinf(instance.mWalkPhase * 2.0f);
    const float sway = 0.0009f * sinf(sClock * 0.8f + 1.0f) + 0.0045f * walk * sinf(instance.mWalkPhase);
    float f[3], u[3], across[3];
    const auto cross = [](const float a[3], const float b[3], float o[3]) {
        o[0] = a[1] * b[2] - a[2] * b[1];
        o[1] = a[2] * b[0] - a[0] * b[2];
        o[2] = a[0] * b[1] - a[1] * b[0];
    };
    cross(ahead, up, across);
    // The line of sight first, then the barrel, which the kick lifts off it.
    float line[3], length = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        line[i] = ahead[i] + up[i] * rise + across[i] * sway;
        length += line[i] * line[i];
    }
    length = sqrtf(length);
    const float ca = cosf(0.085f * kick), sa = sinf(0.085f * kick);
    for (int i = 0; i < 3; i++)
    {
        line[i] /= length;
        f[i] = line[i] * ca + up[i] * sa;
    }
    cross(f, up, across);
    length = sqrtf(across[0] * across[0] + across[1] * across[1] + across[2] * across[2]);
    for (int i = 0; i < 3; i++)
    {
        across[i] /= length;
    }
    cross(across, f, u);
    // The fist: from the eye to the rear sight, and from there down and along the gun.
    const float away = (sights.mEye - 0.010f * kick) * inv;
    const float along = (0.1836f + sights.mAlong - kWeaponFist[1]) * size, high = sights.mUp * size;
    MatIdentity(out);
    for (int i = 0; i < 3; i++)
    {
        out[i] = across[i];
        out[4 + i] = -f[i];
        out[8 + i] = -u[i];
        out[12 + i] = eye[i] + line[i] * away + f[i] * along - u[i] * high;
    }
    if (instance.mWeaponModel != 10)
    {
        return;
    }
    // Turn 1171: with a pistol in each hand he looks between them. Both come in towards the middle, side by side and a little
    // under the line of sight, their tops leant to each other, and give with the steps by turns.
    const float side = left ? 1.0f : -1.0f; // `across` goes to the body's left
    const float step = walk * sinf(instance.mWalkPhase) * -side;
    const float cc = cosf(kPairLean), sc = sinf(kPairLean) * side;
    for (int i = 0; i < 3; i++)
    {
        out[i] = across[i] * cc + u[i] * sc;
        out[8 + i] = -(u[i] * cc - across[i] * sc);
        out[12 + i] += (across[i] * side * kPairApart - u[i] * (kPairUnder - 0.0011f * step) + f[i] * 0.0022f * step) * inv;
    }
}

// Turn 1174: the pistol before the player's own eyes while he does not look through its sights. It is held the way a shooter shows
// one, by its place in the view and not by the body's arms: low on the right and near, the barrel to the middle of the
// picture, its top leant in a little. The rear sight's place from the eye (cells: right, down, ahead), the lean (radians), how many
// times the kick at the sights.
struct ReadyHold
{
    float mRight, mDown, mAhead, mLean, mKick;
};

static const ReadyHold* ReadyOf(int weaponType)
{
    static const ReadyHold kPistol = {0.0340f, 0.0210f, 0.0800f, 0.14f, 1.7f};
    return weaponType == 0 ? &kPistol : nullptr;
}

static void GunReady(const Instance& instance, const ReadyHold& hold, const float eye[3], float out[16])
{
    // In the body's own space: x to its left, y up, -z ahead. Two cells and a half away the barrel's line meets the view's.
    constexpr float kMeets = 2.5f;
    const float inv = instance.mScale > 0.0f ? 1.0f / instance.mScale : 1.0f;
    const float from[3] = {eye[0] - hold.mRight * inv, eye[1] - hold.mDown * inv, eye[2]};
    float ahead[3] = {hold.mRight / kMeets, hold.mDown / kMeets, -1.0f};
    Normalise(ahead);
    float up[3] = {sinf(hold.mLean), cosf(hold.mLean), 0.0f};
    const float over = up[0] * ahead[0] + up[1] * ahead[1] + up[2] * ahead[2];
    for (int i = 0; i < 3; i++)
    {
        up[i] -= ahead[i] * over;
    }
    Normalise(up);
    GunSights sights = *SightsOf(instance.mWeaponModel);
    sights.mEye = hold.mAhead;
    GunAtEye(instance, sights, from, ahead, up, false, out, hold.mKick);
}

// The eye of the first-person body in the pose being made, once it hangs on the camera (MakePose): the head's, less what the
// body was put off its own place by.
static bool PosedEye(const PortModels3D::Model* pModel, int limit, const float global[PortVkModels::kMaxBones][16], float out[3])
{
    for (int j = 0; j < limit; j++)
    {
        const PortModels3D::Joint& joint = pModel->mJoints[static_cast<size_t>(j)];
        if (strcmp(joint.mName, "Head") != 0)
        {
            continue;
        }
        float skin[16];
        MatMultiply(global[j], joint.mInverseBind, skin);
        const float inv = tPosed->mScale > 0.0f ? 1.0f / tPosed->mScale : 1.0f;
        const float c = cosf(tPosed->mAngle), s = sinf(tPosed->mAngle);
        const float* o = tPosed->mEyeOff;
        const float off[3] = {(o[0] * c - o[1] * s) * inv, o[2] * inv, -(o[0] * s + o[1] * c) * inv};
        for (int i = 0; i < 3; i++)
        {
            out[i] = skin[4 + i] * 0.385f + skin[12 + i] - off[i];
        }
        return true;
    }
    return false;
}

// The hands of an armed body on the gun it holds (turn 1136). The pose says where the gun is, and there it stays, for the aim
// and the muzzle go by it; the hands are fitted to its shape as a VR player's are (FitOf), and the arms follow them.
struct GunHands
{
    HeldHand mHand[2];                   // 0 the left one
    float mGun[2][16];                   // the gun in the space of the hand that has it, the left one's for the paired pistols
    bool mOn = false, mPaired = false;
    const Fitted* mThrown = nullptr;     // a grenade or a bottle: the hand is closed round it, the arm stays the pose's
    float mHangs = 0.0f;                 // how far the gun is down at his side: 1, and the arm just hangs
};

static void FitGunHands(const PortModels3D::Model* pModel, float weapon, int weaponType, float attack, float recoil, float share,
                        GunHands* pOut)
{
    memset(pOut->mHand, 0, sizeof(pOut->mHand));
    static const bool sOff = getenv("REG2_3D_NOGUNFIT") != nullptr;
    const bool gun = weaponType == 0 || weaponType == 1 || weaponType == 2 || weaponType == 3 || weaponType == 6 || weaponType == 8 ||
                     weaponType == 9 || weaponType == 10;
    const bool thrown = weapon > 2.5f && weapon < 3.5f && (weaponType == 4 || weaponType == 5);
    if (sOff || !tPosed || tOwnHands || tPosed->mProne || weapon < 0.5f || !(gun || thrown) || share < 0.01f)
    {
        return;
    }
    const PortPass3D::Vec3& eye = PortPass3D::GetCamera().mEye;
    const float dx = tPosed->mX - eye.mX, dy = tPosed->mY - eye.mY, dz = tPosed->mZ - eye.mZ;
    if (dx * dx + dy * dy + dz * dz > 7.0f * 7.0f)
    {
        return; // no finger is seen from there
    }
    // Before the player's own eyes the gun is as large as a hand has it, not as the street needs it.
    const float scale = tPoseFirstPerson > 0.5f ? OwnScale(weaponType) : 1.0f;
    HeldHand& right = pOut->mHand[1];
    bool pending = false;
    right.mFit = FitOf(pModel, kFitFist, weaponType, scale, &pending);
    if (thrown)
    {
        pOut->mThrown = pending ? nullptr : right.mFit;
        right.mFit = pOut->mThrown;
        right.mFitShare = share;
        return;
    }
    const FitKind other = weaponType == 0 || weaponType == 3 ? kFitOver : SupportFit(weaponType);
    const Fitted* pFore = weaponType != 10 && !pending ? FitOf(pModel, other, weaponType, scale, &pending) : nullptr;
    if (!right.mFit || pending)
    {
        return;
    }
    pOut->mOn = true;
    pOut->mPaired = weaponType == 10;
    right.mFitShare = share;
    right.mOpen[0] = 0.95f - 0.80f * attack - 0.65f * fminf(fmaxf(recoil, 0.0f), 1.0f);
    HeldHand& left = pOut->mHand[0];
    if (pOut->mPaired)
    {
        left = right;
    }
    else
    {
        left.mFore = pFore;
    }
}

// The hand brought to the gun it is to hold, its arm after it.
static void HandToGun(const PortModels3D::Model* pModel, int limit, float global[PortVkModels::kMaxBones][16], bool left, GunHands* pHands)
{
    const HeldHand& held = pHands->mHand[left ? 0 : 1];
    const int hand = JointOf(pModel, kJointHand, left, limit), fore = JointOf(pModel, kJointForeArm, left, limit);
    const int upper = JointOf(pModel, kJointUpperArm, left, limit);
    if (hand < 0 || fore < 0 || upper < 0)
    {
        pHands->mOn = false;
        return;
    }
    // The gun's own axes, its fist at the origin; the left one's gun is the mirror image of the right one's.
    float gun[16], back[16], to[16], placed[16];
    MatMultiply(global[hand], pModel->mJoints[static_cast<size_t>(hand)].mInverseBind, gun);
    WeaponIntoHand(pModel, hand, gun);
    const float fist[3] = {left ? -kWeaponFist[0] : kWeaponFist[0], kWeaponFist[1], kWeaponFist[2]};
    for (int i = 0; i < 3; i++)
    {
        gun[12 + i] += gun[i] * fist[0] + gun[4 + i] * fist[1] + gun[8 + i] * fist[2];
    }
    if (tPoseFirstPerson > 0.5f && pHands->mHand[1].mFit->mScale < 0.99f)
    {
        // A gun of a real size is brought up and ahead, where the eyes see both hands on it.
        const float by[3] = {0.0f, 0.012f, -0.012f};
        for (int i = 0; i < 3; i++)
        {
            gun[12 + i] += by[i] * held.mFitShare;
        }
    }
    const GunSights* pSights = tPosed && tPosed->mSights > 0.001f ? SightsOf(tPosed->mWeaponModel) : nullptr;
    const ReadyHold* pReady = tPosed && tPoseFirstPerson > 0.5f && !left ? ReadyOf(tPosed->mWeaponModel) : nullptr;
    float eye[3];
    if (pReady && PosedEye(pModel, limit, global, eye))
    {
        float at[16], was[16];
        GunReady(*tPosed, *pReady, eye, at);
        memcpy(was, gun, sizeof(was));
        MatBlend(was, at, held.mFitShare, gun);
    }
    if (pSights && PosedEye(pModel, limit, global, eye))
    {
        // Up before the eye, on the line of its sights. The body is leant by the look afterwards (Instance::mEyeTilt).
        const float ahead[3] = {0.0f, 0.0f, -1.0f}, up[3] = {0.0f, 1.0f, 0.0f};
        float at[16], was[16];
        GunAtEye(*tPosed, *pSights, eye, ahead, up, left, at);
        memcpy(was, gun, sizeof(was));
        MatBlend(was, at, SmoothStep01(0.0f, 1.0f, tPosed->mSights), gun);
    }
    float rigid[16];
    memcpy(rigid, held.mFit->mRigid, sizeof(rigid));
    if (left)
    {
        for (int c = 0; c < 4; c++)
        {
            rigid[c * 4] = -rigid[c * 4];
        }
        for (int r = 0; r < 4; r++)
        {
            rigid[r] = -rigid[r];
        }
    }
    const float hangs = tPoseFirstPerson < 0.5f ? pHands->mHangs : 0.0f;
    const bool tube = tPosed && tPosed->mWeaponModel == 2 && tPoseFirstPerson < 0.5f;
    if (tube && hangs < 1.0f)
    {
        // Turn 1196: the launcher lies on the shoulder, beside his head, and the hands go up to it. The pose alone has it at the
        // height of the chest, its tube through the shoulder. While he runs it is carried the same way, the muzzle a little up.
        const float up = (1.0f - hangs) * held.mFitShare;
        // On its way between the thigh and the shoulder it goes round the ribs.
        const float round = 4.0f * hangs * up;
        const float at[3] = {gun[12] - 0.004f * up - 0.045f * round, gun[13] + 0.045f * up, gun[14] - 0.028f * up - 0.030f * round};
        float turn[16], turned[16];
        MatRotationX(0.18f * up * (1.0f - tPosed->mAttack), turn);
        MatMultiply(turn, gun, turned);
        memcpy(gun, turned, sizeof(turned));
        memcpy(&gun[12], at, sizeof(at));
    }
    if (hangs > 0.0f)
    {
        // Turn 1194: down at his side the arm just hangs, and the gun goes along with the hand. The hand brought to the gun pulled
        // the elbow out to the side.
        float hung[16], was[16];
        MatMultiply(global[hand], rigid, hung);
        memcpy(was, gun, sizeof(was));
        MatBlend(was, hung, hangs, gun);
    }
    RigidInverse(rigid, back);
    MatMultiply(gun, back, to);
    MatBlend(global[hand], to, held.mFitShare, placed);
    RigidInverse(placed, back);
    MatMultiply(back, gun, pHands->mGun[left ? 0 : 1]);
    GunArm(pModel, left, true, limit, placed, held.mFitShare * (1.0f - hangs), global, tube ? 1.0f : pHands->mHangs); // (the elbow under it)
}

// Where the left hand goes: on the gun in the right one, as it was fitted to it. False without a place of its own.
static bool LeftOnGun(const PortModels3D::Model* pModel, int limit, const float global[PortVkModels::kMaxBones][16], const GunHands& hands, float out[16])
{
    const int right = JointOf(pModel, kJointHand, false, limit);
    if (!hands.mOn || !hands.mHand[0].mFore || right < 0)
    {
        return false;
    }
    float gun[16], fore[16], back[16];
    MatMultiply(global[right], hands.mGun[1], gun);
    memcpy(fore, hands.mHand[0].mFore->mRigid, sizeof(fore));
    for (int c = 0; c < 4; c++)
    {
        fore[c * 4] = -fore[c * 4]; // both are mirrored: the gun it was fitted to and the hand
    }
    for (int r = 0; r < 4; r++)
    {
        fore[r] = -fore[r];
    }
    RigidInverse(fore, back);
    MatMultiply(gun, back, out);
    return true;
}

// The matrix the gun is drawn with, from the file's space: `hand` where the hand has come to.
static void GunMatrix(const GunHands& hands, const float hand[16], bool left, float out[16])
{
    float gun[16], file[16];
    MatMultiply(hand, hands.mGun[left ? 0 : 1], gun);
    MatIdentity(file);
    const float scale = 1.0f + (hands.mHand[1].mFit->mScale - 1.0f) * hands.mHand[1].mFitShare;
    for (int i = 0; i < 3; i++)
    {
        file[i * 5] = scale;
        file[12 + i] = (left && i == 0 ? kWeaponFist[i] : -kWeaponFist[i]) * scale;
    }
    MatMultiply(gun, file, out);
}

// ---- the joints' own ranges (turn 1172, joint_limits.hpp) --------------------------------------------------------------
// Only for the tests: with `joints on` (frame3d.cpp's ApiCommand) every pose made is measured and what goes out of its range is
// kept by what the body was doing; WriteJoints lists it.
struct JointNotes
{
    int mPoses = 0;
    struct One
    {
        int mOut = 0, mFar = 0; // out of its range at all, and by more than 20 degrees
        float mLow = 1e9f, mHigh = -1e9f, mWorst = 0.0f;
        double mSum = 0.0;
        int mSeen = 0;
    } mOf[PortJoints::kMeasures][2];
};
static std::atomic<bool> sNoteJoints{false};
static std::mutex sJointNotesLock;
static std::map<std::string, JointNotes> sJointNotes;

static void BodyJoints(const PortModels3D::Model* pModel, int limit, const float global[PortVkModels::kMaxBones][16], PortJoints::Body* pOut)
{
    *pOut = PortJoints::Body();
    for (int j = 0; j < limit; j++)
    {
        const unsigned int part = pModel->mJoints[static_cast<size_t>(j)].mPart;
        PortJoints::Limb& limb = pOut->mLimb[part & kJointLeft ? 0 : 1];
        const float* pAt = global[j];
        if (part & kJointFinger)
        {
            const int finger = part & kJointIndex ? 0 : (part & kJointMiddle ? 1 : (part & kJointRing ? 2 : 3));
            if (!(part & kJointThumb))
            {
                limb.mFinger[finger][part & kJointFirst ? 0 : (part & kJointSecond ? 1 : 2)] = pAt;
            }
        }
        else if (part & kJointPelvis) { pOut->mPelvis = pAt; }
        else if (part & kJointChest) { pOut->mChest = pAt; }
        else if (part & kJointHead) { pOut->mHead = pAt; }
        else if (part & kJointUpperArm) { limb.mUpperArm = pAt; }
        else if (part & kJointForeArm) { limb.mForeArm = pAt; }
        else if (part & kJointHand) { limb.mHand = pAt; }
        else if (part & kJointThigh) { limb.mThigh = pAt; }
        else if (part & kJointCalf) { limb.mCalf = pAt; }
        else if (part & kJointFoot) { limb.mFoot = pAt; }
        else if (part & kJointToe) { limb.mToe = pAt; }
    }
}

static void NoteJoints(const PortModels3D::Model* pModel, int limit, const float global[PortVkModels::kMaxBones][16],
                       const PedClipPlay& clip, float clipWeight, float weapon, int weaponType, bool doll, bool eyes, float aimed)
{
    PortJoints::Body body;
    BodyJoints(pModel, limit, global, &body);
    char key[64];
    if (doll) { snprintf(key, sizeof(key), tPosed->mFalls ? "doll" : "doll up"); }
    else if (clip.mHold) { snprintf(key, sizeof(key), "wheel"); }
    else if (clipWeight > 0.5f) { snprintf(key, sizeof(key), "clip %d", clip.mClip); }
    else if (weapon > 0.5f) { snprintf(key, sizeof(key), "weapon %d%s", weaponType, aimed > 0.5f ? " aimed" : ""); }
    else { snprintf(key, sizeof(key), "free"); }
    std::string name = key;
    name += eyes ? " (own eyes)" : "";
    std::lock_guard<std::mutex> lock(sJointNotesLock);
    JointNotes& notes = sJointNotes[name];
    notes.mPoses++;
    for (int side = 0; side < 2; side++)
    {
        float is[PortJoints::kMeasures];
        PortJoints::MeasureBody(body, side, is);
        for (int m = 0; m < PortJoints::kMeasures; m++)
        {
            JointNotes::One& one = notes.mOf[m][side];
            const float over = PortJoints::Beyond(m, is[m]);
            one.mSeen++;
            one.mSum += static_cast<double>(is[m]);
            one.mOut += over > 0.5f ? 1 : 0;
            one.mFar += over > 20.0f ? 1 : 0;
            one.mWorst = fmaxf(one.mWorst, over);
            one.mLow = fminf(one.mLow, is[m]);
            one.mHigh = fmaxf(one.mHigh, is[m]);
        }
    }
}

void WatchJoints(bool on)
{
    std::lock_guard<std::mutex> lock(sJointNotesLock);
    sJointNotes.clear();
    sNoteJoints = on;
}

bool WriteJoints(const char* pPath)
{
    FILE* pFile = fopen(pPath, "w");
    if (!pFile)
    {
        return false;
    }
    std::lock_guard<std::mutex> lock(sJointNotesLock);
    fprintf(pFile, "doing\tposes\tjoint\tside\tout%%\tfar%%\tworst\tlow\tmean\thigh\tfrom\tto\n");
    for (const auto& [name, notes] : sJointNotes)
    {
        for (int m = 0; m < PortJoints::kMeasures; m++)
        {
            const PortJoints::Range& range = PortJoints::RangeOf(m);
            for (int side = 0; side < (m <= PortJoints::kHeadTwist ? 1 : 2); side++)
            {
                const JointNotes::One& one = notes.mOf[m][side];
                fprintf(pFile, "%s\t%d\t%s\t%s\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.0f\t%.0f\n", name.c_str(), notes.mPoses, range.mName,
                        m <= PortJoints::kHeadTwist ? "-" : (side ? "R" : "L"), 100.0 * one.mOut / one.mSeen, 100.0 * one.mFar / one.mSeen, static_cast<double>(one.mWorst),
                        static_cast<double>(one.mLow), one.mSum / one.mSeen, static_cast<double>(one.mHigh), static_cast<double>(range.mLow),
                        static_cast<double>(range.mHigh));
            }
        }
    }
    fclose(pFile);
    return true;
}

// ---- the hands' skin in the gun and in each other (turn 1186, vr/grip_check.hpp) ----------------------------------------
// Only for the tests: with `grips on` the last armed body seen through its own eyes (or a VR player's) is kept as it was posed;
// WriteGrips measures it. tools/audit/gripcheck.py reads that and looks for better holds.
struct GripNotes
{
    const PortModels3D::Model *mBody = nullptr, *mGun = nullptr;
    int mWeapon = -1, mBones = 0;
    bool mVr = false;
    float mPose[PortVkModels::kMaxBones * 16], mHand[16], mLeftHand[16];
};
static std::atomic<bool> sNoteGrips{false};
static thread_local bool tGripFitted = false; // the hands of the body posed last are on their gun as fitted
static std::mutex sGripNotesLock;
static GripNotes sGripNotes;

static void NoteGrips(const PortModels3D::Model* pModel, const Instance& instance, const Pose& pose)
{
    const int gun = PortModels3D::FindWeapon(instance.mWeaponModel);
    if (gun < 0)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(sGripNotesLock);
    if (!tGripFitted)
    {
        return; // the hold is still being worked out
    }
    sGripNotes.mBody = pModel;
    sGripNotes.mGun = PortModels3D::Get(gun);
    sGripNotes.mWeapon = instance.mWeaponModel;
    sGripNotes.mBones = pose.mBoneCount;
    sGripNotes.mVr = instance.mOwnHands;
    memcpy(sGripNotes.mPose, pose.mBones, sizeof(float) * 16 * static_cast<size_t>(pose.mBoneCount));
    memcpy(sGripNotes.mHand, pose.mHand, sizeof(pose.mHand));
    memcpy(sGripNotes.mLeftHand, pose.mLeftHand, sizeof(pose.mLeftHand));
}

// Only for the tests: with `pose on` the player's body seen from outside is kept as it was posed, and WritePose writes what of it
// is drawn, with the gun in his hands: the faces of the groups `body`, `hand` and `gun` (tools/audit/gunclear.py).
struct PoseNotes
{
    const PortModels3D::Model* mBody = nullptr;
    Instance mInstance;
    Pose mPose;
};
static std::atomic<bool> sNotePose{false};
static std::mutex sPoseNotesLock;
static std::unique_ptr<PoseNotes> sPoseNotes;

static void NotePose(const PortModels3D::Model* pModel, const Instance& instance, const Pose& pose)
{
    std::lock_guard<std::mutex> lock(sPoseNotesLock);
    sPoseNotes.reset(new PoseNotes{pModel, instance, pose});
}

void WatchPose(bool on)
{
    std::lock_guard<std::mutex> lock(sPoseNotesLock);
    sPoseNotes.reset();
    sNotePose = on;
}

bool WritePose(const char* pPath)
{
    std::lock_guard<std::mutex> lock(sPoseNotesLock);
    FILE* pFile = sPoseNotes ? fopen(pPath, "w") : nullptr;
    if (!pFile)
    {
        return false;
    }
    const PoseNotes& n = *sPoseNotes;
    size_t base = 1;
    for (const PortModels3D::Mesh& mesh : n.mBody->mMeshes)
    {
        if (mesh.mMaterial < 0 || mesh.mJoints.size() < mesh.mPos.size() / 3 * 4)
        {
            continue;
        }
        const char* pName = n.mBody->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName;
        if (!PedWears(n.mInstance, PedPartOf(pName)))
        {
            continue;
        }
        const size_t count = mesh.mPos.size() / 3;
        std::vector<char> hand(count);
        for (size_t v = 0; v < count; v++)
        {
            const float* p = &mesh.mPos[v * 3];
            float at[3] = {}, sum = 0.0f, most = 0.0f;
            for (size_t w = 0; w < 4; w++)
            {
                const int b = mesh.mJoints[v * 4 + w];
                const float weight = mesh.mWeights[v * 4 + w];
                if (weight <= 0.0f || b < 0 || b >= n.mPose.mBoneCount)
                {
                    continue;
                }
                const float* m = &n.mPose.mBones[b * 16];
                for (int i = 0; i < 3; i++)
                {
                    at[i] += weight * (m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i]);
                }
                sum += weight;
                if (weight > most)
                {
                    most = weight;
                    hand[v] = (n.mBody->mJoints[static_cast<size_t>(b)].mPart & (kJointHand | kJointFinger)) != 0;
                }
            }
            sum = fmaxf(sum, 1e-6f);
            fprintf(pFile, "v %.5f %.5f %.5f\n", at[0] / sum, at[1] / sum, at[2] / sum);
        }
        for (int hands = 0; hands < 2; hands++)
        {
            fprintf(pFile, "g %s\nusemtl %s\n", hands ? "hand" : "body", pName);
            for (size_t i = 0; i + 2 < mesh.mIdx.size(); i += 3)
            {
                if ((hand[mesh.mIdx[i]] != 0) == (hands == 1))
                {
                    fprintf(pFile, "f %zu %zu %zu\n", base + mesh.mIdx[i], base + mesh.mIdx[i + 1], base + mesh.mIdx[i + 2]);
                }
            }
        }
        base += count;
    }
    const int gun = n.mInstance.mWeapon > 0.5f ? PortModels3D::FindWeapon(n.mInstance.mWeaponModel) : -1;
    const PortModels3D::Model* pGun = gun >= 0 ? PortModels3D::Get(gun) : nullptr;
    for (size_t k = 0; pGun && k < pGun->mMeshes.size(); k++)
    {
        const PortModels3D::Mesh& mesh = pGun->mMeshes[k];
        const float* m = n.mPose.mHand;
        fprintf(pFile, "g gun\nusemtl %s\n", mesh.mMaterial >= 0 ? pGun->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName : "gun");
        for (size_t v = 0; v + 2 < mesh.mPos.size(); v += 3)
        {
            const float* p = &mesh.mPos[v];
            fprintf(pFile, "v %.5f %.5f %.5f\n", m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
                    m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13], m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]);
        }
        for (size_t i = 0; i + 2 < mesh.mIdx.size(); i += 3)
        {
            fprintf(pFile, "f %zu %zu %zu\n", base + mesh.mIdx[i], base + mesh.mIdx[i + 1], base + mesh.mIdx[i + 2]);
        }
        base += mesh.mPos.size() / 3;
    }
    fclose(pFile);
    return true;
}

// Every hold is worked out anew (the tests' REG2_VR_*TUNE have changed). Between two frames only.
void RefitGrips()
{
    for (const std::unique_ptr<Fitted>& fit : sFits)
    {
        if (fit->mJob.valid())
        {
            fit->mJob.wait();
        }
    }
    sFits.clear();
    std::lock_guard<std::mutex> lock(sGripNotesLock);
    sGripNotes = GripNotes();
}

void WatchGrips(bool on)
{
    std::lock_guard<std::mutex> lock(sGripNotesLock);
    sGripNotes = GripNotes();
    sNoteGrips = on;
}

bool WriteGrips(const char* pPath)
{
    using namespace PortGripCheck;
    std::lock_guard<std::mutex> lock(sGripNotesLock);
    const GripNotes& n = sGripNotes;
    FILE* pFile = n.mBody && n.mGun ? fopen(pPath, "w") : nullptr;
    if (!pFile)
    {
        return false;
    }
    constexpr double kMillimetres = 4150.0;
    const Skin hands[2] = {ArmSkin(n.mBody, true, n.mPose, n.mBones), ArmSkin(n.mBody, false, n.mPose, n.mBones)};
    std::vector<Triangle> gun;
    for (int which = 0; which < (n.mWeapon == 10 ? 2 : 1); which++)
    {
        float m[16];
        memcpy(m, n.mHand, sizeof(m));
        if (which)
        {
            PairedHandMatrix(n.mLeftHand, m);
        }
        for (const PortModels3D::Mesh& mesh : n.mGun->mMeshes)
        {
            const auto point = [&](uint32_t v) {
                const float* p = &mesh.mPos[static_cast<size_t>(v) * 3];
                return V3{m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12], m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
                          m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]};
            };
            for (size_t i = 0; i + 2 < mesh.mIdx.size(); i += 3)
            {
                const Triangle t = {point(mesh.mIdx[i]), point(mesh.mIdx[i + 1]), point(mesh.mIdx[i + 2])};
                gun.push_back(which ? Triangle{t.a, t.c, t.b} : t); // the mirror image is inside out
            }
        }
    }
    constexpr size_t kSlices = 8;
    std::vector<std::future<std::vector<Triangle>>> slices;
    for (size_t i = 0; i < kSlices; i++)
    {
        slices.push_back(std::async(std::launch::async, [&, i] { return Outside(gun, hands, i, kSlices); }));
    }
    std::vector<Triangle> shell;
    for (std::future<std::vector<Triangle>>& slice : slices)
    {
        const std::vector<Triangle> part = slice.get();
        shell.insert(shell.end(), part.begin(), part.end());
    }
    const std::vector<Triangle> other[2] = {MeshOf(hands[1]), MeshOf(hands[0])};
    fprintf(pFile, "gun\t%d\t%s\t%zu\t%zu\n", n.mWeapon, n.mVr ? "vr" : "fp", gun.size(), shell.size());
    Depth depth[2][3][kParts];
    float gap[2][kParts], share[2][kParts];
    std::vector<std::future<void>> jobs;
    for (int side = 0; side < 2; side++)
    {
        jobs.push_back(std::async(std::launch::async, [&, side] { DepthOf(hands[side], gun, shell, depth[side][0]); }));
        jobs.push_back(std::async(std::launch::async, [&, side] { DepthOf(hands[side], other[side], other[side], depth[side][1]); }));
        jobs.push_back(std::async(std::launch::async, [&, side] { DepthOfOwn(hands[side], depth[side][2]); }));
        jobs.push_back(std::async(std::launch::async, [&, side] {
            std::vector<Triangle> around = shell;
            around.insert(around.end(), other[side].begin(), other[side].end());
            GapOf(hands[side], around, 0.008f, 0.0006f, gap[side], share[side]);
        }));
    }
    for (std::future<void>& job : jobs)
    {
        job.wait();
    }
    for (int side = 0; side < 2; side++)
    {
        const char* const pSide = side ? "R" : "L";
        static const char* const kIn[3] = {"gun", "hand", "own"};
        for (int k = 0; k < 3; k++)
        {
            for (int p = 0; p < kParts; p++)
            {
                const Depth& d = depth[side][k][p];
                fprintf(pFile, "in\t%s\t%s\t%s\t%d\t%d\t%.2f\t%.2f\n", pSide, NameOf(p), kIn[k], d.mPoints, d.mIn, static_cast<double>(d.mDeepest) * kMillimetres,
                        d.mIn ? d.mSum / d.mIn * kMillimetres : 0.0);
            }
        }
        for (int p = 0; p < kForeArm; p++)
        {
            fprintf(pFile, "gap\t%s\t%s\t%.2f\t%.3f\n", pSide, NameOf(p), static_cast<double>(gap[side][p]) * kMillimetres, static_cast<double>(share[side][p]));
        }
    }
    // Only the first finger belongs in the guard: how near the next one comes to the trigger.
    const V3 pull = V3{kWeaponFist[0], kWeaponFist[1], kWeaponFist[2]} + kTrigger * GripSize(n.mWeapon);
    const float* const m = n.mHand;
    const V3 trigger = {m[0] * pull.x + m[4] * pull.y + m[8] * pull.z + m[12], m[1] * pull.x + m[5] * pull.y + m[9] * pull.z + m[13],
                        m[2] * pull.x + m[6] * pull.y + m[10] * pull.z + m[14]};
    float reach[kParts + 1];
    std::fill(reach, reach + kParts + 1, 1.0f);
    for (size_t i = 0; i < hands[1].mPoint.size(); i++)
    {
        float& least = reach[hands[1].mPart[i]];
        least = fminf(least, Length(hands[1].mPoint[i] - trigger));
    }
    // Where the end of each thumb is beside the fist, and which way it goes: to the gun's left, ahead and up. Then how high the palm is,
    // and how much the forearm falls from there to the elbow (the sine).
    for (int side = 0; side < 2; side++)
    {
        V3 palm = {0.0f, 0.0f, 0.0f}, middle = palm, tip = palm, arm = palm;
        float palms = 0.0f, thumbs = 0.0f, arms = 0.0f, far_ = 0.0f;
        for (const int part : {static_cast<int>(kPalm), static_cast<int>(kThumb), static_cast<int>(kForeArm)})
        {
            V3& sum = part == kPalm ? palm : (part == kThumb ? middle : arm);
            float& count = part == kPalm ? palms : (part == kThumb ? thumbs : arms);
            for (size_t i = 0; i < hands[side].mPoint.size(); i++)
            {
                if (hands[side].mPart[i] == part)
                {
                    sum = sum + hands[side].mPoint[i];
                    count += 1.0f;
                }
            }
            sum = sum * (1.0f / fmaxf(count, 1.0f));
        }
        for (size_t i = 0; i < hands[side].mPoint.size(); i++)
        {
            const float away = Length(hands[side].mPoint[i] - palm);
            if (hands[side].mPart[i] == kThumb && away > far_)
            {
                far_ = away;
                tip = hands[side].mPoint[i];
            }
        }
        const V3 fist = {m[0] * kWeaponFist[0] + m[4] * kWeaponFist[1] + m[8] * kWeaponFist[2] + m[12],
                         m[1] * kWeaponFist[0] + m[5] * kWeaponFist[1] + m[9] * kWeaponFist[2] + m[13],
                         m[2] * kWeaponFist[0] + m[6] * kWeaponFist[1] + m[10] * kWeaponFist[2] + m[14]};
        const V3 way = PortVRArm::Unit(tip - middle), right = PortVRArm::Unit({m[0], m[1], m[2]}), back = PortVRArm::Unit({m[4], m[5], m[6]}), down = PortVRArm::Unit({m[8], m[9], m[10]});
        fprintf(pFile, "thumb\t%s\t%.2f\t%.2f\t%.2f\t%.3f\t%.3f\t%.3f\t%.2f\t%.3f\n", side ? "R" : "L", static_cast<double>(Dot(tip - fist, right)) * kMillimetres,
                -static_cast<double>(Dot(tip - fist, back)) * kMillimetres, -static_cast<double>(Dot(tip - fist, down)) * kMillimetres, static_cast<double>(Dot(way, right)),
                -static_cast<double>(Dot(way, back)), -static_cast<double>(Dot(way, down)), -static_cast<double>(Dot(palm - fist, down)) * kMillimetres,
                static_cast<double>(Dot(PortVRArm::Unit(arm - palm), down)));
    }
    // The left hand round a magazine or a front grip: how far the end of its thumb (the last 12 mm) is from the gun itself, and where
    // it is from the middle of what it holds: to the gun's left, ahead.
    {
        V3 palm = {0.0f, 0.0f, 0.0f};
        float count = 0.0f, far_ = 0.0f;
        for (size_t i = 0; i < hands[0].mPoint.size(); i++)
        {
            if (hands[0].mPart[i] == kPalm)
            {
                palm = palm + hands[0].mPoint[i];
                count += 1.0f;
            }
        }
        palm = palm * (1.0f / fmaxf(count, 1.0f));
        V3 tip = palm;
        for (size_t i = 0; i < hands[0].mPoint.size(); i++)
        {
            const float away = Length(hands[0].mPoint[i] - palm);
            if (hands[0].mPart[i] == kThumb && away > far_)
            {
                far_ = away;
                tip = hands[0].mPoint[i];
            }
        }
        Skin end;
        for (size_t i = 0; i < hands[0].mPoint.size(); i++)
        {
            if (hands[0].mPart[i] == kThumb && Length(hands[0].mPoint[i] - tip) < 12.0f / static_cast<float>(kMillimetres))
            {
                end.mPoint.push_back(hands[0].mPoint[i]);
                end.mPart.push_back(kThumb);
            }
        }
        float off[kParts], near_[kParts];
        GapOf(end, gun, 0.02f, 0.0006f, off, near_);
        const V3 held = {kWeaponFist[0], kWeaponFist[1] - 0.042f, kWeaponFist[2]};
        const V3 at = tip - V3{m[0] * held.x + m[4] * held.y + m[8] * held.z + m[12], m[1] * held.x + m[5] * held.y + m[9] * held.z + m[13],
                               m[2] * held.x + m[6] * held.y + m[10] * held.z + m[14]};
        fprintf(pFile, "wrap\t%.2f\t%.2f\t%.2f\n", static_cast<double>(off[kThumb]) * kMillimetres,
                static_cast<double>(Dot(at, PortVRArm::Unit({m[0], m[1], m[2]}))) * kMillimetres, -static_cast<double>(Dot(at, PortVRArm::Unit({m[4], m[5], m[6]}))) * kMillimetres);
    }
    fprintf(pFile, "trigger\t%.2f\t%.2f\n", static_cast<double>(reach[kIndex]) * kMillimetres, static_cast<double>(reach[kMiddle]) * kMillimetres);
    float global[PortVkModels::kMaxBones][16];
    for (int j = 0; j < n.mBones; j++)
    {
        float bind[16];
        RigidInverse(n.mBody->mJoints[static_cast<size_t>(j)].mInverseBind, bind);
        MatMultiply(&n.mPose[j * 16], bind, global[j]);
    }
    PortJoints::Body body;
    BodyJoints(n.mBody, n.mBones, global, &body);
    for (int side = 0; side < 2; side++)
    {
        float is[PortJoints::kMeasures];
        PortJoints::MeasureBody(body, side, is);
        for (int m = PortJoints::kArmRaise; m < PortJoints::kMeasures; m++)
        {
            const PortJoints::Range& range = PortJoints::RangeOf(m);
            fprintf(pFile, "joint\t%s\t%s\t%.1f\t%.0f\t%.0f\n", side ? "R" : "L", range.mName, static_cast<double>(is[m]), static_cast<double>(range.mLow),
                    static_cast<double>(range.mHigh));
        }
    }
    fclose(pFile);
    return true;
}
static int BuildBones(const PortModels3D::Model* pModel, float phase, float amp, float run, float jump, float vault,
                      float weapon, float weaponPrev, float weaponBlend, float attack, float punch, float recoil,
                      float smoke, float idle, float guard, float out[PortVkModels::kMaxBones * 16], float* pHandMatrix,
                      float* pLeftHandMatrix, const PedClipPlay& clip, float shock, float rest, float look,
                      int weaponType)
{
    const int count = static_cast<int>(pModel->mJoints.size());
    if (count <= 0)
    {
        return 0;
    }
    // The ped rig has 57 bones: 27 for the body (three spine joints, a two-joint neck, a hip and a thigh per leg, a
    // shoulder, a hand and a toe per limb) and 30 for the hands (three phalanges for each of the four fingers, the
    // thumb's metacarpal and two phalanges, per hand — tools/models/peds.py `_finger_bones`).
    const int limit = count < PortVkModels::kMaxBones ? count : PortVkModels::kMaxBones;
    // The vault mixes over the body by sin(pi*t): 0 as the feet leave the road and at the landing, 1 at the top.
    const float jumpT = jump < 0.0f ? 0.0f : (jump > 1.0f ? 1.0f : jump);
    const float vaultWeight = jump > 0.0f ? sinf(3.14159265f * jumpT) * vault : 0.0f;
    const float clipWeight = clip.mClip >= 0 && clip.mClip < PedClips::kClipCount ? clip.mWeight : 0.0f;
    const bool clipCross = clipWeight > 0.0f && clip.mFrom >= 0 && clip.mFrom < PedClips::kClipCount && clip.mMix < 1.0f;
    const bool clipLaid = clipWeight > 0.0f && clip.mOver >= 0 && clip.mOver < PedClips::kClipCount && clip.mOverMix > 0.0f;
    ClipKeys clipNow, clipFrom, clipOver;
    if (clipLaid)
    {
        clipOver.Read(clip.mOver, clip.mOverAt, clip.mOverMirror);
    }
    if (clipWeight > 0.0f)
    {
        clipNow.Read(clip.mClip, clip.mAt, clip.mMirror);
    }
    if (clipCross)
    {
        clipFrom.Read(clip.mFrom, clip.mFromAt, clip.mFromMirror);
    }
    // Turn 727: the pose values every joint of this body shares (and the two sides), computed once — see
    // JointPoseValues. The fighting set exists only while the body guards or punches.
    JointPoseValues resting[2];
    JointPoseValues fighting[2];
    JointPoseValues previous[2];
    // A weapon being drawn, holstered or swapped: the pose of the class the body carried is built beside the one
    // it is changing to, and the joints blend between them by `weaponBlend` (0 the old class .. 1 the new).
    const float blend = weaponBlend < 0.0f ? 0.0f : (weaponBlend > 1.0f ? 1.0f : weaponBlend);
    const bool blending = blend < 0.999f && weaponPrev != weapon;
    tLeg = LegsOf(pModel);
    for (int side = 0; side < 2; side++)
    {
        PrepareJointPose(side == 1, phase, amp, run, weapon, attack, -1.0f, recoil, smoke, idle, rest, look,
                         weaponType, &resting[side], side ? &resting[0] : nullptr);
        if (guard > 0.004f)
        {
            PrepareJointPose(side == 1, phase, amp, run, weapon, attack, punch < 0.0f ? 1.0f : punch, 0.0f,
                             smoke, idle, rest, look, weaponType, &fighting[side], side ? &fighting[0] : nullptr);
        }
        if (blending)
        {
            PrepareJointPose(side == 1, phase, amp, run, weaponPrev, attack, -1.0f, recoil, smoke, idle, rest,
                             look, weaponType, &previous[side], side ? &previous[0] : nullptr);
        }
    }
    // Turn 1161: before the player's own eyes the stride is the legs' alone. A run leant the trunk 14 degrees, which put the
    // open shoulder in the picture and the gun 8 cm nearer; the gun's motion is gun_swing.hpp's.
    const bool ownCarry = tPoseFirstPerson > 0.5f && !tOwnHands && weapon > 0.0f;
    JointPoseValues carried[2];
    float carriedSpine[16];
    if (ownCarry)
    {
        for (int side = 0; side < 2; side++)
        {
            PrepareJointPose(side == 1, phase, 0.0f, 0.0f, weapon, attack, -1.0f, recoil, smoke, idle, rest, look, weaponType,
                             &carried[side], side ? &carried[0] : nullptr);
            if (blending)
            {
                PrepareJointPose(side == 1, phase, 0.0f, 0.0f, weaponPrev, attack, -1.0f, recoil, smoke, idle, rest, look,
                                 weaponType, &previous[side], side ? &previous[0] : nullptr);
            }
        }
        // The waist takes the hips' turn and lean back out.
        float hips[16], level[16], spine[16], upright[16];
        JointPose(kJointPelvis, resting[0], hips);
        JointPose(kJointPelvis, carried[0], level);
        hips[12] = hips[13] = hips[14] = level[12] = level[13] = level[14] = 0.0f;
        JointPose(kJointSpine, carried[0], spine);
        MatMultiply(level, spine, upright);
        float back[16];
        RigidInverse(hips, back);
        MatMultiply(back, upright, carriedSpine);
    }
    // The gun in the hands: how far they are on it, and the left one's own share of a two-handed hold.
    GunHands gunHands;
    const float gunFree = clip.mClip == PedClips::kJump ? 0.0f : clipWeight;
    float leftHold = 0.0f;
    if (!clip.mHold)
    {
        // What is thrown leaves the hand at the end of the swing, not as it starts.
        const float off = guard > 0.004f ? guard * (resting[0].throwable > 0.5f ? SmoothStep01(0.30f, 0.44f, punch) : 1.0f) : 0.0f;
        FitGunHands(pModel, weapon, weaponType, attack, recoil, (1.0f - gunFree) * (blending ? blend : 1.0f) * (1.0f - off), &gunHands);
    }
    if (tPosed && !tPosed->mProne && !tOwnHands && resting[0].twoHanded > 0.5f && !clip.mHold)
    {
        const float port = ownCarry ? 0.0f : resting[1].port;
        const float lowered = resting[1].rest * (1.0f - attack) * (1.0f - port);
        leftHold = SmoothStep01(0.0f, 1.0f, (1.0f - lowered) * (1.0f - gunFree) * (blending ? blend : 1.0f));
        gunHands.mHand[0].mSupport = leftHold;
    }
    float global[PortVkModels::kMaxBones][16];
    bool done[PortVkModels::kMaxBones];
    for (int j = 0; j < limit; j++)
    {
        done[j] = false;
        MatIdentity(global[j]);
    }
    // (turn 1215: the joints stand parents first in our files, so one walk does them all; it went on to the 57th)
    for (int step = 0, left = limit; step < limit && left > 0; step++)
    {
        for (int j = 0; j < limit; j++)
        {
            if (done[j])
            {
                continue;
            }
            const int parent = pModel->mJoints[static_cast<size_t>(j)].mParent;
            if (parent >= 0 && parent < limit && !done[parent])
            {
                continue;
            }
            float anim[16];
            const unsigned int part = pModel->mJoints[static_cast<size_t>(j)].mPart;
            const bool jointLeft = (part & kJointLeft) != 0;
            const bool trunk = ownCarry && !IsLegJoint(part);
            JointAnim(part, trunk ? carried[jointLeft ? 1 : 0] : resting[jointLeft ? 1 : 0], fighting[jointLeft ? 1 : 0], guard, anim);
            if (trunk && (part & kJointSpine) && !(part & (kJointSpine2 | kJointSpine3))) // those two carry its mark as well
            {
                memcpy(anim, carriedSpine, sizeof(anim));
            }
            else if (blending && (trunk || !ownCarry))
            {
                float prev[16];
                float mixed[16];
                JointPose(part, previous[jointLeft ? 1 : 0], prev);
                MatBlend(prev, anim, blend, mixed);
                memcpy(anim, mixed, sizeof(anim));
            }
            float pose[16];
            float mixed[16];
            // Before the player's own eyes the trunk stays as well: the clip's twist threw the gun 17 cm across the picture.
            const bool ownTrunk = ownCarry && (!IsLegJoint(part) || (part & kJointPelvis));
            const bool heldArm = clip.mClip == PedClips::kJump && weapon > 0.0f && (IsArmJoint(part) || ownTrunk);
            const float share = heldArm ? 0.0f : clipWeight * (IsLegJoint(part) ? clip.mLegs : 1.0f);
            if (share > 0.0f && clipNow.Joint(part, pose))
            {
                float from[16];
                if (clipCross && clipFrom.Joint(part, from))
                {
                    MatBlend(from, pose, clip.mMix, mixed);
                    memcpy(pose, mixed, sizeof(pose));
                }
                if (clipLaid && clipOver.Joint(part, from))
                {
                    MatBlend(pose, from, clip.mOverMix, mixed);
                    memcpy(pose, mixed, sizeof(pose));
                }
                MatBlend(anim, pose, share, mixed);
                memcpy(anim, mixed, sizeof(anim));
            }
            if (clip.mHold && (part & kJointFinger))
            {
                FingerPose(part, -0.5f, jointLeft, pose);
                HeldHand rim = {};
                rim.mFit = WheelFit(pModel);
                rim.mFitShare = 1.0f;
                FitFinger(part, rim, jointLeft, pose);
                MatBlend(anim, pose, clip.mHoldMix, mixed);
                memcpy(anim, mixed, sizeof(anim));
            }
            // The fists' clip keys no fingers: the hands that strike are closed (they hung half open).
            if (clip.mClip == PedClips::kPunch && clipWeight > 0.0f &&
                (part & kJointFinger))
            {
                FingerPose(part, -1.0f, jointLeft, pose);
                MatBlend(anim, pose, clipWeight, mixed);
                memcpy(anim, mixed, sizeof(anim));
            }
            if (gunHands.mThrown && !jointLeft && (part & kJointFinger))
            {
                FitFinger(part, gunHands.mHand[1], false, anim);
            }
            if (gunHands.mOn && (part & kJointFinger))
            {
                FitFinger(part, gunHands.mHand[jointLeft ? 0 : 1], jointLeft, anim);
            }
            if (tOwnHands && (part & kJointFinger) && tOwnHands[jointLeft ? 0 : 1].mOn)
            {
                const int finger = part & kJointThumb ? 4 : (part & kJointIndex ? 0 : (part & kJointMiddle ? 1 : (part & kJointRing ? 2 : 3)));
                FingerPose(part, tOwnHands[jointLeft ? 0 : 1].mOpen[finger], jointLeft, anim);
                FitFinger(part, tOwnHands[jointLeft ? 0 : 1], jointLeft, anim);
            }
            if (shock > 0.01f)
            {
                ShockAnim(part, shock, phase, pose);
                MatMultiply(anim, pose, mixed);
                memcpy(anim, mixed, sizeof(anim));
            }
            if (tPosed && tPosed->mBody)
            {
                MotionAnim(part, tPosed->mMotion, jointLeft, weapon, resting[0].gunAim, 1.0f - clipWeight, anim);
            }
            // A gun stays in its hold over the car too: arms and fingers.
            const bool heldHand = weapon > 0.0f &&
                                  (IsArmJoint(part) || (part & kJointFinger));
            // Before the player's own eyes the trunk stays where it is (turn 1179): the lift and the lean put the eye inside the
            // shoulder and the collar. The eye itself goes up with the jump.
            const bool heldTrunk = tPoseFirstPerson > 0.5f && !tOwnHands &&
                                   ((part & kJointPelvis) || (!IsLegJoint(part) && !IsArmJoint(part) && !(part & kJointFinger)));
            if (vaultWeight > 0.0f && !heldHand && !heldTrunk)
            {
                VaultAnim(part, pose);
                MatBlend(anim, pose, vaultWeight, mixed);
                memcpy(anim, mixed, sizeof(anim));
            }
            float local[16];
            MatMultiply(pModel->mJoints[static_cast<size_t>(j)].mRest, anim, local);
            if (parent >= 0 && parent < limit)
            {
                MatMultiply(global[parent], local, global[j]);
            }
            else
            {
                memcpy(global[j], local, sizeof(local));
            }
            done[j] = true;
        }
    }
    if (tPosed && tPosed->mBody && !tPosed->mProne && clipWeight < 0.01f && jump <= 0.0f)
    {
        PlantFeet(pModel, limit, global, resting[0].still, resting[0].gunAim, tPosed->mMotion.mCrouch);
    }
    if (!tOwnHands && !clip.mHold && tPoseFirstPerson < 0.5f)
    {
        // A gun on its target stays on it, whatever the wrist says.
        const float loose = weapon > 0.5f ? 1.0f - resting[0].gunAim : 1.0f;
        for (int side = 0; side < 2; side++)
        {
            LiftCollar(pModel, limit, global, side == 0);
            SeatShoulder(pModel, limit, global, side == 0);
            EaseWrist(pModel, limit, global, side == 0, loose);
        }
    }
    tGripFitted = gunHands.mOn || tOwnHands;
    gunHands.mHangs = resting[0].rest * (1.0f - attack) * (1.0f - resting[0].port);
    if (gunHands.mOn)
    {
        HandToGun(pModel, limit, global, false, &gunHands);
        if (gunHands.mPaired)
        {
            HandToGun(pModel, limit, global, true, &gunHands);
        }
    }
    if (leftHold > 0.001f)
    {
        float onGun[16];
        const bool fitted = LeftOnGun(pModel, limit, global, gunHands, onGun);
        SupportHand(pModel, limit, global, resting[1].pistol ? 0 : (weaponType == 2 ? 2 : 1), attack, leftHold, nullptr, fitted ? onGun : nullptr);
    }
    if (clip.mHold)
    {
        HoldWheel(pModel, clip, limit, global);
    }
    if (clip.mReach > 0.0f && clipWeight > 0.0f)
    {
        ReachFor(pModel, clip, limit, global);
    }
    if (!tOwnHands && !clip.mHold && tPoseFirstPerson < 0.5f)
    {
        for (int side = 0; side < 2; side++)
        {
            AlignElbow(pModel, limit, global, side == 0);
        }
    }
    if (tPosed && tPosed->mBody)
    {
        PoseDoll(pModel, limit, global);
    }
    for (int side = 0; side < 2; side++)
    {
        EaseAnkle(pModel, limit, global, side == 0);
    }
    if (tOwnHands)
    {
        if (sOwnBody.mPlace)
        {
            KeepNeck(pModel, limit, global);
        }
        PlaceHands(pModel, tOwnHands, limit, global);
        if (tOwnHands[0].mOn && tOwnHands[0].mSupport > 0.01f && weapon > 0.5f)
        {
            SupportHand(pModel, limit, global, weaponType == 0 ? 0 : (weaponType == 2 ? 2 : 1), 1.0f, tOwnHands[0].mSupport, &tOwnHands[1]);
        }
    }
    if (sNoteJoints.load(std::memory_order_relaxed) && tPosed)
    {
        NoteJoints(pModel, limit, global, clip, clipWeight, weapon, weaponType, tPosed->mBody && tPosed->mBody->mDoll.mOn,
                   tPoseFirstPerson > 0.5f || tOwnHands, resting[0].gunAim);
    }
    for (int j = 0; j < limit; j++)
    {
        MatMultiply(global[j], pModel->mJoints[static_cast<size_t>(j)].mInverseBind, &out[j * 16]);
    }
    // (The gilet's armhole was cut and weighted for a collar bone that stays: build_ped.py, seat_armholes.)
    if (tPoseFirstPerson < 0.5f && !(tPosed && (tPosed->mOutfit & kPedGilet)))
    {
        HalfwayShoulder(pModel, limit, global, true, out);
        HalfwayShoulder(pModel, limit, global, false, out);
    }
    if (pHandMatrix)
    {
        // The right hand's own matrix, rest model space to posed model space: a weapon authored in the rest pose
        // goes through the same matrix as the hand's own vertices, so it sits in the fist and moves with it.
        int hand = -1;
        for (int j = 0; j < limit; j++)
        {
            if (pModel->mJoints[static_cast<size_t>(j)].mPart & kJointRightHand)
            {
                hand = j;
                break;
            }
        }
        memcpy(pHandMatrix, &out[(hand >= 0 ? hand : 0) * 16], sizeof(float) * 16);
        if (hand >= 0 && tOwnHands && tOwnHands[1].mFit && tOwnHands[1].mFit->mKind == kFitFist)
        {
            FitAttach(*tOwnHands[1].mFit, global[hand], false, pHandMatrix);
        }
        else if (hand >= 0 && gunHands.mOn)
        {
            GunMatrix(gunHands, global[hand], false, pHandMatrix);
        }
        else if (hand >= 0 && gunHands.mThrown)
        {
            FitAttach(*gunHands.mThrown, global[hand], false, pHandMatrix);
        }
        else if (hand >= 0)
        {
            WeaponIntoHand(pModel, hand, pHandMatrix);
        }
    }
    if (pLeftHandMatrix)
    {
        // The left hand's matrix: the paired pistols (weapon_type 10) put the same model in both fists, the left
        // one mirrored about the body's centre line (the gun is authored for the right hand).
        int hand = -1;
        for (int j = 0; j < limit; j++)
        {
            if (pModel->mJoints[static_cast<size_t>(j)].mPart & kJointLeftHand)
            {
                hand = j;
                break;
            }
        }
        if (hand >= 0)
        {
            memcpy(pLeftHandMatrix, &out[hand * 16], sizeof(float) * 16);
            WeaponIntoHand(pModel, hand, pLeftHandMatrix);
            if (tOwnHands && tOwnHands[0].mFit && tOwnHands[0].mFit->mKind == kFitFist)
            {
                float mirrored[16];
                FitAttach(*tOwnHands[0].mFit, global[hand], true, mirrored);
                PairedHandMatrix(mirrored, pLeftHandMatrix); // who draws it turns it over once more
            }
            else if (gunHands.mOn && gunHands.mPaired)
            {
                GunMatrix(gunHands, global[hand], true, pLeftHandMatrix);
            }
        }
        else
        {
            memcpy(pLeftHandMatrix, pHandMatrix ? pHandMatrix : &out[0], sizeof(float) * 16);
        }
    }
    return limit;
}

// The figures of a street: how much wider and deeper than the model file the trunk of a body is, and how much thicker its limbs.
// There are two bodies in the files, a man's and a woman's (tools/models/blender/bodymesh.py); these are made of them here. Only
// the girth of the bones changes, in the rest pose, the trunk's about a line behind the spine (kBuildBack: a belly grows forwards)
// and a limb's about its own bone, so the hands and whatever they hold stay where the pose put them. The amounts are small on
// purpose: from above the body still has to fill the outline of its sprite, which is the same for every look.
struct Physique
{
    float mPelvis[2], mBelly[2], mChest[2]; // across, front to back
    float mArm, mThigh, mCalf;
};
static const Physique kPhysiques[kPhysiqueCount] = {
    {{1.00f, 1.00f}, {1.00f, 1.00f}, {1.00f, 1.00f}, 1.00f, 1.00f, 1.00f}, // the file's own
    {{0.95f, 0.93f}, {0.93f, 0.90f}, {0.95f, 0.91f}, 0.90f, 0.90f, 0.92f}, // lean
    {{1.00f, 1.01f}, {0.97f, 0.98f}, {1.05f, 1.07f}, 1.12f, 1.05f, 1.05f}, // athletic
    {{1.04f, 1.07f}, {1.07f, 1.13f}, {1.05f, 1.09f}, 1.08f, 1.05f, 1.05f}, // stocky
    {{1.08f, 1.14f}, {1.15f, 1.32f}, {1.07f, 1.15f}, 1.13f, 1.09f, 1.08f}, // heavy
};
// The looks whose concept art gives them a build: the rednecks with a belly, the Krishnas massive.
struct LookPhysique
{
    unsigned int mLook; // the outfit bit that names the look
    Physique mPhysique;
};
static const LookPhysique kLookPhysiques[] = {
    {kPedPlaid, {{1.05f, 1.12f}, {1.13f, 1.32f}, {1.05f, 1.12f}, 1.06f, 1.03f, 1.03f}},
    {kPedKrishna, {{1.05f, 1.08f}, {1.08f, 1.14f}, {1.09f, 1.14f}, 1.08f, 1.05f, 1.05f}},
};
static const float kBuildBack = 0.018f;

// The CLASSIC hero's head (face 8) is a broad and heavy one: wider, deeper and a little lower than the skull all the others share.
// His face and his hair are made for it (build_ped.py), but the cranium, the ears and the eyes are everybody's.
static const int kClassicFace = 8;
static const float kClassicHead[3] = {1.12f, 0.955f, 1.05f}; // across, up, front to back

static void ShapeHead(const PortModels3D::Model* pModel, int count, float* pBones)
{
    for (int j = 0; j < count; j++)
    {
        const PortModels3D::Joint& joint = pModel->mJoints[static_cast<size_t>(j)];
        if ((joint.mPart & kJointHead) == 0u)
        {
            continue;
        }
        float* pM = &pBones[j * 16];
        for (int i = 0; i < 3; i++)
        {
            // about the joint at the top of the neck, so the chin stays on the collar
            for (int axis = 0; axis < 3; axis++)
            {
                pM[12 + i] += pM[axis * 4 + i] * -joint.mInverseBind[12 + axis] * (1.0f - kClassicHead[axis]);
            }
            for (int axis = 0; axis < 3; axis++)
            {
                pM[axis * 4 + i] *= kClassicHead[axis];
            }
        }
    }
}

static void ShapeBody(const PortModels3D::Model* pModel, int physique, unsigned int outfit, int count, float* pBones)
{
    const Physique* pBuild = physique > 0 && physique < kPhysiqueCount ? &kPhysiques[physique] : nullptr;
    for (const LookPhysique& build : kLookPhysiques)
    {
        pBuild = (outfit & build.mLook) != 0u ? &build.mPhysique : pBuild;
    }
    if (!pBuild)
    {
        return;
    }
    for (int j = 0; j < count; j++)
    {
        const PortModels3D::Joint& joint = pModel->mJoints[static_cast<size_t>(j)];
        const unsigned int part = joint.mPart;
        float grow[2] = {1.0f, 1.0f}, about[2] = {0.0f, kBuildBack};
        if (part & (kJointPelvis | kJointSpine | kJointSpine2 | kJointSpine3 | kJointChest))
        {
            const float* pGrow = part & kJointPelvis ? pBuild->mPelvis : (part & kJointChest ? pBuild->mChest : pBuild->mBelly);
            grow[0] = pGrow[0];
            grow[1] = pGrow[1];
        }
        else if (part & (kJointUpperArm | kJointForeArm | kJointThigh | kJointCalf))
        {
            grow[0] = grow[1] = part & kJointThigh ? pBuild->mThigh : (part & kJointCalf ? pBuild->mCalf : pBuild->mArm);
            about[0] = -joint.mInverseBind[12];
            about[1] = -joint.mInverseBind[14];
        }
        if (grow[0] == 1.0f && grow[1] == 1.0f)
        {
            continue;
        }
        // The bone's matrix times (scale about the line), column by column.
        float* pM = &pBones[j * 16];
        for (int i = 0; i < 3; i++)
        {
            pM[12 + i] += pM[i] * about[0] * (1.0f - grow[0]) + pM[8 + i] * about[1] * (1.0f - grow[1]);
            pM[i] *= grow[0];
            pM[8 + i] *= grow[1];
        }
    }
}

// The band over which a body close to the eye fades out of the way: nothing is drawn inside the inner edge, and the
// body is fully there again under half a cell away (the player's own model is what the boom pushes through).
static const float kNearFadeStart = 0.12f;
static const float kNearFadeEnd = 0.45f;
// The same for a vehicle, from its bodywork: a coach that stops behind the player's car has the camera inside it long
// before its middle is near.
static const float kVehicleFadeEnd = 0.16f;

// How far the eye is from the box around a model, 0 inside it.
static float BoxDistance(const GpuModel& gpu, const Instance& instance, const PortPass3D::Vec3& eye)
{
    const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
    const float dx = eye.mX - instance.mX, dy = eye.mY - instance.mY;
    const float local[3] = {dx * c - dy * s, dx * s + dy * c, eye.mZ - instance.mZ};
    float sum = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        const float out = fabsf(local[i] - gpu.mCenter[i] * instance.mScale) - gpu.mHalf[i] * instance.mScale;
        sum += out > 0.0f ? out * out : 0.0f;
    }
    return sqrtf(sum);
}

// The far range of every model, one rule for all of them: a body is drawn wherever the game handed its sprite to the
// pass. The game's sprite range reaches across the district (bodies 200 cells off come through), but the model pass
// used to cut every car and pedestrian off at the top-down view's own 10.6-cell edge with a fade — they vanished a
// few car lengths ahead while the trees and the crane mast stood at the end of the street. There is no far fade now:
// the far plane and the frustum are what bounds the view, like the level's own tiles.

#if defined(REG2_VK3D)
namespace
{
// Which light pass the renderer is in: -1 the colour pass, 0 the far sun map, 1 the near sun map, 2 + slot a lamp
// tile (the Vulkan V3 depth passes' casters are captured from these).
int CurrentLightPass()
{
    if (PortPass3D::ReflectionPass())
    {
        return -2;
    }
    if (PortPass3D::ShadowPass())
    {
        return PortPass3D::ShadowNearPass() ? 1 : 0;
    }
    if (PortPass3D::LampShadowPass())
    {
        return 2 + PortPass3D::LampShadowPassSlot();
    }
    return -1;
}

// V2 of docs-3d/VULKAN-3D.md: snapshot one model draw for the Vulkan model pass. Everything the GL program has is
// read back from the program itself (so the Vulkan pass sees the same material colour, bones, door hinge, plan
// rectangle… the GL path computed) and the five texture units' bound ids are looked up in the registry.
unsigned int sCapturePoseKey; // PoseKey of the body whose meshes Draw() is at
void CaptureModelDraw(const GLFuncs& gl, int model, int mesh, int indexCount, int firstIndex = 0)
{
    // REG2_3D_VKCAPDBG: how much of the capture is the driver round trips (the uniform readbacks and the texture
    // binding queries) — the frame path's GL capture loop is the frame's biggest cost on Windows (turn 332).
    static const bool sCapDbg = getenv("REG2_3D_VKCAPDBG") != nullptr;
    const auto captureStart = std::chrono::steady_clock::now();
    PortVkModels::Draw draw;
    // Turn 670: only the 19 uniform rows are zeroed here (the columns nobody sets read as zero, as the whole-struct
    // memset this used to do gave them) — the 3 KB of bones left the struct for PortVkModels' bone list, and a draw
    // that is not skinned reads none of them.
    memset(&draw.mRows[0][0], 0, sizeof(draw.mRows));
    draw.mBoneIndex = -1;
    draw.mPass = CurrentLightPass();
    draw.mModel = model;
    draw.mMesh = mesh;
    draw.mIndexCount = indexCount;
    draw.mFirstIndex = firstIndex;
    draw.mPoseKey = sCapturePoseKey;
    // The values the wrappers kept as the draw loop set them; the block is zero where nobody set one.
    auto read = [&](GLint loc, int count, float* pDst) {
        if (loc >= 0 && static_cast<size_t>(loc) < sUniformValues.size())
        {
            memcpy(pDst, sUniformValues[static_cast<size_t>(loc)].mValues, sizeof(float) * static_cast<size_t>(count));
        }
    };
    float* pRows = &draw.mRows[0][0];
    read(uOffset, 3, pRows + 0 * 4 + 0);
    read(uScale, 1, pRows + 0 * 4 + 3);
    read(uAngle, 1, pRows + 1 * 4 + 0);
    read(uProne, 1, pRows + 1 * 4 + 1);
    read(uShadowPass, 1, pRows + 1 * 4 + 2);
    read(uShadowPush, 1, pRows + 1 * 4 + 3);
    read(uTilt, 2, pRows + 2 * 4 + 0);
    read(uDoorLift, 1, pRows + 2 * 4 + 2);
    read(uSkinned, 1, pRows + 2 * 4 + 3);
    read(uAttach, 1, pRows + 3 * 4 + 0);
    read(uDoorAngle, 1, pRows + 3 * 4 + 1);
    read(uTurretAngle, 1, pRows + 3 * 4 + 2);
    read(uFade, 1, pRows + 3 * 4 + 3);
    read(uDent, 4, pRows + 4 * 4 + 0);
    read(uPlanSize, 3, pRows + 5 * 4 + 0);
    read(uPlanPaint, 1, pRows + 5 * 4 + 3);
    read(uDoorHinge, 2, pRows + 6 * 4 + 0);
    read(uTurretPivot, 2, pRows + 6 * 4 + 2);
    read(uDoorSlide, 1, pRows + 11 * 4 + 3);
    read(uColour, 3, pRows + 7 * 4 + 0);
    read(uCrack, 1, pRows + 7 * 4 + 3);
    read(uHasTexture, 1, pRows + 8 * 4 + 0);
    read(uPlanTex, 1, pRows + 8 * 4 + 1);
    read(uDamage, 1, pRows + 8 * 4 + 2);
    read(uLampBroken, 1, pRows + 8 * 4 + 3);
    read(uWreck, 1, pRows + 9 * 4 + 0);
    read(uGlass, 1, pRows + 9 * 4 + 1);
    read(uSelfLit, 1, pRows + 9 * 4 + 2);
    read(uMetal, 1, pRows + 9 * 4 + 3);
    read(uGrime, 1, pRows + 10 * 4 + 0);
    read(uCloth, 1, pRows + 10 * 4 + 1);
    read(uGlow, 1, pRows + 10 * 4 + 2);
    read(uSpecStrength, 1, pRows + 10 * 4 + 3);
    read(uShininess, 1, pRows + 11 * 4 + 0);
    read(uBumper, 1, pRows + 11 * 4 + 1);
    read(uRimOn, 1, pRows + 11 * 4 + 2);
    read(uGlowColour, 3, pRows + 12 * 4 + 0);
    read(uPaint, 3, pRows + 13 * 4 + 0);
    read(uSeed, 1, pRows + 13 * 4 + 3);
    read(uPlanRect, 4, pRows + 14 * 4 + 0);
    read(uPlanTexel, 2, pRows + 15 * 4 + 0);
    read(uSkyOpen, 2, pRows + 15 * 4 + 2);
    read(uSkylineA, 4, pRows + 17 * 4 + 0);
    read(uSkylineB, 4, pRows + 18 * 4 + 0);
    read(uRimBand, 3, pRows + 16 * 4 + 0);
    read(uMatKind, 1, pRows + 16 * 4 + 3);
    // Turn 670: the bone matrices are read only for a skinned draw (a walking body; uSkinned is row 2 col 3). A
    // rigid draw — a car, a prop, a tree — leaves them out: three kilobytes a draw that the shader never samples
    // (models.vert.glsl reads uBones only under uSkinned > 0.5), which was most of what the capture walk copied.
    if (pRows[2 * 4 + 3] > 0.5f)
    {
        // Turn 717: the pose has not moved since the last skinned capture of this frame (the same body's next mesh,
        // or the same body in another pass) — its bone block is reused instead of copied out of the tracked
        // uniforms and appended again.
        static unsigned int sLastSerial;
        static unsigned int sLastFrame;
        static int sLastIndex = -1;
        const unsigned int frame = PortVkModels::FrameSerial();
        if (sLastIndex >= 0 && sLastFrame == frame && sLastSerial == sBoneSerial)
        {
            draw.mBoneIndex = sLastIndex;
        }
        else
        {
            float bones[PortVkModels::kMaxBones * 16] = {};
            for (int b = 0; b < PortVkModels::kMaxBones; b++)
            {
                read(uBoneLocs[b], 16, &bones[b * 16]);
            }
            draw.mBoneIndex = PortVkModels::AddDrawBones(bones);
            sLastIndex = draw.mBoneIndex;
            sLastSerial = sBoneSerial;
            sLastFrame = frame;
        }
    }
    read(uAttachMatrix, 16, draw.mAttachMatrix);
    // The texture units the model program samples: 0 = sheet or plan sprite, 2 = rim strip, 3 = end strip,
    // 10 = class map, 11 = detail — from the bindings ModelBindTexture tracked as the draw loop made them (turn 335;
    // the six glGetIntegerv queries and six unit switches a draw are gone).
    static const int sUnits[PortVkModels::kTextureSlots] = {0, 2, 3, 10, 11};
    for (int i = 0; i < PortVkModels::kTextureSlots; i++)
    {
        draw.mTextures[i] = PortVkModels::FindTexture(sModelTexBinding[sUnits[i]]);
    }
    PortVkModels::AddDraw(draw);
    if (sCapDbg)
    {
        static unsigned int sSerial = ~0u;
        static int sDraws = 0;
        static double sMs = 0.0;
        const unsigned int serial = PortVkModels::FrameSerial();
        if (serial != sSerial)
        {
            if (sDraws > 0)
            {
                fprintf(stderr, "[vkcapture] frame %u: %d draws, %.2f ms in the capture\n", sSerial, sDraws, sMs);
            }
            sSerial = serial;
            sDraws = 0;
            sMs = 0.0;
        }
        sDraws++;
        sMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - captureStart).count();
    }
}

// The same for one sprite-program quad: its vertex-stage values, the fragment-stage tint/emissive/soft and the blend
// and depth state of the draw (alpha or additive, depth write, depth test).
void CaptureSpriteDraw(unsigned int texture, float cx, float cy, float cz, float width, float height, float angle,
                       bool flat, float emissive, float soft, float lift, float plain, const float* pTint, int blend,
                       int depthWrite, int depthTest, float softFx = 0.0f, float depthZ = 0.0f, float unlit = 0.0f,
                       int firstVert = 0, int numVerts = 6)
{
    PortVkModels::SpriteDraw draw;
    memset(&draw, 0, sizeof(draw));
    draw.mPass = CurrentLightPass();
    draw.mTexture = PortVkModels::FindTexture(texture);
    draw.mCentre[0] = cx;
    draw.mCentre[1] = cy;
    draw.mCentre[2] = cz;
    draw.mSize[0] = width;
    draw.mSize[1] = height;
    draw.mAngle = angle;
    draw.mFlat = flat ? 1.0f : 0.0f;
    draw.mEmissive = emissive;
    draw.mSoft = soft;
    draw.mLift = lift;
    draw.mPlain = plain;
    for (int i = 0; i < 4; i++)
    {
        draw.mTint[i] = pTint[i];
    }
    draw.mBlend = blend;
    draw.mDepthWrite = depthWrite;
    draw.mDepthTest = depthTest;
    draw.mSoftFx = softFx;
    draw.mDepthZ = depthZ;
    draw.mUnlit = unlit;
    draw.mFirstVert = firstVert;
    draw.mNumVerts = numVerts;
    PortVkModels::AddSpriteDraw(draw);
}
} // namespace
#endif

// The hand with the gun as the eye sees it: the chest and the shoulders rock it by 14 cm in a run, and the pose moves on in the
// game's own steps, which shows at arm's length. The rocking is taken out (gun_swing.hpp has its own) and the steps are smoothed; a shot's kick
// and a change of weapon come through whole. `off` is what the body is moved by (MakePose), in the level's axes.
static void SteadyHand(const Instance& instance, const float handMatrix[16], float inv, const PortPass3D::Camera& camera, float off[3],
                       float* pNod)
{
    static float sMean[4], sShown[4], sStill[4]; // sStill: as he stood last, where a run is to leave it (it leant the gun 8 cm into the eye)
    static float sKnown = 0.0f;
    static Uint64 sLast;
    static int sWeapon = -2;
    const Uint64 now = SDL_GetTicksNS();
    const float dt = static_cast<float>(static_cast<double>(now - sLast) * 1e-9);
    sLast = now;
    const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
    const float x = handMatrix[12] / inv, y = -handMatrix[14] / inv, z = handMatrix[13] / inv;
    // From the eye, in the view's level axes: to the right, ahead, up.
    const float level[2] = {x * c + y * s - sEyeHead[0], -x * s + y * c - sEyeHead[1]};
    const float wide = fmaxf(sqrtf(camera.mRight.mX * camera.mRight.mX + camera.mRight.mY * camera.mRight.mY), 1e-3f);
    const float rx = camera.mRight.mX / wide, ry = camera.mRight.mY / wide;
    // Last the way the hand points, up or down (radians).
    const float hand[4] = {level[0] * rx + level[1] * ry, -level[0] * ry + level[1] * rx, z - sEyeHead[2], atan2f(-handMatrix[5], handMatrix[6])};
    if (dt > 0.15f || sWeapon != instance.mWeaponModel)
    {
        memcpy(sMean, hand, sizeof(sMean));
        memcpy(sShown, hand, sizeof(sShown));
        sKnown = sWeapon == instance.mWeaponModel ? sKnown : 0.0f;
        sWeapon = instance.mWeaponModel;
    }
    const float kick = fminf(fabsf(instance.mRecoil) * 4.0f, 1.0f);
    const float change = instance.mWeaponBlend < 1.0f ? 1.0f : 0.0f;
    const float free = fmaxf(kick, change);
    const float rock = 1.0f - fminf(instance.mWalkSwing, 1.0f) * (1.0f - free);
    const float slow = 1.0f - expf(-dt / 0.35f), quick = 1.0f - expf(-dt / (0.002f + 0.040f * (1.0f - free)));
    float moved[4];
    const float walks = fminf(instance.mWalkSwing, 1.0f);
    const bool stands = walks < 0.03f && free < 0.05f && instance.mSights <= 0.0f;
    sKnown = stands ? fminf(sKnown + dt / 0.35f, 1.0f) : sKnown;
    for (int i = 0; i < 4; i++)
    {
        sMean[i] += (hand[i] - sMean[i]) * slow;
        sStill[i] = stands ? sMean[i] : sStill[i];
        const float mean = sMean[i] + (sStill[i] - sMean[i]) * 0.75f * walks * (1.0f - free) * sKnown;
        sShown[i] += (mean + (hand[i] - sMean[i]) * rock - sShown[i]) * quick;
        moved[i] = fmaxf(i < 3 ? -0.04f : -0.15f, fminf(i < 3 ? 0.04f : 0.15f, sShown[i] - hand[i]));
    }
    off[0] += moved[0] * rx - moved[1] * ry;
    off[1] += moved[0] * ry + moved[1] * rx;
    off[2] += moved[2];
    *pNod = moved[3];
}

// Where the gun in a hand is, from the matrix it is drawn with: its axes without the scale, its fist's place. The left one of
// the paired pistols is a mirror image, its fist on the other side.
static void HeldGunAt(const float hand[16], bool left, float out[16])
{
    MatIdentity(out);
    for (int i = 0; i < 3; i++)
    {
        out[12 + i] = hand[i] * (left ? -kWeaponFist[0] : kWeaponFist[0]) + hand[4 + i] * kWeaponFist[1] + hand[8 + i] * kWeaponFist[2] +
                      hand[12 + i];
        for (int col = 0; col < 3; col++)
        {
            const float* v = hand + col * 4;
            out[col * 4 + i] = v[i] / fmaxf(sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), 1e-6f);
        }
    }
}

// A posed arm of the first-person body moved by `by`: the hand, what it holds and the forearm swing, the trunk stays. Turned as one
// piece, a run lifted the open shoulder into the picture. The upper arm reaches from the shoulder that stays to the elbow that moved.
static void MoveArm(const PortModels3D::Model* pModel, Pose& pose, bool left, const float by[16])
{
    float reach[16];
    MatIdentity(reach);
    const int upper = JointOf(pModel, kJointUpperArm, left, pose.mBoneCount);
    const int fore = JointOf(pModel, kJointForeArm, left, pose.mBoneCount);
    if (upper >= 0 && fore >= 0)
    {
        float rest[16], shoulder[16], elbow[16], moved[16];
        RigidInverse(pModel->mJoints[static_cast<size_t>(upper)].mInverseBind, rest);
        MatMultiply(&pose.mBones[upper * 16], rest, shoulder);
        RigidInverse(pModel->mJoints[static_cast<size_t>(fore)].mInverseBind, rest);
        MatMultiply(&pose.mBones[fore * 16], rest, elbow);
        MatMultiply(by, elbow, moved);
        const float arm[3] = {elbow[12] - shoulder[12], elbow[13] - shoulder[13], elbow[14] - shoulder[14]};
        const float size = fmaxf(arm[0] * arm[0] + arm[1] * arm[1] + arm[2] * arm[2], 1e-6f);
        for (int row = 0; row < 3; row++)
        {
            const float step = (moved[12 + row] - elbow[12 + row]) / size;
            for (int col = 0; col < 3; col++)
            {
                reach[col * 4 + row] += step * arm[col];
                reach[12 + row] -= step * arm[col] * shoulder[12 + col];
            }
        }
    }
    for (int j = 0; j <= pose.mBoneCount; j++)
    {
        const unsigned int part = j < pose.mBoneCount ? pModel->mJoints[static_cast<size_t>(j)].mPart
                                                      : static_cast<unsigned int>(kJointHand) | (left ? kJointLeft : 0u);
        const bool swings = (part & kJointForeArm) || (part & kJointHand) || (part & kJointFinger);
        if ((!swings && !(part & kJointUpperArm)) || ((part & kJointLeft) != 0) != left)
        {
            continue;
        }
        float* pM = j < pose.mBoneCount ? &pose.mBones[j * 16] : (left ? pose.mLeftHand : pose.mHand);
        float before[16];
        memcpy(before, pM, sizeof(before));
        MatMultiply(swings ? by : reach, before, pM);
    }
}

// The joints of a body for this frame, worked out in the first pass that needs them (Instance::mPose).
static void MakePose(const Instance& instance, const PortModels3D::Model* pModel)
{
    // The gait comes from the caller, which knows how far the body moved this frame: a body standing still
    // keeps its legs under it, and one walking swings them with the distance it covered. The old cycle ran
    // on a clock for every body on screen, walking or not, and at a rate that had the legs windmilling.
    instance.mPose = static_cast<int>(sPoses.size());
    Pose& pose = sPoses.emplace_back();
    tPoseFirstPerson = instance.mFirstPerson ? 1.0f : 0.0f;
    tPoseAimPitch = instance.mAimPitch;
    HeldHand ownHands[2];
    if (instance.mOwnHands)
    {
        OwnHandsOf(instance, pModel, ownHands);
        tOwnHands = ownHands;
    }
    tPosed = &instance;
    pose.mBoneCount = BuildBones(pModel, instance.mWalkPhase, instance.mWalkSwing, instance.mWalkRun,
                                 instance.mJump, instance.mVault, instance.mWeapon, instance.mWeaponPrev,
                                 instance.mWeaponBlend, instance.mAttack,
                                 instance.mPunch, instance.mRecoil, instance.mSmoke, instance.mIdle,
                                 instance.mGuard, pose.mBones, pose.mHand, pose.mLeftHand, instance.mClip,
                                 instance.mShock, instance.mRest,
                                 instance.mLook, instance.mWeaponModel);
    if (sNoteGrips.load(std::memory_order_relaxed) && (instance.mFirstPerson || instance.mOwnHands) && instance.mWeapon > 0.5f)
    {
        NoteGrips(pModel, instance, pose);
    }
    if (sNotePose.load(std::memory_order_relaxed) &&
        (instance.mRest > 0.5f || (instance.mWeapon < 0.5f && (instance.mOutfit & kPedGilet))) && !instance.mFirstPerson && !instance.mOwnHands)
    {
        NotePose(pModel, instance, pose);
    }
    if (!instance.mNoHead && !instance.mOwnHands)
    {
        ShapeBody(pModel, instance.mPhysique, instance.mOutfit, pose.mBoneCount, pose.mBones);
        if (instance.mFace == kClassicFace)
        {
            ShapeHead(pModel, pose.mBoneCount, pose.mBones);
        }
    }
    tPoseFirstPerson = 0.0f;
    tPoseAimPitch = 0.0f;
    tOwnHands = nullptr;
    tPosed = nullptr;
    if (instance.mNoHead)
    {
        // The first-person body: where its eyes are in this pose, from the body's own place (EyeHeadOffset).
        // The rest pose's eye point through the head joint's matrix, then the instance's turn as the muzzle's.
        for (int j = 0; j < pose.mBoneCount; j++)
        {
            const char* pName = pModel->mJoints[static_cast<size_t>(j)].mName;
            if (pName && strcmp(pName, "Head") == 0)
            {
                const float* pM = &pose.mBones[j * 16];
                const float rest[3] = {0.0f, 0.385f, 0.0f};
                const float px = pM[0] * rest[0] + pM[4] * rest[1] + pM[8] * rest[2] + pM[12];
                const float py = pM[1] * rest[0] + pM[5] * rest[1] + pM[9] * rest[2] + pM[13];
                const float pz = pM[2] * rest[0] + pM[6] * rest[1] + pM[10] * rest[2] + pM[14];
                const float sx = px * instance.mScale, sy = -pz * instance.mScale, sz = py * instance.mScale;
                const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
                sEyeHead[0] = sx * c + sy * s;
                sEyeHead[1] = -sx * s + sy * c;
                sEyeHead[2] = sz;
                sEyeHeadNew = true;
                break;
            }
        }
        // The colour passes draw a second pose (the one after this body's own): the head, the neck and the
        // chest folded into one point under the eye, so the camera in the head sees the arms, the weapon and
        // the legs but not the inside of its own collar. The shadow and the mirrors keep the whole body.
        const int whole = instance.mPose;
        sPoses.push_back(sPoses[static_cast<size_t>(whole)]);
        Pose& open = sPoses.back();
        const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
        const float inv = instance.mScale > 0.0f ? 1.0f / instance.mScale : 1.0f;
        // sEyeHead back into the model's own axes (x across, y up, z = -level y), a little under the eye.
        const float fold[3] = {(sEyeHead[0] * c - sEyeHead[1] * s) * inv, sEyeHead[2] * inv - sFoldDrop,
                               -(sEyeHead[0] * s + sEyeHead[1] * c) * inv};
        // Only the head and the neck go, closed at the collar (the posed foot of the neck), and the chest
        // stays to be looked down at. REG2_3D_FPFOLDSET=2 folds the chest away as well, to a point under
        // the eye (what turn 1023 began with: a ragged dark shape when looking straight down).
        static const int sFoldSet = getenv("REG2_3D_FPFOLDSET") ? atoi(getenv("REG2_3D_FPFOLDSET")) : 1;
        float collar[3] = {fold[0], fold[1], fold[2]};
        // The chest stays only while the eye looks down past 40 degrees: there it leans out over the chest
        // (frame3d's bowed head). Looking ahead the eye stands in the raised chest, and a punch swings the
        // shoulders through it.
        // PLAN-VR: a headset's eyes stand ahead of the chest, and the arms hang on it: there it always stays.
        const bool keepChest = instance.mOwnHands ||
                               (sFoldSet == 1 && instance.mEyeTilt > -0.2f && PortPass3D::GetCamera().mFwd.mZ < -0.64f);
        if (keepChest)
        {
            for (int j = 0; j < open.mBoneCount; j++)
            {
                const PortModels3D::Joint& joint = pModel->mJoints[static_cast<size_t>(j)];
                if (strcmp(joint.mName, "Neck") == 0)
                {
                    // The joint's place in the rest pose: the point its inverse bind matrix takes to zero.
                    const float* pB = joint.mInverseBind;
                    const float a = pB[0], b = pB[4], c2 = pB[8], d = pB[1], e = pB[5], f = pB[9], g = pB[2],
                                h = pB[6], k = pB[10];
                    const float det = a * (e * k - f * h) - b * (d * k - f * g) + c2 * (d * h - e * g);
                    if (fabsf(det) > 1e-9f)
                    {
                        const float tx = -pB[12], ty = -pB[13], tz = -pB[14];
                        const float ox = ((e * k - f * h) * tx - (b * k - c2 * h) * ty + (b * f - c2 * e) * tz) / det;
                        const float oy = (-(d * k - f * g) * tx + (a * k - c2 * g) * ty - (a * f - c2 * d) * tz) / det;
                        const float oz = ((d * h - e * g) * tx - (a * h - b * g) * ty + (a * e - b * d) * tz) / det;
                        const float* pM = &sPoses[static_cast<size_t>(whole)].mBones[j * 16];
                        collar[0] = pM[0] * ox + pM[4] * oy + pM[8] * oz + pM[12];
                        collar[1] = pM[1] * ox + pM[5] * oy + pM[9] * oz + pM[13];
                        collar[2] = pM[2] * ox + pM[6] * oy + pM[10] * oz + pM[14];
                        // A little way down inside the chest: the stump is a funnel in the collar, not a lid.
                        collar[1] -= 0.04f;
                    }
                    break;
                }
            }
        }
        for (int j = 0; j < open.mBoneCount; j++)
        {
            const char* pName = pModel->mJoints[static_cast<size_t>(j)].mName;
            const bool top = pName && (strcmp(pName, "Head") == 0 || strncmp(pName, "Neck", 4) == 0);
            const bool trunk = pName && (strcmp(pName, "Chest") == 0 || strcmp(pName, "Spine3") == 0);
            if (top || (trunk && !keepChest))
            {
                float* pM = &open.mBones[j * 16];
                memset(pM, 0, 16 * sizeof(float));
                pM[12] = collar[0];
                pM[13] = collar[1];
                pM[14] = collar[2];
                pM[15] = 1.0f;
            }
        }
        // The arms and the gun go with the eye, not with the feet: the camera follows the head late and softened, and the body
        // under it steps up a kerb in one picture, so the gun leapt about in the view by the difference (22 cm in a run).
        // The body in the colour passes is moved by it; the shadow keeps the whole one.
        const PortPass3D::Camera& camera = PortPass3D::GetCamera();
        if (instance.mEyeHold > 0.0f && camera.mValid)
        {
            float off[3] = {camera.mEye.mX - (instance.mX - instance.mEyeOff[0] + sEyeHead[0]),
                                  camera.mEye.mY - (instance.mY - instance.mEyeOff[1] + sEyeHead[1]),
                                  camera.mEye.mZ - (instance.mZ - instance.mEyeOff[2] + sEyeHead[2])};
            // Farther off it is some other camera (a script's, a mirror's).
            if (off[0] * off[0] + off[1] * off[1] + off[2] * off[2] < 0.09f)
            {
                float nod = 0.0f;
                SteadyHand(instance, open.mHand, inv, camera, off, &nod);
                // About the hand, so that it stays where it is.
                float turn[16];
                MatRotationX(nod * instance.mEyeHold, turn);
                const float hinge[2] = {open.mHand[13], open.mHand[14]};
                turn[13] = hinge[0] - turn[5] * hinge[0] - turn[9] * hinge[1];
                turn[14] = hinge[1] - turn[6] * hinge[0] - turn[10] * hinge[1];
                for (int j = 0; j < open.mBoneCount + 2; j++)
                {
                    float* pM = j < open.mBoneCount ? &open.mBones[j * 16] : (j == open.mBoneCount ? open.mHand : open.mLeftHand);
                    float was[16];
                    memcpy(was, pM, sizeof(was));
                    MatMultiply(turn, was, pM);
                }
                const float k = instance.mEyeHold * inv;
                const float move[3] = {(off[0] * c - off[1] * s) * k, off[2] * k, -(off[0] * s + off[1] * c) * k};
                for (int i = 0; i < 3; i++)
                {
                    for (int j = 0; j < open.mBoneCount; j++)
                    {
                        open.mBones[j * 16 + 12 + i] += move[i];
                    }
                    open.mHand[12 + i] += move[i];
                    open.mLeftHand[12 + i] += move[i];
                }
                // The view's own axes in the body's space, before it is leant.
                const float ct = cosf(instance.mEyeTilt), st = sinf(instance.mEyeTilt);
                const auto toBody = [&](float x, float y, float z, bool way, float out[3]) {
                    const float across = x * c - y * s, before = x * s + y * c;
                    out[0] = across;
                    out[2] = -(way ? before * ct + z * st : before);
                    out[1] = way ? -before * st + z * ct : z;
                };
                float axes[3][3]; // the view's: to the right, up, ahead
                toBody(camera.mRight.mX, camera.mRight.mY, camera.mRight.mZ, true, axes[0]);
                toBody(camera.mUp.mX, camera.mUp.mY, camera.mUp.mZ, true, axes[1]);
                toBody(camera.mFwd.mX, camera.mFwd.mY, camera.mFwd.mZ, true, axes[2]);
                float eye[3];
                toBody((camera.mEye.mX - instance.mX) * inv, (camera.mEye.mY - instance.mY) * inv, (camera.mEye.mZ - instance.mZ) * inv,
                       false, eye);
                const bool pair = instance.mWeaponModel == 10 && !instance.mOwnHands;
                float by[16];
                if (pair)
                {
                    // Turn 1171: only the right hand was steadied (SteadyHand), so the left one rocked for both. It takes the right
                    // one's mirror image instead, and each then swings by itself.
                    float right[16], left[16], to[16], back[16];
                    HeldGunAt(open.mHand, false, right);
                    HeldGunAt(open.mLeftHand, true, left);
                    memcpy(to, right, sizeof(to));
                    for (int col = 0; col < 4; col++)
                    {
                        float* v = to + col * 4;
                        float over = 0.0f;
                        for (int i = 0; i < 3; i++)
                        {
                            over += (v[i] - (col == 3 ? eye[i] : 0.0f)) * axes[0][i];
                        }
                        for (int i = 0; i < 3; i++)
                        {
                            v[i] = (v[i] - 2.0f * over * axes[0][i]) * (col == 0 ? -1.0f : 1.0f);
                        }
                    }
                    MatBlend(left, to, instance.mEyeHold, right);
                    RigidInverse(left, back);
                    MatMultiply(right, back, by);
                    MoveArm(pModel, open, true, by);
                }
                for (int side = 0; side < 2; side++)
                {
                    const float* w = side ? instance.mEyeSwingLeft : instance.mEyeSwing;
                    float is[3][3];
                    memcpy(is, axes, sizeof(is));
                    const auto turnTo = [&](int from, int to, float angle) { // the `from` axis goes over towards the `to` axis
                        const float ca = cosf(angle), sa = sinf(angle);
                        for (int i = 0; i < 3; i++)
                        {
                            const float a = is[from][i], b = is[to][i];
                            is[from][i] = a * ca + b * sa;
                            is[to][i] = b * ca - a * sa;
                        }
                    };
                    turnTo(1, 0, w[5] * instance.mEyeHold);
                    turnTo(2, 1, w[4] * instance.mEyeHold);
                    turnTo(2, 0, w[3] * instance.mEyeHold);
                    if (side == 0 || pair) // the other hand on a long gun goes with the first
                    {
                        MatIdentity(by);
                        for (int col = 0; col < 3; col++)
                        {
                            for (int row = 0; row < 3; row++)
                            {
                                by[col * 4 + row] = is[0][row] * axes[0][col] + is[1][row] * axes[1][col] + is[2][row] * axes[2][col];
                            }
                        }
                        const float* grip = side ? &open.mLeftHand[12] : &open.mHand[12];
                        const float at[3] = {grip[0], grip[1], grip[2]};
                        for (int i = 0; i < 3; i++)
                        {
                            by[12 + i] = at[i] - (by[i] * at[0] + by[4 + i] * at[1] + by[8 + i] * at[2]) +
                                         (axes[0][i] * w[0] + axes[1][i] * w[1] + axes[2][i] * w[2]) * k;
                        }
                    }
                    MoveArm(pModel, open, side == 1, by);
                }
                if (const GunSights* pSights = instance.mSights > 0.001f ? SightsOf(instance.mWeaponModel) : nullptr)
                {
                    // The pose has brought the gun near the line of sight (HandToGun); here it is laid on it to the hair, with
                    // the body behind it. The second of a pair is laid beside it.
                    for (int side = 0; side < (pair ? 2 : 1); side++)
                    {
                        float now[16], to[16], placed[16], back[16];
                        HeldGunAt(side ? open.mLeftHand : open.mHand, side == 1, now);
                        GunAtEye(instance, *pSights, eye, axes[2], axes[1], side == 1, to);
                        MatBlend(now, to, SmoothStep01(0.0f, 1.0f, instance.mSights), placed);
                        RigidInverse(now, back);
                        MatMultiply(placed, back, by);
                        if (side)
                        {
                            MoveArm(pModel, open, true, by);
                            continue;
                        }
                        for (int j = 0; j < open.mBoneCount + 2; j++)
                        {
                            float* pM = j < open.mBoneCount ? &open.mBones[j * 16] : (j == open.mBoneCount ? open.mHand : open.mLeftHand);
                            float was[16];
                            memcpy(was, pM, sizeof(was));
                            MatMultiply(by, was, pM);
                        }
                    }
                }
            }
        }
    }
    static const bool sFpDbg = getenv("REG2_3D_FPDBG") != nullptr;
    if (sFpDbg && instance.mNoHead)
    {
        // The right hand and the way its gun points, in the eye's own axes (right, up, ahead; cells).
        const Pose& held = sPoses[static_cast<size_t>(instance.mPose + 1)];
        const PortPass3D::Camera& eye = PortPass3D::GetCamera();
        const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
        const auto level = [&](const float* p, bool way, float out[3]) {
            const float x = p[0] * instance.mScale, y = -p[2] * instance.mScale, z = p[1] * instance.mScale;
            const float at[3] = {x * c + y * s + (way ? 0.0f : instance.mX - eye.mEye.mX),
                                 -x * s + y * c + (way ? 0.0f : instance.mY - eye.mEye.mY), z + (way ? 0.0f : instance.mZ - eye.mEye.mZ)};
            const PortPass3D::Vec3* axes[3] = {&eye.mRight, &eye.mUp, &eye.mFwd};
            for (int i = 0; i < 3; i++)
            {
                out[i] = at[0] * axes[i]->mX + at[1] * axes[i]->mY + at[2] * axes[i]->mZ;
            }
        };
        float hand[3], way[3];
        level(&held.mHand[12], false, hand);
        level(&held.mHand[4], true, way);
        fprintf(stderr, "[fpdbg] %llu hand %.5f %.5f %.5f way %.4f %.4f %.4f eye %.5f %.5f %.5f swing %.2f run %.2f phase %.2f jump %.2f\n",
                static_cast<unsigned long long>(SDL_GetTicksNS() / 1000), hand[0], hand[1], hand[2], way[0], way[1], way[2],
                eye.mEye.mX, eye.mEye.mY, eye.mEye.mZ, instance.mWalkSwing, instance.mWalkRun, instance.mWalkPhase, instance.mJump);
    }
    if (instance.mWeaponModel >= 0 && !instance.mProne)
    {
        // Where the gun in this body's hand ends: a shot's flash and smoke come from here.
        const int muzzleModel = PortModels3D::FindWeapon(instance.mWeaponModel);
        if (muzzleModel >= 0)
        {
            // (not `pose`: the second pose above may have moved the list)
            // The first-person body's gun is the drawn one's, which hangs on the eye.
            const Pose& held = sPoses[static_cast<size_t>(instance.mPose + (instance.mNoHead ? 1 : 0))];
            float left[16];
            PairedHandMatrix(held.mLeftHand, left);
            PedMuzzleRecord(instance, held.mHand, instance.mWeaponModel == 10 ? left : nullptr, muzzleModel);
        }
    }
}

#include "models3d_casters.inl"

static void DrawEffects(const GLFuncs& gl, bool marks);
static void DrawParticles(const GLFuncs& gl);

void Draw(const GLFuncs& gl)
{
    // Turn 1028: without the models (no addons, or a driver that refuses their program) the sprites' cards still come:
    // HideSprite has taken the game's own away for them.
    if ((!sReady && sSpriteProgram == 0) || sInstances.empty())
    {
        return;
    }
    // Turn 531: Vulkan-only — no GL draw happens in this walk, so the wrappers' driver calls are skipped (saved on
    // return, whatever path the function leaves by).
    struct SkipGlScope
    {
        bool mPrevious;
        explicit SkipGlScope(bool value) : mPrevious(sModelSkipGl) { sModelSkipGl = value; }
        ~SkipGlScope() { sModelSkipGl = mPrevious; }
    };
    // Turn 727: REG2_3D_MODELSKIPGL=0 restores the old walk (every GL state call issued in Vulkan-only mode too) for
    // an A/B; read per call so the test API's `env` flips it in one process.
    const char* pSkipGlEnv = getenv("REG2_3D_MODELSKIPGL");
    const bool skipGlNow = PortPass3D::VulkanOnly() && !(pSkipGlEnv && *pSkipGlEnv && atoi(pSkipGlEnv) == 0);
    const SkipGlScope skipGl(skipGlNow);
    sUniformDraw++;
    ForgetGlTextures();
    static const bool sModelDbg = getenv("REG2_3D_MODELDBG") != nullptr;
    const bool dbg = sModelDbg;
    if (dbg)
    {
        fprintf(stderr, "[modeldbg] start: err %d, program %u ok %d\n", (int)gl.glGetError(), sProgram.mId,
                sProgram.mOk ? 1 : 0);
    }
    // The capture's own record of them; the program gets them with the rest of the pass's state below.
    if (sReady && sModelSkipGl)
    {
        ModelUniform1f(gl, uReflectionClipOn, PortPass3D::ReflectionClipOn() ? 1.0f : 0.0f);
        ModelUniform1f(gl, uReflectionClipZ, PortPass3D::ReflectionClipZ());
    }
    static bool sDbgLogged;
    if (sReady && !sDbgLogged && getenv("REG2_3D_MODELDBG"))
    {
        sDbgLogged = true;
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            const Instance& instance = sInstances[i];
            BuildModel(gl, instance.mModel);
            const PortModels3D::Model* pModel = PortModels3D::Get(instance.mModel);
            size_t meshes = pModel ? pModel->mMeshes.size() : 0;
            size_t indices = 0;
            for (size_t m = 0; m < meshes; m++)
            {
                indices += pModel->mMeshes[m].mIdx.size();
            }
            fprintf(stderr,
                    "[modeldbg] instance %zu: model %d at %.2f %.2f %.2f scale %.3f angle %.3f; meshes %zu gpu %zu, "
                    "indices %zu, uv %d; uniforms off %.0f/%.0f/%.0f/%.0f/%.0f err %d\n",
                    i, instance.mModel, instance.mX, instance.mY, instance.mZ, instance.mScale, instance.mAngle, meshes,
                    sModels[static_cast<size_t>(instance.mModel)].mMeshes.size(), indices,
                    pModel ? (pModel->mHasUv ? 1 : 0) : -1, (float)uOffset, (float)uScale, (float)uAngle,
                    (float)uColour, (float)uHasTexture, (int)gl.glGetError());
            if (meshes > 0)
            {
                const PortModels3D::Mesh& mesh0 = pModel->mMeshes[0];
                fprintf(stderr, "[modeldbg]   mesh0 min %.3f %.3f %.3f max %.3f %.3f %.3f\n", mesh0.mMin[0],
                        mesh0.mMin[1], mesh0.mMin[2], mesh0.mMax[0], mesh0.mMax[1], mesh0.mMax[2]);
            }
        }
    }
    const bool shadowPass = PortPass3D::ShadowPass();
    // The lamp depth passes run over the same models (see BeginLampShadows): the shader projects into the light's own
    // perspective instead of the camera's, exactly as it does for the sun.
    const bool lampPass = PortPass3D::LampShadowPass();
    // Cull shadow casters to the shadow box/ball being drawn: the near sun cascade (48 cells) and the top-down
    // box (26) used to receive every map tree and model as vertices, only for the GPU to clip them. A lamp pass
    // keeps only its own pool. The 1.42 factor covers the corners of the square sun box.
    const bool casterCull = shadowPass || lampPass;
    const PortPass3D::Vec3 cullCentre = lampPass ? PortPass3D::LampShadowCentre() : PortPass3D::ShadowCentre();
    const float cullReach = lampPass ? PortPass3D::LampShadowReach() : PortPass3D::ShadowExtent() * 1.42f + 8.0f;
    if (sModelDbg)
    {
        static int sLogged;
        if (sLogged < 4)
        {
            sLogged++;
            fprintf(stderr, "[modeldbg] draw: shadow %d, instances %d\n", shadowPass ? 1 : 0,
                    static_cast<int>(sInstances.size()));
        }
    }

    if (!shadowPass && !lampPass)
    {
        DrawEffects(gl, true);
    }
    // The sprites pass: visible billboards, and in the depth passes the same sprites as upright cards at their own
    // angle (alpha-tested in the fragment shader) so a fence, a lamp post, a bin or a pick-up casts its own shape
    // into the sun's map the way the top-down view does — the 3D depth pass used to skip sprites entirely, which
    // is why 3D shadows lost every decoration shadow the top-down view has. Ground decals (mFlat) and sprites the
    // game does not shadow (mSpriteShadow false) stay out — unless a flat card asks for a shadow of its own
    // (AddFlatSprite's castsShadow: a picture laid flat that is still meant to be seen, raised off the floor). It
    // runs before the models, which is how the game's own layer is ordered too.
    if (sSpriteProgram != 0)
    {
        const bool depthPass = shadowPass || lampPass;
        // REG2_3D_NOSPRITECASTERS=1: comparison switch — the depth pass draws no sprite cards (what the 3D view did
        // before: only the world and the models cast).
        static const bool sNoSpriteCasters = getenv("REG2_3D_NOSPRITECASTERS") != nullptr;
        const bool spriteCasters = depthPass && !sNoSpriteCasters;
        bool any = false;
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            const Instance& instance = sInstances[i];
            if (instance.mSpriteKey && !instance.mFlame &&
                (!depthPass || (spriteCasters && instance.mSpriteShadow)))
            {
                any = true;
                break;
            }
        }
        if (any)
        {
            // A sprite card is one quad with one winding: any culling the depth pass arrived with threw every one of
            // them away, so a fence, a sign or a pick-up cast no shadow at all. The cards and the models that follow
            // both draw with culling off in a depth pass.
            // Turn 727: the sprite program's state is GL-only (the Vulkan sprite pass reads the captured draws, not the
            // GL uniforms) — in Vulkan-only mode none of these calls are made.
            if (!sModelSkipGl)
            {
                if (depthPass)
                {
                    gl.glDisable(GL_CULL_FACE);
                }
                gl.glUseProgram(sSpriteProgram);
                PortPass3D::UploadLight(gl, sSpriteLight);
                gl.glUniform1f(sSpriteShadowPass, shadowPass ? 1.0f : (lampPass ? 2.0f : 0.0f));
                gl.glUniform1f(sSpriteReflectionClipOn, PortPass3D::ReflectionClipOn() ? 1.0f : 0.0f);
                gl.glUniform1f(sSpriteReflectionClipZ, PortPass3D::ReflectionClipZ());
                gl.glUniform1f(sSpriteEmissive, 0.0f);
                gl.glUniform4f(sSpriteTint, 1.0f, 1.0f, 1.0f, 1.0f);
                gl.glUniform1f(sSpriteSoft, 0.0f);
                gl.glUniform1f(sSpriteSunLift, 0.0f);
                gl.glUniform1f(sSpritePlain, 0.0f);
                gl.glUniform1f(sSpriteDepthZ, 0.0f);
                gl.glUniform1f(sSpriteUnlit, 0.0f);
                gl.glUniform1i(sSpriteSheet, 0);
                gl.glBindSampler(0, 0);
                gl.glBindSampler(1, 0);
                gl.glBindSampler(7, 0);
                gl.glBindVertexArray(sSpriteVao);
                gl.glBindBuffer(GL_ARRAY_BUFFER, sSpriteVbo);
                if (!depthPass && sSpriteVerts.size() > kUnitQuadFloats)
                {
                    // Turn 1215: new storage first and the vertices into it. In one call with its data Mesa's driver thread had to
                    // run dry first: a fifth of the frame's CPU time, waiting. And once a frame: the mirror draws the same cards.
                    static std::vector<float> sSent;
                    static GLuint sSentTo;
                    if (sSentTo != sSpriteVbo || sSent != sSpriteVerts)
                    {
                        const GLsizeiptr bytes = static_cast<GLsizeiptr>(sizeof(float) * sSpriteVerts.size());
                        gl.glBufferData(GL_ARRAY_BUFFER, bytes, nullptr, GL_STREAM_DRAW);
                        gl.glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, &sSpriteVerts[0]);
                        sSent = sSpriteVerts;
                        sSentTo = sSpriteVbo;
                    }
                }
                gl.glEnableVertexAttribArray(0);
                gl.glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                                         reinterpret_cast<const void*>(0));
                gl.glEnableVertexAttribArray(1);
                gl.glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                                         reinterpret_cast<const void*>(sizeof(float) * 2));
            }
            ModelActiveTexture(gl, 1);
            ModelBindTexture(gl, depthPass ? 0 : PortPass3D::ShadowTexture());
            ModelActiveTexture(gl, 7);
            ModelBindTexture(gl, depthPass ? 0 : PortPass3D::ShadowNearTexture());
            ModelActiveTexture(gl, 0);
            const PortPass3D::Camera& spriteCam = PortPass3D::GetCamera();
            // Turn 540: the top-down 3D view's cards are the game's 2D picture — laid on the map in the game's own
            // order, the way the 2D renderer draws them: a later card covers an earlier one at the same depth.
            // Turn 559: they are depth-tested against the world but write no depth, so the map geometry of a layer
            // at or above the sprite (a bridge deck, a walkway, a wall's face) covers it as the 2D renderer's
            // blocks drawn after that layer's sprites do, and a pile-up of cards keeps the game's order.
            const bool topDownCards = sTopDownSprites && !depthPass;
            // Turn 570: the top-down cards are shaded by the scene like the world and the 3D models (sun shape,
            // shadow maps at uSpriteSunLift, GI/AO, fog); REG2_3D_SPRITEPLAIN=1 brings back turn 559's flat 2D
            // lighting (art × uAmbientLight + moving lamps, no fog) for a comparison.
            static const bool sSpritePlainSwitch = getenv("REG2_3D_SPRITEPLAIN") != nullptr;
            const bool plainCards = topDownCards && sSpritePlainSwitch;
            if (!sModelSkipGl)
            {
                if (topDownCards)
                {
                    gl.glDepthMask(GL_FALSE);
                }
                if (plainCards)
                {
                    gl.glUniform1f(sSpritePlain, 1.0f);
                }
            }
            // Turn 871: the colour pass's cards get the view's frustum test (a card off the screen was drawn for
            // nothing — the game's own sprites are culled by its 2D range, the 3D cards were not) and, in the 3D
            // view, the occlusion grid: a card wholly behind solid mass. The top-down cards are the game's 2D
            // picture and keep the game's own visibility. The depth passes keep their light-based cull below.
            const PortCull3D::View& spriteView = PortCull3D::CurrentView();
            if (!depthPass)
            {
                PortWorld3D::EnsureViewCull();
            }
            const bool occludeCards = !depthPass && !topDownCards && !PortPass3D::TopDownFrame() &&
                                      !PortPass3D::ReflectionClipOn() && PortCull3D::OcclusionActive();
            // A sprite stand-in that is dissolving out during the 2D <-> 3D view change (Instance::mFade < 1) is
            // blended and writes no depth, so the model fading in over it is not cut by the card.
            bool fadeBlend = false;
            for (size_t i = 0; i < sInstances.size(); i++)
            {
                const Instance& instance = sInstances[i];
                if (!instance.mSpriteKey || instance.mFlame)
                {
                    continue;
                }
                if (depthPass && (!spriteCasters || !instance.mSpriteShadow))
                {
                    continue;
                }
                if (casterCull)
                {
                    const float dx = instance.mX - cullCentre.mX;
                    const float dy = instance.mY - cullCentre.mY;
                    const float dz = instance.mZ - cullCentre.mZ;
                    const float halfSize = 0.5f * sqrtf(instance.mSpriteWidth * instance.mSpriteWidth +
                                                        instance.mSpriteHeight * instance.mSpriteHeight);
                    const float reach = cullReach + halfSize + 0.5f;
                    if (dx * dx + dy * dy + dz * dz > reach * reach)
                    {
                        continue;
                    }
                }
                // A world sprite card (a poster, a fire escape, a lamp) has no collision of its own: the third-person
                // camera can slide into one and the card then fills the screen or covers the character. Skip the ones
                // the eye is inside or right next to in the colour pass; the shadow pass keeps them, so shadows do
                // not blink. A flat one on the ground cannot: all marks of a texture are one card (AddFlatQuad).
                if (!depthPass && !instance.mFlat)
                {
                    const float dx = instance.mX - spriteCam.mEye.mX;
                    const float dy = instance.mY - spriteCam.mEye.mY;
                    const float dz = instance.mZ - spriteCam.mEye.mZ;
                    const float reach = 0.5f * sqrtf(instance.mSpriteWidth * instance.mSpriteWidth +
                                                      instance.mSpriteHeight * instance.mSpriteHeight) +
                                        0.25f;
                    if (dx * dx + dy * dy + dz * dz < reach * reach)
                    {
                        continue;
                    }
                }
                // The top-down frame is the game's own 2D picture: its projection is isometric, not the perspective
                // view the camera holds, so the cards keep the game's own visibility there.
                if (!depthPass && !PortPass3D::TopDownFrame() && spriteView.mValid)
                {
                    // The card's quad box (its half diagonal) against the view, then the solid mass in front of it.
                    const float halfSize = 0.5f * sqrtf(instance.mSpriteWidth * instance.mSpriteWidth +
                                                        instance.mSpriteHeight * instance.mSpriteHeight);
                    const float cardCentre[3] = {instance.mX, instance.mY, instance.mZ};
                    if (!PortCull3D::SphereInView(spriteView, cardCentre, halfSize))
                    {
                        continue;
                    }
                    if (occludeCards && PortCull3D::SphereOccluded(cardCentre, halfSize))
                    {
                        continue;
                    }
                }
                const GLuint texture = sTopDownSprites ? SpriteTextureCrisp(gl, instance.mSpriteKey)
                                                       : SpriteTexture(gl, instance.mSpriteKey);
                if (!texture)
                {
                    continue;
                }
                // The view change's cross-fade: a sprite card dissolving out fades its tint alpha to Instance::mFade.
                float fade = instance.mFade < 0.0f ? 0.0f : (instance.mFade > 1.0f ? 1.0f : instance.mFade);
                const bool fading = !depthPass && (fade < 0.999f || instance.mMark);
                const float soft = instance.mMark ? 0.25f : 0.0f; // models_sprite.frag.glsl: a mark's soft edge
                if (!sModelSkipGl && fading != fadeBlend)
                {
                    fadeBlend = fading;
                    if (fading)
                    {
                        gl.glEnable(GL_BLEND);
                        gl.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                        gl.glDepthMask(GL_FALSE);
                    }
                    else
                    {
                        gl.glDisable(GL_BLEND);
                        gl.glDepthMask(topDownCards ? GL_FALSE : GL_TRUE);
                    }
                }
                const float alpha = fading ? fade : 1.0f;
                if (!sModelSkipGl)
                {
                    gl.glUniform4f(sSpriteTint, 1.0f, 1.0f, 1.0f, alpha);
                }
                ModelActiveTexture(gl, 0);
                ModelBindTexture(gl, texture);
                if (!sModelSkipGl)
                {
                    gl.glUniform3f(sSpriteCentre, instance.mX, instance.mY, instance.mZ);
                    gl.glUniform2f(sSpriteSize, instance.mSpriteWidth, instance.mSpriteHeight);
                    gl.glUniform1f(sSpriteAngle, instance.mAngle);
                    gl.glUniform1f(sSpriteFlat, instance.mFlat ? 1.0f : 0.0f);
                    gl.glUniform1f(sSpriteSunLift, instance.mSunLift);
                    gl.glUniform1f(sSpriteDepthZ, instance.mDepthZ);
                    gl.glUniform1f(sSpriteUnlit, instance.mUnlitCard ? 1.0f : 0.0f);
                    gl.glUniform1f(sSpriteSoft, soft);
                }
#if defined(REG2_VK3D)
                if (PortVkModels::Capturing())
                {
                    const float white[4] = {1.0f, 1.0f, 1.0f, alpha};
                    // Turn 540: a top-down card takes the alpha, no-depth-write, no-depth-test pipeline (2):
                    // the same order-over-depth picture the GL path draws with the depth test off. A fading card is
                    // blended over the picture too, not added to it.
                    CaptureSpriteDraw(texture, instance.mX, instance.mY, instance.mZ, instance.mSpriteWidth,
                                      instance.mSpriteHeight, instance.mAngle, instance.mFlat, 0.0f, soft,
                                      instance.mSunLift, plainCards ? 1.0f : 0.0f, white,
                                      0, (fading || topDownCards) ? 0 : 1, 1, 0.0f, instance.mDepthZ,
                                      instance.mUnlitCard ? 1.0f : 0.0f, instance.mFirstVert, instance.mNumVerts);
                }
#endif
                if (!PortPass3D::VulkanOnly())
                {
                    gl.glDrawArrays(GL_TRIANGLES, instance.mFirstVert, instance.mNumVerts);
                }
            }
            if (!sModelSkipGl)
            {
                if (fadeBlend)
                {
                    gl.glDisable(GL_BLEND);
                    gl.glDepthMask(GL_TRUE);
                }
                if (topDownCards)
                {
                    gl.glDepthMask(GL_TRUE);
                    gl.glUniform1f(sSpritePlain, 0.0f);
                }
                gl.glBindVertexArray(0);
            }
        }
    }
#if defined(REG2_VK3D)
    // A Vulkan frame's depth passes share one gathering of the casters (models3d_casters.inl).
    static const bool sCasterCheck = getenv("REG2_3D_CASTERCHECK") != nullptr;
    const bool oneWalk = casterCull && OneCasterWalk();
    if (oneWalk && !sCasterCheck)
    {
        CaptureCasters(gl, cullCentre, cullReach, lampPass);
        return;
    }
#endif
    // Turn 727: the model program's GL state — the light block, the sampler units and the blend — is GL-only work
    // (the Vulkan shot reads the captured draws and its own WorldFrame block), so in Vulkan-only mode none of it is
    // called; the per-draw uniform tracking below still runs for CaptureModelDraw.
    if (!sModelSkipGl)
    {
        if (shadowPass || lampPass)
        {
            // A depth pass draws the models with culling off, so the map keeps the side that faces the light — the
            // roof of a car, the shoulders of a body. Keeping the far side instead (what the front-face culling the
            // sprite cards needed left behind) stored a depth a car's own height below its top, which shortened every
            // vehicle shadow to a stub and dropped the greenhouse of a glass-canopy car out of the map entirely.
            gl.glDisable(GL_CULL_FACE);
        }
        gl.glUseProgram(sProgram.mId);
        PortPass3D::UploadLight(gl, sLight);
        // Unit 1 is the sun's depth map for the lit pass; the sun's own pass must not have its target bound as a
        // sampler. Units 2 and 3 are the rim textures (the flank and end bands of the sprite, bound per instance
        // below).
        gl.glUniform1i(uRimTex, 2);
        gl.glUniform1i(uEndTex, 3);
        // Unit 11, not 5: the top-down scene shader's light grid is on units 5 and 6 (kLightCellUnit/Unit in
        // gl_renderer.cpp) and a texture left there fed the grid's texelFetch wild light counts — the detail texture
        // on unit 5 hung the GPU the first time the top-down view took its grid path (nine lights on one primitive).
        gl.glUniform1i(uDetail, 11);
        // Unit 10, not 5: the class texture used to sit on the light grid's unit too.
        gl.glUniform1i(uClassTex, 10);
        gl.glBindSampler(5, 0);
        gl.glBindSampler(1, 0);
        gl.glBindSampler(2, 0);
        gl.glBindSampler(3, 0);
    }
    ModelUniform1f(gl, uReflectionClipOn, PortPass3D::ReflectionClipOn() ? 1.0f : 0.0f);
    ModelUniform1f(gl, uReflectionClipZ, PortPass3D::ReflectionClipZ());
    ModelUniform1f(gl, uShadowPass, shadowPass ? 1.0f : (lampPass ? 2.0f : 0.0f));
    ModelActiveTexture(gl, 1);
    ModelBindTexture(gl, shadowPass ? 0 : PortPass3D::ShadowTexture());
    // Unit 4: the lamp's own depth map (unit 1 is the sun's, 2 and 3 the sprite bands).
    if (!sModelSkipGl)
    {
        gl.glBindSampler(4, 0);
    }
    ModelActiveTexture(gl, 4);
    ModelBindTexture(gl, (shadowPass || lampPass) ? 0 : PortPass3D::LampShadowTexture());
    // Unit 7: the near sun map (the 3D view's tight cascade; zero in the depth passes and top-down).
    if (!sModelSkipGl)
    {
        gl.glBindSampler(7, 0);
    }
    ModelActiveTexture(gl, 7);
    ModelBindTexture(gl, (shadowPass || lampPass) ? 0 : PortPass3D::ShadowNearTexture());
    ModelActiveTexture(gl, 0);
    if (!sModelSkipGl)
    {
        gl.glBindSampler(0, 0);
    }
    // From here to the end of the bodies.
    sDepthState = (shadowPass || lampPass) && !sModelSkipGl;
    sMeshDraws.mBound = 0;
    sMeshDraws.mUnit0Known = false;
    sMeshDraws.mSingle = getenv("REG2_3D_NOMERGE") != nullptr && atoi(getenv("REG2_3D_NOMERGE")) != 0;
    GLenum depthFunc = 0; // what the bodies' loop has set
    if (dbg)
    {
        fprintf(stderr, "[modeldbg] after use/upload: err %d\n", (int)gl.glGetError());
    }
    // A body close to the eye fades out of the way (uFade) instead of vanishing in one frame. That needs the pass to
    // blend — the shader hands the fade out as the pixel's alpha — and the sun's depth pass, which writes no colour
    // at all, stays opaque.
    if (!shadowPass && !sModelSkipGl)
    {
        gl.glEnable(GL_BLEND);
        gl.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }
    // The viewport height feeds the on-the-fly car texture scale (CarTextureScale): how many screen pixels a cell
    // spans at the car's distance is what decides how much texel density its sprite needs.
    // Turn 1151: the main view only (planTiers below), and from the pass itself: asking the driver made this thread wait
    // for everything queued before it, in every depth pass too, which was a sixth of a night frame in OpenGL.
    const bool colorPass = !shadowPass && !lampPass;
    int viewportH = 0;
    if (colorPass && !sModelSkipGl)
    {
        PortPass3D::ScreenSize(nullptr, &viewportH);
    }
    else if (colorPass)
    {
        GLint viewport[4] = {0, 0, 0, 0};
        gl.glGetIntegerv(GL_VIEWPORT, viewport);
        viewportH = std::max(viewport[3], 0);
    }
    // Turn 871: the view cull's occlusion grid, built for this view if the world draw has not made it yet (in the
    // Vulkan-only frame the GL world pass does not run).
    if (colorPass)
    {
        PortWorld3D::EnsureViewCull();
    }
    const bool sOccludeModels = colorPass && !PortPass3D::TopDownFrame() && !PortPass3D::ReflectionClipOn() &&
                                PortCull3D::OcclusionActive();
    static const bool sSpriteTexture = getenv("REG2_3D_SPRITETEX") != NULL;
    static const bool sPlanTexture = getenv("REG2_3D_NOPLANTEX") == NULL;
    const PortPass3D::Camera& viewCam = PortPass3D::GetCamera();
    // One texture tier per car sprite per frame, picked from the largest demand among ALL instances wearing it: the
    // texture is shared, so deciding per instance let two copies of the same car at different distances rebuild
    // the texture back and forth every frame (4x upload + delete + mipmaps, a visible stall).
    // The sprite's own texture is shared by every copy of that car on screen, so the tier it is resampled at has to
    // be one decision per sprite per frame — and one taken from the main view only: the water's reflection pass
    // draws the same models into a smaller target with a mirrored camera, so its viewport height and its distances
    // are not the main view's. Letting that pass take part in the choice made the two passes disagree in turn: the
    // tier flipped 4 <-> 8 every frame, and each flip resampled (Lanczos on the CPU) and re-uploaded the texture —
    // 8 uploads and 14 ms a frame next to water with two cars in view.
    const bool planTiers = colorPass && sPlanTexture && !PortPass3D::ReflectionClipOn();
    const double planT0 = planTiers ? NowMs() : 0.0;
    if (planTiers)
    {
        std::vector<const void*> keys;
        keys.reserve(sInstances.size());
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            const void* pKey = sInstances[i].mPlanKey;
            // Turn 540: a shadow-only car (the top-down 3D view's caster) draws no colour, so its sheet is not
            // uploaded or resampled for the pass.
            if (!pKey || sInstances[i].mShadowOnly)
            {
                continue;
            }
            bool known = false;
            for (size_t k = 0; k < keys.size(); k++)
            {
                if (keys[k] == pKey)
                {
                    known = true;
                    break;
                }
            }
            if (!known)
            {
                keys.push_back(pKey);
            }
        }
        // Create the entries first (this can grow sSpriteTextures, so no entry pointer is kept across calls), then
        // find them again to rank and upload.
        for (size_t k = 0; k < keys.size(); k++)
        {
            EnsureSpriteEntry(keys[k], true);
        }
        const int overrideScale = CartexScaleOverride();
        for (size_t k = 0; k < keys.size(); k++)
        {
            SpriteTex* pEntry = FindSpriteEntry(keys[k]);
            if (!pEntry || pEntry->mSource.empty())
            {
                continue;
            }
            int tier = overrideScale;
            if (tier <= 0)
            {
                float bestExact = 0.0f;
                for (size_t i = 0; i < sInstances.size(); i++)
                {
                    const Instance& inst = sInstances[i];
                    if (inst.mPlanKey != keys[k] || inst.mShadowOnly)
                    {
                        continue;
                    }
                    const float dx = inst.mX - viewCam.mEye.mX;
                    const float dy = inst.mY - viewCam.mEye.mY;
                    const float dz = inst.mZ - viewCam.mEye.mZ;
                    const float exact =
                        CarTextureExact(*pEntry, inst.mPlanHeight, sqrtf(dx * dx + dy * dy + dz * dz),
                                        viewCam.mTanHalfFov, viewportH);
                    if (exact > bestExact)
                    {
                        bestExact = exact;
                    }
                }
                tier = bestExact > 0.0f ? CarTextureTier(*pEntry, bestExact)
                                        : (pEntry->mScale > 0 ? pEntry->mScale : SpriteUpscale());
            }
            if (tier > 0)
            {
                if (CarSheetOn())
                {
                    // CarSheetTexture builds the sheet at this tier; the old per-sprite maps are not uploaded.
                    pEntry->mScale = tier;
                }
                else if (pEntry->mId == 0 || tier != pEntry->mScale)
                {
                    UploadSpriteTextures(gl, pEntry, tier);
                }
            }
        }
    }
    if (planT0 > 0.0)
    {
        sDbgPlanMs += NowMs() - planT0;
    }
    static const bool sFadeDbg = getenv("REG2_3D_FADEDBG") != nullptr;
    // Turn 883: the phone's far mesh LOD. A car or a body is a handful of material meshes — the shell, the glass,
    // the wheels, the lamps, the badges, the trim — and every one is a draw call with its own colour and door
    // uniforms. Past REG2_3D_MESHLOD cells (Android 20, desktop 0 = off) only the meshes holding at least an eighth
    // of the model's largest mesh are drawn: at that distance at the phone's 0.4 render scale a lamp or a badge is a
    // pixel, while the shell, the glass and the wheels stay. The colour pass only. Read once a pass (one getenv) so
    // the API's `env` command can A/B the LOD while the game runs. Measured on the test street at the Android
    // profile: 25 cells skips 20 meshes of ~1 700 draws (nothing), 20 cells skips 290 (17 %), 15 cells 1 704 (half);
    // the 20-cell A/B picture is inside the frame-to-frame noise.
    static const float sMeshLodDefault = [] {
        return 0.0f;
    }();
    const float meshLod = colorPass ? [&] {
        const char* pMeshLod = getenv("REG2_3D_MESHLOD");
        return pMeshLod && *pMeshLod ? static_cast<float>(atof(pMeshLod)) : sMeshLodDefault;
    }() : 0.0f;
    const float lodReach = LodReach();
    // A fading body comes after the solid ones, which its depth would hide. It is drawn twice: first at alpha 0, which
    // leaves only its depth, so that its near side then hides its far side (the collar showed through the head).
    std::vector<size_t> order(sReady ? sInstances.size() : 0);
    std::iota(order.begin(), order.end(), size_t{0});
    // Turn 1151: the nearest first in the picture, so that what stands behind it is not lit for nothing; the fading ones after
    // them, the farthest first.
    std::vector<size_t> fading;
    const char* pNearFirst = getenv("REG2_3D_NEARFIRST");
    if (colorPass && !order.empty() && !(pNearFirst && *pNearFirst == '0'))
    {
        static std::vector<float> sAway;
        sAway.resize(sInstances.size());
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            const float dx = sInstances[i].mX - viewCam.mEye.mX, dy = sInstances[i].mY - viewCam.mEye.mY;
            const float dz = sInstances[i].mZ - viewCam.mEye.mZ;
            sAway[i] = dx * dx + dy * dy + dz * dz;
        }
        std::sort(order.begin(), order.end(),
                  [](size_t a, size_t b) { return sAway[a] < sAway[b] || (sAway[a] == sAway[b] && a < b); });
    }
    // See-through windows: near the eye a car with an interior is drawn without its panes, and the panes follow when every
    // solid thing stands, the farthest car first. Beyond `glassReach` cells (REG2_3D_CLEARGLASS, 0 = never) the glass is
    // the old dark one and the interior is left out; it clears over the last third of the way.
    const float glassReach = GlassReach();
    std::vector<std::pair<float, size_t>> panes;
    size_t panesFrom = static_cast<size_t>(-1);
    bool depthOnly = false;
    for (size_t n = 0; n < order.size(); n += depthOnly ? 0 : 1)
    {
        const bool depthDone = depthOnly;
        depthOnly = false;
        const Instance& instance = sInstances[order[n]];
        // The last solid body puts the panes in line behind it.
        struct PaneQueue
        {
            std::vector<size_t>& mOrder;
            std::vector<size_t>& mFading;
            std::vector<std::pair<float, size_t>>& mPanes;
            size_t& mFrom;
            size_t mAt;
            const bool& mAgain;
            ~PaneQueue()
            {
                if (mAt + 1 == mOrder.size() && !mAgain && !mFading.empty())
                {
                    mOrder.insert(mOrder.end(), mFading.rbegin(), mFading.rend());
                    mFading.clear();
                    return;
                }
                if (mAt + 1 == mOrder.size() && !mAgain && !mPanes.empty())
                {
                    std::sort(mPanes.begin(), mPanes.end(), std::greater<std::pair<float, size_t>>());
                    mFrom = mOrder.size();
                    for (const std::pair<float, size_t>& pane : mPanes)
                    {
                        mOrder.push_back(pane.second);
                    }
                    mPanes.clear();
                }
            }
        } paneQueue = {order, fading, panes, panesFrom, n, depthOnly};
        const bool paneTurn = n >= panesFrom;

        if (!shadowPass && !lampPass)
        {
            sStatInstances++;
        }
        // Turn 510: a shadow-only caster (the top-down 3D view's car and body models) draws only into the depth
        // passes — the colour and mirror passes show the game's sprite for it.
        if (instance.mShadowOnly && colorPass)
        {
            continue;
        }
        BuildModel(gl, instance.mModel);
        if (instance.mModel < 0 || static_cast<size_t>(instance.mModel) >= sModels.size())
        {
            continue;
        }
        const GpuModel& gpu = sModels[static_cast<size_t>(instance.mModel)];
        const PortModels3D::Model* pModel = PortModels3D::Get(instance.mModel);
        // Somebody in a car: in the picture only, and only where there is a window to see him through.
        const Instance* pHost = nullptr;
        if (instance.mHost >= 0)
        {
            if (!colorPass || PortPass3D::ReflectionClipOn() || static_cast<size_t>(instance.mHost) >= sInstances.size())
            {
                continue;
            }
            pHost = &sInstances[static_cast<size_t>(instance.mHost)];
            BuildModel(gl, pHost->mModel);
            const bool open = pHost->mDoors[0] + pHost->mDoors[1] + pHost->mDoors[2] + pHost->mDoors[3] > 0.0f;
            const float hx = pHost->mX - viewCam.mEye.mX, hy = pHost->mY - viewCam.mEye.mY, hz = pHost->mZ - viewCam.mEye.mZ;
            if (!open && sModels[static_cast<size_t>(pHost->mModel)].mShut && !pHost->mEyeInside &&
                hx * hx + hy * hy + hz * hz >= glassReach * glassReach)
            {
                continue;
            }
        }
        ModelUniform1f(gl, uAttach, 0.0f);
        if (casterCull)
        {
            const float dx = instance.mX - cullCentre.mX;
            const float dy = instance.mY - cullCentre.mY;
            const float dz = instance.mZ - cullCentre.mZ;
            const float reach = cullReach + gpu.mRadius * instance.mScale + 0.5f;
            if (dx * dx + dy * dy + dz * dz > reach * reach)
            {
                continue;
            }
        }
        // The distance to the eye is only the near fade's input now: the far range of every model is one rule (see
        // kNearFadeStart above), drawn as far as the view reaches — a tree, the crane mast, a car and a pedestrian
        // alike.
        float viewDist = 0.0f;
        if ((colorPass || shadowPass || lampPass) && !sCarShadowDraw)
        {
            const float dx = instance.mX - viewCam.mEye.mX;
            const float dy = instance.mY - viewCam.mEye.mY;
            const float dz = instance.mZ - viewCam.mEye.mZ;
            viewDist = sqrtf(dx * dx + dy * dy + dz * dz);
        }
        // Turn 694: the Android low profile draws foliage models only up to REG2_3D_TREEREACH cells (90): the city
        // plants hundreds of tree and bush models and their cards are a large part of the vertex and fill cost.
        static const float sTreeReach = [] {
            if (const char* pSwitch = getenv("REG2_3D_TREEREACH"))
            {
                if (*pSwitch)
                {
                    return static_cast<float>(atof(pSwitch));
                }
            }
            return 0.0f;
        }();
        if (colorPass && sTreeReach > 0.0f && pModel && (pModel->mKind == 4 || pModel->mKind == 5) &&
            viewDist > sTreeReach * PortPass3D::ReachScale() + gpu.mRadius * instance.mScale)
        {
            continue;
        }
        // Turn 773: the same reach for every model, not only foliage: on a phone the pass is draw-call bound (3 000
        // draws a frame on the desktop test scene) and a car or a body 100 cells out is a few pixels of haze. It sits
        // just past the fog's cut (WorldFarCut x 0.8 = 96 cells), so what it drops the fog has already faded out.
        // REG2_3D_MODELREACH sets the reach in cells, 0 switches it off (the desktop's behaviour).
        static const float sModelReach = [] -> float {
            if (const char* pSwitch = getenv("REG2_3D_MODELREACH"))
            {
                if (*pSwitch)
                {
                    return static_cast<float>(atof(pSwitch));
                }
            }
            return 0.0f;
        }();
        if (colorPass && sModelReach > 0.0f && !instance.mAlwaysDrawn &&
            viewDist > sModelReach * PortPass3D::ReachScale() + gpu.mRadius * instance.mScale)
        {
            continue;
        }
        // How far out into the game's own drawing range this body stands: 1 at the near end, 0 at the far edge, where
        // the game stops drawing its sprite and the model would otherwise vanish in one frame. Close in, a body also
        // fades out of the way: with the boom squeezed against a wall the camera ends up inside the character and he
        // used to fill the screen as an opaque block, which is what the old first-person switch was working around.
        float nearFade = 1.0f;
        if (colorPass && pModel && (pModel->mKind == 1 || instance.mHasCarColours))
        {
            nearFade = pModel->mKind == 1 ? (viewDist - kNearFadeStart) / (kNearFadeEnd - kNearFadeStart)
                                          : BoxDistance(gpu, instance, viewCam.mEye) / kVehicleFadeEnd;
            nearFade = nearFade < 0.0f ? 0.0f : (nearFade > 1.0f ? 1.0f : nearFade);
            if (pHost)
            {
                nearFade = BoxDistance(sModels[static_cast<size_t>(pHost->mModel)], *pHost, viewCam.mEye) / kVehicleFadeEnd;
                nearFade = nearFade < 0.0f ? 0.0f : (nearFade > 1.0f ? 1.0f : nearFade);
            }
            nearFade = nearFade * nearFade * (3.0f - 2.0f * nearFade);
        }
        if (instance.mEyeInside || (pHost && pHost->mEyeInside))
        {
            nearFade = 1.0f; // PLAN-VR stage 1: the cabin around the eye stays
        }
        if (PortVR::EyesReady() || sNearSolid)
        {
            nearFade = 1.0f; // PLAN-VR: what a hand can touch does not turn to glass as the head comes near
        }
        if (colorPass)
        {
            nearFade *= instance.mEyeFade;
        }
        if (colorPass && instance.mEyeHidden)
        {
            nearFade = 0.0f; // PLAN-VR stage 1: the eye is in this body's head
        }
        // The first-person body on foot is drawn into the nearest sliver of the depth range, so the arms and the gun
        // of a player who stands against a wall are in front of the wall instead of inside it. Not in a cabin: the
        // hands there are behind the wheel's rim. REG2_3D_FPNOSQUASH leaves the depth alone.
        // Nor in a headset: there the two eyes would see the gun nearer than the wall it is drawn over.
        SetDepthSliver(colorPass && !sModelSkipGl && instance.mNoHead && !pHost && !PortPass3D::ReflectionPass() &&
                       !AtCarDoor(instance.mClip) && !PortVR::EyesReady());
        const float fade = nearFade * instance.mFade * (pHost ? pHost->mSmoothFade : instance.mSmoothFade);
        if (fade <= 0.0f)
        {
            continue;
        }
        if (colorPass && fade < 1.0f && n < sInstances.size())
        {
            fading.push_back(order[n]);
            continue;
        }
        if (colorPass)
        {
            // The cabin the eye sits in (and its riders) is never out of view, so it skips the view tests.
            const bool aroundEye = instance.mEyeInside || (pHost && pHost->mEyeInside);
            if (viewCam.mValid && gpu.mRadius > 0.0f && !aroundEye)
            {
                const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
                const float lx = gpu.mCenter[0] * instance.mScale;
                const float ly = gpu.mCenter[1] * instance.mScale;
                const float lz = gpu.mCenter[2] * instance.mScale;
                const float wx = lx * c + ly * s + instance.mX;
                const float wy = -lx * s + ly * c + instance.mY;
                const float wz = lz + instance.mZ;
                const float vx = wx - viewCam.mEye.mX;
                const float vy = wy - viewCam.mEye.mY;
                const float vz = wz - viewCam.mEye.mZ;
                const float rad = gpu.mRadius * instance.mScale * 1.08f + 0.08f;
                const float zf = vx * viewCam.mFwd.mX + vy * viewCam.mFwd.mY + vz * viewCam.mFwd.mZ;
                bool visible = true;
                if (zf < -rad)
                {
                    visible = false;
                }
                else if (zf > -rad)
                {
                    const float xr = vx * viewCam.mRight.mX + vy * viewCam.mRight.mY + vz * viewCam.mRight.mZ;
                    const float yu = vx * viewCam.mUp.mX + vy * viewCam.mUp.mY + vz * viewCam.mUp.mZ;
                    const float zmax = zf > 0.0f ? zf : 0.0f;
                    const float tanY = viewCam.mTanHalfFov;
                    const float tanX = tanY * viewCam.mAspect;
                    if (fabsf(xr) > zmax * tanX + rad || fabsf(yu) > zmax * tanY + rad)
                    {
                        visible = false;
                    }
                }
                // Turn 871: the occlusion grid — the body wholly behind the solid mass in front of it (a car or a
                // body in the street behind a building's corner, a model on the far side of a wall).
                if (visible && sOccludeModels)
                {
                    const float bodyCentre[3] = {wx, wy, wz};
                    if (PortCull3D::SphereOccluded(bodyCentre, rad))
                    {
                        visible = false;
                    }
                }
                if (!visible)
                {
                    continue;
                }
            }
        }
        const int sheet = SheetOf(instance.mModel);
        // The glTF models carry the sprite atlas' own swatches rather than a real uv map, so a car is painted from
        // the colours of the sprite it stands in for; a pedestrian likewise. A pedestrian never samples the sheet
        // through its uv: since turn 426 the ped model's uv addresses the detail tiles (PedDetail), its colour comes
        // from the instance palette and the sheet branch would paint the body with whatever texel the tile uv lands on.
        const bool hasSheet =
            pModel && pModel->mKind != 1 && sheet >= 0 && sSheets[sheet].mLoaded && pModel->mHasUv &&
            !instance.mHasCarColours && !instance.mHasColours;
        // The model's own texture comes from the game's memory, not from a shipped sheet: the sprite this body stands
        // in for is looked up through the game's texture cache and uploaded on the spot, so nothing has to be exported
        // and every colour variant works without an asset file. REG2_3D_NOSPRITETEX=1 falls back to the sheets.
        float modelTop = 0.0f;
        if (pModel)
        {
            for (size_t m = 0; m < pModel->mMeshes.size(); m++)
            {
                if (pModel->mMeshes[m].mMax[1] > modelTop)
                {
                    modelTop = pModel->mMeshes[m].mMax[1];
                }
            }
        }
        // A car wears its sprite as a baked sheet (CarSheetTexture): the sprite's picture, its rim band and its end
        // band composed into one atlas at the uv the model file carries, so the shader only samples a texture. The
        // old plan path (PlanUv/PlanRimUv in the fragment shader) stays selectable with REG2_3D_CARSHEET=0 for an
        // A/B look.
        static const bool sCarSheet = CarSheetOn();
        GLuint sprite = 0;
        bool carSheet = false;
        if (colorPass)
        {
            if (sPlanTexture && instance.mPlanKey)
            {
                if (pModel && pModel->mKind == 0 && !pModel->mLacquer.empty())
                {
                    sprite = CarLacquerTexture(gl, instance.mPlanKey, *pModel);
                    carSheet = sprite != 0;
                }
                else if (sCarSheet && pModel && pModel->mKind == 0)
                {
                    // A van's roof aerial stands well above the body: the height fraction the sheet layout uses is
                    // the body's, so the model's top is capped at its own width (build_car.py does the same).
                    const float sheetTop =
                        instance.mPlanWidth > 0.0f && modelTop > instance.mPlanWidth ? instance.mPlanWidth : modelTop;
                    sprite = CarSheetTexture(gl, instance.mPlanKey, instance.mPlanWidth, instance.mPlanHeight,
                                             sheetTop);
                    carSheet = sprite != 0;
                }
                if (!carSheet)
                {
                    sprite = SpriteTexture(gl, instance.mPlanKey, 0, true);
                }
            }
            else if (sSpriteTexture && instance.mSpriteKey)
            {
                sprite = SpriteTexture(gl, instance.mSpriteKey);
            }
        }
        const bool planActive = sprite && instance.mPlanKey && !carSheet;
        ModelUniform1f(gl, uPlanTex, planActive ? 1.0f : 0.0f);
        const GLuint classTex = planActive ? FindSpriteClass(instance.mPlanKey) : 0;
        ModelActiveTexture(gl, 10);
        ModelBindTexture(gl, classTex);
        ModelActiveTexture(gl, 0);
        // The rim textures of the same sprite (the bands just inside its silhouette): the flanks and the ends of
        // the model sample them instead of the plan. Texture units 2 and 3; unit 0 is the sprite, unit 1 the shadow.
        static const bool sRimOn = getenv("REG2_3D_NORIM") == NULL;
        SpriteBands bands = {0, 0, 1.0f, 1.0f, 1.0f};
        if (planActive && sRimOn)
        {
            FindSpriteRim(instance.mPlanKey, &bands);
        }
        const bool rimReady = bands.mRim && bands.mEnd && bands.mRimColumns > 0.0f && bands.mEndRear > 0.0f &&
                              bands.mEndFront > 0.0f;
        ModelUniform1f(gl, uRimOn, rimReady ? 1.0f : 0.0f);
        ModelUniform3f(gl, uRimBand, rimReady ? bands.mRimColumns : 1.0f, rimReady ? bands.mEndRear : 1.0f,
                       rimReady ? bands.mEndFront : 1.0f);
        ModelActiveTexture(gl, 2);
        ModelBindTexture(gl, rimReady ? bands.mRim : 0);
        ModelActiveTexture(gl, 3);
        ModelBindTexture(gl, rimReady ? bands.mEnd : 0);
        // Our own detail texture (the bumper bar's rubber): unit 11 keeps clear of the top-down light grid's units.
        ModelActiveTexture(gl, 11);
        ModelBindTexture(gl, sDetailTex.mLoaded ? sDetailTex.mId : 0);
        ModelActiveTexture(gl, 0);
        // The sprite mapping the shader runs: the sprite's own opaque rectangle (from its pixels) and the car's
        // footprint and height (from the game's car table and the model's bounds). Set per instance, before the
        // material loop picks which materials are paint.
        float planRect[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float planTexel[2] = {0.0f, 0.0f};
        if (planActive)
        {
            FindSpriteTexture(instance.mPlanKey, nullptr, planRect, planTexel);
        }
        ModelUniform4f(gl, uPlanRect, planRect[0], planRect[1], planRect[2], planRect[3]);
        ModelUniform2f(gl, uPlanTexel, planTexel[0], planTexel[1]);
        ModelUniform3f(gl, uPlanSize, instance.mPlanWidth, instance.mPlanHeight, modelTop);
        // With the sheet the paint is in the texture (AnalyzeCarSpritePaint flattened the sprite's paint already):
        // uPaint stays zero so neither the old no-band mix nor the shader lacquer touches the sampled texel.
        if (carSheet)
        {
            ModelUniform3f(gl, uPaint, 0.0f, 0.0f, 0.0f);
        }
        else
        {
            ModelUniform3f(gl, uPaint, instance.mCarColours[0][0], instance.mCarColours[0][1], instance.mCarColours[0][2]);
        }
        // The body's dents: the game's own damage bits name the corner that was hit (CarDeltaBitsEnum:
        // BottomRightDamage_2 = front-left, BottomLeftDamage_3 = front-right, TopRightDamage_1 = rear-left,
        // TopLeftDamage_0 = rear-right) and `damage` is how hard the car has been hit in total. The bits are the
        // game's damage flags, not the lamp bits the first version read: a lamp bit is set while the lamp is on and
        // the corner is whole, so reading those dented the healthy corners of a lit car and left the hit corner
        // straight (turn 249). A corner the game flagged is dented deeply enough to see at once, because the game
        // sets the flag on the first solid hit while 16000 damage points (where `damage` would read 1.0) is a car
        // already half wrecked. No flag, no dent: the sprite shows none then either. Where the metal folds and how the
        // paint looks there is baked into the model from the sprite's damage art (tools/models/carsmith/damage.py).
        // The four corner strengths, uploaded per mesh below: a wheel is bodywork's neighbour, not bodywork.
        float dentFR = 0.0f, dentFL = 0.0f, dentRR = 0.0f, dentRL = 0.0f;
        {
            const unsigned bits = instance.mDamageBits;
            const float dent = instance.mDamage < 0.0f ? 0.0f : (instance.mDamage > 1.0f ? 1.0f : instance.mDamage);
            const float hit = 0.80f + 0.20f * dent;
            const float fr = (bits & (1u << 2)) ? hit : 0.0f; // BottomRightDamage_2: front-left
            const float fl = (bits & (1u << 3)) ? hit : 0.0f; // BottomLeftDamage_3: front-right
            const float rr = (bits & (1u << 1)) ? hit : 0.0f; // TopRightDamage_1: rear-left
            const float rl = (bits & (1u << 0)) ? hit : 0.0f; // TopLeftDamage_0: rear-right
            dentFR = fr;
            dentFL = fl;
            dentRR = rr;
            dentRL = rl;
            ModelUniform1f(gl, uWreck, instance.mWreck);
            ModelUniform1f(gl, uCrack, (pModel && pModel->mKind == 0 && (bits & (1u << 4))) ? 1.0f : 0.0f);
        }
        if (sprite)
        {
            ModelActiveTexture(gl, 0);
            ModelBindTexture(gl, sprite);
        }
        const bool textured = sprite != 0 || hasSheet;
        if (hasSheet && !sprite)
        {
            ModelActiveTexture(gl, 0);
            ModelBindTexture(gl, sSheets[sheet].mId);
        }
        // 2 = the leaf atlas: the shader cuts foliage cards by alpha in the depth pass as well as the colour pass.
        ModelUniform1f(gl, uHasTexture, textured ? (hasSheet && !sprite && sheet == 2 ? 2.0f : 1.0f) : 0.0f);
        // A pedestrian walks: the joints move with a cycle timed from the clock, and every body is a little out of
        // step with its neighbour.
        if (pModel && !pModel->mJoints.empty() && instance.mPose < 0)
        {
            MakePose(instance, pModel);
        }
        const bool foldedPose = instance.mNoHead && colorPass && !PortPass3D::ReflectionPass();
        const Pose* pPose = instance.mPose >= 0 ? &sPoses[static_cast<size_t>(instance.mPose + (foldedPose ? 1 : 0))] : nullptr;
        ModelUniform1f(gl, uSkinned, pPose ? 1.0f : 0.0f);
#if defined(REG2_VK3D)
        sCapturePoseKey = PortVkModels::Capturing() ? PoseKey(instance) : 0u;
#endif
        if (pPose)
        {
            ModelUniformMatrix4fv(gl, uBones, pPose->mBoneCount, GL_FALSE, pPose->mBones);
        }
        if (instance.mEyeTilt != 0.0f && colorPass && !PortPass3D::ReflectionPass())
        {
            // The first-person body leant about its eyes: the lean, and the shift that keeps the eyes in place.
            float shift[3] = {0.0f, 0.0f, 0.0f};
            EyeTiltPoint(instance, shift, false);
            const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
            ModelUniform3f(gl, uOffset, instance.mX + shift[1] * s, instance.mY + shift[1] * c, instance.mZ + shift[2]);
            ModelUniform2f(gl, uTilt, instance.mEyeTilt, 0.0f);
        }
        else
        {
            ModelUniform3f(gl, uOffset, instance.mX, instance.mY, instance.mZ);
            ModelUniform2f(gl, uTilt, instance.mTilt[0], instance.mTilt[1]);
        }
        ModelUniform1f(gl, uScale, instance.mScale);
        ModelUniform1f(gl, uAngle, instance.mAngle);
        ModelUniform4f(gl, uSkylineA, instance.mSkyline[0], instance.mSkyline[1], instance.mSkyline[2], instance.mSkyline[3]);
        ModelUniform4f(gl, uSkylineB, instance.mSkyline[4], instance.mSkyline[5], instance.mSkyline[6], instance.mSkyline[7]);
        ModelUniform2f(gl, uSkyOpen, instance.mSkyOpen[0], instance.mSkyOpen[1]);
        ModelUniform1f(gl, uProne, 0.0f);
        // A pedestrian wears its sprite's own (already lit) palette; a car and the props are lit by the street.
        ModelUniform1f(gl, uSelfLit, pModel && pModel->mKind == 1 ? 0.62f : 0.0f);
        depthOnly = colorPass && fade < 1.0f && !depthDone && !paneTurn;
        ModelUniform1f(gl, uFade, depthOnly ? 0.0f : fade);
        if (!sModelSkipGl)
        {
            const GLenum wanted = depthDone ? GL_LEQUAL : GL_LESS;
            if (wanted != depthFunc)
            {
                FlushMeshDraws(gl);
                gl.glDepthFunc(wanted);
                depthFunc = wanted;
            }
        }
        // Damage scratches and soot are tied to the body's own space (models.frag.glsl); this per-instance seed,
        // taken from the car's game sprite key, keeps two cars of the same model from wearing the same pattern.
        float seed = 0.0f;
        {
            const void* pSeedKey =
                instance.mFadeKey ? instance.mFadeKey : (instance.mSource ? instance.mSource : instance.mPlanKey);
            if (pSeedKey)
            {
                seed = static_cast<float>((reinterpret_cast<std::uintptr_t>(pSeedKey) >> 5) & 0xFFu) / 255.0f;
            }
            ModelUniform1f(gl, uSeed, seed);
        }
        if (colorPass && sFadeDbg)
        {
            static float sMin = 1e9f, sMax;
            static int sCount;
            if (viewDist < sMin)
            {
                sMin = viewDist;
            }
            if (viewDist > sMax)
            {
                sMax = viewDist;
            }
            if (++sCount >= 40)
            {
                fprintf(stderr, "[fadedbg] last 40 bodies: %.1f .. %.1f cells\n", sMin, sMax);
                sMin = 1e9f;
                sMax = 0.0f;
                sCount = 0;
            }
        }
        // How clear this car's windows are: 1 near by, 0 far off.
        float clearGlass = 0.0f;
        if (colorPass && gpu.mHasCabin && viewDist < glassReach && !PortPass3D::ReflectionClipOn())
        {
            clearGlass = (glassReach - viewDist) / (glassReach * 0.33f);
            clearGlass = clearGlass > 1.0f ? 1.0f : clearGlass;
        }
        // reG2-3D (turn 1067, GitHub #64): the car the eye sits in has clear windows whatever the reach. A phone's tiers
        // (LOW, MEDIUM) set the reach to 0, and the driver looked at dark panes: the first-person view showed no road.
        if (colorPass && gpu.mHasCabin && instance.mEyeInside && !PortPass3D::ReflectionClipOn())
        {
            clearGlass = 1.0f;
        }
        // The low profile's shader has no clear pane (REG2_LOW): from inside, that car's panes are left out. On Vulkan too:
        // its one model pipeline writes depth, and the panes hid every effect outside (see the draw below).
        if (clearGlass > 0.0f && !paneTurn && !depthOnly && !(instance.mEyeInside && (PortShader::LowProfile() || PortPass3D::VulkanOnly())))
        {
            panes.emplace_back(viewDist, order[n]);
        }
        const bool meshLodSkip = colorPass && meshLod > 0.0f && viewDist > meshLod + gpu.mRadius * instance.mScale;
        // A body past REG2_3D_PEDLOD cells (1.6, 0 = never) is drawn with its meshes' far lists: the same vertices,
        // about half the triangles, the surface within 7 mm of the fine one — under a pixel from there. The picture,
        // the sun's map and the lamps' tiles take the same list, so a body's shadow is its own.
        static const float sPedLod = PedLodReach();
        const bool farLists = sPedLod > 0.0f && viewDist > sPedLod;
        // The coarse copy it is drawn with from afar (models3d_lod.inl).
        const int viewLevel = LodLevel(gpu, instance, lodReach, viewDist);
        const int lodLevel = shadowPass || lampPass ? ShadowLodLevel(gpu, viewLevel, lampPass) : viewLevel;
        const std::vector<GpuMesh>& meshes = LodMeshes(gpu, lodLevel);
        const int meshLodMin = (lodLevel < 0 ? gpu.mMaxIndexCount : gpu.mLods[static_cast<size_t>(lodLevel)].mMaxIndexCount) >> 3;
        // Turn 1087: a car's small parts (trim, lamps, handles) are most of its draw calls and throw no shadow of their
        // own past the body's. Where the tier leaves them out of the far picture they stay out of the shadow maps too.
        static const bool sShadowTrim = [] {
            const char* pMeshLod = getenv("REG2_3D_MESHLOD");
            return pMeshLod && *pMeshLod && atof(pMeshLod) > 0.0;
        }();
        const bool shadowTrim = sShadowTrim && !colorPass && !PortPass3D::VulkanOnly() && pModel && pModel->mKind == 0;
        for (size_t m = 0; m < meshes.size(); m++)
        {
            const GpuMesh& range = meshes[m];
            // The ped model carries every hair style, beard, face and garment; a body only wears its own.
            if (!PedWears(instance, range.mPed) || (colorPass && instance.mNoHead && range.mPed.mHead) ||
                (range.mLook.mSet && (instance.mTubes <= 0.0f || !colorPass)))
            {
                continue;
            }
            // The roof patch of a gang's icon: only in the picture and only on a car that wears one. Its clear part would
            // hide the roof from the depth-only draw of a dissolving car.
            const bool emblem = range.mLook.mEmblem;
            // PLAN-VR: from its driver's eyes the tank has a room with windows (carsmith/turret.py) in place of its dome.
            if (instance.mEyeInside ? range.mLook.mLid || (range.mTurret && range.mLook.mCarGlass) : range.mLook.mInside)
            {
                continue;
            }
            if (range.mLook.mRound && !instance.mLoaded)
            {
                continue;
            }
            if (paneTurn ? !range.mLook.mCarGlass : (clearGlass > 0.0f && range.mLook.mCarGlass))
            {
                continue;
            }
            // The seats and the lining behind dark glass: nothing to draw until a door opens, or the eye is in there.
            if (range.mLook.mEnclosed && clearGlass <= 0.0f && viewDist > gpu.mRadius * instance.mScale && instance.mDoors[0] <= 0.0f &&
                instance.mDoors[1] <= 0.0f && instance.mDoors[2] <= 0.0f && instance.mDoors[3] <= 0.0f)
            {
                continue;
            }
            GLuint emblemTex = 0;
            if (emblem)
            {
                emblemTex = colorPass && !depthOnly && instance.mEmblemKey
                                ? CarEmblemTexture(gl, instance.mEmblemKey, instance.mModel)
                                : 0;
                if (!emblemTex)
                {
                    continue;
                }
            }
            if (pModel && LodDrops(gpu, pModel->mKind, lodLevel, range, lodReach, viewDist))
            {
                sStatLodSkipped++;
                continue;
            }
            if (!emblem && (meshLodSkip || shadowTrim) && range.mIndexCount < meshLodMin)
            {
                sStatLodSkipped++;
                continue;
            }
            // Turn 740: the mesh's look (specular, flags, material kind) is the model's own — computed once when the
            // GPU mesh is built; see GpuMesh::Look.
            const GpuMesh::Look& look = range.mLook;
            float colour[3] = {0.72f, 0.72f, 0.78f};
            if (pModel && range.mMaterial >= 0 &&
                static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size())
            {
                const PortModels3D::Material& material = pModel->mMaterials[static_cast<size_t>(range.mMaterial)];
                colour[0] = material.mBaseColor[0];
                colour[1] = material.mBaseColor[1];
                colour[2] = material.mBaseColor[2];
                if (look.mCabin)
                {
                    // Under a roof only the ambient light is left: the dark leathers and carpets are lifted, or a cabin
                    // is a black hole behind its clear windows.
                    for (float& c : colour)
                    {
                        c = powf(c, 0.72f);
                    }
                }
                // A vehicle wears the sprite's own colours too — except the roof beacons, which keep their red,
                // blue or amber lens colour whatever the paint of the car is.
                if (pModel->mKind == 0 && instance.mHasCarColours && look.mBeacon == 0 && !look.mCabin && look.mCarSlot >= 0)
                {
                    // Turn 385: the windows have their own slot (kCarSlotGlass) — the sprite's glass class colour,
                    // the art's own canopy colour in this car's remap. Up to now every glass face was overridden
                    // with a fixed smoked tint because the slot it shared with the trim was the darkest pixel,
                    // which on a green or brown car was dark paint; the glass class is the art's windows, not the
                    // darkest pixel, and a sprite with no glass class keeps the smoked default (ReadCarLook).
                    const int slot = look.mCarSlot;
                    colour[0] = instance.mCarColours[slot][0];
                    colour[1] = instance.mCarColours[slot][1];
                    colour[2] = instance.mCarColours[slot][2];
                }
                // A pedestrian wears the sprite's own colours: the six material slots of the body are the six colours
                // the game would have painted it with.
                if (pModel->mKind == 1)
                {
                    const int slot = range.mPed.mSlot;
                    const int chosen = instance.mHasColours && slot >= 0 ? slot : -1;
                    if (chosen >= 0)
                    {
                        // The model wears the sprite's own colours: the 3D body is the pedestrian the top-down view
                        // draws. REG2_3D_PEDMUTE pulls them towards grey for an A/B (1 = untouched, 0 = grey).
                        static const float sPedMute =
                            getenv("REG2_3D_PEDMUTE") ? static_cast<float>(atof(getenv("REG2_3D_PEDMUTE"))) : 1.0f;
                        const float* pColour = instance.mColours[chosen];
                        const float luma = 0.299f * pColour[0] + 0.587f * pColour[1] + 0.114f * pColour[2];
                        for (int c = 0; c < 3; c++)
                        {
                            colour[c] = luma + (pColour[c] - luma) * sPedMute;
                        }
                    }
                    else if (material.mName)
                    {
                        // The details the sprite palette has no slot for (a face at 18 by 16 pixels has no room for
                        // lips or an iris) are shades of the slots it does have: the lips are the skin pulled
                        // towards red and darkened, the iris and the beard the hair colour, the sole the shoe
                        // darkened. They follow the pedestrian they are on, or one man's mouth would be another
                        // man's colour.
                        const bool lip = look.mPedDetail == 1;
                        const bool iris = look.mPedDetail == 2;
                        const bool sole = look.mPedDetail == 3;
                        const bool beard = look.mPedDetail == 4 || look.mPedDetail == 5;
                        const bool stubble = look.mPedDetail == 5;
                        const bool brow = look.mPedDetail == 6;
                        if (instance.mHasColours && look.mPedDetail == 7)
                        {
                            // The checks: the garment's own colour with the light thread of the weave in it.
                            const float thread[3] = {0.62f, 0.60f, 0.42f};
                            for (int c = 0; c < 3; c++)
                            {
                                colour[c] = 0.68f * instance.mColours[6][c] + 0.32f * thread[c];
                            }
                        }
                        if (instance.mHasColours && look.mPedDetail == 8)
                        {
                            // The redneck's cap: grey in the art, but seen from above it stands where the sprite draws
                            // his red or blond hair, so it is a worn cloth of that colour.
                            const float grey[3] = {0.105f, 0.110f, 0.120f};
                            for (int c = 0; c < 3; c++)
                            {
                                colour[c] = 0.55f * instance.mColours[3][c] + 0.45f * grey[c];
                            }
                        }
                        if (instance.mHasColours && look.mPedDetail == 10)
                        {
                            // The short hair along the hairline: skin where it ends, the shade baked into the model darkens it
                            // to the hair's colour where it goes under it.
                            for (int c = 0; c < 3; c++)
                            {
                                colour[c] = 0.84f * instance.mColours[2][c] + 0.14f * instance.mColours[3][c];
                            }
                        }
                        if (instance.mHasColours && look.mPedDetail == 9)
                        {
                            // Ink under the skin: the skin shows through it.
                            for (int c = 0; c < 3; c++)
                            {
                                colour[c] = 0.70f * colour[c] + 0.30f * instance.mColours[2][c];
                            }
                        }
                        if (instance.mHasColours && (lip || iris || sole || beard || brow))
                        {
                            const int source = lip ? 2 : (sole ? 4 : 3);
                            for (int c = 0; c < 3; c++)
                            {
                                colour[c] = instance.mColours[source][c];
                            }
                            const float luma = 0.299f * colour[0] + 0.587f * colour[1] + 0.114f * colour[2];
                            if (lip)
                            {
                                // The skin's own colour with more blood in it.
                                colour[0] = instance.mColours[2][0] * 0.82f;
                                colour[1] = instance.mColours[2][1] * 0.70f;
                                colour[2] = instance.mColours[2][2] * 0.76f;
                            }
                            else if (stubble)
                            {
                                // Stubble is a shadow, not a beard: the skin with a little of the hair in it. How dark
                                // it is comes from the shade baked into the model, which fades out at its edge.
                                // Cut hair under the skin is greyer than it: without that a dark shade on it reads as red.
                                const float* pSkin = instance.mColours[2];
                                const float grey = 0.299f * pSkin[0] + 0.587f * pSkin[1] + 0.114f * pSkin[2];
                                for (int c = 0; c < 3; c++)
                                {
                                    colour[c] = 0.97f * (0.84f * pSkin[c] + 0.16f * grey);
                                }
                            }
                            else if (brow)
                            {
                                // Skin with hair over it: the shade baked into the model is its thickness.
                                for (int c = 0; c < 3; c++)
                                {
                                    colour[c] = 0.42f * instance.mColours[2][c] + 0.50f * instance.mColours[3][c];
                                }
                            }
                            else if (iris && luma <= 0.16f)
                            {
                                // Under dark hair a brown eye, not a black one: it has to part from the pupil.
                                const float brown[3] = {0.30f, 0.19f, 0.11f};
                                for (int c = 0; c < 3; c++)
                                {
                                    colour[c] = 0.75f * brown[c] + 0.35f * colour[c];
                                }
                            }
                            else if (iris && luma > 0.16f)
                            {
                                // A blond's eyes are not yellow nor a medic's green: only the depth is the hair's.
                                colour[0] = 0.16f + 0.10f * colour[0];
                                colour[1] = 0.17f + 0.10f * colour[1];
                                colour[2] = 0.18f + 0.10f * colour[2];
                            }
                            else
                            {
                                const float keep = beard ? 0.92f : (iris ? 0.85f : 0.45f);
                                for (int c = 0; c < 3; c++)
                                {
                                    colour[c] *= keep;
                                }
                            }
                            for (int c = 0; c < 3; c++)
                            {
                                colour[c] = colour[c] < 0.0f ? 0.0f : (colour[c] > 1.0f ? 1.0f : colour[c]);
                            }
                        }
                    }
                }
                // An authored object wears the colours the game's sprite gives it: the phone booth's frame is the
                // phone's gang colour and its handset the colour of the handset in the frame the game is showing.
                if (pModel->mKind == 2 && instance.mHasColours)
                {
                    const int slot = look.mObjSlot;
                    if (slot >= 0)
                    {
                        colour[0] = instance.mColours[slot][0];
                        colour[1] = instance.mColours[slot][1];
                        colour[2] = instance.mColours[slot][2];
                    }
                }
                // A window's glass still casts its shadow, but it is pushed `glassPush` into the body in the depth
                // passes: the panes are laid a couple of millimetres off the cabin, and with their own depth the
                // paint under them picked up the pane's shadow as a thin bar along its edge (the dark sticks
                // standing out of the roof rails and the bonnet, turn 253). Pushed inside the body, a pane over
                // paint never reaches the map ahead of the paint, while a canopy that IS the body's surface — the
                // bubble, the teardrop/Schmidt, the beetle dome — casts its own silhouette.
                ModelUniform1f(gl, uShadowPush, (look.mCarGlass && (shadowPass || lampPass)) ? glassPush : 0.0f);
            }
            ModelUniform3f(gl, uColour, colour[0], colour[1], colour[2]);
            // The glow belongs to the object's handset material only (slot 3), never to its frame, body or sign.
            float glow = 0.0f;
            float glowColour[3] = {1.0f, 0.45f, 0.14f};
            // A car's lamps: the game's own delta bits say when the sprite draws the lit headlights and the brake
            // lights (Car::SetHeadlightDeltas / UpdateBrakeLights), and the lens meshes of the model light up with
            // them — white at the front, red at the back — so a model in the dark reads the same as its sprite.
            if (look.mGlowKind != 0)
            {
                if (look.mGlowKind == 1)
                {
                    // The taxi's roof sign: the game's own taxi-light bit, BottomLeftRoofLight_15 (turn 699).
                    // Car::UpdateTaxiLight sets it while the engine runs with no passenger aboard and clears it
                    // with a passenger on board, and the top-down sprite then draws its lit sign delta; the model
                    // glows warm yellow with the bit and stays a dull sign without it — the sign used to ride the
                    // headlamp material, so it lit up with the headlights and went dark with them.
                    const bool lit = (instance.mDamageBits & (1u << 15)) != 0u;
                    glow = lit ? 1.0f : 0.0f;
                    glowColour[0] = 1.00f;
                    glowColour[1] = 0.84f;
                    glowColour[2] = 0.34f;
                    if (!lit)
                    {
                        for (int c = 0; c < 3; c++)
                        {
                            colour[c] *= 0.55f;
                        }
                        ModelUniform3f(gl, uColour, colour[0], colour[1], colour[2]);
                    }
                }
                else if (look.mGlowKind == 2)
                {
                    glow = instance.mLampRear * 0.95f;
                    glowColour[0] = 1.00f;
                    glowColour[1] = 0.16f;
                    glowColour[2] = 0.09f;
                }
                else
                {
                    glow = instance.mLampFront * 0.85f;
                    glowColour[0] = 1.00f;
                    glowColour[1] = 0.93f;
                    glowColour[2] = 0.76f;
                }
            }
            if (look.mObjSlot == 3)
            {
                glow = instance.mGlow;
            }
            // A traffic light's lit lens (slot 2): the lamp glows in its own colour — the hook reads it from the
            // lighting sprite the game switched to for the current phase.
            if (look.mObjSlot == 2)
            {
                glow = instance.mGlow;
                glowColour[0] = instance.mColours[2][0];
                glowColour[1] = instance.mColours[2][1];
                glowColour[2] = instance.mColours[2][2];
            }
            // A pickup's own light: the molotov's burning rag, the shocker's live coil, the powerup medal's glowing
            // emblem (pwr_glow) — the same pulse the weapon in the hand uses, so a pickup and a carried gun match.
            if (look.mPickup)
            {
                float tint[3];
                const float value = PickupGlow(pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName, colour,
                                               tint);
                if (value > 0.001f)
                {
                    glow = value;
                    glowColour[0] = tint[0];
                    glowColour[1] = tint[1];
                    glowColour[2] = tint[2];
                }
            }
            if (look.mBeacon != 0 && !instance.mSiren)
            {
                // The car's emergency lights are off (a parked police car, an ambulance on a quiet street): the roof
                // lightbar is a dark plastic lens, not a flashing beacon. Only a car that actually runs its siren
                // (Car::AreEmergencyLightsOn) pulses below.
                glow = 0.0f;
                for (int c = 0; c < 3; c++)
                {
                    colour[c] *= 0.42f;
                }
                ModelUniform3f(gl, uColour, colour[0], colour[1], colour[2]);
            }
            else if (look.mBeacon != 0)
            {
                // Emergency lightbars: red and blue lenses flash alternately on the frame clock, offset by the
                // car's own key so a row of police cars does not blink in lockstep (its position would change the
                // pace of a driving one); a fire truck's amber beacon turns with a slower, softer pulse.
                const float offset =
                    static_cast<float>((reinterpret_cast<uintptr_t>(instance.mFadeKey) >> 4) & 63) * 0.1f;
                if (look.mBeacon == 1)
                {
                    const float wave = sinf(sClock * 8.0f + offset);
                    glow = 0.14f + 0.86f * (wave > 0.0f ? wave * wave : 0.0f);
                    glowColour[0] = 1.00f;
                    glowColour[1] = 0.09f;
                    glowColour[2] = 0.07f;
                }
                else if (look.mBeacon == 2)
                {
                    const float wave = -sinf(sClock * 8.0f + offset);
                    glow = 0.14f + 0.86f * (wave > 0.0f ? wave * wave : 0.0f);
                    glowColour[0] = 0.10f;
                    glowColour[1] = 0.30f;
                    glowColour[2] = 1.00f;
                }
                else
                {
                    const float wave = 0.5f + 0.5f * sinf(sClock * 4.5f + offset);
                    glow = 0.30f + 0.70f * wave * wave;
                    glowColour[0] = 1.00f;
                    glowColour[1] = 0.46f;
                    glowColour[2] = 0.05f;
                }
                // The lens that is off goes dark instead of staying its bright red/blue paint: without this both
                // halves of the bar read as lit and the flash was only a slight brightness wobble.
                for (int c = 0; c < 3; c++)
                {
                    colour[c] *= 0.14f + 0.86f * glow;
                }
                ModelUniform3f(gl, uColour, colour[0], colour[1], colour[2]);
            }
            ModelUniform1f(gl, uGlow, glow);
            ModelUniform3f(gl, uGlowColour, glowColour[0], glowColour[1], glowColour[2]);
            // The painted panels wear the sprite's plan (the mask in the shader decides which pixels are lacquer);
            // the glass is the material's own tint and reads nothing of the picture. The tyres, rims, chrome and
            // lamps keep their own materials, painted from the sprite's dark and bright palette entries.
            ModelUniform1f(gl, uPlanPaint, planActive && look.mPlanPaint ? 1.0f : 0.0f);
            ModelUniform1f(gl, uDamage, instance.mDamage);
            // The crush belongs to the bodywork: a tyre or a rim inside the crushed corner would be pulled away from
            // its own wheel arch, so the wheels keep their shape and the wing folds around them.
            // "rim" is tested with "trim" excluded: the substring is in every seal, grille and arch liner too, and
            // the old test froze those with the wheels while the knocked corner of the body folded in around them.
            const bool wheelMat = look.mWheel;
            if (instance.mSprung)
            {
                const float* pTilt = wheelMat ? instance.mWheelTilt : instance.mTilt;
                ModelUniform3f(gl, uOffset, instance.mX, instance.mY, instance.mZ - (wheelMat ? instance.mHeave : 0.0f));
                ModelUniform2f(gl, uTilt, pTilt[0], pTilt[1]);
            }
            ModelUniform4f(gl, uDent, wheelMat ? 0.0f : dentFR, wheelMat ? 0.0f : dentFL, wheelMat ? 0.0f : dentRR,
                           wheelMat ? 0.0f : dentRL);
            // Turn 1033: -1 is the inside of a closed cabin and who sits in it (the headlights of the cars around it).
            const bool inCabin = (look.mCabin && look.mEnclosed) || (pHost && sModels[static_cast<size_t>(pHost->mModel)].mShut);
            ModelUniform1f(gl, uGlass, look.mCarGlass ? 1.0f + clearGlass : inCabin ? -1.0f : 0.0f);
            ModelUniform1f(gl, uGrime, look.mGrime ? 1.0f : 0.0f);
            // Car material micro-detail: tyres, lamp lenses and plastic trim have no sprite uv of their own, so the
            // shader gives them a pattern instead of one flat colour — a tiling tile where one loaded (car_tyre,
            // car_trim, car_paint on unit 11), the model-space procedural fallback otherwise.
            // A pedestrian's skin is -1: its baked shade also carries the blood under it (models.frag.glsl).
            float matKind = look.mPedSkin ? -1.0f : look.mMatKind;
            if (look.mPedDetail == 10 && instance.mHasColours)
            {
                // The hairline's fade: how dark the hair is beside the skin it begins on, for the shader to end in.
                const auto luma = [&instance](int slot) {
                    return 0.299f * instance.mColours[slot][0] + 0.587f * instance.mColours[slot][1] + 0.114f * instance.mColours[slot][2];
                };
                matKind = -6.0f - 0.5f * std::min(std::max(luma(3) / std::max(luma(2), 0.05f), 0.02f), 0.95f);
            }
            ModelUniform1f(gl, uMatKind, matKind);
            // The detail tiles on unit 11 (uDetail), one for the range being drawn:
            //  - pedestrians: the renderer owns the textures (PedDetail). The fabric slots (shirt, pants, sleeve)
            //    sample the woven tile, the vest and the gear the leather grain, the shoes a lighter touch of it,
            //    the skin the pore tile and the hair the strand tile — sampled with the model's own uv. uCloth is
            //    only how strongly the texel modulates the palette colour; without a loaded tile it stays 0 and the
            //    material keeps its flat colour.
            //  - cars: the three tiling tiles of the car materials (tools/atlas/detail_textures.py): the paint
            //    flake (uMatKind 5), the tyre tread (1) and the trim grain (4). Their texels are grey deltas around
            //    0.5 and uCloth carries the swing the shader multiplies the albedo by; the shader picks the uv
            //    (triplanar in model space for paint and trim, the wheel's own tread uv for the tyre).
            {
                float cloth = 0.0f;
                int tile = -1;
                int carTile = -1;
                // REG2_3D_NOCARDETAIL=1: the A/B off switch for the car tiles — the materials fall back to the
                // procedural patterns the shader computes from the model position.
                static const bool sNoCarDetail = getenv("REG2_3D_NOCARDETAIL") != nullptr;
                if (pModel && pModel->mKind == 0 && !sNoCarDetail)
                {
                    if (matKind > 0.5f && matKind < 1.5f)
                    {
                        carTile = kCarDetailTyre;
                        cloth = 0.40f;
                    }
                    else if (matKind > 3.5f && matKind < 4.5f)
                    {
                        carTile = kCarDetailTrim;
                        cloth = 0.20f;
                    }
                    else if (matKind > 4.5f && matKind < 5.5f)
                    {
                        carTile = kCarDetailPaint;
                        cloth = 0.22f;
                    }
                }
                if (pModel && pModel->mKind == 1)
                {
                    const int slot = range.mPed.mSlot;
                    if (slot == 0 || slot == 1 || slot == 5)
                    {
                        tile = kPedDetailCloth;
                        cloth = 1.0f;
                        // Trousers are jeans, but not under a suit, a coat, a uniform or a robe.
                        if (slot == 1 && (instance.mOutfit & (kPedSuit | kPedLongCoat | kPedDutyBelt | kPedLab | kPedKrishna |
                                                              kPedShorts)) == 0u)
                        {
                            tile = kPedDetailDenim;
                        }
                    }
                    else if (slot == 6 || slot == 7)
                    {
                        tile = kPedDetailLeather;
                        cloth = 1.0f;
                        // Turn 977: the cloth outerwear (the hoodie, the sweater, the long coat, the overshirt) takes
                        // the weave tile; the leather jacket and the bomber keep the grain.
                        const char* pMatName =
                            range.mMaterial >= 0 &&
                                    static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size()
                                ? pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName
                                : nullptr;
                        if (slot == 6 && pMatName != nullptr &&
                            (strstr(pMatName, "ped_hoodie") != nullptr || strstr(pMatName, "ped_sweater") != nullptr ||
                             strstr(pMatName, "ped_coat") != nullptr || strstr(pMatName, "ped_overshirt") != nullptr ||
                             strstr(pMatName, "ped_suit") != nullptr || strstr(pMatName, "ped_sleeve_suit") != nullptr))
                        {
                            tile = kPedDetailCloth;
                            if (strstr(pMatName, "ped_hoodie") != nullptr || strstr(pMatName, "ped_sweater") != nullptr)
                            {
                                tile = kPedDetailKnit;
                            }
                        }
                    }
                    else if (slot == 4)
                    {
                        tile = kPedDetailLeather;
                        cloth = 0.6f;
                    }
                    else if (slot == 2)
                    {
                        tile = kPedDetailSkin;
                        cloth = 1.0f;
                    }
                    else if (slot == 3)
                    {
                        tile = look.mPedHat ? kPedDetailKnit : kPedDetailHair;
                        cloth = 1.0f;
                    }
                }
                // Unit 11 keeps the bumper sheet unless this range wears a tile of its own: a range without one
                // (a bumper bar, a chrome part, a lamp) would otherwise read the previous range's tile — the
                // model's materials run paint, trim, tyre ... bumper, so the bar came after the car tiles.
                GLuint detailId = sDetailTex.mLoaded ? sDetailTex.mId : 0;
                if (tile >= 0 && sPedDetail[tile].mLoaded)
                {
                    detailId = sPedDetail[tile].mId;
                }
                else if (tile >= 0)
                {
                    cloth = 0.0f;
                }
                if (carTile >= 0 && sCarDetail[carTile].mLoaded)
                {
                    detailId = sCarDetail[carTile].mId;
                }
                else if (carTile >= 0)
                {
                    cloth = 0.0f;
                }
                ModelActiveTexture(gl, 11);
                ModelBindTexture(gl, detailId);
                ModelActiveTexture(gl, 0);
                ModelUniform1f(gl, uCloth, cloth);
            }
            // The game's own lamp bits (FrontRightHeadlight_6, FrontLeftHeadlight_23, BottomLeftRoofLight_15) on the
            // translucent materials — the glass and the lenses.
            // A smashed lamp: the game's damage patches (BottomRightDamage_2 / BottomLeftDamage_3 on the front
            // corners, TopLeftDamage_0 / TopRightDamage_1 on the rear) mean the lens is broken, so it stays dark
            // even while the car's other lamp is lit. The delta bits themselves only say "this lamp is on", which
            // is why a lit headlight used to be dressed down as a broken one.
            {
                // Turn 1125: each lamp of the pair by itself (LampsOut): 1 and 2 the smashed ones, 4 and 8 the ones
                // without light, which the shader tells apart by the side of the body they are on.
                int lampsOut = 0;
                if (look.mLampBroken != 0 && instance.mHasCarColours)
                {
                    const bool front = look.mLampBroken == 2;
                    const float side = front ? pModel->mLampFrontSide : pModel->mLampRearSide;
                    lampsOut = LampsOut(instance, front, side, true) | (LampsOut(instance, front, side, false) << 2);
                }
                ModelUniform1f(gl, uLampBroken, static_cast<float>(lampsOut));
            }
            ModelUniform1f(gl, uSpecStrength, look.mSpec);
            ModelUniform1f(gl, uShininess, look.mShininess);
            if (look.mPickup)
            {
                ModelUniform1f(gl, uSelfLit, look.mSelfLit);
            }
            // A bumper bar reads our own rubber texture through the model's own uv (nothing of the sprite), and only
            // while that texture loaded: without it the bar falls back to the plan like the rest of the body.
            ModelUniform1f(gl, uBumper, look.mBumper && sDetailTex.mLoaded ? 1.0f : 0.0f);
            // Metallic lacquer on a car's painted panels only (the body, the doors, the turret): glass is already a
            // different branch of the shader, and rubber, chrome and lamps keep their own looks. The lacquer reflects
            // the street at 1.0; chrome and the rims are a real metal and reflect it harder (the shader's mirror term
            // is multiplied by this); everything else is a dielectric and takes none.
            {
                static const bool sNoMetal = getenv("REG2_3D_NOMETAL") != nullptr;
                ModelUniform1f(gl, uMetal, sNoMetal ? 0.0f : look.mMetal);
            }
            // A door panel: swung / slid / folded by the open fraction the game's own Car_Door keeps. The hinge,
            // the side and the motion are the mesh's own (BuildModel), so the same code opens every door of every
            // model: uDoorLift 0 = swing about a vertical hinge (uDoorAngle in radians, the door's own final angle
            // from the sprite's frames), 1 = lift about the roof line, 2 = ramp folding down about its bottom
            // edge (uDoorHinge is (y, z)); uDoorSlide != 0 = the panel slides along the body by that many cells
            // times the open fraction (uDoorAngle is the bare open fraction).
            if (range.mDoor >= 0)
            {
                const float open = instance.mDoors[range.mDoor & 3];
                if (range.mSlide)
                {
                    ModelUniform1f(gl, uDoorAngle, open);
                    ModelUniform2f(gl, uDoorHinge, 0.0f, 0.0f);
                    ModelUniform1f(gl, uDoorLift, 0.0f);
                    ModelUniform1f(gl, uDoorSlide, range.mSlideCells);
                }
                else
                {
                    const float swing = range.mSwing > 0.0f ? range.mSwing : 1.30f;
                    ModelUniform1f(gl, uDoorAngle, range.mRamp ? open * 1.5708f : open * range.mDoorSide * range.mTurn * swing);
                    ModelUniform2f(gl, uDoorHinge, range.mDoorHinge[0], range.mDoorHinge[1]);
                    ModelUniform1f(gl, uDoorLift, range.mRamp ? 2.0f : (range.mLift ? 1.0f : -range.mFold));
                    ModelUniform1f(gl, uDoorSlide, 0.0f);
                }
            }
            else
            {
                ModelUniform1f(gl, uDoorAngle, 0.0f);
                ModelUniform2f(gl, uDoorHinge, 0.0f, 0.0f);
                ModelUniform1f(gl, uDoorLift, 0.0f);
                ModelUniform1f(gl, uDoorSlide, 0.0f);
            }
            // The steering wheel and the handbrake's lever turn as they stand.
            const bool steered = range.mSteering && instance.mSteering != 0.0f;
            const bool braked = range.mBrake && (range.mBrake == 2 ? instance.mFire : instance.mBrake) != 0.0f;
            const bool dialled = range.mDial != 0;
            if (steered || braked || dialled)
            {
                float turn[16];
                if (dialled)
                {
                    DialMatrix(*pModel, instance, range.mDial, turn);
                }
                else if (steered)
                {
                    SteeringMatrix(*pModel, instance.mSteering, turn);
                }
                else
                {
                    LeverMatrix(*pModel, instance, range.mBrake, turn);
                }
                ModelUniformMatrix4fv(gl, uAttachMatrix, 1, GL_FALSE, turn);
                ModelUniform1f(gl, uAttach, 2.0f);
            }
            if (range.mTurret)
            {
                ModelUniform1f(gl, uTurretAngle, instance.mTurretAngle);
                ModelUniform2f(gl, uTurretPivot, range.mTurretPivot[0], range.mTurretPivot[1]);
            }
            else
            {
                ModelUniform1f(gl, uTurretAngle, 0.0f);
                ModelUniform2f(gl, uTurretPivot, 0.0f, 0.0f);
            }
            if (emblem)
            {
                ModelUniform1f(gl, uHasTexture, 1.0f);
                ModelUniform1f(gl, uPlanTex, 0.0f);
                ModelBindTexture(gl, emblemTex);
            }
            // A picture tube: the shader draws its picture (Crt) from the numbers in uPaint, which only a car's painted panels
            // read otherwise, in the phosphor's colour. The clock starts over before a float loses its hundredths.
            if (look.mTube != 0)
            {
                const float turned = fmodf(instance.mAngle * 57.29578f + 90.0f, 360.0f); // 0 north, as on the map
                const bool onMap = look.mTube == kTubeMap;
                sTubesDrawn |= 1u << (look.mTube - 1);
                if (onMap)
                {
                    sTubeMap.mDrawn = SDL_GetTicks();
                    ModelBindTexture(gl, TubeMapTexture(gl));
                    ModelUniform1f(gl, uSeed, sTubeMap.mTo);
                }
                // The gun over the hull: the turret's turn against it in degrees, to the right above nought (the game's angles go left).
                const float aim = remainderf(-instance.mTurretAngle * 57.29578f, 360.0f);
                const int heading = static_cast<int>(turned < 0.0f ? turned + 360.0f : turned) % 360;
                // The heading's whole degrees and the car's state share a number, the picture and the glass's shape another.
                ModelUniform3f(gl, uPaint, look.mTube == kTubeFare ? instance.mTrip : (look.mTube == kTubeRadio ? sTubeRadio : (onMap ? sTubeMap.mAt : (look.mTube == kTubeGun ? aim : instance.mSpeed))),
                               static_cast<float>(heading) + 0.98f * std::min(1.0f, std::max(0.0f, instance.mHealth)),
                               fmodf(static_cast<float>(sClock), 512.0f));
                ModelUniform1f(gl, uMatKind, look.mMatKind + 0.1f * range.mAspect);
                ModelUniform3f(gl, uGlowColour, colour[0], colour[1], colour[2]);
                ModelUniform1f(gl, uGlow, instance.mTubes);
            }
            // What a tube throws on the cabin round it and on who sits there: strongest by night, when nothing else lights them.
            const Instance& inCar = pHost ? *pHost : instance;
            const GpuModel& litCar = pHost ? sModels[static_cast<size_t>(pHost->mModel)] : gpu;
            const bool tubeLit = colorPass && viewDist < 6.0f && look.mTube == 0 && (pHost || look.mCabin) && inCar.mWreck == 0.0f &&
                                 litCar.mTubeLight[0] + litCar.mTubeLight[1] + litCar.mTubeLight[2] > 0.0f && inCar.mTubes > 0.4f;
            if (tubeLit)
            {
                float at[3];
                CarLampWorld(inCar, litCar.mTubeAt, at);
                ModelUniform3f(gl, uRimBand, at[0], at[1], at[2]);
                ModelUniform3f(gl, uGlowColour, litCar.mTubeLight[0], litCar.mTubeLight[1], litCar.mTubeLight[2]);
                ModelUniform1f(gl, uLampBroken, -1.0f);
            }
            const int code = lodLevel < 0 ? static_cast<int>(m) : LodCode(lodLevel, m);
            const bool farList = farLists && range.mFarCount > 0;
            const int drawCount = farList ? range.mFarCount : range.mIndexCount;
            const int drawFirst = farList ? range.mIndexCount : 0;
            sStatTriangles += static_cast<unsigned int>(drawCount / 3);
            if (sStatsOn && pModel)
            {
                // By the model (kind * 1000 + number), in the picture and in the shadow maps, with its nearest distance.
                StatModel& stat = sStatModels[pModel->mKind * 1000 + pModel->mNumber];
                (colorPass ? stat.mSeen : stat.mShadow) += static_cast<unsigned int>(drawCount / 3);
                stat.mNear = std::min(stat.mNear, viewDist);
            }
#if defined(REG2_VK3D)
            if (PortVkModels::Capturing())
            {
                CaptureModelDraw(gl, instance.mModel, code, drawCount, drawFirst);
            }
#endif
            const int before = dbg ? (int)gl.glGetError() : 0;
            if (!PortPass3D::VulkanOnly())
            {
                sStatDraws++;
                // The panes the eye looks out through leave no depth: the effects come after them, and the water of the
                // fire truck, the shots, the flames and the rain were gone from the picture inside a cabin.
                const bool ownPane = paneTurn && instance.mEyeInside;
                if (ownPane)
                {
                    gl.glDepthMask(GL_FALSE);
                }
                const GLuint vao = MeshVao(gl, meshes, m, instance.mModel, lodLevel);
                DrawMesh(gl, vao, farList ? range.mFirstFar : range.mFirstIndex, drawCount);
                if (ownPane)
                {
                    gl.glDepthMask(GL_TRUE);
                }
            }
            if (dbg)
            {
                const int after = (int)gl.glGetError();
                if (before || after)
                {
                    fprintf(stderr, "[modeldbg] mesh %zu: count %d err before %d after %d\n", m, range.mIndexCount,
                            before, after);
                }
            }
            if (emblem)
            {
                ModelUniform1f(gl, uHasTexture, textured ? 1.0f : 0.0f);
                ModelUniform1f(gl, uPlanTex, planActive ? 1.0f : 0.0f);
                ModelBindTexture(gl, sprite);
            }
            if (look.mTube != 0)
            {
                ModelUniform3f(gl, uPaint, carSheet ? 0.0f : instance.mCarColours[0][0], carSheet ? 0.0f : instance.mCarColours[0][1],
                               carSheet ? 0.0f : instance.mCarColours[0][2]);
                if (look.mTube == kTubeMap)
                {
                    ModelBindTexture(gl, sprite);
                    ModelUniform1f(gl, uSeed, seed);
                }
            }
            if (tubeLit)
            {
                ModelUniform3f(gl, uRimBand, rimReady ? bands.mRimColumns : 1.0f, rimReady ? bands.mEndRear : 1.0f,
                               rimReady ? bands.mEndFront : 1.0f);
            }
            if (steered || braked || dialled)
            {
                ModelUniform1f(gl, uAttach, 0.0f);
            }
        }
        // The gun in the hand: the weapon model hangs off the right hand's joint, so it follows the arm as the body
        // carries it, raises it to aim and fires. It goes through the same program as the body, with the hand's own
        // joint matrix in place of skinning, so it lands in the shadow and lamp passes too.
        // The second turn is for what a VR player's left hand holds beside it (OwnHand::mHolds).
        const int leftHolds = instance.mOwnHands ? sOwnBody.mHand[0].mHolds : -1;
        // And the third for the gun in the holster.
        const int stowed = instance.mOwnHands ? sOwnBody.mStowed : -1;
        // And the fourth for a magazine that falls.
        const int loose = instance.mOwnHands ? sOwnBody.mLoose : -1;
        // And the fifth for what the right hand holds in place of a gun (a phone's receiver).
        const int rightHolds = instance.mOwnHands ? sOwnBody.mHand[1].mHolds : -1;
        // And the sixth for a cigarette thrown away.
        const int stub = instance.mOwnHands ? sOwnBody.mStub : -1;
        for (int held = 0; held < 6 && pModel && pModel->mKind == 1 && pPose && !instance.mProne; held++)
        {
            const int variant = held == 0 ? (instance.mOwnHands && sOwnBody.mNoGun ? -1 : instance.mWeaponModel) : (held == 1 ? leftHolds : (held == 2 ? stowed : (held == 3 ? loose : (held == 4 ? rightHolds : stub))));
            int weaponModel = variant >= 0 ? PortModels3D::FindWeapon(variant) : -1;
            if (held == 0 && instance.mOwnHands && sOwnBody.mGunOpen)
            {
                // The same gun without its magazine (weapons.py, OPEN), for those whose magazine shows.
                const int open = PortModels3D::FindWeapon(variant + 30);
                weaponModel = open >= 0 ? open : weaponModel;
            }
            if (weaponModel >= 0)
            {
                BuildModel(gl, weaponModel);
                const PortModels3D::Model* pWeapon = PortModels3D::Get(weaponModel);
                if (pWeapon && static_cast<size_t>(weaponModel) < sModels.size())
                {
                    const GpuModel& weaponGpu = sModels[static_cast<size_t>(weaponModel)];
                    ModelUniform1f(gl, uAttach, 1.0f);
                    // weapon_type 10 (the paired pistols) is the same model in both fists: the right hand takes it
                    // as it is, the left its mirror image (PairedHandMatrix). The shader's mat3 carries the normals
                    // through it and nothing in the model pass is culled, so the reversed winding does not tell.
                    float pairedAttach[16];
                    PairedHandMatrix(pPose->mLeftHand, pairedAttach);
                    if (held == 2)
                    {
                        StowedMatrix(instance, sOwnBody.mStowAt, sOwnBody.mStowAhead, sOwnBody.mStowTop, OwnScale(variant), pairedAttach);
                    }
                    else if (held == 3)
                    {
                        StowedMatrix(instance, sOwnBody.mLooseAt, sOwnBody.mLooseAhead, sOwnBody.mLooseTop, OwnScale(variant), pairedAttach);
                    }
                    else if (held == 5)
                    {
                        StowedMatrix(instance, sOwnBody.mStubAt, sOwnBody.mStubAhead, sOwnBody.mStubTop, OwnScale(variant), pairedAttach);
                    }
                    const int weaponHands = held == 0 && instance.mWeaponModel == 10 ? 2 : 1;
                    for (int weaponHand = 0; weaponHand < weaponHands; weaponHand++)
                    {
                        ModelUniformMatrix4fv(gl, uAttachMatrix, 1, GL_FALSE,
                                              (weaponHand == 0 && held == 0) || held == 4 ? pPose->mHand : pairedAttach);
                        ModelUniform1f(gl, uHasTexture, 0.0f);
                        ModelUniform1f(gl, uPlanTex, 0.0f);
                        ModelUniform1f(gl, uPlanPaint, 0.0f);
                        ModelUniform1f(gl, uCloth, 0.0f);
                        ModelUniform1f(gl, uGrime, 0.0f);
                        ModelUniform1f(gl, uGlass, 0.0f);
                        ModelUniform1f(gl, uSeed, 0.0f);
                        ModelUniform1f(gl, uMatKind, 0.0f);
                        ModelUniform1f(gl, uGlow, 0.0f);
                        ModelUniform1f(gl, uDamage, 0.0f);
                        ModelUniform1f(gl, uLampBroken, 0.0f);
                        ModelUniform1f(gl, uBumper, 0.0f);
                        ModelUniform1f(gl, uMetal, 0.0f);
                        ModelUniform1f(gl, uSelfLit, 0.0f);
                        ModelUniform1f(gl, uProne, 0.0f);
                        ModelUniform4f(gl, uDent, 0.0f, 0.0f, 0.0f, 0.0f);
                        ModelUniform1f(gl, uWreck, 0.0f);
                        ModelUniform1f(gl, uCrack, 0.0f);
                        ModelUniform1f(gl, uDoorAngle, 0.0f);
                        ModelUniform2f(gl, uDoorHinge, 0.0f, 0.0f);
                        ModelUniform1f(gl, uDoorLift, 0.0f);
                        ModelUniform1f(gl, uDoorSlide, 0.0f);
                        ModelUniform1f(gl, uTurretAngle, 0.0f);
                        ModelUniform2f(gl, uTurretPivot, 0.0f, 0.0f);
                        const int weaponLevel = weaponGpu.mLods.empty() ? -1 : viewLevel;
                        const std::vector<GpuMesh>& weaponMeshes = LodMeshes(weaponGpu, weaponLevel);
                        for (size_t m = 0; m < weaponMeshes.size(); m++)
                        {
                            const GpuMesh& range = weaponMeshes[m];
                            float colour[3] = {0.19f, 0.19f, 0.21f};
                            float spec = 0.16f;
                            float shininess = 48.0f;
                            float weaponSelfLit = 0.0f;
                            float weaponGlow = 0.0f;
                            float weaponGlowColour[3] = {1.00f, 0.52f, 0.14f};
                            int weaponTile = -1;
                            if (range.mMaterial >= 0 &&
                                static_cast<size_t>(range.mMaterial) < pWeapon->mMaterials.size())
                            {
                                const PortModels3D::Material& material =
                                    pWeapon->mMaterials[static_cast<size_t>(range.mMaterial)];
                                colour[0] = material.mBaseColor[0];
                                colour[1] = material.mBaseColor[1];
                                colour[2] = material.mBaseColor[2];
                                // How the surface answers the light: one weapon model is steel, blued steel, brass,
                                // glass and wood all at once (tools/models/blender/build_weapon.py names its materials
                                // for them), and one specular for all of them made the wooden stock shine like a
                                // slide. The lit parts (the molotov's rag, the shocker's coil) light themselves, as
                                // they do on the same gun lying on the street.
                                const char* pMatName = material.mName;
                                PickupSpec(pMatName, spec, shininess);
                                weaponSelfLit = PickupSelfLit(pMatName);
                                // Only the parts that actually glow keep the self-lit lift; the steel of the gun
                                // stays lit by the street.
                                if (strstr(pMatName, "flame") == nullptr && strstr(pMatName, "coil") == nullptr &&
                                    strstr(pMatName, "pwr_glow") == nullptr && strstr(pMatName, "sight") == nullptr)
                                {
                                    weaponSelfLit = 0.0f;
                                }
                                for (int t = 0; t < 13; t++)
                                {
                                    if (sWeaponDetail[t].mLoaded && strcmp(pMatName, kWeaponDetailNames[t]) == 0)
                                    {
                                        weaponTile = t;
                                        break;
                                    }
                                }
                                float tint[3];
                                weaponGlow = PickupGlow(pMatName, colour, tint);
                                if (weaponGlow > 0.001f)
                                {
                                    weaponGlowColour[0] = tint[0];
                                    weaponGlowColour[1] = tint[1];
                                    weaponGlowColour[2] = tint[2];
                                }
                            }
                            // The material's own tile over its flat colour.
                            ModelUniform1f(gl, uMatKind, weaponTile >= 0 ? 6.0f : 0.0f);
                            ModelUniform1f(gl, uCloth, weaponTile >= 0 ? 2.0f : 0.0f);
                            if (weaponTile >= 0)
                            {
                                ModelActiveTexture(gl, 11);
                                ModelBindTexture(gl, sWeaponDetail[weaponTile].mId);
                                ModelActiveTexture(gl, 0);
                            }
                            ModelUniform3f(gl, uColour, colour[0], colour[1], colour[2]);
                            ModelUniform1f(gl, uSpecStrength, spec);
                            ModelUniform1f(gl, uShininess, shininess);
                            ModelUniform1f(gl, uSelfLit, weaponSelfLit);
                            ModelUniform1f(gl, uGlow, weaponGlow);
                            ModelUniform3f(gl, uGlowColour, weaponGlowColour[0], weaponGlowColour[1],
                                           weaponGlowColour[2]);
                            const int code = weaponLevel < 0 ? static_cast<int>(m) : LodCode(weaponLevel, m);
    #if defined(REG2_VK3D)
                            if (PortVkModels::Capturing())
                            {
                                CaptureModelDraw(gl, weaponModel, code, range.mIndexCount);
                            }
    #endif
                            if (!PortPass3D::VulkanOnly())
                            {
                                sStatDraws++;
                                const GLuint vao = MeshVao(gl, weaponMeshes, m, weaponModel, weaponLevel);
                                DrawMesh(gl, vao, range.mFirstIndex, range.mIndexCount);
                            }
                        }
                    }
                    ModelUniform1f(gl, uAttach, 0.0f);
                    ModelUniform1f(gl, uSelfLit, 0.0f);
                    ModelUniform1f(gl, uGlow, 0.0f);
                }
            }
        }
    }
    FlushMeshDraws(gl);
    SetDepthSliver(false);
    sDepthState = false;
#if defined(REG2_VK3D)
    if (oneWalk)
    {
        CheckCasters(gl, cullCentre, cullReach, lampPass);
    }
#endif
    if (!sModelSkipGl)
    {
        gl.glDepthFunc(GL_LESS);
    }
    // The flame stream: the game's own flamethrower particles are drawn after the bodies, additive and unlit, so
    // the overlapping frames join into a continuous jet from the muzzle instead of dark cut-out cards covering the
    // shooter. Depth test keeps them behind walls and bodies in front of them; they write no depth so the puffs
    // add up instead of occluding each other.
    if (!shadowPass && !lampPass && sSpriteProgram != 0)
    {
        bool anyFlame = false;
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            if (sInstances[i].mFlame && sInstances[i].mSpriteKey)
            {
                anyFlame = true;
                break;
            }
        }
        if (anyFlame)
        {
            // Turn 727: GL-only state (the Vulkan flame quads come from the captured draws) — skipped in Vulkan-only.
            if (!sModelSkipGl)
            {
                gl.glUseProgram(sSpriteProgram);
                PortPass3D::UploadLight(gl, sSpriteLight);
                gl.glUniform1f(sSpriteShadowPass, 0.0f);
                gl.glUniform1f(sSpriteEmissive, 1.0f);
                gl.glUniform1f(sSpriteSoft, 0.0f);
                gl.glUniform1f(sSpritePlain, 0.0f);
                gl.glUniform1f(sSpriteDepthZ, 0.0f);
                gl.glUniform1f(sSpriteUnlit, 0.0f);
                gl.glUniform1i(sSpriteSheet, 0);
                gl.glBindSampler(0, 0);
                gl.glBindVertexArray(sSpriteVao);
                gl.glBindBuffer(GL_ARRAY_BUFFER, sSpriteVbo);
                gl.glEnableVertexAttribArray(0);
                gl.glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                                         reinterpret_cast<const void*>(0));
                gl.glEnableVertexAttribArray(1);
                gl.glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                                         reinterpret_cast<const void*>(sizeof(float) * 2));
                gl.glEnable(GL_DEPTH_TEST);
                gl.glDepthMask(GL_FALSE);
                gl.glEnable(GL_BLEND);
                gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            }
            ModelActiveTexture(gl, 0);
            for (size_t i = 0; i < sInstances.size(); i++)
            {
                const Instance& instance = sInstances[i];
                if (!instance.mFlame || !instance.mSpriteKey)
                {
                    continue;
                }
                const GLuint texture = sTopDownSprites ? SpriteTextureCrisp(gl, instance.mSpriteKey)
                                                       : SpriteTexture(gl, instance.mSpriteKey);
                if (!texture)
                {
                    continue;
                }
                ModelActiveTexture(gl, 0);
                ModelBindTexture(gl, texture);
                const float tint[4] = {1.0f, 1.0f, 1.0f, instance.mFade};
                if (!sModelSkipGl)
                {
                    gl.glUniform3f(sSpriteCentre, instance.mX, instance.mY, instance.mZ);
                    gl.glUniform2f(sSpriteSize, instance.mSpriteWidth, instance.mSpriteHeight);
                    gl.glUniform1f(sSpriteAngle, instance.mAngle);
                    gl.glUniform1f(sSpriteFlat, instance.mFlat ? 1.0f : 0.0f);
                    gl.glUniform4f(sSpriteTint, tint[0], tint[1], tint[2], tint[3]);
                }
#if defined(REG2_VK3D)
                if (PortVkModels::Capturing())
                {
                    CaptureSpriteDraw(texture, instance.mX, instance.mY, instance.mZ, instance.mSpriteWidth,
                                      instance.mSpriteHeight, instance.mAngle, instance.mFlat, 1.0f, 0.0f, 0.0f,
                                      0.0f, tint, 1, 0, 1);
                }
#endif
                if (!PortPass3D::VulkanOnly())
                {
                    gl.glDrawArrays(GL_TRIANGLES, 0, 6);
                }
            }
            if (!sModelSkipGl)
            {
                gl.glDepthMask(GL_TRUE);
                gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                gl.glUniform1f(sSpriteEmissive, 0.0f);
            }
        }
    }
    if (!shadowPass && !lampPass)
    {
        sSoftDepthNow = 0;
        DrawEffects(gl, false);
        DrawParticles(gl);
        static const bool sStats = getenv("REG2_3D_STATS") != nullptr;
        if (sStats)
        {
            static int sFrames;
            static unsigned int sUniformTotal, sDrawTotal, sInstanceTotal, sLodTotal, sSheetsTotal, sTriangleTotal;
            sTriangleTotal += sStatTriangles;
            static double sSheetMsTotal;
            sUniformTotal += sStatUniforms;
            sDrawTotal += sStatDraws;
            sInstanceTotal += sStatInstances;
            sLodTotal += sStatLodSkipped;
            sSheetsTotal += sStatSheets;
            sSheetMsTotal += sStatSheetMs;
            if (++sFrames >= 60)
            {
                fprintf(stderr,
                        "[render3d] model stats: %.0f instances, %.0f draws, %.0f uniforms set per frame, %d fx "
                        "quads, %.0f meshes skipped by the far LOD, %.2f car sheets rebuilt (%.2f ms), %.0f triangles\n",
                        static_cast<double>(sInstanceTotal) / sFrames, static_cast<double>(sDrawTotal) / sFrames,
                        static_cast<double>(sUniformTotal) / sFrames, static_cast<int>(sEffects.size()),
                        static_cast<double>(sLodTotal) / sFrames,
                        static_cast<double>(sSheetsTotal) / sFrames, sSheetMsTotal / sFrames,
                        static_cast<double>(sTriangleTotal) / sFrames);
                std::vector<std::pair<int, StatModel>> heavy(sStatModels.begin(), sStatModels.end());
                std::sort(heavy.begin(), heavy.end(), [](const auto& a, const auto& b) {
                    return a.second.mSeen + a.second.mShadow > b.second.mSeen + b.second.mShadow;
                });
                for (size_t h = 0; h < heavy.size() && h < 8; h++)
                {
                    const StatModel& stat = heavy[h].second;
                    fprintf(stderr, "[render3d] model stats: kind %d number %d: %u triangles seen, %u in shadow maps, nearest %.1f\n",
                            heavy[h].first / 1000, heavy[h].first % 1000, stat.mSeen / static_cast<unsigned int>(sFrames),
                            stat.mShadow / static_cast<unsigned int>(sFrames), stat.mNear);
                }
                sStatModels.clear();
                sFrames = 0;
                sTriangleTotal = 0;
                sUniformTotal = sDrawTotal = sInstanceTotal = sLodTotal = sSheetsTotal = 0;
                sSheetMsTotal = 0.0;
            }
        }
        sStatUniforms = sStatDraws = sStatInstances = sStatLodSkipped = sStatTriangles = 0;
        sStatSheetMs = 0.0;
        sStatSheets = 0;
    }
    if (!sModelSkipGl)
    {
        gl.glBindVertexArray(0);
        gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        if (!shadowPass)
        {
            gl.glDisable(GL_BLEND);
            gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
    }
}

// The port's own 3D particle effects (smoke, fire, sparks, water spray, flashes): soft tinted billboards with
// procedural textures, alpha-blended smoke first and the additive fire/sparks over it, neither writing depth.
// marks: only what lies blended on the ground (scorch marks, shards, casings), before the cards, models and smoke
// that stand on it; the rest after them. The cards from above leave no depth a mark could be tested against.
static void DrawEffects(const GLFuncs& gl, bool marks)
{
    if (sSpriteProgram != 0 && !sEffects.empty())
    {
        if (!marks)
        {
            // The bodies of this frame are posed by now: a flash goes to the gun as it is drawn. Where it was put when it was
            // added is the gun of the frame before, which a running body has left behind.
            static const bool sMuzzleDbg = getenv("REG2_3D_MUZZLEDBG") != nullptr;
            for (EffectQuad& e : sEffects)
            {
                float at[3];
                if (e.mMuzzle && PedMuzzle(e.mMuzzle, at, e.mMuzzleLeft))
                {
                    if (sMuzzleDbg)
                    {
                        fprintf(stderr, "[muzzledbg] flash moved %.4f to %.3f %.3f %.3f, gun's record %d frames old\n",
                                hypotf(at[0] - e.mX, at[1] - e.mY), at[0], at[1], at[2], PedMuzzleAge(e.mMuzzle));
                    }
                    e.mX = at[0];
                    e.mY = at[1];
                    e.mZ = at[2];
                }
            }
        }
        EnsureEffectTextures(gl);
        // Turn 727: this walk is the Vulkan capture of the particle quads in Vulkan-only mode — the sprite program's
        // GL state and uniforms below are GL-only work and are skipped there (sModelSkipGl).
        const bool skipGl = sModelSkipGl;
        if (!skipGl)
        {
            gl.glUseProgram(sSpriteProgram);
            PortPass3D::UploadLight(gl, sSpriteLight);
            gl.glUniform1f(sSpriteShadowPass, 0.0f);
            gl.glUniform1f(sSpriteReflectionClipOn, PortPass3D::ReflectionClipOn() ? 1.0f : 0.0f);
            gl.glUniform1f(sSpriteReflectionClipZ, PortPass3D::ReflectionClipZ());
            gl.glUniform1i(sSpriteSheet, 0);
            gl.glUniform1f(sSpriteSoft, 1.0f);
            gl.glUniform1f(sSpritePlain, 0.0f);
            gl.glUniform1f(sSpriteDepthZ, 0.0f);
            gl.glUniform1f(sSpriteUnlit, 0.0f);
        }
        // Turn 593: soft particles — the scene's depth up to now (world, models, sprite cards) copied into a
        // texture the quads read (unit 12), so one meeting a wall or the street fades out instead of cutting an
        // edge. Flat quads and the no-depth ones (the muzzle flash over the bodies) keep the fade at 0.
        const float softFx = PortPass3D::SoftFxDistance();
        GLuint softDepth = 0;
        if (!marks && softFx > 0.0f && !PortPass3D::VulkanOnly() && !PortPass3D::ReflectionClipOn())
        {
            softDepth = sSoftDepthNow = PortPass3D::CaptureSoftFxDepth(gl);
        }
        // Vulkan has no depth copy inside the pass: the sprite program samples the previous shot's depth there
        // (binding 14), so the fade stays on; the mirror pass reads no depth at all (a half-size target).
        const bool softOn = softFx > 0.0f && !PortPass3D::ReflectionClipOn() &&
                            (PortPass3D::VulkanOnly() || softDepth != 0);
        if (!skipGl)
        {
            int screenW = 0, screenH = 0;
            PortPass3D::ScreenSize(&screenW, &screenH);
            gl.glUniform2f(sSpriteScreenSize, screenW > 0 ? static_cast<float>(screenW) : 1.0f,
                           screenH > 0 ? static_cast<float>(screenH) : 1.0f);
            gl.glUniform1i(sSpriteSceneDepth, 12);
            gl.glBindSampler(12, 0);
            gl.glActiveTexture(GL_TEXTURE12);
            gl.glBindTexture(GL_TEXTURE_2D, softDepth);
            gl.glActiveTexture(GL_TEXTURE0);
            gl.glBindSampler(0, 0);
            ModelActiveTexture(gl, 0);
            gl.glBindVertexArray(sSpriteVao);
            gl.glBindBuffer(GL_ARRAY_BUFFER, sSpriteVbo);
            gl.glEnableVertexAttribArray(0);
            gl.glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, reinterpret_cast<const void*>(0));
            gl.glEnableVertexAttribArray(1);
            gl.glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                                     reinterpret_cast<const void*>(sizeof(float) * 2));
            gl.glEnable(GL_DEPTH_TEST);
            gl.glDepthMask(GL_FALSE);
            gl.glEnable(GL_BLEND);
        }
        static const bool sNoEffects = getenv("REG2_3D_NOFX") != NULL;
        // Turn 883: the phone's effect budget. Every effect quad is a draw call with its own five uniforms and a
        // blended, over-drawn fragment; a fire, an explosion or a rain burst is hundreds of them. On Android the
        // quads further than REG2_3D_FXREACH cells from the eye (60) are skipped and at most REG2_3D_FXCOUNT (900)
        // are drawn a frame; a desktop draws them all (reach 0, count 4096 = the buffer's own limit).
        static const float sFxReachDefault = [] {
            return 0.0f;
        }();
        static const int sFxCountDefault = [] {
            return 4096;
        }();
        const char* pFxReach = getenv("REG2_3D_FXREACH");
        const float sFxReach = pFxReach && *pFxReach ? static_cast<float>(atof(pFxReach)) : sFxReachDefault;
        const char* pFxCount = getenv("REG2_3D_FXCOUNT");
        const int sFxCount = pFxCount && *pFxCount ? atoi(pFxCount) : sFxCountDefault;
        const PortPass3D::Camera fxCamera = PortPass3D::GetCamera();
        const PortPass3D::Vec3 fxEye = fxCamera.mEye;
        const float fxReach2 = sFxReach * sFxReach;
        int fxDrawn = 0;
        // REG2_3D_FXSKIP=<bits>: leaves out the effect quads of those slots (bit n = slot n; bit 16 the additive ones,
        // bit 17 the blended ones), to find which of them a picture is made of. REG2_3D_FXDBG=1 logs every second
        // how many quads each slot drew, their summed alpha and their largest size.
        const char* pFxSkip = getenv("REG2_3D_FXSKIP");
        const unsigned fxSkip = pFxSkip ? static_cast<unsigned>(strtoul(pFxSkip, nullptr, 0)) : 0u;
        static int sFxDbgFrame;
        if (getenv("REG2_3D_FXDBG") && (sFxDbgFrame++ % 20) == 0)
        {
            int n[2][64] = {};
            float alpha[2][64] = {}, big[2][64] = {};
            for (const EffectQuad& e : sEffects)
            {
                const int k = e.mAdditive ? 1 : 0, slot = e.mSlot & 63;
                n[k][slot]++;
                alpha[k][slot] += e.mColour[3];
                big[k][slot] = e.mW > big[k][slot] ? e.mW : big[k][slot];
            }
            for (int k = 0; k < 2; k++)
            {
                for (int slot = 0; slot < 64; slot++)
                {
                    if (n[k][slot])
                    {
                        fprintf(stderr, "[fxdbg] slot %d %s: %d quads, alpha %.1f, widest %.2f\n", slot, k ? "additive" : "blended",
                                n[k][slot], alpha[k][slot], big[k][slot]);
                    }
                }
            }
        }
        // Farthest first (turn 1021): what is blended covers what lies behind it. In the order they were emitted a
        // blast's far side was painted over its near one, which flattened it into a disc.
        static std::vector<std::pair<float, unsigned int>> sFxOrder;
        sFxOrder.clear();
        static std::vector<unsigned int> fxKept; // the aim dots: past every budget, and over the other effects
        fxKept.clear();
        const PortPass3D::Vec3 fxFwd = PortPass3D::GetCamera().mFwd;
        for (size_t i = 0; i < sEffects.size() && !sNoEffects; i++)
        {
            const EffectQuad& e = sEffects[i];
            if (e.mNearer > 0.0f)
            {
                fxKept.push_back(static_cast<unsigned int>(i));
                continue;
            }
            sFxOrder.push_back({-((e.mX - fxEye.mX) * fxFwd.mX + (e.mY - fxEye.mY) * fxFwd.mY + (e.mZ - fxEye.mZ) * fxFwd.mZ),
                                static_cast<unsigned int>(i)});
        }
        if (!marks)
        {
            std::sort(sFxOrder.begin(), sFxOrder.end());
            // Over the budget it is the far ones that go.
            if (sFxOrder.size() > static_cast<size_t>(sFxCount > 0 ? sFxCount : 0))
            {
                sFxOrder.erase(sFxOrder.begin(), sFxOrder.end() - (sFxCount > 0 ? sFxCount : 0));
            }
        }
        for (const unsigned int kept : fxKept)
        {
            sFxOrder.push_back({0.0f, kept});
        }
        for (int pass = 0; pass < 2 && !sNoEffects; pass++)
        {
            const bool additive = pass == 1;
            if (!skipGl)
            {
                gl.glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
                gl.glUniform1f(sSpriteEmissive, additive ? 1.0f : 0.0f);
            }
            GLuint bound = 0;
            for (int over = 0; over < 2; over++)
            {
                // The quads that keep the depth test first, then the ones drawn over the bodies without it.
                if (!skipGl)
                {
                    if (over == 0)
                    {
                        gl.glEnable(GL_DEPTH_TEST);
                    }
                    else
                    {
                        gl.glDisable(GL_DEPTH_TEST);
                    }
                }
                for (size_t i = 0; i < sFxOrder.size(); i++)
                {
                    const EffectQuad& e = sEffects[sFxOrder[i].second];
                    if (fxDrawn >= sFxCount && e.mNearer <= 0.0f)
                    {
                        continue;
                    }
                    if (e.mAdditive != additive || e.mNoDepth != (over == 1) || (e.mFlat && !e.mAdditive) != marks)
                    {
                        continue;
                    }
                    if (fxSkip && ((e.mSlot < 16 && ((fxSkip >> e.mSlot) & 1u)) || (fxSkip >> (additive ? 16 : 17)) & 1u))
                    {
                        continue;
                    }
                    if (fxReach2 > 0.0f && e.mNearer <= 0.0f)
                    {
                        const float fx = e.mX - fxEye.mX, fy = e.mY - fxEye.mY, fz = e.mZ - fxEye.mZ;
                        if (fx * fx + fy * fy + fz * fz > fxReach2)
                        {
                            continue;
                        }
                    }
                    fxDrawn++;
                    const GLuint texture = sEffectTex[e.mSlot];
                    if (!texture)
                    {
                        continue;
                    }
                    if (texture != bound)
                    {
                        ModelActiveTexture(gl, 0);
                        ModelBindTexture(gl, texture);
                        bound = texture;
                    }
                    // Turn 593: the fade distance of this quad — a flat decal and a no-depth quad (drawn over the
                    // bodies) do not fade.
                    const float quadSoftFx = (softOn && !e.mFlat && !e.mSharp && over == 0) ? softFx : 0.0f;
                    float angle = 0.0f, width = 0.0f;
                    EffectInView(e, fxCamera, &angle, &width);
                    float depth = 0.0f; // uSpriteDepthZ
                    if (e.mNearer > 0.0f)
                    {
                        const float fx = e.mX - fxEye.mX, fy = e.mY - fxEye.mY, fz = e.mZ - fxEye.mZ;
                        depth = -std::min(e.mNearer / std::max(sqrtf(fx * fx + fy * fy + fz * fz), 0.01f), 0.5f);
                    }
                    if (!skipGl)
                    {
                        gl.glUniform1f(sSpriteDepthZ, depth);
                        gl.glUniform3f(sSpriteCentre, e.mX, e.mY, e.mZ);
                        gl.glUniform2f(sSpriteSize, width, e.mH);
                        gl.glUniform1f(sSpriteAngle, angle);
                        gl.glUniform1f(sSpriteFlat, e.mFlat ? 1.0f : 0.0f);
                        gl.glUniform4f(sSpriteTint, e.mColour[0], e.mColour[1], e.mColour[2], e.mColour[3]);
                        gl.glUniform1f(sSpriteSoftFx, quadSoftFx);
                        if (!additive)
                        {
                            gl.glUniform1f(sSpriteEmissive, e.mGlow ? 1.0f : 0.0f);
                        }
                    }
#if defined(REG2_VK3D)
                    if (PortVkModels::Capturing())
                    {
                        CaptureSpriteDraw(texture, e.mX, e.mY, e.mZ, width, e.mH, angle, e.mFlat,
                                          additive || e.mGlow ? 1.0f : 0.0f, 1.0f, 0.0f, 0.0f, e.mColour, additive ? 1 : 0, 0,
                                          over == 0 ? 1 : 0, quadSoftFx, depth);
                    }
#endif
                    if (!PortPass3D::VulkanOnly())
                    {
                        gl.glDrawArrays(GL_TRIANGLES, 0, 6);
                    }
                }
            }
        }
        if (!skipGl)
        {
            gl.glEnable(GL_DEPTH_TEST);
            gl.glDepthMask(GL_TRUE);
            gl.glDisable(GL_BLEND);
            gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            gl.glUniform1f(sSpriteSoft, 0.0f);
            gl.glUniform1f(sSpriteDepthZ, 0.0f);
            gl.glUniform1f(sSpriteEmissive, 0.0f);
            gl.glUniform4f(sSpriteTint, 1.0f, 1.0f, 1.0f, 1.0f);
        }
    }
}

// The particles of the eye views (turn 1167, particles3d.hpp), over everything else: one draw for all of them.
static void DrawParticles(const GLFuncs& gl)
{
    static const bool sOff = getenv("REG2_3D_NOFX") != nullptr;
    if (sOff || !sParticleProgram || !PortParticles3D::On())
    {
        return;
    }
    const size_t first = sParticleVerts.size();
    PortParticles3D::Build(PortPass3D::GetCamera(), &sParticleVerts);
    const int count = static_cast<int>(sParticleVerts.size() - first);
    if (!count)
    {
        return;
    }
    if (!sParticleTex)
    {
        int width = 0, height = 0;
        const unsigned int* pPixels = PortParticles3D::Atlas(&width, &height);
        if (!pPixels)
        {
            return;
        }
        gl.glGenTextures(1, &sParticleTex);
        UploadBindTexture(gl, sParticleTex);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pPixels);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 5); // the tiles stay apart
        gl.glGenerateMipmap(GL_TEXTURE_2D);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
#if defined(REG2_VK3D)
        PortVkModels::RegisterTexture(sParticleTex, pPixels, width, height, PortVkModels::kLinearMips);
#endif
    }
    const float softFx = PortPass3D::ReflectionClipOn() ? 0.0f : PortPass3D::SoftFxDistance();
#if defined(REG2_VK3D)
    if (PortVkModels::Capturing())
    {
        const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        CaptureSpriteDraw(sParticleTex, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, false, 1.0f, 1.0f, 0.0f, 0.0f, white, 2, 0, 1, softFx, 0.0f, 0.0f,
                          static_cast<int>(first), count);
    }
#endif
    if (sModelSkipGl || PortPass3D::VulkanOnly())
    {
        return;
    }
    if (softFx > 0.0f && !sSoftDepthNow)
    {
        sSoftDepthNow = PortPass3D::CaptureSoftFxDepth(gl);
    }
    gl.glUseProgram(sParticleProgram);
    PortPass3D::UploadLight(gl, sParticleLight);
    int screenW = 0, screenH = 0;
    PortPass3D::ScreenSize(&screenW, &screenH);
    gl.glUniform2f(sParticleScreen, screenW > 0 ? static_cast<float>(screenW) : 1.0f, screenH > 0 ? static_cast<float>(screenH) : 1.0f);
    gl.glUniform1f(sParticleSoftFx, sSoftDepthNow ? softFx : 0.0f);
    gl.glUniform1i(sParticleSheet, 0);
    gl.glUniform1i(sParticleDepth, 12);
    gl.glBindSampler(12, 0);
    gl.glActiveTexture(GL_TEXTURE12);
    gl.glBindTexture(GL_TEXTURE_2D, sSoftDepthNow);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindSampler(0, 0);
    ModelActiveTexture(gl, 0);
    ModelBindTexture(gl, sParticleTex);
    gl.glBindVertexArray(sParticleVao);
    gl.glBindBuffer(GL_ARRAY_BUFFER, sParticleVbo);
    const GLsizei stride = sizeof(PortParticles3D::Vertex);
    gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(stride) * count, nullptr, GL_STREAM_DRAW); // turn 1215: see the cards
    gl.glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(stride) * count, &sParticleVerts[first]);
    const auto field = [&](GLuint index, GLint size, GLenum type, GLboolean unit, size_t at) {
        gl.glEnableVertexAttribArray(index);
        gl.glVertexAttribPointer(index, size, type, unit, stride, reinterpret_cast<const void*>(at));
    };
    field(0, 3, GL_FLOAT, GL_FALSE, offsetof(PortParticles3D::Vertex, mAt));
    field(1, 2, GL_FLOAT, GL_FALSE, offsetof(PortParticles3D::Vertex, mUv));
    field(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(PortParticles3D::Vertex, mTint));
    field(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(PortParticles3D::Vertex, mFire));
    gl.glEnable(GL_DEPTH_TEST);
    gl.glDepthMask(GL_FALSE);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.glDrawArrays(GL_TRIANGLES, 0, count);
    gl.glDepthMask(GL_TRUE);
    gl.glDisable(GL_BLEND);
    gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void BeginCarShadowCapture()
{
    sCarShadowCaptured.clear();
}

void CaptureCarShadow(const CarShadow& caster)
{
    sCarShadowCaptured.push_back(caster);
}

unsigned int CommitCarShadows()
{
    sCarShadowCommitted.swap(sCarShadowCaptured);
    sCarShadowCaptured.clear();
    unsigned int hash = 2166136261u;
    auto mix = [&hash](const void* pData, size_t size)
    {
        const unsigned char* pBytes = static_cast<const unsigned char*>(pData);
        for (size_t i = 0; i < size; i++)
        {
            hash ^= pBytes[i];
            hash *= 16777619u;
        }
    };
    for (size_t i = 0; i < sCarShadowCommitted.size(); i++)
    {
        const CarShadow& c = sCarShadowCommitted[i];
        mix(&c.mModel, sizeof(c.mModel));
        const float transform[6] = {c.mX, c.mY, c.mZ, c.mScale, c.mAngle, c.mPlanWidth};
        mix(transform, sizeof(transform));
        const float shape[2] = {c.mPlanHeight, c.mDamage};
        mix(shape, sizeof(shape));
        mix(&c.mDamageBits, sizeof(c.mDamageBits));
        mix(c.mDoors, sizeof(c.mDoors));
    }
    return hash;
}

void ClearCarShadows()
{
    sCarShadowCaptured.clear();
    sCarShadowCommitted.clear();
}

int CarShadowCount()
{
    return static_cast<int>(sCarShadowCommitted.size());
}

void DrawCarShadows(const GLFuncs& gl)
{
    if (sCarShadowCommitted.empty())
    {
        return;
    }
    if (!Ensure(gl) || !sReady)
    {
        return;
    }
    // The 3D view's model program draws them: inside BeginShadow the sun's pass is active, so uShadowPass carries the
    // cars' own models into the depth map exactly as it does for the 3D view's models.
    std::vector<Instance> saved;
    saved.swap(sInstances);
    sInstances.reserve(sCarShadowCommitted.size());
    for (size_t i = 0; i < sCarShadowCommitted.size(); i++)
    {
        const CarShadow& c = sCarShadowCommitted[i];
        Instance instance = {};
        instance.mModel = c.mModel;
        instance.mX = c.mX;
        instance.mY = c.mY;
        instance.mZ = c.mZ;
        instance.mScale = c.mScale;
        instance.mAngle = c.mAngle;
        instance.mFade = 1.0f;
        instance.mHasColours = false;
        instance.mHasCarColours = true;
        instance.mSpriteKey = nullptr;
        instance.mSpriteShadow = false;
        instance.mFlat = false;
        instance.mProne = false;
        instance.mPlanKey = nullptr;
        instance.mPlanWidth = c.mPlanWidth;
        instance.mPlanHeight = c.mPlanHeight;
        instance.mDamage = c.mDamage;
        instance.mDamageBits = c.mDamageBits;
        for (int d = 0; d < 4; d++)
        {
            instance.mDoors[d] = c.mDoors[d];
        }
        instance.mPunch = -1.0f;
        sInstances.push_back(instance);
    }
    const bool savedCarShadowDraw = sCarShadowDraw;
    sCarShadowDraw = true;
    Draw(gl);
    sCarShadowDraw = savedCarShadowDraw;
    sInstances.swap(saved);
}

void BeginPedShadowCapture()
{
    sPedShadowCaptured.clear();
}

void CapturePedShadow(const PedShadow& caster)
{
    sPedShadowCaptured.push_back(caster);
}

unsigned int CommitPedShadows()
{
    sPedShadowCommitted.swap(sPedShadowCaptured);
    sPedShadowCaptured.clear();
    unsigned int hash = 2166136261u;
    auto mix = [&hash](const void* pData, size_t size)
    {
        const unsigned char* pBytes = static_cast<const unsigned char*>(pData);
        for (size_t i = 0; i < size; i++)
        {
            hash ^= pBytes[i];
            hash *= 16777619u;
        }
    };
    for (size_t i = 0; i < sPedShadowCommitted.size(); i++)
    {
        const PedShadow& c = sPedShadowCommitted[i];
        mix(&c.mModel, sizeof(c.mModel));
        const float transform[6] = {c.mX, c.mY, c.mZ, c.mScale, c.mAngle, c.mPhase};
        mix(transform, sizeof(transform));
        const float motion[2] = {c.mSwing, c.mRun};
        mix(motion, sizeof(motion));
        mix(c.mColours, sizeof(c.mColours));
        mix(&c.mOutfit, sizeof(c.mOutfit));
        mix(&c.mPhysique, sizeof(c.mPhysique));
        const unsigned char down = c.mDown ? 1 : 0;
        mix(&down, sizeof(down));
        const float clip[5] = {static_cast<float>(c.mClip.mClip), c.mClip.mAt, static_cast<float>(c.mClip.mFrom),
                               c.mClip.mMix, c.mClip.mWeight};
        mix(clip, sizeof(clip));
    }
    return hash;
}

void ClearPedShadows()
{
    sPedShadowCaptured.clear();
    sPedShadowCommitted.clear();
}

int PedShadowCount()
{
    return static_cast<int>(sPedShadowCommitted.size());
}

void DrawPedShadows(const GLFuncs& gl)
{
    if (sPedShadowCommitted.empty())
    {
        return;
    }
    if (!Ensure(gl) || !sReady)
    {
        return;
    }
    std::vector<Instance> saved;
    saved.swap(sInstances);
    sInstances.reserve(sPedShadowCommitted.size());
    for (size_t i = 0; i < sPedShadowCommitted.size(); i++)
    {
        const PedShadow& c = sPedShadowCommitted[i];
        AddPed(c.mModel, c.mX, c.mY, c.mZ, c.mScale, c.mAngle, c.mColours, c.mPhase, c.mSwing, 0.0f, 0.0f, 0.0f,
               0.0f, 0, 0, 0, -1.0f, 0.0f, c.mOutfit, 0.0f, c.mRun);
        SetLastPedClip(c.mClip, c.mDown);
        SetLastPhysique(c.mPhysique);
    }
    const bool savedCarShadowDraw = sCarShadowDraw;
    sCarShadowDraw = true;
    Draw(gl);
    sCarShadowDraw = savedCarShadowDraw;
    sInstances.swap(saved);
}

void ResetLevel()
{
    // The entries' keys are the old level's STexture pointers: freed with its texture cache, and the allocator hands
    // the same addresses to the next level's sprites, so keeping them would paint the new map's cars and bodies with
    // the previous level's sheet. Delete the GPU textures they own; the addon sheets and detail tiles stay.
    if (sGl)
    {
        for (size_t i = 0; i < sSpriteTextures.size(); i++)
        {
            const SpriteTex& e = sSpriteTextures[i];
            GLuint ids[6] = {e.mId, e.mCrispId, e.mRimId, e.mEndId, e.mClassId, e.mSheetId};
            for (int k = 0; k < 6; k++)
            {
                if (ids[k])
                {
                    sGl->glDeleteTextures(1, &ids[k]);
                }
            }
        }
    }
    if (sGl)
    {
        for (const auto& emblem : sEmblems)
        {
            if (emblem.second)
            {
                sGl->glDeleteTextures(1, &emblem.second);
            }
        }
    }
    sEmblems.clear();
    sSpriteTextures.clear();
    sSpriteIndex.clear();
    sSpriteUploaded.clear();
    // Turn 910: the prepare thread's keys are the old level's STexture pointers as well; a job still running is
    // dropped by its generation.
    {
        std::lock_guard<std::mutex> lock(sPrepareMutex);
        sPrepareGeneration++;
        sPrepareQueue.clear();
        sPreparedEntries.clear();
        sPreparedFlags.clear();
        sPreparedSheets.clear();
        sPreparedSheetOrder.clear();
        sPreparedSheetBytes = 0;
        // Turn 922: the sheet jobs and their dedupe tokens belong to the old level's entries too.
        sSheetJobs.clear();
        sSheetRequested.clear();
        sPrepareRequested.clear();
    }
    ClearCarShadows();
    ClearPedShadows();
    ResetModelFades();
}

void ContextLost()
{
    // The names are dropped, not deleted: a new context hands the same numbers out again. Ensure loads the sheets and
    // makes the programs anew, and BuildModel the meshes, from the models the addons left in memory.
    sGl = nullptr;
    ResetLevel();
    sModels.clear();
    for (PortMipTexture::Texture& sheet : sSheets)
    {
        sheet = PortMipTexture::Texture();
    }
    for (PortMipTexture::Texture& tile : sPedDetail)
    {
        tile = PortMipTexture::Texture();
    }
    for (PortMipTexture::Texture& tile : sCarDetail)
    {
        tile = PortMipTexture::Texture();
    }
    for (PortMipTexture::Texture& tile : sWeaponDetail)
    {
        tile = PortMipTexture::Texture();
    }
    sDetailTex = PortMipTexture::Texture();
    for (GLuint& texture : sEffectTex)
    {
        texture = 0;
    }
    sPuffShown = 0;
    sSpriteProgram = 0;
    sSpriteVao = sSpriteVbo = 0;
    sParticleProgram = sParticleVao = sParticleVbo = sParticleTex = 0;
    sProgram = PortShader::Program{0, false};
    sUniformValues.clear();
    sReady = false;
    sFailed = false;
}

const PortModels3D::Mesh* SourceMesh(int model, int mesh)
{
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    if (!pModel || mesh < 0)
    {
        return nullptr;
    }
    if (mesh < kLodCode)
    {
        return static_cast<size_t>(mesh) < pModel->mMeshes.size() ? &pModel->mMeshes[static_cast<size_t>(mesh)] : nullptr;
    }
    const int level = mesh / kLodCode - 1;
    const size_t part = static_cast<size_t>(mesh % kLodCode);
    if (level >= kLodLevels || model >= sLodModels ||
        !sLodSources[static_cast<size_t>(model)].mReady.load(std::memory_order_acquire))
    {
        return nullptr;
    }
    const std::vector<LodPart>& parts = sLodSources[static_cast<size_t>(model)].mParts[level];
    return part < parts.size() ? &parts[part].mMesh : nullptr;
}

void Shutdown()
{
    sCarShadowCaptured.clear();
    sCarShadowCommitted.clear();
    sPedShadowCaptured.clear();
    sPedShadowCommitted.clear();
    ResetModelFades();
    sReady = false;
}
} // namespace PortModels3DDraw
