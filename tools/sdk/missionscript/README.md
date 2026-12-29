# Mission scripts

`missionscript` turns script source (`.mis`) into the files the game loads, and the game's own files back into source. It needs
only Python, and nothing of the game data is written. In the SDK it is the *Skrypty* tab; on the command line:

```sh
python3 tools/sdk/sdk.py compile <project folder>      # faults, line by line
python3 tools/sdk/sdk.py decompile ste --out ste.mis   # a city's script with all its jobs
```

## In a project

Files in `scripts/` are compiled as one script, together with what the generator made. All names are shared, and every file may
have its own `LEVELSTART` part; they run one after another, `main.mis` last (so that is where a main loop belongs).

| Name | What it is |
|---|---|
| `p1` | the player |
| `car_00` .., `gen_00` .. | the level's parked cars and pickups |
| `place_start` | where the player starts |
| `place_near_1` .. `4` | pavement a short walk from there |
| `place_far_1` .. `6` | pavement far from there and from one another |
| `place_road_1` .. `6`, `place_road_1_angle` .. | a lane of a straight street and its direction |

The places are worked out from the map, so a script that uses them fits every seed.

## The language

```
COUNTER stage = 0                               // KIND name = values; made when the level loads
CONST depot = (120.5, 64.5, 2.0)                // a number, a name, a text or a place
TEXT hurry = "Get a #move# on!"                 // # turns the other colour on and off

FUNCTION greet
    DISPLAY_BRIEF ("!zHello")                   // a text in place; !z in front = a Zaibatsu message
ENDFUNCTION

LEVELSTART
    GOSUB greet
    stage = stage + 1                           // = with + - * / %, and ++stage, --stage
LEVELEND

MISSION courier                                 // a file of its own, loaded by LAUNCH_MISSION (courier)
    CAR van                                     // declared only: a mission makes its things itself
    FUNCTION main
        van = CREATE_CAR (depot + (1.5, 0), 90, VAN)
        WHILE NOT IS_CHAR_IN_CAR (p1, van)
            IF IS_CAR_WRECKED (van) OR stage > 3
                RETURN
            ENDIF
        ENDWHILE
    ENDFUNCTION
    MISSIONSTART
        GOSUB main
    MISSIONEND
ENDMISSION
```

* `IF / ELSEIF / ELSE / ENDIF`, `WHILE / ENDWHILE`, `AND`, `OR`, `NOT`, parentheses, `GOTO place` with `place:`. AND binds
  before OR, and a condition may go on in the next line when that starts with AND or OR.
* The game does one command per frame (30 a second). Everything between `EXEC` and `ENDEXEC` happens in one frame, and so does
  each round of a `WHILE_EXEC`; that is what a loop that counts frames or watches several things needs.
* x grows to the east, y to the south. A z may be left out: the ground is used. Angles: 0 south, 90 east, 180 north, 270 west.
* A `TEXT` with a number instead of a name replaces a text of the game: `TEXT 8001 = "..."` is what a failed job says.
* Commands and their values are listed in `commands.py`, and in the SDK's window with a search.

## What the game does with it

* A job that death or arrest is to end needs `DECLARE_MISSION (p1, counter)`, that counter at 1 while it runs, and
  `DEATH_ARR_STATE (p1, ON)`. The game then leaves the function `MISSIONSTART` called first and goes on after its GOSUB, so
  the order `GOSUB main`, `GOSUB cleanup` always cleans up.
* `PHONE_GREEN`, `PHONE_YELLOW` and `PHONE_RED` are a gang's: outside its zone, or a third of a colour, the game ends with an
  error. The SDK says so when it compiles. `PHONE` works anywhere.
* Two people made in the same spot kill each other (the compiler warns).
* A `TRIGGER_PHONE` stays armed until `DISABLE_THREAD`.
* A script holds 6000 commands, 4464 if it has missions; a mission 1536 commands and 20000 bytes; there can be 31 of them.

## Files

| File | |
|---|---|
| `commands.py` | the table of commands: numbers, layout, values, help |
| `compiler.py` | source → `.scr`, a file for each mission, and the texts |
| `decompiler.py` | `.scr` → source; IF and WHILE are found again, what does not fit them stays a GOTO |
| `gametext.py` | the text files (`.gxt`), and a copy of them with a script's own texts |
