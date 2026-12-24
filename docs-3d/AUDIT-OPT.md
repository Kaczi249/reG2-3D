# Audyt wydajności: CPU / GPU / RAM i wstępny plan optymalizacji (turn 785)

Stan na 24.12.2026, bazowy commit `t784`. Audyt bez zmian w kodzie gry — tylko pomiary i plan.
Pełna lista punktów do wykonania jest na końcu („Plan”); otwarte pytania na samym końcu.

## 1. Pomiar wyjściowy

Maszyna: Ryzen 9 9950X3D (32 wątki), AMD (Mesa radesoni/radv), build `release/release-linux/reG23D` z 21:37 (t783),
ukryty bieg z `REG2_3D_API`, `REG2_3D_PROF=1`, `REG2_3D_STATS=1`, `REG2_3D_VKGPU=1`, `REG2_3D_FRAMELOG`.
Scena: `bil`, `tp 44.5 102`, `view tpp`, `yaw 0`, `pitch -0.06`, `dist 4`, 2560×1440, `hour 12` (dzień) i `hour 22`
(noc), pogoda czysta.

**Uwaga do pomiarów:** na maszynie wisiały 3–4 ukryte instancje `reG23D` z poprzednich sesji (10 h, ~200–270 % CPU
łącznie, ~2 GB RSS, GPU 71 %). Kontencja GPU zaniżyła pomiary oczekiwania (`wait` w Vulkanie, czasy passów GL
zależnych od sterownika). Czas CPU per klatka (`/proc/PID/stat`) i `[prof]` są miarodajne; GPU liczone ze znaczników
`REG2_3D_VKGPU` (Vulkan), nie z wall-clock.

| miara | OpenGL (domyślny `RENDERER`) | Vulkan (`REG2_3D_VULKAN=1`) |
| --- | --- | --- |
| dzień 12 h: `[prof]` period / present | 14,6 ms / 11,7–12,1 ms | — |
| dzień 12 h: `[prof]` passes razem | **11,6–12,0 ms**: models 4,3–4,7, near shadow 1,8–2,0, reflection 1,3–1,5, world 0,44–0,51 | — |
| dzień 12 h: GPU (znaczniki) | — | **2,1 ms**: sky+world 1,68, models 0,15, post 0,19, copy 0,04 |
| noc 22 h: `[prof]` passes razem | **11,5–12,2 ms**: lamp shadows 3,6–3,8, models 4,1–4,7, near shadow 1,7–2,0, reflection 1,3–1,5, world 0,5 | — |
| noc 22 h: GPU (znaczniki) | — | **2,6 ms**: sky+world 2,18, models 0,20, post 0,21, copy 0,04 |
| FPS (z vsync / kontencją) | 93 dzień, 68 noc | 51 |
| **CPU na klatkę** (proces, user+sys) | **9,35 ms dzień, 15,1 ms noc** | **4,96 ms dzień** |
| `[render3d] stats` | 1895 batchy/klatkę (9866 w poziomie), 741–758 instancji, 3026–5098 drawów, 7783–13220 uniformów/klatkę; `up 0`, `plan 0,01 ms` | capture modeli ~0,3 ms |
| RAM (RSS / VmHWM) | 518 MB (`RssAnon` 444 MB, `heap` 281 MB) | 518 MB |
| VRAM na instancję (szacunek z rozmiarów) | ~800 MB | ~850 MB (zmierzone 8,7 GB / 5 instancji) |

To znaczy, że na desktopie **wąskim gardłem jest CPU** (domyślny GL), a GPU jest wypełniane w 2–3 ms. Pamięć to
głównie mapy cieni (VRAM) i kopie CPU świata + mapka (RAM).

## 2. Audyt — CPU

### 2.1. OpenGL: draw calls modeli — 4,3–4,7 ms/klatkę (największa pozycja)

`port/3D/models3d_draw.cpp:8770` `Draw` — pętla po instancjach i po każdym meshu modelu: `glBindVertexArray` +
~30 `ModelUniform*` + `glDrawElements` na mesh (`sStatDraws`/`sStatUniforms`, linie 351–353). W scenie testowej
741–758 instancji daje **3026–5098 drawów** i 7783–13220 uniformów na klatkę (średnio ~6,7 drawu na instancję —
mesh albo materiał). Uniformy są już deduplikowane (`KeepUniform`, linia 363), więc koszt to same wywołania
sterownika (na Mesie ~0,5–1 µs na draw). W trybie Vulkan-only ta sama scena kosztuje 0,3 ms (capture, bez GL).
Dodatkowo `FindSpriteEntry` (`models3d_draw.cpp:3767`), `FindSpriteTexture` (2876) i kilka innych wyszukiwań
skanują **liniowo** `sSpriteTextures` (wektor rośnie przez całą sesję, `push_back` w 5887/5988, czyszczony tylko w
`ResetLevel`) — to ten sam problem, który turn 689 naprawił w `vk_models.cpp` (hash mapa obok wektora).
Ten sam wektor trzyma na stałe `mSource`, `mPaintSource`, `mRimSource`, `mEndSource`, `mClassSource` dla każdego
napotkanego sprite'a (RAM rośnie z czasem sesji, brak eviction).

### 2.2. OpenGL: cienie lamp — 3,6–6,0 ms/klatkę nocą (drugie miejsce)

`port/3D/frame3d.cpp:10889` pętla slotów: do 16 slotów (`kLampShadowSlots`), każdy to pełny pass świata + modeli
(`PortWorld3D::Draw` + `PortModels3DDraw::Draw`) do kafelka 1024². Cache kafelka (pozycja + `ShadowCasterHash`) i
culling widoczności (`SphereInCameraView`) istnieją, ale gdy na ulicy ruszają się samochody/ludzie, hash casterów
zmienia się co klatkę → przerysowanie. Procedura `VKLAMPPERIOD=4` (slot-stagger, każdy slot co 4. klatki) działa
**tylko** na ścieżce Vulkan (`PortPass3D::ModelCaptureArmed()`, `frame3d.cpp` w pętli lamp) — GL jej nie ma.
Do tego w każdym passie `PortWorld3D::Draw` (`world3d.cpp:3653`) iteruje **wszystkie 9866 batchy** (test sfery
z `shadowReach`), 16 razy na klatkę = ~158 tys. testów, mimo że w zasięgu lampy jest kilkadziesiąt batchy.

### 2.3. OpenGL: bliska kaskada cienia — 1,7–2,0 ms/klatkę

`frame3d.cpp:10867` `BeginShadowNear`: mapa 8192² na pudełko 32 komórki (64 komórki w poprzek, 0,78 cm/texel),
przerysowywana, gdy zmieni się pudełko, słońce, świat albo **hash casterów** (`ShadowCasterHash`, liczony co
klatkę po całym zasięgu) — a hash zmienia się, gdy tylko ruszy się dowolny ped/samochód (animacja). W cichym
miejscu (bez ruchu) pass jest pomijany (cache działa).

### 2.4. OpenGL: odbicie wody — 1,3–2,5 ms/klatkę

`frame3d.cpp:10996` — cała druga scena (świat + modele) do celu **pełnej rozdzielczości** (`pass3d.cpp:1041`,
`reflectW/reflectH`), ilekroć widoczna jest woda albo kałuże (`puddleSeen = WeatherWet() > 0.04`). Wersja
Vulkan rysuje odbicie do celu **pół rozdzielczości** (`EnsureReflectTarget`, `vk3d.cpp:551`). Kopia odbicia jest
już rozmywana 5-tapowo i wyginana falami.

### 2.5. Vulkan: narzut CPU

CPU 4,96 ms/klatkę: reflection shot build 1,1–1,4 ms, colour shot build 0,46–0,77 ms, reszta to capture ~3 ms
(reflection 1,2, near shadow 0,67, models 0,3) + logika/2D ~0,5 ms. Każda klatka kończy się `vkQueueWaitIdle`
(`vk3d.cpp:6871`) — CPU czeka na GPU (na czystej maszynie ~2 ms; tutaj 16 ms z kontencji). Podwójne buforowanie
(ogrodzenie/fence, dwa obrazki shared frame) pozwoliłoby nagrywać klatkę N+1, gdy GPU liczy N.

### 2.6. Co jest już dobre (nie ruszać)

- Świat: klastrowanie 32 komórki (desktop) / 64 (Android, `REG2_3D_CLUSTER` — batchy 9866 → 5178, w klatce
  1895 → 884), culling frustum po 8 rogach + opcjonalny occlusion, program depth-only do cieni
  (`world3d.cpp:3653`), śledzenie ostatniej tekstury/uniformu.
- Cache: daleka mapa cienia wg snapu pudełka, bliska wg hasha casterów, lampowa wg slotu, odbicie tylko przy
  widocznej wodzie, `sWorldMapBuilt` (mapka raz na poziom).
- Uploady sprite'ów: `up 0` w stanie ustalonym; plan modeli 0,01 ms; logika 0,2 ms; 2D/HUD w TPP 0,3–0,5 ms.
- Ekran Android: 0,4 render scale, adaptacja 32/24 ms, mniejsze mapy cieni — zostaje.

## 3. Audyt — GPU (wypełnienie, znaczniki 2–2,6 ms)

### 3.1. Niebo: pełnoekranowy raymarch chmur przed geometrią (overdraw)

`pass3d.cpp:2578` `Begin()` rysuje niebo (16 kroków × 5 oktaw + light march, `sky.frag.glsl:302–312`) na cały
ekran z wyłączonym testem głębi, **zanim** świat i modele przykryją większość pikseli. Vulkan tak samo
(`vk3d.cpp:6525` „The sky first”). W TPP świat zakrywa typowo 50–70 % ekranu → większość marżu chmur idzie w
kosz. Rysowanie nieba **po** geometrii nieprzezroczystej z testem głębi `== 1` (czysty daleki plan) daje obraz
identyczny co do piksela (niebo jest tłem), a marż liczy tylko odsłonięte piksele.

### 3.2. Cienie: rozmiary map i liczba tapów

Desktop: daleka 8192², bliska 8192², atlas lamp 4096² (16 kafelków 1024²). Vulkan trzyma je jako `D32_SFLOAT`
(`vk3d.cpp:1549`): **2×268 MB + 67 MB = 604 MB VRAM**; GL `DEPTH_COMPONENT24` to samo ~537 + 67 MB. Wypełnienie:
12 tapów Vogel na kaskadę (`core.glsl:434` `ShadowTaps`) — wcześnie wyjście jest już zrobione (waga bliskiej
kaskady decyduje, czy daleka jest próbkowana, `SceneShadow`, linia 503). Kolejne potencjalne oszczędności:
- bliska 8192 → 4096 (0,78 → 1,56 cm/texel), daleka 8192 → 4096 (6,8 → 13,7 cm), kafelek lampy 1024 → 512:
  VRAM 604 → ~150 MB, wypełnienie cieni ×2 mniej — **decyzja po pomiarze A/B zrzutów**, bo to zmiana jakości
  (promień PCF rośnie 2×);
- cienie chmur: `SceneCloudShadow` (`core.glsl:599`) liczy 3 oktawy szumu (12 sin/fract) **na każdy piksel w
  słońcu** przy zachmurzeniu — można raz na klatkę policzyć małą teksturę 2D (ta sama funkcja) i próbkować 1 tap.

### 3.3. Kolejność rysowania świata

Batche świata są rysowane w kolejności mapy (`world3d.cpp`), nie od najbliższego → early-z odrzuca mało.
Sort widocznych batchy po `nearest` (frustum już liczy `nearest`) to ~1000 elementów na klatkę i mniej
wypełnienia na ścianach za ścianami.

### 3.4. Odblask / post

Post 0,19 ms (Vulkan) — bez zmian. Odbicie: patrz 2.4 (GL pełna rozdzielczość).

## 4. Audyt — RAM / VRAM

Zmierzone: RSS 518 MB, `heap` pole 281 MB. Rozmiary z kodu (bytes/różnicowe) i logu bake'u:

| pozycja | gdzie | rozmiar | kto płaci |
| --- | --- | --- | --- |
| `sBatchVerts` — kopia CPU 1 056 123 wierzchołków × 36 B | `world3d.cpp:173`, 2608 | **38,0 MB** | desktop **zawsze**, także GL (`VulkanRetainOn`, `options3d.cpp:64`) |
| `sPickTris` — `RawTriangle` 80 B × 358 045 | `world3d.cpp:167`, 1400 | **28,6 MB** | zawsze (od t778 mapka czyta je przez `MapTriangleAt`) |
| `sVulkanTilePixels` + bump — 992 kafle × 80×80×4 B × 2 | `world3d.cpp:186–190` | **50,8 MB** | desktop zawsze (`VulkanRetainOn`), także GL |
| mapka: 2 × 2048² × 4 B (baza + tint) | `minimap_internal.hpp:80` | **33,6 MB** | po otwarciu MAP (t783: 134 → 34 MB) |
| cienie VRAM: 2 × 8192² + 4096² × 4 B | `pass3d.cpp:84/321/384`, `vk3d.cpp:1549` | **604 MB (Vk) / 537 + 67 MB (GL)** | zawsze |
| GL VBO świata 38 MB + tekstury kafli (80², mipy) ~51–68 MB | `world3d.cpp:2850–2860`, 2690 | **~90–106 MB GPU** | **także w trybie Vulkan** (nieużywane przez VulkanOnly) |
| Vulkan: VkBuffer świata ~40 MB + tekstury kafli 51 MB | `vk3d.cpp` | ~91 MB GPU | tryb Vulkan |

Razem **kopia CPU świata + pick + kafle = ~117 MB** to niemal połowa `heap` — i na domyślnej ścieżce GL prawie
w całości leży bezczynnie. Uwaga: `VulkanRetain` (desktop) jest włączony zawsze po to, żeby przełączenie
`RENDERER` w menu nie wymagało przeładowania poziomu (turn 353) — trzeba wybrać: re-bake przy przełączniku
albo leniwy retain.

## 5. Wstępny plan (kolejność wg stosunku zysk / ryzyko)

Każdy punkt: zmiana + miara + sprawdzenie „obraz bez zmian” (zrzut przed/po, mean diff; dla etapów 1, 3.1–3.3
i 4 oczekiwane ~0).

### Etap 0 — przyrządy (1 tura, bez wpływu na gracza)

- `REG2_3D_MEM=1` (i komenda API `mem`): raz na poziom wypisać rozmiary: RSS, `sBatchVerts`, `sPickTris`, kafle
  + bump, `sSpriteTextures` (liczba wpisów i bajty), mapka, mapy cieni; w `state`/`mem` na żądanie.
- `[prof]`: dopisać czas `wait` Vulkan (osobno od roboty CPU) i liczbę batchy w każdym passie.
- Ustalić harness A/B: te same 2 sceny (dzień 12 h i noc 22 h, TPP i top-down), GL i Vulkan, zrzut + diff.

### Etap 1 — RAM bez zmiany obrazu (duży, pewny zysk)

1. **Kopie CPU świata tylko gdy `RENDERER = VULKAN`** (`options3d.cpp` `ComputeState`, `sVulkanRetain =
   selected` na desktopie): domyślny GL odzyskuje **~89 MB** (`sBatchVerts` 38 + kafle/bump 51). Przełączenie
   w menu: przebudowa świata (`ResetLevel` + `BakeWorld`) albo retain na żądanie przy pierwszym wejściu w Vulkan.
2. **`sPickTris` 28,6 MB**: po `BuildWorldMap` (raz na poziom, `frame3d.cpp:5196`) zwolnić, gdy nie ma
   `REG2_3D_PICK` ani debug menu; w `PickAt` (debug/api) trzymać wariant kompaktowy (mWorld + texel + indeks
   tekstury, ~44 B) albo przebudowywać na żądanie. Cel: −20…28 MB.
3. **Vulkan-only: nie budować GL VBO ani tekstur kafli świata** (`world3d.cpp` `Build`) — tylko leniwie przy
   powrocie do GL; **−~106 MB VRAM** w trybie Vulkan.
4. **Mapka: jeden obraz zamiast dwóch** (tint w shaderze/prezencie zamiast drugiej kopii) — **−17 MB** przy
   otwartym MAP.
5. **Sprite'y: hash mapa obok `sSpriteTextures` + limit/eviction** (`models3d_draw.cpp:3767`, 2876) — RAM po
   długiej sesji i szybszy lookup (patrz 2.1).
6. (opcjonalnie) po uploadzie do Vulkan zwalniać kopie CPU kafli (−51 MB) z odbudową przy re-bake'u poziomu.

### Etap 2 — CPU (głównie domyślny GL; cel: 9,4 → ~4–5 ms dzień, 15 → ~6–7 ms noc)

1. **Cienie lamp** (3,6–6,0 ms noc): przenieść `VKLAMPPERIOD` (stagger 4) na ścieżkę GL; indeks przestrzenny
   batchy po klastrach (lista batchy na klastr 32/64 komórki) zamiast iteracji 9866 w każdym z 16 passów;
   aktywne sloty wg widoczności/istotności kałuży. Cel: ~1 ms.
2. **Draw calls modeli GL** (4,3–4,7 ms): (a) hash mapa sprite'ów; (b) grupowanie po (model, mesh) + instancing
   (`glDrawElementsInstanced`) albo mniej zmian VAO; (c) policzyć, czy na Windows (RX 9070 XT, turn 689: GL
   6,8 ms) to samo — jeśli tak, to główny cel.
3. **Bliska kaskada** (1,7–2,0 ms): partial redraw (scissor po bounding boxach ruszonych casterów) albo
   oddzielenie warstwy „świat” (cache) od „dynamiczne castery”; w pierwszej kolejności policzyć koszt samego
   hash-a i cullingu (indeks klastrowy z p. 1).
4. **Odbicie GL** (1,3–2,5 ms): cel 1/2 rozdzielczości (jak Vulkan `EnsureReflectTarget`) i mniejszy zasięg
   (`reflectReach2`); −wypełnienie, −14 MB.
5. **Vulkan**: nagrywanie klatki N+1 przed czekaniem na N (fence, 2 obrazy shared frame) — mniejszy czas
   klatki, bez zmiany CPU roboty; potem przycięcie reflection shot build (1,1–1,4 ms).
6. Pytanie do użytkownika: czy **domyślny `RENDERER = VULKAN` na desktopie** (gdy `Init()` się uda, z
   fallbackiem GL) jest do przyjęcia — zmierzone 4,96 ms CPU vs 9,35 ms i GPU 2,1 ms.

### Etap 3 — GPU (jakość bez zmian)

1. **Niebo po geometrii nieprzezroczystej** z testem głębi == daleki plan (GL: `pass3d.cpp:2578` rozdzielić na
   clear + późniejszy draw; Vulkan: przenieść `mSkyPipeline` z `vk3d.cpp:6525` za świat/cut-out, przed modele).
2. **Sort batchy świata od najbliższego** (early-z).
3. **Cień chmur jako mała tekstura 2D na klatkę** (ta sama funkcja `SceneCloudDensity`) zamiast 3 oktaw na piksel.
4. **A/B rozmiary map cieni** (patrz 3.2) — jeśli diff na zrzutach i oko są do przyjęcia: VRAM 604 → ~150 MB,
   wypełnienie cieni ×2 mniej.
5. (później) PCF 12 → 8 tapów w dalekiej kaskadzie tylko jeśli diff < próg.

### Etap 4 — stan gry (zero zmiany obrazu)

1. **Pauza**: tło jest nieprzezroczyste (`pause_menu_gta2.cpp:133` `kBackdropShade = 0xFF303030`, rysowane na
   cały ekran w `DrawBackdrop:157`) → w `PresentTpp` pomijać passy 3D, gdy `PortPauseMenu::IsOpen()` i tło jest
   wczytane. Zero zmiany obrazu (sprawdzić zrzutem), duży zysk, gdy gracz siedzi w menu/na mapie.
2. **Okno zminimalizowane / brak fokusa**: pomijać 3D (opcja), opcjonalny limit FPS.
3. **Sprzątanie po sesjach testowych**: zatrzymać 3 zaległe instancje (10 h, ~200 % CPU, 1,5 GB RAM) i ograniczyć
   log testowy (`REG2_3D_TESTPED` loguje co klatkę z `fflush` — `log` ma 280 MB / 105 mln linii).

## 6. Sposób weryfikacji (dla każdego etapu)

- przed/po: `REG2_3D_PROF=1` + `REG2_3D_FRAMELOG`, `REG2_3D_STATS=1`, `REG2_3D_VKGPU=1`, CPU ms/klatkę z
  `/proc/PID/stat`, RSS z `/proc/PID/status`, `REG2_3D_MEM`, zrzuty ekranu i mean diff.
- ukryty bieg z `REG2_3D_API` na porcie wolnym (nie 4599 — bywa zajęty przez zaległe sesje), sprzątać po sobie
  (`gameapi.py quit`).
- warunek akceptacji etapów „bez zmiany obrazu”: diff zrzutów ≤ 1/255 na średniej; etapy zmieniające jakość
  (3.4, rozmiar bliskiej mapy) — osobna decyzja po zrzutach.

## 7. Otwarte pytania

1. Czy `RENDERER = VULKAN` może być domyślny na desktopie (z automatycznym fallbackiem GL)?
2. Czy zmiana `RENDERER` w menu może przebudować świat (zamiast trzymać ~89 MB kopii CPU bezczynnie)?
3. Czy testujemy mniejsze mapy cieni (8192 → 4096) i wpuszczamy wynik tylko przy niewidocznej różnicy?
