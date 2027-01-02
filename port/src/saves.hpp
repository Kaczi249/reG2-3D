// The save files (.svg): written whole or not at all, and checked before the game reads one.
#pragma once

#include "ang16.hpp"
#include "fix16.hpp"
#include "types.hpp"
#include <stddef.h>

class Player;
class SaveData;

namespace PortSaves
{
// ScriptManager::SaveGame's save, its parts in turn then the port's own (ReadExtra): written to a temporary file then
// moved over pFileName, the previous file kept if that fails. A failure does not end the game as the original's: SAVE
// FAILED shows instead.
struct Part
{
    const void* mData;
    u32 mSize;
};
bool Write(const char_type* pFileName, const Part* pParts, s32 count);
// pFrom, once it is on the disk, in place of pTo: at any moment pTo is the old file or the new one, whole.
bool Move(const char_type* pFrom, const char_type* pTo);
// The save failures so far.
s32 Failures();

// What a retry checkpoint was taken before.
enum Checkpoint
{
    kNoCheckpoint,
    kBeforeJob,
    kBeforeFrenzy,
};

// A job's title (a text id) and the gang that gave it (Gang's arrow colour: the text "ganga<colour>"), 0 if
// none, shown in the language of the moment; for a job no phone gave, the LAUNCH_MISSION command that started it.
struct JobName
{
    u16 mTitle;
    u8 mGang;
    u16 mLaunch;
};

// What the game reads first from a save: its level's files and stage.
struct Header
{
    char_type mMapName[25];
    char_type mStyleName[25];
    char_type mScriptName[25];
    u8 mMainStage;
    u8 mBonusStage; // 0 for a main stage
    s32 mMoney;
    u8 mCheckpoint; // a Checkpoint
    JobName mJob; // a checkpoint's
};

// An attract demo or a recorded input replay plays: no save, autosave, checkpoint or retry.
bool Replaying();

// The file is a whole save (sizes, header, map changes) whose saved counters are those of its level's script. What
// follows is the port's part, which ReadExtra alone checks: a damaged one never costs the save.
bool IsValid(const char_type* pFileName, Header* pHeader = NULL);

// The port's own part of a save, after the game's (written by Write, which the original's loader stops before): at most
// size bytes of it into pOut, the bytes read; 0 if the save has none or it is damaged. It holds PortExplored's cells
// then, from version 2, the hour of LIGHTING's DAY-NIGHT CYCLE (PortDayNight::Minute, a u16) and, from version 3, the
// weather (PortWeather::Keep).
u32 ReadExtra(const char_type* pFileName, void* pOut, u32 size);

// A profile's saves in player\, per city: the church save (plyslotN.svg, the latest as the original writes it, and
// a copy) and the autosave with a backup of the one before; and one retry checkpoint for all cities.
const s32 kNumCities = 3;

// The profile has an autosave of that city, or its backup.
bool HasAutosave(u8 slot, u8 mainStage);

// SaveGame, as it fills the header: the exact position, power-ups and car of an autosave or a checkpoint,
// or none of them in a church save, as the original.
void FillSave(SaveData* pSave);
// Where the player is, and the car he drives if a save can restore it.
struct Spot
{
    Fix16 mX;
    Fix16 mY;
    Fix16 mZ;
    Ang16 mRotation;
    bool mDriving;
    u16 mCarModel;
    s16 mCarColour; // the remap + 1, 0 for none
    s16 mCarDamage;
    u32 mCarDamagedAreas;
};
void GetSpot(Spot* pSpot);

// The autosave of the current city, written now with the player where he is or at pSpot; false if it failed.
bool Autosave(const Spot* pSpot = NULL);

// The retry checkpoint, written now with the player put back at that spot, or deleted.
void CheckpointName(u8 slot, char_type* pOut, size_t size);
void WriteCheckpoint(Checkpoint kind, const Spot& spot);
void DeleteCheckpoint();
// What it was taken before, kNoCheckpoint if there is none for the current level; its money, file time and job.
Checkpoint GetCheckpoint(s32* pMoney = NULL, long long* pTime = NULL, JobName* pJob = NULL);
// The save was written before the checkpoint.
bool OlderThanCheckpoint(const char_type* pFileName);
// The job, known once its script is loaded, after the checkpoint was written.
void SetCheckpointJob(const JobName& job);
// Read again from its file, as a level starts.
void RefreshCheckpoint();
// The level was loaded from an autosave or a checkpoint: the player spawns where he was.
bool ExactSpawn();
// What the checkpoint the level was loaded from was taken before, kNoCheckpoint for another save.
Checkpoint LoadedCheckpoint();
// Its job's LAUNCH_MISSION command, 0 if a phone gave the job or for another save.
u16 LoadedLaunch();
// Player::UpdateGameFromSave restores the cars: a car of the saved one's model already on its spot is used instead.
void BeforeRestore();
// Player::UpdateGameFromSave restored the cars: the player back in the one he drove.
void AfterRestore(Player* pPlayer);

// The saves RESUME SAVED STATUS lists, newest first.
enum Kind
{
    kChurch,
    kAutosave,
    kRetry,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE ANYWHERE's manual slot (anyslotN_S.svg), 1..kSaveSlots.
    kManual,
};
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE ANYWHERE's manual slots per profile and the write of one, with
// the player's exact spot, power-ups and car as an autosave (port/src/saveany.cpp).
const s32 kSaveSlots = 10;
void ManualSlotName(u8 slot, s32 index, char_type* pOut, size_t size);
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): writing one manual slot
bool SaveManual(u8 slot, s32 index);
// With plyslotN.svg of a bonus stage and the checkpoint.
const s32 kMaxSaves = kNumCities * 2 + 2 + kSaveSlots;

struct Entry
{
    char_type mFileName[64];
    Kind mKind;
    Checkpoint mCheckpoint;
    u8 mMainStage;
    u8 mBonusStage;
    s32 mMoney;
    s32 mJobsPassed; // -1 if unknown
    s32 mJobsTotal;
    long long mTime; // the file's, in seconds since 1970
    JobName mJob;
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the manual slot 1..kSaveSlots for kManual, 0 otherwise.
    s32 mManualSlot;
};

// A save the frontend can boot: its level's files are those of its stage.
typedef bool (*LevelCheck)(const Header& header);

s32 List(u8 slot, LevelCheck pCheck, Entry* pEntries);

// reG2-3D: deletes the save an entry names with its backup copy; a church save takes both plyslotN.svg and the
// city's copy when they are that save. True if any file was removed.
bool Delete(u8 slot, const Entry& entry);
} // namespace PortSaves
