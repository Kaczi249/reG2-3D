// reG2-3D, PLAN-VR stage 2: the OpenXR session (see xr_session.hpp).
#if defined(REG2_VR)

#include "xr_session.hpp"

#include "gl_funcs.hpp"
#include "gl_renderer.hpp"

#define EGL_NO_X11
#define MESA_EGL_NO_X11_HEADERS
#include <EGL/egl.h>
#define XR_USE_GRAPHICS_API_OPENGL
#define XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_PLATFORM_EGL
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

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
    X(xrLocateViews)
struct Loader
{
    PFN_xrGetInstanceProcAddr mGetProc = nullptr;
#define X(name) PFN_##name name = nullptr;
    REG2_XR_FUNCS(X)
#undef X
    PFN_xrGetOpenGLGraphicsRequirementsKHR xrGetOpenGLGraphicsRequirementsKHR = nullptr;
    PFN_xrGetOpenGLESGraphicsRequirementsKHR xrGetOpenGLESGraphicsRequirementsKHR = nullptr;
};
Loader xr;

// One picture the headset takes: the runtime's swapchain, or in the fake run a texture of our own.
struct Chain
{
    XrSwapchain mHandle = XR_NULL_HANDLE;
    int mW = 0, mH = 0;
    bool mSrgb = false;
    std::vector<GLuint> mImages;
    GLuint mLast = 0; // the image written this frame (the fake run's dump reads it)
};

enum
{
    kOff = -1,     // not asked for, or it failed: the game plays on its window
    kUntried = 0,
    kNoHeadset = 1, // the runtime answers but has no headset yet: asked again every few seconds
    kSession = 2,
    kFake = 3,
};
int sState = kUntried;
bool sEs;                // the game's context is OpenGL ES
XrInstance sInstance = XR_NULL_HANDLE;
XrSystemId sSystem = XR_NULL_SYSTEM_ID;
XrSession sSession = XR_NULL_HANDLE;
XrSpace sSpace = XR_NULL_HANDLE;
bool sRunning;           // between xrBeginSession and xrEndSession
Chain sEyeChain[2], sQuadChain;

// This frame.
bool sFrameBegun, sShouldRender, sEyesReady, sEyeSubmitted[2];
XrTime sDisplayTime;
XrView sViews[2];
XrFovf sEyeFov[2];       // what is drawn and handed over: symmetric, covering the headset's own
PortPass3D::Camera sEyeCamera[2];
int sRetry;

// The copy into the headset's pictures.
GLuint sMidTex, sMidFbo, sOutFbo, sProgram, sVao;
GLint sImageLoc = -1, sFlipLoc = -1, sLinearLoc = -1;
int sMidW, sMidH;

const GLFuncs& Gl()
{
    return PortPass3D::Funcs();
}

void Log(const char* pText, long long value = 0)
{
    fprintf(stderr, "[vr] %s (%lld)\n", pText, value);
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
    xr.mGetProc(sInstance, "xrGetOpenGLESGraphicsRequirementsKHR",
                reinterpret_cast<PFN_xrVoidFunction*>(&xr.xrGetOpenGLESGraphicsRequirementsKHR));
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

bool MakeProgram()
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
    // The game's picture is display-encoded bytes. An sRGB target encodes what is written to it, so the picture is
    // decoded first (uLinear) and comes out of the headset's picture as the same bytes.
    const char* pFrag = "uniform sampler2D uImage;\n"
                        "uniform float uFlip;\n"
                        "uniform float uLinear;\n"
                        "in vec2 vUv;\n"
                        "out vec4 oColour;\n"
                        "void main()\n"
                        "{\n"
                        "    vec3 c = texture(uImage, vec2(vUv.x, mix(vUv.y, 1.0 - vUv.y, uFlip))).rgb;\n"
                        "    vec3 lin = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));\n"
                        "    oColour = vec4(mix(c, lin, uLinear), 1.0);\n"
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
            fprintf(stderr, "[vr] the copy shader does not compile: %s\n", text);
            return false;
        }
    }
    sProgram = gl.glCreateProgram();
    gl.glAttachShader(sProgram, shaders[0]);
    gl.glAttachShader(sProgram, shaders[1]);
    gl.glLinkProgram(sProgram);
    gl.glDeleteShader(shaders[0]);
    gl.glDeleteShader(shaders[1]);
    GLint ok = 0;
    gl.glGetProgramiv(sProgram, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        Log("the copy shader does not link");
        return false;
    }
    sImageLoc = gl.glGetUniformLocation(sProgram, "uImage");
    sFlipLoc = gl.glGetUniformLocation(sProgram, "uFlip");
    sLinearLoc = gl.glGetUniformLocation(sProgram, "uLinear");
    gl.glGenVertexArrays(1, &sVao);
    gl.glGenFramebuffers(1, &sMidFbo);
    gl.glGenFramebuffers(1, &sOutFbo);
    return true;
}

bool MakeChain(Chain* pChain, int width, int height)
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
            if (formats[i] == (want == 0 ? GL_SRGB8_ALPHA8 : GL_RGBA8))
            {
                format = formats[i];
                found = true;
            }
        }
    }
    if (!found)
    {
        Log("neither SRGB8_ALPHA8 nor RGBA8 is offered, taking the runtime's first format", format);
    }
    pChain->mSrgb = format == GL_SRGB8_ALPHA8;
    XrSwapchainCreateInfo info = {XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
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
    uint32_t images = 0;
    xr.xrEnumerateSwapchainImages(pChain->mHandle, 0, &images, nullptr);
    // The OpenGL and the OpenGL ES image records have the same layout; only the type tag differs.
    XrSwapchainImageOpenGLKHR blank = {sEs ? XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR : XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR};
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
    if (sEs && xr.xrGetOpenGLESGraphicsRequirementsKHR)
    {
        XrGraphicsRequirementsOpenGLESKHR needs = {XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
        xr.xrGetOpenGLESGraphicsRequirementsKHR(sInstance, sSystem, &needs);
    }
    else if (!sEs && xr.xrGetOpenGLGraphicsRequirementsKHR)
    {
        XrGraphicsRequirementsOpenGLKHR needs = {XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR};
        xr.xrGetOpenGLGraphicsRequirementsKHR(sInstance, sSystem, &needs);
    }
    XrGraphicsBindingEGLMNDX binding = {XR_TYPE_GRAPHICS_BINDING_EGL_MNDX};
    binding.getProcAddress = reinterpret_cast<PFN_xrEglGetProcAddressMNDX>(SDL_EGL_GetProcAddress);
    binding.display = static_cast<EGLDisplay>(SDL_EGL_GetCurrentDisplay());
    binding.config = static_cast<EGLConfig>(SDL_EGL_GetCurrentConfig());
    binding.context = static_cast<EGLContext>(SDL_GL_GetCurrentContext());
    XrSessionCreateInfo sessionInfo = {XR_TYPE_SESSION_CREATE_INFO};
    sessionInfo.next = &binding;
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
    for (int eye = 0; eye < 2; eye++)
    {
        if (!MakeChain(&sEyeChain[eye], static_cast<int>(views[eye].recommendedImageRectWidth),
                       static_cast<int>(views[eye].recommendedImageRectHeight)))
        {
            return false;
        }
    }
    if (!MakeChain(&sQuadChain, 1920, 1080))
    {
        return false;
    }
    fprintf(stderr, "[vr] session made: %dx%d an eye, %s pictures, OpenGL%s\n", sEyeChain[0].mW, sEyeChain[0].mH,
            sEyeChain[0].mSrgb ? "sRGB" : "plain", sEs ? " ES" : "");
    sState = kSession;
    return true;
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
        MakeChain(&sEyeChain[0], 1024, 1120);
        MakeChain(&sEyeChain[1], 1024, 1120);
        MakeChain(&sQuadChain, 1280, 720);
        Log("fake headset: a fixed head pose and pictures of our own, no runtime");
        return;
    }
    if (!SDL_EGL_GetCurrentDisplay())
    {
        Log("the game's OpenGL context is not an EGL one (run on Wayland, or with SDL_VIDEO_FORCE_EGL=1)");
        return;
    }
    SDL_SharedObject* pLoader = SDL_LoadObject("libopenxr_loader.so.1");
    if (!pLoader)
    {
        Log("no OpenXR loader (libopenxr_loader.so.1): the game plays on the window");
        return;
    }
    xr.mGetProc = reinterpret_cast<PFN_xrGetInstanceProcAddr>(SDL_LoadFunction(pLoader, "xrGetInstanceProcAddr"));
    if (!xr.mGetProc)
    {
        Log("the OpenXR loader has no xrGetInstanceProcAddr");
        return;
    }
    xr.mGetProc(XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties",
                reinterpret_cast<PFN_xrVoidFunction*>(&xr.xrEnumerateInstanceExtensionProperties));
    xr.mGetProc(XR_NULL_HANDLE, "xrCreateInstance", reinterpret_cast<PFN_xrVoidFunction*>(&xr.xrCreateInstance));
    if (!xr.xrEnumerateInstanceExtensionProperties || !xr.xrCreateInstance)
    {
        Log("the OpenXR loader gives no entry points");
        return;
    }
    uint32_t count = 0;
    XrResult result = xr.xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr);
    XrExtensionProperties blank = {XR_TYPE_EXTENSION_PROPERTIES};
    std::vector<XrExtensionProperties> offered(count, blank);
    if (XR_FAILED(result) ||
        XR_FAILED(xr.xrEnumerateInstanceExtensionProperties(nullptr, count, &count, offered.data())))
    {
        Log("no OpenXR runtime is active: the game plays on the window", result);
        return;
    }
    const char* pApi = sEs ? XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME : XR_KHR_OPENGL_ENABLE_EXTENSION_NAME;
    const char* pWanted[2] = {XR_MNDX_EGL_ENABLE_EXTENSION_NAME, pApi};
    for (const char* pName : pWanted)
    {
        bool has = false;
        for (const XrExtensionProperties& ext : offered)
        {
            has = has || !strcmp(ext.extensionName, pName);
        }
        if (!has)
        {
            fprintf(stderr, "[vr] the OpenXR runtime lacks %s: the game plays on the window\n", pName);
            return;
        }
    }
    XrInstanceCreateInfo info = {XR_TYPE_INSTANCE_CREATE_INFO};
    snprintf(info.applicationInfo.applicationName, XR_MAX_APPLICATION_NAME_SIZE, "reG2-3D");
    info.applicationInfo.applicationVersion = 1;
    info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    info.enabledExtensionCount = 2;
    info.enabledExtensionNames = pWanted;
    result = xr.xrCreateInstance(&info, &sInstance);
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
        fprintf(stderr, "[vr] OpenXR runtime: %s\n", properties.runtimeName);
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
                Log("the headset is off");
            }
            else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING)
            {
                sRunning = false;
                sState = kOff;
                Log("the headset's session is over: the game plays on the window");
            }
        }
        else if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)
        {
            sRunning = false;
            sState = kOff;
            Log("the OpenXR runtime is going away: the game plays on the window");
        }
        event = {XR_TYPE_EVENT_DATA_BUFFER};
    }
}

XrQuaternionf Multiply(const XrQuaternionf& a, const XrQuaternionf& b)
{
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

XrVector3f Rotate(const XrQuaternionf& q, const XrVector3f& v)
{
    const XrVector3f u = {q.x, q.y, q.z};
    const XrVector3f t = {u.y * v.z - u.z * v.y + q.w * v.x, u.z * v.x - u.x * v.z + q.w * v.y,
                          u.x * v.y - u.y * v.x + q.w * v.z};
    return {v.x + 2.0f * (u.y * t.z - u.z * t.y), v.y + 2.0f * (u.z * t.x - u.x * t.z),
            v.z + 2.0f * (u.x * t.y - u.y * t.x)};
}

// REG2_VR_FAKE=<yaw,pitch,roll,x,y,z>: the head turned left, up and tilted to the right by those degrees, that many
// metres right, up and back of where it began. Read every frame, so the test API's "env" moves the head.
void FakeViews()
{
    float v[6] = {0, 0, 0, 0, 0, 0};
    const char* pText = getenv("REG2_VR_FAKE");
    for (int i = 0; i < 6 && pText && *pText; i++)
    {
        v[i] = static_cast<float>(atof(pText));
        const char* pComma = strchr(pText, ',');
        pText = pComma ? pComma + 1 : nullptr;
    }
    const float k = 3.14159265f / 360.0f; // half an angle, in radians
    const XrQuaternionf yaw = {0.0f, sinf(v[0] * k), 0.0f, cosf(v[0] * k)};
    const XrQuaternionf pitch = {sinf(v[1] * k), 0.0f, 0.0f, cosf(v[1] * k)};
    const XrQuaternionf roll = {0.0f, 0.0f, -sinf(v[2] * k), cosf(v[2] * k)};
    const XrQuaternionf q = Multiply(Multiply(yaw, pitch), roll);
    for (int eye = 0; eye < 2; eye++)
    {
        const XrVector3f side = Rotate(q, {eye == 0 ? -0.032f : 0.032f, 0.0f, 0.0f});
        sViews[eye].pose.orientation = q;
        sViews[eye].pose.position = {v[3] + side.x, v[4] + side.y, v[5] + side.z};
        // About a Quest 3's: wider to the outside and downwards.
        const float outer = 0.94f, inner = 0.70f;
        sViews[eye].fov = {eye == 0 ? -outer : -inner, eye == 0 ? inner : outer, 0.75f, -0.87f};
    }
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
            sFrameBegun = sShouldRender = true;
        }
        return true;
    }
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
    sShouldRender = frame.shouldRender == XR_TRUE;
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
        }
    }
    return true;
}

// The rectangle of `srcFbo` into the headset's picture, turned the right way up: the game's frame has its top row
// first, an OpenXR picture its bottom row. Through a texture of the rectangle's size, so a multisampled frame resolves
// and the picture is scaled with a filter.
bool CopyToChain(GLRenderer* pRenderer, GLuint srcFbo, int x, int y, int width, int height, Chain* pChain)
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
        if (XR_FAILED(xr.xrAcquireSwapchainImage(pChain->mHandle, &acquire, &index)) || index >= pChain->mImages.size())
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
    GLint viewport[4] = {0, 0, 0, 0};
    GLint drawFbo = 0, readFbo = 0;
    gl.glGetIntegerv(GL_VIEWPORT, viewport);
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
    gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    if (sMidW != width || sMidH != height)
    {
        if (sMidTex)
        {
            gl.glDeleteTextures(1, &sMidTex);
        }
        sMidTex = MakeTexture(width, height, GL_RGBA8);
        sMidW = width;
        sMidH = height;
    }
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sMidFbo);
    gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sMidTex, 0);
    gl.glBlitFramebuffer(x, y, x + width, y + height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    const GLuint image = pChain->mImages[index];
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
    gl.glBindSampler(0, 0);
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, sMidTex);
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
} // namespace

bool Wanted()
{
    static int sWanted = -1;
    if (sWanted < 0)
    {
        const char* pEnv = getenv("REG2_VR");
        sWanted = (pEnv && pEnv[0] && pEnv[0] != '0') || Fake() ? 1 : 0;
    }
    return sWanted == 1 && sState != kOff;
}

bool HeadCamera(PortPass3D::Camera* pCamera, float cellsPerMetre)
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
    const PortPass3D::Vec3 right = {rx, ry, 0.0f};
    const PortPass3D::Vec3 up = {0.0f, 0.0f, 1.0f};
    const PortPass3D::Vec3 ahead = {ry, -rx, 0.0f}; // the game's frame is left-handed: ahead = right x up
    const auto toGame = [&](const XrVector3f& v) {
        return PortPass3D::Vec3{v.x * right.mX + v.y * up.mX - v.z * ahead.mX,
                                v.x * right.mY + v.y * up.mY - v.z * ahead.mY,
                                v.x * right.mZ + v.y * up.mZ - v.z * ahead.mZ};
    };
    const PortPass3D::Vec3 origin = pCamera->mEye;
    float tanSide = 0.0f, tanUp = 0.0f;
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
        const XrQuaternionf& q = sViews[eye].pose.orientation;
        const PortPass3D::Vec3 offset = toGame(sViews[eye].pose.position);
        camera.mEye = {origin.mX + offset.mX * cellsPerMetre, origin.mY + offset.mY * cellsPerMetre,
                       origin.mZ + offset.mZ * cellsPerMetre};
        camera.mRight = toGame(Rotate(q, {1.0f, 0.0f, 0.0f}));
        camera.mUp = toGame(Rotate(q, {0.0f, 1.0f, 0.0f}));
        camera.mFwd = toGame(Rotate(q, {0.0f, 0.0f, -1.0f}));
        camera.mTanHalfFov = rise;
        camera.mAspect = side / rise;
        camera.mValid = true;
    }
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

void SubmitEye(int eye, GLRenderer* pRenderer)
{
    if (!sEyesReady || !pRenderer || eye < 0 || eye > 1)
    {
        return;
    }
    // The frame the eye was composed into, the multisampled one when MSAA is on.
    pRenderer->FlushPending();
    pRenderer->BindSceneTarget();
    GLint source = 0;
    Gl().glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &source);
    const int half = pRenderer->TargetWidth() / 2;
    sEyeSubmitted[eye] = CopyToChain(pRenderer, static_cast<GLuint>(source), eye == 0 ? 0 : half, 0, half,
                                     pRenderer->TargetHeight(), &sEyeChain[eye]);
}

void EndScene(GLRenderer* pRenderer, unsigned int fbo, int width, int height)
{
    if (!Wanted() || !pRenderer || !EnsureFrame())
    {
        return;
    }
    const bool eyes = sEyesReady && sEyeSubmitted[0] && sEyeSubmitted[1];
    bool quad = false;
    if (sShouldRender && !eyes)
    {
        // No first-person picture this frame (the menu, a loading screen, the view from above): the frame as the
        // window shows it, on a flat screen ahead.
        if (width <= 0 || height <= 0)
        {
            width = pRenderer->TargetWidth();
            height = pRenderer->TargetHeight();
        }
        quad = CopyToChain(pRenderer, fbo, 0, 0, width, height, &sQuadChain);
    }
    if (sState == kFake)
    {
        const char* pDump = getenv("REG2_VR_DUMP");
        if (pDump && pDump[0])
        {
            const std::string prefix = pDump;
            if (eyes)
            {
                DumpChain(sEyeChain[0], prefix + "_eye0.png");
                DumpChain(sEyeChain[1], prefix + "_eye1.png");
            }
            if (quad)
            {
                DumpChain(sQuadChain, prefix + "_quad.png");
            }
            setenv("REG2_VR_DUMP", "", 1);
        }
    }
    else
    {
        XrCompositionLayerProjectionView blank = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        XrCompositionLayerProjectionView views[2] = {blank, blank};
        XrCompositionLayerProjection projection = {XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        XrCompositionLayerQuad screen = {XR_TYPE_COMPOSITION_LAYER_QUAD};
        const XrCompositionLayerBaseHeader* pLayers[1] = {nullptr};
        uint32_t layerCount = 0;
        if (eyes)
        {
            for (int eye = 0; eye < 2; eye++)
            {
                views[eye].pose = sViews[eye].pose;
                views[eye].fov = sEyeFov[eye];
                views[eye].subImage.swapchain = sEyeChain[eye].mHandle;
                views[eye].subImage.imageRect.extent = {sEyeChain[eye].mW, sEyeChain[eye].mH};
            }
            projection.space = sSpace;
            projection.viewCount = 2;
            projection.views = views;
            pLayers[layerCount++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&projection);
        }
        else if (quad)
        {
            screen.space = sSpace;
            screen.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            screen.subImage.swapchain = sQuadChain.mHandle;
            screen.subImage.imageRect.extent = {sQuadChain.mW, sQuadChain.mH};
            screen.pose.orientation.w = 1.0f;
            screen.pose.position = {0.0f, 0.0f, -2.0f};
            screen.size = {2.4f, 2.4f * static_cast<float>(height) / static_cast<float>(width)};
            pLayers[layerCount++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&screen);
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
}
} // namespace PortVR

#endif // REG2_VR
