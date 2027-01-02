// The 3D view's Vulkan backend (docs-3d/VULKAN-3D.md, turn 278): the TPP camera and its shaders rendered with
// Vulkan, while the top-down game view, the HUD and the window stay on the port's OpenGL renderer.
//
// The split is deliberate: the 2D game frame (tiles, sprites, the HUD drawn by the game) is upstream's renderer and
// stays where it is; the 3D view is this fork's own layer, and that is what moves to Vulkan. Nothing here links
// against a Vulkan library: the entry points come through SDL's loader (SDL_Vulkan_*), so the Windows, Linux and
// Android builds all work without an import library and a machine without a Vulkan driver simply keeps the GL path.
#pragma once

#include "pass3d.hpp"

#include <string>
#include <vector>

namespace PortVk3D
{
// The sky pass's inputs: the camera's basis, the sun, the sky gradient and the cloud layer — the very numbers the GL
// sky program is handed (PortPass3D's own sky draw), so the two pictures can be compared pixel by pixel.
struct SkyParams
{
    float mTop[3];
    float mHorizon[3];
    float mSunDir[3];
    float mSunColour[3];
    float mRight[3];
    float mUp[3];
    float mFwd[3];
    float mEye[3];
    float mTanHalf;
    float mAspect;
    float mClouds;
    float mTime;
    float mDay;
    float mHoleView;
    float mFlash;    // 0..1 lightning flash of the strike in progress (sky, clouds, bolt)
    float mBoltSeed; // > 0 while the bolt is drawn on the dome
    int mSteps;   // the cloud march: steps through the slab
    int mOctaves; // noise octaves per step
    // The target's pixel height: the sky's per-pixel dither is hashed from gl_FragCoord, which Vulkan numbers from
    // the top row and GL from the bottom, so the shader rebuilds the GL coordinate from this (a frame dimension,
    // not a camera value). Zero in callers that only pass it to MakeSkyPush: SkyShot fills its own height.
    int mPixelHeight;
};

// Creates the Vulkan instance, device and queue on first use. False (with the reason in the log) when this machine
// has no Vulkan device at all; every call below is a no-op then.
bool Init();
// PLAN-VR: what an OpenXR runtime asks of the device it is to take pictures from (xr_vulkan.cpp). Set, the next Init (after
// a Shutdown) makes the instance and the device with these extensions, on the graphics card that mpfDevice names.
struct HeadsetNeeds
{
    std::vector<std::string> mInstanceNames, mDeviceNames;
    void* (*mpfDevice)(void* pInstance) = nullptr; // VkInstance in, VkPhysicalDevice out
};
void SetHeadset(const HeadsetNeeds* pNeeds);
// The handles of the device (VkInstance and so on), once Ready.
struct DeviceHandles
{
    void* mpGetInstanceProc; // PFN_vkGetInstanceProcAddr
    void* mpInstance;
    void* mpPhysical;
    void* mpDevice;
    void* mpQueue;
    unsigned int mFamily;
};
bool GetDeviceHandles(DeviceHandles* pOut);
// Turn 1011: whether PATH TRACING can run on the device that Init found (ray queries and what goes with them).
bool PathTracingAvailable();
bool Ready();
void Shutdown();
// Turn 1028: false when the device is known to be another GPU than the OpenGL context's (a laptop with two): a picture
// one of them wrote is then not handed to the other in place, but read back.
bool SharesGlDevice();

// Renders the sky into a Vulkan image of its own, reads it back and writes it as a PNG: the check of the Vulkan
// path against the GL one (same camera, same sky values, so the pictures can be compared).
bool SkyShot(const SkyParams& params, int width, int height, const char* pPngPath);

// V1 (docs-3d/VULKAN-3D.md): the world pass. The frame block is the std140 WorldFrame of
// port/3D/vulkan3d/world_frame.glsl (31 rows, from PortPass3D::GetWorldFrameValues); the two light tables are the
// std140 DynLights and LampSlots blocks the GL path uploads. The sky is drawn first with the sky pipeline, then the
// world geometry (PortWorld3D's retained batches and tiles), and the picture is read back to a PNG.
// V4 (docs-3d/VULKAN-3D.md): the post pass's inputs — the std140 rows of vulkan3d/post_frame.glsl (16 since turn
// 896: row 15 is the sun through the clouds), filled from the values the GL post program is handed (pass3d.cpp
// GetPostFrameValues) so the two pictures can be compared.
struct PostParams
{
    float mRows[PortPass3D::kPostFrameRows][4];
};

struct WorldParams
{
    SkyParams mSky;
    float mFrame[PortPass3D::kWorldFrameRows][4];
    std::vector<unsigned char> mDynLights;
    std::vector<unsigned char> mLampSlots;
    // V2: draw the captured GL model draws (PortVkModels, vk_models.cpp) after the world (the `vkmodels` command).
    bool mWithModels;
    // The water reflection shot (`vkreflect`): the colour pass clears to transparent black, draws no sky, and uses
    // the reflection pass's captured draws and (already in mFrame) its mirrored-camera frame rows. The image goes
    // into the persistent mirror target the next colour pass samples at binding 6.
    bool mReflectionMode;
    // V4 part 0: the colour pass samples the persistent reflection target at binding 6 (uReflectionOn, row 14.w,
    // must be 1 in mFrame — the caller sets it with this flag). Off: binding 6 is the dummy and the water falls
    // back to its analytic sky reflection.
    bool mWithReflection;
    // V4: run the post pass (depth of field, motion blur, god rays) over the colour and depth targets and
    // read that back instead of the raw colour image (the `vkpost` command).
    bool mWithPost;
    PostParams mPost;
    // Turn 1004: the light gather ahead of the post pass (vk3d_gather.inl) and its rows (PortPass3D::GatherValues).
    bool mWithGather;
    // Turn 1011: PATH TRACING (PortOptions3D::PathTracing): the light by traced rays, where the device can (vk3d_trace.inl).
    bool mPathTracing;
    // Turn 1005: the colour target in half floats (PortPass3D::HdrOn); the post pass writes the 8-bit picture.
    bool mHdr;
    float mGather[PortPass3D::kGatherRows][4];
    // Temporal anti-aliasing (vk3d_taa.inl) ahead of the post pass, and the size it brings the picture to (0: the target's).
    bool mWithTaa;
    float mTaa[PortPass3D::kTaaRows][4];
    int mOutWidth, mOutHeight;
    bool mTaaJoin; // the light gather goes over the picture ahead of it (join.comp.glsl), not in the post pass
    // Turn 321: the finished picture goes into the shared frame (SharedFrameFor) instead of the readback buffer — the
    // GL composite imports its file descriptor as a texture. Ignored when the device cannot export one or when a PNG
    // was asked for.
    bool mSharedFrame;
    // Turn 342: only the shadow maps are drawn — the sun's far and near cascades and the lamp atlas — and read back
    // as depth floats (one float per texel, the image's own row order: row 0 is NDC y -1, the GL v = 0 row too), the
    // 2D top-down view's shadow maps. Nothing of the colour pass or the post pass runs.
    bool mShadowOnly;
    std::vector<float>* mpFarDepth;
    std::vector<float>* mpNearDepth;
    std::vector<float>* mpLampDepth;
    // Turn 343: which maps a shadow-only shot renders and reads back — bit 0 the sun's far map, bit 1 the near
    // cascade, bit 2 the lamp atlas; 0 means all of them. The 2D top-down view keeps its sun map until the box moves
    // and redraws the lamp atlas every frame, so it asks for one at a time (the map sizes still come from the frame
    // rows, so the shadow cache is not rebuilt between them).
    int mShadowMask;
    // Turn 734: the lamp walk this frame was governed by a slot mask (the Vulkan-only 3D view's lamp loop, which
    // walks only the tiles that are due): one bit per slot walked. A slot whose bit is clear keeps the tile it has
    // — its cached key is not touched, so the first frame it is walked again compares against the tile's own casters.
    unsigned int mLampCaptureMask;
    bool mLampCaptureMasked;
    // Turn 479: record the shot (and its submit into the queue) but leave the wait to the next shot's submit, which
    // sends both command buffers in one submission and waits once — the frame path's reflection shot, followed by
    // the colour pass that samples the mirror: one GPU round trip a frame instead of two. A shot with no picture to
    // read back; the wait also frees the staging buffers of the uploads the deferred shot recorded.
    bool mDeferWait;
    bool mInFrame; // turn 1217: one of the frame's own shots, after BeginFrame
    // PLAN-VR: a headset's eye. The finished picture is copied into the top left corner of these images (VkImage, 0 for
    // none; RGBA8, at least the picture's size): the headset's own, left as a colour attachment, and the one OpenGL
    // shows on the window, left in the general layout. Each eye has targets and a history of its own (mEye 1 and 2).
    unsigned long long mEyeImage;
    unsigned long long mMirrorImage;
    int mEye;
    int mEyeBlur; // PortPass3D::SetEyeBlur
    // What the headset shows of the eye's picture: left, top, right and bottom as shares of it, the first row on top
    // (turn 1165). Outside it nothing is drawn. All zero: the whole picture.
    float mEyePart[4];
};

// Turn 321: the shared frame (Linux) — the finished colour picture copied on the GPU into a linear image whose file
// descriptor the GL composite imports as a texture (GL_EXT_memory_object_fd), so a 3D frame never comes back through
// the CPU (no readback, no 14.7 MB glTexSubImage2D). The descriptor is owned by the backend: EGL reads it, a GL
// memory object takes over what it imports and so gets a duplicate. Null when the device lacks
// VK_KHR_external_memory_fd or the size could not be created.
struct SharedFrame
{
    // Linux: the exported opaque fd / dma-buf. Windows (turn 334): the exported opaque HANDLE (mHandle), mFd stays -1.
    int mFd;
    void* mHandle;
    unsigned long long mSize;
    int mWidth;
    int mHeight;
    // Turn 538: the linear image's row pitch and first-byte offset (vkGetImageSubresourceLayout) — the EGL dma-buf
    // import needs both; 0 when the device has no vkGetImageSubresourceLayout.
    unsigned long long mPitch;
    unsigned long long mOffset;
};
// Turn 1217: one for each lane (BeginFrame).
const SharedFrame* SharedFrameFor(int lane, int width, int height);
// True when the last shot wrote its picture into the shared frame (WorldParams::mSharedFrame and no PNG asked for).
bool SharedFrameWritten();
// Turn 914: waits for a deferred submission (WorldParams::mDeferWait) and frees its upload staging; true when one
// was pending. The frame path defers its picture shot so the next frame's composite waits here instead of the frame
// stalling on the GPU.
bool WaitDeferredShot();
// Turn 1217: ahead of a frame's shots (WorldParams::mInFrame). Everything the processor writes for a shot is there twice and
// the frames take turns with the two lanes: with `ahead` this frame is built and submitted while the card may still draw
// the last one, whose picture is waited for (WaitFrame) and shown after that. Without it the card is idle on return.
// Returns the frame's lane, the name of its picture (SharedFrameFor).
int BeginFrame(bool ahead);
void WaitFrame(int lane);
// Once a headset's frame, after its second eye (turn 1165): what the last finished frame cost the card, in milliseconds (0:
// not known yet), and how long the processor stood waiting for the card since the last call.
float EyeFrameMs(float* pWaitedMs);
// The temporal anti-aliasing could not be built on this device.
bool TaaRefused();
// Renders the shot and reads the colour image back: to a PNG when pPngPath names one, and/or as raw RGBA8 rows
// (top-down, the Vulkan orientation) into pPixels — the per-frame path uploads those into a GL texture.
bool WorldShot(const WorldParams& params, int width, int height, const char* pPngPath,
               std::vector<unsigned char>* pPixels = nullptr);
} // namespace PortVk3D
