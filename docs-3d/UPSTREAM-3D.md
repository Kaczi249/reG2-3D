# Co reG2-3D zmienia w kodzie upstream (rejestr zmian w istniejących plikach)

Bazą forka jest folder **`../reG2`** (drzewo upstream `gta2_re` w wersji, z której skopiowaliśmy port).
Zasada: **wszystko, co dokładamy, jest nowym plikiem**; istniejące pliki upstream ruszamy tylko wtedy, gdy nie da
się inaczej (hook w miejscu, którego nie da się podmienić z zewnątrz) i wtedy każda zmiana jest oznaczona komentarzem
`reG2-3D` w kodzie i wymieniona w tym pliku.

Rejestr generuje i sprawdza narzędzie `tools/upstream_report.py` (porównuje `../reG2` z forkiem):

```sh
python3 tools/upstream_report.py                 # tabela: zmodyfikowane / dodane / brakujące pliki
python3 tools/upstream_report.py --check         # kod 1, gdy w pliku upstream jest hunk bez znacznika reG2-3D
python3 tools/upstream_report.py --patches docs-3d/upstream   # jeden .diff na każdy ruszony plik upstream
```

Pełne różnice leżą w `docs-3d/upstream/*.diff` (wygenerowane tym poleceniem — przy aktualizacji bazowego drzewa
odśwież je ponownie).

## Podniesienie wersji upstream — procedura

1. Zaktualizuj `../reG2` do nowej wersji (tam, gdzie ono żyje; u nas to kopia, więc podmiana drzewa).
2. `python3 tools/upstream_report.py --check` — pokaże, które pliki upstream się rozjechały i czy każdy hunk ma
   znacznik; brak „missing from the fork" znaczy, że nie skasowaliśmy żadnego pliku upstream.
3. Nałóż zmiany z `docs-3d/upstream/*.diff` (albo `git apply`, albo `patch -p1 < …`) na nowe drzewo — konflikty
   będą tylko tam, gdzie upstream ruszył te same kilka linii (najczęściej `port/CMakeLists.txt` i `settings.cpp`).
4. Przebuduj: `tools/build3d.sh`. Jeśli nowe upstream dodało coś, co nasze nowe pliki nadpisują (np. nowy
   `MapRenderer::PortBeginLayer`), kompilator powie od razu — konflikt symbolu.
5. `python3 tools/upstream_report.py --patches docs-3d/upstream` — odśwież różnice.

Kolejność ważności, gdyby trzeba było coś odpuścić przy trudnym merge'u: najpierw `port/CMakeLists.txt` (jedna
linia `include`), potem hooki w `Source/` (2–4 linie każdy), na końcu `settings.cpp`/`menu.cpp`/`twin_stick.cpp`
(opcja CHASE CAMERA i celownik 3D — to zwykłe funkcje portu, nie kod gry).

## Pliki upstream zmienione (27)

| plik | linie | co robi nasza zmiana |
| --- | ---: | --- |
| `Source/Hud.cpp` | 47 | `PortFrame3D::PresentTpp()` na wejściu `Hud::DrawGui` (widok TPP rysuje całą klatkę pod HUD-em) i `PortDebug3D::DrawOverlay()` na końcu (panel agenta). Dwa wywołania + include. |
| `Source/Light.hpp` | 11 | tylko **deklaracja** `LightGrid::CollectLightsInArea(...)` (implementacja: `port/src/lights3d.cpp`). |
| `Source/MapRenderer.hpp` | 5 | tylko **deklaracja** `MapRenderer::PortBeginLayer(u32)` (implementacja: `port/src/maprenderer3d.cpp`). |
| `Source/sound_obj.cpp` | 3 | synchronizacja `mnEmittingVolume` z `mnVolume` — dźwięk 2D nie milknie w providerze 3D (tura 175). |
| `Source/sprite.cpp` | 9 | `if (PortFrame3D::HideSprite(this)) return;` — pojazd/trup z modelem 3D rysuje przebieg modeli, nie sprite. |
| `port/CMakeLists.txt` | 5 | jedna linia `include(port/cmake3d.cmake)` na końcu. Reszta build-a 3D (źródła, zlib, staging assetów) jest w **`port/cmake3d.cmake`** (nowy plik). |
| `port/compat/src/main.cpp` | 2 | include + `port_InstallWindowsCrashFilter()` w `main` (Windows SEH; implementacja: `compat/src/crash_report.cpp`, nowy plik). |
| `port/compat/src/dinput.cpp` | 23 | lista urządzeń na stercie (`Devices()` — zamyka UAF przy `exit()` z limitu klatek) + `pDev->Push(port_SteerDik(dik), …)` (zamiana sterowania w 3D). |
| `port/compat/src/pad.cpp` | 37 | `port_SetSteerInvert`/`port_SteerDik`/`port_ControlKey`/`port_AltControlKey`, `Press()` z mapowaniem kontrolki, `port_MouseMovedFrame` (`sMouseMovedFrame`). |
| `port/compat/src/port_platform.hpp` | 14 | deklaracje powyższych funkcji wejścia (3 linie każde). |
| `port/compat/src/window.cpp` | 7 | `REG2_3D_HIDDEN` — okno nie pokazuje się na pulpicie (testy w tle). |
| `port/renderer/gbh_api.cpp` | 99 | przechwycenie trójkątów w `RenderVerts` gdy `PortWorld3D::Capturing()` (bake poziomu) + `port_FrameLights()` (lista świateł klatki dla 3D) + ścieżka `lit` przy `mPerPixelLighting` (słońce i cienie działają też w pełnym ambientcie) + `port_ResolveAlphaTexture()` (tekstura alfa sprite'a dla cieni top-down) + `carLift` w `RenderVerts` (cień auta w top-downie liczony od dachu, nie od stóp — tura 161). |
| `port/renderer/gl_funcs.hpp` | 13 | 10 dodatkowych entry pointów GL dopisanych **na końcu** listy `GTA2GL_FUNCS` (jeden hunk, z komentarzem). |
| `port/renderer/gl_renderer.cpp` | 177 | `PortPass3D::SetRenderer(this)` w `BeginScene`, `PortPass3D::DumpFullFrame(...)` w `EndScene`; shader sceny top-downu z nowoczesnym oświetleniem/cieniem (`SceneSunTerm`, `SCENE_CORE`), widoki `TDSHADOWVIEW`, atrybut `aCarLift` (tura 161). |
| `port/renderer/gl_renderer.hpp` | 23 | 4 akcesory (`Funcs()`, `BindSceneTarget()`, `InvalidateState()`, `FlushPending()`) potrzebne przebiegowi 3D + akcesoria sceny top-down. |
| `port/compat/src/miles3d.cpp` | 39 | `Miles3D_SetListenerPose(...)` — słuchacz 3D OpenAL pod kamerę TPP; dźwięk liczy głośność od postaci, ale pan/pozycję od kamery. |
| `port/compat/src/miles3d.hpp` | 7 | deklaracja `Miles3D_SetListenerPose`. |
| `port/renderer/renderer.hpp` | 8 | pole `carLift` w `RVertex` (podniesienie zapytania o cień dla sprite'a auta w top-downie, tura 161). |
| `port/src/minimap.cpp` | 18 | `REG2_3D_WAYPOINT=x,y` — waypoint z env, żeby strzałkę na mapie dało się obejrzeć bez klikania po MAP. |
| `port/src/day_night.cpp` | 31 | `sAmbient`, `DaylightAtHour`, `Hour()`, `AmbientLevel()`, `DaylightAt()` — **pierwotne źródło** tych liczb; arytmetyka dla 3D jest w `port/src/day_night3d.cpp`. |
| `port/src/day_night.hpp` | 25 | struct `LevelLighting` + deklaracje `Lighting()`, `LightingAtHour()`, `AmbientLevel()`, `DaylightAt()`, `Hour()`. |
| `port/src/lights.cpp` | 17 | `PortLights::LampPixel(...)` — piksel zapalonej lampy auta z delty gry (deklaracja w `lights.hpp`); do przeniesienia razem z `FindLampCentre`, gdy upstream je wyeksportuje. |
| `port/src/lights.hpp` | 5 | deklaracja `LampPixel`. |
| `port/src/menu.cpp` | 2 | pozycja `kFollowCamera` (CHASE CAMERA) w menu opcji. |
| `port/src/settings.cpp` | 21 | opcja `kFollowCamera`: nazwa, tłumaczenia, id w rejestrze, wartość domyślna, grupa, tekst pomocy, `FollowCamera()`. |
| `port/src/settings.hpp` | 5 | `kFollowCamera` w enumie + deklaracja `FollowCamera()`. |
| `port/src/twin_stick.cpp` | 109 | celownik i sterowanie w 3D: `PlayerPed()` (aktywny gdy `PortFrame3D::TppActive()`), `Aim()` w ramce kamery, obrót wektora ruchu o `CameraYaw()`, ciało w TPP obraca się do zwrotu kamery (A/D = strafe, S = backpedal, także w skoku; tura 162), `sKeyAim`, rysowanie celownika na środku ekranu. |

Każdy z tych plików ma w miejscu zmiany komentarz `reG2-3D (docs-3d/UPSTREAM-3D.md): …` — `--check` pilnuje, żeby
żaden hunk nie został bez znacznika.

## Nowe pliki forka (33)

Renderer 3D (`port/renderer/`, wybierane przez `file(GLOB)` w CMake upstream):

- `models3d.cpp/.hpp` — wczytywanie `.glb` (modele aut, peds, drzew) do GPU,
- `models3d_draw.cpp/.hpp` — rysowanie instancji, shadery modeli, sprite'y jako tekstury planu (pasma krawędzi),
- `pass3d.cpp/.hpp` — przebieg 3D w obrębie klatki gry (FBO, kompozycja, zrzuty klatki),
- `world3d.cpp/.hpp`, `world3d_capture.hpp` — bake świata z prymitywów gry, batchowanie, przycinanie,
- `tdsprites.cpp/.hpp`, `tdsprites_api.hpp` — sprite'y widoku z góry jako rzucające cień (karta z testem alfy tekstury)
  i mostek bez nagłówków renderera do `frame3d.cpp`,
- `shader_common.cpp/.hpp`, `scene_shader.cpp/.hpp`, `tex_rgba.cpp/.hpp`, `frame_lights.hpp`.

Logika 3D w porcie (`port/src/`, dopisane w `port/cmake3d.cmake`):

- `frame3d.cpp/.hpp` — klatka TPP: kamera, światło, modele, sprite'y (test harness `REG2_3D_TEST*`),
- `world3d_bake.cpp/.hpp` — przeprowadzenie gry przez bloki mapy (bake) w `MapRenderer`,
- `debug3d.cpp/.hpp` — panel/telemetria agenta (`REG2_3D_DEBUGMENU`, `REG2_3D_TELEMETRY`),
- `lights3d.cpp` — `LightGrid::CollectLightsInArea` (przeniesione z `Source/Light.cpp`),
- `maprenderer3d.cpp` — `MapRenderer::PortBeginLayer` (przeniesione z `Source/MapRenderer.cpp`),
- `day_night3d.cpp` — `Lighting()`/`LightingAtHour()` (przeniesione z `port/src/day_night.cpp`),
- `lighting3d.cpp/.hpp` — model światła 3D (słońce/księżyc, cień, ambient) odczytany z cyklu doby gry.

Build i narzędzia: `port/cmake3d.cmake`, `compat/src/crash_report.cpp/.hpp`, `tools/` (skrypty Pythona + `blender/`),
`assets/` (modele, arkusze runtime `car.rgba`/`ped.rgba`, specy), `docs-3d/` (ta dokumentacja). Lokalny katalog
roboczy `dumped/` i strony atlasów autorskich nie są częścią repozytorium (`.gitignore`).

## Czego świadomie nie ruszamy

- `Source/` poza czterema plikami w tabeli: kod gry zostaje dokładnie taki, jak upstream go zdekompilował.
- `port/` upstream poza tabelą: menu, ustawienia i wejście zmieniamy tylko tam, gdzie 3D naprawdę musi coś dodać.
- Assety gry (`GTA2 DATA/`): czytamy, nigdy nie zapisujemy poza katalogiem `addons/`, do którego trafiają nasze
  wygenerowane modele i atlasy.
