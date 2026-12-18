# reG2-3D

reG2 z modelami 3D, celownikiem kierunkowym i dynamicznym oświetleniem: warstwa prezentacji (TPP) nad grą, która
czyta jej stan i nie duplikuje systemów. `Source/` zostaje praktycznie nietknięty — wszystko idzie w nowych plikach
w `port/`, żeby dać się podmieniać na nowsze upstream bez konfliktów.

Dokumentacja (folder [`docs-3d/`](.), ten sam, w którym leży ten plik):

| plik | co zawiera |
| --- | --- |
| `README-3D.md` | **jak** — moduły, przełączniki `REG2_3D_*`, pipeline modeli, shadery |
| `STATUS-3D.md` | **co i kiedy** — dziennik tur z liczbami i weryfikacją |
| `UPSTREAM-3D.md` + `upstream/*.diff` | **rejestr zmian w plikach upstream** i procedura podniesienia wersji |

## Haki: co reG2-3D zmienia w istniejących plikach upstream

Pełny rejestr (22 pliki, każdy hunk z komentarzem `reG2-3D`, różnice w `upstream/*.diff`) jest w
[`UPSTREAM-3D.md`](UPSTREAM-3D.md); pilnuje go `python3 tools/upstream_report.py --check`. Zasada: **nowy kod =
nowy plik**; plik upstream ruszamy tylko tam, gdzie hook musi być w środku (i wtedy zmiana to zwykle 1–4 linie).

Skrót po obszarach:

| obszar | pliki upstream | co dopisane |
| --- | --- | --- |
| kod gry (`Source/`) | `Hud.cpp`, `sprite.cpp`, `Light.hpp`, `MapRenderer.hpp` | 2 wywołania w `Hud::DrawGui` (klatka TPP, panel agenta), `HideSprite` w `Sprite::Draw`, **same deklaracje** `CollectLightsInArea` i `PortBeginLayer` (implementacje w `port/src/lights3d.cpp`, `maprenderer3d.cpp`) |
| build | `port/CMakeLists.txt` | **jedna linia**: `include(port/cmake3d.cmake)` — źródła 3D, zlib i staging assetów są w tym nowym pliku |
| renderer | `gbh_api.cpp`, `gl_renderer.hpp/.cpp`, `gl_funcs.hpp` | przechwycenie trójkątów bake'u i lista świateł klatki, 4 akcesory + 2 wywołania `PortPass3D`, 10 entry pointów GL na końcu listy |
| port | `day_night.cpp/.hpp`, `lights.cpp/.hpp`, `settings.cpp/.hpp`, `menu.cpp`, `twin_stick.cpp` | źródło liczb pory dnia dla 3D (`Hour`, `AmbientLevel`, `DaylightAt`, `Lighting*` w `day_night3d.cpp`), `LampPixel`, opcja CHASE CAMERA, celownik/ruch w 3D |
| warstwa zgodności | `main.cpp`, `dinput.cpp`, `pad.cpp`, `port_platform.hpp`, `window.cpp` | filtr crashy Windows (`crash_report.cpp`), lista urządzeń na stercie + zamiana sterowania, `REG2_3D_HIDDEN` |

Logika gry nie jest ruszana: bake **czyta** bloki (`RenderBlockAt` z włączonym przechwytywaniem, nic nie rysuje), a gra
dalej rysuje swoje klatki w swojej projekcji. Widok 3D podmienia obraz tylko w TPP.

## Skąd bierze się geometria (i dlaczego ręczne siatki nie działały)

`MapRenderer` liczy dla każdego widocznego klocka i każdej ściany trójkąt, którego rogi ma **współrzędne
świata** (`gTileVerts[4..7]`), a UV są już obrócone przez `TransformTriangleUVs`. To dokładnie dane siatki 3D.

Wcześniejsza wersja wyprowadzała geometrię sama („lid + 4 ściany na poziom”) i brała `mTileTextures[idx]`
wprost, bez `Gtx::GetTile()`. Efekt był taki, jak wyglądał: **złe kafle** (brak remapu stylu dystryktu) i
**złe kształty** (brak partial blocks, diagonali, spadków). Teraz geometria i UV pochodzą z gry, więc nie ma
czego rekonstruować.

Moduły nowego potoku:

| plik | rola |
| --- | --- |
| `port/renderer/pass3d.{hpp,cpp}` | kamera, słońce, off-screen target z głębią i kompozycja do klatki gry (`uFlipY = -1`) |
| `port/renderer/world3d.{hpp,cpp}` | przechwycone trójkąty → batche po kaflu + tekstury kafli z palety poziomu |
| `port/renderer/models3d_draw.{hpp,cpp}` | modele (auta, peds) z `addons/models` w tej samej kamerze |
| `port/src/frame3d.{hpp,cpp}` | kamera zza pleców, słońce z zegara, harness selftestu, haki |
| `port/src/world3d_bake.cpp` | przebieg po wszystkich klockach i poziomach (`world3d_bake.cpp` jest jedynym plikiem, który może łączyć nagłówki `MapRenderer` z nagłówkami renderera) |

### Pogoda (nowe)

`pass3d` ma stan pogody nałożony na zegar poziomu: mnożnik słońca i ambientu, gęstość mgły oraz dwa kolory nieba
(zenit i horyzont). Niebo to **gradient**, nie płaski kolor, więc mgła ma do czego zbiegać. Presety:

| preset | słońce | mgła | niebo |
| --- | --- | --- | --- |
| `clear` | 1.00 | 0.0055 | błękit |
| `overcast` | 0.45 | 0.0120 | szaro |
| `fog` | 0.30 | 0.0350 | mleczne, jasny horyzont |
| `rain` | 0.20 | 0.0220 | ołowiane, ciemny zenit |

Przejścia są interpolowane (≈2,5 s), `auto` zmienia preset co 3 minuty. Do zrobienia: cząstki deszczu, powiązanie
pogody z dystryktem/porą dnia (skybox proceduralny rozbudowany w turze 241 — patrz niżej).

#### Niebo (skybox) — tura 241

`kSkyFS` w `pass3d.cpp`: gradient horyzont→zenit (`uHorizon`/`uTop` z pogody × zegar), niski blask na horyzoncie w
stronę słońca/księżyca, tarcza słońca w dzień i księżyca w nocy (czysty dysk + ciasne halo + szeroka poświata —
jasność steruje `uDay`, bo nocny tint `uSunColour` jest ≈ 1), gwiazdy po zmroku (hash na kierunku nieba,
migotanie, przykrywane przez marsz chmur przez transmitancję) i chmury wolumeniczne oświetlone wg `uDay`:
w dzień `mix(uHorizon, 1, 0.35)·1.12 + uSunColour·0.06` (białe w `clear`, szare w `rain`/`overcast`), nocą
przygasłe `mix(nightLit, dayLit, day)` z ledwie widoczną księżycową krawędzią. Wcześniej `day` liczony z luminancji
`uSunColour` (samego tintu) był ≈ 1 przez całą noc i chmury świeciły biało nad ciemnym miastem. `uDay = 1 − Night()`
(ustawiane przez `SetNight` w `UpdateLighting`).

### Warstwa sprite'ów → modele (NPC, auta, gracz)

**TPP = modele 3D, top-down = gra.** Gdy modeli nie ma, widok 3D **nadal działa**, ale zamiast modeli rysuje
billboardy ze sprite'ów gry (nic nie znika, żaden cień 2D nie wycieka). Sprite'y w potoku 3D można też wymusić przy
modelach: `REG2_3D_SPRITES=1` (albo `REG2_3D_TOPDOWN3D=1`).

`addons` oraz runtime'owy katalog `assets` są **przeszukiwane rekurencyjnie** (do 3 poziomów) od: `.`, `..`, `../..`,
katalogu gry i katalogu `.exe` — plus `REG2_3D_ADDONS` jako pierwszeństwo. Pierwsze trafienie wygrywa i jest logowane:
`addons found from <korzeń>`,
`models: N from <katalog>; sprite stand-ins no/yes`, plus `reG2-3D build <data> <godzina>` — to ostatnie mówi,
**który** plik binarny działa.

Kafle: gra rysuje część kafli z **wycięciem** (latarnie, płoty, stelaże — piksele o indeksie 0 są dziurą). Bake
zapisuje ten fakt z flag rysowania (`FLAG_BLEND_ALPHA/FLAG_COLOUR_KEY/FLAG_BLEND_ADD`), batche dzielą się na
„opaque" i „cut-out", a shader testuje alfę tylko dla tych drugich — wcześniej takie kafle wychodziły **czarne**.

W TPP gra nie rysuje **żadnego** sprite'a świata: `Sprite::Draw` kończy się na pierwszej linii, a model dostaje
pozycję, kąt i identyfikator z tego samego wywołania, które narysowałoby sprite. Dzięki temu:

- logika gry jest **wspólna** dla obu widoków (pozycje, ruch, animacje, kolizje liczy gra — nic nie jest
  duplikowane), różni się wyłącznie sposób rysowania,
- cień sprite'a (`pgbh_DrawQuad(8576, …)` z `diff = 0xA0000000`) nie powstaje, więc nie ma czarnych plam,
  które wcześniej zostawały na klatce 3D (quady z blendowaniem szły do kolejki i były opróżniane **po**
  kompozycji, jako jedyna pozostałość warstwy 2D),
- **obiekty, pickupy i dekoracje** (latarnie, światła uliczne, skrzynki) rysowane są jako **billboard ze sprite'a
  gry** — stoją pionowo, zwrócone do kamery, a sztuka jest zawsze do góry nogami-poprawnie (tura 164: wierzchołek
  quadu ma `v=0`, bo sprite'y są zapisane od góry strony). Kąt obiektu (`mRotation`) to obrót w **płaszczyźnie
  mapy** — tak jak w oryginalnym `Sprite::Draw` (`UpdateRotatedBoundingBox`, `RotateByAngle`, y rośnie na południe),
  więc billboard obraca sztukę tylko wtedy, gdy kamera patrzy prawie prosto w dół (top-down 3D / audyt, `-uFwd.z`
  ≥ 0,95); w widoku z boku sztuka stoi prosto. Wcześniej kąt był wtaczany w płaszczyznę ekranu, co przy 90° na
  mapie dawało obraz obrócony o 180° względem oryginału (i lustro od góry — brakujący obrót `v`), a telefon
  wyglądał jak przewrócony. Dekale podłoża (`mFlat`) i karty cienia w przebiegu głębi liczą obrót w płaszczyźnie
  mapy tak jak oryginał (`x' = x·cos a − y·sin a`, `y' = −x·sin a − y·cos a` w współrzędnych świata);
- **budka telefoniczna** (wszystkie stany i kolory telefonów gangu, obiekty 163–191) to teraz model 3D
  `obj_0.glb` zamiast billboardu (tura 164);
- **traffic lights** (turn 240; pole removed and lenses enlarged in turn 247): `traffic_light_hull_170` →
  `obj_170.glb` (the housing with its three lenses — no post: the signal hangs on the gantry) and
  `traffic_light_lighting_255` → `obj_255.glb` (the lit lens, colour from sprite 549/550/551, placed by offset
  0/1/2 = red/green/amber); `light_165` is a light object (invisible), not a signal;
- **drzewa z mapy** (tura 172): GTA2 buduje drzewo z objętości bloczków — 2×2 komórki płaskich „daszków" z
  cut-outową sztuką gałęzi (np. `bil` kafle 219/220, `wil` 856/849) i slopowanych bloczków korony nad nimi.
  Bake rozpoznaje te bloki (`tileIsFoliage` po samych pikselach: ciemna oliwkowa zieleń, mniej niż połowa
  nieprzezroczystych pikseli), **wyrzuca całą ich geometrię** (`TruncateCapture`) i stawia w to miejsce jeden
  model `tree_0` na każde 2×2 komórki — na wysokości korony (max poziom bloku), z podstawą na najwyższej
  powierzchni pod spodem. Modele drzew wchodzą do passów cieni (także do mapy cienia top-downu w
  `TopDownLit`) i nie wygasają `FadeAt` (to sceneria, nie sprite postaci). Widok top-down 2D zostaje nietknięty;
- pojazd lub postać **bez** modelu też dostaje billboard zamiast dziury.

Instancje zbierają się podczas rysowania klatki przez grę, a `PortModels3DDraw::Clear()` woła się **po**
narysowaniu modeli w `Hud::DrawGui` — kolejna klatka zaczyna się od pustej listy.

### Peds: rozmiar i kolory ze sprite'a

- **skala** = wysokość rysowanego sprite'a (`mpVisualShape->mHeight`, w komórkach) / (0,422 · 0,70). Rig ma
  0,422 jednostki wzrostu, a sprite to postać widziana **z góry pod ~45°**, więc jego wysokość to wzrost
  pomnożony przez cosinus tego kąta. Dzielenie przez samo 0,422 dawało postać ~40% za niską (0,25 komórki
  zamiast ~0,4, czyli 1,1 m zamiast 1,8 m).
- **kolory** sześciu materiałów (`ped_shirt/pants/skin/hair/shoes/sleeve`) są próbkowane z **tekstury tego
  sprite'a** (`GetSpriteTexture` + paleta). Pasma liczone są względem **sylwetki** sprite'a (obwiednia
  nieprzezroczystych pikseli), nie jego prostokąta: góra = włosy, poniżej twarz, środek = korpus, boki = rękawy,
  dół = nogi i buty. Trzy tryby: dominujący (ubranie), „najcieplejszy" (skóra — czerwona koszulka nie może
  udawać twarzy), „najciemniejszy czytelny" (włosy). Kanały czytane jako **BGRA** (tak paleta idzie do GL).
- każda instancja ma **własną** paletę, więc na jednym ekranie może stać kilku różnych NPC.

### Animacja szkieletowa peds (nowe)

Rig jest w plikach `.glb` (15 kości: Root, Pelvis, Torso, Head, UpperArm/ForeArm .L/.R, Thigh/Calf/Foot .L/.R).
Loader czyta `skins[0]` (lista kości, `inverseBindMatrices`, pozy/obroty/skale węzłów) i dla każdego wierzchołka
`JOINTS_0`/`WEIGHTS_0`; renderer liczy paletę `pose × inverseBind` (`uBones`, do 32 kości), a shader miesza nią
pozycję i normalną. Cykl chodu jest proceduralny i **zależny od prędkości** (tura 230): `PedGait` w `frame3d.cpp`
liczy prędkość z przebytego dystansu (wygładzoną), z niej bierze długość kroku (`swing`, 0 stanie … 1 pełny krok),
udział biegu (`run`, smoothstep między pełnym chodem a biegiem) i **fazę z przebytej drogi**: `faza += dystans /
długość_kroku · 2π`, gdzie długość kroku rośnie z `run` (0,30 → 0,56 → 1,00 komórki na cykl; liczby zmierzone w
grze: postacie chodzą 0,47 / 0,94, biegają 1,89 komórki/s, `REG2_3D_GAITDBG=1` loguje prędkość każdej rysowanej
postaci). Dzięki temu stopa nie ślizga się po drodze, a postać przyspieszając przechodzi przez pośrednie kroki, nie
przeskakuje z klatki chodu na klatkę biegu. Gdy gra trzyma ciało w cyklu chodu/biegu, a ono stoi w miejscu (idzie w
ścianę, obraca się w miejscu, przepycha się w tłumie), dystans nie rośnie i cykl nie miałby czym tykać — wtedy
`PedGait` bierze stan animacji gry (`Char_Anim_state::Walking_0`/`Running_1`): krok jest w miejscu, na tej samej
kadencji co klatki sprite'a (chód: 8 klatek × 0,1 s, bieg: 8 × 1/15 s), a `swing` 0,45 (chód) / 0,80 (bieg) — ciało
nie zastyga w pół kroku, gdy gracz trzyma kierunek w ścianę (tura 246). **Kolana zginają się tylko w jedną stronę** (`max(0, sin)`), łokcie mają
stałe zgięcie + wahanie, tors i głowa delikatnie kołyszą; `run` dodaje dłuższy zamach, wyższe kolana, pochylenie
(pelvis + trzy stawy kręgosłupa = ~19°) i zgięte łokcie. Kość `Hip` dzieli zamach nogi (0,7 hip / 0,3 udo),
`Spine3` dzieli skręt i pochylenie torsu, `Neck2` stabilizuje głowę. Każda postać ma przesuniętą fazę, więc NPC nie
idą w jednym rytmie. Test pozą: `REG2_3D_TESTMODEL=<ped> REG2_3D_TESTWALK=<faza>[,<run>]`.

### Strumień miotacza ognia w TPP (tura 171)

Particle_4C w stanie 31 (miotacz: `ParticleManager::EmitFlameStreamSegment`) chodzi po klatkach
`mDef112BaseSpriteIdx + 73..88` — w top-downie to wysokie, wąskie płomienie rysowane jako sprite'y ekranowe.
W TPP `HideSprite` rozpoznaje je (`IsFlameStreamSprite`) i zamiast litowanego billboardu (czarne karty zasłaniające
strzelca) oddaje do `PortModels3DDraw::AddFlame`: **additive, bez oświetlenia i mgły**, szerokość `0,45·h`,
wysokość `0,62·h` (kolejne cząstki leżą co ~0,1 komórki, więc zachodzą na siebie w jeden ciągły strumień). Pass
płomieni (`uEmissive = 1`, `GL_SRC_ALPHA, GL_ONE`, test głębi włączony, zapis głębi wyłączony) rysuje się **po
modelach**, więc gracz zasłania tylną część strumienia, a ogień nie ocenia się wzajemnie. Pozycje, klatki i liczba
cząstek zostają grze — warstwa 3D zmienia tylko sposób prezentacji. Pociski/eksplozje i cząstki stanów 3–6, 18–20,
36 mają własne ścieżki (bez zmian).

**Broń, cios, rzut, odrzut i skok (tura 156).** `JointAnim` ma teraz klasy broni: `1` pistolet (jedna ręka), `2`
broń dwuręczna (SMG, strzelba, rakieta, miotacz ognia, parowane pistolety — lewa ręka podtrzymuje przód), `3` rzucana
(molotow, granat). Bez broni ręce idą w guard, a `punch` (postęp klatek `Char_Anim_state::Punching_4`, 0..7) prowadzi
cios pięścią; ten sam stan `Punching_4` gra odtwarza przy rzucie i wtedy prawa ręka idzie w zamach za głowę
(`pWind`) i wyrzut nad ramieniem (`pExt`). Odrzut (`recoil`) wygina łokcie i cofa bark: `frame3d` wyprowadza go z
skoku `Weapon::mReloadTimer` (strzał to nagły wzrost licznika), a miotacz ognia i shocker drgają, dopóki trzymany
jest spust. `attack` to `Ped::mBf21C.bAttacking` (celowanie/strzał), a przy ładowaniu rzutu `Player::GetThrowCharge() > 0`
podnosi rękę. Skok to `Char_Anim_state::Jumping_5` (klatki 0..8, `t = (frame+1)/9`), a skok przez auto rozpoznaje
`mForceTopLayer` albo kolizja z autem (`mCollidedEntityType == 1`) — nie `mJumpOverTimer`, który otwiera też zwykły
skok przy ścianie.

**Model broni w dłoni (tura 246).** Postacie z bronią miały podniesioną pustą rękę — teraz broń jest model 3D
przypięty do kości dłoni. `tools/blender/build_weapon.py` buduje cztery bryły w pozie restowej riga pieszego (dłoń
`Hand.R` w `(-0,062, 0,164, 0)`, lufa wzdłuż `-Y`, `-Z` to przód postaci): `assets/models/weapons/wpn_0.glb` pistolet,
`wpn_1.glb` broń długa (SMG/strzelba/rakieta/miotacz), `wpn_2.glb` butelka (molotow), `wpn_3.glb` granat; materiały
`wpn_metal` (połysk), `wpn_dark`, `wpn_grip`, `wpn_wood`, `wpn_bottle`, `wpn_rag`, `wpn_grenade`. Loader taguje
`wpn_` jako `mKind = 6`, `PortModels3D::FindWeapon(variant)`; `frame3d.cpp` wybiera wariant z
`Ped::mSelectedWeapon->GetWeaponType()` (pistolet/shocker/silence/dual → 0, SMG/strzelba/rakieta/miotacz/pałka → 1,
molotow → 2, granat → 3) i podaje go jako nowy argument `AddPed(..., int weaponModel)`. Rysowanie
(`models3d_draw.cpp`): shader ma `uAttach` i `uAttachMatrix` — gałąź `uAttach` kładzie wierzchołki broni macierzą
kości dłoni (`BuildBones` zwraca `out[Hand.R]`, czyli `pose × inverseBind`, rest → poza w przestrzeni modelu) zamiast
skinningu, więc broń siedzi w pięści i idzie z ramieniem (carry, celowanie, odrzut, rzut). Ta sama ścieżka rysuje
broń w cieniach i w przebiegu lamp; leżący (prone) pieszych broń nie dostają. Kolory z materiałów modelu (bez
tekstur, `uHasTexture = 0`), `wpn_metal` z podbitym `uSpecStrength`. Test: `REG2_3D_GIVEWEAPON=<typ>` (0 pistolet,
1 SMG, 4 molotow, 5 granat) i zrzuty TPP z boku/celu.

### Auta: sprite z pamięci gry rzutowany na model w rendererze

Modele aut w `.glb` **nie zawierają żadnego UV ani układu sprite'a** (`TEXCOORD_0` to same `-1`, czyli „brak
arkusza”): geometria i nazwy materiałów (`car_paint`, `car_glass`, `car_trim`, `car_chrome`, `car_lamp`,
`car_lamp_rear`, …), nic więcej. Materiały o tym samym stanie shadera są scalane już w `build_car.py` (tura 171):
`car_tyre`/`car_underbody` → `car_trim` (slot ciemny) i `car_rim` → `car_chrome` (slot jasny) — 83 auta mają
**828** prymitywów zamiast 1057 (średnio 10 zamiast 12,7, max 14 zamiast 17) przy tych samych 126 296 trójkątach. Dzięki temu oryginalne assety nie są kopiowane do plików modeli.

Renderowanie (`models3d_draw.cpp`):

- **shader** (`PlanUv`) liczy UV w czasie rysowania z pozycji i normalnej w przestrzeni modelu: wierzch czyta
  sprite jako plan (dach/maska/bagażnik), boki biorą połowę szerokości sprite'a od progu do linii dachu, a przód
  i tył — pasmo krawędzi sprite'a. Sprite dostają materiał `*paint*` **oraz `*glass*`**: szyba czyta własne piksele
  szyby ze sprite'a, ale w 55 % ściągnięte do ciemnego koloru szyby (`uColour`), bo szyba modelu jest dłuższa niż
  pasmo, które na nią artysta narysował — rozciągnięta na maskę musi czytać się jako szkło, nie jako lakier. Opony,
  felgi, chrom i lampy zostają na swoich materiałach. Od tury 183 szkło na wierzchu nie zależy już od prostokątnego
  pasma: shader czyta **mapę klas per-pixel** sprite'a (`uClassTex`, jednostka 10; R = szkło, G = lakier), więc
  szyba jest tam, gdzie art narysował szkło — także na rozdzielonych szybach i na szklanym dachu Schmidta.
- **tekstura** to sprite pobrany wprost z gry (`GetSpriteTexture` z `mPaletteType`/`mRemap` instancji, czyli z
  kolorem z pamięci gry — każda instancja ma swój remap), a prostokąt sztuki i tło liczy `SpriteTexture()` z
  pikseli sprite'a (obwiednia alfa + wcięcie 0,75 px); footprint auta (w/h w komórkach) idzie z tabeli gry
  (`car_info.w/h`), wysokość z granic modelu.
- **analiza lakieru pixel po pixelu (tura 180)**: sprite'y aut mają wypalone odbicia, więc dominujący kolor
  prostokąta karoserii często był bielą/beżem zamiast lakieru. `AnalyzeCarSpritePaint` w `models3d_draw.cpp`
  (i zgodne z nim narzędzie `tools/spritemap.py`) dzieli piksele na k-means k=5 (inicjalizacja kwantylami
  luminancji), wybiera medianę klastra lakieru i normalizuje teksturę planu/boków/przodu do bazy lakieru z
  zachowanym high-passem detali; `CarPaintSample` podaje ten sam kolor `ReadCarLook`owi. **Tura 183**: klasyfikacja
  per-pixel (także w `tools/spritescan.paint_layers`) wymaga dodatkowo min. 60 % nasycenia lakieru, więc ciemne,
  neutralne szkło nie jest już mylone z lakierem i nie zostaje przemalowane na kolor karoserii; ta sama analiza
  buduje mapę klas (R = szkło, G = lakier) wysyłaną jako tekstura `GL_NEAREST` w oryginalnej rozdzielczości sztuki.
  `REG2_3D_CARPAINT=0` zostawia surowe piksele do A/B, `REG2_3D_CARPAINTDBG=1` loguje `[carpaint]` (rozmiar, baza,
  normalizacja).
- **kolory materiałów**, gdy sprite nie pokrywa fragmentu: cztery kolory z tego samego sprite'a —
  lakier / ciemny (opony, szyby, trim) / jasny (chrom, lampy, felgi) / czerwony tylnych lamp (`kReddest` z tylnego
  pasma). Mapowanie po nazwie materiału (`CarSlot`).
- **skalowanie tekstury w locie** (`CarTextureExact` / `CarTextureTier` + `UploadSpriteTextures`, tura 168,
  przerobione w turze 171): sprite auta to 64 texele na komórkę, a auto z półtorej komórki zajmuje kilkaset pikseli
  ekranu — jedna stała skala nie pasuje i do małego buggy z bliska, i do autobusu w oddali. `SpriteTex` trzyma
  oryginalne piksele sztuki (oraz wycięte z nich pasma rim/end), a `EnsureSpriteEntry` tworzy wpis bez uploadu;
  przed pętlą modeli pass koloru wybiera **jedną** skalę na sprite na klatkę z największego zapotrzebowania
  (`px/cell · planHeight / rozmiar_sztuki`, z odległości oka, `mTanHalfFov`, wysokości viewportu i `mPlanHeight`)
  spośród **wszystkich** instancji noszących ten sprite — próg **2× / 4× / 8×** z histerezą (2→4 > 2,4; 4→2 < 1,45;
  4→8 > 4,8; 8→4 < 3,2) i limitem 2048 px na dłuższą krawędź. **Tura 185**: progi są o pół kroku wcześniejsze niż
  wcześniejsze 3,3/6,6 (auto o 300 px wysokości dostawało wcześniej 4× z 56-pikselowego sprite'a, czyli było
  powiększane liniowo i rozmyte), a tekstura upscalowana ma `GL_TEXTURE_LOD_BIAS = −0,5`, żeby trilinear nie
  wciągał pół poziomu mipmapy, gdy auto jest tylko nieco mniejsze od uploadu. Wcześniej decyzja była per instancja na współdzielonym
  wpisie i histerezę nadpisywały progi bazowe: dwa auta tego samego typu w różnej odległości mogły przebudowywać
  teksturę w tę i z powrotem co klatkę. Passy cieni nie dotykają tekstur (shader w nich nie próbkuje). `UpscaleLanczos`
  ma **precomputed wagi per faza** (skala całkowita = `scale` wzorców wag) i wiersz źródła w floatach premultipli —
  zero `sin()` w pętli (tura 171: 4× ~8 ms zamiast ~27 ms, 8× ~29 ms zamiast ~107 ms na sprite 124×128).
  `UploadSpriteTextures` podmienia teksturę planu, rim i end pod tym samym kluczem; `PlanUv`/`uPlanRect`/`uPlanTexel`
  zostają w jednostkach oryginalnej sztuki. `REG2_3D_CARTEXSCALE=<1..8>` wymusza stałą skalę,
  `REG2_3D_SPRITEUPSCALE=<1..4>` wyłącza dobór w locie (A/B), `REG2_3D_CARTEXDBG=1` loguje zmiany.
- **culling instancji w passie koloru (tura 171)**: `GpuModel` trzyma sferę otaczającą model (w osiach lokalnych
  levelu); instancja, której sfera jest za okiem lub poza stożkiem kamery, albo która wypada z zasięgu gry
  (`FadeAt = 0`, ≥ 10,6 komórki), nie idzie do sterownika w ogóle (passy cieni nadal rysują wszystkie, żeby cień
  nie znikał). Pętla czyta też `getenv` raz (cache statyczny) zamiast per instancja/materiał.
- przy starcie log mówi, czy każde auto z tabeli gry ma model: `car models: 83 vehicles in the table, 0 without
  a model`; brak modelu w ruchu też zostaje w logu (`car model N has no 3D model`).

Czego ten potok **jeszcze nie ma**: cieni pod modelami (cieniowanie z mapą cieni), wody, cząstek deszczu, modeli
obiektów i pickupów. Widok top-down jest nietknięty — gra rysuje go jak dotąd (sprawdzone: 0 kompozycji,
0 instancji, sprite'y na miejscu).

### Auta w TPP: syreny, szyby na drzwiach, wieżyczki (tura 190)

* **Syreny tylko po włączeniu.** `Car::AreEmergencyLightsOn()` trafia przez `AddCar(..., bool siren)` do
  `Instance::mSiren`; beacony (`car_beacon_red/blue/amber`) bez aktywnej syreny są ciemną soczewką, migają i
  świecą tylko gdy pojazd odpali syrenę. Uprzywilejowane auta zaparkowane na ulicy nie błyskają już bez powodu.
* **Szyby na drzwiach.** W `tools/blender/build_car.py` `loft()` liczy pas `extra_levels` z własnej wysokości
  ścianki (środek ściany między poziomami), więc pas `belt..win_top` działa niezależnie od próbek krzywej
  (vany/busy/trucki/traktory odzyskały boczne szkło); szklarnia `build_threebox` ma `extra_levels=(belt,
  roof_rail)` i szkło boczne to cała ściana szklarni między słupkami — szyba na drzwiach nie jest już 1 cm paskiem.
* **Wieżyczki.** Tank (kopuła + lufa), Fire Truck (działko wodne na drabinie) i Armed Land Roamer (km na dachu) mają
  geometrię w materiałach `car_paint_turret` (baza = pivot), `car_trim_turret`, `car_chrome_turret`. Renderer
  (`models3d_draw.cpp`: `uTurretAngle`/`uTurretPivot` w vertex shaderze, `GpuMesh::mTurret`) obraca te meshe wokół
  pivota o kąt z `Instance::mTurretAngle`; `frame3d.cpp` czyta go z `mOffsetRot` przyczepionego sprite'a gry
  (`tank_cannon_148`, `water_cannon_114`, `248` — `Car::HandleRoofTurretRotation` / `PortTwinStick::AimTurret`) i
  ukrywa ten sprite, żeby nad dachem nie wisiał drugi billboard. Hook testowy: `REG2_3D_TESTTURRET=<rad>`.

### Miękkie cienie księżyca i ambient nocny (tura 190)

`frame3d.cpp` trzyma mapę kierunkową włączoną także w nocy (`SetSunShadowsEnabled(true)` i
`SetNight(1 - sSunDayWeightEased)`); `uShadowSoft = 1 + 3*night` rozszerza jądro PCF `ShadowTaps`, a nocne
`uShadeLo` (0,82) trzyma cień płytki — księżyc rzuca rozproszony cień, latarnie dalej mają własne, ostre mapy
perspektywiczne. `uNight` wchodzi też do `SceneAmbient` (chłodniejsze odbicie od ulicy w nocy).

### Passy cieni bez shadera świateł, światła mapy w top-down, animacja V (tura 193)

* **Depth-only w passach cieni.** `world3d.cpp` ma osobny program pary VS/FS (`kDepthVS`/`kDepthFS`,
  `sDepthProgram`, `uDepthShadowPass`, `uDepthAlphaTest`): wierzchołki tylko rzutują (`ProjectLight`/`ProjectLamp`),
  fragment robi wyłącznie alpha test kafli-cut-outów (płot, rusztowanie). `PortWorld3D::Draw` wybiera go, gdy
  `PortPass3D::ShadowPass()` lub `LampShadowPass()` (własna pętla batchy z kulistym cullingiem), zamiast puszczać
  pełny shader świata (128 świateł dynamicznych, woda, odbicie, PCF) z wczesnym `return` — w tym passie GPU wieszało
  się (`amdgpu ring gfx_0.0.0 timeout`, abort w Mesa).
* **Światła mapy w top-down.** Siatka świetlna top-down (`uLightCell`/`uLightIndex`) siedzi na jednostkach
  tekstur 5 i 6 (`kLightCellUnit`/`kLightIndexUnit`), a shader modeli 3D wiązał na jednostce 5 swoją teksturę
  klasy sprite'a (`uClassTex`) — po passie 3D `LightSum` czytał cudzą teksturę: światła mapy dawały zero, a gdy
  na jednostce została klasa sprite'a auta (TPP, kafelki rysowane pod obrazem 3D), `range.y` z losowych bajtów
  zapętlało pętlę `LightSum` na miliardy iteracji i wieszało GPU (`amdgpu ring gfx_0.0.0 timeout`). Teraz
  `uClassTex` jest na jednostce **10**, `GLRenderer::Flush` wiąże `mLightCellTex`/`mLightIndexTex` przy każdej
  odbudowie stanu sceny (także w TPP), a `LightSum` ma osłonę: `range.y > MAX_LIGHTS` albo koniec poza teksturą
  indeksu → zero. Nocą w top-down widać kolorowe kręgi świateł mapy z cieniami latarni. **Tura 243**: to samo
  wróciło po przepisaniu renderera top-downu — shader modeli kładł na jednostce **5** teksturę detalu (`uDetail`,
  `sDetailTex` 128×64), więc `LightSum` czytał ją jako `uLightCell` i wieszał GPU przy pierwszym prymitywie z 9
  światłami (przejście na siatkę, u steru `REG2_3D_TDLIGHTDBG` widać `bound5=16` przy `mLightCellTex=1`);
  jednostki **5 i 6 są zarezerwowane dla siatki świetlnej** (`uClassTex` 10, `uDetail` 11), `Flush` wiąże 5/6
  w odbudowie stanu, a osłona `LightSum` (define `LIGHT_INDEX_HEIGHT`) znów jest w shaderze.
* **Dach Schmidta (car_036)** — ćwiartka kuli (przednia szyba) → pół walca (drzwi) → pół stożka **do końca
  auta**, o proporcjach zmierzonych ze sprite'a (nadwozie szklarni 0,60 połowy szerokości ciała): `arch_section()`
  + `loft_dome(..., section_of=...)` w `tools/blender/build_car.py` (blok `teardrop` + `tail_sink()`).
  Drzwi podnoszone (`DOOR_SWINGS`) nie biorą zakresu z klatek artu (tam widać panel nad maską) — z tabeli gry,
  więc klamki siedzą na drzwiach, nie na błotniku.
* **Samocień modeli** — passy cieni słońca/księżyca rysują modele z `glCullFace(GL_FRONT)` (mapa trzyma dalszą
  stronę), jak passy lamp: model nie rzuca już cienia na siebie (w nocy szeroki PCF zamieniał to w plamy).
* **Animacja przejścia V.** `BuildCameraBasis()` (wydzielone z `BuildCamera`) + `SwoopCamera()` w `frame3d.cpp`:
  kamera startuje w pozie widoku z góry (13 komórek nad postacią, patrzy w dół, północ u góry — orientacja 2D)
  i w 0,60 s nurkuje do kamery TPP (poza top-down = pionowo z 4,8 komórki — dopasowana do obrazu 2D; obrót
  krótszą stroną razem z resztą ruchu, na tym samym eased clocku; blend yaw/pitch/dystans, podwójny smoothstep,
  lekki puls FOV).
  Powrót: kamera 3D najpierw wjeżdża w górę, dopiero potem widok przełącza się na top-down. Przełączniki:
  `REG2_3D_NOSWOOP=1` (bez animacji), `REG2_3D_VKEYAT=<klatka>[,...]` (skryptowane wciśnięcie V),
  `REG2_3D_SWOOPDBG=1` (kamera każdej klatki w logu).
  **Baza przy pionie (tura 199):** `BuildCameraBasis` nazywa `right` dla kamery patrzącej prosto w dół jako
  **granicę** `worldUp × fwd` przy pitch → −π/2 z góry, czyli `(−cos yaw, sin yaw, 0)` (i `up = (sin yaw, cos yaw,
  0)`) — wcześniejszy znak był odwrotny, więc wyjście z pionu obracało obraz o 180° (szarpnięcie w pierwszej
  klatce po `V`). Północ na górze to w tej konwencji `kTopDownYaw = π`; `SwoopCamera` startuje z tego kąta i
  blenduje `delta = wrap(yaw − kTopDownYaw)`, a `REG2_3D_TOPDOWN3D` ustawia `sYaw = kTopDownYaw` (oba audity
  pokazują mapę tak jak obraz 2D).

## Build (Linux, clang)


```sh
sudo pacman -S unshield            # wymagane przez gta2setup
tools/build3d.sh                   # CMake -> reG2-3D/build-cmake, runtime -> reG2-3D/build
cd "../GTA2 DATA" && ../reG2-3D/build/reg2
```

`tools/build3d.sh` wylicza ścieżki z własnego położenia (przenośny checkout), konfiguruje `port/` w osobnym
katalogu CMake (`build-cmake`: cache, nagłówki generowane, biblioteki statyczne, obiekty) i buduje `reg2`
oraz `reg2_assets`. Katalog runtime `build` zawiera tylko minimum: `reg2`, biblioteki runtime (jeśli build
je obok kopiuje) i `assets/` (`models/`, `atlases/`). Oba leżą w `reG2-3D/`, więc folder nad forkiem ma tylko kod
i dane gry. Do `GTA2 DATA/` build (**i gra**) nic nie pisze — dane gry są tylko czytane. Ta sama zmiana dla
ręcznego CMake:

```sh
cmake -S port -B build-cmake -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/port/toolchain-linux64-clang.cmake -DGTA2_UPDATE_CHECK=OFF \
      -DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$PWD/build \
      -DCMAKE_LIBRARY_OUTPUT_DIRECTORY=$PWD/build \
      -DREG2_RUNTIME_DIR=$PWD/build
cmake --build build-cmake -j$(nproc)
```

Nasza część build-a (źródła 3D, `find_package(ZLIB)`, kopiowanie assetów) jest w `port/cmake3d.cmake`,
wciąganym jedną linią z `port/CMakeLists.txt` — plik upstream zostaje bez zmian poza tą linią.

Build **tylko** z `port/CMakeLists.txt` — korzeniowy `CMakeLists.txt` to build matchingowy pod MSVC.
Toolchain musi być clang: gcc nie zna `-fasm-blocks` / `-fno-autolink`.

**Toolchain z repozytorium jest obowiązkowy.** `-Wl,--no-dependent-libraries` i `-Wl,--error-limit=0` (opcje przy
linkowaniu nie-Windows) są opcjami **lld**, a `port/toolchain-linux64-clang.cmake` dodaje `-fuse-ld=lld`. Bez niego
linkowanie systemowym `ld` kończy się na `unrecognized option '--no-dependent-libraries'`.

**Assety 3D (modele, arkusze runtime i specy) mieszkają w `reG2-3D/assets/`** — modele w
`assets/models/{cars,peds,objects,vegetation}/*.glb`, arkusze `assets/atlases/{car,ped}.rgba` i specy w
`assets/specs/{cars,peds}/`. To jedyne miejsce, w którym się je edytuje: `cmake --build` (`reg2_assets`) kopiuje
to, co się zmieniło, do `<runtime>/assets` (obok binarki `reg2`; `assets/models` i `assets/atlases`) oraz do
`../GTA2 DATA/addons` (folder obok builda, jeśli jest). Loader czyta `assets/models` lub `addons/models` rekurencyjnie,
więc podkatalogi kategorii są przezroczyste.
Arkuszami ładowanymi w grze są wyłącznie `car.rgba` i `ped.rgba`; pozostałe strony atlasów autorskich
(`car_body*`, `ped_stand*`, `*_lie*`, `code_obj*`, `map_obj*`, `font*`, `user*`, `damage*`) są potrzebne tylko
narzędziom pomiarowym i regeneruje się je z danych gry (`REG2_3D_DUMPATLAS` → `tools/build_atlases.py --out
"GTA2 DATA/addons/atlases"`). Katalog `dumped/` jest lokalnym katalogiem roboczym (ignorowany przez git).

**Wszystkie modele (auta, peds, drzewa/krzaki) buduje Blender** z danych pomiarowych w `assets/specs/`:

```sh
python3 tools/build_models.py --atlases "../GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json
```

`assets/specs/cars/car_spec_NNN.json`, `assets/specs/peds/ped_spec.json` i `assets/specs/cars/cars.json` są w repo, więc
pojedynczy model można przebudować bezpośrednio z Blenderem (`build_car.py`/`build_ped.py`/`build_tree.py`), a
`build_models.py` służy do przeliczenia specyfikacji ze sprite'ów (wymaga wcześniej wygenerowanych stron atlasu).

Sterownik robi po kolei: `tools/peds.py --dump-spec` → `assets/specs/peds/ped_spec.json` (poza, budowy),
`tools/cars.py --dump-spec assets/specs/cars` (spec na każde z 83 aut ze sprite'a), potem równolegle
`tools/blender/build_ped.py`, `build_car.py`, `build_tree.py` → `assets/models/{cars,peds,vegetation}/` (91 buildów).
`tools/cars.py --check` nadal mierzy IoU sylwetki modelu i sprite'a; `tools/trees.py` i `tools/lamps.py` już nie
istnieją — kształty drzew i krzaków żyją w `build_tree.py`, a latarnie to sprite'y gry (modeli nie mają).
Wycięte pokrywy obiektowe (lampy na ścianach, daszki, znaki, kable) są w 3D **płasko jak w top-downie** (tura 174
usunęła `StandUpObjectLids`; wcześniejsza reguła stawiała je pionowo na ścianie i obracała o 90°).

**Zależności:** SDL3 ≥ 3.4, libarchive, unshield, **zlib** (`pass3d.cpp` pisze PNG: `compress2`; CMake robi
`find_package(ZLIB)` dla `NOT WIN32` i linkuje `ZLIB::ZLIB` do `gta2gl`), Mesa/sterownik GL.

**Wariant z ASAN** (UAF, crashe przy wyjściu; tura 42 znalazła tam przyczynę crasha `exit()`, tura 55 —
przepełnienie `sLights`). Katalog buduje się **na żądanie** i nie jest trzymany na dysku: w turze 57 usunięto
wszystkie stare buildy i został sam `build` (~24 MB). Komendy do odtworzenia ASAN-a:

```sh
cmake -S port -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/port/toolchain-linux64-clang.cmake -DGTA2_UPDATE_CHECK=OFF \
      -DCMAKE_CXX_FLAGS="-fsanitize=address -fsanitize-recover=address -fno-omit-frame-pointer" \
      -DCMAKE_C_FLAGS="-fsanitize=address -fsanitize-recover=address -fno-omit-frame-pointer"
cmake --build build-asan -j$(nproc)      # ~184 MB, na wskazanie: rm -rf build-asan
# ASAN_OPTIONS=detect_leaks=0:alloc_dealloc_mismatch=0:halt_on_error=0
```

**ASAN na Windowsie:** AddressSanitizer jest wspierany (MSVC x64 `/fsanitize=address`, clang-cl z
`libclang_rt.asan`), ale **nie w tym zestawie**: build Windowsowy to cross-kompilacja `i686-w64-windows-gnu`
(`toolchain-mingw32-clang.cmake`, 32-bit), dla której nie ma runtime'u ASAN w toolchainie. Wersja MSVC/clang-cl
natywnie na x64 powinna się zbudować z `/fsanitize=address` (wymaga CRT `/MD`, bez `/RTC`). Na Windowsie bez ASAN
do łapania crashe'y służy build `RelWithDebInfo` + `llvm-symbolizer` (folder `build-3d-dbg` na maszynie Windows).

`alloc_dealloc_mismatch=0` jest konieczne (`crt_stubs.cpp` podmienia `operator new` na `crt::malloc`), a
`-fsanitize-recover=address` — bo bez niego pierwsze zgłoszenie w kodzie gry (`KeyboardLayout::GetLayout`,
`DrawTextureScaled` — zgodne z oryginałem) kończy proces przed wyjściem.

### Build na Windows (MSYS2 clang64, obok linuksowego)

```sh
pacman -S --needed mingw-w64-clang-x86_64-toolchain mingw-w64-clang-x86_64-cmake \
    mingw-w64-clang-x86_64-ninja mingw-w64-clang-x86_64-sdl3 mingw-w64-clang-x86_64-libarchive
cmake -S port -B build-3d-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL3_DIR=/clang64/lib/cmake/SDL3 \
      -DGTA2_UPDATE_CHECK=OFF "-DCMAKE_CXX_STANDARD_LIBRARIES=-lz -luuid -lole32"
cmake --build build-3d-win -j8
```

Potrzebny jeszcze statyczny `unshield` (MD5 przemianowane na `unshield_MD5*`, jak w `port/packaging/deps.sh`).
`GTA2_UPDATE_CHECK=OFF` — vendored `naett_win.c` nie kompiluje się na clang 23; `-lz -luuid` — brakujące
zależności `libunshield.a` i `IID_IUnknown`. Uruchomienie i wyniki: `STATUS-3D.md`.

**Buduje się katalog `port/`, nie katalog główny repozytorium.** Główny `CMakeLists.txt` to projekt dekompilacji
dla Visual Studia (`add_subdirectory(3rdParty/GTA2Hax)`, cele MSVC, `ENABLE_LANGUAGE(ASM_MASM)`) — skonfigurowany
na clangu wywali się na `3rdParty/GTA2Hax` i na `${MSVC_VERSION}`, i **nie zawiera tego portu**. Objaw pomyłki:
`reg2.exe` bez zmian zachowania mimo przebudowy.

Zestaw do dystrybucji (to, co leży w `build-3d-win` po oczyszczeniu): `reg2.exe`, `SDL3.dll`, `libarchive-13.dll`
i jego zależności (`libb2-1`, `libbz2-1`, `libiconv-2`, `liblz4`, `liblzma-5`, `libz-1`, `libzstd`) oraz
`NOTES.txt` z komendą przebudowy. Katalog nie zawiera plików pośrednich — po skopiowaniu `reg2.exe` trzeba
skonfigurować projekt od nowa.

## Zasoby (addons)

```
reG2-3D/assets/models/cars/              83 auta (car_NNN.glb) + index.json (mapowanie dla narzędzi)
reG2-3D/assets/models/peds/              3 peds (ped_000/158/316.glb) + ped_index.json
reG2-3D/assets/models/objects/           obj_0.glb (budka telefoniczna), obj_170.glb + obj_255.glb (sygnalizacja świetlna)
reG2-3D/assets/models/vegetation/        3 drzewa (tree_0..2.glb), 2 krzaki (bush_0..1.glb)
reG2-3D/assets/atlases/car.rgba          arkusz sprite'ów aut czytany wprost przez renderer 3D
reG2-3D/assets/atlases/ped.rgba          arkusz sprite'ów pieszych czytany wprost przez renderer 3D
reG2-3D/assets/specs/cars/               cars.json, car_spec_NNN.json, car_anatomy.json, doors.json, sections_prior.json
reG2-3D/assets/specs/peds/               ped_spec.json
build/assets/                              wynik `reg2_assets`: models/ (z podkatalogami) i atlases/ obok reg2
GTA2 DATA/addons/                        kopia do danych gry: models/ (z podkatalogami) i atlases/
```

Loader czyta `addons/` obok `data/` albo runtime'owe `assets/` obok binarki; brak = gra działa jak dotąd (sprite'y 2D). Strony atlasów autorskich
(`car_body*`, `ped_stand*`, `*_lie*`, `car_door*`, `damage*`, `code_obj*`, `map_obj*`, `font*`, `user*`)
i manifesty prostokątów są generowane z danych gry przez `REG2_3D_DUMPATLAS` + `tools/build_atlases.py` i nie są
trzymane w repozytorium (katalog `assets/atlases` poza dwoma plikami `.rgba` jest w `.gitignore`).

Arkusz klatek **gracza** (do oglądania / wizualizacji modelu, nie ładowany przez grę) robi
`python3 tools/player_atlas.py --dump /tmp/gta2-atlas` (piksele wprost z `REG2_3D_DUMPATLAS`) albo
`--atlases "GTA2 DATA/addons/atlases"` → `assets/player-atlas/` (`player_native.png`, `player_labelled.png`,
`player_anims.png`, `manifest.json`): 158 klatek bloku `character_1` (indeksy `ped` 158..315) **w remapie 25
(`ped_remap_player`) — stroju gracza, czarny T-shirt z gołymi ramionami**; remap 0 to ta sama postać w długich
rękawach, a sprite'y `user` to HUD. Płatki bloku to animacje (`offset` = początek, `mAnimationFrame` = klatka),
kierunek obraca silnik (`Sprite::mRotation`) — nie ma siatki 8 kierunków.

## Tekstury modeli: sprite'y gry przez UV planu

Model nie nosi w `.glb` żadnych tekstur ani obrazów: górne powierzchnie aut i postaci sample'ują oryginalny
sprite gry przez UV planu (arkusze `car.rgba`/`ped.rgba`), a boki, koła, szyby i elementy stalowe dostają kolory
materiałów z tabeli specyfikacji (te same sloty, którymi gra maluje sprite'y). Przebudowa modelu z gotowego
specu nie wymaga atlasów; do ponownego pomiaru sprite'ów (`tools/cars.py`, `tools/modelsheet.py`) trzeba
wygenerować strony autorskie poleceniem:

```sh
REG2_3D_DUMPATLAS=/tmp/gta2-atlas ./reg2          # zrzut stron z gry
python3 tools/build_atlases.py --dump /tmp/gta2-atlas --out "GTA2 DATA/addons/atlases"
```

### Ubrania peda: warstwy i looki

Model pieszego (`tools/blender/build_ped.py`) ma **wszystkie warstwy ubrania naraz** — renderer rysuje tylko te,
które nosi outfit danego looku (`Instance::mOutfit`, bity `PedOutfitBits` w `models3d_draw.hpp`; filtr `PedWears`):

| materiał (warstwa) | bit outfit-u | slot koloru |
| --- | --- | --- |
| `ped_sleeve_long` / `ped_sleeve_short` / `ped_skin_arm` | brak `kPedShortSleeves`+`kPedBareArms` / `kPedShortSleeves` / zawsze | `sleeve` / `sleeve` / `skin` |
| `ped_vest`, `ped_vest_strap`, `ped_vest_pouch` | `kPedVest` | `vest` (nowy) |
| `ped_belt`, `ped_pouch`, `ped_holster`, `ped_gloves` | `ped_belt` zawsze; reszta `kPedDutyBelt` / `kPedGloves` | `gear` (nowy) |
| `ped_shoes_low` / `ped_shoes_boot` | brak `kPedBoots` / `kPedBoots` | `shoes` |
| `ped_pants_pocket` | `kPedCargoPants` | `pants` |

Outfit i paletę wybiera `port/src/ped_looks.hpp` (`PortPedLooks::Of(blockBase, remap)` — blok ciała 0/158/316 + look
`ped_remap_enum`): gracz (blok 158, look 25) = pełny zestaw z renderu (`docs-3d/reference/hero-3d-target.png`) z jego
paletą, policja/armia = pas/buty, looki „short sleeve" = krótki rękaw. Kolory pozostałych looków `ReadPedLook`
próbkuje z klatki 0 sprite'a **własnego bloku** (nie sprite 0 typu); gdy pas rękawa to sama skóra, rękaw dostaje kolor
skóry (`kPedBareArms`). Podgląd jednej bryły bez gry: `tools/render_model.py assets/models/peds/ped_158.glb`, a w
grze `REG2_3D_TESTMODEL=<indeks modelu peda> REG2_3D_TESTPED=<remap>`.

**Tkanina, szkielet i pozy leżące (tura 225).** Shader modeli ma nowy uniform `uCloth`: splot i ziarno w przestrzeni
modelu, fałdy, przyciemnienie ku ziemi i ~10 % ciemniejsza tkanina (`uCloth = 1` dla shirt/pants/sleeve/vest/gear,
0,55 dla butów, 0 dla skóry/włosów/oczu) — paleta sprite'a daje osiem płaskich kolorów, a 16×18 px nie pomieści
splotu. Szkielet ma **27 kości** (tura 230: `Spine3` między `Spine2` a `Chest`, `Neck2` nad `Neck`, `Hip.L/.R`
między `Pelvis` a `Thigh`; tors dzielony na cztery lofty, górna pierścień uda na `Hip`, górny pierścień szyi na
`Neck2`), a shader bierze `uBones[32]`. Upadek ma kierunek i pozę: `Instance::mProneDir` (0 na twarz, 1 na plecy) i `mPronePose`
(0 symetryczny rozrzut, 1 skręcony), `ProneAnim` podnosi ręce nad głowę z łokciami na zewnątrz i rozrzuca nogi tak,
jak rysują sprite'y `+72`/`+80`/`+156`/`+157`; `frame3d.cpp` czyta kierunek z **własnego sprite'a** pedsa (offset w
bloku), a w trakcie klatek upadku z `mAnimationState` (`Knocked_Down_Hit_Front_15` → w tył, `Hit_Behind_16` → w
przód), z postępem z klatek gry. Test: `REG2_3D_TESTPRONE=<fall>[,<0|1 back>[,<0|1 twist>]]`.

## Autoring modeli w Blenderze (jedyny sposób na obiekty i pickupy)

Modele powstają w Blenderze i **wrzuca się je do kategorii w `assets/models/`** (a kopia runtime trafia do `addons/models/` lub `assets/models/`; `cars/`, `peds/`, `objects/`, `vegetation/`) — loader ich nie generuje, tylko czyta.

| zasada | dlaczego |
| --- | --- |
| nazwa `wpn_N.glb` (tura 246) | broń w dłoni pieszego (0 pistolet, 1 broń długa, 2 butelka, 3 granat), autoring w pozie restowej riga (`tools/blender/build_weapon.py`); loader taguje `wpn_` jako `mKind = 6` |
| nazwa `obj_NNN.glb` | `NNN` = slot obiektu, o który pyta hook sprite'ów w `frame3d.cpp` (`obj_0` = budka telefoniczna, `obj_170`/`obj_255` = sygnalizacja świetlna). Loader taguje po nazwie: `car_` = auto, `ped_` = pieszy, `obj_` = obiekt, `tree_`/`bush_` = roślinność |
| jednostki: **1 komórka = 1.0**, Z do góry | gra ma X/Y na ziemi, Z w górę; budka to **0,453 szer. × 0,39 głęb. × 0,446** komórki (tura 172: obrót telefonu o 90° zamienia boki sztuki) — obrys nieprzezroczystej sztuki sprite'a (25 × 29 px z kanwy 32 × 30 = 0,50 × 0,47), a pieszy w 3D ma 0,36 komórki wysokości; budka jest o ~1/4 wyższa od postaci i mieści się w kolizji obiektu |
| origin w środku podstawy | model staje w miejscu sprite'a, więc pivot = punkt kontaktu z ziemią (dolne wierzchołki na `y = 0`) |
| normalne przeliczone | culling idzie z winding, więc odwrócona wyspa = niewidoczna ściana |
| materiały nazwane, `baseColorFactor` ustawiony | shader bierze kolor z materiału; `booth_frame`/`booth_handset` (slot 0/3) i `traffic_lamp` (slot 2) dostają kolor z sprite'a w locie (`AddObject`, `ObjSlot` w `models3d_draw.cpp`) |
| eksport: **glTF Binary (.glb)**, `export_apply=True` | loader czyta tylko `.glb` z jednym chunk-iem BIN |

**Traffic lights** (turn 240, reshaped in turn 247): `tools/blender/build_traffic_light.py` — `obj_170.glb`
(276 tri: the housing 0.344 × 0.312 × 0.14 with a visor, a lighter inset face panel, a bottom lip and a back
mounting plate; materials `traffic_body`, `traffic_panel`, `traffic_dark`, `traffic_steel`, `traffic_steel_dark`,
`traffic_lens_red|amber|green`) and `obj_255.glb` (120 tri: the lit lens, material `traffic_lamp`, colour from the
instance and emission `uGlow`/`uGlowColour`). Both game objects sit at `zpos + 2`, the sprite's own base, so the
housing's origin is that base and the head stands `y = 0…0.32`. **No post**: the game's signal hangs on the
overhead gantry, and the pole the model used to carry (two cells down to the street plus a plinth) stood in the
middle of the road under every gantry signal — turn 247 dropped it. The three lenses sit at `y = 0.0625` in slots
`x = −0.09375 / 0 / +0.09375` (red / amber / green from the driver's left) with radius **0.042** instead of the
sprite's 4-px bars (0.030): at two cells up the old discs read as bare dots. `obj_255` sits 0.09375 cells in front
of the housing (as the game places it) and the hook shifts it in `x` to the lens the sprite offset names (0 red,
1 green, 2 amber); its two discs are 0.86 R and 1.02 R (the latter slightly larger than the bezel, so the lit
lamp reads from across the street). The colour comes from the most saturated pixel of the texture
(`ReadTrafficLampLook`).

Wzorcowy skrypt: `tools/blender/build_phone.py` — **otwarta** budka-alkowa, **1104 tri**, 9 materiałów
(`booth_frame`, `booth_dark`, `booth_steel`, `booth_sign`, `booth_handset`, `booth_label`, `booth_ink`,
`booth_steel_dark`, `booth_key`), zapisana jako `assets/models/objects/obj_0.glb`: skrzydło w kształcie litery **U** —
pełna ścianka tylna (0,45 wys., 0,07 grubości = gruby pas ramy w sprite'cie), dwie ścianki boczne (0,036 grubości,
0,39 wys.) do krawędzi frontu, **bez dachu nad całym wnętrzem i bez plinthu** (wnętrze widać z góry i z przodu,
jak na sprite'cie). Tura 174 dodała detale z referencji public payphone: okap-listwa nad tylną ścianką (nie
zakrywa słuchawki z góry), wzmocnione narożniki, zewnętrzne panele boków ze śrubami, dwa stalowe uchwyty montażowe
na górze; aparat na ściance: ciemna ramka, szczotkowana stalowa płyta czołowa z 4 śrubami, klawiatura 4×3 z
jasnymi klawiszami w ciemnym gnieździe, płyta automatu ze szczeliną, płyty z napisami (`booth_label` + linie
`booth_ink`), stalowa skrzynka zwrotu monet z wgłębieniem, panel z zamkiem, stalowa półka ze wspornikami;
słuchawka to stopniowany uchwyt z dwoma końcami (muszle + czapki), ciemne widelce i skręcony kabel z 6 ogniw.
Skala (tura 171 → poprawiona w 172): dawna bryła 0,48 szer. × 0,455 głęb. × 0,62
wys. była za duża wobec NPC (pieszy model ma 0,36 komórki); `add_box` skaluje autorskie wymiary przez (głębokość
0,8585, wysokość 0,72, szerokość 0,9440), co daje **0,453 szer. × 0,39 głęb. × 0,446** — obrys obróconej o 90°
sztuki sprite'a (25 px głębokości i 29 px szerokości) i ~1,25 wysokości pieszego; tura 171 miała te dwie osie
zamienione (0,39 szer. × 0,455 głęb.). Rama i słuchawka biorą kolory z klatki sprite'a (`ReadPhoneLook`: dominujący kolor = rama,
najczerwieńszy = słuchawka). **Orientacja jak sprite'a:** przestrzeń autorska = glTF (x = głębokość, y = góra,
z = szerokość), otwarty front jest na **-x**; telefon w mapie ma rot 360 (90°), a shader obraca
`(x·c + y·s, −x·s + y·c)`, więc -x trafia w **+y (południe)** — tam, gdzie sprite w top-downie ma ciemny otwór
(ścianka z aparatem i słuchawką na północy). Wcześniejszy model (front na -z) był obrócony o 90° względem sprite'a.
**Świeci tylko słuchawka i tylko gdy telefon dzwoni**: stany dzwoniące (164/177/179/181) dostają `mGlow`
(puls 0,72–1,0 na zegarze klatek), a shader (`uGlow`, ustalone tylko dla materiału `booth_handset`) dokłada ciepłą
emisję; tło, rama, szyld i obudowa zostają zwykłymi powierzchniami. Stary model (1008 tri, 1,9 komórki, origin
w połowie wysokości) i `make_phonebooth.py` usunięte. Gra ładuje: `[models3d] 92 models, 148280 triangles,
0 failed`.

## Uruchamianie i test bez okna

```sh
# normalnie, w oknie
./reg2 --data "/ścieżka/do/GTA2 DATA"

# zrzut klatki 3D do pliku (RGBA, konwersja do PNG w tools/rgba_to_png.py)
REG2_3D_SHOT=/tmp/frame.rgba REG2_3D_SHOT_FRAME=8 ./reg2 --data "…"
python3 tools/rgba_to_png.py /tmp/frame.rgba /tmp/frame.png

# w tle: bez okna i bez dźwięku, ze skryptem testowym (sam się kończy i pisze raport)
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
REG2_3D_SELFTEST=/tmp/selftest.txt \
./reg2 --data "/ścieżka/do/GTA2 DATA"
```

`SDL_AUDIODRIVER=dummy` jest konieczne — bez tego SDL zostawia pipewire i gra próbuje grać do głośników.
Skrypt testowy: `x y [z] [frames]` na linię, wynik w `/tmp/selftest.txt.report.txt`.

## Shadery, światło i woda

### Jeden wspólny shader dla obu trybów: `port/renderer/scene_shader.cpp` (tura 136)

Oba widoki — 3D TPP i gra z góry — liczą światło **tymi samymi funkcjami GLSL**, w jednym pliku
(`port/renderer/scene_shader.hpp/.cpp`, obok `shader_common.cpp`). Plik jest **nowy** (dodany przez forka), więc
żaden oryginalny plik portu nie dostał kodu poza **dwoma znacznikami** w `gl_renderer.cpp`.

Co jest w rdzeniu (`PortScene::CoreGlsl()`):

| funkcja | co liczy |
|---|---|
| `SceneLightContribution(world, pos, radius, colour, ceiling, dir, smoke, out haze)` | jedna lampa: liniowy spadek, sufit (wygaszanie 0,4 komórki nad lampą), promień (stożek + blask u źródła, nic za lampą). To dotychczasowa arytmetyka `LightSum` z top-down przeniesiona tutaj |
| `SceneAmbient(normal)` | ambiens poziomu jako światło hemisferyczne: niebo na górze (dach = dokładnie `uAmbientLight`, więc jasność 3D = top-down), horyzont na ścianach, odbicie od ulicy od dołu (ciepłe w dzień, chłodne w nocy — `uNight`) |
| `SceneSpecular(normal, world, viewDir, tint, shininess, ndl, shadow)` | błysk Blinn-Phonga słońca (lakier, szkło, woda) |
| `SceneSpecularMap(art, base)` | specular map z jasności sztuki: jasny piksel (chrom, soczewka, namalowany błysk) odbija słońce, ciemny prawie nie — używane przez modele aut i pieszych |
| `SceneWater(art, normal, world, time, out normal, out specTint, out shininess)` | woda: dwa wolne falowania + trzy przewinięte warstwy izotropowej mapy zmarszczek (kłębki fal zamiast pasków), `uWaterSpecMap` (mikronormalna + błysk + grzbiory), Fresnel Schlicka z odbiciem nieba i planarnym odbiciem świata (`uReflectionTex`); zwraca `specTint`/`shininess` dla `SceneSpecular` |
| `SceneFog(colour, world)` | zanikanie w kolor nieba z odległością |

Dołączenie: w źródle fragmentu pass wpisuje znacznik `SCENE_CORE` (`PortScene::WithCore` podmienia go na rdzeń).
Czytają go trzy miejsca:

* `shader_common.cpp` (`kLightingGlsl` → świat 3D i modele): pętla po lampach woła `SceneLightContribution`, błysk
  `SceneSpecular`, mgła `SceneFog`; deklaracje `uEye/uSunDir/uSunColour/uAmbientLight/uSkyColour/uFogDensity`
  przeniosły się do rdzenia, więc nie ma dwóch zestawów;
* `world3d.cpp`: blok wody to teraz wywołanie `SceneWater` (zero duplikatu falowania w shaderze świata);
* `gl_renderer.cpp` (widok z góry): `CompileProgram` podmienia `SCENE_CORE` (3 linie, oznaczone
  `// reG2-3D (docs-3d/UPSTREAM-3D.md)`), a `LightSum` woła `SceneLightContribution` na lampie z siatki.
  Siatka (bindowanie świateł po komórkach) zostaje — to optymalizacja top-downu, nie model światła.

Sprawdzone: `wil`/`ste`/`bil` w 3D bez zmian (302 705 / 346 625 / 364 015 trójkątów, zrzut identyczny), gra z góry
rysuje się jak wcześniej (zrzut `top_after.png`), brak błędów kompilacji shaderów w logu.

### Dwa tryby oświetlenia: klasyczny i nowoczesny — jeden przebieg dla obu widoków (tura 143)

Opcja **SHADERS** w menu GRAPHICS (domyślnie ON, zapis w rejestrze `port_3d_shaders`) przełącza tryb w locie;
`REG2_3D_LIGHTING=classic` (albo `0`) nadal przywraca **płaskie światło oryginału** w obu widokach jako
przełącznik pomiarowy: bez słońca, bez cieni, bez błysku, bez falowania wody. Domyślnie (`modern`) oba widoki liczą to samo światło powierzchni tymi
samymi funkcjami rdzenia (`port/renderer/scene_shader.cpp`), więc ulica nie może mieć w TPP innej jasności niż
w top-downie o tej samej godzinie.

Co należy do rdzenia (a nie do jednego z widoków) po turze 143:

| element | gdzie | kto woła |
|---|---|---|
| `ShadowCoord`, `SceneShadow` (5×5 PCF, bias od kąta, wygaszanie brzegu pudełka) | rdzeń | świat 3D i top-down |
| `SceneSunTerm(n, world, out ndl, out shadow)` — kształt słońca: `uShadeLo + (1−uShadeLo)·clamp(ndl·shadow/max(sunDir.z, 0.02), 0, 1.2)`, a przy `uModern = 0` po prostu 1,0 | rdzeń | `Shade` (świat i modele 3D) i `kSceneFS` (tiles z góry) |
| `SceneWater`, `SceneSpecular`, `SceneSpecularMap` | rdzeń | 3D, modele, top-down (`uModern` zeruje błysk w trybie klasycznym) |
| `uShadeLo, uModern, uLightRight/Up/Fwd, uLightDepth, uLightExtent, uLightCentre, uShadowMap, uShadowTexel` | deklaracje w rdzeniu | wypełnia jeden `PortPass3D::UploadLight` |

**Top-down w trybie nowoczesnym** (`PortFrame3D::TopDownLighting()`, wołane z `gbh_BeginScene` →
`GLRenderer::BeginScene`, czyli zanim gra narysuje pierwszy kafel klatki):

* ta sama pora dnia, słońce i pogoda co w TPP (`UpdateLighting(focus)` — jedna funkcja dla obu widoków);
* własny przebieg głębi słońca po blokach świata (`PortPass3D::BeginShadow` → `PortWorld3D::Draw` → `EndShadow`),
  więc **budynki w top-downie rzucają cień** — mapa trafia do programu scen przez `UploadLight` (jednostka 1);
* shader sceny liczy normalną z pochodnych geometrii (`cross(dFdx(vWorld), dFdy(vWorld))`, a kafel to czworokąt
  w świecie, więc ściana ma poziomą normalną), mnoży światło kafla przez `uSunColour·SceneSunTerm(...)` i dodaje
  błysk (`SceneSpecular`);
* **woda**: kafel, który zestaw kafli oznacza jako wodę, dostaje `SceneWater` (izotropowe kłębki fal z
  proceduralnej mapy zmarszczek na jednostce 8, Fresnel z odbiciem nieba, błysk; w 3D dodatkowo planarny mirror
  world z jednostki 9 — patrz niżej). Kafle gry nie wiedzą, że są wodą, więc
  `gbh_api`'s `Resolve` znaczy teksturę
  (`IRenderer::SetTextureWater` → `RTexture::mWater`, lista z `PortWorld3D::IsWaterTexture`) i program sceny
  dostaje `uWaterTile` przy każdym rysowaniu. Flaga jest **odczytywana przy każdym `Resolve`**, nie tylko przy
  uploadzie (tura 172): lista wody powstaje w bake'u 3D, który w widoku top-down może ruszyć po pierwszym
  uploadzie kafla, i wtedy top-down nie miał żadnej wody (a użytkownik widział „brak shadera wody");
* kamera, przez którą liczony jest Fresnel i wektor połówkowy błysku, to kamera GTA2 (na południe od postaci,
  ~45° w dół, północ u góry ekranu) — ustawiana wyłącznie dla tych liczb, sam rzut kafli zostaje gry.

Przebieg głębi zostawia własny framebuffer, viewport, test głębi i wyłączony scissor — `GLRenderer::BeginScene`
przywraca po nim stan (`BindTarget`, `ApplyClip`, `glDisable(GL_DEPTH_TEST/CULL_FACE)`), bo top-down rysuje zaraz
po tym.

Mapa cienia w top-downie ma **mniejsze pudełko** (`kTopDownShadowExtent = 26` komórek przez
`PortPass3D::SetShadowExtent`, a przebieg 3D wraca do 280): gra z góry pokazuje kilkanaście komórek, więc te same
4096 tekseli mapy dają pięć razy gęstszą siatkę, a przebieg głębi rysuje ułamek geometrii. Pudełko jest przy tym
centrowane na **całej komórce**, a mapa jest rysowana tylko wtedy, gdy postać wejdzie na inną komórkę albo słońce
się przesunie — bloki się nie ruszają, więc obraz pozostaje dokładnie ten sam, dopóki pudełko stoi. Zmierzone
(240 klatek, offscreen): top-down nowoczesny **5,0 ms/klatkę**, klasyczny 2,3 ms (różnica to PCF 5×5 na każdym
pikselu kafli), plus jednorazowo ~1,3 s na bake i upload świata przy pierwszej klatce poziomu.

Przełączniki do sprawdzania: `REG2_3D_LIGHTING=classic|modern`,
`REG2_3D_TDSHADOWVIEW=<1|2|3>` (widok z góry pokazuje **swoje** liczby zamiast obrazu: 1 — kształt słońca, cień,
N·L; 2 — głębia z mapy vs głębia odbiorcy; 3 — pozycja świata w pikselu), `REG2_3D_TDSHADOWDBG=1` (z czego powstała
mapa top-downu), `REG2_3D_SHADELO`, `REG2_3D_SUNZ`, `REG2_3D_LIGHTDBG`, `REG2_3D_SHADOWVIEW` (świat 3D),
`REG2_3D_NONEARSHADOW` / `REG2_3D_NOSPRITECASTERS` (3D — porównanie z bliską kaskadą i kartami sprite'ów).

**Dlaczego w top-downie „nie ma cieni" (tura 155 → naprawione w 156).** Shader jest tam od tury 143 i mapa cienia
słońca jest rysowana także z top-downu (`[tdshadow] … shadow 773/7100`), ale widok z góry pokazuje tylko ~6 × 8
komórek. Dwie rzeczy to zasłaniały:

1. **Ulica w jednym cieniu.** Przy słońcu 0,35–0,76 (dawna podłoga `REG2_3D_SUNZ` i południe) cała widoczna ulica
   leży w cieniu budynków (mediana cienia 2,4 komórki). `tools/suncheck.py` (promienie z trójkątów bake'u w stronę
   słońca) policzył: 13:00 — 0 % słonecznej jezdni przy słońcu 0,35, 6 % przy 0,76; 15:00–18:00 — 0 %. Podłoga
   `sMinSunZ` to teraz **0,78** (domyślnie): 12:00 i 13:00 18,4 % / 13,8 %, 15:00–18:00 12,6 % — cień budynku ma
   obok siebie słoneczną jezdnię o każdej porze, więc jest widoczny od razu po uruchomieniu (zrzuty `/tmp/td_*.png`).
2. **Pełny ambient wyłączał shader.** `RenderVerts` w `gbh_api.cpp` liczył `lit = FLAG_LIGHTING && (!fullAmbient || …)`,
   a w dzień `day_night.cpp` daje ambient 255 → `lit=false`, `perPixel=false`, a słońce i cień w shaderze liczą się
   dopiero w `if (uPerPixel != 0 && vLit > 0.5)`. Teraz przy `mPerPixelLighting` ścieżka `lit` zostaje włączona
   także w pełnym ambientcie.

**Sprite'y rzucają i odbierają cień w top-downie (tura 156).** `port/renderer/tdsprites.cpp` przechwytuje sprite'y
w `HideSprite` (widok z góry), gdy `Sprite::CastsShadow()` jest prawdziwe — obiekty z `mHasShadows` (ogrodzenia,
dekoracje) oraz piesi i auta bez modelu 3D (tura 245 przeniosła pieszych i auta na modele: `CarShadow`/`PedShadow`). Karta to prostokąt sprite'a z jego `mpVisualShape` i kąta; `DrawShadow` rysuje ją do mapy
słońca shaderem z **testem alfy tekstury** (`anchor` alfa < 0,5 — wycięcie), więc płot czy krata przepuszczają światło
w miejscach przezroczystych. Karta może „patrzeć na słońce" (`Card::mFacesSun`): pieszy bez modelu trzyma wtedy
jedną sylwetkę niezależnie od obrotu sprite'a. Zbiór kart jest hashowany po polach (`Commit()`), a mapa cienia
przerysowuje się też, gdy sprite'y się zmienią. W przebiegu lampy karty idą projekcją lampy (`uLampPass > 0.5`) —
warunek `> 1.5` przepuszczał je projekcją słońca i dawał rozsypane plamki w plamie światła (tura 245). Odbiorcy (kafle i sprite'y) liczą cień z tego samego przebiegu, bo ścieżka `lit` działa też
dla nich w dzień; `REG2_3D_TDNOSPRITES=1` wyłącza rzucające sprite'y do porównania.

**Auta w top-downie rzucają cień swoim modelem 3D (tura 159).** Sprite auta to widok z góry; postawiony jako
pionowa karta i rzucony w słońce dawał poszarpany, „poskładany" prostokąt (widać go było zwłaszcza na jezdni).
`HideSprite` w widoku z góry rozpoznaje `Car` i zamiast karty zapisuje `CarShadow` (`models3d_draw.hpp`: model z
`PortModels3D::FindCar`, pozycja, kąt, skala, plan z tabeli gry, drzwi z `Car_Door`, zniszczenia). Zbiór jest
hashowany razem z kartami sprite'ów (`CommitCarShadows`), a w przebiegu słońca `DrawCarShadows` rysuje auta tym
samym programem modeli co widok 3D (w `BeginShadow` `uShadowPass` robi z niego przebieg głębi, z drzwiami i
wgnieceniami). Auto bez modelu (albo z `REG2_3D_SPRITES=1`) wraca do karty sprite'a.
`REG2_3D_TDNOCARMODELS=1` wyłącza modele aut w mapie cienia (porównanie z/bez).
Model auta w mapie cienia stoi dokładnie nad sprite'em auta, więc zapytanie o cień liczone w stopach sprite'a
trafiało w samochód i karoseria była zawsze przyciemniona. Sprite auta dostaje w `RenderVerts` (flaga przez
`PortTdSprites::SetCarSpriteShadowLift`, atrybut `aCarLift` w `RVertex`) **podniesienie zapytania o cień do dachu**
(wysokość modelu + 0,08 komórki): kształt słońca, kolor, lampy, ambient i AO liczą się dalej normalnie, a cień
modelu nadal pada na jezdnię wokół auta.

**Cienie lamp w top-downie (tura 179).** W top-downie działały tylko cienie słońca/księżyca; latarnie świeciły
bez własnych cieni. `TopDownLighting` woła teraz `GatherFrameLights` (ta sama lista świateł co TPP — z `frame3d.cpp`
wydzielona do jednej funkcji) i po mapie słońca rysuje atlas lamp (`BeginLampShadows` → `BeginLampShadowPass`:
świat + drzewa + karty sprite'ów + modele aut → `EndLampShadowPass`), **16 slotów w atlasie 4×4 po 1024²** (tura 182).
**Cień lampy liczony w pionie (tura 199).** Gra rzuca światło latarni jako płaską plamę pod latarnią — `LightSum`
nie ma kierunku, światło to punkt z zasięgiem — a mapa cienia lampy była rzutowana perspektywicznie z głowicy
latarni (`fwd = (0,0,−1)` z wysokości 3,5 komórki), więc ściana 3 komórki dalej, kabel nad ulicą albo auto obok
słupa rzucały cień długi na pół ulicy. Dla lamp punktowych (nie świateł aut — te mają `mBeam` i zostają przy
perspektywie wiązki) kamera cienia stoi teraz **120 komór nad światłem** i patrzy prosto w dół: `tan = extent / 120`
dla `extent = pool + 0,9` (tile obejmuje tylko plamę, więc rozdzielczość to ~85 texeli/komórki zamiast ~24),
`near = 120 − 48`, `far = 120 + 4`, a zasięg cullingu (`LampShadowReach`) to `extent + 1,5` — nie `far + 1`, bo
przy kamerze 120 komórek w górze pass rysowałby całe miasto. `uLampPosA` dalej jest pozycją światła (po niej
`SceneLampShadow` dopasowuje slot), doszedł `uLampShadowPosA` — pozycja kamery cienia. Rzut jest tak szeroki, że
praktycznie ortograficzny: cień siedzi pod rzucającym obiektem (auto, kabel, krawędź dachu), a plama wygląda jak
pod latarnią.
Bias w mapie lampy jest zależny od płaszczyzny odbiorcy (`ShadowLampSlot` liczy ją z normalnej geometrycznej
z `dFdx/dFdy(world)`, jak `ShadowTaps` słońca), a modele w przebiegu głębi są rysowane z cullowaniem ścian
odwróconych do lampy (`glCullFace(GL_FRONT)`), dzięki czemu auto/pieszy nie rzuca na siebie prążkowanego
self-shadow; `glPolygonOffset(2, 2)` w przebiegu lampy zdejmuje resztkowe z-fightingi. Shader top-downu mnoży każdą lampę
przez jej cień: `SceneLampShadow` w `SCENE_CORE` dopasowuje światło `LightSum` do slotu po pozycji (latarnia w
0,7 komórki, wiązka reflektora w 2 komórki z powodu wygładzania świateł 3D), więc cień trafia tylko w tę lampę,
której mapę narysowano. **Ucinanie cienia na brzegu mapy**: stożek mapy lampy miał `tan = 3,0`, co przy lampie
1,5 komórki nad jezdnią obejmowało tylko ~4,5 komórki, a plama światła sięga 5,8 — zewnętrzny pierścień plamy nie
miał mapy i cień kończył się prostą linią („ucina się między kaflami"). `tan` to teraz 6,0 dla latarni (2,4 dla
wiązki), więc cała plama ma cień. `uShadowPass > 1.5` w shaderze sprite'ów (`tdsprites.cpp`) rzutuje kartę przez
`ProjectLamp` w przebiegu lampy; jednostka 4 w `gl_renderer.cpp` dostaje atlas lamp. Mapy lamp są rysowane co
klatkę tylko, gdy jest jakakolwiek lampa w zasięgu (w dzień zero); drzewa są dodawane raz na 12 slotów.
**Tura 184**: stożek mapy lampy jest liczony z jej **wysokości nad podłogą** (`SetLampGroundQuery`/`LampGroundZ`:
`tan = max(6, (sqrt(range² − h²) + 0,45)/h)`, max 24) — lampa 0,5 komórki nad jezdnią miała przy stałym tan 6
mapę tylko na ~3 komórki z 5-komórkowej plamy i cień ucinał się w połowie plamy. Brzeg kafla wygasza cień
`smoothstep` zamiast twardego cięcia, a płaskie batch'e cut-out z mapy (słupy, ogrodzenia, kraty) nie rzucają już
cieni od lamp w przebiegu `lampPass` (`world3d.cpp`) — dawały ogromne, klinowe cienie słupów zmieniające się z
widokiem; w przebiegu słońca nadal rzucają.

**Dlaczego cienie w 3D były rozmyte i mniej szczegółowe niż w top-downie (tura 157).** Ten sam shader
(`SceneShadow`, 5×5 PCF z obrotem na piksel) dostaje w obu widokach **tę samą mapę 4096 texeli, ale inny rozmiar
pudełka**: top-down prosi o 26 komórek w bok (`kTopDownShadowExtent`), a 3D o 280 (`kShadowExtent`), więc:

| | pudełko (bok) | texel | promień PCF (5×5 co 1,0 texela) |
| --- | --- | --- | --- |
| top-down | 52 komórki | 1,27 cm | ~4,5 cm |
| 3D, mapa daleka (tura 176) | 560 komórek | 13,7 cm | ~49 cm |
| 3D, kaskada bliska (tura 176) | 96 komórek | 2,34 cm | ~8,4 cm |

Do tego w 3D na bliskim planie texel 6,35 cm to przy 4 komórkach od kamery ok. 22 px na 1440p (FOV 1,05 rada),
więc 5×5 PCF rozmywał krawędź na ponad 200 px — cień w tym samym miejscu, ale miękki i bez detalu. Drugi powód:
przebieg głębi 3D **pomijał sprite'y** (`sSpriteProgram` rysował tylko w przebiegu widocznym), więc dekoracje
rzucające cień w top-downie (płoty, kraty, latarnie jako obiekty, skrzynki) w 3D nie rzucały niczego.

Poprawki:

- **kaskada bliska w 3D** (`BeginShadowNear`/`EndShadowNear` w `pass3d.cpp`): druga mapa 4096 w tym samym
  kierunku słońca i o tym samym środku (postać), ale w pudełku ±48 komórek i z zakresem głębi ±68 (lepsza precyzja
  głębi). `SceneShadow` liczy oba cienie i miesza je wagą `1 - smoothstep(0.80, 0.96, edgeNear)` — w środku
  pudełka cień ma gęstość bliską top-downowi, przy krawędzi płynnie przechodzi w mapę daleką. Włącza się tylko, gdy
  główne pudełko jest szersze niż 96 komórek (czyli w 3D; top-down zostaje na jednej mapie i jest piksel w piksel ten sam).
- **sprite'y rzucają cień w 3D**: karta sprite'a w przebiegu głębi (`uShadowPass`) jest teraz pionową kartą pod
  kątem sprite'a (`uAngle`), z tym samym testem alfy (`texture(...).a < 0.4 → discard`), a nie billboardem
  kamery; `AddSprite(..., castsShadow)` bierze `Sprite::CastsShadow()` z gry. Dekale (`mFlat`) i sprite'y bez
  `CastsShadow()` nie rzucają. Dzięki temu dekoracje mają w 3D te same cienie co w top-downie.

Przełączniki: `REG2_3D_NONEARSHADOW=1` (bez kaskady bliskiej — do porównania), `REG2_3D_NOSPRITECASTERS=1` (bez
kart sprite'ów w przebiegu głębi 3D), `REG2_3D_NEARSHADOWSHOT=<pgm>` (zrzut mapy bliskiej, tylko desktop GL).

### Światło idzie z gry (tura 114, przepisane w 115)

Top-down nie ma słońca: każeł jest **art × (ambient + światła)**. 3D liczy dokładnie to samo (`Shade` w
`shader_common.cpp`: bez dekodowania gamma, bez ACES, bez „grade'u"), a słońce/księżyc dokłada tylko jako *kształt*
na tym świetle (`uShadeLo` dla ściany odwróconej od słońca, cień zabiera resztę) plus własny błysk (specular).
Na teksturach nie ma już żadnych dokładanych warstw (relief z luminancji, mokra jezdnia, ziarno trawy, ziarno
lakieru) — art jest tym, co narysował oryginał.

Światła klatki: `LightGrid::CollectLightsInArea` (`Source/Light.cpp`, 220 komórek wokół kamery 3D) — te same obiekty
`Light`, co w top-down (migotanie, promień, barwa, udział doby) — plus `port_FrameLights` (reflektory, stop, blask
lamp, ogień, wybuchy) z odsiewem duplikatów. `Frame_lights.hpp` przenosi liczby do `PortPass3D::SetDynamicLights`,
a shader liczy je tak jak `LightSum`: liniowy spadek, sufit, promienie, limit 0,6 na sumę promieni.
3D trzyma **256** najsilniejszych świateł z promienia 220 komórek (`kMaxDynLights = 256` w GLSL i `kMaxDynamicLights` w
`pass3d.cpp`, tura 236; wcześniej 128 w 204), a `SmoothLights` (bufor 256) podaje najpierw wszystkie aktywne i dopiero
wygasające; światła z poprzedniej klatki mają mnożnik histerezy 1,25 w promieniu 2 komórek, żeby ranking nie mrugał na
granicy (tura 174, limit podniesiony w 176, 204 i 236). Każda lampa daje też **blik** (Blinn–Phong: `lampSpec` w
`Shade` × `specular`) o sile zależnej od gładkości materiału — na mokrym asfalcie i chromie widać ją pod lampą, na
matowych kafelkach nie.

**Styl pętli świateł w `Shade` (tura 242)**: pętla czyta najpierw **tylko** `uDynPosRange[i]` (pozycja + promień) i
odrzuca światło po `dot(toLamp, toLamp) > r²` — kolor, sufit, wiązka i slot cienia są pobierane dopiero dla światła,
które piksel naprawdę osiąga (wcześniej `SceneLightContribution` dostawało wszystkie argumenty i zwracało zero po
wewnętrznym teście). Do tego 256 świateł jest **pogrupowane po 16** po stronie CPU (`SetDynamicLights` sortuje je po
kodzie Mortona i liczy dla każdej grupy sferę obejmującą zasięgi świateł, `uDynGroup[16]`); shader najpierw testuje
jedną sferę na grupę i pomija 16 świateł jednym `dot`. W przebiegach głębi (cień słońca, cienie lamp) `UploadLight`
**nie wysyła** tablic świateł (256 × 3 vec4 + sloty cienia × 16 slotów lamp na klatkę), a tile cienia lampy ma
**cache** (`LampShadowTileCache` w `frame3d.cpp`, klucz = pozycja światła + `ShadowCasterHash` instancji w zasięgu) i
jest rysowany tylko, gdy światło się ruszyło, caster się zmienił lub gdy jego sfera jest w widoku kamery
(`SphereInCameraView`). Efekt (TPP, wil 171.5,114.5, 2560×1440, RX 9070 XT): noc **150 → ~280 fps** (okres klatki
6,4–6,9 → 3,2–3,6 ms), dzień bez zmian (~500 fps); obraz identyczny (3 fazy świateł, cienie lamp).

### Światło idzie z gry (tura 114)

3D nie ma własnego oświetlenia poziomu. Lista świateł klatki to **ta sama lista, którą gra podaje swojemu
rendererowi top-down** (`gbh_AddLight` → `gLights[256]`, sumowana przez `LightSum` w gl_renderer.cpp):
`port_FrameLights()` (`port/renderer/frame_lights.hpp`) oddaje ją do `PortPass3D::SetDynamicLights`, a shader
`Shade` liczy ją tak samo jak `LightSum` — liniowy spadek `(r−d)/r`, sufit (`mCeiling`), promienie (reflektory,
stop, blask lampy: `mDir/mWidth/mBeam`) z tym samym limitem `0.6` na sumę promieni. Dzięki temu lampa, reflektor
czy wybuch są w obu widokach tym samym światłem: ta sama barwa, zasięg, wysokość, migotanie (`Light::PoolUpdate`)
i ten sam udział w dobie (`gLightScale`, `port_SetAmbient`).

Z zegara poziomu (`PortDayNight::Lighting()` → `LevelLighting`) idzie tylko to, czego top-down nie ma: słońce,
księżyc i cienie — kierunek, barwa i ambient nieba/ziemi (`SunForState` w frame3d.cpp). Godzina to
`PortDayNight::Hour()`; przy stałym NOON/DUSK zegar stoi (12:00 / 18:50), a `REG2_3D_HOUR` nadpisuje ją do testów.
Uwaga: prawdziwy rejestr portu to `~/.local/share/reG2/gta2_registry.ini` (nie kopia w `GTA2 DATA`); tam siedzi
`lighting` (0 NOON, 1 DUSK, 2 DAY-NIGHT CYCLE), `day_length` i `day_start`.

### Światło: ambient, reflektory, mipmapy (tura 47)

- **Ambient** (`SunForHour`): hemisphericzne światło nieba i odbicie od ziemi jest ~2× mocniejsze niż wcześniej,
  a noc ma własną podłogę (księżyc). Powód: w rendererze nie ma odbitego światła, więc bez tego ściana w cieniu
  schodziła do ~1/3 jasności oświetlonej i obraz czytał się jako „za ciemny”. Pomiar: dzień 0,329 → **0,383**,
  noc 0,108 → **0,149** (średnia V klatki 3D).
- **Światła dynamiczne**: 6 punktowych świateł na klatkę w shaderze współdzielonym (`uDynPos`, `uDynColour`,
  `uDynRange`, spadek kwadratowy). Źródło: **reflektory aut** widocznych w klatce (dwa na auto); prowadzone auto ma
  mocniejsze i dalsze. Siła rośnie, gdy słońce gaśnie. API: `PortPass3D::SetDynamicLights()`.
- **Mipmapy kafelków**: `glGenerateMipmap` + `LINEAR_MIPMAP_LINEAR` (magnifikacja dalej `NEAREST`) — odległe kafle
  przestały migotać.



Nowe pliki w `port/renderer/`, `Source/` bez zmian:

| plik | co robi |
| --- | --- |
| `shader_common.{hpp,cpp}` | kompilacja programów + wspólny GLSL: kamera, światło, tonemap |
| `pass3d.{hpp,cpp}` | kamera, słońce, off-screen target z głębią, kompozycja pod HUD |
| `world3d.{hpp,cpp}` | siatka mapy z przechwyconych trójkątów + tekstury kafli |
| `models3d_draw.{hpp,cpp}` | modele aut i peds w tej samej kamerze |
| `tex_rgba.{hpp,cpp}` | arkusze sprite'ów jako tekstury GL (mipmapy, filtr trójliniowy) |

Słońce bierze się z zegara poziomu (`PortDayNight::Hour()`): 6:00 wschód (pomarańcz), 12:00 neutralne,
18:00 zachód, w nocy księżyc.

**Odrzucanie (culling)**: każdy batch kafli ma pudełko; `Draw` odrzuca go testem frustum (kula vs. stożek kamery),
a potem **linią widzenia** — marsz po komórkach z siatki `solid` (bit na komórkę i poziom, wypełnianej przez bake)
mówi, czy między okiem a batchem stoi ściana. Na dziedzińcu z pomiaru: 743 batche rysowane, 146 odrzucone.

**Kontrola geometrii**: bake liczy, ile klocków z lidem nie dało żadnego trójkąta (642 z 85 657 — wszystkie to kafle
o indeksie 0, czyli puste w danych mapy, więc nie braki), a `world3d` po zbudowaniu siatki raportuje: trójkąty
zdegenerowane (odrzucane), normalne spoza rodzin (osiowe, po przekątnej, spadki), UV poza kafla, wierzchołki poza
siatką ósmych poziomu, wartości niefinite. W ostatnim przebiegu: **0 UV poza kaflami, 0 wierzchołków poza siatką,
0 niefinite**, 3,4 tys. zdegenerowanych (odrzuconych).

**Cienie** są liczone co klatkę osobym przebiegiem: świat i modele rysują się jeszcze raz, z pozycji słońca, do
tekstury głębi 2048² (`PortPass3D::BeginShadow/EndShadow`), a shader oświetlenia próbkuje ją z PCF 3×3 i biasem
zależnym od kąta. Pudełko światła ma 60 komórek wokół postaci (`kShadowExtent = 30`), więc cień jest ostry przy
graczu i przesuwa się razem z nim. Kierunek, kolor i siła słońca idą z zegara, więc **cienie zmieniają się z porą
dnia**: kierunek i kształt cienia przestawiają się razem z pozycją słońca (sprawdzone zrzutami top-down 09:00,
12:00, 16:00 i `REG2_3D_SUNDBG=1`; A/B dzień: 32,5 % pikseli różnicy z/bez cieni). **Tura 184**: w nocy
kierunkowe cienie księżyca są **całkowicie wyłączone** (`PortPass3D::SetSunShadowsEnabled`,
`uShadowTexel = 0`; A/B `NOLAMPSHADOW` vs `NOSHADOWS` = 0,0 % różnicy) i działają wyłącznie perspektywiczne mapy
lamp ulicznych, reflektorów i innych świateł (atlas 16 slotów 4×4×1024²). `REG2_3D_NOSHADOWS=1` wyłącza
przebieg, `REG2_3D_SHADOWSHOT=<plik.pgm>` zapisuje samą mapę cieni do sprawdzenia.

Oświetlenie jest fizyczne w tym sensie, w jakim pisze się to w shaderze: albedo w linearnej przestrzeni, słońce
`albedo · kolor · N·L / π` z cieniem, hemisferyczny ambient (niebo/górna półkula, odbicie od ziemi/dolna),
highlight Blinn-Phonga z energii zachowanej (`(shininess+8)/25`), tonemap ACES i mgła do koloru nieba.

Woda (tura 170 → 172 → 173): komórki z `gmp_block_info` (`IsWaterTile`/`IsRemappedWaterTile`); kafel wody w obu
widokach dostaje `SceneWater` z rdzenia (tylko w trybie nowoczesnym — w klasycznym `uModern = 0` zostaje płaska
sztuka oryginału, w 3D i w top-downie tak samo). Tura 173 usunęła kierunkowe pociągi sinusów, które dawały na
wodzie sztuczne ukośne paski: `SceneWater` liczy teraz w komórkach świata:
- **dwa wolne falowania** (`ph1`, `ph2` — przeciwne kierunki, długie fale) dające tylko ogólną kołyszącą się taflę
  (`hs`, gradient `gs`), bez pasmowania powierzchni;
- **trzy warstwy izotropowej mapy zmarszczek** `uWaterSpecMap` (128×128, kafelkowana, mipmapy) próbkowane w ruchu
  ze skalami 0,105 / 0,245 / 0,56 komórki i różnymi kierunkami dryfu; każda następna warstwa jest wyginana
  normalną poprzedniej (`uv += (w.rg−0,5)·0,06..0,075`), więc grzbiory spotykają się i pękają w kłębki, a nie
  biegną równoległymi liniami. Mapa jest generowana z **izotropowego szumu wartości** (oktawy 5/11/23/41,
  periodyczne na stronę), a nie z sumy sinusów — RG = normalna zmarszczek (`−∂h·11`), B = błysk (niskie + wysokie
  oktawy), A = grzbiet. Mikronormalna (wagi 0,85/0,65/0,45) z przechyłem 0,46 + gradient fal 0,40 daje normalną
  wody; `hn` z warstw A i `hs`;
- **specular**: `specMap = clamp(0,30 + 0,50·w2.b + 0,25·(w3.b−0,5) + 0,30·smoothstep(0,35;0,85;artLuma), 0, 1,15)`
  → `specTint = 0,12 + 0,20·specMap`, `shininess = mix(36, 110, specMap)` (tura 173: łagodniejsze błyski, żeby
  nie przykrywały odbicia świata);
- **kolor**: sztuka kafla zostaje (lekkie schłodzenie), dołki ciemniejsze (`deep`), grzbiory jaśniejsze
  (`shallow`), modulacja ±10% (`0,94 + 0,10·hn`), piana ≤ 0,06;
- **Fresnel Schlicka** (`0,06 + 0,94·(1−N·V)^4`) z odbiciem nieba: horyzont jaśniejszy (`miks z bielą 0,60`)
  od zenitu (`miks z błękitem 0,55`), miks `≤ 0,16 + 0,70·fres` (≤ 0,82);
- **planarne odbicie świata (tura 173)**: `frame3d.cpp` przed głównym `PortPass3D::Begin` renderuje świat, modele
  i sprite'y z kamery odbitej względem płaszczyzny wody (`PortWorld3D::WaterSurfaceZ()`, w `bil`/`wil` z = 1,0) do
  celu `PortPass3D` (RGBA8 + głębia, ten sam rozmiar co klatka; `BeginReflection`/`EndReflection`), z odcięciem
  wszystkiego poniżej `waterZ + 0,02` (`uReflectionClipOn`/`uReflectionClipZ` w shaderach świata, modeli i
  sprite'ów — woda nie odbija sama siebie). Tło celu ma alfę 0 (brak geometrii), więc `SceneWater` miesza
  próbkę z jednostki 9 (`uReflectionTex`) z analitycznym odbiciem nieba wagą alfy; próbka jest przesuwana
  normalną fali (`warp ≈ 0,022 + 0,016·fres`) i rozmywana trzema tapami w przestrzeni premultiplied. Klasyczny
  tryb i top-down nie rysują tego przebiegu (`uReflectionOn = 0`), a `REG2_3D_NOWATERREFLECT=1` wyłącza go do A/B;
  `REG2_3D_REFLECTIONSHOT=<png>` zapisuje sam cel odbicia. Koszt zmierzony (`harbor`, `GTA2GL_STATS`): ~0,8 ms
  klatki (`gpu wait` 9,61 z odbiciem vs 8,78 ms bez);
- **odbicie tylko przy wodzie w widoku (tura 229)**: pass lustra to druga cała scena, więc nie jest rysowany, gdy
  w widoku nie ma wody — `PortWorld3D::WaterInView()` testuje pudełka bloków 4×4 komórki z wodą (siatka bitów
  `SetWaterBits` z pieca, bo pudełko batcha obejmuje całą mapę i frustum nigdy go nie oddali); bloki bliższe niż
  `REG2_3D_REFLECTREACH` (60 komórek, domyślnie) i bez cut-outów wchodzą do lustra, a cel ma **połowę rozdzielczości**
  (`ReflectionWidth/Height` w `pass3d.cpp` — woda i tak próbkuje go przez fale i rozmycie). `REG2_3D_WATERREFLECT=1`
  wymusza odbicie (A/B). Pomiar: 461 → 589 FPS w TPP na RX 9070 XT, 2560×1440;
- **rysowanie 2D pod widokiem 3D (tura 229)**: w TPP `PortFrame3D::SkipsWorld2D()` pomija w `MapRenderer::Draw`
  rysowanie kafli (obraz i tak jest zamalowany przez `Compose`); sprite'y nadal chodzą po siatce, bo z nich powstają
  modele, a piec (`Capturing()`) nigdy nie jest pomijany. `REG2_3D_DRAW2D=1` przywraca rysowanie 2D (A/B);
- **frame timing (turn 229)**: `REG2_3D_PROF=1` → `[prof]` (3D passes from `frame3d.cpp`: period/present/far
  shadow/near shadow/lamp shadows/reflection/world/models/post/compose) and `[prof-loop]` (swap+wait, game draw,
  logic; `frame_loop.cpp`); `GTA2GL_STATS=<n>` prints `gpu wait`; `state` from the API has `fps=`; the API command
  `env <name> [<value>]` sets/clears a switch while the game runs, so an A/B fits one process;
- **frame pacing with a swap that does not wait (turn 247)**: the loop gives a vsync-paced frame `refreshNs / 2` of
  headroom (`sLastPresent + refreshNs / 2`) so it still reaches the next vblank. A hidden or minimised window
  swaps at once, and there that half refresh became the pacing itself: two frames per refresh — 288 fps at a
  144 Hz screen — which pinned the GPU and one core at 100 % while the window was out of sight (measured: 288 fps
  hidden vs 144 fps on screen, `port_max_fps = 0`). `frame_loop.cpp` now measures the frame from the `kDraw` hand
  out to the next `Next` call: coming back in less than 3/4 of a refresh period marks the swap as not waiting
  (`sSwapWaits = false`), and the loop then paces itself at one frame per full refresh period instead of two.
  Measured after the fix: hidden 144 fps, on screen 144 fps (2560×1440 fullscreen, `port_max_fps = 0`,
  `port_vsync = 1`), GPU 45–55 % by day and ~70 % at night on an RX 9070 XT;
- **poprawka ładowania modeli (tura 173)**: wywołanie `PortModels3DDraw::Ensure` w przebiegu cienia top-downu
  (dla cieni drzew) trafiało na pierwszej klatce, zanim `PresentTpp` wczytał addony (`PortModels3D::Count() == 0`),
  i oznaczało `sReady` bez zbudowanego programu modeli — po przełączeniu na TPP **wszystkie modele znikały**.
  Teraz `Ensure` buduje program sprite'ów tylko raz i nie oznacza gotowości, dopóki modeli nie ma; po wczytaniu
  addonów program modeli buduje się przy następnym wywołaniu.
Mapa leży na **jednostce 8** w obu przebiegach (`kWaterSpecMapUnit = 8`): `world3d.cpp` binduje ją razem
z cieniami, a `gl_renderer.cpp` (znaczniki upstream) w bloku nowoczesnego światła top-downu; uniform
`uWaterSpecMap = 8` ustawiają oba programy. Odbicie świata leży na **jednostce 9** i jest próbkowane tylko przez
program świata 3D (`gl_renderer` nie ustawia `uReflectionOn`, więc top-down pozostaje przy odbiciu nieba).
`REG2_3D_WATERDBG=1` wypisuje w bake'u pierwsze komórki wody, bbox i liczbę komórek na blok 32×32 (w `bil`:
12 tekstur wody, 2231 komórek, gęste bloki y 0..31; w `wil`: 12 tekstur, 4860 komórek).

### UV kafli na ścianach: ta sama reguła co gra (tura 150)

Ściany, których gra nie narysowała przy wypieku (culling projekcji — ściany odwrócone od kamery w chwili wypieku),
buduje bake. Ich UV **muszą** być liczone tak jak gra:
- trzy bity trybu słowa (`word >> 13 & 7`) wybierają **flagi z tabeli zależnej od strony**:
  `kLeftSideFlags = {0x23,0x33,0x43,0x53,0x63,0x73,0x03,0x13}`,
  `kRightSideFlags = {0x64,0x74,0x04,0x14,0x24,0x34,0x44,0x54}`,
  `kTopSideFlags = {0x41,0x49,0x61,0x69,0x01,0x09,0x21,0x29}`,
  `kBottomSideFlags = {0x02,0x0A,0x22,0x2A,0x42,0x4A,0x62,0x6A}`, wieka: `kLidFlags = {0,8,0x20,0x28,0x40,0x48,0x60,0x68}`
  (kopie w `world3d_bake.cpp`: `kTileFlagsSide`, `kTileFlagsLid`);
- transformacja = `DrawTileImpl` (`port/renderer/gbh_api.cpp`): obrót z bitów `0x60`, potem flips (`0x08` u,
  `0x10` v; `0x40` = pół obrotu jako dwa flips): `TileFaceUv(side, word, uv4)` + `ApplyTileFlags`;
- kolejność narożników ściany = kolejność funkcji rysujących gry (`DrawTopSide`: 0=lewy-dół, 1=prawy-dół,
  2=prawy-góra, 3=lewy-góra; `DrawLeftSide`/`DrawRightSide`/`draw_bottom` własne — patrz `faces[4]`).
Ten sam model, który działał dla wiek (`TileUv`: bit 0x2000 = lustro u, wyższe = ćwiartki), **nie** działa dla
ścian: dla T/B te same bity dają inne obroty (bake `mode 0` = gra `mode 1`), czyli lustro względem tego, co rysuje
top-down. Weryfikacja: reguła reprodukuje 125750/125750 trójkątów wiek i 53333/53333 ścian B/R z samej gry
(`REG2_3D_TRIDUMP` + `REG2_3D_BLOCKDUMP`).

### Cienie słońca: bias na płaszczyznę odbiorcy (tura 147)

`SceneShadow(world, n, ndl)` w `port/renderer/scene_shader.cpp` liczy dla każdej z 25 próbek PCF nie „stałą ±
zapas", a **głębokość płaszczyzny, na której leży fragment**: przesunięcie próbki w świetle o `(du, dv)` zmienia
głębokość o `du·kx + dv·ky`, `kx = −(n·R)·2E / (n·F · range)` (i `ky` z `n·U`), więc bias może zostać 4,5 cm.
Stary bias rósł z nachyleniem (`texel·(0,9 + 3·slope)/range`) i przy niskim słońcu 0,35 zjadał każdy cień krótszy
niż ~0,5 komórki — krawężnik, płot, nogi, niski mur. Ściana prawie równoległa do światła (`|n·F| ≤ 0,06`) dostaje
bias zależny od nachylenia (tam płaszczyzna nie ma sensownego spadku). Tor słońca (`frame3d.cpp SunForState`):
elewacja `0,20 + 0,58·sin(h)` (12:00 → 0,78, 15:00 → 0,56, 18:00 docięte do `REG2_3D_SUNZ` = 0,78), azymut
wschód→południe→zachód; `mShadeLo` 0,50 w dzień / **0,58** w nocy (tura 206; wcześniej 0,82, a księżyc miał siłę 0,45–0,60 — cień nocy był 9 % i nie było go widać; teraz księżyc 0,75–0,95, a jądro PCF w nocy 1,6 texela zamiast 4 — `uShadowSoft` 1 + 0,6·night, było 1 + 3·night). Jądro PCF w dzień: skok 1,0 texela (było 1,25), ten sam obrót na piksel.

**Odsunięcie wzdłuż normalnej odbiorcy (tura 155).** Sam bias na płaszczyznę nie wystarczał: krawężnik w poziomie
ma 0,10, a jezdnia porównywała swoją płaszczyznę z krawężnikiem obok i czytała go jako zasłonę. Shader liczy więc
położenie w mapie z punktu `world + n·0,07` (odsunięcie w poprzek powierzchni, nie wzdłuż światła, więc cienie się
nie skracają). Zmierzone wobec promieni `tools/suncheck.py` na pikselach jezdni (13:00): błąd średniokwadratowy
0,058 → 0,052, a w TPP jezdnia przy postaci dostaje słońce, którego wcześniej nie miała.

**Bez pchnięcia castera wzdłuż normalnej (tura 158).** Przebieg głębi słońca (`kVS` w `world3d.cpp`) pchał każdą
powierzchnię o `aNrm · 0,04`, co przesuwało ścianę w bok od krawędzi podłogi i narożnika — powstawała **szczelina
przy stopie ściany** i cienki, jasny pas w środku cienia (widoczny w masce top-downu i w TPP). Pchnięcie było
potrzebne tylko przy słońcu 0,35; teraz `sMinSunZ = 0,78`, więc `shadowPos = aPos`.

**Zasięg cienia i światła w 3D (tura 175–176).** Pudełko słońca 3D to **280 komórek** na stronę (texel ~13,7 cm;
fade zaczyna się przy 218, czyli poza 220-komórkową daleką płaszczyzną kamery) oraz kaskada bliska **48 komórek**
(texel ~2,34 cm, crossfade 38,4–46,1). Zbieranie świateł w nocy to **220 komórek** i **128** świateł w shaderze
(`kMaxDynLights = 128`; `SmoothLights` 128 wpisów) — wcześniej 32 world lights z promienia 96/64 i pudełko 180/32.
Poprawiony `lowSun` (nie zabarwia już pełnej nocy na ciepło). **Cienie lamp (tura 177):** zamiast jednej mapy dla
najbliższej lampy jest **16 slotów w atlasie 4×4 po 1024²** (`kLampShadowSlots = 16`, `port/renderer/pass3d.cpp`,
atlas 4096×4096), a shader cieniuje każdą lampę, która ma slot (`uLampIndexA[s]`, `ShadowLampSlot`). **Tura 206:** pasy głębi rysują modele z `GL_CULL_FACE` + `GL_FRONT`, a karta sprite'owa to jeden czworokąt — culling wyrzucał wszystkie karty w pasach głębi; `PortModels3DDraw::Draw` wyłącza culling na czas atlasu sprite'ów w pasie głębi, więc płot, znak, budka i pick-up znów rzucają cień. Tura 180
podniosła limit z 4 do 8 świateł, a tura 182 do 12 i przywróciła kafel 1024² — cień modelu nie jest już
rozmazany na kilka texeli przy lampie. To usuwa „ładowanie się" cieni: wcześniej
tylko jedna lampa rzucała cień, więc następna latarnia na ulicy miała oświetloną plamę bez cieni aż do chwili, gdy
wybór przeskoczył na nią. Cień modeli (auta, piesi) w przebiegu głębi zanika tym samym `FadeAt` co model (stipple
w shaderze), zamiast pojawiać się z pełną siłą, gdy model jest jeszcze przezroczysty na krawędzi zasięgu rysowania
gry. Top-down nadal używa własnego pudełka 26 komórek.

## Mapa w 3D (zrobione)

Klocki mapy są siatkami: każdy poziom każdej komórki, lid na `z = level + 1`, ściany tam, gdzie blok ma kafel
ściany, UV z indeksu kafla, tekstura z palety poziomu (`m565`/`mRgba`, strony 256 px).
Zmierzone dla `bil`: 84 893 lidy, 84 725 ścian, 1 017 708 wierzchołków, 8 957 batchy (≈1,7 tys. po cullingu).

**Bloki częściowe i obiekty z dziurami (tura 180–181).** Dziewięć kształtów `PARTIAL_BLOCK_*` (0xD4–0xF4) ma
własną stopę: 3/8 albo 5/8 komórki w x lub y, róg albo słupek 1/4×1/4; ich ściany stoją na krawędzi tej stopy, a
UV to przycięty prostokąt kafla (`SetUVCorners` + `Set_UV` w `MapRenderer::draw_partial_*`, odtworzone w
`world3d_bake.cpp` jako `PartialShapeBounds`/`PartialUvBasisFor`). Gra w rzucie z góry rysuje tylko część tych
ścian (reszta jest dla niej niewidoczna), więc bake po `CoveredBoxFacing` dokłada brakującą stronę na właściwej
płaszczyźnie; jeśli na tej samej płaszczyźnie leży już kopia z przeciwną normalną, nowa strona jest przesunięta o
0,002 komórki wzdłuż własnej normalnej, żeby nie z-fightowała. To naprawiło m.in. tablicę HOTEL (naprawdę czyta
się z północy w 3D) i brakujące ściany pod balkonami. Przy okazji `tileIsObject` uznaje za dekorację także kafle
wycięte w ~20–50 % (kratownice, balustrady): komórka z takim lidem nie jest bryłą i nie zasłania ściany za sobą.
**Podłoga łącznika z sufitu (tura 207)**: blok AIR z własnymi słowami ścian, w środku pokładu (2+ sąsiadów z lidem)
i bez lidu, dostaje podłogę skopiowaną z sufitu nad nim (pierwszy blok wyżej z lidem) — jeden poziom niżej; mapa
nie rysuje tej podłogi, bo kamera z góry jej nie widzi (+428 płytek).

**Spód wiaduktu nad jezdnią (tura 208)**: spód (`undersides`) dostaje też blok z pokrywą i własnymi słowami ścian,
gdy pod nim nie ma żadnego stropu, a niżej w kolumnie jest grunt (pokład przęsła nad ulicą — wiadukt w `wil`
106–110 × 143–144, poziom 4). Wcześniej liczyło się tylko sąsiadów z podłogą na poziomie niżej, a pod wiaduktem
jest tam puste powietrze, więc bryła nie miała spodu i z ulicy pod jej krawędzią widać było niebo. Spód leży
w `z = level` z kaflem własnej pokrywy („kopia sufitu jako podłoga, jeden kafel niżej”): `undersides`
1986 → 4196, świat 300 267 → 302 477 trójkątów.

**Blok-dekoracja to nie masa (tura 206)**: tak samo liczy `solidAt` — sąsiad, którego własne ściany
(`mLeft/mRight/mTop/mBottom`) są obrazkami obiektów (markiza, balustrada), nie jest bryłą, więc ściana
jego sąsiada (np. elewacja budynku za markizą) jest budowana, a nie pomijana jako „wewnątrz poziomu".

**Trzy pułapki** (wszystkie kosztowały po kilka iteracji):
- `glBindSampler(0, 0)` i `(1, 0)` przed każdym przebiegiem 3D — sampler gry nadpisuje parametry tekstury,
- cel to FBO gry, ale prezent musi iść w `SwapBuffers()`, bo `Present()` i resolve MSAA kasują wcześniejsze
  rysowanie,
- `Flush()` kolejki **przed** przebiegiem 3D, potem `InvalidateState()`.

## Mapa w 3D — stan i przełączniki

Gra rysuje świat jako płaskie sprite'y w rzucie z góry, więc w TPP mapa jest **własną geometrią**:
komórka 1×1, poziom klocka = 1 komórka wysokości, lid na `z = level + 1`; kształt z `gmp_block_info`;
tekstury z `gTextureCache_15D8->mTileTextures[idx & 0x3FF]`. Kamera gry zostaje nietknięta — tile
renderer liczy widoczny zakres z jej wysokości, więc zaniżanie jej zwija mapę do kilku klocków.

| zmienna | efekt |
| --- | --- |
| `REG2_3D_TPP=1` (albo klawisz `V`) | tryb zza pleców: mapa z siatek + modele, sprite gracza ukryty |
| `REG2_3D_WARP=1` | zamiast siatek: perspektywiczne przerzucenie gotowej klatki gry (**nie działa** — kopia klatki wychodzi czarna) |
| `REG2_3D_WATERDBG=1` | log `[waterdbg]` w bake'u: pierwsze komórki wody, bbox, liczba komórek wody na blok 32×32 (≥48) |
| `REG2_3D_LIGHTING=classic|modern` | tryb oświetlenia **obu** widoków (domyślnie `modern`: słońce, cienie, błysk, woda; `classic` = płaskie światło oryginału) |
| `REG2_3D_TDSHADOWVIEW=<1\|2\|3>` | widok z góry zamiast obrazu pokazuje swoje liczby (bez mnożenia przez sztukę kafla): `1` R = kształt słońca, G = cień, B = N·L; `2` R = głębia, którą trzyma mapa cienia, G = głębia odbiorcy, B = `v` mapy; `3` pozycja świata w pikselu (`x/256, y/256, z/16`, do `tools/suncheck.py`) |
| `REG2_3D_TDSHADOWDBG=1` | co weszło do mapy cienia top-downu: pudełko, słońce, zasięg, `batches`, ile batchy trafiło do mapy, ile kart sprite'ów i ile modeli aut (`[tdshadow] … sprites N cars M`) |
| `REG2_3D_TDNOSPRITES=1` | top-down bez sprite'ów w mapie cienia (diagnostyka: porównanie z/bez rzucających sprite'ów) |
| `REG2_3D_TDNOCARMODELS=1` | top-down bez modeli aut w mapie cienia (zostają same karty sprite'ów dla reszty; auta nie rzucają wtedy cienia) |
| `REG2_3D_NONEARSHADOW=1` | 3D bez bliskiej kaskady cienia (zostaje sama mapa daleka ±280 komórek — porównanie ostrości) |
| `REG2_3D_NOSPRITECASTERS=1` | 3D bez kart sprite'ów w przebiegu głębi (tylko świat i modele rzucają cień) |
| `REG2_3D_NEARSHADOWSHOT=<plik.pgm>` | zrzut mapy głębi bliskiej kaskady słońca (tylko desktop GL — na OpenGL ES readback głębi nie działa) |
| `REG2_3D_HOUR`, `REG2_3D_YAW`, `REG2_3D_PITCH`, `REG2_3D_CAMDIST` | pora dnia i kamera, do testów bez myszy |
| `REG2_3D_CAMDBG=1` | log `[camdbg] distance/wanted/eye/focus` co 15 klatek TPP — kolizja kamery ze ścianami, odsunięcie boomu i odległość (nigdy poniżej 0,55 przy wolnym miejscu) |
| `REG2_3D_WEATHER=clear|overcast|fog|rain|auto` | pogoda: słońce, mgła, niebo (auto przełącza co 3 min) |
| `REG2_3D_NOMOUSE=1`, `REG2_3D_FLAT=1`, `REG2_3D_PEDDBG=1` | testy: mysz nie rusza kamery, geometria bez tekstur, zrzut sprite'a peds do `ped_sprite_*.ppm` |
| `REG2_3D_NOCAMCOLLIDE=1` | debug: kamera bez kolizji i podnoszenia pitchu (żądany `YAW`/`PITCH`/`CAMDIST` wprost) — A/B kolizji |
| `REG2_3D_SPRITEUPSCALE=<1..4>` | stała skala upscalu sprite'ów (Lanczos-3 + lekki unsharp) — wyłącza dobór w locie dla aut; domyślnie 4, `1` = natywny upload z `GL_NEAREST` (A/B) |
| `REG2_3D_CARTEXSCALE=<1..8>` | stała skala tekstury auta (Lanczos-3 + unsharp) — nadpisuje dobór w locie `CarTextureTier` (jedna skala na sprite na klatkę); `1` = natywne piksele sztuki, do A/B |
| `REG2_3D_CARTEXDBG=1` | log `[cartex]` przy każdej zmianie skali tekstury auta (rozmiar źródła, stara → nowa skala) |
| `REG2_3D_NOSHADOWS=1`, `REG2_3D_SHADOWSHOT=<pgm>` | bez przebiegu cieni; zrzut mapy cieni (**tylko desktop GL** — na kontekście OpenGL ES, który dostaje gra, nie da się odczytać załącznika głębi i zrzut wypisuje `shadow map readback unsupported on this context` zamiast pisać białą stronę) |
| `REG2_3D_SPRITES=1` | **build testowy**: zamiast modeli rysowane są sprite'y gry, płasko w poziomie 3D |
| `REG2_3D_TOPDOWN3D=1` | **build testowy**: kamera **zablokowana** nad postacią (pitch −1,42, 7,5 komórki, mysz nie działa) + sprite'y zamiast modeli; `V` przełącza między tym a obrazem gry |
| `REG2_3D_NOCULL=1` | bez odrzucania batchy (frustum + linia widzenia) — do porównania wydajności |
| `REG2_3D_OCCLUDE=1` | włącza odcinanie linią widzenia (domyślnie **wyłączone**: panel ściany leży w komórce „solid”, więc ray kończył się w jego własnej komórce i ściana cullowała sama siebie) |
| `REG2_3D_NOKEY=1` | klawisz `V` zignorowany (skryptowane przebiegi, które wciskają inne klawisze) |
| `REG2_3D_SHADOWVIEW=1` | podgląd **samego członu cienia**: biel = światło, czerń = cień (świat bez tekstur) |
| `REG2_3D_NOCHASE=1` | wyłącza prowadzenie kamery za autem w TPP (domyślnie **włączone**: kamera trzyma kurs auta, inaczej po pierwszym skręcie „skręcanie jest odwrócone") |
| `REG2_3D_STEERTEST=1` (+ `REG2_3D_STEERPROBE=1`) | przyrząd: wciska przód, potem przód+lewo i loguje znak obrotu sprite'a (`[steertest]`) |
| `REG2_3D_TESTANGLE=<rad>` | kąt testowego modelu (auto i pieszy) — np. `3.1416` pokazuje pieszemu twarz |
| `REG2_3D_TESTPRONE=1` | z `REG2_3D_TESTMODEL=<ped>`: ten model rysowany jako leżący (`AddPedLying`) |
| `REG2_3D_TESTDECAL=1` | z `REG2_3D_TESTMODEL=<n>`: dokłada płaski dekal (ślad/kałuża) przed kamerą — podgląd ścieżki dekali |
| `REG2_3D_CHASE=1` | to samo co opcja **CHASE CAMERA** w menu (CONTROLS); domyślnie wyłączone |
| `REG2_3D_INPUTDBG=1` | loguje bity wejścia, które widzi gra (`[input] forward/back/left/right`) |
| `REG2_3D_DEBUGMENU=1` | panel debug (agent): batche rysowane/odrzucone, koszt, kafle, **dziury**, modele, kamera, fps |
| `REG2_3D_DEBUGVIEW=holes` | rysuje półprzezroczyste magenta pudełka na komórkach **solid bez geometrii** (`untextured` — ramki batchy bez tekstury, `all` — jedno i drugie) |
| `REG2_3D_DUMPHOLES=<file.csv>` | lista dziur (`level,x,y`), raz na bake — do analizy offline |
| `REG2_3D_TELEMETRY=<file.jsonl>` | linia telemetrii co klatkę: świat, kafle, dziury, modele, kamera, plus `"see":{point,normal,tile,cut}` — ściana pod celownikiem (`1` = `reG2-3d-telemetry.jsonl`) |
| `REG2_3D_TELEMETRY_EVERY=n` | telemetria co n klatek (domyślnie co klatkę) |
| `REG2_3D_CAMAT=x,y,z` | kamera patrzy na komórkę zamiast na gracza — oglądanie konkretnej dziury/modelu bez chodzenia |
| `REG2_3D_CARDBG=<file.json>` | wypisuje tabelę `car_info` z gry (sprite, w/h, offsety kół i szyb, drzwi, flagi) — wejście `tools/cars.py` |
| `REG2_3D_DUMPATLAS=<folder>` | **ekstraktor sprite'ów**: zapisuje po jednym atlasie na typ (car, ped, object, code_obj1/2, map_obj, user, font) + manifest JSON |
| `REG2_3D_HIDDEN=1` | okno gry **nie pokazuje się** (kontekst GL i bufor ramki są prawdziwe) — testy w tle bez okna |
| `REG2_3D_FULLSHOT=<plik.png albo .rgba>` | zrzut **własnej klatki gry** (cały obraz: światło 3D + HUD) po `REG2_3D_FULLSHOT_FRAME` klatkach |
| `REG2_3D_FULLSHOT_EVERY=n` | zamiast jednego zrzutu: seria co `n` klatek, numerowana (`shot_0000.png`, `shot_0001.png`, …) |
| `REG2_3D_MAXFRAMES=n` | koniec przebiegu po `n` klatkach (testy, które mają się same zamknąć) |
| `REG2_3D_FLOORDBG=1` | maluje zastępczą płaszczyznę podłogi na czerwono (diagnostyka dziur w mapie) |
| `REG2_3D_PICK=u,v` | **który trójkąt jest pod pikselem**: promień z kamery, najbliższe trafienia (punkt, normalna, UV, kafel), batch-właściciel i jego stan. Wartości `u,v` to 0..1 liczby od lewej/góry. Trafienie rysowane jest zielonym znacznikiem |
| `REG2_3D_PICK_FRAME=n` | klatka, na której `PICK`/`PIXELDBG` odpowiadają (domyślnie 38 — tyle, ile `FULLSHOT_FRAME`) |
| `REG2_3D_PIXELDBG=u,v` | kolor piksela po każdym przebiegu (`sky`, `world`, `models`) — mówi, **który przebieg** zostawił w tym miejscu niebo |
| `REG2_3D_NOCUTSHADOW=1` | cień z wycinanych kafli jako pełny blok (stare zachowanie, do porównania) |
| `REG2_3D_CUTVIEW=1\|2` | magenta na batchach z wycięciem (1: po teście alfy, 2: przed) |
| `REG2_3D_SKIPTILE=<kafel>[,<kafel>…]` | pomija batche tych kafli w przebiegu widoku (co jest za powierzchnią) |
| `REG2_3D_POSVIEW=1` | kolor = pozycja świata (`fract`), żeby piksel sam powiedział, gdzie jest |
| `REG2_3D_SOLOBATCH=lo:hi` | rysuje tylko zakres batchy (binary search, który batch maluje piksel) |
| `REG2_3D_BATCHDBG=<n>` | opis batcha: tekstura, kafel, alfa, box i pierwsze trójkąty |
| `REG2_3D_POOLDBG=1` | cała pula obiektów poziomu (`gObject_2C_Pool`): liczba po typie sprite'a i po `object idx` |
| `REG2_3D_TESTBUSH=1` | tworzy obiekt `bush_11` przed kamerą — sprawdzenie podmiany krzaka na model |
| `REG2_3D_TESTPHONE=1` | tworzy obiekt `blue_phone_not_ringing_163` przed kamerą — sprawdzenie modelu budki i że słuchawka nie świeci w stanie bez dzwonienia |
| `REG2_3D_PHONEDBG=1` | wypisuje raz na unikalną kombinację (obiekt, sprite, paleta, remap) kolory budki próbkowane ze sprite'a (`frame`, `handset`) oraz stan `ringing`/`glow` |
| `REG2_3D_MAPOBJS=1` | lista obiektów mapy (`mpMapObjects`) i definicje obiektów mapy (`mapobjinfo`: sprite, ramki, rozmiar w komórkach) |
| `REG2_3D_GRASSDBG=1` | pierwsze komórki z trawą (shader trawy można obejrzeć na prawdziwym gruncie) |
| `REG2_3D_NOGRASS=1` | trawa bez shadera (goły kafel) — do porównania |
| `REG2_3D_NOBUMP=1` | bez reliefu z kafla (normalna z samej geometrii) |
| `REG2_3D_NOROADWET=1` | jezdnia bez mokrego połysku |
| `REG2_3D_NOKERB=1` | jezdnia (komórki ze strzałkami ruchu) na wysokości chodnika — do porównania z krawężnikiem |
| `REG2_3D_MAPDBG=x0,y0,x1,y1` | bloki mapy z danych gry (`lid`, ściany L/R/T/B, slope) po poziomach 0–7 — do porównania z tym, co rysuje 3D |
| `REG2_3D_HOLEREPORT=<file.csv>` | dziury z pełnym opisem bloku (`level,x,y,lid,left,right,top,bottom,slope,below_lid,above_lid`) |
| `REG2_3D_COORDS=<0\|1>` | ramka współrzędnych w TPP: `cell x,y lvl n`, `pos x y z`, `yaw° (N/NE/…) pitch°` i czwarta linia `see x,y lvl n ±oś tile N [cut]` — co jest pod celownikiem na środku ekranu (najbliższy trójkąt siatki: komórka, poziom, strona, **numer kafla z mapy** i czy kafel jest wycinany). **Domyślnie ukryta**; `F5` włącza/wyłącza (F5 jest jedynym nieprzypisanym klawiszem funkcyjnym — F1/F2 to stacje radia, F3–F12 należy do gry/portu), `REG2_3D_COORDS=1` startuje z włączoną. Prawy dolny róg (`y=320`), żeby nie zasłaniać ikony broni i amunicji |
| `REG2_3D_WALLCHECK=<file.csv>` | kontrola po bake: każda ściana, którą mapa wskazuje kaflem, a której siatka nie zasłania w środku (`uncovered`), każda z kaflem 0 (`notile`), każda **szczelina w elewacji** — bok bloku z dachem bez słowa ściany, między zaścianionymi sąsiadami (`gap`), i każda pusta komórka otoczona ścianami z 2+ stron (`well`). Pierwsze podejrzenie „brakującej ściany” to wiersz `gap` |
| `REG2_3D_POOLDUMP=<file.csv>` | obiekty poziomu z pozycją i sprite'em (`x,y,z,object,sprite_type,sprite_idx,palette,remap`) — jak coś z ekranu trzeba znaleźć w mapie |
| `REG2_3D_DUMPTEX=<folder>` | zapisuje **każdy wgrany kafel** jako `tile-NNN-WxH-<wskaźnik>.ppm` + `tile-NNN-alpha.pgm` (kanał alfa osobno) |
| `REG2_3D_TRIDBG=x,y,z,r[,filtr]` | trójkąty przechwycone w promieniu `r` od punktu; `filtr=1` tylko ściany, `2` tylko pokrywy skierowane w dół; każdy wiersz z **numerem kafla** (`tile N`) i flagą wycinania |
| `REG2_3D_TRIDUMP=<file.csv>` | wszystkie trójkąty bake'u per narożnik (`vax..vcz,ua..vc,nx,ny,nz,tile,alpha,bake`) — `bake=1` to powierzchnia dobudowana przez bake (gra jej nie narysowała), `bake=0` to trójkąt samej gry; do **diffu bake'ów** i weryfikacji reguł UV |

### Ekstraktor sprite'ów (`REG2_3D_DUMPATLAS`)

Przy starcie gra przegląda własny cache sprite'ów (`gTextureCache_15D8->GetSpriteTexture`) dla typów 1–8:
bazowo do liczby sprite'ów typu (dawniej 512 — kończyło strony na obiektach `code_obj1` 547+, więc sygnalizacja 548–551
była tylko w remapie) z paletą `sprites_2`, a potem **wszystkie remapy danego typu** z jego własnego
`RemapTextureSet` (`mCarRemapTextures`, `mPedRemapTextures`, `mCodeObjRemapTextures`, `mMapObjRemapTextures`,
`mUserRemapTextures`), składając z nich **stronę atlasu 1024 px szerokości** i zapisując:

```
atlas_<typ>.rgba   nagłówek "RGBA" + szerokość + wysokość, potem piksele (format czytany przez tools/rgba_to_png.py)
atlas_<typ>.json   {"page","width","height","sprites":[{"name":"ped_003_p0","x","y","w","h"}, ...]}
```

Do tego osobna strona **`atlas_damage`** — tekstury zniszczeń aut (`GetCarDamageTexture`, 64 wpisy), z których
będzie robiony model zniszczeń.

Nazwa wpisu to `typ_indeks_p<prawdziwa paleta>_r<remap>`: `p` to numer palety, który zwraca
`Gtx::GetTruePalette` (dla peds 3118–3170, dla aut 3081–3117), `r` to wariant remapu. To właśnie te warianty dają
**ubrania NPC i lakier aut** — sprawdzone: `atlas_ped` 25 634 wpisów (24 648 z remapem), `atlas_car` 3 361
(2 772 z remapem). Licznik w logu: `[render3d] atlases: 9 pages written to <folder>`.

### Zestaw atlasów do modeli (`tools/build_atlases.py`)

Zrzut z gry jest surowcem; strony, które leżą w `addons/atlases`, buduje:

```powershell
python tools\build_atlases.py --dump "D:\Games\GTA 2\dumped\atlas" --out "…\addons\atlases" --scale 2
```

- **osobne runy dla stanów**: `ped_stand` i `ped_lie` (martwy/leżący NPC nie miesza się z klatkami stojącego, więc
  wzrost i sylwetkę bierze się z właściwej grafiki), `car_body`, `car_door` (otwarte drzwi) i `damage` (maski
  zniszczeń),
- `state` = pozycja klatki w bloku ósemki (klatka animacji odtwarzana przez grę), `pose` = `stand|lie|body|door`,
- `palette` i `remap` przy każdym wpisie: ubrania i lakiery rozróżnialne bez porównywania pikseli,
- **skalowanie 2× (Lanczos)** stron `ped_*`, `car_*`, `damage` — z nich powstają tekstury modeli; strony `font`,
  `user`, `code_obj`, `map_obj` zostają w 1× jako materiał odniesienia,
- duplikaty (ta sama grafika pod wieloma paletami) są składane raz; wpisy wskazują ten sam prostokąt,
- `ped.rgba` / `car.rgba` (ładowane przez pass 3D) pisane z bazy — paleta 2, remap 0, w 1×, bo tekstura ponad limit
  sterownika nie wczyta się wcale.

**Uwaga:** `addons/atlases/user.png` w starym zestawie ma **złe kolory** (twarze w sepii, białe napisy) — nowy
`atlas_user` z ekstraktora jest poprawny (sprawdzone: te same twarze, bronie i fonty w prawdziwych kolorach).

### Analiza sprite'ów auta (`tools/spritescan.py`)

Zanim powstanie model, sprite jest rozkładany na części — i to jest obrazek do obejrzenia, nie do zaufania:

```sh
python3 tools/spritescan.py --atlases "GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json \
    --out dumped/parts [--only 0,30]
```

Dla każdego auta pisze `parts_<NNN>.png` (sprite | role | części | rzeźba) i `parts.json` (kabina, koła, lampy,
piksele szyb/dachu). Kroki: orientacja do pionu → k-means na kolorach → role **względne** wobec jasności sprite'a
(lakier/ciemne/jasne) → koła jako ciemne bloby przy krawędziach → **okna zmierzone wzdłuż osi auta** (niżej) →
lampy jako jasne bloby na końcach → **rzeźba** = odległość od krawędzi (karoseria) + jasność (detal), szyby
obniżone.

**Okna (`_measured_windows`).** Wzdłuż środkowej linii sprite'a (środkowa trzecia szerokości) liczy się na każdy
wiersz jasność i **chromatyczność** (kolor z wy dzieloną jasnością), a potem:

- **dach** to najdłuższe jasne pasmo (`L ≥ 0,80·ref`) siedzące wewnątrz sylwetki — na 68 z 83 aut się znajduje,
- **szyba** to pasmo **innego koloru** niż lakier (`odległość chromatyczności od lakieru > 0,55·max`), przyległe do
  dachu z przodu (przednia szyba) albo z tyłu (tylna) — to rozdziela ciemną maskę (ten sam lakier w cieniu) od
  szyby; na jałowym pasie tolerancja 6 % długości,
- **kabriolet/roadster** (brak jasnego dachu, ciemne chłodne pasmo w środku) to `canopy`: cała kabina jest szkłem,
  końce pasma to skosy szyb. Pasmo canopy idzie **po chromie** (`distance > 0,20` od lakieru), nie po jasności —
  wcześniej jasne odbicie na bąblu (Beamer, Minx, Morton, Maurice, Arachnid, T-Rex) przecinało ciąg i kanapa
  wychodziła o kilkanaście wierszy za krótka (tura 224: Beamer 63..85 → 61..105, co zgadza się z artem);
- **dzielona przednia szyba** (`windscreen_split`, tura 224): w pasie szyby szuka się jaśniejszej kolumny środkowej
  (słupek ≥ 0,12) albo przerwy w masce szkła — 41 z 83 aut. W modelu daje słupek: `build_threebox` (od podstawy
  szyby do 80 % jej długości, poza teardrop/bubble) i `build_onebox` (po `body_top(z)` do `cab_rake * 0,86`), plus
  słupek na krawędziach bocznego pasma okien jest stacją loftu, więc krawędź szyby jest linią, nie piłą.

Wynik idzie do speca (`glass: {roof, windscreen, rear_window, canopy}`) i **z niego buduje się geometrię**. Gdy
art nie daje pasm, zostaje dotychczasowe przybliżenie z tabeli gry (`front_window`/`rear_window` — to offsets
**bocznych** szyb, nie krawędzie kabiny; dlatego stare kabiny stały ~20 wierszy za daleko w tył). **Tura 183**:
`glass_mask`/`roof_mask` w `SpriteParts` są klasyfikowane per-pixel (bez prostokątnych pasm przez całą szerokość
auta), a w `build_car.py` boczne szyby trójbryłowych aut (i Beetle'a) kończą się na linii dachu
(`roof_rail = cabin_top − 0,26·(cabin_top − belt)`, normalna boku `|ny| < 0,20`), nie na szczycie dachu; szyby
drzwi są przycinane do strefy między słupkami A/C. Wyjątkiem są auta z prawdziwie szklanym dachem (`canopy`, np.
Schmidt — hiperauto z `shape.body = hypercar`), którym cała kabina zostaje szkłem.

**Łuk przedniej szyby (`glass.windscreen_bow`, tura 198).** Sprite jest obrazem auta z góry, więc szyba, która
owija się w słupki, ma w planie **łukowate czoło**: środek szyby zaczyna się dalej w stronę maski niż jej skrajne
kolumny. `SpriteParts.windscreen_bow()` (`tools/spritescan.py`) liczy to wprost z maski szkła — średnia
pierwszych wierszy szkła na skrajnych kolumnach minus wiersz na środku, w pikselach sprite'a (`px`), razem z
połową szerokości, przy której to zmierzono (`half_px`). `tools/cars.py` wpisuje wynik do `glass.windscreen_bow`.
Zmierzone dla 57 aut; wyraźny łuk (≥ 0,3 px i zmierzona szyba) ma 20 — Meteor 47: 5,5 px, Meteor 48: 5,0,
Hachura 49: 4,75, Michelli 53: 3,75, Trance-Am 62: 3,5, Miara 37: 2,62, Stinger 46: 2,38, Z-Type 70: 2,25.
Geometria: `loft()` i `loft_dome()` przyjmują `warp_z(x, z)` (przesunięcie punktu wzdłuż auta), a `build_car.py`
składa z pomiaru `windscreen_warp` — łuk jest **quartic** `(x/half)^4`, bo tak wygląda sprite (płaski środek,
skrajne kolumny ruszają się dopiero przy 0,7–0,9 połowy szerokości), jest przycięty do zmierzonej połowy
szerokości szkła (szklarnia jest szersza niż szkło i dalsze przedłużenie zjadało całą szybę), ograniczony do
0,5 długości pasa szyby i wygasa do zera na krawędzi dachu (żeby dach został prostopadły do nadwozia). Liczy się
tylko dla zmierzonych szyb (`windscreen_measured`) — pasmo z tabeli dałoby łuk z szumu.

**Plan szyby i zaokrąglone narożniki (tura 225).** `SpriteParts._glass_band` liczy z maski szkła dwie rzeczy:
`half` (najszerszy punkt szyby jako udział połowy szerokości karoserii) i `corner_front`/`corner_rear` (odcinek od
końca pasma do miejsca, gdzie szkło osiąga 90 % szerokości = promień narożnika jako udział długości pasma). Spec:
`glass.windscreen_band`, `glass.rear_band`. W `build_car.py` `loft()`/`loft_dome()` podają do `material_of` także
**x** ściany, a szkło wycina `glass_round_allow(half, radius, edge, span)` (ćwierć okręgu: przy końcu pasma szkło jest
węższe o `radius`, pełne `half` ma `radius` w głąb); `radius = min(corner·span, 0,22·span, 0,45·half)`. Test po x
zastępuje normalną (`|n.x| < screen_shoulder`), bo krawędź po x idzie po linii pierścienia loftu, a po normalnej
schodkowała. `SpriteParts._split_post` daje dodatkowo `glass.windscreen_post = {present, x, w}` — słupek zmierzony
(co do położenia i szerokości), nie tylko wykryty.

**Ramy drzwi i okien (tura 225).** `build_threebox`: poziomy loftu `(belt, belt+sill, roof_rail−rail, roof_rail)` —
szyba to środkowa banda, a szyba w drzwiach przechodzi `panel_window_ok(z, y, z0, z1, y0, y1, margin, radius)` (rama
na obu końcach drzwi + zaokrąglone narożniki). `build_onebox`: te same poziomy ramy (`band_lo`, `band_hi`), drzwi z
ramą, pasmo boczne tylko na ścianie zwróconej w bok; stacje loftu na granicach pasma okien (dla „cab" także na
`cab_rake`, tylna ćwiartka 0,82..0,88).

**Szyby dużych pojazdów (`build_onebox`, tura 224).** Van, bus, APC, buggy i train mają szybę przednią wąską
w środku szerokości (`|n.x| < 0,30` — lakierowane słupki A i zaokrąglone narożniki od linii `barrel`), kończącą się
na 86 % skosu kabiny (`cab_rake * 0,86`), a nie płótnem od progu do dachu i od krawędzi do krawędzi. Tylna szyba
tą samą regułą (`1 − 0,86·tail_rake ≤ t ≤ 1 − 0,02`) — wcześniej `|n.x| < 0,45` z `t ≥ 1 − tail_rake − 0,02`
malowało szkłem róg i zawijało je na bok (bus). Boczne pasmo okien to tylko ściana zwrócona w bok (`|n.x| > 0,55`)
i ma **stacje loftu na granicach pasma** (`is_window`: 0,05/0,22/0,82/0,93 dla „cab", 0,06/0,94 dla „full",
0,25/0,75 dla „slit") — krawędź szyby jest linią stacji.

### Części auta pixel po pixelu (`tools/carparts.py`, tura 185)

`SpriteParts` daje tylko grube maski (lakier, szkło, dach, opony, lampy). `tools/carparts.py` dokłada **mapę
części per-pixel**: maska każdej części to spójny obszar pikseli, nie prostokąt ani pasmo wierszy. Klasy:
`hood`, `roof`, `trunk`, `glass`, `side_glass`, `door_left/right`, `lamp_front/rear`, `bumper_front/rear`,
`grille`, `mirror`, `detail`, `trim`, `tyre`, `rim` (`tools/carparts.py --atlases ... --cars ... --out dumped/parts`
pisze `parts_<NNN>.png` i `parts.json`). Dla każdej klasy liczy prostokąt, powierzchnię, położenie w poprzek (%)
i wzdłuż auta, a dla lamp, kratek, lusterek i detali także **kontur** `profile` = wiersze `[z, x_lewy, x_prawy]`
znormalizowane do szerokości auta w tym wierszu; generator (`build_car.py`) robi z tego cienkie bryły o tym
kształcie (`add_contour_part`), a nie pudełka.

Analizator znajduje też drobne elementy na górnych panelach: jasne/chromowe **ozdoby** (ornamenty, szyldy) i
ciemne **wenty** (szerokie plamy na masce/dachu/bagażniku). `tools/cars.py --dump-spec` zapisuje wynik w
`spec["parts"]`; `build_car.py` używa go do lamp (obrys z maski zamiast domyślnych pudełek), zderzaków (szerokość,
wysokość i chrom/trim z maski), kratki (kontur i materiał) oraz ornamentów/wentów. `tools/spritemap.py` rysuje tę
samą mapę jako panel `parts` w audycie. Koła (`spritescan._find_wheels`) mają teraz ograniczenie rozmiaru i
kształtu — ciemny pas boku auta nie jest już „oponą" (na B-Type blob 57 px wysokości zjadał dach), a dla aut z
tabeli `front_wheel`/`rear_wheel` brakujące koło jest dobierane w oknie wokół osi. Wszystkie 83 auta:
`build_models.py --only car_` = **145 860 trójkątów** (średnio 1757 na auto, max 3082) — wzrost z 124 548 to
geometria zmierzonych detali/lamp/ozdób, nie zwiększenie siatki karoserii.

### Sekcje sprite'ów aut (`tools/spritesections.py` + `tools/sprite_study.py`)

Model nie powstaje piksel po pikselu z sylwetki: sprite jest cięty na **sekcje** wzdłuż długości auta i to ich
uśrednione wymiary idą do Blendera. Sekcje (`tools/spritesections.py`): `nose` (maska/bonnet lub czapka vana),
`windscreen`, `roof`, `rear_window`, `tail` (bagażnik/paka); auto bez zmierzonych pasm (bus, pociąg, czołg) to
jeden `body`. Każda sekcja ma: `row0`/`row1` (zakres wierszy sztuki), `fraction` (udział długości), `half`,
`half_start/half_mid/half_end` (pół szerokości w komórkach: początek / środek / koniec sekcji) i `taper`. Do tego
`corner` (jak długo sylwetka wchodzi od końca do 95 % szerokości — promień zaokrąglenia przodu/tyłu) i `axles`
(offsety kół z tabeli gry jako udział długości).

```sh
# jedna sztuka
python3 tools/spritesections.py --atlases "GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json --only 50
# badanie całej listy: agregaty na typ auta, wartości odstające, montaże i tabela mediana (prior) na typ
python3 tools/sprite_study.py --atlases "GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json \
    --out dumped/sprite-study --render --prior-out assets/specs/cars/sections_prior.json
# co się przesunęło między dwoma przebiegiem detektora (strojenie algorytmu)
python3 tools/sprite_study.py --compare dumped/sprite-study/sections.json /tmp/sections-new.json
```

`tools/sprite_study.py` liczy na typ auta (`car`, `sports`, `van`, `truck`, …): który układ sekcji przeważa
(`three-box`/`cab-box`/`box`/`plain`/`canopy`), medianę i kwartyle udziału każdej sekcji, medianę `corner` i `axles`,
wypisuje **odstające auta** (sekcja dalej niż 10 pp od mediany swojego typu — to jest wskazówka, żeby obejrzeć
sztukę, nie wyrok), rysuje `montage_<typ>.png` z sekcjami nałożonymi na sztukę i zapisuje `sections.json`,
`report.txt`, `outliers.txt`. `--prior-out` zapisuje tabelę median (`assets/specs/cars/sections_prior.json`), a
`--prior-in` sprawdza wobec niej dany przebieg (lista niezgodności).

Stan (2026-12): 83 auta, **72 z zmierzonymi pasmami**, 11 bez (pociągi, czołg, bus, część vanów — jeden `body`);
typy: `car` 12/14, `sports` 21/22, `compact` 8/9, `van` 11/12, `truck` 4/5, `limo` 3/3, `pickup` 2/2. `--prior-out` daje np. dla typu `car`:
`nose 15,6 % · windscreen 3,5 % · roof 30 % · rear_window 4,3 % · tail 42 %`, `corner 0,05/0,05`,
`axles 0,19 / 0,78`.

Wszystkie wiersze poniżej (`row0`, `row1`, `sections`, `glass`) są w **odwróconej sztuce**: `SpriteParts` obraca
wiersze tak, żeby `row 0` był przodem auta (w buforze gry pierwszy wiersz to tył — patrz „Orientacja sprite'a auta").

### Profil boczny: wysokości, których góra nie pokazuje (`tools/vehicle_profiles.py`)

Sprite auta to zdjęcie **dachu**. Wszystko, co da się z niego zmierzyć — długość, szerokość, sekcje wzdłuż auta,
przebieg szyby, koła — leży w planie. **Wysokości nie ma w sztuce ani jednego piksela**: nie ma widoku z boku, więc
nie da się zmierzyć, jak wysokie jest nadwozie, gdzie kończy się próg, gdzie idzie linia pasa i jak wysoko sięgają
szyby. Te liczby są **zgadywane** — i dlatego muszą być w jednej tabeli z uzasadnieniem, a nie rozsiane jako literały
po builderach (stąd van miał pasmo szyb 44–74 % wysokości, jak autobus, i płaską płytę pod nim).

Skos szyby czołowej i tylnej w modelu **idzie po wierszach pasma z pomiaru** (tura 137): dopóki builder wymuszał
skos ≥ 0,75 wysokości kabiny, szkło modelu leżało na wierszach maski i shader nakładał na nie piksele maski zamiast
okna. Teraz `PlanUv` dla ścian wewnątrz sylwetki (skos kabiny) czyta plan na własnym z, a pasmo końca sprite'a
dostaje tylko prawdziwy koniec bryły (`insideZ`, ten sam test co w `PlanRimUv`). Drzwi mają własną szybę
(`car_glass_door_N`, wspólny zawias z poszyciem).

Metoda to „zmierz plan, zgadnij bok i trzymaj jedno z drugim powiązane":

- **plan** — z `tools/spritesections.py`: sekcje, szerokości, przebieg szyby, skos kabiny, promienie końców;
- **bok** — tabela `PROFILES` w `tools/vehicle_profiles.py`, na typ auta (`van`, `bus`, `truck`, `pickup`, `tractor`,
  `apc`, `buggy`, `train`, `wreck`, …) z kilkoma wyjątkami po stylu (`STYLE_OVERRIDES`: `truck/fire`,
  `truck/garbage`, …);
- **powiązanie** — wysokość nadwozia nadal skaluje się z szerokością sprite'a (`height`, ta sama heurystyka co
  zawsze — sprite'y są rysowane przysadziście), a skos przedniej szyby bierze się ze zmierzonego planu (`rake`),
  więc kąt wynika z proporcji profilu. Jedna liczba w tabeli przesuwa wszystkie auta danego typu tak samo — to
  znaczy, że zgadywanie jest **strojalne**, a nie przypadkowe.

Co znaczy każda liczba (ułamki wysokości nadwozia od ziemi):

| klucz | znaczenie |
|---|---|
| `height` | wysokość nadwozia jako wielokrotność szerokości sprite'a (przed clampem w builderze) |
| `sill` | góra ciemnego pasa progu (rocker) — najniższy poziom boku |
| `belt` | dół bocznej szyby (linia pasa) |
| `win_top` | góra bocznej szyby (linia dachu) |
| `top_scale` | jak szeroki jest dach wobec pasa (tumblehome); zaokrąglenie ramienia to łuk sekcji |
| `window` | gdzie bok ma szkło: `cab` (szyba kabiny) · `full` (pasmo z słupkami) · `slit` (szczeliny) · `none` |
| `rake`, `rear_rake` | gdzie zaczyna się dach kabiny / tylna szyba (ułamek długości; 0 = brak skosu) |
| `bonnet`, `bonnet_top` | długość i wysokość **maski** przed przednią szybą (ułamek długości / wysokości nadwozia) — tylko Medicar (34), jedyny van z maską (tura 209) |

Tabela jedzie do speca (`profile` w `car_spec_NNN.json`, `cars.py --dump-spec`), a `build_onebox` /
`build_cabbox` / `build_tractor` / `build_threebox` czytają z niej wysokości, `sill` (dodatkowy poziom w sekcji:
pasmo progu → `TRIM`), `belt`/`win_top` (pasmo szkła) i `top_scale`. `python3 tools/vehicle_profiles.py` wypisuje
tabelę.

**`beetle` (model 8, „Bug", tura 144)** to osobny typ: jedna kopuła od maski przez kabinę po tył (żadnego
osobnego bagażnika, płaskiego dachu ani pionowej kabiny na tubie), przekrój jajowaty (`dome_section` — najszerszy
punkt na 42 % wysokości, więc bok nie ma pionowej ścianki), błotniki wystające do samej sylwetki sprite'a z
okrągłymi reflektorami na przednich, a linia dachu wynika wprost z pasm sprite'a (maska → szyba → dach → szyba
tylna → tył). Wcześniej model szedł przez `build_threebox` z typem `compact` i czytał się jak van.

### Drzwi: ile ich jest, gdzie i na czym wiszą (tura 145)

Trzy źródła, żadne zgadywane:

* **tabela gry** — `car_info.num_doors` + `door_info {rx, ry}` (`gGtx_0x106C->get_car_door_data`, w specach jako
  `doors` / `door_px`). `rx` to bok auta w pikselach od środka, **zawijany o komórkę** (`Car::GetDoorWorldPosition`:
  `|rx| >= 64` → `rx ±= 64`), więc `rx = 64` to drzwi w **tylnej ścianie** (vany, box truck, medicar, SWAT van),
  a `rx = 84` to bok autobusu (40-pikselowy sprite). `ry` to pozycja wzdłuż auta (plus = przód);
* **animacja drzwi w sprite'cie** — `Car_Door::AnimateOpening` = bity `kDoorFirstDeltaIdx_61A808 = {7, 24, 11, 28}`
  (4 klatki na drzwi), `DamageAreaFlags::ApplyDamageDeltas` nakłada `sprite_delta::ApplyToPixels` (albo
  `ApplyMirroredToPixels` dla drzwi 1 i 3 — ta sama grafika odbita). Zrzut: `atlas_car_open.*`
  (`open_<model>_d<door>_f<frame>`), pisany przez `REG2_3D_DUMPATLAS`;
* **pomiar** — `python3 tools/doors.py --dump <folder atlasu> --out assets/specs/cars/doors.json`: piksele zmienione
  wewnątrz sylwetki = przestwór drzwi (zakres rzędów → `z0`/`z1` w komórkach), zmienione poza sylwetką = skrzydło,
  więc koniec przestworu najbliższy skrzydłu to **zawias** (`hinge_z`). `cars.py --dump-spec` wkłada to do speca jako
  `door_art`.

Model: `door_spans()` w `tools/blender/build_car.py` bierze `z0/z1/hinge_z` z pomiaru (bez pomiaru — stary szacunek z
`door_px`); `REAR_DOORS` (drzwi w tylnej ścianie) dostają dwa skrzydła `add_rear_doors()`.

**Klamki = drzwi (tura 198).** Spec niesie `seats` (`passengers` z tabeli gry + kierowca), a `add_door_handles`
przy `seats <= 3` kładzie **jeden zamek na bok** — tabela gry dzieli jedno drzwi dwumiejscowego auta na dwa wpisy
i na każdym z nich wisiała klamka. Jedyny taki przypadek to Schmidt (`doors 4`, `seats 2`): miał 4 klamki
(z = −0,092 i +0,142 na bok), ma 2 (z = −0,056). Zawias idzie do pliku jako
`extras.hinge = "rear"` na materiałach drzwi → `models3d.cpp` czyta `Material::mHinge`, a `models3d_draw.cpp` bierze
`mMax[2]` zamiast `mMin[2]` i grupuje panel z szybą po znaku x zawiasu (dwa skrzydła tylnych drzwi otwierają się
osobno, na zewnątrz).

### Krawędź sprite'a jako bok auta („rim", tura 121)

Sprite auta nie jest płaskim planem: artysta narysował nadwozie widziane prawie z góry, więc **ostatnie kilka
pikseli przy krawędzi sylwetki to widoczny bok auta** — cień ramienia, cięcie drzwi, zderzak na końcach. Do tej tury
bok modelu brał próbkę z połowy planu (od środka do krawędzi), czyli rozmazywał na bok dach i maskę.

- `tools/spriterim.py` — pomiar: dla każdego wiersza sztuki **głębokość pasma krawędzi** z lewej i prawej:
  jasność bazowa wiersza to 85. percentyl (dach jest najjaśniejszy), idziemy od sylwetki w głąb, dopóki piksel jest
  ciemniejszy niż 0,8·baza (limit 45 % półszerokości, wiersz zupełnie ciemny → 15 %), minimum 1 px.
  `rim(parts)` → `{depth_px, half_px, ratio, rows}`; `side_strip(parts, side=)` zwija pasmo w obraz
  `16 × wysokość` (kolumna 0 = najbardziej zewnętrzny piksel, 15 = granica z dachem); `strip_image()` rysuje oba
  boki obok siebie. CLI (`--atlases --cars --out [--only]`) zapisuje `rim_NNN.png` + `rim.json`.
  Zmierzone: `ratio` 0,15–0,57 (B-Type 50: 13 px z 33 = 0,39; van 68: 16/40 = 0,40; autobus 11: 14/40 = 0,35;
  kabina ciężarówki 63: 6/40 = 0,15 — tam sylwetka jest wąska i pasmo cienkie).
- **renderer** (`port/renderer/models3d_draw.cpp`) buduje te same pasma **przy wczytaniu sprite'a** (żadne piksele
  sztuki nie są zapisywane w modelu): `BuildRimStrip` (pasmo lewe + prawe, jeden wiersz na wiersz sztuki) i
  `BuildEndStrip` (pasmo tyłu + pasmo przodu, jedna kolumna na kolumnę sztuki) idą do tekstur `mRimId`/`mEndId`
  (`GL_RGBA8`, `LINEAR`, `CLAMP_TO_EDGE`), zbudowanych w `SpriteTexture()`.
- **rozmiar pasma liczy się per sprite** (tura 123): `BandSize()` bierze **medianę** zmierzonych głębokości
  (wierszy dla boku, kolumn dla końców), przyciętą do 2–24 px, a `ClampDepth()` ogranicza pojedynczy wiersz do
  2× mediany lokalnej (przed uśrednieniem — `SmoothDepth`, okno 5). Tylko piksele, których pomiar jest pewny, są
  rozciągane. Pasmo końca ma **osobną** liczbę wierszy dla tyłu i przodu (`mEndRear`/`mEndFront`). Przykłady:
  B-Type 50 — bok 13 px, tył 4, przód 2; van 68 — 15 / 4 / 6; ciągnik 63 — 6 / 21 / 24; bus 11 — 13 / 4 / 4.
- **shader** (`kFS`): `PlanRimUv(p, n)` wybiera trzecią składową: 0 = dach/maska → dotychczasowy `uSheet`
  (`q.y > 0,7`), 1 = flanka → `uRimTex`, 2 = przód/tył → `uEndTex`. Współrzędna wzdłuż wysokości to
  `t = y / uPlanSize.z`: `t = 0` (próg) → kolumna 0 (zewnętrzny piksel), `t = 1` (dach) → ostatnia kolumna pasma.
  Szerokości pasm idą jako `uRimBand = (rimColumns, endRear, endFront)`, więc shader nie zakłada stałych 16:
  `u = (side*band + t*(band-1) + 0.5) / (2*band)`, a dla końca `v = (base + t*(bandEnd-1) + 0.5)/(rear+front)`.
  Wyostrzanie (unsharp mask) tylko dla `rimUv.z < 0,5`, bo pasmo jest wąskie i resamplowane.
- **wygładzenie**: głębokość pasma jest uśredniana po 5 wierszach (`_smooth_depths` w `spriterim.py`, `SmoothDepth`
  w `BuildRimStrip`/`BuildEndStrip`) — próg per wiersz szumi o piksel albo dwa (szew, highlight, dither sztuki) i
  każdy skok głębokości to widoczny stopień na boku modelu.

### Tekstura auta: 4× Lanczos-3 + anizotropia, bez bloków i bez rozmycia (tura 162)

Gra oddaje sprite auta w swojej rozdzielczości (56×64 px na auto), a w TPP powiększenie na ekranie to 3–5×.
Natywny upload z `GL_NEAREST` (tura 134) dawał twarde bloki wielkości kilku pikseli; wcześniejszy Catmull-Rom 4×
+ `GL_LINEAR` + unsharp dawał rozmycie i halo. Teraz `SpriteTexture()` (`port/renderer/models3d_draw.cpp`):

- **`UpscaleLanczos()`** skaluje sprite (i pasma `BuildRimStrip`/`BuildEndStrip`, też 4×) **4× filtrem
  Lanczos-3**, na kolorze **premultipliowanym** (krawędź sylwetki bez ciemnej obwódki), a potem robi lekki
  **unsharp 0,40** na texelach 4× (promień 1 texela = 1/4 piksela sztuki — kontrast wraca, halo nie ma).
  Od tury 171 wagi Lanczosa są precomputed na fazę (`LanczosTable`, skala całkowita = `scale` wzorców) i wiersz
  źródła jest rozpakowany raz do floatów premultipli — bez `sin()` w pętli i bez podwójnej konwersji kanałów
  (benchmark 124×128: 4× ~8 ms zamiast ~27 ms, 8× ~29 ms zamiast ~107 ms).
  Źródłem są wyłącznie piksele oryginalnego sprite'a z gry (żadnej sztuki w `.glb`, żadnego pliku z upscalem);
  `mRect`/`mTexel` zostają w jednostkach oryginalnej sztuki, więc `uPlanTexel` i pomiar pasma działają bez zmian
  (shader brał `1/textureSize()` do wygładzania panelu — teraz `uPlanTexel`, bo tekstura jest 4× większa).
- **filtrowanie**: `MAG_FILTER = GL_LINEAR` (4× texel już nie jest blokiem), `MIN_FILTER =
  GL_LINEAR_MIPMAP_LINEAR`, a przy `GL_EXT_texture_filter_anisotropic` **anizotropia 8×** (do 16, jeśli karta
  daje więcej) — bok i maska auta widziane pod kątem trzymają ostrość jak dach.
- `REG2_3D_SPRITEUPSCALE=1` wraca do natywnego uploadu z `GL_NEAREST` (A/B); domyślnie 4. `textureSize` w
  `kSceneFS` wygładzaniu panelu nie jest już używane; `GL_LINEAR` + anizotropia to jedyne zmiany stanu GL.

### Geometria aut: mniej trójkątów przy tym samym obrysie (tura 162)

`tools/blender/build_car.py`: domyślne `arc` sekcji `rounded_section` 6→**3** (dach/ramiona: 6→3 segmenty
na 90°), `dome_section` (beetle) 8→**5**, `wheel` `sides` 10→**8**, koło-podkładka (`with_liner`) 12→**8** stron
i **`hub=False`** (hub i tak zasłonięte), rury 10/12→8, cienkie wydechy 8→6, `PROFILE_TOLERANCE` 0,004→**0,0055**
komórki (0,75 px sprite'a ±). Efekt na wszystkich 83 autach: **168 260 → 116 288 trójkątów (−31 %)**; `modelsheet`
`--check` na próbce 0/8/50: `plan_iou` identyczne co do tysięcznej (0,976 / 0,958 / 0,955), `open` 300/316/300 →
164/172/164, matematyka bez zmian. Modele w `assets/models/cars/car_*.glb` przebudowane z tych samych speców
(`blender -b --factory-startup --python tools/blender/build_car.py -- <spec> <out.glb>`).

### Detale nadwozi: wyliczone z własnej sekcji, nie „doklejone” (tura 169)

`tools/blender/build_car.py`: każdy builder kończy `add_*` z sekcji wspólnej, a pozycje są liczone z **tej samej
sekcji przekroju, którą zbudował loft** (`rounded_half_at` / `dome_half_at` + `section_half_at`, dokładnie te same
argumenty `half_width / y_bottom / y_top / top_scale`), dzięki czemu nic nie odstaje od burty ani w nią nie wpada.

| detal | gdzie / jak liczony | koszt |
| --- | --- | --- |
| pas progowy (`add_rocker_strip`) | dolna listwa burty między łukami kół, 3 segmenty na stronę, 0,003 nad powierzchnią | 12 tri |
| krawędź łuku koła (`add_arch_lips`) | cienki pierścień wokół otworu wyciętego przez loft, ten sam środek `(z_koła, r_koła)` i promień `arch_radius`, 5 segmentów górnego łuku | 40 tri |
| klamki (`add_door_handles`) | po jednej na skrzydło z tabeli `DOORS`, na końcu skrzydła, długość `clamp(0,36·szer. drzwi, 0,036..0,072)`, na panelu drzwi (`+0,013` dla skrzydeł `flank_panel`, 0 dla ciętych z loftu) | 12–48 tri |
| lusterka (`add_mirrors` + `mirror_base`) | mała główka 0,008 × 0,010..0,018 × 0,013..0,022 na A-słupku, `max(flank, half+0,010)` gdy skrzydło szyby dochodzi do tego z; wypust ≤ 0,019 komórki od burty | 24 tri |
| boczne znaczniki (`add_side_markers`) | bursztynowy przód / czerwony tył, 0,085·długości od końca, 0,006 grubości, na wysokości lamp | 48 tri |
| tablica (`add_plate`) | 0,24·szer. (max 0,11) × 0,018..0,030, 0,008 grubości, 0,009 przed końcem (na zderzaku) | 12 tri |
| atrapa (`add_front_grille`) | ciemna płyta + chromowana listwa na nosie, szer. `min(0,34·szer., 1,3·półnosa)`, 0,012 grubości | 24 tri |
| wydech (`add_exhaust`) | krótka rura 6-boczna 0,008..0,010 promienia po prawej stronie tyłu, pod zderzakiem (`base + r + 0,006`); pominięty u hypercara (ma dwa wydechy), ciągnika (kominy), czołgu/przyczepy/pociągu | 24 tri |

Auto z pełnym zestawem dostaje ~200 tri (mediana +100, max +232); wszystkie 83 auta: **116 312 → 126 296 tri
(+8,6 %)**, wciąż 24 % mniej niż 168 260 przed optymalizacją tury 162; degeneraty 0, odwrócone winding 4 i otwarte
powierzchnie bez zmian (te same co przed turą). Szerokość zewnętrzna rośnie najwyżej o **0,033 komórki** (lusterko
Box Trucka), mediana 0,003. `modelsheet.py --models assets/models --out … --no-sheets` (czyta podkatalogi rekurencyjnie) podaje te liczby dla
wszystkich modeli; `--size 512` pokazuje detale w widokach.

### Orientacja sprite'a auta: przód jest na dole sztuki (tura 122)

**Błąd, który to wyjaśnił:** gra rysuje kwadrat sprite'a z uv (0, 0) w lewym-tylnym narożniku auta
(`Draw::DrawFigure`: wierzchołek 0 to `(-half_w, -half_h)` z `u = v = 0`), więc **pierwszy wiersz sztuki to tył
auta, a ostatni to przód**. Potwierdzają to piksele świateł z delty gry: lampa czołowa (`PortLights::LampPixel`,
delta 6) siedzi w dolnych wierszach (dla B-Type 50: `py = +28` z 64 wierszy gry), a w tabeli `front_window` jest
dodatnie w stronę przodu. Cały łańcuch narzędzi zakładał „row 0 = przód" — geometria (kabina, skos, `nose`/`tail`,
płetwy) i tekstura planu były więc **o 180° obrócone razem**, czyli auto jechało „tyłem do przodu".

Co się zmieniło:

- `spritescan.SpriteParts` odwraca wiersze sztuki raz, przy wczytaniu (`rgb[::-1]`, `mask[::-1]`) — od tego miejsca
  wszędzie (sekcje, szyby, lampy, `row0/row1` w specu, `build_car`) `row 0` to przód i nic więcej nie trzeba było
  ruszać w narzędziach ani w builderze;
- renderer: `PlanUv` i `PlanRimUv` liczą `along = 0.5 - p.z / uPlanSize.y` (było `+ 0.5`), fallback dla skosów
  zamienia strony (`q.z <= 0` → dolne wiersze sztuki), a `PlanRimUv` bierze dla przodu **drugą** połowę pasma
  końca (`facing = q.z <= 0 ? 1 : 0`, bo `BuildEndStrip` ma w pierwszej połowie bandę pod pierwszym wierszem sztuki
  = tył). Oś u (lewo/prawo) zostaje: u rośnie z x modelu w obie strony tak samo;
- pomiary po zmianie: 83 auta, **IoU sylwetki min 0,881 / średnio 0,934** (było 0,814 / 0,931), B-Type: `nose` 32 %
  (długa maska), `windscreen` 4,7 %, `roof` 52 %, `rear_window` 3,1 %, `tail` 7,8 % — czyli układ z prawdziwej sztuki.

**Jak to sprawdzić:** `REG2_3D_TESTCAR=50 REG2_3D_TESTSKIN=44 REG2_3D_TESTANGLE=2.4 REG2_3D_PITCH=-0.40` — model ma
maskę z atrapą z przodu (sztuka: jasny „V" na dole), kabinę za nią i krótki tył; wcześniej maska była z tyłu, a na
przodzie siedział tył z „V" jako „bagażnik".
- `REG2_3D_NORIM=1` wyłącza pasma (A/B ze starym próbkowaniem planu). `REG2_3D_TESTCAR=<numer auta>` trzyma przed
  kamerą model auta o tym numerze (`TESTMODEL` to indeks w wektorze modeli = kolejność `readdir`, nie numer auta).
- Analiza: `tools/sprite_study.py` liczy kolumnę `rim px/share` na typ (mediana `depth_px` i `ratio`), wpisuje
  `rim` do `sections_prior.json` i z `--render` rysuje `rims_<typ>.png` (sztuka + rozwinięte pasmo); `cars.py
  --dump-spec` zapisuje `rim: {depth_px, half_px, ratio}` w `car_spec_NNN.json`.

### Anatomia auta: wewnętrzna specyfikacja (`docs-3d/CARS-3D.md`, tura 136)

Gdzie w sprite'cie każdego z 83 aut leży maska, szyba czołowa, dach, tylna szyba i bagażnik — jednym dokument
generowanym z pomiaru (`tools/car_anatomy.py`), a nie rozsianym po kodzie:

```sh
python3 tools/car_anatomy.py --atlases "../GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json \
    --out assets/specs/cars/car_anatomy.json --doc docs-3d/CARS-3D.md
```

Dwa źródła są łączone w `spritescan._reconcile_cabin`: **tabela gry** (`front_window`/`rear_window` — offsety
bocznych szyb, po których gra tłucze szyby) stawia kraniec kabiny, **sztuka** doprecyzowuje szyby, jeśli jej pasmo
leży na tym końcu (tolerancja 3 % długości). Dlaczego to było potrzebne: sztuka myliła się tam, gdzie na dachu coś
jest narysowane — taksówka (szyld dzieli dach na pół: model dostawał dach tylko w tylnej połowie, a „pół dachu" na
poziomej masce), Taxi Xpress (szachownica), busy i vany (całe nadwozie to jedno jasne pudło). Pasmo dosadzone z
tabeli jest oznaczone (`synthetic` w JSON-ie, `glass.windscreen_measured`/`rear_window_measured` w specu), więc
van nie dostaje z tego powodu tylnej szyby.

### Modele aut (`tools/cars.py` + `tools/blender/build_car.py`)

Modele aut powstają z **danych gry + analizy sprite'a**: pomiary z arkusza `car_body` i tabeli `car_info` zapisuje
`tools/cars.py --dump-spec`, a geometrię buduje **Blender** (`tools/blender/build_car.py`) z `car_spec_NNN.json`.

```sh
# 1. tabela aut (raz, dowolny przebieg z TPP)
REG2_3D_CARDBG=cars.json ./reg2            # ...albo $env:REG2_3D_CARDBG="cars.json"; .\reg2.exe
# 2. pomiar bez zapisu: IoU sylwetki modelu (z cars.py) i sprite'a
python3 tools/cars.py --atlases "GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json --out assets/models/cars --check
# 3. spec dla Blendera + build (albo cały zestaw: tools/build_models.py)
python3 tools/cars.py --atlases "GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json --out assets/models/cars \
    --dump-spec assets/specs/cars
blender -b --factory-startup --python tools/blender/build_car.py -- \
    assets/specs/cars/car_spec_002.json assets/models/cars/car_002.glb
```

- **korpus = loft przez stacje sylwetki** (tura 155: **przerzedzone do tego, czego obrys potrzebuje** —
  `simplify_profile()`, Ramer–Douglas–Peucker na (z, pół szerokości) z tolerancją 0,004 komórki ≈ pół piksela
  sprite'a, zostawia 44 % z 25 zmierzonych stacji; `dense_z()` dogęszcza potem **tylko** w zasięgu łuku nadkola, a
  dla brył o krzywym dachu (van/bus) osobno przerzedza profil wysokości `dense_z(top_of=…)`). Razem **−36 %
  trójkątów** na wszystkich modelach (298 801 → 190 467), `plan_iou` z `modelsheet.py` bez zmian co do tysięcznej.
  Tura 162: kolejne **−31 %** (168 260 → 116 288) przez `arc=3`/`dome arc=5`, koła 8-stronne bez huba w
  podkładce i tolerancję profilu 0,0055 — patrz „Geometria aut" wyżej.
  Szerokość stacji to **własna sylwetka sprite'a** (`station_half_widths_px`
  w specu, `tools/cars.py sample_rows`): stacja to **mediana** wierszy sztuki między dwoma sąsiadami, więc model trzyma
  to, co narysował artysta (talia coupe, zwężenie nosa, szerszy tył), a jednorzędowy dither albo nacięcie (wnęka na
  koło, klamka) nie robi wcięcia. Wcześniej szerokość szła z **dopasowanych sekcji** (`sections` w specu:
  `half_start/half_mid/half_end` przycinane między końce), ale to wygładzało realne zmiany szerokości: talia
  Jeffersona (31) robiła się prostym zwężeniem dachu, a skrzynia lawety (58) o 4 % za wąska — po przejściu na sylwetkę
  średnie plan IoU aut 0,937 → **0,941** (najlepsze 0,98, najsłabsze 0,886). Sekcje zostają w specu do czytania sztuki
  (`tools/spritesections.py`, `tools/sprite_study.py`), nie do bryły. „Tuba” ma 0,56 wysokości, sekcję zaokrągloną
  z przewężonym dachem,
- **wysokości i pasma boków** z profilu bocznego (`tools/vehicle_profiles.py`, wyżej) — `sill`, `belt`, `win_top`
  to poziomy w sekcji (`extra_levels`), a materiały jadą z pasm: próg `TRIM`, nadwozie `PAINT`, szyba `GLASS`,
- **kształt `hypercar`** (`BODY_SHAPES[36]`, Schmidt): niska bryła (0,58 szerokości, pas `belt` 0,58) z **całą
  kabiną jako szklany kanion** (`canopy` wymuszone, `cabin_top_scale` 0,52 → kroplowy dach, `tub_top_scale` 0,88),
  plus elementy, których rzut z góry nie pokazuje: przedni splitter z kanardami, dyfuzor z żebrami, dwa wydechy
  (rury) na tyle i dwie płetwy na pokładzie. Wzorzec wziął z renderu referencyjnego (skrypt Gemini: przekroje z garbami nadkoli, kanion jako kropla, splitter/dyfuzor/płetwy) — **nie** bierzemy z niego PBR-owych materiałów
  (auto i tak maluje sprite przez plan UV), subdivision/bevel (eksport idzie po grze, nie po renderze) ani skali
  w metrach.
- **kształt `bubble`** (`BODY_SHAPES[46]`, Stinger, tura 198): kokpit-bąbel na zwykłym nadwoziu — kopuła nad
  przednią szybą (ćwiartka kuli), pół walca nad miejscami i pół stożka schodzący do grzebienia na bagażniku
  (`loft_dome` + `arch_section`, próg ramienia szyby `screen_shoulder` 0,86 bo bąbel jest szkłem po całości).
  Plan z `panels.roof/glass` (`tools/carparts.py`): dach 0,664 szerokości nadwozia (max 0,667), szkło 0,588 —
  kokpit ma 0,66 połowy szerokości od wiersza 55 do 82 i zwęża się do ~0,18 (grzebień ~12 px) na wierszu 88;
  wcześniejsze 0,50 brało jasny błysk w środku dachu (30 px z 60 px) za całą szerokość kokpitu. **Bagażnik i ogon zostają pełnej szerokości** — to nie jest Schmidt, u którego stożek
  (`tail_sink`) zjada całe nadwozie.
- **kabina = osobna bryła** z 11 stacji: skos przedniej szyby (0 → 22 → 50 → 78 → 100 %), dach (35 % i 70 %) i
  skos tylnej szyby. **Kształt nadwozia** (`shape.body` w specu, tabela `BODY_SHAPES` w `tools/vehicle_types.py`):
  `fastback` (A-Type 42, Z-Type 70 — auta z ery Zatona) nie ma płaskiego bagażnika: dach wchodzi w długi spływ do
  tyłu, a tylna szyba jest wstawiona w jego górną część (kabina dostaje 4 dodatkowe stacje schodzące do końca
  nadwozia; szyba = materiał `GLASS` tylko w pasmie `rear_window`, resztę spływu maluje lakier). Tura 179 usunęła
  dodatkowe cofanie krawędzi dachu o 14 %: to skracało dach Z-Type/A-Type o 6–7 wierszy i wydłużało przednią
  szybę na maskę („cała szyba na masce", ciemny łuk na dachu). Geometria bierze teraz pasma `roof`/`windscreen`/
  `rear_window` 1:1 ze zmierzonej sztuki, więc plan UV i szkło spotykają się dokładnie na krawędzi dachu. Nos
  dostaje wysoką wąską chromowaną atrapę i pionowe odbojniki zderzaka. Położenie bierze się ze **zmierzonych pasm** (`glass` w specu): `roof` to płaszczyzna dachu,
  `windscreen`/`rear_window` to skosy, a gdy pasmo w sztuce jest węższe niż 0,75·wysokości kabiny (art
  skraca szybę do 3–4 wierszy), skos dostaje podłogę długości, żeby nie był ścianą. Materiał: **szyba na skosach
  i na bokach** (między słupkami), **dach lakierowany**; słupek A i C to boki skosów, słupek B (auta 4-drzwiowe,
  `doors` + `front_window`/`rear_window` z tabeli jako środki szyb bocznych) w środku; `canopy` = cała kabina szkłem,
- **koła**: opona jako zamknięty pierścień (10 boków) + piasta 0,42·r na zewnętrznej ścianie (poprawione względem
  `cars.py`, gdzie lewe koła miały piastę po wewnętrznej stronie), wnęka na koło (liner 12-boków), promień z wykrytych
  opon w sprite,
- **reflektory** z pikseli delty gry (`lamp_px` w `cars.json`, te same co stożki światła w top-down), tył z blobów
  sprite'a; zderzaki, tablice, atrapa chłodnicy, płetwy, chromowana listwa, listwa progowa, klamki i lusterka,
- materiały nazwane jak w `CarSlot` (`car_paint`, `car_glass`, `car_trim`, `car_chrome`, `car_lamp`,
  `car_lamp_rear`, `car_underbody`, `car_tyre`, `car_rim`) oraz koguty pojazdów specjalnych:
  `car_beacon_red`, `car_beacon_blue`, `car_beacon_amber` (tura 179),
- **UV planu**: wierzchołki z normalną w górę (y > 0,7) dostają UV w prostokącie sztuki sprite'a na jego kanwie —
  renderer próbkuje wtedy własny sprite auta na dachu i masce (plan texture); pozostałe mają UV (-1, -1),
- wspólny test normałych: każda ściana jest odwracana do jawnego wektora „na zewnątrz”, więc winding i normalne
  zgadzają się w każdym modelu (sprawdzone: 0 krawędzi niespójnych w drzewach/krzakach; w autach zostają tylko granice
  otwartych wnęk na koła).

**Kiedy sztuka i tabela się nie zgadzają.** `spritescan._reconcile_cabin` łączy zmierzone pasma z tabelą gry
(offsety szyb bocznych `front_window`/`rear_window`). Domyślnie tabela wygrywa, gdy pasmo z artu nie dotyka jej
offetu (`t0`/`t1`) — co dla większości aut jest bezpieczne, ale na A-Type offeset z tabeli leży **16 wierszy (12 %
długości) przed** przednią szybą, którą rysuje sprite: model miał szybę na masce, a dach na pół auta. Dla aut z
zadeklarowanym kształtem (`body_shape(number)` → `SpriteParts(..., trust_art=True)`) sztuka jest kształtem, a tabela
dopisuje tylko to, czego sprite nie maluje (np. brakujące pasmo tylnej szyby).

**Drzwi podnoszone (`swing = "up"`).** Ramka otwarcia drzwi w grze (`atlas_car_open`, `tools/doors.py`) rysuje panel
albo jako **cienką linię** wystającą z boku (drzwi na zawiasie pionowym — Romero, Bug, Z-Type), albo jako **płaski
prostokąt odsunięty na zewnątrz, z widocznym spodem** (drzwi podnoszone — Schmidt, Furore GT): w rzucie z góry to
prostokąt dłuższy wzdłuż auta niż wystający na boki (`out_h > out_w`, szerokość ≥ 5 px, wypełnienie ≥ 5·`out_h`).
Pomiar zapisuje `lift` w `doors.json`/`door_art`; kto naprawdę podnosi drzwi mówi tabela `DOOR_SWINGS`
(`tools/vehicle_types.py`, 36 = Schmidt) i `cars.py` zapisuje to jako `shape.doors`. `build_car.py` stawia wtedy na
materiałach drzwi `extras.swing = "up"`; renderer (`models3d.cpp` → `mat.mLift`, `models3d_draw.cpp`) rozgałęzia
shader: przy `uDoorLift > 0.5` obraca panel **wokół linii dachu** (oś z przez `(x, y)` = zewnętrzna ścianka i góra
drzwi — `mesh.mMax[1]`), zamiast wokół pionowego zawiasu. `tools/modelsheet.py --doors` robi to samo offline.

**Koguty pojazdów specjalnych (tura 179).** `add_roof_extras` buduje dla `police`/`medicar`/`swat` belkę na dachu:
ciemna podstawa, czerwona i niebieska soczewka (materiały `car_beacon_red`/`car_beacon_blue`) i chromowy
rozdzielacz; `fire` dostaje chromowaną oprawę i kopulastą soczewkę `car_beacon_amber` na przedzie drabiny. Renderer
(`models3d_draw.cpp`) rozpoznaje materiał po nazwie `beacon`: soczewka nie bierze lakieru ze sprite'a, tylko własny
kolor, na przemian świeci (czerwona/niebieska faza `sin` z offsetem z pozycji auta; bursztyn wolnym pulsem) i
ciemnieje w fazie „off" (`0,14 + 0,86·glow`), żeby błysk był widoczny, nie tylko jaśniejszy. Emisja idzie przez
`uGlow` z `uGlowColour` (wcześniej stały pomarańcz telefonu).

**Logo gangu na dachu zamiast lewitującego sprite'a (tura 179).** Gra trzyma ikonę gangu jako obiekt przyczepiony
na stałe do sprite'a auta (`Car::AttachGangIcon`, obiekty 287–293). W TPP `HideSprite` rysował go jako billboard w
środku auta, więc „lewitował" nad dachem. Teraz `HideSprite` znajduje właściciela w `gCar_BC_Pool` (po
`mAttachments`), liczy górę modelu, i rysuje ikonę jako poziomy dekal (`PortModels3DDraw::AddRoofSprite`) tuż nad
dachem, z kątem auta i rozmiarem ograniczonym do planu auta (ikona nie wystaje poza boki). Dekal dziedziczy piksele
i alfę sprite'a z gry; nie rzuca cienia.

**Koła z szprychami (wszystkie auta).** Piasta to pierścień felgi + 5 szprych + środek (`wheel()` w `build_car.py`)
zamiast płaskiego dysku: dysk z namalowanym sprite'em czytał się jak naklejka przy każdym widoku innym niż z góry.
Koszt: 4 ściany na koło (~250 trójkątów na auto).

Każdy wpis `car_info` ma model: **79 aut** (auta 9/15/20/43 nie mają sprite'a, więc nie mają i modelu — nie ma ich
też w `index.json`).

Zmierzone: 79 aut Blenderem, IoU sylwetki w rzucie z góry **min 0,871, średnia 0,939** (tyle samo, co `cars.py
--check`: 0,870 / 0,940), 1376–1480 trójkątów, 0 zdegenerowanych, 9 materiałów, UV planu we wszystkich.
`blender/build_car.py` używa `car_spec_NNN.json` (pole `canvas_px` i `art_rect` dopisane do `--dump-spec`).

### Modele peds, drzew i krzaków (Blender)

- `tools/blender/build_ped.py` — body 1:1 z `peds.py` (lofty tułowia i kończyn, głowa, ręce, stopy), **armatura**
  z 22 kośćmi (`ped_spec.json`: rest pose + rodzice) i skin w GLB; kości pionowe z roll 0, więc lokalna oś X jest
  osią lewo-prawo, której oczekuje `JointAnim`. `modelsheet`: 2116 tri (było 2156, usunięte 40 zdegenerowanych
  trójkątów na biegunach sfer barków), 0 zdegenerowanych, rozmiar identyczny, 6 materiałów (w tym `ped_eye`
  0.84/0.84/0.80), skin 22 joints + `JOINTS_0`/`WEIGHTS_0` w 6 prymitywach. W grze ten sam wygląd i chód.
- `tools/blender/build_tree.py` — `tree_0` (liściaste), `tree_1` (iglaste), `tree_2` (palma), `bush_0`, `bush_1`;
  drzewa bez zmian (0 zdegenerowanych, 0 niespójnych krawędzi). **Krzaki (tura 163)** przepisane: `bush_0`
  (sprite `bush_11`) to niski krzak ~0,34×0,30 komórki z widocznymi pniakami i 6 kępami liści, `bush_1`
  (`moving_bush_123`) ~0,38×0,44 z pniem i gałęziami; dolne wierzchołki na ziemi (`y = -0,002`), więc nie lewitują
  (stare modele były 2× za szerokie i bez podstawy). Odpowiednio 353 i 370 tri. Obiekty są podstawiane w
  `frame3d.cpp` (`HideSprite` → `PortModels3D::FindBush(0/1)`).
- latarni jako modeli nie ma: słupek lampy to sprite gry (rysowany w 3D jako billboard), a światło daje lista
  świateł gry (`port_FrameLights`, patrz „Światło idzie z gry”).

**Co jest zainstalowane:** zestaw zbudowany w Blenderze (83 auta, 3 peds, 3 drzewa, 2 krzaki, budka) w
`assets/models/{cars,peds,objects,vegetation}/`; `assets/models/cars/index.json` mapuje numery aut na pliki,
`assets/models/peds/ped_index.json` — pedsy.

**Wysokość peds (tura 148)**: skala modelu to `PedReferenceHeight(type)/(0.422·0,70)`, gdzie referencja to **moda**
wysokości klatek typu z tabeli `sprite_index` (dla `ped_3` = 0,250 komórki = stojąca klatka); wcześniej skala
szła z kształtu **klatki rysowanej w danej chwili** (0,16–0,34 → skala 0,54–1,15) i była cache'owana na sesję, więc
postać zmieniała rozmiar między uruchomieniami. Wszyscy piesi mają typ `ped_3` → ta sama wysokość; `kPlayerScale`
= 1,0 (gracz nie jest mniejszy od NPC); strażnik: log `[render3d] ped scale off` gdy ciało wypadnie poza 0,30–0,45
komórki.

**Fryzury peds (tura 147, rozszerzone w turze 151)**: model niesie 9 stylów, po jednym materiale `ped_hair_0..8` —
0 krótka, 1 długa, 2 czapka, 3 buzz cut, 4 afro, 5 kucyk, 6 irokez, 7 czapka robiona (watch cap), 8 grzywka/mop.
Renderer rysuje tylko ten, który instancja dostała (`mHair`, `frame3d.cpp` hashuje go z adresu sprite'a,
`REG2_3D_PLAYERHAIR=<0..8>` dla gracza). Kolory slotów peds są **stonowane** względem
palety sprite'a (ciągnięcie do luminancji: shirt/pants/sleeve 0,42, shoes 0,50, skin 0,82, hair 0,90, ×0,94
jasności; `REG2_3D_PEDMUTE=<0..1>`, 1 = paleta bez zmian) — patrz `models3d_draw.cpp`. Gdy sprite pedsa nie ma
w palecie żadnego koloru skóry (siwe, wyprane sprite'y), `SamplePedColours` daje stały cielisty **0,65 / 0,44 /
0,31** (tura 204) — wcześniej zostawał szary fallback i twarz była szara.

**Twarz i ubranie peds (tura 151)**: czaszka to stos przekrojów eliptycznych (`head_shell`, wąska z przodu, głęboka
przód-tył), na niej: gałka oka z tęczówką i źrenicą pod powieką, brew, nos jako loft od nasady do nozdrzy, wargi z
ciemną linią ust, uszy. Materiały, których paleta sprite'a nie ma, są **odcieniami** slotów, które ma (renderer
wylicza je w `models3d_draw.cpp`, więc idą za tym konkretnym pedsem): `ped_lip` = skóra przyciemniona i w stronę
czerwieni, `ped_iris` = kolor włosów, `ped_sole` = but ściemniony ×0,45, `ped_buckle` = mosiądz (stały). Ubranie:
kołnierzyk (łuk `hood()` otwarty z przodu) z dwoma końcami, plisa z czterema guzikami, klamra pasa, mankiety
rękawów, zawinięte nogawki, podeszwy. Włosy to `hood()` po przekroju czaszki (`hair_ring(y, k)` = `skull_at(y)` × k):
`t0` na pierścień to linia włosów, a domyślne `t1 = 2π − t0` (linia symetryczna; stałe `t1 = 5,38` zostawiało włosy
otwarte z jednej strony).

**Trzy kształty twarzy (tura 152)**: model niesie trzy głowy różniące się **żuchwą, brodą, nosem i ustami** —
`ped_skin_f0..2` + `ped_lip_f0..2` (0 podstawa, 1 kwadratowa szczęka/płaski podbródek/szerszy i krótszy nos, 2 długa
wąska twarz/dłuższy podbródek/dłuższy węższy nos). Czaszka od linii włosów (`-0,012`) w górę jest **wspólna** we
wszystkich trzech, więc 9 fryzur i 4 brody pasują do każdej: `hair_ring()` bierze `skull_at_widest(y)` (najszerszy
z trzech), żeby włosy nie wchodziły w kwadratową szczękę. Oczy, brwi i uszy też są wspólne. Renderer: `FaceShape()`
czyta sufiks `_f<N>` i pomija kształty, których instancja nie nosi (`mFace`; `frame3d.cpp` bierze `(hash >> 21) % 3`,
gracz domyślnie 0, `REG2_3D_PLAYERFACE=<0..2>`). Kolor skóry i warg idzie ze slotów pedsa jak dotąd (`ped_skin` /
`ped_lip` w nazwie).

**Brody peds (tura 151)**: cztery warianty zarostu, po jednym materiale `ped_beard_0..3` (0 golenie, 1 wąs, 2 bródka,
3 pełna broda), ukrywane tak samo jak fryzury (`mBeard`; `frame3d.cpp` bierze ten sam hash adresu sprite'a głębiej —
5 z 8 pedsów jest bez zarostu, `REG2_3D_PLAYERBEARD=<0..3>` dla gracza). Kolor to włosy tego pedsa
(`ped_beard` w `models3d_draw.cpp` = slot `ped_hair` × 0,92).

### Przeglądarka i analiza modeli (`tools/modelsheet.py`)

Modele ogląda się **poza grą**: rasteryzator na numpy rysuje 12 widoków (8 obrotów + góra/dół/przód/bok) do arkusza,
a `report.json` zbiera pomiary. Szybsze i powtarzalne niż zrzuty z gry, działa też bez danych GTA2.

```sh
python3 tools/modelsheet.py --models "GTA2 DATA/addons/models" --out dumped/model-views/rnc2 \
    --cars assets/specs/cars/cars.json --atlases "GTA2 DATA/addons/atlases"       # --only 0,30,car_060
```

Co liczy: trójkąty/wierzchołki, wymiary w komórkach, udział materiałów, trójkąty zdegenerowane, **krawędzie użyte
raz** (dziury w siatce) i >2 razy, **odwrócone uzwojenie** względem normalnych (niewidoczne bez backface cullingu,
ale psuje cienie), UV rozłożone czy nie, a dla aut — **IoU sylwetki w rzucie z góry** względem sprite'a.
Wyjście: `views_<model>.png` (arkusz na model), `sheet_all.png` (po jednym widoku każdego modelu), `report.json`.

Z `--cars`/`--atlases` powstaje też **`views_<model>_tex.png`: te same 12 widoków z teksturą z gry nałożoną na
model** — tą samą projekcją planu, którą robi renderer (`models3d_draw.cpp`: `PlanUv`/`PlanRimUv`; w narzędziu
`SpritePainter`): góra czyta sprite jako plan (x w poprzek, z wzdłuż), boki — skrajne kolumny sprite'a, przód i tył —
pierwszy i ostatni rząd. Kształt ocenia się więc z własną sztuką na nim, bez uruchamiania gry (pasek boczny w
rendererze jest tu przybliżony samymi kolumnami/rzędami sprite'a — do oceny sylwetki i tego, gdzie lądują okna i
lampy, nie po to, by być drugą implementacją renderera).

Dwa przełączniki do oceny aut bez gry:
- `--plan` — `plan_<model>.png`: sylwetka modelu w rzucie z góry nałożona na sztukę sprite'a (zielone = pokrywa się,
  czerwone = tylko model, niebieskie = tylko sprite). Obrys robi się **najpierw z tej maski**, dopiero potem
  wysokości; czerwone/niebieskie pasma od razu mówią, gdzie ciało jest za wąskie/za długie albo ma zły kształt.
- `--doors` — `views_<model>_doors.png`: drzwi obrócone tak, jak obraca je renderer (`open_doors()`: zawias to
  zewnętrzna ścianka panelu, `z` z `extras.hinge`, obrót `otwarcie × strona × 1,30 rad`, slot po stronie auta), więc
  widać, czy szyba drzwi (`car_glass_door_<n>`) jedzie razem z lakierem (`car_paint_door_<n>`) i czy skrzydła nie
  wchodzą w nadwozie. W `report.json`: `door_materials`, `door_glass_materials`, `doors_opened` (zawias każdego
  skrzydła).
- `--hide <nazwa,...>` — zostawia w widokach tylko materiały bez podanych fragmentów nazw (ped ma 9 fryzur
  `ped_hair_0..8`, więc `--hide ped_hair_1,ped_hair_2,...` pokazuje jedną).

Sylwetka do porównania (`sprite_art`): bbox po alfie **≥ 128** — gra uznaje < 0x80 za przezroczyste (`SpritePixel`),
a sprite ma wokół auta własny miękki cień (alfa 2..54, RGB 0). Ten sam próg jest w `tools/atlas.py art_box`, z którego
`cars.py` liczy `art_px`/`cells_per_px`, więc model i `uPlanRect` renderera dzielą jedną ramkę. **Oś z**: sztuka ma
pierwszy rząd = tył auta, model ma przód w −z (renderer: `v = 0.5 − z/length`), więc `plan_overlay` rysuje z od dołu
— bez tego porównanie było lustrzane wzdłuż auta i talia vana „była z tyłu".

### Testy bez okna i zrzuty z gry

Gra potrafi zrobić **własny zrzut klatki** — nie trzeba robić print-screena pulpitu:

```powershell
$env:REG2_3D_TPP="1"; $env:REG2_3D_HIDDEN="1"; $env:REG2_3D_MAXFRAMES="240"
$env:REG2_3D_FULLSHOT="D:\zrzuty\tpp.png"; $env:REG2_3D_FULLSHOT_FRAME="120"
$env:SDL_AUDIODRIVER="dummy"; $env:GTA2_NO_MESSAGEBOX="1"
.\reg2.exe
```

Zrzut czytany jest z **własnego celu renderera** (`mFbo`, `mTargetW×mTargetH`) tuż po `EndScene`, czyli zawiera
dokładnie to, co gra złożyła: światło 3D, niebo i HUD. Ścieżka z `.png` jest zapisywana od razu jako PNG (zlib),
inna — w formacie `RGBA` dla `tools/rgba_to_png.py`. `REG2_3D_HIDDEN` zostawia okno ukryte, więc przebieg nie
wymaga ekranu ani kliknięcia.


Log `reG2-3d.log` podaje **klawisze, których gra naprawdę słucha**:

```
[render3d] drive keys: forward 0xC8 back 0xD0 left 0xCB right 0xCD   (DIK_UP/DOWN/LEFT/RIGHT)
[render3d] drive alt keys: forward 0x11 back 0x1F left 0x1E right 0x20   (W/S/A/D)
```

Jeśli `left`/`right` są zamienione, popraw `gta2_registry.ini`, sekcja
`[HKLM\SOFTWARE\DMA Design Ltd\GTA2\Control]`. Zamiana sterowania w widoku 3D (`port_SteerDik`/`SteerControl`)
została usunięta: istniała tylko dlatego, że kamera 3D budowała wektor `right` odwrotnie i obraz był lustrzany
(patrz `BuildCamera`).
| `REG2_3D_NORIM=1` | bez pasma krawędzi (rim) na bokach aut — boki próbkowane z planu, do porównania |
| `REG2_3D_TESTCAR=<numer>` | z `REG2_3D_TESTMODEL=1`: trzyma przed kamerą model **auta o tym numerze** (indeks `TESTMODEL` to kolejność `readdir`, nie numer auta) |
| `REG2_3D_TESTDIST=<komórki>` | z `REG2_3D_TESTMODEL`: jak daleko przed kamerą stoi model testowy (domyślnie 1,6) |
| `REG2_3D_TESTDAMAGE=<0..1>` | z `REG2_3D_TESTMODEL=<car>`: wgniecenia, sadza i pęknięta szyba na modelu testowym |
| `REG2_3D_TESTMODEL=<n>` | trzyma jeden model (indeks z `addons/models/index.json`) 1,6 komórki przed kamerą — sprawdzanie pojedynczego pliku |
| `REG2_3D_TESTSKIN=<i>` | z `REG2_3D_TESTMODEL=<car>`: podaje modelowi sprite o indeksie `i` (`car_2`, paleta 2) — model oceniany razem z własną teksturą, bez szukania auta w mieście |
| `REG2_3D_SPRITEBANDS=1` | wypisuje rozmiar sprite'a i zmierzone pasma krawędzi (`rim N cols, end rear/front`) — skąd shader bierze wysokość pasma na burcie |
| `REG2_3D_PEDSYNC=1` | loguje numerki, z których rysuje się model pieszego (pozycja, `mRotation` w stopniach i jako `sin/cos`, skala, faza i amplituda chodu) — porównanie z tym, co rysuje top-down |
| `REG2_3D_TESTWALK=<faza>` | z `REG2_3D_TESTMODEL=<ped>`: trzyma model w zadanej fazie chodu (pełna amplituda) — podgląd cyklu |
| `REG2_3D_TESTPED=<remap>` | z `REG2_3D_TESTMODEL=<ped>`: ubiera model w kolory pieszego o tym remapie (`ped_remaps_4`, ramka 0) — próbkowane tym samym kodem, co piesi w grze |
| `REG2_3D_TESTJUMP=<0..1>` | z `REG2_3D_TESTMODEL=<ped>`: trzyma model w pozie skoku (0 — stopy na ziemi, 1 — lądowanie) |
| `REG2_3D_TESTVAULT=1` | z `REG2_3D_TESTJUMP`: skok przez pojazd (nogi w bok, ręka na masce) zamiast zwykłego |
| `REG2_3D_TESTWEAPON=<0\|1\|2\|3>` | z `REG2_3D_TESTMODEL=<ped>`: poza z bronią — `1` pistolet (jedna ręka), `2` dwuręczna (SMG, strzelba, rakieta, miotacz), `3` rzucana (molotow/granat) |
| `REG2_3D_TESTATTACK=1` | z `REG2_3D_TESTWEAPON`: ręce wyciągnięte do strzału (to, co gra robi w `bAttacking`) |
| `REG2_3D_TESTPUNCH=<0..1>` | z `REG2_3D_TESTMODEL=<ped>`: postęp klatek ciosu/rzutu (`Punching_4`), `-1` = bez ciosu |
| `REG2_3D_TESTRECOIL=<0..1>` | z `REG2_3D_TESTWEAPON`: odrzut strzału (wygina łokcie i cofa bark) |
| `REG2_3D_FADEDIST=<komórki>` | szerokość pasma zanikania modeli na krawędzi zasięgu gry (domyślnie 1,6) |
| `REG2_3D_TESTDOORS=<0..1>` | z `REG2_3D_TESTCAR`: uchyla drzwi modelu testowego o ten ułamek (0 — zamknięte, 1 — otwarte na całość) |
| `REG2_3D_TESTDOORIDX=<0..3>` | z `REG2_3D_TESTDOORS`: otwiera tylko te jedne drzwi (podgląd jednego skrzydła) |
| `REG2_3D_TESTHAIR=<0..8>` | z `REG2_3D_TESTMODEL=<ped>`: która fryzura modelu (0 krótka, 1 długa, 2 czapka, 3 buzz cut, 4 afro, 5 kucyk, 6 irokez, 7 watch cap, 8 grzywka) |
| `REG2_3D_PLAYERHAIR=<0..8>` | fryzura gracza (domyślnie 0; piesi losują z 9 córek adresu sprite'a) |
| `REG2_3D_PLAYERBEARD=<0..3>` | zarost gracza (domyślnie 0 = golenie; piesi: 5/8 bez zarostu, reszta wąs/bródka/broda) |
| `REG2_3D_PLAYERFACE=<0..2>` | kształt twarzy gracza (0 podstawa, 1 kwadratowa szczęka, 2 długa wąska; piesi losują z trzech) |
| `REG2_3D_PEDMUTE=<0..1>` | nasycenie kolorów peds: domyślnie wg slotu (0,42-0,90), `1` = paleta sprite'a bez zmian, `0` = szarość |
| `REG2_3D_SOUNDDBG=1` | log `[sound3d]` co 60 klatek: słuchacz = kamera TPP (rel, wysokość, fwd, up) i stan opcji 3D sound |
| `REG2_3D_PEDSCALEDBG=1` | log `[pedscale]`: wysokość referencyjna każdego typu sprite'ów i wysokości klatek 0..39 (skąd bierze się skala peds) |
| `REG2_3D_TILESHOT=<kafel,...>` | zrzut sztuki kafli do PPM (`tile_NNN.ppm` w katalogu danych) — „czemu ten kafel tak wygląda" z obrazka, nie ze zrzutu |
| `REG2_3D_API=<port>` | gniazdo poleceń na 127.0.0.1:<port> — skrypt steruje działającą grą: teleport, kamera, widok, zrzut. Pełny opis komend i klient w Pythonie: [TEST-API.md](./TEST-API.md) |
| `REG2_3D_GROUNDDBG=x0,y0,x1,y1` | dla każdej komórki: najwyższy blok, wysokość gruntu z gry (`FindGroundZForCoord`) i wpis tabeli slope'ów tego bloku — „czy ta ściana nie stoi czasem pod rampą" rozstrzygnięte liczbami |
| `REG2_3D_WALLDBG=x0,y0,x1,y1` | dla każdej ściany patch-ki: słowo, kafel, tryb, slope, `captured`/`covered`/`after-before` — czy gra ją narysowała i czy bake ją dodaje |
| `REG2_3D_NOLAMPSHADOW=1` | bez przebiegu cienia lampy (zostaje tylko cień słońca) |
| `REG2_3D_LAMPSHADOWVIEW=<1\|2>` | podgląd: `1` — suma członów cienia wszystkich slotów lamp (0 cień, 1 światło), `2` — głębia slotu 0 |
| `REG2_3D_LAMPSHADOWDBG=1` | wypisuje aktywne sloty cienia lamp (pozycja, zasięg, wiązka), gdy wybór się zmieni i co sekundę |
| `REG2_3D_LAMPSHADOWSHOT=<plik.pgm>` | zapisuje mapę głębi slotu 0 lampy |
| `REG2_3D_NOLAMPVIEWCULL=1` | A/B: bez pomijania slotów lampy spoza widoku kamery |
| `REG2_3D_NOLAMPSHADOWCACHE=1` | A/B: bez cache tile'a cienia lampy (każdy aktywny slot rysowany co klatkę) |
| `REG2_3D_LAMPVIEWDBG=1` | log `[lampview] slots drawn N skipped M` co 60 klatek: ile slotów lampy narysowano w klatce |
| `REG2_3D_SHADELO=<0..1>` | podłoga kształtu słońca: cień i ściana odwrócona od słońca (domyślnie **0,50** w dzień, 0,82 w nocy — tura 147 podniosła cień z 0,70); `1.0` = brak kształtu (płaskie światło jak w top-downie) |
| `REG2_3D_SUNZ=<0..1>` | najniższa wysokość słońca (sin elewacji), domyślnie **0,78** (tura 156; wcześniej 0,35 — przy niskim słońcu cała ulica leżała w cieniu i w top-downie nie było widać żadnego cienia); przy 0,10 (stare) o 18:00 cała ulica leżała w cieniu budynków |
| `REG2_3D_LIGHTDBG=1` | wypisuje co sekundę, co naprawdę dostaje shader 3D: kierunek i barwa słońca, ambiens, `shadeLo`, niebo, pogoda |
| `REG2_3D_SHADOWEXTENT=<komórki>` | zasięg cienia słońca: pudełko ±N komórek wokół postaci (domyślnie 280); głębia wzdłuż słońca rośnie z nim (±(N+20)) — jedno pokrętło „jak daleko sięga cień". W 3D przy N > 96 (domyślnie) włącza się dodatkowo bliska kaskada ±48 komórek (patrz wyżej); przy mniejszym N bliskiej kaskady nie ma |
| `REG2_3D_ARROW_RANGE=<komórki>` | w widoku 3D: jak blisko celu musi być postać, żeby strzałka celu się pokazała (domyślnie 30); dalej strzałki nie ma wcale |
| `REG2_3D_ARROWDBG=1` | wypisuje stan strzałki celu przy każdej zmianie: „7.8 cells away, shown at …", „36.8 cells off … hidden", „behind the camera: hidden", „off the screen …" |
| `REG2_3D_WAYPOINT=x,y` | stawia waypoint (ten z MAPY) w tym miejscu — sprawdzanie strzałki celu bez klikania po mapie (w 3D strzałka stoi wtedy na waypoincie, a nie na pierścieniu wokół postaci) |
| `REG2_3D_WALKTEST=1` | trzyma DIK_UP (od klatki 10) i DIK_LEFT (od 60) i wypisuje co 10 klatek `yaw`/`body`/`diff`/`pos` — czy `yaw` stoi, a ciało idzie za kamerą (A/D = strafe) |
| `REG2_3D_STRAFETEST=1` | trzyma tylko DIK_LEFT (10–70), potem tylko DIK_DOWN (70–130) i loguje `[strafe]` co 10 klatek `yaw`/`body`/`pos` — A side-step, S backpedal, bez obrotu widoku |
| `REG2_3D_GIVEWEAPON=<typ>` | przyrząd: od 2. klatki daje graczowi broń typu z `weapon_type` (0 pistolet, 1 SMG, 4 molotow, 5 granat, 8 miotacz ognia…) z amunicją i wybiera ją |
| `REG2_3D_FIRETEST=<on>:<off>` | przyrząd: trzyma atak (DIK_LCONTROL) od klatki `on` do `off` (dla molotowa/granatu puszczenie rzuca) |
| `REG2_3D_JUMPTEST=<on>:<off>` | przyrząd: wciska skok (DIK_SPACE) od klatki `on` do `off` |
| `REG2_3D_WPNTEST=1` | log `[wpntest]` co 2 klatki: broń, `attack`, stan/animacja/klatka postaci, `reload`, `throwCharge`, `top`/`col`/`jumpover`, liczba instancji |
| `REG2_3D_FADEDBG=1` | wypisuje co 40 ciał zakres odległości instancji (`0.8 .. 10.3 cells`) — skąd wzięta krawędź zanikania |
| `REG2_3D_SUNDBG=1` | wypisuje cały cykl doby (0–23.5 co 0.5 h): kierunek słońca, kolor, ambiens i wagę dnia — sprawdzanie ciągłości krzywej |
| `REG2_3D_GAITDBG=1` | zlicza pieszych idących i stojących w próbce rysowań (faza, swing, dt) — sprawdzanie cyklu chodu |
| `REG2_3D_ENTERTEST=1` | stuka ENTER co sekundę i loguje `inCar` — próba wsiadania w biegu bezklawiszowym |
| `REG2_3D_MAPLIGHTS=1` | wypisuje tabelę świateł mapy (`mpLightData`) — liczbę wpisów, histogram wysokości nad gruntem i pierwsze wpisy |
| `REG2_3D_OBJDBG=1` | wypisuje każdy rodzaj sprite'a obiektu rysowanego w widoku 3D (typ, indeks, rozmiar w komórkach, pozycja) |
| `REG2_3D_LAMPDBG=1` | wypisuje światła klatki (pozycja, kolor, zasięg, sufit, promień) — to lista gry z `port_FrameLights`, więc od razu widać, co świeci w obu widokach |
| `REG2_3D_NOPLANTEX=1` | wyłącza teksturę ze sprite'a na górnych powierzchniach aut (powrót do malowania samymi kolorami materiałów) |
| `REG2_3D_NOMODELS=1`, `REG2_3D_MODELDBG=1` | świat bez modeli; zrzut instancji/uniformów/błędów GL modeli |

Diagnostyka TPP idzie też do pliku `reG2-3d.log` w katalogu danych (obok `reG2.log`): linia `view:` mówi, czy
widok się włączył i czy świat/kompozycja/model są gotowe (`models N, world 0/1, pass 0/1`).

Znane braki w TPP: brak wody, cieni pod modelami i modeli obiektów/pickupów. HUD (paski, minimapa, zegar, kasa,
napisy, pauza) rysuje się **nad** warstwą 3D — przebieg 3D komponuje się do klatki gry w `Hud::DrawGui`, przed HUD-em.

## Mysz i kamera TPP

Opcja **3D VIEW** w menu GAME (domyślnie ON, rejestr `port_view_3d`) ustawia start w widoku TPP/3D; `V` przełącza
tryb w grze i zapisuje wybór do rejestru (menu idzie za nim). W TPP ruch myszy obraca kamerę, a postać obraca się do **kierunku widoku**
(`PortFrame3D::CameraYaw()` = `sYaw`, bez jakiegokolwiek odsunięcia), więc celownik i widok się nie
rozjeżdżają. Klawisze ruchu są w układzie kamery: **W** = do przodu, **S** = do tyłu, **A/D** = krok w bok
(strafe), a nie obrót — ciało trzyma zwrot kamery, także w skoku. Do testów bez myszy:
`REG2_3D_YAW=<rad>`, `REG2_3D_PITCH=<rad>`, `REG2_3D_CAMDIST=<komórki>`.

Kadr jest jak w GTA III: **0,63 komórki** za plecami, pitch −0,06 rad, punkt patrzenia 0,37 komórki nad stopami
(pierś). Wcześniejsze 11 i 6 komórek to był widok z lotu ptaka, nie TPP — przy skali mapy (1 komórka ≈ 5 m)
6 komórek to ~33 m za postacią.

Kamera w pojeździe jedzie za autem (`kChaseFollow`): gra prowadzi samochód, a widok dogania jego kierunek, więc
prowadzenie nie jest już na oślep. Myszą można się rozejrzeć, a widok sam wraca za auto.

Celownik i sterowanie:

- w TPP **celownik jest zawsze na środku ekranu** (`DrawReticle` bierze `mScreenPxCenterX/Y`), a mysz obraca
  **kamerą i postacią**: `Aim()` w trybie 3D ustawia cel na kierunek kamery (`PortFrame3D::CameraYaw()`), więc
  gra sama obraca bohatera w swoją stronę — strzały idą tam, gdzie patrzy krzyżyk;
- klawisze ruchu są w TPP czytane w układzie **kamery** (W = tam, gdzie patrzy kamera, S = do tyłu, A/D = strafe),
  a nie ekranu; ciało w TPP zawsze obraca się do `CameraYaw()` — `A`/`D` nie obracają postaci ani kamery
  (`twin_stick.cpp`: cel obrotu to zwrot kamery, nie kierunek ruchu; `frame3d.cpp` nie obraca już `sYaw` za
  kierunkiem marszu);
- w top-down **celownik zawsze idzie za myszą** (albo prawym drążkiem), a gdy dodatkowo trzyma się klawisz ruchu,
  obok pojawia się **mniejszy znacznik kierunku marszu** (2 komórki przed postacią). Czy mysz jest w użyciu, decyduje
  **numer klatki ostatniego ruchu myszy** (`port_MouseMovedFrame`), a nie pozycja kursora — ta bywa kwantowana przez
  grę i wtedy „stała" blokowała celownik. Postać w top-down obraca się do kierunku marszu tylko wtedy, gdy mysz stoi.

Kamera **nie wchodzi w ściany ani pod podłogę i nigdy nie chowa postaci** — to zwykły, prosty „spring arm"
(tura 163; wcześniejszy obrót boomu ±2,8 rad i podnoszenie kąta wyglądały jak szaleństwo kamery i zostały
usunięte). `BuildCamera` liczy `distance = Clearance(focus, fwd, wanted)` w **żadanym** kierunku myszy (zero
obracania yawu) i stawia oko na tej skróconej odległości — kamera po prostu **przybliża się do postaci**, gdy za
nią jest ściana lub przeszkoda. Gdy odległość spadnie poniżej `kCameraReadableDistance = 0,25` komórki (postać
wypełniłaby ekran), `BuildCamera` podnosi **tylko pitch** (ten sam yaw, krok 0,04 rad do 1,55 rad, nie niżej niż
−π/2), aż `Clearance()` zmieści ≥ 0,25, i zostaje przy pierwszym takim kącie; jeśli żaden nie mieści, używa
bazowego boomu. Dzięki temu widok przy ścianie to zbliżenie lub lekkie spojrzenie z góry, a nie skoki na boki.

`Clearance()` idzie od punktu patrzenia wzdłuż boomu krokiem `kCameraStep = 0,03` komórki i sprawdza elipsoidę
oka o stałych promieniach: `kCameraWallRadius = 0,06` w poziomie i `kCameraVerticalRadius = 0,08` w pionie
(margin oka musi być mały, bo gracz potrafi stać kilka centymetrów od ściany). Near plane to **0,05** komórki
(`pass3d.cpp` `uNearFar = 0,05..220`), a `ProjectWorld` w `shader_common.cpp` liczy prawdziwe `w = view.z` bez
obcinania do near — wcześniej geometry za okiem dostawała dodatnie `w` i rozmazywała się po ekranie, gdy kamera
przybliżyła się do ściany (to był główny powód „wariowania" przy ścianach). Bloki: lid (`mLid & 0x3FF`) to pełny sześcian; **bloki częściowe** (`IS_PARTIAL_BLOCK`, 0xD4–0xF4) mają
swoje wąskie pudełko (3/8 lub 5/8 komórki — wcześniej pełna komórka blokowała kamerę wszędzie, gdy postać stała w
takim pasie); **gradientowe rampy** są bryłą tylko poniżej swojej powierzchni (`GradientHeight`, ten sam wzór co
`UpdateZFromSlopeAtCoord`) — i właśnie dlatego nie wolno ich sprawdzać pudełkiem komórki: blok rampy ma kafelek
lid, więc stary test „lid = sześcian" blokował kamerę już w punkcie patrzenia (oko 0,37 nad powierzchnią rampy
siedzi pod górną krawędzią komórki) i `Clearance()` spadało do 0,02 na każdej rampie. Teraz gradientowa rampa
jest wyłączona z testu sześcianu, a jej bryłę opisuje wyłącznie `GradientHeight`; ściany diagonalne (0xB4–0xD0)
to odcinek.

Na rampie boom przechyla się razem z nią: `RampGradientAt()` liczy z gradientu bloku pod stopami nachylenie
gruntu w `+x`/`+y`, `BuildCamera` dodaje do pitchu `atan(gradX·sin(yaw) + gradY·cos(yaw))` (smoothing 0,28 przy
narastaniu, 0,12 przy powrocie — tura 184), więc oko zostaje 0,37 nad powierzchnią przez całą długość boomu.
**Tura 184**: wysokość oka jest wygładzana osobno (`sEyeZSmooth`: 0,42 w górę, 0,16 w dół), więc krawężnik,
podjazd czy zjazd nie przeskakuje kamerą w jednej klatce; odległość po skróceniu przez kolizję wraca z
wygładzeniem 0,16/klatkę (skrócenie nadal natychmiastowe, żeby oko nie weszło w ścianę). Bez tego
zjazd z rampy 45° wbijał poziomy boom w grunt pół komórki za autem i kamera przybliżała się do 0,02 (środek
auta). Nachylenie dotyczy dowolnej gradientowej rampy (także 7° podjazdów), na płaskim gruncie pozostaje
`YAW`/`PITCH` z myszy. Ściany to słowa `mLeft/mRight/mTop/mBottom`
z bitem `block_face::wall` **bez** `flat` — dokładnie ten sam warunek, którym `world3d_bake.cpp` buduje ściany
(`wordWall`), także na blokach z `mLid == 0` i z indeksem kafla 0; słowa bez bitu `wall` lub z `flat` nie są
powierzchniami w tym rendererze i nie mogą blokować kamery (test `word != 0` przestawiał kamerę w puste komórki).
Dolny limit oka to `feet + 0,06`. `REG2_3D_CAMDBG=1` loguje `[camdbg] distance/wanted/eye/focus` co 15 klatek.
`REG2_3D_NOCAMCOLLIDE=1` wyłącza całą kolizję kamery i podnoszenie pitchu (żądany `YAW`/`PITCH`/`CAMDIST` wprost;
tylko do A/B przy debugowaniu). Podłogą jest
poziom stóp postaci — **nie** `FindGroundZForCoord`, bo to zapytanie zwraca dach budynku, w którym stoi kamera,
i wyrzucało widok na dach (Z 7,35 zamiast 2,9).

Karty sprite'ów świata (plakaty, latarnie, znaki) nie mają kolizji własnej — kamera TPP mogła w nie wejść i karta
zasłaniała ekran/postac; `models3d_draw.cpp` pomija w przebiegu koloru billboardy, których kula o promieniu
`0,5·√(w²+h²)+0,25` komórki dotyka oka (przebieg cieni nadal je rysuje, więc cień nie mruga).

## Co jest robione

| obszar | plik | stan |
| --- | --- | --- |
| loader `.glb` + culling (AABB + normalne) | `port/renderer/models3d.cpp/.hpp` | zrobione (94 modele, 382 675 tri — w tym auto 145 860 po turze 185, budka 1104 po turze 174 i sygnalizacja 336 + 120 po turze 240) |
| tekstury sprite'ów jako GL (mipmapy, anizotropia) | `port/renderer/tex_rgba.cpp/.hpp` | zrobione (`.rgba` z atlasu) |
| rysowanie siatek, kompozycja pod HUD | `port/renderer/pass3d.cpp`, `port/renderer/world3d.cpp` | zrobione |
| mapa z klocków — geometria z `MapRenderer` | `port/src/world3d_bake.cpp` + `renderer/world3d.cpp` | zrobione (261 627 trójkąty, 784 959 wierzchołków, 889 kafli) |
| woda | `port/renderer/scene_shader.cpp` (`SceneWater`, `WaterSpecularMap`) + oba przebiegi | zrobione (izotropowe kłębki fal z mapy szumu, Fresnel + odbicie nieba; w 3D planarny mirror świata na jednostce 9; tylko tryb nowoczesny) |
| kamera zza pleców + obrót postaci do celownika | `port/src/frame3d.cpp` | zrobione (kadr GTA III, kolizja ze ścianami i podłogą, mysz, `V`, `REG2_3D_NOMOUSE` do testów) |
| kamera jak w GTA SA | `port/src/frame3d.cpp`, `port/src/twin_stick.cpp` | zrobione (tura 245): stojąc — mysz **obraca widok wokół postaci** (ciało trzyma `mRotation`, obraca się do celownika tylko przy ataku), w marszu — ciało idzie za kierunkiem klawiszy w ramie kamery |
| modele obiektów i pickupów (173 sprite'y) | `assets/models/objects/`, `tools/blender/build_*.py` | częściowo: budka (`obj_0`), sygnalizacja (`obj_170` + `obj_255`, tura 240); reszta jako billboardy |
| HUD nad warstwą 3D w TPP | `port/renderer/pass3d.cpp` (`Compose`) | zrobione |
| NPC i ruch uliczny jako modele | `Source/sprite.cpp` → `PortFrame3D::HideSprite` | zrobione (cała warstwa sprite'ów, wspólna logika z top-downem) |
| cienie pod modelami | brak | do zrobienia (mapa cieni w nowym potoku) |
| dynamiczne oświetlenie i cieniowanie | `port/renderer/lights_dynamic.cpp` | pomysł, później |

## Zasady

- `Source/` bez zmian poza hakami z tabeli wyżej; w `port/` tylko nowe pliki i pojedyncze wywołania w hakach.
- `Fix16(s32)` przesuwa wartość o 14 bitów, czyli przyjmuje **komórki**: `Fix16(4.0f)`, nigdy
  `Fix16(4 * 16384)`. Podwójne skalowanie dało kamerę na Z = 65536 komórek i `SIGFPE` w HUD-zie.
- glTF jest **Y-up**, świat gry **Z-up** — obrót o −90° wokół X, w obu shaderach (modele i cienie).
- Culling liczony z **normalnych**, nie z winding — mieszany winding (16% ścian w `car_000.glb`)
  to właśnie ten błąd, który w RNC2 wycinał poprawne ściany.

## Test tekstur: 3D z góry kontra top-down

* `python3 tools/audit_textures.py --step 32 --out /tmp/texaudit [--keep] [--frames 30]` — przechodzi mapę,
  robi zrzut z góry w 3D (`REG2_3D_TOPDOWN3D`, `REG2_3D_TOPDOWNDIST`) i ten sam przystanek w grze
  (`REG2_2D_SELFTEST`, `REG2_2D_SHOT`, jeden proces na przystanek), porównuje wycinki i zapisuje `report.csv`
  oraz `pair_NN_x_y.png` dla najgorszych przystanków.
* `python3 tools/audit_colour.py --step 48 --hour 18 --out /tmp/coloraudit [--cells x,y ...] [--set NAME=VALUE]` —
  **jasność i kolor**: te same przystanki (3D z góry + klatka gry) zestawione przez wyszukiwanie z `audit_textures`
  (dopasowanie wycinków, `match`), z podaniem średniego RGB obu widoków i ilorazu 3D/2D na kanał. Przystanki, które
  się nie dopasowały (`match < --align`), są odrzucane. **1,00 = 3D rysuje poziom tak jasno jak top-down**;
  `--set REG2_3D_SHADELO=1.0` zeruje kształt słońca i mierzy samą stałą (porównanie z top-downem bez cieni).
  Pomiar przed/po turze 142 (18:00, 8 przystanków): 0,82 przy cieniach i 1,03 bez nich; dzień 12:00 → 1,01,
  15:00 → 0,93, 8:00 → 0,91 (przed poprawką 0,36–0,50 o każdej porze).
* `REG2_3D_OPENSTEP=<krok>` — lista komórek z chodnikiem i bez niczego nad nim (`[opencell] x y`).
* `REG2_3D_TOPDOWN3D=1` — pionowa kamera 3D; `REG2_3D_TOPDOWNDIST=<ogniwa>` — jej wysokość nad stopami
  (bez `Clearance`).
* `REG2_3D_GRIDDBG=1` — cztery płaskie znaczniki o jedno ogniwo od stóp (linijka do zmierzenia skali obrazu 3D).
* `REG2_3D_TOPDOWN3D=1` + `REG2_3D_TOPDOWNDIST=<ogniwa>` — pionowa kamera 3D o zadanej wysokości nad stopami.
* **szczeliny w elewacji** (`gap` w `REG2_3D_WALLCHECK`, tura 125): bok bloku, który ma dach (masa budynku jest), ale
  mapa nie daje mu żadnego słowa ściany, a ściana w tej samej płaszczyźnie biegnie dalej po obu stronach i przed
  bokiem jest powietrze. Widok z góry nigdy w ten bok nie patrzy (zasłania go dach — stąd w 2D nie widać), a kamera
  3D z ulicy widzi przez niego puste wnętrze i niebo. Bake domyka taką ścianę kaflem ściany obok (ta sama strona
  sąsiada w rzędzie), bez ruszania danych mapy: 2 779 ścian w `bil.gmp` (`wallsGap` w logu `faces rebuilt ...`).
  Świadomie nie dotyczy to boków bloków bez dachu ani komórek ze strzałkami jezdni — to nie elewacje.
* **kable nad ulicą** (tura 165): w GTA2 przewody wiszące nad ulicą to **przezroczyste kafle na pokrywach**
  wysokich bloków (np. w `wil`: numery 146, 150, 285–287 — linie i izolatory na tle dziury), ułożone ciągiem przez
  sąsiednie komórki. Reguła „obiektowych pokryw" (tura 129) wynosiła każdy taki kafel na ścianę sąsiada, więc jeden
  przewód rozpadał się na kawałki: komórki przy ścianie stawały pionowo, reszta zostawała płasko. Teraz kafel,
  który ma obok (na tym samym poziomie) inny kafel obiektowy (ciąg przezroczystych pokryw bez słów ścian), zostaje
  płasko — to overlay, nie wiszący przedmiot; na ścianie staje tylko izolowany obiekt (latarnia, sygnalizator,
  znak). W `wil`: `382 z 412` postawionych, `1608` kafli przewodów zostało płasko (log `object lids: ... overhead
  cable tiles kept flat`). **Tura 174 usunęła całe stawianie**: „znaki/latarnie na ścianie” okazały się obrócone o
  90° i wisiały w powietrzu względem top-downu, więc teraz wszystkie wycięte pokrywy obiektowe są płasko (jak w
  grze); `StandUpObjectLids` i `REG2_3D_FLATLIDS` już nie istnieją. **Pass „undersides" (tura 166)** też brał taki kafel za masę: blok z samą przezroczystą
  pokrywą (kabel na poziomie 5) dostawał „spód" na wysokości `z0` z tą samą sztuką kafla, więc z ulicy (patrząc w
  górę) widać było luźne skrawki przewodów wiszące w powietrzu — w top-downie niewidoczne, bo kamera nigdy nie
  patrzy na spód komórki. Teraz blok, którego pokrywa jest `tileIsObject`, nie jest bryłą i nie dostaje spodu
  (`undersides` 2078 → 2006 w `wil`); kabel rysuje tylko swoją górną, płaską warstwę.
* **drzewa z mapy jako modele** (tura 172): patrz „Drzewa z mapy" wyżej — bloki korony z cut-outową sztuką
  liści (w `bil` m.in. kafle 219/220, w `wil` 856/849) są rozpoznawane po pikselach (`tileIsFoliage`), cała ich
  geometria jest odrzucana (`TruncateCapture`), a na każde 2×2 komórki staje `tree_0` z podstawą na gruncie pod
  koroną i wysokością z najwyższego poziomu bloku korony (w `bil`: 952 bloki → 119 drzew, w `wil`: 576 → 72).
  Dzięki temu zniknęły „lewitujące krzaki" (płaskie/na ścianach powieszone zdjęcia gałęzi). Modele drzew rzucają
  cień w TPP i w top-downie (dodane do `BeginShadow` przed `PortModels3DDraw::Draw`).
* **brukowanie pustych komórek tylko nad litym gruntem** (tura 172): `paveCells` wypełniało każdą pustą komórkę
  poziomu 1 z `prevTexture` także wtedy, gdy pod nią była **woda** (kafel `IsWaterTexture`), więc przy każdym
  moście nad morzem wisiały płaskie, losowe płytki „ziemi" (widoczne w TPP, w top-downie ich nie ma, bo tam
  rysuje się oryginalna warstwa). Teraz komórka z wodą pod spodem nie jest brukowana (`belowWater`).
* **priorytet kafli cut-out nad ścianą w tej samej płaszczyźnie** (tura 168): w GTA2 dekoracja (szyld, wentylator,
  grafika) to przezroczysty kafel cut-out zapisany na słowie ściany **pustej komórki** (air cell), a bryła budynku
  obok ma w tej samej płaszczyźnie własną ścianę (np. w `wil` komórka 146,14/15 lvl 3 R = `0x1c3d/0x1c3e` daje
  kafel 61/62 „cut” na x=147, a blok 147,14/15 lvl 3 L = `0xdea` w tym samym x=147). W 2D gra po prostu maluje
  dekorację na ścianie; w 3D obie ściany są współpłaszczyznowe i przy `GL_LESS` wygrywa przypadkowo ten pierwszy
  lub drugi — na ścianie pojawia się ukośny pas stipplingu, który migocze przy ruchu kamery (w top-downie
  niewidoczny, bo ściana jest tam krawędzią). Teraz partie cut-out w `world3d.cpp` rysowane są z
  `glPolygonOffset(-1, -2)` (`GL_POLYGON_OFFSET_FILL`), więc dekoracja ma priorytet nad ścianą pod nią, a
  głębokość przesuwa się o dwa jednostki (żadna inna geometria nie jest tak blisko).
* `REG2_3D_TILEDUMP=<csv>` — przebieg po całej mapie: każda powierzchnia, którą 3D ubrało samo, z kafla mapy,
  trybem odbicia/obrotu (`word >> 13`) i powodem (pożyczony / zapasowy / dziura).
* `REG2_3D_TESTDAMAGE=0..1` — podgląd zniszczeń modelu auta (zadrapania, matowienie lakieru; stan bierze się
  z `Car::mDamage`, tylko czytany).
* `REG2_3D_TESTLAMPS=<bity>` — podgląd zniszczonych lamp na teście auta (bity `mDamagedAreas`: 1<<6, 1<<23, 1<<15).

### Dźwięk 3D pod kamerę TPP (tura 147)

Gra podaje dźwięki 3D **względem swojego słuchacza** (postać, `sound_obj::mListenerX/Y/Z`), a top-down patrzy w dół:
stały słuchacz w punkcie postaci, patrzący „na północ mapy", panuje je tak, jak widać na ekranie z góry. Kamera TPP
stoi jednak za postacią i obraca się z nią, więc w trybie 3D słuchaczem w OpenAL jest **kamera**:
`Miles3D_SetListenerPose(active, x, y, height, fwd, up)` (`port/compat/src/miles3d.cpp`) — `x`, `y` to kamera minus
słuchacz gry w płaszczyźnie mapy, `height` nad ulicą, `fwd`/`up` kierunek patrzenia w osiach gry. `at = −M(fwd)`,
`up = M(up)`, bo mapa osi gry→OpenAL (x→x, wysokość→y, y→z) jest odbiciem — bez minusa lewo i prawo są zamienione.
Głośność zostaje z odległości 2D od postaci (`mPlaneDistance`, `AL_ROLLOFF_FACTOR=0`). `frame3d.cpp` woła to po
`BuildCamera` (z `pPed->get_car()`/`get_cam_x/y()` jak `InterrogateAudioEntities`), a w `TopDownLighting` zeruje
pozę (tura 175: nie wyłącza już providera 3D przy zmianie widoku). Tryb 3D włącza opcję 3D sound gry
**raz**, gdy po raz pierwszy pojawia się widok TPP, i zostawia ją włączoną — `Set3DSound` woła `Terminate`/
`Reset3DSamples` i ucina wszystkie grające głosy, co było przyczyną znikających dźwięków przy przełączaniu `V`.
`miles3d.cpp` dodatkowo przy każdym starcie próbki zawsze odtwarza bufor i pętlę (`SetLoopState`) zamiast polegać
na stanie źródła, a `sound_obj.cpp` synchronizuje `mnEmittingVolume` z `mnVolume` także dla próbek 2D w providerze
3D (wcześniej niemy dźwięk, jeśli 2D żądanie nie ustawiło `mnEmittingVolume`). `REG2_3D_SOUNDDBG=1` loguje pozę.

### Modele aut — przebudowa generatora (tura 186)

`tools/blender/build_car.py` buduje teraz auta z zaokrąglonego przekroju (profil beczkowy zamiast pudełka),
ze wspólnym promieniem koła liczonym ze sprite'a i prześwitem progu ~0,68 promienia koła; koła mają 12 boków,
zaokrąglone barki opony i miseczkową felgę z 5 szprychami, nadkola dostają malowany flare błotnika z ciemną
krawędzią, podłoga jest wąską wanną schowaną w progu (nie płytą na poziomie kół), a zderzaki są okrągłymi belkami
zawiniętymi wokół narożników (`curved_bumper`). Kabina threebox ma 5 stacji na szybę i łuk dachu, a ciężarówki
i czołgi używają zaokrąglonych błotników/gąsienic (`rounded_rail`). Wzorce geometryczne zaczerpnięte z tutoriali
low-poly car modeling (m.in. tenitsky.com „Designing a concept car in Blender”, WhatMakeArt „Low Poly Car
Modeling”, Seven gray Cubes „Modeling 3D LOW POLY car in Blender”): koła i proporcje najpierw, symetria, pętle
wokół nadkoli, osobne panele i zawinięte zderzaki. Analizator per-pixel (`tools/carparts.py`) nadal dostarcza
kontury lamp, kratek, zderzaków i ozdób. Regeneracja 83 aut: 233 296 trójkątów (avg 2811, max 4194), plan IoU
min 0,910 / mediana 0,960.

### Skala pionowa aut (tura 187)

Osobowe (car, sports, compact, limo, wreck, beetle, buggy, hypercar) mają wysokość ściętą funkcją
`passenger_car_height` do okolicy wzrostu NPC (~0,33–0,38 jednostki; sporty niżej dzięki współczynnikowi profilu),
a nie dawny `profil × szerokość`, który dawał 0,41–0,72. Szerokość i długość bez zmian (plan dalej w obszarze
sprite'u, IoU min 0,91). Ciężarówki, busy, vany, pickupy, lawety, traktory, naczepy, czołgi i pociągi zostają
wyższe zgodnie z własnymi proporcjami. Znacznik taxi na dachu zmniejszony do niskiej listwy.

### Interaktywny podgląd modeli (`tools/modelviewer.py`, tura 188)

```
python3 tools/modelviewer.py            # serwer http://127.0.0.1:8765/ + otwarcie przeglądarki
python3 tools/modelviewer.py --no-open  # sam serwer, URL w terminalu
```

Bez zewnętrznych zależności (własny mini-renderer WebGL w JS, bez CDN): lista 92 modeli z wyszukiwaniem
i grupami (Auta/Pedy/Roślinność/Obiekty), obrót LPM, przesuwanie PPM/Shift, zoom kółkiem, dwuklik reset,
strzałki ←/→ (poprzedni/następny), `G` siatka wszystkich modeli grupy w skali 1:1, `A` auto-obrót, `W` drut,
`N` postać NPC obok modelu (model peda przeskalowany do 0.36 — wzrostu postaci w ulicy), `S` obrys planu
sprite'u auta (`size_px/64`), próbki lakieru (podmieniają `car_paint*` bez przeładowania), panel statystyk
(szer. × wys. × dł., trójkąty, % wzrostu NPC, plan sprite'u). Weryfikacja: headless Firefox — pojedynczy model,
przełączniki i siatka 83 aut rysują piksele, zero błędów JS/WebGL; zrzut ekranu Firefoksa w trybie headless nie
kompozytuje canvasa WebGL, więc test szedł przez `gl.readPixels`.

### Ciężarówki amerykańskie, proste boki i integralne drzwi (tura 189)

`build_cabbox` buduje przednią część ciężarówki jak klasyczną amerykańską ciężarówkę: niska maska z przodu,
ukośna przednia szyba w środku kabiny (materiał szkła na rampie loftu) i wysoki dach kabiny; kabina obejmuje
zmierzone drzwi (`door_art`/`door_px`), więc drzwi są na kabinie, a nie na naczepie. `build_tractor` ma taką samą
ukośną szybę i drzwi w kabinie. Boczne drzwi wszystkich typów są wycinane z własnych ścian loftu (materiały
`car_paint_door_<n>`/`car_glass_door_<n>`, stacje na krawędziach drzwi) — `add_doors()` nie dokłada już płyt;
`add_rear_doors()` obsługuje tylko tylne drzwi vanów/trucków. `rounded_section(..., barrel=False)` daje vanom,
busom, ciężarówkom, naczepom i czołgowi płaskie pionowe boki zamiast profilu beczkowego.

**Maska Medicara (model 34, tura 209).** Medicar to jedyny van z maską: tabela gry daje mu przednią szybę na
32 % długości (`front_window` 17 przy `h` 95, gdy inne vany mają 17–20 %), a sprite rysuje maskę 0–32 %, szybę
32–36 % i dach od 36 %. Profil `("van", "medicar")` ma więc `bonnet`/`bonnet_top` i `rake` 0,35, a `build_onebox`
stawia płaską pokrywę maski na linii pasa, skos szyby między maską a dachem (szkło tylko na tym skosie — wcześniej
cały przód był skosem kabiny, więc w 3D na miejscu maski była wielka szyba pomalowana farbą sprite'a) i nie kładzie
szyby bocznej na masce (`is_window` liczy pasmo kabiny od końca maski). Listwa koguta stoi na początku dachu
(`beacon_share`), a nie nad maską. Efekt: przód to maska z chromowanymi detalami na jej pokrywie (wcześniej leżały
w skosie, niewidoczne), szyba czołowa i boczne okna kabiny są szkłem.

**Szyba w tylnych drzwiach, nie na boku (tura 210).** Van, którego tył to para drzwi (G4 Bank Van 4, Medicar 34,
SWAT Van 52), ma tylną szybę **w skrzydłach drzwi**, nie na bocznym panelu przy tylnym narożniku: `is_window`
pomija pasmo `0.82..0.93` przy `REAR_DOORS`, a `rear_door_cap` kładzie na każdym skrzydle szybę
(`car_glass_door_<n>L/R` — nazwa niesie `glass` i `door_<n>`, więc renderer daje jej stan szkła i hinge skrzydła,
drzwi otwierają się razem z szybą). Materiały `car_glass_door_<n>L/R` są w tabeli `MATERIALS` buildera.
Vany bez tylnych drzwi (Van 68, TV Van 67, Hot Dog/Ice-Cream) zostają z pasmem na boku, jak było.

**Detale Medicara z plansz (tura 211).** Z wizualizacji (arkusz sprite'ów + plansza koncepcyjna): `add_roof_extras`
dokłada reling dachowy (dwie listwy po krawędziach dachu + 3 poprzeczki, chrom), `wheel()` biały pas na oponie
(pierścień 0,54–0,76 promienia na zewnętrznej ściance, tylko `style == "medicar"`), a `add_simple_bumpers` chromowe
„rogi" na zderzaku. Rogi siedzą **wewnątrz** płaszczyzny nosa/tyłu (0,022–0,002 od końca) — wystające poza obrys
powiększały bounding box modelu (1,523 → 1,648) i ściskały projekcję planu sprite'a.

**Przezroczyste liście (tura 213).** Drzewa i krzewy mają teraz karty liści z alfą: `tools/veg_atlas.py` maluje
`assets/atlases/veg.rgba` (+ `veg.png`) — 128×128, 2×2 kępy liści na przezroczystym tle; `tools/blender/build_tree.py`
dokłada na każdej kępie korony karty (`leaf_card`, oba kierunki, UV w kafel atlasu) i tworzy warstwę UV, a pozostałym
ścianom (pień, wewnętrzna masa korony) daje UV `(-1,-1)` — shader modeli bierze wtedy kolor materiału i nie ciągnie
tekstury. Renderer (`models3d_draw.cpp`): trzeci arkusz `veg.rgba` w `sSheets`/`kSheetNames`/`SheetPaths`,
`SheetOf()` zwraca 2 dla `mKind` 4/5, a `uHasTexture == 2` znaczy „arkusz liści”: alfa < 0,4 wycina kartę także w
przebiegu głębi (drzewo rzuca cień liści, nie prostokąta). Auta i piesi mają `uHasTexture == 1`, więc ich arkusze
sprite'ów nie są wycinane w cieniu.

## Schody na rampach, efekty 3D, skala pedsa (tura 216)

- **Schody**: `port/renderer/world3d.cpp` — `kStairTiles[]` (65, 95, 197, 213, 451, 745, 746, 747, 748) i `IsStairTile()`;
  `uStairs` ustawiany per batch (klucz `(tekstura, alpha, stairs)`), bake oznacza górną powierzchnię rampy osią
  (`MarkStairsRange`, 1=x, 2=y). Efekt tylko na rampie i tylko dla kafli z listy (ten sam kafel na płaskim bez zmian).
  `REG2_3D_NOSTAIRS=1` wyłącza efekt do porównań. Numerowany atlas kafli `wil` (996 kafli, 2×, z numerami):
  `dumped/tile-atlas/tiles.png` + `manifest.json`, generator: `tools/tile_atlas.py --tiles <dir z tile_NNN.ppm> --out <dir>`.
- **Skala postaci**: `PedBodyLength()` w `port/src/frame3d.cpp` — długość ciała z klatek tabeli sprite'ów (leżące klatki
  są nieforemkowane, ~28 px = 0,44 komórki); `mScale = długość / 0,422` (~1,04). Kamera TPP: `kCameraDistance 0.78`,
  `kFocusHeight 0.46`.
- **Wieżyczka w TPP**: `PortTwinStick::AimTurret` (port/src/twin_stick.cpp) celuje w kierunek kamery (`CameraYaw`), jak
  postać na piechotę; strzał idzie z obrotu wieżyczki (`mOffsetRot`).
- **Efekty cząsteczkowe 3D**: `PortModels3DDraw::AddEffect(slot, x, y, z, w, h, angle, rgba, additive)` — slot 0 dym,
  1 ogień, 2 iskra, 3 woda, 4 błysk; proceduralne tekstury 64×64, przebieg po ciałach/płomieniach (`uSpriteSoft`,
  `uSpriteTint` w shaderze sprite'ów). Emitery: `fire_smoke.cpp` (dym/płomienie/iskry/wybuchy z istniejących emiterów
  gier) i `frame3d.cpp` (podmiana sprite'ów cząstek gry: woda 111–123/132, wybuchy 20–36, 37–40, 56–72, 96, 147–163).
  `REG2_3D_NOFX=1` wyłącza quady efektów; `REG2_3D_TESTFX=1` rysuje 5 przykładowych quadów przed kamerą.
- **Autka**: `tools/blender/build_car.py` (`build_onebox`) — zwężenie tyłu wanów (10 % w ostatniej dziesiątce długości),
  opad dachu na końcu, szew drzwi/uchwyty/listwa pasa/szyba z tyłu; `models3d_draw.cpp` — ostrzejszy unsharp przy
  upscalowaniu sprite'ów (0,60).

## Woda w bake, geometria aut, boki nadwozi (tura 217)

- **Detekcja wody**: `world3d_bake.cpp` — `lidTile = mLid & block_face::tile_idx_mask` + `GetTile(lidTile)` zamiast
  porównania całego słowa `mLid`; `REG2_3D_WATERDBG=1` loguje rozkład poziomów (`levels ...`), `REG2_3D_WATERDUMP=<plik>`
  zapisuje `x y poziom najwyzszy_blok` każdej wodnej komórki (`wil`: 4942, `bil`: 2890). Top-down 2D: ta sama lista
  wodnych tekstur (`PortWorld3D::IsWaterTexture`) ustawia `RTexture::mWater` w `Resolve` → `uWaterTile` → `SceneWater`
  w `kSceneFS` (tylko nowoczesne oświetlenie; klasyczny 2D bez zmian). W `wil`/`bil` woda leży pod zabudową (poziom 0),
  więc falowanie w top-downie trzeba obejrzeć na widocznym kanale — ścieżka jest wspólna z 3D.
- **Auta**: `build_car.py` `add_face` usuwa zduplikowane wierzchołki i ściany o zerowym polu (83 auta: 251 011 tri,
  0 degenerate, 0 inverted); `rear_taper` w `build_onebox` zwęża oba końce wan/wrak/bus/train.
  `models3d_draw.cpp` `PlanRimUv`: szersze jądro uśredniania panelu (5 + 2×(±1..3) + ±5/10/15/20) — koniec pionowych
  smug z okien/pasków na bokach busów i wagonów.

## Woda top-down naprawiona, szyby i lakier (tura 218)

- **Woda 2D**: `world3d_bake.cpp` — `CollectWaterTextures()` (kafle `IsWaterTile` + klatki animacji z `gTileAnimPool`)
  i `RefreshWaterTextures()` wołane co klatkę (`TopDownLighting`, pętla 3D), bo gra tworzy nowe `STexture` po
  przeładowaniu kafli; komórki wodne liczone po surowym `mLid & tile_idx_mask`. `gl_renderer.cpp` `kSceneFS`:
  `t.rgb = SceneWater(t.rgb, n, vWorld, uTime, waterN, ...)` zamiast zapisu do `art` (człon `art*light+ambient` go
  wypierał) — fale i przyciemnienie działają teraz w widoku z góry.
- **Szyby**: kolor szkła neutralnie ciemny (nie najciemniejszy piksel sprite'a); na ścianach szkła `cls.g` gasi
  szkło tylko dla jasnych pikseli farby; mocniejszy tint górnej szyby (0,55).
- **Lakier**: normalizacja farby sprite'a low-pass (`AnalyzeCarSpritePaint`), nowy uniform `uPaint` (średni kolor
  farby) mieszany 55 % w panele oznaczone mapą klas jako farba; detale/pasy/okna zostają z sprite'a.

## Post-pass 3D, budka, sterowanie, Android (tura 219)

- **Post 3D** (`pass3d.cpp` `kPostFS`, `PostProcess`/`Compose`): scena z `sFbo` rysowana wprost na target gry —
  DoF (dysk 10 próbek po głębi wokół ostrości gracza), god rays (marsz radialny z maską jasności i głębi), lens
  flare (halo + 5 ghostów). Słońce w bazie kamery (`EffectiveSun()` = ten sam kierunek co dysk w `kSkyFS`).
  `REG2_3D_NOPOST=1` wyłącza całość; `REG2_3D_DOF/GODRAYS/FLARE` skalują efekty.
- **Specular mapping**: `SceneSpecularMap` w `world3d.cpp` (3D) i `gl_renderer.cpp` `kSceneFS` (2D, 0,03).
- **Budka**: ciemniejsza paleta + cokół/rowki (`build_phone.py`), ściemniony kolor gangu (`ReadPhoneLook`),
  proceduralny brud w shaderze (`uGrime`: ziarno, pionowe smugi, przyciemnienie dołu i pod daszkiem).
  `REG2_3D_TESTMODEL=83` pokazuje `obj_0.glb`; `REG2_3D_PHONEDBG` loguje pozycję telefonu.
- **Sterowanie**: gałka prawa obraca kamerą w TPP (`PollMouse` + `port_ActivePad`, osie RIGHTX/RIGHTY); kamera
  czołgu podniesiona i pochylona (`sInTank`, `kTankFocusLift`, `kTankPitch`); obrót wieżyczki zanegowany w shaderze
  (model i pociski w tę samą stronę).
- **Android**: odczyt modeli/atlasów przez `SDL_IOFromFile`, `models/index.txt` (generowany w `cmake3d.cmake` i w
  gradle `copy3dAssets`/`writeModelIndex`), `LoadAtStartup("assets")` na `__ANDROID__` (APK `assets/assets/...`);
  desktop: `REG2_3D_MODELINDEX=1` testuje ścieżkę indeksu.
- **Referencje** (`/mnt/Storage/Downloads/models/*.blend`): Mustang (flat hard-surface + osobne części/materiały) i
  postać (smooth, osobne oczy) potwierdzają obecny podział w `build_car.py`/`build_ped.py`.

## Bake dwustronny, chmury, motion blur (tura 220)

- **Bake niezależny od kamery 2D**: `world3d_bake.cpp` rysuje każdy blok z dwóch przeciwnych stron kamery
  (`gViewCamera->mCurPos` ±64) — `MapRenderer` z jednej strony cieniuje połowę ścian. `DedupeCapturedFrom` skleja
  koplanarne nakładki (w tym panele z dwóch stron: zostaje kopia czytana z zewnątrz). UV pionowych ścian idą prosto
  z 2D (`draw_bottom`/`draw_top` z flagami obrotu/lustra kafla) — do tury 221 nadpisywała je normalizacja, co
  prostowało lustrzane panele (patrz „Tura 222").
- **Underside**: brak spodu pod blokiem, pod którym jest storey ściany; brak spodu dla kształtów diagonalnych;
  spód kształtu częściowego = jego prostokąt i sub-rect uv lidu (koniec „brązowych skrzydeł" gzymsów).
- **Chmury wolumetryczne**: `scene_shader.cpp` `SceneCloudDensity`/`SceneCloudShadow`, `uCloudTime`/`uCloudCover`
  w `UploadLight` (3D i top-down), marsz 6 kroków w `kSkyFS`, cień chmury w `SceneSunTerm`; pokrycie z pogody
  (`REG2_3D_WEATHER`), dryf i warp w czasie.
- **Motion blur** w `kPostFS` (reprojekcja z głębi do poprzedniej kamery, 8 próbek + jitter, limit 0.012 ramki).
  `REG2_3D_NOMOTIONBLUR=1`; **DoF** przerobiony na łagodny (tylko dalej niż 6 komórek od ostrości i przy soczewce).

## Tura 221

- **Kamera bake'a poza przekątną** bloku: `(x-64, y-32)` i `(x+65, y+32)` — ściany ukośne `DOWN_LEFT`/`UP_RIGHT`
  trafiają do capture (wcześniej granica 45°/225° je wycinała; brakująca kondygnacja narożnika 56,184 odsłaniała
  spód dachu). **Lid od dołu odcięty** w `kFS` (poziomy, nieprzezroczysty, po niewłaściwej stronie oka); cut-outy
  i rampy dwustronne.
- **Wgłębienie jezdni (kerb drop) domyślnie wyłączone** (`REG2_3D_KERB=1` opt-in) — geometria 3D = geometria mapy.
- **Cienie**: mapa słońca 8192 (near 4096, box 32 komórki), PCF szerszy z odległością od oka (tylko 3D), daleka
  mapa cache'owana (box 4 komórki + ruch słońca/extent) — 35.7 → 44.7 fps w pomiarze headless.
- **Kolory**: mgła 0.0055 → 0.0024 (clear), start 6 komórek, 55 % koloru powierzchni w tintcie; chmury: 10 kroków
  z jitterem, profil cumulusa, dwupróbkowe światło, srebrna obwódka, wygaszenie w horyzont.
- **Auta**: szyby to zawsze szkło materiałowe (koniec „kratki na szybie"), lakier z maski 0.85, generator: detale na
  `deck_surface`, niższe wentyle, `arc=6`; wszystkie 84 modele przebudowane; `tools/render_model.py` (podgląd GLB w
  Blenderze bez gry).
- **Peds**: leżący na ziemi (lift 0.13 → 0.052), upadanie animowane (kąt `uProne` + timer 0.34 s w frame3d).

## Tura 222

- **Shader schodów usunięty**: z `world3d.cpp` wycięte `RawTriangle::mStairs`, uniform `uStairs` i jego blok w `kFS`,
  batching po `stairs`, `MarkStairsRange`/`IsStairTile` (także z `world3d_capture.hpp` i `world3d_bake.cpp`);
  schody są zwykłą geometrią z oryginalną teksturą kafla. `REG2_3D_TRIDUMP` nie ma już kolumny `stairs`.
- **UV pionowych ścian prosto z 2D**: usunięta `NormalizeVerticalCapture` w `DedupeCapturedFrom` — 3 bity wariantu
  obrotu/lustra słowa ściany (`word >> 13`) są honorowane tak jak w `draw_bottom`/`draw_top` (`DrawTileImpl`).
  Przykład: blok 225,63 lvl 3, słowo `0x2cc7` (flaga 1 = lustro u) daje w 3D `u ≈ 63.5` przy x=225 i `u ≈ 0.5` przy
  x=226, jak w top-downie.
- **Atlas klatek gracza**: `tools/player_atlas.py` → `assets/player-atlas/` (`player_native.png`, `player_labelled.png`,
  `player_anims.png`, `manifest.json`) — 158 klatek bloku `ped_graphic_type::character_1` (indeksy `ped` 158..315)
  w remapie 25 (`ped_remap_player`, gracz: czarny T-shirt, gołe ramiona — remap 0 to jego ubrana wersja),
  zgrupowane w animacje (klatki liczone `mAnimationFrame`, kierunek to rotacja sprite'a w silniku).
