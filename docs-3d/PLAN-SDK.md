# PLAN-SDK: rozwój reG2-3D SDK

Stan na 2026-12-29. Etap „skrypty i misje” jest zamknięty, reszta to plan. Kod: `tools/sdk/`, język skryptów:
[missionscript/README.md](../tools/sdk/missionscript/README.md).

## 1. Ustalenia

Życzenia użytkownika:

- **SDK jest dla graczy**, nie tylko dla autora (2026-12-29). Osoba, która nigdy nie robiła map ani nie programowała, ma
  zrobić grywalną misję bez czytania dokumentacji. Pełne możliwości zostają, ale nie na pierwszym planie.
- SDK ma być prawdziwym SDK do gry: jedno narzędzie, kolejne funkcje dochodzą jako moduły w `workspaces/`.
- **Okno na razie tylko po angielsku** (2026-12-29). Dotyczy wszystkiego, co widzi gracz: okna, opisów poleceń, błędów
  kompilatora i szablonów misji. Dziś te teksty są po polsku i zmieniają się razem z budową nowego okna.
- GUI ma być lepsze i bardziej intuicyjne.
- Edytor i kompilator skryptów trzeba zaplanować dalej, najlepiej tak, żeby misje dało się robić wizualnie.
- Użytkownik przygotowuje analizator sprite'ów aut. SDK ma dostać wbudowany generator modeli oparty o niego.

Zasady: pliki gry są tylko czytane, `Source/` się nie zmienia, wynik trafia do folderu projektu, a gra z SDK działa
w odizolowanym folderze.

## 2. Co jest

| Zakładka | Stan |
| --- | --- |
| Poziom | generator z ziarna, kontrola mapy, „Zagraj” |
| Świat | edytor 3D mapy; malowanie ścian zapisuje się w projekcie |
| Modele | tylko podgląd |
| Skrypty | edytor tekstowy, kompilator, dekompilator, trzy szablony misji, podgląd skryptów gry |

Próby w grze z tego etapu są zamknięte: śmierć celu w „Zleceniu na osobę” kończy misję wypłatą (w teście zabijał go
skrypt, nie gracz), a aresztowanie przerywa misję i można ją zacząć od nowa. Policja działa na generowanych poziomach
bez żadnej deklaracji w skrypcie.

Znany błąd gry, nie SDK: gracz, który zginie zaraz po dalekiej teleportacji, wywraca grę przy odrodzeniu. Kamera
nie zdążyła go dogonić, więc gra uznaje jego ciało za porzucone poza ekranem i je usuwa (`Ped::StateMachineTick`, licznik
`mOffscreenCounter` powyżej 200). Dotyczy testów z komendą `tp` i teleportacji z menu modów.

## 3. Lepsze GUI

Dziś zakładki to osobne narzędzia obok siebie, a edytor mapy i podgląd modeli zachowały własny układ.

1. **Przegląd całości.** Przejść typowe zadania (nowy poziom, zmiana mapy, nowa misja, gra), spisać miejsca, gdzie
   trzeba się domyślać, i narysować makiety. Makiety zatwierdza użytkownik, dopiero potem kod.
   Klikalna makieta czeka na decyzję: [mockups/sdk-gui.html](mockups/sdk-gui.html). Otwiera się w przeglądarce z dysku.
2. **Ekran startowy**: ostatnie projekty z miniaturą, nowy projekt, projekt przykładowy.
3. **Wspólny układ zakładek**: lewa strona zawartość projektu, środek praca, prawa właściwości zaznaczonej rzeczy, dół
   komunikaty. Jeden styl, ikony, ciemny i jasny motyw.
4. **Wspólny pasek**: „Zagraj”, stan projektu, cofnij i ponów działające tak samo w każdej zakładce.
5. **Mapa jako wspólny element.** Wybór miejsca kliknięciem wszędzie, gdzie dziś wpisuje się współrzędne. Nazwane
   miejsca, telefony i auta ze skryptu widoczne na mapie i dające się przesuwać.
6. **Pomoc na miejscu**: podpowiedzi przy polach, puste ekrany mówiące, co zrobić najpierw, błędy z propozycją naprawy.

## 4. Skrypty wizualnie

Propozycja: **bloki układane jeden pod drugim, nie graf z kablami.** Język ma już IF, WHILE i funkcje, więc bloki
odpowiadają mu wprost. Graf byłby lepszy tylko jako mapa zależności między misjami.

**Tekst `.mis` zostaje jedynym źródłem.** Bloki i tekst to dwa widoki tego samego pliku. Kompilator się nie dzieli na
dwa, a misje gry po dekompilacji też dadzą się obejrzeć jako bloki.

1. **Model dokumentu.** Parser musi zachować komentarze, puste wiersze i pozycje, żeby zapis z bloków nie niszczył
   ręcznie pisanego tekstu. Test: plik bez zmian po przejściu tekst → bloki → tekst. To warunek reszty.
2. **Widok bloków tylko do odczytu**, z polskimi opisami poleceń, obok tekstu.
3. **Edycja**: przeciąganie z palety, wstawianie, usuwanie, zwijanie. Pola według rodzaju wartości z `commands.py`: lista
   aut z obrazkiem, lista broni, miejsce z mapy, nazwa z listy, tekst z podglądem wyglądu w grze.
4. **Kreator misji**: kroki (cel, miejsce, limit czasu, nagroda, porażka), z których powstaje zwykły skrypt.
5. **Mapa zależności**: który telefon uruchamia którą misję i co ją odblokowuje.
6. **Śledzenie w grze**: podświetlenie wykonywanego wiersza i wartości liczników. Wymaga nowego polecenia w API testowym
   portu.

Kompilator przy okazji: więcej ostrzeżeń o rzeczach, które wywalają grę lub ją wieszają, i podział błędów na „nie
uruchomi się” i „pewnie nie o to chodziło”.

## 5. Generator modeli aut

Generator już istnieje poza SDK: `tools/models/carsmith/` rysuje 83 pojazdy ze specyfikacji i pomiarów sprite'ów
([14-carsmith.md](models-kb/14-carsmith.md)). Zakładka *Modele* ma go użyć, a nie powstać od nowa.

Sprite pokazuje auto tylko z góry. **Profil z boku i wysokości trzeba podać**: dziś są wpisane ręcznie w `styles.py`.
Generator potrzebuje więc suwaków albo wyboru rodziny nadwozia, sam analizator nie wystarczy.

1. **Format wyniku analizatora.** Ustalić z użytkownikiem, gdy analizator będzie gotowy: obrys, szyby, dach, panele,
   lampy, kolory, najlepiej z pewnością każdego pomiaru. Dziś te dane są w `sprite.json`, `roof.json`, `lamps.json`
   i `lacquer.json`.
2. **Carsmith jako biblioteka**: jedno auto ze specyfikacji w pamięci, bez zapisu do `assets/`.
3. **Zakładka**: sprite z naniesionym wynikiem analizy, który da się poprawić ręcznie, obok model 3D na żywo.
4. **Suwaki tego, czego sprite nie mówi**: rodzina nadwozia, wysokość, pochylenie szyb, maska, bagażnik, koła.
5. **Kontrola zgodności**: porównanie modelu ze sprite'em, jak w `compare.py` i `pixelcheck.py`.
6. **Zapis do projektu** i gra z tym modelem. Sprawdzić, jak podać grze modele z projektu bez zmiany wspólnego `assets/`.
7. **Nowe auta** z własnym sprite'em: osobny etap, bo wymaga własnego pliku `.sty` w projekcie.

## 6. Dalej

- Gangi w generatorze poziomów: tereny, szacunek, telefony gangów. Bez nich misje startują tylko ze zwykłych telefonów.

### SDK dla graczy

1. **Uruchamianie bez Pythona.** Gotowa paczka na Windows i Linux, dołączana do wydań gry albo osobna. Dziś SDK
   wymaga Pythona i PySide6, a na Windows nie było sprawdzane.
2. **Znalezienie gry.** SDK samo wykrywa pliki GTA2, a gdy ich nie ma, mówi prostym językiem, co wskazać.
3. **Udostępnianie poziomu.** Jeden plik z mapą, misjami i tekstami, który gra umie otworzyć. Nie może zawierać plików
   gry: teksty idą jako same dopisane wpisy, nie jako kopia `e.gxt`, a kafle jako odwołania do stylu odbiorcy.
4. **Bezpieczne otwieranie cudzych poziomów.** Plik z internetu jest sprawdzany przed użyciem, nie wychodzi poza swój
   folder i nie wywraca gry.
5. **Prowadzenie**: pierwsze kroki, przykład do popsucia, język bez żargonu, zapis automatyczny i odzyskiwanie.

## 7. Kolejność

1. Makiety GUI (§3.1), razem z układem edytora bloków i zakładki modeli, żeby nie projektować okna dwa razy.
2. Wspólny układ, pierwsze kroki, mapa jako element, ekran startowy (§3.2–3.6).
3. Model dokumentu skryptu, bloki do odczytu, potem edycja (§4.1–4.3).
4. Generator modeli (§5), gdy analizator jest gotowy. Nie zależy od punktu 3, więc może wejść wcześniej.
5. Paczka bez Pythona i udostępnianie poziomu (§6), zanim SDK trafi do graczy.
6. Gangi, kreator misji, mapa zależności, śledzenie w grze.

## 8. Do decyzji użytkownika

- Układ okna z makiety: zatwierdzony czy do poprawy?
- Bloki (przyjęte roboczo, tak jest w makiecie) czy graf z połączeniami?
- Czy generator modeli ma obejmować tylko auta, czy później także postacie i obiekty?
