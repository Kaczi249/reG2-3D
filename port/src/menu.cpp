#include "menu.hpp"
// reG2-3D (turn 1011): MENU STYLE NEW's shell; its pages are menu_modern.inl, included below
#include "menu_shell.hpp"
// reG2-3D (docs-3d/UPSTREAM-3D.md): use the separate pause-menu presentation layer.
#include "pause_menu_gta2.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE ANYWHERE's slot line
#include "saveany.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the GAMEPAD LAYOUT page's pad picture and its labels
#include "pad_layout.hpp"
// reG2-3D: ListSaves, after SAVE GAME
#include "options_menu.hpp"
#include "pause_menu.hpp"
#include "Draw.hpp"
#include "Frontend.hpp"
#include "Function.hpp"
#include "Globals.hpp"
// reG2-3D: gGameSession (the profile the saves are deleted from)
#include "GameSession.hpp"
#include "InputRecorder_67F8B0.hpp"
#include "KeyboardLayout.hpp"
#include "input.hpp"
#include "prompts.hpp"
#include "registry.hpp"
#include "settings.hpp"
#include "xr_session.hpp" // reG2-3D (PLAN-VR)
#include "TextTable.hpp"
#include "languages.hpp"
// reG2-3D (turn 1012): the main menu's pages read the players and the score tables (menu_front.inl)
#include "PlyDat.hpp"
EXTERN_GLOBAL(bool, bIsFrench); // Source/debug.hpp
EXTERN_GLOBAL(u8, bIsLeftRightLoopEnabled); // Source/Frontend.cpp: a value steps round from its last choice to its first
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <vector>
#if defined(GTA2_TOUCH_CONTROLS) // reG2-3D (turn 1000)
    #include "touch_controls.hpp"
#endif

// No std::wstring: with -fshort-wchar its traits would call the C library's 4-byte wide functions.

bool port_GameRunning();
#if defined(GTA2_PORT_SDL)
bool port_PadMode();
int port_GetPadBinding(int control);
void port_SetPadBinding(int control, int code);
int port_DefaultPadBinding(int control);
int port_GetAltBinding(int control);
void port_SetAltBinding(int control, int code);
int port_DefaultAltBinding(int control);
unsigned long port_ControlKey(int control); // reG2-3D
int port_KeyLetter(int dik);
int port_KeyChar(int dik);
void port_CaptureStart();
int port_CapturedKey();
int port_CapturedPad();
bool port_MouseMode();
bool port_TakeMouse(float* pX, float* pY, int* pLeft, int* pRight, int* pWheel);
bool port_MouseLeftDown();
// reG2-3D (docs-3d/UPSTREAM-3D.md): the pointer's place and whether it moved this frame, for the tab bar's hover.
void port_MousePos(float* pX, float* pY);
unsigned long long port_MouseMovedFrame();
unsigned port_FrameCount();
bool port_DeferRegistrySaves(bool defer);
#endif

namespace PortMenu
{
// reG2-3D (turn 1011): a click on a pause tab, for MENU STYLE NEW's mouse (menu_modern.inl) too
Result ClickTab(s32 tab);

namespace
{
using PortSettings::Translate;
using PortSettings::TranslatePlural;

enum Page
{
    kMainPage,
    // reG2-3D: the six options pages, in the order both menus list them
    kGamePage,
    kGraphicsPage,
    kCameraPage,
    kDisplayPage,
    kSoundPage,
    kControlsPage,
    // reG2-3D (turn 997): CONTROLS's categories — GENERAL (the scheme, the mouse and the punch) and PAD (the rumble,
    // the DualSense effects and the analogue feel); the CONTROLS page is the list of categories now
    kGeneralPage,
    kPadPage,
    // reG2-3D: the subpages, opened by a row at the bottom of their parent page (Back goes back there)
    kPlayerPage,      // GAME: PLAY and BLOOD & GORE
    kWorldPage,       // GAME: TIME OF DAY and WEATHER
    kEffectsPage,     // GRAPHICS: post effects and EXPLOSIONS
    kKeyBindingsPage, // CONTROLS: the key and pad bindings
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): CONTROLS: the pad's picture and its controls' functions
    kPadLayoutPage,
    // reG2-3D (turn 993): CONTROLS's AIMING subpage and DISPLAY's MINIMAP subpage
    kAimingPage,
    kMinimapPage,
    // reG2-3D (PLAN-VR, turn 1104): VIRTUAL REALITY, a page of the options' own list
    kVrPage,
    // reG2-3D (PLAN-VR, turn 1183): the headset's controllers and what they do, a subpage of CONTROLS (MENU STYLE NEW: of VIRTUAL REALITY)
    kVrPadPage,
    kStatsPage,
    kTranscriptPage,
    kMapPage,
    kSavesPage,
    kLoadPage,
    // reG2-3D: DELETE SAVE's question before a saved state is removed
    kDeletePage,
    kQuitPage,
    kPlayersPage,
    kNumPages,
};

enum Kind
{
    kGoTo,
    kSetting,
    kBinding,
    kDefaultKeys,
    kBack,
    kResume,
    kQuit,
    kSave,
    // reG2-3D: the saves page's DELETE SAVE row and the question page's DELETE choice
    kDeleteSave,
    kDeleteConfirm,
    kRetry,
    kContinue,
    kSaveAndQuit,
    kRadio,
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE ANYWHERE's slot line (left / right pick a slot, Enter saves)
    kSaveSlot,
    kPhoto, // reG2-3D (turn 1190): PHOTO MODE
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the GAMEPAD LAYOUT page's view: ON FOOT / IN A CAR
    kPadView,
    kReady,
    kVoteYes,
    kVoteNo,
    // reG2-3D (docs-3d/UPSTREAM-3D.md): distinguish unavailable category content from a spacing gap.
    kUnavailable,
};

struct Item
{
    Kind mKind;
    s32 mArg; // page, setting or control; 1 for a BACK named CANCEL, or a QUIT GAME named QUIT
    bool mGap; // set apart from the item above
    const wchar_t* mTitle; // its group's title above it, in English, NULL if none
};

// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
// A page's items: KEYBINDINGS is the longest (the shown bindings, DEFAULT KEYS and BACK), and a page that outgrew the
// array wrote past it (the pause menu's item list is on the stack, so the count came out as float bits and Draw read
// garbage labels).
// reG2-3D (turn 806): 32 — the CONTROLS page is 19 settings plus GAMEPAD LAYOUT, KEYBINDINGS and BACK
const s32 kMaxItems = 32;

// One item into the page's array, never past its end: a page that grew past kMaxItems loses its last lines instead of
// overwriting the layout that follows it.
void Add(Item* pItems, s32& count, const Item& item)
{
    if (count < kMaxItems)
    {
        pItems[count++] = item;
    }
}

// reG2-3D: the page titles in the order of the Page enum (a subpage row shows its title too)
const wchar_t* const kTitles[kNumPages] = {L"OPTIONS", L"GAME", L"GRAPHICS", L"CAMERA", L"DISPLAY", L"SOUND", L"CONTROLS",
                                           // reG2-3D (turn 997): CONTROLS's GENERAL and PAD categories
                                           L"GENERAL", L"PAD",
                                           L"PLAYER", L"WORLD", L"EFFECTS", L"KEYBINDINGS", L"GAMEPAD LAYOUT",
                                           // reG2-3D (turn 993): CONTROLS's AIMING and DISPLAY's MINIMAP subpages
                                           L"AIMING", L"MINIMAP",
                                           L"VIRTUAL REALITY", L"VR CONTROLLERS", // reG2-3D (PLAN-VR)
                                           L"STATISTICS",
                                           L"MISSION TRANSCRIPT", L"MAP", L"LOAD GAME", L"LOAD GAME", L"DELETE SAVE", L"QUIT GAME",
                                           L"PLAYERS"};

// reG2-3D: the OPTIONS page list (the subpages PLAYER, WORLD, EFFECTS and KEYBINDINGS are not listed; they open from
// their parent page's last rows).
const s32 kOptionPages[] = {kGamePage, kGraphicsPage, kCameraPage, kDisplayPage, kSoundPage, kControlsPage,
#if defined(REG2_VR)
                             kVrPage, // reG2-3D (PLAN-VR)
#endif
};
const s32 kNumOptionPages = GTA2_COUNTOF_S(kOptionPages);

// reG2-3D (PLAN-VR, turn 1109): VIRTUAL REALITY is listed only in a game that plays in the headset
bool PageShown(s32 page)
{
    return (page != kVrPage && page != kVrPadPage) || PortVR::Wanted();
}

// reG2-3D: the page a subpage goes back to (Back in GAME, GRAPHICS or CONTROLS), else the main page.
Page ParentPage(Page page)
{
    switch (page)
    {
        case kPlayerPage:
        case kWorldPage:
            return kGamePage;
        case kEffectsPage:
            return kGraphicsPage;
        case kKeyBindingsPage:
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GAMEPAD LAYOUT is CONTROLS's subpage too
        case kPadLayoutPage:
        case kVrPadPage: // reG2-3D (PLAN-VR, turn 1183)
        // reG2-3D (turn 993): AIMING is CONTROLS's subpage
        case kAimingPage:
        // reG2-3D (turn 997): GENERAL and PAD are CONTROLS's categories
        case kGeneralPage:
        case kPadPage:
            return kControlsPage;
        // reG2-3D (turn 993): MINIMAP is DISPLAY's subpage
        case kMinimapPage:
            return kDisplayPage;
        default:
            return kMainPage;
    }
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT, the port's own control, after the game's 12 and the radio's.
// The game's 12 controls; SCORES: held, a network game's scoreboard (compat/src/pad.cpp), its pad input Back; then the
// radio's, which the pause menu takes (StationKey); SPRINT, the port's own (compat/src/pad.cpp).
const s32 kScoresControl = 12;
const s32 kPreviousStationControl = 13;
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and WEAPON WHEEL, bindings the port reads itself
const s32 kNumControls = 20;
const s32 kSprintControl = 15;
const s32 kWheelControl = 16;
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH, a binding of the port alone (port/src/punch.cpp)
const s32 kPunchControl = 17;
// reG2-3D (turn 741): CAMERA VIEW, the 2D/3D view toggle (V), the pad's R3
const s32 kViewControl = 18;
// reG2-3D (turn 779): AIM, the 3D view's aiming mode: the pad's LT, the right mouse button for the keyboard and mouse
const s32 kAimControl = 19;
// The page's order. SPECIAL 3 does nothing in the game: it keeps its bindings but is not shown. The DirectX build has no
// network game, so no SCORES.
const s32 kShownControls[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 13, 14,
#if defined(GTA2_PORT_SDL)
                              // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and WEAPON WHEEL shown with the controls
                              kSprintControl,
                              kWheelControl,
                              // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): PUNCH shown with the controls
                              kPunchControl,
                              // reG2-3D (turn 741): CAMERA VIEW (the view toggle)
                              kViewControl,
                              // reG2-3D (turn 779): AIM (the 3D view's aiming mode)
                              kAimControl,
                              kScoresControl
#endif
};
const s32 kNumShownControls = GTA2_COUNTOF_S(kShownControls);
// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
static_assert(kNumShownControls + 2 <= kMaxItems, "the KEYBINDINGS page must fit kMaxItems");
// As compat/src/pad.cpp's
const s32 kDefaultControls[kNumControls] = {DIK_UP, DIK_DOWN, DIK_LEFT, DIK_RIGHT, DIK_LCONTROL, DIK_RETURN, DIK_SPACE, DIK_Z,
                                            DIK_X, DIK_C, DIK_LMENU, DIK_RSHIFT, DIK_TAB, DIK_F1, DIK_F2,
                                            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT, WEAPON WHEEL and PUNCH
                                            // (compat/src/pad.cpp's defaults too)
                                            DIK_LSHIFT, DIK_T, DIK_G,
                                            // reG2-3D (turn 741): CAMERA VIEW (V; R3 on the pad)
                                            DIK_V,
                                            // reG2-3D (turn 779): AIM has no keyboard key (the right mouse button on the mouse)
                                            0};
const wchar_t* const kControlNames[kNumControls] = {L"FORWARD", L"BACKWARD", L"LEFT", L"RIGHT", L"ATTACK", L"ENTER OR EXIT",
                                                    L"JUMP OR BRAKE", L"PREVIOUS WEAPON", L"NEXT WEAPON", L"HORN OR TAUNT",
                                                    L"LOOK AROUND", L"SPECIAL 3", L"SCORES", L"PREVIOUS STATION",
                                                    L"NEXT STATION",
                                                    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT, WEAPON WHEEL and PUNCH
                                                    L"SPRINT", L"WEAPON WHEEL", L"PUNCH",
                                                    // reG2-3D (turn 741): the 2D/3D view toggle
                                                    L"CAMERA VIEW",
                                                    // reG2-3D (turn 779): the 3D view's aiming mode
                                                    L"AIM"};
// Pad binding codes (compat/src/pad.cpp): buttons 0 to 11, then the stick and d-pad directions.
const wchar_t* const kPadButtonNames[12] = {L"A", L"B", L"X", L"Y", L"LB", L"RB", L"BACK", L"START", L"L3", L"R3", L"LT", L"RT"};
const s32 kPadB = 1;
const s32 kPadBack = 6;
const s32 kPadStart = 7;
const s32 kPadLeft = 224;
const s32 kPadRight = 225;
const s32 kPadUp = 226;
const s32 kPadDown = 227;
// reG2-3D (turn 907): the left stick's directions (compat/src/pad.cpp's kStickLeft..kStickDown)
const s32 kStickLeft = 228;
const s32 kStickRight = 229;
const s32 kStickUp = 230;
const s32 kStickDown = 231;
// Second key codes (compat/src/port_platform.hpp): a DIK code, a mouse button, a wheel notch.
const s32 kMouseCode = 0x100;
const s32 kWheelUpCode = 0x110;

// A binding's columns, KEYBOARD alone without SDL.
enum Column
{
    kKeyColumn,
    kAltColumn,
    kPadColumn,
    kNumColumns,
};
#if defined(GTA2_PORT_SDL)
const s32 kColumns = kNumColumns;
#else
const s32 kColumns = 1;
#endif
const wchar_t* const kColumnNames[kNumColumns] = {L"KEYBOARD", L"ALTERNATE", L"GAMEPAD"};
// A save's line: its kind, then its money, jobs and date under their headings.
const s32 kSaveColumns = 3;
const wchar_t* const kSaveHeadings[kSaveColumns] = {L"MONEY", L"JOBS", L"DATE"};
// What the kind's column leaves of the page, a job's title cut to fit.
f32 sSaveNameWidth = 200;
const s32 kMaxTexts = 4;
const s32 kTextLength = PortSettings::kValueLength;

// The frontend's user sprites: arrows.
const s16 kLeftArrowSprite = 37;
const s16 kArrowSprite = 38;

Page sPage;
s32 sSelected[kNumPages];
// reG2-3D (docs-3d/UPSTREAM-3D.md): keep the active pause category and its row selection across page navigation.
bool sPauseTabsActive;
// reG2-3D (docs-3d/UPSTREAM-3D.md): the tab bar has the arrows; Enter hands the input to the selected tab's page.
bool sPauseTabBar;
// reG2-3D (turn 1127): the tab the pointer was last over, -1 none: it is lit, and opens on a click.
s32 sPauseTabHover = -1;
PauseTab sPauseTab = kMapTab;
s32 sPauseSelections[kNumPauseTabs];
PortSaves::Entry sSaves[PortSaves::kMaxSaves];
s32 sNumSaves;
// The saves page's city tab, the one under the mouse, and the cities that can be chosen.
s32 sTab;
s32 sTabHover = -1;
bool sTabEnabled[PortSaves::kNumCities];
const wchar_t* const kCities[PortSaves::kNumCities] = {L"DOWNTOWN", L"RESIDENTIAL", L"INDUSTRIAL"};
// reG2-3D: the save row last highlighted in the current city: DELETE SAVE acts on it.
s32 sSaveChoice = -1;
// The save the confirmation page deletes, the page and row it came from, and its name in the question.
PortSaves::Entry sDeleteEntry;
Page sDeleteReturn;
s32 sDeleteReturnRow;
wchar_t sDeleteName[kTextLength];
// The retry checkpoint the pause menu offers.
PortSaves::Checkpoint sRetry;
bool sRestart; // the job or frenzy still runs
s32 sRetryMoney;
long long sRetryTime;
PortSaves::JobName sRetryJob;
s32 sStatRows;
bool sPhoto; // reG2-3D (turn 1190): PHOTO MODE is offered
f32 sTranscript = -1; // MISSION TRANSCRIPT's height, -1 if not offered
bool sMap;             // MAP offered
// The station RADIO shows, NULL without the line.
const wchar_t* sRadio;
// QUIT GAME's choices offered, and why SAVE AND QUIT is greyed, NULL if it is not.
bool sQuitChoices;
const wchar_t* sQuitBlocked;
// A network game's menu (OfferNetwork): READY (1) or NOT READY (2), the open vote.
bool sNetwork;
s32 sReady;
wchar_t sVote[kTextLength];
s32 sColumn; // a Column
s32 sCapturing = -1; // control waiting for a key or pad input
bool sDragging; // a slider's knob, with the left button held
#if !defined(GTA2_PORT_SDL)
char_type sPrevKeys[256];
#endif

// reG2-3D (turn 1011): MENU STYLE NEW (menu_modern.inl): the options' categories have the input (not the settings
// beside them), the category shown last, and the text's size against the classic menu's (TextAt).
bool sSideFocus;
f32 sTextScale = 1.0f;
bool Modern();
s32 ModernFilter(enum Page page, struct Item* pItems, s32 count);
Result ModernBack();
enum Page ModernOptionsPage();

struct KeyName
{
    wchar_t mName[24];
};
std::vector<KeyName> sKeyNames;
u32 sKeyNamesGeneration;

// reG2-3D: a page of settings, each group's title over its first one, then the subpage rows (link1, link2; -1 none)
// and BACK. A group without settings shows nothing. reG2-3D (turn 993): linksFirst puts the subpage rows at the top of the
// page (the GAME page's PLAYER and WORLD), set apart from the settings that follow.
s32 SettingsPage(Item* pItems, const PortSettings::Id* pIds, s32 count, s32 link1 = -1, s32 link2 = -1,
                 bool linksFirst = false)
{
    s32 n = 0;
    const wchar_t* pTitle = NULL;
    // reG2-3D (turn 993): the subpage rows at the top of the page
    if (linksFirst)
    {
        if (link1 >= 0)
        {
            Add(pItems, n, Item{kGoTo, link1, false});
        }
        if (link2 >= 0)
        {
            Add(pItems, n, Item{kGoTo, link2, false});
        }
    }
    for (s32 i = 0; i < count; i++)
    {
        if (PortSettings::IsGroup(pIds[i]))
        {
            pTitle = PortSettings::Name(pIds[i]);
        }
        else if (PortSettings::Listed(pIds[i]))
        {
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            // reG2-3D (turn 993): the first setting after the top links starts set apart from them
            Add(pItems, n, Item{kSetting, pIds[i], linksFirst && n == (link1 >= 0) + (link2 >= 0), pTitle});
            pTitle = NULL;
        }
    }
    // reG2-3D: the subpage rows, set apart from the settings (at the bottom unless linksFirst)
    if (!linksFirst)
    {
        if (link1 >= 0)
        {
            Add(pItems, n, Item{kGoTo, link1, true});
        }
        if (link2 >= 0)
        {
            Add(pItems, n, Item{kGoTo, link2, link1 < 0});
        }
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    // reG2-3D (turn 993): BACK set apart from the last group (the GAME page's SEUKO MOD)
    Add(pItems, n, Item{kBack, 0, linksFirst ? true : (link1 < 0 && link2 < 0)});
    return n;
}

// reG2-3D (turn 1011): the classic menu's items for a page; Items() below takes the rows MENU STYLE NEW's shell stands
// in for out of them.
s32 ClassicItems(Page page, Item* pItems)
{
    const bool inGame = port_GameRunning();
    s32 n = 0;
    switch (page)
    {
        case kMainPage:
            // reG2-3D (docs-3d/UPSTREAM-3D.md): replace the pause root list with category-specific tab contents.
            if (inGame && sPauseTabsActive)
            {
                switch (sPauseTab)
                {
                    // reG2-3D (docs-3d/UPSTREAM-3D.md): the LOAD tab opens the warning page directly; no LOAD GAME row.
                    case kLoadTab:
                        Add(pItems, n, Item{kUnavailable, kLoadTab, false});
                        break;
                    case kBriefTab:
                        Add(pItems, n, sTranscript >= 0 ? Item{kGoTo, kTranscriptPage, false}
                                                        : Item{kUnavailable, kBriefTab, false});
                        break;
                    case kMapTab:
                        Add(pItems, n, sMap ? Item{kGoTo, kMapPage, false} : Item{kUnavailable, kMapTab, false});
                        break;
                    case kStatsTab:
                        Add(pItems, n, sStatRows ? Item{kGoTo, kStatsPage, false}
                                                 : Item{kUnavailable, kStatsTab, false});
                        break;
                    case kOptionsTab:
                        // reG2-3D: the six options pages (no GAME page in a network game)
                        for (s32 i = 0; i < kNumOptionPages; i++)
                        {
                            if ((!sNetwork || kOptionPages[i] != kGamePage) && PageShown(kOptionPages[i]))
                            {
                                Add(pItems, n, Item{kGoTo, kOptionPages[i], false});
                            }
                        }
                        break;
                    case kGameTab:
                        if (sRetry != PortSaves::kNoCheckpoint)
                        {
                            Add(pItems, n, Item{kRetry, 0, false});
                        }
                        Add(pItems, n, Item{kResume, 0, sRetry != PortSaves::kNoCheckpoint});
                        if (sNetwork && sReady)
                        {
                            Add(pItems, n, Item{kReady, 0, false});
                        }
                        if (sNetwork && sVote[0])
                        {
                            Add(pItems, n, Item{kVoteYes, 0, false, sVote});
                            Add(pItems, n, Item{kVoteNo, 0, false});
                        }
                        if (sNetwork)
                        {
                            Add(pItems, n, Item{kGoTo, kPlayersPage, !!sVote[0]});
                        }
                        if (sRadio)
                        {
                            Add(pItems, n, Item{kRadio, 0, false});
                        }
                        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE GAME, a slot picked with left / right
                        if (!sNetwork && PortSaveAny::Enabled())
                        {
                            Add(pItems, n, Item{kSaveSlot, 0, sRadio != NULL});
                        }
                        if (sPhoto) // reG2-3D (turn 1190)
                        {
                            Add(pItems, n, Item{kPhoto, 0, false});
                        }
                        Add(pItems, n, Item{kQuit, 0, true});
                        break;
                    default:
                        break;
                }
                break;
            }
            if (inGame && sRetry != PortSaves::kNoCheckpoint)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kRetry, 0, false});
            }
            if (inGame)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kResume, 0, sRetry != PortSaves::kNoCheckpoint});
            }
            if (inGame && sNetwork && sReady)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kReady, 0, false});
            }
            if (inGame && sNetwork && sVote[0])
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kVoteYes, 0, false, sVote});
                Add(pItems, n, Item{kVoteNo, 0, false});
            }
            if (inGame && sNetwork)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kGoTo, kPlayersPage, !!sVote[0]});
            }
            if (inGame && sRadio)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kRadio, 0, false});
            }
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE GAME in the pause root too
            if (inGame && !sNetwork && PortSaveAny::Enabled())
            {
                Add(pItems, n, Item{kSaveSlot, 0, false});
            }
            if (inGame && sPhoto) // reG2-3D (turn 1190)
            {
                Add(pItems, n, Item{kPhoto, 0, false});
            }
            if (inGame && sMap)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kGoTo, kMapPage, false});
            }
            if (inGame && sStatRows)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kGoTo, kStatsPage, false});
            }
            if (inGame && sTranscript >= 0)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kGoTo, kTranscriptPage, false});
            }
            if (inGame && sNumSaves)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kGoTo, kLoadPage, false});
            }
            // reG2-3D: the six options pages (no GAME page in a network game)
            for (s32 i = 0; i < kNumOptionPages; i++)
            {
                const s32 page = kOptionPages[i];
                // reG2-3D: no GAME page in a network game
                if ((sNetwork && page == kGamePage) || !PageShown(page))
                {
                    continue;
                }
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kGoTo, page, inGame && (page == kGamePage || (sNetwork && page == kGraphicsPage))});
            }
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            Add(pItems, n, Item{inGame ? kQuit : kBack, 0, true});
            break;
        // reG2-3D: GAME opens PLAYER (PLAY, BLOOD & GORE) and WORLD (TIME OF DAY, WEATHER) — at the top of the page
        case kGamePage:
            return SettingsPage(pItems, PortSettings::kGameSettings, PortSettings::kNumGameSettings, kPlayerPage, kWorldPage,
                                true);
        case kPlayerPage:
            return SettingsPage(pItems, PortSettings::kPlayerSettings, PortSettings::kNumPlayerSettings);
        case kWorldPage:
            return SettingsPage(pItems, PortSettings::kWorldSettings, PortSettings::kNumWorldSettings);
        // reG2-3D: GRAPHICS opens EFFECTS (post effects, EXPLOSIONS)
        case kGraphicsPage:
            return SettingsPage(pItems, PortSettings::kGraphicsSettings, PortSettings::kNumGraphicsSettings, kEffectsPage);
        case kEffectsPage:
            return SettingsPage(pItems, PortSettings::kEffectsSettings, PortSettings::kNumEffectsSettings);
        case kCameraPage:
            return SettingsPage(pItems, PortSettings::kCameraSettings, PortSettings::kNumCameraSettings);
        case kVrPage: // reG2-3D (PLAN-VR)
            return SettingsPage(pItems, PortSettings::kVrSettings, PortSettings::kNumVrSettings);
        case kVrPadPage: // reG2-3D (PLAN-VR, turn 1183)
            Add(pItems, n, Item{kPadView, 0, false});
            Add(pItems, n, Item{kBack, 0, true});
            break;
        // reG2-3D (turn 993): DISPLAY opens the MINIMAP subpage (the minimap's own options)
#if defined(GTA2_PORT_SDL)
        case kDisplayPage:
            return SettingsPage(pItems, PortSettings::kDisplaySettings, PortSettings::kNumDisplaySettings, kMinimapPage);
        case kMinimapPage:
            return SettingsPage(pItems, PortSettings::kMinimapSettings, PortSettings::kNumMinimapSettings);
#else
        case kDisplayPage:
            return SettingsPage(pItems, PortSettings::kDisplaySettings, PortSettings::kNumDisplaySettings);
        // reG2-3D (turn 993): the MINIMAP subpage is SDL's only (no minimap options without SDL)
        case kMinimapPage:
            Add(pItems, n, Item{kBack, 0, false});
            return n;
#endif
        case kSoundPage:
            return SettingsPage(pItems, PortSettings::kSoundSettings, PortSettings::kNumSoundSettings);
        // reG2-3D: the EXPLOSIONS and WEATHER pages are the EFFECTS subpage and GAME's WORLD subpage now
        case kStatsPage:
        case kTranscriptPage:
        case kPlayersPage:
        case kMapPage:
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            Add(pItems, n, Item{kBack, 0, false});
            break;
        case kSavesPage:
        {
            // reG2-3D: the city's saves, DELETE SAVE under them and BACK
            bool any = false;
            for (s32 i = 0; i < sNumSaves; i++)
            {
                if (sSaves[i].mMainStage == sTab)
                {
                    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                    Add(pItems, n, Item{kSave, i, false});
                    any = true;
                }
            }
            if (any)
            {
                // reG2-3D: the DELETE SAVE row under the city's saves, then BACK
                Add(pItems, n, Item{kDeleteSave, 0, true});
            }
            Add(pItems, n, Item{kBack, 0, false});
            break;
        }
        // reG2-3D: the DELETE SAVE question, CANCEL first
        case kDeletePage:
            Add(pItems, n, Item{kDeleteConfirm, 0, false});
            Add(pItems, n, Item{kBack, 1, false});
            break;
        case kLoadPage:
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            Add(pItems, n, Item{kContinue, 0, false});
            Add(pItems, n, Item{kBack, 1, false});
            break;
        case kQuitPage:
            if (!sNetwork)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kSaveAndQuit, 0, false});
            }
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            Add(pItems, n, Item{kQuit, 1, false});
            Add(pItems, n, Item{kBack, 1, false});
            break;
        // reG2-3D: CONTROLS is the category list — GENERAL, PAD, AIMING, GAMEPAD LAYOUT and KEYBINDINGS
        case kControlsPage:
#if defined(GTA2_PORT_SDL)
            // reG2-3D (turn 997): the scheme, the mouse and the punch
            Add(pItems, n, Item{kGoTo, kGeneralPage, false});
            // reG2-3D (turn 997): the rumble, the DualSense effects, the analogue feel, the steering and the pedals
            Add(pItems, n, Item{kGoTo, kPadPage, false});
#endif
            // reG2-3D (turn 993): AIMING, the crosshair, the reticle, the aim assist and the 3D shots
            Add(pItems, n, Item{kGoTo, kAimingPage, false});
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GAMEPAD LAYOUT, the pad's picture and its labels
            Add(pItems, n, Item{kGoTo, kPadLayoutPage, false});
            if (PageShown(kVrPadPage)) // reG2-3D (PLAN-VR, turn 1183): the headset's page has no room for a link
            {
                Add(pItems, n, Item{kGoTo, kVrPadPage, false});
            }
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            Add(pItems, n, Item{kGoTo, kKeyBindingsPage, false});
            Add(pItems, n, Item{kBack, 0, true});
            break;
        // reG2-3D (turn 997): CONTROLS's GENERAL category: the scheme, MOUSE AIM, STRAFE ANIMATION and PUNCH
        case kGeneralPage:
#if defined(GTA2_PORT_SDL)
            return SettingsPage(pItems, PortSettings::kGeneralSettings, PortSettings::kNumGeneralSettings);
#else
            Add(pItems, n, Item{kBack, 0, false});
            return n;
#endif
        // reG2-3D (turn 997): CONTROLS's PAD category: VIBRATION, DUALSENSE, ANALOGUE FEEL and its curves
        case kPadPage:
#if defined(GTA2_PORT_SDL)
            return SettingsPage(pItems, PortSettings::kPadSettings, PortSettings::kNumPadSettings);
#else
            Add(pItems, n, Item{kBack, 0, false});
            return n;
#endif
        // reG2-3D (turn 993): CONTROLS's AIMING subpage
        case kAimingPage:
#if defined(GTA2_PORT_SDL)
            return SettingsPage(pItems, PortSettings::kAimingSettings, PortSettings::kNumAimingSettings);
#else
            Add(pItems, n, Item{kBack, 0, false});
            return n;
#endif
        case kKeyBindingsPage:
            for (s32 i = 0; i < kNumShownControls; i++)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
                Add(pItems, n, Item{kBinding, kShownControls[i], false});
            }
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            Add(pItems, n, Item{kDefaultKeys, 0, true});
            Add(pItems, n, Item{kBack, 0, false});
            break;
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GAMEPAD LAYOUT: the view (ON FOOT / IN A CAR), the pad picture
        // and BACK; the picture and the labels are drawn under the rows (PortPadLayout::Draw)
        case kPadLayoutPage:
            Add(pItems, n, Item{kPadView, 0, false});
            Add(pItems, n, Item{kSetting, PortSettings::kPadPicture, false});
            Add(pItems, n, Item{kBack, 0, true});
            break;
        default:
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            Add(pItems, n, Item{kBack, 0, false});
            break;
    }
    return n;
}

// reG2-3D (turn 1011): a page's items: the classic menu's, without the links and BACK rows under MENU STYLE NEW.
s32 Items(Page page, Item* pItems)
{
    const s32 count = ClassicItems(page, pItems);
    return Modern() ? ModernFilter(page, pItems, count) : count;
}

const wchar_t* EnglishName(const Item& item)
{
    switch (item.mKind)
    {
        case kGoTo:
            return kTitles[item.mArg];
        case kSetting:
            return PortSettings::Name(static_cast<PortSettings::Id>(item.mArg));
        case kBinding:
            return kControlNames[item.mArg];
        case kDefaultKeys:
            return L"DEFAULT KEYS";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the GAMEPAD LAYOUT page's view row
        case kPadView:
            return L"VIEW";
        case kResume:
            return L"RESUME";
        case kQuit:
            if (sNetwork)
            {
                return item.mArg ? L"LEAVE" : L"LEAVE GAME";
            }
            return item.mArg ? L"QUIT" : L"QUIT GAME";
        case kSaveAndQuit:
            return L"SAVE AND QUIT";
        case kSave:
            switch (sSaves[item.mArg].mKind)
            {
                case PortSaves::kChurch:
                    return L"CHURCH";
                case PortSaves::kAutosave:
                    return L"AUTOSAVE";
                // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a SAVE ANYWHERE manual slot
                case PortSaves::kManual:
                {
                    static wchar_t sManual[kTextLength];
                    PortSettings::Format(sManual, kTextLength, Translate(L"SLOT %d"), sSaves[item.mArg].mManualSlot);
                    return sManual;
                }
                default:
                    return sSaves[item.mArg].mCheckpoint == PortSaves::kBeforeFrenzy ? L"BEFORE LAST FRENZY" : L"BEFORE LAST JOB";
            }
        case kRetry:
            if (sRestart)
            {
                return sRetry == PortSaves::kBeforeFrenzy ? L"RESTART FRENZY" : L"RESTART JOB";
            }
            return sRetry == PortSaves::kBeforeFrenzy ? L"RETRY FRENZY" : L"RETRY JOB";
        case kContinue:
            return L"CONTINUE";
        case kRadio:
            return L"RADIO";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE ANYWHERE's line and the manual saves in the load list
        case kSaveSlot:
            return L"SAVE GAME";
        case kPhoto: // reG2-3D (turn 1190)
            return L"PHOTO MODE";
        // reG2-3D: the saves page's delete row and the confirmation's choice
        case kDeleteSave:
            return L"DELETE SAVE";
        case kDeleteConfirm:
            return L"DELETE";
        case kReady:
            return sReady == 2 ? L"NOT READY" : L"READY";
        case kVoteYes:
            return L"VOTE YES";
        case kVoteNo:
            return L"VOTE NO";
        // reG2-3D (docs-3d/UPSTREAM-3D.md): name unavailable tab content without making it actionable.
        case kUnavailable:
            switch (item.mArg)
            {
                case kLoadTab:
                    return L"NO SAVED GAMES";
                case kBriefTab:
                    return L"NO MESSAGES YET";
                case kMapTab:
                    return L"MAP UNAVAILABLE";
                default:
                    return L"NO STATISTICS";
            }
        default:
            return item.mArg ? L"CANCEL" : L"BACK";
    }
}

bool JobTitle(const PortSaves::JobName& job, wchar_t* pOut, size_t size);
void FitText(wchar_t* pText, f32 width);

// An item's name; a job checkpoint's is BEFORE: <title>.
const wchar_t* ItemName(const Item& item)
{
    static wchar_t sName[kTextLength];
    wchar_t title[kTextLength - 16];
    const PortSaves::Entry* pSave = item.mKind == kSave ? &sSaves[item.mArg] : NULL;
    if (pSave && pSave->mKind == PortSaves::kRetry && pSave->mCheckpoint == PortSaves::kBeforeJob &&
        JobTitle(pSave->mJob, title, GTA2_COUNTOF(title)))
    {
        PortSettings::Format(sName, kTextLength, Translate(L"BEFORE: %ls"), title);
        FitText(sName, sSaveNameWidth);
        return sName;
    }
#if defined(GTA2_PORT_SDL)
    // MAP with the key that opens it in game, but for the pad, as the hints.
    if (item.mKind == kGoTo && item.mArg == kMapPage && !PadMode())
    {
        PortSettings::Format(sName, kTextLength, Translate(L"MAP (%lc)"), KeyCap(DIK_M));
        return sName;
    }
#endif
    return Translate(EnglishName(item));
}

// reG2-3D: a save's heading for the delete question: CHURCH, AUTOSAVE, SLOT n, BEFORE LAST JOB/FRENZY or
// BEFORE: <job title>.
const wchar_t* SaveTitle(const PortSaves::Entry& save)
{
    static wchar_t sTitle[kTextLength];
    wchar_t title[kTextLength - 16];
    if (save.mKind == PortSaves::kRetry && save.mCheckpoint == PortSaves::kBeforeJob &&
        JobTitle(save.mJob, title, GTA2_COUNTOF(title)))
    {
        PortSettings::Format(sTitle, kTextLength, Translate(L"BEFORE: %ls"), title);
        FitText(sTitle, sSaveNameWidth);
        return sTitle;
    }
    switch (save.mKind)
    {
        case PortSaves::kChurch:
            return Translate(L"CHURCH");
        case PortSaves::kAutosave:
            return Translate(L"AUTOSAVE");
        case PortSaves::kManual:
            PortSettings::Format(sTitle, kTextLength, Translate(L"SLOT %d"), save.mManualSlot);
            return sTitle;
        default:
            return Translate(save.mCheckpoint == PortSaves::kBeforeFrenzy ? L"BEFORE LAST FRENZY" : L"BEFORE LAST JOB");
    }
}

// reG2-3D: the save row of the current city the saves page's DELETE SAVE row acts on.
s32 SaveChoice()
{
    if (sSaveChoice >= 0 && sSaveChoice < sNumSaves && sSaves[sSaveChoice].mMainStage == sTab)
    {
        return sSaveChoice;
    }
    for (s32 i = 0; i < sNumSaves; i++)
    {
        if (sSaves[i].mMainStage == sTab)
        {
            return i;
        }
    }
    return -1;
}

// The key names GTA2 Manager showed: data\keyboard\<lang>_kb.cfg, one name per DirectInput code.
void LoadKeyNames()
{
    static const char* const kFiles[] = {"eng", "fre", "ger", "ita", "spa", "por", "eng"};
    const s32 layout = KeyboardLayout::GetLayout();
    char path[64];
    sprintf(path, "data\\keyboard\\%s_kb.cfg", kFiles[layout >= 0 && layout < 7 ? layout : 0]);
    sKeyNames.clear();
    sKeyNamesGeneration = PortLanguages::Generation();
    FILE* f = fopen(path, "rb");
    if (!f)
    {
        return;
    }
    KeyName line = {};
    size_t len = 0;
    for (int c; (c = fgetc(f)) != EOF;)
    {
        if (c == '\n')
        {
            sKeyNames.push_back(line);
            line = KeyName();
            len = 0;
        }
        else if (c != '\r' && c != '`' && len + 1 < 24)
        {
            line.mName[len++] = static_cast<wchar_t>(static_cast<u8>(c));
        }
    }
    fclose(f);
    // The port's languages: their names for the keys, kn_<DirectInput code in hex> in <code>_ui.txt.
    if (gText_0x14 && PortLanguages::Translated(gText_0x14))
    {
        sKeyNames.resize(256);
        for (s32 dik = 0; dik < 256; dik++)
        {
            char key[8];
            snprintf(key, sizeof(key), "kn_%02X", dik);
            if (const wchar_t* pName = PortLanguages::OwnText(gText_0x14, key))
            {
                wcsncpy(sKeyNames[dik].mName, pName, GTA2_COUNTOF(sKeyNames[dik].mName) - 1);
                sKeyNames[dik].mName[GTA2_COUNTOF(sKeyNames[dik].mName) - 1] = 0;
                gText_0x14->StrToUpper(sKeyNames[dik].mName);
            }
        }
    }
}

void KeyName(s32 dik, wchar_t* pOut)
{
    dik &= 0xFF;
#if defined(GTA2_PORT_SDL)
    // A letter as the keyboard's layout has it, whatever the language.
    if (const int letter = port_KeyLetter(dik))
    {
        pOut[0] = static_cast<wchar_t>(letter);
        pOut[1] = 0;
        return;
    }
#endif
    if (dik < static_cast<s32>(sKeyNames.size()) && sKeyNames[dik].mName[0])
    {
        wcscpy(pOut, sKeyNames[dik].mName);
    }
    else
    {
        PortSettings::Format(pOut, kTextLength, Translate(L"KEY %d"), dik);
    }
}

void PadName(s32 code, wchar_t* pOut)
{
    static const wchar_t* const kDirections[] = {L"LEFT", L"RIGHT", L"UP", L"DOWN"};
    // reG2-3D (turn 911): a direction of the d-pad or of the left stick, named "D-PAD LEFT" / "STICK LEFT"
    if (code >= kPadLeft && code <= kStickDown)
    {
        const bool stick = code >= kStickLeft;
        const s32 dir = stick ? code - kStickLeft : code - kPadLeft;
        PortSettings::Format(pOut, kTextLength, L"%ls %ls", Translate(stick ? L"STICK" : L"D-PAD"), Translate(kDirections[dir]));
    }
    else
    {
        wcscpy(pOut, code >= 0 && code < 12 ? kPadButtonNames[code] : L"-");
    }
}

// The second key column's names, a key's or the mouse's; "-" for none.
void AltName(s32 code, wchar_t* pOut)
{
    if (code >= kWheelUpCode)
    {
        PortSettings::Format(pOut, kTextLength, Translate(L"WHEEL %ls"), code == kWheelUpCode ? L"+" : L"-");
    }
    else if (code > kMouseCode)
    {
        // SDL's buttons 1 to 5 are left, middle, right, back and forward: mouse 1, 3, 2, 4, 5.
        const s32 button = code - kMouseCode;
        PortSettings::Format(pOut, kTextLength, Translate(L"MOUSE %d"), button == 2 ? 3 : (button == 3 ? 2 : button));
    }
    else if (code > 0)
    {
        KeyName(code, pOut);
    }
    else
    {
        wcscpy(pOut, L"-");
    }
}

s32 DefaultKey(s32 control)
{
    return kDefaultControls[control];
}

s32 GetKey(s32 control)
{
#if defined(GTA2_PORT_SDL) // reG2-3D: the key in use, none for a new default that another control has
    return static_cast<s32>(port_ControlKey(control));
#else // reG2-3D: as in reG2
    return gRegistry.Get_Control_Setting(control, DefaultKey(control)) & 0xFF;
#endif
}

void SetKey(s32 control, s32 key)
{
    HKEY hKey;
    if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\DMA Design Ltd\\GTA2\\Control", 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                        &hKey, NULL) != ERROR_SUCCESS)
    {
        return;
    }
    char name[4];
    sprintf(name, "%d", control);
    const DWORD data = static_cast<DWORD>(key);
    RegSetValueExA(hKey, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&data), sizeof(data));
    RegCloseKey(hKey);
}

s32 GetBinding(s32 column, s32 control)
{
#if defined(GTA2_PORT_SDL)
    if (column != kKeyColumn)
    {
        return column == kAltColumn ? port_GetAltBinding(control) : port_GetPadBinding(control);
    }
#endif
    return GetKey(control);
}

void SetBinding(s32 column, s32 control, s32 binding)
{
#if defined(GTA2_PORT_SDL)
    if (column != kKeyColumn)
    {
        column == kAltColumn ? port_SetAltBinding(control, binding) : port_SetPadBinding(control, binding);
        return;
    }
#endif
    SetKey(control, binding);
}

// The game reads the keyboard's bindings when it starts, the pad's at each press.
void ReloadKeys()
{
    if (gInputDevices)
    {
        gInputDevices->get_registry_controls();
    }
}

// A key or pad input already used by another binding moves to the one being changed, keys between both
// keyboard columns too, but a KEYBOARD binding never gets none or a mouse input.
void Bind(s32 column, s32 control, s32 binding)
{
    const s32 old = GetBinding(column, control);
    for (s32 c = 0; c < kColumns; c++)
    {
        for (s32 i = 0; i < kNumControls; i++)
        {
            const bool sameDevice = (c == kPadColumn) == (column == kPadColumn);
            if (sameDevice && (c != column || i != control) && GetBinding(c, i) == binding &&
                (c != kKeyColumn || (old > 0 && old < kMouseCode)))
            {
                SetBinding(c, i, old);
            }
        }
    }
    SetBinding(column, control, binding);
    ReloadKeys();
}

// A second key or pad input to take off the selected line with Delete or the pad's X; never a KEYBOARD key, nor the
// pad's SCORES (Back, fixed).
bool Clears(const Item& item)
{
#if defined(GTA2_PORT_SDL)
    return item.mKind == kBinding && sColumn != kKeyColumn && !(item.mArg == kScoresControl && sColumn == kPadColumn) &&
        GetBinding(sColumn, item.mArg) != (sColumn == kPadColumn ? -1 : 0);
#else
    (void)item;
    return false;
#endif
}

Result ClearBinding(const Item& item)
{
    if (!Clears(item))
    {
        return kNothing;
    }
    SetBinding(sColumn, item.mArg, sColumn == kPadColumn ? -1 : 0);
    ReloadKeys();
    return kLowered;
}

void DefaultKeys()
{
    for (s32 i = 0; i < kNumControls; i++)
    {
        SetKey(i, DefaultKey(i));
#if defined(GTA2_PORT_SDL)
        port_SetAltBinding(i, port_DefaultAltBinding(i));
        port_SetPadBinding(i, port_DefaultPadBinding(i));
#endif
    }
    ReloadKeys();
}

#if !defined(GTA2_PORT_SDL)
// The DirectX build has no SDL layer: the first key pressed in the frontend's key state.
s32 FrontendKeyPressed()
{
    s32 result = -1;
    for (s32 i = 0; i < 256 && result < 0; i++)
    {
        if ((gFrontend->mKeys[i] & 0x80) && !(sPrevKeys[i] & 0x80))
        {
            result = i;
        }
    }
    memcpy(sPrevKeys, gFrontend->mKeys, sizeof(sPrevKeys));
    return result;
}
#endif

// reG2-3D (docs-3d/UPSTREAM-3D.md): the page a pause tab opens on, shown while the tab bar has the input too.
Page TabRootPage(PauseTab tab)
{
    switch (tab)
    {
        case kLoadTab:
            return sNumSaves ? kLoadPage : kMainPage;
        case kBriefTab:
            return sTranscript >= 0 ? kTranscriptPage : kMainPage;
        case kMapTab:
            return sMap ? kMapPage : kMainPage;
        case kStatsTab:
            return sStatRows ? kStatsPage : kMainPage;
        // reG2-3D (turn 1011): MENU STYLE NEW's OPTIONS tab is its categories with the one shown last
        case kOptionsTab:
            return Modern() ? ModernOptionsPage() : kMainPage;
        default:
            return kMainPage;
    }
}

void GoTo(Page page)
{
    // reG2-3D (docs-3d/UPSTREAM-3D.md): preserve each pause tab's selected row while opening its content page.
    if (sPauseTabsActive && sPage == kMainPage)
    {
        sPauseSelections[sPauseTab] = sSelected[kMainPage];
    }
    if (page == kControlsPage || page == kGeneralPage || page == kPadPage || page == kKeyBindingsPage ||
        page == kPadLayoutPage)
    {
        sColumn = PadMode() ? kPadColumn : kKeyColumn;
    }
    sPage = page;
    // reG2-3D: LOAD GAME's and DELETE SAVE's question on CANCEL, as the frontend's; QUIT GAME's choices on CANCEL if
    // SAVE AND QUIT is greyed.
    sSelected[page] = page == kLoadPage || page == kDeletePage ? 1 : (page == kQuitPage && sQuitBlocked ? 2 : 0);
}

// The save a delete confirmation came back to: its page and the row that was selected there.
Result BackDelete()
{
    sPage = sDeleteReturn;
    sSelected[sDeleteReturn] = sDeleteReturnRow;
    if (sDeleteReturn == kMainPage && sPauseTabsActive)
    {
        sPauseSelections[sPauseTab] = sDeleteReturnRow;
    }
    return kWentBack;
}

// In game the saves page goes back to the pause menu.
Result Back()
{
    // reG2-3D (turn 1011): MENU STYLE NEW backs out through its own levels (menu_modern.inl)
    if (Modern())
    {
        return ModernBack();
    }
    // reG2-3D: CANCEL on DELETE SAVE goes back to the save's row, or to SAVE GAME
    if (sPage == kDeletePage)
    {
        return BackDelete();
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): Escape backs out one level: a page to its tab's page, that page to the tab
    // bar, and the tab bar resumes the game.
    if (sPauseTabsActive)
    {
        if (sPauseTabBar)
        {
            return kClosed;
        }
        // reG2-3D: a subpage goes back to the page that opens it, not straight to the tab's root
        if (sPage == kPlayerPage || sPage == kEffectsPage || sPage == kWorldPage || sPage == kKeyBindingsPage ||
            sPage == kPadLayoutPage || sPage == kAimingPage || sPage == kMinimapPage || sPage == kGeneralPage ||
            sPage == kPadPage || sPage == kVrPadPage)
        {
            sPage = ParentPage(sPage);
            return kWentBack;
        }
        const Page home = TabRootPage(sPauseTab);
        if (sPage == home)
        {
            sPauseTabBar = true;
            return kWentBack;
        }
        sPage = home;
        return kWentBack;
    }
    if (sPage == kMainPage || (sPage == kSavesPage && !port_GameRunning()))
    {
        return kClosed;
    }
    // reG2-3D: a subpage goes back to the page that opens it
    sPage = ParentPage(sPage);
    return kWentBack;
}

// Drawing: the layout's coordinates to the screen's.
f32 sScale;
f32 sLeft;
f32 sTop;
// How far past the layout's 640 wide area the screen reaches on each side (a wide screen in game), less a margin.
f32 sRoom;

Fix16 Fx(f32 v)
{
    return Fix16(static_cast<s32>(v * 16384.0f), 0);
}

// colour: 0xRRGGBB.
void Rect(f32 left, f32 top, f32 right, f32 bottom, s32 colour)
{
    Vert verts[4] = {};
    verts[0].x = verts[3].x = sLeft + left * sScale;
    verts[1].x = verts[2].x = sLeft + right * sScale;
    verts[0].y = verts[1].y = sTop + top * sScale;
    verts[2].y = verts[3].y = sTop + bottom * sScale;
    pgbh_DrawFlatRect(verts, colour);
}

// The text colours (white, the red remap); dim, darker.
s32 TextColour(bool selected, bool dim)
{
    return dim ? (selected ? 0x5C1212 : 0x707070) : (selected ? 0xB72323 : 0xFFFFFF);
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): the pages' text uses the frontend menu's own fonts (gFrontendNormalFont,
// selected gFrontendSelectedFont): the look of the main menu, thinner and brighter than the score font. They are
// taller (21 px against the score font's 16), so the pages draw them at kMenuFontScale to keep the line steps and
// rows where they were. Neither font has a '-', drawn as a bar.
const f32 kMenuFontScale = 16.0f / 21.0f;
// reG2-3D (docs-3d/UPSTREAM-3D.md): the main menu's own font; TextAt scales it to the page format's height.
s16 MenuFont()
{
    return gFrontendNormalFont;
}

const u16 kRedRemap = 4;
const f32 kDashWidth = 7;
const f32 kDashY = 8;

// Draws the text if asked; its width. Dim: half transparent, grey on the panel or the frontend's black.
f32 TextAt(const wchar_t* pText, f32 x, f32 y, s16 font, bool selected, bool dim, bool draw)
{
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the main-menu font is drawn and measured at kMenuFontScale; the other
    // pages' fonts keep their size.
    const bool menuFont = font == MenuFont();
    // reG2-3D (turn 1011): MENU STYLE NEW's pages draw their text smaller (sTextScale; 1 in the classic menu)
    const f32 fontScale = (menuFont ? kMenuFontScale : 1.0f) * sTextScale;
    const bool bars = GetCharWidthFromFontType(font, L'-') < 3;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the main menu's selected font carries its own red art; the score font's
    // selection is reddened by a palette remap instead.
    if (selected && menuFont)
    {
        font = gFrontendSelectedFont;
    }
    const bool remap = selected && !menuFont;
    f32 width = 0;
    while (*pText)
    {
        wchar_t run[64];
        size_t n = 0;
        for (; pText[n] && n < 63 && !(bars && pText[n] == L'-'); n++)
        {
            run[n] = pText[n];
        }
        run[n] = 0;
        pText += n;
        if (n && draw)
        {
            // reG2-3D (docs-3d/UPSTREAM-3D.md): scaled glyph and advance for the main-menu font.
            DrawString(run, Fx(sLeft + (x + width * fontScale) * sScale), Fx(sTop + y * sScale), font, Fx(sScale * fontScale),
                       remap ? palette_types_enum::font_remaps_8 : palette_types_enum::sprites_2, remap ? kRedRemap : 0,
                       dim ? 1 : 0, dim ? 12 : 0);
        }
        width += n ? Frontend::GetMaxTextWidth(run, font) : 0;
        if (bars && *pText == L'-')
        {
            if (draw)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): the '-' bar follows the same scale.
                Rect(x + (width + 1) * fontScale, y + kDashY * fontScale, x + (width + kDashWidth - 1) * fontScale,
                     y + (kDashY + 2) * fontScale, TextColour(selected, dim));
            }
            width += kDashWidth;
            pText++;
        }
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the width is returned at the same scale the glyphs were drawn at.
    return width * fontScale;
}

f32 Width(const wchar_t* pText, s16 font)
{
    return TextAt(pText, 0, 0, font, false, false, false);
}

void Text(const wchar_t* pText, f32 x, f32 y, s16 font, bool selected = false, bool dim = false)
{
    TextAt(pText, x, y, font, selected, dim, true);
}

void Sprite(s16 sprite, f32 x, f32 y)
{
    DrawFigure(sprite_types_enum::user_6, sprite, Fx(sLeft + x * sScale), Fx(sTop + y * sScale), Ang16(0), Fx(sScale),
               palette_types_enum::sprites_2, 0, 0, 0, false);
}

f32 Max(f32 a, f32 b)
{
    return a > b ? a : b;
}

// The numeric settings' sliders: a track, then the value's text.
const f32 kSliderWidth = 100;
const f32 kSliderGap = 14;

struct Slider
{
    s32 mMin;
    s32 mMax;
    s32 mValue;
};

bool GetSlider(const Item& item, Slider* pSlider)
{
    return item.mKind == kSetting &&
        PortSettings::Range(static_cast<PortSettings::Id>(item.mArg), &pSlider->mMin, &pSlider->mMax, &pSlider->mValue);
}

// From the value column to the value's text.
f32 TextOffset(const Item& item)
{
    Slider slider;
    return GetSlider(item, &slider) ? kSliderWidth + kSliderGap : 0;
}

// reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): the PS1-style pieces gta2-frontend-fix's menus used — a segment
// level meter filled green through yellow to red, and a moving colour scan over the row that waits for a key.
const s32 kSliderSegments = 32;

// A rainbow of ratio 0..1 at the given brightness, as an RGB colour.
s32 Rainbow(f32 ratio, f32 level)
{
    ratio -= static_cast<f32>(static_cast<s32>(ratio));
    const s32 region = static_cast<s32>(ratio * 6.0f);
    const f32 x = ratio * 6.0f - region;
    s32 r = 0;
    s32 g = 0;
    s32 b = 0;
    switch (region)
    {
        case 0:
            r = 255;
            g = static_cast<s32>(x * 255.0f);
            break;
        case 1:
            r = static_cast<s32>((1.0f - x) * 255.0f);
            g = 255;
            break;
        case 2:
            g = 255;
            b = static_cast<s32>(x * 255.0f);
            break;
        case 3:
            g = static_cast<s32>((1.0f - x) * 255.0f);
            b = 255;
            break;
        case 4:
            b = 255;
            r = static_cast<s32>(x * 255.0f);
            break;
        default:
            r = 255;
            b = static_cast<s32>((1.0f - x) * 255.0f);
            break;
    }
    return (static_cast<s32>(r * level) << 16) | (static_cast<s32>(g * level) << 8) | static_cast<s32>(b * level);
}

// The binding waiting for a key: the colour scan behind the row and a bright strip along its foot.
void DrawCaptureScan(f32 left, f32 top, f32 right, f32 bottom)
{
    const s32 slices = 24;
    const f32 t = static_cast<f32>(timeGetTime() % 2000) / 2000.0f;
    for (s32 i = 0; i < slices; i++)
    {
        const f32 hue = t + static_cast<f32>(i) / slices;
        const f32 sliceLeft = left + (right - left) * i / slices;
        const f32 sliceRight = left + (right - left) * (i + 1) / slices;
        Rect(sliceLeft, top, sliceRight + 0.5f, bottom, Rainbow(hue, 0.22f));
        Rect(sliceLeft, bottom - 2, sliceRight + 0.5f, bottom, Rainbow(hue, 0.9f));
    }
}

void DrawSlider(const Slider& slider, f32 x, f32 y, bool selected, bool dim)
{
    // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): the plugin's 32-segment level meter in place of the track and knob.
    const f32 top = y + 3;
    const f32 bottom = y + 11;
    const f32 pitch = kSliderWidth / kSliderSegments;
    const f32 bar = pitch - 1;
    const f32 fill = slider.mMax > slider.mMin
                         ? static_cast<f32>(slider.mValue - slider.mMin) / static_cast<f32>(slider.mMax - slider.mMin)
                         : 0.0f;
    const f32 level = dim ? 0.4f : (selected ? 1.0f : 0.55f);
    for (s32 i = 0; i < kSliderSegments; i++)
    {
        const f32 left = x + i * pitch;
        Rect(left, top, left + bar, bottom, 0x232323);
        if (static_cast<f32>(i) + 0.5f <= fill * kSliderSegments)
        {
            const f32 t = static_cast<f32>(i) / (kSliderSegments - 1);
            const s32 r = static_cast<s32>(255.0f * t * level);
            const s32 g = static_cast<s32>(255.0f * (1.0f - t) * level);
            Rect(left, top, left + bar, bottom, (r << 16) | (g << 8));
        }
    }
}

// What a network game turns off (port/docs/netcode.md): TWIN STICK and MINIMAP with their settings, and the camera's.
bool OffInNetworkGame(const Item& item)
{
    const PortSettings::Id id = static_cast<PortSettings::Id>(item.mArg);
    const PortSettings::Id need = PortSettings::Requirement(id);
    return sNetwork && item.mKind == kSetting &&
        (id == PortSettings::kControls || id == PortSettings::kZoom || id == PortSettings::kCarZoom || id == PortSettings::kCarCamera ||
         id == PortSettings::kMinimap || need == PortSettings::kControls || need == PortSettings::kMinimap ||
         // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the 3D view's camera extras off in a network game too
         id == PortSettings::kCamDistance || id == PortSettings::kSpeedDistance || id == PortSettings::kLookAhead);
}

bool IsEnabled(const Item& item)
{
    if (OffInNetworkGame(item))
    {
        return false;
    }
    if (item.mKind == kSaveAndQuit)
    {
        return !sQuitBlocked;
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): unavailable categories are disabled rather than treated as spacing gaps.
    if (item.mKind == kUnavailable)
    {
        return false;
    }
    return item.mKind != kSetting || PortSettings::Enabled(static_cast<PortSettings::Id>(item.mArg));
}

// Under the page, for a greyed setting: the one it needs.
// reG2-3D (docs-3d/UPSTREAM-3D.md): centre the line on the pause tabs' 640-wide layout.
void DrawRequirement(const Item& item, f32 x, f32 y, bool centre = false)
{
    if (OffInNetworkGame(item))
    {
        const wchar_t* pText = Translate(L"NOT IN NETWORK GAMES");
        // reG2-3D (docs-3d/UPSTREAM-3D.md): centre when the pause page is centred.
        Text(pText, centre ? (640 - Width(pText, MenuFont())) / 2 : x, y, MenuFont());
        return;
    }
    const PortSettings::Id requirement = PortSettings::Requirement(static_cast<PortSettings::Id>(item.mArg));
    wchar_t text[64];
    // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): MOUSE AIM needs CLASSIC (TWIN STICK aims with the mouse already);
    // turn 741: HYBRID turns it on itself whenever the keyboard and mouse are the device
    const PortSettings::Id id = static_cast<PortSettings::Id>(item.mArg);
    if (id == PortSettings::kMouseAim && PortSettings::Hybrid())
    {
        const wchar_t* pAuto = Translate(L"AUTOMATIC IN HYBRID");
        Text(pAuto, centre ? (640 - Width(pAuto, MenuFont())) / 2 : x, y, MenuFont());
        return;
    }
    // reG2-3D (turn 741): HYBRID forces MOUSE AIM on, the remaining requirement lines name their mode.
    const wchar_t* pName = requirement == PortSettings::kLighting ? L"DAY-NIGHT CYCLE"
                                                                  : (requirement == PortSettings::kControls
                                                                         ? (id == PortSettings::kMouseAim ? L"CLASSIC" : L"TWIN STICK")
                                                                         // reG2-3D (turn 1011): PATH TRACING needs VULKAN
                                                                         : (requirement == PortSettings::kRenderer3D
                                                                                ? L"VULKAN"
                                                                                : PortSettings::Name(requirement)));
    PortSettings::Format(text, GTA2_COUNTOF(text), Translate(L"NEEDS %ls"), Translate(pName));
    // reG2-3D (docs-3d/UPSTREAM-3D.md): centre when the pause page is centred.
    Text(text, centre ? (640 - Width(text, MenuFont())) / 2 : x, y, MenuFont());
}

// The value under the mouse on a slider's track, or nearest to it.
Result SetSliderAt(const Item& item, f32 x, f32 trackX)
{
    Slider slider;
    if (!GetSlider(item, &slider))
    {
        return kNothing;
    }
    const f32 steps = (x - trackX) * (slider.mMax - slider.mMin) / kSliderWidth;
    s32 value = slider.mMin + static_cast<s32>(steps < 0 ? steps - 0.5f : steps + 0.5f);
    value = value < slider.mMin ? slider.mMin : (value > slider.mMax ? slider.mMax : value);
    if (value == slider.mValue)
    {
        return kNothing;
    }
    PortSettings::Change(static_cast<PortSettings::Id>(item.mArg), value - slider.mValue);
    return value < slider.mValue ? kLowered : kRaised;
}

// $184000 in every language, as the HUD and the original frontend's bonus results show money.
void MoneyText(s32 money, wchar_t* pOut)
{
    swprintf(pOut, money < 0 ? L"-$%d" : L"$%d", money < 0 ? -money : money);
}

time_t Midnight(tm day)
{
    day.tm_hour = day.tm_min = day.tm_sec = 0;
    day.tm_isdst = -1;
    return mktime(&day);
}

// TODAY 21:40, or 21:40 under a DATE heading; YESTERDAY 18:05, 3 DAYS AGO.
void DateText(long long fileTime, wchar_t* pOut, bool underHeading = false)
{
    const time_t t = static_cast<time_t>(fileTime);
    const time_t now = time(NULL);
    const tm* pLocal = fileTime >= 0 ? localtime(&t) : NULL;
    if (!pLocal)
    {
        pOut[0] = 0;
        return;
    }
    const tm local = *pLocal;
    const tm today = *localtime(&now);
    // Half a day more: a day of a daylight saving change is 23 or 25 hours long.
    const long long days = (static_cast<long long>(Midnight(today)) - Midnight(local) + 43200) / 86400;
    if (days >= 2)
    {
        PortSettings::Format(pOut, kTextLength, TranslatePlural(L"%d DAYS AGO", static_cast<s32>(days)), static_cast<int>(days));
    }
    else if (days == 0 && underHeading)
    {
        swprintf(pOut, L"%d:%02d", local.tm_hour, local.tm_min);
    }
    else
    {
        PortSettings::Format(pOut, kTextLength, Translate(days == 1 ? L"YESTERDAY %d:%02d" : L"TODAY %d:%02d"), local.tm_hour, local.tm_min);
    }
}

// JUST NOW, 8 MIN AGO, then as DateText.
void AgeText(long long fileTime, wchar_t* pOut)
{
    const long long age = static_cast<long long>(time(NULL)) - fileTime;
    if (fileTime >= 0 && age < 60)
    {
        PortSettings::Format(pOut, kTextLength, L"%ls", Translate(L"JUST NOW"));
    }
    else if (fileTime >= 0 && age < 3600)
    {
        PortSettings::Format(pOut, kTextLength, TranslatePlural(L"%d MIN AGO", static_cast<s32>(age / 60)), static_cast<int>(age / 60));
    }
    else
    {
        DateText(fileTime, pOut);
    }
}

// A text of the game's text table, upper case as the menu's fonts have it; false if there is none.
bool GameText(const char* pKey, wchar_t* pOut, size_t size)
{
    if (!gText_0x14 || !gText_0x14->KeyExists(pKey))
    {
        return false;
    }
    wcsncpy(pOut, gText_0x14->Find(pKey), size - 1);
    pOut[size - 1] = 0;
    gText_0x14->StrToUpper(pOut);
    return pOut[0] != 0;
}

bool JobTitle(const PortSaves::JobName& job, wchar_t* pOut, size_t size)
{
    char key[16];
    snprintf(key, sizeof(key), "%u", job.mTitle);
    return job.mTitle && GameText(key, pOut, size);
}

// Cut after a word, with "...", to fit that width.
void FitText(wchar_t* pText, f32 width)
{
    size_t len = wcslen(pText);
    while (len && Width(pText, MenuFont()) > width) // reG2-3D: a name without spaces is cut after a letter
    {
        const size_t whole = len;
        while (len && pText[len - 1] != L' ')
        {
            len--;
        }
        while (len && pText[len - 1] == L' ')
        {
            len--;
        }
        if (!len)
        {
            len = whole - 1; // reG2-3D
        }
        wcscpy(pText + len, L"...");
    }
}

// The space from index from on that cuts the text in two rows of the most even widths, the first at most maxFirst
// wide; -1 if there is none.
s32 BalancedSplit(wchar_t* pText, s32 from, f32 maxFirst = 100000)
{
    s32 split = -1;
    f32 best = 0;
    for (s32 i = from; pText[i]; i++)
    {
        if (pText[i] == L' ')
        {
            pText[i] = 0;
            const f32 first = Width(pText, MenuFont());
            const f32 longest = Max(first, Width(pText + i + 1, MenuFont()));
            pText[i] = L' ';
            if (first <= maxFirst && (split < 0 || longest < best))
            {
                split = i;
                best = longest;
            }
        }
    }
    return split;
}

// The main page's width, from its names to the panel's right edge.
const f32 kRetryWidth = 450;
// reG2-3D: a MIXTAPE song's or album's name beside its label.
const f32 kSongWidth = 340;

// RETRY's rows: RETRY: <title> (RESTART while it runs), on two rows if it is too wide, RETRY JOB without one, or
// RETRY FRENZY; then the gang that gave the job, the money then and the checkpoint's age.
s32 RetryRows(wchar_t (*pTexts)[kTextLength])
{
    wchar_t title[kTextLength - 16];
    s32 rows = 1;
    if (sRetry == PortSaves::kBeforeFrenzy || !JobTitle(sRetryJob, title, GTA2_COUNTOF(title)))
    {
        wcscpy(pTexts[0], ItemName(Item{kRetry, 0, false}));
    }
    else
    {
        PortSettings::Format(pTexts[0], kTextLength, Translate(sRestart ? L"RESTART: %ls" : L"RETRY: %ls"), title);
        // Too wide: two rows, split in the title.
        const s32 titleStart = static_cast<s32>(wcslen(pTexts[0]) - wcslen(title));
        const s32 from = titleStart > 0 ? titleStart - 1 : 0;
        const s32 split = Width(pTexts[0], MenuFont()) > kRetryWidth ? BalancedSplit(pTexts[0], from, kRetryWidth) : -1;
        if (split > 0)
        {
            wcscpy(pTexts[1], pTexts[0] + split + 1);
            pTexts[0][split] = 0;
            rows = 2;
        }
    }
    wchar_t* pDetails = pTexts[rows];
    pDetails[0] = 0;
    char key[16];
    snprintf(key, sizeof(key), "ganga%u", sRetryJob.mGang);
    if (sRetry == PortSaves::kBeforeJob && sRetryJob.mGang && GameText(key, pDetails, 16))
    {
        wcscat(pDetails, L"   ");
    }
    wchar_t money[kTextLength], age[kTextLength];
    MoneyText(sRetryMoney, money);
    AgeText(sRetryTime, age);
    const size_t used = wcslen(pDetails);
    PortSettings::Format(pDetails + used, kTextLength - used, L"%ls   %ls", money, age);
    return rows + 1;
}

// A setting's value, a binding's inputs by column, a save's details by column then on the second row, or
// RETRY's rows; empty for other items.
void ItemValues(const Item& item, wchar_t (*pTexts)[kTextLength])
{
    for (s32 c = 0; c < kMaxTexts; c++)
    {
        pTexts[c][0] = 0;
    }
    if (item.mKind == kRetry)
    {
        RetryRows(pTexts);
    }
    else if (item.mKind == kSave)
    {
        const PortSaves::Entry& save = sSaves[item.mArg];
        MoneyText(save.mMoney, pTexts[0]);
        if (save.mJobsPassed >= 0)
        {
            swprintf(pTexts[1], L"%d/%d", save.mJobsPassed, save.mJobsTotal);
        }
        DateText(save.mTime, pTexts[2], true);
    }
    else if (item.mKind == kSetting)
    {
        PortSettings::Value(static_cast<PortSettings::Id>(item.mArg), pTexts[0]);
        if (item.mArg == PortSettings::kMixtapeSource) // reG2-3D
        {
            FitText(pTexts[0], kSongWidth);
        }
    }
    else if (item.mKind == kRadio)
    {
        wcsncpy(pTexts[0], sRadio, kTextLength - 1);
        pTexts[0][kTextLength - 1] = 0;
        FitText(pTexts[0], kSongWidth);
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE ANYWHERE's slot and whether it is free
    else if (item.mKind == kSaveSlot)
    {
        PortSaveAny::SlotText(pTexts[0], kTextLength);
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GAMEPAD LAYOUT's view, "<  ON FOOT  >" or "<  IN A CAR  >"
    else if (item.mKind == kPadView)
    {
        wcsncpy(pTexts[0], PortPadLayout::ViewText(), kTextLength - 1);
        pTexts[0][kTextLength - 1] = 0;
    }
    else if (item.mKind == kBinding)
    {
        AltName(GetKey(item.mArg), pTexts[kKeyColumn]); // reG2-3D: AltName knows a control without a key
        for (s32 c = kAltColumn; c < kColumns; c++)
        {
            const s32 binding = GetBinding(c, item.mArg);
            c == kAltColumn ? AltName(binding, pTexts[c]) : PadName(binding, pTexts[c]);
        }
        if (sCapturing == item.mArg)
        {
            PortSettings::Format(pTexts[sColumn], kTextLength, L"%ls", Translate(L"PRESS"));
        }
    }
}

// Where Draw puts the page in the 640x480 layout.
struct Layout
{
    Item mItems[kMaxItems];
    f32 mY[kMaxItems]; // each line's top
    s32 mCount;
    bool mControls;
    s32 mColumns;
    f32 mX;
    f32 mColumnX[kNumColumns]; // the first, a setting's value
    f32 mLineStep;
    f32 mPanelLeft;
    f32 mPanelRight;
    f32 mUnderPage; // the help's or requirement's first line
    f32 mBottom; // the page's, with the two lines of help it has room for
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the pause tabs' centred layout: the block's right edge, the vertical offset
    // and whether the page is a plain list whose rows are centred one by one.
    f32 mBlockRight;
    f32 mOffsetY;
    bool mCentredRows;
};

// The first line's top: under the frontend's logo, under its title bar on the pages that hide the logo, or near the
// top of the pause menu's panel, which starts under the HUD's gang bars on a 4:3 screen.
const f32 kListTop = 160;
const f32 kNoLogoListTop = 70;
const f32 kGameListTop = 110;
const f32 kGamePanelTop = 80;
// The GTA2 logo in the frontend background's picture (LevelComplete.tga), on black.
const f32 kGta2LogoLeft = 147;
const f32 kGta2LogoTop = 53;
const f32 kGta2LogoRight = 494;
const f32 kGta2LogoBottom = 144;
// The statistics' rows, from one's top to the next.
const f32 kStatStep = 24;

// reG2-3D (docs-3d/UPSTREAM-3D.md): where a pause row's letters sit below the row's top, in canvas units.
const f32 kPauseTextMiddle = 10;

// The frontend's settings and CONTROLS pages cover the logo, for room.
bool HidesLogo()
{
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the WEATHER page hides the logo with the other settings pages
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GAMEPAD LAYOUT hides it too
    return !port_GameRunning() && sPage >= kGamePage && sPage <= kVrPadPage;
}

f32 ListTop()
{
    return port_GameRunning() ? kGameListTop : (HidesLogo() ? kNoLogoListTop : kListTop);
}

// From a line's top to the next, or to one set apart; a save's line, and the space after it; from the saves page's
// tabs to its first line. A page that would reach the hints has its lines closer, down to kMinLineStep.
const f32 kLineStep = 16;
const f32 kMinLineStep = 12;
// The space a group's title takes above its first line, half a line more unless it tops the page, and its rule's height.
const f32 kTitleStep = 14;
const f32 kTitleRuleY = 9;
// The frontend's hints, and the lowest the pause menu's go.
const f32 kHintsY = 440;
// The frontend's logos in the bottom corners, and the bottom of a line's letters.
const f32 kLogosTop = 402;
const f32 kLeftLogoRight = 66;
const f32 kRightLogoLeft = 556;
const f32 kTextBottom = 14;
const f32 kGapStep = 24;
const f32 kSaveSpace = 4;
const f32 kTabsStep = 46;
const f32 kHeadingsStep = 20;

f32 Height(const Item& item, f32 lineStep)
{
    wchar_t texts[kMaxTexts][kTextLength];
    if (item.mKind == kRetry)
    {
        return lineStep * RetryRows(texts);
    }
    return item.mKind == kSave ? lineStep + kSaveSpace : lineStep;
}

// From a setting's value to the centre of the arrows the mouse changes it with.
const f32 kArrowGap = 14;

// reG2-3D (docs-3d/UPSTREAM-3D.md): where a row's label and value start, for drawing and for the mouse: on the pause root
// the labels are centred, RADIO's and SAVE GAME's together with the value beside them.
void PlaceRow(const Layout& layout, const Item& item, const wchar_t* pValue, bool selected, f32* pNameX, f32* pValueX)
{
    const f32 nameWidth = TextAt(ItemName(item), 0, 0, MenuFont(), selected, false, false);
    *pNameX = layout.mCentredRows ? (640 - nameWidth) / 2 : layout.mX;
    *pValueX = layout.mColumnX[0] + TextOffset(item);
    if (layout.mCentredRows && (item.mKind == kRadio || item.mKind == kSaveSlot))
    {
        const f32 gap = 2 * kArrowGap; // the left arrow stands in it
        *pNameX = (640 - nameWidth - gap - TextAt(pValue, 0, 0, MenuFont(), selected, false, false)) / 2;
        *pValueX = *pNameX + nameWidth + gap;
    }
}

// A group's title in the frontend's small red and white font, a third larger as on the welcome screen, with a dark red
// rule after it up to right.
void DrawTitle(const wchar_t* pTitle, f32 x, f32 y, f32 right)
{
    const f32 size = 4.0f / 3;
    wchar_t text[kTextLength];
    wcsncpy(text, pTitle, kTextLength - 1);
    text[kTextLength - 1] = 0;
    DrawString(text, Fx(sLeft + x * sScale), Fx(sTop + y * sScale), gFrontendFont6, Fx(sScale * size), palette_types_enum::sprites_2,
               0, 0, 0);
    const f32 width = Frontend::GetMaxTextWidth(text, gFrontendFont6) * size;
    Rect(x + width + 6, y + kTitleRuleY, right, y + kTitleRuleY + 1, 0x7A1A1A);
}

// Dim unless asked, on two lines of about the same length if it is wider than right - x; further left, down to left, if a line
// still is. reG2-3D: centre each line on the pause tabs' 640-wide layout.
void DrawHelp(const wchar_t* pText, f32 x, f32 y, f32 left, f32 right, bool dim = true, bool centre = false)
{
    const s16 font = MenuFont();
    wchar_t first[PortSettings::kMaxText + 1];
    wcsncpy(first, pText, PortSettings::kMaxText);
    first[PortSettings::kMaxText] = 0;
    const wchar_t* pSecond = L"";
    // reG2-3D (docs-3d/UPSTREAM-3D.md): a centred line wraps at the pause canvas' margins instead of the caller's.
    const s32 split = Width(pText, font) > (centre ? 600.0f : right - x) ? BalancedSplit(first, 0) : -1;
    if (split >= 0)
    {
        first[split] = 0;
        pSecond = first + split + 1;
    }
    const f32 longest = Max(Width(first, font), Width(pSecond, font));
    // reG2-3D (docs-3d/UPSTREAM-3D.md): centre each line on the 640-wide layout.
    x = centre ? (640 - longest) / 2 : Max(left, x < right - longest ? x : right - longest);
    if (centre)
    {
        Text(first, (640 - Width(first, font)) / 2, y, font, false, dim);
        if (pSecond[0])
        {
            Text(pSecond, (640 - Width(pSecond, font)) / 2, y + kLineStep, font, false, dim);
        }
        return;
    }
    Text(first, x, y, font, false, dim);
    Text(pSecond, x, y + kLineStep, font, false, dim);
}

void GetLayout(Layout* pLayout)
{
    if (sKeyNames.empty() || sKeyNamesGeneration != PortLanguages::Generation())
    {
        LoadKeyNames();
    }
    Item* pItems = pLayout->mItems;
    const s32 count = Items(sPage, pItems);
    // reG2-3D: KEYBINDINGS lays its bindings out in columns; CONTROLS is a plain settings page
    const bool controls = sPage == kKeyBindingsPage;
    const bool saves = sPage == kSavesPage;
    const s32 columns = controls ? kColumns : (saves ? kSaveColumns : 1);
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the pause tabs centre every page: an options or saves page centres its
    // columns as one block, a list centres each row, and the page is centred vertically above the tab grid.
    const bool pauseSettings = sPauseTabsActive && sPage >= kGamePage && sPage <= kVrPadPage;
    const bool pauseBlock = pauseSettings || (sPauseTabsActive && saves && count > 1);

    // The first column at its place, or further right for longer names, each a gap after the longest
    // text of the one before.
    const s16 normal = MenuFont();
    f32 nameWidth = 0;
    f32 widths[kNumColumns] = {};
    for (s32 c = 0; c < columns && controls; c++)
    {
        widths[c] = Width(Translate(kColumnNames[c]), normal);
    }
    wchar_t texts[kMaxTexts][kTextLength];
    for (s32 c = 0; c < columns && saves; c++)
    {
        widths[c] = Width(Translate(kSaveHeadings[c]), normal);
    }
    // reG2-3D: the saves page's DELETE SAVE row sets the name column's width too
    if (saves && SaveChoice() >= 0)
    {
        nameWidth = Max(nameWidth, TextAt(Translate(L"DELETE SAVE"), 0, 0, normal, true, false, false));
    }
    // The saves' columns where they are in every city, their kinds in what the others leave of the page from x 20.
    for (s32 i = 0; i < sNumSaves && saves; i++)
    {
        ItemValues(Item{kSave, i, false}, texts);
        for (s32 c = 0; c < columns; c++)
        {
            widths[c] = Max(widths[c], Width(texts[c], normal));
        }
    }
    sSaveNameWidth = 610 - widths[0] - widths[1] - widths[2] - 12 * columns;
    for (s32 i = 0; i < (saves ? sNumSaves : count); i++)
    {
        const Item item = saves ? Item{kSave, i, false} : pItems[i];
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE GAME's value in the width pass too
        if (item.mKind == kSetting || item.mKind == kBinding || item.mKind == kSave || item.mKind == kRadio || item.mKind == kSaveSlot ||
            item.mKind == kPadView)
        {
            ItemValues(item, texts);
            // As wide as when selected: the red font is wider.
            nameWidth = Max(nameWidth, TextAt(ItemName(item), 0, 0, normal, true, false, false));
            for (s32 c = 0; c < columns; c++)
            {
                widths[c] = Max(widths[c], (c ? 0 : TextOffset(item)) + Width(texts[c], normal));
            }
        }
    }
    // The statistics' and the transcript's BACK centred as their rows.
    const bool centred = sPage == kStatsPage || sPage == kTranscriptPage || sPage == kPlayersPage;
    const f32 x = controls ? 80.0f : (saves ? 40.0f : (centred ? 320 - Width(ItemName(pItems[0]), normal) / 2 : 140.0f));
    f32 columnX[kNumColumns];
    f32 right = 0;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): a pause options/saves page centres its columns as a block on the 640 canvas.
    f32 startX = 0;
    if (pauseBlock)
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the columns' offsets from the block's left.
        f32 rel[kNumColumns] = {};
        f32 blockWidth = 0;
        for (f32 gap = controls ? 16.0f : 24.0f; gap >= 8; gap -= 4)
        {
            // reG2-3D (docs-3d/UPSTREAM-3D.md): each column a gap after the longest text of the one before.
            rel[0] = nameWidth + gap;
            for (s32 c = 1; c < columns; c++)
            {
                rel[c] = rel[c - 1] + widths[c - 1] + gap;
            }
            blockWidth = rel[columns - 1] + widths[columns - 1];
            if (blockWidth <= 600)
            {
                break;
            }
        }
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the block starts at the canvas' middle less half its width.
        startX = Max(20.0f, (640 - blockWidth) / 2);
        for (s32 c = 0; c < columns; c++)
        {
            // reG2-3D (docs-3d/UPSTREAM-3D.md): each column's place in the centred block.
            columnX[c] = startX + rel[c];
        }
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the centred block's right edge.
        right = startX + blockWidth;
    }
    else
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): frontend pages keep the upstream column layout below.
        // Narrower gaps for a page wider than the screen even moved left (into a wide screen's sides in game).
        for (f32 gap = controls ? 16.0f : 24.0f; gap >= 8; gap -= 4)
        {
            columnX[0] = Max(controls ? 260.0f : (saves ? 0.0f : 360.0f), x + nameWidth + gap);
            for (s32 c = 1; c < columns; c++)
            {
                columnX[c] = columnX[c - 1] + widths[c - 1] + gap;
            }
            right = columnX[columns - 1] + widths[columns - 1];
            if (right - (x - 20) <= 630 + 2 * sRoom)
            {
                break;
            }
        }
        // Inside the frontend's screen: the page moves left, down to x 20 (less the room on a wide screen).
        f32 shift = right - 630 - sRoom;
        shift = shift < 0 ? 0 : (shift > x - 20 + sRoom ? x - 20 + sRoom : shift);
        startX = x - shift;
        for (s32 c = 0; c < columns; c++)
        {
            columnX[c] -= shift;
        }
        right -= shift;
    }

    pLayout->mCount = count;
    pLayout->mControls = controls;
    pLayout->mColumns = columns;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the centred origin and columns.
    pLayout->mX = startX;
    for (s32 c = 0; c < columns; c++)
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the centred block's columns.
        pLayout->mColumnX[c] = columnX[c];
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the block's right edge, the rows' centring and the panel around the block.
    pLayout->mBlockRight = right;
    pLayout->mCentredRows = sPauseTabsActive && !pauseBlock && sPage != kMapPage && sPage != kStatsPage &&
                            sPage != kTranscriptPage;
    if (pauseBlock)
    {
        pLayout->mPanelLeft = startX - 20;
        pLayout->mPanelRight = right + 20;
    }
    else
    {
        pLayout->mPanelLeft = startX < 60 ? startX - 20 : 40;
        pLayout->mPanelRight = Max(600, right + (controls || saves ? 20 : kArrowGap + 16));
    }
    // In game the hints go under the page, on a panel that ends with them, and two lines are kept under the page for
    // a setting's help or requirement.
    bool help = sPage == kQuitPage && !sNetwork;
    for (s32 i = 0; i < count; i++)
    {
        const PortSettings::Id id = static_cast<PortSettings::Id>(pItems[i].mArg);
        help = help || (pItems[i].mKind == kSetting && (PortSettings::Help(id) || PortSettings::Requirement(id) != PortSettings::kCount));
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): pause pages fit above the tab grid.
    const f32 lowest = sPauseTabsActive ? 378.0f : (port_GameRunning() ? kHintsY - kLineStep : kHintsY);
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a pause options page (GAME, GRAPHICS...) carries many rows: its help
    // sits closer under the page and its lines may come one step tighter than kMinLineStep, so the page keeps clear
    // of the tab grid.
    const bool pauseOptions = sPauseTabsActive && sPage >= kGamePage && sPage <= kVrPadPage;
    const f32 helpGap = pauseOptions ? 8.0f : kGapStep + 4;
    const f32 helpLines = pauseOptions ? 24.0f : kLineStep * 2;
    const f32 minStep = kMinLineStep;
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): BACK comes right under the last row there, not kGapStep below it
    const f32 gapStep = pauseOptions ? 0.0f : (controls ? kGapStep - 4 : kGapStep);
    // The controls page closer, its last line above the frontend's left logo.
    for (f32 step = controls ? kLineStep - 1 : kLineStep;; step--)
    {
        pLayout->mLineStep = step;
        // BACK under the statistics, the briefs or NO MESSAGES YET; the saves under the tabs, BACK under NO SAVE; LOAD GAME's
        // choices under its two lines.
        f32 y = ListTop() + (sPage == kStatsPage ? sStatRows * kStatStep + kGapStep - kLineStep : 0);
        y += sPage == kTranscriptPage ? Max(sTranscript, kLineStep) + kGapStep - kLineStep : 0;
        y += sPage == kLoadPage ? kLineStep + kGapStep : 0;
        // reG2-3D: DELETE SAVE's two question lines above its choices
        y += sPage == kDeletePage ? 2 * kLineStep + kGapStep : 0;
        y += saves ? (count == 1 ? kTabsStep - kHeadingsStep + kGapStep : kTabsStep) : 0;
        for (s32 i = 0; i < count; i++)
        {
            if (i)
            {
                // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): on a pause options page BACK keeps the line step
                // reG2-3D (turn 993): a set-apart row (BACK, the subpage links) gets a small gap there too: the line
                // step plus the normal gap's extra over it
                y += (pItems[i].mGap ? (pauseOptions ? step + (kGapStep - kLineStep) : gapStep) : step) +
                     Height(pItems[i - 1], step) - step;
            }
            y += pItems[i].mTitle ? kTitleStep + (i ? step / 2 : 0) : 0;
            pLayout->mY[i] = y;
        }
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a pause options page's help closer, its lines closer and one step
        // tighter when crowded, so it still fits above the tab grid
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a pause options page's help starts under the whole last line
        // (its gap is only 8), not at its top
        pLayout->mUnderPage = y + (pauseOptions ? step : 0.0f) + helpGap;
        pLayout->mBottom = Max(y + Height(pItems[count - 1], step), help ? pLayout->mUnderPage + helpLines : 0);
        // reG2-3D (turn 993): a pause options page is centred between the header (66) and the tab grid (376) below, so
        // what must fit is the page's whole height (rows, group titles and the help lines), not its bottom at ListTop
        const bool fits = pauseOptions ? (pLayout->mBottom - pLayout->mY[0] <= 376.0f - 66.0f)
                                       : (pLayout->mBottom <= lowest);
        if (fits || step <= minStep)
        {
            break;
        }
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): centre the pause page vertically between the header and the tab grid; the
    // load warning's question counts as the page's first line.
    pLayout->mOffsetY = 0;
    if (sPauseTabsActive && count > 0 && sPage != kMapPage && sPage != kStatsPage && sPage != kTranscriptPage &&
        sPage != kPadLayoutPage && sPage != kVrPadPage)
    {
        const f32 top = 66;
        const f32 bottom = 376;
        const f32 first = pLayout->mY[0] - (sPage == kLoadPage ? kLineStep + kGapStep
                                                               : (sPage == kDeletePage ? 2 * kLineStep + kGapStep : 0));
        const f32 height = pLayout->mBottom - first;
        const f32 offset = height >= bottom - top ? top - first : (top + bottom - first - pLayout->mBottom) / 2;
        for (s32 i = 0; i < count; i++)
        {
            pLayout->mY[i] += offset;
        }
        pLayout->mUnderPage += offset;
        pLayout->mBottom += offset;
        pLayout->mOffsetY = offset;
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GAMEPAD LAYOUT: the rows sit under the page's title, the pad picture
    // takes the middle of the screen and the help line goes under the picture, so selecting a row never moves it.
    if ((sPage == kPadLayoutPage || sPage == kVrPadPage) && count > 0)
    {
        const f32 offset = (sPauseTabsActive ? 58.0f : ListTop()) - pLayout->mY[0];
        for (s32 i = 0; i < count; i++)
        {
            pLayout->mY[i] += offset;
        }
        pLayout->mUnderPage = sPauseTabsActive ? 346.0f : 396.0f;
        pLayout->mBottom = pLayout->mUnderPage + 2.0f * kLineStep;
        pLayout->mOffsetY = offset;
    }
}

// The line under that layout position, -1 if none.
s32 LineAt(const Layout& layout, f32 x, f32 y)
{
    if (x < layout.mPanelLeft || x >= layout.mPanelRight)
    {
        return -1;
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): a pause page's rows are close, and their letters start below the row's top by
    // the font's leading: the row whose letters the pointer is nearest to takes the click, none out in the margins.
    if (sPauseTabsActive)
    {
        s32 nearest = -1;
        f32 nearestDistance = 0.0f;
        for (s32 i = 0; i < layout.mCount; i++)
        {
            const f32 distance = fabsf(y - (layout.mY[i] + kPauseTextMiddle));
            if (nearest < 0 || distance < nearestDistance)
            {
                nearest = i;
                nearestDistance = distance;
            }
        }
        return nearestDistance <= layout.mLineStep + 2.0f ? nearest : -1;
    }
    for (s32 i = 0; i < layout.mCount; i++)
    {
        if (y >= layout.mY[i] - 3 && y < layout.mY[i] + Height(layout.mItems[i], layout.mLineStep) - 3)
        {
            return i;
        }
    }
    return -1;
}

bool MouseMode()
{
#if defined(GTA2_PORT_SDL)
    return port_MouseMode();
#else
    return false;
#endif
}

// A key's or button's picture at x, its middle on that of a line of text at y, if drawn; its width. Smaller in a list:
// the whole multiple of the cell whose button, 14 of its 16 texels, is nearest the letters' height of about 10.
const f32 kGlyphHeight = 16;
const f32 kListGlyphHeight = 10.0f * 16 / 14;
const f32 kTextMiddle = 10;
// The pictures are whole multiples of 16 pixels: MENU STYLE NEW's footer asks for larger ones, or they stay at the
// smallest on a 1080-line screen (turn 1165).
f32 sGlyphGrowth = 1.0f;
f32 GlyphAt(PortPrompts::Glyph glyph, f32 x, f32 y, bool draw, bool selected = false, f32 height = kGlyphHeight)
{
    const f32 size = PortPrompts::Size(height * sGlyphGrowth * sScale);
    if (draw)
    {
        PortPrompts::Draw(glyph, sLeft + x * sScale, sTop + (y + kTextMiddle) * sScale, size, TextColour(selected, false), false);
    }
    return PortPrompts::Width(glyph, size) / sScale;
}

// The pictures of one or two keys or buttons, or the keys' names without them, then what they do.
// reG2-3D (docs-3d/UPSTREAM-3D.md): mMoreGlyphs carries up to two more pictures drawn in the same row before the
// label — the tab bar's four arrows; the other hints leave it empty (kNoGlyph).
struct Hint
{
    PortPrompts::Glyph mGlyphs[2];
    const wchar_t* mKeys;
    const wchar_t* mLabel;
    PortPrompts::Glyph mMoreGlyphs[2] = {PortPrompts::kNoGlyph, PortPrompts::kNoGlyph}; // reG2-3D (docs-3d/UPSTREAM-3D.md): second arrow pair
};

// The touch controls' OK and BACK named in the hints while they are shown.
bool TouchHints()
{
#if defined(GTA2_TOUCH_CONTROLS) // reG2-3D (turn 1000)
    return PortTouch::Shown();
#else
    return false;
#endif
}

// The hint at x if drawn; its width.
f32 HintAt(const Hint& hint, f32 x, f32 y, bool draw)
{
    const s16 font = MenuFont();
    const f32 start = x;
    if (hint.mGlyphs[0] != PortPrompts::kNoGlyph && PortPrompts::Available())
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): every picture the hint carries — mGlyphs, then mMoreGlyphs — side by side
        // with a 2 unit gap, then the label.
        PortPrompts::Glyph all[4] = {hint.mGlyphs[0], hint.mGlyphs[1], hint.mMoreGlyphs[0], hint.mMoreGlyphs[1]};
        bool first = true;
        for (s32 g = 0; g < 4 && all[g] != PortPrompts::kNoGlyph; g++)
        {
            if (!first)
            {
                x += 2;
            }
            x += GlyphAt(all[g], x, y, draw);
            first = false;
        }
        x += 6;
    }
    else
    {
        x += TextAt(Translate(hint.mKeys), x, y, font, false, false, draw) + 10;
    }
    return x - start + TextAt(Translate(hint.mLabel), x, y, font, false, false, draw);
}

// The hints at y, between the frontend's two logos (x 70 to 550): longer translations start further left, then
// come closer together.
void DrawHintRow(const Hint* pHints, s32 count, f32 y)
{
    const f32 kLeft = 70;
    const f32 kRight = 550;
    f32 width = 0;
    for (s32 i = 0; i < count; i++)
    {
        width += HintAt(pHints[i], 0, y, false);
    }
    f32 gap = 40;
    f32 x = kRight - width - gap * (count - 1);
    x = x > 120 ? 120 : (x < kLeft ? kLeft : x);
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    if (port_GameRunning())
    {
        // The pause menu's own panel is centred on the screen, so its key hints sit centred under it.
        x = 320 - (width + gap * (count - 1)) * 0.5f;
        x = x < kLeft ? kLeft : x;
    }
    if (count > 1 && x + width + gap > kRight)
    {
        gap = kRight - x - width > 10 ? kRight - x - width : 10;
    }
    for (s32 i = 0; i < count; i++)
    {
        x += HintAt(pHints[i], x, y, true) + gap;
    }
}

// The keys, or the pad's buttons once the pad was used last. Back on the pause menu's main page resumes the game.
void DrawHints(f32 y)
{
    using PortPrompts::kNoGlyph;
    const bool resume = port_GameRunning() && sPage == kMainPage;
    const bool pad = PadMode();
    const bool touch = TouchHints();
    // LOAD GAME's other keys for the city: Q and E where they are on this keyboard.
    wchar_t cityKeys[8] = L"Q E";
    PortPrompts::Glyph cityGlyphs[2] = {kNoGlyph, kNoGlyph};
#if defined(GTA2_PORT_SDL)
    const s32 q = port_KeyLetter(DIK_Q);
    const s32 e = port_KeyLetter(DIK_E);
    if (q && e)
    {
        swprintf(cityKeys, L"%lc %lc", static_cast<wchar_t>(q), static_cast<wchar_t>(e));
        cityGlyphs[0] = PortPrompts::Letter(q);
        cityGlyphs[1] = PortPrompts::Letter(e);
    }
#endif
    const Hint kNavigate[] = {
        {{touch ? kNoGlyph : (pad ? PortPrompts::kPadSouth : PortPrompts::kKeyEnter), kNoGlyph}, touch ? L"OK" : L"ENTER", L"SELECT"},
        {{touch ? kNoGlyph : (pad ? PortPrompts::kPadEast : PortPrompts::kKeyEscape), kNoGlyph}, touch ? L"BACK" : L"ESC",
         resume ? L"RESUME" : (touch ? L"" : L"BACK")},
        {{pad ? PortPrompts::kPadLeftShoulder : cityGlyphs[0], pad ? PortPrompts::kPadRightShoulder : cityGlyphs[1]}, cityKeys, L"CITY"},
        // reG2-3D: Delete or the pad's X deletes the selected save (or the slot named on SAVE GAME)
        {{touch ? kNoGlyph : (pad ? PortPrompts::kPadWest : PortPrompts::kKeyDelete), kNoGlyph}, touch ? L"" : (pad ? L"X" : L"DEL"),
         L"DELETE"}};
    // Capture: B cancels on the keyboard columns, Back on the pad column (B can be bound there); Delete
    // clears a second key or a pad input.
    const bool padColumn = sColumn == kPadColumn;
    const PortPrompts::Glyph cancel = pad ? (padColumn ? PortPrompts::kPadBack : PortPrompts::kPadEast) : PortPrompts::kKeyEscape;
    const Hint kCapture[] = {{{cancel, kNoGlyph}, pad && padColumn ? L"BACK" : L"ESC", L"CANCEL"},
                             {{PortPrompts::kKeyDelete, kNoGlyph}, L"DEL", L"CLEAR"}};
    if (sCapturing >= 0)
    {
        DrawHintRow(kCapture, sColumn == kKeyColumn ? 1 : 2, y);
        return;
    }
    // A bound line of the second key or pad column: Delete, the pad's X, clears it.
    Item items[kMaxItems];
    const s32 numItems = Items(sPage, items);
    // reG2-3D: four hints with DELETE on the saves page
    Hint hints[4] = {kNavigate[0], kNavigate[1], kNavigate[2], kNavigate[3]};
    s32 count = 2;
    const s32 selected = sSelected[sPage];
    if (!touch && selected >= 0 && selected < numItems && Clears(items[selected]))
    {
        // reG2-3D: the pad's button by its name too
        hints[count++] = {{pad ? PortPrompts::kPadWest : PortPrompts::kKeyDelete, kNoGlyph}, pad ? L"X" : L"DEL", L"CLEAR"};
    }
    else if (sPage == kSavesPage && !touch)
    {
        // reG2-3D: CITY and DELETE
        count = 4;
    }
    DrawHintRow(hints, count, y);
}

// The saves page's tabs, centred on a row: where each starts and its width.
void TabsLayout(f32* pX, f32* pWidths)
{
    f32 total = 0;
    for (s32 i = 0; i < PortSaves::kNumCities; i++)
    {
        pWidths[i] = Width(Translate(kCities[i]), MenuFont());
        total += pWidths[i];
    }
    const f32 room = (600 - total) / (PortSaves::kNumCities - 1);
    const f32 gap = room < 48 ? room : 48;
    f32 x = 320 - (total + gap * (PortSaves::kNumCities - 1)) / 2;
    for (s32 i = 0; i < PortSaves::kNumCities; i++)
    {
        pX[i] = x;
        x += pWidths[i] + gap;
    }
}

// From a tab row's end to the centre of the marker beside it.
const f32 kTabMarkerGap = 20;

// The city chosen underlined in red, the one under the mouse red, the cities not reached dim; LB and RB, or arrows,
// at the row's ends; NO SAVE in a city without one.
void DrawTabs(const Layout& layout)
{
    f32 x[PortSaves::kNumCities];
    f32 widths[PortSaves::kNumCities];
    TabsLayout(x, widths);
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the tabs follow the pause page's vertical centring.
    const f32 y = ListTop() + layout.mOffsetY;
    const f32 left = x[0] - kTabMarkerGap;
    const f32 right = x[PortSaves::kNumCities - 1] + widths[PortSaves::kNumCities - 1] + kTabMarkerGap;
    if (PadMode())
    {
        GlyphAt(PortPrompts::kPadLeftShoulder, left - GlyphAt(PortPrompts::kPadLeftShoulder, 0, y, false) / 2, y, true);
        GlyphAt(PortPrompts::kPadRightShoulder, right - GlyphAt(PortPrompts::kPadRightShoulder, 0, y, false) / 2, y, true);
    }
    else
    {
        Sprite(kLeftArrowSprite, left, y + 6);
        Sprite(kArrowSprite, right, y + 6);
    }
    for (s32 i = 0; i < PortSaves::kNumCities; i++)
    {
        Text(Translate(kCities[i]), x[i], y, MenuFont(), i == sTab || (i == sTabHover && sTabEnabled[i]), !sTabEnabled[i]);
        if (i == sTab)
        {
            Rect(x[i], y + 17, x[i] + widths[i], y + 19, TextColour(true, false));
        }
    }
    for (s32 c = 0; c < kSaveColumns && layout.mCount > 1; c++)
    {
        Text(Translate(kSaveHeadings[c]), layout.mColumnX[c], y + kTabsStep - kHeadingsStep, MenuFont(), false, true);
    }
    if (layout.mCount == 1)
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): on the pause tabs a city without a save names it on the centred page.
        const wchar_t* pNoSave = Translate(L"NO SAVE");
        const f32 noSaveX = layout.mCentredRows ? 320 - Width(pNoSave, MenuFont()) / 2 : layout.mX;
        Text(pNoSave, noSaveX, y + kTabsStep - kHeadingsStep, MenuFont(), false, true);
    }
}

// The tab under that layout position, -1 if none; kNumCities for the marker before the row, kNumCities + 1 after it.
// reG2-3D (docs-3d/UPSTREAM-3D.md): hit testing follows the pause page's vertical centring.
s32 TabAt(const Layout& layout, f32 x, f32 y)
{
    f32 tabX[PortSaves::kNumCities];
    f32 widths[PortSaves::kNumCities];
    TabsLayout(tabX, widths);
    // reG2-3D (docs-3d/UPSTREAM-3D.md): hit testing follows the pause page's vertical centring.
    const f32 tabY = ListTop() + layout.mOffsetY;
    if (y < tabY - 4 || y >= tabY + 20)
    {
        return -1;
    }
    const f32 right = tabX[PortSaves::kNumCities - 1] + widths[PortSaves::kNumCities - 1];
    if (x >= tabX[0] - kTabMarkerGap - 14 && x < tabX[0] - 8)
    {
        return PortSaves::kNumCities;
    }
    if (x >= right + 8 && x < right + kTabMarkerGap + 14)
    {
        return PortSaves::kNumCities + 1;
    }
    for (s32 i = 0; i < PortSaves::kNumCities; i++)
    {
        if (x >= tabX[i] - 8 && x < tabX[i] + widths[i] + 8)
        {
            return i;
        }
    }
    return -1;
}

// That city, or with a step the next one that can be chosen that way, round the row; its newest save selected.
Result ChangeTab(s32 tab, s32 step)
{
    const s32 n = PortSaves::kNumCities;
    tab = (tab % n + n) % n;
    for (s32 i = 0; i < n && step && !sTabEnabled[tab]; i++)
    {
        tab = (tab + step + n) % n;
    }
    if (!sTabEnabled[tab] || tab == sTab)
    {
        return kNothing;
    }
    const Result result = (step ? step < 0 : tab < sTab) ? kLowered : kRaised;
    sTab = tab;
    sSelected[kSavesPage] = 0;
    return result;
}

// Drops the mouse's moves and clicks so far.
void DiscardMouse()
{
#if defined(GTA2_PORT_SDL)
    float x;
    float y;
    int left;
    int right;
    int wheel;
    port_TakeMouse(&x, &y, &left, &right, &wheel);
#endif
}

// reG2-3D (turn 1011): MENU STYLE NEW's pages, beside the classic layout above.
Page sOptionsPage = kGamePage;
#include "menu_modern.inl"
// reG2-3D (turn 1012): MENU STYLE NEW's main menu pages (the start page, PLAY, the high scores).
#include "menu_front.inl"
} // namespace

// reG2-3D (turn 1012): MENU STYLE NEW's main menu pages for the frontend (frontend_page.cpp, options_menu.cpp).
bool FrontPage(const Frontend* pFrontend)
{
    return FrontPageOf(pFrontend);
}

bool FrontResultsBadge(const Frontend* pFrontend, f32* pRect)
{
    if (!FrontPageOf(pFrontend) || !FrontResultsOf(pFrontend))
    {
        return false;
    }
    ResultsBadge(pRect);
    return true;
}

// reG2-3D (turn 1014): GAME COMPLETE or NICE TRY is the page: its background is the art's band of photos.
bool FrontEndPage(const Frontend* pFrontend)
{
    return FrontPageOf(pFrontend) && FrontEndOf(pFrontend);
}

bool DrawFrontPage(Frontend* pFrontend)
{
    if (!FrontPageOf(pFrontend))
    {
        return false;
    }
    sScale = 1;
    sLeft = 0;
    sTop = 0;
    sFrontRowCount = 0;
    sFrontSpan = false;
    MenuPage* pPage = &pFrontend->mMenuPagesArray[pFrontend->mCurrentPageIdx];
    if (FrontResultsOf(pFrontend))
    {
        FrontResults(pFrontend, pPage);
    }
    else if (FrontEndOf(pFrontend))
    {
        FrontEnd(pFrontend, pPage);
    }
    else if (pFrontend->mCurrentPageIdx == MENUPAGE_START_MENU)
    {
        FrontStart(pFrontend, pPage);
    }
    else if (pFrontend->mCurrentPageIdx == MENUPAGE_PLAY)
    {
        FrontPlay(pFrontend, pPage);
    }
    else
    {
        FrontScoresPage(pFrontend, pPage);
    }
    return true;
}

// reG2-3D (turn 1014): a question on a main menu page in the shell; the row (0 or 1) of the question drawn last
// under a point of the page, -1 for none.
bool DrawFrontDialog(const Frontend* pFrontend, const wchar_t* pTitle, const wchar_t* pQuestion, const wchar_t* pFirst,
                     const wchar_t* pSecond, s32 selected)
{
    if (!FrontPageOf(pFrontend) || FrontResultsOf(pFrontend) || FrontEndOf(pFrontend))
    {
        return false;
    }
    sScale = 1;
    sLeft = 0;
    sTop = 0;
    sFrontRowCount = 0;
    sFrontSpan = false;
    FrontDialog(pTitle, pQuestion, pFirst, pSecond, selected);
    return true;
}

s32 FrontDialogRowAt(f32 x, f32 y)
{
    for (s32 i = 0; i < sFrontRowCount && x >= FrontLeft() && x < FrontRight(); i++)
    {
        if (y >= sFrontRows[i].mTop && y < sFrontRows[i].mBottom)
        {
            return sFrontRows[i].mOption;
        }
    }
    return -1;
}

bool FrontPageMouse(Frontend* pFrontend, f32 x, f32 y, bool moved, bool left, s32 wheel)
{
    if (!FrontPageOf(pFrontend))
    {
        return false;
    }
    if (pFrontend->mState != FrontendState::Menu_Navigation_1 || !(moved || left || wheel) || x < FrontLeft() || x >= FrontRight())
    {
        return true;
    }
    MenuPage* pPage = &pFrontend->mMenuPagesArray[pFrontend->mCurrentPageIdx];
    for (s32 i = 0; i < sFrontRowCount; i++)
    {
        const FrontRow& row = sFrontRows[i];
        if (y < row.mTop || y >= row.mBottom)
        {
            continue;
        }
        pPage->mCurrentOptionIdx = static_cast<u16>(row.mOption); // silently, as HandleMouse
        if (wheel && row.mValue)
        {
            (wheel < 0 ? pFrontend->mLeftPressed : pFrontend->mRightPressed) = true;
        }
        else if (left && row.mValue && x >= row.mValueLeft)
        {
            (x < row.mValueMiddle ? pFrontend->mLeftPressed : pFrontend->mRightPressed) = true;
        }
        else if (left)
        {
            pFrontend->mReturnPressed = true;
        }
        break;
    }
    return true;
}

// reG2-3D (turn 1011): MENU STYLE NEW for the menus' callers (the pause menu, the frontend's page).
bool ModernStyle()
{
    return Modern();
}

void DrawModernChrome(f32 scale, f32 left, f32 top)
{
    sScale = scale;
    sLeft = left;
    sTop = top;
    ModernChrome();
}

wchar_t KeyCap(s32 dik)
{
#if defined(GTA2_PORT_SDL)
    if (const int c = port_KeyChar(dik))
    {
        return static_cast<wchar_t>(c);
    }
#endif
    return dik == DIK_Q ? L'Q' : dik == DIK_E ? L'E' : dik == DIK_M ? L'M' : L'?';
}

bool PadMode()
{
#if defined(GTA2_PORT_SDL)
    return port_PadMode();
#else
    return false;
#endif
}

void Open()
{
    sPage = kMainPage;
    sSelected[kMainPage] = 0;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): start gameplay pauses on the map tab with the tab bar focused; frontend menus
    // keep their old pages.
    sPauseTabsActive = port_GameRunning();
    sPauseTabBar = port_GameRunning();
    sPauseTabHover = -1;
    sPauseTab = kMapTab;
    PortPauseMenuGta2::ResetMapPage();
    memset(sPauseSelections, 0, sizeof(sPauseSelections));
    sRetry = PortSaves::kNoCheckpoint;
    sStatRows = 0;
    sTranscript = -1;
    sMap = false;
    sNumSaves = 0;
    // reG2-3D: the delete question's state
    sSaveChoice = -1;
    sDeleteEntry = PortSaves::Entry();
    sDeleteReturn = kSavesPage;
    sDeleteReturnRow = 0;
    sDeleteName[0] = 0;
    sQuitChoices = false;
    sQuitBlocked = NULL;
    sRadio = NULL;
    sPhoto = false;
    sNetwork = false;
    sReady = 0;
    sVote[0] = 0;
    sCapturing = -1;
    sDragging = false;
    // reG2-3D (turn 1011): MENU STYLE NEW opens the options on their categories, each page at its top
    sSideFocus = true;
    sOptionsPage = kGamePage;
    memset(sModernScroll, 0, sizeof(sModernScroll));
    sCloseHover = false;
    sPartFocus = false;
    DiscardMouse();
#if defined(GTA2_PORT_SDL)
    port_DeferRegistrySaves(true);
#endif
}

void OfferRetry(PortSaves::Checkpoint kind, s32 money, long long time, const PortSaves::JobName& job, bool selected, bool restart)
{
    sRetry = kind;
    sRestart = restart;
    sRetryMoney = money;
    sRetryTime = time;
    sRetryJob = job;
    const s32 row = kind != PortSaves::kNoCheckpoint && !selected ? 1 : 0;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): keep retry selection associated with GAME rather than the old root list.
    if (sPauseTabsActive)
    {
        sPauseSelections[kGameTab] = row;
        if (sPauseTab == kGameTab && sPage == kMainPage)
        {
            sSelected[kMainPage] = row;
        }
    }
    else
    {
        sSelected[kMainPage] = row;
    }
}

void OfferStatistics(s32 rows)
{
    sStatRows = rows;
}

void OfferMap()
{
    sMap = true;
}

bool OnMap()
{
    return sPage == kMapPage;
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): share pause-tab state with the full-screen pause renderer.
bool PauseTabsActive()
{
    return sPauseTabsActive;
}

bool PauseTabBar()
{
    return sPauseTabsActive && sPauseTabBar;
}

bool PauseTabContent()
{
    return sPauseTabsActive && (sPage == kMapPage || sPage == kStatsPage || sPage == kTranscriptPage);
}

PauseTab ActivePauseTab()
{
    return sPauseTab;
}

void SelectPauseTab(PauseTab tab)
{
    const s32 index = static_cast<s32>(tab);
    if (!sPauseTabsActive || index < 0 || index >= kNumPauseTabs)
    {
        return;
    }
    if (sPage == kMainPage)
    {
        sPauseSelections[sPauseTab] = sSelected[kMainPage];
    }
    sPauseTab = tab;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): each tab shows its page straight away (the map, the statistics, the load
    // warning), or its list of actions/settings.
    sPage = TabRootPage(tab);
    // reG2-3D (turn 1011): MENU STYLE NEW's OPTIONS tab shows a category, the input on the categories, its rows kept
    if (Modern() && tab == kOptionsTab)
    {
        sSideFocus = true;
        return;
    }
    if (sPage == kMainPage)
    {
        Item items[kMaxItems];
        const s32 count = Items(kMainPage, items);
        sSelected[kMainPage] = count > 0 && sPauseSelections[sPauseTab] < count ? sPauseSelections[sPauseTab] : 0;
    }
    else
    {
        sSelected[sPage] = sPage == kLoadPage || sPage == kDeletePage ? 1 : (sPage == kQuitPage && sQuitBlocked ? 2 : 0);
    }
}

void ShowMap()
{
    GoTo(kMapPage);
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the map's own key opens its page with the map's controls already in hand.
    if (sPauseTabsActive)
    {
        sPauseTab = kMapTab;
        sPauseTabBar = false;
    }
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): expose the menu's selected text treatment to the pause-tab renderer.
f32 ScreenText(const wchar_t* pEnglish, f32 x, f32 y, f32 scale, bool small, bool draw, bool selected)
{
    const f32 left = sLeft, top = sTop, oldScale = sScale;
    sLeft = x;
    sTop = y;
    sScale = scale;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): measure and draw tab labels with the same selected-state rendering as menu rows.
    const f32 width = TextAt(Translate(pEnglish), 0, 0, small ? gFrontendFont6 : MenuFont(), selected, false, draw);
    sLeft = left;
    sTop = top;
    sScale = oldScale;
    return width * scale;
}

// reG2-3D (turn 742): the page title in the frontend's title font, palette 5 (the frontend's own title elements draw
// with it), its top left at a screen position, at that scale (as ScreenText); the pause pages' header uses it.
void DrawPageTitle(const wchar_t* pText, f32 x, f32 y, f32 scale)
{
    if (pText)
    {
        DrawString(pText, Fx(x), Fx(y), gFrontendTitleFont, Fx(scale), palette_types_enum::font_remaps_8, 5, 0, 0);
    }
}

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a text already translated (the GAMEPAD LAYOUT page's labels)
f32 ScreenRawText(const wchar_t* pText, f32 x, f32 y, f32 scale, bool small, bool draw)
{
    const f32 left = sLeft, top = sTop, oldScale = sScale;
    sLeft = x;
    sTop = y;
    sScale = scale;
    const f32 width = TextAt(pText, 0, 0, small ? gFrontendFont6 : MenuFont(), false, false, draw);
    sLeft = left;
    sTop = top;
    sScale = oldScale;
    return width * scale;
}

void OfferTranscript(f32 height)
{
    sTranscript = height;
}

bool OnTranscript(f32* pTop, f32* pRoom)
{
    *pTop = ListTop();
    *pRoom = kHintsY - kLineStep - kGapStep - ListTop();
    // reG2-3D (turn 1011): MENU STYLE NEW: inside the page's panel under the tab row
    if (Modern())
    {
        *pTop = PortMenuShell::kContentTopTabs + 12;
        *pRoom = ModernBottom() - PortMenuShell::kContentTopTabs - 24;
    }
    return sPage == kTranscriptPage;
}

bool OnStatistics(f32* pTop, f32* pStep)
{
    *pTop = ListTop();
    *pStep = kStatStep;
    // reG2-3D (turn 1011): MENU STYLE NEW: the rows in the middle of the page's panel under the tab row
    if (Modern())
    {
        const f32 height = sStatRows * kStatStep;
        *pTop = Max(PortMenuShell::kContentTopTabs + 10,
                    (PortMenuShell::kContentTopTabs + ModernBottom() - height) / 2);
    }
    return sPage == kStatsPage;
}

void OfferPhoto(bool offered)
{
    sPhoto = offered;
}

void OfferRadio(const wchar_t* pStation)
{
    sRadio = pStation;
}

s32 StationKey(s32 dik)
{
    for (s32 next = 0; next < 2; next++)
    {
        if (dik && GetKey(kPreviousStationControl + next) == dik)
        {
            return next;
        }
    }
    return -1;
}

void OfferQuitChoices(const wchar_t* pBlocked)
{
    sQuitChoices = true;
    sQuitBlocked = pBlocked;
}

void OfferSaves(const PortSaves::Entry* pEntries, s32 count, const bool* pCities)
{
    sNumSaves = count < PortSaves::kMaxSaves ? count : PortSaves::kMaxSaves;
    memcpy(sSaves, pEntries, sNumSaves * sizeof(sSaves[0]));
    sTab = -1;
    for (s32 c = 0; c < PortSaves::kNumCities; c++)
    {
        sTabEnabled[c] = pCities[c];
        for (s32 i = 0; i < sNumSaves; i++)
        {
            sTabEnabled[c] = sTabEnabled[c] || sSaves[i].mMainStage == c;
        }
        sTab = sTab < 0 && sTabEnabled[c] ? c : sTab;
    }
    sTab = sNumSaves ? sSaves[0].mMainStage : (sTab < 0 ? 0 : sTab);
    // reG2-3D: the new list picks its own save row
    sSaveChoice = -1;
}

void OpenSaves(const PortSaves::Entry* pEntries, s32 count, const bool* pCities)
{
    Open();
    OfferSaves(pEntries, count, pCities);
    GoTo(kSavesPage);
}

void OfferNetwork(s32 ready, const wchar_t* pVote)
{
    Item items[kMaxItems];
    s32 n = Items(kMainPage, items);
    s32& selected = sSelected[kMainPage];
    const Item was = items[selected < n ? selected : n - 1];
    sNetwork = true;
    sReady = ready;
    wcsncpy(sVote, pVote ? pVote : L"", kTextLength - 1);
    sVote[kTextLength - 1] = 0;
    n = Items(kMainPage, items);
    s32 i = 0;
    while (i < n && !(items[i].mKind == was.mKind && items[i].mArg == was.mArg))
    {
        i++;
    }
    // A line gone (a vote ended): the one in its place.
    selected = i < n ? i : (selected < n ? selected : n - 1);
}

bool OnPlayers()
{
    return sPage == kPlayersPage;
}

bool OnLeaveQuestion()
{
    return sNetwork && sPage == kQuitPage;
}

bool OnSaves()
{
    return sPage == kSavesPage;
}

const PortSaves::Entry& SelectedSave()
{
    Item items[kMaxItems];
    const s32 count = Items(kSavesPage, items);
    const s32 selected = sSelected[kSavesPage];
    return sSaves[selected < count && items[selected].mKind == kSave ? items[selected].mArg : 0];
}

// reG2-3D: the profile's saves as the list reads them now (the frontend's levels for an original page, the pause
// menu's from the game); false if no list was read.
s32 ListSavesNow(PortSaves::Entry* pSaves, bool* pCities)
{
    return PortOptionsMenu::ListSaves(port_GameRunning() ? NULL : gFrontend, pSaves, pCities);
}

// The manual save of that slot, if one is written there (the pause menu's SAVE GAME row deletes it).
bool FindManualSave(s32 index, PortSaves::Entry* pEntry)
{
    PortSaves::Entry saves[PortSaves::kMaxSaves];
    bool cities[PortSaves::kNumCities];
    const s32 count = ListSavesNow(saves, cities);
    for (s32 i = 0; i < count; i++)
    {
        if (saves[i].mKind == PortSaves::kManual && saves[i].mManualSlot == index)
        {
            *pEntry = saves[i];
            return true;
        }
    }
    return false;
}

void ClampSelection(Page page)
{
    Item items[kMaxItems];
    const s32 count = Items(page, items);
    s32& selected = sSelected[page];
    selected = selected < 0 ? 0 : (selected >= count ? (count > 0 ? count - 1 : 0) : selected);
}

// After a delete: the saves are listed again, the city tab and the row where they still are.
void ReloadSaves()
{
    const s32 tab = sTab;
    PortSaves::Entry saves[PortSaves::kMaxSaves];
    bool cities[PortSaves::kNumCities];
    const s32 count = ListSavesNow(saves, cities);
    OfferSaves(saves, count, cities);
    if (tab >= 0 && tab < PortSaves::kNumCities && sTabEnabled[tab])
    {
        sTab = tab;
    }
    ClampSelection(kSavesPage);
}

// The save's delete question, CANCEL first; pName is what the question shows (a save's heading).
void BeginDelete(const PortSaves::Entry& save, Page returnPage, s32 returnRow, const wchar_t* pName)
{
    sDeleteEntry = save;
    sDeleteReturn = returnPage;
    sDeleteReturnRow = returnRow;
    wcsncpy(sDeleteName, pName ? pName : L"", kTextLength - 1);
    sDeleteName[kTextLength - 1] = 0;
    GoTo(kDeletePage);
    sSelected[kDeletePage] = 1;
}

// DELETE on the confirmation page: removes the save, refreshes the list and the SAVE GAME row, goes back.
Result FinishDelete()
{
    PortSaves::Delete(gGameSession.GetPlySlotIdx(), sDeleteEntry);
    if (sDeleteEntry.mKind == PortSaves::kRetry)
    {
        sRetry = PortSaves::kNoCheckpoint;
    }
    PortSaveAny::Refresh();
    sSaveChoice = -1;
    const Page back = sDeleteReturn;
    const s32 row = sDeleteReturnRow;
    GoTo(back);
    sSelected[back] = row;
    ReloadSaves();
    if (back == kSavesPage)
    {
        // back on a save row of the city, or on BACK when it has none left
        s32 saveRows = 0;
        for (s32 i = 0; i < sNumSaves; i++)
        {
            if (sSaves[i].mMainStage == sTab)
            {
                saveRows++;
            }
        }
        sSelected[kSavesPage] = saveRows > 0 ? (row < saveRows ? row : saveRows - 1) : 0;
    }
    else
    {
        ClampSelection(back);
    }
    if (back == kMainPage && sPauseTabsActive)
    {
        sPauseSelections[sPauseTab] = sSelected[kMainPage];
    }
    return kWentBack;
}

// reG2-3D: the page covers the frontend's logo pad (frontend_page.cpp blacks the stretched art's logo out over it).
bool LogoHidden()
{
    return HidesLogo();
}

void Close()
{
    // reG2-3D (docs-3d/UPSTREAM-3D.md): frontend menus must not retain gameplay pause-tab mode.
    sPauseTabsActive = false;
    sPauseTabBar = false;
#if defined(GTA2_PORT_SDL)
    port_DeferRegistrySaves(false);
#endif
}

Result HandleInput(Input input)
{
    // reG2-3D (turn 1148): the keys take over from the pointer: the tab it lit goes dark
    sPauseTabHover = -1;
    sTabHover = -1;
    // reG2-3D (turn 1011): MENU STYLE NEW's tab row and categories take the input first (menu_modern.inl); a page's
    // own rows are handled below as in the classic menu.
    if (Modern())
    {
        Result result;
        if (ModernInput(input, &result))
        {
            return result;
        }
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the pause tab bar takes every arrow over its 3x2 grid; Enter enters the
    // selected tab's page and hands the input to it.
    if (sPauseTabsActive && sPauseTabBar)
    {
        const s32 tab = static_cast<s32>(sPauseTab);
        const s32 row = tab / 3, column = tab % 3;
        switch (input)
        {
            case kUp:
            case kDown:
                SelectPauseTab(static_cast<PauseTab>((row ^ 1) * 3 + column));
                return input == kUp ? kMovedUp : kMovedDown;
            case kLeft:
            case kRight:
                SelectPauseTab(static_cast<PauseTab>(row * 3 + (column + (input == kRight ? 1 : 2)) % 3));
                return input == kLeft ? kLowered : kRaised;
            case kSelect:
            {
                Item tabItems[kMaxItems];
                const s32 tabCount = Items(sPage, tabItems);
                if (tabCount <= 0 || (tabCount == 1 && tabItems[0].mKind == kUnavailable))
                {
                    return kNothing;
                }
                sPauseTabBar = false;
                return kEntered;
            }
            default:
                return Back();
        }
    }
    Item items[kMaxItems];
    const s32 count = Items(sPage, items);
    s32& selected = sSelected[sPage];
    // reG2-3D (docs-3d/UPSTREAM-3D.md): an unavailable tab can have no actionable content.
    if (count <= 0)
    {
        return kNothing;
    }
    selected = selected >= 0 && selected < count ? selected : 0;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the map, statistics and brief pages have no rows of their own; only Escape
    // reaches the caller's back.
    if (PauseTabContent() && input != kCancel)
    {
        return kNothing;
    }
    const Item& item = items[selected];
    // reG2-3D: DELETE SAVE deletes the save row the city was last on
    if (sPage == kSavesPage && item.mKind == kSave)
    {
        sSaveChoice = item.mArg;
    }
    // reG2-3D: upstream's kClear is kDelete here, below
    switch (input)
    {
        case kUp:
            selected = (selected + count - 1) % count;
            return kMovedUp;
        case kDown:
            selected = (selected + 1) % count;
            return kMovedDown;
        case kLeft:
        case kRight:
            if (sPage == kSavesPage)
            {
                return ChangeTab(sTab + (input == kLeft ? -1 : 1), input == kLeft ? -1 : 1);
            }
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE GAME's slot line
            if (item.mKind == kSaveSlot)
            {
                PortSaveAny::CycleSlot(input == kLeft ? -1 : 1);
                return input == kLeft ? kLowered : kRaised;
            }
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GAMEPAD LAYOUT's view switches ON FOOT / IN A CAR
            if (item.mKind == kPadView)
            {
                PortPadLayout::ToggleView();
                return input == kLeft ? kLowered : kRaised;
            }
            if (item.mKind == kRadio)
            {
                return input == kLeft ? kPreviousStation : kNextStation;
            }
            if (!IsEnabled(item))
            {
                return kNothing;
            }
            if (item.mKind == kSetting)
            {
                PortSettings::Change(static_cast<PortSettings::Id>(item.mArg), input == kLeft ? -1 : 1);
                return input == kLeft ? kLowered : kRaised;
            }
#if defined(GTA2_PORT_SDL)
            if (item.mKind == kBinding)
            {
                const s32 column = sColumn + (input == kLeft ? -1 : 1);
                if (column < 0 || column >= kColumns)
                {
                    return kNothing;
                }
                sColumn = column;
                return input == kLeft ? kLowered : kRaised;
            }
#endif
            return kNothing;
        case kDelete:
            // reG2-3D: upstream's kClear (PR 183) is this fork's kDelete
            if (item.mKind == kBinding)
            {
                return ClearBinding(item);
            }
            // reG2-3D: Delete (the pad's X) on a save row or on DELETE SAVE asks to delete that save; on the pause
            // menu's SAVE GAME row the manual slot it points at
            if (sPage == kSavesPage && (item.mKind == kSave || item.mKind == kDeleteSave))
            {
                const s32 choice = item.mKind == kSave ? item.mArg : SaveChoice();
                if (choice >= 0)
                {
                    BeginDelete(sSaves[choice], kSavesPage, selected, ItemName(Item{kSave, choice, false}));
                    return kEntered;
                }
                return kNothing;
            }
            if (sPage == kMainPage && item.mKind == kSaveSlot)
            {
                PortSaves::Entry entry;
                if (FindManualSave(PortSaveAny::Slot(), &entry))
                {
                    BeginDelete(entry, kMainPage, selected, SaveTitle(entry));
                    return kEntered;
                }
            }
            return kNothing;
        case kSelect:
            switch (item.mKind)
            {
                case kGoTo:
                    GoTo(static_cast<Page>(item.mArg));
                    return kEntered;
                case kSetting:
                    if (!IsEnabled(item))
                    {
                        return kNothing;
                    }
                    if (PortSettings::ConfirmDisplayMode(static_cast<PortSettings::Id>(item.mArg)))
                    {
                        return kEntered; // reG2-3D (upstream issue #284): the new full screen mode is kept
                    }
                    PortSettings::Change(static_cast<PortSettings::Id>(item.mArg), 1);
                    return kRaised;
                case kBinding:
#if defined(GTA2_PORT_SDL)
                    if (item.mArg == kScoresControl && sColumn == kPadColumn)
                    {
                        return kNothing; // Back, whose short press is the network game's ready and yes
                    }
                    port_CaptureStart();
#else
                    if (!gFrontend)
                    {
                        return kNothing;
                    }
                    memcpy(sPrevKeys, gFrontend->mKeys, sizeof(sPrevKeys));
#endif
                    sCapturing = item.mArg;
                    return kEntered;
                case kDefaultKeys:
                    DefaultKeys();
                    return kEntered;
                case kBack:
                    return Back();
                // reG2-3D (docs-3d/UPSTREAM-3D.md): pressing Enter on empty category content is a no-op.
                case kUnavailable:
                    return kNothing;
                case kResume:
                    return kClosed;
                case kRadio:
                    return kNextStation;
                case kPhoto: // reG2-3D (turn 1190)
                    return kPhotoMode;
                // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE GAME writes the selected slot
                case kSaveSlot:
                {
                    if (!PortSaveAny::SaveSelected())
                    {
                        return kNothing;
                    }
                    // reG2-3D: the LOAD tab lists the new save at once
                    PortSaves::Entry saves[PortSaves::kMaxSaves];
                    bool cities[PortSaves::kNumCities];
                    OfferSaves(saves, PortOptionsMenu::ListSaves(NULL, saves, cities), cities);
                    return kEntered;
                }
                // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GAMEPAD LAYOUT's view
                case kPadView:
                    PortPadLayout::ToggleView();
                    return kRaised;
                case kReady:
                    return kReadyChosen;
                case kVoteYes:
                    return kVotedYes;
                case kVoteNo:
                    return kVotedNo;
                case kSave:
                    return kLoadSave;
                // reG2-3D: the saves page's DELETE SAVE row and the confirmation
                case kDeleteSave:
                {
                    const s32 choice = SaveChoice();
                    if (choice < 0)
                    {
                        return kNothing;
                    }
                    BeginDelete(sSaves[choice], kSavesPage, selected, ItemName(Item{kSave, choice, false}));
                    return kEntered;
                }
                case kDeleteConfirm:
                    return FinishDelete();
                case kRetry:
                    return kRetryCheckpoint;
                case kContinue:
                    GoTo(kSavesPage);
                    sTab = sSaves[0].mMainStage;
                    return kEntered;
                case kSaveAndQuit:
                    return IsEnabled(item) ? kSaveAndQuitGame : kNothing;
                default:
                    if ((sQuitChoices || sNetwork) && !item.mArg)
                    {
                        GoTo(kQuitPage);
                        return kEntered;
                    }
                    return kQuitGame;
            }
        default:
            return Back();
    }
}

bool IsCapturing()
{
    return sCapturing >= 0;
}

// F3 to F12 stay the game's own keys (brief, zone name, chat, debug cameras), never a control; F1 and F2 are the
// stations' by default, as in the original.
bool IsFunctionKey(s32 key)
{
    return (key >= DIK_F3 && key <= DIK_F10) || key == DIK_F11 || key == DIK_F12;
}

Result UpdateCapture()
{
    if (sCapturing < 0)
    {
        return kNothing;
    }
    // Escape and Start cancel; B also on the keyboard columns, Back on the pad column.
#if defined(GTA2_PORT_SDL)
    const s32 key = port_CapturedKey();
    const s32 pad = port_CapturedPad();
#else
    const s32 key = FrontendKeyPressed();
    const s32 pad = -1;
#endif
    const bool padColumn = sColumn == kPadColumn;
    if (key == DIK_ESCAPE || pad == kPadStart || (!padColumn && pad == kPadB) || (padColumn && pad == kPadBack))
    {
        sCapturing = -1;
        return kWentBack;
    }
    if (sColumn != kKeyColumn && (key == DIK_DELETE || key == DIK_BACK))
    {
        SetBinding(sColumn, sCapturing, padColumn ? -1 : 0);
        sCapturing = -1;
        return kLowered;
    }
    const s32 binding = padColumn ? pad : key;
    if (binding < 0 || (!padColumn && (binding == 0 || IsFunctionKey(binding))) ||
        (sColumn == kKeyColumn && binding >= kMouseCode))
    {
        return kNothing;
    }
    Bind(sColumn, sCapturing, binding);
    sCapturing = -1;
    // A click bound stays out of the menu.
    DiscardMouse();
    return kEntered;
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): a click on a pause tab shows that tab's page with the input in it, as Enter on the
// bar does; a tab with nothing to show leaves the input on the bar.
Result ClickTab(s32 tab)
{
    const s32 previous = static_cast<s32>(sPauseTab);
    if (tab != previous)
    {
        SelectPauseTab(static_cast<PauseTab>(tab));
    }
    Item items[kMaxItems];
    const s32 count = Items(sPage, items);
    const bool empty = count <= 0 || (count == 1 && items[0].mKind == kUnavailable);
    sPauseTabBar = empty;
    if (empty && tab == previous)
    {
        return kNothing;
    }
    return tab == previous ? kEntered : (tab < previous ? kLowered : kRaised);
}

// reG2-3D (turn 1011): MENU STYLE NEW: the tab before or after the shown one in the row's order, the input on the row.
Result StepPauseTab(s32 step)
{
    if (!sPauseTabsActive || sCapturing >= 0)
    {
        return kNothing;
    }
    const s32 position = ModernTabPosition(sPauseTab) + (step < 0 ? kNumPauseTabs - 1 : 1);
    SelectPauseTab(kModernTabs[position % kNumPauseTabs]);
    sPauseTabBar = true;
    sPauseTabHover = -1;
    return step < 0 ? kLowered : kRaised;
}

#if defined(GTA2_PORT_SDL)
bool HoldPage()
{
    if (!Modern() || port_FrameCount() - sMouseFrame > 2)
    {
        return false;
    }
    sDragged = sFling = sDragSpeed = 0;
    sDragTime = timeGetTime();
    return true;
}

void DragPage(f32 travel)
{
    const u32 now = timeGetTime();
    const f32 seconds = static_cast<f32>(now > sDragTime ? now - sDragTime : 1) / 1000.0f;
    sDragged += travel;
    // The speed over the last moves, not the last one's alone: a finger's events come unevenly.
    const f32 k = seconds > 0.08f ? 1.0f : seconds / 0.08f;
    sDragSpeed += (travel / seconds - sDragSpeed) * k;
    sDragTime = now;
}

void DropPage()
{
    sFling = timeGetTime() - sDragTime < 80 ? sDragSpeed : 0.0f;
    sFlingTime = timeGetTime();
}
#endif

Result ClickPauseTab(f32 scale, f32 left, f32 top, f32 x, f32 y)
{
    // reG2-3D (turn 1011): MENU STYLE NEW's tab row
    if (Modern() && PortMenuShell::CloseAt((x - left) / scale, (y - top) / scale))
    {
        return ModernClose();
    }
    if (Modern() && ModernBackButton() && PortMenuShell::BackAt((x - left) / scale, (y - top) / scale))
    {
        return kToHeadset;
    }
    const s32 tab = Modern() ? ModernTabAt((x - left) / scale, (y - top) / scale)
                             : PortPauseMenuGta2::PauseTabAt((x - left) / scale, (y - top) / scale);
    return tab >= 0 ? ClickTab(tab) : kNothing;
}

void HoverPauseTab(f32 scale, f32 left, f32 top)
{
#if defined(GTA2_PORT_SDL)
    // The page that takes the mouse itself (the MAP) has already taken this frame's moves: the pointer's place and
    // whether it moved this frame are still to be had.
    if (!sPauseTabsActive || !Modern() || port_MouseMovedFrame() != port_FrameCount())
    {
        return;
    }
    float frameX = 0.0f;
    float frameY = 0.0f;
    port_MousePos(&frameX, &frameY);
    sPauseTabHover = ModernTabAt((frameX - left) / scale, (frameY - top) / scale);
    sCloseHover = PortMenuShell::CloseAt((frameX - left) / scale, (frameY - top) / scale);
    sBackHover = ModernBackButton() && PortMenuShell::BackAt((frameX - left) / scale, (frameY - top) / scale);
#else
    (void)scale;
    (void)left;
    (void)top;
#endif
}

Result HandleMouse(f32 scale, f32 left, f32 top)
{
#if defined(GTA2_PORT_SDL)
    // reG2-3D (turn 1011): MENU STYLE NEW's pages take the mouse themselves (menu_modern.inl)
    if (Modern())
    {
        return ModernMouse(scale, left, top);
    }
    float frameX;
    float frameY;
    int leftClicks;
    int rightClicks;
    int wheel;
    const bool moved = port_TakeMouse(&frameX, &frameY, &leftClicks, &rightClicks, &wheel);
    sRoom = Max(0, left / scale - 10);
    if (sCapturing >= 0)
    {
        // The right button cancels, but binds as a second key.
        if (rightClicks && sColumn != kAltColumn)
        {
            sCapturing = -1;
            return kWentBack;
        }
        return kNothing;
    }
    if (rightClicks)
    {
        sDragging = false;
        return Back();
    }
    const f32 x = (frameX - left) / scale;
    const f32 y = (frameY - top) / scale;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the bottom category bar is clickable while pause tabs are active.
    if (sPauseTabsActive)
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): use the two-row tab grid for mouse hit testing.
        const s32 hitTab = PortPauseMenuGta2::PauseTabAt(x, y);
        if (hitTab >= 0)
        {
            // reG2-3D (turn 1127): pointing at a tab opens nothing; a click does.
            return leftClicks ? ClickTab(hitTab) : kNothing;
        }
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the layout is built before the saves tabs' hit test (its vertical offset).
    Layout layout;
    GetLayout(&layout);
    const s32 tab = sPage == kSavesPage ? TabAt(layout, x, y) : -1;
    sTabHover = moved ? (tab < PortSaves::kNumCities ? tab : -1) : sTabHover;
    if (tab >= 0 && leftClicks)
    {
        const s32 step = tab == PortSaves::kNumCities ? -1 : 1;
        return tab < PortSaves::kNumCities ? ChangeTab(tab, 0) : ChangeTab(sTab + step, step);
    }
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the layout was built above, for the saves tabs as well as the rows.
    s32& selected = sSelected[sPage];
    sDragging = sDragging && port_MouseLeftDown();
    if (sDragging)
    {
        return SetSliderAt(layout.mItems[selected], x, layout.mColumnX[0]);
    }
    const s32 line = LineAt(layout, x, y);
    if (line < 0)
    {
        return kNothing;
    }
    const Item& item = layout.mItems[line];
    // Pointing moves the selection silently, so sweeping over the lines gives no burst of sounds.
    if (moved || leftClicks || wheel)
    {
        selected = line;
        // Over a binding's input, that column.
        for (s32 c = 0; c < layout.mColumns && item.mKind == kBinding; c++)
        {
            sColumn = x >= layout.mColumnX[c] - kArrowGap - 6 ? c : sColumn;
        }
    }
    if (!IsEnabled(item))
    {
        return kNothing;
    }
    Slider slider;
    if (leftClicks && GetSlider(item, &slider) && x >= layout.mColumnX[0] - 6 && x < layout.mColumnX[0] + kSliderWidth + 6)
    {
        sDragging = true;
        return SetSliderAt(item, x, layout.mColumnX[0]);
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE GAME's slot line takes the wheel and the arrows; a click
    // elsewhere saves (the select path below).
    if ((item.mKind == kSetting || item.mKind == kRadio || item.mKind == kSaveSlot) && (wheel || leftClicks))
    {
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE GAME's slot line lowers/raises the slot, the others change a value.
        // The left arrow lowers, the rest of the line raises.
        wchar_t texts[kMaxTexts][kTextLength];
        ItemValues(item, texts);
        f32 nameX;
        f32 valueX;
        PlaceRow(layout, item, texts[0], true, &nameX, &valueX);
        const f32 leftX = valueX - TextOffset(item); // a slider's track comes before its value
        const bool lower = wheel ? wheel < 0 : x >= leftX - kArrowGap * 2 && x < leftX - 2;
        if (item.mKind == kSaveSlot)
        {
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the wheel and both arrows pick the slot, the rest of the line saves
            const f32 rightX = valueX + Width(texts[0], MenuFont());
            if (wheel || lower || (x >= rightX + 2 && x < rightX + kArrowGap * 2))
            {
                PortSaveAny::CycleSlot(lower ? -1 : 1);
                return lower ? kLowered : kRaised;
            }
        }
        else
        {
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the other options change their value
            if (item.mKind == kRadio)
            {
                return lower ? kPreviousStation : kNextStation;
            }
            PortSettings::Change(static_cast<PortSettings::Id>(item.mArg), lower ? -1 : 1);
            return lower ? kLowered : kRaised;
        }
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a click or the wheel on GAMEPAD LAYOUT's view switches it
    if (item.mKind == kPadView && (wheel || leftClicks))
    {
        PortPadLayout::ToggleView();
        return kRaised;
    }
    if (leftClicks)
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): a click on a pause page's row hands the input to the page and takes the row.
        sPauseTabBar = false;
        return HandleInput(kSelect);
    }
    return kNothing;
#else
    return kNothing;
#endif
}

const wchar_t* Title()
{
    // reG2-3D (turn 1011): MENU STYLE NEW's options are one page: the category is named in its column
    if (Modern() && IsOptionsPage(sPage))
    {
        return Translate(L"OPTIONS");
    }
    return Translate(sNetwork && sPage == kQuitPage ? L"LEAVE GAME" : kTitles[sPage]);
}

void Draw(f32 scale, f32 left, f32 top, bool panel)
{
    // reG2-3D (turn 1011): MENU STYLE NEW draws the page in the shell (menu_modern.inl); the classic menu follows
    if (Modern())
    {
        ModernDraw(scale, left, top);
        return;
    }
    sRoom = Max(0, left / scale - 10);
    sScale = scale;
    sLeft = left;
    sTop = top;
    Layout layout;
    GetLayout(&layout);
    const s16 normal = MenuFont();
    const f32 underPage = layout.mUnderPage;
    const bool inGame = port_GameRunning();
    const f32 hintsY = inGame ? layout.mBottom + kLineStep : kHintsY;
    // The help and requirement lines inside the panel, or between the frontend's logos once that low.
    const bool logos = !inGame && underPage + kLineStep + kTextBottom > kLogosTop;
    const f32 helpLeft = inGame ? layout.mPanelLeft + 10 : (logos ? kLeftLogoRight : 20);
    const f32 helpRight = logos ? kRightLogoLeft : layout.mPanelRight - 10;
    if (panel)
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the pause renderer supplies a full-screen background instead of the old panel.
        if (!sPauseTabsActive)
        {
            Rect(layout.mPanelLeft, kGamePanelTop, layout.mPanelRight, hintsY + kGameListTop - kGamePanelTop, 0);
        }
        // reG2-3D (docs-3d/UPSTREAM-3D.md): name the in-game root page as the pause menu.
        const wchar_t* pageTitle = Title();
        if (inGame && PortPauseMenu::IsOpen() && sPage == kMainPage)
        {
            pageTitle = Translate(L"PAUSE MENU");
        }
        // reG2-3D (turn 742, turn 770): the pause pages draw the page's title and the GTA2 logo over the backdrop — no
        // red title bar (that is the frontend's pages' header).
        PortPauseMenuGta2::DrawPageHeader(scale, left, top, pageTitle);
    }
    if (HidesLogo())
    {
        Rect(kGta2LogoLeft, kGta2LogoTop, kGta2LogoRight, kGta2LogoBottom, 0);
    }
    for (s32 c = 0; c < layout.mColumns && layout.mControls; c++)
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the headings follow the pause page's vertical centring.
        Text(Translate(kColumnNames[c]), layout.mColumnX[c], ListTop() - 20 + layout.mOffsetY, normal);
    }
    if (sPage == kSavesPage)
    {
        DrawTabs(layout);
    }
    if (sPage == kTranscriptPage && !sTranscript)
    {
        const wchar_t* pEmpty = Translate(L"NO MESSAGES YET");
        Text(pEmpty, 320 - Width(pEmpty, normal) / 2, ListTop(), normal, false, true);
    }
    if (sPage == kLoadPage)
    {
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the load warning sits above its choices, centred with the page.
        const wchar_t* pQuestion = Translate(L"PROGRESS SINCE YOUR LAST SAVE WILL BE LOST");
        DrawHelp(pQuestion, layout.mX, ListTop() + layout.mOffsetY, layout.mX, layout.mPanelRight - 10, false, sPauseTabsActive);
    }
    if (sPage == kDeletePage)
    {
        // reG2-3D: DELETE <save>? above DELETE and CANCEL, centred with the page on the pause tabs
        wchar_t question[kTextLength + 32];
        PortSettings::Format(question, GTA2_COUNTOF(question), Translate(L"DELETE %ls?"), sDeleteName);
        DrawHelp(question, layout.mX, ListTop() + layout.mOffsetY, layout.mX, layout.mPanelRight - 10, false, sPauseTabsActive);
    }
    wchar_t texts[kMaxTexts][kTextLength];
    for (s32 i = 0; i < layout.mCount; i++)
    {
        const Item& item = layout.mItems[i];
        // reG2-3D (docs-3d/UPSTREAM-3D.md): direct tabs render content without a redundant BACK row.
        if (sPauseTabsActive && PauseTabContent() && item.mKind == kBack)
        {
            continue;
        }
        const f32 y = layout.mY[i];
        const bool selected = i == sSelected[sPage];
        const bool dim = !IsEnabled(item);
        ItemValues(item, texts);
        // reG2-3D (docs-3d/UPSTREAM-3D.md): the fullscreen pause menu uses text colour, not a row frame, for selection.
        if (selected && !sPauseTabsActive)
        {
            f32 rowRight = layout.mX + TextAt(ItemName(item), 0, 0, normal, true, false, false) + 14;
            Slider slider;
            if (GetSlider(item, &slider))
            {
                rowRight = Max(rowRight, layout.mColumnX[0] + kSliderWidth + 8);
            }
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE GAME's row width
            if (item.mKind == kSetting || item.mKind == kRadio || item.mKind == kSaveSlot || item.mKind == kBinding ||
                item.mKind == kSave || item.mKind == kDeleteSave || item.mKind == kPadView)
            {
                rowRight = Max(rowRight, layout.mColumnX[0] + TextOffset(item) + Width(texts[0], normal) + 12);
            }
            for (s32 c = 1; c < layout.mColumns && (item.mKind == kBinding || item.mKind == kSave); c++)
            {
                rowRight = Max(rowRight, layout.mColumnX[c] + Width(texts[c], normal) + 10);
            }
            const f32 rowHeight = item.mKind == kRetry ? RetryRows(texts) * layout.mLineStep : layout.mLineStep;
            PortPauseMenuGta2::DrawSelectedRow(scale, sLeft, sTop, layout.mX - 10, y - 2,
                                               rowRight - layout.mX + 10, rowHeight);
        }
        // reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): the binding waiting for a key gets the plugin's moving colour
        // scan behind its row and a bright strip along its foot.
        if (item.mKind == kBinding && sCapturing == item.mArg)
        {
            f32 scanRight = layout.mX + Width(ItemName(item), normal) + 14;
            for (s32 c = 0; c < layout.mColumns; c++)
            {
                scanRight = Max(scanRight, layout.mColumnX[c] + Width(texts[c], normal) + 12);
            }
            DrawCaptureScan(layout.mX - 10, y - 2, scanRight, y + layout.mLineStep - 3);
        }
        if (item.mTitle)
        {
            // reG2-3D (docs-3d/UPSTREAM-3D.md): centre pause-page group titles; on an options page the title sits
            // over the centred block with its rule running to the block's right edge.
            const wchar_t* title = Translate(item.mTitle);
            const f32 titleX = layout.mCentredRows
                ? (640 - Width(title, normal) * 4.0f / 3.0f) / 2
                : layout.mX;
            DrawTitle(title, titleX, y - kTitleStep, sPauseTabsActive ? layout.mBlockRight : layout.mPanelRight - 30);
        }
        if (item.mKind == kRetry)
        {
            // reG2-3D (docs-3d/UPSTREAM-3D.md): centre every RETRY detail row on the pause root.
            const s32 rows = RetryRows(texts);
            for (s32 r = 0; r < rows; r++)
            {
                // reG2-3D (docs-3d/UPSTREAM-3D.md): centre each RETRY summary row on the pause root.
                const bool dimText = r == rows - 1 && !selected;
                const f32 rowX = layout.mCentredRows
                    ? (640 - TextAt(texts[r], 0, 0, normal, selected, dimText, false)) / 2
                    : layout.mX;
                Text(texts[r], rowX, y + r * layout.mLineStep, normal, selected, dimText);
            }
            continue;
        }
        // reG2-3D (docs-3d/UPSTREAM-3D.md): centre pause-root labels and keep RADIO's value attached to its label.
        f32 itemX;
        f32 valueX;
        PlaceRow(layout, item, texts[0], selected, &itemX, &valueX);
        Text(ItemName(item), itemX, y, normal, selected, dim);
        Slider slider;
        if (GetSlider(item, &slider))
        {
            DrawSlider(slider, layout.mColumnX[0], y, selected, dim);
        }
        // reG2-3D (docs-3d/UPSTREAM-3D.md): draw the RADIO value at its centered root position.
        Text(texts[0], valueX, y, normal, selected, dim);
        if (selected && dim && item.mKind == kSetting)
        {
            // reG2-3D (docs-3d/UPSTREAM-3D.md): centre the requirement line with the pause page.
            DrawRequirement(item, Max(layout.mX, helpLeft), underPage, sPauseTabsActive);
        }
        const wchar_t* pHelp = item.mKind == kSetting ? PortSettings::Help(static_cast<PortSettings::Id>(item.mArg)) : NULL;
        // QUIT GAME's choices: why SAVE AND QUIT is greyed, what QUIT loses.
        const wchar_t* pLost = L"PROGRESS SINCE YOUR LAST SAVE WILL BE LOST";
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): why SAVE GAME cannot save now
        pHelp = item.mKind == kSaveSlot ? PortSaveAny::BlockedReason()
                                        : (item.mKind == kSaveAndQuit ? sQuitBlocked : (item.mKind == kQuit && item.mArg && !sNetwork ? pLost : pHelp));
        if (selected && (!dim || item.mKind != kSetting) && pHelp)
        {
            // reG2-3D (docs-3d/UPSTREAM-3D.md): centre the help line with the pause page.
            DrawHelp(Translate(pHelp), Max(layout.mX, helpLeft), underPage, helpLeft, helpRight, true, sPauseTabsActive);
        }
        for (s32 c = 1; c < layout.mColumns && (item.mKind == kBinding || item.mKind == kSave); c++)
        {
            // A pad button's picture, as printed on the pad used last; the directions in words.
            const s32 code = item.mKind == kBinding && c == kPadColumn && sCapturing != item.mArg ? GetBinding(c, item.mArg) : -1;
            if (code >= 0 && code < 12 && PortPrompts::Available())
            {
                GlyphAt(static_cast<PortPrompts::Glyph>(code), layout.mColumnX[c], y, true, selected, kListGlyphHeight);
            }
            else
            {
                Text(texts[c], layout.mColumnX[c], y, normal, selected);
            }
        }
        if (selected && item.mKind == kBinding && layout.mColumns > 1)
        {
            Sprite(kArrowSprite, layout.mColumnX[sColumn] - 12, y + 6);
        }
        // reG2-3D (docs-3d/UPSTREAM-3D.md): keep the RADIO arrows beside its centred label and value.
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): SAVE GAME's arrows beside its value
        if (selected && ((item.mKind == kSetting && !dim && MouseMode()) || item.mKind == kRadio || item.mKind == kSaveSlot))
        {
            const f32 arrowX = layout.mCentredRows && (item.mKind == kRadio || item.mKind == kSaveSlot) ? valueX : layout.mColumnX[0];
            Sprite(kLeftArrowSprite, arrowX - kArrowGap, y + 6);
            Sprite(kArrowSprite, valueX + Width(texts[0], normal) + kArrowGap, y + 6);
        }
    }
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GAMEPAD LAYOUT's pad picture and its labels, under the page's rows
    // down to the bottom of the page (above the pause tabs, or the frontend's hints).
    if (sPage == kPadLayoutPage)
    {
        // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the pad picture between the rows and the help line under it
        const f32 areaTop = layout.mY[layout.mCount - 1] + layout.mLineStep + 6.0f;
        const f32 areaBottom = sPauseTabsActive ? 342.0f : 388.0f;
        PortPadLayout::Draw(scale, left, top, areaTop, areaBottom);
    }
#if defined(REG2_VR)
    if (sPage == kVrPadPage) // reG2-3D (PLAN-VR, turn 1183)
    {
        PortPadLayout::DrawVr(scale, left, top, layout.mY[layout.mCount - 1] + layout.mLineStep + 6.0f, sPauseTabsActive ? 342.0f : 388.0f);
    }
#endif
    // reG2-3D (docs-3d/UPSTREAM-3D.md): fullscreen tabs own their control legend; don't draw the old centered hints.
    if (!sPauseTabsActive)
    {
        DrawHints(hintsY);
    }
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): use translated keyboard, pad, or touch prompts in the pause footer.
void DrawPauseHints(f32 scale, f32 left, f32 top)
{
    using PortPrompts::kNoGlyph;
    const bool pad = PadMode();
    const bool touch = TouchHints();
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the legend follows the pause focus: the tab bar, the map's own controls, an
    // options or saves page, a list of actions, or a direct page with only Escape left.
    // reG2-3D (docs-3d/UPSTREAM-3D.md): the tab bar's four arrows in one row before the one TABS label, not two
    // arrow pairs with a TABS label each.
    static const Hint barKeyboard[] = {
        {{PortPrompts::kKeyLeft, PortPrompts::kKeyRight}, L"ARROWS", L"TABS",
         {PortPrompts::kKeyUp, PortPrompts::kKeyDown}},
        {{PortPrompts::kKeyEnter, kNoGlyph}, L"ENTER", L"OPEN"},
        {{PortPrompts::kKeyEscape, kNoGlyph}, L"ESC", L"RESUME"},
    };
    static const Hint barPad[] = {
        {{PortPrompts::kPadDpadLeft, PortPrompts::kPadDpadRight}, L"D-PAD", L"TABS",
         {PortPrompts::kPadDpadUp, PortPrompts::kPadDpadDown}},
        {{PortPrompts::kPadSouth, kNoGlyph}, L"A", L"OPEN"},
        {{PortPrompts::kPadEast, kNoGlyph}, L"B", L"RESUME"},
    };
    static const Hint barTouch[] = {
        {{kNoGlyph, kNoGlyph}, L"TAP TAB", L"SWITCH"},
        {{kNoGlyph, kNoGlyph}, L"TAP", L"OPEN"},
        {{kNoGlyph, kNoGlyph}, L"BACK", L"RESUME"},
    };
    static const Hint mapKeyboard[] = {
        {{kNoGlyph, kNoGlyph}, L"WASD", L"MOVE"},
        {{PortPrompts::Letter('Q'), PortPrompts::Letter('E')}, L"Q/E", L"ZOOM"},
        {{PortPrompts::kKeyEnter, kNoGlyph}, L"ENTER", L"WAYPOINT"},
        {{kNoGlyph, kNoGlyph}, L"SPACE", L"CENTRE"},
        {{PortPrompts::Letter('L'), kNoGlyph}, L"L", L"LEGEND"},
        {{PortPrompts::kKeyEscape, kNoGlyph}, L"ESC", L"TABS"},
    };
    static const Hint mapPad[] = {
        {{PortPrompts::kPadLeftStick, kNoGlyph}, L"STICK", L"MOVE"},
        {{PortPrompts::kPadRightStick, kNoGlyph}, L"STICK", L"ZOOM"},
        {{PortPrompts::kPadSouth, kNoGlyph}, L"A", L"WAYPOINT"},
        {{PortPrompts::kPadWest, kNoGlyph}, L"X", L"CENTRE"},
        {{PortPrompts::kPadNorth, kNoGlyph}, L"Y", L"LEGEND"},
        {{PortPrompts::kPadEast, kNoGlyph}, L"B", L"TABS"},
    };
    static const Hint mapTouch[] = {
        {{kNoGlyph, kNoGlyph}, L"DRAG", L"MOVE"},
        {{kNoGlyph, kNoGlyph}, L"PINCH", L"ZOOM"},
        {{kNoGlyph, kNoGlyph}, L"TAP", L"WAYPOINT"},
        {{kNoGlyph, kNoGlyph}, L"BACK", L"TABS"},
    };
    static const Hint optionsKeyboard[] = {
        {{PortPrompts::kKeyUp, PortPrompts::kKeyDown}, L"UP/DOWN", L"ITEM"},
        {{PortPrompts::kKeyLeft, PortPrompts::kKeyRight}, L"LEFT/RIGHT", L"CHANGE"},
        {{PortPrompts::kKeyEnter, kNoGlyph}, L"ENTER", L"SELECT"},
        {{PortPrompts::kKeyEscape, kNoGlyph}, L"ESC", L"BACK"},
    };
    static const Hint optionsPad[] = {
        {{PortPrompts::kPadDpadUp, PortPrompts::kPadDpadDown}, L"D-PAD", L"ITEM"},
        {{PortPrompts::kPadDpadLeft, PortPrompts::kPadDpadRight}, L"D-PAD", L"CHANGE"},
        {{PortPrompts::kPadSouth, kNoGlyph}, L"A", L"SELECT"},
        {{PortPrompts::kPadEast, kNoGlyph}, L"B", L"BACK"},
    };
    static const Hint optionsTouch[] = {
        {{kNoGlyph, kNoGlyph}, L"TAP", L"SELECT"},
        {{kNoGlyph, kNoGlyph}, L"BACK", L"BACK"},
    };
    static const Hint savesKeyboard[] = {
        {{PortPrompts::kKeyUp, PortPrompts::kKeyDown}, L"UP/DOWN", L"ITEM"},
        {{PortPrompts::kKeyLeft, PortPrompts::kKeyRight}, L"LEFT/RIGHT", L"CITY"},
        {{PortPrompts::kKeyEnter, kNoGlyph}, L"ENTER", L"SELECT"},
        {{PortPrompts::kKeyEscape, kNoGlyph}, L"ESC", L"BACK"},
        {{PortPrompts::kKeyDelete, kNoGlyph}, L"DEL", L"DELETE"},
    };
    static const Hint savesPad[] = {
        {{PortPrompts::kPadDpadUp, PortPrompts::kPadDpadDown}, L"D-PAD", L"ITEM"},
        {{PortPrompts::kPadDpadLeft, PortPrompts::kPadDpadRight}, L"D-PAD", L"CITY"},
        {{PortPrompts::kPadSouth, kNoGlyph}, L"A", L"SELECT"},
        {{PortPrompts::kPadEast, kNoGlyph}, L"B", L"BACK"},
        {{PortPrompts::kPadWest, kNoGlyph}, L"X", L"DELETE"},
    };
    static const Hint slotKeyboard = {{PortPrompts::kKeyDelete, kNoGlyph}, L"DEL", L"DELETE"};
    static const Hint slotPad = {{PortPrompts::kPadWest, kNoGlyph}, L"X", L"DELETE"};
    static const Hint savesTouch[] = {
        {{kNoGlyph, kNoGlyph}, L"TAP", L"SELECT"},
        {{kNoGlyph, kNoGlyph}, L"BACK", L"BACK"},
    };
    static const Hint itemsKeyboard[] = {
        {{PortPrompts::kKeyUp, PortPrompts::kKeyDown}, L"UP/DOWN", L"ITEM"},
        {{PortPrompts::kKeyEnter, kNoGlyph}, L"ENTER", L"SELECT"},
        {{PortPrompts::kKeyEscape, kNoGlyph}, L"ESC", L"TABS"},
    };
    static const Hint itemsPad[] = {
        {{PortPrompts::kPadDpadUp, PortPrompts::kPadDpadDown}, L"D-PAD", L"ITEM"},
        {{PortPrompts::kPadSouth, kNoGlyph}, L"A", L"SELECT"},
        {{PortPrompts::kPadEast, kNoGlyph}, L"B", L"TABS"},
    };
    static const Hint itemsTouch[] = {
        {{kNoGlyph, kNoGlyph}, L"TAP", L"SELECT"},
        {{kNoGlyph, kNoGlyph}, L"BACK", L"TABS"},
    };
    static const Hint directKeyboard[] = {
        {{PortPrompts::kKeyEscape, kNoGlyph}, L"ESC", L"TABS"},
    };
    static const Hint directPad[] = {
        {{PortPrompts::kPadEast, kNoGlyph}, L"B", L"TABS"},
    };
    static const Hint directTouch[] = {
        {{kNoGlyph, kNoGlyph}, L"BACK", L"TABS"},
    };

    // reG2-3D: the pause menu's SAVE GAME row takes Delete (the pad's X) to delete the manual slot it names
    bool slotDelete = false;
    if (!touch && sPage == kMainPage && !sPauseTabBar)
    {
        Item pageItems[kMaxItems];
        const s32 pageCount = Items(kMainPage, pageItems);
        const s32 pageSelected = sSelected[kMainPage];
        slotDelete = pageSelected >= 0 && pageSelected < pageCount && pageItems[pageSelected].mKind == kSaveSlot;
    }
    const Hint* hints = directKeyboard;
    s32 count = GTA2_COUNTOF_S(directKeyboard);
    bool items = false;
    if (sPauseTabBar)
    {
        hints = touch ? barTouch : (pad ? barPad : barKeyboard);
        count = touch ? GTA2_COUNTOF_S(barTouch) : (pad ? GTA2_COUNTOF_S(barPad) : GTA2_COUNTOF_S(barKeyboard));
    }
    else if (sPage == kMapPage)
    {
        hints = touch ? mapTouch : (pad ? mapPad : mapKeyboard);
        count = touch ? GTA2_COUNTOF_S(mapTouch) : (pad ? GTA2_COUNTOF_S(mapPad) : GTA2_COUNTOF_S(mapKeyboard));
    }
    // reG2-3D: the options pages and their subpages use the options hints
    // reG2-3D (turn 1011): MENU STYLE NEW's categories are a list (the items' hints below)
    else if (sPage >= kGamePage && sPage <= kVrPadPage && !(Modern() && sSideFocus))
    {
        hints = touch ? optionsTouch : (pad ? optionsPad : optionsKeyboard);
        count = touch ? GTA2_COUNTOF_S(optionsTouch) : (pad ? GTA2_COUNTOF_S(optionsPad) : GTA2_COUNTOF_S(optionsKeyboard));
    }
    else if (sPage == kSavesPage)
    {
        hints = touch ? savesTouch : (pad ? savesPad : savesKeyboard);
        count = touch ? GTA2_COUNTOF_S(savesTouch) : (pad ? GTA2_COUNTOF_S(savesPad) : GTA2_COUNTOF_S(savesKeyboard));
    }
    else if (PauseTabContent())
    {
        hints = touch ? directTouch : (pad ? directPad : directKeyboard);
        count = touch ? GTA2_COUNTOF_S(directTouch) : (pad ? GTA2_COUNTOF_S(directPad) : GTA2_COUNTOF_S(directKeyboard));
    }
    else
    {
        hints = touch ? itemsTouch : (pad ? itemsPad : itemsKeyboard);
        count = touch ? GTA2_COUNTOF_S(itemsTouch) : (pad ? GTA2_COUNTOF_S(itemsPad) : GTA2_COUNTOF_S(itemsKeyboard));
        items = true;
    }

    // reG2-3D (docs-3d/UPSTREAM-3D.md): Escape to the tab bar on a tab's own page, or back a level on its subpage.
    Hint shown[8];
    count = count > GTA2_COUNTOF_S(shown) ? GTA2_COUNTOF_S(shown) : count;
    memcpy(shown, hints, sizeof(shown[0]) * static_cast<size_t>(count));
    if (items && sPage != TabRootPage(sPauseTab))
    {
        shown[count - 1].mLabel = Translate(L"BACK");
    }
    // reG2-3D (turn 1011): MENU STYLE NEW: a row of tabs takes left and right only; out of the pause menu Escape goes
    // back, and a key being bound shows what cancels and clears it.
    const bool modern = Modern();
    if (modern && sPauseTabBar)
    {
        shown[0].mMoreGlyphs[0] = kNoGlyph;
        shown[0].mMoreGlyphs[1] = kNoGlyph;
    }
    for (s32 i = 0; i < count && modern && !sPauseTabsActive; i++)
    {
        if (!wcscmp(shown[i].mLabel, L"TABS") || !wcscmp(shown[i].mLabel, L"RESUME"))
        {
            shown[i].mLabel = L"BACK";
        }
    }
    // reG2-3D: a bound line of the second key or pad column names what clears it (DrawHints does in the old layout)
    if (!touch && sCapturing < 0 && !sPauseTabBar && sPage == kKeyBindingsPage && count < GTA2_COUNTOF_S(shown))
    {
        Item pageItems[kMaxItems];
        const s32 pageCount = Items(sPage, pageItems);
        const s32 pageSelected = sSelected[sPage];
        if (!(modern && sSideFocus) && pageSelected >= 0 && pageSelected < pageCount && Clears(pageItems[pageSelected]))
        {
            shown[count++] = Hint{{pad ? PortPrompts::kPadWest : PortPrompts::kKeyDelete, kNoGlyph}, pad ? L"X" : L"DEL", L"CLEAR"};
        }
    }
    if (modern && sCapturing >= 0)
    {
        const bool padColumn = sColumn == kPadColumn;
        shown[0] = Hint{{pad ? (padColumn ? PortPrompts::kPadBack : PortPrompts::kPadEast) : PortPrompts::kKeyEscape, kNoGlyph},
                        pad && padColumn ? L"BACK" : L"ESC", L"CANCEL"};
        count = 1;
        if (sColumn != kKeyColumn)
        {
            shown[1] = Hint{{PortPrompts::kKeyDelete, kNoGlyph}, L"DEL", L"CLEAR"};
            count = 2;
        }
    }
    if (slotDelete && count < GTA2_COUNTOF_S(shown))
    {
        shown[count++] = pad ? slotPad : slotKeyboard;
    }

    // reG2-3D (docs-3d/UPSTREAM-3D.md): the footer's help is small and runs horizontally in the bottom strip under the
    // tab grid — one row when the hints fit, wrapping upwards for longer sets or translations. The key pictures, the
    // text and the gaps are scaled by kHintScale; positions are in the hint's own units (canvas / kHintScale), as
    // sScale carries the shrink on the screen, with the right edge at x 630 and the bottom line at y 452, below the
    // raised tabs (row 2 ends at y 436).
    const f32 kHintScale = modern ? 0.66f : 0.55f;
    const f32 oldScale = sScale;
    const f32 oldLeft = sLeft;
    const f32 oldTop = sTop;
    sScale = scale * kHintScale;
    sLeft = left;
    sTop = top;
    sGlyphGrowth = modern ? 1.3f : 1.0f;
    const f32 gap = 24;
    const f32 lineStep = 17;
    // reG2-3D (turn 1011): MENU STYLE NEW's footer ends on the shell's content edge
    const f32 right = (modern ? PortMenuShell::Right() : 630.0f) / kHintScale;
    const f32 leftLimit = 10 / kHintScale;
    const f32 bottomY = (modern ? PortMenuShell::kFooterTextY - 5.0f : 452.0f) / kHintScale;
    f32 widths[8];
    for (s32 i = 0; i < count; i++)
    {
        widths[i] = HintAt(shown[i], 0, 0, false);
    }
    s32 rowStart[8];
    s32 rowEnd[8];
    s32 rows = 0;
    for (s32 i = 0; i < count;)
    {
        f32 rowWidth = 0;
        s32 end = i;
        while (end < count)
        {
            const f32 next = rowWidth + (end > i ? gap : 0) + widths[end];
            if (end > i && next > right - leftLimit)
            {
                break;
            }
            rowWidth = next;
            end++;
        }
        rowStart[rows] = i;
        rowEnd[rows] = end;
        rows++;
        i = end;
    }
    const f32 firstY = bottomY - (rows - 1) * lineStep;
    for (s32 r = 0; r < rows; r++)
    {
        f32 rowWidth = 0;
        for (s32 i = rowStart[r]; i < rowEnd[r]; i++)
        {
            rowWidth += widths[i] + (i > rowStart[r] ? gap : 0);
        }
        f32 x = right - rowWidth;
        const f32 y = firstY + r * lineStep;
        for (s32 i = rowStart[r]; i < rowEnd[r]; i++)
        {
            HintAt(shown[i], x, y, true);
            x += widths[i] + gap;
        }
    }
    sGlyphGrowth = 1.0f;
    sScale = oldScale;
    sLeft = oldLeft;
    sTop = oldTop;
}

void DrawChoiceHints()
{
    using PortPrompts::kNoGlyph;
    sScale = 1;
    sLeft = 0;
    sTop = 0;
    const bool pad = PadMode();
    const bool touch = TouchHints();
    const Hint kHints[] = {
        {{touch ? kNoGlyph : (pad ? PortPrompts::kPadSouth : PortPrompts::kKeyEnter), kNoGlyph}, touch ? L"OK" : L"ENTER", L"SELECT"},
        {{touch ? kNoGlyph : (pad ? PortPrompts::kPadEast : PortPrompts::kKeyEscape), kNoGlyph}, touch ? L"BACK" : L"ESC",
         touch ? L"" : L"BACK"}};
    DrawHintRow(kHints, 2, kHintsY);
}

f32 DrawHintGlyph(PortPrompts::Glyph glyph, f32 x, f32 y)
{
    sScale = 1;
    sLeft = 0;
    sTop = 0;
    return GlyphAt(glyph, x, y, true, false, kListGlyphHeight) + 6;
}
} // namespace PortMenu
