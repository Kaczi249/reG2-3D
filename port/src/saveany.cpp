#include "saveany.hpp"
#include "Game.hpp"
#include "GameSession.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "ScriptManager.hpp"
#include "char.hpp"
#include "enums.hpp"
#include "hud_message_priority.hpp"
#include "map_0x370.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "winmain.hpp"
#include <stdio.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <windows.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#endif

#if defined(GTA2_PORT_SDL)
#include <SDL3/SDL_log.h>
// The compat layer's game path resolver (compat/src/crt.cpp).
const char* port_resolve_path(const char* path, char* out);
#endif

namespace PortSaveAny
{
using PortSettings::Translate;

namespace
{
// At 30 steps a second (the game's own tick).
const s32 kZStableSteps = 60;   // height still 2 s before an air rescue
const s32 kAirSteps = 60;       // no ground under the player
const s32 kSafeStillSteps = 30; // standing still 1 s on real ground: a safe spot
const s32 kRescueCooldownSteps = 60; // 2 s to land after a rescue
const s32 kFellAgainSteps = 300;     // 10 s: a second fall goes back to the safe spot before the fall
const s32 kSafeMargin = 0x4000 * 15 / 100; // 0.15 block in from a cell's edges
const s32 kNearGroundLevels[5] = {0, 2, 3, 1, 4}; // the cell's own level, then street, up, down, deep

s32 sSlot = 1;
s32 sOwnSlot; // turn 1214: the slot this game was loaded from or saved into, 0 for none yet
// Slot line cache (the menu asks every frame; reading a save is expensive).
struct SlotInfo
{
    bool mThere;
    u8 mMainStage;
    s32 mDay;
    s32 mHour;
    s32 mMinute;
};
SlotInfo sInfo;
bool sInfoValid;
s32 sInfoSlot = -1;
u8 sInfoProfile;
long long sInfoStamp;

// The fall rescue's watch.
s32 sZStable;
s32 sAir;
s32 sLastZ;
s32 sStill;
s32 sStillX, sStillY, sStillZ;
s32 sSafeX, sSafeY, sSafeZ;
const Ped* sSafePed;
bool sHaveSafe;
s32 sRescueCooldown;
s32 sLastRescueStep;
s32 sStep;

void Log(const char* pWhat)
{
#if defined(GTA2_PORT_SDL)
    SDL_Log("SaveAny: %s", pWhat);
#else
    (void)pWhat;
#endif
}

void ResetWatch()
{
    sZStable = 0;
    sAir = 0;
    sStill = 0;
    sStillX = sStillY = sStillZ = 0;
    sSafePed = NULL;
    sHaveSafe = false;
}

// The file's path as the host's: under SDL the game's paths use backslashes and are resolved by the compat layer.
const char* HostPath(const char_type* pFileName, char* pOut)
{
#if defined(GTA2_PORT_SDL)
    return port_resolve_path(pFileName, pOut);
#else
    snprintf(pOut, 1024, "%s", pFileName);
    return pOut;
#endif
}

// Stat only, the file's time in 100 ns units since 1970 (as saves.cpp's FileTime), -1 if there is no file.
long long FileStamp(const char_type* pFileName)
{
    char host[1024];
#if defined(_WIN32)
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(HostPath(pFileName, host), GetFileExInfoStandard, &data))
    {
        return -1;
    }
    return (static_cast<long long>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
#else
    struct stat st;
    if (stat(HostPath(pFileName, host), &st) != 0)
    {
        return -1;
    }
    return static_cast<long long>(st.st_mtime) * 10000000LL;
#endif
}

// Reads the slot's header and date for SlotText; cheap: no script checked (IsValid reads the script).
void ReadInfo(const char_type* pFileName, SlotInfo* pInfo)
{
    memset(pInfo, 0, sizeof(*pInfo));
    FILE* pFile = fopen(pFileName, "rb");
    if (!pFile)
    {
        return;
    }
    SaveData save;
    const bool read = fread(&save, 1, 0x50, pFile) == 0x50; // the names, the stages and the pad byte
    fclose(pFile);
    if (!read)
    {
        return;
    }
    pInfo->mThere = true;
    // The district from the map file's name: a level booted from the registry's debug keys keeps stage index 0.
    pInfo->mMainStage = static_cast<u8>(save.mMainStage);
    static const char* const kPrefix[3] = {"wil", "ste", "bil"};
    for (s32 c = 0; c < 3; c++)
    {
        const char* pName = save.mMapName;
        for (s32 i = 0; pName[i] && pName[i + 1] && pName[i + 2] && i < 22; i++)
        {
            if ((pName[i] | 0x20) == kPrefix[c][0] && (pName[i + 1] | 0x20) == kPrefix[c][1] &&
                (pName[i + 2] | 0x20) == kPrefix[c][2])
            {
                pInfo->mMainStage = static_cast<u8>(c);
                break;
            }
        }
    }
    if (pInfo->mMainStage > 2)
    {
        pInfo->mMainStage = 0;
    }
    pInfo->mDay = 1;
    pInfo->mHour = 0;
    pInfo->mMinute = 0;
    char host[1024];
#if defined(_WIN32)
    struct _stat st;
    if (_stat(HostPath(pFileName, host), &st) == 0)
#else
    struct stat st;
    if (stat(HostPath(pFileName, host), &st) == 0)
#endif
    {
        struct tm* pTm = localtime(&st.st_mtime);
        if (pTm)
        {
            pInfo->mDay = pTm->tm_mday;
            pInfo->mHour = pTm->tm_hour;
            pInfo->mMinute = pTm->tm_min;
        }
    }
}

void RefreshInfo()
{
    char_type name[260];
    PortSaves::ManualSlotName(gGameSession.GetPlySlotIdx(), sSlot, name, sizeof(name));
    sInfoStamp = FileStamp(name);
    sInfoSlot = sSlot;
    sInfoProfile = gGameSession.GetPlySlotIdx();
    sInfoValid = true;
    ReadInfo(name, &sInfo);
}

void EnsureInfo()
{
    const u8 profile = gGameSession.GetPlySlotIdx();
    if (sInfoValid && sInfoSlot == sSlot && sInfoProfile == profile)
    {
        // A save written elsewhere (a slot deleted or copied): the file time tells, at most once a frame.
        char_type name[260];
        PortSaves::ManualSlotName(profile, sSlot, name, sizeof(name));
        if (FileStamp(name) == sInfoStamp)
        {
            return;
        }
    }
    RefreshInfo();
}

bool GroundType(u8 slopeType)
{
    return (slopeType & 3) != 0;
}

bool Flat(u8 slopeType)
{
    return (slopeType >> 2) == 0;
}

// The map says a cell is standable: ground under it (a lid, a ground type, flat) and no wall of its own in it. A
// block over the cell without walls (an awning, a bridge deck, a road plane above the street) is a ceiling the
// character walks under, not a wall he is in — turn 577: this used to reject those cells too, and the wall rescue
// then threw a character standing under a bridge up onto the road above it.
bool CellStandable(s32 x, s32 y, s32 lz)
{
    if (x < 0 || y < 0 || x > 255 || y > 255 || lz < 1 || lz > 7 || !gMap_0x370)
    {
        return false;
    }
    gmp_block_info* pGround = gMap_0x370->GetBlock(x, y, lz - 1);
    if (!pGround || !pGround->mLid || !GroundType(pGround->mSlopeType) || !Flat(pGround->mSlopeType))
    {
        return false;
    }
    gmp_block_info* pCell = gMap_0x370->GetBlock(x, y, lz);
    if (pCell && (pCell->mLeft || pCell->mRight || pCell->mTop || pCell->mBottom))
    {
        return false;
    }
    return true;
}

// Inside a block (a house's wall or corner): the height is between a solid block's floor and its lid, flat or a
// diagonal wall, not a ramp. A height on the block's floor is the character standing on top of the block below (the
// block at his level is the ceiling over him), and an air block with a lid is a ceiling, not a wall.
bool InsideBlock(s32 x, s32 y, s32 lz, s32 zfrac)
{
    if (x < 0 || y < 0 || x > 255 || y > 255 || lz < 0 || lz > 7 || !gMap_0x370)
    {
        return false;
    }
    gmp_block_info* pCell = gMap_0x370->GetBlock(x, y, lz);
    if (!pCell || !pCell->mLid || zfrac == 0 || (pCell->mSlopeType & 3) == 0)
    {
        return false;
    }
    const u8 slope = pCell->mSlopeType >> 2;
    return slope == 0 || slope >= 45;
}

// A cell to stand in: ground under it (a block with a lid and a ground type, flat) and nothing in it.
bool NearestGroundFrom(s32 x, s32 y, s32 firstLevel, s32 out[3])
{
    s32 levels[5] = {firstLevel, 2, 3, 1, 4};
    const s32 bx = x >> 14, by = y >> 14;
    for (s32 r = 0; r <= 3; r++)
    {
        for (s32 l = 0; l < 5; l++)
        {
            if (l > 0 && levels[l] == firstLevel)
            {
                continue;
            }
            bool found = false;
            s32 bestDist = 0;
            for (s32 dy = -r; dy <= r; dy++)
            {
                for (s32 dx = -r; dx <= r; dx++)
                {
                    if ((dx < 0 ? -dx : dx) != r && (dy < 0 ? -dy : dy) != r)
                    {
                        continue;
                    }
                    if (!CellStandable(bx + dx, by + dy, levels[l]))
                    {
                        continue;
                    }
                    const s32 cx = ((bx + dx) << 14) + 0x2000;
                    const s32 cy = ((by + dy) << 14) + 0x2000;
                    const s32 dist = (cx - x < 0 ? x - cx : cx - x) + (cy - y < 0 ? y - cy : cy - y);
                    if (!found || dist < bestDist)
                    {
                        found = true;
                        bestDist = dist;
                        out[0] = cx;
                        out[1] = cy;
                        out[2] = levels[l] << 14;
                    }
                }
            }
            if (found)
            {
                return true;
            }
        }
    }
    return false;
}

bool NearestGround(s32 x, s32 y, s32 level, s32 out[3])
{
    return NearestGroundFrom(x, y, level, out);
}

bool InMap(s32 bx, s32 by)
{
    return bx >= 0 && by >= 0 && bx <= 255 && by <= 255;
}

// Real ground under the ped at (bx, by, bz): the block below has a ground type, or the cell itself a ramp.
bool GroundUnder(s32 bx, s32 by, s32 bz)
{
    if (!gMap_0x370 || !InMap(bx, by))
    {
        return false;
    }
    const u8 below = gMap_0x370->GetBlockTypeAtCoord(bx, by, bz - 1);
    if (GroundType(below))
    {
        return true;
    }
    // The whole slope byte: GetBlockTypeAtCoord gives the ground type alone, without the ramp.
    const gmp_block_info* pHere = gMap_0x370->GetBlock(bx, by, bz);
    return pHere && GroundType(pHere->mSlopeType) && IS_GRADIENT_SLOPE(pHere->mSlopeType);
}

void TeleportChar(Char* pChar, s32 x, s32 y, s32 z)
{
    pChar->Teleport(Fix16(x, 0), Fix16(y, 0), Fix16(z, 0));
    sZStable = 0;
    sAir = 0;
    sRescueCooldown = kRescueCooldownSteps;
}

// The air rescue: a player who fell out of the map (below level 0, or no ground under him with the height still for
// 2 s and not jumping) is put back on the nearest standable cell; failing that, on the last safe spot or at level 2
// where he fell.
void Rescue(Ped* pPed, Char* pChar, s32 x, s32 y, s32 z)
{
    if (sRescueCooldown > 0)
    {
        return;
    }
    s32 target[3];
    bool found = false;
    const bool again = sLastRescueStep > 0 && sStep - sLastRescueStep < kFellAgainSteps;
    if (!again)
    {
        found = NearestGround(x, y, z > 0 ? z >> 14 : 2, target);
    }
    bool safe = false;
    if (!found && sHaveSafe && sSafePed == pPed)
    {
        target[0] = sSafeX;
        target[1] = sSafeY;
        target[2] = sSafeZ;
        safe = true;
    }
    if (!found && !safe)
    {
        target[0] = x;
        target[1] = y;
        target[2] = 2 << 14;
        if (!NearestGround(x, y, 2, target))
        {
            target[0] = x;
            target[1] = y;
            target[2] = 2 << 14;
        }
        else
        {
            found = true;
        }
    }
    TeleportChar(pChar, target[0], target[1], target[2]);
    sLastRescueStep = sStep;
    char line[128];
    snprintf(line, sizeof(line), "air rescue at %.2f,%.2f,%.2f -> %s %.2f,%.2f,%.2f", x / 16384.0f, y / 16384.0f, z / 16384.0f,
             found ? "nearest ground" : safe ? (again ? "safe spot (fell again)" : "safe spot") : "level 2", target[0] / 16384.0f,
             target[1] / 16384.0f, target[2] / 16384.0f);
    Log(line);
    (void)pPed;
}

// The safe spot: the player standing still on real ground for a second, the spot moved 0.15 block in from the cell's
// edges. A cell the map says is inside a block sends him out to the nearest ground instead.
void SafeSpotWatch(Ped* pPed, Char* pChar, s32 x, s32 y, s32 z, bool onFoot, bool firmGround, bool water, bool jumping)
{
    if (!onFoot || !firmGround || water || jumping)
    {
        sStill = 0;
        return;
    }
    const s32 dx = x - sStillX, dy = y - sStillY;
    if (z != sStillZ || dx > 0x4000 * 15 / 100 || dx < -0x4000 * 15 / 100 || dy > 0x4000 * 15 / 100 || dy < -0x4000 * 15 / 100)
    {
        sStillX = x;
        sStillY = y;
        sStillZ = z;
        sStill = 0;
        return;
    }
    sStill++;
    if (sStill != kSafeStillSteps)
    {
        return;
    }
    const s32 bx = x >> 14, by = y >> 14, bz = z >> 14;
    if (!CellStandable(bx, by, bz))
    {
        s32 out[3];
        if (InsideBlock(bx, by, bz, z & 0x3FFF) && sRescueCooldown <= 0 && NearestGroundFrom(x, y, bz, out))
        {
            TeleportChar(pChar, out[0], out[1], out[2]);
            sLastRescueStep = sStep;
            char line[128];
            snprintf(line, sizeof(line), "wall rescue at %.2f,%.2f,%.2f -> nearest ground %.2f,%.2f,%.2f", x / 16384.0f,
                     y / 16384.0f, z / 16384.0f, out[0] / 16384.0f, out[1] / 16384.0f, out[2] / 16384.0f);
            Log(line);
        }
        return;
    }
    const s32 cellX = bx << 14, cellY = by << 14;
    s32 cx = x, cy = y;
    if (x - cellX < kSafeMargin)
    {
        cx = cellX + kSafeMargin;
    }
    else if (x - cellX > 0x4000 - kSafeMargin)
    {
        cx = cellX + 0x4000 - kSafeMargin;
    }
    if (y - cellY < kSafeMargin)
    {
        cy = cellY + kSafeMargin;
    }
    else if (y - cellY > 0x4000 - kSafeMargin)
    {
        cy = cellY + 0x4000 - kSafeMargin;
    }
    sSafeX = cx;
    sSafeY = cy;
    sSafeZ = z;
    sSafePed = pPed;
    sHaveSafe = true;
}

} // namespace

void Start()
{
    ResetWatch();
    sRescueCooldown = 0;
    sLastRescueStep = 0;
    sLastZ = 0x7FFFFFFF;
    sStep = 0;
    sInfoValid = false;
}

void Start(const char_type* pSaveName)
{
    char_type checkpoint[260];
    PortSaves::CheckpointName(gGameSession.GetPlySlotIdx(), checkpoint, sizeof(checkpoint));
    if (pSaveName && !strcmp(pSaveName, checkpoint))
    {
        return; // the same game tried again: its slot stays
    }
    int profile = 0, slot = 0;
    const char_type* pName = pSaveName ? strstr(pSaveName, "anyslot") : NULL;
    sOwnSlot = pName && sscanf(pName, "anyslot%d_%d", &profile, &slot) == 2 && slot >= 1 && slot <= kSlots ? slot : 0;
}

void PointAtOwnSlot()
{
    sInfoValid = false;
    if (sOwnSlot)
    {
        sSlot = sOwnSlot;
        return;
    }
    for (s32 i = 1; i <= kSlots; i++)
    {
        char_type name[260];
        PortSaves::ManualSlotName(gGameSession.GetPlySlotIdx(), i, name, sizeof(name));
        FILE* pFile = fopen(name, "rb");
        if (!pFile)
        {
            sSlot = i;
            return;
        }
        fclose(pFile);
    }
}

bool Enabled()
{
    return PortSettings::SaveAnywhere() && !IsNetworkGame() && !PortSaves::Replaying() && gGame_0x40 && gScriptManager;
}

const wchar_t* BlockedReason()
{
    if (!Enabled())
    {
        return L"NOT NOW";
    }
    if (gGameSession.IsBonusStage() || gGame_0x40->IsExitTimerSet())
    {
        return L"NOT HERE";
    }
    if ((gScriptManager->mMissionFlag && *gScriptManager->mMissionFlag) || gScriptManager->IsKillFrenzyActive())
    {
        return L"NOT DURING A JOB OR FRENZY";
    }
    Player* pPlayer = gGame_0x40->mLocalPlayer;
    Ped* pPed = pPlayer ? pPlayer->mPlayerPed : NULL;
    if (!pPlayer || !pPed || pPlayer->mWastedOrBusted || pPed->get_health() <= 0 || pPed->IsOnFire())
    {
        return L"NOT NOW";
    }
    if (pPed->mCar || pPed->mPedState1 == ped_state_1::in_car_10)
    {
        return L"NOT IN A CAR";
    }
    if (pPed->get_wanted_points() > 0)
    {
        return L"NOT WHILE WANTED";
    }
    const s32 state = pPed->mPedState1;
    if ((state != ped_state_1::walking_0 && state != ped_state_1::standing_still_7 && state != ped_state_1::flee_or_running_1) ||
        pPlayer->mJumping)
    {
        return L"NOT NOW";
    }
    Char* pChar = pPed->mGameObject;
    if (!pChar || pChar->mCharState == Char_B4_state::Jumping_15)
    {
        return L"NOT NOW";
    }
    const s32 x = pPed->get_cam_x().ToInt(), y = pPed->get_cam_y().ToInt(), z = pPed->get_cam_z().ToInt();
    if (InMap(x, y) && gMap_0x370 && (gMap_0x370->IsWaterBlockAt(x, y, z - 1) || gMap_0x370->IsWaterBlockAt(x, y, z)))
    {
        return L"NOT HERE";
    }
    if (sZStable < 15)
    {
        return L"NOT HERE";
    }
    return NULL;
}

s32 Slot()
{
    return sSlot;
}

void CycleSlot(s32 delta)
{
    sSlot = ((sSlot - 1 + delta) % kSlots + kSlots) % kSlots + 1;
    sInfoValid = false;
}

void Refresh()
{
    sInfoValid = false;
}

void SlotText(wchar_t* pOut, size_t size)
{
    pOut[0] = 0;
    EnsureInfo();
    if (!sInfo.mThere)
    {
        PortSettings::Format(pOut, size, Translate(L"SLOT %d  %ls"), sSlot, Translate(L"EMPTY"));
        return;
    }
    static const wchar_t* const kCities[3] = {L"DOWNTOWN", L"RESIDENTIAL", L"INDUSTRIAL"};
    wchar_t date[64];
    PortSettings::Format(date, GTA2_COUNTOF(date), L"%ls %d %02d:%02d", Translate(kCities[sInfo.mMainStage]), sInfo.mDay, sInfo.mHour,
                         sInfo.mMinute);
    PortSettings::Format(pOut, size, Translate(L"SLOT %d  %ls"), sSlot, date);
}

bool SaveSelected()
{
    if (BlockedReason())
    {
        Log("refused");
        return false;
    }
    const bool ok = PortSaves::SaveManual(gGameSession.GetPlySlotIdx(), sSlot);
    sOwnSlot = ok ? sSlot : sOwnSlot;
    Log(ok ? "saved" : "failed");
    sInfoValid = false;
    if (ok && gHud_2B00)
    {
        gHud_2B00->mMessage.ShowMessage(Translate(L"SAVED"), hud_message_priority::important_3);
    }
    return ok;
}

void AfterStep()
{
    sStep++;
    if (sRescueCooldown > 0)
    {
        sRescueCooldown--;
    }
    if (!gGame_0x40 || !gScriptManager || PortSaves::Replaying() || IsNetworkGame())
    {
        sZStable = 0;
        sAir = 0;
        return;
    }
    Player* pPlayer = gGame_0x40->mLocalPlayer;
    Ped* pPed = pPlayer ? pPlayer->mPlayerPed : NULL;
    if (!pPlayer || !pPed || pPlayer->mWastedOrBusted)
    {
        sZStable = 0;
        sAir = 0;
        sStill = 0;
        return;
    }
    const Fix16 fx = pPed->get_cam_x(), fy = pPed->get_cam_y(), fz = pPed->get_cam_z();
    const s32 x = fx.mValue, y = fy.mValue, z = fz.mValue;
    if (z == sLastZ)
    {
        if (sZStable < 1000)
        {
            sZStable++;
        }
    }
    else
    {
        sZStable = 0;
    }
    sLastZ = z;
    if (pPed->mPedState1 == ped_state_1::in_car_10 || pPed->mCar)
    {
        sAir = 0;
        sStill = 0;
        return;
    }
    Char* pChar = pPed->mGameObject;
    if (!pChar || pPed->mPedState1 == ped_state_1::dead_9)
    {
        sAir = 0;
        sStill = 0;
        return;
    }
    const s32 bx = x >> 14, by = y >> 14, bz = z >> 14;
    const bool jumping = pPlayer->mJumping || pChar->mCharState == Char_B4_state::Jumping_15;
    const bool ground = GroundUnder(bx, by, bz);
    const bool water = InMap(bx, by) && gMap_0x370 &&
        (gMap_0x370->IsWaterBlockAt(bx, by, bz - 1) || gMap_0x370->IsWaterBlockAt(bx, by, bz));
    const s32 state = pPed->mPedState1;
    const bool onFoot = !jumping && (state == ped_state_1::walking_0 || state == ped_state_1::standing_still_7 ||
                                     state == ped_state_1::flee_or_running_1);
    SafeSpotWatch(pPed, pChar, x, y, z, onFoot, ground, water, jumping);
    if (jumping)
    {
        sAir = 0;
        return;
    }
    if (!ground)
    {
        if (sAir < 1000 && !gGame_0x40->IsPaused()) // nobody falls in a pause
        {
            sAir++;
        }
    }
    else
    {
        sAir = 0;
    }
    if (!(z < 0 || (sZStable >= kAirSteps && sAir >= kAirSteps)))
    {
        return;
    }
    // As the rat port: below level 0 or standing still on air with no jump is enough; dead and jumping are not.
    if (state == ped_state_1::dead_9)
    {
        return;
    }
    Rescue(pPed, pChar, x, y, z);
}

} // namespace PortSaveAny
