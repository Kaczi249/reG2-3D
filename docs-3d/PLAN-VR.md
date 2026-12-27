# PLAN-VR: pełna wersja PCVR reG2-3D

Stan na 2026-12-28. To jest plan: nic z niego nie jest jeszcze zrobione. Liczby pochodzą z kodu, dokumentacji i plików
`.glb` w drzewie roboczym z tego dnia. Czego nie udało się potwierdzić, zebrane jest w §10.

## 1. Ustalenia

Decyzje użytkownika:

- **PCVR.** Gra działa na komputerze, Quest 3 służy jako gogle i kontrolery. Samodzielne APK na Questa jest poza zakresem.
- **Pełny VR z widokiem z oczu postaci**, pieszo i w aucie.
- **Maksymalna jakość broni, rąk i wnętrz pojazdów.**
- **Pociski lecą jak w grze**: ta sama prędkość, zasięg i kolizje.
- **Przeładowanie i magazynki powstają od zera**, bo gra ich nie ma.

Założenia przyjęte w planie:

- Domyślne jest **przeładowanie ręczne**. Uproszczone i automatyczne są opcjami.
- Logika gry zostaje bez zmian: 30 kroków na sekundę, te same misje, zapisy i AI.
- Tylko jeden gracz. Gra sieciowa przesyła wejście jako 32 bity na gracza i nie ma tam miejsca na pozy rąk.
- Renderer OpenGL (§3.2).

Największe ryzyka: nakład pracy na modele, choroba symulatorowa przy jeździe i dopasowanie celowania w 3D do pocisków,
które w grze lecą po płaszczyźnie.

## 2. Co już mamy

| Element | Stan | Znaczenie dla VR |
| --- | --- | --- |
| Świat 3D | cała mapa jako geometria, oświetlenie, pogoda, cienie | da się oglądać z dowolnego punktu |
| Skala | postać ma 0,422 komórki, czyli **1 komórka ≈ 4,15 m** przy wzroście 1,75 m | auto 000 ma 4,0 × 2,05 × 1,6 m, skala jest wiarygodna |
| Płynność | logika 30 Hz, klatki pośrednie liczy `port/src/interpolation.cpp` | 90–120 Hz bez ruszania logiki |
| Projekcja | `ProjectWorld` w `port/3D/shader/camera.glsl` | jedno główne miejsce na projekcję oka |
| Strzał w 3D | `port/src/shot3d.cpp` nadaje pociskowi gracza wznoszenie, `ShotAngle` kierunek | cel można podać z lufy zamiast z kamery |
| Wejście analogowe | `port_TwinStickInput`, `port_PadVehicleInput` | gotowe miejsca na gałki i kierownicę |
| Koło broni i radia, wibracje | `weapon_wheel`, `radio_dial`, `rumble`, `haptics` | do ponownego użycia |
| Dźwięk przestrzenny | `UpdateSoundListener` w `port/3D/frame3d.cpp` | wystarczy podać pozę głowy |
| Kotwice kokpitu | **65 z 83 pojazdów** ma pozycję oczu, siedzeń i kierownicy (`extras.cockpit`) | gra ich jeszcze nie czyta |

## 3. Czego brakuje

### 3.1 Kamera i pętla klatki

- Jest kamera zza pleców i widok z maski. Nie ma widoku z oczu postaci.
- Kamera zna tylko **symetryczny** kąt widzenia. Oko w goglach ma asymetryczny, więc trzeba zmienić `ProjectWorld`,
  niebo, odcinanie niewidocznych obiektów i postproces.
- `PresentTpp()` naraz aktualizuje stan (chód, zanikanie, zegary) i rysuje. Dwa wywołania na klatkę przyspieszyłyby
  animacje. Trzeba oddzielić „raz na klatkę” od „raz na oko”.
- Tempo wyznacza dziś vsync okna, a w VR musi je wyznaczać `xrWaitFrame`.
- W pauzie gra pomija rysowanie 3D. Do gogli obraz musi iść zawsze.
- Obraz świata spóźnia się do jednego kroku (33 ms) przez interpolację. **Głowa i ręce nie mogą przez nią przechodzić.**

### 3.2 Renderer

| | OpenGL | Vulkan |
| --- | --- | --- |
| Zależności | samodzielny | listy rysowania zbiera przebieg pętli OpenGL |
| Oddanie obrazu | wprost | przez pamięć procesora, z czekaniem po każdym ujęciu |
| Wygładzanie MSAA | do dodania | do dodania, dziś jedna próbka na piksel |

**VR powstaje na OpenGL.** Vulkan wymagałby najpierw uniezależnienia od OpenGL, a jego dodatek (śledzenie promieni w
cieniowaniu otoczenia) nie jest wart tego kosztu na starcie. Decyzję sprawdzamy pomiarem na koniec etapu 2.

SDL ma własną obsługę OpenXR, ale tylko przez SDL GPU API, którego gra nie używa. Bierzemy loader Khronosa.

### 3.3 Materiały: warunek maksymalnej jakości

To największa luka jakościowa. Dzisiejsze modele nie mają własnych tekstur w plikach. Shader dobiera kolor po
**nazwie materiału** i nakłada wspólne tekstury drobnych detali. Nie obsługuje:

- map normalnych ani stycznych;
- osobnych map chropowatości, metaliczności i zacienienia;
- ruchomych części jako osobnych węzłów (wyjątkiem są drzwi i wieżyczki, rozpoznawane po nazwie materiału).

Samo zagęszczenie siatki nie da więc wyglądu dobrej gry VR. Potrzebna jest osobna ścieżka „modeli z bliska” (etap 4).

### 3.4 Dłonie

- Obecna dłoń ma ok. 2 000 trójkątów i jest **wymodelowana jako pięść na uchwycie**.
- Palec ma 2 kości, a OpenXR opisuje dłoń 26 punktami.
- Shader ma limit 48 kości na model, a szkielet postaci zajmuje 47. **Dłonie VR muszą być osobnym modelem.**

### 3.5 Bronie i strzelanie

- 11 modeli po 1 330–7 101 trójkątów, każdy to **jedna nieruchoma bryła** bez zamka, spustu i magazynka.
- **Gra nie zna magazynka, komory ani przeładowania.** Jest jeden licznik `mAmmo` na broń. `mReloadTimer` mimo nazwy
  to tylko odstęp między strzałami.
- Pocisk leci 0,2 komórki na krok przez 25 kroków: **ok. 25 m/s na ok. 21 m**. W pierwszej osobie będzie go widać
  w locie i trzeba będzie brać poprawkę na ruch celu. Tak ma zostać.
- Pudełko trafienia przechodnia ma 0,25 komórki wysokości, czyli **ok. 1 m od stóp**. Pocisk wycelowany w głowę
  mógłby przelecieć nad celem (rozwiązanie w §5.4).

### 3.6 Wnętrza samochodów

- Kabina to siedzenia, deska, kierownica i podsufitka: 836–4 089 trójkątów. 63 kabiny są ukryte za
  **nieprzezroczystą szybą**.
- Kierownica ma ok. 20 cm średnicy, a powinna mieć ok. 37 cm.
- Pozycje oczu wyznaczyła reguła, więc każde auto trzeba obejrzeć osobno.
- Kotwic nie mają: 006, 054, 055, 059, 060, 061, 065, 066 oraz 072–081 (w tym wraki).

## 4. Rozgrywka i sterowanie

| Temat | Rozwiązanie |
| --- | --- |
| Ciało | na początek dłonie i przedramiona; tułów i nogi widoczne przy patrzeniu w dół w etapie 8 |
| Ruch pieszo | lewa gałka, kierunek od głowy lub kontrolera |
| Obrót | skokowy lub płynny, do wyboru |
| Celowanie | z lufy trzymanej broni i prawdziwych przyrządów celowniczych; asysta i naprowadzanie pocisków wyłączone |
| Noszenie broni | kabura na biodrze, broń długa na plecach, granaty na pasie; koło broni jako zapas |
| Wsiadanie | chwyt za klamkę lub przycisk, krótkie wygaszenie, gracz siedzi w fotelu |
| Potrącenie, śmierć | kamera nie leci z ciałem: wygaszenie albo stabilny widok |
| HUD | zegarek na nadgarstku: zdrowie, pieniądze, poszukiwania, radar; w aucie także deska |
| Amunicja | widoczna w magazynku i na zegarku, bez napisów w powietrzu |
| Menu, mapa, dialogi | panel w świecie, obsługa promieniem |

| Wejście (Touch Plus) | Pieszo | W aucie |
| --- | --- | --- |
| Lewa gałka | ruch; wciśnięcie: sprint | skręt, gdy ręka nie trzyma kierownicy |
| Prawa gałka | obrót; w dół: skok | zmiana stacji |
| Prawy spust | strzał, z pustą ręką cios | gaz |
| Lewy spust | strzał z broni w lewej ręce | hamulec / wsteczny |
| Chwyty | broń, magazynek, zamek, druga ręka | kierownica, klamka, radio |
| A | użyj / wsiądź | wysiądź |
| B | wyrzucenie magazynka; przytrzymanie: koło broni | broń auta |
| X | działanie specjalne | klakson, syrena |
| Y | mapa | hamulec ręczny |
| Menu (lewy) | pauza | pauza |

Przyciski zależą od ręki trzymającej broń, więc układ dla leworęcznych jest lustrem. Profil OpenXR:
`/interaction_profiles/meta/touch_controller_plus`, zapasowo `/interaction_profiles/oculus/touch_controller`.

## 5. System magazynków i przeładowania (od zera)

### 5.1 Podział odpowiedzialności

- **Gra** dalej trzyma łączną amunicję w `mAmmo`, odstęp między strzałami, pociski, obrażenia i przestępstwa.
- **Nowy moduł `port/vr/vr_weapon`** trzyma to, czego gra nie zna: magazynek, komorę, zamek, bezpiecznik zawleczki,
  magazynki na pasie i to, co jest w której ręce.
- Moduł **przepuszcza lub blokuje spust**. Gra dostaje strzał tylko wtedy, gdy broń jest gotowa. `Weapon.cpp` nie musi
  wiedzieć o magazynkach, a przechodnie i policja strzelają jak dotąd.
- Zasada nadrzędna: naboje w broni i w magazynkach razem nigdy nie przekraczają `mAmmo`. Zmianę `mAmmo` z zewnątrz
  (znajdźka, misja, kod, wczytanie) moduł wykrywa co krok i przelicza zapas.

### 5.2 Stany broni

```
        wyrzucenie            włożenie              zamek
GOTOWA ───────────► BEZ MAGAZYNKA ───► MAGAZYNEK JEST, KOMORA PUSTA ───► GOTOWA
   │                                                    ▲
   └── ostatni nabój: zamek zostaje w tyle ─────────────┘
```

- Nabój może zostać w komorze po wyjęciu magazynka i da się go wystrzelić.
- Pusta komora i spust: suchy trzask, bez strzału.
- Częściowo pusty magazynek po schowaniu na pas zachowuje swoje naboje. Upuszczony na ziemię oddaje je po chwili do zapasu,
  żeby ręczne przeładowanie nie kasowało amunicji. Tryb realistyczny (naboje przepadają) może być opcją.
- Zmiana broni, wejście do auta, śmierć i wczytanie zapisu mają ustalony wynik: broń wraca naładowana, jeśli jest z czego.
- Zapis gry nie zmienia formatu. Po wczytaniu magazynek jest pełny, a reszta trafia do zapasu.

### 5.3 Dane dla każdej broni

Amunicja w grze jest liczona wewnętrznie ×10. HUD pokazuje wartość podzieloną przez 10, limit to 99. Pistolet
maszynowy zużywa 1 na pocisk, więc „99” to 990 pocisków. Pojemności poniżej to propozycja do strojenia.

| Broń | Zużycie na strzał (wewn.) | Odstęp strzałów | Pojemność (propozycja) | Obsługa ręczna |
| --- | ---: | ---: | --- | --- |
| Pistolet | 10 | 0,70 s | 12 strzałów | magazynek, zamek |
| Podwójny pistolet | 10 za parę | 0,37 s | 12 par | dwa magazynki, każda ręka osobno |
| Pistolet maszynowy | 1 | 0,10 s | 30 pocisków | magazynek, rączka zamka, chwyt oburącz |
| Wersja z tłumikiem | 1 | 0,10 s | 30 pocisków | jak wyżej |
| Strzelba | 10 | 1,37 s | 6 | naboje pojedynczo, pompka po każdym strzale |
| Wyrzutnia rakiet | 10 | 1,70 s | 1 | rakieta wkładana ręką, oparcie na ramieniu |
| Miotacz ognia | 1 na krok (30/s) | ciągły | 10 s ognia | zawór i wymiana zbiornika |
| Paralizator | do ustalenia | ciągły | bateria | wymiana baterii |
| Pałka elektryczna | 10 | 0,70 s | bateria | uderzenie ruchem ręki |
| Koktajl Mołotowa | 10 | na rzut | 1 | podpalenie zapalniczką, rzut |
| Granat | 10 | na rzut | 1 | zawleczka, rzut |

- **Podwójny pistolet** w grze strzela zawsze parą. Osobne strzały z obu rąk wymagają małej zmiany w `Weapon.cpp`.
- **Szybkostrzelność** pistoletu (0,70 s) będzie w VR odczuwalna. Na początek zostaje jak w grze, a przerwę wypełnia
  ruch zamka i odrzut. Skrócenie to osobna decyzja po testach.
- **Granat** wybucha w ręce po pełnym naładowaniu rzutu. Naładowanie ma ruszać po puszczeniu łyżki, nie po chwyceniu.
- **Przeciwnicy nie przeładowują**, więc ręczne przeładowanie podnosi trudność. Sprawdzić to na misjach.

### 5.4 Lot pocisku „jak w grze”

1. Prędkość, zasięg, tarcie, kolizje i obrażenia zostają z gry. Bez trafiania natychmiastowego.
2. Kierunek i wznoszenie wyznacza lufa. Wpięcie w `ShotAngle`, `GetAimAngle` i `PortShot3D::Register`.
3. Gra tworzy pocisk 0,25 komórki (ok. 1 m) od środka postaci, czyli blisko wylotu lufy wyciągniętej ręki. Rysujemy go
   od wylotu i w pierwszych klatkach sprowadzamy na tor gry.
4. **Wysokość celu:** gdy linia lufy przechodzi przez widoczne ciało lub auto, tor prowadzi w jego pudełko trafienia,
   a rysowany pocisk leci tam, gdzie gracz celował. Trafienie w głowę liczy się jak zwykłe trafienie.
5. **Wyprzedzanie celu:** gracz celuje przed biegnącego, więc lufa nie wskazuje żadnego ciała. Strzał z grubsza poziomy
   ma wtedy lecieć po poziomie gracza, a nie wznosić się nad cel. Potrzebny osobny test.
6. `shot3d.cpp` ogranicza nachylenie do 1,2 (ok. 50°). Sprawdzić strzały niemal pionowe z dachu.
7. Lufa wystająca przez ścianę nie strzela.

### 5.5 Reszta systemu

Dźwięki (wyrzut i włożenie magazynka, zamek, suchy trzask, łuski), wibracje dla każdej czynności, podświetlenie miejsca
wkładania, przyciąganie magazynka w promieniu kilku centymetrów i krótki samouczek na pierwszą broń każdego typu.

## 6. Cele jakości

Budżet dla jednego gracza i jednego auta naraz, bo tylko te obiekty ogląda się z bliska. Wartości startowe, do
weryfikacji pomiarem.

| Obiekt | Trójkąty | Tekstury | Wymagania |
| --- | ---: | --- | --- |
| Dłoń z przedramieniem (sztuka) | 40–60 tys. | 4K: kolor, normalne, chropowatość, zacienienie | pory, linie zgięć, paznokcie, żyły, prześwitywanie skóry, poprawki kształtu w zgięciach |
| Broń | 60–120 tys. | 4K na broń, osobno magazynek | wszystkie ruchome części, wnętrze komory, zużycie krawędzi, działające przyrządy |
| Wnętrze auta | 150–250 tys. | 4K ze wspólnej biblioteki plus 2K na auto | skóra, plastik, drewno, chrom, szwy, świecące zegary |
| Szyby | – | – | przezroczystość, odbicia, krople, pęknięcia |

- **Ostrość z bliska:** napis na broni i cyfry na zegarach czytelne z 30 cm.
- **Obraz:** 90 kl./s, czyli 11,1 ms na klatkę, MSAA 4×, pełna rozdzielczość gogli (2064 × 2208 na oko) lub wyższa.
- Modele aut i broni widziane u innych zostają obecne. Dokładne wczytują się tylko dla gracza.

**Jak powstają modele.** Skrypty generujące bryły, które dały dzisiejsze modele, same nie wystarczą. Proces: model
wysokiej gęstości w Blenderze → wersja do gry → wypalenie map normalnych i zacienienia → tekstury → kontrola w goglach.
Dla 65 kabin powstaje **wspólna biblioteka części** wysokiej jakości (zegary, kierownice, fotele, dźwignie, klamki,
radia), a deskę rozdzielczą i układ dostaje każde auto osobno. Dłonie warto oprzeć na gotowej siatce o wolnej lub
kupionej licencji, bo realistyczna anatomia od zera to najdroższy element całego planu.

## 7. Architektura

```
port/vr/xr_session.*   instancja, sesja, tempo klatek, tekstury oczu
port/vr/xr_input.*     akcje, pozy głowy i rąk, wibracje
port/vr/vr_rig.*       układ gracza: komórki <-> metry, obrót, wzrost, kalibracja
port/vr/vr_model.*     modele z bliska: tekstury, węzły, części ruchome, własny shader
port/vr/vr_hands.*     szkielet dłoni, pozy, chwytanie
port/vr/vr_weapon.*    magazynki, komora, zamek, celowanie (§5)
port/vr/vr_cockpit.*   fotel, kierownica, wskaźniki
port/vr/vr_ui.*        panele menu, zegarek, winieta
assets/vr/             dłonie, bronie, wnętrza
```

- Opcja CMake `REG2_VR`, uruchomienie z `--vr`. Bez niej gra działa jak dziś.
- Klatka: `xrWaitFrame` → kroki logiki → jedna aktualizacja sceny → cienie wspólne dla oczu → świeża poza głowy i rąk →
  lewe i prawe oko → panel menu → `xrEndFrame`.
- Przeliczanie osi (w grze w górę jest Z, w OpenXR Y) tylko w `vr_rig`, z testem.

## 8. Etapy

Wielkość jest względna: S < M < L < XL.

### Etap 0. Przygotowanie (S)

1. Zamknąć i zacommitować trwające zmiany w autach i shaderach.
2. Postawić WiVRn (strumieniowanie na Questa z Linuksa), a do testów bez gogli Monado z symulowanym zestawem.
   Nagłówki OpenXR są w systemie, ale nie znalazłem zainstalowanego środowiska uruchomieniowego.
3. Uruchomić `hello_xr` na Queście 3, także w wariancie OpenGL.
4. Zmierzyć punkt wyjścia w trzech scenach: ruchliwa ulica w dzień, noc z deszczem, pościg.

**Warunek:** przykład działa w goglach, pomiary są w tym pliku.

### Etap 1. Widok z oczu na zwykłym ekranie (M)

1. Kamera na wysokości oczu z ukrytym ciałem gracza.
2. Odczyt `extras.cockpit` i kamera w fotelu, przezroczyste szyby w aucie gracza.
3. Lista miejsc, gdzie świat źle wygląda z bliska.

**Warunek:** przejście i przejechanie pierwszego miasta bez dziur w obrazie i kamery w ścianie.

### Etap 2. OpenXR i stereo (L)

1. Sesja, tekstury oczu, zdjęcie gogli, podgląd w oknie.
2. Rozdzielenie `PresentTpp()` na aktualizację i rysowanie.
3. Asymetryczna projekcja we wszystkich shaderach, wspólne odcinanie dla obu oczu.
4. MSAA 4×. Wyłączone w VR: rozmycie ruchu, głębia ostrości, zanurkowanie kamery. Efekty ekranowe zgodne w obu oczach.
5. Dym, ogień i deszcz zwrócone do pozycji głowy.

**Warunek:** stabilne 90 kl./s w scenach z etapu 0 i potwierdzona skala. Tu zapada ostateczna decyzja o rendererze.

### Etap 3. Ruch, menu i komfort (M)

1. Kontrolery według §4, ruch głowy w pokoju, blokada zaglądania przez ściany.
2. Menu, mapa, dialogi i ładowanie w goglach, HUD na nadgarstku.
3. Winieta, tryb siedzący i stojący, kalibracja wzrostu.
4. Pojawianie się aut i ludzi (`ViewBoundsReach`) dostosowane do swobodnego rozglądania się.

**Warunek:** od menu do końca jednej misji bez zdejmowania gogli i bez klawiatury.

### Etap 4. Ścieżka modeli wysokiej jakości (L)

1. Format: `.glb` z teksturami, stycznymi, węzłami i punktami w `extras` (chwyt, wylot, gniazdo magazynka, oś i skok).
2. Wczytywanie w tle z kompresją tekstur, żeby wsiadanie do auta nie zacinało obrazu.
3. Shader fizyczny z mapami, odbiciem otoczenia, cieniem od słońca i lamp, zgodny z oświetleniem świata. Osobne
   warianty dla skóry, szkła i świecących zegarów.
4. Podgląd modeli poza grą rozszerzony o tekstury i ruch części.

**Warunek:** testowa broń z pełnym zestawem map wygląda poprawnie w dzień, w nocy i w świetle lamp.

### Etap 5. Dłonie (L)

1. Model według §6 na szkielecie 26 punktów OpenXR, w pozie otwartej. Lewa jako lustro prawej.
2. Warianty: goła dłoń, rękawiczka, rękaw kurtki bohatera, zegarek z działającym ekranem.
3. Pozy: otwarta, pięść, wskazywanie, chwyt pistoletu, chwyt przedni, magazynek, zamek, kierownica, granat.
4. Mieszanie póz według spustu, chwytu, dotyku i zbliżenia palców do przycisków.
5. Dłoń przykleja się do trzymanego przedmiotu, a palce dopasowują się do jego kształtu. Przedramię z IK.

**Warunek:** palce nie wnikają w broń ani kierownicę, a pozycja dłoni zgadza się z prawdziwą.

### Etap 6. Bronie i przeładowanie (XL)

1. **Logika na roboczym modelu pistoletu:** cały §5.1–5.4, z testami automatycznymi bez gogli.
2. **Pistolet w pełnej jakości.** To wzorzec i punkt akceptacji: dopiero po nim powstają kolejne modele.
3. Strzelba, potem pistolety maszynowe, podwójny pistolet, wyrzutnia, granat i koktajl, miotacz ognia, bronie elektryczne.
4. Kabury, magazynki na pasie, łuski, dym z lufy, dźwięki, samouczek.
5. Tryb uproszczony (jeden gest) i automatyczny.

**Warunek:** każda broń przeładowana 20 razy z rzędu bez błędu; suma amunicji zgodna z grą po każdej próbie, zmianie
broni, zapisie i wczytaniu; pociski trafiają stojących, biegnących i stojących na innym poziomie.

### Etap 7. Wnętrza i jazda (XL)

1. **Jedno auto wzorcowe** w pełnej jakości, do akceptacji w goglach.
2. Biblioteka części i szablony kabin: klasyk, sportowe, limuzyna, taksówka, van, ciężarówka, autobus, wojskowe.
3. Ruch: kierownica, prędkościomierz, obrotomierz, paliwo jako ozdoba, kontrolki, dźwignia, pedały, radio, klamki.
4. Kierownica chwytana jedną lub dwiema rękami, wpięta w `port_PadVehicleInput`. Gałka jako zapas.
5. Lusterka z prawdziwym odbiciem w zmniejszonej rozdzielczości, jeśli pozwoli budżet czasu.
6. Uszkodzenia widoczne ze środka: pęknięta szyba, dym spod maski, ogień.
7. Kamera sztywno w kabinie, bez szarpnięć przy zderzeniach.
8. Kolejność: 5 najczęstszych aut → reszta z 65 → pojazdy specjalne bez kotwic (8 sztuk) → działka czołgu, wozu
   strażackiego i jeepa.

**Warunek:** 15 minut jazdy bez dyskomfortu u co najmniej trzech osób; każde auto obejrzane w goglach.

### Etap 8. Dopracowanie (L)

Widoczny tułów i nogi, wsiadanie za klamkę, walka wręcz ruchem rąk, dopracowanie najbrzydszych z bliska miejsc świata,
opcje dostępności, balans misji z ręcznym przeładowaniem, dokumentacja i wydanie na Linuksa i Windows.

### Zależności

```
0 → 1 → 2 → 3 ─┬→ 5 → 6 (pełne modele) → 8
        └→ 4 ──┘    └→ 7 ───────────────┘
```

Logikę magazynków (6.1) można pisać zaraz po etapie 3, na roboczych modelach. Modelowanie zaczyna się po etapie 4, gdy
wiadomo, jak model wygląda w grze.

**Pierwsza wersja do oceny:** etapy 0–5, pistolet z przeładowaniem i jedno auto wzorcowe.

## 9. Ryzyka i testy

| Ryzyko | Co robimy |
| --- | --- |
| Ogrom pracy nad modelami | wzorce do akceptacji przed produkcją seryjną, wspólna biblioteka części |
| Dłonie wyglądają sztucznie | gotowa siatka bazowa, mapy ze skanów, dopasowanie palców |
| Mdłości przy jeździe | kokpit, stabilna kamera, winieta, stały horyzont |
| Świat brzydki obok świetnych broni (tekstury 64 piksele na ok. 4 m) | relief i ostrzenie z t1006, poprawki w etapie 8 |
| Celowanie rozjeżdża się z trafieniami | test strzelnicy: odległości, poziomy, cele w ruchu |
| Brak 90 kl./s | pomiar po każdym etapie, limity z §6 do obniżenia |
| Rozjazd z upstreamem | nowy kod w `port/vr`, `upstream_report.py --check` po każdym etapie |

- **Bez gogli:** symulowany zestaw Monado, zrzuty obu oczu, komendy Test API do ustawiania poz i przycisków.
- **Magazynki:** test automatyczny losowych sekwencji (strzał, wyrzut, włożenie, zmiana broni, znajdźka, zapis) pilnujący
  zasady z §5.1.
- **Regresja:** z wyłączonym VR zrzuty takie same jak przed zmianą.

## 10. Do potwierdzenia

- Czy WiVRn przyjmie obraz z kontekstu OpenGL tej gry. Na Linuksie gra może dostać kontekst OpenGL ES, a OpenXR na PC
  oczekuje raczej zwykłego OpenGL. Sprawdzają to etapy 0 i 2.
- Czy blokada spustu nie zatrzymuje odliczania `mReloadTimer`, które odbywa się w funkcjach strzału.
- Zużycie amunicji paralizatora i pełna lista miejsc, które zmieniają `mAmmo`.
- Rzeczywisty koszt klatki w VR. Dotychczasowe pomiary są z jednego ekranu 2560×1440.
- Budżety trójkątów i tekstur z §6 to moje założenia, nie wynik pomiaru.

## 11. Otwarte decyzje

| Pytanie | Rekomendacja |
| --- | --- |
| Gotowa siatka bazowa dłoni (wolna lub kupiona) czy modelowanie od zera? | gotowa |
| Upuszczony magazynek: naboje wracają czy przepadają? | wracają, przepadanie jako opcja |
| Szybkostrzelność pistoletu 0,70 s: jak w grze czy krócej? | jak w grze, decyzja po testach |
| Podwójny pistolet: strzał parą czy każda ręka osobno? | osobno |

## Źródła

W repo: [README-3D.md](README-3D.md), [VULKAN-3D.md](VULKAN-3D.md), [postacie](models-kb/06-peds.md),
[bronie](models-kb/07-weapons-and-pickups.md), [carsmith i kabiny](models-kb/14-carsmith.md).

Zewnętrzne:

- [Porównanie urządzeń Meta](https://developers.meta.com/vr/resources/device-optimization-comparison/)
- [Budżet czasu klatki](https://developers.meta.com/vr/documentation/native/android/po-perf-opt-mobile/)
- [Kontrolery i ścieżki wejść](https://developers.meta.com/horizon/documentation/native/android/mobile-openxr-actions-actionsets-bindings/)
- [Komfort poruszania się](https://developers.meta.com/horizon/design/locomotion-comfort-usability/)
- [Obsługa XR w SDL3](https://wiki.libsdl.org/SDL3/README-xr)
- [WiVRn](https://github.com/WiVRn/WiVRn)
