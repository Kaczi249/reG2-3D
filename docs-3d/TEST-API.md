# Test API: sterowanie działającą grą z Pythona

`REG2_3D_API=<port>` otwiera w grze gniazdo TCP na `127.0.0.1:<port>`. Jedna linia = jedno polecenie, jedna linia =
odpowiedź (`ok ...` albo `err ...`). Polecenia wykonuje kod ramki 3D (`ApiCommand` w `port/src/frame3d.cpp`), transport
to `port/src/testapi.cpp` — dzięki temu skrypt steruje dokładnie tym, czym steruje gracz: postacią, kamerą i widokiem.

Dzięki temu nie trzeba już planować przebiegu testu z góry przez zmienne środowiskowe (`REG2_3D_CAMAT`, `REG2_3D_YAW`,
`REG2_3D_FULLSHOT`...): jedno uruchomienie gry obsługuje dowolną liczbę miejsc, ujęć i zrzutów.

## Uruchomienie

```sh
REG2_3D_API=4599 ../reG2-3D/build/reg2 &
```

Gra pisze w log `[testapi] listening on 127.0.0.1:4599`. Gniazdo działa niezależnie od widoku — także w klasycznym
top-downie (2D), więc `view tpp` można wysłać z dowolnego miejsca.

## Klient w Pythonie

```python
import sys; sys.path.insert(0, 'tools')
from gameapi import Game

with Game(4599) as g:
    g.tp(84.5, 243.4)          # postać na komórkę
    g.view('tpp')              # widok zza pleców (bez nurkowania kamery)
    g.cam(84, 243, 2)          # kamera patrzy na komórkę zamiast na postać
    g.yaw(4.33); g.pitch(0.05); g.dist(4.0)
    print(g.state())
    print(g.cmd('pick 0.45 0.50'))
    g.screenshot('/tmp/view.png')
    g.quit()
```

Z linii poleceń:

```sh
python3 tools/gameapi.py state
python3 tools/gameapi.py tp 84.5 243.4 view tpp shot /tmp/a.png
```

## Polecenia

| Polecenie | Co robi |
|---|---|
| `state` | `frame`, `view`, pozycja postaci, `yaw`/`pitch`/`dist`, `camfree`, `topdown` |
| `tp <x> <y> [z]` | stawia postać na komórce (kamera gry idzie za nią); `z` domyślnie 2.0 |
| `view <2d\|tpp>` | klasyczny top-down albo widok zza pleców — natychmiast, bez nurkowania kamery |
| `cam <x> <y> <z>` / `cam off` | kamera patrzy na komórkę zamiast na postać / wraca do postaci |
| `yaw <rad>` / `pitch <rad>` / `dist <komórki>` | orbita kamery trzymana co klatkę (ponad myszą i env) |
| `camera auto` | oddaje kamerę grze (zdejmuje `yaw`/`pitch`/`dist`) |
| `camfree <0\|1>` | `1` = kamera może przechodzić przez ściany (bez dosuwania) |
| `topdown <on\|off> [dist]` | kamera audytowa: prosto z góry na postać, północ u góry; z `dist` dokładnie pionowo |
| `hour <h>` | godzina cyklu dnia/nocy, którą liczy światło (także top-down) |
| `key <scancode> <0\|1>` | klawisz wciśnięty/puszczony dla sterowania gry (np. `key 0xC8 1` = gaz) |
| `pick <u> <v>` | co jest pod punktem ramki (`u` w poziomie, `v` w dół, 0..1): punkt, komórka, poziom, normalna, kafel, cut-out |
| `shot <plik.png>` | następna złożona ramka; odpowiedź przychodzi po zapisaniu pliku |
| `quit` | kończy proces |

### `pick` — „czym jest ten piksel"

`pick` czyta tę samą funkcję, której używa celownik debugowy (`PortWorld3D::PickAt`), więc automat może sprawdzić
zrzut liczbowo: co jest pod danym punktem, w jakiej komórce i na jakim poziomie:

```python
g.cmd('pick 0.45 0.50')   # ok pick 83.00 243.60 2.72 cell 83 243 lvl 2 normal 1.00 0.00 0.00 tile 461 cutout 0
```

Skan siatki `pick` po całej ramce daje zgrubną mapę głębi — tak da się automatycznie znaleźć prześwity (skok z 3 na
10 komórek) i dziury w geometrii, bez oglądania zrzutów.
