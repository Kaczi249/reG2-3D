#include "log3d.hpp"
#include "frame_loop.hpp"
#include "models3d_draw.hpp"
#include "../src/photo_mode.hpp"
#include "pass3d.hpp"
#include "xr_session.hpp"

#include "cull3d.hpp"
#include "device_tier.hpp"
#include "reg2_shaders_text.hpp"
// Turn 831: the world's environment cube map (PortScene::EnvCubeMap) and the shared water map.
#include "scene_shader.hpp"

#if defined(REG2_VK3D)
#include "vk3d.hpp"
#include "vk_models.hpp"
#endif

#include "gl_renderer.hpp"
// Turn 962: the view change's veil and defocus, which the composite draws on the picture it puts into the game's frame.
#include "frame3d.hpp"
#include "heat_haze.hpp"
#include "../src/blastextras.hpp"
#include "lighting3d.hpp"
#include "options3d.hpp"
#include "settings.hpp"
#include "testapi.hpp"


#include <SDL3/SDL.h>
#include <chrono>
#if defined(__linux__)
#include <unistd.h>
#endif
#if defined(_WIN32)
// Turn 334: DuplicateHandle for the shared frame's GL import (the backend keeps its own handle).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>
#include <cmath>
#include <zlib.h>

namespace PortPass3D
{
namespace
{
GLRenderer* sRenderer;
GLFuncs* sGl;
Camera sCamera = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, -1}, 0.577f, 16.0f / 9.0f, false};
Sun sSun = {{0.0f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {0.35f, 0.45f, 0.6f}, 0.76f};

GLuint sFbo;
GLuint sColourTex;
bool sColourHdr; // turn 1005: sColourTex is RGBA16F
GLuint sDepthTex;
// Turn 593: soft particles — the depth-only target the scene's depth is blitted into right before the effect quads
// are drawn (CaptureSoftFxDepth), so a quad meeting a wall or the street can fade out instead of cutting an edge.
GLuint sSoftDepthTex;
GLuint sSoftDepthFbo;
int sWidth;
int sHeight;
// The game frame's own size (the target the 2D view and the HUD draw into): Compose and the post pass cover this,
// the 3D target above is RenderScale() of it.
int sFrameWidth;
int sFrameHeight;
bool sReady;
bool sFailed;
// Turn 1028: the driver cannot draw into half floats (OpenGL ES 3.0 without EXT_color_buffer_half_float): 8 bits then.
bool sHdrRefused;
bool sEs;

// The sun's shadow map: a depth texture the size of the shadow target, and the box around the character the light
// renders through. The box is the distance a shadow is drawn at.
// 60 cells (turn 139) fixed the bias but put the box's own edge a block and a half away: past ~47 cells the shadow
// faded out, so the far side of a street looked lit while the near side was in shade. 280 cells a side covers the
// whole camera range (far plane 220, fade starts at 0.78 of the box = 218): the 8192 map gives a texel of 6.8 cm,
// and the shader's bias follows the texel size (Shadow() in shader_common.cpp), so the larger box cannot bring back
// the self-shadowing the old 140-cell box had — that one was the flat constant bias, not the extent.
//
// The map sizes are the frame's largest fill costs on a phone (turn 277): every depth texel is rasterised by the
// whole world, the far map is 67 MB at 4096 and is redrawn whenever the character crosses the box's 4-cell snap.
// A phone's tier therefore sets smaller ones (device_tier.cpp), through REG2_3D_SHADOWSIZE and
// REG2_3D_NEARSHADOWSIZE. Turn 1087: this file has no numbers of a phone's own any more, the defaults are the PC's.
// The box the caller last asked for (SetShadowExtent): 0 means the default from the switch. Declared here because
// ShadowSize reads it (a smaller box gets a smaller map, turn 343).
float sExtentOverride = 0.0f;

int ShadowSize()
{
    static const int sSize = [] {
        int size = 8192;
        const char* pSwitch = getenv("REG2_3D_SHADOWSIZE");
        if (pSwitch && *pSwitch)
        {
            size = atoi(pSwitch);
        }
        return size < 512 ? 512 : (size > 8192 ? 8192 : size);
    }();
    // Turn 371: OPENGL keeps the pre-Vulkan map size for the top-down view too — its 64-cell near box is rendered
    // into the same 8192-texel depth map the 3D view's near cascade uses (same texel size, bias and PCF edge), so a
    // shadow looks the same from above and from the street. Only the Vulkan top-down capture, which reads the map
    // back every frame the casters move (8192 was 268 MB a frame), shrinks it with the box.
    if (!PortOptions3D::VulkanRenderer())
    {
        return sSize;
    }
    // Turn 343: the map covers the box SetShadowExtent asked for (280 cells for the 3D view, 32 for the top-down one).
    // The 3D view's size is the configured one; a smaller box keeps that view's texel density and shrinks the map to
    // the next power of two (the top-down view's 32-cell box gets 1024), never below 1024.
    const float extent = sExtentOverride > 0.0f ? sExtentOverride : 280.0f;
    if (extent >= 140.0f)
    {
        return sSize;
    }
    const float scaled = static_cast<float>(sSize) * (extent / 280.0f);
    int size = 1024;
    while (size < static_cast<int>(scaled) && size < sSize)
    {
        size *= 2;
    }
    return size < sSize ? size : sSize;
}

} // namespace

// The 3D target's size as a fraction of the game frame (turn 277). The world and model fragments are the pass's own
// fill cost (sun shadow taps, the light loop, the lamps' shadow taps) and a phone's GPU is weaker than a desktop's:
// there the tier says where it starts and how far it adapts to the measured frame time (device_tier.cpp).
// REG2_3D_RENDERSCALE overrides the scale (0.25..1) and turns the adaptation off; 1 keeps the desktop rendering
// pixel for pixel.
int FrameHeight()
{
    return sFrameHeight;
}

float BaseRenderScale()
{
    static const float sScale = [] {
        float scale = 1.0f;
        // Turn 1047: REG2_3D_RENDERSCALE_START is where the adaptation starts from (the device's tier sets it,
        // device_tier.cpp); unlike REG2_3D_RENDERSCALE it leaves the adaptation on.
        const char* pStart = getenv("REG2_3D_RENDERSCALE_START");
        if (pStart && *pStart)
        {
            scale = static_cast<float>(atof(pStart));
        }
        const char* pSwitch = getenv("REG2_3D_RENDERSCALE");
        if (pSwitch && *pSwitch)
        {
            scale = static_cast<float>(atof(pSwitch));
        }
        return scale < 0.25f ? 0.25f : (scale > 1.0f ? 1.0f : scale);
    }();
    return sScale;
}

float sAdaptiveScale = -1.0f;
float sEyeScale; // SetEyeScale

// The menu's RENDER SCALE (50, 75 or 100 %) as a fraction, 0 where it pins nothing or REG2_3D_RENDERSCALE does.
static float MenuRenderScale()
{
    static const bool sEnv = getenv("REG2_3D_RENDERSCALE") != nullptr && *getenv("REG2_3D_RENDERSCALE");
    return sEnv ? 0.0f : static_cast<float>(PortSettings::RenderScalePercent()) / 100.0f;
}

float RenderScale()
{
    // 100 % is what a desktop's menu calls its own default (it has no AUTO), so a headset still adapts there.
    const float menu = MenuRenderScale();
    if (menu > 0.0f && !(menu >= 1.0f && sEyeScale > 0.0f))
    {
        return menu;
    }
    if (sEyeScale > 0.0f)
    {
        const char* pPinned = getenv("REG2_3D_RENDERSCALE");
        return BaseRenderScale() * (pPinned && *pPinned ? 1.0f : sEyeScale);
    }
    return sAdaptiveScale > 0.0f ? sAdaptiveScale : BaseRenderScale();
}

void SetEyeScale(float scale)
{
    sEyeScale = scale;
}

void SetRenderScale(float scale)
{
    const float clamped = scale < 0.15f ? 0.15f : (scale > 1.0f ? 1.0f : scale);
    sAdaptiveScale = clamped;
}

float sReachScale = 1.0f;

void SetReachScale(float scale)
{
    sReachScale = scale < 0.25f ? 0.25f : (scale > 1.0f ? 1.0f : scale);
}

float ReachScale()
{
    // A scale pinned in the menu stops the frame-time controller: its shortened reach would stay for good.
    return MenuRenderScale() > 0.0f ? 1.0f : sReachScale;
}

bool AdaptiveRenderScale()
{
    if (MenuRenderScale() > 0.0f)
    {
        return false;
    }
    static const bool sOn = [] {
        if (const char* pSwitch = getenv("REG2_3D_RENDERSCALE"))
        {
            if (*pSwitch)
            {
                return false;
            }
        }
        const char* pAdapt = getenv("REG2_3D_ADAPT");
        if (pAdapt && *pAdapt)
        {
            return atoi(pAdapt) != 0;
        }
        return false;
    }();
    return sOn;
}

float MinRenderScale()
{
    static const float sMin = [] {
        // Turn 1013: 0.25, not 0.2 — a fifth of a phone's frame is 468x216 pixels, and on a street full of cars the
        // frame is held by the draw calls, so the last step down only cost the picture.
        float value = 0.25f;
        if (const char* pSwitch = getenv("REG2_3D_RENDERSCALE_MIN"))
        {
            if (*pSwitch)
            {
                value = static_cast<float>(atof(pSwitch));
            }
        }
        return value < 0.15f ? 0.15f : (value > 1.0f ? 1.0f : value);
    }();
    return sMin;
}

float MaxRenderScale()
{
    static const float sMax = [] {
        float value = 1.0f;
        // Turn 1047: the device's tier sets a phone's limit (device_tier.cpp).
        if (const char* pSwitch = getenv("REG2_3D_RENDERSCALE_MAX"))
        {
            if (*pSwitch && atof(pSwitch) > 0.0)
            {
                value = static_cast<float>(atof(pSwitch));
            }
        }
        return value < 0.15f ? 0.15f : (value > 1.0f ? 1.0f : value);
    }();
    const float base = BaseRenderScale();
    return base > sMax ? base : sMax;
}

namespace
{

// Whether the post pass (depth of field, motion blur, god rays) runs: on by default on a desktop, off on
// a phone (turn 277), where it is a second full-frame pass with tens of texture taps per pixel. REG2_3D_POST=1
// turns it on there, REG2_3D_NOPOST=1 off anywhere.
bool PostEnabled()
{
    static const bool sOn = [] {
        if (getenv("REG2_3D_NOPOST"))
        {
            return false;
        }
        const char* pSwitch = getenv("REG2_3D_POST");
        if (pSwitch && *pSwitch)
        {
            return atoi(pSwitch) != 0;
        }
        return true;
    }();
    return sOn;
}

// The temporal anti-aliasing's state (shader/taa.glsl). TaaBegin decides the frame's jitter ahead of the colour pass,
// TaaValues hands the resolve its rows and TaaEnd puts the camera straight again for whatever is drawn next.
float sTaaJitter[2]; // of the projection, in half pictures
bool sTaaFrame;
bool sTaaGlRefused;
unsigned int sTaaCount;
Camera sTaaLast;
bool sTaaLastValid;
Uint64 sTaaLastNs;
int sTaaLastW, sTaaLastH;
GLuint sTaaTex[2], sTaaFbo[2];
GLuint sJoinTex, sJoinFbo; // the target with the light gather over it
int sJoinW, sJoinH;
PortShader::Program sJoinProgram;
int sTaaW, sTaaH, sTaaNow;
bool sTaaKept; // sTaaTex[sTaaNow] holds the last frame's picture
bool sTaaDrawn; // and this frame's
PortShader::Program sTaaProgram;
bool sTaaTried;
void TaaBegin();

// V4's per-frame composite: every 3D frame is rendered by the Vulkan backend and its picture is put into the GL
// frame in place of the GL 3D target. The GL passes still run — they are what feeds the model and shadow capture
// the Vulkan shot replays (V5 retires them). Turn 353: the RENDERER option in the GRAPHICS menu picks the API —
// OPENGL = the GL 3D passes, VULKAN = this path (default Vulkan on a desktop where PortVk3D::Init succeeds, OPENGL
// on Android or without a Vulkan device). The measurement switches REG2_3D_VULKAN=0 / REG2_3D_VULKANFRAME=0 force
// the GL path, as before.
bool VulkanFramePath()
{
    return PortOptions3D::VulkanRenderer();
}

// Turn 355: the top-down frame: a 3D render from the game's top-down camera, without the faces the bake added.
bool sTopDownFrame;
bool sEyeFrame; // the first-person view: no depth of field (the focus sat on the hands and blurred the street)

// The cloud march in the sky (turn 277): steps through the slab, each calling a five-octave field, one detail noise
// where the cloud is dense and, for a dense sample, two more densities for its own shading — the most expensive
// thing the 3D view draws. The default went from 10 to 16 steps with the turn 748 cloud rework (a thicker slab,
// a detailed edge and height-varying density need finer steps to avoid banding at the horizon); a phone marches 2
// steps of a 2-octave field instead (REG2_3D_SKYSTEPS, REG2_3D_SKYOCT).
int SkySteps()
{
    static const int sSteps = [] {
        int steps = 16;
        const char* pSwitch = getenv("REG2_3D_SKYSTEPS");
        if (pSwitch && *pSwitch)
        {
            steps = atoi(pSwitch);
        }
        return steps < 1 ? 1 : (steps > 16 ? 16 : steps);
    }();
    return sSteps;
}

int SkyOctaves()
{
    static const int sOctaves = [] {
        int octaves = 5;
        const char* pSwitch = getenv("REG2_3D_SKYOCT");
        if (pSwitch && *pSwitch)
        {
            octaves = atoi(pSwitch);
        }
        return octaves < 1 ? 1 : (octaves > 5 ? 5 : octaves);
    }();
    return sOctaves;
}

// How many cells the far box moves before it is redrawn: the box is snapped to this grid so a walk does not redraw
// the whole map every frame. A phone snaps twice as coarsely (turn 277) — it still has the near cascade for the
// shadows that show the snap.
int ShadowSnapCells()
{
    static const int sSnap = [] {
        int snap = 4;
        const char* pSwitch = getenv("REG2_3D_SHADOWSNAP");
        if (pSwitch && *pSwitch)
        {
            snap = atoi(pSwitch);
        }
        return snap < 1 ? 1 : snap;
    }();
    return sSnap;
}
// The near box: the one box both views shadow their close surroundings with (turn 253). The 3D view draws it as its
// near cascade (a fence, a railing or a kerb keeps a sharp shadow well down the street instead of the far box's
// 6.8 cm blur); the top-down view draws the very same box as its only map (kTopDownShadowExtent in frame3d.cpp is
// this number). Box and map size are what decide how sharp a shadow is, so the two views can only look alike if both
// use the same pair: 64 cells over 8192 texels is 0.78 cm a texel in the top-down frame and in the 3D view, 4096
// texels 1.56 cm. The shader crossfades the 3D view to the far map between 0.80 and 0.96 of this box's edge (25.6 to
// 30.7 cells).
// Turn 913: the map is redrawn every frame (it holds every body and car near the player), and at 2560x1440 / 144 Hz
// the GPU pass of the Vulkan frame is the frame's largest single stage — 1.3 ms of a 3.3 ms GPU frame at 8192, the
// whole frame 5.4 ms median against the 6.94 ms budget with 8.9 frames/s over it. At 4096 the pass halves and the
// frames over the budget fall to 3.9/s (present p95 6.79 -> 6.12 ms) with the shadows of the two shots compared
// side by side the same at 1:1; REG2_3D_NEARSHADOWSIZE=8192 restores the old map.
const float kNearShadowExtent = 32.0f;

int NearShadowSize()
{
    static const int sSize = [] {
        int size = 4096;
        const char* pSwitch = getenv("REG2_3D_NEARSHADOWSIZE");
        if (pSwitch && *pSwitch)
        {
            size = atoi(pSwitch);
        }
        return size < 256 ? 256 : (size > 8192 ? 8192 : size);
    }();
    return sSize;
}
// The sun's box is REG2_3D_SHADOWEXTENT cells to each side (280 by default) with 20 cells of depth either side of
// that for what casts into it: the extent is the distance a shadow is drawn at, so it is the one number to turn.
bool sShadowNearPass;

float ShadowExtentCells()
{
    static const bool sFromSwitch = [] {
        const char* pSwitch = getenv("REG2_3D_SHADOWEXTENT");
        return pSwitch && *pSwitch;
    }();
    static const float sExtent = [] {
        const char* pSwitch = getenv("REG2_3D_SHADOWEXTENT");
        const float value = pSwitch && *pSwitch ? static_cast<float>(atof(pSwitch)) : 280.0f;
        return value < 8.0f ? 8.0f : value;
    }();
    // During the near pass the geometry is projected and culled through its own box; the far extent is what the
    // caller asked for in both lit and far passes.
    if (sShadowNearPass)
    {
        return kNearShadowExtent;
    }
    // An explicit REG2_3D_SHADOWEXTENT wins over what a view asked for: it is the switch used to measure with.
    return (!sFromSwitch && sExtentOverride > 0.0f) ? sExtentOverride : sExtent;
}
GLuint sShadowFbo;
GLuint sShadowTex;
bool sShadowCreated;
// Turn 797: whether the GL depth target of the shadow passes exists. In a Vulkan-only 3D frame nothing samples these
// maps (the backend keeps its own: 604 MB of VRAM, while the GL far and near maps and the lamp atlas are another
// ~576 MB that were allocated and never used). The "created" flag still says the shadow system is on — the shader
// parameters, the lamp slot table and the capture all read it — while sGlShadowWanted says whether the GL targets are
// asked for this frame (SetGlShadowTargetsNeeded: true in a GL frame and in the 2D view, false in the Vulkan 3D one).
bool sShadowGl;
bool sNearShadowGl;
bool sLampShadowGl;
bool sGlShadowWanted = true;
bool sShadowPass;
// The water's planar reflection target (same size as the frame) and the clip plane the mirror pass draws with.
GLuint sReflectionFbo;
GLuint sReflectionTex;
GLuint sReflectionDepth;
bool sReflectionCreated;
bool sReflectionPass;
bool sReflectionAvailable;
bool sReflectionClipOn;
float sReflectionClipZ;
// Turn 597: the plane the frame's mirror was taken across (SetMirrorZ / MirrorZ), very low when no mirror ran.
float sMirrorZ = -1000.0f;
GLuint sNearShadowFbo;
GLuint sNearShadowTex;
bool sNearShadowCreated;
// The lamps' maps: kLampShadowSlots perspective depth tiles in one 4x4 atlas. Each slot keeps the light it was last
// drawn for, so the other lamps down the street keep their shadows instead of waiting to become the chosen one.
// Tura 182 raised the tiles back to 1024 texels (4x3 atlas, 4096x3072) and the budget from 8 to 12 lamps at once,
// so a close table or body no longer has its silhouette smeared over several shadow texels; the clock-driven
// culling still only pays for the maps the frame's lights ask for.
// A phone takes 512-texel tiles (a 2048 atlas instead of 4096): the atlas is a quarter of the depth fill and a
// quarter of the memory, and the shader reads its tile size from uLampShadowTexel (REG2_3D_LAMPSHADOWSIZE overrides).
int LampShadowSize()
{
    static const int sSize = [] {
        int size = 1024;
        const char* pSwitch = getenv("REG2_3D_LAMPSHADOWSIZE");
        if (pSwitch && *pSwitch)
        {
            size = atoi(pSwitch);
        }
        return size < 128 ? 128 : (size > 2048 ? 2048 : size);
    }();
    return sSize;
}
const int kLampShadowTilesX = 4;
const int kLampShadowTilesY = 4;
GLuint sLampShadowFbo;
GLuint sLampShadowTex;
bool sLampShadowCreated;
bool sLampShadowPass;
// Turn 734: the lamp slots walked this frame (see pass3d.hpp) and whether the walk is mask-governed.
unsigned int sLampCapturedMask;
bool sLampCaptureMasked;
int sLampPassSlot = -1;
struct LampSlot
{
    bool mActive;
    int mIndex;
    Vec3 mPos;
    // Where the depth camera stands for this slot. A beam stands at the light itself and looks along it; a plain lamp
    // stands far above the light looking straight down (see BeginLampShadows), so mPos stays the light the shader
    // matches slots by while the projection is the vertical one the game's own pool implies.
    Vec3 mShadowPos;
    Vec3 mRight;
    Vec3 mUp;
    Vec3 mFwd;
    float mTan;
    float mNear;
    float mFar;
    // How far from the slot's own centre the shadow pass has to draw casters (the pool's radius, not the far plane:
    // a vertical lamp has its camera a hundred cells up, and culling by that would draw the whole city).
    float mReach;
    float mWidth; // half the width of the light itself, in cells: how fast its shadows' edges open
    // How much of its shadow it has, 0..1 (BeginLampShadows).
    float mShare;
};
LampSlot sLampSlots[kLampShadowSlots];
bool sSunShadowsEnabled = true;
float sNight = 0.0f;
LampEye (*sLampEyeQuery)(float, float, float) = nullptr;
Vec3 sLightRight = {1.0f, 0.0f, 0.0f};
Vec3 sLightUp = {0.0f, 1.0f, 0.0f};
Vec3 sLightFwd = {0.0f, 0.0f, 1.0f};
Vec3 sLightCentre = {0.0f, 0.0f, 0.0f};
// Turn 1083: the far map's own basis (StepFarLight).
Vec3 sLightFarRight = {1.0f, 0.0f, 0.0f};
Vec3 sLightFarUp = {0.0f, 1.0f, 0.0f};
Vec3 sLightFarFwd = {0.0f, 0.0f, 1.0f};


PortShader::Program sPresentProgram;
GLint pImage, pFlip;
// Turn 773: the upscale's unsharp mask (the target's texel size and its strength).
GLint pTexel, pSharpen;
GLuint sVao;

// The 3D view's post pass (depth of field, god rays): the frame in sFbo, read through kPostFS and drawn
// onto the game's own target. The scene shader is right where the surfaces are, this is the one place with the
// finished picture and its depth.
PortShader::Program sPostProgram;
bool sPostActive;
// V4's per-frame Vulkan picture: the readback WorldShot produced for this frame, kept for CompositeVulkanFrame.
std::vector<unsigned char> sVkFramePixels;
bool sVkFrameValid;
// Turn 321: this frame went into the Vulkan backend's shared image — the composite samples an imported texture
// instead of uploading pixels.
bool sVkFrameShared;
int sVkOutW, sVkOutH; // the size of the picture that shot wrote
// Turn 321: set once GL has shown it cannot import the shared frame (no GL_EXT_memory_object_fd, or an import that
// failed); the backend then reads the pixels back again instead of leaving frames with no picture.
bool sVkSharedBlocked;
// Turn 306: the previous frame was a valid Vulkan picture, so this frame's GL 3D passes may skip rasterising.
bool sVkFrameLastOk;
// Turn 914: when the picture the composite will draw was submitted (SDL_GetTicksNS).
Uint64 sVkFrameNs;
// Turn 1217: the picture the composite draws. With sVkAhead the frame's shot goes to the card first and this is the one
// before it (PortVk3D::BeginFrame): the card has the next frame by the time the processor waits for the last.
struct VkPicture
{
    bool mValid, mShared;
    int mW, mH, mLane;
    Uint64 mNs;
};
VkPicture sVkShown;
bool sVkAhead;
int sVkLane; // of the frame's own shot
unsigned int sVkFrameTex;
unsigned int sPostDumpFbo, sPostDumpTex; // the measuring dump of the post pass
int sVkFrameTexW, sVkFrameTexH;
GLint qImage, qDepth, qTexel, qNear, qFar, qFocus, qDof, qRays, qSunUv, qSunFront, qSunColour, qTime, qFlip;
GLint qEye, qRight, qUp, qFwd, qTan, qPrevEye, qPrevRight, qPrevUp, qPrevFwd, qPrevTan, qBlur;
// Turn 586: the post pass's two image effects (bloom strength, FXAA on).
GLint qBloom, qFxaa, qTone;
// Turn 896: how much of the sun the cloud deck leaves visible (the god rays' gate, uSunCloud).
GLint qSunCloud;
// Turn 921: the 3D views' heat shimmer — how many sources uHeat holds, the sources themselves (x, y, z, level), and
// GTA2_HAZE3D_DEBUG's colour ramp (uHeatDebug).
GLint qHeatCount, qHeat, qHeatDebug, qWave;
// Turn 962: the view change's veil and defocus on both programs that put the 3D picture into the game's frame (the
// GL post pass and the composite of present.frag.glsl — the latter also draws the Vulkan picture).
GLint qVeil, qVeilBlur, qVeilAspect;
// Turn 1004: the light gather in OpenGL — the pass and its blur, each into two half-size pictures.
GLint qGatherSurface, qGatherAir, qGatherDim, qGatherOn, qHdrPost, qHalfDepth;
PortShader::Program sGatherProgram, sBlurProgram;
PortShader::Program sReduceProgram;
LightUniforms sGatherLight;
GLint sGatherImage, sGatherDepth, sGatherMix, sGatherAir, sGatherSize, sGatherSun;
GLint sBlurDepth, sBlurSurface, sBlurAir, sBlurSize, sBlurNearFar;
GLuint sGatherTex[6], sGatherFbo[3]; // 0/1 the gather's two, 2/3 blurred, 4/5 its half-size input (turn 1089)
int sGatherW, sGatherH;
bool sGatherTried, sGatherReady;
GLint pVeil, pVeilBlur, pVeilAspect;

const char* kPostFS = PortShaderText::kPostFrag;


// The weather: a preset is target state, and what the passes use is a blend towards it, so a change takes a few
// seconds instead of snapping. The automatic cycle picks a new preset every few minutes.
struct Preset
{
    Weather mKind;
    WeatherState mState;
};

// sun, ambient, fog, cloud cover, zenith, horizon, rain, storm
// The fog densities are the haze the 3D view adds to the distance; the top-down view has none, so clear weather
// keeps it light enough that the same wall reads the same colour in both views (see SceneFog in scene_shader.cpp).
// A storm is the darkest preset: heavy cloud cover, a low sun, dense rain and lightning strikes.
const Preset kPresets[] = {
    {Weather::Clear, {1.00f, 1.00f, 0.0024f, 0.22f, {0.42f, 0.52f, 0.67f}, {0.75f, 0.80f, 0.86f}, 0.0f, 0.0f}},
    {Weather::Overcast, {0.45f, 0.80f, 0.0060f, 0.85f, {0.52f, 0.54f, 0.56f}, {0.62f, 0.63f, 0.64f}, 0.0f, 0.0f}},
    {Weather::Fog, {0.30f, 0.70f, 0.0200f, 0.60f, {0.68f, 0.69f, 0.70f}, {0.78f, 0.79f, 0.79f}, 0.0f, 0.0f}},
    {Weather::Rain, {0.20f, 0.60f, 0.0100f, 1.00f, {0.34f, 0.37f, 0.42f}, {0.44f, 0.47f, 0.52f}, 0.65f, 0.0f}},
    {Weather::Storm, {0.12f, 0.52f, 0.0140f, 1.00f, {0.20f, 0.23f, 0.29f}, {0.30f, 0.33f, 0.38f}, 1.0f, 1.0f}},
};

const Preset* sTarget = &kPresets[0];
float sFogScale = 1.0f;
WeatherState sCurrent = kPresets[0].mState;
float sChangedAt;
bool sAutomatic;
float sSkyTimeValue;
float sAutoClock;
int sAutoIndex;
// The weather simulation's state (port/src/weather.cpp, SetWeatherState): when set it replaces the preset blending
// and the automatic cycle — the simulation already blends its stages over time, and everything it hands over comes
// from one consistent picture (no sun through rain, no clear sky in fog).
bool sExternalState;
WeatherState sExternalStateValue;

// The lightning of a storm: a strike every few seconds while mStorm is high, each a flash (fast attack, decay and a
// second return stroke) whose seed picks the bolt's place on the dome (0 = sheet lightning, flash alone). The thunder
// reaches the audio after a distance delay through TakeThunder.
unsigned int sStrikeRng = 0x6D2B79F5u;
float sStrikeClock = 2.0f;
float sFlashAge = 10.0f;
float sFlashDur = 0.6f;
float sFlashPeak = 0.0f;
float sFlashSeed = 0.0f;
const int kThunderPending = 4;
struct PendingThunder
{
    float mDelay;
    float mVolume;
    int mVariant;
};
PendingThunder sThunderPending[kThunderPending];
int sThunderCount;
bool sThunderReady;
float sThunderVolume;
int sThunderVariant;
// How wet the surfaces are (uWet): the rain soaks them over a few seconds and they dry over a minute or more, so a
// shower leaves the streets glistening for a while after it stops.
float sWet;

float NextStrikeRnd()
{
    sStrikeRng ^= sStrikeRng << 13;
    sStrikeRng ^= sStrikeRng >> 17;
    sStrikeRng ^= sStrikeRng << 5;
    return static_cast<float>(sStrikeRng >> 8) / 16777215.0f;
}

const Preset* FindPreset(const char* pName)
{
    if (!pName || !pName[0])
    {
        return nullptr;
    }
    const char* pNames[] = {"clear", "overcast", "fog", "rain", "storm"};
    for (int i = 0; i < 5; i++)
    {
        if (strcmp(pName, pNames[i]) == 0)
        {
            return &kPresets[i];
        }
    }
    return nullptr;
}

float Blend(float from, float to, float t)
{
    return from + (to - from) * t;
}

Vec3 BlendVec(const Vec3& from, const Vec3& to, float t)
{
    return {Blend(from.mX, to.mX, t), Blend(from.mY, to.mY, t), Blend(from.mZ, to.mZ, t)};
}

// The sky: a gradient rather than one flat colour, so the horizon can be what the fog fades into and the zenith stays
// darker. Drawn first, before the geometry, and with the depth test off.
const char* kSkyVS = PortShaderText::kSkyVert;

// The sky is a gradient with the sun on it and a slow cloud layer, drawn from the camera's own rays so it turns with
// the view: one full screen triangle, the ray per pixel rebuilt from the camera basis.
const char* kSkyFS = PortShaderText::kSkyFrag;

PortShader::Program sSkyProgram;
struct SkyUniforms
{
    GLint mTop, mHorizon, mSunDir, mSunColour, mRight, mUp, mFwd, mTanHalf, mAspect;
    GLint mClouds, mTime, mDay, mHoleView, mEye;
    GLint mFlash, mBoltSeed;
    GLint mCloudTex, mDepth, mDepthOn;
};
SkyUniforms sSky, sCloud;
// Turn 1089: the clouds of the sky in a picture of a third of the frame (sky.frag.glsl, REG2_SKY_PART).
PortShader::Program sCloudProgram;
GLuint sCloudFbo, sCloudTex;
int sCloudW, sCloudH;
bool sSkySplit; // the sky program is the one that reads that picture
// Turn 1089: the clouds' shadow on the ground as a picture (cloud_map.frag.glsl).
const int kCloudMapSize = 512;
const float kCloudMapCells = 520.0f;
PortShader::Program sCloudMapProgram;
LightUniforms sCloudMapLight;
GLint sCloudMapArea;
GLuint sCloudMapFbo, sCloudMapTex;
float sCloudMapAt[2];
bool sCloudMapTried, sCloudMapReady;
GLuint sSkyVao;


// The composite: one full screen triangle from gl_VertexID. uFlipY is -1 into the game's own target, whose rows are
// stored the other way round from this pass' (its Present samples them with a flip of its own), and 1 into the window.
const char* kPresentVS = PortShaderText::kPresentVert;

const char* kPresentFS = PortShaderText::kPresentFrag;

int sShadowSizeCreated;

bool CreateShadowTarget(const GLFuncs& gl)
{
    const int size = ShadowSize();
    if (sShadowCreated && sShadowSizeCreated == size)
    {
        if (!sGlShadowWanted)
        {
            if (sShadowGl)
            {
                // Turn 797: the frame became Vulkan-only — free the GL target a GL frame left (the backend keeps its
                // own map, and the 256 MB was never sampled again).
                gl.glDeleteFramebuffers(1, &sShadowFbo);
                gl.glDeleteTextures(1, &sShadowTex);
                sShadowFbo = 0;
                sShadowTex = 0;
                sShadowGl = false;
            }
            return true;
        }
        if (sShadowGl)
        {
            return true;
        }
    }
    if (sShadowCreated)
    {
        // Turn 343: the map follows the shadow box (ShadowSize), so the target is rebuilt when the view changes it.
        if (sShadowGl)
        {
            gl.glDeleteFramebuffers(1, &sShadowFbo);
            gl.glDeleteTextures(1, &sShadowTex);
            sShadowFbo = 0;
            sShadowTex = 0;
            sShadowGl = false;
        }
        sShadowCreated = false;
        sShadowSizeCreated = 0;
    }
    if (!sGlShadowWanted)
    {
        // Turn 797: a Vulkan-only 3D frame — the pass still runs for the capture (the backend's own map is the one the
        // shader samples), so only the GL target's storage is skipped.
        sShadowSizeCreated = size;
        sShadowCreated = true;
        return true;
    }
    gl.glGenTextures(1, &sShadowTex);
    gl.glBindTexture(GL_TEXTURE_2D, sShadowTex);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT,
                    GL_UNSIGNED_INT, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glGenFramebuffers(1, &sShadowFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sShadowFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sShadowTex, 0);
    // Depth only: without this the framebuffer is incomplete for want of a colour attachment.
    const GLenum none = GL_NONE;
    gl.glDrawBuffers(1, &none);
    const GLenum status = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        PortLog3D("[render3d] shadow framebuffer incomplete: 0x%x\n", status);
        return false;
    }
    sShadowSizeCreated = size;
    sShadowCreated = true;
    sShadowGl = true;
    return true;
}

bool CreateNearShadowTarget(const GLFuncs& gl)
{
    if (sNearShadowCreated)
    {
        if (!sGlShadowWanted)
        {
            if (sNearShadowGl)
            {
                // Turn 797: as the far map — a Vulkan-only frame frees the GL target and keeps no GL storage.
                gl.glDeleteFramebuffers(1, &sNearShadowFbo);
                gl.glDeleteTextures(1, &sNearShadowTex);
                sNearShadowFbo = 0;
                sNearShadowTex = 0;
                sNearShadowGl = false;
            }
            return true;
        }
        if (sNearShadowGl)
        {
            return true;
        }
    }
    gl.glGenTextures(1, &sNearShadowTex);
    gl.glBindTexture(GL_TEXTURE_2D, sNearShadowTex);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, NearShadowSize(), NearShadowSize(), 0, GL_DEPTH_COMPONENT,
                    GL_UNSIGNED_INT, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glGenFramebuffers(1, &sNearShadowFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sNearShadowFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sNearShadowTex, 0);
    const GLenum none = GL_NONE;
    gl.glDrawBuffers(1, &none);
    const GLenum status = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        PortLog3D("[render3d] near shadow framebuffer incomplete: 0x%x\n", status);
        return false;
    }
    sNearShadowCreated = true;
    sNearShadowGl = true;
    return true;
}

namespace
{
// The frame's moving lights, kept here so every program uploads the same set. A street at night has a lamp every
// few cells, so the budget has to hold the nearest dozen of them and the traffic on top.
const int kMaxDynamicLights = kMaxDynLights;
DynamicLight sDynamicLights[kMaxDynamicLights];
int sDynamicCount;
// Bounds of each group of kDynLightGroup lights, in the order the shader loops them: xyz centre, w radius.
float sDynamicGroup[kDynGroups][4];

// The two light tables as std140 uniform blocks (DynLights in shader_common.cpp, LampSlots in scene_shader.cpp):
// one buffer each, refilled with one glBufferData per pass instead of a glUniform per array element, and no
// fragment uniform vector spent on them at all. The block bindings are per program and set in LookUpLight.
const int kDynLightBinding = 1;
const int kLampSlotBinding = 2;
GLuint sDynLightBuffer;
GLuint sLampSlotBuffer;
int sDynLightBufferBytes;
int sLampSlotBufferBytes;
// What those two buffers were last filled with: UploadDynLights/UploadLampSlots skip the refill when the table has
// not changed (a frame uploads its lights once per program), and Shutdown clears the flag so a new buffer is filled.
std::vector<unsigned char> sDynTable;
std::vector<unsigned char> sLampTable;
bool sDynTableValid;
bool sLampTableValid;
// How many dynamic lights the shaders are compiled for, and how many lamp slots a frame fills. Probed from the
// driver once and then fixed for the run: the count is baked into the shaders at compile time.
int sDynLightCount = -1;
int sLampSlotCount = -1;

int EnvCount(const char* pName, int fallback)
{
    const char* pText = getenv(pName);
    if (!pText || !*pText)
    {
        return fallback;
    }
    const int value = atoi(pText);
    return value > 0 ? value : fallback;
}

// What the driver can hold, and what this platform asks for. A GLES 3.0 fragment stage may report as few as 224
// uniform vectors; the dynamic lights are a block (so GL_MAX_UNIFORM_BLOCK_SIZE is the limit, 64 bytes a light plus
// 16 for the count and one 16-byte sphere per group of 16), and the lamp slots are a 2 KB block of their own.
int DynLightTableBytes(int count)
{
    // posRange 16N, colourCeil 16N, dir 16N, shadowSlot 16N, group 16G (= N bytes), count 4 rounded to 16; with more
    // than one group the slabs' map and bits.
    const int slabs = count > kDynLightGroup ? 16 + 2 * kDynSlabs * ((count + 127) / 128) * 16 : 0;
    return 65 * count + 16 + slabs;
}

void ProbeLightBudget(const GLFuncs& gl)
{
    if (sDynLightCount >= 0)
    {
        return;
    }
    GLint blockBytes = 16384;
    GLint fragmentVectors = 224;
    gl.glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &blockBytes);
    gl.glGetIntegerv(GL_MAX_FRAGMENT_UNIFORM_VECTORS, &fragmentVectors);
    // A driver that answers nothing useful (0, a negative, or less than the 16 KB a GLES 3.0 context guarantees) is
    // taken as the guaranteed minimum rather than as a reason to shrink the light set to nothing.
    if (blockBytes < 16384)
    {
        blockBytes = 16384;
    }
    int byBlock = (blockBytes - 16) / 65;
    byBlock -= byBlock % kDynLightGroup;
    if (byBlock < kDynLightGroup)
    {
        byBlock = kDynLightGroup;
    }
    if (byBlock > kMaxDynLights)
    {
        byBlock = kMaxDynLights;
    }
    while (byBlock > kDynLightGroup && DynLightTableBytes(byBlock) > blockBytes)
    {
        byBlock -= kDynLightGroup;
    }
    int wanted = kMaxDynLights;
    wanted = EnvCount("REG2_3D_DYNLIGHTS", wanted);
    wanted -= wanted % kDynLightGroup;
    if (wanted < kDynLightGroup)
    {
        wanted = kDynLightGroup;
    }
    sDynLightCount = wanted < byBlock ? wanted : byBlock;
    int slotsWanted = kLampShadowSlots;
    slotsWanted = EnvCount("REG2_3D_LAMPSLOTS", slotsWanted);
    sLampSlotCount = slotsWanted < 1 ? 1 : (slotsWanted > kLampShadowSlots ? kLampShadowSlots : slotsWanted);
    PortLog3D(
            "[render3d] light budget: %d dynamic lights (block %d bytes, %d fragment uniform vectors), %d lamp slots\n",
            sDynLightCount, static_cast<int>(blockBytes), static_cast<int>(fragmentVectors), sLampSlotCount);
}
} // namespace

namespace
{
// One buffer, refilled in place: the std140 offsets are the ones the shader's DynLights block declares (64 bytes a
// light plus a 16-byte sphere per group of 16, then the count). A standard block element is 16 bytes whatever its
// type, which is why the int shadow-slot array costs as much as a vec4 array here.
void UploadBlock(const GLFuncs& gl, GLuint* pBuffer, int* pBytes, const unsigned char* pData, int bytes, int binding)
{
    if (!*pBuffer)
    {
        gl.glGenBuffers(1, pBuffer);
        *pBytes = 0;
    }
    gl.glBindBuffer(GL_UNIFORM_BUFFER, *pBuffer);
    if (*pBytes != bytes)
    {
        gl.glBufferData(GL_UNIFORM_BUFFER, bytes, pData, GL_DYNAMIC_DRAW);
        *pBytes = bytes;
    }
    else
    {
        gl.glBufferSubData(GL_UNIFORM_BUFFER, 0, bytes, pData);
    }
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, static_cast<GLuint>(binding), *pBuffer);
}

// Turn 1027: which lights reach into which strip of the map (LightSlabs in lighting.glsl): kDynSlabs strips across x
// and as many across y, laid over all that the frame's lights reach. A point's candidates are the lights of both its
// strips.
// Turn 1033: how far to either side a car's headlights go, as a slope off their direction (SceneHeadlamps ends there), and
// from where to where on the map's two axes a light reaches: headlights light a sector ahead of them, not a circle.
const float kSpotSpread = 1.19f;
bool IsSpot(const DynamicLight& light) { return light.mBeam > 1.5f; }
void LightExtent(const DynamicLight& light, int axis, float* pLo, float* pHi)
{
    const float at = axis == 0 ? light.mPos.mX : light.mPos.mY;
    const float reach = light.mRange > 0.0f ? light.mRange : 0.0f;
    float lo = 0.0f, hi = 0.0f;
    if (IsSpot(light))
    {
        const float ahead = axis == 0 ? light.mDirX : light.mDirY, side = axis == 0 ? -light.mDirY : light.mDirX;
        const float len = 1.0f / sqrtf(1.0f + kSpotSpread * kSpotSpread);
        for (float s : {-kSpotSpread, kSpotSpread})
        {
            const float edge = (ahead + side * s) * len * reach;
            lo = fminf(lo, edge), hi = fmaxf(hi, edge);
        }
        // The arc's own farthest point lies along the axis when that is inside the sector.
        hi = ahead > len ? reach : hi;
        lo = ahead < -len ? -reach : lo;
        lo -= 0.30f, hi += 0.30f; // the two lamps stand to either side, and the sector is that much wider at its tip
    }
    else
    {
        lo = -reach, hi = reach;
    }
    // A little over the reach, for the rounding on both sides.
    *pLo = at + lo - 0.05f, *pHi = at + hi + 0.05f;
}

void BuildDynLightSlabs(int count, int lights, unsigned char* pRaw)
{
    float* pMap = reinterpret_cast<float*>(pRaw);
    unsigned int* pBits = reinterpret_cast<unsigned int*>(pRaw + 16);
    const int rowWords = (count + 127) / 128 * 4;
    for (int axis = 0; axis < 2; axis++)
    {
        float lo = 0.0f, hi = 1.0f;
        for (int i = 0; i < lights; i++)
        {
            float from, to;
            LightExtent(sDynamicLights[i], axis, &from, &to);
            lo = i == 0 || from < lo ? from : lo;
            hi = i == 0 || to > hi ? to : hi;
        }
        const float scale = static_cast<float>(kDynSlabs) / (hi - lo);
        pMap[axis] = lo;
        pMap[2 + axis] = scale;
        for (int i = 0; i < lights; i++)
        {
            float from, to;
            LightExtent(sDynamicLights[i], axis, &from, &to);
            const int first = std::max(static_cast<int>((from - lo) * scale), 0);
            const int last = std::min(static_cast<int>((to - lo) * scale), kDynSlabs - 1);
            for (int slab = first; slab <= last; slab++)
            {
                pBits[(axis * kDynSlabs + slab) * rowWords + (i >> 5)] |= 1u << (i & 31);
            }
        }
    }
}

void BuildDynLightTable(int count, std::vector<unsigned char>& out)
{
    const int groups = count / kDynLightGroup;
    const int bytes = DynLightTableBytes(count);
    out.assign(static_cast<size_t>(bytes), 0);
    unsigned char* pRaw = &out[0];
    const int lights = sDynamicCount < count ? sDynamicCount : count;
    for (int i = 0; i < lights; i++)
    {
        const DynamicLight& light = sDynamicLights[i];
        float* pPos = reinterpret_cast<float*>(pRaw + i * 16);
        pPos[0] = light.mPos.mX;
        pPos[1] = light.mPos.mY;
        pPos[2] = light.mPos.mZ;
        pPos[3] = light.mRange;
        float* pColour = reinterpret_cast<float*>(pRaw + (count + i) * 16);
        pColour[0] = light.mColour.mX;
        pColour[1] = light.mColour.mY;
        pColour[2] = light.mColour.mZ;
        pColour[3] = light.mCeiling;
        float* pDir = reinterpret_cast<float*>(pRaw + (2 * count + i) * 16);
        pDir[0] = light.mDirX;
        pDir[1] = light.mDirY;
        pDir[2] = light.mWidth;
        pDir[3] = light.mBeam;
        // Which tile in the lamp atlas shadows this light this frame, -1 for none: resolved here so the shader looks
        // the slot up directly instead of searching the table for every light of every pixel.
        int slotFor = -1;
        if (sLampShadowCreated)
        {
            for (int s = 0; s < kLampShadowSlots; s++)
            {
                if (sLampSlots[s].mActive && sLampSlots[s].mIndex == i)
                {
                    slotFor = s;
                    break;
                }
            }
        }
        *reinterpret_cast<int*>(pRaw + (3 * count + i) * 16) = slotFor;
    }
    for (int g = 0; g < groups; g++)
    {
        float* pGroup = reinterpret_cast<float*>(pRaw + (4 * count + g) * 16);
        pGroup[0] = sDynamicGroup[g][0];
        pGroup[1] = sDynamicGroup[g][1];
        pGroup[2] = sDynamicGroup[g][2];
        pGroup[3] = sDynamicGroup[g][3];
    }
    *reinterpret_cast<int*>(pRaw + 65 * count) = lights;
    if (count > kDynLightGroup)
    {
        BuildDynLightSlabs(count, lights, pRaw + 65 * count + 16);
    }
}

void UploadDynLights(const GLFuncs& gl)
{
    static std::vector<unsigned char> sBytes;
    BuildDynLightTable(DynLightCount(), sBytes);
    // The same table as last time is the common case: a pass uploads it once per program and the lights of a
    // frame do not change between its own passes, so the buffer is only refilled when something actually moved.
    if (sDynTableValid && sDynTable.size() == sBytes.size() &&
        memcmp(&sDynTable[0], &sBytes[0], sBytes.size()) == 0)
    {
        gl.glBindBufferBase(GL_UNIFORM_BUFFER, static_cast<GLuint>(kDynLightBinding), sDynLightBuffer);
        return;
    }
    sDynTable.assign(sBytes.begin(), sBytes.end());
    sDynTableValid = true;
    UploadBlock(gl, &sDynLightBuffer, &sDynLightBufferBytes, &sBytes[0], static_cast<int>(sBytes.size()),
                kDynLightBinding);
}

void BuildLampSlotTable(std::vector<unsigned char>& out)
{
    // LampSlots (core.glsl): kLampShadowSlots rows of 16 bytes for each of the eight arrays the shader block declares,
    // in the order it declares them: index, pos, shadowPos, right, up, fwd, tan, nearFar. Turn 332: a ninth array
    // follows them with the slot's cull reach (LampSlot::mReach), which no shader reads: the Vulkan depth passes cull
    // their world batches by it the way the GL lamp pass does.
    const int arrayBytes = kLampShadowSlots * 16;
    out.assign(static_cast<size_t>(kLampShadowSlots) * 9u * 16u, 0);
    unsigned char* pRaw = &out[0];
    for (int slot = 0; slot < kLampShadowSlots; slot++)
    {
        const LampSlot& lamp = sLampSlots[slot];
        const bool active = sLampShadowCreated && lamp.mActive;
        const int row = slot * 16;
        *reinterpret_cast<int*>(pRaw + row) = active ? lamp.mIndex : -1;
        float* pPos = reinterpret_cast<float*>(pRaw + arrayBytes + row);
        pPos[0] = lamp.mPos.mX;
        pPos[1] = lamp.mPos.mY;
        pPos[2] = lamp.mPos.mZ;
        float* pShadowPos = reinterpret_cast<float*>(pRaw + 2 * arrayBytes + row);
        pShadowPos[0] = lamp.mShadowPos.mX;
        pShadowPos[1] = lamp.mShadowPos.mY;
        pShadowPos[2] = lamp.mShadowPos.mZ;
        float* pRight = reinterpret_cast<float*>(pRaw + 3 * arrayBytes + row);
        pRight[0] = lamp.mRight.mX;
        pRight[1] = lamp.mRight.mY;
        pRight[2] = lamp.mRight.mZ;
        float* pUp = reinterpret_cast<float*>(pRaw + 4 * arrayBytes + row);
        pUp[0] = lamp.mUp.mX;
        pUp[1] = lamp.mUp.mY;
        pUp[2] = lamp.mUp.mZ;
        float* pFwd = reinterpret_cast<float*>(pRaw + 5 * arrayBytes + row);
        pFwd[0] = lamp.mFwd.mX;
        pFwd[1] = lamp.mFwd.mY;
        pFwd[2] = lamp.mFwd.mZ;
        reinterpret_cast<float*>(pRaw + 6 * arrayBytes + row)[0] = lamp.mTan;
        reinterpret_cast<float*>(pRaw + 6 * arrayBytes + row)[1] = lamp.mWidth;
        float* pNearFar = reinterpret_cast<float*>(pRaw + 7 * arrayBytes + row);
        pNearFar[0] = lamp.mNear;
        pNearFar[1] = lamp.mFar;
        pNearFar[2] = lamp.mShare;
        // Turn 332: the depth-pass cull radius (LampShadowReach), read from the table by the Vulkan backend; not part
        // of the shader block.
        reinterpret_cast<float*>(pRaw + 8 * arrayBytes + row)[0] = lamp.mReach;
    }
}

void UploadLampSlots(const GLFuncs& gl)
{
    static std::vector<unsigned char> sBytes;
    BuildLampSlotTable(sBytes);
    if (sLampTableValid && sLampTable.size() == sBytes.size() &&
        memcmp(&sLampTable[0], &sBytes[0], sBytes.size()) == 0)
    {
        gl.glBindBufferBase(GL_UNIFORM_BUFFER, static_cast<GLuint>(kLampSlotBinding), sLampSlotBuffer);
        return;
    }
    sLampTable.assign(sBytes.begin(), sBytes.end());
    sLampTableValid = true;
    UploadBlock(gl, &sLampSlotBuffer, &sLampSlotBufferBytes, &sBytes[0], static_cast<int>(sBytes.size()),
                kLampSlotBinding);
}
} // namespace

bool CreateLampTarget(const GLFuncs& gl)
{
    if (sLampShadowCreated)
    {
        if (!sGlShadowWanted)
        {
            if (sLampShadowGl)
            {
                // Turn 797: the atlas (64 MB) is the backend's in a Vulkan-only 3D frame; the slot bookkeeping stays.
                gl.glDeleteFramebuffers(1, &sLampShadowFbo);
                gl.glDeleteTextures(1, &sLampShadowTex);
                sLampShadowFbo = 0;
                sLampShadowTex = 0;
                sLampShadowGl = false;
            }
            return true;
        }
        if (sLampShadowGl)
        {
            return true;
        }
    }
    if (!sGlShadowWanted)
    {
        // Turn 797: the atlas is the backend's in a Vulkan-only 3D frame; the slot bookkeeping below still runs.
        for (int slot = 0; slot < kLampShadowSlots; slot++)
        {
            sLampSlots[slot] = {};
            sLampSlots[slot].mIndex = -1;
        }
        sLampShadowCreated = true;
        return true;
    }
    gl.glGenTextures(1, &sLampShadowTex);
    gl.glBindTexture(GL_TEXTURE_2D, sLampShadowTex);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, LampShadowSize() * kLampShadowTilesX,
                    LampShadowSize() * kLampShadowTilesY, 0,
                    GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glGenFramebuffers(1, &sLampShadowFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sLampShadowFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sLampShadowTex, 0);
    const GLenum none = GL_NONE;
    gl.glDrawBuffers(1, &none);
    const GLenum status = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        PortLog3D("[render3d] lamp shadow framebuffer incomplete: 0x%x\n", status);
        return false;
    }
    for (int slot = 0; slot < kLampShadowSlots; slot++)
    {
        sLampSlots[slot] = {};
        sLampSlots[slot].mIndex = -1;
    }
    sLampShadowCreated = true;
    sLampShadowGl = true;
    return true;
}

bool CreateTarget(const GLFuncs& gl)
{
    if (sFbo) // the frame has a new size
    {
        gl.glDeleteTextures(1, &sColourTex);
        gl.glDeleteTextures(1, &sDepthTex);
        gl.glDeleteTextures(1, &sSoftDepthTex);
        gl.glDeleteFramebuffers(1, &sFbo);
        gl.glDeleteFramebuffers(1, &sSoftDepthFbo);
        sFbo = sSoftDepthFbo = 0; // a second try must not delete names that are in use again
        sColourTex = sDepthTex = sSoftDepthTex = 0;
    }
    gl.glGenTextures(1, &sColourTex);
    gl.glBindTexture(GL_TEXTURE_2D, sColourTex);
    sColourHdr = HdrOn();
    gl.glTexImage2D(GL_TEXTURE_2D, 0, sColourHdr ? GL_RGBA16F : GL_RGBA8, sWidth, sHeight, 0, GL_RGBA,
                    sColourHdr ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // A depth *texture*: the port's function table has no plain glRenderbufferStorage, and a texture attachment
    // needs nothing the table does not already have.
    gl.glGenTextures(1, &sDepthTex);
    gl.glBindTexture(GL_TEXTURE_2D, sDepthTex);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, sWidth, sHeight, 0, GL_DEPTH_COMPONENT,
                    GL_UNSIGNED_INT, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    gl.glGenFramebuffers(1, &sFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sColourTex, 0);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sDepthTex, 0);
    const GLenum status = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        PortLog3D("[render3d] framebuffer incomplete: 0x%x (%s)\n", status, sColourHdr ? "half floats" : "8 bits");
        if (sColourHdr)
        {
            sHdrRefused = true;
            return CreateTarget(gl);
        }
        return false;
    }
    // Turn 593: the soft-particle depth copy (CaptureSoftFxDepth): a depth-only target the scene's depth is blitted
    // into before the effect quads are drawn, sampled by the sprite program with a NEAREST read.
    gl.glGenTextures(1, &sSoftDepthTex);
    gl.glBindTexture(GL_TEXTURE_2D, sSoftDepthTex);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, sWidth, sHeight, 0, GL_DEPTH_COMPONENT,
                    GL_UNSIGNED_INT, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glGenFramebuffers(1, &sSoftDepthFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sSoftDepthFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sSoftDepthTex, 0);
    const GLenum noColour = GL_NONE;
    gl.glDrawBuffers(1, &noColour);
    gl.glReadBuffer(GL_NONE);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

int sReflectionW, sReflectionH;

// The mirror target is half the frame's size: the water samples it through waves that bend the lookup and a blur
// across three texels, so its own resolution never shows, and the pass costs a quarter of the fill (the mirror was
// the frame's second scene, measured at a third of the frame with REG2_3D_PROF before the trim).
int ReflectionWidth()
{
    return sWidth / 2 > 0 ? sWidth / 2 : 1;
}

int ReflectionHeight()
{
    return sHeight / 2 > 0 ? sHeight / 2 : 1;
}

bool CreateReflectionTarget(const GLFuncs& gl)
{
    if (sReflectionCreated && sReflectionW == ReflectionWidth() && sReflectionH == ReflectionHeight())
    {
        return true;
    }
    if (sReflectionCreated)
    {
        gl.glDeleteTextures(1, &sReflectionTex);
        gl.glDeleteTextures(1, &sReflectionDepth);
        gl.glDeleteFramebuffers(1, &sReflectionFbo);
        sReflectionCreated = false;
    }
    const int reflectW = ReflectionWidth();
    const int reflectH = ReflectionHeight();
    gl.glGenTextures(1, &sReflectionTex);
    gl.glBindTexture(GL_TEXTURE_2D, sReflectionTex);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, reflectW, reflectH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glGenTextures(1, &sReflectionDepth);
    gl.glBindTexture(GL_TEXTURE_2D, sReflectionDepth);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, reflectW, reflectH, 0, GL_DEPTH_COMPONENT,
                    GL_UNSIGNED_INT, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.glGenFramebuffers(1, &sReflectionFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sReflectionFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sReflectionTex, 0);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sReflectionDepth, 0);
    const GLenum status = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        PortLog3D("[render3d] reflection framebuffer incomplete: 0x%x\n", status);
        return false;
    }
    sReflectionCreated = true;
    sReflectionW = reflectW;
    sReflectionH = reflectH;
    return true;
}

// Writes whatever is in the back buffer, bottom row first, in the little "RGBA, w, h, rows" form the frame tools read.
void WriteRgba(const char* pPath, const std::vector<unsigned char>& pixels, int width, int height)
{
    FILE* pFile = fopen(pPath, "wb");
    if (!pFile)
    {
        return;
    }
    const unsigned int size[2] = {static_cast<unsigned int>(width), static_cast<unsigned int>(height)};
    fwrite("RGBA", 1, 4, pFile);
    fwrite(size, sizeof(unsigned int), 2, pFile);
    for (int y = height - 1; y >= 0; y--)
    {
        fwrite(&pixels[static_cast<size_t>(y) * static_cast<size_t>(width) * 4], 1, static_cast<size_t>(width) * 4,
               pFile);
    }
    fclose(pFile);
}

// Straight 8-bit RGBA PNG: every row filtered with 0 and deflated, so a screenshot comes out of the game ready to look
// at instead of needing a conversion step.
bool WritePng(const char* pPath, const std::vector<unsigned char>& pixels, int width, int height, bool flip)
{
    if (width <= 0 || height <= 0 || pixels.size() < static_cast<size_t>(width) * static_cast<size_t>(height) * 4)
    {
        return false;
    }
    const size_t stride = static_cast<size_t>(width) * 4;
    std::vector<unsigned char> raw((stride + 1) * static_cast<size_t>(height));
    for (int y = 0; y < height; y++)
    {
        unsigned char* pRow = &raw[static_cast<size_t>(y) * (stride + 1)];
        pRow[0] = 0;
        // A tall texture reads bottom row first and so comes out upside down: flip it here.
        memcpy(pRow + 1, &pixels[static_cast<size_t>(flip ? height - 1 - y : y) * stride], stride);
    }
    uLongf packedSize = compressBound(static_cast<uLong>(raw.size()));
    std::vector<unsigned char> packed(packedSize);
    if (compress2(&packed[0], &packedSize, &raw[0], static_cast<uLong>(raw.size()), 6) != Z_OK)
    {
        return false;
    }
    FILE* pFile = fopen(pPath, "wb");
    if (!pFile)
    {
        return false;
    }
    const auto put32 = [pFile](unsigned int value)
    {
        const unsigned char bytes[4] = {static_cast<unsigned char>(value >> 24), static_cast<unsigned char>(value >> 16),
                                        static_cast<unsigned char>(value >> 8), static_cast<unsigned char>(value)};
        fwrite(bytes, 1, 4, pFile);
    };
    const auto chunk = [&put32, pFile](const char* pType, const unsigned char* pData, unsigned int size)
    {
        put32(size);
        uLong crc = crc32(0, Z_NULL, 0);
        crc = crc32(crc, reinterpret_cast<const Bytef*>(pType), 4);
        fwrite(pType, 1, 4, pFile);
        if (size)
        {
            crc = crc32(crc, pData, size);
            fwrite(pData, 1, size, pFile);
        }
        put32(static_cast<unsigned int>(crc));
    };
    static const unsigned char kSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    fwrite(kSignature, 1, 8, pFile);
    unsigned char header[13];
    header[0] = static_cast<unsigned char>(width >> 24);
    header[1] = static_cast<unsigned char>(width >> 16);
    header[2] = static_cast<unsigned char>(width >> 8);
    header[3] = static_cast<unsigned char>(width);
    header[4] = static_cast<unsigned char>(height >> 24);
    header[5] = static_cast<unsigned char>(height >> 16);
    header[6] = static_cast<unsigned char>(height >> 8);
    header[7] = static_cast<unsigned char>(height);
    header[8] = 8;  // bits per channel
    header[9] = 6;  // colour type: truecolour with alpha
    header[10] = 0; // deflate
    header[11] = 0; // adaptive filtering
    header[12] = 0; // no interlace
    chunk("IHDR", header, 13);
    chunk("IDAT", &packed[0], static_cast<unsigned int>(packedSize));
    chunk("IEND", nullptr, 0);
    fclose(pFile);
    return true;
}
} // namespace

namespace
{
// REG2_3D_SHADOWSHOT / REG2_3D_LAMPSHADOWSHOT: a depth map as a PGM. An ES context cannot read a depth attachment
// back (glReadPixels takes colour formats only), so the read is checked and reported rather than written out as a
// blank page that reads as "the pass rendered nothing".
bool WriteDepthMap(const GLFuncs& gl, GLuint fbo, int size, const char* pPath, bool invert)
{
    std::vector<float> depths(static_cast<size_t>(size) * size);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.glReadBuffer(GL_NONE);
    gl.glReadPixels(0, 0, size, size, GL_DEPTH_COMPONENT, GL_FLOAT, &depths[0]);
    const GLenum err = gl.glGetError();
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (err != 0)
    {
        fprintf(stderr, "[render3d] shadow map readback unsupported on this context (0x%x): no dump\n", err);
        return false;
    }
    FILE* pFile = fopen(pPath, "wb");
    if (!pFile)
    {
        return false;
    }
    fprintf(pFile, "P5\n%d %d\n255\n", size, size);
    for (size_t i = 0; i < depths.size(); i++)
    {
        const float d = depths[i] < 0.0f ? 0.0f : (depths[i] > 1.0f ? 1.0f : depths[i]);
        const unsigned char v = static_cast<unsigned char>((invert ? 1.0f - d : d) * 255.0f);
        fwrite(&v, 1, 1, pFile);
    }
    fclose(pFile);
    fprintf(stderr, "[render3d] shadow map written to %s\n", pPath);
    return true;
}
} // namespace

// Turn 876: how many lights this frame actually sent to the shaders (at most DynLightCount()).
int ActiveDynLightCount()
{
    return sDynamicCount;
}

int DynLightCount()
{
    if (sDynLightCount < 0 && sGl)
    {
        ProbeLightBudget(*sGl);
    }
    return sDynLightCount >= 0 ? sDynLightCount : kDynLightGroup;
}

int LampSlotCount()
{
    if (sLampSlotCount < 0 && sGl)
    {
        ProbeLightBudget(*sGl);
    }
    return sLampSlotCount >= 0 ? sLampSlotCount : kLampShadowSlots;
}

int ShadowSnap()
{
    return ShadowSnapCells();
}

float WorldFarCut()
{
    static const float sDefault = [] {
        return 0.0f;
    }();
    // Read per frame: the `env` command of the test API can move the cut while the game runs, which is the only way
    // to see what the far batches cost without a restart.
    const char* pSwitch = getenv("REG2_3D_WORLDFAR");
    if (pSwitch && *pSwitch)
    {
        const float reach = static_cast<float>(atof(pSwitch));
        return reach > 0.0f ? reach * sReachScale : 0.0f;
    }
    return sDefault * sReachScale;
}

void SetRenderer(GLRenderer* pRenderer)
{
    sRenderer = pRenderer;
    sGl = pRenderer ? const_cast<GLFuncs*>(&pRenderer->Funcs()) : nullptr;
}

GLRenderer* Renderer()
{
    return sRenderer;
}

bool AoVolumes(unsigned int* pSides, unsigned int* pUp, float* pStrength, float pGrid[3])
{
    GLRenderer* pRenderer = Renderer();
    if (!pRenderer)
    {
        return false;
    }
    s32 grid[3] = {1, 1, 1};
    pRenderer->AoVolumeGrid(grid);
    const float strength = pRenderer->AoVolumeStrength();
    if (pGrid)
    {
        pGrid[0] = static_cast<float>(grid[0]);
        pGrid[1] = static_cast<float>(grid[1]);
        pGrid[2] = static_cast<float>(grid[2]);
    }
    if (pSides)
    {
        *pSides = pRenderer->AoVolume(0);
    }
    if (pUp)
    {
        *pUp = pRenderer->AoVolume(1);
    }
    if (pStrength)
    {
        *pStrength = strength;
    }
    return strength > 0.0f && grid[0] > 1 && grid[1] > 1 && grid[2] > 1;
}

int TileTextureFilter()
{
    GLRenderer* pRenderer = Renderer();
    return pRenderer ? pRenderer->Options().mTextureFilter : 2;
}

void SetTopDownFaceEye(float x, float y, float z)
{
    GLRenderer* pRenderer = Renderer();
    if (pRenderer)
    {
        pRenderer->SetFaceEye(x, y, z);
    }
}

unsigned int AoVolumeGeneration()
{
    GLRenderer* pRenderer = Renderer();
    return pRenderer ? static_cast<unsigned int>(pRenderer->AoGeneration()) : 0u;
}

int AoVolumeWholeGeneration()
{
    GLRenderer* pRenderer = Renderer();
    return pRenderer ? pRenderer->AoWholeGeneration() : 0;
}

bool TakeAoVolumeChange(int pBox[4])
{
    GLRenderer* pRenderer = Renderer();
    s32 box[4] = {0, 0, 0, 0};
    if (!pRenderer || !pRenderer->TakeAoChange(box))
    {
        return false;
    }
    pBox[0] = box[0];
    pBox[1] = box[1];
    pBox[2] = box[2] - box[0];
    pBox[3] = box[3] - box[1];
    return true;
}

bool AoVolumePixels(int index, std::vector<unsigned char>* pPixels, int pGrid[3], const int* pBox)
{
    GLRenderer* pRenderer = Renderer();
    if (!pRenderer || index < 0 || index > 1)
    {
        return false;
    }
    s32 grid[3] = {1, 1, 1};
    pRenderer->AoVolumeGrid(grid);
    if (grid[0] <= 1 || grid[1] <= 1 || grid[2] <= 1 || pRenderer->AoVolumeStrength() <= 0.0f)
    {
        return false;
    }
    if (pGrid)
    {
        pGrid[0] = grid[0];
        pGrid[1] = grid[1];
        pGrid[2] = grid[2];
    }
    if (pPixels)
    {
        pPixels->resize(static_cast<size_t>(pBox ? pBox[2] : grid[0]) * static_cast<size_t>(pBox ? pBox[3] : grid[1]) *
                        static_cast<size_t>(grid[2]) * 4u);
        pRenderer->AoVolumeRead(index, &(*pPixels)[0], pBox);
    }
    return true;
}

const GLFuncs& Funcs()
{
    static GLFuncs sNone = {};
    return sGl ? *sGl : sNone;
}

// The part of the frame's width the post pass and the composite draw into (SetPresentRect): all of it, or one eye's
// half in the stereo preview.
static float sPresentX = 0.0f, sPresentW = 1.0f;
void SetPresentRect(float x, float w)
{
    sPresentX = x;
    sPresentW = w;
}

static int sEyeW, sEyeH;
static unsigned int sEyeTarget;
void SetEyeSize(int width, int height)
{
    sEyeW = width;
    sEyeH = height;
}

void SetEyeTarget(unsigned int fbo)
{
    sEyeTarget = fbo;
}

static bool sEyeParted;
static float sEyePart[4];
void SetEyePart(const float* pPart)
{
    sEyeParted = pPart != nullptr;
    if (pPart)
    {
        memcpy(sEyePart, pPart, sizeof(sEyePart));
    }
}

// The scissor for a picture of w x h pixels: the eye's part of it, else none. `turned`: the picture's first row is the top one.
static void ClipToEye(const GLFuncs& gl, int w, int h, bool turned = false)
{
    if (!sEyeParted)
    {
        gl.glDisable(GL_SCISSOR_TEST);
        return;
    }
    const float bottom = turned ? 1.0f - sEyePart[3] : sEyePart[1], top = turned ? 1.0f - sEyePart[1] : sEyePart[3];
    const int x0 = static_cast<int>(floorf(sEyePart[0] * static_cast<float>(w))), y0 = static_cast<int>(floorf(bottom * static_cast<float>(h)));
    const int x1 = static_cast<int>(ceilf(sEyePart[2] * static_cast<float>(w))), y1 = static_cast<int>(ceilf(top * static_cast<float>(h)));
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glScissor(x0, y0, x1 - x0, y1 - y0);
}

static unsigned long long sEyeImage, sEyeMirror;
static int sEyeOfImage;
static bool sEyeImageDrawn;
static int sEyeBlur;
void SetEyeBlur(int steps)
{
    sEyeBlur = steps < 0 ? 0 : (steps > kEyeBlurSteps ? kEyeBlurSteps : steps);
}

void SetEyeImage(int eye, unsigned long long image, unsigned long long mirror, int width, int height)
{
    sEyeOfImage = eye;
    sEyeImage = sWidth <= width && sHeight <= height ? image : 0; // never past the picture's edge
    sEyeMirror = mirror;
    sEyeImageDrawn = false;
}

bool DropEyeImage(int* pWidth, int* pHeight)
{
    *pWidth = sWidth;
    *pHeight = sHeight;
    sEyeImage = sEyeMirror = 0;
    return sEyeImageDrawn;
}

// Where the finished 3D picture goes: the game's own frame, or a headset's eye.
static void BindPictureTarget(GLRenderer* pRenderer)
{
    pRenderer->BindSceneTarget();
    if (sEyeTarget)
    {
        const GLenum colour = GL_COLOR_ATTACHMENT0;
        Funcs().glBindFramebuffer(GL_FRAMEBUFFER, sEyeTarget);
        Funcs().glDrawBuffers(1, &colour);
    }
}

void SetCamera(const Camera& camera)
{
    sCamera = camera;
    // Turn 871: every pass culls by this view — the frustum and occlusion tests read it (cull3d.hpp).
    PortCull3D::SetView(camera);
}

const Camera& GetCamera()
{
    return sCamera;
}

void SetSun(const Sun& sun)
{
    sSun = sun;
}

const Sun& GetSun()
{
    return sSun;
}

// The 3D sky's two gradient colours for this frame: the weather's own palette (the horizon and the zenith of the
// weather state) scaled by the clock's brightness and — since turn 768 — tinted by the clock's hue.
//
// The weather owns the palette and the clock owns the light, as before; but the clock's hue used to be thrown
// away (only its brightness scaled the weather's colours), so a clear sunset was the noon blue simply dimmed — no
// warm horizon, no golden cloud — and midnight was a neutral dark grey. The clock's own sky in `sSun.mSky` (the
// curve frame3d's SunForState builds: blue-white by day, warm brown at the half-light, navy at night) gives the
// hue: divided by the full-day hue it is white at noon (the day picture does not change), warm toward dawn and
// dusk and cool at night. The horizon takes the whole tint and the zenith only a part of it, so a sunset runs from
// a warm horizon up to a cooler zenith instead of dimming a single colour; a cloud deck hides the sunset, so the
// tint follows the weather's cover. The GL sky, the Vulkan sky (CurrentSkyParams) and the fog's sky colour
// (EffectiveSun) all read this, so they cannot disagree.
struct SkyGradient
{
    Vec3 mTop;
    Vec3 mHorizon;
};

SkyGradient WeatherSky()
{
    // The clock's sky as SunForState eased it into the pass: its brightness says how much of the day is left, its
    // hue which part of the day it is.
    const Vec3& clock = sSun.mSky;
    const float clockLuma = (clock.mX + clock.mY + clock.mZ) / 3.0f;
    // The clock's brightness is measured against its full-day value (SunForState's daySky luma, 0.5433): 1 by
    // day, ~0.08 at night. (It was divided by 0.42 and clamped, which held the sky at full brightness through
    // the first part of the dusk and then dropped it fast; the clock's luma is monotonic through the sunset, so
    // the plain ratio fades the dome evenly from 18:00.)
    float dayness = clockLuma / 0.5433333f;
    dayness = dayness < 0.0f ? 0.0f : (dayness > 1.0f ? 1.0f : dayness);
    const float scale = 0.05f + 0.95f * dayness;
    Vec3 tint = {1.0f, 1.0f, 1.0f};
    if (clockLuma > 1e-4f)
    {
        // SunForState's full-day sky is (0.46, 0.53, 0.64); its hue is the neutral the tint is measured from, so
        // the tint is 1 at noon and the tinted palette is the plain weather palette times the clock's brightness.
        static const float kNeutral[3] = {0.46f / 0.5433333f, 0.53f / 0.5433333f, 0.64f / 0.5433333f};
        tint.mX = (clock.mX / clockLuma) / kNeutral[0];
        tint.mY = (clock.mY / clockLuma) / kNeutral[1];
        tint.mZ = (clock.mZ / clockLuma) / kNeutral[2];
    }
    // How much of the clock's hue the palette takes: none at full day, the warm peak at the half-light (the same
    // 4·day·(1−day) the sky's own warm band and the clock's warm tint use), and the cool hue through the night.
    const float duskWeight = 4.0f * dayness * (1.0f - dayness);
    float nightWeight = (0.45f - dayness) / 0.35f;
    nightWeight = nightWeight < 0.0f ? 0.0f : (nightWeight > 1.0f ? 1.0f : nightWeight);
    float weight = duskWeight + nightWeight;
    weight = weight < 0.0f ? 0.0f : (weight > 1.0f ? 1.0f : weight);
    // A closed deck keeps the sunset from reaching the ground: the tint fades with the weather's cloud cover.
    float cover = sCurrent.mCloudCover;
    cover = cover < 0.0f ? 0.0f : (cover > 1.0f ? 1.0f : cover);
    const float clear = 1.0f - 0.55f * cover;
    const float horizonWeight = weight * clear;
    const float topWeight = horizonWeight * 0.30f;
    const auto tinted = [&tint](const Vec3& c, float w) {
        return Vec3{c.mX * (1.0f + (tint.mX - 1.0f) * w), c.mY * (1.0f + (tint.mY - 1.0f) * w),
                    c.mZ * (1.0f + (tint.mZ - 1.0f) * w)};
    };
    SkyGradient g;
    g.mHorizon = tinted({sCurrent.mSkyHorizon.mX * scale, sCurrent.mSkyHorizon.mY * scale,
                         sCurrent.mSkyHorizon.mZ * scale},
                        horizonWeight);
    g.mTop = tinted({sCurrent.mSkyTop.mX * scale, sCurrent.mSkyTop.mY * scale, sCurrent.mSkyTop.mZ * scale},
                    topWeight);
    return g;
}

Sun EffectiveSun()
{
    Sun sun = sSun;
    // Turn 851: the ambient in `sSun` is already the one the frame's clock gave (SunForState <- LightingAtHour):
    // with the shaders on it is our own ambient (PortDayNight::OwnAmbient, day_night3d.cpp) — white noon, the low
    // sun's warm half-light, a cool moonlit night — and the level's own ambient is not read; with the shader off it
    // is the level's (the original renderer's light). The GI hemisphere below redistributes it (sky above, ground
    // bounce below), and the weather scales it next.
    // The weather darkens the sun's shape (a cloudy noon has no crisp sun on a wall) and the level's own ambient,
    // and never touches the top-down view's: those are the 3D view's own reading of the same level.
    sun.mShadeLo = 1.0f - (1.0f - sun.mShadeLo) * sCurrent.mSunScale;
    sun.mAmbient = {sun.mAmbient.mX * sCurrent.mAmbientScale, sun.mAmbient.mY * sCurrent.mAmbientScale,
                    sun.mAmbient.mZ * sCurrent.mAmbientScale};
    // The hemisphere is ambient too: the weather dims it with the same scale.
    sun.mAmbientSky = {sun.mAmbientSky.mX * sCurrent.mAmbientScale, sun.mAmbientSky.mY * sCurrent.mAmbientScale,
                       sun.mAmbientSky.mZ * sCurrent.mAmbientScale};
    sun.mAmbientGround = {sun.mAmbientGround.mX * sCurrent.mAmbientScale,
                          sun.mAmbientGround.mY * sCurrent.mAmbientScale,
                          sun.mAmbientGround.mZ * sCurrent.mAmbientScale};
    // The fog's sky colour (uSkyColour, the water's sky reflection) is the sky's own horizon — weather palette,
    // clock brightness and clock hue — so a wall fading into the distance fades into the sky above it.
    sun.mSky = WeatherSky().mHorizon;
    // A lightning flash lights the whole street: a cool extra ambient on every surface (so a shaded wall and the
    // ground pick it up as a flash does), a small lift of the sun's tint and of the fog's colour. Both views read
    // EffectiveSun, so the top-down view flashes with the 3D one.
    if (sCurrent.mLightning > 0.001f)
    {
        const float flash = sCurrent.mLightning;
        sun.mAmbient = {sun.mAmbient.mX + 0.34f * flash, sun.mAmbient.mY + 0.40f * flash,
                        sun.mAmbient.mZ + 0.55f * flash};
        sun.mColour = {sun.mColour.mX * (1.0f + 0.18f * flash), sun.mColour.mY * (1.0f + 0.18f * flash),
                       sun.mColour.mZ * (1.0f + 0.24f * flash)};
        sun.mSky = {sun.mSky.mX + 0.16f * flash, sun.mSky.mY + 0.19f * flash, sun.mSky.mZ + 0.26f * flash};
    }
    return sun;
}

// Turn 831: the environment cube map the world pass reflects through (the water's sky reflection and the tile
// specular map's sky sheen): the sky gradient the sky pass draws, the sun/moon disc and its glow, and the street's
// own bounce below the horizon. Rebuilt by PortScene::EnvCubeMap only when the values moved visibly.
GLuint EnvCubeTexture(const GLFuncs& gl)
{
    const Sun sun = EffectiveSun();
    const SkyGradient sky = WeatherSky();
    PortScene::EnvCubeParams p;
    p.mHorizon[0] = sun.mSky.mX;
    p.mHorizon[1] = sun.mSky.mY;
    p.mHorizon[2] = sun.mSky.mZ;
    p.mTop[0] = sky.mTop.mX;
    p.mTop[1] = sky.mTop.mY;
    p.mTop[2] = sky.mTop.mZ;
    // The lower hemisphere: the ground bounce the GI gives a wall, scaled to a dark street and warm by the sun.
    p.mGround[0] = sun.mAmbient.mX * (sun.mAmbientGround.mX * 0.55f + 0.10f);
    p.mGround[1] = sun.mAmbient.mY * (sun.mAmbientGround.mY * 0.55f + 0.10f);
    p.mGround[2] = sun.mAmbient.mZ * (sun.mAmbientGround.mZ * 0.55f + 0.10f);
    p.mSunDir[0] = sun.mToSun.mX;
    p.mSunDir[1] = sun.mToSun.mY;
    p.mSunDir[2] = sun.mToSun.mZ;
    p.mSunColour[0] = sun.mColour.mX * sun.mStrength * 1.6f;
    p.mSunColour[1] = sun.mColour.mY * sun.mStrength * 1.6f;
    p.mSunColour[2] = sun.mColour.mZ * sun.mStrength * 1.6f;
    p.mCloudCover = sCurrent.mCloudCover;
    return PortScene::EnvCubeMap(gl, p);
}

// The weather fog's multiplier: the port's own weather (port/src/weather.cpp) has a density of its own (0 off,
// 1 LIGHT .. 3 THICK) and scales the weather preset's fog with it, so the fog thickens with FOG STRENGTH inside
// one preset instead of snapping between presets.
void SetFogScale(float scale)
{
    sFogScale = scale < 0.0f ? 0.0f : scale;
}

void SetWeather(const char* pName)
{
    if (strcmp(pName, "auto") == 0)
    {
        sAutomatic = true;
        sExternalState = false;
        return;
    }
    const Preset* pPreset = FindPreset(pName);
    if (!pPreset)
    {
        return;
    }
    // The preset takes over from the simulation's state as well when it is already the target ("clear" is at the
    // start): left to the simulation, its last state stayed for good, since it stops handing one over while
    // REG2_3D_WEATHER is set (PushPass3D in port/src/weather.cpp) - a grey sky under "clear" set at the start.
    if (pPreset != sTarget || sExternalState)
    {
        sTarget = pPreset;
        sChangedAt = 0.0f;
    }
    sAutomatic = false;
    sExternalState = false;
}

void SetWeatherState(const WeatherState& state)
{
    sExternalStateValue = state;
    sExternalState = true;
    sAutomatic = false;
}

void ResetWeather()
{
    sWet = 0.0f;
    sFlashAge = 10.0f;
    sThunderCount = 0;
    sThunderReady = false;
}

void UpdateWeather(float seconds)
{
    if (seconds < 0.0f)
    {
        seconds = 0.0f;
    }
    if (seconds > 0.25f)
    {
        seconds = 0.25f; // a hitch does not turn into a burst of strikes
    }
    sSkyTimeValue += seconds;
    if (sExternalState)
    {
        // The simulation's own state (port/src/weather.cpp) is already blended over its transitions: take it as it
        // is. Its lightning fields are not used (the flash and the bolt are the pass's here below).
        sCurrent = sExternalStateValue;
    }
    else
    {
        sChangedAt += seconds;
        if (sAutomatic)
        {
            sAutoClock += seconds;
            if (sAutoClock > 180.0f)
            {
                sAutoClock = 0.0f;
                sAutoIndex = (sAutoIndex + 1) % 5;
                sTarget = &kPresets[sAutoIndex];
                sChangedAt = 0.0f;
            }
        }
        // The preset change follows a smoothstep over three seconds (turn 768; before, a fixed 12 % a frame, so the
        // pace followed the frame rate and the change started with a jolt). The share blended this frame is the one
        // that takes the smoothstep from its value `seconds` ago to its value now, whatever that step was, and lands
        // exactly on the target at the end.
        const float duration = 3.0f;
        const float prevT = sChangedAt - seconds > 0.0f ? sChangedAt - seconds : 0.0f;
        const float u1 = sChangedAt < duration ? sChangedAt / duration : 1.0f;
        const float u0 = prevT < duration ? prevT / duration : 1.0f;
        const float f1 = u1 * u1 * (3.0f - 2.0f * u1);
        const float f0 = u0 * u0 * (3.0f - 2.0f * u0);
        const float rest = 1.0f - f0;
        float w = rest > 1e-4f ? (f1 - f0) / rest : 1.0f;
        w = w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w);
        sCurrent.mSunScale = Blend(sCurrent.mSunScale, sTarget->mState.mSunScale, w);
        sCurrent.mAmbientScale = Blend(sCurrent.mAmbientScale, sTarget->mState.mAmbientScale, w);
        sCurrent.mFogDensity = Blend(sCurrent.mFogDensity, sTarget->mState.mFogDensity, w);
        sCurrent.mCloudCover = Blend(sCurrent.mCloudCover, sTarget->mState.mCloudCover, w);
        sCurrent.mRain = Blend(sCurrent.mRain, sTarget->mState.mRain, w);
        sCurrent.mStorm = Blend(sCurrent.mStorm, sTarget->mState.mStorm, w);
        sCurrent.mSkyTop = BlendVec(sCurrent.mSkyTop, sTarget->mState.mSkyTop, w);
        sCurrent.mSkyHorizon = BlendVec(sCurrent.mSkyHorizon, sTarget->mState.mSkyHorizon, w);
    }
    // Wet surfaces: the streets soak in the rain (a few seconds) and dry slowly once it stops (a minute or more),
    // the wetness a little above the rain itself so even a light shower shows on the road.
    {
        const float wetTarget = sCurrent.mRain > 0.0f ? fminf(1.0f, sCurrent.mRain * 1.4f) : 0.0f;
        const float tau = wetTarget > sWet ? 8.0f : 70.0f;
        sWet += (wetTarget - sWet) * (1.0f - expf(-seconds / tau));
    }
    // The storm's strikes: a flash lights the dome and the street (the passes read sCurrent.mLightning) and a bolt
    // stands on the dome for its first quarter second (mBoltSeed); the clap follows after a distance delay.
    sFlashAge += seconds;
    if (sCurrent.mStorm > 0.2f)
    {
        sStrikeClock -= seconds * (0.4f + 0.6f * sCurrent.mStorm);
        if (sStrikeClock <= 0.0f)
        {
            sFlashAge = 0.0f;
            sFlashPeak = 0.72f + 0.28f * NextStrikeRnd();
            sFlashDur = 0.45f + 0.55f * NextStrikeRnd();
            sFlashSeed = NextStrikeRnd() < 0.20f ? 0.0f : 1.0f + floorf(NextStrikeRnd() * 997.0f);
            sStrikeClock = 3.5f + 8.0f * NextStrikeRnd();
            if (sThunderCount < kThunderPending)
            {
                PendingThunder& th = sThunderPending[sThunderCount++];
                const float dist = NextStrikeRnd();
                th.mDelay = 0.25f + dist * dist * 3.2f;
                th.mVolume = sFlashPeak * (0.55f + 0.45f * (1.0f - dist));
                th.mVariant = static_cast<int>(NextStrikeRnd() * 2.99f);
                if (th.mVariant > 2)
                {
                    th.mVariant = 2;
                }
            }
            if (getenv("REG2_3D_WEATHERDBG"))
            {
                fprintf(stderr, "[weather] lightning: peak %.2f dur %.2f seed %.0f\n", static_cast<double>(sFlashPeak),
                        static_cast<double>(sFlashDur), static_cast<double>(sFlashSeed));
            }
        }
    }
    else
    {
        sStrikeClock = 1.2f + 2.0f * NextStrikeRnd(); // the first strike comes soon after a storm sets in
    }
    float flash = 0.0f;
    if (sFlashAge < sFlashDur)
    {
        const float attack =
            sFlashAge < 0.05f ? sFlashAge / 0.05f : expf(-(sFlashAge - 0.05f) / (sFlashDur * 0.42f));
        const float d = (sFlashAge - 0.17f) / 0.05f;
        const float second = d > -3.0f && d < 3.0f ? 0.55f * expf(-d * d) : 0.0f;
        const float tail = (1.0f - sFlashAge / sFlashDur) / 0.4f;
        flash = sFlashPeak * fminf(1.0f, attack + second) * (tail < 0.0f ? 0.0f : (tail > 1.0f ? 1.0f : tail));
    }
    sCurrent.mLightning = flash;
    sCurrent.mBoltSeed = sFlashAge < 0.26f && sFlashAge < sFlashDur ? sFlashSeed : 0.0f;
    // Test switches: REG2_3D_FLASH=<0..1> holds a flash (REG2_3D_BOLT=<seed> also holds a bolt) for a still shot.
    if (const char* pFlash = getenv("REG2_3D_FLASH"))
    {
        if (*pFlash)
        {
            sCurrent.mLightning = static_cast<float>(atof(pFlash));
            const char* pBolt = getenv("REG2_3D_BOLT");
            sCurrent.mBoltSeed = pBolt && *pBolt ? static_cast<float>(atof(pBolt)) : 0.0f;
        }
    }
    for (int i = 0; i < sThunderCount;)
    {
        sThunderPending[i].mDelay -= seconds;
        if (sThunderPending[i].mDelay <= 0.0f)
        {
            if (!sThunderReady)
            {
                sThunderReady = true;
                sThunderVolume = sThunderPending[i].mVolume;
                sThunderVariant = sThunderPending[i].mVariant;
            }
            sThunderPending[i] = sThunderPending[--sThunderCount];
        }
        else
        {
            i++;
        }
    }
}

WeatherState GetWeather()
{
    return sCurrent;
}

float WeatherRain()
{
    return sCurrent.mRain;
}

float WeatherFlash()
{
    return sCurrent.mLightning;
}

float WeatherWet()
{
    return sWet;
}

void SetWeatherWet(float wet)
{
    sWet = wet;
}

bool TakeThunder(float* pVolume, int* pVariant)
{
    if (!sThunderReady)
    {
        return false;
    }
    sThunderReady = false;
    if (pVolume)
    {
        *pVolume = sThunderVolume;
    }
    if (pVariant)
    {
        *pVariant = sThunderVariant;
    }
    return true;
}

void ReplaceMarker(std::string& text, const char* pMarker, const std::string& value)
{
    const std::string marker(pMarker);
    for (size_t at = text.find(marker); at != std::string::npos; at = text.find(marker, at + value.size()))
    {
        text.replace(at, marker.size(), value);
    }
}

// The sky's fragment source with this device's cloud march in it.
std::string SkySource(int part)
{
    std::string out = "#define REG2_SKY_PART " + std::to_string(part) + "\n" + kSkyFS;
    ReplaceMarker(out, "REG2_SKY_STEPS", std::to_string(SkySteps()));
    ReplaceMarker(out, "REG2_SKY_OCT", std::to_string(SkyOctaves()));
    return out;
}

void LookUpSky(const GLFuncs& gl, const PortShader::Program& program, SkyUniforms* p)
{
    p->mTop = PortShader::Uniform(gl, program, "uTop");
    p->mHorizon = PortShader::Uniform(gl, program, "uHorizon");
    p->mSunDir = PortShader::Uniform(gl, program, "uSunDir");
    p->mSunColour = PortShader::Uniform(gl, program, "uSunColour");
    p->mRight = PortShader::Uniform(gl, program, "uRight");
    p->mUp = PortShader::Uniform(gl, program, "uUp");
    p->mFwd = PortShader::Uniform(gl, program, "uFwd");
    p->mTanHalf = PortShader::Uniform(gl, program, "uTanHalf");
    p->mAspect = PortShader::Uniform(gl, program, "uAspect");
    p->mClouds = PortShader::Uniform(gl, program, "uClouds");
    p->mTime = PortShader::Uniform(gl, program, "uTime");
    p->mDay = PortShader::Uniform(gl, program, "uDay");
    p->mHoleView = PortShader::Uniform(gl, program, "uHoleView");
    p->mEye = PortShader::Uniform(gl, program, "uEye");
    p->mFlash = PortShader::Uniform(gl, program, "uFlash");
    p->mBoltSeed = PortShader::Uniform(gl, program, "uBoltSeed");
    p->mCloudTex = PortShader::Uniform(gl, program, "uCloudTex");
    p->mDepth = PortShader::Uniform(gl, program, "uSceneDepth");
    p->mDepthOn = PortShader::Uniform(gl, program, "uSceneDepthOn");
}

float sTargetScale = -1.0f;
// Two eyes side by side (PLAN-VR): each is drawn into a target half the frame's width, the size of the half it is
// shown in. A full-width target cost every eye twice the fragments it has room for.
bool sStereoTarget, sTargetIsStereo;

bool Ensure(GLRenderer* pRenderer)
{
    if (sFailed || !pRenderer || PortShader::StartSkips3D()) // turn 1030
    {
        return false;
    }
    const float wantedScale = RenderScale();
    const int frameWidth = sEyeW > 0 ? sEyeW : pRenderer->TargetWidth();
    const int frameHeight = sEyeH > 0 ? sEyeH : pRenderer->TargetHeight();
    if (sReady && sFrameWidth == frameWidth && sFrameHeight == frameHeight &&
        fabsf(sTargetScale - wantedScale) < 0.001f && sColourHdr == HdrOn() && sTargetIsStereo == sStereoTarget)
    {
        return true;
    }
    SetRenderer(pRenderer);
    const GLFuncs& gl = Funcs();
    const char* pVersion = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
    sEs = pVersion && strncmp(pVersion, "OpenGL ES", 9) == 0;
    // The light tables' budget has to be known before the first shader is compiled: the count is part of the source.
    ProbeLightBudget(gl);

    sFrameWidth = frameWidth;
    sFrameHeight = frameHeight;
    // The 3D target is the frame's size times RenderScale: the pass is fill-rate bound (the world and model
    // fragments, the post pass), so a phone renders it smaller and Compose stretches it into the frame the game
    // draws its HUD over. The 2D view is untouched — it draws into the game's own target at full size.
    const float scale = wantedScale;
    sTargetScale = scale;
    sTargetIsStereo = sStereoTarget;
    sWidth = static_cast<int>(static_cast<float>(sFrameWidth) * scale * (sStereoTarget ? 0.5f : 1.0f) + 0.5f);
    sHeight = static_cast<int>(static_cast<float>(sFrameHeight) * scale + 0.5f);
    if (sWidth < 64)
    {
        sWidth = 64;
    }
    if (sHeight < 64)
    {
        sHeight = 64;
    }
    if (sWidth <= 0 || sHeight <= 0 || !CreateTarget(gl))
    {
        PortShader::NoteFailure("the 3D frame's target");
        sReady = false; // from above the game draws its own picture again
        sFailed = true;
        return false;
    }
    if (sReady) // only the frame's size is new
    {
        return true;
    }

    // Turn 962: shader/veil.glsl (the view change's veil and defocus) is prepended to both shaders that put the 3D
    // picture into the game's frame, so the blur lands on the picture under the HUD the game draws next.
    const std::string presentFs = std::string(PortShaderText::kVeilFrag) + kPresentFS;
    const std::string postFs = "#define REG2_HALF_INPUT 1\nuniform highp sampler2D uHalfDepth;\n" +
                               std::string(PortShaderText::kVeilFrag) + kPostFS;
    sPresentProgram = PortShader::Build(gl, sEs, kPresentVS, presentFs.c_str(), "render3d/present");
    if (!sPresentProgram.mOk)
    {
        sFailed = true;
        return false;
    }
    sPostProgram = PortShader::Build(gl, sEs, kPresentVS, postFs.c_str(), "render3d/post");
    if (!sPostProgram.mOk)
    {
        sFailed = true;
        return false;
    }
    qImage = PortShader::Uniform(gl, sPostProgram, "uImage");
    qDepth = PortShader::Uniform(gl, sPostProgram, "uDepth");
    qTexel = PortShader::Uniform(gl, sPostProgram, "uTexel");
    qNear = PortShader::Uniform(gl, sPostProgram, "uNear");
    qFar = PortShader::Uniform(gl, sPostProgram, "uFar");
    qFocus = PortShader::Uniform(gl, sPostProgram, "uFocus");
    qDof = PortShader::Uniform(gl, sPostProgram, "uDof");
    qRays = PortShader::Uniform(gl, sPostProgram, "uRays");
    qSunUv = PortShader::Uniform(gl, sPostProgram, "uSunUv");
    qSunFront = PortShader::Uniform(gl, sPostProgram, "uSunFront");
    qSunColour = PortShader::Uniform(gl, sPostProgram, "uSunColour");
    qTime = PortShader::Uniform(gl, sPostProgram, "uTime");
    qFlip = PortShader::Uniform(gl, sPostProgram, "uFlipY");
    qEye = PortShader::Uniform(gl, sPostProgram, "uEye");
    qRight = PortShader::Uniform(gl, sPostProgram, "uRight");
    qUp = PortShader::Uniform(gl, sPostProgram, "uUp");
    qFwd = PortShader::Uniform(gl, sPostProgram, "uFwd");
    qTan = PortShader::Uniform(gl, sPostProgram, "uTan");
    qPrevEye = PortShader::Uniform(gl, sPostProgram, "uPrevEye");
    qPrevRight = PortShader::Uniform(gl, sPostProgram, "uPrevRight");
    qPrevUp = PortShader::Uniform(gl, sPostProgram, "uPrevUp");
    qPrevFwd = PortShader::Uniform(gl, sPostProgram, "uPrevFwd");
    qPrevTan = PortShader::Uniform(gl, sPostProgram, "uPrevTan");
    qBlur = PortShader::Uniform(gl, sPostProgram, "uBlur");
    qBloom = PortShader::Uniform(gl, sPostProgram, "uBloom");
    qFxaa = PortShader::Uniform(gl, sPostProgram, "uFxaa");
    qTone = PortShader::Uniform(gl, sPostProgram, "uTone");
    qSunCloud = PortShader::Uniform(gl, sPostProgram, "uSunCloud");
    qHeatCount = PortShader::Uniform(gl, sPostProgram, "uHeatCount");
    qHeat = PortShader::Uniform(gl, sPostProgram, "uHeat[0]");
    qHeatDebug = PortShader::Uniform(gl, sPostProgram, "uHeatDebug");
    qWave = PortShader::Uniform(gl, sPostProgram, "uWave[0]");
    // The two-part sky first; a driver that refuses it, or the switch, gets the sky in one piece.
    const char* pSplit = getenv("REG2_3D_CLOUDSCALE");
    sSkySplit = !(pSplit && atof(pSplit) >= 1.0);
    if (sSkySplit)
    {
        sCloudProgram = PortShader::Build(gl, sEs, kSkyVS, SkySource(1).c_str(), "render3d/clouds");
        sSkyProgram = PortShader::Build(gl, sEs, kSkyVS, SkySource(2).c_str(), "render3d/sky");
        sSkySplit = sCloudProgram.mOk && sSkyProgram.mOk;
        LookUpSky(gl, sCloudProgram, &sCloud);
    }
    if (!sSkySplit)
    {
        sSkyProgram = PortShader::Build(gl, sEs, kSkyVS, SkySource(0).c_str(), "render3d/sky");
    }
    if (!sSkyProgram.mOk)
    {
        sFailed = true;
        return false;
    }
    LookUpSky(gl, sSkyProgram, &sSky);
    gl.glGenVertexArrays(1, &sSkyVao);
    pImage = PortShader::Uniform(gl, sPresentProgram, "uImage");
    pFlip = PortShader::Uniform(gl, sPresentProgram, "uFlipY");
    pTexel = PortShader::Uniform(gl, sPresentProgram, "uTexel");
    pSharpen = PortShader::Uniform(gl, sPresentProgram, "uSharpen");
    // Turn 962: the view change's veil and defocus of the composite and of the GL post pass.
    pVeil = PortShader::Uniform(gl, sPresentProgram, "uVeil");
    pVeilBlur = PortShader::Uniform(gl, sPresentProgram, "uVeilBlur");
    pVeilAspect = PortShader::Uniform(gl, sPresentProgram, "uVeilAspect");
    qVeil = PortShader::Uniform(gl, sPostProgram, "uVeil");
    qVeilBlur = PortShader::Uniform(gl, sPostProgram, "uVeilBlur");
    qVeilAspect = PortShader::Uniform(gl, sPostProgram, "uVeilAspect");
    qGatherSurface = PortShader::Uniform(gl, sPostProgram, "uGatherSurface");
    qGatherAir = PortShader::Uniform(gl, sPostProgram, "uGatherAirTex");
    qHalfDepth = PortShader::Uniform(gl, sPostProgram, "uHalfDepth");
    qGatherDim = PortShader::Uniform(gl, sPostProgram, "uGatherDim");
    qGatherOn = PortShader::Uniform(gl, sPostProgram, "uGatherOn");
    qHdrPost = PortShader::Uniform(gl, sPostProgram, "uHdrPost");
    gl.glGenVertexArrays(1, &sVao);
    sReady = true;
    return true;
}

bool Failed()
{
    return sFailed || PortShader::StartSkips3D();
}

bool Ready()
{
    return sReady;
}

void SetShadowLightBasis(const Vec3& centre)
{
    // The light looks along the sun, from a box centred on the character: right and up are any pair across that
    // direction, and the world's own up keeps the map from tumbling as the sun moves.
    // Turn 1027: the day clock moves the sun every frame, and a map of the level is only worth keeping for a light
    // that stands still, so the shadows' sun moves in steps of 0.001 (a texel or two of the near map at a shadow's
    // tip, some ten steps a second). REG2_3D_SUNSTEP sets the step, 0 follows the clock.
    static Vec3 sHeldSun = {0.0f, 0.0f, 0.0f};
    const char* pStep = getenv("REG2_3D_SUNSTEP");
    const float step = pStep && *pStep ? static_cast<float>(atof(pStep)) : 0.001f;
    const Vec3 toSun = EffectiveSun().mToSun;
    if (fabsf(toSun.mX - sHeldSun.mX) + fabsf(toSun.mY - sHeldSun.mY) + fabsf(toSun.mZ - sHeldSun.mZ) >= step)
    {
        sHeldSun = toSun;
    }
    Vec3 fwd = {-sHeldSun.mX, -sHeldSun.mY, -sHeldSun.mZ};
    const float len = sqrtf(fwd.mX * fwd.mX + fwd.mY * fwd.mY + fwd.mZ * fwd.mZ);
    if (len > 1e-4f)
    {
        fwd.mX /= len;
        fwd.mY /= len;
        fwd.mZ /= len;
    }
    Vec3 right = {fwd.mY * 1.0f - fwd.mZ * 0.0f, fwd.mZ * 0.0f - fwd.mX * 1.0f, 0.0f};
    float rightLen = sqrtf(right.mX * right.mX + right.mY * right.mY);
    if (rightLen < 1e-4f)
    {
        right = Vec3{1.0f, 0.0f, 0.0f};
        rightLen = 1.0f;
    }
    right.mX /= rightLen;
    right.mY /= rightLen;
    right.mZ /= rightLen;
    const Vec3 up = {right.mY * fwd.mZ - right.mZ * fwd.mY, right.mZ * fwd.mX - right.mX * fwd.mZ,
                     right.mX * fwd.mY - right.mY * fwd.mX};
    sLightRight = right;
    sLightUp = up;
    sLightFwd = fwd;
    sLightCentre = centre;
}

Vec3 NearLightFwd()
{
    return sLightFwd;
}

bool StepFarLight()
{
    // Turn 912: the day clock moves the sun half a degree a second, and the far map is the level into 8192 texels a side.
    // A step of the clock waits half a second; a jump (a cheat, a loaded game) goes at once.
    static Uint64 sSteppedNs;
    SetShadowLightBasis(sLightCentre);
    const float drift = fabsf(sLightFwd.mX - sLightFarFwd.mX) + fabsf(sLightFwd.mY - sLightFarFwd.mY) +
                        fabsf(sLightFwd.mZ - sLightFarFwd.mZ);
    const Uint64 now = SDL_GetTicksNS();
    if (drift <= 0.002f || (drift <= 0.05f && now - sSteppedNs < 500000000ull))
    {
        return false;
    }
    sSteppedNs = now;
    sLightFarRight = sLightRight;
    sLightFarUp = sLightUp;
    sLightFarFwd = sLightFwd;
    return true;
}

void BeginShadowState(const GLFuncs& gl, GLuint fbo, int size)
{
    gl.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.glViewport(0, 0, size, size);
    gl.glEnable(GL_DEPTH_TEST);
    gl.glDepthFunc(GL_LESS);
    gl.glDepthMask(GL_TRUE);
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    // Turn 306: in Vulkan-only mode nothing samples the GL depth map, so the clear of the 8192² far target (2 ms a
    // frame) is skipped — the pass still walks this frame's casters for the capture.
    if (!VulkanOnly())
    {
        gl.glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        gl.glClear(GL_DEPTH_BUFFER_BIT);
    }
}

void SetSunShadowsEnabled(bool enabled)
{
    sSunShadowsEnabled = enabled;
}

bool SunShadowsEnabled()
{
    return sSunShadowsEnabled;
}

void SetNight(float night)
{
    sNight = night < 0.0f ? 0.0f : (night > 1.0f ? 1.0f : night);
}

float Night()
{
    return sNight;
}

void SetLampEyeQuery(LampEye (*pQuery)(float x, float y, float z))
{
    sLampEyeQuery = pQuery;
}

bool BeginShadow(const Vec3& centre)
{
    if (!sReady || !sSunShadowsEnabled)
    {
        return false;
    }
    const GLFuncs& gl = Funcs();
    if (!CreateShadowTarget(gl))
    {
        return false;
    }
    SetShadowLightBasis(centre);
    if (sExtentOverride > 0.0f)
    {
        // The top-down view's own small box: one map, drawn whenever the sun has moved.
        sLightFarRight = sLightRight;
        sLightFarUp = sLightUp;
        sLightFarFwd = sLightFwd;
    }
    sShadowPass = true;
    sShadowNearPass = false;
    if (sShadowGl)
    {
        BeginShadowState(gl, sShadowFbo, ShadowSize());
    }
    return true;
}

void EndShadow()
{
    if (!sReady)
    {
        return;
    }
    const GLFuncs& gl = Funcs();
    if (sShadowGl)
    {
        if (const char* pShot = getenv("REG2_3D_SHADOWSHOT"))
        {
            // The sun's depth map as a PGM, for checking that the pass rendered the level and not a blank page.
            static bool sDone;
            if (!sDone)
            {
                sDone = true;
                WriteDepthMap(gl, sShadowFbo, ShadowSize(), pShot, true);
            }
        }
    }
    if (sShadowGl)
    {
        gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    sShadowPass = false;
}

float NearShadowExtent()
{
    return kNearShadowExtent;
}

bool BeginShadowNear(const Vec3& centre)
{
    if (!sReady || !sSunShadowsEnabled)
    {
        return false;
    }
    const GLFuncs& gl = Funcs();
    if (!CreateNearShadowTarget(gl))
    {
        return false;
    }
    // Same sun and same basis as the far map, only the box is the 48 cells around the character: the shader can
    // use one ProjectLight for both passes with the extent and depth range UploadLight hands it.
    SetShadowLightBasis(centre);
    sShadowPass = true;
    sShadowNearPass = true;
    if (sNearShadowGl)
    {
        BeginShadowState(gl, sNearShadowFbo, NearShadowSize());
    }
    return true;
}

void EndShadowNear()
{
    if (!sReady)
    {
        return;
    }
    const GLFuncs& gl = Funcs();
    if (sNearShadowGl)
    {
        if (const char* pShot = getenv("REG2_3D_NEARSHADOWSHOT"))
        {
            static bool sDone;
            if (!sDone)
            {
                sDone = true;
                WriteDepthMap(gl, sNearShadowFbo, NearShadowSize(), pShot, true);
            }
        }
    }
    if (sNearShadowGl)
    {
        gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    sShadowPass = false;
    sShadowNearPass = false;
}

bool ShadowNearPass()
{
    return sShadowNearPass;
}

GLuint ShadowNearTexture()
{
    return sNearShadowCreated && sNearShadowGl ? sNearShadowTex : 0;
}

int BeginLampShadows(const Vec3& centre)
{
    LampSlot previous[kLampShadowSlots];
    for (int slot = 0; slot < kLampShadowSlots; slot++)
    {
        previous[slot] = sLampSlots[slot];
        sLampSlots[slot] = {};
        sLampSlots[slot].mIndex = -1;
    }
    sLampShadowPass = false;
    sLampPassSlot = -1;
    sLampCapturedMask = 0;
    sLampCaptureMasked = false;
    if (!sReady || sDynamicCount <= 0)
    {
        return 0;
    }
    const GLFuncs& gl = Funcs();
    if (!CreateLampTarget(gl))
    {
        return 0;
    }
    // Which lights: a pool is visible long before its lamp is the nearest one, so several nearby lamps need a map at
    // once. Score by reach and brightness over distance from the character — never the camera — and give the
    // previous frame's slots a small bonus so two similar lamps do not trade places every frame. The choice is the
    // same in every camera direction: a lamp behind the camera keeps its shadow map, so turning the view shows the
    // shadows that were already there instead of making them appear and disappear.
    struct Candidate
    {
        int mIndex;
        float mScore;
        float mPlain; // without the bonus for the last frame's slots
        float mEdge;  // cells left to the distance it is dropped at
    };
    Candidate candidates[kMaxDynamicLights];
    int count = 0;
    // Turn 864: a car's headlight beam gets a shadow tile of its own again — the cone from the lamp along the beam,
    // so what stands in front of a car at night (a body, a bollard, a fence) throws its shadow ahead of the car.
    // Turn 186 took the beams out of the atlas as the suspected source of the amdgpu ring timeout; the timeout's real
    // cause was the derivatives in non-uniform control flow fixed in turn 185 (gFacetNormal, uDynShadowSlot), and the
    // beams are back with what turn 186 lacked: a hard cap on how many of them may hold a slot (two — the nearest
    // cars), a distance cut (a beam further than kBeamShadowReach cells from the character is a few pixels) and a
    // narrower cone (tan 1.8 instead of 2.4, which still covers the beam's 0.06 + 0.58·ahead gaussian and the road
    // under it). The point lamps keep the rest of the atlas; 16 slots hold 14 street lamps beside the two beams.
    // REG2_3D_BEAMSHADOW=0 leaves the beams out for an A/B.
    // Turn 1033: a car's two headlights are one light now, with one tile: a quarter of the table, the four nearest cars.
    const int kBeamShadowSlots = std::max(LampSlotCount() / 4, 1);
    constexpr float kBeamShadowReach = 14.0f;
    for (int i = 0; i < sDynamicCount; i++)
    {
        const DynamicLight& light = sDynamicLights[i];
        // The game's own sources include small ones: a headlight is a 1.2-cell beam, a muzzle flash or a burning
        // body a 1.2-1.4-cell point light. They were left out by a flat 1.5-cell cut, which is why a car's lights
        // never threw the shadows of what stood in front of them. Brake lights (0.45) stay out: their pool is
        // smaller than a shadow texel.
        const bool beam = light.mBeam > 0.5f;
        if (light.mRange < 1.1f)
        {
            continue;
        }
        const float dx = light.mPos.mX - centre.mX;
        const float dy = light.mPos.mY - centre.mY;
        const float dz = light.mPos.mZ - centre.mZ;
        const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
        if (distance > light.mRange + (beam ? 9.0f : 18.0f))
        {
            continue;
        }
        if (beam && distance > kBeamShadowReach)
        {
            continue;
        }
        if (!beam && sLampEyeQuery && !sLampEyeQuery(light.mPos.mX, light.mPos.mY, light.mPos.mZ).mCasts)
        {
            continue;
        }
        // What the engine actually emits: the colour is already intensity times the day-night share. A dark or
        // flickering-off lamp must not win a slot over a bright one, and a beam is what the driver sees the road by.
        const float bright = light.mColour.mX * 0.30f + light.mColour.mY * 0.59f + light.mColour.mZ * 0.11f;
        float score = (light.mRange / (distance + 1.0f)) * (0.15f + bright) * (beam ? 3.2f : 1.0f);
        const float plain = score;
        for (int slot = 0; slot < kLampShadowSlots; slot++)
        {
            if (!previous[slot].mActive)
            {
                continue;
            }
            const float px = light.mPos.mX - previous[slot].mPos.mX;
            const float py = light.mPos.mY - previous[slot].mPos.mY;
            const float pz = light.mPos.mZ - previous[slot].mPos.mZ;
            if (px * px + py * py + pz * pz < 1.5f * 1.5f)
            {
                score *= 1.05f; // no more: the one that takes over starts without a shadow (mShare)
                break;
            }
        }
        candidates[count].mIndex = i;
        candidates[count].mScore = score;
        candidates[count].mPlain = plain;
        candidates[count].mEdge = (beam ? fminf(kBeamShadowReach, light.mRange + 9.0f) : light.mRange + 18.0f) - distance;
        count++;
    }
    for (int i = 0; i < count; i++)
    {
        for (int j = i + 1; j < count; j++)
        {
            if (candidates[j].mScore > candidates[i].mScore)
            {
                const Candidate swap = candidates[i];
                candidates[i] = candidates[j];
                candidates[j] = swap;
            }
        }
    }
    // The table holds kLampShadowSlots, and a frame fills LampSlotCount() of them (fewer on a phone: every active
    // slot is a depth pass over the world and the models).
    const int slotsGiven = LampSlotCount();
    bool slotTaken[kLampShadowSlots] = {};
    float left[2] = {}; // the best score of a lamp and of a beam left without a slot
    float plainOf[kLampShadowSlots] = {}, edgeOf[kLampShadowSlots] = {};
    const int beamBudget = getenv("REG2_3D_BEAMSHADOW") && atoi(getenv("REG2_3D_BEAMSHADOW")) == 0 ? 0 : kBeamShadowSlots;
    int beamsGiven = 0;
    int assigned = 0;
    for (int k = 0; k < count; k++)
    {
        const DynamicLight& light = sDynamicLights[candidates[k].mIndex];
        if (assigned >= slotsGiven)
        {
            float& best = left[light.mBeam > 0.5f ? 1 : 0];
            best = fmaxf(best, candidates[k].mPlain);
            continue;
        }
        if (light.mBeam > 0.5f && beamsGiven >= beamBudget)
        {
            left[1] = fmaxf(left[1], candidates[k].mPlain);
            continue; // the point lamps take the slot instead (a beam beyond the cap never displaces a street lamp)
        }
        int slot = -1;
        for (int s = 0; s < slotsGiven; s++)
        {
            if (previous[s].mActive && !slotTaken[s] && fabsf(light.mPos.mX - previous[s].mPos.mX) < 1.5f &&
                fabsf(light.mPos.mY - previous[s].mPos.mY) < 1.5f &&
                fabsf(light.mPos.mZ - previous[s].mPos.mZ) < 1.5f)
            {
                slot = s;
                break;
            }
        }
        if (slot < 0)
        {
            for (int s = 0; s < slotsGiven; s++)
            {
                if (!slotTaken[s])
                {
                    slot = s;
                    break;
                }
            }
        }
        if (slot < 0)
        {
            continue;
        }
        slotTaken[slot] = true;
        assigned++;
        if (light.mBeam > 0.5f)
        {
            beamsGiven++;
        }
        LampSlot& out = sLampSlots[slot];
        out.mActive = true;
        out.mIndex = candidates[k].mIndex;
        out.mPos = light.mPos;
        out.mShadowPos = light.mPos;
        // Turn 1137: half the width of what shines, in cells: a headlamp's glass, a lamp's globe, a wide sign or a fire.
        out.mWidth = light.mBeam > 0.5f ? 0.022f : fminf(0.022f + 0.005f * light.mRange, 0.055f);
        plainOf[slot] = candidates[k].mPlain, edgeOf[slot] = candidates[k].mEdge;
        // The light's own direction: a beam points along (mDirX, mDirY), tilted down a little so the cone reaches the
        // road; a plain lamp shines straight down (its pool is under it).
        Vec3 fwd;
        if (light.mBeam > 0.5f)
        {
            fwd = {light.mDirX, light.mDirY, IsSpot(light) ? -0.12f : -0.35f};
        }
        else
        {
            fwd = {0.0f, 0.0f, -1.0f};
        }
        const float len = sqrtf(fwd.mX * fwd.mX + fwd.mY * fwd.mY + fwd.mZ * fwd.mZ);
        if (len > 1e-4f)
        {
            fwd.mX /= len;
            fwd.mY /= len;
            fwd.mZ /= len;
        }
        Vec3 right = {fwd.mY, -fwd.mX, 0.0f};
        float rightLen = sqrtf(right.mX * right.mX + right.mY * right.mY);
        if (rightLen < 1e-4f)
        {
            right = {1.0f, 0.0f, 0.0f};
            rightLen = 1.0f;
        }
        right.mX /= rightLen;
        right.mY /= rightLen;
        const Vec3 up = {right.mY * fwd.mZ - right.mZ * fwd.mY, right.mZ * fwd.mX - right.mX * fwd.mZ,
                         right.mX * fwd.mY - right.mY * fwd.mX};
        out.mRight = right;
        out.mUp = up;
        out.mFwd = fwd;
        // The cone must cover the light's whole pool on the floor below it: a low lamp (0.5 cells over the road)
        // with a fixed tan 6.0 covered only ~3 cells of a 5-cell pool, so its shadows ended on a straight line in
        // the middle of the pool. The floor under the lamp comes from the map when available; the cone is the
        // horizon distance of the light sphere over that height plus a margin for the PCF. A beam keeps its 60°.
        LampEye eye = {light.mPos.mX, light.mPos.mY, light.mPos.mZ - 1.2f, 1e6f, true};
        if (sLampEyeQuery && light.mBeam <= 0.5f)
        {
            eye = sLampEyeQuery(light.mPos.mX, light.mPos.mY, light.mPos.mZ);
        }
        float height = light.mPos.mZ - eye.mGround;
        if (height < 0.25f)
        {
            height = 0.25f;
        }
        if (light.mBeam > 0.5f)
        {
            // Turn 864: `tan` 1.8 instead of the 2.4 of turn 185 — the beam's own half-width is 0.06 + 0.58·ahead
            // (1.2 cells at its reach) and the road below it, and the shadow camera sits at the lamp (the light's
            // z, lifted to the model's headlamp in frame3d.cpp) looking along the beam tilted 0.35 down.
            out.mTan = 1.8f;
            out.mNear = 0.08f;
            // Cover the light's own reach and no more: the old 6-cell floor on a 1.2-cell headlight spread 1024
            // texels over five times the distance the beam lights, wasting four fifths of the map. A small floor
            // keeps the depth range valid while letting a short beam use the whole tile.
            const float reach = light.mRange * 1.25f;
            out.mFar = reach > 0.6f ? reach : 0.6f;
            out.mReach = out.mFar + 1.0f;
            if (IsSpot(light))
            {
                out.mTan = kSpotSpread + 0.06f;
                out.mFar = fmaxf(light.mRange, 1.0f);
                out.mReach = out.mFar + 0.5f;
            }
        }
        else
        {
            // Turn 387: a plain lamp casts its shadow from where the lamp is, not from straight above. The turn 199
            // camera 120 cells up laid every lamp's shadow under its caster — one directionless shadow for every
            // light in the street, where the user asked for shadows falling from several sources in their own
            // directions. The eye is the lamp head itself (fwd straight down, the pool on the floor a plane at the
            // eye's own height, so the whole tile is spent on the pool), raised to kMinEye when the light is low —
            // a wall lamp 1.5 cells up would otherwise stretch a body's shadow half across the street. The cone
            // covers the pool (`tan = extent / eyeHeight`); `near`/`far` are the eye-to-floor distances, not a
            // camera far above. The culling reach is measured from the lamp position, as before.
            const float range = light.mRange;
            const float pool = sqrtf(range * range - height * height > 0.25f ? range * range - height * height : 0.25f);
            const float extent = pool + 0.9f;
            const float ground = eye.mGround;
            // Turn 1124: under a bridge no higher than its underside. From over the deck the map held the deck alone, and
            // whoever crossed the bridge stood in the light of the lamp under it.
            const float eyeHeight = fmaxf(fminf(fmaxf(height, 2.2f), eye.mDeck - 0.06f - ground), fmaxf(height, 0.4f));
            out.mShadowPos = {eye.mX, eye.mY, ground + eyeHeight};
            out.mTan = extent / eyeHeight;
            // Turn 1167: nothing at the lamp's own height casts: a floodlight on a wall threw its own housing over the street.
            out.mNear = fmaxf(fminf(eyeHeight - 0.9f, 0.45f), 0.05f);
            out.mFar = eyeHeight + 1.0f;
            out.mReach = extent + 2.5f;
        }
    }
    // Turn 1124: a lamp's shadow comes and goes by degrees. The last ones of the table stand little above the best one left
    // out; at the same score as that one they have no shadow, half as much again gives the whole of it, and the last cells
    // to the distance they are dropped at take it away too. With all or nothing the streets' shadows blinked as one drove.
    for (int slot = 0; slot < kLampShadowSlots; slot++)
    {
        if (sLampSlots[slot].mActive)
        {
            const float best = left[sDynamicLights[sLampSlots[slot].mIndex].mBeam > 0.5f ? 1 : 0];
            const float over = best > 0.0f ? (plainOf[slot] / best - 1.0f) / 0.5f : 1.0f;
            sLampSlots[slot].mShare = fmaxf(fminf(fminf(over, edgeOf[slot] / 2.5f), 1.0f), 0.0f);
        }
    }
    static int sDbgActive = -1;
    static bool sDbgWasActive[kLampShadowSlots];
    static Vec3 sDbgPos[kLampShadowSlots];
    static int sDbgCount;
    int activeNow = 0;
    bool dbgChanged = sDbgActive < 0;
    for (int s = 0; s < kLampShadowSlots; s++)
    {
        if (sLampSlots[s].mActive)
        {
            activeNow++;
        }
        const bool wasActive = sDbgWasActive[s];
        if (sLampSlots[s].mActive != wasActive ||
            (sLampSlots[s].mActive && (fabsf(sLampSlots[s].mPos.mX - sDbgPos[s].mX) > 0.05f ||
                                       fabsf(sLampSlots[s].mPos.mY - sDbgPos[s].mY) > 0.05f ||
                                       fabsf(sLampSlots[s].mPos.mZ - sDbgPos[s].mZ) > 0.05f)))
        {
            dbgChanged = true;
        }
    }
    if (getenv("REG2_3D_LAMPSHADOWDBG") && (dbgChanged || (sDbgCount++ % 60) == 0))
    {
        fprintf(stderr, "[lampshadow] %d slots active\n", activeNow);
        for (int s = 0; s < kLampShadowSlots; s++)
        {
            if (sLampSlots[s].mActive)
            {
                const DynamicLight& light = sDynamicLights[sLampSlots[s].mIndex];
                fprintf(stderr, "[lampshadow]   slot %d: light %d at %.2f %.2f %.2f beam %d range %.1f\n", s,
                        sLampSlots[s].mIndex, light.mPos.mX, light.mPos.mY, light.mPos.mZ,
                        light.mBeam > 0.5f ? 1 : 0, sLampSlots[s].mFar);
            }
        }
    }
    sDbgActive = activeNow;
    for (int s = 0; s < kLampShadowSlots; s++)
    {
        sDbgWasActive[s] = sLampSlots[s].mActive;
        sDbgPos[s] = sLampSlots[s].mActive ? sLampSlots[s].mPos : Vec3{0.0f, 0.0f, 0.0f};
    }
    return activeNow;
}

bool LampShadowSlotActive(int slot)
{
    return slot >= 0 && slot < kLampShadowSlots && sLampSlots[slot].mActive;
}

void LampShadowSlotSphere(int slot, Vec3* pCentre, float* pRadius)
{
    if (!LampShadowSlotActive(slot))
    {
        if (pCentre)
        {
            *pCentre = Vec3{0.0f, 0.0f, 0.0f};
        }
        if (pRadius)
        {
            *pRadius = 0.0f;
        }
        return;
    }
    if (pCentre)
    {
        *pCentre = sLampSlots[slot].mPos;
    }
    if (pRadius)
    {
        *pRadius = sLampSlots[slot].mReach;
    }
}

bool BeginLampShadowPass(int slot)
{
    if (!sReady || !sLampShadowCreated || !LampShadowSlotActive(slot))
    {
        return false;
    }
    const GLFuncs& gl = Funcs();
    const int col = slot % kLampShadowTilesX;
    const int row = slot / kLampShadowTilesX;
    sLampPassSlot = slot;
    sLampShadowPass = true;
    if (!sLampShadowGl)
    {
        // Turn 797: no GL atlas in a Vulkan-only 3D frame — the walk below is the capture the backend draws from.
        return true;
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sLampShadowFbo);
    gl.glViewport(col * LampShadowSize(), row * LampShadowSize(), LampShadowSize(), LampShadowSize());
    gl.glEnable(GL_DEPTH_TEST);
    gl.glDepthFunc(GL_LESS);
    gl.glDepthMask(GL_TRUE);
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_BLEND);
    gl.glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    // Slope-scaled depth offset in the depth map's own units: the receiving surface then never competes with the
    // caster side it faces away from, and the world-space bias the lookup applies can stay tiny enough that the
    // shadow hugs the body instead of peter-panning away from it.
    gl.glEnable(GL_POLYGON_OFFSET_FILL);
    gl.glPolygonOffset(2.0f, 2.0f);
    gl.glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    // Only this slot's tile: the rest of the atlas still holds the other lamps' maps for this frame.
    gl.glEnable(GL_SCISSOR_TEST);
    gl.glScissor(col * LampShadowSize(), row * LampShadowSize(), LampShadowSize(), LampShadowSize());
    gl.glClear(GL_DEPTH_BUFFER_BIT);
    gl.glDisable(GL_SCISSOR_TEST);
    return true;
}

void EndLampShadowPass()
{
    if (!sReady || !sLampShadowPass)
    {
        return;
    }
    const GLFuncs& gl = Funcs();
    if (sLampShadowGl && sLampPassSlot == 0)
    {
        if (const char* pShot = getenv("REG2_3D_LAMPSHADOWSHOT"))
        {
            static bool sDone;
            if (!sDone)
            {
                sDone = true;
                WriteDepthMap(gl, sLampShadowFbo, LampShadowSize(), pShot, false);
            }
        }
    }
    if (sLampShadowGl)
    {
        gl.glDisable(GL_POLYGON_OFFSET_FILL);
        gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    if (sLampPassSlot >= 0 && sLampPassSlot < kLampShadowSlots)
    {
        sLampCapturedMask |= 1u << sLampPassSlot;
    }
    sLampShadowPass = false;
    sLampPassSlot = -1;
}

void SetLampCaptureMasked(bool on)
{
    sLampCaptureMasked = on;
}

// Turn 797: whether this frame's shadow passes need their GL depth targets. The 3D frame sets it from VulkanOnly
// (frame3d.cpp PresentTpp): in a Vulkan-only 3D frame the GL maps are not allocated at all — the backend keeps its
// own — and the passes still run as the capture walk. The 2D view sets it true: there the GL map is what the view
// samples (the Vulkan-drawn depth is uploaded into it) and what the GL shadow pass draws into.
void SetGlShadowTargetsNeeded(bool needed)
{
    sGlShadowWanted = needed;
}

bool LampCaptureMask(unsigned int* pMask)
{
    if (pMask)
    {
        *pMask = sLampCapturedMask;
    }
    return sLampCaptureMasked;
}

bool LampShadowPass()
{
    return sLampShadowPass;
}

int LampShadowPassSlot()
{
    return sLampPassSlot;
}

GLuint LampShadowTexture()
{
    return sLampShadowCreated && sLampShadowGl ? sLampShadowTex : 0;
}

Vec3 LampShadowCentre()
{
    return sLampPassSlot >= 0 ? sLampSlots[sLampPassSlot].mPos : Vec3{0.0f, 0.0f, 0.0f};
}

float LampShadowReach()
{
    return sLampPassSlot >= 0 ? sLampSlots[sLampPassSlot].mReach : 0.0f;
}

bool ShadowPass()
{
    return sShadowPass;
}

GLuint ShadowTexture()
{
    return sShadowCreated && sShadowGl ? sShadowTex : 0;
}

bool BeginReflection()
{
    if (!sReady)
    {
        return false;
    }
    const GLFuncs& gl = Funcs();
    if (!CreateReflectionTarget(gl))
    {
        return false;
    }
    sReflectionAvailable = false;
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sReflectionFbo);
    gl.glViewport(0, 0, sReflectionW, sReflectionH);
    gl.glEnable(GL_DEPTH_TEST);
    gl.glDepthFunc(GL_LESS);
    gl.glDepthMask(GL_TRUE);
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    // Transparent black: alpha 0 means "no world geometry reflected here", and the water shader falls back to the
    // sky reflection built into SceneWater for those pixels.
    gl.glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    sReflectionPass = true;
    return true;
}

void EndReflection()
{
    if (!sReflectionPass)
    {
        return;
    }
    const GLFuncs& gl = Funcs();
    // REG2_3D_REFLECTIONSHOT=<file.png>: the mirror target as it was rendered, for checking the reflection itself
    // instead of guessing from the water surface it is sampled through.
    if (const char* pShot = getenv("REG2_3D_REFLECTIONSHOT"))
    {
        static bool sDone;
        if (!sDone)
        {
            sDone = true;
            std::vector<unsigned char> pixels(static_cast<size_t>(sReflectionW) * sReflectionH * 4);
            gl.glReadPixels(0, 0, sReflectionW, sReflectionH, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
            WritePng(pShot, pixels, sReflectionW, sReflectionH, true);
        }
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    sReflectionPass = false;
    sReflectionAvailable = true;
}

bool ReflectionPass()
{
    return sReflectionPass;
}

bool ReflectionAvailable()
{
    return sReflectionAvailable;
}

void SetReflectionAvailable(bool on)
{
    sReflectionAvailable = on && sReflectionCreated;
}

GLuint ReflectionTexture()
{
    return sReflectionAvailable && sReflectionCreated ? sReflectionTex : 0;
}

void SetReflectionClip(bool on, float z)
{
    sReflectionClipOn = on;
    sReflectionClipZ = z;
}

void SetMirrorZ(float z)
{
    sMirrorZ = z;
}

float MirrorZ()
{
    return sMirrorZ;
}

bool ReflectionClipOn()
{
    return sReflectionClipOn;
}

float ReflectionClipZ()
{
    return sReflectionClipZ;
}

void ScreenSize(int* pWidth, int* pHeight)
{
    if (pWidth)
    {
        *pWidth = sWidth;
    }
    if (pHeight)
    {
        *pHeight = sHeight;
    }
}

// Turn 593: soft particles. `SoftFxDistance` is the fade distance in cells (0.35 by default; REG2_3D_SOFTFX=0 turns
// the fade off, a number sets the distance). `CaptureSoftFxDepth` blits the scene target's depth into the copy the
// sprite program samples while the effect quads are drawn and returns that texture (0 when unavailable): it is
// called right before the quads, so the fade reads this frame's world, models and sprite cards.
float SoftFxDistance()
{
    const char* pSwitch = getenv("REG2_3D_SOFTFX");
    if (pSwitch && *pSwitch)
    {
        const float d = static_cast<float>(atof(pSwitch));
        return d > 0.0f ? d : 0.0f;
    }
    return 0.35f;
}

GLuint CaptureSoftFxDepth(const GLFuncs& gl)
{
    if (!sSoftDepthFbo || !sFbo || sWidth <= 0 || sHeight <= 0)
    {
        return 0;
    }
    GLint previous = 0;
    gl.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, sFbo);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sSoftDepthFbo);
    gl.glBlitFramebuffer(0, 0, sWidth, sHeight, 0, 0, sWidth, sHeight, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, static_cast<unsigned int>(previous));
    return sSoftDepthTex;
}

#if defined(REG2_VK3D)
namespace
{
// The sky values the GL sky draw is handed this frame: the Vulkan backends (vksky, vkworld) render the same sky from
// the same numbers so the two paths can be compared pixel by pixel.
PortVk3D::SkyParams CurrentSkyParams()
{
    PortVk3D::SkyParams vk = {};
    const Sun clearSun = EffectiveSun();
    const SkyGradient sky = WeatherSky();
    vk.mTop[0] = sky.mTop.mX;
    vk.mTop[1] = sky.mTop.mY;
    vk.mTop[2] = sky.mTop.mZ;
    vk.mHorizon[0] = clearSun.mSky.mX;
    vk.mHorizon[1] = clearSun.mSky.mY;
    vk.mHorizon[2] = clearSun.mSky.mZ;
    vk.mSunDir[0] = clearSun.mToSun.mX;
    vk.mSunDir[1] = clearSun.mToSun.mY;
    vk.mSunDir[2] = clearSun.mToSun.mZ;
    vk.mSunColour[0] = clearSun.mColour.mX;
    vk.mSunColour[1] = clearSun.mColour.mY;
    vk.mSunColour[2] = clearSun.mColour.mZ;
    vk.mRight[0] = sCamera.mRight.mX;
    vk.mRight[1] = sCamera.mRight.mY;
    vk.mRight[2] = sCamera.mRight.mZ;
    vk.mUp[0] = sCamera.mUp.mX;
    vk.mUp[1] = sCamera.mUp.mY;
    vk.mUp[2] = sCamera.mUp.mZ;
    vk.mFwd[0] = sCamera.mFwd.mX;
    vk.mFwd[1] = sCamera.mFwd.mY;
    vk.mFwd[2] = sCamera.mFwd.mZ;
    vk.mEye[0] = sCamera.mEye.mX;
    vk.mEye[1] = sCamera.mEye.mY;
    vk.mEye[2] = sCamera.mEye.mZ;
    vk.mTanHalf = sCamera.mTanHalfFov;
    vk.mAspect = sCamera.mAspect;
    vk.mClouds = sCurrent.mCloudCover;
    vk.mTime = sSkyTimeValue;
    vk.mDay = 1.0f - Night();
    vk.mHoleView = getenv("REG2_3D_HOLEVIEW") != nullptr ? 1.0f : 0.0f;
    vk.mFlash = sCurrent.mLightning;
    vk.mBoltSeed = sCurrent.mBoltSeed;
    vk.mSteps = SkySteps();
    vk.mOctaves = SkyOctaves();
    vk.mPixelHeight = sHeight;
    return vk;
}
} // namespace
#endif

// REG2_3D_CLOUDSCALE: the clouds' picture, of the 3D target (1 or more: no picture, the sky in one piece).
float CloudScale()
{
    const char* pScale = getenv("REG2_3D_CLOUDSCALE");
    const float scale = pScale && *pScale ? static_cast<float>(atof(pScale)) : 1.0f / 3.0f;
    return scale < 0.1f ? 0.1f : (scale > 0.99f ? 0.99f : scale);
}

namespace
{
void BindUnit(const GLFuncs& gl, int unit, GLuint texture)
{
    gl.glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    gl.glBindTexture(GL_TEXTURE_2D, texture);
    gl.glBindSampler(static_cast<GLuint>(unit), 0);
}

float EnvStrength(const char* pName, float fallback)
{
    const char* pEnv = getenv(pName);
    return pEnv && *pEnv ? static_cast<float>(atof(pEnv)) : fallback;
}

void UploadSky(const GLFuncs& gl, const SkyUniforms& u)
{
    // The gradient is the weather's palette at the clock's hour: the clock scales both colours and tints them
    // (warm at dawn and dusk, cool at night), the same numbers CurrentSkyParams hands the Vulkan sky.
    const Sun sun = EffectiveSun();
    const SkyGradient sky = WeatherSky();
    gl.glUniform3f(u.mTop, sky.mTop.mX, sky.mTop.mY, sky.mTop.mZ);
    gl.glUniform3f(u.mHorizon, sun.mSky.mX, sun.mSky.mY, sun.mSky.mZ);
    // The sky follows the camera and the sun of the clock: the disc moves with the hour and the clouds drift.
    gl.glUniform3f(u.mSunDir, sun.mToSun.mX, sun.mToSun.mY, sun.mToSun.mZ);
    gl.glUniform3f(u.mSunColour, sun.mColour.mX, sun.mColour.mY, sun.mColour.mZ);
    gl.glUniform3f(u.mRight, sCamera.mRight.mX, sCamera.mRight.mY, sCamera.mRight.mZ);
    gl.glUniform3f(u.mUp, sCamera.mUp.mX, sCamera.mUp.mY, sCamera.mUp.mZ);
    gl.glUniform3f(u.mFwd, sCamera.mFwd.mX, sCamera.mFwd.mY, sCamera.mFwd.mZ);
    gl.glUniform3f(u.mEye, sCamera.mEye.mX, sCamera.mEye.mY, sCamera.mEye.mZ);
    gl.glUniform1f(u.mTanHalf, sCamera.mTanHalfFov);
    gl.glUniform1f(u.mAspect, sCamera.mAspect);
    gl.glUniform1f(u.mClouds, sCurrent.mCloudCover);
    gl.glUniform1f(u.mTime, sSkyTimeValue);
    gl.glUniform1f(u.mDay, 1.0f - Night());
    static const bool sHoleView = getenv("REG2_3D_HOLEVIEW") != nullptr;
    gl.glUniform1f(u.mHoleView, sHoleView ? 1.0f : 0.0f);
    gl.glUniform1f(u.mFlash, sCurrent.mLightning);
    gl.glUniform1f(u.mBoltSeed, sCurrent.mBoltSeed);
}

// A colour picture to draw into, without a depth.
bool MakePicture(const GLFuncs& gl, GLuint* pTexture, GLuint* pFbo, GLint format, GLenum layout, GLenum type, int w, int h)
{
    if (!*pTexture)
    {
        gl.glGenTextures(1, pTexture);
        gl.glGenFramebuffers(1, pFbo);
    }
    BindUnit(gl, 0, *pTexture);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, layout, type, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, *pFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *pTexture, 0);
    return gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void FlatState(const GLFuncs& gl)
{
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDepthMask(GL_FALSE);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

// A phone's chip draws in tiles: leaving the 3D target in the middle of the frame to read its depth writes the whole
// picture out and in again. There the clouds go first and are marched behind the houses as well.
bool CloudsFirst()
{
#if defined(__ANDROID__)
    const float fallback = 1.0f;
#else
    const float fallback = 0.0f;
#endif
    return EnvStrength("REG2_3D_CLOUDSFIRST", fallback) > 0.0f;
}

// The clouds' picture. `depth`: the world is drawn already, what it covers is left out. Leaves its own framebuffer.
void DrawClouds(const GLFuncs& gl, bool depth)
{
    const int w = static_cast<int>(static_cast<float>(sWidth) * CloudScale()) + 1;
    const int h = static_cast<int>(static_cast<float>(sHeight) * CloudScale()) + 1;
    if (w != sCloudW || h != sCloudH)
    {
        sCloudW = w;
        sCloudH = h;
        // Bright edges against the sun are above 1; a driver without half floats cuts them off.
        if (!MakePicture(gl, &sCloudTex, &sCloudFbo, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h))
        {
            MakePicture(gl, &sCloudTex, &sCloudFbo, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w, h);
        }
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sCloudFbo);
    gl.glViewport(0, 0, w, h);
    FlatState(gl);
    ClipToEye(gl, w, h);
    gl.glUseProgram(sCloudProgram.mId);
    UploadSky(gl, sCloud);
    BindUnit(gl, 0, depth ? sDepthTex : 0);
    gl.glUniform1i(sCloud.mDepth, 0);
    gl.glUniform1f(sCloud.mDepthOn, depth ? 1.0f : 0.0f);
    gl.glBindVertexArray(sSkyVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(0);
}

// Where the clouds' shadow map lies: round the eye, seen along the sun, in whole texels, so that the picture does not
// swim under a walking eye.
void CloudMapPlace(const Sun& sun, float* pX, float* pY)
{
    const float cell = kCloudMapCells / static_cast<float>(kCloudMapSize);
    const float along = sCamera.mEye.mZ / (sun.mToSun.mZ > 0.06f ? sun.mToSun.mZ : 0.06f);
    *pX = floorf((sCamera.mEye.mX - sun.mToSun.mX * along) / cell) * cell;
    *pY = floorf((sCamera.mEye.mY - sun.mToSun.mY * along) / cell) * cell;
}

// The clouds' shadow map: drawn again when the clouds have moved on by a thirtieth of a second, when the light turned
// or when the eye left the middle.
void DrawCloudMap(const GLFuncs& gl)
{
    if (!PortScene::CloudMapOn())
    {
        return;
    }
    if (!sCloudMapTried)
    {
        sCloudMapTried = true;
        std::string text = "uniform vec3 uRight;\nuniform vec3 uUp;\nuniform vec3 uFwd;\nuniform float uTanHalf;\n"
                           "uniform float uAspect;\nuniform vec2 uNearFar;\n";
        text += LightingGlsl();
        const std::string body = PortScene::WithCore(text) + PortShaderText::kCloudMapFrag;
        sCloudMapProgram = PortShader::Build(gl, sEs, kPresentVS, body.c_str(), "render3d/cloudmap");
        if (sCloudMapProgram.mOk)
        {
            LookUpLight(gl, sCloudMapProgram, &sCloudMapLight);
            sCloudMapArea = PortShader::Uniform(gl, sCloudMapProgram, "uCloudArea");
            sCloudMapReady = MakePicture(gl, &sCloudMapTex, &sCloudMapFbo, GL_R8, GL_RED, GL_UNSIGNED_BYTE, kCloudMapSize,
                                         kCloudMapSize);
        }
        if (!sCloudMapReady)
        {
            PortLog3D("[render3d] no cloud shadows: their map could not be made\n");
        }
    }
    const Sun sun = EffectiveSun();
    if (!sCloudMapReady || sun.mToSun.mZ < 0.06f || sCurrent.mCloudCover < 0.03f)
    {
        return; // the shader does not read it either
    }
    float x, y;
    CloudMapPlace(sun, &x, &y);
    static float sDrawn[5];
    static GLuint sDrawnIn;
    const float now[5] = {sSkyTimeValue, sun.mToSun.mX, sun.mToSun.mY, sun.mToSun.mZ, sCurrent.mCloudCover};
    const float slack[5] = {1.0f / 30.0f, 0.001f, 0.001f, 0.001f, 0.002f};
    bool fresh = sDrawnIn == sCloudMapTex && fabsf(x - sCloudMapAt[0]) < 24.0f && fabsf(y - sCloudMapAt[1]) < 24.0f;
    for (int i = 0; i < 5; i++)
    {
        fresh = fresh && fabsf(now[i] - sDrawn[i]) < slack[i];
    }
    if (fresh)
    {
        return;
    }
    memcpy(sDrawn, now, sizeof(sDrawn));
    sDrawnIn = sCloudMapTex;
    sCloudMapAt[0] = x;
    sCloudMapAt[1] = y;
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sCloudMapFbo);
    gl.glViewport(0, 0, kCloudMapSize, kCloudMapSize);
    FlatState(gl);
    gl.glUseProgram(sCloudMapProgram.mId);
    UploadLight(gl, sCloudMapLight);
    gl.glUniform1f(PortShader::Uniform(gl, sCloudMapProgram, "uFlipY"), 1.0f);
    gl.glUniform4f(sCloudMapArea, x, y, kCloudMapCells, 0.0f);
    gl.glBindVertexArray(sVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(0);
}
} // namespace

void Begin()
{
    TaaBegin();
    // Turn 306: in Vulkan-only mode the GL 3D target is never shown, so its clear and sky are not drawn either.
    if (!sReady || VulkanOnly())
    {
        return;
    }
    const GLFuncs& gl = Funcs();
    DrawCloudMap(gl);
    if (sSkySplit && CloudsFirst())
    {
        DrawClouds(gl, false);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sFbo);
    gl.glViewport(0, 0, sWidth, sHeight);
    gl.glEnable(GL_DEPTH_TEST);
    gl.glDepthFunc(GL_LESS);
    gl.glDepthMask(GL_TRUE);
    // Two sided: a block's faces are all drawn, and a winding that disagrees with the normal is fixed in the
    // shader by flipping it for back faces, so nothing has to be culled away.
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    // The depth is cleared, the colour comes from the gradient: a flat clear could not give the fog a horizon.
    // Turn 786: the sky itself is no longer drawn here — DrawSky runs after the opaque world (see there).
    const Sun clearSun = EffectiveSun();
    gl.glClearColor(clearSun.mSky.mX, clearSun.mSky.mY, clearSun.mSky.mZ, 1.0f);
    gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    ClipToEye(gl, sWidth, sHeight); // till the post pass
}

// Turn 786: the sky after the opaque world instead of before it. The sky is the background, so every pixel the
// geometry already wrote (depth below the cleared 1.0) can never show it; with the depth test on (LEQUAL against
// the cleared 1.0) and the sky vertex stage at the far plane (sky.vert.glsl writes z = w) only the sky the frame
// actually shows is shaded — the 16-step, 5-octave cloud march used to run for the whole screen. The picture is
// the same pixel for pixel (the sky is the same function of the same values, the clear still holds the gradient).
void DrawSky()
{
    if (!sReady || VulkanOnly())
    {
        return;
    }
    const GLFuncs& gl = Funcs();
    if (sSkySplit && !CloudsFirst())
    {
        DrawClouds(gl, true);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, sFbo);
        gl.glViewport(0, 0, sWidth, sHeight);
        ClipToEye(gl, sWidth, sHeight);
    }
    gl.glEnable(GL_DEPTH_TEST);
    gl.glDepthFunc(GL_LEQUAL);
    gl.glDepthMask(GL_FALSE);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_CULL_FACE);
    gl.glUseProgram(sSkyProgram.mId);
    UploadSky(gl, sSky);
    if (sSkySplit)
    {
        BindUnit(gl, 0, sCloudTex);
        gl.glUniform1i(sSky.mCloudTex, 0);
    }
    gl.glBindVertexArray(sSkyVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(0);
    gl.glDepthMask(GL_TRUE);
    gl.glDepthFunc(GL_LESS);
#if defined(REG2_VK3D)
    // The API's "vksky <file.png>": the same sky, with the same camera and the same values, rendered by the Vulkan
    // backend (vk3d.cpp, docs-3d/VULKAN-3D.md) so the two paths can be compared pixel by pixel.
    {
        char vkPath[1024];
        PortTestApi::TakeVkSky(vkPath, sizeof(vkPath));
        if (vkPath[0])
        {
            const PortVk3D::SkyParams vk = CurrentSkyParams();
            PortTestApi::VkSkyDone(PortVk3D::SkyShot(vk, sWidth, sHeight, vkPath), vkPath);
        }
    }
#endif
}

// The 3D frame's post pass: depth of field and god rays in one full-screen pass. `focusDistance` is the
// distance from the eye to the point the view looks at (the character, or the tank's raised aim), so the depth of
// field keeps the player sharp. Disabled with REG2_3D_NOPOST=1; each effect can be scaled from the environment.
namespace
{
float Halton(unsigned int index, unsigned int base)
{
    float value = 0.0f, part = 1.0f;
    for (; index > 0; index /= base)
    {
        part /= static_cast<float>(base);
        value += part * static_cast<float>(index % base);
    }
    return value;
}

void TaaBegin()
{
    sTaaJitter[0] = sTaaJitter[1] = 0.0f;
    sTaaDrawn = false;
    sTaaFrame = sReady && sCamera.mValid && TaaOn();
    if (!sTaaFrame)
    {
        sTaaLastValid = sTaaKept = false;
        return;
    }
    // A smaller target needs more of them to have looked everywhere inside the frame's own pixels.
    const float ratio = static_cast<float>(sFrameHeight) / static_cast<float>(sHeight);
    const unsigned int steps = ratio > 1.6f ? 32u : (ratio > 1.1f ? 16u : 8u);
    const unsigned int step = sTaaCount++ % steps + 1u;
    sTaaJitter[0] = (Halton(step, 2) - 0.5f) * 2.0f / static_cast<float>(sWidth);
    sTaaJitter[1] = (Halton(step, 3) - 0.5f) * 2.0f / static_cast<float>(sHeight);
}

// The rows of shader/taa.glsl, and this frame becomes the last one: once a frame. `topDown`: the picture's first row is the
// top one (Vulkan), so everything that points up is turned over.
void TaaValues(float pRows[kTaaRows][4], bool topDown)
{
    memset(pRows, 0, sizeof(float) * kTaaRows * 4);
    const Camera& now = sCamera;
    const Uint64 ns = SDL_GetTicksNS();
    const Camera& last = sTaaLastValid ? sTaaLast : now;
    const float ex = now.mEye.mX - last.mEye.mX, ey = now.mEye.mY - last.mEye.mY, ez = now.mEye.mZ - last.mEye.mZ;
    const float ahead = now.mFwd.mX * last.mFwd.mX + now.mFwd.mY * last.mFwd.mY + now.mFwd.mZ * last.mFwd.mZ;
    // A cut, another size or a pause in between: nothing of the old picture is of use.
    const bool fresh = !sTaaLastValid || ex * ex + ey * ey + ez * ez > 9.0f || ahead < 0.5f || ns - sTaaLastNs > 400000000ull ||
                       sTaaLastW != sFrameWidth || sTaaLastH != sFrameHeight;
    if (fresh && EnvStrength("REG2_3D_TAADBG", 0.0f) > 0.0f)
    {
        fprintf(stderr, "[taa] history dropped: known %d, moved %.2f cells, ahead %.3f, %.0f ms since\n", sTaaLastValid ? 1 : 0,
                sqrtf(ex * ex + ey * ey + ez * ez), ahead, static_cast<double>(ns - sTaaLastNs) * 1e-6);
    }
    const float turn = topDown ? -1.0f : 1.0f;
    const auto put = [&](int row, const Vec3& v, float sign, float w) {
        pRows[row][0] = v.mX * sign;
        pRows[row][1] = v.mY * sign;
        pRows[row][2] = v.mZ * sign;
        pRows[row][3] = w;
    };
    const float eye[3] = {now.mEye.mX, now.mEye.mY, now.mEye.mZ};
    float onLens = 0.0f;
    const int boxes = PortModels3DDraw::MovingBoxes(eye, pRows + 12, kTaaBoxes, &onLens);
    put(0, now.mEye, 1.0f, now.mNear > 0.0f ? now.mNear : 0.05f);
    put(1, now.mRight, 1.0f, now.mTanHalfFov * now.mAspect);
    put(2, now.mUp, turn, now.mTanHalfFov);
    put(3, now.mFwd, 1.0f, 220.0f);
    put(4, last.mEye, 1.0f, onLens);
    put(5, last.mRight, 1.0f, last.mTanHalfFov * last.mAspect);
    put(6, last.mUp, turn, last.mTanHalfFov);
    put(7, last.mFwd, 1.0f, fresh ? 1.0f : 0.0f);
    const auto size = [&](int row, int w, int h) {
        pRows[row][0] = static_cast<float>(w);
        pRows[row][1] = static_cast<float>(h);
        pRows[row][2] = 1.0f / static_cast<float>(w);
        pRows[row][3] = 1.0f / static_cast<float>(h);
    };
    size(8, sWidth, sHeight);
    size(9, sFrameWidth, sFrameHeight);
    pRows[10][0] = 0.5f * sTaaJitter[0];
    pRows[10][1] = 0.5f * sTaaJitter[1] * turn;
    pRows[10][2] = static_cast<float>(boxes);
    pRows[10][3] = EnvStrength("REG2_3D_TAAVIEW", 0.0f);
    pRows[11][0] = EnvStrength("REG2_3D_TAAFRAMES", 12.0f);
    pRows[11][1] = EnvStrength("REG2_3D_TAACLIP", 1.5f);
    pRows[11][2] = EnvStrength("REG2_3D_TAACLIPMOVE", 1.0f);
    sTaaLast = now;
    sTaaLastValid = true;
    sTaaLastNs = ns;
    sTaaLastW = sFrameWidth;
    sTaaLastH = sFrameHeight;
}

void TaaEnd()
{
    sTaaJitter[0] = sTaaJitter[1] = 0.0f;
}

// The light gather over the target, ahead of the history (the post program's PostJoined): its distances move with the
// jitter, so behind the history every edge would flicker.
bool JoinGather(const GLFuncs& gl)
{
    if (!sJoinProgram.mOk)
    {
        return false;
    }
    if (!sJoinTex)
    {
        gl.glGenTextures(1, &sJoinTex);
        gl.glGenFramebuffers(1, &sJoinFbo);
    }
    if (sJoinW != sWidth || sJoinH != sHeight)
    {
        sJoinW = sWidth;
        sJoinH = sHeight;
        BindUnit(gl, 0, sJoinTex);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, sWidth, sHeight, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, sJoinFbo);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sJoinTex, 0);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sJoinFbo);
    gl.glViewport(0, 0, sWidth, sHeight);
    gl.glUseProgram(sJoinProgram.mId);
    BindUnit(gl, 5, sGatherTex[5]);
    BindUnit(gl, 3, sGatherTex[3]);
    BindUnit(gl, 2, sGatherTex[2]);
    BindUnit(gl, 1, sDepthTex);
    BindUnit(gl, 0, sColourTex);
    const auto at = [&](const char* pName) { return PortShader::Uniform(gl, sJoinProgram, pName); };
    gl.glUniform1i(at("uImage"), 0);
    gl.glUniform1i(at("uDepth"), 1);
    gl.glUniform1i(at("uGatherSurface"), 2);
    gl.glUniform1i(at("uGatherAirTex"), 3);
    gl.glUniform1i(at("uHalfDepth"), 5);
    gl.glUniform1f(at("uFlipY"), 1.0f);
    gl.glUniform1f(at("uNear"), 0.05f);
    gl.glUniform1f(at("uFar"), 220.0f);
    gl.glUniform2f(at("uGatherDim"), static_cast<float>(sGatherW), static_cast<float>(sGatherH));
    gl.glBindVertexArray(sVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    return true;
}

// OpenGL's resolve. True when sTaaTex[sTaaNow] is this frame's picture at the frame's own size.
bool RunTaa(const GLFuncs& gl, bool gathered)
{
    if (!sTaaFrame || sTaaGlRefused)
    {
        return false;
    }
    if (!sTaaTried)
    {
        sTaaTried = true;
        char head[96];
        snprintf(head, sizeof(head), "#define REG2_TAA_BOXES %d\n#define REG2_TAA_ROWS %d\n", kTaaBoxes, kTaaRows);
        std::string text = PortShaderText::kTaaFrag;
        const size_t body = text.find("void main");
        text = std::string(head) + text.substr(0, body) + PortShaderText::kTaa + text.substr(body);
        sTaaProgram = PortShader::Build(gl, sEs, kPresentVS, text.c_str(), "render3d/taa");
        const std::string join = "#define REG2_JOIN 1\n#define REG2_HALF_INPUT 1\nuniform highp sampler2D uHalfDepth;\n" +
                                 std::string(kPostFS);
        sJoinProgram = PortShader::Build(gl, sEs, kPresentVS, join.c_str(), "render3d/join");
    }
    if (sTaaProgram.mOk && (sTaaW != sFrameWidth || sTaaH != sFrameHeight || !sTaaTex[0]))
    {
        if (!sTaaTex[0])
        {
            gl.glGenTextures(2, sTaaTex);
            gl.glGenFramebuffers(2, sTaaFbo);
        }
        sTaaW = sFrameWidth;
        sTaaH = sFrameHeight;
        sTaaKept = false;
        for (int i = 0; i < 2; i++)
        {
            BindUnit(gl, 0, sTaaTex[i]);
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, sTaaW, sTaaH, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            gl.glBindFramebuffer(GL_FRAMEBUFFER, sTaaFbo[i]);
            gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sTaaTex[i], 0);
            const GLenum buffer = GL_COLOR_ATTACHMENT0;
            gl.glDrawBuffers(1, &buffer);
            sTaaGlRefused = sTaaGlRefused || gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE;
        }
    }
    if (!sTaaProgram.mOk || !sJoinProgram.mOk || sTaaGlRefused)
    {
        sTaaGlRefused = true;
        PortLog3D("[render3d] no temporal anti-aliasing: its program or its half-float pictures are refused\n");
        return false;
    }
    float rows[kTaaRows][4];
    TaaValues(rows, false);
    if (!sTaaKept)
    {
        rows[7][3] = 1.0f;
    }
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    const bool joined = gathered && JoinGather(gl);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sTaaFbo[1 - sTaaNow]);
    gl.glViewport(0, 0, sTaaW, sTaaH);
    gl.glUseProgram(sTaaProgram.mId);
    BindUnit(gl, 2, sTaaTex[sTaaNow]);
    BindUnit(gl, 1, sDepthTex);
    BindUnit(gl, 0, joined ? sJoinTex : sColourTex);
    gl.glUniform1i(PortShader::Uniform(gl, sTaaProgram, "uTaaColour"), 0);
    gl.glUniform1i(PortShader::Uniform(gl, sTaaProgram, "uTaaDepth"), 1);
    gl.glUniform1i(PortShader::Uniform(gl, sTaaProgram, "uTaaHistory"), 2);
    gl.glUniform1f(PortShader::Uniform(gl, sTaaProgram, "uFlipY"), 1.0f);
    gl.glUniform4fv(PortShader::Uniform(gl, sTaaProgram, "uTaa[0]"), kTaaRows, &rows[0][0]);
    gl.glBindVertexArray(sVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(0);
    BindUnit(gl, 0, sColourTex);
    sTaaNow = 1 - sTaaNow;
    sTaaKept = sTaaDrawn = true;
    return true;
}

// The post pass's values — the one source PostProcess (GL uniforms) and GetPostFrameValues (the Vulkan PostFrame
// block) both read. `pAdvancePrev` moves the motion blur's previous camera forward after the values were taken: the
// GL pass does it once per frame; the Vulkan shot (taken before the GL pass in the same frame) reads the previous
// frame's camera so both pictures average along the same vectors.
struct PostValues
{
    float mTexelX, mTexelY;
    float mNear, mFar;
    float mFocus, mDof, mRays;
    float mSunU[2];
    float mSunFront;
    float mSunColour[3];
    float mTime;
    float mEye[3], mRight[3], mUp[3], mFwd[3];
    float mTan[2];
    float mPrevEye[3], mPrevRight[3], mPrevUp[3], mPrevFwd[3];
    float mPrevTan[2];
    float mBlur;
    // Turn 586: the post pass's image effects — bloom strength (0 off) and FXAA (1 on).
    // Turn 682: the Vulkan post pass runs the global illumination in the bloom's place; mGi is its strength (the
    // same BLOOM option feeds it, REG2_3D_GI overrides it).
    float mBloom, mFxaa, mGi;
    // Turn 682: the night weight (row 14.z): the global illumination is scaled down after dark, where the frame is
    // already dim and a screen-space ambient fill would wash the night out.
    float mNight;
    // Turn 760: the highlight roll-off over the finished picture (post.frag.glsl, both renderers; row 14.w):
    // REG2_3D_TONEMAP=0 leaves the picture clamped per channel as it was.
    float mTone;
    // Turn 896: how much of the sun/moon disc the cloud deck leaves visible (1 clear air, 0 a thick cloud —
    // SunCloudVisible below), so the god rays go behind a cloud with the disc they come from (row 15.x).
    float mSunCloud;
    // Turn 921: the 3D views' heat shimmer (PortHeatHaze::Sources3D) — how many fires, and each one's cell and
    // level (rows 15.y and 16..23; the GL post program's uHeatCount / uHeat[]).
    int mHeatCount;
    float mHeat[kPostHeatMax][4];
    // GTA2_HAZE3D_DEBUG=1: show the heat as a colour ramp (row 15.z, the GL uHeatDebug).
    float mHeatDebug;
    // Turn 1145: the shock waves (rows 25..32, uWave[]).
    float mWave[kPostWaveMax * 2][4];
};

// Turn 896: the cloud deck's noise on the CPU — the exact copy of sky.frag.glsl's Hash / Noise / CloudBaseField /
// CloudCoverRange / CloudSample (the same floats in the same order, float32 throughout), because the post pass
// needs one number from it: how much of the sun's (or moon's) disc the deck leaves visible. Computing it here once
// a frame costs a few microseconds; running the 16-step cloud march again in the post shader would cost every pixel.
float CldFract(float x)
{
    return x - floorf(x);
}
float CldHash(float x, float y)
{
    float p3x = CldFract(x * 0.1031f);
    float p3y = CldFract(y * 0.1031f);
    float p3z = CldFract(x * 0.1031f);
    const float d = p3x * (p3y + 33.33f) + p3y * (p3z + 33.33f) + p3z * (p3x + 33.33f);
    p3x += d;
    p3y += d;
    p3z += d;
    return CldFract((p3x + p3y) * p3z);
}
float CldNoise(float px, float py)
{
    const float ix = floorf(px), iy = floorf(py);
    const float fx = px - ix, fy = py - iy;
    const float ux = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
    const float uy = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
    const float a = CldHash(ix, iy) * (1.0f - ux) + CldHash(ix + 1.0f, iy) * ux;
    const float b = CldHash(ix, iy + 1.0f) * (1.0f - ux) + CldHash(ix + 1.0f, iy + 1.0f) * ux;
    return a * (1.0f - uy) + b * uy;
}
float CldField(float px, float py, float time, int octaves)
{
    float qx = (px + 2.8f * time) * (1.0f / 150.0f);
    float qy = (py + 0.92f * time) * (1.0f / 150.0f);
    {
        const float wx = qx + sinf(time * 0.22f + qy * 1.7f) * 0.20f;
        const float wy = qy + cosf(time * 0.19f + qx * 1.6f) * 0.20f;
        qx = wx;
        qy = wy;
        const float wx2 = qx + sinf(time * 0.45f + qy * 3.1f + 2.0f) * 0.06f;
        const float wy2 = qy + cosf(time * 0.39f + qx * 2.9f + 1.0f) * 0.06f;
        qx = wx2;
        qy = wy2;
    }
    float v = 0.0f, a = 1.0f, norm = 0.0f;
    for (int i = 0; i < 5; i++)
    {
        if (i >= octaves)
        {
            break;
        }
        const float o = static_cast<float>(i + 1);
        v += a * CldNoise(qx + time * 0.045f * o, qy + time * 0.032f * o);
        norm += a;
        const float rx = (0.8f * qx - 0.6f * qy) * 2.03f + 17.3f;
        const float ry = (0.6f * qx + 0.8f * qy) * 2.03f + 9.1f;
        qx = rx;
        qy = ry;
        a *= 0.5f;
    }
    return norm > 0.0f ? v / norm : 0.5f;
}
float CldSmooth(float a, float b, float x)
{
    const float t = x <= a ? 0.0f : (x >= b ? 1.0f : (x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
// CloudBaseDensity: the deck's footprint (the sky's sun-occlusion probe reads this one).
float CldDensity(float px, float py, float time, float cover, int octaves)
{
    const float lo = 0.74f + (0.20f - 0.74f) * cover;
    const float hi = lo + (0.14f + (0.12f - 0.14f) * cover);
    return CldSmooth(lo, hi, CldField(px, py, time, octaves));
}
float CldSample(float px, float py, float time, float h, float cover, int octaves)
{
    const float lo = 0.74f + (0.20f - 0.74f) * cover;
    const float hi = lo + (0.14f + (0.12f - 0.14f) * cover);
    float f = CldField(px, py, time, octaves);
    if (octaves >= 4)
    {
        float ex = (px + time * 4.2f) * (1.0f / 30.0f);
        float ey = (py + time * 1.5f) * (1.0f / 30.0f);
        const float sx = ex + sinf(time * 0.35f + ey * 2.1f) * 0.45f;
        const float sy = ey + cosf(time * 0.31f + ex * 1.9f) * 0.45f;
        ex = sx + h * 1.25f;
        ey = sy - h * 1.05f;
        f += (CldNoise(ex, ey) - 0.5f) * 0.32f;
    }
    const float c = CldSmooth(lo, hi, f);
    const float top = 0.58f + 0.42f * CldSmooth(0.18f, 0.62f, f);
    return c * CldSmooth(0.0f, 0.15f, h) * (1.0f - CldSmooth(top - 0.42f, top, h));
}
// How much of the sun's disc the deck leaves visible, 0..1 — the sky shader's sunClear times the transmittance of
// its own cloud march along the view ray through the slab (sky.frag.glsl: a = 1 - exp(-d * 0.075 * dt)).
float SunCloudVisible(const Vec3& eye, const Vec3& dir, float cover, float time, int steps, int octaves)
{
    cover = cover < 0.0f ? 0.0f : (cover > 1.0f ? 1.0f : cover);
    if (cover <= 0.01f || dir.mZ <= 0.015f)
    {
        return 1.0f;
    }
    // The cloud at the sun's own spot on the deck takes up to 92 % of the disc, and a closed deck (overcast, rain,
    // storm, fog: cover above 0.5..0.8) takes 95 % of what is left — the sky's sunClear.
    const float sunSpotX = eye.mX + dir.mX * (120.0f / dir.mZ);
    const float sunSpotY = eye.mY + dir.mY * (120.0f / dir.mZ);
    const float sunCloud = CldDensity(sunSpotX, sunSpotY, time, cover, octaves > 1 ? octaves - 1 : 1);
    float trans = (1.0f - 0.92f * sunCloud) * (1.0f - 0.95f * CldSmooth(0.50f, 0.80f, cover));
    const float t0 = (120.0f - eye.mZ) / dir.mZ;
    const float t1 = (175.0f - eye.mZ) / dir.mZ;
    const float dt = (t1 - t0) / static_cast<float>(steps);
    for (int i = 0; i < steps && trans > 0.01f; i++)
    {
        const float t = t0 + dt * (static_cast<float>(i) + 0.5f);
        const float h = (eye.mZ + t * dir.mZ - 120.0f) / 55.0f;
        const float hc = h < 0.0f ? 0.0f : (h > 1.0f ? 1.0f : h);
        const float d = CldSample(eye.mX + dir.mX * t, eye.mY + dir.mY * t, time, hc, cover, octaves);
        if (d > 0.01f)
        {
            trans *= 1.0f - (1.0f - expf(-d * 0.075f * dt));
        }
    }
    return trans;
}

void FillPostValues(float focusDistance, PostValues* p, bool pAdvancePrev)
{
    static const float sDof = getenv("REG2_3D_DOF") ? static_cast<float>(atof(getenv("REG2_3D_DOF"))) : 0.75f;
    // Turn 896: read every frame (not a static), so the API's `env` command A/Bs the god rays in one process.
    const char* pRaysEnv = getenv("REG2_3D_GODRAYS");
    const float rays = (pRaysEnv && *pRaysEnv) ? static_cast<float>(atof(pRaysEnv)) : 0.55f;
    const Sun sun = EffectiveSun();
    const Camera& cam = sCamera;
    // A pixel centre (0.5, 0.5) of the sun is tested against the depth target to know whether a building hides it.
    const float sx = sun.mToSun.mX * cam.mRight.mX + sun.mToSun.mY * cam.mRight.mY + sun.mToSun.mZ * cam.mRight.mZ;
    const float sy = sun.mToSun.mX * cam.mUp.mX + sun.mToSun.mY * cam.mUp.mY + sun.mToSun.mZ * cam.mUp.mZ;
    const float sz = sun.mToSun.mX * cam.mFwd.mX + sun.mToSun.mY * cam.mFwd.mY + sun.mToSun.mZ * cam.mFwd.mZ;
    float sunU = 0.5f, sunV = 0.5f, sunFront = 0.0f;
    if (cam.mValid && sz > 0.01f)
    {
        sunFront = sz > 0.25f ? 1.0f : sz / 0.25f;
        const float ndcX = sx / (sz * cam.mTanHalfFov * cam.mAspect);
        const float ndcY = sy / (sz * cam.mTanHalfFov);
        sunU = ndcX * 0.5f + 0.5f;
        sunV = ndcY * 0.5f + 0.5f;
    }
    // A frame pixel, not a 3D target texel: the post pass covers the frame while the target may be smaller, so the
    // blur radii stay the same size on screen whatever RenderScale is.
    p->mTexelX = 1.0f / static_cast<float>(sFrameWidth);
    p->mTexelY = 1.0f / static_cast<float>(sFrameHeight);
    p->mNear = 0.05f;
    p->mFar = 220.0f;
    p->mFocus = focusDistance > 0.2f ? focusDistance : 0.2f;
    // Turn 1015: MODERN LIGHTING off takes the picture's own effects of the light with it.
    const bool modern = PortLighting::Modern();
    p->mDof = modern ? sDof : 0.0f;
    p->mRays = modern ? rays : 0.0f;
    p->mSunU[0] = sunU;
    p->mSunU[1] = sunV;
    p->mSunFront = sunFront;
    p->mSunColour[0] = sun.mColour.mX;
    p->mSunColour[1] = sun.mColour.mY;
    p->mSunColour[2] = sun.mColour.mZ;
    p->mTime = sSkyTimeValue;
    // Motion blur: this frame's camera and the previous one. The frame the view first opens has no last camera, so
    // the previous one starts equal to it (nothing moves yet, and no blur streaks on the first picture).
    static const bool sNoBlur = getenv("REG2_3D_NOMOTIONBLUR") != nullptr;
    // REG2_3D_MOTIONBLUR sets the strength and keeps the blur on whatever the menu option says.
    static const bool sBlurEnv = getenv("REG2_3D_MOTIONBLUR") != nullptr;
    static const float sBlur = sBlurEnv ? static_cast<float>(atof(getenv("REG2_3D_MOTIONBLUR"))) : 0.65f;
    static Camera sPrevCamera;
    static bool sPrevValid;
    const float tanY = cam.mTanHalfFov, tanX = tanY * cam.mAspect;
    p->mEye[0] = cam.mEye.mX;
    p->mEye[1] = cam.mEye.mY;
    p->mEye[2] = cam.mEye.mZ;
    p->mRight[0] = cam.mRight.mX;
    p->mRight[1] = cam.mRight.mY;
    p->mRight[2] = cam.mRight.mZ;
    p->mUp[0] = cam.mUp.mX;
    p->mUp[1] = cam.mUp.mY;
    p->mUp[2] = cam.mUp.mZ;
    p->mFwd[0] = cam.mFwd.mX;
    p->mFwd[1] = cam.mFwd.mY;
    p->mFwd[2] = cam.mFwd.mZ;
    p->mTan[0] = tanX;
    p->mTan[1] = tanY;
    // The MOTION BLUR option (settings.cpp): read live; REG2_3D_NOMOTIONBLUR off, REG2_3D_MOTIONBLUR on regardless.
    const bool blur = sPrevValid && !sNoBlur && (sBlurEnv || PortSettings::MotionBlur());
    const Camera& prev = blur ? sPrevCamera : cam;
    const float pTanY = blur ? prev.mTanHalfFov : tanY;
    const float pTanX = blur ? pTanY * prev.mAspect : tanX;
    p->mPrevEye[0] = prev.mEye.mX;
    p->mPrevEye[1] = prev.mEye.mY;
    p->mPrevEye[2] = prev.mEye.mZ;
    p->mPrevRight[0] = prev.mRight.mX;
    p->mPrevRight[1] = prev.mRight.mY;
    p->mPrevRight[2] = prev.mRight.mZ;
    p->mPrevUp[0] = prev.mUp.mX;
    p->mPrevUp[1] = prev.mUp.mY;
    p->mPrevUp[2] = prev.mUp.mZ;
    p->mPrevFwd[0] = prev.mFwd.mX;
    p->mPrevFwd[1] = prev.mFwd.mY;
    p->mPrevFwd[2] = prev.mFwd.mZ;
    p->mPrevTan[0] = pTanX;
    p->mPrevTan[1] = pTanY;
    p->mBlur = blur ? sBlur : 0.0f;
    // Turn 586: bloom and FXAA follow the game's own graphics options — BLOOM as its level (0..5, ENHANCED = 2) and
    // ANTI-ALIASING as "the 2D renderer would multisample". The environment overrides REG2_3D_BLOOM=<strength> and
    // REG2_3D_FXAA=<0|1> are read every frame so the API's `env` command can A/B them in one process.
    float bloom = 0.0f;
    const char* pBloomEnv = getenv("REG2_3D_BLOOM");
    if (pBloomEnv && *pBloomEnv)
    {
        bloom = static_cast<float>(atof(pBloomEnv));
    }
    else
    {
        bloom = 0.22f * static_cast<float>(PortSettings::Bloom());
    }
    p->mBloom = bloom;
    // Turn 682: the Vulkan post pass's global illumination — the BLOOM option's level (0..5, ENHANCED = 2) as its
    // strength, REG2_3D_GI=<f> overrides it for an A/B (0 turns it off). Read every frame, so the API's `env`
    // command flips it in one process.
    const char* pGiEnv = getenv("REG2_3D_GI");
    p->mGi = (pGiEnv && *pGiEnv) ? static_cast<float>(atof(pGiEnv))
                                 : (modern ? 0.22f * static_cast<float>(PortSettings::Bloom()) : 0.0f);
    p->mNight = sNight;
    // Turn 760: the highlight roll-off, read every frame so the test API's `env` flips it in an A/B.
    const char* pToneEnv = getenv("REG2_3D_TONEMAP");
    p->mTone = (pToneEnv && *pToneEnv) ? (atof(pToneEnv) > 0.0 ? 1.0f : 0.0f) : (modern ? 1.0f : 0.0f);
    const char* pFxaaEnv = getenv("REG2_3D_FXAA");
    p->mFxaa = (pFxaaEnv && *pFxaaEnv) ? (atoi(pFxaaEnv) ? 1.0f : 0.0f)
                                        : (PortSettings::AntiAliasing() ? 1.0f : 0.0f);
    // Turn 896: the god rays are the sun's own light, and a cloud takes them away with the disc it hides — the sky
    // hides the disc with these very numbers (SunCloudVisible runs the sky's cloud field here, once a frame).
    p->mSunCloud = cam.mValid ? SunCloudVisible(cam.mEye, sun.mToSun, sCurrent.mCloudCover, sSkyTimeValue, SkySteps(),
                                                SkyOctaves())
                              : 1.0f;
    // Turn 921: the 3D views' heat shimmer — the fires of the heat haze module (the same list the 2D view's mask
    // draws), as world positions the post shader projects into the picture.
    p->mHeatCount = PortHeatHaze::Sources3D(&p->mHeat[0][0], kPostHeatMax);
    memset(p->mWave, 0, sizeof(p->mWave));
    PortBlastExtras::ShockWaves(p->mWave, kPostWaveMax);
    const char* pHeatDbg = getenv("GTA2_HAZE3D_DEBUG");
    p->mHeatDebug = (pHeatDbg && *pHeatDbg && atoi(pHeatDbg) != 0) ? 1.0f : 0.0f;
    // Turn 901: REG2_3D_SUNCLOUDDBG=1 — the god rays' cloud gate, twice a second.
    if (getenv("REG2_3D_SUNCLOUDDBG"))
    {
        static int sDbg;
        if ((sDbg++ % 30) == 0)
        {
            fprintf(stderr, "[sunclouddbg] sun uv %.3f %.3f front %.2f | cover %.2f sunCloud %.3f | rays %.2f\n",
                    p->mSunU[0], p->mSunU[1], p->mSunFront, sCurrent.mCloudCover, p->mSunCloud, p->mRays);
        }
    }
    if (pAdvancePrev && cam.mValid)
    {
        sPrevCamera = cam;
        sPrevValid = true;
    }
}
} // namespace

float sPostFocus = 12.0f;

void SetPostFocus(float focusDistance)
{
    sPostFocus = focusDistance;
}

void GetPostFrameValues(float pRows[kPostFrameRows][4])
{
    memset(pRows, 0, sizeof(float) * kPostFrameRows * 4);
    PostValues pv;
    FillPostValues(sPostFocus, &pv, false);
    if (sTopDownFrame)
    {
        pv.mDof = pv.mRays = pv.mBlur = 0.0f;
    }
    if (sEyeFrame)
    {
        pv.mDof = pv.mBlur = 0.0f;
    }
    float gather[kGatherRows][4];
    if (GatherValues(gather))
    {
        pv.mGi = 0.0f; // the gather's own
        pRows[24][0] = 1.0f + EnvStrength("REG2_3D_GATHERVIEW", 0.0f);
        pRows[24][1] = static_cast<float>((sWidth + 1) / 2);
        pRows[24][2] = static_cast<float>((sHeight + 1) / 2);
    }
    // The rows of the PostFrame block in port/3D/vulkan3d/post_frame.glsl, in order.
    pRows[0][0] = pv.mTexelX;
    pRows[0][1] = pv.mTexelY;
    pRows[0][2] = pv.mNear;
    pRows[0][3] = pv.mFar;
    pRows[1][0] = pv.mFocus;
    pRows[1][1] = pv.mDof;
    pRows[1][2] = pv.mRays;
    pRows[2][0] = pv.mSunU[0];
    // The Vulkan images start at the top row: the sun's height and the up vectors (rows 6 and 11) are turned over.
    pRows[2][1] = 1.0f - pv.mSunU[1];
    pRows[2][2] = pv.mSunFront;
    pRows[2][3] = pv.mTime;
    pRows[3][0] = pv.mSunColour[0];
    pRows[3][1] = pv.mSunColour[1];
    pRows[3][2] = pv.mSunColour[2];
    pRows[3][3] = pv.mBlur;
    memcpy(pRows[4], pv.mEye, sizeof(float) * 3);
    memcpy(pRows[5], pv.mRight, sizeof(float) * 3);
    memcpy(pRows[6], pv.mUp, sizeof(float) * 3);
    memcpy(pRows[7], pv.mFwd, sizeof(float) * 3);
    pRows[8][0] = pv.mTan[0];
    pRows[8][1] = pv.mTan[1];
    memcpy(pRows[9], pv.mPrevEye, sizeof(float) * 3);
    memcpy(pRows[10], pv.mPrevRight, sizeof(float) * 3);
    memcpy(pRows[11], pv.mPrevUp, sizeof(float) * 3);
    memcpy(pRows[12], pv.mPrevFwd, sizeof(float) * 3);
    for (int c = 0; c < 3; c++)
    {
        pRows[6][c] = -pRows[6][c];
        pRows[11][c] = -pRows[11][c];
    }
    pRows[13][0] = pv.mPrevTan[0];
    pRows[13][1] = pv.mPrevTan[1];
    // Turn 682: the Vulkan post pass's row 14.x is the global illumination strength (the GL pass keeps uBloom).
    pRows[14][0] = pv.mGi;
    pRows[14][1] = pv.mFxaa;
    pRows[14][2] = pv.mNight;
    pRows[14][3] = pv.mTone;
    // Turn 896: row 15.x is how much of the sun the cloud deck leaves visible (the god rays' gate, uSunCloud).
    pRows[15][0] = pv.mSunCloud;
    // Turn 921: row 15.y is the heat source count and rows 16..23 the sources themselves (uHeatCount / uHeat[]).
    pRows[15][1] = static_cast<float>(pv.mHeatCount);
    pRows[15][2] = pv.mHeatDebug;
    for (int i = 0; i < kPostHeatMax; i++)
    {
        for (int c = 0; c < 4; c++)
        {
            pRows[16 + i][c] = pv.mHeat[i][c];
        }
    }
    memcpy(pRows[25], pv.mWave, sizeof(pv.mWave));
}

// Turn 962: the view change's veil and defocus (PortFrame3D::ViewTransitionVeil / ViewTransitionBlurRadius) that the
// picture shaders blur the 3D picture with. They run while the picture is drawn into the game's own frame, before
// the game draws the HUD over it, so only the picture is blurred — the veil used to run in the renderer's final
// present pass, which had the HUD in the same picture.
void SetViewVeil(GLint veil, GLint blur, GLint aspect)
{
    const GLFuncs& gl = Funcs();
    gl.glUniform1f(veil, PortFrame3D::ViewTransitionVeil());
    gl.glUniform1f(blur, PortFrame3D::ViewTransitionBlurRadius());
    gl.glUniform1f(aspect, sFrameHeight > 0 ? static_cast<float>(sFrameWidth) / static_cast<float>(sFrameHeight) : 1.0f);
}

bool TaaOn()
{
    if (sTopDownFrame || sStereoTarget || sEyeTarget || sEyeImage || PortShader::LowProfile())
    {
        return false;
    }
#if defined(REG2_VK3D)
    if (VulkanFramePath() ? PortVk3D::TaaRefused() : sTaaGlRefused)
    {
        return false;
    }
#endif
    return EnvStrength("REG2_3D_TAA", PostEnabled() && PortSettings::AntiAliasing() ? 1.0f : 0.0f) > 0.0f;
}

bool HdrOn()
{
    const float fallback = 1.0f;
    return !sHdrRefused && EnvStrength("REG2_3D_HDR", fallback) > 0.0f && PortLighting::Modern() && PostEnabled() &&
           !PortShader::LowProfile();
}

// The strengths are read every frame, so the test API's `env` compares them in one process.
bool GatherValues(float pRows[kGatherRows][4])
{
    memset(pRows, 0, sizeof(float) * kGatherRows * 4);
    const float fallback = 1.0f;
    if (EnvStrength("REG2_3D_GATHER", fallback) <= 0.0f || !PortLighting::Modern() || !PostEnabled() ||
        PortShader::LowProfile())
    {
        return false;
    }
    pRows[0][0] = EnvStrength("REG2_3D_SSAO", 0.75f);
    pRows[0][1] = EnvStrength("REG2_3D_GI", 0.85f);
    pRows[0][2] = EnvStrength("REG2_3D_SHAFTS", 2.2f);
    pRows[0][3] = EnvStrength("REG2_3D_BLOOM", 0.22f * static_cast<float>(PortSettings::Bloom())) * 1.1f;
    pRows[1][0] = EnvStrength("REG2_3D_LAMPAIR", 7.0f);
    pRows[1][1] = EnvStrength("REG2_3D_TDFOG", 1.0f);
    pRows[1][2] = sTopDownFrame ? 1.0f : 0.0f;
    // Vulkan's ray queries, where the device has them; a slow GPU goes without (device_tier.cpp).
    pRows[1][3] = EnvStrength("REG2_3D_RAYS", EnvStrength("REG2_3D_GATHERLITE", 0.0f) > 0.5f ? 0.0f : 1.0f);
    pRows[2][0] = 1.0f / static_cast<float>(sWidth);
    pRows[2][1] = 1.0f / static_cast<float>(sHeight);
    pRows[2][2] = 1.0f / static_cast<float>((sWidth + 1) / 2);
    pRows[2][3] = 1.0f / static_cast<float>((sHeight + 1) / 2);
    return true;
}

namespace
{
bool EnsureGather(const GLFuncs& gl)
{
    if (!sGatherTried)
    {
        sGatherTried = true;
        const char* const kHalfInput = "#define REG2_HALF_INPUT 1\nuniform highp sampler2D uHalfDepth;\nuniform sampler2D uHalfImage;\n";
        std::string text = "uniform vec3 uRight;\nuniform vec3 uUp;\nuniform vec3 uFwd;\nuniform float uTanHalf;\n"
                           "uniform float uAspect;\nuniform vec2 uNearFar;\n";
        text += LightingGlsl();
        // The body's names have to stand in front of it: the pictures come first, then the shared text, then main().
        std::string frag = PortShaderText::kGatherFrag;
        const size_t body = frag.find("void main");
        const std::string gather = PortScene::WithCore(text, true) + frag.substr(0, body) + kHalfInput + PortShaderText::kGather +
                                   frag.substr(body);
        const std::string blur = std::string(kHalfInput) + std::string("uniform sampler2D uDepth;\nuniform sampler2D uGatherSurface;\n"
                                             "uniform sampler2D uGatherAirTex;\n") +
                                 PortShaderText::kBlur + PortShaderText::kBlurFrag;
        sGatherProgram = PortShader::Build(gl, sEs, kPresentVS, gather.c_str(), "render3d/gather");
        sBlurProgram = PortShader::Build(gl, sEs, kPresentVS, blur.c_str(), "render3d/blur");
        sReduceProgram = PortShader::Build(gl, sEs, kPresentVS, PortShaderText::kReduceFrag, "render3d/reduce");
        if (sGatherProgram.mOk && sBlurProgram.mOk && sReduceProgram.mOk)
        {
            LookUpLight(gl, sGatherProgram, &sGatherLight);
            sGatherImage = PortShader::Uniform(gl, sGatherProgram, "uImage");
            sGatherDepth = PortShader::Uniform(gl, sGatherProgram, "uDepth");
            sGatherMix = PortShader::Uniform(gl, sGatherProgram, "uGatherMix");
            sGatherAir = PortShader::Uniform(gl, sGatherProgram, "uGatherAir");
            sGatherSize = PortShader::Uniform(gl, sGatherProgram, "uGatherSize");
            sGatherSun = PortShader::Uniform(gl, sGatherProgram, "uGatherSun");
            sBlurDepth = PortShader::Uniform(gl, sBlurProgram, "uDepth");
            sBlurSurface = PortShader::Uniform(gl, sBlurProgram, "uGatherSurface");
            sBlurAir = PortShader::Uniform(gl, sBlurProgram, "uGatherAirTex");
            sBlurSize = PortShader::Uniform(gl, sBlurProgram, "uBlurSize");
            sBlurNearFar = PortShader::Uniform(gl, sBlurProgram, "uBlurNearFar");
        }
        else
        {
            PortLog3D("[render3d] no light gather: its shaders did not build\n");
        }
    }
    if (!sGatherProgram.mOk || !sBlurProgram.mOk || !sReduceProgram.mOk)
    {
        return false;
    }
    const int w = (sWidth + 1) / 2, h = (sHeight + 1) / 2;
    if (sGatherW == w && sGatherH == h)
    {
        return sGatherReady;
    }
    sGatherW = w;
    sGatherH = h;
    if (!sGatherFbo[0])
    {
        gl.glGenTextures(6, sGatherTex);
        gl.glGenFramebuffers(3, sGatherFbo);
    }
    sGatherReady = true;
    for (int i = 0; i < 6; i++)
    {
        gl.glBindTexture(GL_TEXTURE_2D, sGatherTex[i]);
        if (i == 4)
        {
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, w, h, 0, GL_RGB, GL_HALF_FLOAT, nullptr);
        }
        else if (i == 5)
        {
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, w, h, 0, GL_RED, GL_FLOAT, nullptr);
        }
        else
        {
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        }
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    for (int i = 0; i < 3; i++)
    {
        gl.glBindFramebuffer(GL_FRAMEBUFFER, sGatherFbo[i]);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sGatherTex[2 * i], 0);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + 1, GL_TEXTURE_2D, sGatherTex[2 * i + 1], 0);
        const GLenum buffers[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1};
        gl.glDrawBuffers(2, buffers);
        sGatherReady = sGatherReady && gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    if (!sGatherReady)
    {
        PortLog3D("[render3d] no light gather: the driver cannot draw into half-float pictures\n");
    }
    return sGatherReady;
}

// The gather and its blur over the finished 3D target. Leaves its two pictures in sGatherTex[2] and [3].
bool RunGather(const GLFuncs& gl, const PostValues& post)
{
    float rows[kGatherRows][4];
    if (!GatherValues(rows) || !EnsureGather(gl))
    {
        return false;
    }
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glViewport(0, 0, sGatherW, sGatherH);
    ClipToEye(gl, sGatherW, sGatherH);
    gl.glBindVertexArray(sVao);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sGatherFbo[2]);
    gl.glUseProgram(sReduceProgram.mId);
    BindUnit(gl, 2, sDepthTex);
    BindUnit(gl, 0, sColourTex);
    gl.glUniform1i(PortShader::Uniform(gl, sReduceProgram, "uImage"), 0);
    gl.glUniform1i(PortShader::Uniform(gl, sReduceProgram, "uDepth"), 2);
    gl.glUniform1f(PortShader::Uniform(gl, sReduceProgram, "uFlipY"), 1.0f);
    gl.glUniform4f(PortShader::Uniform(gl, sReduceProgram, "uReduce"), rows[2][0], rows[2][1], 0.05f, 220.0f);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    BindUnit(gl, 3, sGatherTex[4]);
    BindUnit(gl, 5, sGatherTex[5]);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sGatherFbo[0]);
    gl.glUseProgram(sGatherProgram.mId);
    UploadLight(gl, sGatherLight);
    // UploadLight points the maps at the units the world pass keeps them on: 1 the sun's box, 7 the near one.
    BindUnit(gl, 1, ShadowTexture());
    BindUnit(gl, 7, ShadowNearTexture());
    BindUnit(gl, 2, sDepthTex);
    BindUnit(gl, 0, sColourTex);
    gl.glUniform1i(sGatherImage, 0);
    gl.glUniform1i(sGatherDepth, 2);
    gl.glUniform1i(PortShader::Uniform(gl, sGatherProgram, "uHalfImage"), 3);
    gl.glUniform1i(PortShader::Uniform(gl, sGatherProgram, "uHalfDepth"), 5);
    gl.glUniform1f(PortShader::Uniform(gl, sGatherProgram, "uFlipY"), 1.0f);
    gl.glUniform4f(sGatherMix, rows[0][0], rows[0][1], rows[0][2], rows[0][3]);
    gl.glUniform4f(sGatherAir, rows[1][0], rows[1][1], rows[1][2], rows[1][3]);
    gl.glUniform4f(sGatherSize, rows[2][0], rows[2][1], rows[2][2], rows[2][3]);
    gl.glUniform4f(sGatherSun, post.mSunU[0], post.mSunU[1], post.mRays * post.mSunFront * post.mSunCloud * 1.35f, 0.0f);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sGatherFbo[1]);
    gl.glUseProgram(sBlurProgram.mId);
    BindUnit(gl, 1, sGatherTex[1]);
    BindUnit(gl, 0, sGatherTex[0]);
    gl.glUniform1i(sBlurSurface, 0);
    gl.glUniform1i(sBlurAir, 1);
    gl.glUniform1i(sBlurDepth, 2);
    gl.glUniform1i(PortShader::Uniform(gl, sBlurProgram, "uHalfDepth"), 5);
    gl.glUniform1f(PortShader::Uniform(gl, sBlurProgram, "uFlipY"), 1.0f);
    gl.glUniform4f(sBlurSize, rows[2][0], rows[2][1], rows[2][2], rows[2][3]);
    gl.glUniform2f(sBlurNearFar, 0.05f, 220.0f);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    return true;
}
} // namespace

void PostProcess(GLRenderer* pRenderer, float focusDistance)
{
    sPostActive = false;
    if (!sReady || !pRenderer || !PostEnabled())
    {
        return;
    }
    // From above the camera follows the player every frame, so the motion blur, the depth of field and the radial god
    // rays stay out of the picture (turn 568: they smeared the sprite cards). Turn 1004: everything else of the pass
    // runs there as well — the gathered light, the bloom, the edges and the roll-off are the same in both views.
    const bool topDown = TopDownFrame();
    if (topDown)
    {
        AdvancePostCamera();
    }
    if (getenv("REG2_3D_POSTDBG"))
    {
        static int sM;
        if ((sM++ % 60) == 0)
        {
            fprintf(stderr, "[postdbg] post ran (%d)\n", sM);
        }
    }
    const GLFuncs& gl = Funcs();
    // The post pass draws straight into the game's own target, sampling the 3D target it is not attached to: a
    // second intermediate texture and a composite step after it only added a copy (and a place for a feedback loop).
    pRenderer->FlushPending();
    PostValues pv;
    FillPostValues(focusDistance, &pv, true);
    if (topDown)
    {
        pv.mDof = pv.mRays = pv.mBlur = 0.0f;
    }
    if (sEyeFrame)
    {
        pv.mDof = pv.mBlur = 0.0f;
    }
    const bool gathered = RunGather(gl, pv);
    const bool viewing = EnvStrength("REG2_3D_GATHERVIEW", 0.0f) > 0.0f;
    const bool resolved = RunTaa(gl, gathered && !viewing);
    if (resolved)
    {
        pv.mFxaa = 0.0f;
    }
    const bool postGathers = gathered && (viewing || !resolved);
    BindPictureTarget(pRenderer);
    if (gathered)
    {
        pv.mBloom = pv.mRays = 0.0f; // the gather's own
    }
    gl.glViewport(static_cast<int>(sPresentX * static_cast<float>(sFrameWidth)), 0,
                  static_cast<int>(sPresentW * static_cast<float>(sFrameWidth)), sFrameHeight);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_CULL_FACE);
    ClipToEye(gl, sFrameWidth, sFrameHeight, true);
    gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glUseProgram(sPostProgram.mId);
    gl.glBindSampler(0, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, sTaaDrawn ? sTaaTex[sTaaNow] : sColourTex);
    gl.glActiveTexture(GL_TEXTURE0 + 1);
    gl.glBindTexture(GL_TEXTURE_2D, sDepthTex);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindSampler(1, 0);
    if (gathered)
    {
        BindUnit(gl, 2, sGatherTex[2]);
        BindUnit(gl, 3, sGatherTex[3]);
        BindUnit(gl, 5, sGatherTex[5]);
        gl.glActiveTexture(GL_TEXTURE0);
    }
    gl.glUniform1i(qGatherSurface, 2);
    gl.glUniform1i(qGatherAir, 3);
    gl.glUniform1i(qHalfDepth, 5);
    gl.glUniform2f(qGatherDim, static_cast<float>(sGatherW), static_cast<float>(sGatherH));
    gl.glUniform1f(PortShader::Uniform(gl, sPostProgram, "uResolved"), resolved ? 1.0f : 0.0f);
    gl.glUniform1f(qHdrPost, sColourHdr ? 1.0f : 0.0f);
    gl.glUniform1f(qGatherOn, postGathers ? 1.0f + EnvStrength("REG2_3D_GATHERVIEW", 0.0f) : 0.0f);
    gl.glUniform1i(qImage, 0);
    gl.glUniform1i(qDepth, 1);
    gl.glUniform1f(qFlip, -1.0f);
    gl.glUniform2f(qTexel, pv.mTexelX, pv.mTexelY);
    gl.glUniform1f(qNear, pv.mNear);
    gl.glUniform1f(qFar, pv.mFar);
    gl.glUniform1f(qFocus, pv.mFocus);
    gl.glUniform1f(qDof, pv.mDof);
    gl.glUniform1f(qRays, pv.mRays);
    gl.glUniform2f(qSunUv, pv.mSunU[0], pv.mSunU[1]);
    gl.glUniform1f(qSunFront, pv.mSunFront);
    gl.glUniform3f(qSunColour, pv.mSunColour[0], pv.mSunColour[1], pv.mSunColour[2]);
    gl.glUniform1f(qTime, pv.mTime);
    gl.glUniform3f(qEye, pv.mEye[0], pv.mEye[1], pv.mEye[2]);
    gl.glUniform3f(qRight, pv.mRight[0], pv.mRight[1], pv.mRight[2]);
    gl.glUniform3f(qUp, pv.mUp[0], pv.mUp[1], pv.mUp[2]);
    gl.glUniform3f(qFwd, pv.mFwd[0], pv.mFwd[1], pv.mFwd[2]);
    gl.glUniform2f(qTan, pv.mTan[0], pv.mTan[1]);
    gl.glUniform3f(qPrevEye, pv.mPrevEye[0], pv.mPrevEye[1], pv.mPrevEye[2]);
    gl.glUniform3f(qPrevRight, pv.mPrevRight[0], pv.mPrevRight[1], pv.mPrevRight[2]);
    gl.glUniform3f(qPrevUp, pv.mPrevUp[0], pv.mPrevUp[1], pv.mPrevUp[2]);
    gl.glUniform3f(qPrevFwd, pv.mPrevFwd[0], pv.mPrevFwd[1], pv.mPrevFwd[2]);
    gl.glUniform2f(qPrevTan, pv.mPrevTan[0], pv.mPrevTan[1]);
    gl.glUniform1f(qBlur, pv.mBlur);
    gl.glUniform1f(qBloom, pv.mBloom);
    gl.glUniform1f(qFxaa, pv.mFxaa);
    gl.glUniform1f(qTone, pv.mTone);
    gl.glUniform1f(qSunCloud, pv.mSunCloud);
    gl.glUniform1i(qHeatCount, pv.mHeatCount);
    gl.glUniform1f(qHeatDebug, pv.mHeatDebug);
    // uHeat[] is one uniform array: its locations run on from uHeat[0].
    for (int i = 0; i < kPostHeatMax; i++)
    {
        gl.glUniform4f(qHeat + i, pv.mHeat[i][0], pv.mHeat[i][1], pv.mHeat[i][2], pv.mHeat[i][3]);
    }
    for (int i = 0; qWave >= 0 && i < kPostWaveMax * 2; i++) // not in the low profile's program
    {
        gl.glUniform4f(qWave + i, pv.mWave[i][0], pv.mWave[i][1], pv.mWave[i][2], pv.mWave[i][3]);
    }
    SetViewVeil(qVeil, qVeilBlur, qVeilAspect);
    gl.glBindVertexArray(sVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    // glpost <png>: the GL post-processed picture (the reference the Vulkan post shot `vkpost` is compared
    // against). The scene target may be multisampled and is not readable, so the same post draw is repeated into a
    // single-sample target of our own — the program, uniforms and vertex array are still set.
    char glPostPath[1024];
    PortTestApi::TakeGlPost(glPostPath, sizeof(glPostPath));
    if (glPostPath[0])
    {
        if (!sPostDumpFbo)
        {
            gl.glGenFramebuffers(1, &sPostDumpFbo);
            gl.glGenTextures(1, &sPostDumpTex);
        }
        // Unit 2: units 0 and 1 are the pass's own inputs and must stay bound to the 3D target.
        gl.glActiveTexture(GL_TEXTURE0 + 2);
        gl.glBindTexture(GL_TEXTURE_2D, sPostDumpTex);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, sFrameWidth, sFrameHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                        nullptr);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindFramebuffer(GL_FRAMEBUFFER, sPostDumpFbo);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sPostDumpTex, 0);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        std::vector<unsigned char> pixels(static_cast<size_t>(sFrameWidth) * static_cast<size_t>(sFrameHeight) * 4);
        gl.glReadBuffer(GL_COLOR_ATTACHMENT0);
        gl.glReadPixels(0, 0, sFrameWidth, sFrameHeight, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
        const bool ok = WritePng(glPostPath, pixels, sFrameWidth, sFrameHeight, false);
        fprintf(stderr, "[render3d] glpost %dx%d -> %s (%s)\n", sFrameWidth, sFrameHeight, glPostPath,
                ok ? "ok" : "failed");
        PortTestApi::GlPostDone(ok, glPostPath);
        pRenderer->BindSceneTarget();
    }
    gl.glBindVertexArray(0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glDepthMask(GL_TRUE);
    sPostActive = true;
}

// Turn 306: in Vulkan-only mode PostProcess does not run, but the motion blur's previous camera still has to move
// forward once a frame — the Vulkan post pass averages along the same vector the GL post pass would, so a skipped
// advance left the blur smeared back to wherever the camera had been before.
void AdvancePostCamera()
{
    if (!PostEnabled())
    {
        return;
    }
    PostValues pv;
    FillPostValues(sPostFocus, &pv, true);
}

void Compose(GLRenderer* pRenderer)
{
    if (!sReady || !pRenderer)
    {
        return;
    }
    const GLFuncs& gl = Funcs();
    if (sPostActive)
    {
        // The post pass already put the frame into the game's target; only its state is left to restore.
        sPostActive = false;
        TaaEnd();
        pRenderer->SetClipRect(0.0f, 0.0f, static_cast<f32>(pRenderer->LogicalWidth()),
                               static_cast<f32>(pRenderer->LogicalHeight()));
        pRenderer->InvalidateState();
        return;
    }
    // Turn 1089: nothing reads the 3D target's depth any more (the post pass, which does, returned above), so a phone's
    // tile GPU need not write it out to memory. The next frame clears it (Begin).
    if (sEs)
    {
        typedef void(APIENTRY * InvalidateProc)(GLenum, GLsizei, const GLenum*);
        static const InvalidateProc sInvalidate =
            reinterpret_cast<InvalidateProc>(SDL_GL_GetProcAddress("glInvalidateFramebuffer"));
        if (sInvalidate)
        {
            const GLenum depth = GL_DEPTH_ATTACHMENT;
            gl.glBindFramebuffer(GL_FRAMEBUFFER, sFbo);
            sInvalidate(GL_FRAMEBUFFER, 1, &depth);
        }
    }
    // The game's own triangles are still queued: they must reach the frame before the overlay does.
    pRenderer->FlushPending();
    RunTaa(gl, false);
    TaaEnd();
    BindPictureTarget(pRenderer);
    // The frame's own viewport: the 3D target is sampled across all of it (linear, so a smaller target is stretched).
    gl.glViewport(static_cast<int>(sPresentX * static_cast<float>(sFrameWidth)), 0,
                  static_cast<int>(sPresentW * static_cast<float>(sFrameWidth)), sFrameHeight);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_CULL_FACE);
    ClipToEye(gl, sFrameWidth, sFrameHeight, true);
    gl.glDisable(GL_BLEND);
    gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glUseProgram(sPresentProgram.mId);
    gl.glUniform1i(pImage, 0);
    gl.glUniform1f(pFlip, -1.0f);
    {
        // Turn 773: a target smaller than the frame is stretched 2-5x and reads soft (the phone's "everything is
        // blurry"). An unsharp mask in this one blit puts the edge back for four extra taps; the strength follows
        // how far the target is below the frame, REG2_3D_SHARPEN=<0..1> sets it (0 off; on by default where a device's
        // tier is set).
        const float scale = RenderScale();
        float sharpen = 0.0f;
        if (scale < 0.999f && !sTaaDrawn)
        {
            sharpen = (1.0f - scale) * 1.5f;
            const char* pSwitch = getenv("REG2_3D_SHARPEN");
            if (pSwitch && *pSwitch)
            {
                sharpen = static_cast<float>(atof(pSwitch));
            }
            else if (PortDeviceTier::Current() < 0)
            {
                sharpen = 0.0f;
            }
        }
        sharpen = sharpen < 0.0f ? 0.0f : (sharpen > 1.0f ? 1.0f : sharpen);
        gl.glUniform2f(pTexel, sWidth > 0 ? 1.0f / static_cast<float>(sWidth) : 0.0f,
                       sHeight > 0 ? 1.0f / static_cast<float>(sHeight) : 0.0f);
        gl.glUniform1f(pSharpen, sharpen);
    }
    SetViewVeil(pVeil, pVeilBlur, pVeilAspect);
    gl.glBindSampler(0, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, sTaaDrawn ? sTaaTex[sTaaNow] : sColourTex);
    gl.glBindVertexArray(sVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(0);
    gl.glDepthMask(GL_TRUE);
    // The composite turned the scissor off outside the renderer's own state: tell it so, or the HUD's next draw that
    // relied on the previous rectangle would come out unclipped.
    pRenderer->SetClipRect(0.0f, 0.0f, static_cast<f32>(pRenderer->LogicalWidth()),
                           static_cast<f32>(pRenderer->LogicalHeight()));
    pRenderer->InvalidateState();
}

// The PNG writer, for the Vulkan backend's own dumps (docs-3d/VULKAN-3D.md).
bool SavePng(const char* pPath, const std::vector<unsigned char>& pixels, int width, int height, bool flip)
{
    return WritePng(pPath, pixels, width, height, flip);
}

bool SaveLogicalFrame(const char* pPath)
{
    GLRenderer* pRenderer = Renderer();
    if (!pRenderer || !pPath || !pPath[0])
    {
        return false;
    }
    std::vector<unsigned char> pixels;
    pRenderer->ReadLogical(pixels);
    return WritePng(pPath, pixels, pRenderer->TargetWidth(), pRenderer->TargetHeight(), false);
}

void DumpFullFrame(GLRenderer* pRenderer, unsigned int fbo, int width, int height)
{
    // PLAN-VR stage 2: the end of the game's frame is the end of the headset's.
    PortVR::EndScene(pRenderer, fbo, width, height);
    static int sFrames;
    static int sShot;
    // REG2_3D_API's "shot <path>": the frame composed right now, answered to the script once the file is on disk.
    // Taken before the environment's own dump, which is a planned run's own business.
    char apiShot[1024];
    PortTestApi::TakeShot(apiShot, sizeof(apiShot));
    if (apiShot[0] && pRenderer)
    {
        if (width <= 0 || height <= 0)
        {
            GLint viewport[4] = {0, 0, 0, 0};
            pRenderer->Funcs().glGetIntegerv(GL_VIEWPORT, viewport);
            width = viewport[2];
            height = viewport[3];
        }
        std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);
        if (width > 0 && height > 0)
        {
            const GLFuncs& glApi = pRenderer->Funcs();
            GLint previousFbo = 0;
            glApi.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
            glApi.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glApi.glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
            glApi.glBindFramebuffer(GL_FRAMEBUFFER, static_cast<unsigned int>(previousFbo));
        }
        const bool ok = width > 0 && height > 0 ? WritePng(apiShot, pixels, width, height, false) : false;
        fprintf(stderr, "[render3d] api shot %dx%d to %s (%s)\n", width, height, apiShot, ok ? "ok" : "failed");
        PortTestApi::ShotDone(ok, apiShot);
    }
    if (PortPhoto::WantsPixels() && pRenderer && width > 0 && height > 0)
    {
        std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);
        const GLFuncs& glPhoto = pRenderer->Funcs();
        GLint previousFbo = 0;
        glPhoto.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
        glPhoto.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glPhoto.glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
        glPhoto.glBindFramebuffer(GL_FRAMEBUFFER, static_cast<unsigned int>(previousFbo));
        PortPhoto::Save(&pixels[0], width, height);
    }
    const char* pPath = getenv("REG2_3D_FULLSHOT");
    if (!pRenderer || !pPath || !pPath[0])
    {
        return;
    }
    // A path ending in .png is written as a PNG, anything else in the raw "RGBA" form the frame tools read. Compared
    // by hand rather than with _stricmp: this file builds on Linux too.
    const size_t pathLength = strlen(pPath);
    bool png = false;
    if (pathLength > 4)
    {
        const char* pExt = pPath + pathLength - 4;
        png = pExt[0] == '.' && (pExt[1] | 0x20) == 'p' && (pExt[2] | 0x20) == 'n' && (pExt[3] | 0x20) == 'g';
    }
    const char* pFrameText = getenv("REG2_3D_FULLSHOT_FRAME");
    const int first = pFrameText ? atoi(pFrameText) : 20;
    if (sFrames++ < first)
    {
        return;
    }
    // REG2_3D_FULLSHOT_EVERY=n keeps taking one every n frames, numbered after the base name: a filmstrip of a run
    // that nobody has to sit in front of.
    const char* pEveryText = getenv("REG2_3D_FULLSHOT_EVERY");
    const int every = pEveryText ? atoi(pEveryText) : 0;
    if (every <= 0 && sShot > 0)
    {
        return;
    }
    if (every > 0 && sFrames != first + 1 && (sFrames - first - 1) % every != 0)
    {
        return;
    }
    const GLFuncs& gl = pRenderer->Funcs();
    // The frame the game composed lives in its own target, not in the window: the window only gets a letterboxed copy
    // of it when it is presented, and a hidden window never is.
    if (width <= 0 || height <= 0)
    {
        GLint viewport[4] = {0, 0, 0, 0};
        gl.glGetIntegerv(GL_VIEWPORT, viewport);
        width = viewport[2];
        height = viewport[3];
    }
    if (width <= 0 || height <= 0)
    {
        return;
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    GLint previousFbo = 0;
    gl.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, static_cast<unsigned int>(previousFbo));
    char numbered[1200];
    const char* pTarget = pPath;
    if (every > 0)
    {
        const int extension = static_cast<int>(pathLength) - (png ? 4 : 5);
        snprintf(numbered, sizeof(numbered), "%.*s_%04d%s", extension > 0 ? extension : 0, pPath, sShot,
                 pPath + (extension > 0 ? extension : 0));
        pTarget = numbered;
    }
    ++sShot;
    const bool ok = png ? WritePng(pTarget, pixels, width, height, false)
                        : (WriteRgba(pTarget, pixels, width, height), true);
    fprintf(stderr, "[render3d] dumped frame %dx%d to %s (%s)\n", width, height, pTarget, ok ? "ok" : "failed");
}

const char* CameraGlsl()
{
    return PortShader::kCameraGlsl;
}

std::string LightingGlsl()
{
    static std::string sText;
    if (sText.empty())
    {
        // The lighting block carries the SCENE_CORE marker: the shared surface lighting both views run. The shared
        // text itself (port/3D/shader/lighting.glsl) no longer has the marker, so it can also be included by the
        // Vulkan shader right after the core file.
        sText = "SCENE_CORE\n";
        sText += PortShader::kLightingGlsl;
        // Every occurrence: the marker is in the comment above the #define as well as in the #define itself.
        const std::string marker = "REG2_DYN_LIGHT_COUNT";
        const std::string count = std::to_string(DynLightCount());
        for (size_t at = sText.find(marker); at != std::string::npos; at = sText.find(marker, at + count.size()))
        {
            sText.replace(at, marker.size(), count);
        }
    }
    return sText;
}

void LookUpLight(const GLFuncs& gl, const PortShader::Program& program, LightUniforms* pUniforms)
{
    pUniforms->mEye = PortShader::Uniform(gl, program, "uEye");
    pUniforms->mRight = PortShader::Uniform(gl, program, "uRight");
    pUniforms->mUp = PortShader::Uniform(gl, program, "uUp");
    pUniforms->mFwd = PortShader::Uniform(gl, program, "uFwd");
    pUniforms->mTanHalf = PortShader::Uniform(gl, program, "uTanHalf");
    pUniforms->mAspect = PortShader::Uniform(gl, program, "uAspect");
    pUniforms->mNearFar = PortShader::Uniform(gl, program, "uNearFar");
    pUniforms->mSunDir = PortShader::Uniform(gl, program, "uSunDir");
    pUniforms->mCloudTime = PortShader::Uniform(gl, program, "uCloudTime");
    pUniforms->mCloudCover = PortShader::Uniform(gl, program, "uCloudCover");
    pUniforms->mCloudMap = PortShader::Uniform(gl, program, "uCloudMap");
    pUniforms->mCloudMapAt = PortShader::Uniform(gl, program, "uCloudMapAt");
    pUniforms->mWet = PortShader::Uniform(gl, program, "uWet");
    pUniforms->mRain = PortShader::Uniform(gl, program, "uRain");
    pUniforms->mHdr = PortShader::Uniform(gl, program, "uHdr");
    pUniforms->mSunColour = PortShader::Uniform(gl, program, "uSunColour");
    pUniforms->mAmbientLight = PortShader::Uniform(gl, program, "uAmbientLight");
    pUniforms->mAmbientSky = PortShader::Uniform(gl, program, "uAmbientSky");
    pUniforms->mAmbientGround = PortShader::Uniform(gl, program, "uAmbientGround");
    pUniforms->mAmbientHemi = PortShader::Uniform(gl, program, "uAmbientHemi");
    pUniforms->mShadeLo = PortShader::Uniform(gl, program, "uShadeLo");
    pUniforms->mModern = PortShader::Uniform(gl, program, "uModern");
    pUniforms->mVkLook = PortShader::Uniform(gl, program, "uVkLook");
    pUniforms->mNight = PortShader::Uniform(gl, program, "uNight");
    pUniforms->mShadowSoft = PortShader::Uniform(gl, program, "uShadowSoft");
    pUniforms->mSunStrength = PortShader::Uniform(gl, program, "uSunStrength");
    // The light tables are uniform blocks (DynLights, LampSlots): the program's block indices, bound to the buffers
    // UploadLight refills. GL_INVALID_INDEX (kept as -1) means this program draws nothing lit, which the depth
    // programs do not.
    const GLuint dynBlock = gl.glGetUniformBlockIndex(program.mId, "DynLights");
    pUniforms->mDynBlock = dynBlock == GL_INVALID_INDEX ? -1 : static_cast<GLint>(dynBlock);
    if (pUniforms->mDynBlock >= 0)
    {
        gl.glUniformBlockBinding(program.mId, dynBlock, static_cast<GLuint>(kDynLightBinding));
    }
    const GLuint lampBlock = gl.glGetUniformBlockIndex(program.mId, "LampSlots");
    pUniforms->mLampBlock = lampBlock == GL_INVALID_INDEX ? -1 : static_cast<GLint>(lampBlock);
    if (pUniforms->mLampBlock >= 0)
    {
        gl.glUniformBlockBinding(program.mId, lampBlock, static_cast<GLuint>(kLampSlotBinding));
    }
    pUniforms->mSkyColour = PortShader::Uniform(gl, program, "uSkyColour");
    pUniforms->mFogDensity = PortShader::Uniform(gl, program, "uFogDensity");
    pUniforms->mFogFar = PortShader::Uniform(gl, program, "uFogFar");
    pUniforms->mLightFarRight = PortShader::Uniform(gl, program, "uLightFarRight");
    pUniforms->mLightFarUp = PortShader::Uniform(gl, program, "uLightFarUp");
    pUniforms->mLightFarFwd = PortShader::Uniform(gl, program, "uLightFarFwd");
    pUniforms->mLightRight = PortShader::Uniform(gl, program, "uLightRight");
    pUniforms->mLightUp = PortShader::Uniform(gl, program, "uLightUp");
    pUniforms->mLightFwd = PortShader::Uniform(gl, program, "uLightFwd");
    pUniforms->mLightDepth = PortShader::Uniform(gl, program, "uLightDepth");
    pUniforms->mLightExtent = PortShader::Uniform(gl, program, "uLightExtent");
    pUniforms->mLightCentre = PortShader::Uniform(gl, program, "uLightCentre");
    pUniforms->mShadowMap = PortShader::Uniform(gl, program, "uShadowMap");
    pUniforms->mShadowTexel = PortShader::Uniform(gl, program, "uShadowTexel");
    pUniforms->mLightNearExtent = PortShader::Uniform(gl, program, "uLightNearExtent");
    pUniforms->mLightNearDepth = PortShader::Uniform(gl, program, "uLightNearDepth");
    pUniforms->mShadowNearMap = PortShader::Uniform(gl, program, "uShadowNearMap");
    pUniforms->mShadowNearTexel = PortShader::Uniform(gl, program, "uShadowNearTexel");
    pUniforms->mLampPass = PortShader::Uniform(gl, program, "uLampPass");
    pUniforms->mLampShadowMap = PortShader::Uniform(gl, program, "uLampShadowMap");
    pUniforms->mLampShadowTexel = PortShader::Uniform(gl, program, "uLampShadowTexel");
    pUniforms->mLampPos = PortShader::Uniform(gl, program, "uLampPos");
    pUniforms->mLampRight = PortShader::Uniform(gl, program, "uLampRight");
    pUniforms->mLampUp = PortShader::Uniform(gl, program, "uLampUp");
    pUniforms->mLampFwd = PortShader::Uniform(gl, program, "uLampFwd");
    pUniforms->mLampTan = PortShader::Uniform(gl, program, "uLampTan");
    pUniforms->mLampNearFar = PortShader::Uniform(gl, program, "uLampNearFar");
}

void SetDynamicLights(const DynamicLight* pLights, int count, const Vec3& centre)
{
    sDynamicCount = 0;
    if (!pLights || count <= 0)
    {
        return;
    }
    // The lights with the most to say about the view: scored by reach over distance, so the headlights of the car being
    // driven win over a car two streets away.
    int order[kMaxDynamicLights];
    float score[kMaxDynamicLights];
    int n = count > kMaxDynamicLights ? kMaxDynamicLights : count;
    for (int i = 0; i < n; i++)
    {
        const float dx = pLights[i].mPos.mX - centre.mX;
        const float dy = pLights[i].mPos.mY - centre.mY;
        const float dz = pLights[i].mPos.mZ - centre.mZ;
        const float distance = sqrtf(dx * dx + dy * dy + dz * dz) + 0.5f;
        order[i] = i;
        score[i] = pLights[i].mRange / distance;
    }
    for (int i = 0; i < n; i++)
    {
        for (int j = i + 1; j < n; j++)
        {
            if (score[j] > score[i])
            {
                const float s = score[i];
                score[i] = score[j];
                score[j] = s;
                const int o = order[i];
                order[i] = order[j];
                order[j] = o;
            }
        }
    }
    // Only as many as the shader's block holds on this driver: the rest would be uploaded into nothing.
    const int budget = DynLightCount();
    const int lit = PortDeviceTier::ReliefLights(budget, kDynLightGroup);
    for (int i = 0; i < n && sDynamicCount < lit; i++)
    {
        sDynamicLights[sDynamicCount++] = pLights[order[i]];
    }
    // The shader does not read the lights one by one for every pixel: it tests one bounding sphere per group of 16
    // first. That only pays off if a group's lights are close to each other, so the picked set is reordered by a
    // Morton code (x and y interleaved bit by bit) — neighbours in the grid, neighbours in the list — and a chunk of
    // 16 then covers a small patch of the map. The order is otherwise free: the only thing that indexes a light is
    // the lamp shadow slot table, which is filled afterwards from the same indices.
    struct MortonLight
    {
        unsigned int mKey;
        int mIndex;
    };
    MortonLight morton[kMaxDynamicLights];
    auto part1by1 = [](unsigned int v) {
        v &= 0x000003ffu;
        v = (v | (v << 16)) & 0x030000ffu;
        v = (v | (v << 8)) & 0x0300f00fu;
        v = (v | (v << 4)) & 0x030c30c3u;
        v = (v | (v << 2)) & 0x09249249u;
        return v;
    };
    for (int i = 0; i < sDynamicCount; i++)
    {
        const DynamicLight& light = sDynamicLights[i];
        const int qx = static_cast<int>(floorf((light.mPos.mX - centre.mX) * 0.25f)) + 512;
        const int qy = static_cast<int>(floorf((light.mPos.mY - centre.mY) * 0.25f)) + 512;
        const unsigned int ux = static_cast<unsigned int>(qx < 0 ? 0 : (qx > 1023 ? 1023 : qx));
        const unsigned int uy = static_cast<unsigned int>(qy < 0 ? 0 : (qy > 1023 ? 1023 : qy));
        morton[i].mKey = part1by1(ux) | (part1by1(uy) << 1);
        morton[i].mIndex = i;
    }
    std::sort(morton, morton + sDynamicCount,
              [](const MortonLight& a, const MortonLight& b) { return a.mKey < b.mKey; });
    static DynamicLight sorted[kMaxDynamicLights];
    for (int i = 0; i < sDynamicCount; i++)
    {
        sorted[i] = sDynamicLights[morton[i].mIndex];
    }
    memcpy(sDynamicLights, sorted, static_cast<size_t>(sDynamicCount) * sizeof(DynamicLight));

    // Each group's sphere: centred on the mean of its lights, as wide as the farthest light's reach. A group with no
    // lights gets radius -1 so its test can never pass.
    for (int g = 0; g < budget / kDynLightGroup; g++)
    {
        const int first = g * kDynLightGroup;
        const int last = first + kDynLightGroup < sDynamicCount ? first + kDynLightGroup : sDynamicCount;
        if (first >= last)
        {
            sDynamicGroup[g][0] = sDynamicGroup[g][1] = sDynamicGroup[g][2] = 0.0f;
            sDynamicGroup[g][3] = -1.0f;
            continue;
        }
        float cx = 0.0f, cy = 0.0f, cz = 0.0f;
        for (int i = first; i < last; i++)
        {
            cx += sDynamicLights[i].mPos.mX;
            cy += sDynamicLights[i].mPos.mY;
            cz += sDynamicLights[i].mPos.mZ;
        }
        const float inv = 1.0f / static_cast<float>(last - first);
        cx *= inv;
        cy *= inv;
        cz *= inv;
        float radius = 0.0f;
        for (int i = first; i < last; i++)
        {
            const DynamicLight& light = sDynamicLights[i];
            const float dx = light.mPos.mX - cx;
            const float dy = light.mPos.mY - cy;
            const float dz = light.mPos.mZ - cz;
            const float reach = sqrtf(dx * dx + dy * dy + dz * dz) + (light.mRange < 1e-6f ? 1e-6f : light.mRange);
            if (reach > radius)
            {
                radius = reach;
            }
        }
        sDynamicGroup[g][0] = cx;
        sDynamicGroup[g][1] = cy;
        sDynamicGroup[g][2] = cz;
        sDynamicGroup[g][3] = radius;
    }
}

int DynamicLightCount()
{
    return sDynamicCount;
}

Vec3 LightInAir(float x, float y, float z)
{
    Vec3 sum = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i < sDynamicCount; i++)
    {
        const DynamicLight& light = sDynamicLights[i];
        const float dx = x - light.mPos.mX, dy = y - light.mPos.mY, dz = z - light.mPos.mZ;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 >= light.mRange * light.mRange || z > light.mCeiling)
        {
            continue;
        }
        float k = 1.0f - sqrtf(d2) / light.mRange;
        if (light.mBeam > 0.0f)
        {
            // A headlight reaches only ahead of itself.
            const float flat = sqrtf(dx * dx + dy * dy);
            const float ahead = flat > 1e-3f ? (dx * light.mDirX + dy * light.mDirY) / flat : 0.0f;
            k *= std::max(0.0f, std::min((ahead - 0.80f) / 0.15f, 1.0f));
        }
        sum.mX += light.mColour.mX * k;
        sum.mY += light.mColour.mY * k;
        sum.mZ += light.mColour.mZ * k;
    }
    return sum;
}

namespace
{
// The frame values the world, model and top-down programs receive, computed once for UploadLight and once for the
// Vulkan world pass's frame block (GetWorldFrameValues): one source, so the two renderers cannot drift.
struct FrameValues
{
    Camera mCamera;
    Sun mSun;
    float mNearFar[2];
    float mShadowSoft;
    float mModern;
    Vec3 mLightRight, mLightUp, mLightFwd, mLightCentre;
    float mLightDepth[2];
    float mLightExtent;
    float mShadowTexel;
    float mShadowNearTexel;
    float mLightNearExtent;
    float mLightNearDepth[2];
    const LampSlot* mpProjection;
    float mLampPass;
    float mLampShadowTexel;
    // Turn 767: the weight of the Vulkan lighting extras in the GL 3D programs (REG2_3D_GLVK, 0 = the OpenGL look of
    // turns 293/363/371). The Vulkan programs fold it to 1.0 at compile time, so only the GL upload reads it.
    float mVkLook;
};

// Turn 767: REG2_3D_GLVK=0 turns the GL 3D programs' Vulkan lighting extras off (ambient GI hemisphere, the lamps'
// bounce and shadow fill, the sun's bounce, the soft graded shadows, the highlight shoulder). Read every frame, so
// the test API's `env` flips it in one process.
float VkLookWeight()
{
    const char* pSwitch = getenv("REG2_3D_GLVK");
    return (pSwitch && *pSwitch) ? (atof(pSwitch) > 0.0 ? 1.0f : 0.0f) : 1.0f;
}

// REG2_3D_NOSHADOWMAPS=1: the shading samples no shadow map (the sun's and the lamps' texel sizes are zero). A
// measurement switch: the Vulkan world pass has no depth passes until V3 (docs-3d/VULKAN-3D.md), so the GL picture
// it is compared against has to be rendered without the maps too.
bool NoShadowMaps()
{
    static const bool sOn = getenv("REG2_3D_NOSHADOWMAPS") != nullptr;
    return sOn;
}

// The camera with the temporal anti-aliasing's part of a pixel in its axes: ProjectWorld divides by the depth along
// mFwd, so leaning the other two towards it moves the whole picture and nothing else.
Camera JitteredCamera()
{
    Camera camera = sCamera;
    if (sTaaJitter[0] != 0.0f || sTaaJitter[1] != 0.0f)
    {
        const float x = sTaaJitter[0] * camera.mTanHalfFov * camera.mAspect, y = sTaaJitter[1] * camera.mTanHalfFov;
        const Vec3 f = camera.mFwd;
        camera.mRight = {camera.mRight.mX + f.mX * x, camera.mRight.mY + f.mY * x, camera.mRight.mZ + f.mZ * x};
        camera.mUp = {camera.mUp.mX + f.mX * y, camera.mUp.mY + f.mY * y, camera.mUp.mZ + f.mZ * y};
    }
    return camera;
}

void FillFrameValues(FrameValues* p)
{
    p->mCamera = JitteredCamera();
    p->mSun = EffectiveSun();
    // A short near plane (0.05 cells): with true clip-space w in ProjectWorld the hardware clips geometry behind the
    // eye, and a camera zoomed right up to the character against a wall still keeps his body in front of the near
    // plane instead of cutting it away.
    p->mNearFar[0] = sCamera.mNear > 0.0f ? sCamera.mNear : 0.05f; // first person: Camera::mNear
    p->mNearFar[1] = 220.0f;
    // The moon's own shadow is the same directional map as the sun's, only wider: a diffuse light throws a soft
    // penumbra. Turn 387: 1.8x the texels at midnight instead of the old 3.4x — at 3.4 a pedestrian's shadow was a
    // smear with no readable edge (the moon itself now carries real weight, frame3d.cpp SunForState).
    p->mShadowSoft = 1.0f + 0.8f * sNight;
    // The lighting mode both views read (port/src/lighting3d.cpp): 1 modern (the sun, its shadows, the glint, the
    // water), 0 classic (the original's flat light).
    p->mModern = PortLighting::Modern() ? 1.0f : 0.0f;
    const bool farPass = sShadowPass && !sShadowNearPass;
    p->mLightRight = farPass ? sLightFarRight : sLightRight;
    p->mLightUp = farPass ? sLightFarUp : sLightUp;
    p->mLightFwd = farPass ? sLightFarFwd : sLightFwd;
    p->mLightCentre = sLightCentre;
    const float extent = ShadowExtentCells();
    p->mLightDepth[0] = -(extent + 20.0f);
    p->mLightDepth[1] = extent + 20.0f;
    p->mLightExtent = extent;
    p->mShadowTexel =
        (!NoShadowMaps() && sShadowCreated && sSunShadowsEnabled) ? 1.0f / static_cast<float>(ShadowSize()) : 0.0f;
    // The near cascade is sampled only while a wider box is the sun's box (the 3D view): the top-down view already
    // draws its own 26-cell box, so there the near map is off and the shader reads only uShadowMap.
    const bool nearUsable = sNearShadowCreated && !sShadowNearPass && extent > kNearShadowExtent * 2.0f;
    p->mShadowNearTexel = (!NoShadowMaps() && nearUsable && sSunShadowsEnabled)
                              ? 1.0f / static_cast<float>(NearShadowSize())
                              : 0.0f;
    p->mLightNearExtent = kNearShadowExtent;
    p->mLightNearDepth[0] = -(kNearShadowExtent + 20.0f);
    p->mLightNearDepth[1] = kNearShadowExtent + 20.0f;
    // The lamps' atlas and the projection of the pass being drawn: while a lamp pass is running the geometry is
    // projected through that slot instead of the camera (uLampPass), and in the lit pass each light with a slot is
    // shadowed by its own tile in the atlas.
    int projectionSlot = sLampShadowPass ? sLampPassSlot : -1;
    if (projectionSlot < 0)
    {
        for (int slot = 0; slot < kLampShadowSlots; slot++)
        {
            if (sLampSlots[slot].mActive)
            {
                projectionSlot = slot;
                break;
            }
        }
    }
    p->mpProjection =
        projectionSlot >= 0 && sLampSlots[projectionSlot].mActive ? &sLampSlots[projectionSlot] : nullptr;
    p->mLampPass = sLampShadowPass ? 1.0f : 0.0f;
    p->mLampShadowTexel =
        (!NoShadowMaps() && sLampShadowCreated && sSunShadowsEnabled) ? 1.0f / static_cast<float>(LampShadowSize()) : 0.0f;
    p->mVkLook = VkLookWeight();
}
} // namespace

void GetWorldFrameValues(float pRows[kWorldFrameRows][4])
{
    memset(pRows, 0, sizeof(float) * kWorldFrameRows * 4);
    FrameValues v;
    FillFrameValues(&v);
    const Camera& camera = v.mCamera;
    const Sun& sun = v.mSun;
    const LampSlot* pProjection = v.mpProjection;
    // The rows of the WorldFrame block in port/3D/vulkan3d/world_frame.glsl, in order.
    pRows[0][0] = camera.mEye.mX;
    pRows[0][1] = camera.mEye.mY;
    pRows[0][2] = camera.mEye.mZ;
    pRows[0][3] = v.mNearFar[0];
    pRows[1][0] = camera.mRight.mX;
    pRows[1][1] = camera.mRight.mY;
    pRows[1][2] = camera.mRight.mZ;
    pRows[1][3] = camera.mTanHalfFov;
    pRows[2][0] = camera.mUp.mX;
    pRows[2][1] = camera.mUp.mY;
    pRows[2][2] = camera.mUp.mZ;
    pRows[2][3] = camera.mAspect;
    pRows[3][0] = camera.mFwd.mX;
    pRows[3][1] = camera.mFwd.mY;
    pRows[3][2] = camera.mFwd.mZ;
    pRows[3][3] = v.mNearFar[1];
    pRows[4][0] = sun.mToSun.mX;
    pRows[4][1] = sun.mToSun.mY;
    pRows[4][2] = sun.mToSun.mZ;
    pRows[4][3] = sun.mStrength;
    pRows[5][0] = sun.mColour.mX;
    pRows[5][1] = sun.mColour.mY;
    pRows[5][2] = sun.mColour.mZ;
    pRows[5][3] = sun.mShadeLo;
    pRows[6][0] = sun.mAmbient.mX;
    pRows[6][1] = sun.mAmbient.mY;
    pRows[6][2] = sun.mAmbient.mZ;
    pRows[6][3] = sNight;
    pRows[7][0] = sun.mSky.mX;
    pRows[7][1] = sun.mSky.mY;
    pRows[7][2] = sun.mSky.mZ;
    pRows[7][3] = sCurrent.mFogDensity * sFogScale;
    pRows[8][0] = v.mModern;
    pRows[8][1] = v.mShadowSoft;
    pRows[8][2] = sSkyTimeValue;
    pRows[8][3] = sCurrent.mCloudCover;
    pRows[9][0] = v.mLightRight.mX;
    pRows[9][1] = v.mLightRight.mY;
    pRows[9][2] = v.mLightRight.mZ;
    pRows[9][3] = v.mLightExtent;
    pRows[10][0] = v.mLightUp.mX;
    pRows[10][1] = v.mLightUp.mY;
    pRows[10][2] = v.mLightUp.mZ;
    pRows[10][3] = v.mShadowTexel;
    pRows[11][0] = v.mLightFwd.mX;
    pRows[11][1] = v.mLightFwd.mY;
    pRows[11][2] = v.mLightFwd.mZ;
    // The three spare floats of the block: the top of the sky's gradient, which the environment reflection needs.
    const SkyGradient sky = WeatherSky();
    pRows[11][3] = sky.mTop.mX;
    pRows[16][3] = sky.mTop.mY;
    pRows[17][3] = sky.mTop.mZ;
    pRows[12][0] = v.mLightCentre.mX;
    pRows[12][1] = v.mLightCentre.mY;
    pRows[12][2] = v.mLightCentre.mZ;
    pRows[12][3] = v.mLightNearExtent;
    pRows[13][0] = v.mLightDepth[0];
    pRows[13][1] = v.mLightDepth[1];
    pRows[13][2] = v.mLightNearDepth[0];
    pRows[13][3] = v.mLightNearDepth[1];
    pRows[14][0] = v.mShadowNearTexel;
    pRows[14][1] = sReflectionClipOn ? 1.0f : 0.0f;
    pRows[14][2] = sReflectionClipZ;
    pRows[14][3] = ReflectionAvailable() ? 1.0f : 0.0f;
    pRows[15][0] = pProjection ? pProjection->mShadowPos.mX : 0.0f;
    pRows[15][1] = pProjection ? pProjection->mShadowPos.mY : 0.0f;
    pRows[15][2] = pProjection ? pProjection->mShadowPos.mZ : 0.0f;
    pRows[15][3] = v.mLampPass;
    pRows[16][0] = pProjection ? pProjection->mRight.mX : 1.0f;
    pRows[16][1] = pProjection ? pProjection->mRight.mY : 0.0f;
    pRows[16][2] = pProjection ? pProjection->mRight.mZ : 0.0f;
    pRows[17][0] = pProjection ? pProjection->mUp.mX : 0.0f;
    pRows[17][1] = pProjection ? pProjection->mUp.mY : 1.0f;
    pRows[17][2] = pProjection ? pProjection->mUp.mZ : 0.0f;
    pRows[18][0] = pProjection ? pProjection->mFwd.mX : 0.0f;
    pRows[18][1] = pProjection ? pProjection->mFwd.mY : 0.0f;
    pRows[18][2] = pProjection ? pProjection->mFwd.mZ : -1.0f;
    pRows[18][3] = v.mLampShadowTexel;
    pRows[19][0] = pProjection ? pProjection->mNear : 0.0f;
    pRows[19][1] = pProjection ? pProjection->mFar : 1.0f;
    pRows[19][2] = pProjection ? pProjection->mTan : 1.0f;
    pRows[19][3] = HdrOn() && !sReflectionClipOn ? 1.0f : 0.0f;
    pRows[20][0] = static_cast<float>(sWidth);
    pRows[20][1] = static_cast<float>(sHeight);
    // The water's clock, as the GL world draw sets uTime at its own draw.
    pRows[20][2] = PortFrameLoop::DrawnWorldSeconds();
    // Row 20 w: how wet the streets are (uWet, the weather's rain with its slow drying tail).
    pRows[20][3] = sWet;
    // The fallback floor's flat colour (world3d.cpp Draw: the sun's sky times 0.55).
    pRows[21][0] = sun.mSky.mX * 0.55f;
    pRows[21][1] = sun.mSky.mY * 0.55f;
    pRows[21][2] = sun.mSky.mZ * 0.55f;
    // Row 21 w: the plane the frame's mirror was taken across (uMirrorZ, turn 597): the puddles sample the mirror
    // only where they lie in it.
    pRows[21][3] = MirrorZ();
    // Row 22: the GL debug views (uCutView, uPosView, uShadowView, uLampShadowView): zero on the Vulkan path.
    // Row 23: the baked AO volumes' grid and strength (SceneOcclusion in lighting.glsl). Zero strength (classic
    // mode, AO off, no renderer yet) is no AO: the shader returns 1.0 without sampling.
    float aoGrid[3] = {1.0f, 1.0f, 1.0f};
    float aoStrength = 0.0f;
    AoVolumes(nullptr, nullptr, &aoStrength, aoGrid);
    pRows[23][0] = aoGrid[0];
    pRows[23][1] = aoGrid[1];
    pRows[23][2] = aoGrid[2];
    pRows[23][3] = aoStrength;
    // Rows 24/25: the game's face-shade groups (MapRenderer::set_shading_lev, the top-down view's own face
    // colours): 0..3 then 4..7, the lookup SceneFaceShade makes from a vertex's shade code (turn 299).
    float shadeGroups[8];
    FaceShadeGroups(shadeGroups);
    for (int i = 0; i < 4; i++)
    {
        pRows[24][i] = shadeGroups[i];
        pRows[25][i] = shadeGroups[4 + i];
    }
    // Row 31: the clouds' shadow map (turn 1089); the backend puts in where the map it reads was drawn (vk3d_clouds.inl).
    CloudMapPlace(sun, &pRows[31][0], &pRows[31][1]);
    pRows[31][2] = 1.0f / kCloudMapCells;
    pRows[31][3] = PortScene::CloudShadowOn() ? 1.0f : 0.0f;
    // Rows 26/27: the global ambient hemisphere (turn 329): xyz the sky colour, w the weight; xyz the ground bounce.
    pRows[26][0] = sun.mAmbientSky.mX;
    pRows[26][1] = sun.mAmbientSky.mY;
    pRows[26][2] = sun.mAmbientSky.mZ;
    pRows[26][3] = sun.mAmbientHemi;
    pRows[27][0] = sun.mAmbientGround.mX;
    pRows[27][1] = sun.mAmbientGround.mY;
    pRows[27][2] = sun.mAmbientGround.mZ;
    // Row 27 w: how hard it rains (uRain).
    pRows[27][3] = sCurrent.mRain;
    // Rows 28..30: the basis of the far map.
    const Vec3* farRows[3] = {&sLightFarRight, &sLightFarUp, &sLightFarFwd};
    for (int i = 0; i < 3; i++)
    {
        pRows[28 + i][0] = farRows[i]->mX;
        pRows[28 + i][1] = farRows[i]->mY;
        pRows[28 + i][2] = farRows[i]->mZ;
    }
}

void DynLightTable(std::vector<unsigned char>* pOut)
{
    if (pOut)
    {
        BuildDynLightTable(kMaxDynLights, *pOut);
    }
}

void LampSlotTable(std::vector<unsigned char>* pOut)
{
    if (pOut)
    {
        BuildLampSlotTable(*pOut);
    }
}

// UploadLight's share for the passes that draw a picture: the sun, the sky, the weather and the clouds.
static void UploadLitValues(const GLFuncs& gl, const LightUniforms& uniforms, const FrameValues& v)
{
    const Sun& sun = v.mSun;
    gl.glUniform3f(uniforms.mSunDir, sun.mToSun.mX, sun.mToSun.mY, sun.mToSun.mZ);
    // The clouds in the world's own shading: the same clock and cover the sky draws with, so a roof's shadow is
    // the shadow of the cloud that is in the sky above it.
    gl.glUniform1f(uniforms.mCloudTime, sSkyTimeValue);
    gl.glUniform1f(uniforms.mCloudCover, sCurrent.mCloudCover);
    if (uniforms.mCloudMap >= 0)
    {
        BindUnit(gl, 15, sCloudMapTex);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glUniform1i(uniforms.mCloudMap, 15);
        gl.glUniform4f(uniforms.mCloudMapAt, sCloudMapAt[0], sCloudMapAt[1], 1.0f / kCloudMapCells,
                       sCloudMapReady ? 1.0f : 0.0f);
    }
    gl.glUniform1f(uniforms.mWet, sWet);
    gl.glUniform1f(uniforms.mRain, sCurrent.mRain);
    gl.glUniform1f(uniforms.mHdr, sColourHdr && !sReflectionClipOn ? 1.0f : 0.0f);
    gl.glUniform3f(uniforms.mSunColour, sun.mColour.mX, sun.mColour.mY, sun.mColour.mZ);
    gl.glUniform3f(uniforms.mAmbientLight, sun.mAmbient.mX, sun.mAmbient.mY, sun.mAmbient.mZ);
    gl.glUniform3f(uniforms.mAmbientSky, sun.mAmbientSky.mX, sun.mAmbientSky.mY, sun.mAmbientSky.mZ);
    gl.glUniform3f(uniforms.mAmbientGround, sun.mAmbientGround.mX, sun.mAmbientGround.mY, sun.mAmbientGround.mZ);
    gl.glUniform1f(uniforms.mAmbientHemi, sun.mAmbientHemi);
    gl.glUniform1f(uniforms.mShadeLo, sun.mShadeLo);
    gl.glUniform1f(uniforms.mVkLook, v.mVkLook);
    gl.glUniform1f(uniforms.mNight, sNight);
    gl.glUniform1f(uniforms.mShadowSoft, v.mShadowSoft);
    gl.glUniform1f(uniforms.mSunStrength, sun.mStrength);
    gl.glUniform1f(uniforms.mModern, v.mModern);
    gl.glUniform3f(uniforms.mSkyColour, sun.mSky.mX, sun.mSky.mY, sun.mSky.mZ);
    gl.glUniform1f(uniforms.mFogDensity, sCurrent.mFogDensity * sFogScale);
    gl.glUniform1f(uniforms.mFogFar, WorldFarCut());
}

void UploadLight(const GLFuncs& gl, const LightUniforms& uniforms)
{
    FrameValues v;
    FillFrameValues(&v);
    const Camera& camera = v.mCamera;
    const Sun& sun = v.mSun;
    // REG2_3D_LIGHTDBG=1: what the shader is actually handed, once a second. "The 3D view is darker than the top-down
    // view" is a statement about these numbers (or about the pictures' own), so they should not have to be guessed.
    if (getenv("REG2_3D_LIGHTDBG"))
    {
        static int sCount;
        if ((sCount++ % 60) == 0)
        {
            fprintf(stderr,
                    "[lightdbg] sun dir %.3f %.3f %.3f colour %.3f %.3f %.3f ambient %.3f %.3f %.3f shadeLo %.3f "
                    "sky %.3f %.3f %.3f weather sun %.2f ambient %.2f fog %.4f | box centre %.1f %.1f %.1f extent "
                    "%.0f texel %.6f map %u modern %.0f\n",
                    sun.mToSun.mX, sun.mToSun.mY, sun.mToSun.mZ, sun.mColour.mX, sun.mColour.mY, sun.mColour.mZ,
                    sun.mAmbient.mX, sun.mAmbient.mY, sun.mAmbient.mZ, sun.mShadeLo, sun.mSky.mX, sun.mSky.mY,
                    sun.mSky.mZ, sCurrent.mSunScale, sCurrent.mAmbientScale, sCurrent.mFogDensity,
                    v.mLightCentre.mX, v.mLightCentre.mY, v.mLightCentre.mZ, v.mLightExtent, v.mShadowTexel,
                    ShadowTexture(), v.mModern);
        }
    }
    gl.glUniform3f(uniforms.mEye, camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ);
    gl.glUniform3f(uniforms.mRight, camera.mRight.mX, camera.mRight.mY, camera.mRight.mZ);
    gl.glUniform3f(uniforms.mUp, camera.mUp.mX, camera.mUp.mY, camera.mUp.mZ);
    gl.glUniform3f(uniforms.mFwd, camera.mFwd.mX, camera.mFwd.mY, camera.mFwd.mZ);
    gl.glUniform1f(uniforms.mTanHalf, camera.mTanHalfFov);
    gl.glUniform1f(uniforms.mAspect, camera.mAspect);
    gl.glUniform2f(uniforms.mNearFar, v.mNearFar[0], v.mNearFar[1]);
    // Turn 1151: a depth pass reads the light's box or the lamp's below, and nothing of the light itself.
    const bool lit = !ShadowPass() && !LampShadowPass();
    if (lit)
    {
        UploadLitValues(gl, uniforms, v);
    }
    // The depth passes (the sun's box, each lamp's tile) write no colour and never read a light: refilling the
    // light blocks into the program sixteen times a frame (one per lamp slot) was a large part of that pass's cost.
    if (lit && uniforms.mDynBlock >= 0)
    {
        UploadDynLights(gl);
    }
    // The sun's box, the one the depth pass just rendered through. Without a map the texel size stays zero and the
    // shader skips the lookup, so the sun lights everything instead of going dark.
    gl.glUniform3f(uniforms.mLightFarRight, sLightFarRight.mX, sLightFarRight.mY, sLightFarRight.mZ);
    gl.glUniform3f(uniforms.mLightFarUp, sLightFarUp.mX, sLightFarUp.mY, sLightFarUp.mZ);
    gl.glUniform3f(uniforms.mLightFarFwd, sLightFarFwd.mX, sLightFarFwd.mY, sLightFarFwd.mZ);
    gl.glUniform3f(uniforms.mLightRight, v.mLightRight.mX, v.mLightRight.mY, v.mLightRight.mZ);
    gl.glUniform3f(uniforms.mLightUp, v.mLightUp.mX, v.mLightUp.mY, v.mLightUp.mZ);
    gl.glUniform3f(uniforms.mLightFwd, v.mLightFwd.mX, v.mLightFwd.mY, v.mLightFwd.mZ);
    gl.glUniform2f(uniforms.mLightDepth, v.mLightDepth[0], v.mLightDepth[1]);
    gl.glUniform1f(uniforms.mLightExtent, v.mLightExtent);
    gl.glUniform3f(uniforms.mLightCentre, v.mLightCentre.mX, v.mLightCentre.mY, v.mLightCentre.mZ);
    gl.glUniform1i(uniforms.mShadowMap, 1);
    gl.glUniform1f(uniforms.mShadowTexel, v.mShadowTexel);
    gl.glUniform1i(uniforms.mShadowNearMap, 7);
    gl.glUniform1f(uniforms.mShadowNearTexel, v.mShadowNearTexel);
    gl.glUniform1f(uniforms.mLightNearExtent, v.mLightNearExtent);
    gl.glUniform2f(uniforms.mLightNearDepth, v.mLightNearDepth[0], v.mLightNearDepth[1]);
    const LampSlot* pProjection = v.mpProjection;
    gl.glUniform1f(uniforms.mLampPass, v.mLampPass);
    gl.glUniform1i(uniforms.mLampShadowMap, 4);
    gl.glUniform1f(uniforms.mLampShadowTexel, v.mLampShadowTexel);
    gl.glUniform3f(uniforms.mLampPos, pProjection ? pProjection->mShadowPos.mX : 0.0f,
                   pProjection ? pProjection->mShadowPos.mY : 0.0f, pProjection ? pProjection->mShadowPos.mZ : 0.0f);
    gl.glUniform3f(uniforms.mLampRight, pProjection ? pProjection->mRight.mX : 1.0f,
                   pProjection ? pProjection->mRight.mY : 0.0f, pProjection ? pProjection->mRight.mZ : 0.0f);
    gl.glUniform3f(uniforms.mLampUp, pProjection ? pProjection->mUp.mX : 0.0f,
                   pProjection ? pProjection->mUp.mY : 1.0f, pProjection ? pProjection->mUp.mZ : 0.0f);
    gl.glUniform3f(uniforms.mLampFwd, pProjection ? pProjection->mFwd.mX : 0.0f,
                   pProjection ? pProjection->mFwd.mY : 0.0f, pProjection ? pProjection->mFwd.mZ : -1.0f);
    gl.glUniform1f(uniforms.mLampTan, pProjection ? pProjection->mTan : 1.0f);
    gl.glUniform2f(uniforms.mLampNearFar, pProjection ? pProjection->mNear : 0.0f,
                   pProjection ? pProjection->mFar : 1.0f);
    // The slot tables are a block of their own (LampSlots): refilled once per pass instead of 128 glUniform calls.
    if (uniforms.mLampBlock >= 0)
    {
        UploadLampSlots(gl);
    }
}

namespace
{
// Writes the 3D colour target as it stands (RGBA PNG, top-down): the reference picture the Vulkan world pass is
// compared with in the V1 check (glworld).
bool DumpWorldTarget(const char* pPath)
{
    if (!sReady || !pPath || !*pPath)
    {
        return false;
    }
    const GLFuncs& gl = Funcs();
    std::vector<unsigned char> pixels(static_cast<size_t>(sWidth) * static_cast<size_t>(sHeight) * 4);
    GLint previousFbo = 0;
    gl.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sFbo);
    gl.glReadBuffer(GL_COLOR_ATTACHMENT0);
    if (sColourHdr)
    {
        // OpenGL ES reads a half-float target as floats only: asked for bytes it gave a black picture.
        std::vector<float> values(pixels.size());
        gl.glReadPixels(0, 0, sWidth, sHeight, GL_RGBA, GL_FLOAT, &values[0]);
        for (size_t i = 0; i < values.size(); i++)
        {
            pixels[i] = static_cast<unsigned char>(fmaxf(0.0f, fminf(1.0f, values[i])) * 255.0f + 0.5f);
        }
    }
    else
    {
        gl.glReadPixels(0, 0, sWidth, sHeight, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER, static_cast<unsigned int>(previousFbo));
    return WritePng(pPath, pixels, sWidth, sHeight, true);
}
} // namespace

#if defined(REG2_VK3D)
namespace
{
// The Vulkan shot's inputs for this frame: the same camera, sky and lighting the GL draws are handed (vksky,
// vkworld, vkmodels).
void FillWorldParams(PortVk3D::WorldParams* pVk)
{
    *pVk = PortVk3D::WorldParams();
    pVk->mSky = CurrentSkyParams();
    GetWorldFrameValues(pVk->mFrame);
    // The shadow texels stay as the frame's values: V3 renders the sun's far/near maps and the lamp atlas from them
    // (zero when REG2_3D_NOSHADOWMAPS or the maps are off). The clip plane is off in the colour pass and the GL debug
    // views (cut/pos/shadow/lampShadow) too.
    pVk->mFrame[14][1] = 0.0f; // uReflectionClipOn
    pVk->mFrame[14][2] = 0.0f; // uReflectionClipZ
    pVk->mFrame[15][3] = 0.0f; // uLampPass (the colour pass)
    pVk->mFrame[22][0] = 0.0f; // uCutView
    pVk->mFrame[22][1] = 0.0f; // uPosView
    pVk->mFrame[22][2] = 0.0f; // uShadowView
    pVk->mFrame[22][3] = 0.0f; // uLampShadowView
    DynLightTable(&pVk->mDynLights);
    LampSlotTable(&pVk->mLampSlots);
    pVk->mWithModels = false;
    // V4 part 0: the water mirror. When this frame's GL reflection pass was captured (CaptureReflectionFrame), the
    // colour pass samples the persistent reflection target at binding 6; PumpModelShots renders that target before
    // this shot (the vkreflect path renders it on its own).
    pVk->mWithReflection = PortVkModels::HasReflectionFrame();
    pVk->mFrame[14][3] = pVk->mWithReflection ? 1.0f : 0.0f; // uReflectionOn
    // Turn 734: the lamp tiles this frame's walk captured; the backend keeps the tile of any slot left out.
    pVk->mLampCaptureMasked = LampCaptureMask(&pVk->mLampCaptureMask);
}
} // namespace
#endif

bool VulkanOnly()
{
    static const bool sBoth = getenv("REG2_3D_VULKANBOTH") != nullptr;
    return VulkanFramePath() && !sBoth && sVkFrameLastOk && !PortTestApi::GlShotPending();
}

// Turn 343: whether the 2D top-down view's shadow maps are rendered by the Vulkan backend. On whenever the Vulkan
// path is (VulkanFramePath), off with REG2_3D_TDGL=1 or in a build without the backend.
bool TopDownShadowsVulkan()
{
#if defined(REG2_VK3D)
    static const bool sForcedGl = getenv("REG2_3D_TDGL") != nullptr;
    return !sForcedGl && VulkanFramePath();
#else
    return false;
#endif
}

void BeginVulkanShadowCapture()
{
#if defined(REG2_VK3D)
    PortVkModels::SetCapture(true);
    PortVkModels::BeginFrame();
#endif
}

bool VulkanShadowMaps(int mask)
{
#if defined(REG2_VK3D)
    if (!sShadowCreated || sWidth <= 0 || sHeight <= 0)
    {
        return false;
    }
    PortVk3D::WorldParams vk;
    FillWorldParams(&vk);
    // The captured model and sprite casters are the shadow passes' own list (WorldParams::mWithModels also gates the
    // caster count in vk3d); the colour pass lists are empty in the 2D view, so nothing else is drawn.
    vk.mWithModels = true;
    vk.mWithReflection = false;
    vk.mFrame[14][3] = 0.0f; // uReflectionOn
    vk.mShadowOnly = true;
    vk.mShadowMask = mask;
    std::vector<float> farDepth;
    std::vector<float> lampDepth;
    if (mask == 0 || (mask & 1) != 0)
    {
        vk.mpFarDepth = &farDepth;
    }
    if (mask == 0 || (mask & 4) != 0)
    {
        vk.mpLampDepth = &lampDepth;
    }
    // The capture ends with the shot: the caster list belongs to the shadow pass that armed it, not to the 2D frame.
    const bool dbg = getenv("REG2_3D_VULKANFRAMEDBG") != nullptr;
    const Uint64 shotStart = SDL_GetTicksNS();
    const bool ok = PortVk3D::WorldShot(vk, sWidth, sHeight, nullptr);
    PortVkModels::SetCapture(false);
    if (!ok)
    {
        return false;
    }
    const Uint64 uploadStart = SDL_GetTicksNS();
    const GLFuncs& gl = Funcs();
    bool uploaded = false;
    const int farSize = ShadowSize();
    if (!farDepth.empty() && farDepth.size() == static_cast<size_t>(farSize) * static_cast<size_t>(farSize))
    {
        // The GL depth texture is what the 2D shader samples; the floats go in as they came (row 0 is GL's v = 0),
        // as normalised integers: a GLES context refuses a depth texture upload typed GL_FLOAT (GL_INVALID_OPERATION,
        // and the map stayed whatever the texture held — the 2D view lost the sun's shadow while this path rendered
        // it every frame), while GL_UNSIGNED_INT is legal on both.
        gl.glBindTexture(GL_TEXTURE_2D, sShadowTex);
        gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        const bool tdexDbg = getenv("REG2_3D_TDSHADOWDBG") != nullptr;
        if (tdexDbg)
        {
            // The read below reports the upload's own error, not one left pending by an earlier call.
            while (gl.glGetError() != 0)
            {
            }
        }
        std::vector<unsigned int> bits(farDepth.size());
        for (size_t i = 0; i < farDepth.size(); i++)
        {
            const float d = farDepth[i] < 0.0f ? 0.0f : (farDepth[i] > 1.0f ? 1.0f : farDepth[i]);
            bits[i] = static_cast<unsigned int>(d * 4294967295.0);
        }
        gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, farSize, farSize, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, &bits[0]);
        uploaded = true;
        if (tdexDbg)
        {
            static int sCheck;
            if (sCheck++ < 3)
            {
                fprintf(stderr, "[render3d] tdex: map %u %dx%d err 0x%x sent[0]=%.4f sent[mid]=%.4f\n", sShadowTex,
                        farSize, farSize, (unsigned int)gl.glGetError(), farDepth[0], farDepth[farDepth.size() / 2]);
            }
        }
        // REG2_3D_TDSHADOWDUMP=<pgm>: the map as the 2D shader will sample it, written from the very floats that go
        // into the GL texture (a depth attachment cannot be read back on a core context: GL_INVALID_OPERATION, which
        // is why REG2_3D_SHADOWSHOT's WriteDepthMap fails there). The rows go out top-to-bottom as the shader's v
        // counts them (row 0 is v = 0), so the dump can be compared with the frame.
        if (const char* pDump = getenv("REG2_3D_TDSHADOWDUMP"))
        {
            static bool sDumped;
            if (!sDumped)
            {
                sDumped = true;
                if (FILE* pFile = fopen(pDump, "wb"))
                {
                    fprintf(pFile, "P5\n%d %d\n255\n", farSize, farSize);
                    std::vector<unsigned char> row(static_cast<size_t>(farSize));
                    for (int y = 0; y < farSize; y++)
                    {
                        for (int x = 0; x < farSize; x++)
                        {
                            const float d = farDepth[static_cast<size_t>(y) * farSize + x];
                            const float clamped = d < 0.0f ? 0.0f : (d > 1.0f ? 1.0f : d);
                            row[static_cast<size_t>(x)] = static_cast<unsigned char>((1.0f - clamped) * 255.0f);
                        }
                        fwrite(&row[0], 1, row.size(), pFile);
                    }
                    fclose(pFile);
                    fprintf(stderr, "[render3d] top-down shadow map written to %s\n", pDump);
                }
            }
        }
    }
    const int atlasSize = LampShadowSize() * kLampShadowTilesX;
    if (sLampShadowCreated && !lampDepth.empty() &&
        lampDepth.size() == static_cast<size_t>(atlasSize) * static_cast<size_t>(atlasSize))
    {
        gl.glBindTexture(GL_TEXTURE_2D, sLampShadowTex);
        gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        // Normalised integers for the same reason as the sun's map above: GLES refuses a depth upload typed
        // GL_FLOAT (the lamps' shadows were missing in the classic view for that reason too).
        std::vector<unsigned int> lampBits(lampDepth.size());
        for (size_t i = 0; i < lampDepth.size(); i++)
        {
            const float d = lampDepth[i] < 0.0f ? 0.0f : (lampDepth[i] > 1.0f ? 1.0f : lampDepth[i]);
            lampBits[i] = static_cast<unsigned int>(d * 4294967295.0);
        }
        gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, atlasSize, atlasSize, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT,
                           &lampBits[0]);
        uploaded = true;
    }
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    // Turn 344: the average cost of the top-down shadow maps, logged once every 120 shots (a per-frame log line on a
    // piped stderr costs milliseconds on Windows, so the numbers only mean something averaged like this).
    {
        static double sShotMs;
        static double sUploadMs;
        static int sShots;
        sShotMs += (uploadStart - shotStart) * 1e-6;
        sUploadMs += (SDL_GetTicksNS() - uploadStart) * 1e-6;
        if (++sShots >= 120)
        {
            fprintf(stderr, "[render3d] top-down shadow maps: %d shots, avg shot %.2f ms, avg upload %.2f ms (mask %d)\n",
                    sShots, sShotMs / sShots, sUploadMs / sShots, mask);
            sShotMs = 0.0;
            sUploadMs = 0.0;
            sShots = 0;
        }
        if (dbg)
        {
            fprintf(stderr, "[render3d] top-down shadow maps %d: shot %.2f ms, upload %.2f ms\n", mask,
                    (uploadStart - shotStart) * 1e-6, (SDL_GetTicksNS() - uploadStart) * 1e-6);
        }
    }
    return uploaded;
#else
    (void)mask;
    return false;
#endif
}

void BeginModelCapture()
{
    // Turn 734: a new frame — its lamp walk starts with no slot captured and no mask in charge (BeginLampShadows
    // clears the same state; this covers a frame whose lamp loop does not run at all).
    sLampCapturedMask = 0;
    sLampCaptureMasked = false;
#if defined(REG2_VK3D)
    // vkmodels: called at the top of the 3D frame (before the shadow passes), so the capture holds the depth passes'
    // casters and the colour pass's draws of one frame.
    const bool pending = PortTestApi::VkModelsPending() || PortTestApi::VkReflectPending() ||
                         PortTestApi::VkPostPending() || VulkanFramePath();
    if (pending && !PortVkModels::Capturing())
    {
        PortVkModels::SetCapture(true);
        PortVkModels::BeginFrame();
    }
    else if (!pending)
    {
        // No shot this frame: the previous capture's reflection frame must not leak into a later vkworld shot.
        PortVkModels::SetCapture(false);
        PortVkModels::ClearReflectionFrame();
    }
#endif
}

void PumpWorldShots()
{
    char path[1024];
    // vkworld: the Vulkan world pass with this frame's camera, sky and lighting.
    PortTestApi::TakeVkWorld(path, sizeof(path));
    if (path[0])
    {
#if defined(REG2_VK3D)
        PortVk3D::WorldParams vk;
        FillWorldParams(&vk);
        const bool ok = PortVk3D::WorldShot(vk, sWidth, sHeight, path);
        fprintf(stderr, "[vk3d] world %dx%d -> %s (%s)\n", sWidth, sHeight, path, ok ? "ok" : "failed");
        PortTestApi::VkWorldDone(ok, path);
#else
        PortTestApi::VkWorldDone(false, path);
#endif
    }
    // glworld: the GL 3D target right after the world draw (before the models, the post pass and the HUD).
    PortTestApi::TakeGlWorld(path, sizeof(path));
    if (path[0])
    {
        const bool ok = DumpWorldTarget(path);
        PortTestApi::GlWorldDone(ok, path);
    }
}

bool ModelCaptureArmed()
{
#if defined(REG2_VK3D)
    return PortVkModels::Capturing();
#else
    return false;
#endif
}

void CaptureReflectionFrame()
{
#if defined(REG2_VK3D)
    if (!PortVkModels::Capturing())
    {
        return;
    }
    float rows[kWorldFrameRows][4];
    GetWorldFrameValues(rows);
    std::vector<unsigned char> dyn;
    std::vector<unsigned char> lamp;
    DynLightTable(&dyn);
    LampSlotTable(&lamp);
    PortVkModels::SetReflectionFrame(rows, dyn, lamp);
#endif
}

#if defined(REG2_VK3D)
namespace
{
// The reflection pass's shot inputs from the frame the capture armed: the mirrored-camera rows and the reflection
// pass's own model/sprite lists, exactly what the GL reflection draw was given.
bool BuildReflectionParams(PortVk3D::WorldParams* pVk)
{
    if (!PortVkModels::HasReflectionFrame())
    {
        return false;
    }
    *pVk = PortVk3D::WorldParams();
    pVk->mSky = CurrentSkyParams();
    PortVkModels::GetReflectionFrame(pVk->mFrame, &pVk->mDynLights, &pVk->mLampSlots);
    // The captured rows already carry the mirrored camera and the reflection clip; the lamp-pass flag and the GL
    // debug views are cleared as in the colour shot.
    pVk->mFrame[15][3] = 0.0f;
    pVk->mFrame[19][3] = 0.0f; // the mirror is an 8-bit picture
    pVk->mFrame[22][0] = 0.0f;
    pVk->mFrame[22][1] = 0.0f;
    pVk->mFrame[22][2] = 0.0f;
    pVk->mFrame[22][3] = 0.0f;
    pVk->mWithModels = true;
    pVk->mReflectionMode = true;
    return true;
}

// Turn 342: the Vulkan shadow maps as PGMs (REG2_3D_VKSHADOWDUMP=<dir>, one file per map) — the same picture the GL
// depth passes' own dumps (REG2_3D_SHADOWSHOT, REG2_3D_LAMPSHADOWSHOT) hold, so the two can be compared texel for
// texel before the top-down view takes its shadow maps from Vulkan.
void WriteDepthPgm(const char* pPath, const std::vector<float>& depths)
{
    const size_t side = static_cast<size_t>(sqrt(static_cast<double>(depths.size())) + 0.5);
    if (!side || side * side != depths.size())
    {
        return;
    }
    FILE* pFile = fopen(pPath, "wb");
    if (!pFile)
    {
        return;
    }
    fprintf(pFile, "P5\n%u %u\n255\n", static_cast<unsigned int>(side), static_cast<unsigned int>(side));
    for (size_t i = 0; i < depths.size(); i++)
    {
        const float d = depths[i] < 0.0f ? 0.0f : (depths[i] > 1.0f ? 1.0f : depths[i]);
        const unsigned char v = static_cast<unsigned char>(d * 255.0f);
        fwrite(&v, 1, 1, pFile);
    }
    fclose(pFile);
    fprintf(stderr, "[vk3d] shadow map %s (%ux%u)\n", pPath, static_cast<unsigned int>(side),
            static_cast<unsigned int>(side));
}

void DumpVulkanShadowMaps(const char* pDir)
{
    PortVk3D::WorldParams shadow;
    FillWorldParams(&shadow);
    shadow.mShadowOnly = true;
    // Turn 657: with the frame's captured casters — a car or a body missing from the near map is a projection or a
    // capture bug, and the dump is where that shows.
    shadow.mWithModels = true;
    std::vector<float> farDepth;
    std::vector<float> nearDepth;
    std::vector<float> lampDepth;
    shadow.mpFarDepth = &farDepth;
    shadow.mpNearDepth = &nearDepth;
    shadow.mpLampDepth = &lampDepth;
    if (!PortVk3D::WorldShot(shadow, sWidth, sHeight, nullptr))
    {
        fprintf(stderr, "[vk3d] shadow-only shot failed\n");
        return;
    }
    char path[1024];
    snprintf(path, sizeof(path), "%s/vkfar.pgm", pDir);
    WriteDepthPgm(path, farDepth);
    snprintf(path, sizeof(path), "%s/vknear.pgm", pDir);
    WriteDepthPgm(path, nearDepth);
    snprintf(path, sizeof(path), "%s/vklamp.pgm", pDir);
    WriteDepthPgm(path, lampDepth);
}

// Turn 538: is the shared frame wanted (the Vulkan renderer's own hand-off)? On unless REG2_3D_VKSHARED=0.
bool SharedFrameWanted()
{
    static const bool sWanted = [] {
        const char* pSwitch = getenv("REG2_3D_VKSHARED");
        if (pSwitch && *pSwitch)
        {
            return atoi(pSwitch) != 0;
        }
#if defined(_WIN32)
        // Turn 1028: under Wine and Proton OpenGL takes the handle without an error and samples an empty picture: a
        // black world behind the HUD.
        const HMODULE ntdll = GetModuleHandleA("ntdll.dll");
        if (ntdll && ::GetProcAddress(ntdll, "wine_get_version"))
        {
            PortLog3D("[render3d] shared frame: off under Wine, frames come back by readback\n");
            return false;
        }
#endif
        if (!PortVk3D::SharesGlDevice())
        {
            PortLog3D("[render3d] shared frame: OpenGL runs on another GPU, frames come back by readback\n");
            return false;
        }
        return true;
    }();
    return sWanted;
}

// The Vulkan picture of this frame (V4): the world, the captured models and sprites, the water mirror and the post
// pass — what `vkpost` renders and what the per-frame path (REG2_3D_VULKANFRAME) composites into the GL frame.
bool RenderFullFrame(const char* pPngPath, std::vector<unsigned char>* pPixels)
{
    const auto rfStart = std::chrono::steady_clock::now();
    PortVk3D::WorldParams vk;
    FillWorldParams(&vk);
    const auto rfParams = std::chrono::steady_clock::now();
    vk.mWithModels = true;
    // Turn 321: the per-frame picture goes into the shared frame when the backend can export one (the GL composite
    // imports it); the backend falls back to the readback on its own when it cannot, and this stays off when GL has
    // shown it cannot import one.
    // Turn 538: the Vulkan renderer now tries its own hand-off first — the frame never comes back through the CPU
    // when the display can take the dma-buf (turn 538 added the EGL route for Linux). Where the import is refused the
    // first frame logs why, sets sVkSharedBlocked and every frame after comes back by the readback as before (the
    // readback stays the OpenGL renderer's path and the Vulkan fallback); REG2_3D_VKSHARED=0 switches the attempt
    // off, =1 kept as an alias of the default.
    vk.mSharedFrame = !(pPngPath && *pPngPath) && !sVkSharedBlocked && SharedFrameWanted();
    // Turn 914: the frame picture is pipelined — the shot is submitted and the CPU does not wait for the GPU; the
    // next frame's composite waits before it samples the shared image (PortVk3D::WaitDeferredShot), so the GPU
    // renders while the CPU finishes this frame and captures the next one. REG2_3D_VKPIPELINE=0 keeps the old
    // same-frame wait (the A/B switch).
    static const bool sPipeline = [] {
        const char* pSwitch = getenv("REG2_3D_VKPIPELINE");
        return !(pSwitch && *pSwitch && atoi(pSwitch) == 0);
    }();
    // PLAN-VR: an eye's picture stays on the device, so it waits for nothing either. Both eyes look into the mirror that the
    // first one's shot drew, as they do on OpenGL.
    const bool eyeShot = sEyeImage && !(pPngPath && *pPngPath);
    static bool sEyesMirror;
    if (eyeShot)
    {
        vk.mSharedFrame = false;
        vk.mEyeImage = sEyeImage;
        vk.mMirrorImage = sEyeMirror;
        vk.mEye = sEyeOfImage + 1;
        vk.mEyeBlur = sEyeBlur;
        if (sEyeParted) // its rows are counted from the bottom, the picture's from the top
        {
            const float part[4] = {sEyePart[0], 1.0f - sEyePart[3], sEyePart[2], 1.0f - sEyePart[1]};
            memcpy(vk.mEyePart, part, sizeof(part));
        }
        pPixels = nullptr;
    }
    const bool secondEye = eyeShot && sEyeOfImage > 0;
    if (secondEye && !sEyesMirror)
    {
        vk.mWithReflection = false;
        vk.mFrame[14][3] = 0.0f;
    }
    vk.mDeferWait = (vk.mSharedFrame || eyeShot) && sPipeline;
    vk.mInFrame = !(pPngPath && *pPngPath);
    if (vk.mInFrame)
    {
        sVkLane = PortVk3D::BeginFrame(sVkAhead && vk.mDeferWait && !eyeShot);
    }
    if (vk.mWithReflection && !secondEye)
    {
        PortVk3D::WorldParams refl;
        const int rw = sWidth / 2 > 0 ? sWidth / 2 : 1;
        const int rh = sHeight / 2 > 0 ? sHeight / 2 : 1;
        // Turn 479: the mirror shot is submitted and not waited on — the GPU draws it while the colour shot is
        // recorded, and the colour shot's own wait covers both (one GPU round trip a frame instead of two).
        const bool reflBuilt = BuildReflectionParams(&refl);
        refl.mDeferWait = true;
        refl.mInFrame = vk.mInFrame;
        if (!(reflBuilt && PortVk3D::WorldShot(refl, rw, rh, nullptr)))
        {
            vk.mWithReflection = false;
            vk.mFrame[14][3] = 0.0f;
        }
    }
    sEyesMirror = vk.mWithReflection;
    const auto rfRefl = std::chrono::steady_clock::now();
    GetPostFrameValues(vk.mPost.mRows);
    // From above the pass is there for FXAA alone, or (turn 921) for the heat shimmer over a fire: row 15.y is the
    // heat source count.
    // Turn 1130: and as on OpenGL not at all where the tier leaves the pass out (REG2_3D_POST=0): the integrated GPUs paid
    // for a full pass that their setting had switched off.
    vk.mWithPost = PostEnabled() && (!TopDownFrame() || vk.mPost.mRows[14][1] > 0.0f || vk.mPost.mRows[15][1] > 0.0f ||
                                     vk.mPost.mRows[24][0] > 0.0f || vk.mPost.mRows[26][0] > 0.0f);
    vk.mWithTaa = sTaaFrame && !eyeShot;
    if (vk.mWithTaa)
    {
        if (!vk.mWithPost)
        {
            // The pass brings the picture into the frame here; the effects the tier left out stay out.
            float(*pPost)[4] = vk.mPost.mRows;
            pPost[1][1] = pPost[1][2] = pPost[3][3] = pPost[14][0] = pPost[14][3] = 0.0f;
            vk.mWithPost = true;
        }
        TaaValues(vk.mTaa, true);
        vk.mPost.mRows[14][1] = 0.0f; // no FXAA over it
        vk.mPost.mRows[15][3] = 1.0f;
        vk.mOutWidth = sFrameWidth;
        vk.mOutHeight = sFrameHeight;
        sVkOutW = sFrameWidth;
        sVkOutH = sFrameHeight;
    }
    else
    {
        sVkOutW = sWidth;
        sVkOutH = sHeight;
    }
    vk.mWithGather = GatherValues(vk.mGather);
    if (vk.mWithGather)
    {
        // The sun's rays are the gather's (shader/gather.glsl GatherSunRays) and not the post pass's then.
        float(*pPost)[4] = vk.mPost.mRows;
        vk.mGather[3][0] = pPost[2][0];
        vk.mGather[3][1] = pPost[2][1];
        vk.mGather[3][2] = pPost[1][2] * pPost[2][2] * pPost[15][0] * 1.35f;
        vk.mGather[3][3] = EnvStrength("REG2_3D_GATHERLITE", 0.0f); // fewer taps on a slow GPU (device_tier.cpp)
        pPost[1][2] = 0.0f;
    }
    vk.mHdr = vk.mWithPost && vk.mFrame[19][3] > 0.5f;
    vk.mPathTracing = PortOptions3D::PathTracing() && PortLighting::Modern();
    if (!vk.mHdr) { vk.mFrame[19][3] = 0.0f; }
    vk.mPost.mRows[24][3] = vk.mHdr ? 1.0f : 0.0f;
    // Ahead of the history the gather's edges stand still; REG2_3D_GATHERVIEW is the post pass's.
    vk.mTaaJoin = vk.mWithTaa && vk.mWithGather && vk.mPost.mRows[24][0] < 1.5f;
    if (vk.mTaaJoin)
    {
        vk.mPost.mRows[24][0] = 0.0f;
    }
    const bool ok = PortVk3D::WorldShot(vk, sWidth, sHeight, pPngPath, pPixels);
    // Turn 689: the frame render split — the world params, the mirror shot (which carries the frame's shadow passes)
    // and the colour shot — under the same switch as the shots' own lines (every 30th frame).
    if (getenv("REG2_3D_VULKANFRAMEDBG"))
    {
        const auto rfEnd = std::chrono::steady_clock::now();
        auto ms = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
            return std::chrono::duration<double, std::milli>(b - a).count();
        };
        static int sRfN;
        if ((sRfN++ % 30) == 0)
        {
            fprintf(stderr, "[vk3d] frame build: params %.2f, reflection %.2f, colour %.2f ms (total %.2f)\n",
                    ms(rfStart, rfParams), ms(rfParams, rfRefl), ms(rfRefl, rfEnd), ms(rfStart, rfEnd));
        }
    }
    if (const char* pDump = getenv("REG2_3D_VKSHADOWDUMP"))
    {
        static bool sDumped;
        if (!sDumped)
        {
            sDumped = true;
            DumpVulkanShadowMaps(pDump);
        }
    }
    return ok;
}
} // namespace
#endif

void PumpModelShots()
{
#if defined(REG2_VK3D)
    PortVkModels::SetCapture(false);
#endif
    char path[1024];
    PortTestApi::TakeVkModels(path, sizeof(path));
    if (path[0])
    {
#if defined(REG2_VK3D)
        // vkmodels: the Vulkan world + model pass over the draws captured in this frame's model draw loop.
        PortVk3D::WorldParams vk;
        FillWorldParams(&vk);
        vk.mWithModels = true;
        // V4 part 0: the water mirror the colour pass samples — rendered first when the GL reflection pass was
        // captured this frame, half the frame as the GL FBO it replaces.
        if (vk.mWithReflection)
        {
            PortVk3D::WorldParams refl;
            const int rw = sWidth / 2 > 0 ? sWidth / 2 : 1;
            const int rh = sHeight / 2 > 0 ? sHeight / 2 : 1;
            const bool reflOk = BuildReflectionParams(&refl) && PortVk3D::WorldShot(refl, rw, rh, nullptr);
            fprintf(stderr, "[vk3d] reflection target %dx%d, %d model / %d sprite draws (%s)\n", rw, rh,
                    PortVkModels::ReflectDrawCount(), PortVkModels::ReflectSpriteDrawCount(),
                    reflOk ? "ok" : "failed");
            if (!reflOk)
            {
                vk.mWithReflection = false;
                vk.mFrame[14][3] = 0.0f;
            }
        }
        const bool ok = PortVk3D::WorldShot(vk, sWidth, sHeight, path);
        fprintf(stderr, "[vk3d] models %d draws %dx%d -> %s (%s)\n", PortVkModels::DrawCount(), sWidth, sHeight,
                path, ok ? "ok" : "failed");
        if (getenv("REG2_3D_MODELSHOTDBG"))
        {
            // What the capture held: the draws, the screenshots' texture table and the first skinned draw's bones
            // (the default of a rigid mesh is 0; a skinned body must carry its own joint matrices).
            int skinned = 0;
            for (int d = 0; d < PortVkModels::DrawCount(); d++)
            {
                const PortVkModels::Draw* pDraw = PortVkModels::GetDraw(d);
                if (pDraw && pDraw->mRows[2][3] > 0.5f)
                {
                    skinned++;
                }
            }
            fprintf(stderr, "[vk3d] model capture: %d colour draws (%d skinned, %d bone blocks), %d caster models, "
                            "%d colour / %d caster sprites, %d textures\n",
                    PortVkModels::DrawCount(), skinned, PortVkModels::DrawBoneCount(),
                    PortVkModels::CasterDrawCount(), PortVkModels::SpriteDrawCount(),
                    PortVkModels::CasterSpriteDrawCount(), PortVkModels::TextureCount());
        }
        PortTestApi::VkModelsDone(ok, path);
#else
        PortTestApi::VkModelsDone(false, path);
#endif
    }
    // glmodels: the GL 3D target right after the model draw (before the post pass and the HUD).
    PortTestApi::TakeGlModels(path, sizeof(path));
    if (path[0])
    {
        const bool ok = DumpWorldTarget(path);
        PortTestApi::GlModelsDone(ok, path);
    }
    // vkpost: the Vulkan world + models + post pass (V4), compared with the GL post picture (glpost).
    PortTestApi::TakeVkPost(path, sizeof(path));
    if (path[0])
    {
#if defined(REG2_VK3D)
        const bool ok = RenderFullFrame(path, nullptr);
        fprintf(stderr, "[vk3d] post %dx%d -> %s (%s)\n", sWidth, sHeight, path, ok ? "ok" : "failed");
        PortTestApi::VkPostDone(ok, path);
#else
        PortTestApi::VkPostDone(false, path);
#endif
    }
    // vkreflect: the water mirror target rendered by Vulkan from the captured reflection pass (the GL reference is
    // REG2_3D_REFLECTIONSHOT).
    PortTestApi::TakeVkReflect(path, sizeof(path));
    if (path[0])
    {
#if defined(REG2_VK3D)
        PortVk3D::WorldParams vk;
        if (BuildReflectionParams(&vk))
        {
            const int rw = sWidth / 2 > 0 ? sWidth / 2 : 1;
            const int rh = sHeight / 2 > 0 ? sHeight / 2 : 1;
            const bool ok = PortVk3D::WorldShot(vk, rw, rh, path);
            fprintf(stderr, "[vk3d] reflection %dx%d, %d model / %d sprite draws -> %s (%s)\n", rw, rh,
                    PortVkModels::ReflectDrawCount(), PortVkModels::ReflectSpriteDrawCount(), path,
                    ok ? "ok" : "failed");
            PortTestApi::VkReflectDone(ok, path);
        }
        else
        {
            fprintf(stderr, "[vk3d] vkreflect: no reflection pass was captured this frame\n");
            PortTestApi::VkReflectDone(false, path);
        }
#else
        PortTestApi::VkReflectDone(false, path);
#endif
    }
    // V4's per-frame picture (REG2_3D_VULKANFRAME=1): the shot `vkpost` renders, kept for CompositeVulkanFrame to
    // draw into the game's target in place of the GL 3D one.
    if (sVkAhead)
    {
        sVkShown = {sVkFrameValid, sVkFrameShared, sVkOutW, sVkOutH, sVkLane, sVkFrameNs};
    }
    sVkFrameValid = false;
#if defined(REG2_VK3D)
    if (VulkanFramePath())
    {
        // Turn 476: the readback vector keeps its size and allocation between frames (the shot resizes it in place),
        // so no zero fill and no 14.7 MB reallocation a frame. sVkFrameValid guards what is drawn.
        sVkFrameShared = false;
        const bool ok = RenderFullFrame(nullptr, &sVkFramePixels);
        // The shared frame (turn 318) leaves the pixels on the GPU: valid when the backend exported it for this size.
        sVkFrameShared = ok && PortVk3D::SharedFrameWritten();
        sVkFrameValid = ok && (sVkFrameShared || sEyeImage ||
                               sVkFramePixels.size() == static_cast<size_t>(sVkOutW) * static_cast<size_t>(sVkOutH) * 4);
        sEyeImageDrawn = sVkFrameValid && sEyeImage;
        // Turn 914: when the picture was submitted (the composite of the next frame's staleness guard).
        sVkFrameNs = SDL_GetTicksNS();
        // A failed shot hands the next frame back to the GL 3D passes instead of leaving the picture without a 3D
        // view (VulkanOnly reads this frame's result on the next frame).
        sVkFrameLastOk = sVkFrameValid;
        // Turn 1028: every try uploads the world and builds the pipelines anew, so a backend that keeps failing (no
        // memory, a lost device) held the game at a few frames a second behind OpenGL's picture.
        static int sFailures;
        sFailures = sVkFrameValid ? 0 : sFailures + 1;
        if (sFailures >= 5)
        {
            sFailures = 0;
            PortLog3D("[render3d] the Vulkan renderer keeps failing: OpenGL from here on\n");
            PortOptions3D::VulkanFailed();
            sVkFrameLastOk = false;
            if (!PortVR::HoldsVulkan()) // the headset's session ends first, then it stops the renderer itself
            {
                PortVk3D::Shutdown();
            }
        }
        if (getenv("REG2_3D_VULKANFRAMEDBG"))
        {
            fprintf(stderr, "[vk3d] frame %dx%d -> %s\n", sWidth, sHeight, sVkFrameValid ? "ok" : "failed");
        }
        sVkFrameValid = sVkFrameValid && !sEyeImage; // an eye's picture is not for the window
        if (VulkanOnly())
        {
            TaaEnd();
        }
    }
    else
    {
        // Turn 353: RENDERER is OPENGL — switching it back to VULKAN starts with the GL passes drawn under the first
        // Vulkan frame (VulkanOnly reads sVkFrameLastOk) instead of a stale answer from before the switch.
        sVkFrameLastOk = false;
    }
#endif
}

#if defined(REG2_VK3D)
// Turn 321: the GL texture that samples the Vulkan backend's shared frame. The exported file descriptor is imported
// once per (fd, size) as a memory object (GL_EXT_memory_object_fd) and a 2D texture is put on that memory with
// glTextureStorageMem2DEXT, so the finished picture is sampled where Vulkan wrote it — no readback, no 14.7 MB
// upload. 0 when GL lacks the extension, the import fails, or the backend has no shared frame for this size; the
// composite then falls back to the readback upload.
struct SharedTexture // one for each of the two pictures (turn 1217)
{
    GLuint mTex, mMem;
    int mFd = -1;
    void* mHandle;
    int mW, mH;
    void* mEglImage;
};
SharedTexture sVkShared[2];
// The next shared pictures are new ones, though their descriptors may have the same numbers.
void ForgetSharedFrames() { sVkShared[0].mW = sVkShared[1].mW = 0; }
#if defined(__linux__)
// Turn 538: the shared frame through an EGLImage. On this machine's EGL/GLES context GL_EXT_memory_object_fd imported
// the dma-buf without a GL error but the texture sampled empty (turns 318/321); the EGL route hands the dma-buf to
// EGL with its own pitch, offset and modifier (DRM_FORMAT_MOD_LINEAR — the image is VK_IMAGE_TILING_LINEAR) and
// makes it the texture's storage with glEGLImageTargetTexture2DOES.
typedef void* (*EglCreateImageKhronosFn)(void*, void*, unsigned int, void*, const int*);
typedef unsigned int (*EglDestroyImageKhronosFn)(void*, void*);
typedef void* (*EglGetCurrentDisplayFn)(void);
typedef void* (*EglGetCurrentContextFn)(void);
typedef void (*EglImageTargetTexture2DOesFn)(unsigned int, void*);
typedef const char* (*EglQueryStringFn)(void*, int);
typedef int (*EglGetErrorFn)(void);

EglDestroyImageKhronosFn sVkEglDestroyImage;

unsigned int SharedFrameTextureEgl(SharedTexture& tex, int w, int h, const PortVk3D::SharedFrame* pFrame)
{
    static EglCreateImageKhronosFn sCreateImageKhr;
    static EglGetCurrentDisplayFn sGetCurrentDisplay;
    static EglGetCurrentContextFn sGetCurrentContext;
    static EglImageTargetTexture2DOesFn sEglImageTargetTexture2D;
    static EglQueryStringFn sQueryString;
    static EglGetErrorFn sGetError;
    static bool sProbed;
    static bool sUsable;
    static bool sHaveModifiers;
    if (!sProbed)
    {
        sProbed = true;
        // Not SDL_GL_GetProcAddress: with GLX (an X11 session) it hands out a stub for any name, and there is no EGL.
        sQueryString = reinterpret_cast<EglQueryStringFn>(SDL_EGL_GetProcAddress("eglQueryString"));
        sGetError = reinterpret_cast<EglGetErrorFn>(SDL_EGL_GetProcAddress("eglGetError"));
        sCreateImageKhr = reinterpret_cast<EglCreateImageKhronosFn>(SDL_EGL_GetProcAddress("eglCreateImageKHR"));
        sVkEglDestroyImage = reinterpret_cast<EglDestroyImageKhronosFn>(SDL_EGL_GetProcAddress("eglDestroyImageKHR"));
        sGetCurrentDisplay = reinterpret_cast<EglGetCurrentDisplayFn>(SDL_EGL_GetProcAddress("eglGetCurrentDisplay"));
        sGetCurrentContext = reinterpret_cast<EglGetCurrentContextFn>(SDL_EGL_GetProcAddress("eglGetCurrentContext"));
        sEglImageTargetTexture2D =
            reinterpret_cast<EglImageTargetTexture2DOesFn>(SDL_GL_GetProcAddress("glEGLImageTargetTexture2DOES"));
        sUsable = sCreateImageKhr && sVkEglDestroyImage && sGetCurrentDisplay && sGetCurrentContext &&
                  sEglImageTargetTexture2D && sGetCurrentDisplay() && sGetCurrentContext();
        const char* pEglExt = (sQueryString && sGetCurrentDisplay) ? sQueryString(sGetCurrentDisplay(), 0x3055) : nullptr;
        sHaveModifiers = pEglExt && strstr(pEglExt, "EGL_EXT_image_dma_buf_import_modifiers");
        PortLog3D(
                "[render3d] shared frame: EGL dma-buf import %s (eglCreateImageKHR %s, glEGLImageTargetTexture2DOES "
                "%s, GL_OES_EGL_image %s, EGL_EXT_image_dma_buf_import %s, modifiers %s)\n",
                sUsable ? "usable" : "not available", sCreateImageKhr ? "yes" : "no",
                sEglImageTargetTexture2D ? "yes" : "no",
                SDL_GL_ExtensionSupported("GL_OES_EGL_image") ? "yes" : "no",
                pEglExt && strstr(pEglExt, "EGL_EXT_image_dma_buf_import") ? "yes" : "no", sHaveModifiers ? "yes" : "no");
    }
    if (!sUsable || !pFrame || pFrame->mFd < 0 || pFrame->mPitch == 0)
    {
        sVkSharedBlocked = true; // no memory object either: on Mesa its texture stays empty without a GL error
        return 0;
    }
    const GLFuncs& gl = Funcs();
    if (tex.mTex)
    {
        gl.glDeleteTextures(1, &tex.mTex);
        tex.mTex = 0;
    }
    if (tex.mEglImage)
    {
        sVkEglDestroyImage(sGetCurrentDisplay(), tex.mEglImage);
        tex.mEglImage = nullptr;
    }
    const int fd = pFrame->mFd; // EGL never takes it over, the backend closes it
    // EGL_LINUX_DMA_BUF_EXT 0x3270, EGL_LINUX_DRM_FOURCC_EXT 0x3271, EGL_DMA_BUF_PLANE0_FD/OFFSET/PITCH 0x3272..0x3274,
    // EGL_DMA_BUF_PLANE0_MODIFIER_LO/HI 0x3443/0x3444, EGL_WIDTH 0x3057, EGL_HEIGHT 0x3056, EGL_NONE 0x3038;
    // DRM_FORMAT_ABGR8888 = 0x34324241 (bytes R,G,B,A = VK_FORMAT_R8G8B8A8_UNORM), modifier 0 = DRM_FORMAT_MOD_LINEAR.
    // The modifier pair (EGL_DMA_BUF_PLANE0_MODIFIER_LO/HI_EXT, 0 = DRM_FORMAT_MOD_LINEAR) only when the display has
    // EGL_EXT_image_dma_buf_import_modifiers — an unknown attribute makes eglCreateImageKHR fail outright.
    const int attribsWithModifier[] = {0x3057, w, 0x3056, h, 0x3271, 0x34324241, 0x3272, fd, 0x3273,
                                       static_cast<int>(pFrame->mOffset), 0x3274, static_cast<int>(pFrame->mPitch),
                                       0x3443, 0, 0x3444, 0, 0x3038};
    const int attribsPlain[] = {0x3057, w, 0x3056, h, 0x3271, 0x34324241, 0x3272, fd, 0x3273,
                                static_cast<int>(pFrame->mOffset), 0x3274, static_cast<int>(pFrame->mPitch), 0x3038};
    // Turn 654: EGL_LINUX_DMA_BUF_EXT takes EGL_NO_CONTEXT — Mesa answered EGL_BAD_PARAMETER (0x300c) to the
    // current context that was passed here, so the import had never worked on this machine and every frame went
    // back through the readback (1.2 ms) and the upload.
    void* pImage = sCreateImageKhr(sGetCurrentDisplay(), nullptr, 0x3270, nullptr,
                                   sHaveModifiers ? attribsWithModifier : attribsPlain);
    if (!pImage && sHaveModifiers)
    {
        const int errWith = sGetError ? sGetError() : 0;
        pImage = sCreateImageKhr(sGetCurrentDisplay(), nullptr, 0x3270, nullptr, attribsPlain);
        fprintf(stderr, "[render3d] shared frame: eglCreateImageKHR with the linear modifier failed (0x%x), plain %s\n",
                errWith, pImage ? "worked" : "failed too");
    }
    if (!pImage)
    {
        const int err = sGetError ? sGetError() : 0;
        fprintf(stderr, "[render3d] shared frame: eglCreateImageKHR(EGL_LINUX_DMA_BUF_EXT) refused the fd (0x%x), the "
                        "readback stays\n",
                err);
        sVkSharedBlocked = true;
        return 0;
    }
    while (gl.glGetError() != GL_NO_ERROR)
    {
    }
    gl.glGenTextures(1, &tex.mTex);
    gl.glBindTexture(GL_TEXTURE_2D, tex.mTex);
    sEglImageTargetTexture2D(GL_TEXTURE_2D, pImage);
    const GLenum err = gl.glGetError();
    if (err != GL_NO_ERROR)
    {
        fprintf(stderr, "[render3d] shared frame: glEGLImageTargetTexture2DOES failed (0x%x), the readback stays\n",
                (unsigned int)err);
        gl.glDeleteTextures(1, &tex.mTex);
        tex.mTex = 0;
        sVkEglDestroyImage(sGetCurrentDisplay(), pImage);
        sVkSharedBlocked = true;
        return 0;
    }
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    tex.mEglImage = pImage;
    tex.mW = w;
    tex.mH = h;
    fprintf(stderr,
            "[render3d] shared frame: %dx%d sampled straight from Vulkan through an EGL image (pitch %llu, offset %llu, "
            "fd %d)\n",
            w, h, pFrame->mPitch, pFrame->mOffset, pFrame->mFd);
    return tex.mTex;
}
#endif
unsigned int SharedFrameTexture(int lane, int w, int h)
{
#if defined(__linux__) || defined(_WIN32)
    // The EXT_external_objects entry points and the handle types are not in glcorearb.h, so they are declared and
    // loaded here (SDL's loader) rather than added to the renderer's GL table. Turn 334: on Windows the backend
    // exports an opaque HANDLE and GL imports it with GL_EXT_memory_object_win32 (AMD's WGL 3.3 has it); on Linux the
    // exported fd goes through GL_EXT_memory_object_fd.
    typedef void (*CreateMemoryObjectsFn)(GLsizei, GLuint*);
    typedef void (*TextureStorageMem2DFn)(GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLuint, GLuint64);
    typedef void (*DeleteMemoryObjectsFn)(GLsizei, const GLuint*);
    typedef void (*MemoryObjectParameterivFn)(GLuint, GLenum, const GLint*);
#if defined(_WIN32)
    typedef void (*ImportMemoryWin32HandleFn)(GLuint, GLuint64, GLenum, void*);
    const GLenum kHandleTypeOpaqueWin32 = 0x9587;  // GL_HANDLE_TYPE_OPAQUE_WIN32_EXT
    static ImportMemoryWin32HandleFn sImportMemoryWin32Handle;
#else
    typedef void (*ImportMemoryFdFn)(GLuint, GLuint64, GLuint, GLint);
    const GLenum kHandleTypeOpaqueFd = 0x9586;  // GL_HANDLE_TYPE_OPAQUE_FD_EXT
    static ImportMemoryFdFn sImportMemoryFd;
#endif
    // Turn 334: the Vulkan image is linear-tiled and its allocation dedicated (VkMemoryDedicatedAllocateInfo), which
    // is what the texture must be told before its storage comes from the memory object.
    const GLenum kTextureTilingExt = 0x9580;          // GL_TEXTURE_TILING_EXT
    const GLenum kDedicatedMemoryObjectExt = 0x9581;  // GL_DEDICATED_MEMORY_OBJECT_EXT
    const GLint kLinearTilingExt = 0x9585;            // GL_LINEAR_TILING_EXT
    static bool sProbed;
    static CreateMemoryObjectsFn sCreateMemoryObjects;
    static TextureStorageMem2DFn sTextureStorageMem2D;
    static DeleteMemoryObjectsFn sDeleteMemoryObjects;
    static MemoryObjectParameterivFn sMemoryObjectParameteriv;
    if (!sProbed)
    {
        sProbed = true;
        const bool haveImport =
            SDL_GL_ExtensionSupported("GL_EXT_memory_object") &&
#if defined(_WIN32)
            SDL_GL_ExtensionSupported("GL_EXT_memory_object_win32");
#else
            SDL_GL_ExtensionSupported("GL_EXT_memory_object_fd");
#endif
        if (haveImport)
        {
            sCreateMemoryObjects =
                reinterpret_cast<CreateMemoryObjectsFn>(SDL_GL_GetProcAddress("glCreateMemoryObjectsEXT"));
#if defined(_WIN32)
            sImportMemoryWin32Handle =
                reinterpret_cast<ImportMemoryWin32HandleFn>(SDL_GL_GetProcAddress("glImportMemoryWin32HandleEXT"));
#else
            sImportMemoryFd = reinterpret_cast<ImportMemoryFdFn>(SDL_GL_GetProcAddress("glImportMemoryFdEXT"));
#endif
            sTextureStorageMem2D =
                reinterpret_cast<TextureStorageMem2DFn>(SDL_GL_GetProcAddress("glTextureStorageMem2DEXT"));
            sDeleteMemoryObjects =
                reinterpret_cast<DeleteMemoryObjectsFn>(SDL_GL_GetProcAddress("glDeleteMemoryObjectsEXT"));
            sMemoryObjectParameteriv = reinterpret_cast<MemoryObjectParameterivFn>(
                SDL_GL_GetProcAddress("glMemoryObjectParameterivEXT"));
        }
        if (!sCreateMemoryObjects || !sTextureStorageMem2D || !sMemoryObjectParameteriv ||
#if defined(_WIN32)
            !sImportMemoryWin32Handle
#else
            !sImportMemoryFd
#endif
        )
        {
            fprintf(stderr, "[render3d] shared frame: GL_EXT_memory_object%s not available, frames come back by "
                            "readback\n",
#if defined(_WIN32)
                    "_win32"
#else
                    "_fd"
#endif
            );
            sVkSharedBlocked = true;
            return 0;
        }
    }
    if (!sCreateMemoryObjects)
    {
        return 0;
    }
    const PortVk3D::SharedFrame* pFrame = PortVk3D::SharedFrameFor(lane, w, h);
    SharedTexture& tex = sVkShared[lane & 1];
#if defined(_WIN32)
    if (!pFrame || !pFrame->mHandle)
    {
        return 0;
    }
    if (tex.mTex && tex.mHandle == pFrame->mHandle && tex.mW == w && tex.mH == h)
    {
        return tex.mTex;
    }
#else
    if (!pFrame)
    {
        return 0;
    }
    if (tex.mTex && tex.mFd == pFrame->mFd && tex.mW == w && tex.mH == h)
    {
        return tex.mTex;
    }
    // Turn 538: the EGL route first (the memory-object import below came out empty on this GLES context).
    if (const unsigned int eglTex = SharedFrameTextureEgl(tex, w, h, pFrame))
    {
        tex.mFd = pFrame->mFd;
        tex.mHandle = nullptr;
        return eglTex;
    }
    if (sVkSharedBlocked)
    {
        return 0;
    }
#endif
    const GLFuncs& gl = Funcs();
    if (tex.mTex)
    {
        gl.glDeleteTextures(1, &tex.mTex);
        tex.mTex = 0;
    }
    if (tex.mMem)
    {
        sDeleteMemoryObjects(1, &tex.mMem);
        tex.mMem = 0;
    }
    // GL takes ownership of the handle it is given (closing it on delete), so it imports a duplicate and the backend
    // keeps its own.
#if defined(_WIN32)
    HANDLE dupHandle = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), static_cast<HANDLE>(pFrame->mHandle), GetCurrentProcess(), &dupHandle, 0,
                         FALSE, DUPLICATE_SAME_ACCESS))
    {
        return 0;
    }
#else
    const int fd = dup(pFrame->mFd);
    if (fd < 0)
    {
        return 0;
    }
#endif
    // Errors left by earlier passes would make the calls below look like failures, so the queue starts clean.
    while (gl.glGetError() != GL_NO_ERROR)
    {
    }
    sCreateMemoryObjects(1, &tex.mMem);
    // Turn 334: the allocation is dedicated (VkMemoryDedicatedAllocateInfo) — the flag is a property of the memory
    // object, set before the import (glMemoryObjectParameterivEXT; a texture parameter of that enum is not accepted).
    {
        const GLint dedicated = 1;
        sMemoryObjectParameteriv(tex.mMem, kDedicatedMemoryObjectExt, &dedicated);
    }
#if defined(_WIN32)
    sImportMemoryWin32Handle(tex.mMem, static_cast<GLuint64>(pFrame->mSize), kHandleTypeOpaqueWin32, dupHandle);
#else
    sImportMemoryFd(tex.mMem, static_cast<GLuint64>(pFrame->mSize), kHandleTypeOpaqueFd, fd);
#endif
    if (gl.glGetError() != GL_NO_ERROR)
    {
#if defined(_WIN32)
        fprintf(stderr, "[render3d] shared frame: glImportMemoryWin32HandleEXT failed, using the readback\n");
#else
        close(fd); // GL takes it over only when the import succeeds
        fprintf(stderr, "[render3d] shared frame: glImportMemoryFdEXT failed, using the readback\n");
#endif
        sDeleteMemoryObjects(1, &tex.mMem);
        tex.mMem = 0;
        sVkSharedBlocked = true;
        return 0;
    }
    gl.glGenTextures(1, &tex.mTex);
    gl.glBindTexture(GL_TEXTURE_2D, tex.mTex);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, kTextureTilingExt, kLinearTilingExt);
    const GLenum errTiling = gl.glGetError();
    const GLenum errDedicated = GL_NO_ERROR;
    sTextureStorageMem2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h, tex.mMem, 0);
    const GLenum errStorage = gl.glGetError();
    if (errStorage != GL_NO_ERROR)
    {
        typedef void (*GetTexParameterivFn)(GLenum, GLenum, GLint*);
        GetTexParameterivFn getTexParam =
            reinterpret_cast<GetTexParameterivFn>(SDL_GL_GetProcAddress("glGetTexParameteriv"));
        if (getTexParam)
        {
            GLint numTypes = 0;
            GLint types[2] = {0, 0};
            getTexParam(GL_TEXTURE_2D, 0x9582, &numTypes); // GL_NUM_TILING_TYPES_EXT
            getTexParam(GL_TEXTURE_2D, 0x9583, types);     // GL_TILING_TYPES_EXT
            fprintf(stderr, "[render3d] shared frame: tiling types %d (0x%x, 0x%x)\n", numTypes, types[0],
                    types[1]);
        }
    }
    {
        typedef void (*MemoryBarrierFn)(GLbitfield);
        MemoryBarrierFn memoryBarrier = reinterpret_cast<MemoryBarrierFn>(SDL_GL_GetProcAddress("glMemoryBarrier"));
        if (memoryBarrier)
        {
            memoryBarrier(0xFFFFFFFFu);  // GL_ALL_BARRIER_BITS: the memory was written by another API
        }
    }
    if (errTiling != GL_NO_ERROR || errDedicated != GL_NO_ERROR || errStorage != GL_NO_ERROR)
    {
        fprintf(stderr,
                "[render3d] shared frame: glTextureStorageMem2DEXT failed (tiling 0x%x, dedicated 0x%x, storage "
                "0x%x), using the readback\n",
                errTiling, errDedicated, errStorage);
        gl.glDeleteTextures(1, &tex.mTex);
        tex.mTex = 0;
        sDeleteMemoryObjects(1, &tex.mMem);
        tex.mMem = 0;
        sVkSharedBlocked = true;
        return 0;
    }
    tex.mFd = pFrame->mFd;
    tex.mHandle = pFrame->mHandle;
    tex.mW = w;
    tex.mH = h;
#if defined(_WIN32)
    fprintf(stderr, "[render3d] shared frame: %dx%d sampled straight from Vulkan (%llu bytes, handle %p)\n", w, h,
            pFrame->mSize, pFrame->mHandle);
#else
    fprintf(stderr, "[render3d] shared frame: %dx%d sampled straight from Vulkan (%llu bytes, fd %d)\n", w, h,
            pFrame->mSize, pFrame->mFd);
#endif
    return tex.mTex;
#else
    (void)w;
    (void)h;
    return 0;
#endif
}
#endif

bool ShotGoesFirst()
{
#if defined(REG2_VK3D)
    const char* pAhead = getenv("REG2_3D_VKAHEAD"); // 0: the order up to turn 1216
    const char* pPipeline = getenv("REG2_3D_VKPIPELINE");
    sVkAhead = sVkFrameValid && sVkFrameShared && !sVkSharedBlocked && !(pAhead && pAhead[0] == '0') &&
               !(pPipeline && pPipeline[0] == '0') && !getenv("REG2_3D_VKNODEFER") && !PortOptions3D::PathTracing();
#endif
    return sVkAhead;
}

void CompositeVulkanFrame(GLRenderer* pRenderer)
{
#if defined(REG2_VK3D)
    if (!sVkAhead)
    {
        sVkShown = {sVkFrameValid, sVkFrameShared, sVkOutW, sVkOutH, sVkLane, sVkFrameNs};
    }
    // Turn 914: the picture is the one the previous frame's shot submitted, and its GPU work may still be running —
    // wait for it here, before the shared image is sampled (and before the next shot re-records the command buffer).
    if (sVkAhead)
    {
        PortVk3D::WaitFrame(sVkShown.mLane);
        sVkAhead = false;
    }
    else
    {
        PortVk3D::WaitDeferredShot();
    }
    if (!sReady || !pRenderer || !sVkShown.mValid)
    {
        return;
    }
    // Turn 914: a picture that waited longer than a few frames (a view switch, a loading screen) is stale: drawing
    // it would flash the old view for a frame. The next shot submits a fresh one.
    if (sVkShown.mNs && SDL_GetTicksNS() - sVkShown.mNs > 200000000ull)
    {
        return;
    }
    // Turn 334: REG2_3D_GLEXT=1 prints the GL's renderer and the cross-API extensions the Vulkan shared frame could
    // use, once — the probe that says whether the hand-off has a GL side on this host.
    if (getenv("REG2_3D_GLEXT"))
    {
        static bool sProbed;
        if (!sProbed)
        {
            sProbed = true;
            const GLFuncs& glProbe = Funcs();
            const char* pVersion = glProbe.glGetString ? reinterpret_cast<const char*>(glProbe.glGetString(GL_VERSION)) : "";
            const char* pRenderer = glProbe.glGetString ? reinterpret_cast<const char*>(glProbe.glGetString(GL_RENDERER)) : "";
            fprintf(stderr, "[render3d] GL %s (%s)\n", pVersion ? pVersion : "?", pRenderer ? pRenderer : "?");
            static const char* const sNames[] = {"GL_EXT_memory_object", "GL_EXT_memory_object_fd",
                                                 "GL_EXT_memory_object_win32", "GL_EXT_semaphore",
                                                 "GL_EXT_semaphore_fd", "GL_EXT_semaphore_win32"};
            for (int n = 0; n < 6; n++)
            {
                fprintf(stderr, "[render3d] GL %s %s\n", sNames[n],
                        SDL_GL_ExtensionSupported(sNames[n]) ? "yes" : "no");
            }
        }
    }
    const GLFuncs& gl = Funcs();
    const int w = sVkShown.mW;
    const int h = sVkShown.mH;
    // Turn 321: the shared frame first — GL samples the texture the Vulkan picture was copied into.
    const unsigned int sharedTex = sVkShown.mShared ? SharedFrameTexture(sVkShown.mLane, w, h) : 0u;
    if (!sharedTex)
    {
        ForgetSharedFrames();
        if (sVkFramePixels.size() != static_cast<size_t>(w) * static_cast<size_t>(h) * 4)
        {
            // Turn 538: the shot put the picture into the shared frame and GL could not import it (SharedFrameTexture
            // set sVkSharedBlocked). Nothing to draw this frame: hand the next frame back to the GL passes so the
            // player does not look at two missing 3D frames.
            sVkFrameLastOk = false;
            return;
        }
        if (!sVkFrameTex)
        {
            gl.glGenTextures(1, &sVkFrameTex);
        }
        // Turn 531: the unit is named here — in Vulkan-only mode the model pass skips its GL calls, so the active
        // unit is not necessarily 0 when the composite runs, and a bind/upload on a foreign unit left the texture
        // empty (the whole 3D picture came out as the clear's sky).
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, sVkFrameTex);
        if (sVkFrameTexW != w || sVkFrameTexH != h)
        {
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            sVkFrameTexW = w;
            sVkFrameTexH = h;
        }
        // Turn 307: the readback is the GL picture row for row (the world vertex shader negates the clip Y), so the
        // upload goes straight from it and the present draw mirrors the quad (uFlipY +1) instead of a flipped copy of
        // the whole frame being built every frame (14.7 MB at 2560x1440).
        gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, &sVkFramePixels[0]);
    }
    // The frame the game draws into, drawn the way Compose draws the GL 3D target. The capture ahead of this may have
    // loaded a texture behind the renderer's back.
    pRenderer->InvalidateState();
    pRenderer->FlushPending();
    pRenderer->BindSceneTarget();
    gl.glViewport(static_cast<int>(sPresentX * static_cast<float>(sFrameWidth)), 0,
                  static_cast<int>(sPresentW * static_cast<float>(sFrameWidth)), sFrameHeight);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_CULL_FACE);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDisable(GL_BLEND);
    gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glUseProgram(sPresentProgram.mId);
    gl.glUniform1i(pImage, 0);
    // uFlipY +1: the quad carries the mirror, the rows are uploaded as they came back (see the upload above).
    gl.glUniform1f(pFlip, 1.0f);
    gl.glUniform2f(pTexel, 0.0f, 0.0f);
    gl.glUniform1f(pSharpen, 0.0f);
    SetViewVeil(pVeil, pVeilBlur, pVeilAspect);
    gl.glBindSampler(0, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, sharedTex ? sharedTex : sVkFrameTex);
    gl.glBindVertexArray(sVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(0);
    gl.glDepthMask(GL_TRUE);
    // Put the GL 3D target back on unit 0 so the next frame's passes find their own texture there.
    gl.glBindTexture(GL_TEXTURE_2D, sColourTex);
    pRenderer->SetClipRect(0.0f, 0.0f, static_cast<f32>(pRenderer->LogicalWidth()),
                           static_cast<f32>(pRenderer->LogicalHeight()));
    pRenderer->InvalidateState();
#endif
}

void SkipVulkanFrame()
{
#if defined(REG2_VK3D)
    PortVk3D::WaitDeferredShot();
    sVkFrameValid = false;
#endif
}

void CaptureNextEye()
{
#if defined(REG2_VK3D)
    if (VulkanFramePath())
    {
        PortVkModels::NextEye();
    }
#endif
}

void StopVulkan()
{
#if defined(REG2_VK3D)
    PortVk3D::Shutdown();
    sVkFrameValid = sVkFrameLastOk = false;
    ForgetSharedFrames();
#endif
}

void Shutdown()
{
    if (sGl && sDynLightBuffer)
    {
        sGl->glDeleteBuffers(1, &sDynLightBuffer);
    }
    if (sGl && sLampSlotBuffer)
    {
        sGl->glDeleteBuffers(1, &sLampSlotBuffer);
    }
    sDynLightBuffer = 0;
    sLampSlotBuffer = 0;
    sDynLightBufferBytes = 0;
    sLampSlotBufferBytes = 0;
    sDynTableValid = false;
    sLampTableValid = false;
    sReady = false;
    sReflectionPass = false;
    sReflectionAvailable = false;
    sVkFrameValid = false;
    sVkFrameLastOk = false;
    sVkFrameShared = false;
    sVkSharedBlocked = false;
    sVkFramePixels.clear();
    sRenderer = nullptr;
    sGl = nullptr;
}

void ContextLost()
{
    // The names are dropped, not deleted: a new context hands the same numbers out again.
    GLRenderer* pRenderer = sRenderer;
    sGl = nullptr;
    Shutdown();
    if (pRenderer)
    {
        SetRenderer(pRenderer); // the renderer and its function table outlive the context
    }
    sFbo = sColourTex = sDepthTex = 0;
    sSoftDepthTex = sSoftDepthFbo = 0;
    sWidth = sHeight = 0;
    sFrameWidth = sFrameHeight = 0;
    sShadowFbo = sShadowTex = 0;
    sNearShadowFbo = sNearShadowTex = 0;
    sLampShadowFbo = sLampShadowTex = 0;
    sShadowCreated = sNearShadowCreated = sLampShadowCreated = false;
    sShadowGl = sNearShadowGl = sLampShadowGl = false;
    sShadowSizeCreated = 0;
    sReflectionFbo = sReflectionTex = sReflectionDepth = 0;
    sReflectionCreated = false;
    sReflectionW = sReflectionH = 0;
    sVao = sSkyVao = 0;
    sPresentProgram = sPostProgram = sSkyProgram = sCloudProgram = sCloudMapProgram = sGatherProgram = sBlurProgram = sReduceProgram =
        PortShader::Program{0, false};
    for (GLuint& texture : sGatherTex)
    {
        texture = 0;
    }
    sGatherFbo[0] = sGatherFbo[1] = sGatherFbo[2] = 0;
    sTaaTex[0] = sTaaTex[1] = sTaaFbo[0] = sTaaFbo[1] = 0;
    sTaaW = sTaaH = 0;
    sJoinTex = sJoinFbo = 0;
    sJoinW = sJoinH = 0;
    sJoinProgram = PortShader::Program{0, false};
    sTaaProgram = PortShader::Program{0, false};
    sTaaTried = sTaaKept = sTaaGlRefused = false;
    sGatherW = sGatherH = 0;
    sGatherTried = sGatherReady = false;
    sCloudFbo = sCloudTex = sCloudMapFbo = sCloudMapTex = 0;
    sCloudW = sCloudH = 0;
    sCloudMapTried = sCloudMapReady = false;
    sPostDumpFbo = sPostDumpTex = 0;
    sVkFrameTex = 0;
    sVkFrameTexW = sVkFrameTexH = 0;
#if defined(REG2_VK3D)
    for (SharedTexture& tex : sVkShared) { tex.mTex = tex.mMem = 0; }
#endif
    sFailed = false;
    sHdrRefused = false;
}
} // namespace PortPass3D


namespace PortPass3D
{
Vec3 ShadowCentre()
{
    return sLightCentre;
}

float ShadowExtent()
{
    return ShadowExtentCells();
}

void SetShadowExtent(float cells)
{
    sExtentOverride = cells > 0.0f ? (cells < 8.0f ? 8.0f : cells) : 0.0f;
}

void SetStereoTarget(bool on)
{
    sStereoTarget = on;
}

void SetEyeFrame(bool on)
{
    sEyeFrame = on;
}

void SetTopDownFrame(bool on)
{
    sTopDownFrame = on;
}

bool TopDownFrame()
{
    return sTopDownFrame;
}
} // namespace PortPass3D

