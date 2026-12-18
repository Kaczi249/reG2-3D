"""What this fork changes in the upstream reG2 tree, and how to carry the changes across an upstream update.

The base of reG2-3D is the folder next to it (`../reG2`, upstream's tree as it was when we copied it). Everything the
3D layer adds is meant to be a *new* file; the few upstream files that had to be edited carry a `reG2-3D:` marker on
every hunk. This script is the ledger of that:

    python3 tools/upstream_report.py                  # the table: modified / added / removed files
    python3 tools/upstream_report.py --patches DIR    # write one .diff per touched upstream file (for a re-apply)
    python3 tools/upstream_report.py --check          # non-zero exit when a touched file has an unmarked hunk

`--patches` output is what an upstream update is applied from:

    git -C ../reG2 pull                              # the base moves forward
    python3 tools/upstream_report.py --check         # every changed hunk still marked?
    for p in docs-3d/upstream/*.diff; do patch -p1 < "$p"; done    # (or: git apply where the tree is a repo)

What is *not* ours and stays as upstream has it: nothing in Source/ or port/ except the marked hunks listed here.
"""
import argparse
import difflib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FORK = os.path.dirname(HERE)
BASE = os.path.join(os.path.dirname(FORK), "reG2")

# Folders that are ours entirely (new code, generated assets, scripts) or that upstream has no copy of: they are
# listed as "added", never as modified.
OURS = ("assets/", "tools/", "docs-3d/")
SKIP_DIRS = {".git", "3rdParty", "__pycache__", ".venv-upscale", ".gradle", "build", "build-3d", "build-3d-linux", "build-3d-linux-cmake",
             "dumped", "node_modules"}
TEXT_EXT = (".c", ".cpp", ".h", ".hpp", ".txt", ".cmake", ".md", ".py", ".sh", ".json", ".yml", ".rc", ".ini")


def walk(root):
    for folder, dirs, files in os.walk(root):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for name in files:
            path = os.path.join(folder, name)
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            yield rel, path


def read(path):
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as handle:
            return handle.read().splitlines(True)
    except OSError:
        return None


def hunk_marked(lines, start, end):
    """A changed hunk carries the reG2-3D marker within two lines of its start (a comment right above the change)."""
    lo = max(0, start - 3)
    return any("reG2-3D" in lines[i] for i in range(lo, min(len(lines), end + 1)))


def compare(base=BASE, fork=FORK, verbose=True):
    """[(rel, status, changed_lines, unmarked_hunks)], where status is 'modified', 'added', 'removed'."""
    base_files = dict(walk(base))
    fork_files = dict(walk(fork))
    rows = []
    for rel in sorted(set(base_files) | set(fork_files)):
        if rel.startswith(OURS) or "3rdParty/" in rel or rel.startswith("docs/"):
            continue
        in_base, in_fork = rel in base_files, rel in fork_files
        if in_base and not in_fork:
            rows.append((rel, "removed", 0, 0))
            continue
        if in_fork and not in_base:
            rows.append((rel, "added", 0, 0))
            continue
        if not rel.endswith(TEXT_EXT):
            continue
        old, new = read(base_files[rel]), read(fork_files[rel])
        if old is None or new is None or old == new:
            continue
        changed = 0
        unmarked = 0
        matcher = difflib.SequenceMatcher(None, old, new, autojunk=False)
        for tag, i1, i2, j1, j2 in matcher.get_opcodes():
            if tag == "equal":
                continue
            changed += max(i2 - i1, j2 - j1)
            if tag == "insert" or tag == "replace":
                if not hunk_marked(new, j1, j2):
                    unmarked += 1
            else:  # a pure deletion has no new lines to carry a marker
                if not hunk_marked(new, max(0, j1 - 1), j1):
                    unmarked += 1
        rows.append((rel, "modified", changed, unmarked))
    return rows


def write_patches(rows, out_dir, base=BASE, fork=FORK):
    os.makedirs(out_dir, exist_ok=True)
    for old in os.listdir(out_dir):
        if old.endswith(".diff"):
            os.remove(os.path.join(out_dir, old))
    written = 0
    for rel, status, _changed, _unmarked in rows:
        if status != "modified":
            continue
        old = read(os.path.join(base, rel)) or []
        new = read(os.path.join(fork, rel)) or []
        diff = difflib.unified_diff(old, new, fromfile="a/" + rel, tofile="b/" + rel, n=3)
        target = os.path.join(out_dir, rel.replace("/", "__") + ".diff")
        with open(target, "w", encoding="utf-8") as handle:
            handle.writelines(diff)
        written += 1
    return written


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--base", default=BASE, help="upstream tree to compare against (default: ../reG2)")
    parser.add_argument("--patches", default="", help="write one unified diff per modified upstream file here")
    parser.add_argument("--check", action="store_true", help="exit 1 if a modified upstream file has an unmarked hunk")
    args = parser.parse_args()
    if not os.path.isdir(args.base):
        raise SystemExit("no upstream tree at %s (use --base)" % args.base)
    rows = compare(args.base)
    modified = [r for r in rows if r[1] == "modified"]
    added = [r for r in rows if r[1] == "added"]
    removed = [r for r in rows if r[1] == "removed"]
    print("upstream files modified: %d   added in the fork: %d   missing from the fork: %d"
          % (len(modified), len(added), len(removed)))
    print()
    print("%-52s %6s %6s" % ("upstream file", "lines", "hooks"))
    print("-" * 68)
    for rel, _status, changed, unmarked in modified:
        print("%-52s %6d %6s" % (rel, changed, "!" if unmarked else "ok"))
    print()
    if removed:
        print("upstream files not in the fork (must not happen):")
        for rel, _s, _c, _u in removed:
            print("  " + rel)
    ours_top = sorted({"/".join(rel.split("/")[:2]) for rel, _s, _c, _u in added})
    print("added by the fork: %d files in %s" % (len(added), ", ".join(ours_top[:12]) + (" ..." if len(ours_top) > 12 else "")))
    if args.patches:
        print("%d patches -> %s" % (write_patches(rows, args.patches, args.base), args.patches))
    if args.check:
        bad = [(rel, unmarked) for rel, _s, _c, unmarked in modified if unmarked]
        if bad:
            print("unmarked hunks:")
            for rel, unmarked in bad:
                print("  %-50s %d" % (rel, unmarked))
            return 1
        print("check: every modified upstream file carries the reG2-3D marker on its hunks")
    return 0


if __name__ == "__main__":
    sys.exit(main())
