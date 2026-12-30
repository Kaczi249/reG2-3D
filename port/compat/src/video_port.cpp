// The video DLL's Vid_* API on top of VidSystem, with an OpenGL ES context on the game's SDL window,
// and the registration of the built-in render and video DLLs.
#include "port_platform.hpp"
#include "../../src/loading.hpp" // PortLoading::AfterFlip (reG2-3D turn 763)
#include "../../3D/frame3d.hpp" // reG2-3D: PortFrame3D::ContextLost
#include "../../net/eval/sim_bench.hpp"
#include "../../renderer/gl_context.hpp"
#include "../../renderer/vid_system.hpp"
#include "../../vr/xr_session.hpp" // reG2-3D (PLAN-VR)
#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <vector>

#define VID_EXPORT extern "C"

namespace
{
VidSystem* Sys(SVideo* pVideo)
{
    return VidSystem::FromVideo(pVideo);
}

void* sVidFuncs;
VidSystem* sVidSystem;
// The options last set from the game's menu, for a renderer made later.
RenderOptions sGameOptions;
bool sHasGameOptions;
// Test frames: flips, except the game's own frames, for which logic steps count instead.
unsigned sTestFrame;
bool sGameFlip;

void FitAspect(int* pW, int* pH);

// The start-up steps the log shows: the first frame, of the frontend, of a game.
void LogFirstFrames()
{
    static bool sPresented, sFrontend, sGame;
    if (!sPresented)
    {
        sPresented = true;
        SDL_Log("First frame presented");
    }
    if (!sFrontend && port_FrontendActive())
    {
        sFrontend = true;
        SDL_Log("First frontend frame presented");
    }
    if (!sGame && port_GameRunning())
    {
        sGame = true;
        SDL_Log("First game frame presented");
    }
}

// With the game's debug keys, Scroll Lock toggles faithful rendering and the gta2gl.ini options, unsaved.
void PollToggleKey(VidSystem* pSys)
{
    static bool sWasDown;
    if (!port_DebugKeys())
    {
        return;
    }
    const bool down = SDL_GetKeyboardState(NULL)[SDL_SCANCODE_SCROLLLOCK];
    if (down && !sWasDown)
    {
        pSys->ToggleFaithful();
    }
    sWasDown = down;
}
} // namespace

void port_SetRenderOptions(bool trueColour, int bloomTenths, bool perPixelLighting, int textureFilter, int msaa, bool softShadows)
{
    sGameOptions = RenderOptions();
    sGameOptions.mTrueColour = trueColour;
    sGameOptions.mBloom = bloomTenths / 10.0f;
    sGameOptions.mPerPixelLighting = perPixelLighting;
    sGameOptions.mTextureFilter = textureFilter;
    sGameOptions.mMsaa = msaa;
#if defined(__EMSCRIPTEN__)
    // The page's limits for the device and the player (web/site/app.js): anti-aliasing on phones, bloom's flashes.
    if (const char* pCap = getenv("GTA2_MSAA_CAP"))
    {
        sGameOptions.mMsaa = SDL_min(msaa, atoi(pCap));
    }
    if (getenv("GTA2_CALM"))
    {
        sGameOptions.mBloom = 0.0f;
    }
#endif
    sGameOptions.mSoftShadows = softShadows;
    sHasGameOptions = true;
    if (sVidSystem)
    {
        sVidSystem->SetConfiguredOptions(sGameOptions);
    }
}

// As the renderer draws them: off with Scroll Lock's faithful rendering.
bool port_SoftShadows()
{
    return sVidSystem && sVidSystem->Renderer().Options().mSoftShadows;
}

// 8 until the renderer has a context.
int port_MaxMsaaSamples()
{
    return sVidSystem && sVidSystem->Renderer().MaxSamples() > 0 ? sVidSystem->Renderer().MaxSamples() : 8;
}

void port_GbhContextRestored();

void port_RecoverGLContext()
{
    SDL_Log("OpenGL context lost: the renderer is made again");
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D layer's objects went with the context as well.
    PortFrame3D::ContextLost();
    if (sVidSystem && sVidSystem->RecoverContext())
    {
        port_GbhContextRestored();
    }
}

unsigned port_FrameCount()
{
    return sTestFrame;
}

void port_CountGameStep()
{
    sTestFrame++;
}

void port_SetGameFlip(bool gameFlip)
{
    sGameFlip = gameFlip;
}

unsigned long long port_NowNs()
{
    return (unsigned long long)(SDL_GetTicksNS() * port_ClockSpeed());
}

void port_DelayNs(unsigned long long ns)
{
#if defined(__EMSCRIPTEN__)
    port_WebMarkIdle();
#else
    SDL_DelayPrecise((Uint64)(ns / port_ClockSpeed()));
#endif
}

// The refresh period the swap waits for; 0 without vsync or when the screen does not say.
unsigned long long port_SwapRefreshNs()
{
#if defined(__EMSCRIPTEN__)
    // The browser's frames, which the loop yields to (web/src/web_platform.cpp).
    return port_WebRefreshNs();
#endif
    SDL_Window* pWindow = port_MainSDLWindow();
    int interval = 0;
    if (!sVidSystem || !pWindow || !SDL_GL_GetSwapInterval(&interval) || !interval)
    {
        return 0;
    }
#if defined(__ANDROID__)
    // reG2-3D: SDL keeps the rate of the surface's last change of size, not of the display mode's (GameActivity)
    if (port_ScreenRefreshHz() > 0.0f)
    {
        return static_cast<unsigned long long>(1e9 / port_ScreenRefreshHz() + 0.5);
    }
#endif
    const SDL_DisplayMode* pMode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(pWindow));
    return pMode && pMode->refresh_rate > 0.0f ? static_cast<unsigned long long>(1e9 / pMode->refresh_rate + 0.5) : 0;
}

// reG2-3D: whether the window cannot be seen: minimised, or wholly covered where the desktop says so. A window made
// hidden (REG2_3D_HIDDEN, a test run) is not counted.
bool port_WindowOutOfSight()
{
#if defined(__EMSCRIPTEN__)
    return false;
#else
    SDL_Window* pWindow = port_MainSDLWindow();
    return pWindow && (SDL_GetWindowFlags(pWindow) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED)) != 0;
#endif
}

// reG2-3D: a phone's wait: sleep all of it. SDL_DelayPrecise spends the last part of each wait in a busy loop.
void port_SleepNs(unsigned long long ns)
{
#if defined(__EMSCRIPTEN__)
    port_DelayNs(ns);
#else
    SDL_DelayNS((Uint64)(ns / port_ClockSpeed()));
#endif
}

void port_PresentAgain()
{
#if defined(__EMSCRIPTEN__)
    // The canvas keeps showing the last frame until something is drawn: the loop only waits for the next one.
    port_WebMarkIdle();
    return;
#endif
    if (sVidSystem)
    {
        sVidSystem->Represent();
    }
}

void port_FrameSize(int* pW, int* pH)
{
    if (sVidSystem)
    {
        const GLRenderer& renderer = sVidSystem->Renderer();
        // reG2-3D: the drawing design while the frame has another shape (the frontend's 640x480 across a widescreen frame).
        if (renderer.DesignWidth() > 0 && renderer.DesignHeight() > 0)
        {
            *pW = renderer.DesignWidth();
            *pH = renderer.DesignHeight();
            return;
        }
        *pW = renderer.LogicalWidth();
        *pH = renderer.LogicalHeight();
    }
}

// reG2-3D: the logical frame itself, the shape the renderer's Present fits into the window.
void port_FrameScreenSize(int* pW, int* pH)
{
    if (sVidSystem)
    {
        *pW = sVidSystem->Renderer().LogicalWidth();
        *pH = sVidSystem->Renderer().LogicalHeight();
    }
}

// The window's pixels per pixel of the frame the game draws.
float port_PixelScale()
{
    const int height = sVidSystem ? sVidSystem->Renderer().LogicalHeight() : 0;
    return height > 0 ? static_cast<float>(sVidSystem->Renderer().TargetHeight()) / height : 1.0f;
}

// The frontend's frame, 480 lines high: as wide as the window's shape for a page drawn across the whole window
// (port/src/welcome.cpp), else its own 640. The new width.
int port_SetFrameWidth(bool wide)
{
    int w = 640;
    int windowW = 0;
    int windowH = 0;
    SDL_Window* pWindow = port_MainSDLWindow();
    if (wide && pWindow && SDL_GetWindowSizeInPixels(pWindow, &windowW, &windowH) && windowH > 0)
    {
        FitAspect(&windowW, &windowH);
        w = windowW * 480 / windowH > 640 ? (windowW * 480 / windowH) & ~1 : 640;
    }
    if (sVidSystem && sVidSystem->Renderer().LogicalWidth() != w)
    {
        sVidSystem->Renderer().SetLogicalSize(w, 480);
    }
    return w;
}

// reG2-3D: the frontend's page fills a widescreen — the frame as wide as the screen's shape (the ASPECT RATIO
// applied, as the welcome page's own wide layout), and the 640x480 design in it (GLRenderer::SetDesignSize): the
// background art stretched over the whole frame (SetDesignPage false), then the page's own drawings in the design's
// pixels centred in it (PortFrontend::Page, port_FrontendStretch). A design-less frontend page (the welcome page,
// which lays out its own wide page) draws in the frame's own coordinates. Returns the width.
int port_FrontendFrame(bool design)
{
    const int w = port_SetFrameWidth(true);
    if (sVidSystem)
    {
        GLRenderer& renderer = sVidSystem->Renderer();
        renderer.SetDesignSize(design ? 640 : 0, design ? 480 : 0);
        renderer.SetDesignPage(false);
    }
    return w;
}

// reG2-3D: draws that fill the whole frame in the design's coordinates (the loading picture) — true — or the page's
// own pixels centred in it (false). Without a design (the game, the welcome page) the frame is its own coordinates.
void port_FrontendStretch(bool stretched)
{
    if (sVidSystem)
    {
        sVidSystem->Renderer().SetDesignPage(!stretched);
    }
}

// reG2-3D (turn 1013): when a movie's frame was last shown, so the touch controls know a movie is on the screen (a
// tap skips it, as a key or a pad button does).
static Uint64 sMovieFrameAt;
bool port_MovieShowing()
{
    return sMovieFrameAt && SDL_GetTicks() - sMovieFrameAt < 400;
}

#if defined(REG2_VR)
// reG2-3D (PLAN-VR, turn 1113): in a headset a movie carries the sign that a click ends it, in its lower right corner.
static void SkipSign(std::vector<unsigned char>& pixels, int width, int height)
{
    const float unit = static_cast<float>(height) / 480.0f;
    const float wide = 84.0f * unit, tall = 44.0f * unit;
    const int left = static_cast<int>(static_cast<float>(width) - wide - 18.0f * unit), top = static_cast<int>(static_cast<float>(height) - tall - 18.0f * unit);
    for (int y = SDL_max(top, 0); y < SDL_min(top + static_cast<int>(tall), height); y++)
    {
        for (int x = SDL_max(left, 0); x < SDL_min(left + static_cast<int>(wide), width); x++)
        {
            const float px = static_cast<float>(x - left) / unit, py = fabsf(static_cast<float>(y - top) / unit - 22.0f);
            // Two arrowheads and a bar.
            const bool mark = py < 12.0f && ((px > 18.0f && px < 36.0f - py * 1.5f) || (px > 38.0f && px < 56.0f - py * 1.5f) || (px > 59.0f && px < 64.0f));
            unsigned char* p = &pixels[(static_cast<size_t>(y) * width + x) * 4];
            for (int i = 0; i < 3; i++)
            {
                p[i] = mark ? 255 : static_cast<unsigned char>(i ? p[i] * 0.35f : p[i] * 0.35f + 110.0f);
            }
        }
    }
}
#endif

void port_ShowMovieFrame(const unsigned char* pRgba, int width, int height)
{
    if (!sVidSystem)
    {
        return;
    }
#if defined(REG2_VR)
    static std::vector<unsigned char> sPixels;
    if (PortVR::Wanted())
    {
        sPixels.assign(pRgba, pRgba + static_cast<size_t>(width) * height * 4);
        SkipSign(sPixels, width, height);
        pRgba = sPixels.data();
        // The first one stands till the headset shows the game, so that nobody misses the beginning: a few seconds at most.
        static bool sWaited;
        if (!sWaited)
        {
            sWaited = true;
            sVidSystem->ShowImage(pRgba, width, height);
            const Uint64 since = SDL_GetTicks();
            while (PortVR::Opening() && SDL_GetTicks() - since < 5000)
            {
                SDL_PumpEvents();
                SDL_Delay(8);
                sVidSystem->ShowImage(pRgba, width, height);
            }
        }
    }
#endif
    sMovieFrameAt = SDL_GetTicks(); // reG2-3D (turn 1013)
    sTestFrame++;
    sVidSystem->SetTestFrame(sTestFrame);
    sVidSystem->ShowImage(pRgba, width, height);
    LogFirstFrames();
    port_MouseEndFrame(); // a click on a movie is not kept for the menu after it
}

namespace
{
DWORD ScreenGet(const char* name, DWORD def)
{
    HKEY hKey;
    DWORD value = def;
    DWORD size = sizeof(value);
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\DMA Design Ltd\\GTA2\\Screen", 0, KEY_ALL_ACCESS, &hKey) == ERROR_SUCCESS)
    {
        if (RegQueryValueExA(hKey, name, NULL, NULL, reinterpret_cast<BYTE*>(&value), &size) != ERROR_SUCCESS)
        {
            value = def;
        }
        RegCloseKey(hKey);
    }
    return value;
}

void ScreenSet(const char* name, DWORD value)
{
    HKEY hKey;
    if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\DMA Design Ltd\\GTA2\\Screen", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hKey, NULL) == ERROR_SUCCESS)
    {
        RegSetValueExA(hKey, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
        RegCloseKey(hKey);
    }
}

// The full screen modes: 0 the desktop's (borderless), then the screen's own sizes and refresh rates, one
// per rate in whole hertz.
struct FullscreenMode
{
    SDL_DisplayMode mMode;
    int mCentiHz;
};

// reG2-3D (upstream issue #284): the display whose modes are offered: the one the window is on, not always the primary.
SDL_DisplayID WindowDisplay()
{
    SDL_Window* pWindow = port_MainSDLWindow();
    const SDL_DisplayID display = pWindow ? SDL_GetDisplayForWindow(pWindow) : 0;
    return display ? display : SDL_GetPrimaryDisplay();
}

int CentiHz(const SDL_DisplayMode& mode)
{
    return (int)(mode.refresh_rate * 100.0f + 0.5f);
}

std::vector<FullscreenMode> FullscreenModes()
{
    std::vector<FullscreenMode> modes(1);
    modes[0].mMode = SDL_DisplayMode();
    modes[0].mCentiHz = 0;
    // reG2-3D: the modes of the monitor the window is on, not the primary one's
    if (const SDL_DisplayMode* pDesktop = SDL_GetDesktopDisplayMode(WindowDisplay()))
    {
        modes[0].mMode = *pDesktop;
        modes[0].mCentiHz = CentiHz(*pDesktop);
    }
    int count = 0;
    // reG2-3D: that monitor's modes
    SDL_DisplayMode** ppModes = SDL_GetFullscreenDisplayModes(WindowDisplay(), &count);
    for (int i = 0; ppModes && i < count; i++)
    {
        const FullscreenMode mode = {*ppModes[i], CentiHz(*ppModes[i])};
        bool known = false;
        for (size_t j = 1; j < modes.size(); j++)
        {
            known = known || (modes[j].mMode.w == mode.mMode.w && modes[j].mMode.h == mode.mMode.h && (modes[j].mCentiHz + 50) / 100 == (mode.mCentiHz + 50) / 100);
        }
        if (!known)
        {
            modes.push_back(mode);
        }
    }
    SDL_free(ppModes);
    return modes;
}

// ASPECT RATIO (port/src/settings.cpp): the largest part of the screen in that shape, black bars around it.
void FitAspect(int* pW, int* pH)
{
    static const int kRatios[][2] = {{4, 3}, {16, 10}, {16, 9}, {21, 9}};
    const DWORD index = ScreenGet("port_aspect_ratio", 0);
    if (index == 0) return;
    const int* pRatio = kRatios[(index > 4 ? 4 : index) - 1];
    *pW = std::min(*pW, *pH * pRatio[0] / pRatio[1]);
    *pH = std::min(*pH, *pW * pRatio[1] / pRatio[0]);
}

// The game draws at the screen's resolution: its view keeps the original's 4:3 height and widens
// with the screen (Camera::UpdateBoundaries), its HUD follows (Camera::SetScreenSize).
void GameSize(int screenW, int screenH, int* pW, int* pH)
{
    FitAspect(&screenW, &screenH);
    *pW = screenW < 640 ? 640 : screenW & ~1;
    *pH = screenH < 480 ? 480 : screenH;
}
} // namespace

void port_GetWindowSize(int* pW, int* pH)
{
    const SDL_DisplayMode* pMode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    const int desktopW = pMode ? pMode->w : 1920;
    const int desktopH = pMode ? pMode->h : 1080;
    *pW = (int)ScreenGet("port_window_width", desktopW * 2 / 3);
    *pH = (int)ScreenGet("port_window_height", desktopH * 2 / 3);
}

void port_SaveWindowSize(int w, int h)
{
    ScreenSet("port_window_width", w);
    ScreenSet("port_window_height", h);
}

int port_FullscreenModeCount()
{
    return (int)FullscreenModes().size();
}

int port_FullscreenModeIndex()
{
    const int w = (int)ScreenGet("port_fullscreen_width", 0);
    const int h = (int)ScreenGet("port_fullscreen_height", 0);
    const int centiHz = (int)ScreenGet("port_fullscreen_centihz", 0);
    const std::vector<FullscreenMode> modes = FullscreenModes();
    for (size_t i = 1; i < modes.size(); i++)
    {
        if (modes[i].mMode.w == w && modes[i].mMode.h == h && modes[i].mCentiHz == centiHz)
        {
            return (int)i;
        }
    }
    return 0;
}

void port_FullscreenModeSize(int index, int* pW, int* pH, int* pCentiHz)
{
    const std::vector<FullscreenMode> modes = FullscreenModes();
    const FullscreenMode& mode = modes[index > 0 && index < (int)modes.size() ? index : 0];
    *pW = mode.mMode.w;
    *pH = mode.mMode.h;
    *pCentiHz = mode.mCentiHz;
}

// reG2-3D (upstream issue #284): a mode the monitor may not show is on trial until the player says he sees it: written as
// untested, and after kTrialMs in full screen the last tested one comes back by itself (port_PollFullscreenTrial).
namespace
{
const Uint64 kTrialMs = 12000;
int sTested[3]; // the last tested mode's width, height and centihertz; zeros: the desktop's
Uint64 sTrialEnd; // when the mode on the screen goes back; 0 without a trial

void StoreFullscreenMode(int w, int h, int centiHz, bool untested)
{
    ScreenSet("port_fullscreen_width", w);
    ScreenSet("port_fullscreen_height", h);
    ScreenSet("port_fullscreen_centihz", centiHz);
    if (untested || ScreenGet("port_fullscreen_untested", 0))
    {
        ScreenSet("port_fullscreen_untested", untested);
    }
}
} // namespace

void port_SetFullscreenModeIndex(int index)
{
    int w = 0;
    int h = 0;
    int centiHz = 0;
    if (index > 0)
    {
        port_FullscreenModeSize(index, &w, &h, &centiHz);
    }
    // reG2-3D: a mode picked in the menu is on trial until the player keeps it; what was on before is remembered
    if (!ScreenGet("port_fullscreen_untested", 0))
    {
        sTested[0] = (int)ScreenGet("port_fullscreen_width", 0);
        sTested[1] = (int)ScreenGet("port_fullscreen_height", 0);
        sTested[2] = (int)ScreenGet("port_fullscreen_centihz", 0);
    }
    sTrialEnd = 0;
    const bool tested = !index || (w == sTested[0] && h == sTested[1] && centiHz == sTested[2]);
    StoreFullscreenMode(w, h, centiHz, !tested);
    port_UpdateGameResolution();
}

// reG2-3D: the trial of a full-screen mode, from here to port_LogFullscreenModes: a monitor that cannot show the mode
// goes back to the last one that worked by itself.
// At the start: a mode still untested was on when the last run ended, so the monitor may not have shown it.
void port_DropUntestedFullscreenMode()
{
    if (ScreenGet("port_fullscreen_untested", 0))
    {
        SDL_Log("Full screen: the mode left untested by the last run is dropped for the desktop's");
        StoreFullscreenMode(0, 0, 0, false);
    }
}

// The window went full screen (worked: SDL took the mode) or back to a window.
void port_FullscreenApplied(bool fullscreen, bool worked)
{
    const bool chosen = port_FullscreenModeIndex() != 0;
    if (!fullscreen || !chosen)
    {
        sTrialEnd = 0;
    }
    else if (!worked)
    {
        if (!ScreenGet("port_fullscreen_untested", 0))
        {
            sTested[0] = sTested[1] = sTested[2] = 0; // a tested mode that fails now: the desktop's
        }
        sTrialEnd = 1;
    }
    else if (ScreenGet("port_fullscreen_untested", 0) && !sTrialEnd)
    {
        sTrialEnd = SDL_GetTicks() + kTrialMs;
    }
}

// The seconds left to keep the mode on the screen, 0 without a trial.
int port_FullscreenTrialSeconds()
{
    const Uint64 now = SDL_GetTicks();
    return !sTrialEnd ? 0 : (sTrialEnd > now ? (int)((sTrialEnd - now + 999) / 1000) : 1);
}

void port_KeepFullscreenMode()
{
    if (sTrialEnd)
    {
        sTrialEnd = 0;
        ScreenSet("port_fullscreen_untested", 0);
        SDL_Log("Full screen: the mode is kept");
    }
}

// True when the trial ran out: the last tested mode is stored again, and the caller sets it.
bool port_PollFullscreenTrial()
{
    if (!sTrialEnd || SDL_GetTicks() < sTrialEnd)
    {
        return false;
    }
    sTrialEnd = 0;
    SDL_Log("Full screen: back to %dx%d (0x0: the desktop's mode)", sTested[0], sTested[1]);
    StoreFullscreenMode(sTested[0], sTested[1], sTested[2], false);
    port_UpdateGameResolution();
    return true;
}

// REG2_3D_MODELOG=1: the modes the menu offers, for the display the window is on.
void port_LogFullscreenModes()
{
    if (!getenv("REG2_3D_MODELOG"))
    {
        return;
    }
    const char* pName = SDL_GetDisplayName(WindowDisplay());
    SDL_Log("Full screen modes of %s:", pName ? pName : "?");
    for (const FullscreenMode& mode : FullscreenModes())
    {
        SDL_Log("  %dx%d %.2f Hz", mode.mMode.w, mode.mMode.h, mode.mCentiHz / 100.0);
    }
}

const SDL_DisplayMode* port_FullscreenMode()
{
    static SDL_DisplayMode sMode;
    const int index = port_FullscreenModeIndex();
    if (!index)
    {
        return NULL;
    }
    sMode = FullscreenModes()[index].mMode;
    return &sMode;
}

// VSYNC: adaptive where the driver has it (a late frame is shown at once), else plain.
void port_ApplyVsync()
{
#if defined(__EMSCRIPTEN__)
    return;
#endif
    if (!SDL_GL_GetCurrentContext())
    {
        return;
    }
    if (!ScreenGet("port_vsync", 1) || PortVR::Running()) // reG2-3D (PLAN-VR): the headset has its own clock
    {
        SDL_GL_SetSwapInterval(0);
    }
    else if (!SDL_GL_SetSwapInterval(-1))
    {
        SDL_GL_SetSwapInterval(1);
    }
}

void port_UpdateGameResolution()
{
    int w;
    int h;
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    // The page's canvas (or the Android window) is the screen, full screen or not; the browser's screen size says nothing about it.
    int canvasW = 0;
    int canvasH = 0;
    SDL_Window* pWindow = port_MainSDLWindow();
    if (pWindow && SDL_GetWindowSizeInPixels(pWindow, &canvasW, &canvasH) && canvasW > 0 && canvasH > 0)
    {
        GameSize(canvasW, canvasH, &w, &h);
#if defined(__EMSCRIPTEN__)
        if (w != (int)ScreenGet("full_width", 0) || h != (int)ScreenGet("full_height", 0))
        {
            port_WebCanvasResized();
        }
#endif
        ScreenSet("full_width", w);
        ScreenSet("full_height", h);
        ScreenSet("window_width", w);
        ScreenSet("window_height", h);
        return;
    }
#endif
    const SDL_DisplayMode* pMode = port_FullscreenMode();
    if (!pMode)
    {
        // reG2-3D: the window's monitor
        pMode = SDL_GetDesktopDisplayMode(WindowDisplay());
    }
    if (pMode)
    {
        GameSize(pMode->w, pMode->h, &w, &h);
        ScreenSet("full_width", w);
        ScreenSet("full_height", h);
    }
    int windowW;
    int windowH;
    port_GetWindowSize(&windowW, &windowH);
    GameSize(windowW, windowH, &w, &h);
    ScreenSet("window_width", w);
    ScreenSet("window_height", h);
}

VID_EXPORT SVidVersion* GTA2_CC Vid_GetVersion()
{
    static SVidVersion version = {0x3FE7AE14, "OpenGL ES 3.0 video"};
    return &version;
}

VID_EXPORT s32 GTA2_CC Vid_InitDLL(void*, void* pFuncs)
{
    sVidFuncs = pFuncs;
    return 0;
}

VID_EXPORT SVideo* GTA2_CC Vid_Init_SYS(void* hInstance, u16 flags)
{
    VidSystem* pSys = new VidSystem();
    pSys->Init(hInstance, flags, sVidFuncs, "gta2gl.ini");
    if (port_Headless())
    {
        pSys->DrawNothing();
    }
    sVidSystem = pSys;
    if (sHasGameOptions)
    {
        pSys->SetConfiguredOptions(sGameOptions);
    }
    return pSys->Video();
}

VID_EXPORT s32 GTA2_CC Vid_CheckMode(SVideo* pVideo, s32 width, s32 height, s32 bpp)
{
    VidSystem* pSys = Sys(pVideo);
    return pSys ? pSys->CheckMode(width, height, bpp) : 0;
}

VID_EXPORT SDisplayMode* GTA2_CC Vid_FindMode(SVideo* pVideo, s32 modeId)
{
    VidSystem* pSys = Sys(pVideo);
    return pSys ? pSys->FindMode(modeId) : 0;
}

VID_EXPORT s32 GTA2_CC Vid_FindFirstMode(SVideo* pVideo, s32 bpp)
{
    VidSystem* pSys = Sys(pVideo);
    return pSys ? pSys->FindFirstMode(bpp) : 0;
}

VID_EXPORT s32 GTA2_CC Vid_FindNextMode(SVideo* pVideo)
{
    VidSystem* pSys = Sys(pVideo);
    return pSys ? pSys->FindNextMode() : 0;
}

VID_EXPORT SDevice* GTA2_CC Vid_FindDevice(SVideo* pVideo, s32 deviceId)
{
    VidSystem* pSys = Sys(pVideo);
    return pSys ? pSys->FindDevice(deviceId) : 0;
}

VID_EXPORT s32 GTA2_CC Vid_SetDevice(SVideo*, s32)
{
    return 0;
}

VID_EXPORT void GTA2_CC Vid_CloseScreen(SVideo*)
{
}

// Returns 0 on success (the game treats 1 as failure for windowed mode, non zero for full screen).
// Full screen is a borderless desktop window; the frame is scaled with letterboxing on present.
VID_EXPORT s32 GTA2_CC Vid_SetMode(SVideo* pVideo, HWND hWnd, s32 modeId)
{
    VidSystem* pSys = Sys(pVideo);
    SDL_Window* pWindow = port_GetSDLWindow(hWnd);
    if (!pSys || !pWindow)
    {
        SDL_Log("Vid_SetMode %d: no %s", modeId, pSys ? "window" : "video system");
        return 1;
    }
    s32 w;
    s32 h;
    const bool windowed = modeId == VidSystem::kWindowedModeId;
    if (windowed)
    {
        RECT rc;
        GetClientRect(hWnd, &rc);
        w = rc.right - rc.left;
        h = rc.bottom - rc.top;
        port_SetFullscreen(hWnd, false);
    }
    else
    {
        SDisplayMode* pMode = pSys->FindMode(modeId);
        if (!pMode)
        {
            SDL_Log("Vid_SetMode %d: no such mode", modeId);
            return 1;
        }
        w = pMode->field_8_width;
        h = pMode->field_C_height;
        port_SetFullscreen(hWnd, true);
    }
    SDL_Log("Vid_SetMode %d: %dx%d %s", modeId, w, h, windowed ? "windowed" : "full screen");
    if (w <= 0 || h <= 0)
    {
        SDL_Log("Vid_SetMode %d: empty frame", modeId);
        return 1;
    }
    pVideo->field_4C0_hwnd = hWnd;
    if (!pSys->HasContext() && !port_Headless())
    {
        const char* pError = "";
        IGLContext* pCtx = CreateGLContext(pWindow, &pError);
        if (!pCtx || !pSys->AttachContext(pCtx, &pError))
        {
            SDL_Log("OpenGL initialisation failed: %s", pError);
            const std::string shown = port_WithLogPath(pError);
            if (!port_NoMessageBox())
            {
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenGL initialisation failed", shown.c_str(), pWindow);
            }
            // The game would follow with its own "Failed to set fullscreen videomode" box, which says nothing more.
            exit(EXIT_FAILURE);
        }
        port_ApplyVsync();
        const GLRenderer& renderer = pSys->Renderer();
        if (renderer.MaxLights() == 0)
        {
            SDL_Log("OpenGL: no enhanced scene program, the original's rendering only: %s", renderer.LightsError());
        }
        else if (renderer.MaxLights() < 256)
        {
            SDL_Log("OpenGL: %d dynamic lights at most, the driver's limit", renderer.MaxLights());
        }
        if (renderer.MsaaInTileMemory())
        {
            SDL_Log("OpenGL: anti-aliasing resolved in tile memory (EXT_multisampled_render_to_texture)");
        }
    }
    pSys->SetMode(modeId, w, h);
    SDL_Log("Vid_SetMode %d: done", modeId);
    return 0;
}

VID_EXPORT void GTA2_CC Vid_FlipBuffers(SVideo* pVideo)
{
    if (!sGameFlip)
    {
        sTestFrame++;
    }
    VidSystem* pSys = Sys(pVideo);
    if (pSys)
    {
        pSys->SetTestFrame(sTestFrame);
        pSys->Renderer().SetSmoothMagnify(port_FrontendActive());
        PollToggleKey(pSys);
        // In game nothing writes the CPU surface (movies play outside games); scanning it is costly on the 3DS.
        pSys->Flip(!port_GameRunning());
        LogFirstFrames();
        PortLoading::AfterFlip(); // reG2-3D (turn 763): the held mix starts with the first game frame
    }
    port_MouseEndFrame();
    static unsigned sFlips;
    SimBench_Frame(++sFlips); // the network game's simulation bench (GTA2_SIMBENCH, port/docs/netcode.md)
}

VID_EXPORT void GTA2_CC Vid_ReleaseSurface(SVideo*)
{
}

VID_EXPORT void GTA2_CC Vid_GrabSurface(SVideo*)
{
}

VID_EXPORT void GTA2_CC Vid_ShutDown_SYS(SVideo* pVideo)
{
    VidSystem* pSys = Sys(pVideo);
    if (pSys == sVidSystem)
    {
        sVidSystem = NULL;
    }
    delete pSys;
}

VID_EXPORT s32 GTA2_CC Vid_EnableWrites(SVideo* pVideo)
{
    if (VidSystem* pSys = Sys(pVideo))
    {
        pSys->GetSurface();
    }
    return 0;
}

VID_EXPORT s32 GTA2_CC Vid_DisableWrites(SVideo* pVideo)
{
    if (VidSystem* pSys = Sys(pVideo))
    {
        pSys->FreeSurface();
    }
    return 0;
}

VID_EXPORT s32 GTA2_CC Vid_GetSurface(SVideo* pVideo)
{
    if (VidSystem* pSys = Sys(pVideo))
    {
        pSys->GetSurface();
    }
    return 0;
}

VID_EXPORT s32 GTA2_CC Vid_FreeSurface(SVideo* pVideo)
{
    if (VidSystem* pSys = Sys(pVideo))
    {
        pSys->FreeSurface();
    }
    return 0;
}

VID_EXPORT s32 GTA2_CC Vid_ClearScreen(SVideo* pVideo, u8 r, u8 g, u8 b, s32 left, s32 top, s32 right, s32 bottom)
{
    if (VidSystem* pSys = Sys(pVideo))
    {
        pSys->Clear(r, g, b, left, top, right, bottom);
    }
    return 0;
}

VID_EXPORT s32 GTA2_CC Vid_SetGamma(SVideo* pVideo, f32 r, f32 g, f32 b)
{
    VidSystem* pSys = Sys(pVideo);
    return pSys ? pSys->SetGamma(r, g, b) : 0;
}

VID_EXPORT s32 GTA2_CC Vid_WindowProc(SVideo*, HWND, DWORD, WPARAM, LPARAM)
{
    return 0;
}

namespace
{
#define VID_ENTRY(name) {#name, reinterpret_cast<void*>(&name)}
const PortExport kVidExports[] = {
    VID_ENTRY(Vid_GetVersion),
    VID_ENTRY(Vid_InitDLL),
    VID_ENTRY(Vid_Init_SYS),
    VID_ENTRY(Vid_CheckMode),
    VID_ENTRY(Vid_FindMode),
    VID_ENTRY(Vid_FindFirstMode),
    VID_ENTRY(Vid_FindNextMode),
    VID_ENTRY(Vid_FindDevice),
    VID_ENTRY(Vid_SetDevice),
    VID_ENTRY(Vid_CloseScreen),
    VID_ENTRY(Vid_SetMode),
    VID_ENTRY(Vid_FlipBuffers),
    VID_ENTRY(Vid_ReleaseSurface),
    VID_ENTRY(Vid_GrabSurface),
    VID_ENTRY(Vid_ShutDown_SYS),
    VID_ENTRY(Vid_EnableWrites),
    VID_ENTRY(Vid_DisableWrites),
    VID_ENTRY(Vid_GetSurface),
    VID_ENTRY(Vid_FreeSurface),
    VID_ENTRY(Vid_ClearScreen),
    VID_ENTRY(Vid_SetGamma),
    VID_ENTRY(Vid_WindowProc),
};
} // namespace

// Whatever the registry names (DMA's DLLs or the old GL ones), the built-in renderer answers.
void port_RegisterRenderer()
{
    const int vidCount = sizeof(kVidExports) / sizeof(kVidExports[0]);
    for (const char* name : {"dmavideo.dll", "glvideo.dll"})
    {
        port_RegisterDll(name, kVidExports, vidCount);
    }
    for (const char* name : {"d3ddll.dll", "glrender.dll"})
    {
        port_RegisterDll(name, kGbhExports, kGbhExportCount);
    }
}
