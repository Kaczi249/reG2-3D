"""The commands of a mission script, as Source/ScriptThread.cpp runs them.

A line of TABLE is one command:   ids | NAME | kind | body | arguments | what it does

ids         the command's number (SCRCMD_ in Source/ScriptManager.hpp); "8/7" is the form with a z and the form that takes
            the ground's; "=" before a number: the game's own scripts have it too, for the same thing
kind        a word: the line declares a thing of that kind; "?" a question (sets the condition an IF or a WHILE asks);
            "!" an order; "#" part of the language itself (IF, GOSUB ...), written by the compiler
body        what follows the 8 byte header, in order: type:name, or a type alone for bytes no script sets:
              B b H h I i   unsigned/signed 1, 2, 4 byte numbers     f  Fix16      a  an angle in degrees
              p  (x, y, z)  q  (x, y)  c  a block (x, y, z)  d  a block (x, y)
              r.kind  a declared thing (R: in 4 bytes)   o  a thing or a number   l  a function
              s  a name of the map or of a gang in quotes   t  a text      x  a byte left 0   -1  a word of 0xFFFF
            ".list" after a number: the names it may be given by (see LISTS)
arguments   the names in the order the source has them, "=value" the ones that can be left out; "." = all of the body's
"""
import os
import re
import struct
from dataclasses import dataclass, field

SOURCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "Source")

TABLE = """
5|PLAYER_PED|char|xxxx p:pos a:rot h:remap|pos remap rot|gracz: miejsce, wygląd, kierunek; każdy skrypt musi mieć jednego
6|CHAR|char|xxxxxxxxxxxxxxxxxxxxxxxxxxxx||postać, którą dopiero utworzy CREATE_CHAR
8/7|CHAR|char|xxxx p:pos a:rot h:remap h.occupation:occupation xx|pos rot remap occupation|postać stojąca od początku poziomu
9|CAR|car|xxxxxxxxxxxxxxxxxxxxxxxx||auto, które dopiero utworzy CREATE_CAR
11/10 =13/12|CAR|car|xxxx p:pos a:rot h:remap h.car:model h.car:trailer|pos rot model remap=-1 trailer=-1|auto misji od początku poziomu
426/425 =428/427|PARKED_CAR|car|xxxx p:pos a:rot h:remap h.car:model h.car:trailer|pos rot model remap=-1 trailer=-1|zaparkowane auto do wzięcia
14|OBJECT|obj|xxxxxxxxxxxxxxxxxxxx||obiekt, który dopiero utworzy CREATE_OBJECT
16/15|OBJECT|obj|xxxx p:pos H.object:model a:rot|pos rot model|obiekt od początku poziomu; telefony tylko w tej postaci
18/17 =20/19|OBJECT|obj|xxxx p:pos H.object:model a:rot B:value xxx|pos rot model value|obiekt z liczbą: amunicja znajdźki, cena w warsztacie
21|COUNTER|counter|i:value|value=0|liczba, na której działa skrypt
=22|COUNTER|counter|i:value|value=0|
275|SAVED_COUNTER|counter|i:value|value=0|licznik, który przetrwa zapis gry
=276|SAVED_COUNTER|counter|i:value|value=0|
23|ARROW|arrow|xxxx||strzałka wskazująca cel (POINT_ARROW_AT, POINT_ARROW_3D)
233|TIMER|timer|-1xx||zegar odliczający na ekranie (DISPLAY_TIMER)
413|SCREEN_COUNTER|screen|-1xx||miejsce na licznik na ekranie (ADD_ONSCREEN_COUNTER)
401|BONUS|bonus|xxxx||zadanie na czas: zniszcz lub zabij N (START_BONUS)
218|LIGHT|light|xxxx||światło, które dopiero utworzy CREATE_LIGHT
302|LIGHT|light|xxxx p:pos I:colour f:radius B:intensity B:on B:off B:shape|pos colour radius intensity on=0 off=0 shape=0|światło od początku poziomu; kolor 0xRRGGBB
326|SOUND|sound|xxxxxxxxxxxxxxxxxxxx||dźwięk, który dopiero utworzy CREATE_SOUND
327|SOUND|sound|xxxx p:pos B:sound B:type xx|pos sound type|dźwięk miejsca od początku poziomu
30/29 =32/31|GENERATOR|generator|xxxx p:pos a:rot H.object:model H:min H:max B:ammo xxx|pos rot model min max ammo=0|znajdźka, która się odnawia; włącza ją SWITCH_GENERATOR
35/34|DESTRUCTOR|destructor|xxxx p:pos q:size|pos size|pole niszczące obiekty, które na nie wjadą
27/26|CONVEYOR|conveyor|xxxx p:pos q:size b:speed_x b:speed_y xx|pos size speed_x speed_y|taśmociąg
39|CRANE|crane|xxxx R.crane:home q:pos a:rot xx|pos rot home=0|dźwig
38|CRANE|crane|xxxx R.crane:home q:pos a:rot H:which q:target a:target_rot xx|pos rot target target_rot which=0 home=0|dźwig z miejscem odkładania
37|CRANE|crane|xxxx R.crane:home q:pos a:rot xx q:target a:target_rot a:second_rot q:second|pos rot target target_rot second second_rot home=0|dźwig z dwoma miejscami odkładania
40|CRUSHER|crusher|xxxx q:pos|pos|zgniatarka
375|DOOR_SINGLE|door|xxxx c:block B.face:face B:graphic B.open:open B.close:close B:delay p:check q:size B:flip B:reversed o:target|block face graphic open close delay=0 check=0 size=0 flip=0 reversed=0 target=0|brama jednoskrzydłowa
378|DOOR_DOUBLE|door|xxxx c:block B.face:face B:graphic B.open:open B.close:close B:delay p:check q:size B:flip B:reversed o:target|block face graphic open close delay=0 check=0 size=0 flip=0 reversed=0 target=0|brama dwuskrzydłowa
211|TRIGGER_CAR|thread|xxxxxx l:function r.char:char r.car:car|char car function|funkcja, która ruszy, gdy postać wsiądzie do auta
212|TRIGGER_BLOCK|thread|xxxxxx l:function r.char:char c:block xxx|char block function|funkcja, która ruszy, gdy postać wejdzie pieszo na kratkę
213|TRIGGER_PHONE|thread|xxxxxx l:function r.char:char r.obj:phone|char phone function|funkcja, która ruszy, gdy postać odbierze telefon
214|TRIGGER_AREA|thread|xxxxxx l:function p:pos q:size r.char:char xx|char pos size function|funkcja, która ruszy, gdy postać wejdzie pieszo w pole
434|TRIGGER_AREA_ANY|thread|xxxxxx l:function p:pos q:size r.char:char xx|char pos size function|funkcja, która ruszy, gdy postać znajdzie się w polu, także autem
101|MAP_ZONE|zone|||okolica z mapy, której gęstości zmieniają SET_CAR_DENSITY i podobne
102|MAP_ZONE|zone|H:cars H:good H:bad H:police H:peds H:muggers H:thieves H:elvis H:gang_peds H:police_peds H:gang_cars xx|.|okolica: ruch, auta dobre, złe, policyjne, przechodnie, złodzieje, złodzieje aut, elvisy, gangsterzy, policjanci, auta gangu; w promilach
287|RADIO_STATION|!|q:pos B:station xxx|.|nadajnik stacji radiowej
223|SET_GANG_INFO|!|s:gang b:remap B.weapon:weapon B.weapon:angry B.weapon:hate B:arrow b:kill_respect p:phone H.car:car h:car_remap|.|gang: wygląd, broń w trzech nastrojach, strzałka, punkty za zabicie, telefon, auto
230|SET_DOOR_INFO|!|H:a H:b H:c xx|.|grafika bram
285|SET_STATION|!|s:zone B:passenger B:freight B:boxcar xxx|.|stacja kolejowa: liczba wagonów
286|SET_EMPTY_STATION|!|s:zone B:passenger B:freight B:boxcar xxx|.|stacja bez pociągu na początku
240|DECLARE_MISSION|!|r.char:player r.counter:flag|.|licznik, który ma 1, gdy trwa misja; od niego zależy porażka po śmierci
429|DECLARE_GANG_1_FLAG|!|r.char:player r.counter:flag|.|licznik: trwa misja pierwszego gangu
430|DECLARE_GANG_2_FLAG|!|r.char:player r.counter:flag|.|licznik: trwa misja drugiego gangu
431|DECLARE_GANG_3_FLAG|!|r.char:player r.counter:flag|.|licznik: trwa misja trzeciego gangu
435|DECLARE_GANG_1_DEATHS|!|xxxx t:text xx|.|pierwszy z dziesięciu tekstów po śmierci (5) i aresztowaniu (5) w misji pierwszego gangu
436|DECLARE_GANG_2_DEATHS|!|xxxx t:text xx|.|to samo dla drugiego gangu
437|DECLARE_GANG_3_DEATHS|!|xxxx t:text xx|.|to samo dla trzeciego gangu
343|DECLARE_FINISH_SCORE|!|i:score|.|pieniądze potrzebne do wyjścia z miasta
344|DECLARE_TOTAL_MISSIONS|!|xx h:total|.|liczba misji w mieście
345|DECLARE_TOTAL_SECRETS|!|xx h:total|.|liczba szaleństw w mieście
386|DECLARE_GANG_1_TOTAL|!|xx h:total|.|liczba misji pierwszego gangu
387|DECLARE_GANG_2_TOTAL|!|xx h:total|.|liczba misji drugiego gangu
388|DECLARE_GANG_3_TOTAL|!|xx h:total|.|liczba misji trzeciego gangu
346|DECLARE_PASSED|!|r.counter:counter xx|.|licznik zaliczonych misji
347|DECLARE_GANG_1_PASSED|!|r.counter:counter xx|.|licznik zaliczonych misji pierwszego gangu
348|DECLARE_GANG_2_PASSED|!|r.counter:counter xx|.|licznik zaliczonych misji drugiego gangu
349|DECLARE_GANG_3_PASSED|!|r.counter:counter xx|.|licznik zaliczonych misji trzeciego gangu
389|DECLARE_SECRETS_PASSED|!|r.counter:counter xx|.|licznik zaliczonych szaleństw
390|DECLARE_SECRETS_FAILED|!|r.counter:counter xx|.|licznik niezaliczonych szaleństw
353|DECLARE_CARLIST|!|B.car:c1 B.car:c2 B.car:c3 B.car:c4 B.car:c5 B.car:c6 B.car:c7 B.car:c8 B.car:c9 B.car:c10 B.car:c11 B.car:c12 B.car:c13 B.car:c14 B.car:c15 B.car:c16 B.car:c17 B.car:c18 B.car:c19 x|.|19 modeli, za które zgniatarka daje kolejne nagrody
304|DECLARE_POLICE|!|xx H:stars|.|najwyższy poziom pościgu w mieście (0-6)
439|DECLARE_CRANE_POWERUP|!|r.crane:crane r.generator:generator c:block x|.|nagroda za auto oddane dźwigowi
301 =219|CREATE_LIGHT|!|r.light:light xx p:pos I:colour f:radius B:intensity B:on B:off B:shape|light pos colour radius intensity on=0 off=0 shape=0|tworzy światło
59|LEVELSTART|#|||początek głównej części skryptu
60|LEVELEND|#|||koniec głównej części
63|EXEC|#|||polecenia do ENDEXEC wykonają się w jednej klatce
64|ENDEXEC|#|||koniec bloku EXEC
67|FUNCTION|#|||początek funkcji
68|RETURN|#|||powrót z funkcji
71|NOT|#|||odwraca warunek
77|GOTO|#|H:unused xx||skok
78|GOSUB|#|l:function xx|.|wywołuje funkcję i czeka na jej koniec
98|IF_JUMP|#|B:on_true x H:else||
272|MISSIONSTART|#|||początek misji
273|MISSIONEND|#|||koniec misji
274|LAUNCH_MISSION|!|s.mission:mission xx|.|uruchamia misję (blok MISSION) i czeka na jej koniec
96|INCREMENT|#|r.counter:counter xx||
97|DECREMENT|#|r.counter:counter xx||
340|SET|#|r.counter:counter h:value||
86|LESS_I|#|r.counter:a h:b||
88|LEQUAL_I|#|r.counter:a h:b||
90|GREATER_I|#|r.counter:a h:b||
92|GEQUAL_I|#|r.counter:a h:b||
94|EQUAL_I|#|r.counter:a h:b||
87|LESS_S|#|r.counter:a r.counter:b||
89|LEQUAL_S|#|r.counter:a r.counter:b||
91|GREATER_S|#|r.counter:a r.counter:b||
93|GEQUAL_S|#|r.counter:a r.counter:b||
95|EQUAL_S|#|r.counter:a r.counter:b||
333|PLUS_I|#|r.counter:to r.counter:a h:b xx||
332|MINUS_I|#|r.counter:to r.counter:a h:b xx||
335|MULT_I|#|r.counter:to r.counter:a h:b xx||
334|DIV_I|#|r.counter:to r.counter:a h:b xx||
336|MOD_I|#|r.counter:to r.counter:a h:b xx||
309|PLUS_S|#|r.counter:to r.counter:a r.counter:b xx||
308|MINUS_S|#|r.counter:to r.counter:a r.counter:b xx||
338|MULT_S|#|r.counter:to r.counter:a r.counter:b xx||
337|DIV_S|#|r.counter:to r.counter:a r.counter:b xx||
339|MOD_S|#|r.counter:to r.counter:a r.counter:b xx||
42/41|CREATE_CHAR|!|r.char:char xx p:pos a:rot h:remap h.occupation:occupation xx|char pos rot remap occupation|tworzy postać
44/43 =46/45|CREATE_CAR|!|r.car:car xx p:pos a:rot h:remap h.car:model h.car:trailer|car pos rot model remap=-1 trailer=-1|tworzy auto
395/394 =397/396|CREATE_GANG_CAR|!|r.car:car xx p:pos a:rot h:remap h.car:model h.car:trailer|car pos rot model remap=-1 trailer=-1|tworzy auto z ikoną gangu
49/52|CREATE_OBJECT|!|r.obj:obj xx p:pos H.object:model a:rot|obj pos rot model|tworzy obiekt
48/47 =51/50|CREATE_OBJECT|!|r.obj:obj xx p:pos H.object:model a:rot B:value xxx|obj pos rot model value|tworzy obiekt z liczbą (amunicja, cena)
328|CREATE_SOUND|!|r.sound:sound xx p:pos B:id B:type xx|sound pos id type|tworzy dźwięk
100|MAKE_CAR_DUMMY|!|r.car:car xx|.|oddaje auto zwykłemu ruchowi
140|DELETE_ITEM|!|r:item xx|.|usuwa postać, auto lub obiekt
444|FORCE_CLEANUP|!|r:item xx|.|usunie rzecz przy FINISH_MISSION
103|SET_CAR_DENSITY|!|z.zone:zone xx H:value xx|.|ruch aut w okolicy
104|SET_GOOD_CAR|!|z.zone:zone xx H:value xx|.|udział drogich aut
105|SET_BAD_CAR|!|z.zone:zone xx H:value xx|.|udział tanich aut
106|SET_POLICE_CAR|!|z.zone:zone xx H:value xx|.|udział radiowozów
107|SET_PED_DENSITY|!|z.zone:zone xx H:value xx|.|liczba przechodniów w okolicy
108|SET_MUGGER|!|z.zone:zone xx H:value xx|.|udział złodziei
109|SET_CARTHIEF|!|z.zone:zone xx H:value xx|.|udział złodziei aut
110|SET_ELVIS|!|z.zone:zone xx H:value xx|.|udział elvisów
111|SET_GANG|!|z.zone:zone xx H:value xx|.|udział gangsterów
112|SET_POLICE_PED|!|z.zone:zone xx H:value xx|.|udział policjantów
372|SET_GANG_CAR|!|z.zone:zone xx H:value xx|.|udział aut gangu
113|POINT_ARROW_AT|!|r:item xx r.arrow:arrow xx|arrow item|strzałka na postać, auto lub obiekt
114|POINT_ARROW_3D|!|p:pos r.arrow:arrow xx|arrow pos|strzałka na miejsce
440|LEVEL_END_ARROW_AT|!|r:item xx r.arrow:arrow xx|arrow item|strzałka wyjścia z miasta na rzecz
441|LEVEL_END_ARROW_3D|!|p:pos r.arrow:arrow xx|arrow pos|strzałka wyjścia z miasta na miejsce
115|ARROW_COLOUR|!|r.arrow:arrow H:colour|.|kolor strzałki
116|REMOVE_ARROW|!|r.arrow:arrow xx|.|zdejmuje strzałkę
117|DISPLAY_MESSAGE|!|t:text H:type|text type=0|duży napis na środku; typ 1 z głosem „job complete”, 2 „job failed”
118|DISPLAY_BRIEF|!|t:text xx|.|wiadomość na dole, w kolejce za innymi
279|DISPLAY_BRIEF_NOW|!|t:text xx|.|wiadomość na dole, natychmiast
321|DISPLAY_BRIEF_SOON|!|t:text xx|.|wiadomość na dole, przed zwykłymi
317|CLEAR_BRIEFS|!|||usuwa wiadomości z dołu ekranu
325|BRIEF_ONSCREEN|?|||jakaś wiadomość jest na ekranie?
119|DISPLAY_TIMER|!|r.timer:timer h:seconds|.|zegar odlicza na ekranie; po czasie timer == 0
120|CLEAR_TIMERS|!|r.timer:timer xx|.|zdejmuje zegar
433|ADD_TIME|!|r.timer:timer xx I:seconds|.|dodaje czasu
414|ADD_ONSCREEN_COUNTER|!|r.screen:screen r.counter:counter|.|pokazuje licznik na ekranie
415|CLEAR_COUNTER|!|r.screen:screen xx|.|zdejmuje licznik z ekranu
416|CLEAR_CLOCK_ONLY|!|r.timer:timer xx|.|zdejmuje sam zegar
121|IS_CHAR_IN_CAR|?|r.char:char r.car:car|.|postać siedzi w tym aucie?
122|IS_CHAR_IN_MODEL|?|r.char:char h.car:model|.|postać siedzi w aucie tego modelu?
123|IS_CHAR_IN_ANY_CAR|?|r.char:char xx|.|postać siedzi w jakimś aucie?
124|IS_CHAR_STOPPED|?|r.char:char xx|.|postać stoi?
125|IS_CHAR_STUNNED|?|r.char:char xx|.|postać leży ogłuszona?
126|CHECK_HEALTH|?|r.char:char h:value|.|zdrowie postaci co najmniej takie?
127|HAS_CHAR_DIED|?|r.char:char xx|.|postać nie żyje?
355|CHAR_ARRESTED|?|r.char:char xx|.|postać aresztowana?
443|CHECK_DEATH_ARR|?|||misja przerwana śmiercią lub aresztowaniem?
432|DEATH_ARR_STATE|!|r.char:player B.switch:state x|.|czy śmierć i aresztowanie mają przerywać misję
128|STORE_CAR_INFO|!|r.char:char r.car:car|.|zapamiętuje auto, w którym siedzi postać
129|CHECK_CAR_DAMAGE|?|r.car:car h:percent|.|auto uszkodzone co najmniej tyle?
130|CHECK_CAR_DRIVER|?|r.car:car xx|.|auto ma kierowcę?
250|CAR_GOT_DRIVER|?|r.car:car xx|.|auto ma kierowcę?
154|IS_CAR_WRECKED|?|r.car:car xx|.|auto zniszczone?
190|CAR_SUNK|?|r.car:car xx|.|auto utonęło?
191|CAR_IN_AIR|?|r.car:car xx|.|auto w powietrzu?
202|CHAR_IN_AIR|?|r.char:char xx|.|postać w powietrzu?
203|CHAR_SUNK|?|r.char:char xx|.|postać utonęła?
267|IS_CAR_CRUSHED|?|r.car:car xx|.|auto zgniecione?
305|CARBOMB_ACTIVE|?|r.car:car xx|.|bomba w aucie uzbrojona?
417|EMERG_LIGHTS_ON|?|r.car:car xx|.|syrena włączona?
131|SET_CHAR_OBJ|!|r.char:char h.objective:objective|.|zadanie postaci
132|SET_CHAR_OBJ|!|r.char:char h.objective:objective r:target H:variant|char objective target variant=0|zadanie wobec innej postaci, auta lub obiektu; wariant 1: jako pasażer
133|SET_CHAR_OBJ|!|r.char:char h.objective:objective p:pos|.|zadanie w miejscu
315|SET_CHAR_OBJ_FOLLOW|!|r.char:char h.objective:objective r.car:car a:rot f:distance|.|jazda za autem z odstępem
134|IS_CHAR_OBJ_PASS|?|r.char:char xx|.|zadanie postaci wykonane?
135|IS_CHAR_OBJ_FAIL|?|r.char:char xx|.|zadanie postaci niewykonalne?
205|ADD_PATROL_POINT|!|r.char:char xx p:pos|.|punkt trasy patrolu
151|SET_THREAT_SEARCH|!|r.char:char h.search:search|.|jak postać wypatruje zagrożeń
152|SET_THREAT_REACT|!|r.char:char h.react:react|.|jak postać na nie odpowiada
238|SET_CHAR_SHOOT|!|r.char:char h:value|.|celność postaci
239|SET_CHAR_BRAVERY|!|r.char:char h:value|.|odwaga postaci
410|SET_CHAR_OCCUPATION|!|r.char:char xx I.occupation:occupation|.|zajęcie postaci
138|GIVE_WEAPON|!|r:item h.weapon:weapon|.|broń dla postaci lub auta
266|GIVE_WEAPON|!|r:item h.weapon:weapon h:ammo xx|.|broń z podaną amunicją
256|REMOVE_WEAPON|!|r.char:char xx|.|zabiera broń
420|CHECK_CURRENT_WEAPON|?|r.char:char xx I.weapon:weapon|.|postać trzyma tę broń?
411|SET_KF_WEAPON|!|r.char:char xx I.weapon:weapon|.|broń na czas szaleństwa
412|CLEAR_KF_WEAPON|!|r.char:char xx|.|koniec broni szaleństwa
241|HAS_CAR_WEAPON|?|r.car:car h.weapon:weapon|.|auto ma tę broń?
139|IS_CAR_IN_BLOCK|?|r.car:car xx p:pos|.|auto stoi w kratce?
270|CAR_IN_AREA|?|r.car:car xx p:pos q:size|.|auto w polu? (środek i rozmiar)
189|CAR_WRECK_IN_LOCATION|?|r.car:car xx p:pos q:size|.|wrak auta w polu?
145|LOCATE_CHAR_ANY|?|r.char:char xx p:pos q:size|.|postać w polu, pieszo lub autem? (środek i rozmiar)
146|LOCATE_CHAR_ONFOOT|?|r.char:char xx p:pos q:size|.|postać pieszo w polu?
147|LOCATE_CHAR_BY_CAR|?|r.char:char xx p:pos q:size|.|postać autem w polu?
148|STOP_LOCATE_CHAR_ANY|?|r.char:char xx p:pos q:size|.|postać zatrzymała się w polu?
149|STOP_LOCATE_CHAR_FOOT|?|r.char:char xx p:pos q:size|.|postać pieszo zatrzymała się w polu?
150|STOP_LOCATE_CHAR_CAR|?|r.char:char xx p:pos q:size|.|postać autem zatrzymała się w polu?
382|LOCATE_SECOND_CHAR_ANY|?|r.char:char r.char:other q:size|.|postać w pobliżu drugiej?
367|LOCATE_SECOND_CHAR_ONFOOT|?|r.char:char r.char:other q:size|.|postać pieszo w pobliżu drugiej?
381|LOCATE_SECOND_CHAR_BY_CAR|?|r.char:char r.char:other q:size|.|postać autem w pobliżu drugiej?
176|IS_CHAR_FIRING_AREA|?|r.char:char xx p:pos q:size|.|postać strzela w polu?
409|GROUP_IN_AREA|?|r.char:leader xx p:pos q:size|.|cała grupa w polu?
242|IS_CHAR_IN_ZONE|?|r.char:char z:zone|.|postać w okolicy o tej nazwie?
160|IS_ITEM_ONSCREEN|?|r:item xx|.|widać to na ekranie?
356|ONSCREEN_ACCURACY|?|r:item xx|.|widać to na ekranie? (dokładniej)
284|POINT_ONSCREEN|?|q:pos xxxx|.|widać to miejsce?
165|IS_CHAR_FIRE_ONSCREEN|?|r.char:char xx|.|na ekranie ktoś strzela?
251|SPOTTED_PLAYER|?|r.char:char xx|.|postać zauważyła gracza?
243|IS_CHAR_HORN|?|r.char:char xx|.|postać trąbi?
324|IS_CHAR_ON_FIRE|?|r.char:char xx|.|postać płonie?
255|PUNCHED_SOMEONE|?|r.char:char xx|.|postać kogoś uderzyła?
252|GET_LAST_PUNCHED|!|r.char:char r.char:to|.|kogo postać uderzyła ostatnio
264|BEEN_PUNCHED_BY|?|r.char:victim r.char:attacker|.|postać uderzona przez drugą?
320|CHECK_WEAPON_HIT|?|r.char:char xx h.cause:cause xx|.|postać trafiona tą bronią?
358|WEAPON_HIT_CAR|?|r.car:car xx h.cause:cause xx|.|auto trafione tą bronią?
366|ANY_WEAPON_HIT_CAR|?|r.car:car xx|.|auto trafione czymkolwiek?
371|KILL_CHAR|!|r.char:char xx|.|zabija postać
363|CHAR_INVINCIBLE|!|r.char:char B.switch:state x|.|nieśmiertelność postaci
360|CHAR_DO_NOTHING|!|r.char:char xx|.|postać przestaje robić cokolwiek
357|WARP_CHAR|!|r.char:char a:rot p:pos|.|przenosi postać z auta w miejsce
330|CHAR_INTO_CAR|!|r.char:char xx B:remap x h.occupation:occupation r.car:car xx|char car remap occupation|tworzy kierowcę w aucie
156|CHANGE_CHAR_REMAP|!|r.char:char H:remap|.|wygląd postaci
364|PED_GRAPHIC|!|r.char:char h:remap H:graphic xx|.|wygląd i rodzaj sylwetki postaci
306|CHAR_DRIVE_AGGR|!|r.char:char B.switch:state x|.|jeździ agresywnie
307|CHAR_DRIVE_SPEED|!|r.char:char xx f:speed|.|największa prędkość jazdy
383|SET_RUN_SPEED|!|r.char:char xx f:speed|.|prędkość biegu
384|SET_STAY_IN_CAR|!|r.char:char B.switch:state x|.|nie wysiada z auta
385|SET_USE_CAR_WEAPON|!|r.char:char B.switch:state x|.|używa broni auta
400|SET_ENTER_STATUS|!|r.char:player B.switch:state x|.|czy gracz może wsiadać i wysiadać
407|SET_ALL_CONTROLS|!|r.char:player B.switch:state x|.|czy gracz panuje nad postacią
153|ADD_GROUP|!|r.char:leader h:count|.|daje postaci tylu ludzi do grupy
235|ADD_CHAR_TO_GROUP|!|r.char:leader r.char:char|.|dołącza postać do grupy
236|REMOVE_CHAR|!|r.char:leader r.char:char|.|usuwa postać z grupy
259|MAKE_LEADER|!|r.char:leader r.char:char|.|postać zostaje szefem grupy
419|DESTROY_GROUP|!|r.char:leader xx|.|rozwiązuje grupę
359|SET_GROUP_TYPE|!|R.char:leader I:type|.|rodzaj grupy
234|CHECK_NUM_ALIVE|?|r.char:leader h:count|.|w grupie żyje co najmniej tylu?
237|SET_MIN_ALIVE|!|r.char:leader h:count|.|ilu ma przeżyć
254|IS_GROUP_IN_CAR|?|r.char:leader xx|.|cała grupa w aucie?
258|ADD_CHAR_TO_GANG|!|r.char:char s:gang|.|postać należy do gangu
408|SET_FAV_CAR|!|r.char:char xx I.car:model|.|auto, jakim postać lubi jeździć
166|DRIVER_OUT_CAR|!|r.char:driver xx|.|każe postaci wysiąść
167|CHAR_TO_DRIVE_CAR|!|r.char:char r.car:car|.|sadza postać za kierownicą
171|CHAR_TO_BACKDOOR|!|r.char:char r.car:car|.|postać do tylnych drzwi auta
169|SEND_CAR_TO_BLOCK|!|r.car:car xx p:pos|.|auto jedzie do kratki
170|GIVE_DRIVER_BRAKE|!|r.car:car xx|.|kierowca hamuje
175|CAR_DRIVE_AWAY|!|r.car:car xx|.|auto odjeżdża
368|STOP_CAR_DRIVE|!|r.char:driver xx|.|auto, w którym siedzi postać, staje
253|KILL_ALL_PASSENG|!|r.car:car xx|.|zabija pasażerów
155|CHANGE_CAR_REMAP|!|r.car:car H:remap|.|lakier auta
157|CHECK_CAR_MODEL|?|r.car:car h.car:model|.|auto jest tego modelu?
158|CHECK_CAR_REMAP|?|r.car:car h:remap|.|auto ma ten lakier?
159|CHECK_CAR_BOTH|?|r.car:car h.car:model h:remap xx|.|model i lakier się zgadzają?
278|CHANGE_CAR_LOCK|!|r.car:car h.lock:lock|.|zamek w drzwiach
303|SET_CAR_GRAPHIC|!|r.car:car xx H:number xx|.|numer na dachu
310|GIVE_CAR_ALARM|!|r.car:car xx|.|zakłada alarm
311|CAR_BULLETPROOF|!|r.car:car B.switch:state x|.|odporność na kule
312|CAR_ROCKETPROOF|!|r.car:car B.switch:state x|.|odporność na rakiety
313|CAR_FLAMEPROOF|!|r.car:car B.switch:state x|.|odporność na ogień
361|EMERG_LIGHTS|!|r.car:car H.switch:state|.|syrena i światła
374|SET_CAR_JAMMED|!|r.car:car B.switch:state x|.|zacięty gaz
200|CAR_DAMAGE_POS|?|r.car:car h:place|.|auto uszkodzone w tym miejscu?
201|CHECK_PASSENGERS|?|r.car:car h:count|.|w aucie co najmniej tylu pasażerów?
244|CHECK_MAX_PASS|?|r.char:driver h:count|.|auto postaci mieści co najmniej tylu pasażerów?
369|IS_BUS_FULL|?|r.char:driver xx|.|postać siedzi w pełnym autobusie?
370|NO_CHARS_OFF_BUS|!|xx B.switch:state x|.|nikt nie wysiada z autobusów
316|PUT_CAR_ON_TRAILER|!|r.car:car r.car:trailer|.|stawia auto na lawecie
246|IS_TRAILER_ATTACHED|?|r.car:cab r.car:trailer|.|naczepa podpięta?
247|IS_CAR_ON_TRAILER|?|r.car:car r.car:trailer|.|auto na lawecie?
206|GET_CAR_SPEED|!|r.car:car r.counter:to|.|prędkość auta do licznika
207|GET_CHAR_CAR_SPEED|!|r.char:char r.counter:to|.|prędkość auta postaci do licznika
209|GET_MAX_SPEED|!|r.car:car r.counter:to|.|największa prędkość auta do licznika
208|CHECK_CAR_SPEED|?|r.car:car xx f:speed|.|auto jedzie szybciej?
271|REMOTE_CONTROL|!|r.char:player r.car:car|.|gracz steruje autem na odległość
260|PARK|!|r.car:car r.door:door|.|auto parkuje samo w garażu
280|PARK_NO_RESPAWN|!|r.car:car r.door:door|.|jak PARK, bez oddania auta
261|PARK_FINISHED|?|||parkowanie skończone?
188|GET_CAR_FROM_CRANE|!|r.car:car r.crane:crane|.|auto, które niesie dźwig
248|ENABLE_CRANE|!|r.crane:crane xx|.|włącza dźwig
249|DISABLE_CRANE|!|r.crane:crane xx|.|wyłącza dźwig
299|SETUP_MODEL_CHECK|!|H.car:model xx|.|pilnuje, czy zniszczono auto modelu
300|MODEL_CHECK|?|||zniszczono auto pilnowanego modelu?
350|SUPPRESS_MODEL|!|H.car:model xx|.|ten model nie pojawia się w ruchu; -1 znów wszystkie
442|SET_MODEL_WANTED|!|xx H.car:model|.|model, którego szuka skrypt
268 =269|SWITCH_GENERATOR|!|r.generator:generator H.switch:count|.|włącza znajdźkę: ON bez końca albo tyle razy
351 =352|SWITCH_GENERATOR|!|r.generator:generator H.switch:count h.object:model xx|.|włącza znajdźkę i zmienia, co daje
354|DECIDE_POWERUP|!|r.car:car r.generator:generator|.|nagroda zależna od auta (DECLARE_CARLIST)
362|CHECK_OBJ_MODEL|?|r.obj:obj xx I.object:model|.|obiekt jest tego rodzaju?
173|SET_NO_COLLIDE|!|r.car:car xx|.|auto nie zderza się z innymi
142|EXPLODE|!|p:pos|.|wybuch w miejscu
144|EXPLODE|!|r:item xx|.|wybuch rzeczy
399|EXPLODE_LARGE|!|p:pos|.|duży wybuch w miejscu
398|EXPLODE_LARGE|!|r:item xx|.|duży wybuch rzeczy
404|EXPLODE_SMALL|!|p:pos|.|mały wybuch w miejscu
403|EXPLODE_SMALL|!|r:item xx|.|mały wybuch rzeczy
406|EXPLODE_NO_RING|!|p:pos|.|wybuch bez kręgu ognia w miejscu
405|EXPLODE_NO_RING|!|r:item xx|.|wybuch bez kręgu ognia rzeczy
143|EXPLODE_BUILDING|!|p:pos B.face:face xxx|.|wybuch na ścianie budynku
141|ADD_SCORE|!|r.char:player xx i:money|.|pieniądze razy mnożnik
342|ADD_SCORE|!|r.char:player xx R.counter:money|.|pieniądze z licznika razy mnożnik
392|ADD_SCORE_NO_MULT|!|r.char:player xx i:money|.|pieniądze bez mnożnika, także ujemne
194|CHECK_SCORE|?|r.char:player xx i:money|.|gracz ma więcej pieniędzy?
195|GET_SCORE|!|r.char:player r.counter:to|.|pieniądze gracza do licznika
281|ADD_LIVES|!|r.char:player h:count|.|dodaje żyć
192|CHECK_NUM_LIVES|?|r.char:player h:count|.|gracz ma więcej żyć?
193|GET_NUM_LIVES|!|r.char:player r.counter:to|.|życia do licznika
282|ADD_MULTIPLIER|!|r.char:player h:count|.|podnosi mnożnik
196|CHECK_MULTIPLIER|?|r.char:player h:count|.|mnożnik większy?
197|GET_MULTIPLIER|!|r.char:player r.counter:to|.|mnożnik do licznika
163|CLEAR_WANTED_LEVEL|!|r.char:player xx|.|policja daje spokój
164|ALT_WANTED_LEVEL|!|r.char:player B:stars x|.|podnosi pościg do tylu głów
421|ALTER_WANTED_LEVEL|!|r.char:player B:stars x|.|ustawia pościg na tyle głów
318|CHECK_HEADS|?|r.char:player h:stars|.|ściga więcej głów niż tyle?
418|CHANGE_POLICE|!|xx H:stars|.|największy możliwy pościg
198|CHECK_RESPECT_GREATER|?|r.char:player h:respect s:gang xx|.|szacunek gangu większy? (-5 do 5)
199|CHECK_RESPECT_LESS|?|r.char:player h:respect s:gang xx|.|szacunek gangu mniejszy?
231|CHECK_RESPECT_IS|?|r.char:player h:respect s:gang xx|.|szacunek gangu równy?
225|SET_CHAR_RESPECT|!|s:gang h:respect r.char:player xx|.|ustawia szacunek gangu
262|CHANGE_RESPECT|!|s:gang h:respect r.char:player xx|.|zmienia szacunek gangu
393|CHANGE_GANG_RESP|!|s:gang h:respect r.char:player xx|.|zmienia szacunek gangu i jego wrogów
224|SET_GANG_RESPECT|!|s:gang h:reaction s:other xx|.|jak gang odbiera zabicie członka innego gangu
232|IS_CHAR_IN_GANG|?|r.char:char s:gang|.|postać należy do gangu?
365|MAKE_MUGGERS|!|xx B.switch:state x|.|wszyscy przechodnie to złodzieje
373|SET_SHADING_LEV|!|xx H:level|.|cieniowanie mapy
226|SET_AMBIENT_LEVEL|!|f:level H:time xx|.|jasność otoczenia (0-1) i czas przejścia
220|CHANGE_INTENSITY|!|r.light:light H:intensity|.|siła światła
221|CHANGE_COLOUR|!|r.light:light xx I:colour|.|kolor światła
222|CHANGE_RADIUS|!|r.light:light xx f:radius|.|zasięg światła
177|OPEN_DOOR|!|r.door:door xx|.|otwiera bramę
178|CLOSE_DOOR|!|r.door:door xx|.|zamyka bramę
179|SET_DOOR_AUTO|!|r.door:door xx|.|brama działa sama
180|SET_DOOR_MANUAL|!|r.door:door xx|.|bramą rządzi skrypt
265|UPDATE_DOOR|!|r.door:door o.car:target|.|dla kogo otwiera się brama
181|ROAD_ON_OFF|!|c:block B.switch:state|.|czy ruch może jechać tą kratką
182|ADD_NEW_BLOCK|!|c:block xxxxx|.|nowa pusta kratka mapy
183|REMOVE_BLOCK|!|c:block B.switch:drop|.|usuwa kratkę mapy
184|LOWER_LEVEL|!|d:from d:to|.|obniża teren w prostokącie
185|CHANGE_BLOCK_SIDE|!|c:block B:side H:tile xx|.|kafelek ściany: 1 zachód, 2 wschód, 3 północ, 4 południe
186|CHANGE_BLOCK_LID|!|c:block B:side H:tile xx|.|kafelek wierzchu (strona 5)
187|CHANGE_BLOCK_TYPE|!|c:block B:side H:value xx|.|rodzaj kratki (6 spadek i grunt, 7 strzałki)
227|CHECK_PHONE|?|r.obj:phone xx|.|telefon odebrany?
228|CHECK_PHONETIMER|?|r.obj:phone xx|.|telefon przestał dzwonić?
229|STOP_PHONE_RING|!|r.obj:phone xx|.|telefon milknie
245|SET_PHONE_DEAD|!|r.obj:phone xx|.|telefon głuchnie na dobre
168|ANSWER_PHONE|!|r.obj:phone xx r.char:char xx h:timer xx|.|telefon dzwoni i czeka na postać tyle klatek
263|PHONE_TEMPLATE|!|t:text r.counter:done r.counter:on_other s.mission:mission2 r.counter:failed r.counter:on_1 r.counter:on_2 r.counter:on_3 s:gang H:respect s.mission:mission1 xx|.|rozmowa telefonu gangu, która daje dwie misje
329|DO_EASY_PHONE|!|t:text r.counter:done xxxx r.counter:failed r.counter:on_1 r.counter:on_2 r.counter:on_3 s:gang H:respect s.mission:mission xx|.|rozmowa telefonu gangu z jedną misją
215|ENABLE_THREAD|!|r.thread:trigger xx|.|uzbraja wyzwalacz TRIGGER_...
216|DISABLE_THREAD|!|r.thread:trigger xx|.|rozbraja wyzwalacz
438|DO_SAVE_GAME|!|r.thread:trigger xx p:pos q:size|.|zapis gry w kościele
277|SAVE_GAME|!|||zapisuje grę
288/290 =289 =291|START_BONUS|!|S:zone B.subtype:kind b:remap b:count B.switch:exact o.any:what H:seconds h.car:other H:money xx r.bonus:bonus B.cause:cause x|bonus kind what count seconds money=0 cause=any other=-1 remap=-1 exact=ON zone=-1|zadanie: zniszcz albo zabij tylu w tyle sekund
292|CHECK_BONUS_PASSED|?|r.bonus:bonus xx|.|zadanie zaliczone?
293|CHECK_BONUS_FAILED|?|r.bonus:bonus xx|.|zadanie niezaliczone?
294|CHECK_BONUS_OVER|?|r.bonus:bonus xx|.|zadanie skończone, tak czy inaczej?
402|STORE_BONUS|!|r.bonus:bonus r.counter:to|.|postęp zadania do licznika
422|START_KILL_FRENZY|!|r.thread:trigger t:text r:icon r.char:player H.kfweapon:weapon xx|.|początek szaleństwa: ikona znika, gracz dostaje broń
423|DO_KILL_FRENZY|!|r.bonus:bonus r.timer:timer I:seconds r.screen:screen r.counter:counter H:total t:text r.char:player H:reward I:value|.|prowadzi szaleństwo do końca; nagroda 1 pieniądze, 2 mnożnik, 3 życia
161|DELAY_HERE|!|-1 H:frames|.|czeka tyle klatek (30 na sekundę)
162|DELAY|?|-1 H:frames|.|prawda, dopóki nie minie tyle klatek
257|DO_NOWT|!|||nic przez jedną klatkę
391|FINISH_MISSION|!|||sprząta po misji: auta, postacie i obiekty, które utworzyła
319|FINISH_LEVEL|!|xx h:bonus|bonus=0|kończy poziom
424|SET_BONUS_RATING|!|xx t:text|.|tekst oceny poziomu dodatkowego
283|SET_DIR_OF_TVVAN|!|q:pos xxxx|.|dokąd celuje antena wozu telewizyjnego
445|SAVE_RESPECT|!|||zapamiętuje szacunek gangów
446|RESTORE_RESPECT|!|||przywraca szacunek gangów
"""

SIZES = {"B": 1, "b": 1, "x": 1, "H": 2, "h": 2, "a": 2, "r": 2, "o": 2, "l": 2, "s": 2, "S": 2, "z": 2, "t": 2, "-1": 2,
         "I": 4, "i": 4, "R": 4, "f": 4, "c": 3, "d": 2, "p": 12, "q": 8}
FORMATS = {"B": "<B", "b": "<b", "H": "<H", "h": "<h", "a": "<H", "I": "<I", "i": "<i"}
GROUND = 255.0  # a z of 255: the ground at (x, y), as the game finds it
FIX = 16384  # Fix16 has 14 fraction bits


@dataclass(frozen=True)
class Field:
    type: str
    names: str  # the list its names come from, or the kind of thing it refers to
    name: str  # "" = nothing the source gives
    at: int  # in the body


@dataclass
class Command:
    id: int
    ground_id: int  # the form without a z, or 0
    name: str
    kind: str
    fields: list
    size: int
    args: list  # (Field, default text or None)
    help: str
    also: list = field(default_factory=list)  # further ids of the same thing

    @property
    def declares(self):
        return self.kind not in "?!#"

    def usage(self):
        words = []
        for f, default in self.args:
            words.append("[%s]" % f.name if default is not None else f.name)
        if self.declares:
            return "%s nazwa%s" % (self.name, " = " + " ".join(words) if words else "")
        if self.kind == "#" and not words:
            return self.name
        return "%s (%s)" % (self.name, ", ".join(words))


def _body(text):
    fields, at = [], 0
    for word in text.split():
        spec, _, name = word.partition(":")
        if name:
            kind, _, names = spec.partition(".")
            fields.append(Field(kind, names, name, at))
            at += SIZES[kind]
            continue
        for part in re.findall(r"-1|.", spec):  # bytes no script sets
            fields.append(Field(part, "", "", at))
            at += SIZES[part]
    return fields, at


def _read_table():
    out = []
    for line in TABLE.strip().splitlines():
        ids, name, kind, body, args, text = line.split("|")
        fields, size = _body(body)
        named = {f.name: f for f in fields if f.name}
        if args == ".":
            order = [(f, None) for f in fields if f.name]
        else:
            order = [(named[w.split("=")[0]], w.split("=")[1] if "=" in w else None) for w in args.split()]
        first, *others = ids.split()
        if first.startswith("="):  # a form only the decompiler meets
            first, others = first[1:], []
            text = None
        number, _, ground = first.partition("/")
        also = [int(n) for o in others for n in o.lstrip("=").split("/")]
        out.append(Command(int(number), int(ground or 0), name, kind, fields, size, order, text, also))
    return out


COMMANDS = _read_table()
BY_ID = {}
for _c in COMMANDS:
    for _n in (_c.id, _c.ground_id, *_c.also):
        if _n:
            BY_ID[_n] = _c
BY_NAME = {}  # name -> its forms, tried in this order
for _c in COMMANDS:
    if _c.help is not None:
        BY_NAME.setdefault(_c.name, []).append(_c)
CORE = {c.name: c for c in COMMANDS if c.kind == "#"}

# Orders the game runs while it loads the script, wherever they stand (ScriptThread::ExecOpCode); a mission's file is not read
# that way. ALSO_RUN: the ones it runs like any other order as well.
ALSO_ASK = {"GET_CAR_FROM_CRANE"}  # orders that also answer yes or no: whether there is one
ALSO_RUN = {"SET_GANG_INFO"}
AT_LOAD = {c.name for c in COMMANDS if c.name.startswith("DECLARE_")} | ALSO_RUN | {
    "RADIO_STATION", "SET_DOOR_INFO", "SET_STATION", "SET_EMPTY_STATION"}
FINDS_GROUND = {"IS_CAR_IN_BLOCK", "SET_GANG_INFO"}  # a z of 255 is the ground there too, without a form of their own


# -- names for numbers ------------------------------------------------------------------------------------------------

def _enum(name):
    """An enum of Source/enums.hpp: {its names in upper case, without the number at the end: value}."""
    global _enums
    if _enums is None:
        _enums = open(os.path.join(SOURCE, "enums.hpp"), encoding="utf-8").read()
    body = re.search(r"namespace %s\s*\{\s*enum\s*\{(.*?)\};" % name, _enums, re.S).group(1)
    out, value = {}, -1
    for word, number in re.findall(r"^\s*(\w+)\s*(?:=\s*(0x[0-9a-fA-F]+|\d+))?\s*,?", re.sub(r"//.*", "", body), re.M):
        value = int(number, 0) if number else value + 1
        out.setdefault(re.sub(r"_%d$" % value, "", word).upper(), value)
    return out


_enums = None
_lists = {}
_FIXED = {
    "switch": {"ON": 1, "OFF": 0},
    "face": {"LEFT": 1, "RIGHT": 2, "TOP": 3, "BOTTOM": 4},
    "open": {"ANY_PLAYER": 0, "ANY_CAR": 1, "ONE_CAR": 2, "ONE_MODEL": 3, "ONE_CHAR_ON_FOOT": 4, "NONE": 5, "ANY_PLAYER_ONE_CAR": 6},
    "close": {"NEVER": 0, "TIME_DELAY": 1, "WHEN_CLEAR": 2, "WHEN_OPEN_RULE_FAILS": 3},
    "subtype": {"CARS": 0, "CHARS": 1, "GANG_CARS": 2, "GANG_CHARS": 3},
}
_ENUMS = {"car": "car_model_enum", "occupation": "ped_ocupation_enum", "weapon": "weapon_type", "object": "objects",
          "objective": "objectives_enum", "search": "threat_search_enum", "react": "threat_reaction_enum", "lock": "Car_Door_Lock"}
LISTS = (*_FIXED, *_ENUMS, "cause", "kfweapon", "any")
# The phones of the game's own scripts: the blue one in the street and the three gangs', which get an arrow on the screen.
_PHONES = {"PHONE": 163, "PHONE_RED": 176, "PHONE_YELLOW": 178, "PHONE_GREEN": 180}


def names(which):
    """{name: number} of a list of LISTS."""
    if which not in _lists:
        if which in _FIXED:
            found = dict(_FIXED[which])
        elif which == "kfweapon":
            found = {**names("weapon"), "NONE": 28}
        elif which == "cause":
            found = _causes()
        elif which == "any":
            found = {**names("car"), **names("occupation")}
        else:
            found = _enum(_ENUMS[which])
        if which == "object":  # COLLECT_NN, the pickups by number as the mission scripts of the game name them
            found.update(_PHONES)
            found.update({"COLLECT_%02d" % n: 200 + n for n in range(100)})
        _lists[which] = found
    return _lists[which]


def _causes():
    text = open(os.path.join(SOURCE, "ped_death_cause.hpp"), encoding="utf-8").read()
    return {re.sub(r"_%s$" % v, "", w).upper(): int(v) for w, v in re.findall(r"(\w+)\s*=\s*(\d+)", text)}


def name_of(which, value):
    """The first name of a number, or None."""
    for word, number in names(which).items():
        if number == value:
            return word
    return None


# -- the bytes ----------------------------------------------------------------------------------------------------------

def fix16(value):
    return int(round(float(value) * FIX))


def pack(command, values):
    """The body from {field name: number, or a tuple for a point}; ValueError names what does not fit."""
    body = bytearray(command.size)
    for f in command.fields:
        if f.type == "-1":
            struct.pack_into("<H", body, f.at, 0xFFFF)
        if not f.name:
            continue
        value = values[f.name]
        try:
            if f.type in "pq":
                struct.pack_into("<%di" % len(value), body, f.at, *value)
            elif f.type in "cd":
                struct.pack_into("<%dB" % len(value), body, f.at, *value)
            elif f.type == "f":
                struct.pack_into("<i", body, f.at, value)
            else:
                form = FORMATS.get(f.type, "<I" if f.type == "R" else "<H")
                if value < 0 and form[1].isupper():  # -1 = none, also where the game reads it without a sign
                    value += 1 << 8 * struct.calcsize(form)
                struct.pack_into(form, body, f.at, value)
        except struct.error:
            raise ValueError("%s: liczba poza zakresem" % f.name)
    return bytes(body)


def unpack(command, body):
    """The other way: {field name: number or tuple}; Fix16 values as they are in the file."""
    out = {}
    for f in command.fields:
        if not f.name:
            continue
        if f.type in "pq":
            out[f.name] = struct.unpack_from("<%di" % (SIZES[f.type] // 4), body, f.at)
        elif f.type in "cd":
            out[f.name] = tuple(body[f.at:f.at + SIZES[f.type]])
        else:
            form = "<i" if f.type == "f" else FORMATS.get(f.type, "<I" if f.type == "R" else "<H")
            out[f.name] = struct.unpack_from(form, body, f.at)[0]
    return out
