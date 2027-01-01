#include "step_input.hpp"
#include "twin_stick.hpp"
#include "Camera.hpp"
#include "Car.hpp"
#include "Frontend.hpp"
#include "Game.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "gbh_graphics.hpp"
#include "gtx_0x106C.hpp"
#include "ObjectDefinitions.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "../vr/xr_session.hpp" // reG2-3D (PLAN-VR)
#include "sprite.hpp"
#include "TextureCache.hpp"
#include "Weapon.hpp"
#include "rng.hpp"
#include "view.hpp"
#include <math.h>
// reG2-3D: for REG2_3D_AIMDBG
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "winmain.hpp"
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
#include "../3D/frame3d.hpp"
#if defined(GTA2_TOUCH_CONTROLS)
#include "touch_controls.hpp"
#endif
// reG2-3D (turn 1013): the touch controls are on the screen (a build without them: never).
static bool TouchShown()
{
#if defined(GTA2_TOUCH_CONTROLS)
    return PortTouch::Shown();
#else
    return false;
#endif
}
bool port_InVehicle(); // reG2-3D (turn 1013)
#include "../3D/models3d_draw.hpp"

#if defined(GTA2_PORT_SDL)
#include <SDL3/SDL.h>
bool port_TwinStickInput(float* pMoveX, float* pMoveY, float* pAimX, float* pAimY);
void port_MousePos(float* pX, float* pY);
void port_DrawReticle(f32 x, f32 y, f32 size, f32 alpha);
// reG2-3D (turn 779): the GTA III-style crosshair, one of the RETICLE setting's two looks.
void port_DrawGta3Reticle(f32 x, f32 y, f32 size, f32 alpha);
bool port_LookFurther();
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
unsigned long long port_MouseMovedFrame();
unsigned long long port_FrameCount();
bool port_PadMode();
SDL_Gamepad* port_ActivePad();
#endif

namespace PortTwinStick
{
namespace
{
// The most the stick turns the ped per step, in Ang16 units (24 degrees); the mouse turns it at once.
const s32 kTurnStep = 96;
// In a jump, the original's turn keys turn the ped by this much more per step, up to the most
// (kJumpTurnAccel and kMaxJumpTurnSpeed in Player::DoPedControlInputs).
const s32 kJumpTurnAccel = 4;
const s32 kMaxJumpTurn = 24;
// A roof gun's turn per step, as SPECIAL with left or right (Car::HandleRoofTurretRotation).
const s32 kTurretStep = 0x14;
// A released stick's aim holds for these steps, as its reticle fades.
const s32 kAimSteps = 10;
// The pad's reticle: from this part of the half screen height away from the ped at the dead zone's edge, out to
// as far as the screen's centre is from its edge (the mouse's reach) with the stick pushed fully, by the deflection
// to the power 1.5; it follows the stick by this part per step. The camera's look-ahead never changes the reach.
const f32 kMinReach = 0.2f;
const f32 kPadFollow = 0.5f;
// AIM CAMERA leads this many half screen heights along the last aim, however far the aim is. While Shift, LT
// or R3 is held it looks this times the aim's offset on screen from the centre, at most this many half heights
// and with the player this many inside the screen's edges. It follows by this part per step.
const f32 kLead = 0.16f;
// reG2-3D (upstream issue #279): with the mouse the lead grows from nothing at the player to all of it at this many half
// heights from the screen's centre.
const f32 kLeadFrom = 0.5f;
const f32 kLookFurther = 2.5f;
const f32 kMaxLookFurther = 1.2f;
const f32 kLookEdge = 0.1f;
const f32 kLookFollow = 0.12f;
// A ped shooting at the player on foot leads him by this part of his move while the bullet flies, drawn between
// these anew every this many steps, and by this many blocks at most.
const f32 kMinLead = 0.4f;
const f32 kMaxLead = 0.9f;
const u32 kLeadSteps = 15;
const f32 kMaxLeadBlocks = 1.5f;
// reG2-3D (turn 775): how far the vertical aim assist reaches (cells): a shot at a locked body further off is left to
// fly on its own level.
const f32 kVerticalAssistRange = 16.0f;
// A move further than this in one step is a jump in place (a teleport), not a walk.
const f32 kMaxStepMove = 0.25f;
// A walking ped's sprite faces down, its trailing leg the rows above the torso no wider than this.
const s32 kLegWidth = 5;
// The hips: this part of the way down from the trailing leg to the frame's bottom.
const f32 kHips = 0.35f;
// Backpedalling, the stride kept (sin^2 of the angle off the back) by the leg ahead and the one behind, all of it up to
// kBackFull degrees off. A leg showing less than kMinShow texels is left out.
const f32 kLegLead = 0.5f;
const f32 kLegTrail = 0.1f;
const f32 kBackFull = 45.0f;
const f32 kMinShow = 0.5f;
// Toward the side, the body bobs kBob texels along the move twice a cycle and its rounded back leans kSway texels.
const f32 kBob = 1.0f;
const f32 kSway = 1.0f;
// The largest frame split, in texels, and the most frames kept split.
const s32 kMaxFrame = 64;
const s32 kMaxSplit = 48;

Char* spWalker; // the ped walking this step, along sMove
s32 sMove;
Char* spWalked; // the ped that walked along sMove this step
bool sMoving;
// reG2-3D (turn 1045): how far the move is pushed, 0..1: a stick part of its way, 1 with keys or buttons (MoveAmount)
f32 sMoveAmount = 1.0f;
s32 sJumpTurn;
bool sBackward;
bool sMouse;
s32 sAim;
s32 sAimSteps;
f32 sPadX; // the pad's reticle on screen from the ped, in pixels
f32 sPadY;
f32 sAimDirX; // the last aim's direction in the world, zero before any aim
f32 sAimDirY;
// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
bool sKeyAim; // the aim came from the movement keys, so the reticle marks where the player is walking
bool sAimHeld; // the attack key is down this step: the 3D view only turns the body towards the view while it is
f32 sLookX; // in blocks
f32 sLookY;
const Sprite* spTracked; // the player on foot at the last step, where he was and how far he went over it
Fix16 sTrackedX;
Fix16 sTrackedY;
s32 sTrackedCycle;
f32 sMovedX;
f32 sMovedY;

f32 ToF(Fix16 v)
{
    return v.mValue / 16384.0f;
}

// A world direction as an Ang16, as Fix16_Point::GetAngle_40ACD0.
s32 Angle(f32 x, f32 y)
{
    return Fix16::atan2_fixed(Fix16(y), Fix16(x)).rValue;
}

// From the screen's centre along (dx, dy) to its edge, less a margin.
f32 EdgeReach(f32 dx, f32 dy)
{
    const f32 x = static_cast<f32>(gViewCamera->mScreenPxCenterX);
    const f32 y = static_cast<f32>(gViewCamera->mScreenPxCenterY);
    const f32 margin = 0.05f * gViewCamera->mScreenPxHeight;
    const f32 w = static_cast<f32>(gViewCamera->mScreenPxWidth) - margin;
    const f32 h = static_cast<f32>(gViewCamera->mScreenPxHeight) - margin;
    const f32 tx = dx > 0 ? (w - x) / dx : (dx < 0 ? (margin - x) / dx : 1e9f);
    const f32 ty = dy > 0 ? (h - y) / dy : (dy < 0 ? (margin - y) / dy : 1e9f);
    return fmaxf(fminf(tx, ty), 0.0f);
}

#if defined(GTA2_PORT_SDL)
// The sticks and the movement keys, and the mouse: in a replay those of the step (step_input.hpp).
bool StickInput(f32* pMoveX, f32* pMoveY, f32* pAimX, f32* pAimY)
{
    if (const PortStepInput::Step* pStep = PortStepInput::Playing())
    {
        *pMoveX = pStep->mMove[0];
        *pMoveY = pStep->mMove[1];
        *pAimX = pStep->mAim[0];
        *pAimY = pStep->mAim[1];
        return (pStep->mFlags & PortStepInput::kMouse) != 0;
    }
    return port_TwinStickInput(pMoveX, pMoveY, pAimX, pAimY);
}

void MousePos(f32* pX, f32* pY)
{
    if (const PortStepInput::Step* pStep = PortStepInput::Playing())
    {
        *pX = pStep->mMouse[0];
        *pY = pStep->mMouse[1];
        return;
    }
    port_MousePos(pX, pY);
}
#endif

// From b to a, -720 to 719.
s32 Diff(s32 a, s32 b)
{
    return ((a - b) % 1440 + 2160) % 1440 - 720;
}

// The player the port's controls move. None while a recording plays (the attract demo): it was made with the original's.
Player* ControlledPlayer()
{
    // Single player only: a network game's server gets the input bits alone, so it would neither see nor predict these
    // controls (also with --players 1)
    Player* pPlayer = gGame_0x40 && !gFrontend && gGame_0x40->mNumPlayers == 1 && !bStartNetworkGame &&
            (!PortSaves::Replaying() || PortStepInput::Playing()) // reG2-3D: a replay that has the controls
        ? gGame_0x40->mLocalPlayer
        : NULL;
    return pPlayer && !pPlayer->mDisableAllControls ? pPlayer : NULL;
}

Ped* ControlledPed()
{
    Player* pPlayer = ControlledPlayer();
    return pPlayer && pPlayer->mCameraMode == 0 ? pPlayer->mPlayerPed : NULL;
}

// reG2-3D (turn 741): HYBRID switches by the device that gave the last input: the gamepad drives TWIN STICK, the
// keyboard and mouse use MOUSE AIM (the CLASSIC walk with the pointer's heading). Any other CONTROLS mode keeps its one
// behaviour.
bool TwinStickActive()
{
#if defined(GTA2_PORT_SDL)
    if (PortStepInput::Option(PortStepInput::kHybrid, PortSettings::Hybrid()))
    {
        return PortStepInput::Option(PortStepInput::kPadMode, port_PadMode());
    }
#endif
    return PortStepInput::Option(PortStepInput::kTwinStick, PortSettings::TwinStick());
}

Ped* PlayerPed()
{
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    // The 3D view aims and moves through this code whatever the controls setting is: its reticle is the middle of the
    // screen, and its keys are read in the camera's frame.
    return (TwinStickActive() || PortFrame3D::TppActive()) ? ControlledPed() : NULL;
}

Ped* OnFootPed()
{
    Ped* pPed = PlayerPed();
    return pPed && pPed->mGameObject && !pPed->get_car() ? pPed : NULL;
}

// reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM, the pointer's heading with CLASSIC controls (P1.1)
// The player on foot in the 2D view the mouse pointer turns. None in the 3D view (its aim is the camera's), with TWIN
// STICK (the mouse aims there already) or in a car (the original's driving and roof gun).
Ped* ClassicPed()
{
    if (!PortStepInput::Option(PortStepInput::kMouseAim, PortSettings::MouseAim()) || TwinStickActive() || PortFrame3D::TppActive())
    {
        return NULL;
    }
    Ped* pPed = ControlledPed();
    return pPed && pPed->mGameObject && !pPed->get_car() ? pPed : NULL;
}

// Walking to a car to get in. The objective's status must be checked too: a script that moves the player out of a
// car (WARP_CHAR) leaves him the finished "enter car" objective, for the rest of the job (PENAL TIES!).
bool GoingToEnterCar(const Ped* pPed)
{
    return !pPed->get_car() && pPed->IsPedGoingToEnterCar() &&
        pPed->GetObjectiveStatus() == objective_status::not_finished_0;
}

void SetAim(const Sprite* pSprite, f32 x, f32 y)
{
    const f32 dx = x - ToF(pSprite->mXy.x);
    const f32 dy = y - ToF(pSprite->mXy.y);
    sAim = Angle(dx, dy);
    sAimSteps = kAimSteps;
    const f32 m = sqrtf(dx * dx + dy * dy);
    if (m > 1e-3f)
    {
        sAimDirX = dx / m;
        sAimDirY = dy / m;
    }
}

// The aim from pSprite this step, into sAim and sAimSteps: the mouse, the right stick, or the stick's last aim.
void Aim(const Sprite* pSprite, f32 ax, f32 ay)
{
#if defined(GTA2_PORT_SDL)
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    if (PortFrame3D::TppActive())
    {
        // The reticle sits in the middle of the screen, so while he is attacking the aim is the camera's own
        // direction: the character turns towards where the view looks, and the shots follow the crosshair. Only
        // while he is attacking, though. With the body following the view every frame the mouse could never look
        // at the character from the front — turning the camera turned him with it, because the aim is what turns
        // him. Standing still he keeps the facing he has and the view orbits right round him; walking, the movement
        // keys already turn him, so the camera ends up behind his shoulders again (see the follow in frame3d.cpp).
        // reG2-3D (turn 782): the right stick looks around the character in the 3D view as the mouse does (PollMouse
        // turns the view), so it no longer drags the body round with it: the body turns to the aim only while he
        // attacks or holds the aiming mode (turn 779), and to his walk while moving (PedControls below).
        if (!sAimHeld && !PortFrame3D::TppAiming())
        {
            // Not attacking: he keeps his facing and walks where the keys point him. The aim counter has to be
            // cleared with it: it is decremented only in the top-down branch below, so a single shot left it above
            // zero for good and the game then turned him towards that old aim instead of his walk direction — the
            // view followed a body that was no longer heading where it walked.
            sAimSteps = 0;
            return;
        }
        static const f32 kReach = 4.0f;
        // reG2-3D (turn 775): the aim assist's heading — the body the crosshair's ray has locked (an aggressor, then an
        // armed ped, then the rest), else the camera's own direction.
        const f32 yaw = PortFrame3D::TppAimYaw();
        SetAim(pSprite, ToF(pSprite->mXy.x) + sinf(yaw) * kReach, ToF(pSprite->mXy.y) + cosf(yaw) * kReach);
        return;
    }
    if (sMouse)
    {
        f32 x, y;
        MousePos(&x, &y);
        PortView::ScreenToGround(x, y, ToF(pSprite->mZpos), &x, &y);
        SetAim(pSprite, x, y);
    }
    else if ((ax || ay) && gViewCamera)
    {
        f32 x, y;
        PortView::GroundToScreen(ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), ToF(pSprite->mZpos), &x, &y);
        const f32 m = sqrtf(ax * ax + ay * ay);
        const f32 t = fminf((m - 0.25f) / 0.75f, 1.0f);
        const f32 min = kMinReach * gViewCamera->mScreenPxCenterY;
        const f32 reach = fmaxf(EdgeReach(ax / m, ay / m), min);
        const f32 r = min + (reach - min) * t * sqrtf(t);
        sPadX += (ax / m * r - sPadX) * kPadFollow;
        sPadY += (ay / m * r - sPadY) * kPadFollow;
        PortView::ScreenToGround(x + sPadX, y + sPadY, ToF(pSprite->mZpos), &x, &y);
        SetAim(pSprite, x, y);
    }
    else if (sAimSteps > 0)
    {
        sAimSteps--;
    }
#endif
}

// The roof gun of the player's fire truck, tank or gun jeep.
AttachedSprite* Turret(Car* pCar)
{
    const s32 model = pCar->IsFireTruck() ? objects::water_cannon_114
        : (pCar->IsTank() ? objects::tank_cannon_148 : (pCar->IsGunJeep() ? 248 : 0));
    return model ? pCar->mAttachments.GetSpriteForModel(model) : NULL;
}

// The sprite the aim starts from: the player on foot, or his vehicle with a roof gun.
const Sprite* AimFrom()
{
    Ped* pPed = PlayerPed();
    if (!pPed)
    {
        // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM with CLASSIC controls: the pointer is the reticle
        pPed = ClassicPed();
    }
    Car* pCar = pPed ? pPed->get_car() : NULL;
    return pCar ? (Turret(pCar) ? pCar->mCarSprite : NULL) : (pPed && pPed->mGameObject ? pPed->GetSprite() : NULL);
}

// A frame's rows: the trailing leg from mTop to above mSplit, the first row wider than a leg; mLeft to mRight its
// columns. The front leg uses the same fields for its rows (mTop to mSplit) and columns.
struct Leg
{
    s32 mTop;
    s32 mSplit;
    s32 mLeft;
    s32 mRight;
};

// A run or walk frame split in two textures: the legs (behind and the front foot) and the rest, the torso.
struct Split
{
    s32 mSprite; // the true sprite index, -1 while unused
    u16 mPal;
    s32 mWidth;
    s32 mHeight;
    s32 mLast; // the last drawn row
    s32 mBack; // the first row from mLeg.mSplit in one piece: the rows above it hold both feet side by side
    bool mHasLeg;
    bool mHasFront;
    Leg mLeg;
    Leg mFront;
    STexture* mpTorso;
    STexture* mpLegs;
    u8 mTorso[kMaxFrame * 256]; // sprite pages are 256 texels wide, as the textures read them
    u8 mLegs[kMaxFrame * 256];
};

struct Box
{
    f32 u0;
    f32 v0;
    f32 u1;
    f32 v1;
};

void SplitFrame(Split* pS, const u8* pData)
{
    const s32 w = pS->mWidth;
    const s32 h = pS->mHeight;
    memset(pS->mLegs, 0, sizeof(pS->mLegs));
    memset(pS->mTorso, 0, sizeof(pS->mTorso));
    for (s32 y = 0; y < h; y++)
    {
        memcpy(pS->mTorso + y * 256, pData + y * 256, w);
    }
    pS->mLast = 0;
    s32 top = -1;
    s32 split = h;
    for (s32 y = 0; y < h; y++)
    {
        s32 n = 0;
        for (s32 x = 0; x < w; x++)
        {
            n += pData[y * 256 + x] != 0;
        }
        pS->mLast = n ? y : pS->mLast;
        top = top < 0 && n ? y : top;
        split = split == h && n > kLegWidth ? y : split;
    }
    Leg& leg = pS->mLeg;
    leg.mTop = top;
    leg.mSplit = split;
    pS->mBack = split;
    pS->mHasLeg = top >= 0 && split - top >= 2 && split < h;
    pS->mHasFront = false;
    if (!pS->mHasLeg)
    {
        return;
    }
    // The legs behind: every pixel above the split, its top row the shoe; their last row carries on to the hips.
    bool shoe[256] = {};
    bool legColour[256] = {};
    leg.mLeft = w;
    leg.mRight = -1;
    for (s32 y = top; y < split; y++)
    {
        for (s32 x = 0; x < w; x++)
        {
            const u8 c = pData[y * 256 + x];
            if (c)
            {
                shoe[c] = shoe[c] || y == top;
                legColour[c] = true;
                pS->mLegs[y * 256 + x] = c;
                pS->mTorso[y * 256 + x] = 0;
                leg.mLeft = x < leg.mLeft ? x : leg.mLeft;
                leg.mRight = x > leg.mRight ? x : leg.mRight;
            }
        }
    }
    memcpy(pS->mLegs + split * 256 + leg.mLeft, pS->mLegs + (split - 1) * 256 + leg.mLeft, leg.mRight + 1 - leg.mLeft);
    for (s32 y = split; y < split + 3 && y < h; y++)
    {
        s32 runs = 0;
        for (s32 x = 0; x < w; x++)
        {
            runs += pData[y * 256 + x] && (x == 0 || !pData[y * 256 + x - 1]);
        }
        if (runs <= 1)
        {
            break;
        }
        pS->mBack = y + 1;
    }
    // The front leg, by the head: a shoe in the front half and the dark trouser pixels joined to it (the leg's colours
    // under 130, or within 3 of them), not the shirt's lighter ones.
    bool trousers[256] = {};
    for (s32 c = 0; c < 130; c++)
    {
        for (s32 d = -3; d <= 3; d++)
        {
            trousers[c] = trousers[c] || (c + d >= 1 && c + d < 130 && legColour[c + d] && !shoe[c + d]);
        }
    }
    static bool sIn[kMaxFrame * kMaxFrame];
    memset(sIn, 0, sizeof(sIn));
    const s32 from = (split + h) / 2;
    bool anyShoe = false;
    for (s32 y = from; y < h; y++)
    {
        for (s32 x = 0; x < w; x++)
        {
            sIn[y * kMaxFrame + x] = shoe[pData[y * 256 + x]];
            anyShoe = anyShoe || sIn[y * kMaxFrame + x];
        }
    }
    for (s32 i = 0; i < 8 && anyShoe; i++)
    {
        for (s32 y = h - 1; y >= from; y--)
        {
            for (s32 x = 0; x < w; x++)
            {
                bool next = false;
                for (s32 n = 0; n < 9; n++)
                {
                    const s32 yy = y + n / 3 - 1;
                    const s32 xx = x + n % 3 - 1;
                    next = next || (yy >= from && yy < h && xx >= 0 && xx < w && sIn[yy * kMaxFrame + xx]);
                }
                sIn[y * kMaxFrame + x] = sIn[y * kMaxFrame + x] || (next && trousers[pData[y * 256 + x]]);
            }
        }
    }
    Leg& front = pS->mFront;
    front.mTop = h;
    front.mSplit = -1;
    front.mLeft = w;
    front.mRight = -1;
    for (s32 y = from; y < h; y++)
    {
        for (s32 x = 0; x < w; x++)
        {
            if (sIn[y * kMaxFrame + x])
            {
                pS->mLegs[y * 256 + x] = pData[y * 256 + x];
                pS->mTorso[y * 256 + x] = 0;
                front.mTop = y < front.mTop ? y : front.mTop;
                front.mSplit = y;
                front.mLeft = x < front.mLeft ? x : front.mLeft;
                front.mRight = x > front.mRight ? x : front.mRight;
            }
        }
    }
    pS->mHasFront = front.mSplit >= 0;
}

// The sprite's frame idx split, made once per frame and kept; NULL if it cannot be.
Split sSplits[kMaxSplit];
bool sSplitsInit = false;

const Split* GetSplit(const Sprite* pSprite, s32 idx)
{
    for (s32 i = 0; i < kMaxSplit && !sSplitsInit; i++)
    {
        sSplits[i].mSprite = -1;
    }
    sSplitsInit = true;
    const s32 sprite = gGtx_0x106C->GetSpriteTrueIndex(pSprite->mSpriteTypeEnum, idx);
    const u16 pal = gGtx_0x106C->get_phys_pal(pSprite->GetTruePalette());
    Split* pS = NULL;
    for (s32 i = 0; i < kMaxSplit && !pS; i++)
    {
        pS = sSplits[i].mSprite == sprite || sSplits[i].mSprite < 0 ? &sSplits[i] : NULL;
    }
    const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(sprite);
    if (!pS || pIndex->mWidth > kMaxFrame || pIndex->mHeight > kMaxFrame)
    {
        return NULL;
    }
    if (pS->mSprite != sprite)
    {
        pS->mSprite = sprite;
        pS->mPal = pal;
        pS->mWidth = pIndex->mWidth;
        pS->mHeight = pIndex->mHeight;
        SplitFrame(pS, pIndex->mpData);
        pS->mpTorso = pgbh_RegisterTexture(pS->mWidth, pS->mHeight, pS->mTorso, pal, 0);
        pS->mpLegs = pgbh_RegisterTexture(pS->mWidth, pS->mHeight, pS->mLegs, pal, 0);
    }
    else if (pS->mPal != pal)
    {
        pS->mPal = pal;
        pgbh_AssignPalette(pS->mpTorso, pal);
        pgbh_AssignPalette(pS->mpLegs, pal);
        // reG2-3D: the top-down view's 3D picture keeps textures of its own.
        PortModels3DDraw::RefreshSprite(pS->mpTorso);
        PortModels3DDraw::RefreshSprite(pS->mpLegs);
    }
    return pS;
}

// The texels tex of pTexture drawn on the frame's texels at, turned by turn about (px, py) in the frame, that point put
// at (dx, dy) texels from the centre of the sprite's quad pV (its world corners after it if count is 8).
void DrawTurned(STexture* pTexture, u32 flags, const Vert* pV, s32 count, const Box& at, const Box& tex, s32 turn,
                f32 px, f32 py, f32 dx, f32 dy)
{
    const f32 du = 1.0f / (pV[1].u - pV[0].u);
    const f32 dv = 1.0f / (pV[3].v - pV[0].v);
    const f32 pu = (pV[0].u + pV[1].u) * 0.5f + dx;
    const f32 pv = (pV[0].v + pV[3].v) * 0.5f + dy;
    const f32 c = cosf(turn * (3.14159265f / 720.0f));
    const f32 s = -sinf(turn * (3.14159265f / 720.0f));
    Vert verts[8];
    for (s32 i = 0; i < 4; i++)
    {
        const bool right = i == 1 || i == 2;
        const f32 u = (right ? at.u1 : at.u0) - px;
        const f32 v = (i < 2 ? at.v0 : at.v1) - py;
        // The quad is flat: a texel's place on screen and in the world is linear in (u, v).
        const f32 tu = (pu + u * c - v * s - pV[0].u) * du;
        const f32 tv = (pv + u * s + v * c - pV[0].v) * dv;
        for (s32 k = 0; k < count; k += 4)
        {
            Vert& out = verts[k + i];
            out = pV[k + i];
            out.x = pV[k].x + tu * (pV[k + 1].x - pV[k].x) + tv * (pV[k + 3].x - pV[k].x);
            out.y = pV[k].y + tu * (pV[k + 1].y - pV[k].y) + tv * (pV[k + 3].y - pV[k].y);
            out.z = pV[k].z + tu * (pV[k + 1].z - pV[k].z) + tv * (pV[k + 3].z - pV[k].z);
        }
        verts[i].u = right ? tex.u1 : tex.u0;
        verts[i].v = i < 2 ? tex.v0 : tex.v1;
    }
    pgbh_DrawQuad(flags, pTexture, verts, 255);
    // reG2-3D: the body, not its shadow, goes onto the top-down view's 3D picture too, which covers this one.
    if (pV == gSpriteVerts)
    {
        PortFrame3D::AddTopDownQuad(pTexture, verts, -1);
    }
}

// Backpedalling, from the last drawn row: tall frames have empty rows below the head.
f32 Hips(const Split* pS)
{
    const s32 bottom = sBackward ? pS->mLast + 1 : pS->mHeight;
    return pS->mLeg.mSplit + (bottom - pS->mLeg.mSplit) * kHips;
}

f32 HalfWidth(const Split* pS)
{
    return (pS->mWidth - 0.3f) * 0.5f;
}

// The middle of leg, in texels from the frame's middle column.
f32 LegU(const Split* pS, const Leg& leg)
{
    return (leg.mLeft + leg.mRight + 1) * 0.5f - HalfWidth(pS);
}

// How far from the hips the torso of pT covers a leg at u texels across, behind (dir -1) or ahead (dir 1), turned by
// turn; backpedalling, over the leg's three columns.
f32 TorsoCover(const Split* pT, f32 u, s32 turn, f32 dir)
{
    const f32 c = cosf(turn * (3.14159265f / 720.0f));
    const f32 s = -sinf(turn * (3.14159265f / 720.0f));
    const f32 hips = Hips(pT);
    const s32 wide = sBackward ? 1 : 0;
    f32 cover = 0.0f;
    for (s32 o = -wide; o <= wide; o++)
    {
        const f32 uo = u + o;
        for (f32 d = 0.0f; d < 32.0f; d += 0.5f)
        {
            const f32 v = d * dir;
            const s32 x = static_cast<s32>(floorf(HalfWidth(pT) + uo - v * s));
            const s32 y = static_cast<s32>(floorf(hips + v * c));
            const bool in = x >= 0 && y >= 0 && x < pT->mWidth && y < pT->mHeight && pT->mTorso[y * 256 + x];
            cover = in ? fmaxf(cover, d) : cover;
        }
    }
    return cover;
}

// The legs behind of pL, or its front leg, turned by turn about its middle at the hips of pT, pulled in toward them
// by slide texels and cut there, the body moved by (bx, by).
void DrawLeg(const Split* pT, const Split* pL, bool front, u32 flags, const Vert* pV, s32 count, s32 turn, f32 slide,
             f32 bx, f32 by)
{
    const Leg& leg = front ? pL->mFront : pL->mLeg;
    const f32 hips = Hips(pL);
    const f32 l = static_cast<f32>(leg.mLeft);
    const f32 r = leg.mRight + 1.0f;
    const f32 px = sBackward ? (l + r) * 0.5f : HalfWidth(pL);
    const f32 dx = px - HalfWidth(pL) + bx;
    const f32 dy = Hips(pT) - (pT->mHeight - 0.3f) * 0.5f + by;
    if (front)
    {
        const f32 top = fmaxf(leg.mTop - slide, hips);
        const Box strip = {l, top, r, leg.mSplit + 1.0f - slide};
        const Box tex = {l, top + slide, r, strip.v1 + slide};
        if (strip.v0 < strip.v1)
        {
            DrawTurned(pL->mpLegs, flags, pV, count, strip, tex, turn, px, hips, dx, dy);
        }
        return;
    }
    const f32 end = fminf(leg.mSplit + 1.0f + slide, hips);
    const Box strip = {l, leg.mTop + slide, r, end};
    const Box tex = {l, strip.v0 - slide, r, end - slide};
    if (strip.v0 < strip.v1)
    {
        DrawTurned(pL->mpLegs, flags, pV, count, strip, tex, turn, px, hips, dx, dy);
        const Box join = {l, end, r, hips};
        const Box joinTex = {l, leg.mSplit + 0.5f, r, leg.mSplit + 0.5f};
        if (end < hips)
        {
            DrawTurned(pL->mpLegs, flags, pV, count, join, joinTex, turn, px, hips, dx, dy);
        }
    }
}

// The torso of pS from row top, the ends of its first two rows taken in by 2 and 1 texels times round (a rounded back
// where the legs went), round + sway on the left and round - sway on the right.
void DrawTorso(const Split* pS, u32 flags, const Vert* pV, s32 count, f32 top, f32 round, f32 sway, f32 bx, f32 by)
{
    const f32 fu = HalfWidth(pS);
    const f32 fv = (pS->mHeight - 0.3f) * 0.5f;
    s32 row = static_cast<s32>(top);
    bool found = false;
    for (; round > 0.0f && row < pS->mHeight && !found; row++)
    {
        for (s32 x = 0; x < pS->mWidth; x++)
        {
            found = found || pS->mTorso[row * 256 + x];
        }
    }
    for (s32 i = 0; i < 2 && found && row - 1 + i < pS->mHeight; i++)
    {
        const s32 r = row - 1 + i;
        s32 l = pS->mWidth;
        s32 rr = -1;
        for (s32 x = 0; x < pS->mWidth; x++)
        {
            l = pS->mTorso[r * 256 + x] && x < l ? x : l;
            rr = pS->mTorso[r * 256 + x] ? x : rr;
        }
        const f32 inL = fmaxf(round * (2 - i) + sway, 0.0f);
        const f32 inR = fmaxf(round * (2 - i) - sway, 0.0f);
        const Box part = {l + inL, fmaxf(top, static_cast<f32>(r)), rr + 1 - inR, r + 1.0f};
        if (rr >= l && part.u0 < part.u1)
        {
            DrawTurned(pS->mpTorso, flags, pV, count, part, part, 0, fu, fv, bx, by);
        }
        top = r + 1.0f;
    }
    const Box all = {0.0f, top, pS->mWidth - 0.3f, pS->mHeight - 0.3f};
    DrawTurned(pS->mpTorso, flags, pV, count, all, all, 0, fu, fv, bx, by);
}

// How far to pull in a leg that shows shown texels past the torso, shown0 unturned, to keep keep of it.
f32 Slide(f32 shown, f32 shown0, f32 keep)
{
    return fmaxf(sBackward ? shown - shown0 * keep : shown0 * (1.0f - keep), 0.0f);
}

// The player's move over the last step, as walls stop or turn him whatever his velocity.
void TrackMove(const Ped* pPed)
{
    const Sprite* pSprite = pPed && pPed == OnFootPed() ? pPed->GetSprite() : NULL;
    const s32 cycle = gpRng->get_cur_rng();
    sMovedX = sMovedY = 0.0f;
    if (pSprite && pSprite == spTracked && cycle == sTrackedCycle + 1)
    {
        sMovedX = ToF(pSprite->mXy.x - sTrackedX);
        sMovedY = ToF(pSprite->mXy.y - sTrackedY);
        if (sMovedX * sMovedX + sMovedY * sMovedY > kMaxStepMove * kMaxStepMove)
        {
            sMovedX = sMovedY = 0.0f;
        }
    }
    spTracked = pSprite;
    if (pSprite)
    {
        sTrackedX = pSprite->mXy.x;
        sTrackedY = pSprite->mXy.y;
    }
    sTrackedCycle = cycle;
}

// reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM with CLASSIC controls (P1.1)
// The mouse pointer turns the player on foot as TWIN STICK's aim turns him, while his walk stays the original's:
// forward and backward along his facing, the turn keys still turning him. The rotation is written here rather than
// through mTurnSpeed, which the original's turn keys build their ramp in (they start at nothing while the pointer holds
// the facing).
void ClassicMouseAim(Player* pPlayer, Ped* pPed)
{
#if defined(GTA2_PORT_SDL)
    sKeyAim = false;
    if (!pPed || pPed != ClassicPed())
    {
        return;
    }
    f32 mx, my, ax, ay;
    sMouse = StickInput(&mx, &my, &ax, &ay);
    // A gamepad's input turns him instead, as when TWIN STICK is on; the last aim fades with its reticle.
    if (!sMouse)
    {
        sAimSteps = sAimSteps > 0 ? sAimSteps - 1 : 0;
        return;
    }
    Char* pChar = pPed->mGameObject;
    Aim(pPed->GetSprite(), 0.0f, 0.0f);
    // The turn keys as the original's: held, they turn him, and the pointer keeps its heading for their release.
    if (pPlayer->mNowLeftPressed || pPlayer->mNowRightPressed)
    {
        sJumpTurn = 0;
        return;
    }
    // Standing at a car to get in, no turn that calls it off (as the twin stick's own walk).
    if (!pPlayer->mNowForwardPressed && !pPlayer->mNowDownPressed && GoingToEnterCar(pPed))
    {
        return;
    }
    const s32 diff = Diff(sAim, pChar->mRotation.rValue);
    if (pChar->GetCharState() == Char_B4_state::Jumping_15)
    {
        // A jump turns as the original's jump turn keys do there, without turning past the pointer.
        s32 jumpTurn = sJumpTurn + (diff > 0 ? kJumpTurnAccel : -kJumpTurnAccel);
        jumpTurn = jumpTurn > kMaxJumpTurn ? kMaxJumpTurn : (jumpTurn < -kMaxJumpTurn ? -kMaxJumpTurn : jumpTurn);
        jumpTurn = (diff >= 0 && jumpTurn > diff) || (diff <= 0 && jumpTurn < diff) ? diff : jumpTurn;
        sJumpTurn = jumpTurn;
        pChar->mRotation = Ang16(static_cast<s16>(pChar->mRotation.rValue + jumpTurn), 0);
    }
    else
    {
        sJumpTurn = 0;
        pChar->mRotation = Ang16(static_cast<s16>(sAim), 0);
    }
    pPlayer->mTurnSpeed = Ang16(0);
#endif
}
} // namespace

void PedControls(Player* pPlayer, Ped* pPed)
{
    spWalker = NULL;
    sMoving = false;
    // reG2-3D: ANALOGUE WALK: how far the stick is pushed, all the way until one says otherwise
    sMoveAmount = 1.0f;
    TrackMove(pPed);
#if defined(GTA2_PORT_SDL)
    if (!pPed || pPed != OnFootPed())
    {
        // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM with CLASSIC controls (P1.1)
        ClassicMouseAim(pPlayer, pPed);
        return;
    }
    Char* pChar = pPed->mGameObject;
    f32 mx, my, ax, ay;
    sMouse = StickInput(&mx, &my, &ax, &ay);
    // The movement keys too: forward is up the screen.
    mx += pPlayer->mNowRightPressed - pPlayer->mNowLeftPressed;
    my += pPlayer->mNowDownPressed - pPlayer->mNowForwardPressed;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    const bool tpp = PortFrame3D::TppActive();
    s32 tppFacing = 0;
    if (tpp)
    {
        // Forward is wherever the camera looks, not up the screen: the keys are turned into the view's own frame, and
        // the body keeps facing the camera so A and D strafe and S backpedals instead of turning the character (and
        // with him the camera). Everything below (the walk direction, the game's own movement code) stays the game's.
        // The view's right is worldUp x forward — (-fy, fx) — not (fy, -fx): the map's +y runs southwards, so the
        // usual cross product puts right and left the wrong way round (the same handedness the camera basis in
        // BuildCamera has, and the reason A used to walk the character to the right).
        const f32 yaw = PortFrame3D::CameraYaw();
        const f32 fx = sinf(yaw);
        const f32 fy = cosf(yaw);
        const f32 wx = -mx * fy - my * fx;
        const f32 wy = mx * fx - my * fy;
        mx = wx;
        my = wy;
        // reG2-3D (turn 775): the body faces the aim assist's target while attacking, else the camera's direction
        const f32 aimYaw = PortFrame3D::TppAimYaw();
        tppFacing = Angle(sinf(aimYaw), cosf(aimYaw));
    }
    const bool moving = mx * mx + my * my > 0.01f;
    const s32 move = moving ? Angle(mx, my) : 0;
    // reG2-3D (turn 1045): the stick's own travel (the view's turn above keeps its length); a key adds a whole 1
    sMoveAmount = moving ? fminf(1.0f, sqrtf(mx * mx + my * my)) : 1.0f;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    sAimHeld = pPlayer->mNowAttackPressed;
    Aim(pPed->GetSprite(), ax, ay);
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    // Walking with the keys while the mouse is still: the aim is the walk's own direction, so W points the character
    // (and shows a marker on screen) where he is heading. The frame of the last real mouse motion decides, not the
    // cursor position: a position the game quantises or pins would read as "still" and freeze the reticle.
    const bool mouseStill = PortStepInput::Option(PortStepInput::kMouseStill, MouseStill());
    // reG2-3D: not while he attacks, nor before the stick's last aim faded: those keep the aim the crosshair shows.
    sKeyAim = moving && !sAimHeld && !ax && !ay && mouseStill && !tpp && (sMouse || !sAimSteps);
    if (sKeyAim)
    {
        // reG2-3D: sAimSteps is left alone, it counts the stick's own aim: the pad's reticle fades while he walks.
        const f32 len = sqrtf(mx * mx + my * my);
        sAim = move;
        sAimDirX = mx / len;
        sAimDirY = my / len;
    }
    const bool aiming = sAimSteps > 0;
    const s32 rotation = pChar->mRotation.rValue;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): in the 3D view the keys are read in the camera's own frame (W walks where the
    // camera looks, A and D to either side), and the body turns to face where he is walking — so dragging the mouse
    // while he walks swings the camera round him instead of spinning the both of them together. Standing still with
    // nothing pressed he keeps the facing he has, so the mouse orbits the camera right round him; an attack (aiming
    // or charging a throw) turns him to the crosshair (the camera's own direction) also while he moves, so the gun
    // and every shot stay on the crosshair; the legs still follow the move (sMove / DrawLegs), a strafe.
    const s32 facing = tpp ? (aiming ? tppFacing : (moving ? move : rotation)) : (aiming ? sAim : move);
    s32 turn = aiming || moving || tpp ? Diff(facing, rotation) : 0;
    turn = sMouse || tpp ? turn : (turn > kTurnStep ? kTurnStep : (turn < -kTurnStep ? -kTurnStep : turn));
    const bool jumping = pChar->GetCharState() == Char_B4_state::Jumping_15;
    if (jumping && moving && pPlayer->mNowHandBrakeOrJumpPressed && pPlayer->mHandBrakeOrJumpChanged)
    {
        pChar->mRotation = Ang16(static_cast<s16>(facing), 0); // reG2-3D: face the camera, not the move
    }
    // In a jump the move steers as the original's turn keys do there, without turning past it.
    s32 jumpTurn = 0;
    if (jumping && moving)
    {
        const s32 diff = Diff(facing, pChar->mRotation.rValue); // reG2-3D: camera facing in a jump
        jumpTurn = sJumpTurn + (diff > 0 ? kJumpTurnAccel : -kJumpTurnAccel);
        jumpTurn = jumpTurn > kMaxJumpTurn ? kMaxJumpTurn : (jumpTurn < -kMaxJumpTurn ? -kMaxJumpTurn : jumpTurn);
        jumpTurn = (diff >= 0 && jumpTurn > diff) || (diff <= 0 && jumpTurn < diff) ? diff : jumpTurn;
    }
    sJumpTurn = jumpTurn;
    // Standing, no turn that calls off getting in a car.
    pPlayer->mTurnSpeed = Ang16(jumping ? jumpTurn : (!moving && GoingToEnterCar(pPed) ? 0 : turn));
    pPlayer->mMoveDirection = Fix16(moving ? 1 : 0);
    if (moving)
    {
        pPed->CancelEnterCarObjective();
        spWalker = pChar;
        sMove = move;
        sMoving = !jumping;
    }
#endif
}

// reG2-3D: ANALOGUE WALK reads it (playextras.cpp)
f32 MoveAmount()
{
    return sMoveAmount;
}

bool MouseStill()
{
#if defined(GTA2_PORT_SDL)
    const unsigned long long nowFrame = port_FrameCount();
    const unsigned long long movedFrame = port_MouseMovedFrame();
    return movedFrame == 0 || nowFrame > movedFrame + 30;
#else
    return true;
#endif
}

void Start()
{
    spWalker = spWalked = NULL;
    spTracked = NULL;
    sMoving = sBackward = sMouse = sKeyAim = sAimHeld = false;
    sMoveAmount = 1.0f;
    sMove = sJumpTurn = sAim = sAimSteps = sTrackedCycle = 0;
    sPadX = sPadY = sAimDirX = sAimDirY = sLookX = sLookY = sMovedX = sMovedY = 0.0f;
}

bool ClassicWalk() // reG2-3D
{
    const Ped* pPed = ControlledPed();
    return pPed && pPed->mGameObject && !pPed->get_car() && pPed != OnFootPed();
}

bool Walk(Char* pChar, Ang16* pFacing)
{
    if (pChar != spWalker || pChar->mpPed != OnFootPed() || pChar->GetCharState() == Char_B4_state::Jumping_15)
    {
        return false;
    }
    spWalker = NULL;
    spWalked = pChar;
    // The walk adds the turn to mRotation: it goes along sMove, and turns back to the facing at the end.
    const s32 turn = pChar->mpPed->GetTurnSpeed().rValue;
    *pFacing = Ang16(static_cast<s16>(pChar->mRotation.rValue + turn), 0);
    pChar->mRotation = Ang16(static_cast<s16>(sMove - turn), 0);
    return true;
}

void WalkVelocity(Char* pChar)
{
    if (pChar == spWalked)
    {
        spWalked = NULL;
        Ang16 move(static_cast<s16>(sMove), 0);
        pChar->mVelocityVector.SetFromPolar(pChar->mVelocity, move);
    }
}

Fix16_Point ShotLead(const Char* pChar)
{
    Fix16_Point lead(pChar->mVelocityVector.x, pChar->mVelocityVector.y);
    if (pChar->mpPed && pChar->mpPed == OnFootPed())
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the lead is measured along the shot (the crosshair in the 3D view)
        const Ang16 aim = ShotAngle(pChar->mpPed, pChar->mSpritePtr->mRotation);
        const Fix16 sin = Ang16::sine(aim);
        const Fix16 cos = Ang16::cosine(aim);
        Fix16 along = lead.x * sin + lead.y * cos;
        along = along.mValue > 0 ? along : Fix16(0);
        lead.SetXY(along * sin, along * cos);
    }
    return lead;
}

bool AimedShots(const Ped* pPed)
{
    return pPed && PortStepInput::Option(PortStepInput::kAimedShots, PortSettings::AimedShots()) && (pPed == OnFootPed() || pPed == ClassicPed());
}

Fix16_Point ShotSpeed(const Ped* pPed, const Fix16_Point& speed, Ang16 angle)
{
    Fix16_Point along(speed.x, speed.y);
    if (AimedShots(pPed))
    {
        const Fix16 sin = Ang16::sine(angle);
        const Fix16 cos = Ang16::cosine(angle);
        Fix16 part = along.x * sin + along.y * cos;
        part = part.mValue > 0 ? part : Fix16(0);
        along.SetXY(part * sin, part * cos);
    }
    // The part of the speed across the shot, which carries it off the aim: 0 with AIMED SHOTS
    static const bool sDbg = getenv("REG2_3D_SHOTDBG") != NULL;
    if (sDbg && pPed && (pPed == OnFootPed() || pPed == ClassicPed()))
    {
        const f32 across = ToF(along.x * Ang16::cosine(angle) - along.y * Ang16::sine(angle));
        fprintf(stderr, "[shotdbg] shot at %d of 1440: walk %.3f %.3f, taken %.3f %.3f, across the shot %.4f\n", angle.rValue,
                ToF(speed.x), ToF(speed.y), ToF(along.x), ToF(along.y), across);
    }
    return along;
}

bool DrawLegs(const Sprite* pSprite, STexture* pTexture, u32 flags, const Vert* pVerts, s32 count) // reG2-3D: pTexture
{
    Ped* pPed = OnFootPed();
    const s32 anim = pPed ? pPed->mGameObject->mAnimationState : -1;
    if (!PortSettings::StrafeAnimation() || !pPed || !sMoving || pSprite != pPed->GetSprite() || pSprite->mZoom ||
        (anim != Char_Anim_state::Walking_0 && anim != Char_Anim_state::Running_1))
    {
        return false;
    }
    // The walk and run frames: 0 to 15 from the body's first sprite, 37 to 52 with a weapon (Char::UpdateAnimState).
    const s32 idx = pSprite->mTypeSpriteIdx;
    const s32 body = idx >= 316 ? 316 : (idx >= 158 ? 158 : 0);
    const s32 frame = idx - body - (idx - body >= 37 ? 37 : 0);
    const s32 step = frame % 8;
    const s32 off = Diff(sMove, pSprite->mRotation.rValue);
    if (!off || frame > 15)
    {
        return false;
    }
    // Past 90 degrees off the facing the cycle plays backward, switching on a step that both ways show (0 or 4).
    sBackward = (abs(off) > 360) != sBackward && step % 4 == 0 ? !sBackward : sBackward;
    const s32 cycle = idx - step;
    const s32 drawn = sBackward ? (8 - step) % 8 : step;
    const s32 rel = sBackward ? off - (off > 0 ? 720 : -720) : off;
    const Split* pS = GetSplit(pSprite, cycle + drawn);
    if (!pS)
    {
        return false;
    }
    const f32 sn = sinf(rel * (3.14159265f / 720.0f));
    const f32 cs = cosf(rel * (3.14159265f / 720.0f));
    const f32 t = sn * sn;
    // The stride the legs keep: forward the frame's own, unturned; backpedalling they turn to the move, the frame's own
    // leg ahead and the one half a cycle on behind it.
    const f32 full = cosf(kBackFull * (3.14159265f / 180.0f));
    const f32 keep = sBackward ? fminf(cs * cs / fmaxf(full * full, 1e-3f), 1.0f) : 1.0f - t;
    const s32 turn = sBackward ? rel : 0;
    const f32 kFront = sBackward ? (1.0f - t) * keep : keep;
    const f32 kOwn = sBackward ? (1.0f - (1.0f - kLegLead) * t) * keep : keep;
    const f32 kOther = sBackward ? kLegTrail * t * keep : 0.0f;
    const f32 bob = kBob * t * sinf((step - 2) * (3.14159265f / 2.0f));
    const f32 bx = -sinf(off * (3.14159265f / 720.0f)) * bob;
    const f32 by = cosf(off * (3.14159265f / 720.0f)) * bob;
    if (pS->mHasFront)
    {
        const f32 u = LegU(pS, pS->mFront);
        const f32 reach = pS->mFront.mSplit + 1.0f - Hips(pS);
        const f32 shown0 = reach - TorsoCover(pS, u, 0, 1.0f);
        const f32 shown = reach - TorsoCover(pS, u, turn, 1.0f);
        if (shown0 * kFront >= kMinShow)
        {
            DrawLeg(pS, pS, true, flags, pVerts, count, turn, Slide(shown, shown0, kFront), bx, by);
        }
    }
    const Split* pOther = kOther > 0.0f ? GetSplit(pSprite, cycle + (drawn + 4) % 8) : NULL;
    if (pOther && pOther->mHasLeg)
    {
        const s32 back = rel + (rel > 0 ? -720 : 720);
        const f32 u = LegU(pOther, pOther->mLeg);
        const f32 len = Hips(pOther) - pOther->mLeg.mTop;
        const f32 len0 = len - TorsoCover(pOther, u, 0, -1.0f);
        if (len0 * kOther >= kMinShow)
        {
            const f32 slide = Slide(len - TorsoCover(pS, u, back, -1.0f), len0, kOther);
            DrawLeg(pS, pOther, false, flags, pVerts, count, back, slide, bx, by);
        }
    }
    if (pS->mHasLeg)
    {
        const f32 u = LegU(pS, pS->mLeg);
        const f32 len = Hips(pS) - pS->mLeg.mTop;
        const f32 len0 = len - TorsoCover(pS, u, 0, -1.0f);
        if (len0 * kOwn >= kMinShow)
        {
            const f32 slide = Slide(len - TorsoCover(pS, u, turn, -1.0f), len0, kOwn);
            DrawLeg(pS, pS, false, flags, pVerts, count, turn, slide, bx, by);
        }
    }
    // The feet side by side behind the back go under it with the legs.
    const f32 top = pS->mHasLeg ? pS->mLeg.mSplit + (pS->mBack - pS->mLeg.mSplit) * (1.0f - keep) : 0.0f;
    const f32 sway = kSway * (1.0f - keep) * sinf((step - 2) * (3.14159265f / 4.0f));
    DrawTorso(pS, flags, pVerts, count, top, 1.0f - keep, sway, bx, by);
    // reG2-3D: on the top-down view's 3D picture these quads stand in for the card that HideSprite has put there.
    if (pVerts == gSpriteVerts && PortFrame3D::SpriteLook())
    {
        PortModels3DDraw::DropSprite(pTexture);
    }
    return true;
}

void AimTurret(Car* pCar)
{
#if defined(GTA2_PORT_SDL)
    AttachedSprite* pTurret = AimFrom() == pCar->mCarSprite ? Turret(pCar) : NULL;
    if (!pTurret)
    {
        return;
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    if (PortFrame3D::TppActive())
    {
        // The 3D view's crosshair is the middle of the screen, so the roof gun follows the camera's own direction,
        // exactly as an on-foot character does in Aim() above. Aim() cannot be reused here: its TPP branch only
        // aims while attacking, and the player on foot drives sAimHeld — nobody sets it in a car, so the turret
        // stayed where it was and the tank could not be aimed in TPP at all.
        static const f32 kReach = 4.0f;
        // reG2-3D (PLAN-VR): a driver's eye is beside the gun: from there it turns to the very point he looks at
        const f32 yaw = PortVR::Running() ? PortFrame3D::TppAimYaw() : PortFrame3D::CameraYaw();
        SetAim(pCar->mCarSprite, ToF(pCar->mCarSprite->mXy.x) + sinf(yaw) * kReach,
               ToF(pCar->mCarSprite->mXy.y) + cosf(yaw) * kReach);
    }
    else
    {
        f32 mx, my, ax, ay;
        sMouse = StickInput(&mx, &my, &ax, &ay);
        Aim(pCar->mCarSprite, ax, ay);
    }
    if (sAimSteps > 0)
    {
        // At the original's turn speed. The fire truck's cannon fires backward from its sprite (Weapon.cpp).
        const s32 back = pCar->IsFireTruck() ? 720 : 0;
        const s32 aim = sAim - pCar->mCarSprite->mRotation.rValue - back;
        const s32 turn = Diff(aim, pTurret->mOffsetRot.rValue);
        // reG2-3D (docs-3d/UPSTREAM-3D.md): in the 3D view the gun is on the crosshair the same frame it moves — a
        // round leaves along the turret's own rotation (Weapon.cpp reads the attached sprite's mRotation), so a gun
        // still turning at the original's step was firing at where the crosshair had been. Outside the 3D view the
        // original's turn rate is untouched.
        if (PortFrame3D::TppActive())
        {
            pTurret->mOffsetRot = Ang16(aim);
            // reG2-3D (docs-3d/UPSTREAM-3D.md): the fire sites read the turret sprite's own mRotation (Weapon.cpp),
            // which the car service refreshes after the peds fire — write it here too, so the round leaves along
            // the crosshair the tick it moves.
            pTurret->mpSprite->set_ang_lazy(pCar->mCarSprite->mRotation + pTurret->mOffsetRot);
        }
        else
        {
            pTurret->mOffsetRot +=
                Ang16(turn > kTurretStep ? kTurretStep : (turn < -kTurretStep ? -kTurretStep : turn));
        }
        pCar->mTurretRotated = turn != 0;
    }
#endif
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's shots and its crosshair
Ang16 FreeAimAngle(Ang16 facing)
{
#if defined(GTA2_PORT_SDL)
    // The reticle sits in the middle of the screen, so the shot goes where the camera looks — also while the body is
    // still turning towards it (the turn the aim asked for takes the game's own time, and a bullet that waited for it
    // left along the old facing: every shot of a fast swing missed where the crosshair was).
    if (PortFrame3D::TppActive())
    {
        // reG2-3D (turn 775): the aim assist's locked body (frame3d.cpp's TppAimYaw), else the camera's direction
        const f32 yaw = PortFrame3D::TppAimYaw();
        return Ang16(static_cast<s16>(Angle(sinf(yaw), cosf(yaw))));
    }
    // reG2-3D: with the mouse too: the body turns to it only after this step's shot, so that after a walk with the mouse
    // still the first shot would leave along the walk.
    if (sMouse && sAimHeld && OnFootPed())
    {
        return Ang16(static_cast<s16>(sAim));
    }
#endif
    return facing;
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's shots and its crosshair
Ang16 ShotAngle(const Ped* pPed, Ang16 bodyRotation)
{
    // reG2-3D (PLAN-VR): in the headset the driver looks about him all the time: the guns in the car's nose follow his
    // look only as far as they could turn
    if (pPed == PlayerPed() && pPed && PortVR::Running() && pPed->get_car())
    {
        const s32 turn = Diff(FreeAimAngle(bodyRotation).rValue, bodyRotation.rValue);
        return bodyRotation + Ang16(turn > kFixedGunSwing ? kFixedGunSwing : (turn < -kFixedGunSwing ? -kFixedGunSwing : turn));
    }
    return pPed == PlayerPed() ? FreeAimAngle(bodyRotation) : bodyRotation;
}

bool TouchAim()
{
#if defined(GTA2_PORT_SDL)
    // The touch controls' aiming stick (a virtual pad, android/ and web/) is too coarse for it: the lock stays.
    SDL_Gamepad* pPad = port_PadMode() ? port_ActivePad() : NULL;
    const char* pName = pPad ? SDL_GetGamepadName(pPad) : NULL;
    return pName && strcmp(pName, "Touch controls") == 0;
#else
    return false;
#endif
}

bool FreeAim(const Ped* pPed)
{
#if defined(GTA2_PORT_SDL)
    if (PortStepInput::Option(PortStepInput::kTouchAim, TouchAim()))
    {
        return false;
    }
#endif
    // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM with CLASSIC controls: the shots go to the pointer
    return pPed == OnFootPed() || pPed == ClassicPed();
}

// reG2-3D (turn 806): the player on foot the port's controls move, nullptr otherwise (port/src/shot3d.cpp's shooter).
Ped* OnFootPlayer()
{
    return OnFootPed();
}

void LeadAim(Ped* pShooter)
{
    Ped* pTarget = OnFootPed();
    Weapon* pWeapon = pTarget && pShooter->mInternalTargetPed == pTarget ? pShooter->GetWeaponFromPed() : NULL;
    if (!pWeapon || spTracked != pTarget->GetSprite() || (!sMovedX && !sMovedY))
    {
        return;
    }
    switch (pWeapon->mWeaponType)
    {
        case weapon_type::pistol:
        case weapon_type::smg:
        case weapon_type::silence_smg:
        case weapon_type::dual_pistol:
            break;
        default:
            return;
    }
    const f32 dx = ToF(pTarget->mCam.x - pShooter->mCam.x);
    const f32 dy = ToF(pTarget->mCam.y - pShooter->mCam.y);
    // The bullets these weapons fire at peds; the part of the lead is drawn anew every kLeadSteps for each shooter.
    const f32 speed = ToF(gObjectDefinitions->GetObjectDefinition(objects::machine_gun_bullet_254)->mSpeed);
    u32 hash = (pShooter->mId * 0x9E3779B1u) ^ (static_cast<u32>(gpRng->get_cur_rng()) / kLeadSteps * 0x85EBCA6Bu);
    hash = (hash ^ (hash >> 15)) * 0x2C1B3C6Du;
    const f32 part = kMinLead + (kMaxLead - kMinLead) * ((hash >> 8) & 0xFFFF) / 65535.0f;
    const f32 steps = sqrtf(dx * dx + dy * dy) / speed * part;
    f32 lx = sMovedX * steps;
    f32 ly = sMovedY * steps;
    const f32 lead = sqrtf(lx * lx + ly * ly);
    if (lead > kMaxLeadBlocks)
    {
        lx *= kMaxLeadBlocks / lead;
        ly *= kMaxLeadBlocks / lead;
    }
    pShooter->mTargetFacingAngle = Ang16(static_cast<s16>(Angle(dx + lx, dy + ly)), 0);
}

// reG2-3D (turn 775): the 3D view's vertical aim assist. The game's bullets fly on the level they were fired from, so a
// shot aimed at a body on a ramp, a roof or a bridge passed it by; a shot at the body the aim assist has locked (the
// crosshair's ray, pitch included) and that stands off the shooter's own level hits it here instead. Only the player
// on foot in the 3D view: the game's own bullets still fly for everything on his level.
Sprite* VerticalAssist(Ped* pShooter, Object* pBullet)
{
#if defined(GTA2_PORT_SDL)
    if (!pBullet || !pShooter || pShooter != OnFootPed() || !PortFrame3D::TppActive())
    {
        return NULL;
    }
    Ped* pTarget = static_cast<Ped*>(PortFrame3D::TppAimTargetPed());
    if (!pTarget || pTarget == pShooter || !pTarget->mGameObject)
    {
        return NULL;
    }
    const Sprite* pShooterSprite = pShooter->GetSprite();
    const Sprite* pTargetSprite = pTarget->GetSprite();
    if (!pShooterSprite || !pTargetSprite || fabsf(ToF(pTargetSprite->mZpos) - ToF(pShooterSprite->mZpos)) < 0.30f)
    {
        return NULL; // on the shooter's own level: the game's bullet reaches it by itself
    }
    const f32 dx = ToF(pTargetSprite->mXy.x) - ToF(pShooterSprite->mXy.x);
    const f32 dy = ToF(pTargetSprite->mXy.y) - ToF(pShooterSprite->mXy.y);
    if (dx * dx + dy * dy > kVerticalAssistRange * kVerticalAssistRange)
    {
        return NULL; // too far to be the reticle's own target
    }
    if (!pTarget->mGameObject->HandlePedObjectHit(static_cast<Object*>(pBullet)))
    {
        return NULL;
    }
    if (getenv("REG2_3D_AIMDBG"))
    {
        SDL_Log("[aimdbg] vertical assist hit: target %.2f %.2f z %.2f, shooter z %.2f", ToF(pTargetSprite->mXy.x),
                ToF(pTargetSprite->mXy.y), ToF(pTargetSprite->mZpos), ToF(pShooterSprite->mZpos));
    }
    return const_cast<Sprite*>(pTargetSprite);
#else
    (void)pShooter;
    (void)pBullet;
    return NULL;
#endif
}

// reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): P1.2 the weapon-reach reticle — how far the drawn weapon carries, in
// blocks (the pistol 6; the rocket flies far, the shotgun, the flamethrower and the melee weapons are short), and the
// size factor it maps to against the pistol's reach, clamped so every weapon still reads as the same reticle.
const f32 kReachRef = 6.0f;
const f32 kReachMin = 0.6f;
const f32 kReachMax = 1.5f;
// How far a held attack opens the reticle (at full pulse) and how quickly the pulse rises and falls, seconds.
const f32 kPulseSize = 0.35f;
const f32 kPulseRise = 0.05f;
const f32 kPulseFall = 0.14f;
f32 WeaponReach(s32 type)
{
    switch (type)
    {
        case weapon_type::smg:
        case weapon_type::silence_smg:
        case weapon_type::molotov:
            return 5.0f;
        case weapon_type::shotgun:
            return 2.5f;
        case weapon_type::flamethrower:
            return 1.5f;
        case weapon_type::rocket:
            return 14.0f;
        case weapon_type::shocker:
        case weapon_type::electro_batton:
            return 1.0f;
        default:
            return kReachRef;
    }
}

// reG2-3D (turn 1095)
bool RestingReticle()
{
    return PortSettings::Crosshair() && TouchShown() && !port_InVehicle();
}

// reG2-3D (turn 1158): the top-down view's reticle as last drawn, and when
static f32 sReticleX, sReticleY;
static Uint64 sReticleTicks;

bool ReticleAt(f32* pX, f32* pY)
{
    // Drawn with the HUD, once a frame: older than this it is gone (a menu, a cutscene, no aim).
    if (!sReticleTicks || SDL_GetTicks() - sReticleTicks > 250)
    {
        return false;
    }
    *pX = sReticleX;
    *pY = sReticleY;
    return true;
}

void DrawReticle()
{
#if defined(GTA2_PORT_SDL)
    sReticleTicks = 0;
    const Sprite* pSprite = AimFrom();
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    const bool tpp = PortFrame3D::TppActive();
    // reG2-3D (turn 779): in the 3D view the reticle is the aiming reticle: it shows only while the player aims (the
    // AIM control held: LT on the pad, the right mouse button on the keyboard and mouse).
    // reG2-3D (turn 1013): with the touch controls it shows all the time on foot in the 3D view: the shots follow the
    // view's centre there with or without AIM, and a thumb needs to see where that is.
    // reG2-3D (PLAN-VR): in the headset the gun in the hand aims, with its own dot of light (frame3d.cpp, EmitAimDot)
    // reG2-3D (turn 1105): and in a vehicle whose gun follows the view: nothing showed where its shots would go
    const bool carGun = tpp && PortFrame3D::CarGunAims();
    if ((!pSprite && !carGun) || !gViewCamera || !PortSettings::Crosshair() || PortVR::EyesReady() ||
        (tpp && !PortFrame3D::TppAiming() && !RestingReticle() && !carGun) ||
        (tpp && PortFrame3D::ThroughSights())) // reG2-3D (turn 1144): the gun's own sights take its place
    {
        return;
    }
    // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): P1.2 the reticle follows the selected weapon's reach on foot
    // (not a car's roof gun, where the crosshair keeps its own size), and a held attack opens it a little.
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    Ped* pPed = PlayerPed();
    Weapon* pWeapon = pPlayer && pPed && !pPed->get_car() ? pPlayer->GetCurrPlayerWeapon() : NULL;
    f32 reach = 1.0f;
    if (pWeapon)
    {
        reach = WeaponReach(pWeapon->GetWeaponType()) / kReachRef;
        reach = reach < kReachMin ? kReachMin : (reach > kReachMax ? kReachMax : reach);
    }
    static f32 sPulse;
    static Uint64 sPulseTicks;
    const Uint64 nowTicks = SDL_GetTicks();
    f32 dt = sPulseTicks && nowTicks >= sPulseTicks ? static_cast<f32>(nowTicks - sPulseTicks) / 1000.0f : 0.0f;
    sPulseTicks = nowTicks;
    dt = dt > 0.1f ? 0.1f : dt;
    const bool firing = pPlayer && pPlayer->mNowAttackPressed;
    sPulse += ((firing ? 1.0f : 0.0f) - sPulse) * (1.0f - expf(-dt / (firing ? kPulseRise : kPulseFall)));
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    const f32 size = 18.0f * ToF(gViewCamera->mUiScale) * reach * (1.0f + kPulseSize * sPulse);
    // reG2-3D (turn 779): the RETICLE setting picks the look — the classic ring or the GTA III-style crosshair.
    const bool gta3 = PortSettings::ReticleGta3();
    const auto reticle = [&](f32 rx, f32 ry, f32 rsize, f32 ralpha) {
        if (gta3)
        {
            port_DrawGta3Reticle(rx, ry, rsize, ralpha);
        }
        else
        {
            port_DrawReticle(rx, ry, rsize, ralpha);
        }
    };
    f32 x, y;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    if (tpp)
    {
        // The 3D view's camera turns with the mouse, so the crosshair stays in the middle of the screen. With the aim
        // assist locked (turn 775) it sits on the body it locked instead, so what a shot will hit is on the reticle.
        f32 x = static_cast<f32>(gViewCamera->mScreenPxCenterX);
        f32 y = static_cast<f32>(gViewCamera->mScreenPxCenterY);
        f32 tx, ty, tz, sx, sy;
        if (PortFrame3D::TppAimTarget(&tx, &ty, &tz, &sx, &sy) && sx >= 0.0f && sy >= 0.0f &&
            sx <= static_cast<f32>(gViewCamera->mScreenPxWidth) && sy <= static_cast<f32>(gViewCamera->mScreenPxHeight))
        {
            x = sx;
            y = sy;
        }
        reticle(x, y, size, 1.0f);
        return;
    }
    // The aim, as the player left it: the mouse, or the right stick.
    if (sMouse)
    {
        port_MousePos(&x, &y);
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
        reticle(x, y, size, 1.0f);
        sReticleX = x, sReticleY = y, sReticleTicks = nowTicks;
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    else if (sAimSteps > 0)
    {
        PortView::GroundToScreen(ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), ToF(pSprite->mZpos), &x, &y);
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
        reticle(x + sPadX, y + sPadY, size, static_cast<f32>(sAimSteps) / kAimSteps);
        sReticleX = x + sPadX, sReticleY = y + sPadY, sReticleTicks = nowTicks;
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D view's aim, movement keys and reticle
    // Walking with the keys: a smaller marker where the character is heading, next to the aim.
    if (sKeyAim)
    {
        static const f32 kKeyMark = 1.5f;
        PortView::GroundToScreen(ToF(pSprite->mXy.x) + sAimDirX * kKeyMark,
                                 ToF(pSprite->mXy.y) + sAimDirY * kKeyMark, ToF(pSprite->mZpos), &x, &y);
        reticle(x, y, size * 0.55f, 0.7f);
        if (!sReticleTicks)
        {
            sReticleX = x, sReticleY = y, sReticleTicks = nowTicks;
        }
    }
#endif
}
void AimCamera(Camera* pCamera, Ped* pPed, Fix16& x, Fix16& y)
{
#if defined(GTA2_PORT_SDL)
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    if (!pPlayer || pCamera != &pPlayer->mGameCamera || !gViewCamera)
    {
        return;
    }
    if ((PortSaves::Replaying() && !PortStepInput::Playing()) || bStartNetworkGame)
    {
        // A lead left from the last game would move the demo's or a network game's view, and with it where traffic appears.
        sLookX = sLookY = 0.0f;
    }
    f32 wantX = 0.0f;
    f32 wantY = 0.0f;
    if (PortStepInput::Option(PortStepInput::kAimCamera, PortSettings::AimCamera()) && pPed == OnFootPed())
    {
        const f32 z = ToF(pPed->GetSprite()->mZpos);
        const f32 cx = static_cast<f32>(gViewCamera->mScreenPxCenterX);
        const f32 cy = static_cast<f32>(gViewCamera->mScreenPxCenterY);
        f32 x0, y0, tx, ty, lx, ly;
        PortView::ScreenToGround(cx, cy, z, &x0, &y0);
        PortView::ScreenToGround(cx, 0.0f, z, &tx, &ty);
        PortView::ScreenToGround(0.0f, cy, z, &lx, &ly);
        const f32 half = sqrtf((tx - x0) * (tx - x0) + (ty - y0) * (ty - y0));
        const f32 halfWidth = sqrtf((lx - x0) * (lx - x0) + (ly - y0) * (ly - y0));
        if (PortStepInput::Option(PortStepInput::kLookFurther, port_LookFurther()) && (sMouse || sAimSteps))
        {
            // Measured on the screen, not from the aim's world point, which moves with the camera.
            f32 sx = cx + sPadX;
            f32 sy = cy + sPadY;
            if (sMouse)
            {
                MousePos(&sx, &sy);
            }
            f32 x1, y1;
            PortView::ScreenToGround(sx, sy, z, &x1, &y1);
            wantX = (x1 - x0) * kLookFurther;
            wantY = (y1 - y0) * kLookFurther;
            const f32 length = sqrtf(wantX * wantX + wantY * wantY);
            const f32 edge = half * kLookEdge;
            f32 scale = fminf(1.0f, half * kMaxLookFurther / fmaxf(length, 1e-6f));
            scale = fminf(scale, (halfWidth - edge) / fmaxf(fabsf(wantX), 1e-6f));
            scale = fminf(scale, (half - edge) / fmaxf(fabsf(wantY), 1e-6f));
            wantX *= scale;
            wantY *= scale;
        }
        else
        {
            wantX = sAimDirX * kLead * half;
            wantY = sAimDirY * kLead * half;
            // reG2-3D (upstream issue #279): the lead went all the way whatever the crosshair's distance, so near the
            // player a small move of it swung the camera from side to side, and with it the player away from under it.
            // Measured on the screen, from its centre, which the lead does not move.
            if (sMouse && !sKeyAim)
            {
                f32 sx, sy, x1, y1;
                MousePos(&sx, &sy);
                PortView::ScreenToGround(sx, sy, z, &x1, &y1);
                x1 -= x0;
                y1 -= y0;
                const f32 away = sqrtf(x1 * x1 + y1 * y1);
                const f32 t = fminf(1.0f, away / fmaxf(half * kLeadFrom, 1e-6f));
                const f32 lead = kLead * half * t * t * (3.0f - 2.0f * t);
                wantX = away > 1e-6f ? x1 / away * lead : 0.0f;
                wantY = away > 1e-6f ? y1 / away * lead : 0.0f;
            }
        }
    }
    sLookX += (wantX - sLookX) * kLookFollow;
    sLookY += (wantY - sLookY) * kLookFollow;
    if (!wantX && !wantY && sLookX * sLookX + sLookY * sLookY < 1e-4f)
    {
        sLookX = sLookY = 0.0f;
    }
    // reG2-3D: REG2_3D_AIMDBG=1 prints the lead
    static const bool sDbg = getenv("REG2_3D_AIMDBG") != NULL;
    if (sDbg)
    {
        fprintf(stderr, "[aimdbg] AIM CAMERA lead %.3f %.3f, wanted %.3f %.3f\n", sLookX, sLookY, wantX, wantY);
    }
    if (sLookX || sLookY)
    {
        x += Fix16(sLookX);
        y += Fix16(sLookY);
    }
#endif
}

void FreeSplits()
{
    for (s32 i = 0; i < kMaxSplit && sSplitsInit; i++)
    {
        if (sSplits[i].mSprite >= 0)
        {
            pgbh_FreeTexture(sSplits[i].mpTorso);
            pgbh_FreeTexture(sSplits[i].mpLegs);
        }
        sSplits[i].mSprite = -1;
    }
}
} // namespace PortTwinStick

// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
bool port_Driving()
{
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    // The car under remote control too (REMOTE_CONTROL, TAXI TRAITOR TEST!): its driver is then the camera's ped.
    Player* pPlayer = PortTwinStick::ControlledPlayer();
    Ped* pPed = pPlayer ? pPlayer->GetCameraModePed() : NULL;
    return pPed && pPed->get_car();
}

bool port_EnteringCar()
{
    Ped* pPed = PortTwinStick::ControlledPed();
    return pPed && PortTwinStick::GoingToEnterCar(pPed);
}

// reG2-3D: the player's own car weapons are his mWeapons from car_bomb on (Player::LoadCarWeapons as he gets in,
// WeaponManager::add_car_weapon in a shop), the one ATTACK fires is mCurrWeaponIdx as on foot (Ped::GetWeaponFromPed).
bool port_CarWeapon()
{
    const Player* pPlayer = gGame_0x40 && !gFrontend ? gGame_0x40->mLocalPlayer : NULL;
    const Ped* pPed = pPlayer ? pPlayer->GetCameraModePed() : NULL;
    if (!pPed || !pPed->get_car() || pPlayer->mCurrWeaponIdx < weapon_type::car_bomb)
    {
        return false;
    }
    const Weapon* pWeapon = pPlayer->mWeapons[pPlayer->mCurrWeaponIdx];
    return pWeapon && pWeapon->HasAmmo();
}

bool port_TwinStickAims()
{
    return PortTwinStick::AimFrom() != NULL;
}

int port_TwinStick()
{
    Ped* pPed = PortTwinStick::PlayerPed();
    return !pPed ? 0 : (pPed->get_car() ? 2 : (pPed->mGameObject ? 1 : 0));
}
