# Anatomia auta (specyfikacja wewnętrzna)

Wygenerowane przez `tools/car_anatomy.py` — nie edytować ręcznie, przegenerować:

```sh
python3 tools/car_anatomy.py --atlases "../GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json \
    --out assets/specs/cars/car_anatomy.json --doc docs-3d/CARS-3D.md
```

Wszystkie liczby to **ułamek długości auta**: `0` = przód (zderzak), `1` = tył. Wiersze sztuki (`rows`) są
w odwróconej sztuce `SpriteParts` — wiersz 0 to przód auta.

## Co gdzie jest

| sekcja | co to jest w sztuce z góry | co z tego robi model |
|---|---|---|
| `nose` | maska (u vana: przód i dziób kabiny) | górna powierzchnia przed kabiną, lampy i zderzak na jej końcu |
| `windscreen` | pasmo szyby czołowej (2–8 wierszy sztuki) | skos szyby: od `windscreen[0]` na masce do `windscreen[1]` na dachu |
| `roof` | płaski dach kabiny między szybami | płaski dach między `roof[0]` a `roof[1]`; tu siedzą dodatki (taksówka, lody, światła) |
| `rear_window` | pasmo tylnej szyby (małe; van ani ciężarówka go nie ma) | skos tylnej szyby, od `rear_window[0]` na dachu do `rear_window[1]` |
| `tail` | bagażnik / paka / tylne drzwi | górna powierzchnia za kabiną, tylne lampy i zderzak |

Dwa źródła i jak są łączone:

* **sztuka** (`spritescan.SpriteParts`) — pasma szkła i najdłuższy jasny ciąg dachu wzdłuż środka. Widzi to,
  co narysowano, ale myli ją wszystko, co narysowane *na* dachu (szyld taksówki dzieli dach na pół), pas
  wzdłuż maski (szachownica) i van, którego całe nadwozie jest jednym jasnym pudłem;
* **tabela gry** (`front_window`, `rear_window`) — offsety bocznych szyb wzdłuż auta (te same, po których gra
  tłucze szyby). Mówią, gdzie jest kabina, ale nie, gdzie narysowano szkło.

`spritescan._reconcile_cabin` stawia kabinę na offsetach z tabeli i tylko doprecyzowuje szyby pasmami sztuki,
jeśli pasmo leży na tym końcu kabiny (tolerancja 3 % długości). Pasmo, którego nie było, jest **syntetyczne**
(`synthetic` w JSON-ie) — to pozycja, nie dowód, że szkło tam narysowano; dlatego van nie dostaje z tego powodu
tylnej szyby (`glass.rear_window_measured` w specu).

## Mediana na typ pojazdu

| typ | auta | nose | windscreen | roof | rear_window | tail | ile ma daną sekcję |
|---|---|---|---|---|---|---|---|
| `apc` | 1 | 18% | 4% | 51% | 4% | 24% | nose 1 windscreen 1 roof 1 rear_window 1 tail 1 |
| `beetle` | 2 | 34% | 5% | 43% | 3% | 17% | nose 2 windscreen 2 roof 2 rear_window 2 tail 2 |
| `bus` | 2 | 10% | 5% | 76% | 5% | 5% | nose 2 windscreen 2 roof 2 rear_window 2 tail 2 |
| `car` | 14 | 28% | 4% | 50% | 4% | 12% | nose 14 windscreen 14 roof 14 rear_window 14 tail 14 |
| `compact` | 8 | 28% | 4% | 45% | 5% | 14% | nose 8 windscreen 8 roof 8 rear_window 8 tail 8 |
| `limo` | 3 | 24% | 3% | 52% | 4% | 16% | nose 3 windscreen 3 roof 3 rear_window 3 tail 3 |
| `pickup` | 2 | 17% | 3% | 25% | 3% | 52% | nose 2 windscreen 2 roof 2 rear_window 2 tail 2 |
| `sports` | 22 | 38% | 6% | 31% | 5% | 19% | nose 22 windscreen 22 roof 22 rear_window 22 tail 22 |
| `tank` | 1 | 30% | 3% | 46% | 4% | 17% | nose 1 windscreen 1 roof 1 rear_window 1 tail 1 |
| `tow` | 1 | 17% | — | 21% | — | 63% | nose 1 windscreen 0 roof 1 rear_window 0 tail 1 |
| `tractor` | 2 | 23% | 2% | 29% | 3% | 43% | nose 2 windscreen 2 roof 2 rear_window 2 tail 2 |
| `trailer` | 3 | 16% | 4% | 61% | 4% | 14% | nose 3 windscreen 3 roof 3 rear_window 3 tail 3 |
| `train` | 4 | 22% | 3% | 49% | 4% | 22% | nose 4 windscreen 4 roof 4 rear_window 4 tail 4 |
| `truck` | 5 | 22% | 3% | 42% | 3% | 26% | nose 5 windscreen 5 roof 5 rear_window 5 tail 5 |
| `van` | 12 | 17% | 5% | 68% | 5% | 6% | nose 12 windscreen 12 roof 12 rear_window 12 tail 12 |
| `wreck` | 1 | 37% | 2% | 29% | 2% | 30% | nose 1 windscreen 1 roof 1 rear_window 1 tail 1 |

## Profil boczny (wysokości, których góra nie pokazuje)

Z `tools/vehicle_profiles.py` — ułamki wysokości nadwozia od ziemi. To liczby zgadnięte (sprite nie ma ani
jednego piksela wysokości) i dlatego są w jednej tabeli.

| typ | height | sill | belt | win_top | top_scale | window | rake | rear_rake |
|---|---|---|---|---|---|---|---|---|
| `apc` | 0.88 | 0.14 | 0.6 | 0.76 | 0.86 | slit | 0.13 | 0.0 |
| `beetle` | 0.88 | 0.1 | 0.62 | 0.92 | 0.52 | cab | 0.33 | 0.0 |
| `bus` | 0.95 | 0.08 | 0.48 | 0.74 | 0.94 | full | 0.07 | 0.05 |
| `car` | 0.8 | 0.1 | 0.65 | 0.93 | 0.78 | cab | — | — |
| `compact` | 0.84 | 0.1 | 0.64 | 0.93 | 0.78 | cab | — | — |
| `limo` | 0.78 | 0.1 | 0.64 | 0.93 | 0.78 | cab | — | — |
| `pickup` | 0.84 | 0.12 | 0.5 | 0.84 | 0.92 | cab | — | — |
| `sports` | 0.68 | 0.1 | 0.62 | 0.93 | 0.78 | cab | — | — |
| `tank` | 0.7 | 0.14 | 0.6 | 0.8 | 0.9 | none | — | — |
| `tow` | 0.9 | 0.14 | 0.52 | 0.84 | 0.92 | cab | — | — |
| `tractor` | 1.04 | 0.12 | 0.52 | 0.82 | 0.92 | cab | — | — |
| `trailer` | 0.94 | 0.1 | 0.6 | 0.8 | 0.94 | none | — | — |
| `train` | 0.94 | 0.08 | 0.46 | 0.7 | 0.94 | full | 0.0 | 0.0 |
| `truck` | 1.0 | 0.12 | 0.52 | 0.82 | 0.92 | cab | — | — |
| `van` | 0.92 | 0.11 | 0.55 | 0.8 | 0.92 | cab | 0.17 | 0.0 |
| `wreck` | 0.8 | 0.1 | 0.65 | 0.93 | 0.78 | cab | — | — |

## Każde auto

`tabela` = okno kabiny z tabeli gry (`front_window`..`rear_window`), `synt.` = które szyby doszły z tabeli,
bo sztuka ich nie dała (są w modelu, ale nie są dowodem, że szkło tam narysowano).

| # | auto | typ | styl | nose | windscreen | roof | rear_window | tail | tabela | synt. |
|---|---|---|---|---|---|---|---|---|---|---|
| 0 | Romero | car | coupe | 0–32% | 32–35% | 35–75% | 75–86% | 86–101% | 31–80% | — |
| 1 | Wellard | car | saloon | 0–63% | 63–65% | 65–90% | 90–92% | 92–101% | 62–91% | windscreen, rear_window |
| 2 | Aniston BD4 | sports | coupe | 0–35% | 35–37% | 37–72% | 72–83% | 83–101% | 34–77% | windscreen |
| 3 | Pacifier | apc | apc | 0–18% | 18–22% | 22–73% | 73–77% | 77–101% | 18–76% | windscreen, rear_window |
| 4 | G4 Bank Van | van | bank | 0–15% | 15–19% | 19–90% | 90–96% | 96–101% | 15–94% | windscreen, rear_window |
| 5 | Beamer | sports | convertible | 0–50% | 50–55% | 54–64% | 63–69% | 69–101% | 45–83% | — |
| 6 | Box Car | train | boxcar | 0–22% | 22–25% | 25–75% | 75–78% | 78–100% | 22–77% | windscreen, rear_window |
| 7 | Box Truck | truck | box | 0–12% | 12–17% | 17–95% | 95–100% | 100–100% | 12–100% | windscreen, rear_window |
| 8 | Bug | beetle | bug | 0–34% | 34–40% | 40–83% | 83–86% | 86–101% | 35–85% | rear_window |
| 10 | Bulwark | car | saloon | 0–24% | 24–28% | 28–86% | 86–91% | 91–101% | 23–89% | windscreen, rear_window |
| 11 | Bus | bus | city | 0–5% | 5–10% | 10–91% | 91–96% | 96–100% | 5–96% | windscreen, rear_window |
| 12 | Cop Car | car | police | 0–33% | 33–36% | 36–82% | 82–86% | 86–101% | 33–85% | windscreen, rear_window |
| 13 | Minx | compact | convertible | 0–40% | 40–49% | 48–66% | 65–75% | 75–101% | 34–72% | — |
| 14 | Eddy | car | saloon | 0–28% | 28–37% | 37–77% | 77–81% | 81–101% | 29–76% | — |
| 16 | Panto | compact | hatch | 0–23% | 23–27% | 27–85% | 85–89% | 89–101% | 23–88% | windscreen, rear_window |
| 17 | Fire Truck | truck | fire | 0–13% | 13–18% | 18–90% | 90–95% | 95–100% | 13–94% | windscreen, rear_window |
| 18 | Shark | car | saloon | 0–32% | 32–35% | 35–83% | 83–87% | 87–101% | 31–85% | windscreen, rear_window |
| 19 | GT-A1 | sports | race | 0–41% | 41–42% | 42–63% | 63–72% | 72–101% | 33–69% | — |
| 21 | Garbage Truck | truck | garbage | 0–22% | 22–24% | 24–43% | 43–45% | 45–101% | 22–44% | windscreen, rear_window |
| 22 | Armed Land Roamer | compact | jeep | 0–51% | 51–54% | 54–97% | 97–101% | 101–101% | 50–101% | windscreen, rear_window |
| 23 | Hot Dog Van | van | hotdog | 0–16% | 16–21% | 21–95% | 95–100% | 100–101% | 16–99% | windscreen, rear_window |
| 24 | Hot Dog Dummy 1 | van | hotdog_noprop | 0–16% | 16–21% | 21–95% | 95–100% | 100–101% | 16–99% | windscreen, rear_window |
| 25 | Hot Dog Dummy 2 | van | hotdog_noprop | 0–16% | 16–21% | 21–95% | 95–100% | 100–101% | 16–99% | windscreen, rear_window |
| 26 | Hot Dog Dummy 3 | van | hotdog_noprop | 0–34% | 34–37% | 37–71% | 71–74% | 74–101% | 34–72% | windscreen, rear_window |
| 27 | Ice-Cream Van | van | icecream | 0–16% | 16–21% | 21–95% | 95–100% | 100–101% | 16–99% | windscreen, rear_window |
| 28 | Dementia Limousine | limo | limo | 0–13% | 13–17% | 17–81% | 81–86% | 86–101% | 13–85% | windscreen, rear_window |
| 29 | Dementia | compact | micro | 0–18% | 18–26% | 26–72% | 72–77% | 77–101% | 20–75% | rear_window |
| 30 | Land Roamer | compact | jeep | 0–51% | 51–54% | 54–97% | 97–101% | 101–101% | 50–101% | windscreen, rear_window |
| 31 | Jefferson | sports | coupe | 0–50% | 50–53% | 53–86% | 86–89% | 89–101% | 50–84% | windscreen |
| 32 | Stretch Limousine | limo | limo | 0–24% | 24–27% | 27–76% | 76–80% | 80–100% | 24–79% | windscreen, rear_window |
| 33 | Sports Limousine | limo | limo | 0–26% | 26–29% | 29–81% | 81–85% | 85–100% | 26–84% | windscreen, rear_window |
| 34 | Medicar | van | medicar | 0–32% | 32–36% | 36–92% | 92–96% | 96–101% | 32–95% | windscreen, rear_window |
| 35 | Benson | sports | coupe | 0–39% | 39–44% | 44–75% | 75–82% | 82–101% | 39–77% | — |
| 36 | Schmidt | compact | saloon | 0–24% | 24–28% | 28–75% | 75–80% | 80–101% | 24–78% | windscreen, rear_window |
| 37 | Miara | sports | coupe | 0–32% | 32–47% | 47–74% | 74–87% | 87–101% | 32–74% | — |
| 38 | Big Bug | beetle | buggy | 0–34% | 34–37% | 37–81% | 81–82% | 82–101% | 31–76% | — |
| 39 | Morton | sports | coupe | 0–42% | 42–44% | 44–81% | 81–85% | 85–101% | 41–83% | windscreen, rear_window |
| 40 | Maurice | compact | saloon | 0–33% | 33–36% | 36–80% | 80–84% | 84–101% | 33–83% | windscreen, rear_window |
| 41 | Pickup | pickup | pickup | 0–25% | 25–28% | 28–49% | 49–51% | 51–101% | 25–50% | windscreen, rear_window |
| 42 | A-Type | sports | coupe | 0–28% | 28–32% | 32–87% | 87–90% | 90–101% | 28–91% | windscreen |
| 44 | Arachnid | sports | roadster | 0–49% | 49–56% | 55–69% | 68–76% | 76–101% | 27–74% | — |
| 45 | Spritzer | sports | coupe | 0–35% | 35–40% | 40–76% | 76–80% | 80–101% | 38–79% | rear_window |
| 46 | Stinger | sports | coupe | 0–37% | 37–45% | 45–67% | 67–71% | 71–101% | 35–69% | rear_window |
| 47 | Meteor | sports | coupe | 0–23% | 23–36% | 36–66% | 66–82% | 82–101% | 28–74% | — |
| 48 | Meteor | sports | coupe | 0–24% | 24–36% | 36–66% | 66–79% | 79–101% | 28–74% | — |
| 49 | Hachura | sports | coupe | 0–31% | 31–44% | 44–76% | 76–79% | 79–101% | 41–73% | — |
| 50 | B-Type | car | saloon | 0–32% | 32–37% | 37–90% | 90–93% | 93–101% | 27–83% | — |
| 51 | Taxi Xpress | car | taxi | 0–27% | 27–30% | 30–89% | 89–93% | 93–101% | 27–83% | windscreen |
| 52 | SWAT Van | van | swat | 0–14% | 14–19% | 19–88% | 88–93% | 93–101% | 14–92% | windscreen, rear_window |
| 53 | Michelli Roadster | sports | roadster | 0–38% | 38–50% | 50–75% | 75–79% | 79–101% | 31–77% | rear_window |
| 54 | Tank | tank | tank | 0–30% | 30–34% | 34–80% | 80–83% | 83–101% | 30–82% | windscreen, rear_window |
| 55 | Tanker | trailer | tanker | 0–9% | 9–13% | 13–83% | 83–88% | 88–100% | 9–88% | windscreen, rear_window |
| 56 | Taxi | car | taxi | 0–25% | 25–28% | 28–82% | 82–85% | 85–101% | 25–81% | windscreen |
| 57 | T-Rex | sports | coupe | 0–46% | 46–53% | 52–65% | 65–72% | 72–101% | 38–70% | — |
| 58 | Tow Truck | tow | tow | 0–17% | — | 17–38% | — | 38–101% | — | — |
| 59 | Train | train | loco | 0–22% | 22–25% | 25–75% | 75–78% | 78–100% | 22–77% | windscreen, rear_window |
| 60 | Train Cab | train | coach | 0–28% | 28–32% | 32–87% | 87–91% | 91–100% | 28–90% | windscreen, rear_window |
| 61 | Train FB | train | flatbed | 0–22% | 22–25% | 25–75% | 75–78% | 78–100% | 22–77% | windscreen, rear_window |
| 62 | Trance-Am | sports | muscle | 0–36% | 36–46% | 46–76% | 76–84% | 84–101% | 38–77% | — |
| 63 | Truck Cab | tractor | tractor | 0–23% | 23–26% | 26–54% | 54–58% | 58–101% | 23–56% | windscreen, rear_window |
| 64 | Truck Cab SX | tractor | tractor | 0–24% | 24–26% | 26–54% | 54–57% | 57–101% | 23–56% | windscreen, rear_window |
| 65 | Container | trailer | container | 0–16% | 16–20% | 20–77% | 77–81% | 81–100% | 16–80% | windscreen, rear_window |
| 66 | Transporter | trailer | transporter | 0–17% | 17–21% | 21–82% | 82–87% | 87–100% | 17–86% | windscreen, rear_window |
| 67 | TV Van | van | tv | 0–17% | 17–22% | 22–89% | 89–94% | 94–101% | 17–93% | windscreen, rear_window |
| 68 | Van | van | van | 0–17% | 17–22% | 22–89% | 89–94% | 94–101% | 17–93% | windscreen, rear_window |
| 69 | U-Jerk Truck | pickup | pickup | 0–9% | 9–14% | 14–42% | 42–46% | 46–101% | 11–45% | rear_window |
| 70 | Z-Type | sports | coupe | 0–41% | 41–46% | 46–80% | 80–83% | 83–101% | 39–78% | — |
| 71 | Rumbler | sports | coupe | 0–46% | 46–57% | 57–92% | 92–95% | 95–101% | 50–89% | — |
| 72 | Wreck 0 | wreck | wreck | 0–37% | 37–39% | 39–68% | 68–70% | 70–100% | 37–70% | windscreen, rear_window |
| 73 | Wreck 1 | sports | wreck | 0–24% | 24–28% | 28–86% | 86–90% | 90–101% | 23–89% | windscreen, rear_window |
| 74 | Wreck 2 | car | wreck | 0–23% | 23–27% | 27–87% | 87–92% | 92–101% | 23–90% | windscreen, rear_window |
| 75 | Wreck 3 | car | wreck | 0–24% | 24–28% | 28–86% | 86–91% | 91–101% | 23–90% | windscreen, rear_window |
| 76 | Wreck 4 | truck | wreck | 0–26% | 26–29% | 29–71% | 71–74% | 74–100% | 34–73% | rear_window |
| 77 | Wreck 5 | car | wreck | 0–22% | 22–26% | 26–89% | 89–92% | 92–101% | 22–91% | windscreen |
| 78 | Wreck 6 | compact | wreck | 0–11% | 11–17% | 17–94% | 94–101% | 101–101% | 11–107% | windscreen, rear_window |
| 79 | Wreck 7 | truck | wreck | 0–34% | 34–36% | 36–72% | 72–74% | 74–100% | 34–74% | windscreen, rear_window |
| 80 | Wreck 8 | van | wreck | 0–27% | 27–30% | 30–82% | 82–86% | 86–101% | 26–85% | windscreen, rear_window |
| 81 | Wreck 9 | car | wreck | 0–29% | 29–32% | 32–78% | 78–82% | 82–101% | 29–81% | windscreen, rear_window |
| 82 | Jagular XK | sports | coupe | 0–46% | 46–48% | 48–74% | 74–78% | 78–101% | 45–77% | rear_window |
| 83 | Furore GT | sports | coupe | 0–42% | 42–44% | 44–76% | 76–84% | 84–101% | 33–75% | — |
| 84 | Special Agent Car | car | saloon | 0–28% | 28–37% | 37–77% | 77–81% | 81–101% | 29–76% | — |
| 85 | Hot Dog Dummy 4 | van | hotdog_noprop | 0–30% | 30–33% | 33–80% | 80–83% | 83–101% | 30–82% | windscreen, rear_window |
| 86 | Karma Bus | bus | school | 0–15% | 15–20% | 20–90% | 90–95% | 95–100% | 15–94% | windscreen, rear_window |

## Gdzie sztuka nie wystarczyła (63 z 83 aut)

| # | auto | typ | co doszło z tabeli |
|---|---|---|---|
| 1 | Wellard | car | windscreen, rear_window |
| 2 | Aniston BD4 | sports | windscreen |
| 3 | Pacifier | apc | windscreen, rear_window |
| 4 | G4 Bank Van | van | windscreen, rear_window |
| 6 | Box Car | train | windscreen, rear_window |
| 7 | Box Truck | truck | windscreen, rear_window |
| 8 | Bug | beetle | rear_window |
| 10 | Bulwark | car | windscreen, rear_window |
| 11 | Bus | bus | windscreen, rear_window |
| 12 | Cop Car | car | windscreen, rear_window |
| 16 | Panto | compact | windscreen, rear_window |
| 17 | Fire Truck | truck | windscreen, rear_window |
| 18 | Shark | car | windscreen, rear_window |
| 21 | Garbage Truck | truck | windscreen, rear_window |
| 22 | Armed Land Roamer | compact | windscreen, rear_window |
| 23 | Hot Dog Van | van | windscreen, rear_window |
| 24 | Hot Dog Dummy 1 | van | windscreen, rear_window |
| 25 | Hot Dog Dummy 2 | van | windscreen, rear_window |
| 26 | Hot Dog Dummy 3 | van | windscreen, rear_window |
| 27 | Ice-Cream Van | van | windscreen, rear_window |
| 28 | Dementia Limousine | limo | windscreen, rear_window |
| 29 | Dementia | compact | rear_window |
| 30 | Land Roamer | compact | windscreen, rear_window |
| 31 | Jefferson | sports | windscreen |
| 32 | Stretch Limousine | limo | windscreen, rear_window |
| 33 | Sports Limousine | limo | windscreen, rear_window |
| 34 | Medicar | van | windscreen, rear_window |
| 36 | Schmidt | compact | windscreen, rear_window |
| 39 | Morton | sports | windscreen, rear_window |
| 40 | Maurice | compact | windscreen, rear_window |
| 41 | Pickup | pickup | windscreen, rear_window |
| 42 | A-Type | sports | windscreen |
| 45 | Spritzer | sports | rear_window |
| 46 | Stinger | sports | rear_window |
| 51 | Taxi Xpress | car | windscreen |
| 52 | SWAT Van | van | windscreen, rear_window |
| 53 | Michelli Roadster | sports | rear_window |
| 54 | Tank | tank | windscreen, rear_window |
| 55 | Tanker | trailer | windscreen, rear_window |
| 56 | Taxi | car | windscreen |
| 59 | Train | train | windscreen, rear_window |
| 60 | Train Cab | train | windscreen, rear_window |
| 61 | Train FB | train | windscreen, rear_window |
| 63 | Truck Cab | tractor | windscreen, rear_window |
| 64 | Truck Cab SX | tractor | windscreen, rear_window |
| 65 | Container | trailer | windscreen, rear_window |
| 66 | Transporter | trailer | windscreen, rear_window |
| 67 | TV Van | van | windscreen, rear_window |
| 68 | Van | van | windscreen, rear_window |
| 69 | U-Jerk Truck | pickup | rear_window |
| 72 | Wreck 0 | wreck | windscreen, rear_window |
| 73 | Wreck 1 | sports | windscreen, rear_window |
| 74 | Wreck 2 | car | windscreen, rear_window |
| 75 | Wreck 3 | car | windscreen, rear_window |
| 76 | Wreck 4 | truck | rear_window |
| 77 | Wreck 5 | car | windscreen |
| 78 | Wreck 6 | compact | windscreen, rear_window |
| 79 | Wreck 7 | truck | windscreen, rear_window |
| 80 | Wreck 8 | van | windscreen, rear_window |
| 81 | Wreck 9 | car | windscreen, rear_window |
| 82 | Jagular XK | sports | rear_window |
| 85 | Hot Dog Dummy 4 | van | windscreen, rear_window |
| 86 | Karma Bus | bus | windscreen, rear_window |
