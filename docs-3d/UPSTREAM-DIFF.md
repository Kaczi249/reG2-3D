# reG2-3D versus upstream reG2 — what is ours and what is theirs

This file is an inventory of the differences between our 3D branch and upstream reG2, and of the rules by which those differences are kept.
It complements [UPSTREAM-3D.md](./UPSTREAM-3D.md) (why and where the 3D code sits in the tree).

## Status at turn 251 (this section supersedes the details further down)

- **Sync is git again.** `tools/repo/sync_upstream.py` fetches `gta2_re` (the original game sources, the base —
  only files that exist *only* there are copied, never an existing one) and then `reG2` (the fork) with a real
  `git merge upstream/main`; at the end it verifies from a snapshot that every file we added or edited is still
  there and still differs from upstream (`[verify] every change of ours is still in the tree`). The hand-written
  `OURS` list of the no-git version was stale (it would have overwritten `port/src/gun_fx.cpp` and others) and is
  gone. `docs-3d/upstream_report.py` now reads the ledger from git (merge base vs HEAD) — the `../reG2` folder it
  used to read does not exist any more.
- **Upstream `0e1908148` merged** (9 commits: `PortEffects::EndGame` resets for the effects, glyph composer, saves);
  conflicts were only in `port/CMakeLists.txt` (their `game_effects.cpp`/`glyph_paint.cpp` kept) and
  `port/src/lights.hpp` (their `Reset()` plus our `LampPixel`). No merge is pending. Base `gta2_re` contributed
  `test.rc`, the icons and `appveyor.yml` (its `CLAUDE.md` and binary `resources.aps` are skipped on purpose).
- **All our sources are in `Source/3D/`** (turn 251): 37 files, listed in `port/cmake3d.cmake`; the renderer half is
  built into `gta2gl`, the rest into `gta2`; `port/CMakeLists.txt` is back to two lines (comment + include).
- **Ten upstream files our fork had reverted were restored** (`Source/ScriptThread.cpp`, `ScriptGosubStack.*`,
  `ScriptManager.cpp`, `port/src/retry.*`, `rumble.cpp`, `touch_controls.cpp`, `port/web/src/web_input.cpp`,
  gradle wrapper) — the squash onto a newer upstream had kept the older copies, silently dropping upstream's fixes.
- **Ledger green**: 41 modified upstream files, every hunk marked `reG2-3D`; 45 fork files. `port/renderer/gl_renderer.cpp`
  and `gbh_api.cpp` still carry our top-down shader hooks (they merged into upstream's newer program structure).

## How it is maintained in git

`reG2-3D` is a git repository in which **our 3D work is one commit on top of the reG2 v0.10.0 release**:

```
814db5c07  reG2-3D: 3D/TPP work on top of reG2 v0.10.0      <- ours
93de89380  Merge pull request #163 ... release-0.10-assets  <- upstream (tag v0.10.0 = base)
```

Thanks to this git itself knows which lines are ours: `git diff 93de89380a HEAD` is **the whole** of our difference, and an upstream merge
shows a conflict only where upstream and we touched the same function. Our code is never overwritten
silently.

Remote repositories:

| remote | what it is | how it synchronises |
|---|---|---|
| `upstream` | https://github.com/reG2-project/reG2 (branch `main`) | plain `git merge` — there is shared history |
| `gta2re` | https://github.com/CriminalRETeam/gta2_re (`master`) | **report only** — no shared history, reG2 is ahead |

Branches (turn 232): `main` = upstream `main` with its 2D renderer **plus only our TPP** (the former `edge`, now
the default); `v010-3d` = archive of the line based on v0.10.0 (our 2D renderer + top-down shader) — not developed further.
One worktree (`reG2-3D`), both branches in the same repo.

`gta2_re` has no shared history with reG2 (reG2 rewrote the commits), and on top of that it is *behind* reG2: every shared file is
already the reG2 version, the newer one. That is why a sync with `gta2_re` overwrites nothing — it lists the paths that differ and the files
that `gta2_re` has and we do not (`--apply-gta2re` adds only the latter).

> **No git (turns 233–243), git came back in turn 244.** During that time the tree had no `.git` and
> `tools/repo/sync_upstream.py` worked on files (it clones the upstreams to a temporary directory, compares and copies only
> what we have not edited (`OURS`); it reports conflicts and — with `--apply` — saves them alongside as `*.upstream`).
> Since turn 244 `reG2-3D` is again a git repository: `origin` = https://github.com/Kaczi249/reG2-3D (our fork),
> `upstream` = reG2-project/reG2, `gta2re` = CriminalRETeam/gta2_re; `main` = upstream `main` + our commits
> (`083a15b10` = all 3D/TPP work as one commit, minor fixes above it). `core.fileMode=false` (the disk gives +x
> to all files). Submodules (`3rdParty/*`, `Source/3rdParty/*`) are in `.gitmodules`, but the directories on disk have no
> `.git` — `git status` leaves them alone, the build works on those files; with `git submodule update --init` they would have to be
> emptied first. The description below remains as the rule with git.

## Script: `tools/repo/sync_upstream.py`

```
python3 tools/repo/sync_upstream.py --check          # what would happen, changes nothing
python3 tools/repo/sync_upstream.py                  # fetch both + merge reG2 + gta2_re report
python3 tools/repo/sync_upstream.py --remote upstream   # only reG2 (merge)
python3 tools/repo/sync_upstream.py --remote gta2re     # only gta2_re report
python3 tools/repo/sync_upstream.py --no-fetch          # use already fetched refs
```

On conflict the script **does not choose a side**: it lists the files and leaves the merge open (`git status`, `git add`,
`git commit`; `git merge --abort` reverts everything). `--check` during an open merge lists the unresolved files.

Status as of 2026-12-18 (upstream reG2 `a8b995b35`, 48 commits since v0.10.0):

* `upstream/reG2`: **merge prepared, unresolved** — 40 files touched by upstream, of which 6 overlap
  with ours (see "Conflict to resolve" below).
* `gta2re`: 315 paths differ (reG2 versions, untouched), 7 files only in gta2_re (icons, `appveyor.yml`,
  `test.rc` — we do not take them).

## Conflict to resolve (upstream `a8b995b35`)

In the meantime upstream did a big overhaul of the 2D renderer: **scene programs named and built from one list**
(`kSceneFaithful/Enhanced/Shadow/Unlit/NoBeam`), **per-primitive lights** (`RVertex::lights`, `AddLight`), **textures
in arrays** (`sampler2DArray`, `aLayer`, `aFace`), **batches drawn per-draw** (`BatchDraw`, `mDraws`, program
changed in the loop), **uniforms kept per program** (`SceneProgram`). This is exactly the part where we have
our common top-down shader hooked in (`SCENE_CORE`, `SceneLightContribution`, `SceneLampShadow`, `SceneWater`,
`uModern`) plus `aCarLift` (lifting the shadow of a car sprite).

The conflict is in 5 files:

| file | ours | upstream | how to resolve |
|---|---|---|---|
| `port/CMakeLists.txt` | `src/testapi.cpp` in the source list | `src/script_versions*.cpp` | **union** — both entries |
| `port/renderer/renderer.hpp` | `RVertex::carLift` | `RVertex::lights[2], layer, face` | **union** — both fields |
| `port/renderer/gl_renderer.hpp` | `GLTexture::mWater` | staging `mStage/DrawId()/DrawLayer()` | **union** — both |
| `port/renderer/gbh_api.cpp` | includes of `tdsprites_api.hpp`, `world3d_capture.hpp`, zeroing `carLift` | include `<algorithm>`, zeroing `lights` | **union** — both |
| `port/renderer/gl_renderer.cpp` | `SCENE_CORE` + shared lights in the scene shader, `aCarLift`, `uWaterTile/uTime/uShapeView`, `LightIndexRows()`, `gSceneLight` | new program structure, `AddLight`, `LightSum(smoke)`, `mDraws` loop in `Flush` | **rewrite our hooks onto the new structure** (12 hunks) |

Rewriting `gl_renderer.cpp` is not a mechanical choice of a side: upstream's `AddLight` has to be filled with our
`SceneLightContribution` + `SceneLampShadow`, `LightSum` has to get a proper normal, `LightSum` has to be called with `topNormal` (our
`gFacetNormal` from `vWorld` derivatives), and our upload of lights (`PortPass3D::UploadLight` + shadow textures on
units 1/4 + `uTime`, `uShapeView`, `uWaterTile` per draw) has to be moved from `Flush` to the new `mDraws` loop.
This is also the first step of the common 2D/3D shader that the user is asking for — after the merge top-down gets the same
core (`SCENE_CORE`) on upstream's new, faster renderer.

## Our changes in upstream files (35 files, ~1000 lines)

Everything is marked with the comment `reG2-3D (docs-3d/UPSTREAM-3D.md)`. Rule: **the hook in an upstream file is minimal**,
all logic lives in separate files (`Source/3D/frame3d.cpp`, `port/renderer/{pass3d,world3d,models3d*,
scene_shader,shader_common,tdsprites}.cpp`, `port/cmake3d.cmake`, `tools/*`).

| upstream file | +/− | what is ours there |
|---|---:|---|
| `port/renderer/gl_renderer.cpp` | +205/−30 | `SCENE_CORE` in the scene shader (shared lights, sun, shadow, water), `aCarLift`, `uWaterTile/uTime/uShapeView`, `LightIndexRows()`, `gSceneLight` |
| `port/src/twin_stick.cpp` | +127/−13 | aim and keys in TPP (camera as the movement frame, body towards the direction of movement, reticle) |
| `port/renderer/gbh_api.cpp` | +99/−1 | `carLift` in vertices, includes of our modules |
| `port/src/frame_loop.cpp` / `.hpp` | +68/+3 | hooking the 3D frame into the loop, FPS counter, profile |
| `port/compat/src/miles3d.cpp` / `.hpp` | +61/+7 | 3D positional sound |
| `port/src/menu.cpp` | +49/−32 | 3D menu entries |
| `Source/Hud.cpp` | +47 | HUD in TPP |
| `port/src/settings.cpp` / `.hpp` | +44/+8 | 3D settings (TPP, lights, water, resolution) |
| `port/renderer/gl_renderer.hpp` | +39 | `mWater`, declarations of our fields |
| `port/compat/src/pad.cpp` | +37 | gamepad in TPP (camera rotation, aiming) |
| `port/src/day_night.cpp` / `.hpp` | +31/+25 | day cycle in 3D |
| `Source/Light.hpp` | +11 | light plane for `SceneLampShadow` |
| `port/src/lights.cpp` / `.hpp` | +17/+5 | lights for 3D |
| `port/src/minimap.cpp` | +18 | minimap in TPP |
| `port/src/fire_smoke.cpp` | +25 | particles in 3D |
| `port/src/settings.cpp` | | see above |
| `Source/MapRenderer.cpp` / `.hpp` | +7/+5 | `SkipsWorld2D()` — 2D tiles skipped in TPP |
| `Source/sprite.cpp` | +9 | access to the sprite for 3D models |
| `port/CMakeLists.txt` / `cmake3d.cmake` | +7/+92 | `include(cmake3d.cmake)` at the end — the whole 3D build separately |
| `Source/TileAnimManager.hpp`, `Source/sound_obj.cpp`, `port/compat/src/{dinput,window,main,port_platform.hpp}`, `port/renderer/{renderer.hpp,gl_funcs.hpp}`, `port/src/frame_loop.hpp`, `port/src/day_night*` | small | hooks of 1–20 lines |

Files **entirely ours** (294 added): `port/renderer/{pass3d,world3d,world3d_capture.hpp,models3d,models3d_draw,
models3d_draw.hpp,scene_shader,shader_common,tdsprites,tdsprites_api.hpp}.*`, `port/src/{frame3d,world3d_bake,
debug3d,testapi}.cpp` + headers, `port/cmake3d.cmake`, `tools/*` (model generator, harness, audits), `assets/*`,
`docs-3d/*`.

## What can still be moved out of upstream files

Candidates, when there is room for it (each is cutting a block out of an upstream file into `*_3d.cpp` and leaving a call):

* `port/src/twin_stick.cpp` (+127) → `twin_stick_3d.cpp`: the `if (PortFrame3D::TppActive())` block in `Aim` and `PedControls`
  becomes one function `PortTwinStick3D::Aim(...)` / `::Move(...)`; in upstream `if (...) { ...; return; }` remains.
* `port/src/day_night.cpp` (+31) → `day_night_3d.cpp`: our clock/day cycle in 3D.
* `port/src/lights.cpp` (+17), `minimap.cpp` (+18), `fire_smoke.cpp` (+25) → one file `*_3d.cpp` each.
* `port/compat/src/pad.cpp` (+37) → `pad_3d.cpp`.
* `port/renderer/gl_renderer.cpp` (+205) — after merging with upstream: our shader constants and functions go to
  `renderer/td_modern.cpp` (+ `td_modern.hpp`), in `gl_renderer.cpp` `SCENE_CORE` in the shader source and the call
  `TdModern::Bind(prog, batch)` remain.

## Rules for the future

1. New 3D code → **new file** (`*_3d.cpp`, `port/renderer/...`), only a hook in the upstream file.
2. Every hook in an upstream file: a comment `// reG2-3D (docs-3d/UPSTREAM-3D.md): ...` and one line, where possible.
3. We do not change files we do not have to (upstream formatting stays as it is — no mass reformats,
   because every such file is a future conflict on sync).
4. After every sync: `./tools/build3d.sh` and a test in the game (`docs-3d/TEST-API.md`).

## Ledger and upstream pull requests merged ahead of upstream (turn 652)

When an upstream pull request is merged into our `main` before upstream merges it, the PR head is fetched as
`refs/remotes/upstream/pr/<N>` (local ref). `tools/repo/upstream_report.py` folds every such ref that is an ancestor
of `HEAD` into the base (`merged_pr_heads()`): starting from `merge-base(HEAD, upstream/main)` it merges the PR heads
in the order of the first-parent merge commits into a synthetic commit, so their hunks are not counted as ours and
`--check` stays green. Once upstream merges the same commits, `merge-base` moves past them and the fold is empty.
Each synthetic commit keeps the PR head as a second parent, so a PR stacked on an earlier one (#255 on #233)
still merges from its own base; a PR head that conflicts even then is left out of the fold (its hunks stay reported as
unmarked). The generated translation tables `port/resources/translations/*_ui.txt` (built by
`port/tools/ui_translations.py`, checked by its `check`) have no comment syntax — a line before the first `[key]`
is dropped and one inside an entry joins the text — so `NO_MARKER` exempts them from the marker (their lines are
still counted).
