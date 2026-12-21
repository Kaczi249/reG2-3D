#!/usr/bin/env python3
"""Watch the upstream repos reG2-3D takes features from for changes to the fragments we implemented.

Two repos are watched (docs-3d/PLAN-GTA2-RECOMPILED.md and docs-3d/PLAN-GTA2-FRONTEND-FIX.md):

- `rat` — almost-drowned-rat/Grand-Theft-Auto-2-Recompiled (state tools/repo/rat_watch.state): the fragments we
  ported from it (SPRINT and JUMP ASSIST, SAVE ANYWHERE, GORE, blood tracks and footprints, the camera extras).
- `frontend-fix` — gennariarmando/gta2-frontend-fix (state tools/repo/frontendfix_watch.state): ONLY the parts we
  actually took from that plugin — the menu style details (P2.1: the 32-segment level-meter sliders, the capture
  scan, the selection pulse) and the loading screen (P1.3). Its other features are not watched.

For each repo the script lists the commits since the one last reviewed in its state file that touch the files those
fragments come from, and inside them only the hunks whose changed lines match the fragment's keywords - so a fix or
a change there that we do not have yet shows up here instead of being missed.

    python3 tools/repo/rat_watch.py                     # both repos, what changed since their last reviewed commit
    python3 tools/repo/rat_watch.py --source rat        # only the rat repo (or frontend-fix for the plugin)
    python3 tools/repo/rat_watch.py --check             # same, exit 1 if anything relevant changed (the per-turn check)
    python3 tools/repo/rat_watch.py --update            # mark the remote head(s) as reviewed (writes the state file)
    python3 tools/repo/rat_watch.py --list              # the watch tables: fragment, source file, our file, keywords
    python3 tools/repo/rat_watch.py --plan              # also the rat files of the not-yet-ported items (P1.5, P1.6, ...)

No dependencies: the GitHub API over urllib, or a local clone with --clone PATH (git commands, for an offline box
or when the unauthenticated API limit is spent; one source at a time). GITHUB_TOKEN is used when set.
"""

import argparse
import difflib
import json
import os
import re
import subprocess
import sys
import urllib.error
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
FORK = os.path.dirname(os.path.dirname(HERE))
STATE = os.path.join(HERE, "rat_watch.state")
DEFAULT_REPO = "https://github.com/almost-drowned-rat/Grand-Theft-Auto-2-Recompiled"
FRONTEND_FIX_STATE = os.path.join(HERE, "frontendfix_watch.state")
FRONTEND_FIX_REPO = "https://github.com/gennariarmando/gta2-frontend-fix"
MAX_HUNK_LINES = 30  # per file in the report

# What we ported: (rat file, fragment, our file, keywords). A hunk counts when a changed line (+/-) has one of the
# keywords (case-insensitive); an empty list counts every change in the file.
PORTS = [
    ("src/gta2_state.c", "SPRINT + JUMP ASSIST", "port/src/playextras.cpp",
     ["SPRINT", "JUMP_ASSIST", "stamina", "endless", "bar"]),
    ("src/gta2_saveany.c", "SAVE ANYWHERE + air rescue", "port/src/saveany.cpp",
     ["slot", "air", "rescue", "safe", "save", "fall"]),
    ("src/gta2_gameplay.c", "GORE: KEEP BODIES, BIG POOLS, LONGER BLOOD", "port/src/gore.cpp",
     ["KEEP_BODIES", "BIG_POOLS", "MORE_BLOOD", "body", "pale", "life", "pool"]),
    ("src/gta2_bloodtracks.c", "blood tracks from tyres", "port/src/blood_effects.cpp, gore.cpp",
     ["LEN_", "track", "painter", "fresh", "dry"]),
    ("src/gta2_footprints.c", "FOOTPRINTS", "port/src/blood_effects.cpp",
     ["STRIDE", "STEPS", "print", "FOOT", "wet"]),
    ("src/gta2_manual.c", "camera extras", "port/src/cameraextras.cpp",
     ["CAMERA_DISTANCE", "LOOKAHEAD", "lead", "zoom"]),
    ("src/gta2_options.c", "option names/defaults we use", "port/src/settings.cpp",
     ["SPRINT", "KEEP_BODIES", "BIGGER_POOLS", "MORE_BLOOD", "FOOTPRINTS", "SAVE_ANYWHERE", "CAMERA_DISTANCE",
      "LOOKAHEAD", "BLOOD_TRACKS"]),
    ("src/gta2_options.h", "option list / defaults we use", "port/src/settings.hpp",
     ["SPRINT", "KEEP_BODIES", "BIGGER_POOLS", "MORE_BLOOD", "FOOTPRINTS", "SAVE_ANYWHERE", "CAMERA_DISTANCE",
      "LOOKAHEAD", "BLOOD_TRACKS"]),
    ("src/gta2_menu.c", "menu labels of the options we use", "port/src/settings.cpp",
     ["GORE", "SPRINT", "FOOTPRINTS", "KEEP BODIES", "BIGGER", "LONGER", "SAVE ANYWHERE", "CAMERA DISTANCE",
      "LOOK AHEAD"]),
    ("docs/re/save_anywhere.md", "SAVE ANYWHERE rules/format", "port/src/saveany.cpp", []),
    ("docs/re/camera_distance.md", "camera distance model", "port/src/cameraextras.cpp", []),
    ("docs/re/enhancements.md", "corpses / pools / caps", "port/src/gore.cpp", []),
    ("docs/stick_feel.md", "sprint numbers", "port/src/playextras.cpp", ["SPRINT"]),
]

# The plan's items not ported yet (P1.5, P1.6, P2.x): with --plan their files are watched too, so a fix there is
# known before the turn that ports the item starts.
PLAN = [
    ("src/gta2_weather.c", "P1.5 weather", "new port/src/weather.cpp", []),
    ("src/gta2_fog.c", "P1.5 fog", "new port/src/weather.cpp", []),
    ("src/gta2_blast.c", "P1.6 explosion extras", "new port/src/blastextras.cpp", []),
    ("src/gta2_carfire.c", "P1.6 burning-car smoke", "new port/src/blastextras.cpp", []),
    ("src/gta2_fx.c", "P1.6 embers", "new port/src/blastextras.cpp", []),
    ("src/gta2_lights.c", "P1.6 car lamp lights", "Source/3D lights", []),
    ("src/gta2_wheel.c", "P2.1 weapon wheel", "new port/src/weaponwheel.cpp", []),
    ("src/gta2_radio.c", "P2.2 radio dial", "port/src/radio", []),
    ("src/gta2_mixtape.c", "P2.2 MIXTAPE", "port/src/radio", []),
    ("src/gta2_radar.c", "P2.4 minimap extras", "port/src/minimap", []),
    ("src/gta2_radar_map.c", "P2.4 minimap extras", "port/src/minimap", []),
    ("docs/re/lighting.md", "P1.6 lighting", "Source/3D lights", []),
    ("docs/re/audio.md", "P2.2 radio audio", "port/src/radio", []),
    ("docs/re/minimap.md", "P2.4 minimap", "port/src/minimap", []),
]

# What we took from gta2-frontend-fix (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): only the parts implemented in reG2-3D -
# the menu style details (P2.1: the 32-segment level-meter sliders, the capture scan, the selection pulse) and the
# loading screen (P1.3: progress bar and loading picture). The plugin's other features are either already in reG2 in
# another form or not taken, so they are not watched (and it has no --plan list: only what is in the tree matters).
FRONTEND_FIX_PORTS = [
    ("source/Main.cpp", "P2.1 menu style: 32-segment level-meter sliders", "port/src/menu.cpp",
     ["DrawSlider", "i < 32", "32.0f", "_w += spacing"]),
    ("source/Main.cpp", "P2.1 menu style: capture scan and selection pulse", "port/src/menu.cpp, pause_menu_gta2.cpp",
     ["SmoothRect", "GetColFromRatio", "DoColorPulse", "menuColorPulse", "ApplyFontChange", "ApplySpriteChange"]),
    ("source/Main.cpp", "P1.3 loading screen: progress bar and loading picture", "port/src/loading.cpp",
     ["DrawLoadingBar", "drawLoadingBar", "randomLoadScreen", "Load0", "LOADING", "MENUSCREEN_LOADING", "progress"]),
    ("source/Main.cpp", "P1.1 MOUSE AIM: the player's heading follows the pointer (CLASSIC controls)", "port/src/twin_stick.cpp",
     ["mouseControlledHeading", "WorldToScreen2D", "finalRot", "LimitRadianAngle", "m_bButtonLeft", "m_bButtonRight"]),
]

# The watched repos: key -> default URL, state file, the implemented fragments (ports) and the plan list (rat only).
# PORTS and PLAN are defined above.
SOURCES = {
    "rat": {"repo": DEFAULT_REPO, "state": STATE, "ports": PORTS, "plan": PLAN},
    "frontend-fix": {"repo": FRONTEND_FIX_REPO, "state": FRONTEND_FIX_STATE, "ports": FRONTEND_FIX_PORTS,
                     "plan": []},
}


def repo_owner_name(url):
    m = re.search(r"github\.com[:/]+([^/]+)/([^/.#]+)", url)
    if not m:
        raise SystemExit("rat_watch: not a GitHub URL: %s" % url)
    return m.group(1), m.group(2)


def api_get(url):
    req = urllib.request.Request(url, headers={"Accept": "application/vnd.github+json", "User-Agent": "reG2-3D-rat-watch"})
    token = os.environ.get("GITHUB_TOKEN")
    if token:
        req.add_header("Authorization", "Bearer " + token)
    try:
        with urllib.request.urlopen(req, timeout=30) as r:
            return json.loads(r.read().decode("utf-8", "replace"))
    except urllib.error.HTTPError as e:
        raise SystemExit("rat_watch: GitHub API %s: %s" % (e.code, e.reason))
    except urllib.error.URLError as e:
        raise SystemExit("rat_watch: cannot reach GitHub (%s); pass --clone PATH of a local clone to work offline" % e.reason)


def raw_file(owner, name, sha, path):
    url = "https://raw.githubusercontent.com/%s/%s/%s/%s" % (owner, name, sha, path)
    req = urllib.request.Request(url, headers={"User-Agent": "reG2-3D-rat-watch"})
    try:
        with urllib.request.urlopen(req, timeout=30) as r:
            return r.read().decode("utf-8", "replace")
    except (urllib.error.HTTPError, urllib.error.URLError):
        return None


def load_state(path):
    try:
        with open(path, "r", encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def save_state(path, data):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, indent=1)
        f.write("\n")


def git_out(args, cwd):
    r = subprocess.run(["git", "-C", cwd] + args, capture_output=True)
    return r.returncode, r.stdout.decode("utf-8", "replace")


def head_api(owner, name):
    data = api_get("https://api.github.com/repos/%s/%s/commits?per_page=1" % (owner, name))
    return data[0]["sha"], data[0]["commit"]["committer"]["date"][:10], data[0]["commit"]["message"].splitlines()[0]


def head_git(clone, url):
    code, out = git_out(["ls-remote", url, "HEAD"], clone or HERE)
    if code != 0 or not out.strip():
        raise SystemExit("rat_watch: git ls-remote failed")
    sha = out.split()[0]
    code, out = git_out(["log", "-1", "--format=%cs%x00%s", sha], clone or HERE)
    date, _, msg = out.strip().partition("\x00") if code == 0 else ("", "", "")
    return sha, date, msg


def commits_api(owner, name, base, head):
    """[{sha, date, subject}] oldest first, from the compare API."""
    data = api_get("https://api.github.com/repos/%s/%s/compare/%s...%s" % (owner, name, base, head))
    out = []
    for c in data.get("commits", []):
        out.append({"sha": c["sha"], "date": c["commit"]["committer"]["date"][:10],
                    "subject": c["commit"]["message"].splitlines()[0]})
    return out


def commits_git(clone, base, head):
    code, out = git_out(["log", "--reverse", "--format=%H%x00%cs%x00%s", "%s..%s" % (base, head)], clone)
    if code != 0:
        raise SystemExit("rat_watch: git log failed in %s" % clone)
    rows = []
    for line in out.splitlines():
        if not line.strip():
            continue
        sha, _, rest = line.partition("\x00")
        date, _, subject = rest.partition("\x00")
        rows.append({"sha": sha, "date": date, "subject": subject})
    return rows


def commit_files_api(owner, name, sha):
    """[(path, status, patch or None)] of one commit."""
    data = api_get("https://api.github.com/repos/%s/%s/commits/%s" % (owner, name, sha))
    out = []
    for f in data.get("files", []):
        out.append((f["filename"], f.get("status", "modified"), f.get("patch")))
    return out


def commit_files_git(clone, sha):
    code, out = git_out(["diff-tree", "--no-commit-id", "--name-status", "-r", sha], clone)
    if code != 0:
        return []
    out_rows = []
    for line in out.splitlines():
        parts = line.split("\t")
        if len(parts) < 2:
            continue
        status = {"M": "modified", "A": "added", "D": "removed", "R": "renamed", "C": "copied"}.get(parts[0][0], "modified")
        path = parts[-1]
        code2, diff = git_out(["show", "--format=", "--no-color", "--unified=3", sha, "--", path], clone)
        patch = diff if code2 == 0 and diff else None
        out_rows.append((path, status, patch))
    return out_rows


def patch_from_raw(owner, name, parent, sha, path):
    """Fallback for a file too big for the API's `patch` field: diff the two raw versions."""
    old = raw_file(owner, name, parent, path) if parent else None
    new = raw_file(owner, name, sha, path)
    if new is None:
        return None
    old_lines = (old or "").splitlines(True)
    new_lines = new.splitlines(True)
    return "".join(difflib.unified_diff(old_lines, new_lines, "a/" + path, "b/" + path))


def relevant_hunks(patch, keywords):
    """[(header, [lines])] of the hunks whose changed lines match a keyword (all hunks when keywords is empty)."""
    if not patch:
        return []
    hunks = []
    current = None
    for line in patch.splitlines():
        if line.startswith("@@"):
            current = (line, [])
            hunks.append(current)
        elif current is not None:
            current[1].append(line)
    keep = []
    lower = [k.lower() for k in keywords]
    for header, lines in hunks:
        if not keywords:
            keep.append((header, lines))
            continue
        hit = False
        for line in lines:
            if line[:1] in ("+", "-") and not line.startswith(("+++", "---")):
                body = line[1:].lower()
                if any(k in body for k in lower):
                    hit = True
                    break
        if hit:
            keep.append((header, lines))
    return keep


def source_table(name, mode):
    src = SOURCES[name]
    table = list(src["ports"])
    if mode == "plan":
        table += list(src["plan"])
    return table


def watch_table(name, mode):
    print("== %s  %s" % (name, SOURCES[name]["repo"]))
    print("%-44s %-28s %s" % ("fragment", "source file", "our file"))
    print("-" * 110)
    for path, fragment, ours, keywords in source_table(name, mode):
        print("%-44s %-28s %s" % (fragment, path, ours))
        if keywords:
            print("%-44s   keywords: %s" % ("", ", ".join(keywords)))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--source", choices=["all"] + list(SOURCES), default="all",
                        help="which watched repo: rat, frontend-fix or all (default all)")
    parser.add_argument("--check", action="store_true", help="exit 1 when a new commit touches a fragment we ported")
    parser.add_argument("--update", action="store_true", help="record the head as reviewed in the state file")
    parser.add_argument("--to", default="", help="with --update: the commit to record (default the remote head)")
    parser.add_argument("--base", default="", help="compare from this commit instead of the state's (no update)")
    parser.add_argument("--list", action="store_true", help="print the watch table and exit")
    parser.add_argument("--plan", action="store_true", help="also watch the rat files of the not-yet-ported plan items")
    parser.add_argument("--clone", default="", help="use this local clone of the repo with git instead of the API")
    parser.add_argument("--repo", default="", help="override the source's URL (a single --source only)")
    parser.add_argument("--state", default="", help="override the source's state file (a single --source only)")
    parser.add_argument("--strict", action="store_true", help="with --plan: exit 1 on plan hits too")
    args = parser.parse_args()

    names = list(SOURCES) if args.source == "all" else [args.source]
    if args.source == "all" and (args.repo or args.state or args.clone):
        parser.error("--repo, --state and --clone need a single --source (rat or frontend-fix)")

    if args.list:
        for name in names:
            watch_table(name, "plan" if args.plan else "ports")
            print()
        return 0

    rc = 0
    for name in names:
        rc |= run_source(name, args)
    return rc


def run_source(name, args):
    src = SOURCES[name]
    repo = args.repo
    if not repo and name == "rat":
        repo = os.environ.get("RAT_REPO_URL", "")
    if not repo:
        repo = src["repo"]
    state_path = args.state or src["state"]
    owner, repo_name = repo_owner_name(repo)
    state = load_state(state_path)
    if (not state or not state.get("commit")) and not args.update:
        print("rat_watch: [%s] no state file (%s); create it with --update" % (name, state_path))
        return 2 if args.check else 0
    state = state or {}

    use_git = bool(args.clone)
    if use_git:
        head_sha, head_date, head_subject = head_git(args.clone, repo)
    else:
        head_sha, head_date, head_subject = head_api(owner, repo_name)
    head_info = {"sha": head_sha, "date": head_date, "subject": head_subject}
    if args.to:
        head_info["sha"] = args.to
        if not args.update:
            code, out = (git_out(["log", "-1", "--format=%cs%x00%s", args.to], args.clone), 0) if args.clone else (1, "")
            if code == 0:
                head_info["date"], _, head_info["subject"] = out.strip().partition("\x00")
            else:
                t = api_get("https://api.github.com/repos/%s/%s/commits/%s" % (owner, repo_name, args.to))
                head_info["date"] = t["commit"]["committer"]["date"][:10]
                head_info["subject"] = t["commit"]["message"].splitlines()[0]

    if args.update:
        save_state(state_path, {"source": repo, "commit": head_info["sha"], "date": head_info["date"],
                                "subject": head_info["subject"]})
        print("rat_watch: [%s] recorded %s (%s) %s" % (name, head_info["sha"][:10], head_info["date"],
                                                       head_info["subject"]))
        return 0

    base = args.base or state.get("commit", "")
    if base == head_info["sha"]:
        print("rat_watch: [%s] no new commits (base %s, %s)" % (name, base[:10], state.get("date", "?")))
        return 0

    if use_git:
        commits = commits_git(args.clone, base, head_info["sha"])
        files_of = lambda sha: commit_files_git(args.clone, sha)
    else:
        commits = commits_api(owner, repo_name, base, head_info["sha"])
        files_of = lambda sha: commit_files_api(owner, repo_name, sha)

    table = source_table(name, "plan" if args.plan else "ports")
    by_path = {}
    for p, f, o, k in table:
        by_path.setdefault(p, []).append((f, o, k))

    # Each commit's parent, for the raw-file fallback of a file too big for the API patch.
    parent_of = {}
    if not use_git:
        for c in commits:
            parents = api_get("https://api.github.com/repos/%s/%s/commits/%s" % (owner, repo_name, c["sha"])).get("parents", [])
            parent_of[c["sha"]] = parents[0]["sha"] if parents else ""
    rows = []
    new_files = []
    for c in sorted(commits, key=lambda c: c["date"]):
        hits = []
        for path, status, patch in files_of(c["sha"]):
            if status == "added" and path not in by_path:
                new_files.append((path, c["sha"][:10], c["subject"]))
            entries = by_path.get(path)
            if not entries:
                continue
            if patch is None and status != "removed":
                # A file too big for the API's patch: diff the two raw versions instead.
                parent = parent_of.get(c["sha"])
                patch = patch_from_raw(owner, repo_name, parent, c["sha"], path) if not use_git else None
            for fragment, ours, keywords in entries:
                hunks = relevant_hunks(patch, keywords)
                if not keywords and patch and not hunks:
                    hunks = [(line, []) for line in patch.splitlines() if line.startswith("@@")] or [("(whole file changed)", [])]
                if hunks:
                    hits.append((path, fragment, ours, status, hunks))
        rows.append({"sha": c["sha"], "date": c["date"], "subject": c["subject"], "hits": hits})

    mode = "plan" if args.plan else "ports"
    print("rat_watch: [%s] %s" % (name, repo))
    print("base %s (%s) -> head %s (%s)" % (base[:10], state.get("date", "?"), head_info["sha"][:10],
                                             head_info["date"] or "?"))
    print("%d new commit(s); %d touch a fragment we %s:" % (len(rows), sum(1 for r in rows if r["hits"]),
                                                             "ported" if mode == "ports" else "watch for the plan"))
    total = 0
    for r in rows:
        if not r["hits"]:
            continue
        total += 1
        print()
        print("== %s %s  %s" % (r["sha"][:10], r["date"], r["subject"]))
        for path, fragment, ours, status, hunks in r["hits"]:
            print("   %s  (%s)  ->  %s  [%s]" % (path, status, ours, fragment))
            shown = 0
            for header, lines in hunks:
                if shown >= MAX_HUNK_LINES:
                    break
                print("      %s" % header)
                for line in lines:
                    if shown >= MAX_HUNK_LINES:
                        break
                    print("      %s" % line.rstrip("\n"))
                    shown += 1
    if not total:
        plan_hint = "; --plan for the future items" if src["plan"] else ""
        print("(nothing touches a fragment we use%s)" % ("" if args.plan else plan_hint))
    if new_files:
        print()
        print("new files in the repo since base (a fragment we use may have moved there):")
        for path, sha, subject in new_files:
            print("   %s  (%s, %s)" % (path, sha, subject))
    if total or new_files:
        print()
        print("when reviewed: python3 tools/repo/rat_watch.py --update --source %s" % name)
    if args.check and total and (mode == "ports" or args.strict):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
