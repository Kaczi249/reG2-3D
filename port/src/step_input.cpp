// What a player does in a step, for a replay (step_input.hpp).
#include "step_input.hpp"

#include "../3D/frame3d.hpp"
#include "Car.hpp"
#include "Char_Pool.hpp"
#include "Game.hpp"
#include "InputRecorder_67F8B0.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "debug.hpp"
#include "crt_stubs.hpp"
#include "file.hpp"

#include "playextras.hpp"
#include "rng.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include "twin_stick.hpp"
#include "view.hpp"
#include "winmain.hpp"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#if defined(GTA2_PORT_SDL)
// compat/src/pad.cpp, mouse.cpp
bool port_TwinStickInput(float* pMoveX, float* pMoveY, float* pAimX, float* pAimY);
void port_PadVehicleInput(float* pForward, float* pBackward, float* pSteer);
void port_MousePos(float* pX, float* pY);
bool port_LookFurther();
bool port_PadMode();
#endif

namespace PortStepInput
{
namespace
{
const char kFile[] = "test\\replay.step";
const char kMagic[8] = {'r', 'e', 'G', '2', 's', 't', 'e', 'p'};
const u32 kVersion = 1;
const u32 kWords = sizeof(Step) / sizeof(u32);
const u32 kFlushSteps = 30;
static_assert(sizeof(Step) % sizeof(u32) == 0 && kWords < 64, "a step's changed words are the bits of a 64-bit mask");

struct Kept
{
    s32 mTick; // gpRng's: the game's steps, which stand still in a pause
    Step mStep;
};

std::vector<Kept> sSteps; // of this game, played or recorded
size_t sNext; // a replay: the step to play next; a recording: the first one not written
bool sLoaded; // a replay plays from sSteps
bool sFile; // a file is being written
bool sIn; // inside a replay's step
Step sNow; // it

// A step in the file: the steps since the last one (0: the next), a bit for every word that changed, and those words.
void Put(std::vector<u8>& out, const Kept& was, const Kept& now)
{
    const auto put = [&out](const void* p, size_t size) {
        const u8* pBytes = static_cast<const u8*>(p);
        out.insert(out.end(), pBytes, pBytes + size);
    };
    u32 a[kWords], b[kWords];
    memcpy(a, &was.mStep, sizeof(a));
    memcpy(b, &now.mStep, sizeof(b));
    const s32 gap = now.mTick - was.mTick - 1;
    unsigned long long changed = gap ? 1ull << 63 : 0;
    for (u32 i = 0; i < kWords; i++)
    {
        changed |= a[i] != b[i] ? 1ull << i : 0;
    }
    put(&changed, sizeof(changed));
    if (gap)
    {
        put(&gap, sizeof(gap));
    }
    for (u32 i = 0; i < kWords; i++)
    {
        if (a[i] != b[i])
        {
            put(&b[i], sizeof(u32));
        }
    }
}

void Read(const std::vector<u8>& in)
{
    size_t at = 0;
    const auto take = [&in, &at](void* p, size_t size) {
        if (at + size > in.size())
        {
            return false;
        }
        memcpy(p, &in[at], size);
        at += size;
        return true;
    };
    Kept now = {};
    now.mTick = -1;
    unsigned long long changed = 0;
    while (take(&changed, sizeof(changed)))
    {
        s32 gap = 0;
        if (changed >> 63 && !take(&gap, sizeof(gap)))
        {
            return;
        }
        u32 words[kWords];
        memcpy(words, &now.mStep, sizeof(words));
        for (u32 i = 0; i < kWords; i++)
        {
            if (changed >> i & 1 && !take(&words[i], sizeof(u32)))
            {
                return; // cut off in the middle of a step: the ones before it play
            }
        }
        memcpy(&now.mStep, words, sizeof(words));
        now.mTick += gap + 1;
        sSteps.push_back(now);
    }
}

void Write(size_t end)
{
    if (!sFile || sNext >= end)
    {
        return;
    }
    std::vector<u8> out;
    for (; sNext < end; sNext++)
    {
        Kept none = {};
        none.mTick = -1;
        Put(out, sNext ? sSteps[sNext - 1] : none, sSteps[sNext]);
    }
    size_t size = out.size();
    File::AppendBufferToFile(kFile, out.data(), &size);
}

f32 ToF(Fix16 v)
{
    return v.mValue / 16384.0f;
}

Step Sample(Player* pPlayer, u32 word)
{
    Step s = {};
    s.mWord = word;
    s.mExtras = PortPlayExtras::Step();
    s.mWeapon = pPlayer->mCurrWeaponIdx;
#if defined(GTA2_PORT_SDL)
    PortSettings::CameraOptions(&s.mZoom, &s.mCarZoom, &s.mCarCamera);
    const auto flag = [&s](u32 bit, bool on) { s.mFlags |= on ? bit : 0; };
    flag(kTwinStick, PortSettings::TwinStick());
    flag(kHybrid, PortSettings::Hybrid());
    flag(kAimCamera, PortSettings::AimCamera());
    flag(kMouseAim, PortSettings::MouseAim());
    flag(kShot3D, PortSettings::Shot3D());
    flag(kBulletMagnet, PortSettings::BulletMagnet());
    flag(kAimedShots, PortSettings::AimedShots());
    flag(kAnalogWalk, PortSettings::AnalogWalk());
    flag(kKeepBodies, PortSettings::KeepBodies());
    flag(kMouse, port_TwinStickInput(&s.mMove[0], &s.mMove[1], &s.mAim[0], &s.mAim[1]));
    flag(kMouseStill, PortTwinStick::MouseStill());
    flag(kLookFurther, port_LookFurther());
    flag(kPadMode, port_PadMode());
    flag(kTouchAim, PortTwinStick::TouchAim());
    port_PadVehicleInput(&s.mPedals[0], &s.mPedals[1], &s.mPedals[2]);
    PortFrame3D::StepView view;
    PortFrame3D::GetStepView(&view);
    flag(kView3D, view.mOn);
    // In the 3D view too: AIM CAMERA leads the game's own camera by them, and with it the box round the player.
    PortView::GetProjection(s.mProjection);
    if (!view.mOn || (s.mFlags & kMouse))
    {
        port_MousePos(&s.mMouse[0], &s.mMouse[1]);
    }
    if (!view.mOn)
    {
        return s;
    }
    flag(kAiming, view.mAiming);
    flag(kLoose, view.mLoose);
    flag(kFocus, view.mFocusValid);
    s.mYaw = view.mYaw;
    s.mPitch = view.mPitch;
    s.mSlope = view.mSlope;
    s.mReach = view.mReach;
    if (view.mPointValid)
    {
        s.mFlags |= kPoint;
        memcpy(s.mPoint, view.mPoint, sizeof(s.mPoint));
        s.mPointZ = view.mPointZ;
        s.mPointYaw = view.mPointYaw;
    }
    if (view.mLockPed)
    {
        s.mLockPed = view.mLockPed;
        memcpy(s.mLock, view.mLock, sizeof(s.mLock));
    }
    memcpy(s.mFocus, view.mFocus, sizeof(s.mFocus));
    if (view.mMuzzleValid)
    {
        s.mFlags |= kMuzzle;
        memcpy(s.mMuzzle, view.mMuzzle, sizeof(s.mMuzzle));
    }
#endif
    return s;
}

// The step's devices and view, until Leave.
void Enter(Player* pPlayer)
{
    sIn = true;
    PortPlayExtras::SetStep(sNow.mExtras);
    if (pPlayer->mCurrWeaponIdx != sNow.mWeapon && sNow.mWeapon < GTA2_COUNTOF(pPlayer->mWeapons) &&
        (sNow.mWeapon < 0 || pPlayer->mWeapons[sNow.mWeapon]))
    {
        pPlayer->mCurrWeaponIdx = static_cast<s16>(sNow.mWeapon); // the WEAPON WHEEL sets it between two steps
    }
#if defined(GTA2_PORT_SDL)
    PortFrame3D::StepView view = {};
    view.mOn = (sNow.mFlags & kView3D) != 0;
    view.mAiming = (sNow.mFlags & kAiming) != 0;
    view.mLoose = (sNow.mFlags & kLoose) != 0;
    view.mFocusValid = (sNow.mFlags & kFocus) != 0;
    view.mPointValid = (sNow.mFlags & kPoint) != 0;
    view.mMuzzleValid = (sNow.mFlags & kMuzzle) != 0;
    view.mYaw = sNow.mYaw;
    view.mPitch = sNow.mPitch;
    view.mSlope = sNow.mSlope;
    view.mReach = sNow.mReach;
    memcpy(view.mPoint, sNow.mPoint, sizeof(view.mPoint));
    view.mPointZ = sNow.mPointZ;
    view.mPointYaw = sNow.mPointYaw;
    memcpy(view.mLock, sNow.mLock, sizeof(view.mLock));
    memcpy(view.mFocus, sNow.mFocus, sizeof(view.mFocus));
    view.mLockPed = sNow.mLockPed;
    memcpy(view.mMuzzle, sNow.mMuzzle, sizeof(view.mMuzzle));
    PortFrame3D::EnterStep(view);
    PortView::EnterStep(sNow.mProjection);
#endif
}

// REG2_3D_STEPTRACE=<file>: a line per step, for comparing a recording with its replay (tools/audit/replaycheck.py): the
// player, a sum over every ped and car, and the camera's box, which decides where they appear.
void Trace(const Player* pPlayer, u32 word)
{
    static FILE* const pFile = getenv("REG2_3D_STEPTRACE") ? fopen(getenv("REG2_3D_STEPTRACE"), "w") : NULL;
    if (!pFile)
    {
        return;
    }
    u32 sum = 0;
    s32 peds = 0, cars = 0;
    const auto add = [&sum](s32 v) { sum = (sum ^ static_cast<u32>(v)) * 16777619u; };
    for (const Ped* p = gPedPool ? gPedPool->mPool.GetFirstUsed() : NULL; p; p = p->mpNext, peds++)
    {
        add(p->mCam.x.mValue);
        add(p->mCam.y.mValue);
    }
    for (const Car* p = gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : NULL; p; p = p->mpNext, cars++)
    {
        add(p->mCarSprite ? p->mCarSprite->mXy.x.mValue : 0);
        add(p->mCarSprite ? p->mCarSprite->mXy.y.mValue : 0);
    }
    const Ped* pPed = pPlayer->mPlayerPed;
    const Car* pCar = pPed ? const_cast<Ped*>(pPed)->get_car() : NULL;
    fprintf(pFile, "%d word %06x at %.4f %.4f %.4f turn %d car %d weapon %d peds %d cars %d sum %08x view %.4f %.4f %.4f %.4f\n", gpRng->get_cur_rng(), word,
            pPed ? ToF(pPed->mCam.x) : 0.0f, pPed ? ToF(pPed->mCam.y) : 0.0f, pPed ? ToF(pPed->mCam.z) : 0.0f,
            pPed && pPed->mGameObject ? pPed->mGameObject->mRotation.rValue : 0, pCar ? pCar->mCarInfoIdx : -1,
            pPlayer->mCurrWeaponIdx, peds, cars, sum, ToF(pPlayer->mGameCamera.mViewBounds.mLeft), ToF(pPlayer->mGameCamera.mViewBounds.mRight),
            ToF(pPlayer->mGameCamera.mViewBounds.mTop), ToF(pPlayer->mGameCamera.mViewBounds.mBottom));
    fflush(pFile);
}
} // namespace

void StartFile(const ReplayHeader& header)
{
    File::CreateEmptyFile(kFile);
    size_t size = sizeof(kMagic);
    File::AppendBufferToFile(kFile, const_cast<char*>(kMagic), &size);
    u32 version[2] = {kVersion, kWords};
    size = sizeof(version);
    File::AppendBufferToFile(kFile, version, &size);
    ReplayHeader copy = header;
    size = sizeof(copy);
    File::AppendBufferToFile(kFile, &copy, &size);
    sFile = true;
    sNext = 0; // the steps played so far are written again
}

void Flush()
{
    Write(sSteps.size());
}

void StartLive()
{
    Leave();
    sSteps.clear();
    sNext = 0;
    sLoaded = sFile = false;
    sNow = {};
}

void StartReplay(const ReplayHeader& header)
{
    StartLive();
    if (header.mFlags[31] != kFlag)
    {
        return;
    }
    FILE* pFile = crt::fopen(kFile, "rb");
    char magic[8];
    u32 version[2];
    ReplayHeader copy;
    const bool same = pFile && crt::fread(magic, sizeof(magic), 1, pFile) == 1 && crt::fread(version, sizeof(version), 1, pFile) == 1 &&
        crt::fread(&copy, sizeof(copy), 1, pFile) == 1 && !memcmp(magic, kMagic, sizeof(magic)) && version[0] == kVersion &&
        version[1] == kWords && !memcmp(&copy, &header, sizeof(copy));
    if (same)
    {
        std::vector<u8> bytes;
        u8 block[4096];
        size_t got;
        while ((got = crt::fread(block, 1, sizeof(block), pFile)) > 0)
        {
            bytes.insert(bytes.end(), block, block + got);
        }
        Read(bytes);
    }
    if (pFile)
    {
        crt::fclose(pFile);
    }
    sLoaded = !sSteps.empty();
    fprintf(stderr, "[replay] %s\n", sLoaded ? "with the steps of its second file" : "its second file is missing or another replay's: the buttons alone");
}

bool Loaded()
{
    return sLoaded;
}

bool More()
{
    return sLoaded && !sSteps.empty() && sSteps.back().mTick >= gpRng->get_cur_rng();
}

void TakeOver()
{
    if (sLoaded)
    {
        Leave();
        while (!sSteps.empty() && sSteps.back().mTick >= gpRng->get_cur_rng())
        {
            sSteps.pop_back();
        }
        sLoaded = false;
        sNext = 0;
    }
}

u32 Word(u32 word)
{
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    if (!pPlayer || IsNetworkGame())
    {
        return word;
    }
    const s32 tick = gpRng->get_cur_rng();
#if defined(GTA2_PORT_SDL)
    PortFrame3D::HoldMuzzle(pPlayer->mPlayerPed && pPlayer->mPlayerPed->mGameObject ? pPlayer->mPlayerPed->mGameObject->mSpritePtr : NULL);
#endif
    if (sLoaded && PortSaves::Replaying())
    {
        while (sNext < sSteps.size() && sSteps[sNext].mTick <= tick)
        {
            sNow = sSteps[sNext++].mStep;
        }
        word = sNow.mWord;
        Enter(pPlayer);
    }
    else if (sFile)
    {
        // A pause asks again and again before the same step: the last answer is the one it runs with.
        const Kept kept = {tick, Sample(pPlayer, word)};
        if (!sSteps.empty() && sSteps.back().mTick >= tick)
        {
            sSteps.back() = kept;
        }
        else
        {
            if (sSteps.size() >= sNext + kFlushSteps)
            {
                Write(sSteps.size());
            }
            sSteps.push_back(kept);
        }
    }
    Trace(pPlayer, word);
    return word;
}

void Leave()
{
    if (sIn)
    {
        sIn = false;
#if defined(GTA2_PORT_SDL)
        PortFrame3D::LeaveStep();
        PortView::LeaveStep();
#endif
    }
}

const Step* Playing()
{
    return sLoaded && PortSaves::Replaying() ? &sNow : NULL;
}

bool Option(Flag flag, bool live)
{
    const Step* pStep = Playing();
    return pStep ? (pStep->mFlags & flag) != 0 : live;
}
} // namespace PortStepInput
