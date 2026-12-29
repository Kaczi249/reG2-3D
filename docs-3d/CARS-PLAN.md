# Modele aut — plan poprawy i dziennik (pełne obroty od t831)

> **Stan na 2026-12-27:** auta buduje `tools/models/carsmith` (czysty Python + numpy, bez Blendera) — opis w
> [models-kb/14-carsmith.md](models-kb/14-carsmith.md). Budowniczy `tools/models/blender/build_car.py` i jego test
> zostały usunięte (są w historii gita). Plan i dziennik poniżej opisują pracę nad tamtym budowniczym: pomiary
> sprite'ów, specy i reguły pozostają w mocy, nazwy funkcji `build_car.py` są historyczne.

Osobny plik dla nitki **modeli samochodów 3D**: plan (cel, stan zmierzony, otwarte punkty, kolejność, bramka
jakości) oraz **cały dziennik** tej nitki — wszystkie obroty, które ruszyły budowniczego aut
(`tools/models/blender/build_car.py`), pomiary sprite'ów, które czyta (`tools/cars/*`), specy
(`tools/specs/cars/`), modele (`assets/models/cars/`), ich rendery i audyty (`tools/models/modelsheet.py`,
`tools/audit/carcheck.py`, `audit_car_models.py`) oraz lakier / klasyfikacja materiałów aut w runtime
(`port/3D/car_livery.cpp`, `port/3D/models3d*.cpp`).


Pełny dziennik wszystkich obrotów (z numerami, plikami i pomiarami) jest w [STATUS-3D.md](STATUS-3D.md) —
indeks: [status/INDEX.md](status/INDEX.md). Ten plik trzyma **plan** i pełne sekcje `### Turn <N>` pisane tu
w całości od Turn 831 (ówczesna zasada: obrót o modelach aut dostawał pełną sekcję tutaj, a w STATUS-3D.md
skrót). Wcześniejsze obroty (t43–t828) były tu dosłowną kopią z STATUS-3D.md i zostały usunięte w t889.

Dokumenty powiązane: [DOORS-2D.md](DOORS-2D.md) (drzwi w sprite'ach — 172 drzwi na 83 auta),
[CARS-3D.md](CARS-3D.md) (anatomia sprite'a auta), [REFERENCE-3D.md](REFERENCE-3D.md) (przełączniki i zachowania),
[models-kb/](models-kb/README.md) (baza wiedzy o modelach), [STATUS-3D.md](STATUS-3D.md) (pełny log).

Zrzut kodu do recenzji zewnętrznej (t828): `/mnt/Storage/Games/GTA 2/tmp/reG2-3D-modelowanie-aut/` — 10 plików
`.py` (build_car.py w 4 częściach na granicach funkcji + spritescan/carparts/specs/study/render/audit).

## Plan

### Cel

Najlepsze możliwe modele 3D aut z jednego rzutu z góry (sprite 2D): bryła = zmierzony plan + tabela elewacji,
każdy detal, który sprite pokazuje, ma być geometrią, model w granicach sprite'a, karoseria gładka i scalona,
drzwi w zmierzonych otworach i otwierane jak na sprite'ach.

### Jak działa pipeline

1. **Pomiar sprite'a** — `tools/cars/spritescan.py` (stacje/szerokości, sekcje, pasy szkła: wiersze, szerokość,
   zwężenie, zaokrąglenia, słupki, łuk `windscreen_bow`, rim, koła, drzwi `door_art`, delta-slots) +
   `tools/cars/carparts.py` (części: lampy, grille, lusterka, detale, zderzaki) + `tools/cars/sprite_study.py`
   (anatomia → `CARS-3D.md`).
2. **Spec** — `tools/cars/cars.py --dump-spec` → `tools/specs/cars/car_spec_NNN.json` (wszystko zmierzone; plus
   tabela `PROFILES` z `tools/cars/vehicle_types.py` = wysokości/elewacja per rodzaj — sprite z góry nie ma
   wysokości) + `cars.py --refresh-doors` (t814: `door_art` z `doors.json`).
3. **Budowniczy** — `tools/models/blender/build_car.py` (Blender): loft kadłuba z sekcji, kabina i szyby na
   wierszach sztuki (`z_of_row`, `windscreen_arc`, panele szkła), drzwi cięte z ścian loftu (`door_spans`,
   `kind`, `hinge_end`, `swing_deg`, `slide_cells`), detale zmierzone, koła/łuki, zderzaki/lampy,
   `fit_sprite_bounds` (w granicach stopy), `weld_body` + `set_sharp_from_angle(40°)`, eksport `.glb`.
4. **Runtime** — `port/3D/models3d*.cpp` + shadery (plan uv z sprite'a, klasy materiałów, drzwi: `uDoorSlide`,
   ramp, własny kąt) + `car_livery.cpp` (lakier z segmentów sprite'a).
5. **Offline** — `tools/models/modelsheet.py` (widoki 12 + plan/doors, sprity, normalne z pliku),
   `tools/audit/carcheck.py`, `tools/audit/audit_car_models.py`, `tools/models/blender/test_build_car.py`.

### Stan po t828 (liczby z bramki)

- **83 auta**: 83 specy `car_spec_NNN.json`, 83 modele `assets/models/cars/car_NNN.glb`; flota **450 790 trójkątów**,
  **401 317 wierzchołków**.
- **Drzwi** (DOORS-2D.md, t807): **172** drzwi (83 prawe, 84 lewe, 5 w tylnej ścianie; 15 aut z 0, 47 z 2, 6 z 3,
  15 z 4); 170 mają klatki otwierania; rodzaje: swing 138 (przód 136, tył 2 — Karma Bus 86 d2/d3), lift 10
  (1, 35, 36, 83), slide 15 (3, 11, 59, 60, 67, 68), rear-swing 4 (4, 7, 34, 52), ramp 1 (3), hatch 2 (54),
  none 2 (42 d2/d3 — brak sztuki).
- **W granicach sprite'a**: **0/83** modeli z wierzchołkiem poza stopą `car_info.w/h` (t818; było 82/83).
- **Bramka**: `carcheck.py` **83 / 0 flagged** (plan średnia 0.9572, min 0.9047 SWAT Van 52, max 0.9886 Train 59);
  `audit_car_models.py --doors` **czysto**; overhangi **0/83**; `--doubles` **0**; `--intersect` **56 par na 4
  autach** (17: 16 `car_paint/car_trim`; 22: 18, 30: 16, 40: 6 — drzwi) — po stronie drugiej sesji (skrzydła maski);
  `--overlaps` **357**; `test_build_car.py` przechodzi.
- **Gładkie cieniowanie**: od t815 (`weld_body` + `set_sharp_from_angle(40°)`) — gra czyta normalne z pliku;
  arkusze `modelsheet.py` cieniują normalnymi z pliku od t823.
- **Drzwi w 3D (t814)**: specy z `door_art` (68), dodatki materiału: `motion=slide` + `slide=<komórki>`,
  `motion=ramp`, `hinge=rear`, `swing=up`, `angle=<stopnie>`; drzwi pociągów się otwierają (`ReadCarDoors`);
  67 z 83 modeli przebudowanych pod zmierzone otwory.
- **Dobrane w t818**: łuk przedniej szyby (`windscreen_arc`, 9 stacji, szyba `ws_taper`) — tylko three-box;
  `fit_sprite_bounds` — modele w stopie.

### Co zostało (otwarte) — kolejność wg wartości

1. **P1 — relief z cieniowania sztuki jako geometria górnych powierzchni — ZROBIONE w t853.**
   `spritescan.SpriteParts.height_field` (domek z odległości do krawędzi + jasność sztuki, wygładzone) jest liczone
   przy skanie i tylko rysowane w podglądzie — nie jest zapisane ani użyte. To jedyny sygnał per-pikselowy, który
   obejmuje **każdy** narysowany detal naraz (wgniecenia maski, żebra, wloty, koryto śmieciarki, pokład czołgu).
   Krok: zapisać kompaktową siatkę reliefu (25 stacji × 9 udziałów w poprzek półszerokości) w specu i kazać koronie
   (`crown` sekcji) nadwozia iść za nią — szyby siedzą na tej samej polilinii, więc podążą same. Potrzebny zrzut
   atlasów: `REG2_3D_DUMPATLAS` (do `spritescan` na atlasy).
   **Stan po t853:** `relief_rows()` mierzy *high-pass* jasności sztuki (nie `height_field` z kopułą) — siatka
   25 wierszy × 5 udziałów w `spec["relief"]`; `build_car.py` `LID_RELIEF = 0.006` m i `lid_relief_sampler` podnoszą
   pokrywę trójbryłowego tupu i jednobryłowego pudła (`rounded_section(..., lid_relief=…)`), z fade na 5 %/14 %
   końców; `BODY.deck_surface` i ozdoby (`surface_x = deck_top_at`) podążają. **t857: dach kabiny three-box też**
   (`greenhouse_section(lid_relief=)`, `cabin_section_at`; `roof_surface` przez `wall_polyline` podąża sam; pad
   lightbara Cop Cara `columns=24` — 10 par `paint/trim` znika). Zmierzone i **odrzucone** (hook ten sam, kodu nie
   ma): cab-box/traktor/czołg — sprzęt na pokrywie stoi na stałych wysokościach (Fire Truck 389 par, Tow 118, Tank
   97, Garbage 32, Pickup 15; `--intersect` 44 → 695); pociąg — żebra sztuki aliasują w siatce 25 wierszy (|Δ| do
   1.36, prążkowany dach); beetle/przyczepa — `dome_section` ma 3-punktową pokrywę, a w kolumnie środkowej siedzi
   szeroki refleks maski. Wrócić do nich, gdy sprzęt będzie sadzany na `deck_surface`/`loft_lid_y`.
2. **P2 — klocki → siatka.** Karoseria jest składana z `box()` (zderzaki, lampy, lusterka, tablice, wydechy) i
   pływających pasów-`quad` (`flank_strip` chromowana listwa, `add_rocker_strip`, `add_door_seams`,
   `arch_lip_faces`): w 047 to 606 quadów (~28 % ścianek: chrom 320, próg 142, usta łuku 96, szczeliny drzwi 48) i
   96 ścian `box()`. Docelowo: pasy wycięte z własnej ściany loftu (albo zadane w sekcji), zderzaki/lampy jako
   wyprofilowane powierzchnie zamiast prostopadłościanów; pełniejsze łączenie w jedną siatkę per materiał.
   **Stan po t858:** największe kloce dachowe przerobione na zaokrąglone światła — taksówki (51, 56:
   `add_roof_pad` + `add_roof_pod` zamiast 20 mm płyty) i SWAT Van (52: zaokrąglony pałąk + 2 pody + chromowana
   rurka zamiast 4 pudełek). Bevel `box()` zmierzony i **odrzucony** (+49 752 tri, +16 212 sliverów floty za
   niewidoczne 1,6 mm); szwy drzwi na równo (0,6 mm) też odrzucone (13 aut / 240 par — skos skręconego czworokąta
   loftu). Zostaje: zderzaki/lampy jako wyprofilowane powierzchnie (już D-sekcja), tablice, grille,
   pływające pasy (chrom, próg).
   **Lusterka — ZROBIONE w t871** (onebox/cabbox/traktor/beetle, 27 modeli): `add_mirrors` stawiał pudełko
   8 × 10 × 20 mm, którego ścianka wewnętrzna wisiała 1,5 mm od burty (szczelina w widoku 3/4). Nowy
   `add_mirror_head` — 4 pierścienie zaokrąglonego prostokąta w płaszczyźnie (z, y) (kąt `cut = 0.55·min(hw, hh)`),
   płaszczyzna podstawy 0,6 mm nad najszerszym miejscem burty pod własną stopą, zewnętrzny pierścień ściągnięty
   do płaskiej czapki (0,60); 8-punktowy obrys widać na 2 cm. Three-box ma własne lusterko-płytkę
   (`add_flank_plate(mirror_wall, …)` w `build_threebox`) — nie ruszane. Koszt: +84 tri na auto × 27 = +2 268 tri.
   Bramka: carcheck 83/0, plan 0.9574, `--intersect` 30 (bez zmian), `--overlaps` 373, `--slivers` 20 514,
   `--doubles` 0.
   **Lusterka three-box — ZROBIONE w t876** (48 aut): `build_threebox` stawiało na ścianie kabiny płytkę
   `add_flank_plate(…, 0.008, …, 0.007, …)` — 8 × 7 mm, w widoku 3/4 prawie niewidoczna. Teraz ta sama głowa co w
   jedenboxach (`add_mirror_head`, `head_w = clamp(L·0.020, 0.013, 0.022)`, `head_h = max(0.010, W·0.018)`,
   `depth = max(0.007, min(0.011, mirror_proud + 0.002))`), z `ground = mirror_ground` (0,2 mm na lakierze,
   3,6 mm nad szybą drzwi, 4,4 mm na baldachimie) i **stopką do ściany tylko na lakierze** (`mirror_ground < 0.0015`):
   stopka na szkle cięła szybę (005/013/035/036/037 `car_glass_door/car_trim` 3–6 par), na barku pontonu też
   (t568). Podstawa czytana na siatce **7 × 5** zamiast 3 × 3: na Wreck 9 (081) zagięcie ściany między próbkami
   stało przed płaszczyzną podstawy (8 par `car_paint/car_trim`). Koszt +75 tri na auto × 48 = +3 596 tri.
   **Tablice rejestracyjne — ZROBIONE w t872** (`add_plate`, 72 modele): płyta 8-punktowego zaokrąglonego
   prostokąta (cięcie narożnika 0,5 krótszego boku) z czapką zbudowaną ręcznie (prostokąt + 4 trójkąty narożne + 4
   pasy krawędziowe), zamiast `box()`. Wersja z jednym 8-kątem jako czapką dała **+2 slivery na tablicę** (eksporter
   trianguluje 8-kąt wachlarzem → igła 97 × 5 mm, `car_lamp` 2–4/auto), a pasy przy cięciu 0,35 siedziały pod
   progiem `--slivers` (0,0197); cięcie 0,5 i ręczna czapka wracają do **bazy** (20 514 → **20 502 sliverów**, −12).
   Koszt +1 548 tri / +1 720 vert na flocie.
   **Grille trójbryłowe (generyczny nos) — ZROBIONE w t873** (19 aut: 002 013 016 019 022 030 033 037 040 044 045 046
   047 048 049 053 057 071 083): zamiast ciemnego prostopadłościanu `box()` 12 mm — **chromowana ramka** obwodu
   (`add_front_ring`, cięcie narożnika `steps=1`), **ciemna płaszczyzna** (`rrect_face_fan` 3,5 mm za ramką) i
   **3–5 pionowych listew** (CHROME) przyciętych do zaokrąglonych narożników otworu — ta sama recepta, co nos vana
   (`add_van_nose`). Zmierzone przy okazji progi: (a) poziome listwy 60 × 2,2 mm po ściśnięciu nosa przez `fit` są
   igłą (`area/longest²` 0,016), pionowe są 16 mm wysokie → 0,06–0,2; (b) ramka `fr` musi być ≥ 8,5 % półszerokości
   grilla (ściana czołowa ramki to pas `fr` na całą długość — przy 5 mm na 131 mm grilla 0,0197 < 0,02 → 8 sliverów
   na 083), a promień narożnika ≥ `fr` + 4 mm (płaszczyzna to wachlarz z środka: cięcie krótsze niż 4 % promienia to
   sliver na 4 narożnikach). Po obu poprawkach **20 502 slivery** — tyle, co w t872; koszt +2 268 tri / +3 795 vert
   na 19 autach.
   **Końce zderzaków — ZROBIONE w t874** (`curved_bumper`, 75 modeli): belka kończyła się płaskim pionowym cięciem
   (wachlarz `stations=7`); teraz ostatnie 12 % długości belki zwęża **tylko wysokość** (`BUMPER_END_SHARE = 0.12`,
   `end_scale = 1 − 0.48·t²`, 3 pierścienie na każdy koniec). Głębokość belki (bulge w Z) zostaje pełna — wersja
   zwężająca też głębokość spadła w planie (14 Eddy 0.9887 → 0.9862, średnio −0.0004), wersja tylko-wysokościowa
   trzyma plan co do 1e-6 na wszystkich autach. Koszt +7 056 tri / +5 828 vert (94 tri na belkę).
   **Przecięcia `--intersect` (30 par na 3 autach) — ZROBIONE w t882:** dwie różne przyczyny, obie „cudza ściana
   stoi w mojej". (a) **Land Roamery 022/030** (14 + 8 par `car_paint/car_paint_door_0/1`): ściana kabiny
   (`cabin_base_half`) brała `tub_half(z)` — zmierzoną krzywą, a kadłub loftu jest **cięciwą** między swoimi
   pierścieniami; gdzie cięciwa była węższa, ściana kabiny stała o parę mm poza nią i przecinała górną krawędź
   drzwi. Nowa `tub_edge_half(z)` czyta szerokość kadłuba z pierścieni `tub_used` liniowo, a `cabin_base_half` bierze
   `min(tub_half, tub_edge_half)`. (b) **Fire Truck 017** (8 par `car_paint/car_trim`): pasek archu
   (`add_arch_lips` w `build_cabbox`) miał 12 równych kątów, a kabina ma pierścienie co ~9 mm — łuk paska cięcił
   skręcony czworokąt kadłuba (flank czytany z krzywej, nie z cięciwy). Teraz `zs` dostaje stacje kabiny/ładunku
   **przed osią** koła (`r[0] < z_front_wheel`) — dodanie ich też za osią dało 17 → 28 par `--overlaps` (flara
   paska dociśnięta do planu jest płaszczyzną, sąsiednie kolumny się nakładają). Bramka: carcheck 83/0, plan 0.9574,
   `--intersect` **0**, `--overlaps` 373, `--slivers` 20 502 → 20 516 (+14), `--doubles` 0, `--doors` czysto.
3. **P3 — pusty środek — ZROBIONE w t836.** `door_interior` w `build_tractor` (63, 64: ciemny shell za oboma
   drzwiami kabiny, od `cab_bottom` do `belt` minus 2 cm, podłoga na `loft_bottom_at(cab_used)`, przerwy na
   pierścieniach `cab_ring_z`) i w `build_tank` (54: shell za oboma włazami `hatch`, od `door_y0` do `0.88 *
   car_height`, ściany po `loft_surface_half(hull_used, hull_sections)`, podłoga na kadłubie). Widać w arkuszu
   `--doors` ciągników (wcześniej przez otwarte drzwi widać na wylot); 0 par `--intersect`; koszt: +220 trójkątów,
   +256 wierzchołków na flocie, +108 sliverów (car_trim — szerokie cienkie czworokąty podłogi/sufitu shellu, tak
   samo liczone u innych nadwozi).
4. **P4 — drzwi na masce/bagażniku — ZROBIONE w t848.** Przyczyna: 26 (30×58) i 85 (46×81) rysują **sprite 20**
   (Hot Dog Van 44×86) przeskalowany własną tabelą, a pas kabiny był z tabeli (`front_window`/`rear_window`),
   której przesunięcia nie są proporcjonalne do rysunku: 26 czytał 59..62/63..120/121..125 — w poprzek hot doga —
   a zmierzone otwory drzwi (art 30..54 = 17..31 % długości) to kabina z przodu → drzwi nad maską. Naprawione:
   `cars.shared_cabin_bands` — jeden rysunek = jeden pas; największe auto na sprite (Hot Dog Van) czyta pas, reszta
   dostaje te same wiersze (`SpriteParts(cabin_rows=...)`): 26 → **28..35 / 36..161 / 162..170**. Przy okazji:
   mapowanie wierszy drzwi z t845 było w złej ramce (canvas klatek otwierania, nie `size_px`) — teraz `z0/z1`
   prosto w wiersze sztuki. Test w `carcheck.py`: `door_band_off` (`door off band`, progi 0.05 / 0.025); łapie
   26 (0.169), 85 (0.128) i przed-t845 Stretch (0.041); dziś **83 / 0**. Poza pasem zostały tylko 36 (drzwi
   podnoszone — panele dachu) i 59 (drzwi przesuwne pociągu = cała kabina).
5. **P6 — łuk szyby dla reszty nadwozi.** `windscreen_arc` (t818) objął tylko three-box; onebox (vany/bus/APC),
   `build_cabbox`, `build_tractor` i pociągi zostały na płaskiej szybie (pasy niezmierzone lub proste).
   **Pierwszy krok w t868:** `windscreen_bow` (zmierzony w tych samych wierszach, z których budowniczy stawia szybę)
   nie jest już blokowany `windscreen_measured` — łuk dostało **10 aut** z pasem z tabeli (32 Stretch Limousine
   bow 3,50 px → model 0,0125 m, 7 Box Truck 2,95 px → 0,0079 m, 33 1,00, 86 1,00, 56 0,62, 34 0,50, 41 0,50,
   18 0,50, 75 0,38, 17 1,31); 3 auta three-box dostały też łuk kabiny w loftcie (`warp_z=windscreen_warp`),
   cabbox/onebox tylko szyba (panelem z `follow=True` na niezwichrowanej ścianie). Bramka bez zmian: carcheck 83/0,
   plan 0.9574, `--intersect` 30, `--overlaps` 373, `--slivers` 20 493 → 20 514, `--doubles` 0, tri bez zmian.
   **Pomiar pasa w planie dla pasów z tabeli — ZROBIONE w t889.** `SpriteParts._find_glass` mierzy
   `glass_band.windscreen` (`_glass_band`) także dla pasa syntetycznego, gdy pas naprawdę leży na szkle: ta sama
   bramka **`_band_glass_share >= 0.18`**, której używa słupek podziału szyby (Pickup 0.46, Dementia Limousine 0.90,
   Karma Bus 0.29, Bank Van 0.28, Taxi 0.56, Truck Cab SX 0.54 — wobec Stretch Limousine 0.05 na masce). Wyszło
   **11 aut**: 4 (0.500), 10 (0.441, hf 0.441 → hr 0.287), 11 (0.675), 16 (0.625), 27 (0.650, hf 0.600 → hr 0.425),
   28 (0.538), 33 (0.600, hf 0.375 → hr 0.600), 41 (0.676), 56 (0.656), 64 (0.690), 86 (0.632). Szyba w modelu
   dostaje teraz plan pasa (zamiast domyślnych 0.82 / 0.74), a **wycieraczki** idą za szerokością szyby
   (`_wiper_half = min(stare, band·body_half·1.25)` w `build_threebox` i `build_onebox` — przy starym `width*0.30`
   i `cabin_width*0.80` stały poza zwężoną szybą: Bank Van 004, Aniston 010). Bramka: carcheck 83/0, plan 0.9574,
   `--intersect` 0, `--overlaps` 45, `--slivers` 20 514 → **20 426**, `--doubles` 0, flota 563 737 → 564 877 tri.
   **Zostaje** łuk *w kabinie* (`windscreen_arc` / `ws_tip`): wymaga `windscreen_measured`, więc dla tych 11 aut
   pierścienie kabiny dalej są prostokątem — zwęża się tylko szyba (pas), nie dach nad nią.
   **Łuk tylnej szyby — ZROBIONE w t944.** `_glass_band(rear=True)` mierzy profil tylnego pasa od krawędzi
   bagażnika do dachu; `rear_band.arc` niosą 20 aut (19 nowych + 019 z t900), łuk buduje **12 aut**
   (002 019 039 040 044 047 049 050 051 053 056 057), 7 V-ogonów (`rear_wedge`: 000 005 013 035 048 062 070)
   i bubble 046 (Stinger, arc zmierzony 0.815..1.0) zostają na płaskiej szybie z 82 %, a zwykłe trzy-bryłowe tyły
   (39 modeli) jadą całą szerokość raki. Pierścienie tyłu: **7** stacji z `plan = rear_arc(1 - t)` (9 stacji windscreen dało
   `--slivers` 18 996, siedem 18 851). Bramka: carcheck 83/0, plan 0.9574, `--intersect` 0, `--overlaps` 0,
   `--slivers` 18 779 → 18 851 (+72, igły w `car_paint` na relingu dachu / słupku C od zwężenia pierścieni),
   `--doubles` 0, flota 546 200 / 468 462 → 549 632 / 470 495 tri/vert.
   **Zostaje z P6:** łuk w planie dla pasów onebox/cabbox (`ws_t1 = 0.74` w `build_onebox`, bubble 0.80).
6. **P5 — Stretch Limousine 32 — ZROBIONE w t845.** Przyczyna nie była w `door_window_bounds`, a w samym pasie
   kabiny: był *syntetyczny* (tabela gry: wiersze 53..175), a sztuka rysuje kabinę na 66..193 — pas stał 9,4 cm
   (przód) i 14 cm (tył) przed drzwiami, a okno tylnych drzwi obcinało się do złego pasa. `SpriteParts._band_from_profile`
   (bramki `_band_off_doors`) czyta pas z profilu jasności sztuki, kotwicząc się na zmierzonych otworach drzwi
   (`door_rows` z `doors.json`); na 83 autach przechodzi tylko 32 (vany, ciężarówki, pickupy i pociągi odrzuca test
   marginesów). Pas 53..59/60..167/168..175 → **66..76 / 77..189 / 190..192**; szyby w glb: podstawa przedniej
   −0.453 → **−0.351**, tylnej 0.500 → **0.634**; `SPLIT_SCREENS[32] = False` (jasny środek to odblask szkła, nie
   słupek); clamp z t842 z `build_car.py` usunięty. Zostaje ta sama klasa na innych autach (tabela poza drzwiami,
   inny typ nadwozia): 4, 34, 26, 85, 59, 36, 22/30, 21, 41, 63, 69, 28 — lista w dzienniku t845.
7. **P7 — drobne**: (a) `fit_sprite_bounds` ściska w poprzek zewnętrzne 5 % i to dodaje ~14 par coplanar
   (`--overlaps` 339 → 357) — właściwa poprawka to pomiar szerokości stacji (mediana o 1–2 px szerzej niż
   sylwetka na kilku autach); **Coplanar `--overlaps` na tyle vanów i dachu lodziarni — ZROBIONE w t884**
   (373 → **131 par**, tekst w dzienniku): **tył vana** — szew drzwi, klamki i listwa pasa (`build_onebox`)
   stały na tej samej płaszczyźnie i z-fightowały na każdym skrzyżowaniu (16 par/auto × 12 vanów = 190):
   teraz każdy stoi 1 mm dalej od tyłu; **dach lodziarni 027** — stożek i 3 gałki (`add_roof_extras`, styl
   `icecream`) miały płaskie spody na `roof_top + 0,4 mm` (52 pary): każda część wzniesiona o 1 / 1,6 / 2,2 mm.
   **Ciąg dalszy w t888** (131 → **45 par**): (1) Transporter 066 (36 par) — belka relingu stała 0,5 mm w decku i jej
   wewnętrzna ścianka leżała w płaszczyźnie ścianek slotów decku (x = 0,85 półszerokości); teraz stoi NA decku
   (`deck_top + rail_h/2 + 0,2 mm`), a stopa ramy haka zeszła spod górnej płaszczyzny podłużnic (było 0,2 → jest
   1,4 mm pod nią); (2) Tank 054 (28 par) — sąsiednie koła jezdne na krótkim podzie nachodzą na siebie w z (2 koła
   0,13 m przy średnicy 0,152 m) i ich zewnętrzne i wewnętrzne pokrywy leżały w jednej płaszczyźnie; nieparzyste
   koło siedzi teraz 0,6 mm głębiej (`shift`); (3) podłoga wnętrza drzwi (`door_interior`, `bottom_at + 0,6 mm` →
   1,2 mm) — jej pas był współpłaszczyznowy z wewnętrzną wstęgą paska archu na przednim łuku vana (067/068 7 par,
   pociąg 059 8 par). Zostaje 45 par: 017 17, 047 13, 041/052/069 3, 040 2, 072/073/074 1–2.
   (b) szum stacji 1–2 px na osobówkach — **ZROBIONE w t841**: drugi przebieg 1-2-1
   (`for _pass in range(2)` w bloku t819): plan średnio 0.9572 → **0.9570** (83/0, min 0.9047), `--intersect`
   52 → **44 par na 3 autach** (17: 16, 22: 14, 30: 14; car_040 z 4 na **0**), `--slivers` 20 754 → **20 551**
   (−203), flota 553 930 → 553 078 tri / 459 081 → 458 612 vert; (c) 12 pontoon cars z szeroką maską (sprite nie
   przechodzi testu catwalk), skrzydło jako powłoka na burcie zamiast ukształtowania kadłuba.
8. **P9 — plan H83: przerobienie wszystkich 83 aut do klasy hero-referencji — ZAMKNIĘTE 2026-12-29 (decyzja
   właściciela: nie robimy; auta w grze buduje carsmith). Poniżej zapis planu z t974.**
   Pięć referencji Gemini (`tools/models/hero/`: z_type, taxi_xpress, g4_bank_van, truck_cab, van) zmierzone
   i opisane w [models-kb/13-hero-car-pipeline.md](models-kb/13-hero-car-pipeline.md): co budują, jak (loft +
   Subsurf / inset szyby / bryły błotników + Boolean / Shrinkwrap • BVH-snap / owele / sweep), ile (37,7k–184,6k
   tri), czego im brakuje (proporcje ≠ sprite −31…+3 %, brak drzwi, brak UV/lakieru, 45k tri na 3D-tekst w G4).
   Plan jawnie **nie kopiuje metrów referencji** — bryła dalej ze speccy sprite'a. Kolejność: **G1–G9** w
   `build_car.py` (kontrola krzywizny/subdiv → inset szyby → oddzielne bryły błotników z cięciem łuku →
   wnętrze → koła v2 → przód: grille/lampy/błotniki → trim/szwy/małe części → emblematy bez 3D-tekstu → reszta
   itemu 6), potem partie **B1 pontoon (15) → B2 vany (12) → B3 ciężarówki/ciągniki/tow (8) → B4 osobówki (32)
   → B5 specjalne (16)**; budżet w §5.2 planu (cel 14–38k/auto, flota ≤ 1,8M tri). Bramka bez zmian (carcheck,
   audyty, test_build_car, determinizm) + nowy limit budżetu w `audit_car_models.py`.
9. **P8 — z Open items w STATUS-3D.md (dotyczące aut)**: item **6** (detale/ozdoby per auto, maski, grille — dalej:
   wing shell, 12 pontoon, per-car bonnet vents/ornaments); item **25** (`CarBuilder` — refaktor modułowych
   globali, tylko `REG2_BUILD_STATS` i test robią z tego część); item **26/27** (zostało: wyciąć stary plan path
   `REG2_3D_CARSHEET=0` po akceptacji arkusza); item **37** — **domknięty w t814** (`door_art` w specach + drzwi w 3D).

### Stan po t831 (odpowiedź na recenzję zewnętrzną)

- **83 auta**: flota **553 711 trójkątów** / **458 902 wierzchołków** (po t828: 450 790 / 401 317 — kopuła pokryw
  dodaje 3 punkty na bok pierścienia: +22,8 % trójkątów, +14,4 % wierzchołków).
- **Bramka**: `carcheck` **83 / 0 flagged** (plan średnia **0.9572**, min 0.9047 SWAT Van 52, max 0.9886 Train 59 —
  bez zmian); `--doors` **czysto**; overhangi **0/83**; `--doubles` **0**; `--intersect` **58 par na 4 autach**
  (17: 16 `car_paint/car_trim`; 22: 16; 30: 16; 40: 10 = 6 `car_glass/car_paint` nowe + 4 drzwi); `--overlaps`
  **357**; `--slivers` **20 630** (było 20 248); `test_build_car` — jedno `FAILED` **sprzed t831**: non-manifold 12
  na car_001 (identyczne na HEAD).
- **Kopuła pokryw (t831)**: `rounded_section` i `greenhouse_section` mają 3 punkty pośrednie na pokrywie
  (`LID_STEP_FRACTIONS` 0.75/0.50/0.25) po paraboli korony — dach/maska/bagażnik to kopuła, nie dwa płaskie
  trójkąty z grzbietem na osi. `Section.lid_edge` niesie indeks krawędzi pokrywy przez `wall_polyline`.
- **Detale na kopule**: `loft_lid_y` / `lid_y_from_section` (pokrywa czytana z własnych pierścieni loftu),
  `tub_dome_y(x, z)`, podstawa kabiny i kanałów (teardrop, bubble, tapered) liczona z kopuły na własnej
  półszerokości, `add_roof_pad` (10 kolumn + 0,8 mm nad dachem), wipery z pionowym minimum podniesienia, włazy
  APC jako `add_roof_pad` na pokrywie.
- **Przód lat 40./50. (t831)**: `wing_top_section` ma anatomię z recenzji — grzbiet błotnika **poniżej** środka
  maski (na Cop Car: maska 0,233 vs błotnik 0,208 przy z=-0,34; przed t831 było odwrotnie: 0,237 vs 0,257),
  wcięcie catwalk, policzek i kopuła maski z poziomą styczną na osi, maska zwęża się ku przodowi (0,40→0,60
  three-box, 0,42→0,62 Medicar), profil pełny już od zderzaka (fade tylko przy podszybiu).
  Cop Car: **bez płetw** (`fins=False` dla `style=="police"`), **bez chromowanych sztab na masce** (dwie
  `add_deck_plate` — refleksy sztuki). Medicar: `bonnet_top` 0.55 → **0.61** (vehicle_types.py + spec 034).

### Po recenzji zewnętrznej — co zostało (stan po t833)

Zrobione w t831: §1.2 „daszek" (kopuła pokryw), §2 i §3 przód lat 40./50. (anatomia, zwężenie maski, brak fade na
nosie), §2.5 Cop Car (płetwy, chromowane sztaby), §3C Medicar `bonnet_top`, detalika na kopule (pady dachu,
wipery, włazy APC).
Zrobione w t833: **R5** (patrz niżej).

Zostało (kolejność wg wartości):
- **R1 — kopułowe zamknięcie końców loftu** (§1.1, §3B rounded_cap): zamiast płaskiego wachlarza `cap=True`
  2–3 pierścienie domykające `smooth=True`. **Próba w t833 — cofnięta, z pomiarem**: pierścienie *wpuszczone*
  (`CAP_RIM` 0.98/0.955, 4 mm) dały **801 `car_chrome/car_paint` + 245 `car_lamp/car_paint` + 188
  `car_bumper/car_paint`** (car_001: 151 par vs 0; car_012: 766 par) — detale na płaszczyźnie końca (zderzaki,
  tarcze, grille, lampy) stoją na obrysie sekcji końcowej i pierścienie kurczące obrys wchodzą w nie. Najpierw
  trzeba przesadzić te detale na powierzchnię kopuły (jak pady dachu w t831), dopiero potem pierścienie.
  Wersja „na zewnątrz" (§3B, Δz −0,008/−0,013) dodatkowo wychodzi poza stopę i wpada w `fit_sprite_bounds`.
- **R2 — tub + greenhouse w jeden loft wielostrefowy** (§1.3): wspólna pętla pasa/podszybia zamiast dwóch
  przecinających się lofty (T-junctions na słupkach A/C).
- **R3 — szyby i szwy drzwi wpuszczone** (§1.4): szyby inset 1,5 mm zamiast +2,2 mm, `add_door_seams` jako rowek
  V −1,5 mm zamiast paska +3,0 mm; `box()` z bevelem 2 mm (zderzaki, klamki, grille), płetwy jako wybrzuszenie
  przekroju zamiast `tri/quad`.
- **R4 — profil bez kwantyzacji piksela — ZROBIONE w t860** (część „adaptacyjne próbkowanie" zostaje otwarta):
  `row_half_widths` i `sample_rows` czytają szerokość z **pokrycia alfą** kolumn tuż pod sylwetką (`row_half`,
  `SpriteParts.alpha`) — zygzak (średnia |druga różnica|) floty **0.00384 → 0.00290 (−24 %)**, max przesunięcie
  6,8 mm; specy: tylko `station_half_widths_px` + `row_half_widths_px`; 83 modele: carcheck 83/0 (plan 0.9571 →
  0.9574), `--intersect` 44 → **30** (17: 16→8, 30: 14→8), `--overlaps` 373, `--slivers` 20 501, flota **546 640**
  tri (−6 719). `modelsheet.plan_iou` (raster vs maska alpha≥128) 0.9712 → 0.9704 — objaśnione w dzienniku (maska
  to przecięcie 50 %, a suma pokrycia to krawędź pola). Zostaje: adaptacyjne próbkowanie krzywizną zamiast RDP.
- **R5 — zrobione w t833**: `weld_body` przez `bmesh.ops.remove_doubles` per materiał (znika siatka haszująca
  `round(v.co * 1/dist)`, która gubiła pary na granicy komórek); nowa `unify_paint_normals(me)` — normalne lakieru
  i drzwi lakierowanych (`car_paint` + `car_paint_door_N` + tylne liście) liczone razem w grupie pętli w tym
  samym punkcie (union-find po kącie 40°) i zapisane przez `normals_split_custom_set` w NORMAL. Na car_001 szew:
  23 pary z normalną identyczną + 8 prawdziwych załamań (kąt > 40°), „pomiędzy" 0 (przed: 18 + 6).
  Flota: 16 951 pętli ustawionych na 83 autach. **Zostaje** z §4: pełne liczenie normalnych z kopii powłoki
  lakieru `normals_split_custom_set_from_vertices` (dziś tylko klastrowanie po kącie na styku).
- **R6 — `fit_sprite_bounds` bez post-deformacji** (cofnąć stacje nosa/ogona o zderzak). **Pomiar w t833**
  (sonda bez `fit`, 83 auta): przekroczenie stopy w osi Z — przód **3,30 cm** średnio (mediana 3,13), tył
  **2,19 cm**; w X tylko 0,51 cm. Kto wychodzi (liczba aut, > 1 cm): `car_lamp` 79, `car_lamp_rear` 74,
  `car_bumper` 73, `car_trim` 60 (z czego pociągi 5,5 cm — sprzęgi), `car_chrome` 38. Skutek dzisiejszy: strefa
  8 % (4 cm) ściskana ~2× (`fit_sy` 0.48–0.56 na wszystkich autach). Krok: przesadzić te cztery klasy detali
  o ich własne wysunięcie (liczony per detal, nie per auto) i dopiero włączyć `keep_z = 1.0`; wtedy `fit` znika.
  **Próba w t840 (post-process, cofnięta)**: (a) cała strefa `keep_z` poszerzona z `kmin=0.75` (lim dobierany tak,
  by ściskać najwyżej 25 %) — lampy **głębsze o 18 %** (z-depth/height 0,396 → 0,468, 430 wysp), ale plan średnio
  0.9572 → 0.9557, Medicar 34 **0.9233 → 0.8980 (flagowany)** — przesuwa się sylwetka kadłuba; (b) strefa miękka
  **tylko dla detali** (`car_lamp/lamp_rear/bumper/chrome`) a kadłub po staremu — plan wraca do 0.9572, ale detale
  ściskane inaczej niż kadłub **cięły lakier**: `--intersect` 58 → **kilka tysięcy** par (car_000 363, 004 677,
  023 836). Wniosek: R6 to nie zmiana `fit`, tylko przesadzenie detali na styk stopy przy budowie (i wtedy
  `keep_z = 1.0`).
  **Próby w t867 (obie odrzucone, wpis w dzienniku)**: (A) „sztywny koniec" — rampa Z o nachyleniu ≥ 0.5, a
  wszystko za płaszczyzną końca przesuwane sztywno o `p`: detale odzyskują głębokość (grill 12.9 → 24.8 mm, domek
  lampy 8.1 → 15.7 mm), `--slivers` 20 493 → 20 220, ale czapka kadłuba (wiersz 0 sztuki) wjeżdża na pierwszą
  stację: **45/83 aut traci > 5 mm półszerokości** tam (78: 174 → 125 wobec 173 sztuki), plan 0.9574 → 0.9564;
  (B) klamrowanie osi koła (`|z_axle| ≤ half − WHEEL_RADIUS`): koło 45 okrąglejsze 0.598 → 0.823, ale plan
  45: 0.9723 → 0.9580, 7: 0.9694 → 0.9509. **Zostaje:** detale końca budowane do szerokości sylwetki na swoich
  wierszach (zderzak 78: 0.667 szerokości ciała wobec 0.92 sylwetki na wierszu 3.7) albo kadłub kończony otwarty
  z twarzą końca z samych detali — wtedy dopiero `keep_z = 1.0`.
- **R7 — `hood_catwalk` dla dwukolorowych masek — ZMIERZONE w t871, bez zmian (sztuka nie rysuje catwalku na
  tych 12 autach).** Pomiar (atlas, 12 pontoonów/finned bez `hood_shape`: 12, 14, 28, 29, 35, 39, 56, 62, 74,
  75, 77, 84): profil jasności (24 koszyki po |u|, wiersze 6 %..30 %) nie ma ani rowka, ani stopnia — najlepszy
  lokalny dołek ma głębokość **0,10–0,49** (mediana ~0,22; auta z catwalkiem mają 0,26–0,56) i skacze po
  pozycji **u 0,19–0,77**; krawędź koloru (|Δlum| + 0,08·|Δ(R/G)|, 24 koszyki) daje siłę **0,01–0,34** i
  rozjazd przód/skrzydło (14: 0,667/0,833, 28: 0,500/0,667, 29: 0,583/0,542). Ten sam detektor na 9 autach
  z **zmierzonym** catwalkiem trafia 0,21–0,71 przy zmierzonym 0,36–0,51 — nie da się mu ufać. Zostaje
  dotychczasowy spadek (`hull_scale` 0,38 → 0,84). Warunek powrotu: nowy sygnał z atlasu (np. krawędź z
  pełnego RGB zamiast jasności), nie strojenie progów.
- **R8 — `nose_warp_z`** (cofnięcie błotników w Z: `loft(warp_z=…)` wyłącza cięcie łuków, trzeba to rozdzielić).
- **R9 — `parts.details` filtr refleksów — ZROBIONE w t863.** Pomiar na 83 sprite'ach (605 przyjętych detali):
  dla każdej plamy `gr` = średni gradient jasności na 1-px obwodzie, `peak` = najjaśniejszy piksel plamy minus
  mediana pierścienia 2–3 px, `span` = kontrast lakieru (p92 − mediana jasności `paint_mask`, min 0.04).
  Rozkład `gr/span`: ozdoby p50 1.02 (p10 0.46), wloty p50 0.67. Dwa filtry w `carparts.py`:
  `DETAIL_DIFFUSE_GRADIENT = 0.25` (obwód miększy niż 25 % kontrastu lakieru = odblask, nie detal) i
  `DETAIL_ORNAMENT_PEAK = 0.0` (ozdoba, której najjaśniejszy piksel nie przebija lakieru 2–3 px dookoła =
  cień/osprzęt, nie chrom). Zniknęło 17 ozdób i 18 wlotów z 278/330: Box Car 6 dach 231 px i bagażnik 197 px
  (panele wozu — stały na nich chromowane płyty), Tanker 55 dach 16 px (0.05), hot dogi 23/24/25/85/26 dach
  (peak −0.044), Ice Cream 27 dach 13 px (0.34), pociąg 60 dach 259 px, Truck Cab 63 bagażnik 26 px (opona,
  peak −0.216), Meteor 48 lampy 14 px (peak −0.148), 67/68 maska 6 px (peak −0.276), 2/8/33/56/66 drobne.
  **Próg 0.25 jest celowo konserwatywny:** przy 0.5 wypadały prawdziwe rzeczy — pody lightbara SWAT 52
  (`gr/span` 0.27–0.34), grot hot-rodu 50 (0.29), rzeźba lodów 27 (0.36); Tanker 55 środek 444 px (0.26) i
  pociąg 60 dach (0.29) też zostają. Specy: 19 plików (17 z innymi `details`, 2 z podmianą równej powierzchni),
  `parts.classes`/`parts.panels` ruszają się tylko na odrzuconych pikselach. Modele: **3** (006, 055, 078 —
  pozostałe 16 ma tylko wloty, a te nie budują geometrii; 078 przez `panels.glass` 0.455 → 0.453).
  Bramka: carcheck **83 / 0**, plan średnio **0.9574** (bez zmian — IoU sylwetki nie widzi płyt), `--intersect`
  **30** (3 auta, bez zmian), `--overlaps` **373**, `--slivers` 20 501 → **20 493**, `--doubles` **0**,
  `test_build_car` 39 ok + `non-manifold 12` (car_001, sprzed t863). Flota 546 640 → **546 584 tri** (−56),
  450 747 → **450 647 vert**; arkusz 006 bez chromowanych płyt na dachu i skrzyni.
- **R10 — ZROBIONE w t840** (car_040, 6 par `car_glass/car_paint`): przyczyna — ekran trzyboxowy czytał ścianę
  kabiny na *niezwichrowanym* z wiersza (`follow=False`), a wiersz szyby ląduje po `windscreen_warp` o 2–3 cm
  dalej, gdzie pierścień kabiny ma już wyższą wysokość (rake) — dolne narożniki szyby siedziały 3 mm pod kopułą
  podszybia. Fix: `follow=True` w `screen_panel` (three-box) **plus** ten sam odczyt w `add_wipers`
  (`screen_pt` czyta ścianę pod `zz + warp`). Efekt: 040 `--intersect` 10 → **4** (tylko pary drzwi — bazowe),
  049/062/046 czysto. Koszt (zmierzone): `--overlaps` 357 → **367** (047 +7, 040 +2, 053 +1 — wszystkie
  `car_glass`, dolne wiersze szyby pokrywają się koplanarnie), `--slivers` 20 737 → **20 754** (+17).
  Zmieniło się 24 modele (te z mierzonym `windscreen_bow`).
  Próby w t833 (odrzucone): `floor` w `add_screen_glass_panel` (podnoszenie dolnych wierszy szyby do
  `tub_mesh_lid_y`) dało 28/43/76/68/24 par na 031/039/042/070/082; głębsza podstawa kabiny (`-0,022`) —
  040 6 → 8 par plus 7/9 par `car_paint/car_trim` na 049/062.

**Nie ruszać bez nowego pomiaru** (sprawdzone w t827): dalsze bloby `parts.details` ponad obecne 1–2/auto — to
refleksy sztuki (chrom tnący lakier: 24/10/10 par na 060/067/068); lusterka z `parts.mirrors` 1:1 (szerokości do
1.0 to pas, a `z` wpada w klin szyby).

### Bramka jakości (komendy)

```sh
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- \
    tools/specs/cars/car_spec_NNN.json assets/models/cars/car_NNN.glb
python3 tools/audit/carcheck.py
python3 tools/audit/audit_car_models.py --doors | --intersect | --overlaps | --slivers | --doubles
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py
python3 tools/models/modelsheet.py --models assets/models/cars --out <dir> --only car_NNN --doors --plan --size N
```

### Kolejność

P1 (relief) → P2 (klocki → siatka) → P3 (wnętrza) → P4 (drzwi na masce 26/85) → P6 (łuk szyby reszta) →
P5/P7 (drobne) → P8 (item 6, 25, 26). Po t974 dochodzi **P9 — H83** (plan w
[models-kb/13-hero-car-pipeline.md](models-kb/13-hero-car-pipeline.md) §5): G1 → G2 → G3 → G4 → G5 → G6 → G7 → G8 → G9,
potem partie B1–B5; każdy krok osobnym obrotem z całą bramką. Po każdej zmianie: cała bramka + przebudowa 83 modeli + wpis w dzienniku.

## Dziennik (pełne sekcje od t831)

### Turn 831 — the external review acted on: lid domes, the 1940s/50s front, Cop Car and Medicar

The external code review (the 10-file dump of t828) named five things that make the models read as Quake brushes:
flat lid chords with a ridge along the axis, an inverted 40s/50s front (fenders above the bonnet), Cop Car fins and
chrome bonnet bars, details/glass/seams built as proud stickers, and the RDP/fit deformations. This turn did the
first two and the Cop Car/Medicar front; the rest is listed in the plan as R1–R10.

**Lid dome.** `rounded_section` and `greenhouse_section` now place `LID_STEP_FRACTIONS` = (0.75, 0.50, 0.25) points
across the lid between its edge and the centre line, on the crown's own parabola (three chords a side instead of
one, so the roof, bonnet and boot are domes, not two flat planes with a ridge). New `Section(list)` carries
`lid_edge` — the index of the point where the wall turns into the lid — through the section and through
`wall_polyline`; `add_screen_glass_panel`'s `edge_of` reads it instead of `pts[-2]` (which is now an intermediate
lid point).

**Everything that rests on the lid follows the dome.** `lid_y_from_section` / `loft_lid_y` read the lid off the
loft's own rings (the built chords, not a crown formula); `tub_mesh_lid_y` uses them. `tub_dome_y(x, z)` in
build_threebox gives the dome height at x; the cabin stations (`cabin_station`) and the canopy tail stations
(teardrop `canopy_station`, bubble and tapered `tail_station`) take their bottom from the dome at their own half
width — the dome had risen through the cabin base behind the arched windscreen (Hachura 49, Trance-Am 62), the
Maurice 40's screen and the Stinger 46's bubble tail. `add_roof_pad` samples 10 columns and stands 0,8 mm above the
roof (straight pad chords over a domed roof let the paint through — the Cop Car lightbar), `add_wipers` keeps a
vertical floor under the blade lift (glass/trim on 49 and 62), the APC's two deck hatches became `add_roof_pad`
pads following the lid (`loft_lid_y`, sampled at the loft's own stations).

**The 1940s/50s front (Cop Car 12, Medicar 34).** `wing_top_section` is rewritten to the review's anatomy: the
fender crest sits `crest` **below** the bonnet's centre line (measured on the Cop Car at z = −0.34: bonnet 0.233,
fender crest 0.208 — before the change the crest was 0.257 against the bonnet's 0.237, the trough the review
described), then the inner wall down to the catwalk valley at `x_edge_frac`, the bonnet cheek and a two-point dome
back to the centre with a level tangent. The bonnet narrows towards the grille: `wing_x_at(z)` 0.40 → 0.60 of the
half width on the Cop Car, 0.42 → 0.62 on the Medicar, and the wing profile is full strength from the bumper back
(`wing_k` fades only at the cowl) — the old fade zeroed the wings exactly at the nose. Cop Car: no tail fins
(`params["fins"] = False` for `style == "police"`; the flat tri/quad fins read as blades on the rounded boot) and
the two chrome bonnet ribs (`add_deck_plate`) are gone — they were the art's highlights, and as 10 mm plates they
cut the dome. Medicar: `bonnet_top` 0.55 → 0.61 (vehicle_types.py + the spec's own profile) so the cream bonnet
stands above the red fenders.

**Numbers.** All 83 rebuilt. Fleet 450 790 → **553 711 triangles**, 401 317 → **458 902 vertices** (+22,8 % /
+14,4 %). `carcheck.py` **83 / 0** (plan mean 0.9572 unchanged, min 0.9047, max 0.9886); `--doors` clean;
overhang 0/83; `--doubles` 0; `--overlaps` 357 (same); `--intersect` **58 pairs on 4 cars** (17: 16 paint/trim,
22: 16, 30: 16 — the baseline ones; 40: 10 = the 4 door pairs + 6 new `car_glass/car_paint` at the Maurice's
cowl — the one new pair set, left as R10); `--slivers` 20 248 → 20 630. `test_build_car.py`: its one `FAILED`
(non-manifold 12 on car 001) is identical on the pre-turn builder (verified with the HEAD copy of build_car.py).
Car 012: 6240 → 7640 tris; 34: 6847 → 7945 tris.



### Turn 833 — R5 from the review: a real weld and one normal across the paint/door seam

This turn took the review's §4 point (`weld_body` hash grid + normals through the door materials) and measured the
two other review items that need numbers before they can be done (R1 rounded caps, R6 footprint fit).

**`weld_body` → `bmesh.ops.remove_doubles` per material.** The old hash grid keyed on
`round(v.co * 1/dist)`; two vertices 1e-9 apart either side of a cell boundary landed in different cells and stayed
apart. Now the vertices whose faces are all one material go through `remove_doubles(dist=1e-5)` per material (a
vertex shared by two materials is still left alone). Fleet: 94 228 welded vertices (unchanged count — the grid was
mostly right, the boundary pairs are what it missed); 83 models rebuilt.

**`unify_paint_normals(me)`.** glTF splits the mesh per material, so a closed door (`car_paint_door_N`) has its own
vertices along the very edge the body's paint has, and each side averaged only its own faces — a shading crease ran
along every door seam. After `set_sharp_from_angle(40°)` the builder now groups the paint-family loops
(`car_paint`, the four `car_paint_door_N`, the rear door leaves) that sit at one point, clusters them by angle
(union-find, 40°) and gives every loop of a cluster the cluster's average normal, written through
`normals_split_custom_set` into NORMAL. Measured on car_001: the seam now has 23 pairs with an identical normal and
8 genuine creases (angle > 40°, the belt shoulder and the door's bottom edge), 0 pairs "in between" (before: 18
identical, 6 in between, 8 creases). 16 951 loops set over the 83 cars.

**R1 tried and reverted (with numbers).** A recessed rim (`CAP_RIM` 0.98/0.955, 4 mm deep) on the loft's end caps
turned the nose/tail walls in — and cut into every detail that stands on the end plane: 801 `car_chrome/car_paint`,
245 `car_lamp/car_paint`, 188 `car_bumper/car_paint` pairs (car_001 went 0 → 151, car_012 → 766). Those details
would have to be re-seated onto the dome first (as the roof pads were in t831). Documented in the plan under R1.

**R6 measured (probe without the fit, 83 cars).** The end overshoot beyond the sprite footprint: front mean
**3.30 cm** (median 3.13), rear mean **2.19 cm**, x only 0.51 cm. Who overshoots (> 1 cm, cars): `car_lamp` 79,
`car_lamp_rear` 74, `car_bumper` 73, `car_trim` 60 (trains 5.5 cm, the couplings), `car_chrome` 38. That is why
`fit_sprite_bounds` squeezes the outer 8 % (4 cm) of every car by ~2× (`fit_sy` 0.48–0.56): re-seating those four
detail classes by their own protrusion is the step that lets the fit be switched off (plan R6).

**R10 (car_040, 6 `car_glass/car_paint` pairs).** Tried lifting the screen's bottom rows to the body lid
(`floor=` in `add_screen_glass_panel`) — rejected: 28/43/76/68/24 pairs on 031/039/042/070/082; a deeper cabin
base (-0.022) made 040 6 → 8 plus paint/trim on 049/062. Reverted; stays open in the plan.

**Numbers (all 83 rebuilt).** 553 710 triangles, 458 855 vertices (was 553 711 / 458 902 — the weld pass removed 47
vertices), `carcheck.py` **83 / 0** (plan mean 0.9572), `--doors` clean, overhang 0/83, `--doubles` 0, `--overlaps`
357, `--intersect` 58 pairs on 4 cars (17: 16, 22: 16, 30: 16, 40: 10 — unchanged from t831), `--slivers` 20 629,
`test_build_car.py` 39 ok + the one pre-existing non-manifold `FAILED` (12, identical on HEAD).



### Turn 836 — P3: the dark inside behind the tractors' doors and the Tank's hatches

The plan's P3 ("pusty środek"): the three-box, one-box, cab-box and beetle bodies all carried a `door_interior`
shell; `build_tractor` (63 Truck Cab, 64 Truck Cab SX) and `build_tank` (54) did not — through an open door the
closed hull's culled backfaces let the view go straight through the truck.

**build_tractor.** After the cab loft: `door_interior` over the side doors' spans, from `cab_bottom + 6 %` of the
belt rise up to `min(belt, cab top - 0.020)`, `half_at=cab_half_at`, floor on `loft_bottom_at(cab_used, z)`, with
the cab's own ring z's as `breaks`. The sheet's `--doors` view of 63 now shows the dark inside where it showed
through before (4 360 changed pixels in the 12-view sheet; the chrome fuel tank still covers the lower half of the
doorway). 63: 11 663 → 11 739 triangles, 64: 11 779 → 11 855.

**build_tank.** The Tank's two `hatch` doorways are cut in the hull's own flank; the hull got `hull_sections` and a
`door_interior` shell from `door_y0` to `0.88 * car_height`, walls following `loft_surface_half(hull_used,
hull_sections, z, y)` (a plain vertical wall cut the rounded hull: 78 `car_paint/car_trim` pairs without it), floor
on the hull's own bottom, breaks on the hull's rings. 54: 5 258 → 5 326 triangles.

**Landed in:** commit `4b97059d6` (t835, the concurrent water commit) — the other session's `git add` took the car
models, `build_car.py` and these docs into its commit at the same moment; the separate t836 commit was dropped to
keep the history clean and the t835 commit already carries the work (this file and STATUS-3D.md name it Turn 836).

**Numbers.** All 83 rebuilt. Fleet 553 710 → **553 930 triangles**, 458 855 → **459 111 vertices**. `carcheck.py`
83 / 0 (plan mean 0.9572), `--doors` clean, overhang 0/83, `--doubles` 0, `--overlaps` 357, `--intersect` 58 pairs
on 4 cars (unchanged: 17, 22, 30, 40), `--slivers` 20 629 → **20 737** (+108, all `car_trim`: the shell's wide thin
floor/ceiling quads — the same kind of quad the other bodies' interiors already contribute).



### Turn 840 — R10 fixed: the three-box windscreen reads the warped wall (and the wipers follow)

The last open intersection of the review list (R10, car_040 Maurice: 6 `car_glass/car_paint` pairs).

**Cause.** The three-box screen panel (`screen_panel` in build_threebox) called `add_screen_glass_panel` with
`follow=False`: its vertices took the wall height at the row's *unwarped* z and then were shifted in z by
`windscreen_warp` (the measured bow). In world space those rows land a couple of centimetres further back, where the
cabin's rings already stand higher on the rake — so the glass's bottom corners sat ~3 mm *under* the cowl dome.
Measured on 040: the paint triangle (0.127..0.143, y 0.2503..0.2516, z -0.081..-0.064) against the pane's lifted
vertex (0.1116, 0.2523, -0.0903) sitting on the loft's own surface point.

**Fix.** `follow=True` for the three-box screen panel (the pane reads `wall_polyline` at the warped z, as the
cab-box and tractor screens already did) **and** the same reading in `add_wipers`: `screen_pt` now evaluates the
blade's surface at `zz + warp(xx, zz)` - without that the blades stayed on the old wall and cut the raised pane
(48/50/60 `car_glass/car_trim` pairs on 040/049/062 measured in between).

**Measured, 24 models rebuilt (the ones with a measured `windscreen_bow`).** `--intersect` 58 -> **52 pairs on 4
cars** (17: 16, 22: 16, 30: 16, 40: **4** = only its door pairs); 046/049/062 clean; `carcheck.py` 83 / 0 (plan mean
0.9572, min 0.9047, max 0.9886 - unchanged); `--doors` clean; overhang 0/83; footprint 0/83; `--doubles` 0;
`--overlaps` 357 -> **367** (047 +7, 040 +2, 053 +1, all `car_glass` - the pane's bottom rows lie coplanar with each
other) and `--slivers` 20 737 -> **20 754** (+17; 047 +14, 040 +7). Fleet 553 930 triangles / 459 081 vertices.

**R6 also measured, not kept** (see the plan): widening the fit band to cap the press at 25 % made the lamps 18 %
deeper in z (0.396 -> 0.468) but dropped the plan mean to 0.9557 and flagged the Medicar (0.9233 -> 0.8980);
applying that band to the end-detail materials only kept the plan but broke intersections (thousands of pairs:
car_000 363, 004 677, 023 836). The fit cannot be fixed in the post-process - the end details must be placed flush
at build time.



### Turn 841 — P7(b): a second 1-2-1 pass over the interior width stations

The smallest open item of the plan list: the flank station dither (1-2 art pixels between neighbouring rings — a
15-degree fold down the whole side). Turn 819 added one gentle 1-2-1 pass for every kind outside the box/pickup/
rail/tank/wreck sets; this turn runs that pass twice (`for _pass in range(2)`), which halves the remaining Nyquist
dither again (0.5 -> 0.25 of the raw amplitude).

**Measured, all 83 rebuilt.** `carcheck.py` **83 / 0**, plan mean 0.9572 -> **0.9570** (min 0.9047 SWAT Van 52,
max 0.9886 Train 59); `--intersect` 52 -> **44 pairs on 3 cars** (17: 16, 22: 14, 30: 14 — the door pairs of 22/30
drop from 8+8 to 7+7 and **car_040 loses its last 4 door pairs: 0**), `--overlaps` 367 (unchanged), `--slivers`
20 754 -> **20 551** (-203), `--doubles` 0, overhang 0/83. Fleet 553 930 -> **553 078 triangles**, 459 081 ->
**458 612 vertices** (the smoother width profile lets `simplify_profile`/`dense_z` keep fewer rings: -852 / -469).


### Turn 845 — the cabin band re-read off the sprite where the game's table puts it off the doorways (Stretch Limousine 32)

After t842 (P5) the user looked at the rebuilt Stretch Limousine and wrote that **everything is shifted** along the
length, the doors do not match the sprite. P5 was a clamp in the builder (the band's rear edge pushed out to the
rear door's z1); it moved the rear window but left the whole band where the game's car table put it. The measurement
is where the bug is: the band was **not measured from the art at all**.

**What was wrong (measured on the sprite, `car_027_p2_r0`, 60×112 raw / 64×222 art).** The scheduler's chroma test
(`_measured_windows`) fails on this sprite — roof, bonnet and boot are the same cream, the glass is neutral dark —
so `_reconcile_cabin` fell back on the game's car table: `front_window` 29 / `rear_window` −32 → rows 53..175. The
art draws the cabin at **66..193**: the windscreen's dark dip with its bluish highlight 66..76 (centre-line
brightness dips 0.52 → 0.23 at rows 69..70), the bright roof 77..189, the rear window's dip 190..192 and the boot
from 193. Twelve art rows = **9.4 cm** at the front, 18 rows = **14 cm** at the rear, the roof band 60..167
(0.46 m of length… 1.08 m) sitting 15.6 cm ahead of the art's roof 77..189. The doors were right (they come from
the opening frames, `door_art` rows 57..70 / 19..34 → z −0.242..−0.023 and 0.320..0.555, the art's painted side
windows), which is exactly why the car read as "doors in the wrong place": the *cabin* (roof, both screens) was
north of them by 10-14 cm and `door_window_bounds` clipped the rear pane to the wrong band (0.352..0.494 instead of
the pane inside the leaf).

**The fix — a measurement, not a clamp.** `spritescan.SpriteParts._band_from_profile` (with `_band_off_doors`):
- `cars.py` now hands `SpriteParts` the measured **side doorways** in art rows (`door_rows`, from `doors.json`:
  the front-most and rear-most doorway edge, `(h - 1 - row) * art_h / h`).
- `_band_off_doors` gates it: only a band whose **both** screens are synthetic (the art gave none of the rows) and
  that **contradicts the doorways** — a front doorway ahead of the band's windscreen by more than 3.5 % of the body,
  or a rear doorway behind the band's rear window (the measured fleet's own worst cases: the Beamer −3.5 %, the
  Dementia Limousine +5.1 %; the rear window of every measured car ends at least 7 % behind its rear doorway).
- `_band_from_profile` then reads the art's centre-line profile (`_centre_profile`): the windscreen is the darkest
  row just ahead of the front doorway (window 14 % before to 3 % behind it, and it has to be a dip against the roof's
  own brightness, < 0.72 of it), its front edge the highlight peak before the dip, its rear edge where the profile
  reaches the roof; the rear window the first stretch behind the roof under the same threshold, its rear edge where
  the profile climbs back to the tail's own brightness. Accepted only when the band it read still holds the doorways
  (rake margins −4..16 % at the front, 0..30 % at the rear) and the roof is at least 10 % of the body long.
- On the 83 only **car 32** passes both gates (the vans, trucks, pickups, the train and the Hot Dog dummies that also
  contradict their doorways are rejected by the margin checks — their cabinets are not a saloon's roof band).
- `vehicle_types.SPLIT_SCREENS[32] = False`: on the new rows the row-by-row post test read the
  glass's own bluish centre highlight (0.38/0.39/0.50) as a centre post; the bonnet's chrome stripe is warm
  (0.60/0.56/0.49) and does not reach the band.
- `build_car.py` is back at its pre-t842 state (the P5 clamp removed — the band comes right from the spec).

**Result (car 032 rebuilt, the other 82 specs are byte-identical and were not rebuilt).** Spec: windscreen
53..59 → **66..76**, roof 60..167 → **77..189**, rear window 168..175 → **190..192**; `windscreen_bow` now measured
(3.5 px over a 10.25 px half width — the art's arched screen), `hood_shape` present (inert on a `finned_50s` body:
the pontoon hull only reads it on `pontoon_40s`/`fastback`/`tapered`), `parts.panels.roof` 0.271..0.756 → 0.348..0.855.
Model glass z (glb, material `car_glass`): windscreen base **−0.351** (was −0.453), rear window base **+0.634** (was
0.500): the two screens now sit on the sprite's rows 66 and 192, and the roof over 77..189. Rear door pane is no
longer clipped: 0.352..0.531 inside the leaf 0.320..0.555. Top view of the plain sheet: the cabin band at 30 %..86 %
of the length, the sprite's roof rows 77..189 = 35 %..85 %.
`carcheck.py` **83 / 0** (plan mean 0.9570, min 0.9047, max 0.9886 — all unchanged; car 032 plan 0.9693,
door_span 0.0118), `--doors` clean, overhang 0/83, `--intersect` **44 pairs on 3 cars** (unchanged: 17: 16,
22: 14, 30: 14), `--overlaps` 367 (unchanged), `--doubles` 0, `--slivers` **20 553** (car 032 278 → 268; the tree's
other 82 models were not rebuilt, so the whole fleet delta is car 032's −10). Car 032: 6 332 → **6 366
triangles**, 5 458 → 5 442 vertices; fleet 553 078 → **553 112** / 458 612 → **458 596**.

**Still open (the same class, not touched):** the cars whose **table** band is off their measured doorways but whose
kind/shape the profile reading refuses (the list to work through, `mf`/`mr` = door-to-band margins as % of the art
height): **4** G4 Bank Van mf −10.8, **34** Medicar mf −6.8, **26** Hot Dog Dummy 3 mf −56.7 (P4), **85** Hot Dog
Dummy 4 mf −17.9 (P4), **59** Train −10.2/−10.2, **36** Schmidt mr −8.6 (hypercar), **22/30** Land Roamer mf
−3.2, and the thin rear margins **21** Garbage Truck mr 3.5, **41** Pickup 4.7, **63** Truck Cab 5.6, **69** U-Jerk
Truck 3.6, **28** Dementia Limousine 5.1. Each needs its own body model of the band (a van's cab is the front
door's own band, a pickup's tail is a bed), not the saloon rule.

### Turn 848 — P4: the hot dog dummies' cabin band is the sprite's band (one picture, one band), and carcheck flags a doorway outside the band

The plan's P4: 24 doors leave the measured cabin band and only two cars do it by more than 3 cm — **26 Hot Dog
Dummy 3** and **85 Hot Dog Dummy 4**, whose doors sit **over the bonnet**.

**P4 — the cause.** Both draw **sprite 20** — the Hot Dog Van (23/24/25) picture at 44×86 — scaled by their own table
entry (26: 30×58, 85: 46×81). The band was **table-placed** (`_reconcile_cabin` fell back on `front_window` /
`rear_window`, the art's hue test sees no glass on a hot dog) and those offsets are **not proportional** to the
drawing: 26 read windscreen 59..62, roof 63..120, rear window 121..125 — right across the hot dog — and 85
52..56 / 57..135 / 136..141. The doorways are measured from the sprite's own opening frames and are physical: art
rows 30..54 (17..31 % of the length), i.e. the cab at the front. So the doors landed **ahead of the band**, on the
bonnet.

**The fix — a sprite is one drawing.** `cars.shared_cabin_bands(table, sprites)`: for every sprite index more than
one car draws, the **largest car** on it (the full-size drawing — 23 Hot Dog Van at 44×86) reads the band as usual
and every other car on that sprite gets the same rows (`SpriteParts(cabin_rows=...)`, which replaces `measured`
right after `_reconcile_cabin` and lets posts, glass bands and everything downstream follow). Of the 83 specs
**only 26 and 85 changed** (all others byte-identical): 26 → windscreen **28..35**, roof **36..161**, rear window
**162..170** (the van's own band), 85 the same. The segmentation follows: 26 `parts.classes` roof 2 208 → 4 869,
hood 1 692 → 331, trunk 1 793 → **None**, glass 19 → **302**, door_left 1 380 → 2 860 — i.e. exactly the Hot Dog
Van's own reading of the same picture (roof 4 865, glass 302, door_left 2 863).

**The t845 door-row mapping was in the wrong frame** (found while re-reading the list). t845 converted the door
records' `row0/row1` with the car table's `size_px` height, but the records live in the **opening frames' canvas**
(`art_h` 114 against `size_px` 95 for car 34, 128 against 111 for the train). The doorway's own model-space z is
what `door_model_span` already wrote (`z0` front edge .. `z1` rear edge, the same `z = L/2 - t L` the builder's
`z_of_row` inverts), so `cars.py` now converts `z0/z1` straight into art rows:
`art_row = (z / L + 0.5) * art_h`. For car 32 both mappings agree (its door canvas is the sprite's own), so the
specs did not change; the fleet margins were re-tabulated with the right frame: **every swing doorway** sits 0..3.2 %
of the body behind the windscreen band's front (worst: the Land Roamers 0.032) and ends **inside** the rear window
band (worst 69 U-Jerk Truck at −1.8 %). With that, the only doorways outside a band left in the fleet are **36
Schmidt** (lift doors — roof plates, not side doorways) and **59 Train** (sliding cab doors spanning the cab).

**New guard in `carcheck.py`** (P4's "+ test w carcheck"): `door_band_off(spec)` — the worst `swing` side doorway as
a share of the body's length, `front` ahead of the windscreen band's front, `rear` behind the rear window band's
rear; flagged above **DOOR_BAND_FRONT 0.05** / **DOOR_BAND_REAR 0.025** as `door off band`. It fires on the specs
this turn fixes: 26 **0.169**, 85 **0.128**, and on the pre-t845 Stretch Limousine (rear **0.041**); today **83 / 0**.

**Numbers.** 26: 5 338 → **5 346** triangles, 4 833 → 4 894 verts; 85: 5 510 → **5 472**, 5 012 → 4 946; fleet
553 112 → **553 082 triangles**, 458 596 → **458 591 vertices**. `carcheck.py` **83 / 0** (mean 0.9570 → **0.9571**;
26 0.9338, 85 0.9325, 32 0.9693), `--intersect` **44 pairs on 3 cars** (unchanged), `--overlaps` **367**
(unchanged), `--doubles` **0**, `--slivers` 20 553 → **20 649** (26: 109 → 177, 85: 204 → 232 — the doors now sit on
the cab flank). Sheets: 26/85 show the van's split windscreen, the cab doors and a clean rear instead of the band
cutting across the hot dog.

### Turn 853 — P1: the art's own shading as geometry on the lid (a relief grid in the spec, the loft lifts by it)

The plan's P1 (chosen next in t827): the only per-pixel signal that covers **every** drawn feature at once is the
sprite's own shading, and until now the model only *painted* it (the plan UV) — nothing was geometry. This turn
reads it into a compact grid, writes it into the spec and has the body's lid follow it.

**The measurement — `spritescan.SpriteParts.relief_rows()`.** A 25 × 5 grid: the same rows
`station_half_widths_px` samples (evenly along the body, row 0 the front), 5 shares of the row's half width across
the lid (0, 0.25, 0.5, 0.75, 1). What it stores is the art's **high pass**: `lum − box_blur(lum, 4)` (radius 4 art
pixels, so the broad panel shading — which the builder's own crown already makes — cancels out and only what is
brighter or darker than its surroundings stays: a bonnet scoop, a rib, the shut lines, a trough, the hot dog on the
van's roof), divided by the paint's own contrast (median → p92), clipped to ±1, faded to 0 at the silhouette's edge
(the flank has to stay even), box-blurred once and averaged left/right. Measured: mean |value| 0.11–0.27 on the
sampled cars (Romero 0.12, Meteor 0.11, Cop Car 0.19, Hot Dog Van 0.27 — the hot dog saturates), p90 |value| 0.3–0.7.
`cars.py` writes it to every spec as `relief: {shares, values}`; the other 83 spec fields are byte-identical to
t848 (checked field by field on the whole fleet).

**The geometry — `LID_RELIEF = 0.006`** (build_car.py; metres of lift at a value of 1.0, so the median 0.1 is
0.6 mm and a hot dog rib ~5 mm), `lid_relief_sampler(spec, z_first, z_last)`: bilinear in z and across
(`share = |x| / half`); **faded to 0 in the first/last 5 % of the length** and full from 14 % / to 86 % (the nose's
grille, lamps and bumper stand on the body's own level, and the art's shading there is their own colour).
`rounded_section(..., lid_relief=None)` lifts the lid's three `LID_STEP_FRACTIONS` points and the centre vertex by
it, keeping each point at least 0.4 mm above the one outboard of it (a dipping relief may not fold the ring; with
`lid_relief=None` the section is byte-for-byte the old one). Wired to **build_threebox** (`tub_section_of`) and
**build_onebox** (`onebox_section_of`; the one-box body loft now always passes its own section builder, which is the
same `rounded_section` call the default one makes).

**Everything that rests on the lid had to follow it (three iterations, measured).** First pass: 301 intersection
pairs — **220 `car_chrome/car_paint`** (the lid rose through the measured ornaments) and 53 `car_paint/car_trim`
(16 → 53). Two fixes:
- `BODY.deck_surface` (the centre-line deck height an ornament's *bottom* is placed on) adds the centre-line lift
  (`lid_relief_centre(z)` = the sampler at x = 0) — both in the three-box default and in the pontoon branch;
- `add_measured_details`' ornament path now passes `surface_x = BODY.deck_surface_x or BODY.deck_top_at`: a measured
  ornament rests on the lid's **own mesh at its own x** row by row (`loft_lid_y`) instead of on the centre-line
  surface across its whole width (a 4 cm badge under the lid's relief off the centre line was cut by it).
That left 21 `car_paint/car_trim` on the Beamer (the grille at the very nose) and 4 on the Jagular XK — the end
taper above (5 %..14 % instead of 2 %..8 %) took both to 0.

**Numbers (all 83 rebuilt).** `carcheck.py` **83 / 0** (plan mean 0.9571, min 0.9047 SWAT Van, max 0.9886 Train —
all unchanged: the relief moves no vertex in x or z); `--intersect` **44 pairs on 3 cars** (17: 16 paint/trim, 22/30:
the door pairs — identical to t848); `--overlaps` 367 → **371** (+4); `--slivers` 20 649 → **20 642** (−7);
`--doubles` **0**; overhang 0/83; `test_build_car.py` 39 ok + the one pre-existing `non-manifold 12` on car_001.
Fleet 553 082 triangles / 458 619 vertices (tris unchanged — the relief only moves lid vertices; +28 verts from the
monotone clamp merging slightly differently). Car 023 hot dog: the roof now carries the sausage and the mustard
squiggle as geometry (dz ≤ 4 mm); car 011 Bus 170 lid verts moved; car 012 Cop Car 93 verts ≤ 4.2 mm; 047 Meteor
112 verts ≤ 2.0 mm.

**Scope — what does not take the relief yet.** Only the three-box tub and the one-box body lid are wired.
Measured 0 moved vertices on the cab-box (21 Garbage Truck), tractor, tank, trailer, beetle and the train's
join-shell loft (59) — they build their lids with their own sections/lofts; the same `lid_relief=` hook is what
they need next (the spec already carries the grid for them).

### Turn 853 — the authoring atlases are kept in `build/` (outside git)

The user: store the whole atlas in the project folder but not in the public repo. `build/` is already ignored
(`/build/` in `.gitignore`), so this checkout now keeps the working copy there: **`build/atlas-dump`** (222 MB, the
raw `REG2_3D_DUMPATLAS` dump: `atlas_car*.rgba/json`, `atlas_car_deltas.json`, …) and **`build/atlases`** (139 MB,
`tools/atlas/build_atlases.py` output: `car_body.json` + pages, `car_door.json`, …). Every measuring tool takes
`--atlases build/atlases` from now on (`tools/cars/cars.py`, `spritescan.py`, `modelsheet.py --atlases …`), and
`git status` stays clean. Documented in `docs-3d/REFERENCE-3D.md` (the commands to re-dump and rebuild them).

### Turn 857 — P1 continued: the cabin roof takes the relief too, and which other bodies were measured and refused

**The roof (the last part of the three-box that was still flat).** t853 lifted the tub's lid (bonnet, boot) and
the one-box body; the **cabin roof** — the greenhouse, the largest top surface a saloon has — stayed on
`greenhouse_section` without the relief. Now `greenhouse_section(..., lid_relief=None)` lifts its three
`LID_STEP_FRACTIONS` points and the centre vertex the same way `rounded_section` does (kept monotone: each point
at least 0.4 mm above the one outboard of it; with `lid_relief=None` the section is byte-for-byte the old one), and
`cabin_section_at` passes `lid_relief_at(station[0], station[1])`. Everything that rests on the roof follows by
itself: `BODY.roof_surface` is `cabin_wall_y` → `wall_polyline(greenhouse, cabin_section_of, z)`, which reads the
very sections the loft builds, so the roof ornaments (the Rumbler's two strips), the taxi sign and the roof pads
ride on the lifted roof.

**One detail had to be resampled.** First build: 10 `car_paint/car_trim` pairs on the **Cop Car (12)**, all at the
lightbar pad's outer columns (x ±0.11..0.13, y 0.355, z 0.166 / 0.225). `add_roof_pad` samples the pad's underside
at `columns=10` on `roof_y`; the roof's lid is a few chords (centre, 3 steps, rail) and the relief makes the lid
swing more in x, so between the pad's columns the roof rose through its underside. `columns=24` on the police pad
→ **0 pairs** (car 012's pad is 25 × 11 samples).

**Measured (all 83 rebuilt).** Roof vertices moved on **21 of 83** cars (the rest draw a flat, evenly shaded roof —
relief 0 there), 2 024 paint vertices moved, worst |Δy| **5.1 mm** (Meteor 047; Rumbler 057 2.7 mm — its roof
ribs). `carcheck.py` **83 / 0** (plan mean 0.9571, min 0.9047, max 0.9886 — unchanged: the relief moves no x/z);
`--intersect` **44 pairs on 3 cars** (17: 16, 22/30: the door pairs — the t853 baseline), `--overlaps` 371 →
**376** (+5), `--slivers` 20 642 → **20 608** (−34), `--doubles` **0**. Fleet 553 082 → **553 221 triangles**,
458 619 → **458 857 vertices** (the extra faces are the Cop Car pad's denser underside). Sheets 0 / 12 / 56 / 71:
smooth roofs, the lightbar, the taxi sign and the ribs sit on them.

**The other bodies measured and refused (same `lid_relief=` hook, no code kept).**
- **cab-box (7, 17, 21, 41, 58, 64), tractor (63, 64), tank (54)**: hooked (vertices moved 0.5..5.2 mm, 92..341 a
  car), gate `--intersect` 44 → **695 pairs**: Fire Truck **389** (218 `car_paint/car_trim` + 171
  `car_chrome/car_paint`, at the cab roof z −0.59 / y 0.55 and the cargo top), Tow Truck **118** (the boom),
  Tank **97** (57 `car_paint/car_paint_turret` + 40 `paint/trim`), Garbage Truck **32**, Pickup **15** (the bed
  ribs). Cause: those lids carry **modelled equipment at fixed heights** (ladder, turret, boom, hopper, bed ribs)
  that does not read the lid — the ornament path in t853 is the only detail path that follows `deck_top_at`. The
  relief can come back to those bodies once each equipment placement is seated on `BODY.deck_surface`/`loft_lid_y`.
  (Box Truck 007 and Truck Cab SX 064 alone were clean — no per-car switch was added.)
- **train shell loft (6, 59, 60)** via `section_of=onebox_section_of`: **0** intersections, 156..275 vertices moved
  ≤ 4 mm — but the art's transverse rib pattern aliases into the 25-row grid (row-to-row |Δ| up to **1.36** of the
  grid's centre column) and the sheet shows a visibly corrugated roof → refused.
- **beetle (8, 38) and trailer (55, 65, 66)**: those lofts use `dome_section` (an egg whose lid is 3 points:
  ±crown_half and centre), so it cannot sculpt a relief anyway, and the grid's centre column carries the art's broad
  bonnet highlight (Bug rows 1..6: +0.77..+0.99) which a 4-px high pass does not remove on a narrow dome → left as
  they are.

### Turn 858 — P2 (first slice): the taxis' roof sign and the SWAT Van's lightbar are rounded lights, not boxes; the box chamfer measured and refused

The plan's P2 (the review's "the models read as Quake brushes"): the parts built as `box()` — a plate, a lens, a
bar — read as raw cubes wherever they are big enough to see. This turn reshaped the two biggest of them on the
roof and measured the rest.

**The taxis' roof sign (51 Taxi Xpress, 56 Taxi).** It was `add_deck_plate(..., raise_top=0.020)` — a flat 20 mm
slab laid on the crown — and in the 3/4 views read as a plank. Now it stands like the roof light it is: a thin dark
foot that follows the roof's own curve (`add_roof_pad`, 3 mm, `z_rows=BODY.roof_zs`) and a rounded lens on it
(`add_roof_pod`: four shrinking rings, the same pod the Cop Car's lenses and the fire engine's beacons use). The
fallback (no measured sign) box also went from 32 mm to a 24 mm low light. 51: 6 974 → 6 986 tris, 56: 5 414 →
5 458.

**The SWAT Van's lightbar (52).** Four stacked boxes (mounting bar, two lens boxes, a chrome divider) became a
rounded bar: `add_roof_pad` mount on the roof crown (8 columns → lens pods before), a red and a blue
`add_roof_pod` lens, and a slim chrome `tube` between them. 52: 5 482 → 5 564 tris. (The Medicar has its own roof
furniture — beacons on chrome bases and a siren — and was already rounded, turn 789.)

**`box()` chamfer — measured and refused.** A 45° chamfer on every `box()` face (`BOX_BEVEL` 1.6 mm capped at 30 %
of the smallest half extent; 6 faces → 26: 24 shared points, six inset faces, 12 edge bevels, 8 corner tris) built
clean on 4 test cars and the fleet `--intersect` stayed 44 on 3 cars, and `--overlaps` even fell 376 → 331 (−45:
the coplanar faces of neighbouring plates) — but the cost is out of proportion: **+49 752 triangles** on the fleet
(553 221 → 602 973, +9 %) and `--slivers` 20 608 → **36 820** (+16 212: a bevel strip on a 6 mm plate is a
100 mm × 2 mm needle by the audit's own definition). Restricting the chamfer to blocks ≥ 14 mm thick left one box a
car chamfered (car_000 +32 tris, +24 slivers) — no visible gain. So the chamfer is **not** kept; the general "box →
mesh" work is per-part modelling (the two roof fittings above), not a blanket bevel.

**`add_door_seams` flush — also measured and refused (R3).** The seam ribbon ran 3.0 mm proud of the flank; sunk to
0.6 mm it cut the paint on **13 of the 83 cars** (240 pairs) and at 1.8 mm on 2 (car_017 25, car_041 8) — a
twisted loft quad's diagonal kink runs through the seam's 3.6 mm width faster than the ribbon's own chord. Left at
3.0 mm (the reasoning is in the function's docstring now).

**Numbers (3 of the 83 models changed — every other glb is byte-identical to t857).** `carcheck.py` **83 / 0**
(plan mean 0.9571, min 0.9047, max 0.9886 — unchanged); `--intersect` **44 pairs on 3 cars** (17: 16, 22/30: the
door pairs); `--overlaps` **376** (unchanged); `--slivers` **20 608** (unchanged); `--doubles` **0**. Fleet
553 221 → **553 359 triangles**, 458 857 → **458 969 vertices**. Sheets 51 / 56 / 52: the sign and the lightbar
read as lenses on mounts, the bodies otherwise unchanged.

### Turn 860 — R4: the silhouette's half width read off the sprite's own alpha coverage (sub-pixel), all 83 rebuilt

R4 of the external review: the outline the builder lofts from is quantized to whole art pixels. `row_half_widths`
used `(x_last − x_first + 1) × 0.5 × cell_x` — the outer *pixel edges* of the row's solid columns — so the half
width could only step 4 mm at a time and every angled flank came out as a 1-pixel staircase (the 1-2-1 station
passes of t819/t841 smoothed the noise but not the quantization).

**The measurement (`tools/cars/cars.py`).** New `row_half(mask_row, alpha_row, width_px, cell_x)`: the span is the
solid columns' width **plus the alpha coverage of the up-to-3 columns just outside them on each side** — the
antialiased ramp is the only sub-pixel the 64-px sprite carries (edge rows read e.g. …35, 196, 255 of 255), and the
sum of that coverage is the distance from the pixel grid edge to where the paint really stops. `sample_rows` (the 25
stations) and `row_half_widths` (every art row) both use it; `SpriteParts` now keeps the sprite's `alpha` plane
(next to `rgb`/`mask`, turned the same way) so `cars.py` can pass it.

**Measured on the 83 sprites before any rebuild:** zigzag (mean |second difference| of the row widths) drops on
**every** car — fleet mean **0.00384 → 0.00290 (−24 %)**, the worst rows up to −33 % (Box Car 6: 0.00861 → 0.00687,
Train 59: 0.00726 → 0.00373) — and the width never moves more than **6.8 mm** (0.87 art px; mean shift +1 mm, the
coverage adds back the partial edge columns the old rule dropped). Two other candidates were measured and dropped: the
mean-absolute-deviation estimator (noisy on the Tank and the Cop Car — internal gaps and asymmetric shading) and the
50 %-crossing interpolation (zigzag *worse* than the old rule: the game's antialiasing is a filter ramp, not a box
coverage, so the 50 % point sits ~0.15 px inside the true edge).

**Specs.** Only `station_half_widths_px` and `row_half_widths_px` changed in the 83 specs (checked field by field:
nothing else moved). **All 83 models rebuilt.**

**Numbers.** `carcheck.py` **83 / 0**, plan mean (against the station table) 0.9571 → **0.9574**, min 0.9047 →
0.9048 (SWAT Van), max 0.9886 → **0.9887** (Eddy); `--intersect` 44 → **30 pairs on 3 cars** (17: 16 → 8,
30: 14 → 8, 22: 14 unchanged), `--overlaps` 376 → **373**, `--slivers` 20 608 → **20 501**, `--doubles` **0**,
overhang 0/83, `test_build_car` 39 ok + the pre-existing `non-manifold 12`. Fleet 553 359 → **546 640 triangles**
(−6 719: the smoother profile lets `simplify_profile`/`dense_z` keep fewer rings), 458 969 → **450 747 vertices**.

**One metric goes the other way and why it is expected.** `modelsheet.plan_iou` (the model's top-view silhouette
rasterized against the sprite's alpha ≥ 128 mask, 83 cars) 0.9712 → **0.9704** (−0.0008; worst car 37 −0.0047).
The mask boundary is the sprite's 50 % alpha crossing, which the game's ramp puts ~0.15 art px *inside* the area
edge the coverage sum reconstructs; the model now stands on the area edge. The station-based plan (0.9574) and the
two intersection/sliver counts are what improved, and the flank is what the user sees.


### Turn 863 — R9: `parts.details` nie bierze już odblasków lakieru ani ciemnych plam za ozdoby

Recenzja (R9): lista detali `carparts.analyse` przyjmuje każdą małą plamę nie-lakieru (`DETAIL`), także miękkie
przejście światła na dachu czy skrzyni — a `add_measured_details` robi z ozdoby chromowaną płytę. Box Car 6 miał
tak dwie płyty: na dachu (plama 231 px) i na skrzyni (197 px), czyli panele wozu; Tanker 55 plamę 16 px
(`gr/span` 0.05), hot dogi 23/24/25/85/26 plamę na dachu (peak −0.044), pociąg 60 dach 259 px, Truck Cab 63
„ozdobę" na oponie (peak −0.216), Meteor 48 na klaster lamp (peak −0.148).

**Pomiar (83 sprite'y, 605 przyjętych detali: 278 ozdób, 330 wlotów).** Dla każdej plamy: `gr` = średni gradient
jasności na 1-px obwodzie (`np.gradient`), `peak` = najjaśniejszy piksel plamy minus mediana pierścienia 2–3 px,
`span` = kontrast lakieru (`p92 − mediana` jasności `parts.paint_mask`, podłoga 0.04). `gr/span`: ozdoby
p10 0.46 / p50 1.02 / p90 2.4; wloty p10 0.32 / p50 0.67. Rozkład jest dwumodalny dopiero na samym dole:
`< 0.25` to 3 ozdoby (wszystkie z listy „rozmytych"), `< 0.35` już 18, ale tam siedzą prawdziwe rzeczy — pody
lightbara SWAT 52 (0.27–0.34), grot hot-rodu 50 (0.29), rzeźba lodów 27 (0.36). Dlatego dwa wąskie filtry, nie
jeden szeroki:

- `DETAIL_DIFFUSE_GRADIENT = 0.25` — obwód plamy miększy niż 25 % kontrastu lakieru to odblask, nie przedmiot;
- `DETAIL_ORNAMENT_PEAK = 0.0` — ozdoba, której najjaśniejszy piksel nie przebija lakieru 2–3 px dookoła, to cień
  lub ciemny osprzęt, nie chrom (14 z 278 ozdób; ozdoby z listy „ciemnych" mają `peak` od −0.276 do −0.035).

Oba w bloku detali `analyse` (`tools/cars/carparts.py`, stałe przy `COLOURS`, nowy helper `_dilate`), liczone na
`spritescan.luminance(rgb)` — ten sam sygnał, którego używa `analyze()` do warstwy detali.

**Efekt na 83 autach:** zniknęło 17 ozdób i 18 wlotów (278 → 261, 330 → 312). Poza wymienionymi: 8 maska 2 px,
33 maska 3 px, 56 dach 8 px, 66 bagażnik 23 px (peak −0.042), 67/68 maska 6 px (peak −0.276), 2 bagażnik 3 px;
po odrzuceniu plamy na jej miejsce wchodzi w `pool[:5]` następna z listy (6 → 2 małe ozdoby dachu 7 px, 55 → 15 px,
26/85 → trójka z bagażnika i dachu), więc listy detali różnią się na 17 autach, a `parts.classes`/`parts.panels`
na 19 (odrzucone piksele wracają do panelu, na którym leżą — to zmienia `panels.glass.width` o 2 tysięczne na 78).
Specy: 19 plików. **Modele: 3** (006, 055, 078) — wloty nie budują geometrii, a mniejsze ozdoby z podmiany
odpadają na progach `add_measured_details` (profil < 2 wiersze, lampa w tle, limit 6).

**Bramka.** `carcheck.py` **83 / 0**, plan średnio **0.9574** bez zmian (IoU sylwetki nie widzi płyt na dachu;
006 0.9286, 055 0.9628, 078 0.9641 — identyczne przed i po), `--intersect` **30 par na 3 autach** (bez zmian),
`--overlaps` **373** (bez zmian), `--slivers` 20 501 → **20 493**, `--doubles` **0**, `test_build_car` 39 ok +
`non-manifold 12` (car_001, sprzed zmiany). Flota 546 640 → **546 584 tri** (−56), 450 747 → **450 647 vert**
(−100). Arkusz 006: dach i skrzynia gładkie, bez chromowanych płyt.

### Turn 867 — R6: koniec karoserii w stopie — trzy warianty zmierzone, wszystkie odrzucone

**Co miało być (R6).** `fit_sprite_bounds` (t818) trzyma model w stopie sprite'a, ściskając zewnętrzne 8 % każdej
połowy długości (`keep_z = 0.92`, pas ~4 cm): dziś `k = 0.52` na większości aut (car 12: `lim` 0.4528, cap 0.4922,
amax 0.5286 → 0.52) — i tym samym **ściska też detale końca**: płyta grilla i pręty traciły połowę głębokości,
soczewka lampy domku połowę wypukłości. Pomiar przed `fit` (sonda `_fitdump_probe` w worktree, 83 auta, wszystkie
materiały; klasy w mm):

| klasa | aut | przód średnio | przód max (auto) | tył średnio | tył max (auto) |
|---|---|---|---|---|---|
| `car_trim` | 74 | 15.6 | 55.5 (6, pociągi 59/60/61/65) | 6.6 | 55.5 (6) |
| `car_chrome` | 58 | 17.1 | 48.8 (34) | 7.7 | 52.0 (17) |
| `car_lamp` | 79 | 30.6 | 35.4 (55) | 13.5 | 31.7 (41) |
| `car_lamp_rear` | 76 | — | — | 17.7 | 34.7 (41) |
| `car_bumper` | 73 | 29.8 | 31.3 (0) | 16.4 | 22.4 (40) |
| `car_tyre` | 2 (7, 45) | 41.9 / 44.9 | | — | — |
| `car_paint` | 2 (41) | — | — | 26.0 | 26.2 |
| `car_glass` | 13 | 1.0 | 6.5 (59) | 8.6 | 10.5 (23) |

Na auto (max po klasach): przód średnio **33.0 mm** (mediana 31.3, p90 41.9, max 55.5), tył **21.9 mm** (mediana
20.2, p90 33.7, max 55.5). To jest ten pas, który dziś `fit` ściska.

**Wariant A — „sztywny koniec" (odrzucony).** W `fit_sprite_bounds` oś Z dostaje rampę, której nachylenie nie
spada poniżej `FIT_BAND_SLOPE = 0.5` (pas `band = min(half, max(half·(1−keep), p/(1−slope)))`), a wszystko, co stoi
**za płaszczyzną końca** (`|y| > half`), jest przesuwane **sztywno** o `p` — nie ściskane. Efekt jest zamierzony:
detal odzyskuje głębokość (car 12: płyta grilla z prętami `car_chrome` 12.9 → **24.8 mm** głębokości, wyspa lampy
8.1 → **15.7 mm**, wskaźnik 3.5 → **6.7 mm**), `--slivers` **20 493 → 20 220** (−273), `--intersect` bez zmian
(30 par, 17: 8, 22: 14, 30: 8), `--overlaps` 373 → 374, `--doubles` **0**, tris bez zmian (przesunięcie, nie
geometria). **Ale** `p` (3.1–5.6 cm) to ~jeden skok stacji (25 stacji na długość → 2.9–5.6 cm), więc czapka
kadłuba — której szerokość to wiersz 0 sztuki, 0.131 m na Wreck 6 — wjeżdża na pierwszą stację za nosem. Na
pierwszej stacji stoi wtedy **tylko detal końca**, a ten jest węższy od sylwetki sztuki (przedni zderzak 78: pół
szerokości 0.125 m wobec 0.173 m sylwetki na tym wierszu):

- `carcheck` 83 / 0, plan średnio 0.9574 → **0.9564** (−0.0010), min 52: 0.9048 → 0.9043, max 14: 0.9887 bez zmian;
  najgorsze: 78 Wreck 6 **−0.0108**, 45 −0.0086, 36 −0.0078, 5 −0.0076, 60 −0.0052; poprawiły się 83 (+0.0044),
  13 (+0.0029), 6 (+0.0017);
- **45 z 83 aut traci > 5 mm półszerokości na pierwszej stacji** (średnio najgorszy spadek −12.8 mm): 78 174 → 125
  (sztuka 173), 6 309 → 234 (272), 5 221 → 175 (222), 47/48 209 → 165 (188), 45 197 → 158 (208).

To nie jest błąd metryki — sylwetka nosa naprawdę się zwęża. **Odrzucone.**

**Wariant B — klamrowanie osi koła (odrzucony).** Przy okazji wyszło, że `fit` ściska **koła** aut, których oś
z tabeli stoi przy samym końcu: Spritzer 45 ma przednie koło spłaszczone w Z do **0.598** promienia (obrys koła
0.0381 przy promieniu 0.0636), Box Truck 7 do 0.813. `z_front_wheel = max(z_front_wheel, −(half − WHEEL_RADIUS))`
(i symetrycznie tył) daje okrągłość 0.823 / 0.904, ale oś cofa się o 4.8 / 4.2 cm i zjada sylwetkę w planie:
**45: 0.9723 → 0.9580 (−0.0143)**, **7: 0.9694 → 0.9509 (−0.0185)**; reszta aut bez zmian, `--doors` czysto.
Źródło jest wyżej: tabela gry dla 45 stawia oś 1.6 cm za nosem, a własny blob sztuki leży na wierszu 5.5
(z −0.394), przy `WHEEL_RADIUS` 0.0636 dwa razy większym niż widoczny blob sztuki (0.032). **Odrzucone.**

**Wniosek dla następnej próby.** Różdżką nie da się: czapka kadłuba *jest* wierszem 0 sztuki, a detale stoją na
niej. Albo (a) detale końca budowane do **szerokości sylwetki** na swoich wierszach (zderzak 78 to 0.667
szerokości ciała wobec 0.92 sylwetki na wierszu 3.7), albo (b) kadłub kończy się otwarty, a twarz końca zamykają
same detale (płyta grilla, zderzak, domki lamp) — dopiero wtedy `keep_z = 1.0` ma sens i koła przestają być
ściskane.

### Turn 868 — P6 (pierwszy krok): łuk szyby z mierzonego `windscreen_bow` także dla pasów z tabeli (10 aut)

P6 z planu: `windscreen_arc` (t818) objął tylko three-box, a onebox (vany/bus/APC), `build_cabbox`,
`build_tractor` i pociągi zostały na płaskiej szybie. Zmierzyłem, czego brakuje: pas `windscreen_band` jest **zerowy**
we wszystkich 21 onebox, 8 cabbox i 2 ciągnikach (`glass.windscreen_band.half = 0`, bo `_glass_band` nie widzi pasa
— u vany szyba jest prawie pionowa, więc sztuka rysuje jej z top-down 0-3 piksele: glass-maska w wierszach szyby
67/68 42 px, 52 19, 7 59, 86 147, 34 76, 41 93 — i tylko 86 ma czyste zwężenie 0,33 → 0,62 półszerokości).
Łuk *w planie* (`ws_tip`) nie ma więc z czego wyjść na tych nadwoziach.

Jest natomiast **`windscreen_bow`** dla 10 aut z pasem z tabeli (nie z artu) — a ten bow jest mierzony w tych samych
wierszach `glass.windscreen`, z których budowniczy stawia szybę (`windscreen_base = z_of_row(ws_rows[0])`), więc
jego `windscreen_measured` — gniazdo, że pas jest tabeli — nie ma tu nic do rzeczy. `screen_bow_warp`
(`tools/models/blender/build_car.py`, t818) wymagało `windscreen_measured`; bez tego warunku łuk dostaje 10 aut:

| auto | bow z artu | model przed → po (m, w `carcheck`) | nadwozie |
|---|---|---|---|
| 32 Stretch Limousine | 3,50 px | 0,0001 → **0,0125** | three-box, kabina w loftcie |
| 7 Box Truck | 2,95 px | 0,0000 → **0,0079** | cabbox (szyba) |
| 17 Fire Truck | 1,31 px | — (carcheck nie próbkuje) | cabbox (szyba) |
| 33 Sports Limousine | 1,00 px | −0,0017 → **0,0060** | three-box, kabina w loftcie |
| 86 Karma Bus | 1,00 px | −0,0006 → **0,0038** | onebox (szyba) |
| 56 Taxi | 0,62 px | 0,0000 → **0,0018** | three-box, kabina w loftcie |
| 34 Medicar | 0,50 px | 0,0000 → **0,0069** | onebox (szyba) |
| 41 Pickup | 0,50 px | −0,0021 → −0,0004 | cabbox (szyba) |
| 18 Shark | 0,50 px | 0,0000 → **0,0033** | three-box, kabina w loftcie |
| 75 Wreck 3 | 0,38 px | 0,0000 → **0,0057** | three-box, kabina w loftcie |

Na three-boxie (32, 33, 56, 18, 75) łuk odkształca **loft kabiny** (`warp_z=windscreen_warp`, jak przy pasach
mierzonymi) i szybę razem z nią; na cabbox/onebox (7, 17, 41, 86, 34, 64-nie) szyba to panel z `follow=True` na
niezwichrowanej ścianie — kołysze się na ścianie o z+warp, więc obręcze wierszy są zgodne z bryłą i nic nie pływa.
Wierzchołki: flota 450 403 → **450 406**, trójkąty **bez zmian** (to przesunięcie wierzchołków, nie nowe ściany).

**Bramka.** `carcheck` **83 / 0** (plan średnio 0.9574 — bez zmian, żaden wiersz planu ani drzwi się nie ruszył),
`--intersect` **30 par na 3 autach** (17: 8, 22: 14, 30: 8 — bez zmian), `--overlaps` **373** (bez zmian),
`--slivers` 20 493 → **20 514** (+21), `--doubles` **0**, `--doors` czysto, `test_build_car` 39 ok + znany
`non-manifold 12` (car_001). Top view arkuszy: 32, 7, 56, 34 — szyba z prostokąta na łuk.

**Zostaje z P6:** łuk w planie (zwężenie ku podszybiu) dla 31 aut onebox/cabbox/ciągnik — potrzebny pomiar
(z `windscreen_band` = 0 nic nie wychodzi; jedyne czyste zwężenie w sztuce to 86). Kandydat: czytać zwężenie z
wierszy glass-maski w obrębie wierszy szyby, z progiem na szum (67/68, 52, 17 mają 1-2 piksele na wiersz).

### Turn 871 — P2: lusterka w jedenboxach, ciężarówkach, ciągnikach i beetle są zaokrąglonymi obudowami (27 aut) + R7 zmierzone i odrzucone

**P2 (lusterka).** `add_mirrors` (`tools/models/blender/build_car.py`) stawiał na burcie pudełko `box()` 8 × 10 ×
20 mm, a jego ścianka wewnętrzna stała `max(flank) + 1,5 mm` od burty — w widoku 3/4 widać było 1,5-milimetrową
szczelinę pod lusterkiem i ostre krawędzie prostopadłościanu. Nowy `add_mirror_head` układa **cztery pierścienie
zaokrąglonego prostokąta** w płaszczyźnie (z, y) (oś wychodzi w x): kąt `cut = 0,55·min(half_w, half_h)` daje
8-punktowy obrys (na 2 cm głowy to, co widać), pierścienie `k = 0,86 → 1,0 → 0,93 → 0,60` przy `out = 0 → 0,42 →
0,80 → 1,0·depth` (depth 9 mm), ostatni ściągnięty do płaskiej czapki; płaszczyzna podstawy stoi 0,6 mm nad
najszerszym miejscem burty pod własną stopą.

**Pierwsza wersja czytała burtę punkt po punkcie** (`flank(z+pz, y+py) + 0,4 mm`, potem `+1,1 mm`) — i **cięła
lakier**: 8/21/38/41/58/63 dostały `car_paint/car_trim 8/121/36/32/16/8` — bo na skręconym czworokącie ściany
loftu jego diagonala wychodzi poza `flank()` w tym punkcie (ten sam efekt, co w `arch_lip_width`, turn 640).
Płaszczyzna podstawy `max(flank)` po stopie głowy (3 × 3 próbek) + 0,6 mm wróciła do **0 par** na tych autach.

**Kto ma lusterka z `add_mirrors`:** `build_onebox` (vany, busy, część pociągów), `build_cabbox` (ciężarówki,
pickupy, tow), `build_tractor` (63, 64), `build_beetle` (8, 38) — **27 modeli**: 003 004 007 008 011 017 021 023
024 025 026 027 034 038 041 052 058 063 064 067 068 069 076 079 080 085 086. Three-box (kierunki `car`, `sports`,
`compact`, `limo`, `wreck`) ma własne lusterko-płytkę (`add_flank_plate(mirror_wall, …)` w `build_threebox`) —
mechanizm inny, nie ruszany. Sprawdzian: zoom-render 067, 041, 008 (skrypt `zoom2.py`, 3 000 px/m) — pudełko z
prostymi kątami → okrągły pod.

**R7 (dwukolorowe maski — 12 pontoonów).** Zamiar: znaleźć catwalk (linię styku wąskiej maski i błotnika) po
kolorze, skoro po ciemnym rowku sztuka go nie rysuje. Pomiar (atlas `build/atlases`, 12 aut bez `hood_shape`:
12, 14, 28, 29, 35, 39, 56, 62, 74, 75, 77, 84): profil jasności w 24 koszykach po `|u| = |x| / półszerokość`
(wiersze 6 %..30 %, do szyby): najlepszy lokalny dołek (referencja = max w oknie ±5 koszyków) ma głębokość
**0,10–0,49** (mediana ~0,22; u aut z catwalkiem 0,26–0,56) i pozycję **u 0,19–0,77** bez zgodności z kolorem;
krawędź koloru (`|Δlum| + 0,08·|Δ(R/G)|`, 24 koszyki, przód/skrzydło osobno) daje siłę **0,01–0,34** i rozjazd
przód/skrzydło (14: 0,667/0,833; 28: 0,500/0,667; 29: 0,583/0,542; 35: 0,250/0,750). Ten sam detektor na 9 autach
ze **zmierzonym** `hood_shape` (1, 18, 50, 51, 31, 10, 47, 32, 33) trafia 0,21–0,71, gdy pomiar ma 0,36–0,51 —
trafia przypadkiem. **Wniosek: sztuka na tych 12 autach nie rysuje catwalku w żadnym z dwóch sygnałów** (to
gładkie cieniowanie maski i błotnika — patrz profil 14/84: monotoniczny spadek 0,40 → 0,20). Zostaje spadek
domyślny `hull_scale` 0,38 → 0,84; R7 zamknięte.

**Bramka.** `carcheck` **83 / 0** (plan średnio 0,9574 — bez zmian; 27 aut bez ruchu w planie/drzwiach),
`--intersect` **30 par na 3 autach** (17: 8, 22: 14, 30: 8 — bez zmian), `--overlaps` **373**, `--slivers`
**20 514**, `--doubles` **0**, `--doors` czysto. Flota 546 356 → **548 624 tri** (+2 268 = +84 na auto × 27:
głowa 4 pierścienie × 8 punktów = 24 ściany + czapka 6 trójkątów vs pudełko 12), 450 434 → **452 785 vert**.

### Turn 872 — P2: tablice rejestracyjne z zaokrąglonymi narożnikami zamiast pudełka (72 auta)

Kolejny klocek z P2: `add_plate` stawiał `box()` `plate_w × plate_h × 8 mm` (do 11 × 3 cm) o czterech prostych
kątach — w zbliżeniu tablica czytała się jak kafelek. Teraz obrys to **8-punktowy zaokrąglony prostokąt** (cięcie
narożnika `0,5 · min(hw, hh)`) z czapką zbudowaną explicite: prostokąt wewnętrzny + 4 trójkąty narożne + 4 pasy
krawędziowe, a czapka stoi na `z0 + face·0,008` (płyta 8 mm gruba, jak przedtem).

**Dlaczego czapka jest ręczna (pomiar).** Pierwsza wersja zostawiała 8-kąt jako jedną ścianę (`add_face(list)`) —
eksporter trianguluje ją wachlarzem z narożnika: **+2 slivery na tablicę** (`car_lamp` 2–4/auto, igła 97 × 5 mm,
`area / longest²` 0,018 przy progu 0,02; `--slivers` 20 514 → 20 590). Ręczna czapka z cięciem 0,5 daje pasy
krawędziowe o stosunku 0,5·h/L = 0,03–0,04 (nad progiem) i wraca na bazę: **20 502 slivery** (−12 wobec t871 —
nietóre auta mają po dwie tablice, przednie i tylne).. Trzecia wersja — czapka 8-kątowa z węższym cięciem 0,35 — też stała pod progiem
(pasy 0,0197).

**Bramka.** `carcheck` **83 / 0** (plan średnio 0,9574 — bez zmian), `--intersect` **30 par na 3 autach** (17: 8,
22: 14, 30: 8 — bez zmian), `--overlaps` **373**, `--slivers` 20 514 → **20 502**, `--doubles` **0**. Zmienione
**72 modele** (te, które mają tablicę; 11 bez tablicy bez zmian). Flota 548 624 → **550 172 tri** (+1 548),
452 785 → **454 505 vert** (+1 720). Zoom-render 012 (2 200 px/m): tablica z fazowanymi narożnikami i 8 mm
grubości zamiast płaskiego kafelka.

### Turn 873 — P2: generyczny grill trójbryłowych aut to chromowana ramka z pionowymi listwami (19 aut)

**Co było.** Na 19 trójbryłowych autach bez zmierzonego grilla (002 013 016 019 022 030 033 037 040 044 045 046 047
048 049 053 057 071 083; `build_threebox`, gałąź `elif not fastback and not pontoon_body and fin_grille_half <= 0.0`)
nos nosił ciemny prostopadłościan `box()` `slab_half·2 × (belt−base)·0.16 × 12 mm` (TRIM) — bez krawędzi, bez
listew, w zbliżeniu płaski kafelek.

**Co jest.** Ta sama recepta, co nos vana (`add_van_nose`): **chromowana ramka** obwodu (`add_front_ring(slab_half,
y0, y1, radius, fr, nose_z, 0.010, CHROME, steps=1)`), **ciemna płaszczyzna** 3,5 mm za nią (`rrect_face_fan`,
`outward=-1.0`, `steps=1`) i **3–5 pionowych listew** (CHROME, `box` 4,4 mm głębiej) przyciętych do zaokrąglonych
narożników otworu. Wymiary z tych samych, co stary kafel: wysokość `(belt−base)·0.16`, środek `base + (belt−base)·0.52`,
półszerokość `slab_half` (ta sama, co między nadkolami — `_guard0[0] − _guard0[1] − 0.006`).

**Trzy poprawki zmierzone po drodze** (`--slivers` na 045/031/047/083):
1. **Listwy poziome → pionowe.** Pozioma listwa to po ściśnięciu nosa przez `fit` pas 60 × 2,2 mm (z 4,4 mm głębokości
   zostaje ~1,9 mm): `area/longest²` 0,016 → igła, 8 sliverów na 045. Pionowa ma 16 mm wysokości: 0,06–0,2.
2. **Ramka rośnie z szerokością grilla.** Ściana czołowa ramki to pas `fr` na całą długość obwodu: przy `fr` 5 mm i
   grillu 131 mm (083) stosunek 0,0197 < 0,02 → 8 sliverów. Teraz `fr = max(clamp(gh·0.20, 0.004, 0.010),
   0.085·slab_half)`.
3. **Promień narożnika z zapasem na ramkę.** Płaszczyzna to wachlarz z środka: przy `in_r` 0,6 mm (ramka zjadała cały
   promień) cięcie narożnika 2,1 mm dawało 4 slivery na 083. Teraz `radius = max(clamp(gh·0.30, 0.006, 0.020),
   fr + 0.004)`.

**Bramka.** `carcheck` **83 / 0** (plan średnio 0,9574 — bez zmian), `--intersect` **30 par na 3 autach** (17: 8,
22: 14, 30: 8 — bez zmian), `--overlaps` **373**, `--slivers` **20 502** (tyle, co w t872 — wszystkie trzy poprawki
wymagane, żeby zejść z 21 086), `--doubles` **0**. 19 modeli zmienionych, flota 550 172 → **552 440 tri** (+2 268),
454 505 → **458 300 vert** (+3 795). Zoom-render 045 i 083 (2 200–2 600 px/m): ciemny kafel → chromowana ramka z
listwami.

### Turn 874 — P2: końce belek zderzaków są zaokrąglone (75 modeli)

`curved_bumper` (`tools/models/blender/build_car.py`) kończył belkę płaskim pionowym cięciem: pierścienie tylko na
7 stacjach `s = −1..1` i wachlarz czapki na |s| = 1 — w zbliżeniu 3/4 róg zderzaka był widziany jako prostokątna
płytka. Teraz belka ma dodatkowe pierścienie na |s| = 1−0.55·0.12, 1−0.25·0.12, 1 (3 na każdy koniec) i jej
**przekrój w wysokości** maleje ku końcowi: `end_scale(s) = 1 − 0.48·t²`, `t = clamp((|s| − 0.88)/0.12)`.

**Dlaczego tylko wysokość (pomiar).** Pierwsza wersja zwężała cały przekrój (y i z — wysokość i głębokość):
`carcheck` plan 0.9574 → **0.9570** (14 Eddy 0.9887 → 0.9862, 31 Jefferson −0.0025, 10 Bulwark −0.0024, 29
Dementia −0.0024, 70 Z-Type −0.0023; 19 aut). Plan mierzy maksymalne |x| na płaszczyznach stacji — przy zwężonej
głębokości najszersze punkty belki na stacjach przy końcu znikają. Zwężenie **tylko w y** (głębokość w Z bez zmian,
`bulge` pełny) trzyma plan **co do 1e−6 na wszystkich 83 autach** i daje ten sam obrazek na zoomie (2 600–3 000
px/m, 012): zaokrąglony koniec belki.

Detale na belce (gumowy pas do 0.81 półdługości, overridery na 0.46, kierunkowskazy na 0.80) stoją całe wewnątrz
zwężanego odcinka 0.88..1.0 — żadnych przecięć.

**Bramka.** `carcheck` **83 / 0** (plan średnio 0.9574 — bez zmian), `--intersect` **30 par na 3 autach** (17: 8,
22: 14, 30: 8 — bez zmian), `--overlaps` **373**, `--slivers` **20 502** (bez zmian), `--doubles` **0**,
`test_build_car` 39 ok + znany `non-manifold 12`. 75 modeli (te z belką), flota 552 440 → **559 496 tri** (+7 056:
94 tri na belkę), 458 300 → **464 128 vert**.

### Turn 876 — P2: trójbryłowe auta dostają okrągłą głowę lusterka zamiast 8 × 7 mm płytki (48 modeli)

`build_threebox` stawiało lusterko jako `add_flank_plate(mirror_wall, side, mirror_z, 0.008, mirror_y, 0.007, TRIM,
proud=mirror_proud, ground=mirror_ground)` — płytkę 8 × 7 mm. W widoku 3/4 auto nie miało lusterka wcale (zoom 012,
4 200 px/m: kwadracik 9 × 7 mm). Teraz ta sama głowa, co w jedenboxach z t871 (`add_mirror_head`): zaokrąglony
prostokąt 8 punktów, 4 pierścienie, czapka 0,60 — `head_w = clamp(length·0.020, 0.013, 0.022)` (18–22 mm),
`head_h = max(0.010, width·0.018)` (~10 mm), `depth = max(0.007, min(0.011, mirror_proud + 0.002))`,
`ground = mirror_ground` (0,2 mm na lakierze; 3,6 mm nad szybą drzwi; `CANOPY_GLASS_OFFSET + 1,4 mm` na
baldachimie; 2,8 mm na barku pontonu).

**Trzy poprawki wymuszone bramką:**
1. **Stopka (skirt) tylko na lakierze** (`mirror_ground < 0.0015`): pierścień stopy zchodzi do ściany
   (`base − ground + 0,2 mm`); nad szybą drzwi (2,2 mm od ściany) ciął ją — 005/013/035/036/037 dostały
   `car_glass_door_0/1 / car_trim` po 3–6 par; na barku pontonu stopka też cięła (t568);
2. **podstawa z 7 × 5 próbek zamiast 3 × 3**: na Wreck 9 (081) załamanie ściany kabiny między próbkami stało
   przed płaszczyzną podstawy → 8 par `car_paint/car_trim`; gęstsza siatka wraca do 0;
3. `mirror_proud` zostaje do głębokości (`depth`), a nie do `ground` — lustro nie sterczy ponad inne detale.

**Bramka.** `carcheck` **83 / 0** (plan średnio 0.9574 — bez zmian), `--intersect` **30 par na 3 autach** (17: 8,
22: 14, 30: 8 — bez zmian), `--overlaps` **373**, `--slivers` **20 502**, `--doubles` **0**, `test_build_car` 39 ok.
48 modeli (wszystkie three-box; jedenboxy bez zmian — ich głowa dostała tylko gęstsze próbkowanie podstawy),
flota 559 496 → **563 092 tri** (+3 596 = +75 na auto), 464 128 → **467 896 vert**. Zoom 012: kwadracik →
zaokrąglona obudowa 18 × 10 mm; widok 3/4 — lusterko jest.

### Turn 882 — koniec z przecięciami `--intersect`: 30 par na 3 autach → 0 (kabina na cięciwie kadłuba, pasek archu na stacjach kabiny)

Bramka od t860 trzymała ostatnie 30 par przecięć na trzech autach: 17 (8 `car_paint/car_trim`), 22 (14
`car_paint/car_paint_door_0/1`), 30 (8 `car_paint/car_paint_door_0/1`). Pomiar co do pozycji (`/tmp/cross.py`,
`audit_car_models.crossings`): to dwie różne przyczyny, w obu przypadkach „cudza ściana stoi w mojej".

**1. Land Roamery 022/030 — ściana kabiny na krzywej zamiast na cięciwie kadłuba.** Przecięcia leżą na górnej
krawędzi drzwi (`(±0.180, 0.222, 0.012..0.033)`), `car_paint` (kabina) × `car_paint_door_0/1` (drzwi kadłuba).
Ściana kabiny liczyła podstawę z `tub_half(z)` — zmierzonej krzywej — a kadłub loftu jest **cięciwą** między swoimi
pierścieniami (`tub_used`). Gdzie krzywa występuje nad cięciwą (nos Land Roamera), ściana kabiny stanęła do
kilku mm poza kadłubem: jej dolny pas biegł przez czworokąt kadłuba i przecinał drzwi. Nowa `tub_edge_half(z)` w
`build_threebox` czyta szerokość kadłuba z pierścieni `tub_used` liniowo, `cabin_base_half(z, plan)` bierze
`min(tub_half(z), tub_edge_half(z))` (ściana staje na krawędzi dachu, którą loft naprawdę zbudował). Próg
„tylko gdy różnica > 2 mm" nie działa: 022 wraca do 6, a przy 4 mm — 14 par (czyli bez zmian); przy 0,8 mm jest 0,
więc clamp jest bezprogowy.

**2. Fire Truck 017 — pasek archu cięcił skręcony czworokąt kabiny.** 8 par `car_paint/car_trim` na
`(±0.307, 0.19, -0.738)`. Pasek archu (`add_arch_lips` w `build_cabbox`) ma 12 równych kątów; kabina
(`build_cabbox`) ma pierścienie co ~9 mm („bonnet, screen, cab's back and nine even steps"), więc łuk paska
przeskakiwał wierzchołki kadłuba, a jego wewnętrzna krawędź czytała `flank(pz, py)` (krzywa) o 5,6 mm węziej niż
cięciwa ściany — pasek wchodził w lakier. `zs` paska dostaje teraz stacje kabiny i ładunku **przed osią** koła
(`r[0] < z_front_wheel`) — kolumny łuku stoją na pierścieniach kadłuba i każdy czworokąt paska pokrywa jeden
czworokąt ściany. Wariant „wszystkie stacje" (także za osią) niósł koszt: w strefie flary dociśniętej do planu
(`ARCH_LIP_PLAN_SCALE`, płaszczyzna `x = const`) sąsiednie kolumny zaczęły się nakładać — `--overlaps` 17 → 28 na
017; wariant z `segments=24` — 36. Ograniczenie do stacji przed osią: **17 par `--overlaps` na 017, 0 przecięć**.

**Bramka.** `carcheck` **83 / 0** (plan średnio 0,9574 — bez zmian), `--intersect` **30 → 0 par** (17: 8 → 0,
22: 14 → 0, 30: 8 → 0), `--overlaps` **373** (bez zmian), `--slivers` 20 502 → **20 516** (+14: 013 +35 i 035 +8 — igły
`car_glass` przesuniętej szyby, 078 +6, 074 +4, 018 +2, 051 +1 wobec 056 −10, 048 −9, 070 −5, 042 −4, 047 −3),
`--doubles` **0**, `--doors` czysto, `test_build_car` 39 ok (znany `non-manifold 12` na car_001). **51 modeli** przebudowanych (48 three-box + 017, 007, 021 — cabbox z paskiem archu), flota 563 092 →
**563 737 tri** (+645), 467 896 → **468 479 vert** (+583). Arkusze 017/022/030/013: bez artefaktów.

### Turn 884 — pokrywające się płaszczyzny `--overlaps` 373 → 131: tył vana (190 par) i dach lodziarni (52 pary)

Audyt `audit_car_models.py --overlaps` (trójkąty tego samego materiału w jednej płaszczyźnie, które się
nakładają — z-fighting) miał 373 pary na 24 autach. Grupowanie par po pozycji (`ovl2.py`) pokazało dwie duże
rodziny, obie „dwa detale na jednej płaszczyźnie".

**1. Tył vana — szew drzwi, klamki i listwa pasa (190 par, 12 aut).** `build_onebox`, blok „tył jako para drzwi":
wszystkie trzy detale to `box()` 10–12 mm grubości z **tyłem na `z_r + 0.0005`** — płaszczyzny im się pokrywały,
a geometria się przecina (szew biegnie przez listwę pasa, klamki stoją na listwie): 004 16, 023 16, 024 16,
025 16, 026 16, 027 16, 034 15, 052 16, 067 16, 068 16, 080 15, 085 16. Poprawka: każdy detal dostaje własny krok
od tyłu — szew `+0.0005`, listwa `+0.0015`, klamki `+0.0025` (płaszczyzny 0.0005/0.0105, 0.0015/0.0115,
0.0025/0.0145; po `fit_sprite_bounds` w strefie końca ×~0,7 nadal > progu 0,3 mm audytu). Krok ≤ 2 mm jest
niewidoczny (zoom 068 tył: identyczny obraz).

**2. Dach lodziarni 027 — stożek i trzy gałki (52 par).** `add_roof_extras` (styl `icecream`): stożek i gałki to
`loft_dome` z płaskim spodem na `roof_top + 0.0004` — każda część w tej samej płaszczyźnie (y = 0,7 m), a ich
obrysy się przecinają: 21 + 16 + 4 + 4 + 4 + 3 par. Gałki dostają `lift` 0.0010 / 0.0016 / 0.0022 m (stożek
zostaje na 0.0004) — 0 par, dach bez widocznej zmiany (`zoom 027`, 45°/-25°).

**Bramka.** `carcheck` **83 / 0** (plan średnio 0,9574 — bez zmian, min 0,9048 SWAT 52, max 0,9887 Eddy 14),
`--intersect` **0** (bez zmian), `--overlaps` **373 → 131** (−242), `--slivers` **20 516** (bez zmian),
`--doubles` 0, `test_build_car` 39 ok (znany `non-manifold 12` na car_001). **12 modeli** przebudowanych,
flota 563 737 tri / 468 479 vert (bez zmian — przesunięcia płaszczyzn, nie nowa geometria).

### Turn 888 — coplanar `--overlaps` 131 → 45: Transporter (36), Tank (28) i podłoga wnętrza drzwi vs pasek archu (22)

Trzy rodziny z pozostałych 131 par (`audit_car_models.py --overlaps`), każda „dwa kawałki w jednej płaszczyźnie":

**1. Transporter 066 (36 par: 30 `car_paint` + 6 `car_trim`).** (a) Belka relingu (`build_trailer`, `rail_x =
half_w·0.90`, `rail_w = half_w·0.10`) miała spód na `deck_top − 0,5 mm`: jej wewnętrzna ścianka (x = 0,85
półszerokości) leżała w płaszczyźnie ścianek slotów decku (art. kolumny 6..7 zaczynają się dokładnie na 0,85
półszerokości) → 30 par wzdłuż każdego rzędu slotu. Belka stoi teraz na decku (`deck_top + rail_h/2 + 0,2 mm`).
(b) Stopa ramy haka: czubek stołu najazdowego był na `bottom − 1 mm`, a górna płaszczyzna podłużnic chassis na
`bottom − 0,8 mm` → 0,2 mm pod progiem 0,3 mm audytu → 6 par. `leg_top = bottom − 2,2 mm`.

**2. Tank 054 (28 par `car_tyre`).** Koła jezdne na krótkim podzie (2 koła, środek co 0,13 m, średnica 0,152 m)
nachodzą na siebie w z: ich zewnętrzne *i* wewnętrzne pokrywy dysków są w jednej płaszczyźnie (x = ±0,36). Wariant
przesuwający tylko zewnętrzną pokrywę dał 28 → 14 (zostały wewnętrzne); nieparzyste koło (`i % 2`, `shift` 0,6 mm)
siedzi teraz całościowo 0,6 mm głębiej razem z piastą → 0 par. Głębokość po `fit` nadal 0,51 mm > 0,3 mm.

**3. Podłoga wnętrza drzwi vs pasek archu (067/068 7 par, 059 8 par).** `door_interior` stawia pas podłogi na
`bottom_at(z) + 0,6 mm`; na vanie (067/068) i lokomotywie (059) ten pas biegnie po rampie podłogi w jednej
płaszczyźnie z wewnętrzną wstęgą `arch_lip_faces` przy tylnym skraju łuku → 7 par × 2 + 8. Podniesienie podłogi
wnętrza z 0,6 do 1,2 mm (`yb_list`, `bottom_at + 0,0018`) usuwa wszystkie trzy przypadki (0 przecięć; na 004, 027
bez zmian).

**Bramka.** `carcheck` **83 / 0** (plan średnio 0,9574 — bez zmian, min 0,9048 SWAT 52, max 0,9887 Eddy 14),
`--intersect` **0**, `--overlaps` **131 → 45** (−86), `--slivers` **20 516 → 20 514** (059 −2), `--doubles` 0,
`test_build_car` 39 ok (znany `non-manifold 12` na car_001). **17 modeli** (017 023 024 025 026 027 041 054 058
059 060 066 067 068 069 085 086), flota 563 737 tri / 468 479 vert (bez zmian — przesunięcia płaszczyzn).
Zostaje 45 par: 017 17, 047 13, 041/052/069 3, 040 2, 072/073/074 1–2 (pary loftu kabiny Fire Trucka,
dwóch szyb `add_screen_glass_panel`, drobiazgi tailgate'u i wraków).
