#!/usr/bin/env python3
"""Updates this fork from its two upstreams: the original game sources (gta2_re) first, then the reG2 port.

reG2-3D is a git repository whose `main` is upstream reG2 `main` plus our 3D/TPP commits, so the reG2 sync is a
plain `git merge` — upstream's changes to files we never touched come in as they are, and a file both sides changed
becomes a normal git conflict instead of being overwritten silently. gta2_re shares no history with reG2 and is
behind it, so it only ever contributes the files that exist *only* there.

    python3 tools/repo/sync_upstream.py               # fetch both and report (nothing is written)
    python3 tools/repo/sync_upstream.py --apply       # copy gta2_re-only files, then merge upstream/main
    python3 tools/repo/sync_upstream.py --remote gta2re|upstream|all
    python3 tools/repo/sync_upstream.py --no-fetch    # use the refs already fetched

Order is always: gta2_re (the base) first, then reG2 (the fork). At the end the script verifies that none of our
changes were overwritten: every file we added or edited relative to the upstream base must still be there, and a
file we edited must still differ from upstream (or be reported as a merge that needs a look).
"""
import argparse
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))  # reG2-3D
REF = {"gta2re": ("gta2re", "master"), "upstream": ("upstream", "main")}
# Folders that are ours entirely: never part of the "upstream file" accounting.
OUR_TREES = ("assets/", "tools/", "docs-3d/", "build/", "build-cmake/")
# Never taken from gta2_re: an AI instruction file of the decompilation repo (not ours) and a binary VC6 resource
# cache (a build artefact, not a source).
GTA2RE_SKIP = {"CLAUDE.md", "resources.aps"}


def git(*args, check=True):
    r = subprocess.run(["git", "-C", ROOT] + list(args), capture_output=True)
    out = r.stdout.decode("utf-8", "replace")
    if check and r.returncode != 0:
        raise SystemExit("git %s failed: %s" % (" ".join(args), r.stderr.decode("utf-8", "replace").strip()))
    return r.returncode, out


def git_out(*args):
    return git(*args)[1]


def fetch(remote, branch):
    rc, _out = git("fetch", "--quiet", remote, branch, check=False)
    if rc != 0:
        r = subprocess.run(["git", "-C", ROOT, "fetch", remote, branch], capture_output=True)
        if r.returncode != 0:
            print("[sync] warning: fetch %s %s failed: %s" % (remote, branch, r.stderr.decode("utf-8", "replace").strip()))


def rev(spec):
    rc, out = git("rev-parse", "--verify", "-q", spec, check=False)
    return out.strip() if rc == 0 else ""


def changed_files(base, head):
    """[(status, path)] for the paths `base..head` touches (first letter of git's status code)."""
    rows = []
    for line in git_out("diff", "--name-status", base, head).splitlines():
        parts = line.split("\t")
        if len(parts) >= 2:
            rows.append((parts[0][0], parts[-1]))
    return rows


def merge_base(head, other):
    rc, out = git("merge-base", head, other, check=False)
    return out.strip() if rc == 0 else ""


def ours_snapshot(base, head):
    """Every file our branch added or edited relative to the upstream base, with its blob hash."""
    snap = {}
    for st, path in changed_files(base, head):
        if path.startswith(OUR_TREES):
            continue
        snap[path] = (st, git_out("rev-parse", "%s:%s" % (head, path)).strip() if st != "D" else "")
    return snap


def report_gta2re(apply):
    remote, branch = REF["gta2re"]
    ref = "%s/%s" % (remote, branch)
    sha = rev(ref)
    if not sha:
        print("[gta2_re] not fetched (no %s)" % ref)
        return 0
    print("[gta2_re] %s @ %s" % (ref, sha[:10]))
    # gta2_re is the older base: it can only add files we do not have, never replace one of ours.
    # Regular files only: a submodule (mode 160000) is a gitlink, not a file this tree can copy.
    theirs = set()
    for line in git_out("ls-tree", "-r", sha).splitlines():
        meta, _tab, path = line.partition("\t")
        if meta.split()[0] in ("100644", "100755", "120000"):
            theirs.add(path)
    on_disk = set()
    for folder, dirs, files in os.walk(ROOT):
        rel = os.path.relpath(folder, ROOT).replace(os.sep, "/")
        dirs[:] = [d for d in dirs if d not in (".git", "build", "build-cmake", "__pycache__")
                   and not (rel == "." and d == "3rdParty")]
        for name in files:
            on_disk.add(os.path.relpath(os.path.join(folder, name), ROOT).replace(os.sep, "/"))
    only_there = sorted(p for p in (theirs - on_disk) if p not in GTA2RE_SKIP)
    shared = theirs & on_disk
    differ = sum(1 for p in shared if not _same_blob(sha, p))
    print("[gta2_re]   %d paths differ (reG2 is ahead of it), %d exist only there" % (differ, len(only_there)))
    copied = 0
    for path in only_there:
        print("[gta2_re]   + %s" % path)
        if apply:
            target = os.path.join(ROOT, path)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            blob = subprocess.run(["git", "-C", ROOT, "show", "%s:%s" % (sha, path)], capture_output=True)
            with open(target, "wb") as handle:
                handle.write(blob.stdout)
            copied += 1
    if apply:
        print("[gta2_re]   copied %d new files (nothing existing was touched)" % copied)
    return 0


def _same_blob(sha, path):
    rc, out = git("hash-object", os.path.join(ROOT, path), check=False)
    if rc != 0:
        return False
    return out.strip() == git_out("rev-parse", "%s:%s" % (sha, path)).strip()


def report_reg2(apply):
    remote, branch = REF["upstream"]
    ref = "%s/%s" % (remote, branch)
    sha = rev(ref)
    if not sha:
        print("[reG2] not fetched (no %s)" % ref)
        return 0
    base = merge_base("HEAD", sha) or ""
    behind = int(git_out("rev-list", "--count", "HEAD..%s" % sha).strip() or "0")
    ahead = int(git_out("rev-list", "--count", "%s..HEAD" % sha).strip() or "0")
    print("[reG2]     %s @ %s: %d new upstream commits, %d of our commits not in upstream" % (ref, sha[:10], behind, ahead))
    if not base:
        print("[reG2]     no merge base with upstream: cannot merge automatically")
        return 1
    ours = set(p for st, p in changed_files(base, "HEAD") if not p.startswith(OUR_TREES))
    incoming = changed_files(base, sha)
    clash = sorted(p for _st, p in incoming if p in ours)
    safe = sorted(p for _st, p in incoming if p not in ours)
    print("[reG2]     %d files changed upstream since our base, %d of them are also ours" % (len(incoming), len(clash)))
    for path in safe:
        print("[reG2]     ~ %s" % path)
    for path in clash:
        print("[reG2]     ! %s (ours and upstream both changed: merged as a conflict candidate)" % path)
    if not incoming:
        print("[reG2]     already up to date with upstream")
        return 0
    if not apply:
        print("[reG2]     run with --apply to merge upstream into our branch")
        return 0
    rc, out = git("merge", "--no-edit", sha, check=False)
    sys.stdout.write(out)
    if rc != 0:
        print("[reG2]     merge stopped: resolve the conflicts above, then run this script again")
        return 1
    print("[reG2]     merged %s" % sha[:10])
    return 0


def verify(before):
    """Our changes must survive the sync: every added/edited file still exists and still differs from upstream."""
    rc, _ = git("rev-parse", "--verify", "-q", "upstream/main", check=False)
    if rc != 0:
        print("[verify] upstream/main not available, skipping")
        return 0
    sha = rev("upstream/main")
    base = merge_base("HEAD", sha) or sha
    now = ours_snapshot(base, "HEAD")
    lost, touched = [], []
    for path, (st, blob) in sorted(before.items()):
        if path not in now:
            lost.append(path)
            continue
        st2, blob2 = now[path]
        if blob and blob2 != blob:
            touched.append(path)
    added_now = sum(1 for _p, (st, _b) in now.items() if st == "A")
    modified_now = sum(1 for _p, (st, _b) in now.items() if st == "M")
    print("[verify] our files: %d added, %d upstream files modified (was %d / %d)"
          % (added_now, modified_now,
             sum(1 for _p, (st, _b) in before.items() if st == "A"),
             sum(1 for _p, (st, _b) in before.items() if st == "M")))
    if lost:
        print("[verify] FAILED: %d of our files are gone:" % len(lost))
        for path in lost:
            print("[verify]   - %s" % path)
        return 1
    if touched:
        print("[verify] %d of our files changed during the sync (upstream merged into them); still ours:"
              % len(touched))
        for path in touched:
            still = git("diff", "--quiet", sha, "HEAD", "--", path, check=False)[0] != 0
            print("[verify]   %s %s" % ("ok  " if still else "LOST", path))
            if not still:
                return 1
    rc_check = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "repo", "upstream_report.py"), "--check"],
                              cwd=ROOT).returncode
    if rc_check != 0:
        print("[verify] note: upstream_report.py --check reports unmarked hunks in upstream files (hygiene, "
              "not an overwritten change)")
    print("[verify] every change of ours is still in the tree")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--apply", action="store_true", help="copy gta2_re-only files and merge upstream/main")
    ap.add_argument("--remote", choices=["all", "gta2re", "upstream"], default="all")
    ap.add_argument("--no-fetch", action="store_true", help="use the refs already fetched")
    args = ap.parse_args()

    if not os.path.isdir(os.path.join(ROOT, ".git")):
        raise SystemExit("not a git checkout: usable only in the git repository of reG2-3D")
    if not args.no_fetch:
        if args.remote in ("all", "gta2re"):
            fetch(*REF["gta2re"])
        if args.remote in ("all", "upstream"):
            fetch(*REF["upstream"])

    before = {}
    sha = rev("upstream/main")
    if sha:
        before = ours_snapshot(merge_base("HEAD", sha) or sha, "HEAD")

    rc = 0
    if args.remote in ("all", "gta2re"):
        rc |= report_gta2re(args.apply)
    if args.remote in ("all", "upstream"):
        rc |= report_reg2(args.apply)
    if rc == 0 and before:
        rc |= verify(before)
    return 1 if rc else 0


if __name__ == "__main__":
    sys.exit(main())
