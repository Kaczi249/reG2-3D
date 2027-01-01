#include "playextras.hpp"
#include "Camera.hpp"
#include "Draw.hpp"
#include "Game.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "driving.hpp"
#include "enums.hpp"
#include "input_bits.hpp"
#include "minimap.hpp" // reG2-3D (turn 843): the brief's band, which the stamina bar stands above
#include "settings.hpp"
#include "twin_stick.hpp"
#include "../vr/vr_play.hpp"  // reG2-3D (turn 1181)
#include "../3D/frame3d.hpp" // reG2-3D (turn 1050): is the player a 3D body or a sprite
#include "saves.hpp"
#include "step_input.hpp"
#include "winmain.hpp"
#include <math.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
// The SPRINT binding's state (compat/src/pad.cpp).
bool port_SprintHeld();
// The travel, 0..1, of the stick that holds FORWARD or BACKWARD; 1 if a key or a button does (compat/src/pad.cpp).
float port_WalkPush(bool back);
#endif

namespace PortPlayExtras
{
namespace
{
// As the rat port's SPRINT PRESET 1: 2.5 s of running, 2.5 s before the refill, 8 s for an empty bar while standing.
const f32 kSprintFactor = 1.4f;
const f32 kJumpAssistFactor = 1.15f;
const f32 kRunSeconds = 2.5f;
const f32 kRegenDelaySeconds = 2.5f;
const f32 kRegenFullSeconds = 8.0f;
const f32 kRegenMoving = 0.5f; // the refill while the ped keeps walking
const f32 kBarHoldSeconds = 1.5f; // the bar stays after it is full and the sprint was let go
const f32 kStepSeconds = 1.0f / 30.3f;
// reG2-3D (turn 1045): ANALOGUE WALK. The left stick up to kWalkStick of its travel walks at a pedestrian's pace, from
// kRunStick on he runs as the game has him, and between the two the pace follows the stick.
const f32 kWalkStick = 0.45f;
const f32 kRunStick = 0.90f;
const s32 kPlayerRun = 0x400; // raw Fix16: a new body's mRunOrJumpSpeed (char.cpp), 1/16 of a block a step

bool sCaptured;
s32 sBaseRun; // raw Fix16: what the player's mRunOrJumpSpeed and mWalkSpeed are without SPRINT / JUMP ASSIST
s32 sBaseWalk;
f32 sStamina = 1.0f; // 0..1
bool sLocked; // ran dry: needs the key released and the bar full again
f32 sDelay;
f32 sBarHold;
bool sSprinting;
bool sWalks[MAX_PLAYERS]; // this step's kWalkInput, by player
u32 sStep; // this step's extra inputs, from the input recorder (single player)

// The stick's place between a walk (0 or less) and a run (1 or more).
f32 WalkToRun(f32 travel)
{
    return (travel - kWalkStick) / (kRunStick - kWalkStick);
}

bool OnFoot(const Ped* pPed)
{
    const s32 state = pPed->mPedState1;
    return state == ped_state_1::walking_0 || state == ped_state_1::standing_still_7 || state == ped_state_1::flee_or_running_1;
}

// A network game's other players, on the server and on each client alike: their kWalkInput comes with their commands and
// with the controls the server forwards. The speed is part of the world a client rolls back: nothing is kept here.
void OtherPlayerWalk(Char* pChar)
{
    Ped* pPed = pChar->mpPed;
    const Player* pPlayer = pPed ? pPed->mPlayer : NULL;
    if (!pPlayer || pPlayer == gGame_0x40->mLocalPlayer || pPlayer->mPlayerIdx >= MAX_PLAYERS || pPlayer->mPlayerPed != pPed)
    {
        return;
    }
    if (sWalks[pPlayer->mPlayerIdx] && OnFoot(pPed) && !pPlayer->mJumping && pChar->mCharState != Char_B4_state::Jumping_15)
    {
        pChar->mRunOrJumpSpeed = pPed->mWalkSpeed;
    }
    else if (pChar->mRunOrJumpSpeed == pPed->mWalkSpeed) // only the walk makes it that
    {
        pChar->mRunOrJumpSpeed.mValue = kPlayerRun;
    }
}

bool IsLocalPlayerChar(const Char* pChar, Ped** ppPed)
{
    if (!gGame_0x40 || !gGame_0x40->mLocalPlayer)
    {
        return false;
    }
    Player* pPlayer = gGame_0x40->mLocalPlayer;
    Ped* pPed = pPlayer->mPlayerPed;
    if (!pPed || pPed->mGameObject != pChar || pPed->mCar)
    {
        return false;
    }
    *ppPed = pPed;
    return true;
}

bool SprintHeld()
{
#if defined(GTA2_PORT_SDL)
    return port_SprintHeld();
#else
    return false;
#endif
}

void Fill(f32 x, f32 y, f32 w, f32 h, s32 colour)
{
    Vert verts[4] = {};
    verts[0].x = verts[3].x = floorf(x + 0.5f);
    verts[1].x = verts[2].x = floorf(x + w + 0.5f);
    verts[0].y = verts[1].y = floorf(y + 0.5f);
    verts[2].y = verts[3].y = floorf(y + h + 0.5f);
    pgbh_DrawFlatRect(verts, colour);
}
} // namespace

u32 StickWalk(u32 controls)
{
#if defined(GTA2_PORT_SDL)
    if (!(controls & (input_bit::Forward | input_bit::Backward)) || !PortSettings::AnalogWalk() || !gGame_0x40 ||
        !gGame_0x40->mLocalPlayer)
    {
        return 0;
    }
    if (IsNetworkGame())
    {
        // Every network player has the CLASSIC controls; a client drops the bit where the server can't take it.
        const Ped* pPed = gGame_0x40->mLocalPlayer->mPlayerPed;
        if (!pPed || pPed->mCar)
        {
            return 0;
        }
    }
    else if (!PortTwinStick::ClassicWalk())
    {
        return 0;
    }
    // In the top-down view the player is a sprite with the game's walk and run frames alone: the pace is one of the two,
    // changing at the middle of the band.
    return WalkToRun(port_WalkPush(!(controls & input_bit::Forward))) < 0.5f ? kWalkInput : 0;
#else
    return 0;
#endif
}

u32 LiveInputs(u32 controls)
{
    u32 extras = StickWalk(controls);
    if (!IsNetworkGame())
    {
        extras |= PortSettings::Sprint() && SprintHeld() ? kSprintInput : 0;
        extras |= PortSettings::JumpAssist() ? kJumpAssistInput : 0;
        // reG2-3D (turn 1181): and always by the steering wheel in the headset, whatever VEHICLE HANDLING says
        extras |= PortSettings::ModernHandling() || PortVRPlay::WheelDrives() ? kModernInput : 0;
    }
    return extras;
}

u32 SetStep(u32 extras)
{
    sStep = extras;
    return extras & kWalkInput;
}

u32 Step()
{
    return sStep;
}

bool ModernHandling()
{
    return !IsNetworkGame() && (sStep & kModernInput);
}

u32 TakeWalk(const Player* pPlayer, u32 inputs)
{
    inputs = PortStepInput::Word(inputs);
    if (pPlayer->mPlayerIdx < MAX_PLAYERS)
    {
        sWalks[pPlayer->mPlayerIdx] = (inputs & kWalkInput) != 0;
    }
    return inputs & ~kWalkInput;
}

void Start()
{
    memset(sWalks, 0, sizeof(sWalks));
    sStep = 0;
    PortDriving::Start();
    PortTwinStick::Start();
    sStamina = 1.0f;
    sLocked = false;
    sDelay = 0.0f;
    sBarHold = 0.0f;
    sSprinting = false;
}

void BeforeCharUpdate(Char* pChar)
{
    Ped* pPed = NULL;
    if (pChar && IsNetworkGame() && gGame_0x40)
    {
        OtherPlayerWalk(pChar);
    }
    if (!pChar || !IsLocalPlayerChar(pChar, &pPed))
    {
        return;
    }
    if (!sCaptured)
    {
        sCaptured = true;
        sBaseRun = pChar->mRunOrJumpSpeed.mValue;
        sBaseWalk = pPed->mWalkSpeed.mValue;
    }
    f32 scale = 1.0f;
    f32 pace = 1.0f; // of the run alone: the walk speed is what the game's own errands go at
    const bool single = !IsNetworkGame();
    const bool onFoot = OnFoot(pPed);
    const bool jumping = gGame_0x40->mLocalPlayer->mJumping || pChar->mCharState == Char_B4_state::Jumping_15;
    const bool moving = pChar->mVelocity.mValue > 0;
    // ANALOGUE WALK in the input word: the CLASSIC controls, live, in a replay and in a network game alike
    const Player* pPlayer = gGame_0x40->mLocalPlayer;
    const bool walks = pPlayer->mPlayerIdx < MAX_PLAYERS && sWalks[pPlayer->mPlayerIdx];
    if (single)
    {
        const bool pressed = (sStep & kSprintInput) && !jumping && onFoot;
        if (sLocked && !pressed && sStamina >= 1.0f)
        {
            sLocked = false;
        }
        bool run = pressed && !sLocked && sStamina > 0.0f;
        if (run)
        {
            if (moving)
            {
                sStamina -= kStepSeconds / kRunSeconds;
                sBarHold = kBarHoldSeconds;
            }
            if (sStamina <= 0.0f)
            {
                sStamina = 0.0f;
                sLocked = true;
                run = false;
            }
            sDelay = kRegenDelaySeconds;
        }
        else
        {
            if (sDelay > 0.0f)
            {
                sDelay -= kStepSeconds;
            }
            else if (sStamina < 1.0f)
            {
                const f32 rate = (moving ? kRegenMoving : 1.0f) / kRegenFullSeconds;
                sStamina = fminf(1.0f, sStamina + kStepSeconds * rate);
            }
        }
        if (sBarHold > 0.0f)
        {
            sBarHold -= kStepSeconds;
        }
        sSprinting = run;
        if (run)
        {
            scale = kSprintFactor;
        }
        if (jumping && (sStep & kJumpAssistInput))
        {
            scale *= kJumpAssistFactor;
        }
        else if (!run && jumping)
        {
            scale = 1.0f;
        }
        // reG2-3D (turn 1045): ANALOGUE WALK. Not in a sprint or a jump. The game takes the walk's sprite frames at
        // this pace by itself (Char::CheckCollisionsAndUpdateAnim: a run is whatever is faster than a walk), the 3D
        // body goes by the ground it covers.
        if (!run && !jumping && onFoot && sBaseRun > sBaseWalk && sBaseWalk > 0 && (walks || (PortStepInput::Playing() ? PortStepInput::Option(PortStepInput::kAnalogWalk, false)
                                                : PortSettings::AnalogWalk() && !PortSaves::Replaying())))
        {
            f32 t = walks ? 0.0f : WalkToRun(PortTwinStick::MoveAmount());
            // reG2-3D (turn 1050): in the top-down view the player is a sprite (also when the 3D pipeline draws it),
            // with only the game's walk and run frames, and run frames at a slow run slide over the ground: the pace
            // is one of the two there, changing at the middle of the band. The 3D view's body blends the two gaits,
            // so it takes any pace.
            if (!PortFrame3D::TppActive())
            {
                t = t < 0.5f ? 0.0f : 1.0f;
            }
            const f32 walk = static_cast<f32>(sBaseWalk) / static_cast<f32>(sBaseRun);
            pace = walk + (1.0f - walk) * (t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t));
        }
    }
    else
    {
        sSprinting = false;
        if (walks && !jumping && onFoot && sBaseRun > sBaseWalk && sBaseWalk > 0)
        {
            pace = static_cast<f32>(sBaseWalk) / static_cast<f32>(sBaseRun);
        }
    }
    pChar->mRunOrJumpSpeed.mValue = static_cast<s32>((static_cast<long long>(sBaseRun) * static_cast<long long>(scale * pace * 100.0f + 0.5f)) / 100);
    pPed->mWalkSpeed.mValue = static_cast<s32>((static_cast<long long>(sBaseWalk) * static_cast<long long>(scale * 100.0f + 0.5f)) / 100);
}

Fix16 JumpSpeed(Char* pChar, Fix16 velocity)
{
    Ped* pPed = NULL;
    if (!pChar || !IsLocalPlayerChar(pChar, &pPed) || IsNetworkGame() || !(sStep & kJumpAssistInput))
    {
        return velocity;
    }
    return Fix16(static_cast<s32>((static_cast<long long>(velocity.mValue) * 115) / 100), 0);
}

void Draw()
{
    if (!gGame_0x40 || !gGame_0x40->mLocalPlayer || !gViewCamera || IsNetworkGame() || PortSaves::Replaying())
    {
        return;
    }
    if (!PortSettings::Sprint() || !(sStamina < 0.999f || sBarHold > 0.0f))
    {
        return;
    }
    Ped* pPed = gGame_0x40->mLocalPlayer->mPlayerPed;
    if (!pPed || pPed->mCar)
    {
        return;
    }
    // reG2-3D (turn 843): bottom centre, in the layout's units as the HUD's own texts — 80 x 6 units, scaled by the
    // HUD scale, the same margin from the bottom edge as the radar; it stands above the brief's band (the dialog)
    // while one shows, as the radar does, so it fits the classic and the new HUD alike.
    const f32 scale = gViewCamera->mUiScale.ToFloat();
    const f32 kWidth = 80.0f, kHeight = 6.0f, kMargin = 6.0f;
    const f32 x0 = PortUiX(Fix16(320.0f - kWidth * 0.5f)).ToFloat();
    const f32 y0 = PortUiY(Fix16(PortMinimap::BriefBandTop() - kMargin - kHeight)).ToFloat();
    Fill(x0, y0, kWidth * scale, kHeight * scale, 0xFF000000 | 0x1A1A1A);
    const f32 stamina = sStamina < 0.0f ? 0.0f : (sStamina > 1.0f ? 1.0f : sStamina);
    const s32 colour = 0xFF000000 | (sLocked ? 0xB03030 : (stamina < 0.25f ? 0xD08020 : 0x40C040));
    Fill(x0 + scale, y0 + scale, (kWidth - 2.0f) * scale * stamina, (kHeight - 2.0f) * scale, colour);
    (void)sSprinting;
}

} // namespace PortPlayExtras
