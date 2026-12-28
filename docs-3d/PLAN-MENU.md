# Plan: MENU STYLE NEW (the menus' new layout)

State after turn 1011 and what is left. The code: `port/src/menu_shell.cpp/.hpp` (the shell), `port/src/menu_modern.inl`
(the pages), the branches in `menu.cpp`, `pause_menu.cpp`, `frontend_page.cpp`, `options_menu.cpp`, `Source/Frontend.cpp`.
CLASSIC (OPTIONS > DISPLAY > MENU STYLE) is the menus of before turn 1011 and must stay as it is.

## Done in turn 1011

- The pause menu: one row of tabs, the map under it, lists and questions in a centred panel.
- The options (pause menu and main menu): the categories' column beside the category's settings.
- The saves page, the footer's hints, mouse and pad on the new pages.

## The user's review of turn 1011 (2026-12-28): the main menu is wrong

1. **The main menu was not redesigned.** The start page, PLAY and the score tables are still the original pages: the
   original art in the middle, the original text at the original places and size, the old red title bar. Turn 1011
   only stopped stretching the art and put a bar behind the selected option. The task was a new design, as the pause
   menu got.
2. **The pause menu's backdrop must not be in the main menu.** `PortFrontend::BeforeBackground` draws
   `PortMenuShell::Backdrop()` (the pause module's backdrop picture) beside the art and behind the settings page in
   the frontend. Take it out of the frontend: the main menu needs a background of its own, in the main menu's style
   (its photo art, black), not the in-game pause picture.
3. **The selection bars do not fit the text.** `PortFrontend::Highlight` (called from `Frontend::DrawMenu`) guesses
   the bar from the option's x, y and its width in the selected font plus fixed margins (-12, -2, +12, +14): it sits
   off the text's line and its length differs from row to row. The same has to be checked on the new pages
   (`PortMenuShell::SelectedRow` against the rows' text in `ModernDraw`: the text's vertical place in the bar, the
   bar's ends against the value arrows and sliders).

## To do next (not started)

- Design the main menu's pages from scratch in the new style, keeping the GTA2 look: start (PLAY / OPTIONS / QUIT),
  PLAY (player, load, high scores, area, bonus stage), the score tables, name entry. Decide with the user first: where
  the photo goes, the logo's size and place, the size of the options' text, what replaces the red title bar.
- A background for the frontend that is not the pause menu's backdrop (point 2), also behind the frontend's options.
- Selection: one rule for every menu — the bar's height from the font's line, the text centred in it, the same
  left and right ends on all rows of a list (point 3).
- Then look again at everything listed as not checked in `STATUS-3D.md`, turn 1011 (touch, the network game's pages,
  4:3 and ultrawide, key capture, long save lists, Polish texts).
