// reG2-3D, PLAN-VR: the OpenXR session, its pictures and its controllers (see xr_session.hpp).
#if defined(REG2_VR)

#include "xr_session.hpp"
#include "xr_vulkan.hpp"

#include "gl_funcs.hpp"
#include "gl_renderer.hpp"
#include "options3d.hpp"
#include "vk3d.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <unknwn.h>
#define XR_USE_PLATFORM_WIN32
#else
// The few names of EGL that openxr_platform.h asks for: the context itself comes from SDL, so no EGL header is needed.
typedef void* EGLDisplay;
typedef void* EGLConfig;
typedef void* EGLContext;
typedef unsigned int EGLenum;
#define XR_USE_PLATFORM_EGL
#define XR_USE_GRAPHICS_API_OPENGL_ES
#endif
#define XR_USE_GRAPHICS_API_OPENGL
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <openxr/openxr_loader_negotiation.h>

#include <SDL3/SDL.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

void port_LogText(const char* text); // compat/src/log.cpp

namespace PortVR
{
namespace
{
// The loader's entry points, fetched by name: the binary has no link to the loader, so it starts without one.
#define REG2_XR_FUNCS(X)                                                                                               \
    X(xrEnumerateInstanceExtensionProperties)                                                                          \
    X(xrCreateInstance)                                                                                                \
    X(xrGetInstanceProperties)                                                                                         \
    X(xrGetSystem)                                                                                                     \
    X(xrEnumerateViewConfigurationViews)                                                                               \
    X(xrCreateSession)                                                                                                 \
    X(xrDestroySession)                                                                                                \
    X(xrCreateReferenceSpace)                                                                                          \
    X(xrEnumerateSwapchainFormats)                                                                                     \
    X(xrCreateSwapchain)                                                                                               \
    X(xrEnumerateSwapchainImages)                                                                                      \
    X(xrAcquireSwapchainImage)                                                                                         \
    X(xrWaitSwapchainImage)                                                                                            \
    X(xrReleaseSwapchainImage)                                                                                         \
    X(xrPollEvent)                                                                                                     \
    X(xrBeginSession)                                                                                                  \
    X(xrEndSession)                                                                                                    \
    X(xrWaitFrame)                                                                                                     \
    X(xrBeginFrame)                                                                                                    \
    X(xrEndFrame)                                                                                                      \
    X(xrLocateViews)                                                                                                   \
    X(xrStringToPath)                                                                                                  \
    X(xrCreateActionSet)                                                                                               \
    X(xrCreateAction)                                                                                                  \
    X(xrSuggestInteractionProfileBindings)                                                                             \
    X(xrGetCurrentInteractionProfile)                                                                                  \
    X(xrAttachSessionActionSets)                                                                                       \
    X(xrCreateActionSpace)                                                                                             \
    X(xrSyncActions)                                                                                                   \
    X(xrGetActionStateBoolean)                                                                                         \
    X(xrGetActionStateFloat)                                                                                           \
    X(xrGetActionStateVector2f)                                                                                        \
    X(xrLocateSpace)                                                                                                   \
    X(xrApplyHapticFeedback)
struct Loader
{
    PFN_xrGetInstanceProcAddr mGetProc = nullptr;
#define X(name) PFN_##name name = nullptr;
    REG2_XR_FUNCS(X)
#undef X
    PFN_xrGetOpenGLGraphicsRequirementsKHR xrGetOpenGLGraphicsRequirementsKHR = nullptr;
#if !defined(_WIN32)
    PFN_xrGetOpenGLESGraphicsRequirementsKHR xrGetOpenGLESGraphicsRequirementsKHR = nullptr;
#endif
};
Loader xr;

// One picture the headset takes: the runtime's swapchain, or in the fake run a texture of our own.
struct Chain
{
    XrSwapchain mHandle = XR_NULL_HANDLE;
    int mW = 0, mH = 0;
    bool mSrgb = false;
    std::vector<GLuint> mImages;
    std::vector<unsigned long long> mPictures; // an eye's, on the Vulkan renderer: its images (VkImage), and mImages is empty
    int mShared = -1; // the pictures are Vulkan's: the chain's number there, and mImages has the one texture that stands for them
    GLuint mLast = 0; // the image written this frame (the fake run's dump reads it)
};

enum
{
    kOff = -1,     // not asked for, or it failed: the game plays on its window
    kUntried = 0,
    kNoHeadset = 1, // the runtime answers but has no headset yet: asked again every few seconds
    kSession = 2,
    kFake = 3,
    kOtherRenderer = 4, // the runtime does not take the chosen RENDERER's pictures: asked again when that changes
};
int sState = kUntried;
bool sEs;                // the game's context is OpenGL ES
bool sVulkan;            // the session is the Vulkan renderer's (xr_vulkan.cpp), RENDERER: VULKAN
bool sEyeAcquired;       // BeginEye has taken a picture of the Vulkan chain
int sEyeDrawnW, sEyeDrawnH; // how much of an eye's picture was drawn
XrInstance sInstance = XR_NULL_HANDLE;
XrSystemId sSystem = XR_NULL_SYSTEM_ID;
XrSession sSession = XR_NULL_HANDLE;
XrSpace sSpace = XR_NULL_HANDLE;
bool sRunning;           // between xrBeginSession and xrEndSession
Chain sEyeChain[2], sQuadChain; // the HUD's layer and the flat screen share the last
int sEyeWant[2], sEyeMost[2];   // an eye's picture, width and height: what the headset recommends and what it takes

bool Offers(const char* pName);

// This frame.
bool sFrameBegun, sShouldRender, sEyesReady, sEyeSubmitted[2];
XrTime sDisplayTime;
XrView sViews[2];
float sPeriodMs; // the headset's own frame
XrFovf sEyeFov[2];       // what is drawn and handed over: symmetric, covering the headset's own
PortPass3D::Camera sEyeCamera[2];
int sRetry;
bool sHudOpen;           // the eyes are done and the game draws its HUD on a clear layer
int sAsked = -1;         // Ask()

// The player's own space: where its origin stands in the headset's. Everything that leaves this file is seen from it.
Pose sOrigin;
bool sOriginSet;
Rig sRig;
bool sRigReady;
// The game's eye and its axes this frame, for a place of the player's space in the level.
PortPass3D::Vec3 sBaseEye, sBaseRight, sBaseAhead, sBaseUp = {0.0f, 0.0f, 1.0f};
float sBaseScale;
// The HUD's layer (in the player's space) and the flat screen (in the headset's own), and how big they are.
Pose sHudPose, sScreenPose;
float sHudYaw;
bool sHudPlaced, sScreenPlaced;
bool sHudIsAhead = true; // SetHudAhead
float sHudWide = 1.9f, sHudTall = 1.07f, sHudAway = 1.55f; // SetHud
const float kScreenAway = 2.0f, kScreenWide = 2.4f;
// The menu in the game: the HUD's layer, larger and standing still in the room (SetMenu).
const float kMenuAway = 1.75f, kMenuWide = 2.2f;
const float kWordsWide = 1.7f; // the sheet of messages over the wrist, against the panel's width
bool sMenuOpen, sMenuPlaced;
bool sEyesShown;         // the last frame had its eyes: the menus' picture is the HUD's layer, not the flat screen
float sShape = 0.5625f;  // that picture's height against its width
// The panels over the wrists: both in one picture, the left hand's in its left half.
struct WristPanel
{
    Pose mAt;
    float mWide = 0.0f, mOpen = 0.0f;
};
Chain sWristChain;
WristPanel sWrist[2], sTag;
bool sWristDrawn;
// The weapon wheel (SetPie).
const int kPieSide = 1000;
Chain sPieChain;
WristPanel sPie;
bool sPieDrawn;
// The level behind the open menu: 0 sharp .. 1 blurred.
float sBlur;
const int kBlurSteps = PortPass3D::kEyeBlurSteps;
GLuint sBlurTex[kBlurSteps], sBlurFbo[kBlurSteps];
int sBlurW, sBlurH;
// The pointer: a beam from the hand and a dot on the menu, both of one small picture made once.
Chain sPointerChain;
bool sPointerOn, sPointerPressed;
Vec sPointFrom, sPointTo;
const int kPointerSize = 64;
float sBuzzScale = 1.0f, sHeight = 0.0f; // SetBuzz, SetHeight
bool sTouchPlus; // the runtime knows the Quest 3's controllers by their own name
float sDark, sVignette;
float sHurt, sHurtNext; // SetHurt: this frame's, and what the HUD being drawn asks for
float sMood[4];         // SetMood: its colour and its strength
Chain sShadeChain; // the two over the eyes, where the picture itself is not shaded (Vulkan)

// The eye the 3D pass draws into, and the window's copy of it.
GLuint sEyeTex, sEyeFbo;
int sEyeTexW, sEyeTexH;

// The copy into the headset's pictures.
GLuint sMidTex, sMidFbo, sOutFbo, sProgram, sVao;
GLint sImageLoc = -1, sFlipLoc = -1, sLinearLoc = -1, sAlphaLoc = -1, sShadeLoc = -1, sTintLoc = -1, sCropLoc = -1;
int sMidW, sMidH;

const GLFuncs& Gl()
{
    return PortPass3D::Funcs();
}

// stderr, and the game's own log: a player who starts the game in the headset sees no terminal.
void LogText(const char* pFormat, ...)
{
    char text[512];
    va_list args;
    va_start(args, pFormat);
    vsnprintf(text, sizeof(text), pFormat, args);
    va_end(args);
    fputs(text, stderr);
    port_LogText(text);
}

void Log(const char* pText, long long value = 0)
{
    LogText("[vr] %s (%lld)\n", pText, value);
}

bool Fake()
{
    const char* pFake = getenv("REG2_VR_FAKE");
    return pFake && pFake[0];
}

bool LoadFunctions()
{
    bool ok = true;
#define X(name)                                                                                                        \
    if (XR_FAILED(xr.mGetProc(sInstance, #name, reinterpret_cast<PFN_xrVoidFunction*>(&xr.name))) || !xr.name)         \
    {                                                                                                                  \
        ok = false;                                                                                                    \
    }
    REG2_XR_FUNCS(X)
#undef X
    xr.mGetProc(sInstance, "xrGetOpenGLGraphicsRequirementsKHR",
                reinterpret_cast<PFN_xrVoidFunction*>(&xr.xrGetOpenGLGraphicsRequirementsKHR));
#if !defined(_WIN32)
    xr.mGetProc(sInstance, "xrGetOpenGLESGraphicsRequirementsKHR",
                reinterpret_cast<PFN_xrVoidFunction*>(&xr.xrGetOpenGLESGraphicsRequirementsKHR));
#endif
    return ok;
}

GLuint MakeTexture(int width, int height, GLenum format)
{
    const GLFuncs& gl = Gl();
    GLuint tex = 0;
    gl.glGenTextures(1, &tex);
    gl.glBindTexture(GL_TEXTURE_2D, tex);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(format), width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

// A program that draws `pFrag` over the whole target; 0 when the driver refuses it.
GLuint LinkOver(const char* pFrag, const char* pWhat)
{
    const GLFuncs& gl = Gl();
    const char* pHead = sEs ? "#version 300 es\nprecision highp float;\n" : "#version 330 core\n";
    const char* pVert = "out vec2 vUv;\n"
                        "void main()\n"
                        "{\n"
                        "    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
                        "    vUv = p;\n"
                        "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
                        "}\n";
    GLuint shaders[2];
    for (int i = 0; i < 2; i++)
    {
        shaders[i] = gl.glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        const char* pParts[2] = {pHead, i == 0 ? pVert : pFrag};
        gl.glShaderSource(shaders[i], 2, pParts, nullptr);
        gl.glCompileShader(shaders[i]);
        GLint ok = 0;
        gl.glGetShaderiv(shaders[i], GL_COMPILE_STATUS, &ok);
        if (!ok)
        {
            char text[512] = "";
            gl.glGetShaderInfoLog(shaders[i], sizeof(text), nullptr, text);
            fprintf(stderr, "[vr] the %s shader does not compile: %s\n", pWhat, text);
            return 0;
        }
    }
    const GLuint program = gl.glCreateProgram();
    gl.glAttachShader(program, shaders[0]);
    gl.glAttachShader(program, shaders[1]);
    gl.glLinkProgram(program);
    gl.glDeleteShader(shaders[0]);
    gl.glDeleteShader(shaders[1]);
    GLint ok = 0;
    gl.glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        fprintf(stderr, "[vr] the %s shader does not link\n", pWhat);
        gl.glDeleteProgram(program);
        return 0;
    }
    return program;
}

bool MakeProgram()
{
    const GLFuncs& gl = Gl();
    // The game's picture is display-encoded bytes. An sRGB target encodes what is written to it, so the picture is
    // decoded first (uLinear) and comes out of the headset's picture as the same bytes.
    // uAlpha keeps the picture's own cover (the HUD); its colour is weighted with it already, so it is decoded unweighted.
    const char* pFrag = "uniform sampler2D uImage;\n"
                        "uniform float uFlip;\n"
                        "uniform float uLinear;\n"
                        "uniform float uAlpha;\n"
                        "uniform vec2 uShade;\n"
                        "uniform vec4 uTint;\n"
                        "uniform vec4 uCrop;\n"
                        "in vec2 vUv;\n"
                        "out vec4 oColour;\n"
                        "void main()\n"
                        "{\n"
                        "    vec2 uv = uCrop.xy + vUv * uCrop.zw;\n"
                        "    vec4 t = texture(uImage, vec2(uv.x, mix(uv.y, 1.0 - uv.y, uFlip)));\n"
                        "    float a = mix(1.0, clamp(t.a, 0.0, 1.0), uAlpha);\n"
                        "    vec3 c = clamp(t.rgb / max(a, 0.004), 0.0, 1.0);\n"
                        "    float edge = length(vUv - 0.5) * 2.0;\n"
                        "    c *= (1.0 - uShade.x) * (1.0 - uShade.y * smoothstep(1.05 - 0.65 * uShade.y, 1.35 - 0.65 * uShade.y, edge));\n"
                        "    c = mix(c, uTint.rgb, uTint.a * (0.10 + 0.90 * smoothstep(0.30, 1.20, edge)));\n"
                        "    vec3 lin = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));\n"
                        "    oColour = vec4(mix(c, lin, uLinear) * a, a);\n"
                        "}\n";
    sProgram = LinkOver(pFrag, "copy");
    if (!sProgram)
    {
        return false;
    }
    sImageLoc = gl.glGetUniformLocation(sProgram, "uImage");
    sFlipLoc = gl.glGetUniformLocation(sProgram, "uFlip");
    sLinearLoc = gl.glGetUniformLocation(sProgram, "uLinear");
    sAlphaLoc = gl.glGetUniformLocation(sProgram, "uAlpha");
    sShadeLoc = gl.glGetUniformLocation(sProgram, "uShade");
    sTintLoc = gl.glGetUniformLocation(sProgram, "uTint");
    sCropLoc = gl.glGetUniformLocation(sProgram, "uCrop");
    gl.glGenVertexArrays(1, &sVao);
    gl.glGenFramebuffers(1, &sMidFbo);
    gl.glGenFramebuffers(1, &sOutFbo);
    gl.glGenFramebuffers(1, &sEyeFbo);
    return true;
}

bool MakeChain(Chain* pChain, int width, int height, bool eye = false)
{
    pChain->mW = width;
    pChain->mH = height;
    if (sState == kFake)
    {
        pChain->mSrgb = true;
        pChain->mImages.assign(1, MakeTexture(width, height, GL_SRGB8_ALPHA8));
        return true;
    }
    uint32_t count = 0;
    xr.xrEnumerateSwapchainFormats(sSession, 0, &count, nullptr);
    std::vector<int64_t> formats(count);
    if (!count || XR_FAILED(xr.xrEnumerateSwapchainFormats(sSession, count, &count, formats.data())))
    {
        Log("the runtime lists no picture formats");
        return false;
    }
    int64_t format = formats[0];
    bool found = false;
    for (int want = 0; want < 2 && !found; want++)
    {
        for (uint32_t i = 0; i < count && !found; i++)
        {
            bool fits = formats[i] == (want == 0 ? GL_SRGB8_ALPHA8 : GL_RGBA8);
#if defined(REG2_VR_VULKAN)
            fits = sVulkan ? VulkanBridge::FormatKind(formats[i]) == 1 - want : fits;
#endif
            if (fits)
            {
                format = formats[i];
                found = true;
            }
        }
    }
    if (!found && sVulkan)
    {
        Log("the runtime has no picture format the game can fill through Vulkan");
        return false;
    }
    if (!found)
    {
        Log("neither SRGB8_ALPHA8 nor RGBA8 is offered, taking the runtime's first format", format);
    }
    pChain->mSrgb = format == GL_SRGB8_ALPHA8;
#if defined(REG2_VR_VULKAN)
    pChain->mSrgb = sVulkan ? VulkanBridge::FormatKind(format) == 1 : pChain->mSrgb;
#endif
    XrSwapchainCreateInfo info = {XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT |
                      (sVulkan ? XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT : 0);
    info.format = format;
    info.sampleCount = 1;
    info.width = static_cast<uint32_t>(width);
    info.height = static_cast<uint32_t>(height);
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    XrResult result = xr.xrCreateSwapchain(sSession, &info, &pChain->mHandle);
    if (XR_FAILED(result))
    {
        Log("xrCreateSwapchain failed", result);
        return false;
    }
#if defined(REG2_VR_VULKAN)
    if (sVulkan)
    {
        if (eye)
        {
            return VulkanBridge::Pictures(pChain->mHandle, &pChain->mPictures);
        }
        GLuint texture = 0;
        if (!VulkanBridge::MakeChain(pChain->mHandle, width, height, format, &texture, &pChain->mShared))
        {
            return false;
        }
        pChain->mImages.assign(1, texture);
        return true;
    }
#endif
    uint32_t images = 0;
    xr.xrEnumerateSwapchainImages(pChain->mHandle, 0, &images, nullptr);
    // The OpenGL and the OpenGL ES image records have the same layout; only the type tag differs.
    XrSwapchainImageOpenGLKHR blank = {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR};
#if !defined(_WIN32)
    blank.type = sEs ? XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR : XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR;
#endif
    std::vector<XrSwapchainImageOpenGLKHR> list(images, blank);
    result = xr.xrEnumerateSwapchainImages(pChain->mHandle, images, &images,
                                           reinterpret_cast<XrSwapchainImageBaseHeader*>(list.data()));
    if (XR_FAILED(result) || !images)
    {
        Log("xrEnumerateSwapchainImages failed", result);
        return false;
    }
    pChain->mImages.clear();
    for (uint32_t i = 0; i < images; i++)
    {
        pChain->mImages.push_back(list[i].image);
    }
    return true;
}

// ---- the controllers --------------------------------------------------------------------------------------------------
// What the game asks of a controller. Each action exists once and is read per hand.
enum ActionId
{
    kActGrip,
    kActAim,
    kActTrigger,
    kActSqueeze,
    kActStick,
    kActStickClick,
    kActPrimary,
    kActSecondary,
    kActMenu,
    kActTriggerTouch,
    kActThumbTouch,
    kActBuzz,
    kActCount
};
struct ActionDef
{
    const char* mName;
    const char* mText;
    XrActionType mType;
};
const ActionDef kActions[kActCount] = {
    {"grip", "The hand", XR_ACTION_TYPE_POSE_INPUT},
    {"aim", "The aim", XR_ACTION_TYPE_POSE_INPUT},
    {"trigger", "Fire, gas and brake", XR_ACTION_TYPE_FLOAT_INPUT},
    {"squeeze", "Take hold", XR_ACTION_TYPE_FLOAT_INPUT},
    {"stick", "Walk and turn", XR_ACTION_TYPE_VECTOR2F_INPUT},
    {"stick_click", "Sprint and weapon wheel", XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"primary", "Jump and horn", XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"secondary", "Reload and vehicle", XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"menu", "Menu", XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"trigger_touch", "Finger on the trigger", XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"thumb_touch", "Thumb down", XR_ACTION_TYPE_BOOLEAN_INPUT},
    {"buzz", "Rumble", XR_ACTION_TYPE_VIBRATION_OUTPUT},
};
XrActionSet sActionSet = XR_NULL_HANDLE;
XrAction sAction[kActCount];
XrSpace sGripSpace[2], sAimSpace[2];
XrPath sHandPath[2];
bool sActionsReady;

struct Binding
{
    ActionId mAction;
    int mHand;
    const char* mPath;
};

bool Suggest(const char* pProfile, const std::vector<Binding>& bindings)
{
    XrPath profile = XR_NULL_PATH;
    if (XR_FAILED(xr.xrStringToPath(sInstance, pProfile, &profile)))
    {
        return false;
    }
    std::vector<XrActionSuggestedBinding> list;
    for (const Binding& binding : bindings)
    {
        const std::string path = std::string(binding.mHand ? "/user/hand/right" : "/user/hand/left") + binding.mPath;
        XrActionSuggestedBinding one = {sAction[binding.mAction], XR_NULL_PATH};
        if (XR_SUCCEEDED(xr.xrStringToPath(sInstance, path.c_str(), &one.binding)))
        {
            list.push_back(one);
        }
    }
    XrInteractionProfileSuggestedBinding suggested = {XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    suggested.interactionProfile = profile;
    suggested.countSuggestedBindings = static_cast<uint32_t>(list.size());
    suggested.suggestedBindings = list.data();
    const XrResult result = xr.xrSuggestInteractionProfileBindings(sInstance, &suggested);
    if (XR_FAILED(result))
    {
        LogText("[vr] the runtime does not take the bindings of %s (%d)\n", pProfile, static_cast<int>(result));
        return false;
    }
    return true;
}

// The actions, their bindings for the controllers there are, and the hands' spaces. Without them the headset still shows
// the game, which the pad and the keyboard then play.
bool MakeActions()
{
    xr.xrStringToPath(sInstance, "/user/hand/left", &sHandPath[0]);
    xr.xrStringToPath(sInstance, "/user/hand/right", &sHandPath[1]);
    if (sActionSet == XR_NULL_HANDLE)
    {
        XrActionSetCreateInfo setInfo = {XR_TYPE_ACTION_SET_CREATE_INFO};
        snprintf(setInfo.actionSetName, sizeof(setInfo.actionSetName), "play");
        snprintf(setInfo.localizedActionSetName, sizeof(setInfo.localizedActionSetName), "Play");
        XrResult result = xr.xrCreateActionSet(sInstance, &setInfo, &sActionSet);
        if (XR_FAILED(result))
        {
            Log("xrCreateActionSet failed", result);
            return false;
        }
        for (int i = 0; i < kActCount; i++)
        {
            XrActionCreateInfo info = {XR_TYPE_ACTION_CREATE_INFO};
            snprintf(info.actionName, sizeof(info.actionName), "%s", kActions[i].mName);
            snprintf(info.localizedActionName, sizeof(info.localizedActionName), "%s", kActions[i].mText);
            info.actionType = kActions[i].mType;
            info.countSubactionPaths = 2;
            info.subactionPaths = sHandPath;
            result = xr.xrCreateAction(sActionSet, &info, &sAction[i]);
            if (XR_FAILED(result))
            {
                LogText("[vr] xrCreateAction %s failed (%d)\n", kActions[i].mName, static_cast<int>(result));
                return false;
            }
        }
        std::vector<Binding> poses;
        for (int hand = 0; hand < 2; hand++)
        {
            poses.push_back({kActGrip, hand, "/input/grip/pose"});
            poses.push_back({kActAim, hand, "/input/aim/pose"});
            poses.push_back({kActBuzz, hand, "/output/haptic"});
        }
        std::vector<Binding> sticks = poses;
        for (int hand = 0; hand < 2; hand++)
        {
            sticks.push_back({kActTrigger, hand, "/input/trigger/value"});
            sticks.push_back({kActSqueeze, hand, "/input/squeeze/value"});
            sticks.push_back({kActStick, hand, "/input/thumbstick"});
            sticks.push_back({kActStickClick, hand, "/input/thumbstick/click"});
        }
        int taken = 0;
        std::vector<Binding> touch = sticks;
        for (int hand = 0; hand < 2; hand++)
        {
            touch.push_back({kActTriggerTouch, hand, "/input/trigger/touch"});
            touch.push_back({kActThumbTouch, hand, "/input/thumbstick/touch"});
            touch.push_back({kActThumbTouch, hand, hand ? "/input/a/touch" : "/input/x/touch"});
            touch.push_back({kActThumbTouch, hand, hand ? "/input/b/touch" : "/input/y/touch"});
            touch.push_back({kActPrimary, hand, hand ? "/input/a/click" : "/input/x/click"});
            touch.push_back({kActSecondary, hand, hand ? "/input/b/click" : "/input/y/click"});
        }
        touch.push_back({kActMenu, 0, "/input/menu/click"});
        taken += Suggest("/interaction_profiles/oculus/touch_controller", touch) ? 1 : 0;
        if (sTouchPlus)
        {
            // The Quest 3's own controllers: the same buttons. A runtime without the extension takes them as the ones above.
            taken += Suggest("/interaction_profiles/meta/touch_controller_plus", touch) ? 1 : 0;
        }
        std::vector<Binding> index = sticks;
        for (int hand = 0; hand < 2; hand++)
        {
            index.push_back({kActTriggerTouch, hand, "/input/trigger/touch"});
            index.push_back({kActThumbTouch, hand, "/input/thumbstick/touch"});
            index.push_back({kActThumbTouch, hand, "/input/a/touch"});
            index.push_back({kActThumbTouch, hand, "/input/b/touch"});
            index.push_back({kActPrimary, hand, "/input/a/click"});
            index.push_back({kActSecondary, hand, "/input/b/click"});
        }
        // No menu button of its own that a game may have: a press of the left trackpad.
        index.push_back({kActMenu, 0, "/input/trackpad/force"});
        taken += Suggest("/interaction_profiles/valve/index_controller", index) ? 1 : 0;
        std::vector<Binding> motion = poses;
        std::vector<Binding> vive = poses;
        for (int hand = 0; hand < 2; hand++)
        {
            motion.push_back({kActTrigger, hand, "/input/trigger/value"});
            motion.push_back({kActSqueeze, hand, "/input/squeeze/click"});
            motion.push_back({kActStick, hand, "/input/thumbstick"});
            motion.push_back({kActStickClick, hand, "/input/thumbstick/click"});
            motion.push_back({kActPrimary, hand, "/input/trackpad/click"});
            motion.push_back({kActThumbTouch, hand, "/input/trackpad/touch"});
            vive.push_back({kActTrigger, hand, "/input/trigger/value"});
            vive.push_back({kActSqueeze, hand, "/input/squeeze/click"});
            vive.push_back({kActStick, hand, "/input/trackpad"});
            vive.push_back({kActStickClick, hand, "/input/trackpad/click"});
            vive.push_back({kActThumbTouch, hand, "/input/trackpad/touch"});
        }
        motion.push_back({kActMenu, 0, "/input/menu/click"});
        motion.push_back({kActSecondary, 1, "/input/menu/click"});
        vive.push_back({kActMenu, 0, "/input/menu/click"});
        vive.push_back({kActSecondary, 1, "/input/menu/click"});
        taken += Suggest("/interaction_profiles/microsoft/motion_controller", motion) ? 1 : 0;
        taken += Suggest("/interaction_profiles/htc/vive_controller", vive) ? 1 : 0;
        std::vector<Binding> simple = poses;
        for (int hand = 0; hand < 2; hand++)
        {
            simple.push_back({kActTrigger, hand, "/input/select/click"});
        }
        simple.push_back({kActMenu, 0, "/input/menu/click"});
        simple.push_back({kActSecondary, 1, "/input/menu/click"});
        taken += Suggest("/interaction_profiles/khr/simple_controller", simple) ? 1 : 0;
        if (!taken)
        {
            return false;
        }
    }
    XrSessionActionSetsAttachInfo attach = {XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attach.countActionSets = 1;
    attach.actionSets = &sActionSet;
    const XrResult result = xr.xrAttachSessionActionSets(sSession, &attach);
    if (XR_FAILED(result))
    {
        Log("xrAttachSessionActionSets failed", result);
        return false;
    }
    for (int hand = 0; hand < 2; hand++)
    {
        XrActionSpaceCreateInfo space = {XR_TYPE_ACTION_SPACE_CREATE_INFO};
        space.poseInActionSpace.orientation.w = 1.0f;
        space.subactionPath = sHandPath[hand];
        space.action = sAction[kActGrip];
        const bool grip = XR_SUCCEEDED(xr.xrCreateActionSpace(sSession, &space, &sGripSpace[hand]));
        space.action = sAction[kActAim];
        if (!grip || XR_FAILED(xr.xrCreateActionSpace(sSession, &space, &sAimSpace[hand])))
        {
            Log("the hands have no space of their own", hand);
            return false;
        }
    }
    return true;
}

#if defined(REG2_VR_VULKAN)
bool CanShow(bool vulkan)
{
    // Proton's OpenXR passes an OpenGL session on as it is, which no runtime on Linux understands.
    return vulkan ? Offers("XR_KHR_vulkan_enable") : !UnderWine() && Offers(XR_KHR_OPENGL_ENABLE_EXTENSION_NAME);
}

// The session goes, with all that hangs on it; the runtime's instance and the actions stay for the next one.
void CloseSession()
{
    if (sSession != XR_NULL_HANDLE)
    {
        xr.xrDestroySession(sSession);
    }
    sSession = XR_NULL_HANDLE;
    sSpace = XR_NULL_HANDLE;
    for (Chain* pChain : {&sEyeChain[0], &sEyeChain[1], &sQuadChain, &sWristChain, &sPointerChain, &sShadeChain})
    {
        *pChain = Chain();
    }
    sRunning = sActionsReady = sRigReady = sEyeAcquired = sEyesReady = false;
    sEyeSubmitted[0] = sEyeSubmitted[1] = false;
    PortPass3D::SetEyeSize(0, 0);
    if (sVulkan)
    {
        VulkanBridge::Close();
    }
}

// The renderer of the options, whenever no frame is under way: another one than the session's means another session.
bool OpenSession();
void FollowRenderer()
{
    const bool vulkan = !sEs && PortOptions3D::VulkanRenderer();
    if (vulkan == sVulkan)
    {
        return;
    }
    LogText("[vr] RENDERER is %s now\n", vulkan ? "VULKAN" : "OPENGL");
    CloseSession();
    sVulkan = vulkan;
    OpenSession();
}
#endif

// The headset itself: the system, the session on the game's context, the space and the pictures. False leaves the
// state as it was (kNoHeadset asks again later) or turns the module off.
bool OpenSession()
{
    XrSystemGetInfo systemInfo = {XR_TYPE_SYSTEM_GET_INFO};
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrResult result = xr.xrGetSystem(sInstance, &systemInfo, &sSystem);
    if (result == XR_ERROR_FORM_FACTOR_UNAVAILABLE)
    {
        if (sState != kNoHeadset)
        {
            Log("the runtime has no headset connected yet; the game plays on the window and asks again");
        }
        sState = kNoHeadset;
        return false;
    }
    sState = kOff;
    if (XR_FAILED(result))
    {
        Log("xrGetSystem failed", result);
        return false;
    }
#if defined(REG2_VR_VULKAN)
    if (!CanShow(sVulkan))
    {
        LogText("[vr] %s takes no %s pictures from this game: it plays on the window. Choose %s in OPTIONS, GRAPHICS, RENDERER\n",
                UnderWine() ? "Proton's OpenXR" : "the OpenXR runtime", sVulkan ? "Vulkan" : "OpenGL",
                sVulkan ? "OPENGL" : "VULKAN");
        sState = kOtherRenderer;
        return false;
    }
#endif
    uint32_t viewCount = 0;
    XrViewConfigurationView blank = {XR_TYPE_VIEW_CONFIGURATION_VIEW};
    XrViewConfigurationView views[2] = {blank, blank};
    result = xr.xrEnumerateViewConfigurationViews(sInstance, sSystem, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2,
                                                  &viewCount, views);
    if (XR_FAILED(result) || viewCount != 2)
    {
        Log("the headset has no two-eye view", result);
        return false;
    }
    // The runtime wants to be asked what it needs before a session is made.
#if !defined(_WIN32)
    if (sEs && xr.xrGetOpenGLESGraphicsRequirementsKHR)
    {
        XrGraphicsRequirementsOpenGLESKHR needs = {XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
        xr.xrGetOpenGLESGraphicsRequirementsKHR(sInstance, sSystem, &needs);
    }
#endif
    if (!sEs && !sVulkan && xr.xrGetOpenGLGraphicsRequirementsKHR)
    {
        XrGraphicsRequirementsOpenGLKHR needs = {XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR};
        xr.xrGetOpenGLGraphicsRequirementsKHR(sInstance, sSystem, &needs);
    }
#if defined(_WIN32)
    XrGraphicsBindingOpenGLWin32KHR binding = {XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR};
    binding.hDC = wglGetCurrentDC();
    binding.hGLRC = wglGetCurrentContext();
#else
    XrGraphicsBindingEGLMNDX binding = {XR_TYPE_GRAPHICS_BINDING_EGL_MNDX};
    binding.getProcAddress = reinterpret_cast<PFN_xrEglGetProcAddressMNDX>(SDL_EGL_GetProcAddress);
    binding.display = static_cast<EGLDisplay>(SDL_EGL_GetCurrentDisplay());
    binding.config = static_cast<EGLConfig>(SDL_EGL_GetCurrentConfig());
    binding.context = static_cast<EGLContext>(SDL_GL_GetCurrentContext());
#endif
    XrSessionCreateInfo sessionInfo = {XR_TYPE_SESSION_CREATE_INFO};
    sessionInfo.next = &binding;
#if defined(REG2_VR_VULKAN)
    if (sVulkan)
    {
        sessionInfo.next = VulkanBridge::Open(xr.mGetProc, sInstance, sSystem);
        if (!sessionInfo.next)
        {
            return false;
        }
    }
#endif
    sessionInfo.systemId = sSystem;
    result = xr.xrCreateSession(sInstance, &sessionInfo, &sSession);
    if (XR_FAILED(result))
    {
        Log("xrCreateSession failed", result);
        return false;
    }
    XrReferenceSpaceCreateInfo spaceInfo = {XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; // the head's place when the session began
    spaceInfo.poseInReferenceSpace.orientation.w = 1.0f;
    result = xr.xrCreateReferenceSpace(sSession, &spaceInfo, &sSpace);
    if (XR_FAILED(result))
    {
        Log("xrCreateReferenceSpace failed", result);
        return false;
    }
    // The eyes' pictures are made with the first frame, which knows the lenses (MakeEyeChains).
    sEyeWant[0] = static_cast<int>(views[0].recommendedImageRectWidth);
    sEyeWant[1] = static_cast<int>(views[0].recommendedImageRectHeight);
    sEyeMost[0] = static_cast<int>(views[0].maxImageRectWidth);
    sEyeMost[1] = static_cast<int>(views[0].maxImageRectHeight);
    if (!MakeChain(&sQuadChain, 1920, 1080))
    {
        return false;
    }
    sActionsReady = MakeActions();
    LogText("[vr] session made: %dx%d an eye recommended, %s pictures, %s, controllers %s\n", sEyeWant[0], sEyeWant[1],
            sQuadChain.mSrgb ? "sRGB" : "plain", sVulkan ? "Vulkan" : (sEs ? "OpenGL ES" : "OpenGL"), sActionsReady ? "ready" : "not available");
    sState = kSession;
    return true;
}

// ---- without the loader -----------------------------------------------------------------------------------------------
// The active runtime's own library, for a machine that has a runtime and no loader (Windows has none of its own): the
// manifest the loader would read, and the handshake it would make.
std::string RuntimeManifest()
{
    if (const char* pEnv = getenv("XR_RUNTIME_JSON"))
    {
        return pEnv;
    }
#if defined(_WIN32)
    char path[1024] = "";
    DWORD size = sizeof(path);
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Khronos\\OpenXR\\1", "ActiveRuntime", RRF_RT_REG_SZ, nullptr, path, &size) ==
        ERROR_SUCCESS)
    {
        return path;
    }
#else
    std::vector<std::string> places;
    if (const char* pConfig = getenv("XDG_CONFIG_HOME"))
    {
        places.push_back(pConfig);
    }
    else if (const char* pHome = getenv("HOME"))
    {
        places.push_back(std::string(pHome) + "/.config");
    }
    places.push_back("/etc/xdg");
    places.push_back("/etc");
    for (const std::string& place : places)
    {
        const std::string path = place + "/openxr/1/active_runtime.json";
        if (std::ifstream(path).good())
        {
            return path;
        }
    }
#endif
    return std::string();
}

bool OpenRuntime()
{
    const std::string manifest = RuntimeManifest();
    std::ifstream file(manifest);
    std::stringstream text;
    text << file.rdbuf();
    const std::string json = text.str();
    size_t at = json.find("\"library_path\"");
    at = at == std::string::npos ? at : json.find(':', at);
    at = at == std::string::npos ? at : json.find('"', at);
    if (at == std::string::npos)
    {
        return false;
    }
    std::string library;
    for (at++; at < json.size() && json[at] != '"'; at++)
    {
        at += json[at] == '\\' && at + 1 < json.size() ? 1 : 0;
        library += json[at];
    }
    // A path with a folder in it that is not a whole one starts at the manifest.
    const bool whole = library[0] == '/' || library[0] == '\\' || (library.size() > 1 && library[1] == ':');
    const size_t folder = manifest.find_last_of("/\\");
    if (!whole && library.find_first_of("/\\") != std::string::npos && folder != std::string::npos)
    {
        library = manifest.substr(0, folder + 1) + library;
    }
    SDL_SharedObject* pRuntime = SDL_LoadObject(library.c_str());
    if (!pRuntime)
    {
        LogText("[vr] the OpenXR runtime does not load: %s\n", SDL_GetError());
        return false;
    }
    const PFN_xrNegotiateLoaderRuntimeInterface negotiate = reinterpret_cast<PFN_xrNegotiateLoaderRuntimeInterface>(
        SDL_LoadFunction(pRuntime, "xrNegotiateLoaderRuntimeInterface"));
    XrNegotiateLoaderInfo loader = {XR_LOADER_INTERFACE_STRUCT_LOADER_INFO, XR_LOADER_INFO_STRUCT_VERSION, sizeof(loader),
                                    1, XR_CURRENT_LOADER_RUNTIME_VERSION, XR_MAKE_VERSION(1, 0, 0), XR_MAKE_VERSION(1, 0x3ff, 0xfff)};
    XrNegotiateRuntimeRequest request = {XR_LOADER_INTERFACE_STRUCT_RUNTIME_REQUEST, XR_RUNTIME_INFO_STRUCT_VERSION,
                                         sizeof(request), 0, 0, nullptr};
    if (!negotiate || XR_FAILED(negotiate(&loader, &request)) || !request.getInstanceProcAddr)
    {
        Log("the OpenXR runtime does not answer the handshake");
        return false;
    }
    xr.mGetProc = request.getInstanceProcAddr;
    return true;
}

// The loader, or the runtime itself, and what it offers. Needs no window and no OpenGL, and is done once.
std::vector<XrExtensionProperties> sOffered;
bool OpenLoader()
{
    static int sDone = -1;
    if (sDone >= 0)
    {
        return sDone == 1;
    }
    sDone = 0;
#if defined(_WIN32)
    const char* pLoaderName = "openxr_loader.dll";
#else
    const char* pLoaderName = "libopenxr_loader.so.1";
#endif
    SDL_SharedObject* pLoader = getenv("REG2_VR_NOLOADER") ? nullptr : SDL_LoadObject(pLoaderName);
    xr.mGetProc = pLoader ? reinterpret_cast<PFN_xrGetInstanceProcAddr>(SDL_LoadFunction(pLoader, "xrGetInstanceProcAddr"))
                          : nullptr;
    if (!xr.mGetProc && !OpenRuntime())
    {
        Log("no OpenXR runtime is active: the game plays on the window");
        return false;
    }
    xr.mGetProc(XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties",
                reinterpret_cast<PFN_xrVoidFunction*>(&xr.xrEnumerateInstanceExtensionProperties));
    xr.mGetProc(XR_NULL_HANDLE, "xrCreateInstance", reinterpret_cast<PFN_xrVoidFunction*>(&xr.xrCreateInstance));
    if (!xr.xrEnumerateInstanceExtensionProperties || !xr.xrCreateInstance)
    {
        Log("the OpenXR loader gives no entry points");
        return false;
    }
    uint32_t count = 0;
    const XrResult result = xr.xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr);
    XrExtensionProperties blank = {XR_TYPE_EXTENSION_PROPERTIES};
    sOffered.assign(count, blank);
    if (XR_FAILED(result) ||
        XR_FAILED(xr.xrEnumerateInstanceExtensionProperties(nullptr, count, &count, sOffered.data())))
    {
        Log("no OpenXR runtime is active: the game plays on the window", result);
        return false;
    }
    sDone = 1;
    return true;
}

bool Offers(const char* pName)
{
    for (const XrExtensionProperties& ext : sOffered)
    {
        if (!strcmp(ext.extensionName, pName))
        {
            return true;
        }
    }
    return false;
}

void Init()
{
    sState = kOff;
    const GLFuncs& gl = Gl();
    const char* pVersion = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
    sEs = pVersion && strstr(pVersion, "OpenGL ES") != nullptr;
    if (!MakeProgram())
    {
        return;
    }
    if (Fake())
    {
        sState = kFake;
        // REG2_VR_FAKE_SIZE=<width>x<height>: as many pixels as a real headset asks for, to measure what an eye costs.
        int size[2] = {1024, 1120};
        const char* pSize = getenv("REG2_VR_FAKE_SIZE");
        const bool given = pSize && sscanf(pSize, "%dx%d", &size[0], &size[1]) == 2 && size[0] >= 64 && size[1] >= 64;
        for (int i = 0; i < 2; i++)
        {
            sEyeWant[i] = size[i];
            sEyeMost[i] = given ? 2 * size[i] : size[i];
        }
        MakeChain(&sQuadChain, 1920, 1080);
        Log("fake headset: a fixed head pose and pictures of our own, no runtime");
        return;
    }
#if !defined(_WIN32)
    if (!SDL_EGL_GetCurrentDisplay())
    {
        Log("the game's OpenGL context is not an EGL one (SDL_VIDEO_FORCE_EGL=1 asks for it)");
        return;
    }
#endif
    if (!OpenLoader())
    {
        return;
    }
#if defined(_WIN32)
    std::vector<const char*> pWanted;
#if defined(REG2_VR_VULKAN)
    // Both that the runtime takes, so that the RENDERER can be changed while the game runs.
    sVulkan = !sEs && PortOptions3D::VulkanRenderer();
    if (CanShow(true))
    {
        pWanted.push_back("XR_KHR_vulkan_enable");
    }
    if (CanShow(false) || pWanted.empty())
#endif
    {
        pWanted.push_back(XR_KHR_OPENGL_ENABLE_EXTENSION_NAME);
    }
#else
    const char* pApi = sEs ? XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME : XR_KHR_OPENGL_ENABLE_EXTENSION_NAME;
    const char* pWanted[2] = {XR_MNDX_EGL_ENABLE_EXTENSION_NAME, pApi};
#endif
    for (const char* pName : pWanted)
    {
        if (!Offers(pName))
        {
            LogText("[vr] the OpenXR runtime lacks %s: the game plays on the window\n", pName);
            return;
        }
    }
    XrInstanceCreateInfo info = {XR_TYPE_INSTANCE_CREATE_INFO};
    snprintf(info.applicationInfo.applicationName, XR_MAX_APPLICATION_NAME_SIZE, "reG2-3D");
    info.applicationInfo.applicationVersion = 1;
    info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    std::vector<const char*> names(std::begin(pWanted), std::end(pWanted));
    sTouchPlus = Offers(XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME);
    if (sTouchPlus)
    {
        names.push_back(XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME);
    }
    info.enabledExtensionCount = static_cast<uint32_t>(names.size());
    info.enabledExtensionNames = names.data();
    const XrResult result = xr.xrCreateInstance(&info, &sInstance);
    if (XR_FAILED(result))
    {
        Log("xrCreateInstance failed: the game plays on the window", result);
        return;
    }
    if (!LoadFunctions())
    {
        Log("the OpenXR runtime lacks a function the game calls");
        return;
    }
    XrInstanceProperties properties = {XR_TYPE_INSTANCE_PROPERTIES};
    if (XR_SUCCEEDED(xr.xrGetInstanceProperties(sInstance, &properties)))
    {
        LogText("[vr] OpenXR runtime: %s\n", properties.runtimeName);
    }
    OpenSession();
}

void PollEvents()
{
    XrEventDataBuffer event = {XR_TYPE_EVENT_DATA_BUFFER};
    while (sState == kSession && xr.xrPollEvent(sInstance, &event) == XR_SUCCESS)
    {
        if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED)
        {
            const XrSessionState state = reinterpret_cast<XrEventDataSessionStateChanged*>(&event)->state;
            if (state == XR_SESSION_STATE_READY)
            {
                XrSessionBeginInfo begin = {XR_TYPE_SESSION_BEGIN_INFO};
                begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                sRunning = XR_SUCCEEDED(xr.xrBeginSession(sSession, &begin));
                // The headset sets the pace from here on, not the monitor.
                SDL_GL_SetSwapInterval(0);
                Log("the headset is on", sRunning ? 1 : 0);
            }
            else if (state == XR_SESSION_STATE_STOPPING)
            {
                xr.xrEndSession(sSession);
                sRunning = false;
                sRigReady = false;
                PortPass3D::SetEyeSize(0, 0);
                Log("the headset is off");
            }
            else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING)
            {
                sRunning = false;
                sState = kOff;
                PortPass3D::SetEyeSize(0, 0);
                Log("the headset's session is over: the game plays on the window");
            }
        }
        else if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)
        {
            sOriginSet = sScreenPlaced = false; // the headset was recentred: so is the player
        }
        else if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)
        {
            sRunning = false;
            sState = kOff;
            PortPass3D::SetEyeSize(0, 0);
            Log("the OpenXR runtime is going away: the game plays on the window");
        }
        event = {XR_TYPE_EVENT_DATA_BUFFER};
    }
}

Quat Q(const XrQuaternionf& q)
{
    return {q.x, q.y, q.z, q.w};
}

Vec V(const XrVector3f& v)
{
    return {v.x, v.y, v.z};
}

Pose P(const XrPosef& p)
{
    return {V(p.position), Q(p.orientation)};
}

XrPosef X(const Pose& p)
{
    return {{p.mTurn.x, p.mTurn.y, p.mTurn.z, p.mTurn.w}, {p.mAt.x, p.mAt.y, p.mAt.z}};
}

// "yaw,pitch,roll,x,y,z" of a variable: turned left, up and tilted to the right by those degrees, that many metres right,
// up and back.
bool FakePose(const char* pName, Pose* pOut)
{
    const char* pText = getenv(pName);
    if (!pText || !*pText)
    {
        return false;
    }
    float v[6] = {0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 6 && pText && *pText; i++)
    {
        v[i] = static_cast<float>(atof(pText));
        const char* pComma = strchr(pText, ',');
        pText = pComma ? pComma + 1 : nullptr;
    }
    const float k = 3.14159265f / 360.0f; // half an angle, in radians
    const Quat pitch = {sinf(v[1] * k), 0.0f, 0.0f, cosf(v[1] * k)};
    const Quat roll = {0.0f, 0.0f, -sinf(v[2] * k), cosf(v[2] * k)};
    pOut->mTurn = Mul(Mul(YawTurn(v[0] * k * 2.0f), pitch), roll);
    pOut->mAt = {v[3], v[4], v[5]};
    return true;
}

// REG2_VR_FAKE_KEYS: "name" or "name=value" of what is held.
float FakeKey(const char* pName)
{
    const char* pText = getenv("REG2_VR_FAKE_KEYS");
    const size_t length = strlen(pName);
    for (const char* p = pText; p && *p;)
    {
        while (*p == ' ')
        {
            p++;
        }
        if (!strncmp(p, pName, length) && (p[length] == '=' || p[length] == ' ' || p[length] == 0))
        {
            return p[length] == '=' ? static_cast<float>(atof(p + length + 1)) : 1.0f;
        }
        p = strchr(p, ' ');
    }
    return 0.0f;
}

// REG2_VR_FAKE_FILE=<path>: lines of "NAME value", set in the environment once each time the file is new. It drives the
// pages outside a game (the movies, the main menu, the credits), where the test API does not answer.
void FakeFile()
{
    static SDL_Time sRead;
    const char* pPath = getenv("REG2_VR_FAKE_FILE");
    SDL_PathInfo info;
    if (!pPath || !pPath[0] || !SDL_GetPathInfo(pPath, &info) || info.modify_time == sRead)
    {
        return;
    }
    sRead = info.modify_time;
    if (FILE* pFile = fopen(pPath, "r"))
    {
        char line[600];
        while (fgets(line, sizeof(line), pFile))
        {
            line[strcspn(line, "\r\n")] = 0;
            if (char* pValue = strchr(line, ' '))
            {
                *pValue = 0;
                SDL_setenv_unsafe(line, pValue + 1, 1);
            }
        }
        fclose(pFile);
    }
}

void FakeHands(Controller hands[2])
{
    FakeFile();
    static Pose sWas[2];
    static Uint64 sWasAt;
    const Uint64 now = SDL_GetTicksNS();
    const float dt = sWasAt ? static_cast<float>(now - sWasAt) * 1e-9f : 0.0f;
    sWasAt = now;
    for (int hand = 0; hand < 2; hand++)
    {
        Controller& c = hands[hand];
        c = Controller();
        c.mOn = FakePose(hand ? "REG2_VR_FAKE_RIGHT" : "REG2_VR_FAKE_LEFT", &c.mAim);
        // The pose given is where the controller points; the fist sits as on a Touch controller, tipped back from it.
        c.mGrip.mAt = c.mAim.mAt;
        c.mGrip.mTurn = Mul(c.mAim.mTurn, Quat{sinf(0.6f), 0.0f, 0.0f, cosf(0.6f)});
        c.mSpeed = dt > 0.0f ? Scale(Sub(c.mAim.mAt, sWas[hand].mAt), 1.0f / dt) : Vec();
        sWas[hand] = c.mAim;
        c.mInput.mTrigger = FakeKey(hand ? "rt" : "lt");
        c.mInput.mSqueeze = FakeKey(hand ? "rg" : "lg");
        c.mInput.mTriggerTouch = c.mInput.mTrigger > 0.0f || FakeKey(hand ? "rtt" : "ltt") > 0.0f;
        c.mInput.mThumbTouch = FakeKey(hand ? "rth" : "lth") > 0.0f;
        c.mStick[0] = FakeKey(hand ? "rx" : "lx");
        c.mStick[1] = FakeKey(hand ? "ry" : "ly");
        c.mStickClick = FakeKey(hand ? "rs" : "ls") > 0.0f;
        c.mPrimary = FakeKey(hand ? "a" : "x") > 0.0f;
        c.mSecondary = FakeKey(hand ? "b" : "y") > 0.0f;
        c.mMenu = !hand && FakeKey("menu") > 0.0f;
    }
}

// REG2_VR_FAKE is read every frame, so the test API's "env" moves the head.
void FakeViews()
{
    Pose head;
    FakePose("REG2_VR_FAKE", &head);
    for (int eye = 0; eye < 2; eye++)
    {
        const Pose at = {Add(head.mAt, Turn(head.mTurn, {eye == 0 ? -0.032f : 0.032f, 0.0f, 0.0f})), head.mTurn};
        sViews[eye].pose = X(at);
        // About a Quest 3's: wider to the outside and downwards.
        const float outer = 0.94f, inner = 0.70f;
        sViews[eye].fov = {eye == 0 ? -outer : -inner, eye == 0 ? inner : outer, 0.75f, -0.87f};
    }
}

bool ReadBool(ActionId action, int hand)
{
    XrActionStateGetInfo get = {XR_TYPE_ACTION_STATE_GET_INFO};
    get.action = sAction[action];
    get.subactionPath = sHandPath[hand];
    XrActionStateBoolean state = {XR_TYPE_ACTION_STATE_BOOLEAN};
    return XR_SUCCEEDED(xr.xrGetActionStateBoolean(sSession, &get, &state)) && state.isActive && state.currentState;
}

float ReadFloat(ActionId action, int hand)
{
    XrActionStateGetInfo get = {XR_TYPE_ACTION_STATE_GET_INFO};
    get.action = sAction[action];
    get.subactionPath = sHandPath[hand];
    XrActionStateFloat state = {XR_TYPE_ACTION_STATE_FLOAT};
    return XR_SUCCEEDED(xr.xrGetActionStateFloat(sSession, &get, &state)) && state.isActive ? state.currentState : 0.0f;
}

void ReadHands(Controller hands[2])
{
    XrActiveActionSet active = {sActionSet, XR_NULL_PATH};
    XrActionsSyncInfo sync = {XR_TYPE_ACTIONS_SYNC_INFO};
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    // Not XR_SUCCESS but XR_SESSION_NOT_FOCUSED while the headset's own menu is up: the hands are let go then.
    const bool synced = sActionsReady && xr.xrSyncActions(sSession, &sync) == XR_SUCCESS;
    for (int hand = 0; hand < 2; hand++)
    {
        Controller& c = hands[hand];
        c = Controller();
        if (!synced)
        {
            continue;
        }
        XrSpaceVelocity speed = {XR_TYPE_SPACE_VELOCITY};
        XrSpaceLocation grip = {XR_TYPE_SPACE_LOCATION};
        XrSpaceLocation aim = {XR_TYPE_SPACE_LOCATION};
        grip.next = &speed;
        const XrSpaceLocationFlags valid = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
        c.mOn = XR_SUCCEEDED(xr.xrLocateSpace(sGripSpace[hand], sSpace, sDisplayTime, &grip)) &&
                (grip.locationFlags & valid) == valid;
        if (c.mOn)
        {
            c.mGrip = P(grip.pose);
            const bool aimed = XR_SUCCEEDED(xr.xrLocateSpace(sAimSpace[hand], sSpace, sDisplayTime, &aim)) &&
                               (aim.locationFlags & valid) == valid;
            c.mAim = aimed ? P(aim.pose) : c.mGrip;
            c.mSpeed = speed.velocityFlags & XR_SPACE_VELOCITY_LINEAR_VALID_BIT ? V(speed.linearVelocity) : Vec();
        }
        c.mInput.mTrigger = ReadFloat(kActTrigger, hand);
        c.mInput.mSqueeze = ReadFloat(kActSqueeze, hand);
        c.mInput.mTriggerTouch = ReadBool(kActTriggerTouch, hand);
        c.mInput.mThumbTouch = ReadBool(kActThumbTouch, hand);
        XrActionStateGetInfo get = {XR_TYPE_ACTION_STATE_GET_INFO};
        get.action = sAction[kActStick];
        get.subactionPath = sHandPath[hand];
        XrActionStateVector2f stick = {XR_TYPE_ACTION_STATE_VECTOR2F};
        if (XR_SUCCEEDED(xr.xrGetActionStateVector2f(sSession, &get, &stick)) && stick.isActive)
        {
            c.mStick[0] = stick.currentState.x;
            c.mStick[1] = stick.currentState.y;
        }
        c.mStickClick = ReadBool(kActStickClick, hand);
        c.mPrimary = ReadBool(kActPrimary, hand);
        c.mSecondary = ReadBool(kActSecondary, hand);
        c.mMenu = ReadBool(kActMenu, hand);
    }
}

// The views and the hands of the frame, turned into the player's own space.
void MakeRig()
{
    const Pose eyes[2] = {P(sViews[0].pose), P(sViews[1].pose)};
    const Pose head = {Scale(Add(eyes[0].mAt, eyes[1].mAt), 0.5f), eyes[0].mTurn};
    if (!sOriginSet)
    {
        // In the fake run the origin stays where the headset's is, so that the poses given are the ones seen.
        sOrigin = sState == kFake ? Pose() : Pose{head.mAt, YawTurn(YawOf(head.mTurn))};
        sOriginSet = true;
    }
    Controller hands[2];
    if (sState == kFake)
    {
        FakeHands(hands);
    }
    else
    {
        ReadHands(hands);
    }
    for (int hand = 0; hand < 2; hand++)
    {
        hands[hand].mGrip = Relative(sOrigin, hands[hand].mGrip);
        hands[hand].mAim = Relative(sOrigin, hands[hand].mAim);
        hands[hand].mSpeed = Turn(Inverse(sOrigin.mTurn), hands[hand].mSpeed);
        sRig.mHand[hand] = hands[hand];
    }
    sRig.mHead = Relative(sOrigin, head);
    sRig.mFrame++;
    sRigReady = true;
}

// The headset's frame, begun once for each of the game's frames by whoever needs it first.
bool EnsureFrame()
{
    if (sState == kUntried)
    {
        Init();
    }
    else if (sState == kNoHeadset && ++sRetry % 240 == 0)
    {
        OpenSession();
    }
    if (sState == kFake)
    {
        if (!sFrameBegun)
        {
            FakeViews();
            MakeRig();
            const char* pRate = getenv("REG2_VR_FAKE_HZ"); // a screen's rate for the eyes' size to keep up with
            sPeriodMs = pRate && atof(pRate) > 0.0 ? static_cast<float>(1000.0 / atof(pRate)) : 0.0f;
            sFrameBegun = sShouldRender = true;
        }
        return true;
    }
#if defined(REG2_VR_VULKAN)
    if (!sFrameBegun && (sState == kSession || sState == kNoHeadset || sState == kOtherRenderer))
    {
        FollowRenderer();
    }
#endif
    if (sState != kSession)
    {
        return false;
    }
    if (sFrameBegun)
    {
        return true;
    }
    PollEvents();
    if (sState != kSession || !sRunning)
    {
        return false;
    }
    XrFrameWaitInfo waitInfo = {XR_TYPE_FRAME_WAIT_INFO};
    XrFrameState frame = {XR_TYPE_FRAME_STATE};
    if (XR_FAILED(xr.xrWaitFrame(sSession, &waitInfo, &frame)))
    {
        return false;
    }
    XrFrameBeginInfo beginInfo = {XR_TYPE_FRAME_BEGIN_INFO};
    if (XR_FAILED(xr.xrBeginFrame(sSession, &beginInfo)))
    {
        return false;
    }
    sFrameBegun = true;
    sDisplayTime = frame.predictedDisplayTime;
    sPeriodMs = static_cast<float>(static_cast<double>(frame.predictedDisplayPeriod) * 1e-6);
    sShouldRender = frame.shouldRender == XR_TRUE;
    sRigReady = false;
    if (sShouldRender)
    {
        XrViewLocateInfo locate = {XR_TYPE_VIEW_LOCATE_INFO};
        locate.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        locate.displayTime = sDisplayTime;
        locate.space = sSpace;
        XrViewState state = {XR_TYPE_VIEW_STATE};
        XrView blank = {XR_TYPE_VIEW};
        XrView views[2] = {blank, blank};
        uint32_t count = 0;
        const XrSpaceLocationFlags valid = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
        if (XR_FAILED(xr.xrLocateViews(sSession, &locate, &state, 2, &count, views)) || count != 2 ||
            (state.viewStateFlags & valid) != valid)
        {
            // No pose this frame (the headset is off the head): nothing is drawn for it.
            sShouldRender = false;
        }
        else
        {
            sViews[0] = views[0];
            sViews[1] = views[1];
            MakeRig();
        }
    }
    return true;
}

// The rectangle of `srcFbo` into the headset's picture, turned the right way up: the game's frame has its top row
// first, an OpenXR picture its bottom row. Through a texture of the rectangle's size, so a multisampled frame resolves
// and the picture is scaled with a filter.
bool CopyToChain(GLRenderer* pRenderer, GLuint srcFbo, int x, int y, int width, int height, Chain* pChain, bool alpha,
                 float dark, float vignette, const float* pTint = nullptr)
{
    if (width <= 0 || height <= 0 || pChain->mImages.empty())
    {
        return false;
    }
    const GLFuncs& gl = Gl();
    uint32_t index = 0;
    if (pChain->mHandle != XR_NULL_HANDLE)
    {
        XrSwapchainImageAcquireInfo acquire = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        if (XR_FAILED(xr.xrAcquireSwapchainImage(pChain->mHandle, &acquire, &index)) ||
            (pChain->mShared < 0 && index >= pChain->mImages.size()))
        {
            return false;
        }
        XrSwapchainImageWaitInfo wait = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout = XR_INFINITE_DURATION;
        if (XR_FAILED(xr.xrWaitSwapchainImage(pChain->mHandle, &wait)))
        {
            XrSwapchainImageReleaseInfo release = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xr.xrReleaseSwapchainImage(pChain->mHandle, &release);
            return false;
        }
    }
#if defined(REG2_VR_VULKAN)
    if (pChain->mShared >= 0)
    {
        VulkanBridge::BeforeDraw(pChain->mShared);
    }
#endif
    GLint viewport[4] = {0, 0, 0, 0};
    GLint drawFbo = 0, readFbo = 0;
    gl.glGetIntegerv(GL_VIEWPORT, viewport);
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
    gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    // OpenGL ES copies a multisampled frame only to the very same place: from its corner, and the rest is cut off below.
    const int midW = x + width, midH = y + height;
    const bool eye = srcFbo == sEyeFbo && sEyeTex && midW == sEyeTexW && midH == sEyeTexH; // a plain picture: read where it is
    if (!eye && (sMidW != midW || sMidH != midH))
    {
        if (sMidTex)
        {
            gl.glDeleteTextures(1, &sMidTex);
        }
        sMidTex = MakeTexture(midW, midH, GL_RGBA8);
        sMidW = midW;
        sMidH = midH;
    }
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (!eye)
    {
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sMidFbo);
        gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sMidTex, 0);
        gl.glBlitFramebuffer(0, 0, midW, midH, 0, 0, midW, midH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }

    const GLuint image = pChain->mImages[pChain->mShared >= 0 ? 0 : index];
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sOutFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image, 0);
    gl.glViewport(0, 0, pChain->mW, pChain->mH);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_CULL_FACE);
    gl.glDepthMask(GL_FALSE);
    if (pChain->mSrgb && !sEs)
    {
        gl.glEnable(GL_FRAMEBUFFER_SRGB); // OpenGL ES always encodes into an sRGB target
    }
    gl.glUseProgram(sProgram);
    gl.glUniform1i(sImageLoc, 0);
    gl.glUniform1f(sFlipLoc, 1.0f);
    gl.glUniform1f(sLinearLoc, pChain->mSrgb ? 1.0f : 0.0f);
    gl.glUniform1f(sAlphaLoc, alpha ? 1.0f : 0.0f);
    gl.glUniform2f(sShadeLoc, dark, vignette);
    gl.glUniform4f(sTintLoc, pTint ? pTint[0] : 0.0f, pTint ? pTint[1] : 0.0f, pTint ? pTint[2] : 0.0f, pTint ? pTint[3] : 0.0f);
    // Before the turn the right way up, so the rows over the rectangle are the last ones.
    gl.glUniform4f(sCropLoc, static_cast<float>(x) / static_cast<float>(midW), 0.0f, static_cast<float>(width) / static_cast<float>(midW),
                   static_cast<float>(height) / static_cast<float>(midH));
    gl.glBindSampler(0, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, eye ? sEyeTex : sMidTex);
    gl.glBindVertexArray(sVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(0);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    if (pChain->mSrgb && !sEs)
    {
        gl.glDisable(GL_FRAMEBUFFER_SRGB);
    }
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    gl.glDepthMask(GL_TRUE);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFbo));
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFbo));
    gl.glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    pChain->mLast = image;
#if defined(REG2_VR_VULKAN)
    if (pChain->mShared >= 0)
    {
        VulkanBridge::AfterDraw(pChain->mShared, index);
    }
#endif
    if (pChain->mHandle != XR_NULL_HANDLE)
    {
        XrSwapchainImageReleaseInfo release = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xr.xrReleaseSwapchainImage(pChain->mHandle, &release);
    }
    if (pRenderer)
    {
        pRenderer->SetClipRect(0.0f, 0.0f, static_cast<f32>(pRenderer->LogicalWidth()),
                               static_cast<f32>(pRenderer->LogicalHeight()));
        pRenderer->InvalidateState();
    }
    return true;
}

void DumpChain(const Chain& chain, const std::string& path)
{
    if (!chain.mLast)
    {
        return;
    }
    const GLFuncs& gl = Gl();
    std::vector<unsigned char> pixels(static_cast<size_t>(chain.mW) * static_cast<size_t>(chain.mH) * 4);
    GLint previous = 0;
    gl.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, sOutFbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, chain.mLast, 0);
    gl.glReadPixels(0, 0, chain.mW, chain.mH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous));
    // The picture is stored the OpenXR way, bottom row first.
    const bool ok = PortPass3D::SavePng(path.c_str(), pixels, chain.mW, chain.mH, true);
    fprintf(stderr, "[vr] dump %dx%d to %s (%s)\n", chain.mW, chain.mH, path.c_str(), ok ? "ok" : "failed");
}

// The eyes' pictures, as wide and as tall as the symmetric lens needs for the headset's own sharpness.
bool MakeEyeChains(const float side[2], const float rise[2])
{
    if (sEyeChain[0].mHandle != XR_NULL_HANDLE || !sEyeChain[0].mImages.empty())
    {
        return true;
    }
    for (int eye = 0; eye < 2; eye++)
    {
        const XrFovf& fov = sViews[eye].fov;
        const float ownWide = tanf(-fov.angleLeft) + tanf(fov.angleRight), ownTall = tanf(fov.angleUp) + tanf(-fov.angleDown);
        int width = static_cast<int>(static_cast<float>(sEyeWant[0]) * 2.0f * side[eye] / ownWide);
        int height = static_cast<int>(static_cast<float>(sEyeWant[1]) * 2.0f * rise[eye] / ownTall);
        width = width > sEyeMost[0] ? sEyeMost[0] : width;
        height = height > sEyeMost[1] ? sEyeMost[1] : height;
        if (!MakeChain(&sEyeChain[eye], width, height, true))
        {
            sState = kOff;
            sRunning = false;
            return false;
        }
    }
    LogText("[vr] eyes: %dx%d pixels each\n", sEyeChain[0].mW, sEyeChain[0].mH);
    return true;
}

float HudWide()
{
    return sMenuOpen ? kMenuWide : sHudWide;
}

// The HUD's layer hangs ahead of the player and comes along when he has turned away from it.
void PlaceHud()
{
    const float head = YawOf(sRig.mHead.mTurn);
    if (sMenuOpen)
    {
        // The menu stands still in the room, so that a hand can point at it, till the player turns his back on it.
        const Vec off = Sub(sHudPose.mAt, sRig.mHead.mAt);
        const float away = sqrtf(off.x * off.x + off.z * off.z);
        if (!sMenuPlaced || fabsf(WrapAngle(atan2f(-off.x, -off.z) - head)) > 1.3f || away < 0.6f || away > 3.2f)
        {
            const Quat straight = YawTurn(head);
            sHudPose = {Add(sRig.mHead.mAt, Turn(straight, {0.0f, -0.08f, -kMenuAway})), straight};
            sMenuPlaced = true;
        }
        sHudPlaced = false;
        return;
    }
    static Uint64 sLast;
    const Uint64 now = SDL_GetTicksNS();
    const float dt = sLast ? fminf(static_cast<float>(now - sLast) * 1e-9f, 0.1f) : 0.0f;
    sLast = now;
    static bool sComing;
    const float gap = WrapAngle(head - sHudYaw);
    sComing = fabsf(gap) > 0.50f || (sComing && fabsf(gap) > 0.04f);
    if (!sHudPlaced)
    {
        sHudYaw = head;
        sHudPlaced = true;
    }
    else if (sComing)
    {
        sHudYaw = WrapAngle(sHudYaw + gap * (1.0f - expf(-dt / 0.18f)));
    }
    const Quat turn = YawTurn(sHudYaw);
    sHudPose = {Add(sRig.mHead.mAt, Turn(turn, {0.0f, -0.06f, -sHudAway})), turn};
}

// The flat screen stands where the head looked as it came up, and moves only once the player has turned his back on it.
void PlaceScreen()
{
    const Pose head = Absolute(sOrigin, sRig.mHead);
    const float yaw = YawOf(head.mTurn);
    const float gap = WrapAngle(yaw - YawOf(sScreenPose.mTurn));
    if (sScreenPlaced && fabsf(gap) < 1.2f)
    {
        return;
    }
    const Quat turn = YawTurn(yaw);
    sScreenPose = {Add(head.mAt, Turn(turn, {0.0f, 0.0f, -kScreenAway})), turn};
    sScreenPlaced = true;
}

// A square of pixels made here (display-encoded, premultiplied, the top row first) into a chain of that size.
void PixelsToChain(GLRenderer* pRenderer, const std::vector<unsigned char>& pixels, Chain* pChain)
{
    const GLFuncs& gl = Gl();
    GLuint tex = MakeTexture(pChain->mW, pChain->mH, GL_RGBA8), fbo = 0;
    gl.glBindTexture(GL_TEXTURE_2D, tex);
    gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pChain->mW, pChain->mH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    GLint previous = 0;
    gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous);
    gl.glGenFramebuffers(1, &fbo);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    gl.glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previous));
    CopyToChain(pRenderer, fbo, 0, 0, pChain->mW, pChain->mH, pChain, true, 0.0f, 0.0f);
    gl.glDeleteFramebuffers(1, &fbo);
    gl.glDeleteTextures(1, &tex);
}

// The colour the eyes' edges take on: a wound's red goes before the mood's.
void EyeTint(float out[4])
{
    const float hurt = 0.70f * sHurt;
    const bool wound = hurt > sMood[3];
    out[0] = wound ? 0.72f : sMood[0];
    out[1] = wound ? 0.02f : sMood[1];
    out[2] = wound ? 0.02f : sMood[2];
    out[3] = wound ? hurt : sMood[3];
}

// SetShade's two and the tint over an eye the game does not shade itself: black and the colour, as thick as the copy
// shader's own (MakeProgram) makes them. The headset mixes light, not the picture's encoded values, hence the power.
bool MakeShade(GLRenderer* pRenderer)
{
    float tint[4];
    EyeTint(tint);
    if (sShadeChain.mImages.empty() && !MakeChain(&sShadeChain, kPointerSize, kPointerSize))
    {
        return false;
    }
    std::vector<unsigned char> pixels(kPointerSize * kPointerSize * 4);
    for (int y = 0; y < kPointerSize; y++)
    {
        for (int x = 0; x < kPointerSize; x++)
        {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(kPointerSize) - 0.5f;
            const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kPointerSize) - 0.5f;
            const float from = 1.05f - 0.65f * sVignette;
            const float t = fminf(fmaxf((sqrtf(u * u + v * v) * 2.0f - from) / 0.30f, 0.0f), 1.0f);
            const float light = (1.0f - sDark) * (1.0f - sVignette * t * t * (3.0f - 2.0f * t));
            const float outer = fminf(fmaxf((sqrtf(u * u + v * v) * 2.0f - 0.30f) / 0.90f, 0.0f), 1.0f);
            const float tinted = tint[3] * (0.10f + 0.90f * outer * outer * (3.0f - 2.0f * outer));
            const float cover = 1.0f - powf(light * (1.0f - tinted), 2.2f); // of the picture's light
            unsigned char* pPixel = &pixels[static_cast<size_t>(y * kPointerSize + x) * 4];
            for (int c = 0; c < 3 && cover > 0.0f; c++)
            {
                // Weighted with the cover, as the whole layer is; the colour itself by its share of it.
                pPixel[c] = static_cast<unsigned char>(tint[c] * powf(tinted / fmaxf(cover, tinted), 1.0f / 2.2f) * cover * 255.0f + 0.5f);
            }
            pPixel[3] = static_cast<unsigned char>(cover * 255.0f + 0.5f);
        }
    }
    PixelsToChain(pRenderer, pixels, &sShadeChain);
    return true;
}

// The beam in the picture's left half, see-through at its far end (the top), and the dot in the right half.
void MakePointer(GLRenderer* pRenderer)
{
    if (!sPointerChain.mImages.empty() || !MakeChain(&sPointerChain, kPointerSize, kPointerSize))
    {
        return;
    }
    std::vector<unsigned char> pixels(kPointerSize * kPointerSize * 4);
    for (int y = 0; y < kPointerSize; y++)
    {
        for (int x = 0; x < kPointerSize; x++)
        {
            const int half = kPointerSize / 2;
            const float u = (static_cast<float>(x % half) + 0.5f) / static_cast<float>(half) * 2.0f - 1.0f;
            float alpha, white;
            if (x < half)
            {
                const float along = (static_cast<float>(y) + 0.5f) / static_cast<float>(kPointerSize); // 0 at the far end
                alpha = (1.0f - u * u) * (0.12f + 0.68f * along);
                white = 0.35f;
            }
            else
            {
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kPointerSize) * 2.0f - 1.0f;
                const float out = sqrtf(u * u + v * v);
                alpha = fminf(fmaxf((0.94f - out) * 12.0f, 0.0f), 1.0f);
                white = out < 0.55f ? 1.0f : 0.0f;
            }
            const float colour[3] = {0.90f + 0.10f * white, 0.16f + 0.84f * white, 0.14f + 0.86f * white};
            unsigned char* pOut = &pixels[static_cast<size_t>(y * kPointerSize + x) * 4];
            for (int i = 0; i < 3; i++)
            {
                pOut[i] = static_cast<unsigned char>(colour[i] * alpha * 255.0f + 0.5f);
            }
            pOut[3] = static_cast<unsigned char>(alpha * 255.0f + 0.5f);
        }
    }
    PixelsToChain(pRenderer, pixels, &sPointerChain);
}

// Where the HUD's layer hangs, and how wide it is: ahead of the player, or as a sheet on the left wrist's panel, which it
// opens with. The messages are at the picture's foot, so they stand right over the dial.
Pose HudPlace(float shape, float* pWide)
{
    if (HudAhead())
    {
        *pWide = HudWide();
        return sHudPose;
    }
    const WristPanel& panel = sWrist[0];
    *pWide = panel.mWide * kWordsWide * panel.mOpen;
    const float up = (panel.mWide * static_cast<float>(kWristTall) / static_cast<float>(kWristWide) * panel.mOpen + *pWide * shape) * 0.5f;
    return {Add(panel.mAt.mAt, Turn(panel.mAt.mTurn, {0.0f, up, 0.0f})), panel.mAt.mTurn};
}

// A picture that stands in the player's space: its part of the swapchain (0..1 across it) and its size in metres.
struct Sheet
{
    const char* mName;
    const Chain* mChain;
    float mFrom, mTo;
    Pose mAt;
    float mWide, mTall;
};

constexpr int kMostSheets = 6;
int Sheets(Sheet out[kMostSheets])
{
    int count = 0;
    if (sWristDrawn && !sMenuOpen)
    {
        const float all = static_cast<float>(kWristWide * 2 + kTagWide), panelPart = static_cast<float>(kWristWide) / all;
        if (sTag.mOpen > 0.03f) // first: a wrist held before it hides it
        {
            out[count++] = {"tag", &sWristChain, 2.0f * panelPart, 1.0f, sTag.mAt, sTag.mWide, sTag.mWide * static_cast<float>(kWristTall) / static_cast<float>(kTagWide)};
        }
        for (int hand = 0; hand < 2; hand++)
        {
            const WristPanel& panel = sWrist[hand];
            if (panel.mOpen > 0.03f)
            {
                const float tall = panel.mWide * static_cast<float>(kWristTall) / static_cast<float>(kWristWide);
                // It grows out of the arm.
                out[count++] = {hand ? "wrist1" : "wrist0", &sWristChain, static_cast<float>(hand) * panelPart, static_cast<float>(hand + 1) * panelPart, panel.mAt, panel.mWide * panel.mOpen, tall * panel.mOpen};
            }
        }
    }
    if (sPieDrawn && !sMenuOpen && sPie.mOpen > 0.03f)
    {
        out[count++] = {"pie", &sPieChain, 0.0f, 1.0f, sPie.mAt, sPie.mWide * sPie.mOpen, sPie.mWide * sPie.mOpen};
    }
    if (sPointerOn && !sPointerChain.mImages.empty())
    {
        const Vec way = Sub(sPointTo, sPointFrom), middle = Scale(Add(sPointFrom, sPointTo), 0.5f);
        const float length = Length(way);
        if (length > 0.05f)
        {
            // The beam's own length is its up; it shows the head its face.
            const Vec up = Scale(way, 1.0f / length);
            const Vec look = Unit(Sub(middle, sRig.mHead.mAt));
            const Vec ahead = Unit(Sub(look, Scale(up, Dot(look, up))));
            out[count++] = {"beam", &sPointerChain, 0.0f, 0.5f, {middle, Facing(ahead, up)}, 0.007f, length};
        }
        const Quat turn = Facing(Unit(Sub(sPointTo, sRig.mHead.mAt)), {0.0f, 1.0f, 0.0f});
        const float size = sPointerPressed ? 0.026f : 0.036f;
        out[count++] = {"dot", &sPointerChain, 0.5f, 1.0f, {sPointTo, turn}, size, size};
    }
    return count;
}

// Where everything of the frame hangs, for the check that puts the pictures together (build tests).
void DumpPlaces(const std::string& path, bool eyes, bool quad)
{
    FILE* pFile = fopen(path.c_str(), "w");
    if (!pFile)
    {
        return;
    }
    const auto line = [pFile](const char* pName, const Pose& p, float a, float b, float c, float d)
    {
        fprintf(pFile, "%s %.5f %.5f %.5f %.6f %.6f %.6f %.6f %.5f %.5f %.5f %.5f\n", pName, p.mAt.x, p.mAt.y, p.mAt.z, p.mTurn.x, p.mTurn.y,
                p.mTurn.z, p.mTurn.w, a, b, c, d);
    };
    for (int eye = 0; eye < 2 && eyes; eye++)
    {
        line(eye ? "eye1" : "eye0", Relative(sOrigin, P(sViews[eye].pose)), tanf(sEyeFov[eye].angleRight), tanf(sEyeFov[eye].angleUp), 0.0f, 0.0f);
    }
    if (quad)
    {
        float wide = kScreenWide;
        const Pose at = eyes ? HudPlace(sShape, &wide) : Relative(sOrigin, sScreenPose);
        line(eyes ? "hud" : "quad", at, wide, wide * sShape, 0.0f, 1.0f);
    }
    Sheet sheets[kMostSheets];
    const int count = Sheets(sheets);
    for (int i = 0; i < count; i++)
    {
        line(sheets[i].mName, sheets[i].mAt, sheets[i].mWide, sheets[i].mTall, sheets[i].mFrom, sheets[i].mTo);
    }
    fclose(pFile);
}

// What a frame costs the card: the time from its first pass to its last, by the card's own clock.
class CardClock
{
public:
    // Null when the driver has no such clock.
    bool Ready()
    {
        if (mTried)
        {
            return mReady;
        }
        mTried = true;
        const bool plain = SDL_GL_ExtensionSupported("GL_ARB_timer_query"), es = SDL_GL_ExtensionSupported("GL_EXT_disjoint_timer_query");
        const auto find = [&](auto* pTo, const char* pName) {
            void* p = plain ? reinterpret_cast<void*>(SDL_GL_GetProcAddress(pName)) : nullptr;
            if (!p)
            {
                p = reinterpret_cast<void*>(SDL_GL_GetProcAddress((std::string(pName) + "EXT").c_str()));
            }
            *pTo = reinterpret_cast<std::remove_reference_t<decltype(*pTo)>>(p);
            return p != nullptr;
        };
        mReady = (plain || es) && find(&mGen, "glGenQueries") && find(&mCounter, "glQueryCounter") && find(&mGet32, "glGetQueryObjectuiv") &&
                 find(&mGet, "glGetQueryObjectui64v");
        if (mReady)
        {
            mGen(kRing * 2, &mQueries[0][0]);
        }
        return mReady;
    }
    void Start()
    {
        if (Ready() && !mOpen)
        {
            mCounter(mQueries[mFrame % kRing][0], kTimestamp);
            mOpen = true;
        }
    }
    // The oldest frame's time in milliseconds, or 0 when there is none yet.
    float Stop()
    {
        if (!mOpen)
        {
            return 0.0f;
        }
        mOpen = false;
        mCounter(mQueries[mFrame % kRing][1], kTimestamp);
        mFrame++;
        if (mFrame < kRing)
        {
            return 0.0f;
        }
        const GLuint* pOld = mQueries[mFrame % kRing];
        GLuint done = 0;
        mGet32(pOld[1], 0x8867 /* GL_QUERY_RESULT_AVAILABLE */, &done);
        if (!done)
        {
            return 0.0f; // rather a frame unmeasured than one that waits
        }
        unsigned long long from = 0, to = 0;
        mGet(pOld[0], 0x8866 /* GL_QUERY_RESULT */, &from);
        mGet(pOld[1], 0x8866, &to);
        return to > from ? static_cast<float>(static_cast<double>(to - from) * 1e-6) : 0.0f;
    }

private:
    static constexpr int kRing = 5;
    static constexpr GLenum kTimestamp = 0x8E28;
    void(APIENTRY* mGen)(GLsizei, GLuint*) = nullptr;
    void(APIENTRY* mCounter)(GLuint, GLenum) = nullptr;
    void(APIENTRY* mGet32)(GLuint, GLenum, GLuint*) = nullptr;
    void(APIENTRY* mGet)(GLuint, GLenum, unsigned long long*) = nullptr;
    GLuint mQueries[kRing][2] = {};
    int mFrame = 0;
    bool mTried = false, mReady = false, mOpen = false;
};
CardClock sCard;
EyeScale sEyeScale;
Uint64 sEyesFrom;

// The pictures' size after what the last frames cost.
void PaceEyes()
{
    float waited = 0.0f;
    const float gpu = sVulkan ? PortVk3D::EyeFrameMs(&waited) : sCard.Stop();
    const float cpu = static_cast<float>(SDL_GetTicksNS() - sEyesFrom) * 1e-6f - waited;
    static const bool sOff = getenv("REG2_VR_PACE") && getenv("REG2_VR_PACE")[0] == '0';
    if (sOff || gpu <= 0.0f)
    {
        return;
    }
    const float was = sEyeScale.Now();
    if (sEyeScale.Update(gpu, cpu, sPeriodMs))
    {
        PortPass3D::SetEyeScale(sEyeScale.Now());
        LogText("[vr] eyes at %.0f%% of their size, were at %.0f%% (the card takes %.1f ms, a frame is %.1f ms)\n", sEyeScale.Now() * 100.0f,
                was * 100.0f, gpu, sPeriodMs);
    }
}

float sEyePart[2][4]; // what each eye sees of its picture (PortPass3D::SetEyePart)

int BlurSteps();

// REG2_VR_WHOLE=1 draws the whole pictures again, to compare.
bool PartsOnly()
{
    const char* pWhole = getenv("REG2_VR_WHOLE");
    return BlurSteps() == 0 && !(pWhole && *pWhole == '1');
}

// The window shows what the right eye sees, cut to its own shape, under the HUD that is in `fbo` already.
void MirrorUnder(GLRenderer* pRenderer, GLuint fbo, int width, int height)
{
    const GLFuncs& gl = Gl();
    GLuint picture = sEyeTex;
    float partW = 1.0f, partH = 1.0f; // how much of it was drawn
    int eyeW = sEyeTexW, eyeH = sEyeTexH;
#if defined(REG2_VR_VULKAN)
    if (sVulkan)
    {
        picture = VulkanBridge::LastMirror();
        eyeW = sEyeDrawnW;
        eyeH = sEyeDrawnH;
        partW = static_cast<float>(eyeW) / static_cast<float>(sEyeChain[1].mW);
        partH = static_cast<float>(eyeH) / static_cast<float>(sEyeChain[1].mH);
    }
#endif
    if (!picture || eyeW <= 0 || eyeH <= 0)
    {
        return;
    }
    GLint viewport[4] = {0, 0, 0, 0};
    GLint previous = 0;
    gl.glGetIntegerv(GL_VIEWPORT, viewport);
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    const GLenum one[1] = {GL_COLOR_ATTACHMENT0};
    gl.glDrawBuffers(1, one);
    gl.glViewport(0, 0, width, height);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_CULL_FACE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glEnable(GL_BLEND);
    gl.glBlendEquation(GL_FUNC_ADD);
    gl.glBlendFuncSeparate(GL_ONE_MINUS_DST_ALPHA, GL_ONE, GL_ONE, GL_ONE);
    gl.glUseProgram(sProgram);
    gl.glUniform1i(sImageLoc, 0);
    gl.glUniform1f(sFlipLoc, 0.0f);
    gl.glUniform1f(sLinearLoc, 0.0f);
    gl.glUniform1f(sAlphaLoc, 0.0f);
    gl.glUniform2f(sShadeLoc, sDark, 0.0f);
    gl.glUniform4f(sTintLoc, 0.0f, 0.0f, 0.0f, 0.0f);
    const float shape = static_cast<float>(width) / static_cast<float>(height);
    // Of the eye's picture the part that was drawn; its first row is the top one.
    float part[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    if (PartsOnly())
    {
        part[0] = sEyePart[1][0], part[1] = 1.0f - sEyePart[1][3], part[2] = sEyePart[1][2], part[3] = 1.0f - sEyePart[1][1];
    }
    const float partWide = part[2] - part[0], partTall = part[3] - part[1];
    const float own = static_cast<float>(eyeW) * partWide / (static_cast<float>(eyeH) * partTall);
    const float wide = shape > own ? 1.0f : shape / own, tall = shape > own ? own / shape : 1.0f;
    gl.glUniform4f(sCropLoc, (part[0] + (1.0f - wide) * 0.5f * partWide) * partW, (part[1] + (1.0f - tall) * 0.5f * partTall) * partH,
                   wide * partWide * partW, tall * partTall * partH);
    gl.glBindSampler(0, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, picture);
    gl.glBindVertexArray(sVao);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    gl.glBindVertexArray(0);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glDisable(GL_BLEND);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(previous));
    gl.glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    pRenderer->InvalidateState();
}
} // namespace

void Ask(bool on)
{
    sAsked = on ? 1 : 0;
}

bool Wanted()
{
    static int sWanted = -1, sWantedFor = -2;
    if (sWantedFor != sAsked)
    {
        const char* pEnv = getenv("REG2_VR");
        const bool given = pEnv && pEnv[0];
        if (Fake() || given || sAsked >= 0)
        {
            sWanted = Fake() || (given ? pEnv[0] != '0' : sAsked == 1) ? 1 : 0;
        }
        else if (getenv("REG2_3D_HIDDEN"))
        {
            sWanted = 0; // a hidden test run stays out of the headset somebody may be wearing
        }
        else
        {
            const char* pWhy = "";
            sWanted = StartedFromHeadset(&pWhy) ? 1 : 0;
            LogText("[vr] %s: %s\n", pWhy, sWanted ? "the game plays in the headset" : "the game plays on the window");
        }
    }
    sWantedFor = sAsked;
    return sWanted == 1 && sState != kOff;
}

bool NeedsDesktopGl()
{
#if defined(_WIN32)
    return false; // desktop OpenGL comes first there anyway
#else
    return Wanted() && !Fake() && OpenLoader() && !Offers(XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME) &&
           Offers(XR_KHR_OPENGL_ENABLE_EXTENSION_NAME);
#endif
}

bool TakesVulkan()
{
#if defined(REG2_VR_VULKAN)
    return !Fake();
#else
    return false;
#endif
}

bool HoldsVulkan()
{
    return sVulkan && sSession != XR_NULL_HANDLE;
}

bool Opening()
{
    return Wanted() && sState == kSession && !(sRunning && sShouldRender);
}

bool Running()
{
    return Wanted() && (sRunning || sState == kFake);
}

bool ReadRig(Rig* pRig)
{
    if (!Wanted() || !sRigReady)
    {
        return false;
    }
    *pRig = sRig;
    return true;
}

void MoveOrigin(const Vec& by, float yaw)
{
    const Pose old = sOrigin;
    sOrigin.mAt = Add(sOrigin.mAt, Turn(sOrigin.mTurn, by));
    if (yaw != 0.0f)
    {
        // Round the head: it stays where it is and the room turns.
        const Vec head = Turn(sOrigin.mTurn, sRig.mHead.mAt);
        const Vec pivot = Add(sOrigin.mAt, head);
        const Quat turn = YawTurn(yaw);
        sOrigin.mAt = Add(pivot, Turn(turn, Sub(sOrigin.mAt, pivot)));
        sOrigin.mTurn = Mul(turn, sOrigin.mTurn);
    }
    if (sRigReady)
    {
        // The frame under way goes on from there (as Recentre).
        for (Controller& hand : sRig.mHand)
        {
            hand.mGrip = Relative(sOrigin, Absolute(old, hand.mGrip));
            hand.mAim = Relative(sOrigin, Absolute(old, hand.mAim));
        }
        sRig.mHead = Relative(sOrigin, Absolute(old, sRig.mHead));
    }
}

void Recentre(bool turn)
{
    if (!sRigReady)
    {
        sOriginSet = false;
        return;
    }
    const Pose old = sOrigin;
    const Pose head = Absolute(old, sRig.mHead);
    sOrigin.mAt = head.mAt;
    if (turn)
    {
        sOrigin.mTurn = YawTurn(YawOf(head.mTurn));
    }
    // The frame under way goes on from there.
    for (Controller& hand : sRig.mHand)
    {
        hand.mGrip = Relative(sOrigin, Absolute(old, hand.mGrip));
        hand.mAim = Relative(sOrigin, Absolute(old, hand.mAim));
    }
    sRig.mHead = Relative(sOrigin, head);
    sHudPlaced = sMenuPlaced = false;
}

void Buzz(int hand, float strength, float seconds)
{
    if (getenv("REG2_VR_DEBUG"))
    {
        fprintf(stderr, "[vr] buzz %s %.2f for %.3f s\n", hand ? "right" : "left", strength, seconds);
    }
    if (sState != kSession || !sRunning || !sActionsReady || strength * sBuzzScale <= 0.0f)
    {
        return;
    }
    XrHapticActionInfo info = {XR_TYPE_HAPTIC_ACTION_INFO};
    info.action = sAction[kActBuzz];
    info.subactionPath = sHandPath[hand != 0];
    XrHapticVibration shake = {XR_TYPE_HAPTIC_VIBRATION};
    shake.duration = static_cast<XrDuration>(seconds * 1e9f);
    shake.frequency = XR_FREQUENCY_UNSPECIFIED;
    shake.amplitude = fminf(strength * sBuzzScale, 1.0f);
    xr.xrApplyHapticFeedback(sSession, &info, reinterpret_cast<const XrHapticBaseHeader*>(&shake));
}

void SetHud(float wide, float away)
{
    sHudWide = wide;
    sHudAway = away;
}

void SetHudAhead(bool ahead)
{
    sHudIsAhead = ahead;
}

bool HudAhead()
{
    return sHudIsAhead || sMenuOpen;
}

void SetBuzz(float scale)
{
    sBuzzScale = scale;
}

void SetHeight(float metres)
{
    sHeight = metres;
}

void SetShade(float dark, float vignette)
{
    sDark = dark < 0.0f ? 0.0f : (dark > 1.0f ? 1.0f : dark);
    sVignette = vignette < 0.0f ? 0.0f : (vignette > 1.0f ? 1.0f : vignette);
}

void SetHurt(float strength)
{
    sHurtNext = strength < 0.0f ? 0.0f : (strength > 1.0f ? 1.0f : strength);
}

void SetMood(float red, float green, float blue, float strength)
{
    sMood[0] = red;
    sMood[1] = green;
    sMood[2] = blue;
    sMood[3] = strength;
}

void SetMenu(bool open)
{
    sMenuPlaced = sMenuPlaced && open;
    sMenuOpen = open;
}

bool PointAt(const Pose& aim, float* pU, float* pV, Vec* pHit)
{
    if (!Running() || !sRigReady || (sEyesShown && !sMenuPlaced))
    {
        return false;
    }
    const Pose sheet = sEyesShown ? sHudPose : Relative(sOrigin, sScreenPose);
    const float wide = sEyesShown ? HudWide() : kScreenWide;
    const Pose from = Relative(sheet, aim);
    const Vec way = Turn(from.mTurn, {0.0f, 0.0f, -1.0f});
    if (from.mAt.z < 0.02f || way.z > -0.05f)
    {
        return false;
    }
    const float t = from.mAt.z / -way.z;
    const Vec hit = {from.mAt.x + way.x * t, from.mAt.y + way.y * t, 0.0f};
    *pU = 0.5f + hit.x / wide;
    *pV = 0.5f - hit.y / (wide * sShape);
    *pHit = Add(sheet.mAt, Turn(sheet.mTurn, hit));
    return *pU >= 0.0f && *pU <= 1.0f && *pV >= 0.0f && *pV <= 1.0f;
}

int ControllerKind()
{
    if (const char* pFake = getenv("REG2_VR_FAKE_PAD")) // the test's: 0..3
    {
        return atoi(pFake) & 3;
    }
    static int sKind;
    static Uint64 sAsked;
    const Uint64 now = SDL_GetTicks();
    if (Fake() || sSession == XR_NULL_HANDLE || (sAsked && now < sAsked + 1000))
    {
        return sKind;
    }
    sAsked = now;
    static const struct
    {
        const char* mPath;
        int mKind;
    } kProfiles[] = {{"/interaction_profiles/oculus/touch_controller", 0},
                     {"/interaction_profiles/meta/touch_controller_plus", 0},
                     {"/interaction_profiles/valve/index_controller", 1},
                     {"/interaction_profiles/microsoft/motion_controller", 2},
                     {"/interaction_profiles/htc/vive_controller", 3}};
    for (int hand = 0; hand < 2; hand++)
    {
        XrInteractionProfileState state = {XR_TYPE_INTERACTION_PROFILE_STATE};
        if (XR_FAILED(xr.xrGetCurrentInteractionProfile(sSession, sHandPath[hand], &state)) || state.interactionProfile == XR_NULL_PATH)
        {
            continue;
        }
        for (const auto& profile : kProfiles)
        {
            XrPath path = XR_NULL_PATH;
            if (XR_SUCCEEDED(xr.xrStringToPath(sInstance, profile.mPath, &path)) && path == state.interactionProfile)
            {
                sKind = profile.mKind;
                return sKind;
            }
        }
    }
    return sKind;
}

void SetPointer(bool on, const Vec& from, const Vec& to, bool pressed)
{
    sPointerOn = on;
    sPointFrom = from;
    sPointTo = to;
    sPointerPressed = pressed;
}

void SetWrist(int hand, const Pose& at, float wide, float open)
{
    sWrist[hand != 0] = {at, wide, open};
}

void SetTag(const Pose& at, float wide, float open)
{
    sTag = {at, wide, open};
}

bool WristOpen(int hand)
{
    return sHudOpen && !sMenuOpen && sWrist[hand != 0].mOpen > 0.03f;
}

namespace
{
// What the HUD has drawn in a rectangle of the frame, into a chain of its own; the HUD itself begins on a clear layer again.
bool TakePart(GLRenderer* pRenderer, Chain* pChain, int wide, int tall, float x, float y, float width, float height)
{
    if (!sHudOpen || !pRenderer || pRenderer->LogicalWidth() <= 0)
    {
        return false;
    }
    pRenderer->FlushPending();
    pRenderer->BindSceneTarget();
    bool taken = false;
    if (!pChain->mImages.empty() || MakeChain(pChain, wide, tall))
    {
        GLint fbo = 0;
        Gl().glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
        const float scale = static_cast<float>(pRenderer->TargetWidth()) / static_cast<float>(pRenderer->LogicalWidth());
        const auto pixels = [scale](float v) { return static_cast<int>(v * scale + 0.5f); };
        taken = CopyToChain(pRenderer, static_cast<GLuint>(fbo), pixels(x), pixels(y), pixels(width), pixels(height), pChain, true, 0.0f, 0.0f);
    }
    BeginHud(pRenderer);
    return taken;
}
} // namespace

void TakeWrist(GLRenderer* pRenderer, float width, float height)
{
    sWristDrawn = TakePart(pRenderer, &sWristChain, kWristWide * 2 + kTagWide, kWristTall, 0.0f, 0.0f, width, height);
}

void SetPie(const Pose& at, float wide, float open)
{
    sPie = {at, wide, open};
}

bool PieShown()
{
    return sHudOpen && !sMenuOpen && sPie.mOpen > 0.03f;
}

void TakePie(GLRenderer* pRenderer, float x, float y, float side)
{
    sPieDrawn = TakePart(pRenderer, &sPieChain, kPieSide, kPieSide, x, y, side, side);
}

PortPass3D::Vec3 WayInLevel(const Vec& way)
{
    return {way.x * sBaseRight.mX + way.y * sBaseUp.mX - way.z * sBaseAhead.mX,
            way.x * sBaseRight.mY + way.y * sBaseUp.mY - way.z * sBaseAhead.mY,
            way.x * sBaseRight.mZ + way.y * sBaseUp.mZ - way.z * sBaseAhead.mZ};
}

PortPass3D::Vec3 PlaceInLevel(const Vec& at)
{
    const PortPass3D::Vec3 way = WayInLevel(at);
    return {sBaseEye.mX + way.mX * sBaseScale, sBaseEye.mY + way.mY * sBaseScale, sBaseEye.mZ + way.mZ * sBaseScale};
}

Vec FromLevel(const PortPass3D::Vec3& at)
{
    const float inv = sBaseScale > 0.0f ? 1.0f / sBaseScale : 0.0f;
    const float x = (at.mX - sBaseEye.mX) * inv, y = (at.mY - sBaseEye.mY) * inv, z = (at.mZ - sBaseEye.mZ) * inv;
    return {x * sBaseRight.mX + y * sBaseRight.mY + z * sBaseRight.mZ, x * sBaseUp.mX + y * sBaseUp.mY + z * sBaseUp.mZ,
            -(x * sBaseAhead.mX + y * sBaseAhead.mY + z * sBaseAhead.mZ)};
}

bool OnHud(const PortPass3D::Vec3& at, float* pX, float* pY)
{
    // The line from the head to the place, where it meets the layer.
    const Pose toHud = Relative(sHudPose, {sRig.mHead.mAt, {}});
    const Vec from = toHud.mAt;
    const Vec to = Relative(sHudPose, {FromLevel(at), {}}).mAt;
    const float along = from.z - to.z;
    if (along < 1e-3f)
    {
        return false;
    }
    const float t = from.z / along;
    *pX = 0.5f + (from.x + (to.x - from.x) * t) / HudWide();
    *pY = 0.5f - (from.y + (to.y - from.y) * t) / sHudTall;
    return true;
}

bool HeadCamera(PortPass3D::Camera* pCamera, float cellsPerMetre, float pitch, float roll)
{
    sEyesReady = false;
    if (!Wanted() || !pCamera || !EnsureFrame() || !sShouldRender)
    {
        return false;
    }
    // The game's frame of reference at the eye: its heading, levelled. The game's own up and down look is left out,
    // the head does that. Right, up and ahead of it are the headset's +x, +y and -z.
    float rx = pCamera->mRight.mX, ry = pCamera->mRight.mY;
    const float length = sqrtf(rx * rx + ry * ry);
    if (length < 1e-4f)
    {
        return false;
    }
    rx /= length;
    ry /= length;
    // The game's frame is left-handed: ahead = right x up.
    sBaseRight = {rx, ry, 0.0f};
    sBaseAhead = {ry, -rx, 0.0f};
    sBaseUp = {0.0f, 0.0f, 1.0f};
    if (pitch != 0.0f || roll != 0.0f)
    {
        // The whole space tips with it: first up or down about its right, then to a side about its ahead.
        const float pc = cosf(pitch), ps = sinf(pitch), rc = cosf(roll), rs = sinf(roll);
        const PortPass3D::Vec3 ahead = {sBaseAhead.mX * pc, sBaseAhead.mY * pc, ps};
        const PortPass3D::Vec3 up = {-sBaseAhead.mX * ps, -sBaseAhead.mY * ps, pc}, right = sBaseRight;
        sBaseAhead = ahead;
        sBaseRight = {right.mX * rc - up.mX * rs, right.mY * rc - up.mY * rs, -up.mZ * rs};
        sBaseUp = {up.mX * rc + right.mX * rs, up.mY * rc + right.mY * rs, up.mZ * rc};
    }
    sBaseEye = pCamera->mEye;
    sBaseEye.mX += sBaseUp.mX * sHeight * cellsPerMetre;
    sBaseEye.mY += sBaseUp.mY * sHeight * cellsPerMetre;
    sBaseEye.mZ += sBaseUp.mZ * sHeight * cellsPerMetre;
    sBaseScale = cellsPerMetre;
    float tanSide = 0.0f, tanUp = 0.0f, sides[2], rises[2];
    for (int eye = 0; eye < 2; eye++)
    {
        const XrFovf& fov = sViews[eye].fov;
        const float side = fmaxf(tanf(-fov.angleLeft), tanf(fov.angleRight));
        const float rise = fmaxf(tanf(fov.angleUp), tanf(-fov.angleDown));
        // The shaders' projection is symmetric, so the eye is drawn with the wider of each pair of angles and the
        // headset is told so: it takes the part it shows.
        sEyeFov[eye] = {-atanf(side), atanf(side), atanf(rise), -atanf(rise)};
        tanSide = fmaxf(tanSide, side);
        tanUp = fmaxf(tanUp, rise);
        PortPass3D::Camera& camera = sEyeCamera[eye];
        camera = *pCamera;
        Pose own = Relative(sOrigin, P(sViews[eye].pose));
        if (sState == kFake)
        {
            FakePose("REG2_VR_LOOKFROM", &own); // the test's: the player seen from another place of his room
        }
        camera.mEye = PlaceInLevel(own.mAt);
        camera.mRight = WayInLevel(Turn(own.mTurn, {1.0f, 0.0f, 0.0f}));
        camera.mUp = WayInLevel(Turn(own.mTurn, {0.0f, 1.0f, 0.0f}));
        camera.mFwd = WayInLevel(Turn(own.mTurn, {0.0f, 0.0f, -1.0f}));
        sides[eye] = side;
        rises[eye] = rise;
        // What the eye sees of the symmetric picture, and a little round it for the turn of the head till the picture is shown.
        const float around = 0.025f;
        sEyePart[eye][0] = fmaxf(0.5f + 0.5f * tanf(fov.angleLeft) / side - around, 0.0f);
        sEyePart[eye][1] = fmaxf(0.5f + 0.5f * tanf(fov.angleDown) / rise - around, 0.0f);
        sEyePart[eye][2] = fminf(0.5f + 0.5f * tanf(fov.angleRight) / side + around, 1.0f);
        sEyePart[eye][3] = fminf(0.5f + 0.5f * tanf(fov.angleUp) / rise + around, 1.0f);
        camera.mTanHalfFov = rise;
        camera.mAspect = side / rise;
        camera.mValid = true;
    }
    if (!MakeEyeChains(sides, rises))
    {
        return false;
    }
    PortPass3D::SetEyeSize(sEyeChain[0].mW, sEyeChain[0].mH);
    PortPass3D::SetEyeScale(sEyeScale.Now());
    sEyesFrom = SDL_GetTicksNS();
    if (!sVulkan)
    {
        sCard.Start();
    }
    PlaceHud();
    // The camera of the frame itself, which the culling, the shadows and the sound go by: between the eyes, looking
    // the first eye's way, a little wider than either so that nothing an eye sees is left out.
    *pCamera = sEyeCamera[0];
    pCamera->mEye = {(sEyeCamera[0].mEye.mX + sEyeCamera[1].mEye.mX) * 0.5f,
                     (sEyeCamera[0].mEye.mY + sEyeCamera[1].mEye.mY) * 0.5f,
                     (sEyeCamera[0].mEye.mZ + sEyeCamera[1].mEye.mZ) * 0.5f};
    pCamera->mTanHalfFov = tanUp * 1.1f;
    pCamera->mAspect = tanSide / tanUp;
    sEyesReady = true;
    return true;
}

bool EyesReady()
{
    return sEyesReady;
}

PortPass3D::Camera EyeCamera(int eye)
{
    return sEyeCamera[eye != 0 ? 1 : 0];
}

namespace
{
// How many times the eye's picture is halved, and drawn up again from there.
int BlurSteps()
{
    return static_cast<int>(ceilf(sBlur * static_cast<float>(kBlurSteps) - 0.01f));
}

// One step of the blur, down to half the size or up to twice it: vulkan3d/eye_blur.comp.glsl has the same for Vulkan.
struct BlurProgram
{
    GLuint mProgram = 0;
    GLint mTexel = -1, mUp = -1;
    bool mTried = false;

    bool Ready()
    {
        if (!mTried)
        {
            mTried = true;
            mProgram = LinkOver("uniform sampler2D uFrom;\n"
                                "uniform vec2 uTexel;\n"
                                "uniform float uUp;\n"
                                "in vec2 vUv;\n"
                                "out vec4 oColour;\n"
                                "vec4 At(float x, float y) { return texture(uFrom, vUv + vec2(x, y) * uTexel); }\n"
                                "void main()\n"
                                "{\n"
                                "    if (uUp < 0.5)\n"
                                "    {\n"
                                "        oColour = (At(0.0, 0.0) * 4.0 + At(-1.0, -1.0) + At(1.0, -1.0) + At(-1.0, 1.0) + At(1.0, 1.0)) / 8.0;\n"
                                "        return;\n"
                                "    }\n"
                                "    vec4 sum = At(-1.0, 0.0) + At(1.0, 0.0) + At(0.0, -1.0) + At(0.0, 1.0);\n"
                                "    sum += 2.0 * (At(-0.5, -0.5) + At(0.5, -0.5) + At(-0.5, 0.5) + At(0.5, 0.5));\n"
                                "    oColour = sum / 12.0;\n"
                                "}\n",
                                "blur");
            if (mProgram)
            {
                mTexel = Gl().glGetUniformLocation(mProgram, "uTexel");
                mUp = Gl().glGetUniformLocation(mProgram, "uUp");
            }
        }
        return mProgram != 0;
    }
};
BlurProgram sBlurProgram;

// The finished picture of an eye (sEyeFbo), copied to half its size, filtered down from there and up again. Vulkan does the
// same in EyeBlur (vk3d_eye_blur.inl).
void BlurEye(int steps)
{
    if (steps <= 0 || !sBlurProgram.Ready())
    {
        return;
    }
    const GLFuncs& gl = Gl();
    GLint drawFbo = 0, readFbo = 0, viewport[4] = {0, 0, 0, 0};
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
    gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    gl.glGetIntegerv(GL_VIEWPORT, viewport);
    const auto wide = [](int i) { return PortPass3D::EyeBlurSide(sEyeTexW, i); };
    const auto tall = [](int i) { return PortPass3D::EyeBlurSide(sEyeTexH, i); };
    if (sBlurW != sEyeTexW || sBlurH != sEyeTexH)
    {
        for (int i = 0; i < kBlurSteps; i++)
        {
            if (sBlurTex[i])
            {
                gl.glDeleteTextures(1, &sBlurTex[i]);
            }
            else
            {
                gl.glGenFramebuffers(1, &sBlurFbo[i]);
            }
            sBlurTex[i] = MakeTexture(wide(i + 1), tall(i + 1), GL_RGBA8);
            gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sBlurFbo[i]);
            gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sBlurTex[i], 0);
        }
        sBlurW = sEyeTexW;
        sBlurH = sEyeTexH;
    }
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_CULL_FACE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    const auto copy = [&](GLuint from, int fromStep, GLuint to, int toStep) {
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
        gl.glBlitFramebuffer(0, 0, wide(fromStep), tall(fromStep), 0, 0, wide(toStep), tall(toStep), GL_COLOR_BUFFER_BIT, GL_LINEAR);
    };
    copy(sEyeFbo, 0, sBlurFbo[0], 1);
    gl.glUseProgram(sBlurProgram.mProgram);
    gl.glBindSampler(0, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindVertexArray(sVao);
    const auto filter = [&](int from, int to) {
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sBlurFbo[to]);
        gl.glViewport(0, 0, wide(to + 1), tall(to + 1));
        gl.glBindTexture(GL_TEXTURE_2D, sBlurTex[from]);
        gl.glUniform2f(sBlurProgram.mTexel, 1.0f / static_cast<float>(wide(from + 1)), 1.0f / static_cast<float>(tall(from + 1)));
        gl.glUniform1f(sBlurProgram.mUp, to < from ? 1.0f : 0.0f);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    };
    for (int i = 1; i < steps; i++)
    {
        filter(i - 1, i);
    }
    for (int i = steps - 1; i > 0; i--)
    {
        filter(i, i - 1);
    }
    gl.glBindVertexArray(0);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glUseProgram(0);
    copy(sBlurFbo[0], 1, sEyeFbo, 0);
    gl.glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFbo));
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFbo));
}
} // namespace

void BeginEye(int eye)
{
    if (eye == 0)
    {
        static Uint64 sLast;
        const Uint64 now = SDL_GetTicksNS();
        const float by = static_cast<float>(now - sLast) * 1e-9f / 0.18f;
        sLast = now;
        sBlur = sMenuOpen ? fminf(sBlur + by, 1.0f) : fmaxf(sBlur - by, 0.0f);
        PortPass3D::SetEyeBlur(BlurSteps());
    }
    const Chain& chain = sEyeChain[eye != 0 ? 1 : 0];
    if (sEyeTexW != chain.mW || sEyeTexH != chain.mH)
    {
        if (sEyeTex)
        {
            Gl().glDeleteTextures(1, &sEyeTex);
        }
        sEyeTex = MakeTexture(chain.mW, chain.mH, GL_RGBA8);
        sEyeTexW = chain.mW;
        sEyeTexH = chain.mH;
        GLint previous = 0;
        Gl().glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous);
        Gl().glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sEyeFbo);
        Gl().glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sEyeTex, 0);
        Gl().glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(previous));
    }
    if (PartsOnly() && !sVulkan)
    {
        const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        GLint previous = 0;
        Gl().glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous);
        Gl().glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sEyeFbo);
        Gl().glDisable(GL_SCISSOR_TEST);
        Gl().glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        Gl().glClearBufferfv(GL_COLOR, 0, black);
        Gl().glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(previous));
    }
    PortPass3D::SetEyeTarget(sEyeFbo);
    // Not under an open menu: its blur would bring the undrawn part in.
    PortPass3D::SetEyePart(PartsOnly() ? sEyePart[eye != 0 ? 1 : 0] : nullptr);
#if defined(REG2_VR_VULKAN)
    if (!sVulkan)
    {
        return;
    }
    // The renderer's shot goes straight into the headset's picture, the right eye's into the window's copy as well. (What
    // OpenGL still draws is the first frame's, before the renderer has shown that it works.)
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (XR_FAILED(xr.xrAcquireSwapchainImage(chain.mHandle, &acquire, &index)))
    {
        return;
    }
    sEyeAcquired = true;
    XrSwapchainImageWaitInfo wait = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    if (XR_SUCCEEDED(xr.xrWaitSwapchainImage(chain.mHandle, &wait)) && index < chain.mPictures.size())
    {
        PortPass3D::SetEyeImage(eye, chain.mPictures[index], eye ? VulkanBridge::NextMirror(chain.mW, chain.mH) : 0, chain.mW,
                                chain.mH);
    }
#endif
}

void SubmitEye(int eye, GLRenderer* pRenderer)
{
    PortPass3D::SetEyeTarget(0);
    PortPass3D::SetEyePart(nullptr);
    if (sVulkan)
    {
        const bool drawn = PortPass3D::DropEyeImage(&sEyeDrawnW, &sEyeDrawnH);
        if (sEyeAcquired)
        {
            XrSwapchainImageReleaseInfo release = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            const bool released = XR_SUCCEEDED(xr.xrReleaseSwapchainImage(sEyeChain[eye].mHandle, &release));
            sEyeSubmitted[eye] = drawn && released && sEyesReady;
        }
        sEyeAcquired = false;
        if (eye == 1)
        {
            PaceEyes();
        }
        return;
    }
    if (!sEyesReady || !pRenderer || eye < 0 || eye > 1)
    {
        return;
    }
    BlurEye(BlurSteps());
    float tint[4];
    EyeTint(tint);
    sEyeSubmitted[eye] = CopyToChain(pRenderer, sEyeFbo, 0, 0, sEyeTexW, sEyeTexH, &sEyeChain[eye], false, sDark, sVignette, tint);
    if (eye == 1)
    {
        PaceEyes();
    }
}

void BeginHud(GLRenderer* pRenderer)
{
    if (!sEyesReady || !pRenderer)
    {
        return;
    }
    pRenderer->FlushPending();
    pRenderer->BindSceneTarget();
    const GLFuncs& gl = Gl();
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    gl.glClear(GL_COLOR_BUFFER_BIT);
    pRenderer->SetLayerAlpha(true);
    pRenderer->SetClipRect(0.0f, 0.0f, static_cast<f32>(pRenderer->LogicalWidth()),
                           static_cast<f32>(pRenderer->LogicalHeight()));
    pRenderer->InvalidateState();
    sHudOpen = true;
}

void EndScene(GLRenderer* pRenderer, unsigned int fbo, int width, int height)
{
    if (!Wanted() || !pRenderer || !EnsureFrame())
    {
        return;
    }
    const bool eyes = sEyesReady && sEyeSubmitted[0] && sEyeSubmitted[1];
    sEyesShown = eyes;
    bool quad = false;
    if (width <= 0 || height <= 0)
    {
        width = pRenderer->TargetWidth();
        height = pRenderer->TargetHeight();
    }
    const float shape = height > 0 && width > 0 ? static_cast<float>(height) / static_cast<float>(width) : 0.5625f;
    if (sHudOpen)
    {
        pRenderer->SetLayerAlpha(false);
        pRenderer->InvalidateState();
        sHudOpen = false;
    }
    sShape = shape;
    if (sShouldRender && sPointerOn)
    {
        MakePointer(pRenderer);
    }
    // Asked for by the HUD, drawn after the eyes: it goes with the next frame's, and ends when the HUD stops asking.
    sHurt = sHurtNext;
    sHurtNext = 0.0f;
    const bool tinted = sHurt > 0.0f || sMood[3] > 0.0f;
    const bool shaded = sVulkan && eyes && sShouldRender && (sDark > 0.0f || sVignette > 0.0f || tinted) && MakeShade(pRenderer);
    if (sShouldRender && eyes)
    {
        // What the game drew over the eyes hangs ahead of the player; the window gets the right eye's picture
        // (the last one drawn) under it.
        quad = (HudAhead() || sWrist[0].mOpen > 0.03f) && CopyToChain(pRenderer, fbo, 0, 0, width, height, &sQuadChain, true, 0.0f, 0.0f);
        MirrorUnder(pRenderer, fbo, width, height);
        sHudTall = HudWide() * shape;
        sScreenPlaced = false;
    }
    else if (sShouldRender)
    {
        // No first-person picture this frame (the menu, a loading screen, the view from above): the frame as the
        // window shows it, on a flat screen ahead.
        quad = CopyToChain(pRenderer, fbo, 0, 0, width, height, &sQuadChain, false, 0.0f, 0.0f);
        PlaceScreen();
        sHudPlaced = false;
        PortPass3D::SetEyeSize(0, 0);
    }
    if (sState == kFake)
    {
        const char* pDump = getenv("REG2_VR_DUMP");
        const char* pAfter = getenv("REG2_VR_DUMP_AFTER"); // so many frames first (the main menu)
        if (pDump && pDump[0] && sRig.mFrame > static_cast<unsigned>(pAfter ? atoi(pAfter) : 0))
        {
            const std::string prefix = pDump;
            if (eyes)
            {
                DumpChain(sEyeChain[0], prefix + "_eye0.png");
                DumpChain(sEyeChain[1], prefix + "_eye1.png");
            }
            if (quad)
            {
                DumpChain(sQuadChain, prefix + (eyes ? "_hud.png" : "_quad.png"));
            }
            if (sWristDrawn)
            {
                DumpChain(sWristChain, prefix + "_wrist.png");
            }
            if (sPieDrawn)
            {
                DumpChain(sPieChain, prefix + "_pie.png");
            }
            if (sPointerOn && !sPointerChain.mImages.empty())
            {
                sPointerChain.mLast = sPointerChain.mImages[0];
                DumpChain(sPointerChain, prefix + "_pointer.png");
            }
            DumpPlaces(prefix + "_places.txt", eyes, quad);
            SDL_setenv_unsafe("REG2_VR_DUMP", "", 1);
        }
    }
    else
    {
        XrCompositionLayerProjectionView blank = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        XrCompositionLayerProjectionView views[2] = {blank, blank};
        XrCompositionLayerProjection projection = {XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        XrCompositionLayerQuad screen = {XR_TYPE_COMPOSITION_LAYER_QUAD};
        XrCompositionLayerProjectionView shadeViews[2] = {blank, blank};
        XrCompositionLayerProjection shade = {XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        const XrCompositionLayerBaseHeader* pLayers[3 + kMostSheets] = {};
        XrCompositionLayerQuad blankQuad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
        XrCompositionLayerQuad sheetLayers[kMostSheets] = {blankQuad, blankQuad, blankQuad, blankQuad, blankQuad, blankQuad};
        uint32_t layerCount = 0;
        if (eyes)
        {
            for (int eye = 0; eye < 2; eye++)
            {
                views[eye].pose = sViews[eye].pose;
                views[eye].fov = sEyeFov[eye];
                views[eye].subImage.swapchain = sEyeChain[eye].mHandle;
                views[eye].subImage.imageRect.extent = {sVulkan ? sEyeDrawnW : sEyeChain[eye].mW, sVulkan ? sEyeDrawnH : sEyeChain[eye].mH};
                shadeViews[eye] = views[eye];
                shadeViews[eye].subImage.swapchain = sShadeChain.mHandle;
                shadeViews[eye].subImage.imageRect.extent = {sShadeChain.mW, sShadeChain.mH};
            }
            projection.space = sSpace;
            projection.viewCount = 2;
            projection.views = views;
            pLayers[layerCount++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&projection);
            if (shaded)
            {
                shade.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
                shade.space = sSpace;
                shade.viewCount = 2;
                shade.views = shadeViews;
                pLayers[layerCount++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&shade);
            }
        }
        if (quad)
        {
            // The HUD's colours are weighted with their cover already (premultiplied).
            screen.layerFlags = eyes ? XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT : 0;
            screen.space = sSpace;
            screen.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            screen.subImage.swapchain = sQuadChain.mHandle;
            screen.subImage.imageRect.extent = {sQuadChain.mW, sQuadChain.mH};
            float wide = kScreenWide;
            const Pose at = eyes ? HudPlace(shape, &wide) : Pose();
            screen.pose = X(eyes ? Absolute(sOrigin, at) : sScreenPose);
            screen.size = {wide, wide * shape};
            pLayers[layerCount++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&screen);
        }
        Sheet sheets[kMostSheets];
        const int sheetCount = sShouldRender && layerCount ? Sheets(sheets) : 0;
        for (int i = 0; i < sheetCount; i++)
        {
            const Sheet& sheet = sheets[i];
            XrCompositionLayerQuad& layer = sheetLayers[i];
            layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            layer.space = sSpace;
            layer.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            layer.subImage.swapchain = sheet.mChain->mHandle;
            layer.subImage.imageRect.offset = {static_cast<int32_t>(sheet.mFrom * static_cast<float>(sheet.mChain->mW)), 0};
            layer.subImage.imageRect.extent = {static_cast<int32_t>((sheet.mTo - sheet.mFrom) * static_cast<float>(sheet.mChain->mW)), sheet.mChain->mH};
            layer.pose = X(Absolute(sOrigin, sheet.mAt));
            layer.size = {sheet.mWide, sheet.mTall};
            pLayers[layerCount++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
        }
        XrFrameEndInfo end = {XR_TYPE_FRAME_END_INFO};
        end.displayTime = sDisplayTime;
        end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        end.layerCount = layerCount;
        end.layers = layerCount ? pLayers : nullptr;
        const XrResult result = xr.xrEndFrame(sSession, &end);
        if (XR_FAILED(result))
        {
            static int sLogged;
            if (sLogged++ < 5)
            {
                Log("xrEndFrame failed", result);
            }
        }
    }
    sFrameBegun = sEyesReady = false;
    sEyeSubmitted[0] = sEyeSubmitted[1] = false;
    sEyeChain[0].mLast = sEyeChain[1].mLast = sQuadChain.mLast = 0;
    sWristDrawn = sPieDrawn = false;
    sWristChain.mLast = sPieChain.mLast = 0;
}
} // namespace PortVR

#endif // REG2_VR
