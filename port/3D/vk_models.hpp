// V2 of docs-3d/VULKAN-3D.md: what the GL model pass hands the Vulkan model pass.
//
// The GL path computes every per-draw value itself (material colour, plan sprite mapping, bones, doors, damage…)
// and uploads it as ~50 uniforms right before its glDrawElements. Rather than recompute all of that a second time it
// is captured: `models3d_draw.cpp` reads the program's own uniform values and bound textures back at each draw and
// stores them here; `vk3d.cpp` then draws the same meshes with the same shared GLSL (shader/models.*.glsl).
#pragma once

#include "pass3d.hpp"

#include <cstdint>
#include <vector>

namespace PortVkModels
{
// The joints a skinned model may have: the ped rig has 57 (tools/models/peds.py). The CPU keeps whole matrices, the
// shaders of both renderers take three rows of each (models.vert.glsl uBones[192]).
constexpr int kMaxBones = 64;
// The uniform rows of the ModelFrame block before the matrices (vulkan3d/model_frame.glsl, same order).
constexpr int kBlockRows = 19;
constexpr int kTextureSlots = 5;  // sheet (or the plan sprite), rim, end, class map, detail

struct Block
{
    float mRows[kBlockRows][4];
    float mAttachMatrix[16];
};
// Turn 717: the bone matrices of a skinned draw are a block of their own (vulkan3d/model_frame.glsl, binding 15):
// a body's meshes all share one pose, so the capture dedupes them (one block per pose change) and every draw of
// that body binds the same bone block — the ModelFrame block carries only the 368 bytes of rows and attach matrix.
inline void BoneRows(const float* pMatrices, int count, float* pRows)
{
    for (int b = 0; b < count; b++)
    {
        const float* m = pMatrices + b * 16;
        for (int r = 0; r < 3; r++)
        {
            for (int c = 0; c < 4; c++)
            {
                *pRows++ = m[c * 4 + r];
            }
        }
    }
}
struct BoneBlock
{
    float mBones[kMaxBones][12];
};

// One captured draw: a (model, mesh) pair and the state the GL program had when it drew it. `mSeq` is the position
// in the frame's GL draw order across both programs (the sprite cards come before the models, the flames and the
// effect quads after them).
// Turn 670: the draw no longer carries the 3 KB of bone matrices — the colour, reflection and caster lists made
// 3.5 KB a draw, which the GL walk zeroed and copied twice per pass (memset in CaptureModelDraw, the copy into
// this vector). The ModelFrame block's rows and attach matrix sit here and the bones of a skinned draw live in the
// shared bone list (`AddDrawBones`/`GetDrawBones`, mBoneIndex = -1 for a rigid car, prop or tree whose uSkinned is
// 0 and whose bones the shader never reads).
struct Draw
{
    int mSeq;
    // Which pass captured this (a caster may be in more: CasterPassDraws): -1 the colour pass, -2 the water reflection
    // pass, 0 the far sun map, 1 the near sun map, 2 + slot a lamp tile.
    int mPass;
    int mModel;
    int mMesh;
    int mIndexCount;
    int mFirstIndex;  // where in the mesh's index buffer the draw starts: past the fine list for the far one
    int mTextures[kTextureSlots];  // indices into the texture snapshot; -1 when the unit was unbound
    // The ModelFrame block's uniform rows and the attach matrix (Block's layout without the bones).
    float mRows[kBlockRows][4];
    float mAttachMatrix[16];
    int mBoneIndex;  // index into the bone list, -1 when the draw is not skinned
    unsigned int mPoseKey; // changes with the body's shape (models3d_draw.cpp PoseKey): the shadow maps are kept by it
};

// One captured sprite-program quad (the game's sprite cards, the flame particles, the effect quads): the five
// values of the vertex stage, the tint/emissive/soft of the fragment stage and the blend/depth state of the draw.
struct SpriteDraw
{
    int mSeq;
    // -1 the colour pass, -2 the reflection pass, 0 the far sun map, 1 the near sun map, 2 + slot a lamp tile.
    int mPass;
    int mTexture;  // index into the texture snapshot; -1 when the unit was unbound
    float mCentre[3];
    float mSize[2];
    float mAngle;
    float mFlat;
    float mEmissive;
    float mSoft;
    // Turn 540: how far the card's shadow lookups are lifted (cells) — the top-down view's car/body cards under
    // their own shadow-only models (SpriteFrame row 3.z, uSpriteSunLift).
    float mLift;
    // Turn 559: the top-down 3D view's cards keep the classic 2D sprite colours (SpriteFrame row 3.w, uSpritePlain).
    float mPlain;
    // Turn 593: soft particles — the fade distance in cells for this quad (SpriteFrame row 4.x, uSoftFx): 0 for
    // ordinary cards, flames, flat decals and the no-depth quads.
    float mSoftFx;
    // Turn 633: the top-down 3D view's card depth plane (the game's own sprite layer, 0 = the card's own world z) and
    // the unlit flag of the car's night-light overlay (SpriteFrame row 4.y/4.z, uSpriteDepthZ/uSpriteUnlit).
    float mDepthZ;
    float mUnlit;
    float mTint[4];
    // 0 = alpha (SRC_ALPHA, ONE_MINUS_SRC_ALPHA), 1 = additive (SRC_ALPHA, ONE), 2 = the particles (turn 1167): multiplied
    // already, their own program, and mFirstVert in PortModels3DDraw::ParticleVerts()
    int mBlend;
    int mDepthWrite;  // 1 = on (the sprite cards), 0 = off (flames, effects)
    int mDepthTest;   // 1 = on, 0 = off (the effect quads drawn over the bodies)
    int mFirstVert, mNumVerts; // its triangles in PortModels3DDraw::SpriteVerts()
};

// Turn 670: the bone matrices (kMaxBones x 16 floats = 4 096 B) of one skinned captured draw. AddDrawBones appends
// the block and returns its index for Draw::mBoneIndex; GetDrawBones returns it, or null for -1.
int AddDrawBones(const float* pBones);
const float* GetDrawBones(int boneIndex);
// Turn 717: how many bone blocks the frame holds (one per pose change since the capture dedupes them).
int DrawBoneCount();

// Turn 345: one top-down sprite card captured for the shadow maps (tdsprites.cpp): the quad's four corners in world
// space (bl, br, tr, tl) and their sprite UVs, `mTexture` the GL texture id it samples (RegisterTexture's key).
struct CardDraw
{
    int mSeq;
    // 0 the far sun map, 1 the near sun map, 2 + slot a lamp tile.
    int mPass;
    int mTexture;
    float mPos[4][3];
    float mUv[4][2];
};

// How the GL path sampled the texture (the filter and mip chain of the uploaded image).
enum TexFilter
{
    kLinearMips = 0,  // sheets, detail: linear mag/min, trilinear, clamp
    kSpriteMips = 1,  // upscaled sprite plan, car sheet: linear mag/min, trilinear with a mip bias, clamp
    kNearest = 2,     // rim/end strips, class map: NEAREST, no mips, clamp
    kLinear = 3,      // effect quads: linear min/mag, no mips, clamp
    kDetailRepeat = 4, // the pedestrians' detail tiles: linear with mips, REPEAT
};
struct TextureView
{
    const unsigned char* mPixels;
    int mWidth;
    int mHeight;
    int mFilter;  // TexFilter
    // Turn 315: changes whenever RegisterTexture writes the entry's pixels (the Vulkan side caches one image per
    // entry and re-uploads only on a new version).
    unsigned int mVersion;
};

// True while the frame is under capture (the next frame after a `vkmodels` request).
bool Capturing();
void SetCapture(bool on);
// Drops the previous frame's draws; the texture registry stays (GL texture ids survive across frames).
void BeginFrame();
// PLAN-VR: the headset's other eye draws the same frame: the colour pass's draws are captured anew, for its own camera, and
// the casters, the mirror and the bones stay.
void NextEye();
// Turn 317: bumped by BeginFrame — two shots that report the same serial belong to one captured frame.
unsigned int FrameSerial();
void AddDraw(const Draw& draw);
// The colour pass's draws and the depth-pass casters are kept apart: DrawCount/GetDraw is the colour pass.
int DrawCount();
const Draw* GetDraw(int index);
int CasterDrawCount();
const Draw* GetCasterDraw(int index);
// The model casters of one depth pass, as indices for GetCasterDraw, in the order they were captured: 0 the far sun map,
// 1 the near sun map, 2 + slot a lamp tile. AddDraw puts a new caster into the list of its mPass; AddCasterRef puts one
// that is already there into another pass's as well (models3d_casters.inl), so mPass is only the pass it was captured in.
constexpr int kCasterPasses = 18;
const std::vector<int>& CasterPassDraws(int pass);
void AddCasterRef(int pass, int index);
// Drops everything after the first `count` of a pass's list (REG2_3D_CASTERCHECK).
void CutCasterPass(int pass, size_t count);
int ReflectDrawCount();
const Draw* GetReflectDraw(int index);
void AddCardDraw(const CardDraw& draw);
int CasterCardDrawCount();
const CardDraw* GetCasterCardDraw(int index);
void AddSpriteDraw(const SpriteDraw& draw);
int SpriteDrawCount();
const SpriteDraw* GetSpriteDraw(int index);
int CasterSpriteDrawCount();
const SpriteDraw* GetCasterSpriteDraw(int index);
int ReflectSpriteDrawCount();
const SpriteDraw* GetReflectSpriteDraw(int index);

// The reflection pass's frame values (the mirrored camera, the reflection clip): the same 28 rows as the colour
// pass, captured while the GL reflection pass runs.
void SetReflectionFrame(const float rows[PortPass3D::kWorldFrameRows][4], const std::vector<unsigned char>& dynLights,
                        const std::vector<unsigned char>& lampSlots);
bool HasReflectionFrame();
void ClearReflectionFrame();
void GetReflectionFrame(float rows[PortPass3D::kWorldFrameRows][4], std::vector<unsigned char>* pDynLights,
                        std::vector<unsigned char>* pLampSlots);

// The GL textures the model pass samples, with the exact pixels the GL path uploaded.
void RegisterTexture(unsigned int glId, const void* pPixels, int width, int height, int filter);
int FindTexture(unsigned int glId);
int TextureCount();
TextureView GetTexture(int index);
} // namespace PortVkModels
