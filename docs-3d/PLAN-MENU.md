# Plan: MENU STYLE NEW (the menus' new layout)

State after turn 1020 and what is left. The code: `port/src/menu_shell.cpp` / `menu_shell.hpp` (the shell),
`port/src/menu_modern.inl` (the options and pause pages), `port/src/menu_front.inl` (the main menu's pages and the
results), the branches in `menu.cpp`, `pause_menu.cpp`, `frontend_page.cpp`, `options_menu.cpp`, and one hook in
`Source/Frontend.cpp` (`Frontend::DrawMenu`). CLASSIC (OPTIONS > DISPLAY > MENU STYLE) is the menus of before turn
1011 and must stay as it is.

## Done

- **Turn 1011:** the pause menu (one row of tabs, the map under it, lists and questions in a centred panel); the
  options in the pause menu and the main menu (the categories' column beside the category's settings); the saves page,
  the footer's hints, mouse and pad on those pages.
- **Turn 1012** (the user's review of turn 1011 answered):
  - The main menu's pages are drawn by the port in the shell: the start page, PLAY (with name entry) and VIEW HIGH
    SCORES. The screen's photo stands in its own pixels at the frame's left edge (the DMA logo is part of it), the
    art's GTA2 logo where the art has it, the options in a column right of the photo, the art's Rockstar logo small in
    the upper right corner. The pause menu's backdrop is gone from the frontend.
  - Widescreen: the page is the whole frame — no black bars beside it — at 4:3, 16:9 and 21:9; the options pages use
    the width too (up to 880 units).
  - One rule for the selection bar: its height is the row's, the text is centred in it by the font's line, its ends
    are the same on every row of a list. The value arrows are drawn triangles (the sprites had a black box).
  - PLAY keeps VIEW HIGH SCORES as a row only; the room under the rows is free on purpose (see below).
  - The results of a game that ended (player dead, player quit, area complete, bonus stage) are a page of the same
    style: the art's badge (GTA2 or R.I.P.) and the options on the left, the statistics (LAST / BEST) and the area's
    score table on the right.

- **Turn 1014** (the user: every screen, and GET READY shows on Android in place of the loading screen): the loading
  page (no longer needs `Load0x.tga`: without them the photo of the area being loaded), the credits, GAME COMPLETE /
  NICE TRY and the autosave question are in the shell's style. `REG2_3D_MENUPAGE=<n>` opens a page for a look.
- **Turn 1020:** the first start's CHOOSE YOUR STYLE page is off (the user's wish; `GTA2_WELCOME=1` still shows it);
  the pause menu's lists (GAME, the quit question) have a 22 unit row step; the new pages looked at in 4:3 and 21:9,
  the autosave question with the mouse.

## To do

- **Custom levels:** a row on PLAY, in the room kept free under the rows (the user's wish, 2026-12-28; not started,
  not designed).
- Still the original's: the multiplayer results, the network lobby, the parental-control password page (none is
  reachable from the start page).
- The loading page has no text (the level boots between the frontend's fonts and the game's); look at it on the phone.
- Not checked yet: touch; the network game's pages; key capture on KEYBINDINGS; long save lists; texts of other
  languages on the new pages; Vulkan; Windows and Android.
