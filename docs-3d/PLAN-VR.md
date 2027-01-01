# PLAN-VR: pełna wersja PCVR reG2-3D

> **2026-12-30 (tura 1101): VR jest częścią głównego pliku wykonywalnego** (decyzja właściciela; zastępuje wyłączenie
> z 2026-12-29). `REG2_VR_BUILTIN` w `port/cmake3d.cmake` jest domyślnie włączona na Linuksie i Windows. Od tury 1109
> gra sama włącza VR, gdy uruchomiono ją z gogli albo gogle są podłączone; `--vr` i `--desktop` wymuszają wybór. Sterowanie i opis kodu:
> [REFERENCE-3D.md](REFERENCE-3D.md), „Virtual reality".
>
> Zrobione z etapów: 2 (sesja, dwoje oczu, HUD na osobnej warstwie), 3 (kontrolery, menu, winieta), 5 (dłonie i palce
> według spustu, chwytu i dotyku, ręce z IK), 6 (kabury, magazynki, trzy tryby przeładowania, chwyt oburącz, rzuty,
> ciosy), 7 (kierownica w dłoniach, klakson, klamka od środka) i z 8 wsiadanie za klamkę oraz widoczne ciało.
>
> **Właściciel gra na Quest 3 przez WiVRn; zmiany z tury 1109 nie były jeszcze w goglach.** Sprawdzone bez gogli: tryb `REG2_VR_FAKE` i atrapa runtime'u
> (`tools/vr/mock.sh`) z warstwą walidacji Khronosa. Zostają: strojenie w goglach (pozycja dłoni i kabur, komfort), pomiar
> 90 kl./s, asymetryczna projekcja, zamek i suwak broni, lusterka, auta bez kotwic kokpitu, układ dla
> leworęcznych.

> **2026-12-30 (tura 1104): jedna broń w kaburze, kolizje, dotykanie świata, strona ustawień.** Koło broni wybiera broń,
> która wisi na plecach albo na biodrze; dłoń wyciąga ją i chowa w każdej chwili (decyzja właściciela). Dawny układ
> „wszystko na ciele" został jako ustawienie. Dłonie, broń i głowa zatrzymują się na ścianach, autach, przedmiotach
> i ludziach. Podnoszenie znajdziek i odbieranie telefonów dłonią, radio i hamulec ręczny w aucie, chodzenie własnymi krokami.
> Obowiązujący układ przycisków (baza: Quest 3, Touch Plus) jest w tabeli w §4 i w grze na stronie GAMEPAD LAYOUT.

> **2027-01-01 (tura 1184): bryła i waga broni.** Cała broń zatrzymuje się na ścianach, autach, przedmiotach i ludziach, nie przechodzi przez drugą
> dłoń ani drugi pistolet, a cięższa nadąża za dłonią wolniej i w jednej ręce opuszcza lufę. Rakieta wchodzi od tyłu wyrzutni, pusty zbiornik
> miotacza sam odpada. Do strojenia w goglach: masy (`BulkOf`) i tempo sprężyny (`Heft::Pace`).

Stan na 2026-12-28. Zrobione są tekstury materiałów broni (§6.1) i bazowe modele dłoni (§3.4), reszta to plan. Liczby pochodzą z kodu, dokumentacji i plików
`.glb` w drzewie roboczym z tego dnia. Czego nie udało się potwierdzić, zebrane jest w §10.

## 1. Ustalenia

Decyzje użytkownika:

- **PCVR.** Gra działa na komputerze, Quest 3 służy jako gogle i kontrolery. Samodzielne APK na Questa jest poza zakresem.
- **Pełny VR z widokiem z oczu postaci**, pieszo i w aucie.
- **Maksymalna jakość broni, rąk i wnętrz pojazdów.**
- **Pociski lecą jak w grze**: ta sama prędkość, zasięg i kolizje.
- **Przeładowanie i magazynki powstają od zera**, bo gra ich nie ma.
- **Dłonie na gotowej siatce bazowej**, dopracowanej do §6. Użyta: „Hand - Realistic” z Human Base Meshes 1.4.1
  Blender Studio, CC0.
- **Naboje z upuszczonego magazynka wracają do zapasu.** Przepadanie jest opcją.
- **Pistolet zachowuje odstęp 0,70 s** z gry.
- **Logika gry zostaje pierwotna i nie jest modyfikowana** (§1.1). Ta zasada ma pierwszeństwo przed resztą planu.

Założenia przyjęte w planie:

- Domyślne jest **przeładowanie ręczne** (przyjęte przeze mnie, bez sprzeciwu). Uproszczone i automatyczne są opcjami.
- Tylko jeden gracz. Gra sieciowa przesyła wejście jako 32 bity na gracza i nie ma tam miejsca na pozy rąk.
- Renderer OpenGL (§3.2).

Największe ryzyka: nakład pracy na modele, choroba symulatorowa przy jeździe i dopasowanie celowania w 3D do pocisków,
które w grze lecą po płaszczyźnie.

### 1.1 Nie zmieniamy logiki gry

VR **czyta** stan gry, **podaje jej wejście** (przyciski, gałki, kierunek celowania) i **rysuje** obraz. Nie zmienia
obrażeń, amunicji, odstępów strzałów, AI, fizyki, misji ani zapisów. Pliki w `Source/` dostają najwyżej wpięcia wejścia
i obrazu, takie jak dzisiejszy widok 3D. Skutki dla planu:

| Temat | Rozwiązanie bez zmiany logiki |
| --- | --- |
| Magazynki i przeładowanie | nakładka: blokuje przycisk strzału, gdy broń nie jest gotowa; `mAmmo` liczy gra |
| Podwójny pistolet | strzela parą, jak w grze; spust dowolnej ręki wyzwala oba, celuje ręka główna |
| Szybkostrzelność | jak w grze dla każdej broni |
| Strzelanie z auta | tylko bronie samochodowe, jak w grze |
| Znajdźki, telefony | przez podejście, jak w grze; ruch ręki to najwyżej animacja |
| Cios i pałka | zamach ręką wciska przycisk ataku; zasięg i obrażenia z gry |
| Rzut | przytrzymanie spustu ładuje siłę jak w grze, puszczenie rzuca w kierunku wskazanym ręką |
| Poziom trudności | bez osobnego dla VR; ułatwieniem są prostsze tryby przeładowania |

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
| Kotwice kokpitu | **65 z 83 pojazdów** ma pozycję oczu, siedzeń i kierownicy (`extras.cockpit`) | gra czyta siedzenia i kierownicę (tura 1018); oczu jeszcze nie |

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

- **Bazowe modele są gotowe:** `tools/models/vr/hand_right.glb` i `hand_left.glb` (do `assets/vr/` trafią, gdy gra zacznie je ładować), po 26 384 trójkąty i ok. 1 MB. Mają 26 stawów
  jak w OpenXR, wagi, UV i osobne materiały skóry i paznokci. Wymiary to 15 × 6,5 × 28 cm. Tworzy je
  `tools/models/blender/build_vr_hand.py`, a źródło i licencję podaje `tools/models/vr/CREDITS.txt`.
- **Brakuje:** tekstur i mapy normalnych, póz, wariantów z §8 (etap 5), pełnego przedramienia i wczytywania w grze.
  Modeli nie sprawdzono jeszcze w goglach ani z żadnym środowiskiem OpenXR.
- Szkielet postaci ma teraz 57 kości (3 na palec), a shader mieści 64. Dwóch dłoni po 26 stawów nie da się do niego
  dołożyć, więc **dłonie VR pozostają osobnymi modelami**.

### 3.5 Bronie i strzelanie

- 11 modeli po 1 330–7 101 trójkątów, każdy to **jedna nieruchoma bryła** bez zamka, spustu i magazynka.
- **Gra nie zna magazynka, komory ani przeładowania.** Jest jeden licznik `mAmmo` na broń. `mReloadTimer` mimo nazwy
  to tylko odstęp między strzałami.
- Pocisk leci 0,2 komórki na krok przez 25 kroków: **ok. 25 m/s na ok. 21 m**. W pierwszej osobie będzie go widać
  w locie i trzeba będzie brać poprawkę na ruch celu. Tak ma zostać.
- Pudełko trafienia przechodnia ma 0,25 komórki wysokości, czyli **ok. 1 m od stóp**. Pocisk wycelowany w głowę
  mógłby przelecieć nad celem (rozwiązanie w §5.4).

### 3.6 Wnętrza samochodów

- **Zrobione 2026-12-28 (tura 1016):** 65 pojazdów ma pełną kabinę: fotele, deskę z zegarami i radiem, kierownicę 37 cm,
  dźwignie, pedały, tapicerkę drzwi. Szyby są przezroczyste do 15 kratek od kamery (na Androidzie wyłączone).
- To jakość do zwykłej gry, bez tekstur. Na VR zostają: tekstury, ruch kierownicy i wskazówek, kamera w punkcie `eye`.
- **Zrobione 2026-12-28 (tura 1018):** w autach widać kierowców i pasażerów, z rękami na kierownicy. Kierownica jest po lewej
  stronie auta (model +x), tam gdzie gra wsadza kierowcę. W VR ciało gracza trzeba ukryć albo zastąpić rękami.
- Pozycje oczu wyznaczyła reguła, więc każde auto trzeba obejrzeć osobno.
- Kotwic nie mają: 006, 054, 055, 059, 060, 061, 065, 066 oraz 072–081 (w tym wraki).

## 4. Rozgrywka i sterowanie

| Temat | Rozwiązanie |
| --- | --- |
| Ciało | na początek dłonie i przedramiona; tułów i nogi widoczne przy patrzeniu w dół w etapie 8 |
| Ruch pieszo | lewa gałka, kierunek od głowy lub kontrolera |
| Obrót | skokowy lub płynny, do wyboru |
| Celowanie | z lufy trzymanej broni i prawdziwych przyrządów celowniczych; asysta i naprowadzanie pocisków wyłączone |
| Noszenie broni | jedna broń, wybrana na kole, na plecach albo na biodrze; do wyboru dawny układ: wszystko na ciele |
| Wsiadanie | chwyt za klamkę lub przycisk, krótkie wygaszenie, gracz siedzi w fotelu |
| Potrącenie, śmierć | kamera nie leci z ciałem: wygaszenie albo stabilny widok |
| HUD | zegarek na nadgarstku: zdrowie, pieniądze, poszukiwania, radar; w aucie także deska |
| Amunicja | widoczna w magazynku i na zegarku, bez napisów w powietrzu |
| Menu, mapa, dialogi | panel w świecie, obsługa promieniem |

Układ zrobiony w turze 1104:

| Wejście (Touch Plus) | Pieszo | W aucie |
| --- | --- | --- |
| Lewa gałka | ruch; wciśnięcie: sprint | skręt, gdy ręka nie trzyma kierownicy; wciśnięcie: koło radia |
| Prawa gałka | lewo/prawo: obrót; góra/dół: następna/poprzednia broń; wciśnięcie: wyjmij lub schowaj broń; przytrzymanie: koło broni | góra/dół: broń auta; lewo/prawo: radio; wciśnięcie: strzał z broni auta |
| Prawy spust | strzał, cios, rzut | gaz |
| Lewy spust | celowanie | hamulec / wsteczny |
| Prawy chwyt | przy kaburze: wyjmij / schowaj; przy przedmiocie: weź | kierownica; w czołgu przy uchwycie strzelca: prawy spust strzela |
| Lewy chwyt | magazynek, druga ręka na broni, przedmiot, klamka | kierownica, klamka |
| A | skok | hamulec ręczny |
| B | wyrzucenie magazynka | klakson |
| X | zaczepka | następna stacja |
| Y | wsiądź | wysiądź |
| Menu (lewy) | pauza; przytrzymanie 0,7 s: wyprostuj widok | to samo |

Obowiązujący układ pokazuje w grze strona VR CONTROLLERS (tura 1183, `kVrRows` w `port/src/pad_layout.cpp`); tabela wyżej to stan z tury 1104.

Zamiana gałek: ustawienie MOVE STICK. Pełny układ dla leworęcznych (lustro) zostaje do zrobienia. Profil OpenXR:
`/interaction_profiles/meta/touch_controller_plus`, zapasowo `/interaction_profiles/oculus/touch_controller`.

### 4.1 Sytuacje szczególne

Zmienia się tylko obraz i wejście, przebieg zdarzeń jest z gry.

| Sytuacja | W VR |
| --- | --- |
| Skrypt misji przejmuje kamerę lub blokuje sterowanie | głowa zawsze śledzona; ujęcie skryptu na panelu albo po wygaszeniu, nigdy szarpnięcie widoku |
| Skrypt lub znajdźka daje broń, gdy ręce są zajęte | broń trafia do kabury, naładowana |
| Przejazd pociągiem | port wymusza dziś widok z góry; w VR gracz stoi w wagonie, zapasowo widok z góry na panelu |
| Wyciągnięcie z auta, porażenie, powalenie | krótkie wygaszenie i stabilny widok do końca animacji |
| Pożar gracza | płomienie na rękach i brzegach obrazu, mocne wibracje |
| Utonięcie, śmierć, aresztowanie | wygaszenie i panel z komunikatem |
| Skok, upadek z dachu | wysokość z gry, winieta w locie |

**Orientacja w mieście.** Gra powstała do widoku z góry, więc z poziomu ulicy trudniej znaleźć cel. Pomagają: radar na
zegarku i na desce auta, znacznik celu w świecie w miejscu strzałki misji (`TppArrow`) oraz mapa na przycisku Y.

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
  żeby ręczne przeładowanie nie kasowało amunicji. Tryb realistyczny (naboje przepadają) jest opcją.
- Zmiana broni, wejście do auta, śmierć i wczytanie zapisu mają ustalony wynik: broń wraca naładowana, jeśli jest z czego.
- Zapis gry nie zmienia formatu. Po wczytaniu magazynek jest pełny, a reszta trafia do zapasu.

### 5.3 Dane dla każdej broni

Amunicja w grze jest liczona wewnętrznie ×10. HUD pokazuje wartość podzieloną przez 10, limit to 99. Pistolet
maszynowy zużywa 1 na pocisk, więc „99” to 990 pocisków. Pojemności poniżej to propozycja do strojenia.

| Broń | Zużycie na strzał (wewn.) | Odstęp strzałów | Pojemność (propozycja) | Obsługa ręczna |
| --- | ---: | ---: | --- | --- |
| Pistolet | 10 | 0,70 s | 12 strzałów | magazynek, zamek |
| Podwójny pistolet | 10 za parę | 0,37 s | 12 par | dwa magazynki, strzał parą |
| Pistolet maszynowy | 1 | 0,10 s | 30 pocisków | magazynek, rączka zamka, chwyt oburącz |
| Wersja z tłumikiem | 1 | 0,10 s | 30 pocisków | jak wyżej |
| Strzelba | 10 | 1,37 s | 6 | naboje pojedynczo, pompka po każdym strzale |
| Wyrzutnia rakiet | 10 | 1,70 s | 1 | rakieta wkładana ręką, oparcie na ramieniu |
| Miotacz ognia | 1 na krok (30/s) | ciągły | 10 s ognia | zawór i wymiana zbiornika |
| Paralizator | 1, z szansą 50% na krok z trafieniem | ciągły | bateria | wymiana baterii |
| Pałka elektryczna | 10 | 0,70 s | bateria | uderzenie ruchem ręki |
| Koktajl Mołotowa | 10 | na rzut | 1 | podpalenie zapalniczką, rzut |
| Granat | 10 | na rzut | 1 | zawleczka, rzut |

- **Podwójny pistolet** strzela zawsze parą za 10 jednostek, a pociski rozchodzą się lekko na boki. Tak zostaje.
- **Odstęp strzałów** gra odlicza tylko przy wciśniętym ataku. Przy pojedynczych naciśnięciach kolejny strzał z pistoletu
  padałby ok. 0,7 s po spuście. Rozwiązanie w samym wejściu: po strzale moduł **trzyma przycisk ataku**, aż
  `mReloadTimer` dojdzie do zera, i puszcza go krok przed następnym strzałem. Kolejne naciśnięcie strzela wtedy od razu,
  a tempo pozostaje z gry. Do sprawdzenia: czy trzymany atak nie zmienia chodu postaci i reakcji przechodniów.
- **Granat** wybucha w ręce po pełnym naładowaniu rzutu. Naładowanie rusza dopiero ze spustem (zwolnienie łyżki), nie po chwyceniu.
- **Przeciwnicy nie przeładowują**, więc ręczne przeładowanie podnosi trudność. AI zostaje bez zmian, a kto woli, wybiera
  tryb uproszczony lub automatyczny.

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
7. Lufa wystająca przez ścianę nie strzela (moduł nie przekazuje spustu).
8. Wznoszenie pocisku liczy istniejący moduł portu (`shot3d.cpp`), nie kod gry. Tylko tam trafiają zmiany z tej listy.

### 5.5 Reszta systemu

Dźwięki na wolnej licencji, ze źródłem w `CREDITS.txt` (wyrzut i włożenie magazynka, zamek, suchy trzask, łuski), wibracje dla każdej czynności, podświetlenie miejsca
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
radia), a deskę rozdzielczą i układ dostaje każde auto osobno. Dłonie opierają się na gotowej siatce CC0
(§3.4). Mają dziś ok. 26 tys. trójkątów bez pełnego przedramienia, a pory, linie i żyły mają dać mapy. Zagęszczać siatkę
warto dopiero wtedy, gdy w goglach będzie widać kanty. Projekt jest na AGPL i ma repozytorium na GitHubie, więc każdy
zewnętrzny model musi mieć licencję pozwalającą udostępniać plik: najlepiej CC0 lub CC-BY.

### 6.1 Tekstury broni: zrobione

`tools/atlas/weapon_textures.py` rysuje 13 kafelkowych materiałów do `tools/atlas/weapon-textures/`. Każdy ma trzy mapy
PNG: kolor, normalne (układ OpenGL) oraz zacienienie, chropowatość i metaliczność w kolejności glTF.

| Materiał | Powierzchnia | Kafelek |
| --- | --- | ---: |
| `wpn_blued` | fosforanowana stal korpusu, rysy do metalu | 200 mm |
| `wpn_metal` | szczotkowana stal | 200 mm |
| `wpn_dark` | odlewane tworzywo | 100 mm |
| `wpn_grip`, `wpn_grip_check` | guma w kropki, kratka chwytu | 100 / 50 mm |
| `wpn_tank` | emalia z odpryskami i rdzą | 200 mm |
| `wpn_hose`, `wpn_coil` | oplot węża, uzwojenie | 50 mm |
| `wpn_bottle`, `wpn_rag` | szkło ze śladami palców, bawełna z plamami | 200 / 100 mm |
| `wpn_grenade` | ciemne żeliwo | 100 mm |
| `wpn_wood`, `wpn_brass` | orzech i mosiądz łusek, dla przyszłych części | 200 / 50 mm |

- Kolory i nazwy są te same co w `tools/models/propsmith/weapons.py`, więc wygląd pozostaje zgodny z grą.
- Mapy mają 1024 px (kafelki 200 mm) lub 512 px, czyli ok. 5 pikseli na milimetr, a dla kafelków 50 mm ok. 10.
  Gdyby w goglach zabrakło ostrości, `--size 2048` daje dwa razy gęstsze.
- **Gra wczytuje mapy koloru (tura 1023)** jako kafle `assets/atlases/wpn_<materiał>.rgba`, rzutowane z trzech stron
  w przestrzeni modelu co 13 cm. Bronie w dłoni nie są już zielone (stal, guma, orzech, piaskowa farba); zielone
  zostają pickupy i ikony HUD. Mapy normalnych i chropowatości nadal nie są wczytywane (etap 4).
- **Zostaje dla nowych modeli** (etap 6): starte krawędzie, zacienienie zakamarków i napisy, wypalane osobno dla każdej broni.
- Folder ma ok. 16 MB, a skrypt odtwarza go w niecałe pół minuty.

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

1. ~~Zamknąć i zacommitować trwające zmiany w autach i shaderach.~~ Zrobione w t1008.
2. Naprawić WiVRn: jest zainstalowany (26.11), ale `wivrn-server` nie startuje, bo brakuje
   `libboost_iostreams.so.1.92.0` (zapewne niepełna aktualizacja systemu). Do testów bez gogli Monado z symulowanym zestawem.
3. Uruchomić `hello_xr` na Queście 3, także w wariancie OpenGL.
4. Zmierzyć punkt wyjścia w trzech scenach: ruchliwa ulica w dzień, noc z deszczem, pościg.

**Warunek:** przykład działa w goglach, pomiary są w tym pliku.

### Etap 1. Widok z oczu na zwykłym ekranie (M)

1. Kamera na wysokości oczu z ukrytym ciałem gracza. **Zrobione jako widok FPP (2026-12-28):** trzeci widok pod
   klawiszem V (z góry, zza pleców, FPP), zapamiętywany w rejestrze (`port_view_fpp`); `REG2_3D_EYE=1` i `view eye`
   w Test API też go włączają. Pieszo oko siedzi w kości głowy z animacji (pochylenie w biegu), ciało jest rysowane
   bez głowy i podniesione o 0,07 komórki przy patrzeniu przed siebie, żeby ręce z bronią były w kadrze
   (`REG2_3D_FPBODY=tył,góra,przód` do strojenia). FPP pieszo to stały tryb celowania: ciało patrzy tam, gdzie kamera,
   klawisze chodzą bokiem, celownik jest zawsze. Tura 1023: w przejściach koloru głowa, szyja i klatka są
   zwinięte do punktu pod okiem (cień i lustra mają całe ciało), bliska płaszczyzna 0,015, oko trzyma 0,05 od ścian,
   lewa dłoń podpiera chwyt pistoletu, przy broni długiej ciało stoi niżej i w lewo; obejrzane wszystkie bronie.
   Brakuje: opcji w menu, dłoni w kadrze bez broni, rąk przy ścianie (przechodzą przez mur).
2. Odczyt `extras.cockpit` i kamera w fotelu, przezroczyste szyby w aucie gracza. **Wersja robocza jest (2026-12-28):**
   kamera w punkcie `eye` kabiny (`Model::mEye`), także na miejscu pasażera; kabina i pasażerowie nie zanikają przy
   oku, ciało gracza jest w aucie pominięte w całości. Sprawdzone zrzutami w aucie 000 na postoju i przy 37 km/h. Tura 1023: oko każdego
   z 65 aut ustawia `carsmith/cabincheck.py` (linia wzroku w szybie, pod osłoną i lusterkiem, z dala od dachu) i każde
   obejrzano w grze (`REG2_3D_TESTCABIN`). Brakuje: rąk na
   kierownicy, wyłączenia rozmycia ruchu dla kabiny; auta bez kotwic i czołg mają kamerę
   zza pojazdu.
3. Lista miejsc, gdzie świat źle wygląda z bliska.

**Warunek:** przejście i przejechanie pierwszego miasta bez dziur w obrazie i kamery w ścianie.

### Etap 2. OpenXR i stereo (L)

0. **Zrobione (tura 1023):** pętla dwóch oczu na zwykłym ekranie — `REG2_3D_STEREO=0.064` rysuje widok FPP dwa razy
   obok siebie z dwóch równoległych kamer; scena, cienie i odcinanie liczone raz. Rozmycie ruchu w FPP wyłączone.
   Projekcja jest jeszcze symetryczna, obraz idzie do okna, nie do gogli.
0a. **Zrobione (tura 1023):** sesja OpenXR w `port/vr/xr_session.cpp`, włączana przez `REG2_VR=1`. Loader jest
   otwierany w czasie działania (bez linkowania), kontekst gry jest podawany przez `XR_MNDX_egl_enable` (OpenGL ES
   albo OpenGL, jak wybierze gra). Pozycja i obrót głowy nakładają się na oko i kierunek postaci z gry (pochylenie
   myszą jest pomijane), kamera klatki (odcinanie, cienie, dźwięk) idzie za głową. Każde oko jest rysowane w swojej
   połowie klatki gry z symetrycznym polem widzenia obejmującym pole gogli i kopiowane do obrazu gogli (z poprawką
   sRGB i obróceniem w pionie). Klatki bez widoku FPP (menu, widok z góry) trafiają na płaski ekran 2 m przed
   graczem. Bez runtime'u, gogli albo kontekstu EGL gra działa w oknie jak dotąd. `REG2_VR_FAKE=<yaw,pitch,roll,x,y,z>`
   uruchamia ten sam kod bez runtime'u, `REG2_VR_DUMP=<prefiks>` zapisuje obrazy oczu i ekranu.
   **Niesprawdzone na goglach** (sprawdzony tryb testowy i powrót do okna bez runtime'u). Braki: HUD i celownik nie
   trafiają do gogli, celowanie idzie za postacią, nie za głową, rozdzielczość oka to połowa okna gry, brak `--vr`.
0b. **Zrobione (tura 1023):** ciało kierowcy bez głowy w kabinie (dłonie na kierownicy), klatka piersiowa widoczna
   przy patrzeniu w dół (wg pochylenia głowy w goglach), ręce i broń rysowane przed ścianą, bez głębi ostrości w FPP.
1. Sesja, tekstury oczu, zdjęcie gogli, podgląd w oknie. Z `--vr` gra wymusza OpenGL 3.3 (na Linuksie próbuje dziś
   najpierw OpenGL ES, a shadery mają oba warianty).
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

1. ~~Siatka bazowa na szkielecie 26 stawów OpenXR, lewa i prawa.~~ Zrobione (§3.4). Zostają: kontrola osi stawów, skali
   i zgięć w goglach, tekstury skóry i paznokci według §6, przedramię.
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
opcje dostępności, przejście misji z ręcznym przeładowaniem, dokumentacja i wydanie na Linuksa i Windows.
Testy na Windows z Quest Link i SteamVR, ustalenie minimalnej karty graficznej.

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

- Czy WiVRn przyjmie obraz z kontekstu OpenGL tej gry. Sprawdzają to etapy 0 i 2.
- Skutki uboczne trzymania ataku między strzałami (§5.3).
- Czy lot pocisków 25 m/s dobrze się celuje w goglach. Prędkość zostaje, zmieniać można tylko rysowanie smugi.
- Rzeczywisty koszt klatki w VR. Dotychczasowe pomiary są z jednego ekranu 2560×1440.
- Budżety trójkątów i tekstur z §6 to moje założenia, nie wynik pomiaru.

## 11. Otwarte decyzje

- Czy trzymać wygenerowane tekstury broni w gicie, czy tylko skrypt. Rekomendacja: tylko skrypt.

## Źródła

W repo: [REFERENCE-3D.md](REFERENCE-3D.md), [VULKAN-3D.md](VULKAN-3D.md), [postacie](models-kb/06-peds.md),
[bronie](models-kb/07-weapons-and-pickups.md), [carsmith i kabiny](models-kb/14-carsmith.md).

Zewnętrzne:

- [Porównanie urządzeń Meta](https://developers.meta.com/vr/resources/device-optimization-comparison/)
- [Budżet czasu klatki](https://developers.meta.com/vr/documentation/native/android/po-perf-opt-mobile/)
- [Kontrolery i ścieżki wejść](https://developers.meta.com/horizon/documentation/native/android/mobile-openxr-actions-actionsets-bindings/)
- [Komfort poruszania się](https://developers.meta.com/horizon/design/locomotion-comfort-usability/)
- [Obsługa XR w SDL3](https://wiki.libsdl.org/SDL3/README-xr)
- [WiVRn](https://github.com/WiVRn/WiVRn)
