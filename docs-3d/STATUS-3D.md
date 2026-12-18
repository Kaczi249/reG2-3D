# STATUS — reG2-3D

Stan na 2026-12-12. Dokument roboczy; `README-3D.md` mówi *jak*, ten plik *co i na jakim etapie*.

## Zrobione

- ✅ **`reG2-3D` = kopia reG2**, `Source/` nietknięty (55 MB).
- ✅ **Build działa**: `cmake -S port -B build-3d -G Ninja` z `toolchain-linux64-clang.cmake`,
  311/311 celów, `build-3d/reg2` (5.2 MB). Zależności: `unshield` (pacman), SDL3, clang 23.
- ✅ **Gra uruchamia się i chodzi**: 2560×1440, OpenGL ES 3.2 (Mesa) na RX 9070 XT, intro `.bik`,
  dźwięk PipeWire, wyjście przez „Autosave: save and quit" z kodem 0.
- ✅ **Zasoby przygotowane**: `GTA2 DATA/addons/` — 77 modeli `.glb` + `index.json` (22 MB) oraz
  `atlas-bil.png` (24 MB), razem 45 MB.
- ✅ **Diagnoza modeli** (Blender 5.3.1, headless): `car_000.glb` = 1 siatka `Body`, 2500 tri,
  10 materiałów, 2 wbudowane obrazki 248×256 i 32×64, **410/2500 ścian z normalną odwróconą od
  środka** — to źródło błędu cullingu w RNC2.
- ✅ Stare dokumenty RNC2 przeniesione do `RNC2/_old/` (żeby tematy się nie mieszały).

## Modele: stan faktyczny (2026-12-12, Blender 5.3.1)

- ✅ **77 aut + 3 peds** w `GTA2 DATA/addons/models/` (28 MB po naprawie; oryginały w `/tmp/orig3d/`).
  `index.json` (76 aut — model 9 i 15 nie istnieją w stylu) + `ped_index.json` (3).
- ✅ **Pedy wyeksportowane po raz pierwszy** toolem `gta2/tools/PedModelExporter.java`
  (`RNC2/src/main/java/gta2/tools/`). Typ graficzny to **wielokrotność `PED_BLOCK = 158`** —
  cywil (0), charakter (158), gliniarz (316); style mają dokładnie te trzy. Pierwsze podejście
  eksportowało 256 „typów", bo `PedArt.measure` czyta dalej w runy aut i obiektów.
- ✅ **Pedy: 1440 tri, 6 materiałów** (`ped_shirt`, `ped_pants`, `ped_skin`, `ped_hair`, `ped_shoes`,
  `ped_sleeve`), wymiary 0.234 × 0.12 × 0.424. Z plików usunięta siatka `Icosphere`
  (80 tri, 0 materiałów, 2×2×2 — artefakt autorski generatora, nie część ciała).
- ✅ **Pedy mają idealną topologię**: 0 niespójnych krawędzi, 0 otwartych — domknięty manifold.
- ✅ **Auta naprawione**: 76 z 76 miało odwrócone wyspy (10 418 krawędzi „w tym samym kierunku"
  na 342 531, ~3%, plus ~1290 otwartych granic). `bmesh.ops.recalc_face_normals` per wyspa →
  **0 pozostałości**, wszystkie 79 plików przepisane.
  **To był błąd cullingu w RNC2** — winding, nie normalne, więc culling musi iść z normalnych.
- ⚠️ **Atlas bez manifestu**: `atlas-bil.png` to **4096×3968**, zgodny z układem `RemasterTool`
  (strona 4096, kafle 128 px = 2× rozdzielczość, sprite'y shelf-packed), ale w repo **nie ma
  `remaster.json`**, który opisuje prostokąty sprite'ów. Bez niego nie da się prze-UV-ować modeli
  na atlas — trzeba wygenerować pack (`gta2.tools.RemasterTool --district bil`) albo odtworzyć
  układ z tego samego kodu.

## Renderer 3D: pierwszy działający pass (2026-12-12)

- ✅ **Loader działa w grze**: `[models3d] 79 models, 195454 triangles, 0 failed` w logu startowym.
  `models3d.{hpp,cpp}` (693 linie) — własny parser glTF/JSON, bez zależności; czyta `addons/models/*.glb`,
  taguje po nazwie pliku (`car_NNN` / `ped_NNN`), `FindCar`/`FindPed` po numerze.
- ✅ **`models3d_gl.{hpp,cpp}`** — własny pass z **buforam głębi** (kolor + `GL_DEPTH_COMPONENT24`
  jako tekstury, bo tablica `GLFuncs` portu nie ma `glRenderbufferStorage` ani setterów depth/cull —
  zostają na domyślnych GL). Culling: `GL_CULL_FACE` z wyłączonym backface — teraz **poprawny**, bo
  siatki mają przeliczone normalne (winding był zepsuty w 76/76 aut).
  Pass rysuje do własnego FBO i kompozytuje wynik jako **jeden quad** przez `IRenderer::DrawTriangles`,
  więc reszta renderera zostaje nietknięta.
- ✅ **Haki (2, zatwierdzone)**: `GLRenderer::Funcs()` w `gl_renderer.hpp` (dostęp do tablicy GL)
  i `PortView::CameraParams()` w `view.hpp/cpp` (parametry projekcji). Poza tym jedna linia w
  `EndScene()` i jedna w `BeginDraw()`, plus `src/models3d_frame.cpp` dopisany do listy źródeł w
  `port/CMakeLists.txt` (dwie listy: Windows i Linux).
- ✅ **`src/models3d_frame.cpp`** — zbiera instancje raz na klatkę: model auta gracza (albo peds, gdy
  idzie piechotą) na pozycji jego sprite'a, kąt z `mRotation`. Ładuje addons leniwie z `.`, bo gra
  startuje w swoim folderze.
- ⚠️ **Do kalibracji**: skala peds `4.2` (rig autorski ma 0.42 wysokości), auta `1.0`; sprite'y 2D
  nadal się rysują, więc model trzeba będzie kiedyś rysować **zamiast** sprite'a, nie pod nim.

## Test bezokienkowy, bez ingerencji (2026-12-12)

- ✅ **Menu pominięte**: w `GTA2 DATA/gta2_registry.ini`, sekcja `[...\GTA2\Debug]`, ustawione
  `skip_frontend`, `mapname=bil.gmp`, `stylename=bil.sty`, `scriptname=bil.scr` — gra startuje
  prosto na planszy. Bez tych trzech nazw gra próbuje `data\style.sty` i pada.
- ✅ **Skrypt testowy** `src/models3d_frame.cpp`: plik ze zmiennej `REG2_3D_SELFTEST`, jedna linia
  na punkt `x y [z] [frames]`; gracz jest przenoszony na każdy punkt, po ostatnim gra się zamyka
  i pisze `<plik>.report.txt`.
- ✅ **Zmierzony przebieg**: 4 punkty × 40 klatek → `160 frames, 160 composites with models`,
  `79 models loaded, 195454 triangles`. Czyli pass 3D rysuje **każdą** klatkę, nie tylko pierwszą.
- ⚠️ `mGraphicType` w reG2 to **indeks rodzaju** (0 cywil, 1 charakter, 2 gliniarz), a pliki są
  nazwane offsetem RNC2 (0/158/316) — dopasowanie idzie po kolejności (`FindPedByOrdinal`).

## TPP + podmiana sprite'ów na modele (2026-12-12)

- ✅ **Tryb zza pleców** (`PortModels3DFrame::ApplyCamera`, wołany z portowego haka `PortTwinStick::AimCamera`):
  kamera staje 7 jednostek za postacią i 2 nad nią, celuje 4.5 jednostki przed nią, `mScreenScale` = 1500.
  Zero zmian w `Source/` — `twin_stick.cpp` jest portowy.
- ✅ **Podmiana, nie doklejka**: w TPP sprite auta/peds gracza **nie jest rysowany** przez pass 2D
  (`PortModels3DFrame::HideSprite`, jeden blok `#if defined(GTA2_PORT)` na początku `Sprite::Draw`),
  a model owszem. W trybie top-down `TppActive()` jest fałszem → sprite'y zostają, modeli nie ma.
- ✅ **Włączanie**: `REG2_3D_TPP=1` włącza TPP; tryb testowy (`REG2_3D_SELFTEST`) ma go włączony zawsze.
- ✅ **Uruchamianie bez okna**: `SDL_VIDEODRIVER=offscreen` + `REG2_3D_SELFTEST=plik` — przebieg kończy
  się sam, okno nigdy nie trafia na pulpit. Zmierzone: `160 frames, 160 composites with models`.

## Przełącznik V i inwentarz sprite'ów obiektów (2026-12-12)

- ✅ **V przełącza tryb**: `SDL_GetKeyboardState` w `models3d_frame.cpp` (własna detekcja zbocza), log
  `[models3d] view: behind the back (3D models)` / `top-down (sprites)`. `REG2_3D_TPP=1` ustawia stan
  początkowy, tryb testowy startuje w TPP.
- ✅ **Inwentarz stylu `bil`** (`ObjectSpriteProbe`, nowy tool w RNC2): 2089 sprite'ów w pięciu runach —
  TILE 0, SPRITE 77, PED 551, **CAR 1103..1192**, **MAP_OBJECT 1193..1365 (173 sprite'y)**, FONT 1366.
  Czyli budka telefoniczna, pickupy, skrzynki i reszta „małych rzeczy" to **173 sprite'y** do obudowania.
- ⚠️ **RNC2 nie ma generatora modeli obiektów** — tylko `SpriteCarModel` i `SpritePedModel`. Obiekty i
  pickupy wymagają nowego toola w tym samym stylu (sylwetka z kilku klatek sprite'a → bryła + UV).

## Pierwszy model autorski z Blendera (2026-12-12)

- ✅ Loader zna `obj_NNN.glb` (kind 2) + `FindObject(spriteIndex)`.
- ✅ **Budka telefoniczna** zrobiona proceduralnie w Blenderze (`bpy.data` + `bmesh`, nie operatory z UI):
  1008 tri, 4 materiały, wymiary 0.6 × 0.46 × 1.9 w jednostkach gry, normalne przeliczone.
  Zapisana jako `addons/models/obj_0.glb`, gra ją łyka: `[models3d] 80 models, 196462 triangles`.
- ✅ Zasady autoringu opisane w `README-3D.md` (nazwy, jednostki, pivot, normalne, eksport).

## Tekstury z oryginalnego atlasu (2026-12-12)

- ✅ **Remap UV na zrzut sprite'ów** — `tools/blender/atlas_remap.py`. Model dostaje teksturę atlasu
  (`atlases/car.png`, `ped.png`) i UV przeliczone w prostokąt swojego sprite'a:
  `u' = (x + u·w)/atlasW`, `v' = 1 − (y + (1−v)·h)/atlasH`. To **oryginalne piksele**, nie rekonstrukcja.
- ✅ Przeliczenie jest odwracalne: `--inverse` cofa je bez straty (użyte na `car_000`, gdy trzeba było
  wrócić do stanu sprzed pierwszego, ręcznego remapu).
- ✅ **79/79 modeli** przepięte, 0 błędów, każdy ma UV i materiały; gra ładuje bez zmian:
  `[models3d] 80 models, 196462 triangles, 0 failed`. Rozmiar modeli 29 MB → 39 MB (atlas jest w każdym GLB).
- ✅ Mapowanie `model → sprite` wyciągnięte z tabeli `CARI` (`Sty.carSpriteOf`), nie zgadywane:
  model 10 → sprite 9, model 24 → sprite 20 (dzielony z 25 i 26), model 83 → sprite 76.
  Peds: `77 + offset + PedArt.STANDING(53)` = 130 / 288 / 446. Zapisane w `atlases/atlas_map.json`.
- ✅ Kopie sprzed remapu: `assets-backup/models-crop/`.
- ⬜ boki i przód auta / tył postaci nie mają oryginalnych pikseli — tam `author_textures.py`.

## Naprawa kamery TPP: `Fix16` skalował się dwa razy (2026-12-12)

Objaw: `SIGFPE` w `Hud_Arrow::UpdateScreenPos` na pierwszej klatce w TPP (także bez teleportu),
`div %r15d` z zerowym dzielnikiem. Przyczyna nie leżała w HUD-zie:

- `Fix16(s32)` to **liczba całych komórek** (`mValue = value << 14`), a kod portu podawał mu już
  przeskalowaną wartość: `Fix16(x * 16384.0f)` → `x * 16384 << 14`. Kamera lądowała na Z = 65536
  komórek, `mScreenScale` na −1073741824, a HUD mnożył przez to i dzielił przez zero.
- Naprawa w `port/src/models3d_frame.cpp`: `Fix16(4.0f)` zamiast `Fix16(static_cast<s32>(4.0f * 16384.0f))`,
  w kamerze **i** w teleporcie waypointów (ten sam błąd psuł współrzędne testu).
- ✅ Po naprawie: `camZ = 65536` (4.0 komórki), `scale = 24576000` (1500), test przechodzi do końca:
  `160 frames, 160 composites, 80 models, 196462 triangles`, `exit 0`.
- ⚠️ Wcześniejsze stwierdzenie „TPP działa" było nieprawdziwe — wszystko, co opierało się na kamerze,
  dostawało śmieci. Kadr i skala peds (4.2) wymagają oceny okiem dopiero teraz.

## Audyt: co naprawdę było zepsute (2026-12-12)

Zamiast „wygląda dobrze" — zrzut klatki z pamięci GPU (`REG2_3D_SHOT`) i pomiar. Wyszły cztery rzeczy:

1. **Osie.** glTF jest Y-up, świat gry jest Z-up. Renderer brał `aPos.z` jako wysokość, więc **każdy model
   leżał na twarzy** — stąd „top-down blob" zamiast postaci. Naprawa: obrót o −90° wokół X w vertex shaderze
   (i w shaderze cieni, żeby cienie nie uciekały).
2. **Skala.** `kPedScale = 4.2` było dobrane do złej osi. Model peds ma 0.422 jednostki wzrostu, więc 1.2
   daje ~0.5 komórki — tyle, ile sprite.
3. **`Fix16`** (opisane wyżej) — kamera na Z = 65536 komórek, `SIGFPE` w HUD.
4. **Zrzut bez kanału alfa.** `glReadPixels` + PPM gubiło przezroczystość, więc „czarne tło" okazało się
   artefaktem dumpu, nie błędem. Dump jest teraz RGBA (`tools/rgba_to_png.py`).

Czego audyt **nie** potwierdził, a co jest realnym ograniczeniem: gra nie ma geometrii świata, więc
cienie mogą padać tylko na modele i na wodę — nie na ulicę (na razie nie ma na czym).

## Cieniowanie i światło (2026-12-12)

- ✅ Własne shadery w `port/renderer/`: `shader_common` (kompilacja, wspólny GLSL), `scene3d` (kamera + słońce
  + baza światła), `water3d` (woda), `models3d_gl` (modele + mapa cieni).
- ✅ **Prawdziwa kamera perspektywiczna** (baza right/up/fwd, `tanHalfFov`, near/far) zamiast sztuczki
  `gl_Position = vec4(px, py, zndc * d, d)`.
- ✅ **Tekstury z atlasu**: `addons/atlases/{car,ped}.rgba` (`tools/atlas_to_rgba.py`), mipmapy, filtr
  trójliniowy, UV z remapu. Fragment odrzucany przy `alpha < 0.4`, więc sylwetka sprite'a zostaje.
- ✅ **Słońce z zegara poziomu** (`PortDayNight::Hour()`): wschód 6:00 pomarańczowy, południe neutralne,
  zachód 18:00 pomarańczowy, noc = księżyc (0.08, 0.09, 0.14). Zmierzone dla 0/3/6/9/12/15/18/21 h.
- ✅ Oświetlenie: Lambert + hemisferyczny ambient (niebo/gleba), specular Blinn-Phong, ACES + sRGB,
  mgła do koloru nieba.
- ✅ **Mapa cieni**: 2048², ortotropowa z kierunku słońca, PCF 3×3 z biasem zależnym od kąta, cull front
  w przebiegu głębi.
- ✅ **Woda**: 2889 komórek z `gmp_block_info` (`IsWaterTile`), trzy fale analitycznie, Fresnel (Schlick),
  odbicie nieba, glint słońca, cień z tej samej mapy.

## Mysz w TPP (2026-12-12)

- ✅ Ruch myszy obraca kamerę **i** postać: jedno `sYaw` karmi i kamerę, i `mRotation` sprite'a, więc
  celownik i widok nie mogą się rozjechać.
- ✅ `SDL_SetWindowRelativeMouseMode` — wskaźnik nie ucieka z okna; pion ograniczony do −0.95..0.85 rad.
- ✅ Weryfikacja bez myszy: `REG2_3D_YAW` / `REG2_3D_PITCH`. Klatki dla yaw 0 / 1.6 / 3.1 różnią się
  odpowiednio o 148 881 i 235 674 pikseli, czyli obrót naprawdę działa.

## Dlaczego postać była zielona, bez głowy, a mapa się nie rysowała (2026-12-12)

Trzy osobne błędy, wszystkie znalezione pomiarem, nie domysłem:

1. **Zielona postać i brak głowy** — pedy mają **zdegenerowane UV**: wszystkie wierzchołki wskazują jeden texel
   (`u 0.1602, v 0.4172`). Renderer próbkował arkusz tym jednym punktem, a gdy trafił w przezroczysty texel,
   `discard` wycinał całą siatkę — stąd brak głowy. Pedy są modelami **kolor-only** (materiał = paleta sprite'a).
   Naprawa: `Model::mHasUv` (rozrzut UV > 1e-5) i teksturowanie tylko wtedy, gdy UV ma sens.
2. **Mapa się nie rysowała** — `ApplyCamera` zaniżał kamerę gry do `ped z + 2`. Tile renderer liczy widoczny
   zakres klocków z `z_distance = camera z - layer + 8`, więc kamera na wysokości 4 zamiast ~20 zwijała miasto
   do kilku klocków wokół gracza („tylko woda, reszta szara"). Naprawa: kamera gry **nietknięta**;
   widok TPP to własna kamera perspektywiczna `PortScene3D`.
3. **Wysokość klocków** — zmierzone na danych gry: **poziom klocka = jedna komórka, lid na `z = level + 1`**
   (poziom 1 → ulica na 2.0, poziom 2 → chodnik 3.0, woda poziom 0 → 1.0). Woda stała na `level * 0.25`
   i była o komórkę za nisko.

Skutek uboczny: woda jest teraz **domyślnie wyłączona** (`REG2_3D_WATER=1`), bo nakładka 3D nad płaskim,
top-down światem nie może się z nim zgadzać — czeka na mapę 3D.

## Co blokuje prawdziwe TPP

Gra rysuje świat jako **płaskie sprite'y z rzutu top-down**; nie ma geometrii. Kamera TPP nie może więc
„obsłużyć całej mapy" bez przepisania klocków mapy na siatki. Wszystko do tego jest już zmierzone:

- komórka 1×1, poziom = 1 komórka wysokości, lid na `z = level + 1`,
- kształt klocka: `gmp_block_info` (`mLid`, `mLeft/mRight/mTop/mBottom` + bit `block_face::wall`),
- tekstury: `gTextureCache_15D8->mTileTextures[tile_idx & 0x3FF]` (`STexture`).

Do zrobienia: przebieg geometrii mapy (lid + ściany, batch po teksturze), UV z indeksu kafla, culling po
komórkach, a potem kamera TPP patrzy na to zamiast na sprite'y.

## Tryb TPP w silniku: pełna implementacja (2026-12-12)

Świat jest teraz rysowany jako **geometria 3D**, nie sprite'y. Nowe pliki:

| plik | rola |
| --- | --- |
| `port/src/map3d_frame.cpp` | klocki mapy → siatki: każdy poziom każdej komórki, lid + ściany, UV z indeksu kafla |
| `port/renderer/map3d.cpp` | przebieg mapy: batch po kaflu, tekstura kafla, słońce, cień, mgła |
| `port/renderer/models3d_gl.cpp` | TPP: niebo zamiast przezroczystości, mapa → woda → modele, prezent nieprzezroczysty |
| `port/renderer/sdl_gl_context.cpp` | prezent tuż przed `SwapWindow` — jedyne miejsce, w które gra już nie pisze |

Zmierzone: **84 893 lidów, 30 674 ścian, 693 402 wierzchołki, 768 batchy** dla `bil`.

### Trzy błędy, które to blokowały

1. **Obiekty samplerów gry.** Renderer wiąże `glBindSampler` na jednostkach tekstur; sampler wygrywa z
   parametrami tekstury i psuł próbkowanie — cała mapa i modele były jednolicie szare. Każdy przebieg 3D
   musi zrobić `glBindSampler(0, 0)` / `(1, 0)`.
2. **Cel rysowania.** Gra rysuje do własnego FBO, a `Present()` przenosi to do okna na końcu klatki.
   Nakładka rysowana do okna wcześniej jest kasowana przez to przeniesienie, a do FBO — nadpisywana przez
   resolve MSAA. Dlatego prezent 3D siedzi teraz w `SwapBuffers()`, po wszystkim.
3. **Kolejność flushy.** `DrawTriangles` tylko kolejkuje; świat wyfluszowany *po* zmianie stanu GL rysował
   się naszym programem. Flush musi być **przed** przebiegiem 3D, a po nim `InvalidateState()`.

### Weryfikacja (bez okna, bez dźwięku)

```
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy REG2_3D_SELFTEST=/tmp/selftest.txt ./reg2 --data "…"
done: 160 frames drawn, 160 composites with 3D, 160 model instances, 80 models loaded, 196462 triangles
```
160 klatek w ~1 s. `REG2_3D_MAXFRAMES=N` ucina test; wcześniejsze „timeouty" brały się z braku licznika
klatek po przeniesieniu prezentu do `SwapBuffers`, nie z wydajności.

Do oglądania: `REG2_3D_HOUR=12` (pora dnia), `REG2_3D_CAMDIST`/`REG2_3D_PITCH`/`REG2_3D_YAW` (kamera),
`REG2_3D_FULLSHOT=… REG2_3D_FULLSHOT_FRAME=N` (zrzut klatki, `tools/rgba_to_png.py`).

### Ograniczenia, które zostały

- **HUD jest zakrywany w TPP** — nakładka idzie na samym końcu, więc minimapa i licznik znikają. Naprawa:
  oddać HUD nad warstwę 3D (wymaga composite'u w docelowym buforze gry *po* resolve MSAA).
- ✅ Prezent 3D odwrócony w osi Y (klatka zapisywana dolny-wiersz-najpierw).
- ✅ **Ściany boczne**: licznik 30 674 → **64 014**. Dwie przyczyny: bloki bez własnego lidu też mają ściany
  (wcześniej `continue` je gubiło), a winding był brany „jak leci" — teraz `EmitQuad` liczy normalną z geometrii
  i odwraca kolejność, jeśli nie zgadza się z normalną ściany.
- ✅ **Culling**: po najbliższym punkcie chunka, nie po środku (chunk ma 32 komórki, więc środek wyrzucał
  całe kwartały, których ściany były jeszcze w kadrze).
- Kamera nie ma kolizji — w wąskich uliczkach wchodzi w ściany.
- NPC i ruch uliczny nie są jeszcze instancjonowane jako modele (tylko pojazd/gracz).

## Próba „tylko perspektywa" (mode 7) — zmierzona i odrzucona (2026-12-12)

Pomysł: nie ruszać renderowania ani danych mapy, tylko przepuścić gotową klatkę gry przez rzut perspektywiczny.
Zaimplementowane (`REG2_3D_WARP=1`): kopia klatki świata przed HUD, shader liczący przecięcie promienia z
płaszczyzną gruntu, HUD doklejany z różnicy klatek. **Nie działa i wiadomo dlaczego:**

- kamera 2D gry pokazuje **~8 komórek** (zmierzone: **129,8 px na komórkę**, `scale 908.8`, `d = 7`),
- kamera TPP stoi 3,4 komórki za postacią i patrzy dalej, więc **większość promieni trafia poza klatkę** —
  świat zwija się do wąskiego pasa na dole ekranu,
- nawet przy zoomie out mode 7 nie pokaże **boków budynków** — to wciąż jedna płaszczyzna.

**Poprawione po tej próbie:**

- źródło mapowania bierze się teraz z **faktycznej projekcji rysowania** (`gViewCamera->ProjectWorldToScreen_4B90E0`),
  nie ze statycznej kopii w `PortView` — zmierzone **25,96 px/komórkę**, czyli ~39 komórek w kadrze,
- szerokość obrazu poszerza się przez `mScreenScale.x` (kamera i tak nadpisuje je co klatkę, więc dzielenie jest
  stabilne), a nie przez `mCurPos.mZoom`, które jest tylko wejściem do aktualizacji kamery,
- **siatka klocków jest domyślnie WYŁĄCZONA** (`REG2_3D_MAPMESH=1` włącza) — to ona powodowała źle obrócone
  tekstury, bo nie obsługiwała bitów `flip_and_rotation` kafli. Mapa w top-down zostaje nietknięta.

**Co zostało (zmierzone):** kopia klatki świata wychodzi **czarna** — warp nie ma czego próbkować. Dwie
podejrzane rzeczy: moment kopiowania (na zaczepie HUD świat może jeszcze być w kolejce renderera) albo źródło
blitu (`mFbo` vs `mMsFbo` przy `EXT_multisampled_render_to_texture`). Następny krok: kopiować zaraz po
`gpMapRenderer->Draw()`, albo próbkować `mFboTex` o klatkę później.

Dopóki to nie działa, **TPP jest wyłączony domyślnie** (`REG2_3D_WARP=1` / `REG2_3D_MAPMESH=1` włączają),
a poziom gra się normalnie w top-down — mapa nietknięta.

## Analiza: czy silnik pozwala na kamerę „za plecami" bez ruszania mapy (2026-12-12)

Sprawdzone w kodzie i pomiarem, nie z założenia.

**Projekcja gry jest pionowa.** `Camera::ProjectWorldToScreen_4B90E0`:

```
scale = 1 / ((8 − z) + camZ)
px    = (x − camX) · screenScale · scale + centreX
py    = (y − camY) · screenScale · scale + centreY
```

Nie ma w niej **azymutu ani pionu** — kamera patrzy prosto w dół, a jedyne „3D" to podział przez odległość
wysokościową. Kafel, sprite i model są zawsze rzutowane w dół. Dlatego:

- **obniżenie kamery** (`camZ` mniejsze) daje silniejsze skrócenie perspektywiczne, ale nadal patrzy się z góry
  na gracza — i ekran wypełnia najbliższa ściana (zmierzone: przy `camZ = ped z + 5` i `+10` obraz to mur),
- **obniżenie `camZ` psuje mapę**, bo tile renderer liczy widoczny zakres z `camZ − layer + 8`; kompensacja
  zoomem (`mZoom × newRange/oldRange`) utrzymuje zakres, ale nie dodaje kąta patrzenia,
- **przerzucenie gotowej klatki** (mode 7) może tylko pochylić obraz: klatka ma ~8 komórek przy normalnym
  zoomie (129,8 px/komórkę), a po poszerzeniu `mScreenScale` ~39 komórek (25,96 px/komórkę). Nie obraca widoku
  i nie odsłania boków budynków.

**Wniosek:** prawdziwe TPP wymaga jednej z dwóch rzeczy — geometrii mapy (odrzucona, psuje tekstury) albo
reprojekcji klatki (ograniczona, brak boków). Samą zmianą kamery w tym silniku się tego nie zrobi.

Do czasu decyzji **wszystko jest wyłączone domyślnie**: poziom rysuje się dokładnie tak, jak gra go rysuje,
mapa nietknięta. Eksperymenty: `REG2_3D_TPP=1` (modele + ukrycie sprite'ów), `REG2_3D_LOWER_CAMERA=1`
(obniżona kamera), `REG2_3D_WARP=1` (mode 7), `REG2_3D_MAPMESH=1` (siatka klocków).

## Analiza edytora „Epic GTA2 Map Editor" (2026-12-12)

Wersja 0.6.6602 Beta (2014), `MapEditor.exe` PE32 (Win32, 1,3 MB), SDL + SDL_image + GLEW, skybox z 6 TGA.

**Jak pobiera dane** (z continuous stringów w binarium):

- czyta `GTA2/data` i pliki `.sty` (np. `bil.sty`) — te same, których używa gra i nasz port,
- buduje **tilemapy** („Generating tilemaps…", `load_fast_tilemap`, `padded_tile_textures`),
- generuje **padded tiles** i wysyła je na GPU („Generating padded tiles… Sending to GPU"),
- ma obsługę wody (`randomize_water_tiles`, „Blend transparent tiles edges").

**Jak renderuje:**

- `gluPerspective` + `glRotatef`/`glTranslatef`/`glScalef` → **swobodna kamera 3D**, nie rzut z góry,
- „Camera Pos: (%.2f, %.2f, %.2f)" w UI potwierdza kamerę w przestrzeni,
- skybox (east/west/north/south/top), więc scena ma niebo, nie tło,
- **„Generating vertex data for flats…" i „…for non-flats…"** — czyli dokładnie to, co robi nasza ścieżka
  siatki: klocki → wierzchołki, osobno płaskie (lidy) i niepłaskie (ściany),
- GLEW + `glCreateShader`/`glCompileShader` i opcja `use_2d_render_shader` → shadery są **opcjonalne**
  i pomocnicze (2D); cieniowanie jest w większości stałej funkcji (oświetlenie, mgła, `glFogf`).

**Wniosek dla nas:** edytor jest dowodem, że z oryginalnych danych da się zbudować pełne 3D — i robi to
tą samą metodą, którą porzuciliśmy po błędzie obróconych tekstur. Ten błąd **nie jest wadą metody**, tylko
brakiem obsługi bitów `flip_and_rotation`; a ich semantyka jest **opisana w źródłach gry**:
`MapRenderer::TransformTriangleUVs` i `TransformTriangleUVsThreeSided` (mask `block_face::flip_and_rotation_mask
= 0xE000`, przypadki 0x2000…0xE000). Nie trzeba nic dekompilować — wystarczy przenieść tę tabelę do naszej siatki.

Shadery i cieniowanie: edytor ma je szczątkowe. Nasz port ma już słońce z zegara poziomu, mapę cieni PCF
i shader wody — czyli **więcej niż edytor**. Do zrobienia zostaje oświetlenie per-vertex/piksel na mapie
i cienie na geometrii mapy (mają na czym padać dopiero z siatką).

## Edytor eksportuje mapę do Blendera — i my robimy to samo w grze (2026-12-12)

`Epic GTA2 Map Editor` ma „Export map 3d model…" → **COLLADA (.dae)** z techniką Blenderową, czyli buduje
pełną geometrię mapy z oryginalnych danych. To ta sama metoda, którą mamy w silniku — i właśnie **zadziałała**:

- **Bity `flip_and_rotation` obsłużone.** Tabela z `MapRenderer::TransformTriangleUVs*` przeniesiona do
  `PortMap3DFrame::OrientUv`: 0x2000/0x4000 to dwa zwierciadła, 0x6000 oba, 0x8000 i wyżej — zamiana osi
  (obrót kafla o 90°). **Źle obrócone tekstury zniknęły** (weryfikacja zrzutem: budynki, dachy, cegły,
  trawa — wszystko z poprawną orientacją).
- **Baza kamery poprawiona**: `right = fwd × worldUp`, `up = right × fwd` — poprzednia kolejność odwracała
  `up`, przez co ziemia lądowała nad niebem.
- **Projekcja modeli = projekcja gry** (`uCam`, `uCamScale`, `uCentre`), więc model stoi dokładnie tam,
  gdzie stał sprite; ekran gry ma Y w dół, więc model jest odwracany dopiero przy przejściu do clip space.
- **TPP domyślnie rysuje mapę jako geometrię**; top-down zostaje nietknięty (sprite'y gry, zero zmian).

Zmierzone: 84 893 lidów, 64 014 ścian, 8665 batchy (po chunkowaniu), 8665 → ~1,7 tys. po cullingu.

**Weryfikacja zrzutem** (jak na screenie z edytora): kamera 11 komórek za postacią, kąt −0,30 rad — widać
ulice, płoty, elewacje budynków w oddali i postać w środku kadru. Geometria mapy odpowiada temu, co edytor
pokazuje przy „Export map 3d model…".

**Zostaje:** HUD pod warstwą 3D, kolizja kamery, NPC i ruch uliczny jako modele, podbicie skali peds
(postacie są drobne), dolny pas bez gruntu przy bardzo niskim kącie.

## Algorytmy z edytora — dekompilacja (2026-12-12)

Zdekompilowałem `MapEditor.exe` (Ghidra 12 headless, skrypt java `DumpStrings.java`/`DumpFuncs.java`;
projekt w `/tmp/gh`, wynik `/tmp/gh/decompiled.c` i `/tmp/gh/geom.c`).

**Co potwierdzone w kodzie edytora:**

- eksport to COLLADA (`.dae`) z techniką Blenderową: `FUN_0049d760` wypisuje "Generating vertex data for
  flats…" i "…for non-flats…" i dwa razy woła `FUN_0049c4e0` (zapisz siatkę) — **płaskie (lidy) i niepłaskie
  (ściany) są osobnymi zbiorami**,
- geometrię buduje `FUN_0048d840(x, y, z, …)`: dla klocka iteruje **5 ścian** (0..4 — lid + cztery boki),
  a dla każdej woła `FUN_0048cae0` z tabelami `DAT_00542388 + i*7` (wierzchołki/UV/normalna per ściana),
- UV i orientacja kafla są w tych tabelach; nasza implementacja korzysta z tabeli z **źródeł gry**
  (`TransformTriangleUVs`), która jest tą samą logiką.

**Wniosek praktyczny (wprowadzony):** ścianę rysujemy zawsze, gdy klocek ma dla niej kafel — tak robi edytor.
Wcześniej wymagałem jeszcze bitu `wall`, co zostawiało dziury w krawężnikach i uskokach.
Wierzchołki: 893 442 → **1 017 708**.

Błękitne łaty, które zostały, to komórki **bez lidu na żadnym poziomie** — gra w tych miejscach też nie ma
geometrii (u niej widać haze); u nas widać kolor nieba, bo skyboxu jeszcze nie ma.

## Do zrobienia — w kolejności

1. ✅ `models3d` loader — zrobione.
2. ✅ `models3d_gl` + zaczepienie — zrobione; zostaje **ukrycie sprite'ów** dla obiektów z modelem.
3. ⬜ **modele obiektów i pickupów**: nowy `SpriteObjectModel`/`ObjectModelExporter` w RNC2 dla 173
   sprite'ów runu MAP_OBJECT (budka telefoniczna pierwsza), eksport do `addons/models/obj_NNN.glb`.
4. ⬜ `texture_atlas.{cpp,hpp}` — atlas dzielnicy: mipmapy, anizotropia, UV z atlasu.
4. ⬜ oświetlenie per-fragment zamiast płaskiego w shaderze `models3d_gl`.",1)
6. ✅ **geometria świata** — zrobiona: mapa rysowana z klocków, z teksturami kafli.
7. ⬜ HUD nad warstwą 3D w TPP (patrz ograniczenia wyżej).
8. ⬜ kolizja kamery TPP ze ścianami.
9. ⬜ NPC i ruch uliczny jako modele.
7. ⬜ `twin_stick.cpp`: celownik wskazuje kierunek ruchu; `W` idzie na północ (na tym etapie).
8. ✅ naprawa normalnych w modelach: `bmesh.ops.recalc_face_normals` + kontrola `flipped == 0`
   na wszystkich 77 plikach, eksport z powrotem do `addons/models`.
9. ⬜ wygenerować `remaster.json` (`RemasterTool`), a potem prze-UV-ować materiały z 248×256
   i 32×64 na `atlas-bil.png` — to jest ta „większa szczegółowość".

## Później

- dynamiczne oświetlenie i cieniowanie (`port/renderer/lights_dynamic.cpp`): światła pojazdów,
  latarnie, dzień/noc — reG2 ma już `day_night` i `lights`, nowy moduł ma je zastąpić fizycznym modelem.

## Znane pułapki

- `run_in_blender.py` ze skilla nie zwraca `@@JSON@@` przy pierwszym wywołaniu — działa
  `blender -b --factory-startup --python skrypt.py -- arg`.
- Modele mają **mieszany winding**; culling musi iść z normalnych.
- `Source/` nie może się zmienić — inaczej podmiana na nowsze reG2 boli.
- `Fix16(s32)` przesuwa o 14 — podawaj **komórki**, nie raw. `Fix16(4.0f)`, nie `Fix16(4*16384)`.
- Gra w tle **bez dźwięku**: `SDL_AUDIODRIVER=dummy` (samo `SDL_VIDEODRIVER=offscreen` zostawia
  pipewire i gra próbuje grać do głośników).
- Pełny test bez okna:
  `SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy REG2_3D_SELFTEST=/tmp/selftest.txt ./reg2 --data "…/GTA2 DATA"`

## Synchronizacja z upstream reG2 — 2026-12-13

Upstream reG2 poszedł do przodu (katalog `reG2/` dostał nowe źródła, ~1115 plików). reG2-3D to kopia
z 2026-12-08, więc zsynchronizowaliśmy ją **w całości** i odtworzyliśmy haki.

**Jak**: `robocopy reG2 -> reG2-3D /E` (nadpisuje wszystko, nie kasuje plików, których upstream nie ma),
potem ręcznie odtworzone haki z tabeli w `README-3D.md`. Build: `port/CMakeLists.txt` = upstream
+ 3 pliki modułu 3D w obu listach źródeł.

**Co doszło z upstreamu** (nowe pliki): `blood_effects.*` (krew, ślady opon), `gun_fx.*` (łuski),
`glyphs.*` + `glyph_compose.*` + `languages.*` (własne glify i tłumaczenia: nl, pl, pt_BR, pt_PT, ru, tr, uk),
`hud_screen.*` (grupy rysowania HUD), `minimap_look.cpp`/`minimap_threats.cpp`,
`resources/translations/*.txt`, `port/tools/ui_translations.py` + `glyph_sheet.cpp`,
`deps.sh`/Gradle dla Androida, `--stack,8388608` dla Windows.

**Co się zepsuło przy podmianie i jak naprawione** (wszystko wykryte kompilacją, nie domysłem):

1. `PortDayNight::Hour()` — upstream usunął ją przy refaktorze zegara (`DayFraction` jest teraz w
   anonimowym namespace). Przywrócona jako hak w `day_night.hpp/.cpp`: `24.0f * DayFraction()`.
2. `GLFuncs` — upstream wyciął 8 wpisów, których sam nie używa (`glDepthMask`, `glColorMask`,
   `glDepthFunc`, `glCullFace`, `glGetTexLevelParameteriv`, `glTexParameterf`, `glGenerateMipmap`,
   `glDisableVertexAttribArray`). Moduł 3D ich używa → wpisy przywrócone do tablicy.
3. `GLRenderer::BindSceneTarget()` — teraz bierze `mTargetsSamples ? mMsFbo : mFbo`, tak jak upstreamowe
   `BindTarget()`, żeby nakładka nie ginęła w resolve MSAA (ścieżka i tak nieużywana: `PresentCached`).

**Czego upstream nie zmienił, a nas dotyczy**: `STexture` (pola `field_14_original_pixel_data_ptr`,
`field_18_pPaltData`, `field_E_width`, `field_10_height`), `mTileTextures[1024]`, `gmp_block_info`,
`block_face`, `Camera::ProjectWorldToScreen_4B90E0`, `Ped::mGraphicType`, `Player::GetCameraModePed`,
`Sprite::set_xyz_lazy`. Zmienione `Camera.cpp`, `MapRenderer.cpp`, `Draw.cpp`, `TextureCache.cpp`
doszły z nowymi ficzerami i nie kolidują z hakami.

**Weryfikacja kompilacji**: 42 jednostki translacji (cały `port/renderer/`, moduł 3D, `view`, `twin_stick`,
`day_night`, `hud_screen`, `glyphs`, `glyph_compose`, `gun_fx`, `blood_effects`, `languages`, `minimap*`,
`frame_loop`, `game_hooks` oraz `Source/{sprite,Hud,Draw,TextureCache,MapRenderer,Camera,Ped,winmain}.cpp`)
skompilowane bez błędów clangiem (`zig c++`, `-std=gnu++20`, `x86_64-linux-gnu`, flagi z `build.ninja`).
Zostało uruchomienie na maszynie z toolchainem (tabela niżej).

**Do zrobienia po tej synchronizacji**: przebudować `build-3d` i puścić selftest; oczekiwany log
`[models3d] 80 models, 196462 triangles, 0 failed` oraz w raporcie `160 frames ... 160 composites with 3D`.
Gdyby `languages.cpp` nie chciał się kompilować, to znaczy że clang jest starszy niż 19 (`__has_embed`).

## Build na Windows (MSYS2 clang64) + weryfikacja runtime — 2026-12-13

Osobny build, obok linuksowego `build-3d`: natywny clang z MSYS2 (clang 23.1.7, cmake 4.5.1, ninja 1.13.2),
SDL3 3.4.22 z pacmana, libarchive 3.8.11, unshield 1.6.2 ze źródeł. Katalog: `build-3d-win`, nic nie
dotyka `build-3d`.

```sh
pacman -S --needed mingw-w64-clang-x86_64-toolchain mingw-w64-clang-x86_64-cmake \
    mingw-w64-clang-x86_64-ninja mingw-w64-clang-x86_64-sdl3 mingw-w64-clang-x86_64-libarchive
# unshield 1.6.2: BUILD_STATIC=ON, MD5 przemianowane na unshield_MD5* (jak port/packaging/deps.sh),
# obiekty md5c dołączone do libunshield.a, instalacja do prefiksu clang64.
cmake -S port -B build-3d-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL3_DIR=/clang64/lib/cmake/SDL3 \
      -DGTA2_UPDATE_CHECK=OFF "-DCMAKE_CXX_STANDARD_LIBRARIES=-lz -luuid -lole32"
```

| obejście | dlaczego |
| --- | --- |
| `GTA2_UPDATE_CHECK=OFF` | vendored `naett_win.c` nie kompiluje się na clang 23 (`-Wint-conversion` → błąd) |
| `-luuid` | `IID_IUnknown` w `compat/src/dinput.cpp`; wersja linuksowa ma go w `compat/include/windows.h` |
| `-lz` | statyczne `libunshield.a` potrzebuje zlib (linkowana jest tylko biblioteka, bez jej zależności) |

Wynik: `build-3d-win/reg2.exe` (8,5 MB) + `SDL3.dll`. Uruchomienie: OpenGL 3.3 core na AMD RX 9070 XT,
GLSL 4.60, 2560×1440.

### Weryfikacja: modele 3D i TPP działają po aktualizacji upstreamu

```
[models3d] 80 models, 196462 triangles, 0 failed
[water] 2889 water cells, lowest level 0, 17334 vertices
[map3d] bounds (0.0 0.0 1.0)..(256.0 256.0 7.0), 1017708 vertices
[map3d] 84893 lids, 84725 walls, 8957 tile batches
[atlas] ./addons/atlases/car.rgba: 1024x502
[atlas] ./addons/atlases/ped.rgba: 1024x326
[selftest] done: 80 frames, 80 composites, 80 instances, 66 sprites hidden
```

Raport (`<plik>.report.txt`): `80 frames drawn, 80 composites with 3D, 80 model instances, 66 sprites
hidden, 80 models loaded, 196462 triangles, 2889 water cells`, `exit 0`. Zrzut klatki
(`REG2_3D_FULLSHOT`) pokazuje siatkę miasta i **model peds w swoim miejscu** — patrz `build-3d-win/shot4.png`.
Top-down bez `REG2_3D_TPP`: 90 klatek, 0 instancji, sprite'y jak dawniej, `exit 0` — brak regresji.

### Trzy realne błędy znalezione tą weryfikacją (naprawione)

1. **Modele niewidoczne w TPP.** Shader modeli rzutował **zawsze** projekcją gry (`uCam/uCamScale/uCentre`),
   a `SetLevelCamera` wołane było tylko pod `REG2_3D_LOWER_CAMERA` — więc w TPP `sCam` zostawało zerowe
   i modele lądowały poza kadrem. Dodane: `uPersp` + gałąź `ProjectWorld` z `PortShader::kCameraGlsl`
   w vertex shaderze modeli; w TPP modele idą tą samą kamerą perspektywiczną co mapa.
2. **`port/renderer/models3d.cpp` nie kompilował się na Windows** — gałąź `_WIN32` używała
   `FindFirstFileA`/`WIN32_FIND_DATAA` bez `#include <windows.h>`.
3. **Raport selftestu nie powstawał na Windows** — port przekierowuje `fopen` na `port_fopen`, które
   ścieżkę absolutną do **nieistniejącego** pliku zamienia na `data\<ścieżka>` (ochrona gier z dysku);
   nowy plik raportu tak nie powstanie. W `models3d_frame.cpp` jest `#undef fopen`: raport to ścieżka
   hosta, nie gry.

Liczby mapy różnią się od wcześniejszych notatek (ściany 64 014 → **84 725**, batche 8 665 → **8 957**),
bo licznik obejmuje teraz wszystkie kafle ścian; liczba wierzchołków zgadza się (1 017 708).

## HUD nad warstwą 3D w TPP (2026-12-13)

Do tej pory przebieg 3D prezentował się w `SwapBuffers`, czyli **po** HUD-zie — minimapa, paski i napisy
znikały. Teraz 3D komponuje się do **własnej klatki gry**, w haku `Hud::DrawGui`, czyli pod wszystkim,
co gra rysuje dalej.

- `PortModels3DGL::ComposeUnderHud()` (zastąpiło martwe `PresentCached`): `FlushPending()` → `Render()` →
  `PresentToScreen()` → `SetClipRect(pełny ekran)` → `InvalidateState()`. Kolejność jest istotna:
  flush kolejki gry **przed** przebiegiem 3D, a po nim zdjęcie cache'u stanu, żeby HUD związał własny.
- `PresentBeforeSwap()` robi teraz **tylko** ścieżkę `REG2_3D_WARP` (perspektywiczne przerzucenie klatki);
  siatki są już w klatce gry, więc nic nie zostaje do zrobienia przy swapie.
- **Orientacja**: klatka gry ma rzędy w odwrotnym porządku niż FBO przebiegu 3D (`Present` próbkuje ją
  z `mUniFlipY = 1`). Shader kompozycji dostał `uFlipY`: `-1` do celu gry, `1` do okna.
- **Scissor**: kompozycja wyłącza `GL_SCISSOR_TEST`, więc po niej wołane jest `SetClipRect(0,0,LogicalW,LogicalH)`,
  inaczej pierwszy rys HUD-u, który nie ustawia własnego prostokąta, wyszedłby nieobcięty.
- **Skala peds**: `kPedScale` 1.2 → **2.2** — rig ma 0.42 jednostki wzrostu, więc 2.2 daje ~1 komórkę,
  czyli tyle, ile sprite, który model zastępuje.

Weryfikacja (Windows, `build-3d-win`): `tpp-hud2.png` — 3D miasto + model peds z celownikiem + pełny HUD
(paski, broń, zegar, kasa, serca, minimapa, napisy, twarz). Selftest 4 waypointów: `80 frames,
80 composites, 80 model instances, exit 0`. Pauza i mapa miasta rysują się w `DrawGui` po haku, więc też
są nad 3D.

## Przepisany render 3D od zera (2026-12-13)

Stary potok TPP (`map3d`, `models3d_gl`, `scene3d`, `water3d`, `map3d_frame`, `water_frame`, `models3d_frame`)
**usuniety**. Nie byl poprawiany — zastapily go nowe pliki: `pass3d`, `world3d`, `models3d_draw`, `frame3d`,
`world3d_bake`.

### Dlaczego stary nie mogl dzialac

1. **Zle kafle.** `mTileTextures[idx]` brane wprost z indeksu klocka, bez `Gtx::GetTile()` — czyli bez remapu
   kafli, ktory robi styl dystryktu. Stad "tekstury sie popierdolily".
2. **Zle ksztalty.** Geometria wyprowadzana recznie ("lid + cztery sciany na kazdym poziomie") nie zna partial
   blocks, diagonalnych scian, spadkow ani bitow `flat`.
3. **Zle wysokosci.** Bake ustawial tylko `gZCoord`. `RenderBlockAt` czyta tez `sZCoordFp` i `gZCoordTop`, ktore
   `MapRenderer::Draw` ustawia **per poziom**. Ze starym `gZCoordTop` wszystkie dachy ladowaly na jednej
   wysokosci — dokladnie to, co widac bylo na zrzucie (budynki "zrownane z ulica").

### Jak dziala nowy

- **Bake** (raz na poziom): wszystkie klocki i poziomy przechodza przez `MapRenderer::RenderBlockAt` z wlaczonym
  przechwytywaniem. `RenderVerts` — jedno miejsce, przez ktore przechodzi kazdy prymityw mapy — zapisuje trojkat
  zamiast go rysowac: rogi w **wspolrzednych swiata** (`gTileVerts[4..7]`), UV juz po `TransformTriangleUVs`,
  tekstura to `STexture`, ktora gra by probkowala.
- Kazdy poziom ustawiany jest tym samym kodem co w `Draw()` (hak `MapRenderer::PortBeginLayer`): `gZCoord`,
  `sZCoordFp`, `gZCoordTop`, skale i odwrotnosci glebi.
- **Rysowanie**: batche po kaflu, jedna kamera perspektywiczna, swiatlo sloneczne + hemisferyczne otoczenie, mgla
  do koloru nieba, tonemap ACES (ten sam GLSL co modele). Bez cieni i bez wody — do przywrocenia osobno.
- **Kompozycja** do wlasnej klatki gry z `uFlipY = -1` (klatka gry ma rzedy odwrotnie), tuz pod HUD-em; po
  kompozycji `SetClipRect(pelny)` i zdjecie cache'u stanu, zeby HUD zwiazal swoje.

### Weryfikacja (Windows, build-3d-win)

```
[render3d] world bounds (0.0 0.0 1.0)..(256.0 256.0 7.0)
[render3d] baked 261627 triangles, 889 tiles
[render3d] world: 261627 triangles, 889 batches, 889 tiles (0 skipped), 784959 vertices
[selftest] done: 80 frames, 80 composites, 80 instances, 79 hidden   -> exit 0
```

Zrzuty: `build-3d-win/hero.png` (widok zza pleców: kamienice z dachami, chodnik, kraweznik, model ped na chodniku, HUD), `build-3d-win/top_center.png` (ped ~1 komorka, budynek z dachem na wlasciwej wysokosci),
`build-3d-win/street4.png` (poziom ulicy: elewacje z cegly, witraze, kraweznik, trawa).
Top-down bez `REG2_3D_TPP`: 60 klatek, 0 kompozycji — gra rysuje sie jak dawniej.

**Nowe przelaczniki testowe**: `REG2_3D_NOMOUSE=1` (mysz nie rusza kamery — potrzebne do zrzutow),
`REG2_3D_FLAT=1` (geometria na plasko, bez tekstur — do sprawdzania samej siatki).

## Tura 2: V, peds ze sprite'a, pogoda (2026-12-13)

### `V` nie przełączało — co było

Sprawdzone symulowanym klawiszem (`WM_KEYDOWN` do okna gry): **przełącza i piecze świat**, log
`[render3d] view: behind the back (3D)`. W praktyce zawodziły dwie rzeczy:

1. trzeba **przebudować build** (`build-3d` na Linuksie i `build-3d-win` tutaj) — stary nie ma tego kodu,
2. brak modeli (folder bez `addons`) robił wczesny `return` i **zabijał cały widok 3D** zamiast tylko modelu.
   Teraz modele są opcjonalne: świat rysuje się zawsze, bez modeli nie ma tylko ciała gracza.

### Ped: rozmiar i kolory

- Skala liczona z rysowanego sprite'a: `mpVisualShape->mHeight / 0.422`. Sprite peds to ~16–18 px, czyli
  0,25–0,28 komórki — model przy skali 2,2 był **~3× za duży** (dokładnie to, co było widać).
- Kolory materiałów próbkowane z tekstury sprite'a (`GetSpriteTexture`): okno 5×5 wokół torso / nóg / głowy /
  czubka / stóp / ramienia, najczęstszy kolor **bez czarnej obwódki**. Ważny szczegół: paleta idzie do GL jako
  bajty **R,G,B,A w kolejności little-endian**, więc kanały czytamy jako `&0xFF`, `>>8`, `>>16` — odwrotna
  kolejność dawała czarny model.
- Głowa jest w siatce (kość `Head`, materiały `ped_hair`/`ped_skin`); wcześniej „znikała", bo cały model był biały.

### Pogoda

Nowy stan w `pass3d`: `Weather` (clear / overcast / fog / rain / auto), interpolacja ≈2,5 s, cykl automatyczny co
3 min, gradientowe niebo (zenit + horyzont) rysowane przed geometrią. `REG2_3D_WEATHER` ustawia preset.
Weryfikacja: `build-3d-win/fog.png` — mleczne niebo, wyraźna mgła na dalszych budynkach, słabsze słońce.

### Plan na dalej (kolejność)

1. **Dziury w niebie** — komórki bez lidu na żadnym poziomie nie mają podłogi; dodać płaszczyznę/uzupełnienie.
2. **Cienie** (mapa cieni wróci na nowym potoku), potem **woda**.
3. **Pogoda pełna**: cząstki deszczu, skyboxy z tekstur chmur, przejścia sterowane zegarem/dystryktem.
4. Kolizja kamery, modele obiektów i NPC.

## Tura 3: kamera GTA III, koniec warstwy sprite'ów, NPC i auta jako modele (2026-12-13)

### Co było nie tak (zmierzone, nie zgadywane)

1. **Kamera za daleko.** Kadr TPP stał na 11, potem 6 komórkach od postaci. Przy skali mapy (1 komórka ≈ 5 m)
   to 33 m — widok z lotu ptaka, nie TPP. Teraz 1,9 komórki, pitch −0,18, punkt patrzenia 0,5 komórki.
2. **Kamera wchodziła w ściany i na dachy.** `FindGroundZForCoord` zwraca **dach** budynku, w którym stoi
   kamera — po dodaniu podłogi kamera wskoczyła na Z 7,35 (dach) i było widać miasto z góry. Podłogą jest teraz
   poziom stóp postaci; do tego `Clearance()` (marsz po odcinku w tył, krok 0,2, min 0,7) i `IsSolidAt()`
   (`mLid & 0x3FF`) trzymają kamerę przed ścianą.
3. **„Widać tylko cienie".** `Sprite::Draw` rysuje cień (`pgbh_DrawQuad(8576, …, diff 0xA0000000)`) **przed**
   korpusem. Korpus szedł do klatki gry jako nieprzezroczysty i kompozycja 3D go zastępowała, ale cień to quad
   z blendowaniem — lądował w kolejce i był opróżniany **po** kompozycji. Stąd czarne plamy bez postaci.
   Teraz w TPP `Sprite::Draw` kończy się od razu: ani korpusu, ani cienia.
4. **Modele NPC i aut.** Wcześniej model dostawał tylko gracz. Teraz instancja jest rejestrowana w tym samym
   wywołaniu, w którym gra rysowałaby sprite — pozycja, kąt i typ pochodzą z gry, więc **logika jest wspólna**
   dla top-downu i TPP, a różni się wyłącznie rendering.
5. **Peds: rozmiar i kolory.** Skala `sprite / 0.422` dawała 0,25 komórki (~1,1 m) — postać była za mała.
   Sprite to widok z góry pod ~45°, więc dzielimy przez `0.422 * 0.70` → ~0,4 komórki (~1,8 m). Kolory:
   pasma liczone względem **sylwetki** sprite'a (nie prostokąta) i trzy tryby wyboru (dominujący / najcieplejszy
   dla skóry / najciemniejszy czytelny dla włosów). Każda instancja ma własną paletę — na ekranie może stać
   kilku różnych NPC.
6. **Auta: pasy na karoserii.** `TEXCOORD_0` w `.glb` aut to kilkadziesiąt pikseli w jednej komórce atlasu
   (próbka koloru materiału), nie mapa UV — rysowanie tego jako tekstury dawało pasy. Auto bierze teraz trzy
   kolory ze **swojego sprite'a** (lakier / ciemne / jasne) i mapuje je po nazwie materiału.

### Weryfikacja (Windows, `build-3d-win`)

| test | wynik |
| --- | --- |
| TPP, 320 klatek, start misji | 261 653 trójkąty mapy, 889 kafli, 1 812 instancji (≈5,7 na klatkę — NPC i auta) |
| klatka TPP | miasto 3D, model gracza z głową i kolorami ze sprite'a, **zero** cieni sprite'ów, HUD na wierzchu |
| `REG2_3D_TESTMODEL=5` (auto) | karoseria, szyby, felgi — poprawne kształty i kolory |
| top-down (bez `V`) | 0 kompozycji, 0 instancji — gra rysuje swoje sprite'y nietknięte |
| `V` z klawiatury (PostMessage 0x56) | `reG2-3d.log`: `view: behind the back (3D); models 80, world 0, pass 0`, potem bake i kamera |

### Nowe przełączniki

`REG2_3D_TESTMODEL=<n>` (model przed kamerą), `REG2_3D_NOMODELS=1`, `REG2_3D_MODELDBG=1`,
`REG2_3D_FULLSHOT(_FRAME)` (zrzut klatki), log `reG2-3d.log` w katalogu danych.

### Plan na dalej

1. **Modele obiektów i pickupów** — `Sprite::Draw` obsługuje teraz też `mObject2CPtr`; potrzebny `FindObject`
   i pliki `.glb` (jest tylko `obj_0.glb`).
2. **Cienie pod modelami** (mapa cieni w nowym potoku), potem **woda**.
3. **Pogoda pełna**: cząstki deszczu, skyboxy z tekstur chmur, przejścia sterowane zegarem/dystryktem.
4. **Animacja peds** — model ma rig (15 kości, skin w pliku); teraz rysowany w bind pose.

## Tura 4: celownik, mysz, cienie i build testowy ze sprite'ami (2026-12-13)

### Celownik i sterowanie

| tryb | celownik | mysz | klawisze ruchu |
| --- | --- | --- | --- |
| TPP | zawsze środek ekranu (`mScreenPxCenterX/Y`) | obraca kamerę **i** postać (`Aim()` w trybie 3D ustawia cel na `CameraYaw()`) | w układzie kamery: W = tam, gdzie patrzy kamera |
| top-down | kierunek ruchu, gdy mysz stoi i gracz idzie na klawiszach | cel = kursor, jak w twin-sticku | jak w oryginale (ekran) |

- Postać nie jest już „przypinana" do myszy co klatkę (`pSprite->mRotation = sYaw` usunięte): obraca ją **gra**
  swoim tempem, bo cel jest ustawiany na kierunek kamery. Model czyta rotację sprite'a, więc zostaje spójny.
- W top-down `SetAim()` stawia cel 3 komórki przed postacią w kierunku klawisza, a `DrawReticle` rzutuje ten punkt
  przez `PortView::GroundToScreen` — dzięki temu znacznik jest po właściwej stronie niezależnie od osi ekranu.
- `PlayerPed()` przepuszcza teraz również tryb 3D, więc TPP działa też przy ustawieniu CONTROLS = CLASSIC.

### Cienie i oświetlenie

- Nowy przebieg `PortPass3D::BeginShadow(centre)` / `EndShadow()`: tekstra głębi 2048², FBO bez koloru
  (`glDrawBuffers(GL_NONE)`), box 60×60 komórek wokół postaci, near/far ±45 komórek wzdłuż słońca.
- Wierzchołki w obu passach rzutują przez `ProjectLight()` z `shader_common` (wspólny GLSL), więc mapa głębi
  i próbkowanie w `Shadow()` nie mogą się rozjechać.
- `UploadLight` podaje prawdziwe `uLight*` i `uShadowTexel = 1/2048`; wcześniej było tam `0`, więc cienie były
  wyłączone. `REG2_3D_SHADOWSHOT` zapisuje mapę (`.pgm`) — zweryfikowane: mapa pokazuje miasto z boku słońca.
- Kierunek słońca idzie z zegara poziomu, więc cienie są **dynamiczne w zależności od pory dnia**.
- Zmierzone: 15:00 w tym samym miejscu — z cieniami średnia jasność 65,7 / bez 77,5 (76% pikseli się różni).

### Build testowy: rendering z TPP, sprite'y zamiast modeli

- `REG2_3D_SPRITES=1` — zamiast modeli rysowane są **sprite'y gry**: `Sprite::Draw` rejestruje płaski quad
  w poziomie 3D (`PortModels3DDraw::AddSprite`), z teksturą z palety gry (`GetSpriteTexture`), obrócony jak sprite.
- `REG2_3D_TOPDOWN3D=1` — to samo plus kamera pod kątem gry (pitch −1,42 rad, 7,5 komórki, yaw 0), czyli
  **widok top-down rysowany przez potok 3D**. Służy do porównania 1:1 z obrazem gry.
- Program sprite'ów to osobny shader (quad + alpha test + to samo światło, cień i mgła).

### Weryfikacja

| test | wynik |
| --- | --- |
| TPP, klatka | celownik dokładnie w (1280, 720), postać pod nim, modele NPC/aut |
| top-down, `V` zablokowane, W/S | brak kompozytów 3D, sprite'y gry; znacznik idzie za kierunkiem klawisza |
| cienie 12:00 vs 15:00 vs 17:00 | różny układ cieni, o 17:00 dziedziniec w cieniu budynków |
| `REG2_3D_TOPDOWN3D=1` | poziom 3D z kafli, gracz jako **sprite** (głowa/ramiona z góry), HUD i celownik |
| top-down bez przełączników | 0 kompozytów, 0 instancji — obraz gry nietknięty |

### Do zrobienia dalej

1. Sprite'y w TPP powinny być billboardami (teraz są płaskie — w teście top-down to zaleta).
2. Cienie: filtr PCF większy niż 3×3, stabilizacja (snapping) boxa przy ruchu, cień pod chmurami.
3. Modele obiektów/pickupów, woda, cząstki deszczu.


## Tura 5: kamera testowa, culling, geometria, cienie, jazda (2026-12-13)

### Co poprawione

1. **Kamera testowa top-down jest zablokowana**: `REG2_3D_TOPDOWN3D=1` ustawia pitch −1,42 / 7,5 komórki / yaw 0
   **co klatkę** (wcześniej raz, więc mysz mogła ją rozjechać), mysz jest wyłączona, a `V` dalej przełącza między
   obrazem gry a tym widokiem (sprawdzone: log `view: top-down (sprites)` → `view: behind the back (3D)`).
2. **Culling**: batch kafli ma pudełko i promień; rysowanie odrzuca najpierw po frustum, potem po **linii
   widzenia** marshowanej po siatce komórek `solid` (bit na komórkę i poziom, 64 KiB, wypełniane w bake z `mLid`).
   `REG2_3D_NOCULL=1` wyłącza to do porównań.
3. **Dlaczego „brakowało" tekstur w centrum**: nie brakowało geometrii, tylko **płaszczyzna podłogi leżała na
   z = 1,0 — tej samej wysokości co lidy poziomu 0** i przy `GL_LESS` wygrywała z nimi (równa głębia odpada),
   więc całe komórki wychodziły jako płaski szary prostokąt. Płaszczyzna zjechała na z = 0,94.
   Dodatkowo bake wypisuje, ile klocków z lidem nie dało geometrii (642 z 85 657 — wszystkie o indeksie kafla 0,
   czyli puste w danych mapy).
4. **System wykrywania geometrii**: po zbudowaniu siatki raportowane są trójkąty zdegenerowane (i odrzucane),
   normalne nienależące do żadnej rodziny (osie, przekątne, spadki), UV poza kafla, wierzchołki poza siatką ósmych
   poziomu i wartości niefinite. Ostatni przebieg: 0 UV poza, 0 poza siatką, 0 niefinite, 3429 zdegenerowanych.
5. **Cienie**: przesunięcie wzdłuż normalnej w przebiegu głębi (0,04 komórki dla mapy, 0,02 dla modeli), PCF 5×5
   z mniejszym biasem i 1,25-texelowym rozrzutem — brak akne i schodków na krawędziach.
6. **Jazda w TPP**: kamera śledzi kierunek auta (`kChaseFollow = 0,09` na klatkę), więc prowadzenie nie jest na oślep;
   mysz dalej może się rozejrzeć, a widok wraca za samochód.

### Znane

- 7227 trójkątów (2,8%) ma normalną spoza rodzin — to **spadki gradientowe** (GTA2 ma 8 stopni nachylenia), metryka
  jest informacyjna, nie jest błędem.
- Sprite'y w TPP są płaskie (test build); billboardy to następny krok.


## Tura 6: dlaczego u użytkownika nie było modeli (2026-12-13)

Objaw: czarne cienie sprite'ów z top-downu i brak modeli. Przyczyna: gdy **modele się nie załadują**, stary kod
zostawiał warstwę sprite'ów gry — a kompozycja 3D wymazuje korpusy, więc zostawały tylko blendowane cienie.
Do tego modeli nie było, bo `addons` szukano wyłącznie w katalogu roboczym.

Poprawki:

1. **Warstwa sprite'ów znika zawsze**, gdy widok 3D działa. Bez modeli w jej miejsce wchodzą **billboardy ze
   sprite'ów gry** (osobny shader; widoczne z każdej strony, także z kamery TPP, gdzie płaski quad leżałby na ziemi
   i był niewidoczny).
2. **Szukanie `addons`** także w katalogu `.exe` (`SDL_GetBasePath`), a wynik jest logowany:
   `models: N from <katalog>; sprites stand in yes/no`.
3. **Stempel builda** w logu: `reG2-3D build Dec 13 2026 19:33:26` — od razu widać, czy uruchomiony plik jest świeży.
4. `PortModels3DDraw::Ensure` buduje program sprite'ów **niezależnie** od modeli (wcześniej bez modeli nie było
   żadnego programu i fallback nie mógł zadziałać).

Weryfikacja: z `addons` → `models: 80 from ./addons; sprites stand in no`, 120 instancji / 50 klatek, gracz jako
model; bez `addons` (katalog przemianowany) → `models: 0 from (none); sprites stand in yes`, gracz widoczny jako
billboard, **żadnych czarnych cieni**.


## Tura 7: modele w TPP, kafle z wycięciem, kamera za autem (2026-12-13)

1. **TPP = modele, top-down = gra.** Usunięty fallback „brak modeli → sprite'y w 3D". Gdy modeli nie ma, widok 3D
   w ogóle się nie włącza (log: `no models: the 3D view stays off`), więc nie ma czarnych cieni ani niewidzialnych
   postaci. Sprite'y w potoku 3D zostały tylko dla `REG2_3D_SPRITES` / `REG2_3D_TOPDOWN3D`.
2. **Szukanie addons**: `REG2_3D_ADDONS`, katalog gry, `..`, `./GTA2 DATA`, `../GTA2 DATA`, katalog `.exe` —
   pierwsze trafienie logowane jako `addons found under …`.
3. **Kafle z wycięciem**: flaga alfа jest brana z **flag rysowania gry** przy przechwytywaniu, batche dzielą się na
   opaque/cut-out, a shader testuje alfę tylko dla cut-outów. Latarnie, płoty i stelaże przestały być czarne.
   Ładowanie kafli zachowuje alfę palety (wcześniej wymuszało 255).
4. **Kamera za autem** liczy kierunek z **ruchu auta** (`atan2(dx, dy)` dwóch pozycji), nie z kąta sprite'a — dzięki
   temu nie ma znaczenia, w którą stronę obraca się kąt w danych, a cofanie nie obraca widoku. To usuwało też
   wrażenie „odwróconego sterowania": A skręca w lewo, bo tak robi gra, a kamera jedzie za ruchem.
5. Cykl dnia i nocy: słońce, ambient, mgła i niebo idą z `PortDayNight::Hour()` co klatkę (bez `REG2_3D_HOUR`),
   a mapa cieni jest przerysowywana z nowym kierunkiem słońca — oświetlenie jest dynamiczne.


## Tura 8: V, celownik, szukanie addons (2026-12-13)

1. **V znowu działa bez modeli**: usunięte twarde „nie włączaj 3D bez modeli". Brak modeli → billboardy ze sprite'ów
   (widok działa, nic nie znika), plus głośny log `no models under any addons folder: sprite stand-ins`.
2. **Szukanie addons jest rekurencyjne** (`PortModels3D::SearchAndLoad`, BFS do 3 poziomów od `.`, `..`, `../..`,
   katalogu gry i katalogu `.exe`). Sprawdzone: addons przeniesione do `..\deep\addons` → `addons found from ..: 80 models`.
3. **Celownik w top-down znów da się ruszać**: o „mysz jest w użyciu" decyduje **klatka ostatniego ruchu myszy**
   (`port_MouseMovedFrame`, próg 30 klatek), a nie porównywanie pozycji kursora (kwantowana pozycja czytała się jako
   „stoi" i blokowała cel). Rysowane są dwa znaczniki: celownik myszy (zawsze) i mniejszy znacznik kierunku marszu
   (tylko gdy trzymany jest klawisz ruchu) — wymaganie „W pokazuje kierunek" bez odbierania kontroli myszy.
4. Naprawiony warunek rysowania celownika: wcześniej wymagał `sMouse || sAimSteps`, więc przy pierwszym uruchomieniu
   (mysz jeszcze nieużyta, brak pada) celownik w ogóle się nie pojawiał.


## Tura 9: diagnostyka sterowania i modeli (2026-12-13)

1. **Klawisze jazdy w logu**: `drive keys` (to, czego słucha gra: `2 = left`, `3 = right`) i `drive alt keys`
   (W/S/A/D z warstwy portu). Na czystej instalacji wychodzi `left 0xCB / right 0xCD` i `left 0x1E (A) /
   right 0x20 (D)` — czyli mapowanie jest poprawne; jeśli u gracza jest inaczej, widać to od razu.
2. **`REG2_3D_STEER_INVERT=1`** zamienia dwa klawisze w rejestrze gry, bez ruszania logiki.
3. **Model auta nie jest obrócony**: sprawdzone renderem przy kącie 0 i π — przy 0 widać tył (szyba + światła
   tylne), przy π przód (maska). Dopasowanie modelu do kierunku jazdy jest poprawne.
4. **Brak modeli nie zostawia już sprite'ów 2D**: jeśli program modeli się nie zbuduje, w widoku 3D rysowane są
   **billboardy ze sprite'ów** (program sprite'ów buduje się niezależnie i wcześniej). Komunikat
   `models program failed to build: the sprites stay` trafia do logu.
5. Log startowy zawiera też `[render3d] models: N from <katalog>; sprite stand-ins no|yes` — jedno spojrzenie
   mówi, czy modele są, czy nie.


## Tura 10: skybox, dziury w kaflach, sterowanie (2026-12-13)

1. **Sterowanie w TPP**: automatyczne prowadzenie kamery za autem było źródłem wrażenia „odwróconego sterowania"
   (świat obraca się w stronę przeciwną do skrętu). Domyślnie **wyłączone**; `REG2_3D_CHASE=1` włącza.
   Klawisze są poprawne (`drive keys` w logu: left 0xCB / right 0xCD, alt A/D).
2. **Dziury w mapie**: wycięcie alfa włączało się dla każdego kafla, który gra oznaczyła flagą `COLOUR_KEY`, nawet
   gdy w jego pikselach nie było ani jednej dziury — stąd ubytki w ścianach. Teraz bake sprawdza **piksele kafla**
   i wycina tylko te, które naprawdę mają przezroczyste punkty (batche 888 → 909, czyli rozdzielone na zdrowe pary).
3. **Dynamiczny skybox**: niebo to teraz gradient + **tarcza słońca z poświatą** + **warstwa chmur** (Fbm, dryf z
   czasem), rysowane z promieni kamery, więc obraca się z widokiem. Kierunek i kolor słońca idą z zegara gry,
   zachmurzenie z pogody (clear 0.22 → rain 1.0), więc niebo zmienia się z porą dnia i pogodą.
4. Oświetlenie liczone jest dla każdej mapy z jej własnego zegara (`PortDayNight::Hour()`), a mapa cieni jest
   przerysowywana co klatkę.


## Tura 11: skinning peds, skybox, dziury, sterowanie (2026-12-13)

1. **Animacja szkieletowa**: loader czyta skin (kości, inverse bind, rest transform z drzewa węzłów) i wagi;
   shader dostaje paletę 16 macierzy i miesza pozycję/normalną. Cykl chodu proceduralny z zgięciami kolan i łokci,
   tors i głowa kołyszą. Zweryfikowane renderem — postać ma zgięte ręce i krok zamiast bind pose.
2. **Dynamiczny skybox**: gradient + tarcza słońca z poświatą + chmury Fbm dryfujące z czasem, zależne od pory dnia
   i pogody (zachmurzenie 0.22 clear → 1.0 rain).
3. **Dziury w mapie**: alfa wycinana tylko gdy kafel naprawdę ma przezroczyste piksele (909 batchy).
4. **Sterowanie**: kamera w pojeździe nie obraca się już sama (to czytało się jako odwrócone sterowanie);
   `REG2_3D_CHASE=1` włącza pościg.


## Tura 12: opcja w menu, sprite'y obiektów w 3D (2026-12-13)

1. **CHASE CAMERA jako opcja w menu** (`PortSettings::kFollowCamera`, rejestr `port_follow_camera`, domyślnie OFF,
   grupa CONTROLS). `REG2_3D_CHASE=1` zostało jako skrót do testów.
2. **Sprite'y w trybie 3D**: każdy sprite, który nie jest autem ani postacią z modelem — pickupy, latarnie, światła
   uliczne, dekoracje — jest rysowany jako **billboard ze sprite'a gry** (tekstura z palety gry, rozmiar z
   `mpVisualShape`, obrót z gry). Pojazd/postać bez modelu też dostaje billboard, więc w TPP nie ma dziur.
   Każdy sprite jest więc albo modelem, albo billboardem — warstwa 2D znika całkowicie.
3. Model regeneration (peds + 76 aut, wysoki detal) — **nie zrobione**; to osobny etap z generatorem geometrii.


## Tura 13: ekstraktor sprite'ów i atlasy (2026-12-13)

- `REG2_3D_DUMPATLAS=<folder>`: przy starcie wychodzą **wszystkie** sprite'y gry, po jednej stronie na typ
  (`car`, `ped`, `object`, `code_obj1`, `code_obj2`, `map_obj`, `user`, `font`) plus manifesty JSON z prostokątami.
  Zapis w formacie `RGBA` (magic, w, h, piksele), czytanym przez `tools/rgba_to_png.py`.
- Sprawdzone: `atlas_ped` 1024×419 (peds, bronie, efekty), `atlas_car` 1024×876, 512 wpisów każdy.
- To jest wejście dla generatora modeli: nazwy `typ_indeks_paleta` wiążą model z konkretną grafiką widoku top-down.
- Generator modeli (peds + 76 aut, wysoki detal) — następny etap, na tych atlasach.


## Tura 14: generator peds — prototyp (2026-12-13)

- `tools/peds.py`: pisze `.glb` z rigiem (16 kości, te same nazwy i proporcje), wagami, `inverseBindMatrices`
  i sześcioma materiałami peds. Model **ładuje się w grze i animuje** (sprawdzone: render w TPP).
- **Nie zainstalowany**: geometria proceduralna wyszła crudsza niż obecne, ręcznie robione pliki (763 wierzchołki,
  868 trójkątów, widoczne kanciaste dłonie i uproszczona głowa). Zostawiłem oryginały w `addons/models`,
  a skrypt jako szkielet generatora — do ponownego użycia są: rig, wagi, eksporter glTF i mapowanie materiałów.
- Wniosek na dalej: generator musi dostać lepsze kształty (pętle profili zamiast pojedynczych walców, głowa z
  profilu, dłonie jako 5 palców albo bryła z fazowaniem), albo modele robić w Blenderze, a skryptem tylko
  wyprowadzać kolory/UV z atlasów.


## Tura 15: nowe modele peds — zainstalowane (2026-12-13)

- `tools/peds.py` przepisany na **lofty** (rurki przez profile): tułów z 5 przekrojów, ręce i nogi z 3–4,
  kołnierz, głowa z żuchwą/nosem/uszymi/czapką włosów, dłonie z kciukiem, stopy z palcami.
  `ped_000/158/316.glb` po **1184 trójkąty** (było 868), 863 wierzchołki.
- Porównanie renderem (stary vs nowy, ta sama kamera): nowy ma gładki tułów, wyodrębnione ręce z dłońmi, szyję i
  głowę z detalami; stary był kanciasty. **Nowe wersje zainstalowane** w `addons/models` (obu kopiach).
- Rig bez zmian (16 kości, te same nazwy), więc animacja chodu działa jak wcześniej; kolory dalej brane ze sprite'a.


## Tura 16: remapy, atlas zniszczeń, kolor user.png (2026-12-13)

1. **`atlas_damage`** (nowa strona): wszystkie tekstury zniszczeń aut z `GetCarDamageTexture` — 64 wpisy, 1024×612.
   To wejście pod model zniszczeń (maski błotników/drzwi do nałożenia na nadwozie).
2. **Remapy (ubrania NPC, lakier aut)**: dumper iteruje 3 palety × 16 remapów, ale `GetSpriteTexture` zwraca dla
   remapu **tę samą teksturę i paletę** — warianty powstają dopiero w `Gtx::GetTruePalette`, wołanym przy rysowaniu.
   Próba wołania go w dumperze wysypała zrzut (0 stron), więc wróciłem do wersji stabilnej; rozwiązanie remapów to
   następny krok (przez `GetTruePalette` z poprawnym zakresem palet).
3. **`user.png` ma złe kolory — potwierdzone.** Porównanie: stary `addons/atlases/user.png` (1024×641) ma twarze w
   sepii, białe napisy i bezbarwne ikony; nowy `atlas_user` (1024×932) z ekstraktora pokazuje te same twarze,
   bronie i fonty w prawdziwych kolorach. Błąd był w starym pipeline, nie w dekodowaniu palety.

## Tura 17: remapy domknięte, testy bez okna, zrzuty z gry (2026-12-13)

1. **Remapy działają.** Błąd był w moim odczycie API: `palette_type` w `GetSpriteTexture` to nie numer palety
   (0–2, z czego 0 i 1 zwracają NULL), a **typ palety** (`sprites_2`, `car_remaps_3`, `ped_remaps_4`, … z
   `palette_types_enum`), a `remap` to wariant w obrębie zestawu. Dumper czyta teraz wprost
   `RemapTextureSet::GetRemappedTexture(index, remap)` z `mCarRemapTextures` / `mPedRemapTextures` /
   `mCodeObj…` / `mMapObj…` / `mUser…`, z zakresami z `mTextureCount / mRemapsPerSprite` (bez wyjścia poza
   tablicę — wcześniejszy crash był właśnie z tego) i nazywa wpisy `typ_indeks_p<prawdziwa paleta>_r<remap>`,
   gdzie paletę bierze z `Gtx::GetTruePalette(mPalType, remap)`.
   Wynik: `atlas_ped` **25 634 wpisów (24 648 z remapem, palety 3118–3170)**, `atlas_car` **3 361 (2 772,
   palety 3081–3117)** — czyli wszystkie ubrania NPC i wszystkie lakiery aut są w atlasach.
   W grze kolory i tak były już per-instancja: `frame3d` bierze `pSprite->mPaletteType, pSprite->mRemap` i to jest
   dokładnie ten sam wariant, który trafia do atlasu.
2. **Testy bez okna**: `REG2_3D_HIDDEN=1` — `ShowWindow` nic nie robi, więc okno zostaje ukryte od utworzenia
   (kontekst GL i bufor ramki są prawdziwe). Razem z `REG2_3D_MAXFRAMES` przebieg sam się kończy.
3. **Zrzuty prosto z gry**: `REG2_3D_FULLSHOT=<plik>.png` (+ `_FRAME`, `_EVERY=n` na serię). Zrzut czytany jest
   z **własnego celu renderera** (`mFbo`, `mTargetW×mTargetH`), a nie z okna — okno dostaje tylko letterboxowaną
   kopię przy prezentacji, której przy ukrytym oknie nie ma (pierwsze podejście dawało obraz 1280×720 w kącie
   2560×1440). PNG pisze zlib w grze, bez `rgba_to_png.py`.
4. **Niebo wreszcie zależy od zegara**: `EffectiveSun` brał kolor nieba tylko z pogody (`mSkyHorizon`), więc
   o 23:00 niebo było dzienne i każda dziura w mapie świeciła jak biała plama. Teraz pogoda daje odcień, zegar —
   jasność (skala z `sSun.mSky`), to samo dla `glClearColor` i gradientu nieba. Dół sfery niebieskiej (promienie
   poniżej horyzontu) jest przyciemniany, więc puste komórki mapy czytają się jako zacieniona dal, nie jako dziura.
5. **Płaszczyzna zastępcza podłogi nie rysowała się — naprawione.** `REG2_3D_FLOORDBG=1` (kolor czerwony) nie
   zostawiał ani jednego czerwonego piksela: quad `kFloorZ = 0.94` szedł bez własnego VAO, na stanie po rendererze
   gry, gdzie nasze atrybuty nie są włączone. Teraz ma własny `sGroundVao` z ustawionymi wskaźnikami i po naprawie
   zakrywa dokładnie te miejsca, w których wcześniej świeciło niebo.
6. **Skąd te dziury w ogóle są**: widok top-down pokazuje w tym miejscu **sufit** (drewniany z napisem „RE-VERSE"),
   a kamera TPP stoi pod nim. Nasz bake bierze z każdej komórki to, co rysuje renderer gry (czyli wierzch), więc
   podłogi pod dachem nie ma w siatce. Do zrobienia osobno: dla komórek z dachem nad kamerą dorysować poziom
   niżej. Płaszczyzna zastępcza to na razie zaślepka, ale już nie świeci.


## Tura 18: culling ścian, atlasy z poprawnymi kolorami, stany i skalowanie (2026-12-13)

1. **Culling przepisany na bryłę widoku.** Stara wersja testowała **środek** batcha względem stożka kamery, więc
   ściana biegnąca przez pół ekranu (środek poza stożkiem) i podłoga, na której stoi kamera, wypadały z rysowania —
   stąd brakujące ściany. Teraz batch jest odrzucany tylko wtedy, gdy **wszystkie osiem narożników** jego pudełka
   leży poza jedną z pięciu płaszczyzn widoku (bliska, lewa, prawa, góra, dół). Dodatkowo **odcinanie linią
   widzenia jest domyślnie wyłączone** (`REG2_3D_OCCLUDE=1` włącza): panel ściany leży w komórce, która jest
   „solid", więc ray do jego środka kończył się w jego własnej komórce i ściana cullowała sama siebie.
   Wynik w logu: `culling: 610 batches drawn, 296 dropped by the camera test` (wcześniej 752/154 — mniej rysowania,
   ale bez znikających ścian).
2. **Atlasy z poprawnymi kolorami, warianty, stany.** Nowy `tools/build_atlases.py` bierze zrzut z gry
   (`REG2_3D_DUMPATLAS`, kolory takie, jakie sample'uje renderer) i buduje zestaw do `addons/atlases`:
   - **osobne runy dla stanów**: `ped_stand` (16 768 wpisów) i `ped_lie` (8 866) — leżący/martwy NPC nie miesza się
     z klatkami stojącego, więc da się z nich brać wzrost i sylwetkę; `car_body` (3 265), `car_door` (96, otwarte
     drzwi) i `damage` (64 maski zniszczeń),
   - `state` = pozycja klatki w bloku ósemki (klatka animacji, którą gra odtwarza), `pose` = `stand|lie|body|door`,
   - każdy wpis ma `palette` i `remap`, więc ubrania NPC i lakiery aut są rozróżnialne bez porównywania pikseli,
   - **skalowanie w górę 2×** (Lanczos) stron `ped_*`, `car_*`, `damage` — z tych tekstur powstają modele; pozostałe
     strony (font, user, code_obj, map_obj) zostają w 1× jako materiał odniesienia,
   - duplikaty (ta sama grafika pod wieloma paletami) są składane raz i wpisy wskazują ten sam prostokąt.
   Strony `ped.rgba` / `car.rgba`, które ładuje pass 3D, są pisane z bazy (paleta 2, remap 0) w 1× — tekstura
   większa niż limit sterownika po prostu by się nie wczytała.
   Zestaw podmieniony w `build-3d-win/addons/atlases` i `GTA2 DATA/addons/atlases` (13 manifestów, 35 PNG, 2 RGBA).
3. **Weryfikacja**: `ped_stand.png` pokazuje peds w różnych ubraniach (różowe, niebieskie, oliwkowe, purpurowe,
   zielone) w 2×; gra po podmianie ładuje `car.rgba 1024x788` i `ped.rgba 1024x336` i renderuje TPP bez zmian.

## Tura 19: plan następnych kroków (2026-12-13)

- Nowy `PLAN-3D.md` z kolejnością prac. Priorytet: **tekstury ścian w TPP** — diagnoza użytkownika jest trafna i
  potwierdza się w kodzie: top-down rysuje **jeden kafelek naraz przez wspólną teksturę 128×128**
  (`TextureCache::mpSharedTexture`, 0x1544), przepinaną na inne dane przy każdym kafelku. W pamięci GPU jest więc
  tylko to, o co poprosił widok z góry; pionowe ściany i wnętrza nie są rysowane, więc ich tekstury nigdy nie
  trafiają do GPU. Plan: własny cache kafelków (`tiles3d`), zestaw potrzebny w klatce z bake'a, streaming z
  budżetem i LRU, materiał zamiast białej tekstury do czasu wgrania, diagnostyka `tiles: resident/missing/unresolved`.
- Dalej w planie: culling (dokończenie: batch per rejon zamiast per tekstura, occlusion po pudełkach, `CULLDBG`),
  podłoga pod dachem, generator modeli aut (warianty lakieru, drzwi, zniszczenia z `damage`), modele peds ze
  stanów `ped_stand`/`ped_lie` i klatek `state`, pomiar wydajności i porządek w `build-3d-win`.

## Tura 20: pomiar kafelków — hipoteza „brakuje tekstur” obalona (2026-12-13)

- Doszła diagnostyka kafelków w `world3d`: licznik wgranych/nieRozwiązanych/jednokolorowych batchy oraz
  `REG2_3D_TILEDBG=1` (tekstura, rozmiar, pierwszy piksel, pudełko, `vert`) na batch.
- **Pomiar:** `[render3d] tiles: 906 uploaded, 0 unresolved, 3 flat, 559 of 906 batches are vertical`.
  Czyli każda tekstura, do której odwołuje się geometria (559 batchy to ściany — pionowe), **jest w GPU**; żadnej nie
  brakuje, jednokolorowe są 3. Streaming kafelków sam z siebie nie naprawi brakujących ścian.
- Batche mają pudełka na całą mapę (`6,56,2 .. 244,181,4`), bo grupują wierzchołki jednej tekstury z całego poziomu —
  to potwierdza potrzebę podziału na klastry (culling prawie nic nie odrzuca).
- **Zmieniona kolejność w `PLAN-3D.md`**: główny podejrzany to teraz **przypisanie tekstury do ściany w capture**
  (`PortBeginLayer`/`RenderVerts` biorą teksturę z bieżącego stanu warstwy). Krok 1: zapisywać kafelkowy indeks
  z bloku razem z wierzchołkami i brać teksturę z indeksu. Cache z LRU (streaming) zostaje jako punkt 3 — potrzebny,
  bo 906 tekstur leży w GPU na stałe i nikt ich nie eksmituje.

## Tura 21: kafelki zmierzone, podejrzany odrzucony, płaszczyzny per poziom (2026-12-13)

1. **Capture bierze teksturę z konkretnego prymitywu**, nie z „bieżącego stanu warstwy” — w `RenderVerts` do
   `PortWorld3D::CaptureTriangle` idzie `pTexture` z wywołania rysowania. Hipoteza z tury 20 upada: tekstury ścian
   są właściwe, co potwierdza pomiar (`0 unresolved`). **Problem nie jest w tekstrach ani w cullingu.**
2. **Zrzut przy `REG2_3D_YAW=90` pokazuje, gdzie naprawdę są dziury**: duży szary obszar tuż obok gracza to
   **zastępcza płaszczyzna podłogi**, nie niebo — czyli w tym miejscu bake nie ma kafelków podłogi.
3. Przyczyna: renderer gry **kończy rysowanie bloku na pierwszej widocznej powierzchni**. Dla komórki pod dachem
   zwraca sam dach i nie schodzi do poziomu 0, więc podłoga wnętrza nigdy nie trafia do siatki. To jest to samo, co
   punkt 3 planu („podłoga pod dachem”), tylko nazwane po stronie renderera, nie danych mapy.
4. **Zrobione**: zamiast jednej płaszczyzny zastępczej jest **po jednej na każdy z 8 poziomów** (`z = poziom + 0,94`,
   48 wierzchołków w jednym VBO). Kamera pod dachem widzi teraz płaszczyznę swojego poziomu, a nie niebo — dziura
   przestaje świecić, ale nadal nie ma tam prawdziwej podłogi.
5. **Następny krok (nowy punkt 3a w planie)**: wymusić w bake capture **wszystkich poziomów bloku** — przy przejściu
   bloku wołać `RenderBlockAt` dla poziomu 0..7 nawet gdy wyższy poziom ma dach (np. przez tymczasowe wyzerowanie
   flagi „widoczne z góry” dla poziomów nad docelowym), a potem złączyć: dach zostaje, podłoga wnętrza dochodzi.

## Tura 22: pomiar bake per poziom — podłogi są, dziury to „void” mapy (2026-12-13)

- Doszedł licznik trójkątów **per poziom** w bake:
  `level 0: 5382, 1: 79260, 2: 51634, 3: 50541, 4: 36016, 5: 22332, 6: 13188, 7: 0` oraz
  `geometry check: 85657 lidded blocks, 624 without geometry (0,7 %), 20687 faces without geometry, 12481 empty
  cells, 258353 triangles`.
- Wniosek: **bake jest kompletny** — poziom 7 nie ma nic (mapa go nie używa), poziom 0 to baza pod jezdnią, a
  powierzchnia ulic i dziedzińców to **poziom 1** (lid rysowany na z=2). To zgadza się z kamerą na z≈2,8.
- Szare pole obok gracza to więc **komórki bez lidu na poziomie 1** — w top-downie gra wypełnia je własnym tłem.
  To nie brak streamingu ani cullingu: w tych komórkach po prostu nie ma kafelka. Zastępcza płaszczyzna ma je
  pokrywać, ale jej kolor (jasny szary) czyta się jak brak tekstury.
- Następny krok: **void w kolorze tła gry** — zamiast jednego szarego koloru wziąć kolor tła, którym gra rysuje puste
  komórki (`Draw`/clear top-downu), i przyciemniać go z odległością; opcjonalnie kafelkowanie ostatnim znanym
  kafelkiem z sąsiedztwa komórki. Kryterium: puste komórki wyglądają jak tło top-downu, nie jak dziura.

## Tura 23: „void” przestał wyglądać jak dziura (2026-12-13)

- Płaszczyzna zastępcza (pusta komórka mapy) dostaje **ziarno** w shaderze (`uFlat`): kolor modulowany hashem
  pozycji (`vUv * 512`, zakres 0,78–1,22) i przepuszczony przez `FogAndFade`, więc czyta się jak beton/asfalt w dali,
  a nie jak płaski szary panel; w oddali zlewa się z mgłą.
- Sprawdzone zrzutem `dumped/void1.png` (`YAW=90`, godz. 12): obszar bez lidu na poziomie 1 wygląda teraz jak
  nawierzchnia, nie jak brak tekstury.
- Nadal to zaślepka: docelowo (plan pkt 3) puste komórki mają brać kafelek z sąsiedztwa albo kolor tła top-downu.

## Tura 24: puste komórki wybrukowane prawdziwym kafelkiem (2026-12-13)

- Bake wybiera **największy płaski batch poziomu** (droga/dziedziniec) i jego tekstura staje się nawierzchnią
  płaszczyzny zastępczej: `sVoidTexture`, UV płaszczyzny `0..256` (jeden kafelek na komórkę, `GL_REPEAT`).
  Gdy takiego batcha nie ma — powrót do płaskiego cienia z ziarnem.
- Log: `[render3d] void paving: a real road tile`.
- Efekt (`dumped/void2.png`, `YAW=90`, 12:00): obszar bez lidu wygląda jak betonowa nawierzchnia z fugami, nie jak
  szary panel ani jak brak tekstury.
- Zostaje do zrobienia (plan pkt 3): brać kafelek **z sąsiedztwa konkretnej komórki**, a nie jeden dla całej mapy —
  wtedy płyty chodnikowe i asfalt będą się zgadzać z tym, co obok.

## Tura 25: brukowanie pustych komórek z sąsiedztwa — wycofane do debugowania (2026-12-13)

- Zrobione: bake przy pustej komórce (`mLid == 0`, brak geometrii) dokłada quad z teksturą **sąsiedniego kafelka**
  (`prevTexture` z ostatniej komórki, która dała geometrię), na `z = poziom + 0,97`.
- **Nie wyszło**: przy włączonym brukowaniu obraz dostawał zduplikowany sufit (płaszczyzny w poziomach 2–6 nad
  kamerą) i build kończył się naruszeniem dostępu po poziomie 1. Dodany warunek „tylko nad komórką z lidem” zmniejszył
  liczbę z 2914 do 240, ale crash pozostał — przyczyna nieustalona.
- **Stan dostawy**: brukowanie **wyłączone domyślnie** (`REG2_3D_PAVECELLS=1` włącza), działa za to płaszczyzna z
  kafelkiem drogowym z tury 24. Brak crasha i brak zduplikowanego sufitu potwierdzony zrzutem (`dumped/void5.png`).
- Do zrobienia: ustalić źródło crasha (podejrzenie: `prevTexture` ze `GetTexture()` nie jest tym samym obiektem, co
  klucz w `sByTexture`, więc batch powstaje z teksturą, której loader nie zna) i dopiero wtedy włączyć ponownie.

## Tura 26: brukowanie pustych komórek działa — tylko poziom chodzenia (2026-12-13)

- Źródło crasha i „zduplikowanego sufitu” z tury 25: brukowane były **wszystkie poziomy**. Ograniczenie do
  **poziomu 1** (powierzchnia ulic/dziedzińców, na której stoi kamera) usuwa jedno i drugie: `bake level 1: 79740
  triangles, 240 empty cells paved from a neighbour`, brak crasha.
- Puste komórki dostają quad z teksturą **sąsiedniego kafelka** (`prevTexture` z ostatniej komórki z geometrią,
  `GetTexture(mLid)` z cache gry), na `z = poziom + 0,97`; reszta mapy dalej korzysta z płaszczyzny poziomu.
- Efekt (`dumped/pave2.png`): obszar bez lidu wygląda jak betonowa płyta placu z fugami, zgodna z nawierzchnią obok.
- Włączone **domyślnie**, wyłącza `REG2_3D_NOPAVECELLS=1`. Do zrobienia później: brukowanie wyższych poziomów
  wymaga warunku „widoczne z kamery” (dziś daje lustrzane płaszczyzny nad dachem).

## Tura 27: batche pocięte na obszary 16×16 — culling zaczyna działać (2026-12-13)

- `world3d` dzieli teraz wierzchołki każdego kafelka na **obszary 16×16 komórek** (`kClusterShift = 4`) i tworzy
  osobny batch na obszar (`batchOf(...)`). Wcześniej batch obejmował cały poziom, więc pudełko było wielkości mapy i
  test kamery nie mógł nic odrzucić.
- Pomiar: `world: 258833 triangles, 907 batches, 907 tiles` → po podziale **16 659 batchy**, z czego
  `culling: 5043 drawn, 11616 dropped (70 %)`.
- Obraz bez zmian (zrzut `dumped/cluster1.png`): tekstury ścian, modele peds, wybrukowany void — nic nie zniknęło.
- Koszt: ~5 tys. draw calli na przebieg widoku (plus shadow pass). Następny krok: przyciąć shadow pass do pudełka
  światła i zmierzyć klatki (`REG2_3D_STATS`), ewentualnie powiększyć obszar do 32×32, jeśli draw calle zaczną
  dominować.

## Tura 28: shadow pass przycięty do zasięgu mapy cieni (2026-12-13)

- Przebieg słońca nie rysuje już wszystkich batchy: batch odpada, gdy jego **pudełko** jest dalej niż 45 komórek od
  kamery (`kShadowReach`), bo dalej nic nie trafi do mapy cieni. Licznik w logu rozróżnia przebiegi:
  `culling (sun): 2011 batches drawn, 14648 dropped` (88 % mniej pracy niż 16 659).
- Przebieg widoku bez zmian: `culling: 5043 drawn, 11616 dropped`.
- Obraz i cienie bez zmian (zrzut `dumped/shadowcull.png`).
- Do zrobienia: dokładniejsze pudełko światła (z `LightCentre`/`LightExtent` w `pass3d`) zamiast promienia 45,
  oraz `REG2_3D_STATS` z czasami, żeby ocenić, czy 5 tys. draw calli widoku to już problem.

## Tura 29: pomiar kosztu rysowania, obszary 32×32 (2026-12-13)

- `REG2_3D_STATS=1` mierzy teraz faktyczny koszt przebiegu widoku:
  `stats: world draw X ms/frame, N batches/frame` co 60 klatek.
- Pomiar dla obszarów **16×16**: 8,4–9,1 ms/klatkę przy 5043 batchach — czyli ~50 % budżetu 60 fps na samo rysowanie
  miasta. Draw calle, nie trójkąty, były wąskim gardłem.
- Zmiana `kClusterShift` 4 → **5 (obszary 32×32)**: **4,7–5,4 ms/klatkę**, 2927 batchy (spadek ~45 %),
  `culling (sun): 1318 drawn, 7604 dropped`. Obraz bez zmian (`dumped/cluster32.png`).
- Uwaga: przy `MAXFRAMES=260` jeden przebieg skończył się naruszeniem dostępu (nie powtórzył się przy 120 klatkach) —
  do zbadania osobno, nie wygląda na związek ze statystykami.

## Tura 30: naprawiony przerywany crash (wyciek GPU przy ponownym bake) (2026-12-13)

- Crash z tury 29 odtworzony: kończył się **zaraz po `world bounds`**, czyli wewnątrz `Build()`, i tylko przy dłuższych
  przebiegach.
- Przyczyna: `Reset()` czyścił listy batchy i tekstur, ale **nie zwalniał obiektów GPU** (`glDeleteBuffers` /
  `glDeleteTextures`) i pomijał `sBatchAlpha.clear()`. Każde ponowne bake (zmiana mapy/dzielnicy) dokładało kolejne
  tysiące VBO i tekstur, aż sterownik przestawał je przyjmować.
- Naprawione: `Reset()` zwalnia VBO i tekstury poprzedniego bake'a (`sGl` zapamiętany przy `Build`) i czyści wszystkie
  równoległe tablice.
- Weryfikacja: przebieg **400 klatek** kończy się czysto (`EXIT=0`); wcześniej 260 klatek dawało naruszenie dostępu.

## Tura 31: próba „punchy” kolorystyki — wycofana (2026-12-13)

- Cel: TPP wygląda płasko wobec top-downu. Próba 1: albedo bez `ToLinear`/`Tonemap` — wyszło **za ciemno i zielono**
  (Shade oczekuje liniowego albedo). Próba 2: zostać przy obecnym pipeline i podkręcić nasycenie/kontrast po
  `ToSrgb` — przebieg skończył się naruszeniem dostępu (–1073741819), nie udało się zweryfikować obrazu.
- **Stan dostawy**: shader wrócił do wersji wyjściowej, przebieg 140 klatek czysty (`EXIT=0`).
- Wniosek na następną turę: nie zgadywać parametrów. Najpierw **harness porównawczy**: ten sam kadr w top-downie i w
  TPP (`REG2_3D_FULLSHOT`), potem policzyć średnią jasność i nasycenie obu obrazów (histogram w HSV) i dopiero
  dobierać ekspozycję/nasycenie/tonemap tak, żeby TPP trafił w wartości top-downu.

## Tura 32: kolorystyka TPP zmierzona i dopasowana do top-downu (2026-12-13)

Pomiar zamiast oka: ten sam kadr w top-downie i w TPP (`REG2_3D_FULLSHOT`), obszar świata (bez HUD i Napisu),
statystyki HSV na 256×144.

| obraz | jasność (V) | nasycenie (S) | RGB |
| --- | --- | --- | --- |
| top-down | 0,252 | **0,209** | 61,1 / 60,4 / 54,7 |
| TPP (przed) | 0,234 | **0,072** | 56,5 / 57,5 / 58,3 |
| TPP (po 1. iteracji, S=2,35) | 0,254 | 0,157 | 59,9 / 59,9 / 60,3 |
| TPP (po 2. iteracji, S=3,10) | 0,268 | **0,220** | 58,6 / 60,7 / 62,0 |

- Przyczyna „płaskości”: nasycenie TPP było **3× niższe** niż w top-downie (0,07 vs 0,21) — pipeline
  `ToLinear → Shade → Tonemap` wyprasowywał kolory, mimo że kafelki mają własne cieniowanie w pikselach.
- W shaderze świata, po `ToSrgb`, doszła korekta: podniesienie nasycenia (`mix(luma, kolor, 3,10)`) i ciepły tint
  `(1,07, 1,01, 0,93)`. Nasycenie TPP 0,220 vs 0,209 top-downu, jasność 0,268 vs 0,252.
- Zrzuty: `dumped/cmp_top.png`, `dumped/cmp_tpp3.png`.
- Uwaga: pomiar obejmuje różną treść (TPP widzi więcej nieba), więc RGB nadal wychodzi chłodniejsze — następny krok
  to maska „tylko geometria świata” (pomiń piksele nieba), żeby dopasować też balans barw.

## Tura 33: balans barw TPP dopasowany (maska „tylko materiał”) (2026-12-13)

Pomiar z maską `V < 0,55` (pomija niebo i jasne tło, czyli porównuje sam materiał):

| obraz | V | S | RGB | R−B |
| --- | --- | --- | --- | --- |
| top-down | 0,212 | 0,219 | 52,1 / 50,1 / 44,3 | 7,8 |
| TPP przed tym krokiem | 0,205 | 0,214 | 48,0 / 46,1 / 45,0 | 2,9 |
| TPP po korekcie tinta | 0,237 | 0,229 | 56,2 / 55,0 / 50,3 | 5,9 |

- Nasycenie i jasność były już zgodne; brakowało **ciepła** — top-down ma wyraźny bias R>G>B (7,8), TPP był prawie
  neutralny (2,9).
- Korekta w shaderze: tint `(1,10, 1,03, 0,88)` po podniesieniu nasycenia. Bias ciepła 5,9 vs 7,8 (różnica ~25 %),
  jasność 0,237 vs 0,212 — w granicach różnicy treści kadru (TPP widzi inne fragmenty miasta).
- Zrzuty: `dumped/cmp_top.png`, `dumped/cmp_tpp4.png`. Do dalszego strojenia zostałoby ~0,95 ekspozycji.

## Tura 34: shadow pass przycięty do pudełka światła (2026-12-13)

- Zamiast promienia 45 od kamery przebieg słońca używa **rzeczywistego pudełka mapy cieni**:
  `PortPass3D::ShadowCentre()` / `ShadowExtent()` (`kShadowExtent = 30`, +8 marginesu na wysokie ściany wpadające
  z zewnątrz). Batch odpada, gdy jego pudełko leży poza tym zasięgiem.
- Pomiar: `culling (sun): 971 drawn, 7951 dropped` (było 1318/7604), `world draw 4,9 ms/klatkę` (było ~5,0–5,4).
- Przy okazji: definicje akcesorów musiały wyjść z anonimowego namespace, inaczej linker ich nie widział
  (`undefined symbol PortPass3D::ShadowCentre`).

## Tura 35: ekspozycja — próba wycofana, pomiar wymaga stałego zegara (2026-12-13)

- Próba zejścia z jasnością (tint 0,99/0,93/0,79) **pogorszyła** wynik: R−B spadło z 5,9 do 1,5 przy prawie
  niezmienionej jasności (0,233 vs 0,237).
- Przyczyna: każdy przebieg startuje o **innej godzinie gry**, a słońce i niebo zależą od zegara — porównania między
  przebiegami są obarczone zmienną, której nie kontroluję.
- **Stan**: tint wrócił do zmierzonej wersji `(1,10, 1,03, 0,88)` (S 0,229 vs 0,219; R−B 5,9 vs 7,8), przebieg
  kontrolny 130 klatek czysty (`EXIT=0`).
- Warunek dalszego strojenia koloru (dopisany do planu): **stały zegar** `REG2_3D_HOUR` i stała pogoda
  (`REG2_3D_WEATHER=clear`) w obu klatkach porównawczych, inaczej mierzy się szum, nie różnicę.

## Tura 36: kolorystyka TPP dopasowana do top-downu na kontrolowanej parze klatek (2026-12-13/14)

Warunek z tury 35 spełniony: **stały zegar** `REG2_3D_HOUR=12`, `REG2_3D_WEATHER=clear`, ten sam punkt, maska
`V < 0,55` (tylko materiał).

| obraz | V | S | RGB | R−B |
| --- | --- | --- | --- | --- |
| top-down (referencja) | 0,212 | 0,219 | 52,1 / 50,1 / 44,3 | 7,8 |
| TPP przed strojeniem | 0,270 | 0,287 | 66,1 / 60,2 / 50,8 | 15,2 |
| **TPP po strojeniu** | **0,215** | **0,204** | **52,1 / 49,5 / 46,0** | **6,0** |

- Wnioski z pomiaru: przy stałym zegarze TPP było **za jasne, za nasycone i za ciepłe** — poprzednie „dopasowanie”
  mierzyło różne godziny gry i było przypadkowe.
- Nowe wartości w shaderze świata: `mix(luma, outv, 2.40)` (nasycenie) i tint `(0.84, 0.81, 0.75)` (ekspozycja
  i ciepło). Jasność trafiona dokładnie (0,215 vs 0,212), nasycenie 0,204 vs 0,219, ciepło 6,0 vs 7,8.
- Zrzuty: `dumped/ctl_top.png` (referencja) i `dumped/ctl_tpp2.png`.
- Procedura na przyszłość (do planu): każdą zmianę koloru/oświetlenia oceniać **tylko** na parze klatek z
  `HOUR=12`, `WEATHER=clear`, maska `V < 0,55`; inaczej wynik jest losowy.

## Tura 37: tekstura sprite'a na modelu w czasie rzeczywistym (2026-12-13/14)

- Funkcja **już istniała i działa**: `PortModels3DDraw::SpriteTexture(gl, pKey)` bierze sprite z pamięci gry przez
  loader (`LoadSpritePixels`, czyli `STexture` + paleta + remap tej instancji), wgrywa ją do GL i trzyma w cache
  `key → GLuint`. Żadnych plików assetów po drodze.
- Podłączone do **modeli**: przy rysowaniu instancji, jeśli `mSpriteKey` jest ustawiony, wiązana jest ta tekstura
  zamiast arkusza (`sSheets`), więc model dostaje teksturę swojego sprite'a w locie.
- **Domyślnie wyłączone** (`REG2_3D_SPRITETEX=1` włącza): przy włączonym trybie przebieg kończył się naruszeniem
  dostępu (–1073741819) — najprawdopodobniej loader sprite'ów jest wołany z pętli rysowania dla kluczy, których ścieżka
  billboardowa wcześniej nie dotykała. Z wyłączonym trybem: 130 klatek, `EXIT=0`.
- Do zrobienia: ustalić, które `mSpriteKey` wywalają loader (log klucza przed wywołaniem), i wtedy włączyć domyślnie.

## Tura 38: crash nie pochodzi z tekstury sprite'a (2026-12-13/14)

- Do `SpriteTexture` doszedł log klucza (`REG2_3D_SPRITETEXDBG=1`).
- Przebieg z `REG2_3D_SPRITETEX=1` **nie wypisał ani jednego `[spritetex] key …`** i skończył się
  –1073741819 → do wywołania loadera w ogóle nie doszło, więc naruszenie dostępu jest **gdzie indziej**.
- To ten sam przerywany crash, który pojawiał się już bez tej funkcji (tura 31: 130 klatek, tura 29: 260 klatek) —
  najpewniej przy przejściu mapy/dzielnicy. Wniosek: nie da się go przypisać funkcji, dopóki nie ma zrzutu stosu.
- **Do zrobienia (najwyższy priorytet techniczny)**: build diagnostyczny z **ASAN** (clang64 wspiera
  `-fsanitize=address` na Windows) albo minidump z `MiniDumpWriteDump` w handlerze wyjątku; wtedy crash pokaże plik
  i linię zamiast samego kodu błędu.
- Stan dostawy: funkcja `SpriteTexture` na modelach zostaje (opt-in `REG2_3D_SPRITETEX=1`), log kluczy zostaje pod
  `REG2_3D_SPRITETEXDBG=1`, przebieg domyślny 130 klatek czysty (`EXIT=0`).

## Tura 39: filtr wyjątków + przyczyna przerywanego crasha (2026-12-14)

1. **Filtr wyjątków** (`main.cpp`): `SetUnhandledExceptionFilter` loguje kod wyjątku, adres i **stos**
   (`CaptureStackBackTrace`, 32 ramki) do logu, zanim proces padnie. Build z symbolami: `build-3d-dbg`
   (`RelWithDebInfo`, exe 52 MB). Bez tego crash dawał tylko `-1073741819`.
2. **Ustalone**: naruszenie dostępu (`0xc0000005`) następuje **w DLL poza naszym modułem** (adresy 0x7FF7…/0x7FFA…,
   nie w `reg2.exe` przy 0x140000000+) — czyli w sterowniku/SDL, wywołane z naszego rysowania. To nie błąd wskaźnika
   w kodzie gry, tylko **użycie skasowanego obiektu GL**.
3. **Przyczyna i naprawa**: `Reset()` (przy zmianie mapy) kasował tekstury batchy, ale zostawiał **`sVoidTexture`** —
   identyfikator wybrukowanej podłogi. Pierwszy przebieg po zmianie mapy wiązał skasowaną nazwę w przebiegu podłogi
   i sterownik się wywalał. Teraz `Reset()` zeruje `sVoidTexture`.
4. **Weryfikacja**: 420 klatek z `REG2_3D_SPRITETEX=1` → `no crash`, `EXIT=0`.
5. Przy okazji potwierdzone: tekstura sprite'a na modelach (`SpriteTexture`) nie była źródłem crasha — log kluczy
   pokazywał, że do loadera w ogóle nie dochodziło.

## Tura 40: dokumentacja oddania pracy (2026-12-14)

- Nowy **`HANDOFF-3D.md`** — punkt startowy dla nowej sesji: gdzie co leży, komendy builda (`build-3d` Release,
  `build-3d-dbg` z symbolami), procedura testu bez okna + zrzut z gry, pełny stan rzeczy (co działa, z liczbami),
  tabela **wyłączonych przełączników z powodami**, kolejność 7 kolejnych zadań z kryteriami oraz zasady pracy
  (pomiar przed zmianą, para klatek `HOUR=12`/`clear`, log zamiast domysłów).
- `PLAN-3D.md` dostał na górze odesłanie do handoffu; szczegóły i kryteria akceptacji zostają w planie.
- Stan dostawy: `build-3d-win\reg2.exe` + DLL-e + `addons` (80 modeli, atlasy 2×), `GTA2 DATA\reg2.exe` ten sam
  build. Ostatni przebieg kontrolny: 420 klatek, `EXIT=0`, `world draw ~4,9 ms`, `culling (sun): 971/7951`.

## Tura 41: przenośność na Linuksa + końcowa weryfikacja (2026-12-14)

- **`pass3d.cpp`**: `_stricmp` (MSVC) zastąpiony porównaniem znak-po-znaku przy wykrywaniu `.png`.
- **`main.cpp`**: filtr wyjątków pod `#if defined(_WIN32)` (na Linuksie: `gdb` / `-fsanitize=address`); poprawione
  `\\n` na `\n` w logu crasha (wcześniej linie się sklejały).
- Przebieg kontrolny po zmianach: zrzut klatki zapisany poprawnie, ale proces **czasem** kończy się naruszeniem
  dostępu już po `exit() called before the game returned` — czyli w sprzątaniu przy wyjściu, nie w rysowaniu.
  Ten sam objaw bez naszych przełączników (140 klatek → crash, 420 klatek → `EXIT=0`). Odnotowane w handoffie jako
  znany problem do złapania na Linuksie przez ASAN.
- `HANDOFF-3D.md` dostał sekcję **„Przenośność: build na Linuksie”**: co już naprawione, co zostaje
  (`-lz -luuid -lole32` tylko dla Windows, `window.cpp`/`kernel.cpp` Win32, ścieżki danych, `python3`).

## Tura 42: build na Linuksie + przyczyna crasha przy wyjściu (2026-12-14)

- **Build na Linuksie działa**: `build-3d-linux`, clang 23 + lld, SDL3 3.4.22, Mesa 26.3 (Radeon RX 9070 XT).
  Trzy poprawki przenośności:
  1. `renderer/world3d.hpp`, `renderer/world3d_capture.hpp` — `size_t` bez `#include <stddef.h>`; MSVC ciągnął go
     przypadkiem, clang nie.
  2. `compat/src/pad.cpp` — `port_ControlKey`/`port_AltControlKey` definiowane jako `DWORD`, deklarowane w
     `port_platform.hpp` jako `unsigned long`; na Linuksie (`__LP64__`) `DWORD` to `unsigned int`, więc to była
     kolizja „funkcje różniące się tylko typem zwracanym”. Definicje są teraz `unsigned long`, jak deklaracje
     (na Windows oba typy to `unsigned long`).
  3. `port/CMakeLists.txt` — zlib: `pass3d.cpp` (zrzut PNG) woła `compressBound`/`compress2`/`crc32`. Dla
     `NOT WIN32` jest `find_package(ZLIB REQUIRED)` i `target_link_libraries(gta2gl PRIVATE ZLIB::ZLIB)`; Windows
     dalej bierze `-lz` z `CMAKE_CXX_STANDARD_LIBRARIES`.
- **Toolchain musi być ten z repozytorium**: `-Wl,--no-dependent-libraries` i `-Wl,--error-limit=0` to opcje lld,
  a `port/toolchain-linux64-clang.cmake` dodaje `-fuse-ld=lld`. Konfiguracja bez tego pliku kończy się na linkowaniu
  systemowym `ld`, które tych opcji nie zna.
- **Weryfikacja**: 130 klatek, `REG2_3D_FULLSHOT` (2560×1440) zapisany i obejrzany — TPP z HUD-em, te same liczby
  co na Windows: 258 833 trójkąty, 2927 batchy, `culling (sun): 971/7951`, `world draw 0.60 ms/frame`.
- **Crash przy wyjściu — przyczyna znaleziona i naprawiona** (ASAN, `build-3d-linux-asan`). `compat/src/dinput.cpp`
  trzymał urządzenia w statycznym `std::vector<Device*> sDevices`. Limit klatek woła `exit()` **w środku rysowania
  klatki**, a wtedy glibc puszcza destruktory statyczne w kolejności, której nie kontrolujemy: wektor był już
  zniszczony, gdy statyczny destruktor `InputRecorder_67F8B0` zwalniał urządzenia, a `Device::Release()` robił
  `erase` po zwolnionej pamięci. ASAN: `heap-use-after-free` w `dinput.cpp:373`, stos
  `exit → InputRecorder_67F8B0::~InputRecorder_67F8B0 → free_input_devices → Device::Release`.
  Teraz lista żyje na stercie przez cały proces (`Devices()`), więc kolejność destruktorów nic nie zmienia.
- **Weryfikacja poprawki**: 5 × 140 klatek, 240 i 420 klatek → `EXIT=0`; ASAN bez `heap-use-after-free`.
  Zostają cztery `global-buffer-overflow` w kodzie gry (`KeyboardLayout::GetLayout` czyta 4 bajty z 3-bajtowego
  `"  "`, `DrawTextureScaled`) — tak jest w oryginale, nieszkodliwe, nie ruszamy (matching).
- **Jak uruchomić ASAN** (na Linuksie): build z `-fsanitize=address -fsanitize-recover=address`, przebieg z
  `ASAN_OPTIONS=detect_leaks=0:alloc_dealloc_mismatch=0:halt_on_error=0`. `alloc_dealloc_mismatch=0` jest konieczne,
  bo `Source/crt_stubs.cpp` podmienia `operator new/delete` na `crt::malloc/free`; `-fsanitize-recover` — bo bez
  niego pierwsze (nieszkodliwe) zgłoszenie w kodzie gry kończy proces przed dojściem do wyjścia.

## Tura 43: generator modeli aut z danych gry (2026-12-14)

- **Pomiar przed zmianą: tabela aut z gry.** Nowy przełącznik `REG2_3D_CARDBG=<plik>` wypisuje całą tabelę
  `car_info` (po JSON), jedną linię na auto: `sprite` (indeks sprite'a w runie `car`), `w`/`h` w pikselach
  (64 px = 1 komórka), `front_wheel`/`rear_wheel`, `front_window`/`rear_window`, `doors`, `remaps`, flagi.
  Wynik: **83 wpisy**, sprite 0–75 — czyli **jedno auto = jeden sprite** (a nie 8 klatek obrotu, jak zakładał
  plan: 416 wpisów w atlasie to ten sam sprite pod wieloma paletami/remapami). `num_doors` czytane przez offset
  (`num_remaps + 0xE`), bo w tej strukturze `remap[]` ma zmienną długość.
- **`tools/cars.py`** — generator na wzór `peds.py`, ale bez szkieletu (auto to jedna bryła):
  - **sylwetka z atlasu**: obrys auta to `car_body` (paleta 2, remap 0) przycięty do **obrysu nieprzezroczystych
    pikseli** i rozciągnięty na `w × h` z tabeli (sam arkusz ma marginesy — bez przycięcia model wychodził szerszy
    i IoU spadało z 0,92 do 0,57),
  - **korpus** loftowany przez 40 stacji długości z wygładzonym profilem szerokości i profilem wysokości
    (zderzak → maska → szyba → dach → tył), sekcja zaokrąglona z lekko zwężonym dachem,
  - **kabina** (szyby) jako osobna bryła na płaskowyżu dachu — między stacjami, gdzie profil ma pełną wysokość,
    więc nie wystaje nad bagażnikiem (pierwsza wersja „pływała” nad autem),
  - **koła** na `front_wheel`/`rear_wheel` z tabeli, promień 0,105·długości, felga 48 % promienia (pełna tarcza
    czytała się jako białe koło),
  - materiały nazwane tak, jak czyta je renderer (`car_paint`, `car_glass`, `car_trim`, `car_chrome`, `car_lamp`,
    `car_lamp_rear`, `car_underbody`, `car_tyre`, `car_rim`) — lakier dalej bierze się z żywego sprite'a instancji,
  - brak UV (jedna stała): renderer próbkuje teksturę tylko gdy UV się rozkładają, więc auto maluje się kolorem
    materiału, bez pasów z atlasu.
- **Kryterium zmierzone**: `--check` rasteryzuje bryłę w rzucie z góry i porównuje z maską sprite'a (IoU).
  76 aut: **min 0,806, średnia 0,903**, 1668 trójkątów na auto.
- **Weryfikacja w grze**: cały wygenerowany zestaw w `addons/models`, `REG2_3D_TESTMODEL=0` (zrzut
  `dumped/car000-v8.png`, porównanie z RNC2 w `dumped/car000-compare.png`), przebieg 420 klatek → `EXIT=0`,
  131 328 trójkątów modeli. Potem zestaw **wycofany z instalacji**: jest wierny sylwetce z atlasu, ale prostszy
  bryłowo od modeli RNC2 (płaska kabina, felgi czytają się jako białe koła), więc `addons/models` wróciło do RNC2
  — sprawdzone: zrzut z przywróconymi modelami jest **piksel w piksel** ten sam co przed turą
  (`dumped/car000-restored.png` vs `dumped/car000.png`).
- **Dwa zestawy leżą obok siebie**: `assets-backup/models-cars-rnc2/` (stan poprzedni, dziś zainstalowany)
  i `assets-backup/models-cars-regen/` (wygenerowany). Instalacja generowanych to jedno `cp car_*.glb` do
  `addons/models` (albo `python3 tools/cars.py … --out "GTA2 DATA/addons/models"`).
- Kolejny krok, jeśli generowane auta mają wejść na stałe: poprawić czytelność kół (felga kontra opona kontra
  czarny podwozie) i dać szybszy, mniej „pudełkowy” profil kabiny — dziś kryterium spełniają, ale wyglądają gorzej.

## Tura 44: przeglądarka modeli, widok „dziur” i telemetria dla agenta (2026-12-14)

**1. `tools/modelsheet.py` — modele bez gry.** Ortograficzny rasteryzator na numpy (bez GL i okna): 12 widoków
na model (8 obrotów + góra/dół/przód/bok), arkusz kontaktowy `views_<model>.png`, `sheet_<zestaw>.png` z jednym
widokiem każdego modelu, `report.json` z pomiarami. Analiza: trójkąty i wierzchołki, wymiary w komórkach, udział
materiałów, trójkąty zdegenerowane, **krawędzie użyte raz** (dziury w powierzchni), krawędzie użyte >2 razy,
**trójkąty z odwróconym uzwojeniem** względem normalnych, UV rozłożone czy nie, oraz — z `--cars`/`--atlases` —
**IoU sylwetki w rzucie z góry względem sprite'a**.

```sh
python3 tools/modelsheet.py --models "GTA2 DATA/addons/models" --out dumped/model-views/rnc2 \
    --cars dumped/cars.json --atlases "GTA2 DATA/addons/atlases"
```

Wyniki z pierwszego przebiegu (6 aut, oba zestawy): RNC2 `car_000` — 2500 tri, plan IoU 0,874; generowany —
1668 tri, plan IoU 0,924. **Dwa defekty znalezione od razu przez narzędzie:**
- `ped_000`: **1076 z 1184 trójkątów z odwróconym uzwojeniem** względem normalnych (renderer nie włącza backface
  cullingu, więc nie było tego widać — ale psuje cień i każdy przyszły przebieg z cullingiem). Do sprawdzenia
  w `tools/peds.py`.
- generowane auta: 234 z 1668 trójkątów z odwróconym uzwojeniem (błąd loftu) → `write_glb` w `cars.py`
  odwraca teraz trójkąt, gdy iloczyn skalarny normalnej geometrycznej i średniej normalnej jest ujemny;
  po przebiegu **0 odwróconych**. Przy okazji: koła były schowane w bryle (auto 0 szer. 0,50 — koła na samej
  krawędzi), więc korpus jest o 7 % węższy od sylwetki, a opony wystają — widoczne z boku, nadal w obrysie sprite'a
  (IoU 0,924 → 0,921).

**2. Widok „dziur”: komórki, które blokują, a nie są narysowane.** Bake liczy teraz, które komórki pokrywa
jakikolwiek uchwycony trójkąt (`MarkGeometryCells`), i składa z tego bitową siatkę „solid, a bez geometrii”.
Liczba trafia do logu (`[render3d] solid cells with no geometry at all: 738`), do telemetrii i do CSV
(`REG2_3D_DUMPHOLES=holes.csv`, format `level,x,y`). `REG2_3D_DEBUGVIEW=holes` rysuje te komórki jako
**półprzezroczyste magenta pudełka** w przebiegu kamery (osobny program GL, blend, bez zapisu głębi).
`untextured` rysuje ramki batchy bez tekstury. Do oglądania konkretnej komórki: `REG2_3D_CAMAT=x,y,level`.

Rozkład 738 dziur: poziom 1 — 417, 2 — 104, 3 — 141, 4 — 45, 5 — 17, 0 — 14. Czyli dziury są głównie na
chodzonym poziomie, a nie „wszędzie”: to pasuje do zgłoszenia, że ściany/podłogi bez tekstury mają kolizję.
Uwaga metodologiczna: pierwsza wersja liczyła „blok nic nie wyemitował” i dawała **20 687** trafień, bo ściany
rysuje sąsiad, który jest właścicielem ściany — pokrycie geometrią (a nie różnica per blok) jest poprawną miarą.

**3. Panel debug i telemetria (dla agenta, nie dla gracza).**
- `REG2_3D_DEBUGMENU=1` — panel na klatce (czcionka HUD, układ 640×480): batche rysowane/odrzucone, koszt przebiegu
  i cieni, kafle (wgrane/nieznalezione/jednokolorowe), **liczba dziur**, instancje modeli, kamera, ms/fps, flaga
  `view`, przełączniki. Krótkie linie, żeby się nie zawijały.
- `REG2_3D_TELEMETRY=<plik>` — linia JSONL co klatkę (albo co `REG2_3D_TELEMETRY_EVERY=n`): frame, ms, fps, kamera,
  yaw/pitch, cały blok `world` (batche, rysowane, odrzucone, cień, trójkąty, kafle, dziury, czasy), `models`,
  `flags`. To jest wejście do analizy offline — po przebiegu wiadomo, **co** i **kiedy** się zmieniało.
- `REG2_3D_DUMPHOLES=<csv>` — lista dziur raz na bake; `REG2_3D_CAMAT=x,y,z` — kamera na komórkę.

Implementacja: `port/src/debug3d.cpp` (`BeginFrame`/`DrawOverlay`/`Json`/`WriteTelemetry`/`WriteHoleCells`),
licznik w `world3d.cpp` (`GetStats()`), panel rysowany na końcu `Hud::DrawGui` (nad HUD-em).

**Weryfikacja:** release 140 i 420 klatek → `EXIT=0`; ASAN 140 klatek z panelem, widokiem dziur i telemetrią →
`EXIT=0`, bez `heap-use-after-free` (zostają 4 znane zgłoszenia w kodzie gry); telemetria zapisana, CSV 738 pozycji.

## Tura 45: analiza sprite'ów i model dla każdego auta (2026-12-14)

**1. `tools/spritescan.py` — sprite rozłożony na części.** Wejście: sprite auta (paleta 2, remap 0). Kroki:
1. **orientacja** — dłuższy bok do pionu, więc wiersz 0 to przód auta (jedna konwencja dla całego kodu),
2. **k-means (5 klastrów) na kolorach pikseli** → role **względne** wobec mediany jasności sprite'a: dużo ciemniejsze =
   ciemne części (opony, szyby, linie podziału), dużo jaśniejsze = chrom/lampy, reszta = lakier. Dzięki temu czarne
   i żółte auto przechodzą tę samą logikę,
3. **koła**: ciemne komponenty dotykające lewej/prawej krawędzi, odsunięte od osi — z prostokątem i promieniem,
4. **szyby**: kabina z **offsetów `car_info`** (`front_window`/`rear_window`), bo z góry szyba i maska mają
   podobne cieniowanie — próba wyznaczenia kabiny samymi pikselami dawała ją w złym miejscu na połowie aut
   (testowane: udział ciemnych pikseli wierszami, blob najciemniejszy, blob „niebieskawy”). W obrębie kabiny:
   **dach** = wiersze jaśniejsze od mediany kabiny, **szyby** = ciemne piksele; bez `info` zostaje fallback
   wierszowy,
5. **lampy**: jasne bloby w skrajnych 14 % długości, szersze niż wysokie, maks. dwa na końcu,
6. **rzeźba**: `0.55 + 0.45·(odległość od krawędzi)^0,5` (karoseria to bryła, nie igła) + jasność sprite'a jako detal
   (±0,12, wygaszany przy krawędzi), szyby obniżone o 0,06, całość wygładzona (siatka jest rastrowa),
7. **debug**: obrazek `sprite | role | części | rzeźba` na każdy sprite + `parts.json` z pomiarami.

```sh
python3 tools/spritescan.py --atlases "GTA2 DATA/addons/atlases" --cars dumped/cars.json --out dumped/parts
```

**2. Model z każdego sprite'a.** `cars.py` buduje teraz bryłę z **pola wysokości sprite'a**: górna powierzchnia
to siatka 2 px (przybliżona do maski), **bok to jedna ciągła ściana po konturze** (obrys + Chaikin; ściana per komórka
zostawiała grzebień szpar), szyby wg offsetów z tabeli gry + progu rzeźby, koła i lampy z analizy (z fallbackiem na
tabelę), korpus o 7 % węższy od sylwetki, żeby opony były widoczne. Wynik: 79 aut = **każdy wpis `car_info` ma
model**; `index.json` dostał brakujące 80–82 (auta 9/15/20/43 nie mają sprite'a, więc i modelu — i nie ma ich w indeksie).

Pomiar `--check`: **IoU 0,795–0,98, średnia 0,893**, 2,6–8,7 tys. trójkątów na auto. W grze: 83 modele,
501 468 trójkątów, 240 klatek `EXIT=0`.

**3. Co odpadło i dlaczego (żeby nie wracać po omacku).** Próba „płaskiej karoserii + podniesionej kabiny” (model
strukturalny: próg 0,55 i kabina 1,0 z rampami szyb) dała dla `car_000` **płaską platformę z klinem z przodu** —
pozycja kabiny z tabeli wypada na połowie aut inaczej niż w grafice (van, laweta, limuzyna). Została wersja
„kopuła + detal z grafiki”, bo nie zgaduje miejsca, którego jedna perspektywa nie pokazuje.

**4. Ograniczenie, które zostaje.** Sprite jest tylko z góry: nie ma informacji o wysokości, o boku nadwozia ani
o wnętrzu. Model więc **wiernie oddaje plan i rzeźbę z góry**, a nie wygląd z boku. Dalsze poprawianie jakości to
kolejne iteracje na `spritescan.py` (np. wykrywanie „kabiny” po jasności dachu per auto, maski typu turret/bed),
a nie zmiany w generatorze.

## Tura 46: uproszczenie budowy modeli + koła (2026-12-14)

**Problem.** Modele z tury 45 były „zmasakrowane”: pole wysokości per piksel zamieniało każdy dither i każdy blask
w geometrię (górna powierzchnia w garbach, krawędź w zygzak), a koszt to 2,6–8,7 tys. trójkątów na auto (501 tys.
w całym zestawie). Koła były schowane w bryle albo czytały się jako białe tarcze.

**Co zrobione — konstrukcja zamiast rzeźby:**
- **korpus = loft przez 15 stacji** długości; szerokość stacji z sylwetki (wygładzona, 3-tap), wysokość „tuby”
  `belt = 0,56·H` z łagodnym obniżeniem na końcach, sekcja zaokrąglona z przewężonym dachem; korpus o 10 % węższy
  od sylwetki (opony są najszerszą częścią sprite'a), a przy osiach o dodatkowe 6 % (wnęka na koło),
- **kabina = osobna bryła (greenhouse)** od `front_window` do `rear_window` z tabeli `car_info`: szyby na ścianach
  i na skosach, **dach lakierowany** — decyzja o dachu po **wysokości**, nie po normalnej (zaokrąglone ramię dachu
  ma normalną odchyloną i cały dach wychodził jako szyba, co dawało czarną „czapkę”),
- **koła przebudowane**: opona jako zamknięty pierścień (10 boków: bieżnik + dwie ściany) + piasta 0,42·r tylko na
  zewnętrznej ścianie, osadzone na `front_wheel`/`rear_wheel` z tabeli, promień z wykrytych opon w sprite (fallback
  0,105·długości), na zewnątrz korpusu — widać je z boku i z przodu,
- **lampy** z bloba analizy (fallback: dwa na końcu), **podłoga** o właściwej szerokości (poprzednia wersja miała
  `width·1,7` i wystawała bokami jako czarna płachta).

**Efekt (zmierzony):** 888–900 trójkątów na auto (**75 132** w całym zestawie, było 501 468), plan IoU
**min 0,866 / średnia 0,935** (było 0,795 / 0,893), brak NaN w wierzchołkach, `index.json` bez zmian poza 79 autami.
W grze: 83 modele, 75 132 trójkąty, 240 klatek `EXIT=0`. Podglądy: `dumped/model-views/regen/views_car_000.png`,
w grze `dumped/game-cars-simple.png`.

**Czego świadomie nie ma:** rzeźby per piksel (wróciła tylko jako 0,12 amplitudy w szczegółach, ale generator jej już
nie używa do bryły), animowanych kół i drzwi (loader ignoruje `nodes[].mesh` — punkt 2 planu). Analiza sprite'ów
(`spritescan.py`) dalej daje maski, koła i lampy; to na niej trzeba pracować, jeśli bryła ma być bogatsza.

## Tura 47: światło (ambient + reflektory) i mipmapy kafelków (2026-12-14)

**Pomiar przed zmianą** (HOUR=12, kryjty dziedziniec, średnia „V” klatki 3D): **0,329** z cieniami vs **0,382**
bez cieni — czyli pass cieni zabierał 14 % jasności, a ściany w cieniu schodziły do ~1/3 jasności oświetlonej.
Noc (HOUR=22): **0,108** — praktycznie czarno, bo w rendererze nie ma odbitego światła ani żadnych świateł poza
słońcem/księżycem. Do tego kafle były próbkowane `NEAREST` bez mipmap, więc daleko „migotały” (to czyta się jako
tekstura, która się nie doczytuje); w logu kafelki są kompletne: `907 uploaded, 0 unresolved, 3 flat`.

**Co zmienione:**
1. **Ambient** (`SunForHour`, `frame3d.cpp`): górne/„sufitowe” i dolne (odbicie od ziemi) światło mniej więcej
   podwojone w dzień, a noc ma własną podłogę (księżyc + niebo) zamiast zera. Efekt zmierzony:
   dzień z cieniami **0,383** (było 0,329), bez cieni 0,435 (było 0,382); noc **0,149** (było 0,108).
2. **Światła dynamiczne**: w shaderze współdzielonym (`shader_common.cpp`) doszły **6 punktowych świateł** na klatkę
   (`uDynPos/uDynColour/uDynRange`, spadek kwadratowy + back-light 0,30), `PortPass3D::SetDynamicLights()` wybiera
   te o największym wpływie (zasięg/odległość). Źródłem są **reflektory aut widocznych w klatce**
   (`PortModels3DDraw::CarAt`): dwa na auto, na wysokości 0,36, 0,62 komórki przed maską, 0,17 w bok; auto prowadzone
   ma mocniejsze (2,1) i dalsze (15) niż pozostałe (1,2 / 11). Siła rośnie, gdy słońce gaśnie — w południe nie ma
   sztucznego światła, nocą ulicę oświetlają auta.
3. **Mipmapy kafelków** (`world3d.cpp`): `glGenerateMipmap` + `MIN_FILTER = LINEAR_MIPMAP_LINEAR`, magnifikacja
   dalej `NEAREST` (piksel-art z bliska bez rozmycia). Koniec migotania odległych kafli.

**Weryfikacja:** 140 i 420 klatek → `EXIT=0`, brak błędów shaderów; zrzuty: `dumped/new-h12.png` (dzień),
`dumped/night-lights-crop.png` (noc, auto oświetlone reflektorami). Światła nic nie kosztują poza shaderem — pętla
6 iteracji na piksel, draw calli bez zmian.

**Do zrobienia dalej:** latarnie uliczne jako źródła światła (są sprite'ami, trzeba je zbierać po kafelkach),
reflektory dla ruchu AI w większej liczbie niż 6 (dziś wybierane jest 6 najważniejszych), światło z pożarów/eksplozji.

## Tura 48: „ściany mają kolizje, nie mają tekstur" — znalezione trzy osobne przyczyny (2026-12-15)

Pytanie brzmiało: skoro w widoku top-down wszystko się rysuje, to problem jest w cullingu/rysowaniu, a nie w danych.
Zmierzone i rozdzielone — to były **trzy różne błędy**, każdy z własnym objawem, wszystkie w tym samym miejscu ekranu
(brudnoszara plama = niebo widziane przez dziurę, nie „ściana bez tekstury").

**Narzędzia, bez których tego nie da się ustalić** (wszystkie w `README-3D.md`): `REG2_3D_PICK=u,v` (promień z kamery
i odpowiedź „który trójkąt, jaki kafel, który batch, czy w tym batchu jest ten trójkąt"), `REG2_3D_PIXELDBG=u,v`
(kolor piksela po niebie / świecie / modelach — mówi, który przebieg zawinił), `REG2_3D_MAPDBG`, `REG2_3D_HOLEREPORT`,
`REG2_3D_DUMPTEX` (kafle + kanał alfa).

### 1. Batchowanie rozjeżdżało trójkąty na granicy obszaru (główna przyczyna)

`world3d.cpp` dzielił wierzchołki na obszary 32×32 komórki **wierzchołek po wierzchołku**. Trójkąt, którego rogi
wypadały po dwóch stronach granicy, zostawiał po jednym rogu w każdym obszarze — a od tego miejsca **każda kolejna
trójka wierzchołków w obu obszarach była przesunięta o jeden róg** i rysowała trójkąty, których nikt nie zbudował:
dziury w jezdni tam, gdzie brakowało powierzchni, i rozciągnięte kafle obok. Dowód: `PICK` wskazywał trójkąt, którego
`world3d` nie potrafił znaleźć w żadnym batchu („owner batch" nie wypisany), choć w pobliżu było 54 wierzchołki.
Poprawka: dzielimy **całymi trójkątami**, po komórce ich środka (`for (v = 0; v + 2 < size; v += 3)`).
Efekt: z 103 komórek dziur w jednym widoku (ulica + pobocze) nie zostało **ani jedno**; czarne płaty, które dalej
widać, to komórki, w których **mapa nie ma żadnego bloku** (`MAPDBG`: „no block”) — oryginał też rysuje tam czarną
pustkę, a nasza jest teraz ciemna (punkt 3).

### 2. Renderer gry pomijał ściany i pokrywy, których nie widzi jego własna kamera

Bake przechodzi bloki przez `MapRenderer::RenderBlockAt`, a ten ma w każdej funkcji rysującej warunek
`if (gTileVerts[0].x > gTileVerts[1].x) return;` — to backface culling **rzutu izometrycznego**. W 3D kamera chodzi
dookoła, więc te ściany po prostu nie istnieją. Teraz bake **dobiciera brakujące powierzchnie z danych bloku**:
- ściana (`word & 0x400`, kafel ≠ 0, nie `flat`) na krawędzi komórki, gdy sąsiad w tym samym poziomie nie jest solidny,
- pokrywa (`lid & 0x3FF != 0`), gdy `CoveredLid()` powie, że w przechwyconych trójkątach **nie ma** wierzchołka tej
  komórki na wysokości `level+1`.
Log: `faces rebuilt from the block data: 36466 on 17356 blocks`; świat urósł z **258 833** do **295 299**
trójkątów, batchy jest **9295** (było 9097). Poprawiony też mylący log: `world: N triangles, N batches from N tiles`
— wcześniej w tym miejscu drukowana była liczba kafli, nie batchy, i stąd brało się „907 batchy”.

### 3. Zastępcza podłoga malowała komórki, które w danych są **niewidzialne**

`HOLEREPORT` pokazał, że **wszystkie 738** komórek „solid bez geometrii" ma `lid` z indeksem kafla **0** — to
niewidzialne objętości kolizji (sufity, ściany-niewidki), których oryginał też nie rysuje. Nasza zastępcza podłoga
malowała je na płasko kolorem nieba (*jasnoszara płachta* = dokładnie to, co czyta się jako „ściana bez tekstury").
Teraz podłoga zastępcza powstaje tylko dla komórek, których `lid` ma **prawdziwy** kafel (`SetFloorBits`); dziś to
**0 komórek**, więc płachty nie ma wcale.

Do tego niebo **poniżej horyzontu** ciemnieje teraz do ~7 % (było 30 % i tylko przy stromym kącie): patrząc prawie
poziomo przez dziurę w terenie widać ciemność, jak w oryginale, a nie jasny horyzont udający ścianę.

**Weryfikacja:** 140 i 420 klatek → `EXIT=0`; ASAN (140 klatek) → `EXIT=0`, tylko 4 znane, nieszkodliwe
przepełnienia w kodzie gry (`KeyboardLayout`, `RollingDigitCounter`, `RenderVerts` HUD-u). Zrzuty: `afterfix4.png`
(jezdnia kompletna), `sweep2.png` (trzy kierunki), `fixed2_small.png` (dziedziniec: ściany w komplecie, czarna dziura
w miejscu, gdzie mapa nie ma bloku). Log: `world: 295299 triangles, 9295 batches from 984 tiles (0 skipped)`.

**Uwaga o pomiarze:** `PICK` działa tylko wtedy, gdy `REG2_3D_PICK` jest ustawione **od startu** — trzyma wtedy kopię
wierzchołków batchy (26 MB), bo `sCaptured` jest zwalniane po zbudowaniu siatki.

## Tura 49: rampy z podwójną warstwą, brakujące ściany, zasięg światła, skręcanie, dekale, trupy (2026-12-15)

**1. Podjazdy/rampy miały dwie warstwy.** Naprawa pokryw z tury 48 dokładała poziomy czworokąt na wysokości
`level+1` **każdemu** blokowi, któremu „brakowało pokrywy" — a blok o własnym kształcie (gradient, diagonal, część)
rysuje swoją górę jako skos, więc dostawał drugą, płaską warstwę na wierzchu. Pomiar: **10 482** pokryw, wszystkie na
blokach skośnych (`lidded blocks: 72415 flat, 13242 sloped`). Teraz pokrywa tylko dla bloku płaskiego
(`GET_SLOPE_BITS == 0` albo `0xFC`) — w logu `0 flat without their top`, pokryw naprawianych **0**.

**2. Brakujące ściany.** Warunek był „blok nie narysował nic" (`after == before`), więc blok, który oddał pokrywę
i zgubił jedną ścianę, zostawał z dziurą. Teraz **pokrycie liczone jest na każdą ścianę osobno**
(`PortWorld3D::CoveredBox(before, after, …)` — czyjakolwiek trójkąt ma środek w pudle tej ściany). Bloki skośne nadal
bez naprawy, gdy coś narysowały (skos + płaska ściana to ta sama podwójna warstwa); naprawiane tylko gdy nie oddały
nic. Log: `faces rebuilt … 37176 wall triangles on 16547 blocks; 3592 wall triangles on sloped blocks` (nie zbudowane).

**3. Zasięg światła.** Pudło cienia miało **30** komórek w każdą stronę — pół ulicy w cieniu, pół w słońcu. Teraz
`kShadowExtent = 60`, głębokość ±70, mapa **4096** (≈34 teksle na komórkę, jak wcześniej przy 2048/30). Pass słońca:
`2390` batchy rysowanych (było 971).

**4. Skręcanie w TPP.** Klawisze są poprawne (`drive keys` w logu), więc odwrócenie brało się z **kamery**: bez
prowadzenia za autem kamera zostaje na kącie, który zostawiła mysz, i po pierwszym skręcie auto jedzie „w drugą
stronę ekranu". Dotychczasowe obejścia (`REG2_3D_CHASE=1`, `REG2_3D_STEER_INVERT=1`) były **opt-in**, więc gracz ich
nie miał. Teraz: kamera **prowadzi za kursem auta** (kąt ze sprite'a auta, ten sam co model), domyślnie **włączone**
(`port_follow_camera_follow`, domyślnie 1 — zmiana nazwy klucza, żeby stare zapisane `0` nie wyłączało);
`REG2_3D_NOCHASE=1` wyłącza. Do pomiaru: `REG2_3D_STEERTEST=1` (+ `REG2_3D_STEERPROBE=1`) wciska przód, potem
przód+lewo i loguje znak obrotu sprite'a; w przebiegu headless gracz nie wsiada do auta (inCar 0 do 900 klatek), więc
pomiar wymaga sesji z autem — sam przyrząd jest w kodzie.

**5. Krew i ślady opon na podłodze.** Każdy sprite, którego gra nie rysuje jako ciało/auto, szedł jako **billboard**
(`HideSprite` → `AddSprite`). Teraz sprite'y, które gra kładzie na ziemi, są rozpoznawane (`IsGroundDecal`: obiekty
śladów 116–121, 124–126, 144–147, 250 oraz kałuża krwi `code_obj2` = `mDef112BaseSpriteIdx + 191`) i rysowane jako
**płaski czworokąt w płaszczyźnie świata** (`models3d_draw.cpp`: nowy uniform `uFlat` w shaderze sprite'ów, obrót w
osiach X/Y i podniesienie o 0,02). Podgląd bez rozjeżdżania kogoś: `REG2_3D_TESTDECAL=1`.

**6. Trupy.** `PedIsDown()` (stan `dead_9`/`immobilized_8`, albo `ped2_dead_15`, `lying_on_floor_22`,
`knocked_down_25`, `knocked_fatal_26`, `falling_19`) — ciało z modelem dostaje nową pozę: `AddPedLying` (uniform
`uProne` w shaderze modeli: obrót o 90° wokół osi własnej boku + podniesienie o 0,13, żeby leżało na ziemi, nie w
niej). Gdy modelu nie ma, sprite trupa idzie płasko na ziemię jak dekale. Podgląd: `REG2_3D_TESTMODEL=80
REG2_3D_TESTPRONE=1`.

**Weryfikacja:** 140 i 420 klatek → `EXIT=0`; ASAN 140 klatek → `EXIT=0` (4 znane, nieszkodliwe raporty w kodzie gry).
Zrzuty: `prone_cmp.png` (model leży), `verify.png` (ped stoi, ściany kompletne). Świat: **296 009** trójkątów,
8933 batche, 0 pominiętych kafli.

## Tura 50: skręcanie (naprawdę), cień modeli, głowa peda (2026-12-15)

**1. Skręcanie w TPP — poprawione tam, gdzie klawisz zamienia się na sterowanie.**
Poprzednia podejrzana (kamera nie idąca za autem) była tylko częścią: `REG2_3D_STEER_INVERT=1` wołał
`port_SwapControlKeys(2,3)`, czyli **zamieniał klawisze w rejestrze gry**. To działa tylko na strzałki — bo strzałki
trafiają do gry jako surowe kody DIK i gra mapuje je przez rejestr. Klawisze, których gracz naprawdę używa (W/A/S/D),
gra dostaje jako **wstrzyknięty kod DIK** (`port_PushKey(KeyFor(control))`), a po zamianie rejestru `KeyFor(2)` = DIK_RIGHT
jest z powrotem mapowany na kontrolkę 2 — czyli zamiana nie robiła nic. Dlatego gracz „prosił 3 raz".
Teraz zamiana jest na **kontrolce**: `Press(control)` w `pad.cpp` podmienia 2↔3 (`SteerControl`), a surowa ścieżka
klawiatury podmienia kod (`port_SteerDik`, w `dinput.cpp`). Włączone, gdy widok 3D jest włączony
(`port_SetSteerInvert(sTppOn)` w `PollToggle`), i **tylko w pojeździe** (`port_InVehicle()`) oraz tylko w grze
(menu i czat mają własne strzałki — `port_MenuUsesMouse()`/`port_ChatTyping()`). `REG2_3D_STEER_INVERT=0` wyłącza.

**2. Cień od modeli.** Modele były w passie słońca, ale cień był niewidoczny: **bias** w `Shadow()` wynosił do 0.007
w jednostkach głębokości mapy, a mapa po powiększeniu na 140 jednostek to ~1 cała jednostka głębokości — zjadał cień
wszystkiego, co niższe od ściany. Sprawdzone `REG2_3D_SHADOWVIEW=1` (nowy podgląd: sam człon cienia, biel = światło,
czerń = cień — na nim pieszy *miał* cień, tylko w gotowym obrazie różnica wynosiła 4/255). Poprawki:
bias `0.0006 + 0.0020*(1-ndl)` (było `0.0016 + 0.0035*(1-ndl)` do 0.007), a cień zabiera też część ambientu
(`ambient *= mix(0.52, 1.0, shadow)`, wcześniej ambient zostawał w całości, więc w cieniu zostawało ~60 % światła).
Pomiar na placu z pieszkiem (HOUR=12): w cieniu **53.2** vs obok **65.4** (było 61.1 vs 65.4 przy zerowej różnicy).
Jasność całej klatki 92.0 (było ~92.5 — bez zmian).

**3. Głowa i wygląd peda** (`tools/peds.py`, 1184 → **1620** trójkątów): czaszka z 5 pierścieni, żuchwa, płytka
twarzy, **brwi, oczy, nos, usta** (materiał `ped_hair` = najciemniejszy z sześciu kolorów sprite'a, więc twarz czyta
się z daleka), uszy, **włosy tylko na górze i z tyłu** (stary „daszek" opasywał całą głowę i wyglądał jak czapka
nasunięta na twarz), pas w talii i zaokrąglone barki na torsie (w oryginalnym rigu kości ramion są na wysokości
głowy i tylko animacja je opuszcza, więc kula na kości jechała w górę). Twarz jest na **-Z** modelu; renderer robi
`(x, -z, y)`, więc -Z → +Y, czyli kierunek ruchu/celownika — model gracza patrzy tam, gdzie celuje (sprawdzone
`REG2_3D_TESTMODEL=80 REG2_3D_TESTANGLE=3.1416`: widać twarz; w grze z tyłu widać włosy).

**Weryfikacja:** 140 i 420 klatek → `EXIT=0`; ASAN 140 klatek → `EXIT=0` (4 znane raporty w kodzie gry).
Zrzuty: `pedcmp3.png` (twarz z przodu, gracz z tyłu), `shopen3.png`/`shview_s.png` (cień pieszego),
`acne_s.png` (brak akne cienia na ścianach).

## Tura 51: kamera myszką w aucie, łaty z sąsiednich kafli, dalszy zasięg światła (2026-12-15)

**1. Kamera w pojeździe jak w GTA San Andreas.** Dotąd mysz walczyła z prowadzeniem kamery (dodawała do `sYaw`,
chase ściągał je z powrotem). Teraz jest **orbita**: `sOrbit` to kąt od kursu auta, mysz go zmienia (±2,8 rad, prawie
dookoła), a `sYaw` dąży do `kurs + sOrbit`. Orbita **wraca do zera, gdy auto jedzie** (tempo z prędkości: ~0,4 %
na klatkę na postoju, ~3,4 % przy pełnej prędkości), więc kamera sama ustawia się za autem jak w SA. Poza autem
`PollMouse` działa jak wcześniej (swobodny obrót), a orbita jest zerowana. `REG2_3D_NOCHASE=1` wyłącza prowadzenie.

**2. Luki w teksturach — łatanie z sąsiadów po stronie renderowania.** Pomiar: **22 413** ścian i **764** pokryw
ma w danych mapy **indeks kafla 0** — to powierzchnie, których oryginał nigdy nie rysował (niewidzialne ściany
i sufity „dla kolizji tylko"), w rzucie top-down niewidoczne, a w 3D dziura w kształcie ściany. Teraz bake pożycza
kafel od sąsiada (promień 1–4, ta sama strona ściany / ta sama wysokość) i buduje powierzchnię: **7 069 ścian**
i **31 pokryw**. Pokrywy pożyczają tylko wtedy, gdy stoją na solidnym bloku (podłoga w bryle), a nie wiszą w powietrzu
— inaczej wróciłby „dach" nad dziedzińcem z tury 42/48. Świat: 296 009 → **310 209** trójkątów, 9076 batchy.

**3. Zasięg światła i „globalne" wypełnienie.** Pudło cienia **60 → 96** komórek (głębokość ±90, mapa dalej 4096;
~21 teksli na komórkę), pass słońca 2390 → **4460** batchy. Do `Shade()` doszło **wypełnienie od strony przeciwsłonecznej**
(`0.16 * max(dot(n, -sunDir), 0)`, tłumione w cieniu) — tanie zastępstwo światła odbitego od ulicy: zacieniona ściana
ma kolor zamiast płaskiej szarości.

**Weryfikacja:** 140 i 420 klatek → `EXIT=0`; ASAN 140 klatek → `EXIT=0` (4 znane raporty w kodzie gry).
Zrzuty: `gi1_s.png` (dziedziniec po łataniu), `nb_cmp.png` (ulica + dziedziniec).

**Do zrobienia dalej (osobna tura):** modele aut — bryła i **tekstura ze sprite'ów**. Dziś model auta ma płaskie UV
i jest malowany z trzech kolorów odczytanych ze sprite'a (`ReadCarLook`); żeby oddać charakterystykę pojazdu, trzeba
UV górnych powierzchni (dach/maska/bagażnik) oprzeć na sprite'ze i podać do shadera teksturę sprite'a auta (jak
`SpriteTexture` dla pieszych). To zmiana w `cars.py` (UV), `models3d_draw.cpp` (uniform + próbkowanie) i
`frame3d.cpp` (`AddCar` z kluczem sprite'a).

## Tura 52 — auta: bryła z detalami i tekstura ze sprite'a

**1. Bryła auta.** `cars.py` dostał elementy, których brakowało w konstruktywnym modelu: **zderzaki** (ciemny
pas na obu końcach), **tablica i grille** (jasny/ciemny prostokąt na nosie i na ogonie), **słupek B** w materiale szyby
(dzieli przeszklenie w środku, tak jak w sprite'ach sedanów) i **lusterka** przy słupku A. Model: 888 → **984 trójkąty**
na auto, plan IoU bez zmian (min 0.866, średnia 0.935) — czyli detale mieszczą się w sylwetce sprite'a, nie rozpychają
bryły. Lusterka po pierwszym podejściu były za duże i za wysoko (w podglądzie odstawały jak skrzydełka) — zmniejszone
do 0.020 × 0.012 × 0.010 i opuszczone do 18 % wysokości kabiny.

**2. Tekstura ze sprite'a — serce tej tury.** Auto było malowane z trzech kolorów odczytanych ze sprite'a, więc każdy
wehicle wyglądał „generycznie". Teraz model auta sample'uje **własny sprite**: 
* `cars.py` — `Mesh.apply_plan_uv()`: każdej ścianie patrzącej w górę (normalna y > 0.7) nadaje UV równe
  planowi auta (u w poprzek, v wzdłuż, przód = v 0), z **wcięciem 1.5 px** od krawędzi artu, bo zewnętrzny pierścień
  sprite'a to jego czarny kontur i rozmazany po dachu wyglądał jak brud. Pozostałe ściany dostają UV **−1** =
  „ta ściana nie jest z planu sprite'a".
* `models3d_draw.cpp` — nowy uniform `uPlanTex` i reguła w FS: ściana z `vUv.x < 0` bierze kolor materiału, ściana
  z planu próbkuje sprite; przezroczysty piksel na planie (róg artu) też wraca do koloru materiału, a nie robi dziurę
  (`discard` został tylko dla billboardów). Instancja ma nowe pole `mPlanKey` i przeciążone
  `AddCar(..., const void* pTexture)` — `mSpriteKey` dalej znaczy „to jest billboard", więc kamera pościgowa
  (`CarCount`/`CarAt`) działa jak wcześniej.
* `frame3d.cpp` — `AddCar` dostaje `pSpriteTexture` pojazdu (ten sam, z którego `ReadCarLook` czyta kolory).

Efekt: dach, maska i bagażnik pokazują **art własnego sprite'a** — szyby, paski, cieniowanie, obrys paneli — a boki,
koła i zderzaki zachowują kolory materiałów. Wyłącznik: `REG2_3D_NOPLANTEX=1`.

**3. Nowy wyłącznik dla agenta: `REG2_3D_TESTSKIN=<indeks sprite'a>`.** `REG2_3D_TESTMODEL=<car>` trzymał auto przed
kamerą bez tekstury; teraz `TESTSKIN` pobiera sprite z cache gry (`GetSpriteTexture(car_2, n, sprites_2, 0)`) i podaje
go do modelu — można ocenić model **razem z jego własnym artem** bez szukania auta w mieście.

**Weryfikacja:** build Release + ASAN, 140/420 klatek → `EXIT=0`, ASAN 60 klatek → `EXIT=0` (te same 4 znane raporty
w kodzie gry). Zrzuty: `/tmp/shot_skin2.png` (auto 030 z własną teksturą), podgląd 12 widoków: `modelsheet.py`.
79 aut przepisanych do `GTA2 DATA/addons/models`.

## Tura 53 — światło z reflektorów zamiast „żarówki nad graczem", łatanie ostatnich dziur

**1. Winowajca płaskiego, rozjaśnionego obrazu: nie ambiens, a reflektory.** W `frame3d.cpp` światła dynamiczne
były budowane jako „pierwszy samochód na liście = prowadzony" — a gdy gracz szedł pieszo, ten pierwszy lepszy
zaparkowany wóz dostawał **moc 2.10 i zasięg 30 komórek**, czyli reflektor-powódź, który zalewał całą ulicę bielą
o każdej porze. `dim` (włączanie świateł wraz z zachodem) schodziło do 0 dopiero przy pełnym słońcu, więc o 18:17
i tak świeciło w 77 %. Poprawki:
* prowadzone auto to teraz **auto najbliższe graczowi i tylko gdy `port_InVehicle()`** (na piechotę nie ma
  „prowadzonego" w ogóle),
* moc `1.00` (prowadzone) / `0.45` (obce), zasięg `18` / `12` — zamiast 2.10/30 i 1.20/22,
* `dim = ((0.30 - luma)/0.22)^2`: reflektory wchodzą dopiero, gdy słońce naprawdę zachodzi.
* **Nowość: światła stopu.** Przy wciśniętym hamulcu (kontrolka 1) lub ręcznym (6) dochodzą dwa czerwone światła
  z tyłu prowadzonego auta (`0.85,0.055,0.03`, zasięg 5.5).

**2. Słońce o zachodzie było pod horyzontem.** `elevation` liczone z `toSun.mZ` schodziło poniżej zera około 18:00,
więc `dot(n, toSun) = 0` na każdej powierzchni i **człon kierunkowy razem z cieniem po prostu się wyłączał** —
zostawał sam ambiens, czyli dokładnie to „płaskie światło znikąd", o którym mówisz. Teraz słońce trzyma **kąt
muskania 0.10** (zachowując azymut: zachód z zachodu, wschód ze wschodu), a dolna granica intensywności wzrosła
`0.16 → 0.50`. Efekt widoczny na `dusk_fix2.png`: lewa ściana dziedzińca złota od zachodzącego słońca, prawa
w cieniu — obraz ma kierunek.

**3. Ostatnie czarne prostokąty.** Ściana, której ani własny blok, ani żaden z sąsiadów w promieniu 4 nie dawał
kafla, była po prostu **pomijana** — a w jej miejscu kamera widziała pustkę poziomu (czarny prostokąt w środku
ulicy). Teraz bake liczy **najczęstszy kafel ściany i pokrywy w całej mapie** (wall 109 — 3038 komórek, lid 757 —
3681) i używa go jako ostatniej deski ratunku. Nic nie jest wymyślane i nic nie wraca do danych mapy.
Zmierzono: **2650 ścian** dostało ten kafel (wcześniej: dziura). Świat 310 209 → **315 509 trójkątów**.

**Pomiar jasności** (środek kadru, bez HUD): południe **(78.0, 70.1, 57.9)** — render top-down referencyjny to
**(76.7, 74.5, 66.8)**, czyli nadal blisko; zachód 18:17 **(35.2, 33.3, 29.2)** — ciemniej, bo słońce muska.

**Weryfikacja:** Release + ASAN, 140/90 klatek → `EXIT=0` (te same 4 znane raporty w kodzie gry).

## Tura 54 — latarnie z tabeli świateł mapy i płynne światło

**Skąd wiadomo, gdzie stoją latarnie.** W atlasach ich nie ma (przebadałem `map_obj`/`object` — to głównie glify
fontu), a wśród obiektów rysowanych przez grę przez 10 punktów mapy nie było ani jednej wysokiej, wąskiej
sprite'y. Ale mapa ma **własną tabelę świateł**: `gMap_0x370->mpLightData`, `mNumLights = 1646`, wpisy
`gmp_map_light {argb, x, y, z, radius, intensity, shape, onTime, offTime}` — dokładnie to, co oryginał podaje do
`Light::Init_469010` (`Map_0x370::UpdateLights`). Jednostka: `Fix16::ctor(s16)` przesuwa o 7, więc **1 komórka =
128** (`x 29696 → 232.0`). Kolor to `0x00RRGGBB` (`MAKE_RGB`). To jest źródło prawdy o latarniach.

**Filtr: która latarnia to słup.** Zmierzony histogram wysokości (z − grunt, `FindGroundZForCoord`) dla 1646
wpisów: `0.75:242, 1.5:327, 2.75:62, 3.75:8, 4.75:10`. Słupy stoją na **dokładnie 1.5 komórki** nad ziemią (327
sztuk) — niższe to podświetlenia krawędzi, wyższe to szyldy dachowe. Filtr: `post ∈ [1.4, 5.0]`, `z ∈ [1.5, 7]`,
`radius ∈ [1.2, 14]` → **416 latarni** w całym mieście.

**Modele.** `tools/lamps.py` generuje `lamp_0.glb` (słup 3.15 komórki: podstawa, zwężony trzon, obudowa,
szkło) i `lamp_1.glb` (z ramieniem nad jezdnię, 60 trójkątów). Nowy rodzaj modelu: nazwa `lamp_*` → `mKind = 3`,
`PortModels3D::FindLamp(variant)`. Słup jest **rozciągany do wysokości światła** (`scale = postHeight / modelHeight`)
i stawiany na gruncie — dzięki temu głowica zawsze pokrywa się z pozycją światła z tabeli, a nie wisi ani nie
grzebie w dachu. Słupy stoją **dzień i noc**; tylko światło jest nocne.

**Światło z latarni.** Kolor, zasięg i pozycja z tabeli mapy, siła `dim * 1.15`, zasięg ×1.7 (autorowane 3–4
komórki to za mało, żeby dojść do krawędzi chodnika), przycięty do 6–15. Budżet świateł dynamicznych podniesiony
**6 → 16** (shader `kMaxDynLights`, `pass3d.cpp`), wybór po `reach / distance`.

**Płynność — koniec skoków.** Dwie rzeczy skakały: (1) światła włączały się w momencie pojawienia się obiektu,
(2) lista „najlepszych 6" zmieniała się między klatkami. Teraz `SmoothLights()` trzyma **bufor 32 świateł między
klatkami**: nowe światło wchodzi od 0 (`dt*6`), znikające wygasa (`dt*4`) dopiero potem jest usuwane, a
utrzymywane jest dopasowywane po pozycji (±1.5 komórki). Nie ma przełączania „włącz/wyłącz" między klatkami —
światło narasta i gaśnie. `dim` z kolei jest ciągłą funkcją barwy słońca (`(0.42 − luma)/0.26`)².

**Noc rozjaśniona.** Ambiens nocy był tak niski, że ulica istniała tylko tam, gdzie stała latarnia:
`upSky` 0.075→0.175, `downGround` 0.03→0.08. Miasto czyta się z księżyca, a latarnie dokładają swoje plamy.

**Duplikaty w tabeli.** W normalnym (okienkowym) przebiegu `mNumLights` bywa 3292 zamiast 1646 — poziom jest
wczytany dwa razy i stara tablica zostaje. Czytanie tabeli odsiewa teraz latarnie w promieniu 0.3 komórki od już
przyjętej, żeby nie stały dwa słupy w jednym miejscu i nie marnowały dwóch slotów budżetu świateł.

**Weryfikacja:** build Release+ASAN, 80 klatek o 22:00 → `EXIT=0`, ASAN 45 klatek → `EXIT=0` (te same 4 znane
raporty w kodzie gry). Zrzuty: `/tmp/lamps_night5.png` (dziedziniec w świetle czerwonych latarni mapy),
`/tmp/lamps_noon4.png` (dzień, słupy stoją). Nowe przełączniki: `REG2_3D_MAPLIGHTS=1` (tabela świateł mapy),
`REG2_3D_OBJDBG=1` (jakie sprite'y obiektów rysuje gra), `REG2_3D_LAMPDBG=1` (co świeci i gdzie stoją słupy).

## Tura 55 — przyczyna crashu (przepełnienie bufora świateł), latarnie tylko przy jezdni, chód z odległości

**1. Crash/zawieszenie: przepełnienie `sLights` w `SmoothLights`.** Zdiagnozowane i **potwierdzone ASAN-em na
kodzie sprzed poprawki**: `SmoothLights(pOut, &count, dt)` pisało do bufora wywołującego tyle świateł, ile zebrało
się w buforze wygładzania (do 32), a `sLights` w `PresentTpp` ma **16** slotów (448 B). ASAN:
`global-buffer-overflow ... 0 bytes after global variable 'sLights' ... in SmoothLights frame3d.cpp:514` — 10
raportów w jednym przebiegu (waypointy o 22:00, gdy latarnie wchodzą i gasną). Dlatego gra żyła chwilę i padała, a
przy wsiadaniu (dodatkowe 2–4 światła) od razu. Poprawka: `SmoothLights(..., int capacity)` i zapis tylko gdy
`out < capacity`; wywołanie z 16. Po poprawce: **0 raportów SmoothLights**, zostają te same 4 znane raporty w kodzie
gry.

**2. Latarnie tylko przy jezdni.** `IsRoadTile()` w grze sprawdza tylko `tile_spec::road_junction_special` (róg
skrzyżowania), więc dawał 1 słup na miasto. Droga w GMP to komórka z **strzałkami ruchu** (`mArrows != 0`) — po tym
poznaje ją `CarAI`. Filtr: komórka latarni albo któryś z 4 sąsiadów ma `mArrows != 0` (albo `IsRoadTile`) →
**198 słupów** (było 416, w tym latarnie dziedzińców i dachów). Pomiar: rozkład poziomu gruntu wszystkich
kandydatów to `0:6 1:321 2:66 3:9 4:11` — czyli "ulica" w tej mapie to poziom 1, dziedziniec z respa też.

**3. „Wbita w ziemię" — stopa słupa.** Grunt liczony był `FindGroundZForCoord`, który pod lampą na podniesionym
chodniku zwraca poziom o jeden niżej — słup miał stopę w płycie i tylko głowica wystawała. Teraz stopa stoi na
**wierzchu bloku, na którym lampa jest** (`level + 1.0`, `level = round(groundZ) - 1`). Dodatkowo model był
zbudowany z **z jako wysokością**, a glTF i renderer mają **y jako górę** (mapowanie glTF→świat: `(x,−z,y)`) — latarnie
leżały na jezdni płasko; generator zamienia osie na wyjściu. Model przeprojektowany: z igły (0.05 komórki średnicy,
po przeskalowaniu do 1.5 wysokości) na słup 0.15 średnicy, głowicę 0.36×0.50 i podstawę 0.34 — `lamp_0` 52 tr.,
`lamp_1` 64 tr., 1.57/1.65 komórki, skala `postHeight / modelHeight`.

**4. Chód: szybki i włączony dla stojących.** `AddPed` liczył cykl z zegara (`sClock * 6.5`) dla **każdego** pieszego,
więc stojący NPC wiatrakował nogami ~1 cykl/s. Teraz `Instance` ma `mWalkPhase`/`mWalkSwing`, a `frame3d` mierzy
**przemieszczenie sprite'a** (`PedGait`, kluczowane po wskaźniku sprite'a, z `sWalkDt` z `SDL_GetTicks`):
`phase += distance * 7.5`, amplituda `swing` z prędkości (0 poniżej 0.25 komórki/s, 1 powyżej 1.6), wygładzana.
Teleport (skok > 1.5 komórki) nie dokłada fazy. Pomiar: w próbce 200 rysowań **80 idących, 120 stojących** —
stojące mają `swing 0.00` (nogi na miejscu), idące `phase` rośnie z odległością.

**Weryfikacja:** Release + ASAN. Stress ASAN (10 waypointów, 22:00) → `EXIT=0`, **0** raportów w naszym kodzie.
Zrzuty: `/tmp/street_night3.png` (rząd latarni przy jezdni, głowice świecą), `/tmp/street_crop.png` (sprzed
poprawki osi — latarnia na płasko). Nowe przełączniki: `REG2_3D_GAITDBG=1`, `REG2_3D_ENTERTEST=1`.

## Tura 56 — latarnie na chodniku (nie na wysepce) i niższa, bliższa kamera TPP

**1. Dlaczego latarnie stały na środku ulicy.** Tabela świateł podaje, gdzie światło **jest** — a światło ulicznej
latarni wisi nad jezdnią, więc wpis siedzi na środku pasa (pomiar: `MAPDBG` wokół x=221, y=90 pokazuje jezdnię na
x=218–220 i 222–224 z `arrows`, a x=221 to **wysepka** z `arrows 00` i trawą). Słup stawiany w tym punkcie lądował na
wysepce. Teraz słup szuka **krawężnika**: w promieniu do 4 komórek (szerokość dwóch jezdni — krawężniki są w x=217
i 225) wybiera komórkę, która nie jest jezdnią, jest otwarta nad sobą i ma jezdnię z **jednej** strony; komórka z
jezdnią po dwóch przeciwnych stronach to wysepka i jest odrzucana. Światło zostaje na pozycji z tabeli, słup staje na
krawężniku: `post 0: at 217.50 90.50 …, light at 221.50 90.50 z 3.50`. Zrzut `/tmp/kerb2.png`.

**2. Kamera TPP niżej i bliżej.** `kCameraDistance` **1.9 → 1.35**, `kDefaultPitch` **−0.18 → −0.06** (mniej patrzy
z góry, bardziej zza ramienia). Zrzut `/tmp/cam_low.png`: postać większa w kadrze, horyzont na środku.

**Weryfikacja:** Release + ASAN (110 klatek, waypoint na ulicy) → `EXIT=0`, tylko 4 znane raporty w kodzie gry.
`MAPDBG` dostał `arrows` w wydruku. Gra na pulpicie (PID 67366) to jeszcze build sprzed tej tury — trzeba ją
restartować, żeby zobaczyć zmiany.

## Tura 57 — porządki w buildach

Usunięte katalogi buildów: `build-3d` (31 MB, 00:14), `build-3d-dbg` (148 MB), `build-3d-win` (216 MB),
`build-3d-linux-asan` (184 MB) — razem ~579 MB. Został **`build-3d-linux`** (24 MB, Release, `reg2` z 11:53).
`README-3D.md`: komendy budowania wskazują na `build-3d-linux`, wariant ASAN opisany jako **na żądanie** (komendy do
odtworzenia, nie trzymamy go na dysku), dopisana nota o ASAN na Windowsie (MSVC/clang-cl x64 tak, ten
cross-mingw32 nie).

Buildy z `HANDOFF-3D.md` (`build-3d-win`, `build-3d-dbg`) leżą na **maszynie Windows** (`D:\Games\GTA 2\…`) — nie
tykałem ich, to inny dysk.

## Tura 58 — płynny cykl dnia i nocy, słabsze reflektory przed maską, światła wsteczne

**1. Skąd brały się skoki: twarde rozwidlenie w `SunForHour`.** Funkcja miała `if (elevation < -0.08) { …księżyc…;
return; }` — w chwili gdy słońce zeszło tak nisko, kierunek przeskakiwał na księżyc, kolor z ciepłego na niebieski,
a ambiens razem z nim: krok o zachodzie i drugi o świcie. Do tego dochodziło sztuczne „muskanie" (clamp 0.10), które
też było nieciągłe. Teraz **cała doba to jedna krzywa**: waga dnia `day = smoothstep(-0.24…0.26, wysokość)`,
`night = 1 − day`, dzwon zmierzchu `dusk = 4·day·(1−day)`, a kolor / ambiens / niebo to **mieszanina trzech presetów**
(dzień, zmierzch, noc) tymi wagami. Kierunek światła to mieszanina kierunku słońca (trzymanego na 0.10, żeby nie
schodziło pod horyzont) i kierunku księżyca tą samą wagą — nic nie ma gdzie pęknąć. Waga wróciła z funkcji jako
`sSunDayWeight` i **to ona** włącza latarnie i reflektory (nie jasność koloru, która o zmierzchu jest ciepła i wysoka —
przez co reflektory włączały się za późno).
Na to drugi filtr: `sSun` jest **wygładzane między klatkami** (`k = 0.22`, ~⅓ s) — zegar gry podaje ticki swoim
tempem, a słońce dochodzi do nich zamiast skakać; tak samo `sSunDayWeightEased`.
Pomiar (`REG2_3D_SUNDBG=1`, 48 próbek co pół godziny): wykres jest gładki, bez progu; największa zmiana koloru na
próbkę 0.48 wypada w paśmie zmierzchu i jest ciągła (2 h na całe przejście, tyle ile `Daylight()` w top-down).
Zrzuty `/tmp/day_17.6.png` (zmierzch) i `/tmp/day_6.2.png` (świt) — symetryczne, ciepłe, bez skoku.

**2. Reflektory.** Moc **obniżona**: prowadzone 1.00 → **0.55**, obce 0.45 → **0.26**; zasięg 18/12 → **16/11**.
Źródła przesunięte **przed maskę**: `head` 0.62 → **0.86** komórki przed środek, boki ±0.17 → **±0.24**,
wysokość 0.36 → 0.34.

**3. Światła wsteczne.** Kąt nie wystarcza, żeby poznać cofanie, więc dla prowadzonego auta liczę **prędkość wzdłuż
nosa** z różnicy pozycji między klatkami (`sWalkDt`); poniżej −0.25 komórki/s włącza się para **białych świateł
wstecznych** z tyłu (0.78,0.78,0.72 × (0.30+0.70·dim), zasięg 4.5), a **czerwone stop** gasną wtedy, żeby się nie
nakładały.

**Weryfikacja:** Release, stress 400 klatek po 10 waypointach o 22:00 → `EXIT=0`, 2467 instancji, 198 latarni.
Nowy przełącznik: `REG2_3D_SUNDBG=1` (cała doba po pół godziny do sprawdzenia arytmetyką). Build ASAN nie był
tworzony — usunięty w turze 57, komendy w README.

## Tura 59 — szczuplejsze ręce, barki w linii torsu, nowy szkielet i chód

**1. Szkielet: 16 → 22 kości.** Stary rig miał `Root, Pelvis, Torso, Head, UpperArm/ForeArm/Hand .L/.R,
Thigh/Calf/Foot .L/.R` — 16, czyli dokładnie limit shadera. Nowy:
`Root → Pelvis → **Spine** → **Chest** → **Neck** → Head`, `Chest → **Shoulder**.L/.R → UpperArm → ForeArm → Hand`,
`Pelvis → Thigh → Calf → Foot → **Toe**.L/.R`. Renderer: `uBones[16]` → **`uBones[24]`**, `bones[24*16]`,
`global[24][16]`, limit w `BuildBones` 16 → 24.

**2. Barki: to była wina pozycji stawu, nie kuli.** `UpperArm` siedziało na wysokości **głowy** (y 0.339 przy
czubku torsu 0.308) — stąd każda geometria ramienia zaczynała się nad barkiem i wyglądała jak płyta. Teraz
`Shoulder` jest na wysokości szczytu torsu (Chest + 0.066), `UpperArm` tuż pod nim (+0.004), a deltoid to mała kula
**r 0.023 wtopiona w tors** (środek x 0.052 przy promieniu torsu 0.052), zamiast kuli r 0.030 przy x 0.070.
Wisi teraz poprawnie: łokieć na poziomie pasa, dłoń na wysokości połowy uda (przedtem cała ręka była podniesiona).
Geometria: 1309 wierzchołków, **1700 trójkątów**.

**3. Ręce.** Promienie: ramię 0.030→**0.021**, łokieć 0.023→**0.017**, przedramię 0.020→**0.0155**, nadgarstek
0.016→**0.012**, dłoń 0.017→**0.013**, kciuk 0.010→**0.008**. Tors podzielony na dwa lofty (**Spine** dół,
**Chest** góra, wspólny pierścień w pasie) — ciało skręca się w pasie, a nie obraca jak klocek; kołnierz i szyja
ważone na **Neck**, czubek buta na **Toe**.

**4. Chód — nowy cykl.** `JointAnim` liczy teraz wszystko z fazy i amplitudy (`amp` = 0 dla stojącego):
udo `sin(legPhase)`, kolano **tylko** się zgina (`max(0, sin(legPhase+1.35))`), stopa **kontrrotuje**
(`−(swing+knee)·0.85`) żeby podeszwa została poziomo, palce rolują przy wybiciu, ramię macha **przeciwnie** do
nogi tej samej strony, łokieć zgina się z ruchem ramienia, **biodra kołyszą** (`Pelvis` roll + **przesunięcie w dół**
0.0075·amp·(1−cos 2φ) — ciało opada w krok), `Spine` kontrrotuje, `Chest` obraca barki, `Neck/Head` stabilizują
głowę. Każda kość ma teraz własną rolę; wcześniej `Torso` było jedną rotacją Z, a `Calf` liczył fazę z `swing`.
Poprawka po drodze: `Chest` składał dwie rotacje wywołując dwa razy `MatRotationX/Z` na tym samym buforze — druga
kasowała pierwszą; teraz `MatMultiply`.

**Weryfikacja:** Release; 140 klatek (gait: 84 idących, 116 stojących), podgląd 12 widoków
(`/tmp/pedviews2/views_ped_000.png`), dwie pozy chodu `/tmp/walk_compare.png` (faza 1.6 vs 4.7 — ramiona i barki
inaczej). Nowy przełącznik: `REG2_3D_TESTWALK=<faza>` z `REG2_3D_TESTMODEL=<indeks peda>` (pedały to 81–83, po
samochodach i lampach) — model w zadanej fazie chodu przed kamerą.

## Tura 60 — auta: łagodniejsze łączenia, detale, tekstura mniej rozmyta

**1. Zderzak z „wargą" i węższy od bryły.** Był jeden prostokąt szerszy od karoserii (×1.02) — czytał się jak półka
przyklejona do końca. Teraz: pasek **0.98** szerokości bryły (nie wystaje za narożniki) + **niższa warga** (×1.86,
10 % wysokości) pod nim — stopień, który czyta się jak zderzak na karoserii, a nie deska na wierzchu.

**2. Linia pasa (belt trim).** W jednym miejscu dwa lofty (kadłub i kabina) stykają się — na styku był widoczny
szew. Teraz po obu stronach kabiny idzie cienki ciemny pasek (`TRIM`, 8 mm na zewnątrz) na wysokości pasa — zasłania
szew i jest tym, co oko czyta jako ramę okna.

**3. Nadkola.** Nad każdym kołem ciemna „warga" (TRIM): `tyre_width*0.50 × radius*0.60 × radius*1.95`, na wysokości
`1.70·radius`. Pierwsza wersja była pudełkiem na całe koło (`0.86·radius`, `2.30·radius`) i w widoku z boku
wyglądała jak czarny krążek przyklejony do flanki — zwężone do górnej połowy.

**4. Wcięcie tekstury ze sprite'a proporcjonalne.** Było stałe 1.5 px; teraz `clamp(3.5% min(w,h), 1, 3)` px — z
małego sprite'a zabierało za dużo, z dużego za mało, a zewnętrzny pierścień artu to jego czarny kontur.

**Pomiar:** 79 aut, **1080 trójkątów** (było 984), plan IoU **bez zmian: min 0.867, średnia 0.935** — detale siedzą
w sylwetce sprite'a. Podgląd 12 widoków `/tmp/carviews3/views_car_000.png`, w grze `/tmp/car_new.png` (auto 030 z
własną teksturą, widoczne nadkole, zderzak z wargą i linia pasa).

## Tura 61 — kamera TPP pod kadr referencyjny (postać na pół ekranu)

**Zmierzone, nie zgadnięte.** Kadr referencyjny (GTA III): czubek głowy na **49 %** wysokości ekranu, stopy na
**97 %** (postać zajmuje ~połowę). Policzone z rzutu: kamera `eye = focus − fwd·d`, FOV pionowy 1.05 rad (tan 0.577).
Pierwsze podejście (d 0.70, pitch −0.10, aim 0.40) dało głowę na 0.60 i stopy na 0.96 — bo **postać w widoku ma
0.315 komórki, nie 0.40**: `ReadPedLook` liczy skalę z wysokości sprite'a (`cells / (0.422·0.70)`), więc
0.422·0.95 ≈ 0.40 to wysokość *rigu*, a nie tego, co widać (0.389 w glTF × 0.95 ≈ 0.37, a do tego renderer mapuje
oś). Kalibracja na zaobserwowanym kadrze dała h ≈ 0.315 i **rozwiązanie: d = 0.55, pitch = −0.06, aim = 0.31
(klatka piersiowa)**.

**Pułapka, którą to odsłoniło:** `Clearance()` miał twardą podłogę **0.7** — każde ustawienie `kCameraDistance`
poniżej 0.7 i tak kończyło się na 0.70, więc kadr się nie zmieniał. Podłoga zeszła na **0.45**.

Zmiany w `frame3d.cpp`: `kCameraDistance` 1.35 → **0.55**, `kDefaultPitch` −0.06 → **−0.06** (bez zmian),
`kFocusHeight` 0.40 → **0.31**, `Clearance` min 0.7 → **0.45**. Kamera w aucie ma własne `focus.mZ = z + 0.5`
(bez zmian).

**Pomiar na zrzucie** `/tmp/cam_frame2.png`: czubek głowy **≈ 0.49**, stopy **≈ 0.96** — pokrycie z referencją
(0.49 / 0.97).

## Tura 62 — audyt: wkład w źródła, render 3D, porządki

### A. Wkład w pliki wspólne z upstreamem (`reG2/` vs `reG2-3D/`)

Policzone md5 + `diff -w` na 1133 plikach, które istnieją w obu drzewach:

* **znalazłem i usunąłem fałszywy szum**: 13 plików w naszym drzewie miało końce linii **CRLF** (u góry LF) —
  `MapRenderer.cpp` pokazywał 3800 zmienionych linii, `sprite.cpp` 2914, `menu.cpp` 2133, `gl_renderer.cpp` 1866,
  `gbh_api.cpp` 1809, `twin_stick.cpp` 1061. Po normalizacji do LF **realna zmiana to 23 pliki, +354 / −25 linii**.
* Największe wkłady: `port/compat/src/pad.cpp` +83/−4 (zamiana sterowania w pojeździe, `sMouseMovedFrame`),
  `port/src/twin_stick.cpp` +64/−6, `renderer/gbh_api.cpp` +27, `compat/src/main.cpp` +27, `compat/src/dinput.cpp`
  +19/−8, `renderer/gl_renderer.hpp` +18, `Source/MapRenderer.cpp` +18 (hook przechwycenia), `Source/Hud.cpp` +11,
  `Source/sprite.cpp` +8, `settings.*` +17/−3, `day_night.*` +9, `port/CMakeLists.txt` +8, reszta ≤ 6 linii.
* **Reszta to nowe pliki** (frame3d.cpp, world3d*.cpp, models3d*.cpp, pass3d.cpp, shader_common.cpp, debug3d.cpp,
  tools/*.py, README-3D/STATUS-3D/HANDOFF-3D).
* Do dalszego zacieśnienia (jeśli będzie trzeba): `pad.cpp` (mapowanie sterowania mogłoby mieszkać w `port/compat`,
  hook `Press` przez wskaźnik), `MapRenderer.cpp`/`sprite.cpp` (hook przechwycenia do `port/compat`), cel < 200 linii.

### B. Render 3D i modele — pomiary i wnioski

* Świat: **315 509 trójkątów, 9080 batchy z 958 kafli**; przejście główne **3001 batchy (0,59 ms/frame CPU)**,
  przejście słońca **6545 batchy rysowanych, 2535 odrzuconych** (pudełko cienia 140 komórek + 8 marginesu).
* Culling jest: frustum (test bryły batcha), widoczność (sight line), osobny culling dla słońca. Cienia: mapa
  4096², PCF 5×5 (25 próbek), bias zależny od kąta.
* Światła dynamiczne: 16 slotów, bufor wygładzania 32, latarnie z tabeli mapy (198 na słupach).
* Dziury: **708 komórek z kolizją bez geometrii** (0 z nich ma lid, który mapa maluje) i 222 z bokami —
  są niewidoczne z definicji i nie kosztują niczego w rysowaniu.
* **Zrobione w tej turze:** `getenv()` w ścieżce rysowania (world3d, pass3d, models3d_draw) był wołany co klatkę
  w ~10 miejscach — `getenv` skanuje całe środowisko; teraz `static const bool`. Zbudowane i sprawdzone
  (315 509 tr., 0,59 ms/frame).
* **Do rozważenia dalej (nie krytyczne):** (1) przejście słońca rysuje 2,2× więcej batchy niż główne — mniejszy
  zasięg cienia albo kaskada; (2) 3001 draw calls na klatkę główną — łączenie batchy o tej samej teksturze i
  zbliżonym kącie ściany mogłoby je zmniejszyć 2–3× (0,6 ms to dziś mało); (3) ped 1700 tr. bez LOD.

### C. Porządki

`assets-backup/` (72 MB: `models-crop`, `models-cars-rnc2`, `models-cars-regen`) to stare iteracje modeli — do
usunięcia, jeśli niepotrzebne. `3rdParty/` (856 MB) i `docs/images` (23 MB) są z upstreamu. Build zostaje jeden:
`build-3d-linux` (24 MB).

## Tura 63 — weryfikacja optymalizacji z audytu

**1. Stan per-batch w `PortWorld3D::Draw` — zrobione i zmierzone.** Pętla rysowania wołała na **każdy** batch
(× dwa przebiegi: główny i słońca): `glActiveTexture`, `glUniform1f(uAlphaTest)`, `glBindTexture`,
`glEnableVertexAttribArray(0/1/2)` ×3, 3× `glVertexAttribPointer`, `glBindBuffer` — czyli ~9500 razy na klatkę.
Co wyniesione przed pętlę: `glActiveTexture(GL_TEXTURE0)` i `glEnableVertexAttribArray(0..2)` (to stan VAO, nie
zmienia się między batchami); co cache'owane: `glBindTexture` (tylko gdy tekstura inna niż poprzednio) i
`uAlphaTest` (tylko gdy flaga inna). **Wynik: world draw 0,59 → 0,35 ms/frame (−41 %), te same 3001 batchy.**

**Pułapka złapana pomiarem:** pierwszy cache tekstury startował od `boundTexture = 0`, a przebieg podłogi zostawia
na jednostce 0 teksturę `sVoidTexture` — batch bez tekstury (indeks 0) „trafiał w cache" i próbkował plan pustki.
Wyszło to z porównania zrzutów: 4 % pikseli różnicy. Po zmianie sentinela na `~0u`: **0 % różnicy w świecie**
(zrzut różnicowy `/tmp/audit_diff.png` pokazuje tylko animowany baner HUD i jedną sprite — a dwa przebiegi tej
samej binarki dają **0 różniących się pikseli**).

**2. Odrzucone po weryfikacji (świadomie):**
* **mniejszy zasięg cienia / kaskada** — przejście słońca rysuje 6545 batchy z 9080, ale to *dokładnie* pudełko
  cienia (140+8 komórek); zmniejszenie go = ucięte cienie na krawędzi, czyli regresja obrazu. Zostaje.
* **łączenie batchy w jeden VBO** — 3001 draw calls to dziś 0,35 ms CPU; zysk nie wart ryzyka zmiany kolejności
  rysowania i stanów.
* **LOD pieszych** — 1700 tr. na pieszego, nie ma zmierzonego problemu.

**3. Top-down sprawdzony:** przebieg bez `REG2_3D_TPP` (oryginalny renderer 2D: `gbh_api.cpp`/`gl_renderer.cpp`,
w tej turze **nie dotykany**) — 120 klatek, `EXIT=0`, zrzut `/tmp/topdown_check.png` wygląda jak oryginał.
Zmiany tej tury są wyłącznie w `port/renderer/world3d.cpp`, czyli w kodzie rysowanym tylko w trybie 3D.

**Stack renderera 3D (odpowiedź na pytanie):** nie ma silnika — to **własny renderer na OpenGL**, napisany w tym
porcie: kontekst i okno przez **SDL3** (`sdl_gl_context.cpp`: OpenGL 3.3 core na desktopie, OpenGL ES 3.0 jako
fallback; na Windowsie ES 3.0 przez ANGLE → D3D11, gdy nie ma desktopowego GL), funkcje GL ładowane przez
`SDL_GL_GetProcAddress` (`gl_funcs.hpp/.cpp`), shadery GLSL 330/300 es trzymane jako napisy w C++
(`world3d.cpp` — świat, `models3d_draw.cpp` — modele i sprite'y, `pass3d.cpp` — niebo i pass cienia,
`shader_common.cpp` — wspólne `Shade()`).

## Tura 64 — decyzja: nie podnosimy minimalnej wersji OpenGL

Stan: 90 funkcji GL ładowanych z `SDL_GL_GetProcAddress` (`gl_funcs.hpp`), wszystkie z zakresu **GL 3.3 core / ES 3.0**
(brak compute, indirect, SSBO, DSA). Kontekst: 3.3 core na desktopie, ES 3.0 (ANGLE→D3D11 na Windowsie) jako
fallback — to drugie istnieje właśnie dla maszyn bez desktopowego GL i Androida. Sprawdzanie rozszerzeń już jest
(`gl_renderer.cpp`: `GL_NUM_EXTENSIONS` + `glGetStringi`).

Co dałyby nowsze wersje: **4.0/ES 3.1** — `glDrawArraysIndirect` (sklejenie 3001 + 6545 draw calls w kilka),
**4.3** — compute/SSBO (klastrowane światła — przy 16 światłach niepotrzebne), `KHR_debug` (nazwane obiekty i
prawdziwe komunikaty zamiast kodów błędów), **4.4** — `glBufferStorage` (u nas bufory są statyczne, bake raz),
**4.5** — DSA, `glClipControl` (reversed-Z), bindless. Efekty graficzne, których NIE dostajemy z wersji: SSAO, bloom,
mgła wolumetryczna, SSR — wszystko to jest FS w 3.3; tesselacja (4.0) nie ma zastosowania w mieście z klocków,
mesh shadery (4.6) nic nie dadzą przy 315 tys. trójkątów. Wąskim gardłem GPU są raczej 25 próbek PCF na 4096² i
16 świateł na piksel — to zmienia się algorytmem, nie wersją API.
Wniosek: **zostajemy na 3.3/ES 3.0**, a jeśli coś z tego robimy, to jako ścieżki włączane po sprawdzeniu
możliwości (indirect gdy GL ≥ 4.0/ES 3.1, KHR_debug gdy jest).

## Tura 65 — kolorystyka pod top-down i jeden folder na assety

**1. Grade w shaderze przeliczony pod statystyki top-down.** Zmierzone na tym samym kadrze (środek obrazu bez HUD,
godz. 12, dziedziniec z respa): top-down **(69,2 70,4 65,4)**, saturacja **20,0**, luminancja p10/p90 **17,7/142,5**;
nasz 3D **(63,3 59,1 49,8)**, saturacja **24,5**, p10/p90 **39,7/87,8** — czyli cieplejszy o ćwierć w R:B, ciemniejszy,
bardziej nasycony i z podniesionymi cieniami. Grade (`world3d.cpp` FS oraz oba FS w `models3d_draw.cpp`) był
`mix(luma, c, 1.02) * (1.07, 1.05, 0.94)`; teraz `mix(luma, c, 0.94)`, potem `(c − 0.074) · 1.75`, potem
`* (1.02, 1.08, 1.09)`. Dwie iteracje z pomiarem (pierwsza zaniżyła jasność do 54): **wynik (70,5 69,2 63,0),
saturacja 22,7** — jasność i barwa w granicach błędu top-down; kontrast p10/p90 35,3/121,5 (cień zostaje jaśniejszy
niż w top-down, bo tam w cieniu nie ma ambiensu wcale). Zrzut `/tmp/grade3.png`.

**2. Jeden folder na assety: `reG2-3D/assets/`** (`models/` — 85 glb + indeksy, 7,8 MB; `atlases/` — 50 plików,
140 MB). `cp -a` z `GTA2 DATA/addons`. W `port/CMakeLists.txt` target `reg2_assets` (ALL) z
`cmake -E copy_directory_if_different`: przy każdym buildzie kopiuje **to, co się zmieniło** do
`<build>/addons/{models,atlases}` i do `../GTA2 DATA/addons` (gdy ten folder istnieje; ścieżkę można nadpisać
`-DREG2_DATA_DIR=`). Koszt: **0,1 s**. Sprawdzone: zmiana pliku w `assets/` trafia do obu miejsc po `cmake --build`
(probe `_sync_probe.txt`), a gra dalej ładuje 85 modeli i `./addons/atlases/car.rgba`. Upstream `reG2/` nietknięty —
assets są w naszym drzewie.

## Tura 66 — celownik nad głową

Celownik gry rysuje się w **dokładnym środku ekranu** (0.50), a przy poprzednim kadrze czubek głowy był na 0.49 —
kółko siadało na włosach. Cel podniesiony: `kCameraDistance` 0.55 → **0.63**, `kFocusHeight` 0.31 → **0.37**
(pitch bez zmian, −0.06). Policzone dla postaci 0.315 komórki: głowa **0.57**, stopy **0.99** (cała sylwetka pod
środkiem, stopy na dolnej krawędzi). Zmierzone na zrzucie `/tmp/cam_ret.png`: głowa ≈ 0.58, celownik 0.50 —
jest ~8 % ekranu odstępu, wcześniej nachodził.

## Tura 67 — dziury wypełnione, kamera w aucie, szyby zlane z bryłą

**1. Dziury (oba zrzuty).** Bake liczy **708 komórek z kolizją, w których nie narysował nic** — top-down ich nie
widział, a z kamery 3D były to czarne okna w pustkę (przy krawężniku, pod wiaduktem). Teraz każda dostaje **zamknięty
prostopadłościan**: góra i **spód** w najczęstszym kaflu lidu mapy (widać też od dołu, jak chciałeś), boki w
najczęstszym kaflu ściany; tylko ściany, za którymi jest powietrze (sąsiad na tym poziomie nie jest solid). Świat
315 509 → **319 131 trójkątów**, +17 batchy. Wymagało to `ContinueCapture()`: bity dziur liczą się **po**
`EndCapture()`, więc capture otwiera się ponownie bez czyszczenia.
```
[render3d] holes dressed: 708 cells, 1811 faces
```

**2. Kamera w pojeździe.** `sDistanceScale = 2.5` gdy gracz jest w aucie (`kCameraDistance 0.63 → 1.57`
komórki) — przy pieszej ramce kamera była w bagażniku.

**3. Auta: szyby zlane z bryłą + klamki.** Kabina (szkło) była o 5 % węższa na końcach i zaczynała się tuż pod pasem
— czytelna półka wokół kabiny. Teraz pierścień podstawy ma szerokość kadłuba w tym przekroju (`taper 0.95 → 0.98`)
i wchodzi **10 % wysokości pasa w dół, w kadłub**, więc szczeliny nie ma z żadnej strony. Plus **klamki** (4 pudełka)
pod linią pasa. 1080 → **1116 trójkątów**, plan IoU min 0.871 / śr. 0.936. Wszystko wygenerowane w
**`reG2-3D/assets/models`** i zsynchronizowane buildem do `GTA2 DATA/addons`.

## Tura 68 — narzędzie audytu mapy i shader wody

**1. `tools/audit_map3d.py` — audyt całej mapy w 3D.** Skrypt generuje siatkę waypointów (domyślnie co 32 komórki),
uruchamia grę w tle z `REG2_3D_SELFTEST` (teleport), `REG2_3D_FULLSHOT_EVERY` (zrzut na każdym przystanku) i
`REG2_3D_HOLEVIEW=1` (niebo pod horyzontem na magenta), po czym liczy piksele: **magenta** = widać przez dziurę,
**ciemne** = podłoga pustki. Wynik: `report.csv` (x, y, magenta, dark, klatka) + lista najgorszych komórek.
Uruchomione: 64 przystanki × 5 klatek, 1,5 mln pikseli magenta — najgorsze na **krańcach mapy** (16,16 / 208,16 /
240,176), czyli zewnętrzna pustka, nie dziura w mieście. Poprawiona metryka: liczy się **środkowy pas kadru**
(kadr 320×180 → wycinek 60..260 × 40..120), bo dół zawsze wypełnia pustka/niebo i maskował prawdziwe dziury.

**2. Shader wody.** `gGtx_0x106C->IsWaterTile` → 12 tekstur kafli wody rozpoznanych w bake (przez `GetTile` +
cache) i przekazanych rendererowi (`PortWorld3D::AddWaterTexture`); batch z taką teksturą dostaje `uWater = 1`,
a shader świata (FS) faluje **normalną** i lekko barwi powierzchnię funkcją pozycji świata i czasu (`uTime`):
`n = normalize(n + vec3(sin(x·6.5 + t·1.9) + sin(y·5.1 − t·1.4), cos(x·4.3 − t·1.1) + cos(y·7.3 + t·1.6), 0) · 0.16)`,
`albedo = mix(albedo, (0.055, 0.105, 0.135), 0.18)`. Bez zawijania UV — działa na każdym układzie tekstury.
Stan per-batch (jak `uAlphaTest`) jest cache'owany, `uTime` ustawiany raz na klatkę.

**Weryfikacja:** build czysty, 90 klatek → `[render3d] water: 12 tile textures`, `world: 319131 triangles`,
`EXIT=0`.

**Jeszcze nie zrobione z tej listy** (do następnej tury): obniżenie jezdni względem chodnika — bez tessellacji,
w bake (opuszczenie lidów komórek z `mArrows` o ~0.04 i pasek krawężnika), oraz głowy NPC i dodatkowe kości.

## Tura 69 — krawężnik: jezdnia niżej od chodnika (bez tessellacji i bez zmian w mapie)

**Pomysł:** tessellacja nie jest do tego potrzebna i podniosłaby wymagania GL, a mapy nie wolno ruszać — więc
nierówność robi **bake**, na już przechwyconej geometrii. Komórka z **`mArrows != 0`** (strzałki ruchu) to jezdnia.

**1. `PortWorld3D::LowerRoadSurfaces(drop, isRoad)`** (nowe API w `world3d_capture.hpp`) — przechodzi po
`RawTriangle` i opuszcza **tylko trójkąty poziome leżące dokładnie na wierzchu swojej komórki** (`z = level + 1`),
których komórka jest jezdnią. Ściany i rampy (`slopeBits != 0` i `!= 0xFC`) zostają nietknięte — skos jest z
kilku czworokątów na różnych wysokościach, więc opuszczenie go wycięłoby w nim stopień.
```
[render3d] kerb: 32317 road triangles lowered by 0.030
```

**2. Pasek krawężnika.** Opuszczona jezdnia spotykająca komórkę, która *ma lid* na tym poziomie, zostawiłaby czarną
szczelinę na szerokość ulicy. W tym samym `ContinueCapture()`, w którym ubierane są dziury, powstaje **cienki
pionowy pasek** (`0.03` wysokości) w **kaflu lidu samej jezdni** (`resolveTile(pB->mLid)`, fallback = najczęstszy
lid mapy). Tylko tam, gdzie sąsiad ma lid — przy ścianie lub powietrzu różnicę zasłania już ściana.
```
[render3d] kerb faces: 10541
```
Świat 319 131 → **340 213 trójkątów**, 9 107 batchy (było 9 097).

**3. Aktorzy nie wiszą.** Kamień (0.03 komórki ≈ 10 % wzrostu peda) byłby widoczny pod stopami na jezdni, więc
`SpriteZ(p)` w `frame3d.cpp` (używane w 6 miejscach rysowania i w **fokusie kamery**) odejmuje drop, gdy sprite
stoi na komórce jezdni: `floor(x), floor(y), lround(z) - 1` → `PortWorldBake::RoadCell`. Kamera schodzi razem z
postacią, więc kadr się nie rozjeżdża. `REG2_3D_NOKERB=1` wyłącza całość (A/B: jezdnia i aktorzy na wysokości
chodnika) — `sKerbDrop` = 0 powoduje, że `KerbDrop()` zwraca 0 i kompensacja też jest wyłączona.

**Weryfikacja:** build czysty; 140 klatek headless → `kerb: 32317`, `kerb faces: 10541`,
`world: 340213 triangles, 9107 batches`, zrzut OK. A/B na parkingu przy spawnie (gracz na chodniku, kamera w tej
samej pozycji): różnica 4 717 px w wąskim pasie **przy krawędzi jezdni** (1 px przesunięcia w odległości ~10
komórek), bez czarnych szwów i bez artefaktów. Audyt `tools/audit_map3d.py --step 40 --frames 4` przed/po:
magenta 245 985 → 246 135 (+0,06 %), dark 10 293 → 10 669 — wzrost tylko na przystankach, gdzie teleport wrzuca
kamerę w geometrię (tam każda zmiana geometrii zmienia zasłonięcie pustki), żadnej nowej dziury.
Top-down nietknięty: zmiany tylko w `renderer/world3d*.cpp`, `src/world3d_bake.cpp`, `src/frame3d.cpp` (ścieżka
rysowania 3D).

## Tura 70 — głowy NPC, szkielet i cykl chodu

**1. Głowa (`tools/peds.py`).** Poprzednia głowa czytała się jak **maska**: płyta twarzy szersza od czaszki
(`skull_r * 1.42`) i dwa czarne pudełka zamiast oczu, czyli okulary. Teraz:
- **sklepienie czaszki** z 7 pierścieni (było 5), najszersze na wysokości skroni, zamykane na czubku;
- **żuchwa** zwężająca się do brody (stożek zamiast pudełka) + mały podbródek;
- **oczodoły**: ciemne zagłębienie → **białko** (nowy materiał `ped_eye`, poza szóstką slotów palety, więc renderer
  zostawia mu kolor z pliku: 0.84,0.84,0.80) → **źrenica** → powieka i brew w kolorze włosów (brwi rozdzielone,
  wcześniej zlewały się w jedną czarną belkę);
- **nos** jako stożek wychodzący z twarzy (4 pierścienie) zamiast skrzynki, **usta** jako linia + dolna warga;
- **uszy** całe w skórze (ciemna fałda czytała się jak nauszniki);
- **włosy**: czapka z 5 pierścieni **wyraźnie większa od czaszki** (1.06 → 0.34) — przy różnicy 4 % góra głowy
  wyglądała na łysą z cienką obwódką, a belka „hairline" na czole dawała opaskę (usunięta), plus **tylna płyta**
  szeroka na całą czaszkę (`1.86 r`, na jej powierzchni) i **bokobrody** przed uszami.
- **ramiona**: górny pierścień rękawa opuszczony i zwężony (`0.0145 r`), barki (`Shoulder` sphere 0.019) schowane —
  linia ramion opada zamiast tworzyć półkę na wysokości czubka rękawa („coat hanger").

**2. Szkielet.** Kości, o które chodziło (łokcie = `ForeArm`, kolana = `Calf`, biodra = `Thigh` + `Pelvis`) **już są**
od tury 59 razem z `Shoulder.L/R`, `Toe.L/R` i `Spine`/`Chest`; rig ma 22 kości, shader bierze **24** (`uBones[24]`),
więc jest miejsce na dwie — na razie nie wykorzystane (nie było potrzeby: każdy staw, który ma się ruszać, ma kość).

**3. Animacja (`JointAnim`, `models3d_draw.cpp`).** Doszły: nowa `MatRotationY` (skręt w pionie) i
`MatTwistAndRoll(yaw, roll, lean)` składające trzy obroty; **miednica skręca** (`yaw 0.10·amp`) i **przenosi ciężar**,
**talia** bierze połowę skrętu z powrotem, **klatka** skręca przeciwnie do bioder (`-0.13`) — to jest ten ruch,
którego brakowało. Dodatkowo: kolano podpierającej nogi lekko się ugina (`0.11`), stopa ma **heel strike**
(`0.16·amp`), ramiona trzymają się nieco od tułowia, bark unosi się z ramieniem, **nadgarstek** zostaje z tyłu
(`Hand`), szyja i głowa **kontr-obracają** ruch klatki (głowa stoi stabilnie), głowa kiwa się dwa razy na cykl.
`Pelvis`/`Spine`/`Chest`/`Neck`/`Head` używają złożenia trzech obrotów — wcześniej `Chest` miał dwa, teraz wszystkie.

**Weryfikacja:** `peds.py` → 2156 trójkątów na model (było 1700), size 0.158×0.397×0.116, `mats 6` (7 wpisów w
pliku), 85 modeli w grze, `0 failed`. Podgląd `modelsheet.py --size 900`: głowa z przodu czytelna (włosy,
brwi, białka i źrenice, nos, usta, uszy), plecy w całości we włosach. W grze: `REG2_3D_TESTMODEL=83`
(`ped_158`, indeks tablicy, nie numer modelu), `REG2_3D_TESTWALK=0.0` vs `1.57` — ramiona wyraźnie w innych
pozycjach, 4254 px różnicy, model się nie rozjeżdża. Zrzut z gry 2560×1440 OK.

**Do następnej tury:** dopracowanie świateł (mokra jezdnia, odbicia, balans nocy/zmierzchu) — jedyny punkt z listy,
który został.

## Tura 71 — światło: balans nocy i odbicie w wodzie; modele drzew i krzaków

### Światło

**1. Noc nie jest już granatowa.** Chodnik patrzy w górę, więc dostaje **cały** ambient nieba bez osłabienia — przy
`nightSkyAmb 0.175/0.205/0.280` cała ulica świeciła na niebiesko, a ściany szły w czerń. Teraz
`nightSkyAmb = 0.152/0.172/0.216`, `nightGroundAmb = 0.076/0.071/0.078`, `nightColour = 0.120/0.135/0.185`, a latarnie
mają `strength = dim * 1.30` (było 1.15) — noc ma nieść światło lamp, nie niebo. Pomiar na tym samym kadrze
(godz. 22, spawn): luma **35.5 → 30.5**, średnia (34.0, 36.1, 36.2) → (30.3, 31.0, 28.5) — mniej niebiesko, nie
ciemniej niż trzeba (dzień bez zmian: luma 86.0 przed i po).

**2. Woda odbija.** `uWater` dostaje **Fresnel**: `fres = pow(1 - dot(n, view), 4)`, `albedo = mix(albedo, uSkyColour,
fres*0.55)` — kanał na poziomie oczu czyta się jako kanał, a nie jako niebieska podłoga; plus prawdziwy błysk
(`specular 0.85`, `shininess 140` zamiast 0.02/24) na fali normalnej, więc słońce, księżyc i niebo łapią refleks.

### Drzewa i krzaki (`tools/trees.py`)

**Co gra ma naprawdę.** Przemiatanie całej mapy (`REG2_3D_OBJDBG` ze 100 przystanków, plus `object` w wydruku):
w tej dzielnicy rysowany jest **jeden** obiekt — 201 (broń), a `MPMapObjects` ma **0** wpisów; tabela definicji
obiektów mapy ma 24 pozycje (`0..23`) w rozmiarach `0.12–0.56` komórki, czyli drobnica (pudełka, stojaki), nie
drzewa. W enumie obiektów gry jest tylko `bush_11` i `moving_bush_123` — **drzew w GTA2 nie ma jako obiektów**,
są malowane kaflami mapy. Stąd: krzaki podpinają się pod obiekty, a drzewa są gotowe do postawienia (kolejny krok).

**Generator.** `python3 tools/trees.py assets/models` → `tree_0` (liściaste: pień + 3 gałęzie + 5 kęp liści,
785 tri), `tree_1` (choinka: 4 stożki, 144 tri), `tree_2` (palma: krzywy pień + 8 frondów, 300 tri), `bush_0` (600),
`bush_1` (642). Materiały `veg_bark`, `veg_leaf`, `veg_leaf_dark` — **sRGB**, bo renderer dekoduje kolor materiału
tak samo jak teksturę (`ToLinear`): pierwsze wartości były linearne i każdy pień wychodził czarny. Wysokość 2.2
komórki dla drzew, ~0.4–0.7 dla krzaków, podstawa na y=0.

**Podpięcie.** `TagFromFileName`: `tree_` → kind 4, `bush_` → kind 5; `PortModels3D::FindTree/FindBush`; w hooku
sprite'ów `Object* pObject = p->AsObject2C()` → `bush_11` rysuje `bush_0`, `moving_bush_123` → `bush_1`, resztą
dalej jest billboard. `REG2_3D_TESTMODEL` obsługuje oba nowe kindy (drzewo/krzak jako statyczny model przed kamerą).

**Weryfikacja:** 90 modeli, `0 failed`; `modelsheet.py`: brak odwróconych trójkątów poza jednym w `bush_1`;
w grze wszystkie pięć modeli wstawione `REG2_3D_TESTMODEL=87..89,0,1` — czytelne, kolory po korekcie stonowane.

**Do ustalenia na następny krok:** skoro drzewa w mapie są kaflami, trzeba je jakąś metodą rozpoznać w bake
(np. po teksturach kafli liści) i w tych komórkach stawiać `tree_N` zamiast płaskiego kafla — albo postawić drzewa
wprost z listy komórek (np. wzdłuż chodników w dzielnicy). Do decyzji.

## Tura 72 — krzaki: podmiana sprite'ów na modele (i co naprawdę jest w puli obiektów)

**Kontrola puli obiektów.** Nowy przełącznik `REG2_3D_POOLDBG=1` przechodzi po `gObject_2C_Pool`
(`GetFirstUsed()` → `mpNext`) i wypisuje **wszystko**, co poziom trzyma — nie to, co akurat widzi kamera:

```
[pooldbg] 172 sprites in the list; by sprite type: 1:24 4:148
[pooldbg] by object idx: 139:12 141:12 163:3 176:3 178:6 180:6 201:7 202:11 203:8 204:7 205:5 206:9
                          208:7 209:8 216:3 217:3 230:5 231:5 232:7 233:5 234:5 235:7 236:4 237:5 239:4 286:15
```
W tej dzielnicy (Industrial, start misji) **nie ma ani jednego krzaka**: 172 obiekty to bronie (201–209),
power-upy (230–239), ikony (286), dźwigi (139, 141) i telefony (163–180). Wcześniejszy przemiał 100 przystanków
kamerą widział tylko obiekt 201 — bo tylko on stał blisko. `gObject_5C->mSpriteList` jest pusty, bo trzyma wyłącznie
definicje z `instance_limit_kind::sprite_list_3` (te, które gra musi przycinać) — dlatego liczymy z puli.

**Podmiana sprite'ów.** Hook w `frame3d.cpp` (z tury 71) łapie oba wegetacyjne obiekty gry:
`bush_11` → `bush_0.glb`, `moving_bush_123` → `bush_1.glb`; wszystko inne zostaje billboardem. Sprawdzone
końcowo w grze: `REG2_3D_TESTBUSH=1` tworzy prawdziwy obiekt `objects::bush_11` przed kamerą
(`gObject_5C->NewPhysicsObj`, `FindGroundZForCoord`), gra rysuje go przez sprite hook i w kadrze stoi **model
krzaka** (nie sprite) — log `[render3d] test bush: spawned at 44.50 103.80 z 2.00`.

**Drzew** nie ruszamy — w GTA2 nie ma obiektu drzewa (tylko `bush_11` i `moving_bush_123`), więc modele `tree_0..2`
zostają w `assets/models` i czekają, aż będzie je gdzie postawić.

## Tura 73 — shadery: trawa, relief z kafla, mokra jezdnia

Wszystko w fragment shaderze świata: **żadnych zmian w danych mapy ani w geometrii**, każdy efekt ma przełącznik do
porównania A/B.

**1. Trawa (`uGrass`).** W bake: kafle, które tile set sam oznacza `tile_spec::grass_dirt_floor` (przez
`gGtx_0x106C->mSpec[t]`), idą do `PortWorld3D::AddGrassTexture` → batch dostaje `uGrass = 1`.
```
[render3d] grass: 12 tile textures, 6174 cells
```
Shader dokłada dwie warstwy proceduralne na kafel: **ziarno** (drobne pasemka, `sin(x·37)·sin(y·41)`) i **kępki**
(`sin·sin` o okresie ~1 komórki) plus **wiatr** — wolna fala o okresie kilku komórek, która buja jasnością i normalną.
Pierwsza wersja nie miała skalowania z odległością i **aliasing** dawał na trawniku w dali prążki — teraz
`foot = length(dFdx(vWorld))`, `near = clamp(0.055/foot, 0, 1)` wygasza drobne warstwy z odległością, wiatr zostaje.
`REG2_3D_GRASSDBG=1` wypisuje pierwsze komórki z trawą (67,25 lvl 1 — tam zrobione zrzuty).

**2. Relief z własnego kafla (`uBump`).** Kafel GTA2 ma w sobie własne cieniowanie (cegła, fuga, bruk). Licząc jego
jasność jako wysokość i biorąc pochodną po powierzchni (`dFdx/dFdy` w przestrzeni świata, baza styczna z normalnej),
shader przechyla normalną — spoiny wpadają do środka, lico cegły wychodzi i łapie słońce. Bez dodatkowej tekstury i
bez ruszania siatki. `grad` jest clampowany do ±0.6, żeby sylwetka kafla przy ścianie nie robiła czarnej plamy.
`REG2_3D_NOBUMP=1` wyłącza. A/B na tym samym kadrze: ściana z cegłą wyraźnie czyta się reliefem, dach i dalsze
budynki bez zmian.

**3. Mokra jezdnia (`uRoad`).** Bake oznacza tekstury lidów komórek z `mArrows != 0` (73 kafle) i batch dostaje
`uRoad = 1`. Shader: `puddle` z szumu światowego (okres ~1.5 komórki), `damp 0.42..1.0`, `albedo *= 0.90+0.10·damp`,
`specTint += 0.22·damp`, `shininess 24 → 90` — czyli ciemniejsze, błyszczące łachy tam, gdzie stałaby woda.
Kontrast celowo mały (w południe ulica ma wyglądać jak w top-downie). `REG2_3D_NOROADWET=1` wyłącza. A/B: 453 985 px
różnicy, średnia 3.98/255.

**Kontrola pickupa SMG (obiekt 201).** Podmiana dotyczy wyłącznie `bush_11` i `moving_bush_123`; sprawdzone w biegu
z `REG2_3D_OBJDBG` + `REG2_3D_TESTBUSH` w okolicy pickupa (44.5, 105.5):
```
[objdbg] object 201 type 4 sprite 27 palette 2 remap 0: 0.38 x 0.28 cells at 44.5 105.5   ← sprite, jak był
[objdbg] object 11  type 5 sprite 24 ... at 44.0 104.8
[objdbg] object 11 drawn as bush model 0 at 44.0 104.8                                    ← tylko krzak
```
Progu `objects::bush_11` nie da się pomylić z bronią (201) — to inne id, a kod sprawdza tylko te dwa.

**Weryfikacja:** build czysty, 90 modeli `0 failed`, świat 340 213 tri, zrzuty 2560×1440 OK, brak błędów shaderów.

## Tura 74 — cienie przez wycinane kafle + diagnoza „pomieszanych” dachów

### Cienie: światło przechodzi przez wycinane fragmenty

Pass cienia (`uShadowPass`) zwracał biel od razu, więc **każdy** kafel — także ten, który gra rysuje z
wycięciem (siatka, barierka, rusztowanie, lampa z dziurą) — rzucał cień jak pełny blok. Teraz w FS świata, gdy
`uShadowPass && uAlphaTest`, kafel jest próbkowany i `texel.a < 0.5` idzie w `discard`; nieprzezroczyste kafle
korzystają z szybkiej ścieżki i nie tykają tekstury. To samo w FS sprite'ów (billboard ma cień swojego własnego
zarysu, nie prostokąta). `REG2_3D_NOCUTSHADOW=1` przywraca stare zachowanie do porównania.
A/B w elektrowni (rusztowania, widok z godz. 10): **167 717 px** różnicy, bbox (775,343)-(2531,1439).

### Dlaczego dachy wyglądają „pomieszane” — to nie błąd nakładania tekstur

Zgłoszenie: na dachach wież jest **beżowo-brązowy trójkąt** przecinający czerwone gonty. Diagnoza (narzędziami,
nie na oko):

1. `REG2_3D_PICK` w ten trójkąt: najbliższy trójkąt to **poziomy lid** komórki (67,27) na poziomie 2, `z = 3.0`,
   kafel **0x1a8** (424), `alpha = 1`. Uv w miejscu piksela (14.45, 46.57) → w kaflu **przezroczysty**.
2. `REG2_3D_CUTVIEW=1/2`: te piksele należą do batcha z wycięciem i idą w `discard` (CUTVIEW=2 maluje je na cyan,
   CUTVIEW=1 — po teście alfy — już nie). Czyli lid **przepuszcza** widok.
3. `REG2_3D_SOLOBATCH` (binary search po 9107 batchach, 14 biegów): piksel rysuje **batch 3932** — trójkąty
   **innego budynku**: x 45..64, y 40..52, `z 4..7`, kafel 64×64, `alpha 0`. `REG2_3D_POSVIEW` potwierdza:
   `fract(x) 0.729` → x = **50.7**, y = 43.2, z = 4..5 (czyli nie 67.7, jak sugerował wygląd!).
4. Kafel 0x1a8 (424) to **pasek** — 12 % nieprzezroczystych pikseli (8 z 64 rzędów), reszta transparentna.

Czyli: tekstury **są** nakładane tak jak w mapie (ten sam kafel, ta sama rotacja z bitów `top_word >> 13`, te same
uv co w `MapRenderer`). Beżowy trójkąt to **dach odległego budynku widziany przez wycięty kafel kalenicy** wieży.
W top-downie patrzysz w dół: przez dziurę widzisz kafel dachu pod spodem. W 3D z ulicy patrzysz w górę: przez tę
samą dziurę widzisz niebo i dalsze budynki — stąd „pomieszane tekstury”.

**Próba naprawy i dlaczego jej nie zostawiłem.** Domknięcie takich lidów kaflem z komórki pod spodem
(`CloseCutOutLids`) — co top-down pokazuje przez dziurę. Działa dla kalenicy (84 ogniwa), ale ten sam kafel
(0x240, 9 % przezroczystości) stoi też jako **barierka nad ulicą**: domknięcie jej kaflem z dołu (trawa)
rysowało trawiasty sufit nad całą ulicą (1063 ogniwa, widać na zrzucie). Cofnięte — świat znów 340 213 trójkątów.
Do decyzji: domykać tylko kalenice (np. po kształcie — kafel paska + ściany + dach pod spodem), czy zostawić jak
jest.

### Naprawiony błąd narzędzia

`PickScreen` chodził po promieniu **do tyłu**: po trafieniu ustawiał `lastT = bestT * 0.999`, więc kolejna pętla
szukała trafień *przed* najbliższym i zawsze zwracała ten sam trójkąt (przez co „co jest za dziurą” było
nieodpowiadalne). Teraz dolna granica rośnie (`hitT <= lastT` odrzuca), a pick wypisuje kolejne warstwy.

**Nowe przełączniki:** `REG2_3D_CUTVIEW=1|2`, `REG2_3D_POSVIEW=1`, `REG2_3D_SOLOBATCH=lo:hi`,
`REG2_3D_BATCHDBG=<n>`, `REG2_3D_NOCUTSHADOW=1`.

## Tura 75 — test tekstur: 3D z góry kontra oryginalny top-down

Narzędzie `tools/audit_textures.py`: przechodzi mapę komórkami, robi zrzut **z góry w 3D** i **ten sam przystanek
w oryginalnym top-downie**, porównuje wycinki i wypisuje najgorsze przystanki (`report.csv`,
`pair_NN_x_y.png`). Mapa i kafle są przyjęte za poprawne — szukamy miejsc, gdzie **renderer 3D** kładzie zły kafel,
obraca go źle albo pokazuje inny.

### Co musiało być naprawione, żeby porównanie w ogóle miało sens

1. **Kamera 3D z góry była obrócona.** `BuildCamera` przy pionowym rzucie ma zerowy iloczyn wektorowy i podstawę
   trzeba nazwać ręcznie. Pierwsza wersja dawała obraz **przemieszczony w pionie** (oś +y do góry), druga —
   **obrócony o 180°** (znaki na ścianach czytane od tyłu). Poprawnie: `right = (cos yaw, -sin yaw, 0)`,
   `up = (-sin yaw, -cos yaw, 0)` — czyli `+x` w prawo, `+y` w dół ekranu, tak jak w `MapRenderer`
   (`screen_y = (y - camY) * scale + centerY`). Podstawa jest wtedy **lustrzana** względem tej, którą liczy
   zwykły iloczyn wektorowy (bo mapa ma `y` rosnące na południe), ale nic nie jest cullowane, więc świat rysuje się
   poprawnie. Widok TPP (zwykły, nie pionowy) zostaje nietknięty.
2. **Chodzenie po mapie w 2D musi być jednym procesem na przystanek.** Postać przeniesiona w nowe miejsce bywa
   przejmowana przez skrypt misji: po dwóch–trzech teleportach w jednym biegu na ekranie jest ekran powitalny
   dzielnicy („So you made it to the Industrial District…”) albo ściana „GET STUCK IN REVERSE”, a nie mapa.
   `run_2d_stop()` liczy się z tego: jeden bieg = jeden przystanek.
3. **Pozycja i wysokość są wyznaczane, nie zgadywane.** Kafel w 2D to `mScreenScale.x / (camZ + 8 - z)` pikseli
   (sprawdzone na pasach jezdni: 243.5 px przy 243.4 z wzoru, sprite na `z = 2.00`). Z tej liczby wychodzi wysokość
   kamery 3D; kontrolnie `REG2_3D_GRIDDBG=1` stawia cztery płaskie znaczniki o jedno ogniwo od stóp, więc skalę
   obrazu 3D da się **zmierzyć** (≈240 px/ogniwo — zgadza się w ~2 %).
   Porównanie szuka już tylko szczątkowego zoomu (0.97–1.03) i przesunięcia; po przebiegu drukowana jest linia
   `alignment: cell X,Y … zoom Z, offset …` — zoom != 1 albo offset != 0 znaczy, że kamera stoi nie tam, gdzie trzeba,
   i żadnego przystanku poniżej nie wolno czytać jako różnicy kafli. Przystanek, na którym gra przesunęła postać albo
   kamera nie stoi nad nią (±0.2 ogniwa), jest **odrzucany**. Przystanki bez struktury (asfalt, dach — rozrzut
   jasności < 10) są wypisywane, ale nie rankingowane: nie ma tam czego porównywać.

**Uwaga o błędzie w metryce, który zjadał wyniki:** okno w obrazie gry było o 128/96 szersze od szablonu, a oba
cięte były tą samą frakcją obrazu — porównanie czytało ten stosunek jako stały błąd zoomu (0.75) i „kalibrowało”
kamerę w nieskończoność. Teraz szablon jest zawsze tej samej wielkości, a `zoom` mówi wprost, ile razy szersze
jest okno w grze (czyli ile razy większa jest komórka w 2D niż w 3D).

### Nowe przełączniki

* `REG2_2D_SELFTEST=<plik>` — chodzenie po przystankach w oryginalnym top-downie (linie `x y z frames`).
* `REG2_2D_SHOT=<baza>.png` — zrzut klatki logicznej gry na przystanku (`baza_0000.png`).
* `REG2_3D_TOPDOWN3D=1` + `REG2_3D_TOPDOWNDIST=<ogniwa>` — kamera 3D pionowo nad postacią (bez `Clearance`,
  z podstawą jak wyżej).
* `REG2_3D_OPENSTEP=<krok>` — komórki, które mają chodnik na poziomie postaci i **nic nad nim** (tylko takie da się
  porównać z góry).
* `REG2_3D_GRIDDBG=1` — cztery płaskie znaczniki o jedno ogniwo od stóp: linijka do zmierzenia skali obrazu 3D.
* Log `[topdown-audit] stop N at X Y wanted A B cam CX CY z CZ zoom Z scale S` — gdzie gra naprawdę postawiła
  postać i gdzie skończyła kamera.

### Pierwsze wyniki (31 przystanków, krok 32, godz. 18)

Mediana dopasowania 0.64, najlepsze 0.79 (przystanki zgodne kafel w kafel — np. `176,16`: tablice „GOLD MINES”
i „MAX PAYNT” w tych samych miejscach i tej samej wielkości). Najsłabsze:

* **`144,240` (0.13)**, **`176,80` (0.16)**, **`240,48` (0.20)** — na `176,80` 3D pokazuje **kostkę ceglaną**
  tam, gdzie gra pokazuje **płyty chodnikowe** (ten sam układ, inna faktura) — do sprawdzenia `REG2_3D_PICK`
  i `MAPDBG`, czy 3D bierze kafel z właściwego poziomu.
* `176,80` i `144,240` mają też w 3D tekst misji na ekranie (HUD) — to artefakt testu, nie błąd tekstur.
* `240,48` (0.23) i `176,80` (0.43) to **ta sama różnica**: 3D rysuje chodnik **brązową cegłą**, gra — **szarymi
  płytami** (ten sam układ, inne kafle). To już nie zoom ani jasność: trzeci przystanek do sprawdzenia przez
  `REG2_3D_PICK` / `MAPDBG` (który kafel i który poziom bierze bake).
* Różnice jasności (3D ciemniejsze) i **paralaksa**: 3D z góry to perspektywa (kamera 4.2 ogniwa nad postać), więc
  skrzynie i mury są przesunięte na zewnątrz względem ortodoksyjnego top-downu — na przystankach z wysokimi
  obiektami (np. `144,240`, skrzynie) samo to zaniża wynik.

Uruchomienie:

    python3 tools/audit_textures.py --step 32 --out /tmp/texaudit --keep

## Tura 76 — przebieg po mapie: co 3D jeszcze ubiera sam (brakujące kafle i ich obrót)

`REG2_3D_TILEDUMP=<csv>` w pieczeniu świata: każda powierzchnia, której **gra sama nie narysowała**, a 3D musiało
ją ubrać. Pieczenie i tak przechodzi 256×256×8 komórek, więc to jest przebieg po całej mapie — do listy trafia
`x,y,level,side,tile,mode,reason`:

* `tile` — numer kafla z mapy (0 = ściana bez kafla, samo `wall` w słowie),
* `mode = word >> 13` (0xE000) — **dokładnie ta liczba, na którą przełącza się `MapRenderer::TransformTriangleUVs`**
  (odbicie / obrót kafla),
* `reason` — 2 = mapa nazywa kafel, którego nie ma w cache, 3 = pożyczony od sąsiada, 4 = kafel zapasowy
  (najczęstszy w tej mapie), 5 = dziura, którą pieczenie domknęło samo.

Wynik przebiegu (cała mapa, 1 bieg):

    [render3d] fallback tiles: wall 109 (3038 cells), lid 757 (3681 cells)
    [render3d] holes dressed: 708 cells, 1811 faces
    [render3d] tiledump: 10588 dressed faces (unresolved 0, borrowed 7100, fallback 2650, holes 838)
    [render3d] tiledump modes: none 10528, 35 4 10 7 3 1 0

Czyli:

1. **Brakujących tekstur ( reason 2 ) nie ma ani jednej** — każdy kafel, który mapa nazywa, cache oddaje.
   Dziury w 3D to nie brak tekstury, a powierzchnie, których **gra nie narysowała** (wall bit bez kafla:
   10 588 powierzchni; 7100 pożyczonych od sąsiada, 2650 na kaflu zapasowym).
2. **60 powierzchni ma `mode != 0`** — kafel z mapy z odbiciem/obrotem, a łaty pieczenia kładą kafel **prosto**
   (`{0.5,0.5}..{63.5,63.5}`). To jest ten „zły obrót”, o który chodziło. Większość z nich to `tile 0`
   (mapa nie ma tam żadnego kafla, więc obrót nic nie zmienia), ale **9 to dziury z własnym kaflem mapy**:
   `11,124 lvl2 tile 635 mode1`, `173,218 lvl3 tile 794 mode1`, `168,220 lvl3 tile 794 mode1`,
   `8,224 lvl3 tile 937 mode5`, `47,63 lvl4 tile 588 mode1`, `8,238 lvl5 tile 939 mode1`,
   `44,238 lvl5 tile 939 mode1`, `8,239 lvl3 tile 937 mode4`.
   Tam pieczenie zamiast kafla z mapy wstawiło kafel zapasowy — i prosto.

**Co zostało do naprawy (kolejność):**

1. Dziury z własnym kaflem mapy: użyć **tego** kafla (i jego `mode`), zamiast `pFallbackWall/pFallbackLid`.
2. Nauczyć łaty pieczenia obracać UV tak samo jak `TransformTriangleUVs` (7 wariantów `word >> 13`).
3. `tile 0` + wall bit (10 588 powierzchni): to nie błąd tekstury, tylko brak kafla w mapie — 3D ma prawo
   pożyczyć kafel od sąsiada; można by tylko poprawić *wybór* sąsiada (dziś zawsze ten sam kierunek).

**Nowe przełączniki:** `REG2_3D_TILEDUMP=<plik csv>`.

## Tura 77 — naprawa kafli: własny kafel mapy w dziurach i obrót z bitów 0xE000

Dwie rzeczy z przebiegu tury 76, wyłącznie po stronie renderera (pieczenie świata w `port/src/world3d_bake.cpp`):
żadnych zmian w logice gry, w danych mapy ani w assetach.

1. **Dziury biorą własny kafel mapy.** Przy domykaniu dziury (`holes dressed`) każda ściana i wieko komórki ma
   teraz swój **własny wyraz z mapy** (`mLeft/mRight/mTop/mBottom/mLid`): jeśli nazywa kafel, którego cache oddaje,
   idzie on — z własnym trybem odbicia/obrotu. Kafel zapasowy (najczęstszy w mapie) zostaje tylko dla komórek,
   których wyrazy nie mają kafla wcale. Z 838 domkniętych ścian **212 ma własny kafel** (43× kafel 11,
   18× 16, 15× 132, po 11× 667, 9× 729, 9× 699…), z czego **8 z odbiciem/obrotem** — wcześniej wszystkie te
   ściany dostawały kafel zapasowy na płasko.
2. **Obrót z `word >> 13` jest respektowany.** Nowa funkcja `TileUv(mode, u, v)` odtwarza siedem przypadków
   `MapRenderer::TransformTriangleUVs`: bit 0x2000 to lustrzenie w `u`, dwa bity nad nim to ćwierć obrotu w prawo.
   Sprawdzone na przypadkach z gry: `0x2000` → `(u,v)→(64−u,v)`; `0x4000` → `(v,64−u)` (obrót 90°);
   `0x8000` → `(64−u,64−v)` (180°); `0xC000` → `(64−v,u)` (270°); `0x6000/0xA000/0xE000` = lustrzenie + obrót.
   Stosowana do łat ścian, wiek i dziur, ale **tylko gdy wyraz nazywa własny kafel** — przy `tile 0` te trzy bity
   nie są obrotem niczego, a pożyczony kafel sąsiada ma iść tak, jak u sąsiada.

Sprawdzenie po zmianie: świat buduje się tak samo — **340 213 trójkątów, 9107 batchy, 0 pominiętych kafli**
(liczba trójkątów się nie zmienia, bo zmienia się tylko wybór kafla i UV).

**Zostaje do zrobienia z punktu 3 tury 76:** `tile 0` + bit ściany (10 588 powierzchni) — 3D pożycza kafel od
sąsiada; dziś zawsze od tego samego kierunku, można by wybierać najlepsze krycie. To nie błąd tekstury, tylko brak
kafla w mapie.

## Tura 78 — system zniszczeń auta w modelu 3D (pierwszy krok)

Stan zniszczeń jest w grze: `Car::mDamage` (0..32001, 32001 = wrak) i `Car::mDamagedAreas` (32 bity: lampy
`FrontRightHeadlight_6`, `FrontLeftHeadlight_23`, `BottomLeftRoofLight_15`, drzwi `Top*Door*`). Model 3D **czyta**
go i nic nie zapisuje — logika gry zostaje nietknięta.

* `PortModels3DDraw::AddCar(..., float damage)` — nowa przeciążona wersja, pole `Instance::mDamage` (0..1).
* `frame3d.cpp`: `damage = clamp(Car::mDamage / 16000, 0, 1)` idzie do instancji razem z kolorem i sprite'em.
* Shader modelu: `uniform float uDamage` — przy `uDamage > 0.01` w przestrzeni świata (nie w UV, żeby rysy
  zostawały na karoserii, gdy auto się obraca i żeby nie powtarzały się na rzędzie identycznych aut) powstają
  **zadrapania** (krótkie kreski w dwóch kierunkach, z odsłoniętym metalem `albedo*0.40 + (0.24,0.23,0.21)`)
  i **matowienie lakieru** (`albedo *= mix(1.0, 0.80, uDamage)`).
* `REG2_3D_TESTDAMAGE=0..1` + `REG2_3D_TESTMODEL=<nr auta>` — podgląd bez rozbijania auta.
  A/B przy modelu 2: `damage 0` czysty lakier, `damage 0.9` — wyraźne rysy z metalem i ciemniejszy lakier.

**Następne kroki (system zniszczeń):**
1. `mDamagedAreas` → zgaszone lampy / zdjęty bagażnik dachowy (osobny materiał dla szkła i lamp: dziś shader
   rozpoznaje szkło tylko po `material.mBaseColor[3] < 0.85`).
2. Wgniecenia: lekkie zaburzenie wierzchołków w shaderze (bez zmiany siatki) — wklęsłość w miejscu uderzenia.
3. Dym / iskry z uszkodzonego silnika (`mDamage` powyżej progu) — po stronie efektów, nie modelu.

## Tura 79 — zniszczenia: zbite lampy z `mDamagedAreas`

`Car::mDamagedAreas` (BitSet32, `GetRaw()`) idzie do instancji modelu jako `Instance::mDamageBits` — znowu tylko
**czytane**, gra nie wie o niczym.

* Shader modelu: `uniform float uLampBroken` — przy 1 `albedo *= 0.16`, czyli szkło i klosz gasną.
* Który materiał to lampa: **po nazwie** (`car_lamp`, `car_lamp_rear` — tak je pisze `tools/cars.py`) oraz
  po przezroczystości z pliku (`mBaseColor[3] < 0.85`). Samej przezroczystości było za mało — testowy model auta
  nie ma materiału z alfą, więc pierwsza wersja nie robiła nic; nazwy rozwiązały sprawę.
* Bity: `FrontRightHeadlight_6` (1<<6), `FrontLeftHeadlight_23` (1<<23), `BottomLeftRoofLight_15` (1<<15).
* `REG2_3D_TESTLAMPS=0x800040` + `REG2_3D_TESTDAMAGE` — podgląd bez rozbijania auta. A/B: lewy czysty ma jasne
  pasy lampy z przodu, prawy (bity 6 i 23) ma je zgaszone.

**Następne:** wgniecenia w shaderze (zaburzenie wierzchołków bez zmiany siatki) i dym z uszkodzonego silnika.

## Tura 80 — auta: lampy i zderzaki w bryle, inna kabina (regeneracja wszystkich 79)

`tools/cars.py`, przegenerowane wszystkie `car_NNN.glb` (79 sztuk, plan IoU min 0.871, średnio 0.936):

* **Lampy wtopione w nos.** Pudełko lampy stało wcześniej 8 mm *przed* końcem bryły (a bryła zwęża się na końcach),
  więc z każdego innego kąta wyglądało jak wisząca listwa. Teraz lampa jest osadzona w końcu kadłuba
  (`z = ±(L/2 − 0.004)`, grubość 0.020 — trzecia część w środku) i ma szerokość ograniczoną do **końcowej**
  szerokości bryły (`end_half * 0.80`), a nie do pełnej szerokości auta.
* **Zderzaki z końca bryły, nie deska przed nią.** Były 2 % szersze od końca i stały przed nim. Teraz: szerokość =
  koniec kadłuba × 0.99, osadzone w bryle (pół grubości w środku), dwa poziomy (belka + listwa) i tablica rejestracyjna
  / atrapa wpuszczone w zderzak (`z = ±(L/2 − 0.018)`).
* **Kabina**: dach płaski w środkowej części (t 0.30–0.70), szyba przednia i tylna **równo nachylone** do pasa
  (`sin`, 6 stacji zamiast 4), a kabina zwęża się do góry (0.94 w środku, 0.90 na końcach) — wcześniej szła tak samo
  szeroka jak kadłub, co z każdego auta robiło vana.
* Podgląd: `tools/modelsheet.py --models "GTA2 DATA/addons/models" --out /tmp/mview --only 2 --cars dumped/cars.json`
  (arkusz 12 widoków na model: przód/tył/boki/góra/dół/ukośne).
* Gra ładuje nowe modele: `[models3d] 90 models, 103703 triangles, 0 failed`.

**Wciąż do zrobienia (na kolejne tury):**

1. **Teksturowanie ze sprite'ów** — plan (dach/maska) już próbkuje sprite'a auta (`mPlanKey`), ale boki są płaskim
   lakierem; trzeba zdjąć ze sprite'ów pasy, wloty, listwy i okna i nałożyć je jako osobne materiały/paski na
   bryłę, żeby na pierwszy rzut oka było widać, do czego się wsiada.
2. **Koła w nadkolach** — ciemne „kliny” nad oponami wciąż wyglądają jak doklejone klocki; nadkola powinny być
   wycięciem w kadłubie.
3. Kabina: słupki A/C jako osobny materiał (dziś tylko słupek B), lusterka na wsporniku.

## Tura 81 — auta: przekrój kadłuba i kabiny, próba nadkola (w toku: risercz)

* `loft(..., top_scale)` — przekrój nie jest już jeden dla wszystkiego: **kadłub stoi prawie pionowo (0.94)**,
  jak nadwozia z lat 50–60, a **kabina zwęża się do dachu (0.78)** — to daje i bark/beltline, i pochyłe szyby bez
  osobnej geometrii.
* Nadkole: próbowałem pierścienia (koło o promieniu 1.14 R, 12 boków, ciemny) — **wycofane**: większy od opony
  pierścień czyta się jak czarny balon zasłaniający koło. Zostaje wycięcie w kadłubie (`station_half_width` zwęża
  go przy osiach) + samo koło.
* Przegenerowane 79 aut, plan IoU min 0.870, średnio 0.936.

**W toku:** risercz (agent `research`) o proporcjach aut z lat 50–60, przekrojach, nadkolach i słupkach — wyniki
mają wejść jako liczby do `cars.py` (proporcje maska/kabina/bagażnik, wysokość pasa, promień nadkola,
słupki A/C, płetwy) w kolejnym kroku.

### Risercz: jak powinien wyglądać generator aut z lat 50–60 (wynik agenta `research`)

Liczby (1957 Bel Air: 5.08 × 1.88 × 1.52 m, rozstaw 2.92 m = 57.5 % L):

* **Trzy bryły**: maska 28–32 %, kabina 36–40 %, bagażnik 28–32 % długości; płaski dach 25–30 % L.
* **Pas (beltline)** 0.64–0.66 H (≈1.0 m); **kabina** 33–36 % H (wyższa wczesne lata 50.).
* **Szyba** 40–50° od pionu; **tumblehome**: dach 0.72–0.80 szerokości nadwozia.
* **Zwisy**: przód 18–19 %, tył 24–25 %.
* **Przekrój** 12–20 punktów: podłoga; podcięcie progu 8–10 % półszerokości; max szerokość na 0.45–0.55 H;
  **załamanie barku** 2–4 cm na 0.64 H; szyby wchodzą do dachu; **korona dachu** +2–4 cm.
  Superelipsa o wykładniku 2.5–3 = miękka korona, 6+ = twardy bark.
* **Nadkola**: półkole na osi, promień **1.10–1.20 × R opony** (40–70 mm luzu u góry), 5–7 boków;
  w locie pomija się boczne czworokąty na `oś ± R`, dodaje pierścień nadkola i wpuszcza 6–10 cm w ciemną wnękę.
* **Kabina**: słupek A 40–50°, B cienki lub brak (hardtop), C szeroki w sedanie; szyba 1–3 cm w głąb,
  rama 2–3 cm; kropla (drip rail) 1–2 cm; korona dachu 2–5 cm.
* **Detale epoki**: płetwy — błotnik tylny unosi się 5–15 cm do ostrej krawędzi; listwa chromowa 1–2 cm na
  0.45–0.55 H; dwukolorowy lakier dzielony na pasie/listwie z chromowanym rozdzielnikiem (od 1955–56).
* **Sprite → siatka**: dwie płaszczyzny rzutowania — **plan** ze sprite'a z góry `(z,x)`, **bok** z kolory na
  krawędziach sylwetki `(z,y)` plus ciemny pas szyb; mieszanie po normalnej: `wUp = Ny⁴`,
  `wSide = |Nx|⁴ + 0.4|Nz|⁴`.

Źródła: [Carfolio – Bel Air](https://www.carfolio.com/chevrolet-bel-air-sedan-309232),
[Wikipedia – Car body configurations](https://en.wikipedia.org/wiki/Car_body_configurations),
[Indie Auto – greenhouse evolution](https://www.indieauto.org/2025/01/28/how-the-greenhouse-on-us-cars-has-evolved-from-the-late-40s-to-present),
[Ate Up With Motor – design terms](https://ateupwithmotor.com/terms-technology-definitions/automotive-design-terms),
[80 Level – wheel arches](https://80.lv/articles/this-blender-tools-lets-you-create-perfect-wheel-arches),
[vehicle loft contract (reference)](https://raw.githubusercontent.com/scottstts/Threejs-Awesome-Graphics-Agent-Skills/HEAD/skills/threejs-procedural-geometry/references/vehicle-loft-and-projector-contract.md).

### Co z tego weszło w tę turę (Tura 81 cd.)

* `belt` 0.56 → **0.65** wysokości (kabina = górna 1/3, jak w epoce).
* **Trzy bryły**: długość kabiny dociągana do **0.36–0.40 L** wokół środka z tabeli aut (wcześniej mogła wyjść
  20 % albo 55 %); zwis przód ≥ 0.18 L, tył ≥ 0.19 L.
* `top_scale`: kadłub **0.94** (prawie pionowe boki), kabina **0.78** (tumblehome ≈ 0.76 szerokości nadwozia).
* Przegenerowane 79 aut: plan IoU min 0.868, średnio 0.936; 1132 trójkąty na auto (było 1180).

**Kolejny krok (z liczb powyżej):** pomijanie czworokątów bocznych na `oś ± R` + wnęka 6–10 cm (prawdziwe
nadkole), korona dachu 2–5 cm i załamanie barku 2–4 cm w `rounded_section`, słupki A/C, listwa chromowa,
płetwy, a na końcu dwupłaszczyznowy projektor boku ze sprite'a (wzór na `wUp/wSide` wyżej) — to jest ta część,
która zrobi z aut „do czego ja wsiadłem”.

### Tura 82 — przekrój nadwozia w proporcjach epoki

`rounded_section` (liczby z riserczu, patrz wyżej):

* **podcięcie progu** — podłoga zwężona do 0.90 półszerokości (`sill`), bok wychodzi do pełnej szerokości na
  0.28 wysokości sekcji (max szerokość ≈ 0.5 H nadwozia) i wraca pod dach;
* **korona dachu** — łuk z 6 segmentów zamiast 4 (miękka korona ~2–4 cm);
* podłoga jako jeden czworokąt (dwa punkty 0.72 wycięte) — mniej trójkątów, brak płaskiego „stopnia” pod autem.

Efekt: 79 aut przegenerowanych, plan IoU min 0.868 / średnio 0.936, 1308 trójkątów (było 1132 — doszły segmenty łuku).
Widok z przodu/tyłu jest teraz zaokrąglony (korona + podcięcie), a nie prostokątny.

**Kolejny krok:** pomijanie czworokątów bocznych na `oś ± R` z wnęką 6–10 cm (prawdziwe nadkole — liczby:
promień 1.10–1.20 R, 5–7 boków), potem słupki A/C, listwa chromowa i płetwy.

### Tura 83 — prawdziwe nadkola (wycięcie w kadłubie + wnęka)

* `loft(..., arches=[(z_os, y, promien), ...])` — czworokąty **boku** (`|n x| > 0.55`) w promieniu nadkola
  wokół osi są **pomijane**; górna część boku nad kołem zostaje. Promień 1.15 × promień opony (risercz: 1.10–1.20).
* Za kołem ciemny **panel wnęki** (`box` 0.012 grubości, wpuszczony o ~pół opony w głąb, 2.15 × 2.30 promienia) —
  wycięcie czyta się jako błotnik z wnęką, a nie jako dziura w środku auta.
* Plan IoU się trzyma (min 0.868, średnio 0.936), 1208 trójkątów na auto.

**Kolejny krok:** słupki A/C lakierem, listwa chromowa na 0.45–0.55 H, płetwy z tyłu, potem projektor boku ze sprite'a.

### Tura 84 — porządki w generatorze aut (z recenzji zewnętrznej AI)

1. **Wspólny moduł `tools/atlas.py`** — `PIXELS_PER_CELL`, `art_box()`, `load_atlas()` wyprowadzone z
   `cars.py`; `spritescan.py` nie importuje już generatora (odwrócona zależność zniknęła).
   `regen_cars` trzyma aliasy `art_box`/`load_atlas`, więc reszta kodu bez zmian.
2. **`BodyProportions` (dataclass) + `PROPORTIONS`** — wszystkie proporcje nadwozia w jednym miejscu z opisem
   i liczbami z riserczu: `belt_ratio 0.65`, `cabin_min/max 0.36/0.40`, `overhang_front/rear 0.18/0.19`,
   `tub_top_scale 0.94`, `cabin_top_scale 0.78` (tumblehome), `cabin_height_ratio 0.93`, `tub_narrow 0.90`,
   `arch_radius 1.15`, `base_clearance 0.025`, `height_per_width 0.80` (+min/max). Magiczne liczby z `build_car`
   zniknęły.

**Sprawdzenie:** `--check` przed i po refaktorze **identyczne co do znaku** dla wszystkich 79 aut
(min IoU 0.868, średnia 0.935) — refaktor nic nie zmienił w geometrii.

**Zostaje z recenzji (do zrobienia):**

1. Rozbicie `build_car` (~150 linii) na `build_tub`, `build_greenhouse`, `add_lamps`, `add_bumpers`,
   `add_wheels`, `add_details`.
2. Nadkola: `continue` w `loft` zostawia otwartą topologię — zrobić prawdziwe otwory (pierścień nadkola
   domykający wycięcie).
3. `sprite_parts`: walidacja `front_window`/`rear_window` względem sylwetki, adaptacyjne `k` w k-means,
   lepszy fallback dla vanów/pick-upów.
4. Testy: `rounded_section`/`loft` (zamknięty mesh, normalne na zewnątrz), materiały (dach != szkło, opony = TYRE),
   zakres trójkątów 400–1200, snapshoty IoU dla 4 typów aut.
5. Type hints (`from __future__ import annotations`) w obu plikach.
6. `multiprocessing.Pool` przy generowaniu całej listy (auta są niezależne).

### Tura 85 — domknięte nadkola (tuleja wnęki)

Z recenzji, punkt 2: `continue` w `loft` wycinało bok, ale zostawiało otwartą krawędź (dziurę zasłaniał tylko
panel). Teraz za każdym kołem jest **tuleja wnęki**: walec o promieniu nadkola (`arch_radius = 1.15 R`), 12 boków,
wpuszczony w głąb o 0.30 szerokości opony i sięgający do połowy jej szerokości — wycięcie jest domknięte i czyta
się jak błotnik z wnęką, a opona zostaje widoczna (pierwsza próba z pierścieniem *przed* kołem zasłaniała je).
1400 trójkątów na auto, plan IoU 0.981 dla testowego auta, 79 aut przegenerowanych.

### Tura 86 — słupki A i C na kabinie

`glass_material` malował na lakier tylko słupek B (0.56 długości kabiny) — szyba była jednym płótnem szkła od pasa do
dachu i kabina czytała się jak bąbel. Doszły **słupek A** (pasmo 0.07 długości kabiny od przodu, ±0.022 L) i
**słupek C** (0.10 od tyłu, ±0.030 L — szerszy, jak w sedanie z lat 50.). Wszystko w `glass_material`, reszta bez
zmian. 79 aut przegenerowanych, IoU bez zmian (min 0.868, średnio 0.935).

### Tura 87 — rozbicie `build_car`: `build_greenhouse`

Pierwszy krok z punktu 1 recenzji: blok kabiny (szyby, dach, słupki A/B/C, `glass_material`) wyszedł z `build_car`
do zagnieżdżonej funkcji `build_greenhouse()`, wołanej jako `cabin_width, cabin_top = build_greenhouse()`.
Zachowanie identyczne (te same liczby trójkątów i IoU: auto 082 — 1408 tri, IoU 0.956; 79 aut min 0.868 / średnio
0.935). Kolejne bloki do wyjęcia: lampy, zderzaki, detale (listwa, klamki, lusterka), koła.

### Tura 88 — `build_car` rozbite na bloki (koniec punktu 1 recenzji)

`build_car` to teraz już tylko zbieranie części; każda część ma swoją funkcję (zagnieżdżoną, bo używa liczb
wyliczonych raz na auto):

| funkcja | co robi |
|---|---|
| `build_greenhouse()` | kabina: szyby, dach, słupki A/B/C, `fallback` materiału |
| `add_lamps()` | lampy z blików sprite'a (albo dwie na końcu), wtopione w nos |
| `add_bumpers()` | zderzaki z wieńca końcowego bryły, tablice, atrapa |
| `add_details()` | listwa pasa, klamki, lusterka |
| `add_wheels()` | koła w nadkolach + tuleja wnęki, zwraca promień |

**Weryfikacja:** `--check` **identyczne co do znaku** z referencją z tury 87 (79 aut, te same liczby trójkątów i
IoU — auto 082: 1408 tri / 0.956, min 0.868 / średnio 0.935). Modele przegenerowane.

### Tura 89 — chromowana listwa wzdłuż boku (detale epoki)

W `add_details()` doszła **listwa chromowa** na 0.50 wysokości boku (`base + (belt-base)*0.50`, materiał `CHROME`,
grubość 0.006, długość 0.78 L) — na najszerszym przekroju (`max(smoothed) * tub_narrow`). Risercz: listwa 1–2 cm
na 0.45–0.55 H jest tym detalem, który z płaskiego boku robi nadwozie z lat 50.
79 aut przegenerowanych; plan IoU min 0.870 / średnio 0.939 (było 0.868 / 0.935), 1424 trójkąty na auto.

### Tura 90 — płetwy z tyłu

W `add_details()`: klin na każdej tylnej krawędzi błotnika — dwa trójkąty boczne + pochyły wierzch na stronę,
materiał `PAINT`. Risercz: błotnik tylny unosi się 5–15 cm do ostrej krawędzi (tu `rise = 0.12 H`, start 0.26 L
przed końcem). **Pierwsza wersja startowała z pasa (`belt`) i płetwy wisiały nad bagażnikiem** — teraz startują
z własnego wierzchu kadłuba w tylnej stacji (`tub_top(1.0)`), więc siedzą na pokrywie bagażnika.
79 aut przegenerowanych, ~1432 trójkąty na auto.

### Tura 91 — reguła dachu: wysokość **i** normalna

Z recenzji (punkt „materiał na dachu liczony tylko wysokością”): `glass_material` dodatkowo sprawdza
`n[1] > 0.55` — ścianka z normalną do góry jest dachem, niezależnie od tego, na jakiej wysokości ją przecięto.
Przy bardzo zaokrąglonym dachu ścianki tuż pod linią wysokości wychodziły wcześniej jako szkło.
79 aut przegenerowanych; podgląd limuzyny (auto 011, 2.0 ogniwa): 1480 tri, 9 materiałów.

### Tura 92 — krok 1/2 pod Blender: `--dump-spec` (spec auta bez geometrii)

`cars.py --dump-spec <katalog>` zapisuje `car_spec_NNN.json`: wszystko, co zmierzono ze sprite'a, bez ani
jednego trójkąta — `sprite`, `size_px` / `art_px` / `cells_per_px`, `table` (`front_window`, `rear_window`,
`front_wheel`, `rear_wheel`), `station_half_widths_px` (15 przekrojów), `wheels`, `lamp_front`, `lamp_rear`.
To jest wejście dla buildera w Blenderze (art zostaje w atlasie — builder bierze go po `sprite`).

Sprawdzone na aucie 002: 4 koła, 1 lampa przód, 2 tył; pas szerokości 0.177…0.203 ogniwa w pierwszych stacjach;
`sprite 2`, art 74×128 px. `--dump-spec` nie zapisuje GLB (0 plików), więc nie rusza modeli.

**Następny krok:** `tools/blender/build_car.py` — bmesh ze specu (bridge profili → nadkola booleanem → koła,
lampy, listwy; UV na plan sprite'a) + stack mid-poly wg skilla (Bevel + Weighted Normal), eksport GLB.

### Tura 93 — pierwszy builder auta w Blenderze (`tools/blender/build_car.py`)

    blender -b --factory-startup --python tools/blender/build_car.py -- car_spec_002.json out.glb

Co robi (prototyp, sprawdzony na aucie 002 — 222 ściany, GLB 57 kB):

* czyta `car_spec_NNN.json` z `cars.py --dump-spec` (same pomiary, bez geometrii),
* **kadłub**: `bmesh` mostkuje 12-punktowe przekroje przez 15 stacji sylwetki ze sprite'a; przekrój ma podcięcie
  progu (0.90), bok pełny w środku i zwężenie do dachu — te same proporcje co w `BodyProportions`,
* **kabina**: 6 stacji od `front_window`/`rear_window` z tabeli, dach 0..30 % i 70..100 % nachylone `sin`,
* koła: walce 12-boków na osiach z `wheels` sprite'a,
* materiały po nazwach, które renderer już zna (`car_paint`, `car_trim`), ściany gładkie,
* **stack mid-poly ze skilla**: Bevel (angle 30°, clamp, harden_normals) + Weighted Normal (FACE_AREA, keep_sharp),
* osie: przód = Blender +Y, góra = +Z (eksporter daje glTF: przód −Z, góra +Y — tak jak czyta gra).

**Czego jeszcze nie ma (kolejne tury):** UV na plan sprite'a (materiał z `car_glass/car_lamp/...` i atlas), nadkola
booleanem (kolekcja cutters), lampy/lista chromowa/płetwy, i podłączenie wyjścia do `index.json` zamiast
`cars.py`. Na razie `build_car.py` jest równoległą ścieżką, nie zastępuje generatora.

### Tura 94 — upscaler sprite'ów: Real-ESRGAN x4 (ONNX, lokalny venv)

* `tools/.venv-upscale` (Python 3.14, lokalny): `onnxruntime 1.32.0`, `numpy`, `pillow`. `realesrgan-ncnn-py`
  przez pipx **nie wchodzi** — brak kół dla `cp314` (system ma tylko Pythona 3.14).
* Model: `assets/upscale/RealESRGAN_x4plus_anime_6B.onnx` (9 024 810 B, sha256 `d1b82f79…`, BSD-3-Clause,
  opset 17, wejście `input` [1,3,H,W] float32 0..1, wyjście `output` [1,3,4H,4W]).
  **Nie w `assets/models/`** — tam leżą modele gry i leci do `addons`.
* `tools/upscale_sprites.py` — czyta atlas (`car_atlas.load_atlas`), powiększa 4× i zapisuje
  `assets/upscaled/sprite_NNN.png` (alfa przenoszona osobnym resize — sieć jest 3-kanałowa). Uruchomienie
  z interpretera venva: `tools/.venv-upscale/bin/python tools/upscale_sprites.py --only 2` — 74×128 px →
  296×512 w ~1 s na CPU.
* Podgląd sprite'a 002 po upscalu: widać pas szyby, linię maski, zarys nadkoli — materiał dla `sprite_parts`
  do wyciągania detali do `car_spec.json`.

**Następny krok:** `spritescan.py` czyta `assets/upscaled/` (jeśli plik istnieje) zamiast oryginału, żeby
pasy/okna/wloty mierzyć na 4×; potem `car_spec.json` → `tools/blender/build_car.py`.

### Tura 95 — pomiar na sprite'ach 4x: przełącznik `--upscaled` (domyślnie wyłączony)

`cars.py --dump-spec <katalog> --upscaled` mierzy **powiększony** sprite (`assets/upscaled/sprite_NNN.png`),
skalując przy okazji offsety z tabeli auta (`w/h/front_window/rear_window/front_wheel/rear_wheel`) tym samym
czynnikiem — wszystkie miary zostają w ogniwach, zmienia się tylko rozdzielczość, którą widzi analiza
(np. 74×128 → 296×512, factor 4).

**Ważne:** `sprite_parts` **nie jest jeszcze skalibrowany** pod wyjście sieci: na powiększonym sprite 002
znajduje **2 koła z 4** i **0 lamp** (na oryginale: 4 koła, 1 lampa przód + 2 tył). Detektor proguje kolory
z piksel-artu, a sieć wygładza krawędzie i rozmywa bliki lamp. Dlatego tryb jest **za flagą** `--upscaled`,
domyślna ścieżka (oryginalny art) bez zmian.

**Następny krok:** przestawić progi detektora (kół i lamp) na 4× — np. liczyć blik jako lokalne maksimum
luminancji z progiem względnym zamiast progu absolutnego — wtedy `--upscaled` da te same koła/lampy, ale
z dokładniejszą granicą; potem pasy i okna z upscalu do `car_spec.json`.

### Tura 96 — detektor na 4x: stałe przeliczone, segmentacja wciąż nie

`sprite_parts.SpriteParts(art, info, scale)` — stałe liczone w pikselach skalują się z rozmiarem artu
(promień „przylegania do krawędzi” 2 px → 2·scale, wielkość domykanej dziury 24 px → 24·scale², minimalna plama
lampy 4 px → 4·scale²), a `regen_cars --upscaled` podaje `scale = factor` (4).
Wynik: **nadal 2 koła z 4 i 0 lamp** na sprite 002 z sieci. Czyli nie chodziło o stałe w pikselach — na 4×
k-means dzieli wygładzone kolory inaczej (więcej pośrednich odcieni, blik lampy przestaje być osobnym klastrem,
tyre zlewa się z cieniem). Trzeba przestawić samo **segmentowanie ról** (ciemne/jasne/lakier) na cechy odporne
na rozmycie: lokalny kontrast / maksymalny gradient zamiast progu luminancji klastra, i domykanie krawędzi
morfologią. To następny krok; `--upscaled` zostaje wyłączony.

### Tura 97 — `--upscaled` z bezpiecznym odwrotem

Dopóki detektor nie jest przestawiony na wygładzone 4×, `--dump-spec --upscaled` liczy części **dwa razy**:
na powiększonym arcie i na oryginale, i bierze wynik z 4× **tylko jeśli znajduje co najmniej tyle samo**
(kół + lamp) co oryginał; inaczej wraca do oryginału (i do jego rozdzielczości w specu).
Sprawdzone na aucie 002: `--upscaled` → art [74,128], 4 koła, 1+2 lampy (czyli odwrót zadziałał);
bez flagi — bez zmian.

### Tura 98 — role na 4x: koła wróciły, lampy jeszcze nie

`_segment` przy `scale > 1` nie ufa klastrom k-means (na wygładzonym obrazie dzielą one gradienty, nie części),
a role liczy wprost z luminancji względem lakieru: `dark = lum < paint_lum*0.72`, `bright = lum > paint_lum*1.35`.

Wynik na sprite 002 (4×): **koła 2 → 4** (naprawione ✓), lampy: przód 0, tył 1 (oryginał: 1 i 2) — brakuje
jeszcze detekcji blików (na 4× rozmyty blik nie ma już ostrej granicy `w >= h*0.6` / `h <= 0.20 L`, a próg
`1.35 × paint_lum` łapie za dużo chromu na raz). `--dump-spec --upscaled` dalej wraca do oryginału
(4 koła, 1+2 lampy) — odwrót działa.

### Tura 99 — lampy na 4x: próba i wynik (nadal 0+1)

W `_find_lamps` przy `scale > 1` próg jasności zszedł do `1.20 × paint_lum`, a test kształtu poluzowany
(`h <= 0.28 L`, `w >= 0.35 h`). Wynik na 002: **nadal 0 lamp z przodu, 1 z tyłu** (oryginał: 1 + 2).
Powód: przy 1.20 blik zlewa się z rozjaśnieniem maski (jeden duży jasny region → odpada na `h`), a przy 1.35
zostaje tylko chrom. Czyli samo podniesienie progu nie wystarczy — trzeba **rozdzielić jasne regiony na
pod-bliki** (watershed / lokalne maksima z promieniem) i dopiero wtedy klasyfikować. Odwrót do oryginału
w `--upscaled` dalej aktywny, więc wynik specu jest poprawny (4 koła, 1+2 lampy).

### Tura 100 — rozdzielanie jasnych regionów na 4x (lampy: 2+1 zamiast 0+1)

`_find_lamps` przy `scale > 1`: jeśli jasny region jest za wysoki (`h > 0.28 L`), przestaje być odrzucany —
liczy swój profil wierszowy i dzieli się na pasma wokół **lokalnych maksimów** (pasmo ±0.02 L), a każde pasmo
przechodzi test kształtu osobno. Wynik na 002: **2 lampy przód, 1 tył** (oryginał: 1 i 2). Koła: 4 = 4.

Czyli kierunek jest dobry, ale liczba lamp się nie zgadza (przód o jedną za dużo, tył o jedną za mało) —
pasma łapią chrom przy lampie. Odwrót w `--dump-spec --upscaled` porównuje **sumę** kół+lamp (tu równo: 7 = 7),
więc spec z 4× jest już używany. To nie rusza modeli w grze (te nadal buduje `regen_cars` z oryginalnego artu),
ale przed przełączeniem Blendera trzeba pasma dociągnąć (np. maksima z minimalnym odstępem 0.05 L i progiem
jasności liczonym lokalnie w pasie).

### Tura 101 — położenie lamp z delt gry (`PortLights::LampPixel`)

Z podpowiedzi: reG2 rysuje światła auta z **delt sprite'a** (delta 6 = świecący reflektor; `Car::SetHeadlightDeltas`
ustawia bit 6 i 23). Ta sama delta daje **środek lampy w pikselach sprite'a** — bez progów jasności i bez
upscalera.

* `port/src/lights.hpp/.cpp`: nowa `bool PortLights::LampPixel(s32 spriteIdx, u8 delta, bool mirrored, s8& px, s8& py)`
  — owija `FindLampCentre` na delcie (z `GetSpriteTrueIndex(car_2, sprite)`), zdefiniowana poza anonimowym namespace
  (inaczej linker nie widzi symbolu).
* `DumpCarInfo` (`REG2_3D_CARDBG`): do `cars.json` doszło `"lamp_px": [[found, px, py], [found, px, py]]` dla obu
  stron reflektora.
* Wynik: `[render3d] car info: 83 cars written`, w `dumped/cars.json` (kopia stara jako `cars.json.bak`).
  Auto 002: `[[1, 11, 30], [1, -13, 30]]` — dwa reflektory ±11 px od środka, 30 px w stronę przodu.
  **61 z 79 aut** ma wykryty piksel lampy z delty (reszta nie ma delty reflektorów — im zostaje stara detekcja).

Następny krok: `cars.py` / `build_car.py` biorą pozycje lamp z `lamp_px`, a nie z `sprite_parts.lamp_*`.

### Tura 102 — `lamp_px` w specu auta

`cars.py --dump-spec` dokłada do `car_spec_NNN.json` pole `lamp_px` z tabeli aut (to, co wypisała gra z delt):
`[[found, px, py], [found, px, py]]` — piksele od środka sprite'a, przód w stronę +y.
Sprawdzone: 002 `[[1,11,30],[1,-13,30]]`, 005 `[[1,11,27],[1,-12,27]]`, 011 `[[1,12,62],[1,-14,62]]`
(im dłuższe auto, tym dalej od środka — 62 px przy 2.0 ogniwa).

**Następny krok:** `tools/blender/build_car.py` stawia lampy z `lamp_px` (dwie płaskie cewki/boxy wtopione w nos
i tył) zamiast jakiejkolwiek detekcji z obrazu — i dopiero wtedy lampy w modelu są dokładnie tam, gdzie gra rysuje
stożki świateł.

### Tura 103 — lampy w builderze Blendera z `lamp_px`

`tools/blender/build_car.py` stawia teraz reflektor na każdej stronie, dla której delta gry ma `[found, px, py]`:
prostopadłościan w `(px/64, py/64, 0.86·belt)` o wymiarach `(0.16·width, 0.05·width, 0.05·height)`, materiał
`car_lamp` (nazwa, którą renderer już gasi przy `uLampBroken`). Bez żadnego progu jasności — to te same piksele,
na których top-down rysuje stożki świateł.
Przebieg: `blender -b … build_car.py -- car_spec_002.json out.glb` → GLB 60 616 B (było 57 320 — doszły lampy).

### Tura 104 — szyby w builderze Blendera (`car_glass`)

`tools/blender/build_car.py` rozdziela materiał po tym, z której części bmesh-a ściana pochodzi: licznik ścian
kadłuba (`tub_faces`) przed budową kabiny i `cabin_end` po niej. Ściany w tym przedziale z normalną w bok
(`-0.35 < n.z < 0.55`) dostają materiał **`car_glass`** (nazwa znana rendererowi), wierzch kabiny zostaje lakierem
(`car_paint`), spód i podłoga — `car_trim`. GLB 62 156 B (było 60 616 — doszedł trzeci materiał).

### Tura 105 — porządek w `tools/`: nazwy mówią, co robią

| było | jest |
|---|---|
| `car_atlas.py` | `atlas.py` (wspólne: `PIXELS_PER_CELL`, `art_box`, `load_atlas`) |
| `sprite_parts.py` | `spritescan.py` (analiza sprite'ów) |
| `regen_cars.py` | `cars.py` |
| `regen_peds.py` / `regen_trees.py` / `regen_lamps.py` | `peds.py` / `trees.py` / `lamps.py` |
| `render_models.py` | `modelsheet.py` (12 widoków + `report.json`) |

Importy i odwołania w dokumentacji poprawione (`car_atlas` → `atlas`, `sprite_parts` → `spritescan`,
`regen_cars` → `cars`). `cars.py --check`: **79 aut, IoU min 0.870 / średnio 0.940** — bez zmian w geometrii
(różnica 0.939→0.940 to płetwy z Tury 90, nie refaktor).
Zostają bez zmian: `upscale_sprites.py`, `audit_textures.py`, `audit_map3d.py`, `build_atlases.py`,
`atlas_to_rgba.py`, `rgba_to_png.py`, `tools/blender/*`.

**Następny krok:** `blender/build_ped.py` odtwarzające obecne pedsy 1:1 (porównanie `report.json` przed/po),
potem drzewa i latarnie do Blendera.

### Tura 106 — krok pod Blender: `peds.py --dump-spec`

`python3 tools/peds.py --dump-spec assets/specs/ped_spec.json` zapisuje **liczby pedsa** bez geometrii:
`rest_pose` (22 kości, nazwa → xyz), `bones`, `builds` (`number/build/girth/height_scale`:
0 → 1.00/1.00, 158 → 1.16/0.97, 316 → 1.08/1.03). To wejście dla `tools/blender/build_ped.py`
(ciało ma powstać z tych samych bryłek: kapsuły, loft, sfera, boxy — te same, co w `peds.py`).
Plik w `assets/specs/` (obok `atlases`, `models`, `upscale`).

**Następny krok:** `tools/blender/build_ped.py` + porównanie `modelsheet.py --only 0,158,316` przed/po.

### Tura 107 — pierwszy `tools/blender/build_ped.py` (szkic, nie parytet)

`blender -b --factory-startup --python tools/blender/build_ped.py -- assets/specs/ped_spec.json out.glb [0|1|2]`
→ GLB 64 528 B (przebieg bez błędów). Co robi: czyta `ped_spec.json`, dla wybranego buildu skaluje wysokość
(`height_scale`) i obwód (`girth`), stawia **kapsułę na każdą z 16 par kości** (Pelvis–Spine–Chest–Neck–Head,
ramiona, uda, łydki) w `bmesh`, materiał po nazwach, które zna renderer (`ped_body/skin/shirt/trousers/hair`),
oś: gra = glTF (góra +Y, przód −Z) → w Blenderze `(x, -z, y)`, na koniec `recalc_face_normals`, vertex groups
z nazwami kości, Bevel (0.006, 35°) i eksport GLB.

**To jeszcze nie jest parytet 1:1** z `peds.py`: tam są osobne bryły (kapsuły z `taper`, loft torsu, sfera głowy,
boxy stóp), a tu 16 kapsuł. Kolejny krok: przełożyć `build_ped()` z `peds.py` bryła w bryłę (czytając `peds.py`
jako wzór) i porównać `modelsheet.py --only 0,158,316` (tri/bbox/materiały) — dopiero po równości podmieniamy pliki
pedsów.


### Tura 108 — peds w Blenderze 1:1 z `peds.py`

`tools/blender/build_ped.py` przestał być szkicem (16 kapsuł): buduje teraz **ten sam model** co `peds.py` —
lofty tułowia (Spine/Chest/Pelvis), kołnierz i szyję, czaszkę, żuchwę, szczękę, twarz, oczy (5 boxów na oko),
nos, usta, uszy, włosy z bokobrodami i tyłem głowy, pas, ramiona (deltoid + loft), przedramiona, dłonie z kciukiem,
nogi i stopy. Pomaga wspólny `add_face()`: każda ściana jest odwracana do jawnego wektora „na zewnątrz”, więc winding
zawsze zgadza się z geometrią (stare `peds.py` miało odwrócone rury — modelsheet pokazywał `inv 1932`).

**Rig:** `peds.py --dump-spec` dopisuje teraz `parents`, a `build_ped.py` stawia **armaturę** (22 kości o nazwach z
rigu, pionowe, roll 0, rodzic z `parents`), vertex groups per kość i eksportuje skin (`skins[0]`, 22 joints,
`inverseBindMatrices`, `JOINTS_0/WEIGHTS_0` w 6 prymitywach — identyczne rest transformy i IBM jak w plikach
`peds.py`). Kość pionowa z roll 0 ma lokalną oś X = oś lewo-prawo modelu, czego oczekuje `JointAnim`.

**Pomiar (`modelsheet`, build 0):** 2116 tri (było 2156 — zniknęło 40 zdegenerowanych trójkątów na biegunach sfer
barków), 0 zdegenerowanych, `inv 2` (było 1932), rozmiar 0,158×0,397×0,116 identyczny, materiały
shirt 544 / skin 828 / hair 308 / pants 364 / shoes 48 / eye 24 (tyle co przedtem minus zdublowane ślady), 6
materiałów z `ped_eye` 0.84/0.84/0.80. **W grze:** zrzut `REG2_3D_TESTMODEL=84 REG2_3D_TESTWALK=1.2` wygląda tak samo
jak ze starym plikiem; `[models3d] 90 models, 0 failed`.

### Tura 109 — auta w Blenderze: pełny model zamiast szkicu

`tools/blender/build_car.py` przepisany z dotychczasowego szkicu (tuba + kabina + walce) na **kompletny** port
`cars.py`: 15-stacyjny loft korpusu (`rounded_section`, wycięte wnęki na koła), podłoga, szklarnia z 6 stacji i
materiałami (dach/słupki/szyby), koła + wnęki-linery, lampy (przód z `lamp_px`, tył z blobów sprite'a), zderzaki,
tablice i atrapa, płetwy, chromowana listwa, listwa progowa, klamki, lusterka, UV planu (dokładne: błąd < 1e-7
względem formuły `cars.py`, `uv_spread` w każdym z 79 aut). `cars.py --dump-spec` dopisuje `canvas_px` i `art_rect`.

Przy okazji dwa błędy, które wyszły tylko dlatego, że napisałem weryfikację kierunku ścian:

1. **Test „na zewnątrz” porównywał normalną w przestrzeni Blendera z wektorem w przestrzeni modelu.** Rotacja
   `(x,y,z)→(x,−z,y)` zachowuje znak iloczynu skalarnego tylko wtedy, gdy oba wektory są obrócone — wcześniej obracałem
   tylko normalną. Skutek: część ścian (te z normalną ±Y w modelu) miała zerowy test i losowy winding. Teraz
   `add_face()` sam konwertuje `outward`; sprawdzenie: 0 niespójnych krawędzi w drzewach/krzakach, w aucie tylko
   krawędzie otwartych wnęk.
2. **`wheel()` w `cars.py` miał zamienione strony koła po lewej stronie** (`inner/outer` po współrzędnej x): lewe koło
   miało piastę po wewnętrznej stronie i odwrócone normalne ścian. W Blenderze `outboard = x + sign·w/2`.

Do tego usunięty zduplikowany punkt sekcji (`(-half_width, y_top - r)` pojawia się dwa razy w pętli łuku) — to on dawał
12 zdegenerowanych czworokątów wzdłuż lewej burty. Wynik: **79 aut, IoU min 0,871 / średnio 0,939** (tyle samo co
`cars.py --check`: 0,870/0,940), 1376–1480 tri, **0 zdegenerowanych**, 9 materiałów. Zainstalowane w `assets/models`
i `addons/models` (`[models3d] 90 models, 121919 triangles, 0 failed`); zrzut w grze z `REG2_3D_TESTMODEL=4
REG2_3D_TESTSKIN=2` pokazuje Sprite na dachu i masce (plan UV) oraz reflektory na nosie.

### Tura 110 — drzewa, krzaki i latarnie w Blenderze + jeden sterownik

- `tools/blender/build_tree.py` — `tree_0/1/2`, `bush_0/1` (pień-rura z ramką, kłęby liści z jitterem, stożki jodły,
  liście palmy); wymiary identyczne z `trees.py`, 0 zdegenerowanych i 0 niespójnych krawędzi.
- `tools/blender/build_lamp.py` — `lamp_0/1`, `LampMetal` + `LampLens` (alpha 0,8 → `alphaMode: BLEND` w GLB), słup
  z zamkniętymi denkami.
- **`tools/build_models.py`** — jeden sterownik: `peds.py --dump-spec`, `cars.py --dump-spec`, potem 89 buildów
  Blendera równolegle (`build_ped.py`, `build_car.py`, `build_tree.py`, `build_lamp.py`) do `assets/models`
  (na tym piecu 6–7 s).
- Usunięte `tools/trees.py` i `tools/lamps.py` — ich kształty są w builderach Blendera; `cars.py` i `peds.py`
  zostają (spec + pomiar IoU; `cars.py --check` i tak biegnie po `build_car`).
- `README-3D.md`: sekcja „Assety 3D” i „Modele aut” opisują teraz pipeline Blender + `build_models.py`.

### Tura 111 — głowy pedsów, typy pojazdów (83 auta z prawdziwych typów)

**Peds — rozjechane głowy.** `tools/build_models.py` podawał do `build_ped.py` numer pedsa (0, 158, 316) jako
indeks builda: `skull_r = 0.0325 * (1 + 0.03 * build)` rosło z numerem sprite'a (0,396 / 0,722 zamiast 0,16), a
`info` wpadało w fallback build 0. Sterownik ma teraz `for build_index, number in ((0,"000"),(1,"158"),(2,"316"))`,
filtr `--only` przegląda wszystkie argumenty zadania, a `build_ped.py` rzuca wyjątek na nieznany build. Trzy pedsy
mają znów wymiary referencyjne (0,158×0,397×0,116 / 0,164×0,387×0,135 / 0,161×0,407×0,125).

**Typy pojazdów.** `tools/vehicle_types.py`: model id → (nazwa z `nyc.gci`, `kind`, `style`), 83 wpisy.
`kind`: car/sports/compact/limo/wreck/van/bus/apc/buggy/train/truck/tow/pickup/tractor/trailer/tank;
`style`: saloon, coupe, convertible, race, roadster, muscle, hatch, bug, jeep, micro, limo, van, hotdog,
hotdog_noprop, icecream, bank, swat, medicar, tv, box, fire, garbage, pickup, tractor, tanker, container,
transporter, tank, apc, buggy, loco, coach, flatbed, boxcar, wreck, taxi, police.

- `frame3d.cpp DumpCarInfo`: pętla `0..86` (było `get_number_of_cars()` = 83) — wyciągnięte rekordy 83–86
  (Furore GT, Special Agent Car, Hot Dog Dummy 4, Karma Bus), `dumped/cars.json` ma 83 wpisy.
- `cars.py --dump-spec` dopisuje `name`, `type`, `style`; `assets/models/index.json` +4 wpisy.
- `tools/blender/build_car.py` przepisany na typy: `build_threebox` (car/sports/compact/limo/wreck), `build_onebox`
  (van/bus/apc/buggy/train/tractor), `build_cabbox` (truck/tow/pickup/wreck), `build_trailer`
  (container/tanker/transporter), `build_tank`; wspólne `add_lamps`, `add_simple_bumpers`, `add_wheels`,
  `add_roof_extras` (bułka+parówka hot doga, lody, taksówka, lightbar policji/medyka/swat, drabina straży,
  śmieciarka, piąte koło ciągnika, sprzęgi pociągu, wieża+cKM+gąsienice czołgu). Lofty niosą „band” sekcji, więc
  okna jednejbryłowych nadwozi są pasmem materiału, a nie osobnym pudełkiem. Wszystkie 83 auta przebudowane z
  Blendera: IoU min 0,831 (Fire Truck), średnio 0,931, 452–1480 tri, 0 zdegenerowanych, `uv_spread` wszędzie true.
  Gra: `[models3d] 94 models, 112641 triangles, 0 failed`.

### Tura 112 — mapa: rampy, jezdnia pod wiaduktem, spody, zakaz ścian widmo

Zrzuty TPP pokazały trzy klasy dziur, wszystkie z tej samej przyczyny: mapa GTA2 zapisuje tylko te ściany, które
widzi izometryczna kamera gry, a jej renderer dodatkowo je culluje. Każda poprawka dotyczy wyłącznie twarzy, które
**mają kolizję / słowo twarzy w mapie** — ściana bez słowa w mapie to „ściana widmo” (bez kolizji, tylko zasłania
widok, np. wjazd pod wiadukt).

- **Rampy (gradient slope).** `world3d_bake.cpp` czyta `gGmpSlopes[idx]` (kierunek, `mZposLower`, `mZposHigher`) i
  liczy wysokość powierzchni w 4 narożnikach komórki (`cornerH[2][2]`); ściana boczna rampy to trapez między `z0`
  a tą wysokością (ze skosem UV `v = 63.5 - h*63`, jak w `MapRenderer::DrawLeftSide`). Klatki bazowe bez wysokości
  są pomijane, trójkąt o zerowym polu nie jest wysyłany. Ściana rampy z własnym słowem `wall` jest budowana także
  wtedy, gdy sąsiad ma rampę z `mLid` (wcześniej `solidAt` ją zjadał — stąd czarne trójkąty nad rampami).
- **Jezdnia pod wiaduktem.** Lid bez kafla (`mLid != 0`, `tile_idx == 0`) pod innym blokiem (`covered` — nad nim
  stoi deck wiaduktu) pożycza teraz kafel od sąsiada, a gdy blok ma `mArrows` (jezdnia), najpierw szuka sąsiada
  z ruchem (żeby nie pożyczyć chodnika). Tak wypełniły się 4 komórki jezdni pod torowiskiem (x115–118, y177–180,
  level 1, `mLid=0x400`) — wcześniej czarna dziura „pod mostem nad jezdnią”. Podniesione `lidsBorrowed`: 31 → 655.
- **Krawężnik przy rampie.** `RoadCell()` zwraca `false`, gdy któryś sąsiad (ten sam poziom lub o 1 wyżej) ma
  niepłaski slope: obniżenie jezdni o `kKerbDrop` (0,03) obok końca rampy otwierało 3 cm szczelinę wzdłuż
  połączenia rampa–jezdnia. `kerb: 31910 road triangles` (było 340–kilkanaście).
- **Spody (undersides).** Blok z dachem, pod którym komórka niżej nie ma żadnej powierzchni (powietrze), dostaje
  spód w `z = level`, skierowany w dół (`(0,0,0)→(0,1,0)→(1,1,0)`), z własnego lidu / sąsiada / fallbacku — ale
  **tylko** gdy w poziomie niżej co najmniej 2 z 4 sąsiadów mają podłogę (przęsło nad ulicą); wnętrza pustych
  budynków i tak nie są widoczne od dołu, więc nie puchną (5,9 tys. tri zamiast 68 tys.).
- **Ściany widmo — usunięte.** Próba syntezowania ścian na stronach bez słowa w mapie (`shell walls`) zasłoniła
  jezdnię pod wiaduktem cegłą („zakryłeś jezdnię teksturą, a tam nie ma kolizji”). Wycofane: liczymy tylko ściany,
  których słowo `wall` jest w bloku (lub trapez rampy, gdy słowo ma blok — bo to ono daje ścianie kolizję).
- **Zakładanie spodu przez sąsiada rampy.** Jeśli blok ze słowem `wall` stoi obok rampy (sąsiad ma `mLid`
  i gradient), ściana **jest** budowana (nad powierzchnią rampy jest otwarte powietrze) — to naprawiło czarny
  trójkąt na rogu przy rampie (x≈108, y≈175).
- Liczby po zmianach (`bil.gmp`, Industrial): `world baked: 349760 triangles, 890 tiles`, `solid cells with no
  geometry: 97 (0 with a painted lid)`, `faces rebuilt: 69379` (62k ścian, 1,3k lidów), `undersides: 5960`.
- Nowy przełącznik `REG2_3D_BLOCKDUMP=<csv>` (w `world3d_bake.cpp`) — zrzut `x,y,level,lid,left,right,top,bottom,
  arrows,slope` dla każdego niepustego bloku; na tym stoi cała analiza rampy/wiaduktu (`/tmp/blocks_industrial.csv`).

**Epic GTA2 Map Editor (co warte zaimplementowania).** Edytor (zamknięty, VC++/OpenGL, 0.6.6602 Beta) eksportuje
`.ply` (+ `_flats.ply`) / COLLADA `.dae` + atlas `.tga` (nie OBJ). Chodzi po wszystkich 256×256×8 blokach i 5
słowach twarzy, a kształty ramp/diagonali/„partiali” bierze z tabeli 68×5 (współrzędne znormalizowane do
[-0.5, 0.5]) zamiast z draw calli gry; pomija te same twarze co GTA2 (część boków ramp 9–40 i diagonali), nie
spawa wierzchołków, brak spodów i lustra. Format GMP: blok 12 B (left/right/top/bottom/lid u16, arrows u8, slope u8),
8 poziomów, slope: bity 0–1 typ gruntu, bity 2–7 kod (0 brak, 1–8 rampy 26°, 9–40 rampy 7° (8 poziomów), 41–44
rampy 45°, 45–48 ściany diagonalne, 49–52 3/4-boki diagonali (lid 1023 → kształty 64–67), 53–61 partiale, 62
reserved, 63 slope w bloku wyżej). Wnioski dla nas: geometrię uzupełniającą brać z surowych słów GMP + tabeli
wysokości (tak jak zrobiliśmy z rampami), kafle 992–1023 rozwiązywać przez chunk `ANIM`, płaskie/przezroczyste
twarze obsługiwać osobno.


### Tura 113 — auta: sprite z pamięci gry rzutowany w rendererze, nie w modelach

Użytkownikowi pasuje „rozciągnięty” wygląd tekstur ze sprite'ów, ale model nie może nic z oryginalnych assetów
wystawiać na zewnątrz — więc mapowanie UV wyprowadzone z układu sprite'a nie może być zapieczone w `.glb`.

- **`tools/blender/build_car.py`**: usunięte pieczenie UV sprite'a (funkcja `sprite_uv`, pętla po ścianach);
  wszystkie `TEXCOORD_0` to teraz `(-1,-1)`. Materiały dostają własne kolory bazowe (`MATERIAL_COLOURS` w
  `build_car.py`, te same co w `cars.py`: szklana szyba, ciemna opona, ciepła lampa, czerwona tylna).
- **`port/renderer/models3d_draw.cpp`**: mapowanie sprite'a w shaderze — varyingi `vLocal`/`vLocalNrm`
  (przestrzeń modelu) i funkcja `PlanUv(p, n)` + uniformy `uPlanRect` (u0,v0,du,dv), `uPlanSize` (szer., dł.,
  wysokość), `uPlanPaint` (tylko materiał `*paint*`). `SpriteTexture()` liczy przy uploadzie obwiednię alfa
  sprite'a (wcięcie 0,75 px) i trzyma ją w `SpriteTex::mRect`; wysokość modelu z granic siatki; footprint
  `car_info.w/h / 64` z gry.
- **`port/src/frame3d.cpp`**: `AddCar(... planWidth, planLength)` (`w/h` z `get_car_info_4BF1F0`), test model
  też; `ReadCarLook` liczy **czwarty** kolor (tylne lampy — `kReddest` z tylnego pasma sprite'a), `CarSlot`
  rozróżnia `lamp_rear`; `Instance::mCarColours[4][3]`.
- **Brakujące modele**: log startowy `car models: 83 vehicles in the table, 0 without a model` (pętla po
  `car_model_enum::none`) i jednorazowy log `car model N has no 3D model` w ruchu. Karma Bus (model 86) ma
  `car_086.glb` i rysuje się modelem (test `REG2_3D_TESTMODEL=84 REG2_3D_TESTSKIN=26`).
- **Weryfikacja**: 83 auta, 0 zdegenerowanych, IoU plan 0,831–0,966 (średnio 0,931), `uv_spread` 0/83 (czyli
  zero układu sprite'a w plikach); zrzuty z dynamicznym mapowaniem (Karma Bus, Fire Truck) wyglądają jak
  wcześniejsze z pieczonym UV.

### Tura 114 — podłoga łącznika z sufitu, ciągnik, tekstury aut, światło z gry

**Podłoga łącznika nad ziemią (`world3d_bake.cpp`).** Top-down nie maluje nic na komórce gruntu, której blok nie ma
słowa `lid` (0) — a taka komórka bywa chodnikiem pod wiaduktem albo w łączniku (bil: pas y=160, x=111..120, poziom 1,
lid 0000, slope 0x03). Nowa reguła: `groundNoLid = płaski blok && mLid == 0 && typ != AIR`; jeśli nad nim (poziom+1..7)
jest blok z kaflem, jego kafel idzie na tę podłogę (`recordDressed(..., pCeiling->mLid, 5)`). Log: `3707 lidless
ground floors filled from the ceiling above (0 of them with a neighbour's tile instead)`; świat 349760 → 357382
trójkątów. `REG2_3D_TILEDUMP` ma powód 5 = sufit. Sprawdzone w TPP (x=111..113 zielony kafel dachu, x=114..119
kafle jezdni 2f3/2f5 — podłoga tunelu jest).

**Ciągnik (`tools/blender/build_car.py`).** `build_tractor()`: długa maska (loft), chromowany grill z belkami i
zderzak, przednie błotniki, kabina z szybami w pasmach `extra_levels` (drzwi + okno sypialni), płaska ściana tyłu,
szyba przednia, lampki dachowe, dwa kominy, rama podwozia, zbiorniki, piąte koło, błotniki tylne i trzy osie
(przód + tandem w ±0,10·długości, bliźniacze opony z tyłu). Wyjęty z `build_onebox`. Auto 63/64: 1190 tri,
IoU planu 0,905→0,914. Straż pożarna: drabina przeniesiona na dach pakunku, IoU 0,831→0,883, długość 1,94 komórki.
Przebudowane `car_063`, `car_064`, `car_017` (+ `reg2_assets`).

**Tekstury aut (`models3d_draw.cpp`).** Sprite'y są uploadowane w 4× (Catmull-Rom, `UpscaleSprite`) z filtrem
`GL_LINEAR`; nowy `uPlanTexel` liczy wyostrzenie 5-tapowe (unsharp 0,85) + kontrast/nasycenie 1,10 + ziarno
modelu (0,955..1,045) tylko na ścianach malowanych sprite'em (`planPaint`). Kolor oceny shaderów zmieniony na
`(1.02, 0.99, 0.95)` (mniej cyjanu).

**Doba z gry (`day_night.hpp/.cpp`, `frame3d.cpp`).** `LevelLighting` + `Lighting()`/`LightingAtHour(h)` +
`DaylightAtHour`: NOON → ambient 1/1/1, dzień 1, światła 0; DUSK (albo sieć, brak `gpRng`) → ambient = `sAmbient`
(mapy), dzień 0, światła 1; cykl → ten sam wzór i ten sam tint, co `SetAmbient` (jedna formuła, więc top-down i 3D
nie mogą się rozjechać). `SunForState(hour, light, centre)` zastąpiło `SunForHour`: wagi dnia/zmierzchu/nocy z
`light.mDay` (nie z wysokości słońca), ambient niebo 0,255·level / ziemia 0,165·level, barwy: słońce
{0.24,0.236,0.225}, zmierzch {0.20,0.155,0.11}, księżyc {0.056,0.064,0.079}, niebo {0.46,0.53,0.64} /
{0.34,0.25,0.20} / {0.030,0.038,0.060}. W klatce: `PortDayNight::Lighting()`, godzina z `PortDayNight::Hour()`
(stałe: 12:00 / 18:50), log `[render3d] lighting: hour …, day …, lights …, ambient … (LIGHTING CYCLE|fixed, game
lighting N)`.

Zweryfikowane na cyklu (prawdziwy rejestr to `~/.local/share/reG2/gta2_registry.ini`, nie kopia w `GTA2 DATA`;
`day_length 15`, `day_start` przestawiany na 6/12/19/21/0, para zrzutów top-down + TPP na tym samym waypoincie)
— średnia jasność V (top-down / TPP): 6:00 0,208/0,223, 12:00 0,277/0,294, 19:00 0,213/0,219, 21:00 0,150/0,153,
0:00 0,150/0,159; odcień nocy zielony w obu (top-down 0,119/0,195/0,140, TPP 0,114/0,232/0,133). Stałe tryby:
NOON 0,277/0,294, DUSK (ambient 0,1) 0,104/0,150.

**Światła idą z gry, nie z własnego modelu.** `port_FrameLights()` (`port/renderer/frame_lights.hpp` + `gbh_api.cpp`)
oddaje `gLights[256]` — dokładnie tę listę, którą top-down sumuje w `LightSum`: lampy mapy (z migotaniem
`Light::PoolUpdate`), blaski lamp portu (`port_LampLight`), reflektory i światła stopu aut, ogień, wybuchy. W 3D:
`DynamicLight` dostał `mCeiling` i promień (`mDirX/mDirY/mWidth/mBeam`), shader `Shade` liczy to samo co `LightSum`
(liniowy spadek `(r−d)/r`, `below = 1 − smoothstep(ceil, ceil+0,4, z)`, stożek promienia + blask, `min(spots, 0.6)`),
a `frame3d.cpp` bierze z listy do 16 świateł (score = zasięg·jasność / odległość) i przepuszcza przez `SmoothLights`
(które teraz niosą też sufit i promień). Usunięte: tabela `mpLightData` w `frame3d.cpp` (`MapLight`,
`ReadMapLights`), własne reflektory/stop/cofanie w 3D i mnożniki `1,30`/`1,7`/min 6 — `dim` to teraz udział świateł
z `LevelLighting::mLights`. Efekt: lampa, reflektor i wybuch mają w obu widokach tę samą barwę, zasięg i wysokość.
Pomiar: 21:00 na (110,153) gra oddaje 0 świateł (top-down też ciemny), na (43,94) 7 lamp (barwy 0.87/0.62/0.31,
0.19/0.24/0.85, 0.88/0.15/0.22 — te same, co w top-down).

**Modele latarni usunięte.** `assets/models/lamp_0/1.glb` (i kopie w `addons/models`), `tools/blender/build_lamp.py`,
zadanie w `tools/build_models.py`, `PortModels3D::FindLamp` i `lamp_` w `models3d.cpp` — skasowane. Słupek latarni
to sprite gry (billboard w 3D, `HideSprite` → `addBillboard`), a światło daje lista świateł gry na wysokości głowicy
(z mapy: 1,5–4,5 komórki). Gra: `[models3d] 92 models, 112453 triangles, 0 failed` (było 94).

**Przełączniki:** `REG2_3D_LAMPDBG=1` wypisuje teraz listę świateł klatki (udział świateł, pozycja, kolor, zasięg,
sufit, promień) plus pierwszych 4 z `gLights`; `REG2_3D_MAPLIGHTS=1` bez zmian (tabela `mpLightData`).


### Tura 115 — światło jak w oryginale, auta bliżej sprite'ów, zniszczenia, szyby, peds

**Oświetlenie przepisane na arytmetykę top-down (`shader_common.cpp`, `pass3d.*`, `frame3d.cpp`).** `Shade()` liczy
teraz to, co renderer 2D: **art × (ambient poziomu + światła)**, w przestrzeni kolorów, w której art jest narysowany —
bez `ToLinear`/ACES/`ToSrgb` i bez „grade'u" (mieszanie nasycenia, `(x−0,074)·1,75`, tint). Ambient to
`LevelLighting` z gry (ta sama liczba, którą `port_SetAmbient` daje kaflom: NOON 1/1/1, cykl 19:00 0,592/0,539/0,501,
21:00 0,095/0,098/0,106). Słońce zostało tylko jako **kształt** na tym świetle: `uShadeLo` (0,70–0,86) dla ściany
odwróconej od słońca, `1` dla zwróconej, `ndl·shadow` pomiędzy, `uSunColour` = tint o jasności ≈1 (dzień
1,00/0,99/0,97, zmierzch 1,06/0,99/0,90, noc 0,90/0,95/1,04). `Sun` ma teraz `mAmbient`, `mShadeLo`, `mColour`,
`mSky`; pogoda skaluje ambient (mAmbientScale) i łagodzi kształt (mShadeLo) zamiast „mnożyć słońce".

Usunięte wszystkie „warstwy pikseli" nałożone na tekstury: relief z luminancji kafla (`uBump`/dFdx), mokre plamy na
jezdni (`uRoad`), ziarno/trawa/wiatr (`uGrass`), ziarno na lakierze auta (`grain` w `models3d_draw.cpp`). Zostały:
woda (`REG2_3D_WATER`), mgła i własny blask słońca (specular).

**Światła klatki = siatka świetlna gry (`Source/Light.cpp`: `LightGrid::CollectLightsInArea`).** 3D bierze lampy
z tej samej siatki, w której trzyma je gra (te same obiekty `Light`: migotanie `PoolUpdate`, promień, barwa), w kole
30 komórek wokół kamery 3D, i dokłada do nich listę `port_FrameLights` (reflektory, stop, blask lamp portu, ogień,
wybuchy) z odsiewem duplikatów po pozycji. Dzięki temu lampa świeci w 3D niezależnie od tego, gdzie stoi kamera 2D
(selftest teleportuje gracza, więc wcześniej lista przychodziła z innego miejsca planszy). Pomiar noc (110,153, 21:00):
top-down (0,062, 0,133, 0,091), 3D (0,063, 0,120, 0,088); dzień: 0,277/0,295 vs 0,292/0,261 (jasność/nasycenie).

**Auta: wymiary bliżej sprite'ów (`tools/blender/build_car.py`).** `TUB_NARROW` 0,90 → **0,97**; wysokości
jednobryłowych i ciężarówek niżej: van 1,08→0,92, bus 1,08→0,95, apc 1,00→0,88, buggy 0,86→0,80, train/wreck
1,02–1,05→0,94, truck 1,16→1,00, tow 1,02→0,90, pickup 0,92→0,84, tractor 1,22→1,04, trailer 1,04→0,94,
tank 0,74→0,70; lody na dachu venu 2,9·r → 1,95·r. Koła z własnego pomiaru sprite'a: promień = `ry·cells_per_px/2`
(clamp 0,85–1,30 zapasu), zewnętrzna ściana opony równo z obrysem sprite'a (`plan_half − 0,45·tyre`), wanna
cysterny wypełnia plan (`min(0,47·w, 0,46·h)`). Przykłady: Ice-Cream Van wys. 0,938 → **0,733**, Hot Dog Van
0,851 → 0,741, Fire Truck 0,781 → 0,683, Box Truck 0,616 → 0,531, Bus 0,675 → 0,594 (IoU 0,906 → **0,994**).
Wszystkie 83 auta: IoU planu min 0,810 (Schmidt), średnio 0,928; 0 zdegenerowanych.

**Model zniszczeń (`models3d_draw.cpp`).** Wierzchołki: `uDent` (vec4 — przód-prawo, przód-lewo, tył-prawo, tył-lewo)
liczone z bitów `mDamagedAreas` gry (`FrontRightHeadlight_6`, `FrontLeftHeadlight_23`, `BackRightBrakeLight_5`,
`BackLeftBrakeLight_22`) × `damage`; w VS wgniecenie wciska siatkę wzdłuż normalnej w promieniu ~0,8·szerokości
modelu plus zmarszczka (sin), a przy `damage > 0,3` bez bitów wgniatane są wszystkie cztery rogi (0,55×). Fragment:
sadza (soot) w dużych plamach przy `damage > 0,55`, pęknięta szyba przy `damage > 0,35`, zgaszone lampy
(`uLampBroken`), rysy jak wcześniej. Podgląd: `REG2_3D_TESTDAMAGE=0..1` (+ `REG2_3D_TESTLAMPS=0xC00060`).

**Szyby (`uGlass`).** Materiał z „glass" w nazwie dostaje szkło: ciemny tint + odbicie nieba z fresnelem Schlicka
(0,05 + 0,95·(1−N·V)⁴, domieszka 62 %), więc szyba jest czarna na wprost i lustrzana pod kątem; nadal oświetla ją
`Shade` (ulica, słońce, lampy), a `uShininess=180` daje ostry błysk.

**Peds (`build_ped.py`, `models3d_draw.cpp`, `frame3d.cpp`).** `loft()` dostał `width`/`depth` — przekrój w
przestrzeni gry, więc tors jest teraz klatką (1,22 × 0,78), a nie beczką; miednica 1,16 × 0,84. Chudsze kończyny:
ramię 0,018/0,0155 → 0,0145/0,0118, przedramię 0,0145→0,0108, dłoń 0,013→0,0098, udo 0,034→0,0285, łydka
0,024→0,0185/0,0158, stopa 0,028×0,026×0,044 → 0,023×0,021×0,040, mniejsze barki (0,019→0,0145) i włosy z tyłu.
Poza spoczynkowa: kolano lekko zgięte (0,07), łokieć 0,18, ramię 0,085 od tułowia. **Gracz**: `kPlayerScale = 0,92`
(model gracza mniejszy od pedsów wokół), a kamera odsunięta o ten sam stosunek (`kCameraDistance = 0,63/0,92`), więc
kadr (głowa w środku, stopy na dolnej krawędzi) zostaje.

**Plamy krwi i ślady (`frame3d.cpp`, `IsGroundDecal`).** Łącznik krwi (`ParticleManager::SpawnBlood`, stan 39) chodzi
po **sześciu** klatkach sprite'a (191–196), a dekalem była tylko 191 — stąd plama migotała między płaską a stojącym
billboardem, gdy rosła. Teraz wszystkie sześć to dekal podłoża (jak ślady opon: obiekty `*_skid_*`).

**Przełączniki:** `REG2_3D_TESTDIST=<komórki>` — odległość modelu testowego od kamery (domyślnie 1,6).

**Co jeszcze zostaje (audyt zgodności z top-down):**
- **Drzwi i wsiadanie/wysiadanie** — bez zmian: model auta to jedna siatka, a renderer nie ma węzłów części, więc
  animacja drzwi wymaga rozbicia karoserii na osobne prymitywy (drzwi L/P, maska, bagażnik) z nazwami w GLB i
  transformacji per część w `models3d_draw.cpp`; wsiadanie/wysiadanie to ruch gracza do drzwi (gra ma już własne
  `EnterCar`/`ExitCar` — trzeba by tylko animować pozycję, a nie teleport).
- **Własne efekty krwi portu** (`port/src/blood_effects.cpp`: odciski stóp, plamy) rysują się tylko w 2D przez
  `pgbh_DrawQuad` — w TPP ich nie widać; do zrobienia to samo, co z plamą gry: `AddFlatSprite` per znacznik.
- **Krew na karoserii** (`blood_effects.cpp` 973) — 2D; w 3D da się to samo zrobić plamą na lakierze.
- **Wymiary pedsów**: gracz 0,92, NPC 0,95–1,0 (z `ReadPedLook`); model pedsa ma głowę nieco dużą wobec tułowia
  (skull_r 0,0325) — następny krok, jeśli sylwetka dalej nie siada.

### Tura 116 — pełny start (intro + menu) i osobny rejestr do testów

Gra startowała od razu na mapie, bo w **rejestrze portu** (`~/.local/share/reG2/gta2_registry.ini`, folder gry
per-user) siedział blok z wczesnych testów:

```
[HKLM\SOFTWARE\DMA Design Ltd\GTA2\Debug]
mapname = sz:bil.gmp / scriptname = sz:bil.scr / stylename = sz:bil.sty
skip_frontend = dword:00000001
```

`bSkip_frontend` (`Source/debug.cpp`: `Debug_Setting_Exists("skip_frontend")`) wycina `bDoFrontEnd`, więc gra
wchodzi od razu w poziom. W repo i w buildzie rejestru nie ma — to był stan tego komputera.

- Blok `[Debug]` usunięty z `~/.local/share/reG2/gta2_registry.ini` i z nieużywanej kopii
  `GTA2 DATA/gta2_registry.ini`. Sprawdzone: start bez niczego w środowisku daje `Movie C:\Movie\intro.bik`,
  `First frontend frame presented`, `Sound bank fstyle` — czyli intro i menu.
- Testy mają **własny folder gry**: `/tmp/lv/game` (symlinki `data`/`player`/`test` do per-user folderu) i swój
  `gta2_registry.ini` z blokiem `[Debug]`; wrapper ustawia `RECOMPLAUNCHER_DATA=/tmp/lv/game` (GameFolder bierze
  tę ścieżkę w `port/setup/setup.cpp:GameFolder`). Dzięki temu headless-test nadal wchodzi prosto do `bil.gmp`,
  a zwykłe uruchomienie gry nigdy nie zależy od stanu testów.

### Tura 118 — szyby zmierzone w sprite'ach i szyba na skosach kabiny

Skarga: „kabiny i szyby źle wyglądają, zmierz piksele odpowiadające za szyby, żeby pokryć je teksturą". Dwie
przyczyny, obie naprawione.

**1. Szyba na skosie była lakierowana.** `glass_material` w `build_car.py` zwracało `PAINT` dla każdej ściany ze
skosem `n.y > 0,55`, a skos przedniej szyby (38°) ma `n.y ≈ 0,79` — cała przednia szyba i tylna dostawały
kolor maski/bagażnika, szkłem były tylko flanki. Doszło do tego, że **kabina stała ~20 wierszy za daleko w tył**:
`build_threebox` brał `front_window`/`rear_window` z tabeli gry jako krawędzie kabiny, a to są offsety **bocznych**
szyb (gra używa ich w `Car::SpawnDamageFireEffect` do podpalania blisko okien; porównane z artem: B-Type tabela
15/−21 → wiersze 34/106, art ma szybę w 10–13 i 81–86, różnica stała ~20 wierszy = 10 px tabeli).

**2. Pomiar okien (`tools/spritescan.py`, `_measured_windows`).** Wzdłuż środkowej linii sprite'a (środkowa trzecia
szerokości, bez opon) liczony jest na każdy wiersz jasność i chromatyczność. Dach = najdłuższe jasne pasmo
(`L ≥ 0,80·ref`, 16 % długości, 8 % od końców); szyba = pasmo **innego koloru niż lakier** (odległość
chromatyczności od lakieru > `max(0,16; 0,55·max)`, `L < 0,90·ref`), przyległe do dachu z przodu/tyłu (luka ≤ 6 %
długości). Chromatyczność (a nie jasność) jest tym, co rozdziela szybę od ciemnej maski — maska to ten sam lakier
w cieniu. Kabriolet/roadster (brak jasnego dachu, ciemne chłodne pasmo w środku) → `canopy`: cała kabina szkłem,
końce pasma to skosy. **Wynik: 72/83 aut zmierzone** (4 canopy: Beamer, Minx, Arachnid, T-Rex); reszta — busy,
pociągi, czołg, część vanów — zostaje na tabeli gry, bo art nie daje tam pasm.

**3. Spec i geometria.** `cars.py --dump-spec` pisze `glass: {roof, windscreen, rear_window, canopy}` i `doors`.
`build_threebox`: kabina z 11 stacji (skos 0/22/50/78/100 %, dach 35/70 %, skos tylnej szyby), `y` po krzywej
`0,40t + 0,60t²` (szyba odchodzi od maski płasko i zawija się w dach); skos ma **podłogę** długości
`max(0,03·długość, 0,75·wysokość kabiny)`, bo art skraca szybę do 3–4 wierszy; szerokość stacji z lokalnej
szerokości sylwetki (0,92). Materiał: skosy i boki = `car_glass`, dach = `car_paint`, słupki A/C z boków skosów,
słupek B dla `doors ≥ 4` w środku między `front_window` a `rear_window` z tabeli. `add_roof_extras` dostaje
`roof_front..roof_back` (nie całą kabinę).

**4. Szyba nosi sprite (`models3d_draw.cpp`).** `uPlanPaint` zapala się też dla materiałów `*glass*`; w gałęzi
szkła `albedo = mix(albedo, uColour, 0,55)` przed fresnelem — szyba czyta własne piksele szyby ze sprite'a, ale
ściągnięte do ciemnego koloru szyby, bo szyba modelu jest dłuższa niż pasmo w sztuce i rozciągnięta na maskę musi
czytać się jako szkło.

**5. Przebudowa i pomiar.** 83 auta przebudowane (`tools/build_models.py --only car_`); `modelsheet.py`: 92 modele,
125 855 trójkątów (było 116 545), IoU sylwetki min 0,809 (car_036), średnio 0,931 (było 0,810 / 0,928), żadne auto
nie ma odwróconych ścian ani zdegenerowanych trójkątów. Gra: `92 models … 0 failed`, zrzuty TPP bez błędów GL.
Sprawdzone w grze z `REG2_3D_TESTMODEL=50/2/62` + `REG2_3D_TESTSKIN`: szyby ciemne z odbiciem, sprite na dachu
i bokach bez zmian.

**Co jeszcze zostaje (szyby/kabiny):**
- **vany, busy, pickupy** (`build_onebox`, `build_cabbox`, `build_tractor`): przednia szyba to nadal cienki
  pudełkowy `box` przed ścianą czołową — bryły są zaokrąglone, ale szyba jest płaskim prostokątem; te auta mają
  zmierzony `roof` w specu (np. Van 44–85, Hot Dog 40–118, Truck Cab 57–87), więc da się z tego zrobić skos jak
  w threeboxie.
- **drzwi, wsiadanie/wysiadanie** — bez zmian (jedna siatka na auto, brak węzłów części; opisane w turze 115).

### Tura 119 — analiza sprite'ów w sekcje i modele z uśrednionych sekcji

Punkt wyjścia: „dalej niektóre auta wyglądają jak pudła; napisz narzędzia do analizy sprite'ów wszystkich aut,
wydzielaj sekcje, porównuj między sobą wyniki, a modele buduj z uśrednionych sekcji, nie piksel po pikselu".

**Narzędzia (nowe).**
- `tools/spritesections.py` — tnie sztukę na **sekcje** wzdłuż długości: `nose` (maska / czapka vana), `windscreen`,
  `roof`, `rear_window`, `tail` (bagażnik/paka); sztuka bez zmierzonych pasm (bus, pociąg, czołg) = jeden `body`.
  Sekcja ma `row0/row1`, `fraction`, `half` + `half_start/half_mid/half_end` (w komórkach) i `taper`; do tego
  `corner` (ile wierszy od końca do 95 % szerokości — promień zaokrąglenia) i `axles` (offsety kół z tabeli gry jako
  udział długości). Funkcje: `sections(parts)`, `layout_of(parts)`, `describe(measured)`; CLI wypisuje pomiar
  (i `--json`).
- `tools/sprite_study.py` — badanie całej listy: agregat na typ auta (układ sekcji, mediana + kwartyle udziału
  każdej sekcji, mediana `corner` i `axles`), **lista wartości odstających** (sekcja ±>10 pp od mediany typu —
  wskazówka do obejrzenia sztuki, nie wyrok), `montage_<typ>.png` z sekcjami nałożonymi na sztukę i podpisami,
  `sections.json` / `report.txt` / `outliers.txt`. `--prior-out` zapisuje tabelę median na typ
  (`assets/specs/sections_prior.json`), `--prior-in` waliduje przebieg wobec priora, `--compare A B` pokazuje co
  przesunęło się między dwoma przebiegami detektora (strojenie algorytmu).

**Detektor — poprawka z porównania.** `spritescan._measured_windows`: pasmo dachu jest **dociągane do szyb**
(od końca przedniej szyby do początku tylnej), bo jasne pasmo kończyło się o 2–4 wiersze przed szkłem i w układzie
zostawały luki. Stan: **72/83 aut zmierzone** (11 bez pasm: 2 pociągi, czołg, bus, część vanów/trailerów),
typy `car` 12/14, `sports` 21/22, `compact` 8/9, `van` 11/12, `limo` 3/3, `pickup` 2/2, `truck` 4/5.
Odstające (do przejrzenia w `outliers.txt`): m.in. Cop Car (12 — jasny lakier, jasność myli detekcję dachu),
wreki (ciemne), Panto 16, Wellard 1, Beamer 5.

**Spec.** `cars.py --dump-spec` dokłada `sections` (z `spritesections.sections(parts)`).

**Model — korpus z sekcji (`build_car.py`).** Zamiast 15 surowych wierszy sylwetki (kwantyzacja: pół szerokości
skacze między kilkoma wartościami, ostatni wiersz sztuki bywa pojedynczym pikselem → 0,069 zamiast 0,24) stacje
biorą **profil z sekcji**: w sekcji pół szerokości liniowo `half_start → half_mid → half_end`, ze środkiem
przyciętym między końcami (szum sztuki nie robi garbu), stacja poza sekcjami bierze skrajną szerokość najbliższej
sekcji. Pierwsza próba (parabola przez start/mid/end) robiła garb na vanie i poszerzała tył B-Type (IoU 0,914 →
0,875) — odrzucona.

**Jednobryłowe („pudła”) — kabina ze skosem.** `build_onebox` (van, bus, apc, buggy, wreck, train) miał płaską
górę przez całą długość i szybę jako płaski `box` na czole. Teraz: `cab_rake` na typ (van 0,17 · bus 0,07 ·
apc 0,13 · buggy 0,20 · wreck 0,15) schodzi górą od `cowl_top` (0,44 wysokości) do dachu po smoothstepie, a
nachylony fragment góry (płaska część, `|n.x| < 0,55`) dostaje `car_glass` — przednia szyba jest skosem bryły.
Tył analogicznie, ale tylko gdy sztuka zmierzyła tylną szybę albo to autobus (van ma tam drzwi).

**Wynik.** 83 auta przebudowane: 115 940 trójkątów (było 116 344), IoU sylwetki **min 0,814 / średnio 0,931**
(było 0,809 / 0,931), 0 odwróconych ścian, 0 zdegenerowanych. Gra: `92 models … 0 failed`. Vany i busy mają
teraz skos kabiny i zaokrągloną bryłę zamiast prostopadłościanu; profile szerokości są gładkie (bez skoków
kwantyzacji). Opis narzędzi: README-3D.md „Sekcje sprite'ów aut".

**Do zrobienia dalej:**
- `build_cabbox` (pickup, truck, tow) i `build_tractor` — dalej bryła z pudełkiem szyby na czole; ten sam skos
  kabiny da się tam wstawić (mają zmierzony `roof`: Pickup 64–91, Truck Cab 57–87).
- Wykorzystać `corner` i `sections_prior.json` w builderze: dziś `corner` tylko jest mierzone, a prior nie jest
  jeszcze przez nikogo czytany — kandydat: brakujące sekcje (bus, pociąg) i zaokrąglenie końców (dodatkowe stacje
  czoła/tyłu po elipsie).
- Cop Car (12) i inne jasne auta: detekcja dachu po jasności myli się (cała sztuka jasna) — do detekcji dachu
  przydałby się sygnał z krawędzi/konturu, nie z samej luminancji.

### Tura 120 — profil boczny: wysokości z jednej tabeli na typ (zgadywanie + analiza)

Uwaga: „w vanach, ciężarówkach itd. mają płaskie wysokie progi; trzeba trochę zgadywać wysokość szyb — wiem, że jest
problem z bokami, skoro widzimy tylko górę, ale trzeba opracować metodę i mieszać zgadywanie z analizą".

**Diagnoza.** Góra sprite'a nie ma ani jednego piksela wysokości. Sprawdzone sygnały, którymi chciałem zgadywanie
podeprzeć: jasność w poprzek szerokości („płaskowyż dachu") i chłodny odcień pasa przy krawędziach (szyby boczne)
— oba zawodzą (dla vana 68 stosunek płaskowyżu dachu 0,05, dla vanów 4/52 cała sztuka jest chłodna, więc test
odcienia świeci wszędzie). Wysokości są więc **zgadywane**, ale było to zgadywanie rozsiane literałami po builderach:
van miał pasmo szyb `belt 0.44 → win_top 0.74` (jak autobus) i 44 % płaskiej płyty pod nim, kabina ciężarówki
`0.46 → 0.80`, ciągnik `0.50 → 0.80`, każde z osobna.

**Metoda („zmierz plan, zgadnij bok, powiąż jedno z drugim").**
- `tools/vehicle_profiles.py` — **jedna tabela** `PROFILES` na typ auta (`van`, `bus`, `apc`, `buggy`, `train`,
  `wreck`, `truck`, `tow`, `pickup`, `tractor`, `trailer`, `tank`, `car`, `sports`, `compact`, `limo`) i
  `STYLE_OVERRIDES` (`truck/fire|garbage|box`, `van/hotdog|icecream`). Klucze: `height` (×szerokość), `sill`
  (góra ciemnego progu), `belt` (dół szyby), `win_top` (góra szyby / linia dachu), `top_scale` (tumblehome),
  `window` (`cab`/`full`/`slit`/`none`), `rake`/`rear_rake` (skos kabiny/tylnej szyby jako ułamek długości),
  plus `cab_top`/`cargo_top`/`cab` dla truck/tow/pickup i `hood_top` dla ciągnika. Uzasadnienie każdej liczby w
  docstringu; `python3 tools/vehicle_profiles.py` wypisuje tabelę.
- `cars.py --dump-spec` wkłada profil do speca (`profile`); `build_onebox`, `build_cabbox`, `build_tractor` i
  `build_threebox` czytają z niego wysokości i pasma (fallback: stare literały, więc starszy spec się zbuduje).
- Nowe wartości vans: `sill 0.11, belt 0.55, win_top 0.80` (szyba w górnej ćwiartce, nie 44–74 %); bus `0.08 /
  0.48 / 0.74`; truck cab `0.12 / 0.52 / 0.82`; ciągnik `0.12 / 0.52 / 0.82` (hood 0.56); pickup `0.12 / 0.50 /
  0.84`, kabrio… (patrz tabela).

**Geometria.** `clamped_levels` dopuszcza poziomy poniżej 0,28 wysokości (tam siedzi `sill`), a `rounded_section`
sortuje flankę po y, żeby poziom progu nie odwracał kolejności punktów. `loft(..., extra_levels=(sill, belt,
win_top))`: pasmo progu → `TRIM`, nadwozia → `PAINT`, szyby (`band == 1`) → `GLASS`. Van/bus dostał ciemny pas progu
przy ziemi, przez co bok czyta się jako próg + nadwozie + szyba + dach.

**Przy okazji: zgubiona szyba ciągnika.** `build_tractor` miał kabinę z 4 stacji i test słupka B na środku ściany
(`z_mid` w środku kabiny → zawsze w luce słupka) — cała flanka była lakierem. Kabina ma teraz 9 stacji, szyba
kierowcy i szyba sypialni wróciły (trójkąty `car_glass` w ciągnikach 63/64: 12 → 32).

**Wynik.** 83 auta przebudowane (po profilach): 83 modele aut, **117 648 trójkątów**, IoU sylwetki **min 0,814 /
średnio 0,931** (bez zmian), 0 odwróconych ścian, 0 zdegenerowanych. Gra: `92 models, 127 159 triangles, 0 failed`.
Opis: README-3D.md „Profil boczny".

**Do zrobienia dalej:**
- nie ma jeszcze automatycznego testu, czy profil „wygląda dobrze" — ocena to `modelsheet.py` + oko; można by
  dopisać do `modelsheet.py` pomiar proporcji (wysokość okna / wysokość nadwozia) i porównać z tabelą.
- `build_cabbox` (pickup/truck/tow) nie ma jeszcze skosu kabiny (jak `cab_rake` w onebox) — dalej pudełko z
  szybą na czole; profil ma już `belt/win_top/sill`, brakuje `rake`.
- drobne: `PROFILES` ma wpisy dla `wreck` w builderach cabbox/onebox, które są martwe (kind `wreck` idzie do
  threebox) — posprzątać przy okazji.

### Tura 121 — bok auta z krawędzi sprite'a („rim") i analiza pasma

Pytanie: skoro sprite jest widziany prawie z góry, to **kilka ostatnich pikseli przy sylwetce to widoczny bok
auta** (cień ramienia, drzwi, zderzaki na końcach) — da się z nich zbudować teksturę boku zamiast rozmazywać na
bok plan (dach i maskę). Tak, da się: pasmo ma głębokość zmienną (szersze na ramieniu, węższe na masce) i jest
czytelne.

**Pomiar (`tools/spriterim.py`, nowy).** Dla każdego wiersza sztuki głębokość pasma z lewej i prawej:
jasność bazowa wiersza = 85. percentyl (dach jest najjaśniejszy), idziemy od krawędzi sylwetki w głąb, dopóki
piksel jest ciemniejszy niż 0,8·baza; limit 45 % półszerokości, wiersz cały ciemny → 15 %, minimum 1 px.
`rim(parts)` → `{depth_px, half_px, ratio, rows}`; `side_strip()` zwija pasmo do 16 kolumn (0 = zewnętrzny
piksel, 15 = granica z dachem), `strip_image()` rysuje oba boki obok siebie; CLI zapisuje `rim_NNN.png` +
`rim.json`. Zmierzone `ratio` 0,15–0,57: B-Type 50 → 13 px z 33 (0,39), van 68 → 16/40 (0,40), autobus 11 →
14/40 (0,35), kabina ciągnika 63 → 6/40 (0,15; sylwetka wąska, pasmo cienkie), buggy → 0,57.

**Renderer (`port/renderer/models3d_draw.cpp`).** Pasma budowane **przy wczytaniu sprite'a** (żadne piksele sztuki
nie trafiają do modeli): `BuildRimStrip` (32 kolumny = lewa 16 + prawa 16, wiersz na wiersz sztuki) i
`BuildEndStrip` (32 wiersze = przód 16 + tył 16, kolumna na kolumnę sztuki) → `SpriteTex.mRimId`/`mEndId`
(`GL_RGBA8`, `LINEAR`, `CLAMP_TO_EDGE`), w `SpriteTexture()`. Shader: `PlanRimUv(p, n)` zwraca uv i rodzaj — 0 dla
dachu/maski (dotychczasowy `uSheet`, `q.y > 0,7`), 1 dla flanki (`uRimTex`), 2 dla przodu/tyłu (`uEndTex`).
Wzdłuż wysokości `t = y / uPlanSize.z`: próg (t = 0) → kolumna 0 (zewnętrzny piksel), dach (t = 1) → kolumna 15;
przód: t = 0 → najprzedniejszy wiersz sztuki (zderzak), t = 1 → wiersz 15 (dalej w maskę). Unsharp mask tylko dla
`rimUv.z < 0,5`. Wyłącznik `REG2_3D_NORIM=1` (A/B na starym próbkowaniu planu). Jednostki tekstur: 0 arkusz,
1 mapa cieni, **2 rim, 3 end** (samplery 2 i 3 resetowane pod modelami).

**Analiza.** `tools/sprite_study.py`: kolumna `rim px/share` na typ (mediana `depth_px` i `ratio`, min/max),
`rim` w `sections_prior.json` (przebieg `--prior-out` bez zmian w sekcjach), `--render` rysuje
`rims_<typ>.png` (sztuka + rozwinięte pasmo obok). `cars.py --dump-spec` dopisuje `rim: {depth_px, half_px,
ratio}` do `car_spec_NNN.json` (83/83 speców; geometria bez zmian — model 50 nadal 1690 tri).

**Weryfikacja (bez okna, `/tmp/lv3/reg2.sh`, `REG2_3D_TESTCAR` + `REG2_3D_TESTSKIN`).** B-Type 50, van 68,
kabina 63, autobus 11, z `REG2_3D_NORIM=1` i bez: bez pasma bok auta to jasny „smug" dachu/maski (kabina B-Type
wygląda jak lita płyta w kolorze dachu), z pasmem bok czyta się jak bok — ciemny lakier z detalami, szyba boczna
jako ciemny pas, przód jako zderzak/atrapa (B-Type: wiersz 0 sztuki to lawendowo-szary pas zderzaka, taki właśnie
kolor wjeżdża na czoło modelu). Kabina ciężarówki (63) — pasmo cienkie (6 px), zmiana mniej widoczna.

**Uwaga o `REG2_3D_TESTMODEL`.** To indeks w wektorze modeli (kolejność `readdir`), **nie numer auta** — indeks 50
to `car_046`. Doszedł `REG2_3D_TESTCAR=<numer>`, który szuka modelu po numerze (`PortModels3D::FindCar`).

**Do zrobienia dalej:**
- szyby na skosach (windscreen/rear window) przy stromym skosie (q.y < 0,7) biorą pasmo końca zamiast wierszy
  szyby w planie — kolor i tak dominuje tint szkła, ale można by je trzymać na planie;
- `rim` w specu nie jest jeszcze używany przez buildery (np. szerokość pasma progów albo skos ramienia);
- w `rims_<typ>.png` można by dorysować, jak pasmo trafiło na wysokość modelu (kolumna 0 → próg, 15 → dach).

### Tura 122 — przód auta jest na dole sztuki (obrót o 180°), wygładzenie pasm krawędzi

**Zgłoszenie:** „jakby tekstura była obrócona o 180° względem modelu, czyli przód jest na bagażniku; cały atlas ma
te tekstury zorientowane w jedną stronę".

**Przyczyna (potwierdzona w kodzie gry, nie na oko).** `Draw::DrawFigure` (Source/Draw.cpp) buduje kwadrat sprite'a
z wierzchołkiem 0 w `(-half_w, -half_h)` i **uv (0, 0)** — czyli pierwszy wiersz sztuki ląduje na **tylne** końcu
auta, a ostatni na przednim. To samo mówią piksele świateł: `PortLights::LampPixel` (delta 6 = lampa czołowa) daje
dla B-Type 50 `py = +28` z 64 wierszy gry → wiersz 92 z 128 sztuki (dolna połowa), a `car_info.front_window_offset`
jest dodatnie w stronę przodu (używane w `Car::SpawnDamageFireEffect` jako +y lokalne auta). Narzędzia zakładały
„row 0 = przód" — więc **geometria i tekstura planu były obrócone o 180° razem**: model jechał „tyłem do przodu",
z tyłem z przodu i maską z tyłu (ten „V" z dołu sztuki to atrapa chłodnicy przodu, nie bagażnik).

**Zmiany.**
- `tools/spritescan.py`: `SpriteParts.__init__` odwraca wiersze sztuki raz (`rgb[::-1]`, `mask[::-1]`) — od tego
  miejsca `row 0` = przód wszędzie: sekcje, szyby, lampy, `row0/row1` w specu, `build_car`. `_measured_windows`
  (pasmo przed dachem = szyba czołowa), `_table_cabin_rows` (`row = (h/2 - offset)/h`), `_find_lamps`
  (jasne plamy na górze = reflektory) były już napisane pod „row 0 = przód", więc zadziałały bez zmian.
- `port/renderer/models3d_draw.cpp` (shader): `PlanUv` i `PlanRimUv` liczą `along = 0.5 - p.z / uPlanSize.y`
  (było `+`), fallback skosów zamieniony stronami (`q.z <= 0` → dolne wiersze sztuki), a `PlanRimUv` dla przodu
  bierze drugą połowę pasma końca (`facing = q.z <= 0.0 ? 1.0 : 0.0`; `BuildEndStrip` ma w pierwszej połowie bandę
  pod pierwszym wierszem sztuki = tył). Oś `u` bez zmian (u rośnie z x modelu po obu stronach).
- Wygładzanie: głębokość pasma krawędzi uśredniana po 5 wierszach — `_smooth_depths` w `tools/spriterim.py` i
  `SmoothDepth` w `BuildRimStrip`/`BuildEndStrip` (B + E liczyły 2 nowe przebiegi: pomiar wszystkich wierszy/kolumn,
  potem resampling z wygładzonymi głębokościami). Próg per wiersz szumi o 1–2 px (szew, highlight, dither) i każdy
  skok głębokości to był widoczny stopień na boku modelu.
- Regeneracja: `cars.py --dump-spec` (83 specy, nowe wiersze), `build_models.py` (91 buildów Blendera),
  `sprite_study.py --prior-out` (nowe mediany: `nose` 42,4 % / `tail` 15,6 % dla typu `car` — bo `nose` to teraz
  naprawdę maska).

**Wynik.** IoU sylwetki **min 0,881 / średnio 0,934** (było 0,814 / 0,931); 92 modele, 126 979 trójkątów, 0 błędów.
B-Type (50): `nose` 32 %, `windscreen` 4,7 %, `roof` 52 %, `rear_window` 3,1 %, `tail` 7,8 %. W grze (bez okna,
`TESTCAR=50 TESTSKIN=44 DIST=2.6 ANGLE=2.4 PITCH=-0.40`): maska z atrapą i reflektorami z przodu, kabina za nią,
krótki tył; van 68, ciągnik 63 i autobus 11 też mają przód tam, gdzie go rysuje sztuka. Pasma krawędzi po
wygładzeniu nie schodzą już „schodkami" wzdłuż boku.

**Uwaga do starszych zapisów:** opisy sekcji w STATUS-3D (tura 119–121) nazywały `nose` przodem na podstawie
odwróconej sztuki — liczby były wtedy liczone od tyłu; kierunek naprawiony w tej turze.

**Do zrobienia dalej:**
- `lamp_front` (jasne plamy na górze sztuki) to teraz poprawnie reflektory, ale w B-Type to głównie jasna atrapa —
  nadal lepsze są lampy z delty gry (`lamp_px`), te już są używane.
- pasmo końca (przód/tył) nadal rozciąga 16 wierszy sztuki na całą wysokość ściany (atrapa robi się wysoka) —
  można by ograniczyć do pasa nadwozia (jak `sill`/`belt` w profilu).

### Tura 123 — pasmo krawędzi ma rozmiar zmierzony per sprite (nie stałe 16)

Uwaga z poprzedniej tury: „pasmo końca rozciąga 16 wierszy sztuki na całą wysokość ściany". Stałe 16 było
rozwiązaniem tymczasowym: sprite'y mają różne rozmiary i kształty, więc pasmo (ile pikseli przy sylwetce naprawdę
należy do boku/przodu auta) musi być liczone **dla każdej sztuki osobno** i tylko z pikseli, których pomiar jest
pewny.

**Co doszło w rendererze** (`port/renderer/models3d_draw.cpp`, „w locie" z pikseli gry przy pierwszym rysowaniu
sprite'a):
- `BandSize()` — szerokość pasma w texelach = **mediana** zmierzonych głębokości (wierszy dla boku, kolumn dla
  końców), przycięta do 2–24 px. Kilka dziwnych wierszy nie ustawia już szerokości dla całej sztuki.
- `ClampDepth()` — pojedynczy wiersz/kolumna, którego głębokość odbiega od sąsiadów (szew, highlight, krótki róg),
  jest przycinana do 2× mediany lokalnej (okno 11), i dopiero potem `SmoothDepth` (okno 5). To jest „sprawdzenie,
  które piksele można bezpiecznie rozciągać": do pasma wchodzi tylko to, co zgadza się z sąsiadami.
- `BuildRimStrip` zwraca `rimColumns`, `BuildEndStrip` — osobno `endRear` i `endFront` (tył i przód mają różne
  pasma); tekstury mają zmienny rozmiar (`2*rimColumns` × wysokość, szerokość × `rear+front`), a rozmiary idą do
  `SpriteTex` i do shadera jako `uRimBand = (rimColumns, endRear, endFront)`; `PlanRimUv` liczy uv z tych wartości
  (koniec: `base`/`band` zależnie od strony, `total = rear+front`).
- Zmierzone pasma (Python, `spriterim.rim` → `band_px`, `end_rear_px`, `end_front_px`, te same w specu): B-Type 50 —
  13 / 4 / 2; van 68 — 15 / 4 / 6; ciągnik 63 — 6 / 21 / 24; bus 11 — 13 / 4 / 4; auta miejskie (2, 70) — 12 / 2 / 2.
  Czyli pasmo końca to zwykle 2–6 px (zderzak), a nie 16 wierszy; szerokie pasmo ma ciągnik (wysoka atrapa).

**Narzędzia.** `tools/spriterim.py`: `_clamp_depths` + `band_size` (ta sama reguła co `ClampDepth`/`BandSize`),
`rim()` dokłada `band_px`, `end_rear_px`, `end_front_px` (mierzone tą samą metodą na transponowanych tablicach);
`cars.py --dump-spec` zapisuje je w `rim` speca. `_smooth_depths` liczy po przycięciu.

**Wynik.** Model z pasmem 2-pikselowym na przodzie (B-Type) ma gładki gradient atrapy zamiast wysokiej kratki z 16
wierszy; van 68 i ciągnik 63 (pasmo 21/24) zachowują bogatszy przód. Boki: pasmo 13–15 px u aut i vana, 6–8 px u
małych (44, 57). Weryfikacja: zrzuty z gry bez okna (`TESTCAR/TESTSKIN`, `DIST=2.6 ANGLE=2.4 PITCH=-0.40`) dla
50/63/68, `[models3d] 92 models, 126979 triangles, 0 failed`.

### Tura 124 — porządek: układ plików, rejestr zmian upstream, kod 3D w osobnych plikach

`reG2` zostaje bazą (nietkniętą), `reG2-3D` forkiem. Ta tura: (1) wszystkie pliki i skrypty w jedno jasne miejsce
z przenośnymi ścieżkami, (2) jak najwięcej naszego kodu przeniesione z plików upstream do nowych, a każda
pozostała zmiana w pliku upstream oznaczona i wpisana do rejestru, żeby podniesienie wersji bazy było proste.

**Układ (patrz `../README.md` i `docs-3d/HANDOFF-3D.md`).**

- Dokumentacja 3D w `reG2-3D/docs-3d/` (`README-3D.md`, `STATUS-3D.md`, `PLAN-3D.md`, `HANDOFF-3D.md`,
  `UPSTREAM-3D.md`, `upstream/*.diff`) — w katalogu głównym forka zostaje tylko to, co upstream ma u siebie.
- `dumped/` (zrzuty + `cars.json`…) przeniesione do `reG2-3D/dumped/`; odwołania w narzędziach i dokumentacji
  poprawione (`../dumped` → `dumped`). `tools/blender/make_phonebooth.py` nie ma już absolutnej ścieżki
  (liczy `assets/models/obj_0.glb` od swojego położenia).
- Do `_archive/` (obok drzew) poszły: dawny `README.md` i `CONTEXT.md` (stary układ `Native/`+`Research/`), `RNC2/`,
  `atlas-bil.png`, puste `3rd_tools/`, `reG2-3D/assets-backup/` (72 MB starych modeli) i `reG2-3D/tools/.venv-upscale`
  (182 MB venva — `upscale_sprites.py` mówi teraz, że wystarczy dowolny venv z onnxruntime).
- **`tools/build3d.sh`** — cały build Linuksa jedną komendą (`configure` przy pierwszym razie + `reg2` +
  `reg2_assets`), ścieżki liczone z położenia skryptu (`--build-dir`, `--clean`, `--target`). Sprawdzone od zera
  w świeżym katalogu.
- **`tools/upstream_report.py`** — porównuje `../reG2` z forkiem: tabela plików zmodyfikowanych (ile linii, czy
  każdy hunk ma znacznik `reG2-3D`), lista dodanych, „missing from the fork" (nie może być żadnego),
  `--check` (kod 1 przy hunk bez znacznika), `--patches docs-3d/upstream` (jeden `.diff` na plik).

**Kod 3D wyprowadzony z plików upstream (nowe pliki w forku):**

- `port/cmake3d.cmake` — źródła 3D (`frame3d.cpp`, `world3d_bake.cpp`, `debug3d.cpp`, `lights3d.cpp`,
  `maprenderer3d.cpp`, `day_night3d.cpp`, `compat/src/crash_report.cpp` przez `target_sources`), `find_package(ZLIB)`
  i staging assetów (`REG2_DATA_DIR` szuka teraz `GTA2 DATA` także o poziom wyżej). `port/CMakeLists.txt` ma
  **jedną** dodaną linię: `include(cmake3d.cmake)`. Przy okazji: dotychczasowe 3 pliki 3D w dwóch długich listach
  `add_executable` wróciły do tekstu upstream.
- `port/src/lights3d.cpp` — `LightGrid::CollectLightsInArea` + `LightGridCells` (było w `Source/Light.cpp`;
  `Source/Light.cpp` jest teraz **identyczne** z upstream, w `Light.hpp` został tylko guard z deklaracją).
- `port/src/maprenderer3d.cpp` — `MapRenderer::PortBeginLayer` (było w `Source/MapRenderer.cpp`, ten plik też jest
  identyczny z upstream; w `MapRenderer.hpp` tylko deklaracja).
- `port/src/day_night3d.cpp` — `Lighting()`/`LightingAtHour()` (było w `port/src/day_night.cpp`); upstream-owy
  `day_night.cpp` ma teraz tylko źródła liczb: `Hour()`, `AmbientLevel()`, `DaylightAt()` (po 3 linie).
- `port/compat/src/crash_report.cpp/.hpp` — filtr wyjątków Windows (`port_InstallWindowsCrashFilter()`), `main.cpp`
  dostaje include + jedno wywołanie zamiast 26 linii.
- `port/renderer/gl_funcs.hpp` — dodatkowe entry pointy GL zebrane na końcu listy `GTA2GL_FUNCS` w jeden hunk
  (poprzednio 5 rozproszonych wstawek).

**Znaczniki w plikach upstream.** Wszystkie 22 zmodyfikowane pliki mają przy każdym hunku
`reG2-3D (docs-3d/UPSTREAM-3D.md): …`; `upstream_report.py --check` przechodzi (0 nieoznaczonych). Rejestr z
opisem każdej zmiany i procedurą podniesienia upstream: `docs-3d/UPSTREAM-3D.md`, różnice: `docs-3d/upstream/`.

**Weryfikacja.** `tools/build3d.sh` z istniejącym buildem i od zera (świeży `--build-dir`), `[models3d] 92 models,
126 979 triangles, 0 failed`, ukryty przebieg TPP 40 klatek bez błędów, `cars.py --check` po przeniesieniu
`dumped/` liczy IoU jak wcześniej (min 0,881 / średnio 0,934).

### Tura 125 — brakująca ściana „pod sprite'em": szczeliny w elewacji (i narzędzia, żeby je wskazać)

Zgłoszenie: w trybie 3D w ścianie budynku widać prostokątną dziurę („brakuje tekstury pod sprite'em"), przez którą
widać niebo; w widoku 2D tego nie ma, ściany rysują się normalnie; widać to w różnych miejscach.

**Co ustalono (zanim cokolwiek zmieniono).** Nowa kontrola po bake (`REG2_3D_WALLCHECK=<csv>`): dla każdego bloku na
każdym poziomie sprawdza, czy ściana, której mapa daje kafel, jest w siatce pokryta (środek w trójkącie), i liczy
przypadki pokrewne. Wynik na `bil.gmp`:
- `uncovered` z otwartym sąsiadem i blokiem płaskim: **0** — czyli żadna zwykła ściana z kaflem nie ginie;
- `notile` (słowo ściany z kaflem 0): 22 413 — te bake ubiera z sąsiada lub kaflem zapasowym (w logu `rebuilt with a
  neighbour's tile` / `with the map's most common one`);
- **`gap` — 2 918 ścian**: bok bloku, który **ma dach** (masa budynku jest), ale **w słowie nie ma żadnej ściany**,
  a ściana w tej samej płaszczyźnie biegnie dalej po obu stronach (`+1` na styk) i przed bokiem jest powietrze;
- `well` — 3 946 pustych komórek otoczonych ścianami z 2+ stron (granica ruchu/ulicy, nie elewacja).

`gap` to dokładnie obraz z ekranu: **widok 2D nigdy w ten bok nie patrzy (zasłania go dach), więc mapa może go
zostawić pustym — a kamera 3D z ulicy widzi przez niego puste wnętrze budynku i niebo.** Ściana nie „nie ma
tekstury" — nie było jej w siatce. (Przy okazji: budynek jest wydrążony, więc przez dziurę widać dalej niż na ulicę.)

**Poprawka (bake, `port/src/world3d_bake.cpp`).** Domykamy taką ścianę kaflem ściany, która stoi obok w tym samym
rzędzie (ta sama strona sąsiada `±1` wzdłuż płaszczyzny), z jej modami obrotu/lustra. Warunki ciasne, żeby nie
wrócić do „ścian widma": blok ma dach, nie jest komórką jezdni (`mArrows == 0`), przed bokiem jest powietrze
(`!solidAt`), a sąsiad wzdłuż ściany ma na tej samej stronie ścianę **z kaflem** (do rozwiązania). Arch/wejście
zostawione w mapie (tam komórki są powietrzem, bez bloku) nie jest ruszane. Wyłącznik do A/B: `REG2_3D_NOGAP=1`.
Na `bil.gmp`: **2 779 ścian domkniętych** (`wallsGap` w logu `faces rebuilt from the block data: ...`), świat
**357 382 → 360 028 trójkątów** (+7 292 albo 2 ściany × 2 trójkąty, część na stykach z już istniejącymi).

**Narzędzia dodane w tej turze.**
- `REG2_3D_WALLCHECK=<csv>` — jak wyżej (`uncovered` / `notile` / `gap` / `well`, z `level,x,y,side,word,tile,mode,
  slope,lid,neighbour_lid`); to jest pierwsze miejsce, od którego zaczyna się szukanie brakującej ściany.
- `REG2_3D_POOLDUMP=<csv>` — obiekty poziomu z pozycją i sprite'em (`x,y,z,object,sprite_type,sprite_idx,...`) —
  żeby rzecz widzianą na ekranie znaleźć w mapie po sprite, a nie chodzić.

**Czego nie udało się domknąć.** Nie zlokalizowano konkretnego budynku z ekranu (użytkownik: „widzę te artefakty w
różnych miejscach", bez współrzędnych): w mapie jest kilka miejsc z podobną architekturą, a `bil.gmp` ma 2 918
szczelin, więc szukanie „na oko" po zrzutach z kamery (render scenki + teleport sposobem z `REG2_3D_SELFTEST`) nie
dało trafienia. Dlatego poprawka jest **na całą klasę** (`gap`), nie na jedno miejsce. Do sprawdzenia: jeśli po tej
turze dziura gdzieś zostanie, uruchomić z `REG2_3D_WALLCHECK=/tmp/wc.csv` + `REG2_3D_TELEMETRY=/tmp/t.jsonl` w tym
miejscu — wiersz `gap`/`well`/`notile` z okolicy poda poziom i strony.

### Tura 126 — ramka współrzędnych w TPP (do meldowania miejsc ze zrzutów)

Na ekranie 3D, w prawym górnym rogu (pod zegarem i kasą, nad sercami/paskami), rysują się trzy linie:

```
cell 110,153  lvl 2        <- komórka i poziom, w których stoi gracz (czyli to, co idzie do REG2_3D_CAMAT / meldunku)
pos 110.0 153.0 2.4        <- ta sama pozycja z ułamkiem
yaw 115 SE  pitch -17      <- kierunek patrzenia (0 = N = +y, 90 = E = +x, jak na minimapie) i pochylenie kamery
```

- Liczby są te same, co w panelu debuga (`cam`, `yaw`, `pitch` w JSON telemetrii) i w logu `cam: eye … focus …`, więc
  meldunek ze zrzutu wystarcza: `cell 110,153 lvl 2` = `REG2_3D_CAMAT=110,153,2`.
- `cell`/`pos` to **focus** kamery (`PortFrame3D::Focus()`), czyli pozycja gracza — a gdy działa `REG2_3D_CAMAT`, ta
  komórka, na którą kamera patrzy (żeby zrzuty z teleportu też się same opisywały).
- Rysowane bezpośrednio po HUD (przed panelem debuga), prawą krawędzią do 640-pikselowego układu HUD; szerokość
  linii liczy `Frontend::GetMaxTextWidth` z tabeli fontu gry, więc nic nie ucieka za ekran.
- Wyłącznik: `REG2_3D_COORDS=0`. W widoku 2D ramka się nie rysuje (sprawdzone: przebieg bez TPP bez zmian).

Kod: `port/src/debug3d.cpp` (`DrawCoords`, wiersze 16..18 bufora linii, żeby nie kolidowały z panelem) i
`port/src/frame3d.cpp/.hpp` (`Focus()`). Build 284/284, `[models3d] 92 models, 0 failed`, ukryte przebiegi TPP i 2D OK.

**Następny krok (zgłoszone „przeciągnięte tekstury"):** bez lokalizacji — z nową ramką wystarczy zrzut z `cell …`.
Do sprawdzenia w pierwszej kolejności: czy to nie skutek domykania szczelin z tury 125 (`REG2_3D_NOGAP=1` w tym samym
miejscu jako A/B) — tam ściana dostaje kafel sąsiada, więc w rogu elewacji kafel może być rozciągnięty na całą
szerokość.

### Tura 127 — celownik jako sonda ściany (`see …`) i flaga wycinania dla ścian dokładanych przez bake

Zgłoszenie: „dalej są błędy, tym razem znalazłem przeciągnięte tekstury niepotrzebne" + zrzut z ramką
(`cell 170,109 lvl 2`, `pos 171.0 109.8 2.3`, `yaw 123 SE`, `pitch 12`). Zrzut nadal nie daje się powtórzyć 1:1:
ukryte przebiegi z `REG2_3D_SELFTEST` na `171 109.8 2` i tym samym `YAW`/`PITCH` dają tę samą scenę, ale oglądaną
wyraźnie z dalszej kamery (budynek na zrzucie wypełnia ~44% szerokości, w moich przebiegach ~12%), a minimapy w
obu obrazach pokazują różne kwartały — więc zamiast zgadywać z obrazka, doszło narzędzie, które **nazywa** ścianę
pod celownikiem.

**1. `see` w ramce współrzędnych (sonda celownika).**
- `PortWorld3D::PickAt(u, v, PickResult*)` — cicha wersja `REG2_3D_PICK`: promień kamery, najbliższy przechwycony
  trójkąt, punkt, normalna, wskaźnik tekstury, flaga wycinania i **numer kafla z mapy**.
- Trójkąty do picka są teraz trzymane **zawsze** (`CaptureTriangle`), nie tylko przy `REG2_3D_PICK` — inaczej bake
  wykonany przed włączeniem przełącznika zostawiłby sondę pustą.
- Numer kafla: bake rejestruje raz całą tabelę (`Gtx::GetTile` + `TextureCache::GetTexture`, **993 z 1023**
  numerów rozwiązuje się do tekstury) — `RegisterTileNumber`. Dzięki temu sonda mówi `tile 545`, a nie wskaźnikiem.
- Czwarta linia ramki: `see 178,105 lvl 4 -y tile 545 cut` — komórka, poziom, strona (oś normalnej), numer kafla
  i `cut`, gdy kafel jest wycinany (kratownica, latarnia, ogrodzenie). To samo w telemetrii jako
  `"see":{point,normal,tile,cut}`. Rysowane z tym samym prawym wyrównaniem (wiersze 16..19 bufora linii).

**2. Poprawka: ściany dokładane przez bake mają teraz flagę wycinania.**
`CaptureTriangle` z bake (reperacje ścian/pokryw, spody, łatanie szczelin, dziury, paving) dostawało zawsze
`alpha=false`, a przechwycenie z gry ustawia je z flag draw (`FLAG_COLOUR_KEY`/`BLEND_ALPHA`). Ściana dołożona
kaflem kratownicy/ogrodzenia rysowała się więc **w całości** — a przezroczysty fragment sztuki stawał się litym
prostokątem koloru tła (czarny prostokąt przed kratownicą, latarnia na ścianie).
Teraz bake liczy raz na kafel, czy w jego pikselach jest indeks 0 palety (`tileCutOut`, ta sama definicja, której
używa gra) i przekazuje wynik do każdego `CaptureTriangle`. Renderer i tak sprawdza `sTileHasHoles`, więc kafel bez
dziur nie zostanie wycięty.
- Efekt: **145** ścian zbudowanych przez bake ma kafel wycinany (log: `…; 145 of the faces this bake built carry a
  tile the game draws with a cut-out`), batchy wycinanych 2 061 → **2 428**.
- `world: 359 837 trójkątów, 9 328 batchy z 942 kafli`, `tile numbers: 993 of 1023 resolve to a texture`.
- Sprawdzone ukrytymi przebiegami (TPP `171 109.8 2`, yaw 2.15, pitch 0.21): scenka identyczna jak przed zmianą,
  ramka pokazuje `see 178,105 lvl 4 -y tile 545 cut`, telemetria ma `see` z sensownymi liczbami.

**Do czego to służy od teraz:** żeby zlokalizować „czarny prostokąt / przeciągniętą teksturę”, wystarczy wycelować
celownikiem w to miejsce i przeczytać linię `see …` — dostaję wtedy komórkę, poziom, stronę i numer kafla, czyli
konkretny wpis w mapie (`blocks.csv` / `REG2_3D_WALLCHECK` / `REG2_3D_TILEDUMP`), a nie opis obrazka.
Candidates z okolicy (170..182, 101..114) do przejrzenia po takim meldunku: `notile` (słowo `0c00` = ściana bez
kafla) w `178,103` lvl 3–4 i `179,102`/`180,101`, oraz `uncovered` na bloczkach ukośnych `177,103` lvl 4 side 3
i `178,103` lvl 5 side 0.

### Tura 128 — gra w **wil.gmp**, nie w `bil.gmp`; domykanie dziur w elewacji za wycinanymi panelami (latarnie, drabiny)

**1. Zrzuty użytkownika to dystrykt `wil` (`wil.gmp`), nie `bil`.**
Zestawienie minimapy i kamery (to samo `pos 174.0 115.8`, `yaw 47`, `pitch 22`) pokazało, że moje dotychczasowe
przebiegi testowe (rejestr `/tmp/lv3/game` wymuszał `mapname sz:bil.gmp`) oglądały **inny kwartał** tego samego
miasta — stąd „nie do odtworzenia" zrzuty z tur 126–127. Po podmianie rejestru (`mapname sz:wil.gmp`,
`scriptname wil.SCR`, `stylename wil.sty`) scena zgadza się co do budynku, drabiny i billboardów:
`[render3d] world: 301 876 → 302 248 trójkątów`, a sonda celownika zwraca te same liczby co użytkownik
(`see 176,117 lvl 3 x tile 565 cut` vs `-x tile 565 cut`).

Pliki rejestrów per dystrykt: `/tmp/lv3/game_wil`, `/tmp/lv3/game_ste` (+ `game` = bil), uruchomienie
`/tmp/lv3/reg2m.sh <game-dir>`; w `docs-3d` jest to nowy sposób reprodukcji zrzutów. `ste.gmp` = Residential
(„WORMLEY"), `wil.gmp` = dzielnica z estakadami i billboardami.

**2. Co się okazało przy drabinie pożarowej („odstające ponad bryłę").**
Dane mapy: blok `(175,117)` lvl 3 ma **wszystkie cztery ściany kaflem 565** (a lvl 2 — kaflem `0x23d` itd.), a
`(176,117)` **nie ma bloku na poziomach 2, 3 i 5** (tylko pokrywy na 4 i 6). Ściana fasady w tej samej płaszczyźnie
(`x=176`) istnieje dalej na `(176,118)` (kafel 163/170/179). Czyli: w mapie elewacja ma *dziurę* za drabiną, a kafel
drabiny jest **wycinany** (`flat` + paleta z indeksem 0), więc 3D patrzy przez niego w pustkę → **niebo**.
Domykanie szczelin z tury 125 ratowało tylko komórki, które *mają* blok z pokrywą (stąd dziury wypełniły się na
poziomach 4 i 6, a na 3 i 5 zostały).

**3. Poprawka: domykanie płaszczyzn pustych komórek w elewacji + panel wycinany nie zasłania.**
- W bake'u komórka „pusta" (brak bloku albo blok z samymi zerami) dostaje ścianę na tej płaszczyźnie, na której
  ściana stoi u sąsiada **wzdłuż** płaszczyzny, o ile: komórka jest wewnątrz bryły (co najmniej 2 boki zajęte przez
  ściany sąsiadów — kotwica, bez niej reguła stawiała ściany w środku ulic: +33 tys. trójkątów),
  a komórka z przodu nie zasłania płaszczyzny: albo jest pusta, albo jej ściana jest z kafla **wycinanego**
  (`tileCutOut`), albo ma tylko wycinany panel `flat` (drabina, ogrodzenie, znak).
- Ten sam warunek („wycinana ściana z przodu nie zasłania") dostało domykanie szczelin z tury 125.
- Efekt na `wil.gmp`: szczeliny domknięte **1 298 → 4 110**, świat **297 618 → 302 248 trójkątów**,
  a w okolicy zgłoszenia przybyły: `176,117 lvl 3 side 0 tile 163` (ściana za drabiną), `176,117 lvl 2 side 0
  tile 179`, `175,118 lvl 2/3 side 2` — po zmianie drabina stoi na murze, nie na niebie (zrzut `v7_stairs.png`).
- Kontrola: duplikaty ścian (dwa quady na tej samej płaszczyźnie) 515 → 526 tylko; widoki `bil` (171,109.8)
  i `wil` (174,115.8) bez zmian poza okolicą drabiny (diff 1 449 px, wszystko w HUD-zie).

**4. Narzędzia dodane w tej turze.**
- `REG2_3D_TRIDUMP=<csv>` — wszystkie trójkąty bake'u (bbox, normalna, numer kafla, alpha). Diff dwóch bake'ów
  z różnych pozycji kamery: **różnią się tylko nawinięciem** (te same ściany, przeciwna normalna) plus ściany
  *ukryte* (sąsiad z pokrywą) — czyli geometria nie gubi ścian z powodu kamery, co wykluczyło hipotezę
  „bake zależy od kamery → losowe dziury".
- `REG2_3D_TRIDBG` podaje teraz **numer kafla** (`tile N`) obok wskaźnika i flagi `alpha`.

**Do sprawdzenia dalej:** jeśli gdzieś jeszcze zostanie dziura w elewacji — celownik na nią i linia `see …`
(komórka, poziom, strona, kafel) wystarcza; dla `wil.gmp` w okolicy (175..180, 115..120) zostały jeszcze
`uncovered` na bloczkach ukośnych (`177,117` slope b0/ac, `178,118` slope 03) — te nadal nie są przebudowywane
(reguła `wallsOnSloped`), więc jeśli dziura jest na ukośnym narożniku, to jest ten trop.

### Tura 129 — wycofanie wadliwego łatania elewacji + „obiektowe" pokrywy (latarnie) stają na ścianie

**1. Wycofane: domykanie płaszczyzn pustych komórek z tury 128.**
To była moja regresja: w `wil.gmp` przy komórkach `177,134` i `177,135` (pustych na lvl 2–4) powstawały panele
1 komórkę **przed** cofniętą elewacją (`x=177`, gdy prawdziwa ściana stoi na `x=178`) — czyli dokładnie
„pod latarniami tekstury się pierdolą”: pas innego kafla przed elewacją. Reguła „ściana sąsiada wzdłuż płaszczyzny”
nie odróżnia szczeliny w elewacji od **cofnięcia** budynku. Cały pass (reason 7) i warunek „wycinana ściana z przodu
nie zasłania” w domykaniu szczelin (tura 125) usunięte — powrót do stanu z tury 127:
`wil: 297 729 trójkątów, 1 298 szczelin` (było 302 248 / 4 110). Weryfikacja: diff `q_wil` vs `after_rev` pokazuje
znikające panele na fasadzie (`drev.png`), nic innego.

**2. Co naprawdę widać na tym budynku: latarnie malowane kaflem na pokrywie.**
`176,136` lvl 3 ma *tylko* pokrywę z kaflem 736 (`52e0`) — kafel to **wisząca latarnia** (64×64, 79% przezroczysta,
drugi kafel tej klasy to np. 573/737/etc.). W grze 2D taka pokrywa jest rysowana płasko, a rzut izometryczny
sprawia, że obrazek czyta się jak latarnia zwisająca ze ściany. W 3D ten sam quad leżał poziomo na `z=4` i z ulicy
wyglądał jak czarna płyta przyklejona do elewacji (to jest „doczepiona lampa ze sprite'a”).

**3. Poprawka: obiektowe pokrywy stają na ścianie, na której wiszą.**
- `StandUpObjectLids()` (`port/renderer/world3d_capture.hpp` + `world3d.cpp`): trójkąty poziomowe takiej pokrywy są
  zamieniane na pionowy quad w środku komórki, w płaszczyźnie równoległej do ściany (kierunek ściany z rekordu),
  1 komórkę wysoki, góra na wysokości pokrywy, z tymi samymi UV (góra obrazka = v 0.5), ta sama tekstura i ta sama
  flaga wycinania. Pick/sonda dostają tę samą listę (`sPickTris = sCaptured`), więc celownik nie kłamie.
- Bake rozpoznaje je po: pokrywa jest, słów ścian brak, kafel jest wycinany i **przezroczysty w >50%** (czyli
  obrazek obiektu, nie dach/ogrodzenie), a sąsiad ma ścianę skierowaną w tę komórkę (stąd kierunek `dx,dy`).
- `wil`: **1 649 z 2 020** pokryw obiektowych postawionych (reszta nie ma ściany w sąsiedztwie albo gra nie
  wyemitowała ich trójkątów). Wyłącznik: `REG2_3D_FLATLIDS=1` (stary, płaski wygląd).
- Efekt: latarnia na `176,136` wisi teraz na ścianie i czyta się jak latarnia (zrzut `lamps2.png`), a nie jak czarna
  płyta; na innych budynkach te same drobne latarnie na elewacjach też się wyprostowały.
- Kontrola: widoki `wil` (174,115.8) i `bil` (171,109.8) bez nowych artefaktów; świat `wil` 297 729 → 301 035
  trójkątów (+3 306 = 1 649 pokryw × 2 trójkąty − 1 poziomowy).

**Wnioski na przyszłość (do reguł bake'u):** „ściana sąsiada w tej samej płaszczyźnie” **nie** znaczy „brakuje
ściany” — budynek może być cofnięty o komórkę. Zanim taka reguła coś doda, musi odróżnić szczelinę od uskoku;
najpewniejszy sygnał to brak jakiejkolwiek ściany w komórce *przed* (czyli licowy plan elewacji), a nie sąsiedztwo
wzdłuż.

### Tura 130 — kafle-obiekty (latarnie, drabiny, kratki) to dekoracja, nie masa

Zgłoszenie: „brak poprawy, wina są sprite'y, renderuje je niepoprawnie i robi lub kasuje dodatkowe ściany".
Po reprodukcji w `wil.gmp` (`cell 173,138`, latarnia na `176,136`) widać dokładnie to: **wokół komórek z pokrywą
malowaną kaflem-obiektem bake dokładał ściany, a ściany za latarnią wycinał**.

Przyczyna: `solidAt()` w bake'u pytał tylko `pNeighbour->mLid != 0`. Komórka z latarnią (`176,136` lvl 3: tylko
pokrywa `52e0` = kafel 736, 79% przezroczysty) była więc dla bake'u **bryłą**:
- ściana `L` budynku za nią (`177,136`/`177,133` lvl 3, słowo `0e30`, kafel 560) była uznawana za zasłoniętą i nie
  powstawała → **dziura** (to samo raportował `REG2_3D_WALLCHECK`: `uncovered,3,177,136,0,0e30,560`),
- domykanie szczelin (tura 125) traktowało ją jak komórkę z dachem i **dokładało ściany** po bokach
  (`gap,3,176,136,2/3` → `176,136,3,2/3,560,reason 6`).

Poprawka: nowy predykat `tileIsObject(tile)` — kafel wycinany **i przezroczysty w ponad 50%** (obrazek obiektu, nie
dach/ogrodzenie). Wyłączone z „masy":
- `solidAt()` — latarnia nie zasłania ściany; ściana za nią jest budowana (`uncovered` w tym rejonie: znikło),
- warunek domykania szczelin — komórka z samą latarnią nie jest już elewacją do łapania (`gap` rows znikły),
- `sSolidBits` (używane przez widoczność/okluzję) — komórka z latarnią nie jest solidna.

Liczby (`wil.gmp`, widok 173.6/138.6): `faces with a tile the mesh does not cover` **2040 → 996**,
`world: 302 707 trójkątów` (było 301 035), celownik na tej samej ścianie daje `tile 568` (nie 560 z dodanej ściany).
Widok bez zmian architektury: fasada jest teraz gładka (bez prostokątnych wycięć i bez dodatkowych pasów), a latarnie
wiszą na niej jako płaskie, dwustronne czworokąty (ten sam mechanizm `StandUpObjectLids`, bez cullingu z jednej
strony — cień + normalna odwracana w shaderze `gl_FrontFacing`).

Kontrola: `wil` w (174,115.8) — ściana za drabiną pożarową pełna, widać też dodatkowe kratki/drabinki i latarnie
na elewacjach; `bil` w (171,109.8) — bez artefaktów, `world: 364 054` trójkątów; `object lids: 1649/2020` (wil)
i `1484/2135` (bil) postawionych.

Uwaga na przyszłość: `mLid != 0` nie znaczy „ta komórka jest bryłą" — w tej mapie mnóstwo pokryw to obrazki
obiektów. Każda reguła pytająca o „masę" (widoczność ścian, domykanie, okluzja) musi przejść przez `tileIsObject`.

### Tura 131 — kamera 3D nie jest już lustrzana (lewy pas = lewy pas); zamiana sterowania usunięta

Zgłoszenie: „w top-down jestem na lewym pasie, a w 3D na prawym — jakby wszystko było obrócone; może stąd
wcześniejszy problem ze sterowaniem". Tak właśnie było.

**Przyczyna: wektor `right` kamery liczony jak w prawoskrętnym świecie.**
Mapa jest zapisana z `+x` na wschód i `+y` na **południe** (tak rysuje ją własny widok top-down: `+x` w prawo,
`+y` w dół). `BuildCamera` liczyło `right = fwd × worldUp`; przy `fwd = -y` (patrzenie „w górę" mapy) dawało to
`right = -x`, a widok top-down ma wtedy po prawej `+x` — **obraz był odbiciem lustrzanym**. Kamera audytu
top-down miała to już obejściem (`right = (cos,-sin)`, `up = -y`), więc porównanie 2D/3D się zgadzało, a TPP nie.

**Poprawka:** `right = worldUp × fwd`, `up = fwd × right` (dla `fwd = -y`: `right = +x`, `up = +z` — zgodne z
top-down). Skutki uboczne, też poprawione:
- mysz: „w prawo" to teraz **malejący** yaw (`sYaw -= dx * kMouseYaw`, tak samo `sOrbit -= …`), bo w tej
  orientacji dodatni yaw obraca widok w lewo;
- **zamiana sterowania w pojeździe usunięta** (`port_SetSteerInvert`, `port_SteerDik`, `SteerControl` w `pad.cpp`,
  wywołanie w `dinput.cpp`, deklaracje w `port_platform.hpp`, `REG2_3D_STEER_INVERT` z README) — istniała wyłącznie
  po to, by skompensować to lustro („skręcanie jest odwrócone"). `pad.cpp`/`dinput.cpp`/`port_platform.hpp` są
  z powrotem bliżej upstreamu, ledger `docs-3d/upstream/*.diff` przegenerowany (22 pliki),
  `upstream_report.py --check` przechodzi.

**Weryfikacja (ukryte przebiegi, `wil.gmp`, to samo miejsce 174.4/138.2):**
- TPP z `yaw 180` (patrzy „w górę" mapy): różowy budynek po **prawej**, ogrodzenie i ceglany budynek po lewej;
- audyt top-down z tego samego miejsca (`REG2_3D_TOPDOWNDIST=12`): dokładnie ten sam układ stron — zgodne;
  przed zmianą TPP dawało lustrzane odbicie.
- `world: 302 705 trójkątów` — bez zmian w geometrii (zmiana dotyczy tylko kamery).

Do sprawdzenia w grze: jazda autem w 3D (kierownica bez zamiany), mysz w prawo/lewo na piechotę, oraz to, czy
`see …`/minimapa zgadzają się z tym, co widać po bokach ekranu.

### Tura 132 — klawisze ruchu na piechotę w ramce kamery (A = lewo)

Po naprawie lustra (tura 131) pojazd skręca już poprawnie, ale **na piechotę** `A` szło w prawo. Przyczyna to ten
sam obrót rąk w drugim miejscu: `PedControls` (`port/src/twin_stick.cpp`) obraca klawisze ruchu (i drążek pada) w
ramkę kamery:

```
wx = mx * fy - my * fx      // prawo = (fy, -fx)
wy = mx * -fx - my * fy
```

`(fy, -fx)` to był „prawy" wektor **starej, lustrzanej** kamery (`fwd × up`). Teraz kamera ma `right = up × fwd =
(-fy, fx)`, więc prawy klawisz musi iść w `(-fy, fx)`:

```
wx = -mx * fy - my * fx
wy =  mx * fx - my * fy
```

Sprawdzenie rachunku: przy `yaw = 0` (patrzenie w `+y`) prawy klawisz daje `(-1, 0) = -x`, dokładnie tyle, ile
wynosi `right` kamery (`up × fwd = (0,0,1) × (0,1,0) = (-1,0,0)`), a `W` daje `(0, +1)` = `fwd`.
(Ukryty przebieg nie nadaje się tu do pomiaru: `REG2_3D_SELFTEST` co klatkę teleportuje peds do waypointu, więc
ruch nie jest mierzalny; `REG2_3D_STEERTEST` loguje tylko obrót, a w TPP celownik trzyma postać zwróconą w stronę
kamery.) Do sprawdzenia w grze: `A/D` na piechotę, `W/S` wzdłuż widoku, drążek pada w tym samym kierunku.

### Tura 133 — peds: sylwetka, kolory ze sprite'ów, chód; animacje skoku i przeskoku; auta bez odstających części

Zgłoszenie: „biodra/spodnie w pasie za szerokie, ręce za blisko tułowia, kolorystyka 3D pedów bliżej sprite'ów,
poprawić animację chodzenia, dodać animacje skoku i przeskakiwania przez pojazdy; auta bardziej wierne, bez
elementów odstających na boki".

**1. Sylwetka pedsa (`tools/blender/build_ped.py`).**
`loft()` dostał `width`/`depth` per pierścień, więc tułów, miednica, pasek i biodra są teraz cytowane wprost jako
półszerokość (x) i półgłębokość (z) zamiast współczynników „radius × coś":
- **tors**: najszerszy na wysokości klatki **0,050** (było 0,0695 — `0,057 × 1,22`), talia 0,042, u dołu 0,045;
- **miednica (spodnie)**: 0,049 przy stawach biodrowych (było 0,058), 0,046 przy pasku;
- **pasek**: 0,0466 — **był najszerszym elementem ciała** (0,0643), teraz jest tuż nad spodniami;
- **udo**: 0,0248 u góry (było 0,0285 → obrys ud był szerszy niż biodra);
- **bark**: kula przeniesiona na staw i zmniejszona (0,0138), **materiał rękawa `ped_sleeve` dla całej ręki** (przed
  ramię i przedramię to `ped_shirt`/`ped_skin`, a slot `ped_sleeve` — który mapuje kolor rękawa ze sprite'a — nie był
  używany w ogóle).
Efekt: przedramiona i dłonie są widoczne obok tułowia, w pasie ciało się zwęża, a w sylwetce z przodu jest szczelina
między ramieniem a klatką (`modelsheet`: `ped_000` 2116 tri, 7 materiałów).

**2. Kolory pedsów ze sprite'ów (`frame3d.cpp`, `SamplePedColors`).**
Dotychczasowy próbnik czytał **pasy wierszy z klatki, którą gra rysuje w tej chwili**. A sztuka pedów jest
**obracana z postacią** (osiem kierunków × osiem klatek), więc pas u góry był raz głową, raz nogami: na 512 sprite'ach
**177 pedsów dostawało zieloną skórę** (dłoń w pasie „twarzy"), **154 niebieskie włosy** (cień zamiast włosów),
u **252** „koszula" była prawie czarna, a u 172 brakowało butów. Poprawka:
- kolory są próbkowane z **ramki 0 tego samego wariantu** (`GetSpriteTexture(ped_3, 0, ped_remaps_4, remap)`) — ta
  sama postać, ten sam obrót, ubranie siedzi w palecie; rozmiar nadal z klatki, którą gra rysuje;
- każdy element czyta **rodzinę kolorów** (`SamplePedFamily`): najliczniejsza grupa barwy (chroma w 5×5×5 kubełkach,
  żeby cienie i światło jednej tkaniny trafiły do jednej rodziny) i **najjaśniejszy jej odcień** — ciemne boki
  dorysowuje potem cieniowanie modelu;
- skóra: predykat `IsSkinColour` (r>g>b z proporcjami) zamiast „najcieplejszy piksel", a pasy ubrań pomijają piksele
  skóry (wisząca dłoń nie robi z rękawa cielistego);
- fallbacki: brak spodni → koszula, brak butów → spodnie, brak rękawa → koszula, brak włosów → buty;
- w shaderze `uSelfLit` (0,62 dla pedsów): `lit = mix(Shade(...), albedo·(0,80 + 0,30·n.z), 0,62)` — paleta sprite'a
  jest już oświetlona z góry, więc ciało trzyma swój kolor o każdej porze doby, a boki nadal cieniują.
Kontrola (`game_wil`/`game_ste`/`game`): `ped look` loguje np. `shirt 0.72 0.28 0.00` (pomarańczowe ogrodniczki),
`0.25 0.34 0.56` (niebieski), `0.18 0.56 0.20` (zielony), włosy zawsze `0.25 0.16 0.01` — zero zielonej skóry
i niebieskich włosów. Podgląd: `REG2_3D_TESTMODEL=86 REG2_3D_TESTPED=<remap>` (nowy przełącznik).

**3. Chód: trzy błędy w znakach (`models3d_draw.cpp JointAnim`).**
Przy okazji pisania podglądu póz (`tools/pedpose.py`, poniżej) wyszło, że cykl chodu był **anatomicznie odwrócony**:
- **kolano** i **łokieć** skręcały się w drugą stronę (`+knee` / `−elbow` przy kości wiszącej wzdłuż −Y) — na podglądzie
  noga prostowała się do przodu, a ręka wyginała do tyłu; teraz `−knee`, `+elbow`;
- **ręka szła w fazie z własną nogą** (`armPhase = leg + π`, a potem jeszcze minus przed nawinięciem — dwa minusy się
  znosiły); teraz `armSwing = 0,40·amp·(−sin(leg))` bez dodatkowego minusa;
- **roll „rąk od tułowia" był w drugą stronę**: dla lewej ręki dodatni roll odsuwa dłoń na zewnątrz (sprawdzone
  liczbowo: `x` dłoni 0,062 → 0,0727 przy +0,085), a kod dawał −0,085, czyli **wciskał obie ręce w tors o ~1,1 cm** —
  to była połowa zgłoszenia „ręce za blisko tułowia".
Dodatkowo: pięta podnosi się przy kontakcie (0,20·sin(leg−0,35)), palce rolują się przy wybiciu (0,34·sin(leg−2,95)),
kolano ma drugi, mniejszy zgięcie w fazie podparcia (0,17·sin(leg+0,62)) i większe w wymachu (0,92·sin(leg+1,42)).

**4. Skok i przeskok przez pojazd (`JumpAnim`).**
Gra ma własny skok: `Char::DoJump()` ustawia `Char_B4_state::Jumping_15` + `Char_Anim_state::Jumping_5` i odgrywa pięć
klatek (`mAnimationFrame`), a `Char::mJumpOverTimer` otwiera **bonusowy skok przez pojazd** (gracz wbiega w auto).
`AddPed(..., jump, vault)`: `jump` = `(mAnimationFrame+1)/6` (0..1), `vault` = `mJumpOverTimer > 0`. Poza jest
osobną funkcją (nie mieszaniem z chodem) i **wchodzi/wychodzi przez `sin(π·t)`**, więc pierwsza i ostatnia klatka
skoku to znowu stojące ciało: nogi podciągnięte (udo 0,95, kolano 0,95), stopy wyciągnięte, ręce ugięte do przodu
(0,60), tułów pochylony (~0,3 rad łącznie). W przeskoku nogi idą **w bok** (roll −0,30/−0,12), ciało bardziej
pochylone (0,20 + 0,18), ręka prowadząca wyciągnięta na maskę (1,15, łokieć prawie prosty), druga w bok na równowagę.
Weryfikacja: `REG2_3D_TESTJUMP=<0..1>` (+ `REG2_3D_TESTVAULT=1`) w grze i `tools/pedpose.py … jump|vault`.

**5. Auta: nic nie odstaje na boki (`tools/blender/build_car.py`).**
Pomiar „co jest szersze niż karoseria" po wszystkich 83 autach: **62 z 83** miały elementy poza lakierem. Źródła:
- **lusterka**: `box` na `station_half_width + 0,010` ze szerokością 0,020 → **+2 cm** na każdą stronę (najszerszy
  element auta, „skrzydła" w widokach z boku); teraz na burcie kabiny (0,010 × 0,011);
- **kabina**: półszerokość 0,95 szerokości nadwozia — kabina była niemal równa bryle („płyta na płycie"); teraz
  **0,86**, a dach 0,74 (`cabin_top_scale`);
- **reflektory**: `box` na krawędzi `end_half_front·0,80` przy wysokości linii pasa, czyli **na zaokrąglonym
  narożniku** (widać było światła wiszące obok auta); teraz `lamp_y = belt − 0,38·(belt−base)` (na burcie), a `cx`
  i `w` są ograniczone tak, że koniec lampy zostaje w obrysie;
- **podwozie**: `width·0,90` (do +2,5 cm poza lakier) → 1,76·max(station) (w obrysie);
- **listwa chromowa**: cięta na najszerszy station i puszczona przez całą długość; teraz tylko środkowe 52 %
  długości i szerokość z **najwęższego** station środka;
- **klamki**: na `station_half + 0,004` (+0,9 cm) → na burcie (×0,94), mniejsze;
- **koła**: `plan_half − 0,45·tyre` (zewnętrzna ściana **poza** obrysem o 5 % opony) → `min(half/TUB_NARROW,
  half + 0,10·tyre)`, a szerokość liczona **interpolowaną** szerokością w z=osie (najbliższy station bywa szerszy);
- **talie przy kołach** (`station_half_width` × 0,94 przy osiach): usunięte — łuki i tak wycinają boczne ściany, a
  zwężenie zostawiało oponę sterczącą z wgniecionego boku.
Wynik: **5 z 83** aut ma cokolwiek poza lakierem (czołg: gąsienice +3 cm, cysterna: zbiornik, 63/64: rura wydechowa),
a IoU planu wróciło do **0,812 min / 0,927 średnio** (było 0,810 / 0,928).

**6. Narzędzie: `tools/pedpose.py`.**
`modelsheet.py` rysuje .glb w pozie spoczynkowej — dla auta wystarcza, dla animowanego ciała nie. `pedpose.py`
skóruje model tą samą matematyką stawów, co `models3d_draw.cpp` (`JointAnim`/`JumpAnim` + `BuildBones`) i rasteryzuje
wynik renderem modelsheetu: pasek klatek chodu, skoku albo przeskoku, bez budowania gry i bez okna.
To on pokazał odwrócone kolana/łokcie (tura 133.3).

**Do sprawdzenia w grze:** chód pedsów z bliska (kolana, łokcie, ręce obok tułowia), skok gracza (SPACJA/„skocz")
i przeskok przez maskę auta, kolory pedsów w dzień i w nocy (self-lit), auta z boku (lusterka, koła, lampy).
**Zostaje:** „bardziej wierne wizualnie" auta to nadal przede wszystkim **rzut sprite'a na wierzch modelu**
(`PlanUv`/`uRimTex`) — sama geometria jest już zgodna z planem (IoU 0,93), a to, co w grze widać na karoserii,
to sprite rozciągnięty na dach i boki; dalsza wierność to praca nad tym rzutem (pasma krawędzi, kabina), nie nad
siatką. Włosy pedów o tej samej barwie co ubranie zdarzają się w 3 z 54 wariantów (na sprite'ach mają ten sam
odcień) — do przyjęcia.

### Tura 134 — auta: tekstura ze sprite'a bez rozciągania i bez rozmycia (całość w rendererze, w pamięci)

Zgłoszenie: „skup się na lepszym nakładaniu tekstur — obecnie są strasznie rozciągnięte i przez to bardzo rozmazane;
to ma być robione na shaderach/renderowaniu, w pamięci gry, bez modyfikowania plików sprite'ów". Plus pytanie, czy
NPC (kolory, pozycja, kierunek, ruch) są zsynchronizowane z pedem w top-down.

**1. Skąd brało się rozmycie: czterokrotny Catmull-Rom + liniowe filtrowanie.**
`SpriteTexture` (`models3d_draw.cpp`) skaluje sprite w pamięci **4× filtrem Catmull-Roma**, wrzuca to jako teksturę i
próbkuje `GL_LINEAR` w obu kierunkach. Sztuka gry jest rysowana w gęstości kafelków mapy (**64 px na komórkę** — auto
0 to 62×64 px na 0,5×1,0 komórki), a na ekranie w TPP bywa powiększona ~5×, więc pięć razy powiększony rozmyty piksel
to smuga. Ściany obok są filtrowane **`GL_NEAREST` przy powiększaniu** (`world3d.cpp`: `MAG_FILTER = NEAREST`,
`MIN_FILTER = LINEAR_MIPMAP_LINEAR`) — i to jest ten sam wygląd, którego brakowało autom.
- Sprite'y (plan, pasmo krawędzi, pasmo końców) idą teraz do GL **w swojej własnej rozdzielczości**, z mipmapami
  (`glGenerateMipmap`) i **`MAG_FILTER = GL_NEAREST`**, `MIN_FILTER = LINEAR_MIPMAP_LINEAR`. `UpscaleSprite`,
  `CatmullRomWeights` i `mTexel`/`uPlanTexel` (przyciemnianie maską unsharp) usunięte — maska istniała tylko po to, by
  odkręcić rozmycie upscalu, a na ostrych pikselach robiła tylko halo. Efekt: piksel auta = blok tej samej wielkości,
  co piksel ściany obok (`car_after2.png` vs `v_before30.png`).

**2. Skąd brało się rozciąganie: pasmo 2–6 texeli na całą wysokość burty.**
Shader mapował `t` (0 = próg, 1 = dach) na **całe** zmierzone pasmo krawędzi: 6 kolumn sprite'a rozciąganych na burtę
wysoką 0,34 komórki, czyli ~20 texeli — boczne kolumny robiły się pionowymi smugami, a przód (pasmo 2 rzędy)
„kodem kreskowym". Teraz `PlanRimUv` liczy, ile texeli świata ma pasmo (`pasmo × texel`, gdzie `texel` to
`rozmiar planu × 1 texel / prostokąt sprite'a`) i **kładzie je w prawdziwej skali od progu w górę**, a resztę burty
zostawia na ostatniej kolumnie pasma (tam, gdzie kończy się bok, a zaczyna górna powierzchnia — czyli kolor
karoserii, który i tak zmienia się wzdłuż auta). Pasmo nie jest już rozciągane 3–7×.

**3. Skąd brało się „płaskie” okno: ściana vs szyba.**
`PlanRimUv` decydował o pasmie po **normalnej** (`q.y > 0.7` → plan). Szyba czołowa jest nachylona ~50°, więc
normalna ma `q.y ≈ 0.5` → wpadała w **pasmo przodu** i okno dostawało piksele zderzaka rozciągnięte na szybę.
Teraz decyduje **odległość od krawędzi sylwetki w texelach** (`insideX`/`insideZ`): ściana jest pasmem tylko wtedy,
gdy leży w ostatnim pasmie texeli przy obrysie; wszystko głębiej w sylwetce (maska, dach, szyba, błotnik) czyta
**plan** — a tam sprite sam narysował szybę.
Dodatkowo szkło: `uGlass` mieszało 55 % ciemnego tinta i dokładało fresnel ×0,62 — przy płaskiej szybie `ndv` jest
małe, więc **cała szyba** wpadała w jasny koniec fresnela i robiła się szarą płytą (sztuka nie ma tam szarości).
Teraz tint 30 %, fresnel ×0,12, a `spec` szkła/lamp 0,55 → 0,18 (`shininess` 180 → 96): szyba czyta się jak szyba
ze sprite'a (`v8_pair.png`).

**4. Pytanie o NPC — tak, wszystko idzie z tego samego sprite'a (i to nie jest kopiowane, tylko czytane).**
`HideSprite` (`frame3d.cpp`) rejestruje model pieszego z **dokładnie tych liczb, które ma sprite gry**:
- **pozycja**: `ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p)` — te same, co w top-down (ten sam `SpriteZ`),
- **kierunek**: `ToF(p->mRotation.rValue) * kAng16ToRadians`; model ma przód w −Z, shader obraca go tak, że przód
  wskazuje `(sin, cos)` kąta — a to jest konwencja samej gry (`Ang16::sine/cosine` w `SetFromPolar`, `ShotLead`),
- **ruch**: `PedGait` (kluczowany wskaźnikiem sprite'a) liczy fazę z **przebytej drogi** (7,5 rad/komórkę) i amplitudę
  z prędkości, więc stojący stoi, idący macha nogami — w rytmie własnego ruchu, nie zegara,
- **kolory**: 6 kolorów z **własnego wariantu** pieszego (`ped_remaps_4`, remap; ramka 0), patrz tura 133,
- **skala**: z `mpVisualShape->mHeight` sprite'a (pieszy niższy/wyższy = inna wysokość).
Weryfikacja: `REG2_3D_PEDSYNC=1` wypisuje te same liczbę przy każdym rysowaniu pieszego
(`sprite 0x… at 165.50 136.20 z 2.00, facing 0.0 deg (0.00 1.00) … gait phase 0.00 swing 0.00`); ten sam ped
w dwóch kolejnych klatkach = ta sama pozycja i kąt, a idący ma fazę rosnącą. *Nie* jest zsynchronizowana jedynie
**klatka animacji sprite'a** (2D gra swoje 8 klatek) — w 3D animację robi cykl chodu, więc ped „idzie” w tym samym
miejscu i kierunku, ale nie w tej samej klatce rysunku.

**Do sprawdzenia w grze:** auta z bliska i z dystansu (ostre piksele, szyby ciemne), brak smug na bokach i przodzie,
czy przy powiększeniu nie ma migotania (mipmapy), oraz czy piesi chodzą „zgodnie” z top-down (pozycja/kierunek).
**Zostaje:** pasmo krawędzi nadal ma tylko tyle informacji, ile narysował artysta (2–12 px boku auta) — dalsza
wierność to praca nad samym pomiarem pasma (`BandSize` bierze medianę: auto 0 ma w narzędziu 12 px, w grze 6) i nad
tym, że sprite auta jest rzutem z góry, więc boków w nim fizycznie nie ma.

### Tura 135 — koła i błotniki aut, włosy pedów, chód/bieg z bronią, kamera jak w GTA SA, płynne pojawianie się modeli

Zgłoszenie: (1) auta mają stać **na kołach**, a podwozie nad ziemią, koła i błotniki do poprawy; (2) u pedów z tyłu
głowy zamiast włosów była „półokrągła plama skóry”; (3) animacje chodzenia/biegania **z bronią**; (4) kamera jak
w GTA San Andreas (stojąc — obrót wokół postaci, w ruchu — sama wraca za plecy); (5) postacie i auta mają mieć
„swój zasięg rysowania” i **płynnie pojawiać się i znikać** z odległością.

**1. Auta: podwozie nad ziemią, ciężar na kołach, okrągłe nadkola** (`tools/blender/build_car.py`, 83 auta).
- `BASE_CLEARANCE` 0,025 → **0,048**: próg/błotnik siedzi o dwa piksele wyżej, a `underbody` (belka pod silnikiem)
  dostał podniesione dno (`base*0.46` przy `base*0.78`) — wcześniej zderzak i wanna dotykały ziemi, a opony nie.
- koło: promień `0.085·length` → **`0.062·length`** (limit od szerokości `0.13·width`, min 0,040) — dotąd koło było
  większe niż nadkole i wychodziło **spod** auta. Zmierzone: lakier/klamek/rap dolny y = 0,048, podwozie 0,026,
  opona sięga y = 0 — auto stoi dokładnie na gumie.
- **nadkole jest teraz wycięciem kołowym**, nie prostokątem: `loft` wycina pierścień testem `(z−az)²+(y−ay)² < ar²`
  (`ARCH_RADIUS` 1,15 → 1,35), a wanna trójbryłowa i jedna bryła dostają `dense_z(sub=2)` (29 stacji szerokości)
  i dodatkowe poziomy na 0,34/0,52/0,72 wysokości progu, żeby łuk miał okrągłą krawędź zamiast kanciastej.
- Weryfikacja: `modelsheet` (widoki 8 stron) i **IoU planu bez zmian**: min 0,811 / średnio 0,927.

**2. Włosy pedów jako „kaptur” zamiast plamy** (`tools/blender/build_ped.py`).
Stara wersja miała czapkę tylko na czubku czaszki, pudło z tyłu i bokobrody — pudło i czapka **walczyły o głębię**
z głową (z-fighting), a z tyłu zostawała naga, półokrągła część skóry. Nowa funkcja `hood(rings, material, bone,
t0, t1, sides)` to łuk loftowany wzdłuż profilu głowy (`0.79, 0.97, 1.05, 1.03, 0.92, 0.68, 0.34` × `skull_r`)
od karku przez czubek, z zamknięciem na czubku, otwarta z przodu (kąt 0 ± 50°) — włosy są jedną powierzchnią
leżącą **na** głowie, od karku po czoło. Trzy modele pedów przebudowane (ped_000/158/316.glb, 1268 trójkątów),
widok z tyłu/boku/przodu czysty.

**3. Bieg i broń w cyklu wiosłowania** (`port/renderer/models3d_draw.cpp`: `JointAnim`/`BuildBones`).
- `Instance` dostał `mWeapon` i `mAttack`; `AddPed(..., weapon, attack)` (`frame3d.cpp` czyta
  `pPed->mSelectedWeapon->GetWeaponType()`: 2 = dwuręczna (SMG, strzelba, rakieta, miotacz, dual), 1 = pistolet,
  0 = bez broni; `attack = pPed->mBf21C.bAttacking`).
- **bieg** to ta sama faza chodu, tylko z większym krokiem: `run` = amplituda z 0,45 na 0,95 → do 1; większy
  wykrok, mocniejsze zgięcie kolana, łokcie ugięte, tułów pochylony o 0,22 rad.
- **broń**: zamach ręki trzymającej broni ×(1−0,8) (ręka nie wiosłuje), prawe ramię opuszczone z lekkim wyprostem
  w przód (0,22 + 0,15·atak), łokieć **ugięty** 0,80 (0,30 więcej przy strzale); bronią dwuręczną lewe ramię
  przechodzi przed tułów (roll −0,30) z łokciem 0,30 + 0,75 i lekkim wyprostem — dłoń podtrzymuje broń.
  Skręty tułowia są mniejsze w czasie biegu z bronią.
- Podgląd bez okna: `REG2_3D_TESTMODEL=<ped> REG2_3D_TESTWALK=<faza> REG2_3D_TESTWEAPON=<0|1|2> REG2_3D_TESTATTACK=1`.
  Pierwsza wersja miała ramię 0,55 + 0,55·atak — ręka szła **nad głowę** (`pose_weapon.png`); po obniżeniu
  do 0,22 ręka jest przy boku, a łokieć trzyma ją na wysokości pasa.

**4. Kamera jak w GTA SA: obrót wokół postaci + powrót za plecy** (`port/src/frame3d.cpp`, `port/src/twin_stick.cpp`).
Problem: w TPP celownik jest na środku ekranu, więc `Aim` **każda klatkę** obracał ciało do kierunku widoku — mysz
kręciła widokiem i postacią naraz, nie dało się obejść postaci z przodu. Teraz:
- `twin_stick.cpp`: `sAimHeld = pPlayer->mNowAttackPressed` (ustawiane w `PedControls` przez `Aim`), a gałąź TPP
  w `Aim` **wychodzi wcześniej**, gdy `!sAimHeld && !ax && !ay` — stojąc bez ataku ciało trzyma swoje `mRotation`,
  a widok krąży wokół niego.
- `frame3d.cpp`: na nogach (gałąź `else` bloku pościgu) `sOrbit` zostaje 0, a gdy gracz **idzie** (> 0,06
  prędkości, krok < 1,5 komórki — ignoruje teleporty, wymaga `!topDown3D`, `PortSettings::FollowCamera()`)
  `sYaw` jest dociągany do `pPed->GetSprite()->mRotation` z szybkością `0,020 + 0,075·speed` (max 0,06 rad/klatkę).
  Efekt: stoisz — mysz ogląda postać z każdej strony; ruszysz — kamera sama wchodzi za plecy (z opóźnieniem,
  więc nie ma szarpania).

**5. Płynne pojawianie się i zanikanie z odległością** (`port/renderer/models3d_draw.cpp`).
Gra rysuje sprite pieszego/auta tylko w swoim zasięgu i w 3D model **wskakiwał i znikał w jednej klatce**.
Nowy uniform `uFade` (`oColour.a = uFade` w shaderze modelu; shader billboardów zostaje na 1,0) liczony per
instancja z `FadeAt(dist)` do `PortPass3D::GetCamera().mEye`: **1 do 9,0 komórki, smoothstep do 0 na 10,6**
(krawędź zmierzona `REG2_3D_FADEDBG=1`: instancje w scenie stoją 0,8–10,3 komórki od oka; `REG2_3D_FADEDIST`
zmienia szerokość pasma). Rysowanie instancji idzie wtedy z `glEnable(GL_BLEND)` +
`glBlendFuncSeparate(SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ONE, ONE_MINUS_SRC_ALPHA)`, a **pass cienia zostaje bez
przezroczystości** (cień nie znika razem z modelem).

**Sprawdzone w grze:** przebieg `wil`/`ste`/`bil` bez błędu (302 705 / 346 625 / 364 015 trójkątów świata — bez
zmian), zrzut `wil` identyczny w scenie 3D; auto 30 w silniku stoi na kołach z okrągłym nadkolem; ped na dystansie
8 komórek widoczny, 10+ już przezroczysty; `upstream_report.py --check` — 22 pliki upstream, wszystkie oznaczone
(dopisany znacznik nad `sAimHeld` w `twin_stick.cpp`), 22 patche w `docs-3d/upstream`.

**Zostaje:** przysiad/pochylenie przy strzale dla broni długiej, osobna animacja obrotu w miejscu (teraz postać
„ślizga się” wracając do kierunku widoku), pasmo zanikania zależne od gęstości sceny (stała 10,6 komórki to
najdalsza instancja, jaką gra oddaje — w gęstym ruchu może być bliżej).

### Tura 136 — anatomia aut i poprawka dachu (taxi), drzwi animowane, model zniszczeń, gładź burt, fryzury i pochylenie w biegu, wspólny shader

Zgłoszenie: (1) „taxi ma pół dachu na poziomej masce" — przeanalizować budowę wszystkich typów aut i ich wygląd,
zrobić przegląd grafik i analizy porównawcze (szyby, maska, bagażnik, dach) i **wewnętrzną specyfikację**;
(2) modele nadal nie mają modelu zniszczeń, dodać **animowane drzwi**; (3) tekstury nakładają się dobrze, ale
rozciąganie na boki wygląda kiepsko; (4) NPC: więcej fryzur, przy biegu postać ma się pochylać do przodu;
(5) **jeden wspólny shader dla obu trybów** (dynamiczne światło, cieniowanie, woda, ambiens, specular), najlepiej
osobny plik, bez wchodzenia w oryginalne pliki portu.

**1. Skąd „pół dachu na masce" (taksówka 56).**
`spritescan._measured_windows` szuka dachu jako najdłuższego jasnego ciągu wzdłuż środka sztuki. Taksówka ma
**szyld na dachu** (ciemne pudło na środku), więc jasny ciąg pęka na dwa: 36–47 i 70–103. Algorytm brał dłuższy
(70–103) i stawiał kabinę w tylnej połowie: maska 55 % długości, kabina 45–84 %, dach 55–84 %. Tabela gry dla tej
samej sztuki mówi: szyby boczne 25–81 %.
- `spritescan._reconcile_cabin` (nowe): **tabela gry stawia kraniec kabiny** (`front_window`/`rear_window` — te same
  offsety, po których gra tłucze szyby), **sztuka doprecyzowuje szyby**, jeśli jej pasmo trafia w ten kraniec
  (tolerancja 3 % długości). Dach = między szybami; jeśli wyjdzie krótszy niż 35 % kabiny, proporcje bierze się
  z tabeli. `canopy` (kabriolet) zostaje tylko wtedy, gdy pokrywa ≥ 60 % kabiny z tabeli.
- pasma dosadzone z tabeli są oznaczone (`synthetic` w `cabin`, `glass.windscreen_measured` /
  `glass.rear_window_measured` w specu) — to pozycja, nie dowód szkła, dlatego `build_onebox` bierze tylne szkło
  z `rear_window_measured` (van nie dostaje tylnej szyby od tabeli).
- wynik dla 56: `nose 0–25 %`, `windscreen 25–28 %`, `roof 28–82 %`, `rear_window 82–85 %`, `tail 85–100 %` —
  szyld siedzi na środku dachu, maska = 25 % (było 55 %). Tak samo naprawione: Taxi Xpress 51 (dach 30–80 %),
  B-Type 50, Wreck 5 77, Wreck 2 74, Miara 37, Furore 83, limuzyny, vany.

**2. Specyfikacja wewnętrzna: `docs-3d/CARS-3D.md` + `tools/car_anatomy.py`.**
Narzędzie mierzy dla każdego z 83 aut pięć sekcji (`nose`, `windscreen`, `roof`, `rear_window`, `tail`) jako ułamek
długości + wiersze sztuki, porównuje z tabelą gry (`front_window`..`rear_window`), zapisuje JSON
(`assets/specs/cars/car_anatomy.json`) i **generuje dokument** z: metodą, tabelą median na typ pojazdu, tabelą
profilu bocznego (`vehicle_profiles.py`), tabelą każdego auta i listą miejsc, gdzie sztuka nie wystarczyła
(66 z 83 aut ma co najmniej jedną szybę z tabeli — bo szyby z góry to 2–8 wierszy i bywają zasłonięte rysunkiem).
Stan: 83 auta, wszystkie z pełną anatomią (11 wcześniej „plain" — bez pasm — dostało kabinę z tabeli).

**3. Animowane drzwi.**
Gra ma własny stan drzwi: `Car::mDoors[4]` (`Car_Door::mState`: `opening_2/open_1/closing_3/closed_6` i
`mAnimationFrame` 0..4), animowany przy wsiadaniu/wysiadaniu. 3D czyta go (nie zapisuje).
- `frame3d.cpp` → `AddCar(..., const float* pDoors)`; `DumpCarInfo` dopisuje `door_px` (offsety `door_info` rx, ry
  z tabeli aut — te same, po których gra stawia pieszego przy drzwiach).
- `build_car.py`: `add_doors()` stawia na burcie **panel** (materiał `car_paint_door_0..3`, po jednym na drzwi) i
  **ciemny otwór** (`car_trim`) za nim; geometria idzie za szerokością burty na obu końcach (`flank_panel`), bo
  burtа auta nie jest płaszczyzną. Drzwi stoją tam, gdzie `door_px` (4-drzwiowy sedan: 2 pary; van: 4; trzecie
  drzwi z tabeli poza sylwetką są pomijane).
- renderer: `GpuMesh.mDoor` (numer drzwi z nazwy materiału), `mDoorHinge`/`mDoorSide` z bounding boxu mesha (zawias
  w przedniej krawędzi, na stronie auta), shader obraca panel o `uDoorAngle = otwarcie × strona × 1,3 rad` wokół osi
  pionowej, a `vPaintLocal` (pozycja **przed** obrotem) trzyma projekcję sprite'a, więc drzwi mają te same piksele co
  bok, który zasłaniają.
- podgląd: `REG2_3D_TESTCAR=56 REG2_3D_TESTDOORS=1`.

**4. Model zniszczeń.**
Był (wgnioty z `uDent`, pęknięte szyby, zdarte lampy, sadza) — wzmocniony i bardziej czytelny:
- wgniecenie 0,055 → **0,075**, fałda 0,010 → 0,014;
- **zmiażdżony koniec**: róg/końce z `uDent` (front-right/left, rear-right/left z `mDamagedAreas`) skracają karoserię
  w stronę uderzenia (`local.z ± 0,065`), poszerzają ją (`local.x × 1+0,055`) i obniżają (`0,02`) — nos po czołówce
  jest krótszy i szerszy, jak wgnieciony;
- rysy w lakierze rzadsze i cięte na kawałki (`step 0.86/0.70`, dodatkowa przerwa `gap`) — zamiast „kodu
  kreskowego" przez całe auto.

**5. Burty: koniec rozciągania pasma.**
Ponad pasmem krawędzi (to, co sprite narysował jako bok auta) burta nie ma żadnej sztuki — wcześniej szła tam
ostatnia kolumna pasma i to dawało pionowe smugi. Teraz `PlanRimUv` zwraca czwartą składową (`above`: 0 w paśmie,
1 na linii dachu), a fragment **uśrednia pasmo w poprzek** (7 próbek ±3 texeli wzdłuż wiersza/kolumny) i miesza do
tej średniej `smoothstep(0.03, 0.55, above)` — bok czyta się jako panel pod światłem, z pikselami pasma przy progu
i na końcach tam, gdzie art je naprawdę narysował.

**6. NPC: fryzury i pochylenie w biegu.**
- `build_ped.py`: trzy fryzury w jednym modelu, każda własnym materiałem (`ped_hair_0` krótka, `ped_hair_1` pełna,
  `ped_hair_2` czapka z daszkiem). Kolor dalej z palety sprite'a pieszego (`PedSlot` łapie „ped_hair"). Renderer
  rysuje tylko wybraną (`Instance.mHair`), pieszy dostaje fryzurę z hasha adresu sprite'a — losowo na ulicy, stała
  dla jednego pieszego, bez dokładania stanu grze. Podgląd: `REG2_3D_TESTHAIR=0|1|2`.
- bieg: do istniejącego pochylenia klatki (0,22 rad) doszły miednica (0,05) i kręgosłup (0,09) — łącznie ok. 19°
  nad nogami, czyli sylwetka biegacza z boku.

**7. Jeden wspólny shader: `port/renderer/scene_shader.hpp/.cpp` (nowy plik).**
Rdzeń GLSL obu trybów: `SceneLightContribution` (spadek, sufit, promień + blask), `SceneAmbient`,
`SceneSpecular`, `SceneWater`, `SceneFog`. Wstrzykiwany znacznikiem `SCENE_CORE` (`PortScene::WithCore`).
- `shader_common.cpp` (`kLightingGlsl`, świat 3D + modele) woła te funkcje; deklaracje `uEye/uSunDir/uSunColour/
  uAmbientLight/uSkyColour/uFogDensity` przeniesione do rdzenia;
- `world3d.cpp`: woda = `SceneWater`;
- `gl_renderer.cpp` (widok z góry, plik upstream): **3 zmiany**, wszystkie oznaczone
  `// reG2-3D (docs-3d/UPSTREAM-3D.md)` — `#include "scene_shader.hpp"`, podmiana `SCENE_CORE` w `CompileProgram`
  i `LightSum` wołający `SceneLightContribution` na lampie z siatki. Siatka (bindowanie po komórkach) zostaje.

**Sprawdzone:** 83 auta przebudowane (`tools/build_models.py --only car`), kontakty `modelsheet` (taxi: kabina
z dachem na środku), w grze drzwi taxi zamknięte/otwarte (`door0/door1`), zniszczenia 0.8 + zbite lampy (`dmg2`),
bok auta po wygładzeniu (`side_after`), fryzury (`hair`), 3D w `wil/ste/bil` bez zmian (302 705 / 346 625 /
364 015 tri), gra z góry rysuje się poprawnie po wspólnym shaderze (`top_after.png`),
`upstream_report.py --check` zielone (22 pliki, 22 patche odświeżone), `reg2_assets` zsynchronizowane.

**Zostaje:** drzwi mają ciemny otwór zamiast wnętrza kabiny (brak foteli i podsufitki — patrząc w otwarte drzwi
widać ciemną płytę); zniszczenia nie zmieniają sylwetki na tyle, żeby oderwać zderzak czy maskę; fryzura z hasha
adresu zmienia się, gdy gra przydzieli pieszemu inny sprite; `SceneWater` jest w rdzeniu, ale widok z góry go nie
woła (wierność oryginałowi).

### Tura 137 — szyby w drzwiach, ekrany kabiny na wierszach z sprite'a, projekcja planu dla skosów

Zgłoszenie: „elementy modelu karoserii nie są zgodne z teksturą sprite, drzwi też powinny mieć okna".

**1. Skąd brało się „niezgodne z teksturą".**
Dwie rzeczy, oba liczone od zera:

* **Szyby w modelu były dłuższe niż pasma w sztuce.** `build_threebox` wymuszał skos szyby czołowej ≥ `max(3 % długości,
  0,75 · wysokość kabiny)` i skos tylnej szyby ≥ `max(3 %, 0,60 · wysokość)`, a `roof_front`/`roof_back` dodatkowo
  odsuwane o 5 %/4 %. Dla taksówki pasmo szyby w sztuce to wiersze 32–35 (3,1 % długości), a model miał szkło aż od
  20 % długości: górna część „szyby" leżała na wierszach maski. Model dostawał więc na szybie piksele **maski**
  (żółta, z szachownicą), a nie okna. Teraz skos = pasmo z pomiaru (`screen_floor = max(0,012·długość, 0,22·wysokość)`
  tylko jako dolna granica, żeby szyba nie była ścianą): zmierzone — `car_glass` w modelu leży w 0,250–0,836 długości
  dla taksówki, czyli **dokładnie** na wierszach 32–107 sztuki (Romero: 0,312–0,844 = wiersze 40–108, B-Type:
  0,266–0,828 = 34–106).
* **`PlanUv` dla skosu czytało pasmo końca sprite'a.** Szyba czołowa to ściana o normalnej prawie poziomej
  (`q.y ≈ 0,3`), więc `PlanUv` wpadał w gałąź „koniec": `v = v0 + sv − t·0,26·sv`, czyli wiersze przedniego pasa
  sprite'a (zderzak/maska), niezależnie od położenia szyby. Teraz decyduje **głębokość wewnątrz sylwetki** (ten sam
  test, co w `PlanRimUv`): skos kabiny leży głęboko → czyta plan na swoim własnym z, a pasmo końca dostaje tylko
  prawdziwy koniec bryły.

**2. Drzwi z szybą.**
`add_doors()` dokłada drugi panel na drzwiach: szkło od linii pasa do góry bocznej szyby
(`window_top`, `cabin_half` z buildera — kabina jest węższa niż wanna), materiał `car_glass_door_0..3`, zawieszone
na tym samym zawiasie. Renderer: `BuildModel` **ujednolica zawias na indeks drzwi** (najdalsza w x plytka + dolny
z), więc `car_paint_door_n` i `car_glass_door_n` kręcą się wokół jednej osi i szyba nie odjeżdża od poszycia;
materiały `glass` łapie `uGlass` (przyciemnienie + fresnel). Podgląd: `REG2_3D_TESTCAR=56 REG2_3D_TESTDOORS=1`.

**Sprawdzone:** 83 auta przebudowane, `wil/ste/bil` bez zmian (302 705 / 346 625 / 364 015 tri), taksówka: szyba
czołowa pokazuje ciemne pasmo okna ze sprite'a (a nie maskę), van i sedan bez uszczerbku, drzwi otwarte niosą swoją
szybę, `upstream_report.py --check` zielone (żadnych nowych zmian w plikach upstream).

### Tura 138 — kamera po strzale, pochylenie w biegu w drugą stronę, specular map z jasności sztuki

Zgłoszenie: (1) „kamera w TPP przestała działać, nie wskazuje kierunku chodzenia"; (2) „postać pochyla się
w biegu, ale do tyłu a nie do przodu"; (3) „co z tym shaderem? nie widziałem żadnych efektów".

**1. Kamera nie szła za kierunkiem marszu — licznik celu zostawał włączony po pierwszym strzale.**
`PedControls` (twin_stick.cpp) liczy skręt jako `Diff(aiming ? sAim : move, rotation)`, gdzie `aiming = sAimSteps > 0`.
W TPP `Aim` przy nieatakującym graczu **wychodzi wcześniej** (tura 135: stojąc nie obraca ciała do widoku), a
`sAimSteps--` jest **tylko w gałęzi top-down** — więc po pierwszym strzale (albo gdy gra ustawi cel) licznik zostawał
> 0 na zawsze: `aiming` prawda, a `sAim` to stary kierunek strzału. Postać obracała się do niego, nie do kierunku
marszu, a kamera (która dąży do `mRotation`) szła za ciałem, które nie idzie tam, gdzie idzie. Teraz gałąź TPP
zeruje `sAimSteps = 0` przy wczesnym wyjściu. Sprawdzone `REG2_3D_WALKTEST=1` (nowy przełącznik: trzyma DIK_UP,
wypisuje `yaw`/`body`/`diff` co 10 klatek): po naprawie `diff` spada 3.14 → 0.00, a przy skręcie w marszu kamera
nadąża (0.58 i domyka do 0.00 po puszczeniu klawisza).

**2. Pochylenie w biegu: znak był odwrócony.**
Obrót o +kąt wokół X mapuje +Y → +Z, a przód modelu to −Z (twarz pieszego na −Z, `face_z = -skull_r`), więc
**dodatni** kąt pochyla tors (który stoi +Y) **do tyłu** — zwisające kończyny (leżą w −Y) idą wtedy do przodu, i
dlatego ta sama konwencja była poprawna dla ud, kolan i łokci. Tors miał dodatnie wartości od początku (0.05 chód,
0.22 bieg), a tura 136 dołożyła miednicę 0.05 i kręgosłup 0.09 — razem 20° do tyłu. Teraz ujemne: miednica −0.05,
kręgosłup −0.09, klatka −(0.05·amp + 0.22·run + 0.05·attack), a szyja i głowa (które pełniły rolę „stabilizującą")
mają odwrócone znaki (0.03 / 0.02). To samo w `JumpAnim` (skok i przeskok przez auto: miednica −0.10/−0.20,
kręgosłup −0.10, klatka −0.08/−0.18, szyja +0.10, głowa +0.12).

**3. Co ze wspólnym shaderem — i czego nie było widać.**
Rdzeń (`port/renderer/scene_shader.cpp`, tura 136) to **jedno źródło prawdy**, nie nowy efekt: świat 3D już miał
słońce, cienie, światła dynamiczne, specular i wodę; widok z góry woła teraz tę samą funkcję lampy (`LightSum`),
więc wyglądając tak samo, liczy tak samo. Dlatego „nie było efektów" — efektów nie miało być.
Co realnie przybyło z rdzenia teraz (widoczne w 3D): **specular map z jasności sztuki** — `SceneSpecularMap(art,
base)`: jasne piksele sprite'a (chrom, soczewka lampy, namalowany błysk) odbijają słońce, ciemne (guma, cień pod
autem) prawie nie. `models3d_draw.cpp` liczy z tego `shine` i podaje do `Shade` zamiast stałej `uSpecStrength`.
(Do widoku z góry nie dodano wody ani specularu — to by zmieniło wierny wygląd oryginału.)

**Sprawdzone:** `REG2_3D_WALKTEST=1` (kamera dogania ciało w marszu i w skręcie), pose w `TESTWALK=1.5708`
(pochylenie do przodu), `wil/ste/bil` bez zmian (302 705 / 346 625 / 364 015 tri), `upstream_report.py --check`
zielone.

### Tura 139 — cienie, które widać (bias, pudełko, jitter, hemisferyczny ambiens), drzwi wycięte z bryły auta

Zgłoszenie: (1) „shader ma mieć dynamiczne cienie i ambientowe lepsze oświetlenie, budynki i modele muszą rzucać
cienie"; (2) „drzwi powinny być częścią bryły pojazdu zamiast dodatkowych kafli — potnij model i niech jego fragmenty
otwierają się jako drzwi".

**1. Cienie były, ale ich nie było widać — trzy liczby.**
Cień w shaderze to `shape = uShadeLo + (1 − uShadeLo)·N·L·shadow`, więc cień tylko *zmniejszał* światło do
`uShadeLo`. Trzy rzeczy składały się na to, że nic nie było widać:
- `mShadeLo` = **0,70** w dzień → cień to 25 % spadku, oko czyta to jako nic. Teraz **0,46** w dzień (`0.46 + 0.36·night`,
  w nocy nadal miękko);
- pudełko cienia **±140 komórek** (280 w poprzek) i 260 wzdłuż światła: texel 27 cm, a bias w normalizowanych
  jednostkach głębokości (`0,0006..0,0025`) to **0,15–0,65 komórki** — więcej niż wysokość auta (0,35) i pieszego
  (0,39), więc cienkie obiekty nie mogły rzucać cienia w ogóle. Pudełko to teraz **±60 komórek** i ±80 wzdłuż światła
  (texel 9 cm), a bias jest **liczony z nachylenia**: `(2·extent·texel)·(0.9 + 3.0·tan)·/ range`, czyli kilka cm na
  dachu i więcej tylko pod kątem — zamiast stałej, która musiała być najgorszym przypadkiem;
- PCF 5×5 bez jitteru na płaskiej jezdni dawał regularne pasy (moiré). Tapy są teraz obrócone o hash per piksel.
Sprawdzone `REG2_3D_SHADOWVIEW=1` (godz. 15:00): widać realny cień budynków przez całą ulicę, bez pasów.
`REG2_3D_HOUR=…` ustawia porę do sprawdzania.

**2. Ambient hemisferyczny w 3D.** `SceneAmbient(n)` z rdzenia był napisany, ale nieużywany — `Shade` brał płaski
`uAmbientLight`. Teraz ambiens idzie przez `SceneAmbient`: dach dostaje światło nieba w całości (×1,04), ściana mniej
(×0,92), spód odbicie od jezdni (×0,80). Razem z mocniejszym cieniem daje to czytelny podział na płaszczyzny zamiast
płaskiej ściany.

**3. Drzwi wycięte z bryły (three-box: car / sports / compact / limo / wreck).**
Zamiast dokładanych płaszczyzn (`flank_panel` — „kafle") drzwi są **fragmentem własnej powierzchni auta**:
- `door_spans()` liczy z `door_px` (tabela gry) zakres z każdego skrzydła raz, **przed** budową bryły;
- `with_stations()` wstawia stacje loftu na każdej krawędzi drzwi (wanna i kabina), żeby żadna ściana nie przechodziła
  przez szew;
- `tub_material` daje ścianom burty w zakresie drzwi materiał `car_paint_door_<n>`, a `cabin_material` — szybie bocznej
  nad nimi `car_glass_door_<n>`: obracający się fragment to poszycie + szyba drzwi, bez dodatkowych płaszczyzn;
- **ciemne wnętrze** (`box` z `car_trim` w środku wanny): przy otwartych drzwiach widać wnętrze, nie dziurę w tło
  (bryła jest zamknięta i jej wewnętrzne ściany są wycinane przez backface);
- pozostałe typy (van, truck, ciągnik) nadal dostają panele (`add_doors` wraca wcześnie dla three-boxa) — ich bryły
  są budowane innym loftem.
Podgląd: `REG2_3D_TESTCAR=56 REG2_3D_TESTDOORS=1 REG2_3D_TESTDOORIDX=1` (pojedyncze skrzydło).

**Sprawdzone:** 83 auta przebudowane (`modelsheet` car_056: 2914 tri, 17 materiałów — poszycie i szyby drzwi jako
osobne zakresy), taksówka w grze z zamkniętymi i z jednym otwartym skrzydłem, `wil/ste/bil` bez zmian
(302 705 / 346 625 / 364 015 tri), `upstream_report.py --check` zielone.

### Tura 140 — cienie od lamp (dynamiczne źródła światła w nocy), nie tylko od słońca

Zgłoszenie: „dynamiczne cienie rzucane przez słońce i inne źródła światła w nocy, budynki mają rzucać cienie, i modele".

Słońce (i księżyc) mało już swoją mapę cienia (tura 139: pudełko ±60, bias z nachylenia, jitter). Doszła **druga
mapa: od najsilniejszej lampy klatki** — perspektywiczna, patrząca wzdłuż światła.

- `port/renderer/pass3d.cpp`: `BeginLampShadow()` wybiera lampę z listy klatki (`sDynamicLights`, ta sama, którą
  shader już sumuje): wiązka (reflektory, reflektor punktowy) w zasięgu wygrywa z lampą zwykłą, inaczej najbliższa
  oczu z największym zapasem; 1024² mapa głębi (`CreateLampTarget`), stożek 60° dla wiązki, **146° dla lampy ulicznej**
  (lampa wisi 1,5 komórki nad jezdnią i świeci 5 komórek w poprzek — przy 60° cień obejmował tylko 2,5 komórki jej
  plamy), `far = zasięg × 1,15`.
- `shader_common.cpp`: `ProjectLamp` (w VS obok `ProjectLight`) i `ShadowLamp` (w FS). `uShadowPass` ma teraz trzy
  wartości: 0 widok, 1 słońce, **2 lampa** — ten sam shader i ta sama geometria (bloki + modele) idą do obu map.
  W `Shade` cień lampy mnoży wkład tylko tej jednej lampy (`i == uLampIndex`): reszta światła zostaje.
- `frame3d.cpp`: po przebiegu słońca `BeginLampShadow() → Draw(world) → Draw(models) → EndLampShadow()`; bez lampy
  w pobliżu (dzień) nic się nie rysuje.

Trzy błędy po drodze (wszystkie złapane na zrzutach, nie domysłem):
1. w `ProjectLamp` było `w = 1` z zaciskaniem głębi — ściana przechodząca nad lampą zostawiała trójkąt głębi przez
   całą mapę. Teraz pełna perspektywa (`w = z`), GPU sam obcina co za światłem;
2. płyta „void floor" świata (dodawana w `PortWorld3D::Draw` na każdym poziomie) leżała 0,5 komórki pod lampą i
   zacierała całą ulicę — przebieg lampy też ją pomija;
3. bias: przebieg głębi przesuwa powierzchnię o 0,04 komórki wzdłuż normalnej (jak dla słońca), a bias był od tego
   mniejszy → cała plama światła była „w cieniu". Teraz bias liczony w komórkach: `(texel×1,6 + 0,06)/range`.

Do tego **cull w przebiegu lampy** liczy kulę wokół lampy (`LampShadowCentre`/`LampShadowReach`), a nie frustum
kamery — plama lampy leży pod/obok kamery, poza jej frustum, więc cull po kamerze nie wstawiał nic do mapy.

Podglądy: `REG2_3D_LAMPSHADOWVIEW=1` (term cienia lampy), `=2` (głębia z mapy), `REG2_3D_LAMPSHADOWDBG=1` (która
lampa), `REG2_3D_LAMPSHADOWSHOT=<pgm>`, `REG2_3D_NOLAMPSHADOW=1` (wyłączony przebieg).
Sprawdzone: stojąc pod latarnią z autem obok — w podglądzie term cienia widać cień auta na jezdni, w kolorze nocnym
ciemna plama obok auta; bez przebiegu plamy nie ma; `wil/ste/bil` bez zmian (302 705 / 346 625 / 364 015 tri),
`upstream_report.py --check` zielone.

### Tura 141 — zasięg cieni i świateł, strzałka celu w 3D tylko przy celu (bez strzałki pozycji gracza)

Zgłoszenie: (1) „trzeba znacząco zwiększyć zasięg rysowania światła i cieni, budynki też muszą rzucać cień";
(2) „przerobić HUD tylko dla TPP: fioletowa strzałka, która wskazuje cel misji i pozycję gracza podczas przejeżdżania
pod mostem — dla celów umieścić strzałkę na celu, ma się aktywować tylko blisko celu, a tę pokazującą pozycję
gracza wyłączyć; w top-down zostawiamy po staremu".

**1. Cień słońca obejmuje cały widok.** Pudełko z tury 139 (±60 komórek) naprawiło bias, ale własna krawędź pudełka
wypadła półtora bloku od postaci: cień znikał (fade `smoothstep(0.78, 1.0, edge)`) już ~47 komórek dalej, więc
dalsza połowa ulicy była w słońcu, a bliższa w cieniu. Teraz:

- `port/renderer/pass3d.cpp`: `kShadowExtent` 60 → **130** komórek, głębia wzdłuż słońca **±(extent+20)** (było ±80).
  Texel przy 4096² to 6 cm, a bias w shaderze jest **liczony z texela** (`2·extent·texel·(0.9+3·tan)/range`), więc
  większe pudełko nie wraca do samo-cieniowania, które miało stare ±140 (tam winien był stały bias, nie rozmiar).
- `REG2_3D_SHADOWEXTENT=<komórki>`: zasięg cienia jest jednym przełącznikiem (domyślnie 130) — `ShadowExtentCells()`,
  z niego biorą `uLightExtent`, `mLightDepth` i cull przebiegu słońca (`world3d.cpp`: `ShadowExtent() + 8`).
- `REG2_3D_SHADOWEXTENT=60` vs `130` w `REG2_3D_SHADOWVIEW=1` (HOUR=10): przy 60 cień budynku kończył się na jezdni
  łukiem wygaszania, przy 130 dochodzi do krawędzi kadru; zmierzone: przebieg cienia 0,63 → 0,94 ms (2414 → 6294
  batchy), klatka 9,0 → 10,0 ms.

**2. Zasięg świateł.** Lista świetlna klatki brała światła z siatki gry w kwadracie **±30** komórek od postaci i
odrzucała dalsze niż 30 (`frame3d.cpp`). Teraz `kLightReach = 64` komórki (kwadrat ±64, filtr 64²), bufory 256 → 1024
(`grid`, `frameLights`, `order`, `score` — jako `static`, żeby nie kłaść 40 KB na stosie). Wybór 16 najlepszych
(`score = radius·bright/(dist+0.5)`) bez zmian, więc bliższe latarnie nadal wygrywają; dalsze ulice przestały być
oświetlone samym ambiensem po zmroku. Sprawdzone `REG2_3D_LAMPDBG=1` (HOUR=23): 16 świateł, w zasięgu również te
15–30 komórek od postaci.

**3. HUD w trybie 3D: strzałka celu na celu, tylko blisko niego.**
- `port/src/frame3d.cpp`: `TppArrow(target, character, &screenX, &screenY, &sin, &cos)` — rzutuje cel przez własną
  kamerę 3D na piksele HUD (`ProjectToHud`, ta sama przestrzeń, w której rysuje `ProjectWorldToScreen_Hud_4B90E0`)
  i zwraca oś „w górę" sprite'a w tych pikselach (kierunek postaci→cel, tak jak w top-down). `false`, gdy cel jest
  dalej niż `REG2_3D_ARROW_RANGE` komórek (domyślnie **30**), za kamerą albo poza ekranem — wtedy w 3D strzałki po
  prostu nie ma (kompas i tak pokazuje kierunek, a pierścień wokół postaci z tyłu głowy nic nie mówi).
- `Source/Hud.cpp` (`Hud_Arrow::Service`, hunk oznaczony): gdy `PortFrame3D::TppActive()`, zamiast pierścienia
  wokół gracza ustawiamy `mScreenPosX/Y` z `TppArrow`, a `mRotation = atan2_fixed(sin, cos)`; `mTargets.mIsVisible`
  tylko wtedy. Ścieżka top-down bez zmian.
- `Source/Hud.cpp` (`Hud_UnderRoofArrowMarker::Update`): w 3D `mPedUnderSolid = false` — strzałki pozycji gracza
  pod dachem mostu nie ma (model pod dachem jest widoczny, w top-down nadal jest).
- `port/src/frame3d.cpp`: `REG2_3D_ARROWDBG=1` wypisuje stan strzałki przy każdej zmianie („7.8 cells away, shown at
  535.4,374.0" / „36.8 cells off … hidden" / „behind the camera: hidden" / „off the screen …").
- `port/src/minimap.cpp`: `REG2_3D_WAYPOINT=x,y` stawia waypoint z MAPY ze środowiska (hunk oznaczony) — jedyny
  sposób, żeby sprawdzić strzałkę bez klikania po mapie. Uwaga: `port_minimap_only=1` w rejestrze (`HidesArrows()`)
  chowa strzałkę waypointu także w 3D; strzałki misji (`mArrows.DrawArrows`) tego nie dotyczy.

Sprawdzone (rejestr testowy z `port_minimap_only=0`): waypoint 7,8 komórki przed postacią → cyjanowa strzałka na
drodze, równolegle do osi kamery (zrzut); 36,8 komórki → `hidden`; za kamerą → `hidden`; top-down → pierścień wokół
postaci jak wcześniej. `wil/ste/bil` bez zmian (302 705 / 346 625 / 364 015 tri), `upstream_report.py --check`
zielone (23 patche w `docs-3d/upstream`).

### Tura 142 — zrównana jasność TPP z top-downem: normalna na oko zamiast `gl_FrontFacing`, kształt słońca względem płaskiej powierzchni

Zgłoszenie: „render 3D jest za ciemny względem top-down, najpierw zrównaj kolorystykę TPP z top-downem, np. porównaj
jasność i kolor tekstur w tych samych miejscach o tej samej porze dnia".

**Pomiar najpierw.** Nowe narzędzie `tools/audit_colour.py`: te same przystanki w 3D z góry (`REG2_3D_TOPDOWN3D`) i w
klatce gry (`REG2_2D_SHOT`), wycinki dopasowane wyszukiwaniem z `audit_textures.compare`, średnie RGB i iloraz
3D/2D na kanał. Na starym kodzie: **0,36–0,50** o każdej porze (8:00 0,39, 12:00 0,39, 15:00 0,39, 18:00 0,42 —
iloraz identyczny o każdej godzinie, kanały równo, czyli problem nie jest w barwie ani w słońcu).

**Przyczyna: `if (!gl_FrontFacing) { n = -n; }` w `Shade`.** Świat ma normalne liczone z uzwojenia (znak „jaki
wyszedł" z przechwycenia bloków, `world3d.cpp`) i liczy na to, że shader je odwróci do kamery — a kamera 3D ma
**lustrzaną bazę** (`right = up × fwd`, patrz `BuildCamera`), więc `gl_FrontFacing` mówi tu odwrotnie niż „do kamery".
Efekt: **każda** widoczna powierzchnia miała normalną odwróconą od oka → `ndl = 0` → `shape = uShadeLo` (0,46) na
całym obrazie: poziom przyciemniony o połowę o każdej porze, a kształt słońca i cienie nie docierały do koloru
w ogóle (widziało je tylko `REG2_3D_SHADOWVIEW`, bo ta ścieżka nie odwraca normalnej). To samo dotyczyło modeli
i fresnela szyb (`models3d_draw.cpp`).

- `port/renderer/shader_common.cpp`: `Shade` odwraca normalną **do oka** (`dot(n, uEye - world) < 0`), niezależnie od
  rąk widoku; to samo w `models3d_draw.cpp` dla szkła.
- Ten sam plik: kształt słońca jest mierzony **względem płaskiej, oświetlonej powierzchni**, nie względem własnego
  kąta słońca: `sunShape = ndl · shadow / max(uSunDir.z, 0.02)`, `shape = uShadeLo + (1 − uShadeLo)·clamp(sunShape,
  0, 1.2)`. Płaska powierzchnia w słońcu = 1,0 **o każdej godzinie** (wcześniej przy słońcu na 0,1 cała ulica była na
  0,51 jasności top-downu), ściana odwrócona od słońca i cień = `uShadeLo`, ściana frontem do niskiego słońca do 1,1.
- `port/renderer/scene_shader.cpp`: `SceneAmbient` — dach dokładnie 1,0 (było 1,04), ściana 0,93, spód 0,84; tylko
  ten jeden shader woła `SceneAmbient` (top-down nie), więc widok z góry bez zmian.
- `port/src/frame3d.cpp`: `mShadeLo` 0,46+0,36·noc → **0,70+0,14·noc** (przy 0,46 cień to 54 % spadku, a 0,46 wybrano
  wcześniej, gdy i tak cały obraz siedział na podłodze); najniższa wysokość słońca 0,10 → **0,35** (`sMinSunZ`,
  `REG2_3D_SUNZ`): o 18:00 — godzinie startu zegara gry — słońce na 0,10 kładło całą ulicę w cieniu jej własnych
  budynków, czego top-down (płaski, bez cieni) nigdy nie pokazuje. Przełączniki do pomiaru: `REG2_3D_SHADELO`,
  `REG2_3D_SUNZ`, `REG2_3D_LIGHTDBG` (co naprawdę dostaje shader).

**Sprawdzone** (`tools/audit_colour.py --step 48`, przystanki dopasowane): 12:00 → **1,01**, 15:00 → 0,93, 8:00 →
0,91, 18:00 → **0,82** (przed: 0,36–0,50). Z `REG2_3D_SHADELO=1.0` (bez kształtu słońca) 18:00 → **1,03–1,04**, czyli
stała zgadza się z top-downem, a pozostałe 18 % to cień (0,70) na ok. 30 % ulic. Cień w kolorze jest teraz widoczny
(iloraz zacienionego asfaltu do oświetlonego 0,53–0,60 na zrzucie o 18:00); `REG2_3D_SHADOWVIEW=1` bez zmian. Dzień
w TPP wygląda jak top-down (asfalt, chodnik, ściany), auto i pieszy jaśniejsze niż były (to samo `Shade`). Noc (3:00)
bez regresji: latarnie świecą, ambiens zimny jak w top-downie (0,095 0,098 0,106). `wil/ste/bil` bez zmian
(302 705 / 346 625 / 364 015 tri), `upstream_report.py --check` zielone (żaden plik `Source/` w tej turze).

### Tura 143 — dwa tryby oświetlenia dla obu widoków: wspólny rdzeń słońca, nowoczesny top-down, brakująca tekstura pod balkonem (sprawdzona)

**1. „Brakująca tekstura pod balkonem” — w tym buildzie ściana jest zamknięta.** Zgłoszenie (zrzut: komórka 156,160
lvl 2, `see 157,161 lvl 2 z tile 64`) sprawdzone na tym samym miejscu i tej samej godzinie: `REG2_3D_TRIDBG` na
(158,161)/(157,162) lvl 2 pokazuje ścianę z kaflem drzwi 538 i pożyczone 522/524 na narożniku,
`REG2_3D_HOLEVIEW=1` daje **0 pikseli magenty** w tym kadrze, a `REG2_3D_WALLCHECK` w `wil`/`ste`/`bil` nie
znajduje **żadnej** płaskiej ściany z otwartym sąsiadem bez tekstury (wszystkie 5591 ścian bez kafla ma
ubranie). Minimapa w zrzucie użytkownika i w naszym jest ta sama (ten sam rejon, ten sam gatunek); nasz kadr ma w
tym miejscu drzwi z teksturą. Czarna plama w kadrze użytkownika ma dokładnie barwę „nieba pod horyzontem”
(`colour *= 1 − 0.93·smoothstep(0, 0.06, −ray.z)` w `kSkyFS`) — czyli dziura w geometrii, której obecny build nie
ma. Do ponownego sprawdzenia na świeżym binarnym; jeśli wróci: `REG2_3D_WALLCHECK=<csv>` + pozycja z HUD.

**2. Nowy tryb oświetlenia, dwa poziomy: `classic` / `modern` (`port/src/lighting3d.cpp`).** `REG2_3D_LIGHTING`
(domyślnie `modern`) czyta jeden przełącznik, a oba widoki pytają o niego w tym samym miejscu
(`PortLighting::Modern()`). `classic` to płaskie światło oryginału: bez słońca, bez cieni, bez błysku i bez
falowania wody — w TPP i w top-downie (`uModern = 0` w `SceneSpecular`, `SceneSunTerm` zwraca wtedy 1,0).

**3. Rdzeń przejął cały blok słońca.** `port/renderer/scene_shader.cpp`: deklaracje
`uShadeLo/uModern/uLight*/uShadowMap/uShadowTexel` przeniosły się nad `SceneSpecular`, więc funkcje rdzenia mogą
z nich korzystać; `ShadowCoord`, `SceneShadow` (5×5 PCF, bias od kąta, wygaszanie brzegu) i nowa
`SceneSunTerm(n, world, out ndl, out shadow)` są teraz w rdzeniu i **oba** widoki wołają tę samą funkcję.
`shader_common.cpp`: `Shade` woła `SceneSunTerm`; `world3d.cpp` (`SHADOWVIEW`) woła `SceneShadow`;
`pass3d.cpp/.hpp`: `LightUniforms` dostał `mModern` (wypełnia `UploadLight` z `PortLighting::Modern()`).

**4. Top-down w trybie nowoczesnym** — nowy `PortFrame3D::TopDownLighting()` (wołane z `gbh_BeginScene` →
`GLRenderer::BeginScene`, czyli **przed** pierwszym kaflem klatki, bo `PresentTpp` jest za późno):
- `UpdateLighting(focus)` — ta sama godzina, słońce, pogoda co w TPP (jedna funkcja na oba widoki; wyciągnięta z
  `PresentTpp` już w tej turze);
- własny przebieg głębi słońca po blokach (`BeginShadow` → `PortWorld3D::Draw` → `EndShadow`) i `BakeWorld()`,
  więc top-down ma czego cieniować, a **budynki rzucają cień także w widoku z góry**;
- „oko” dla Fresnela i wektora połówkowego to kamera GTA2 (na południe od postaci, ~45° w dół, północ u góry) —
  ustawiane tylko dla tych liczb (`SetCamera`), rzut kafli zostaje gry;
- `gl_renderer.cpp`: `kSceneFS` woła w trybie nowoczesnym `SceneSunTerm` (normalna z
  `cross(dFdx(vWorld), dFdy(vWorld))` — kafel to czworokąt w świecie, więc ściana ma poziomą normalną),
  `SceneSpecular` i dla kafli wody `SceneWater`; światło kafla (`LightSum` + `uAmbient`) mnożone przez
  `uSunColour · shape`;
- blok świateł trafia do programu scen przez **ten sam** `PortPass3D::UploadLight` (jednostki: 1 = mapa cienia,
  2/3 = AO, 4 = AO bake, 5/6 = siatka świateł — nic się nie gryzie), a przy przebiegu 3D `uModern` jest w programie
  sceny zerowane, żeby nieświeży blok z TPP nie oświetlił mapy;
- woda w top-downie: `RTexture::mWater` (nowe pole) ustawiane w `gbh_api`'s `Resolve` przez
  `IRenderer::SetTextureWater` (`renderer.hpp`, metoda z domyślnym pustym ciałem) na podstawie
  `PortWorld3D::IsWaterTexture` — tej samej listy, z której bierze się świat 3D; program sceny dostaje
  `uWaterTile` przy każdym rysowaniu (to stan per-rysowanie, nie per-batch);
- `BeginScene` przywraca stan po przebiegu cienia (`BindTarget`, `ApplyClip`, `glDisable(GL_DEPTH_TEST/CULL_FACE)`)
  — przebieg zostawia własny FBO, viewport 4096², test głębi i wyłączony scissor;
- **pudełko cienia top-downu ma 26 komórek** (`kTopDownShadowExtent`, `PortPass3D::SetShadowExtent`; przebieg 3D
  wraca do 130) i jest centrowane na całej komórce, a mapa jest rysowana **tylko wtedy, gdy postać wejdzie na inną
  komórkę albo słońce się przesunie** — bloki się nie ruszają, więc obraz jest wciąż dokładny, a przebieg głębi
  znika z prawie wszystkich klatek. Zmierzone (240 klatek, offscreen): **5,0 ms/klatkę** w nowoczesnym top-downie
  vs 2,3 ms w klasycznym (różnica to PCF 5×5 `SceneShadow` na każdym pikselu kafli), plus ~1,3 s jednorazowo na bake
  i upload świata przy pierwszej klatce poziomu;
- nowy przełącznik `REG2_3D_TDSHADOWVIEW=1`: top-down pokazuje **swoje** liczby zamiast obrazu
  (R = kształt słońca, G = cień, B = N·L), żeby „dlaczego ta ściana jest ciemna” miało odpowiedź w tym widoku.

**5. Telemetria wody**: bake loguje teraz `water: 12 tile textures, 4860 cells (first 54,0 lvl 0)` (wcześniej tylko
liczbę tekstur) — bez komórki z wodą nie ma jak obejrzeć falowania.

**Sprawdzone** (ukryte przebiegi, `SDL_VIDEODRIVER=offscreen`): `world baked: 302 996 trójkątów, 820 kafli`
identycznie w TPP i w top-downie (ta sama liczba w obu trybach = bake nie zmienił się od przełożenia go na początek
klatki; `water: 12 tile textures, 4860 cells`). Uwaga do pomiarów: **między przebiegami zmienia się dzielnica i
styl kafli** w chwili zrzutu (ten sam waypoint, a inny obraz — gra dociąga dzielnicę po teleporcie), więc średnie
z dwóch różnych przebiegów nie są porównaniem; wszystkie poniższe pary są z jednego materiału (60 klatek):
top-down `modern` vs `classic`: średnie **86,8 vs 88,1** (różnica to kształt słońca na ścianach, nie jasność
bazowa); z `REG2_3D_SHADELO=1.0` (bez kształtu) **89,2 vs 88,1** — stała zgadza się z klasyczną. Cień: w
`REG2_3D_TDSHADOWVIEW=1` o 8:00 kanał G (cień) ma średnią 26,7/255, 50 % obrazu w cieniu, cień budynku przechodzi
ukośnie przez ulicę, a szczyt budynku jest w słońcu; wcześniej (pudełko 130 komórek) ten sam podgląd dawał
rozmyte plamy. TPP bez regresji: `modern` vs `classic` mean diff 2,48, 90 tys. px > 8 (identycznie jak przed tą
turą). `tools/audit_colour.py` (oba widoki nowoczesne, 15:00): iloraz jasności 3D/2D **1,05** (przystanki 1,04 /
1,02) — TPP nie jest ciemniejszy od top-downu także w nowym trybie. Trzy rejestry (`game_wil`, `game_ste`, `game`)
w top-downie nowoczesnym: `exit 0`, zero błędów shaderów, 302 996 / 347 381 / 365 106 trójkątów. `upstream_report.py
--check` zielone (24 patche w `docs-3d/upstream`).

**Do obejrzenia ręcznie**: falowanie wody w top-downie (potrzebna komórka z widoczną wodą — pierwsza z rejestru to
54,0, ale jest zasłonięta budynkami).

### Tura 144 — „Bug” (model 8) przerobiony z vana na garbusa: nowy typ `beetle`, kopuła zamiast trzech brył; podglądy `modelsheet` z teksturą z gry

Zgłoszenie: „ten samochód z góry wygląda tak [sprite], a w rzeczywistości powinien raczej wyglądać jak garbus, a
zrobiłeś z niego Vana, popraw ten model”. Model 8 („Bug”, sprite 8, 30×52 px) szedł przez `build_threebox` z typem
`compact`: tuba + pionowa kabina z płaskim dachem + osobny bagażnik — stąd „van”.

**Pomiar sprite'a.** Rzędy w specu są w ramce `spritescan` (art odwrócony, rząd 0 = przód auta): maska 11..33 %,
szyba czołowa 35..41 %, dach 41..84 %, szyba tylna 85..89 %, tył 90..103 %. Plan (15 stacji) ma 0,201 pół-szerokości
nad kołami i 0,188 w środku — błotniki są już w sylwetce sprite'a.

**1. Nowy typ `beetle`** (`tools/vehicle_types.py`: `8: ("Bug", "beetle", "bug")`, `tools/vehicle_profiles.py`:
`beetle {height 0.88, belt 0.62, top_scale 0.38, …}`) i `build_beetle()` w `tools/blender/build_car.py`:
- **jedna kopuła** (`loft_dome`) od maski po zderzak tylny — bez tuby, bez osobnej kabiny, bez bagażnika; linię
  dachu daje `smooth_profile` (monotoniczna sześcienna Fritsch–Carlsona) przez punkty z pasm sprite'a: przód
  0,36 → maska → szyba 0,63→0,90 → szczyt 1,00 na 60 % długości → szyba tylna 0,88→0,72 → tył 0,33;
- **przekrój jajowaty** (`dome_section`): najszerszy na 42 % wysokości, zwężony ku górze (korona 0,38 pół-szerokości)
  i podcięty u dołu (`sill` 0,72). `rounded_section` z poprzednich wersji jest pudełkiem z zaokrąglonymi górnymi
  narożnikami — na garbusie czyta się jak „kapelusz na pudełku”;
- **błotniki** to osobne lofty na każdym kole (dochodzą do 0,995 sylwetki sprite'a), przycięte tak, by nie wchodziły
  na drzwi (`door_lo`/`door_hi` z `DOORS`), z **okrągłymi reflektorami** (tuby, `LAMP`) na przednich i małymi
  światłami tylnymi na tylnych; progi między błotnikami; cienkie zderzaki; drzwi wycinane z płaszcza kopuły
  (materiały `car_paint_door_*` / `car_glass_door_*`), tak jak w `build_threebox`.
Wynik: `assets/models/car_008.glb` 4098 tri, 0,409 × 0,412 × 0,823, 13 materiałów, plan IoU **0,950**
(było: 2726 tri, 0,398 × 0,371 × 0,828, van). Gra: `[models3d] 92 models, 197471 triangles, 0 failed`.

**2. `tools/modelsheet.py`: podglądy z teksturą z gry** (`views_<model>_tex.png`). Do tej pory arkusz kolorował
materiały (paint czerwony, szkło granatowe…), więc o kształcie decydowało się „na sucho”. Teraz z
`--cars`/`--atlases` powstaje drugi arkusz, w którym na model nałożony jest **ten sam sprite, tą samą projekcją
planu, którą robi renderer** (`models3d_draw.cpp`: `PlanUv`/`PlanRimUv`) — klasa `SpritePainter`: góra czyta
sprite jako plan (`u = x/szer + 0.5`, `v = 0.5 − z/dług`), boki skrajne kolumny sprite'a (pasmo krawędzi) z
przejściem w kolor panelu, przód/tył pierwszy i ostatni rząd; przezroczysty teksel zostawia kolor materiału.
Pasek boczny jest tu przybliżony samymi kolumnami sprite'a (renderer dokłada własne tekstury rim/end) — do oceny
sylwetki i tego, gdzie lądują okna, dach i lampy, nie jako druga implementacja renderera. Cały zestaw (92 modele)
przechodzi bez błędów, min. plan IoU wśród aut 0,832; dla `car_008` 0,950.

Sprawdzone: build czysty, `upstream_report.py --check` zielone (żaden plik `Source/` ani upstream w tej turze nie
był ruszany), gra ładuje 92 modele bez błędów. Kolejne iteracje kształtu robione już tylko `modelsheet.py` (bez
uruchamiania gry, zgodnie z uwagą).

### Tura 145 — drzwi z kodu gry i z jej własnej animacji: `tools/doors.py`, komórki `atlas_car_open`, zawiasy w `extras`, panele w vanach/busach

Zgłoszenie: „sprawdź w kodzie ile dany pojazd ma drzwi i gdzie one są, bus ma np. też z tyłu klapy. każdy sprite auta ma
animację otwierania drzwi w różnych klatkach i to ma każde auto, i w tym miejscu chcę mieć dostawione drzwi w modelu,
ze sprite'a można też określić w których dokładnie miejscach są zawiasy i jak długie są drzwi".

**1. Co mówi kod (`Source/`):**
- liczba drzwi i pozycje: `car_info.num_doors` + `door_info {char_type rx, ry}` za
  `gGtx_0x106C->get_car_door_data(idx)` (już w specach jako `doors` / `door_px`);
- `Car::GetDoorWorldPosition`: `rx` to bok (px od środka), **zawijany o jedną komórkę** — `|rx| >= 64` → `rx ±= 64`.
  Dlatego `rx = 64` (vany, box truck, medicar, SWAT van) to drzwi **w tylnej ścianie** (po zawinięciu 0), a `rx = 84`
  w autobusie to bok 40-pikselowego sprite'a;
- animacja drzwi w 2D to **delta na sprite'cie**: `Car_Door::AnimateOpening/AnimateClosing` ustawiają bity
  `kDoorFirstDeltaIdx_61A808 = {7, 24, 11, 28}` (4 klatki na drzwi), a `DamageAreaFlags::ApplyDamageDeltas` nakłada
  `sprite_delta::ApplyToPixels` (bity < 22) albo `ApplyMirroredToPixels` (bity ≥ 22 → drzwi 1 i 3 używają tej samej
  grafiki odbitej lustrzanie, `delta_idx - 17`). Czyli grafika drzwi **istnieje dla każdego auta** i jest zdjęciem
  drzwi otwierających się — to z niej wynika długość drzwi i to, na którym końcu siedzi zawias.

**2. Zrzut klatek drzwi** (`DumpAtlases`, `port/src/frame3d.cpp`): nowy przebieg `atlas_car_open.*` —
`open_<model>_d<door>_f<frame>` (714 wpisów): baza + delta nałożona na jej stronę pikseli (256-szeroką, jak
`CopyPixels`), przez paletę bazy (`PlacePaletted`). Klatki 0 nie ma — zamknięte ciało jest w `atlas_car`.

**3. `tools/doors.py`**: mierzy z klatek (f4 = całkiem otwarte): piksele zmienione wewnątrz sylwetki = **przestwór
drzwi** (zakres rzędów), piksele zmienione poza sylwetką = skrzydło — koniec przestworu najbliższy skrzydłu to
**zawias**. Wypisuje `assets/specs/cars/doors.json`, który `cars.py --dump-spec` wkłada do speca jako `door_art`
(razem z `z0`/`z1`/`hinge_z` w komórkach; `row 0` = tył auta, bo tak rysuje gra).
Zmierzone: 167 z 175 bocznych drzwi (8 bez delty: 32, 33, 42 — te zostają przy starym szacowaniu), plus 5 drzwi w
tylnej ścianie. Przykłady (komórki): Bug 8 → −0,094..0,109 zawias z przodu; Taxi 56 → przód −0,156..0,047 i tył
0,062..0,281, oba zawiasy z przodu; Bus 11 → przednie drzwi −0,620..−0,109 **zawias z tyłu**, tylne lewe
0,139..0,574 zawias z przodu; Van 68 → −0,289..−0,122 i 0,106..0,319; Karma Bus 86 → tylne drzwi zawias z tyłu.

**4. Model**: `door_spans()` w `tools/blender/build_car.py` bierze teraz przestwór i zawias z `door_art` (stary
szacunek zostaje dla drzwi bez delty), a `side = 0` to drzwi w tylnej ścianie (`REAR_DOORS`). `add_rear_doors()`:
dwa skrzydła `car_paint_door_<n>` po obu stronach osi, tuż za tylną ścianą, każde pod swoim zewnętrznym brzegiem.
Poprawiony błąd: `build_onebox` **nie ustawiał `belt_line`**, więc `add_doors()` wracał wcześniej — vany i autobusy
w ogóle nie miały drzwi w modelu (po zmianie mają: 068, 011, 004 dostają panele i szyby drzwi).

**5. Zawias w rendererze** (dotąd `models3d_draw.cpp` zakładał zawsze przedni brzeg: `mDoorHinge = mMin[2]`):
- `tools/blender/build_car.py`: drzwi z `hinge_rear` dostają na materiałach `car_paint_door_<n>` /
  `car_glass_door_<n>` `extras.hinge = "rear"` (eksport z `export_extras=True`);
- `models3d.hpp/.cpp`: `Material::mHinge` czytany z `extras.hinge`;
- `models3d_draw.cpp`: koniec zawiasu z `mHinge` (`mMax[2]` vs `mMin[2]`), a scalanie panel+szyba w jeden zawias
  grupuje też po **znaku x** zawiasu (`slot = (door & 3) * 2 + (x < 0)`) — dwoje skrzydeł tylnych drzwi vana ma
  osobne zawiasy i otwiera się na zewnątrz (`mDoorSide`).

Sprawdzone: 83 auta przebudowane (`build_models.py --only car`), `modelsheet` 92 modele bez błędów, 0 odwróconego
uzwojenia, plan IoU min 0,832 / śr. 0,930; `[models3d] 92 models, 199917 triangles, 0 failed`; `upstream_report.py
--check` zielone. Auta z `doors > 0` bez paneli drzwi: tylko **Tank (54)** — `build_tank` nie buduje z `add_doors`
(do zrobienia razem z resztą kształtu czołgu).

**6. Szyby (decyzja użytkownika: podążają za kształtem nadwozia, mają własny odblask).** `models3d_draw.cpp`:
- szyba na **pionowej ściance** (okno boczne) bierze **kolor szkła** (`uColour`), a nie plan sprite'a — sprite z góry
  rysuje tylko szyby czołową i tylną, a boki to pasmo krawędzi nadwozia, więc okna boczne malowały się kolorem
  karoserii;
- szkło dostaje własny, ciasny błysk (`spec 0.18`, `shininess 96`) **po nazwie materiału** (`glass`) — wcześniej
  warunek patrzył na przezroczystość w pliku (`baseColorFactor.a < 0.85`), a builder pisze szkło z alfą 1,0, więc
  okna miały błysk lakieru. Fresnel nieba zostaje (0,12).

**Zostaje na dalej (z tej samej prośby):** najpierw obrys z sylwetki sprite'a, potem wysokości; przegląd
pozostałych typów (ciężarówki, taxi, garbus jako wzorce); drzwi czołgu (54) — `build_tank` ich nie dostaje.

---

## Tura 146 — szyby drzwi razem z drzwiami, obrys z sylwetki (plan) dla czołgu, cysterny i wszystkich aut

Prośba: „drzwi też mają szyby, więc boczne szyby powinny podążać za drzwiami przy otwieraniu” + kontynuacja obrysu
z sylwetki sprite'a („najpierw obrys, potem wysokości”).

**1. Szyby w drzwiach.** W modelach drzwi są już dwoma panelami: `car_paint_door_<n>` i `car_glass_door_<n>`, oba w
tym samym zakresie z (pasmo okna nad pasem drzwi). Renderer (`models3d_draw.cpp`) rozpoznaje drzwi **po nazwie**
(`strstr(name, "door_")`) i zawias skleja po `slot = (door & 3) * 2 + (x < 0)`, więc szyba drzwi obraca się o ten sam
`uDoorAngle` wokół tego samego zawiasu co lakier — inaczej szyba „zjeżdżała” z panelu. Sprawdzone dla wszystkich aut
z drzwiami: 068, 011, 056, 008 mają pary `car_paint_door_n` + `car_glass_door_n`; jedyne drzwi bez szyby to **Tank
(54)** (nie ma okien — poprawnie). Auta bez żadnych drzwi: 006/061 (pociągi), 055 (cysterna), 065/066 (naczepy),
072–081 (wraki i atrapy) — ich sprite nie ma klatek otwierania drzwi, więc tak ma zostać.

**2. `tools/modelsheet.py --doors`** — podgląd otwartych drzwi **bez uruchamiania gry** (zasada: modele oceniamy
narzędziami offline). `open_doors()` w modelsheet powtarza regułę renderera: zawias = zewnętrzna ścianka panelu
(`x` z brzegu, `z` z `extras.hinge`), slot po stronie auta, obrót `0,72 × 1,30 rad × strona`, i obraca wszystkie
prymitywy o nazwie `*door_<n>*` (lakier + szyba). Wynik: `views_<model>_doors.png` (13 widoków, jak zwykły arkusz).
W `report.json` przybyły pola `door_materials`, `door_glass_materials`, `doors_opened` (zawiasy każdego skrzydła).
Materiały drzwi dostały kolor z rodziny (`car_paint_door_0` → `car_paint`, `car_glass_door_0` → `car_glass`), bo w
pliku mają biały `baseColorFactor` i arkusz pokazywał je na biało.
Sprawdzone: Taxi 56 — 4 skrzydła, w widoku z góry otwierają się symetrycznie na zewnątrz, szyba jedzie z lakierem;
Bus 11 — 3 skrzydła (przednie z zawiasem z tyłu); Bug 8 — 2; Van 68 — 4.

**3. Obrys z sylwetki (plan) — najgorsze auta.**
- `TUB_NARROW` 0,97 → 1,00 w `build_car.py` (nadwozie było o 3% węższe od sprite'a — niebieskie pasma na
  `plan_*.png`); po zmianie średnie IoU aut 0,9353 → **0,9369**.
- **Cysterna (55)**: nowy `loft_dome` z `dome_section` liczył promień z wysokości (`min(half, (h−base)·0,46)`), więc
  plan był o 20% węższy od sprite'a (IoU 0,823). Beczka jest okrągła: promień = **pół szerokości z sylwetki**
  w danym rzędzie, wysokość z niego wynika (`centre_y = base + 0,7·wheel_r + 0,92·r_max`). IoU 0,823 → **0,973**.
- **Czołg (54)**: kadłub brał stacje `smoothed` (bez ×0,94) i dostał drzwi po bokach (`flank_panel`, zawias w
  `add_doors` z `door_art`) — ma 7 materiałów (było 5, teraz z `car_paint_door_0/1`), IoU 0,933.

**4. Szerokość korpusu = sylwetka sprite'a, nie dopasowane sekcje.** `build_car.py` brał pół szerokości stacji z
dopasowanych sekcji (`half_start/half_mid/half_end`), co wygładzało prawdziwe zmiany sylwetki: talia Jeffersona
(31) z 0,144–0,17 komórki robiła się prostym zwężeniem dachu (0,76 zamiast 0,84 przodu), skrzynia lawety (58) była
za wąska o 4 %. Zmiany:
- `tools/cars.py sample_rows`: stacja = **mediana** wierszy sztuki między dwoma sąsiadami (nie jeden wiersz — ten
  trafiał w nacięcie i dentował bok; mediana trzyma talię, a dither odpada); stacji **25** zamiast 15
  (`STATION_COUNT`), bo końce sylwetki zwężają się w ostatnich dwóch wierszach;
- `tools/blender/build_car.py`: korpus stoi wprost na tych stacjach (blok dopasowania z sekcji i funkcje
  `section_profile`/`section_half_width` usunięte, `cuts` tylko do czytania sztuki). Sekcje zostają w specu
  (`tools/spritesections.py`, `tools/sprite_study.py`).
Zmiana zmierzona na 15 autach przed przebudową całej puli (IoU dopasowane → 25 stacji): 058 0,877 → 0,920,
017 0,900 → 0,933, 031 0,899 → 0,921, 038 0,889 → 0,925, 055 0,973 → 0,981, 056 0,972 → 0,978, 008 0,949 → 0,954,
007 0,907 → 0,918, 068 0,913 → 0,923, 035 0,901 → 0,905, 011 0,972 → 0,973; bez zmian 003/052/054/064.

**Stan po turze:** 83 auta przebudowane (`cars.py --dump-spec` + `build_models.py --only car`), średnie plan IoU aut
**0,941** (było 0,937; min 003 Pacifier 0,886, 078 wrak 0,887, 036 0,894, 052 0,898, 006 0,899, 064 0,903);
`cmake --build build-3d-linux` + headless smoke: `[models3d] 92 models, 267155 triangles, 0 failed` (trójkątów
więcej o 1/3 — 25 stacji zamiast 15); `upstream_report.py --check` zielone.

**Następne (z tej samej prośby):** 003 Pacifier (0,886) i 078 wrak — kształt końców (uszy/podcięcia) z `--plan`;
potem wysokości z profilu bocznego i przegląd typów (ciężarówka, taxi, garbus jako wzorce) oraz szyby tam, gdzie
sprite nie ma tekstury okna.

---

## Tura 147 — auta: sylwetka bez „halo", peds: stonowane kolory i 7 fryzur, dźwięk z kamery TPP, mocniejsze cienie

**1. Auta — obrys z sylwetki, którą gra naprawdę widzi (`tools/atlas.py`).** `art_box()` brał bbox kanału alfa > 0, a
sprite'y mają wokół auta **własny miękki cień** (alfa 2..54, RGB 0) — dla gry to przezroczyste (`SpritePixel`:
< 0x80 = brak koloru, więc i `SpriteBounds` liczy tylko sylwetkę). Model dostawał więc ~6 % dodatkowej długości
z „halo" i plan był dłuższy od tego, co rysuje top-down (czerwone pasma na `plan_*.png` — 003, 052, 036, 078).
- `atlas.art_box`: bbox po alfie **≥ 128** (`ALPHA_SOLID`); `cars.py` przelicza z tego `art_px`/`cells_per_px`
  (sylwetka → pełny obrys auta z tabeli, tak samo jak robi to renderer w `FindSpriteTexture`: rect = opakowane
  ≥ 0x80 → `uPlanRect`), więc mapa UV na dachu zgadza się z modelem co do texela;
- `tools/modelsheet.py`: `sprite_art()` z tym samym progiem, **i poprawione odwrócenie osi z** w `plan_overlay`/
  `plan_iou` — sztuka ma **pierwszy rząd = tył auta**, a model ma przód w −z (renderer: `v = 0.5 − z/length`),
  więc porównanie było lustrzane wzdłuż auta (talia vana „z tyłu" zamiast z przodu). Teraz zgodne z rendererem;
- `tools/doors.py`: rzędy drzwi liczone od góry sylwetki (nie canvasu) — drzwi przesunęły się o ~1–2 % (Taxi 56
  przód −0,172..0,047, tył 0,047..0,281; zawias −0,164 i 0,055);
- 83 auta przebudowane (`cars.py --dump-spec` + `build_models.py --only car`).

**Pomiar po poprawce (83 auta, plan IoU względem sylwetki ≥ 0x80, oś z zgodna z rendererem): średnie 0,962**
(min 061 pociąg-platforma 0,907, 059 lokomotywa 0,928, 066 transporter 0,929, 038 Big Bug 0,932, 036 0,933,
006 0,933, 070 0,936, 017 0,937). Poprzednie „0,941" było liczone na lustrzanej sztuce z halo — auta były lepsze,
niż ten pomiar pokazywał; poprawka metryki nie zmieniła modeli w złą stronę (średnie dla tych samych modeli:
0,941 → 0,956 po samym odwróceniu osi → 0,962 po bboxie ≥ 128).

**2. Peds — stonowane kolory.** `models3d_draw.cpp`: kolor slotu peds (shirt, pants, sleeve 0,42; shoes 0,50;
skin 0,82; hair 0,90) jest ciągnięty do własnej szarości (luminancji) z zachowaniem barwy, ×0,94 jasności;
`REG2_3D_PEDMUTE=<0..1>` (1 = kolory sprite'a bez zmian) do porównań. Paleta sprite'a jest plakatowa, na cieniowanym
ciele w dzień krzyczała.

**3. Peds — 7 fryzur (`tools/blender/build_ped.py`, `ped_hair_0..6`).** Było 3 (krótka, długa, czapka), teraz:
0 krótka, 1 długa, 2 czapka z daszkiem, 3 **buzz cut**, 4 **afro** (kula włosów nad koroną), 5 **kucyk**
(ogon z tyłu, loft), 6 **irokez** (boki gołe, grzebień po koronie). Renderer: `variant <= 6`, `mHair % 7`;
`frame3d.cpp`: hash `% 7`, gracz domyślnie krótka fryzura, `REG2_3D_PLAYERHAIR=<0..6>` wybiera jego styl.
Model peds: 3296 tri (było 2478), 14 materiałów. Sprawdzone: `modelsheet --hide` (nowy przełącznik: ukrywa
materiały po nazwie) — 7 arkuszy, każda fryzura inna; w grze `REG2_3D_PLAYERHAIR=4/6` widoczne afro/irokez.

**4. Dźwięk — słuchacz to kamera TPP (`port/compat/src/miles3d.cpp`, `frame3d.cpp`).**
- `Miles3D_SetListenerPose(active, x, y, height, fwd, up)` — w USTAWIONYM przez grę 2D słuchaczu (postać na
  płaszczyźnie mapy) gra podaje dźwięki; kamera TPP stoi gdzie indziej i patrzy gdzie indziej, więc położenie słuchacza
  w OpenAL to **kamera**: `(dx, height − 5, dy)` i orientacja z wektorem `at = −M(fwd)`, `up = M(up)` (mapa osi
  gry→OpenAL jest odbiciem, stąd minus przy `at` — inaczej lewo/prawo zamienione). Głośność nadal idzie z odległości
  2D w płaszczyźnie od postaci (`mPlaneDistance`, `AL_ROLLOFF_FACTOR=0`) — gracz słyszy to, co blisko postaci, a nie
  obiektywu;
- `frame3d.cpp`: wywołanie po `BuildCamera` (z `pPed->get_car()`/`get_cam_x/y()` jak `InterrogateAudioEntities`),
  reset w `TopDownLighting` gdy tryb 3D zniknie; TPP **włącza** 3D sound (opcja gry `do_3d_sound`) na czas swego
  działania i przywraca stan gracza po wyłączeniu; `REG2_3D_SOUNDDBG=1` loguje pozę słuchacza (co 60 klatek).
- Smoke: `3D sound: OpenAL Soft with EAX reverb`, `[sound3d] listener at camera: rel 0.00 −0.68 (height 2.41),
  fwd 0.00 1.00 −0.06, up 0.00 0.06 1.00, 3d sound 1`.

**5. Cienie — mocniejsze i bez zjadania krótkich cieni (`port/renderer/scene_shader.cpp`, `frame3d.cpp`).**
- **Biasing na płaszczyznę odbiorcy**: `SceneShadow(world, n, ndl)` liczy dla każdego z 25 próbek PCF głębokość
  płaszczyzny, na której leży fragment: `z + du·kx + dv·ky`, `kx = −(n·R)·2E/(n·F)` w jednostkach zakresu głębi.
  Stary bias rósł z nachyleniem (`texel·(0,9+3·slope)/range`) i przy słońcu 0,35 zjadał każdy cień krótszy niż
  ~0,5 komórki (krawężnik, płot, nogi, niski mur); teraz bias to 4,5 cm. (Pierwsza wersja miała `kx` bez dzielenia
  przez `range` — dach był w połowie w cieniu; złapane porównaniem z `REG2_3D_NOSHADOWS=1`.)
- **Kształt słońca**: `mShadeLo` 0,70 → **0,50** w dzień (0,82 w nocy); cień to połowa jasności, nie 30 %.
- **Tor słońca**: zamiast stałego przechyłu `y=−0,45` i `z=sin` z ucięciem — elewacja `0,20 + 0,58·sin(h)` (południe
  0,78, nie 0,91), azymut obrót wschód→południe→zachód; cień o 12:00 ma ~0,8 wysokości budynku (było 0,45),
  o 15:00 ~1,4, o 17:00 ~2,7. Słońce nadal nie schodzi pod 0,35 (`REG2_3D_SUNZ`).
- Weryfikacja: top-down 3D o 16:00, `REG2_3D_FULLSHOT` z/bez `REG2_3D_NOSHADOWS=1` → różnica pokazuje cienie
  rzucane na jezdnię na wschód od budynków i **czyste dachy** (bez samocieniowania).

**Stan:** 92 modele, 269517 trójkątów, 0 błędów; `upstream_report.py --check` zielone (markery w `miles3d.cpp/.hpp`,
26 patchy w `docs-3d/upstream`).

---

## Tura 148 — rozmiar postaci: skala z referencji typu, nie z klatki; fryzury z linią włosów

Zgłoszenie: „czasem jak odpalam grę postać gracza robi się mniejsza lub większa; trzeba pilnować rozmiarów npc i
innych modeli oraz ich skali względem świata".

**1. Przyczyna (zmierzona).** `ReadPedLook` liczył skalę z wysokości **kształtu klatki, którą gra właśnie rysuje**
(`pSprite->mpVisualShape->mHeight`), a w tabeli sprite'ów `sprite_index` wysokość jest **per klatka**. Zrzut
`REG2_3D_PEDSCALEDBG=1` dla typu peds (3): klatki 0..39 mają 0.16–0.34 komórki (0.16 = ciało na ziemi, 0.25 =
stojąca, 0.31–0.34 = skok/poza z bronią, 0.22 = krok). Wynik był zapisywany w cache typu **na całą sesję**, więc
pierwsza klatka, jaką gra narysowała po starcie, ustalała rozmiar postaci do końca gry — a bywała różna między
uruchomieniami (0.16..0.34 → skala 0.54..1.15).

**2. Poprawka.** `PedReferenceHeight(type)` w `frame3d.cpp`: wysokość **referencyjna** typu z tej samej tabeli —
**moda** wysokości pierwszych 64 klatek (dla `ped_3` = **0.250** komórki, tyle co stojąca klatka). `mScale =
cells / (0.422 * 0.70)` liczy się z niej, nie z klatki; klatka jest tylko fallbackiem, gdy tabela nic nie ma. Skala
jest więc stała w czasie i identyczna między uruchomieniami (log `[render3d] ped look: scale 0.85`). Wszystkie
rodzaje peds mają `mSpriteTypeEnum = ped_3` (`sprite_types_enum`), więc wszyscy dostają ten sam 0.25 → **NPC i
gracz są tej samej wysokości**.
- `kPlayerScale` 0,92 → **1,0** (`kCameraDistance` = 0,63, jak było przy 0,92·0,63=0,685 → ramka kamery trzyma
  komentarz „głowa na środku, stopy na dole").
- **Strażnik skali**: po wyliczeniu skali log `[render3d] ped scale off: …` raz na sesję, gdy ciało wypada poza
  0,30–0,45 komórki (0,422·0,846 = 0,357 ✓ w normie).
- Zrzut z gry: postać gracza z ciemnymi włosami i linią włosów, wielkość jak pedy wokół, `scale 0.85`.

**3. Linia włosów (widoczne przy okazji).** `hood()` w `tools/blender/build_ped.py` brał **jeden** kąt startowy dla
wszystkich pierścieni (0,9 rad od przodu), więc korona nad czołem była goła — krótka fryzura z przodu wyglądała na
łysinę (gracz w domyślnej fryzurze 0). Teraz `t0` może być listą per pierścień: dolne pierścienie zostają otwarte na
twarz (0,9), górne zakręcają do linii włosów nad brwiami (0,24–0,30); poprawione wszystkie 6 zakrywających fryzur
(0 krótka, 1 długa, 2 czapka, 3 buzz, 4 afro, 5 kucyk) — irokez 6 bez zmian. Peds przebudowane (3 buildy), arkusze
`modelsheet --hide` front: włosy widoczne od czoła na każdej fryzurze; w grze gracz domyślnie fryzura 0 z włosami.

**Stan:** 92 modele, 269517 tri, 0 błędów; 3D sound + słuchacz z kamery działają; `upstream_report.py --check`
zielone.

---

## Tura 149 — weryfikacja „przyciętych" witraży (kościół 65,133) i proporcje peds

**1. Witraże w kościele (65,133, płaszczyzna y=133).** Zweryfikowane od danych w górę — **rurociąg 3D nie gubi ani
nie przekłamuje kafla**:
- bloki: lvl 2 `mTop = 0x2cb1 → kafel 177` (x=65) i `0x2cad → 173` (x=66), lvl 3 `0x2ca7 → 167` i `0x2cac → 172`,
  oba `mode 1` (bit 13 = lustro U, tak jak `DrawTopSide` w grze: `kTopSideFlags[1]`), lvl 3 ma `slope 0xFC`
  („slope w bloku wyżej" — a bloku na lvl 4 nie ma, więc traktowane jak płaskie);
- `REG2_3D_TRIDUMP`: na tej ścianie jest dokładnie **8 trójkątów** (jeden przebieg na ścianę, właściwe kafle,
  `alpha 1` dla 167/177) — nie ma drugiej warstwy ani zdublowanego kafla;
- `REG2_3D_PICK` na ciemnym fragmencie łuku: punkt (65.74, 133, 3.41) → `uv (16.73, 37.81)` kafla 167, a texel
  kafla w tym miejscu (odczytany z `REG2_3D_TILESHOT=167`) to (167,155,139), po oświetleniu (130,120,105) = piksel
  na zrzucie. Sampling zgadza się co do texela;
- **przyczyna wyglądu jest w samej sztuce**: witraż to kolaż 4 kafli (167 + 172 / 177 + 173), z ukośnym szwem
  malarskim w środku (składanka `167 nad 177` daje dokładnie ten „przecięty" obraz); gra z góry ten sam szew ma,
  ale go maskuje: **projekcja izometryczna rysuje 1 poziom ściany na ~1,41 komórki w pionie** (pomiar na zrzucie
  2D: okno 115–120 px szer. na 240 px wys. przy ~80 px/komórkę, czyli ~90 px na poziom = 64·√2), a widok 3D rysuje
  ścianę 1:1 (1 poziom = 1 komórka mapy) → ten sam kafel jest w 3D ~1,4× niższy, więc skośny szew wzoru wychodzi
  na wierzch i okno wygląda „przycięte". Nic w danych ani w shaderze nie jest ucięte; to różnica proporcji
  projekcji (nie ruszam geometrii ścian bez decyzji — zmiana proporcji pionowej ścian zmienia wygląd całego miasta).

**2. Narzędzia diagnostyczne (nowe):** `REG2_3D_TILESHOT=<kafel[,kafel…]>` — zrzut sztuki kafli do PPM (paleta
z `PalEntry::mRaw`, offset za `m565`/`mRgba`), `REG2_3D_WALLDBG=<x0,y0,x1,y1>` — dla każdej ściany patch-ki: słowo,
kafel, tryb, slope, ile geometrii dał capture i czy bake dodaje ścianę. Oba zostają w buildzie, koszt zerowy bez env.

**3. Proporcje peds („zakolak").** `tools/blender/build_ped.py`: klatka piersiowa szersza (pół szer. 0,050 → 0,0545,
a biodra węższe 0,0492 → 0,0484), talia mocniej ścięta (0,0422 → 0,0412), głowa mniejsza (promień czaszki 0,0325 →
0,0305 ≈ 1/7 wzrostu, było ~1/5,4). Model: 2102 tri bez fryzur, `modelsheet` front/bok: wyraźny obrys ramion nad
biodrami, widoczna szyja; w grze gracz: szersza sylwetka, mniejsza głowa, ta sama wysokość (0,357 komórki, skala
0,85 — tura 148).

**Stan:** 92 modele, 269517 tri, 0 błędów; `upstream_report.py --check` zielone.

---

## Tura 150 — GLOBALNIE: ściany w TPP mają dokładnie ten sam kafel co top-down (reguła UV gry, nie własna)

Zgłoszenie: witraż w kościele (65,133) dalej wygląda „przycięty", i to strona renderowania TPP. Polecenie: znaleźć
przyczynę i poprawić **globalnie** (reguła, nie łatanie jednego miejsca).

**Przyczyna (znaleziona od danych).** W `port/src/world3d_bake.cpp` ściany, których gra nie narysowała przy wypieku
(culling projekcji izometrycznej — kościół jest po drugiej stronie kamery), są budowane przez bake i dostają UV z
`TileUv(mode)`: **bit 0x2000 = lustro u, wyższe bity = obrót ćwiartkami**. Ten model jest prawdziwy dla **wieka**
kafle (`TransformTriangleUVs`/`kLidFlags`), ale **nie dla ścian**: gra dobiera flagi z tabeli zależnej od strony
ściany (`MapRenderer::kLeftSideFlags/kRightSideFlags/kTopSideFlags/kBottomSideFlags`, np. dla tych samych trzech
bitów `kTopSideFlags[0] = 0x41`, `kBottomSideFlags[0] = 0x02`) i stosuje `gbh_DrawTile` (`DrawTileImpl`):
obrót z bitów `0x60`, potem flips (`0x08` u, `0x10` v; `0x40` = pół obrotu jako dwa flips). Dla `T`/`B` ściany
„bit 0x2000 = lustro u" daje **dokładnie odwrotne lustro** niż gra (bake `mode 0` = gra `mode 1`): przy kościele
komórki 64 (mode 0) + 65 (mode 1) tworzą w 2D symetryczne okno (lewa połówka lustro + prawa normalna), a w 3D
były lustro/normalnie **zamienione** → dwie połówki tego samego okna złe względem siebie = „przycięty" witraż.
Dodatkowo bake miał własną kolejność narożników ścian (na 3 z 4 stron inną niż gra), więc sam obrót nie wystarczał.

**Weryfikacja reguły na danych gry (nie na oko).** `REG2_3D_TRIDUMP` dostał współrzędne i UV **każdego narożnika**
oraz znacznik `bake` (`REG2_3D_BLOCKDUMP` daje słowa mapy):
- wieka (125750 trójkątów z gry): reguła `kLidFlags` + `DrawTileImpl` = **100 % zgodności**;
- ściany (53333 trójkąty z gry, B/R strony widoczne z kamery): **53333 ok / 0 bad** (poza 66 trójkątami ukośnych
  ścian `draw_triangle`, inny kod);
- po zmianie: ściany budowane przez bake z własnym kaflem: **43895 ok**, reszta to kafle z pustego słowa (tile 0,
  pożyczone — powierzchnie, których top-down nie rysuje) albo bloki o `slope` 0xF0 (kształty ukośne — budowane
  jako płaski czworokąt, też nasza powierzchnia).

**Poprawka (globalna, w jednym miejscu):**
- `kTileFlagsSide[4][8]` = kopie tabel `kLeftSideFlags/kRightSideFlags/kTopSideFlags/kBottomSideFlags`,
  `kTileFlagsLid[8]` = `kLidFlags`, `ApplyTileFlags(flags, uv4)` = transform `DrawTileImpl`,
  `TileFaceUv(side, word, uv4)` = base 0.5..63.5 → tabela po `(word >> 13) & 7` → transform;
- `faces[f].mCorner` w **kolejności gry** (DrawLeftSide/DrawRightSide/DrawTopSide/draw_bottom, gałąź flat);
- ściana płaska (`flatBlock`) używa `TileFaceUv`; ściana rampy (trapez) zostaje przy wzorze od wysokości
  (`v = 63.5 − h·63`) i starym `TileUv`;
- wieka: `TileFaceUv(4, lidWord)` (identyczne z dawnym `TileUv` dla wszystkich 8 trybów — sprawdzone);
- słowo bez kafla (`tile_idx_mask == 0`) → `word = 0` (tryb 0), jak dawniej.

**Efekt:** TPP przy kościele (zrzut 66.5,131.5 yaw 0): okna są pełnymi symetrycznymi witrażami, tak jak w 2D,
łuk i mozaika ciągną się przez obie komórki i oba poziomy. Liczba trójkątów bake'u bez zmian (302996),
`upstream_report.py --check` zielone.

**Nowe w diagnostyce:** `REG2_3D_WALLDBG=x0,y0,x1,y1` (już w turze 149), `REG2_3D_TRIDUMP` ma teraz kolumny
`vax..vcz,ua..vc,nx,ny,nz,tile,alpha,bake` (per narożnik), `REG2_3D_TILESHOT` (zrzut sztuki kafli).

## Tura 151 — modele peds: twarz, ubranie, fryzury

Zgłoszenie: „popraw mi modele postaci, popraw twarze, skórę, dodaj elementy do ubioru, w grze są sprite nawet twarzy
możesz ich użyć, zmiksować i porobić różne warianty. popracuj też nad fryzurami, ta fryzura gracza mi się strasznie
nie podoba".

**Twarz.** Stara twarz to kula z dwoma płaskimi pudełkami (oko i brew) i bryłą nosa z pudełek — z każdej strony poza
przodem czytała się jak maska, a przy wąskiej głowie i tak wychodziła kula. Teraz (`tools/blender/build_ped.py`):
- `head_shell()` — stos przekrojów eliptycznych (wysokość, pół szerokości, pół głębokości, przesunięcie przodu):
  podbródek wysunięty przed szyję, kości policzkowe najszersze, czoło, korona; przekrój **węższy niż głębszy**
  (0,80 s × 0,95 s wobec 1,00 s × 1,00 s wcześniej — głowa przestała być piłką). `loft()` nie nadaje się do tego:
  pierścienie stawia prostopadle do ścieżki, więc przekrój przesunięty do przodu dla brody przechylał następny.
- `skull_at(y)` — odczyt tabeli przekrojów między dwoma pierścieniami; z niego biorą włosy, brew i uszy, zamiast
  zgadywać promienie.
- oczy: gałka (`ped_eye`) + tęczówka (`ped_iris`) + źrenica pod powieką (płaszcz skóry nad górną połową oka) +
  brew (`ped_hair`); gałka stoi ~1 mm przed skórą, bo twarz jest zamkniętą skorupą bez oczodołu — oko schowane w niej
  byłoby po prostu niewidoczne,
- nos: loft od nasady (0,050 s) przez szczyt (0,080 s) do podstawy (0,090 s), szerszy w x, wąski w z; nozdrza
  (`ped_lip`) pod szczytem,
- usta: górna i dolna warga (`ped_lip`) po łuku szczęki + ciemna linia ust (`ped_hair`) — mniejsze niż w pierwszym
  podejściu (pół szerokości 0,20 s), bo wargi 0,30 s czytały się jak otwarte usta,
- uszy: spłaszczone kule na bokach, wystające ~2 mm.

**Nowe materiały i ich kolory.** `ped_lip`, `ped_iris`, `ped_buckle`, `ped_sole` dopisane do `MATERIALS` /
`MATERIAL_BASE`; w `models3d_draw.cpp` (gałąź `mKind == 1`) są **odcieniami slotów pedsa**: warga = skóra (slot 2)
ściągnięta w ciemność i w stronę czerwieni (`0,42·luma + 0,52·kolor` z poprawkami), tęczówka = włosy (slot 3) × 0,85,
podeszwa = but (slot 4) × 0,45, guziki i klamra = mosiądz. Więc jedna twarz nie dostaje ust innego człowieka.
`tools/modelsheet.py` ma te cztery nazwy w `MATERIAL_COLOURS`.

**Ubranie.** Kołnierzyk: `hood()` (ten sam łuk co włosy) wokół szyi, otwarty z przodu (t0 0,66), z dwoma końcami
przy szyi (`box(..., tilt=)` — nowy parametr `box()` obraca płytkę o pion); plisa na pierś z czterema guzikami,
klamra pasa (mosiądz), mankiety rękawów, zawinięte nogawki (szerszy pierścień nad butem), podeszwy (płyta pod butem,
szersza od cholewki). Szyja: promień 0,021 → 0,0175 na górze, bo przy 0,021 była **szersza niż żuchwa** i podbródek
stał w niej ukryty — twarz nie miała szczęki.

**Fryzury (9 zamiast 7).** Każdy styl to `hood()` po przekroju czaszki: `hair_ring(y, k)` = `skull_at(y)` × k, a `t0`
na pierścień to linia włosów (tył głowy przy karku → przód nad brwiami). `hood()` dostał wystające `t1`: bez `t1`
łuk domyka się symetrycznie (`2π − t0`); stałe `t1 = 5,38` przy liście `t0` zostawiało **52° wyłomu** z prawej
strony (skóra korony wychodziła przez włosy — złapane testem promieni w dół po siatce; znaleziony i usunięty).
Style 0..8: 0 krótka (gracz), 1 długa z masą na karku, 2 czapka z daszkiem, 3 buzz cut, 4 afro (kula nad koroną),
5 kucyk, 6 irokez (grzebień z płytek na elipsoidzie korony), 7 watch cap (dwa `hood`y: kopuła od ronda w górę i boki
pod rondem), 8 grzywka/mop. Linia włosów musi zostać boku oka: przy t0 = 0,28 na wysokości oczu włosy zakrywały
10 mm oka (`sin(t0)·rx > 15 mm` to warunek, żeby oczy zostały widoczne).

**Brody — warianty twarzy.** Do tego cztery warianty zarostu (`ped_beard_0..3`: golenie, wąs, bródka, pełna broda),
ukrywane jak fryzury (`mBeard`, `strncmp("ped_beard_", 10)`): `frame3d.cpp` bierze ten sam hash adresu sprite'a
o 12 bitów głębiej (`(hash >> 29) % 8`; 0..4 = golenie, 5 = wąs, 6 = bródka, 7 = broda — 5/8 pedsów bez zarostu),
gracz domyślnie 0, `REG2_3D_PLAYERBEARD=<0..3>`. Kolor idzie z włosów tego pedsa (×0,92), więc rudowłosy ma rudą
brodę. Bródka to kula na brodzie, pełna broda to `hood` po żuchwie (kończy się **pod** dolną wargą, żeby usta zostały
ustami) + dwa łaty na policzkach; wąs to osobny loft nad wargą.

**Render/indeks:** `mHair % 9`, widoczność `ped_hair_0..8` (`variant <= 8`), `frame3d.cpp` hash `% 9`,
`REG2_3D_PLAYERHAIR=<0..8>` / `REG2_3D_TESTHAIR=<0..8>`; do tego `mBeard` / `REG2_3D_PLAYERBEARD=<0..3>`.

**Pułapka w narzędziach:** `blender -b --python X.py` **wraca z kodem 0 po wyjątku Pythona**, więc nieudany build
zostawiał w `assets/models` stary `.glb`, a `build_models.py` raportował sukces (tak przeszła pierwsza wersja brody:
`NameError: hair_ring` bo blok był wstawiony przed definicją). `build_models.py` woła teraz Blender z
`--python-exit-code 1`.

**Weryfikacja:** `python3 tools/build_models.py --only ped` (3 buildy), arkusze `tools/modelsheet.py` z
`--hide ped_hair_1,...,ped_hair_8` dla każdego stylu + zbliżenia twarzy (oryginalnie 18, 158, 316 buildy), headless
smoke: `[models3d] 92 models, 274989 triangles, 0 failed`, `upstream_report.py --check`
zielone. Model pedsa: 5084 trójkąty w pliku (9 fryzur + 4 brody, renderer rysuje jedną fryzurę i jedną brodę),
24 materiały.

## Tura 152 — trzy kształty twarzy pedsów

Zgłoszenie: „ok, poproszę" na propozycję dodania 2–3 wariantów kształtu głowy.

**Trzy głowy, wspólna czaszka.** `FACE_SHAPES` w `build_ped.py` = trzy tabele przekrojów + własny nos, nozdrza i
szerokość ust: 0 podstawa, 1 kwadratowa szczęka (żuchwa 0,72/0,55/0,40 zamiast 0,66/0,46/0,26, płaski podbródek,
szerszy i krótszy nos, szersze usta), 2 długa wąska twarz (0,60/0,38/0,22, dłuższa broda −0,0315, dłuższy i węższy
nos, wąskie usta). Od wysokości linii włosów (`−0,012`) w górę wszystkie trzy mają **identyczne** przekroje
(`CRANIUM`), więc 9 fryzur, 4 brody, oczy, brwi i uszy są wspólne i pasują do każdej głowy — inaczej trzeba by
potroić wszystkie włosy. `hair_ring()` liczy przekrój z `skull_at_widest(y)` (najszerszy z trzech), żeby hood nie
wchodził w kwadratową szczękę; linia ust z `face_z(x)` po własnym przekroju żuchwy, więc wargi siedzą na każdej twarzy.

**Materiały i renderer.** Każda głowa ma własną skórę i wargi: `ped_skin_f0..2`, `ped_lip_f0..2` (nazwa nadal zawiera
`ped_skin`/`ped_lip`, więc kolory idą ze slotów pedsa). `FaceShape()` w `models3d_draw.cpp` czyta sufiks `_f<N>` i
pomija trójkąty kształtów, których instancja nie ma (`mFace`, jak `mHair`/`mBeard`); `frame3d.cpp` liczy
`(hash >> 21) % 3`, gracz 0, `REG2_3D_PLAYERFACE=<0..2>`.

**Weryfikacja:** build 3 pedsów, arkusze `tools/modelsheet.py` z `--hide ped_skin_f1,ped_lip_f1,...` (trzy twarze w
przód/3-4/bok) oraz kombinacje twarz×fryzura×broda (1/8/3, 2/8/3, 1/8/2, 2/0/1) — bez przenikania włosów i bród;
headless smoke: `[models3d] 92 models, 278673 triangles, 0 failed`; `upstream_report.py --check` zielone.
Model pedsa: 3816 ścian, 234 KB.

## Tura 153 — Z-Type: przednia szyba na dachu, kształt fastback

Zgłoszenie (ze zrzutem z gry i oficjalnym renderem Zaton B-type): „przednia szyba nachodzi na dach pojazdu, to ten
ciemniejszy łuk, trzeba skrócić dach i dodać prawdziwą szybę przednią"; „chciałbym, aby nasz model wyglądał podobnie";
„to, czego się nauczysz na tym przykładzie, można wykorzystać do innych samochodów".

**Co się działo.** `build_threebox` brał pasma szkła z pomiaru osi sprite'a i stawiał **płaski dach na całym paśmie
`roof`** (dla Z-Type 59..100 = 33 % długości), z tylną szybą 5 wierszy i płaskim bagażnikiem za nią. W sztuce
przednia szyba to **łuk** (na środku wiersze 52..58, przy słupkach do 63), więc pasmo z osi kończy się o 5 wierszy
za wcześnie i górna, gruba część łuku malowała się na przedniej krawędzi dachu. Do tego cały spód sylwetki był
trzybryłowym sedanem, a nie 1940-wym fastbackiem z referencji.

**Poprawka (cofnijmy się do reguły, nie łatajmy jednego auta):**
- `tools/vehicle_types.py`: tabela `BODY_SHAPES` (42 A-Type, 70 Z-Type → `fastback`) + `body_shape(model)`;
  `tools/cars.py` zapisuje `"shape": {"body": ...}` do specu każdego auta.
- `tools/blender/build_car.py` (`build_threebox`), gdy `fastback`:
  - krawędź dachu cofnięta o 14 % długości pasma dachu — dach jest **cięciwą łuku** szyby, więc łuk ląduje na
    skosie szyby, a nie na dachu (to jest „skrócenie dachu" z tego zgłoszenia),
  - za tylną szybą kabina nie kończy się płaskim bagażnikiem: 4 dodatkowe stacje schodzą od tylnej szyby do końca
    nadwozia (spływ fastbacka), szyba = `GLASS` tylko w pasmie `rear_window`, reszta spływu to lakier (paint z planu),
  - nos: wysoka, wąska chromowana atrapa (od zderzaka do wysokości maski przy nosie — nie ponad nią, bo w widoku
    z boku sterczała jak płyta) z trzema pionowymi żebrami i dwa pionowe odbojniki zderzaka,
  - boki szyby (słupki) liczą się do `rear_window_base`, nie do `roof_back` (dłuższe okna boczne w spływie).
- `tools/spritescan.py`: `SpriteParts(..., trust_art=True)` (dla aut z zadeklarowanym kształtem) — sztuka jest
  kształtem, tabela gry tylko dopisuje brakujące pasmo. Powód: na A-Type offset `front_window` z tabeli leży 16
  wierszy przed szybą ze sprite'a; przy domyślnym reconcile model miał **szybę na masce i dach na pół auta**
  (spec: `windscreen [35,39]`, `roof [40,108]`) — teraz `windscreen [51,55]`, `roof [56,108]`.
- Rozważana i **odrzucona** alternatywa: rozszerzanie pasm szkła o test „jaka część szerokości jest szkłem" na
  wszystkich autach. Test skanuje całe 30+ aut z pasmami mierzonymi i zmienia pasma prawie każdemu (Pacifier
  31..36→26..36, Bus 13..25→5..33, Meteor 24..44→12..48) — szum cieni na masce daje „szkło" tam, gdzie go nie ma.
  Dlatego korekta łuku jest cechą kształtu (dach = cięciwa), nie zmiana detektora.

**Weryfikacja:** `python3 tools/build_models.py` (91 buildów), arkusze `tools/modelsheet.py` (z `--plan` i z
malowaniem sprite'a) dla 70 i 42: łuk szyby leży na skosie szyby, dach na paśmie `roof`, spływ na reszcie; sylwetka
boczna to fastback (dach → spływ do tyłu); specy pozostałych aut bez zmian (`0, 8, 11, 41` sprawdzone); headless
smoke: `[models3d] 92 models, 279121 triangles, 0 failed`; `upstream_report.py --check` zielone.

## Tura 154 — Schmidt: drzwi do góry, kształt hypercar, szprychy w kołach

Zgłoszenie: „zajmijmy się modelem Schmidt... po pierwsze on ma drzwi otwierane do góry a nie na bok"; render
referencyjny i skrypt Gemini („nie używaj go na ślepo, zobacz co się przyda faktycznie, i co można też z tej wiedzy
wykorzystać do poprawy pozostałych modeli").

**Skąd wiadomo, że drzwi idą do góry.** Własna sztuka gry: ramki otwarcia drzwi (`atlas_car_open`, dump
`REG2_3D_DUMPATLAS=/tmp/lv9/dump`) rysują panel Schmidta jako **płaski prostokąt odsunięty na zewnątrz, z widocznym
jasnym spodem** (9 × 19 px), a u Romero/Buga/Z-Type jako cienką linię (14 × 6). Miara w `tools/doors.py`
(`measure_door`): krok `outside = changed & ~opaque`, bok prostokąta `out_w`, `out_h`; `lift = out_h > out_w and
out_w >= 5 and area >= 5 * out_h`. Na całej liście flaguje 1, 5, 36, 83 (Wellard, Beamer, Schmidt, Furore GT) —
`lift` ląduje w `doors.json` i `door_art` w specu jako dowód z pomiaru, a **który model naprawdę podnosi drzwi** mówi
tabela `DOOR_SWINGS` (`tools/vehicle_types.py`: 36 = Schmidt) zapisana w specu jako `shape.doors`.

**Render drzwi.** `models3d.hpp`: `Material::mLift`, `models3d.cpp`: czyta `extras.swing == "up"`,
`models3d_draw.cpp`: `GpuMesh::mLift`; dla drzwi podnoszonych `mDoorHinge` to **(x, y)** (zewnętrzna
ścianka i góra drzwi = `mesh.mMax[1]`), `mDoorSide = 1`; w vertex shaderze `uDoorLift > 0.5` → obrót wokół osi z
przez `(x, y)` (`local.x = hx + rel.x·dc ∓ side·rel.y·ds`, `local.y = hy + rel.y·dc ± side·rel.x·ds`, normalna tak
samo), zamiast obrotu wokół pionowego zawiasu (`uDoorAngle` × strona). `build_car.py` stawia `swing = "up"` na
`car_paint_door_<n>` i `car_glass_door_<n>` (szyba jedzie z panelem). `tools/modelsheet.py --doors` robi ten sam obrót
offline. Sprawdzone w silniku: `REG2_3D_TESTCAR=36 REG2_3D_TESTDOORS=1 REG2_3D_YAW=90 REG2_3D_PITCH=-28` → panele
unoszą się na boki jak skrzydła (`/tmp/lv9/shots/schmidt_crop.png`), Romero (`car 0`) dalej otwiera na boki.

**Kształt `hypercar` (Schmidt).** Dotąd „compact/saloon" (pudełko wys. 0,297). Teraz `BODY_SHAPES[36] = "hypercar"`:
wysokość 0,58·szerokości (0,206), `belt` 0,58, `canopy` wymuszone (cała kabina powyżej pasa = szkło), `cabin_top_scale`
0,52 (kroplowy dach), `tub_top_scale` 0,88; splitter z kanardami, dyfuzor + 4 żebra, dwa wydechy (rury), dwie płetwy
z tyłu. Z Gemini wzięte: pomysł przekrojów z garbami nadkoli i kropla kanionu → tu jako `canopy` + wąski dach;
splitter/dyfuzor/płetwy/wydechy jako lista detali; **odrzucone**: PBR-owe materiały (auto maluje sprite przez plan UV),
subdivision/bevel (eksport po grze), skala w metrach, kamera/światło.

**Koła ze szprychami (wszystkie auta).** `wheel()`: pierścień felgi (`RIM`) + 5 szprych + środek zamiast płaskiego
dysku. +19680 trójkątów na wszystkie 79 aut.

**Weryfikacja:** `python3 tools/doors.py --dump /tmp/lv9/dump --out assets/specs/cars/doors.json`,
`python3 tools/build_models.py` (91 buildów), `cmake --build build-3d-linux`, arkusz Schmidta z `--doors`
(`views_car_036_doors.png` — panele poziomo), Romero z `--doors` bez zmian, zrzut z silnika (drzwi uniesione),
headless smoke: `[models3d] 92 models, 298801 triangles, 0 failed`; `upstream_report.py --check` zielone.

## Tura 155 — „dlaczego nie ma cieni w top-downie": przebieg jest, brakuje słońca nad ulicą; chudsze auta (−36% trójkątów)

Zgłoszenie: (1) „dlaczego nie ma cieni w trybie top-down? prosiłem, żeby też tam ten shader nałożyć"; (2) „dalsze
poprawianie modeli pojazdów i optymalizacja geometrii by się przydała".

**1. Cienie w top-downie — shader JEST, od tury 143.** Przebieg nowoczesny rysuje w widoku z góry ten sam
`SceneSunTerm`/`SceneShadow` z rdzenia, a mapa cienia słońca jest renderowana **z top-downu**
(`TopDownLighting` → `SetShadowExtent(26)` → `BeginShadow` → `PortWorld3D::Draw` → `EndShadow`), więc nie trzeba
niczego „nakładać". Dowód z liczb, nie z oka: `REG2_3D_TDSHADOWDBG=1` wypisuje, z czego mapa powstała —
`[tdshadow] box 159 139 sun -0.324 -0.563 0.760 shadeLo 0.500 extent 26 batches 7873 shadow 773/7100`.
Widok z góry (13:00) ma na ulicy **cień = 0**, a dachy i mury dostają 1 (ściany odwrócone od słońca nigdy nie
pytają mapy) — czyli mapa nie jest pusta i nie jest rozjechana.

Skąd więc „brak cieni": widok z góry pokazuje **~6 × 8 komórek** (środek ekranu = `vWorld`, sprawdzone
`REG2_3D_TDSHADOWVIEW=3`), a w tej okolicy cała ulica leży w cieniu budynków. Sprawdzone niezależnie od shadera —
`tools/suncheck.py` (nowe narzędzie) rzuca promienie z trójkątów bake'u (`REG2_3D_TRIDUMP`) w stronę słońca:

| słońce (sin elewacji) | godzina 13:00 — ulica w polu widzenia | godzina 18:00 |
| --- | --- | --- |
| 0,35 (domyślna podłoga `REG2_3D_SUNZ`) | 0 % | 0 % |
| 0,50 | 0 % | 0 % |
| 0,62 | 1,5 % | 0 % |
| 0,76 (13:00) | 6 % | 13 % |
| 0,90 | 43 % | 38 % |

Cień ma ~2,4 komórki (mediana), 90. percentyl ~5 komórek — przy ulicy 6–9 komórek szerokiej i budynkach 1–3
poziomy wyżej **cała widoczna ulica jest w jednym cieniu**. W TPP to samo (ta sama ulica ma w `SHADOWVIEW=1` czerń
na jezdni), tylko widać tam też dachy i dalsze ściany, więc „coś świeci". Żeby cień *wyglądał* jak cień, granica
światła musi przechodzić przez pole widzenia: przy słońcu 0,9 (`REG2_3D_SUNZ=0.9`) jest widoczna w top-downie od
ręki (`/tmp/lv9/shots/top_sunz9.png`). To decyzja o wyglądzie (podniesienie podłogi słońca = krótsze cienie w obu
widokach), więc zostawiona do wyboru, nie zmieniona po cichu.

**Co naprawione przy okazji (zmierzone).** Porównanie shadera z `suncheck`-em na pikselach (13:00, ulica na
poziomie 2): shader meldował **0 %** słonecznych pikseli tam, gdzie promień słońca naprawdę dochodzi (6 %).
Przyczyna: mapa jest rysowana z geometrią odsuniętą tylko 0,04 komórki od powierzchni, a krawężniki w poziomie
mają 0,10 — jezdnia porównywała się z krawężnikiem obok i czytała go jako zasłonę. `SceneShadow` liczy teraz
położenie w mapie **z odsunięciem wzdłuż własnej normalnej** (`world + n*0.07`) — odsunięcie jest w poprzek
powierzchni, nie wzdłuż światła, więc cienie nie skracają się. Zmierzone: błąd średniokwadratowy wobec promieni
spada z 0,058 na 0,052, a w TPP (13:00) jezdnia przy postaci wreszcie ma słońce (średnia różnica klatki 7,3/255).

**Narzędzia i przełączniki (zostają jako narzędzia „dlaczego tu jest ciemno"):**
* `tools/suncheck.py --tridump <csv> --level <n> --box x0,x1,y0,y1 --sun x,y,z` — ile procent podłogi levelu
  dochodzi słońce i jak długi jest cień (rzut promieni w trójkąty bake'u; 1,6 s na całą mapę);
* `REG2_3D_TDSHADOWDBG=1` — z czego powstała mapa top-downu (pudełko, słońce, zasięg, batche w mapie);
* `REG2_3D_TDSHADOWVIEW=<1|2|3>` — 1: kształt/cień/N·L, **2**: głębia z mapy vs głębia odbiorcy (czy mapa trzyma
  tę samą powierzchnię), **3**: pozycja świata w pikselu (x/256, y/256, z/16) — po to, by `suncheck.py` mógł rzucić
  promień z dokładnie tego punktu. Liczby idą teraz do obrazu **bez mnożenia przez sztukę kafla** (wcześniej
  `oColor = t*c`, więc „R=kształt" było kształtem razy tekstura i nie dało się czytać);
* `REG2_3D_SHADOWSHOT` / `REG2_3D_LAMPSHADOWSHOT` — na kontekście **OpenGL ES** (który gra dostaje) nie da się
  odczytać załącznika głębi (`glReadPixels` bierze tam tylko formaty koloru — `GL_INVALID_OPERATION`), więc zrzut
  pisał **białą stronę**, co czyta się jako „przebieg nic nie narysował". Teraz jeden `WriteDepthMap` sprawdza błąd
  i mówi `[render3d] shadow map readback unsupported on this context` zamiast kłamać obrazkiem.

**2. Optymalizacja geometrii aut: −36 % trójkątów, sylwetka bez zmian.** Profil nadwozia miał **jeden pierścień na
każdy zmierzony wiersz sprite'a** (25 dla coupe), a `dense_z(sub=2)` dokładał drugi tyle — 49 pierścieni × 20 quads.
Tymczasem obrys sprite'a jest linią prostą do pół piksela: `simplify_profile()` (Ramer–Douglas–Peucker na (z, pół
szerokości), tolerancja 0,004 komórki ≈ pół piksela) zostawia z 25 stacji średnio **44 %** (na 83 autach: 4067 → 1741),
a `dense_z` dogęszcza teraz **tylko** w zasięgu łuku nadkola (łuk jest wycinany kołem w środku ścianki — tam gęstość
jest potrzebna). Drugi profil — **wysokość dachu** — jest liczony osobno (`dense_z(top_of=…)`): bez tego van/bus
tracił zaokrąglenie szyby i dach wychodził klinem (Ambulance 34: przód z 3254 na 1272 trójkątów, ale sylwetka jak
stara — plan IoU 0,991 bez zmian).

| | przed | po |
| --- | --- | --- |
| wszystkie modele | 298 801 | **190 467** (−36,3 %) |
| auta (83) | 276 594 | 168 260 (z `top_of`: peds 19 044, drzewa/obiekty 3 163) |
| Romero 0 | 4102 | 2386 (plan IoU 0,976) |
| Schmidt 36 | 3988 | 2752 (plan IoU 0,929) |
| A-Type 42 | 4230 | 2796 (plan IoU 0,964) |
| Ambulance 34 | 3254 | 1272 (plan IoU 0,991) |

Weryfikacja: `modelsheet.py --only …` na starym i nowym `assets/models` — `plan_iou` identyczne co do tysięcznej,
różnica obrazów 0,03–0,27/255 (Ambulance 0,27: zaokrąglenie szyby), 83 buildy bez błędu,
headless smoke: `[models3d] 92 models, 190467 triangles, 0 failed`, `upstream_report.py --check` zielone.

**Następna tura (ustalone z użytkownikiem 16.12): cień w top-downie ma być WIDAĆ po odpaleniu gry i mają go rzucać
sprite'y.** Użytkownik odpalił grę (domyślne 18:00) — „cieni nie było", co zgadza się z pomiarem: przy podłodze
słońca 0,35 cała widoczna ulica jest w cieniu, więc nie ma czego pokazać. Do zrobienia:
1. **top-down: cień widoczny w domyślnych warunkach** — albo podłoga słońca wyżej (`REG2_3D_SUNZ`, 0,9 daje 38 %
   słonecznej ulicy), albo — lepiej — cień z małych obiektów (niżej), bo one rzucają krótkie cienie nawet przy
   niskim słońcu;
2. **sprite'y rzucają cień** (dekoracje otoczenia: siatki, kraty, płoty, latarnie, drzewa, znaki, ławki) — dziś
   przebieg głębi top-downu (`TopDownLighting`) rysuje **tylko** `PortWorld3D::Draw`, więc bloki świata; żaden
   sprite/model dekoracji nie trafia do mapy. W TPP modele drzew/krzaków idą do mapy przez `PortModels3DDraw::Draw`,
   ale top-down rysuje sprite'y gry, więc cień musi powstać z **kwada sprite'a z alpha-testem** (jak `uAlphaTest`
   w przebiegu świata) — **światło ma przechodzić przez przezroczyste części** (siatka, krata, prześwity korony),
   czyli obrys z alfy sztuki (`tools/atlas.py`, kanał A sprite'a), a nie cały prostokąt.
3. Do sprawdzenia przy tym: sprite odbiorca też ma brać cień (shader sprite'ów w top-downie), nie tylko kafel.
Do wyboru później: peds — 3 modele po 6348 trójkątów, z czego większość to 9 fryzur i 4 brody w jednym meshu.

## Tura 156 — cień w top-downie od razu widoczny, sprite'y rzucają cień z testem alfy; animacje broni, ciosu, rzutu, skoku przez auto

**1. Cień w top-downie w domyślnych warunkach (dokończenie tury 155).** Zmierzone `tools/suncheck.py` na pudełku
`156,162,136,142` (poziom 2): przy dawnej podłodze `sMinSunZ = 0,35` słonecznej jezdni było 18,4 % w południe, 8,0 %
o 13:00 i **0 %** o 15:00–18:00 — cała widoczna ulica leżała w cieniu budynków, więc shader nie miał czego pokazać.
Podłoga słońca w `SunForState` (`frame3d.cpp`) to teraz **0,78** (nadal `REG2_3D_SUNZ`): 18,4 % / 13,8 % w dzień,
12,6 % o 15:00–18:00. Zrzuty domyślne (`REG2_3D_FULLSHOT`, bez `HOUR` i `SUNZ`): cień budynku i bramy czyta się na
ulicy od razu, o 12:00 i o 18:00 (`tdshadow box 159 139 sun … 0.780`).

**2. Drugi powód braku cieni: pełny ambient wyłączał cały nowoczesny shader.** W `gbh_api.cpp RenderVerts`
`lit = (flags & FLAG_LIGHTING) && (!fullAmbient || …)`, a w dzień `SetAmbient` daje 255 → `lit=false`,
`perPixel=false`, a słońce, cień i woda liczą się tylko w `if (uPerPixel != 0 && vLit > 0.5)`. Teraz przy włączonym
`mPerPixelLighting` ścieżka `lit` zostaje otwarta także w pełnym ambientcie (hunk oznaczony
`reG2-3D (docs-3d/UPSTREAM-3D.md)`). Po tej poprawce `REG2_3D_TDSHADOWVIEW=1` daje prawdziwe kanały (R=kształt,
G=cień, B=N·L), a nie sam ambient.

**3. Sprite'y jako rzucające cień w top-downie.** Nowy moduł `port/renderer/tdsprites.*` (+ `tdsprites_api.hpp` —
mostek bez nagłówków renderera, bo `frame3d.cpp` nie może ich wciągnąć przez kolizję typów z nagłówkami gry):
`HideSprite` w widoku z góry przechwytuje sprite'y z `Sprite::CastsShadow()` (piesi, auta, obiekty z `mHasShadows` —
płoty, kraty, dekoracje) jako karty (środek, `SpriteZ` = warstwa z `RoundZToLayer`, kąt, `mpVisualShape` w/h,
tekstura alfa z nowego `port_ResolveAlphaTexture()` w `gbh_api.cpp`). `Commit()` zwraca hash zbioru kart — mapa
cienia przerysowuje się też, gdy sprite'y się zmienią (hash w statyku obok „box/sun moved"). `DrawShadow` rysuje
karty do mapy słońca programem z `LIGHT_GLSL`, z **testem alfy** (`textureLod(uTex, vUv, 0).a < 0.5 discard`), więc
światło przechodzi przez przezroczyste części siatki/kraty. Odbiorcy (kafle i sprite'y) są w tym samym przebiegu
cienia, bo poprawka `lit` włącza dla nich nowoczesny shader także w dzień. Weryfikacja: `REG2_3D_TDSHADOWVIEW=1`
z `REG2_3D_TDNOSPRITES=1` vs domyślnie na 13:00/`SUNZ=0.9` — G różni się o 495 pikseli w obrębie karty gracza;
`[tdshadow]` loguje teraz `sprites N`. Nowe przełączniki: `REG2_3D_TDNOSPRITES=1`.

**4. Miotacz ognia, granaty i mołotowy w TPP — sprawdzone w silniku.** Doszedł przyrząd testowy w `frame3d.cpp`:
`REG2_3D_GIVEWEAPON=<typ>` (`Player::AddWeaponWithAmmo` + `mCurrWeaponIdx`), `REG2_3D_FIRETEST=<on>:<off>`
(DIK_LCONTROL), `REG2_3D_JUMPTEST=<on>:<off>` (DIK_SPACE), `REG2_3D_WPNTEST=1` (log `[wpntest]`: broń, `attack`,
stan/animacja/klatka, `reload`, `throwCharge`, `top/col/jumpover`, instancje). Wyniki:
* **miotacz ognia (8)** — `state 7` (Firing), `bAttacking=1`, płomień rośnie z 1 do ~21 instancji (segmenty
  `code_obj2_8` idą przez `HideSprite → addBillboard`), widać strumień przed postacią, ręce z bronią dwuręczną w
  pozie celu; odrzut: brak `mReloadTimer` → ciągłe drganie 0,38+0,14·sin(35t) gdy spust trzymany;
* **mołotow (4)** — ładowanie rośnie `GetThrowCharge() 6→14`, puszczenie w klatce ~48: `Punching_4` klatki 1–5,
  `reload 4`, butelka leci jako billboard, potem `code_obj2` ogień/płomienie i światło (sprites 2→11);
* **granat (5)** — to samo ładowanie i rzut (`Punching_4`, `reload 4`), granat jako billboard obiektu;
* zwykły strzał (pistolet 0): `mReloadTimer` 0→20 w klatce strzału (i 1→20 przy drugim), odrzut łapany jako wzrost
  licznika; łuski/błysk (`sprites 3→8`) to billboardy `gun_fx`/`shot_flash` — działają.
Rzeczy do ewentualnej dalszej pracy: brak modeli broni w dłoni (jest poza, nie przedmiot), płomień miotacza w
widoku z przodu zasłania postać (także w oryginale).

**5. Animacje peds: broń, cios, rzut, odrzut, skok i skok przez auto.** `JointAnim` w `models3d_draw.cpp` ma klasy
broni (1 pistolet, 2 dwuręczna, 3 rzucana), `punch` (postęp `Punching_4`), `recoil`, `attack`; `Instance` i `AddPed`
dostały `mPunch`/`mRecoil` (domyślnie -1/0 — stare wywołania bez zmian). `frame3d.cpp` czyta to z gry:
`mAnimationState == Punching_4` → `punch = (frame+0.5)/8`; `mSelectedWeapon->GetWeaponType()` → klasa (molotow/granat
= rzucana, lista dwuręcznych jak wcześniej); `bAttacking` → `attack` (przy ładowaniu rzutu `GetThrowCharge()>0`
podnosi rękę); `recoil` z per-ped trackera skoku `mReloadTimer` (SMG/silence/flamethrower 0,45, reszta 1,0; zanik
6,5/s wg `SDL_GetTicks`, clamp dt 0,2 s; miotacz/shocker drgają). Skok: `jump = clamp((mAnimationFrame+1)/9)`
(gra odtwarza klatki 0..8), a **skok przez auto** to `mForceTopLayer || mCollidedEntityType == 1` (kolizja z autem)
— `mJumpOverTimer` usunięty z warunku, bo otwiera też zwykły skok przy ścianie/skrzyni. Sprawdzone w silniku
filmami `REG2_3D_FULLSHOT_EVERY`: cios (`Punching_4`, ramię wyprowadzone), pistolet/strzał z odrzutem, skok
(`state 15`, `Jumping_5`, klatki 1–7), mołotow/granat (rzut = `Punching_4`). `tools/pedpose.py` zaktualizowane do
nowego `JointAnim` i nowych trybów (`punch`, `throw`, `gun1`, `gun2`, `throwwalk`, `recoil`, `run`) — paski offline
zgadzają się z prototypem; w `frame3d` test modelu ma `REG2_3D_TESTPUNCH`, `REG2_3D_TESTRECOIL`, `TESTWEAPON=3`.

**Weryfikacja:** `cmake --build build-3d-linux`, hidden smoke `[models3d] 92 models, 190467 triangles, 0 failed`,
`python3 tools/upstream_report.py --check` zielone (marker `lit` przesunięty bliżej hunk-a, ledger `gbh_api.cpp`
69→85 linii, nowe pliki `tdsprites.*`, `scene_shader.*`, `lighting3d.*`). Zrzuty i paski w `/tmp` (do sprzątania).

## Tura 157 — dlaczego cienie w 3D są rozmyte i mniej szczegółowe niż w top-downie: kaskada bliska słońca + sprite'y w przebiegu głębi 3D

**Zgłoszenie użytkownika:** top-down cienie są dobre (pojedyncze prześwity ok), w 3D są w tych samych miejscach, ale
bardziej rozmyte i mniej szczegółowe. Zweryfikowane — dwie przyczyny, obie w kodzie i obie zmierzone.

**1. Ta sama mapa 4096, ale 5× szersze pudełko w 3D.** `SceneShadow` w `scene_shader.cpp` jest wspólny dla obu
widoków i ma ten sam 5×5 PCF (próbki co 1,25 texela, obrót na piksel). Top-down ustawia `SetShadowExtent(26)`
(`kTopDownShadowExtent`), a 3D zostawia domyślne 130 (`kShadowExtent`). Bok pudełka: 52 vs 260 komórek → texel
**1,27 cm vs 6,35 cm**, promień PCF ~4,5 cm vs ~22 cm. Na bliskim planie w 3D (4 komórki od kamery, 1440p, FOV 1,05)
texel 6,35 cm to ~22 px, więc rozmycie krawędzi sięgało ~200 px — stąd „ten sam cień, tylko miękki". (Zmierzone
`tools/`-nie, czysta arytmetyka: `2·extent/4096`; obraz: `REG2_3D_NONEARSHADOW=1` vs domyślny, 854 tys. pikseli
różnicy w widoku TPP z `PITCH=-0.65`, a `NONEARSHADOW` daje obraz praktycznie identyczny z przed-zmianowym: 474 px,
to resztki animacji/sprite'ów.)

**2. Przebieg głębi 3D pomijał sprite'y.** `models3d_draw.cpp` rysował `sSpriteProgram` tylko przy `!shadowPass`,
więc obiekty-dekoracje (te, które w top-downie rzucają cień przez `PortTdSprites`, jeśli `CastsShadow()` jest
prawdziwe) w 3D nie rzucały nic. Doszło: karta sprite'a w `uShadowPass` jest teraz **pionową kartą pod kątem
sprite'a** (`uAngle`, lokalne +X = (cos, −sin) jak `RotateByAngle`) z testem alfy `texture(uSheet,vUv).a < 0.4 →
discard`, zamiast billboardem kamery. `AddSprite(..., castsShadow)` bierze `Sprite::CastsShadow()` z gry (spójnie z
top-downem), dekale `mFlat` nie rzucają. Pas lampy też dostaje karty (wcześniej rysował sprite'y w trybie widocznym z
`uShadowPass = 0` — teraz ma własny, poprawny przebieg).

**Poprawki:**
* `pass3d.cpp/.hpp`: druga mapa słońca 4096 — `BeginShadowNear`/`EndShadowNear`/`ShadowNearPass`/`ShadowNearTexture`,
  pudełko `kNearShadowExtent = 24` komórek w bok, zakres głębi ±44 (lepsza precyzja), ten sam kierunek/środek co
  mapa daleka (`SetShadowLightBasis` wydzielone). Wspólne `LightUniforms` mają nowe: `uLightNearExtent`,
  `uLightNearDepth`, `uShadowNearMap` (**jednostka 7** — jednostki 5 i 6 w top-downie należą do siatki świateł),
  `uShadowNearTexel`. `UploadLight` włącza bliską mapę tylko,
  gdy `ShadowExtentCells() > 48` (czyli w 3D; top-down zostaje na jednej mapie). W trakcie przebiegu bliskiego
  `ShadowExtentCells()` zwraca 24 — kulling `world3d` i `ProjectLight` (przez `UploadLight`) same przechodzą na
  bliskie pudełko.
* `scene_shader.cpp`: `ShadowCoordAt` + `ShadowTaps(sampler2D, ...)` (jeden kod PCF dla obu map, `textureLod(...,0)`),
  `SceneShadow` liczy daleki cień i miesza bliski wagą `1 − smoothstep(0.80, 0.96, edgeNear)` — środek pudełka
  ma gęstość top-downu, brzeg płynnie wraca do mapy dalekiej. `gShadowDbg` i widoki `TDSHADOWVIEW` bez zmian
  (top-down nie ma bliskiej mapy — `uShadowNearTexel = 0`).
* `models3d_draw.cpp/.hpp`: `Instance::mSpriteShadow`, `AddSprite(..., bool castsShadow = true)`, pionowa karta w
  `kSpriteVS` dla `uShadowPass > 0.5`, przebieg sprite'ów także w `shadowPass`/`lampPass` z alfa-testem, bindowanie
  `ShadowNearTexture` na **jednostce 7** w programach modeli/sprite'ów; `world3d.cpp` binduje jednostkę 7,
  a `gl_renderer.cpp` (top-down) w ogóle nie dotyka tej jednostki — jednostki 5/6 to w top-downie siatka świateł
  (`kLightCellUnit`), więc wcześniejsze bindowanie bliskiej mapy na 5 nadpisywało światła. `REG2_3D_NOSPRITECASTERS=1`
  wyłącza karty (do porównania).
* `frame3d.cpp`: po mapie dalekiej woła `BeginShadowNear(focus)` + `PortWorld3D::Draw` + `PortModels3DDraw::Draw` +
  `EndShadowNear`; `REG2_3D_NONEARSHADOW=1` pomija kaskadę, `REG2_3D_NEARSHADOWSHOT=<pgm>` zrzuca jej mapę (desktop).

**Weryfikacja w silniku (hidden, `sz:wil`, 12:00, 1024×768 logical / zrzut 2560×1440):**
* top-down **piksel w piksel ten sam** co przed zmianą (diff 0 na `td_now.png` vs `td_new.png`) — kaskada bliska nie
  rusza top-downu;
* TPP `PITCH=-0.65 CAMDIST=4`: `REG2_3D_NONEARSHADOW=1` vs domyślny → 854 419 zmienionych pikseli; na porównaniu
  widać ostrą krawędź cienia budynku w prawym górnym obszarze (nowy) vs rozmytą (stary); `NONEARSHADOW` vs zrzut
  sprzed zmian = 474 px (praktycznie identyczne, więc poprawa to kaskada, nie inne zmiany);
* sprite'y w 3D: `REG2_3D_SPRITES=1` (podstawia sprite'y za modele), `HOUR=9` (postać w słońcu), `PITCH=-0.65`,
  `NOSPRITECASTERS=1` vs domyślny → 24 762 px różnicy w pasie cienia pod sprite'em gracza; przy 12:00 gracz stoi w
  cieniu budynku więc różnicy nie ma (sprawdzone: 0 px), a przy `SPRITECASTBIG` (tymczasowo ×8) karta rzuca cień
  poprawnie; shadery kompilują się bez błędów na GLES offscreen;
* wydajność (`GTA2_PRESENT_LOG`, offscreen): mediana klatki 3,49 ms z kaskadą vs 3,46 ms bez — w tym środowisku w
  granicach szumu (2 mln trójkątów, 4096²); na GPU z prawdziwym sprzętem drugi przebieg to ~773 batchy (pudełko ±24
  wycina resztę), więc spodziewany koszt rzędu ułamka ms;
* `REG2_3D_SHADOWSHOT`/`NEARSHADOWSHOT` na tym kontekście: `readback unsupported` (GLES), dlatego weryfikacja
  przez widok `SHADOWVIEW=1`/porównanie obrazów i log `[sprcast]` (tymczasowy, usunięty przed commitem).

**Pliki:** `port/renderer/pass3d.cpp/.hpp`, `port/renderer/scene_shader.cpp`, `port/renderer/models3d_draw.cpp/.hpp`,
`port/renderer/world3d.cpp`, `port/renderer/gl_renderer.cpp` (marker `reG2-3D` już był — bez nowych hunków
upstream), `port/src/frame3d.cpp`, `docs-3d/README-3D.md`. Testy: hidden smoke `[models3d] 92 models, 190467
triangles, 0 failed`, top-down/TPP/noc, `upstream_report.py --check` zielone. Pliki testowe `/tmp/lv3` usunięte.

## Tura 158 — kolizja kamery TPP ze ścianami, prześwity w cieniu (pchnięcie castera wzdłuż normalnej), bliska mapa na jednostce 7

**Zgłoszenia użytkownika:** (1) kamera w 3D wchodzi pod/za tekstury — powinna się zamiast tego zbliżać do gracza;
(2) po dodaniu kaskady bliskiej zostały drobne prześwity w cieniu, zwłaszcza przy samych ścianach; sprawdzać
w widoku top-down, żeby widzieć źródło i koniec cienia (poprzednie zrzuty 3D były nie tych ścian).

**1. Kamera TPP nie wchodzi w geometrię (`frame3d.cpp`).** `Clearance()` idzie od punktu patrzenia w tył wzdłuż
`-fwd` z krokiem `kCameraStep = 0,05` komórki i promieniem `kCameraRadius = 0,16`: `CameraBlocked(p)` sprawdza
`IsSolidAt` w punkcie i w 6 sąsiadach osiowych przesuniętych o promień. Zwracana odległość to `min(ządana,
dozwolona)` liczona od pierwszego trafienia w ścianę — **bez podłogi 0,45**, która wypychała kamerę w ścianę.
`BuildCamera` zapisuje `sCameraDistanceNow` (globalny `kCameraDistance` dalej jest wartością domyślną), a dolny
limit wysokości oka zmieniony z `feet + 0,3` na `feet + 0,06`. W `HideSprite` gałąź gracza: gdy
`sCameraDistanceNow < kPlayerHideDistance = 0,30`, model gracza jest chowany (first-person przy ścianie/podłodze).
`REG2_3D_CAMDBG=1` loguje w `PresentTpp` co 15 klatek `[camdbg] distance/wanted/eye/focus`.

*Testy (hidden, `sz:wil`):* start w `159.5,139.5`, `YAW=π` (ściana za plecami), `CAMDIST=3` → `distance 0.30`
(stara podłoga 0,45 wbiłaby kamerę w ścianę), oko `y=139.80`; `YAW=0` w otwartym → 3,00; `PITCH=0.8`,
`CAMDIST=1.0` → 0,25 (oko z=2,19, nie schodzi pod podłogę); domyślne `CAMDIST=0.63` na starcie → 0,60 (ściana w
promieniu); `WALKTEST=150` klatek → 0,60 stabilnie; zrzut przy ścianie (`cam_wall.png`) czysty, gracz schowany
poniżej 0,30.

**2. Bliska mapa cienia nie może siedzieć na jednostce 5.** Top-down trzyma na jednostce 5 siatkę świateł
(`kLightCellUnit`, a 6 to indeks komórek; 2/3 AO, 4 okluzja, 0 kafle, 1 cień). Bindowanie `ShadowNearTexture` na 5
w `pass3d.cpp`, `models3d_draw.cpp`, `world3d.cpp` i `gl_renderer.cpp` nadpisywało światła; przeniesione na
**jednostkę 7** (wolna w obu widokach), a `gl_renderer.cpp` w ogóle przestaje dotykać tej jednostki. Top-down po
zmianie jest piksel w piksel ten sam co baseline.

**3. Debug `REG2_3D_SHADOWVIEW` na ścianach.** W `world3d.cpp` gałąź `uShadowView` odwraca normalną do oka
(`if (dot(sn, uEye - vWorld) < 0.0) sn = -sn;`), więc widok cienia działa też na ścianach, nie tylko na podłodze.

**4. Prześwity przy ścianach — przyczyna i poprawka (`world3d.cpp`).** Sprawdzone w top-downie: harness z
`REG2_2D_SELFTEST` (200 klatek na przystanek, żeby kamera gry zdążyła dojechać) i `REG2_3D_TDSHADOWVIEW=1` na starcie
`159.5,139.5`, 12:00. W masce cienia (`tdmask_0000.png`, 2560×1440) widać było **pionowe pasy częściowo oświetlone
w środku pełnego cienia** (x≈663–688, y≈973–1145: max G 181 przy tle 61; drugi pas x≈177–209, y≈1094–1142: max 181).
Ten sam pas był widoczny w 3D TPP (widok z góry na `156.3,141.2`). Przyczyna: przebieg głębi słońca w
`kVS` (`world3d.cpp`) pchał każdą powierzchnię `aPos + aNrm * 0.04` — ściana przesuwała się w bok o 4 cm od
krawędzi podłogi i narożnika, otwierając **szczelinę przy stopie ściany**, przez którą wpadał cienki promień słońca.
Pchnięcie pochodziło z czasów, gdy słońce mogło zejść do wysokości 0,35 (grazing); teraz `sMinSunZ = 0.78`
(tura 156), więc nie ma czego naprawiać. Ustawione `shadowPos = aPos` (bez pchnięcia).

*Weryfikacja:* top-down cień (settle 200, 12:00): pas x≈663–688 `maxG 181 → 98`, średnia `119,4 → 61,1` (tło cienia);
drugi pas `181 → 91`; pełny obraz lit: 130 292 px różnicy, z tego 99 782 jaśniejsze i 30 654 ciemniejsze — zmiany
siedzą na krawędziach cieni (delikatne przesunięcie o 0,04), brak ciemniejszych plam/acne na dachach. 3D TPP:
widok `156.3,141.2` (ten sam, gdzie pas był widoczny): 138 697 px różnicy, pas **zniknął** (cień ciągły); widok
ściany w `159.5,139.5` (`PITCH=-0.5`): 328 528 px, zmiany tylko wzdłuż krawędzi cieni i pasów poręczy, 12 376
ciemniejszych. Top-down 15:00: 127 355 px, 106 461 jaśniejsze / 20 894 ciemniejsze (ten sam wzór — krawędzie,
bez acne). Widok 3D z góry na dachy (`TOPDOWN3D`, dystans 12): dachy czyste, bez samocieniowania.
`REG2_3D_SHADOWVIEW=1` blisko vs `REG2_3D_NONEARSHADOW=1`: kaskada bliska ostra, daleka rozmyta jak w turze 157.

**Pliki:** `port/src/frame3d.cpp`, `port/renderer/pass3d.cpp`, `port/renderer/models3d_draw.cpp`,
`port/renderer/world3d.cpp`, `port/renderer/gl_renderer.cpp`, `docs-3d/STATUS-3D.md`, `docs-3d/README-3D.md`.
**Weryfikacja:** `cmake --build build-3d-linux`, hidden smoke `[models3d] 92 models, 190467 triangles, 0 failed`,
`python3 tools/upstream_report.py --check` zielone (bez nowych hunków upstream). Pliki testowe `/tmp/lv3` usunięte.

## Tura 159 — auta w top-downie rzucają cień modelem 3D zamiast karty sprite'a

**Zgłoszenie użytkownika (zrzut z top-downu, 15:xx, jezdnia z żółtym i fioletowym autem):** cienie samochodów są
dziwne — poszarpane, „poskładane" plamy zamiast kształtu auta; prośba: symulować je tak, jakby były modelami 3D.

**Przyczyna.** W top-downie `HideSprite` (gałąź `!tpp`) zapisywał każdy cień do `PortTdSprites` jako **pionową
kartę** sprite'a (`mWidth x mHeight` z `mpVisualShape`, test alfy). Dla auta sprite jest widokiem z góry: karta
o wysokości sprite'a, rzucona w słońce, daje stos wierszy tekstury → schodkowy, prostokątny klocek zamiast
sylwetki auta (widać na jezdni, bo cień jest długi i na czystym tle).

**Poprawka.**
* `models3d_draw.hpp/.cpp`: nowy typ `CarShadow` (model, pozycja, skala, kąt, plan z tabeli gry, `mDamage`,
  `mDamageBits`, `mDoors[4]`) i API jak w `PortTdSprites`: `BeginCarShadowCapture`, `CaptureCarShadow`,
  `CommitCarShadows` (hash pól — zmiana auta/przesunięcie/otwarcie drzwi przerysowuje mapę), `ClearCarShadows`,
  `CarShadowCount`, `DrawCarShadows(gl)`. Rysowanie idzie **tym samym programem modeli** co widok 3D: w środku
  `BeginShadow` `uShadowPass` robi z niego przebieg głębi, więc model ma drzwi, wgniecenia i plan auta; instancje
  są tylko na czas rysowania podmieniane w `sInstances` (top-down czyści `sInstances` co klatkę, dlatego lista
  casterów żyje osobno).
* `frame3d.cpp`: w `HideSprite` (top-down) auto z modelem (`PortModels3D::FindCar`) trafia do
  `CaptureCarShadow` zamiast karty sprite'a (drzwi i plan czytane przez nowe pomocnicze `ReadCarDoors` /
  `ReadCarPlan`, te same co w gałęzi TPP — gałąź TPP używa teraz tych funkcji). Auto bez modelu albo
  `REG2_3D_SPRITES=1` wraca do karty. `TopDownLighting`: `CommitCarShadows()` obok `Commit()` sprite'ów, hash aut
  wchodzi do warunku przerysowania mapy (`castersMoved`), w przebiegu słońca po `PortTdSprites::DrawShadow` woła
  `PortModels3DDraw::DrawCarShadows(gl)`; `REG2_3D_TDNOCARMODELS=1` pomija modele aut (porównanie), a w gałęzi
  TPP/klasycznej czyści listę casterów. `TDSHADOWDBG` dopisuje `cars M`.
* `README-3D.md`: opis zachowania + przełącznik `REG2_3D_TDNOCARMODELS=1`, `TDSHADOWDBG` z `cars M`.

**Weryfikacja (hidden, `sz:wil`, `REG2_2D_SELFTEST`, przystanek 156,152 — jezdnia z ruchem, 15:00):**
* `[tdshadow] … sprites 10 cars 4` — cztery auta w mapie cienia jako modele (przed zmianą wszystkie jako karty,
  `cars 0`);
* zrzuty przed/po (ten sam przystanek, 6 waypointów, 120 klatek każdy): cień czerwonego i niebieskiego auta jest
  teraz gładką sylwetką modelu (krótszy, zaokrąglony, zgodny z wysokością auta), zamiast pionowego, schodkowego
  prostokąta; różnica w kadrze jezdni 40 086 px (auta dodatkowo minimalnie przesunięte między przebiegami);
* `REG2_3D_TDSHADOWVIEW=1` na tym samym przystanku: w masce cienia auta mają zwarty, zaokrąglony kształt;
* `REG2_3D_TDNOCARMODELS=1`: `[tdshadow]` nadal `cars 4` w liczniku, ale auta nie są rysowane do mapy;
* brak regresji: hidden TPP smoke `[models3d] 92 models, 190467 triangles, 0 failed`; top-down z resztą sprite'ów
  bez zmian (płoty, latarnie, piesi nadal kartami); czas klatki top-down (offscreen, `GTA2_PRESENT_LOG`):
  p50 7,48 ms z modelami aut vs 7,56 ms bez — w granicach szumu.
**Pliki:** `port/renderer/models3d_draw.hpp/.cpp`, `port/src/frame3d.cpp`, `docs-3d/STATUS-3D.md`,
`docs-3d/README-3D.md`. `python3 tools/upstream_report.py --check` zielone. Pliki testowe `/tmp/lv3` usunięte.

## Tura 160 — kamera nie wchodzi w ściany (kolizja ze słowami ścian, nie tylko z lid)

**Zgłoszenie użytkownika:** „popraw pracę kamery, żeby nie wpadała za ściany i tekstury". Poprzednia poprawka
(tura 158) sprawdzała tylko lid bloku (`mLid & 0x3FF`), a ściany budynków w danych mapy siedzą na blokach z
`mLid == 0`: `mLeft/mRight/mTop/mBottom` mają bit `wall`/`bullet_wall`, a lid jest pusty (np. `(159,136)` poziom 2:
`mLid 0000`, `B 0ca0`; `(156,139)` poziom 2: `L 0c00`, `R 20ad`, slope `c0`). Efekt: w yaw 0 kamera stała 3
komórki na północ **w środku budynku** (ściana z bliska na cały ekran), w innych kierunkach podobnie.

**Poprawka (`frame3d.cpp`, okolice `CameraBlocked`/`Clearance`):**
* kolizja to teraz **elipsoida**: poziomo **0,40 komórki** (szersza niż near plane 0,35 — ściana bliżej niż near
  plane jest obcinana i wygląda jak przejście przez teksturę), w pionie 0,16 (punkt patrzenia jest tylko 0,37 nad
  stopami, więc podłoga pod postacią nie może blokować; pion 0,16 łapie sufity/rampy);
* blok jest bryłą, gdy ma kafelek lid, jest rampą/schodem (`GET_SLOPE_BITS` 1..0xB3) albo blokiem częściowym
  (0xD4..0xF4) — test pudełka komórki;
* ściany to słowa `mLeft/mRight/mTop/mBottom` z `(word & wall) != 0 && (word & flat) == 0` — **także z indeksem
  kafla 0** (`0c00`, `0cc0` itp.; bake pożycza im kafel sąsiada lub najczęstszy, więc geometria istnieje); test
  twarzy jako prostokąta (płaszczyzna + zakres drugiej osi i Z);
* ściany diagonalne (slope 0xB4..0xD0) jako odcinek w komórce (rzut punktu na przekątną + Z), zamiast blokowania
  całej komórki;
* `Clearance()` testuje teraz dokładnie `wanted` jako ostatni krok (bez obcinania do wielokrotności 0,05 — domyślne
  0,63 daje 0,63, nie 0,60);
* `kPlayerHideDistance` 0,30 → **0,50**: gracz chowany, zanim model wejdzie w near plane 0,35 (przy 0,30 znikał
  po kawałku).

**Weryfikacja (hidden, `sz:wil`, `sz:wil` start 159.5,139.5, 12:00, `REG2_3D_CAMDBG=1`):**
* sweep yaw co 45°, `PITCH=-0.18`, `CAMDIST=3` (przed → po): yaw 0: 3,00 (kamera w budynku, sam mur) → **1,10**
  (widok placu z postacią); 45°: 3,00 → **1,55**; 90°: 3,00 (mur na pół ekranu) → **2,45** (ulica); 135°/180°/225°:
  0,45/0,30/0,45 → **0,10** (pierwszoosobowo, gracz schowany, kamera 0,40 od ściany); 270°: 3,00; 315°: 3,00 → **1,55**.
  Zrzuty: brak wielkich ścian z near-plane, brak widoku z wnętrza budynku;
* pitch: `PITCH=-1.1 CAMDIST=3` → 0,55 (dach/schody nad głową), `PITCH=0.6 CAMDIST=3` → 0,35 (oko 0,17 nad
  podłogą, bez wejścia pod mapę), domyślne `CAMDIST=0.63` → **0,63**;
* wąska alejka (`156.3,140.8`, `CAMDIST=2`): yaw 0/90 → 0,50 (gracz widoczny z bliska), yaw 180/270 → 2,00 (otwarta
  przestrzeń); zrzuty bez prześwitów przez ściany;
* `REG2_3D_WALKTEST=1` 160 klatek: `distance 0.63 wanted 0.63` stabilnie, `yaw/body diff 0.000`;
* hidden TPP smoke: `[models3d] 92 models, 190467 triangles, 0 failed`; top-down nietknięty (ta gałąź nie używa
  `BuildCamera`/`Clearance`).

**Pliki:** `port/src/frame3d.cpp`, `docs-3d/STATUS-3D.md`, `docs-3d/README-3D.md`. `upstream_report.py --check`
zielone. Pliki testowe `/tmp/lv3` usunięte.

## Tura 161 — sprite auta w top-downie nie cieniuje sam siebie (zapytanie o cień podniesione do dachu)

**Zgłoszenie użytkownika:** pojazdy w top-downie wyglądają, jakby miały cały czas cień nałożony na karoserię;
poprawić, ale sprite'y nadal mają reagować na oświetlenie.

**Przyczyna.** Od tury 159 auto rzuca w top-downie cień swoim modelem 3D. Sprite auta jest rysowany na ziemi
dokładnie pod tym modelem i dostaje ten sam cień słońca (`SceneSunTerm`/`SceneShadow` w `gl_renderer.cpp`), więc
zapytanie z pozycji sprite'a trafiało w model auta nad nim → karoseria zawsze w cieniu.

**Poprawka (cień liczony od dachu, światło bez zmian).**
* `renderer.hpp`: nowe pole `f32 carLift` w `RVertex`.
* `gl_renderer.cpp`: atrybut 8 `aCarLift` → `vCarLift`; w `kSceneFS` zapytanie o cień idzie z
  `sunWorld = vWorld + vec3(0,0,vCarLift)` (0 = bez zmian). Kształt słońca (`ndl`, `uSunDir.z`), kolor słońca,
  lampy (`LightSum`), ambient, AO i specular liczą się dalej z `vWorld`/`n` — sprite'y nadal reagują na
  oświetlenie; podniesione jest tylko zapytanie o cień.
* `tdsprites_api.hpp/.cpp`: `SetCarSpriteShadowLift(lift)` / `TakeCarSpriteShadowLift()` — oczekujące podniesienie
  dla najbliższego oświetlonego sprite'a.
* `frame3d.cpp` (`HideSprite`, top-down): dla każdego sprite'a zeruje podniesienie; dla auta z modelem liczy
  wysokość modelu (`mMax[1]` z `PortModels3D::Get`, fallback 0,50) i ustawia `modelTop * kCarScale + 0,08`.
* `gbh_api.cpp` (`RenderVerts`): przy `perPixel` (i nie `FLAG_SOFT_SHADOW`/blit) pobiera oczekujące podniesienie i
  wpisuje do `RVertex.carLift`; `DrawColouredQuad` zeruje. Maska cienia (`FLAG_SOFT_SHADOW`) nie zjada podniesienia,
  więc main quad auta je dostaje. Inne sprite'y (piesi, obiekty) mają 0 — bez zmian.
* `docs-3d/UPSTREAM-3D.md`: znaczniki `reG2-3D` na nowych hunkach w `gbh_api.cpp`, `gl_renderer.cpp`,
  `renderer.hpp`; tabela liczb odświeżona (26 plików, dopisane brakujące wiersze m.in. `renderer.hpp`).

**Weryfikacja (hidden, `sz:wil`, waypointy na jezdnię 156,152, `REG2_3D_TDSHADOWVIEW=1`):**
* `TDSHADOWVIEW=1` (G = cień): na obszarze sprite'a auta **G = 255** (światło), a pas cienia modelu na jezdni
  obok auta ma **G = 0** — karoseria nie jest już cieniowana przez własny model, a cień modelu nadal jest na drodze;
* 15:00: auta jasne (czerwone/niebieskie), cień obok na asfalcie; 18:00: karoserie w barwie zmierzchu (cieplejsze,
  ciemniejsze — reagują na kolor/ambient słońca); 22:00: auto oświetlone światłem latarni (jasna karoseria w
  ciemnej scenie) — sprite'y reagują na oświetlenie;
* `[tdshadow] … sprites 14 cars 4` bez zmian; hidden TPP smoke `[models3d] 92 models, 190467 triangles, 0 failed`;
  `upstream_report.py --check` zielone (markery na wszystkich hunkach).
**Pliki:** `port/renderer/renderer.hpp`, `port/renderer/gl_renderer.cpp`, `port/renderer/gbh_api.cpp`,
`port/renderer/tdsprites.cpp`, `port/renderer/tdsprites_api.hpp`, `port/src/frame3d.cpp`,
`docs-3d/STATUS-3D.md`, `docs-3d/README-3D.md`, `docs-3d/UPSTREAM-3D.md`. `/tmp/lv3` posprzątane.

### Tura 162 — lżejsze i ostrzejsze auta, kamera TPP nie chowa postaci ani nie wbija się w ściany, A/D = strafe

**1. Geometria aut (−31 % trójkątów, ten sam obrys).** `tools/blender/build_car.py`: `rounded_section` domyślne
`arc` 6→3, `dome_section` (beetle) 8→5, `wheel` `sides` 10→8, koło-podkładka `sides` 12→8 i `hub=False`
(hub i tak zasłonięty), rury 10/12→8, cienkie wydechy 8→6, `PROFILE_TOLERANCE` 0,004→0,0055. Wszystkie 83 auta
przebudowane z tych samych speców (Blender 5.3): **168 260 → 116 288 trójkątów (−31 %)**; `modelsheet.py --check`
na 0/8/50: `plan_iou` bez zmian (0,976 / 0,958 / 0,955), `open` 300/316/300 → 164/172/164. Hidden smoke:
`[models3d] 92 models, 138495 triangles, 0 failed`.

**2. Tekstura ze sprite'a: 4× Lanczos-3 + anizotropia (nowa metoda, ostrzejsza od bloków i bez rozmycia).**
`SpriteTexture()` (`models3d_draw.cpp`) skaluje sprite z gry (56×64 px na auto) **4× filtrem Lanczos-3** na
kolorze premultipliowanym, dokłada **lekki unsharp 0,40** na texelach 4× (promień 1 texela = 1/4 px sztuki — bez
halo), robi to samo dla pasm `BuildRimStrip`/`BuildEndStrip`, ustawia `GL_LINEAR` przy powiększaniu i
**anizotropię 8×** (max do 16, gdy `GL_EXT_texture_filter_anisotropic`) przy mipmapach. `mRect`/`mTexel` zostają
w jednostkach oryginalnej sztuki; shader wygładzania panelu bierze `uPlanTexel` zamiast `1/textureSize()` (tekstura
jest 4× większa). Źródłem są wyłącznie piksele oryginalnego sprite'a (nic w `.glb`). A/B
`REG2_3D_SPRITEUPSCALE=1` vs domyślne 4 na `TESTCAR=50 TESTSKIN=44` (hid, kadr z autem z 1,2 komórki): natywny —
bloki ~5 px, 4× — czytelne detale maski/szyb/dachu i ostre brzegi; anizotropia utrzymuje ostrą flankę pod kątem.

**3. Kamera TPP: postać nigdy nie znika, kamera nie wchodzi w ściany.**
- Usunięte ukrywanie gracza w `HideSprite` (`kPlayerHideDistance`); model gracza rysuje się zawsze, gdy gra go
  rysuje.
- `BuildCamera`: zamiast tylko skracać boom szuka czystej pozycji wokół postaci — w żądanym kierunku, potem
  **obrót boomu wokół postaci** (do ±2,8 rad, najbliższy pierwszy), potem **podniesienie pitch** (do −1,57),
  z wygaszaniem (od razu w górę/na zewnątrz, powrót łagodny; każda klatka pośrednia sprawdzana `BoomClear`,
  inaczej skok do czystej pozycji). Minimum widocznej odległości `kCameraMinDistance = 0,55`; odległość nigdy
  nie spada do 0,02.
- `Clearance`: promień elipsoidy rośnie z odległością (0,05 przez pierwsze 0,10 komórki — gracz może stać kilka
  cm od ściany — potem do `kCameraBoomRadius = 0,42`; poziomy boom szerszy od near plane 0,35, więc ściana nie
  jest obcinana). Gdy boom 0,42 się nie mieści (kąt), `BuildCamera` próbuje 0,28 i 0,14, a na końcu pionowej
  kamery nad postacią z najkrótszym, co `Clearance` pozwala.
- Kolizja naprawiona dla **bloków częściowych** (`PartialBlockBox`: 3/8 lub 5/8 komórki — wcześniej pełna komórka
  blokowała kamerę wszędzie i przy bloku częściowym boom się zapadał do 0,02) i **gradientowych ramp**
  (`GradientHeight` — bryła tylko poniżej powierzchni; wcześniej pełny prostopadłościan blokował nad rampą).
- Predykat ściany `HasWallTile` wrócił do **`wall && !flat`** — dokładnie `wordWall` z `world3d_bake.cpp`; testy
  `word != 0` i `wall` z `flat` blokowały kamerę na powierzchniach, których w tym rendererze nie ma (np. `0x005b`,
  `0x12f6`) i przestawiały boom w puste komórki na obraz „ściana w ekranie". `near plane` został 0,35 (próba 0,05 z
  clampem `z=max(view.z,near)` w `shader_common.cpp` dawała pasy z geometrii za kamerą; zmiana `w=view.z` zepsuła
  projekcję — obie wycofane).
- Karty sprite'ów świata (plakaty, latarnie, znaki) nie mają kolizji: `models3d_draw.cpp` w przebiegu koloru
  pomija billboard, którego kula `0,5·√(w²+h²)+0,25` dotyka oka (przebieg cieni nadal rysuje — cień nie mruga).

**4. TPP: A/D to strafe, S = backpedal, bez obrotu kamery przez klawisze.**
`twin_stick.cpp` (`PedControls`): w TPP cel obrotu ciała to **zwrot kamery** (`Angle(fx,fy)` z `CameraYaw()`),
nie kierunek ruchu; `turn` bez limitu `kTurnStep` w TPP; ruch `sMove` zostaje kierunkiem klawisza w ramce kamery
(A = w bok, S = do tyłu, W = przód). Skok (`jumping`) też obraca do zwrotu kamery. `frame3d.cpp`: usunięte
podsążanie `sYaw` za kierunkiem marszu na piechotę (to ono zamieniało A/D w obrót). `CameraYaw()` zwraca
`sYaw + sCameraYawOffset` (rzeczywisty zwrot boomu), więc klawisze i celownik są w ramce tego, co widać.
Dodany `REG2_3D_STRAFETEST=1` (tylko A 10–70, potem tylko S 70–130, log `[strafe]`).

**Weryfikacja (hidden, `sz:wil`, `REG2_3D_TPP=1`):**
- yaw sweep `0,45,…,315°` przy `159,5,139,5` (`CAMDIST=3`): odległości 0,55–3,0 (bez 0,02), każdy kadr z postacią;
  przy `CAMDIST=0,63` wszystkie 8 kierunków 0,55–0,63, postać widoczna (dawne „pierwszoosobowe" 135/180/225° to
  teraz obrót boomu wzdłuż otwartej ulicy, nie patrzenie w sufit).
- `REG2_3D_STRAFETEST=1` yaw 90°: A (kl. 10–70) — `x` stoi 159,50, `y` 139,50→137,8 (krok w bok), ciało 1,571 =
  kamera; S (70–130) — cofanie bez obrotu widoku (ciało idzie za rzeczywistym zwrotem po odsunięciu boomu);
  `REG2_3D_WALKTEST=1`: yaw stoi 1,571, ciało 1,571, pozycja rośnie wzdłuż kamery.
- wall-hug `159,06,138,01` (róg ściany): `distance 0,63`, oko 158,68,138,51 — postać widoczna, kamera obok ściany;
  filmstrip strafe (co 10 klatek) — wszystkie kadry z postacią, minimalna odległość 0,55, czysto (bez plam
  geometrii na ekranie).
- hidden smoke `[models3d] 92 models, 138495 triangles, 0 failed`, exit 0; `upstream_report.py --check` zielone
  (twin_stick.cpp 109 linii, znaczniki na nowych hunkach).

**Pliki:** `tools/blender/build_car.py`, `assets/models/car_*.glb` (83), `port/renderer/models3d_draw.cpp`,
`port/src/frame3d.cpp`, `port/src/twin_stick.cpp`, `docs-3d/{STATUS,README,UPSTREAM}-3D.md`,
`docs-3d/upstream/twin_stick.cpp.diff`. `/tmp/lv3` posprzątane.

### Tura 163 — kamera TPP jak prosty spring arm (bez obrotu boomu), krzaki na modele przy ziemi

**Co bolało.** W turach 161–162 kamera przy ścianach szukała wolnego miejsca, **obracając boom wokół postaci**
(do ±2,8 rad) i podnosząc kąt z osobnymi wygaszeniami. Efekt: kamera „wariowała" — skakała na boki i zmieniała
kierunek widoku, a przy samej ścianie geometria za okiem rozmazywała się po ekranie. Drugi problem: sprite'y
lewitujących krzaków miały być modelami, ale stare `bush_0/1.glb` były ~2× za szerokie (0,70 komórki) i nie miały
żadnej podstawy, więc wyglądały jak zielona bryła wisząca nad ziemią.

**Kamera (prosty spring arm).** W `frame3d.cpp` usunięto cały obrót boomu, podnoszenie z wygaszaniem
(`sCameraYawOffset`, `sCameraLift`, `FindBoom`, `BoomClear`, `CameraPitchAtLift`, progi promienia) i wygaszanie
`CameraYaw()`. Teraz `CameraYaw()` = `sYaw`. `BuildCamera` liczy `distance = Clearance(focus, fwd, wanted)` w
żadanym kierunku myszy i stawia oko na tej odległości — **kamera po prostu przybliża się do postaci**, gdy za nią
jest ściana/przeszkoda. Gdy odległość < `kCameraReadableDistance = 0,25`, podnosi **tylko pitch** (ten sam yaw,
krok 0,04 rad do 1,55 rad, nie niżej niż −π/2), aż zmieści ≥ 0,25; inaczej bazowy boom. `Clearance()` chodzi
krokiem `kCameraStep = 0,03` z małą elipsoidą oka: `kCameraWallRadius = 0,06` (poziomo), `kCameraVerticalRadius
= 0,08` (pion). Bloki/ściany/rampy/ściany diagonalne bez zmian z tury 162.

**Rozmazywanie przy ścianie (prawdziwa przyczyna).** `ProjectWorld` w `shader_common.cpp` obcinał `z` do near,
a potem używał go jako `w`, więc geometria za okiem dostawała dodatnie `w` i była rzutowana przez cały ekran.
Teraz `w = view.z` (bez obcinania), `clip.xy` bez mnożenia przez z — sprzęt obcina near poprawnie. `uNearFar`
w `pass3d.cpp` zmienione z (0,35, 220) na **(0,05, 220)**, więc kamera może podejść bliżej ściany bez
przenikania tekstury.

**Krzaki.** `tools/blender/build_tree.py` → `build_bush()` przepisany: `bush_0` (`objects::bush_11`) to niski
krzak ~0,34×0,30 komórki (bounds x −0,174..0,163, z −0,157..0,158, y −0,002..0,295), 353 tri; `bush_1`
(`moving_bush_123`) ~0,38×0,44 z pniem i gałęziami, 370 tri. Oba mają widoczne pniaki/gałęzie i dolne
wierzchołki na ziemi (`y = −0,002`) — nie lewitują. Modele zainstalowane w `assets/models/bush_0.glb` i
`bush_1.glb`; podmiana sprite→model w `frame3d.cpp` (`HideSprite` → `FindBush(0/1)`) była już z wcześniejszej
tury i teraz działa na poprawnych modelach.

**Weryfikacja (hidden, `sz:wil`, `REG2_3D_TPP=1`):**
- yaw sweep w start (8 kierunków): odległości 0,42–0,63, każdy kadr z postacią, bez czarnych/rozmazanych klatek;
- filmstrip `REG2_3D_STRAFETEST=1` przy ścianie: min distance 0,27, kamera przybliża się / patrzy z góry, zero
  obrotu yawu w bok, postać widoczna w każdym kadrze;
- `REG2_3D_TESTBUSH=1`: log `[render3d] test bush: spawned ...`, `[objdbg] object 11 drawn as bush model 0`,
  `[models3d] 92 models, 138176 triangles, 0 failed` (ubyło 319 tri z krzaków); zrzuty z boku i z góry — krzak
  stoi na ziemi przy ścianie, wielkość jak postać;
- hidden smoke exit 0; `python3 tools/upstream_report.py --check` zielone (w tej turze brak zmian w plikach
  upstream — `twin_stick.cpp` bez zmian od tury 162).

**Pliki:** `port/renderer/shader_common.cpp`, `port/renderer/pass3d.cpp`, `port/src/frame3d.cpp`,
`tools/blender/build_tree.py`, `assets/models/bush_0.glb`, `assets/models/bush_1.glb`,
`docs-3d/{STATUS,README}-3D.md`. `/tmp/lv3` posprzątane.

### Tura 164 — orientacja sprite'ów jak w oryginalnym `Sprite::Draw`, budka telefoniczna jako model 3D

**Zgłoszenie.** Budka telefoniczna w TPP wyglądała na obróconą o 180° (i przekręconą). Trzeba było sprawdzić w
oryginalnym reg2, jak sprite ma być rysowany, powiedzieć co przywrócenie zmienia, i podmienić budkę na model 3D.

**Co robi oryginał (`reG2/Source/sprite.cpp`).** `Sprite::Draw` (ok. 1127–1190) nie rysuje billboardu: bierze
`mpVisualShape->mCorners`, które `SpriteShape::UpdateRotatedBoundingBox` (2518–2640) ustawia w **płaszczyźnie
mapy** (XY, `z = RoundZToLayer(mZpos)`), obracając narożniki o `mRotation` (`RotateByAngle` z `Fix16_Point.hpp`:
`x' = x cos + y sin`, `y' = -x sin + y cos`; `Ang16` ma 1440 kroków na obrót, `sin(a)` dodatni przy 90°). UV-y
(`SetTileVertUVs`, sprite.cpp:133): narożnik 0 (świat `(-w/2,-h/2)` przy rot 0, tj. północ-zachód) dostaje
`u,v = (0.3,0.3)` — górny-lewy piksel sztuki; 1 = góra-prawo, 2 = dół-prawo, 3 = dół-lewo. Ekran top-down
(`ProjectWorldPointToScreen`) ma +x w prawo i +y na dół, więc przy rot 0 góra sztuki wskazuje północ (`-Y`),
a przy 90° (`Ang16 = 360`) sztuka jest obrócona **przeciwnie do zegara** na ekranie (góra sztuki → zachód).
Oryginał nigdy nie "standuje" sprite'a i nie roluje go wokół osi widoku — obrót jest zawsze w ziemi.

**Co robił nasz billboard (`models3d_draw.cpp`, `kSpriteVS`).** Quad kamery (`uRight/uUp`) obracał sztukę
w płaszczyźnie ekranu **tym samym wzorem** co oryginał w świecie, ale w układzie ekranowym z y do góry — czyli
w drugą stronę niż oryginał w świecie z y do dołu; do tego `v=0` (wiersz 0 strony = góra sztuki) siedziało na
dolnym narożniku quadu, więc sztuka była **odbita pionowo**. Efekt: przy rot 90° (telefony w `wil` mają rot 360)
obraz różnił się od oryginału o **180°** (dokładnie to, co zgłosił użytkownik), a przy rot 0 był lustrzany góra-dół.
Porównanie zrzutów: gra własna klatka 2D (`REG2_2D_SELFTEST`/`REG2_2D_SHOT`, telefon 158.5,138.5) vs nasz
`REG2_3D_TOPDOWN3D=1 REG2_3D_TOPDOWNDIST=6` — w 2D pomarańczowa słuchawka na górze, u nas na dole.

**Poprawka (przywrócenie oryginalnej orientacji).**
- `models3d_draw.cpp` quad sprite'a: góra quadu (`aCorner.y=+0.5`) ma teraz `v=0` (wiersz 0 strony), dół `v=1`;
- `kSpriteVS`: przy kamery blisko pionowej (`down = clamp(-uFwd.z,0,1)`, `smoothstep(0.80,0.95,down)`) sztuka
  obraca się w płaszczyźnie billboardu jak w oryginale (`turn = (x·c − y·s, x·s + y·c)`, tj. +kąt w ekranowym
  układzie y-up = przeciwnie do zegara), a w widoku z boku (TPP) stoi prosto (`turn = corner`). Kąt obiektu
  pozostaje obrotem w płaszczyźnie mapy — tak jak w oryginale — a nie rolką ekranu;
- `uFlat` (dekale podłoża): świat = `(x·c − y·s, −x·s − y·c)`, dokładnie `RotateByAngle` oryginału na (sztuka
  w prawo, sztuka w górę = `-y`); wcześniej dekale miały obrót o 90° i odbicie z powodu złego `v`;
- karta cienia w przebiegu głębi: `vec3(c, -s, 0)·x + vec3(0,0,1)·y` — po poprawce `v` góra sztuki jest na górze
  karty (wcześniej sylwetka była do góry nogami); obrót w ziemi bez zmian.
Zmiana dotyczy wszystkich billboardów (obiekty, pickupy, fallback aut/pedów, tryb `REG2_3D_SPRITES=1`) i dekali;
w widoku top-down 3D (audyt) przywraca zgodność z własną klatką gry. W TPP sztuka stoi prosto zamiast kłaść się
pod kątem obiektu; w top-downie 2D nic się nie zmienia (gra rysuje swoją warstwę).

**Model budki (`tools/blender/build_phone.py` → `assets/models/obj_0.glb`).** Stary `obj_0.glb` (skrypt
`make_phonebooth.py`, 1008 tri) miał origin w połowie wysokości, 1,9 komórki wysokości (4,5× pieszego, 0,42)
i był przesunięty o 0,58 komórki od środka — po podpięciu stanąłby jak wieża w połowie w ziemi. Nowy model:
0,48 × 0,46 × **0,61** komórki (footprint w sprite'owych 0,50 × 0,47 i kolizji obiektu, o głowę wyższy od
gracza), dół na `y=0`, 420 tri, 6 materiałów: `booth_frame` (rama/plinth/panele/okap/szyld poboczny),
`booth_glass` (szyby w bokach i tyle z pionowymi słupkami), `booth_dark` (obudowa aparatu, sznur), `booth_steel`
(klawiatura, klamka), `booth_sign` (szyld na dachu i listwy), `booth_handset` (słuchawka). **Front jest otwarty**
(bez szyby) — widać aparat i słuchawkę w środku; wcześniej pełne szyby były nieprzezroczyste i budka czytała się
jako jeden klocek. `make_phonebooth.py` usunięty.
`models3d.cpp`: `obj_NNN` to slot obiektu hooka (`FindObject(0)`, kind 2), nie indeks sprite'a.

**Podpięcie w TPP (`frame3d.cpp`).** `IsPhoneObject(objectIdx)` obejmuje wszystkie 17 stanów czterech kolorów
(163,164,174,176–181,184–191); `HideSprite` → `FindObject(0)` → `AddObject(..., angle)` z `ReadPhoneLook`
(z sprite'a, który gra pokazałaby w tym stanie: dominujący kolor → `booth_frame` = kolor gangu, najczerwieńszy →
`booth_handset`, jak w sztuce: beżowa przy nie dzwoniącym telefonie, pomarańczowo-czerwona przy dzwoniącym;
stany 510/511/512 dawały odpowiednio ramę 0,39/0,65/0,84 i słuchawkę 0,52/0,37/0,31 vs 0,98/0,34/0,20).
`models3d_draw.cpp`: `AddObject` (kolory w `mColours`) + `ObjSlot` (materiały `frame`/`handset` biorą slot 0/3)
+ przełącznik `REG2_3D_PHONEDBG=1`. Tryb `REG2_3D_SPRITES=1`/`TOPDOWN3D` nadal rysuje billboard (hook jest po
powrocie trybu sprite'ów), więc porównania 2D pozostają możliwe.

**Weryfikacja (hidden, `sz:wil`):**
- 2D klatka gry vs `TOPDOWN3D` po poprawce: telefon 158,5,138,5 (rot 360) w obu pomarańczową słuchawką do góry,
- TPP start `YAW=3.93`: budka jako model (`[objdbg] object 164 drawn as phone model 85`), `[models3d] 92 models,
  137588 triangles, 0 failed` (137492 → 137588 = +96 tri nowego obj_0), exit 0;
- TPP `CAMAT=158,138,2 YAW=4.712` (kamera od otwartego frontu): widoczna rama, szyld, otwarty portal z aparatem
  (ciemna obudowa + stalowa klatka), pomarańczowa słuchawka na lewym słupku, klamka; budka stoi na ziemi,
  wysokość ~1,5× gracza;
- `REG2_3D_SPRITES=1` TPP: exit 0, billboardy stoją prosto; `TOPDOWN3D` exit 0;
- `python3 tools/upstream_report.py --check`: zielone (żadnych zmian w plikach upstream w tej turze).

**Pliki:** `port/renderer/models3d_draw.cpp`, `port/renderer/models3d_draw.hpp`, `port/renderer/models3d.cpp`,
`port/src/frame3d.cpp`, `tools/blender/build_phone.py` (nowy), `tools/blender/make_phonebooth.py` (usunięty),
`assets/models/obj_0.glb`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv4` posprzątane.

### Tura 165 — kable nad ulicą nie rozpadają się w 3D (kafle przewodów zostają płasko)

**Zgłoszenie.** W TPP patrząc w górę (poz. 156,1 147,1, yaw 177°, pitch 42°) po niebie wisiały czarne kreski
porozrywane na kawałki o różnych kątach (zrzut: dwie poziome linie przy słońcu + kilka ukośnych niżej + pionowe
„widełki" na ścianach). To nie były modele ani sprite'y — `NOMODELS=1` nic nie zmieniał, a `POSVIEW=1` kolorował
te piksele jak geometrię świata. `PICK` na pikselu linii trafiał w trójkąt pokrywy na z=5,00 (komórka 156,145,
`tri 201305`, wierzchołki (156,145,5)-(157,146,5)-(156,146,5)); pozycja z `POSVIEW` potwierdziła (156,22 145,73
5,00).

**Co to jest.** `REG2_3D_MAPDBG` (rozszerzone z poziomów 0–3 na **0–7**, bo kable siedzą na poziomie 4) pokazał na
komórkach 155–157 × 143–145 poziom 4 pokrywy z kafelkami: `0x9092` (kafel 146 + obrót `0x8000`), `0x9096`/`0x1096`
(kafel 150), `0x911d/0x911e/0x911f` (kafle 285–287). `REG2_3D_TILESHOT` tych kafli: przezroczyste tła (opaque
0,8–11 %) z cienkimi liniami i izolatorami — **kable/przewody nad ulicą**, tak GTA2 je rysuje: przezroczysty
overlay położony płasko wysoko nad mapą (poziom 4 → z=5), ułożony ciągiem przez sąsiednie komórki.

**Przyczyna.** Pass „obiektowych pokryw" z tury 129 (`StandUpObjectLids` w `world3d_bake.cpp`) brał każdą
przezroczystą, w większości pustą pokrywę, która ma obok ścianę (i nie ma własnych słów ścian), i stawiał ją
pionowo na tej ścianie. Kafel przewodu spełniał ten warunek, gdy obok była ściana budynku — więc fragment kabla
stawał pionowo na ścianie (z=4..5), a sąsiedni fragment bez ściany zostawał płasko na z=5: jeden przewód rozrywał
się na kreski w powietrzu. `REG2_3D_FLATLIDS=1` (zero stawiania) sklejał kable z powrotem — to potwierdziło
przyczynę.

**Poprawka.** W `world3d_bake.cpp` (pass object lids): po znalezieniu ściany sprawdzane są 4 sąsiadów w tej samej
komórce poziomu — jeśli któryś ma pokrywę na bloku bez słów ścian i jego kafel jest też obiektowy (`tileIsObject`,
cut-out i `opaque*2 < total`), to kafel jest **ciągiem** (overlay przewodu), a nie izolowanym przedmiotem: zostaje
płasko i nie trafia na listę stawianych. Na ścianie staje tylko izolowany obiekt (latarnia, sygnalizator, znak).
Log: `object lids: 382 of 412 stood up ... (1608 overhead cable tiles kept flat; REG2_3D_FLATLIDS=1 keeps them all
flat)` — wcześniej `1648 of 2020` (czyli 1266 kafli przewodów było błędnie stawianych). Świat: 302996 → 300457
trójkątów (zniknęły zdublowane trójkąty rozstawianych pokryw). Kafle kabli są dalej rysowane i mają cut-out
(patrząc z dołu widać linie i izolatory na tle nieba jak w oryginalnym top-downie).

**Weryfikacja (hidden, `sz:wil`):** ten sam widok (156,1 147,1, yaw 177°, pitch 42°) po poprawce: dwa górne przewody
biegną ciągle od wspornika na lewej ścianie do wspornika na prawej, dolne ukośne — od wspornika na niższym budynku
do prawej ściany; nic nie wisi w powietrzu urwane. Widok zgadza się z `REG2_3D_FLATLIDS=1` (tam kable też są
ciągłe), z tym że domyślnie latarnie/sygnalizatory (382) stają na ścianach jak wcześniej. `bil`: `168 of 259 stood
up (1876 overhead cable tiles kept flat)`, exit 0. Hidden smoke `wil` (3×): exit 0, `[models3d] 92 models, 137588
triangles, 0 failed`. `upstream_report.py --check`: zielone (tylko pliki forka).

**Pliki:** `port/src/world3d_bake.cpp` (reguła ciągów + MAPDBG 0–7), `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv5`
posprzątane.

### Tura 166 — latające skrawki w powietrzu to „spody" przezroczystych pokryw (przyczyna, nie objaw)

**Zgłoszenie.** Po turze 165 kable są ciągłe, ale w powietrzu (widok 156,3 144,6, yaw 168°, pitch 36°) zostały
krótkie luźne kreski; w top-downie ich nie ma i być nie powinno. Trzeba zweryfikować przyczynę, nie łatać.

**Weryfikacja przyczyny.** `PICK` w piksel skrawka (500, 357) trafił w trójkąt `242100`: wierzchołki
(156,00 141,00 5,00)-(157,00 142,00 5,00)-(157,00 141,00 5,00), **normalna (0,00 0,00 −1,00)** — czyli
**spód** (powierzchnia skierowana w dół), nie pokrywa (te mają normalną +1). `REG2_3D_MAPDBG=151,140,162,150`
(poziomy 0–7) pokazał, że komórka 156,141 ma na poziomie 5 `lid 0xf11e` = **kafel 286** (przezroczysty kafel
przewodu, opaque 0,8 %), a na poziomie 4 `lid 0000` — nie ma tam żadnej masy, tylko przezroczysty overlay na
wysokości z=5..6. `POSVIEW=1` potwierdził pozycję piksela (156,88 141,35 5,00). Skrawek to więc **spód** bloku
poziomu 5: pass „undersides" w `world3d_bake.cpp` (linia ~1298) dla każdego bloku z pokrywą (`hasTop`), który
wisi nad pustą komórką i ma ≥2 sąsiadów z podłogą na poziomie niżej, dokłada trójkąty skierowane w dół i maluje je
**tą samą sztuką kafla co pokrywa**. Dla kafla-przewodu oznacza to drugą kopię kabla na niewidzialnym suficie
o piętro niżej — z ulicy wygląda to jak urwane kreski w powietrzu. W top-downie spodu komórki nie widać nigdy
(kamera patrzy z góry), stąd różnica 2D vs 3D.

**Poprawka (przyczyna).** W `world3d_bake.cpp` przed passem spodów: `lidIsObject = (mLid & tile_idx_mask) != 0 &&
tileIsObject(faceTexture(mLid))`. Kafel obiektowy (przewód, wisząca latarnia, znak) to dekoracja, nie masa
(`tileIsObject` mówi to samo w komentarzach od tury 130) — blok z taką pokrywą nie jest nawisem i nie dostaje
spodu. Log `wil`: `undersides` **2078 → 2006** (zniosło 36 par trójkątów = 72 trójkąty; świat 300457 → 300385).
`bil`: exit 0, `world baked 362114 triangles`, `168 of 259 stood up (1876 overhead cable tiles kept flat)`.
`PICK` w ten sam piksel po poprawce: `no captured triangle and no solid cell on that ray` — skrawka nie ma;
główne przewody (górne płaskie pokrywy na z=5/z=6) zostały ciągłe i zgadzają się z klatką 2D gry.

**Weryfikacja:** zrzut z tej samej pozycji: przewody biegną nieprzerwanie od wsporników na ścianach, zero
luźnych kresek; widok 156,1 147,1 z tury 165 dalej czysty; hidden smoke `wil` exit 0 (`92 models, 137588
triangles, 0 failed`). `upstream_report.py --check`: zielone.

**Pliki:** `port/src/world3d_bake.cpp`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv6` posprzątane.

### Tura 167 — otwarta budka z widoczną słuchawką w środku; świeci tylko słuchawka i tylko gdy dzwoni

**Zgłoszenie.** Poprawić model budki: powinna być otwarta, dodać słuchawkę w środku i niech tylko ona świeci, gdy
telefon dzwoni.

**Model (`tools/blender/build_phone.py` → `assets/models/obj_0.glb`).** Zamiast szklanego pudełka z szybami
(które w TPP i tak były nieprzezroczyste i czytały się jak zamknięta budka) budka jest teraz **otwarta**: plinth,
cztery słupki, pełna ścianka tylna i niskie panele boczne (do y=0,20), front i górne części boków otwarte, dach z
szyldem. W środku na tylnej ściance: aparat (ciemna obudowa), stalowa klawiatura z 12 guzikami, automat na monety,
półka, a na kredensie **słuchawka** (uchwyt + dwa końce, materiał `booth_handset`) z kablem — widoczna z frontu i
boków. Materiały: `booth_frame`, `booth_dark`, `booth_steel`, `booth_sign`, `booth_handset` (bez `booth_glass`).
456 tri (+36), 0,48 × 0,46 × 0,61 komórki, dół na y=0. Kolory jak dotąd ze sprite'a (`ReadPhoneLook`).

**Świecenie słuchawki.** `Instance::mGlow` (nowe pole), `AddObject(..., glow)`; w `frame3d.cpp` `HideSprite`
liczy `ringing` tylko dla czterech stanów dzwoniących (`blue_phone_164`, `red_phone_177`, `yellow_phone_179`,
`green_phone_181`) i `glow = 0,72 + 0,28·sin(frame·0,30)` (0 poza nimi). W `models3d_draw.cpp`: `uGlow` jest
ustawiane tylko dla mesh z materiałem `ObjSlot == 3` (`booth_handset`) — rama/obudowa/klawiatura/szyld dostają
0 — a fragment shader dokłada emisję `lit += vec3(1.0,0.45,0.14) * (0.55+0.45·g)·g`. Tak więc świeci wyłącznie
słuchawka, i tylko w stanie dzwonienia; w stanie bez dzwonienia słuchawka ma kolor z klatki 510 (beżowy) i zero
emisji.

**Weryfikacja (hidden, `sz:wil`, TPP):**
- dzwoniący telefon przy starcie (obiekt 164, sprite 511/512): `[phonedbg] ... handset 0.52 0.37 0.31, ringing 1
  glow 0.80 / ... handset 0.98 0.34 0.20, ringing 1 glow 0.46`; zrzut od frontu (`CAMAT=158,138,2 YAW=4.712`):
  otwarta budka, widać aparat, klawiaturę i jasno pomarańczową, świecącą słuchawkę; tło/rama bez zmian;
- bez dzwonienia: `REG2_3D_TESTPHONE=1` (nowy hook: obiekt `blue_phone_not_ringing_163` przed kamerą):
  `[phonedbg] object 163 sprite 510 ... handset 0.59 0.50 0.43, ringing 0 glow 0.00` — słuchawka beżowa, bez
  emisji, cała budka ciemna; widok od boku (`YAW=1.5708`) pokazuje otwarte wnętrze i niski panel boczny;
- `[models3d] 92 models, 137624 triangles, 0 failed`, exit 0; 2D/top-down bez zmian (tam gra rysuje sprite'y).

**Pliki:** `tools/blender/build_phone.py`, `assets/models/obj_0.glb`, `port/renderer/models3d_draw.{hpp,cpp}`,
`port/src/frame3d.cpp`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv7` posprzątane.

## Tura 168 — migocząca tekstura cut-out ma priorytet nad ścianą, Schmidt wyższy, tekstury aut skalowane w locie, kamera na rampach

**1. Migocząca ściana (priorytet cut-out).** Zgłoszenie: w widoku 3D w konkretnym miejscu migocze tekstura, w
top-downie jest ok; „trzeba nadać priorytet". HUD zrzutu: `cell 146,14 lvl 2`, `pos 146.0 14.4 2.4`, `yaw 47`,
`pitch 28`, `see 147,15 lvl 3 +x tile 62 cut`. Odtworzone w `wil` z waypointem `146.0 14.4 2.0`, `YAW=0.8203`,
`PITCH=0.4887`: na ścianie widać ukośny pas **stipplingu** (czarno-zielona szachownica) wokół szyldu „DAMN DOOR"
i wentylatora, a `CUTVIEW=1` pokazuje, że to kafel cut-out (tile 61/62). `MAPDBG=146,13,149,16`: komórki
146,14/146,15 lvl 3 (puste powietrze) mają `R 0x1c3d` / `0x1c3e` = dekorację cut-out na płaszczyźnie x=147, a
blok 147,14/147,15 lvl 3 (bryła) ma `L 0xdea` = własną ścianę **w tym samym x=147**. Gra 2D po prostu maluje
dekorację na ścianie; w 3D obie ściany są współpłaszczyznowe i przy `GL_LESS` wygrywa przypadkowo pierwsza lub
druga (interpolacja głębi różnych trójkątów daje różnice na granicy piksela) — stąd pas, który miga przy ruchu
kamery. `PICK` w pas: trafienie 0 w `tri 135409` (x=147, normalna +x, `alphaTest 1`, kafel 62 cut), trafienie 1
w x=148 `alphaTest 0` (ściana).
**Poprawka:** w `world3d.cpp` (`Draw`) partie cut-out w przebiegu koloru (nie w przebiegach cienia) rysowane są z
włączonym `GL_POLYGON_OFFSET_FILL` i `glPolygonOffset(-1, -2)` — dekoracja ma priorytet nad ścianą pod nią, tak
jak w top-downie; do `gl_funcs.hpp` dopisane `glPolygonOffset`. Flagi włączane/wyłączane tylko przy zmianie stanu
partii, na końcu `Draw` wyłączane. **Weryfikacja:** ten sam kadr po poprawce — pas zniknął, szyld i wentylator
czyste, ściana bez zmian; `TOPDOWN3D=1 TOPDOWNDIST=6` w tym miejscu bez zmian; `PICK` i `TRIDBG` te same
trójkąty.

**2. Auta: Schmidt wyższy (proporcje jak w sporcie).** Model Schmidta (#36, `shape.body = hypercar`) miał
wysokość 0,58·szerokości = 0,206 komórki, czyli 0,55 wysokości na szerokość, gdy wszystkie auta sportowe mają
0,64 (pomiar `modelsheet.py --no-sheets` na 83 autach; Schmidt był najniższy z całej listy). `build_car.py`:
hypercar `height` 0,58 → **0,66**, `belt` 0,58 → **0,60**, dolny clamp 0,20 → 0,22. Przebudowany `car_036.glb`:
1882 tri (było 1858), wymiary 0,378 × **0,234** × 0,865 (h/w 0,62 — spójne z sports 0,64, wciąż niski, szeroki
klin z kroplowym dachem). Arkusz `modelsheet.py --only 36`: profil boczny czyta się jak auto sportowe, nie jak
spłaszczony prototyp.

**3. Tekstury aut: skalowanie w locie (`CarTextureScale`).** `SpriteTex` trzyma teraz oryginalne piksele sztuki
oraz wycięte z nich pasma rim/end (`mSource`, `mRimSource`, `mEndSource`); `UploadSpriteTextures()` buduje z nich
plan, rim i end w zadanej skali (Lanczos-3 + lekki unsharp, premultipliowana alfa — jak dotychczas) i podmienia
tekstury pod tym samym kluczem sprite'a (stare GL nazwy kasowane). `CarTextureScale()` liczy z odległości oka,
`mTanHalfFov`, wysokości viewportu i footprintu auta (`mPlanHeight`) potrzebną gęstość
(`px/cell · planHeight / (sourceH · mRect[3])`) i wybiera próg **2× / 4× / 8×** z histerezą ~20 % na granicach
(oraz limitem 1024 px na dłuższą krawędź). Pętla rysowania (`models3d_draw.cpp`) woła to dla każdego auta
(`mPlanKey`) w przebiegu koloru, przed bindowaniem tekstury; `PlanUv`, `uPlanRect`, `uPlanTexel` zostają w
jednostkach oryginalnej sztuki, więc zmienia się tylko gęstość pod shaderem. `REG2_3D_CARTEXSCALE=<1..8>`
wymusza stałą skalę, `REG2_3D_SPRITEUPSCALE=<1..4>` wyłącza dobór w locie (A/B), `REG2_3D_CARTEXDBG=1` loguje
`[cartex] <key> <w>x<h> scale <stara> -> <nowa>`.
**Weryfikacja** (`TESTCAR=36 TESTSKIN=31 CARTEXDBG=1`): `TESTDIST=0.9` → `38x56 scale 0 -> 4` i `4 -> 8`;
`TESTDIST=1.6` → zostaje 4; `TESTDIST=5.0` → `4 -> 2`; zrzut z bliska — maska, szyby i dach ostre (8×),
pasma rim/end nadal siedzą na bokach (ten sam układ uv).

**4. Kamera na rampie.** Zgłoszenie: podczas jazdy po rampie kamera wbija się w samochód i nic nie widać.
Przyczyna: blok gradientowej rampy ma kafelek lid, więc `CameraBlocked()` najpierw sprawdzało go jako **pełny
sześcian** `[x,x+1]×[y,y+1]×[z,z+1]`; punkt patrzenia (0,37 nad powierzchnią rampy) i cały boom leżą w środku
tej komórki → `Clearance()` zwracało 0,02 od pierwszego kroku. Dodatkowo na zjeździe poziomy boom wchodzi w
rosnący grunt pół komórki za autem. **Poprawka:** (a) `CameraBlocked()` wyłącza gradientowe rampy z testu
sześcianu (`gradientSlope = IS_GRADIENT_SLOPE && !IS_AIR_TYPE`) — ich bryłę opisuje tylko `GradientHeight`;
(b) `RampGradientAt()` liczy z gradientu bloku pod stopami nachylenie gruntu w `+x`/`+y` (sprawdza też poziom
niżej, gdy stopy są na styku), a `BuildCamera` dokłada do pity `atan(gradX·sin(yaw) + gradY·cos(yaw))` z
wygładzaniem (0,5 przy narastaniu, 0,2 przy powrocie) — boom przechyla się razem z rampą i oko zostaje 0,37 nad
jej powierzchnią na całej długości. **Weryfikacja (hidden, `wil`):**
- podjazd 8-komórkowy (x=21..28, y=36..39, lvl 2, `slope 0x71`, blok z lid `0x2b3`): waypoint `25.5 37.5 2.44`,
  `CAMDIST=1.575`: w obie strony `distance 1.58 wanted 1.58` (przed poprawką 0,02), oko 0,53 nad powierzchnią
  rampy w obu kierunkach, zrzuty pokazują jezdnię i horyzont bez wbicia w auto/grunt;
- stroma rampa 1-komórkowa (86,15 lvl 1): `distance 0.66` w górę i `1.17` w dół (wcześniej 0,02), bez wchodzenia
  pod powierzchnię;
- regresja ścian (alejka `156.3 140.8`, `CAMDIST=2`, yaw 0/90/180/270): 1,02 / 1,02 / 2,00 / 2,00 (bez zmian);
  płaski grunt `146.0 14.4`, `CAMDIST=0.63`: 0,63 (bez zmian).

**Pozostałe:** `[models3d] 92 models, 137648 triangles, 0 failed` (wil i bil, exit 0), `car models: 83 vehicles,
0 without a model`; `tools/upstream_report.py --check` zielone. **Pliki:** `port/renderer/world3d.cpp`,
`port/renderer/gl_funcs.hpp`, `port/renderer/models3d_draw.cpp`, `port/src/frame3d.cpp`,
`tools/blender/build_car.py`, `assets/models/car_036.glb`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv8` posprzątane.

## Tura 169 — budka telefoniczna bardziej otwarta i obrócona jak sprite; detale nadwozi aut wyliczone z przekrojów

**1. Budka telefoniczna (`tools/blender/build_phone.py` → `assets/models/obj_0.glb`).**
Zgłoszenie: „opracuj model budki na bardziej otwartą tak jak sprite i odpowiednio ją obróć, aby była w tę samą
stronę co sprite". Porównanie z klatką 2D (`REG2_2D_SELFTEST`/`REG2_2D_SHOT` w 158.5,138.5, sprite 510/511):
z góry sprite to **U** z niebieskiej ramy — gruby pas z tyłu (północ), dwa pasy boczne do krawędzi frontu, otwarty
otwór na **południe** z widocznym w środku aparatem, klawiaturą i **poziomą słuchawką wysoko na ścianie tylnej**;
dachu ani plinthu nie ma, a poprzedni model (456 tri: plinth, 4 słupki, niski panel, płyta dachu + szyld blokujący
widok z góry) czytał się jak zamknięta budka i był **obrócony o 90°** — przy rot 360 (90°) jego front (-z)
wypadał na wschód (+x), gdy sprite ma otwór na południu (+y).
Nowy model (408 tri, 5 materiałów): ścianka tylna pełna (0,60 wys., 0,07 grubości — pas ramy w sprite'cie),
dwie ścianki boczne (0,045 grubości, 0,54 wys.) sięgające frontu, **bez dachu i bez plinthu** (wnętrze widoczne
z góry i z przodu); na ściance tylnej aparat, stalowa klawiatura 4×3 z guzikami, automat na monety, półka;
**słuchawka poziomo u góry** (uchwyt + końce + kredens + kabel); wąski szyld na przedniej ściance tylnej ściany
(z góry zostaje niebieska krawędź jak w sprite'cie). Przestrzeń autorska = glTF (x głębokość, y góra, z szerokość),
**otwarty front na -x**: shader obraca `(x·c+y·s, −x·s+y·c)`, więc przy rot 360 -x trafia w **+y (południe)**,
a ścianka z aparatem i słuchawką w -y (północ) — zgodnie ze sprite'em. Bryła: 0,48 szer. × 0,455 głęb. × 0,62 wys.
Weryfikacja hidden (`wil`): TPP `CAMAT=158,138,2 YAW=3.14159` (kamera od południa) — widoczny otwarty front,
klawiatura, automat i świecąca na pomarańczowo słuchawka; widok z góry nad budką — U z niebieskim tyłem na północy
i słuchawką na nim; `[models3d] 92 models, … 0 failed`; `REG2_3D_TESTPHONE=1` (stan bez dzwonienia) bez zmian —
słuchawka beżowa, bez emisji.

**2. Detale nadwozi pojazdów (`tools/blender/build_car.py`, wszystkie 83 auta).**
Zgłoszenie: „więcej detali przy zachowaniu optymalizacji, bez zbyt wielu odstających i nierównych elementów —
dobrze to policzyć". Wspólny zestaw detali liczony z **dokładnej sekcji przekroju, którą zbudował loft**
(`section_half_at` + `rounded_half_at` / `dome_half_at` z tymi samymi `half_width`, `y_bottom`, `y_top`,
`top_scale`; budowniczowie podają własne `flank(z, y)`):
- **pas progowy** (`add_rocker_strip`) między łukami kół — listwa 3-segmentowa, 0,003 nad burtą (12 tri);
- **krawędź łuku** (`add_arch_lips`) — cienki pierścień wokół otworu wyciętego przez loft, ten sam środek
  `(z koła, promień koła)` i `arch_radius`, 5 segmentów górnego łuku (40 tri);
- **klamki** (`add_door_handles`) — po jednej na skrzydło z `DOORS` (koniec skrzydła wg `hinge_rear`), na panelu
  drzwi (`+0,013` dla skrzydeł `flank_panel`, 0 dla ciętych z loftu); w threebox zastąpiły stare przybliżenie
  `station_half_width*0,94` (12–48 tri);
- **lusterka** (`add_mirrors` + `mirror_base`) — mała główka 0,008 × 0,010..0,018 × 0,013..0,022 na A-słupku,
  `max(flank, half+0,010)` tylko gdy skrzydło szyby dochodzi do tego z; wypust ≤ 0,019 komórki (24 tri);
  lusterka dostały też onebox/cabbox/beetle/tractor (wcześniej tylko threebox);
- **boczne znaczniki** (`add_side_markers`) — bursztynowy przód / czerwony tył, 0,085 długości od końca,
  0,006 grubości, na wysokości lamp (48 tri);
- **tablica** (`add_plate`) — 0,24 szer. (max 0,11) × 0,018..0,030, 0,009 przed końcem, na zderzaku (12 tri);
- **atrapa** (`add_front_grille`) — ciemna płyta + chromowana listwa na nosie, szer. `min(0,34 szer., 1,3 półnosa)`
  (24 tri);
- **wydech** (`add_exhaust`) — krótka rura 6-boczna pod tylnym zderzakiem po prawej; pominięty u hypercara
  (ma dwa), ciągnika (kominy), czołgu, przyczepy i pociągu (24 tri).
Beetle: klamki, lusterka, tablice, wydech (fendery i bieżniki już były); ciągnik: klamki, lusterka, przednia
tablica; pociąg/czołg/przyczepa/tank bez zmian (pociąg: 0 tri różnicy). Pomiary (`modelsheet.py --no-sheets` na 83
autach): **116 312 → 126 296 tri (+8,6 %**, wciąż 24 % mniej niż 168 260 sprzed tury 162), mediana +100, max +232;
degeneraty 0, odwrócone winding 4, otwarte powierzchnie 0 — bez zmian; szerokość zewnętrzna rośnie max o
**0,033 komórki** (lusterko Box Trucka, mediana 0,003), długość max +0,016 (tablica/wydech), wysokość 0.
Weryfikacja wizualna `modelsheet.py --size 512` na 0/8/23/34/36/41/63/79: listwy i łuki siedzą na burcie,
klamki na panelach drzwi, lusterka przy A-słupku, znaczniki i tablice na końcach — nic nie stoi obok karoserii.
**Pozostałe:** hidden smoke `[models3d] 92 models, 147584 triangles, 0 failed` (`wil`, exit 0),
`car models: 83 vehicles, 0 without a model`; `upstream_report.py --check` zielone.
**Pliki:** `tools/blender/build_phone.py`, `assets/models/obj_0.glb`, `tools/blender/build_car.py`,
`assets/models/car_*.glb`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv9` posprzątane.


## Tura 170 — ulepszony shader wody i proceduralna specular map

Zgłoszenie: „możesz ulepszyć shader wody i dodać specular map do shadera?". Woda w obu widokach to nadal kafle
świata, które `PortWorld3D::IsWaterTexture` oznacza jako wodę; wspólna funkcja rdzenia `PortScene::SceneWater`
(`port/renderer/scene_shader.cpp`) dostała nowe ciało, więc 3D i top-down liczą tę samą wodę.

**Shader (`scene_shader.cpp`).** Zamiast dwóch fal i płaskiej normalnej:
- **6 kierunkowych pociągów fal** — długie falowanie (0,090 / 2,6) i 5 czopów (0,060 / 4,1; 0,036 / 6,7;
  0,020 / 10,3; 0,013 / 13,9; 0,010 / 17,3) o różnych kierunkach i prędkościach; `h` i gradient `g` liczone
  analitycznie (suma sinusów, nie przesuwana fala), normalna `n + (-g·0,22) + mikronormalna·0,14`;
- **proceduralna specular map** `PortScene::WaterSpecularMap(gl)` — 128×128 RGBA8, kafelkowana, liniowe mipmapy,
  leniwie tworzona i trzymana w statycznym cache: **RG** = normalna zmarszczek, **B** = intensywność błysku,
  **A** = grzbiory (harmoniczne o całkowitych częstotliwościach, więc tekstura się nie rozjeżdża na krawędziach).
  `SceneWater` próbkuje ją dwa razy w ruchu (skala 0,37 i 0,93 komórki, przesuwane w czasie): RG daje
  mikronormalną, a `specMap = clamp(0.30 + 0.50·w1.b + 0.25·(w2.b−0.5) + 0.30·smoothstep(0,35;0,85;artLuma),
  0, 1,15)` łączy komórki mapy z jasnością sztuki (namalowane grzywy białej wody błyszczą mocniej). Z tego idzie
  `specTint = 0.20 + 0.32·specMap` oraz `shininess = mix(110, 290, specMap)` do `SceneSpecular` — błysk jest
  ciasny i mocny na jasnych komórkach mapy, miękki i słaby na ciemnych;
- **kolor**: sztuka kafla zostaje (mnożnik `0.86, 0.94, 1.00` × `0.95 + 0.08·hn`), dołki ciemniejsze (`deep`
  miks 0,14..0,23), grzbiory jaśniejsze (`shallow` +0,05..0,13), tylko najwyższe grzbiory dostają cienką pianę
  (miks ≤ 0,12 — sztuka już ma pianę, więc nie jest zamalowana);
- **Fresnel Schlicka** `0.02 + 0.98·(1−N·V)^5` z odbiciem nieba wzdłuż `reflect(-viewW, outNormal)`: horyzont
  jaśniejszy (miks ze sztuką bieli 0,45) od zenitu (0,20), miks ≤ 0,55 — woda odbija niebo pod kątem, nie świeci
  równo wszędzie.

**Podłączenie mapy (jednostka 8).** `scene_shader.hpp`: `kWaterSpecMapUnit = 8`, deklaracja `WaterSpecularMap`;
rdzeń deklaruje `uniform sampler2D uWaterSpecMap`. `world3d.cpp`: `uWaterSpecMap` w `EnsureProgram`, w `Draw`
bindowanie `WaterSpecularMap` na jednostce 8 obok cieni/lamp/bliskiej kaskady (`glBindSampler(8, 0)` + powrót na
jednostkę 0). `gl_renderer.cpp` (plik upstream, wyłącznie wewnątrz istniejących bloków
`// reG2-3D (docs-3d/UPSTREAM-3D.md)`): `uWaterSpecMap = 8` w `CreatePrograms` i bindowanie mapy na jednostce 8
w bloku nowoczesnego światła top-downu (`TopDownLit()`), więc top-down próbkuje tę samą mapę co 3D.

**Tryb klasyczny.** README mówi, że `classic` nie ma falowania wody, ale gałąź wody w shaderze świata 3D nie
sprawdzała `uModern` (top-down sprawdzał) — po wzmocnieniu wody różnica byłaby widoczna. Warunek w `world3d.cpp`
to teraz `if (uWater > 0.5 && uModern > 0.5)`: w klasycznym trybie woda w obu widokach jest płaską sztuką
oryginału (sprawdzone: zrzut `bil`, `REG2_3D_LIGHTING=classic` — kafel bez fal, tylko tekstura).

**Strojenie.** Pierwsza wersja (gradient 1,05, mikronormalna 0,30, `specTint` do 1,05, `shininess` 64..190,
Fresnel ×0,80) dawała ostre białe smugi na całej powierzchni. Po zmniejszeniu amplitud (gradient 0,22,
mikronormalna 0,14), zwężeniu błysku (110..290), zmniejszeniu Fresnela (0,55) i dodaniu 2 czopów łamiących
pasmowość błysku woda ma drobne, rozproszone błyski i czytelne grzbiory, a sztuka (białe grzywy) zostaje.

**Diagnostyka.** `REG2_3D_WATERDBG=1` w `port/src/world3d_bake.cpp`: wypisuje pierwsze 16 komórek wody, bbox
i liczbę komórek wody na blok 32×32 (≥48). Wyniki: `bil` — 12 tekstur wody, 2231 komórek (pierwsza 56,0 lvl 0),
gęste bloki y 0..31, x 32..223; `wil` — 12 tekstur, 4860 komórek (pierwsza 54,0 lvl 0).

**Weryfikacja (hidden):**
- 3D `bil`, port `CAMAT=100,8,0 YAW=3.14159 PITCH=-0.35 CAMDIST=7` (i 5): woda z drobnymi błyskami, grzbietami
  i odbiciem nieba, sztuka kafla i biała piana widoczne; brak błędów kompilacji shaderów w logu;
- ruch: klatki 30 i 55 (ten sam widok) różnią się w obszarze wody o 25 499 px > 12 (błyski i grzbiory płyną);
- tryb klasyczny (`REG2_3D_LIGHTING=classic`): woda płaska, bez fal (zgodnie z README);
- top-down: wspólny `SceneWater`, przebieg rysuje się bez błędów w `wil` i `bil` (top-down w tym harnessie ma
  kamerę na `z = 1`, więc poziom 1 miasta zasłania wodę na poziomie 0 — samej wody w top-downie nie da się tu
  złapać bez zmiany wysokości kamery, ale program sceny, światło i kafle rysują się poprawnie);
- smoke `wil`/`bil`: `[models3d] 92 models, 147584 triangles, 0 failed`, exit 0; `water: 12 tile textures…`;
  `tools/upstream_report.py --check` zielone (26 plików upstream, wszystkie haki `ok`).
**Pliki:** `port/renderer/scene_shader.cpp`, `port/renderer/scene_shader.hpp`, `port/renderer/world3d.cpp`,
`port/renderer/gl_renderer.cpp`, `port/src/world3d_bake.cpp`, `docs-3d/{STATUS,README}-3D.md`.

## Tura 171 — mniejsza budka telefoniczna, ciągły strumień miotacza ognia w TPP, optymalizacja aut

**1. Budka telefoniczna za duża wobec NPC (`tools/blender/build_phone.py` → `assets/models/obj_0.glb`).**
Zgłoszenie: „model 3d jest za duży względem npc". Pomiary: sprite telefonu ma kanwę 32 × 30 px (0,50 × 0,47
komórki), ale **nieprzezroczysta sztuka** w niej to 25 × 29 px = **0,39 × 0,453** komórki (bbox alfa z atlasu
`code_obj1`, ramka `510`), a pieszy w 3D stoi **0,36** komórki (`ReadPedLook`: rig 0,422 × 0,85). Poprzednia budka
(0,48 szer. × 0,455 głęb. × 0,62 wys.) była 1,7× wyższa od postaci i szersza od sztuki o 23%. `add_box` skaluje teraz
autorskie wymiary przez (głębokość 1,0, wysokość 0,72, szerokość 0,8125): bryła **0,39 × 0,455 × 0,446** komórki
(ścianka tylna 0,45 wys., ścianki boczne 0,39 wys., grubości 0,036), 408 tri bez zmian, 5 materiałów, otwarty front
i oś obrotu bez zmian. Weryfikacja (`bil`, `REG2_3D_TESTPHONE=1`, zrzut TPP): budka ~1,25 wysokości pieszego, nadal
mieści się w kolizji obiektu (0,50 × 0,47).

**2. Miotacz ognia w TPP: ciągły strumień (`port/src/frame3d.cpp`, `port/renderer/models3d_draw.{hpp,cpp}`).**
Zgłoszenie: „to powinien być ciągły strumień". Cząstki `Particle_4C` stanu 31 (`EmitFlameStreamSegment`) chodzą po
klatkach `mDef112BaseSpriteIdx + 73..88` (w `bil` sprite'y 379..393, wymiary 0,03..0,19 × 0,25..0,50 komórki).
`HideSprite` rysował je jako zwykłe, litowane billboardy (ciemne karty zasłaniające strzelca). Teraz
`IsFlameStreamSprite` rozpoznaje tę rodzinę klatek (typ `code_obj2_8`, ramka 73..88) i woła
`PortModels3DDraw::AddFlame`: billboard **additive, bez oświetlenia i mgły** (`uEmissive` w shaderze sprite'ów,
`oColour = texel.rgb · 0,55`, `GL_SRC_ALPHA, GL_ONE`), szerokość `0,45·h`, wysokość `0,62·h`. Pass płomieni jest
w `Draw()` **po modelach**: test głębi włączony (gracz zasłania tylną część strumienia), zapis głębi wyłączony
(cząstki sumują się, nie zasłaniają się wzajemnie), blend i `uEmissive` przywracane po passie. Pozycje, klatki i
liczba cząstek pozostają grze — zmiana jest czysto prezentacyjna. Sprawdzone `bil` (`GIVEWEAPON=8`,
`FIRETEST=20:55`, klatki 24..52): strumień od rąk do celu jest ciągły (żółty rdzeń, pomarańczowe brzegi), bez
czarnych kart i bez smug; w klasycznym trybie również widoczny.

**3. Optymalizacja: przyczyną przycięć były tekstury aut, nie geometria (`models3d_draw.cpp`, `build_car.py`).**
Pomiar w ukrytym TPP (`bil`, llvmpipe, `GTA2GL_STATS=30`): `gpu wait` 11,6 ms/klatkę bez zmian, `REG2_3D_NOSHADOWS=1`
2,5 ms (cienie to główny koszt rasteryzacji w tym środowisku — nie modele), `REG2_3D_NOMODELS=1` 11,49 vs 11,63 ms
(modele kosztują **0,14 ms** — auta nie są wąskim gardłem wypełnienia). Natomiast telemetria `REG2_3D_TELEMETRY`
(every frame, 300 klatek) pokazała przycięcia w klatkach, w których tekstura auta była przebudowywana: **50,7 ms**
w klatce 2 i **29,7 ms** w klatce 236. Przyczyny w kodzie dynamiki z tury 168:
- `UpscaleLanczos()` wołało `Lanczos3()` (dwa `sin()` na `double`) dla **każdego tapa każdego texela**: benchmark
  124×128 px: 26,8 ms przy 4×, ~107 ms przy 8× — na głównym wątku;
- wpis `SpriteTex` jest współdzielony przez wszystkie auta tego samego typu, a próg skali wybierała każda
  instancja osobno z `entry.mScale`; dodatkowo histerezę nadpisywały progi bazowe (2,75/5,5), więc 2↔4 i 4↔8
  przełączały się przy niższych progach niż zamierzone, a dwa auta tego samego typu w różnej odległości mogły
  przebudowywać teksturę w tę i z powrotem **co klatkę**;
- w pętli rysowania były `getenv()` per instancja/materiał (`CARTEXSCALE`, `FADEDBG`, `FADEDIST`, `PEDMUTE`).

Poprawki:
- **`UpscaleLanczos`**: wagi Lanczosa precomputed na fazę (`LanczosTable`, dla skali całkowitej jest `scale` faz),
  wiersz źródła rozpakowany raz do floatów premultipli, bez `sin()` w pętli, unsharp bez kopii całego bufora;
  benchmark: **4× ~8 ms (3,4× szybciej), 8× ~29 ms (3,7× szybciej)**.
- **Jedna skala na sprite na klatkę**: `EnsureSpriteEntry` tworzy wpis bez uploadu; przed pętlą modeli pass koloru
  zbiera klucze sprite'ów planu, liczy największe `CarTextureExact` po **wszystkich** instancjach noszących dany
  sprite i wybiera `CarTextureTier` z prawdziwą histerezą (2→4 > 3,3; 4→2 < 2,2; 4→8 > 6,6; 8→4 < 4,4; limit 1024
  px). Passy cieni nie tworzą ani nie uploadują tekstur (shader w głębi ich nie próbkuje). Efekt: auto od razu
  dostaje właściwy próg (`[cartex] 60x104 scale 0 -> 2` zamiast `0 -> 4` i `4 -> 2`), a skok **29,7 ms w klatce
  236 zniknął** (16,6 ms); 10 zmian skali w 300 klatkach → 9.
- **Culling instancji w passie koloru**: `GpuModel` liczy sferę otaczającą w osiach lokalnych levelu; instancja za
  okiem / poza stożkiem kamery / poza zasięgiem gry (`FadeAt = 0`) nie idzie do sterownika (passy cieni bez zmian,
  żeby cień nie znikał). `getenv` w pętli zamienione na cache statyczny.
- **Mniej materiałów aut**: w `build_car.py` scalone materiały o identycznym stanie shadera — `car_tyre` i
  `car_underbody` → `car_trim` (slot ciemny), `car_rim` → `car_chrome` (slot jasny); drzwi i lampy zostają osobno.
  Wszystkie 83 auta przebudowane: **1057 → 828 prymitywów** (średnio 12,7 → 10,0, max 17 → 14), trójkąty bez zmian
  (**126 296**), wygląd identyczny (zrzut testowego auta 36 przed/po). To ~230 mniej draw calli na przebieg (kolor
  + 3 passy cieni, gdy auta są w kadrze).

**Weryfikacja:** ukryty smoke `bil`/`wil`: `[models3d] 92 models, 147584 triangles, 0 failed`, `car models: 83
vehicles in the table, 0 without a model`, exit 0; brak błędów shaderów w logach; `REG2_3D_CARTEXSCALE=1` i
`REG2_3D_SPRITEUPSCALE` działają; `tools/upstream_report.py --check` zielone (0 zmian w plikach upstream w tej
turze); zrzuty: budka vs gracz (`phone_after.png`), strumień ognia (klatki 24..52), testowe auto 36 z teksturą
planu, wil po cullingu. **Pliki:** `tools/blender/build_phone.py`, `assets/models/obj_0.glb`,
`tools/blender/build_car.py`, `assets/models/car_*.glb`, `port/src/frame3d.cpp`,
`port/renderer/models3d_draw.cpp`, `port/renderer/models3d_draw.hpp`, `docs-3d/{STATUS,README}-3D.md`.
`/tmp/lv11` posprzątane.

## Tura 172 — płytki nad wodą, widoczny shader wody, budka w obrocie sprite'a, drzewa zamiast lewitujących krzaków

**1. Błędne płytki „ziemi" nad wodą przy moście (`port/src/world3d_bake.cpp`).**
Zgłoszenie (zrzut z `bil` 155,8 lvl 2, most na Lubyance): po bokach/pod balkonami w 3D widać pływające płytki
kolorowej ziemi, których w top-downie nie ma. `REG2_3D_PICK` na płytkę trafił w komórkę 154,7 na z = 1,97, batch
9324 — to `paveCells` („pustą komórkę poziomu 1 zastaw `prevTexture`"), który warunek miał
`pBelow->mLid != 0`, a pod mostem na poziomie 0 leży **woda** (kafel 608), więc każda pusta komórka nad wodą
dostawała losowy kafel poprzedniej komórki. Teraz `belowWater = PortWorld3D::IsWaterTexture(faceTexture(pBelow->mLid))`
i komórka nad wodą nie jest brukowana (nad litym gruntem mechanizm zostaje). Weryfikacja: widok mostu
(`CAMAT=155,8,2 YAW=0.0175 PITCH=-0.314 CAMDIST=4.2 NOCAMCOLLIDE=1`) — pływające płytki zniknęły, top-down bez
zmian (2D rysuje własną warstwę).

**2. „Nie ma w ogóle shadera wody" (`port/renderer/gbh_api.cpp`, `port/renderer/scene_shader.cpp`).**
Dwie przyczyny:
- **top-down nie dostawał flagi wody**: `Resolve` w `gbh_api.cpp` wołał `SetTextureWater` tylko w bloku uploadu
  (`if (pData->mDirty[variant])`), a lista wody (`PortWorld3D::IsWaterTexture`) jest wypełniana przez bake 3D,
  który w widoku z góry może ruszyć **po** pierwszym uploadzie kafli — wtedy `RTexture::mWater` zostawało `false`
  i top-down rysował wodę bez shadera. Teraz flaga jest ustawiana przy **każdym** `Resolve` (po uploadzie);
- **w 3D fale były zbyt subtelne z typowych kątów**: przy moście (kamera ~3,7 nad wodą, patrzy w dół ~20°) woda
  prawie nie różniła się od klasycznej (porównanie pikseli: średnia różnica 20/255, głównie przyciemnienie),
  bo Fresnel/normalne dawały mało, a błysk słońca trafiał gdzie indziej. `SceneWater` w `scene_shader.cpp`:
  przechył normalnej `(-g·0,38) + mikronormalna·0,26` (było 0,22/0,14), modulacja koloru `0,90+0,20·hn`
  (było 0,95+0,08), dołki `mix(deep, 0,16..0,36)` i grzbiory `shallow·(0,05..0,17)`, piana ≤ 0,16;
  Fresnel `0,06 + 0,94·(1−N·V)^4` z miksem `0,12 + 0,58·fres` (≤ 0,68), horyzont jaśniejszy (biel 0,60),
  zenit chłodniejszy (błękit 0,55) — fale odbijają między tymi barwami nawet patrząc z góry; szerszy błysk:
  `specTint = 0,20 + 0,34·specMap`, `shininess = mix(36, 120, specMap)` (było 110..290).
  Weryfikacja: widok mostu — wyraźne, płynące pasma fal i jaśniejsze grzbiory (jak w porcie); port
  (`CAMAT=100,8,0 YAW=3.14159 PITCH=-0.35 CAMDIST=5`) — nadal bez przepalenia, błyski i fale czytelne;
  tryb klasyczny nadal płaski.

**3. Budka telefoniczna: rozmiar jak obrócony sprite (`tools/blender/build_phone.py`, `assets/models/obj_0.glb`).**
Zgłoszenie: „jej rozmiar powinien być tego samego co sprite". Telefon niesie rot 360 (90°; `kAng16ToRadians =
2π/1440`), a nieprzezroczysta sztuka sprite'a to 25 × 29 px (0,39 × 0,453 komórki): po obrocie 25-pikselowy bok
(głębokość od otworu do ścianki) idzie na **świat y**, a 29-pikselowy na **świat x**. Tura 171 miała te osie
zamienione (0,39 szer. × 0,455 głęb.). Teraz `DEPTH_SCALE=0,8585`, `WIDTH_SCALE=0,9440`, `HEIGHT_SCALE=0,72`
→ bryła **0,453 szer. × 0,39 głęb. × 0,446 wys.** (glTF x = 0,391 głęb., z = 0,453 szer.), 408 tri, 5 materiałów,
otwarty front na -x bez zmian. Sprawdzone `REG2_3D_TESTPHONE=1` w `bil` — budka ~1,25 wysokości pieszego.

**4. Drzewa z mapy zamiast lewitujących krzaków (`port/src/world3d_bake.cpp`, `port/renderer/world3d.cpp`,
`port/src/frame3d.cpp`, `port/renderer/models3d_draw.cpp`).**
Zgłoszenie: „podaj modele drzew zamiast lewitujących kraków". Przyczyna: w GTA2 drzewo to **objętość bloczków** —
2×2 komórki płaskich pokryw z cut-outową sztuką gałęzi na poziomie korony (`bil`: kafle 219/220, `wil`: 856) i
slopowane bloczki nad nimi (`slope c4/c8/cc/d0`, pokrywa 1023, ściany z tą samą sztuką liści — `bil` 220, `wil`
849). W 3D te płaskie/na ścianach powieszone obrazki gałęzi czytały się jako lewitujące krzaki (w `wil` było widać
„choinki" z bloków korony nad modelem krzaka). Rozwiązanie:
- `tileIsFoliage` w `world3d_bake.cpp` rozpoznaje sztukę liści po pikselach (cut-out, < 50% nieprzezroczystych,
  ciemna oliwkowa zieleń: średnia jasność < 60, `g ≥ r`, `g−b ≥ 15`, `g−r ≤ 15` — odrzuca siatki, rury, drewno i
  jaskrawe zielone daszki `wil` 111/121/123);
- `blockIsTree` uznaje blok za drzewo, gdy którykolwiek jego face (pokrywa lub ściana) ma kafel liści; taki blok
  jest pomijany w pętli bake'u: `PortWorld3D::TruncateCapture(before)` odrzuca to, co gra narysowała dla niego,
  a bake nie buduje mu żadnych naprawianych ścian/pokryw;
- po bake'u bloki drzew są grupowane w stopy 2×2 (gęste grupy dzielone siatką 2×2), każda dostaje jeden model
  `tree_0` (`AddMapTreeModels` w `frame3d.cpp`), z podstawą na najwyższej nie-drzewnej powierzchni poniżej
  (`groundZ`) i skalą z najwyższego poziomu korony `(maxLevel+1+0,10−groundZ)/2,25` (0,40..1,35, ±6% z hash,
  losowy obrót). Wynik: `bil` 952 bloki → **119 drzew**, `wil` 576 bloków → **72 drzewa**;
- modele drzew nie wygasają `FadeAt` (to sceneria, widoczna jak kafle świata — `pModel->mKind == 4` w
  `models3d_draw.cpp`), a w top-downie wchodzą do mapy cienia przez `PortModels3DDraw::Draw` w `BeginShadow`
  (żeby parki dalej rzucały cień po usunięciu bloków korony). Widok top-down 2D bez zmian.
Weryfikacja: `wil` (`CAMAT=45,15,1 YAW=0.7854 PITCH=-0.25`) przed: krzak-model + wisiąca „choinka" z bloków,
po: trzy pełnowymiarowe drzewa z pniem, bez krzaków/choinek; `bil` (`CAMAT=182,193,3`, dziedziniec) — drzewa
widoczne w tle; `REG2_3D_NOMODELS=1` w `wil`: drzewa znikają (były modelami), wcześniej zostawały bloki.

**Weryfikacja końcowa:** ukryty smoke `bil`/`wil`: `[models3d] 92 models, 147584 triangles, 0 failed`,
`car models: 83 vehicles in the table, 0 without a model`, `world baked: bil 359272 / wil 298557 triangles`
(ubyło ok. 1,6–2,8 tys. trójkątów bloków drzew), exit 0; `GTA2GL_STATS=30`: `bil` 66,4 fps / `gpu wait` 10,5 ms,
`wil` 65,5 fps / 11,8 ms (bez regresji wobec tury 171); top-down modern (`REG2_2D_SELFTEST` na moście) — bake
przechodzi, brak błędów shaderów; `tools/upstream_report.py --check` zielone (26 plików upstream, `ok`).
**Pliki:** `port/src/world3d_bake.cpp`, `port/renderer/world3d.cpp`, `port/renderer/world3d_capture.hpp`,
`port/renderer/scene_shader.cpp`, `port/renderer/gbh_api.cpp`, `port/renderer/models3d_draw.cpp`,
`port/src/frame3d.cpp`, `tools/blender/build_phone.py`, `assets/models/obj_0.glb`,
`docs-3d/{STATUS,README}-3D.md`. `/tmp/lv12` posprzątane.

## Tura 173 — naprawa ładowania modeli w TPP, woda jako falująca tafla z odbiciem świata (bez pasków)

**1. „Przestały się ładować wszystkie modele w widoku TPP" (`port/renderer/models3d_draw.cpp`).**
Regresja z tury 172: w `TopDownLighting` (przebieg cienia top-downu) wołaliśmy `PortModels3DDraw::Ensure(gl)` dla
cieni drzew, a to dzieje się na pierwszej klatce — **zanim** `PresentTpp` wykona `Load(".")` i wczyta addony
(`PortModels3D::Count() == 0`). `Ensure` w tej sytuacji budował tylko program sprite'ów i ustawiał `sReady = true`
bez programu modeli (`sProgram.mId == 0`), więc później, gdy modele były już wczytane, `Ensure` wracał od razu
„gotowe" i **każdy model w TPP był pomijany** (log: `[modeldbg] start: … program 0 ok 0`). Teraz:
- blok budowy programu sprite'ów ma warunek `if (sSpriteProgram == 0)` (nie przebudowuje się przy kolejnych
  wywołaniach),
- gałąź `PortModels3D::Count() <= 0` zwraca `true` **bez** ustawiania `sReady`; kolejne `Ensure` po wczytaniu
  addonów buduje program modeli i dopiero wtedy ustawia `sReady`.
Sprawdzone w normalnym starcie TPP (`REG2_3D_TPP=1`, bez selftestu, `bil`, `REG2_3D_TESTPHONE=1`): telefon i
postać znów są modelami; top-down start (`REG2_3D_MODELDBG=1`) buduje program modeli (`program 36 ok 1`) jeszcze
przed przełączeniem; smoke `bil`/`wil`: `92 models, 147584 triangles, 0 failed`.

**2. Woda: falująca tafla zamiast ukośnych pasków + odbicie świata (`scene_shader.cpp`, `pass3d.{hpp,cpp}`,
`world3d.cpp`, `models3d_draw.cpp`, `shader_common.cpp`, `frame3d.cpp`).**
Zgłoszenie: „shader wody jak w paski, a bardziej jak falująca tafla — ukośne paski wyglądają sztucznie" oraz
„bardziej realistyczny wraz z odbijaniem świata". Przyczyny: (a) `SceneWater` składało normalną z 6 kierunkowych
pociągów sinusów o stałych kierunkach — na tafli dawały równoległe ukośne pasma; (b) mapa `WaterSpecularMap` była
też zbudowana z kierunkowych harmonicznych; (c) woda odbijała tylko proceduralne niebo.
- **`WaterSpecularMap`**: wygenerowana z **izotropowego, periodycznego szumu wartości** (oktawy 5/11/23/41,
  amplitudy 1,0/0,55/0,30/0,16, deterministyczny hash) — RG = normalna z gradientu (`−∂h·11`), B = błysk (niskie
  + wysokie oktawy), A = grzbiet. Brak kierunku = brak pasków.
- **`SceneWater`**: dwa wolne falowania (`ph1/ph2`, przeciwne kierunki) dają ogólną kołyszącą się taflę, a trzy
  warstwy mapy (skale 0,105 / 0,245 / 0,56 komórki, różne dryfy, każda wyginana normalną poprzedniej) dają
  kłębki fal; normalna `n + gs·0,40 + micro·0,46`; `hn` z warstw A + fale; `specMap` z B warstw 2/3 + jasność
  sztuki → `specTint = 0,12 + 0,20·specMap`, `shininess = mix(36, 110, specMap)`; kolor: modulacja ±10%
  (`0,94 + 0,10·hn`), piana ≤ 0,06.
- **Planarne odbicie świata**: w `PortPass3D` powstał cel odbicia (RGBA8 + głębia, rozmiar klatki,
  `BeginReflection`/`EndReflection`/`ReflectionTexture`, `ClearColor 0,0,0,0`), a `frame3d.cpp` renderuje do niego
  świat, modele i sprite'y z kamery odbitej względem płaszczyzny wody `PortWorld3D::WaterSurfaceZ()` (z lidu komórek
  wody; w `bil`/`wil` z = 1,0), po mapach cienia i przed głównym `Begin`. Shadery świata, modeli i sprite'ów mają
  `uReflectionClipOn`/`uReflectionClipZ` (w `CameraGlsl`) — odcinają wszystko poniżej `waterZ + 0,02`, więc woda
  nie odbija sama siebie, a tło celu zostaje przezroczyste (alfa 0). `SceneWater` próbkuje cel z jednostki 9
  (`uReflectionTex`, `uScreenSize`), przesuwa próbkę normalną fali (`warp = outNormal.xy·(0,022 + 0,016·fres)`)
  i rozmywa trzema tapami w premultiplied alpha, mieszając z odbiciem nieba wagą pokrycia; końcowy miks
  `0,16 + 0,70·fres` (≤ 0,82). Klasyczny tryb i top-down nie rysują tego przebiegu (`uReflectionOn = 0`).
  Koszt (`harbor`, `GTA2GL_STATS=30`): 9,61 ms z odbiciem vs 8,78 ms bez (~0,8 ms/klatkę).
- **Diagnostyka**: `REG2_3D_NOWATERREFLECT=1` (A/B bez odbicia), `REG2_3D_REFLECTIONSHOT=<png>` (podgląd celu
  odbicia).
**Weryfikacja:** zrzuty `harbor` (widok portu) i `bridge` (most 155,8) w `bil`: woda bez ukośnych pasków —
organiczne, ruchome kłębki/plamy fal i odbicie ściany/nieba (harbor), spokojniejsza tafla z refleksami (bridge);
brak błędów shaderów; `REG2_3D_TPP=1` normalny start: modele wracają; top-down start bez błędów; smoke
`bil`/`wil`: `92 models, 147584 triangles, 0 failed`, `car models: 83, 0 without`, exit 0;
`tools/upstream_report.py --check` zielone. **Pliki:** `port/renderer/models3d_draw.cpp`,
`port/renderer/scene_shader.cpp`, `port/renderer/pass3d.{hpp,cpp}`, `port/renderer/world3d.cpp`,
`port/renderer/world3d_capture.hpp`, `port/renderer/shader_common.cpp`, `port/src/world3d_bake.cpp`,
`port/src/frame3d.cpp`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv13` posprzątane.

## Tura 174 — dekoracje płasko jak w top-downie, 32 światła w nocy bez migotania, więcej detali budki

**1. Lampy/dekoracje obrócone o 90° i wiszące w powietrzu — usunięcie „stawiania" obiektowych pokryw
(`port/src/world3d_bake.cpp`, `port/renderer/world3d.cpp`, `port/renderer/world3d_capture.hpp`).**
Zgłoszenie (zrzut z `wil`, komórka 199,240 lvl 2, kafel 737): dwie lampy na ścianie stały pionowo, obrócone o 90°
i uniesione w połowie ściany; w top-downie gra rysuje je **płasko** na pokrywie poziomu. Przyczyna: pass
`StandUpObjectLids` z tury 129 (poprawiany w 165/166) brał każdą wyciętą, w większości pustą pokrywę obiektową,
która miała obok ścianę, i stawiał ją pionowo na ścianie z górą na wysokości pokrywy. Tura 165 wykluczyła tylko
kable (ciągi sąsiednich pokryw), więc izolowane lampy, daszki i znaki dalej były obracane i wieszały się w powietrzu.
Teraz **cały pass usunięty** (`StandUpObjectLids` wraz z `ObjectLid` i `REG2_3D_FLATLIDS`): wszystkie wycięte
obiekty zostają płasko, dokładnie tam i w tej samej orientacji, w której rysuje je gra/top-down (tak jak kable od
tury 165). `tileIsObject` dalej wyłącza je z masy/undersides; log `object lids: ... stood up` zniknął.
**Audyt renderera 3D vs top-down** (co 3D dodaje lub czyta inaczej i dlaczego zostaje):
- zostają świadome wyjątki: obniżenie jezdni o 0,03 (`kerb`), brukowanie pustych komórek nad litym gruntem
  (`paveCells`, bez wody), spody komórek (`undersides`), domykanie elewacji z sąsiada (`wallsGap`), ziemia bez
  pokrywy brana z sufitu nad nią, naprawy kafli 0 z sąsiada/wspólnego, pudła na dziury, `tileIsFoliage` z
  modelami drzew zamiast bloków korony;
- usunięte: jedyna błędna transformacja orientacji — `StandUpObjectLids` (pionowe obracanie dekoracyjnych pokryw).
Top-down 2D (`gl_renderer`) bez zmian. `wil`: świat **297 793** tri, `bil`: **358 936** tri. Weryfikacja:
`REG2_3D_TOPDOWN3D=1 REG2_3D_TOPDOWNDIST=8` na 199,2 240,1 — lampy leżą płasko pod krawędzią dachu jak overlay
w top-downie (wcześniej pionowe słupki na ścianie), TPP z `CAMAT` na 200,239 — brak wiszących obiektów.

**2. Światła w nocy nagle się włączają/wyłączają — limit 16 → 32 i stabilizacja wyboru
(`port/renderer/shader_common.cpp`, `port/renderer/pass3d.cpp`, `port/src/frame3d.cpp`).**
Przyczyna: klatka zbierała setki świateł w promieniu 64 komórek i zostawiała **16** najlepszych, a `SmoothLights`
miał 32 wpisy i przy przepełnieniu pomijał nowe światła albo ucinał aktywne przy przepisywaniu wyjścia (bufor
16) — bez histerezy wyboru dwa światła o podobnym wyniku zamieniały się miejscami przy ruchu gracza o piksel,
co w shaderze wyglądało jak mignięcie/switch. Teraz:
- `kMaxDynLights` w GLSL i `kMaxDynamicLights` w `pass3d.cpp` = **32**, `sLights[32]`, wybór do 32;
- `SmoothLights`: bufor **64** wpisów, wyjście najpierw **wszystkie aktywne** światła, dopiero resztę miejsc
  dostają wygasające; przy pełnym buforze nowe światło przejmuje slot najbliższy zgaśnięcia zamiast być pomijane;
- histereza: światła wybrane w poprzedniej klatce (w promieniu 2 komórek) dostają mnożnik 1,25 wyniku, więc
  ranking nie oscyluje na granicy 32.
Weryfikacja: `wil`, `REG2_3D_HOUR=23 REG2_3D_LAMPDBG=1` — `[lampdbg] lights share 1.00, 32 lights`, pełna lista
32 świateł, brak błędów shaderów, exit 0, zrzut nocy poprawny.

**3. Więcej detali i „tekstur" w modelu budki (`tools/blender/build_phone.py`, `assets/models/obj_0.glb`).**
Zgłoszenie z propozycją blue public payphone: dodane detale z referencji, bez zmiany obrysu (0,453 szer. × 0,39
głęb. × 0,446 wys.), frontu na -x ani otwartej alkowy: **1104 tri** (było 408), **9 materiałów** (nowe
`booth_label`, `booth_ink`, `booth_steel_dark`, `booth_key`):
- skorupa: okap nad tylną ścianką (stopniowana listwa, nie dach nad całym wnętrzem), wzmocnione narożniki boków,
  zewnętrzne panele z 4 śrubami na stronę, dwa stalowe uchwyty montażowe z boltami na górze;
- aparat: ciemna ramka i tło, szczotkowana stalowa płyta czołowa, 12 jasnych klawiszy w ciemnym gnieździe,
  stalowa płyta automatu z ciemną szczeliną, płyta z napisami (2 linie), lewa instrukcja (4 linie), dolna
  instrukcja (2 linie), stalowa skrzynka zwrotu monet z ciemnym wgłębieniem i listwą, panel z zamkiem, 4 śruby
  narożne, stalowa półka z dwoma wspornikami;
- słuchawka: stopniowany pomarańczowy/beżowy (kolor z gry) uchwyt z dwoma końcami (muszla + czapka), ciemne
  widelce, skręcony kabel z 6 ogniw i przewód do obudowy; szyld na przedniej listwie okapu.
Świeci nadal **tylko** materiał `booth_handset` (slot 3), rama bierze kolor gangu (slot 0). Weryfikacja:
`REG2_3D_TESTPHONE=1` w `wil` z frontu (kamera na -x) — widoczny okap, płyta z klawiaturą i napisami, skrzynka
zwrotu, półka, słuchawka; `[models3d] 92 models, 148280 triangles, 0 failed` (+696 tri = 1104−408).

**Weryfikacja końcowa:** build `cmake --build build-3d-linux -j16` czysty; ukryty smoke `bil`/`wil` normalny
start TPP (`REG2_3D_TPP=1 REG2_3D_MAXFRAMES=60`): exit 0, `92 models, 148280 triangles, 0 failed`,
`car models: 83 vehicles in the table, 0 without a model`, `world baked: bil 358936 / wil 297793`;
`REG2_2D_SELFTEST` na `wil` — exit 0; top-down 3D na lampach — płasko; `tools/upstream_report.py --check`
zielone (26 plików upstream, 33 forka). **Pliki:** `port/src/world3d_bake.cpp`, `port/renderer/world3d.cpp`,
`port/renderer/world3d_capture.hpp`, `port/renderer/shader_common.cpp`, `port/renderer/pass3d.cpp`,
`port/src/frame3d.cpp`, `tools/blender/build_phone.py`, `assets/models/obj_0.glb`,
`docs-3d/{STATUS,README}-3D.md`. `/tmp/lv14` posprzątane.

## Tura 175 — assety w sekcjach, opcje SHADERS/3D VIEW, zasięg cienia i światła w nocy, stabilne audio 3D

**1. Assety 3D uporządkowane w sekcje i kopiowane przy buildzie (`assets/`, `port/cmake3d.cmake`,
`port/renderer/models3d.cpp`, `tools/`).** `assets/models` jest teraz podzielone na `cars/` (83 auta + `index.json`),
`peds/` (3 pedsy + `ped_index.json`), `objects/` (`obj_0.glb`) i `vegetation/` (3 drzewa + 2 krzaki); specy to
`assets/specs/cars/` (`cars.json`, `car_spec_NNN.json`, `car_anatomy.json`, `doors.json`, `sections_prior.json`) i
`assets/specs/peds/ped_spec.json`. `PortModels3D::ListGlb` czyta `addons/models` rekurencyjnie
(`recursive_directory_iterator`, ścieżki względne sortowane), `modelsheet.py` również; `build_models.py` zapisuje do
`models/{cars,peds,vegetation}` i `specs/{cars,peds}`. `reg2_assets` kopiuje całe drzewo do `<build>/addons` (obok
binarki) i `GTA2 DATA/addons`; sprawdzone: 92 pliki `.glb` w obu miejscach, `[models3d] 92 models, 148280 triangles,
0 failed`, `car models: 83 vehicles in the table, 0 without a model`.

**2. Dwie nowe opcje menu w osobnym module (`port/src/options3d.{hpp,cpp}`, `settings.{hpp,cpp}` tylko haki).**
- **SHADERS** w GRAPHICS (domyślnie ON, rejestr `port_3d_shaders`): `PortLighting::SetModern` przełącza w locie
  nowoczesne światło/cienie/wodę obu widoków; `REG2_3D_LIGHTING` nadal jest przełącznikiem pomiarowym.
- **3D VIEW** w GAME (domyślnie ON, rejestr `port_view_3d`): start w TPP/3D, `SetView3D` zmienia widok, `V`
  przełącza i zapisuje wybór. (W kodzie nie ma trybu FPP — opcja steruje istniejącym widokiem 3D/TPP.)

**3. Oświetlenie i cień w nocy (`frame3d.cpp`, `pass3d.cpp`, `scene_shader.cpp`).** Zasięg pudełka cienia 3D
130 → **180** komórek, kaskada bliska 24 → **32** (ostry cień do ~26 komórek, crossfade 25,6–30,7), zbieranie świateł
64 → **96** komórek (32 świateł w shaderze bez zmian). Poprawiony `lowSun`: warunek łapał pełną noc (`day=0`,
`mLights=1`) i zabarwiał noc na ciepło; teraz ciepły tylko zmierzch/świt (`day` 0,05..0,5), noc chłodna jak w
top-downie. Top-down nadal ma 26 komórek cienia.

**4. Dźwięk 3D bez znikających dźwięków (`frame3d.cpp UpdateSound3DMode`, `port/compat/src/miles3d.cpp`,
`Source/sound_obj.cpp`).** Usunięte wyłączanie `Set3DSound(0)` przy powrocie do top-downu (reinicjalizacja
`Terminate/Reset3DSamples` ucinała grające głosy); 3D provider włącza się raz i zostaje włączony, a top-down tylko
zeruje pozę słuchacza. `AIL_start_3D_sample` zawsze odtwarza bufor/pętlę (`SetLoopState`) bez polegania na stanie
źródła, `AIL_set_3D_sample_info` odrzuca puste próbki; `sound_obj::AddSampleToRequestedQueue` synchronizuje
`mnEmittingVolume` z `mnVolume` również dla próbek 2D w trybie 3D.

**Weryfikacja:** `tools/build3d.sh` czysty; smoke `wil` (bez `REG2_3D_TPP`): domyślny TPP startuje, 92 modele,
`3D sound: OpenAL Soft`; opcja `port_3d_shaders=0` → tryb klasyczny bez błędu; `port_view_3d=0` +
`REG2_2D_SELFTEST` → start top-down, zrzut zapisany; `tools/upstream_report.py --check` zielone (wszystkie hunk
markowane); `/tmp/lv15` posprzątane.

## Tura 176 — czysty runtime (binarka + biblioteki + assets), większy zasięg cieni i 64 światła w 3D

**1. Runtime obok CMake (`tools/build3d.sh`, `port/cmake3d.cmake`, `port/renderer/models3d.cpp`).**
CMake buduje teraz w `../build-3d-linux-cmake` (cache, `CMakeFiles`, `build.ninja`, biblioteki statyczne, generowane
`reg2_commit.h`/`reg2_version.h`), a wynik runtime ląduje w `../build-3d-linux`: tylko `reg2`, biblioteki runtime
kopiowane przez POST_BUILD (jeśli są) i `assets/` (`models/` + `atlases/`). `tools/build3d.sh` czyści ewentualne
stare pliki CMake/nagłówki/statyczne biblioteki z runtime i stary `addons/` w runtime, gdy jest już `assets/`.
`reg2_assets` kopiuje repo `assets/` do `<runtime>/assets` i `../GTA2 DATA/addons`. Loader szuka zarówno
`addons/models`, jak i `assets/models` (rekurencyjnie, razem z arkuszami z `<root>/atlases`).
**Weryfikacja:** `find build-3d-linux` = `reg2` + `assets/{atlases/**, models/**}` (18 MB, 0 plików cmake/.h/.a);
`build-3d-linux-cmake` 15 MB; smoke z runtime (bez `addons` w folderze gry):
`addons found from .../build-3d-linux/: 92 models`, `models: 92 from .../build-3d-linux/assets`,
`sheet .../assets/atlases/{car,ped}.rgba`, exit 0.

**2. Zasięg cienia i limit świateł w 3D (`port/renderer/pass3d.cpp`, `shader_common.cpp`, `port/src/frame3d.cpp`).**
Pudełko słońca 3D `180 → 280` komórek (fade 218–280; cała płaszczyzna kamery 220 bez zanikania cienia), kaskada
bliska `32 → 48` komórek (crossfade 38,4–46,1), zbieranie świateł `96 → 160` komórek, limit dynamicznych świateł
`32 → 64`. Shader pakuje światła w trzy tablice `vec4` (`uDynPosRange`, `uDynColourCeil`, `uDynDir`), a
`SmoothLights` ma bufor 128; wybór top-64 przez `std::partial_sort` na 4096 kandydatów (bufory zbierania 1024 →
4096). Mapowanie lampy do cienia ma histerezę 1,25 dla poprzedniej lampy, żeby przy podobnych latarniach cień nie
przeskakiwał. **Weryfikacja:** `REG2_3D_HOUR=23 REG2_3D_LAMPDBG=1`: `[lampdbg] lights share 1.00, 64 lights`,
brak błędów shaderów, zrzut nocny poprawny, exit 0. `/tmp/lv16` posprzątane.


## Tura 177 — przyczyna „cieni, które ładują się przed oczami" w nocy: jedna mapa lampy + cień modelu bez zanikania

**Przyczyna (znaleziona w kodzie i na zrzutach, nie przez kolejne zwiększanie zasięgu).**
1. `PortPass3D::BeginLampShadow` rysował **jedną** perspektywiczną mapę dla **jednej** lampy wybranej przez
   `range/(distance+1)` z histerezą. Wszystkie pozostałe lampy świeciły w `Shade` bez cienia (`i == uLampIndex`
   tylko dla jednej), a gdy wybór przeskakiwał na kolejną lampę, jej cień pojawiał się od razu w całej plamie, a
   stary znikał. Zwiększanie `SHADOWEXTENT`/limitu świateł nie mogło tego naprawić — cień lampy nie jest cieniem
   słońca i nadal istniał tylko dla jednego światła.
2. `PortModels3DDraw::Draw` w przebiegu głębi (słońce/lampy) nie liczył `FadeAt`: model zanikał na krawędzi
   zasięgu rysowania gry (9–10,6 komórki), a jego cień w mapie miał pełną siłę od razu, więc pojawiał się przed
   modelem. Do tego przebiegi lamp nie cullowały modeli po kuli lampy, więc każdy slot rysował całą ulicę.

**Poprawka.**
- `port/renderer/pass3d.cpp/.hpp`: atlas głębi lamp **2×2 (4 sloty po 1024²)**; `BeginLampShadows()` wybiera do
  4 lamp (zasięg `range+16`, kara za lampy za kamerą) i przypisuje je do stałych slotów z histerezą 1,25, więc
  latarnia zostaje w swoim slocie, póki jest w zasięgu. `BeginLampShadowPass(slot)` renderuje tylko kafel slotu
  (viewport + scissor clear), `EndLampShadowPass()` kończy; `LampShadowCentre/Reach` dotyczą aktualnego slotu.
  `LookUpLight`/`UploadLight` wysyłają tablice `uLampPosA...uLampNearFarA` per slot (zapytania `[s]`, bo port nie
  ma `glUniform*fv`), a `uLampShadowTexel`/`uLampShadowMap` są wspólne dla atlasu.
- `port/renderer/shader_common.cpp`: `ShadowLampSlot(world, slot)` mapuje lokalne uv na kafel atlasu
  `(tile + uv) * 0.5` i liczy bias w rozdzielczości kafla; `Shade` mnoży każdą lampę przez jej slot, jeśli ma
  `uLampIndexA[s] >= 0`; `LampShadowDepth(world, slot)` dla podglądu. Podgląd `REG2_3D_LAMPSHADOWVIEW=1` pokazuje
  minimum członów wszystkich aktywnych slotów, `=2` głębię slotu 0.
- `port/renderer/models3d_draw.cpp`: w przebiegu głębi modeli liczony jest ten sam `FadeAt` co w kolorze; shader
  modelu w `uShadowPass` odrzuca fragmenty world-space stipple, gdy `uFade < 1`, więc cień auta/pieszego zanika
  razem z modelem zamiast wyskakiwać. `sCarShadowDraw` wyłącza ten fade w top-downowym przebiegu aut
  (`DrawCarShadows`), żeby mapa cienia top-downu nadal dostawała wszystkie auta. Przebiegi lamp cullują modele i
  karty sprite'ów po kuli lampy (`LampShadowReach + promień`), więc 4 sloty nie mnożą rysowania całej ulicy.
- `port/src/frame3d.cpp`: pętla po slotach lamp (`BeginLampShadows` → `BeginLampShadowPass` → świat+modele →
  `EndLampShadowPass`).

**Weryfikacja:** `tools/build3d.sh` czysty; nocny smoke `wil` (23:00): `[lampshadow] 4 slots active` z czterema
różnymi latarniami w slotach, brak błędów GL (`[modeldbg] err 0`), `REG2_3D_LAMPSHADOWVIEW=1` pokazuje cienie kilku
lamp naraz, zrzut `FULLSHOT` poprawny; bieg 350 klatek po ulicy bez błędów shaderów; `tools/upstream_report.py
--check` do sprawdzenia na końcu; `/tmp/lv17` posprzątane.

## Tura 178 — dach B-Type i generatory, HUD współrzędnych (F5), cienie niezależne od obrotu kamery, audyt i optymalizacje

**1. B-Type: dach wchodził na szybę (`tools/spritescan.py`, `tools/blender/build_car.py`).**
Przyczyna: `_reconcile_cabin` akceptował zmierzone przez sztukę pasma szyb tylko wtedy, gdy offset z tabeli gry
(`front_window`/`rear_window`, pozycje bicia szyb bocznych) wpadał w pasmo z tolerancją 3 % długości. Dla B-Type
sztuka daje szybę 41..46, dach 47..113, tylną 114..117, a tabela 34/106 — oba pasma były odrzucane i zastępowane
syntetycznymi 34..37/38..101/102..106, więc dach zaczynał się 9 wierszy za blisko maski i przykrywał malowaną
szybę. Tolerancja okna dopasowania to teraz 10 % długości (nadal odrzuca pasma z końca auta, np. Taxi Xpress
76..77 vs 34), a dla B-Type/Furore GT/GT-A1/Michelli Roadster używane są pasma sztuki. Dach w `build_threebox`
jest teraz łukiem (`0.045·sin` w trzech stacjach) z gładkim `smoothstep` na szybach zamiast prostokątnej płyty,
a `cabin_station` nie pozwala fastbackom (A-Type/Z-Type) odwrócić przekroju przy tylnym pokładzie — audyt nie
znajduje już ani jednego trójkąta z odwróconą normalną (było 4).

**2. Audyt i optymalizacja generatora modeli (`tools/build_models.py`, `tools/blender/build_car.py`).**
`build_models.py` po buildzie liczy i wypisuje trójkąty per rodzina (audit cars/objects/peds/vegetation/total).
Wynik po zmianach: 92 modele, **146 392 trójkąty** (było 148 280), samochody 124 408 (średnio 1499, max 2766 —
Bug; Beetle dostał 7 stacji błotników zamiast 9 i `dome_section arc=5`, szyby trzybox 4 stacje zamiast 5).
Audyt `modelsheet.py`: 0 zdegenerowanych, 0 odwróconej normalnej, 0 >2-krawędzi poza zamierzonymi stykami.

**3. Współrzędne na ekranie: domyślnie ukryte, F5, niżej (`port/src/debug3d.cpp`).**
Ramka `cell/pos/yaw/see` jest domyślnie wyłączona i przesunięta z `y=56` na `y=320` (prawy dolny róg), więc nie
zasłania ikony broni i amunicji. `F5` włącza/wyłącza (jedyny nieprzypisany klawisz funkcyjny: F1/F2 to stacje,
F3–F12 gra/port; `REG2_3D_NOKEY` blokuje przełącznik w przebiegach skryptowych); `REG2_3D_COORDS=1` startuje z
włączoną. Zrzuty `coords_0`/`coords_1` potwierdzają.

**4. Cienie niezależne od obrotu kamery (`port/renderer/pass3d.cpp/.hpp`, `frame3d.cpp`).**
`BeginLampShadows` oceniał lampy po odległości od oka kamery i karał lampy za kamerą (`facing`), więc obrót
kamery zmieniał zestaw 4 slotów i cienie „pojawiały się i znikały”. Teraz środek wyboru to `focus` postaci
(`BeginLampShadows(const Vec3& centre)`), bez zależności od kierunku kamery; bieg z `REG2_3D_YAW=0/90/180` daje
identyczne sloty. Cienie słońca/księżyca i culling casterów były już liczone od `ShadowCentre` (postać), nie od
kamery.

**5. Optymalizacje naszych części (`port/renderer/models3d_draw.cpp`, `port/src/frame3d.cpp`).**
- Culling modeli i kart sprite'ów w przebiegach cienia słońca: wcześniej bliska kaskada (48 komórek) i top-down
  (26) dostawały wszystkie drzewa/modele z mapy do GPU; teraz liczą kulę `ShadowExtent()*1.42 + 8` (promień
  obejmuje narożniki kwadratowego pudełka), a lampa swoją kulę.
- Deduplikacja świateł w `frame3d.cpp` z O(liczba zgłoszonych × zebrane) na hash przestrzenny o komórce 0.05
  komórki (27 sąsiednich koszyków, bo punkty w tolerancji mogą stać na granicy koszyka).

**Weryfikacja:** `tools/build3d.sh` czysty, 92 modele / 146 392 tri / 0 failed; smoke nocny `wil` z 4 slotami
lamp, brak błędów GL; `REG2_3D_YAW` 0/90/180 → te same sloty; zrzuty coords 0/1; `tools/upstream_report.py
--check` zielone (sprawdzone na końcu); `/tmp/lv18` posprzątane.

## Tura 179 — dach Z-Type/A-Type, koguty, logo gangu na dachu, nocne cienie lamp w top-downie

**1. Z-Type / A-Type: „dach za krótki, cała szyba na masce" (`tools/blender/build_car.py`).**
Przyczyna: `build_threebox` dla `fastback` cofał przednią krawędź dachu o 14 % jego długości (`roof_front +=
(roof_back - roof_front) * 0.14`) — w Z-Type (70) i A-Type (42) skracało to dach o 6–7 wierszy, a cały pas
przedniej szyby wydłużało aż na dach (ciemny łuk na dachu i szkło na masce na zrzutach użytkownika). Usunięte:
geometria bierze `roof`/`windscreen`/`rear_window` ze zmierzonej sztuki 1:1. Przegląd pozostałych aut: lista
aut z najkrótszym dachem / najdłuższą szybą (Beamer/T-Rex/Arachnid/Minx = canopy, GT-A1, Wellard, Michelli,
Miara, Meteor 47/48, Hachura, Trance-Am, Rumbler) sprawdzona arkuszami `modelsheet.py` — poza fastbackami żadne
nie miało szyby na masce; ich pasma są zmierzone ze sztuki i zostają.

**2. Koguty pojazdów specjalnych (`tools/blender/build_car.py`, `port/renderer/models3d_draw.cpp`).**
Nowe materiały `car_beacon_red` / `car_beacon_blue` / `car_beacon_amber` i geometria: belka z podstawą, dwiema
soczewkami i chromowym rozdzielaczem dla `police`/`medicar`/`swat`; dla `fire` chromowana oprawa i kopulasta
soczewka bursztynowa na przedzie drabiny. Renderer: soczewki nie biorą koloru lakieru ze sprite'a (`CarSlot`),
mają własny kolor i emisję `uGlow` z `uGlowColour` (nowy uniform; telefon nadal pomarańczowy): czerwona i
niebieska świecą na przemian (faza `sin` z offsetem z pozycji auta), bursztyn wolniejszym pulsem; faza „off"
ciemnieje (`colour *= 0.14 + 0.86·glow`), więc błysk jest wyraźny w dzień i w nocy.

**3. Logo gangu na dachu zamiast lewitującego sprite'a (`port/renderer/models3d_draw.cpp/.hpp`,
`port/src/frame3d.cpp`).**
Ikona gangu (obiekty 287–293) jest przyczepiona do auta (`Car::AttachGangIcon`) i w TPP szła jako billboard w
środku auta. `HideSprite` szuka teraz auta-właściciela po `gCar_BC_Pool`/`mAttachments`, bierze górę modelu i
rysuje ikonę poziomym dekale `AddRoofSprite` tuż nad dachem (kąt auta, rozmiar ograniczony do planu auta, alfa
sprite'a z gry, bez cienia). Brak billboardu — logo leży na dachu.

**4. Nocne cienie lamp w top-downie + ucinanie na brzegu mapy (`port/src/frame3d.cpp`,
`port/renderer/scene_shader.cpp`, `shader_common.cpp`, `gl_renderer.cpp`, `pass3d.cpp`, `tdsprites.cpp`).**
- Zbieranie świateł klatki (`GatherFrameLights`) wydzielone z `PresentTpp` do funkcji i wołane także z
  `TopDownLighting`; wcześniej top-down miał `sDynamicLights` puste (0 lamp w `BeginLampShadows`).
- `TopDownLighting` rysuje po mapie słońca atlas lamp (4 sloty): świat, drzewa (raz na wszystkie sloty),
  karty sprite'ów i modele aut. `tdsprites.cpp` w przebiegu lampy rzutuje `ProjectLamp` (`uShadowPass > 1.5`).
  `gl_renderer.cpp` wiąże `LampShadowTexture()` na jednostce 4, a `LightSum` mnoży lampę przez
  `SceneLampShadow(world, lightPos, beam)` z `SCENE_CORE`.
- `SceneLampShadow` (w rdzeniu) dopasowuje światło top-downu do najbliższego slotu po pozycji (latarnia 0,7
  komórki, wiązka 2 komórki — światła 3D są wygładzane) i tylko tę lampę cieniuje.
- Przyczyna ucinania: `tan` stożka mapy lampy był 3,0 (przy lampie 1,5 nad jezdnią promień ~4,5 komórki), a plama
  światła ma 5,8 — zewnętrzny pierścień nie miał mapy. Teraz `tan = 6,0` (wiązka 2,4), cała plama ma cień.
- Timer: top-down z lampami ~0,79 s / 50 klatek (bez lamp 0,64 s), TPP bez zmian (lampy rysowane były już
  wcześniej; szerszy stożek nie zmienia liczby batchy). W dzień `BeginLampShadows` zwraca 0 — zero kosztu.

**5. Weryfikacja.** `build_models.py --only car_`: 83 auta, 92 modele, 146 532 tri, 0 failed; `modelsheet` —
Z-Type/A-Type dach na miejscu, belki kogutów widoczne (czerwony/niebieski, bursztyn); `build3d.sh` czysty;
nocny TPP `wil` (23:00) Z-Type z TESTSKIN: dach długi, szyba krótka, bez błędu shaderów; klatki police co 2
klatki: czerwona/niebieska soczewka świeci na przemian i gaśnie w fazie off; top-down `wil` z lampami:
`4 slots active`, cień latarni w plamie (różnica z/bez `NOLAMPSHADOW` średnio 9,9/255), bez prostego cięcia na
brzegu mapy; `tools/upstream_report.py --check` zielone; `/tmp/lv`, `/tmp/rev*` posprzątane.

## Tura 180 — analiza lakieru sprite'ów pixel po pixelu, 8 slotów cieni lamp

**1. Lakier aut zamiast wypalonych odbić (`tools/spritemap.py`, `port/renderer/models3d_draw.cpp`).**
`ReadCarLook` brał dominujący kolor prostokąta karoserii (`kDominant`), a w sprite'ach dominują jasne odbicia —
Taxi wychodziło białe, Z-Type jasny beż. Nowy analizator dzieli piksele na k-means k=5 (inicjalizacja kwantylami
luminancji), wybiera medianę klastra lakieru (z zawężeniem po chromatyczności), wyznacza maskę lakieru
(`chroma_dist < 0,13`, ratio 0,42–2,05, z pominięciem 1-pikselowej ramki obrysu) i normalizuje teksturę:
`paintBase * detail`, gdzie detale to high-pass 5×5 po nieprzezroczystych (clamp 0,58–1,42); obrys zostaje surowy.
`SpriteTexture(mPlanKey, carPaint=true)` normalizuje `mSource` przed budową rim/end, `CarPaintSample` zwraca bazę
lakieru dla `ReadCarLook`, a `EnsureSpriteEntry` potrafi przetworzyć wpis utworzony wcześniej jako billboard
(`mNeedsUpload`). `tools/spritemap.py` robi tę samą analizę offline (mapy klas/materiałów, znormalizowany
albedo, PNG debug per sprite). `REG2_3D_CARPAINT=0` wyłącza normalizację (A/B), `REG2_3D_CARPAINTDBG=1` loguje
`[carpaint]`.

**2. Więcej lamp rzucających cień (`port/renderer/pass3d.cpp/.hpp`, `scene_shader.cpp`, `shader_common.cpp`).**
Atlas cieni lamp powiększony z 4 slotów 2×2×1024 na **8 slotów 4×2×512** (2048×1024, połowa pamięci przy 2×
liczbie świateł). `BeginLampShadows` wybiera top 8 świateł z `sDynamicLights`, `BeginLampShadowPass` liczy kafel
`slot%4, slot/4`, GLSL mapuje `uLampShadowTexel` przez `tileCount=vec2(4,2)`; `Shade` mnoży każdą lampę przez
`swojego` slotu (`uLampIndexA[s]`), `SceneLampShadow` w top-downie dopasowuje światło po pozycji. Weryfikacja
nocna `wil` (23:00): `[lampshadow] 8 slots active` z 8 różnymi latarniami, brak błędów shaderów; 50 klatek TPP
headless: 5,72 s z 8 cieniami vs 2,07 s bez lamp.

## Tura 181 — HOTEL czytelny w 3D, ściany bloków częściowych, kratownice nie zasłaniają ścian

**1. Przyczyna lustrzanego „HOTEL”.** Tablica to blok częściowy `PARTIAL_BLOCK_BOTTOM` (0xE0) na poziomie 5
w komórkach (153..155,162): ma ścianę północną na `y=5/8`, a gra w rzucie z góry rysuje tylko jej stronę
widoczną z własnej kamery (drugą, z teksturami `mTop` o odwróconej kolejności kafli, culluje). Bake pomijał
wszystkie ściany bloków częściowych oraz słowa z bitem `flat`, więc w 3D z północy było widać tylną stronę
ściany południowej — stąd lustrzane „LETOH”. Poprzednia lokalna próba (pełnokomórkowe ściany dla wszystkich
bloków `flat`) dodała 5144 trójkąty i śmieciowe tekstury w rogach; wycofana.

**2. Poprawka globalna: geometria i UV bloków częściowych (`port/src/world3d_bake.cpp`,
`port/renderer/world3d.cpp`/`world3d_capture.hpp`).** Dodane `PartialShapeBounds` (9 kształtów 0xD4–0xF4 wg
`MapRenderer::DrawPartialBlock*`: 3/8, 5/8, róg, słupek 1/4×1/4) oraz `PartialUvBasisFor` odtwarzające
`SetUVCorners` + `Set_UV` (przycinanie kafla do części ściany). Dla każdej ściany bloku częściowego bake buduje
brakującą stronę na jej właściwej płaszczyźnie i z właściwym wycinkiem UV, ale tylko gdy `CoveredBoxFacing`
(nowa funkcja: bit 1 = trafienie zgodne z normalną, bit 2 = przeciwne) nie znajdzie już geometrii; jeśli na tej
samej płaszczyźnie leży kopia z przeciwną normalną, ściana jest przesunięta o 0,002 komórki wzdłuż własnej
normalnej (brak z-fightingu, poprawna strona z każdej strony). Znacznik `flat` nadal nie jest ścianą dla
zwykłych bloków i dla kolizji kamery.

**3. Dziury pod balkonami / kratownice (`world3d_bake.cpp`, `tileIsObject`).** Progi „obiekt vs bryła” były
`opaque < 50%`; kratownica/balustrada (`lid` 822: 3188/4096 nieprzezroczystych, 22% wycięcia) była więc liczona
jako pełny klocek i `solidAt` zasłaniał ścianę elewacji za nią (dziura w okolicy 157,159 lvl 3). Próg zmieniony
na `opaque < 80%` — komórka z takim lidem to dekoracja, nie masa. Siatka po zmianach: **298 988 trójkątów**
(+1105 wobec 297 883 = 0,37% świata, w tym +840 od ścian częściowych i +265 od odsłoniętych ścian za
kratownicami); bez lawiny nowych ścian.

**4. Weryfikacja globalna.** Porównane A/B (stary bake: `NOPARTIAL`+`OLDOBJ` vs nowy) na 8 punktach mapy w
`wil` × 2 kierunki kamery (16 zrzutów, dzień 12:00): różnice >12/255 tylko na tablicy HOTEL (0,40% pikseli),
widoku balkonu (2,64% — wypełniona dziura) i drobnych animacjach (<0,4% w pozostałych); brak nowych tekstur w
rogach. Zrzut `156,148` w TPP: „HOTEL” czytelne z północy; zrzut `155,160` yaw 90°: ściana za kratownicą zabudowana.
`tools/upstream_report.py --check` zielone; `/tmp/lv2` posprzątane na końcu.

## Tura 182 — nocne cienie przylegają do obiektów, 12 slotów, 1024² i bez self-shadow modeli

**1. Przyczyny „odstających" cieni.** `models3d_draw.cpp` przesuwał caster w obu przebiegach lampy
(`ProjectLamp(w + nrm*0.02)` / `ProjectLight(...)`, także sprite'y o `(0,0,0.02)`), a `ShadowLampSlot` miał stały
bias `texelWorld*1.6 + 0.06` w komórkach świata (~0,13 komórki przy 512²). To odklejało cień od pieszego/auta o
kilkanaście centymetrów. Teraz caster jest rzutowany bez przesunięcia, a bias jest **zależny od płaszczyzny
odbiorcy** (wzór jak w `ShadowTaps` słońca: `kx = -nR*2*tan*z/(nF*range)`, `ky = ...`, normalna geometryczna z
`cross(dFdx(world), dFdy(world))`, base 0,024 komórki + slope fallback). W `Shade` i top-downowym `LightSum`
normalna jest przekazywana do `ShadowLampSlot`/`SceneLampShadow`.

**2. Self-shadow modeli.** Po zmniejszeniu biasu auto rzucało na siebie prążkowany cień (widać na teście
`TESTMODEL=0`, `TESTDIST=1.7`; zniknął przy `NOLAMPMODELCAST`). W przebiegu głębi lampy modele są teraz rysowane
z `glCullFace(GL_FRONT)` (mapa trzyma dalszą stronę bryły — ta sama sylwetka na ziemi, brak acne), a cały przebieg
dostaje `glPolygonOffset(2, 2)`. Dotyczy to TPP i top-downu (`PortModels3DDraw::Draw` i `DrawCarShadows`).

**3. Rozdzielczość i liczba świateł.** Atlas lamp: **12 slotów 4×3 po 1024²** (4096×3072) zamiast 8 slotów 4×2 po
512²; `kLampShadowSlots=12`, `tileCount=vec2(4,3)` w GLSL (`ShadowLampSlot`, `LampShadowDepth`), pętle wyboru i
uploadu uniformów w `pass3d.cpp`. W nocy na `wil` (23:00, `[lampshadow]`) aktywne są 12 różnych latarni (w tym
nowe sloty 8–11) — teraz każda z nich rzuca własny cień.

**4. Weryfikacja.** TPP noc 23:00, `157 150` z `REG2_3D_TESTMODEL=0` (`TESTDIST=1.7`) i A/B z `NOLAMPSHADOW=1`:
auto bez prążków, cień podwozia przylega do kół i wydłuża się w stronę przeciwną do latarni; pieszy
(waypoint `157 150`) ma cień startujący od stóp; latarnia/pole daje spójny cień na jezdni. Top-down
(`REG2_3D_TOPDOWN3D=1`) ta sama scena: cień słupa i pieszego renderuje się w obu trybach. 50 klatek TPP
headless: 11,1 s z 12 mapami 1024² (poprzednio 8,0 s z 8 mapami 512²), bez błędów shaderów.
`tools/upstream_report.py --check` zielone; `/tmp/lv3` posprzątane.

## Tura 183 — szyby aut per-pixel, klasa szkła/lakieru w rendererze, boczne szyby pod linią dachu

**1. Klasyfikacja per-pixel w analizatorze.** `tools/spritescan.py` ma teraz wspólne z `spritemap.py` funkcje
`paint_base`/`paint_layers` (k-means k=5 po kwantylach luminancji, chromatyczność + jasność) i dodatkowo wymaga,
żeby piksel lakieru miał co najmniej **60 % nasycenia** próbki lakieru — ciemne, neutralne szkło (np. szyby auta 0
i szklany dach Schmidta) przestaje być mylone z lakierem. `parts.glass_mask`/`roof_mask` są budowane z tej
klasyfikacji per-pixel, nie jako prostokątne pasma `rows[:, None] & band_body` przez całą szerokość auta;
`spritemap.py` rysuje w `classes` prawdziwy kształt szyb (`map_000`: dwie rozdzielone szyby przednie i dwie tylne,
`map_037`: trapezowe szyby). Cały przegląd 83 aut: `spritescan.py` 83/83, `spritemap.py` 83/83 bez błędów.

**2. Mapa klas w rendererze (`port/renderer/models3d_draw.cpp`).** `AnalyzeCarSpritePaint` zapisuje tę samą
klasyfikację per-pixel do `mClassSource` (R = szkło, G = lakier, A = krycie), a `UploadSpriteTextures` wysyła ją
jako `mClassId` w oryginalnej rozdzielczości sprite'a z filtrowaniem `GL_NEAREST`; `SpriteTex` dostaje też
`mClassId`, a model-program jednostkę 5 (`uClassTex`, `FindSpriteClass`). Shader na wierzchu planu
(`planPaint`, `|n.y| ≥ 0,55`) ustawia `glassFace`: `G` wyłącza szkło tam, gdzie sprite ma lakier (dach, słupki,
środek maski), `R` włącza szkło na pikselach szyby nawet poza prostokątnym pasmem geometrii. Normalizacja tekstury
(nadal `AnalyzeCarSpritePaint`) używa tego samego progu nasycenia, więc szyby nie są przemalowywane na lakier.

**3. Geometria: boczne szyby nie wchodzą na dach (`tools/blender/build_car.py`).** W `build_threebox`
`roof_rail = cabin_top − 0,26·(cabin_top − belt)`; szkło boku jest tylko na prawie pionowych ściankach
(`|n.x| > 0,5`, `|n.y| < 0,20`) między `cabin_bottom` a `window_top` (dla zwykłych aut `window_top = roof_rail`,
dla `canopy` nadal `cabin_top`) i w strefie między słupkami A/C (z wycięciem na słupek B); szyby drzwi
(`car_glass_door_N`) też są przycinane do tej strefy, a nie całego `door_at` od progu do szczytu kabiny. Zaokrąglone
ramię dachu (`n.y ≥ 0,20`) zostaje lakierem, więc z góry nie widać już czarnych pasów na dachu. Wyjątkiem jest
`canopy` (Schmidt/hiperauta, kabriolety) — tam cała kabina powyżej pasa jest szkłem. `build_beetle` dostał to samo:
osobne strefy szyb czołowej/tylnej (górna część kopuły) i bocznych (boki pod `beetle_roof_rail`), zamiast
`abs(n.x) > 0,42` przez całą wysokość.

**4. Weryfikacja.** `build_models.py --only car_`: 83 auta, 124 548 trójkątów w autach (bez zmian — poprawka jest
materiałowa, nie geometryczna), 146 532 łącznie, audit czysty; `modelsheet.py` dla 000/037/070/036/008: w widoku z
góry dach jest lakierem, tylko cienkie paski bocznych szyb na krawędzi, a 036 (Schmidt) ma nadal cały szklany dach;
Beetle 008 ma widoczne szyby czołową/tylną i boczne. W grze (`wil`, dzień 13:00, TPP, `TESTCAR=37/0/36/70` z
`TESTSKIN`): brak błędów shaderów, dach lakierowany, szyby ciemne, 036 z ciemnym szklanym dachem; test
`REG2_3D_CARPAINTDBG` bez zmian bazy lakieru; `tools/upstream_report.py --check` zielone.

## Tura 184 — noc bez cieni księżyca, poprawione cienie latarni, wygładzona kamera na rampach

**1. Noc: tylko cienie lamp (`port/renderer/pass3d.{hpp,cpp}`, `port/src/frame3d.cpp`).** Dodane
`PortPass3D::SetSunShadowsEnabled` / `SunShadowsEnabled`; `UpdateLighting` wyłącza kierunkowe cienie, gdy
`sSunDayWeightEased <= 0,05` (noc), `BeginShadow`/`BeginShadowNear` zwracają wtedy `false`, a `UploadLight` podaje
`uShadowTexel = 0` i `uShadowNearTexel = 0`, więc shader nie próbkuje mapy księżyca (księżyc nadal kształtuje
światło, ale nie rzuca cienia). W TPP oba przebiegi słońca są pomijane, a w top-downie cache mapy słońca jest
unieważniany (`sTopDownShadowValid = false`), żeby po powrocie dnia mapa narysowała się od nowa. Zostaje atlas
lamp: latarnie uliczne, reflektory i inne światła dynamiczne (12 slotów 4×3×1024²).
Weryfikacja A/B (TPP 157,150): dzień `normal` vs `NOSHADOWS` = **32,54 %** pikseli różnicy (cienie słońca działają),
noc `NOLAMPSHADOW` vs `NOSHADOWS` = **0,00 %** (cienie księżyca wyłączone).

**2. Cienie latarni ulicznych (`pass3d.cpp`, `scene_shader.cpp`, `world3d.cpp`).**
- `BeginLampShadows` liczy stożek mapy z wysokości lampy nad podłogą: `SetLampGroundQuery(&LampGroundZ)` z
  `gMap_0x370->FindGroundZForCoord`, `h = lamp.z − floor.z` (min 0,25), `pool = sqrt(range² − h²)`,
  `tan = clamp((pool + 0,45)/h, 6, 24)` (wiązki 2,4). Lampa 0,5 komórki nad jezdnią miała przy tan 6 mapę na ~3
  komórki z 5-komórkowej plamy i cień ucinany w połowie plamy; teraz mapa pokrywa całą plamę. `mFar = range·1,2`.
- `ShadowLampSlot` wygasza cień przy brzegu kafla (`smoothstep(0,004..0,05, edge)` zamiast twardego `return 1`),
  więc nie ma cięcia na linii na końcu plamy.
- W `world3d.cpp` batch'e cut-out (`sBatchAlpha`: słupy, ogrodzenia, kraty, plakaty) są pomijane w `lampPass` —
  jako płaskie karty w mapie rzucały od lamp ogromne klinowe cienie słupów, których kształt zależał od widoku
  (w TPP wielki pas przez całą jezdnię, w top-downie trójkąt przez pół ekranu). W przebiegu słońca nadal rzucają
  cień. Weryfikacja: TPP i top-down noc 23:00 — klinowy cień słupa zniknął, cienie postaci/aut od lamp zostały,
  brak błędów shaderów.

**3. Dzień: dynamiczne cienie od słońca.** Sprawdzone: `SunForState` liczy kierunek z godziny, `UpdateLighting`
easinguje i woła `SetSun`, a `SetShadowLightBasis` bierze `EffectiveSun()` co klatkę (TPP) / przy zmianie
kierunku (top-down: `sunMoved`). `REG2_3D_SUNDBG=1` pokazuje obrót azymutu przez dzień; zrzuty top-down 09:00,
12:00, 16:00 mają różne kierunki i kształty cieni. Bez zmian — implementacja jest poprawna.

**4. Kamera na podjazdach/zjazdach (`frame3d.cpp`, `BuildCamera`).** Wysokość oka jest wygładzana
(`sEyeZSmooth`: 0,42 przy wzroście, 0,16 przy spadku; snap tylko przy skoku > 2,5), więc krawężnik/podjazd nie
przeskakuje kamerą w jednej klatce; odległość po kolizji wraca z 0,16/klatkę (skrócenie natychmiastowe), a
nachylenie rampy ma łagodniejsze stałe (0,28 wejście, 0,12 wyjście zamiast 0,5/0,2). Podłoga `feet + 0,06` nadal
chroni przed wpadnięciem pod tekstury. `tools/build3d.sh --target reg2` czysty; `upstream_report.py --check`
zielone; `/tmp/lv5` posprzątane.

## Tura 185 — crash GPU (amdgpu ring timeout), cienie z rzeczywistych świateł silnika, analizator części per-pixel i regeneracja aut

**1. Crash gry — przyczyna i naprawa.** `coredumpctl list` pokazał dwa zrzuty z 23:33 i 23:41 (SIGABRT w
`libgallium`, stos główny w `PortWorld3D::Draw`/`PresentTpp`), a `journalctl -k`:
`amdgpu ... ring gfx_0.0.0 timeout` i `The CS has cancelled because the context is lost` — GPU zawiesił kontekst
podczas cieni lamp, a Mesa przerwała proces. W shaderze `ShadowLampSlot` (wywoływany warunkowo wewnątrz pętli
świateł i slotów) liczone były `dFdx(world)`/`dFdy(world)` w niejednorodnym sterowaniu (undefined w GLSL, na AMD
zawiesiło shader), a `Shade` robił dla każdego światła pętlę po 12 slotach z `break`/dynamicznym indeksem.
Poprawka:
- `scene_shader.cpp`: globalna `gFacetNormal`, ustawiana **raz na fragment, w jednorodnym sterowaniu, na początku
  `main()`** w `world3d.cpp`, `models3d_draw.cpp` (modele i sprite'y) oraz `gl_renderer.cpp`; `ShadowLampSlot`
  czyta tylko `gFacetNormal` (fallback do przekazanej normalnej), bez żadnych pochodnych w warunkach/pętlach.
- `pass3d.{hpp,cpp}` + `shader_common.cpp`: nowy `uDynShadowSlot[64]`, wypełniany na CPU w `UploadLight`
  (indeks światła → slot albo −1); `Shade` nie skanuje już 12 slotów, tylko robi bezpośredni odczyt.
- `frame3d.cpp`: światła samochodów (wiązki) dostają wagę ×6 w rankingu `GatherFrameLights`, żeby z 1982 świateł
  mapy trafiały do 64 świateł ramki razem z latarniami.

Weryfikacja na prawdziwej karcie (RX 9070 XT, Wayland, 2560×1440): 1500 klatek TPP, 3000 klatek noc + miotacz
ognia (`REG2_3D_FIRETEST`), 2000 klatek `ENTERTEST`, testy w `wil` bez timeoutu GPU i bez `Segmentation fault`
w trakcie gry; `upstream_report.py --check` zielone.

**2. Cienie z rzeczywistych źródeł światła silnika.** Audyt źródeł: `LightGrid::CollectLightsInArea` (światła
mapy z `Map_0x370::UpdateLights`: latarnie, światła skryptowe, kolory, migotanie `mShape`) oraz dynamiczne
`PortLights::Submit` (reflektory i światła hamowania aut z `CarLights`, wybuchy/pożary `ExplosionLight`, błysk
muzzle, miotacz ognia i łuk elektryczny z cząstek, rakiety, płonący piesi, molotow z broni). Zmiany w
`pass3d.cpp`:
- próg wejścia do mapy cienia nie jest już płaskim `range ≥ 1,5`: **wiązki ≥ 0,75** (reflektory 1,2), światła
  punktowe ≥ 1,1 (światła hamowania 0,45 nadal bez cienia — ich plama jest mniejsza niż texel);
- ocena kandydata uwzględnia **jasność** (`0,3R+0,59G+0,11B`, już z udziałem doby) i pierwszeństwo wiązki (×3,2),
  nie tylko zasięg; dzięki temu lampa wyłączona/migająca nie wygrywa slotu z jasną, a reflektor auta dostaje cień;
- `mFar = range·1,25` (min 0,6) zamiast dawnego `range > 1,5 ? range·1,2 : 6,0` — 1,2-komórkowy reflektor miał
  mapę na 6 komórek i marnował 4/5 kafla; teraz cień reflektora jest ostry, a latarnia z 5 komórek dostaje ~6,25.
Cień księżyca nadal wyłączony w nocy (tura 184), słońce w dzień nadal dynamiczne z `SunForState`. Weryfikacja:
`REG2_3D_LAMPDBG=1` w `159 139` i `157 150` (noc, 64 światła ramki; źródła zgodne z tabelą mapy), A/B
`NOLAMPSHADOW=1` = 96 576 pikseli ciemniejszych o >8/255 (cienie lamp działają), brak błędów shaderów w TPP i
top-downie (`REG2_3D_TOPDOWN3D=1`).

**3. Analizator części auta per-pixel (`tools/carparts.py`).** Nowy moduł dokłada do `SpriteParts` pełną mapę
części: `hood`, `roof`, `trunk`, `glass`, `side_glass`, `door_left/right`, `lamp_front/rear`,
`bumper_front/rear`, `grille`, `mirror`, `detail`, `trim`, `tyre`, `rim`. Maski są spójnymi obszarami pikseli
(nie prostokątami), z profilerami konturowymi `[z, x_left, x_right]` dla lamp, kratek, lusterek i detali (wenty,
ozdoby/chrom na masce, dachu i bagażniku). `tools/cars.py --dump-spec` zapisuje wynik jako `spec["parts"]`;
`tools/spritemap.py` dokłada panel `parts` do audytu; `tools/carparts.py --atlases ... --cars ... --out ...`
pisze `parts_NNN.png` i `parts.json`. Naprawiono `spritescan._find_wheels`: ciemny pas boku auta nie jest już
liczony jako opona (na B-Type blob 57 px zjadał dach — teraz limit rozmiaru/aspektu + okno wokół osi z tabeli
`front_wheel`/`rear_wheel`), po deduplikacji 71 aut ma 4 koła, 9 ma 2, 3 mają 3, żadne 0 (było 12 zer).

**4. Generator (`tools/blender/build_car.py`) i tekstury.** `add_contour_part` buduje cienkie bryły o konturze
z `profile` (lampy, kratka, wenty, ozdoby — nie prostokąty); `add_lamps` bierze lampy z maski per-pixel (z
fallbackiem na stare `lamp_px` per koniec), `add_simple_bumpers`/`build_threebox`/`build_beetle` biorą szerokość,
wysokość i chrom/trim z maski zderzaka, `add_front_grille` i kratki Beetle/Tractor/Tank z profilu kratki,
`add_measured_details` dokłada zmierzone wenty i ornamenty na maskę/dach/bagażnik (dach pomijany dla aut z
własnymi dodatkami: taxi/police/swat/fire/hotdog/icecream). Regeneracja wszystkich 83 aut:
`build_models.py --only car_` → **145 860 trójkątów** (avg 1757, max 3082), 92 modele razem 167 844.
Tekstury aut: progi `CarTextureTier` przesunięte na 1,7/3,4 (start) i 2,4/4,8 (histereza 2↔4↔8), limit 2048 px,
`GL_TEXTURE_LOD_BIAS = −0,5` dla upscalowanych — na teście `REG2_3D_TESTCAR=50` sprite 56×64 dostał skalę **8**
(zamiast 4) i jest ostrzejszy; `assets/models/cars` skopiowane przez `reg2_assets` do runtime.

## Tura 186 — stabilizacja cieni lamp (crash AMD), powrót cieni sprite'ów i przebudowa generatora aut

**1. Crash gry — źródło i naprawa.** Najnowszy zrzut (PID 334684) to znowu `SIGABRT` w `libgallium` po
`amdgpu ... ring gfx_0.0.0 timeout`; rdzeń stał w `PortWorld3D::Draw` z `sLampShadowPass=1`, `sLampPassSlot=6`,
a aktywne sloty 0–6 należały do **wiązek reflektorów** (`tan 2.4`), które w turze 185 weszły do atlasu cieni lamp.
Testy na prawdziwej RX 9070 XT (Wayland, 2560×1440, noc, `REG2_3D_WARP=157.5,151.5`, obrót kamery, ruch uliczny)
nie odtwarzały timeoutu w krótkim biegu, więc jako źródło ryzyka usunięto samą konstrukcję, która pojawiła się
między stabilnym stanem a zrzutami: wiązki nie dostają już własnych kafli cienia. `BeginLampShadows`
(`pass3d.cpp`) pomija `mBeam > 0.5` (reflektory nadal świecą i są w `Shade` przez `GatherFrameLights` z boostem ×6),
a atlas 12 kafli obsługuje wyłącznie światła punktowe (latarnie, wybuchy, pożary, muzzle itd.).
Weryfikacja: 6000 klatek nocnego TPP z ruchem ulicznym i obrotem kamery, `REG2_3D_LAMPSHADOWDBG=1`:
**12 aktywnych slotów, 0 wiązek**, brak `ring gfx timeout`, brak segfaulta w trakcie gry.

**2. Cienie sprite'ów wrócone.** W `world3d.cpp` usunięto pomijanie partii cut-out (`sBatchAlpha`) w passie cieni
lamp: kafle z dekoracjami (latarnie, płoty, szyldy) są rysowane z włączonym alpha testem (`uAlphaTest`), więc
cień ma sylwetkę sprite'a, a nie prostokąt kafla. Zrzut nocny TPP potwierdza cienki, poprawny cień latarni na
jezdni (bez klinów z wcześniejszego obejścia).

**3. Generator aut (`tools/blender/build_car.py`) — większa, krąglejsza karoseria.** Wzorce z tutoriali low-poly
(tenitsky.com „Designing a concept car in Blender”, WhatMakeArt „Low Poly Car Modeling”, Seven gray Cubes
„Modeling 3D LOW POLY car in Blender”): koła i proporcje najpierw, symetria, pętle/inset wokół nadkoli, osobne
panele i zderzaki, łuki błotników, podwozie schowane nad kołami. Wprowadzone zmiany:
- `rounded_section` to teraz prawdziwy **profil beczkowy** (rocket fillet przy progu, największa szerokość w
  połowie wysokości, tumblehome w stronę dachu), z poprawnymi normalnymi liczonymi z sąsiadów i stałą liczbą
  punktów na każdym pierścieniu (wcześniej różne stacje mogły mieć różną liczbę punktów — loft się wywalał);
- wspólny `car_wheel_radius()` (0,66 rozmiaru koła ze sprite'a, clamp 0,90–1,0) używany przez nadkola, wykładziny
  i koła; **prześwit progu = 0,68 promienia koła** zamiast stałego `0.048` (małe auta nie topią już kół w karoserii);
- koła: 12 boków, zaokrąglony profil opony (bok → bark → bieżnik → bark → bok), felga z miseczką, 5 szprychami
  i kapslem; `arch_liner` to tania, ciemna wykładzina nadkola zamiast drugiej „opony” w środku;
- nadkola: `add_arch_lips` rysuje teraz **prawdziwy flare błotnika** (ciemna krawędź + malowany łuk wystający z
  flanki, 8 segmentów) zamiast cienkiego paska;
- podwozie: `add_floor_pan` — wąska, podniesiona wanna podłogi schowana w progu, nigdy czarna płyta na poziomie kół
  (usunięte też stare `box` w trailerze i tankerze);
- zderzaki: `curved_bumper` — okrągły przekrój loftowany wzdłuż x z końcami zawiniętymi wokół narożnika (zamiast
  prostopadłościanów) w threebox, beetle, onebox, cabbox, tractor, tank;
- lampy: fallback `lamp_dome` (półkopułka z 8 boków) zamiast pudełek; contour parts z analizatora per-pixel zostają;
- kabina threebox: 5 stacji na szybę i 5 na łuk dachu (płynniejsze krzywe), wyższa karoseria ×1,08, szerszy zakres
  poziomów flanki (4 poziomy → gładsze wycięcie łuku koła);
- ciężarówki/cysterny/transportery: większa wysokość ×1,05, `rounded_rail` (zaokrąglone błotniki i nadkola zamiast
  pudełek), zaokrąglone gąsienice czołgu (dwa lofteny na stronę), podniesione i zwężone podwozie.
- Analizator per-pixel (`carparts.py`, `spritescan.py`) i `add_contour_part` bez zmian funkcjonalnych; specy niosą
  dalej `parts` i profile konturowe.

Regeneracja wszystkich 83 aut (`build_models.py --only car_ --jobs 8`): **233 296 trójkątów, avg 2810,8, max 4194**
(`car_008`), 92 modele razem **255 280** (wzrost z 145 860 / 167 844 — koszt zaokrąglonych kół, nadkoli i kabin).
Audyt `modelsheet.py`: plan IoU min **0,910**, mediana **0,960** (żadne auto poniżej 0,90), najczęstsze otwarte
krawędzie to nadal celowo osobne elementy (szprychy, kopułki lamp); `reg2` i `reg2_assets` przebudowane.

## Tura 187 — korekta skali pionowej aut osobowych (wysokość ~ NPC)

Po turze 186 auta osobowe robiły się za wysokie: np. Romero miało 0,41 jednostki, Taxi 0,50, a ped w ulicy ma
~0,36 (model 0,422 × look scale 0,85). W `tools/blender/build_car.py` dodano `passenger_car_height(width,
profile_height)`: wysokość auta osobowego to dotychczasowy profil × szerokość, ale **ścięty** w okolicy wysokości
NPC (baza 0,33, szersze nadwozia do 0,38, współczynnik profilu 0,85–1,02 zachowuje niższe sportowe sylwetki).
Nie podnosi to małych aut (min z dotychczasową wysokością), nie rusza szerokości ani długości — plan i IoU się
nie zmieniają. Z `passenger_car_height` korzystają `build_threebox` (car, sports, compact, limo, wreck, hypercar),
`build_beetle` i `buggy`; van, bus, apc, train, truck, pickup, tow, tractor, trailer i tank zostają wysokie
(poza regułą, jak prosił użytkownik). Znacznik taksówki na dachu zmniejszono z 6 cm pudełka na 3,2 cm listwę
(dawniej sam podnosił taxi do 0,375). Regeneracja wszystkich 83 aut: **232 026 trójkątów** (avg 2795,5, max 4154),
plan IoU bez zmian. Nowe wysokości: osobowe mediana ~0,31–0,32 (sporty ~0,27), van ~0,64, bus ~0,62,
truck ~0,59, tractor ~0,75. Assety skopiowane przez `reg2_assets`.

## Tura 189 — amerykańska ciężarówka (maska niżej, szyba w kabinie, drzwi z bryły), proste boki vanów/trucków i drzwi integralne

Na podstawie podglądu `Box Truck` (car_007):
- **Cab-over → amerykańska ciężarówka.** `build_cabbox` dzieli przednią część na prawdziwą maskę (niska, ok. 56 %
  wysokości kabiny, opada ku przodowi), **ukośną przednią szybę w środku kabiny** (40 % maski + 15 % szyby +
  45 % dachu wzdłuż kabiny) i wysoki dach kabiny. Szyba jest górną powierzchnią rampki loftu (materiał `car_glass`),
  a nie pionowym pudełkiem przy zderzaku. Dotyczy to wszystkich `truck`, `tow`, `pickup` (Box Truck, Fire Truck,
  Garbage Truck, Pickup, Tow Truck, Wrecker) — wszystkie mają teraz maskę niżej niż kabina.
- **Drzwi na kabinie, nie na naczepie.** Kabina jest wydłużana do końca zmierzonego przez animację sprite'u
  otworu drzwi (`door_art` / `door_px`): `cab_frac_back = max(setup, (max(z1)+margines - cab_start)/length)`.
  Dla Box Trucka dało to ~37 % długości (wcześniej 26 %), więc drzwi z animacji sprite'u leżą w całości na kabinie;
  cargo startuje za kabiną. Tak samo dla Fire/Garbage/Pickup/Tow.
- **Tractor (`build_tractor`)** dostał ukośną szybę (rampa od maski do dachu w pierwszych 14 % kabiny), kabinę
  obejmującą zmierzone drzwi (`cab_front/cab_back` rozszerzone o `door_art`) i cięte drzwi z loftu; usunięte
  pionowe pudełko szyby.
- **Drzwi integralne, nie płyty.** `add_doors()` nie dokłada już bocznych płyt `flank_panel`: boczne drzwi są
  wycinane z własnych ścian loftu (materiały `car_paint_door_<n>` / `car_glass_door_<n>`) w `build_onebox`,
  `build_cabbox`, `build_tractor`, `build_tank` (oraz wcześniej w `build_threebox`/`build_beetle`). Krawędzie
  drzwi są wstawiane jako stacje loftu (`with_stations`), więc otwór i panel są częścią siatki bryły; drzwi
  otwierają się razem z ramką i szybą (sprawdzone `modelsheet --doors`: otwór w kabinie, skrzydło z szybą).
  `add_rear_doors()` zostaje dla tylnich drzwi vanów/trucków.
- **Proste boki vanów/trucków.** `rounded_section` ma parametr `barrel`: auta osobowe mają profil beczkowy, ale
  `van`, `bus`, `apc`, `train`, `truck`, `tow`, `pickup`, `tractor`, kontenery naczep i kadłub czołgu dostają
  `barrel=False` — pionowa płaska flanka z krótkim zaokrągleniem progu i zaokrągloną krawędzią dachu; koniec
  „pofalowanych” boków. `rounded_half_at` i `flank` w tych builderach też liczą przekrój z `barrel=False`.
- **Tank:** drzwi wycięte z loftu kadłuba (materiał `car_paint_door_<n>` w pasie nad gąsienicami), usunięte
  dokładane płyty.

Regeneracja 83 aut: **230 946 trójkątów** (avg 2782,5, max 4154), 92 modele **252 930**. Audyt komercyjnych:
plan IoU 0,910–0,991 (Box Truck 0,963, Truck Cab 0,945), drzwi integralne z szybą widoczne w `--doors`.
Assety skopiowane przez `reg2_assets`.

## Tura 190 — syreny, szyby na drzwiach, ambient hemisferyczny i miękkie cienie księżyca, wieżyczki

- **Crash (ring gfx timeout) — utwardzenie cieni lamp.** Rdzenie z końca poprzedniej sesji (PID 373636, 382848) to
  znowu `amdgpu ring gfx_0.0.0 timeout` w passie cieni lamp w TPP (16–40 s nocnej gry); w hidden/headless nie do
  odtworzenia. `ShadowLampSlot` i `LampShadowDepth` w `port/renderer/scene_shader.cpp` próbkują teraz
  `textureLod(..., 0.0)` — próbkowanie z niejawnym LOD wewnątrz pętli i gałęzi zależnych od danych (PCF 3×3 w
  pętli po slotach) jest niezdefiniowane w GLSL i potrafi zawiesić sterownik AMD. Do tego `sigma` w
  `SceneLightContribution` ma `max(..., 0.05)` (dzielenie przez zero w stożku reflektora).
- **Syreny tylko po włączeniu.** `Car::AreEmergencyLightsOn()` idzie przez `AddCar(..., bool siren)` do
  `Instance::mSiren`; w `port/renderer/models3d_draw.cpp` beacony (`car_beacon_*`) bez aktywnej syreny są ciemną
  soczewką (`glow = 0`, kolor ×0,42) zamiast migać zawsze. Migają i świecą tylko auta z włączoną syreną
  (`bEmergencyLights` z `ActivateEmergencyLights`/`ToggleEmergencyLights`).
- **Większe szyby na drzwiach (i szkło boczne w ogóle).**
  - `loft()` liczy teraz pas (`band`) z własnej wysokości ścianki (środek między poziomami `extra_levels`), a nie
    z sąsiedztwa próbek w przekroju — każda próbka krzywej między poziomami (każda flanka beczkowa, każda ukośna
    kabina) wcześniej „wyłączała" pas, więc vany/busy/trucki/traktory nie miały w ogóle bocznego szkła. Po poprawce
    pas `belt..win_top` działa w `build_onebox`/`build_cabbox`/`build_tractor`.
  - `build_threebox`: szklarnia loftowana z `extra_levels=(belt, roof_rail)`, a szkło boczne to cały pas
    `band == 0` między słupkami A/C (z `abs(n.x) > 0.5` chroniącym krawędź dachu) — szyba na drzwiach to cała
    ściana szklarni zamiast ~1 cm paska (Wellard 12 → 24 trójkąty na stronę, Bug 44/side na drzwiach).
  - Regeneracja 83 aut: **237 586 trójkątów** (avg 2862,5), potem z wieżyczkami (tura 190b) — patrz niżej.
- **Ambient hemisferyczny z „illuminacją".** `SceneAmbient` (wspólny rdzeń `scene_shader.cpp`) to teraz trzy
  strefy: niebo (`uAmbientLight` bez zmian na dachu — `up = 1` zwraca dokładnie ambient poziomu, więc jasność
  3D = top-down), horyzont na ścianach i odbicie od ulicy pod spodem (ciepłe w dzień, chłodne w nocy wg
  `uNight`). Nowe uniformy `uNight` i `uShadowSoft` w rdzeniu, `LightUniforms`, `LookUpLight`, `UploadLight`
  (`port/renderer/pass3d.*`), ustawiane przez `SetNight()` z `frame3d.cpp` (`1 - sSunDayWeightEased`).
- **Miękkie globalne cienie księżyca.** `frame3d.cpp` nie wyłącza już mapy kierunkowej w nocy
  (`SetSunShadowsEnabled(true)` + `SetNight(...)`); `ShadowTaps` rozszerza jądro PCF o
  `uShadowSoft = 1 + 3*night`, a `uShadeLo` (0,82 w nocy) trzyma cień płytki — księżyc rzuca rozproszony cień
  zamiast twardego boxa, a cienie latarni (perspektywiczne) dalej robią ostrą robotę.
- **Wieżyczki obracane kamerą/celownikiem.** Gra trzyma kąt wieżyczki na przyczepionym sprite (`mOffsetRot`
  obiektów `tank_cannon_148`, `water_cannon_114`, `248`; `Car::HandleRoofTurretRotation` + `PortTwinStick::AimTurret`).
  - `tools/blender/build_car.py`: nowe materiały `car_paint_turret` (baza = pivot), `car_trim_turret`,
    `car_chrome_turret`; tank: kopuła + lufa, fire truck: działko wodne na drabinie, Armed Land Roamer
    (`style == "jeep"`): km na pierścieniu dachu.
  - `port/renderer/models3d_draw.cpp`: `GpuMesh::mTurret` + pivot z mesh `car_paint_turret` (wspólny dla całego
    zespołu), `Instance::mTurretAngle`, uniformy `uTurretAngle`/`uTurretPivot` w vertex shaderze — obrót wokół osi
    pionowej w przestrzeni modelu (przed plan-projekcją malowania, jak drzwi), więc wieżyczka obraca się z
    teksturą sprite'a.
  - `port/src/frame3d.cpp`: kąt z `a->mOffsetRot` dla `IsTank()/IsFireTruck()/IsGunJeep()`, a sam sprite
    przyczepionej wieżyczki jest ukrywany, żeby nad dachem nie wisiał drugi działko jako billboard.
    Hook testowy: `REG2_3D_TESTTURRET=<rad>` obraca wieżyczkę testowego auta (zweryfikowane zrzutem: kąt 0 vs 1,1).
- Regeneracja 83 aut po wieżyczkach: **237 802 trójkąty** (avg 2865,1, max 4154 `car_008`), 92 modele **259 786**. Assety skopiowane `reg2_assets`, `reg2`
  zbudowany, testy headless TPP dzień/noc (2500 klatek) bez błędów GL.

## Tura 190b — stan zadań z planu

Zrobione w tej sesji: `diagnose-latest-game-crash` (utwardzenie `textureLod`/`sigma`; obserwować dalej),
`fix-vehicle-sirens-idle`, `enlarge-door-side-windows`, `improve-global-ambient-illumination`,
`add-soft-global-night-shadows`, `implement-turret-camera-aiming`. Zostają: `improve-vehicle-model-details`,
`optimize-vehicle-geometry`, `optimize-3d-renderer`, `finish-integral-rear-doors`.

## Tura 191 — tylne drzwi wycięte z klepki (nie płyty) i proste boki vanów/ciężarówek/naczep

- **Tylne drzwi integralne.** `tools/blender/build_car.py` nie dokłada już paneli `add_rear_doors()` (usunięte):
  `cap_rear=False` w `loft()` zostawia tylną końcówkę otwartą, a `rear_door_cap()` buduje ją z sekcji ostatniej
  stacji jako dwie połówki (lewa/prawa strona linii środkowej) — rzędy między dolną i górną krawędzią drzwi to
  skrzydła (`car_paint_door_<n>L` / `...R`, własny materiał na skrzydło, więc renderer liczy każde z nich z własnych
  granic i obraca o jego zewnętrzną krawędź), a pasy nad i pod nimi zostają `PAINT` (próg i nadproże). Drzwi są
  teraz wycięte z własnej ściany bryły, nie płyty zawieszone za nią — otwarcie odsłania wnętrze.
  Wnętrze: `door_interior()` / ciemny `box` tuż za tylną ścianą (onebox i cargo cabbox), żeby przez otwarte drzwi nie
  prześwitywać na wylot (kadłub jest domknięty i backface'y są cullowane). Pięć aut z tylnymi drzwi: Pacifier
  (car_003), G4 Bank Van (car_004), Box Truck (car_007, drzwi w ścianie cargo: `rear_door_ys`), Medicar (car_034),
  SWAT Van (car_052). Weryfikacja: `modelsheet --doors` (skrzydła odchylone na zewnątrz, środek ciemny) i podgląd w
  `tools/modelviewer.py`.
- **Proste boki pojazdów „pudełkowych".** Profil szerokości z góry sprite'a vany/ciężarówki/naczepy waha się o
  1–3% na długości (np. Van: 0.312, 0.328, 0.297, 0.328 na przestrzeni kilku stacji), co dawało falowaną ścianę.
  `straight_side()` w `build_car.py` (dla `BOXY_KINDS`: van, bus, apc, truck, tow, pickup, train, tank, trailer,
  tractor) spłaszcza środkowe 72% profilu do jednej szerokości (max), końce (przód/tył, ~14% z każdej strony) zostają
  zmierzone — bok jest płaszczyzną, a nos i ogon nadal się zwężają. Plan IoU się trzyma (Box Truck 0,962,
  Bus 0,990, Container 0,965, Tanker 0,985, Van 0,952).
- Regeneracja 83 aut: **235 375 trójkątów** (avg 2835,8, max 4154 `car_008`), 92 modele **257 359**. Assety
  skopiowane `reg2_assets`; `tools/modelviewer.py` zrestartowany (świeży katalog statystyk), podgląd w przeglądarce:
  proste boki vana/ciężarówki/autobusu/cysterny/kontenera/czołgu.

## Tura 192 — weryfikacja drzwi atlasem, szyby na drzwiach, węższe szyby, symetryczne dekoracje

Uwaga użytkownika: modele oglądać w `tools/modelviewer.py` (nie przez testy w grze).
- **Panel „Drzwi" w viewerze (klawisz D)**: `tools/modelviewer.py` czyta teraz per-mesh materiały `...door_<n>...`
  (z extras `hinge`/`swing`), liczy zawias jak renderer i obraca drzwi w vertex shaderze — można oglądać drzwi
  otwarte bez gry.
- **Weryfikacja drzwi vs atlas (`REG2_3D_DUMPATLAS` → `atlas_car_open.*`, `tools/doors.py`)**: 83 auta, 172 drzwi —
  każde drzwi w modelu zgadzają się z tabelą gry i klatkami otwierania (bok: prawo/lewo/tył, zakres z, zawias).
  G4 Bank Van (004): tabela gry `door_px = [20,22],[-20,22],[64,-40]` (trzecie zawinięte 64→0 = ściana tylna),
  klatki `open_004_d2_*` zmieniają wiersze 6..18 przy górnej krawędzi sprite'a (tył) i wysuwają skrzydło ponad
  sylwetkę — czyli drzwi w tylnej ścianie, tak jak w modelu (klatki d0/d1: boki, wiersze 63..75 = kabina).
- **Zawias skrzydła w ścianie tylnej** (błąd): reguła „mMax[0] < 0 → mMin[0]" dawała zawias w linii środkowej dla
  lewego skrzydła (jego bounds sięgają x = 0), więc oba skrzydła obracały się jak jedna klapa wokół środka. Teraz
  zawias to kraniec dalej od osi (`fabs(min) > fabs(max) ? min : max`) — w rendererze (`models3d_draw.cpp`),
  viewerze i `modelsheet.py`. Dwa skrzydła otwierają się osobno, każde na swojej zewnętrznej krawędzi.
- **Szyby na drzwiach (wszystkie buildery)**: pas szkła w obrębie drzwi to zawsze `car_glass_door_<n>` (szyba jedzie
  z drzwiami), a szyba nadwozia tylko poza drzwiami. Wcześniej `is_window(z)` (VAN/BUS/TIR) i `side_window_ok(z)`
  (threebox) decydowały niezależnie od zmierzonych drzwi — okno lądowało obok drzwi na karoserii, a drzwi bywały
  bez szyby. Naprawione w `build_onebox`, `build_cabbox`, `build_tractor`, `build_threebox`, `build_beetle`.
- **Mniejsze i węższe przednie szyby**: threebox — szkło tylko w środku szerokości (`abs(n.x) < 0.52`; zaokrąglone
  barki to słupki A i listwa dachu) i do 80% długości rampy (górne 20% malowane — szyba nie wchodzi już na dach),
  tak samo tylna szyba; beetle — `abs(n.x) < 0.52` i 80% rampy; onebox/cabbox/tractor — próg `abs(n.x)` 0.55/0.50→0.45.
- **Symetryczne dekoracje**: `add_contour_part_sym` (ornamenty, wentylek, lampy z analizatora): wyśrodkowane raz,
  jednostronne + odbicie lustrzane, przekrzywione przez środek → symetryzowany profil; wydech stal się podwójny
  (`add_exhaust` rysuje obie strony).
- Regeneracja 83 aut: **249 151 trójkątów** (avg 3001,8, max 4340 `car_063`), 92 modele **271 135**; plan IoU
  0,926–0,990. `reg2` przebudowany, `reg2_assets` skopiowane, viewer zrestartowany.

## Tura 193 — pas cieni bez shadera świateł (crash GPU), światła mapy w top-down, animacja V

- **Crash gry (`amdgpu ring gfx_0.0.0 timeout` → abort w Mesa).** Rdzenie z `coredumpctl` (08:53, 09:08, 09:30)
  mają main thread w `PortWorld3D::Draw` ← `PortFrame3D::PresentTpp` ← `Hud::DrawGui`, ze stanem `sShadowPass=1`,
  `sDynamicCount=64` — czyli GPU wędziło się w passie cieni słońca/księżyca, gdzie świat rysował *pełny* shader
  (64 świateł dynamicznych, woda, odbicie, PCF) z wczesnym `return` w fragment stage. `world3d.cpp` ma teraz
  osobny **program depth-only** (`kDepthVS`/`kDepthFS`, `sDepthProgram`, `uDepthShadowPass`, `uDepthAlphaTest`):
  VS tylko rzutuje (`ProjectLight`/`ProjectLamp`), FS robi wyłącznie alpha test cut-outów (płot, rusztowanie) i
  pisze kolor. `Draw()` wybiera go na początku, gdy `ShadowPass()`/`LampShadowPass()`, z własną pętlą batchy
  (kuliste culling wokół `ShadowCentre`/`LampShadowCentre`); fallback to stary shader. Smoke test dzień/noc 400
  klatek, cienie bez zmian (godzin 12 i 20). 1500 klatek w TPP z przełączaniem V — bez crasha w logu; użytkownik
  ma potwierdzić w grze.
- **Światła mapy w top-down (były „całkiem wyłączone").** Źródło: shader modeli 3D w passie 3D wiąże swoją
  teksturę na **jednostce 5**, a to `kLightCellUnit` — jednostka siatki świateł top-down (`uLightCell`). Po
  pierwszym passie 3D `texelFetch` w `LightSum` czytał cudzą teksturę → zero świateł, obraz tylko ambientem
  (24/255). `GLRenderer::Flush` w bloku `!mStateValid` (gdy scena top-down odbudowuje swój stan po innym passie)
  wiąże z powrotem `mLightCellTex`/`mLightIndexTex` na jednostki 5/6. Weryfikacja: zrzut nocy 20:00 z registry
  użytkownika (`gl_pixel_lighting=1`) — kolorowe kręgi świateł mapy (czerwone/zielone/niebieskie) na ulicy,
  z cieniami lamp; wcześniej jednolita ciemność 72,7/255. Tymczasowa diagnostyka usunięta (zrzuty
  `uShapeView=6/7/8`, printy `gl_renderer.cpp` i `REG2_3D_TDLIGHTDBG` w `gbh_api.cpp`).
- **Animacja przejścia V (top-down ↔ TPP)**: `frame3d.cpp` — `BuildCameraBasis()` wydzielone z `BuildCamera`,
  `SwoopCamera()` (kamera startuje z pozycji „top-down": 13 komórek nad postacią, patrzy w dół, północ u góry —
  ta sama orientacja co 2D) i w 0,55 s nurkuje w dół do kamery TPP (yaw 0 → sYaw, pitch −90° → kamera TPP,
  `e` = smoothstep, lekkie rozszerzenie FOV w środku). `sSwoop` 0..1, `sSwoopDir` ±1; powrót: kamera 3D wjeżdża
  z powrotem w górę i dopiero na końcu przełącza widok na top-down (`SetView3DEnabled(false)`).
  `REG2_3D_NOSWOOP=1` wyłącza animację, `REG2_3D_VKEYAT=<frame>[,...]` wciska V w klatkach (testy
  bezklawiaturowe). Test: zrzuty klatek 59 (2D noc), 100/150/200 (nurkowanie), 240 (TPP) i log `CAMDBG`
  (eye z 15,37 → 3,1).
- **Kamera przy przełączaniu patrzy tak, jak zwrócony jest sprite gracza** (`sSnapYaw`): `PollToggle` ustawia
  flagę, `PresentTpp` bierze `sYaw = ToF(pSprite->mRotation.rValue) * kAng16ToRadians` (ten sam kąt, którym rysuje
  się model i którym jedzie kamera za autem), `sOrbit = 0`, log `view: camera yaw ...`. Wcześniej `sYaw` zostawało
  z pierwszego wejścia w TPP, więc kamera patrzyła w inną stronę niż postać.
- **Przy okazji: ściany na blokach rampy/stopni blokują kamerę.** Test wysokości ramp (`GradientHeight`) kończył
  się `continue` przed testami ścian, więc cofnięta kamera przechodziła przez ścianę schodów i oglądała kafle
  od środka (test z `VKEYAT`: po `sSnapYaw` kamera 0,63 trafiała w schody). Teraz blok gradientowy sprawdza
  wysokość *i* swoje ściany (`mLeft/mRight/mTop/mBottom`); w teście kamera skraca się do 0,42 i widać plecy
  postaci. Bez snapu (domyślny start TPP) dystans dalej 0,63.

## Tura 194 — przyczyna zawieszania GPU (jednostka 5), dach Schmidta

- **Zawieszenie w samochodzie przy przełączaniu widoku — znaleziona przyczyna.** `LightSum` w shaderze kafelków
  top-down czyta siatkę świateł `uLightCell`/`uLightIndex` (`texelFetch` + pętla `for (k = range.x; k < range.x +
  range.y; k++)`). Jednostki 5/6 należą do tej siatki, a shader modeli 3D wiązał na **jednostce 5** teksturę
  klasy sprite'a (`uClassTex`) — w TPP kafelki są rysowane *pod* obrazem 3D, a `GLRenderer::Flush` wiązał siatkę
  tylko wtedy, gdy `PortFrame3D::TopDownLit()` (a to jest `false` w TPP, bo `TopDownLighting` kończy się wcześnie),
  więc `uLightCell` czytał klasę sprite'a samochodu → `range.y` z losowych bajtów → pętla na miliardy iteracji →
  `amdgpu ring gfx_0.0.0 timeout` (rdzeń 80495: `sSwoop=0.28`, `sSwoopDir=-1`, wątek główny w `dri_flush`).
  Poprawki: (1) `models3d_draw.cpp` — `uClassTex` na jednostce **10** (`glActiveTexture(GL_TEXTURE0 + 10)`);
  (2) `gl_renderer.cpp` — `Flush` wiąże `mLightCellTex`/`mLightIndexTex` przy każdej odbudowie stanu sceny, także w
  TPP (poza blokiem `TopDownLit`); (3) osłona w `LightSum`: `if (range.y > uint(MAX_LIGHTS) || range.x + range.y >
  uint(LIGHT_INDEX_HEIGHT) * uint(LIGHT_INDEX_WIDTH)) return vec3(0.0);` — nowe define
  `LIGHT_INDEX_HEIGHT` (`LightIndexRows()`), żeby obcy texel nie mógł zapętlić GPU.
- **Schmidt (car_036) — dach jak „ćwiartka kuli → pół walca → pół rożka".** `tools/blender/build_car.py`,
  blok `teardrop` (hypercar): przednia szyba to ćwiartka kuli (`sin(t·π/2)` w pionie i taka sama „plan" szerokość
  `0.40 + 0.60·k`), środek to pół walca (stała wysokość i szerokość), a od `roof_back` do `tail_z` pół stożka
  (liniowy spadek wysokości `cabin_top → deck_end` i zwężenie planu do 38%). Nowy `arch_section()`
  (półelipsa od linii pasa do korony + płaska podłoga) zamiast `rounded_section`, budowany `loft_dome(...,
  section_of=...)`; stożek nad bagażnikiem to `PAINT` (szkło kończy się na `rear_window_base`). Regen car_036:
  3644 tri, plan IoU 0,926 (bez zmian). Sprawdzone w `tools/modelsheet.py` i w viewerze (http://127.0.0.1:8765/).
  `reg2_assets` skopiowane.

## Tura 195 — Schmidt wg sprite'a (dom/kopuła → walec → stożek), klamki tylko na drzwiach, płynniejsze V

- **Schmidt (car_036) — proporcje z artykułu sprite'a.** Zmierzone z luminancji sprite'a (`tools/spritescan.py` +
  mapa jasności): nadwozie szklarni otwiera się w wierszu 25 (przednia szyba), pełną szerokość ma od ~34, trzyma do
  ~58 i schodzi do punktu na ~92; w najszerszym miejscu to 24 px na 40 px nadwozia, czyli **0,60** połowy szerokości
  nadwozia (kabina zwykłego auta bierze 0,86). W `build_car.py` blok `teardrop` buduje teraz:
  ćwiartka kuli (wysokość `sin(t·π/2)`, plan 0,82→1,0 — sprite ma szeroki pas szyby od razu, więc przód jest
  zaokrąglony tylko na narożnikach), pół walca (stała wysokość i szerokość, przekrój `arch_section`), pół stożka
  od wiersza 58 do 92 (liniowy spadek wysokości i zwężenie planu do 0,18; za tylną szybą `PAINT`).
  Wcześniej przód rósł na 4 wierszach (ściana), a stożek leciał do samego końca ogona (wiersz 109) jak namiot.
  3532 tri, plan IoU 0,927.
- **Klamki tylko tam, gdzie są drzwi.** `door_spans()`: przy drzwiach podnoszonych (`lift` z `doors.py` +
  `DOOR_SWINGS == "up"` — tylko Schmidt) art z klatek otwarcia pokazuje *panel nad maską*, a nie futrynę
  (wiersze 6..23 = maska!), więc zakres bierze się z tabeli gry (`door_px`, punkty wejścia + rozstaw) zamiast
  z tych wierszy. Drzwi Schmidta to teraz -0,223..0,004 i 0,012..0,238 (środek auta, symetrycznie), a klamki
  siedzą na ich tylnych krawędziach zamiast na tylnym błotniku.
- **Płynniejsze przejście V + niżej kamera top-down** (dokończone w turze 196): `SwoopCamera` w `frame3d.cpp`:
  blend w układzie biegunowym (yaw, pitch, odległość) zamiast liniowo między dwoma oczami, podwójny smoothstep na
  czasie (0,60 s), mniejszy puls FOV (0,10); poza top-down poprawiona w turze 196 na pionową kamerę 4,8 komórki
  (patrz niżej). `reg2_assets` skopiowane.

## Tura 196 — przejście V: obrót na północ od razu, poza top-down dopasowana do obrazu 2D

- **Poza top-down = dokładnie to, co rysuje gra.** Zmierzone przez dopasowanie obrazów: zrzut 2D (ten sam
  przystanek) vs zrzut 3D pionowo z góry (`REG2_3D_TOPDOWN3D` + `REG2_3D_TOPDOWNDIST`) dla dystansów 4, 6, 8, 10 i
  skal 0,35–2,6 — wszystkie cztery wskazują ten sam dystans **4,8 komórki** przy pionowym patrzeniu (korelacja
  0,85–0,90; przesunięcie 0,0 = kamera nad postacią). `kTopDownPitch = -π/2`, `kTopDownDistance = 4,8`.
  Uzasadnienie pionu: projekcja gry dzieli przez `(8 − z) + camZ` — to paralaksa wysokości kamery patrzącej
  prosto w dół, nie przechył; 7,5 i 13 komórek były za wysoko (13 „odlatywało", 7,5 wciąż 1,5× za daleko, stąd
  przeskok przy powrocie do obrazu 2D). Sprawdzone: klatka 2D i pierwsza klatka 3D po `V` mają ten sam kadr
  (szyld SAVES w tym samym miejscu i rozmiarze).
- **Obrót na północ od razu na starcie przejścia.** Yaw blenduje się w pierwszych 45 % czasu (osobna krzywa od
  pitch/dystansu, liczona z właściwej strony dla obu kierunków: `sSwoopDir`), potem zostaje tylko najazd/odjazd —
  kamera jest północą u góry długo przed cięciem na obraz 2D. Sprawdzone klatkami: wejście 41/45/52/60 (kadr 2D →
  obrót → nurkowanie), powrót 66/78/92/120 (obrót w pierwszych klatkach, potem sam wzlot).

## Tura 197 — obrót V bez szarpnięcia, stożkowy tył Schmidta, samocień modeli nocą

- **Przejście V: yaw wraca razem z resztą ruchu.** `SwoopCamera` blenduje teraz obrót kątem `e` (podwójny
  smoothstep) przez **całe** 0,60 s, krótszą stroną (yaw zawinięty do −π..π) — wcześniejszy wczesny obrót w
  pierwszych 45 % dawał szarpnięcie o 180°, gdy postać była odwrócona w drugą stronę. Kamera obraca się i wznosi
  (lub nurkuje) jednym ciągłym ruchem, a na końcu dokładnie trafia w północ (orientacja obrazu 2D).
  Sprawdzone klatkami wejścia (40→150→300→450→560) i wyjścia (62→85→105→125→160).
- **Samocień modeli nocą — poprawiony.** Passy cieni słońca/księżyca (daleki i bliski) rysowały modele bez
  zmiany cullingu: w mapie głębi lądowała ich **bliższa** powierzchnia, więc karoseria i postacie rzucały cień na
  siebie (w dzień cienkie prążki, w nocy — przy `uShadowSoft = 4` szerokie PCF — plamy). Teraz tak jak passy lamp
  `glCullFace(GL_FRONT)` przed `PortModels3DDraw::Draw` (i w pasie cienia słońca w top-down przed
  `DrawCarShadows`): mapa trzyma dalszą stronę każdego modelu. Sprawdzone: cienie budynków/aut w top-down i TPP
  dalej na miejscu (zrzut nocy, passy luster/słońca bez zmian).
- **Schmidt (car_036): tył stożkowy do samego końca.** `tail_sink(z)` w `build_car.py`: od końca walca (wiersz 58)
  do końca auta całe nadwozie zwęża się w planie (quartic, żeby tylne koła zostały na prawie pełnej szerokości,
  a sam ogon się ściągał) i obniża (potęgowe przejście do wysokości ogona); szklarnia buduje pół stożka aż do
  `tail_z` (wcześniej kończył się na wierszu 92 i zostawał płaski „pokład" do wiersza 109). Szczegóły na boku
  (listwy nadkoli, rocker, markery, klamki) liczą flankę z `tub_half`/`tub_h`, klapka dyfuzora, żebra, wydechy i
  płetwy skalują się `tail_w`; koła przez `add_wheels(half_fn=tub_half)`. Naprawione drobiazgi z audytu: sliver
  4 mm na końcu stożka (spód stożka idzie po `tub_h`), 4 odwrócone trójkąty (płetwy + nadkole wyżej niż tył —
  `tub_flank` z clampem wysokości). Wynik: 3516 tri, `inv 0`, plan IoU 0,935 (było 0,927).
  `reg2_assets` skopiowane.

## Tura 198 — Stinger (bąbel kokpitu), łukowate przednie szyby, klamki tylko na drzwiach

- **Stinger (car_046) to nie Schmidt — własny kształt `bubble`** (`tools/vehicle_types.py: BODY_SHAPES[46]`,
  `build_car.py` blok `bubble` w budowie szklarni). Kokpit to bąbel: kopuła nad przednią szybą (wiersz 45→55),
  pół walca nad miejscami (55→~80) i pół stożka schodzący do grzebienia na bagażniku (~80→88). Plan z jasności
  sprite'a: kokpit ma 30 px na 60 px nadwozia (0,50 połowy szerokości), trzyma to od wiersza 63 do 82 i zwęża się
  do ~12 px do wiersza 88. **Nadwozie i bagażnik zostają pełnej szerokości** (żadnego `tail_sink` jak w Schmidtcie:
  tam stożek zjada cały ogon, tu tylko kokpit). Szklarnia zbudowana `loft_dome` + `arch_section`,
  `extra_levels=(belt, roof_rail)` (dzięki temu `cabin_material` widzi pas bocznej szyby jak w zwykłym nadwoziu),
  próg „ramienia" szyby `screen_shoulder = 0.86` (bąbel jest cały szybą od pasa w górę, sprite rysuje przednią
  szybę tak szeroką jak dach — w saloonie zostaje 0,52). Wynik: 3524 tri, `inv 0`, plan IoU 0,961.
- **Łukowate przednie szyby (`windscreen_bow`).** `tools/spritescan.py: SpriteParts.windscreen_bow()` mierzy, o ile
  czoło pasa szyby cofa się na skrajnych kolumnach względem środka (i przy jakiej połowie szerokości to zmierzono),
  `tools/cars.py` wpisuje to do `glass.windscreen_bow` (`{px, half_px}` w pikselach sprite'a). Zmierzone dla 57 aut,
  20 ma wyraźny łuk: Meteor 47 — 5,5 px, Meteor 48 — 5,0, Hachura 49 — 4,75, Michelli 53 — 3,75, Trance-Am 62 —
  3,5, Miara 37 — 2,62, Stinger 46 — 2,38, Z-Type 70 — 2,25, B-Type 50 — 1,75, Benson 35 — 1,62, Beamer 5 — 1,53.
  `loft()` i `loft_dome()` dostały `warp_z(x, z)`: `build_car.py` liczy z tego `windscreen_warp` — łuk jest
  **quartic** (`(x/half)^4`), bo tak wygląda sprite (płaski środek, skrajne kolumny unoszą się dopiero przy
  0,7–0,9 połowy szerokości), przycięty do zmierzonej połowy szerokości szkła (dalsze przedłużenie paraboli
  zjadało całą szybę, bo szklarnia jest szersza niż szkło) i max 0,5 długości pasa szyby; wygasa do 0 na krawędzi
  dachu. Warunek: tylko zmierzone szyby (`windscreen_measured`), inaczej łuk brałby się z pasma z tabeli.
  Efekt: czoło szyby jest łukiem w planie (Meteor 47: prostokąt → łuk), a plan IoU bez zmian (średnia 0,9378).
- **Klamki tylko na drzwiach — 2-drzwiowe auto ma 2 klamki.** `cars.py` dopisuje `seats` (`passengers` + kierowca),
  a `add_door_handles` przy `seats <= 3` kładzie **jeden zamek na stronę** (pierwszy span), bo tabela gry dzieli
  jedno drzwi dwumiejscowego auta na dwa wpisy. Jedyny taki przypadek to Schmidt (`doors 4`, `seats 2`) — miał
  4 klamki (z = −0,092 i +0,142 z każdej strony), teraz ma 2 (z = −0,056). Stinger i reszta bez zmian.
- **Audyt:** 83 auta, 0 odwróconych trójkątów poza jednym zastanym w `car_063` (Truck Cab, już wcześniej na liście);
  śr. plan IoU 0,9378; `reg2_assets` skopiowane. Sprawdzone w viewerze (Stinger: bąbel nad kokpitem) i arkuszami
  modeli (Meteor 47/48, Hachura 49, Schmidt).

## Tura 199 — brak szarpnięcia przy V (baza kamery), cienie lamp w pionie, szerszy kokpit Stingera

- **Szarpnięcie przy zmianie perspektywy — przyczyna w bazie kamery (`BuildCameraBasis`).** Gałąź „kamera patrzy
  prosto w dół" (gdy iloczyn wektorowy znika) nazywała `right = (cos yaw, −sin yaw, 0)`, a gałąź ogólna
  `worldUp × fwd` w **granicy przy pionie** daje `(−cos yaw, sin yaw, 0)` — znak przeciwny, czyli obrót obrazu o
  180° w momencie, gdy kamera opuszcza pion. Przy `V` z top-down: pierwsza klatka 3D (pitch ≈ −π/2) brała gałąź
  ogólną i cały obraz stał się do góry nogami (zrzut klatki 2D vs pierwszej 3D: różnica 19,2; po poprawce 11,2 —
  zostały tylko różnice świateł). Poprawka: gałąź pionowa = granica `(−cos yaw, sin yaw, 0)` i `up = (sin yaw,
  cos yaw, 0)`; „północ na górze" w tej konwencji to **yaw = π** (`kTopDownYaw`) — tyle ustawia `SwoopCamera` na
  starcie i `topDown3D` (oba audity; wcześniej przechylony audit `−1,42` rysował mapę obróconą o 180°). Swoop
  blenduje teraz `yaw` od `kTopDownYaw` do `sYaw` krótszą stroną (`delta = wrap(yaw − kTopDownYaw)`, `y = kTopDownYaw
  + delta·e`). Sprawdzone klatkami (`REG2_3D_SWOOPDBG=1`, nowy podgląd kamery co klatkę): cięcie 2D→3D 11,2 (samo
  światło), cięcie 3D→2D ok. 2,8, obrót w klatkach 0–3°/klatkę bez skoków, oba kierunki.
- **Cienie latarni liczone w pionie.** Gra rzuca światło latarni jako **płaską plamę pod latarnią** (`LightSum` nie
  ma kierunku — światło to punkt z zasięgiem, płytki w kole są oświetlone, poza nim nie), a mapa cienia lampy była
  rzutowana **perspektywicznie z głowicy latarni** (`fwd = (0,0,−1)` z wysokości 3,5). Przez to ściana 3 komórki
  dalej, kabel nad ulicą czy auto obok słupa rzucały cień długi na pół ulicy (diff on/off: pas cienia przez całą
  szerokość ulicy) i światło przestawało wyglądać jak plama pod latarnią. Teraz dla lamp punktowych (nie świateł
  auta) kamera cienia stoi **120 komór nad światłem** i patrzy prosto w dół: `tan = extent / 120` (tile obejmuje
  tylko plamę `extent = pool + 0,9`, więc rozdzielczość skoczyła z ~24 na ~85 texeli/komórkę), `near/far = 120 − 48 /
  120 + 4`, a cull (`LampShadowReach`) bierze `extent + 1,5` zamiast `far + 1` (inaczej pass rysowałby 100 komórek
  modeli). Światło bez zmian (te same pozycje z siatki gry, `SceneLampShadow` nadal dopasowuje slot po
  `uLampPosA`); doszedł `uLampShadowPosA` = pozycja kamery cienia. Efekt: cień auta/kabli tuż pod obiektem, plama
  równa pod latarnią (diff on/off), brak pasa cienia przez ulicę; światła aut (beam) bez zmian.
- **Stinger: kokpit szerszy.** `panels.roof` z `tools/carparts.py` dla car_046 to **0,664 szerokości nadwozia**
  (`width_max 0,667`), szkło 0,588 — wcześniejsze `kFull = 0,50` brało jasny błysk w środku dachu (30 px z 60 px) za
  całą szerokość kokpitu. Teraz `kFull = 0,66`, kopuła otwiera się 0,70→1,0, walec do `lerp(roof_front, roof_back,
  0,94)`, stożek zwęża do `1 − 0,73·t` (0,18 szerokości nadwozia — grzebień z artykułu). Nadwozie i bagażnik dalej
  pełnej szerokości. 3524 tri, `inv 0`, plan IoU 0,961.

## Tura 200 — ściana „w poprzek chodnika" (diagnoza), gniazdo testowe `REG2_3D_API`

- **Ściana w (83..85, 243): to nie dane mapy, to `gapFace` bake'u.** Bloki mostu (82,240..245) na poziomie 2 mają
  tylko `mLid` (pomost) i **żadnych słów ścian** — gra ich boków nie rysuje. `gapFace` (łatka na „dziurę w elewacji":
  liddowany blok z pustym słowem boku, pożyczający kafel od sąsiada w tej samej płaszczyźnie) pożyczał od
  (82,243) `0dcd` i stawiał bok pomostu na całej długości — wyglądało to jak ściana w poprzek przejazdu pod mostem.
  Zmierzone: `REG2_3D_WALLDBG` (`after-before 0` dla bloków (82,241..244)), `REG2_3D_TILEDUMP` (`reason 6` przy
  (82,241..244)), `REG2_3D_GROUNDDBG` (grunt pod rampą 3,25/3,75 — rampa na poziomie 3 zaczyna się na z=3,0),
  `REG2_3D_WALLCHECK` (`gap` na (82,241..244) + `uncovered` `0dcd` na (82,243)).
- **Reguła zawężona i cofnięta.** Próba „bok tylko gdy ściana jest po obu stronach płaszczyzny" (919 → 29 łat)
  otwierała dziury w bokach bloczków (użytkownik: „boczne mają już dziury"), a inne warianty (np. „pod rampą nie
  buduj ścian" — 4085 ścian) rwały elewacje w 3000 miejsc. Ostatecznie `gapFace` wraca do stanu sprzed tury
  (919 łat): w top-downie ta ściana **jest** (potwierdzone przez użytkownika), więc w 3D też ma być.
- **`REG2_3D_API=<port>`** — gniazdo poleceń TCP w grze (127.0.0.1) + klient `tools/gameapi.py`. Jedna linia =
  komenda, jedna linia = odpowiedź: `tp`, `view`, `cam`, `yaw/pitch/dist`, `camfree`, `topdown`, `hour`, `key`,
  `pick <u> <v>`, `shot <plik>`, `state`, `quit`. Opis: `docs-3d/TEST-API.md`. Dzięki temu test to jedno uruchomienie
  gry i dowolna liczba miejsc: teleport, kamera, zrzut i **liczbowy odczyt „co jest pod pikselem"** (`pick`).
- **`REG2_3D_GROUNDDBG=x0,y0,x1,y1`** — najwyższy blok, `FindGroundZForCoord` i wpis tabeli slope'ów per komórka.

## Tura 201 — Big Bug (model 38) jako Beetle, nie van

- **Big Bug był budowany jako `buggy` (one-box)** — `tools/vehicle_types.py` dawało model 38 do
  `build_onebox` (van/bus/APC: płaskie boki, pasmo szyb, `top_scale 0,90`), więc wyglądał jak van, choć jego
  sprite (33) to Beetle z szerokimi błotnikami: 0,60 × 0,89 komórki, dach 42–90 z 114 rzędów jak w Bug (41–84
  ze 104). Teraz `beetle` (`tools/vehicle_types.py`: 38 → `("Big Bug", "beetle", "buggy")`), profil z tabeli
  `beetle`, spec i model przebudowane.
- **Błotniki Big Buga są w planie sprite'a, nie osobnym nadkolem.** Sprite to „orzeszek": nad oboma osiami
  0,297 połowy szerokości, w kabinie 0,219 (Bug: 0,234 vs 0,219, tylko 7 %). `build_beetle` stawiał nadkole
  (`fender`) na sylwetkę sprite'a, a ciało loftował z planu — przy flarze 36 % nadkole siedziało w ciele
  (rozwalone kliny w widoku z przodu i pływające płytki w widoku z góry). Teraz: gdy flara osi wobec kabiny
  przekracza 15 % (`fenders_in_plan` w `build_beetle`), ciało idzie za planem sprite'a, a osobne nadkola są
  pomijane; światła przednie liczone wtedy z sylwetki na własnym rzędzie lampy, nie z szerokości osi.
  Bug (7 % flary) bez zmian — nadkola jak były.
- **Wynik:** car_038 3026 tri, 0,60 × 0,35 × 0,92, plan IoU 0,944 (było 0,945 jako „buggy"), brak otwartych
  krawędzi poza drzwiami/szybami (292, Bug 300). Sprawdzone w viewerze (Big Bug vs Bug z tej samej kamery) i
  arkuszem `tools/modelsheet.py` (widoki z 12 stron + wersja z malowanym sprite'em). Assety skopiowane
  (`reg2_assets`), tabele w `docs-3d/CARS-3D.md` przegenerowane (`tools/car_anatomy.py`).

## Tura 202 — reguła ścian (top-down jedynym źródłem prawdy), światła w shaderze, słońce i księżyc

- **Ściany tylko tam, gdzie gra ma kolizję.** Nowa zasada (użytkownik: „top-down to jedyne źródło prawdy, tekstury
  dokładamy tylko tam, gdzie gra ma kolizję"): bake 3D buduje ścianę w miejscu, które gra narysowała w 2D (przechwycone
  trójkąty) albo które ma kolizję — a kolizja (`Map_0x370::IsTileBlockedForSprite`) żyje na **obu stronach granicy**
  (słowo własne komórki i przeciwne słowo sąsiada). `gapFace` w `world3d_bake.cpp` liczy teraz kolizję z
  *naprzeciwległego* słowa sąsiada (nie „od sąsiada wzdłuż ściany") i bierze z niego kafel — 1164 przypadki zamiast
  919 „pożyczek", a most (82,241..242) i inne bloki z samym `mLid` nie dostają już ściany w poprzek jezdni.
  Server brzegowych ścian gry (`WallBoundaryCovered` w `world3d.cpp`, bit per granica per poziom, wypełniany w
  `CaptureTriangle` dla nie-bake'owych trójkątów): `FinalizeWallGaps()` po pętli poziomów usuwa łatki, których granicę
  sąsiad narysował sam (1018 trójkątów) — bez tego powstawały dwie współpłaszczyznowe ściany (z-fighting).
  WALLCHECK po zmianie: 687 niepokrytych ścian (było 705), zero nowych dziur.
- **Big Bug (38) jako Beetle** — patrz tura 201 wyżej; tu jeszcze: dekoracje na masce (`ornament`/`vent` z
  `parts.details`) siedzą teraz na powierzchni kopuły, nie na linii `belt`: `add_contour_part(..., surface=)` + nowa
  globalna `dome_surface` (top_at z `build_beetle`), więc każdy rząd profilu dotyka maski (¼ wysokości wpuszczona).
  Dotyczy obu chrząszczy (Bug i Big Bug).
- **Shadery — więcej świateł i cieni naraz.** `kMaxDynLights` / `kMaxDynamicLights` / `kFrameLights`: 64 → **96**
  (shader 3D dostaje 96 najsilniejszych świateł z promienia 160 komórek). Atlas cieni lamp: **16 slotów 4×4**
  (`kLampShadowSlots = 16`, `kLampShadowTilesY = 4`, `tileCount = vec2(4,4)` w `scene_shader.cpp`) — do 16 lamp/czołówek
  rzuca cień jednocześnie. Słońce (kierunkowe) i kaskada bliska zostają.
- **Słońce i księżyc naprawdę zależą od wysokości i pory dnia.** `Sun.mStrength` (0..1) liczone w `SunForState`:
  dzień `0.60 + 0.40·elevNorm` (elevNorm: 0 przy wschodzie/zachodzie, 1 w południe), noc: księżyc `0.45..0.60` wg
  swojej wysokości (wznosi się do północy), miksowane wagą dnia; `SceneSunTerm` skaluje kontrast kształtu przez
  `uSunStrength` — niska pozycja = słabszy kierunkowy blask i płytszy cień (ten sam `uShadeLo`), a płaskie
  oświetlone pole zostaje 1.0 (zgodność jasności 2D/3D). Minimalna wysokość słońca-do-cienia `REG2_3D_SUNZ`: 0.78 →
  0.62 (cień dłuższy rano i po południu, w samo południe 0.8·wysokości). `REG2_3D_SUNDBG=1` wypisuje `strength`.

## Tura 203 — szyby tylko na drzwiach, gładka bryła chrząszczy, kabiny ciągników

- **Bug i Big Bug — szyby już tylko w drzwiach.** `build_beetle` malował szkło na całym pasie kabiny
  (`abs(n.x) > 0.42` w przedziale `z_wf..z_rb`), przez co boki auta miały szybę na całej długości. Ten warunek
  usunięty — bok w pasie drzwi jest `PAINT`, a szybę daje wyłącznie `door_at` (panel drzwi z `door_art`).
- **Big Bug „za bardzo pofalowany" — jedna kopuła.** `build_beetle` liczył szerokość ciała per rząd stacji
  (`half_width_at`), a plan Big Buga ma flarę 36 % nad osiami — body i nadkola walczyły o sylwetkę. Teraz:
  `cabin_half` = najszerszy rząd kabiny, `body_cap = cabin_half · 1.08`, `half_at(z) = min(half_width_at(z), body_cap)`
  — kokpit jest jednym gładkim jajem, a nadkola (zawsze budowane) siedzą w nim. Lampy znów z obwiedni własnego
  rzędu (`half_width_at(z_front_wheel)`).
- **„Odstająca szyba z tyłu" Buga.** Nowa `dome_half_at_height(z, y)` w `build_beetle` (global `dome_surface` +
  ta funkcja): szerokość kopuły na wysokości `y` (egg: bark 0,42, korona `top_scale·hw`, `pow(…, 1/0.9)`).
  `add_contour_part(..., half_at_y=)` przycina `x0/x1` każdego rzędu do kopuły w jego własnej wysokości, a
  `add_measured_details` podaje `panel_surface`/`panel_half` dla `beetle` (poza `panel = "roof"`) — szyba tylna i
  ozdoby leżą teraz na kopule zamiast stać w powietrzu.
- **Ciągniki (63/64) — kabina z zmierzonych szyb.** `build_tractor`: `hood_end_z = z_nose + length · ws_rows[0]/art_rows`,
  `cab_front = hood_end_z`, `cab_back = z_nose + length · rw_rows[1]/art_rows` — kabina kończy się tam, gdzie sprite
  ma tylną szybę, a nie w stałym ułamku. Wynik: car_063 4302 tri 0,647 × 0,733 × 1,013 plan IoU 0,909,
  car_064 4282 tri 0,695 × 0,767 × 1,021 IoU 0,914 (kabina ~57 % długości, dalej rama).
- **Wyniki modeli.** car_008 (Bug) 4322 tri 0,478 × 0,336 × 0,839 IoU 0,959, car_038 (Big Bug) 4090 tri
  0,604 × 0,353 × 0,917 IoU 0,918. Assety skopiowane (`reg2_assets`), arkusze `tools/modelsheet.py` + `--plan`
  (sylwetka modelu na sprice) obejrzane.

## Tura 204 — 128 świateł, specular od lamp, twarz pedsa

- **Więcej świateł w shaderze.** `kMaxDynLights` (GLSL) / `kMaxDynamicLights` (pass3d.cpp) / `kFrameLights`
  (frame3d.cpp): 96 → **128**; promień zbierania `kLightReach` 160 → **220** komórek. Atlas cieni lamp zostaje
  4×4 = 16 slotów 1024². Sprawdzone w grze (harness headless, cykl doba/noc): brak błędu kompilacji shadera,
  zrzuty godz. 12 i 22 różnią się jasnością, brak przepaleń (`clip` 0,04 %).
- **Blik od lamp.** W `Shade` (`shader_common.cpp`) pętla świateł liczy dodatkowo `lampSpec`: `hv =
  normalize(toLamp·invLen + viewDir)`, `lamp · pow(max(dot(n, hv), 0), shininess)`; po pętli
  `colour += specular · lampSpec · (shininess + 8) / 25 · 0.5`. Materiał bez `specular` (kafelki, beton) nie
  dostaje bliku, mokry asfalt i chrom łapią refleks latarni/reflektora.
- **Szara twarz pedsa.** `SamplePedColours` (`frame3d.cpp`): gdy w palecie sprite'a nie ma żadnego koloru skóry
  (`IsSkinColour` nic nie zwróciło), ustawiany jest stały cielisty **0,65 / 0,44 / 0,31** zamiast szarego
  fallbacku 0,72. Sprawdzone w logu: `skin 0.65 0.44 0.31` dla sprite'ów bez skóry.

## Tura 205 — crash w menu pauzy na stronie CONTROLS (przepełnienie tablicy pozycji)

- **Objaw:** gra wywalała się przy wejściu w ESC → CONTROLS (SIGSEGV w `port_wcscmp` z
  `PortSettings::TranslatePlural` ← `PortMenu::Draw` ← `PortPauseMenu::Draw`). Zrzut rdzenia (14:19, 14:22) pokazał
  `item.mTitle` = `0x432a0000431e0000` (dwa floaty: 158.0, 170.0).
- **Przyczyna:** `kMaxItems = 21` w `menu.cpp`, a strona CONTROLS buduje **22** pozycje: 14 pokazanych bindów
  (`kNumShownControls`) + 6 ustawień (`kControls`, `kAimCamera`, `kFollowCamera`, `kStrafeAnimation`, `kCrosshair`,
  `kVibration`) + `DEFAULT KEYS` + `BACK`. 22. zapis trafiał w `Layout::mY[]`, a pętla układu nadpisywała
  `Layout::mCount` bitami floatu → `Draw` iterował po milionie pozycji i czytał śmieci jako wskaźnik tytułu.
  Limit był ustawiony, zanim doszły 4 ustawienia 3D (`kFollowCamera` itd.).
- **Naprawa:** `kMaxItems = 24` + `static_assert(kNumShownControls + 8 <= kMaxItems)` (sprawdza stronę CONTROLS w
  czasie kompilacji) + `Add(pItems, n, item)` z ograniczeniem do `kMaxItems` — wszystkie 32 dopisania pozycji idą
  przez nią, więc żadna strona nie wyjdzie poza tablicę po cichu.
- **Sprawdzone w grze (harness + API):** ESC → CONTROLS rysuje 22 linie (zrzut), GAME/GRAPHICS/DISPLAY/SOUND/CONTROLS
  otwierają się i wracają ESC, menu zamyka się, gra żyje.

## Tura 206 — dziura za markizą (blok-dekoracja to nie masa), cienie w nocy i cienie sprite'ów

- **Dziura w ścianie za markizą (124,120) lvl 2.** W TPP widać było czarny (niebo) prostokąt w ścianie pod markizą; w
  top-downie ta ściana jest. `REG2_3D_POSVIEW` na tym pikselu pokazał sam kafel markizy (333, cut-out) a `pick` —
  brak czegokolwiek za nim; `REG2_3D_SKIPTILE=333` (nowy debug: pomiń batche kafla) odsłonił, że za markizą nie ma
  ściany. Mapa: blok (124,120) lvl 2 ma `lid 514c` (kafel 332) i `T/B 114d` (kafel 333 = markiza, 66 % przezroczysta),
  a sąsiedni blok (125,120) ma `L 0e92` — ściana budynku stoi na x=125. Bake pomijał ją, bo `solidAt(124,120)`
  uznawało sąsiada z `mLid` za masę („ściana między dwoma bryłami jest wewnątrz poziomu"). Ale blok, którego własne
  ściany są obrazkami obiektu (markiza, balustrada), nie jest masą — `solidAt` sprawdza teraz też `faceIsObject`
  na `mLeft/mRight/mTop/mBottom` sąsiada. WALLCHECK: 687 → 653 ścian z kaflem, którego siatka nie pokrywa;
  „collision walls" 1018 → 1046. Dziura zniknęła (zrzut z tego samego miejsca).
- **Cienie w nocy.** `uShadowSoft` rósł czterokrotnie (1 + 3·night): 5 próbek co 5 texeli w 280-komórkowej mapie
  rozmywało cień na metry i żaden nocny cień nie zostawał. Teraz 1 + 0,6·night; `moonStrength` 0,45–0,60 →
  **0,75–0,95**; `mShadeLo` w nocy 0,82 → **0,58** (0,50 + 0,08·night). Cień księżyca to ~30 % ciemniejsza
  powierzchnia zamiast 9 %.
- **Cienie w 3D jaśniejsze niż w top-downie.** Jądro PCF z 1,25 → **1,0** texela na skok (ciaśniejsze, ten sam
  obrót na piksel), więc krawędź cienia nie „wypija" już połowy jego wnętrza.
- **Sprite'y nie rzucały cieni.** Pasy głębi (słońce/księżyc, lampy) rysują modele z `GL_CULL_FACE` + `GL_CULL_FACE`
  = GL_FRONT (żeby w mapie był tył bryły). Karta sprite'a to jeden czworokąt o jednym wirowaniu — culling
  przedniej ściany wyrzucał **wszystkie** karty (płot, znak, budka, pick-up). `PortModels3DDraw::Draw` wyłącza
  culling na czas atlasu sprite'ów w pasie głębi i włącza go z powrotem przed modelami.
- **`REG2_3D_SKIPTILE=<kafel>[,<kafel>…]`** — pomija batche wybranych kafli w przebiegu widoku (diagnostyka: „co
  jest za tą powierzchnią").

## Tura 207 — podłoga łącznika kopiowana z sufitu, cienie 3D dopasowane do top-downu

- **Dziura w podłodze łącznika (kafle bez lidu wewnątrz pokładu).** Blok typu AIR, który leży w środku pokładu
  (ma własne słowa ścian i co najmniej 2 sąsiadów na tym samym poziomie z lidem), a mapa nie daje mu lidu, jest w 3D
  dziurą w podłodze — oryginalna kamera z góry go nie widzi, więc nie rysuje. Bake kopiuje teraz kafel z sufitu nad
  nim (pierwszy blok wyżej z lidem, nie-liściem) i kładzie go jako podłogę **jeden poziom niżej** (`deckNoLid` w
  `world3d_bake.cpp`, ta sama droga co `lidFromCeiling`): +428 płytek podłogi w całej mapie (3176 → 4032 trójkątów
  lidu, `lidsCeiling` 1201 → 1629).
- **Cienie 3D jaśniejsze od top-downu.** Top-down dokłada do cienia własną maskę miękkiego cienia (przebieg
  `oShadow` w `gl_renderer.cpp`), której 3D nie ma — zmierzone na tym samym ujęciu (2D vs `topdown on` 3D, 15:00):
  ciemna/jasna jezdnia 0,461 w 2D wobec 0,517 w 3D. W `SceneSunTerm` (scene_shader.cpp) cień w widoku 3D
  (`uShadowNearTexel > 0` — zero w top-downie) bierze teraz ten sam ostatni krok: `shape *= 1 - 0,10 * (1 - shadow)`.
  Po zmianie: 2D 0,461, 3D **0,475**. Jasność jezdni w słońcu nadal ~5 % wyższa w 3D (mapa cieniuje kafle
  `set_shading_lev`, czego siatka 3D nie nosi).

## Tura 208 — spód wiaduktu nad jezdnią (widok w górę spod przęsła)

- **Dziura pod wiaduktem (komórki 106–110 × 143–144, poziom 4).** Z ulicy (HUD: `cell 109,141 lvl 2`,
  `pos 110.0 141.9 2.3`, `yaw 332 NW`, `pitch 39`, `see 108,144 lvl 5 tile 671`) widać ceglany pokład przęsła,
  a pod jego krawędzią — niebo: siatka nie ma tam **spodu**. Mapa: blok lvl 4 z `lid 0x29f` (kafel 671 = cegła)
  i własnymi ścianami `T/B 0e81` (kafel 641, pas arkad); pod nim (lvl 3) jest puste powietrze, a jezdnia leży
  na lvl 1. Pass „undersides" w `world3d_bake.cpp` liczył sąsiadów z podłogą **na poziomie `level-1`** i wymagał
  ich ≥ 2 — pod wiaduktem takich nie ma (0), więc spodu nie budował; widać było samą pokrywę od tyłu na `z=5`
  (pik `pick 0.5 0.5` → `lvl 5, normal +z`, a po zmianie `lvl 4, normal -z`).
- **Fix**: blok z pokrywą, który nie ma stropu pod sobą, ma własne słowa ścian (jest bryłą) i ma grunt
  w swojej kolumnie niżej (jezdnia, chodnik — przęsło nad ulicą), dostaje spód w `z = level` z kaflem własnej
  pokrywy (`spanOverGround` w `world3d_bake.cpp`, ta sama droga co dotychczasowe `floorNeighbours >= 2`).
  To jest „kopia sufitu jako podłoga, jeden kafel niżej”: spód leży o poziom niżej niż pokrywa, z którą gra
  nie miała czego pokazać od dołu.
- **Liczby (`wil`)**: `undersides` 1986 → **4196**, świat 300 267 → **302 477** trójkątów (+0,7 %),
  „world baked" 819 kafli bez zmian; `geometry check` bez zmian (595 bloków z pokrywą bez geometrii, 0 nowych
  dziur). 2D i top-down 3D bez zmian (spody nie są widoczne z góry) — sprawdzone zrzutami z tego samego miejsca
  (`view 2d` vs `topdown on 6`) i z audytu `topdown on 9`.
- Sprawdzony też podgląd z dołu na innym nowym spodzie (38,12 lvl 4, okolica SUNNYSIDE): wygląda jak podbitka
  nadwieszonej kondygnacji (betonowa płyta z gzymsem), nic nie wisi w powietrzu.

## Tura 209 — Medicar (34): maska zamiast skosu kabiny, szyba czołowa jako szkło

- **Co było nie tak.** Medicar budował się jako kabinowy van (`rake` 0,17 z profilu `van`): cały przód (0–17 %
  długości) był skośną „szybą" pokrytą farbą sprite'a (maska malowana na skosie), więc w 3D przód był wielką
  beżową płytą, a chromowane detale maski (ornamenty z mapy części) leżały w tym skosie niewidoczne. Tabela gry
  (`front_window` 17 przy `h` 95) i sprite (`CARS-3D`: nose 0–32 %, windscreen 32–36 %, roof 36–92 %) mówią, że
  Medicar ma **maskę**: 0–31 % maska, 31–35 % szyba, od 35 % dach.
- **Profil.** `tools/vehicle_profiles.py`: `("van", "medicar")` → `{"bonnet": 0.31, "bonnet_top": 0.55,
  "rake": 0.35}` (nowe klucze `bonnet`/`bonnet_top`, udokumentowane w README-3D).
- **Builder** (`tools/blender/build_car.py`, `build_onebox`): `body_top` buduje płaską pokrywę maski na linii
  pasa (przód 5 % wysokości niżej, zaokrąglony), skos szyby dopiero między `bonnet` a `rake`; `body_material`
  kładzie `GLASS` tylko na tym skosie (wcześniej na całym przodzie); `is_window` liczy pasmo szyby kabiny od
  końca maski (żadnego okna na masce); listwa koguta na początku dachu (`beacon_share`, bo przy `roof_z0`
  sprzed maski wisiała nad maską).
- **Wynik**: model 2435 tri (było 2439), IoU planu 0,991 bez zmian; w 3D: maska z chromowanymi detalami na
  pokrywie, szyba czołowa jako `car_glass` (wcześniej farba), okna kabiny (drzwi) + pasmo tylne bez zmian,
  kogut na przedzie dachu. Inne vany (68, 52, 27) przebudowane kontrolnie: identyczna liczba trójkątów
  (2250 / 2157 / 2046), profil `van` bez zmian. Sprawdzone w grze (`REG2_3D_TESTCAR=34 REG2_3D_TESTSKIN=29`,
  zrzuty front / 3-4 / bok / tył) i w `modelsheet.py` (widok z teksturą sprite'a).

## Tura 210 — atlas + klatki animacji drzwi z gry, szyba w tylnych drzwiach wanów

- **Atlas i animacje drzwi.** Zrzut z gry (`REG2_3D_DUMPATLAS=/tmp/lv280/atlas`): 10 stron + `atlas_car_open`
  (714 klatek). `tools/build_atlases.py` dał identyczne manifesty dla wszystkich istniejących typów (`car`, `car_body`,
  `car_door`, `ped*`, `code_obj*`, `map_obj`, `user`, `font`, `object`, `damage`) i **nową** stronę `open` (klatki
  otwierania drzwi, `open.json` 96 wpisów + `open.png`), której w `addons/atlases` brakowało — dołożona.
  `tools/doors.py --dump` przemierzył 83 auta ponownie: `doors.json` bez zmian (0 różnic).
- **Szyba w tylnych drzwiach.** Vany z tylnymi drzwiami (4 G4 Bank Van, 34 Medicar, 52 SWAT Van) miały pasmo
  `is_window` 0.82–0.93 na boku, czyli okno na panelu przy tylnym narożniku, a same skrzydła drzwi bez szyby.
  Teraz `is_window` zwraca `not REAR_DOORS` dla tego pasma, a `rear_door_cap` (`build_car.py`) kładzie na każdym
  skrzydle szybę w paśmie `belt..win_top` (margines 20 % pasa, `x` 0.16–0.82 półszerokości) z materiałem
  `car_glass_door_<n>L/R` — renderer po nazwie (`glass` + `door_<n>`) daje jej stan szkła i hinge skrzydła, więc
  szyba otwiera się razem z drzwiami. Vany bez tylnych drzwi (67, 68, 23/24/25/26/27/85) mają pasmo na boku jak
  dotąd. Sprawdzone: 004/034/052 przebudowane (1272 / 1392 / 1245 ścian), `modelsheet --doors` — widok z tyłu z
  dwoma szybami, drzwi otwarte niosą szyby, bok bez okna przy tylnym narożniku.

## Tura 211 — atlas aut do upscalingu + detale Medicara z plansz

- **Arkusz atlasu aut** (`tools/atlas_sheet.py`, `dumped/car-atlas/`): `cars_native.png` (83 auta w skali 1:1, bez
  napisów — do upscalingu), `cars_labelled.png` (2× z numerem i nazwą), `car_doors_native.png` (714 klatek otwierania
  drzwi, rząd na auto), `manifest.json` (prostokąty). Źródło: `addons/atlases` (`car_body`, `open`), więc to
  natywne piksele gry.
- **Medicar z plansz** (`vehicle_types`/`build_car.py`): reling dachowy (2 listwy + 3 poprzeczki), biały pas na
  oponach (`wheel`, tylko `style == "medicar"`), chromowe „rogi" zderzaka (`add_simple_bumpers`). Rozmiar modelu
  został 0,548 × 0,533 × 1,523 (rogi wewnątrz płaszczyzny nosa — wystające dały 1,648 i ściskały plan sprite'a),
  2435 → 2723 tri, IoU planu bez zmian (0,991).

## Tura 212 — roślinność: więcej detali w drzewach i krzewach

- `tools/blender/build_tree.py`: `tree_0` (liściaste) — 5 gałęzi zamiast 3, korona z 11 kęp różnych rozmiarów + 8 małych
  kępek na obrzeżu (obrys przestaje być kulą), gęstsze siatki (`rings`/`sides`); `tree_1` (iglaste) — 6 tierów
  z pierścieniem zwisających kępek pod każdym (postrzępiony, stopniowany obrys); `tree_2` (palma) — drugi, krótszy
  pierścień liści w lukach pierwszego, więcej segmentów na liść; krzewy bez zmian konstrukcyjnych.
- Trójkąty: `tree_0` 1599, `tree_1` 2160, `tree_2` 516, `bush_0` 353, `bush_1` 370; rozmiary: `tree_0`
  1,22 × 2,23 × 1,04, `tree_1` 1,08 × 2,38 × 1,08, `tree_2` 1,70 × 2,22 × 1,77 (komórka = 1). Assety skopiowane
  (`reg2_assets`), podgląd `modelsheet` — korony pełniejsze, sylwetki czytają się jako drzewa.
- **Zostaje do roślinności:** przezroczyste liście (karty alpha) — renderer rysuje dziś modele roślin z koloru
  materiału (`SheetOf` zwraca -1 dla `mKind` 4/5); trzeba podać arkusz liścia i próg alfa w shaderze modeli.

## Tura 213 — roślinność: karty liści z alfą (przezroczyste liście)

- `tools/veg_atlas.py` → `assets/atlases/veg.rgba` + `veg.png` (128×128, 2×2 kępy liści, alfa).
- `tools/blender/build_tree.py`: `leaf_card` (czworokąt z UV w kafel atlasu, rysowany z obu stron), `foliage`
  (karty rozłożone złotym kątem po kępie), warstwa UV w każdym modelu; pozostałe ściany z UV `(-1,-1)`.
  `tree_0` 1241 ścian, `tree_1` 1604, `tree_2` 275, `bush_0` 275, `bush_1` 284.
- `port/renderer/models3d_draw.cpp`: trzeci arkusz `veg.rgba` (ładowany: log `sheet …/veg.rgba: 128x128`),
  `SheetOf()` → 2 dla `mKind` 4/5, `uHasTexture = 2` dla roślin → `discard` przy `texel.a < 0.4` również w pasie
  głębi. Zbudowane `reg2`, assety skopiowane; w `tree_0.glb` karty niosą UV ≥ 0 (536 + 408 wierzchołków liści),
  pień i masa korony `-1`.

## Tura 216 — schody na wskazanych kafelkach, skala pedsa, celowanie wieżyczką w TPP, efekty 3D, tył wanów

- **Schody (kafle 65, 95, 197, 213, 451, 745, 746, 747, 748).** `world3d.cpp`: `IsStairTile()` + `kStairTiles` — pasma stopni
  (`uStairs`, 4 stopnie na komórkę wzdłuż osi rampy, `fract(coord*4)` + `smoothstep` z `fwidth`) rysują się **tylko** na
  górnej powierzchni rampy (`MarkStairsRange` z bake, oś 1=x/2=y) i tylko dla kafli z listy; ten sam kafel na płaskim
  nie dostaje efektu. Batch dzielony kluczem `(tekstura, alpha, stairs)`. `REG2_3D_NOSTAIRS` do A/B. Sprawdzone w 3D:
  rampa przy spawnie (159,140 lvl 2, kafel 65) ma widoczne stopnie. Atlas schodów: `dumped/tile-atlas/tiles.png` + generator
  `tools/tile_atlas.py`.
- **Skala pedsa.** Zamiast przewidywanego „cos 45°” brana jest długość ciała z tabeli klatek (leżące klatki malują całą
  postać na ziemi, ~28 px = 0,44 komórki): `PedBodyLength()` w `frame3d.cpp`, `mScale = długość / 0,422` → ~1,04
  (wysokość ~0,44 komórki zamiast 0,354). Kamera: `kCameraDistance` 0,63 → 0,78, `kFocusHeight` 0,37 → 0,46; guard
  0,35–0,55. Sprawdzone w TPP na tle vana/chodnika.
- **Celowanie wieżyczką w TPP.** `PortTwinStick::AimTurret` (twin_stick.cpp) ma gałąź TPP: celuje w kierunek kamery
  (`CameraYaw`) tak jak postać na piechotę — wcześniej `Aim()` wracało w TPP bo `sAimHeld` ustawia tylko piechur, więc
  czołg/straż w 3D nie obracały wieżyczką; strzał idzie z `mOffsetRot` wieżyczki (Weapon.cpp), więc teraz leci w cel.
- **Efekty cząsteczkowe 3D.** `models3d_draw.cpp`: proceduralne tekstury (slot 0 dym, 1 ogień, 2 iskra, 3 woda,
  4 błysk), `AddEffect()` i przebieg po ciałach/płomieniach (dym alpha-blend + ogień/iskry addytywnie, bez zapisu głębi),
  shader sprite'ów: `uSpriteSoft`/`uSpriteTint`. `fire_smoke.cpp` emituje w TPP dym/płomienie/iskry z istniejących
  emiterów (pożary aut, wybuchy `kBlast`, molotow), `frame3d.cpp` podmienia sprite'y cząstek gry: woda z działka
  (klatki 111–123, 132) i wybuchy/płomienie (20–36, 37–40, 56–72, 96, 147–163) na quady efektów. `REG2_3D_NOFX`,
  `REG2_3D_TESTFX` (5 przykładowych quadów przed kamerą).
- **Tył wanów i tekstury aut.** `build_car.py` (`build_onebox`): tył zwężony o 10 % w ostatniej dziesiątce długości,
  dach opada 5,5 % na samym końcu; z tyłu szew drzwi, dwa uchwyty, listwa pasa i szyba (bez wanów z `REAR_DOORS`).
  `UpscaleLanczos`: unsharp 0,40 → 0,60. Przegenerowane wszystkie 83 auta (`build_models.py --only car_`, 251 633 tri),
  assety skopiowane; van 068: 2310 tri, IoU 0,955. Zostaje: jakość boków aut nadal ograniczona przez top-down sprite
  (pas rim + uśredniony panel).

## Tura 217 — woda: poprawna detekcja komórek, cleanup geometrii aut, gładkie boki nadwozi

- **Woda w bake (`world3d_bake.cpp`).** Licznik komórek porównywał pełne słowo `pBlock->mLid` (z flagami flat/rotacja)
  z rozwiązanym numerem kafla, więc jako wodę liczyły się tylko kafle bez żadnej flagi: `waterAt` (i `SetWaterSurfaceZ`
  dla odbić 3D) było złe. Teraz `lidTile = mLid & block_face::tile_idx_mask`, `GetTile(lidTile)` i porównanie z listą
  wodnych kafli: w `wil` **4942** komórki (było 4860), w `bil` **2890** z rozkładem poziomów (`Poziomy` w logu
  `REG2_3D_WATERDBG`). `REG2_3D_WATERDUMP=<plik>` zapisuje `x y poziom szczyt_kolumny` każdej wodnej komórki
  (diagnostyka: gdzie woda jest widoczna z góry, a gdzie zasłonięta budynkami). Ścieżka 2D (`RTexture::mWater` w
  `Resolve` → `uWaterTile` → `SceneWater` w `kSceneFS`) korzysta z tych samych wskaźników `gTextureCache_15D8->GetTexture`
  co `MapRenderer` w `Source/MapRenderer.cpp` (`GetTile(word & tile_idx_mask)`), więc flaga trafia; w testach `wil`/`bil`
  żaden kafel wodny nie pojawił się na ekranie 2D (woda leży na poziomie 0 pod budynkami/drogami — komórki z niczym
  nad sobą to tylko morze na krawędziach mapy), dlatego efekt falowania w top-downie pozostaje do obejrzenia ręcznie na
  widocznym kanale; tryb klasyczny 2D zostaje bez zmian (efekt tylko w nowoczesnym oświetleniu).
- **Geometria aut (`build_car.py`, `add_face`).** Ściana z powtórzonym wierzchołkiem (sekcja zaokrąglona dostaje dwa
  punkty w tym samym miejscu) triangulowała się w trójkąt o zerowym polu — w każdym aucie było 8–20 takich trójkątów.
  `add_face` odrzuca teraz zduplikowane wierzchołki (po współrzędnych) i ściany o zerowym polu (Newell). Wszystkie 83
  auta przegenerowane: **251 011 tri** (było 251 633), `degenerate 0`, `inverted_winding 0` w całym zestawie.
- **Końce nadwozi (`rear_taper` w `build_onebox`).** Wan, wrak, bus i wagony (train) zwężają się teraz na obu końcach
  (nos 11 % w pierwszych 8 % długości, tył 10 % w ostatnich 10 %) — plan nie jest już prostokątem wystającym za
  zaokrąglone narożniki sprite'a.
- **Boki nadwozi (`PlanRimUv` panel average w `models3d_draw.cpp`).** Uśrednienie panelu nad pasem rim brało ±3 texle
  wzdłuż ciała, więc długie pasy okien/pasków busa i wagonu zostawały pionowymi smugami na całej wysokości boku. Teraz
  jądro ma wagę 5 na środku, ±1..3 z wagą 2 i szerokie ±5/10/15/20 z wagą 1 (suma 25) — bok ponad pasem rim to kolor
  nadwozia, a nie kolumna obrazka. (Wcześniej: `REG2_3D_WATERDBG`, `MAG_NEAREST`, unsharp 0,60.)

## Tura 218 — shader wody w top-downie naprawdę działa, czarne szyby, jednolity lakier z uśrednienia sprite'a

- **Woda w top-downie — dwie przyczyny.** (1) `world3d_bake.cpp`: lista wodnych tekstur brała tylko `GetTile(t)` dla
  kafelków z `mSpec == water` w chwili bake'a; kafle wodne są animowane (`TileAnimManager` → `SetTileRemap`), a gra
  przeładowuje kache tekstur kafli (nowe obiekty `STexture`), więc porównanie wskaźników w `RTexture::mWater`
  trafiało tylko w część wodnych kafli. Teraz `CollectWaterTextures()` zbiera wszystkie kafle wodne **i wszystkie
  klatki animacji, których baza jest wodą** (z `gTileAnimPool`), a `RefreshWaterTextures()` odświeża listę co klatkę
  (`TopDownLighting` i pętla 3D); licznik komórek idzie po surowym `IsWaterTile(lidTile)` (`wil`: 4942, `bil`: 2890).
  (2) `gl_renderer.cpp` `kSceneFS`: `SceneWater` zapisywało wynik do `art`, czyli do członu oświetlenia wierzchołków
  `art * light + ambient` — w 2D `light` to tylko lampy (w dzień 0), a `ambient` dodaje się addytywnie, więc wynik
  wody był spłaszczany do białego i na ekranie zostawała surowa tekstura kafla. Teraz `SceneWater` działa na
  próbkowanej teksturze (`t.rgb = SceneWater(t.rgb, ...)`), a normalna `waterN` idzie dalej do słońca i speculara.
  Zmierzone na widocznym kanale (103,10): średnia koloru wody (78,119,88) → (79,110,103), zmienione 1,07 mln pikseli,
  widać ciemniejsze, niebieskawe fale jak w 3D.
- **Czarne szyby.** Dwie przyczyny: materiał `car_glass` brał kolor z `CarSlot` slot 1 = najciemniejszy piksel
  sprite'a, który na zielonym/brązowym aucie jest ciemną farbą (szyby zielone/brązowe) — teraz szyby mają stały
  ciemny odcień szkła (0,045/0,058/0,075). Do tego mapa klas (R=szkło, G=farba) gasiła szkło na ciemnych autach,
  gdzie piksele szyb są podobne do klastra farby — dla ścian z materiałem szkła `cls.g` odbiera szkło tylko przy
  jasnym pikselu (`texLum > 0.18`), a mieszanie szyby w górnych ścianach 0,30 → 0,55.
- **Jednolity lakier.** `AnalyzeCarSpritePaint`: normalizacja wnętrza sprite'a z high-passu (szum + obwódki) na
  low-pass (blur 5×5: szerokie cieniowanie zostaje, piksele znikają, detail 0,78–1,30). W shaderze nowy `uPaint`
  (średni kolor klastra farby z `CarSpritePaintSample`/`mCarColours[0]`) i mieszanie 55 % w płaskie panele tam, gdzie
  mapa klas mówi „farba" — pasy, okna, decale i lampy zostają z pikseli sprite'a, więc auto nadal jest rozpoznawalne
  (sprawdzone na vanie 68 i busie/śmieciarce 21: gładki lakier + czarne szyby).

## Tura 219 — post-pass 3D (DoF, god rays, lens flare), specular map, budka, sterowanie, Android

- **Post-pass 3D (`pass3d.cpp`, `kPostFS`).** Jedna pełnoekranowa próbka sceny z `sFbo` (`sColourTex` + `sDepthTex`)
  rysowana **prosto w docelowy target gry** (`PostProcess` robi `FlushPending`/`BindSceneTarget` i sam renderuje
  trójkąt z `uFlipY=-1`; `Compose` przy `sPostActive` już nic nie kopiuje, tylko przywraca clip rect). Wcześniejsza
  wersja z osobną teksturą `sPostTex` i kopiowaniem w `Compose` wyświetlała czarny ekran (post-pass, który oddawał
  poprawną próbkę w readback, ale przez drugą teksturę w kompozycie nic nie dawał) — dodatkowa kopia była zbędna,
  a przy okazji znika cała jedna zależność FBO↔tekstura. Efekty (wszystkie z `REG2_3D_NOPOST=1` wyłączalne,
  skalowanie `REG2_3D_DOF`, `REG2_3D_GODRAYS`, `REG2_3D_FLARE`, domyślnie 0,45/0,55/0,50):
  - **DoF**: koło nieostrości z liniowej głębi (near 0,05, far 220) wokół odległości ostrości (gracz/celownik),
    10-próbkowy dysk o złotym kącie z wagą po różnicy głębi (krawędź nie rozmazuje tła na pierwszy plan);
  - **god rays**: 12-próbkowy marsz radialny od słońca z maską jasności (> 0,86) i głębi (~1,0), widoczność tylko
    gdy słońce w kadrze i nie zasłonięte (próbka głębi w `uSunUv`);
  - **lens flare**: halo wokół słońca + 5 ghostów odbitych przez środek ekranu (dwa niebieskie, trzy ciepłe).
  Słońce liczone z `EffectiveSun()` w bazie kamery — te same `uRight/uUp/uFwd`, co dysk słońca w `kSkyFS`.
  Pierwsze podejście było zbyt mocne (całe niebo na biało przy słońcu w kadrze) — progi i mnożniki stonowane.
- **Specular mapping.** `SceneSpecularMap(art, base)` w `scene_shader.cpp` (wspólny rdzeń) użyty w `world3d.cpp`
  (0,035), `kSceneFS` top-downu (0,03) i dla modeli (`uSpecStrength`, `models3d_draw.cpp`): jasne i nasycone piksele tekstury dostają mocniejszy specular, ciemne (asfalt, mokra ziemia) prawie żaden —
  blask pod słońcem przestaje być jednolitą plamą na całej powierzchni; efekt jest częścią nowoczesnego
  oświetlenia (klasyczny 2D bez zmian).
- **Budka telefoniczna.** `build_phone.py`: ciemniejsza paleta (frame 0,10/0,26/0,48, stal 0,40/0,42/0,45, ciemne
  0,030/0,036/0,044, etykiety 0,55), cokół (ciemny pas u dołu wszystkich ścian) i poziome rowki poszycia na bokach
  i tyle (2× po 2 pasy). `ReadPhoneLook`: kolor gangu z sprite'a ściemniony (×0,56 + 10 % luminancji) — ściana nie
  jest już świecącym blatem. `models3d_draw.cpp`: nowy uniform `uGrime` (1 dla `mKind==2`) i proceduralny brud w
  shaderze: ziarno małych komórek, pionowe smugi, przyciemnienie przy ziemi i pod daszkiem. `REG2_3D_TESTMODEL=83`
  (indeks `obj_0.glb`) pokazuje budkę przed kamerą (`mKind==2` obsłużone w teście, tak jak auta i pedy).
  Telefon w `wil` jest na (158,5; 138,5); `REG2_3D_PHONEDBG` loguje teraz też pozycję.
- **Sterowanie / kamera.** Gałka prawego drążka obraca kamerą w TPP (`PollMouse` czyta osie RIGHTX/RIGHTY przez
  `port_ActivePad()`, martwa strefa 0,16; w pojeździe kręci `sOrbit`, poza pojazdem `sYaw`/`sPitch`).
  Kamera czołgu: `sInTank` → focus podniesiony o 0,85, dystans ×3,0 i lekkie pochylenie w dół (`kTankPitch -0,20`),
  żeby wieża nie zasłaniała celownika. **Wieżyczka**: obrót w shaderze zanegowany (`local.x = pivot.x + rel.x*tc -
  rel.y*ts`, `local.z = pivot.y + rel.x*ts + rel.y*tc`) — model obracał się w stronę przeciwną do lotu pocisków,
  bo glTF→level odwraca `z` (`base = (x, -z, y)`).
- **Android — podwaliny assetów 3D.** `models3d.cpp`: odczyt przez `SDL_IOFromFile`/`SDL_ReadIO` (`ReadFileBytes`;
  na Androidzie widzi pliki z APK), `ReadGlbIndex` czyta `index.txt` (lista ścieżek `.glb`, jedna na linię) gdy
  katalogu nie da się wylistować, a `SearchAndLoad` na `__ANDROID__` próbuje `LoadAtStartup("assets")` (APK:
  `assets/assets/models`). `tex_rgba.cpp` (`PortMipTexture::Load`) też przez SDL IO. `cmake3d.cmake` generuje
  `models/index.txt` przy kopiowaniu assetów (`CONFIGURE_DEPENDS`); `port/android/app/build.gradle.kts` kopiuje
  `assets/models` i `assets/atlases` do `generated/reg2/assets/assets/...` i pisze tam `index.txt` (`copy3dAssets`,
  `writeModelIndex` w `preBuild`). Desktopowy test ścieżki indeksu: `REG2_3D_MODELINDEX=1` → 92 modele z `index.txt`,
  atlasy przez SDL IO. Niebudowane tutaj na NDK (brak toolchaina) — do sprawdzenia na urządzeniu.
- **Modele referencyjne** (`/mnt/Storage/Downloads/models/`): Mustang 13.04.2021 — nadwozie 573 v / 540 f (przewaga
  quadów, 5 materiałów, flat shading na nadwoziu, modyfikatory MIRROR/SUBSURF/BOOLEAN, osobne elementy: nadkola,
  zderzaki, grill, reflektory, wydech); postać low-poly 1635 v / 1631 f (3254 tri, 1631/1631 ścian smooth, 63-kostny
  rig, oczy jako osobne sfery, brak UV/materiałów). Nasze generatory już idą tą drogą: `build_car.py` daje flat
  shading na twardych częściach (lampy, listwy, zderzaki, koła) i smooth tylko na poszyciu, części są osobnymi
  materiałami (`car_glass`, `car_chrome`, `car_lamp`…), `build_ped.py` gładkie wszystkie ściany z osobną głową/
  oczami. Wnioski: nie zmieniamy algorytmu — referencje potwierdzają obecny podział (hard-surface flat + smooth
  poszycie + osobne materiały na detale).

## Tura 220 — bake niezależny od kamery 2D (dziury w ścianach, tępe kafle schodów), lustrzane szyldy, chmury wolumetryczne, motion blur

- **Dziura w ścianie i podmienione kafle schodów — jedna przyczyna.** `MapRenderer` rysuje ściany tylko z tej strony,
  po której jest 2D-kamera (`if (gTileVerts[0].x > gTileVerts[1].x) return;` itd.): z jednego ujęcia dostaje lewe i
  górne ściany, z przeciwnego prawe i dolne. Bake robił **jeden** przebieg `RenderBlockAt` z kamerą 2D tam, gdzie
  akurat stał gracz w chwili ładowania poziomu — połowa ścian nie trafiała do capture, a repair dokładał je z kaflem
  sąsiada (niewłaściwy kafel na ścianie/rampie) albo pomijał (bo `solidAt` uważał za „masę" każdy blok z lidem,
  także sufit nad chodnikiem) — stąd czarna dziura w ścianie i podmienione kafle rampy/schodów. Teraz `Bake()`
  rysuje każdy blok **dwa razy**: z kamerą ustawioną na `(x-64, y-64)` i `(x+65, y+65)` (chwilowo przestawiane
  `gViewCamera->mCurPos.mX/mY`, przywracane), więc każda ściana, połać rampy i bok są w capture niezależnie od
  pozycji gracza. Koszt: 2× `RenderBlockAt` na blok (bake startu ~ kilkaset ms → ~2×).
- **Duplikaty z dwóch przebiegów — `PortWorld3D::DedupeCapturedFrom(from, minX, maxX, minY, maxY)`**
  (`world3d.cpp`, `world3d_capture.hpp`): lidy i dwustronne panele trafiają do capture dwa razy. Functional:
  - trójkąty koplanarne, nakładające się (SAT 2D po zrzutowaniu na płaszczyznę) i z tą samą teksturą są sklejane;
    gdy mają różne uv (ten sam panel z dwóch stron), zostaje kopia, która czyta się z zewnątrz bloku
    (`CaptureReadability`: v rośnie w dół z wysokością, u rośnie w prawo widza — w tym świecie `right = up x fwd`,
    czyli `(oy, -ox)` od środka footprintu bloku, a dla płytkich kształtów footprint jest z `PartialShapeBounds`);
  - po sklejeniu wszystkie pionowe trójkąty przechodzą `NormalizeVerticalCapture`: v obracane do pionu (v=0 u góry),
    u do czytania z zewnątrz (lustro w obrębie własnego zakresu uv trójkąta, więc częściowe/ukośne kształty
    zachowują swój sub-rect kafla). To odwraca m.in. szyldy, które 2D rysunek podaje do góry nogami/lustrzanie dla
    swojej skośnej projekcji.
  - efekt: **szyld BAR czyta się poprawnie** (był „ЯAB"), liczba trójkątów świata 302477 → **301930**,
    „faces rebuilt from the block data" 70193 → **21548** (capture pokrywa prawie wszystko; mniej zgadywania).
- **Underside (spody nawisów / gzymsów).** Trzy poprawki w `world3d_bake.cpp`: (1) blok z ścianami (a bez lidu) pod
  nawisem to storey ściany, nie powietrze — `belowHasWalls` wyłącza generowanie spodu (wcześniej wisiał w środku
  budynku, a przy ukośnym narożniku kwadrat „wystawał z bryły" jako brązowe skrzydło z kaflem dachu 435);
  (2) kształty diagonalne (0xB4..0xD0) nie dostają spodu w ogóle (nie są kwadratem komórki);
  (3) spód kształtu częściowego (9 shape'ów) jest jego prostokątem (`PartialShapeBounds`), a uv sub-rectem kafla
  lidu (jak lid), nie całej komórki. Spody: 4196 → **2116**. Zdjęcie z wieżowcami (61,178) nie ma już brązowych
  „skrzydeł", widoczne są okna na ścianach ukośnych i dach.
- **Chmury wolumetryczne (sky + cienie na ziemi, wspólny rdzeń).** `scene_shader.cpp` (rdzeń `SCENE_CORE`):
  `SceneCloudNoise`/`SceneCloudDensity`/`SceneCloudShadow` + uniformy `uCloudTime`, `uCloudCover` (upload w
  `PortPass3D::UploadLight`, więc 3D i top-down 2D automatycznie). `SceneSunTerm` mnoży cień słońca przez
  `SceneCloudShadow(world, uSunDir, uCloudTime)`: punkt idzie wzdłuż słońca do płaszczyzny chmury (120 komórek) i
  gęstość tam to cień (Beer–Lambert w przybliżeniu, do −70%). `kSkyFS` (pass3d.cpp): marsz przez warstwę
  120..154 komórki w 6 krokach, gęstość z 4 oktaw (ten sam szum, wiatr `(t*0.55, t*0.18)`, warp czasu), światło
  każdej próbki z dodatkowego próbkowania w stronę słońca (jaśniejsza krawędź od słońca, ciemne trzewia), transmitancja
  zamiast wklejania sprite'a. `uClouds` = `sCurrent.mCloudCover` (weather: clear 0.22, fog 0.60, overcast 0.85,
  rain 1.00) zmienia pokrycie; chmury płyną i zmieniają kształt z czasem. `uEye` w shaderze nieba dla paralaksy.
- **Motion blur (3D post).** `kPostFS` + `PostProcess`: rekonstrukcja świata z głębi (`Lin`, baza kamery: `uEye`,
  `uRight`, `uUp`, `uFwd`, `uTan`), reprojekcja do poprzedniej kamery (`uPrev*`), wektor ruchu na ekran, 8 próbek z
  jitterem (interleaved gradient noise). Długość smu ograniczona do 0.012 ramki (~30 px przy 2560), bo pełny wektor
  przy ścianie 0.8 komórki robił z obrazu szarą maź; `REG2_3D_NOMOTIONBLUR=1`, `REG2_3D_MOTIONBLUR=<x>` (domyślnie 0.65).
  Sprawdzone: statyczna klatka identyczna z wyłączonym, w ruchu krawędzie się rozmywają, kontrast spada.
- **DoF poprawiony.** Poprzedni wzór rozmywał wszystko dalej niż 2× odległość ostrości (auto 2.6 komórki było mleczne).
  Teraz: ostrość trzyma całe otoczenie gracza, rozmycie tylko dla `z - focus` od 6 do 45 komórek (0.60) oraz przy
  samej soczewce (< 0.55×focus); domyślne `uDof` 0.45 → 0.75 (i tak łagodne).
- **Pozostało (znane):** szyld „SAVE DISK" na budynku (159,138 lvl 3, kafel 742, kształt częściowy 0xDC, słowo
  `bottom=0x1ee6`) nadal jest lustrzany w widoku top-down 3D, choć w 2D czyta się poprawnie — capture trzyma go z
  uv `u→+x`, v do góry, więc przyczyna leży w którymś z dwóch koplanarnych rysowań tego bloku (`draw_top` kaflem
  751 i `draw_partial_bottom` kaflem 742 na tej samej płaszczyźnie) — do dokończenia. Geometria aut: loft, błotniki,
  zderzaki, lampy, lusterka są w `build_car.py`; wrażenie „płaskiej" bryły daje głównie projekcja sprite'a na
  zaokrąglone poszycie (pasy/smugi) — temat na osobną turę.

## Tura 221 — audyt geometrii mapy vs 2D (ściany ukośne, dachy), krawężnik zdjęty, cienie 8k + cache, kolory 3D = top-down, szyby i maska lakieru aut, upadanie pedsa

**1. Geometria 3D a to, co rysuje top-down (audyt + dwie przyczyny „zepsutej" bryły).**
- **Kamera bake'a nie może stać na przekątnej bloku.** `DrawDiagonal*Face` (MapRenderer.cpp) rysuje ukośną ścianę
  tylko, gdy kąt bloku względem kamery 2D wypada w jej półpłaszczyźnie (`DrawDiagonalDownLeftFace`:
  `45° < atan2(y,x) < 225°`, `DrawDiagonalUpRightFace`: ta sama półpłaszczyzna, `UpLeft`/`DownRight`: druga).
  Dwa przebiegi capture stały w `(x-64, y-64)` i `(x+65, y+65)`, czyli **dokładnie na granicy** (45° i 225°,
  warunki ostre) — ściany `DIAGONAL_WALL_DOWN_LEFT` (0xBC) i `UP_RIGHT` (0xB8) **nigdy nie trafiały do capture**.
  Skutek widoczny na zrzucie z 56,184: szczytowa kondygnacja narożnika nie miała ukośnej ściany, a z ulicy widać
  było **spód dachu** (brązowa „wielka płyta" przykrywająca piętro) — `draw_lid` rysuje dach zawsze, więc z ulicy
  patrzyło się w jego spód. Teraz kamera stoi w `(x-64, y-32)` i `(x+65, y+32)`: przebieg 1 łapie `UpLeft`/`DownRight`
  i prawe/dolne ściany, przebieg 2 `DownLeft`/`UpRight` i lewe/górne. Ściany ukośne są w capture, budynek 58,184 ma
  pełną kondygnację z oknami (sprawdzone z 4 stron i z góry).
- **Lid nie jest widoczny od dołu.** `world3d.cpp` `kFS`: dokładnie poziomy (`|vNrm.z| > 0.999`), nieprzezroczysty
  (`uAlphaTest < 0.5`) trójkąt jest odrzucany, gdy oko jest po niewłaściwej stronie płaszczyzny (znak normalnej z
  winding: lidy mapy w górę, spody bake'a w dół). Ramps (`n.z ≈ 0.7`) i cut-outy (wisząca lampa, markiza, kable)
  zostają dwustronne. To zabezpieczenie na każdy dach widziany z poziomu ulicy.
- **Wgłębienie jezdni usunięte.** `world3d_bake.cpp`: drop krawężnika domyślnie 0 (`REG2_3D_KERB=1` przywraca
  stare 0.03 do porównań) — geometria 3D jest dokładnie tam, gdzie mapa ją ma (zero pasków kerbu, zero szczelin
  u stóp ścian i ramp); `SpriteZ()` w frame3d też przestaje schodzić (drop 0).
- Nadal do dokończenia: szyld „SAVE DISK" (159,138 lvl 3) lustrzany w top-down 3D (dwie koplanarne plansze z
  `draw_top` i `draw_partial_bottom`).

**2. Cienie: rozdzielczość, rozmycie od odległości, cache.** `pass3d.cpp`: mapa słońca **4096 → 8192** (desktop;
  Android 4096), near cascade ma własną **4096** (Android 2048) i box **48 → 32 komórki** (1.56 cm/teksel, crossfade
  do mapy dalekiej 25.6..30.7). `scene_shader.cpp` `ShadowTaps`: w widoku 3D (`uShadowNearTexel > 0`) jądro PCF
  rozszerza się z odległością od oka (`1 + 1.4·clamp((d-6)/50)`), więc dalekie cienie są miękkie i nie „dzwonią";
  top-down ma stałe jądro jak wcześniej. **Cache dalekiej mapy** (jak w top-downie): box wyrównany do siatki
  4 komórek, przerys, gdy box przeskoczy, słońce ruszy się > 0.2 % lub zmieni się extent (oba cascade'y dzielą
  `uLightCentre`, więc near dostaje ten sam box). Pomiar (hidden, offscreen 1024×768, 60.5,150.5): **35.7 → 44.7 fps**
  (bez cieni 67, bez near 55.7) — cache + mniejsza mapa near zwróciły więcej niż zabrał 8192.

**3. Kolory 3D = top-down, chmury.** `SceneFog` startuje 6 komórek od oka i miesza tylko 55 % koloru tła w stronę
nieba (haze zachowuje kolor powierzchni); gęstości pogody: clear 0.0055 → **0.0024**, overcast 0.012 → 0.006,
fog 0.035 → 0.020, rain 0.022 → 0.010. To była główna różnica „3D jest jaśniejsze": top-down nie ma mgły wcale.
Chmury (`kSkyFS`): marsz **10 kroków z jitterem** (koniec z pasami), profil cumulusa (gęsta podstawa 0..0.18,
wysoka część 0.42..1.0 wycieńcza się w kiście), światło z dwóch próbek w stronę słońca (krawędź + trzewia),
srebrna obwódka od strony słońca, wygaszenie w horyzont (smoothstep 0.015..0.10) zamiast twardej wstęgi.

**4. Pojazdy: szyby, maska lakieru, generator.** `models3d_draw.cpp`: twarz materiału `glass` jest **zawsze szkłem**
(ciemny tint 0.045/0.058/0.075 + fresnel) — sprite nie idzie już na szyby, więc „kratka na szybie" (plan auta
wpadał na rząd kratki chłodnicy i włączał tam farbę) zniknęła; twarz `paint` bierze szkło z mapy klas tylko dla
ciemnych pikseli sprite'a (`cls.r > 0.5 && texLum < 0.32`). Lakier z maski: 0.55 → **0.85** (dekoracje i szyby nie
są przykrywane, farba to jeden czysty kolor z szerokim cieniowaniem). `glass` wypadło z `uPlanPaint` (szyby nie
próbkują planu). `tools/blender/build_car.py`: wentyle/ornamenty kładą się na **prawdziwej powierzchni** panelu
(`deck_surface` z `tub_height()`, wcześniej na linii pasa = 10 % nad maską → pudełka wisiały), wysokość detali
zmniejszona (wentyl 0.014 → 0.008, ornament 0.024 → 0.014), przekrój poszycia `arc` 4 → 6 (gładsze krzywe).
Przebudowane **wszystkie 84 auta** (śr. 3370 tri). Nowe narzędzie **`tools/render_model.py`** (Blender headless:
`python3 tools/render_model.py assets/models/cars/car_062.glb --out /tmp/x`) — podgląd bryły z 4 stron bez gry.

**5. NPC: leżenie i upadanie.** `models3d_draw.cpp` VS: lift ciała leżącego 0.13 → **0.052** (realna grubość
modeli: najgłębszy z trzech rigów ma z −0.0535; 0.13 to była szerokość torsu, dlatego postać wisiała ~0.08 komórki
nad ziemią). `uProne` to teraz **kąt** (0 stojąco .. π/2 leżąco): `frame3d.cpp` mierzy czas od przejścia pedsa w
stan „down" (tabela 64 sprite'ów, 0.34 s, kasowana po powrocie do pionu) → ciało przechyla się o własne stopy
zamiast przeskakiwać z pozycji stojącej do leżącej (dotyczy potrącenia, postrzału, wywrotki).

**Pozostało:** SAVE DISK (mirror), więcej kości pedsa (rig ma 22 z 24 slotów shadera), bryły aut (generator nadal
buduje z sylwetki sprite'a — „więcej krzywizn" to osobny przebieg), LOD/optymalizacja near cascade (5.6 ms).

## Tura 222 — shader schodów usunięty, UV ścian z 2D (lustra), atlas klatek gracza, chód z bronią

**1. Shader schodów precz.** Z `port/renderer/world3d.cpp` wycięte: `RawTriangle::mStairs`, uniform `uStairs` i jego
blok w `kFS`, batching po `stairs` (`sByTexture` bez `bool`-a, bez `sBatchStairs`), `MarkStairsRange`, `IsStairTile`,
kolumna `stairs` w `REG2_3D_TRIDUMP`, przełącznik `REG2_3D_NOSTAIRS`. `world3d_capture.hpp` i `world3d_bake.cpp` bez
`MarkStairsRange`. Schody to zwykła geometria z oryginalną teksturą kafla — bez podmiany i bez „schodkowania"
shaderem (użytkownik nie chciał podmiany tekstur, tylko efekt schodkowy, a potem w ogóle wycięcia shadera).

**2. Lustrzane tekstury ścian w 3D — przyczyna i naprawa globalna.** `NormalizeVerticalCapture` (wołana w
`DedupeCapturedFrom`) nadpisywała UV pionowych ścian: v do pionu, u rosnące „czytelnie" w prawo od oka. Ignorowała
przy tym **3 bity wariantu obrotu/lustra** w górnych bitach słowa ściany (`word >> 13` → `k*SideFlags[...]`, dalej
`DrawTileImpl` w `MapRenderer.cpp`: `pRot`, `flip = (flags&8?1:0) ^ (flags&0x10?3:0)`). W 2D słowo 225,63 lvl 3 ma
`0x2cc7` → `kBottomSideFlags[1] = 0xA` → lustro u; 3D to „prostowało". Funkcja usunięta w całości (razem z pętlą po
dedupe w `DedupeCapturedFrom`) — UV ścian idą teraz prosto z 2D. `REG2_3D_TRIDUMP` (226,64 po fixie): tile 199
ma `u ≈ 63.5` przy x=225 i `u ≈ 0.5` przy x=226 (lustro), a sąsiedni 226,64 (nibble 0) `u ≈ 0.5 → 63.5` (bez), czyli
tak jak `draw_bottom` w top-downie.

**3. Atlas klatek postaci gracza (nie `user`!, i w remapie gracza).** `user` (3107 wpisów) to sprite'y HUD (ikony,
strzałki, twarze) — nie gracz. Pieszy/postaci noszą sprite'y typu `ped_3`, w trzech blokach po 158: `civilian_0`
(base 0), **`character_1` (base 158) — gracz**, `cop_2` (base 316). **Klatki bloku nie mają siatek kierunków**: to
animacje — `Char::UpdateAnimState` liczy `newId = baseId + offset + mAnimationFrame`, a kierunek obraca silnik
(`Sprite::mRotation`); `index % 8` to tylko numer klatki w grupie ósemek. **Gracz to remap 25 (`ped_remap_player`)** —
ten sam sprawdzony w grze: `ped_211_..._r25` = klatka `Standing_2` (158 + 53) gracza, a `ReadPedLook` loguje jego
kolory (shirt 0.20 0.20 0.20, skin 0.65 0.44 0.31). Remap 0 to ta sama postać w długich rękawach — pierwsza wersja
arkusza (remap 0) dlatego nie zgadzała się z gołymi ramionami gracza widocznymi w grze. Nowe narzędzie
**`tools/player_atlas.py`** (`--dump <REG2_3D_DUMPATLAS>` = piksele wprost z gry, `--atlases` = strony atlasu,
`--remap`, domyślnie 25) daje `assets/player-atlas/player_native.png` (158 klatek w natywnym rozmiarze),
`player_labelled.png` (×4, indeks + offset w bloku), `player_anims.png` (wiersz = animacja, klatki od lewej) i
`manifest.json`. Animacje z kodu: chód 0..7 (z bronią 37..44), bieg 8..15 (z bronią 45..52), skok 16..24, carjacking
19..31 i wyjście z auta 33..36 (0..18 wspólne z chodem), stanie 53..56 (blokada: 139), palenie 57..64, potrącenie
przód 65..72 / tył 73..80, upadek 81..97 (17 klatek), pchnięcie w miejscu 115..122 / w ruchu 123..130, porażenie
151..155, leżenie 72 / 80 / 156 / 157, zwłoki 155; warianty `mCharState == 0` to 135..140 i 143..148.

**4. Chód z bronią.** `JointAnim` (models3d_draw.cpp) ma gałąź `weapon > 0 && !throwable`: prawa ręka trzyma broń w
przodzie, lewa dochodzi do łoże (dwa-handed: smg/shotgun/rocket/flamethrower), `attack` podnosi do celowania, `recoil`
odbija, chód nie macha ramionami bronią (swing ×0.2), `throwable` (molotov/grenada) ma własną animację wymachu; gracz
dostaje `mSelectedWeapon` z `Ped::GetWeaponFromPed()` (`REG2_3D_GIVEWEAPON` + `REG2_3D_WPNTEST` loguje
`weapon 1 ... anim 1`). W harnessie headless sprite'y pedsów nie są rysowane, więc weryfikacja wyglądu wymaga gry.

**Pozostało:** SAVE DISK (mirror), więcej kości pedsa (rig ma 22 z 24 slotów shadera), bryły aut z pełnych krzywizn,
LOD/optymalizacja near cascade (5.6 ms).

## Tura 223 — plan na jutro: NPC / bohater (model z renderu, warstwy ubrań, synchronizacja kolorów z 2D)

Zapisane na prośbę użytkownika na koniec dnia (2026-12-18). Render-wzorzec: `docs-3d/reference/hero-3d-target.png`
(„GRAND THEFT AUTO 2 — PROTAGONIST / CLAUDE SPEED", 4 widoki + detal głowy, „faithful reconstruction from original
sprites & official render"). Taki model gracza ma być w grze.

**1. Model bohatera (gracz) — co ma być na bryle (z renderu).**
- głowa: krótkie ciemne włosy, mocna szczęka i brew, lekki zarost; skin `#C69E7B`.
- koszulka: **krótki rękaw**, khaki/beż `#D6C7A9` (widoczna na ramionach i pod kamizelką).
- **kamizelka taktyczna** `#1B1C1F` na koszulkę: ładownice na piersi i na brzuchu, szelki na ramionach, na plecach
  pasy skrzyżowane w X, klamry.
- spodnie **cargo** `#2B2D33`, luźne, kieszenie na udach, wpuszczone w buty.
- buty bojowe (ciemne, sznurowane, wysokie), **rękawiczki bez palców** (czarne), **pas** z ładownicami i **kabura**
  na udzie, klamra; w widoku 3/4 — **SMG** w rękach (broń z modelu `tools/blender/build_ped.py` / `models3d_draw`).
- Do decyzji: czy gracz ma być wierny sprite'owi (remap 25: czarny T-shirt, gołe ramiona, bez kamizelki) czy
  „ulepszony" jak na renderze (kamizelka, rękawiczki, pas) — render to wersja bogatsza, sprite'y 2D (16×18 px) nie
  mają tylu detali.

**2. Wiele warstw ubrań (nowe w modelach pedów).**
- Rozdzielić strój na warstwy, które można łączyć i kolorować niezależnie: bielizna/koszulka, koszula, kamizelka /
  kurtka / płaszcz, spodnie (proste / cargo), pas + ładownice + kabura, buty (niskie / bojowe), rękawiczki,
  nakrycia głowy, zarost/włosy.
- Warianty rękawów (krótkie / długie) i „gołe ramiona" jako osobny stan — to jest to, co dziś nie zgadza się
  z 2D (patrz 3).
- Materiały w GLB: dziś 6 slotów palety (`ped_shirt`, `ped_pants`, `ped_skin`, `ped_hair`, `ped_shoes`,
  `ped_sleeve`) — nowe warstwy potrzebują własnych nazw materiałów + reguł koloru (`PedSlot` w
  `models3d_draw.cpp`), bo sprite 2D ma tylko 6 kolorów.

**3. Synchronizacja ubioru i kolorów pedów z modelami 3D — znane błędy do naprawy.**
- `ReadPedLook` (`frame3d.cpp` ~2720) próbkuje kolory z **klatki 0 całego typu `ped`** (`GetSpriteTexture(type, 0,
  paltype, remap)` = blok cywilów `civilian_0`), a nie z bloku, do którego należy rysowany ped (`character_1`
  = 158, `cop_2` = 316). Inny kształt ciała → złe pasy próbkowania (np. „rękaw" z torsu cywila).
  Poprawka: `base = (mTypeSpriteIdx / 158) * 158` i próbka z `base + 0` (albo ze średniej kilku klatek bloku).
- **Gracz (remap 25) ma gołe ramiona** w sprite (remap 25 = `ped_remap_player`, `ped_211_..._r25` w grze;
  szczegóły w turze 222 wyżej). `SamplePedColours` w bandzie `sleeve` odrzuca piksele skóry (`skipSkin`) — dla gracza
  band to sama skóra → rodzina „szmata" to cień/obrys → `sleeve` = kolor koszulki (0.20 0.20 0.20), więc model 3D
  gracza ma **długie rękawy** zamiast gołych ramion. Reguła: jeśli w bandzie rękawa skóra dominuje → `sleeve` = skin
  (i w modelu: warstwa „gołe ramiona").
- Docelowo: **wzorce stroju per look (remap)** — tabelka dla 53 remapów (co to za strój, gdzie kamizelka/pas/buty),
  a próbkowanie z 2D tylko jako fallback kolorów; dzięki temu 2D i 3D zawsze się zgadzają (te same kolory co
  sprite, te same warstwy).
- Testy: `REG2_3D_PEDDBG` + log `[render3d] ped look: ...` (6 kolorów), `REG2_3D_PEDSYNC` (pozycja/obrót),
  zrzuty TPP (zbliżenie na gracza) + top-down, podgląd bryły w Blenderze (`tools/render_model.py`).

**Przydatne:** natywny zrzut atlasów z gry leży w `/tmp/gta2-atlas` (220 MB, `atlas_ped.*` ma wszystkie remapy
w natywnych pikselach; regeneruje się `REG2_3D_DUMPATLAS=<dir>`); `tools/player_atlas.py` eksportuje 158 klatek
gracza w remapie 25 (skala/pozy = `assets/player-atlas/`).

## Tura 223 — bohater z renderu, warstwy ubrań peda, synchronizacja ubioru i kolorów z 2D

**1. Model bohatera (peds/ped_158.glb) wg `docs-3d/reference/hero-3d-target.png`.** `tools/blender/build_ped.py`:
- **kamizelka taktyczna** (`ped_vest`): skorupa na koszulce od pasa do linii ramion (oba końce wchodzą w koszulkę),
  **szelki** (`ped_vest_strap`, spłaszczone rury przez ramię przód→plecy), **ładownice** (`ped_vest_pouch`: 3 na
  brzuchu + 2 na piersi), **taśma na plecach** (3 poziome pasy — „webbing").
- **rękawice bez palców** (`ped_gloves`): pas na nadgarstku i dłoni, palce gołe.
- **pas służbowy** (`ped_belt`, wcześniej materiał HAIR — brązowy od włosów!): ładownice (`ped_pouch`) przód i boki,
  **kabura** (`ped_holster`) na zewnątrz prawego uda + pasek do pasa.
- **kieszenie cargo** (`ped_pants_pocket`): na zewnątrz każdego uda, przesunięte do przodu, żeby nie kolidowały z kaburą.
- **buty bojowe** (`ped_shoes_boot`): cholewka do łydki (spodnie „wpuszczone") + cięższa góra; obok **niskie buty**
  (`ped_shoes_low`) — wybiera outfit.
- **rękawy**: `ped_sleeve_long` (cała ręka + mankiet) i `ped_sleeve_short` (rama + pół ramienia + mankiet nad łokciem)
  oraz **goła ręka** (`ped_skin_arm`, zawsze pod spodem: sphere barku + udo/przedramię/garść) — wcześniej ręka istniała
  tylko jako rękaw, więc „goły" look nie miał czym jej pokazać.
- modele 000/158/316 przebudowane (7964 tri, było 6348). Podgląd: `tools/render_model.py` (naprawione: pomija
  `Icosphere`, którą importer glTF tworzy jako shape kości — wcześniej liczyła się do boundsów i model peda był
  kadrowany jak 2-metrowy).

**2. Warstwy ubrań w rendererze.** `models3d_draw.hpp`: `Instance::mOutfit` (bitmask `PedOutfitBits`: short/bare
sleeves, vest, gloves, duty belt, boots, cargo, authored colours) + **8 slotów koloru** (shirt, pants, skin, hair,
shoes, sleeve, **vest**, **gear**). `models3d_draw.cpp`: `PedSlot` (8 slotów; `ped_sleeve_short`→sleeve,
`ped_skin_arm`→skin, `ped_shoes_boot`→shoes, `ped_belt/pouch/holster/gloves`→gear), `PedWears(instance, name)` —
renderer rysuje tylko warstwy, które outfit nosi (bez outfit-u = dotychczasowy look: długi rękaw + niskie buty),
mute/lift koloru omijane dla `kPedAuthoredColours`, ścieżka `ped_vest`/gear w `switch`.

**3. Synchronizacja z 2D.** `port/src/ped_looks.hpp` (nowy plik): `PortPedLooks::Of(blockBase, remap)` — strój dla
(blok ciała, look): policja (0..3, korpus 316) = pas służbowy + buty, armia (4) = buty, cywil „short sleeve"/„tshirt" 20/21
= krótki rękaw, **gracz (158, 25)** = pełny zestaw + **paleta z renderu** (`kPlayerColours`: shirt #D6C7A9, pants
#2B2D33, skin #C69E7B, vest #1B1C1F, reszta ciemna). `frame3d.cpp`:
- `PedSpriteBlockBase(idx)` — blok ciała z indeksu sprite'a (0/158/316, jak `Char::UpdateAnimState`); `ReadPedLook`
  liczy klucz z blokiem (`type<<20 ^ block<<10 ^ palette<<6 ^ remap+1`) i próbkuje **klatkę 0 własnego bloku**, nie
  sprite 0 typu (każdy policjant brał dotąd kolory z bloku cywilów, a każdy blok ma własną paletę remapu).
- `SamplePedColours` daje 8 slotów (vest = shirt×0.45, gear = shoes) i wykrywa **gołe ramiona** (`BandSkinShare` ≥ 0.5
  w pasie rękawa → kolor rękawa = skóra + bit `kPedBareArms`); gracz (look 25) dostaje paletę renderu zamiast
  próbki (sprite 16×18 px nie ma kamizelki/rękawiczek/pasa, a T-shirt gracza jest w sprite czarny).
- log `[render3d] ped look: block … remap … <nazwa>, scale, n/6 colours, outfit 0x…, tex, shirt… vest… gear…`.
- `REG2_3D_TESTPED` bierze strój/paletę z tabeli looku, blok z modelu (`ped_000`/`ped_158`/`ped_316`).

**Sprawdzone w grze:** gracz (TPP, gra w tle): kamizelka + szelki + khaki short-sleeve + rękawiczki + pas/kabura +
cargo + buty (log `block 158 remap 25 player, outfit 0x8000007d`); outfit 0 (render z Blendera): długie rękawy + niskie
buty + kołnierz + plisa. Ograniczenie: harness hidden nie rysuje NPC-ów, więc inne looki (policja itd.) są do
sprawdzenia w grze.

**Pozostało:** szorty (look 15/20/26 — nie ma jeszcze warstwy `ped_pants_short` + gołych łydek), kamizelka/kurtka
różnych looków (fireman, medic…), drugi przebieg kolorów próbkujących 2D (bandy czytają czasem spodnie jako koszulkę).

## Tura 224 — schemat Beamera, dzielona przednia szyba, szyby dużych pojazdów

**1. Skan: canopy liczony po chromie, nie po jasności.** `tools/spritescan.py` (`_measured_windows`) brał ciąg
ciemnych wierszy z warunkiem `S <= 0.60 * ref`; na jasnym odbiciu (bąbel dachu Beamera, Minxa, Mortona, Maurice'a,
Arachnidy, T-Rexa) ciąg się przerywał i canopy wychodziło za krótkie — **Beamer (5) miał 63..85 (50..67 % długości),
a sprite rysuje 61..105 (48..83 %)**. Teraz ciąg idzie po chromie (`distance > 0.20` od lakieru), a nie po luminancji.
Po poprawce (te same 6 aut): Beamer 61..105, Minx 37..84, Morton 53..101, Maurice 42..97, Arachnid 48..93,
T-Rex 45..90 — wszystkie zgodne z tym, co widać w arcie (kanapa bąbla sięga prawie do tyłu dachu).
`parts.panels` liczy się z tego samego skanu, więc panel dachu/szyby Beamera też się poprawił.

**2. `windscreen_split` — dzielona przednia szyba (41 z 83 aut).** `tools/spritescan.py`: nowa
`_windscreen_split(rows, x0, x1)` — szuka w pasie szyby jaśniejszej kolumny środkowej (słupek; ≥ 0.12) albo
przerwy w masce szkła; wynik w `parts.cabin["windscreen_split"]`, w specu `glass.windscreen_split`.
`tools/cars.py` przenosi to do specu (`glass`), `tools/blender/build_car.py`:
- `add_windscreen_split(points, radius, material=PAINT)` — cienki słupek po krzywej szyby (przed „shared body
  details"), obrysowany dyskretnymi punktami, więc nie „pływa" nad krzywizną dachu;
- `build_threebox`: słupek od podstawy szyby do 80 % jej długości (`ws_glass_end`) — pomijany dla teardrop/bubble
  (tam szkło jest jednym bąblem); `build_onebox`: słupek po `body_top(z)` od `bonnet` do `cab_rake * 0.86`.
Lista: Romero, Wellard, Aniston BD4, G4 Bank Van, Box Car, Box Truck, Bug, Bulwark, Bus, Cop Car, Panto, Fire Truck,
Shark, GT-A1, Garbage Truck, Dementia (Limousine), Stretch/Sports Limousine, Medicar, Benson, Miara, Big Bug, Pickup,
A-Type, Arachnid, Stinger, B-Type, SWAT Van, Michelli Roadster, T-Rex, Train Cab, Trance-Am, Truck Cab SX, Container,
Transporter, U-Jerk Truck, Jagular XK, Furore GT, Hot Dog Dummy 4, Karma Bus.

**3. Szyby dużych pojazdów (`build_onebox`) — mniejsze, w ramie, nie na dach.** Wcześniej szyba przednia była
jednym płótnem od progu do dachu i od krawędzi do krawędzi (bus, van, APC, buggy, train):
- `body_material`: szkło tylko w środku szerokości (`abs(n.x) < 0.30` — lakierowane słupki A i zaokrąglone
  narożniki) i tylko do `cab_rake * 0.86` (pasy lakieru pod dachem nie zostają szkłem);
- **tylna szyba** tą samą regułą (`abs(n.x) < 0.30`, `1 - 0.86 * tail_rake <= t <= 1 - 0.02`) — wcześniej
  `abs(n.x) < 0.45` z `t >= 1 - tail_rake - 0.02` malowało szkłem róg i zawijało szybę na bok (bus);
- pas boczny (`band == glass_band`) tylko na ścianie zwróconej w bok (`abs(n.x) > 0.55`) i z **stacjami na granicach
  pasma okien** (`is_window`: 0.05/0.22/0.82/0.93 dla „cab", 0.06/0.94 dla „full", 0.25/0.75 dla „slit") — krawędź
  szyby jest linią stacji zamiast ragged diagonalu powstałego z przecinania pasma ze skosem kabiny.
Koszt: +43 tri na auto (284 739 tri na 83 autach, średnio 3431).

**Sprawdzone:** podgląd `tools/render_model.py`: Beamer (kanapa na 48..83 %), Romero i inne threebox z latami
słupka, G4 Bank Van i Bus (szyba w ramie + słupek, tylna szyba nie zawija się na bok), van po zmianie pasma.
W grze (harness, `REG2_3D_TESTCAR=5 REG2_3D_TESTSKIN=5`): Beamer z własną teksturą sprite'a na dachu, ciemna
kanapa w miejscu, które rysuje sprite. Pełny przebieg `build_models.py --only build_car` (specy + 83 GLB).

**Wnioski ze schematu Beamera (proporcje 42/30/28 %, wys. 1.40 m, chrom, okrągłe lampy):** sprite jest nadrzędny —
skan daje 48 % maska / 37 % kabina / 16 % tył, a model odwzorowuje sprite (inaczej w TPP tekstura sprite'a nie
usiądzie na dachu). Ze schematu wzięto więc przede wszystkim **kanapę bąbla** (canopy 48..83 %), a nie proporcje;
wysokość zostaje pod limitem pedsa (`passenger_car_height`: 0.28 przy pedsie 0.36 = proporcja 1.40/1.80 z życia).
Do rozważenia osobno: obręcze/reflektory z `carparts` dla „sports".

**Pozostało:** ragged krawędź pasma bocznego w onebox (van/bus) — wynika z przecinania pasma `belt..win_top` z
opadającym dachem kabiny (`band_levels` obcina poziomy do `y_top` stacji); do domknięcia w kolejnej turze.

## Tura 225 — zaokrąglone szyby, ramy drzwi, rozbudowany analizator sprite'ów, tekstury i animacje NPC

**1. Analizator sprite'ów: więcej pomiarów (`tools/spritescan.py`, `tools/carparts.py`).**
- `SpriteParts._split_post` (zastępuje `_windscreen_split`, boole zostaje) — oprócz „jest słupek" liczy **gdzie** i **jak
  szeroki**: `x` (przesunięcie środka słupka w połowach szerokości) i `w` (udział w szerokości karoserii). Dwie drogi:
  dziura w masce szkła (kolumny bez szkła w środkowej ćwiartce) albo jaśniejsza kolumna (próg 55 % między szkłem a
  słupkiem). Spec: `glass.windscreen_post = {present, x, w}`; `build_car.py` bierze z tego promień i przesunięcie
  słupka (`add_windscreen_split`).
- `SpriteParts._glass_band(rows, x0, x1)` — **plan szyby**: `half` (najszerszy punkt szkła jako udział połowy
  szerokości karoserii) oraz `corner_front` / `corner_rear` (jaka część długości pasma to zaokrąglenie narożnika, tj.
  odcinek od końca pasma do miejsca, gdzie szkło osiąga 90 % szerokości). Spec: `glass.windscreen_band` i
  `glass.rear_band`. Mediana `half` = 0.70, `corner_front` 0.08.
- `tools/carparts.py`: lampy dostają `shape` (`round` / `bar` / `rect` z wypełnienia bboxa i proporcji) i `fill`;
  14 z 208 lamp to `round` — dla nich `build_car.add_lamps` stawia kopułę (`lamp_dome`) zamiast konturu pikselowej
  kropki.

**2. Zaokrąglone szyby (`tools/blender/build_car.py`).** `loft()` i `loft_dome()` podają teraz do `material_of`
również **x** ściany (`material_of(z, y, n, band, x)` — 9 lambdas + inline w traktorze), więc szkło da się wycinać po
położeniu, a nie po normalnej. Nowe `glass_round_allow(half, radius, edge, span)` (ćwierć okręgu: przy końcu pasma
szkło jest węższe o `radius`, pełną szerokość ma `radius` w głąb) i `glass_band_params`. `build_threebox`:
`screens_glass(x, z, z0, z1, half_frac, corner_f, corner_r)` — szerokość szyby = zmierzone `half` × połowa
szerokości karoserii, narożniki zaokrąglone o `min(corner·span, 0.22·span, 0.45·half)`; test po x zastępuje
`|n.x| < screen_shoulder` (krawędź idzie po linii pierścienia zamiast schodkować po normalnych); `build_onebox`
analogicznie dla szyby przedniej i tylnej. Efekt: szyby w planie są trapezami o zaokrąglonych narożnikach, jak w
spricie (Romero, Bus, Bank Van — podglądy `render_model.py`).

**3. Drzwi i szyby na nich.** `build_threebox`: poziomy loftu `(belt, belt+sill, roof_rail-rail, roof_rail)` → pasmo
szkła to środkowa banda; szyba w drzwiach przechodzi `panel_window_ok(z, y, z0, z1, y0, y1, margin, radius)` — rama
`margin` na obu końcach drzwi i zaokrąglone narożniki w (z, y). `build_onebox`: te same dwa poziomy ramy
(`band_lo`, `band_hi`), drzwi z ramą, pasmo boczne tylko na ścianie zwróconej w bok i w obrębie poziomów; pasmo okien
kabiny ma stację loftu na końcu skosu (`window_edges` z `cab_rake`, tylna ćwiartka 0.82..0.88 zamiast 0.93).
Szyby są teraz w ramie, z podziałem na drzwi i słupki (zamiast dziury od progu do dachu).

**4. NPC — szkielet.** `tools/peds.py`: nowa kość **Spine2** między Spine a Chest (23 kości); `build_ped.py` dzieli
tors na trzy lofty (Spine / Spine2 / Chest). `models3d_draw.cpp`: limit kości 24 → **32** (`uBones[32]`), `JointAnim`
ma gałąź `Spine2` (połowa skrętu i pochylenia klatki — wcześniej całe plecy gięły się w pasie jak deska).

**5. NPC — tekstury (tkanina).** Nowy uniform `uCloth` w shaderze modeli: w przestrzeni modelu splot (`sin`×`sin`),
ziarno, fałdy (`sin` z modulacją) i przyciemnienie ku ziemi: `albedo *= mix(1, 0.90 * tone * soil, uCloth)` — cała
tkanina ~10 % ciemniejsza od palety sprite'a, żeby biała koszulka nie świeciła w słońcu. `uCloth = 1` dla slotów
tkaniny (shirt, pants, sleeve, vest, gear), 0.55 dla butów, 0 dla skóry/włosów/oczu. Efekt: gracz i testowy ped w
grze mają widoczny splot i fałdy (zrzuty TPP).

**6. NPC — upadanie i pozy leżące (`ProneAnim`).** `Instance::mProneDir` (0 = na twarz, 1 = na plecy) i `mPronePose`
(0 = symetryczny rozrzut, 1 = skręcona poza). `models3d_draw.cpp`: `ProneAnim` — ręce podniesione nad głowę z
łokciami na zewnątrz, nogi rozrzucone, głowa odwrócona (tak rysują sprite'y `+72`, `+80`, `+156`, `+157`), składane
wraz z postępem upadku; shader: `lift = 0.052 * abs(sn)` i kąt `uProne` ze znakiem kierunku (wcześniej zawsze w
przód i tylko na twarz). `frame3d.cpp`: kierunek i poza z **własnego sprite'a** pedsa (`mTypeSpriteIdx - blok`: 72 =
na plecach, 80 = na twarzy, 156 = na twarzy skręcony, 157 = na plecach skręcony), a gdy gra jest jeszcze w klatkach
upadku — z `mAnimationState` (`Knocked_Down_Hit_Front_15` → w tył, `Hit_Behind_16` → w przód); postęp upadku z klatek
gry (knock-down 8 klatek, fall 17), zamiast portowego timera 0.34 s.
**Test:** `REG2_3D_TESTPRONE=<fall>[,<0|1 back>[,<0|1 twist>]]` w harnessie — zrzuty: na twarz / na plecach /
skręcona poza zgodne ze sprite'ami.

**7. NPC — animacje.** `JointAnim`: dłuższy zamach ramion w biegu (`armSwing × (1+0.40·run)`), pistolet **opuszczony**
w marszu (`carry = 0.16+0.10·amp`, podnosi się dopiero przy `attack`; wcześniej cały czas trzymał broń na wysokości
piersi), przedramię mniej zgięte z bronią w dół, odrzut podnosi klatkę mocniej przy broni dwuręcznej. Test w grze:
`REG2_3D_TESTWALK=1.2 REG2_3D_TESTWEAPON=2 REG2_3D_TESTATTACK=1` (poza „wycelowana").

**Pozostało:** pasmo boczne okien w busach/vanach nadal potrafi mieć postrzępioną górną krawędź przy skosie kabiny
(loft ma za mało stacji wzdłuż skosu); wiersze `Spine2` w `JumpAnim` brak (identyczność); NPC-owe ubrania bez
dodatkowych warstw.

## Tura 226 — dym papierosowy w 3D i poza palenia

**1. Dym zamiast „szarych kresek w kosmos".** `ParticleManager::SpawnCigaretteSmokePuff` (stany 9 i 10 `Particle_4C`)
chodzi po dwóch mikro-sprite'ach `code_obj2`: `mDef112BaseSpriteIdx + 3` (wisp przy ręce) i `+ 17` (2×3 px kłębek,
który rośnie o `kFpPoint04` na tick, ~2,5 komórki przez życie). W top-down ten wzrost idzie po z, czego obraz 2D nie
pokazuje (sprite stoi w miejscu palacza), więc w 3D ta sama zmienna robiła **słup z twardych kwadracików lecący
w niebo**. `frame3d.cpp`: te dwa frame'y są rysowane jako miękkie kłęby (`AddEffect` slot 0 = proceduralny dym,
blend alpha), z **wysokością przybitą do ręki**: dla każdego sprite'a pamiętana jest wysokość startowa
(`CigPuff` 64 sloty, ważność 150 ms — `SpriteZ` rośnie tylko w górę, więc wystarczy `min`), a od niej lift
0,30 → 0,62 komórki i zanik alfa 0,40 → 0,09. Efekt: kłąb wychodzi z ręki, unosi się na wysokość głowy i gaśnie.

**2. Poza palenia (animacja).** `Char_B4_state::Smoking_35` to ramki 53+4..7 (8 klatek: ręka w górę, zaciągnięcie
w klatce 5 — tam gra spawnuje dym, ręka w dół). `frame3d.cpp` liczy `smoke` 0..1 z `mAnimationFrame` i podaje do
`AddPed(..., outfit, smoke)`; `models3d_draw.cpp`: `Instance::mSmoke`, argument w `BuildBones`/`JointAnim` —
prawa ręka idzie do ust (UpperArm roll +0,44, ForeArm X 2,05, nadgarstek 0,30) i głowa się lekko pochyla
(−0,12) na czas zaciągnięcia; lewa ręka i cała reszta idą dotychczasowym cyklem. Bez broni i bez ciosu — z bronią
w ręku postać nie pali.

**Test:** `REG2_3D_TESTSMOKE=1` — gracz odpala papierosa w pętli (stan wymuszany przy rysowaniu, zamiast czekać na
losowanie `gRng.get_int(600) < 4`). Zrzuty TPP: ręka uniesiona do ust + miękki dym nad głową, bez słupa w niebie.

## Tura 227 — szyby vanów i busów, okna Buga, detale zderzaka, chód z klatek gry, skóra

**1. Szyby dużych pojazdów (`build_onebox`).** Okna boczne to teraz **pasma z własnymi granicami** (`panes_t`):
`full` = rząd okien ze słupkami (bus 5, reszta 4) — wcześniej jedna długa szyba, bo słupki z `is_window` wypadały
między stacjami loftu; `slit` = jedno okno APC; `cab` = okno drzwi kabiny + tylna ćwiartka (0.82..0.88), a okno kabiny
zaczyna się **po skosie** (`max(0.05, bonnet+0.02, cab_rake)`), bo szkło na skosie szło za podnoszącą się krawędzią
dachu i wychodziło postrzępione (to była „podarta" szyba vana). Pasmo okien ma **trzy rzędy** w pionie (poziomy loftu
`band_lo, band_m1, band_m2, band_hi`) — dopiero wtedy narożniki da się zaokrąglić (`panel_window_ok`); rama większa:
góra 26 %, dół 16 % pasma (okno mniejsze w pionie), a każda szyba ma ramę w z i margines od słupków → mniejsze w
poziomie. Stacje loftu wstawiane na granicach każdej szyby (`t0, t0+m, t1−m, t1`) → proste krawędzie. Szyby przednia i
tylna: szkło od 6 % do 80 % skosu (pasy lakieru też przy podszybiu), szerokość **0,90 × zmierzone `half`**; słupek
dzielonej szyby idzie po nowym paśmie (`ws_t0..ws_t1`).

**2. Bug / Big Bug (`build_beetle`).** Szyba drzwi jest **tylko w kabinie** (`z_wf ≤ z ≤ z_rb`) — wcześniej biegła
do przodu przed szybę przednią po błotniku i czytała się jako dodatkowe okno między drzwiami a szybą. Szyby (przednia
i tylna) wycinane z **zmierzonego planu** (`glass_band` + `glass_round_allow`) zamiast testu po normalnej — zaokrąglone
narożniki, węższe o 8 %.

**3. Detale przedniego zderzaka (`add_front_bumper_details`, tura 227).** Listwa gumowa (ciemny pas przez środek
belki), **ochraniacze** (dwa chromowane „overridery" na belce — tylko osobowe auta z chromowanym zderzakiem; vany,
ciężarówki, czołg, APC bez), **kierunkowskazy** przy końcach belki. Wszystko w obrysie belki (nie rośnie bounding box,
bo to na niego rzutowany jest sprite). Poprawka przy okazji: kopuła okrągłej lampy (`round_lamp`, tura 225)
wystawała 0,02 poza czub auta i rozpychała bounds — teraz stoi w czubie.

**4. Chód z klatek gry (`frame3d.cpp`).** Faza nóg szła z przebytej odległości (`PedGait`, 7,5 rad/komórkę) — na
wolnym chodzie nie zgadzała się z animacją sprite'a (6 klatek co 3 ticki w `Char::UpdateAnimState`, w stanie
specjalnym 8) i model „jechał na szynach". Teraz dla `Walking_0`/`Running_1` faza = `mAnimationFrame / frames · 2π`
(+0,9 przy biegu), a amplituda (`swing`) nadal z prędkości (min 0,30 w marszu) — nogi idą w rytm sprite'a.
**Sprawdzone:** `REG2_3D_GAITDBG` w marszu: `phase 0.90 swing 0.52`.

**5. Skóra (`models3d_draw.cpp`).** Ten sam uniform `uCloth` poniżej 0,6 to gałąź skóry: drobne ziarno porów, fałdy
(`sin` z modulacją) i lekkie ciepłe przesunięcie; slot `skin` dostaje `uCloth = 0.40`.

**6. Podgląd „sam lakier" (`REG2_3D_NOPLANTEX=1`).** Model bez rzutowanego sprite'a (tylko lakier z palety) czyta się
jak jednokolorowa zabawka: brak pasów, logo, cieniowania i detali z artu (na Bank Vanie widać tylko czerwoną bryłę z
ciemnymi szybami). Rzutowanie sprite'a zostaje; geometria (ramy okien, zderzak, lampy) jest pod spodem w obu trybach.

**Regeneracja:** wszystkie 83 auta (`build_models.py --only build_car`): 309 993 tri, średnio 3735, max 5166
(car_018) — wzrost z 284 739 / 3431 / 4874 po dodaniu rzędów ramy okien i detali zderzaka.

## Tura 228 — szyby raz jeszcze: słupek A na Bug-u, szyby pociągów, brakujące szyby z fałszywego pomiaru

**1. Bug / Big Bug — szyba drzwi nie dochodzi do szyby przedniej.** Szyba drzwi była już tylko w kabinie, ale
zaczynała się na `z_wf` — czyli dokładnie tam, gdzie kończy się szyba przednia; na bąblu Beetle'a obie stykały się na
narożniku kopuły i czytały jak jedno okno owinięte wokół słupka A („dodatkowe szyby między drzwiami a szybą przednią").
Teraz szyba drzwi ma własne słupki: `z0 = max(span.z0, z_wf + pillar)`, `z1 = min(span.z1, z_rb − pillar/2)` z
`pillar = max(0.014, 0.055·length)` — między szybą przednią a oknem drzwi jest pas lakieru.

**2. To samo w trójbryłowych (kupe, limuzyny).** Długie drzwi sięgały do przodu kabiny, a szyba drzwi (pasmo
`side_glass_band`) nie była ograniczona do strefy okien bocznych: `z0 = max(span.z0, roof_front + flank_pillar)`,
`z1 = min(span.z1, (rear_window_base|roof_back) − flank_pillar)` (strefa, w której `side_window_ok` trzyma zwykłe
szyby boczne).

**3. Ciężarówki (`build_cabbox`).** Szyba drzwi szła przez cały span drzwi, także przed tylną krawędź szyby przedniej —
teraz `z0 ≥ screen_end + 0.05·cab_region`, `z1 ≤ cab_end − 0.02·cab_region`, plus margines 14 % na oba końce.

**4. Wagony bez okien.** `build_onebox` nadpisywał `window = "none"` dla `boxcar`/`flatbed` profilem rodzaju
(`train: window "full"`) — Box Car, Train, Train Cab i Train FB miały pasmo szyb na całej długości pudła. Teraz
`none` jest ustawiane **po** scaleniu profilu.

**5. Szyby, które zginęły przez „zmierzony" plan.** `_glass_band` liczył „szerokość" także dla pasm **syntetycznych**
(z tabeli gry, `*_measured = False`) — dla Taxi Xpress wyszło `half = 0.097`, czyli szyba przednia szeroka na 10 %
połowy karoserii: model nie miał szyby wcale (także 14 innych aut: Stretch Limousine, Tanker, Truck Cab, Land Roamer,
Hot Dog Dummy 3, SWAT Van, Tank, Train, Transporter, Wrecki). Teraz `_glass_band` zwraca 0 dla pasm syntetycznych i
dla pasm z mniej niż 30 % szkła — budowniczy wraca do reguły po normalnej (`|n.x|`), a Taxi Xpress ma znów szybę.

**Sprawdzenie wszystkich 83 modeli** (skrypt w Blenderze: szyby „górne" vs „boczne" w osi auta): po zmianach 21 aut z
boczną szybą sięgającą w pasmo szyby przedniej — 6 to kabriolety/kanapy (`canopy=True`: Beamer, Minx, Morton,
Maurice, Arachnid, T-Rex) oraz 2 pociągi i Medicar z fałszywym klastrem pasma w skrypcie; pozostałe mieszczą się w
0.01–0.03 i to narożnikowe ścianki samej szyby przedniej (zaokrąglony plan, `|n.x| > 0.72`), nie osobne okna.

**Regeneracja:** wszystkie 83 auta: 307 321 tri, średnio 3703, max 5166 (car_018).

## Tura 229 — pomiar wydajności (FPS) i optymalizacje: odbicie wody, rysowanie 2D pod widokiem 3D

Polecenie: „uruchom grę testowo, poruszaj się postacią, sprawdź wydajność — chcę zwiększyć ilość FPS i płynność,
sprawdź co najwięcej obniża wydajność" plus dalsze poprawy modeli.

**1. Pomiar: `REG2_3D_PROF=1` i `GTA2GL_STATS`.** Dwa nowe (i jeden istniejący) liczniki, bo „co zjada klatkę" trzeba
było zmierzyć, a nie zgadnąć:

- `port/src/frame3d.cpp` — `REG2_3D_PROF=1` drukuje co 120 klatek `[prof] period X present Y | passes ...`:
  czas całej klatki, cały `PresentTpp` i osobno każdy jego pass (cień daleki, cień bliski, lampy, odbicie, świat,
  modele, post, compose). Zegar to `SDL_GetTicksNS()` wokół wywołań passów (koszt samych draw calli, a na sterowniku
  immediate także rasteru).
- `port/src/frame_loop.cpp` — `[prof-loop] frame X ms = swap/wait + game draw + logic`: ile z klatki to wymiana
  bufora z oczekiwaniem, ile rysowanie gry (2D + 3D + HUD), ile krok logiki.
- `GTA2GL_STATS=<n>` (już był) — „gpu wait": czas, w którym CPU czeka na GPU (`glClientWaitSync` w `ThrottleFrames`).
- `ApiCommand`: nowe polecenie `env <nazwa> [<wartość>]` — przełącznik 3D ustawiony/skasowany w trakcie biegu gry,
  żeby porównanie A/B („z odbiciem" / „bez odbicia") szło w jednym procesie, bez restartów. `state` dosraje `fps=`
  (licznik z `PortFrameLoop::Fps()`).

**2. Podział klatki w widoku TPP (2560×1440, MSAA 4×, vsync wyłączony, RX 9070 XT, początek mapy wil):**

| pozycja | przed | po |
|---|---|---|
| FPS (bez flag pomiarowych) | 461–490 | **698** |
| FPS (z `REG2_3D_PROF`) | 461 | 589 |

Klatka 2,28 ms → 1,43 ms. Rozkład przed: `Game::Draw` 1,00 ms (z czego `PresentTpp` 0,90) + `Vid_FlipBuffers`
1,30 ms (gpu wait 1,03) — czyli **ponad połowa klatki to drugi pass sceny (odbicie wody) i wymiana bufora**, a nie
„rysowanie mapy". Zmierzone koszty A/B (`env`): wyłączenie odbicia wody +28 % FPS, cień bliski (kaskada 48 komórek)
+12 %, modele +5 %, zachowanie obrazu 2D pod widokiem 3D +10 %, post/cienie/lampy ≈ szum.

**3. Odbicie wody — trzy zmiany (największy zysk).**
- `PortWorld3D::WaterInView()` (`world3d.cpp`, dane: `world3d_capture.hpp` `SetWaterBits`, wypełniane w piecu
  `world3d_bake.cpp`): odbicie jest rysowane tylko, gdy w widoku jest **woda**. To nie mogło iść przez batch ekranu —
  batch to jeden VBO na teksturę, więc jego pudełko obejmuje całą mapę i frustum nigdy go nie oddali; zamiast tego
  piec składa siatkę bloków 4×4 komórki z wodą (64×64 bitów), a klatka testuje pudełka tych bloków tak samo
  zachowawczo jak kucie batchy (oddala dopiero, gdy wszystkie 8 wierzchołków jest za jedną płaszczyzną).
- `REG2_3D_REFLECTREACH` (domyślnie 60 komórek): odbicie rysuje tylko batche bliższe niż 60 komórek (bez cut-outów) —
  to lustro i tak jest w falowane i rozmyte, a daleka połowa miasta w nim nie gra. Pass odbicia 0,36 → 0,17 ms.
- Cel lustra w **połowie rozdzielczości** (`pass3d.cpp`: `ReflectionWidth/Height`): woda próbkuje je przez fale i blur
  z trzech tekseli, więc rozdzielczość nigdy nie wyjdzie; FPS 502 → 589.

**4. Rysowanie 2D pod widokiem 3D.** Gra najpierw rysuje całą klatkę top-down (kafle + sprite'y + efekty 2D), a
`PresentTpp` (`Hud::DrawGui`) zamalowuje ją w całości (compose z blendingiem wyłączonym). `PortFrame3D::SkipsWorld2D()`
(`frame3d.cpp`) → `MapRenderer::Draw` pomija rysowanie kafli w TPP (`REG2_3D_DRAW2D=1` przywraca, `Capturing()`
wyłącza pomijanie w trakcie pieca). Sprite'y nadal chodzą po siatce, bo z nich powstają modele. Zysk ~10 % FPS.

**5. Modele — jednobryłowce (vany, busy, śmieciarki, pociągi).** `tools/blender/build_car.py`:
- **Szyba przednia nie na całą szerokość.** Pomiar pasma szyby (`_glass_band`) dla vana/busa jest zerowy (z góry szyba
  prawie nie jest widoczna, pasmo z tabeli gry jest syntetyczne) — reguła „do końca ściany" dawała jeden szklany
  arkusz od flanki do flanki z kwadratowymi rogami. Teraz, gdy pomiaru nie ma, szyba dostaje słupek z każdej strony
  (`ws_half_frac = 0.82`) i zaokrąglone rogi (`corner_front 0.28`, `corner_rear 0.22`), a sama szyba nie leci po całym
  skosie (0,10–0,74 skosu zamiast 0,06–0,80).
- **Okna boczne a drzwi.** Panele okien były liczone od długości auta (5 okien na busie) i wchodziły w drzwi; drzwi
  mają własne szyby, więc ich span zabierał połowę panela i zostawały nierówne skrawki (bus: 5 „łat" różnej
  wielkości). Teraz `gaps_between_doors` wycina z każdej flanki otwory drzwi tej strony, a `split_windows` dzieli
  resztę na okna nie szersze niż 0,176 długości ze słupkiem między nimi; `window_span/is_window` są stronozależne.
  Van: jego „okno kabiny" to teraz po prostu span drzwi (wcześniej 1 % przesunięcia dawał pionową drzazgę szkła przy
  drzwiach), a okno tylnej ćwiartki ma szerokość 10 % (6 % znikało w ramce i zaokrągleniu).
- **Ramy i promień narożnika skalują się z panelem** (`pane_frame`): stały margines zjadał większość krótkiego okna
  busa, a promień 55 % wysokości pasma odcinał górny i dolny rząd ścian — okno wychodziło w trzech nierównych
  kawałkach. Stacje loftu dostają linie na krawędzi ramki **i** na początku promienia narożnika, więc obrys okna jest
  linią siatki, a nie przypadkową granicą ściany.
- **Skok (`JumpAnim`).** `Spine2` dostaje połowę zgięcia `Spine` (`-0,06·rise`) — jak w chodzie, zamiast zgięcia
  podwójnego w pasie (wpis `t225-jump-spine2`).

**Regeneracja:** wszystkie 92 modele: 341 355 tri (auta 310 205, śr. 3737, max 5306 `car_011`); w grze
`[models3d] 92 models, 341355 triangles, 0 failed`.

**Pomiary po zmianach** (ten sam punkt, 84.5/243.4 i 159.5/139.5, TPP): 693–942 FPS w ruchu, 2D top-down 1368 FPS.
Uwaga: przy vsync włączonym (domyślne `port_vsync=1`) gra stoi na odświeżaniu monitora — zysk jest w zapasie i w
płynności przy cięższych scenach (noc, lampy, dużo aut).

## Tura 230 — chód zależny od prędkości, płynne przejście w bieg, więcej kości u NPC (27)

Polecenie: „popraw animacje chodzenia, tak żeby była zależna od prędkości i płynnie przechodziła w bieg, dodaj więcej
kości do npc".

**1. Ile te postacie naprawdę się ruszają (pomiar, `REG2_3D_GAITDBG=1`).** Log dostał prędkość (`speed`, komórki/s) i
udział biegu. Rozkład z ulicy: **0,47** (wolny chód, 1425 próbek), **0,94** (chód, 278) i **1,89** (bieg, 57) — czyli
dokładnie 1, 2 i 4 sześćdziesiąte czwarte komórki na tick logiki (30 Hz), bo tak liczy pozycję gra. Wcześniejszy
próg „biegu" (0,45–0,95 z `amp` liczonego z prędkości 0,25–1,6) trafiał więc w środek chodu: postać przy 0,94 miała
już połowę pozy biegu, a przy 1,89 była „pełnym biegiem" tylko dlatego, że `amp` się wysycał.

**2. Gait z prędkości, nie z klatek sprite'a (`frame3d.cpp`, `PedGait`).** Poprzednio fazę brały klatki animacji
sprite'a (6 klatek co 3 ticki w chodzie, 8 co 2 w biegu) — krok był zsynchronizowany ze sprite'em, ale **cadence
była stała** niezależnie od tego, jak szybko postać faktycznie idzie, więc przy wolniejszym ruchu stopy ślizgały się
po drodze. Teraz:
- prędkość z przebytego dystansu, wygładzona (`Clamp01(dt·10)` — na 1000 fps i kwantyzacji 1/64 komórki surowa
  prędkość skacze 0 ↔ 1),
- `swing` (długość kroku): 0 przy 0,10 komórki/s → 1 przy 0,94,
- `run`: smoothstep 0,94 → 1,80 (przy 1,89 pełny bieg),
- **faza z przebytej drogi**: `phase += dystans / krok · 2π`, krok = 0,30 + (0,56−0,30)·`swing` + (1,00−0,56)·`run`
  komórki na cykl. 0,56 to chód 0,94 kom./s przy 1,67 cyklu/s (6 klatek co 3 ticki), 1,00 to bieg 1,89 przy
  1,89 cyklu/s (8 klatek co 2 ticki) — stopy pokrywają drogę, po której są rysowane.
- Postać stojąca w stanie `Walking_0` (ściana, obrót w miejscu) zostaje stojąca: `swing` = 0.

**3. Płynne przejście w bieg (`models3d_draw.cpp`).** `JointAnim` dostał `run` jako **osobny** parametr (wcześniej
wyliczany z `amp` z twardym progiem 0,45 i linią) i oba są zaciskane; `Instance::mWalkRun` + ostatni argument
`AddPed(..., walkRun)`. Poza jest interpolowana: zamach 0,56 + 0,16·`run`, kolana +0,30·`run`, ramiona 0,40·(1+0,4·`run`),
łokieć w biegu podniesiony (+0,55·`run`), a pochylenie torsu rozłożone na `Pelvis`/`Spine`/`Spine2`/`Spine3`/`Chest`
(sumy bez zmian: 0,09·`amp` + 0,45·`run` = ~19° w biegu).

**4. Więcej kości: 23 → 27 (`tools/peds.py`, `tools/blender/build_ped.py`).** Rest-pozycja wszystkich starych kości
bez zmian (przesunięte offsety sumują się do tych samych współrzędnych, więc geometria stoi tam, gdzie stała):
- **`Spine3`** między `Spine2` a `Chest`: tors dzielony na cztery lofty (górna część starego `Spine2` na `Spine3`);
  `Spine3` bierze 1/3 skrętu/podparcia torsu — w `JointAnim`, `JumpAnim` i `ProneAnim`,
- **`Hip.L` / `Hip.R`** między `Pelvis` a `Thigh`: górny pierścień uda na `Hip`; w chodzie zamach nogi dzielony
  0,70 `Hip` / 0,30 `Thigh` (+ odchylenie nogi w `run`), w skoku i leżeniu też,
- **`Neck2`** nad `Neck`: górny pierścień szyi; 2/3 pochylenia szyi na `Neck`, 1/3 na `Neck2`.
Shader bierze `uBones[32]`, więc 27 mieści się z zapasem; GLB ma 27 jointów (`skins[0].joints`), peds: 8112 tri
(+92 na pierścienie).

**5. Sprawdzenie.** Gra: `[models3d] 92 models, 341631 triangles, 0 failed`; log gait: 0,47 → `swing 0.44 run 0.00`,
0,94 → `1.00 / 0.00`, 1,89 → `1.00 / 1.00`. Pozy testowe (`REG2_3D_TESTWALK=<faza>,<run>`) dla 0 / 0,5 / 1: chód,
pośrednia poza (mniejszy zamach, pół-zgięte łokcie) i bieg (pochylenie, wysoko kolano, zgięte łokcie). Gracz w TPP
idzie w kroku (kadencja 1,68 cyklu/s, bez ślizgania).

## Tura 231 — kokpit zrośnięty z nadwoziem, szyby jako osobne panele, lakier metaliczny

Na wejściu: model auta wyglądał jak dwie bryły postawione jedna na drugiej (kabina 14 % węższa od nadwozia, z półką
dookoła), szyby były wycinane z siatki kabiny testem wierzchołkowym (przy rzadkich pierścieniach lofty'ego dawało to
fan trójkątów na słupkach A), a okna sąsiednich drzwi nakładały się na siebie (podwójna szyba na jedne drzwi).

**1. `greenhouse_section` + `loft(..., section_of=)` (`tools/blender/build_car.py`).** Kabina nie ma już własnej
pionowej flanki: jej przekrój zaczyna się na **krawędzi dachu nadwozia** (`tub_half(z) · tub_top_scale`, wysokość
`tub_h(z) − TUB_CROWN·(tub_h(z) − base)` minus 1,2 cm zapasu pod powierzchnią) i zwęża się do dachu krzywą
`cos^0.85`. Ściana kabiny jest więc przedłużeniem linii barku nadwozia — bez półki, bez „dwóch klocków".
`cabin_width` liczone z tej krawędzi, więc lusterka, listwa pasa, stopień szyby i antena siedzą na nowej, szerszej
podstawie. Skośne nadwozia (van/bus) dostały to samo w `build_onebox` (`add_side_glass_panel`).

**2. Szyby jako osobne panele (`add_side_glass_panel`, `add_screen_glass_panel`, `add_glass_panel`).**
Wszystko, co jest szkłem, to teraz samodzielne panele leżące na powierzchni nadwozia: siatka próbkowana po własnym
obrysie (kolumny gęsto w łuku narożnika, rzędy = **własne wierzchołki ściany** w pasmie, uniesione 2,2 mm wzdłuż
normalnej). `wall_polyline` bierze przekrój z interpolacji dwóch sąsiednich pierścieni lofty'ego (nie z przekroju
przeliczonego z uśrednionych stacji — ta różnica kilku milimetrów to była jasna pręga, którą nadwozie przebijało przez
szybę). Wersje: `build_threebox` (przednie/tylne screenplay + szyby drzwi z materiałami `car_glass_door_<n>` + okna
kwaterowe między słupkami) i `build_onebox` (panele okien z `panes_side`, screenplay z `ws_t0..ws_t1`).
`build_glass_panels` zwraca PAINT z `cabin_material`/`body_material`, a loft nie potrzebuje już 5 wierszy pasma ani
stacji na obrys → auta schudły (376 k → 322 k tri).

**3. Narożniki.** `pane_frame`: ramka `max(0.010, 0.016·długość)` i promień ~0.12–0.16 wysokości pasma (promień
blisko połowy pasma robił z okna soczewkę, a duży w stosunku do ramki — „patyczek" z zaokrągleniem tylko na końcu).

**4. Podwójne szyby na drzwi.** Spany drzwi z tabeli gry nachodzą na siebie o kilka cm (cop car: 0.0703 vs 0.1172),
więc każde drzwi niosły szybę przez całe swoje pasmo — dwie szyby na jedne drzwi. `door_window_bounds` ucina okno
każdych drzwi przy słupku, który dzielą z sąsiadem (`(b.z0 + min(a.z1, b.z1)) / 2 ± 0.022·długość`).

**5. Lakier metaliczny (`models3d_draw.cpp`).** `uMetal` (0..1) na malowanych panelach auta: odbicie otoczenia
(niebo nad horyzontem / tkanina drogi pod nim) w barwie lakieru, Fresnel, płatek słońca; `spec 0.34`, `shininess 64`
dla lakieru; A/B `REG2_3D_NOMETAL`.

**6. Detale.** `add_wipers`, `add_door_seams` (threebox, 6 kroków, 0,8 mm nad powierzchnią — w vanach/busach
usunięte, tam wyglądały jak pęknięcia), `add_mud_flaps`, `add_aerial`, `add_flank_details` (emblematy z mapy części).

**7. Tekstury postaci (`models3d_draw.cpp`).** Wartość `uCloth` dzieli teraz zakresy: ≥0,6 tkanina (splot, komórki,
fałdy, **panel** nieco inny od sąsiada, **szwy** przy dole i kołnierzu), 0,30–0,6 skóra (pory, fałdy, żyłki, ciepły
odcień), <0,30 **włosy** (pasma + kępy, jaśniejsze na czubku). Slot włosów (3) dostaje `cloth = 0.22`.

**8. Kamera (`frame3d.cpp`, `twin_stick.cpp`, `models3d_draw.cpp`).**
- `sViewYaw/sViewPitch` wygładzane do `sYaw/sPitch` (τ = 75 ms, `1−exp(−dt/τ)`), `CameraYaw()` zwraca wartość
  wygładzoną, więc cel i rama klawiszy zgadzają się z obrazem; API (`sApiCamera`), audyt i skok > 0,6 rad przeskakują.
- Na piechotę ciało obraca się do **kierunku ruchu** (`facing = moving ? move : tppFacing`), więc mysz krąży kamerą
  wokół postaci w chodzie (postać nie kręci się razem z kamerą); stojąc — nadal zwrócona do kamery.
- Postać **znika płynnie przy bliskiej kamerze** (`kNearFadeStart 0.22 … kNearFadeEnd 0.86` w kolorowym passie, cień
  zostaje), zamiast wypełniać ekran nieprzejrzystym klockiem.

**9. Porządki.** Usunięte: `dumped/`, `fastlane/`, `docs/images` (23 MB), `tools/__pycache__`,
`assets/specs/cars/{peds,sections_prior.json}`. `3rdParty/` (856 MB, w tym 423 MB MSVC6 z kompilatorni reccmp)
zostaje — to infrastruktura builda, nie runtime; do decyzji właściciela.

**Sprawdzenie.** Modele 92, 353 213 tri (auta 83 × 321 787, avg 3877, max 5628); podglądy: cop 012 (split screen,
2 panele na 2 drzwi, brak pręg), taxi 056, van 068, bus 011, sedan 000, Stinger 046, fastback 070. W grze: TPP na
ulicy, FPS 530–750, postać widoczna i znikająca przy dist 0,7, lakier metaliczny, tekstury postaci z detalem.

## Tura 231b — szyby vanów/busów: granica panelu na krawędzi dachu

Zgłoszenie: w vanie z tyłu szyba jest poszarpana („X"). Przyczyna: panele szyb (`add_screen_glass_panel`) liczyły
szerokość z planu (`body_half_at` = `half_width_at(z)`), a nadwozie vana/busa zwęża się na nosie i ogonie
(`rear_taper`), więc panel wychodził poza krawędź dachu; `wall_y_at` czytał wtedy poza polilinię i rzędy spadały do
dołu przekroju — szyba składała się na siebie. Poprawka: `allow` przycięte do własnej krawędzi dachu
(`wall_polyline(...)[-2][0]`, w `add_screen_glass_panel`) i `wall_y_at` przycina x do tej samej granicy.
Wszystkie 92 modele przebudowane (352 049 tri), van 068 z tyłu: czysta prostokątna szyba; w grze `0 failed`.

## Gałąź `edge`: upstream main (jego renderer) + tylko nasze TPP

Worktree `../reG2 3D edge` (gałąź `edge`) = merge upstream `a8b995b35` z naszym commitem 3D (`46bcb17df`). Zgodnie z
założeniem „robimy tylko 3D" **renderer top-down zostaje z mastera**: w `gl_renderer.cpp`/`gl_renderer.hpp`/
`renderer.hpp`/`gbh_api.cpp` wzięta jest strona upstreama, a z naszych haków top-downu zostawione nic
(`carLift`, `SCENE_CORE` w shaderze 2D, `mWater`, `uWaterTile/uTime/uShapeView`, obniżka `lit` w gbh_api —
wszystkie usunięte). Do `gl_renderer.hpp` dołożone tylko 4 mostki, których wymaga nasz pass 3D:
`Funcs()`, `BindSceneTarget()`, `InvalidateState()`, `FlushPending()`.
`port/CMakeLists.txt`: lista źródeł = upstream + nasze `src/testapi.cpp`.

Buduje się (`build-edge-linux`, `sh tools/build3d.sh --build-dir ... --cmake-dir ...`) i **TPP działa**.

**Co było zepsute:** `PortPass3D::SetRenderer(this)` stało w `GLRenderer::BeginScene()` — a to funkcja z pliku
upstreamu, którą przy „tylko 3D" wzięliśmy w całości od upstreama. Bez tego wywołania pass 3D nigdy nie dostawał
wskaźnika renderera (`PortPass3D::Renderer()` == null), więc `Ensure()` nie było wołane, `world 0, pass 0`
(`[render3d] view: ... world 0, pass 0`), świat się nie wypiekał, a `PresentTpp` wracał wczesnym `return`:
`[prof-loop] frame 0.13 ms`, ~7500 fps, pusty ekran. Drugi zaginiony hak: `PortPass3D::DumpFullFrame(...)` w
`GLRenderer::EndScene()` — bez niego `shot` z API (i `REG2_3D_FULLSHOT`) wisiał, bo klatka nigdy nie była zrzucana.

**Poprawka (2 linie w `gl_renderer.cpp`, `f3b63320f`):** `PortPass3D::SetRenderer(this)` w `BeginScene()` i
`PortPass3D::DumpFullFrame(this, mFbo, mTargetW, mTargetH)` po `Flush()` w `EndScene()`. Oba to wyłącznie haki TPP —
renderer top-downu zostaje z mastera.

**Test (build-edge-linux):** świat wypieczony (`280756 triangles, 819 tiles`), TPP 244-793 fps, gracz widoczny z
pleców z cieniem, chodzenie klawiszem działa, `view 2d` przełącza na top-down mastera (sprite'y, 760 fps) i wraca do
TPP. `shot` z API pisze PNG.

## Tura 232 — szyba czołowa: kolumny po koronie dachu; `edge` jest gałęzią domyślną

Zgłoszenie: „szyby w vanie nie zostały naprawione" (screenshot: van z przodu, szyba czołowa z czarnym „X"/muszką).
Przyczyna nie była ta z tury 231b (przycięcie `allow`): `add_screen_glass_panel` brał **kolumny** panelu z jednego
przekroju w środku szyby (`breaks` z `wall_polyline(mid)`). Na nosie vana/busa (jeden box) ten przekrój ma wierzchołek
dachu tylko na krawędzi (`x ≈ 0.278`) i nic bliżej środka, a `mid_allow ≈ 0.22` — więc `breaks` wychodziło **puste** i
panel miał dwie kolumny: `±allow` i prostą cięciwę między nimi. Ta cięciwa leży *pod* koroną dachu nadwozia
(środek dachu jest ~8 mm wyżej niż krawędź), a w środku panelu nie ma wierzchołka — farba nadwozia wychodziła
przez szybę jako dwa kliny („X"). Tak samo wyglądały wszystkie vany/busy z tej rodziny (068, 052, 053, 062, ...).

**Poprawka (`tools/blender/build_car.py`, `add_screen_glass_panel`):**
- **kolumny** zbierane ze *wszystkich* rzędów panelu i trzymane jako **udziały** połowy szerokości szyby
  (`shares = {0.34, 0.67, 1.0} ∪ {x/allow}`), więc każdy rząd ma tyle samo kolumn, a kolumna środkowa (`x = 0`)
  idzie po koronie dachu; połówki (0.34, 0.67) są po to, że facet dachu nadwozia jest skręconym czworokątem
  (krawędź opada szybciej niż korona) i jedna dwuliniowa płaszczyzna wypada pod jego przekątną;
- **rzędy** na stacjach lofty'ego wewnątrz szyby (`zs` = stałe udziały + `st[0]` z `stations`), nie tylko na 9 stałych
  udziałach: rake załamuje się na każdej stacji i rząd przez nią przechodzący to cięciwa pod powierzchnią nadwozia.

**Sprawdzenie.** Test promieniowy (cast wzdłuż osi widoku, `paint` przed `glass`): van 068 — 0 komórek (było ~1000);
przed/po na wszystkich 83 autach: 45 lepiej, 5 minimalnie gorzej (≈6 komórek, zaokrąglenie), 7 bez zmian; to co
zostało to **słupek dzielący szybę** (`add_windscreen_split`, farba umyślnie przed szkłem) i podszybie. Podglądy:
068 (van), 052 (SWAT van), 011 (bus), 012 (cop), 008 (bug), 070 (fastback), 001 (Wellard) — czyste, zaokrąglone,
z wiperami. W grze: 053 (split screen) i 068 z przodu — bez „X". Modele 92 / 383 011 tri (auta 351 585, avg 4236).

**Gałąź `edge` jest teraz domyślna.** W repo jednego worktree'u już nie ma: `reG2-3D` stoi na `main` = dawna `edge`
(upstream main z jego rendererem + tylko nasze TPP), a dawna linia v0.10.0 (z naszym rendererem 2D i shaderem
top-down) jest zarchiwizowana jako gałąź **`v010-3d`**. `build-3d-linux/reg2` jest przebudowany z nowego `main`
(te same źródła co `build-edge-linux`, różni się tylko datą w logu). Katalog `../reG2 3D edge` usunięty
(`git worktree remove`), assety i narzędzia przeniesione do `main` commitem `533a1b78d`.

## Tura 233 — gubione klatki: tekstura auta przeładowywana co ramkę; porządki w folderze; bez gita

**Zgłoszenie:** „gta w 3d strasznie gubi klatki". Zmierzone — i to nie shadery były winne.

**Mierzenie.** Doszedł przełącznik `REG2_3D_FRAMELOG=<plik>` (w `frame3d.cpp`): jedna linia na ramkę z czasem ramki,
czasem całego `PresentTpp`, czasem każdego pasa (`far shadow`, `near shadow`, `lamp shadows`, `reflection`, `world`,
`models`, `post`, `compose`) oraz liczbą instancji, liczbą przeładowań tekstury sprite'a i czasem kroku „plan" w
`models3d_draw.cpp`. Średnia z `[prof]` (120 ramek) gubi właśnie to, co gracz czuje — pojedyncze ramki.

**Przyczyna.** Przy wodzie w zasięgu wzroku i dwóch autach na ekranie: `models` 19–22 ms i `reflection` 5–6 ms na
ramkę, średnio 8 przeładowań tekstury na ramkę (fps 75–95 zamiast ~650). `CarTextureTier` w `models3d_draw.cpp`
wybiera skalę tekstury auta (2/4/8x) z zapotrzebowania na texel w pikselach ekranu — a `exact` liczył się z
`viewportH` **bieżącego celu**. Pass odbicia w wodzie (`BeginReflection`) rysuje te same modele do mniejszego celu
(`sReflectionW/H`) z odbitą kamerą, więc w tym passie `viewportH` i odległości są inne. Oba passy są „kolorowe"
(`colorPass`), więc oba podejmowały decyzję o skali: główny ustawiał 8, odbicie przestawiało na 4, w następnej ramce
odwrotnie — histereza nie miała jak zadziałać, bo `exact` skakał między dwoma skrajnościami. Każda zmiana skali to
`UploadSpriteTextures`: usunięcie tekstur, resample Lanczosa na CPU (62x64 → 8x = ~2 ms na auto) i upload z
mipmapami — 8 razy na ramkę.

**Poprawka.** Decyzja o skali tekstury auta zapada tylko w głównym passie koloru
(`planTiers = colorPass && sPlanTexture && !PortPass3D::ReflectionClipOn()`); odbicie używa tej, która już jest.
Zmiana: f50 1,39 ms, p99 2,13 ms, >5 ms: 12 ramek z 47 856 (było ~14% ramek ponad 8 ms), ta sama scena: **661 fps**
zamiast 75–95. `[cartex]` pokazuje teraz zmiany 0→2→4→8 w jedną stronę, nie 4↔8 co ramkę.

Co zostało (nie jest to „gubienie klatek"): przebicie `far shadow` przy przejściu na kolejny 4-komórkowy box
(1,2–2,2 ms, ~45 razy na 20 s marszu), pierwszy upload nowego auta (raz na auto) i ~12 ramek > 5 ms na 48 tys.
(z dala od 3D: gra 2D / logika). `near shadow` 0,2 ms, `reflection` 0,16 ms, `world` 0,2 ms, `models` 0,18 ms —
na RX 9070 XT GPU nie jest wąskim gardłem.

**Port nie pisze do `GTA2 DATA/`.** `reG2-3d.log` otwierał się w katalogu bieżącym — a port wchodzi do folderu danych
(`fopen("reG2-3d.log")` lądował w `GTA2 DATA`). Teraz log idzie obok binarki (`SDL_GetBasePath()`), z fallbackiem do
`$TMPDIR`. Build też przestał kopiować assety do `GTA2 DATA/addons` (`port/cmake3d.cmake`: zostaje tylko
`<runtime>/assets`). Sprawdzone: po uruchomieniu z `GTA2 DATA` przybywa tam wyłącznie `gta2_registry.ini` i zapisy
pisane przez sam silnik.

**Porządki w folderze głównym.** Zostały dwie rzeczy: `reG2-3D/` (kod) i `GTA2 DATA/` (dane). Usunięte: `_archive/`
(1 GB), `reG2/` (stara kopia upstreamu), `build-3d-linux*`, `build-edge-linux*` (stary build gałęzi edge), oba
edytory map, symlink `Original`, `.github`. `tools/build3d.sh` stawia teraz runtime w `reG2-3D/build` i drzewo CMake
w `reG2-3D/build-cmake` (sprawdzone od zera: 9 s na 32 rdzeniach, `reg2` + assety w `build/`). Usunięte `.git` —
pracujemy na zwykłym folderze (historia commitów przepadła razem z `.git`); `tools/sync_upstream.py` /
`docs-3d/UPSTREAM-DIFF.md` opisują stan z chwili sprzed usunięcia gita.

## Tura 234 — widok z góry znowu ma shadery (słońce, cień, latarnie, woda); sync bez gita

**Zgłoszenie:** „w tej wersji widok top-down nie ma shaderów, w tym cieni, przypnij to ponownie do renderera".

**Co było.** Po scaleniu linii `edge` (upstream `a8b995b35` + tylko nasze TPP) renderer 2D jest **upstreamowy** i jego
shadery (programy sceny `kSceneFaithful`/`kSceneEnhanced`/…, `AddLight`, `LightSum`, AO, soft shadows) żyją, ale
nasz wspólny rdzeń (`PortScene::WithCore`, `SCENE_CORE`) nie był w nie wpięty, a `PortFrame3D::TopDownLighting()`
(funkcja została w `frame3d.cpp`) nie była nigdzie wołana. Efekt: top-down rysował się płasko, bez słońca, bez mapy
cienia i bez wody — dokładnie to, co zostało w wersji `edge` celowo odłożone („renderer top-down zostaje z mastera").

**Co przywrócone (nasze haki w plikach upstreamu, na nowej strukturze):**
* `gl_renderer.cpp`, `kSceneFS`: znacznik `SCENE_CORE` (rdzeń wstawia `PortScene::WithCore` w
  `CompileSceneProgram`), normalna powierzchni z `vFace`/`cross(dFdx,dFdy)` (stawiana też w `gFacetNormal`, z której
  rdzeń bierze płaszczyznę dla biasu cieni), `SceneSunTerm` — `oColor.rgb *= uSunColour * shape` (tylko `uModern > 0.5`,
  czyli w trybie klasycznym top-down zostaje płaski jak w oryginale), `SceneLampShadow` w `AddLight` (cień każdej
  latarni z jej własnej mapy), `SceneWater` + `SceneSpecular` dla kafli wody;
* `gl_renderer.cpp`: `PortPass3D::LookUpLight`/`UploadLight` dla każdego programu sceny (ten sam blok uniformów co
  pass 3D), tekstury rdzenia na jednostkach tej sceny: 1 = mapa słońca, 4 = atlas lamp, 8 = mapa zmarszczek wody
  (7 i 9 — kaskada bliska i odbicie — należą do 3D i są tu niepodpięte); `uTime` (zegar fal), `uWaterTile` per draw
  z nowej flagi stanu `RS_WATER` (`renderer.hpp`), `BeginScene` woła `PortFrame3D::TopDownLighting()` i po nim
  przywraca stan (bez depth testu/cullingu, `BindTarget`);
* `gbh_api.cpp`: `RS_WATER` dla tekstur z listy wody (`PortWorld3D::IsWaterTexture`, lista odświeżana co ramkę), oraz
  **ścieżka `lit` także przy pełnym ambientcie** gdy `mPerPixelLighting` jest włączone — w dzień ambient gry to 255
  i `lit` się wyłączał, więc słońce i cień nie liczyły się wcale od wschodu do zachodu (to był błąd z tury 155).

**Sprawdzenie.** Log: `[render3d] water: 12 tile textures, 4942 cells`, brak błędów kompilacji shaderów. Zrzuty
top-down: 20:32 i 19:4x — wyraźny cień budynku na skrzyżowaniu i plamy latarni; 12:46 — jasno, naturalnie;
`REG2_3D_WATERDBG=1` potwierdza `RS_WATER` na kwałach wody (7 750 kafli w kilku sekundach na dokach), woda
teal z Fresnelem. 2D ~870 fps, TPP ~610 fps (hidden, 2560x1440).

**Sync bez gita (`tools/sync_upstream.py` przepisany).** Drzewo nie ma już `.git`, więc skrypt działa na plikach:
klonuje oba upstreamy do katalogu tymczasowego i porównuje — pliki identyczne (1 079), zmienione tylko przez
upstream (2), nowe u upstreama (0) i **konflikty** (32 = pliki z listy `OURS` z `docs-3d/UPSTREAM-DIFF.md`, nigdy nie
nadpisywane; `--apply` zapisuje obok `*.upstream` do ręcznego scalenia). `gta2_re` tylko raportuje (308 ścieżek się
różni, 7 tylko tam). Stan dziś: nasze drzewo == reG2 `main` `a8b995b35` poza naszymi 32 plikami; `gta2_re` `master`
`690da97ac` jest starszy i nie jest scalany.

**Tura 234b — cień auta na jego własnej karoserii (top-down).** Zgłoszenie ze zrzutem: na sprite'ach aut widać
ciemne plamy rzucane przez nie same. Przyczyna znana z tury 159: model auta w mapie cienia stoi nad sprite'em auta,
więc zapytanie o cień brane w stopach sprite'a trafiało w karoserię. Po scaleniu `edge` (upstreamowy renderer)
zniknęło podniesienie zapytania: `RVertex::carLift`, atrybut `aCarLift` i uniform `vCarLift` w shaderze.
Przywrócone na nowej strukturze: `RVertex::carLift` (`renderer.hpp`), atrybut 11 w `kSceneVS` → `vCarLift` w
`kSceneFS`, w `SceneSunTerm(wn, vWorld + vec3(0,0,vCarLift), …)` (podniesiony tylko cień słońca/księżyca — światło,
lampy, ambient i AO liczą się normalnie), a w `gbh_api.cpp` `RenderVerts` bierze
`PortTdSprites::TakeCarSpriteShadowLift()` (quad miękkiego cienia gry — `softShadow` — nie zabiera wartości, więc
trafia do sprite'a auta). Sprawdzone w grze (top-down, 15:04): auta mają czyste karoserie, a cień każdego leży na
jezdni obok; TPP bez zmian.

**Tura 235 — modele aut: elementy na karoserii, własny materiał zderzaka, lakier na bokach, podgląd auta pod celownikiem.**

* **„Wąsy" Schmidta i inne pływające płytki (`tools/blender/build_car.py`, `add_flank_details`).** Płytki ozdób
  brały z mapy części `rec.w`/`rec.h` (udział szerokości/długości sprite'a) i robiły z nich `box` o długości
  `w * length * 1.6`: rekord wentylacji o `w = 0.417` (42% szerokości) dawał płytkę 55 cm na 83-centymetrowym
  Schmidcie, wystającą 8 cm przed nosem i wiszącą w powietrzu przy końcach (karoseria zwęża się do przodu).
  Teraz: rekordy rozciągnięte (aspect > 3) są pomijane — to linie/seamy, które maluje tekstura planu — a badge
  dostaje `add_flank_badge`, czyli cienką płytkę *idącą za flanką* (x liczone funkcją `flank(z, y)` w 3 punktach
  długości i 2 wysokościach), więc przylega na całej długości i nigdy nie odstaje. Poprawiło to 4 modele
  (033, 036, 052, 083), m.in. policyjny van 052 (płytka 99 cm przed nosem) i 083 (74 cm za tyłem).
* **Audyt geometrii: `tools/audit_car_models.py`.** Czyta każdy `assets/models/cars/*.glb` bez Blendera (numpy),
  liczy obrys `car_paint` i wypisuje części wychodzące poza niego z marginesami (bok 3 cm, przód/tył 6 cm, góra
  23 cm — anteny, dół 12 cm — ramy podwozia). Po naprawie: 9/83 modeli z „overhangiem", wszystkie to konstrukcja
  (ramy wagonów 006/059–061, dyszle cystern 055/065/066, błotniki ciągników 063/064) — lista jest baseline'em.
  Przebudowa wszystkich modeli: 83 × `build_car.py` (xargs -P 12, ~6 s), potem `build3d.sh --target reg2_assets`.
* **Własny materiał i tekstura zderzaków.** Sprite nie narysował nigdy przodu zderzaka (widok z góry), więc jego
  plan rozciągnięty na belkę był smear'em kilku tekseli. Nowy materiał `car_bumper` (`MATERIALS` w builderze;
  `BUMPER`) dla belki zderzaka i gumowego pasa (chromowe belki zostają `car_chrome` — `bumper_finish(rec)`), z
  własnym uv per wyspa (`u` wzdłuż belki, `v` od spodu do góry, 0..1 na każdą belkę). Tekstura jest nasza:
  `tools/detail_textures.py` pisze `assets/atlases/details.rgba` (128×64: żebra wzdłuż belki, kanał w połowie
  wysokości, ziarno, ciemniejszy spód). Renderer (`models3d_draw.cpp`): `sDetailTex` ładowana obok arkuszy
  (`[render3d] detail … details.rgba: 128x64`), uniformy `uBumper`/`uDetail` (jednostka 5), w FS osobna gałąź
  próbkująca `uDetail` po `vUv` (bez planu i bez pasów rim), `CarSlot` → slot ciemny, `spec 0.26 / shininess 36`.
  Gdy tekstury nie ma, `uBumper` = 0 i belka wraca do planu.
* **Lakier na bokach bez pasów rim.** Dla aut, którym `FindSpriteRim` nie dał pasów (`uRimOn` = 0), cały bok czytał
  plan sprite'a — czyli rozciągnięty dach (na zdjęciu policyjnego auta bok był rozmazaną plamą). W FS: gdy
  `rimUv.z < 0.5` i normalna nie jest „górą" (`|n.y| < 0.55`), a `uPaint` jest znane, bok/p rzód czyta lakier
  `uPaint` z 18% domieszką sprite'a zamiast planu.
* **HUD TPP: sprite auta pod celownikiem, nad radarem.** `frame3d.cpp`: każdy rejestrowany w TPP samochód trafia
  do listy `AimCar` (sprite, paleta, pozycja, kąt, pudełko modelu w osiach poziomu — z `mMin/mMax` po obrocie
  glTF→poziom), a `ResolveAimedCar(camera)` po ustawieniu kamery rzuca promień w środek ekranu (tam, gdzie gra
  rysuje celownik) i wybiera najbliższe trafienie w promieniu 28 kafli. `PortFrame3D::TppAimedCarSprite` →
  nowy `port/src/tpphud.cpp` (`PortTppHud::DrawAimedCar`, wołany z `Hud::DrawGui` po minimapie): sprite rysowany
  `PortMinimap::DrawHudSprite` (wydzielone z `DrawSprite`) nad radarem, wysokość 56 px HUD, szerokość nie większa
  niż radar; bez radaru/za mało miejsca — nic. `REG2_3D_AIMDBG=1` loguje trafienia i listę aut (`[aimdbg] …`).
  Sprawdzone w grze: nad radarem pojawia się sprite dokładnie tego auta, na które wskazuje celownik (biały van,
  zielona ciężarówka, czerwony van, policyjny, pick-up).

**Kolejka (zgłoszone, do zrobienia po tej turze):** w TPP światła dzienne/nocne „przeskakują" przy przemieszczaniu —
gra ładuje je za późno (do sprawdzenia: zasięg/zapas latarni w passie świateł i `UpdateLighting` w `frame3d.cpp`).

**Tura 236 — światła w modelach, budżet świateł w TPP, lakier bez klasyfikacji, drugi przebieg po geometrii.**

* **Lampy w modelach świecą jak w sprite'ach.** Gra trzyma stan lamp w `Car::mDamagedAreas` (bity delt sprite'a:
  `FrontRightHeadlight_6` / `FrontLeftHeadlight_23` = światła drogowe włączone, `BackRightBrakeLight_5` /
  `BackLeftBrakeLight_22` = stop; uszkodzenie bit zeruje). `frame3d.cpp` czyta je przy rejestracji auta i podaje
  do `AddCar(..., lampFront, lampRear)` → `Instance::mLampFront/mLampRear`. W `models3d_draw.cpp` materiał
  `car_lamp` dostaje `uGlow` = front × 0.85 (ciepła biel 1.0/0.93/0.76), `car_lamp_rear` = rear × 0.95 (czerwień
  1.0/0.16/0.09) — ten sam `uGlow`, którym świecą już koguty i słuchawka, więc bez zmian w shaderze.
  Przy okazji naprawiona odwrócona semantyka `uLampBroken`: było „bit ustawiony = zbita lampa", a bit znaczy
  „lampa się świeci", czyli każdy samochód z włączonymi światłami miał przygaszone klosze. Teraz zbita lampa to
  bit uszkodzenia narożnika (`BottomRightDamage_2`/`BottomLeftDamage_3` przód, `TopLeftDamage_0`/`TopRightDamage_1`
  tył) — wtedy klosz zostaje ciemny. Sprawdzone nocą (22:00): taxi obok gracza ma biały świecący klosz z przodu,
  HUD pokazuje jego sprite.
* **Światła nie „przeskakują" (budżet i lepkość wyboru).** `GatherFrameLights` wybierało 128 najlepszych świateł
  spośród setek w promieniu 220 kafli; przy gęstej nocnej ulicy granica wypadała ~20 kafli od gracza, więc latarnie
  wpadały i wypadały z listy przy każdym kroku (ich plamy światła zapalały się i gasły). Podniesione do 256
  (`kMaxDynLights` w `shader_common.cpp`, `kMaxDynamicLights` w `pass3d.cpp`, `kFrameLights` w `frame3d.cpp`) i
  mocniejsza lepkość: światło trzymane w poprzedniej klatce dostaje ×1.60 (było ×1.25), promień dopasowania 3 kafle
  (było 2). Nowy przełącznik `REG2_3D_LIGHTCOUNT=<n>` pozwala zmierzyć koszt (A/B nocą: 128 → 152 fps, 256 → 150 fps,
  czyli praktycznie darmowe; wolniejsze klatki nocą to samo oświetlenie, nie liczba świateł).
* **Lakier na panelach, gdy klasyfikacja sprite'a zawiedzie.** Analiza malowania (`AnalyzeCarSpritePaint`) daje
  mapę klas (R szkło, G lakier); dla sprite'a, którego nie udało się rozdzielić (alpha 0 w mapie), panel czytał
  surowy, powiększony sprite. W `kSceneFS` (model) doszedł fallback: bez mapy klas piksel liczy się jako lakier,
  gdy jego luminancja jest w 0.60–1.70 luminancji `uPaint`; lakier mieszany mocniej (0.90 zamiast 0.85).
* **Drugi przebieg po geometrii (`tools/audit_car_models.py`).** Nowe tryby: `--seams` (krawędzie brzegowe i
  nakładające się, po sklejeniu wierzchołków) i `--slivers` (trójkąty igły: pole / najdłuższa krawędź² < 0.02).
  Wyniki na 83 modelach (350 793 tri): zdegenerowanych 0, odwróconych uzwojeń 1 091 (po ~13/model — nieszkodliwe,
  shader odwraca normalną do oka), krawędzi brzegowych 49 351 (to konstrukcja: panele kończą się na otworach okien,
  drzwi i błotników, które domykają szyby i drzwi), igieł: najwięcej w szybach (do 478 w car_086) i karoserii
  (do ~150). `car_bumper` jest domknięty (0 otwartych krawędzi). Niczego nie zmieniano w geometrii w tej turze —
  to baseline do dalszej pracy; kandydaci: igły w szybach (`add_glass_panel`/`add_screen_glass_panel`) i drobne
  przystawki na karoserii.

**Tura 237 — chmury nocą, panel pauzy, próg zamiast belki na drzwiach, porządki w assets.**

* **Chmury na niebie nocą (`pass3d.cpp`, `kSkyFS`).** Warstwa chmur miała stałą `sunLit = vec3(0.88) + uSunColour * 0.72`:
  przy zgaszonym słońcu (albo z księżycem jako `uSunColour`) chmury zostawały białe nad nocnym miastem. Dodany
  `day = clamp(dot(uSunColour, luma) * 1.6, 0, 1)` — `sunLit = vec3(0.88) * day + uSunColour * 0.72`, więc chmura
  ciemnieje razem z zachodem słońca i w nocy jest tylko ciemniejszą sylwetką na tle nieba.
* **Panel pauzy (`port/src/menu.cpp`, `PortMenu::Draw`).** Czarna plansza szła od `kGamePanelTop` (80 w układzie
  640×480) poza dół listy (`hintsY + 30`), czyli zawsze duży blok. W grze panel przylega teraz do strony:
  `ListTop() - kLineStep + 6` z góry i `layout.mBottom + 8` z dołu (mBottom to już maks z ostatniego wiersza
  i dwóch linii pomocy). Panele frontendu bez zmian.
* **Drzwi: „belka na całą długość" (`tools/blender/build_car.py`, `build_threebox`).** Listwa progowa
  (`add_rocker_strip`) była w trójbryłowcach na wysokości `base + (belt - base) * 0.20` (piąta część wysokości
  boku — biegła jak poprzeczka przez drzwi) i miała 8% wysokości. Obniżona do progu: `* 0.045` i grubość `* 0.035`,
  tak jak w jednobryłowcach. 83 modele przebudowane.
* **Assety — co było niepotrzebne.** `assets/atlases/car.rgba` (3.2 MB) i `ped.rgba` (1.4 MB) to arkusze sprite'ów
  ładowane przez stary fallback (`hasSheet`), który nigdy nie działa dla aut (`mHasCarColours`) ani pieszych
  (`mHasColours`): oba czytają własną teksturę sprite'a z gry. Sprawdzone bez nich (gra chodzi, pieszych i auta
  rysuje poprawnie, w logu tylko `veg.rgba` i `details.rgba`). Usunięte: `car.rgba`, `ped.rgba`, `veg.png`
  (podgląd), `assets/player-atlas/` (472 KB, nic jej nie czyta). `veg.rgba` (liście drzew) i `details.rgba`
  (zderzaki) zostają. `assets/specs/` zostaje jako dane do przebudowy modeli (nie jest kopiowane do runtime).
  Po porządkach: `assets` = 16.4 MB (było ~21 MB), runtime `build/assets` = tylko `models/` + `atlases/`.

**Do zrobienia z listy tury 237 (nie zdążone w tej turze):** obrót kamery wokół postaci w miejscu (San Andreas),
rejestracja słupków/glow z puli obiektów w TPP poza zasięgiem sprite'ów (nocne „wskakiwanie" latarni), zaokrąglone
krawędzie szyb przednich/tylnych we wszystkich autach, model sygnalizacji świetlnej (czerwone/zielone nad pasem)
zamiast sprite'ów, dalsza optymalizacja shaderów. Uwaga o czcionce menu głównego: `gamma` w `gta2_registry.ini`
jest na domyślnym 10 (`gl_` ustawienia bez zmian: true_colour = 1, texture_filter = 2) — kolor czcionki trzeba
obejrzeć na zrzucie i wtedy szukać źródła.

**Tura 238 — kamera TPP: płynny obrót przy szybkim ruchu myszy.**

`BuildCamera` (frame3d.cpp) miała próg snap 0.6 rad: szybszy ruch myszy (≈200 px, `kMouseYaw` = 0.0032/px) przeskakiwał
widok od razu zamiast go obrócić — przy kręceniu kamerą wokół stojącej postaci (na piechotę `sYaw` jest w pełni
myszy, ciało nie obraca się dopóki się nie atakuje: `twin_stick.cpp` Aim) to była szarpana klatka. Teraz:
* snap tylko dla przerwy większej niż 2.6 rad (teleport/respawn/skrypt — jak wcześniej 0.6 rad, ale szybki obrót
  już nie skacze),
* stała wygładzania zależna od różnicy: do 0.30 rad `tau` = 0.075 s (jak było), powyżej 0.032 s — widok dogania
  szybki ruch prawie natychmiast, a powolny obrót nadal płynny.

**Tura 238b — zaokrąglone rogi szyb (`tools/blender/build_car.py`, `add_glass_panel`).** Każda tafla szkła (przednie,
tylne i boczne — wszystkie idą przez `add_glass_panel`) miała cztery ostre rogi. Teraz wierzchołek każdego rogu
przesuwa się w obie krawędzie tafli o `kGlassCorner = 0.34` komórki siatki (punkt zostaje wewnątrz komórki narożnej,
więc nadal leży na powierzchni, po której szyba jest położona) — obrys to faza zamiast kwadratu, w skali gry czytana
jak zaokrąglony róg z artu. 83 modele przebudowane; audyt geometrii bez zmian (te same 9 konstrukcyjnych
przestawień, 0 zdegenerowanych).

**Tura 239 — słupki i glowy z puli obiektów w TPP (nocne „wskakiwanie" świateł).** `HideSprite` w TPP zapisuje
w `sSpritesSeen` każdy sprite, który gra narysowała w tej klatce. Po ustawieniu kamery `PresentTpp` przechodzi
`gObject_2C_Pool` i dla obiektów, których gra nie narysowała (poza jej własnym zasięgiem), a które mają już
`mpVisualShape` (żadnego `EnsureVisualShape` — kształty są z puli gry i do niej należą), w promieniu 46 kafli od
postaci dodaje ich billboard sprite'owy (`PortModels3DDraw::AddSprite`). Dzięki temu słupek latarni i jej glow są
w widoku 3D, zanim siatka sprite'ów gry do nich dotrze. `sSpritesSeen` czyszczone w `ResolveAimedCar` i we wczesnych
powrotach `PresentTpp` (`ResetAimedCar`). Sprawdzone nocą (22:00): log bez błędów, chmury ciemne, scena bez artefaktów.

**Tura 239b — marginesy boczne panelu pauzy (`port/src/menu.cpp`, GetLayout).** Panel w grze miał stałe boki:
`mPanelLeft` 40 (lub mX−20) i `mPanelRight = Max(600, …)` — praktycznie pełna szerokość 640 niezależnie od strony.
Teraz w grze (`port_GameRunning()`) panel obejmuje treść z tym samym 20-punktowym marginesem z każdej strony
(`mX − 20` … `contentRight + 20`, przycięte do 8…632), spójnie z pionowym dopasowaniem z tury 237. Frontend bez zmian.

**Tura 239c — panel pauzy wycentrowany.** Po dopasowaniu do treści (tura 239b) panel stał przy lewej krawędzi
layoutu: w `GetLayout` w grze cały układ (panel, `mX`, kolumny `mColumnX`) przesuwany jest o `320 − środek panelu`,
więc strona jest na środku ekranu 640. Czcionka frontendu: sprawdzona przez użytkownika, jest OK.

**Tura 239d — przyciski nawigacji pod menu pauzy na środku.** `DrawHintRow` stawiało rząd podpowiedzi przy prawej
(`kRight - width`, clamp 70..120) — w pauzie rząd (ENTER SELECT / ESC RESUME) był z boku, nie pod menu. W grze
(`port_GameRunning()`) startuje teraz z `320 − szerokość/2`, czyli jest wycentrowany pod panelem. Frontend bez zmian.

**Tura 239e — plan zapisany.** Kolejka i stan w [`docs-3d/PLAN-3D.md`](PLAN-3D.md): (1) model sygnalizacji świetlnej
(ids: `light_165`, `traffic_light_hull_170`, `traffic_light_lighting_255`), (2) strojenie shaderów/post-passu,
(3) drobne (igły w szybach, weryfikacja nocnych świateł).

**Tura 240 — modele sygnalizacji świetlnej (`tools/blender/build_traffic_light.py` → `obj_170.glb`, `obj_255.glb`).**
Plan z tury 239 wskazywał `light_165` jako sygnalizację — sprawdzenie `Source/enums.hpp` i `ObjectDefinitions.cpp`
pokazało, że to **obiekt światła** (behavior `light_11`, `mpAny.pLight`; używają go latarnie i policyjne koguty), a
sygnalizacja to para z `Source/TrafficLights.cpp`: `traffic_light_hull_170` (1 sprite `code_obj1` 548 = 22 × 20 px,
podstawa sprite'a 2 komórki nad ziemią: `zpos + kFpTwo`) i `traffic_light_lighting_255` (3 sprite'y 549/550/551 =
18 × 4 px, offset 0/1/2 = czerwony/zielony/bursztynowy, 6/64 = 0,09375 komórki przed obudową, w stronę jezdni).
`REG2_3D_OBJDBG` na skrzyżowaniu `wil` potwierdził: `object 170 type 4 sprite 548 palette 2 remap 0: 0.34 x 0.31
at 144.0 148.0 z 4.0 rot 720`, `object 255 ... sprite 549/550/551 ... 0.28 x 0.06`; `REG2_3D_DUMPATLAS` nie
zapisywał jednak palety 2 dla 548+ (pętla bazowa kończyła się na 512 — do `frame3d.cpp` pętla liczy teraz
`spriteCount = mTextureCount / mRemapsPerSprite`, więc `code_obj1_548_p2_r0` … są w atlasie). W palecie 2 obudowa
jest ciemnym morskim (`31,60,71`), a paski lampy nasycone (`245,11,10` / `118,206,8` / `254,107,21`), nie pastelowe
jak w remapie 3171.

- **Model** (`tools/blender/build_traffic_light.py`): `obj_170.glb` — słup od ziemi (`y = −2`, bo obiekt stoi na
  `zpos + 2`), podstawa, wspornik i obudowa 0,344 × 0,312 (wymiary sprite'a) z trzema ciemnymi soczewkami
  (centra `y = 0.0625`, skok 0,09375 w `x`: czerwona −x, bursztynowa 0, zielona +x — od lewej strony kierującego;
  materiały `traffic_body`, `traffic_panel`, `traffic_dark`, `traffic_steel`, `traffic_steel_dark`,
  `traffic_lens_red|amber|green`), 336 tri. `obj_255.glb` — jedna soczewka `traffic_lamp` (środek `y = 0.0625`,
  z przodu −z), 120 tri; dodawana jako `AddObject` z kolorem z instancji, żeby shader mógł ją podświetlić.
- **Hook** (`frame3d.cpp`, `HideSprite`): `traffic_light_hull_170` → `FindObject(170)` (`Add`), `255` →
  `FindObject(255)` (`AddObject`). `ReadTrafficLampLook` czyta z tekstury sprite'a najbardziej nasycony piksel
  (czysty kolor lampy; kDominant dawał jasny środek gradientu — różowy), a offset `mTypeSpriteIdx − mBaseSpriteIdx`
  wskazuje soczewkę (0 czerwona `−0.09375`, 1 zielona `+0.09375`, 2 bursztynowa `0`); offset lokalnego `x` obraca
  ten sam kąt co model (`(cos a, −sin a)`). Emisja: `uGlow = 0.45 + 0.55·(1 − sSunDayWeight)` — lampa świeci
  także w dzień jak sprite, nocą pełną mocą.
- **Shader modeli** (`models3d_draw.cpp`): `ObjSlot("traffic_lamp") = 2` (nowy slot obok 0 = rama i 3 = słuchawka
  telefonu); w pętli rysowania slot 2 dostaje `glow = instance.mGlow` i `glowColour = mColours[2]`. Telefon bez zmian
  (`booth_frame` → 0, `booth_handset` → 3, `glowColour` słuchawki bez zmian).
- **Test** (`wil`, skrzyżowanie `168,112`: światła `167,114 rot 270` i `171,118 rot 0`, gracz w środku): TPP dzień
  13:00 i noc 22:00 — czerwona/zielona/bursztynowa soczewka świeci zgodnie z fazą w swoim miejscu, pozostałe ciemne,
  wieczorem emisja pełna; widok z tyłu pokazuje płytę montażową i słup pod obudową. Log: `[models3d] 94 models,
  382675 triangles, 0 failed`. Modele przeszły `tools/modelsheet.py` (0 zdegenerowanych, 0 odwróconych, 0 otwartych
  krawędzi).

**Tura 241 — skybox i chmury w nocy (`port/renderer/pass3d.cpp`, `kSkyFS`).** Przyczyna „białych chmur w nocy":
`day` w bloku chmur był liczony jako `clamp(luminancja(uSunColour) · 1.6)`, a `uSunColour` to **tint** słońca/księżyca
(`nightTint ≈ (0.90, 0.95, 1.04)`, luminancja ≈ 1) — więc `day` stał na 1.0 przez całą noc i `sunLit` (~1.5) świecił
białym nad ciemnym miastem (pomiar noc 22:00, górne 60 % klatki: `mean` 35–43, `std` ~29). Do tego tarcza słońca
(`pow(cos, 900)·6` + `pow(cos, 30)·0.35` + `pow(cos, 4)·0.06`) przepalała w dzień ~4,4 % nieba na biało.
Zmiany w `kSkyFS`:
- nowy uniform `uDay = 1 − Night()` (z `SetNight` w `UpdateLighting`), `sSkyDay`;
- chmury oświetlane wg zegara: dzień `mix(uHorizon, 1, 0.35)·1.12 + uSunColour·0.06` (szare w `rain`/`overcast`,
  białe w `clear`), noc `nightLit = mix(uHorizon·1.10, (0.16, 0.20, 0.30), 0.55)`; srebrna krawędź
  `(0.05 + 0.40·day)`;
- niebo: gradient `pow(up, 0.70)`, niski blask horyzontu w stronę słońca/księżyca (`pow(toward, 5)·(1−up)²`),
  czysta tarcza (`smoothstep(0.99990, 0.99997, cos)`), ciasne halo (`pow(cos, 110)`) i delikatna szeroka poświata
  (`pow(cos, 12)`), jasność wg `uDay` (słońce ciepłe, księżyc chłodny);
- gwiazdy po zmroku (`Hash3`/`Stars`, hash na kierunku nieba ×190, ~3 % gęstości, migotanie czasem, widoczne
  tylko gdy `uDay < 0.75` i nad horyzontem, dodawane przed marszem chmur — transmitancja je przygasza).
Test (TPP, `wil` 171.5,114.5, godziny 12/17/17.5/18.5/19/20/22/2/5.5/6.5, pogody `clear`/`overcast`/`fog`/`rain`):
noc `mean` 35→23, `std` 29→11, gwiazdy i księżyc widoczne, chmury ledwie widoczne (księżycowa krawędź); dzień bez
zmian (`mean` 126→125), tarcza słońca zamiast przepalonej plamy (białe piksele 4,4 % → 1,5 %), w deszczu chmury
ciemniejsze (zależne od `uHorizon`); fps noc ~150–162, dzień ~520 (bez zmian).

**Tura 242 — optymalizacja nocnego oświetlenia (shadery + cień lamp).** A/B na `REG2_3D_PROF=1` w TPP (`wil`
171.5,114.5, 2560×1440): dzień 500 fps / okres 2,0 ms, noc **150 fps / 6,4–6,9 ms** (`passes` 3,5 ms: `lamp shadows`
2,2 ms, `near shadow` 0,5 ms; `present` 3,5 ms). Wyłączanie po kolei: `NOLAMPSHADOW` 154 fps, `NOSHADOWS` 166 fps —
po wyłączeniu cieni noc zostawała na ~6,5 ms, więc kosztem była **pętla 256 świateł na piksel** w `Shade()`
(`shader_common.cpp`), nie pojedyncze światło. Uwaga do wcześniejszego A/B 128 vs 256: kandydatów z promienia 220
komórek jest zawsze pełne 256, więc `LIGHTCOUNT=128` nic nie obcinał; 64 → 222 fps, 32 → 250, 16 → 276.

- **Pętla świateł (`kLightingGlsl`, `shader_common.cpp`)**: najpierw `vec4 posRange = uDynPosRange[i]` i odrzucenie
  `dot(toLamp, toLamp) > r·r` — `uDynColourCeil`/`uDynDir`/`uDynShadowSlot` pobierane tylko dla światła w zasięgu
  piksela, `SceneLightContribution` (z `sqrt` i testem sufitu) wołane dopiero wtedy. Pomiar: 237 fps (1,6×).
- **Grupy po 16 świateł**: `SetDynamicLights` (`pass3d.cpp`) po wyborze 256 świateł sortuje je po kodzie Mortona
  (x/y skwantowane co 4 komórki) i liczy dla każdej grupy sferę (środek = średnia, promień = max(|środek−światło|+zasięg));
  `uDynGroup[16]` (vec4) w `LightUniforms` (`mDynGroup`, `LookUpLight`, `UploadLight`). Shader iteruje grupy i
  odrzuca grupę jednym `dot`; kolejność świateł jest wolna (sloty cienia i tak mapują indeksy). Pomiar: 237 → 252–267 fps.
- **`UploadLight` bez tablic świateł w przebiegach głębi** (cień słońca, cienie lamp): 256 × 3 `glUniform4f` +
  256 × `glUniform1i` slotów cienia × 16 slotów lamp na klatkę nie było nikomu potrzebne (program modeli ma
  `LIGHTING_GLSL`, a depth pass zwraca się wcześniej). `lamp shadows` 2,2 → 1,8 ms CPU.
- **Pomijanie slotów lamp spoza widoku** (`SphereInCameraView` w `frame3d.cpp`, `LampShadowSlotSphere` w `pass3d.cpp`):
  sfera (światło, `mReach + 2`) przed płaszczyzną kamery lub poza stożkiem powiększonym o promień → tile nie jest
  rysowany; wraca w klatce, gdy światło wchodzi w kadr. `lamp shadows` 1,8 → 1,5 ms.
- **Cache tile'a cienia lampy** (`LampShadowTileCache` w `frame3d.cpp` + `PortModels3DDraw::ShadowCasterHash`):
  klucz = pozycja światła i FNV-1a z instancji w zasięgu (model, pozycja, kąt, skala, chód, postawa, broń, drzwi,
  wieżyczka, sprite). Trafiony slot nie jest rysowany; cache unieważniany przy bake świata i w bloku cieni lamp
  top-downu (`TopDownLighting`). Na ruchliwym skrzyżowaniu trafia rzadko (chodzący piesi w zasięgu), w spokojnych
  miejscach skipuje większość slotów. Przełączniki: `REG2_3D_NOLAMPVIEWCULL`, `REG2_3D_NOLAMPSHADOWCACHE`,
  `REG2_3D_LAMPVIEWDBG` (`[lampview] slots drawn N skipped M`).
- **Wynik**: noc **150 → ~280 fps** (okres 3,2–3,6 ms), dzień bez zmian (~500 fps); obraz identyczny (porównanie
  zrzutów nocnych: średnia jasność ta sama, oczy/światła/cienie lamp te same), modele `94 models ... 0 failed`,
  top-down 2D dzień/noc działa. Post-pass (`NOPOST` A/B 236 vs 237 fps) ma koszt ~0 — wartości bez zmian.

**Tura 243 — crash top-downu (zawieszenie GPU): siatka świetlna na jednostce 5 znowu cudza.** Zgłoszenie
użytkownika (19:03, `coredumpctl` + `journalctl -k`: `amdgpu ring gfx_0.0.0 timeout`, `Process reg2 thread reg2:cs0`,
Mesa abort w `libgallium`; wcześniejsze rdzenie 17:46, 18:52, 18:59 też w `TopDownLighting`). Reprodukcja API:
2D na `wil` 171.5,114.5 (start w 2D, dowolna godzina) — fps 840 → 80 → zawieszenie po ~8 s; spawn 159.5,139.5
przeżywa 20 s; `REG2_3D_LIGHTING=classic` i `gl_pixel_lighting=0` nie wpadają w to wcale (AO/bloom bez wpływu);
TPP → V(2D) też wywalał.

- **Przyczyna.** `RenderVerts` (`gbh_api.cpp`) daje prymitywowi listę do 8 świateł (`RVertex::lights`, bajty
  `indeks+1`); przy **9. świetle** (lub indeksie ≥ 255) przechodzi na siatkę `uLightCell`/`uLightIndex`
  (`LightSum` w `gl_renderer.cpp`), która siedzi na jednostkach tekstur **5** i **6** (`kLightCellUnit`/`kLightIndexUnit`).
  Shader modeli 3D (`models3d_draw.cpp`) wiązał na **jednostce 5** swoją teksturę detalu (`sDetailTex`, 128×64
  RGBA8 — guma zderzaka) — po passie modeli (cienie lamp w `TopDownLighting`, każdy TPP) `uLightCell` czytało tę
  teksturę: `range.y` z ostatniego wiersza = losowa liczba → pętla `LightSum` na miliardy iteracji → `amdgpu ring
  gfx_0.0.0 timeout`. Ta sama usterka co w turze 194 (wtedy `uClassTex` na 5), wróciła przy przepisaniu renderera
  top-downu w upstreamie: razem z klasą przepadła też osłona `LightSum` i wiązanie siatki w `Flush`.
  Dowód: `REG2_3D_TDLIGHTDBG` pokazał `grid=2 maxNear=9 lights=39` w klatce zawieszenia i
  `bound5=16 (128x64 fmt=8058)` przy `mLightCellTex=1` na jednostce 5.
- **Poprawki.** (1) `models3d_draw.cpp`: `uDetail` → **jednostka 11** (`glUniform1i(uDetail, 11)`,
  `glActiveTexture(GL_TEXTURE0 + 11)`), komentarz przy `uClassTex` (10) i `uDetail`. (2) `gl_renderer.cpp`:
  `Flush` w odbudowie stanu sceny wiąże też `mLightCellTex`/`mLightIndexTex` na 5/6 (lista `units[7]`), więc obca
  tekstura z passów 3D nie zostaje. (3) Osłona w `LightSum` przywrócona (nowy define `LIGHT_INDEX_HEIGHT =
  LightIndexRows()`): `range.y > MAX_LIGHTS` albo `range.x`/`range.x+range.y` poza teksturą indeksu → `vec3(0)`
  (bez przepełnienia `u32`: test `range.y > total - range.x`).
- **Weryfikacja.** 2D `wil` 171.5,114.5: dzień 12:00, noc 22:00 i TPP → 2D po 20 s bez crasha (719–764 fps dzień,
  417–438 noc); spawn 20 s OK; siatka działa (2 prymitywy z 9 światłami liczą 13 świateł komórki, fps spada
  o ~5 % względem wcześniejszego „cichego" zera świateł — teraz są prawidłowo doświetlone). Zrzuty 2D nocy ze
  skrzyżowania i TPP (auto z detalem zderzaka na jednostce 11) bez zmian wizualnych, `94 models ... 0 failed`.

**Tura 244 — repozytorium git z powrotem w `reG2-3D`, synchronizacja z forkiem.** `reG2-3D` było od tury 233
zwykłym folderem; teraz ma `.git` i śledzi `https://github.com/Kaczi249/reG2-3D`:

- `git init -b main`, `origin` = fork, `git fetch origin` + `git reset origin/main` (drzewo robocze nietknięte) —
  `main` = `083a15b10` („reG2-3D: 3D/TPP view, models and lighting on top of reG2 main (81d6e04)") na wierzchu
  upstreamu `81d6e0420`; przywrócone pliki z repo, których folder nie miał (`.github/workflows/*`, `.gitmodules`).
- `core.fileMode=false` — dysk montowany tak, że każdy plik ma +x (inaczej 659 „zmienionych" plików tylko z trybu);
  `user.name`/`user.email` w konfiguracji repo (`Kaczi249` + noreply GitHub).
- `build-cmake/` (drzewo CMake z `tools/build3d.sh`) dopisane do `.gitignore` i wypchnięte — wcześniej `git status`
  pokazywał je jako nieśledzone; commit `df113358e`.
- Remote'y jak w `docs-3d/UPSTREAM-DIFF.md`: `upstream` = https://github.com/reG2-project/reG2 (fetch `main`
  = `81d6e0420`, `main` jest 0 za / 2 przed upstreamem), `gta2re` = https://github.com/CriminalRETeam/gta2_re.
  Podmoduły (`3rdParty/*`, `Source/3rdParty/*`) zostają nieinicjalizowane: pliki są na dysku i build z nich korzysta,
  a katalogi nie mają `.git` (`git status` ich nie widzi).
- Stan: `git status` czysty (`## main...origin/main`), po scommitowaniu tej notatki `git push` na fork.

**Tura 245 — kropki cieni lamp w top-downie (zła projekcja kart), cienie pieszych z modeli 3D, kamera TPP krąży wokół stojącej postaci.**

- **Drobne ciemne plamki na jezdni w top-downie nocą (zgłoszenie ze zrzutem).** W atlasie cieni lamp karty
  sprite'ów były rzutowane **ortograficzną projekcją słońca** zamiast perspektywy lampy: shader kart
  (`port/renderer/tdsprites.cpp`) wybierał `ProjectLamp` warunkiem `uLampPass > 1.5`, a `UploadLight` ustawia
  `uLampPass` na 1.0 w przebiegu lampy (0.0 poza nim), więc warunek nigdy nie był prawdziwy. Karty lądowały w
  przypadkowych miejscach kafla atlasu (współrzędne z pudełka słońca) i shader kafli czytał je jako rozsypane
  plamki w plamie światła lampy. Poprawka: `uLampPass > 0.5`. Dowód: `REG2_3D_NOLAMPSHADOW=1` od startu (atlas lamp
  nigdy nie powstał) — plamek brak; po zdjęciu przełącznika wracają; po poprawce znikają.
- **„Skaczące" cienie pieszych w top-downie.** Pionowa karta sprite'a pieszego (widok z góry postawiony na sztorc)
  zmieniała sylwetkę z każdą klatką animacji i obracała się z kierunkiem ciała (panel przodem do światła → szeroki
  cień, bokiem → skrawek). Piesi w mapie cienia słońca/księżyca i w atlasie lamp to teraz **modele 3D**, tak jak
  auta od tury 159: nowy `PortModels3DDraw::PedShadow` (`BeginPedShadowCapture` / `CapturePedShadow` /
  `CommitPedShadows` / `ClearPedShadows` / `PedShadowCount` / `DrawPedShadows`), a `HideSprite` w top-downie dla
  `Char` z modelem (`FindPedByOrdinal`) zapisuje model, pozycję, kąt, kolory i chód (`PedGait`; `AddPedLying` dla
  leżących). `TopDownLighting` rysuje je w obu przebiegach cienia (z `GL_CULL_FACE` + `GL_FRONT`), dołącza ich hash
  do wykrywania zmian casterów, a `TDSHADOWDBG` dopisuje `peds N`. Karty zostały dla obiektów i pieszych bez modelu,
  a każda karta „patrzy na słońce" (`Card::mFacesSun`, `CardDirection`); hash kart liczy pola zamiast surowych
  bajtów (padding). Weryfikacja: 171.5,114.5 o 21:18 — cienie pieszych długie, ciągłe i płynne; 13:00 i TPP bez
  zmian.
- **Kamera TPP krąży wokół stojącej postaci (GTA SA).** W `PedControls` (`port/src/twin_stick.cpp`) w widoku 3D
  stojąc bez ataku ciało dostawało `facing = tppFacing`, więc obracało się razem z kamerą i mysz nigdy nie okrążała
  postaci. Teraz stojąc (bez ruchu i bez ataku) ciało trzyma własne `mRotation` — mysz okrąża je dookoła; dopiero
  atak (`aiming`) obraca je do celownika (kierunek kamery). W marszu bez zmian. Sprawdzone API (`yaw` 0 / 1,57 /
  3,14 / 4,71 przy stojącym w TPP: twarz / profil / plecy / profil) oraz `REG2_3D_WALKTEST` (w chodzie ciało idzie
  za kamerą). Build Windows: przepis w README-3D.md (MSYS2 clang64).

**Tura 246 — model broni w dłoni postaci (gracz i NPC), animacja pieszych w miejscu zamiast zamrożenia.**

- **Broń w rękach (zgłoszenie: „postacie mają wyciągniętą rękę a nic nie trzymają").** Piesi z bronią dostawali
  pozę ramienia, ale w dłoni nic nie było. Teraz jest model 3D przypięty do kości `Hand.R`:
  - `tools/blender/build_weapon.py` (Blender headless) buduje cztery bryły w pozie restowej riga pieszego (dłoń w
    `(-0,062, 0,164, 0)` w osiach glTF, lufa wzdłuż `-Y`, przód postaci `-Z`): `assets/models/weapons/wpn_0.glb`
    pistolet, `wpn_1.glb` broń długa (SMG/strzelba/rakieta/miotacz), `wpn_2.glb` butelka (molotow), `wpn_3.glb`
    granat. Materiały: `wpn_metal`, `wpn_dark`, `wpn_grip`, `wpn_wood`, `wpn_bottle`, `wpn_rag`, `wpn_grenade`.
  - `models3d.cpp`: `wpn_` → `mKind = 6`, nowe `FindWeapon(variant)`; `models3d_draw.hpp`: `Instance::mWeaponModel`
    i nowy argument `AddPed(..., int weaponModel = -1)`.
  - `models3d_draw.cpp`: shader modeli ma `uAttach` + `uAttachMatrix` — w gałęzi `uAttach` wierzchołki idą macierzą
    `uAttachMatrix * aPos` (normalna `mat3`) zamiast skinningu. `BuildBones` wypisuje dodatkowo macierz kości
    `Hand.R` (to samo `pose × inverseBind`, więc broń zbudowana w pozie restowej trafia w pięść i idzie z ramieniem).
    Po pętli meshy pieszego (`mKind == 1`, `mWeaponModel >= 0`, nie leżący) rysowany jest model broni tym samym
    programem: kolory z materiałów, bez tekstur (`uHasTexture = 0`, `uPlanTex = 0`), `wpn_metal` z `uSpecStrength`
    0,55 / `uShininess` 72. Ta sama ścieżka obsługuje przebiegi cienia i lamp, więc broń rzuca cień.
  - `frame3d.cpp` (`HideSprite`): wariant broni z `Ped::mSelectedWeapon->GetWeaponType()` (pistolet/shocker/
    silence_smg/dual_pistol → 0; smg/shotgun/rocket/flamethrower/electro_batton → 1; molotow → 2; granat → 3).
- **Animacja w miejscu (zgłoszenie: „animacje postaci w tpp czasem się zawieszają").** Przyczyna znaleziona na
  ścianie: `PedGait` liczył fazę z przebytej drogi, a gra trzyma ciało w `Char_Anim_state::Walking_0`/`Running_1`
  także wtedy, gdy ono nie może iść (ściana, obrót w miejscu) — własny sprite gry dalej miga klatkami, a model stał
  w połowie kroku z `swing 0` na zawsze (log `REG2_3D_PEDSYNC`: `gait phase 53.39 swing 0.00` przez cały czas
  trzymania kierunku w ścianę). Poprawka: `PedGait` dostaje `Char::mAnimationState` i przy stanie chodu/biegu bez
  przebytej drogi (`amp < 0.35`) tyka krok w miejscu na kadencji klatek gry — chód 8 × 0,1 s (0,8 s), bieg
  8 × 1/15 s — z `amp` 0,45 (chód) / 0,80 (bieg); faza dalej jest sumowana, więc przejście z „w miejscu" w ruch
  nie skacze. Ta sama ścieżka karmi cienie pieszych w top-downie (`PedShadow`).
- **Weryfikacja.** `sh tools/build3d.sh`: `98 models, 383219 triangles, 0 failed` (94 + 4 bronie). TPP `wil` 12:00 i
  22:00: pistolet w dłoni w pozie „u biodra" (widok z boku) i w wyciągniętej ręce przy celowaniu (widok z tyłu i z
  góry), SMG oburącz poziomo, butelka w dłoni; `REG2_3D_GIVEWEAPON=0/1/4`. Ściana (kierunek trzymany 4,5 s, pozycja
  bez zmian 163.78,139.79): 4 zrzuty co 0,18 s — ramiona i nogi w ruchu, po puszczeniu klawisza `swing 0.00` i
  postawa stojąca. Top-down 2D bez zmian i bez błędów; analiza 12 pieszych z logu `REG2_3D_PEDSYNC` (2502 klatki):
  żadna postać nie stoi z fazą w miejscu przy `swing > 0.15` poza wygaszaniem `swing` po zatrzymaniu.

**Turn 247 — traffic lights without the post and with larger lenses; GPU pegged at 100%: leftover hidden instance and half-refresh pacing.**

- **Traffic light pole (reported from a screenshot: the signal stands on a pole in the middle of the street).**
  `TrafficLight::Init` puts the signal objects two cells up (`zpos + 2`) because the game's sprite is a housing
  hanging on the overhead gantry, but `obj_170.glb` also carried a post reaching two cells down to the street
  (plus a plinth) — so every gantry signal grew a pole into the road. `tools/blender/build_traffic_light.py` now
  builds the housing alone: cabinet, top cap, inset panel, visor, lens band, bottom lip, back mounting plate —
  276 triangles (was 336). The lenses are bigger: radius 0.030 → 0.042 (nearly touching at the sprite's 0.09375
  pitch), the lens band grew to `y = 0.012…0.112` to hold them, and the lit lamp (`obj_255.glb`) went from
  0.74 R / 0.86 R to 0.86 R / 1.02 R, its front disc now slightly larger than the bezel. Verified in `wil` at the
  signal 171,118 (z 4.0): night 21:11 — the box with three large lenses (red lit) on the gantry beam and nothing
  below it; day 13:00 the same mesh, `98 models, 383159 triangles, 0 failed`.
- **GPU at 100% (`card1` busy 100% for 95 minutes).** Two causes, both fixed/found:
  1. A leftover hidden test instance (`reg2` started by the earlier automated test at 20:02, `REG2_3D_HIDDEN=1`,
     API 4599) was still running: 99% of one CPU core and 99–100% GPU busy. Killed; the card dropped to 18%
     (desktop) at once. Every measurement in that hour was taken next to it and was wrong for that reason.
  2. `frame_loop.cpp` paced a frame at `sLastPresent + refreshNs / 2` — half a refresh, the headroom meant for a
     swap that waits for the vblank. With `port_max_fps = 0` (unlimited, the setting the game is played with) and
     `port_vsync = 1`, a window that does not wait for vblank (hidden, minimised — `SDL_GL_SwapWindow` returns at
     once) got two frames per refresh: measured 288 fps hidden against 144 fps on screen. `Next` now measures the
     frame from handing out `kDraw` to the next call (`sDrawReturnNs`): a frame that comes back in less than 3/4
     of a refresh period marks the swap as not waiting (`sSwapWaits`), and `due`/`DrawDue` then use a full
     refresh period. Measured after the fix: hidden 144 fps (day and night), on screen 144 fps (2560×1440
     fullscreen, the registry the game is played with), GPU 45–55% by day and ~70% at night. A/B on that build
     (day, GPU busy average): base 45–53%, `gl_msaa = 0` 49% (no difference — not the cost), `NOLAMPSHADOW` 45%,
     `NOPOST` 47%, `NOSHADOWS` 35%; `[prof]` day: passes 1.03 ms (near shadow 0.27, reflection 0.26, world 0.31,
     models 0.18), night: passes 2.64 ms (lamp shadows 1.37).
