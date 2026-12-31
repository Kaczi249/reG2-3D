// WEAPON WHEEL: the rat port's gta2_wheel.c (see weapon_wheel.hpp, docs-3d/PLAN-GTA2-RECOMPILED.md P2.1).
#include "weapon_wheel.hpp"

#if defined(GTA2_PORT)

#include "Camera.hpp"
#include "Draw.hpp"
#include "Frontend.hpp"
#include "Game.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "Weapon.hpp"
#include "enums.hpp"
#include "gtx_0x106C.hpp"
#include "input_bits.hpp"
#include "minimap.hpp"
#include "pause_menu.hpp"
#include "radio_dial.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "winmain.hpp"
#include "../vr/vr_play.hpp" // reG2-3D (PLAN-VR)
#include "../vr/xr_session.hpp"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// compat/src/pad.cpp: the WEAPON WHEEL binding's state and the right stick (x right, y up), and whether the binding
// shares the PREVIOUS WEAPON pad button (a tap is previous, a hold the wheel).
bool port_WheelHeld();
bool port_WheelShared();
void port_WheelStick(float* pX, float* pY);
// port/renderer/gbh_api.cpp: the port's own interface triangles (slot -1: no texture, colours r|g<<8|b<<16|a<<24).
void port_DrawMinimap(s32 slot, s32 width, s32 height, const u32* pRgba, u32 version, const f32* pXyuv, const u32* pColours,
                      s32 count);

namespace PortWeaponWheel
{
bool Cut(int weapon)
{
    return (weapon > weapon_type::dual_pistol && weapon < weapon_type::car_bomb) || weapon >= weapon_type::weapon_0x17;
}

namespace
{
// The pieces: a weapon the player has (0..27, Player::mWeapons), the fists (-1, no weapon) or the car's toggle (-2).
const s16 kFists = -1;
const s16 kToggle = -2;
// The pie's order on foot, alike ones side by side (the rat port's k_order): fists, electro baton, pistol, dual
// pistol, machine gun, silenced machine gun, shotgun, rocket launcher, electrogun, flamethrower, molotov cocktail,
// grenade. The types the game was left without (Cut) have no piece: their pictures are the HUD's letters.
const s16 kOrder[] = {kFists, 7, 0, 10, 1, 9, 6, 2, 3, 8, 4, 5};
const s32 kMaxItems = 32;
const s32 kCarFirst = weapon_type::car_bomb; // 15
const s32 kFootEnd = weapon_type::car_bomb;
const s32 kCarEnd = 28; // Player::mWeapons' slots in a car (SelectNextOrPrevWeapon's max_idx)
const u32 kSlow = 4;    // the slow motion: a logic step lasts four times as long
const u32 kHoldMs = 250;   // the shared pad button: held this long it is the wheel, shorter a tap (PREVIOUS WEAPON)
const u32 kToggleMs = 350; // the toggle piece pointed this long switches the set
const f32 kTau = 6.2831853f;
// The pie in layout pixels (their 480 is our HUD scale 1).
const f32 kPieRadius = 150.0f;
const f32 kHubRadius = 40.0f;
const f32 kIconLift = 4.0f; // the picture sits a little above its piece's middle, the ammo under it
// The fist's art is 20 texels across (the HUD has no picture for it); the rat port draws it half again as big as the
// shared factor would, so it reads at a glance beside the weapons' own pictures.
const f32 kFistBoost = 1.5f;
const f32 kAmmoDrop = 22.0f;
// REG2_3D_WHEELDBG=1: the pieces, the selection and the switch, printed as they happen.
const bool sDbg = getenv("REG2_3D_WHEELDBG") != NULL;

s16 sItem[kMaxItems];
s32 sNItem;
bool sOpen;       // the wheel is up
bool sDriving;
bool sViewFoot;   // in a car: the foot weapons shown (the toggle on top); false: the car's own
s32 sSel = -1;    // the pointed piece, -1 none
u32 sSelMs;       // when the pointed piece last changed (the toggle's wait)
bool sToggleArmed;
u32 sHeldBack; // NEXT / PREVIOUS WEAPON down since before the wheel opened: the game's again once let go
// The button and its shared use with PREVIOUS WEAPON (compat/src/pad.cpp's bindings).
bool sHeldWas;
u32 sHeldSince;
bool sPrevTap;       // a tap of the shared button: one PREVIOUS WEAPON press for the game
bool sPadSharedDown; // the shared button is down: the PREVIOUS WEAPON key is held back meanwhile
// After letting go in a network game: the weapon wanted, reached by the game's own NEXT / PREVIOUS presses.
bool sSwitching;
s16 sTarget;
s32 sDir; // +1 NEXT, -1 PREVIOUS
s32 sPhase;
s32 sSteps;

Player* Local()
{
    return gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
}

bool HasWeapon(Player* p, s16 w)
{
    return w == kFists || (w >= 0 && w < kCarEnd && p->mWeapons[w] && p->mWeapons[w]->HasAmmo());
}

// What the wheel shows: not the slots of the weapons cut from the game, which a cheat fills all the same.
bool Shown(Player* p, s16 w)
{
    return HasWeapon(p, w) && !Cut(w);
}

bool Driving(Player* p)
{
    return p->mPlayerPed && p->mPlayerPed->get_car() != NULL;
}

bool Usable(Player* p)
{
    if (!p || !p->mPlayerPed || !p->GetInUse() || p->mKfWeaponMode || p->mDisableAllControls || p->mWastedOrBusted ||
        p->mShowQuitMessage)
    {
        return false;
    }
    if (gGame_0x40->IsPaused() || PortPauseMenu::IsOpen())
    {
        return false;
    }
    return !PortSaves::Replaying();
}

// The pieces again (ammo can run out meanwhile); the pointed weapon stays pointed where it still is.
void Collect(Player* p)
{
    const s16 was = sSel >= 0 && sSel < sNItem ? sItem[sSel] : kFists;
    const bool had = sSel >= 0;
    sNItem = 0;
    bool carAny = false;
    for (s32 w = kCarFirst; w < kCarEnd; w++)
    {
        carAny = carAny || Shown(p, static_cast<s16>(w));
    }
    if (sDriving && carAny)
    {
        sItem[sNItem++] = kToggle; // on top
    }
    if (!sDriving || !carAny || sViewFoot)
    {
        for (s32 i = 0; i < static_cast<s32>(sizeof(kOrder) / sizeof(kOrder[0])) && sNItem < kMaxItems; i++)
        {
            if (Shown(p, kOrder[i]))
            {
                sItem[sNItem++] = kOrder[i];
            }
        }
    }
    else
    {
        for (s32 w = kCarFirst; w < kCarEnd; w++)
        {
            if (Shown(p, static_cast<s16>(w)))
            {
                sItem[sNItem++] = static_cast<s16>(w);
            }
        }
    }
    sSel = -1;
    if (had)
    {
        for (s32 i = 0; i < sNItem; i++)
        {
            if (sItem[i] == was)
            {
                sSel = i;
                break;
            }
        }
    }
}

s32 ItemOf(s16 w)
{
    for (s32 i = 0; i < sNItem; i++)
    {
        if (sItem[i] == w)
        {
            return i;
        }
    }
    return -1;
}

// A network game's switch: the game's NEXT order (SelectNextOrPrevWeapon: no weapon, then the slots upward, on foot
// 0..14, in a car 0..27); the shorter way round decides NEXT or PREVIOUS (a car weapon: back from no weapon).
void StartSwitch(Player* p, s16 want)
{
    s16 order[kCarEnd + 1];
    s32 n = 0, from = -1, to = -1;
    order[n++] = kFists;
    const s32 end = sDriving ? kCarEnd : kFootEnd;
    for (s32 w = 0; w < end; w++)
    {
        if (HasWeapon(p, static_cast<s16>(w)))
        {
            order[n++] = static_cast<s16>(w);
        }
    }
    for (s32 i = 0; i < n; i++)
    {
        if (order[i] == p->mCurrWeaponIdx)
        {
            from = i;
        }
        if (order[i] == want)
        {
            to = i;
        }
    }
    if (to < 0)
    {
        return;
    }
    const s32 fwd = from < 0 ? 1 : (to - from + n) % n;
    sTarget = want;
    sDir = from < 0 || fwd <= n - fwd ? 1 : -1;
    sSwitching = true;
    sPhase = sSteps = 0;
}

// ---- drawing ------------------------------------------------------------------------------------------------------
// One quad from (x0, y0) to (x1, y1) in screen pixels, blended.
void Quad(f32 x0, f32 y0, f32 x1, f32 y1, u32 rgba)
{
    const f32 xyuv[24] = {x0, y0, 0, 0, x1, y0, 0, 0, x1, y1, 0, 0, x0, y0, 0, 0, x1, y1, 0, 0, x0, y1, 0, 0};
    const u32 colours[6] = {rgba, rgba, rgba, rgba, rgba, rgba};
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, 6);
}

// A ring piece: radius r0..r1, angles a0..a1 (0 at the top, clockwise), in screen pixels.
void Sector(f32 cx, f32 cy, f32 r0, f32 r1, f32 a0, f32 a1, u32 rgba)
{
    const s32 kChunk = 16; // quads per call (DrawXyuv's 96 vertices)
    f32 xyuv[kChunk * 24];
    u32 colours[kChunk * 6];
    s32 n = static_cast<s32>(ceilf((a1 - a0) / (kTau / 96.0f)));
    if (n < 1)
    {
        n = 1;
    }
    s32 count = 0;
    static const u8 kQuad[6] = {0, 1, 2, 0, 2, 3};
    for (s32 k = 0; k < n; k++)
    {
        const f32 b0 = a0 + (a1 - a0) * static_cast<f32>(k) / static_cast<f32>(n);
        const f32 b1 = a0 + (a1 - a0) * static_cast<f32>(k + 1) / static_cast<f32>(n);
        const f32 s0 = sinf(b0), c0 = cosf(b0), s1 = sinf(b1), c1 = cosf(b1);
        const f32 p[8] = {cx + s0 * r0, cy - c0 * r0, cx + s0 * r1, cy - c0 * r1,
                          cx + s1 * r1, cy - c1 * r1, cx + s1 * r0, cy - c1 * r0};
        for (s32 v = 0; v < 6; v++)
        {
            f32* o = &xyuv[count * 4];
            o[0] = p[kQuad[v] * 2];
            o[1] = p[kQuad[v] * 2 + 1];
            o[2] = 0.0f;
            o[3] = 0.0f;
            colours[count++] = rgba;
        }
        if (count == kChunk * 6 || k == n - 1)
        {
            port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, count);
            count = 0;
        }
    }
}

// A filled disc (the hub).
void Disc(f32 cx, f32 cy, f32 r, u32 rgba)
{
    static const s32 kSides = 40;
    static f32 sXyuv[kSides * 3 * 4];
    static u32 sColours[kSides * 3];
    for (s32 i = 0; i < kSides; i++)
    {
        const f32 a0 = kTau * static_cast<f32>(i) / kSides, a1 = kTau * static_cast<f32>(i + 1) / kSides;
        const f32 pts[3][2] = {{cx, cy}, {cx + sinf(a0) * r, cy - cosf(a0) * r}, {cx + sinf(a1) * r, cy - cosf(a1) * r}};
        for (s32 v = 0; v < 3; v++)
        {
            f32* o = &sXyuv[(i * 3 + v) * 4];
            o[0] = pts[v][0];
            o[1] = pts[v][1];
            o[2] = 0.0f;
            o[3] = 0.0f;
            sColours[i * 3 + v] = rgba;
        }
    }
    port_DrawMinimap(-1, 0, 0, NULL, 0, sXyuv, sColours, kSides * 3);
}

// The weapons' pictures (sprite type 6, frame 85 + type) and the names, as the rat port's.
const wchar_t* WeaponName(s16 w)
{
    static const wchar_t* const kNames[11] = {L"PISTOL", L"MACHINE GUN", L"ROCKET LAUNCHER", L"ELECTROGUN", L"MOLOTOV COCKTAIL",
                                              L"GRENADE", L"SHOTGUN", L"ELECTRO BATON", L"FLAMETHROWER", L"SILENCED MACHINE GUN",
                                              L"DUAL PISTOL"};
    if (w == kToggle)
    {
        return PortSettings::Translate(sViewFoot ? L"VEHICLE WEAPONS" : L"WEAPONS");
    }
    if (w == kFists)
    {
        return PortSettings::Translate(L"FISTS");
    }
    return PortSettings::Translate(w >= 0 && w < 11 ? kNames[w] : L"VEHICLE WEAPON");
}

// The fists' picture (the HUD has none): a fist in skin tones; 'k' a darker line (fingers, edge), 'g' skin, 'h'
// light skin, '.' clear. A green rim round it, as the HUD's weapon pictures have.
const char* const kFist[] = {
    "....................",
    ".....kkkkkkkkkk.....",
    "....khhhhhhhhhhkk...",
    "...khhghhghhghhgkk..",
    "...khgkhgkhgkhgkgk..",
    "...kggkggkggkggkgk..",
    "...kkkkkkkkkkkkgkk..",
    "..khhhhhhkgggggggk..",
    "..khgggggggkggggggk.",
    "..kggggggggkgggggk..",
    "..kkkkkkkkgggggggk..",
    "....kggggggggggk....",
    "....kkgggggggggk....",
    ".....kkkkkkkkkk.....",
    "....................",
};
const s32 kFistW = 20, kFistH = 15;
u32 sFist[kFistW * kFistH];
bool sFistMade;

void MakeFist()
{
    if (sFistMade)
    {
        return;
    }
    sFistMade = true;
    for (s32 y = 0; y < kFistH; y++)
    {
        for (s32 x = 0; x < kFistW; x++)
        {
            const char c = kFist[y][x];
            // r | g << 8 | b << 16 | a << 24
            sFist[y * kFistW + x] = c == 'k' ? 0xFF4A70A8u : c == 'g' ? 0xFF6C9CD8u : c == 'h' ? 0xFF9CC8F0u : 0u;
        }
    }
    u32 rim[kFistW * kFistH] = {};
    for (s32 y = 0; y < kFistH; y++)
    {
        for (s32 x = 0; x < kFistW; x++)
        {
            if (sFist[y * kFistW + x])
            {
                continue;
            }
            for (s32 dy = -1; dy <= 1 && !rim[y * kFistW + x]; dy++)
            {
                for (s32 dx = -1; dx <= 1; dx++)
                {
                    const s32 nx = x + dx, ny = y + dy;
                    if (nx >= 0 && ny >= 0 && nx < kFistW && ny < kFistH && sFist[ny * kFistW + nx])
                    {
                        rim[y * kFistW + x] = 0xFF3CE03Cu;
                        break;
                    }
                }
            }
        }
    }
    for (s32 i = 0; i < kFistW * kFistH; i++)
    {
        if (rim[i])
        {
            sFist[i] = rim[i];
        }
    }
}

void DrawFist(f32 cx, f32 cy, f32 texel)
{
    MakeFist();
    const s32 kChunk = 64; // quads per call
    f32 xyuv[kChunk * 24];
    u32 colours[kChunk * 6];
    s32 count = 0;
    const f32 x0 = cx - kFistW * texel * 0.5f, y0 = cy - kFistH * texel * 0.5f;
    for (s32 y = 0; y < kFistH; y++)
    {
        for (s32 x = 0; x < kFistW; x++)
        {
            const u32 c = sFist[y * kFistW + x];
            if (!c)
            {
                continue;
            }
            const f32 l = x0 + x * texel, t = y0 + y * texel, r = l + texel, b = t + texel;
            const f32 q[24] = {l, t, 0, 0, r, t, 0, 0, r, b, 0, 0, l, t, 0, 0, r, b, 0, 0, l, b, 0, 0};
            memcpy(&xyuv[count * 4], q, sizeof(q));
            for (s32 v = 0; v < 6; v++)
            {
                colours[count++] = c;
            }
            if (count == kChunk * 6)
            {
                port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, count);
                count = 0;
            }
        }
    }
    if (count > 0)
    {
        port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, count);
    }
}

s32 IconSize(s32 sprite, s32* pW, s32* pH)
{
    if (!gGtx_0x106C || sprite < 0 || sprite >= gGtx_0x106C->GetSpriteBaseOfType(sprite_types_enum::user_6))
    {
        return 0;
    }
    const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::user_6, sprite));
    if (!pIndex || !pIndex->mWidth || !pIndex->mHeight)
    {
        return 0;
    }
    *pW = pIndex->mWidth;
    *pH = pIndex->mHeight;
    return *pW > *pH ? *pW : *pH;
}

// Text of the wheel at the HUD's scale times `scale`, its left at x and its top at y (screen pixels); its width.
f32 Text(f32 x, f32 y, const wchar_t* pText, f32 scale, s16 font, s32 paletteType, s16 palette)
{
    if (!pText || !*pText)
    {
        return 0.0f;
    }
    const f32 ui = gViewCamera->mUiScale.ToFloat() * scale;
    DrawString(pText, Fix16(x), Fix16(y), static_cast<u16>(font), Fix16(ui), paletteType, palette, 0, 0);
    return static_cast<f32>(Frontend::GetMaxTextWidth(const_cast<wchar_t*>(pText), static_cast<u16>(font))) * ui;
}

f32 TextWidth(const wchar_t* pText, f32 scale, s16 font)
{
    return static_cast<f32>(Frontend::GetMaxTextWidth(const_cast<wchar_t*>(pText), static_cast<u16>(font))) *
           gViewCamera->mUiScale.ToFloat() * scale;
}

// The right stick points at a piece (piece 0 at the top, then clockwise).
void PointWithStick()
{
    f32 x = 0.0f, y = 0.0f;
    port_WheelStick(&x, &y);
    if (x * x + y * y > 0.45f * 0.45f && sNItem > 0)
    {
        f32 a = atan2f(x, y);
        if (a < 0.0f)
        {
            a += kTau;
        }
        sSel = static_cast<s32>(floorf(a / (kTau / static_cast<f32>(sNItem)) + 0.5f)) % sNItem;
    }
}
} // namespace

u32 InputWord(u32 inputs)
{
    if (PortSaves::Replaying() || !PortSettings::WeaponWheel())
    {
        if (sOpen || sSwitching)
        {
            Reset();
        }
        return inputs;
    }
    Player* p = Local();
    const u32 now = SDL_GetTicks();
    const bool pad = port_WheelHeld();
    const bool shared = port_WheelShared();
    if (pad && !sHeldWas)
    {
        sHeldSince = now;
    }
    if (!pad && sPadSharedDown && !sOpen && now - sHeldSince < kHoldMs && Usable(p))
    {
        sPrevTap = true; // the shared button's tap: one PREVIOUS WEAPON press
    }
    sHeldWas = pad;
    sPadSharedDown = pad && shared;
    const bool padHeld = pad && (!shared || sOpen || now - sHeldSince >= kHoldMs);
    // Not over the RADIO DIAL: both slow the game down and read the right stick.
    const bool held = padHeld && Usable(p) && (sOpen || !PortRadioDial::Open());
    if (held && !sOpen)
    {
        sOpen = true;
        sSwitching = false;
        sDriving = Driving(p);
        sViewFoot = sDriving && p->mCurrWeaponIdx < kFootEnd;
        sSel = -1;
        Collect(p);
        sSel = ItemOf(static_cast<s16>(PortVRPlay::Carried(p->mCurrWeaponIdx))); // reG2-3D (PLAN-VR): the holster's too
        sSelMs = now;
        sToggleArmed = true;
        if (sDbg)
        {
            fprintf(stderr, "[wheel] open: driving %d, foot set %d, %d pieces, sel %d\n", sDriving ? 1 : 0, sViewFoot ? 1 : 0,
                    sNItem, sSel);
            for (s32 i = 0; i < sNItem; i++)
            {
                int iw = 0, ih = 0;
                const s32 nat = sItem[i] >= 0 ? IconSize(85 + sItem[i], &iw, &ih) : (sItem[i] == kFists ? kFistW : 0);
                fprintf(stderr, "[wheel]   %d: weapon %d (%dx%d texels)\n", i, sItem[i], iw, ih);
                (void)nat;
            }
        }
        return inputs & ~(input_bit::PrevWeapon | input_bit::NextWeapon | input_bit::Attack);
    }
    if (!sOpen)
    {
        sHeldBack &= inputs;
        inputs &= ~sHeldBack;
        // The shared button's tap is decided here (a tap is PREVIOUS WEAPON, a hold the wheel).
        if (sPadSharedDown)
        {
            inputs &= ~input_bit::PrevWeapon;
        }
        if (sPrevTap)
        {
            inputs |= input_bit::PrevWeapon;
            sPrevTap = false;
        }
        if (sSwitching)
        {
            // A network game: the wanted weapon by the game's own NEXT / PREVIOUS presses, a press held a tick with
            // a tick free between two, so every player's netcode sees the same presses.
            inputs &= ~(input_bit::PrevWeapon | input_bit::NextWeapon);
            if (!p || !p->GetInUse() || sSteps > 0x1D || !HasWeapon(p, sTarget)) // a car's weapon goes with the car
            {
                sSwitching = false;
                return inputs;
            }
            if (p->mCurrWeaponIdx == sTarget)
            {
                sSwitching = false;
                return inputs;
            }
            sPhase = sPhase ? 0 : 1;
            if (sPhase)
            {
                sSteps++;
                inputs |= sDir > 0 ? input_bit::NextWeapon : input_bit::PrevWeapon;
            }
        }
        return inputs;
    }
    if (!held)
    {
        // Let go: the pointed piece is taken, also one the stick came to after the last step.
        PointWithStick();
        sOpen = false;
        sHeldBack = inputs & (input_bit::PrevWeapon | input_bit::NextWeapon);
        inputs &= ~sHeldBack;
        if (sDbg)
        {
            fprintf(stderr, "[wheel] close: sel %d (weapon %d), held %d, network %d\n", sSel, sSel >= 0 && sSel < sNItem ? sItem[sSel] : -99,
                    (int)p->mCurrWeaponIdx, IsNetworkGame() ? 1 : 0);
        }
        // Not when something else closed it: a kill frenzy's weapon must stay in his hands.
        if (Usable(p) && sSel >= 0 && sSel < sNItem && sItem[sSel] != kToggle && sItem[sSel] != p->mCurrWeaponIdx)
        {
            if (!IsNetworkGame())
            {
                // Single player: at once, as the game's own SetWeapon sets it (no weapons flicking by on the HUD).
                p->mCurrWeaponIdx = sItem[sSel];
                inputs &= ~(input_bit::PrevWeapon | input_bit::NextWeapon | input_bit::Attack);
            }
            else
            {
                StartSwitch(p, sItem[sSel]);
                inputs &= ~(input_bit::PrevWeapon | input_bit::NextWeapon | input_bit::Attack);
            }
        }
        return inputs;
    }
    // The wheel is up: the weapon and attack keys are the wheel's; the player may still move and turn.
    inputs &= ~(input_bit::PrevWeapon | input_bit::NextWeapon | input_bit::Attack);
    if (Driving(p) != sDriving)
    {
        sDriving = !sDriving;
        sViewFoot = false;
        sSel = -1;
        Collect(p);
        sSel = ItemOf(static_cast<s16>(PortVRPlay::Carried(p->mCurrWeaponIdx))); // reG2-3D (PLAN-VR): the holster's too
    }
    Collect(p);
    PointWithStick();
    if (sNItem > 0 && sSel < 0)
    {
        sSel = 0;
    }
    // The toggle: pointed for a moment, the other set of weapons; again only once the pointer has left it.
    static s32 sLastSel = -2;
    if (sSel != sLastSel)
    {
        if (sDbg && sSel >= 0 && sSel < sNItem)
        {
            fprintf(stderr, "[wheel] sel %d: weapon %d\n", sSel, sItem[sSel]);
        }
        sLastSel = sSel;
        sSelMs = now;
        if (sSel < 0 || sSel >= sNItem || sItem[sSel] != kToggle)
        {
            sToggleArmed = true;
        }
    }
    if (sToggleArmed && sSel >= 0 && sSel < sNItem && sItem[sSel] == kToggle && now - sSelMs >= kToggleMs)
    {
        sViewFoot = !sViewFoot;
        sToggleArmed = false;
        sSel = -1;
        Collect(p);
        sSel = 0; // still on the (new) toggle, which waits for the pointer to leave
        sLastSel = 0;
    }
    return inputs;
}

void Step(s32 pieces)
{
    if (sNItem > 0)
    {
        sSel = sSel < 0 ? 0 : ((sSel + pieces) % sNItem + sNItem) % sNItem;
    }
}

s32 StepUs(s32 stepUs)
{
    if (!sOpen || IsNetworkGame() || !PortSettings::WheelSlow())
    {
        return stepUs;
    }
    return stepUs * static_cast<s32>(kSlow);
}

bool Open()
{
    return sOpen;
}

bool Enabled()
{
    return PortSettings::WeaponWheel();
}

s16 HudWeapon(s16 current)
{
    return sSwitching && IsNetworkGame() && HasWeapon(Local(), sTarget) ? sTarget : current;
}

void Start()
{
    Reset();
}

void Reset()
{
    sOpen = false;
    sNItem = 0;
    sSel = -1;
    sSwitching = false;
    sHeldWas = false;
    sPrevTap = false;
    sPadSharedDown = false;
    sHeldBack = 0;
    sToggleArmed = false;
}

// The pie itself. `space`: on a panel of its own in the headset.
static void DrawPie(bool space)
{
    Player* p = Local();
    if (!sOpen || sNItem <= 0 || !gViewCamera || !p || PortPauseMenu::IsOpen())
    {
        return;
    }
    const f32 ui = gViewCamera->mUiScale.ToFloat();
    const f32 cx = UI_X(Fix16(320)).ToFloat();
    const f32 cy = UI_Y(Fix16(240)).ToFloat();
    const f32 w = static_cast<f32>(gViewCamera->mScreenPxWidth);
    const f32 h = static_cast<f32>(gViewCamera->mScreenPxHeight);
    const f32 R = kPieRadius * ui, hub = kHubRadius * ui;
    if (!(R > 16.0f) || w < 2.0f || h < 2.0f)
    {
        return;
    }
    // The picture dimmed; then a closed pie: a piece per weapon, the pointed one lighter and a little larger, with a
    // yellow edge; the pictures sized to fit their piece's width where they sit.
    // Not in the headset, where the picture is a sheet in the room and the dimmed part a dark rectangle on it.
    if (!PortVR::Running())
    {
        Quad(0.0f, 0.0f, w, h, 0x60000000u);
    }
    const f32 half = kTau / static_cast<f32>(sNItem) / 2.0f;
    const f32 rm = hub + (R - hub) * 0.52f;
    const f32 chord = sNItem > 1 ? 2.0f * rm * sinf(half) : 2.0f * R;
    // One factor for every picture, so the weapons keep their relative sizes (a pistol stays smaller than a
    // shotgun), the largest one 80 % of its piece's width: the rat port's g_port_quad_scale does the same.
    s32 widest = 1;
    for (s32 i = 0; i < sNItem; i++)
    {
        s32 iw = 0, ih = 0;
        const s32 nat = sItem[i] >= 0 ? IconSize(85 + sItem[i], &iw, &ih) : (sItem[i] == kFists ? kFistW : 0);
        widest = nat > widest ? nat : widest;
    }
    const f32 k = fminf(2.0f, chord * 0.8f / (static_cast<f32>(widest) * ui));
    for (s32 i = 0; i < sNItem; i++)
    {
        const f32 a = kTau * static_cast<f32>(i) / static_cast<f32>(sNItem);
        const bool on = i == sSel;
        const f32 r1 = on ? R + 6.0f * ui : R;
        Sector(cx, cy, 0.0f, r1, a - half, a + half, on ? 0xE8383838u : 0xD0141414u);
        if (on)
        {
            Sector(cx, cy, r1, r1 + 4.0f * ui, a - half, a + half, 0xF015CCFAu);
        }
    }
    const s16 font = gDebugFont;
    for (s32 i = 0; i < sNItem; i++)
    {
        const f32 a = kTau * static_cast<f32>(i) / static_cast<f32>(sNItem);
        const f32 x = cx + sinf(a) * rm, y = cy - cosf(a) * rm;
        const s16 weapon = sItem[i];
        if (weapon == kToggle)
        {
            // The way to the other weapons: its word in the piece.
            const wchar_t* pText = PortSettings::Translate(sViewFoot ? L"VEHICLE" : L"WEAPONS");
            Text(x - TextWidth(pText, 0.6f, font) * 0.5f, y - 8.0f * ui, pText, 0.6f, font, palette_types_enum::sprites_2, 0);
            continue;
        }
        s32 iw = 0, ih = 0;
        s32 natural = 0;
        if (weapon != kFists)
        {
            natural = IconSize(85 + weapon, &iw, &ih);
        }
        if (weapon == kFists)
        {
            natural = kFistW;
        }
        if (!natural)
        {
            continue;
        }
        const f32 yIcon = y - kIconLift * ui;
        if (weapon == kFists)
        {
            DrawFist(x, yIcon, k * ui * kFistBoost);
            continue;
        }
        const f32 half = static_cast<f32>(natural) * k * ui * 0.5f;
        PortMinimap::DrawHudSprite(sprite_types_enum::user_6, static_cast<s16>(85 + weapon), palette_types_enum::sprites_2, 0, x,
                                   yIcon, static_cast<f32>(natural) * k * ui, 1.0f);
        // The ammo as the HUD shows it (K.F. for infinite; the fire truck's two carry none).
        const Weapon* pw = p->mWeapons[weapon];
        if (pw && weapon != weapon_type::fire_truck_gun && weapon != weapon_type::fire_truck_flamethrower)
        {
            wchar_t text[16];
            const u8 clips = pw->get_ammo_clips();
            if (clips == 0xFF)
            {
                swprintf(text, L"K.F.");
            }
            else
            {
                swprintf(text, L"%d", static_cast<s32>(clips));
            }
            Text(x - TextWidth(text, 0.8f, font) * 0.5f, yIcon + half + 1.0f * ui, text, 0.8f, font,
                 palette_types_enum::sprites_2, 0);
        }
    }
    Disc(cx, cy, hub, 0xF0101010u); // the plate in the middle for the name
    if (sSel >= 0 && sSel < sNItem)
    {
        const wchar_t* pText = WeaponName(sItem[sSel]);
        f32 scale = 0.62f;
        const f32 widest = hub * 1.85f;
        f32 tw = TextWidth(pText, scale, font);
        if (tw > widest)
        {
            scale *= widest / tw;
            tw = TextWidth(pText, scale, font);
        }
        Text(cx - tw * 0.5f, cy - 10.0f * ui, pText, scale, font, palette_types_enum::sprites_2, 0);
    }
    if (space)
    {
        // Where the hand points, as it cannot be seen in it; then the pie comes off the HUD.
        f32 to[2];
        if (PortVRPlay::PiePointer(to))
        {
            Disc(cx + to[0] * R * 0.92f, cy + to[1] * R * 0.92f, 6.0f * ui, 0xF0101010u);
            Disc(cx + to[0] * R * 0.92f, cy + to[1] * R * 0.92f, 4.5f * ui, 0xFF15CCFAu);
        }
        const f32 half2 = fminf(R + 14.0f * ui, h * 0.5f);
        PortVR::TakePie(PortPass3D::Renderer(), cx - half2, cy - half2, half2 * 2.0f);
    }
}

static bool sInSpace; // this frame's pie is drawn already

void DrawInSpace()
{
    sInSpace = PortVR::PieShown();
    if (sInSpace)
    {
        DrawPie(true);
    }
}

void Draw()
{
    if (!sInSpace)
    {
        DrawPie(false);
    }
    sInSpace = false;
}
} // namespace PortWeaponWheel

// compat/src/pad.cpp: the right stick is the wheel's while it is up (port_TwinStickInput's aim goes still), NEXT and
// PREVIOUS WEAPON step round it, and the WEAPON WHEEL setting's switch decides whether a pad button shared with
// PREVIOUS WEAPON is the wheel's or the control's.
bool port_WeaponWheelOpen()
{
    return PortWeaponWheel::Open();
}

void port_WeaponWheelStep(int pieces)
{
    PortWeaponWheel::Step(pieces);
}

bool port_WeaponWheelOn()
{
    return PortWeaponWheel::Enabled();
}

#endif // GTA2_PORT
