// V2 of docs-3d/VULKAN-3D.md: what the GL model pass hands the Vulkan model pass.
//
// The GL path computes every per-draw value itself (material colour, plan sprite mapping, bones, doors, damage…)
// and uploads it as ~50 uniforms right before its glDrawElements. Rather than recompute all of that a second time it
// is captured: `models3d_draw.cpp` reads the program's own uniform values and bound textures back at each draw and
// stores them here; `vk3d.cpp` then draws the same meshes with the same shared GLSL (shader/models.*.glsl).
#pragma once

#include <cstdint>

namespace PortVkModels
{
constexpr int kMaxBones = 32;
// The uniform rows of the ModelFrame block before the matrices (vulkan3d/model_frame.glsl, same order).
constexpr int kBlockRows = 17;
constexpr int kTextureSlots = 5;  // sheet (or the plan sprite), rim, end, class map, detail

struct Block
{
    float mRows[kBlockRows][4];
    float mBones[kMaxBones][16];
    float mAttachMatrix[16];
};

// One captured draw: a (model, mesh) pair and the state the GL program had when it drew it.
struct Draw
{
    int mModel;
    int mMesh;
    int mIndexCount;
    int mTextures[kTextureSlots];  // indices into the texture snapshot; -1 when the unit was unbound
    Block mBlock;
};

// How the GL path sampled the texture (the filter and mip chain of the uploaded image).
enum TexFilter
{
    kLinearMips = 0,  // sheets, detail: linear mag/min, trilinear, clamp
    kSpriteMips = 1,  // upscaled sprite plan: NEAREST mag, linear min with mips, clamp
    kNearest = 2,     // rim/end strips, class map: NEAREST, no mips, clamp
};
struct TextureView
{
    const unsigned char* mPixels;
    int mWidth;
    int mHeight;
    int mFilter;  // TexFilter
};

// True while the frame is under capture (the next frame after a `vkmodels` request).
bool Capturing();
void SetCapture(bool on);
// Drops the previous frame's draws; the texture registry stays (GL texture ids survive across frames).
void BeginFrame();
void AddDraw(const Draw& draw);
int DrawCount();
const Draw* GetDraw(int index);

// The GL textures the model pass samples, with the exact pixels the GL path uploaded.
void RegisterTexture(unsigned int glId, const void* pPixels, int width, int height, int filter);
int FindTexture(unsigned int glId);
int TextureCount();
TextureView GetTexture(int index);
} // namespace PortVkModels
