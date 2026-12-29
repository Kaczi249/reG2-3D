// MOD MENU: the native port of gta2-seuko-mod (see modmenu.hpp for what it does and its keys).
#include "modmenu.hpp"

#include "Camera.hpp"
#include "Car.hpp"
#include "Draw.hpp"
#include "Frontend.hpp"
#include "Game.hpp"
#include "Gang.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "PlyDat.hpp"
#include "Player.hpp"
#include "Weapon.hpp"
#include "WeaponManager.hpp"
#include "debug.hpp"
#include "enums.hpp"
#include "explosion_type.hpp"
#include "gtx_0x106C.hpp"
#include "pause_menu.hpp"
#include "plugins.hpp"
#include "saveany.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "winmain.hpp"
#include <dinput.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
#include "minimap_internal.hpp"
bool port_DikHeld(DWORD dik);
#endif

// port/renderer/gbh_api.cpp: the port's own interface triangles (slot -1: no texture, colours r|g<<8|b<<16|a<<24).
void port_DrawMinimap(s32 slot, s32 width, s32 height, const u32* pRgba, u32 version, const f32* pXyuv, const u32* pColours,
                      s32 count);

namespace PortModMenu
{
namespace
{
// ---- the game at hand --------------------------------------------------------------------------------------------

Player* Local()
{
    return gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
}

Ped* LocalPed()
{
    Player* p = Local();
    return p ? p->mPlayerPed : NULL;
}

Car* LocalCar()
{
    Ped* ped = LocalPed();
    return ped ? ped->get_car() : NULL;
}

bool InGame()
{
    return gGame_0x40 && gGame_0x40->mLocalPlayer && gGame_0x40->mLocalPlayer->mPlayerPed;
}

s32 Clamp(s32 v, s32 lo, s32 hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

// ---- the menu's state --------------------------------------------------------------------------------------------

const s32 kMainPage = 0;
const s32 kPlayerPage = 1;
const s32 kVehiclesPage = 2;
const s32 kWeaponsPage = 3;
const s32 kCheatsPage = 4;
const s32 kMiscPage = 5;
const s32 kNumPages = 6;

bool sOpen;
s32 sPage = kMainPage;
s32 sSel[kNumPages];

// The toggles the menu keeps on (upkeep each logic step).
bool sInvulnerable;
bool sInvisible;
bool sFreezeWanted;
s16 sFrozenWantedPoints;
bool sInfiniteAmmo;
bool sInstantReload;
bool sCarInvulnerable;
bool sEngineOff;

// The choosers.
s32 sWeaponChoice = weapon_type::pistol;
s32 sPowerupChoice = power_up_indices::Health_2;
s32 sCarModel = car_model_enum::STYPE;
s32 sSpawnRemap;
s32 sVehRemap;

// The plugins' per-step callbacks (RegisterTick).
enum
{
    kMaxTicks = 32
};
void (*sTicks[kMaxTicks])();
s32 sNumTicks;

const wchar_t* const kModelNames[] = {
    L"ALFA",       L"ALLARD",    L"AMDB4",       L"APC",         L"BANK VAN",  L"BMW",       L"BOXCAR",    L"BOX TRUCK",
    L"BUG",        L"CAR 9",     L"BUICK",       L"BUS",         L"COP CAR",   L"DART",      L"EDSEL",     L"CAR 15",
    L"FIAT",       L"FIRE TRUCK", L"GRAHAM",     L"GT24640",     L"CAR 20",    L"GARBAGE TRUCK", L"GUN JEEP", L"HOTDOG",
    L"HOTDOG D1",  L"HOTDOG D2", L"HOTDOG D3",   L"ICE CREAM VAN", L"ISETLIMO", L"ISETTA",   L"JEEP",      L"JEFFREY",
    L"LIMO",       L"LIMO 2",    L"MEDICAR",     L"MERC",        L"MESSER",    L"MIURA",     L"MONSTER",   L"MORGAN",
    L"MORRIS",     L"PICKUP",    L"RTYPE",       L"CAR 43",      L"SPIDER",    L"SPRITE",    L"STINGRAY",  L"STRATOS",
    L"STRATOS B",  L"STRIPETB",  L"STYPE",       L"STYPE CAB",   L"SWAT VAN",  L"T2000GT",   L"TANK",      L"TANKER",
    L"TAXI",       L"TBIRD",     L"TOW TRUCK",   L"TRAIN",       L"TRAIN CAB", L"TRAIN FB",  L"TRANCEAM",  L"TRUCK CAB 1",
    L"TRUCK CAB 2", L"TRUCK CONT", L"TRUCK TRANS", L"TV VAN",     L"VAN",       L"VESPA",     L"VTYPE",     L"WBTWIN",
    L"WRECK 0",    L"WRECK 1",   L"WRECK 2",     L"WRECK 3",     L"WRECK 4",   L"WRECK 5",   L"WRECK 6",   L"WRECK 7",
    L"WRECK 8",    L"WRECK 9",   L"XK120",       L"ZCX5",        L"EDSELFBI",  L"HOTDOG D4", L"KRSNABUS",
};
static_assert(GTA2_COUNTOF_S(kModelNames) == car_model_enum::none, "one name per car model");

const wchar_t* const kWeaponNames[] = {
    L"PISTOL", L"MACHINE GUN", L"ROCKET LAUNCHER", L"ELECTROGUN", L"MOLOTOV COCKTAIL", L"GRENADE",
    L"SHOTGUN", L"ELECTRO BATON", L"FLAMETHROWER", L"SILENCED MACHINE GUN", L"DUAL PISTOL",
};

const wchar_t* const kPowerUpNames[] = {
    L"MULTIPLIER", L"EXTRA LIFE", L"HEALTH", L"ARMOR", L"JAIL CARD", L"COP BRIBE", L"INVULNERABILITY",
    L"DOUBLE DAMAGE", L"FAST RELOAD", L"ELECTROFINGERS", L"RESPECT", L"INVISIBILITY", L"INSTANT GANG",
};

// The game's own cheat flags (Frontend::HandleCheatCode's switches and the debug flags behind them).
struct CheatDef
{
    bool* mpFlag;
    const wchar_t* mName;
};

const CheatDef kCheats[] = {
    {&gCheatGet99Lives, L"99 LIVES"},
    {&gCheatGetPlayerPoints, L"PLAYER POINTS"},
    {&gCheatGet10MillionMoney, L"10 MILLION MONEY"},
    {&gCheat10xMultiplier, L"10X MULTIPLIER"},
    {&gCheatGetBasicWeaponsMaxAmmo, L"BASIC WEAPONS MAX AMMO"},
    {&gCheatOnlyMuggerPeds, L"ONLY MUGGER PEDS"},
    {&gCheatOnlyElvisPeds, L"ONLY ELVIS PEDS"},
    {&gCheatNakedPeds, L"NAKED PEDS"},
    {&gCheatUnlimitedElectroGun, L"UNLIMITED ELECTROGUN"},
    {&gCheatUnlimitedFlameThrower, L"UNLIMITED FLAMETHROWER"},
    {&gCheatUnlimitedJailCard, L"UNLIMITED JAIL CARD"},
    {&gCheatAllGangMaxRespect, L"ALL GANG MAX RESPECT"},
    {&gCheatUnlimitedDoubleDamage, L"UNLIMITED DOUBLE DAMAGE"},
    {&gCheatInvisibility, L"INVISIBILITY"},
    {&gCheatMiniCars, L"MINI CARS"},
    {&gCheatJailCardSmgRespect, L"JAIL CARD SMG RESPECT"},
    {&gCheatUnlockThreeLevels, L"UNLOCK THREE LEVELS"},
    {&gCheatUnlockLevelsOneAndTwo, L"UNLOCK LEVELS 1 AND 2"},
    {&gCheatUnlockAllLevels, L"UNLOCK ALL LEVELS"},
    {&bDo_blood, L"BLOOD (GOREFEST)"},
    {&bDo_free_shopping, L"FREE SHOPPING"},
    {&bGet_all_weapons, L"ALL WEAPONS"},
    {&bDo_invulnerable, L"INVINCIBILITY"},
    {&bKeep_weapons_after_death, L"KEEP WEAPONS"},
    {&bExplodingScoresOff, L"NO EXPLODING SCORES"},
};

// ---- the actions -------------------------------------------------------------------------------------------------

void Upkeep()
{
    Player* p = Local();
    if (!p || !p->mPlayerPed)
    {
        return;
    }
    Ped* ped = p->mPlayerPed;
    if (sInvulnerable && ped->mInvulnerability != 9999)
    {
        ped->SetInvulnerable();
    }
    if (sInvisible && !ped->mBf21C.bInvisible)
    {
        ped->SetInvisible();
    }
    if (sFreezeWanted && ped->mWantedPoints != sFrozenWantedPoints)
    {
        ped->mWantedPoints = sFrozenWantedPoints;
    }
    if (sInfiniteAmmo || sInstantReload)
    {
        for (s32 i = 0; i < 28; i++)
        {
            Weapon* w = p->mWeapons[i];
            if (!w)
            {
                continue;
            }
            if (sInfiniteAmmo && !w->is_infinite_ammo())
            {
                w->set_infinite_ammo();
            }
            if (sInstantReload)
            {
                w->mReloadTimer = 0;
            }
        }
    }
    Car* car = ped->get_car();
    if (car)
    {
        if (sCarInvulnerable && car->mDamage != 0)
        {
            car->RepairDamage();
        }
        if (sEngineOff && (car->mEngineStatus == car_engine_status::on_3 || car->mEngineStatus == car_engine_status::starting_4))
        {
            car->mEngineStatus = car_engine_status::off_1;
        }
    }
}

// ----- player -----
void AdjustMoney(s32, s32 dir)
{
    Player* p = Local();
    if (p)
    {
        p->mScores.SetMoney(p->mScores.mMoney.get_value() + dir * 1000);
    }
}

void ActionMoney(s32)
{
    Player* p = Local();
    if (p)
    {
        p->AddCash(10000);
    }
}

void ValueMoney(s32, wchar_t* out, s32 size)
{
    Player* p = Local();
    swprintf(out, L"$%d", p ? p->mScores.mMoney.get_value() : 0);
}

void AdjustHealth(s32, s32 dir)
{
    SetHealth(GetHealth() + dir * 10);
}

void ActionHealth(s32)
{
    Ped* ped = LocalPed();
    if (ped)
    {
        ped->SetFullHealth();
    }
}

void ValueHealth(s32, wchar_t* out, s32 size)
{
    swprintf(out, L"%d", GetHealth());
}

bool ToggleArmorGet(s32)
{
    Player* p = Local();
    return p && p->HasPowerUp(power_up_indices::Armor_3);
}

void ToggleArmorSet(s32, bool on)
{
    Player* p = Local();
    if (p)
    {
        p->mPowerUpTimers[power_up_indices::Armor_3] = on ? 10 : 0;
    }
}

void AdjustWanted(s32, s32 dir)
{
    SetWantedStars(GetWantedStars() + dir);
}

void ActionWanted(s32)
{
    SetWantedStars(0);
}

void ValueWanted(s32, wchar_t* out, s32 size)
{
    swprintf(out, L"%d", GetWantedStars());
}

bool ToggleFreezeGet(s32)
{
    return sFreezeWanted;
}

void ToggleFreezeSet(s32, bool on)
{
    sFreezeWanted = on;
    if (on)
    {
        Ped* ped = LocalPed();
        if (ped)
        {
            sFrozenWantedPoints = ped->mWantedPoints;
        }
    }
}

bool ToggleInvulnerableGet(s32)
{
    return sInvulnerable;
}

void ToggleInvulnerableSet(s32, bool on)
{
    SetInvulnerable(on);
}

bool ToggleInvisibleGet(s32)
{
    return sInvisible;
}

void ToggleInvisibleSet(s32, bool on)
{
    SetInvisible(on);
}

void AdjustLives(s32, s32 dir)
{
    Player* p = Local();
    if (p)
    {
        p->mLives.SetValueClamped(p->mLives.get_value() + dir);
    }
}

void ValueLives(s32, wchar_t* out, s32 size)
{
    Player* p = Local();
    swprintf(out, L"%d", p ? p->mLives.get_value() : 0);
}

void AdjustMultiplier(s32, s32 dir)
{
    Player* p = Local();
    if (p)
    {
        p->mMultipliers.SetValueClamped(p->mMultipliers.get_value() + dir);
    }
}

void ValueMultiplier(s32, wchar_t* out, s32 size)
{
    Player* p = Local();
    swprintf(out, L"%d", p ? p->mMultipliers.get_value() : 0);
}

void SetRespectAll(s32 value)
{
    Player* p = Local();
    if (!p || !gGangPool_CA8)
    {
        return;
    }
    for (Gang* g = gGangPool_CA8->FirstGang(); g; g = gGangPool_CA8->NextGang())
    {
        g->SetRespect(p->get_idx(), static_cast<char_type>(value));
    }
}

void ActionRespectMax(s32)
{
    SetRespectAll(100);
}

void ActionRespectZero(s32)
{
    SetRespectAll(0);
}

void AdjustPowerUp(s32, s32 dir)
{
    const s32 count = static_cast<s32>(GTA2_COUNTOF_S(kPowerUpNames));
    sPowerupChoice = (sPowerupChoice + dir + count) % count;
}

void ValuePowerUp(s32, wchar_t* out, s32 size)
{
    if (sPowerupChoice >= 0 && sPowerupChoice < static_cast<s32>(GTA2_COUNTOF_S(kPowerUpNames)))
    {
        wcsncpy(out, kPowerUpNames[sPowerupChoice], size - 1);
        out[size - 1] = 0;
    }
    else
    {
        out[0] = 0;
    }
}

void ActionGivePowerUp(s32)
{
    GivePowerUp(sPowerupChoice);
}

void ActionTeleportWaypoint(s32)
{
#if defined(GTA2_PORT_SDL)
    if (PortMinimap::sWaypoint)
    {
        Teleport(PortMinimap::sWaypointX, PortMinimap::sWaypointY);
    }
#endif
}

void ValueWaypoint(s32, wchar_t* out, s32 size)
{
#if defined(GTA2_PORT_SDL)
    const bool set = PortMinimap::sWaypoint;
#else
    const bool set = false;
#endif
    wcsncpy(out, set ? L"READY" : L"NONE", size - 1);
    out[size - 1] = 0;
}

// ----- vehicles -----
// The style file has no car for some of the numbers (9, 15, 20, 43), and a carriage must be in one of the level's trains: the
// game ends when it is asked for one of them.
bool HasModel(s32 model)
{
    switch (model)
    {
        case car_model_enum::TRAIN:
        case car_model_enum::TRAINCAB:
        case car_model_enum::TRAINFB:
        case car_model_enum::boxcar:
            return false;
    }
    return gGtx_0x106C && gGtx_0x106C->get_car_info_5AA3B0(static_cast<u8>(model)) != NULL;
}

void AdjustModel(s32, s32 dir)
{
    for (s32 i = 0; i < car_model_enum::none; i++)
    {
        sCarModel = (sCarModel + dir + car_model_enum::none) % car_model_enum::none;
        if (HasModel(sCarModel))
        {
            break;
        }
    }
}

void ValueModel(s32, wchar_t* out, s32 size)
{
    if (sCarModel >= 0 && sCarModel < car_model_enum::none)
    {
        swprintf(out, L"%d %s", sCarModel, kModelNames[sCarModel]);
    }
    else
    {
        out[0] = 0;
    }
}

void AdjustSpawnRemap(s32, s32 dir)
{
    sSpawnRemap = Clamp(sSpawnRemap + dir, 0, 15);
}

void ValueSpawnRemap(s32, wchar_t* out, s32 size)
{
    swprintf(out, L"%d", sSpawnRemap);
}

void ActionSpawnCar(s32)
{
    SpawnCar(sCarModel, sSpawnRemap);
}

void ActionFixCar(s32)
{
    RepairCar();
}

void ActionExplodeCar(s32)
{
    Car* car = LocalCar();
    if (car)
    {
        car->HandleCarExplosion(explosion_type::item_19);
    }
}

bool ToggleEngineGet(s32)
{
    return sEngineOff;
}

void ToggleEngineSet(s32, bool on)
{
    sEngineOff = on;
    if (!on)
    {
        Car* car = LocalCar();
        if (car && car->mEngineStatus == car_engine_status::off_1)
        {
            car->StartEngine();
        }
    }
}

bool ToggleCarInvulnerableGet(s32)
{
    return sCarInvulnerable;
}

void ToggleCarInvulnerableSet(s32, bool on)
{
    sCarInvulnerable = on;
}

void AdjustVehRemap(s32, s32 dir)
{
    Car* car = LocalCar();
    if (!car || !gGtx_0x106C)
    {
        return;
    }
    car_info* pInfo = gGtx_0x106C->get_car_info_5AA3B0(static_cast<u8>(car->mCarInfoIdx));
    if (!pInfo || pInfo->num_remaps == 0)
    {
        return;
    }
    sVehRemap = (sVehRemap + dir + pInfo->num_remaps) % pInfo->num_remaps;
    car->SetCarRemap(pInfo->remap[sVehRemap]);
}

void ValueVehRemap(s32, wchar_t* out, s32 size)
{
    Car* car = LocalCar();
    car_info* pInfo = car && gGtx_0x106C ? gGtx_0x106C->get_car_info_5AA3B0(static_cast<u8>(car->mCarInfoIdx)) : NULL;
    if (!pInfo || pInfo->num_remaps == 0)
    {
        wcsncpy(out, L"-", size - 1);
        out[size - 1] = 0;
        return;
    }
    swprintf(out, L"%d/%d", sVehRemap + 1, static_cast<s32>(pInfo->num_remaps));
}

// ----- weapons -----
void AdjustWeapon(s32, s32 dir)
{
    const s32 count = static_cast<s32>(GTA2_COUNTOF_S(kWeaponNames));
    sWeaponChoice = (sWeaponChoice + dir + count) % count;
}

void ValueWeapon(s32, wchar_t* out, s32 size)
{
    if (sWeaponChoice >= 0 && sWeaponChoice < static_cast<s32>(GTA2_COUNTOF_S(kWeaponNames)))
    {
        wcsncpy(out, kWeaponNames[sWeaponChoice], size - 1);
        out[size - 1] = 0;
    }
    else
    {
        out[0] = 0;
    }
}

void ActionGiveWeapon(s32)
{
    GiveWeapon(sWeaponChoice, -1);
}

void ActionGiveAllWeapons(s32)
{
    for (s32 kind = 0; kind < static_cast<s32>(GTA2_COUNTOF_S(kWeaponNames)); kind++)
    {
        GiveWeapon(kind, -1);
    }
}

void AdjustAmmo(s32, s32 dir)
{
    Player* p = Local();
    Weapon* w = p ? p->GetCurrPlayerWeapon() : NULL;
    if (!w)
    {
        return;
    }
    const s32 kind = w->GetWeaponType();
    if (kind < 0 || kind >= 28)
    {
        return;
    }
    const s32 maxClips = max_ammo_capacity[kind];
    s32 clips = w->is_infinite_ammo() ? maxClips : w->get_ammo_clips();
    clips = Clamp(clips + dir, 0, maxClips);
    w->set_ammo_clips(static_cast<u8>(clips));
}

void ValueAmmo(s32, wchar_t* out, s32 size)
{
    Player* p = Local();
    Weapon* w = p ? p->GetCurrPlayerWeapon() : NULL;
    if (!w)
    {
        wcsncpy(out, L"-", size - 1);
    }
    else if (w->is_infinite_ammo())
    {
        wcsncpy(out, L"INF", size - 1);
    }
    else
    {
        swprintf(out, L"%d", static_cast<s32>(w->get_ammo_clips()));
    }
    out[size - 1] = 0;
}

bool ToggleInfiniteAmmoGet(s32)
{
    return sInfiniteAmmo;
}

void ToggleInfiniteAmmoSet(s32, bool on)
{
    sInfiniteAmmo = on;
    Player* p = Local();
    if (!p)
    {
        return;
    }
    for (s32 i = 0; i < 28; i++)
    {
        Weapon* w = p->mWeapons[i];
        if (!w)
        {
            continue;
        }
        if (on)
        {
            w->set_infinite_ammo();
        }
        else if (w->is_infinite_ammo())
        {
            w->SetAmmo(static_cast<u16>(max_ammo_capacity[i]) * 10);
        }
    }
}

bool ToggleInstantReloadGet(s32)
{
    return sInstantReload;
}

void ToggleInstantReloadSet(s32, bool on)
{
    sInstantReload = on;
}

// ----- native cheats -----
void ClearAllCheats()
{
    for (s32 i = 0; i < static_cast<s32>(GTA2_COUNTOF(kCheats)); i++)
    {
        *kCheats[i].mpFlag = false;
    }
}

bool CheatGet(s32 idx)
{
    return PortSettings::SeukoCheats() && idx >= 0 && idx < static_cast<s32>(GTA2_COUNTOF(kCheats)) && *kCheats[idx].mpFlag;
}

void CheatSet(s32 idx, bool on)
{
    if (!PortSettings::SeukoCheats() || idx < 0 || idx >= static_cast<s32>(GTA2_COUNTOF(kCheats)))
    {
        return;
    }
    *kCheats[idx].mpFlag = on;
    // The game applies its cheats at the level's start (Game::BootGame): apply the change now.
    Player* p = Local();
    if (on && p)
    {
        p->ApplyCheats();
    }
}

void ActionResetCheats(s32)
{
    ClearAllCheats();
}

// ----- misc -----
void ActionQuickSave(s32)
{
    if (!PortSaveAny::BlockedReason())
    {
        PortSaveAny::SaveSelected();
    }
}

void ValueQuickSave(s32, wchar_t* out, s32 size)
{
    const wchar_t* pWhy = PortSaveAny::BlockedReason();
    if (pWhy)
    {
        wcsncpy(out, pWhy, size - 1);
        out[size - 1] = 0;
    }
    else
    {
        wcsncpy(out, L"READY", size - 1);
        out[size - 1] = 0;
    }
}

void ActionUnlockLevels(s32)
{
    if (gPlyDat)
    {
        gPlyDat->UnlockAllStages();
        gPlyDat->UnlockStage(2, 2);
    }
}

// ---- the pages ---------------------------------------------------------------------------------------------------

enum RowKind
{
    kPage,
    kAction,
    kToggle,
    kAdjust,
};

struct Row
{
    const wchar_t* mLabel;
    RowKind mKind;
    s32 mArg = 0;
    bool (*mGet)(s32) = NULL;
    void (*mSet)(s32, bool) = NULL;
    void (*mAdjust)(s32, s32) = NULL;
    void (*mAction)(s32) = NULL;
    void (*mValue)(s32, wchar_t*, s32) = NULL;
};

const Row kMainRows[] = {
    {.mLabel = L"PLAYER", .mKind = kPage, .mArg = kPlayerPage},
    {.mLabel = L"VEHICLES", .mKind = kPage, .mArg = kVehiclesPage},
    {.mLabel = L"WEAPONS", .mKind = kPage, .mArg = kWeaponsPage},
    {.mLabel = L"NATIVE CHEATS", .mKind = kPage, .mArg = kCheatsPage},
    {.mLabel = L"MISC", .mKind = kPage, .mArg = kMiscPage},
};

const Row kPlayerRows[] = {
    {.mLabel = L"MONEY", .mKind = kAdjust, .mAdjust = AdjustMoney, .mAction = ActionMoney, .mValue = ValueMoney},
    {.mLabel = L"HEALTH", .mKind = kAdjust, .mAdjust = AdjustHealth, .mAction = ActionHealth, .mValue = ValueHealth},
    {.mLabel = L"ARMOR", .mKind = kToggle, .mGet = ToggleArmorGet, .mSet = ToggleArmorSet},
    {.mLabel = L"WANTED LEVEL", .mKind = kAdjust, .mAdjust = AdjustWanted, .mAction = ActionWanted, .mValue = ValueWanted},
    {.mLabel = L"FREEZE WANTED LEVEL", .mKind = kToggle, .mGet = ToggleFreezeGet, .mSet = ToggleFreezeSet},
    {.mLabel = L"INVULNERABILITY", .mKind = kToggle, .mGet = ToggleInvulnerableGet, .mSet = ToggleInvulnerableSet},
    {.mLabel = L"INVISIBILITY", .mKind = kToggle, .mGet = ToggleInvisibleGet, .mSet = ToggleInvisibleSet},
    {.mLabel = L"LIVES", .mKind = kAdjust, .mAdjust = AdjustLives, .mValue = ValueLives},
    {.mLabel = L"MULTIPLIER", .mKind = kAdjust, .mAdjust = AdjustMultiplier, .mValue = ValueMultiplier},
    {.mLabel = L"MAX GANG RESPECT", .mKind = kAction, .mAction = ActionRespectMax},
    {.mLabel = L"RESET GANG RESPECT", .mKind = kAction, .mAction = ActionRespectZero},
    {.mLabel = L"POWER-UP", .mKind = kAdjust, .mAdjust = AdjustPowerUp, .mValue = ValuePowerUp},
    {.mLabel = L"GIVE POWER-UP", .mKind = kAction, .mAction = ActionGivePowerUp},
    {.mLabel = L"TELEPORT TO WAYPOINT", .mKind = kAction, .mAction = ActionTeleportWaypoint, .mValue = ValueWaypoint},
};

const Row kVehicleRows[] = {
    {.mLabel = L"VEHICLE MODEL", .mKind = kAdjust, .mAdjust = AdjustModel, .mValue = ValueModel},
    {.mLabel = L"SPAWN REMAP", .mKind = kAdjust, .mAdjust = AdjustSpawnRemap, .mValue = ValueSpawnRemap},
    {.mLabel = L"SPAWN VEHICLE", .mKind = kAction, .mAction = ActionSpawnCar},
    {.mLabel = L"FIX VEHICLE", .mKind = kAction, .mAction = ActionFixCar},
    {.mLabel = L"EXPLODE VEHICLE", .mKind = kAction, .mAction = ActionExplodeCar},
    {.mLabel = L"ENGINE OFF", .mKind = kToggle, .mGet = ToggleEngineGet, .mSet = ToggleEngineSet},
    {.mLabel = L"VEHICLE INVULNERABLE", .mKind = kToggle, .mGet = ToggleCarInvulnerableGet, .mSet = ToggleCarInvulnerableSet},
    {.mLabel = L"VEHICLE REMAP", .mKind = kAdjust, .mAdjust = AdjustVehRemap, .mValue = ValueVehRemap},
};

const Row kWeaponRows[] = {
    {.mLabel = L"WEAPON", .mKind = kAdjust, .mAdjust = AdjustWeapon, .mValue = ValueWeapon},
    {.mLabel = L"GIVE WEAPON", .mKind = kAction, .mAction = ActionGiveWeapon},
    {.mLabel = L"GIVE ALL WEAPONS", .mKind = kAction, .mAction = ActionGiveAllWeapons},
    {.mLabel = L"AMMO", .mKind = kAdjust, .mAdjust = AdjustAmmo, .mValue = ValueAmmo},
    {.mLabel = L"INFINITE AMMO", .mKind = kToggle, .mGet = ToggleInfiniteAmmoGet, .mSet = ToggleInfiniteAmmoSet},
    {.mLabel = L"INSTANT RELOAD", .mKind = kToggle, .mGet = ToggleInstantReloadGet, .mSet = ToggleInstantReloadSet},
};

#define MODMENU_CHEAT_ROW(i) {.mLabel = kCheats[i].mName, .mKind = kToggle, .mArg = i, .mGet = CheatGet, .mSet = CheatSet}
const Row kCheatRows[] = {
    MODMENU_CHEAT_ROW(0),  MODMENU_CHEAT_ROW(1),  MODMENU_CHEAT_ROW(2),  MODMENU_CHEAT_ROW(3),  MODMENU_CHEAT_ROW(4),
    MODMENU_CHEAT_ROW(5),  MODMENU_CHEAT_ROW(6),  MODMENU_CHEAT_ROW(7),  MODMENU_CHEAT_ROW(8),  MODMENU_CHEAT_ROW(9),
    MODMENU_CHEAT_ROW(10), MODMENU_CHEAT_ROW(11), MODMENU_CHEAT_ROW(12), MODMENU_CHEAT_ROW(13), MODMENU_CHEAT_ROW(14),
    MODMENU_CHEAT_ROW(15), MODMENU_CHEAT_ROW(16), MODMENU_CHEAT_ROW(17), MODMENU_CHEAT_ROW(18), MODMENU_CHEAT_ROW(19),
    MODMENU_CHEAT_ROW(20), MODMENU_CHEAT_ROW(21), MODMENU_CHEAT_ROW(22), MODMENU_CHEAT_ROW(23), MODMENU_CHEAT_ROW(24),
    {.mLabel = L"RESET ALL CHEATS", .mKind = kAction, .mAction = ActionResetCheats},
};
#undef MODMENU_CHEAT_ROW

const Row kMiscRows[] = {
    {.mLabel = L"QUICK SAVE", .mKind = kAction, .mAction = ActionQuickSave, .mValue = ValueQuickSave},
    {.mLabel = L"UNLOCK ALL LEVELS", .mKind = kAction, .mAction = ActionUnlockLevels},
};

struct Page
{
    const wchar_t* mTitle;
    const Row* mRows;
    s32 mCount;
};

const Page kPages[kNumPages] = {
    {L"MOD MENU", kMainRows, static_cast<s32>(GTA2_COUNTOF(kMainRows))},
    {L"PLAYER", kPlayerRows, static_cast<s32>(GTA2_COUNTOF(kPlayerRows))},
    {L"VEHICLES", kVehicleRows, static_cast<s32>(GTA2_COUNTOF(kVehicleRows))},
    {L"WEAPONS", kWeaponRows, static_cast<s32>(GTA2_COUNTOF(kWeaponRows))},
    {L"NATIVE CHEATS", kCheatRows, static_cast<s32>(GTA2_COUNTOF(kCheatRows))},
    {L"MISC", kMiscRows, static_cast<s32>(GTA2_COUNTOF(kMiscRows))},
};

s32 RowCount(s32 page)
{
    return page >= 0 && page < kNumPages ? kPages[page].mCount : 0;
}

// ---- input -------------------------------------------------------------------------------------------------------

bool KeyDown(DWORD dik)
{
#if defined(GTA2_PORT_SDL)
    return port_DikHeld(dik);
#elif defined(_WIN32)
    const UINT vk = MapVirtualKeyA(dik, MAPVK_VSC_TO_VK);
    return vk && (GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0;
#else
    (void)dik;
    return false;
#endif
}

bool sKeyWasDown[256];

bool Edge(DWORD dik)
{
    const s32 i = static_cast<s32>(dik & 0xFF);
    const bool now = KeyDown(dik);
    const bool hit = now && !sKeyWasDown[i];
    sKeyWasDown[i] = now;
    return hit;
}

void MoveSel(s32 dir)
{
    const s32 count = RowCount(sPage);
    if (count <= 0)
    {
        sSel[sPage] = 0;
        return;
    }
    sSel[sPage] = (sSel[sPage] + dir + count) % count;
}

const Row* SelectedRow()
{
    const s32 count = RowCount(sPage);
    if (count <= 0 || sSel[sPage] < 0 || sSel[sPage] >= count)
    {
        return NULL;
    }
    return &kPages[sPage].mRows[sSel[sPage]];
}

void Activate()
{
    const Row* pRow = SelectedRow();
    if (!pRow)
    {
        return;
    }
    switch (pRow->mKind)
    {
        case kPage:
            sPage = Clamp(pRow->mArg, 0, kNumPages - 1);
            sSel[sPage] = 0;
            break;
        case kToggle:
            if (pRow->mGet && pRow->mSet)
            {
                pRow->mSet(pRow->mArg, !pRow->mGet(pRow->mArg));
            }
            break;
        default:
            if (pRow->mAction)
            {
                pRow->mAction(pRow->mArg);
            }
            break;
    }
}

void Adjust(s32 dir)
{
    const Row* pRow = SelectedRow();
    if (!pRow)
    {
        return;
    }
    if (pRow->mKind == kAdjust && pRow->mAdjust)
    {
        pRow->mAdjust(pRow->mArg, dir);
    }
    else if (pRow->mKind == kToggle && pRow->mGet && pRow->mSet)
    {
        pRow->mSet(pRow->mArg, !pRow->mGet(pRow->mArg));
    }
}

void Back()
{
    if (sPage != kMainPage)
    {
        sPage = kMainPage;
    }
    else
    {
        sOpen = false;
    }
}

// ---- drawing -----------------------------------------------------------------------------------------------------
// One quad from (x0, y0) to (x1, y1) in screen pixels, blended (colours r | g << 8 | b << 16 | a << 24).
void Quad(f32 x0, f32 y0, f32 x1, f32 y1, u32 rgba)
{
    const f32 xyuv[24] = {x0, y0, 0, 0, x1, y0, 0, 0, x1, y1, 0, 0, x0, y0, 0, 0, x1, y1, 0, 0, x0, y1, 0, 0};
    const u32 colours[6] = {rgba, rgba, rgba, rgba, rgba, rgba};
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, 6);
}

void Border(f32 x0, f32 y0, f32 x1, f32 y1, f32 t, u32 rgba)
{
    Quad(x0, y0, x1, y0 + t, rgba);
    Quad(x0, y1 - t, x1, y1, rgba);
    Quad(x0, y0 + t, x0 + t, y1 - t, rgba);
    Quad(x1 - t, y0 + t, x1, y1 - t, rgba);
}

// A glyph's pixels in the HUD's style font, the same lookup DrawString uses (the port's GetMaxTextWidth returns a
// fixed 16 px per glyph for the style fonts, an upper bound only — the menu's layout needs the real widths).
bool GlyphSize(u16 font, wchar_t ch, s32* pW, s32* pH)
{
    if (ch == L' ' || ch == L'\n' || ch == L'#' || !gGtx_0x106C)
    {
        return false;
    }
    if (font >= 0x65 && font <= 107)
    {
        *pW = 16;
        if (pH)
        {
            *pH = 16;
        }
        return true;
    }
    if (font >= 0xC9 && font <= 203)
    {
        *pW = 32;
        if (pH)
        {
            *pH = 32;
        }
        return true;
    }
    if (ch < 33 || ch > 126)
    {
        return false;
    }
    const u16 rel = gGtx_0x106C->GetSpriteIdxFromFont(font, static_cast<s16>(ch - 33));
    const u16 trueIdx = gGtx_0x106C->GetSpriteTrueIndex(sprite_types_enum::font_7, rel);
    const sprite_index* pIdx = gGtx_0x106C->get_sprite_index(trueIdx);
    if (!pIdx)
    {
        return false;
    }
    *pW = pIdx->mWidth;
    if (pH)
    {
        *pH = pIdx->mHeight;
    }
    return true;
}

s32 MeasureRaw(const wchar_t* pText, u16 font)
{
    if (!pText || !*pText || !gGtx_0x106C)
    {
        return 0;
    }
    const s32 space = gGtx_0x106C->GetSpaceCharWidth(&font);
    s32 w = 0;
    for (const wchar_t* p = pText; *p; p++)
    {
        if (*p == L' ')
        {
            w += space;
            continue;
        }
        s32 gw = 0;
        if (GlyphSize(font, *p, &gw, NULL))
        {
            w += gw;
        }
    }
    return w;
}

s32 GlyphHeight(u16 font)
{
    s32 h = 0;
    for (wchar_t ch = 33; ch < 127; ch++)
    {
        s32 gw = 0, gh = 0;
        if (GlyphSize(font, ch, &gw, &gh) && gh > h)
        {
            h = gh;
        }
    }
    return h > 0 ? h : 16;
}

bool RowValueText(const Row& row, wchar_t* out, s32 size)
{
    out[0] = 0;
    if (row.mValue)
    {
        row.mValue(row.mArg, out, size);
    }
    else if (row.mKind == kToggle && row.mGet)
    {
        const wchar_t* pText = PortSettings::Translate(row.mGet(row.mArg) ? L"ON" : L"OFF");
        wcsncpy(out, pText, size - 1);
        out[size - 1] = 0;
    }
    return out[0] != 0;
}

f32 Text(f32 x, f32 y, const wchar_t* pText, f32 scale, f32 ui)
{
    if (!pText || !*pText)
    {
        return 0.0f;
    }
    DrawString(pText, Fix16(x), Fix16(y), static_cast<u16>(gDebugFont), Fix16(ui * scale), palette_types_enum::sprites_2, 0, 0, 0);
    return static_cast<f32>(MeasureRaw(pText, static_cast<u16>(gDebugFont))) * ui * scale;
}
} // namespace

// ---- the public surface ------------------------------------------------------------------------------------------

int GetMoney()
{
    Player* p = Local();
    return p ? p->mScores.mMoney.get_value() : 0;
}

void SetMoney(int money)
{
    Player* p = Local();
    if (p)
    {
        p->mScores.SetMoney(money);
    }
}

int GetHealth()
{
    Ped* ped = LocalPed();
    return ped ? ped->get_health() : 0;
}

void SetHealth(int health)
{
    Ped* ped = LocalPed();
    if (ped)
    {
        ped->set_health(static_cast<s16>(Clamp(health, 0, 100)));
    }
}

int GetWantedStars()
{
    Ped* ped = LocalPed();
    return ped ? ped->get_wanted_star_count() : 0;
}

void SetWantedStars(int stars)
{
    Ped* ped = LocalPed();
    if (!ped)
    {
        return;
    }
    ped->set_wanted_star_count(static_cast<u8>(Clamp(stars, 0, 6)));
    if (sFreezeWanted)
    {
        sFrozenWantedPoints = ped->mWantedPoints;
    }
}

void SetInvulnerable(bool on)
{
    sInvulnerable = on;
    Ped* ped = LocalPed();
    if (ped)
    {
        if (on)
        {
            ped->SetInvulnerable();
        }
        else
        {
            ped->ClearInvulnerable();
        }
    }
}

void SetInvisible(bool on)
{
    sInvisible = on;
    Ped* ped = LocalPed();
    if (ped)
    {
        if (on)
        {
            ped->SetInvisible();
        }
        else
        {
            ped->SetVisible();
        }
    }
}

int GiveWeapon(int weaponKind, int clips)
{
    Player* p = Local();
    if (!p || weaponKind < 0 || weaponKind >= weapon_type::car_bomb)
    {
        return 0;
    }
    Weapon* w = p->mWeapons[weaponKind];
    if (!w)
    {
        return 0;
    }
    const s32 maxClips = max_ammo_capacity[weaponKind];
    if (clips < 0 || clips > maxClips)
    {
        clips = maxClips;
    }
    const bool hadAmmo = p->HasAnyAmmo();
    if (!w->add_ammo_capped(static_cast<u8>(clips)))
    {
        return 0;
    }
    if (!p->mKfWeaponMode && !hadAmmo)
    {
        p->mCurrWeaponIdx = static_cast<s16>(weaponKind);
    }
    return 1;
}

int GivePowerUp(int idx)
{
    Player* p = Local();
    if (!p || !p->mPlayerPed || idx < 0 || idx > power_up_indices::Unused_16)
    {
        return 0;
    }
    return p->CollectPowerUp(idx) ? 1 : 0;
}

int SpawnCar(int model, int remap)
{
    Player* p = Local();
    Ped* ped = LocalPed();
    if (!p || !ped || !gCarManager_6C || model < 0 || model >= car_model_enum::none)
    {
        return 0;
    }
    if (!HasModel(model))
    {
        return 0;
    }
    if (ped->get_car())
    {
        return 0; // as the original: on foot only (in a car the player's spot is the car's)
    }
    Fix16 x, y, z;
    p->get_pos(&x, &y, &z);
    // A block and a half ahead of the player: on his spot the car lands on him (and a tank crushes him).
    const Fix16 ahead(1.5f);
    x += Ang16::sine(ped->mFacingAngle) * ahead;
    y += Ang16::cosine(ped->mFacingAngle) * ahead;
    Car* pCar = gCarManager_6C->SpawnCarAtCorrectZ(x, y, ped->mFacingAngle, model);
    if (!pCar)
    {
        return 0;
    }
    if (remap >= 0 && gGtx_0x106C)
    {
        car_info* pInfo = gGtx_0x106C->get_car_info_5AA3B0(static_cast<u8>(model));
        if (pInfo && remap < pInfo->num_remaps)
        {
            pCar->SetCarRemap(pInfo->remap[remap]);
        }
    }
    return 1;
}

int RepairCar()
{
    Car* car = LocalCar();
    if (!car)
    {
        return 0;
    }
    car->RepairDamage();
    return 1;
}

bool GetPlayerPos(float* pX, float* pY, float* pZ)
{
    Player* p = Local();
    if (!p || !p->mPlayerPed)
    {
        return false;
    }
    Fix16 x, y, z;
    p->get_pos(&x, &y, &z);
    if (pX)
    {
        *pX = x.AsFloat();
    }
    if (pY)
    {
        *pY = y.AsFloat();
    }
    if (pZ)
    {
        *pZ = z.AsFloat();
    }
    return true;
}

bool Teleport(float x, float y)
{
    Ped* ped = LocalPed();
    if (!ped)
    {
        return false;
    }
    ped->TeleportToCoord(Fix16(x), Fix16(y));
    return true;
}

u32 InputWord(u32 inputs)
{
    return sOpen ? 0u : inputs;
}

void AfterStep()
{
    // The DirectX build has no compat/src/main.cpp: the plugins load at the first logic step (Load is idempotent).
    static bool sPluginsLoaded;
    if (!sPluginsLoaded)
    {
        sPluginsLoaded = true;
        PortPlugins::Load();
    }
    const bool f11 = Edge(DIK_F11);
    const bool up = Edge(DIK_LBRACKET) || Edge(DIK_UP);
    const bool down = Edge(DIK_RBRACKET) || Edge(DIK_DOWN);
    const bool left = Edge(DIK_LEFT);
    const bool right = Edge(DIK_RIGHT);
    const bool activate = Edge(DIK_BACKSLASH) || Edge(DIK_RETURN);
    const bool back = Edge(DIK_ESCAPE) || Edge(DIK_BACK);

    // The GAME page's SEUKO MOD / CHEATS switches: off clears the game's cheat flags and keeps them clear.
    if (!PortSettings::SeukoCheats())
    {
        ClearAllCheats();
    }
    // The GAME page's SEUKO MOD switch off: the menu closes and the toggles it pinned go back to off.
    const bool enabled = PortSettings::SeukoMod();
    if (!enabled && (sOpen || sInvulnerable || sInvisible || sFreezeWanted || sInfiniteAmmo || sInstantReload || sCarInvulnerable ||
                     sEngineOff))
    {
        if (sInvulnerable)
        {
            SetInvulnerable(false);
        }
        if (sInvisible)
        {
            SetInvisible(false);
        }
        sFreezeWanted = false;
        sInfiniteAmmo = false;
        sInstantReload = false;
        sCarInvulnerable = false;
        sEngineOff = false;
        sOpen = false;
    }

    const bool inGame = enabled && InGame() && !gFrontend && !PortPauseMenu::IsOpen() && !PortSaves::Replaying();
    if (!inGame)
    {
        sOpen = false;
    }
    else
    {
        if (f11)
        {
            sOpen = !sOpen;
            if (sOpen)
            {
                sPage = kMainPage;
            }
        }
        if (sOpen)
        {
            if (up)
            {
                MoveSel(-1);
            }
            if (down)
            {
                MoveSel(1);
            }
            if (left)
            {
                Adjust(-1);
            }
            if (right)
            {
                Adjust(1);
            }
            if (activate)
            {
                Activate();
            }
            if (back)
            {
                Back();
            }
        }
        Upkeep();
    }
    for (s32 i = 0; i < sNumTicks; i++)
    {
        sTicks[i]();
    }
}

int RegisterTick(void (*pFn)())
{
    if (!pFn)
    {
        return 0;
    }
    for (s32 i = 0; i < sNumTicks; i++)
    {
        if (sTicks[i] == pFn)
        {
            return 1;
        }
    }
    if (sNumTicks >= kMaxTicks)
    {
        return 0;
    }
    sTicks[sNumTicks++] = pFn;
    return 1;
}

void Reset()
{
    sOpen = false;
    sPage = kMainPage;
    for (s32 i = 0; i < kNumPages; i++)
    {
        sSel[i] = 0;
    }
    sInvulnerable = false;
    sInvisible = false;
    sFreezeWanted = false;
    sInfiniteAmmo = false;
    sInstantReload = false;
    sCarInvulnerable = false;
    sEngineOff = false;
}

void Draw()
{
    if (!sOpen || !gViewCamera || !InGame() || gFrontend || PortPauseMenu::IsOpen() || !gGtx_0x106C)
    {
        return;
    }
    const f32 ui = gViewCamera->mUiScale.ToFloat();
    const f32 w = static_cast<f32>(gViewCamera->mScreenPxWidth);
    const f32 h = static_cast<f32>(gViewCamera->mScreenPxHeight);
    if (!(ui > 0.0f) || w < 2.0f || h < 2.0f)
    {
        return;
    }
    const u16 font = static_cast<u16>(gDebugFont);
    const s32 glyphH = GlyphHeight(font);
    const Page& page = kPages[sPage];
    const s32 count = page.mCount;
    const s32 sel = Clamp(sSel[sPage], 0, count > 0 ? count - 1 : 0);

    // The layout is in the HUD's 640x480 design units, scaled by ui to the screen's pixels.
    const f32 screenW = w / ui, screenH = h / ui;
    const f32 pad = 6.0f;
    const f32 gap = 12.0f;
    const f32 leftD = 12.0f, topD = 10.0f, edgeD = 8.0f;

    // The widest label over every page and a value column for the fixed-length values, so the panel keeps its width
    // from page to page; a longer value on the row is shrunk to its column.
    s32 labelMax = 0;
    for (s32 pg = 0; pg < kNumPages; pg++)
    {
        for (s32 i = 0; i < kPages[pg].mCount; i++)
        {
            const s32 lw = MeasureRaw(PortSettings::Translate(kPages[pg].mRows[i].mLabel), font);
            if (lw > labelMax)
            {
                labelMax = lw;
            }
        }
    }
    static const wchar_t* const kValueSamples[] = {L"OFF", L"ON", L"50 STYPE", L"$9999999", L"100/100", L"READY"};
    s32 valueMax = 0;
    for (s32 i = 0; i < static_cast<s32>(GTA2_COUNTOF(kValueSamples)); i++)
    {
        const s32 vw = MeasureRaw(PortSettings::Translate(kValueSamples[i]), font);
        if (vw > valueMax)
        {
            valueMax = vw;
        }
    }

    // Rows 0.8 design units, squeezed (text and all) when the page is taller than the screen: the NATIVE CHEATS page's
    // 28 rows.
    f32 rowScale = 0.8f;
    const f32 titleScale = 1.0f;
    const f32 headerH = glyphH * titleScale + 9.0f;
    const f32 footerH = glyphH * 0.62f + 9.0f;
    const f32 panelMaxH = screenH - topD - edgeD;
    f32 rowH = glyphH * rowScale + 5.0f;
    if (count > 0 && count * rowH > panelMaxH - headerH - footerH)
    {
        rowH = (panelMaxH - headerH - footerH) / count;
        rowScale = (rowH - 3.0f) / glyphH;
        if (rowScale > 0.8f)
        {
            rowScale = 0.8f;
        }
        if (rowScale < 0.4f)
        {
            rowScale = 0.4f;
        }
    }

    // The width is taken at the unsqueezed row scale, so the panel stays the same width on every page (the squeezed
    // NATIVE CHEATS page keeps the room of the others).
    const f32 baseScale = 0.8f;
    f32 designW = pad * 2 + (labelMax + gap) * baseScale + valueMax * baseScale;
    designW = fmaxf(designW, 200.0f);
    const wchar_t* pTitle = PortSettings::Translate(page.mTitle);
    const s32 titleRaw = MeasureRaw(pTitle, font);
    f32 titleUse = titleScale;
    if (titleRaw > 0 && titleRaw * titleUse > designW - pad * 2)
    {
        designW = titleRaw * titleUse + pad * 2;
    }
    const f32 maxW = screenW - leftD - edgeD;
    if (designW > maxW)
    {
        designW = maxW;
    }
    if (titleRaw > 0 && titleRaw * titleUse > designW - pad * 2)
    {
        titleUse = (designW - pad * 2) / titleRaw;
    }
    const wchar_t* pFooter = PortSettings::Translate(L"F11 CLOSE   ARROWS MOVE / CHANGE   ENTER CHOOSE");
    const s32 footerRaw = MeasureRaw(pFooter, font);
    f32 footerScale = 0.62f;
    if (footerRaw > 0 && footerRaw * footerScale > designW - pad * 2)
    {
        footerScale = (designW - pad * 2) / footerRaw;
    }
    if (footerScale < 0.35f)
    {
        footerScale = 0.35f;
    }

    const f32 panelH = headerH + count * rowH + footerH;
    const f32 x0 = leftD * ui, y0 = topD * ui;
    const f32 pw = designW * ui, ph = panelH * ui;

    // Shadow, body, header, accent line, border.
    Quad(x0 + 2.0f * ui, y0 + 2.0f * ui, x0 + pw + 2.0f * ui, y0 + ph + 2.0f * ui, 0x60000000u);
    Quad(x0, y0, x0 + pw, y0 + ph, 0xE6221410u);
    Quad(x0, y0, x0 + pw, y0 + headerH * ui, 0xE67A4A2Au);
    Quad(x0, y0 + (headerH - 1.5f) * ui, x0 + pw, y0 + headerH * ui, 0xF0D88C5Au);
    Border(x0, y0, x0 + pw, y0 + ph, 1.5f * ui, 0xE69A5F35u);
    Text(x0 + pad * ui, y0 + (headerH - glyphH * titleUse) * 0.5f * ui, pTitle, titleUse, ui);

    for (s32 i = 0; i < count; i++)
    {
        const Row& row = page.mRows[i];
        const f32 ry = y0 + (headerH + i * rowH) * ui;
        const f32 rh = rowH * ui;
        if (i == sel)
        {
            Quad(x0 + 2.0f * ui, ry, x0 + pw - 2.0f * ui, ry + rh - 1.0f * ui, 0xE6924C32u);
            Quad(x0 + 2.0f * ui, ry, x0 + 5.0f * ui, ry + rh - 1.0f * ui, 0xF03CC8FFu);
            Border(x0 + 2.0f * ui, ry, x0 + pw - 2.0f * ui, ry + rh - 1.0f * ui, 1.0f * ui, 0xC0F0A870u);
        }
        else if (i & 1)
        {
            Quad(x0 + 2.0f * ui, ry, x0 + pw - 2.0f * ui, ry + rh - 1.0f * ui, 0x14FFFFFFu);
        }
        const wchar_t* pLabel = PortSettings::Translate(row.mLabel);
        const f32 ty = ry + (rh - glyphH * rowScale * ui) * 0.5f;
        Text(x0 + pad * ui, ty, pLabel, rowScale, ui);
        wchar_t value[64];
        if (RowValueText(row, value, static_cast<s32>(GTA2_COUNTOF(value))))
        {
            // Right-aligned in the panel's value column; shrunk where the label's real width and the value together
            // are wider than the row.
            const f32 valueRight = x0 + (designW - pad) * ui;
            const s32 vraw = MeasureRaw(value, font);
            f32 vs = rowScale;
            const f32 avail = (designW - pad * 2) * ui - MeasureRaw(pLabel, font) * rowScale * ui - 6.0f * ui;
            if (vraw > 0 && vraw * vs * ui > avail)
            {
                vs = fmaxf(0.35f, avail / (vraw * ui));
            }
            Text(valueRight - vraw * vs * ui, ty, value, vs, ui);
        }
    }

    const f32 footerW = footerRaw * footerScale * ui;
    Text(x0 + (pw - footerW) * 0.5f, y0 + (headerH + count * rowH + (footerH - glyphH * footerScale) * 0.5f) * ui, pFooter,
         footerScale, ui);
}
} // namespace PortModMenu
