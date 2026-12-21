#!/usr/bin/env python3
"""Watch the port source repo (almost-drowned-rat/Grand-Theft-Auto-2-Recompiled) for changes to the fragments
reG2-3D uses.

The fork ports *ideas and numbers* from that repo (see docs-3d/PLAN-GTA2-RECOMPILED.md): SPRINT and JUMP ASSIST
(port/src/playextras.cpp), SAVE ANYWHERE and the air rescue (port/src/saveany.cpp), GORE (port/src/gore.cpp,
blood_effects.cpp), the blood tracks and footprints and the camera extras (port/src/cameraextras.cpp). This script
lists the commits in that repo since the one last reviewed (tools/repo/rat_watch.state) that touch the files those
fragments come from, and inside them only the hunks whose changed lines match the fragment's keywords - so a fix or
a new option added there that we do not have yet shows up here instead of being missed.

    python3 tools/repo/rat_watch.py            # what changed since the last reviewed commit (exit 0)
    python3 tools/repo/rat_watch.py --check    # same, exit 1 if anything relevant changed (CI / a turn's check)
    python3 tools/repo/rat_watch.py --update   # mark the remote head as reviewed (writes the state file)
    python3 tools/repo/rat_watch.py --list     # the watch table: fragment, rat file, our file, keywords
    python3 tools/repo/rat_watch.py --plan     # also the files of the not-yet-ported plan items (P1.5, P1.6, P2...)

No dependencies: the GitHub API over urllib, or a local clone with --clone PATH (git commands, for an offline box
or when the unauthenticated API limit is spent). GITHUB_TOKEN is used when set.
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


def watch_table(mode):
    table = list(PORTS) + (PLAN if mode == "plan" else [])
    print("%-44s %-28s %s" % ("fragment", "rat file", "our file"))
    print("-" * 110)
    for path, fragment, ours, keywords in table:
        print("%-44s %-28s %s" % (fragment, path, ours))
        if keywords:
            print("%-44s   keywords: %s" % ("", ", ".join(keywords)))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="exit 1 when a new commit touches a fragment we ported")
    parser.add_argument("--update", action="store_true", help="record the head as reviewed in the state file")
    parser.add_argument("--to", default="", help="with --update: the commit to record (default the remote head)")
    parser.add_argument("--base", default="", help="compare from this commit instead of the state's (no update)")
    parser.add_argument("--list", action="store_true", help="print the watch table and exit")
    parser.add_argument("--plan", action="store_true", help="also watch the files of the not-yet-ported plan items")
    parser.add_argument("--clone", default="", help="use this local clone of the rat repo with git instead of the API")
    parser.add_argument("--repo", default=os.environ.get("RAT_REPO_URL", DEFAULT_REPO), help="the rat repo's URL")
    parser.add_argument("--state", default=STATE, help="the state file (default tools/repo/rat_watch.state)")
    parser.add_argument("--strict", action="store_true", help="with --plan: exit 1 on plan hits too")
    args = parser.parse_args()

    if args.list:
        watch_table("plan" if args.plan else "ports")
        return 0

    owner, name = repo_owner_name(args.repo)
    state = load_state(args.state)
    if not state or not state.get("commit"):
        print("rat_watch: no state file (%s); create it with --update" % args.state)
        return 2 if args.check else 0

    use_git = bool(args.clone)
    if use_git:
        head_sha, head_date, head_subject = head_git(args.clone, args.repo)
    else:
        head_sha, head_date, head_subject = head_api(owner, name)
    head_info = {"sha": head_sha, "date": head_date, "subject": head_subject}
    if args.to:
        head_info["sha"] = args.to
        if not args.update:
            code, out = (git_out(["log", "-1", "--format=%cs%x00%s", args.to], args.clone), 0) if args.clone else (1, "")
            if code == 0:
                head_info["date"], _, head_info["subject"] = out.strip().partition("\x00")
            else:
                t = api_get("https://api.github.com/repos/%s/%s/commits/%s" % (owner, name, args.to))
                head_info["date"] = t["commit"]["committer"]["date"][:10]
                head_info["subject"] = t["commit"]["message"].splitlines()[0]

    if args.update:
        save_state(args.state, {"source": args.repo, "commit": head_info["sha"], "date": head_info["date"],
                                "subject": head_info["subject"]})
        print("rat_watch: recorded %s (%s) %s" % (head_info["sha"][:10], head_info["date"], head_info["subject"]))
        return 0

    base = args.base or state["commit"]
    if base == head_info["sha"]:
        print("rat_watch: no new commits (base %s, %s)" % (base[:10], state.get("date", "?")))
        return 0

    if use_git:
        commits = commits_git(args.clone, base, head_info["sha"])
        files_of = lambda sha: commit_files_git(args.clone, sha)
    else:
        commits = commits_api(owner, name, base, head_info["sha"])
        files_of = lambda sha: commit_files_api(owner, name, sha)

    table = [(p, f, o, k) for p, f, o, k in PORTS]
    if args.plan:
        table += [(p, f, o, k) for p, f, o, k in PLAN]
    by_path = {p: (f, o, k) for p, f, o, k in table}

    # Each commit's parent, for the raw-file fallback of a file too big for the API patch.
    parent_of = {}
    if not use_git:
        for c in commits:
            parents = api_get("https://api.github.com/repos/%s/%s/commits/%s" % (owner, name, c["sha"])).get("parents", [])
            parent_of[c["sha"]] = parents[0]["sha"] if parents else ""
    rows = []
    new_files = []
    for c in sorted(commits, key=lambda c: c["date"]):
        hits = []
        for path, status, patch in files_of(c["sha"]):
            if status == "added" and path not in by_path:
                new_files.append((path, c["sha"][:10], c["subject"]))
            if path not in by_path:
                continue
            fragment, ours, keywords = by_path[path]
            if patch is None and status != "removed":
                # A file too big for the API's patch: diff the two raw versions instead.
                parent = parent_of.get(c["sha"])
                patch = patch_from_raw(owner, name, parent, c["sha"], path) if not use_git else None
            hunks = relevant_hunks(patch, keywords)
            if not keywords and patch and not hunks:
                hunks = [(line, []) for line in patch.splitlines() if line.startswith("@@")] or [("(whole file changed)", [])]
            if hunks:
                hits.append((path, fragment, ours, status, hunks))
        rows.append({"sha": c["sha"], "date": c["date"], "subject": c["subject"], "hits": hits})

    mode = "plan" if args.plan else "ports"
    print("rat_watch: %s" % args.repo)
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
        print("(nothing touches a fragment we use%s)" % ("" if args.plan else "; --plan for the future items"))
    if new_files:
        print()
        print("new files in the rat repo since base (a fragment we use may have moved there):")
        for path, sha, subject in new_files:
            print("   %s  (%s, %s)" % (path, sha, subject))
    if total or new_files:
        print()
        print("when reviewed: python3 tools/repo/rat_watch.py --update")
    if args.check and total and (mode == "ports" or args.strict):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
