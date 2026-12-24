// GAMEPAD LAYOUT: the pad picture and the labels of its controls (port/src/pad_layout.hpp).
// Turn 737: the pad is drawn in code (a data-driven schematic for each of the three pads) instead of the embedded
// CC0 pictures with measured anchors, so every button's shape and place is one table and easy to edit; the labels are
// read from the player's own pad bindings and the port's settings.
#include "pad_layout.hpp"

#if defined(GTA2_PORT)

#include "menu.hpp"
#include "settings.hpp"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#if defined(GTA2_PORT_SDL)
#include <SDL3/SDL.h>
// compat/src/pad.cpp: a control's pad button (0 A ... 11 RT, 224..227 the d-pad's left, right, up, down) and the pad
// at hand (0 Xbox, 1 PlayStation, 2 Nintendo).
int port_GetPadBinding(int control);
int port_PadKind();
// port/renderer/gbh_api.cpp: slot -1 draws untextured triangles (the pad's shapes and the leader lines).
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
// The pad controls a label points at (the rat port's gta2_padview.h: PV_LT .. PV_START).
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
// reG2-3D (turn 741): CAMERA VIEW, a binding of the port alone (compat/src/pad.cpp, frame3d.cpp's PollToggle)
const s32 kViewControl = 18;
// reG2-3D (turn 779): AIM (the pad's LT)
const s32 kAimControl = 19;
const s32 kNumControls = 20;

// The pad's drawing in a 100 x 64 design box (x right, y down). All the geometry is here: one row per pad, edit a
// coordinate to move a control on the picture (the labels' leader lines follow its anchor).
enum FaceGlyph
{
    kFaceLetters,   // A, B, X, Y in the buttons' own colours
    kFaceShapes,    // PlayStation: cross, circle, triangle, square
    kFaceNintendo,  // A, B, X, Y, dark buttons
};
struct PadSpec
{
    FaceGlyph mGlyph;
    // Face buttons: bottom (SDL south), right (east), top (north), left (west).
    const wchar_t* mFace[4];
    // Shoulder buttons: LT, LB, RB, RT.
    const wchar_t* mShoulder[4];
    u32 mFaceColour[4]; // the face buttons' fill (letters) or their glyph colour (shapes)
    f32 mDpadX, mDpadY;
    f32 mLStickX, mLStickY;
    f32 mRStickX, mRStickY;
    f32 mFaceX, mFaceY;
    f32 mBackX, mBackY;
    f32 mStartX, mStartY;
};
// Points are RGBA in the little-endian byte order port_DrawPicture takes (r low, a high).
u32 Rgba(u32 r, u32 g, u32 b, u32 a = 255)
{
    return r | (g << 8) | (b << 16) | (a << 24);
}
// The layout's palette: the body, its rim, the buttons and the neutral glyphs.
const u32 kBody = 0xFF2C3037u, kRim = 0xFF4A5160u, kPanel = 0xFF3B414Du, kButton = 0xFF697280u,
          kDark = 0xFF1C1F25u, kLight = 0xFFE8ECF2u, kStick = 0xFF566071u;

// The pad tables. Coordinates in the 100 x 64 box.
const PadSpec kPads[kPadKinds] = {
    // Xbox: the left stick high, the d-pad low, the face buttons high, the right stick low.
    {kFaceLetters, {L"A", L"B", L"Y", L"X"}, {L"LT", L"LB", L"RB", L"RT"},
     {Rgba(84, 196, 84), Rgba(214, 72, 66), Rgba(232, 200, 72), Rgba(76, 128, 214)},
     20.0f, 45.0f, 24.0f, 26.0f, 76.0f, 45.0f, 78.0f, 27.0f, 44.0f, 29.0f, 56.0f, 29.0f},
    // PlayStation: the sticks side by side low, the d-pad and face buttons high.
    {kFaceShapes, {L"X", L"O", L"T", L"S"}, {L"L2", L"L1", L"R1", L"R2"},
     {kLight, kLight, kLight, kLight},
     23.0f, 26.0f, 25.0f, 46.0f, 75.0f, 46.0f, 77.0f, 26.0f, 44.0f, 30.0f, 56.0f, 30.0f},
    // Nintendo Switch: the left stick high, the d-pad low, the buttons of the Switch (A right, B bottom, X top, Y left).
    {kFaceNintendo, {L"B", L"A", L"X", L"Y"}, {L"ZL", L"L", L"R", L"ZR"},
     {kLight, kLight, kLight, kLight},
     20.0f, 45.0f, 24.0f, 26.0f, 76.0f, 45.0f, 78.0f, 27.0f, 44.0f, 28.0f, 56.0f, 28.0f},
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
        case kL3: return {p.mLStickX, p.mLStickY + 8.6f};
        case kDpad: return {p.mDpadX, p.mDpadY};
        case kBack: return {p.mBackX, p.mBackY};
        case kRt: return {(kShoulder[3][0] + kShoulder[3][2]) * 0.5f, (kShoulder[3][1] + kShoulder[3][3]) * 0.5f};
        case kRb: return {(kShoulder[2][0] + kShoulder[2][2]) * 0.5f, (kShoulder[2][1] + kShoulder[2][3]) * 0.5f};
        case kY: return {p.mFaceX, p.mFaceY - 7.0f};
        case kB: return {p.mFaceX + 7.0f, p.mFaceY};
        case kA: return {p.mFaceX, p.mFaceY + 7.0f};
        case kX: return {p.mFaceX - 7.0f, p.mFaceY};
        case kRStick: return {p.mRStickX, p.mRStickY};
        case kR3: return {p.mRStickX, p.mRStickY + 8.6f};
        case kStart: return {p.mStartX, p.mStartY};
        default: return {0.0f, 0.0f};
    }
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
struct Canvas
{
    f32 mLeft;
    f32 mTop;
    f32 mScale;
    f32 mPx;
    f32 mPy;
    f32 mU; // canvas units per design unit

    f32 X(f32 x) const { return mLeft + (mPx + x * mU) * mScale; }
    f32 Y(f32 y) const { return mTop + (mPy + y * mU) * mScale; }
    f32 S(f32 s) const { return s * mU * mScale; }
};

// Untextured triangles from screen-space vertices (x, y, ...).
void Triangles(const f32* pPts, s32 count, u32 colour)
{
    f32 xyuv[96 * 4];
    u32 colours[96];
    for (s32 start = 0; start < count; start += 96)
    {
        const s32 n = count - start < 96 ? count - start : 96;
        for (s32 i = 0; i < n; i++)
        {
            xyuv[i * 4] = pPts[(start + i) * 2];
            xyuv[i * 4 + 1] = pPts[(start + i) * 2 + 1];
            xyuv[i * 4 + 2] = 0;
            xyuv[i * 4 + 3] = 0;
            colours[i] = colour;
        }
        port_DrawPicture(-1, 0, 0, NULL, xyuv, colours, n, false);
    }
}

// A convex polygon (design coordinates) as a triangle fan.
void Polygon(const Canvas& c, const f32* pPts, s32 n, u32 colour)
{
    f32 tri[128 * 2];
    for (s32 i = 1; i + 1 < n && (i + 1) * 3 <= 128 * 2; i++)
    {
        tri[(i - 1) * 6] = c.X(pPts[0]);
        tri[(i - 1) * 6 + 1] = c.Y(pPts[1]);
        tri[(i - 1) * 6 + 2] = c.X(pPts[i * 2]);
        tri[(i - 1) * 6 + 3] = c.Y(pPts[i * 2 + 1]);
        tri[(i - 1) * 6 + 4] = c.X(pPts[(i + 1) * 2]);
        tri[(i - 1) * 6 + 5] = c.Y(pPts[(i + 1) * 2 + 1]);
    }
    Triangles(tri, n >= 3 ? (n - 2) * 3 : 0, colour);
}

void Circle(const Canvas& c, f32 cx, f32 cy, f32 r, u32 colour)
{
    const s32 n = 28;
    f32 pts[n * 2];
    for (s32 i = 0; i < n; i++)
    {
        const f32 a = static_cast<f32>(i) * 6.2831853f / static_cast<f32>(n);
        pts[i * 2] = cx + cosf(a) * r;
        pts[i * 2 + 1] = cy + sinf(a) * r;
    }
    Polygon(c, pts, n, colour);
}

void Ring(const Canvas& c, f32 cx, f32 cy, f32 r0, f32 r1, u32 colour)
{
    const s32 n = 28;
    f32 xyuv[n * 24];
    u32 colours[n * 6];
    for (s32 i = 0; i < n; i++)
    {
        const f32 a0 = static_cast<f32>(i) * 6.2831853f / static_cast<f32>(n);
        const f32 a1 = static_cast<f32>(i + 1) * 6.2831853f / static_cast<f32>(n);
        const f32 p[4][2] = {{cx + cosf(a0) * r0, cy + sinf(a0) * r0},
                             {cx + cosf(a1) * r0, cy + sinf(a1) * r0},
                             {cx + cosf(a1) * r1, cy + sinf(a1) * r1},
                             {cx + cosf(a0) * r1, cy + sinf(a0) * r1}};
        const s32 order[6] = {0, 1, 2, 0, 2, 3};
        for (s32 k = 0; k < 6; k++)
        {
            xyuv[(i * 6 + k) * 4] = c.X(p[order[k]][0]);
            xyuv[(i * 6 + k) * 4 + 1] = c.Y(p[order[k]][1]);
            xyuv[(i * 6 + k) * 4 + 2] = 0;
            xyuv[(i * 6 + k) * 4 + 3] = 0;
            colours[i * 6 + k] = colour;
        }
    }
    port_DrawPicture(-1, 0, 0, NULL, xyuv, colours, n * 6, false);
}

void RoundedRect(const Canvas& c, f32 x0, f32 y0, f32 x1, f32 y1, f32 r, u32 colour)
{
    if (x1 < x0)
    {
        const f32 t = x0;
        x0 = x1;
        x1 = t;
    }
    if (y1 < y0)
    {
        const f32 t = y0;
        y0 = y1;
        y1 = t;
    }
    const f32 half = fminf(x1 - x0, y1 - y0) * 0.5f;
    r = r > half ? half : (r < 0.0f ? 0.0f : r);
    if (r < 0.25f)
    {
        const f32 pts[8] = {x0, y0, x1, y0, x1, y1, x0, y1};
        Polygon(c, pts, 4, colour);
        return;
    }
    // Four corner arcs (6 steps each) clockwise.
    f32 pts[4 * 7 * 2];
    s32 n = 0;
    const f32 cx[4] = {x1 - r, x1 - r, x0 + r, x0 + r};
    const f32 cy[4] = {y0 + r, y1 - r, y1 - r, y0 + r};
    const f32 start[4] = {-90.0f, 0.0f, 90.0f, 180.0f};
    for (s32 k = 0; k < 4; k++)
    {
        for (s32 i = 0; i <= 6; i++)
        {
            const f32 a = (start[k] + 90.0f * static_cast<f32>(i) / 6.0f) * 3.14159265f / 180.0f;
            pts[n * 2] = cx[k] + cosf(a) * r;
            pts[n * 2 + 1] = cy[k] + sinf(a) * r;
            n++;
        }
    }
    Polygon(c, pts, n, colour);
}

// A bar from (x0, y0) to (x1, y1) in design units, half its thickness wide.
void Bar(const Canvas& c, f32 x0, f32 y0, f32 x1, f32 y1, f32 half, u32 colour)
{
    const f32 dx = x1 - x0, dy = y1 - y0;
    const f32 length = sqrtf(dx * dx + dy * dy);
    if (length < 1e-4f)
    {
        return;
    }
    const f32 nx = -dy / length * half, ny = dx / length * half;
    const f32 pts[8] = {x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny};
    Polygon(c, pts, 4, colour);
}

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

// A button's text, centred at a design point.
void ButtonText(const Canvas& c, const wchar_t* pText, f32 x, f32 y, f32 textScale, u32 colour)
{
    if (!pText || !pText[0])
    {
        return;
    }
    const f32 w = PortMenu::ScreenRawText(pText, 0.0f, 0.0f, c.mScale * textScale, true, false);
    PortMenu::ScreenRawText(pText, c.X(x) - w * 0.5f, c.Y(y) - 7.0f * textScale * c.mScale, c.mScale * textScale, true, true);
}

// The PlayStation face glyphs: cross, circle, triangle and square (anchor order: bottom, right, top, left), drawn as
// bars and rings in the face colour.
void DrawFaceShape(const Canvas& c, const PadSpec& p, s32 which, f32 x, f32 y, f32 r)
{
    const u32 colour = p.mFaceColour[which];
    const f32 half = 0.75f;
    switch (which)
    {
        case 0: // bottom: cross
            Bar(c, x - r * 0.62f, y - r * 0.62f, x + r * 0.62f, y + r * 0.62f, half, colour);
            Bar(c, x + r * 0.62f, y - r * 0.62f, x - r * 0.62f, y + r * 0.62f, half, colour);
            break;
        case 1: // right: circle
            Ring(c, x, y, r * 0.5f, r * 0.5f + half * 1.6f, colour);
            break;
        case 2: // top: triangle
            Bar(c, x, y - r * 0.68f, x + r * 0.68f, y + r * 0.55f, half, colour);
            Bar(c, x + r * 0.68f, y + r * 0.55f, x - r * 0.68f, y + r * 0.55f, half, colour);
            Bar(c, x - r * 0.68f, y + r * 0.55f, x, y - r * 0.68f, half, colour);
            break;
        default: // left: square
            RoundedRect(c, x - r * 0.58f, y - r * 0.58f, x + r * 0.58f, y - r * 0.58f + half * 1.6f, 0.0f, colour);
            RoundedRect(c, x - r * 0.58f, y + r * 0.58f - half * 1.6f, x + r * 0.58f, y + r * 0.58f, 0.0f, colour);
            RoundedRect(c, x - r * 0.58f, y - r * 0.58f, x - r * 0.58f + half * 1.6f, y + r * 0.58f, 0.0f, colour);
            RoundedRect(c, x + r * 0.58f - half * 1.6f, y - r * 0.58f, x + r * 0.58f, y + r * 0.58f, 0.0f, colour);
            break;
    }
}

// The pad in the canvas: body, grips, shoulders, sticks, d-pad, face buttons, Back and Start.
void DrawPad(const Canvas& c, PadKind kind)
{
    const PadSpec& p = kPads[kind];
    // Body and grips: a rim then the fill.
    RoundedRect(c, 4.0f, 12.0f, 96.0f, 48.0f, 15.0f, kRim);
    RoundedRect(c, 3.0f, 30.0f, 30.0f, 61.0f, 12.0f, kRim);
    RoundedRect(c, 70.0f, 30.0f, 97.0f, 61.0f, 12.0f, kRim);
    RoundedRect(c, 5.2f, 13.2f, 94.8f, 46.8f, 13.8f, kBody);
    RoundedRect(c, 4.2f, 30.0f, 28.8f, 59.8f, 11.0f, kBody);
    RoundedRect(c, 71.2f, 30.0f, 95.8f, 59.8f, 11.0f, kBody);
    // The centre panel's seam.
    RoundedRect(c, 38.0f, 34.5f, 62.0f, 37.0f, 1.2f, kRim);
    // The shoulder buttons, on the body's top edge.
    for (s32 i = 0; i < 4; i++)
    {
        const f32* b = kShoulder[i];
        RoundedRect(c, b[0], b[1], b[2], b[3], 3.2f, kRim);
        RoundedRect(c, b[0] + 0.8f, b[1] + 0.8f, b[2] - 0.8f, b[3] - 0.8f, 2.5f, kButton);
        ButtonText(c, p.mShoulder[i], (b[0] + b[2]) * 0.5f, (b[1] + b[3]) * 0.5f, 1.05f, kDark);
    }

    // D-pad: two rounded bars forming the cross, a rim then the buttons.
    RoundedRect(c, p.mDpadX - 9.2f, p.mDpadY - 3.2f, p.mDpadX + 9.2f, p.mDpadY + 3.2f, 2.0f, kRim);
    RoundedRect(c, p.mDpadX - 3.2f, p.mDpadY - 9.2f, p.mDpadX + 3.2f, p.mDpadY + 9.2f, 2.0f, kRim);
    RoundedRect(c, p.mDpadX - 8.4f, p.mDpadY - 2.5f, p.mDpadX + 8.4f, p.mDpadY + 2.5f, 1.5f, kButton);
    RoundedRect(c, p.mDpadX - 2.5f, p.mDpadY - 8.4f, p.mDpadX + 2.5f, p.mDpadY + 8.4f, 1.5f, kButton);
    Circle(c, p.mDpadX, p.mDpadY, 1.6f, kPanel);
    // The four directions' little notches.
    const f32 dn = 0.85f;
    Bar(c, p.mDpadX, p.mDpadY - 6.2f, p.mDpadX, p.mDpadY - 4.6f, dn, kDark);
    Bar(c, p.mDpadX, p.mDpadY + 6.2f, p.mDpadX, p.mDpadY + 4.6f, dn, kDark);
    Bar(c, p.mDpadX - 6.2f, p.mDpadY, p.mDpadX - 4.6f, p.mDpadY, dn, kDark);
    Bar(c, p.mDpadX + 4.6f, p.mDpadY, p.mDpadX + 6.2f, p.mDpadY, dn, kDark);

    // Face buttons in the diamond (bottom, right, top, left).
    const f32 fx[4] = {p.mFaceX, p.mFaceX + 7.0f, p.mFaceX, p.mFaceX - 7.0f};
    const f32 fy[4] = {p.mFaceY + 7.0f, p.mFaceY, p.mFaceY - 7.0f, p.mFaceY};
    for (s32 i = 0; i < 4; i++)
    {
        Circle(c, fx[i], fy[i], 5.2f, kRim);
        if (p.mGlyph == kFaceLetters)
        {
            Circle(c, fx[i], fy[i], 4.4f, p.mFaceColour[i]);
        }
        else if (p.mGlyph == kFaceNintendo)
        {
            Circle(c, fx[i], fy[i], 4.4f, kStick);
        }
        else
        {
            Circle(c, fx[i], fy[i], 4.4f, kDark);
        }
        if (p.mGlyph == kFaceShapes)
        {
            DrawFaceShape(c, p, i, fx[i], fy[i], 4.0f);
        }
        else
        {
            ButtonText(c, p.mFace[i], fx[i], fy[i], 1.25f, kLight);
        }
    }

    // Left stick, with the L3 ring (a press of the stick) marked on its base.
    for (s32 stick = 0; stick < 2; stick++)
    {
        const f32 sx = stick ? p.mRStickX : p.mLStickX;
        const f32 sy = stick ? p.mRStickY : p.mLStickY;
        Circle(c, sx, sy, 8.6f, kRim);
        Ring(c, sx, sy, 6.9f, 8.1f, kPanel);
        Circle(c, sx, sy, 6.3f, kPanel);
        Circle(c, sx, sy, 4.5f, kStick);
        Ring(c, sx, sy, 2.2f, 3.0f, kRim);
        Circle(c, sx, sy, 2.2f, kButton);
        // The Xbox's left stick has the d-pad just below it: its click label goes above the stick there.
        const f32 ly = (kind == kPadXbox || kind == kPadNintendo) && stick == 0 ? sy - 9.4f : sy + 9.4f;
        ButtonText(c, stick ? L"R3" : L"L3", sx, ly, 0.9f, kLight);
    }

    // Back and Start: two small buttons with their icons (two cards and three lines).
    for (s32 button = 0; button < 2; button++)
    {
        const f32 bx = button ? p.mStartX : p.mBackX;
        const f32 by = button ? p.mStartY : p.mBackY;
        RoundedRect(c, bx - 5.6f, by - 2.9f, bx + 5.6f, by + 2.9f, 2.2f, kRim);
        RoundedRect(c, bx - 4.8f, by - 2.1f, bx + 4.8f, by + 2.1f, 1.6f, kButton);
        if (button)
        {
            RoundedRect(c, bx - 2.6f, by - 1.3f, bx + 2.6f, by - 0.7f, 0.0f, kDark);
            RoundedRect(c, bx - 2.6f, by - 0.3f, bx + 2.6f, by + 0.3f, 0.0f, kDark);
            RoundedRect(c, bx - 2.6f, by + 0.7f, bx + 2.6f, by + 1.3f, 0.0f, kDark);
        }
        else
        {
            RoundedRect(c, bx - 2.8f, by - 1.3f, bx - 0.2f, by + 1.0f, 0.4f, kDark);
            RoundedRect(c, bx + 0.2f, by - 1.0f, bx + 2.8f, by + 1.3f, 0.4f, kDark);
        }
    }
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
    if (areaBottom - areaTop < 40.0f)
    {
        return;
    }
    const bool inCar = sInCar;
    wchar_t labels[kNumAnchors][48];
    f32 widths[kNumAnchors];
    f32 widest[2] = {0, 0};
    AnchorPoint anchors[kNumAnchors];
    for (s32 a = 0; a < kNumAnchors; a++)
    {
        AnchorLabel(a, inCar, labels[a], sizeof(labels[a]) / sizeof(labels[a][0]));
        widths[a] = labels[a][0] ? PortMenu::ScreenRawText(labels[a], 0, 0, 1.0f, false, false) : 0.0f;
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
    // The pad picture.
    const Canvas c = {left, top, scale, px, py, pw / kBoxW};
    DrawPad(c, static_cast<PadKind>(kind));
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
            const f32 ax = px + anchors[a].mX * c.mU, ay = py + anchors[a].mY * c.mU;
            const f32 lx = side == 0 ? tx + w + 3.0f : tx - 3.0f;
            const f32 ly = y + 8.0f;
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
