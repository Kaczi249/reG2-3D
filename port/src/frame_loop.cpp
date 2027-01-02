#include "frame_loop.hpp"
#include "step_input.hpp"
#include "Car.hpp"
#include "Draw.hpp"
#include "ExplodingScore_100.hpp"
#include "Object_5C.hpp"
#include "Frontend.hpp"
#include "Game.hpp"
#include "Hud.hpp"
#include "Player.hpp"
#include "Ped.hpp"
#include "TextTable.hpp"
#include "hud_message_priority.hpp"
#include "interpolation.hpp"
// reG2-3D (#227): the zone lookup of the F9 info key
#include "map_0x370.hpp"
#include "net_hooks.hpp"
#include "rng.hpp"
#include "settings.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the WEAPON WHEEL's slow motion (port/src/weapon_wheel.cpp)
#include "weapon_wheel.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): MIXTAPE's headless test harness (port/src/mixtape.cpp)
#include "mixtape.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL's slow motion (port/src/radio_dial.cpp)
#include "radio_dial.hpp"
// reG2-3D (turn 986): the MOD MENU's keys (port/src/modmenu.cpp)
#include "modmenu.hpp"
#include "sprite.hpp"
#include "view.hpp"
// reG2-3D (turn 619): the shared effect particle layer (PortParticles).
#include "particles.hpp"
#include "weather.hpp"
#include "winmain.hpp"
// reG2-3D: the 3D view's CAMERA DISTANCE, for the in-game zoom keys (GitHub #214)
#include "../3D/options3d.hpp"
#include "../vr/vr_play.hpp"
#include <dinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#if defined(GTA2_PORT_SDL)
unsigned long long port_NowNs();
void port_DelayNs(unsigned long long ns);
void port_CountGameStep();
void port_SetGameFlip(bool gameFlip);
void port_PresentContent(unsigned long long gameNs);
unsigned long long port_SwapRefreshNs();
void port_PresentAgain();
// reG2-3D (GitHub #63): video_port.cpp
bool port_WindowOutOfSight();
void port_SleepNs(unsigned long long ns);
#if defined(__ANDROID__)
void port_PreferRefreshFor(unsigned limit); // reG2-3D: main.cpp
#endif
// reG2-3D (GitHub #214): the in-game zoom keys read the keyboard and stay out of the frontend.
bool port_DikHeld(DWORD dik);
bool port_FrontendActive();
bool port_MenuUsesMouse(); // the frontend or the pause menu
bool port_ChatTyping();
#else
namespace
{
unsigned long long port_NowNs()
{
    LARGE_INTEGER freq;
    LARGE_INTEGER now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    return static_cast<unsigned long long>(static_cast<f64>(now.QuadPart) * 1e9 / static_cast<f64>(freq.QuadPart));
}

void port_DelayNs(unsigned long long ns)
{
    if (ns >= 2000000)
    {
        Sleep(static_cast<DWORD>(ns / 1000000) - 1);
    }
}

void port_CountGameStep()
{
}

void port_SetGameFlip(bool)
{
}

void port_PresentContent(unsigned long long)
{
}

unsigned long long port_SwapRefreshNs()
{
    return 0;
}

void port_PresentAgain()
{
}

// reG2-3D: stand-ins for the build without SDL: no window to be hidden, and the wait it already has
bool port_WindowOutOfSight()
{
    return false;
}

void port_SleepNs(unsigned long long ns)
{
    port_DelayNs(ns);
}
} // namespace
#endif

namespace PortFrameLoop
{
namespace
{
// After a stall the game catches up this many steps before a frame is drawn; the rest of the backlog is dropped.
const u32 kMaxStepsPerDraw = 4;
// Nearer than this, the next step or frame is waited for by polling the message loop.
const unsigned long long kMinDelayNs = 200000;
// The longest wait while the netcode polls the network from the message loop (gPortIdleHook), so pings stay timed.
const unsigned long long kMaxIdleDelayNs = 1000000;

bool sStarted;
unsigned long long sLast;
unsigned long long sAccumulated;
unsigned long long sStepNs = 33000000;
u32 sStepsSinceDraw;
unsigned long long sNextDraw; // timer pacing
unsigned long long sLastPresent; // vsync pacing
unsigned long long sDrawDueNs; // when a draw came due that steps still to run were put before; 0: none
u32 sRepeatsLeft;
u32 sRefreshesPerFrame;
// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
// Whether the last swap waited for the screen. A window that is on screen with vsync on swaps at the next vblank,
// so the loop can give its next frame the half-refresh headroom below and let the swap do the pacing. A hidden or
// minimised window swaps at once: there the half refresh IS the pacing, and the loop drew two frames per refresh
// (~290 fps at a 144 Hz screen) and pinned the GPU and one core at 100 % with the window out of sight (turn 247).
// Every frame whose swap is measured to come back much sooner than a refresh period marks the swap as not waiting,
// and the loop then paces itself at one frame per refresh.
bool sSwapWaits = true;
unsigned long long sDrawReturnNs; // when the last kDraw was handed out; 0 none since
f32 sAlpha;
bool sInDraw;
u32 sDrawSteps;
u32 sMaxFps = 30;
// reG2-3D (GitHub #63): the limit in force: FRAME LIMIT, or less in a paused game and out of sight (UpdateLimit)
u32 sLimit = 30;

// GTA2_LOOP_TRACE=<file>: the player's position after each step, the drawn camera and player each frame.
// GTA2_LOOP_STATS=1: steps and frames per second on stderr.
FILE* spTrace;
bool sStats;
u32 sStepCount;
// Logic steps the world moved in (not paused), and whether the last one did.
u32 sWorldSteps;
bool sWorldMoved;
f32 sDrawnWorld; // DrawnWorldSeconds
u32 sStatsSteps;
u32 sStatsDraws;
unsigned long long sStatsStart;
// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
// REG2_3D_PROF=1: the port's own loop timed as well, in milliseconds per frame over 120 frames - the swap with the
// pacing wait before the frame, the game's drawing of the frame, the logic steps since the last draw, and how much
// of the frame is nobody's work but the wait between the two (idle). frame3d.cpp's [prof] line splits the 3D pass
// itself; the two together say which part of the frame the time is in.
bool sProfOn;
unsigned long long sProfStepNs;
unsigned long long sProfPresentNs;
unsigned long long sProfGameNs;
unsigned long long sProfFrameStart;
unsigned long long sProfTotalNs;
unsigned long long sProfStepStart;
unsigned long long sProfDrawStart;
int sProfFrames;
// Turn 910: the same four numbers for the current frame alone (and the wait in the loop below), so a single slow
// frame can be printed where it happened - the average over 120 frames hides a stutter.
unsigned long long sProfCurPresentNs;
unsigned long long sProfCurGameNs;
unsigned long long sProfCurWaitNs;
unsigned long long sProfCurStepNs;
int sProfCurSteps;
// SHOW FPS: the draws since sFpsStart, and sFps, their rate over the last half second.
u32 sFpsDraws;
unsigned long long sFpsStart;
u32 sFps;

bool Original()
{
    return sLimit == 30 && !PortVR::Running(); // reG2-3D (PLAN-VR): the headset wants its every frame
}

// reG2-3D (GitHub #63): nothing moves in a paused game but the menu, which steps 30 times a second: 60 frames a second
// are enough for it on a desktop, a frame for each step on a phone. The same 30 where nobody sees the window (a network
// game runs on there; a game of one's own stops altogether when minimised, winmain.cpp).
void UpdateLimit()
{
    u32 cap = 0;
    if (gGame_0x40 && gGame_0x40->IsPaused())
    {
        cap = PortSettings::PhoneRules() ? 30 : 60;
    }
    if (port_WindowOutOfSight())
    {
        cap = 30;
    }
    sLimit = cap && (!sMaxFps || sMaxFps > cap) ? cap : sMaxFps;
}

// reG2-3D: the refresh period the swap waits for. REG2_3D_REFRESHHZ=<hz> pretends another screen for a hidden test run,
// whose swaps wait for none.
unsigned long long RefreshNs()
{
    static const f64 sTestHz = []
    {
        const char* pHz = getenv("REG2_3D_REFRESHHZ");
        return pHz ? atof(pHz) : 0.0;
    }();
    const unsigned long long refreshNs = port_SwapRefreshNs();
    return refreshNs && sTestHz > 0.0 ? static_cast<unsigned long long>(1e9 / sTestHz + 0.5) : refreshNs;
}

// The frame limit as a whole number of refreshes: the nearest one, at least 1.
u32 RefreshesPerFrame(unsigned long long refreshNs)
{
    // reG2-3D: the limit in force (a phone's pause menu and a hidden window have their own), not the option's
    const u32 n = sLimit ? static_cast<u32>(1e9 / sLimit / refreshNs + 0.5) : 1;
    return n ? n : 1;
}

// reG2-3D (GitHub #63): a phone does not present the last frame again on the refreshes in between: its screen goes on
// showing it, and each of those presents is a full-screen copy and a swap at the screen's 120 Hz.
bool SkipsRepeats(u32 refreshesPerFrame)
{
    return refreshesPerFrame > 1 && PortSettings::PhoneRules();
}

// When the next present is due with vsync.
unsigned long long PresentDue(unsigned long long refreshNs)
{
    const u32 n = RefreshesPerFrame(refreshNs);
    if (SkipsRepeats(n))
    {
        return sLastPresent + n * refreshNs;
    }
    // A waiting swap paces the frames itself; the headroom is only there for the frame to still reach the next
    // vblank. Without that wait the loop paces on its own: one drawn frame per refresh period.
    return sLastPresent + (sSwapWaits ? refreshNs / 2 : refreshNs);
}

Sprite* PlayerSprite(const Player* pPlayer)
{
    Ped* pPed = pPlayer ? pPlayer->mPlayerPed : NULL;
    return pPed && (pPed->mCar || pPed->mGameObject) ? pPed->GetSprite() : NULL;
}

void Trace(char kind)
{
    if (!spTrace)
    {
        return;
    }
    const Sprite* pSprite = PlayerSprite(gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL);
    const Camera* pCamera = gGame_0x40 && gGame_0x40->mDrawPlayer ? &gGame_0x40->mDrawPlayer->mViewCamera : NULL;
    fprintf(spTrace, "%c %u %.4f cam %d %d %d player %d %d %d %d", kind, sStepCount, kind == 'D' ? sAlpha : 1.0f,
            pCamera ? pCamera->mCurPos.mX.mValue : 0, pCamera ? pCamera->mCurPos.mY.mValue : 0,
            pCamera ? pCamera->mCurPos.mZ.mValue : 0, pSprite ? pSprite->mXy.x.mValue : 0,
            pSprite ? pSprite->mXy.y.mValue : 0, pSprite ? pSprite->mZpos.mValue : 0,
            pSprite ? pSprite->mRotation.rValue : 0);
    // A network game's other players, by slot.
    for (s32 i = 0; gGame_0x40 && bStartNetworkGame && i < MAX_PLAYERS; i++)
    {
        const Player* pPlayer = gGame_0x40->GetPlayer(static_cast<u8>(i));
        const Sprite* pOther = pPlayer != gGame_0x40->mLocalPlayer ? PlayerSprite(pPlayer) : NULL;
        if (pOther)
        {
            fprintf(spTrace, " p%d %d %d %d %d", i, pOther->mXy.x.mValue, pOther->mXy.y.mValue, pOther->mZpos.mValue,
                    pOther->mRotation.rValue);
        }
    }
    // The local player's place its name and markers are drawn at (Ped::mCam) against its sprite, the exploding scores'
    // size, and how far a car's attached objects are drawn off where its drawn place puts them (blocks)
    Ped* pPed = gGame_0x40 && gGame_0x40->mLocalPlayer ? gGame_0x40->mLocalPlayer->mPlayerPed : NULL;
    if (pSprite && pPed)
    {
        fprintf(spTrace, " pedcam %d %d", pPed->mCam.x.mValue - pSprite->mXy.x.mValue, pPed->mCam.y.mValue - pSprite->mXy.y.mValue);
    }
    for (ExplodingScore* pScore = gExplodingScorePool ? gExplodingScorePool->mPool.GetFirstUsed() : NULL; pScore; pScore = pScore->mpNext)
    {
        const f32 back = kind == 'D' && pScore->mExplodeCounter <= -2 ? StepNotElapsed() : 0.0f;
        fprintf(spTrace, " score %.3f", pScore->mExplodeCounter < 0 ? -pScore->mExplodeCounter - back : 1.0f);
    }
    // On cars, then on peds (their fire)
    f32 attachedOff = 0;
    f32 pedAttachedOff = 0;
    for (s32 k = 0; gSpritePool && k < static_cast<s32>(sizeof(gSpritePool->mPool.mPool) / sizeof(gSpritePool->mPool.mPool[0])); k++)
    {
        const Sprite* pOwner = &gSpritePool->mPool.mPool[k];
        const Car* pCar = pOwner->mInstanceId ? pOwner->AsCar() : NULL;
        const Char* pChar = pOwner->mInstanceId ? pOwner->AsCharB4() : NULL;
        if (pCar && pCar->mCarSprite != pOwner)
        {
            continue;
        }
        if (pCar && kind == 'D' && !PortInterp::Steered(pOwner))
        {
            continue; // a train's carriage turning a corner: its lights stay put
        }
        for (AttachedSprite* a = pCar ? pCar->mAttachments.mP18 : pChar ? pChar->mObj2c.mP18 : NULL; a; a = a->mpNext)
        {
            if (!a->mpSprite || !a->mpSprite->AsObject2C())
            {
                continue;
            }
            Fix16 x = pOwner->mXy.x, y = pOwner->mXy.y;
            if (a->mOffsetX != Fix16(0) || a->mOffsetY != Fix16(0))
            {
                x = a->mOffsetX;
                y = a->mOffsetY;
                Ang16 rot = pOwner->mRotation;
                Ang16::RotateVector(x, y, rot);
                x += pOwner->mXy.x;
                y += pOwner->mXy.y;
            }
            const f32 dx = (a->mpSprite->mXy.x.mValue - x.mValue) / 16384.0f, dy = (a->mpSprite->mXy.y.mValue - y.mValue) / 16384.0f;
            f32& worst = pCar ? attachedOff : pedAttachedOff;
            worst = dx * dx + dy * dy > worst ? dx * dx + dy * dy : worst;
        }
    }
    fprintf(spTrace, " attached %.4f %.4f", attachedOff > 0 ? sqrtf(attachedOff) : 0.0f, pedAttachedOff > 0 ? sqrtf(pedAttachedOff) : 0.0f);
    if (kind == 'D')
    {
        u32 off;
        f32 worst;
        PortInterp::ObjectCounts(&off, &worst);
        fprintf(spTrace, " objs %u %.3f", off, worst);
    }
    // Each burning car's flames: the car's sprite, then each flame's sprite and its place on the car
    for (Car* pCar = gCar_BC_Pool ? gCar_BC_Pool->mPool.mpPrev : NULL; pCar; pCar = pCar->mpNext)
    {
        bool any = false;
        for (AttachedSprite* a = pCar->mCarSprite ? pCar->mAttachments.mP18 : NULL; a; a = a->mpNext)
        {
            Object* pObject = a->mpSprite ? a->mpSprite->AsObject2C() : NULL;
            if (pObject && pObject->IsFlameObject())
            {
                if (!any)
                {
                    fprintf(spTrace, " flames %d", pCar->mCarSprite->mInstanceId);
                    any = true;
                }
                fprintf(spTrace, " %d@%.2f,%.2f", a->mpSprite->mInstanceId, a->mOffsetX.mValue / 16384.0f, a->mOffsetY.mValue / 16384.0f);
            }
        }
    }
    fprintf(spTrace, " ns %llu tick %u\n", port_NowNs(), gpRng ? static_cast<u32>(gpRng->get_cur_rng()) : 0);
}

// Whether a new frame is due now, by the pacing Next uses.
bool DrawDue(unsigned long long now)
{
    if (Original())
    {
        return false;
    }
    const unsigned long long refreshNs = RefreshNs();
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    if (!refreshNs)
    {
        return now >= sNextDraw;
    }
    return !sRepeatsLeft && now >= PresentDue(refreshNs);
}

// Where a draw now sits between the last two steps. One that came due while steps ran shows the moment it came due:
// otherwise the steps' time, a network rollback's few milliseconds, would put it that far ahead of the frames around it.
f32 AlphaNow(unsigned long long now)
{
    const unsigned long long late = sDrawDueNs ? now - sDrawDueNs : 0;
    sDrawDueNs = 0;
    return sAccumulated > late ? static_cast<f32>(static_cast<f64>(sAccumulated - late) / sStepNs) : 0.0f;
}

void Stats(unsigned long long now)
{
    if (!sStats)
    {
        return;
    }
    if (!sStatsStart)
    {
        sStatsStart = now;
        return;
    }
    const f64 seconds = (now - sStatsStart) / 1e9;
    if (seconds >= 5.0)
    {
        u32 moved;
        u32 jumped;
        u32 snapped;
        PortInterp::TakeCounts(&moved, &jumped, &snapped);
        fprintf(stderr, "loop: %.2f steps/s, %.1f frames/s (frame limit %u, %u refreshes per frame), sprites per frame: %.1f in between, %.2f jumped, %.2f snapped round\n",
                sStatsSteps / seconds, sStatsDraws / seconds, sLimit, sRefreshesPerFrame, moved / (f64)(sStatsDraws ? sStatsDraws : 1), // reG2-3D: the limit in force
                jumped / (f64)(sStatsDraws ? sStatsDraws : 1), snapped / (f64)(sStatsDraws ? sStatsDraws : 1));
        sStatsStart = now;
        sStatsSteps = 0;
        sStatsDraws = 0;
    }
}
} // namespace

void ApplySettings()
{
    sMaxFps = static_cast<u32>(PortSettings::MaxFps());
#if defined(__EMSCRIPTEN__)
    // The page's ?fps=N (web/site/app.js): the frame limit for this session, to compare frame rates.
    if (const char* pFps = getenv("GTA2_MAX_FPS"))
    {
        sMaxFps = static_cast<u32>(atoi(pFps));
    }
#endif
    static bool sInit;
    if (!sInit)
    {
        sInit = true;
        const char* pTrace = getenv("GTA2_LOOP_TRACE");
        spTrace = pTrace && *pTrace ? fopen(pTrace, "w") : NULL;
        sStats = getenv("GTA2_LOOP_STATS") != NULL;
        // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
        sProfOn = getenv("REG2_3D_PROF") != NULL;
        // Otherwise only the frontend's options menu hands them to the renderer, and skip_frontend never builds it.
        PortSettings::ApplyRenderOptions();
    }
    UpdateLimit(); // reG2-3D
#if defined(__ANDROID__)
    // reG2-3D: the setting, not the limit in force: a pause does not switch the screen
    port_PreferRefreshFor(sMaxFps);
#endif
}

void Reset()
{
    sStarted = false;
    sFpsStart = 0;
    sFps = 0;
    sAccumulated = 0;
    sStepsSinceDraw = 0;
    sRepeatsLeft = 0;
    sDrawDueNs = 0;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    sSwapWaits = true;
    sDrawReturnNs = 0;
    PortInterp::Clear();
    ApplySettings();
}

Action Next(s32 stepUs, bool forceStep, bool noDraw)
{
    const unsigned long long now = port_NowNs();
    if (!sStarted)
    {
        sStarted = true;
        sLast = now;
        sNextDraw = now;
    }
    sAccumulated += now - sLast;
    sLast = now;
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the WEAPON WHEEL and the RADIO DIAL run a single-player game at a
    // quarter of the speed (port/src/weapon_wheel.cpp, port/src/radio_dial.cpp)
    sStepNs = static_cast<unsigned long long>(PortRadioDial::StepUs(PortWeaponWheel::StepUs(stepUs))) * 1000;
    Stats(now);
    UpdateLimit(); // reG2-3D

    if (forceStep || noDraw)
    {
        sAccumulated = 0;
        return kStep;
    }
    if (sAccumulated >= sStepNs)
    {
        if (sStepsSinceDraw < kMaxStepsPerDraw)
        {
            if (!sDrawDueNs && DrawDue(now))
            {
                sDrawDueNs = now;
            }
            sAccumulated -= sStepNs;
            return kStep;
        }
        sAccumulated %= sStepNs;
    }

    unsigned long long wake = now + (sStepNs - sAccumulated);
    // reG2-3D: through RefreshNs, for a hidden test run's pretended screen
    // reG2-3D (PLAN-VR): the headset paces the frames (xrWaitFrame), not the window's screen
    const unsigned long long refreshNs = Original() || PortVR::Running() ? 0 : RefreshNs();
    sRefreshesPerFrame = refreshNs ? RefreshesPerFrame(refreshNs) : 0;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    if (sDrawReturnNs && refreshNs)
    {
        // A swap that waited for the screen takes about a refresh period; one that came back sooner did not wait.
        sSwapWaits = (now - sDrawReturnNs) * 4 >= refreshNs * 3;
        sDrawReturnNs = 0;
    }
    if (Original())
    {
        if (sStepsSinceDraw)
        {
            sAlpha = 1.0f;
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            sDrawReturnNs = now;
            return kDraw;
        }
    }
    else if (refreshNs)
    {
        // Vsync: present on every refresh, since the swap waits for it, so frames follow the screen's clock.
        // A new frame every sRefreshesPerFrame, the last one again in between.
        // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
        const bool skips = SkipsRepeats(sRefreshesPerFrame);
        const unsigned long long due = PresentDue(refreshNs);
        if (now >= due)
        {
            // reG2-3D: a repeated frame costs a phone as much as a new one.
            // The loop paces itself where the repeats are skipped: from when the frame was due, so that the rate holds.
            sLastPresent = skips && now - due < refreshNs ? due : now;
            if (skips)
            {
                sRepeatsLeft = 0;
            }
            if (sRepeatsLeft)
            {
                sRepeatsLeft--;
                port_PresentAgain();
                return kIdle;
            }
            // reG2-3D: none where they are skipped
            sRepeatsLeft = skips ? 0 : sRefreshesPerFrame - 1;
            sAlpha = AlphaNow(now);
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            sDrawReturnNs = now;
            return kDraw;
        }
        if (due < wake)
        {
            wake = due;
        }
    }
    else
    {
        // No vsync, or no known refresh rate: a timer at the frame limit.
        if (now >= sNextDraw)
        {
            const unsigned long long interval = sMaxFps && !PortVR::Running() ? 1000000000ull / sMaxFps : 0;
            sNextDraw = now - sNextDraw > interval ? now + interval : sNextDraw + interval;
            sAlpha = AlphaNow(now);
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            sDrawReturnNs = now;
            return kDraw;
        }
        if (sNextDraw < wake)
        {
            wake = sNextDraw;
        }
    }
    if (wake > now + kMinDelayNs)
    {
        const unsigned long long delay = wake - now - kMinDelayNs / 2;
        // reG2-3D (turn 910): the loop's own pacing sleep, timed for the per-frame spike line in ProfFrame below.
        const unsigned long long waitStart = sProfOn ? port_NowNs() : 0;
        const unsigned long long sleepNs = gPortIdleHook && delay > kMaxIdleDelayNs ? kMaxIdleDelayNs : delay;
        if (PortSettings::PhoneRules()) // reG2-3D (GitHub #63)
        {
            port_SleepNs(sleepNs);
        }
        else
        {
            port_DelayNs(sleepNs);
        }
        if (sProfOn)
        {
            sProfCurWaitNs += port_NowNs() - waitStart;
        }
    }
    return kIdle;
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code

void ProfFrame()
{
    static int sProfFrameNo;
    const unsigned long long now = port_NowNs();
    const unsigned long long frameNs = sProfFrameStart ? now - sProfFrameStart : 0;
    sProfFrameNo++;
    if (sProfFrameStart)
    {
        sProfTotalNs += frameNs;
    }
    sProfFrameStart = now;
    // Turn 910: a frame that ran past a 144 Hz refresh (6.94 ms) is a stutter to the player; print where its time
    // went. The wait is the loop's own pacing sleep, the rest of the difference is the message pump and the swap.
    if (sProfOn && frameNs > 9000000ull)
    {
        const double ms = static_cast<double>(frameNs) * 1e-6;
        const double presentMs = static_cast<double>(sProfCurPresentNs) * 1e-6;
        const double gameMs = static_cast<double>(sProfCurGameNs) * 1e-6;
        const double stepsMs = static_cast<double>(sProfCurStepNs) * 1e-6;
        const double waitMs = static_cast<double>(sProfCurWaitNs) * 1e-6;
        fprintf(stderr,
                "[loop-spike] frame %d period %.2f ms = draw %.2f (present %.2f + game %.2f) + steps %d %.2f + wait "
                "%.2f + other %.2f\n",
                sProfFrameNo, ms, presentMs + gameMs, presentMs, gameMs, sProfCurSteps, stepsMs, waitMs,
                ms - (presentMs + gameMs) - stepsMs - waitMs);
    }
    sProfCurPresentNs = 0;
    sProfCurGameNs = 0;
    sProfCurWaitNs = 0;
    sProfCurStepNs = 0;
    sProfCurSteps = 0;
    if (++sProfFrames < 120)
    {
        return;
    }
    const double n = static_cast<double>(sProfFrames);
    fprintf(stderr, "[prof-loop] frame %.2f ms = swap/wait %.2f + game draw %.2f + logic %.2f\n",
            static_cast<double>(sProfTotalNs) * 1e-6 / n, static_cast<double>(sProfPresentNs) * 1e-6 / n,
            static_cast<double>(sProfGameNs) * 1e-6 / n, static_cast<double>(sProfStepNs) * 1e-6 / n);
    sProfFrames = 0;
    sProfTotalNs = 0;
    sProfStepNs = 0;
    sProfPresentNs = 0;
    sProfGameNs = 0;
}

void BeforeStep()
{
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    if (sProfOn)
    {
        sProfStepStart = port_NowNs();
    }
    PortInterp::Snapshot();
}

// reG2-3D: GitHub #214 — + and - zoom the camera in game without the pause menu: the OPTIONS ZOOM step in the
// top-down view, the 3D view's CAMERA DISTANCE (10 % steps) behind the player; repeats while one is held. Not in a
// paused game, the frontend or a text field, nor behind the pause menu, whose map zooms with the same keys: a network
// game runs on there.
void ZoomKeys()
{
    if (!gGame_0x40 || !gGame_0x40->mLocalPlayer || gGame_0x40->IsPaused() || port_MenuUsesMouse() || port_ChatTyping())
    {
        return;
    }
    static bool sIn, sOut;
    static u32 sRepeat;
    const bool in = port_DikHeld(DIK_EQUALS) || port_DikHeld(DIK_ADD); // '='/'+' and the keypad's +
    const bool out = port_DikHeld(DIK_MINUS) || port_DikHeld(DIK_SUBTRACT);
    if (in == out)
    {
        sIn = in;
        sOut = out;
        sRepeat = 0;
        return;
    }
    const bool pressed = (in && !sIn) || (out && !sOut);
    sIn = in;
    sOut = out;
    if (!pressed && ++sRepeat < 9) // reG2-3D: one step every 0.3 s while held
    {
        return;
    }
    sRepeat = 0;
    if (PortOptions3D::View3DEnabled())
    {
        PortSettings::Change(PortSettings::kCamDistance, in ? 10 : -10);
    }
    else
    {
        PortSettings::Change(PortSettings::kZoom, in ? 1 : -1);
    }
}

// reG2-3D: GitHub #227 — F9 shows where the player is (the zone's own name banner) and, in a car, its name.
void InfoKey()
{
    if (!gGame_0x40 || !gGame_0x40->mLocalPlayer || gGame_0x40->IsPaused() || port_FrontendActive())
    {
        return;
    }
    static bool sWas;
    const bool down = port_DikHeld(DIK_F9);
    const bool pressed = down && !sWas;
    sWas = down;
    if (!pressed || !gHud_2B00 || !gMap_0x370)
    {
        return;
    }
    Player* pPlayer = gGame_0x40->mLocalPlayer;
    u8 x, y, z;
    pPlayer->GetPosU8(x, y, z);
    gmp_map_zone* pZone = gMap_0x370->GetZoneAtPosOfType(x, y, Navigation_1);
    gmp_map_zone* pLocal = gMap_0x370->GetZoneAtPosOfType(x, y, Local_Navigation_15);
    if (pZone || pLocal)
    {
        gHud_2B00->mZoneName.ShowZoneName(pZone, pLocal);
    }
    Ped* pPed = pPlayer->mPlayerPed;
    if (pPed && pPed->mCar)
    {
        gHud_2B00->ShowCarName(pPed->mCar->GetCarStr());
    }
}

void AfterStep()
{
    PortStepInput::Leave(); // reG2-3D: a replay's recorded view and aim were the step's
    ZoomKeys(); // reG2-3D (GitHub #214)
    InfoKey();  // reG2-3D (GitHub #227)
    // reG2-3D (turn 986): the MOD MENU's keys and toggles (port/src/modmenu.cpp)
    PortModMenu::AfterStep();
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    if (sProfOn && sProfStepStart)
    {
        const unsigned long long stepNs = port_NowNs() - sProfStepStart;
        sProfStepNs += stepNs;
        sProfCurStepNs += stepNs;
        sProfCurSteps++;
        sProfStepStart = 0;
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): MIXTAPE's headless test harness (port/src/mixtape.cpp)
    PortMixtape::TestStep();
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL's headless test harness (port/src/radio_dial.cpp)
    PortRadioDial::TestStep();
    // GTA2_TEST_SCORE=<step>,...: an exploding score over the local player at those steps (the trace's test)
    static const char* sTestScore = getenv("GTA2_TEST_SCORE");
    for (const char* p = sTestScore; p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : "")
    {
        Ped* pPed = gGame_0x40 && gGame_0x40->mLocalPlayer ? gGame_0x40->mLocalPlayer->mPlayerPed : NULL;
        if (pPed && gExplodingScorePool && static_cast<u32>(atoi(p)) == sStepCount)
        {
            gExplodingScorePool->PushScore(pPed->mCam.x, pPed->mCam.y, pPed->mCam.z, 1000);
        }
    }
    // GTA2_TEST_TEXT=<step>:<kind>:<key>,...: the text table's key at those steps (the languages' test), as a brief (b),
    // the big centred message (m), a car name (c), a zone name (z), a pickup's (p, key cNN) or the kill feed (k, key
    // mpkill1 to mpkill5, with sample names)
    static const char* sTestText = getenv("GTA2_TEST_TEXT");
    for (const char* p = sTestText; p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : "")
    {
        char kind = 0, key[16] = "";
        if (!gHud_2B00 || !gText_0x14 || sscanf(p, "%*u:%c:%15[^,]", &kind, key) != 2 || static_cast<u32>(atoi(p)) != sStepCount)
        {
            continue;
        }
        static wchar_t sText[256];
        const wchar_t* pText = gText_0x14->Find(key);
        switch (kind)
        {
            case 'b':
                gHud_2B00->mBrief.SetHudBrief(1, key);
                break;
            case 'c':
                gHud_2B00->ShowCarName(pText);
                break;
            case 'z':
                wcsncpy(gHud_2B00->mZoneName.mWstr, pText, 64);
                gText_0x14->StrToUpper(gHud_2B00->mZoneName.mWstr);
                gHud_2B00->mZoneName.mTimer = 90;
                gHud_2B00->mZoneName.CalcTextWidth();
                gHud_2B00->mZoneName.mAlphaFlag = 1;
                gHud_2B00->mZoneName.mTransparency = 0;
                break;
            case 'p':
                gHud_2B00->mPickupText.ShowPickupText(static_cast<u8>(atoi(key + 1)));
                break;
            case 'k':
                // AnnounceKill's lines
                if (key[6] == '1')
                {
                    swprintf(sText, L"%s", pText);
                }
                else if (key[6] == '2')
                {
                    swprintf(sText, L"%s %s", pText, L"ROOSTER");
                }
                else if (key[6] == '4')
                {
                    swprintf(sText, L"%s %s %s", L"ROOSTER", pText, L"GECKO");
                }
                else
                {
                    swprintf(sText, L"%s %s", L"ROOSTER", pText);
                }
                gHud_2B00->mMpMessage.ShowText(sText);
                break;
            default:
                gHud_2B00->mMessage.ShowMessage(pText, hud_message_priority::important_3);
                break;
        }
    }
    sStepsSinceDraw++;
    sStepCount++;
    sWorldMoved = !gGame_0x40 || !gGame_0x40->IsPaused();
    sWorldSteps += sWorldMoved ? 1 : 0;
    sStatsSteps++;
    port_CountGameStep();
    Trace('S');
}

void BeginDraw()
{
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    // reG2-3D (turn 619): a new frame's shared effect particle list (PortParticles, particles.hpp).
    PortParticles::BeginFrame();
    PortWeather::HoldSounds(); // reG2-3D (turn 1162)
    if (sProfOn)
    {
        sProfDrawStart = port_NowNs();
    }
    sInDraw = true;
    sDrawnWorld = static_cast<f32>(WorldSeconds());
    sDrawSteps = sStepsSinceDraw;
    if (!Original())
    {
        PortInterp::Apply(sAlpha);
    }
    else
    {
        PortInterp::ApplySlidesOnly(sAlpha);
    }
    Trace('D');
    port_PresentContent(static_cast<unsigned long long>((sStepCount + static_cast<f64>(sAlpha)) * sStepNs));
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    if (sProfOn)
    {
        const unsigned long long now = port_NowNs();
        sProfCurPresentNs = now - sProfDrawStart;
        sProfPresentNs += sProfCurPresentNs;
        sProfDrawStart = now;
    }
    PortView::BeginDraw();
    port_SetGameFlip(true);
}

void EndDraw()
{
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    if (sProfOn)
    {
        const unsigned long long now = port_NowNs();
        sProfCurGameNs = now - sProfDrawStart;
        sProfGameNs += sProfCurGameNs;
        ProfFrame();
    }
    port_SetGameFlip(false);
    PortInterp::Restore();
    sStepsSinceDraw = 0;
    sInDraw = false;
    sStatsDraws++;
    sFpsDraws++;
    const unsigned long long now = port_NowNs();
    if (now - sFpsStart >= 500000000ull)
    {
        sFps = sFpsStart ? static_cast<u32>(sFpsDraws * 1e9 / (now - sFpsStart) + 0.5) : 0;
        sFpsStart = now;
        sFpsDraws = 0;
    }
}

void DrawFps()
{
    if (!sFps || !PortSettings::ShowFps())
    {
        return;
    }
    wchar_t text[32];
    PortSettings::Format(text, GTA2_COUNTOF(text), PortSettings::Translate(L"%u FPS"), sFps);
    // Clear of the briefs along the bottom and under the weapon, the power-ups and their number on the right.
    DrawStringScaled(text, Fix16(636 - Frontend::GetMaxTextWidth(text, gDebugFont)), Fix16(152), gDebugFont);
}

u32 StepsBeforeDraw()
{
    return sInDraw ? sDrawSteps : 1;
}

u32 StepCount()
{
    return sStepCount;
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
u32 Fps()
{
    return sFps;
}

u32 FrameLimit()
{
    return sLimit;
}

f32 DrawAlpha()
{
    return sInDraw && !Original() ? sAlpha : 1.0f;
}

f32 StepNotElapsed()
{
    return 1.0f - DrawAlpha();
}

f64 WorldSeconds()
{
    return (sWorldSteps + static_cast<f64>(sWorldMoved ? DrawAlpha() : 1.0f)) * 0.033;
}

f32 DrawnWorldSeconds()
{
    return sDrawnWorld;
}
} // namespace PortFrameLoop
