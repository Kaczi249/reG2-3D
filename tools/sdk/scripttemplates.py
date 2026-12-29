"""Ready pieces of script to start from: the level's own part, and jobs given over a phone. They name the places of the level
(levelscripts.py), so they fit every seed; the jobs work as they are and are meant to be changed."""
import re

MAIN = '''// Skrypt poziomu. Gracz nazywa się p1, a miejsca place_... są liczone z mapy: pasują do każdego ziarna.

COUNTER on_mission              // 1, gdy trwa misja
DECLARE_MISSION (p1, on_mission)
TEXT 8001 = "Tym razem się nie udało. Zlecenie czeka przy telefonie."

LEVELSTART
    DEATH_ARR_STATE (p1, ON)    // śmierć i aresztowanie przerywają misję
LEVELEND
'''

PHONE = '''// Misja {title}: zaczyna się, gdy gracz podejdzie do telefonu.

COUNTER {name}_done
OBJECT {name}_phone = {phone} 0 PHONE
TRIGGER_PHONE {name}_rings = p1 {name}_phone {name}_answer
ARROW {name}_arrow

LEVELSTART
    POINT_ARROW_AT ({name}_arrow, {name}_phone)
LEVELEND

FUNCTION {name}_answer
    IF on_mission == 0 AND {name}_done == 0
        REMOVE_ARROW ({name}_arrow)
        LAUNCH_MISSION ({name})
        IF {name}_done == 1
            DISABLE_THREAD ({name}_rings)
            SET_PHONE_DEAD ({name}_phone)
        ELSE
            POINT_ARROW_AT ({name}_arrow, {name}_phone)
        ENDIF
    ENDIF
ENDFUNCTION

MISSION {name}
{body}
    // po misji, także po śmierci i aresztowaniu
    FUNCTION cleanup
        REMOVE_ARROW (marker)
{tidy}        FINISH_MISSION
        on_mission = 0
    ENDFUNCTION

    MISSIONSTART
        GOSUB main
        GOSUB cleanup
    MISSIONEND
ENDMISSION
'''

DELIVERY = ('''    CAR van
    ARROW marker
    TIMER clock
    COUNTER frames
    COUNTER inside

    FUNCTION main
        on_mission = 1
        DISPLAY_MESSAGE ("{label}")
        DISPLAY_BRIEF ("Furgonetka stoi niedaleko. #Odstaw ją# na miejsce, zanim ktoś się zorientuje.")
        van = CREATE_CAR ({road}, {road}_angle, VAN)
        POINT_ARROW_AT (marker, van)

        WHILE NOT IS_CHAR_IN_CAR (p1, van)
            IF IS_CAR_WRECKED (van)
                GOSUB failed
                RETURN
            ENDIF
        ENDWHILE

        DISPLAY_BRIEF_NOW ("Masz trzy minuty. Jedź za strzałką.")
        POINT_ARROW_3D (marker, {far})
        DISPLAY_TIMER (clock, 180)
        frames = 5400                   // te same trzy minuty: 30 klatek na sekundę
        inside = 1

        WHILE_EXEC NOT (CAR_IN_AREA (van, {far}, (5.0, 5.0)) AND IS_CHAR_IN_CAR (p1, van))
            --frames
            IF IS_CAR_WRECKED (van) OR frames <= 0
                GOSUB failed
                RETURN
            ENDIF
            IF inside == 1 AND NOT IS_CHAR_IN_CAR (p1, van)
                inside = 0
                POINT_ARROW_AT (marker, van)
                DISPLAY_BRIEF_NOW ("Wracaj do furgonetki!")
            ENDIF
            IF inside == 0 AND IS_CHAR_IN_CAR (p1, van)
                inside = 1
                POINT_ARROW_3D (marker, {far})
            ENDIF
        ENDWHILE

        {name}_done = 1
        ADD_SCORE (p1, 20000)
        DISPLAY_MESSAGE ("Zlecenie wykonane!", 1)
        DISPLAY_BRIEF_NOW ("Dobra robota. Pieniądze są twoje.")
    ENDFUNCTION

    FUNCTION failed
        DISPLAY_MESSAGE ("Zlecenie przepadło!", 2)
        DISPLAY_BRIEF_NOW ("Szkoda. Zadzwoń, gdy zechcesz spróbować jeszcze raz.")
    ENDFUNCTION
''', "        CLEAR_TIMERS (clock)\n")

TARGET = ('''    CHAR target
    CHAR guard
    ARROW marker

    FUNCTION main
        on_mission = 1
        DISPLAY_MESSAGE ("{label}")
        DISPLAY_BRIEF ("Ktoś za dużo mówi. #Ucisz go#. Pilnuje go ochroniarz.")
        GIVE_WEAPON (p1, PISTOL, 50)

        target = CREATE_CHAR ({far}, 0, 5, CRIMINAL)
        guard = CREATE_CHAR ({far} + (0, 1.5), 180, 7, CRIMINAL)
        GIVE_WEAPON (guard, PISTOL)
        SET_CHAR_OBJ (target, GUARD_SPOT, {far})
        SET_CHAR_OBJ (guard, GUARD_SPOT, {far} + (0, 1.5))
        SET_THREAT_REACT (guard, REACT_AS_NORMAL)
        POINT_ARROW_AT (marker, target)

        WHILE NOT HAS_CHAR_DIED (target)
            DO_NOWT
        ENDWHILE

        {name}_done = 1
        ADD_SCORE (p1, 30000)
        DISPLAY_MESSAGE ("Zlecenie wykonane!", 1)
        DISPLAY_BRIEF_NOW ("Cisza jest złotem. Oto twoje.")
    ENDFUNCTION
''', "")

RACE = ('''    ARROW marker
    TIMER clock
    COUNTER frames
    COUNTER lap                     // który punkt jest następny

    FUNCTION main
        on_mission = 1
        lap = 0
        DISPLAY_MESSAGE ("{label}")
        DISPLAY_BRIEF ("Trzy punkty, pięć minut. #Weź jakieś auto# i jedź za strzałką.")
        POINT_ARROW_3D (marker, {far_a})
        DISPLAY_TIMER (clock, 300)
        frames = 9000

        WHILE_EXEC lap < 3
            --frames
            IF frames <= 0
                DISPLAY_MESSAGE ("Za wolno!", 2)
                RETURN
            ENDIF
            IF lap == 0 AND LOCATE_CHAR_ANY (p1, {far_a}, (6.0, 6.0))
                lap = 1
                POINT_ARROW_3D (marker, {far_b})
                DISPLAY_BRIEF_NOW ("Pierwszy punkt zaliczony!")
            ELSEIF lap == 1 AND LOCATE_CHAR_ANY (p1, {far_b}, (6.0, 6.0))
                lap = 2
                POINT_ARROW_3D (marker, {phone})
                DISPLAY_BRIEF_NOW ("Drugi też. Teraz z powrotem pod telefon!")
            ELSEIF lap == 2 AND LOCATE_CHAR_ANY (p1, {phone}, (6.0, 6.0))
                lap = 3
            ENDIF
        ENDWHILE

        {name}_done = 1
        ADD_SCORE (p1, 15000)
        DISPLAY_MESSAGE ("Rekord trasy!", 1)
    ENDFUNCTION
''', "        CLEAR_TIMERS (clock)\n")

JOBS = {"delivery": ("Dostawa auta", DELIVERY), "target": ("Zlecenie na osobę", TARGET), "race": ("Wyścig przez punkty", RACE)}


def unused(source, pattern, count, wanted=1):
    """The first places no script names yet; when all are taken, from the first again."""
    names = [pattern % n for n in range(1, count + 1)]
    free = [n for n in names if not re.search(r"\b%s\b" % n, source)]
    return [(free + names)[n] for n in range(wanted)]


def job(kind, name, label, source=""):
    """The source of a new job; `source`: all the scripts there are, whose places it leaves to them."""
    label = " ".join(label.replace('"', "'").replace("\\", "/").split())
    body, tidy = JOBS[kind][1]
    far = unused(source, "place_far_%d", 6, 2)
    words = {"name": name, "label": label, "title": "„%s”" % label, "phone": unused(source, "place_near_%d", 4)[0],
             "road": unused(source, "place_road_%d", 6)[0], "far": far[0], "far_a": far[0], "far_b": far[1]}
    return PHONE.format(body=body.format(**words), tidy=tidy, **words)
