// The 3D view's Vulkan backend (docs-3d/VULKAN-3D.md, turn 278): the TPP camera and its shaders rendered with
// Vulkan, while the top-down game view, the HUD and the window stay on the port's OpenGL renderer.
//
// The split is deliberate: the 2D game frame (tiles, sprites, the HUD drawn by the game) is upstream's renderer and
// stays where it is; the 3D view is this fork's own layer, and that is what moves to Vulkan. Nothing here links
// against a Vulkan library: the entry points come through SDL's loader (SDL_Vulkan_*), so the Windows, Linux and
// Android builds all work without an import library and a machine without a Vulkan driver simply keeps the GL path.
#pragma once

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
    int mSteps;   // the cloud march: steps through the slab
    int mOctaves; // noise octaves per step
};

// Creates the Vulkan instance, device and queue on first use. False (with the reason in the log) when this machine
// has no Vulkan device at all; every call below is a no-op then.
bool Init();
bool Ready();
void Shutdown();

// Renders the sky into a Vulkan image of its own, reads it back and writes it as a PNG: the check of the Vulkan
// path against the GL one (same camera, same sky values, so the pictures can be compared).
bool SkyShot(const SkyParams& params, int width, int height, const char* pPngPath);
} // namespace PortVk3D
