// The settings menu, the same in the frontend (options_menu.cpp) and in game (pause_menu.cpp): its
// pages, navigation, settings, key and pad bindings, and its drawing with the frontend's fonts.
#pragma once

#include "prompts.hpp"
#include "saves.hpp"
#include "types.hpp"

struct Frontend; // reG2-3D (turn 1012): the main menu's pages (FrontPage, below)

namespace PortMenu
{
enum Input
{
    kUp,
    kDown,
    kLeft,
    kRight,
    kSelect,
    kCancel,
    // reG2-3D: the Delete key or the pad's X on a save or the SAVE GAME row asks to delete it. Upstream's PR 183 calls
    // the same input kClear: on a binding it takes the selected line's second key or pad input off.
    kDelete,
};

// What an input did, numbered as the frontend's sounds up to kWentBack.
enum Result
{
    kNothing,
    kMovedUp,
    kMovedDown,
    kLowered,
    kRaised,
    kEntered,
    kWentBack,
    kClosed, // Back on the main page, BACK there, or RESUME
    kQuitGame,
    kLoadSave,
    kRetryCheckpoint,
    kSaveAndQuitGame,
    kPreviousStation,
    kNextStation,
    kReadyChosen,
    kVotedYes,
    kVotedNo,
    kPhotoMode, // reG2-3D (turn 1190): PHOTO MODE
    kToHeadset, // reG2-3D (turn 1165): the button back to the headset's own page (vr_menu.hpp)
};

// reG2-3D (docs-3d/UPSTREAM-3D.md): expose the full-screen pause-tab state to the pause renderer.
enum PauseTab
{
    kBriefTab,
    kMapTab,
    kStatsTab,
    kOptionsTab,
    kGameTab,
    kNumPauseTabs,
};

// reG2-3D (turn 1011): MENU STYLE is NEW: the pages are drawn in the shared shell (menu_shell.hpp, menu_modern.inl),
// which the callers frame (PortMenuShell::SetFrame) and put the backdrop under.
bool ModernStyle();
// The shell's header with the page's title, the pause menu's tab row and the footer's hints, for the page the pause
// menu draws itself (the MAP). Needs the frontend's style.
void DrawModernChrome(f32 scale, f32 left, f32 top);
// The pause menu's tab before (-1) or after (1) the shown one.
Result StepPauseTab(s32 step);

bool PauseTabsActive();
// reG2-3D (docs-3d/UPSTREAM-3D.md): the pause tab bar has the input: the arrows pick a tab and Enter opens its page;
// otherwise the page itself (its items, or the map's controls) does.
bool PauseTabBar();
// The focused page is a tab's direct content (map, statistics, brief): it has no item rows of its own.
bool PauseTabContent();
void SelectPauseTab(PauseTab tab);

// The gamepad gave the last input.
bool PadMode();
// What is printed on the key at that DIK code's position in the keyboard's layout (Q, E and M as on a US keyboard where
// it is unknown): the keys that work by position are labelled with it.
wchar_t KeyCap(s32 dik);

// On the main page; in game it starts with RESUME and ends with QUIT GAME.
void Open();
// After Open in game: RETRY above RESUME, or RESTART while the job or frenzy runs, with the job's title and giver,
// the checkpoint's money and file time, selected or not.
void OfferRetry(PortSaves::Checkpoint kind, s32 money, long long time, const PortSaves::JobName& job, bool selected, bool restart);
// After Open in game: STATISTICS under RESUME, a page with that many rows of the original's pause screen.
void OfferStatistics(s32 rows);
// On that page: true, with the layout's top of its first row and the distance between rows.
bool OnStatistics(f32* pTop, f32* pStep);
// After Open in game: MAP above STATISTICS, the whole city (minimap.hpp), which the pause menu draws and moves.
void OfferMap();
bool OnMap();
// The menu's first page, CLASSIC's list.
bool OnRoot();
// After Open in game and OfferMap: straight to the MAP (its key, M).
void ShowMap();
// Turn 1214: LOAD GAME's page under the GAME tab; the tab itself with nothing saved.
void ShowLoad();
// A text in the pages' font (small: the frontend's smaller one), translated from its English, its top left at a screen
// position, at that scale; its width on the screen. Needs the frontend's style.
// reG2-3D (docs-3d/UPSTREAM-3D.md): selected pause tabs use the normal menu's selected-text colour.
f32 ScreenText(const wchar_t* pEnglish, f32 x, f32 y, f32 scale, bool small, bool draw = true, bool selected = false);
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the same for a text already in the player's language (the GAMEPAD
// LAYOUT page's labels assembled from two translated names).
f32 ScreenRawText(const wchar_t* pText, f32 x, f32 y, f32 scale, bool small, bool draw = true);
// reG2-3D (turn 742): the pause pages' title bar's text: the frontend's title font (palette 5) at a screen position.
void DrawPageTitle(const wchar_t* pText, f32 x, f32 y, f32 scale);
// After Open in game: MISSION TRANSCRIPT under STATISTICS, a page with briefs of that height (0: NO MESSAGES YET).
void OfferTranscript(f32 height);
// On that page: true; either way the layout's top of the briefs and the height they may take.
bool OnTranscript(f32* pTop, f32* pRoom);
// After Open in game, again as the station changes: RADIO under RESUME with that station's name, left and right (or the
// line's arrows) giving kPreviousStation and kNextStation, Enter kNextStation; no line if NULL.
void OfferRadio(const wchar_t* pStation);
// reG2-3D (turn 1190): the PHOTO MODE line (photo_mode.hpp)
void OfferPhoto(bool offered);
// A key (DIK code) in game: 1 if NEXT STATION's, 0 if PREVIOUS STATION's, else -1.
s32 StationKey(s32 dik);
// After Open in a network game, again as they change: no GAME page, PLAYERS, READY (1) or NOT READY (2) giving
// kReadyChosen (0: no line), the open vote's title with VOTE YES and NO (NULL: none), LEAVE GAME with a question giving
// kQuitGame, and the settings a network game turns off greyed.
void OfferNetwork(s32 ready, const wchar_t* pVote);
// On PLAYERS: a page with nothing of its own but BACK, which the netcode's scoreboard covers.
bool OnPlayers();
// On LEAVE GAME's question.
bool OnLeaveQuestion();
// The menu is gone: the settings changed in it are saved now rather than at each change.
void Close();

// reG2-3D: the frontend's LOAD GAME page: the saves under a tab per city (unreached cities dim unless saved), on the
// newest save. Left and right change the city; Back closes it; a save chosen gives kLoadSave. DELETE SAVE, or Delete
// on a save (also on the pause menu's SAVE GAME row), asks to delete it and the page lists the saves again.
void OpenSaves(const PortSaves::Entry* pEntries, s32 count, const bool* pCities);
// After Open in game, with AUTOSAVE: QUIT GAME offers SAVE AND QUIT (kSaveAndQuitGame), greyed with that reason (English)
// if not NULL, QUIT and CANCEL.
void OfferQuitChoices(const wchar_t* pBlocked);
// After Open in game: LOAD GAME under STATISTICS if there is a save, a question then that page; Back goes back.
void OfferSaves(const PortSaves::Entry* pEntries, s32 count, const bool* pCities);
bool OnSaves();
const PortSaves::Entry& SelectedSave();

Result HandleInput(Input input);

// While waiting for a key or pad input to bind: every frame, as no input goes to HandleInput.
bool IsCapturing();
Result UpdateCapture();

// The mouse's moves, clicks and wheel since the last call, with the layout placed as Draw places it.
// Needs the frontend's style.
Result HandleMouse(f32 scale, f32 left, f32 top);
// reG2-3D (docs-3d/UPSTREAM-3D.md): a click at a screen point on the pause tab bar, for the pages that take the mouse
// themselves (the MAP): the tab under it opens with the input in it, kNothing where no tab is.
// reG2-3D (turn 1165): a finger on the page of MENU STYLE NEW: it lands (false if there is no page to drag), moves it by
// its travel in canvas units, down positive, and lets it go, to run on.
bool HoldPage();
void DragPage(f32 travel);
void DropPage();
Result ClickPauseTab(f32 scale, f32 left, f32 top, f32 x, f32 y);
// reG2-3D (turn 1127): the tab the pointer is over is lit, for the page that takes the mouse itself (the MAP). Only a
// click opens a tab.
void HoverPauseTab(f32 scale, f32 left, f32 top);

const wchar_t* Title();

// reG2-3D: the page covers the frontend's logo pad (the pages that have no room for the logo).
bool LogoHidden();

// The 640x480 layout at that scale and screen position, on a black panel sized to the page if asked.
// Needs the frontend's style.
void Draw(f32 scale, f32 left, f32 top, bool panel);

// reG2-3D (turn 1012): MENU STYLE NEW's main menu (menu_front.inl): the frontend's start page, PLAY and the high
// scores are drawn in the shell. FrontPage: the frontend is on one of them. DrawFrontPage draws it in the frontend's
// own 640x480 page (false: not such a page, the original draws). FrontPageMouse gives the pointer (the page's
// coordinates, whether it moved, the left button, the wheel) to the rows drawn last; false as DrawFrontPage.
bool FrontPage(const Frontend* pFrontend);
bool DrawFrontPage(Frontend* pFrontend);
// reG2-3D (turn 1014): the page is GAME COMPLETE or NICE TRY (drawn by DrawFrontPage; its art is a band of photos).
bool FrontEndPage(const Frontend* pFrontend);
// reG2-3D (turn 1014): a question with two answers over a main menu page, in the shell (false: not such a page, the
// caller draws it the classic way), and the answer (0 or 1) drawn last under a point of the page, -1 for none.
bool DrawFrontDialog(const Frontend* pFrontend, const wchar_t* pTitle, const wchar_t* pQuestion, const wchar_t* pFirst,
                     const wchar_t* pSecond, s32 selected);
s32 FrontDialogRowAt(f32 x, f32 y);
// The frontend is on a page of results (dead, quit, area complete, bonus stage): where the art's badge goes on it
// (left, top, right, bottom of the page's coordinates, once PortMenuShell::SetFrame has the frame).
bool FrontResultsBadge(const Frontend* pFrontend, f32* pRect);
bool FrontPageMouse(Frontend* pFrontend, f32 x, f32 y, bool moved, bool left, s32 wheel);

// reG2-3D: Draw device-aware controls in the full-screen pause footer.
void DrawPauseHints(f32 scale, f32 left, f32 top);
// The frontend's hints for a question's choices, SELECT and BACK, where its pages have theirs.
void DrawChoiceHints();
// A key's or button's picture in the frontend at a list's size, for the original pages' smaller hints, at x with its
// middle on a line of text at y; the width it takes with the space before a label.
f32 DrawHintGlyph(PortPrompts::Glyph glyph, f32 x, f32 y);
} // namespace PortMenu
