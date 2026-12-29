# reG2-3D — how a session works on this repo

The user writes in Polish and works on the 3D layer of this GTA2 port (C++ in `port/3D/` + the Blender car/ped
builders in `tools/models/blender/`). The 3D work log lives in `docs-3d/`.

## Every turn ends with a commit **and a push**

The user watches `https://github.com/Kaczi249/reG2-3D` (`origin`, branch `main`). In turn 264 four commits
(t260–t263) were found sitting on the local disk for seven hours because the workflow scripted `git commit` and
never `git push`.

1. Commit the turn as `t<N>: <what changed>` (one line, no body needed) with the trailer
   `Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>`.
2. **Push right after**: `git push origin main`. `git config core.hooksPath tools/repo/git-hooks` is set in this
   clone, so `tools/repo/git-hooks/post-commit` also pushes every `main` commit in the background
   (`REG2_NO_AUTOPUSH=1` turns it off). A session that finds no hook installed should re-run that `git config` (or `sh tools/repo/setup_checkout.sh`, which also adds the upstream remotes).
3. Then run `python3 tools/repo/upstream_report.py --check` — the ledger reads the committed state
   (`git diff <merge-base> HEAD`), so it has to be run **after** the commit.
4. If the push fails (offline), say so and push at the start of the next turn instead of leaving it silent.

## Docs per turn

- `docs-3d/STATUS-3D.md` — append one `## Turn <N> — <title>` section at the very end of the file, opened by the
  compact block from the file's header: `- **Date:**`, `- **Area:**` (cars | renderer | peds | weapons | props |
  textures | frontend | input | audio | build | docs), `- **Files:**`, `- **Verified:**` (the numbers a check
  printed), then `**Problem.**` / `**Fix.**` / `**Measured.**`. Then run
  `python3 tools/repo/status_log.py --index` (refreshes `docs-3d/status/INDEX.md`, one row per turn); when
  STATUS-3D.md passes ~4 000 lines run `python3 tools/repo/status_log.py --rotate` — it moves the oldest turns into
  `docs-3d/status/tNNNN-MMMM.md`. The standing task list is the `## Open items` section at the top of
  STATUS-3D.md (open items only; edit it in the same turn when something closes or opens). The full journal is in
  STATUS-3D.md + `docs-3d/status/` — grep `status/INDEX.md` to find a turn.
- `docs-3d/REFERENCE-3D.md` — the switch/behaviour reference; add a line for every new `REG2_3D_*` switch or changed
  behaviour.
- `docs-3d/README-3D.md` — the short way in (layout, build, testing, menus, pipeline, the list of documents); keep
  it short and current, the detail goes to REFERENCE-3D.md.
- `docs-3d/CARS-PLAN.md` — the car workstream's plan (no turn copies: the journal is STATUS-3D.md + `status/`).
- There is no `PLAN-3D.md` any more — the turn-by-turn outline is the generated `docs-3d/status/INDEX.md`.

## Running the game while working

The user does **not** want a game window popping up on his desktop: run the game hidden and windowless, in the
background, from the test folder that has its own registry with `skip_frontend`:

```
GAME_DIR="${GTA2_DIR:-${RECOMPLAUNCHER_DATA:-$HOME/.local/share/reG2-3D}}"   # game data folder (the first start fills the per-user one)
REG2="$(pwd)/release/release-linux/reG23D"
cd "$GAME_DIR" && SDL_AUDIODRIVER=dummy GTA2_NO_MESSAGEBOX=1 \
  REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1 REG2_3D_API=4599 "$REG2" > log 2>&1 &
```

That test folder's `player/` is a link to the user's real profiles and saves: never save, quit-and-save or finish a
game there. A test that plays or saves gets a folder of its own (a link to `data/`, copies of `gta2_registry.ini` and
`player/`) passed as `GTA2_DIR`.

Wait ~40 s for the API, then drive it with `tools/audit/gameapi.py` (`state`, `tp x,y`, `view tpp`, `yaw`,
`pitch`, `dist`, `hour h`, `shot <png>`, `env NAME VALUE`, `quit`). Never `pkill` — stop the game by its PID or with
`gameapi.py quit`. The repository has no `GTA2 DATA`: use `$GTA2_DIR` / `$RECOMPLAUNCHER_DATA` (or `--data`) for
existing files; otherwise the first start asks for the game folder and installs into the per-user reG2 folder.

Build: `tools/build.sh` (tree `build/build-linux`, runtime `release/release-linux` with `reG23D` and `assets.pak`);
`tools/build.sh linux|linux-portable|windows|android|all` builds the others the same way into `release/release-<target>` —
Windows is a llvm-mingw build in `build/tools/`, Android a Gradle build with the SDK/NDK in `build/tools/`.
`build/` and `release/` are ignored by git. One checkout is used on both Linux and Windows: the per-host trees sit
side by side (`build/build-linux`/`build-windows`, `release/release-linux`/`release-windows`,
`build/tools/llvm-mingw-linux`/`llvm-mingw-win`; the script unpacks the toolchain for the running host from
`build/tools/dl`), and `.vscode/settings.json` uses the host-guarded presets in `port/CMakePresets.json` — do not
switch the settings to one OS. On a Windows host (the user's current machine, checkout
`D:\Games\GTA 2\reG2-3D`, a path with a space) the scripts run from Git Bash
(`& 'C:\Program Files\Git\bin\sh.exe' tools/build.sh windows`), `cmake`/`ninja` come from `pip`, and the
runtime is `release/release-windows/reG23D.exe` (hidden run: isolate a game folder via `GTA2_DIR` with junctions to
`%APPDATA%\reG2-3D` and its own registry — `docs-3d/REFERENCE-3D.md`, "Moving the checkout"). Blender on Windows is
`C:\Program Files\Blender Foundation\Blender 5.3\blender.exe` (on the user `PATH` since turn 327).
Car models: `python3 tools/models/carsmith/build.py --only N --install` (no Blender; 83 of them, and the game build
rebuilds them when the generator changes — `docs-3d/models-kb/14-carsmith.md`; the user often says
"popraw model X" meaning one car's generator, not the .glb).
