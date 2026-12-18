# reG2-3D wobec upstreamu reG2 — co jest nasze, a co cudze

Ten plik jest spisem różnic między naszą gałęzią 3D a upstreamem reG2 i zasad, po których te różnice są trzymane.
Uzupełnia [UPSTREAM-3D.md](./UPSTREAM-3D.md) (dlaczego i gdzie kod 3D siedzi w drzewie).

## Jak to jest utrzymane w gicie

`reG2-3D` jest repozytorium git, w którym **nasza praca 3D to jeden commit na wierzchu wydania reG2 v0.10.0**:

```
814db5c07  reG2-3D: 3D/TPP work on top of reG2 v0.10.0      <- nasze
93de89380  Merge pull request #163 ... release-0.10-assets  <- upstream (tag v0.10.0 = baza)
```

Dzięki temu git sam wie, które linie są nasze: `git diff 93de89380a HEAD` to **cała** nasza różnica, a merge upstreamu
pokazuje konflikt tylko tam, gdzie upstream i my ruszyliśmy tej samej funkcji. Nasz kod nigdy nie jest nadpisywany
po cichu.

Zdalne repozytoria:

| remote | co to | jak się synchronizuje |
|---|---|---|
| `upstream` | https://github.com/reG2-project/reG2 (gałąź `main`) | zwykły `git merge` — jest wspólna historia |
| `gta2re` | https://github.com/CriminalRETeam/gta2_re (`master`) | **tylko raport** — brak wspólnej historii, reG2 jest do przodu |

Gałęzie (`tura 232`): `main` = upstream `main` z jego rendererem 2D **plus tylko nasze TPP** (dawna `edge`, teraz
domyślna); `v010-3d` = archiwum linii opartej na v0.10.0 (nasz renderer 2D + shader top-down) — nie rozwija się.
Jeden worktree (`reG2-3D`), obie gałęzie w tym samym repo.

`gta2_re` nie ma wspólnej historii z reG2 (reG2 przepisał commity), a do tego jest *za* reG2: każdy wspólny plik to
już wersja reG2, nowsza. Dlatego sync z `gta2_re` nic nie nadpisuje — wypisuje ścieżki, które się różnią, i pliki,
które `gta2_re` ma, a my nie (`--apply-gta2re` dodaje tylko te drugie).

> **Bez gita (tura 233–243), git wrócił w turze 244.** Przez ten czas drzewo nie miało `.git` i
> `tools/sync_upstream.py` działał na plikach (klonuje upstreamy do katalogu tymczasowego, porównuje i kopiuje tylko
> to, czego my nie edytowaliśmy (`OURS`); konflikty raportuje i — z `--apply` — zapisuje obok jako `*.upstream`).
> Od tury 244 `reG2-3D` jest znów repozytorium git: `origin` = https://github.com/Kaczi249/reG2-3D (nasz fork),
> `upstream` = reG2-project/reG2, `gta2re` = CriminalRETeam/gta2_re; `main` = upstream `main` + nasze commity
> (`083a15b10` = cała praca 3D/TPP jako jeden commit, wyżej drobne poprawki). `core.fileMode=false` (dysk daje +x
> wszystkim plikom). Podmoduły (`3rdParty/*`, `Source/3rdParty/*`) są w `.gitmodules`, ale katalogi na dysku nie mają
> `.git` — `git status` ich nie rusza, build działa na tych plikach; przy `git submodule update --init` trzeba by je
> najpierw opróżnić. Opis niżej zostaje jako zasada z gitem.

## Skrypt: `tools/sync_upstream.py`

```
python3 tools/sync_upstream.py --check          # co by się stało, niczego nie zmienia
python3 tools/sync_upstream.py                  # fetch obu + merge reG2 + raport gta2_re
python3 tools/sync_upstream.py --remote upstream   # tylko reG2 (merge)
python3 tools/sync_upstream.py --remote gta2re     # tylko raport gta2_re
python3 tools/sync_upstream.py --no-fetch          # użyj już pobranych refów
```

Przy konflikcie skrypt **nie wybiera strony**: wypisuje pliki i zostawia merge otwarty (`git status`, `git add`,
`git commit`; `git merge --abort` cofa wszystko). `--check` w trakcie otwartego merge wypisuje nierozwiązane pliki.

Stan na 2026-12-18 (upstream reG2 `a8b995b35`, 48 commitów od v0.10.0):

* `upstream/reG2`: **merge przygotowany, nierozwiązany** — 40 plików ruszanych przez upstream, z czego 6 pokrywa się
  z naszymi (patrz „Konflikt do rozstrzygnięcia" niżej).
* `gta2re`: 315 ścieżek różni się (wersje reG2, nietknięte), 7 plików tylko w gta2_re (ikony, `appveyor.yml`,
  `test.rc` — nie bierzemy).

## Konflikt do rozstrzygnięcia (upstream `a8b995b35`)

Upstream zrobił w tym czasie duży remont renderera 2D: **programy sceny nazwane i budowane z jednej listy**
(`kSceneFaithful/Enhanced/Shadow/Unlit/NoBeam`), **światła per-prymityw** (`RVertex::lights`, `AddLight`), **tekstury
w tablicach** (`sampler2DArray`, `aLayer`, `aFace`), **partie rysowane per-draw** (`BatchDraw`, `mDraws`, program
zmieniany w pętli), **uniformy trzymane per program** (`SceneProgram`). To dokładnie ta część, w której my mamy
wpięty nasz wspólny shader top-downu (`SCENE_CORE`, `SceneLightContribution`, `SceneLampShadow`, `SceneWater`,
`uModern`) plus `aCarLift` (podniesienie cienia sprite'a auta).

Konflikt jest w 5 plikach:

| plik | nasze | upstreama | jak rozstrzygnąć |
|---|---|---|---|
| `port/CMakeLists.txt` | `src/testapi.cpp` w liście źródeł | `src/script_versions*.cpp` | **unia** — obie pozycje |
| `port/renderer/renderer.hpp` | `RVertex::carLift` | `RVertex::lights[2], layer, face` | **unia** — oba pola |
| `port/renderer/gl_renderer.hpp` | `GLTexture::mWater` | staging `mStage/DrawId()/DrawLayer()` | **unia** — oba |
| `port/renderer/gbh_api.cpp` | include'y `tdsprites_api.hpp`, `world3d_capture.hpp`, zerowanie `carLift` | include `<algorithm>`, zerowanie `lights` | **unia** — oba |
| `port/renderer/gl_renderer.cpp` | `SCENE_CORE` + wspólne światła w shaderze sceny, `aCarLift`, `uWaterTile/uTime/uShapeView`, `LightIndexRows()`, `gSceneLight` | nowa struktura programów, `AddLight`, `LightSum(smoke)`, pętla `mDraws` w `Flush` | **przepisać nasze haki na nową strukturę** (12 hunksów) |

Przepisanie `gl_renderer.cpp` to nie mechaniczne wybranie strony: `AddLight` upstreama trzeba wypełnić naszym
`SceneLightContribution` + `SceneLampShadow`, `LightSum` dostać normalną, `LightSum` wołać z `topNormal` (nasze
`gFacetNormal` z pochodnych `vWorld`), a nasze podnoszenie świateł (`PortPass3D::UploadLight` + tekstury cienia na
jednostkach 1/4 + `uTime`, `uShapeView`, `uWaterTile` per draw) przenieść z `Flush` do nowej pętli `mDraws`.
To jest też pierwszy krok wspólnego shadera 2D/3D, o który prosi użytkownik — po scaleniu top-down dostaje ten sam
rdzeń (`SCENE_CORE`) na nowym, szybszym rendererze upstreama.

## Nasze zmiany w plikach upstreamu (35 plików, ~1000 linii)

Wszystko oznaczone komentarzem `reG2-3D (docs-3d/UPSTREAM-3D.md)`. Zasada: **hak w pliku upstreamu jest minimalny**,
cała logika mieszka w osobnych plikach (`port/src/frame3d.cpp`, `port/renderer/{pass3d,world3d,models3d*,
scene_shader,shader_common,tdsprites}.cpp`, `port/cmake3d.cmake`, `tools/*`).

| plik upstreamu | +/− | co tam naszego |
|---|---:|---|
| `port/renderer/gl_renderer.cpp` | +205/−30 | `SCENE_CORE` w shaderze sceny (wspólne światła, słońce, cień, woda), `aCarLift`, `uWaterTile/uTime/uShapeView`, `LightIndexRows()`, `gSceneLight` |
| `port/src/twin_stick.cpp` | +127/−13 | cel i klawisze w TPP (kamera jako rama ruchu, ciało do kierunku ruchu, reticle) |
| `port/renderer/gbh_api.cpp` | +99/−1 | `carLift` w wierzchołkach, include'y naszych modułów |
| `port/src/frame_loop.cpp` / `.hpp` | +68/+3 | wpięcie ramki 3D w pętlę, licznik FPS, profil |
| `port/compat/src/miles3d.cpp` / `.hpp` | +61/+7 | dźwięk pozycyjny 3D |
| `port/src/menu.cpp` | +49/−32 | pozycje menu 3D |
| `Source/Hud.cpp` | +47 | HUD w TPP |
| `port/src/settings.cpp` / `.hpp` | +44/+8 | ustawienia 3D (TPP, światła, woda, rozdzielczość) |
| `port/renderer/gl_renderer.hpp` | +39 | `mWater`, deklaracje naszych pól |
| `port/compat/src/pad.cpp` | +37 | pad w TPP (obrót kamery, celowanie) |
| `port/src/day_night.cpp` / `.hpp` | +31/+25 | doba w 3D |
| `Source/Light.hpp` | +11 | płaszczyzna światła dla `SceneLampShadow` |
| `port/src/lights.cpp` / `.hpp` | +17/+5 | światła dla 3D |
| `port/src/minimap.cpp` | +18 | minimapa w TPP |
| `port/src/fire_smoke.cpp` | +25 | cząsteczki w 3D |
| `port/src/settings.cpp` | | patrz wyżej |
| `Source/MapRenderer.cpp` / `.hpp` | +7/+5 | `SkipsWorld2D()` — kafle 2D pomijane w TPP |
| `Source/sprite.cpp` | +9 | dostęp do sprite'a dla modeli 3D |
| `port/CMakeLists.txt` / `cmake3d.cmake` | +7/+92 | `include(cmake3d.cmake)` na końcu — cały build 3D osobno |
| `Source/TileAnimManager.hpp`, `Source/sound_obj.cpp`, `port/compat/src/{dinput,window,main,port_platform.hpp}`, `port/renderer/{renderer.hpp,gl_funcs.hpp}`, `port/src/frame_loop.hpp`, `port/src/day_night*` | małe | haki 1–20 linii |

Pliki **całkiem nasze** (294 dodane): `port/renderer/{pass3d,world3d,world3d_capture.hpp,models3d,models3d_draw,
models3d_draw.hpp,scene_shader,shader_common,tdsprites,tdsprites_api.hpp}.*`, `port/src/{frame3d,world3d_bake,
debug3d,testapi}.cpp` + nagłówki, `port/cmake3d.cmake`, `tools/*` (generator modeli, harness, audyty), `assets/*`,
`docs-3d/*`.

## Co da się jeszcze wyprowadzić z plików upstreamu

Kandydaci, gdy będzie na to miejsce (każdy to wycięcie bloku z pliku upstreamu do `*_3d.cpp` i zostawienie wywołania):

* `port/src/twin_stick.cpp` (+127) → `twin_stick_3d.cpp`: blok `if (PortFrame3D::TppActive())` w `Aim` i `PedControls`
  to jedna funkcja `PortTwinStick3D::Aim(...)` / `::Move(...)`; w upstreamie zostaje `if (...) { ...; return; }`.
* `port/src/day_night.cpp` (+31) → `day_night_3d.cpp`: nasz zegar/doba w 3D.
* `port/src/lights.cpp` (+17), `minimap.cpp` (+18), `fire_smoke.cpp` (+25) → po jednym pliku `*_3d.cpp`.
* `port/compat/src/pad.cpp` (+37) → `pad_3d.cpp`.
* `port/renderer/gl_renderer.cpp` (+205) — po scaleniu z upstreamem: nasze stałe i funkcje shadera do
  `renderer/td_modern.cpp` (+ `td_modern.hpp`), w `gl_renderer.cpp` zostaje `SCENE_CORE` w źródle shadera i wołanie
  `TdModern::Bind(prog, batch)`.

## Zasady na przyszłość

1. Nowy kod 3D → **nowy plik** (`*_3d.cpp`, `port/renderer/...`), w pliku upstreamu tylko hak.
2. Każdy hak w pliku upstreamu: komentarz `// reG2-3D (docs-3d/UPSTREAM-3D.md): ...` i jedna linia, gdzie się da.
3. Nie zmieniamy plików, których nie musimy (formatowanie upstreamu zostaje jak jest — brak masowych re-formatów,
   bo każdy taki plik to przyszły konflikt przy syncu).
4. Po każdym syncu: `./tools/build3d.sh` i test w grze (`docs-3d/TEST-API.md`).
