// GAMEPAD LAYOUT: the pad picture and the labels of its controls (port/src/pad_layout.hpp).
// Port of GTA 2 Recompiled (MIT, almost-drowned-rat) src/gta2_padview.c: the three CC0 pad drawings and the anchor
// table measured on them (docs-3d/PLAN-GTA2-RECOMPILED.md P2.3); the labels are our own, read from the pad bindings
// and the port's settings.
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
// compat/src/pad.cpp: a control's pad button (0 A ... 11 RT, 224..227 the d-pad's left, right, up, down) and the pad
// at hand (0 Xbox, 1 PlayStation, 2 Nintendo).
int port_GetPadBinding(int control);
int port_PadKind();
// port/renderer/gbh_api.cpp: slot -1 draws untextured (the leader lines), 13..15 the pad pictures.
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
// The pad controls a label points at, in the pictures' order (the rat port's gta2_padview.h: PV_LT .. PV_START).
enum Anchor
{
    kLt, kLb, kLStick, kL3, kDpad, kBack,
    kRt, kRb, kY, kB, kA, kX, kRStick, kR3, kStart,
    kNumAnchors
};
// The left side carries the first six, the right side the rest (the rat port's gta2_pad_right).
bool RightSide(s32 anchor)
{
    return anchor >= kRt;
}
// Each control's pad binding code (compat/src/pad.cpp: 0 A ... 11 RT): -1 the left stick, -2 the d-pad, -3 the right
// stick (no binding code, named by the page).
const s32 kCode[kNumAnchors] = {10, 4, -1, 8, -2, 6, 11, 5, 3, 1, 0, 2, -3, 9, 7};
// The d-pad's binding codes the analog driving tests (FORWARD on up and BACKWARD on down, compat/src/pad.cpp's car).
const s32 kPadUp = 226;
const s32 kPadDown = 227;
const s32 kLookAround = 10;

// Each control's point on the trimmed pictures, 0..1 of their width and height (measured on the rat port's drawings:
// gta2_padview.c's k_anchor).
const f32 kAnchor[kPadKinds][kNumAnchors][2] = {
    {
        {0.17f, 0.01f}, {0.25f, 0.04f}, {0.218f, 0.212f}, {0.218f, 0.26f}, {0.353f, 0.446f}, {0.40f, 0.235f},
        {0.83f, 0.01f}, {0.75f, 0.04f}, {0.788f, 0.127f}, {0.86f, 0.231f}, {0.788f, 0.331f}, {0.716f, 0.231f},
        {0.647f, 0.45f}, {0.647f, 0.50f}, {0.606f, 0.235f},
    },
    {
        {0.16f, 0.03f}, {0.24f, 0.09f}, {0.35f, 0.60f}, {0.35f, 0.66f}, {0.20f, 0.36f}, {0.408f, 0.394f},
        {0.84f, 0.03f}, {0.76f, 0.09f}, {0.795f, 0.249f}, {0.868f, 0.37f}, {0.795f, 0.486f}, {0.722f, 0.37f},
        {0.645f, 0.60f}, {0.645f, 0.66f}, {0.583f, 0.394f},
    },
    {
        {0.22f, 0.04f}, {0.25f, 0.10f}, {0.27f, 0.32f}, {0.27f, 0.37f}, {0.27f, 0.586f}, {0.325f, 0.152f},
        {0.78f, 0.04f}, {0.75f, 0.10f}, {0.733f, 0.246f}, {0.775f, 0.316f}, {0.733f, 0.385f}, {0.69f, 0.316f},
        {0.725f, 0.586f}, {0.725f, 0.636f}, {0.675f, 0.152f},
    },
};

// port/resources/pad_*.png (pad_pics.py from the CC0 drawings, CREDITS-pads.md), in port_DrawPicture's slots 13..15.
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

// A control's function in this view, when a pad button can give it. False: none on a button in this situation (the
// movement controls on the d-pad, SPECIAL 3 which the game does nothing with, the stations outside a car, SPRINT and
// PUNCH in a car, the options that are off).
bool ControlLabel(s32 control, bool inCar, bool ltLooks, bool wheel, bool punch, bool sprint, bool dial, Label* pOut)
{
    switch (control)
    {
        case 0: *pOut = {L"FORWARD", L"FORWARD"}; return true;
        case 1: *pOut = {L"BACKWARD", L"BACKWARD"}; return true;
        case 2: *pOut = {L"LEFT", L"LEFT"}; return true;
        case 3: *pOut = {L"RIGHT", L"RIGHT"}; return true;
        case 4: *pOut = {L"ATTACK", L"ATTACK"}; return true;
        case 5: *pOut = {L"ENTER OR EXIT", inCar ? L"EXIT" : L"ENTER"}; return true;
        case 6: *pOut = inCar ? Label{L"HANDBRAKE", L"BRAKE"} : Label{L"JUMP", L"JUMP"}; return true;
        case 7: *pOut = {L"PREVIOUS WEAPON", L"PREV"}; return true;
        case 8: *pOut = {L"NEXT WEAPON", L"NEXT"}; return true;
        case 9:
            // The HORN OR TAUNT button is PUNCH's while the option is on and the player is on foot (PunchSharesSpecial).
            if (punch && !inCar)
            {
                return false;
            }
            *pOut = inCar ? Label{L"HORN", L"HORN"} : Label{L"TAUNT", L"TAUNT"};
            return true;
        case 10:
            // In a car the LOOK AROUND button is the brake's; the game presses it from L3 instead (CarPadDown).
            if (inCar)
            {
                return false;
            }
            // On foot with TWIN STICK and LOOK AROUND on its default button (LT) it is LOOK FURTHER (LtLooks).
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
        default: return false;
    }
}

// The translated text for one anchor: one function's full name, or two sharing the button as "PREV / WHEEL".
void AnchorLabel(s32 anchor, bool inCar, wchar_t* pOut, size_t size)
{
    pOut[0] = 0;
    const bool twinFoot = PortSettings::TwinStick();
    const bool wheel = PortSettings::WeaponWheel();
    const bool punch = PortSettings::Punch();
    const bool sprint = PortSettings::Sprint();
    const bool dial = PortSettings::RadioDial();
    const bool ltLooks = twinFoot && port_GetPadBinding(kLookAround) == 10;
    // The triggers and the stick drive the car while FORWARD and BACKWARD keep the d-pad's up and down (CarAnalog).
    const bool analog = port_GetPadBinding(0) == kPadUp && port_GetPadBinding(1) == kPadDown;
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
    if (code == -1 || code == -2)
    {
        add(inCar ? L"STEER" : L"MOVE", inCar ? L"STEER" : L"MOVE");
    }
    else if (code == -3)
    {
        // On foot with TWIN STICK the right stick aims; otherwise (and in a car) it turns the 3D view (in the turret
        // vehicles with TWIN STICK it aims the roof gun, as on foot)
        add(twinFoot && !inCar ? L"AIM" : L"CAMERA", twinFoot && !inCar ? L"AIM" : L"CAMERA");
    }
    else
    {
        for (s32 control = 0; control < 18; control++)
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

// A quad of one colour in screen pixels: the leader lines and their dots (the untextured slot -1).
void Quad(const f32* pXyuv, u32 colour)
{
    const u32 colours[6] = {colour, colour, colour, colour, colour, colour};
    port_DrawPicture(-1, 0, 0, NULL, pXyuv, colours, 6, false);
}

void Line(f32 x0, f32 y0, f32 x1, f32 y1, f32 half, u32 colour)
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
    Quad(xyuv, colour);
}

void Dot(f32 x, f32 y, f32 half, u32 colour)
{
    const f32 xyuv[24] = {x - half, y - half, 0, 0, x + half, y - half, 0, 0, x + half, y + half, 0, 0,
                          x - half, y - half, 0, 0, x + half, y + half, 0, 0, x - half, y + half, 0, 0};
    Quad(xyuv, colour);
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
    const f32 aspect = static_cast<f32>(sWidth[kind]) / static_cast<f32>(sHeight[kind]);
    wchar_t labels[kNumAnchors][48];
    f32 widths[kNumAnchors];
    f32 widest[2] = {0, 0};
    for (s32 a = 0; a < kNumAnchors; a++)
    {
        AnchorLabel(a, inCar, labels[a], sizeof(labels[a]) / sizeof(labels[a][0]));
        widths[a] = labels[a][0] ? PortMenu::ScreenRawText(labels[a], 0, 0, 1.0f, false, false) : 0.0f;
        if (widths[a] > widest[RightSide(a) ? 1 : 0])
        {
            widest[RightSide(a) ? 1 : 0] = widths[a];
        }
    }
    // The picture as wide as fits between the two label columns (a narrower picture as the labels need the room).
    const f32 kMargin = 8, kTextGap = 8, kLine = 14;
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
    // The picture.
    const f32 sx0 = left + px * scale, sy0 = top + py * scale, sx1 = left + (px + pw) * scale, sy1 = top + (py + ph) * scale;
    const u32 white = 0xFFFFFFFFu;
    const f32 xyuv[24] = {sx0, sy0, 0, 0, sx1, sy0, 1, 0, sx1, sy1, 1, 1, sx0, sy0, 0, 0, sx1, sy1, 1, 1, sx0, sy1, 0, 1};
    const u32 colours[6] = {white, white, white, white, white, white};
    port_DrawPicture(kSlot[kind], sWidth[kind], sHeight[kind], sPixels[kind].data(), xyuv, colours, 6, false);
    // The labels, each side's ordered from top to bottom on the picture (no crossing lines), centred on it.
    const u32 kLineColour = 0xBEC8B48Cu; // a soft blue-grey (bytes r, g, b, a)
    const u32 kDotColour = 0xFF8CE1F0u;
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
            while (i > 0 && kAnchor[kind][ids[i - 1]][1] > kAnchor[kind][a][1])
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
        const f32 step = 20.0f;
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
            PortMenu::ScreenRawText(labels[a], left + tx * scale, top + y * scale, scale, false, true);
            // From the label's edge to the control on the picture, a dot on it.
            const f32 ax = px + kAnchor[kind][a][0] * pw, ay = py + kAnchor[kind][a][1] * ph;
            const f32 lx = side == 0 ? tx + w + 3.0f : tx - 3.0f;
            const f32 ly = y + 8.0f;
            Line(left + lx * scale, top + ly * scale, left + ax * scale, top + ay * scale, 0.9f * scale,
                 kLineColour);
            Dot(left + ax * scale, top + ay * scale, 2.0f * scale, kDotColour);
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
