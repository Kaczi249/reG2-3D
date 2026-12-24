# Plan naprawczy — issues i pull requesty z GitHuba (turn 651, 2026-12-23)

Zebrane z `gh` (rozwiązuje repozytorium rodzicielskie, `reG2-project/reG2`; nasz fork nie ma własnych issues).
Stan na 2026-12-23: `upstream/main` = `486d1a4e8` ("Release 0.10.1"), nasz `main` = `f0f38b0af`; fork jest **0
commitów za** `upstream/main` (całe 0.10.1 jest w drzewie). **88 issues** (36 otwartych), **173 PR** (55 otwartych:
31 w serii napraw jochenparm #232–#262, 24 pozostałe).

## Stan realizacji

**Turn 652 — Faza A, czysta część serii: scalone 26 PR-ów** (`#232`–`#241`, `#243`–`#250`, `#252`–`#254`,
`#257`–`#260`, `#262`) w kolejności numerów, każdy osobnym merge commitem `t652: merge upstream #N — <tytuł>`.
Weryfikacja: pełny build w osobnym worktree (`tools/build3d.sh`, 278 celów), `ctest` 8/8 (`test_core`,
`test_encoder`, `test_transport`, `test_bot`, `test_rounds`, `test_link_warning`, `test_pacing`, `test_mis2scr`),
ukryty start (`/tmp/rel-t652/reG23D`, API 4601: `frame=2086 view=tpp renderer=opengl fps=143`, 0 błędów w logu),
`python3 tools/repo/upstream_report.py --check` zielony.

- **Księga (`tools/repo/upstream_report.py`)**: scalone w nasze `main` gałęzie PR-ów upstreamu
  (`refs/remotes/upstream/pr/N`) są kodem upstreamu, nie naszym — `merged_pr_heads()` dokłada je do syntetycznej
  bazy (`merge-tree` + `commit-tree` w kolejności merge'y z pierwszego rodzica), więc ich hunki nie są zgłaszane
  jako niemarkowane zmiany `reG2-3D`. Po tym, jak upstream sam zmerguje te PR-y, baza przechodzi na `upstream/main`
  i zwijanie jest puste. Sprawa opisana w `UPSTREAM-DIFF.md`.
- **Dodatkowo scalone w tym samym turnie (konflikty rozwiązane)**: `#261` (`menu.cpp` deklaracje nasze + `bool
  port_DeferRegistrySaves`; `saves.cpp` `Commit`: nasz slot ręczny + `IsValid`), `#242` (`city_map.cpp`
  `HandleInput`: nasze `OnCityPanel`/`sCityOutsideClick` + kółko z PR, waypoint tylko z `leftClicks`), `#255` i
  `#256` (po #234 `Source/PedGroup.cpp` zmergował się sam). Razem **30 PR-ów serii**.
- **Otwarty konflikt**: `#251` (5 plików cząsteczek) — pliki prac innej sesji (item 38), zostaje otwarty do
  zamknięcia punktu 38.
- **Turn 655 — Faza B, pierwsze dwa w naszym kodzie**: **#214** (klawisze `+`/`-` w grze: `PortFrameLoop::ZoomKeys`
  w `port/src/frame_loop.cpp` — `kZoom` ±1 w top-down, `kCamDistance` ±10 % w widoku 3D, powtarzanie co 0,3 s) i
  **#172** (`port/net/menu.cpp`: pusty adres = domyślny serwer `37.120.165.27`, Enter na pustym polu i Join go
  przywracają, podpowiedź w statusie). Zweryfikowane ukrytym biegiem: `camera_zoom` 0 → 2, `port_cam_distance`
  100 → 120.
- **Następne kroki**: reszta Fazy B (#200, #178, #171, #140, #168, #228) i małe czyste PR-y (#188, #180, #181,
  #183, #179, #167, #147, #196, #195, #124) — żaden nie leży w plikach trzymanych przez inne sesje.

## Metoda (bez zmian w kodzie)

- `gh issue list --state all` / `gh pr list --state all` z treściami i komentarzami (JSON w folderze sesji).
- Wszystkie 55 otwartych PR pobrane jako `refs/remotes/upstream/pr/<N>` (tylko lokalne refy, żadnego brancha ani
  worktree nie ruszono).
- Każdy PR przetestowany 3-way: `git merge-tree --write-tree --name-only HEAD refs/remotes/upstream/pr/<N>`
  (nic nie scalamy, nie ruszamy indeksu ani drzewa roboczego).
- Seria 232–262 przeszła dodatkowo test **narastający** (tymczasowe obiekty `git commit-tree`): wynik dla każdego
  numeru to stan po wcześniejszych PR-ach z serii, nie tylko wobec samego `HEAD`.

## 1. Wnioski z danych

- Regresje zgłoszone po 0.10.1 naprawiają wyłącznie PR-y jochenparm: **#241** (#221 fonty, #231 menu po wczytaniu,
  #219 znaki), **#243** (#219 telefon 3 s), **#242** (#162, #226 mapa), **#244** (#134 HUD), **#255/#236** (#170
  dźwig). Prawie nie dotykają plików, które nasz fork zmienił.
- **26 z 31** PR-ów serii scala się teraz czysto (test narastający w kolejności rosnącej).
- Konflikty w serii: **#242** (`port/src/city_map.cpp` — nasze zakładki mapy w pauzie), **#251** (5 plików
  cząsteczek — nasz `PortParticles`), **#261** (`menu.cpp`, `saves.cpp` — SAVE ANYWHERE) — konflikt z forkiem;
  **#255/#256** (`Source/PedGroup.cpp` vs **#234**) — konflikt wewnątrz upstreamu (#256 dodatkowo wymaga #255).
- Z 24 pozostałych PR-ów 10 scala się czysto i są małe (`#188, #180, #181, #183, #179, #167, #147, #196, #195,
  #124`); 14 sięga w pliki przerobione przez nasze 3D (najgorzej `#185–#191`, `#123`, `#208`, `#197`).
- **17 otwartych issues nie ma żadnego PR**; trzy to konkretne błędy do naprawy w forku (`#200`, `#178`,
  `#171`/`#172`), a `#228` to jedyne issues, które trafia bezpośrednio w warstwę 3D.

## 2. Faza A — regresje, które użytkownicy mają dziś (scalanie czystych PR-ów)

Kolejność (numer rosnący, bo PR-y budują się na sobie):

1. **#232 → #241** (czysto kumulatywnie): #232 samochody, #233 kierowcy, #234 ekipy policji/ambulansu, #235
   pauza/mapa przed pierwszym obrazem, #236 pociąg/Elvis (#170), #237 garaże, #238 grupy pedów, #239 net, #240
   pociągi w sieci, **#241 fonty (#221, #231, #219)**.
2. **#243 → #250** (czysto): #243 telefon Downtown (#219), #244 HUD (#134), #245 okno/wskaźnik, #246 dźwięk,
   #247 menu, #248 cykl dnia, #249 net, #250 serwer.
3. **#242** — po rozwiązaniu `city_map.cpp` (§3).
4. **#252, #253, #254** (czysto).
5. **#255 + #256** — po rozwiązaniu `PedGroup.cpp` (§3) albo po tym, jak upstream zrebase'uje #255 na #234.
6. **#257, #258, #259, #260** (czysto), **#261** — po rozwiązaniu `menu.cpp`/`saves.cpp` (§3), **#262** (czysto).
7. Potem małe czyste PR-y poza serią: **#188, #180, #181, #183, #179, #167, #147, #196, #195, #124** (§5).

Każdy krok: `sh tools/build3d.sh`, ukryty start gry (`REG2_3D_HIDDEN=1`, `gameapi.py`), logika/UI na `bil`/`ste`,
a po commicie `python3 tools/repo/upstream_report.py --check` (hunki `reG2-3D` w plikach wspólnych muszą zostać
oznaczone).

## 3. Konflikty — receptury scalenia

### #242 — `port/src/city_map.cpp` (nasze zakładki mapy w pauzie)
Nasz diff w tym pliku (101+/12−): `sCityOutsideClick`, `sCityClickX/Y`, `sCityPanel`/`OnCityPanel` (panel legendy
nad mapą), `sCityKeys` (przytrzymane klawisze przesuwają mapę, gdy stronа mapy w pauzie ma wejście) i przerobione
`HandleInput`. PR #242: brak waypointa przy kliknięciu MAP, równe zoomowanie kółkiem, więcej nazw dzielnic.
**Rozwiązanie:** wziąć zmiany PR w `HandleInput` (klik = waypoint dopiero po otwarciu, kółko), zachować nasze
`sCityPanel`/`sCityKeys`/`sCityOutsideClick`; `mouse.cpp` i `minimap_data.*` scalają się same (lista dzielnic w
`minimap_data.cpp`).

### #251 — `port/src/blood_effects.cpp`, `fire_smoke.cpp`, `gun_fx.cpp`, `shot_flash.cpp`, `view.cpp` (nasz `PortParticles`)
Fork przepisał te pliki na wspólną warstwę cząsteczek (punkt 38 otwartych zadań: `blood_effects` 126+, `fire_smoke`
127+/286−, `gun_fx` 107+/172−). PR #251 sprawia, że łuski, ślady, krew i dym są widoczne na rampach.
**Rozwiązanie:** zostawić emitery→`PortParticles`, przenieść z PR widoczność na rampach (płaszczyzna/klip z `z`) do
wspólnej ścieżki quada; `Source/char.cpp` scala się sam. Jeśli to za drobne teraz — **odłożyć #251 do zamknięcia
punktu 38**; to jedyny PR serii, który wchodzi w nasz własny otwarty punkt.

### #261 — `port/src/menu.cpp`, `port/src/saves.cpp`
Fork: `menu.cpp` +1308/−127 (frontend/opcje), `saves.cpp` +38/−1 (SAVE ANYWHERE: `kWritingManual`,
`ManualSlotName`, `SaveManual`, `pEntry->mManualSlot`). PR #261 dotyka tych samych funkcji w `saves.cpp` (zapis
atomowy/odporność po awarii) i `menu.cpp`. **Rozwiązanie:** zachować kod slotów ręcznych, nałożyć atomowy zapis z
`Commit`; sprawdzić `SaveManual`/`BackupName`.

### #255 / #256 — `Source/PedGroup.cpp` vs #234
Konflikt wewnątrz upstreamu (#234 i #255 przepisują ten sam plik z tej samej bazy; #256 stoi na #255).
Spróbować rozwiązać ręcznie (zachować obie poprawki: zmiany #234 i #255) albo poczekać na rebase u autora; stan
zmierzyć ponownym testem narastającym `232..262`.

## 4. Faza B — błędy bez PR (naprawa w forku)

| Priorytet | Issues | Co zrobić |
|---|---|---|
| P1 | #200 | RETRY z pauzy (Kill Frenzy) nie czyści wanted level, zdrowia i pancerza — `PortRetry` resetuje scenariusz, ale nie stan pościgu. |
| P1 | #178 | Karabiny samochodu nie strzelają z pada (mysz działa) — sprawdzić mapowanie akcji broni pojazdu w `pad.cpp`. |
| P1 | #171 | Serwer nie ładuje skryptów mapy własnej (boty zamiast wyrzutni/czołgu) — `port/net`, `mis2scr.py`. |
| P2 | #172 | Brak powrotu do domyślnego IP serwera po wpisaniu własnego (UI adresu). |
| P2 | #140 | Opcje w grze otwierają się w mniejszym oknie — pełny ekran w naszej pauzie. |
| P2 | #168 | Po #192 (merge) nadal ~10 FPS na Android TV w Enhanced — profilować. |
| **3D** | #228 | Błędy „warstw”/wysokości (wideo na Proton Drive, macOS i Android; w oryginale rzadsze). Najpierw repro na naszej buildzie: kolejność poziomów kafli/sprite'ów w silniku, sortowanie wysokości w siatce 3D i karty w top-down. |
| Odpowiedzieć/zamknąć | #176, #166, #223, #170, #198, #160 | #176 = false positive antywirusa (VirusTotal czysty) → zamknąć; #166 = PR #169 już zmergowany; #223 → zostawić do #208; #170 → zasięg dźwigu ~4 bloki jest z założenia; #160 → mamy SAVE ANYWHERE (`anyslotN`); #198 → POC użytkownika. |

## 5. Faza C — pozostałe PR-y (24): bierz / odłóż / odrzuć

- **Wziąć (czyste, małe):** #188 (explozje a Kill Frenzy), #180 (kościoły), #181 (telefon tutoriala), #183
  (czyszczenie bindu), #179 (skrypty: brakujący char/car, dźwig), #167 (docs opcji), #147 (macOS Retina), #196
  (czytnik InstallShield), #195 (kolory w sieci), #124 (BSD).
- **Wziąć po rozwiązaniu konfliktu:** #182 (`pad.cpp` — drążek vs d-pad), #189 (`video_port.cpp` — wątek intra).
- **Odłożyć:** #123 (host/serwer, #85; 6 konfliktów), #208 (pobieranie map, #223; 9 konfliktów), #197 (reg2net;
  3 konflikty), #144 (taunt reactions; 6), #185/#186/#187/#191 (duże funkcje SlowpokeVG; 10–12 konfliktów z
  naszym menu/mapą/HUD-em; #185 koliduje z naszą własną pauzą), #210 (neon w LIGHT EFFECTS — **kandydat do
  portu** dla oświetlenia 3D, konflikt w `gbh_api.cpp`/`gl_renderer.cpp`).
- **Odrzucić:** #90 (STEREO — zastąpione widokiem 3D), #5 (deszcz POC — mamy własną pogodę), #4 (laserowy
  karabin — draft).

## 6. Podział 36 otwartych issues

- **Naprawione otwartym PR-em:** #221, #231, #219, #162, #226, #170, #134 (część), #85 (przez #123), #223 (przez #208).
- **Już odpowiedziane / naprawione:** #166, #176, #160.
- **Bez PR (robota w forku):** #228 (3D), #200, #178, #171, #172, #140, #168, #198, #114.
- **Funkcje / poza zakresem:** #230, #229, #227, #225, #222, #220, #218, #214, #212, #204, #199, #175, #161, #145,
  #87.

## 7. Weryfikacja i zasady

- Po każdym scaleniu: `sh tools/build3d.sh`, ukryty start (`REG2_3D_HIDDEN=1`, `tools/audit/gameapi.py`), zrzut i
  log; UI/fonty sprawdzić z językiem rosyjskim i polskim (#241).
- Po commicie: `python3 tools/repo/upstream_report.py --check`; konflikt nie jest rozwiązany, dopóki w plikach
  wspólnych nie zostaną znaczniki `reG2-3D` w naszych hunkach i test narastający nie przejdzie ponownie.
- Push po każdym commicie (hook `post-commit`).
- **Nie** scalać hurtem #185–#191 ani #123/#208 na gałąź 3D: 10–12 konfliktów w `Source/Hud.cpp`,
  `port/src/menu.cpp`, `port/src/city_map.cpp` — najpierw niech wejdą do upstreamu, potem zwykły sync.

## Załącznik A — otwarte issues (36)

| # | Tytuł | Autor | Stan / plan |
|---|---|---|---|
| #231 | New menu bug | nightlights41 | P0 — Pause menu broken after a load (0.10.1 glyph regression). Fixed by PR #241 (clean). |
| #230 | online team capture the flag map / multiplayer game | schaboomafoo | Defer — new game mode, not a repair. |
| #229 | Menu suggestions | levengi0 | Defer — menu cosmetics (upstream UI); pass to upstream. |
| #228 | Layering/height problems | levengi0 | **Fork (3D layer), P1** — layering/height glitches (links are Proton Drive videos; both macOS and Android). Expected in the original, more frequent in reG2. Needs repro on our build before a fix: check the engine's tile/sprite level order and the 3D world mesh (levels, height sorting) and the 2D card layering in top-down. |
| #227 | Feature Request : Car Names | CteXIII | Defer — feature (vehicle name in the HUD, Z key). |
| #226 | Map issues | CteXIII | P0/P1 — PR #242 (conflict only in `port/src/city_map.cpp`: our pause-map tabs). Covers the stray waypoint, wheel zoom and more district names; the district-name list is `minimap_data.cpp`. |
| #225 | Mod support | cartmancartman1234 | Defer — mod support request (see #196/#208 for related work). |
| #223 | Feature request : Map Downloading | akagemegane | Answered — PR #208 (open) implements map downloads; keep open until #208 merges. |
| #222 | Suggestion : Twin stick controls toggle in servers? | akagemegane | Defer — multiplayer protocol (server-side twin stick toggle). |
| #221 | Problem with displaying Russian fonts in the menu | Bakss333 | P0 — Cyrillic/accented letters in the pause menu (0.10.1). Fixed by PR #241 (clean). |
| #220 | Feature request: Console-esque menus | Patrxgt | Defer — console-style menus; the fork builds its own pause menu. |
| #219 | Regressions | MariuszDot | P0 — two 0.10.1 regressions: menu characters (PR #241, clean) and the 3 s phone delay after a retry (PR #243, clean). |
| #218 | Feature Request : Speedometer | CteXIII | Defer — feature (speedometer). |
| #214 | Controls: Zoom while ingame | user18081972 | P3 — feature: `+`/`-` zoom without the menu; the fork already has TPP camera distance (`REG2_3D_DIST*`) — check the keys and offer. |
| #212 | Suggestion: Walking and Gradual Movement Speed | cardassimarco1993-spec | Defer — feature (walk speed from stick tilt). |
| #204 | Feature Request: show more elements on the radar + rebindable hotkeys (map, last massage) | DonelBueno | Defer — feature (radar contents, rebindable MAP/message keys). |
| #200 | Wanted level stays when retrying a failed Kill Frenzy from the Pause Menu. | Elodain | **P1, no PR** — wanted level, health and armour stay when RETRY is picked from the pause menu (Kill Frenzy). `PortRetry` resets the level script but not the wanted state; fix in the fork. |
| #199 | Feature request: Romanian Localization | pigggyhy-droid | Defer — localization. |
| #198 | Sharing a Switch version of the project | Piznti | Not actionable upstream — user's Switch POC zip; the `ENHANCED graphics` crash is outside this tree. |
| #178 | Car machine guns not firing on gamepad | MisterStabs | **P1, no PR** — car machine guns do not fire on any gamepad button (mouse works; one report says the A button works on Android). Check the pad mapping for the car weapon action. |
| #176 | Trojan | arturbogdan | Close — antivirus false positive (Windows Defender; VirusTotal clean, upstream explained). |
| #175 | (Suggestion) Weather feature and PS1 Loading Screen along with other features from almost-drowned-rat's recomp | Robin613507 | Defer — weather / PS1 features (the fork already has weather and PS1 loading pictures, turn 443). |
| #172 | Cannot restore default IP | Kernel-3m | P2, no PR — no way back to the default server IP after entering a custom one (net/server address UI). |
| #171 | Custom map bugged | Kernel-3m | **P1, no PR** — custom map on the dedicated server does not load its scripts (bots instead of launchers/weapons). Check the net script loader (`port/net`, `mis2scr`). |
| #170 | "Sink or Swim" mission is still bugged | erry85 | P0/P1 — PR #255 (`PedGroup.cpp` conflicts with #234 — rebase or manual merge), PR #236 (clean); the crane sound loop and the dead-Elvis barks. The crane reach (about 4 blocks) is by design — answer in the issue. |
| #168 | FPS problem on my Android smartphone. | cardassimarco1993-spec | P2 — PR #192 (Android performance) already merged; still ~10 FPS on an Android TV box in Enhanced → needs profiling. |
| #166 | A Linux arm64 package? | nyg | Answered — the aarch64 package is PR #169 (merged); close. |
| #162 | Clicking on "Map" in the pause menu places down a waypoint when the map opens. | ZeptoBST | P0 — clicking MAP in the pause menu drops a waypoint. Fixed by PR #242 (city_map.cpp conflict). |
| #161 | Feature suggestion: Add damage feedback | irritablerodent | Defer — feature (damage feedback). |
| #160 | Quick Save & Load | rayman3003 | Answered — the fork's SAVE ANYWHERE (turn 422, `anyslotN`) covers the need; close or point at it. |
| #145 | Wish list | neon5916 | Defer — Android touch steering rebuild. |
| #140 | Full screen in game option menu | gerikko | P2 — in-game options open in a small window; widen to full screen in the fork's pause menu. |
| #134 | Feature request: Scale minimap independantly from rest of hud and add customizable minimap zoom | irritablerodent | PR #244 (clean) fixes the HUD drift; the separate minimap scale is still open. |
| #114 | Feature Request: Cheats | darethejackal | Fork — check what the pause menu's CHEATS already exposes (menu.cpp); otherwise defer. |
| #87 | Multiple feature requests/suggestions... | Kupororeal | Defer — the big feature wish list. |
| #85 | Is an option to host a multiplayer game in the main menu planned for a future release in a roadmap for reG2? | Gagert | PR #123 (open, 6 conflicts) — defer; multiplayer host/join UI. |

## Załącznik B — otwarte PR-y (55), test scalenia wobec `HEAD` `f0f38b0af`

Kolumna „Stan" to `git merge-tree --write-tree HEAD <ref>` wobec samego `HEAD` (czysty merge albo pliki z
konfliktem). **Test narastający serii 232–262** (PR-y scalane po kolei): czysto 232–241, 243–250, 252–254, 257–260, 262 (26 z 31); konflikty
#242 (`city_map.cpp`), #251 (5 plików cząsteczek), #255 i #256 (`PedGroup.cpp` vs #234), #261 (`menu.cpp`,
`saves.cpp`).

| # | Tytuł | Autor | Stan | Plan |
|---|---|---|---|---|
| #232 | Cars: no crash when someone walks to, leaves or is pulled out of one that is gone | jochenparm | clean | P0 — Cars: no crash when someone walks to/leaves/is pulled out of a car that is gone |
| #233 | Drivers and group leaders: no crash once one is dead or out of his car | jochenparm | clean | P0 — Drivers and group leaders: no crash when dead or out of the car |
| #234 | Police and ambulance crews: no crash when members die, the partner takes over | jochenparm | clean | P0 — Police/ambulance crews: no crash when members die, partner takes over |
| #235 | Pause menu and map: no crash when opened before a level's first picture | jochenparm | clean | P0 — Pause menu and map: no crash when opened before a level's first picture |
| #236 | People: no crash when your train blows up, dead Elvises fall silent (#170) | jochenparm | clean | P0 — People: no crash when your train blows up; dead Elvises fall silent (#170) |
| #237 | Garages: no crash or lost controls when the car blows up on the way in | jochenparm | clean | P0 — Garages: no crash/lost controls when the car blows up on the way in |
| #238 | Police and gangs: no crash once all 20 ped groups are in use | jochenparm | clean | P0 — Police and gangs: no crash once all 20 ped groups are in use |
| #239 | Network game: no crash over people without a body or whose car is gone | jochenparm | clean | P0 — Network game: no crash over people without a body or whose car is gone |
| #240 | Network game: trains in the right place for late joiners, no crash off the rails | jochenparm | clean | P0 — Network game: trains in the right place for late joiners, no crash off the rails |
| #241 | Pause menu: accented and Cyrillic letters in the right colours (#219, #221, #231) | jochenparm | clean | P0 — Pause menu: accented and Cyrillic letters in the right colours (#221, #231, #219) |
| #242 | City map: no stray waypoint, steady wheel zoom, more district names (#162, #226) | jochenparm | CONFLICT: `port/src/city_map.cpp` | P1 — **CONFLICT `port/src/city_map.cpp`** — City map: no stray waypoint, steady wheel zoom, more district names (#162, #226) |
| #243 | Scripts: Downtown's phones answer right after a load (#219) | jochenparm | clean | P0 — Scripts: Downtown's phones answer right after a load (#219) |
| #244 | HUD: clock, ammo, timers and arrows keep their places at every HUD SCALE (#134) | jochenparm | clean | P1 — HUD: clock, ammo, timers and arrows keep their places at every HUD SCALE (#134) |
| #245 | Window: no black bars after a resize, the pointer stays inside while driving | jochenparm | clean | P0 — Window: no black bars after a resize, pointer stays inside while driving |
| #246 | Sound: no old engine loops or crackle after returning to the window | jochenparm | clean | P0 — Sound: no old engine loops or crackle after returning to the window |
| #247 | Menus: no demo while the mouse is in use, unattended runs open no browser | jochenparm | clean | P1 — Menus: no demo while the mouse is in use, unattended runs open no browser |
| #248 | Day-night cycle: changing CYCLE LENGTH keeps the time of day | jochenparm | clean | P1 — Day-night cycle: changing CYCLE LENGTH keeps the time of day |
| #249 | Network game: leaving cuts nobody off, and deaths show after a bonus stage too | jochenparm | clean | P0 — Network game: leaving cuts nobody off, deaths show after a bonus stage too |
| #250 | Server: bans end, long time limits show right, bots give up unreachable goals | jochenparm | clean | P0 — Server: bans end, long time limits show right, bots give up unreachable goals |
| #251 | Effects: casings, tracks, blood and smoke stay visible on ramps | jochenparm | CONFLICT: `port/src/blood_effects.cpp`, `port/src/fire_smoke.cpp`, `port/src/gun_fx.cpp`, `port/src/shot_flash.cpp`, `port/src/view.cpp` | P1 — **CONFLICT 5 particle files** — Effects: casings, tracks, blood and smoke stay visible on ramps |
| #252 | Map drawing: smoke glows by a fire at NOON, casings lie on the top level too | jochenparm | clean | P1 — Map drawing: smoke glows by a fire at NOON, casings lie on the top level too |
| #253 | Streets: muggers, car thieves, patrolmen and roadblock cars keep coming | jochenparm | clean | P1 — Streets: muggers, car thieves, patrolmen and roadblock cars keep coming |
| #254 | People: shots count for the one who fired, a scared driver really gets out | jochenparm | clean | P0 — People: shots count for the one who fired, a scared driver really gets out |
| #255 | Missions: nobody is taken for someone who is gone, crane sound plays once (#170) | jochenparm | clean | P0 — **CONFLICT `Source/PedGroup.cpp` vs #234** — Missions: nobody is taken for someone who is gone, crane sound once (#170) |
| #256 | Missions: orders to someone who is gone or was never made don't crash | jochenparm | clean | P0 — Mission orders to someone gone or never made (#179; needs #255) |
| #257 | Industrial map: no crash when many cars, people and effects fill the sprite grid | jochenparm | clean | P0 — Industrial map: no crash when the sprite grid fills |
| #258 | Keyboard: the game starts with a Russian layout on western game data | jochenparm | clean | P1 — Keyboard: Russian layout no longer chosen on western game data |
| #259 | Police: no crash in long chases with several wanted players | jochenparm | clean | P0 — Police: no crash in long chases with several wanted players |
| #260 | Controls: no stuck key after Alt+Tab or the pause menu, and a control's two keys work together | jochenparm | clean | P0 — Controls: no stuck key after Alt+Tab/pause, a control's two keys work together |
| #261 | Settings and saves: no lost options and no error after a crash or a full disk | jochenparm | CONFLICT: `port/src/menu.cpp`, `port/src/saves.cpp` | P1 — **CONFLICT `menu.cpp`, `saves.cpp`** — Settings and saves: no lost options after a crash or full disk |
| #262 | Remote control: no crash when the player sits in the car it takes over | jochenparm | clean | P0 — Remote control: no crash when the player sits in the car it takes over |
| #210 | Renderer: neon signs glow at night with LIGHT EFFECTS | parigi-n | CONFLICT: `port/renderer/gbh_api.cpp`, `port/renderer/gl_renderer.cpp` | Renderer: neon signs glow at night with LIGHT EFFECTS (draft, renderer) — conflict `gbh_api.cpp`, `gl_renderer.cpp` (our 3D hooks); relevant as a port candidate for 3D lighting; defer. |
| #208 | Multiplayer: map downloads | parigi-n | CONFLICT: `Source/ScriptManager.cpp`, `Source/ScriptThread.cpp`, `Source/gtx_0x106C.cpp`, `port/CMakeLists.txt`, `port/README.md`, `port/docs/netcode.md`, `port/net/net.cmake`, `port/net/scripts/bot_bench.sh`, `port/net/tests/test_core.cpp` | Multiplayer: map downloads (#223) — 9 conflicts (`ScriptManager`, `ScriptThread`, `net.cmake`…); 255 also touches `ptr_slot.cpp`; defer until the crash series is in. |
| #197 | port/reg2net: the netcode as packages (client, server, common) | kasimeka | CONFLICT: `port/CMakeLists.txt`, `port/net/net.cmake`, `port/src/net_hooks.hpp` | port/reg2net packages — 3 conflicts; big netcode refactor; defer. |
| #196 | Port: a built-in reader for InstallShield cabinets, when unshield is missing | j-zero | clean | InstallShield cabinet reader — clean; low risk; take after the crash series. |
| #195 | Net: players keep their colours between rounds, names coloured in kill notices and results | jonlachmann | clean | Net: colours between rounds, coloured kill notices — clean; take later. |
| #191 | TOUCH LOOK (Android): drag the screen where no touch control is to look around | SlowpokeVG | CONFLICT: `Source/Camera.cpp`, `Source/Game.cpp`, `Source/Hud.cpp`, `Source/winmain.cpp`, `port/CMakeLists.txt`, `port/src/city_map.cpp`, `port/src/menu.cpp`, `port/src/menu.hpp`, `port/src/minimap.cpp`, `port/src/minimap.hpp`, `port/src/settings.cpp`, `port/src/settings.hpp` | Touch look (Android) — 12 conflicts; huge; defer. |
| #189 | Intro movie: frames decoded ahead on a thread, and the picture across a 16:9 screen | SlowpokeVG | CONFLICT: `port/compat/src/video_port.cpp` | Intro movie threaded decode — 1 conflict (`video_port.cpp`); defer. |
| #188 | Kill frenzies: a car blown up by another car's explosion counts for every car frenzy | SlowpokeVG | clean | Kill frenzies: explosion of a car counts for every car frenzy — clean, small; take. |
| #187 | PEDESTRIANS and TRAFFIC: up to twice the original's, as dense at any view, with the pools to match | SlowpokeVG | CONFLICT: `Source/Camera.cpp`, `Source/Game.cpp`, `Source/Hud.cpp`, `Source/winmain.cpp`, `port/CMakeLists.txt`, `port/src/city_map.cpp`, `port/src/menu.cpp`, `port/src/menu.hpp`, `port/src/minimap.cpp`, `port/src/minimap.hpp`, `port/src/settings.cpp`, `port/src/settings.hpp` | Pedestrians and traffic x2 — 12 conflicts; defer. |
| #186 | Subtitles: colours for the job briefs' text and highlights, shadow or outline, a dark box | SlowpokeVG | CONFLICT: `Source/Game.cpp`, `Source/Hud.cpp`, `Source/winmain.cpp`, `port/CMakeLists.txt`, `port/src/city_map.cpp`, `port/src/menu.cpp`, `port/src/menu.hpp`, `port/src/minimap.cpp`, `port/src/minimap.hpp`, `port/src/settings.cpp`, `port/src/settings.hpp` | Subtitles colours/box — 11 conflicts; defer. |
| #185 | Pause menu: MODERN layout over the game, with the map, PROGRESS, JOBS, CARS and CHEATS | SlowpokeVG | CONFLICT: `Source/Game.cpp`, `Source/winmain.cpp`, `port/CMakeLists.txt`, `port/src/city_map.cpp`, `port/src/menu.cpp`, `port/src/menu.hpp`, `port/src/minimap.cpp`, `port/src/minimap.hpp`, `port/src/settings.cpp`, `port/src/settings.hpp` | Pause menu MODERN — 10 conflicts; clashes with our own pause menu; decline/defer. |
| #183 | Controls menu: clear a binding from the list; Escape and Start cancel cleanly | SlowpokeVG | clean | Controls menu: clear a binding, Escape/Start cancel — clean; take. |
| #182 | Gamepad: bind the left stick and the d-pad apart | SlowpokeVG | CONFLICT: `port/compat/src/pad.cpp` | Gamepad: left stick and d-pad apart — conflict `pad.cpp` only; small; take after resolving. |
| #181 | Tutorial phone stays dead in saves; RETRY skips the tutorial | SlowpokeVG | clean | Tutorial phone dead in saves, RETRY skips tutorial — clean; take. |
| #180 | Church saves: back from any side, with the power-ups; two original read bugs | SlowpokeVG | clean | Church saves from any side, power-ups — clean; take. |
| #179 | Scripts: no crash on a missing char or car; Sink or Swim's crane drop | SlowpokeVG | clean | Scripts: no crash on a missing char/car; crane drop — clean; take (re-check after #236/#255). |
| #167 | docs(port): every option, its values, defaults and cost | nyg | clean | docs: every option, values, defaults — clean; take (docs only). |
| #147 | fix(macos): draw at Retina resolution and size full screen to the area under the notch | nyg | clean | macOS Retina / notch — clean; take. |
| #144 | Taunt reactions: NPCs answer the player's burp or fart, and lose patience | patryk-hd | CONFLICT: `README.md`, `Source/Player.cpp`, `Source/sound_obj.cpp`, `port/CMakeLists.txt`, `port/src/settings.cpp`, `port/src/settings.hpp` | Taunt reactions — 6 conflicts; feature; defer. |
| #124 | Add Toolchain for BSDs and fix the BSD build | Renkoto | clean | BSD toolchain — clean; defer or take whole. |
| #123 | Multiplayer: host, server list and join by address | parigi-n | CONFLICT: `port/CMakeLists.txt`, `port/README.md`, `port/docs/netcode.md`, `port/net/net.cmake`, `port/net/scripts/bot_bench.sh`, `port/net/tests/test_core.cpp` | Multiplayer host/server list/join by address (#85) — 6 conflicts, 100 files; defer. |
| #90 | Display: STEREO, the game in 3D for coloured glasses or a passive 3D TV | SeppoPakonen | CONFLICT: `Source/winmain.cpp`, `port/CMakeLists.txt`, `port/compat/src/video_port.cpp`, `port/renderer/gl_renderer.cpp`, `port/renderer/gl_renderer.hpp`, `port/src/menu.cpp`, `port/src/settings.cpp`, `port/src/settings.hpp` | Display STEREO (anaglyph) — 8 conflicts, touches our renderer; superseded by the 3D view; decline. |
| #5 | Rain (proof of concept, draft) | parigi-n | CONFLICT: `Source/Game.cpp`, `port/CMakeLists.txt`, `port/renderer/gbh_api.cpp`, `port/renderer/gl_renderer.cpp`, `port/renderer/gl_renderer.hpp` | Rain (draft POC) — 5 conflicts; the fork already has weather; decline. |
| #4 | Laser rifle (cheat, draft) | parigi-n | CONFLICT: `Source/Frontend.cpp`, `Source/Hud.cpp`, `Source/MapRenderer.cpp`, `Source/Player.cpp`, `Source/sound_obj.cpp`, `port/CMakeLists.txt`, `port/renderer/gbh_api.cpp`, `port/src/lights.cpp` | Laser rifle (draft) — 8 conflicts; decline/defer as a fun draft. |

**Turn 656 — korekta źródła: requesty to PR-y NASZEGO repo `Kaczi249/reG2-3D`** (nie `reG2-project/reG2`, do którego `gh`
domyślnie kieruje klon). Nasze repo: 0 issues, 43 PR-y (2026-12-23, jochenparm; #35 zamknięty, 42 otwarte, wszystkie
w warstwę 3D). Test `merge-tree` wobec HEAD: 41 czystych, 1 konflikt (#34, `docs-3d/README-3D.md`). 24 PR-y dotykają
`port/3D/frame3d.cpp`/`pass3d.cpp` (pliki z niezacommitowaną pracą innej sesji) — na później: #2, #4, #5, #9–#18,
#22, #24, #30, #32, #33, #36–#39, #41, #42. **Scalone i zamknięte z komentarzem po angielsku: 18** — #1, #3, #6, #7,
#8, #19, #20, #21, #23, #25, #26, #27, #28 (konflikt z #6 w `menu.cpp`: `PlaceRow` z `gap = 2*kArrowGap`), #29, #31,
#34 (konflikt README), #40, #43. W tym samym turnie: MULTIPLAYER usunięty z menu startowego i #227 (F9 = nazwa
strefy + auta).

**Turn 666 — koniec kolejki PR-ów naszego repo.** Pozostałe 24 otwarte PR-y (`#2,4,5,9–18,22,24,30,32,33,36–39,41,42`)
scalone w `main` (osobny worktree `fork-prs-queue`, potem fast-forward), zbudowane (0 błędów), `ctest` 8/8, ledger
zielony, ukryty bieg API 4611 ok; wszystkie 43 PR-y z 2026-12-23 (42 + #44) są zmergowane i zamknięte z komentarzem po angielsku.
Konflikty: #42 (`CaptureSpriteDraw` — pełna lista argumentów, poprawia przesunięcie z t633; `vk3d` per-pass caster sets z
main + zmienny zakres wierzchołków), t657 × #5 (scheme main), t664 × PR-y kamery (`OffTheWalls` zostaje, `BoomGroundRise`
usunięte). Otwarta zostaje jedynie lista requestów z upstreamu (Faza B: #200, #178, #171, #140, #168, #228 — do
roboty w naszym kodzie, nie na reG2).

**Turn 671 — co z otwartych uwag upstreamu faktycznie wchodzi u nas.**
- Już naprawione scalonymi PR-ami: #162, #226, #221, #231, #219, #170, dryf HUD (#134 część).
- Już w forku: #214, #172, #227, #160 (SAVE ANYWHERE), #175 (pogoda + ekrany PS1).
- Poza zakresem: #85, #222, #223, #230, #171 (multiplayer — usunięty z menu w t656), #198 (POC użytkownika),
  #166 (aarch64 zmergowany).
- **Zrobione w t671:** #134 MINIMAP SIZE + MINIMAP ZOOM (`port_minimap_scale`, `port_minimap_zoom`), #218
  SPEEDOMETER (`port_speedometer`), #161 DAMAGE FLASH (`port_damage_flash`) — opcje HUD i nakładki w obu stylach.
- **Zostaje na później:** #204 (więcej znaczników na radarze, remap klawisza mapy), #114 (cheaty w pauzie),
  #212 (analogowy chód), #140 (pełnoekranowe opcje w grze — nasza pauza i tak jest pełnoekranowa).

**Turn 705–715 — druga partia PR-ów forka (nowe requesty z 2026-12-23): #45–#55 wszystkie scalone.**
- Lista: 11 PR-ów `jochenparm` (dopisane po t666), zero konfliktów wobec `main` t704, zero otwartych issues/PR-ów po
  scaleniu. Każdy PR dostał angielski komentarz z hashem merge'a (GitHub sam oznaczył je `MERGED`, bo commity
  wejściowe są w `main`).
- Treść: #46 Vulkan blend + pula deskryptorów; #48 GI gather (BLOOM pod VULKANEM); #49–#51 3D view (elektro szok,
  bariery, laweta, odznaki, KeptState, kroki, światła); #52 strzałki HUD; #53 radio/tarcza broni; #54 SAVE ANYWHERE
  w pauzie; #45 nasze ZoomKeys (poprawka do #214 z t655); #47 fill z menu + auto_fill bez ścian w morzu (15 294
  wiersze); #55 `bridge:road` (29 804 wiersze).
- Weryfikacja: build z Vulkanem (0 błędów), 5 shaderów frag `glslc`, `ctest` 8/8, ukryty bieg Vulkan BLOOM 2 —
  105 fps, 0 błędów walidacji, zrzut poprawny; `upstream_report.py --check` zielony.
- Nadal otwarte u nas (z triage'u t671): #204, #114, #212, #140.

**Turn 755–758 — trzecia partia PR-ów forka (nowe requesty z 2026-12-24): #56, #57, #58 scalone, #59 już był w `main`.**
- #56 (t755) — zmiana 3D VIEW w menu startowym nie zostawia już rozmytych, wypranych menu.
- #57 (t756) — BLOOD EFFECTS w widoku 3D: ślady opon, stopy i plamy na ziemi (karta i ekran), kałuże bez dublowania.
- #58 (t757) — SPEEDOMETER w pociągu, w zdalnym aucie i w sieci; nad nazwami i nad tekstem misji w narożniku;
  DAMAGE FLASH działa też w grze sieciowej.
- #59 (t735, wcześniej przez drugą sesję) — jedna reguła `hidden_faces` + `under_deck_floors`; PR zamknięty po
  angielsku z hashem `d26aba3c5` (jego commit nie był w `main`, ale treść — wszystkie 48 022 wiersze i kod — tak).
- Weryfikacja: build z Vulkanem 0 błędów, `ctest` 7/8 (test_transport 184 pada i na czystym `main`), ukryty bieg GL
  ze `SPEEDTEST=150 FLASHTEST=0.5` (57 fps, poprawne HUD-y), Vulkan 0 błędów walidacji; `--check` zielony po t758.
- Nadal otwarte u nas (z triage'u t671): #204, #114, #212, #140.
