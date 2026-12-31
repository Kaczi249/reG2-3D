// The mouse, for the menus and TWIN STICK's aim: its position in the game's frame and the frame's clicks
// and wheel turns; the cursor shows while the mouse is used over a menu.
#include "port_platform.hpp"
// reG2-3D (docs-3d/UPSTREAM-3D.md): whether the 3D view is on (port_MouseEndFrame)
#include "../../3D/frame3d.hpp"
#include <math.h>

namespace
{
float sX;
float sY;
bool sMoved;
int sLeft;
bool sLeftDown;
int sRight;
float sWheel;
bool sCursorShown = true;
} // namespace

// reG2-3D (turn 1148): while the keys or a pad run a menu the cursor is hidden and a nudged table must not bring it back,
// nor the row under it. The mouse wakes once it has gone kWakeTravel from where its first motion found it; a rest of
// kWakeRestMs starts that over, and so does a key. A finger's motion counts at once, a click and the wheel too.
bool port_MouseRests(const SDL_Event& e)
{
    const float kWakeTravel = 6.0f;
    const Uint64 kWakeRestMs = 500;
    static bool sAnchored;
    static float sAnchorX;
    static float sAnchorY;
    static Uint64 sLastAt;
    if (e.type != SDL_EVENT_MOUSE_MOTION)
    {
        sAnchored = sAnchored && e.type != SDL_EVENT_KEY_DOWN && e.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        return false;
    }
    if (e.motion.which == SDL_TOUCH_MOUSEID || port_MouseMode() || !port_MenuUsesMouse())
    {
        sAnchored = false;
        return false;
    }
    const Uint64 now = SDL_GetTicks();
    if (!sAnchored || now - sLastAt > kWakeRestMs)
    {
        sAnchored = true;
        sAnchorX = e.motion.x;
        sAnchorY = e.motion.y;
    }
    sLastAt = now;
    return hypotf(e.motion.x - sAnchorX, e.motion.y - sAnchorY) < kWakeTravel;
}

void port_MouseEvent(const SDL_Event& e)
{
    switch (e.type)
    {
        case SDL_EVENT_MOUSE_MOTION:
            sX = e.motion.x;
            sY = e.motion.y;
            sMoved |= e.motion.xrel != 0 || e.motion.yrel != 0;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            sX = e.button.x;
            sY = e.button.y;
            if (e.button.button == SDL_BUTTON_LEFT)
            {
                sLeft++;
                sLeftDown = true;
            }
            else if (e.button.button == SDL_BUTTON_RIGHT)
            {
                sRight++;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.button == SDL_BUTTON_LEFT)
            {
                sLeftDown = false;
            }
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            sLeftDown = false;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            sWheel += e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
            break;
        default:
            break;
    }
}

// reG2-3D (PLAN-VR): a hand in the headset points at the frame (0..1 across it) in the mouse's place: `moved` when it has
// gone somewhere else, `press` 1 as its trigger goes down, -1 as it comes up, `wheel` in notches.
void port_PointMouse(float u, float v, bool moved, int press, float wheel)
{
    int windowW = 0, windowH = 0, screenW = 640, screenH = 480;
    if (SDL_Window* pWindow = port_MainSDLWindow())
    {
        SDL_GetWindowSize(pWindow, &windowW, &windowH);
    }
    port_FrameSize(&screenW, &screenH);
    port_FrameScreenSize(&screenW, &screenH);
    float rectW = static_cast<float>(screenW), rectH = static_cast<float>(screenH);
    if (windowW > 0 && windowH > 0 && screenW > 0 && screenH > 0)
    {
        rectW = fminf(static_cast<float>(windowW), static_cast<float>(windowH) * rectW / rectH);
        rectH = rectW * static_cast<float>(screenH) / static_cast<float>(screenW);
    }
    if (moved || press > 0)
    {
        sX = (static_cast<float>(windowW) - rectW) / 2.0f + u * rectW;
        sY = (static_cast<float>(windowH) - rectH) / 2.0f + v * rectH;
        sMoved = true;
    }
    sLeft += press > 0 ? 1 : 0;
    sLeftDown = press > 0 || (sLeftDown && press == 0);
    sWheel += wheel;
}

void port_MousePos(float* pX, float* pY)
{
    // reG2-3D: the frame is drawn at its aspect ratio, centred in the window (GLRenderer::Present); the frontend's
    // 640x480 page (port_FrontendFrame in video_port.cpp) sits in its own pixels centred in that frame
    // (GLRenderer::SetDesignPage), so the pointer is read in the page's design.
    int windowW = 0;
    int windowH = 0;
    int frameW = 640;
    int frameH = 480;
    if (SDL_Window* pWindow = port_MainSDLWindow())
    {
        SDL_GetWindowSize(pWindow, &windowW, &windowH);
    }
    port_FrameSize(&frameW, &frameH);
    // reG2-3D: the logical frame the page is centred in (port_FrontendFrame), fitted into the window keeping its
    // shape (Present's viewport).
    int screenW = frameW;
    int screenH = frameH;
    port_FrameScreenSize(&screenW, &screenH);
    float rectW = static_cast<float>(screenW);
    float rectH = static_cast<float>(screenH);
    if (windowW > 0 && windowH > 0 && screenW > 0 && screenH > 0)
    {
        // reG2-3D: the fitted rect in window units.
        rectW = static_cast<float>(windowW);
        rectH = static_cast<float>(windowW) * screenH / screenW;
        if (rectH > windowH)
        {
            rectH = static_cast<float>(windowH);
            rectW = static_cast<float>(windowH) * screenW / screenH;
        }
    }
    // reG2-3D: the window point in the logical frame, less the page's centring.
    const float left = (windowW - rectW) / 2.0f;
    const float top = (windowH - rectH) / 2.0f;
    *pX = (sX - left) * screenW / (rectW > 0 ? rectW : 1.0f) - (screenW - frameW) * 0.5f;
    *pY = (sY - top) * screenH / (rectH > 0 ? rectH : 1.0f) - (screenH - frameH) * 0.5f;
}

bool port_TakeMouse(float* pX, float* pY, int* pLeft, int* pRight, int* pWheel)
{
    port_MousePos(pX, pY);
    *pLeft = sLeft;
    *pRight = sRight;
    *pWheel = static_cast<int>(sWheel);
    const bool moved = sMoved;
    sWheel -= *pWheel;
    sMoved = false;
    sLeft = 0;
    sRight = 0;
    return moved;
}

// In window coordinates, where the game draws its cursor or TWIN STICK's reticle.
void port_MouseWindowPos(float* pX, float* pY)
{
    *pX = sX;
    *pY = sY;
}

bool port_MouseLeftDown()
{
    return sLeftDown;
}

void port_MouseEndFrame()
{
    sMoved = false;
    sLeft = 0;
    sRight = 0;
    sWheel -= static_cast<int>(sWheel); // a touchpad or a fine wheel sends a notch in parts: they add up over the frames

    static bool sCursorSet;
    if (!sCursorSet)
    {
        sCursorSet = true;
        port_SetGameCursor();
    }
    // TWIN STICK aims with the mouse: kept in the window, the HUD's reticle in place of the cursor. In every vehicle
    // too, where a click attacks: outside the window it would go to another one.
    static bool sGrabbed;
    const bool grab = port_GameRunning() && !port_MenuUsesMouse() && (port_TwinStickAims() || port_TwinStick() == 2);
    SDL_Window* pWindow = port_MainSDLWindow();
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's mouse look holds the window in relative mode while it draws
    // the player's frame; SDL then hides and locks the cursor and the menus read no absolute motion. A menu (the
    // frontend — the results after quitting and the main menu — or the pause) or no running game leaves the mode:
    // the frontend no longer calls PollMouse (the 3D frame hook), so after quitting the mode used to stay on and
    // the cursor died there.
    // reG2-3D: so does V back to the top-down view, which aims at the pointer's own place.
    bool look = PortFrame3D::TppActive();
#if defined(__EMSCRIPTEN__)
    look = look || grab; // relative mode too, see below
#endif
    if (pWindow && SDL_GetWindowRelativeMouseMode(pWindow) && (!port_GameRunning() || port_MenuUsesMouse() || !look))
    {
        SDL_SetWindowRelativeMouseMode(pWindow, false);
    }
    if (grab != sGrabbed && pWindow)
    {
        sGrabbed = grab;
#if defined(__EMSCRIPTEN__)
        // A browser keeps the mouse in the page only with pointer lock: relative mode, whose motion SDL adds up
        // into a position kept in the window.
        SDL_SetWindowRelativeMouseMode(pWindow, grab);
#else
        SDL_SetWindowMouseGrab(pWindow, grab);
#endif
    }
    const bool show = port_MouseMode() && port_MenuUsesMouse();
    if (show != sCursorShown)
    {
        sCursorShown = show;
        show ? SDL_ShowCursor() : SDL_HideCursor();
    }
}
