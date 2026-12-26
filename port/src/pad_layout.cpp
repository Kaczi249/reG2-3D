// GAMEPAD LAYOUT: the pad picture and the labels of its controls (port/src/pad_layout.hpp).
// The three pad pictures are generated vector drawings (port/resources/pad_pics.py: pad_xbox.png,
// pad_playstation.png, pad_nintendo.png), shaded with gradients, glossy buttons and a soft shadow; the geometry in the
// 100 x 64 design box below matches the generator so the labels' leader lines land on each control. The labels are
// read from the player's own pad bindings and the port's settings.
#include "pad_layout.hpp"

#if defined(GTA2_PORT)

#include "menu.hpp"
#include "png.hpp"
#include "settings.hpp"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <wchar.h>
#if defined(GTA2_PORT_SDL)
#include <SDL3/SDL.h>
// compat/src/pad.cpp: a control's pad button (0 A ... 11 RT, 224..227 the d-pad's left, right, up, down, 228..231 the
// left stick's left, right, up, down) and the pad at hand (0 Xbox, 1 PlayStation, 2 Nintendo).
int port_GetPadBinding(int control);
int port_PadKind();
// port/renderer/gbh_api.cpp: slot -1 draws untextured triangles (the leader lines), 13..15 the pad pictures.
void port_DrawPicture(s32 slot, s32 width, s32 height, const u32* pRgba, const f32* pXyuv, const u32* pColours, s32 count, bool nearest);
#endif

namespace PortPadLayout
{
namespace
{
// The page's view: ON FOOT or IN A CAR.
bool sInCar;

#if defined(GTA2_PORT_SDL)
// The pad kinds in the pictures' order.
enum PadKind
{
    kPadXbox,
    kPadPlayStation,
    kPadNintendo,
    kPadKinds,
};
// The pad controls a label points at: the triggers, shoulders, sticks, the d-pad's four directions, Back and Start.
enum Anchor
{
    kLt, kLb, kLStick, kL3, kDpadUp, kDpadLeft, kDpadRight, kDpadDown, kBack,
    kRt, kRb, kY, kB, kA, kX, kRStick, kR3, kStart,
    kNumAnchors
};
// The left side carries the first nine, the right side the rest.
bool RightSide(s32 anchor)
{
    return anchor >= kRt;
}
// Each anchor's pad binding code (compat/src/pad.cpp): -1 the left stick, -3 the right stick (no binding code, named
// by the page), 224..227 the d-pad's directions and 228..231 the left stick's.
const s32 kCode[kNumAnchors] = {10, 4, -1, 8, 226, 224, 225, 227, 6, 11, 5, 3, 1, 0, 2, -3, 9, 7};
// The d-pad's and the stick's binding codes the analog driving tests (compat/src/pad.cpp's car).
const s32 kPadLeft = 224;
const s32 kPadRight = 225;
const s32 kPadUp = 226;
const s32 kPadDown = 227;
const s32 kStickUp = 230;
const s32 kStickDown = 231;
const s32 kLookAround = 10;
// reG2-3D (turn 741): CAMERA VIEW, a binding of the port alone (compat/src/pad.cpp, frame3d.cpp's PollToggle)
const s32 kViewControl = 18;
// reG2-3D (turn 779): AIM (the pad's LT)
const s32 kAimControl = 19;
const s32 kNumControls = 20;

// The pads' control positions in the 100 x 64 design box (x right, y down), matching port/resources/pad_pics.py:
// the sticks, d-pad, face buttons' diamond centre and Back and Start.
struct PadSpec
{
    f32 mLStickX, mLStickY;
    f32 mRStickX, mRStickY;
    f32 mDpadX, mDpadY;
    f32 mFaceX, mFaceY;
    f32 mBackX, mBackY;
    f32 mStartX, mStartY;
};
const PadSpec kPads[kPadKinds] = {
    // Xbox: the left stick high, the d-pad low, the face buttons high, the right stick low.
    {24.5f, 26.5f, 75.5f, 45.0f, 20.5f, 46.0f, 78.0f, 26.0f, 43.0f, 34.0f, 57.0f, 34.0f},
    // PlayStation: the sticks side by side low, the d-pad and face buttons high.
    {26.0f, 46.5f, 74.0f, 46.5f, 23.0f, 26.0f, 77.0f, 26.0f, 36.5f, 19.5f, 63.5f, 19.5f},
    // Nintendo Switch: the left stick high, the d-pad low, the buttons high (B bottom, A right, X top, Y left).
    {24.5f, 26.5f, 75.5f, 45.0f, 20.5f, 46.0f, 78.0f, 26.0f, 43.0f, 34.0f, 57.0f, 34.0f},
};
// The shoulder buttons' boxes (x0, y0, x1, y1): LT, LB, RB, RT.
const f32 kShoulder[4][4] = {
    {10.0f, 0.5f, 27.0f, 8.5f}, {19.0f, 7.5f, 38.0f, 14.5f},
    {62.0f, 7.5f, 81.0f, 14.5f}, {73.0f, 0.5f, 90.0f, 8.5f},
};

struct AnchorPoint
{
    f32 mX;
    f32 mY;
};
// Where each anchor's leader line ends, in the 100 x 64 design box.
AnchorPoint AnchorAt(PadKind kind, s32 anchor)
{
    const PadSpec& p = kPads[kind];
    switch (anchor)
    {
        case kLt: return {(kShoulder[0][0] + kShoulder[0][2]) * 0.5f, (kShoulder[0][1] + kShoulder[0][3]) * 0.5f};
        case kLb: return {(kShoulder[1][0] + kShoulder[1][2]) * 0.5f, (kShoulder[1][1] + kShoulder[1][3]) * 0.5f};
        case kLStick: return {p.mLStickX, p.mLStickY};
        // The Xbox-style left stick has the d-pad below it, so its click label goes above.
        case kL3: return {p.mLStickX, p.mLStickY + (kind == kPadPlayStation ? 8.8f : -8.8f)};
        case kDpadUp: return {p.mDpadX, p.mDpadY - 7.0f};
        case kDpadLeft: return {p.mDpadX - 7.0f, p.mDpadY};
        case kDpadRight: return {p.mDpadX + 7.0f, p.mDpadY};
        case kDpadDown: return {p.mDpadX, p.mDpadY + 7.0f};
        case kBack: return {p.mBackX, p.mBackY};
        case kRt: return {(kShoulder[3][0] + kShoulder[3][2]) * 0.5f, (kShoulder[3][1] + kShoulder[3][3]) * 0.5f};
        case kRb: return {(kShoulder[2][0] + kShoulder[2][2]) * 0.5f, (kShoulder[2][1] + kShoulder[2][3]) * 0.5f};
        case kY: return {p.mFaceX, p.mFaceY - 7.0f};
        case kB: return {p.mFaceX + 7.0f, p.mFaceY};
        case kA: return {p.mFaceX, p.mFaceY + 7.0f};
        case kX: return {p.mFaceX - 7.0f, p.mFaceY};
        case kRStick: return {p.mRStickX, p.mRStickY};
        case kR3: return {p.mRStickX, p.mRStickY + 8.8f};
        case kStart: return {p.mStartX, p.mStartY};
        default: return {0.0f, 0.0f};
    }
}

// port/resources/pad_*.png (pad_pics.py), in port_DrawPicture's slots 13..15.
const unsigned char kXboxPng[] = {
#embed "../resources/pad_xbox.png"
};
const unsigned char kPlayStationPng[] = {
#embed "../resources/pad_playstation.png"
};
const unsigned char kNintendoPng[] = {
#embed "../resources/pad_nintendo.png"
};
const s32 kSlot[kPadKinds] = {13, 14, 15};
std::vector<u32> sPixels[kPadKinds];
s32 sWidth[kPadKinds];
s32 sHeight[kPadKinds];
bool sLoaded[kPadKinds];

bool Load(s32 kind)
{
    if (!sLoaded[kind])
    {
        sLoaded[kind] = true;
        const unsigned char* pPng = kind == kPadXbox ? kXboxPng : (kind == kPadPlayStation ? kPlayStationPng : kNintendoPng);
        const size_t size = kind == kPadXbox ? sizeof(kXboxPng) : (kind == kPadPlayStation ? sizeof(kPlayStationPng) : sizeof(kNintendoPng));
        if (!PortPng::Decode(pPng, size, &sPixels[kind], &sWidth[kind], &sHeight[kind]))
        {
            sPixels[kind].clear();
        }
    }
    return !sPixels[kind].empty();
}

struct Label
{
    const wchar_t* mLong;  // the one function on the button
    const wchar_t* mShort; // for a button shared by two functions (compat/src/pad.cpp's sharing rules)
};

// A control's function in this view, when a pad button can give it. False: none on a button in this situation
// (the movement controls on the d-pad, SPECIAL 3 which the game does nothing with, the stations outside a car, SPRINT
// and PUNCH in a car, ATTACK and the weapons in a car, the options that are off).
bool ControlLabel(s32 control, bool inCar, bool ltLooks, bool wheel, bool punch, bool sprint, bool dial, Label* pOut)
{
    switch (control)
    {
        case 0: *pOut = {L"FORWARD", L"FORWARD"}; return true;
        case 1: *pOut = {L"BACKWARD", L"BACKWARD"}; return true;
        case 2: *pOut = {L"LEFT", L"LEFT"}; return true;
        case 3: *pOut = {L"RIGHT", L"RIGHT"}; return true;
        // In a car the right trigger is the accelerator and the left one the brake (CarPadDown gives them to the pedals).
        case 4: if (inCar) { return false; } *pOut = {L"ATTACK", L"ATTACK"}; return true;
        case 5: *pOut = {L"ENTER OR EXIT", inCar ? L"EXIT" : L"ENTER"}; return true;
        case 6: *pOut = inCar ? Label{L"HANDBRAKE", L"BRAKE"} : Label{L"JUMP", L"JUMP"}; return true;
        // In a car the d-pad's left and right are the radio stations (the weapon switching is on foot).
        case 7: if (inCar) { return false; } *pOut = {L"PREVIOUS WEAPON", L"PREV"}; return true;
        case 8: if (inCar) { return false; } *pOut = {L"NEXT WEAPON", L"NEXT"}; return true;
        case 9:
            // The HORN OR TAUNT button is PUNCH's while the option is on and the player is on foot (PunchSharesSpecial).
            if (punch && !inCar)
            {
                return false;
            }
            *pOut = inCar ? Label{L"HORN", L"HORN"} : Label{L"TAUNT", L"TAUNT"};
            return true;
        case 10:
            // In a car the camera pan is the right stick's; ON FOOT with TWIN STICK and LOOK AROUND on its default
            // button it would be LOOK FURTHER.
            if (inCar)
            {
                return false;
            }
            *pOut = ltLooks ? Label{L"LOOK FURTHER", L"LOOK"} : Label{L"LOOK AROUND", L"LOOK"};
            return true;
        case 11:
            return false;
        case 12: *pOut = {L"SCORES", L"SCORES"}; return true;
        case 13: if (!inCar) { return false; } *pOut = {L"PREVIOUS STATION", L"RADIO"}; return true;
        case 14:
            if (!inCar)
            {
                return false;
            }
            *pOut = dial ? Label{L"RADIO DIAL", L"RADIO"} : Label{L"NEXT STATION", L"RADIO"};
            return true;
        case 15: if (inCar || !sprint) { return false; } *pOut = {L"SPRINT", L"SPRINT"}; return true;
        case 16: if (!wheel) { return false; } *pOut = {L"WEAPON WHEEL", L"WHEEL"}; return true;
        case 17: if (inCar || !punch) { return false; } *pOut = {L"PUNCH", L"PUNCH"}; return true;
        // reG2-3D (turn 741): the 2D/3D view toggle
        case kViewControl: *pOut = {L"CAMERA VIEW", L"VIEW"}; return true;
        // reG2-3D (turn 779): AIM (on foot; in a car the trigger is the brake pedal)
        case kAimControl: if (inCar) { return false; } *pOut = {L"AIM", L"AIM"}; return true;
        default: return false;
    }
}

// The translated text for one anchor: one function's full name, or two sharing the button as "PREV / WHEEL".
void AnchorLabel(s32 anchor, bool inCar, wchar_t* pOut, size_t size)
{
    pOut[0] = 0;
    // HYBRID drives twin stick whenever the pad is the device, so the pad's picture shows the twin-stick functions.
    const bool twinFoot = PortSettings::TwinStick() || PortSettings::Hybrid();
    const bool wheel = PortSettings::WeaponWheel();
    const bool punch = PortSettings::Punch();
    const bool sprint = PortSettings::Sprint();
    const bool dial = PortSettings::RadioDial();
    const bool ltLooks = twinFoot && port_GetPadBinding(kLookAround) == 10;
    // The triggers and the stick drive the car while FORWARD and BACKWARD keep the movement directions (CarAnalog).
    const int fwd = port_GetPadBinding(0), back = port_GetPadBinding(1);
    const bool analog = (fwd == kStickUp && back == kStickDown) || (fwd == kPadUp && back == kPadDown);
    Label labels[4];
    s32 n = 0;
    const auto add = [&](const wchar_t* pLong, const wchar_t* pShort)
    {
        if (n < 4)
        {
            labels[n].mLong = pLong;
            labels[n].mShort = pShort;
        }
        n++;
    };
    const s32 code = kCode[anchor];
    if (code == -1)
    {
        add(inCar ? L"STEER" : L"MOVE", inCar ? L"STEER" : L"MOVE");
    }
    else if (code == -3)
    {
        // On foot with TWIN STICK the right stick aims; otherwise (and in a car) it turns the 3D view (in the turret
        // vehicles with TWIN STICK it aims the roof gun, as on foot)
        add(twinFoot && !inCar ? L"AIM" : L"CAMERA", twinFoot && !inCar ? L"AIM" : L"CAMERA");
    }
    else if (code >= kPadLeft && code <= kPadDown && (port_GetPadBinding(0) == code || port_GetPadBinding(1) == code ||
                                                       port_GetPadBinding(2) == code || port_GetPadBinding(3) == code))
    {
        // A d-pad direction the player gave back to the movement controls: the page shows MOVE / STEER on it.
        add(inCar ? L"STEER" : L"MOVE", inCar ? L"STEER" : L"MOVE");
    }
    else
    {
        for (s32 control = 0; control < kNumControls; control++)
        {
            if (port_GetPadBinding(control) != code)
            {
                continue;
            }
            Label label;
            if (ControlLabel(control, inCar, ltLooks, wheel, punch, sprint, dial, &label))
            {
                add(label.mLong, label.mShort);
            }
        }
        if (code == 11 && !inCar && twinFoot)
        {
            add(L"ATTACK", L"ATTACK"); // RT attacks on foot with TWIN STICK
        }
        if (code == 11 && inCar && analog)
        {
            add(L"GAS", L"GAS"); // the right trigger drives
        }
        if (code == 10 && inCar && analog)
        {
            add(L"BRAKE", L"BRAKE"); // the left trigger brakes or reverses
        }
        if (code == 7)
        {
            add(L"MENU", L"MENU"); // Start opens the pause menu, whatever the controls
        }
        if (code == 9 && n == 0)
        {
            add(L"LOOK FURTHER", L"LOOK"); // R3, unless a control takes it (port_LookFurther)
        }
    }
    if (n <= 0)
    {
        return;
    }
    if (n == 1)
    {
        wcsncpy(pOut, PortSettings::Translate(labels[0].mLong), size - 1);
        pOut[size - 1] = 0;
        return;
    }
    const wchar_t* pFirst = labels[0].mShort;
    const wchar_t* pSecond = NULL;
    for (s32 i = 1; i < n && i < 4 && !pSecond; i++)
    {
        if (wcscmp(labels[i].mShort, pFirst) != 0)
        {
            pSecond = labels[i].mShort;
        }
    }
    if (!pSecond)
    {
        wcsncpy(pOut, PortSettings::Translate(pFirst), size - 1);
        pOut[size - 1] = 0;
        return;
    }
    PortSettings::Format(pOut, size, L"%ls / %ls", PortSettings::Translate(pFirst), PortSettings::Translate(pSecond));
}

// The picture's canvas: the design box (100 x 64) placed in the page, scaled to screen pixels.
const f32 kBoxW = 100.0f;
const f32 kBoxH = 64.0f;

// A line or a dot in screen pixels: the leader lines and their end dots.
void LinePx(f32 x0, f32 y0, f32 x1, f32 y1, f32 half, u32 colour)
{
    const f32 dx = x1 - x0, dy = y1 - y0;
    const f32 length = sqrtf(dx * dx + dy * dy);
    if (length < 1.0f)
    {
        return;
    }
    const f32 nx = -dy / length * half, ny = dx / length * half;
    const f32 xyuv[24] = {x0 + nx, y0 + ny, 0, 0, x1 + nx, y1 + ny, 0, 0, x1 - nx, y1 - ny, 0, 0,
                          x0 + nx, y0 + ny, 0, 0, x1 - nx, y1 - ny, 0, 0, x0 - nx, y0 - ny, 0, 0};
    const u32 colours[6] = {colour, colour, colour, colour, colour, colour};
    port_DrawPicture(-1, 0, 0, NULL, xyuv, colours, 6, false);
}

void DotPx(f32 x, f32 y, f32 half, u32 colour)
{
    const f32 xyuv[24] = {x - half, y - half, 0, 0, x + half, y - half, 0, 0, x + half, y + half, 0, 0,
                          x - half, y - half, 0, 0, x + half, y + half, 0, 0, x - half, y + half, 0, 0};
    const u32 colours[6] = {colour, colour, colour, colour, colour, colour};
    port_DrawPicture(-1, 0, 0, NULL, xyuv, colours, 6, false);
}
#endif
} // namespace

bool InCar()
{
    return sInCar;
}

void ToggleView()
{
    sInCar = !sInCar;
}

const wchar_t* ViewText()
{
    static wchar_t sText[64];
    PortSettings::Format(sText, 64, L"<  %ls  >", PortSettings::Translate(sInCar ? L"IN A CAR" : L"ON FOOT"));
    return sText;
}

s32 PictureKind()
{
#if defined(GTA2_PORT_SDL)
    const s32 choice = PortSettings::PadPicture();
    return choice >= 1 && choice <= 3 ? choice - 1 : port_PadKind();
#else
    return 0;
#endif
}

void Draw(f32 scale, f32 left, f32 top, f32 areaTop, f32 areaBottom)
{
#if defined(GTA2_PORT_SDL)
    const s32 kind = PictureKind();
    if (!Load(kind) || areaBottom - areaTop < 40.0f)
    {
        return;
    }
    const bool inCar = sInCar;
    // The labels at a little under the menu's text size: this page carries more of them (the d-pad's four directions
    // and the sticks), so the picture keeps its width between the two columns.
    const f32 kLabelScale = 0.78f;
    wchar_t labels[kNumAnchors][48];
    f32 widths[kNumAnchors];
    f32 widest[2] = {0, 0};
    AnchorPoint anchors[kNumAnchors];
    for (s32 a = 0; a < kNumAnchors; a++)
    {
        AnchorLabel(a, inCar, labels[a], sizeof(labels[a]) / sizeof(labels[a][0]));
        widths[a] = labels[a][0] ? PortMenu::ScreenRawText(labels[a], 0, 0, kLabelScale, false, false) : 0.0f;
        if (widths[a] > widest[RightSide(a) ? 1 : 0])
        {
            widest[RightSide(a) ? 1 : 0] = widths[a];
        }
        anchors[a] = AnchorAt(static_cast<PadKind>(kind), a);
    }
    // The picture as wide as fits between the two label columns (a narrower picture as the labels need the room).
    const f32 kMargin = 8, kTextGap = 8, kLine = 14;
    const f32 aspect = kBoxW / kBoxH;
    const f32 sideRoom = widest[0] > widest[1] ? widest[0] : widest[1];
    f32 pw = 300.0f;
    const f32 room = 640.0f - 2.0f * (kMargin + sideRoom + kTextGap + kLine);
    if (pw > room)
    {
        pw = room < 140.0f ? 140.0f : room;
    }
    f32 ph = pw / aspect;
    const f32 areaHeight = areaBottom - areaTop;
    if (ph > areaHeight)
    {
        ph = areaHeight;
        pw = ph * aspect;
    }
    const f32 px = (640.0f - pw) / 2.0f, py = areaTop + (areaHeight - ph) / 2.0f;
    // REG2_3D_PADLAYOUTDBG=1: the picture the page drew and how wide its label columns measure.
    static const bool sDbg = getenv("REG2_3D_PADLAYOUTDBG") != NULL;
    if (sDbg)
    {
        fprintf(stderr, "[padlayout] kind %s in car %d picture %.0fx%.0f at %.0f,%.0f in %.0f..%.0f, labels %.0f %.0f wide\n",
                kind == kPadXbox ? "xbox" : (kind == kPadPlayStation ? "playstation" : "nintendo"), inCar ? 1 : 0, pw, ph, px,
                py, areaTop, areaBottom, widest[0], widest[1]);
    }
    // The pad picture: the generated drawing, stretched across the picture's box.
    const f32 sx0 = left + px * scale, sy0 = top + py * scale, sx1 = left + (px + pw) * scale, sy1 = top + (py + ph) * scale;
    const u32 white = 0xFFFFFFFFu;
    const f32 xyuv[24] = {sx0, sy0, 0, 0, sx1, sy0, 1, 0, sx1, sy1, 1, 1, sx0, sy0, 0, 0, sx1, sy1, 1, 1, sx0, sy1, 0, 1};
    const u32 colours[6] = {white, white, white, white, white, white};
    port_DrawPicture(kSlot[kind], sWidth[kind], sHeight[kind], sPixels[kind].data(), xyuv, colours, 6, false);
    // The labels, each side's ordered from top to bottom on the picture (no crossing lines), centred on it.
    const u32 kLineColour = 0xBEC8B48Cu; // a soft blue-grey (bytes r, g, b, a)
    const u32 kDotColour = 0xFF8CE1F0u;
    const f32 u = pw / kBoxW;
    for (s32 side = 0; side < 2; side++)
    {
        s32 ids[kNumAnchors];
        s32 n = 0;
        for (s32 a = 0; a < kNumAnchors; a++)
        {
            if (!labels[a][0] || RightSide(a) != (side == 1))
            {
                continue;
            }
            s32 i = n++;
            while (i > 0 && anchors[ids[i - 1]].mY > anchors[a].mY)
            {
                ids[i] = ids[i - 1];
                i--;
            }
            ids[i] = a;
        }
        if (n == 0)
        {
            continue;
        }
        const f32 step = n > 1 ? fminf(18.0f, (areaHeight - 10.0f) / static_cast<f32>(n - 1)) : 18.0f;
        const f32 y0 = py + ph / 2.0f - step * (n - 1) / 2.0f;
        for (s32 r = 0; r < n; r++)
        {
            const s32 a = ids[r];
            const f32 y = y0 + step * r;
            const f32 w = widths[a];
            const f32 edge = side == 0 ? px - kLine : px + pw + kLine;
            f32 tx = side == 0 ? edge - kTextGap - w : edge + kTextGap;
            if (tx < 2.0f)
            {
                tx = 2.0f;
            }
            if (tx + w > 638.0f)
            {
                tx = 638.0f - w;
            }
            PortMenu::ScreenRawText(labels[a], left + tx * scale, top + y * scale, scale * kLabelScale, false, true);
            // From the label's edge to the control on the picture, a dot on it.
            const f32 ax = px + anchors[a].mX * u, ay = py + anchors[a].mY * u;
            const f32 lx = side == 0 ? tx + w + 3.0f : tx - 3.0f;
            const f32 ly = y + 8.0f * kLabelScale;
            LinePx(left + lx * scale, top + ly * scale, left + ax * scale, top + ay * scale, 0.9f * scale,
                   kLineColour);
            DotPx(left + ax * scale, top + ay * scale, 2.0f * scale, kDotColour);
        }
    }
#else
    (void)scale;
    (void)left;
    (void)top;
    (void)areaTop;
    (void)areaBottom;
#endif
}
} // namespace PortPadLayout

#endif
