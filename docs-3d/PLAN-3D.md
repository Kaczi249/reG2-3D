# Plan / kolejka zadań (reG2-3D) — stan na 2026-12-18, tura 247

Stan: build `sh tools/build3d.sh` z `reG2-3D` → `reG2-3D/build/reg2` OK, assety zsynchronizowane
(`build3d.sh --target reg2_assets`), gra zatrzymana. Repo git `reG2-3D` (gałąź `main`, `origin` =
https://github.com/Kaczi249/reG2-3D, `upstream` = reG2-project/reG2, `gta2re` = CriminalRETeam/gta2_re;
`main` = 2 commity nad `upstream/main`). Szczegóły tur: `docs-3d/STATUS-3D.md`.

## Zrobione w ostatnich turach (dla kontekstu, nie powtarzać)
- 235: płytki ozdób na flance idą za karoserią (`add_flank_badge`), filtr rozciągniętych rekordów; `tools/audit_car_models.py`;
  własny materiał + tekstura zderzaka (`car_bumper`, `assets/atlases/details.rgba` z `tools/detail_textures.py`);
  lakier bez pasów rim; HUD TPP: sprite auta pod celownikiem nad radarem (`AimCar`, `port/src/tpphud.cpp`).
- 236: lampy w modelach świecą jak w sprite'ach (bity delt `mDamagedAreas` → `Instance::mLampFront/mLampRear` → `uGlow`);
  naprawiony `uLampBroken`; budżet świateł 128→256 + lepsza lepkość wyboru (`REG2_3D_LIGHTCOUNT` do A/B); lakier z fallbackiem
  po luminancji; audyt `--seams` / `--slivers`.
- 237: chmury ciemnieją bez słońca (`day` w `kSkyFS`); panel pauzy przylega do strony w pionie; listwa progowa
  z 20% na 4.5% wysokości (`build_threebox`); usunięte nieużywane assety (`car.rgba`, `ped.rgba`, `veg.png`,
  `assets/player-atlas`) — `assets` 21→16.4 MB.
- 238: kamera TPP — snap tylko >2.6 rad (był 0.6: szybki obrót myszą skakał), adaptacyjna stała wygładzania
  (0.075 s / 0.032 s); zaokrąglone rogi wszystkich szyb (`kGlassCorner = 0.34` w `add_glass_panel`), 83 modele przebudowane.
- 239: obiekty z puli (słupki/glowy latarni) rysowane jako billboardy w TPP w promieniu 46 kafli, jeśli gra ich jeszcze
  nie narysowała, a mają już `mpVisualShape` (`sSpritesSeen` + pętla po `gObject_2C_Pool` w `PresentTpp`);
  panel pauzy dopasowany do treści także w poziomie i **wycentrowany**, rząd podpowiedzi wycentrowany pod panelem.
- 240: modele sygnalizacji świetlnej — `obj_170.glb` (słup + wspornik + obudowa z trzema ciemnymi soczewkami) dla
  `traffic_light_hull_170` (sprite `code_obj1` 548) i `obj_255.glb` (jedna świecąca soczewka) dla
  `traffic_light_lighting_255` (sprite 549/550/551 = red/green/amber); hook dokłada soczewkę do właściwej pozycji
  wg offsetu sprite'a (0 czerwona / 1 zielona / 2 bursztynowa), kolor bierze z tekstury (`ReadTrafficLampLook`),
  emisja `uGlow`/`uGlowColour` rośnie po zmroku; `ObjSlot` ma slot 2 dla materiału `traffic_lamp`;
  `REG2_3D_DUMPATLAS` bierze teraz liczbę sprite'ów typu zamiast sztywnego 512 (548+ było ucięte).
- 242: optymalizacja nocnego oświetlenia (2,5× fps w nocy): pętla świateł w `Shade` odrzuca światło po samym
  `uDynPosRange` (dot + porównanie) przed pobraniem koloru/wiązki/slotu; 256 świateł pogrupowane po 16
  (sort Mortona + sfera grupy `uDynGroup[16]`, shader testuje jedną sferę na grupę); `UploadLight` nie wysyła tablic
  świateł w przebiegach głębi; cache tile'a cienia lampy (pozycja + `ShadowCasterHash`) i pomijanie slotów lampy
  spoza frustum kamery. Noc 150 → ~280 fps (okres 6,4→3,2 ms), dzień bez zmian.
- 241: skybox i chmury nocą (`kSkyFS` w `pass3d.cpp`): nowy uniform `uDay` (`1 − Night()`); chmury oświetlane wg
  zegara (wcześniej `day` liczony z luminancji `uSunColour` = tintu ≈ 1 przez całą noc → białe chmury w nocy),
  dzień: `mix(uHorizon, 1, 0.35)·1.12`, noc: przygaszone `nightLit`; gradient z blaskiem horyzontu w stronę
  słońca/księżyca, czysta tarcza słońca/księżyca z ciasnym halo (bez przepalonej plamy), gwiazdy po zmroku
  (hash kierunku, migotanie, przykrywane przez chmury). Zmierzone: noc `mean` 35→23, `std` 29→11, dzień bez zmian.
- 243: crash top-downu (zawieszenie GPU `amdgpu ring gfx_0.0.0 timeout`): shader modeli 3D znów wiązał teksturę
  detalu (`uDetail`) na jednostce 5 = `kLightCellUnit` siatki świetlnej top-downu → `LightSum` czytał obcą
  teksturę i pętlił miliardy razy, gdy prymityw miał 9. światło (przejście na siatkę). `uDetail` → jednostka 11,
  `Flush` wiąże `mLightCellTex`/`mLightIndexTex` na 5/6 przy każdej odbudowie stanu, przywrócona osłona `LightSum`
  (`LIGHT_INDEX_HEIGHT`); 2D dzień/noc na 171.5,114.5 i TPP → 2D bez crasha.
- 244: repo git w `reG2-3D` (wcześniej sam folder): `main` na `origin/main` (`Kaczi249/reG2-3D`, commit
  `083a15b10` „reG2-3D: 3D/TPP view..." na wierzchu upstreamu `81d6e0420`), do tego `build-cmake/` w `.gitignore`
  i remote'y `upstream`/`gta2re`; `core.fileMode=false` (dysk montowany z bitem +x na wszystkim), podmoduły
  `3rdParty/*` nieinicjalizowane (pliki na dysku są, `.gitmodules` w repo).
- Czcionka menu głównego: sprawdzona przez użytkownika — OK (pomiar: 163/255 w modern, 191/255 w `REG2_3D_LIGHTING=classic`;
  podejrzana poprawka wycofana, bo `TopDownLit()` jest prawdziwe także dla frontendu).
- 245: kropki cieni lamp w top-downie — karty sprite'ów w atlasie lamp szły projekcją słońca (`uLampPass > 1.5`
  nigdy nie było prawdziwe przy 0/1) → `> 0.5`; piesi w mapach cienia to modele 3D (`PedShadow`, jak auta), karty
  tylko dla obiektów/fallbacku i „patrzą na słońce" (`mFacesSun`), hash kart po polach; kamera TPP krąży wokół
  stojącej postaci (ciało trzyma `mRotation`, obraca się tylko przy ataku).
- 246: modele broni w dłoni (`assets/models/weapons/wpn_0..3.glb`, `tools/blender/build_weapon.py`): `wpn_` = `mKind 6`,
  `FindWeapon`, `AddPed(..., weaponModel)`, shader z `uAttach`/`uAttachMatrix` (broń idzie macierzą kości `Hand.R`
  zamiast skinningu, także w cieniach/lampach); animacja pieszych w miejscu: `PedGait` dostaje `Char::mAnimationState`
  i przy `Walking_0`/`Running_1` bez przebytej drogi tyka krok na kadencji klatek gry (chód 0,8 s, bieg 8/15 s),
  zamiast zastygać w pół kroku.
- 247: traffic lights without the post (only the housing, `obj_170.glb` 276 tri) and larger lenses (radius 0.030 →
  0.042, lit disc 0.74/0.86 R → 0.86/1.02 R); frame pacing when the swap does not wait (hidden/minimised window):
  `sSwapWaits` in `frame_loop.cpp` paces one frame per refresh instead of two (288 → 144 fps hidden); GPU at 100 %
  traced to a leftover hidden test instance plus that half-refresh pacing.

## Kolejka (w tej kolejności)

### 1. Sygnalizacja świetlna — ZROBIONE (tura 240)
- Ustalenie w trakcie: `light_165` to **obiekt światła** (`behavior light_11`, niewidoczny, używany przez auta i
  latarnie), a nie sygnalizacja. Prawdziwe obiekty sygnalizacji z `Source/TrafficLights.cpp`:
  `traffic_light_hull_170` (1 sprite `code_obj1` 548 = 22×20 px) i `traffic_light_lighting_255` (3 sprite'y
  549/550/551 = 18×4 px, offset 0/1/2 = czerwony/zielony/bursztynowy).
- `tools/blender/build_traffic_light.py` → `assets/models/objects/obj_170.glb` (słup od ziemi, wspornik, obudowa
  0.34×0.31 z trzema ciemnymi soczewkami; materiały `traffic_body/panel/dark/steel/steel_dark`,
  `traffic_lens_red|amber|green`) i `obj_255.glb` (soczewka `traffic_lamp`, barwiona w locie).
- `frame3d.cpp` (`HideSprite`): oba obiekty → modele; `ReadTrafficLampLook` bierze najbardziej nasycony piksel
  sprite'a (czysty kolor lampy), `offset = mTypeSpriteIdx - mBaseSpriteIdx` wybiera soczewkę (x = ∓0.09375),
  emisja `uGlow = 0.45 + 0.55·noc`.
- `models3d_draw.cpp`: `ObjSlot("traffic_lamp") = 2` → kolor z instancji + `glowColour` z `mColours[2]`
  (telefon nadal na slotach 0/3).
- Sprawdzone w TPP (`wil`, skrzyżowanie 168,112: światło 167,114 rot 270 i 171,118 rot 0) — dzień 13:00 i noc 22:00:
  trzy fazy świecą we właściwych soczewkach (czerwona po lewej od kierującego), nocą pełna emisja.

### 2. Strojenie/optymalizacja shaderów — ZROBIONE (tura 242)
- A/B (`REG2_3D_PROF=1`): noc 150 fps / okres 6,4–6,9 ms (`lamp shadows` 2,2 ms CPU, `present` 3,5 ms) vs dzień 500 fps /
  2,0 ms; `NOLAMPSHADOW` 154 fps, `NOSHADOWS` 166 fps — po wyłączeniu cieni noc zostawała na ~6,5 ms, więc wąskim
  gardłem była pętla 256 świateł na piksel w `Shade()` (nie pojedyncze światło).
- `kMaxDynLights=256` z 128 miał nie zmieniać fps, ale to dlatego, że kandydatów jest zawsze pełne 256 — cap 128
  nie obcinał niczego; 64 dawało 222 fps, 16 → 276.
- Co zrobione: (1) `Shade`: odrzucenie po samej pozycji/promieniu, dopiero potem kolor/wiązka/slot; (2) grupy po 16
  świateł (Morton + sfera, `uDynGroup`), test sfery na grupę; (3) `UploadLight` pomija tablice świateł w przebiegach
  głębi; (4) cache tile'a cienia lampy + pomijanie slotów spoza frustum. Wynik: noc ~280 fps (3,2–3,6 ms), dzień bez zmian.
- Post-pass (`GODRAYS` 0.55, `FLARE` 0.50, `DOF` 0.75, `MOTIONBLUR` 0.65, `REG2_3D_NOPOST`): A/B `NOPOST` w nocy
  236 vs 237 fps — koszt ≈ 0 %; wartości zostają.

### 3. Drobne / otwarte
- `--slivers` w `tools/audit_car_models.py`: igły w szybach (do ~478 w car_086) i karoserii (do ~150) — kandydat do
  czyszczenia w `add_glass_panel`/`add_screen_glass_panel`.
- Otwarta kwestia: nocne „wskakiwanie" świateł — po turze 239 (billboardy obiektów) i 236 (256 świateł) do potwierdzenia
  w grze; jeśli nadal, sprawdzić `REG2_3D_LAMPDBG=1` (lista świateł) i `REG2_3D_AIMDBG`.

## Jak testować (bez okien — użytkownik tego nie chce)
```
cd "GTA2 DATA" && DISPLAY=:0 RECOMPLAUNCHER_DATA=/tmp/adump SDL_AUDIODRIVER=dummy GTA2_NO_MESSAGEBOX=1 \
  REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1 REG2_3D_API=4599 ../reG2-3D/build/reg2 > /tmp/run.log 2>&1 &
```
~33 s start; `tools/gameapi.py` (`Game(4599)`, `view('tpp')`, `tp x y`, `dist`, `yaw`, `hour`, `key`, `shot path`, `state`).
`/tmp/adump` = dane testowe (symlinki do `GTA2 DATA/{data,player,test,addons}` + własne `gta2_registry.ini`;
`skip_frontend=1`, `day_start=12`). Jedna instancja naraz; ubijać `kill -9 <PID>` (nie `pkill`).
Zrzuty tylko z poprawnie wczytanego terenu (teleport w niezbake'owany obszar daje „pods mapą" — tak nie robić).
