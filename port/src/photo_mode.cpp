// PHOTO MODE (photo_mode.hpp).
#include "photo_mode.hpp"
#include "../3D/frame3d.hpp"
#include "../3D/pass3d.hpp"
#include "../compat/src/port_platform.hpp"
#include "../vr/xr_session.hpp"
#include "Camera.hpp"
#include "Draw.hpp"
#include "Frontend.hpp"
#include "Game.hpp"
#include "Hud.hpp"
#include "day_night.hpp"
#include "debug.hpp"
#include "enums.hpp"
#include "menu.hpp"
#include "prompts.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "winmain.hpp"
#if defined(GTA2_TOUCH_CONTROLS)
#include "touch_controls.hpp"
#endif
#include <SDL3/SDL.h>
#include <atomic>
#include <math.h>
#include <stdio.h>
#include <string>
#include <thread>
#include <time.h>
#include <vector>

// The interface's coloured triangles (slot -1: no texture, colours r|g<<8|b<<16|a<<24).
void port_DrawMinimap(s32 slot, s32 width, s32 height, const u32* pRgba, u32 version, const f32* pXyuv, const u32* pColours,
                      s32 count);

namespace PortPhoto
{
namespace
{
const f32 kPi = 3.14159265f;
const f32 kLeash = 14.0f;     // cells from the player: what is further away the game has not filled with life
const f32 kTop = 13.0f;       // cells over the map's ground
const f32 kFly = 1.8f;        // cells a second, some 7 m
const f32 kFaster = 4.0f;     // times that with Shift
const f32 kEase = 0.09f;      // seconds the flight takes to start and to stop
const f32 kTurn = 2.1f;       // radians a second with the stick all the way
const f32 kTilt = 0.7f;       // radians a second
const f32 kHours = 3.0f;      // of the day a second
const f32 kNarrow = 0.05f, kWide = 1.35f; // half the picture's height at a distance of 1
const Uint64 kDeafMs = 250;   // the key that opened it takes no picture
// The picture is the last of this many frames without a word on them, the camera at rest: the 3D frame is read back one or two
// frames after it was drawn (Vulkan), and its edges and its blur settle meanwhile.
const s32 kStill = 6;
const Uint64 kMessageMs = 5000, kFlashMs = 220;

bool sActive, sStarted;
Pose sPose, sFirst;
f32 sSpeed[3];
f32 sLook[2];
f32 sHour = -1.0f;
bool sHelp = true;
Uint64 sOpenedAt;

// A picture is asked for, its frames are being drawn without a word on them, and the pixels are read as the last one ends.
enum Shot
{
    kNone,
    kAsked,
    kDrawn,
};
Shot sShot;
s32 sStill; // the frames drawn for it
Uint64 sTakenAt;
std::string sName;
std::atomic<int> sResult; // 0 still being written, 1 saved, -1 not

// The PNG is packed and written beside the game: a second's work for a large picture.
struct Writer
{
    std::thread mThread;
    void Wait()
    {
        if (mThread.joinable())
        {
            mThread.join();
        }
    }
    ~Writer() { Wait(); }
};
Writer sWriter;

f32 Clamp(f32 v, f32 lo, f32 hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// A stick's way past its dead zone, finer near the middle.
f32 Stick(SDL_Gamepad* pPad, SDL_GamepadAxis axis)
{
    const f32 v = pPad ? SDL_GetGamepadAxis(pPad, axis) / 32767.0f : 0.0f, size = fabsf(v);
    const f32 past = size < 0.16f ? 0.0f : (size - 0.16f) / 0.84f;
    return v < 0.0f ? -past * past : past * past;
}

f32 Held(SDL_Gamepad* pPad, SDL_GamepadButton button)
{
    return pPad && SDL_GetGamepadButton(pPad, button) ? 1.0f : 0.0f;
}

f32 Keys(s32 plus, s32 minus)
{
    return (port_DikHeld(plus) ? 1.0f : 0.0f) - (port_DikHeld(minus) ? 1.0f : 0.0f);
}

void Quad(f32 x0, f32 y0, f32 x1, f32 y1, u32 rgba)
{
    const f32 xyuv[24] = {x0, y0, 0, 0, x1, y0, 0, 0, x1, y1, 0, 0, x0, y0, 0, 0, x1, y1, 0, 0, x0, y1, 0, 0};
    const u32 colours[6] = {rgba, rgba, rgba, rgba, rgba, rgba};
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, 6);
}

const f32 kText = 0.52f;

f32 TextWidth(const wchar_t* pText)
{
    return Frontend::GetMaxTextWidth(const_cast<wchar_t*>(pText), static_cast<u16>(gDebugFont)) * gViewCamera->mUiScale.ToFloat() * kText;
}

void Text(f32 x, f32 y, const wchar_t* pText)
{
    DrawString(pText, Fix16(x), Fix16(y), static_cast<u16>(gDebugFont), Fix16(gViewCamera->mUiScale.ToFloat() * kText),
               palette_types_enum::sprites_2, 0, 0, 0);
}

// One line of the help: the keys' pictures, their names where there is none, and what they do.
struct Hint
{
    PortPrompts::Glyph mGlyphs[4];
    const wchar_t* mKeys;
    const wchar_t* mText;
};

PortPrompts::Glyph Letter(s32 dik)
{
    const s32 letter = port_KeyLetter(dik);
    return letter ? PortPrompts::Letter(letter) : PortPrompts::kNoGlyph;
}

// The width of a hint; drawn with its middle at y when `draw`.
f32 HintAt(const Hint& hint, f32 x, f32 y, bool draw)
{
    const f32 ui = gViewCamera->mUiScale.ToFloat(), size = PortPrompts::Size(15 * ui), line = 7.5f * ui;
    const f32 from = x;
    if (PortPrompts::Available() && hint.mGlyphs[0] != PortPrompts::kNoGlyph)
    {
        for (const PortPrompts::Glyph glyph : hint.mGlyphs)
        {
            if (glyph == PortPrompts::kNoGlyph)
            {
                continue;
            }
            if (draw)
            {
                PortPrompts::Draw(glyph, x, y, size, 0xFFFFFF, false);
            }
            x += PortPrompts::Width(glyph, size) + ui;
        }
        x += 3 * ui;
    }
    else if (hint.mKeys)
    {
        if (draw)
        {
            Text(x, y - line, hint.mKeys);
        }
        x += TextWidth(hint.mKeys) + 6 * ui;
    }
    const wchar_t* pText = PortSettings::Translate(hint.mText);
    if (draw)
    {
        Text(x, y - line, pText);
    }
    return x + TextWidth(pText) - from;
}

void DrawHelp(f32 width, f32 height)
{
    using namespace PortPrompts;
    const f32 ui = gViewCamera->mUiScale.ToFloat();
    const Hint kPad[] = {
        {{kPadSouth, kNoGlyph, kNoGlyph, kNoGlyph}, L"A", L"TAKE A PHOTO"},
        {{kPadLeftStick, kNoGlyph, kNoGlyph, kNoGlyph}, L"LS", L"FLY"},
        {{kPadRightStick, kNoGlyph, kNoGlyph, kNoGlyph}, L"RS", L"LOOK AROUND"},
        {{kPadLeftTrigger, kPadRightTrigger, kNoGlyph, kNoGlyph}, L"LT RT", L"DOWN, UP"},
        {{kPadDpadUp, kPadDpadDown, kNoGlyph, kNoGlyph}, L"D-PAD", L"ZOOM"},
        {{kPadLeftShoulder, kPadRightShoulder, kNoGlyph, kNoGlyph}, L"LB RB", L"TILT"},
        {{kPadDpadLeft, kPadDpadRight, kNoGlyph, kNoGlyph}, L"D-PAD", L"TIME OF DAY"},
        {{kPadWest, kNoGlyph, kNoGlyph, kNoGlyph}, L"X", L"START OVER"},
        {{kPadNorth, kNoGlyph, kNoGlyph, kNoGlyph}, L"Y", L"HIDE THIS"},
        {{kPadEast, kNoGlyph, kNoGlyph, kNoGlyph}, L"B", L"BACK"}};
    const Hint kKeyboard[] = {
        {{kKeyEnter, kNoGlyph, kNoGlyph, kNoGlyph}, L"ENTER", L"TAKE A PHOTO"},
        {{Letter(DIK_W), Letter(DIK_A), Letter(DIK_S), Letter(DIK_D)}, L"W A S D", L"FLY"},
        {{Letter(DIK_Q), Letter(DIK_E), kNoGlyph, kNoGlyph}, L"Q E", L"DOWN, UP"},
        {{kNoGlyph, kNoGlyph, kNoGlyph, kNoGlyph}, L"SHIFT", L"FASTER"},
        {{Letter(DIK_R), Letter(DIK_F), kNoGlyph, kNoGlyph}, L"R F", L"ZOOM"},
        {{Letter(DIK_Z), Letter(DIK_C), kNoGlyph, kNoGlyph}, L"Z C", L"TILT"},
        {{Letter(DIK_T), Letter(DIK_G), kNoGlyph, kNoGlyph}, L"T G", L"TIME OF DAY"},
        {{kKeyBackspace, kNoGlyph, kNoGlyph, kNoGlyph}, L"BACKSPACE", L"START OVER"},
        {{Letter(DIK_H), kNoGlyph, kNoGlyph, kNoGlyph}, L"H", L"HIDE THIS"},
        {{kKeyEscape, kNoGlyph, kNoGlyph, kNoGlyph}, L"ESC", L"BACK"}};
    const bool pad = PortMenu::PadMode();
    const Hint* pHints = pad ? kPad : kKeyboard;
    const s32 count = pad ? GTA2_COUNTOF_S(kPad) : GTA2_COUNTOF_S(kKeyboard);
    // As many in a row as fit, the rows centred along the bottom.
    const f32 gap = 16 * ui, step = 19 * ui, room = width - 40 * ui;
    s32 first[GTA2_COUNTOF_S(kKeyboard) + 1], rows = 0;
    f32 widths[GTA2_COUNTOF_S(kKeyboard)];
    f32 used = 0.0f;
    for (s32 i = 0; i < count; i++)
    {
        const f32 w = HintAt(pHints[i], 0, 0, false);
        if (!rows || used + gap + w > room)
        {
            first[rows] = i;
            widths[rows++] = used = w;
        }
        else
        {
            widths[rows - 1] = used = used + gap + w;
        }
    }
    first[rows] = count;
    const f32 top = height - rows * step - 12 * ui;
    Quad(0, top - 5 * ui, width, height, 0xA0101010u);
    for (s32 row = 0; row < rows; row++)
    {
        f32 x = (width - widths[row]) * 0.5f;
        for (s32 i = first[row]; i < first[row + 1]; i++)
        {
            x += HintAt(pHints[i], x, top + (row + 0.5f) * step, true) + gap;
        }
    }
}

// The next free name: the date and the time, in the game's folder.
std::string NextName()
{
    SDL_CreateDirectory("photos");
    char stamp[32] = "photo";
    const time_t now = time(NULL);
    if (const tm* pNow = localtime(&now))
    {
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H-%M-%S", pNow);
    }
    std::string name = std::string("photos/") + stamp + ".png";
    for (s32 i = 2; i < 100 && SDL_GetPathInfo(name.c_str(), NULL); i++)
    {
        name = std::string("photos/") + stamp + " " + std::to_string(i) + ".png";
    }
    return name;
}
} // namespace

bool Offered()
{
    return !bStartNetworkGame && !PortSaves::Replaying() && !PortVR::Running() && PortFrame3D::Has3DView();
}

bool Active()
{
    return sActive;
}

void Open()
{
    sActive = true;
    sStarted = false;
    sHelp = true;
    sHour = -1.0f;
    sShot = kNone;
    sName.clear();
    sLook[0] = sLook[1] = 0.0f;
    sSpeed[0] = sSpeed[1] = sSpeed[2] = 0.0f;
    sOpenedAt = SDL_GetTicks();
}

void Leave()
{
    sActive = false;
    sHour = -1.0f;
    sShot = kNone;
}

bool Key(s32 dik)
{
    switch (dik)
    {
        case DIK_ESCAPE:
        case DIK_F8:
            return false;
        case DIK_RETURN:
        case DIK_NUMPADENTER:
            sShot = sShot == kNone && SDL_GetTicks() > sOpenedAt + kDeafMs ? kAsked : sShot;
            break;
        case DIK_BACK:
        case DIK_DELETE: // the pad's X
            sPose = sFirst;
            sHour = -1.0f;
            break;
        case DIK_H:
        case DIK_L: // the pad's Y
            sHelp = !sHelp;
            break;
        default:
            break;
    }
    return true;
}

bool WantsStart()
{
    return sActive && !sStarted;
}

void Look(f32 yaw, f32 pitch)
{
    sLook[0] += yaw;
    sLook[1] += pitch;
}

f32 Hour()
{
    return sActive ? sHour : -1.0f;
}

Pose Camera(const Pose& from, f32 x, f32 y, f32 z, f32 dt, Blocked pBlocked)
{
    if (!sStarted)
    {
        sStarted = true;
        sPose = sFirst = from;
    }
    if (Taking())
    {
        return sPose; // it stands still for the picture
    }
    float mouseX, mouseY;
    int left = 0, right = 0, wheel = 0;
    port_TakeMouse(&mouseX, &mouseY, &left, &right, &wheel);
#if defined(GTA2_TOUCH_CONTROLS)
    left = PortTouch::Shown() ? 0 : left;
#endif
    if (left > 0)
    {
        Key(DIK_RETURN);
    }
    SDL_Gamepad* pPad = port_ActivePad();
    // Zoomed in, the same push turns the view less.
    const f32 fine = Clamp(sPose.mTanHalfFov / 0.55f, 0.12f, 1.0f);
    const f32 up = PortSettings::InvertY() ? -1.0f : 1.0f;
    sPose.mYaw += sLook[0] * fine - Stick(pPad, SDL_GAMEPAD_AXIS_RIGHTX) * kTurn * fine * dt;
    sPose.mPitch += sLook[1] * fine - Stick(pPad, SDL_GAMEPAD_AXIS_RIGHTY) * up * kTurn * 0.8f * fine * dt;
    sPose.mYaw = remainderf(sPose.mYaw, 2.0f * kPi);
    sPose.mPitch = Clamp(sPose.mPitch, -1.54f, 1.54f);
    sLook[0] = sLook[1] = 0.0f;
    const f32 tilt = Keys(DIK_C, DIK_Z) + Held(pPad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) - Held(pPad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    sPose.mRoll = remainderf(sPose.mRoll + tilt * kTilt * dt, 2.0f * kPi);
    const f32 zoom = Keys(DIK_R, DIK_F) + Held(pPad, SDL_GAMEPAD_BUTTON_DPAD_UP) - Held(pPad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    sPose.mTanHalfFov = Clamp(sPose.mTanHalfFov * expf(-0.9f * zoom * dt - 0.10f * wheel), kNarrow, kWide);
    const f32 hours = Keys(DIK_T, DIK_G) + Held(pPad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) - Held(pPad, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    if (hours != 0.0f)
    {
        sHour = fmodf((sHour < 0.0f ? PortDayNight::Hour() : sHour) + hours * kHours * dt + 24.0f, 24.0f);
    }
    // Ahead goes where the view points, up is always the sky's.
    const f32 speed = kFly * (port_DikHeld(DIK_LSHIFT) || port_DikHeld(DIK_RSHIFT) || Held(pPad, SDL_GAMEPAD_BUTTON_LEFT_STICK) > 0.0f ? kFaster : 1.0f);
    const f32 ahead = Clamp(Keys(DIK_W, DIK_S) + Keys(DIK_UP, DIK_DOWN) - Stick(pPad, SDL_GAMEPAD_AXIS_LEFTY), -1.0f, 1.0f) * speed;
    const f32 side = Clamp(Keys(DIK_D, DIK_A) + Keys(DIK_RIGHT, DIK_LEFT) + Stick(pPad, SDL_GAMEPAD_AXIS_LEFTX), -1.0f, 1.0f) * speed;
    const f32 rise = Clamp(Keys(DIK_E, DIK_Q) + Keys(DIK_SPACE, DIK_LCONTROL) + Stick(pPad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) -
                               Stick(pPad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER), -1.0f, 1.0f) * speed;
    const f32 level = cosf(sPose.mPitch), s = sinf(sPose.mYaw), c = cosf(sPose.mYaw);
    // The map's y grows southwards: the right hand side is (-cos, sin), as the camera's own (frame3d.cpp).
    const f32 wanted[3] = {s * level * ahead - c * side, c * level * ahead + s * side, sinf(sPose.mPitch) * ahead + rise};
    const f32 ease = 1.0f - expf(-dt / kEase);
    f32* pAt[3] = {&sPose.mX, &sPose.mY, &sPose.mZ};
    const f32 middle[3] = {x, y, z};
    const bool in = pBlocked(sPose.mX, sPose.mY, sPose.mZ); // started in a wall: it may fly out of it
    for (s32 i = 0; i < 3; i++)
    {
        sSpeed[i] += (wanted[i] - sSpeed[i]) * ease;
        const f32 was = *pAt[i], limit = i == 2 ? kTop : kLeash;
        *pAt[i] = Clamp(was + sSpeed[i] * dt, i == 2 ? 0.05f : middle[i] - limit, i == 2 ? limit : middle[i] + limit);
        if (!in && pBlocked(sPose.mX, sPose.mY, sPose.mZ))
        {
            *pAt[i] = was; // along the wall with what is left of the way
            sSpeed[i] = 0.0f;
        }
    }
    return sPose;
}

bool Taking()
{
    return sActive && sShot != kNone;
}

void Draw()
{
    if (!sActive || !gViewCamera)
    {
        return;
    }
    if (sShot != kNone)
    {
        sStill = sShot == kDrawn ? sStill + 1 : 1;
        sShot = kDrawn;
        return;
    }
    const f32 width = static_cast<f32>(gViewCamera->mScreenPxWidth), height = static_cast<f32>(gViewCamera->mScreenPxHeight);
    const f32 ui = gViewCamera->mUiScale.ToFloat();
    bool help = sHelp;
#if defined(GTA2_TOUCH_CONTROLS)
    help = help && !PortTouch::Shown(); // the buttons say it themselves
#endif
    if (help)
    {
        DrawHelp(width, height);
    }
    const Uint64 since = SDL_GetTicks() - sTakenAt;
    if (sName.empty())
    {
        return;
    }
    if (since < kFlashMs)
    {
        const u32 alpha = static_cast<u32>(200.0f * (1.0f - static_cast<f32>(since) / kFlashMs));
        Quad(0, 0, width, height, 0xFFFFFFu | alpha << 24);
    }
    const s32 result = sResult;
    if (since < kMessageMs && result != 0)
    {
        wchar_t text[160];
        const wchar_t* pSaid = PortSettings::Translate(result > 0 ? L"PHOTO SAVED" : L"THE PHOTO COULD NOT BE SAVED");
        PortSettings::Format(text, GTA2_COUNTOF(text), L"%ls: %hs", pSaid, sName.c_str());
        const f32 w = TextWidth(text);
        Quad((width - w) * 0.5f - 10 * ui, 14 * ui, (width + w) * 0.5f + 10 * ui, 38 * ui, 0xA0101010u);
        Text((width - w) * 0.5f, 18 * ui, text);
    }
}

bool WantsPixels()
{
    return sActive && sShot == kDrawn && sStill >= kStill;
}

void Save(const u8* pPixels, s32 width, s32 height)
{
    sShot = kNone;
    sTakenAt = SDL_GetTicks();
    sWriter.Wait();
    sName = NextName();
    sResult = 0;
    std::vector<unsigned char> pixels(pPixels, pPixels + static_cast<size_t>(width) * height * 4);
    const auto write = [pixels = std::move(pixels), width, height, name = sName]() mutable {
        for (size_t i = 3; i < pixels.size(); i += 4)
        {
            pixels[i] = 255; // what the frame keeps in its alpha is not the picture's
        }
        const bool ok = PortPass3D::SavePng(name.c_str(), pixels, width, height, false);
        fprintf(stderr, "[photo] %dx%d to %s (%s)\n", width, height, name.c_str(), ok ? "ok" : "failed");
        sResult = ok ? 1 : -1;
    };
#if defined(__EMSCRIPTEN__)
    auto now = write;
    now();
#else
    sWriter.mThread = std::thread(write);
#endif
}
} // namespace PortPhoto
