// reG2-3D, PLAN-VR: the menu of the headset (see vr_menu.hpp).
#include "vr_menu.hpp"

#if defined(REG2_VR)

#include "menu_shell.hpp"
#include "pad_layout.hpp"
#include "settings.hpp"
#include "vr_play.hpp"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <wchar.h>

bool port_MenuUsesMouse();
bool port_TakeMouse(float* pX, float* pY, int* pLeft, int* pRight, int* pWheel);
void port_PointMouse(float u, float v, bool moved, int press, float wheel);

using namespace PortVR;

namespace PortVRMenu
{
namespace
{
enum Page
{
    kHome,
    kSettings,
    kControls,
};
bool sShown;
Page sPage;

// The pointer.
int sHand = 1;           // the hand that pulled its trigger last
bool sDown, sOn;
float sU, sV, sToldU = -1.0f, sToldV = -1.0f;
Uint64 sLast;
// reG2-3D (turn 1182): the sticks and the pointer take turns. A stick pushed in a menu puts the pointer away, and a clear
// move of the hand brings it back: a hand that shakes while its thumb pushes does not choose another row each time.
bool sAsleep;
float sSleepU, sSleepV; // where the hand pointed as the stick came to rest
Uint64 sAwakeFrom;

// The home page's tiles, on a grid of four columns.
enum Action
{
    kContinue,
    kStraighten,
    kToMap,
    kToSettings,
    kToControls,
    kToOptions,
    kToBrief,
    kToStats,
    kToLoad,
    kToGame,
    kNumTiles,
};
struct Tile
{
    Action mAction;
    s32 mColumn, mRow, mSpan;
    const wchar_t* mName;
    const wchar_t* mNote;
};
const Tile kTiles[kNumTiles] = {
    {kContinue, 0, 0, 2, L"CONTINUE", L"BACK TO THE STREET"},
    {kStraighten, 2, 0, 2, L"CENTRE THE VIEW", L"STRAIGHT AHEAD IS WHERE YOU LOOK"},
    {kToMap, 0, 1, 2, L"MAP", L"THE CITY AND YOUR WAYPOINT"},
    {kToSettings, 2, 1, 1, L"VR SETTINGS", NULL},
    {kToControls, 3, 1, 1, L"CONTROLS", NULL},
    {kToBrief, 0, 2, 1, L"BRIEF", NULL},
    {kToStats, 1, 2, 1, L"STATS", NULL},
    {kToOptions, 2, 2, 1, L"OPTIONS", NULL},
    {kToLoad, 3, 2, 1, L"LOAD", NULL},
    {kToGame, 0, 3, 4, L"SAVE OR QUIT", NULL},
};
s32 sTile;

// The settings page: a tab for each group of the VIRTUAL REALITY page's settings, and the group's rows.
const s32 kMaxTabs = 6;
s32 sTab, sRow;
bool sDragging;

const f32 kTop = 58.0f, kBottom = 432.0f, kGap = 8.0f;
const f32 kTabsWide = 178.0f, kValueWide = 212.0f; // the settings page's tabs, and a row's value between its two buttons
const f32 kKnob = 17.0f;                           // half a button's size

struct Box
{
    f32 mLeft, mTop, mRight, mBottom;
    bool Has(f32 x, f32 y) const { return x >= mLeft && x < mRight && y >= mTop && y < mBottom; }
};

Box TileBox(const Tile& tile)
{
    const f32 left = PortMenuShell::Left(), wide = (PortMenuShell::Right() - left + kGap) / 4.0f;
    const f32 tall[4] = {94.0f, 90.0f, 90.0f, 78.0f};
    f32 top = kTop;
    for (s32 row = 0; row < tile.mRow; row++)
    {
        top += tall[row] + kGap;
    }
    return {left + wide * static_cast<f32>(tile.mColumn), top, left + wide * static_cast<f32>(tile.mColumn + tile.mSpan) - kGap, top + tall[tile.mRow]};
}

// The canvas of the frame being drawn.
f32 sScale = 1.0f, sLeft, sTop;

f32 TextWidth(const wchar_t* pText, f32 size, bool small)
{
    return PortMenu::ScreenRawText(pText, 0, 0, size, small, false);
}

// A text already translated, `size` against the menus' own, no wider than `most`: from x (-1), about it (0), up to it (1).
void Text(const wchar_t* pText, f32 x, f32 y, f32 size, s32 align, f32 most, bool small = false)
{
    if (!pText || !*pText)
    {
        return;
    }
    const f32 plain = TextWidth(pText, size, small);
    const f32 fit = plain > most ? most / plain : 1.0f;
    const f32 wide = plain * fit;
    const f32 at = align < 0 ? x : (align > 0 ? x - wide : x - wide * 0.5f);
    // Made smaller, it keeps its middle on the line.
    PortMenu::ScreenRawText(pText, sLeft + at * sScale, sTop + (y + 8.0f * size * (1.0f - fit)) * sScale, sScale * size * fit, small, true);
}

s32 Tabs(s32 pFirst[kMaxTabs], s32 pCount[kMaxTabs], const wchar_t* pNames[kMaxTabs])
{
    s32 tabs = 0;
    for (s32 i = 0; i < PortSettings::kNumVrSettings; i++)
    {
        const PortSettings::Id id = PortSettings::kVrSettings[i];
        const bool group = PortSettings::IsGroup(id);
        if ((group || i == 0) && tabs < kMaxTabs)
        {
            pNames[tabs] = group ? PortSettings::Name(id) : L"VIEW";
            pFirst[tabs] = group ? i + 1 : i;
            pCount[tabs++] = 0;
        }
        pCount[tabs - 1] += group ? 0 : 1;
    }
    return tabs;
}

Box TabBox(s32 i)
{
    return {PortMenuShell::Left(), kTop + 52.0f * static_cast<f32>(i), PortMenuShell::Left() + kTabsWide, kTop + 52.0f * static_cast<f32>(i) + 46.0f};
}

const f32 kRowStep = 39.0f;
Box RowBox(s32 i)
{
    return {PortMenuShell::Left() + kTabsWide + kGap, kTop + kRowStep * static_cast<f32>(i), PortMenuShell::Right(), kTop + kRowStep * static_cast<f32>(i) + kRowStep - 4.0f};
}

PortMenu::Result Do(Action action)
{
    PortMenu::PauseTab tab = PortMenu::kGameTab;
    switch (action)
    {
        case kContinue:
            return PortMenu::kClosed;
        case kStraighten:
            PortVRPlay::Straighten();
            return PortMenu::kEntered;
        case kToSettings:
            sPage = kSettings;
            sTab = sRow = 0;
            return PortMenu::kEntered;
        case kToControls:
            sPage = kControls;
            return PortMenu::kEntered;
        case kToMap:
            tab = PortMenu::kMapTab;
            break;
        case kToOptions:
            tab = PortMenu::kOptionsTab;
            break;
        case kToBrief:
            tab = PortMenu::kBriefTab;
            break;
        case kToStats:
            tab = PortMenu::kStatsTab;
            break;
        case kToLoad:
            sShown = false;
            PortMenu::ShowLoad(); // turn 1214: a page of the GAME tab
            return PortMenu::kEntered;
        default:
            break;
    }
    sShown = false;
    if (tab == PortMenu::kMapTab)
    {
        PortMenu::ShowMap();
        return PortMenu::kEntered;
    }
    PortMenu::SelectPauseTab(tab);
    if (PortMenu::PauseTabBar())
    {
        PortMenu::HandleInput(PortMenu::kSelect); // into the page
    }
    return PortMenu::kEntered;
}

PortMenu::Result GoBack()
{
    if (sPage == kHome)
    {
        return PortMenu::kClosed;
    }
    sPage = kHome;
    sDragging = false;
    return PortMenu::kWentBack;
}

// The tile next to the chosen one that way: the nearest whose middle lies there.
PortMenu::Result Step(s32 dx, s32 dy)
{
    const Box from = TileBox(kTiles[sTile]);
    const f32 x = (from.mLeft + from.mRight) * 0.5f, y = (from.mTop + from.mBottom) * 0.5f;
    s32 best = -1;
    f32 bestFar = 1e9f;
    for (s32 i = 0; i < kNumTiles; i++)
    {
        const Box to = TileBox(kTiles[i]);
        const f32 ox = (to.mLeft + to.mRight) * 0.5f - x, oy = (to.mTop + to.mBottom) * 0.5f - y;
        const f32 ahead = ox * static_cast<f32>(dx) + oy * static_cast<f32>(dy), aside = fabsf(dx ? oy : ox);
        if (i == sTile || ahead < 20.0f || (dx && aside > 20.0f))
        {
            continue;
        }
        const f32 distance = ahead * 3.0f + aside;
        if (distance < bestFar)
        {
            bestFar = distance;
            best = i;
        }
    }
    if (best < 0)
    {
        return PortMenu::kNothing;
    }
    sTile = best;
    return dx + dy < 0 ? PortMenu::kMovedUp : PortMenu::kMovedDown;
}

PortMenu::Result Alter(PortSettings::Id id, s32 delta)
{
    if (!PortSettings::Enabled(id))
    {
        return PortMenu::kNothing;
    }
    PortSettings::Change(id, delta);
    return delta < 0 ? PortMenu::kLowered : PortMenu::kRaised;
}

void DrawHome(f32 x, f32 y, bool moved, bool click, PortMenu::Result* pResult)
{
    for (s32 i = 0; i < kNumTiles; i++)
    {
        const Tile& tile = kTiles[i];
        const Box box = TileBox(tile);
        if (box.Has(x, y) && (moved || click) && *pResult == PortMenu::kNothing)
        {
            if (sTile != i)
            {
                *pResult = i < sTile ? PortMenu::kMovedUp : PortMenu::kMovedDown;
                sTile = i;
            }
            if (click)
            {
                *pResult = Do(tile.mAction);
                if (!sShown || sPage != kHome)
                {
                    return;
                }
            }
        }
    }
    for (s32 i = 0; i < kNumTiles; i++)
    {
        const Tile& tile = kTiles[i];
        const Box box = TileBox(tile);
        const bool chosen = i == sTile;
        PortMenuShell::Panel(box.mLeft, box.mTop, box.mRight, box.mBottom);
        PortMenuShell::Fill(box.mLeft, box.mTop, box.mRight, box.mBottom, chosen ? PortMenuShell::kRed : 0x2A2C33, chosen ? 0.92f : 0.80f);
        PortMenuShell::Fill(box.mLeft, box.mBottom - 3.0f, box.mRight, box.mBottom, chosen ? 0xFFFFFF : PortMenuShell::kRed, 0.9f);
        const f32 middle = (box.mLeft + box.mRight) * 0.5f, high = box.mBottom - box.mTop, most = box.mRight - box.mLeft - 20.0f;
        const f32 size = tile.mSpan > 1 ? 1.45f : 1.15f;
        const f32 textTop = box.mTop + high * 0.5f - 9.0f * size - (tile.mNote ? 11.0f : 0.0f);
        Text(PortSettings::Translate(tile.mName), middle, textTop, size, 0, most);
        if (tile.mNote)
        {
            Text(PortSettings::Translate(tile.mNote), middle, box.mTop + high * 0.5f + 12.0f, 1.15f, 0, most, true);
        }
    }
}

void DrawSettings(f32 x, f32 y, bool moved, bool click, PortMenu::Result* pResult)
{
    s32 first[kMaxTabs], count[kMaxTabs];
    const wchar_t* names[kMaxTabs];
    const s32 tabs = Tabs(first, count, names);
    for (s32 i = 0; i < tabs; i++)
    {
        const Box box = TabBox(i);
        if (click && box.Has(x, y) && i != sTab)
        {
            sTab = i;
            sRow = 0;
            *pResult = PortMenu::kEntered;
        }
        PortMenuShell::Panel(box.mLeft, box.mTop, box.mRight, box.mBottom);
        PortMenuShell::Fill(box.mLeft, box.mTop, box.mRight, box.mBottom, i == sTab ? PortMenuShell::kRed : 0x2A2C33, i == sTab ? 0.92f : 0.80f);
        Text(PortSettings::Translate(names[i]), (box.mLeft + box.mRight) * 0.5f, box.mTop + 13.0f, 1.1f, 0, box.mRight - box.mLeft - 16.0f);
    }
    sDragging = sDragging && sDown; // a slider follows the hand while its trigger is held
    const f32 kPlusX = PortMenuShell::Right() - kKnob - 5.0f, kMinusX = kPlusX - kValueWide; // the middles of a row's two buttons
    for (s32 i = 0; i < count[sTab]; i++)
    {
        const PortSettings::Id id = PortSettings::kVrSettings[first[sTab] + i];
        const Box box = RowBox(i);
        const f32 middle = (box.mTop + box.mBottom) * 0.5f;
        const Box minus = {kMinusX - kKnob - 3.0f, box.mTop, kMinusX + kKnob + 3.0f, box.mBottom};
        const Box plus = {kPlusX - kKnob - 3.0f, box.mTop, kPlusX + kKnob + 3.0f, box.mBottom};
        const Box between = {minus.mRight, box.mTop, plus.mLeft, box.mBottom};
        const f32 railLeft = between.mLeft + 6.0f, railRight = between.mRight - 6.0f;
        s32 low = 0, high = 0, value = 0;
        const bool slider = PortSettings::Range(id, &low, &high, &value) && high > low;
        if (!sDragging && box.Has(x, y) && (moved || click))
        {
            if (i != sRow)
            {
                *pResult = i < sRow ? PortMenu::kMovedUp : PortMenu::kMovedDown;
                sRow = i;
            }
            if (click && minus.Has(x, y))
            {
                *pResult = Alter(id, -1);
            }
            else if (click && plus.Has(x, y))
            {
                *pResult = Alter(id, 1);
            }
            else if (click && between.Has(x, y))
            {
                sDragging = slider;
                *pResult = slider ? *pResult : Alter(id, 1);
            }
        }
        if (sDragging && slider && i == sRow && PortSettings::Enabled(id))
        {
            const f32 k = fminf(fmaxf((x - railLeft) / (railRight - railLeft), 0.0f), 1.0f);
            const s32 want = low + static_cast<s32>(k * static_cast<f32>(high - low) + 0.5f);
            // The setting has its own steps: as many as bring it nearest.
            for (s32 step = 0; step < 100; step++)
            {
                const s32 before = value;
                if (want == value)
                {
                    break;
                }
                PortSettings::Change(id, want > value ? 1 : -1);
                PortSettings::Range(id, &low, &high, &value);
                if (value == before)
                {
                    break;
                }
                *pResult = value > before ? PortMenu::kRaised : PortMenu::kLowered;
                if (abs(want - value) >= abs(want - before))
                {
                    PortSettings::Change(id, before > value ? 1 : -1);
                    PortSettings::Range(id, &low, &high, &value);
                    *pResult = PortMenu::kNothing;
                    break;
                }
            }
        }
        const bool on = PortSettings::Enabled(id);
        PortMenuShell::Fill(box.mLeft, box.mTop, box.mRight, box.mBottom, 0x2A2C33, 0.75f);
        if (i == sRow)
        {
            PortMenuShell::SelectedRow(box.mLeft, box.mTop, box.mRight, box.mBottom, true);
        }
        Text(PortSettings::Translate(PortSettings::Name(id)), box.mLeft + 10.0f, middle - 9.0f, 1.0f, -1, minus.mLeft - box.mLeft - 16.0f);
        for (s32 side = 0; side < 2 && on; side++)
        {
            const f32 at = side ? kPlusX : kMinusX;
            PortMenuShell::Fill(at - kKnob, middle - kKnob + 2.0f, at + kKnob, middle + kKnob - 2.0f, PortMenuShell::kDarkRed, 0.95f);
            PortMenuShell::Fill(at - 8.0f, middle - 1.5f, at + 8.0f, middle + 1.5f, 0xFFFFFF, 1.0f);
            if (side)
            {
                PortMenuShell::Fill(at - 1.5f, middle - 8.0f, at + 1.5f, middle + 8.0f, 0xFFFFFF, 1.0f);
            }
        }
        wchar_t text[PortSettings::kValueLength];
        PortSettings::Value(id, text);
        if (slider)
        {
            const f32 k = static_cast<f32>(value - low) / static_cast<f32>(high - low);
            const f32 knob = railLeft + (railRight - railLeft) * k;
            PortMenuShell::Fill(railLeft, middle + 8.0f, railRight, middle + 11.0f, 0xFFFFFF, 0.25f);
            PortMenuShell::Fill(railLeft, middle + 8.0f, knob, middle + 11.0f, PortMenuShell::kRed, 1.0f);
            PortMenuShell::Fill(knob - 4.0f, middle + 4.0f, knob + 4.0f, middle + 15.0f, 0xFFFFFF, 1.0f);
        }
        Text(text, (between.mLeft + between.mRight) * 0.5f, middle - (slider ? 15.0f : 9.0f), slider ? 0.9f : 1.0f, 0, between.mRight - between.mLeft - 8.0f);
    }
    if (sRow < count[sTab])
    {
        if (const wchar_t* pHelp = PortSettings::Help(PortSettings::kVrSettings[first[sTab] + sRow]))
        {
            Text(PortSettings::Translate(pHelp), 320.0f, 409.0f, 1.3f, 0, PortMenuShell::Right() - PortMenuShell::Left(), true);
        }
    }
}

void DrawControls(f32 x, f32 y, bool click, PortMenu::Result* pResult)
{
    for (s32 side = 0; side < 2; side++)
    {
        const Box box = {side ? 324.0f : PortMenuShell::Left(), kTop, side ? PortMenuShell::Right() : 316.0f, kTop + 40.0f};
        if (click && box.Has(x, y) && PortPadLayout::InCar() != (side == 1))
        {
            PortPadLayout::ToggleView();
            *pResult = PortMenu::kEntered;
        }
        const bool chosen = PortPadLayout::InCar() == (side == 1);
        PortMenuShell::Fill(box.mLeft, box.mTop, box.mRight, box.mBottom, chosen ? PortMenuShell::kRed : 0x2A2C33, chosen ? 0.92f : 0.80f);
        Text(PortSettings::Translate(side ? L"IN A CAR" : L"ON FOOT"), (box.mLeft + box.mRight) * 0.5f, box.mTop + 10.0f, 1.15f, 0, 260.0f);
    }
    // The layout is as wide as the canvas: larger, about the canvas's middle, where the frame has more room.
    const f32 grow = fminf((PortMenuShell::Right() - PortMenuShell::Left()) / (PortMenuShell::kRight - PortMenuShell::kMargin), 1.3f);
    PortPadLayout::DrawVr(sScale * grow, sLeft + 320.0f * (1.0f - grow) * sScale, sTop, (kTop + 50.0f) / grow, (kBottom - 4.0f) / grow);
}
} // namespace

void Point(const Rig& rig)
{
    const Uint64 now = SDL_GetTicks();
    const float dt = sLast ? fminf(static_cast<float>(now - sLast) * 0.001f, 0.1f) : 0.0f;
    sLast = now;
    if (!port_MenuUsesMouse())
    {
        if (sOn || sDown)
        {
            port_PointMouse(0.0f, 0.0f, false, -1, 0.0f);
        }
        sOn = sDown = false;
        sAsleep = false;
        sToldU = -1.0f;
        SetPointer(false, {}, {}, false);
        return;
    }
    static bool sPulled[2];
    int press = 0;
    for (int hand = 0; hand < 2; hand++)
    {
        const Controller& c = rig.mHand[hand];
        const bool pulled = c.mOn && c.mInput.mTrigger > (sPulled[hand] ? 0.35f : 0.60f);
        if (pulled && !sPulled[hand])
        {
            sHand = hand;
            press = 1;
        }
        else if (!pulled && sPulled[hand] && hand == sHand)
        {
            press = -1;
        }
        sPulled[hand] = pulled;
    }
    if (!rig.mHand[sHand].mOn && rig.mHand[1 - sHand].mOn)
    {
        sHand = 1 - sHand;
    }
    const Controller& c = rig.mHand[sHand];
    float u = 0.0f, v = 0.0f;
    Vec hit;
    const bool was = sOn;
    const bool pushed = fmaxf(fmaxf(fabsf(rig.mHand[0].mStick[0]), fabsf(rig.mHand[0].mStick[1])),
                              fmaxf(fabsf(rig.mHand[1].mStick[0]), fabsf(rig.mHand[1].mStick[1]))) > 0.35f;
    const bool hits = c.mOn && PointAt(c.mAim, &u, &v, &hit);
    // On the map both are at work at once: the stick moves it, the hand points at a place. And a pulled trigger drags on.
    if (pushed && !sDown && !press && !MovesMap())
    {
        if (!sAsleep)
        {
            port_PointMouse(0.5f, 0.999f, true, 0, 0.0f); // off the rows and the buttons: none stays lit
        }
        sAsleep = true;
        sAwakeFrom = now + 200;
        sSleepU = u;
        sSleepV = v;
    }
    else if (sAsleep && now > sAwakeFrom)
    {
        const float du = u - sSleepU, dv = v - sSleepV;
        sAsleep = hits && du * du + dv * dv < 0.045f * 0.045f;
    }
    if (sAsleep)
    {
        sOn = sDown = false; // the trigger takes the chosen row meanwhile, as A does (PortVRPlay::Button)
        sToldU = -1.0f;
        SetPointer(false, {}, {}, false);
        return;
    }
    sOn = hits;
    if (!sOn)
    {
        if (sDown)
        {
            port_PointMouse(sU, sV, false, -1, 0.0f);
        }
        sDown = false;
        SetPointer(false, {}, {}, false);
        return;
    }
    // A hand shakes: slow moves are smoothed, quick ones are not.
    const float gap = sqrtf((u - sU) * (u - sU) + (v - sV) * (v - sV));
    const float k = !was || gap > 0.05f ? 1.0f : 1.0f - expf(-dt / (0.02f + 0.06f * (1.0f - gap / 0.05f)));
    sU += (u - sU) * k;
    sV += (v - sV) * k;
    const bool moved = fabsf(sU - sToldU) > 0.004f || fabsf(sV - sToldV) > 0.006f;
    if (moved || press > 0)
    {
        sToldU = sU;
        sToldV = sV;
    }
    if (PortVRPlay::Skips())
    {
        press = 0; // it ends the movie (PortVRPlay::Button): the page after it is not clicked as well
    }
    sDown = press > 0 || (sDown && press == 0);
    port_PointMouse(sU, sV, moved, press, 0.0f);
    if (press > 0)
    {
        Buzz(sHand, 0.4f, 0.02f);
    }
    SetPointer(true, c.mAim.mAt, hit, sDown);
}

bool Pointing()
{
    return sOn;
}

void Open()
{
    sShown = Running() && PortMenu::PauseTabsActive();
    sPage = kHome;
    sTile = kContinue;
    sDragging = false;
}

bool Shown()
{
    return sShown && Running();
}

bool MovesMap()
{
    return PortMenu::OnMap() && !Shown();
}

bool ComeHome()
{
    if (!Running() || !PortMenu::PauseTabsActive())
    {
        return false;
    }
    sShown = true;
    sPage = kHome;
    return true;
}

PortMenu::Result Key(PortMenu::Input input)
{
    if (input == PortMenu::kCancel)
    {
        return GoBack();
    }
    if (sPage == kControls)
    {
        if (input == PortMenu::kLeft || input == PortMenu::kRight || input == PortMenu::kSelect)
        {
            PortPadLayout::ToggleView();
            return PortMenu::kEntered;
        }
        return PortMenu::kNothing;
    }
    if (sPage == kHome)
    {
        switch (input)
        {
            case PortMenu::kUp:
                return Step(0, -1);
            case PortMenu::kDown:
                return Step(0, 1);
            case PortMenu::kLeft:
                return Step(-1, 0);
            case PortMenu::kRight:
                return Step(1, 0);
            case PortMenu::kSelect:
                return Do(kTiles[sTile].mAction);
            default:
                return PortMenu::kNothing;
        }
    }
    s32 first[kMaxTabs], count[kMaxTabs];
    const wchar_t* names[kMaxTabs];
    const s32 tabs = Tabs(first, count, names);
    const PortSettings::Id id = PortSettings::kVrSettings[first[sTab] + (sRow < count[sTab] ? sRow : 0)];
    switch (input)
    {
        case PortMenu::kUp:
        case PortMenu::kDown:
        {
            // Past a tab's last row comes the next tab's first.
            const bool up = input == PortMenu::kUp;
            sRow += up ? -1 : 1;
            if (sRow < 0 || sRow >= count[sTab])
            {
                sTab = (sTab + (up ? tabs - 1 : 1)) % tabs;
                sRow = up ? count[sTab] - 1 : 0;
            }
            return up ? PortMenu::kMovedUp : PortMenu::kMovedDown;
        }
        case PortMenu::kLeft:
            return Alter(id, -1);
        case PortMenu::kRight:
        case PortMenu::kSelect:
            return Alter(id, 1);
        default:
            return PortMenu::kNothing;
    }
}

PortMenu::Result Draw(f32 scale, f32 left, f32 top)
{
    sScale = scale;
    sLeft = left;
    sTop = top;
    float frameX = 0.0f, frameY = 0.0f;
    int clicks = 0, rights = 0, wheel = 0;
    const bool moved = port_TakeMouse(&frameX, &frameY, &clicks, &rights, &wheel);
    const f32 x = (frameX - left) / scale, y = (frameY - top) / scale;
    PortMenu::Result result = rights ? GoBack() : PortMenu::kNothing;
    // reG2-3D (turn 1165): the header's buttons: X closes the menu from any page, the arrow goes back to the home page.
    // On some headsets the menu button is the system's own, and B is not where one looks for a way out.
    static bool sLitClose, sLitBack;
    const bool onClose = PortMenuShell::CloseAt(x, y), onBack = sPage != kHome && PortMenuShell::BackAt(x, y);
    sLitClose = moved ? onClose : sLitClose;
    sLitBack = moved ? onBack : sLitBack;
    if (clicks > 0 && onClose)
    {
        sDragging = false;
        result = PortMenu::kClosed;
    }
    else if (clicks > 0 && onBack)
    {
        result = GoBack();
        clicks = 0;
    }
    if (result == PortMenu::kClosed)
    {
        return result;
    }
    // Over the street the page is a sheet of dark glass; on the flat screen it has the menus' own backdrop.
    if (EyesReady())
    {
        BeginHud(PortPass3D::Renderer()); // the messages under it go
        const f32 from = PortMenuShell::Left() - 20.0f, to = PortMenuShell::Right() + 20.0f;
        PortMenuShell::Fill(from, 0.0f, to, 478.0f, 0x0B0C10, 0.86f);
        PortMenuShell::Fill(from, 0.0f, to, 2.0f, PortMenuShell::kRed, 1.0f);
        PortMenuShell::Fill(from, 476.0f, to, 478.0f, PortMenuShell::kRed, 1.0f);
    }
    else
    {
        PortMenuShell::Backdrop();
    }
    PortMenuShell::Header(true, false);
    PortMenuShell::Close(sLitClose);
    const f32 titleX = PortMenuShell::Left() + (sPage == kHome ? 0.0f : PortMenuShell::kCloseWidth + 14.0f);
    if (sPage != kHome)
    {
        PortMenuShell::BackButton(sLitBack);
    }
    PortMenu::DrawPageTitle(PortSettings::Translate(sPage == kSettings ? L"VR SETTINGS" : (sPage == kControls ? L"CONTROLS" : L"PAUSE")),
                            left + titleX * scale, top + PortMenuShell::kTitleY * scale, scale);
    const bool click = clicks > 0;
    if (sPage == kSettings)
    {
        DrawSettings(x, y, moved, click, &result);
    }
    else if (sPage == kControls)
    {
        DrawControls(x, y, click, &result);
    }
    else
    {
        DrawHome(x, y, moved, click, &result);
    }
    PortMenuShell::FooterRule();
    wchar_t text[160];
    PortSettings::Format(text, 160, L"%ls     A - %ls     B - %ls", PortSettings::Translate(L"POINT, TRIGGER - CHOOSE"), PortSettings::Translate(L"CHOOSE"),
                         PortSettings::Translate(L"BACK"));
    Text(text, 320.0f, 449.0f, 1.25f, 0, 590.0f, true);
    return result;
}
} // namespace PortVRMenu

#endif // REG2_VR
